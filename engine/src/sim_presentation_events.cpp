#include "captain/sim_presentation_events.hpp"
#include "captain/boss_moment_bindings.hpp"
#include "captain/memory_arena.hpp"
#include "captain/presentation_ecs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace captain {

namespace {

float clamp01(float value) noexcept {
    if (value < 0.0f) {
        return 0.0f;
    }
    if (value > 1.0f) {
        return 1.0f;
    }
    return value;
}

float clamp_intensity(float value) noexcept {
    if (value < 0.1f) {
        return 0.1f;
    }
    if (value > 2.0f) {
        return 2.0f;
    }
    return value;
}

SimTeamSide team_side_from_actor(std::uint8_t actor_id) noexcept {
    if (actor_id >= 1u && actor_id <= 11u) {
        return SimTeamSide::home;
    }
    if (actor_id >= 12u && actor_id <= 22u) {
        return SimTeamSide::away;
    }
    return SimTeamSide::unknown;
}

void extract_ball_canvas_and_velocity(
    const MatchRuntimeState& state,
    float prev_x,
    float prev_y,
    bool has_prev,
    float& out_canvas_x,
    float& out_canvas_y,
    float& out_vel_x,
    float& out_vel_y) noexcept {
    const FieldPhaseState& field = state.session.current.field;
    out_canvas_x = static_cast<float>(field.ball_x);
    out_canvas_y = static_cast<float>(field.ball_y);
    out_vel_x = 0.0f;
    out_vel_y = 0.0f;

    if (state.pass_trajectory.has_value() && state.pass_stage >= MatchPassStage::flight_ready) {
        out_canvas_x = static_cast<float>(state.pass_trajectory->x) / 256.0f;
        out_canvas_y = static_cast<float>(state.pass_trajectory->y) / 256.0f;
        out_vel_x = static_cast<float>(static_cast<std::int16_t>(state.pass_trajectory->vx)) / 256.0f;
        out_vel_y = static_cast<float>(static_cast<std::int16_t>(state.pass_trajectory->vy)) / 256.0f;
        return;
    }

    if (state.session.ball_trajectory.has_value()) {
        const BallTrajectoryContext& traj = *state.session.ball_trajectory;
        if (traj.x != 0u || traj.y != 0u) {
            out_canvas_x = static_cast<float>(traj.x) / 256.0f;
            out_canvas_y = static_cast<float>(traj.y) / 256.0f;
        }
        out_vel_x = static_cast<float>(static_cast<std::int16_t>(traj.vx)) / 256.0f;
        out_vel_y = static_cast<float>(static_cast<std::int16_t>(traj.vy)) / 256.0f;
        return;
    }

    if (has_prev) {
        out_vel_x = out_canvas_x - prev_x;
        out_vel_y = out_canvas_y - prev_y;
    }
}

bool is_period_whistle_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
        case FieldSessionPhase::period_end:
        case FieldSessionPhase::match_result_pending:
        case FieldSessionPhase::observed_period_display:
        case FieldSessionPhase::observed_period_dispatch:
        case FieldSessionPhase::keeper_area_contact_period_end:
        case FieldSessionPhase::keeper_area_prefix_period_end:
        case FieldSessionPhase::area_pass_nonterminal_period_end:
        case FieldSessionPhase::area_pass_terminal_period_end:
        case FieldSessionPhase::area_pass_capture_period_end:
        case FieldSessionPhase::area_pass_blocked_period_end:
        case FieldSessionPhase::shot_pass_period_end:
        case FieldSessionPhase::area_action4_period_end:
        case FieldSessionPhase::area_action4_restart_period_end:
            return true;
        default:
            return false;
    }
}

bool is_goal_scored_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
        case FieldSessionPhase::goal_celebration_pending:
        case FieldSessionPhase::area_action4_keeper_result0_goal:
        case FieldSessionPhase::sampled_opponent_goal_scored:
        case FieldSessionPhase::sampled_player19_return_goal_scored:
        case FieldSessionPhase::sampled_score24_goal_scored:
        case FieldSessionPhase::ordinary_return_goal_area_goal_scored:
        case FieldSessionPhase::player3_area_goal_scored:
            return true;
        default:
            return false;
    }
}

bool is_pk_launch_phase(FieldSessionPhase phase) noexcept {
    return phase == FieldSessionPhase::penalty_shootout_pending;
}

bool is_shot_launch_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
        case FieldSessionPhase::attack_prepared:
        case FieldSessionPhase::selected_attack_presentation:
        case FieldSessionPhase::shot_approach_ready:
        case FieldSessionPhase::shot_flight_pending:
        case FieldSessionPhase::sampled_opponent_shot_prepared:
        case FieldSessionPhase::sampled_opponent_shot_presented:
        case FieldSessionPhase::sampled_player19_return_shot_prepared:
        case FieldSessionPhase::sampled_player19_return_shot_presented:
        case FieldSessionPhase::sampled_score23_shot_prepared:
        case FieldSessionPhase::sampled_score23_shot_presented:
        case FieldSessionPhase::ordinary_return_shot_prepared:
        case FieldSessionPhase::ordinary_return_shot_flight_ready:
        case FieldSessionPhase::ordinary_return_goal_area_shot_prepared:
        case FieldSessionPhase::player6_area_shot_prepared:
        case FieldSessionPhase::player8_area_shot_prepared:
        case FieldSessionPhase::player4_area_shot_prepared:
        case FieldSessionPhase::player3_area_shot_prepared:
        case FieldSessionPhase::restart_attack_prepare:
        case FieldSessionPhase::route1_shot_presentation_pending:
            return true;
        default:
            return false;
    }
}

bool is_keeper_save_or_deflect_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
        case FieldSessionPhase::keeper_decided:
        case FieldSessionPhase::keeper_possession:
        case FieldSessionPhase::keeper_punch_recovery:
        case FieldSessionPhase::stunned_keeper_decided:
        case FieldSessionPhase::direct_keeper_prepared:
        case FieldSessionPhase::direct_keeper_compared:
        case FieldSessionPhase::direct_keeper_possession:
        case FieldSessionPhase::direct_keeper_outlet_chosen:
        case FieldSessionPhase::area_action4_keeper_compared:
        case FieldSessionPhase::area_action4_keeper_result1_recovery:
        case FieldSessionPhase::sampled_keeper_result4_restart:
        case FieldSessionPhase::sampled_shot_keeper_compared:
        case FieldSessionPhase::sampled_player19_return_keeper_compared:
        case FieldSessionPhase::sampled_score23_keeper_compared:
        case FieldSessionPhase::ordinary_return_goal_area_keeper_compared:
        case FieldSessionPhase::player8_area_keeper_compared:
        case FieldSessionPhase::player4_area_keeper_compared:
        case FieldSessionPhase::player3_area_keeper_decided:
        case FieldSessionPhase::keeper_event_contact_resolved:
        case FieldSessionPhase::restart_wall_result_ready:
        case FieldSessionPhase::restart_shot_loose_entry:
        case FieldSessionPhase::shot_loose_recovery:
            return true;
        default:
            return false;
    }
}

