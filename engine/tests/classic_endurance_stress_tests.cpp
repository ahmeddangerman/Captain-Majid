#include "captain/action_menu.hpp"
#include "captain/ai_action_candidate.hpp"
#include "captain/boundary_restart_content.hpp"
#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_character_assets.hpp"
#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_event_triggers.hpp"
#include "captain/classic_agy_logic_rules.hpp"
#include "captain/classic_agy_mod_manifest.hpp"
#include "captain/classic_agy_replay_theater.hpp"
#include "captain/classic_agy_save_slots.hpp"
#include "captain/classic_agy_script_vm.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_localization.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_direct_keeper_session.hpp"
#include "captain/classic_field_attack_choice.hpp"
#include "captain/classic_fixture_content.hpp"
#include "captain/classic_level_progression.hpp"
#include "captain/classic_match_completion.hpp"
#include "captain/classic_original_password.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include "captain/classic_penalty_session.hpp"
#include "captain/classic_result.hpp"
#include "captain/classic_special_moves.hpp"
#include "captain/defender_contact.hpp"
#include "captain/defender_selection.hpp"
#include "captain/defense_affordability.hpp"
#include "captain/energy.hpp"
#include "captain/goalkeeper.hpp"
#include "captain/keeper_state.hpp"
#include "captain/kickoff_formation.hpp"
#include "captain/match_client.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/pass_distance.hpp"
#include "captain/pass_target.hpp"
#include "captain/period_runtime.hpp"
#include "captain/period_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/shot_outcome.hpp"
#include "captain/shot_power.hpp"
#include "captain/shot_sequence.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace captain;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Fn>
void expect_invalid(Fn&& fn, const char* message) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    require(threw, message);
}

std::string serialize_session(const PhaseSessionState& state) {
    std::ostringstream out(std::ios::binary);
    write_phase_session(out, state);
    return out.str();
}

std::string serialize_runtime(const MatchRuntimeState& runtime, std::uint8_t identity_byte = 31u) {
    std::ostringstream out(std::ios::binary);
    write_match_save(out, runtime, MatchContentIdentity{{identity_byte}});
    return out.str();
}

std::unique_ptr<MatchRuntimeState> roundtrip_runtime(const MatchRuntimeState& runtime, std::uint8_t identity_byte = 31u) {
    const auto session_bytes = serialize_session(runtime.session);
    std::istringstream session_in(session_bytes, std::ios::binary);
    auto reloaded_session = std::make_unique<PhaseSessionState>(load_phase_session(session_in));
    require(serialize_session(*reloaded_session) == session_bytes,
            "CMJSESSION roundtrip altered session serialization");

    const auto match_bytes = serialize_runtime(runtime, identity_byte);
    std::istringstream match_in(match_bytes, std::ios::binary);
    auto reloaded_match = std::make_unique<MatchRuntimeState>(load_match_save(match_in, MatchContentIdentity{{identity_byte}}));
    require(serialize_runtime(*reloaded_match, identity_byte) == match_bytes &&
                serialize_session(reloaded_match->session) == session_bytes,
            "CMJMATCH roundtrip altered runtime serialization");
    return reloaded_match;
}

struct EnduranceFixture {
    std::shared_ptr<ClassicFixtureCatalog> catalog = std::make_shared<ClassicFixtureCatalog>();
    std::shared_ptr<ClassicProgressionContent> progression = std::make_shared<ClassicProgressionContent>();
    std::shared_ptr<ClassicOriginalResultRoutes> routes = std::make_shared<ClassicOriginalResultRoutes>();
    ClassicOriginalPasswordContent password{};
    ClassicLevelCurve level_curve{};
    MatchContent match_content{};

    EnduranceFixture() {
        const std::array<std::uint8_t, 11> act0{2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 1u, 11u};
        const std::array<std::uint8_t, 11> act1{15u, 13u, 14u, 20u, 16u, 12u, 19u, 18u, 21u, 17u, 22u};
        const std::array<std::uint8_t, 11> act2{34u, 27u, 28u, 20u, 29u, 23u, 24u, 17u, 26u, 1u, 21u};
        const std::array<std::uint8_t, 10> res2{25u, 31u, 16u, 18u, 19u, 22u, 30u, 32u, 33u, 15u};
        for (std::size_t i = 0; i < 11u; ++i) {
            catalog->home_seeds[i] = act0[i];
            catalog->home_seeds[12u + i] = act1[i];
            catalog->home_seeds[24u + i] = act2[i];
        }
        catalog->home_seeds[11] = 0u;
        catalog->home_seeds[23] = 2u;
        catalog->home_seeds[45] = 1u;
        for (std::size_t i = 0; i < 10u; ++i) {
            catalog->home_seeds[35u + i] = res2[i];
        }

        for (unsigned stage = 0; stage < 34u; ++stage) {
            catalog->team_records[stage] = std::vector<std::uint8_t>{
                static_cast<std::uint8_t>(stage % 4u),
                0u,
                35u,
                36u,
                37u,
                38u,
                160u,
                static_cast<std::uint8_t>(stage % 2u),
                static_cast<std::uint8_t>(stage % 2u),
                1u,
                static_cast<std::uint8_t>(35u + (stage % 2u)),
                15u};
            routes->loss_destination[stage] = static_cast<std::uint8_t>(stage);
            routes->win_event[stage] = (stage == 33u) ? 7u : 0u;
            progression->campaign_by_stage[stage] =
                stage >= 16u ? 2u : (stage >= 6u && stage < 12u ? 1u : 0u);
        }
        for (unsigned i = 0; i < 64u; ++i) {
            const auto threshold = static_cast<std::uint16_t>(100u * i);
            progression->levels.thresholds[i] = threshold;
            password.level_thresholds[i] = threshold;
            password.permutation[i] = static_cast<std::uint8_t>(i);
        }
        for (auto& row : progression->xp_remaps.source_slots) {
            for (unsigned i = 0; i < 10u; ++i) {
                row[i] = static_cast<std::uint8_t>(i);
            }
        }
        password.encoder_adjacent_cap_word = 6400u;
        password.mode_threshold = 200u;
        password.restored_mode = 17u;
        password.confirmation_marker = 201u;
        for (unsigned i = 0; i < 18u; ++i) {
            password.packed_offsets[i] = static_cast<std::uint8_t>((6u * i) / 8u);
            password.caret_positions[i] = static_cast<std::uint8_t>(11u * i);
            password.output_positions[i] = static_cast<std::uint8_t>(200u - 3u * i);
        }
        password.glyph_keys.fill(33u);
        password.keyboard_positions.fill(112u);
        password.cursor_styles.fill(7u);

        level_curve.thresholds.reserve(63u);
        for (unsigned i = 1; i <= 63u; ++i) {
            level_curve.thresholds.push_back(static_cast<std::uint16_t>(100u * i));
        }

        ShotContent shot{};
        shot.classic_fixtures = catalog;
        shot.classic_progression = progression;
        shot.classic_result_routes = routes;
        shot.field_players.ordinary.fill(0u);
        shot.goalkeepers.ordinary.fill(0u);
        shot.field_players.skills.resize(1u);
        shot.goalkeepers.skills.resize(1u);
        shot.field_players.skills[0].fill(7u);
        shot.goalkeepers.skills[0].fill(5u);
        shot.field_players.alternate.resize(221u);
        shot.goalkeepers.alternate.resize(221u);
        shot.field_players.generic_slot_offsets.fill(3u);
        shot.goalkeepers.generic_slot_offsets.fill(3u);
        shot.field_players.generic_slot_offsets[0] = 2u;
        shot.goalkeepers.generic_slot_offsets[0] = 2u;
        shot.field_players.team_types = *catalog->team_records[0];
        shot.goalkeepers.team_types = shot.field_players.team_types;
        shot.world_step = WorldStepContent{};
        for (unsigned i = 0; i < 96u; ++i) {
            shot.world_step->stamina_curve[i] = static_cast<std::uint16_t>(1000u + 10u * i);
        }
        shot.experience = ExperienceContent{};
        shot.experience->campaign_offsets = {0u, 35u, 35u};
        shot.experience->player_mappings.fill(0xFFu);
        for (std::uint8_t type = 1u; type <= 34u; ++type) {
            shot.experience->player_mappings[type] = static_cast<std::uint8_t>((type - 1u) % 10u);
            shot.experience->player_mappings[35u + type] = static_cast<std::uint8_t>((34u - type) % 10u);
        }
        shot.experience->reward_factors.fill(64u);
        for (unsigned stage = 0; stage < 34u; ++stage) {
            shot.experience->stage_bases[stage] = static_cast<std::uint16_t>(120u + stage * 15u);
        }
        shot.ai_keeper_choice = std::make_shared<AiKeeperContent>();
        shot.ai_field_choice = AiFieldChoiceContent{};
        shot.ai_field_choice->rows.resize(1u);
        shot.ai_area_choice = AiAreaChoiceContent{};
        auto restart = std::make_shared<ClassicFixtureRestartRows>();
        for (auto& row : restart->action_rows) {
            row.fill(0x11u);
        }
        restart->action_rows[1].fill(0x22u);
        for (auto& row : restart->recipient_rows) {
            row.fill(0x14u);
        }
        shot.classic_fixture_restarts = restart;
        shot.boundary_restart = BoundaryRestartContent{};
        shot.boundary_restart->throw_in_takers.fill(1u);
        for (auto& row : shot.boundary_restart->taker_navigation) {
            row.fill(1u);
        }
        shot.selected_classic_stage = std::uint8_t{0};

        match_content.data = std::move(shot);
        match_content.period_observation = ClassicLifecyclePeriodObservation{};
        match_content.period_observation->kickoff_display_travel = std::uint16_t{0};
    }
};

std::unique_ptr<MatchRuntimeState> make_period_end_runtime(
    std::uint8_t stage,
    std::uint8_t home_goals,
    std::uint8_t away_goals) {
    auto runtime = std::make_unique<MatchRuntimeState>();
    runtime->mode = MatchTimingMode::provisional_demo;
    runtime->demo_rng = static_cast<std::uint32_t>(47u + stage);
    runtime->last_sequence = 9u;
    auto& s = runtime->session;
    s.phase = FieldSessionPhase::period_end;
    auto& f = s.current.field;
    f.side = 11u;
    f.ball_owner = 17u;
    f.ball_x = 120u;
    f.ball_y = 140u;
    f.ball_cell = field_cell_at(f.ball_x, f.ball_y);
    f.elapsed = 1u;
    for (unsigned id = 0; id < 22u; ++id) {
        f.roster[id] = {static_cast<std::uint8_t>(id == 0u ? 33u : 1u), 1u, 220u};
    }
    s.experience = ExperienceState{};
    s.experience->opponent_stage = stage;
    s.experience->totals[10] = 256u;
    s.recovery = RecoveryContext{};
    s.control = ControlContext{};
    s.control->controlled_player = 1u;
    s.scheduling = SchedulingContext{};
    s.action = ActionContext{};
    s.action->action = 9u;
    s.score = MatchScoreContext{home_goals, away_goals, 0u};
    validate_phase_session(s);
    return runtime;
}

std::unique_ptr<MatchRuntimeState> make_completion_runtime(
    std::uint8_t stage,
    std::uint8_t final_period,
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    const std::array<std::uint16_t, 11>& xp_totals,
    std::uint8_t home_level) {
    auto runtime = std::make_unique<MatchRuntimeState>();
    auto& s = runtime->session;
    s.phase = FieldSessionPhase::match_result_pending;
    auto& f = s.current.field;
    f.side = 0u;
    f.ball_owner = 1u;
    f.ball_x = 108u;
    f.ball_y = 120u;
    f.ball_cell = field_cell_at(f.ball_x, f.ball_y);
    for (unsigned id = 0; id < 22u; ++id) {
        f.roster[id] = {4u, id < 11u ? home_level : std::uint8_t{20u}, static_cast<std::uint16_t>(0x7701u + id)};
    }
    s.action = ActionContext{};
    s.recovery = RecoveryContext{};
    s.control = ControlContext{};
    s.scheduling = SchedulingContext{};
    s.score = MatchScoreContext{home_goals, away_goals, 199u};
    s.experience = ExperienceState{};
    s.experience->opponent_stage = stage;
    s.experience->totals = xp_totals;
    s.lifecycle = ClassicMatchLifecycleContext{};
    auto& life = *s.lifecycle;
    life.stage = ClassicMatchLifecycleStage::result_pending;
    life.period27 = final_period;
    life.opening44f = std::uint8_t{0};
    life.opponent2b = static_cast<std::uint8_t>(stage + 3u);
    life.dispatch = ClassicPeriodDispatchContext{
        final_period, stage, *life.opponent2b, 0u, {home_goals, away_goals}};
    s.campaign = ClassicCampaignSessionContext{};
    s.campaign->misugi44d = std::uint8_t{0};
    s.campaign->reserves = std::array<FieldPlayerState, 10>{};
    for (auto& player : *s.campaign->reserves) {
        player = {4u, 20u, 0x6621u};
    }
    runtime->ball_fraction = MatchBallFraction{17u, 211u};
    runtime->random_memory.known[0xe4] = true;
    runtime->random_memory.bytes[0xe4] = stage;
    validate_phase_session(s);
    return runtime;
}

std::unique_ptr<MatchStepResult> step_match_heap(
    const MatchRuntimeState& runtime,
    const MatchInput& input,
    const MatchContent& content) {
    return std::make_unique<MatchStepResult>(step_match(runtime, input, content));
}

std::unique_ptr<MatchRuntimeState> step_period_boundary(
    const MatchRuntimeState& start,
    ClassicMatchPeriod finished_period,
    std::uint8_t stage,
    const MatchContent& base_content) {
    auto content = std::make_unique<MatchContent>(base_content);
    content->period_transition = ClassicPeriodSessionInput{};
    content->period_transition->finished_period = finished_period;
    content->period_transition->original = ClassicOriginalPeriodContext{
        stage, static_cast<std::uint8_t>(stage + 3u), static_cast<std::uint8_t>((stage & 1u) ? 11u : 0u), std::uint8_t{0}};
    content->period_transition->kickoff_display_travel = std::uint16_t{0x1234u};

    auto current = std::make_unique<MatchRuntimeState>(start);
    const auto stale_seq_before = serialize_runtime(*current);
    const auto stale_res = step_match_heap(*current, {MatchInputKind::tick, current->last_sequence}, *content);
    require(stale_res->unsupported == UnsupportedCapability::input_sequence &&
                serialize_runtime(stale_res->state) == stale_seq_before &&
                serialize_runtime(*current) == stale_seq_before,
            "Duplicate sequence was accepted or mutated period state");

    for (unsigned guard = 0; guard < 6u; ++guard) {
        const auto phase = current->session.phase;
        if (phase == FieldSessionPhase::goal_kickoff_pending ||
            phase == FieldSessionPhase::match_result_pending ||
            phase == FieldSessionPhase::penalty_shootout_pending) {
            break;
        }
        const auto wrong_kind = phase == FieldSessionPhase::period_end
                                    ? MatchInputKind::presentation_complete
                                    : MatchInputKind::tick;
        const auto before_bytes = serialize_runtime(*current);
        const auto rejected = step_match_heap(*current, {wrong_kind, current->last_sequence + 1u}, *content);
        require(rejected->unsupported == UnsupportedCapability::presentation &&
                    serialize_runtime(rejected->state) == before_bytes &&
                    serialize_runtime(*current) == before_bytes,
                "Wrong presentation/tick kind was accepted or mutated state");

        const auto kind = phase == FieldSessionPhase::period_end
                              ? MatchInputKind::tick
                              : MatchInputKind::presentation_complete;
        auto next = step_match_heap(*current, {kind, current->last_sequence + 1u}, *content);
        require(!next->unsupported, "Period transition rejected valid step");
        current = roundtrip_runtime(next->state);
    }
    return current;
}

ClassicPenaltyShootoutState run_shootout_for_stage(std::uint8_t stage) {
    auto shootout = begin_classic_penalty_shootout(static_cast<std::uint8_t>((stage & 1u) ? 11u : 0u));
    if (stage % 6u == 0u) {
        // Sudden death in round 6 after 4-4 tie over first 5 rounds.
        for (unsigned round = 0; round < 5u; ++round) {
            const bool score_kick = (round < 4u);
            shootout = record_classic_penalty_kick(shootout, score_kick);
            shootout = record_classic_penalty_kick(shootout, score_kick);
        }
        require(!shootout.complete, "Tied 5-round shootout ended before sudden death");
        shootout = record_classic_penalty_kick(shootout, true);
        shootout = record_classic_penalty_kick(shootout, false);
    } else {
        // Home wins cleanly in regulation 5 rounds.
        for (unsigned round = 0; round < 4u; ++round) {
            const bool first_scores = (shootout.current_side == 0u) ? true : (round < 2u);
            shootout = record_classic_penalty_kick(shootout, first_scores);
            const bool second_scores = (shootout.current_side == 0u) ? true : (round < 2u);
            shootout = record_classic_penalty_kick(shootout, second_scores);
        }
    }
    require(shootout.complete && shootout.winner == ClassicMatchOutcome::home_win,
            "Shootout did not conclude cleanly with home_win");
    expect_invalid([&] { (void)record_classic_penalty_kick(shootout, true); },
                   "Completed shootout accepted an extra kick");
    return shootout;
}

void verify_original_penalty_handoff_roundtrip(std::uint8_t stage) {
    auto pk_runtime = std::make_unique<MatchRuntimeState>();
    pk_runtime->mode = MatchTimingMode::original_backed;
    pk_runtime->ball_fraction = MatchBallFraction{17u, 211u};
    auto& s = pk_runtime->session;
    s.phase = FieldSessionPhase::penalty_shootout_pending;
    auto& f = s.current.field;
    f.side = 11u;
    f.ball_owner = 17u;
    f.ball_x = 108u;
    f.ball_y = 120u;
    f.ball_cell = field_cell_at(f.ball_x, f.ball_y);
    f.random_first = static_cast<std::uint8_t>(64u + stage);
    f.random_second = static_cast<std::uint8_t>(91u - stage);
    for (auto& p : f.roster) {
        p = {4u, 1u, 400u};
    }
    f.keepers[0] = {17u, 23u, 7u, 9u};
    f.keepers[1] = {29u, 31u, 11u, 13u};
    s.score = MatchScoreContext{2u, 2u, 4u};
    s.experience = ExperienceState{};
    s.action = ActionContext{};
    s.action->menu_route = 1u;
    s.action->move_flags = 3u;
    s.action->move_effect = 6u;
    s.action->power = 12u;
    s.recovery = RecoveryContext{};
    s.recovery->opposing_player = 4u;
    s.recovery->attack_subtype = 1u;
    s.recovery->ball_variant = 1u;
    s.control = ControlContext{};
    s.control->controlled_player = 1u;
    s.control->last_carrier_cell = 128u;
    s.scheduling = SchedulingContext{};
    validate_phase_session(s);

    ClassicOriginalPenaltyEntry entry{};
    entry.actual_goals610 = std::array<std::uint8_t, 2>{0u, 0u};
    entry.count430 = std::uint8_t{77};
    entry.cursor624 = std::uint8_t{4};
    entry.first_side619 = std::uint8_t{248};
    entry.retained_distance62b = std::uint8_t{3};
    entry.order431 = {2u, 8u, 4u, 10u, 6u, 1u, 3u, 5u, 7u, 9u};
    entry.order_known_mask = 1023u;
    pk_runtime->session = begin_classic_original_penalty_session(s, entry);
    validate_classic_original_penalty_state(pk_runtime->session);
    const auto reloaded = roundtrip_runtime(*pk_runtime);
    require(reloaded->session.original_penalty &&
                reloaded->session.original_penalty->stage == ClassicOriginalPenaltyStage::order_entry,
            "Original PK session lost stage across save/load roundtrip");
}

