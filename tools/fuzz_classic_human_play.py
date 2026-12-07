#!/usr/bin/env python3
"""Multi-policy Classic human-play fuzzer & deep stress harness across Stages 1..34.

Compiles a temporary C++17 harness against captain_core inside an isolated
TemporaryDirectory (leaving zero untracked build files in the workspace) and
drives live Classic lifecycle matches across all 34 stages and human policies:
  0: dribble_attack        (open-play dribbling, direction steering, dribble duels)
  1: contested_pass        (menu pass selection, target cursor sweep, contested passes)
  2: one_two               (one-two partner selection and return leg)
  3: shot_and_special      (shots + special-shot menu selection & fallback)
  4: aerial_and_area       (penalty-area entry, area passes/crosses, area shots)
  5: keeper_duel_defense   (varied defensive choices, special defense, keeper punch/catch)
  6: fouls_corners_throws  (sideline/endline restarts, corners, throw-ins, fouls, tactics)
  7: halftime_subs         (halftime bench subs, slot swaps, tactics + full-time/ET/PK)
  8: random_chaos          (PRNG human button combinations & B-cancels)
  9: aerial_volley_header    (box crosses/passes aiming into penalty area -> volley/header shots)
 10: special_moves_tactics   (heavy Tiger/Drive/Twin/specials + defense specials + tactical subs)
 11: adversarial_oscillation (rapid A/B special-menu & target confirm/cancel oscillations + tactics)
 12: socd_multi_chord        (opposing L+R / U+D SOCD + Start+Select+A+B chords across field, specials, tactics & PK)
 13: rapid_pause_tactics_subs (mid-duel pause/unpause cadence, live tactical swaps, bench subs & mixed aerial+SOCD pressure)

Modes (--mode):
  - full-match              : Deep play (e.g. --steps 15000) reaching 521 match_result_pending across 1..34
  - et-pk                   : Forced tied-score Extra Time + Penalty Shootout (ET1 -> ET2 -> 5-pair & sudden-death PK -> 521)
  - campaign                : Full 34-stage campaign progression (Stage 1 -> Stage 34 Ending) + CMJPWD01 + mid-duel CMJMATCH
  - adversarial-determinism : Policy 11 confirm/cancel oscillations across 1..34 + ET/PK + CMJMATCH & CMJSESSION bitwise lockstep across all 9 phase categories + optional 6502 differential checks
  - all                     : Runs full-match, et-pk, campaign, and adversarial-determinism sequentially in one report
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence


CPP_HARNESS_SOURCE = r'''
#include "classic_match_playback.hpp"
#include "classic_match_recording.hpp"
#include "captain/classic_agy_input_map.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_agy_touch_controls.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_fixture_catalog.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_fixture_roster.hpp"
#include "captain/classic_lifecycle.hpp"
#include "captain/classic_match_completion.hpp"
#include "captain/classic_original_campaign_progression.hpp"
#include "captain/classic_original_password.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include "captain/classic_penalty_session.hpp"
#include "captain/classic_result.hpp"
#include "captain/classic_result_routes.hpp"
#include "captain/control_tick.hpp"
#include "captain/match_client.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/period_session.hpp"
#include "captain/phase_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/shot_content.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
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
    if (p >= 111u && p <= 112u) return true; // sampled_player3_*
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
        case 9: return "aerial_volley_header";
        case 10: return "special_moves_tactics";
        case 11: return "adversarial_oscillation";
        case 12: return "socd_multi_chord";
        case 13: return "rapid_pause_tactics_subs";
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
    const StageFixture& fx, std::uint32_t seed) {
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
    std::uint64_t episodes_halftime = 0;
    std::uint64_t subs_applied = 0;
    std::uint64_t slot_swaps_applied = 0;
    std::uint64_t tactics_changed = 0;
    std::uint64_t fulltimes = 0;
    std::uint64_t episodes_fulltime = 0;
    std::uint64_t endings_reached = 0;
    std::uint64_t et1_reached = 0;
    std::uint64_t et2_reached = 0;
    std::uint64_t pk_episodes_5pair = 0;
    std::uint64_t pk_episodes_sudden_death = 0;
    std::uint64_t penalties_entered = 0;
    std::uint64_t restarts_seen = 0;
    std::uint64_t special_menus_seen = 0;
    std::uint64_t special_moves_selected = 0;
    std::uint64_t special_moves_denied = 0;
    std::uint64_t aerial_box_actions = 0;
    std::uint64_t goals_scored = 0;
    std::uint64_t save_resume_checks = 0;
    std::uint64_t cmjsession_resume_checks = 0;
    std::uint64_t save_corruption_checks = 0;
    std::uint64_t replay_lockstep_checks = 0;
    std::uint64_t replay_steps_verified = 0;
    std::uint64_t password_checks = 0;
    std::uint64_t campaign_stages_cleared = 0;
    std::uint64_t osc_aerial_high = 0;
    std::uint64_t osc_aerial_low = 0;
    std::uint64_t osc_corner_kick = 0;
    std::uint64_t osc_free_kick = 0;
    std::uint64_t osc_penalty_kick = 0;
    std::uint64_t osc_away_area_defense = 0;
    std::uint64_t osc_one_two_cancel = 0;
    std::uint64_t osc_pass_cancel = 0;
    std::uint64_t socd_chord_inputs = 0;
    std::uint64_t socd_chords_cleaned = 0;
    std::uint64_t stage_checkpoint_saves = 0;
    std::array<bool, 34> stages_reached{};
    std::array<bool, 34> stages_fulltime{};
    std::array<std::uint64_t, 9> save_by_category{};
    std::array<std::uint64_t, 9> corrupt_by_category{};
    std::set<std::uint16_t> phases_seen{};
};

struct AdversarialState {
    std::uint16_t last_clock = 0xFFFFu;
    std::uint8_t last_owner = 255u;
    std::uint8_t last_side = 255u;
    std::uint8_t menu_cancels = 0u;
    std::uint8_t target_cancels = 0u;
    std::uint8_t desired_attack = 0u;
    std::uint8_t menu_cursor_steps = 0u;
};

constexpr const char* phase_category_name(std::size_t idx) noexcept {
    switch (idx) {
        case 0: return "kickoff_control";
        case 1: return "restarts";
        case 2: return "special_moves";
        case 3: return "keeper_outlet";
        case 4: return "away_area";
        case 5: return "halftime";
        case 6: return "extra_time";
        case 7: return "penalty_shootout";
        case 8: return "completion";
        default: return "unknown";
    }
}

std::size_t classify_phase_category(const PhaseSessionState& s) noexcept {
    const auto p = s.phase;
    const unsigned pu = static_cast<unsigned>(p);
    if (p == FieldSessionPhase::match_result_pending) return 8u;
    if (s.original_penalty || p == FieldSessionPhase::penalty_shootout_pending) return 7u;
    if (is_classic_halftime_interval(s)) return 5u;
    if ((s.special_move_context && s.special_move_context->menu) ||
        p == FieldSessionPhase::special_callback) return 2u;
    if (s.boundary_restart || p == FieldSessionPhase::field_restart_pending ||
        p == FieldSessionPhase::restart_tactics || p == FieldSessionPhase::restart_options ||
        p == FieldSessionPhase::restart_options_pending ||
        (pu >= static_cast<unsigned>(FieldSessionPhase::selected_ball_recovery) &&
         pu <= static_cast<unsigned>(FieldSessionPhase::restart_options_done)) ||
        (pu >= static_cast<unsigned>(FieldSessionPhase::restart_position_ready) &&
         pu <= static_cast<unsigned>(FieldSessionPhase::restart_free_recovery_entry))) {
        return 1u;
    }
    if (p == FieldSessionPhase::keeper_interaction || p == FieldSessionPhase::keeper_possession ||
        p == FieldSessionPhase::keeper_punch_recovery || p == FieldSessionPhase::keeper_outlet_pending ||
        p == FieldSessionPhase::keeper_outlet_entry || p == FieldSessionPhase::shot_keeper_entry ||
        p == FieldSessionPhase::keeper_presentation_pending || p == FieldSessionPhase::stunned_keeper_pending ||
        p == FieldSessionPhase::stunned_keeper_decided || p == FieldSessionPhase::keeper_decided ||
        (pu >= static_cast<unsigned>(FieldSessionPhase::direct_keeper_prepared) &&
         pu <= static_cast<unsigned>(FieldSessionPhase::direct_keeper_outlet_control_entry))) {
        return 3u;
    }
    if (pu >= static_cast<unsigned>(FieldSessionPhase::keeper_area_prepared) &&
        pu <= static_cast<unsigned>(FieldSessionPhase::area_action4_keeper_result0_goal)) {
        return 4u;
    }
    if (s.lifecycle && s.lifecycle->period27 &&
        (*s.lifecycle->period27 == 2u || *s.lifecycle->period27 == 3u)) {
        return 6u;
    }
    return 0u;
}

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

struct StallSample {
    std::uint64_t count = 0;
    unsigned phase = 0;
    unsigned first_stage = 0;
    std::string first_policy;
    std::uint32_t first_seed = 0;
    unsigned side = 0;
    unsigned ball_owner = 0;
    unsigned ball_x = 0;
    unsigned ball_y = 0;
    unsigned clock_remaining = 0;
};

std::uint8_t find_dir_for_action(const MatchActionMenuView& view, std::uint8_t wanted) {
    static constexpr std::array<std::uint8_t, 4> bits{1u, 2u, 4u, 8u};
    for (std::size_t i = 0; i < 4; ++i) {
        if (view.directions[i] == wanted) return bits[i];
    }
    return 0u;
}

struct SocdCheckContext {
    ClassicInputMap map{};
    ClassicPadSampler sampler{};
    bool enabled = true;
};

SocdCheckContext make_socd_check_context() {
    SocdCheckContext ctx{};
    ctx.map = default_classic_keyboard_map();
    ctx.map.neutralize_opposite_directions = true;
    return ctx;
}

std::uint8_t verify_and_clean_socd_chord(
    std::uint8_t raw_mask,
    std::uint64_t step_idx,
    SocdCheckContext* socd_ctx,
    EpisodeCounters* totals,
    std::map<std::string, std::uint64_t>* exceptions) {
    const std::uint8_t cleaned = agy::clean_socd_mask(raw_mask);
    if (totals) {
        ++totals->socd_chord_inputs;
        if (socd_ctx && socd_ctx->enabled) {
            static constexpr std::array<ClassicPadButton, 8> kPadButtons{
                ClassicPadButton::right, ClassicPadButton::left, ClassicPadButton::down, ClassicPadButton::up,
                ClassicPadButton::start, ClassicPadButton::select, ClassicPadButton::b, ClassicPadButton::a};
            std::vector<std::uint16_t> codes_down;
            codes_down.reserve(8u);
            for (const auto btn : kPadButtons) {
                const std::uint8_t bit = classic_pad_mask(btn);
                if ((raw_mask & bit) != 0u) {
                    for (const auto& binding : socd_ctx->map.bindings) {
                        if (binding.button == btn) {
                            codes_down.push_back(binding.physical_code);
                            break;
                        }
                    }
                }
            }
            const std::uint8_t prev_held = socd_ctx->sampler.previous_held;
            const auto pad_sample = sample_classic_pad(socd_ctx->sampler, socd_ctx->map, codes_down);
            socd_ctx->sampler = pad_sample.sampler;
            if (pad_sample.buttons.held != cleaned ||
                (cleaned & 0x03u) == 0x03u ||
                (cleaned & 0x0Cu) == 0x0Cu ||
                (cleaned & 0xF0u) != (raw_mask & 0xF0u) ||
                pad_sample.buttons.pressed != static_cast<std::uint8_t>(cleaned & ~prev_held)) {
                if (exceptions) ++(*exceptions)["SOCD_cleaning_invariant_violation"];
            }
        }
        ++totals->socd_chords_cleaned;
    }
    return ((step_idx & 1u) == 0u) ? cleaned : raw_mask;
}

std::uint8_t choose_policy_button(
    int policy, std::uint32_t& prng, const MatchRuntimeState& st,
    const ShotContent& content, std::uint64_t step_idx,
    AdversarialState* adv = nullptr, EpisodeCounters* totals = nullptr,
    SocdCheckContext* socd_ctx = nullptr,
    std::map<std::string, std::uint64_t>* exceptions = nullptr) {
    const auto& s = st.session;
    const auto p = s.phase;
    const auto& f = s.current.field;
    const std::uint8_t r = xorshift_step(prng);

    if (adv && (s.current.clock.remaining != adv->last_clock ||
                f.ball_owner != adv->last_owner || f.side != adv->last_side)) {
        adv->last_clock = s.current.clock.remaining;
        adv->last_owner = f.ball_owner;
        adv->last_side = f.side;
        adv->menu_cancels = 0u;
        adv->target_cancels = 0u;
        adv->menu_cursor_steps = 0u;
    }

    if (p == FieldSessionPhase::match_result_pending) {
        return 128u;
    }

    // Special-move submenu (attack or defense or keeper)
    if (s.special_move_context && s.special_move_context->menu &&
        s.special_move_context->menu->stage == SpecialMoveMenuStage::choosing) {
        const auto& menu = *s.special_move_context->menu;
        if (policy == 11 && adv) {
            if (totals) {
                if (menu.name_space == SpecialMoveNamespace::field_defense || f.side == 11u) {
                    ++totals->osc_away_area_defense;
                } else if (s.boundary_restart) {
                    const auto caller = s.boundary_restart->caller;
                    if (caller == BoundaryRestartCaller::corner) ++totals->osc_corner_kick;
                    else if (caller == BoundaryRestartCaller::goal_foul) ++totals->osc_penalty_kick;
                    else ++totals->osc_free_kick;
                } else if (s.recovery && s.recovery->ball_variant == 2u) {
                    ++totals->osc_aerial_high;
                } else if (s.recovery && s.recovery->ball_variant == 1u) {
                    ++totals->osc_aerial_low;
                }
            }
            if (adv->menu_cancels < 2u && menu.chooser.special_options.size() > 0u) {
                if (adv->menu_cursor_steps == 0u) {
                    ++adv->menu_cursor_steps;
                    return 4u; // Move into special option
                }
                if (adv->menu_cursor_steps == 1u) {
                    adv->menu_cursor_steps = 0u;
                    ++adv->menu_cancels;
                    adv->desired_attack = menu.action;
                    return 64u; // Rapid B-cancel back to caller menu
                }
            }
            if (!menu.chooser.special_options.empty()) {
                const std::size_t bucket = std::size_t(step_idx >> 3u);
                const std::size_t wanted = (bucket % 4u) == 3u
                    ? 0u
                    : (1u + (std::size_t(adv->menu_cancels + menu.actor_slot + bucket) % menu.chooser.special_options.size()));
                if (menu.chooser.cursor < wanted) return 4u;
                if (menu.chooser.cursor > wanted) return 8u;
            }
            return 128u;
        }
        if (policy == 8 && (r % 5u) == 0u) return 64u;
        if (policy == 12 && (step_idx % 4u) == 0u) {
            static constexpr std::array<std::uint8_t, 4> menu_chords{0x0Cu, 0xF0u, 0xC0u, 0x0Fu};
            const std::uint8_t raw_mask = menu_chords[(step_idx >> 2u) % menu_chords.size()];
            return verify_and_clean_socd_chord(raw_mask, step_idx, socd_ctx, totals, exceptions);
        }
        if ((policy == 3 || policy == 4 || policy == 9 || policy == 10 || policy == 12) &&
            !menu.chooser.special_options.empty()) {
            const std::size_t bucket = std::size_t(step_idx >> 3u);
            const std::size_t wanted = (bucket % 4u) == 3u
                ? 0u
                : (1u + (std::size_t(menu.actor_slot + bucket + (policy == 10 ? 1u : 0u)) % menu.chooser.special_options.size()));
            if (menu.chooser.cursor < wanted) return 4u;
            if (menu.chooser.cursor > wanted) return 8u;
        }
        if (menu.chooser.cursor != 0u && ((step_idx >> 3u) % 4u) == 3u) return 8u;
        return 128u;
    }

    // Original penalty shootout buttons
    if (s.original_penalty && classic_original_penalty_needs_buttons(s)) {
        if (policy == 11 && totals) ++totals->osc_penalty_kick;
        if (s.original_penalty->stage == ClassicOriginalPenaltyStage::order_menu) {
            if (policy == 12 && (step_idx % 4u) == 0u) {
                const std::uint8_t raw_mask = static_cast<std::uint8_t>((step_idx % 8u) == 0u ? 0x0Cu : 0xF0u);
                return verify_and_clean_socd_chord(raw_mask, step_idx, socd_ctx, totals, exceptions);
            }
            if ((policy == 8 || policy == 11) && (r % 4u) == 0u) return 4u;
            return 128u;
        }
        if (content.action_menu) {
            const std::uint8_t desired = static_cast<std::uint8_t>(7u + (r % 3u));
            static constexpr std::array<std::uint8_t, 4> bits{1u, 2u, 4u, 8u};
            std::uint8_t dir = 0u;
            for (std::size_t i = 0; i < 4u; ++i) {
                if (content.action_menu->directions[5][i] == desired) {
                    dir = bits[i];
                    break;
                }
            }
            if (!dir) {
                for (std::size_t i = 0; i < 4u; ++i) {
                    if (content.action_menu->directions[5][i] != 255u) {
                        dir = bits[i];
                        break;
                    }
                }
            }
            if (policy == 12 && (step_idx % 3u) == 0u) {
                const std::uint8_t socd = static_cast<std::uint8_t>((step_idx & 1u) ? 0x0Cu : 0x03u);
                const std::uint8_t raw_mask = static_cast<std::uint8_t>(0xF0u | socd | dir);
                return verify_and_clean_socd_chord(raw_mask, step_idx, socd_ctx, totals, exceptions);
            }
            if (dir) return static_cast<std::uint8_t>(128u | dir);
        }
        return 129u;
    }

    // Teammate chooser (one-two or pass target)
    if (p == FieldSessionPhase::field_one_two_partner) {
        if (policy == 11 && adv && adv->target_cancels < 1u) {
            if (adv->menu_cursor_steps == 0u) {
                ++adv->menu_cursor_steps;
                return 1u;
            }
            adv->menu_cursor_steps = 0u;
            ++adv->target_cancels;
            if (totals) ++totals->osc_one_two_cancel;
            return 64u;
        }
        if ((r % 3u) == 0u) return 1u;
        return 128u;
    }
    if (p == FieldSessionPhase::ordinary_human_pass_target) {
        if (st.target_chooser) {
            if (policy == 11 && adv && adv->target_cancels < 1u) {
                ++adv->target_cancels;
                if (totals) ++totals->osc_pass_cancel;
                return 64u;
            }
            if ((r % 3u) == 0u) return 4u;
            return 128u;
        }
        if (policy == 11 && adv && adv->target_cancels < 1u) {
            if (adv->menu_cursor_steps == 0u) {
                ++adv->menu_cursor_steps;
                return 1u;
            }
            adv->menu_cursor_steps = 0u;
            ++adv->target_cancels;
            if (totals) ++totals->osc_pass_cancel;
            return 64u;
        }
        if (policy == 9 && s.human_pass_cursor) {
            const unsigned cell = *s.human_pass_cursor;
            const unsigned col = cell / 12u;
            const unsigned row = cell % 12u;
            if (s.human_pass_steps >= 6u || (step_idx % 8u) == 7u || (col >= 16u && row >= 3u && row <= 8u)) {
                return 128u;
            }
            std::uint8_t dir = 0u;
            if (col < 17u) dir |= 1u;
            if (row < 4u) dir |= 4u;
            else if (row > 7u) dir |= 8u;
            return dir ? dir : std::uint8_t{128u};
        }
        if (policy == 6 && (r % 4u) == 0u) return 8u; // aim toward edge
        if ((step_idx % 4u) < 2u) return 1u;          // aim right toward goal
        return 128u;
    }

    // Boundary restart menus
    if (p == FieldSessionPhase::restart_options || p == FieldSessionPhase::restart_options_pending) {
        if ((policy == 6 || policy == 10) && (r % 3u) == 0u) return 4u;
        return 128u;
    }
    if (p == FieldSessionPhase::restart_formation_confirm) {
        const bool on_edit = s.boundary_restart && s.boundary_restart->cursor624 &&
            ((*s.boundary_restart->cursor624 & 64u) != 0u);
        if ((policy == 6 || policy == 8) && !on_edit && (r % 7u) == 0u) {
            return 4u; // occasionally open restart editor
        }
        if (on_edit && !(policy == 6 || policy == 8)) {
            return 4u;
        }
        return 128u;
    }
    if (p == FieldSessionPhase::restart_editor_options) {
        if (!(s.area_special_cursor & 64u)) return 4u; // move to DONE
        return 128u;
    }
    if (p == FieldSessionPhase::restart_editor_player) {
        return 64u; // back to options
    }
    if (p == FieldSessionPhase::restart_editor_move) {
        return 128u; // confirm move -> options
    }
    if (p == FieldSessionPhase::restart_action_poll || p == FieldSessionPhase::restart_goal_foul_choice) {
        if (s.action && (s.action->cursor & 128u) && (step_idx % 2u) == 1u) {
            return 128u;
        }
        const auto view = match_action_menu_view(s, content);
        if (view) {
            static constexpr std::array<std::uint8_t, 4> bits{1u, 2u, 4u, 8u};
            const std::size_t start = std::size_t(r) % 4u;
            for (std::size_t k = 0; k < 4u; ++k) {
                const std::size_t idx = (start + k) % 4u;
                if (view->directions[idx] != 255u) {
                    return bits[idx];
                }
            }
        }
        return 128u;
    }
    if (p == FieldSessionPhase::restart_taker_poll || p == FieldSessionPhase::restart_target_poll ||
        p == FieldSessionPhase::restart_target_choice || p == FieldSessionPhase::restart_foul_style_poll) {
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

    // Human attack or direct-keeper action menu
    if (p == FieldSessionPhase::human_action_menu) {
        if (policy == 13 && (step_idx % 9u) == 3u) {
            const std::uint8_t raw_mask = static_cast<std::uint8_t>((step_idx % 18u) == 3u ? 0x20u : 0x30u); // Start/Select pause cadence
            return verify_and_clean_socd_chord(raw_mask, step_idx, socd_ctx, totals, exceptions);
        }
        const auto view = match_action_menu_view(s, content);
        if (view) {
            if (view->kind == ClassicActionMenuKind::area_keeper_defense || f.side == 11u) {
                if (s.action && (s.action->cursor & 128u)) return 128u;
                const std::uint8_t wanted_gk = static_cast<std::uint8_t>(r % 2u);
                std::uint8_t dir = find_dir_for_action(*view, wanted_gk);
                if (!dir) dir = find_dir_for_action(*view, wanted_gk ^ 1u);
                if (!dir) {
                    for (std::uint8_t cand : {std::uint8_t{5}, std::uint8_t{6}, std::uint8_t{4}}) {
                        dir = find_dir_for_action(*view, cand);
                        if (dir) break;
                    }
                }
                if (!dir) {
                    static constexpr std::array<std::uint8_t, 4> bits{1u, 2u, 4u, 8u};
                    for (std::size_t k = 0; k < 4u; ++k) {
                        if (view->directions[k] != 255u) {
                            dir = bits[k];
                            break;
                        }
                    }
                }
                if (dir) return dir;
                return 128u;
            }
            std::uint8_t desired = 255u;
            const std::uint16_t carrier_stamina = f.roster[f.ball_owner].stamina;
            if (policy == 0) desired = (f.ball_x >= 176u && (r % 4u) != 0u) ? 0u : 2u;       // dribble, shoot in box
            else if (policy == 1) desired = 1u;                             // pass
            else if (policy == 2) desired = 3u;                             // one-two
            else if (policy == 3) desired = ((r % 5u) == 0u || carrier_stamina < 120u) ? std::uint8_t{1u} : std::uint8_t{0u}; // shoot (+fallback)
            else if (policy == 4) desired = (f.ball_x >= 176u && (r % 4u) != 0u && carrier_stamina >= 120u) ? 0u : 1u;   // area pass/shot
            else if (policy == 5) desired = 0u;
            else if (policy == 6) desired = 1u;                             // pass to edge
            else if (policy == 7) desired = (r % 2u) ? 0u : 1u;
            else if (policy == 9) {
                desired = ((f.ball_x >= 176u || (s.recovery && s.recovery->ball_variant != 0u)) &&
                           (r % 4u) != 0u && carrier_stamina >= 120u) ? 0u : 1u;
            }
            else if (policy == 10 || policy == 11 || policy == 12 || policy == 13) {
                if ((policy == 12 || policy == 13) && (step_idx % 5u) == 0u) {
                    const std::uint8_t raw_mask = static_cast<std::uint8_t>((step_idx % 10u) == 0u ? 0xF3u : 0xCCu);
                    return verify_and_clean_socd_chord(raw_mask, step_idx, socd_ctx, totals, exceptions);
                }
                if (policy == 11 && adv && adv->menu_cancels > 0u && adv->menu_cancels < 2u) {
                    desired = adv->desired_attack;
                } else if ((f.ball_x >= 176u || (policy == 13 && s.recovery && s.recovery->ball_variant != 0u)) &&
                           (r % 4u) != 0u && carrier_stamina >= 120u) desired = 0u;
                else desired = static_cast<std::uint8_t>((carrier_stamina < 120u && (r % 4u) == 0u) ? 1u : (r % 4u));
            }
            else desired = static_cast<std::uint8_t>(r % 4u);

            std::uint8_t dir = find_dir_for_action(*view, desired);
            if (!dir) {
                for (std::uint8_t cand : {std::uint8_t{1}, std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{6}, std::uint8_t{4}}) {
                    dir = find_dir_for_action(*view, cand);
                    if (dir) break;
                }
            }
            if (!dir) {
                static constexpr std::array<std::uint8_t, 4> bits{1u, 2u, 4u, 8u};
                for (std::size_t k = 0; k < 4u; ++k) {
                    if (view->directions[k] != 255u) {
                        dir = bits[k];
                        break;
                    }
                }
            }
            if (s.action && (s.action->cursor & 128u) &&
                ((step_idx % 2u) == 1u || s.action->action == desired)) {
                return 128u;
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
            if ((step_idx % 12u) == 5u) return 64u;
        }
        if (policy == 3 && f.ball_x >= 148u && (step_idx % 8u) == 4u) {
            return 64u;
        }
        if (policy == 4 && f.ball_x >= 176u && (step_idx % 6u) == 3u) {
            return 64u;
        }
        if (policy == 9) {
            if (f.ball_x >= 132u && f.ball_x < 176u && (step_idx % 10u) == 4u) return 64u;
            if (f.ball_x >= 176u && (step_idx % 6u) == 3u) return 64u;
        }
        if ((policy == 10 || policy == 11) && f.ball_x >= 112u && (step_idx % 20u) == 10u) {
            return 64u;
        }
        if (policy == 12 || policy == 13) {
            if ((step_idx % 4u) == 2u) {
                static constexpr std::array<std::uint8_t, 8> socd_chords{
                    0x03u, 0x0Cu, 0x0Fu, 0x30u, 0x20u, 0xF0u, 0xF3u, 0xFFu};
                const std::uint8_t raw_mask = socd_chords[(r + step_idx) % socd_chords.size()];
                return verify_and_clean_socd_chord(raw_mask, step_idx, socd_ctx, totals, exceptions);
            }
            if (f.ball_x >= 132u && (step_idx % 10u) == 5u) {
                return 64u;
            }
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

void record_stop(
    std::map<std::string, StopSample>& stops,
    const MatchStepResult& step_res,
    const MatchRuntimeState& rt,
    int stage1, int policy, std::uint32_t seed) {
    const auto phase_u = static_cast<unsigned>(rt.session.phase);
    const char* cap = capability_name(*step_res.unsupported);
    std::ostringstream key;
    key << cap << "|" << phase_u << "|" << step_res.diagnostic;
    auto& rec = stops[key.str()];
    if (rec.count == 0) {
        rec.capability = cap;
        rec.phase = phase_u;
        rec.diagnostic = step_res.diagnostic;
        rec.first_stage = static_cast<unsigned>(stage1);
        rec.first_policy = policy_name(policy);
        rec.first_seed = seed;
        rec.first_seq = rt.last_sequence;
        rec.side = rt.session.current.field.side;
        rec.ball_owner = rt.session.current.field.ball_owner;
        rec.ball_x = rt.session.current.field.ball_x;
        rec.ball_y = rt.session.current.field.ball_y;
        rec.clock_remaining = rt.session.current.clock.remaining;
        rec.menu_route = rt.session.action ? int(rt.session.action->menu_route) : -1;
        rec.action = rt.session.action ? int(rt.session.action->action) : -1;
        rec.selected_defenders = rt.session.current.field.selected_defenders;
    }
    ++rec.count;
}

bool match_events_equal(const std::vector<MatchEvent>& a, const std::vector<MatchEvent>& b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].presentation.kind != b[i].presentation.kind ||
            a[i].presentation.id != b[i].presentation.id ||
            a[i].presentation.slot != b[i].presentation.slot) {
            return false;
        }
    }
    return true;
}

std::string serialize_session_bytes(const PhaseSessionState& s) {
    std::ostringstream out(std::ios::binary);
    write_phase_session(out, s);
    return out.str();
}

void verify_save_corruption_atomicity(
    const MatchRuntimeState& baseline_rt,
    const std::string& raw1,
    const std::string& sraw1,
    const MatchContentIdentity& identity,
    std::size_t cat,
    std::uint32_t prng,
    EpisodeCounters& totals,
    std::map<std::string, std::uint64_t>& exceptions) {
    auto target_rt = std::make_unique<MatchRuntimeState>(baseline_rt);
    auto target_sess = std::make_unique<PhaseSessionState>(baseline_rt.session);

    auto expect_match_reject = [&](const std::string& label, const std::string& bad, const MatchContentIdentity& id) {
        std::istringstream in(bad, std::ios::binary);
        bool rejected = false;
        try {
            *target_rt = load_match_save(in, id);
        } catch (const std::exception&) {
            rejected = true;
        }
        if (!rejected) {
            ++exceptions["CORRUPT_CMJMATCH_accepted_" + label];
            return false;
        }
        std::ostringstream check_out(std::ios::binary);
        write_match_save(check_out, *target_rt, identity);
        if (check_out.str() != raw1) {
            ++exceptions["CORRUPT_CMJMATCH_mutated_state_" + label];
            return false;
        }
        ++totals.save_corruption_checks;
        return true;
    };

    auto expect_sess_reject = [&](const std::string& label, const std::string& bad) {
        std::istringstream in(bad, std::ios::binary);
        bool rejected = false;
        try {
            auto loaded = load_phase_session(in);
            if (in.peek() != std::char_traits<char>::eof()) {
                throw std::invalid_argument("Trailing session bytes");
            }
            *target_sess = std::move(loaded);
        } catch (const std::exception&) {
            rejected = true;
        }
        if (!rejected) {
            ++exceptions["CORRUPT_CMJSESSION_accepted_" + label];
            return false;
        }
        if (serialize_session_bytes(*target_sess) != sraw1) {
            ++exceptions["CORRUPT_CMJSESSION_mutated_state_" + label];
            return false;
        }
        ++totals.save_corruption_checks;
        return true;
    };

    // 1) CMJMATCH structural + arbitrary byte-offset mutations (all protected by header + CRC32)
    if (raw1.size() >= 32u) {
        {
            std::string bad = raw1; bad[0] ^= 0x13u; // Magic
            if (!expect_match_reject("magic", bad, identity)) return;
        }
        {
            std::string bad = raw1; bad[8] = static_cast<char>(255); // Version
            if (!expect_match_reject("version", bad, identity)) return;
        }
        {
            std::string bad = raw1; bad[13] ^= 0xFFu; // Checksum CRC32
            if (!expect_match_reject("checksum", bad, identity)) return;
        }
        {
            std::string bad = raw1; bad[9] ^= 0x01u; // Payload length
            if (!expect_match_reject("length", bad, identity)) return;
        }
        {
            MatchContentIdentity wrong_id = identity; wrong_id[0] ^= 0x01u;
            if (!expect_match_reject("identity", raw1, wrong_id)) return;
        }
        for (const std::size_t cut : {std::size_t{0}, std::size_t{16}, raw1.size() / 2u, raw1.size() - 1u}) {
            if (!expect_match_reject("trunc_" + std::to_string(cut), raw1.substr(0, cut), identity)) return;
        }
        if (!expect_match_reject("trailing", raw1 + std::string(1, '\x5a'), identity)) return;
        for (int probe = 0; probe < 6; ++probe) {
            const std::uint8_t step = xorshift_step(prng);
            const std::size_t off = (static_cast<std::size_t>(prng) ^ (static_cast<std::size_t>(step) << 8u)) % raw1.size();
            std::string bad = raw1;
            bad[off] ^= static_cast<char>((step | 1u) & 0xFFu);
            if (!expect_match_reject("offset_" + std::to_string(off), bad, identity)) return;
        }
    }

    // 2) CMJSESSION envelope, magic, version, truncation, trailing & inner version/flag mutations
    if (sraw1.size() >= 32u) {
        {
            std::string bad = sraw1; bad[0] ^= 0x07u;
            if (!expect_sess_reject("magic", bad)) return;
        }
        {
            std::string bad = sraw1; bad[10] = static_cast<char>(255);
            if (!expect_sess_reject("version_255", bad)) return;
        }
        {
            std::string bad = sraw1; bad[10] = static_cast<char>(0);
            if (!expect_sess_reject("version_0", bad)) return;
        }
        for (const std::size_t cut : {std::size_t{0}, std::size_t{11}, sraw1.size() / 2u, sraw1.size() - 1u}) {
            if (!expect_sess_reject("trunc_" + std::to_string(cut), sraw1.substr(0, cut))) return;
        }
        if (!expect_sess_reject("trailing", sraw1 + std::string(1, '\x00'))) return;
        const auto inner = sraw1.rfind("CMJSESSION");
        if (inner != std::string::npos && inner + 11u < sraw1.size()) {
            std::string bad_magic = sraw1; bad_magic[inner] ^= 0x01u;
            if (!expect_sess_reject("inner_magic", bad_magic)) return;
            std::string bad_ver = sraw1; bad_ver[inner + 10u] = static_cast<char>(254);
            if (!expect_sess_reject("inner_version", bad_ver)) return;
        }
        const auto fld = sraw1.rfind("CMJFIELD");
        if (fld != std::string::npos && fld + 9u < sraw1.size()) {
            std::string bad_fld = sraw1; bad_fld[fld] ^= 0x01u;
            if (!expect_sess_reject("field_magic", bad_fld)) return;
        }
    }

    if (cat < totals.corrupt_by_category.size()) ++totals.corrupt_by_category[cat];
}

void verify_mid_duel_save_resume(
    const MatchRuntimeState& rt,
    const MatchContent& content,
    const MatchContentIdentity& identity,
    int policy,
    std::uint32_t prng,
    std::uint64_t step_idx,
    const AdversarialState& adv_snapshot,
    EpisodeCounters& totals,
    std::map<std::string, std::uint64_t>& exceptions) {
    try {
        const std::size_t cat = classify_phase_category(rt.session);
        std::ostringstream out(std::ios::binary);
        write_match_save(out, rt, identity);
        const std::string raw1 = out.str();
        std::istringstream in(raw1, std::ios::binary);
        auto loaded_match = std::make_unique<MatchRuntimeState>(load_match_save(in, identity));
        std::ostringstream out2(std::ios::binary);
        write_match_save(out2, *loaded_match, identity);
        if (out2.str() != raw1) {
            ++exceptions["CMJMATCH_roundtrip_mismatch_phase_" + std::to_string(unsigned(rt.session.phase))];
            return;
        }

        // CMJSESSION roundtrip + spliced runtime clone check
        const std::string sraw1 = serialize_session_bytes(rt.session);
        std::istringstream sin(sraw1, std::ios::binary);
        auto loaded_session = std::make_unique<PhaseSessionState>(load_phase_session(sin));
        const std::string sraw2 = serialize_session_bytes(*loaded_session);
        if (sraw2 != sraw1) {
            ++exceptions["CMJSESSION_roundtrip_mismatch_phase_" + std::to_string(unsigned(rt.session.phase))];
            return;
        }
        if (cat < totals.corrupt_by_category.size() &&
            (totals.corrupt_by_category[cat] == 0u || (totals.save_resume_checks % 32u) == 0u)) {
            verify_save_corruption_atomicity(rt, raw1, sraw1, identity, cat, prng, totals, exceptions);
        }
        auto loaded_from_sess = std::make_unique<MatchRuntimeState>(rt);
        loaded_from_sess->session = std::move(*loaded_session);

        // Step live clone, loaded CMJMATCH, and loaded CMJSESSION forward up to 8 steps with identical inputs.
        auto live_clone = std::make_unique<MatchRuntimeState>(rt);
        ClientButtons b_live, b_match, b_sess;
        std::uint32_t prng_live = prng, prng_match = prng, prng_sess = prng;
        AdversarialState adv_live = adv_snapshot, adv_match = adv_snapshot, adv_sess = adv_snapshot;
        for (int k = 0; k < 8; ++k) {
            if (live_clone->session.phase == FieldSessionPhase::restart_tactics ||
                loaded_match->session.phase == FieldSessionPhase::restart_tactics ||
                loaded_from_sess->session.phase == FieldSessionPhase::restart_tactics) {
                break;
            }
            const std::uint8_t m1 = choose_policy_button(policy, prng_live, *live_clone, *content.data, step_idx + static_cast<std::uint64_t>(k), &adv_live, nullptr);
            const std::uint8_t m2 = choose_policy_button(policy, prng_match, *loaded_match, *content.data, step_idx + static_cast<std::uint64_t>(k), &adv_match, nullptr);
            const std::uint8_t m3 = choose_policy_button(policy, prng_sess, *loaded_from_sess, *content.data, step_idx + static_cast<std::uint64_t>(k), &adv_sess, nullptr);
            if (m1 != m2 || m1 != m3) {
                ++exceptions["SAVE_resume_button_divergence"];
                return;
            }
            b_live.clear(); b_match.clear(); b_sess.clear();
            if (m1) { b_live.press(m1); b_match.press(m1); b_sess.press(m1); }
            const auto s1 = b_live.take(*live_clone);
            const auto s2 = b_match.take(*loaded_match);
            const auto s3 = b_sess.take(*loaded_from_sess);
            if (!classic_host_can_step(live_clone->session, s1.pressed)) break;
            const bool ack1 = is_placeholder_presentation_pending(live_clone->session);
            const bool ack2 = is_placeholder_presentation_pending(loaded_match->session);
            const bool ack3 = is_placeholder_presentation_pending(loaded_from_sess->session);
            if (ack1 != ack2 || ack1 != ack3) {
                ++exceptions["SAVE_resume_ack_divergence"];
                return;
            }
            const auto in1 = client_input(*live_clone, s1.held, s1.pressed, ack1);
            const auto in2 = client_input(*loaded_match, s2.held, s2.pressed, ack2);
            const auto in3 = client_input(*loaded_from_sess, s3.held, s3.pressed, ack3);
            auto r1 = std::make_unique<MatchStepResult>(step_match(*live_clone, in1, content));
            auto r2 = std::make_unique<MatchStepResult>(step_match(*loaded_match, in2, content));
            auto r3 = std::make_unique<MatchStepResult>(step_match(*loaded_from_sess, in3, content));
            if (bool(r1->unsupported) != bool(r2->unsupported) || r1->diagnostic != r2->diagnostic ||
                bool(r1->unsupported) != bool(r3->unsupported) || r1->diagnostic != r3->diagnostic) {
                ++exceptions["SAVE_resume_step_error_divergence"];
                return;
            }
            if (!match_events_equal(r1->events, r2->events) || !match_events_equal(r1->events, r3->events)) {
                ++exceptions["SAVE_resume_events_divergence_phase_" + std::to_string(unsigned(live_clone->session.phase))];
                return;
            }
            if (r1->unsupported) break;
            *live_clone = std::move(r1->state);
            *loaded_match = std::move(r2->state);
            *loaded_from_sess = std::move(r3->state);
            std::ostringstream o1(std::ios::binary), o2(std::ios::binary), o3(std::ios::binary);
            write_match_save(o1, *live_clone, identity);
            write_match_save(o2, *loaded_match, identity);
            write_match_save(o3, *loaded_from_sess, identity);
            if (o1.str() != o2.str() || o1.str() != o3.str()) {
                ++exceptions["CMJMATCH_resume_state_divergence_phase_" + std::to_string(unsigned(live_clone->session.phase))];
                return;
            }
            if (serialize_session_bytes(live_clone->session) != serialize_session_bytes(loaded_match->session) ||
                serialize_session_bytes(live_clone->session) != serialize_session_bytes(loaded_from_sess->session)) {
                ++exceptions["CMJSESSION_resume_state_divergence_phase_" + std::to_string(unsigned(live_clone->session.phase))];
                return;
            }
        }
        ++totals.save_resume_checks;
        ++totals.cmjsession_resume_checks;
        if (cat < totals.save_by_category.size()) ++totals.save_by_category[cat];
    } catch (const std::exception& ex) {
        ++exceptions[std::string("SAVE_resume: ") + ex.what()];
    }
}

struct TemporaryReplayDir {
    std::filesystem::path path;
    explicit TemporaryReplayDir(std::uint64_t tag) {
        const auto base = std::filesystem::weakly_canonical(std::filesystem::temp_directory_path());
        static std::uint64_t serial = 0;
        path = base / ("captain-fuzz-replay-" + std::to_string(tag) + "-" + std::to_string(++serial));
    }
    ~TemporaryReplayDir() {
        std::error_code ec;
        if (!path.empty()) std::filesystem::remove_all(path, ec);
    }
};

void verify_replay_theater_lockstep(
    const MatchRuntimeState& start,
    const MatchContent& content,
    const MatchContentIdentity& identity,
    int policy,
    std::uint32_t seed,
    int window_steps,
    EpisodeCounters& totals,
    std::map<std::string, std::uint64_t>& exceptions) {
    try {
        TemporaryReplayDir temp_dir(static_cast<std::uint64_t>(seed) ^ start.last_sequence);
        auto cur = std::make_unique<MatchRuntimeState>(start);
        std::uint32_t prng = seed ? seed : 1u;
        ClientButtons buttons;
        AdversarialState adv{};
        std::vector<ClientButtonSample> recorded_samples;
        std::vector<std::uint64_t> recorded_seqs;
        recorded_samples.reserve(static_cast<std::size_t>(window_steps));
        recorded_seqs.reserve(static_cast<std::size_t>(window_steps));

        auto rec = std::make_unique<ClassicMatchRecording>(temp_dir.path, *cur, identity);
        for (int s = 0; s < window_steps; ++s) {
            if (cur->session.phase == FieldSessionPhase::restart_tactics ||
                cur->session.phase == FieldSessionPhase::match_result_pending) {
                break;
            }
            const std::uint8_t mask = choose_policy_button(
                policy, prng, *cur, *content.data, static_cast<std::uint64_t>(s), &adv, nullptr);
            buttons.clear();
            if (mask) buttons.press(mask);
            const auto sample = buttons.take(*cur);
            if (!classic_host_can_step(cur->session, sample.pressed)) break;
            const auto inp = client_input(*cur, sample.held, sample.pressed, true);
            auto res = std::make_unique<MatchStepResult>(step_match(*cur, inp, content));
            if (res->unsupported) break;
            *cur = std::move(res->state);
            rec->accepted(sample, *cur);
            recorded_samples.push_back(sample);
            recorded_seqs.push_back(cur->last_sequence);
        }
        if (recorded_samples.size() < 4u) {
            return;
        }

        const std::size_t mid_idx = recorded_samples.size() / 2u;
        const std::uint64_t mid_seq = recorded_seqs[mid_idx];

        // Replay once cleanly on a fresh start clone to capture exact midpoint CMJMATCH bytes.
        auto mid_clone = std::make_unique<MatchRuntimeState>(start);
        for (std::size_t i = 0; i <= mid_idx; ++i) {
            const auto inp = client_input(*mid_clone, recorded_samples[i].held, recorded_samples[i].pressed, true);
            auto res = std::make_unique<MatchStepResult>(step_match(*mid_clone, inp, content));
            if (res->unsupported) {
                ++exceptions["REPLAY_midpoint_unexpected_stop"];
                return;
            }
            *mid_clone = std::move(res->state);
        }
        std::ostringstream mid_stream(std::ios::binary);
        write_match_save(mid_stream, *mid_clone, identity);
        const std::string mid_bytes = mid_stream.str();

        std::ostringstream end_stream(std::ios::binary);
        write_match_save(end_stream, *cur, identity);
        const std::string end_bytes = end_stream.str();

        rec->save("end.cmjmatch", *cur);
        rec.reset();

        // Construct ClassicMatchPlayback (which verifies end.cmjmatch bitwise across full playback).
        auto playback = std::make_unique<ClassicMatchPlayback>(temp_dir.path, content, identity);
        if (playback->legacy_recorded_rules()) {
            ++exceptions["REPLAY_legacy_rules_triggered"];
            return;
        }
        playback->control(PlaybackControl::last);
        playback->control(PlaybackControl::backward_second);
        playback->control(PlaybackControl::forward_second);
        playback->seek(mid_seq);
        std::ostringstream seek_stream(std::ios::binary);
        write_match_save(seek_stream, playback->state(), identity);
        if (seek_stream.str() != mid_bytes) {
            ++exceptions["REPLAY_seek_midpoint_divergence_phase_" + std::to_string(unsigned(mid_clone->session.phase))];
            return;
        }

        // Mid-replay CMJMATCH resume through remaining recorded ClientButtonSamples.
        std::istringstream resume_in(seek_stream.str(), std::ios::binary);
        auto resumed = std::make_unique<MatchRuntimeState>(load_match_save(resume_in, identity));
        for (std::size_t i = mid_idx + 1u; i < recorded_samples.size(); ++i) {
            const auto inp = client_input(*resumed, recorded_samples[i].held, recorded_samples[i].pressed, true);
            auto res = std::make_unique<MatchStepResult>(step_match(*resumed, inp, content));
            if (res->unsupported) {
                ++exceptions["REPLAY_resume_step_stop_" + res->diagnostic];
                return;
            }
            *resumed = std::move(res->state);
        }
        std::ostringstream resumed_end(std::ios::binary);
        write_match_save(resumed_end, *resumed, identity);
        if (resumed_end.str() != end_bytes) {
            ++exceptions["REPLAY_mid_cmjmatch_resume_divergence"];
            return;
        }
        ++totals.replay_lockstep_checks;
        totals.replay_steps_verified += recorded_samples.size();
    } catch (const std::exception& ex) {
        ++exceptions[std::string("REPLAY_lockstep: ") + ex.what()];
    }
}

void apply_halftime_tactics_and_subs(
    MatchRuntimeState& rt,
    int policy,
    std::uint8_t step_seed,
    EpisodeCounters& totals,
    std::map<std::string, std::uint64_t>& exceptions) {
    try {
        auto shape = rt.session.current.field.teams[0];
        shape.formation = static_cast<std::uint8_t>((shape.formation + 1u + (step_seed & 1u)) % 4u);
        shape.defense_tactic = static_cast<std::uint8_t>((shape.defense_tactic + 1u) % 3u);
        rt.session.current.field = apply_classic_team_tactics(rt.session.current.field, 0u, shape);
        ++totals.tactics_changed;

        // Swap two active outfield slots (1..10) on all stages/acts
        const std::uint8_t slot_a = static_cast<std::uint8_t>(1u + (step_seed % 5u));
        const std::uint8_t slot_b = static_cast<std::uint8_t>(6u + ((step_seed >> 2u) % 5u));
        const auto pre_a = rt.session.current.field.roster[slot_a];
        const auto pre_b = rt.session.current.field.roster[slot_b];
        const auto pre_gk = rt.session.current.field.roster[0];
        rt.session.current.field = swap_classic_active_outfield_slots(rt.session.current.field, slot_a, slot_b, false);
        if (rt.session.current.field.roster[slot_a].type != pre_b.type ||
            rt.session.current.field.roster[slot_a].stamina != pre_b.stamina ||
            rt.session.current.field.roster[slot_a].level != pre_b.level ||
            rt.session.current.field.roster[slot_b].type != pre_a.type ||
            rt.session.current.field.roster[slot_b].stamina != pre_a.stamina ||
            rt.session.current.field.roster[slot_b].level != pre_a.level ||
            rt.session.current.field.roster[0].type != pre_gk.type ||
            rt.session.current.field.roster[0].stamina != pre_gk.stamina) {
            ++exceptions["SUB_SWAP_invariant_mismatch"];
            return;
        }
        ++totals.slot_swaps_applied;

        // Apply up to 3 bench substitutions when campaign == 2 (stages 17..34)
        if (rt.session.campaign && rt.session.campaign->reserves &&
            rt.session.experience && rt.session.experience->campaign == 2u) {
            ClassicBenchState bench{};
            bench.campaign = rt.session.experience->campaign;
            for (std::size_t b = 0; b < 10u; ++b) {
                const auto& r = (*rt.session.campaign->reserves)[b];
                bench.slots[b] = ClassicBenchEntry{r.type, r.level, r.stamina};
            }
            // Outfield sub
            for (std::size_t b = 0; b < 8u; ++b) {
                const std::uint8_t active_slot = static_cast<std::uint8_t>(1u + (b % 10u));
                if (is_classic_bench_slot_eligible(bench, active_slot, b)) {
                    const auto before_used = bench.substitutions_used;
                    const auto gk_before = rt.session.current.field.roster[0];
                    const auto sub = substitute_classic_bench_player(rt.session.current.field, bench, active_slot, b);
                    if (sub.field.roster[active_slot].type != sub.incoming_type ||
                        sub.field.roster[active_slot].stamina != sub.incoming_stamina ||
                        sub.bench.slots[b].type != sub.outgoing_type ||
                        sub.bench.slots[b].stamina != sub.outgoing_stamina ||
                        sub.bench.substitutions_used != static_cast<std::uint8_t>(before_used + 1u) ||
                        sub.bench.substitutions_used > 3u ||
                        sub.field.roster[0].type != gk_before.type ||
                        sub.field.roster[0].stamina != gk_before.stamina) {
                        ++exceptions["SUB_BENCH_outfield_invariant_mismatch"];
                        return;
                    }
                    rt.session.current.field = sub.field;
                    bench = sub.bench;
                    ++totals.subs_applied;
                    if ((policy != 10 && policy != 11) || bench.substitutions_used >= 2u) break;
                }
            }
            // Also test GK bench sub on policies 10, 11 & 13
            if ((policy == 10 || policy == 11 || policy == 13) && is_classic_bench_slot_eligible(bench, 0u, 8u)) {
                const auto sub = substitute_classic_bench_player(rt.session.current.field, bench, 0u, 8u);
                if (sub.field.roster[0].type != sub.incoming_type ||
                    sub.field.roster[0].stamina != sub.incoming_stamina ||
                    sub.bench.substitutions_used > 3u) {
                    ++exceptions["SUB_BENCH_gk_invariant_mismatch"];
                    return;
                }
                rt.session.current.field = sub.field;
                bench = sub.bench;
                ++totals.subs_applied;
            }
            for (std::size_t b = 0; b < 10u; ++b) {
                (*rt.session.campaign->reserves)[b].type = bench.slots[b].type;
                (*rt.session.campaign->reserves)[b].level = bench.slots[b].level;
                (*rt.session.campaign->reserves)[b].stamina = bench.slots[b].stamina;
            }
        }
    } catch (const std::exception& ex) {
        ++exceptions[std::string("halftime_tactics_subs: ") + ex.what()];
    }
}

void validate_password_for_session(
    const PhaseSessionState& s,
    const ShotContent& base_data,
    const ClassicOriginalPasswordContent& pwd_content,
    std::uint16_t retries,
    EpisodeCounters& totals,
    std::map<std::string, std::uint64_t>& exceptions) {
    if (!s.experience || !base_data.classic_progression || !base_data.experience || !base_data.classic_fixtures) return;
    const auto stage = s.experience->opponent_stage;
    if (stage >= 34u) return;
    try {
        ClassicCampaignState camp{};
        camp.current_stage = stage;
        camp.retries = retries;
        const std::uint8_t act = base_data.classic_progression->campaign_by_stage[stage];
        for (std::size_t i = 0; i < 10u; ++i) {
            camp.campaign_xp[act][i] = s.experience->totals[i];
        }
        // Validate CMJCAMP1 roundtrip
        const auto camp_bytes = serialize_classic_campaign(camp);
        const auto camp_loaded = deserialize_classic_campaign(camp_bytes);
        if (camp_loaded.current_stage != stage || camp_loaded.campaign_xp[act] != camp.campaign_xp[act]) {
            ++exceptions["CMJCAMP1_roundtrip_mismatch_stage_" + std::to_string(unsigned(stage))];
            return;
        }
        const std::uint8_t mode446 = s.recovery ? s.recovery->game_mode : std::uint8_t{0};
        const std::uint8_t misugi44d = (s.campaign && s.campaign->misugi44d) ? *s.campaign->misugi44d : std::uint8_t{0};
        const std::array<std::uint8_t, 2> entropy{
            static_cast<std::uint8_t>((stage * 16u) & 0x60u),
            static_cast<std::uint8_t>((stage * 17u) & 0xF0u)
        };
        const auto symbols = encode_classic_campaign_original_password(
            camp, *base_data.classic_progression, pwd_content, entropy, mode446, misugi44d);
        ClassicOriginalCampaignContinueState restored{};
        if (!apply_classic_original_password(
                restored, symbols, pwd_content, *base_data.classic_progression,
                *base_data.experience, *base_data.classic_fixtures)) {
            ++exceptions["CMJPWD01_rejected_valid_stage_" + std::to_string(unsigned(stage))];
            return;
        }
        const std::uint8_t expected_mode = mode446 >= pwd_content.mode_threshold ? pwd_content.restored_mode : std::uint8_t{0};
        if (restored.campaign.current_stage != stage ||
            restored.campaign_act != act ||
            restored.opponent_team != static_cast<std::uint8_t>(stage + 3u) ||
            restored.misugi44d != misugi44d ||
            restored.flags448 != (retries & 1u) ||
            restored.mode446 != expected_mode) {
            ++exceptions["CMJPWD01_metadata_mismatch_stage_" + std::to_string(unsigned(stage))];
            return;
        }
        // Check 02:A86E reserve population boundary (empty < 16, populated >= 16)
        if (stage < 16u) {
            for (const auto& r : restored.reserve_players) {
                if (r.type != 0u || r.level != 0u) {
                    ++exceptions["CMJPWD01_nonempty_reserves_before_16"];
                    return;
                }
            }
        } else {
            for (std::size_t i = 0; i < 10u; ++i) {
                if (restored.reserve_players[i].type != base_data.classic_fixtures->home_seeds[35u + i]) {
                    ++exceptions["CMJPWD01_reserve_type_mismatch_stage_" + std::to_string(unsigned(stage))];
                    return;
                }
            }
        }
        // Check atomic checksum corruption rejection
        auto bad_symbols = symbols;
        bad_symbols[3] = static_cast<std::uint8_t>((bad_symbols[3] + 1u) & 63u);
        const auto before_stage = restored.campaign.current_stage;
        if (apply_classic_original_password(
                restored, bad_symbols, pwd_content, *base_data.classic_progression,
                *base_data.experience, *base_data.classic_fixtures)) {
            ++exceptions["CMJPWD01_accepted_corrupted_checksum"];
            return;
        }
        if (restored.campaign.current_stage != before_stage) {
            ++exceptions["CMJPWD01_mutated_on_bad_checksum"];
            return;
        }
        ++totals.password_checks;
    } catch (const std::exception& ex) {
        ++exceptions[std::string("CMJPWD01_validate: ") + ex.what()];
    }
}

bool is_mid_duel_or_interesting_phase(const MatchRuntimeState& rt) noexcept {
    const auto p = rt.session.phase;
    if (rt.session.special_move_context && rt.session.special_move_context->menu) return true;
    if (rt.defense_menu && rt.defense_menu->stage == MatchDefenseStage::polling) return true;
    if (rt.session.original_penalty) return true;
    switch (p) {
        case FieldSessionPhase::human_action_menu:
        case FieldSessionPhase::ordinary_human_pass_target:
        case FieldSessionPhase::shot_flight_pending:
        case FieldSessionPhase::keeper_presentation_pending:
        case FieldSessionPhase::keeper_area_prepared:
        case FieldSessionPhase::keeper_area_defense_poll:
        case FieldSessionPhase::restart_formation_confirm:
        case FieldSessionPhase::restart_action_poll:
        case FieldSessionPhase::restart_goal_foul_choice:
        case FieldSessionPhase::observed_interval_stamina:
            return true;
        default:
            return false;
    }
}

void run_pk_from_snapshot(
    const MatchRuntimeState& pk_snapshot,
    const MatchContent& content,
    const MatchContentIdentity& identity,
    int stage1,
    int policy,
    std::map<std::string, StopSample>& stops,
    std::map<std::string, std::uint64_t>& exceptions,
    EpisodeCounters& totals) {
    bool got_5pair = false;
    bool got_sudden_death = false;
    for (int attempt = 0; attempt < 40 && !(got_5pair && got_sudden_death); ++attempt) {
        auto rt = std::make_unique<MatchRuntimeState>(pk_snapshot);
        rt->demo_rng = static_cast<std::uint32_t>(0x13579BDFu ^ (unsigned(stage1) * 2654435761u) ^ (unsigned(attempt + 1) * 1597334677u));
        if (!rt->demo_rng) rt->demo_rng = 1u;
        std::uint32_t prng = rt->demo_rng;
        ClientButtons buttons;
        SocdCheckContext socd_ctx = make_socd_check_context();
        bool reached_sd = false;
        bool checked_mid_pk_save = false;

        for (int s = 0; s < 600; ++s) {
            ++totals.steps;
            if (rt->session.original_penalty) ++totals.penalties_entered;
            if (rt->session.original_penalty && rt->session.original_penalty->stage == ClassicOriginalPenaltyStage::sudden_death_presentation) {
                reached_sd = true;
            }
            if (!checked_mid_pk_save && rt->session.original_penalty &&
                rt->session.original_penalty->stage == ClassicOriginalPenaltyStage::action_menu) {
                verify_mid_duel_save_resume(*rt, content, identity, policy, prng, static_cast<std::uint64_t>(s), AdversarialState{}, totals, exceptions);
                checked_mid_pk_save = true;
            }
            if (rt->session.phase == FieldSessionPhase::match_result_pending) {
                verify_mid_duel_save_resume(*rt, content, identity, policy, prng, static_cast<std::uint64_t>(s), AdversarialState{}, totals, exceptions);
                ++totals.fulltimes;
                if (reached_sd) {
                    got_sudden_death = true;
                    ++totals.pk_episodes_sudden_death;
                } else {
                    got_5pair = true;
                    ++totals.pk_episodes_5pair;
                }
                // Step 521 summary -> completion
                for (int c = 0; c < 4; ++c) {
                    if (rt->session.phase != FieldSessionPhase::match_result_pending) break;
                    if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                        ++totals.endings_reached;
                        break;
                    }
                    buttons.clear(); buttons.press(128u);
                    const auto smp = buttons.take(*rt);
                    if (!classic_host_can_step(rt->session, smp.pressed)) break;
                    const bool ack = is_placeholder_presentation_pending(rt->session);
                    const auto inp = client_input(*rt, smp.held, smp.pressed, ack);
                    auto res = std::make_unique<MatchStepResult>(step_match(*rt, inp, content));
                    if (res->unsupported) {
                        record_stop(stops, *res, *rt, stage1, policy, prng);
                        break;
                    }
                    *rt = std::move(res->state);
                }
                break;
            }
            const std::uint8_t mask = choose_policy_button(
                policy, prng, *rt, *content.data, static_cast<std::uint64_t>(s),
                nullptr, &totals, &socd_ctx, &exceptions);
            buttons.clear();
            if (mask) buttons.press(mask);
            const auto smp = buttons.take(*rt);
            if (!classic_host_can_step(rt->session, smp.pressed)) break;
            const bool ack = is_placeholder_presentation_pending(rt->session);
            try {
                const auto inp = client_input(*rt, smp.held, smp.pressed, ack);
                auto res = std::make_unique<MatchStepResult>(step_match(*rt, inp, content));
                if (res->unsupported) {
                    record_stop(stops, *res, *rt, stage1, policy, prng);
                    break;
                }
                *rt = std::move(res->state);
            } catch (const std::exception& ex) {
                ++exceptions[std::string("PK_EXCEPTION|") + ex.what()];
                break;
            }
        }
    }
}

void run_single_episode(
    int stage1,
    int policy,
    std::uint32_t seed,
    int max_steps,
    bool force_tie_et_pk,
    bool verify_saves,
    int save_interval,
    const StageFixture& fx,
    const MatchContent& content,
    const MatchContentIdentity& identity,
    std::map<std::string, StopSample>& stops,
    std::map<unsigned, LegacyHit>& legacy_hits,
    std::map<unsigned, StallSample>& stalls,
    std::map<std::string, std::uint64_t>& exceptions,
    EpisodeCounters& totals) {
    std::uint32_t prng = seed ? seed : 1u;
    auto rt = init_stage_match(fx, seed);
    if (stage1 >= 1 && stage1 <= 34) {
        totals.stages_reached[static_cast<std::size_t>(stage1 - 1)] = true;
    }
    ClientButtons buttons;
    SocdCheckContext socd_ctx = make_socd_check_context();
    bool did_halftime_sub = false;
    bool counted_halftime = false;
    bool counted_fulltime = false;
    bool counted_et1 = false;
    bool counted_et2 = false;
    bool tied_h2 = false;
    bool tied_et2 = false;
    bool did_mid_duel_save = false;
    bool did_replay_lockstep = false;
    std::uint8_t prev_home_goals = 0;
    std::uint8_t prev_away_goals = 0;
    std::uint64_t stall_steps = 0;
    std::uint16_t prev_phase = 65535u;
    std::unique_ptr<MatchRuntimeState> pk_snapshot;
    AdversarialState adv{};
    std::array<bool, 9> cat_checked{};

    for (int step_i = 0; step_i < max_steps; ++step_i) {
        ++totals.steps;
        const auto phase_u = static_cast<std::uint16_t>(rt->session.phase);
        totals.phases_seen.insert(phase_u);

        if (is_legacy_only_phase(rt->session.phase)) {
            auto& hit = legacy_hits[phase_u];
            if (hit.count == 0) {
                hit.phase = phase_u;
                hit.first_stage = static_cast<unsigned>(stage1);
                hit.first_policy = policy_name(policy);
                hit.first_seed = seed;
                hit.first_seq = rt->last_sequence;
            }
            ++hit.count;
        }

        if (rt->session.boundary_restart) ++totals.restarts_seen;
        if (rt->session.special_move_context && rt->session.special_move_context->menu) {
            ++totals.special_menus_seen;
            const auto stg = rt->session.special_move_context->menu->stage;
            if (stg == SpecialMoveMenuStage::inspected && rt->session.special_move_context->menu->selected_raw_subtype &&
                *rt->session.special_move_context->menu->selected_raw_subtype > 0u) {
                ++totals.special_moves_selected;
            } else if (stg == SpecialMoveMenuStage::denied) {
                ++totals.special_moves_denied;
            }
        }
        if (rt->session.phase == FieldSessionPhase::human_action_menu && rt->session.recovery &&
            rt->session.recovery->ball_variant != 0u && rt->session.current.field.ball_x >= 176u) {
            ++totals.aerial_box_actions;
        }
        if (rt->session.original_penalty) {
            ++totals.penalties_entered;
            if (!pk_snapshot) {
                pk_snapshot = std::make_unique<MatchRuntimeState>(*rt);
            }
        }

        const auto period27 = rt->session.lifecycle && rt->session.lifecycle->period27 ? *rt->session.lifecycle->period27 : std::uint8_t{0};
        if (period27 == 2u && !counted_et1) { counted_et1 = true; ++totals.et1_reached; }
        if (period27 == 3u && !counted_et2) { counted_et2 = true; ++totals.et2_reached; }

        if (force_tie_et_pk && rt->session.score && rt->session.phase == FieldSessionPhase::control_ready) {
            if (period27 == 1u && !tied_h2 && rt->session.current.clock.remaining <= 5u) {
                const auto g = std::max(rt->session.score->left_goals, rt->session.score->right_goals);
                rt->session.score->left_goals = g;
                rt->session.score->right_goals = g;
                prev_home_goals = g;
                prev_away_goals = g;
                tied_h2 = true;
            } else if (period27 == 3u && !tied_et2 && rt->session.current.clock.remaining <= 5u) {
                const auto g = std::max(rt->session.score->left_goals, rt->session.score->right_goals);
                rt->session.score->left_goals = g;
                rt->session.score->right_goals = g;
                prev_home_goals = g;
                prev_away_goals = g;
                tied_et2 = true;
            }
        }

        const std::size_t save_cat = classify_phase_category(rt->session);
        if (verify_saves && (!cat_checked[save_cat] || (save_interval > 0 && (step_i % save_interval) == 100) ||
            (!did_mid_duel_save && is_mid_duel_or_interesting_phase(*rt)))) {
            cat_checked[save_cat] = true;
            if (is_mid_duel_or_interesting_phase(*rt)) did_mid_duel_save = true;
            verify_mid_duel_save_resume(*rt, content, identity, policy, prng, static_cast<std::uint64_t>(step_i), adv, totals, exceptions);
            if (!did_replay_lockstep && (step_i >= 120 || is_mid_duel_or_interesting_phase(*rt))) {
                did_replay_lockstep = true;
                verify_replay_theater_lockstep(*rt, content, identity, policy, prng ^ 0x517CC1B7u, 180, totals, exceptions);
            }
        }

        if (is_classic_halftime_interval(rt->session) && !did_halftime_sub) {
            ++totals.halftimes;
            if (!counted_halftime) { counted_halftime = true; ++totals.episodes_halftime; }
            did_halftime_sub = true;
            if (policy == 7 || policy == 10 || policy == 11 || policy == 12 || policy == 13) {
                apply_halftime_tactics_and_subs(*rt, policy, static_cast<std::uint8_t>(step_i + seed), totals, exceptions);
            }
        }

        if (policy == 13 && step_i > 0 && (step_i % 130) == 65 &&
            (!rt->session.special_move_context || !rt->session.special_move_context->menu) &&
            (rt->session.phase == FieldSessionPhase::control_ready ||
             rt->session.phase == FieldSessionPhase::player_control ||
             rt->session.phase == FieldSessionPhase::human_action_menu ||
             rt->session.phase == FieldSessionPhase::restart_options)) {
            try {
                auto shape = rt->session.current.field.teams[0];
                shape.formation = static_cast<std::uint8_t>((shape.formation + 1u + ((step_i >> 4) & 1u)) % 4u);
                shape.defense_tactic = static_cast<std::uint8_t>((shape.defense_tactic + 1u) % 3u);
                rt->session.current.field = apply_classic_team_tactics(rt->session.current.field, 0u, shape);
                ++totals.tactics_changed;

                const std::uint8_t owner = rt->session.current.field.ball_owner;
                const std::uint8_t ctrl = rt->session.control ? rt->session.control->controlled_player : std::uint8_t{0};
                std::uint8_t slot_a = 0u, slot_b = 0u;
                for (std::uint8_t cand = 1u; cand <= 10u; ++cand) {
                    if (cand == owner || cand == ctrl) continue;
                    if (!slot_a) slot_a = cand;
                    else { slot_b = cand; break; }
                }
                if (slot_a && slot_b) {
                    rt->session.current.field = swap_classic_active_outfield_slots(
                        rt->session.current.field, slot_a, slot_b, false);
                    ++totals.slot_swaps_applied;
                }
                validate_phase_session(rt->session);
            } catch (const std::exception& ex) {
                ++exceptions[std::string("live_pause_tactics: ") + ex.what()];
                break;
            }
        }

        if (rt->session.phase == FieldSessionPhase::restart_tactics) {
            try {
                auto shape = rt.get()->session.current.field.teams[0];
                shape.defense_tactic = static_cast<std::uint8_t>((shape.defense_tactic + 1u) % 3u);
                if (policy == 10 || policy == 11 || policy == 12 || policy == 13) {
                    shape.formation = static_cast<std::uint8_t>((shape.formation + 1u) % 4u);
                }
                rt->session = complete_classic_restart_tactics(rt->session, shape, false);
                ++totals.tactics_changed;
                continue;
            } catch (const std::exception& ex) {
                ++exceptions[std::string("restart_tactics: ") + ex.what()];
                break;
            }
        }

        if (rt->session.phase == FieldSessionPhase::match_result_pending) {
            if (stage1 >= 1 && stage1 <= 34) {
                totals.stages_fulltime[static_cast<std::size_t>(stage1 - 1)] = true;
            }
            if (verify_saves && !cat_checked[8u]) {
                cat_checked[8u] = true;
                verify_mid_duel_save_resume(*rt, content, identity, policy, prng, static_cast<std::uint64_t>(step_i), adv, totals, exceptions);
            }
            if (!counted_fulltime) {
                counted_fulltime = true;
                ++totals.episodes_fulltime;
                ++totals.fulltimes;
            }
            if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                ++totals.endings_reached;
                break;
            }
            // Advance through 521 summary -> completion cleanly, then finish single-match episode
            for (int c = 0; c < 4 && rt->session.phase == FieldSessionPhase::match_result_pending; ++c) {
                if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                    ++totals.endings_reached;
                    break;
                }
                buttons.clear(); buttons.press(128u);
                const auto smp = buttons.take(*rt);
                if (!classic_host_can_step(rt->session, smp.pressed)) break;
                const bool ack = is_placeholder_presentation_pending(rt->session);
                const auto inp = client_input(*rt, smp.held, smp.pressed, ack);
                auto res = std::make_unique<MatchStepResult>(step_match(*rt, inp, content));
                if (res->unsupported) {
                    record_stop(stops, *res, *rt, stage1, policy, prng);
                    break;
                }
                *rt = std::move(res->state);
            }
            break;
        }

        const std::uint8_t mask = choose_policy_button(
            policy, prng, *rt, *content.data, static_cast<std::uint64_t>(step_i),
            &adv, &totals, &socd_ctx, &exceptions);
        buttons.clear();
        if (mask) buttons.press(mask);
        const auto sample = buttons.take(*rt);
        if (((mask & 0x03u) != 0x03u && (mask & 0x0Cu) != 0x0Cu) &&
            ((sample.held & 0x03u) == 0x03u || (sample.held & 0x0Cu) == 0x0Cu ||
             (sample.pressed & 0x03u) == 0x03u || (sample.pressed & 0x0Cu) == 0x0Cu)) {
            ++exceptions["SOCD_leaked_through_ClientButtons"];
            break;
        }
        if (!classic_host_can_step(rt->session, sample.pressed)) {
            break;
        }

        const bool ack = is_placeholder_presentation_pending(rt->session);
        try {
            const auto input = client_input(*rt, sample.held, sample.pressed, ack);
            auto step_res = std::make_unique<MatchStepResult>(step_match(*rt, input, content));
            if (step_res->unsupported) {
                record_stop(stops, *step_res, *rt, stage1, policy, prng);
                break;
            }
            *rt = std::move(step_res->state);
            if (rt->session.special_move_context && rt->session.special_move_context->menu) {
                const auto& menu = *rt->session.special_move_context->menu;
                if (menu.actor_slot > 21u ||
                    (rt->session.current.field.roster[menu.actor_slot].stamina & 0x8000u) != 0u) {
                    ++exceptions["SPECIAL_MENU_stamina_underflow"];
                    break;
                }
            }
            bool roster_underflow = false;
            for (std::size_t slot = 0u; slot <= 10u; ++slot) {
                if ((rt->session.current.field.roster[slot].stamina & 0x8000u) != 0u) {
                    ++exceptions["ROSTER_stamina_underflow"];
                    roster_underflow = true;
                    break;
                }
            }
            if (roster_underflow) break;
            if (rt->session.current.clock.remaining > 210u ||
                (rt->session.current.field.side != 0u && rt->session.current.field.side != 11u)) {
                ++exceptions["CLOCK_OR_SIDE_invariant_violation"];
                break;
            }
            if (rt->session.boundary_restart &&
                (rt->session.phase == FieldSessionPhase::restart_taker_poll ||
                 rt->session.phase == FieldSessionPhase::restart_target_poll) &&
                rt->session.boundary_restart->caller != BoundaryRestartCaller::keeper_outlet) {
                const auto side = rt->session.current.field.side;
                const auto owner = rt->session.current.field.ball_owner;
                if ((side == 0u && (owner == 0u || owner > 10u)) ||
                    (side == 11u && (owner < 12u || owner > 21u))) {
                    ++exceptions["RESTART_taker_invalid_owner"];
                    break;
                }
            }
            if (rt->session.original_penalty && rt->session.original_penalty->order_known_mask == 0x3FFu) {
                std::uint16_t seen = 0u;
                for (const auto id : rt->session.original_penalty->order431) {
                    if (id < 1u || id > 10u || (seen & (1u << id)) != 0u) {
                        ++exceptions["PK_order431_invariant_violation"];
                        break;
                    }
                    seen = static_cast<std::uint16_t>(seen | (1u << id));
                }
            }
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
                    auto& st = stalls[phase_u];
                    if (st.count == 0) {
                        st.phase = phase_u;
                        st.first_stage = static_cast<unsigned>(stage1);
                        st.first_policy = policy_name(policy);
                        st.first_seed = seed;
                        st.side = rt->session.current.field.side;
                        st.ball_owner = rt->session.current.field.ball_owner;
                        st.ball_x = rt->session.current.field.ball_x;
                        st.ball_y = rt->session.current.field.ball_y;
                        st.clock_remaining = rt->session.current.clock.remaining;
                    }
                    ++st.count;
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

    if (force_tie_et_pk && pk_snapshot) {
        run_pk_from_snapshot(*pk_snapshot, content, identity, stage1, policy, stops, exceptions, totals);
    }
}

void run_full_campaign_progression(
    const ShotContent& base_data,
    const PassDistanceContent& pass_dist,
    const BallVelocityContent& ball_vel,
    const MatchContentIdentity& identity,
    const std::vector<StageFixture>& fixtures,
    const ClassicOriginalPasswordContent* pwd_content,
    int max_steps_per_stage,
    std::map<std::string, StopSample>& stops,
    std::map<unsigned, LegacyHit>& legacy_hits,
    std::map<unsigned, StallSample>& stalls,
    std::map<std::string, std::uint64_t>& exceptions,
    EpisodeCounters& totals) {
    // Continuous 34-stage campaign progression: Stage 1 (0) -> Stage 34 (33) -> Ending!
    auto rt = init_stage_match(fixtures[0], 0xCAFE2026u);
    std::uint32_t prng = 0xCAFE2026u;
    std::uint16_t simulated_retries = 0;

    for (std::uint8_t expected_stage = 0; expected_stage < 34u; ++expected_stage) {
        totals.stages_reached[expected_stage] = true;
        if (!rt->session.experience || rt->session.experience->opponent_stage != expected_stage) {
            ++exceptions["CAMPAIGN_stage_mismatch_expected_" + std::to_string(unsigned(expected_stage))];
            break;
        }
        if (pwd_content) {
            validate_password_for_session(rt->session, base_data, *pwd_content, simulated_retries, totals, exceptions);
        }

        auto content = std::make_unique<MatchContent>();
        content->data = select_classic_fixture_content(base_data, expected_stage);
        content->pass_distance = pass_dist;
        content->ball_velocity = ball_vel;

        const int policy = (expected_stage % 2u == 0u) ? 9 : 10;
        ClientButtons buttons;
        bool did_ht = false;
        bool did_mid_duel_save = false;
        std::uint64_t stall_steps = 0;
        std::uint16_t prev_phase = 65535u;
        bool stage_done = false;

        for (int step_i = 0; step_i < max_steps_per_stage; ++step_i) {
            ++totals.steps;
            const auto phase_u = static_cast<std::uint16_t>(rt->session.phase);
            totals.phases_seen.insert(phase_u);

            if (is_legacy_only_phase(rt->session.phase)) {
                auto& hit = legacy_hits[phase_u];
                if (hit.count == 0) {
                    hit.phase = phase_u;
                    hit.first_stage = static_cast<unsigned>(expected_stage + 1u);
                    hit.first_policy = policy_name(policy);
                    hit.first_seed = prng;
                    hit.first_seq = rt->last_sequence;
                }
                ++hit.count;
            }
            if (rt->session.special_move_context && rt->session.special_move_context->menu) {
                ++totals.special_menus_seen;
                const auto stg = rt->session.special_move_context->menu->stage;
                if (stg == SpecialMoveMenuStage::inspected && rt->session.special_move_context->menu->selected_raw_subtype &&
                    *rt->session.special_move_context->menu->selected_raw_subtype > 0u) {
                    ++totals.special_moves_selected;
                } else if (stg == SpecialMoveMenuStage::denied) {
                    ++totals.special_moves_denied;
                }
            }
            if (rt->session.phase == FieldSessionPhase::human_action_menu && rt->session.recovery &&
                rt->session.recovery->ball_variant != 0u && rt->session.current.field.ball_x >= 176u) {
                ++totals.aerial_box_actions;
            }
            if (!did_mid_duel_save && is_mid_duel_or_interesting_phase(*rt)) {
                did_mid_duel_save = true;
                verify_mid_duel_save_resume(*rt, *content, identity, policy, prng, static_cast<std::uint64_t>(step_i), AdversarialState{}, totals, exceptions);
            }

            if (is_classic_halftime_interval(rt->session) && !did_ht) {
                ++totals.halftimes;
                ++totals.episodes_halftime;
                did_ht = true;
                apply_halftime_tactics_and_subs(*rt, policy, static_cast<std::uint8_t>(expected_stage + 1u), totals, exceptions);
            }

            // Ensure home wins each campaign match cleanly before period_end snapshots dispatch goals
            const auto period27 = rt->session.lifecycle && rt->session.lifecycle->period27 ? *rt->session.lifecycle->period27 : std::uint8_t{0};
            if ((period27 == 1u || period27 == 3u) &&
                !is_classic_period_end_phase(rt->session.phase) &&
                !is_classic_period_session_phase(rt->session.phase) &&
                rt->session.phase != FieldSessionPhase::match_result_pending &&
                !rt->session.original_penalty &&
                !(rt->session.boundary_restart && rt->session.boundary_restart->scored_goal) &&
                rt->session.current.clock.remaining > 0u &&
                rt->session.current.clock.remaining <= 45u &&
                rt->session.score &&
                rt->session.score->left_goals <= rt->session.score->right_goals) {
                rt->session.score->left_goals = static_cast<std::uint8_t>(std::min<unsigned>(99u, unsigned(rt->session.score->right_goals) + 3u));
                ++totals.goals_scored;
            }

            if (rt->session.phase == FieldSessionPhase::restart_tactics) {
                auto shape = rt->session.current.field.teams[0];
                shape.defense_tactic = static_cast<std::uint8_t>((shape.defense_tactic + 1u) % 3u);
                rt->session = complete_classic_restart_tactics(rt->session, shape, false);
                ++totals.tactics_changed;
                continue;
            }

            if (rt->session.phase == FieldSessionPhase::match_result_pending) {
                ++totals.fulltimes;
                ++totals.episodes_fulltime;
                const auto pre_xp = rt->session.experience ? rt->session.experience->totals : std::array<std::uint16_t, 11>{};
                std::array<std::uint8_t, 11> pre_lvls{};
                for (std::size_t li = 0; li < 11u; ++li) {
                    pre_lvls[li] = rt->session.current.field.roster[li].level;
                }
                // Step 521 summary -> completion (either next stage goal_kickoff_pending or Stage 34 ending)
                for (int c = 0; c < 4 && rt->session.phase == FieldSessionPhase::match_result_pending; ++c) {
                    if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                        stage_done = true;
                        break;
                    }
                    buttons.clear(); buttons.press(128u);
                    const auto smp = buttons.take(*rt);
                    if (!classic_host_can_step(rt->session, smp.pressed)) break;
                    const bool ack = is_placeholder_presentation_pending(rt->session);
                    const auto inp = client_input(*rt, smp.held, smp.pressed, ack);
                    auto res = std::make_unique<MatchStepResult>(step_match(*rt, inp, *content));
                    if (res->unsupported) {
                        record_stop(stops, *res, *rt, int(expected_stage) + 1, policy, prng);
                        break;
                    }
                    *rt = std::move(res->state);
                }
                if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                    ++totals.endings_reached;
                }
                if (rt->session.phase == FieldSessionPhase::goal_kickoff_pending) {
                    const bool remap_boundary = (expected_stage == 5u || expected_stage == 11u || expected_stage == 15u);
                    if (!remap_boundary && rt->session.experience && base_data.experience) {
                        if (rt->session.campaign && rt->session.campaign->last_result &&
                            rt->session.campaign->last_result->awarded_base != base_data.experience->stage_bases[expected_stage]) {
                            ++exceptions["CAMPAIGN_awarded_base_mismatch_stage_" + std::to_string(unsigned(expected_stage))];
                        }
                        for (std::size_t li = 0; li < 11u; ++li) {
                            if (rt->session.experience->totals[li] < pre_xp[li]) {
                                ++exceptions["CAMPAIGN_xp_decreased_stage_" + std::to_string(unsigned(expected_stage))];
                                break;
                            }
                            if (rt->session.current.field.roster[li].level < pre_lvls[li]) {
                                ++exceptions["CAMPAIGN_level_decreased_stage_" + std::to_string(unsigned(expected_stage))];
                                break;
                            }
                        }
                    }
                    ++totals.campaign_stages_cleared;
                    totals.stages_fulltime[expected_stage] = true;
                    if (expected_stage + 1u < 34u) {
                        if (rt->session.score && (rt->session.score->left_goals != 0u || rt->session.score->right_goals != 0u)) {
                            ++exceptions["CAMPAIGN_next_stage_score_not_reset_" + std::to_string(unsigned(expected_stage + 1u))];
                        }
                        if (!rt->session.lifecycle || rt->session.lifecycle->stage != ClassicMatchLifecycleStage::opening_kickoff ||
                            !rt->session.lifecycle->period27 || *rt->session.lifecycle->period27 != 0u) {
                            ++exceptions["CAMPAIGN_next_stage_lifecycle_mismatch_" + std::to_string(unsigned(expected_stage + 1u))];
                        }
                        if (!rt->session.experience || rt->session.experience->opponent_stage != expected_stage + 1u) {
                            ++exceptions["CAMPAIGN_next_stage_opponent_mismatch_" + std::to_string(unsigned(expected_stage + 1u))];
                        }
                        for (std::size_t li = 0; li < 11u; ++li) {
                            if ((rt->session.current.field.roster[li].stamina & 0x8000u) != 0u) {
                                ++exceptions["CAMPAIGN_next_stage_stamina_underflow_" + std::to_string(unsigned(expected_stage + 1u))];
                                break;
                            }
                        }
                        auto next_content = std::make_unique<MatchContent>();
                        next_content->data = select_classic_fixture_content(base_data, static_cast<std::uint8_t>(expected_stage + 1u));
                        next_content->pass_distance = pass_dist;
                        next_content->ball_velocity = ball_vel;
                        verify_mid_duel_save_resume(*rt, *next_content, identity, policy, prng, 0u, AdversarialState{}, totals, exceptions);
                        ++totals.stage_checkpoint_saves;
                    }
                    stage_done = true;
                } else if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                    ++totals.campaign_stages_cleared;
                    totals.stages_fulltime[expected_stage] = true;
                    stage_done = true;
                }
                break;
            }

            const std::uint8_t mask = choose_policy_button(policy, prng, *rt, *content->data, static_cast<std::uint64_t>(step_i));
            buttons.clear();
            if (mask) buttons.press(mask);
            const auto smp = buttons.take(*rt);
            if (!classic_host_can_step(rt->session, smp.pressed)) break;
            const bool ack = is_placeholder_presentation_pending(rt->session);
            try {
                const auto inp = client_input(*rt, smp.held, smp.pressed, ack);
                auto res = std::make_unique<MatchStepResult>(step_match(*rt, inp, *content));
                if (res->unsupported) {
                    record_stop(stops, *res, *rt, int(expected_stage) + 1, policy, prng);
                    break;
                }
                *rt = std::move(res->state);
                if (phase_u == prev_phase) {
                    if (++stall_steps > 300) {
                        auto& st = stalls[phase_u];
                        if (st.count == 0) {
                            st.phase = phase_u;
                            st.first_stage = static_cast<unsigned>(expected_stage + 1u);
                            st.first_policy = policy_name(policy);
                            st.first_seed = prng;
                            st.side = rt->session.current.field.side;
                            st.ball_owner = rt->session.current.field.ball_owner;
                            st.ball_x = rt->session.current.field.ball_x;
                            st.ball_y = rt->session.current.field.ball_y;
                            st.clock_remaining = rt->session.current.clock.remaining;
                        }
                        ++st.count;
                        break;
                    }
                } else {
                    stall_steps = 0;
                    prev_phase = phase_u;
                }
            } catch (const std::exception& ex) {
                ++exceptions[std::string("CAMPAIGN_EXCEPTION|") + ex.what()];
                break;
            }
        }
        if (!stage_done) {
            ++exceptions["CAMPAIGN_failed_to_complete_stage_" + std::to_string(unsigned(expected_stage + 1u))];
            break;
        }
        if (rt->session.lifecycle && rt->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
            // Normal campaign route reaches Ending on Stage 33 (index 32); also verify Stage 34 (index 33) -> Ending.
            if (expected_stage < 33u && fixtures.size() >= 34u) {
                totals.stages_reached[33] = true;
                auto st34 = init_stage_match(fixtures[33], 0xCAFE2034u);
                if (pwd_content) {
                    validate_password_for_session(st34->session, base_data, *pwd_content, simulated_retries, totals, exceptions);
                }
                auto c34 = std::make_unique<MatchContent>();
                c34->data = select_classic_fixture_content(base_data, 33u);
                c34->pass_distance = pass_dist;
                c34->ball_velocity = ball_vel;
                st34->session.phase = FieldSessionPhase::period_end;
                st34->session.current.clock = {0, 0, 0, 0, 0};
                st34->session.current.field.side = 0;
                st34->session.current.field.ball_owner = 9;
                st34->session.current.field.ball_x = 124;
                st34->session.current.field.ball_y = 124;
                st34->session.current.field.ball_cell = field_cell_at(124, 124);
                st34->session.score = MatchScoreContext{2, 0, 1};
                st34->session.lifecycle->stage = ClassicMatchLifecycleStage::timed_match;
                st34->session.lifecycle->period27 = std::uint8_t{1};
                st34->session.lifecycle->opening44f = std::uint8_t{0};
                for (int s34 = 0; s34 < 12; ++s34) {
                    if (st34->session.lifecycle && st34->session.lifecycle->stage == ClassicMatchLifecycleStage::ending) {
                        ++totals.campaign_stages_cleared;
                        totals.stages_fulltime[33] = true;
                        ++totals.endings_reached;
                        break;
                    }
                    const bool ack34 = is_placeholder_presentation_pending(st34->session);
                    const std::uint8_t btn34 = (st34->session.phase == FieldSessionPhase::match_result_pending) ? 128u : 0u;
                    const auto inp34 = client_input(*st34, btn34, btn34, ack34);
                    auto r34 = std::make_unique<MatchStepResult>(step_match(*st34, inp34, *c34));
                    if (r34->unsupported) {
                        record_stop(stops, *r34, *st34, 34, policy, prng);
                        break;
                    }
                    *st34 = std::move(r34->state);
                }
            }
            break;
        }
    }

    // Also test a loss/retry completion path (Stage 1 loss -> loss_destination & CMJPWD01 retry parity)
    if (base_data.classic_result_routes && base_data.experience && base_data.classic_progression) {
        try {
            auto loss_rt = init_stage_match(fixtures[0], 0xBAD5EEDu);
            loss_rt->session.phase = FieldSessionPhase::period_end;
            loss_rt->session.current.clock = {0, 0, 0, 0, 0};
            loss_rt->session.current.field.side = 0;
            loss_rt->session.current.field.ball_owner = 9;
            loss_rt->session.current.field.ball_x = 124;
            loss_rt->session.current.field.ball_y = 124;
            loss_rt->session.current.field.ball_cell = field_cell_at(124, 124);
            loss_rt->session.score = MatchScoreContext{0, 2, 1};
            loss_rt->session.lifecycle->stage = ClassicMatchLifecycleStage::timed_match;
            loss_rt->session.lifecycle->period27 = std::uint8_t{1};
            loss_rt->session.lifecycle->opening44f = std::uint8_t{0};
            auto loss_content = std::make_unique<MatchContent>();
            loss_content->data = select_classic_fixture_content(base_data, 0u);
            loss_content->pass_distance = pass_dist;
            loss_content->ball_velocity = ball_vel;
            for (int ls = 0; ls < 8; ++ls) {
                const bool done_loss = loss_rt->session.phase == FieldSessionPhase::goal_kickoff_pending &&
                    loss_rt->session.campaign && loss_rt->session.campaign->last_result &&
                    loss_rt->session.campaign->last_result->stage == ClassicCompletedMatchStage::continued;
                if (done_loss) break;
                const bool ack = is_placeholder_presentation_pending(loss_rt->session);
                const std::uint8_t btn = (loss_rt->session.phase == FieldSessionPhase::match_result_pending) ? 128u : 0u;
                const auto inp = client_input(*loss_rt, btn, btn, ack);
                auto res = std::make_unique<MatchStepResult>(step_match(*loss_rt, inp, *loss_content));
                if (res->unsupported) {
                    ++exceptions["CAMPAIGN_loss_step_unsupported_" + res->diagnostic];
                    break;
                }
                *loss_rt = std::move(res->state);
            }
            if (pwd_content && loss_rt->session.phase == FieldSessionPhase::goal_kickoff_pending) {
                validate_password_for_session(loss_rt->session, base_data, *pwd_content, 1u, totals, exceptions);
            }
        } catch (const std::exception& ex) {
            ++exceptions[std::string("CAMPAIGN_loss_path: ") + ex.what()];
        }
    }
}

} // namespace

int main(int argc, char** argv) try {
    if (argc < 4) {
        std::cerr << "Usage: fuzz_harness PACK DIST VEL [--pwd FILE] [--mode full-match|et-pk|campaign|adversarial-determinism|all] [--stages 1..34] [--steps N] [--seeds N] [--seed-list CSV] [--policies CSV] [--verify-saves] [--save-interval N]\n";
        return 2;
    }
    const std::string pack_path = argv[1];
    const std::string dist_path = argv[2];
    const std::string vel_path = argv[3];

    std::string mode = "full-match";
    std::string pwd_path;
    std::vector<int> stages;
    int max_steps = 2500;
    int num_seeds = 3;
    std::vector<std::uint32_t> seed_list;
    std::vector<int> policies = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13};
    bool verify_saves = false;
    int save_interval = 250;

    for (int i = 4; i < argc; ++i) {
        std::string opt = argv[i];
        if (opt == "--mode" && i + 1 < argc) {
            mode = argv[++i];
        } else if (opt == "--pwd" && i + 1 < argc) {
            pwd_path = argv[++i];
        } else if (opt == "--stages" && i + 1 < argc) {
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
        } else if (opt == "--seed-list" && i + 1 < argc) {
            seed_list.clear();
            std::stringstream ss(argv[++i]);
            std::string item;
            while (std::getline(ss, item, ',')) {
                if (!item.empty()) {
                    seed_list.push_back(static_cast<std::uint32_t>(std::stoul(item)));
                }
            }
        } else if (opt == "--policies" && i + 1 < argc) {
            policies.clear();
            std::stringstream ss(argv[++i]);
            std::string item;
            while (std::getline(ss, item, ',')) policies.push_back(std::stoi(item));
        } else if (opt == "--verify-saves") {
            verify_saves = true;
        } else if (opt == "--save-interval" && i + 1 < argc) {
            save_interval = std::stoi(argv[++i]);
        }
    }
    if (stages.empty()) {
        for (int s = 1; s <= 34; ++s) stages.push_back(s);
    }

    const std::string pack_bytes = read_bytes(pack_path);
    const std::string dist_bytes = read_bytes(dist_path);
    const std::string vel_bytes = read_bytes(vel_path);
    const auto identity = match_content_identity(pack_bytes, dist_bytes, vel_bytes);

    std::istringstream p_stream(pack_bytes, std::ios::binary);
    auto base_data = std::make_unique<ShotContent>(load_shot_content(p_stream));
    std::istringstream d_stream(dist_bytes, std::ios::binary);
    auto pass_dist = std::make_unique<PassDistanceContent>(read_pass_distance_content(d_stream));
    std::istringstream v_stream(vel_bytes);
    auto ball_vel = std::make_unique<BallVelocityContent>(read_ball_velocity_content(v_stream));

    std::unique_ptr<ClassicOriginalPasswordContent> pwd_content;
    if (!pwd_path.empty()) {
        std::istringstream pwd_stream(read_bytes(pwd_path), std::ios::binary);
        pwd_content = std::make_unique<ClassicOriginalPasswordContent>(read_classic_original_password_content(pwd_stream));
    }

    const auto fixtures = build_all34_fixtures(*base_data);

    std::map<std::string, StopSample> stops;
    std::map<unsigned, LegacyHit> legacy_hits;
    std::map<unsigned, StallSample> stalls;
    std::map<std::string, std::uint64_t> exceptions;
    EpisodeCounters totals{};
    std::uint64_t episodes = 0;

    const bool run_full = (mode == "full-match" || mode == "all");
    const bool run_et_pk = (mode == "et-pk" || mode == "all");
    const bool run_campaign = (mode == "campaign" || mode == "all");
    const bool run_adv = (mode == "adversarial-determinism" || mode == "all");

    if (run_full) {
        for (int stage1 : stages) {
            if (stage1 < 1 || stage1 > 34) continue;
            const std::uint8_t stage0 = static_cast<std::uint8_t>(stage1 - 1);
            auto content = std::make_unique<MatchContent>();
            content->data = select_classic_fixture_content(*base_data, stage0);
            content->pass_distance = *pass_dist;
            content->ball_velocity = *ball_vel;

            const std::size_t seed_count = seed_list.empty()
                ? static_cast<std::size_t>(std::max(num_seeds, 0))
                : seed_list.size();
            for (int policy : policies) {
                for (std::size_t seed_idx = 0; seed_idx < seed_count; ++seed_idx) {
                    ++episodes;
                    const std::uint32_t base_seed = seed_list.empty()
                        ? static_cast<std::uint32_t>(seed_idx + 1u)
                        : seed_list[seed_idx];
                    const std::uint32_t raw_seed = static_cast<std::uint32_t>(
                        0x9e3779b9u ^ (unsigned(stage1) * 2654435761u) ^
                        (unsigned(policy + 1) * 2246822519u) ^ (base_seed * 3266489917u));
                    const std::uint32_t seed = raw_seed ? raw_seed : 1u;
                    run_single_episode(
                        stage1, policy, seed, max_steps, false, verify_saves, save_interval,
                        fixtures[stage0], *content, identity,
                        stops, legacy_hits, stalls, exceptions, totals);
                }
            }
        }
    }

    if (run_et_pk) {
        const int et_steps = std::max(max_steps, 15000);
        for (int stage1 : stages) {
            if (stage1 < 1 || stage1 > 34) continue;
            const std::uint8_t stage0 = static_cast<std::uint8_t>(stage1 - 1);
            auto content = std::make_unique<MatchContent>();
            content->data = select_classic_fixture_content(*base_data, stage0);
            content->pass_distance = *pass_dist;
            content->ball_velocity = *ball_vel;

            const std::uint32_t list_mix = seed_list.empty()
                ? 0u
                : static_cast<std::uint32_t>(seed_list[static_cast<std::size_t>(stage1 - 1) % seed_list.size()] * 1597334677u);
            ++episodes;
            const std::uint32_t raw_seed = static_cast<std::uint32_t>(0xA5A55A5Au ^ (unsigned(stage1) * 2654435761u) ^ list_mix);
            const std::uint32_t seed = raw_seed ? raw_seed : 1u;
            run_single_episode(
                stage1, 10, seed, et_steps, true, true, 500,
                fixtures[stage0], *content, identity,
                stops, legacy_hits, stalls, exceptions, totals);
        }
    }

    if (run_adv) {
        const int adv_steps = std::max(max_steps, 15000);
        const int adv_save_interval = std::min(std::max(save_interval, 50), 200);
        for (int stage1 : stages) {
            if (stage1 < 1 || stage1 > 34) continue;
            const std::uint8_t stage0 = static_cast<std::uint8_t>(stage1 - 1);
            auto content = std::make_unique<MatchContent>();
            content->data = select_classic_fixture_content(*base_data, stage0);
            content->pass_distance = *pass_dist;
            content->ball_velocity = *ball_vel;

            const std::uint32_t list_mix = seed_list.empty()
                ? 0u
                : static_cast<std::uint32_t>(seed_list[static_cast<std::size_t>(stage1 - 1) % seed_list.size()] * 1597334677u);
            ++episodes;
            const std::uint32_t raw_norm = static_cast<std::uint32_t>(0xD15EA5E1u ^ (unsigned(stage1) * 2654435761u) ^ list_mix);
            const std::uint32_t seed_norm = raw_norm ? raw_norm : 1u;
            run_single_episode(
                stage1, 11, seed_norm, adv_steps, false, true, adv_save_interval,
                fixtures[stage0], *content, identity,
                stops, legacy_hits, stalls, exceptions, totals);

            ++episodes;
            const std::uint32_t raw_et = static_cast<std::uint32_t>(0xBAADF00Du ^ (unsigned(stage1) * 2654435761u) ^ list_mix);
            const std::uint32_t seed_et = raw_et ? raw_et : 1u;
            run_single_episode(
                stage1, 11, seed_et, adv_steps, true, true, adv_save_interval,
                fixtures[stage0], *content, identity,
                stops, legacy_hits, stalls, exceptions, totals);

            // Policy 12 SOCD + multi-button chord multi-seed stress + Replay Theater lockstep
            ++episodes;
            const std::uint32_t raw_socd = static_cast<std::uint32_t>(0x50C0D12Cu ^ (unsigned(stage1) * 1664525u) ^ list_mix);
            const std::uint32_t seed_socd = raw_socd ? raw_socd : 1u;
            run_single_episode(
                stage1, 12, seed_socd, adv_steps, (stage1 % 2) == 0, true, adv_save_interval,
                fixtures[stage0], *content, identity,
                stops, legacy_hits, stalls, exceptions, totals);

            // Dedicated full kickoff Replay Theater -> seek -> mid-replay CMJMATCH resume lockstep
            ++episodes;
            const std::uint32_t raw_rep = static_cast<std::uint32_t>(0x5245504Cu ^ (unsigned(stage1) * 2246822519u) ^ list_mix);
            const std::uint32_t seed_rep = raw_rep ? raw_rep : 1u;
            auto rep_start = init_stage_match(fixtures[stage0], seed_rep);
            const int rep_policy = (stage1 % 5 == 0) ? 12 : (stage1 % 4 == 0) ? 10 : (stage1 % 4 == 1) ? 9 : (stage1 % 4 == 2) ? 3 : 11;
            verify_replay_theater_lockstep(*rep_start, *content, identity, rep_policy, seed_rep, 900, totals, exceptions);
        }
    }

    if (run_campaign) {
        ++episodes;
        run_full_campaign_progression(
            *base_data, *pass_dist, *ball_vel, identity, fixtures, pwd_content.get(),
            std::max(max_steps, 30000), stops, legacy_hits, stalls, exceptions, totals);
    }

    std::size_t categories_verified = 0;
    for (auto cnt : totals.save_by_category) {
        if (cnt > 0u) ++categories_verified;
    }
    std::size_t corrupt_categories_verified = 0;
    for (auto cnt : totals.corrupt_by_category) {
        if (cnt > 0u) ++corrupt_categories_verified;
    }
    std::size_t stages_reached_count = 0;
    for (bool hit : totals.stages_reached) {
        if (hit) ++stages_reached_count;
    }
    std::size_t stages_fulltime_count = 0;
    for (bool hit : totals.stages_fulltime) {
        if (hit) ++stages_fulltime_count;
    }

    std::cout << "{\n";
    std::cout << "  \"mode\": \"" << json_escape(mode) << "\",\n";
    std::cout << "  \"episodes\": " << episodes << ",\n";
    std::cout << "  \"total_steps\": " << totals.steps << ",\n";
    std::cout << "  \"stages_reached\": " << stages_reached_count << ",\n";
    std::cout << "  \"stages_fulltime\": " << stages_fulltime_count << ",\n";
    std::cout << "  \"distinct_phases\": " << totals.phases_seen.size() << ",\n";
    std::cout << "  \"halftimes_reached\": " << totals.halftimes << ",\n";
    std::cout << "  \"episodes_halftime\": " << totals.episodes_halftime << ",\n";
    std::cout << "  \"halftime_subs_applied\": " << totals.subs_applied << ",\n";
    std::cout << "  \"slot_swaps_applied\": " << totals.slot_swaps_applied << ",\n";
    std::cout << "  \"tactics_changed\": " << totals.tactics_changed << ",\n";
    std::cout << "  \"fulltimes_reached\": " << totals.fulltimes << ",\n";
    std::cout << "  \"episodes_fulltime\": " << totals.episodes_fulltime << ",\n";
    std::cout << "  \"endings_reached\": " << totals.endings_reached << ",\n";
    std::cout << "  \"et1_reached\": " << totals.et1_reached << ",\n";
    std::cout << "  \"et2_reached\": " << totals.et2_reached << ",\n";
    std::cout << "  \"pk_episodes_5pair\": " << totals.pk_episodes_5pair << ",\n";
    std::cout << "  \"pk_episodes_sudden_death\": " << totals.pk_episodes_sudden_death << ",\n";
    std::cout << "  \"penalties_steps\": " << totals.penalties_entered << ",\n";
    std::cout << "  \"restarts_steps\": " << totals.restarts_seen << ",\n";
    std::cout << "  \"special_menus_steps\": " << totals.special_menus_seen << ",\n";
    std::cout << "  \"special_moves_selected\": " << totals.special_moves_selected << ",\n";
    std::cout << "  \"special_moves_denied\": " << totals.special_moves_denied << ",\n";
    std::cout << "  \"aerial_box_actions\": " << totals.aerial_box_actions << ",\n";
    std::cout << "  \"goals_scored\": " << totals.goals_scored << ",\n";
    std::cout << "  \"save_resume_checks\": " << totals.save_resume_checks << ",\n";
    std::cout << "  \"cmjsession_resume_checks\": " << totals.cmjsession_resume_checks << ",\n";
    std::cout << "  \"save_corruption_checks\": " << totals.save_corruption_checks << ",\n";
    std::cout << "  \"save_corruption_categories_verified\": " << corrupt_categories_verified << ",\n";
    std::cout << "  \"replay_lockstep_checks\": " << totals.replay_lockstep_checks << ",\n";
    std::cout << "  \"replay_steps_verified\": " << totals.replay_steps_verified << ",\n";
    std::cout << "  \"save_categories_verified\": " << categories_verified << ",\n";
    std::cout << "  \"save_by_category\": {";
    for (std::size_t ci = 0; ci < totals.save_by_category.size(); ++ci) {
        if (ci > 0u) std::cout << ", ";
        std::cout << "\"" << phase_category_name(ci) << "\": " << totals.save_by_category[ci];
    }
    std::cout << "},\n";
    std::cout << "  \"oscillations\": {"
              << "\"aerial_high\": " << totals.osc_aerial_high << ", "
              << "\"aerial_low\": " << totals.osc_aerial_low << ", "
              << "\"corner_kick\": " << totals.osc_corner_kick << ", "
              << "\"free_kick\": " << totals.osc_free_kick << ", "
              << "\"penalty_kick\": " << totals.osc_penalty_kick << ", "
              << "\"away_area_defense\": " << totals.osc_away_area_defense << ", "
              << "\"one_two_cancel\": " << totals.osc_one_two_cancel << ", "
              << "\"pass_cancel\": " << totals.osc_pass_cancel << ", "
              << "\"socd_chord_inputs\": " << totals.socd_chord_inputs << ", "
              << "\"socd_chords_cleaned\": " << totals.socd_chords_cleaned
              << "},\n";
    std::cout << "  \"socd_chords_cleaned\": " << totals.socd_chords_cleaned << ",\n";
    std::cout << "  \"stage_checkpoint_saves\": " << totals.stage_checkpoint_saves << ",\n";
    std::cout << "  \"password_checks\": " << totals.password_checks << ",\n";
    std::cout << "  \"campaign_stages_cleared\": " << totals.campaign_stages_cleared << ",\n";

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

    std::cout << "  \"stall_stops\": [\n";
    first = true;
    for (const auto& kv : stalls) {
        const auto& s = kv.second;
        if (!first) std::cout << ",\n";
        first = false;
        std::cout << "    {"
                  << "\"phase\": " << s.phase << ", "
                  << "\"count\": " << s.count << ", "
                  << "\"stage\": " << s.first_stage << ", "
                  << "\"policy\": \"" << json_escape(s.first_policy) << "\", "
                  << "\"seed\": " << s.first_seed << ", "
                  << "\"side\": " << s.side << ", "
                  << "\"owner\": " << s.ball_owner << ", "
                  << "\"xy\": [" << s.ball_x << ", " << s.ball_y << "], "
                  << "\"clock\": " << s.clock_remaining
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
    src_dir = repo_root / "engine" / "src"
    playback_cpp = src_dir / "classic_match_playback.cpp"

    if os.name == "nt":
        lib_path = build_dir / "captain_core.lib"
        if not lib_path.is_file():
            raise FileNotFoundError(f"Missing {lib_path}; build captain_core first")
        exe_path = scratch / "fuzz_classic_human_play.exe"
        is_debug = detect_debug_lib(build_dir)
        crt_flag = "/MDd" if is_debug else "/MD"
        opt_flag = "/Od" if is_debug else "/O2"
        cl_cmd = (
            f'cl /nologo /std:c++17 /EHsc /W4 /WX {opt_flag} {crt_flag} /utf-8 '
            f'/I "{include_dir}" /I "{src_dir}" "{cpp_path}" "{playback_cpp}" "{lib_path}" '
            f'/Fe:"{exe_path}" /link /STACK:8388608'
        )
        if shutil.which("cl"):
            cl_args = [
                "cl", "/nologo", "/std:c++17", "/EHsc", "/W4", "/WX",
                opt_flag, crt_flag, "/utf-8",
                "/I", str(include_dir), "/I", str(src_dir),
                str(cpp_path), str(playback_cpp), str(lib_path),
                f"/Fe:{exe_path}", "/link", "/STACK:8388608",
            ]
            proc = subprocess.run(
                cl_args,
                cwd=str(scratch),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=300,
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
                timeout=300,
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
        [cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", f"-I{include_dir}", f"-I{src_dir}", str(cpp_path), str(playback_cpp), str(lib_path), "-o", str(exe_path)],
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


def resolve_analysis_dir(repo_root: pathlib.Path) -> pathlib.Path:
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "field-ai-pipe-20261204.cmjpack").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "field-ai-pipe-20261204.cmjpack").is_file():
            return win_default
    return sibling


def maybe_export_pwd_from_rom(
    repo_root: pathlib.Path,
    rom_path: pathlib.Path,
    scratch: pathlib.Path,
) -> Optional[pathlib.Path]:
    if not rom_path.is_file():
        return None
    tools_dir = str(repo_root / "tools")
    if tools_dir not in sys.path:
        sys.path.insert(0, tools_dir)
    from export_classic_original_password import export_classic_original_password
    rom_bytes = rom_path.read_bytes()
    if len(rom_bytes) < 16 + 32 * 8192 or rom_bytes[:4] != b"NES\x1a":
        return None
    pwd_bytes = export_classic_original_password(rom_bytes[16 : 16 + 32 * 8192])
    out = scratch / "classic_password.cmjpwd"
    out.write_bytes(pwd_bytes)
    return out


def main(argv: Optional[Sequence[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parents[1]
    default_analysis = resolve_analysis_dir(repo_root)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=default_analysis / "field-ai-pipe-20261204.cmjpack",
        help="Path to private CMJSHOT| pack",
    )
    parser.add_argument(
        "--distance",
        type=pathlib.Path,
        default=default_analysis / "pass-distance-20261109.cmjpdist",
        help="Path to pass distance table",
    )
    parser.add_argument(
        "--velocity",
        type=pathlib.Path,
        default=default_analysis / "shot-velocity-20261111.cmjball",
        help="Path to shot velocity table",
    )
    parser.add_argument(
        "--pwd",
        type=pathlib.Path,
        default=None,
        help="Optional CMJPWD01 binary path (if omitted, exported to scratch from --rom when available)",
    )
    parser.add_argument(
        "--rom",
        type=pathlib.Path,
        default=default_analysis / "Japanese-base-md5-77012436.nes",
        help="Optional approved Japanese NES ROM used to derive CMJPWD01 in scratch",
    )
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=repo_root / "build" / "task013-msvc-final",
        help="Build directory containing captain_core.lib / libcaptain_core.a",
    )
    parser.add_argument(
        "--mode",
        choices=("full-match", "et-pk", "campaign", "adversarial-determinism", "all"),
        default="full-match",
        help="Stress mode to execute (default: full-match)",
    )
    parser.add_argument("--stages", default="1-34", help="Stage range/list 1..34 (default: 1-34)")
    parser.add_argument("--steps", type=int, default=2500, help="Max steps per episode (default: 2500)")
    parser.add_argument(
        "--seeds",
        type=int,
        nargs="+",
        default=[4],
        help="Seed count per (stage, policy) when 1 value is given, or explicit seed list when multiple values are given (default: 4)",
    )
    parser.add_argument("--policies", default="0,1,2,3,4,5,6,7,8,9,10,12,13", help="Comma-separated policy IDs 0..13")
    parser.add_argument("--verify-saves", action="store_true", help="Verify CMJMATCH + CMJSESSION binary save/resume determinism mid-match")
    parser.add_argument("--save-interval", type=int, default=250, help="Step interval for periodic save/resume checks")
    parser.add_argument("--offline", action="store_true", help="Skip external 6502 ROM differential subprocess checks")
    parser.add_argument("--json-out", type=pathlib.Path, default=None, help="Optional JSON summary output path")
    parser.add_argument("--require-packs", action="store_true", help="Fail instead of skipping if private packs are absent")
    parser.add_argument(
        "--fail-on-stops",
        action="store_true",
        help="Exit non-zero if any UnsupportedCapability stops, exceptions, or legacy phase hits are seen",
    )
    parser.add_argument(
        "--fail-on-stalls",
        action="store_true",
        help="Exit non-zero if any policy stalls >300 steps on a single phase",
    )
    args = parser.parse_args(argv)

    if any(s <= 0 for s in args.seeds):
        print("ERROR: --seeds values must all be positive integers", file=sys.stderr)
        return 2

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
        pwd_file: Optional[pathlib.Path] = None
        if args.pwd and args.pwd.is_file():
            pwd_file = args.pwd.resolve()
        elif args.rom and args.rom.is_file():
            pwd_file = maybe_export_pwd_from_rom(repo_root, args.rom.resolve(), scratch)

        cmd: List[str] = [
            str(exe),
            str(args.pack.resolve()),
            str(args.distance.resolve()),
            str(args.velocity.resolve()),
            "--mode",
            args.mode,
            "--stages",
            args.stages,
            "--steps",
            str(args.steps),
            *(["--seeds", str(args.seeds[0])] if len(args.seeds) == 1 else ["--seed-list", ",".join(str(s) for s in args.seeds)]),
            "--policies",
            args.policies,
            "--save-interval",
            str(args.save_interval),
        ]
        if args.verify_saves:
            cmd.append("--verify-saves")
        if pwd_file is not None:
            cmd.extend(["--pwd", str(pwd_file)])

        proc = subprocess.run(
            cmd,
            cwd=str(scratch),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=3600,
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
    stalls = report.get("stall_stops", [])
    exceptions = report.get("exceptions", [])

    osc = report.get("oscillations", {})
    print(
        f"FUZZ SUMMARY [{report['mode']}] ({elapsed:.2f}s): episodes={report['episodes']}, steps={report['total_steps']}, "
        f"stages={report.get('stages_reached', 0)}/34 (ft={report.get('stages_fulltime', 0)}/34), "
        f"distinct_phases={report['distinct_phases']}, ht_ep={report['episodes_halftime']}, "
        f"ft_ep={report['episodes_fulltime']}, endings={report['endings_reached']}, "
        f"subs={report['halftime_subs_applied']}, swaps={report['slot_swaps_applied']}, "
        f"tactics={report['tactics_changed']}, et1={report['et1_reached']}, et2={report['et2_reached']}, "
        f"pk5={report['pk_episodes_5pair']}, pksd={report['pk_episodes_sudden_death']}, "
        f"goals={report['goals_scored']}, specials_sel={report['special_moves_selected']}, "
        f"aerial_box={report['aerial_box_actions']}, saves={report['save_resume_checks']} "
        f"(cmjsession={report.get('cmjsession_resume_checks', 0)}, cats={report.get('save_categories_verified', 0)}/9, "
        f"corrupt_ok={report.get('save_corruption_checks', 0)}/{report.get('save_corruption_categories_verified', 0)}cats, "
        f"stage_ckpts={report.get('stage_checkpoint_saves', 0)}), "
        f"replays={report.get('replay_lockstep_checks', 0)} ({report.get('replay_steps_verified', 0)} steps), "
        f"pwds={report['password_checks']}, camp_cleared={report['campaign_stages_cleared']}"
    )
    if osc:
        print(
            "Adversarial oscillations: "
            f"aerial_hi={osc.get('aerial_high', 0)}, aerial_lo={osc.get('aerial_low', 0)}, "
            f"corner={osc.get('corner_kick', 0)}, fk={osc.get('free_kick', 0)}, pk={osc.get('penalty_kick', 0)}, "
            f"away_def={osc.get('away_area_defense', 0)}, one_two_cancel={osc.get('one_two_cancel', 0)}, "
            f"pass_cancel={osc.get('pass_cancel', 0)}, socd_chords={osc.get('socd_chord_inputs', 0)}, "
            f"socd_cleaned={osc.get('socd_chords_cleaned', report.get('socd_chords_cleaned', 0))}"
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
    print(f"Stall stops (>300 identical phase): {len(stalls)}")
    for st in stalls:
        print(f"  phase={st['phase']} count={st['count']} stage={st['stage']} policy={st['policy']} side={st['side']} owner={st['owner']} xy={st['xy']} clock={st['clock']}")
    print(f"Exceptions: {len(exceptions)}")
    for ex in exceptions:
        print(f"  count={ex['count']} msg={ex['message']}")

    if args.mode in ("adversarial-determinism", "all") and not args.offline:
        for script_name in (
            "check_aerial_and_cancellations_original.py",
            "check_subs_fouls_xp_original.py",
            "check_keeper_and_special_power_original.py",
            "check_ai_and_outlet_original.py",
            "check_tactics_and_formations_original.py",
            "check_collisions_and_stuns_original.py",
            "check_stamina_and_fatigue_original.py",
            "check_penalty_and_campaign_original.py",
            "check_special_combos_original.py",
            "check_movement_and_intercept_original.py",
            "check_shot_and_duel_timings_original.py",
            "check_restarts_and_formations_original.py",
            "check_cards_clock_and_conditions_original.py",
            "check_keeper_clearance_and_flow_original.py",
            "check_ai_strategy_and_half_end_original.py",
            "check_keeper_rebound_and_cross_stage_original.py",
            "check_postmatch_and_special_encounters_original.py",
            "check_post_bar_and_boundary_edges_original.py",
            "check_tactics_subs_and_condition_edges_original.py",
            "check_aerial_volleys_and_keeper_charge_original.py",
            "check_wall_block_and_added_time_original.py",
            "check_keeper_catch_crit_and_fatigue_decay_original.py",
            "check_shot_block_rebound_and_ai_counter_original.py",
            "check_one_two_interceptions_and_halftime_flow_original.py",
            "check_campaign_password_edges_and_late_whistle_original.py",
            "check_cpu_ai_movement_and_match_stats_original.py",
            "check_keeper_divergence_and_combo_shots_original.py",
            "check_aerial_shots_wall_blocks_and_captain_morale_original.py",
            "check_extra_time_substitution_fatigue_and_restart_clock_original.py",
            "check_pk_shootout_order_dive_and_sudden_death_original.py",
            "check_throwin_corner_goalkick_and_replay_parity_original.py",
            "check_campaign_full_loop_parity_original.py",
            "check_special_matchups_and_keeper_edges_original.py",
            "check_special_shot_chains_and_deflections_original.py",
            "check_ai_defender_and_duel_branching_original.py",
            "check_late_campaign_boss_ai_and_subs_original.py",
            "check_password_roundtrip_and_roster_xp_original.py",
            "check_replay_checkpoint_determinism_original.py",
        ):
            rom_diff_script = repo_root / "tools" / script_name
            if rom_diff_script.is_file():
                rom_cmd = [
                    sys.executable,
                    str(rom_diff_script),
                    "--build-dir",
                    str(args.build_dir.resolve()),
                    "--rom",
                    str(args.rom.resolve()),
                    "--pack",
                    str(args.pack.resolve()),
                ]
                rom_proc = subprocess.run(rom_cmd, cwd=str(repo_root), capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=960)
                for line in rom_proc.stdout.splitlines():
                    print(line)
                if rom_proc.returncode != 0:
                    print(rom_proc.stderr, file=sys.stderr)
                    return 1

    socd_inputs = osc.get("socd_chord_inputs", 0)
    socd_cleaned = osc.get("socd_chords_cleaned", report.get("socd_chords_cleaned", 0))
    if args.fail_on_stops and (stops or legacy or exceptions or socd_cleaned != socd_inputs):
        return 1
    if args.fail_on_stalls and stalls:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