bool is_tackle_duel_impact_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
        case FieldSessionPhase::field_contact_compared:
        case FieldSessionPhase::field_contact_result:
        case FieldSessionPhase::keeper_area_defender_compared:
        case FieldSessionPhase::area_pass_defender_compared:
        case FieldSessionPhase::area_pass_defender_captured:
        case FieldSessionPhase::shot_pass_defender_compared:
        case FieldSessionPhase::ordinary_pass_defender_compared:
        case FieldSessionPhase::ordinary_return_shot_defender_compared:
        case FieldSessionPhase::ordinary_return_shot_flight_defender_compared:
        case FieldSessionPhase::third_return_defender_compared:
        case FieldSessionPhase::third_return_defender_result:
        case FieldSessionPhase::player7_shot_defender_compared:
        case FieldSessionPhase::player2_opponent_pass_defender_compared:
        case FieldSessionPhase::player3_area_contact_compared:
        case FieldSessionPhase::restart_contact_compared:
        case FieldSessionPhase::restart_contact_result:
        case FieldSessionPhase::restart_goal_foul_compared:
        case FieldSessionPhase::keeper_event_contact_compared:
        case FieldSessionPhase::flight_contact_result:
        case FieldSessionPhase::sampled_opponent_contact_presented:
        case FieldSessionPhase::sampled_field_contact_presentation:
        case FieldSessionPhase::sampled_mixed_defender_compared:
        case FieldSessionPhase::sampled_home_shot_defender_resolved:
        case FieldSessionPhase::sampled_player3_defender_compared:
        case FieldSessionPhase::sampled_score23_defender_compared:
        case FieldSessionPhase::sampled_score24_dribble_compared:
        case FieldSessionPhase::sampled_score25_first_defender_compared:
        case FieldSessionPhase::sampled_score25_second_defender_compared:
        case FieldSessionPhase::sampled_score25_third_defender_compared:
            return true;
        default:
            return false;
    }
}

bool is_ball_kick_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
        case FieldSessionPhase::ball_advance_ready:
        case FieldSessionPhase::area_ball_advance_ready:
        case FieldSessionPhase::shot_flight_pending:
        case FieldSessionPhase::direct_keeper_outlet_flight:
        case FieldSessionPhase::restart_flight_ready:
        case FieldSessionPhase::ordinary_pass_flight_ready:
        case FieldSessionPhase::ordinary_return_shot_flight_ready:
        case FieldSessionPhase::postgoal_opponent_first_flight_ready:
        case FieldSessionPhase::postgoal_opponent_return_flight_ready:
        case FieldSessionPhase::player2_opponent_pass_flight_ready:
        case FieldSessionPhase::sampled_score23_ball_advance_ready:
        case FieldSessionPhase::sampled_score25_shot_advance:
            return true;
        default:
            return false;
    }
}

bool has_script_presentation_event(const std::vector<MatchEvent>& events) noexcept {
    for (const MatchEvent& ev : events) {
        if (ev.presentation.kind == ControlPresentationKind::script) {
            return true;
        }
    }
    return false;
}

bool has_special_move_signal(const MatchRuntimeState& state, const MatchStepResult& step_result) noexcept {
    if (state.session.special_move_context.has_value() &&
        has_special_move_context_data(*state.session.special_move_context)) {
        return true;
    }
    if (state.session.action.has_value() &&
        (state.session.action->move_flags != 0u || state.session.action->move_effect != 0u)) {
        return true;
    }
    return has_script_presentation_event(step_result.events) &&
           is_shot_launch_phase(state.session.phase);
}

} // namespace

const char* sim_presentation_event_kind_name(SimPresentationEventKind kind) noexcept {
    switch (kind) {
        case SimPresentationEventKind::ball_kick:
            return "ball_kick";
        case SimPresentationEventKind::special_shot_launch:
            return "special_shot_launch";
        case SimPresentationEventKind::goal_scored:
            return "goal_scored";
        case SimPresentationEventKind::keeper_save_or_deflect:
            return "keeper_save_or_deflect";
        case SimPresentationEventKind::tackle_duel_impact:
            return "tackle_duel_impact";
        case SimPresentationEventKind::halftime_or_fulltime_whistle:
            return "halftime_or_fulltime_whistle";
        case SimPresentationEventKind::pk_shot_launch:
            return "pk_shot_launch";
        default:
            return "ball_kick";
    }
}

bool parse_sim_presentation_event_kind(
    std::string_view name,
    SimPresentationEventKind& out_kind) noexcept {
    for (std::size_t k = 0u; k < kSimEventKindCount; ++k) {
        const auto candidate = static_cast<SimPresentationEventKind>(k);
        if (name == sim_presentation_event_kind_name(candidate)) {
            out_kind = candidate;
            return true;
        }
    }
    return false;
}

const char* sim_team_side_name(SimTeamSide side) noexcept {
    switch (side) {
        case SimTeamSide::home:
            return "home";
        case SimTeamSide::away:
            return "away";
        case SimTeamSide::unknown:
        default:
            return "unknown";
    }
}

std::uint16_t sim_event_intensity_x100(float intensity) noexcept {
    if (intensity <= 0.0f) {
        return 0u;
    }
    const float scaled = std::round(intensity * 100.0f);
    if (scaled >= 65535.0f) {
        return 65535u;
    }
    return static_cast<std::uint16_t>(scaled);
}

void SimPresentationEventBus::reset() noexcept {
    prev_ = CompactSimSnapshot{};
    last_step_events_.fill(SimPresentationEvent{});
    last_step_count_ = 0u;
    ring_.fill(SimPresentationEvent{});
    ring_head_ = 0u;
    ring_count_ = 0u;
    total_emitted_ = 0u;
    last_step_sequence_ = 0u;
    counts_by_kind_.fill(0u);
}

SimPresentationEventBus::CompactSimSnapshot SimPresentationEventBus::capture_snapshot(
    const MatchRuntimeState& state) noexcept {
    CompactSimSnapshot snap{};
    snap.valid = true;
    snap.phase = state.session.phase;
    snap.pass_stage = state.pass_stage;
    snap.ball_owner = state.session.current.field.ball_owner;

    float vx = 0.0f;
    float vy = 0.0f;
    extract_ball_canvas_and_velocity(
        state, 128.0f, 120.0f, false, snap.canvas_x, snap.canvas_y, vx, vy);

    if (state.session.score.has_value()) {
        snap.has_score = true;
        snap.left_goals = state.session.score->left_goals;
        snap.right_goals = state.session.score->right_goals;
    }
    snap.has_special_move = state.session.special_move_context.has_value() &&
                            has_special_move_context_data(*state.session.special_move_context);
    if (state.session.original_penalty.has_value()) {
        snap.has_penalty_stage = true;
        snap.penalty_stage = state.session.original_penalty->stage;
    }
    return snap;
}