std::string run_stage_cycle(const EnduranceFixture& fx, std::uint8_t stage, ClassicCampaignState& campaign, std::vector<std::string>& trace_out) {
        const auto opponent_team = static_cast<std::uint8_t>(stage + 3u);
        const bool tied_regulation = (stage % 3u == 0u);
        const std::uint8_t home_goals = tied_regulation ? 2u : 3u;
        const std::uint8_t away_goals = tied_regulation ? 2u : 1u;

        ClassicStageDefinition stage_def{};
        stage_def.stage = stage;
        stage_def.campaign = fx.progression->campaign_by_stage[stage];
        stage_def.opponent_team = opponent_team;
        stage_def.away_lineup.fill({0u, static_cast<std::uint8_t>(10u + (stage % 15u)), std::nullopt});

        const auto fixture_spec = build_classic_campaign_fixture(
            campaign, stage_def, static_cast<std::uint8_t>((stage & 1u) ? 11u : 0u));
        const auto expected_clock = classic_regulation_half_clock(opponent_team);
        require(fixture_spec.half_clock == expected_clock, "Campaign fixture half clock mismatch");

        // 1. Halftime (1st Half -> 2nd Half) with save/load + atomic rejections.
        auto p0_end = make_period_end_runtime(stage, home_goals, away_goals);
        auto half2_kickoff = step_period_boundary(*p0_end, ClassicMatchPeriod::first_half, stage, fx.match_content);
        require(half2_kickoff->session.phase == FieldSessionPhase::goal_kickoff_pending &&
                    half2_kickoff->session.current.clock.remaining == expected_clock,
                "Halftime transition did not preserve opponent regulation clock");
        trace_out.push_back(serialize_runtime(*half2_kickoff));

        // 2. 2nd Half -> Extra Time -> Penalty Shootout (for tied stages) or Finish Match.
        std::optional<ClassicPenaltyShootoutState> shootout{};
        ClassicMatchPeriod final_period = ClassicMatchPeriod::second_half;
        auto p1_end = make_period_end_runtime(stage, home_goals, away_goals);
        auto after_reg = step_period_boundary(*p1_end, ClassicMatchPeriod::second_half, stage, fx.match_content);
        if (tied_regulation) {
            if (stage >= 6u && stage <= 10u) {
                require(after_reg->session.phase == FieldSessionPhase::penalty_shootout_pending,
                        "High School stage 6..10 tie did not skip Extra Time directly to shootout");
                final_period = ClassicMatchPeriod::second_half;
            } else {
                require(after_reg->session.phase == FieldSessionPhase::goal_kickoff_pending &&
                            after_reg->session.current.clock.remaining == 90u,
                        "Tied regulation did not enter 90-tick Extra Time 1st Half");
                auto et1_end = make_period_end_runtime(stage, home_goals, away_goals);
                auto et2_kickoff = step_period_boundary(*et1_end, ClassicMatchPeriod::extra_first_half, stage, fx.match_content);
                require(et2_kickoff->session.phase == FieldSessionPhase::goal_kickoff_pending &&
                            et2_kickoff->session.current.clock.remaining == 90u,
                        "Extra Time 1st Half did not enter 90-tick Extra Time 2nd Half");
                auto et2_end = make_period_end_runtime(stage, home_goals, away_goals);
                auto pk_entry = step_period_boundary(*et2_end, ClassicMatchPeriod::extra_second_half, stage, fx.match_content);
                require(pk_entry->session.phase == FieldSessionPhase::penalty_shootout_pending,
                        "Tied Extra Time did not reach penalty shootout boundary");
                final_period = ClassicMatchPeriod::extra_second_half;
            }
            verify_original_penalty_handoff_roundtrip(stage);
            shootout = run_shootout_for_stage(stage);
        } else {
            require(after_reg->session.phase == FieldSessionPhase::match_result_pending,
                    "Non-tied regulation did not enter match_result_pending");
        }
        const auto match_summary = summarize_classic_match_result(
            final_period, MatchScoreContext{home_goals, away_goals, 0u}, shootout);
        require(match_summary.outcome == ClassicMatchOutcome::home_win &&
                    match_summary.decided_by_penalties == tied_regulation &&
                    match_summary.campaign_advances,
                "Match result summary mismatch across 34-stage sweep");

        // 3. Match Completion runtime (`summary -> commit -> next stage`) + atomic error check.
        const auto act = fx.progression->campaign_by_stage[stage];
        auto completion_in = make_completion_runtime(
            stage,
            static_cast<std::uint8_t>(final_period),
            tied_regulation ? static_cast<std::uint8_t>(3u) : home_goals,
            away_goals,
            campaign.campaign_xp[act],
            campaign.player_levels[1]);
        const auto summary_step = step_match_heap(
            *completion_in, client_input(*completion_in, 0u, 0u, false), fx.match_content);
        require(!summary_step->unsupported && summary_step->state.session.campaign &&
                    summary_step->state.session.campaign->last_result &&
                    summary_step->state.session.campaign->last_result->stage == ClassicCompletedMatchStage::summary,
                "Completion summary step failed during 34-stage sweep");
        const auto saved_summary = roundtrip_runtime(summary_step->state);

        // Reject completion ACK atomically when a required provider is missing
        // (`classic_fixture_restarts` for stages 0..32 continuation; `classic_result_routes` for stage 33 ending).
        auto incomplete_content = std::make_unique<MatchContent>(fx.match_content);
        if (stage < 33u) {
            incomplete_content->data->classic_fixture_restarts.reset();
        } else {
            incomplete_content->data->classic_result_routes.reset();
        }
        const auto summary_before = serialize_runtime(*saved_summary);
        const auto rejected_commit = step_match_heap(
            *saved_summary, client_input(*saved_summary, 0u, 0u, true), *incomplete_content);
        require(rejected_commit->unsupported &&
                    serialize_runtime(rejected_commit->state) == summary_before,
                "Missing provider completion ACK was accepted or mutated state");

        const auto commit_step = step_match_heap(
            *saved_summary, client_input(*saved_summary, 0u, 0u, true), fx.match_content);
        if (commit_step->unsupported || !commit_step->state.session.campaign ||
            !commit_step->state.session.campaign->last_result) {
            throw std::runtime_error("Completion commit step failed at stage " + std::to_string(stage) + ": " +
                                     commit_step->diagnostic);
        }
        const auto continued_runtime = roundtrip_runtime(commit_step->state);
        if (stage == 33u) {
            require(continued_runtime->session.campaign->last_result->stage == ClassicCompletedMatchStage::ending,
                    "Stage 33 completion did not enter ClassicCompletedMatchStage::ending");
        } else {
            require(continued_runtime->session.campaign->last_result->stage == ClassicCompletedMatchStage::continued,
                    "Non-final completion did not advance to next stage fixture");
        }
        trace_out.push_back(serialize_runtime(*continued_runtime));

        // 4. Campaign XP, Level Progression, Binary CMJCAMP1 Roundtrip, and CMJPWD01 Continue Verification.
        auto post_xp = award_classic_original_campaign_experience(
            *saved_summary->session.experience,
            ClassicOriginalCampaignResult::win,
            *fx.match_content.data->experience);
        post_xp.totals[10] = 0u;
        post_xp.campaign = default_classic_campaign_for_stage(stage);
        const auto expected_remapped = stage < 33u
            ? remap_classic_original_campaign_experience(
                  post_xp.totals, static_cast<std::uint8_t>(stage + 1u), fx.progression->xp_remaps)
            : post_xp.totals;
        for (std::size_t i = 0; i < 10u; ++i) {
            require(expected_remapped[i] == continued_runtime->session.experience->totals[i],
                    "Completion runtime XP award disagreed with original campaign XP award");
        }

        FieldRoster post_roster{};
        post_roster[0] = {33u, campaign.player_levels[33], 400u};
        for (std::size_t i = 1u; i < 11u; ++i) {
            const auto t = stage_def.default_home_types[i];
            post_roster[i] = {t, campaign.player_levels[t], 400u};
        }
        const auto leveled = apply_classic_post_match_levels(
            post_roster, post_xp, *fx.match_content.data->experience, fx.level_curve);
        for (std::size_t i = 0u; i < 11u; ++i) {
            require(leveled.roster[i].level >= post_roster[i].level, "Post-match level progression regressed");
        }

        const auto campaign_next = apply_classic_campaign_match_outcome(
            campaign,
            post_roster,
            post_xp,
            ClassicResultRoute::home_win_scene,
            *fx.match_content.data->experience,
            fx.level_curve);
        require((stage < 33u && campaign_next.stage_advanced && campaign_next.state.current_stage == stage + 1u) ||
                    (stage == 33u && campaign_next.campaign_finished && campaign_next.state.completed),
                "Campaign progression failed to advance/finish stage");

        const auto camp_bytes = serialize_classic_campaign(campaign_next.state);
        require(camp_bytes.size() == 116u, "Serialized CMJCAMP1 size mismatch");
        const auto camp_restored = deserialize_classic_campaign(camp_bytes);
        require(serialize_classic_campaign(camp_restored) == camp_bytes, "CMJCAMP1 roundtrip mismatch");

        if (stage < 33u) {
            const std::array<std::uint8_t, 2> entropy{
                static_cast<std::uint8_t>((stage * 17u) & 0xFFu),
                static_cast<std::uint8_t>((stage * 29u + 7u) & 0xFFu)};
            const auto symbols = encode_classic_campaign_original_password(
                camp_restored, *fx.progression, fx.password, entropy);

            ClassicOriginalCampaignContinueState continue_state{};
            require(apply_classic_original_password(
                        continue_state,
                        symbols,
                        fx.password,
                        *fx.progression,
                        *fx.match_content.data->experience,
                        *fx.catalog),
                    "Valid CMJPWD01 password failed decode across 34-stage sweep");
            require(continue_state.campaign.current_stage == stage + 1u &&
                        continue_state.opponent_team == static_cast<std::uint8_t>(stage + 4u),
                    "Decoded CMJPWD01 password resumed wrong stage/opponent");

            // Flip symbol 0 checksum -> atomic rejection without mutating continue_state.
            auto bad_symbols = symbols;
            bad_symbols[17] = static_cast<std::uint8_t>((bad_symbols[17] + 1u) % 64u);
            const auto saved_camp = serialize_classic_campaign(continue_state.campaign);
            const auto saved_act = continue_state.campaign_act;
            const auto saved_team = continue_state.opponent_team;
            require(!apply_classic_original_password(
                        continue_state,
                        bad_symbols,
                        fx.password,
                        *fx.progression,
                        *fx.match_content.data->experience,
                        *fx.catalog),
                    "Corrupted CMJPWD01 password was accepted");
            require(serialize_classic_campaign(continue_state.campaign) == saved_camp &&
                        continue_state.campaign_act == saved_act &&
                        continue_state.opponent_team == saved_team,
                    "Rejected CMJPWD01 password mutated continue state");

            std::string sym_str(symbols.begin(), symbols.end());
            trace_out.push_back(std::move(sym_str));
        }

        trace_out.push_back(std::string(camp_bytes.begin(), camp_bytes.end()));
        campaign = camp_restored;
        return std::string(camp_bytes.begin(), camp_bytes.end());
}

std::string run_single_campaign_sweep(const EnduranceFixture& fx, std::vector<std::string>& trace_out) {
    ClassicCampaignState campaign{};
    campaign.player_levels.fill(1u);
    campaign.player_levels[0] = 0u;
    trace_out.clear();

    std::string last_camp;
    for (std::uint8_t stage = 0u; stage < 34u; ++stage) {
        last_camp = run_stage_cycle(fx, stage, campaign, trace_out);
    }

    require(campaign.completed && campaign.total_matches_played == 34u,
            "Completed 34-stage sweep did not record 34 matches");
    return last_camp;
}

std::uint32_t match_save_crc32(const std::string& data) {
    std::uint32_t crc = 0xffffffffu;
    for (unsigned char c : data) {
        crc ^= c;
        for (unsigned i = 0; i < 8u; ++i) {
            crc = (crc >> 1u) ^ (0xedb88320u & static_cast<std::uint32_t>(-static_cast<std::int32_t>(crc & 1u)));
        }
    }
    return ~crc;
}

void write_le32(std::string& buf, std::size_t offset, std::uint32_t value) {
    for (std::size_t i = 0; i < 4u; ++i) {
        buf[offset + i] = static_cast<char>((value >> (8u * i)) & 0xffu);
    }
}

std::string build_match_save_packet(std::uint8_t version, const std::string& payload) {
    std::string out = "CMJMATCH";
    out.push_back(static_cast<char>(version));
    out.resize(17u, '\0');
    write_le32(out, 9u, static_cast<std::uint32_t>(payload.size()));
    write_le32(out, 13u, match_save_crc32(payload));
    out.append(payload);
    return out;
}

std::string serialize_password_content(const ClassicOriginalPasswordContent& c) {
    std::string out = "CMJPWD01";
    const auto byte = [&](std::uint8_t v) { out.push_back(static_cast<char>(v)); };
    const auto word = [&](std::uint16_t v) {
        byte(static_cast<std::uint8_t>(v & 0xffu));
        byte(static_cast<std::uint8_t>(v >> 8u));
    };
    for (const auto v : c.level_thresholds) word(v);
    word(c.encoder_adjacent_cap_word);
    for (const auto v : c.permutation) byte(v);
    for (const auto v : c.packed_offsets) byte(v);
    word(c.checksum_bias);
    byte(c.mode_threshold);
    byte(c.restored_mode);
    byte(c.confirmation_marker);
    for (const auto v : c.glyph_keys) byte(v);
    for (const auto v : c.keyboard_positions) byte(v);
    for (const auto v : c.cursor_styles) byte(v);
    for (const auto v : c.caret_positions) byte(v);
    for (const auto v : c.output_positions) byte(v);
    for (const auto v : c.movement_raw) byte(v);
    return out;
}

void assert_match_save_rejected_atomically(
    const std::string& raw,
    const MatchContentIdentity& identity,
    const std::string& baseline_bytes,
    MatchRuntimeState& target,
    const char* message,
    std::uint8_t baseline_identity_byte = 31u) {
    expect_invalid([&] {
        std::istringstream in(raw, std::ios::binary);
        target = load_match_save(in, identity);
    }, message);
    require(serialize_runtime(target, baseline_identity_byte) == baseline_bytes,
            "Rejected CMJMATCH load mutated target MatchRuntimeState");
}

void assert_session_rejected_atomically(
    const std::string& raw,
    const std::string& baseline_bytes,
    PhaseSessionState& target,
    const char* message) {
    expect_invalid([&] {
        std::istringstream in(raw, std::ios::binary);
        target = load_phase_session(in);
    }, message);
    require(serialize_session(target) == baseline_bytes,
            "Rejected CMJSESSION load mutated target PhaseSessionState");
}

void test_fuzz_match_save_and_phase_session_invariants() {
    auto fx = std::make_unique<EnduranceFixture>();
    auto base_rt = make_period_end_runtime(5u, 2u, 1u);
    auto comp_rt = make_completion_runtime(18u, 1u, 3u, 1u, {}, 5u);
    const std::array<const MatchRuntimeState*, 2> samples{base_rt.get(), comp_rt.get()};

    auto target_rt = std::make_unique<MatchRuntimeState>(*base_rt);
    const auto target_rt_bytes = serialize_runtime(*target_rt, 31u);
    auto target_sess = std::make_unique<PhaseSessionState>(base_rt->session);
    const auto target_sess_bytes = serialize_session(*target_sess);

    std::mt19937 rng(0x5A17C0DEu);

    for (const auto* sample : samples) {
        const auto raw_match = serialize_runtime(*sample, 31u);
        const auto raw_session = serialize_session(sample->session);
        require(raw_match.size() > 17u + 36u, "Unexpected tiny CMJMATCH sample");

        // 1. Wrong content identity & zero identity rejections.
        assert_match_save_rejected_atomically(
            raw_match, MatchContentIdentity{{99u}}, target_rt_bytes, *target_rt,
            "CMJMATCH load accepted mismatched content identity");
        expect_invalid([&] {
            std::istringstream in(raw_match, std::ios::binary);
            (void)load_match_save(in, MatchContentIdentity{});
        }, "CMJMATCH load accepted all-zero identity");

        // 2. Every magic byte flip, bad versions, declared size mismatches, truncations, trailing bytes.
        for (std::size_t i = 0; i < 8u; ++i) {
            auto bad = raw_match;
            bad[i] ^= 0x5Au;
            assert_match_save_rejected_atomically(
                bad, MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "CMJMATCH load accepted corrupted magic header");
        }
        for (std::uint8_t bad_ver : {std::uint8_t{0}, std::uint8_t{22}, std::uint8_t{255}}) {
            auto bad = raw_match;
            bad[8] = static_cast<char>(bad_ver);
            assert_match_save_rejected_atomically(
                bad, MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "CMJMATCH load accepted unsupported format version");
        }
        for (std::uint32_t bad_size : {std::uint32_t{0}, std::uint32_t{15}, std::uint32_t{1024u * 1024u + 1u}, std::uint32_t{0xFFFFFFFFu}}) {
            auto bad = raw_match;
            write_le32(bad, 9u, bad_size);
            assert_match_save_rejected_atomically(
                bad, MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "CMJMATCH load accepted out-of-bounds declared payload size");
        }
        for (std::size_t len = 0; len < raw_match.size(); len += (len < 24u ? 1u : 19u)) {
            assert_match_save_rejected_atomically(
                raw_match.substr(0u, len), MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "Truncated CMJMATCH stream was accepted");
        }
        assert_match_save_rejected_atomically(
            raw_match + '\x00', MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
            "CMJMATCH stream with trailing byte was accepted");

        // 3. Single-byte bit flips across header & payload WITHOUT CRC update.
        for (std::size_t pos = 0; pos < raw_match.size(); pos += 7u) {
            auto flipped = raw_match;
            flipped[pos] ^= static_cast<char>(1u << (pos % 8u));
            assert_match_save_rejected_atomically(
                flipped, MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "CMJMATCH CRC check failed to reject single-bit corruption");
        }

        // 4. Adversarial payload mutations WITH valid recomputed CRC32 (bypassing CRC to test structural validators!).
        const std::uint8_t ver = static_cast<std::uint8_t>(raw_match[8]);
        const std::string valid_payload = raw_match.substr(17u);
        {
            // Zero/oversized session_size inside valid CRC wrapper.
            auto p0 = valid_payload;
            write_le32(p0, 32u, 0u);
            assert_match_save_rejected_atomically(
                build_match_save_packet(ver, p0), MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "CMJMATCH accepted zero embedded session size");

            auto p_over = valid_payload;
            write_le32(p_over, 32u, static_cast<std::uint32_t>(valid_payload.size()));
            assert_match_save_rejected_atomically(
                build_match_save_packet(ver, p_over), MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "CMJMATCH accepted embedded session size exceeding payload");

            auto p_max = valid_payload;
            write_le32(p_max, 32u, 0xFFFFFFFFu);
            assert_match_save_rejected_atomically(
                build_match_save_packet(ver, p_max), MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "CMJMATCH accepted 0xFFFFFFFF embedded session size");
        }

        // 4b. Fuzz outer runtime fields (after identity + session) with valid CRC32.
        const std::size_t outer_offset = 36u + raw_session.size();
        for (unsigned iter = 0; iter < 300u; ++iter) {
            auto mutated = valid_payload;
            const unsigned flips = 1u + (rng() % 4u);
            for (unsigned f = 0; f < flips; ++f) {
                const std::size_t idx = outer_offset + (rng() % (mutated.size() - outer_offset));
                mutated[idx] = static_cast<char>(rng() & 0xffu);
            }
            const auto pkt = build_match_save_packet(ver, mutated);
            try {
                std::istringstream in(pkt, std::ios::binary);
                auto loaded = std::make_unique<MatchRuntimeState>(load_match_save(in, MatchContentIdentity{{31u}}));
                // If an accidental valid structural variant passed, it must re-serialize cleanly.
                const auto re_bytes = serialize_runtime(*loaded, 31u);
                require(!re_bytes.empty(), "Valid fuzzed CMJMATCH failed re-serialization");
            } catch (const std::invalid_argument&) {
                // Expected clean rejection.
            }
            require(serialize_runtime(*target_rt, 31u) == target_rt_bytes,
                    "CMJMATCH fuzz iteration mutated caller target state");
        }

        // 5. CMJSESSION direct fuzzing: magic, versions, truncations, trailing bytes, field/slot bounds.
        for (std::size_t i = 0; i < 10u; ++i) {
            auto bad = raw_session;
            bad[i] ^= 0x3Cu;
            assert_session_rejected_atomically(
                bad, target_sess_bytes, *target_sess,
                "CMJSESSION accepted corrupted magic header");
        }
        for (std::uint8_t bad_ver : {std::uint8_t{0}, std::uint8_t{'0'}, std::uint8_t{'@'}, std::uint8_t{163}, std::uint8_t{255}}) {
            auto bad = raw_session;
            bad[10] = static_cast<char>(bad_ver);
            assert_session_rejected_atomically(
                bad, target_sess_bytes, *target_sess,
                "CMJSESSION accepted unsupported session version");
        }
        for (std::size_t len = 0; len < raw_session.size(); len += (len < 20u ? 1u : 17u)) {
            assert_session_rejected_atomically(
                raw_session.substr(0u, len), target_sess_bytes, *target_sess,
                "Truncated CMJSESSION stream was accepted");
        }
        assert_session_rejected_atomically(
            raw_session + '\x01', target_sess_bytes, *target_sess,
            "CMJSESSION stream with trailing byte was accepted");

        // Nested envelope / invalid envelope length attack on CMJSESSION v158/v159/v162.
        for (std::uint8_t env_ver : {std::uint8_t{158}, std::uint8_t{159}}) {
            for (std::uint32_t bad_len : {std::uint32_t{0}, std::uint32_t{4097}, std::uint32_t{0xFFFFFFFFu}}) {
                std::string crafted = "CMJSESSION";
                crafted.push_back(static_cast<char>(env_ver));
                crafted.resize(15u, '\0');
                write_le32(crafted, 11u, bad_len);
                assert_session_rejected_atomically(
                    crafted, target_sess_bytes, *target_sess,
                    "CMJSESSION envelope accepted out-of-bounds context length");
            }
        }
        {
            std::string nested162 = "CMJSESSION";
            nested162.push_back(static_cast<char>(162u));
            nested162.push_back('\x05');
            nested162.resize(16u, '\0');
            write_le32(nested162, 12u, static_cast<std::uint32_t>(raw_session.size()));
            nested162.append(raw_session);
            // If raw_session itself starts with v162, nested 162 must be rejected; otherwise force inner 162.
            std::string inner162 = "CMJSESSION";
            inner162.push_back(static_cast<char>(162u));
            inner162.resize(32u, '\0');
            std::string outer162 = "CMJSESSION";
            outer162.push_back(static_cast<char>(162u));
            outer162.push_back('\x03');
            outer162.resize(16u, '\0');
            write_le32(outer162, 12u, static_cast<std::uint32_t>(inner162.size()));
            outer162.append(inner162);
            assert_session_rejected_atomically(
                outer162, target_sess_bytes, *target_sess,
                "CMJSESSION accepted nested v162 physical distance envelope");
        }

        for (unsigned iter = 0; iter < 500u; ++iter) {
            auto mutated = raw_session;
            const unsigned flips = 1u + (rng() % 5u);
            for (unsigned f = 0; f < flips; ++f) {
                const std::size_t idx = 10u + (rng() % (mutated.size() - 10u));
                mutated[idx] = static_cast<char>(rng() & 0xffu);
            }
            try {
                std::istringstream in(mutated, std::ios::binary);
                auto loaded = std::make_unique<PhaseSessionState>(load_phase_session(in));
                const auto re_bytes = serialize_session(*loaded);
                require(!re_bytes.empty(), "Valid fuzzed CMJSESSION failed re-serialization");
            } catch (const std::invalid_argument&) {
                // Expected clean rejection.
            }
            require(serialize_session(*target_sess) == target_sess_bytes,
                    "CMJSESSION fuzz iteration mutated caller target state");
        }
    }
    (void)fx;
}

void test_fuzz_campaign_and_original_password_atomicity() {
    auto fx = std::make_unique<EnduranceFixture>();

    // 1. CMJCAMP1 binary fuzzing with atomic target preservation.
    ClassicCampaignState valid_camp{};
    valid_camp.current_stage = 17u;
    valid_camp.total_matches_played = 17u;
    valid_camp.retries = 2u;
    valid_camp.player_levels.fill(5u);
    valid_camp.player_levels[0] = 0u;
    const auto raw_camp = serialize_classic_campaign(valid_camp);
    ClassicCampaignState target_camp = valid_camp;
    const auto target_camp_bytes = serialize_classic_campaign(target_camp);

    for (std::size_t len = 0; len < raw_camp.size(); ++len) {
        expect_invalid([&] { target_camp = deserialize_classic_campaign(std::vector<std::uint8_t>(raw_camp.begin(), raw_camp.begin() + static_cast<std::ptrdiff_t>(len))); },
                       "Truncated CMJCAMP1 was accepted");
        require(serialize_classic_campaign(target_camp) == target_camp_bytes, "Truncated CMJCAMP1 mutated target");
    }
    {
        auto extended = raw_camp;
        extended.push_back(0u);
        expect_invalid([&] { target_camp = deserialize_classic_campaign(extended); },
                       "Oversized CMJCAMP1 was accepted");
        require(serialize_classic_campaign(target_camp) == target_camp_bytes, "Oversized CMJCAMP1 mutated target");
    }
    for (std::size_t i = 0; i < 8u; ++i) {
        auto bad = raw_camp;
        bad[i] ^= 0xFFu;
        expect_invalid([&] { target_camp = deserialize_classic_campaign(bad); }, "Bad CMJCAMP1 magic accepted");
    }
    for (std::uint8_t bad_ver : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{255}}) {
        auto bad = raw_camp;
        bad[8] = bad_ver;
        expect_invalid([&] { target_camp = deserialize_classic_campaign(bad); }, "Bad CMJCAMP1 version accepted");
    }
    for (std::uint8_t bad_stage : {std::uint8_t{34}, std::uint8_t{63}, std::uint8_t{255}}) {
        auto bad = raw_camp;
        bad[9] = bad_stage;
        expect_invalid([&] { target_camp = deserialize_classic_campaign(bad); }, "Out-of-range CMJCAMP1 stage accepted");
    }
    for (std::uint8_t bad_done : {std::uint8_t{2}, std::uint8_t{255}}) {
        auto bad = raw_camp;
        bad[10] = bad_done;
        expect_invalid([&] { target_camp = deserialize_classic_campaign(bad); }, "Invalid CMJCAMP1 completed flag accepted");
    }
    {
        auto bad_p0 = raw_camp;
        bad_p0[15] = 1u;
        expect_invalid([&] { target_camp = deserialize_classic_campaign(bad_p0); }, "Nonzero player_type 0 level accepted");
        auto bad_lvl = raw_camp;
        bad_lvl[16] = 128u;
        expect_invalid([&] { target_camp = deserialize_classic_campaign(bad_lvl); }, "Over-7-bit player level accepted");
        require(serialize_classic_campaign(target_camp) == target_camp_bytes, "Invalid CMJCAMP1 mutated target");
    }
    std::mt19937 rng(0xCA391101u);
    for (unsigned iter = 0; iter < 500u; ++iter) {
        auto mutated = raw_camp;
        const unsigned flips = 1u + (rng() % 3u);
        for (unsigned f = 0; f < flips; ++f) {
            mutated[rng() % mutated.size()] = static_cast<std::uint8_t>(rng() & 0xffu);
        }
        try {
            target_camp = deserialize_classic_campaign(mutated);
            const auto re = serialize_classic_campaign(target_camp);
            require(re == mutated, "Valid mutated CMJCAMP1 failed roundtrip parity");
            target_camp = valid_camp;
        } catch (const std::invalid_argument&) {
            require(serialize_classic_campaign(target_camp) == target_camp_bytes,
                    "Failed CMJCAMP1 mutated target");
        }
    }

    // 2. CMJPWD01 content wire + symbol codec + out-of-range stage >= 34 atomicity.
    const auto pwd_wire = serialize_password_content(fx->password);
    require(pwd_wire.size() == 411u, "CMJPWD01 wire length mismatch");
    for (std::size_t len = 0; len < pwd_wire.size(); len += (len < 16u ? 1u : 29u)) {
        expect_invalid([&] {
            std::istringstream in(pwd_wire.substr(0u, len), std::ios::binary);
            (void)read_classic_original_password_content(in);
        }, "Truncated CMJPWD01 wire accepted");
    }
    expect_invalid([&] {
        std::istringstream in(pwd_wire + '\x00', std::ios::binary);
        (void)read_classic_original_password_content(in);
    }, "Trailing CMJPWD01 wire accepted");
    for (std::size_t i = 0; i < 8u; ++i) {
        auto bad = pwd_wire;
        bad[i] ^= 0x55u;
        expect_invalid([&] {
            std::istringstream in(bad, std::ios::binary);
            (void)read_classic_original_password_content(in);
        }, "Corrupted CMJPWD01 magic accepted");
    }

    // Wrong symbol vector lengths and alphabet overflows (>= 64).
    for (std::size_t len = 0; len <= 22u; ++len) {
        if (len == 18u) continue;
        std::vector<std::uint8_t> bad_len(len, 0u);
        expect_invalid([&] { (void)decode_classic_original_password(bad_len, fx->password); },
                       "Invalid CMJPWD01 symbol vector length accepted");
    }
    for (std::size_t idx = 0; idx < 18u; ++idx) {
        std::vector<std::uint8_t> bad_sym(18u, 0u);
        bad_sym[idx] = 64u;
        expect_invalid([&] { (void)decode_classic_original_password(bad_sym, fx->password); },
                       "Out-of-alphabet CMJPWD01 symbol accepted");
    }

    // Valid-checksum CMJPWD01 encoding stage26 in 34..63: mechanical decoder accepts 0..63,
    // while apply_classic_original_password must reject and preserve target state atomically!
    ClassicOriginalCampaignContinueState continue_state{};
    continue_state.campaign = valid_camp;
    continue_state.campaign_act = 2u;
    continue_state.opponent_team = 20u;
    continue_state.home_formation = 1u;
    continue_state.mode446 = 5u;
    continue_state.flags448 = 1u;
    continue_state.misugi44d = 1u;
    continue_state.home_players.fill({4u, 7u});
    continue_state.reserve_players.fill({12u, 6u});
    const auto continue_camp_before = serialize_classic_campaign(continue_state.campaign);

    for (std::uint8_t bad_stage : {std::uint8_t{34}, std::uint8_t{45}, std::uint8_t{63}}) {
        ClassicOriginalPasswordEncodeInput oob_input{};
        oob_input.stage26 = bad_stage;
        oob_input.entropy_e1_e2 = std::array<std::uint8_t, 2>{0x20u, 0x90u};
        const auto oob_symbols = encode_classic_original_password(oob_input, fx->password);
        const auto oob_decoded = decode_classic_original_password(
            std::vector<std::uint8_t>(oob_symbols.begin(), oob_symbols.end()), fx->password);
        require(oob_decoded && oob_decoded->stage26 == bad_stage,
                "Mechanical password codec did not roundtrip out-of-campaign stage");
        expect_invalid([&] {
            (void)apply_classic_original_password(
                continue_state, oob_symbols, fx->password, *fx->progression,
                *fx->match_content.data->experience, *fx->catalog);
        }, "apply_classic_original_password accepted stage >= 34");
        require(serialize_classic_campaign(continue_state.campaign) == continue_camp_before &&
                    continue_state.campaign_act == 2u &&
                    continue_state.opponent_team == 20u &&
                    continue_state.home_formation == 1u &&
                    continue_state.mode446 == 5u &&
                    continue_state.flags448 == 1u &&
                    continue_state.misugi44d == 1u &&
                    continue_state.home_players[0].type == 4u &&
                    continue_state.reserve_players[0].type == 12u,
                "Rejected stage >= 34 CMJPWD01 password mutated continue_state");
    }

    // Valid stage 33 password must succeed, and 300 random symbol corruptions must never mutate on failure.
    ClassicOriginalPasswordEncodeInput base_pwd{};
    base_pwd.stage26 = 33u;
    base_pwd.entropy_e1_e2 = std::array<std::uint8_t, 2>{0x40u, 0xA0u};
    const auto valid_syms = encode_classic_original_password(base_pwd, fx->password);
    for (unsigned iter = 0; iter < 300u; ++iter) {
        auto mutated = valid_syms;
        const unsigned flips = 1u + (rng() % 3u);
        for (unsigned f = 0; f < flips; ++f) {
            const std::size_t pos = rng() % mutated.size();
            mutated[pos] = static_cast<std::uint8_t>((mutated[pos] + 1u + (rng() % 63u)) % 64u);
        }
        const auto saved_camp = serialize_classic_campaign(continue_state.campaign);
        const auto saved_team = continue_state.opponent_team;
        const auto saved_act = continue_state.campaign_act;
        try {
            const bool accepted = apply_classic_original_password(
                continue_state, mutated, fx->password, *fx->progression,
                *fx->match_content.data->experience, *fx->catalog);
            if (!accepted) {
                require(serialize_classic_campaign(continue_state.campaign) == saved_camp &&
                            continue_state.opponent_team == saved_team &&
                            continue_state.campaign_act == saved_act,
                        "Checksum-rejected fuzzed CMJPWD01 mutated continue_state");
            } else {
                require(continue_state.campaign.current_stage < 34u,
                        "Accepted fuzzed CMJPWD01 exceeded stage 33");
            }
        } catch (const std::invalid_argument&) {
            require(serialize_classic_campaign(continue_state.campaign) == saved_camp &&
                        continue_state.opponent_team == saved_team &&
                        continue_state.campaign_act == saved_act,
                    "Rejected fuzzed CMJPWD01 mutated continue_state");
        }
    }
}

