#!/usr/bin/env python3
"""Multi-policy Classic human-play fuzzer across Campaign Stages 1..34.

Compiles a temporary C++17 harness against captain_core inside an isolated
TemporaryDirectory (leaving zero untracked build files in the workspace) and
drives live Classic lifecycle matches across all 34 stages and varied human
input policies:
  - dribble_attack        (open-play dribbling, direction steering, dribble duels)
  - contested_pass        (menu pass selection, target cursor sweep, contested passes)
  - one_two               (one-two partner selection and return leg)
  - shot_and_special      (shots + special-shot menu selection & fallback)
  - aerial_and_area       (penalty-area entry, area passes/crosses, area shots)
  - keeper_duel_defense   (varied defensive choices, special defense, keeper punch/catch)
  - fouls_corners_throws  (sideline/endline restarts, corners, throw-ins, fouls, tactics)
  - halftime_subs         (halftime bench substitutions + tactics + full-time/ET/PK)
  - random_chaos          (PRNG human button combinations & B-cancels)

Deduplicates and logs every reachable UnsupportedCapability stop, unhandled
exception, and any legacy-only phase/fallback hit.
"""

from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Optional, Sequence, Tuple


CPP_HARNESS_SOURCE = r'''
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_fixture_catalog.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_lifecycle.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include "captain/classic_penalty_session.hpp"
#include "captain/classic_result.hpp"
#include "captain/control_tick.hpp"
#include "captain/match_client.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/period_session.hpp"
#include "captain/phase_session.hpp"
#include "captain/shot_content.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace captain;

std::string read_bytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open file: " + path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", unsigned(c));
            out += buf;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

bool is_classic_halftime_interval(const PhaseSessionState& s) noexcept {
    return s.lifecycle && s.lifecycle->stage == ClassicMatchLifecycleStage::interval &&
        (s.phase == FieldSessionPhase::observed_interval_stamina ||
         s.phase == FieldSessionPhase::observed_interval_restart);
}

bool is_legacy_only_phase(FieldSessionPhase phase) noexcept {
    const unsigned p = static_cast<unsigned>(phase);
    if (p >= 188u && p <= 330u) return true; // sampled_*
    if (p >= 392u && p <= 503u) return true; // postgoal_opponent_*, player*_*, corner
    if (p >= 518u && p <= 520u) return true; // route1_*
    return false;
}

const char* policy_name(int idx) {
    switch (idx) {
        case 0: return "dribble_attack";
        case 1: return "contested_pass";
        case 2: return "one_two";
        case 3: return "shot_and_special";
        case 4: return "aerial_and_area";
        case 5: return "keeper_duel_defense";
        case 6: return "fouls_corners_throws";
        case 7: return "halftime_subs";
        case 8: return "random_chaos";
        default: return "unknown";
    }
}

struct StageFixture {
    std::uint8_t stage = 0;
    ClassicFixtureRosterState roster{};
};

std::vector<StageFixture> build_all34_fixtures(const ShotContent& base) {
    std::vector<StageFixture> out;
    out.reserve(34);
    auto roster = std::make_unique<ClassicFixtureRosterState>();
    roster->reserves = std::array<FieldPlayerState, 10>{};
    roster->experience.totals.fill(0);
    roster->experience.totals[10] = 256;
    std::uint8_t highest_e4 = 0;
    for (std::uint8_t stage = 0; stage < 34u; ++stage) {
        auto selected = std::make_unique<ShotContent>(select_classic_fixture_content(base, stage));
        roster->experience.opponent_stage = stage;
        if (stage == 0u) {
            for (unsigned i = 0; i < 11u; ++i) {
                roster->field.roster[i].type = base.classic_fixtures->home_seeds[i];
            }
            roster->field.teams[0].formation = base.classic_fixtures->home_seeds[11];
        }
        *roster = setup_classic_original_fixture_roster(*roster, *selected, highest_e4);
        *roster = apply_classic_original_fixture_levels(*roster, *selected);
        *roster = restore_classic_original_fixture_stamina(*roster, *selected, std::uint8_t{0});
        highest_e4 = stage;
        out.push_back(StageFixture{stage, *roster});
    }
    return out;
}

std::unique_ptr<MatchRuntimeState> init_stage_match(
    const StageFixture& fx, const ShotContent& base, std::uint32_t seed) {
    auto rt = std::make_unique<MatchRuntimeState>();
    auto& s = rt->session;
    s.current.field = reset_classic_interval_field_scratch(fx.roster.field);
    for (auto& m : s.current.field.motion) m.status = 0;
    for (auto& k : s.current.field.keepers) { k.penalty = 0; k.stun = 0; }
    const auto team = static_cast<std::uint8_t>(fx.stage + 3u);
    s.current.clock = {classic_regulation_half_clock(team), 0, 0, 0, 0};
    s.experience = fx.roster.experience;
    s.recovery = RecoveryContext{};
    s.recovery->game_mode = fx.roster.game_mode;
    s.action = ActionContext{};
    s.control = ControlContext{};
    s.scheduling = SchedulingContext{};
    s.score = MatchScoreContext{};
    s.keeper_menu_action = std::uint8_t{0};
    s.human_defense_choices = HumanDefenseChoices{};
    s.physical_ball_distance62b = std::uint8_t{0};
    s.area_sequence_result = 0;
    s.saved_ball_flight_flag = 0;
    s.special_move_context = SpecialMoveSessionContext{};
    s.special_move_context->story_stage2b = team;
    s.special_move_context->flags448 = std::uint8_t{0};
    s.special_move_context->cursor622 = std::uint8_t{0};
    s.lifecycle = ClassicMatchLifecycleContext{};
    s.lifecycle->stage = ClassicMatchLifecycleStage::opening_kickoff;
    s.lifecycle->period27 = std::uint8_t{0};
    s.lifecycle->opponent2b = team;
    s.campaign = ClassicCampaignSessionContext{};
    s.campaign->reserves = fx.roster.reserves;
    s.campaign->misugi44d = std::uint8_t{0};
    s.phase = FieldSessionPhase::goal_kickoff_pending;

    rt->mode = MatchTimingMode::provisional_demo;
    rt->demo_rng = seed ? seed : 1u;
    rt->ball_fraction = MatchBallFraction{0, 0};
    rt->retained_defense_action = std::uint8_t{0};
    rt->random_memory.bytes[0xe4] = fx.stage;
    rt->random_memory.known[0xe4] = true;
    project_field_random_memory(s.current.field, rt->random_memory);
    validate_match_runtime(*rt);
    return rt;
}

std::uint8_t xorshift_step(std::uint32_t& rng) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return static_cast<std::uint8_t>(rng & 0xffu);
}

struct EpisodeCounters {
    std::uint64_t steps = 0;
    std::uint64_t halftimes = 0;
    std::uint64_t subs_applied = 0;
    std::uint64_t fulltimes = 0;
    std::uint64_t penalties_entered = 0;
    std::uint64_t restarts_seen = 0;
    std::uint64_t special_menus_seen = 0;
    std::uint64_t goals_scored = 0;
    std::set<std::uint16_t> phases_seen{};
};

struct StopSample {
    std::uint64_t count = 0;
    std::string capability;
    unsigned phase = 0;
    std::string diagnostic;
    unsigned first_stage = 0;
    std::string first_policy;
    std::uint32_t first_seed = 0;
    std::uint64_t first_seq = 0;
    unsigned side = 0;
    unsigned ball_owner = 0;
    unsigned ball_x = 0;
    unsigned ball_y = 0;
    unsigned clock_remaining = 0;
    int menu_route = -1;
    int action = -1;
    unsigned selected_defenders = 0;
};

struct LegacyHit {
    std::uint64_t count = 0;
    unsigned phase = 0;
    unsigned first_stage = 0;
    std::string first_policy;
    std::uint32_t first_seed = 0;
    std::uint64_t first_seq = 0;
};

std::uint8_t find_dir_for_action(const MatchActionMenuView& view, std::uint8_t wanted) {
    static constexpr std::array<std::uint8_t, 4> bits{1u, 2u, 4u, 8u};
    for (std::size_t i = 0; i < 4; ++i) {
        if (view.directions[i] == wanted) return bits[i];
    }
    return 0u;
}

std::uint8_t choose_policy_button(
    int policy, std::uint32_t& prng, const MatchRuntimeState& st,
    const ShotContent& content, std::uint64_t step_idx) {
    const auto& s = st.session;
    const auto p = s.phase;
    const auto& f = s.current.field;
    const std::uint8_t r = xorshift_step(prng);

    if (p == FieldSessionPhase::match_result_pending) {
        return 128u;
    }

    // Special-move submenu (attack or defense or keeper)
    if (s.special_move_context && s.special_move_context->menu &&
        s.special_move_context->menu->stage == SpecialMoveMenuStage::choosing) {
        if (policy == 8 && (r % 5u) == 0u) return 64u;
        if ((step_idx % 3u) == 0u && policy == 3) return 4u; // cycle move option
        return 128u;
    }

    // Original penalty shootout buttons
    if (s.original_penalty && classic_original_penalty_needs_buttons(s)) {
        static constexpr std::array<std::uint8_t, 4> dirs{1u, 2u, 4u, 8u};
        return static_cast<std::uint8_t>(128u | dirs[r % 4u]);
    }

    // Teammate chooser (one-two or pass target)
    if (p == FieldSessionPhase::field_one_two_partner) {
        if ((r % 3u) == 0u) return 1u;
        return 128u;
    }
    if (p == FieldSessionPhase::ordinary_human_pass_target) {
        if (st.target_chooser) {
            if ((r % 3u) == 0u) return 4u;
            return 128u;
        }
        if (policy == 6 && (r % 4u) == 0u) return 8u; // aim toward edge
        if ((step_idx % 4u) < 2u) return 1u;          // aim right toward goal
        return 128u;
    }

    // Boundary restart menus
    if (p == FieldSessionPhase::restart_options || p == FieldSessionPhase::restart_options_pending) {
        if (policy == 6 && (r % 3u) == 0u) return 4u;
        return 128u;
    }
    if (p == FieldSessionPhase::restart_taker_poll || p == FieldSessionPhase::restart_target_poll ||
        p == FieldSessionPhase::restart_target_choice || p == FieldSessionPhase::restart_action_poll ||
        p == FieldSessionPhase::restart_foul_style_poll || p == FieldSessionPhase::restart_goal_foul_choice) {
        static constexpr std::array<std::uint8_t, 4> dirs{1u, 2u, 4u, 8u};
        if ((step_idx % 3u) == 0u) return dirs[r % 4u];
        return 128u;
    }

    // Away area keeper/defender human menu
    if (is_saved_classic_away_area_menu(s)) {
        if (p == FieldSessionPhase::keeper_area_defense_ready ||
            p == FieldSessionPhase::keeper_area_defense_poll) {
            static constexpr std::array<std::uint8_t, 4> dirs{1u, 2u, 4u, 8u};
            if ((step_idx % 2u) == 0u) return dirs[(r + step_idx) % 4u];
            return 128u;
        }
    }

    // Field defensive polling (side == 11)
    if (f.side == 11 && st.defense_menu && st.defense_menu->stage == MatchDefenseStage::polling) {
        static constexpr std::array<std::uint8_t, 4> dirs{1u, 2u, 4u, 8u};
        if (policy == 6) {
            // Favor tackle (dir 0/1) to trigger fouls
            return (step_idx % 2u) == 0u ? 1u : 128u;
        }
        if ((step_idx % 2u) == 0u) return dirs[(r + step_idx) % 4u];
        return 128u;
    }

    // Human keeper save poll (menu_route == 4)
    if (p == FieldSessionPhase::keeper_presentation_pending && f.side == 11 &&
        s.action && s.action->menu_route == 4) {
        static constexpr std::array<std::uint8_t, 4> dirs{1u, 2u, 4u, 8u};
        if ((step_idx % 2u) == 0u) return dirs[(r + step_idx) % 4u];
        return 128u;
    }

    // Human attack action menu
    if (p == FieldSessionPhase::human_action_menu) {
        const auto view = match_action_menu_view(s, content);
        if (view) {
            std::uint8_t desired = 255u;
            if (policy == 0) desired = (f.ball_x >= 176u) ? 0u : 2u;       // dribble, shoot in box
            else if (policy == 1) desired = 1u;                             // pass
            else if (policy == 2) desired = 3u;                             // one-two
            else if (policy == 3) desired = 0u;                             // shoot
            else if (policy == 4) desired = (f.ball_x >= 176u) ? 0u : 1u;   // area pass/shot
            else if (policy == 5) desired = 0u;
            else if (policy == 6) desired = 1u;                             // pass to edge
            else if (policy == 7) desired = (r % 2u) ? 0u : 1u;
            else desired = static_cast<std::uint8_t>(r % 4u);

            std::uint8_t dir = find_dir_for_action(*view, desired);
            if (!dir) {
                // Fallback to any valid non-255 action
                for (std::uint8_t cand : {std::uint8_t{1}, std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{3}}) {
                    dir = find_dir_for_action(*view, cand);
                    if (dir) break;
                }
            }
            if (dir && ((s.action && !(s.action->cursor & 128u)) || (step_idx % 2u) == 0u)) {
                return dir;
            }
        }
        return 128u;
    }

    // Open play (simulate real human holding movement keys across ticks)
    if (f.side == 0) {
        if (policy == 8) {
            static constexpr std::array<std::uint8_t, 6> chaos{1u, 2u, 4u, 8u, 64u, 128u};
            return chaos[r % chaos.size()];
        }
        if (policy == 6) {
            // Drive toward sideline (y < 80 or >= 176) or opponent endline (x >= 208)
            if ((step_idx % 30u) < 15u) return 8u; // Up toward y=80
            return 1u;                             // Right toward x=208
        }
        if (policy == 1 || policy == 2) {
            // Trigger action menu frequently for passes / one-twos
            if ((step_idx % 12u) == 5u) return 64u;
        }
        if (policy == 3 && f.ball_x >= 148u && (step_idx % 8u) == 4u) {
            return 64u;
        }
        if (policy == 4 && f.ball_x >= 176u && (step_idx % 6u) == 3u) {
            return 64u;
        }
        if (policy == 0 && (step_idx % 20u) == 10u) {
            return 64u;
        }
        // Dribble forward (Right) and steer vertically toward center (y=124)
        std::uint8_t move = 1u;
        if (f.ball_y < 112u) move |= 4u;
        else if (f.ball_y > 140u) move |= 8u;
        return move;
    }

    return 0u;
}

} // namespace

int main(int argc, char** argv) try {
    if (argc < 4) {
        std::cerr << "Usage: fuzz_harness PACK DIST VEL [--stages 1..34] [--steps N] [--seeds N] [--policies CSV]\n";
        return 2;
    }
    const std::string pack_path = argv[1];
    const std::string dist_path = argv[2];
    const std::string vel_path = argv[3];

    std::vector<int> stages;
    int max_steps = 2500;
    int num_seeds = 2;
    std::vector<int> policies = {0, 1, 2, 3, 4, 5, 6, 7, 8};

    for (int i = 4; i < argc; ++i) {
        std::string opt = argv[i];
        if (opt == "--stages" && i + 1 < argc) {
            std::string val = argv[++i];
            std::stringstream ss(val);
            std::string item;
            while (std::getline(ss, item, ',')) {
                auto dash = item.find('-');
                if (dash != std::string::npos) {
                    int a = std::stoi(item.substr(0, dash));
                    int b = std::stoi(item.substr(dash + 1));
                    for (int s = a; s <= b; ++s) stages.push_back(s);
                } else {
                    stages.push_back(std::stoi(item));
                }
            }
        } else if (opt == "--steps" && i + 1 < argc) {
            max_steps = std::stoi(argv[++i]);
        } else if (opt == "--seeds" && i + 1 < argc) {
            num_seeds = std::stoi(argv[++i]);
        } else if (opt == "--policies" && i + 1 < argc) {
            policies.clear();
            std::stringstream ss(argv[++i]);
            std::string item;
            while (std::getline(ss, item, ',')) policies.push_back(std::stoi(item));
        }
    }
    if (stages.empty()) {
        for (int s = 1; s <= 34; ++s) stages.push_back(s);
    }

    const std::string pack_bytes = read_bytes(pack_path);
    const std::string dist_bytes = read_bytes(dist_path);
    const std::string vel_bytes = read_bytes(vel_path);

    std::istringstream p_stream(pack_bytes, std::ios::binary);
    auto base_data = std::make_unique<ShotContent>(load_shot_content(p_stream));
    std::istringstream d_stream(dist_bytes, std::ios::binary);
    auto pass_dist = std::make_unique<PassDistanceContent>(read_pass_distance_content(d_stream));
    std::istringstream v_stream(vel_bytes);
    auto ball_vel = std::make_unique<BallVelocityContent>(read_ball_velocity_content(v_stream));

    const auto fixtures = build_all34_fixtures(*base_data);

    std::map<std::string, StopSample> stops;
    std::map<unsigned, LegacyHit> legacy_hits;
    std::map<std::string, std::uint64_t> exceptions;
    EpisodeCounters totals{};
    std::uint64_t episodes = 0;

    for (int stage1 : stages) {
        if (stage1 < 1 || stage1 > 34) continue;
        const std::uint8_t stage0 = static_cast<std::uint8_t>(stage1 - 1);
        auto content = std::make_unique<MatchContent>();
        content->data = select_classic_fixture_content(*base_data, stage0);
        content->pass_distance = *pass_dist;
        content->ball_velocity = *ball_vel;

        for (int policy : policies) {
            for (int seed_idx = 0; seed_idx < num_seeds; ++seed_idx) {
                ++episodes;
                const std::uint32_t seed = static_cast<std::uint32_t>(
                    0x9e3779b9u ^ (unsigned(stage1) * 2654435761u) ^
                    (unsigned(policy + 1) * 2246822519u) ^ (unsigned(seed_idx + 1) * 3266489917u));
                std::uint32_t prng = seed ? seed : 1u;

                auto rt = init_stage_match(fixtures[stage0], *base_data, seed);
                ClientButtons buttons;
                bool did_halftime_sub = false;
                std::uint8_t prev_home_goals = 0;
                std::uint8_t prev_away_goals = 0;
                std::uint64_t stall_steps = 0;
                std::uint16_t prev_phase = 65535u;

                for (int step_i = 0; step_i < max_steps; ++step_i) {
                    ++totals.steps;
                    const auto phase_u = static_cast<std::uint16_t>(rt->session.phase);
                    totals.phases_seen.insert(phase_u);

                    if (is_legacy_only_phase(rt->session.phase)) {
                        auto& hit = legacy_hits[phase_u];
                        if (hit.count == 0) {
                            hit.phase = phase_u;
                            hit.first_stage = stage1;
                            hit.first_policy = policy_name(policy);
                            hit.first_seed = seed;
                            hit.first_seq = rt->last_sequence;
                        }
                        ++hit.count;
                    }

                    if (rt->session.boundary_restart) ++totals.restarts_seen;
                    if (rt->session.special_move_context && rt->session.special_move_context->menu) {
                        ++totals.special_menus_seen;
                    }
                    if (rt->session.original_penalty) {
                        ++totals.penalties_entered;
                    }
                    if (is_classic_halftime_interval(rt->session) && !did_halftime_sub) {
                        ++totals.halftimes;
                        did_halftime_sub = true;
                        if (policy == 7 && rt->session.campaign && rt->session.campaign->reserves &&
                            rt->session.experience && rt->session.experience->campaign == 2u) {
                            try {
                                ClassicBenchState bench{};
                                bench.campaign = rt->session.experience->campaign;
                                for (std::size_t b = 0; b < 10u; ++b) {
                                    const auto& r = (*rt->session.campaign->reserves)[b];
                                    bench.slots[b] = ClassicBenchEntry{r.type, r.level, r.stamina};
                                }
                                if (is_classic_bench_slot_eligible(bench, 1u, 0u)) {
                                    const auto sub = substitute_classic_bench_player(
                                        rt->session.current.field, bench, 1u, 0u);
                                    rt->session.current.field = sub.field;
                                    for (std::size_t b = 0; b < 10u; ++b) {
                                        (*rt->session.campaign->reserves)[b].type = sub.bench.slots[b].type;
                                        (*rt->session.campaign->reserves)[b].level = sub.bench.slots[b].level;
                                        (*rt->session.campaign->reserves)[b].stamina = sub.bench.slots[b].stamina;
                                    }
                                    ++totals.subs_applied;
                                }
                                auto shape = rt->session.current.field.teams[0];
                                shape.defense_tactic = static_cast<std::uint8_t>((shape.defense_tactic + 1u) % 3u);
                                rt->session.current.field = apply_classic_team_tactics(rt->session.current.field, 0u, shape);
                            } catch (const std::exception& ex) {
                                ++exceptions[std::string("halftime_sub: ") + ex.what()];
                            }
                        }
                    }

                    if (rt->session.phase == FieldSessionPhase::restart_tactics) {
                        try {
                            auto shape = rt->session.current.field.teams[0];
                            shape.defense_tactic = static_cast<std::uint8_t>((shape.defense_tactic + 1u) % 3u);
                            rt->session = complete_classic_restart_tactics(rt->session, shape, false);
                            continue;
                        } catch (const std::exception& ex) {
                            ++exceptions[std::string("restart_tactics: ") + ex.what()];
                            break;
                        }
                    }

                    if (rt->session.phase == FieldSessionPhase::match_result_pending) {
                        ++totals.fulltimes;
                        if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                            break;
                        }
                    }

                    const std::uint8_t mask = choose_policy_button(policy, prng, *rt, *content->data, static_cast<std::uint64_t>(step_i));
                    buttons.clear();
                    if (mask) buttons.press(mask);
                    const auto sample = buttons.take(*rt);
                    if (!classic_host_can_step(rt->session, sample.pressed)) {
                        break;
                    }

                    const bool ack = is_placeholder_presentation_pending(rt->session);
                    try {
                        const auto input = client_input(*rt, sample.held, sample.pressed, ack);
                        auto step_res = std::make_unique<MatchStepResult>(step_match(*rt, input, *content));
                        if (step_res->unsupported) {
                            const char* cap = capability_name(*step_res->unsupported);
                            std::ostringstream key;
                            key << cap << "|" << phase_u << "|" << step_res->diagnostic;
                            auto& rec = stops[key.str()];
                            if (rec.count == 0) {
                                rec.capability = cap;
                                rec.phase = phase_u;
                                rec.diagnostic = step_res->diagnostic;
                                rec.first_stage = stage1;
                                rec.first_policy = policy_name(policy);
                                rec.first_seed = seed;
                                rec.first_seq = rt->last_sequence;
                                rec.side = rt->session.current.field.side;
                                rec.ball_owner = rt->session.current.field.ball_owner;
                                rec.ball_x = rt->session.current.field.ball_x;
                                rec.ball_y = rt->session.current.field.ball_y;
                                rec.clock_remaining = rt->session.current.clock.remaining;
                                rec.menu_route = rt->session.action ? int(rt->session.action->menu_route) : -1;
                                rec.action = rt->session.action ? int(rt->session.action->action) : -1;
                                rec.selected_defenders = rt->session.current.field.selected_defenders;
                            }
                            ++rec.count;
                            break;
                        }
                        *rt = std::move(step_res->state);
                        if (rt->session.score) {
                            if (rt->session.score->left_goals > prev_home_goals ||
                                rt->session.score->right_goals > prev_away_goals) {
                                ++totals.goals_scored;
                                prev_home_goals = rt->session.score->left_goals;
                                prev_away_goals = rt->session.score->right_goals;
                            }
                        }
                        if (phase_u == prev_phase) {
                            if (++stall_steps > 300) {
                                // Break out if stuck in a menu loop under one policy
                                break;
                            }
                        } else {
                            stall_steps = 0;
                            prev_phase = phase_u;
                        }
                    } catch (const std::exception& ex) {
                        std::ostringstream key;
                        key << "EXCEPTION|" << phase_u << "|" << ex.what();
                        ++exceptions[key.str()];
                        break;
                    }
                }
            }
        }
    }

    std::cout << "{\n";
    std::cout << "  \"episodes\": " << episodes << ",\n";
    std::cout << "  \"total_steps\": " << totals.steps << ",\n";
    std::cout << "  \"distinct_phases\": " << totals.phases_seen.size() << ",\n";
    std::cout << "  \"halftimes_reached\": " << totals.halftimes << ",\n";
    std::cout << "  \"halftime_subs_applied\": " << totals.subs_applied << ",\n";
    std::cout << "  \"fulltimes_reached\": " << totals.fulltimes << ",\n";
    std::cout << "  \"penalties_steps\": " << totals.penalties_entered << ",\n";
    std::cout << "  \"restarts_steps\": " << totals.restarts_seen << ",\n";
    std::cout << "  \"special_menus_steps\": " << totals.special_menus_seen << ",\n";
    std::cout << "  \"goals_scored\": " << totals.goals_scored << ",\n";

    std::cout << "  \"unsupported_stops\": [\n";
    bool first = true;
    for (const auto& kv : stops) {
        const auto& r = kv.second;
        if (!first) std::cout << ",\n";
        first = false;
        std::cout << "    {"
                  << "\"count\": " << r.count << ", "
                  << "\"capability\": \"" << json_escape(r.capability) << "\", "
                  << "\"phase\": " << r.phase << ", "
                  << "\"diagnostic\": \"" << json_escape(r.diagnostic) << "\", "
                  << "\"sample\": {"
                  << "\"stage\": " << r.first_stage << ", "
                  << "\"policy\": \"" << json_escape(r.first_policy) << "\", "
                  << "\"seed\": " << r.first_seed << ", "
                  << "\"seq\": " << r.first_seq << ", "
                  << "\"side\": " << r.side << ", "
                  << "\"ball_owner\": " << r.ball_owner << ", "
                  << "\"ball_x\": " << r.ball_x << ", "
                  << "\"ball_y\": " << r.ball_y << ", "
                  << "\"clock\": " << r.clock_remaining << ", "
                  << "\"menu_route\": " << r.menu_route << ", "
                  << "\"action\": " << r.action << ", "
                  << "\"selected_defenders\": " << r.selected_defenders
                  << "}}";
    }
    std::cout << "\n  ],\n";

    std::cout << "  \"legacy_phase_hits\": [\n";
    first = true;
    for (const auto& kv : legacy_hits) {
        const auto& h = kv.second;
        if (!first) std::cout << ",\n";
        first = false;
        std::cout << "    {"
                  << "\"phase\": " << h.phase << ", "
                  << "\"count\": " << h.count << ", "
                  << "\"stage\": " << h.first_stage << ", "
                  << "\"policy\": \"" << json_escape(h.first_policy) << "\", "
                  << "\"seed\": " << h.first_seed << ", "
                  << "\"seq\": " << h.first_seq
                  << "}";
    }
    std::cout << "\n  ],\n";

    std::cout << "  \"exceptions\": [\n";
    first = true;
    for (const auto& kv : exceptions) {
        if (!first) std::cout << ",\n";
        first = false;
        std::cout << "    {\"message\": \"" << json_escape(kv.first) << "\", \"count\": " << kv.second << "}";
    }
    std::cout << "\n  ]\n";
    std::cout << "}\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Fatal fuzz_harness error: " << e.what() << '\n';
    return 1;
}
'''