void SimPresentationEventBus::push_event(const SimPresentationEvent& ev) noexcept {
    if (last_step_count_ < kMaxSimEventsPerStep) {
        last_step_events_[last_step_count_] = ev;
        ++last_step_count_;
    }

    const std::size_t write_idx = (ring_head_ + ring_count_) % kSimEventRingCapacity;
    ring_[write_idx] = ev;
    if (ring_count_ < kSimEventRingCapacity) {
        ++ring_count_;
    } else {
        ring_head_ = (ring_head_ + 1u) % kSimEventRingCapacity;
    }

    ++total_emitted_;
    const std::size_t kind_idx = static_cast<std::size_t>(ev.kind);
    if (kind_idx < kSimEventKindCount) {
        ++counts_by_kind_[kind_idx];
    }
}

std::size_t SimPresentationEventBus::detect_from_snapshots(
    const CompactSimSnapshot& prev,
    const MatchRuntimeState& current_state,
    const MatchStepResult& step_result,
    bool allow_rebirth_fx) noexcept {
    last_step_count_ = 0u;
    last_step_sequence_ = current_state.last_sequence;

    const CompactSimSnapshot next = capture_snapshot(current_state);
    if (!allow_rebirth_fx) {
        prev_ = next;
        return 0u;
    }

    float canvas_x = 128.0f;
    float canvas_y = 120.0f;
    float vel_x = 0.0f;
    float vel_y = 0.0f;
    extract_ball_canvas_and_velocity(
        current_state,
        prev.canvas_x,
        prev.canvas_y,
        prev.valid,
        canvas_x,
        canvas_y,
        vel_x,
        vel_y);

    const float norm_x = clamp01(canvas_x / kClassicPitchWidthPx);
    const float norm_y = clamp01(canvas_y / kClassicPitchHeightPx);
    const std::uint8_t base_actor = next.ball_owner;
    const SimTeamSide base_side = team_side_from_actor(base_actor);
    const std::uint16_t phase_id = static_cast<std::uint16_t>(next.phase);
    const std::uint64_t step_seq = current_state.last_sequence;

    auto make_event = [&](SimPresentationEventKind kind,
                          std::uint8_t actor_id,
                          SimTeamSide side,
                          float intensity) noexcept {
        SimPresentationEvent ev{};
        ev.kind = kind;
        ev.team_side = side;
        ev.actor_id = actor_id;
        ev.source_phase_id = phase_id;
        ev.step_sequence = step_seq;
        ev.norm_x = norm_x;
        ev.norm_y = norm_y;
        ev.canvas_x = canvas_x;
        ev.canvas_y = canvas_y;
        ev.vel_x = vel_x;
        ev.vel_y = vel_y;
        ev.intensity = clamp_intensity(intensity);
        return ev;
    };

    const bool phase_changed = !prev.valid || prev.phase != next.phase;

    // 1. Penalty shootout kick launch.
    bool emitted_pk = false;
    bool penalty_stage_launched = false;
    if (next.has_penalty_stage) {
        const bool is_launch_stage =
            next.penalty_stage == ClassicOriginalPenaltyStage::actions_selected ||
            next.penalty_stage == ClassicOriginalPenaltyStage::result_presentation;
        const bool stage_changed = !prev.has_penalty_stage || prev.penalty_stage != next.penalty_stage;
        penalty_stage_launched = is_launch_stage && stage_changed;
    }
    if (penalty_stage_launched || (phase_changed && is_pk_launch_phase(next.phase))) {
        push_event(make_event(
            SimPresentationEventKind::pk_shot_launch,
            base_actor,
            base_side,
            1.35f));
        emitted_pk = true;
    }

    // 2. Special shot launch (only if not already classified as PK launch).
    bool emitted_special_shot = false;
    const bool special_signal = has_special_move_signal(current_state, step_result);
    if (!emitted_pk && special_signal &&
        ((phase_changed && is_shot_launch_phase(next.phase)) ||
         (!prev.has_special_move && next.has_special_move && is_shot_launch_phase(next.phase)))) {
        const float speed = std::sqrt(vel_x * vel_x + vel_y * vel_y);
        push_event(make_event(
            SimPresentationEventKind::special_shot_launch,
            base_actor,
            base_side,
            std::max(1.25f, 1.0f + speed * 0.15f)));
        emitted_special_shot = true;
    }

    // 3. Goal scored (scoreboard increment or goal celebration phase entry).
    const bool left_scored =
        prev.has_score && next.has_score && next.left_goals > prev.left_goals;
    const bool right_scored =
        prev.has_score && next.has_score && next.right_goals > prev.right_goals;
    const bool goal_phase_entered = phase_changed && is_goal_scored_phase(next.phase);
    if (left_scored || right_scored || goal_phase_entered) {
        SimTeamSide scorer_side = base_side;
        if (left_scored && !right_scored) {
            scorer_side = SimTeamSide::home;
        } else if (right_scored && !left_scored) {
            scorer_side = SimTeamSide::away;
        }
        push_event(make_event(
            SimPresentationEventKind::goal_scored,
            base_actor,
            scorer_side,
            1.8f));
    }

    // 4. Keeper save or deflect.
    if (phase_changed && is_keeper_save_or_deflect_phase(next.phase)) {
        std::uint8_t keeper_actor = base_actor;
        if (keeper_actor == 0u && current_state.session.pending.has_value()) {
            keeper_actor = current_state.session.pending->defender_id;
        }
        push_event(make_event(
            SimPresentationEventKind::keeper_save_or_deflect,
            keeper_actor,
            team_side_from_actor(keeper_actor),
            1.30f));
    }

    // 5. Tackle / duel impact (contact comparison or pass interception).
    const bool pass_intercepted =
        step_result.pass_outcome.has_value() &&
        step_result.pass_outcome->kind == PassOutcomeKind::intercepted;
    if (pass_intercepted || (phase_changed && is_tackle_duel_impact_phase(next.phase))) {
        std::uint8_t duel_actor = base_actor;
        SimTeamSide duel_side = base_side;
        if (pass_intercepted) {
            duel_actor = static_cast<std::uint8_t>(
                std::min<unsigned>(step_result.pass_outcome->player_number, 255u));
            duel_side = step_result.pass_outcome->home_team ? SimTeamSide::home : SimTeamSide::away;
        } else if (current_state.session.pending.has_value() &&
                   current_state.session.pending->defender_id != 0u) {
            duel_actor = current_state.session.pending->defender_id;
            duel_side = team_side_from_actor(duel_actor);
        }
        push_event(make_event(
            SimPresentationEventKind::tackle_duel_impact,
            duel_actor,
            duel_side,
            1.15f));
    }

    // 6. Ball kick (pass launch, kick phase entry, or pass reception, excluding special/PK shot duplicates).
    const bool pass_launched =
        next.pass_stage >= MatchPassStage::flight_ready &&
        (!prev.valid || prev.pass_stage < MatchPassStage::flight_ready);
    const bool pass_received =
        step_result.pass_outcome.has_value() &&
        step_result.pass_outcome->kind == PassOutcomeKind::received;
    const bool ordinary_kick_phase =
        !emitted_special_shot && !emitted_pk && phase_changed && is_ball_kick_phase(next.phase);
    if (pass_launched || pass_received || ordinary_kick_phase) {
        std::uint8_t kick_actor = base_actor;
        SimTeamSide kick_side = base_side;
        if (pass_received) {
            kick_actor = static_cast<std::uint8_t>(
                std::min<unsigned>(step_result.pass_outcome->player_number, 255u));
            kick_side = step_result.pass_outcome->home_team ? SimTeamSide::home : SimTeamSide::away;
        }
        const float speed = std::sqrt(vel_x * vel_x + vel_y * vel_y);
        push_event(make_event(
            SimPresentationEventKind::ball_kick,
            kick_actor,
            kick_side,
            std::max(0.75f, 0.75f + speed * 0.12f)));
    }

    // 7. Halftime or full-time whistle.
    if (step_result.period_resolution.has_value() ||
        (phase_changed && is_period_whistle_phase(next.phase))) {
        push_event(make_event(
            SimPresentationEventKind::halftime_or_fulltime_whistle,
            base_actor,
            base_side,
            1.40f));
    }

    prev_ = next;
    return last_step_count_;
}