void test_multistage_special_move_guts_and_power_invariants(const EnduranceFixture& fx) {
    auto field_ptr = std::make_unique<FieldPhaseState>();
    auto& field = *field_ptr;
    for (unsigned stage = 0; stage < 34u; ++stage) {
        const auto record = fx.catalog->team_records[stage];
        require(record.has_value() && record->size() >= 12u, "Missing team record in endurance fixture");
        const std::uint8_t opp_type = (*record)[10];
        const std::uint8_t home_type = fx.catalog->home_seeds[(stage % 10u) + (stage >= 16u ? 24u : (stage >= 6u ? 12u : 0u))];
        const std::uint16_t stage_cost = static_cast<std::uint16_t>(40u + stage * 8u);

        *field_ptr = FieldPhaseState{};
        field.roster[9] = FieldPlayerState{home_type, static_cast<std::uint8_t>(1u + (stage % 16u)), 400u};
        field.roster[19] = FieldPlayerState{opp_type, static_cast<std::uint8_t>(1u + (stage % 16u)), 400u};
        field.roster[10] = FieldPlayerState{32u, 10u, 200u};

        std::vector<FieldDefenseMove> shot_moves(12u);
        shot_moves[0] = FieldDefenseMove{10u, 0u, 20u, 0u};
        const std::uint8_t sig_subtype = static_cast<std::uint8_t>(3u + (stage % 8u));
        shot_moves[sig_subtype] = FieldDefenseMove{
            static_cast<std::uint8_t>(20u + stage),
            0u,
            static_cast<std::uint8_t>(stage_cost & 0xffu),
            static_cast<std::uint8_t>((stage_cost >> 8u) & 3u)};

        SpecialMoveCatalog catalog{};
        catalog.rules.push_back(SpecialMoveRule{home_type, 0u, sig_subtype, SpecialMoveBallContext::any, std::nullopt, false});
        catalog.rules.push_back(SpecialMoveRule{opp_type, 0u, sig_subtype, SpecialMoveBallContext::any, std::nullopt, false});
        catalog.rules.push_back(SpecialMoveRule{32u, 0u, sig_subtype, SpecialMoveBallContext::any, std::nullopt, false});
        catalog.rules.push_back(SpecialMoveRule{32u, 1u, sig_subtype, SpecialMoveBallContext::any, std::nullopt, false});

        // 1. Affordable special shot vs insufficient-guts rejection in chooser.
        field.roster[9].stamina = static_cast<std::uint16_t>(stage_cost + 50u);
        const auto chooser_ok = open_special_move_chooser(field, 9u, 0u, 0u, false, shot_moves, catalog);
        require(chooser_ok.entries.size() >= 2u && chooser_ok.entries[1].subtype == sig_subtype &&
                    chooser_ok.entries[1].raw_cost == stage_cost && chooser_ok.entries[1].affordable,
                "Affordable special shot missing or marked unaffordable");
        const auto down_step = poll_special_move_chooser(chooser_ok, 4u);
        require(down_step.outcome == SpecialChooserOutcome::polling && down_step.state.cursor == 1u,
                "Chooser cursor failed to advance to special move");
        const auto confirm_step = poll_special_move_chooser(down_step.state, 128u);
        require(confirm_step.outcome == SpecialChooserOutcome::confirmed && confirm_step.selected.has_value() &&
                    confirm_step.selected->subtype == sig_subtype,
                "Affordable special move confirmation failed");

        field.roster[9].stamina = static_cast<std::uint16_t>(stage_cost - 1u);
        const auto chooser_low = open_special_move_chooser(field, 9u, 0u, 0u, false, shot_moves, catalog);
        require(chooser_low.entries.size() >= 2u && !chooser_low.entries[1].affordable,
                "Low-guts special shot incorrectly marked affordable");
        const auto low_down = poll_special_move_chooser(chooser_low, 4u);
        const auto low_confirm = poll_special_move_chooser(low_down.state, 128u);
        require(low_confirm.outcome == SpecialChooserOutcome::insufficient_stamina && low_confirm.selected.has_value() &&
                    !low_confirm.selected->affordable && low_confirm.selected->subtype == sig_subtype,
                "Low-guts special shot was not rejected on confirm");

        // 2. Ordinary defense/non-shot fallback remains selectable at zero stamina; Misugi surcharge/exemption holds.
        require(is_move_stamina_affordable(0u, 80u, 0u, true) && can_select_defense_move(0u, 80u, 0u) &&
                    !can_select_defense_move(0u, 80u, 1u),
                "Ordinary defense zero-guts fallback invariant broken");
        const std::uint16_t misugi_home_shot = effective_move_stamina_cost(stage_cost, 32u, 0u, 0u, sig_subtype, false);
        const std::uint16_t misugi_home_pass = effective_move_stamina_cost(stage_cost, 32u, 0u, 1u, sig_subtype, false);
        require(misugi_home_shot == stage_cost &&
                    misugi_home_pass == static_cast<std::uint16_t>(stage_cost + (stage_cost >> 1u)),
                "Misugi +50% cost / home-shot exemption mismatch");

        // 3. Energy deduction & action power monotonicity across stage power ranges.
        const auto en_ok = calculate_energy(EnergyInput{static_cast<std::uint16_t>(stage_cost + 25u), stage_cost, 9u, 0u, 0u, sig_subtype, false, false});
        const auto en_low = calculate_energy(EnergyInput{static_cast<std::uint16_t>(stage_cost - 1u), stage_cost, 9u, 0u, 0u, sig_subtype, false, false});
        const auto en_def = calculate_energy(EnergyInput{300u, stage_cost, 9u, 0u, 2u, sig_subtype, true, true});
        require(!en_ok.weakened && en_ok.stamina == 25u && en_ok.carry &&
                    en_low.weakened && en_low.stamina == 0u && !en_low.carry &&
                    !en_def.weakened && en_def.stamina == 300u && en_def.carry,
                "calculate_energy deduction or side-0 defense skip invariant failed");

        std::uint16_t prev_power = 0u;
        for (std::uint16_t base = 20u; base <= 200u; base = static_cast<std::uint16_t>(base + 30u)) {
            const auto strong = calculate_action_power(ActionPowerInput{base, 0x80u, 0x40u, false, sig_subtype, false});
            const auto weak = calculate_action_power(ActionPowerInput{base, 0x80u, 0x40u, true, sig_subtype, false});
            require(strong.power >= prev_power && strong.power >= weak.power,
                    "Action power monotonicity or weakened-power invariant failed");
            prev_power = strong.power;
        }

        // 4. Atomic rejection of invalid chooser inputs without mutating field state.
        const auto field_before = field;
        expect_invalid([&] {
            (void)open_special_move_chooser(field, 9u, 0u, 3u, false, shot_moves, catalog);
        }, "Invalid ball_variant >= 3 accepted");
        expect_invalid([&] {
            (void)open_special_move_chooser(field, 22u, 0u, 0u, false, shot_moves, catalog);
        }, "Out-of-range actor_slot >= 22 accepted");
        expect_invalid([&] {
            (void)open_special_move_chooser(field, 9u, 7u, 0u, false, shot_moves, catalog);
        }, "Invalid action > 6 accepted");
        require(field.roster[9].stamina == field_before.roster[9].stamina &&
                    field.roster[19].type == field_before.roster[19].type,
                "Invalid open_special_move_chooser mutated input field");
    }
}

void test_general_keeper_outcome_and_recovery_invariants() {
    const std::array<std::uint8_t, 4> thresholds{200u, 150u, 90u, 0u};
    const std::array<std::uint8_t, 8> punch_intervals{2u, 3u, 4u, 5u, 6u, 3u, 4u, 2u};

    // 1. Goalkeeper ratio/score monotonicity across incoming power & direct challenge quarter adjustment.
    for (std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{32}, std::uint8_t{80}}) {
        for (std::uint8_t penalty : {std::uint8_t{0}, std::uint8_t{20}, std::uint8_t{60}}) {
            std::uint8_t prev_ratio = 0u;
            std::uint8_t prev_score = 0u;
            for (std::uint16_t power = 20u; power <= 240u; power = static_cast<std::uint16_t>(power + 44u)) {
                const DefenderRollInput roll{120u, 100u, 100u, 64u, 32u, false, 0u};
                const GoalkeeperInput gk_in{power, roll, 250u, timer, 8u, penalty, thresholds};
                const auto normal = calculate_goalkeeper(gk_in);
                const auto direct = calculate_direct_keeper_challenge(gk_in);
                require(normal.ratio >= prev_ratio && normal.score >= prev_score && normal.result_code <= 3u,
                        "calculate_goalkeeper power monotonicity failed");
                require(direct.state_adjustment == static_cast<std::uint8_t>(normal.state_adjustment >> 2u) &&
                            direct.result_code <= 3u,
                        "calculate_direct_keeper_challenge quarter-adjustment invariant failed");
                prev_ratio = normal.ratio;
                prev_score = normal.score;
            }
        }
    }

    // 2. Shot outcome matrix: Goal vs Special Turnover vs Rebound vs Catch vs Punch across sides & subtypes.
    for (std::uint8_t side : {std::uint8_t{0}, std::uint8_t{11}}) {
        for (std::uint8_t subtype : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{19}}) {
            const auto out0 = resolve_shot_outcome(ShotOutcomeInput{
                0u, side, 3u, 0u, subtype, 0u, 45u, 90u, 2u, 10u, 4u, 2u, 0u, 1u, 1u, 9u, 180u, 124u, 1u, 1u, 0u, punch_intervals});
            require(out0.event == ShotEvent::goal && out0.possession_side == (side ^ 11u) && out0.kickoff == 4u &&
                        out0.keeper_timer == 0u && out0.keeper_penalty == 0u && out0.keeper_stun == 0u &&
                        (side == 0u ? (out0.left_goals == 2u && out0.right_goals == 1u) : (out0.left_goals == 1u && out0.right_goals == 2u)),
                    "Shot outcome goal transition invariant failed");

            const auto out1 = resolve_shot_outcome(ShotOutcomeInput{
                1u, side, 3u, 0u, subtype, 0u, 45u, 90u, 2u, 10u, 4u, 2u, 0u, 1u, 1u, 9u, 180u, 124u, 1u, 1u, 0u, punch_intervals});
            const auto expected_evt1 = (subtype & 63u) < 3u ? ShotEvent::goal : ShotEvent::special_turnover;
            require(out1.event == expected_evt1 && out1.possession_side == (side ^ 11u),
                    "Shot outcome result_code=1 goal/turnover split invariant failed");

            const auto out2 = resolve_shot_outcome(ShotOutcomeInput{
                2u, side, 3u, 0u, subtype, 0u, 45u, 90u, 2u, 10u, 4u, 2u, 0u, 1u, 1u, 9u, 180u, 124u, 1u, 1u, 0u, punch_intervals});
            require(out2.event == ShotEvent::rebound && out2.defenders == 0u && out2.possession_side == side,
                    "Shot outcome rebound invariant failed");

            const auto out3_catch = resolve_shot_outcome(ShotOutcomeInput{
                3u, side, 3u, 0u, subtype, 0u, 45u, 90u, 2u, 10u, 4u, 2u, 0u, 1u, 1u, 9u, 180u, 124u, 1u, 1u, 0u, punch_intervals});
            require(out3_catch.event == ShotEvent::keeper_catch &&
                        out3_catch.possession_side == (side ^ 11u) && out3_catch.ball_owner == (side ^ 11u),
                    "Shot outcome keeper catch invariant failed");

            const auto out3_punch = resolve_shot_outcome(ShotOutcomeInput{
                3u, side, 3u, 0u, subtype, 1u, 45u, 90u, 2u, 10u, 4u, 2u, 0u, 1u, 1u, 9u, 180u, 124u, 1u, 1u, 0u, punch_intervals});
            require(out3_punch.event == ShotEvent::keeper_punch && out3_punch.ball_active == 1u && out3_punch.defenders == 0u,
                    "Shot outcome keeper punch invariant failed");
        }
    }

    // 3. Keeper recovery decay & action-0 continuation routing across valid & boundary inputs.
    KeeperRecoverySnapshot rec{};
    rec.keepers[0] = KeeperRecoveryState{30u, 12u, 24u, 2u};
    rec.keepers[1] = KeeperRecoveryState{15u, 6u, 12u, 0u};
    rec.shared_timer = 10u;
    const auto rec1 = advance_keeper_recovery(rec, 6u);
    const auto rec2 = advance_keeper_recovery(rec1, 6u);
    require(rec1.keepers[0].timer == rec.keepers[0].timer && rec1.keepers[0].penalty_duration <= rec.keepers[0].penalty_duration &&
                rec2.keepers[0].penalty_duration <= rec1.keepers[0].penalty_duration,
            "advance_keeper_recovery monotonic decay failed");

    Action0ShotContinuationInput cont{};
    cont.action_code = 0u;
    cont.field_result_code = 0u;
    cont.post_loop_active_defenders = 0u;
    cont.field_proximity_carry = false;
    cont.opposing_keeper_status = 0u;
    cont.power_after_contacts = 120u;
    cont.subtype_after_contacts = 4u;
    cont.keeper = GoalkeeperInput{120u, DefenderRollInput{100u, 100u, 100u, 64u, 32u, false, 0u}, 250u, 0u, 0u, 0u, thresholds};
    cont.outcome = ShotOutcomeInput{0u, 0u, 3u, 0u, 4u, 0u, 45u, 90u, 2u, 0u, 0u, 0u, 0u, 0u, 0u, 9u, 180u, 124u, 0u, 1u, 0u, punch_intervals};
    const auto cont_res = resolve_action0_shot_continuation(cont);
    require(cont_res.route == ShotContinuationRoute::keeper_attempt && cont_res.keeper.has_value() && cont_res.outcome.has_value(),
            "Unopposed action-0 shot did not route to keeper_attempt");
    cont.field_proximity_carry = true;
    require(select_action0_shot_route(cont) == ShotContinuationRoute::loose_ball,
            "Proximity-carry action-0 shot did not route to loose_ball");
    cont.field_proximity_carry = false;
    cont.opposing_keeper_status = 1u;
    require(select_action0_shot_route(cont) == ShotContinuationRoute::other_continuation,
            "Stunned keeper action-0 shot did not route to other_continuation");
    cont.opposing_keeper_status = 0u;
    cont.post_loop_active_defenders = 1u;
    require(select_action0_shot_route(cont) == ShotContinuationRoute::other_continuation,
            "Active-defenders action-0 shot did not route to other_continuation");
    cont.action_code = 1u;
    require(select_action0_shot_route(cont) == ShotContinuationRoute::unsupported_action,
            "Non-action-0 input did not route to unsupported_action");
    cont.action_code = 0u;
    cont.field_result_code = 2u;
    expect_invalid([&] { (void)select_action0_shot_route(cont); },
                   "Blocked field_result_code > 1 accepted in action-0 continuation");

    // 4. Atomic error preservation on invalid shot outcome inputs.
    expect_invalid([&] {
        (void)resolve_shot_outcome(ShotOutcomeInput{
            4u, 0u, 3u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 9u, 180u, 124u, 0u, 1u, 0u, punch_intervals});
    }, "Invalid comparison_result > 3 accepted");
    expect_invalid([&] {
        (void)resolve_shot_outcome(ShotOutcomeInput{
            3u, 5u, 3u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 9u, 180u, 124u, 0u, 1u, 0u, punch_intervals});
    }, "Invalid possession_side != 0/11 accepted");
    std::array<std::uint8_t, 8> zero_intervals{};
    expect_invalid([&] {
        (void)resolve_shot_outcome(ShotOutcomeInput{
            3u, 0u, 3u, 0u, 0u, 1u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 9u, 180u, 124u, 0u, 1u, 0u, zero_intervals});
    }, "Zero punch interval accepted on keeper punch");
}