def find_vcvars64() -> Optional[pathlib.Path]:
    candidates = [
        pathlib.Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"),
        pathlib.Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"),
        pathlib.Path(r"C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"),
        pathlib.Path(r"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"),
    ]
    for path in candidates:
        if path.is_file():
            return path
    return None


def detect_debug_lib(build_dir: pathlib.Path) -> bool:
    cache = build_dir / "CMakeCache.txt"
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("CMAKE_BUILD_TYPE:"):
                return line.split("=", 1)[1].strip().lower() == "debug"
    return False


def compile_harness(repo_root: pathlib.Path, build_dir: pathlib.Path, scratch: pathlib.Path) -> pathlib.Path:
    cpp_path = scratch / "fuzz_classic_human_play.cpp"
    cpp_path.write_text(CPP_HARNESS_SOURCE, encoding="utf-8")
    include_dir = repo_root / "engine" / "include"

    if os.name == "nt":
        lib_path = build_dir / "captain_core.lib"
        if not lib_path.is_file():
            raise FileNotFoundError(f"Missing {lib_path}; build captain_core first")
        exe_path = scratch / "fuzz_classic_human_play.exe"
        is_debug = detect_debug_lib(build_dir)
        crt_flag = "/MDd" if is_debug else "/MD"
        opt_flag = "/Od" if is_debug else "/O2"
        cl_cmd = (
            f'cl /nologo /std:c++17 /EHsc {opt_flag} {crt_flag} /utf-8 '
            f'/I "{include_dir}" "{cpp_path}" "{lib_path}" '
            f'/Fe:"{exe_path}" /link /STACK:8388608'
        )
        if shutil.which("cl"):
            proc = subprocess.run(
                ["cmd", "/c", cl_cmd],
                cwd=str(scratch),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=120,
            )
        else:
            vcvars = find_vcvars64()
            if not vcvars:
                raise RuntimeError("MSVC cl.exe not on PATH and vcvars64.bat not found")
            bat = scratch / "compile_fuzz.bat"
            bat.write_text(f'@echo off\ncall "{vcvars}" >nul\n{cl_cmd}\n', encoding="utf-8")
            proc = subprocess.run(
                ["cmd", "/c", str(bat)],
                cwd=str(scratch),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=120,
            )
        if proc.returncode != 0 or not exe_path.is_file():
            raise RuntimeError(f"Failed to compile fuzz harness:\n{proc.stdout}\n{proc.stderr}")
        return exe_path

    lib_path = build_dir / "libcaptain_core.a"
    if not lib_path.is_file():
        lib_path = build_dir / "build" / "libcaptain_core.a"
    if not lib_path.is_file():
        raise FileNotFoundError(f"Missing libcaptain_core.a in {build_dir}")
    exe_path = scratch / "fuzz_classic_human_play"
    cxx = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        raise RuntimeError("No C++17 compiler found on PATH")
    proc = subprocess.run(
        [cxx, "-std=c++17", "-O2", f"-I{include_dir}", str(cpp_path), str(lib_path), "-o", str(exe_path)],
        cwd=str(scratch),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )
    if proc.returncode != 0 or not exe_path.is_file():
        raise RuntimeError(f"Failed to compile fuzz harness:\n{proc.stdout}\n{proc.stderr}")
    return exe_path