std::size_t SimPresentationEventBus::observe_step(
    const MatchRuntimeState& current_state,
    const MatchStepResult& step_result,
    bool allow_rebirth_fx) noexcept {
    return detect_from_snapshots(prev_, current_state, step_result, allow_rebirth_fx);
}

std::size_t SimPresentationEventBus::observe_transition(
    const MatchRuntimeState& prev_state,
    const MatchRuntimeState& current_state,
    const MatchStepResult& step_result,
    bool allow_rebirth_fx) noexcept {
    const CompactSimSnapshot explicit_prev = capture_snapshot(prev_state);
    return detect_from_snapshots(explicit_prev, current_state, step_result, allow_rebirth_fx);
}

std::size_t SimPresentationEventBus::copy_recent_events(
    SimPresentationEvent* out_events,
    std::size_t max_count) const noexcept {
    if (!out_events || max_count == 0u || ring_count_ == 0u) {
        return 0u;
    }
    const std::size_t count = std::min(max_count, ring_count_);
    const std::size_t start_offset = ring_count_ - count;
    for (std::size_t i = 0u; i < count; ++i) {
        const std::size_t idx = (ring_head_ + start_offset + i) % kSimEventRingCapacity;
        out_events[i] = ring_[idx];
    }
    return count;
}

SimPresentationEventSummary SimPresentationEventBus::summary() const noexcept {
    SimPresentationEventSummary out{};
    out.total_emitted = total_emitted_;
    out.last_step_sequence = last_step_sequence_;
    out.last_step_count = static_cast<std::uint32_t>(last_step_count_);
    out.counts_by_kind = counts_by_kind_;
    const std::size_t copied = copy_recent_events(out.recent.data(), kSimRecentSummaryCapacity);
    out.recent_count = static_cast<std::uint32_t>(copied);
    return out;
}

bool is_major_sim_presentation_event(SimPresentationEventKind kind) noexcept {
    switch (kind) {
        case SimPresentationEventKind::special_shot_launch:
        case SimPresentationEventKind::goal_scored:
        case SimPresentationEventKind::keeper_save_or_deflect:
        case SimPresentationEventKind::halftime_or_fulltime_whistle:
        case SimPresentationEventKind::pk_shot_launch:
            return true;
        case SimPresentationEventKind::ball_kick:
        case SimPresentationEventKind::tackle_duel_impact:
        default:
            return false;
    }
}

void MatchReplayFxRecorder::reset() noexcept {
    ring_.fill(ReplayFxKeyframe{});
    ring_head_ = 0u;
    ring_count_ = 0u;
    total_recorded_ = 0u;
    initialized_ = false;
    prev_weather_kind_id_ = 0u;
    prev_custom_glsl_active_ = false;
    prev_custom_glsl_revision_ = 0u;
    prev_hd2d_preset_id_ = 0u;
    prev_hd2d_preset_custom_ = false;
    prev_hd2d_pitch_tilt_deg_ = 0.0f;
    prev_hd2d_dof_strength_ = 0.0f;
    prev_hd2d_ground_shadow_strength_ = 0.0f;
    prev_hd2d_shadow_softness_q10k_ = 0u;
    prev_hd2d_ambient_contrast_q10k_ = 10000u;
    prev_sprite_rim_intensity_q10k_ = 0u;
    prev_sprite_rim_thickness_q100_ = 150u;
    prev_sprite_rim_angle_cdeg_ = 4500u;
    prev_hd2d_focal_y_q10k_ = 5000u;
    prev_hd2d_focal_band_q10k_ = 10000u;
    prev_bloom_threshold_q10k_ = 7800u;
    prev_bloom_knee_q10k_ = 1500u;
    prev_vignette_strength_q10k_ = 0u;
    prev_shadow_tint_r_q10k_ = 10000u;
    prev_shadow_tint_g_q10k_ = 10000u;
    prev_shadow_tint_b_q10k_ = 10000u;
    prev_color_saturation_q10k_ = 10000u;
    prev_color_contrast_q10k_ = 10000u;
    prev_sky_horizon_mix_q10k_ = 0u;
    prev_sun_shaft_intensity_q10k_ = 0u;
    prev_sun_azimuth_cdeg_ = 4500u;
    prev_weather_sheen_q10k_ = 0u;
}