void test_period_tactics_substitutions_and_invalid_clock_atomicity(const EnduranceFixture& fx) {
    // 1. General period transitions: 1st Half -> Halftime -> 2nd Half -> ET1 -> ET2 -> PK Shootout -> Result.
    {
        const ClassicPeriodConfig cfg_et{180u, 90u, ClassicTiebreakerRule::extra_time_and_penalties};
        const ClassicPeriodConfig cfg_pk{180u, 90u, ClassicTiebreakerRule::penalties_immediately};
        const ClassicPeriodConfig cfg_draw{180u, 90u, ClassicTiebreakerRule::allow_draw};

        const auto p1 = resolve_classic_period_end(ClassicMatchPeriod::first_half, MatchScoreContext{2u, 0u, 0u}, cfg_et);
        require(p1.action == ClassicPeriodActionKind::start_next_period &&
                    p1.next_period == ClassicMatchPeriod::second_half &&
                    p1.next_clock_remaining == 180u &&
                    p1.stamina_recovery_index == 1u,
                "1st half period end did not advance to 2nd half with halftime stamina recovery");

        const auto p2_tie_et = resolve_classic_period_end(ClassicMatchPeriod::second_half, MatchScoreContext{1u, 1u, 0u}, cfg_et);
        const auto p2_tie_pk = resolve_classic_period_end(ClassicMatchPeriod::second_half, MatchScoreContext{1u, 1u, 0u}, cfg_pk);
        const auto p2_tie_draw = resolve_classic_period_end(ClassicMatchPeriod::second_half, MatchScoreContext{1u, 1u, 0u}, cfg_draw);
        const auto p2_win = resolve_classic_period_end(ClassicMatchPeriod::second_half, MatchScoreContext{3u, 1u, 0u}, cfg_et);
        require(p2_tie_et.action == ClassicPeriodActionKind::start_next_period &&
                    p2_tie_et.next_period == ClassicMatchPeriod::extra_first_half &&
                    p2_tie_et.next_clock_remaining == 90u &&
                    p2_tie_et.stamina_recovery_index == 2u,
                "Tied 2nd half (ET policy) did not enter ET1 with pre-ET stamina recovery");
        require(p2_tie_pk.action == ClassicPeriodActionKind::start_penalty_shootout &&
                    !p2_tie_pk.penalty_first_kicker_side.has_value(),
                "Tied 2nd half (PK-immediate policy) did not start shootout");
        expect_invalid([&] {
            (void)resolve_classic_period_end(
                ClassicMatchPeriod::first_half, MatchScoreContext{0u, 0u, 0u},
                ClassicPeriodConfig{0u, 90u, ClassicTiebreakerRule::extra_time_and_penalties});
        }, "Zero regulation clock config accepted");
        require(p2_tie_draw.action == ClassicPeriodActionKind::finish_match &&
                    p2_tie_draw.outcome == ClassicMatchOutcome::draw,
                "Tied 2nd half (allow-draw policy) did not resolve as draw");
        require(p2_win.action == ClassicPeriodActionKind::finish_match &&
                    p2_win.outcome == ClassicMatchOutcome::home_win &&
                    p2_win.result_route == ClassicResultRoute::home_win_scene,
                "Decisive 2nd half did not resolve as home_win");

        const auto et1 = resolve_classic_period_end(ClassicMatchPeriod::extra_first_half, MatchScoreContext{1u, 1u, 0u}, cfg_et);
        const auto et2_tie = resolve_classic_period_end(ClassicMatchPeriod::extra_second_half, MatchScoreContext{1u, 1u, 0u}, cfg_et);
        const auto et2_away = resolve_classic_period_end(ClassicMatchPeriod::extra_second_half, MatchScoreContext{1u, 2u, 0u}, cfg_et);
        require(et1.action == ClassicPeriodActionKind::start_next_period &&
                    et1.next_period == ClassicMatchPeriod::extra_second_half &&
                    et1.next_clock_remaining == 90u &&
                    et1.stamina_recovery_index == 0u,
                "ET1 did not advance to ET2");
        require(et2_tie.action == ClassicPeriodActionKind::start_penalty_shootout &&
                    et2_away.action == ClassicPeriodActionKind::finish_match &&
                    et2_away.outcome == ClassicMatchOutcome::away_win &&
                    et2_away.result_route == ClassicResultRoute::loss_scene,
                "ET2 tie/away-win resolution invariant failed");

        // Sudden-death PK shootout: 5 tied pairs stay in_progress, round 6 decisive kick finishes match.
        auto pk_session = start_classic_penalty_session(ClassicPenaltyOrder{}, select_classic_penalty_first_kicker_side(0x00u));
        for (unsigned round = 0; round < 5u; ++round) {
            require(current_classic_penalty_kicker(pk_session) >= 1u && current_classic_penalty_keeper(pk_session) == 11u,
                    "Home PK kicker/keeper slot invariant failed");
            pk_session = apply_classic_penalty_kick_outcome(
                pk_session, ClassicPenaltyDirection::left, ClassicPenaltyDirection::right, true);
            require(current_classic_penalty_kicker(pk_session) >= 12u && current_classic_penalty_keeper(pk_session) == 0u,
                    "Away PK kicker/keeper slot invariant failed");
            pk_session = apply_classic_penalty_kick_outcome(
                pk_session, ClassicPenaltyDirection::center, ClassicPenaltyDirection::right, true);
            require(!pk_session.tally.complete, "Tied 5-round PK decided prematurely");
        }
        pk_session = apply_classic_penalty_kick_outcome(
            pk_session, ClassicPenaltyDirection::right, ClassicPenaltyDirection::left, true);
        require(!pk_session.tally.complete, "Sudden-death PK decided before away equalizing attempt");
        pk_session = apply_classic_penalty_kick_outcome(
            pk_session, ClassicPenaltyDirection::left, ClassicPenaltyDirection::left, false);
        require(pk_session.tally.complete && pk_session.tally.winner == ClassicMatchOutcome::home_win,
                "Sudden-death PK did not resolve home winner");

        auto pk_pending_rt = make_period_end_runtime(16u, 1u, 1u);
        auto pk_pending = step_period_boundary(*pk_pending_rt, ClassicMatchPeriod::extra_second_half, 16u, fx.match_content);
        require(pk_pending->session.phase == FieldSessionPhase::penalty_shootout_pending,
                "Stage 16 tied ET2 did not reach penalty_shootout_pending");
        const auto pk_done = finish_classic_penalty_session(
            pk_pending->session, ClassicMatchPeriod::extra_second_half, pk_session);
        require(pk_done.state.phase == FieldSessionPhase::match_result_pending &&
                    pk_done.summary.outcome == ClassicMatchOutcome::home_win &&
                    pk_done.result_route == ClassicResultRoute::home_win_scene,
                "finish_classic_penalty_session did not advance tied ET2 into match_result_pending");
    }

    // 2. Illegal period clocks & missing world_step reject atomically without mutating state.
    {
        auto bad_clock = make_period_end_runtime(0u, 1u, 0u);
        bad_clock->session.current.clock.remaining = 1u;
        const auto session_before = serialize_session(bad_clock->session);
        const auto match_before = serialize_runtime(*bad_clock);
        ClassicPeriodSessionInput trans{};
        trans.finished_period = ClassicMatchPeriod::first_half;
        trans.original = ClassicOriginalPeriodContext{0u, 3u, 0u, std::uint8_t{0}};
        expect_invalid([&] {
            (void)transition_classic_period_session(
                bad_clock->session,
                ClassicPeriodEvent::tick,
                trans,
                fx.match_content.data->field_players,
                fx.match_content.data->goalkeepers,
                &*fx.match_content.data->world_step);
        }, "Nonzero remaining clock accepted on period_end");
        require(serialize_session(bad_clock->session) == session_before,
                "Rejected nonzero period_end clock mutated session");

        auto content = std::make_unique<MatchContent>(fx.match_content);
        content->period_transition = trans;
        const auto rt_rejected = step_match_heap(
            *bad_clock, {MatchInputKind::tick, bad_clock->last_sequence + 1u, 0u, 0u}, *content);
        require(rt_rejected->unsupported && serialize_runtime(rt_rejected->state) == match_before,
                "Match runtime accepted or mutated nonzero clock on period_end");

        auto zero_clock = make_period_end_runtime(0u, 1u, 0u);
        auto disp_res = std::make_unique<PeriodSessionResult>(transition_classic_period_session(
            zero_clock->session,
            ClassicPeriodEvent::tick,
            trans,
            fx.match_content.data->field_players,
            fx.match_content.data->goalkeepers,
            &*fx.match_content.data->world_step));
        *disp_res = transition_classic_period_session(
            disp_res->state,
            ClassicPeriodEvent::presentation_complete,
            trans,
            fx.match_content.data->field_players,
            fx.match_content.data->goalkeepers,
            &*fx.match_content.data->world_step);
        const auto zero_before = serialize_session(disp_res->state);
        expect_invalid([&] {
            (void)transition_classic_period_session(
                disp_res->state,
                ClassicPeriodEvent::presentation_complete,
                trans,
                fx.match_content.data->field_players,
                fx.match_content.data->goalkeepers,
                nullptr);
        }, "Missing world_step accepted by transition_classic_period_session");
        require(serialize_session(disp_res->state) == zero_before,
                "Rejected nullptr world_step transition mutated session");
    }

    // 3. Tactics, outfield swaps, and substitution legality + atomic out-of-range / re-entry rejection.
    {
        auto field_ptr = std::make_unique<FieldPhaseState>();
        auto& field = *field_ptr;
        const std::array<std::uint8_t, 11> starters{33u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 1u};
        for (std::uint8_t i = 0; i < 11u; ++i) {
            field.roster[i] = FieldPlayerState{starters[i], static_cast<std::uint8_t>(5u + i), 320u};
        }
        for (std::uint8_t i = 11u; i < 22u; ++i) {
            field.roster[i] = FieldPlayerState{static_cast<std::uint8_t>(24u + (i - 11u)), 5u, 320u};
        }
        field.motion[field_motion_index(2u)].x = 123u << 8u;
        field.motion[field_motion_index(2u)].y = 99u << 8u;
        field.motion[field_motion_index(9u)].x = 180u << 8u;
        field.motion[field_motion_index(9u)].y = 124u << 8u;

        // Valid tactics & swap preserve coordinates by default; invalid inputs reject atomically.
        const auto styled = apply_classic_team_tactics(field, 0u, FieldTeamShape{2u, 1u});
        require(styled.teams[0].formation == 2u && styled.teams[0].defense_tactic == 1u,
                "apply_classic_team_tactics failed to apply valid shape");
        expect_invalid([&] { (void)apply_classic_team_tactics(field, 5u, FieldTeamShape{0u, 0u}); },
                       "Invalid tactics side accepted");
        expect_invalid([&] { (void)apply_classic_team_tactics(field, 0u, FieldTeamShape{4u, 0u}); },
                       "Out-of-range formation accepted");
        expect_invalid([&] { (void)apply_classic_team_tactics(field, 0u, FieldTeamShape{0u, 3u}); },
                       "Out-of-range defense tactic accepted");

        const auto swapped = swap_classic_active_outfield_slots(field, 2u, 9u, false);
        require(swapped.roster[2].type == starters[9] && swapped.roster[9].type == starters[2] &&
                    swapped.motion[field_motion_index(2u)].x == (123u << 8u) &&
                    swapped.motion[field_motion_index(9u)].x == (180u << 8u),
                "Outfield slot swap did not preserve coordinates");
        expect_invalid([&] { (void)swap_classic_active_outfield_slots(field, 0u, 9u); },
                       "GK slot 0 accepted in outfield swap");
        expect_invalid([&] { (void)swap_classic_active_outfield_slots(field, 2u, 11u); },
                       "Out-of-range slot 11 accepted in outfield swap");
        expect_invalid([&] { (void)swap_classic_active_outfield_slots(field, 2u, 2u); },
                       "Self-swap accepted in outfield swap");

        auto bench_ptr = std::make_unique<ClassicBenchState>();
        auto& bench = *bench_ptr;
        bench.campaign = 2u;
        const std::array<std::uint8_t, 10> bench_types{15u, 16u, 17u, 18u, 19u, 20u, 21u, 32u, 34u, 29u};
        for (std::size_t b = 0; b < 10u; ++b) {
            bench.slots[b] = ClassicBenchEntry{bench_types[b], static_cast<std::uint8_t>(4u + b), 300u};
        }
        const auto init_zero = initialize_classic_bench_stamina(
            bench, 1u, fx.match_content.data->field_players, fx.match_content.data->goalkeepers,
            *fx.match_content.data->world_step);
        require(init_zero.slots[kClassicMisugiBenchIndex].stamina == 0u && init_zero.slots[0].stamina > 0u,
                "Misugi misugi44d!=0 did not zero bench slot 7 stamina");

        // Reject illegal substitutions atomically without mutating active_field / active_bench.
        auto expect_sub_rejected = [&](const FieldPhaseState& f_in, const ClassicBenchState& b_in,
                                       std::uint8_t active_slot, std::size_t bench_idx, const char* msg) {
            const auto before_t0 = f_in.roster[1].type;
            const auto before_used = b_in.substitutions_used;
            expect_invalid([&] { (void)substitute_classic_bench_player(f_in, b_in, active_slot, bench_idx); }, msg);
            require(f_in.roster[1].type == before_t0 && b_in.substitutions_used == before_used,
                    "Rejected substitution mutated input state");
        };

        expect_sub_rejected(field, bench, 11u, 0u, "Out-of-range starter slot 11 accepted");
        expect_sub_rejected(field, bench, 1u, 10u, "Out-of-range bench index 10 accepted");
        expect_sub_rejected(field, bench, 1u, 8u, "GK bench slot accepted into outfield starter");
        expect_sub_rejected(field, bench, 0u, 0u, "Outfield bench slot accepted into GK starter 0");
        {
            auto no_subs_bench = bench;
            no_subs_bench.campaign = 1u;
            expect_sub_rejected(field, no_subs_bench, 1u, 0u, "Campaign != 2 substitution accepted");
        }
        {
            auto empty_slot_bench = bench;
            empty_slot_bench.slots[3].type = 0u;
            expect_sub_rejected(field, empty_slot_bench, 1u, 3u, "Empty bench slot accepted");
        }

        // Execute 3 legal substitutions (including Misugi on slot 7), verify re-entry & 4th-sub blocks.
        auto sub1 = substitute_classic_bench_player(field, bench, 2u, 0u);
        require(sub1.bench.substitutions_used == 1u && sub1.field.roster[2].type == 15u &&
                    sub1.bench.slots[0].type == starters[2] &&
                    !is_classic_bench_slot_eligible(sub1.bench, 2u, 0u),
                "First substitution failed or allowed re-entry of subbed-out starter");
        expect_sub_rejected(sub1.field, sub1.bench, 4u, 0u, "Re-entry of previously subbed-out player accepted");

        auto sub2 = substitute_classic_bench_player(sub1.field, sub1.bench, 0u, 8u);
        auto sub3 = substitute_classic_bench_player(sub2.field, sub2.bench, 5u, kClassicMisugiBenchIndex);
        require(sub3.bench.substitutions_used == 3u && sub3.field.roster[5].type == 32u,
                "Second/third substitutions (GK + Misugi) failed");
        expect_sub_rejected(sub3.field, sub3.bench, 6u, 1u, "Fourth substitution beyond max=3 accepted");

        sub3.field.roster[5].stamina = 40u;
        require(apply_classic_post_match_misugi_fatigue(sub3.field.roster, sub3.bench, 0u) == 1u,
                "Low-stamina active Misugi did not set post-match fatigue flag");
    }
}

void test_all34_xp_levelup_boundaries_and_campaign_unlock_continuity(const EnduranceFixture& fx) {
    // 1. ClassicLevelProgressionContent exact boundary checks (thresh - 1, thresh, thresh + 1, lowering/promotion).
    ClassicLevelProgressionContent prog{};
    for (unsigned i = 0; i < 64u; ++i) {
        prog.thresholds[i] = static_cast<std::uint16_t>(i * 100u);
    }
    validate_classic_level_progression_content(prog);
    {
        auto bad_prog = prog;
        bad_prog.thresholds[12] = 1099u; // < thresholds[11] = 1100
        expect_invalid([&] { validate_classic_level_progression_content(bad_prog); },
                       "Decreasing ClassicLevelProgressionContent thresholds accepted");
    }
    for (std::uint8_t lv = 1u; lv < 64u; ++lv) {
        const std::uint16_t t = prog.thresholds[lv];
        require(classic_level_for_experience(static_cast<std::uint16_t>(t - 1u), prog) == static_cast<std::uint8_t>(lv - 1u) &&
                    classic_level_for_experience(t, prog) == lv &&
                    classic_level_for_experience(static_cast<std::uint16_t>(t + 1u), prog) == lv,
                "classic_level_for_experience boundary mismatch");
        const auto up = assign_classic_level(static_cast<std::uint8_t>(lv - 1u), t, prog);
        const auto same = assign_classic_level(lv, t, prog);
        const auto down = assign_classic_level(static_cast<std::uint8_t>(lv + 1u), t, prog);
        require(up.changed && up.level == lv &&
                    !same.changed && same.level == lv &&
                    down.changed && down.level == lv,
                "assign_classic_level equality/promotion/lowering invariant failed");
    }

    // 2. All-34-stage campaign unlock continuity: loss/draw-replay retry preserves stage, win/advance unlocks next.
    auto campaign_ptr = std::make_unique<ClassicCampaignState>();
    auto& campaign = *campaign_ptr;
    campaign.player_levels.fill(1u);
    campaign.player_levels[0] = 0u;
    auto field_ptr = std::make_unique<FieldPhaseState>();
    auto& field = *field_ptr;
    const std::array<std::uint8_t, 11> home_types{33u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 1u};

    for (std::uint8_t stage = 0u; stage < 34u; ++stage) {
        require(campaign.current_stage == stage && !campaign.completed,
                "Campaign unlock continuity drifted before stage execution");
        const auto act = default_classic_campaign_for_stage(stage);
        for (std::size_t i = 0; i < 11u; ++i) {
            field.roster[i] = FieldPlayerState{home_types[i], campaign.player_levels[home_types[i]], 300u};
        }
        ExperienceState xp{};
        xp.campaign = act;
        xp.opponent_stage = stage;
        xp.totals.fill(static_cast<std::uint16_t>(120u + stage * 40u));

        // Loss / replay-after-draw must retain stage and increment retries.
        const auto retry_route = (stage & 1u) ? ClassicResultRoute::loss_scene : ClassicResultRoute::replay_after_draw;
        const auto retry_res = apply_classic_campaign_match_outcome(
            campaign, field.roster, xp, retry_route, *fx.match_content.data->experience, fx.level_curve);
        require(!retry_res.stage_advanced && !retry_res.campaign_finished &&
                    retry_res.state.current_stage == stage &&
                    retry_res.state.retries == static_cast<std::uint16_t>(campaign.retries + 1u) &&
                    !retry_res.state.completed,
                "Loss/replay outcome incorrectly advanced stage or failed to increment retries");
        campaign = retry_res.state;

        // Password roundtrip at act boundaries & stage endpoints preserves stage, act, and flags448 == (retries & 1).
        if (stage == 0u || stage == 5u || stage == 6u || stage == 11u || stage == 12u || stage == 16u || stage == 33u) {
            const auto pwd_in = make_classic_original_password_input(
                campaign, *fx.progression, 0u, static_cast<std::uint8_t>(stage >= 16u ? 1u : 0u),
                std::array<std::uint8_t, 2>{0x22u, 0x84u});
            const auto symbols = encode_classic_original_password(pwd_in, fx.password);
            const auto decoded = decode_classic_original_password(
                std::vector<std::uint8_t>(symbols.begin(), symbols.end()), fx.password);
            require(decoded && decoded->stage26 == stage &&
                        decoded->flags448 == static_cast<std::uint8_t>(campaign.retries & 1u),
                    "CMJPWD01 encode/decode lost stage or flags448 retry parity");

            ClassicOriginalCampaignContinueState restored{};
            require(apply_classic_original_password(
                        restored, symbols, fx.password, *fx.progression,
                        *fx.match_content.data->experience, *fx.catalog) &&
                        restored.campaign.current_stage == stage &&
                        restored.campaign_act == fx.progression->campaign_by_stage[stage],
                    "CMJPWD01 apply_classic_original_password failed stage/act continuity");

            auto bad_syms = symbols;
            bad_syms[0] = static_cast<std::uint8_t>((bad_syms[0] + 1u) % 64u);
            const auto before_camp = serialize_classic_campaign(restored.campaign);
            bool rejected = false;
            try {
                rejected = !apply_classic_original_password(
                    restored, bad_syms, fx.password, *fx.progression,
                    *fx.match_content.data->experience, *fx.catalog);
            } catch (const std::invalid_argument&) {
                rejected = true;
            }
            require(rejected && serialize_classic_campaign(restored.campaign) == before_camp,
                    "Corrupted CMJPWD01 symbol mutated restored campaign state");
        }

        // Win / advance-after-draw unlocks stage + 1 (or completes campaign on stage 33).
        const auto win_route = (stage % 5u == 0u) ? ClassicResultRoute::advance_after_draw : ClassicResultRoute::home_win_scene;
        const auto win_res = apply_classic_campaign_match_outcome(
            campaign, field.roster, xp, win_route, *fx.match_content.data->experience, fx.level_curve);
        if (stage < 33u) {
            require(win_res.stage_advanced && !win_res.campaign_finished &&
                        win_res.state.current_stage == static_cast<std::uint8_t>(stage + 1u) &&
                        !win_res.state.completed,
                    "Win/advance outcome failed to unlock next stage");
        } else {
            require(!win_res.stage_advanced && win_res.campaign_finished &&
                        win_res.state.current_stage == 33u && win_res.state.completed,
                    "Stage 33 win did not complete campaign");
        }
        campaign = win_res.state;
    }
}

void test_mixed_state_binary_snapshots_and_slots_corruption_atomicity(const EnduranceFixture& fx) {
    // 1. Mixed-state CMJMATCH / CMJSESSION roundtrip + truncated/magic/version/trailing/CRC atomicity.
    auto first_half_end = make_period_end_runtime(0u, 1u, 0u);
    auto halftime_kickoff = step_period_boundary(*first_half_end, ClassicMatchPeriod::first_half, 0u, fx.match_content);
    auto et2_end = make_period_end_runtime(16u, 1u, 1u);
    auto pk_pending = step_period_boundary(*et2_end, ClassicMatchPeriod::extra_second_half, 16u, fx.match_content);
    auto result_pending = make_completion_runtime(33u, 1u, 3u, 1u, {100u, 200u, 300u}, 12u);

    require(first_half_end->session.phase == FieldSessionPhase::period_end &&
                halftime_kickoff->session.phase == FieldSessionPhase::goal_kickoff_pending &&
                pk_pending->session.phase == FieldSessionPhase::penalty_shootout_pending &&
                result_pending->session.phase == FieldSessionPhase::match_result_pending,
            "Mixed-state fixture setup phase mismatch");

    auto target_rt = std::make_unique<MatchRuntimeState>(*first_half_end);
    const auto target_rt_bytes = serialize_runtime(*target_rt, 31u);
    auto target_sess = std::make_unique<PhaseSessionState>(first_half_end->session);
    const auto target_sess_bytes = serialize_session(*target_sess);

    const std::array<const MatchRuntimeState*, 4> mixed_states{
        first_half_end.get(), halftime_kickoff.get(), pk_pending.get(), result_pending.get()};
    for (const auto* sample : mixed_states) {
        (void)roundtrip_runtime(*sample, 31u);
        const auto raw_match = serialize_runtime(*sample, 31u);
        const auto raw_session = serialize_session(sample->session);

        for (std::size_t trunc : {std::size_t{0}, std::size_t{4}, std::size_t{8}, std::size_t{16}}) {
            assert_match_save_rejected_atomically(
                raw_match.substr(0u, trunc), MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "Truncated CMJMATCH header accepted on mixed state");
            assert_session_rejected_atomically(
                raw_session.substr(0u, trunc), target_sess_bytes, *target_sess,
                "Truncated CMJSESSION header accepted on mixed state");
        }
        {
            auto bad_magic = raw_match;
            bad_magic[0] = 'X';
            bad_magic[3] = 'Z';
            assert_match_save_rejected_atomically(
                bad_magic, MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "Bad CMJMATCH magic accepted");
            auto bad_sess_magic = raw_session;
            bad_sess_magic[2] = 'Q';
            assert_session_rejected_atomically(
                bad_sess_magic, target_sess_bytes, *target_sess,
                "Bad CMJSESSION magic accepted");
        }
        for (std::uint8_t bad_ver : {std::uint8_t{0}, std::uint8_t{99}, std::uint8_t{255}}) {
            auto bad_ver_m = raw_match;
            bad_ver_m[8] = static_cast<char>(bad_ver);
            assert_match_save_rejected_atomically(
                bad_ver_m, MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
                "Bad CMJMATCH version accepted");
        }
        assert_match_save_rejected_atomically(
            raw_match + "TRAIL", MatchContentIdentity{{31u}}, target_rt_bytes, *target_rt,
            "Trailing CMJMATCH garbage accepted");
        assert_session_rejected_atomically(
            raw_session + "TRAIL", target_sess_bytes, *target_sess,
            "Trailing CMJSESSION garbage accepted");
    }

    // 2. CMJSLOTS binary + JSON roundtrip and systematic corruption atomicity.
    using namespace captain::agy;
    auto slots_ptr = std::make_unique<CampaignSaveSlots>();
    const std::array<DifficultyProfileId, 3> diff_ids{
        DifficultyProfileId::original, DifficultyProfileId::story, DifficultyProfileId::hard};
    const std::array<std::uint8_t, 3> slot_stages{0u, 16u, 33u};
    for (std::size_t idx = 0; idx < 3u; ++idx) {
        const auto profile = builtin_difficulty_profile(diff_ids[idx]);
        CampaignSaveRecord rec{};
        rec.campaign.current_stage = slot_stages[idx];
        rec.campaign.completed = (slot_stages[idx] == 33u);
        rec.campaign.total_matches_played = static_cast<std::uint16_t>(slot_stages[idx] + 1u);
        rec.campaign.player_levels.fill(static_cast<std::uint8_t>(2u + idx));
        rec.campaign.player_levels[0] = 0u;
        rec.campaign.campaign_xp[0][0] = static_cast<std::uint16_t>(150u * (idx + 1u));
        rec.difficulty = profile.id;
        rec.difficulty_fingerprint = compute_ruleset_fingerprint(profile);
        rec.saved_timestamp_utc = 1700000000ULL + idx * 1000ULL;
        rec.label = "Slot-" + std::to_string(idx + 1u);
        require(slots_ptr->write_slot(idx, rec) == SaveSlotsError::ok, "write_slot failed on valid record");

        SaveSlotSummary summary_en{};
        SaveSlotSummary summary_ar{};
        SaveSlotSummary summary_ja{};
        require(slots_ptr->summarize_slot(idx, SaveSlotsLocale::en, summary_en) == SaveSlotsError::ok &&
                    slots_ptr->summarize_slot(idx, SaveSlotsLocale::ar, summary_ar) == SaveSlotsError::ok &&
                    slots_ptr->summarize_slot(idx, SaveSlotsLocale::ja, summary_ja) == SaveSlotsError::ok &&
                    summary_en.occupied && summary_ar.is_rtl && !summary_en.is_rtl && !summary_ja.is_rtl &&
                    summary_en.text != summary_ar.text && summary_en.text != summary_ja.text,
                "CMJSLOTS trilingual slot summary failed");
    }

    const auto raw_slots = slots_ptr->serialize_binary();
    const auto json_slots = slots_ptr->serialize_json();
    auto parsed_bin = std::make_unique<CampaignSaveSlots>();
    auto parsed_json = std::make_unique<CampaignSaveSlots>();
    require(CampaignSaveSlots::parse_binary(raw_slots, *parsed_bin) == SaveSlotsError::ok &&
                parsed_bin->serialize_binary() == raw_slots,
            "CMJSLOTS binary roundtrip drifted");
    require(CampaignSaveSlots::parse_json(json_slots, *parsed_json) == SaveSlotsError::ok &&
                parsed_json->serialize_binary() == raw_slots,
            "CMJSLOTS JSON roundtrip drifted");

    // Wrong fingerprint rejects read_slot atomically without mutating output record.
    CampaignSaveRecord read_guard{};
    read_guard.label = "untouched";
    read_guard.campaign.current_stage = 7u;
    require(parsed_bin->read_slot(1u, read_guard, 0xDEADBEEFCAFEBABEULL) == SaveSlotsError::fingerprint_mismatch &&
                read_guard.label == "untouched" && read_guard.campaign.current_stage == 7u,
            "CMJSLOTS read_slot mutated output on fingerprint mismatch");

    // Truncated headers, bad magic, bad version, trailing garbage, and byte flips preserve prior store bytes.
    const auto guard_bytes = parsed_bin->serialize_binary();
    for (std::size_t trunc : {std::size_t{0}, std::size_t{4}, std::size_t{8}, std::size_t{11}}) {
        std::vector<std::uint8_t> sub(raw_slots.begin(), raw_slots.begin() + static_cast<std::ptrdiff_t>(trunc));
        require(CampaignSaveSlots::parse_binary(sub, *parsed_bin) != SaveSlotsError::ok &&
                    parsed_bin->serialize_binary() == guard_bytes,
                "Truncated CMJSLOTS accepted or mutated store");
    }
    {
        auto bad_magic = raw_slots;
        bad_magic[0] = 'X';
        require(CampaignSaveSlots::parse_binary(bad_magic, *parsed_bin) == SaveSlotsError::invalid_binary &&
                    parsed_bin->serialize_binary() == guard_bytes,
                "Bad magic CMJSLOTS accepted");
        auto bad_ver = raw_slots;
        bad_ver[8] = 99u;
        require(CampaignSaveSlots::parse_binary(bad_ver, *parsed_bin) != SaveSlotsError::ok &&
                    parsed_bin->serialize_binary() == guard_bytes,
                "Bad version CMJSLOTS accepted");
        auto trailing = raw_slots;
        trailing.push_back(0xAAu);
        require(CampaignSaveSlots::parse_binary(trailing, *parsed_bin) != SaveSlotsError::ok &&
                    parsed_bin->serialize_binary() == guard_bytes,
                "Trailing-byte CMJSLOTS accepted");
    }
    for (std::size_t pos = 0; pos < raw_slots.size(); pos += 5u) {
        auto flipped = raw_slots;
        flipped[pos] ^= static_cast<std::uint8_t>(1u << (pos % 8u));
        require(CampaignSaveSlots::parse_binary(flipped, *parsed_bin) != SaveSlotsError::ok &&
                    parsed_bin->serialize_binary() == guard_bytes,
                "Single-bit flipped CMJSLOTS accepted or mutated store");
    }
    require(CampaignSaveSlots::parse_json("{broken", *parsed_json) != SaveSlotsError::ok &&
                parsed_json->serialize_binary() == guard_bytes,
            "Malformed CMJSLOTS JSON accepted or mutated store");
}