def main(argv: Optional[Sequence[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parents[1]
    default_analysis = repo_root.parent / "Captain-Majid-analysis"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=default_analysis / "field-ai-pipe-20261204.cmjpack",
        help="Path to private CMJSHOT| pack (default: ../Captain-Majid-analysis/field-ai-pipe-20261204.cmjpack)",
    )
    parser.add_argument(
        "--distance",
        type=pathlib.Path,
        default=default_analysis / "pass-distance-20261109.cmjpdist",
        help="Path to pass distance table (default: ../Captain-Majid-analysis/pass-distance-20261109.cmjpdist)",
    )
    parser.add_argument(
        "--velocity",
        type=pathlib.Path,
        default=default_analysis / "shot-velocity-20261111.cmjball",
        help="Path to shot velocity table (default: ../Captain-Majid-analysis/shot-velocity-20261111.cmjball)",
    )
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=repo_root / "build" / "task013-msvc-final",
        help="Build directory containing captain_core.lib / libcaptain_core.a",
    )
    parser.add_argument("--stages", default="1-34", help="Stage range/list 1..34 (default: 1-34)")
    parser.add_argument("--steps", type=int, default=2500, help="Max steps per episode (default: 2500)")
    parser.add_argument("--seeds", type=int, default=2, help="Seeds per (stage, policy) (default: 2)")
    parser.add_argument("--policies", default="0,1,2,3,4,5,6,7,8", help="Comma-separated policy IDs 0..8")
    parser.add_argument("--json-out", type=pathlib.Path, default=None, help="Optional JSON summary output path")
    parser.add_argument("--require-packs", action="store_true", help="Fail instead of skipping if private packs are absent")
    parser.add_argument(
        "--fail-on-stops",
        action="store_true",
        help="Exit non-zero if any UnsupportedCapability stops, exceptions, or legacy phase hits are seen",
    )
    args = parser.parse_args(argv)

    missing = [p for p in (args.pack, args.distance, args.velocity) if not p.is_file()]
    if missing:
        msg = f"Private analysis packs absent ({', '.join(str(m) for m in missing)})"
        if args.require_packs:
            print(f"ERROR: {msg}", file=sys.stderr)
            return 1
        print(f"SKIP: {msg}")
        return 0

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="fuzz_classic_human_") as tmp:
        scratch = pathlib.Path(tmp)
        exe = compile_harness(repo_root, args.build_dir.resolve(), scratch)
        proc = subprocess.run(
            [
                str(exe),
                str(args.pack.resolve()),
                str(args.distance.resolve()),
                str(args.velocity.resolve()),
                "--stages",
                args.stages,
                "--steps",
                str(args.steps),
                "--seeds",
                str(args.seeds),
                "--policies",
                args.policies,
            ],
            cwd=str(scratch),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=600,
        )
        if proc.returncode != 0:
            print(f"ERROR: fuzzer exited {proc.returncode}:\n{proc.stderr}", file=sys.stderr)
            return 1
        report = json.loads(proc.stdout)

    elapsed = time.monotonic() - started
    report["elapsed_seconds"] = round(elapsed, 2)

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    stops = report.get("unsupported_stops", [])
    legacy = report.get("legacy_phase_hits", [])
    exceptions = report.get("exceptions", [])

    print(
        f"FUZZ SUMMARY ({elapsed:.2f}s): episodes={report['episodes']}, steps={report['total_steps']}, "
        f"distinct_phases={report['distinct_phases']}, halftimes={report['halftimes_reached']}, "
        f"subs={report['halftime_subs_applied']}, fulltimes={report['fulltimes_reached']}, "
        f"goals={report['goals_scored']}, restarts_steps={report['restarts_steps']}, "
        f"special_menus_steps={report['special_menus_steps']}, penalty_steps={report['penalties_steps']}"
    )
    print(f"Deduplicated UnsupportedCapability stops: {len(stops)}")
    for idx, stop in enumerate(sorted(stops, key=lambda x: -x["count"]), 1):
        s = stop["sample"]
        print(
            f"  [{idx}] count={stop['count']} cap={stop['capability']} phase={stop['phase']} "
            f"diag={stop['diagnostic']!r} sample=(stage={s['stage']} policy={s['policy']} "
            f"seq={s['seq']} side={s['side']} owner={s['ball_owner']} xy=({s['ball_x']},{s['ball_y']}) "
            f"clock={s['clock']} route={s['menu_route']} act={s['action']} def={s['selected_defenders']})"
        )
    print(f"Legacy-only phase hits: {len(legacy)}")
    for hit in legacy:
        print(f"  phase={hit['phase']} count={hit['count']} stage={hit['stage']} policy={hit['policy']} seq={hit['seq']}")
    print(f"Exceptions: {len(exceptions)}")
    for ex in exceptions:
        print(f"  count={ex['count']} msg={ex['message']}")

    if args.fail_on_stops and (stops or legacy or exceptions):
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