bool MatchReplayFxRecorder::record_if_triggered(
    const ReplayFxObserveInputs& inputs,
    bool allow_rebirth_fx,
    const RenderDofBloomSpec* opt_dof_bloom,
    const RenderColorGradeSpec* opt_color_grade,
    const RenderAtmosphereSpec* opt_atmosphere) noexcept {
    if (!allow_rebirth_fx) {
        return false;
    }

    const float safe_tilt = std::isfinite(inputs.hd2d_pitch_tilt_deg)
        ? std::clamp(inputs.hd2d_pitch_tilt_deg, kHd2dMinPitchTiltDeg, kHd2dMaxPitchTiltDeg)
        : 0.0f;
    const float safe_dof = std::isfinite(inputs.hd2d_dof_strength)
        ? std::clamp(inputs.hd2d_dof_strength, kHd2dMinDofStrength, kHd2dMaxDofStrength)
        : 0.0f;
    const float safe_shadow = std::isfinite(inputs.hd2d_ground_shadow_strength)
        ? std::clamp(inputs.hd2d_ground_shadow_strength, kHd2dMinGroundShadowStrength, kHd2dMaxGroundShadowStrength)
        : 0.0f;
    const std::uint16_t safe_soft_q10k = std::min<std::uint16_t>(inputs.hd2d_shadow_softness_q10k, 10000u);
    const std::uint16_t safe_contrast_q10k = std::clamp<std::uint16_t>(
        inputs.hd2d_ambient_contrast_q10k == 0u ? 10000u : inputs.hd2d_ambient_contrast_q10k,
        5000u,
        15000u);
    const std::uint16_t safe_rim_int_q10k = std::min<std::uint16_t>(inputs.sprite_rim_intensity_q10k, 10000u);
    const std::uint16_t safe_rim_thick_q100 = std::clamp<std::uint16_t>(
        inputs.sprite_rim_thickness_q100 == 0u ? 150u : inputs.sprite_rim_thickness_q100,
        50u,
        400u);
    const std::uint16_t safe_rim_ang_cdeg =
        static_cast<std::uint16_t>(inputs.sprite_rim_angle_cdeg % 36000u);
    const RenderDofBloomSpec clean_db = (opt_dof_bloom != nullptr)
        ? sanitize_render_dof_bloom(*opt_dof_bloom)
        : RenderDofBloomSpec{};
    const std::uint16_t safe_focal_y_q10k =
        encode_replay_fx_q10k(clean_db.focal_y, kHd2dMinFocalY, kHd2dMaxFocalY);
    const std::uint16_t safe_focal_band_q10k =
        encode_replay_fx_q10k(clean_db.focal_band, kHd2dMinFocalBand, kHd2dMaxFocalBand);
    const std::uint16_t safe_bloom_thresh_q10k = encode_replay_fx_q10k(
        clean_db.bloom_threshold, kHd2dMinBloomThreshold, kHd2dMaxBloomThreshold);
    const std::uint16_t safe_bloom_knee_q10k =
        encode_replay_fx_q10k(clean_db.bloom_knee, kHd2dMinBloomKnee, kHd2dMaxBloomKnee);
    const RenderColorGradeSpec clean_cg = (opt_color_grade != nullptr)
        ? sanitize_render_color_grade(*opt_color_grade)
        : RenderColorGradeSpec{};
    const std::uint16_t safe_vig_q10k = encode_replay_fx_q10k(
        clean_cg.vignette_strength, kHd2dMinColorGradeVignette, kHd2dMaxColorGradeVignette);
    const std::uint16_t safe_tint_r_q10k =
        encode_replay_fx_q10k(clean_cg.shadow_tint_r, kHd2dMinShadowTint, kHd2dMaxShadowTint);
    const std::uint16_t safe_tint_g_q10k =
        encode_replay_fx_q10k(clean_cg.shadow_tint_g, kHd2dMinShadowTint, kHd2dMaxShadowTint);
    const std::uint16_t safe_tint_b_q10k =
        encode_replay_fx_q10k(clean_cg.shadow_tint_b, kHd2dMinShadowTint, kHd2dMaxShadowTint);
    const std::uint16_t safe_cg_sat_q10k = encode_replay_fx_q10k(
        clean_cg.saturation, kHd2dMinColorGradeSaturation, kHd2dMaxColorGradeSaturation);
    const std::uint16_t safe_cg_con_q10k = encode_replay_fx_q10k(
        clean_cg.contrast, kHd2dMinColorGradeContrast, kHd2dMaxColorGradeContrast);
    const RenderAtmosphereSpec clean_at = (opt_atmosphere != nullptr)
        ? sanitize_render_atmosphere(*opt_atmosphere)
        : RenderAtmosphereSpec{};
    const std::uint16_t safe_sky_mix_q10k = encode_replay_fx_q10k(
        clean_at.sky_horizon_mix, kHd2dMinSkyHorizonMix, kHd2dMaxSkyHorizonMix);
    const std::uint16_t safe_sun_shaft_q10k = encode_replay_fx_q10k(
        clean_at.sun_shaft_intensity, kHd2dMinSunShaftIntensity, kHd2dMaxSunShaftIntensity);
    const std::uint16_t safe_sun_az_cdeg =
        static_cast<std::uint16_t>(encode_replay_fx_q100(
            clean_at.sun_azimuth_deg, kHd2dMinSunAzimuthDeg, kHd2dMaxSunAzimuthDeg) % 36000u);
    const std::uint16_t safe_sheen_q10k = encode_replay_fx_q10k(
        clean_at.weather_sheen, kHd2dMinWeatherSheen, kHd2dMaxWeatherSheen);

    auto qdiff = [](std::uint16_t a, std::uint16_t b) noexcept -> std::uint16_t {
        return (a >= b) ? static_cast<std::uint16_t>(a - b) : static_cast<std::uint16_t>(b - a);
    };

    std::uint8_t reason = 0u;
    if (!initialized_) {
        if (inputs.weather_kind_id != 0u) {
            reason |= kReplayFxReasonWeatherChange;
        }
        if (inputs.custom_glsl_active || inputs.custom_glsl_revision != 0u) {
            reason |= kReplayFxReasonCustomGlslReload;
        }
        if (inputs.hd2d_preset_id != 0u || inputs.hd2d_preset_custom ||
            safe_tilt > 0.0001f || safe_dof > 0.0001f || safe_shadow > 0.0001f ||
            safe_soft_q10k > 1u || safe_contrast_q10k != 10000u ||
            safe_rim_int_q10k > 1u ||
            safe_focal_y_q10k != 5000u ||
            safe_focal_band_q10k != 10000u ||
            safe_bloom_thresh_q10k != 7800u ||
            safe_bloom_knee_q10k != 1500u ||
            safe_vig_q10k > 1u ||
            safe_tint_r_q10k != 10000u ||
            safe_tint_g_q10k != 10000u ||
            safe_tint_b_q10k != 10000u ||
            safe_cg_sat_q10k != 10000u ||
            safe_cg_con_q10k != 10000u ||
            safe_sky_mix_q10k > 1u ||
            safe_sun_shaft_q10k > 1u ||
            safe_sheen_q10k > 1u) {
            reason |= kReplayFxReasonHd2dCameraChange;
        }
    } else {
        if (inputs.weather_kind_id != prev_weather_kind_id_) {
            reason |= kReplayFxReasonWeatherChange;
        }
        if (inputs.custom_glsl_revision != prev_custom_glsl_revision_ ||
            inputs.custom_glsl_active != prev_custom_glsl_active_) {
            reason |= kReplayFxReasonCustomGlslReload;
        }
        const bool rim_active_or_changed =
            (safe_rim_int_q10k > 1u) != (prev_sprite_rim_intensity_q10k_ > 1u) ||
            qdiff(safe_rim_int_q10k, prev_sprite_rim_intensity_q10k_) > 50u ||
            ((safe_rim_int_q10k > 1u) &&
             (qdiff(safe_rim_thick_q100, prev_sprite_rim_thickness_q100_) > 2u ||
              qdiff(safe_rim_ang_cdeg, prev_sprite_rim_angle_cdeg_) > 50u));
        const bool atmos_active_or_changed =
            ((safe_sky_mix_q10k > 1u || safe_sun_shaft_q10k > 1u || safe_sheen_q10k > 1u) !=
             (prev_sky_horizon_mix_q10k_ > 1u || prev_sun_shaft_intensity_q10k_ > 1u || prev_weather_sheen_q10k_ > 1u)) ||
            qdiff(safe_sky_mix_q10k, prev_sky_horizon_mix_q10k_) > 50u ||
            qdiff(safe_sun_shaft_q10k, prev_sun_shaft_intensity_q10k_) > 50u ||
            qdiff(safe_sheen_q10k, prev_weather_sheen_q10k_) > 50u ||
            ((safe_sun_shaft_q10k > 1u || safe_sheen_q10k > 1u) &&
             qdiff(safe_sun_az_cdeg, prev_sun_azimuth_cdeg_) > 50u);
        if (inputs.hd2d_preset_id != prev_hd2d_preset_id_ ||
            inputs.hd2d_preset_custom != prev_hd2d_preset_custom_ ||
            std::abs(safe_tilt - prev_hd2d_pitch_tilt_deg_) > 0.01f ||
            std::abs(safe_dof - prev_hd2d_dof_strength_) > 0.005f ||
            std::abs(safe_shadow - prev_hd2d_ground_shadow_strength_) > 0.005f ||
            qdiff(safe_soft_q10k, prev_hd2d_shadow_softness_q10k_) > 50u ||
            qdiff(safe_contrast_q10k, prev_hd2d_ambient_contrast_q10k_) > 50u ||
            qdiff(safe_focal_y_q10k, prev_hd2d_focal_y_q10k_) > 50u ||
            qdiff(safe_focal_band_q10k, prev_hd2d_focal_band_q10k_) > 50u ||
            qdiff(safe_bloom_thresh_q10k, prev_bloom_threshold_q10k_) > 50u ||
            qdiff(safe_bloom_knee_q10k, prev_bloom_knee_q10k_) > 50u ||
            qdiff(safe_vig_q10k, prev_vignette_strength_q10k_) > 50u ||
            qdiff(safe_tint_r_q10k, prev_shadow_tint_r_q10k_) > 50u ||
            qdiff(safe_tint_g_q10k, prev_shadow_tint_g_q10k_) > 50u ||
            qdiff(safe_tint_b_q10k, prev_shadow_tint_b_q10k_) > 50u ||
            qdiff(safe_cg_sat_q10k, prev_color_saturation_q10k_) > 50u ||
            qdiff(safe_cg_con_q10k, prev_color_contrast_q10k_) > 50u ||
            rim_active_or_changed ||
            atmos_active_or_changed) {
            reason |= kReplayFxReasonHd2dCameraChange;
        }
    }
    if (inputs.boss_moment_triggered) {
        reason |= kReplayFxReasonBossMoment;
    }
    if (inputs.has_major_sim_event) {
        reason |= kReplayFxReasonMajorSimEvent;
    }

    initialized_ = true;
    prev_weather_kind_id_ = inputs.weather_kind_id;
    prev_custom_glsl_active_ = inputs.custom_glsl_active;
    prev_custom_glsl_revision_ = inputs.custom_glsl_revision;
    prev_hd2d_preset_id_ = inputs.hd2d_preset_id;
    prev_hd2d_preset_custom_ = inputs.hd2d_preset_custom;
    prev_hd2d_pitch_tilt_deg_ = safe_tilt;
    prev_hd2d_dof_strength_ = safe_dof;
    prev_hd2d_ground_shadow_strength_ = safe_shadow;
    prev_hd2d_shadow_softness_q10k_ = safe_soft_q10k;
    prev_hd2d_ambient_contrast_q10k_ = safe_contrast_q10k;
    prev_sprite_rim_intensity_q10k_ = safe_rim_int_q10k;
    prev_sprite_rim_thickness_q100_ = safe_rim_thick_q100;
    prev_sprite_rim_angle_cdeg_ = safe_rim_ang_cdeg;
    prev_hd2d_focal_y_q10k_ = safe_focal_y_q10k;
    prev_hd2d_focal_band_q10k_ = safe_focal_band_q10k;
    prev_bloom_threshold_q10k_ = safe_bloom_thresh_q10k;
    prev_bloom_knee_q10k_ = safe_bloom_knee_q10k;
    prev_vignette_strength_q10k_ = safe_vig_q10k;
    prev_shadow_tint_r_q10k_ = safe_tint_r_q10k;
    prev_shadow_tint_g_q10k_ = safe_tint_g_q10k;
    prev_shadow_tint_b_q10k_ = safe_tint_b_q10k;
    prev_color_saturation_q10k_ = safe_cg_sat_q10k;
    prev_color_contrast_q10k_ = safe_cg_con_q10k;
    prev_sky_horizon_mix_q10k_ = safe_sky_mix_q10k;
    prev_sun_shaft_intensity_q10k_ = safe_sun_shaft_q10k;
    prev_sun_azimuth_cdeg_ = safe_sun_az_cdeg;
    prev_weather_sheen_q10k_ = safe_sheen_q10k;

    if (reason == 0u) {
        return false;
    }

    const float safe_wind_x = std::isfinite(inputs.wind_x)
        ? std::clamp(inputs.wind_x, -320.0f, 320.0f)
        : 0.0f;
    const float safe_period = std::isfinite(inputs.period_progress_pct)
        ? std::clamp(inputs.period_progress_pct, 0.0f, 100.0f)
        : 0.0f;
    const float safe_ball_x = std::isfinite(inputs.ball_x)
        ? std::clamp(inputs.ball_x, 0.0f, 650.0f)
        : 128.0f;
    const float safe_ball_y = std::isfinite(inputs.ball_y)
        ? std::clamp(inputs.ball_y, 0.0f, 650.0f)
        : 120.0f;
    const float safe_trauma = clamp01(std::isfinite(inputs.camera_trauma) ? inputs.camera_trauma : 0.0f);

    auto pack_span = [](double v, double lo, double hi, std::uint64_t scale) noexcept -> std::uint64_t {
        const double span = hi - lo;
        const double t = (span > 0.0) ? std::clamp((v - lo) / span, 0.0, 1.0) : 0.0;
        const long long r = std::llround(t * static_cast<double>(scale));
        return static_cast<std::uint64_t>(r < 0 ? 0 : (static_cast<std::uint64_t>(r) > scale ? scale : static_cast<std::uint64_t>(r)));
    };
    auto pack_q10k = [&pack_span](std::uint16_t v_q10k, double lo, double hi, std::uint64_t scale) noexcept -> std::uint64_t {
        return pack_span(static_cast<double>(v_q10k) / 10000.0, lo, hi, scale);
    };

    ReplayFxKeyframe kf{};
    kf.step_sequence = inputs.step_sequence;
    kf.fx_pack_0 =
        pack_span(safe_trauma, 0.0, 1.0, 510ULL) |
        (pack_q10k(safe_soft_q10k, 0.0, 1.0, 510ULL) << 9) |
        (pack_q10k(safe_contrast_q10k, 0.5, 1.5, 510ULL) << 18) |
        (pack_q10k(safe_rim_int_q10k, 0.0, 1.0, 510ULL) << 27) |
        (static_cast<std::uint64_t>(std::clamp<std::uint32_t>(
            safe_rim_thick_q100 >= 50u ? safe_rim_thick_q100 - 50u : 0u, 0u, 350u)) << 36) |
        (pack_q10k(safe_focal_y_q10k, 0.15, 0.85, 510ULL) << 45) |
        (pack_q10k(safe_focal_band_q10k, 0.10, 1.00, 510ULL) << 54);
    kf.fx_pack_1 =
        pack_q10k(safe_bloom_knee_q10k, 0.00, 0.50, 255ULL) |
        (pack_q10k(safe_bloom_thresh_q10k, 0.35, 1.00, 511ULL) << 8) |
        (pack_q10k(safe_vig_q10k, 0.00, 0.75, 511ULL) << 17) |
        (pack_q10k(safe_tint_r_q10k, 0.0, 1.0, 510ULL) << 26) |
        (pack_q10k(safe_tint_g_q10k, 0.0, 1.0, 510ULL) << 35) |
        (pack_q10k(safe_tint_b_q10k, 0.0, 1.0, 510ULL) << 44) |
        (pack_q10k(safe_cg_sat_q10k, 0.0, 2.0, 1020ULL) << 53);
    const std::uint64_t rim_ang_u12 =
        std::min<std::uint64_t>((static_cast<std::uint64_t>(safe_rim_ang_cdeg) + 5ULL) / 10ULL, 3599ULL);
    const std::uint64_t sun_az_u12 =
        std::min<std::uint64_t>((static_cast<std::uint64_t>(safe_sun_az_cdeg) + 5ULL) / 10ULL, 3599ULL);
    const std::uint64_t ball_x_u13 =
        static_cast<std::uint64_t>(std::clamp<long>(std::lround(safe_ball_x * 10.0f), 0l, 6500l));
    kf.fx_pack_2 =
        pack_q10k(safe_cg_con_q10k, 0.5, 1.5, 510ULL) |
        (pack_q10k(safe_sun_shaft_q10k, 0.0, 1.0, 510ULL) << 9) |
        (pack_q10k(safe_sheen_q10k, 0.0, 1.0, 510ULL) << 18) |
        (sun_az_u12 << 27) |
        (rim_ang_u12 << 39) |
        (ball_x_u13 << 51);
    const std::uint32_t wind_u13 =
        static_cast<std::uint32_t>(std::clamp<long>(std::lround((safe_wind_x + 320.0f) * 10.0f), 0l, 6400l));
    const std::uint32_t period_u10 =
        static_cast<std::uint32_t>(std::clamp<long>(std::lround(safe_period * 10.0f), 0l, 1000l));
    const std::uint32_t sky_u9 =
        static_cast<std::uint32_t>(pack_q10k(safe_sky_mix_q10k, 0.0, 1.0, 510ULL));
    kf.fx_pack_3 = wind_u13 | (period_u10 << 13u) | (sky_u9 << 23u);
    kf.fx_pack_4 = static_cast<std::uint16_t>(
        std::clamp<long>(std::lround(safe_ball_y * 10.0f), 0l, 6500l));
    kf.hd2d_pitch_tilt_deg = safe_tilt;
    kf.hd2d_dof_strength = safe_dof;
    kf.hd2d_ground_shadow_strength = safe_shadow;
    kf.weather_kind_id = inputs.weather_kind_id;
    kf.boss_archetype_id =
        inputs.boss_moment_triggered ? inputs.boss_archetype_id : kReplayFxBossArchetypeNone;
    kf.reason_mask = reason;
    kf.custom_glsl_active = inputs.custom_glsl_active;
    kf.hd2d_preset_id = inputs.hd2d_preset_id;
    kf.hd2d_preset_custom = inputs.hd2d_preset_custom;

    const std::size_t write_idx = (ring_head_ + ring_count_) % kReplayFxKeyframeCapacity;
    ring_[write_idx] = kf;
    if (ring_count_ < kReplayFxKeyframeCapacity) {
        ++ring_count_;
    } else {
        ring_head_ = (ring_head_ + 1u) % kReplayFxKeyframeCapacity;
    }
    ++total_recorded_;
    return true;
}