void test_consecutive_multimatch_campaign_replay_and_difficulty_endurance(const EnduranceFixture& fx) {
    using namespace captain::agy;
    const std::array<std::uint8_t, 4> stages{0u, 6u, 16u, 33u};
    const std::array<DifficultyProfileId, 3> diffs{
        DifficultyProfileId::original, DifficultyProfileId::story, DifficultyProfileId::hard};

    auto library = std::make_unique<ReplayLibrary>();
    auto controller = std::make_unique<ReplayPlaybackController>();
    const std::string sha_hex = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    std::vector<std::string> run_signatures;
    for (std::size_t d = 0; d < diffs.size(); ++d) {
        const auto profile = builtin_difficulty_profile(diffs[d]);
        require(validate_difficulty_profile(profile) == DifficultyError::none, "Invalid built-in difficulty profile");
        const auto fp = compute_ruleset_fingerprint(profile);
        require(fp != 0u, "Built-in difficulty fingerprint must be nonzero");

        const auto ht_rec = apply_halftime_recovery(200u, 400u, 50u, profile);
        const auto xp_scaled = apply_xp_gain(100u, profile);
        if (profile.id == DifficultyProfileId::original) {
            require(ht_rec == 250u && xp_scaled == 100u && is_rom_faithful_default(profile),
                    "Original difficulty profile deviated from ROM identity scaling");
        } else if (profile.id == DifficultyProfileId::story) {
            require(ht_rec > 250u && xp_scaled > 100u && !is_rom_faithful_default(profile),
                    "Story difficulty profile did not apply boosted recovery/XP");
        } else {
            require(ht_rec < 250u && !is_rom_faithful_default(profile),
                    "Hard difficulty profile did not apply reduced halftime recovery");
        }

        auto campaign = std::make_unique<ClassicCampaignState>();
        campaign->player_levels.fill(1u);
        campaign->player_levels[0] = 0u;
        for (const auto stage : stages) {
            campaign->current_stage = stage;
            std::vector<std::string> stage_trace;
            const auto stage_bytes = run_stage_cycle(fx, stage, *campaign, stage_trace);
            run_signatures.push_back(std::to_string(static_cast<unsigned>(d)) + ":" + std::to_string(stage) + ":" +
                                     std::to_string(stage_bytes.size()));

            ReplayEntry entry{};
            entry.recording_id = "rec-d" + std::to_string(d) + "-s" + std::to_string(stage);
            entry.title = "Stage " + std::to_string(stage + 1u);
            entry.recorded_timestamp_utc = 1700000000ULL + d * 10000ULL + stage;
            entry.home_team_id = 1u;
            entry.away_team_id = static_cast<std::uint16_t>(stage + 3u);
            entry.home_score = 3u;
            entry.away_score = 1u;
            entry.total_input_frames = 300u;
            entry.aspect_ratio = (d & 1u) ? ReplayAspectRatio::ratio_16_9 : ReplayAspectRatio::ratio_4_3;
            entry.rules_revision = ReplayRulesRevision::revision_2_current();
            entry.provenance = ReplayProvenance::original_backed;
            entry.final_state_sha256 = sha_hex;
            entry.bookmarks = {
                {0u, ReplayBookmarkKind::kickoff, "KO"},
                {120u, ReplayBookmarkKind::halftime, "HT"},
                {240u, ReplayBookmarkKind::goal, "G1"},
                {299u, ReplayBookmarkKind::full_time, "FT"}};
            require(library->add_entry(entry) == ReplayTheaterError::ok && !requires_older_recording_notice(entry),
                    "Failed to add valid ReplayEntry to ReplayLibrary");
        }
    }

    // Verify ReplayLibrary JSON serialization/error atomicity + controller scrub/rewind determinism.
    const auto lib_json = library->serialize_json();
    auto reloaded_lib = std::make_unique<ReplayLibrary>();
    require(ReplayLibrary::parse_json(lib_json, *reloaded_lib) == ReplayTheaterError::ok &&
                reloaded_lib->size() == library->size(),
            "ReplayLibrary JSON roundtrip failed");
    require(ReplayLibrary::parse_json("{not valid json", *reloaded_lib) != ReplayTheaterError::ok &&
                reloaded_lib->size() == library->size(),
            "Corrupt ReplayLibrary JSON mutated prior library");

    const auto* first_entry = reloaded_lib->find_by_id("rec-d0-s0");
    if (first_entry == nullptr) {
        throw std::runtime_error("Missing rec-d0-s0 after ReplayLibrary reload");
    }

    auto run_replay_trace = [&](const ReplayEntry& e) {
        std::vector<std::uint32_t> frames;
        require(controller->load(e) == ReplayTheaterError::ok && controller->current_frame() == 0u,
                "ReplayPlaybackController failed to load entry");
        require(controller->play() == ReplayTheaterError::ok && controller->is_playing(),
                "ReplayPlaybackController failed to play");
        controller->set_speed(ReplayPlaybackSpeed::normal_1x);
        for (int i = 0; i < 150; ++i) {
            require(controller->advance_tick() == ReplayTheaterError::ok, "advance_tick failed");
            frames.push_back(controller->current_frame());
        }
        require(controller->seek_next_bookmark() && controller->current_frame() == 240u,
                "seek_next_bookmark did not land on goal bookmark 240");
        require(controller->seek_previous_bookmark() && controller->current_frame() == 120u,
                "seek_previous_bookmark did not rewind to halftime bookmark 120");
        require(controller->step_backward(120u) == ReplayTheaterError::ok && controller->current_frame() == 0u,
                "step_backward failed to rewind cleanly to frame 0");
        require(controller->set_loop_range(120u, 240u) == ReplayTheaterError::ok &&
                    controller->set_loop_enabled(true) == ReplayTheaterError::ok &&
                    controller->seek_frame(240u) == ReplayTheaterError::ok &&
                    controller->advance_tick() == ReplayTheaterError::ok &&
                    controller->current_frame() == 120u,
                "ReplayPlaybackController A-B loop wraparound failed");
        controller->clear_loop_range();
        controller->unload();
        require(!controller->has_loaded_replay(), "ReplayPlaybackController did not unload cleanly");
        return frames;
    };

    const auto trace_a = run_replay_trace(*first_entry);
    const auto trace_b = run_replay_trace(*first_entry);
    require(trace_a == trace_b && !trace_a.empty(),
            "ReplayPlaybackController trace non-deterministic across consecutive runs");
    require(run_signatures.size() == 12u, "Unexpected consecutive multi-match count");
}

void test_set_piece_restarts_pass_distance_and_boundary_atomicity() {
    // 1. Kickoff & Restart formation placement + side-11 mirroring + atomic slot/cell rejections.
    std::array<KickoffPosition, 22> base_pos{};
    for (std::size_t i = 0; i < 22u; ++i) {
        base_pos[i] = KickoffPosition{static_cast<std::uint16_t>((100u << 8u) | 0x11u),
                                      static_cast<std::uint16_t>((120u << 8u) | 0x22u)};
    }
    auto ko_content = std::make_unique<KickoffFormationContent>();
    for (std::size_t f = 0; f < 4u; ++f) {
        for (std::size_t s = 0; s < 11u; ++s) {
            ko_content->on_ball[f * 11u + s] = static_cast<std::uint8_t>((f * 12u + s * 11u) % 240u);
            ko_content->off_ball[f * 11u + s] = static_cast<std::uint8_t>((f * 12u + s * 13u + 5u) % 240u);
        }
    }
    for (std::uint8_t side : {std::uint8_t{0}, std::uint8_t{11}}) {
        for (std::uint8_t lf = 0; lf < 4u; ++lf) {
            const auto placed = place_kickoff_formation(base_pos, side, lf, static_cast<std::uint8_t>(3u - lf), *ko_content);
            require((placed[0].y & 0xffu) == 0u && (placed[11].y & 0xffu) == 0u,
                    "place_kickoff_formation did not zero keeper Y-low byte");
            if (side == 0u) {
                const auto mirrored = place_kickoff_formation(
                    base_pos, 11u, static_cast<std::uint8_t>(3u - lf), lf, *ko_content);
                const auto x0 = static_cast<std::uint8_t>(placed[5].x >> 8u);
                const auto x11 = static_cast<std::uint8_t>(mirrored[16].x >> 8u);
                require(x11 == static_cast<std::uint8_t>(0u - x0),
                        "place_kickoff_formation side-11 X byte negation invariant failed");
            }
        }
    }
    expect_invalid([&] { (void)place_kickoff_formation(base_pos, 5u, 0u, 0u, *ko_content); },
                   "Invalid kickoff side accepted");
    expect_invalid([&] { (void)place_kickoff_formation(base_pos, 0u, 4u, 0u, *ko_content); },
                   "Out-of-range kickoff formation accepted");

    auto rs_content = std::make_unique<RestartFormationContent>();
    for (std::size_t sel = 0; sel < 8u; ++sel) {
        rs_content->taker_cells[sel] = static_cast<std::uint8_t>(20u + sel * 5u);
        for (std::size_t slot = 0; slot < 22u; ++slot) {
            rs_content->cells[sel][slot] = static_cast<std::uint8_t>((sel * 10u + slot * 7u) % 240u);
        }
    }
    rs_content->extended_corner_cells = std::array<std::array<std::uint8_t, 22>, 2>{};
    rs_content->extended_corner_taker_cells = std::array<std::uint8_t, 2>{228u, 239u};
    for (auto& row : *rs_content->extended_corner_cells) {
        row.fill(100u);
    }

    const auto rs_home = place_restart_formation(base_pos, 0u, 9u, 8u, *rs_content);
    const auto rs_away = place_restart_formation(base_pos, 11u, 19u, 9u, *rs_content);
    require((rs_home[9].x >> 8u) != (rs_away[19].x >> 8u), "Extended corner restart placement failed");

    expect_invalid([&] { (void)place_restart_formation(base_pos, 0u, 0u, 0u, *rs_content); },
                   "GK slot 0 accepted as outfield restart taker");
    expect_invalid([&] { (void)place_restart_formation(base_pos, 0u, 15u, 0u, *rs_content); },
                   "Opposite-side slot accepted as restart taker");
    expect_invalid([&] { (void)place_restart_formation(base_pos, 0u, 22u, 0u, *rs_content); },
                   "Out-of-range slot 22 accepted as restart taker");
    {
        auto no_ext = std::make_unique<RestartFormationContent>(*rs_content);
        no_ext->extended_corner_cells.reset();
        expect_invalid([&] { (void)place_restart_formation(base_pos, 0u, 9u, 8u, *no_ext); },
                       "Extended corner selection accepted without extended_corner_cells");
    }

    // 2. Boundary foul/throw-in/corner helpers.
    BoundaryFoulRegionsContent regions{};
    regions.cells[0] = {200u, 210u};
    const auto foul_home = select_boundary_foul_formation(0u, 180u, 120u, regions);
    const auto foul_away = select_boundary_foul_formation(11u, 60u, 120u, regions);
    require(!foul_home.has_value() && !foul_away.has_value(),
            "Unexpected boundary foul formation match outside configured cells");

    BoundaryRestartContent br_c{};
    br_c.throw_in_takers = {6u, 7u, 8u, 9u};
    for (auto& row : br_c.taker_navigation) {
        row.fill(5u);
    }
    br_c.corner_team_flags = 0x21u;
    br_c.corner_action_row = 1u;
    br_c.corner_recipient_row = 2u;
    br_c.corner_action_choices = {0x12u, 0x34u, 0x56u, 0x78u};
    const auto cc = choose_boundary_corner(6u, 42u, br_c);
    require(cc.formation == 8u, "Corner bit-0 extended shift failed");
    const auto throw_target = move_boundary_throw_target(120u, 12u, 2u, false, 1u);
    require(throw_target.cell < 240u, "Throw target exited valid 0..239 field grid");

    // 3. Field pass distance monotonicity, target selection, and flight defender accumulation.
    PassDistanceContent dist_table{};
    for (std::uint8_t i = 0; i < 20u; ++i) {
        dist_table.values[i] = static_cast<std::uint8_t>(10u + i * 10u);
    }
    std::uint8_t prev_dist = 0u;
    for (std::uint8_t target_x_col : {std::uint8_t{6}, std::uint8_t{9}, std::uint8_t{12}, std::uint8_t{16}, std::uint8_t{19}}) {
        const auto cell = static_cast<std::uint8_t>(target_x_col * 12u + 5u);
        const auto d = calculate_pass_distance(60u, 124u, cell, dist_table);
        require(d >= prev_dist, "calculate_pass_distance decreased with increasing distance band");
        prev_dist = d;
    }
    expect_invalid([&] { (void)calculate_pass_distance(20u, 124u, 60u, dist_table); },
                   "Out-of-field ball_x < 48 accepted by calculate_pass_distance");
    expect_invalid([&] { (void)calculate_keeper_outlet_distance(210u, 124u, 60u, dist_table); },
                   "Out-of-field ball_x >= 208 accepted by calculate_keeper_outlet_distance");
    expect_invalid([&] { (void)calculate_pass_distance(100u, 124u, 240u, dist_table); },
                   "Out-of-range target_cell >= 240 accepted");

    const auto init_pt = initialize_ordinary_pass_target(124u << 8u, 124u << 8u);
    require(init_pt.cell == field_cell_at(124u, 124u) && init_pt.cursor == init_pt.cell,
            "initialize_ordinary_pass_target cell mismatch");
    const auto moved_cursor = advance_ordinary_pass_cursor(init_pt.cursor, 1u);
    require(moved_cursor != init_pt.cursor && moved_cursor < 240u,
            "advance_ordinary_pass_cursor failed to advance");
    require(resolve_pass_target_cell(255u, 77u, 0u, 0u) == 77u &&
                resolve_pass_target_cell(6u, 77u, 140u, 124u) == field_cell_at(140u, 124u),
            "resolve_pass_target_cell failed sentinel/recipient mapping");
    expect_invalid([&] { (void)resolve_pass_target_cell(0u, 77u, 100u, 100u); },
                   "GK slot 0 accepted as pass target recipient");
    expect_invalid([&] { (void)resolve_pass_target_cell(22u, 77u, 100u, 100u); },
                   "Out-of-range slot 22 accepted as pass target recipient");

    std::array<std::array<std::uint8_t, 2>, 22> cand_pos{};
    for (auto& pos : cand_pos) {
        pos = {180u, 124u};
    }
    cand_pos[14] = {124u, 124u};
    cand_pos[6] = {124u, 124u};
    const auto candidates = select_ordinary_pass_candidates(7u, field_cell_at(124u, 124u), cand_pos);
    require(candidates.allied_count == 1u && candidates.count == 1u && candidates.ids[0] == 6u,
            "select_ordinary_pass_candidates did not prioritize allied recipient over opponent");

    // Flight defender accumulation & wrong-side rejection.
    FlightDefenderSelectionInput fl_in{};
    fl_in.possession_side = 0u;
    fl_in.ball_cell = field_cell_at(124u, 124u);
    fl_in.random_first = 20u;
    fl_in.random_second = 10u;
    fl_in.threshold = 128u;
    for (auto& p : fl_in.players) {
        p = {124u, 124u, false};
    }
    const auto fl_res = accumulate_flight_defenders(fl_in, {12u, 13u});
    require(fl_res.size() == 5u && fl_res[0] == 12u && fl_res[1] == 13u,
            "accumulate_flight_defenders capacity-5 prefix invariant failed");
    expect_invalid([&] { (void)accumulate_flight_defenders(fl_in, {2u}); },
                   "Wrong-side defender accepted by accumulate_flight_defenders");
}

void test_field_duel_exhaustion_and_custom_ruleset_scaling_invariants() {
    // 1. Field duel comparison, exhausted/weakened clamping & result-1 incoming power loss.
    const std::array<std::uint8_t, 4> thresholds{200u, 150u, 80u, 0u};
    for (std::uint16_t inc_pwr : {std::uint16_t{40}, std::uint16_t{100}, std::uint16_t{180}}) {
        for (std::uint16_t def_pwr : {std::uint16_t{40}, std::uint16_t{100}, std::uint16_t{180}}) {
            const DefenderContactInput full_in{
                inc_pwr, def_pwr, 64u, 64u, 10u, 64u, false, true, 0u, 12u, 3u, thresholds};
            const DefenderContactInput weak_in{
                inc_pwr, def_pwr, 64u, 64u, 10u, 64u, true, true, 0u, 12u, 3u, thresholds};
            const auto cmp_full = compare_defender_contact(full_in);
            const auto cmp_weak = compare_defender_contact(weak_in);
            require(cmp_full.incoming_power == inc_pwr && cmp_weak.incoming_power == inc_pwr &&
                        cmp_weak.strength <= cmp_full.strength && cmp_weak.score >= cmp_full.score,
                    "Weakened duel strength/score monotonicity invariant failed");

            const auto calc_full = calculate_defender_contact(full_in);
            if (calc_full.result_code == 1u) {
                require(calc_full.incoming_power <= inc_pwr,
                        "Result-1 dribble-through did not preserve bounded incoming power loss");
            }
        }
    }
    expect_invalid([&] {
        (void)roll_defender_strength(DefenderRollInput{100u, 10u, 10u, 0u, 10u, false, true, 0u, 12u, 0u});
    }, "Zero variation range accepted by roll_defender_strength");
    expect_invalid([&] {
        (void)classify_score(100u, {200u, 150u, 80u, 1u});
    }, "Nonzero final threshold accepted by classify_score");
    expect_invalid([&] {
        (void)classify_score(100u, {100u, 150u, 80u, 0u});
    }, "Non-descending thresholds accepted by classify_score");

    // 2. ClassicLogicRuleset preset scaling, custom non-wrapping saturation & atomic JSON parsing.
    const auto orig = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::original);
    const auto story = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::story);
    const auto hard = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::hard);
    require(orig.is_original_exact() && !story.is_original_exact() && !hard.is_original_exact() &&
                orig.validate().valid && story.validate().valid && hard.validate().valid,
            "Built-in ClassicLogicRuleset preset validation/exactness failed");

    // Non-wrapping 64-bit math for modded/custom rulesets vs NES 16-bit exact mode.
    auto custom = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::custom);
    custom.keeper_save_numerator = 250u;
    require(!custom.is_original_exact() && custom.validate().valid,
            "Custom ClassicLogicRuleset failed validation");
    const auto custom_ratio = custom.evaluate_keeper_save_ratio(400u, 20u);
    require(custom_ratio >= 1000u && custom.evaluate_field_contact_ratio(200u, 10u) >= 1000u,
            "Custom ruleset did not avoid 16-bit wrap and 8-bit cap");

    // Exhaustion/fatigue & scaling monotonicity across presets.
    require(hard.apply_fragile_stamina_cost(100u, true) >= hard.apply_fragile_stamina_cost(100u, false) &&
                story.compute_halftime_recovery_amount(400u, false, 1u) >=
                    orig.compute_halftime_recovery_amount(400u, false, 1u) &&
                hard.compute_halftime_recovery_amount(400u, false, 1u) <=
                    orig.compute_halftime_recovery_amount(400u, false, 1u) &&
                story.scale_carrier_speed(100u) >= hard.scale_defender_speed(0u) &&
                orig.apply_shot_power_decay(200u, 5u) == 200u,
            "ClassicLogicRuleset scaling monotonicity invariant failed");

    // Deterministic CRC32 + JSON roundtrip + atomic rejection on invalid/malformed ruleset JSON.
    const auto orig_json = orig.to_json();
    const auto reparsed = parse_classic_logic_ruleset_json(orig_json);
    require(reparsed.ok && reparsed.ruleset == orig &&
                reparsed.ruleset.deterministic_crc32() == orig.deterministic_crc32(),
            "ClassicLogicRuleset JSON roundtrip/CRC32 drifted");

    auto guarded = hard;
    const auto guarded_crc = guarded.deterministic_crc32();
    std::string err;
    require(!apply_classic_logic_ruleset_json(guarded, "{\"unknown_key\": 123}", &err) &&
                !err.empty() && guarded == hard && guarded.deterministic_crc32() == guarded_crc,
            "Unknown JSON key accepted or mutated target ClassicLogicRuleset");
    require(!apply_classic_logic_ruleset_json(guarded, "{\"carrier_speed_scale_permille\": 999999}", &err) &&
                guarded == hard && guarded.deterministic_crc32() == guarded_crc,
            "Out-of-range speed scale accepted or mutated target ClassicLogicRuleset");
    require(!apply_classic_logic_ruleset_json(guarded, "{bad json", &err) &&
                guarded == hard && guarded.deterministic_crc32() == guarded_crc,
            "Malformed JSON accepted or mutated target ClassicLogicRuleset");
}

struct RivalAiTables {
    PlayerProfileMappings profiles{};
    AiKeeperContent keeper{};
    AiFieldChoiceContent field{};
    AiAreaChoiceContent area{};
    AiGoalAreaChoiceContent goal{};
    AiPassDefenseContent pass_def{};
    std::array<std::array<std::uint8_t, 2>, 10> teammates{};
    std::array<std::uint8_t, 10> home_types{};
};

std::unique_ptr<RivalAiTables> make_rival_ai_tables() {
    auto t = std::make_unique<RivalAiTables>();
    t->profiles.generic_slot_offsets.fill(0u);
    t->profiles.team_types.resize(12u, 35u);
    t->profiles.team_types[0] = 199u;
    t->profiles.team_types[1] = 35u;
    t->profiles.team_types[2] = 77u;
    t->profiles.team_types[3] = 120u;
    t->profiles.team_types[4] = 160u;
    t->profiles.team_types[5] = 199u;

    // Keeper AI across types 35..199 and routes 0, 1, 3, 4.
    for (std::size_t i = 0; i < t->keeper.profile_rows.size(); ++i) {
        const auto row_idx = static_cast<std::uint8_t>(i % 4u);
        t->keeper.profile_rows[i] = {row_idx, static_cast<std::uint8_t>((row_idx + 1u) % 4u),
                                     static_cast<std::uint8_t>((row_idx + 2u) % 4u)};
    }
    t->keeper.rows[0].fill(0x11u);
    t->keeper.rows[1].fill(0x23u);
    t->keeper.rows[2].fill(0x01u);
    t->keeper.rows[3].fill(0x32u);
    // Generic direct-keeper route 3 uses actions 5/6 when player.type == 0.
    for (std::size_t col = 8; col < 12u; ++col) {
        t->keeper.rows[0][col] = 0x56u;
        t->keeper.rows[1][col] = 0x65u;
        t->keeper.rows[2][col] = 0x55u;
        t->keeper.rows[3][col] = 0x66u;
    }
    t->keeper.special_options.fill({0u, 0u});
    t->keeper.special_options[35] = {4u, 0u};

    // Field AI across types 35..199.
    t->field.profile_rows.fill(0u);
    t->field.recipient_profile_rows.fill(0u);
    for (unsigned type = 35u; type <= 199u; ++type) {
        t->field.profile_rows[type] = static_cast<std::uint8_t>(type % 3u);
        t->field.recipient_profile_rows[type] = static_cast<std::uint8_t>(type % 3u);
    }
    t->field.profile_rows[36] = 2u; // candidate 2 (pass)
    for (std::size_t n = 0; n < t->field.low_x_categories.size(); ++n) {
        t->field.low_x_categories[n] = {static_cast<std::uint8_t>(n), 4u};
    }
    t->field.rows.resize(3u);
    t->field.rows[0].fill(0x13u); // candidates 1 / 3
    t->field.rows[1].fill(0x03u); // candidates 0 / 3
    t->field.rows[2].fill(0x22u); // candidate 2 (pass)
    t->field.empty_pass_options = std::array<std::uint8_t, 118>{};
    t->field.empty_pass_options->fill(1u);
    t->field.empty_action2_options = std::array<std::uint8_t, 118>{};
    t->field.empty_action2_options->fill(1u);

    // Area AI across types 35..199.
    t->area.profile_rows.assign(166u, 0u); // covers types 35..200
    for (std::size_t i = 0; i < t->area.profile_rows.size(); ++i) {
        t->area.profile_rows[i] = static_cast<std::uint8_t>(i % 3u);
    }
    t->area.cells.fill({255u, 0u});
    t->area.cells[0] = {field_cell_at(52u, 124u), 0u};
    t->area.cells[1] = {field_cell_at(100u, 124u), 4u};
    t->area.cells[2] = {field_cell_at(static_cast<std::uint8_t>(180u ^ 255u), 124u), 8u};
    t->area.cells[3] = {field_cell_at(76u, static_cast<std::uint8_t>(132u ^ 255u)), 4u};
    t->area.rows.resize(3u);
    t->area.rows[0].fill(0x01u); // candidates 0 / 1
    t->area.rows[1].fill(0x30u); // candidates 3 / 0
    t->area.rows[2].fill(0x22u); // candidate 2 (pass)
    t->area.recipient_profile_rows.assign(166u, 0u);
    for (std::size_t i = 0; i < t->area.recipient_profile_rows.size(); ++i) {
        t->area.recipient_profile_rows[i] = static_cast<std::uint8_t>(i % 3u);
    }
    t->area.recipient_rows.resize(3u);
    t->area.recipient_rows[0].fill(24u); // encoded 6 -> slot 16, strategy 0
    t->area.recipient_rows[1].fill(26u); // encoded 6 -> slot 16, strategy 2
    t->area.recipient_rows[2].fill(27u); // encoded 6 -> slot 16, strategy 3

    // Goal-area AI across types 1..199.
    t->goal.profile_rows.assign(204u, 0u);
    for (unsigned type = 35u; type <= 199u; ++type) {
        t->goal.profile_rows[type] = static_cast<std::uint8_t>(type % 2u);
    }
    t->goal.profile_rows[199] = 1u;
    t->goal.rows.resize(2u);
    t->goal.rows[0].fill(0x01u);
    t->goal.rows[1].fill(0x22u);

    // Pass-defense & goal-area defense AI across types 35..199.
    t->pass_def.profile_rows.assign(203u, 0u);
    for (unsigned type = 35u; type <= 199u; ++type) {
        t->pass_def.profile_rows[type - 1u] = static_cast<std::uint8_t>(type % 2u);
    }
    for (std::size_t n = 0; n < t->pass_def.cells.size(); ++n) {
        t->pass_def.cells[n] = {static_cast<std::uint8_t>(n), 4u};
    }
    t->pass_def.rows.resize(2u);
    t->pass_def.rows[0].fill(0x02u); // candidates 0 / 2
    t->pass_def.rows[1].fill(0x12u); // candidates 1 / 2
    t->pass_def.tackle_options.resize(118u);
    t->pass_def.block_options.resize(118u);

    for (std::size_t i = 0; i < 10u; ++i) {
        t->teammates[i] = {static_cast<std::uint8_t>(72u + i * 6u), 124u};
        t->home_types[i] = static_cast<std::uint8_t>(i + 1u);
    }
    return t;
}

std::unique_ptr<PhaseSessionState> make_rival_direct_keeper_source() {
    auto s = std::make_unique<PhaseSessionState>();
    s->phase = FieldSessionPhase::goal_area_action;
    s->lifecycle = ClassicMatchLifecycleContext{};
    s->lifecycle->period27 = std::uint8_t{0};
    s->lifecycle->opening44f = std::uint8_t{0};
    s->lifecycle->opponent2b = std::uint8_t{3};
    s->action = ActionContext{4u, 1u, 197u, 255u, 3u, 169u, 155u, 0xbabeu};
    s->recovery = RecoveryContext{7u, 128u, 129u, 2u, 5u, 219u};
    s->control = ControlContext{10u, 0u, 3u, 77u, 65535u, 7u, 83u};
    s->scheduling = SchedulingContext{5u, 1u, 0u, {250u, 0u, 11u, 255u, 83u}};
    s->experience = ExperienceState{};
    s->experience->totals[0] = 1234u;
    s->experience->totals[10] = 0x012bu;
    s->score = MatchScoreContext{2u, 1u, 199u};
    s->keeper_menu_action = std::uint8_t{197};
    s->area_defender_cursor = std::uint8_t{216};
    s->area_sequence_result = std::uint8_t{93};
    s->saved_ball_flight_flag = std::uint8_t{1};
    s->keeper_area = KeeperAreaContext{255u};
    s->area_ai_target = PhaseSessionState::AreaAiTarget{0u, 0u, 80u};
    s->area_defense = KeeperAreaDefenseContext{{4u, 3u, 255u, 244u}, {255u, 128u, 127u, 0u}, 197u, 128u};
    s->human_defense_choices = HumanDefenseChoices{{4u, 3u, 255u, 244u, 6u}, {255u, 128u, 127u, 0u, 83u}};
    s->special_move_context = SpecialMoveSessionContext{};
    s->special_move_context->story_stage2b = std::uint8_t{3};
    s->special_move_context->flags448 = std::uint8_t{128};
    s->special_move_context->cursor622 = std::uint8_t{255};
    s->special_move_context->defense_effect445 = std::uint8_t{169};
    s->special_move_context->defense_subtype43e = std::uint8_t{255};
    s->special_move_context->move_cost43f = std::uint16_t{0xbeef};
    s->special_move_context->prepared_strength32 = std::uint16_t{0x1234};
    auto& f = s->current.field;
    f.side = 11u;
    f.ball_owner = 18u;
    f.ball_x = 52u;
    f.ball_y = 124u;
    f.ball_cell = field_cell_at(52u, 124u);
    f.random_first = 173u;
    f.random_second = 211u;
    for (auto& p : f.roster) {
        p = {2u, 0u, 440u};
    }
    f.roster[18] = {0u, 13u, 64u};
    for (auto& m : f.motion) {
        m.x = 112u << 8u;
        m.y = 132u << 8u;
    }
    f.motion[field_motion_index(18u)].x = static_cast<std::uint16_t>((52u << 8u) | 17u);
    f.motion[field_motion_index(18u)].y = static_cast<std::uint16_t>((124u << 8u) | 211u);
    f.motion[field_motion_index(16u)].x = static_cast<std::uint16_t>((100u << 8u) | 29u);
    f.motion[field_motion_index(16u)].y = static_cast<std::uint16_t>((124u << 8u) | 31u);
    f.keepers[1].stun = 6u;
    f.keepers[0].stun = 0u;
    s->current.clock = {132u, 0u, 0u, 0u, 0u};
    validate_phase_session(*s);
    return std::make_unique<PhaseSessionState>(begin_classic_direct_keeper(*s));
}

void test_rival_ai_field_area_decision_determinism(const EnduranceFixture& fx) {
    auto ai = make_rival_ai_tables();

    // 1. All-34-stage fixture catalog + keeper AI sweep across teams 3..36 & types 35..199.
    for (std::uint8_t stage = 0; stage < 34u; ++stage) {
        auto sel_a = std::make_unique<ShotContent>(select_classic_fixture_content(*fx.match_content.data, stage));
        auto sel_b = std::make_unique<ShotContent>(select_classic_fixture_content(*fx.match_content.data, stage));
        require(sel_a->selected_classic_stage == stage && sel_b->selected_classic_stage == stage &&
                    sel_a->ai_keeper_choice->team_id == static_cast<std::uint8_t>(stage + 3u) &&
                    sel_a->field_players.team_types == sel_b->field_players.team_types,
                "All-34 select_classic_fixture_content determinism/team_id invariant failed");

        ai->keeper.team_id = static_cast<std::uint8_t>(stage + 3u);
        for (std::uint8_t route : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{3}, std::uint8_t{4}}) {
            for (std::uint8_t r = 0; r < 8u; ++r) {
                const auto gen_a = choose_opponent_keeper_action(
                    FieldPlayerRecord{11u, 0u, 0u, 0u, 1u}, ai->profiles, route, r, ai->keeper);
                const auto gen_b = choose_opponent_keeper_action(
                    FieldPlayerRecord{11u, 0u, 0u, 0u, 1u}, ai->profiles, route, r, ai->keeper);
                require(gen_a.action == gen_b.action && gen_a.subtype == gen_b.subtype,
                        "Generic opponent keeper AI non-deterministic");
                require(route == 3u ? (gen_a.action == 5u || gen_a.action == 6u) : (gen_a.action <= 3u),
                        "Opponent keeper AI produced out-of-range action for route");
            }
        }
    }
    ai->keeper.team_id = 20u;
    for (std::uint8_t type : {std::uint8_t{35}, std::uint8_t{77}, std::uint8_t{120}, std::uint8_t{160}, std::uint8_t{199}}) {
        const auto named_a = choose_opponent_keeper_action(
            FieldPlayerRecord{11u, type, 0u, 0u, 1u}, ai->profiles, 1u, 3u, ai->keeper);
        const auto flagged = choose_opponent_keeper_action(
            FieldPlayerRecord{11u, 35u, 128u, type, 1u}, ai->profiles, 1u, 3u, ai->keeper);
        require(named_a.action <= 3u && flagged.action == named_a.action,
                "Named vs flag-128 alternate keeper AI mismatch");
    }

    // 2. Field AI candidates & pass planning across low-X, midfield, high-X zones and types 35..199.
    struct FieldZoneExpectation {
        std::uint8_t x;
        std::uint8_t category;
    };
    const std::array<FieldZoneExpectation, 3> field_zones{{
        {52u, 4u},
        {120u, 16u},
        {180u, 20u},
    }};
    for (const auto& zone : field_zones) {
        for (std::uint8_t type : {std::uint8_t{35}, std::uint8_t{36}, std::uint8_t{77}, std::uint8_t{120}, std::uint8_t{160}, std::uint8_t{199}}) {
            for (std::uint8_t r = 0; r < 8u; ++r) {
                const auto ca = choose_ai_field_candidate(type, 0u, 0u, zone.x, 124u, r, ai->field);
                const auto cb = choose_ai_field_candidate(type, 128u, type, zone.x, 131u, r, ai->field);
                require(ca.category == zone.category && cb.category == zone.category &&
                            ca.candidate == cb.candidate && ca.candidate <= 3u,
                        "choose_ai_field_candidate zone/mirror determinism invariant failed");
            }
        }
    }
    for (std::uint8_t carrier : {std::uint8_t{12}, std::uint8_t{13}, std::uint8_t{17}}) {
        const auto gcand = choose_generic_ai_field_candidate(carrier, 0u, 0u, 120u, 124u, 2u, ai->profiles, ai->field);
        require(gcand.category == 16u && gcand.candidate <= 3u,
                "choose_generic_ai_field_candidate bounds failed");
    }
    // Candidate-2 pass resolution (type 36 / generic slot 12->type 199->row 1 no, type 160 -> row 2 -> candidate 2!).
    const auto pass_ok = plan_ai_field_pass_candidate(
        36u, 0u, 0u, 18u, 120u, 124u, 1u, 2u, ai->teammates, ai->field, ai->area);
    require(pass_ok.action == 1u && pass_ok.recipient && *pass_ok.recipient == 16u &&
                pass_ok.cell && *pass_ok.cell < 240u,
            "plan_ai_field_pass_candidate failed valid recipient pass");
    auto ahead_mates = ai->teammates;
    for (auto& m : ahead_mates) {
        m[0] = 160u;
    }
    const auto pass_fallback = plan_ai_field_pass_candidate(
        36u, 0u, 0u, 18u, 120u, 124u, 0u, 2u, ahead_mates, ai->field, ai->area);
    require(pass_fallback.action == 2u && !pass_fallback.recipient.has_value(),
            "plan_ai_field_pass_candidate failed no-recipient fallback to dribble");
    ai->profiles.team_types[0] = 36u;
    const auto gpass = plan_generic_ai_field_pass(
        18u, 0u, 0u, 120u, 124u, 1u, 2u, ai->teammates, ai->profiles, ai->field, ai->area);
    require(gpass.action == 1u && gpass.recipient && *gpass.recipient == 16u,
            "plan_generic_ai_field_pass failed valid recipient");
    ai->profiles.team_types[0] = 199u;

    // 3. Area AI actions, goal-area AI candidates & pass planning across types 35..199.
    require(resolve_goal_area_action_subtype(0u, 0u, 2u) == 2u &&
                resolve_goal_area_action_subtype(0u, 9u, 2u) == 9u &&
                resolve_goal_area_action_subtype(1u, 0u, 2u) == 0u,
            "resolve_goal_area_action_subtype precedence invariant failed");
    for (std::uint8_t type : {std::uint8_t{35}, std::uint8_t{36}, std::uint8_t{37}, std::uint8_t{199}}) {
        for (std::uint8_t variant : {std::uint8_t{1}, std::uint8_t{2}}) {
            const auto plan_a = plan_ai_area_action(
                type, 0u, 0u, 18u, 52u, 124u, 2u, 3u, variant, ai->teammates, ai->area);
            const auto plan_b = plan_ai_area_action(
                type, 128u, type, 18u, 52u, 124u, 2u, 3u, variant, ai->teammates, ai->area);
            require(plan_a.action == plan_b.action && plan_a.subtype == plan_b.subtype &&
                        plan_a.recipient == plan_b.recipient &&
                        (plan_a.action == 1u || plan_a.action == 4u || plan_a.action == 6u),
                    "plan_ai_area_action determinism/action bounds failed");
        }
    }
    const auto act0 = choose_ai_area_action(35u, 0u, 0u, 52u, 124u, 0u, ai->area);
    const auto act1 = choose_ai_area_action(35u, 0u, 0u, 52u, 124u, 1u, ai->area);
    const auto act3 = choose_ai_area_action(36u, 0u, 0u, 52u, 124u, 0u, ai->area);
    require(act0.action == 4u && act1.action == 6u && act1.subtype == 0u &&
                act3.action == 6u && act3.subtype == 1u,
            "choose_ai_area_action candidate 0/1/3 mapping failed");

    const auto ga_cand = choose_generic_goal_area_candidate(
        12u, 0u, 0u, 52u, 124u, 2u, ai->profiles, ai->goal, ai->area);
    require(ga_cand.row == 1u && ga_cand.candidate == 2u,
            "choose_generic_goal_area_candidate failed for type 199");
    const auto ga_pass = plan_generic_goal_area_pass(
        12u, 0u, 0u, 52u, 124u, 2u, 3u, 1u, ai->teammates, ai->profiles, ai->goal, ai->area);
    require(ga_pass.action == 1u && ga_pass.recipient && *ga_pass.recipient == 13u &&
                ga_pass.cell && *ga_pass.cell < 240u,
            "plan_generic_goal_area_pass strategy-3 scan invariant failed");

    // 4. Pass-defense & goal-area shot/pass defense AI across zones, ordinary (<118) & generic (35..199) types.
    for (std::uint8_t type : {std::uint8_t{35}, std::uint8_t{76}, std::uint8_t{100}, std::uint8_t{117}}) {
        for (std::uint8_t bv : {std::uint8_t{0}, std::uint8_t{1}}) {
            const auto pd1 = choose_ordinary_ai_pass_defense(
                type, 0u, 0u, 108u, 124u, 1u, bv, ai->home_types, ai->pass_def);
            require(pd1 == 0u, "choose_ordinary_ai_pass_defense candidate-2 block action mismatch");
            if (type % 2u == 0u) {
                const auto pd0 = choose_ordinary_ai_pass_defense(
                    type, 0u, 0u, 108u, 124u, 0u, bv, ai->home_types, ai->pass_def);
                require(pd0 == 1u, "choose_ordinary_ai_pass_defense candidate-0 tackle action mismatch");
            }
        }
    }
    for (std::uint8_t gtype : {std::uint8_t{120}, std::uint8_t{160}, std::uint8_t{199}}) {
        ai->profiles.team_types[0] = gtype;
        for (std::uint8_t id : {std::uint8_t{12}, std::uint8_t{15}, std::uint8_t{17}, std::uint8_t{21}}) {
            const auto g_pd = choose_generic_ai_pass_defense(
                id, 0u, 0u, 108u, 124u, 1u, 0u, ai->home_types, ai->profiles, ai->pass_def);
            const auto g_ga_sd = choose_generic_ai_goal_area_shot_defense(
                id, 0u, 0u, 180u, 124u, 1u, ai->profiles, ai->area, ai->pass_def);
            require(g_pd <= 2u && (g_ga_sd == 2u || g_ga_sd == 3u),
                    "Generic goal-area shot defense bounds failed");
        }
    }
    ai->profiles.team_types[0] = 199u;
    for (std::uint8_t id : {std::uint8_t{13}, std::uint8_t{14}, std::uint8_t{15}, std::uint8_t{18}}) {
        const auto g_ga_pd = choose_generic_ai_goal_area_pass_defense(
            id, 0u, 0u, 76u, 132u, 1u, ai->profiles, ai->area, ai->pass_def);
        require(g_ga_pd == 2u || g_ga_pd == 4u,
                "Generic goal-area pass defense bounds failed");
    }

    // 5. Full session integration: choose_classic_field_attack + choose_classic_direct_keeper_ai + ruleset scaling.
    auto dk_src = make_rival_direct_keeper_source();
    auto dk_content = std::make_unique<ShotContent>(*fx.match_content.data);
    static_cast<PlayerProfileMappings&>(dk_content->field_players) = ai->profiles;
    static_cast<PlayerProfileMappings&>(dk_content->goalkeepers) = ai->profiles;
    dk_content->ai_field_choice = ai->field;
    dk_content->ai_area_choice = ai->area;
    auto keeper_ptr = std::make_shared<AiKeeperContent>(ai->keeper);
    keeper_ptr->team_id = 3u;
    dk_content->ai_keeper_choice = std::move(keeper_ptr);
    auto rules = std::make_shared<SpecialMoveContent>();
    rules->predicates = {29u, 41u, 4u, 0u, 3u, 8u};
    rules->dispatch = {{0u, 1u, 2u, 3u}, {4u, 5u, 6u}, 127u, 0u};
    rules->home_keeper.action = 2u;
    rules->types[0].first_slot_kind = SpecialMoveFirstSlotKind::field_shot_list;
    rules->types[0].slots[0] = {{7u, {}, SpecialMovePredicateKind::always, {}}};
    validate_special_move_content(*rules);
    dk_content->special_moves = rules;

    // random_first & 32 gates special shot subtype 7 when candidate == 0/1.
    auto shot_src = std::make_unique<PhaseSessionState>(*dk_src);
    ai->field.profile_rows[199] = 0u;
    ai->field.rows[0].fill(0x00u); // candidate 0
    dk_content->ai_field_choice = ai->field;
    shot_src->current.field.random_first = 0u;
    const auto ord_shot = choose_classic_field_attack(*shot_src, *dk_content);
    shot_src->current.field.random_first = 32u;
    const auto sp_shot = choose_classic_field_attack(*shot_src, *dk_content);
    require(ord_shot.action == 0u && ord_shot.raw_subtype == 2u &&
                sp_shot.action == 0u && sp_shot.raw_subtype == 7u,
            "choose_classic_field_attack random bit-5 special shot gate failed");

    const auto dk_out_a = choose_classic_direct_keeper_ai(*dk_src, *dk_content);
    const auto dk_out_b = choose_classic_direct_keeper_ai(*dk_src, *dk_content);
    validate_saved_classic_direct_keeper(dk_out_a);
    validate_phase_session(dk_out_a);
    require(serialize_session(dk_out_a) == serialize_session(dk_out_b) &&
                dk_out_a.phase == FieldSessionPhase::direct_keeper_menu_pending,
            "choose_classic_direct_keeper_ai deterministic parity failed");

    // Verify ClassicLogicRuleset (original, story, hard) determinism on MatchRuntime kickoff across stages 0/15/33.
    const std::array<ClassicLogicRuleset, 3> rulesets{
        ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::original),
        ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::story),
        ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::hard),
    };
    for (const auto& rs : rulesets) {
        const auto crc_a = rs.deterministic_crc32();
        const auto crc_b = rs.deterministic_crc32();
        require(crc_a == crc_b && crc_a != 0u, "ClassicLogicRuleset CRC32 non-deterministic");
    }
    for (std::uint8_t stage : {std::uint8_t{0}, std::uint8_t{15}, std::uint8_t{33}}) {
        auto stage_mc = std::make_unique<MatchContent>(fx.match_content);
        stage_mc->data = select_classic_fixture_content(*fx.match_content.data, stage);
        auto cfg = std::make_unique<MatchConfig>();
        cfg->mode = MatchTimingMode::provisional_demo;
        cfg->seed = static_cast<std::uint32_t>(47u + stage);
        cfg->initial = *dk_src;
        cfg->retained_defense_action = dk_src->keeper_menu_action;
        cfg->ball_fraction = MatchBallFraction{17u, 211u};
        auto m1 = std::make_unique<MatchStepResult>(create_match(*cfg, *stage_mc));
        auto m2 = std::make_unique<MatchStepResult>(create_match(*cfg, *stage_mc));
        const auto id_byte = static_cast<std::uint8_t>(stage + 1u);
        require(!m1->unsupported && !m2->unsupported &&
                    serialize_runtime(m1->state, id_byte) == serialize_runtime(m2->state, id_byte),
                "Multi-stage MatchRuntime initialization parity drifted");
        const MatchInput input_a{MatchInputKind::tick, m1->state.last_sequence + 1u, 0x80u, 0x80u};
        const auto r1 = step_match_heap(m1->state, input_a, *stage_mc);
        const auto r2 = step_match_heap(m2->state, input_a, *stage_mc);
        require(r1->unsupported == r2->unsupported && r1->state.demo_rng == r2->state.demo_rng &&
                    serialize_runtime(r1->state, id_byte) == serialize_runtime(r2->state, id_byte),
                "Multi-stage MatchRuntime step_match determinism drifted");
    }
}