std::size_t MatchReplayFxRecorder::copy_keyframes(
    ReplayFxKeyframe* out_keyframes,
    std::size_t max_count) const noexcept {
    if (!out_keyframes || max_count == 0u || ring_count_ == 0u) {
        return 0u;
    }
    const std::size_t count = std::min(max_count, ring_count_);
    const std::size_t start_offset = ring_count_ - count;
    for (std::size_t i = 0u; i < count; ++i) {
        const std::size_t idx = (ring_head_ + start_offset + i) % kReplayFxKeyframeCapacity;
        out_keyframes[i] = ring_[idx];
    }
    return count;
}

static_assert(kReplayFxKeyframeCapacity == kDefaultReplayFxCapacity,
    "kReplayFxKeyframeCapacity must match ArenaBudgetSnapshot kDefaultReplayFxCapacity");

std::string serialize_replay_fx_keyframes_json_filtered(
    const MatchReplayFxRecorder& recorder,
    std::optional<std::uint64_t> since_sequence,
    std::size_t limit,
    std::size_t* out_returned_count,
    std::optional<std::uint64_t> min_frame,
    std::optional<std::uint64_t> max_frame,
    std::optional<std::uint8_t> kind_reason_mask) {
    const std::size_t cap = recorder.keyframe_count();
    std::vector<ReplayFxKeyframe> kfs(cap);
    const std::size_t avail = (cap > 0u)
        ? recorder.copy_keyframes(kfs.data(), kfs.size())
        : 0u;
    const std::size_t capped_limit = std::min(limit, kReplayFxKeyframeCapacity);

    std::size_t selected_indices[kReplayFxKeyframeCapacity]{};
    std::size_t selected_count = 0u;
    for (std::size_t i = 0u; i < avail && selected_count < capped_limit; ++i) {
        if (since_sequence.has_value() && kfs[i].step_sequence <= *since_sequence) {
            continue;
        }
        if (min_frame.has_value() && kfs[i].step_sequence < *min_frame) {
            continue;
        }
        if (max_frame.has_value() && kfs[i].step_sequence > *max_frame) {
            continue;
        }
        if (kind_reason_mask.has_value() &&
            (kfs[i].reason_mask & *kind_reason_mask) == 0u) {
            continue;
        }
        selected_indices[selected_count++] = i;
    }
    if (out_returned_count != nullptr) {
        *out_returned_count = selected_count;
    }

    const auto fmt_float = [](float v) -> std::string {
        char buf[48]{};
        const float safe = std::isfinite(v) ? v : 0.0f;
        std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(safe));
        return std::string(buf);
    };

    std::string out = "{\"schema_version\":1,\"keyframe_count\":";
    out += std::to_string(selected_count);
    out += ",\"keyframes\":[";
    for (std::size_t s = 0u; s < selected_count; ++s) {
        if (s > 0u) {
            out.push_back(',');
        }
        const ReplayFxKeyframe& kf = kfs[selected_indices[s]];
        const std::string_view weather_name =
            (kf.weather_kind_id < kStadiumWeatherKindCount)
                ? stadium_weather_kind_name(static_cast<StadiumWeatherKind>(kf.weather_kind_id))
                : std::string_view("clear");
        const std::string_view boss_name =
            (kf.boss_archetype_id < 7u)
                ? agy::boss_moment_archetype_name(static_cast<agy::BossMomentArchetype>(kf.boss_archetype_id))
                : std::string_view("none");

        out += "{\"sequence\":" + std::to_string(kf.step_sequence);
        out += ",\"period_progress_pct\":" + fmt_float(kf.period_progress_pct());
        out += ",\"weather\":\"";
        out.append(weather_name.data(), weather_name.size());
        out += "\",\"boss_archetype\":\"";
        out.append(boss_name.data(), boss_name.size());
        out += "\",\"wind_x\":" + fmt_float(kf.wind_x());
        out += ",\"camera_trauma\":" + fmt_float(kf.camera_trauma());
        out += ",\"ball_x\":" + fmt_float(kf.ball_x());
        out += ",\"ball_y\":" + fmt_float(kf.ball_y());
        out += ",\"custom_glsl_active\":" + std::string(kf.custom_glsl_active ? "true" : "false");
        const std::string_view hd2d_preset_lbl = kf.hd2d_preset_custom
            ? std::string_view("custom")
            : ((kf.hd2d_preset_id < kHd2dCameraPresetCount)
                   ? hd2d_camera_preset_name(static_cast<Hd2dCameraPresetId>(kf.hd2d_preset_id))
                   : std::string_view("classic_flat"));
        out += ",\"hd2d_camera_preset\":\"";
        out.append(hd2d_preset_lbl.data(), hd2d_preset_lbl.size());
        out += "\",\"hd2d_pitch_tilt_deg\":" + fmt_float(kf.hd2d_pitch_tilt_deg);
        out += ",\"hd2d_dof_strength\":" + fmt_float(kf.hd2d_dof_strength);
        out += ",\"hd2d_ground_shadow_strength\":" + fmt_float(kf.hd2d_ground_shadow_strength);
        out += ",\"hd2d_shadow_softness\":" + fmt_float(kf.shadow_softness());
        out += ",\"hd2d_ambient_contrast\":" + fmt_float(kf.ambient_contrast());
        out += ",\"sprite_rim_intensity\":" + fmt_float(kf.sprite_rim_intensity());
        out += ",\"sprite_rim_thickness_px\":" + fmt_float(kf.sprite_rim_thickness_px());
        out += ",\"sprite_rim_angle_deg\":" + fmt_float(kf.sprite_rim_angle_deg());
        out += ",\"hd2d_focal_y\":" + fmt_float(kf.focal_y());
        out += ",\"hd2d_focal_band\":" + fmt_float(kf.focal_band());
        out += ",\"bloom_threshold\":" + fmt_float(kf.bloom_threshold());
        out += ",\"bloom_knee\":" + fmt_float(kf.bloom_knee());
        out += ",\"hd2d_vignette_strength\":" + fmt_float(kf.vignette_strength());
        out += ",\"hd2d_shadow_tint_r\":" + fmt_float(kf.shadow_tint_r());
        out += ",\"hd2d_shadow_tint_g\":" + fmt_float(kf.shadow_tint_g());
        out += ",\"hd2d_shadow_tint_b\":" + fmt_float(kf.shadow_tint_b());
        out += ",\"hd2d_color_saturation\":" + fmt_float(kf.saturation());
        out += ",\"hd2d_color_contrast\":" + fmt_float(kf.contrast());
        out += ",\"hd2d_sky_horizon_mix\":" + fmt_float(kf.sky_horizon_mix());
        out += ",\"hd2d_sun_shaft_intensity\":" + fmt_float(kf.sun_shaft_intensity());
        out += ",\"hd2d_sun_azimuth_deg\":" + fmt_float(kf.sun_azimuth_deg());
        out += ",\"hd2d_weather_sheen\":" + fmt_float(kf.weather_sheen());
        out += ",\"reasons\":[";
        bool first_reason = true;
        const auto append_reason = [&](std::uint8_t flag, std::string_view label) {
            if ((kf.reason_mask & flag) != 0u) {
                if (!first_reason) {
                    out.push_back(',');
                }
                out.push_back('\"');
                out.append(label.data(), label.size());
                out.push_back('\"');
                first_reason = false;
            }
        };
        append_reason(kReplayFxReasonWeatherChange, "weather_change");
        append_reason(kReplayFxReasonBossMoment, "boss_moment");
        append_reason(kReplayFxReasonCustomGlslReload, "custom_glsl_reload");
        append_reason(kReplayFxReasonMajorSimEvent, "major_sim_event");
        append_reason(kReplayFxReasonHd2dCameraChange, "hd2d_camera_change");
        out += "]}";
    }
    out += "]}";
    return out;
}

std::string serialize_replay_fx_keyframes_json(
    const MatchReplayFxRecorder& recorder) {
    return serialize_replay_fx_keyframes_json_filtered(
        recorder, std::nullopt, kReplayFxKeyframeCapacity, nullptr);
}

} // namespace captain