void test_rival_ai_invalid_bounds_and_session_atomicity(const EnduranceFixture& fx) {
    auto ai = make_rival_ai_tables();

    // 1. Out-of-range stage IDs (>= 34) leave ShotContent & ClassicFixtureCatalog untouched.
    const auto before_stage = fx.match_content.data->selected_classic_stage;
    for (std::uint8_t bad_stage : {std::uint8_t{34}, std::uint8_t{35}, std::uint8_t{255}}) {
        expect_invalid([&] { (void)select_classic_fixture_content(*fx.match_content.data, bad_stage); },
                       "Out-of-range stage >= 34 accepted by select_classic_fixture_content");
        expect_invalid([&] { (void)select_classic_fixture_record(*fx.catalog, bad_stage); },
                       "Out-of-range stage >= 34 accepted by select_classic_fixture_record");
    }
    require(fx.match_content.data->selected_classic_stage == before_stage,
            "Failed select_classic_fixture_content mutated caller ShotContent");

    // Missing required AI provider on select_classic_fixture_content rejects atomically.
    {
        auto incomplete = std::make_unique<ShotContent>(*fx.match_content.data);
        incomplete->ai_field_choice.reset();
        expect_invalid([&] { (void)select_classic_fixture_content(*incomplete, 0u); },
                       "select_classic_fixture_content succeeded without ai_field_choice");
        require(incomplete->selected_classic_stage == before_stage && !incomplete->ai_field_choice.has_value(),
                "Failed select_classic_fixture_content mutated incomplete ShotContent");
    }

    // 2. Keeper AI bounds: bad player_id, bad team_id, bad route, type < 35, corrupt profile row.
    ai->keeper.team_id = 10u;
    expect_invalid([&] {
        (void)choose_opponent_keeper_action(FieldPlayerRecord{10u, 35u, 0u, 0u, 1u}, ai->profiles, 0u, 0u, ai->keeper);
    }, "Non-keeper slot 10 accepted by choose_opponent_keeper_action");
    expect_invalid([&] {
        (void)choose_opponent_keeper_action(FieldPlayerRecord{11u, 34u, 0u, 0u, 1u}, ai->profiles, 0u, 0u, ai->keeper);
    }, "Out-of-range keeper type 34 accepted by choose_opponent_keeper_action");
    expect_invalid([&] {
        (void)choose_opponent_keeper_action(FieldPlayerRecord{11u, 35u, 0u, 0u, 1u}, ai->profiles, 2u, 0u, ai->keeper);
    }, "Unsupported route 2 accepted by choose_opponent_keeper_action");
    expect_invalid([&] {
        (void)choose_opponent_keeper_action(FieldPlayerRecord{11u, 35u, 0u, 0u, 1u}, ai->profiles, 5u, 0u, ai->keeper);
    }, "Out-of-range route 5 accepted by choose_opponent_keeper_action");
    {
        auto corrupt_keeper = std::make_unique<AiKeeperContent>(ai->keeper);
        corrupt_keeper->profile_rows[0][0] = 99u; // >= rows.size() (11)
        expect_invalid([&] {
            (void)choose_opponent_keeper_action(
                FieldPlayerRecord{11u, 35u, 0u, 0u, 1u}, ai->profiles, 0u, 0u, *corrupt_keeper);
        }, "Corrupt keeper profile row >= 11 accepted");
    }

    // 3. Field / Area / Goal-area / Pass-defense AI invalid actor, OOB coordinates, and corrupt tables.
    expect_invalid([&] {
        (void)choose_ai_field_candidate(0u, 0u, 0u, 120u, 124u, 0u, ai->field);
    }, "Type 0 accepted by choose_ai_field_candidate");
    expect_invalid([&] {
        (void)choose_ai_field_candidate(35u, 0u, 0u, 20u, 124u, 0u, ai->field);
    }, "Out-of-field x=20 accepted by choose_ai_field_candidate");
    expect_invalid([&] {
        (void)choose_generic_ai_field_candidate(11u, 0u, 0u, 120u, 124u, 0u, ai->profiles, ai->field);
    }, "Keeper ID 11 accepted by choose_generic_ai_field_candidate");
    expect_invalid([&] {
        (void)choose_ai_area_action(37u, 0u, 0u, 52u, 124u, 0u, ai->area); // row 2 = candidate 2
    }, "Candidate 2 accepted by choose_ai_area_action");
    expect_invalid([&] {
        (void)plan_ai_area_action(35u, 0u, 0u, 11u, 52u, 124u, 0u, 0u, 1u, ai->teammates, ai->area);
    }, "Invalid carrier 11 accepted by plan_ai_area_action");
    expect_invalid([&] {
        (void)plan_ai_area_action(35u, 0u, 0u, 18u, 52u, 124u, 0u, 0u, 3u, ai->teammates, ai->area);
    }, "Invalid ball_variant 3 accepted by plan_ai_area_action");
    expect_invalid([&] {
        (void)choose_ordinary_ai_pass_defense(0u, 0u, 0u, 108u, 124u, 0u, 0u, ai->home_types, ai->pass_def);
    }, "Type 0 accepted by choose_ordinary_ai_pass_defense");
    {
        auto corrupt_area = std::make_unique<AiAreaChoiceContent>(ai->area);
        corrupt_area->profile_rows[0] = 99u; // >= rows.size()
        expect_invalid([&] {
            (void)choose_ai_area_candidate(35u, 0u, 0u, 52u, 124u, 0u, *corrupt_area);
        }, "Corrupt area profile row accepted");
    }

    // 4. PhaseSessionState & MatchRuntimeState byte-for-byte atomicity on rejected AI/step operations.
    auto dk_src = make_rival_direct_keeper_source();
    const auto dk_bytes_before = serialize_session(*dk_src);
    expect_invalid([&] {
        (void)choose_classic_direct_keeper_ai(*dk_src, ShotContent{});
    }, "choose_classic_direct_keeper_ai succeeded with empty ShotContent");
    expect_invalid([&] {
        (void)choose_classic_field_attack(*dk_src, ShotContent{});
    }, "choose_classic_field_attack succeeded with empty ShotContent");
    require(serialize_session(*dk_src) == dk_bytes_before,
            "Rejected AI chooser mutated input PhaseSessionState bytes");

    auto corrupt_dk = std::make_unique<PhaseSessionState>(*dk_src);
    corrupt_dk->current.field.ball_owner = 0u; // invalid owner for side=11
    expect_invalid([&] {
        (void)choose_classic_direct_keeper_ai(*corrupt_dk, *fx.match_content.data);
    }, "choose_classic_direct_keeper_ai accepted invalid ball_owner 0");
    require(corrupt_dk->current.field.ball_owner == 0u &&
                corrupt_dk->phase == FieldSessionPhase::direct_keeper_entry,
            "Rejected corrupt direct-keeper session mutated state");

    auto stage_mc = std::make_unique<MatchContent>(fx.match_content);
    stage_mc->data = select_classic_fixture_content(*fx.match_content.data, 0u);
    auto cfg = std::make_unique<MatchConfig>();
    cfg->mode = MatchTimingMode::provisional_demo;
    cfg->seed = 47u;
    cfg->initial = *dk_src;
    cfg->retained_defense_action = dk_src->keeper_menu_action;
    cfg->ball_fraction = MatchBallFraction{17u, 211u};
    auto created = std::make_unique<MatchStepResult>(create_match(*cfg, *stage_mc));
    require(!created->unsupported, "Match creation failed for stage 0 atomicity check");
    auto invalid_rt = std::make_unique<MatchRuntimeState>(created->state);
    const auto rt_before = serialize_runtime(*invalid_rt);
    const auto rejected_step = step_match_heap(
        *invalid_rt, {MatchInputKind::presentation_complete, invalid_rt->last_sequence + 1u, 0u, 0u}, *stage_mc);
    require(rejected_step->unsupported && serialize_runtime(*invalid_rt) == rt_before &&
                serialize_runtime(rejected_step->state) == rt_before,
            "step_match did not reject wrong-kind input atomically");
    const auto prev_seq = invalid_rt->last_sequence;
    const auto prev_rng = invalid_rt->demo_rng;
    invalid_rt->session.current.field.ball_cell = 250u; // corrupt cell >= 240
    const auto corrupt_step = step_match_heap(
        *invalid_rt, {MatchInputKind::tick, invalid_rt->last_sequence + 1u, 0u, 0u}, *stage_mc);
    require(corrupt_step->unsupported && corrupt_step->state.session.current.field.ball_cell == 250u &&
                corrupt_step->state.last_sequence == prev_seq && corrupt_step->state.demo_rng == prev_rng &&
                invalid_rt->session.current.field.ball_cell == 250u &&
                invalid_rt->last_sequence == prev_seq && invalid_rt->demo_rng == prev_rng,
            "step_match did not reject corrupt ball_cell >= 240 atomically");
}

void test_multistep_runtime_modes_and_match_client_rollback(const EnduranceFixture& fx) {
    auto ai = make_rival_ai_tables();
    auto dk_src = make_rival_direct_keeper_source();

    auto dk_content = std::make_unique<MatchContent>(fx.match_content);
    dk_content->data = *fx.match_content.data;
    static_cast<PlayerProfileMappings&>(dk_content->data->field_players) = ai->profiles;
    static_cast<PlayerProfileMappings&>(dk_content->data->goalkeepers) = ai->profiles;
    dk_content->data->ai_field_choice = ai->field;
    dk_content->data->ai_area_choice = ai->area;
    auto keeper_ptr = std::make_shared<AiKeeperContent>(ai->keeper);
    keeper_ptr->team_id = 3u;
    dk_content->data->ai_keeper_choice = std::move(keeper_ptr);

    // 1. Original-backed mode: multi-step client_input trajectory + CMJMATCH rollback & replay parity.
    {
        auto cfg = std::make_unique<MatchConfig>();
        cfg->mode = MatchTimingMode::original_backed;
        cfg->seed = 0u;
        cfg->random_values_known = true;
        cfg->initial = *dk_src;
        cfg->retained_defense_action = dk_src->keeper_menu_action;
        cfg->ball_fraction = MatchBallFraction{17u, 211u};

        auto run_a = std::make_unique<MatchStepResult>(create_match(*cfg, *dk_content));
        auto run_b = std::make_unique<MatchStepResult>(create_match(*cfg, *dk_content));
        require(!run_a->unsupported && !run_b->unsupported &&
                    serialize_runtime(run_a->state, 11u) == serialize_runtime(run_b->state, 11u),
                "original_backed create_match parity drifted");

        // Step 1: C54B selector2 -> direct_keeper_menu_pending.
        const auto ev_a1 = client_input(run_a->state, 0u, 0u);
        const auto ev_b1 = client_input(run_b->state, 0u, 0u);
        *run_a = *step_match_heap(run_a->state, ev_a1, *dk_content);
        *run_b = *step_match_heap(run_b->state, ev_b1, *dk_content);
        require(!run_a->unsupported && !run_b->unsupported &&
                    run_a->state.session.phase == FieldSessionPhase::direct_keeper_menu_pending &&
                    serialize_runtime(run_a->state, 11u) == serialize_runtime(run_b->state, 11u),
                "original_backed multi-step AI selector2 parity drifted");

        // Save checkpoint, reload, verify byte-for-byte continuity & identical step 2 behavior.
        const auto checkpoint_bytes = serialize_runtime(run_a->state, 11u);
        auto restored = roundtrip_runtime(run_a->state, 11u);
        require(serialize_runtime(*restored, 11u) == checkpoint_bytes &&
                    classic_host_can_step(restored->session, 0u),
                "original_backed CMJMATCH checkpoint rollback failed");

        const auto ev_a2 = client_input(run_a->state, 0u, 0u);
        const auto ev_r2 = client_input(*restored, 0u, 0u);
        const auto step_a2 = step_match_heap(run_a->state, ev_a2, *dk_content);
        const auto step_r2 = step_match_heap(*restored, ev_r2, *dk_content);
        require(step_a2->unsupported == step_r2->unsupported &&
                    serialize_runtime(step_a2->state, 11u) == serialize_runtime(step_r2->state, 11u),
                "Rollback continuation diverged from original_backed run");
    }

    // 2. Provisional-demo mode + ClientButtons edge tracking + stage-boundary continuity across stages 0/16/33.
    {
        ClientButtons buttons;
        buttons.press(0x01u);
        const auto s1 = buttons.take();
        const auto s2 = buttons.take();
        require(s1.held == 0x01u && s1.pressed == 0x01u && s2.held == 0x01u && s2.pressed == 0x00u,
                "ClientButtons edge-trigger pressed invariant failed");
        buttons.cancel(0x01u);
        const auto s3 = buttons.take();
        require(s3.held == 0x00u && s3.pressed == 0x00u, "ClientButtons cancel failed");

        for (std::uint8_t stage : {std::uint8_t{0}, std::uint8_t{16}, std::uint8_t{33}}) {
            auto stage_mc = std::make_unique<MatchContent>(*dk_content);
            stage_mc->data = select_classic_fixture_content(*fx.match_content.data, stage);
            stage_mc->period_transition = ClassicPeriodSessionInput{};
            stage_mc->period_transition->finished_period = ClassicMatchPeriod::first_half;
            stage_mc->period_transition->original = ClassicOriginalPeriodContext{
                0u, static_cast<std::uint8_t>(stage + 3u), 0u, std::uint8_t{0}};

            auto rt_a = make_period_end_runtime(stage, 2u, 1u);
            auto rt_b = make_period_end_runtime(stage, 2u, 1u);
            const auto id_byte = static_cast<std::uint8_t>(stage + 1u);
            for (unsigned tick = 0; tick < 4u; ++tick) {
                const auto kind = is_placeholder_presentation_pending(rt_a->session)
                                      ? MatchInputKind::presentation_complete
                                      : MatchInputKind::tick;
                const auto res_a = step_match_heap(
                    *rt_a, {kind, rt_a->last_sequence + 1u, 0u, 0u}, *stage_mc);
                const auto res_b = step_match_heap(
                    *rt_b, {kind, rt_b->last_sequence + 1u, 0u, 0u}, *stage_mc);
                require(res_a->unsupported == res_b->unsupported &&
                            serialize_runtime(res_a->state, id_byte) == serialize_runtime(res_b->state, id_byte),
                        "Multi-step period trajectory drifted across identical provisional_demo runs");
                *rt_a = res_a->state;
                *rt_b = res_b->state;
                if (res_a->period_resolution.has_value()) {
                    break;
                }
            }
            (void)roundtrip_runtime(*rt_a, id_byte);
        }
    }
}

void test_story_trigger_and_script_vm_determinism_and_bounds() {
    // 1. ClassicStoryScript + Arabic BiDi + ClassicCutsceneRunner binary checkpoint determinism & atomicity.
    {
        ClassicStoryScript script{};
        script.script_id = "wave_o_story";
        script.entry_scene_id = "intro";

        ClassicStoryScene intro{};
        intro.scene_id = "intro";
        intro.background_key = "stadium_night";
        intro.skippable = true;
        ClassicDialogueLine line0{};
        line0.speaker = {"Tsubasa", u8"ماجد", "翼"};
        line0.body = {"Half 1 score 2-1!", u8"الشوط 1 النتيجة 2-1 الآن!", "前半 2-1！"};
        line0.choices = {
            {"c_attack", {"Attack", u8"هجوم", "攻撃"}, "branch_attack"},
            {"c_defend", {"Defend", u8"دفاع", "守備"}, "branch_defend"},
        };
        intro.lines.push_back(line0);

        ClassicStoryScene branch_a{};
        branch_a.scene_id = "branch_attack";
        branch_a.lines.push_back(ClassicDialogueLine{
            {}, {}, {}, ClassicPortraitSlot::left, {}, {}, false, 0u,
            {"Coach", u8"المدرب", "監督"}, {"Drive Shot ready!", u8"الرمية الملتهبة جاهزة!", "ドライブシュート！"}, {}});
        ClassicStoryScene branch_b{};
        branch_b.scene_id = "branch_defend";
        branch_b.lines.push_back(branch_a.lines[0]);

        script.scenes = {intro, branch_a, branch_b};
        validate_classic_story_script(script);

        const auto json = serialize_classic_story_script_json(script);
        const auto reparsed = parse_classic_story_script_json(json);
        require(reparsed.scenes.size() == 3u && reparsed.entry_scene_id == "intro",
                "ClassicStoryScript JSON roundtrip mismatch");

        const auto bidi = reorder_bidi_visual_line_utf8(u8"الشوط 1 - النتيجة 2-1", true);
        require(bidi.find("2-1") != std::string::npos,
                "Arabic RTL BiDi reordering corrupted embedded LTR score 2-1");

        ClassicTypewriterConfig tw{1u, 4u, ClassicSkipPolicy::never};
        ClassicCutsceneRunner r1(script, ClassicLanguage::arabic, ClassicDialogueLayoutConfig{}, tw);
        ClassicCutsceneRunner r2(script, ClassicLanguage::arabic, ClassicDialogueLayoutConfig{}, tw);
        r1.confirm(); // instant reveal page
        r2.confirm();
        r1.select_choice(1u);
        r2.select_choice(1u);
        const auto saved_bin = r1.save_binary_state();
        r1.confirm();
        r2.confirm();
        require(r1.state().current_scene_id == "branch_defend" &&
                    r1.save_binary_state() == r2.save_binary_state(),
                "ClassicCutsceneRunner branching replay drifted");

        r1.restore_binary_state(saved_bin);
        require(r1.state().current_scene_id == "intro" && r1.state().selected_choice_index == 1u,
                "ClassicCutsceneRunner binary restore rollback failed");
        require(!r1.skip_all() && r1.state().current_scene_id == "intro",
                "Disallowed skip_all altered cutscene state");
        expect_invalid([&] { r1.select_choice(99u); }, "Out-of-range choice index accepted");
        expect_invalid([&] {
            (void)deserialize_classic_cutscene_state(std::vector<std::uint8_t>{1u, 2u, 3u});
        }, "Corrupt binary cutscene state accepted");
    }

    // 2. ClassicEventTriggerGraph: priority evaluation, cooldowns, JSON/binary roundtrip, atomic failures.
    {
        ClassicEventTriggerGraph graph{};
        graph.graph_id = "wave_o_triggers";

        ClassicTriggerRule r_goal{};
        r_goal.rule_id = "boost_shot";
        r_goal.priority = 100;
        r_goal.fire_policy = ClassicFirePolicy::cooldown_ticks;
        r_goal.cooldown_ticks = 3u;
        r_goal.when = ClassicTriggerCondition::make_all_of({
            ClassicTriggerCondition::make_period_equals(1u),
            ClassicTriggerCondition::make_ball_in_zone(ClassicBallZoneCondition{48, 208, 80, 176}),
            ClassicTriggerCondition::make_score_state(
                ClassicScoreStateCondition{std::nullopt, std::nullopt, ClassicComparisonOp::le, -1}),
        });
        r_goal.then = {
            ClassicTriggerAction::modify_actor_stat(10u, ClassicActorStatKind::shot_power_bonus, 15, 0, 30),
            ClassicTriggerAction::unlock_or_lock_special_move(10u, "drive_shot", true),
            ClassicTriggerAction::switch_audio_track("comeback_bgm"),
            ClassicTriggerAction::switch_shader_preset("retro_crt"),
            ClassicTriggerAction::complete_objective("rally", 250u, {"Rally", u8"عودة", "反撃"}),
        };
        graph.rules.push_back(r_goal);
        validate_trigger_graph(graph);

        const auto tjson = to_json(graph);
        const auto parsed_graph = parse_trigger_graph_json(tjson);
        require(parsed_graph == graph, "ClassicEventTriggerGraph JSON roundtrip mismatch");

        auto rt_a = graph.create_runtime_state();
        auto rt_b = graph.create_runtime_state();
        ClassicMatchObservation obs{};
        obs.event = ClassicMatchEventKind::kickoff;
        obs.period = 1u;
        obs.clock_ticks = 10u;
        obs.tick_advance = 1u;
        obs.home_goals = 0u;
        obs.away_goals = 1u;
        obs.ball_x = 120;
        obs.ball_y = 124;

        const auto eff_a = evaluate_triggers(graph, obs, rt_a);
        const auto eff_b = evaluate_triggers(parsed_graph, obs, rt_b);
        require(eff_a == eff_b && eff_a.size() == 5u && rt_a == rt_b &&
                    rt_a.rule_cooldown_remaining("boost_shot") == 3u && rt_a.awarded_xp_total == 250u,
                "Trigger graph evaluation determinism or reward/cooldown invariant failed");

        // Cooldown decay + binary rollback.
        const auto trig_bin = rt_a.serialize_state();
        obs.tick_advance = 1u;
        const auto blocked = evaluate_triggers(graph, obs, rt_a);
        require(blocked.empty() && rt_a.rule_cooldown_remaining("boost_shot") == 2u,
                "Trigger cooldown did not block or decrement cleanly");
        rt_a = ClassicTriggerRuntimeState::deserialize_state(trig_bin);
        require(rt_a.rule_cooldown_remaining("boost_shot") == 3u,
                "Trigger runtime binary rollback failed");

        expect_invalid([&] { (void)parse_trigger_graph_json("{not valid json"); },
                       "Invalid trigger JSON accepted");
        expect_invalid([&] {
            (void)ClassicTriggerRuntimeState::deserialize_state(std::vector<std::uint8_t>{9u, 8u});
        }, "Corrupt trigger binary accepted");
    }

    // 3. captain::agy::ScriptHookRegistry: fixed-point scaling, JSON fingerprint, and loop-budget protection.
    {
        using namespace captain::agy;
        ScriptPack pack{};
        pack.variables = {
            {"shot_pwr", ScriptType::integer, 0, 999, 120, false},
            {"stamina_pct", ScriptType::integer, 0, 100, 80, true},
            {"bonus", ScriptType::integer, 0, 2000, 0, true},
        };
        pack.scripts = {
            ScriptEntry{
                "rule_scale",
                ScriptHook::on_shot_compare,
                true,
                "bonus = scale(shot_pwr, 12500bp); stamina_pct = clamp(stamina_pct - 10, 0, 100);",
            },
        };

        std::string json;
        ScriptError err;
        require(script_pack_to_json(pack, json, err) && err.code == ScriptErrorCode::none,
                "script_pack_to_json failed on valid pack");

        ScriptPack reloaded;
        require(script_pack_from_json(json, reloaded, err) && reloaded.scripts.size() == 1u,
                "script_pack_from_json roundtrip failed");

        std::uint64_t fp_a = 0u;
        std::uint64_t fp_b = 0u;
        require(active_script_fingerprint(pack, fp_a, err) &&
                    active_script_fingerprint(reloaded, fp_b, err) &&
                    fp_a == fp_b && fp_a != 0u,
                "ScriptPack fingerprint drifted across JSON roundtrip");

        ScriptHookRegistry reg_a;
        ScriptHookRegistry reg_b;
        require(reg_a.load(pack, err) && reg_b.load(reloaded, err) &&
                    reg_a.fingerprint() == fp_a && reg_b.fingerprint() == fp_a,
                "ScriptHookRegistry load failed");

        ScriptContext ctx_a;
        ScriptContext ctx_b;
        require(make_script_context(reg_a.variables(), ctx_a, err) &&
                    make_script_context(reg_b.variables(), ctx_b, err),
                "make_script_context failed");
        const auto run_a = reg_a.run(ScriptHook::on_shot_compare, ctx_a, 10000u);
        const auto run_b = reg_b.run(ScriptHook::on_shot_compare, ctx_b, 10000u);
        require(run_a.ok && run_b.ok && run_a.instructions == run_b.instructions &&
                    ctx_a.values == ctx_b.values &&
                    ctx_a.values[0] == 150 && ctx_a.values[2] == 70,
                "ScriptHookRegistry evaluation determinism or fixed-point scaling failed");

        // Loop-budget protection & runtime failure atomicity (context unchanged on budget_exceeded / div-by-zero).
        const std::vector<ScriptVariable> loop_vars{
            {"counter", ScriptType::integer, 0, 10000000, 5, true},
        };
        ScriptProgram loop_prog;
        require(compile_script("while (counter < 1000000) { counter = counter + 1; }", loop_vars, loop_prog, err) &&
                    validate_script_bytecode(loop_prog, err),
                "Failed to compile bounded loop script");
        ScriptContext loop_ctx;
        require(make_script_context(loop_vars, loop_ctx, err), "make_script_context failed for loop");
        const auto before_loop_values = loop_ctx.values;
        const auto budget_res = run_script(loop_prog, loop_ctx, 200u);
        require(!budget_res.ok && budget_res.error.code == ScriptErrorCode::budget_exceeded &&
                    loop_ctx.values == before_loop_values,
                "Script VM loop-budget overflow mutated context or succeeded");

        ScriptProgram div_prog;
        require(compile_script("counter = 10 / (counter - 5);", loop_vars, div_prog, err),
                "Failed to compile division script");
        const auto div_res = run_script(div_prog, loop_ctx, 1000u);
        require(!div_res.ok && div_res.error.code == ScriptErrorCode::division_by_zero &&
                    loop_ctx.values == before_loop_values,
                "Script VM division by zero mutated context or succeeded");

        require(!script_pack_from_json("{invalid", reloaded, err) && reloaded.scripts.size() == 1u,
                "Invalid JSON mutated existing ScriptPack");
    }
}

void test_mod_manifest_palette_shader_audio_and_localization_invariants() {
    // 1. ModPackManifest + ModOverlayManager fingerprinting, priority ordering & path-safety atomicity.
    {
        using namespace captain::agy;
        ModPackManifest base_mod{};
        base_mod.pack_id = "classic-hd-base";
        base_mod.version = {1u, 0u, 0u};
        base_mod.title = {"HD Base", u8"النسخة المحسنة", "HDベース"};
        base_mod.author = "CaptainTeam";
        base_mod.license = "MIT";
        base_mod.layers.set_path(AssetLayerKind::sprites, "sprites/pack.json");
        base_mod.layers.set_path(AssetLayerKind::audio, "audio/pack.json");

        ModPackManifest patch_mod = base_mod;
        patch_mod.pack_id = "classic-hd-patch";
        patch_mod.version = {1u, 1u, 0u};
        patch_mod.layers = {};
        patch_mod.layers.set_path(AssetLayerKind::audio, "audio/override.json");
        patch_mod.layers.set_path(AssetLayerKind::shader, "shaders/crt.json");

        std::string err;
        require(validate_manifest(base_mod, err) && validate_manifest(patch_mod, err),
                "Valid ModPackManifest rejected");

        const auto json = serialize_manifest_json(base_mod);
        ModPackManifest parsed_mod{};
        require(parse_manifest_json(json, parsed_mod, err) && parsed_mod == base_mod,
                "ModPackManifest JSON roundtrip mismatch");

        // Guard atomic failure on invalid manifest JSON / forbidden path / invalid pack ID.
        const auto saved_mod = parsed_mod;
        require(!parse_manifest_json(R"({"schema_version":1,"pack_id":"BAD_ID"})", parsed_mod, err) &&
                    parsed_mod == saved_mod,
                "Invalid ModPackManifest accepted or mutated output");
        require(!validate_relative_mod_path("../secret.nes", false, err) &&
                    is_forbidden_pack_extension("game.nes") &&
                    is_forbidden_pack_extension("hack.ips"),
                "Mod path traversal or forbidden ROM/IPS extension allowed");
        const auto safety = validate_pack_file_list({"sprites/hero.png", "../rom.nes", "patch.ips", "private.pack"});
        require(!safety.passed && safety.violations.size() == 3u,
                "validate_pack_file_list missed unsafe paths");

        ModOverlayManager mgr_a;
        ModOverlayManager mgr_b;
        require(mgr_a.is_pure_classic() &&
                    mgr_a.compute_stack_fingerprint() == pure_classic_stack_fingerprint(),
                "Empty ModOverlayManager did not match pure_classic_stack_fingerprint");
        require(mgr_a.mount_pack(base_mod, 10, true, err) &&
                    mgr_a.mount_pack(patch_mod, 20, true, err) &&
                    mgr_b.mount_pack(patch_mod, 20, true, err) &&
                    mgr_b.mount_pack(base_mod, 10, true, err),
                "ModOverlayManager mount_pack failed");
        require(mgr_a.compute_stack_fingerprint() == mgr_b.compute_stack_fingerprint() &&
                    mgr_a.compute_stack_fingerprint() != pure_classic_stack_fingerprint(),
                "ModOverlayManager stack fingerprint depended on insertion order");
        const auto resolved_audio = mgr_a.resolve_layer(AssetLayerKind::audio);
        require(resolved_audio.overridden && resolved_audio.pack_id == "classic-hd-patch",
                "Higher-priority ModOverlayManager layer resolution failed");
    }

    // 2. Team kit palettes (0..33), hex color parsing & CharacterAssetCatalog atomicity.
    {
        for (std::uint8_t team = 0u; team < 34u; ++team) {
            const auto home = default_team_kit(team, false);
            const auto away = default_team_kit(team, true);
            for (const auto idx : home.nes_field_palette) {
                require(idx < 64u, "Home team NES field palette index >= 64");
            }
            for (const auto idx : away.nes_keeper_palette) {
                require(idx < 64u, "Away team NES keeper palette index >= 64");
            }
            const auto table = build_kit_swap_table(ClassicKitColorKeys{}, home, false);
            require(!table.empty(), "Empty kit swap table for valid team");
        }
        {
            bool threw_oor = false;
            try {
                (void)default_team_kit(34u, false);
            } catch (const std::out_of_range&) {
                threw_oor = true;
            }
            require(threw_oor, "Out-of-range team_id 34 accepted by default_team_kit");
        }

        const auto c1 = parse_hex_color("#1e6bd6");
        const auto c2 = parse_hex_color("#1E6BD6FF");
        require(c1 && c2 && *c1 == *c2 && c1->r == 0x1Eu && c1->g == 0x6Bu && c1->b == 0xD6u,
                "parse_hex_color failed valid hex parsing");
        require(!parse_hex_color("1E6BD6") && !parse_hex_color("#GGGGGG") && !parse_hex_color("#12345"),
                "parse_hex_color accepted invalid hex string");

        using namespace captain::agy;
        CharacterAssetCatalog cat{};
        CharacterAssetProfile prof{};
        prof.character_id = 1u;
        prof.names = {"Tsubasa", u8"ماجد", "翼"};
        prof.kit_palette["jersey"] = 0x1E6BD6FFu;
        cat.characters.push_back(prof);
        const auto cat_json = serialize_character_asset_catalog_json(cat);
        CharacterAssetCatalog cat_parsed{};
        std::string err;
        require(try_parse_character_asset_catalog_json(cat_json, cat_parsed, err) &&
                    cat_parsed.characters.size() == 1u &&
                    cat_parsed.characters[0].kit_palette.at("jersey") == 0x1E6BD6FFu,
                "CharacterAssetCatalog JSON roundtrip failed");
        require(!try_parse_character_asset_catalog_json("{corrupt", cat_parsed, err) &&
                    cat_parsed.characters.size() == 1u,
                "Corrupt CharacterAssetCatalog JSON mutated destination");
    }

    // 3. Shader presets, aspect-neutral viewports & bounds rejection.
    {
        const auto presets = list_builtin_classic_shader_presets();
        require(presets.size() >= 5u, "Expected >= 5 built-in ClassicShaderPreset entries");
        ClassicShaderManifest manifest{};
        manifest.active_preset = presets[1].name;
        manifest.aspect_mode = ClassicAspectMode::aspect_16_9;
        manifest.integer_scale_only = true;
        manifest.presets = presets;
        validate_classic_shader_manifest(manifest);
        const auto m_json = serialize_classic_shader_manifest_json(manifest);
        const auto m_parsed = parse_classic_shader_manifest_json(m_json);
        require(m_parsed.active_preset == manifest.active_preset &&
                    m_parsed.presets.size() == presets.size(),
                "ClassicShaderManifest JSON roundtrip mismatch");
        const auto frag = emit_glsl_330_fragment_shader(presets[1]);
        require(frag.find("main") != std::string::npos, "Empty/invalid GLSL 330 fragment shader emitted");

        const auto vp_4_3 = compute_present_viewport(1920, 1080, ClassicAspectMode::aspect_4_3, true);
        const auto vp_16_9 = compute_present_viewport(1920, 1080, ClassicAspectMode::aspect_16_9, true);
        require(vp_4_3.integer_scale == 4 && vp_16_9.integer_scale == 3 &&
                    vp_4_3.content_width > 0 && vp_16_9.content_height > 0,
                "compute_present_viewport integer scaling invariant failed");

        auto bad_preset = presets[0];
        bad_preset.scanline_strength = 2.5f;
        expect_invalid([&] { validate_classic_shader_preset(bad_preset); },
                       "Out-of-range shader scanline_strength 2.5f accepted");
        expect_invalid([&] { validate_external_shader_path("../hack.glsl"); },
                       "Traversal external shader path accepted");
    }

    // 4. ClassicAudioMixer cue catalog, mute/headless determinism & WAV/manifest bounds.
    {
        const auto& cues = all_classic_audio_cues();
        require(cues.size() == kClassicAudioCueCount, "Audio cue table count mismatch");
        for (const auto cue : cues) {
            const auto id = classic_audio_cue_id(cue);
            const auto parsed = parse_classic_audio_cue(id);
            require(!id.empty() && parsed && *parsed == cue, "Audio cue roundtrip mismatch");
        }

        ClassicAudioConfig cfg{};
        cfg.sample_rate = 44100u;
        cfg.headless_silent = true;
        auto mix_a = std::make_unique<ClassicAudioMixer>(cfg);
        auto mix_b = std::make_unique<ClassicAudioMixer>(cfg);
        mix_a->play_bgm(ClassicAudioCue::home_possession_bgm, 0u);
        mix_b->play_bgm(ClassicAudioCue::home_possession_bgm, 0u);
        mix_a->play_sfx(ClassicAudioCue::menu_confirm, 0.0f, 1.0f);
        mix_b->play_sfx(ClassicAudioCue::menu_confirm, 0.0f, 1.0f);
        const auto pcm_a = mix_a->render_frames(128u);
        const auto pcm_b = mix_b->render_frames(128u);
        require(pcm_a == pcm_b && pcm_a.size() == 256u &&
                    std::all_of(pcm_a.begin(), pcm_a.end(), [](std::int16_t s) { return s == 0; }),
                "Headless ClassicAudioMixer output was non-zero or non-deterministic");

        mix_a->set_master_volume(0.5f);
        expect_invalid([&] { mix_a->set_master_volume(-0.1f); }, "Negative master_volume accepted");
        expect_invalid([&] { mix_a->set_sfx_volume(1.5f); }, "Over-unity sfx_volume accepted");
        require(mix_a->master_volume() == 0.5f, "Rejected set_master_volume mutated active volume");
        expect_invalid([&] { (void)decode_wav_bytes({0x52u, 0x49u, 0x46u, 0x46u}); },
                       "Truncated WAV header accepted");
        expect_invalid([&] {
            (void)resolve_safe_pack_relative_path(std::filesystem::path("mod_root"), "../etc/passwd");
        }, "Traversal path accepted by resolve_safe_pack_relative_path");
    }

    // 5. Trilingual localization & Arabic RTL BiDi number-isolator edge invariants.
    {
        const auto en_rtl = classic_rtl_layout(ClassicLanguage::english);
        const auto ar_rtl = classic_rtl_layout(ClassicLanguage::arabic);
        const auto ja_rtl = classic_rtl_layout(ClassicLanguage::japanese);
        require(!en_rtl.right_to_left && !ja_rtl.right_to_left && ar_rtl.right_to_left &&
                    ar_rtl.menu_cursor_side == ClassicUiSide::right &&
                    ar_rtl.advance_indicator_side == ClassicUiSide::left &&
                    ar_rtl.jersey_number_side == ClassicUiSide::right,
                "ClassicRtlLayout mirror invariants failed");

        require(reorder_bidi_visual_line_utf8("", true).empty() &&
                    reorder_bidi_visual_line_utf8("", false).empty(),
                "Empty BiDi reordering failed");
        const auto ar_line = reorder_bidi_visual_line_utf8(u8"المرحلة S34/34 النتيجة 2:1", true);
        require(ar_line.find("S34/34") != std::string::npos && ar_line.find("2:1") != std::string::npos,
                "Arabic RTL BiDi reordering broke embedded LTR S34/34 or 2:1 tokens");

        const auto pages = paginate_dialogue_text(
            u8"هذه رسالة طويلة جدا باللغة العربية لاختبار تقسيم الصفحات بدقة مع الرقم 1234",
            ClassicLanguage::arabic,
            ClassicDialogueLayoutConfig{24u, 3u, false});
        require(!pages.empty(), "paginate_dialogue_text returned zero pages");
        for (const auto& page : pages) {
            require(page.lines.size() <= 3u, "paginate_dialogue_text exceeded max_lines_per_page");
            for (const auto& line : page.lines) {
                require(line.display_columns <= 24u && is_valid_utf8(line.visual_text),
                        "Wrapped dialogue line exceeded column width or broke UTF-8");
            }
        }
        require(!is_valid_utf8("\xFF\xFE") && !is_valid_utf8("\xED\xA0\x80"),
                "is_valid_utf8 accepted invalid UTF-8 / UTF-16 surrogate bytes");

        for (ClassicLanguage lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
            require(!classic_score_text(std::uint8_t{2}, std::uint8_t{1}, lang).empty() &&
                        !classic_clock_text(180u, lang).empty() &&
                        !classic_replay_step_text(10u, 100u, lang).empty(),
                    "Formatted HUD text returned empty string");
        }
    }
}

void test_simultaneous_fatigue_keeper_decay_and_extra_time_pk_endurance(const EnduranceFixture& fx) {
    // 1. Simultaneous late-match fatigue, Misugi 44d, 3 halftime subs & zero-stamina fallbacks.
    {
        auto field_ptr = std::make_unique<FieldPhaseState>();
        auto& field = *field_ptr;
        const std::array<std::uint8_t, 11> starters{33u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 1u, 10u};
        for (unsigned slot = 0; slot < 11u; ++slot) {
            field.roster[slot] = {starters[slot], 20u, slot == 1u ? std::uint16_t{0} : std::uint16_t{25u}};
            field.roster[11u + slot] = {static_cast<std::uint8_t>(35u + slot), 20u, 120u};
        }

        // Zero-stamina player: weakened energy & defense special-move fallback vs affordable move.
        const auto zero_e = calculate_energy(EnergyInput{0u, 60u, 1u, 0u, 0u, 4u, false, false});
        require(zero_e.stamina == 0u && zero_e.weakened,
                "Zero-stamina calculate_energy did not clamp stamina and flag weakened");
        require(!can_select_defense_move(0u, 60u, 4u) && can_select_defense_move(0u, 0u, 0u),
                "can_select_defense_move did not reject unaffordable move and allow ordinary 0-cost fallback");

        auto bench_ptr = std::make_unique<ClassicBenchState>();
        auto& bench = *bench_ptr;
        bench.campaign = 2u;
        const std::array<std::uint8_t, 10> bench_types{15u, 16u, 17u, 18u, 19u, 20u, 21u, 32u, 34u, 29u};
        for (std::size_t b = 0; b < 10u; ++b) {
            bench.slots[b] = ClassicBenchEntry{bench_types[b], 20u, 400u};
        }
        bench = initialize_classic_bench_stamina(
            bench, 1u, fx.match_content.data->field_players, fx.match_content.data->goalkeepers,
            *fx.match_content.data->world_step);
        require(bench.slots[kClassicMisugiBenchIndex].stamina == 0u,
                "Misugi 44d did not zero bench stamina under simultaneous late-match fatigue");

        // Perform 3 halftime subs (fresh outfield, fresh GK, and 0-stamina Misugi), then apply ruleset halftime recovery.
        auto sub1 = substitute_classic_bench_player(field, bench, 1u, 0u);
        auto sub2 = substitute_classic_bench_player(sub1.field, sub1.bench, 0u, 8u);
        auto sub3 = substitute_classic_bench_player(sub2.field, sub2.bench, 5u, kClassicMisugiBenchIndex);
        require(sub3.bench.substitutions_used == 3u && sub3.field.roster[5].type == 32u &&
                    sub3.field.roster[5].stamina == 0u,
                "Simultaneous 3-sub fatigue state mismatch");

        const auto orig = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::original);
        const auto story = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::story);
        const auto hard = ClassicLogicRuleset::from_preset(ClassicDifficultyPreset::hard);
        const auto rec_orig = orig.compute_halftime_recovery_amount(400u, false, 1u);
        const auto rec_story = story.compute_halftime_recovery_amount(400u, false, 1u);
        const auto rec_hard = hard.compute_halftime_recovery_amount(400u, false, 1u);
        require(rec_story >= rec_orig && rec_orig >= rec_hard,
                "Halftime recovery preset ordering story >= original >= hard failed");

        require(apply_classic_post_match_misugi_fatigue(sub3.field.roster, sub3.bench, 0u) == 1u,
                "Zero-stamina active Misugi did not keep post-match fatigue flag 1");
    }

    // 2. Simultaneous keeper punch/stun/deflection & recovery decay across back-to-back shots.
    {
        const std::array<std::uint8_t, 4> gk_thresholds{200u, 150u, 80u, 0u};
        const std::array<std::uint8_t, 8> punch_tbl{4u, 6u, 8u, 10u, 12u, 14u, 16u, 18u};
        const DefenderRollInput base_gk_roll{120u, 10u, 10u, 16u, 0u, false, true, 0u, 11u, 0u};

        // First shot on rested keeper -> second shot with elevated punch timer/penalty increases state_adjustment.
        const auto rested_gk = calculate_goalkeeper(
            GoalkeeperInput{160u, base_gk_roll, 128u, 0u, 12u, 0u, gk_thresholds});
        const auto punch_state = update_keeper_state(
            KeeperStateInput{0u, 0u, 0u, 1u, 5u, true, true});
        const auto battered_gk = calculate_goalkeeper(
            GoalkeeperInput{160u, base_gk_roll, 128u, punch_state.timer, 12u, punch_state.penalty, gk_thresholds});
        require(punch_state.timer > 0u && punch_state.penalty > 0u &&
                    battered_gk.state_adjustment >= rested_gk.state_adjustment &&
                    battered_gk.score >= rested_gk.score,
                "Keeper punch timer/penalty did not degrade defense on back-to-back shot");

        // Back-to-back action-0 continuation: shot 1 punched (sets timer/penalty), shot 2 scores (resets stun/penalty).
        DefenderRollInput strong_gk_roll = base_gk_roll;
        strong_gk_roll.base = 300u;
        strong_gk_roll.offset = 200u;
        const auto cont_punch = resolve_action0_shot_continuation(Action0ShotContinuationInput{
            0u, 1u, 0u, false, 0u, 60u, 2u,
            GoalkeeperInput{60u, strong_gk_roll, 128u, 0u, 12u, 0u, gk_thresholds},
            ShotOutcomeInput{3u, 0u, 36u, 0u, 2u, 1u, 5u, 5u, 1u,
                             0u, 0u, 0u, 0u, 1u, 1u, 9u, 180u, 124u, 0u, 1u, 0u, punch_tbl}});
        require(cont_punch.route == ShotContinuationRoute::keeper_attempt && cont_punch.outcome &&
                    cont_punch.outcome->event == ShotEvent::keeper_punch &&
                    cont_punch.outcome->keeper_timer > 0u && cont_punch.outcome->keeper_penalty > 0u,
                "Action-0 punch continuation failed to accumulate keeper timer/penalty");

        const auto cont_goal = resolve_action0_shot_continuation(Action0ShotContinuationInput{
            0u, 1u, 0u, false, 0u, 180u, 2u,
            GoalkeeperInput{180u, base_gk_roll, 128u, cont_punch.outcome->keeper_timer, 12u,
                            cont_punch.outcome->keeper_penalty, gk_thresholds},
            ShotOutcomeInput{2u, 0u, 36u, 0u, 2u, 1u, 5u, 5u, 1u,
                             cont_punch.outcome->keeper_timer, cont_punch.outcome->keeper_penalty,
                             cont_punch.outcome->keeper_penalty_duration, 3u, 1u, 1u, 9u,
                             180u, 124u, 0u, 1u, 0u, punch_tbl}});
        require(cont_goal.route == ShotContinuationRoute::keeper_attempt && cont_goal.outcome &&
                    cont_goal.outcome->event == ShotEvent::goal &&
                    cont_goal.outcome->keeper_timer == 0u && cont_goal.outcome->keeper_penalty == 0u &&
                    cont_goal.outcome->keeper_stun == 0u,
                "Back-to-back follow-up shot against battered keeper did not score and reset stun");

        // Multi-tick keeper recovery decays stun and penalty duration toward 0 cleanly.
        KeeperRecoverySnapshot snap{};
        snap.keepers[1] = KeeperRecoveryState{
            punch_state.timer, 8u, punch_state.penalty, 6u};
        for (unsigned step = 0; step < 12u; ++step) {
            snap = advance_keeper_recovery(snap, 2u);
        }
        require(snap.keepers[1].stun == 0u && snap.keepers[1].penalty == 0u,
                "Keeper recovery did not decay stun and penalty to zero");

        // Direct goal-area keeper challenge vs standard goalkeeper calculation remains bounded & rejects 0 variation.
        const auto direct_gk = calculate_direct_keeper_challenge(
            GoalkeeperInput{160u, base_gk_roll, 128u, 0u, 12u, 0u, gk_thresholds});
        require(direct_gk.result_code <= 4u && direct_gk.score >= direct_gk.ratio,
                "Direct keeper challenge score/result out of bounds");
        expect_invalid([&] {
            DefenderRollInput bad_roll = base_gk_roll;
            bad_roll.range = 0u;
            (void)calculate_goalkeeper(GoalkeeperInput{160u, bad_roll, 128u, 0u, 12u, 0u, gk_thresholds});
        }, "Zero keeper variation range accepted");
    }

    // 3. Extra-Time 1/2 -> sudden-death PK tie-breaker -> Stage 33 completion & preset determinism.
    {
        auto stage_mc = std::make_unique<MatchContent>(fx.match_content);
        stage_mc->data = select_classic_fixture_content(*fx.match_content.data, 33u);

        auto et1_rt = make_period_end_runtime(33u, 2u, 2u);
        auto et2_step = step_period_boundary(*et1_rt, ClassicMatchPeriod::extra_first_half, 33u, *stage_mc);
        require(et2_step->session.phase == FieldSessionPhase::goal_kickoff_pending,
                "Tied ET1 did not advance cleanly to ET2 goal_kickoff_pending");

        auto et2_end_rt = make_period_end_runtime(33u, 2u, 2u);
        auto pk_step = step_period_boundary(*et2_end_rt, ClassicMatchPeriod::extra_second_half, 33u, *stage_mc);
        require(pk_step->session.phase == FieldSessionPhase::penalty_shootout_pending,
                "Tied ET2 on stage 33 did not enter penalty_shootout_pending");

        // 5-round 5-5 draw + 6th-round sudden-death home victory (6-5).
        auto pk = start_classic_penalty_session(
            ClassicPenaltyOrder{}, select_classic_penalty_first_kicker_side(0x00u));
        for (unsigned round = 0; round < 5u; ++round) {
            pk = apply_classic_penalty_kick_outcome(
                pk, ClassicPenaltyDirection::left, ClassicPenaltyDirection::right, true);
            pk = apply_classic_penalty_kick_outcome(
                pk, ClassicPenaltyDirection::right, ClassicPenaltyDirection::left, true);
            require(!pk.tally.complete, "PK ended prematurely while tied 1..5");
        }
        pk = apply_classic_penalty_kick_outcome(
            pk, ClassicPenaltyDirection::center, ClassicPenaltyDirection::left, true);
        pk = apply_classic_penalty_kick_outcome(
            pk, ClassicPenaltyDirection::left, ClassicPenaltyDirection::left, false);
        require(pk.tally.complete && pk.tally.home_scored == 6u && pk.tally.away_scored == 5u &&
                    pk.tally.winner == ClassicMatchOutcome::home_win,
                "Sudden-death round-6 PK outcome mismatch");

        const auto pk_done = finish_classic_penalty_session(
            pk_step->session, ClassicMatchPeriod::extra_second_half, pk);
        require(pk_done.state.phase == FieldSessionPhase::match_result_pending &&
                    pk_done.result_route == ClassicResultRoute::home_win_scene,
                "finish_classic_penalty_session did not transition to home_win_scene");

        // Roundtrip CMJSESSION/CMJMATCH and verify Stage 33 completion across all difficulty presets.
        auto final_rt = std::make_unique<MatchRuntimeState>(*et2_end_rt);
        final_rt->session = pk_done.state;
        const auto rt_reload = roundtrip_runtime(*final_rt, 34u);
        require(serialize_runtime(*rt_reload, 34u) == serialize_runtime(*final_rt, 34u),
                "Stage 33 sudden-death PK match save roundtrip drifted");

        ClassicCampaignState camp{};
        camp.current_stage = 33u;
        for (unsigned t = 1u; t <= 34u; ++t) {
            camp.player_levels[t] = 20u;
        }
        const auto adv = apply_classic_campaign_match_outcome(
            camp,
            final_rt->session.current.field.roster,
            *final_rt->session.experience,
            pk_done.result_route,
            *stage_mc->data->experience,
            fx.level_curve);
        require(adv.state.completed && adv.campaign_finished && adv.state.current_stage == 33u,
                "Stage 33 sudden-death PK win did not complete campaign");
    }
}

void run_all_checks() {
    auto fx = std::make_unique<EnduranceFixture>();
    std::vector<std::string> run_a_trace;
    std::vector<std::string> run_b_trace;
    const auto final_a = run_single_campaign_sweep(*fx, run_a_trace);
    const auto final_b = run_single_campaign_sweep(*fx, run_b_trace);
    require(final_a == final_b && run_a_trace == run_b_trace,
            "Multi-run 34-stage endurance replay drifted across identical runs");
    test_fuzz_match_save_and_phase_session_invariants();
    test_fuzz_campaign_and_original_password_atomicity();
    test_multistage_special_move_guts_and_power_invariants(*fx);
    test_general_keeper_outcome_and_recovery_invariants();
    test_period_tactics_substitutions_and_invalid_clock_atomicity(*fx);
    test_all34_xp_levelup_boundaries_and_campaign_unlock_continuity(*fx);
    test_mixed_state_binary_snapshots_and_slots_corruption_atomicity(*fx);
    test_consecutive_multimatch_campaign_replay_and_difficulty_endurance(*fx);
    test_set_piece_restarts_pass_distance_and_boundary_atomicity();
    test_field_duel_exhaustion_and_custom_ruleset_scaling_invariants();
    test_rival_ai_field_area_decision_determinism(*fx);
    test_rival_ai_invalid_bounds_and_session_atomicity(*fx);
    test_multistep_runtime_modes_and_match_client_rollback(*fx);
    test_story_trigger_and_script_vm_determinism_and_bounds();
    test_mod_manifest_palette_shader_audio_and_localization_invariants();
    test_simultaneous_fatigue_keeper_decay_and_extra_time_pk_endurance(*fx);
}

} // namespace

int main() try {
    run_all_checks();
    std::cout << "PASS classic_endurance_stress 34-stage campaign, period/PK, save roundtrip, and determinism checks\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << "FAIL classic_endurance_stress: " << error.what() << '\n';
    return 1;
}
