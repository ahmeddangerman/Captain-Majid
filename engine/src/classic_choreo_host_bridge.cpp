#include "captain/classic_choreo_host_bridge.hpp"

#include <cmath>

namespace captain {
namespace {

std::uint8_t build_common_cmd_flags(const ClassicChoreoHostSnapshot& s) noexcept {
    std::uint8_t flags = 0u;
    if (s.primary_is_home) {
        flags |= kClassicChoreoCmdFlagPrimaryHome;
    }
    if (s.primary_facing_left) {
        flags |= kClassicChoreoCmdFlagPrimaryFacingLeft;
    }
    if (s.rtl_layout) {
        flags |= kClassicChoreoCmdFlagRtlLayout;
    }
    return flags;
}

ClassicChoreoCommand make_single_beat_cmd(
    const ClassicChoreoHostSnapshot& s,
    ClassicChoreoBeatKind beat,
    ClassicChoreoMatchPhaseCategory category,
    bool loop_stride) noexcept {
    ClassicChoreoCommand cmd{};
    cmd.beat_kind = beat;
    cmd.phase_category = category;
    cmd.primary_actor_id = s.primary_actor_id;
    cmd.secondary_actor_id = s.secondary_actor_id;
    cmd.primary_team_id = s.primary_team_id;
    cmd.secondary_team_id = s.secondary_team_id;
    cmd.primary_stamina_pct = s.primary_stamina_pct;
    cmd.secondary_stamina_pct = s.secondary_stamina_pct;
    cmd.special_move_id = s.has_special_move
        ? static_cast<std::uint8_t>(s.shot_archetype)
        : std::uint8_t{0u};
    cmd.flags = static_cast<std::uint8_t>(
        build_common_cmd_flags(s) |
        kClassicChoreoCmdFlagValidatePhaseMatch |
        (loop_stride ? kClassicChoreoCmdFlagLoopStride : 0u));
    cmd.target_x_px = s.ball_x_px;
    cmd.target_y_px = s.ball_y_px;
    cmd.velocity_x = s.ball_vx;
    cmd.velocity_y = s.ball_vy;
    cmd.intensity = s.intensity;
    return cmd;
}

ClassicChoreoDirectorInput make_director_input(
    const ClassicChoreoHostSnapshot& s,
    ClassicChoreoMatchPhaseCategory category) noexcept {
    ClassicChoreoDirectorInput in{};
    in.shot_archetype = s.shot_archetype;
    in.keeper_reaction = s.keeper_reaction;
    in.phase_category = category;
    in.attacker_actor_id = s.primary_actor_id;
    in.defender_actor_id = s.secondary_actor_id;
    in.attacker_team_id = s.primary_team_id;
    in.defender_team_id = s.secondary_team_id;
    in.attacker_stamina_pct = s.primary_stamina_pct;
    in.defender_stamina_pct = s.secondary_stamina_pct;
    in.flags = static_cast<std::uint8_t>(
        build_common_cmd_flags(s) | kClassicChoreoDirectorFlagIncludeKeeperChain);
    in.origin_x_px = s.ball_x_px;
    in.origin_y_px = s.ball_y_px;
    in.velocity_x = s.ball_vx;
    in.velocity_y = s.ball_vy;
    in.intensity = s.intensity;
    return in;
}

} // namespace

ClassicChoreoStatus validate_classic_choreo_host_snapshot(
    const ClassicChoreoHostSnapshot& s) noexcept {
    if (static_cast<std::uint16_t>(s.phase) > kClassicChoreoMaxKnownFieldPhase) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (static_cast<std::size_t>(s.shot_archetype) >= kClassicChoreoShotArchetypeCount ||
        static_cast<std::size_t>(s.keeper_reaction) >= kClassicChoreoKeeperReactionCount ||
        static_cast<std::size_t>(s.pk_outcome) >= kClassicChoreoPkOutcomeCount ||
        static_cast<std::size_t>(s.ceremony) >= kClassicChoreoCeremonyKindCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (s.primary_team_id >= kClassicChoreoMaxTeamCount ||
        s.secondary_team_id >= kClassicChoreoMaxTeamCount ||
        s.primary_stamina_pct > kClassicChoreoMaxStaminaPct ||
        s.secondary_stamina_pct > kClassicChoreoMaxStaminaPct ||
        s.kick_direction > 2u ||
        s.keeper_direction > 2u) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (!std::isfinite(s.ball_x_px) || !std::isfinite(s.ball_y_px) ||
        !std::isfinite(s.ball_vx) || !std::isfinite(s.ball_vy) ||
        !std::isfinite(s.intensity)) {
        return ClassicChoreoStatus::non_finite_value;
    }
    if (s.ball_x_px < 0.0f || s.ball_x_px > kClassicChoreoPitchWidthPx ||
        s.ball_y_px < 0.0f || s.ball_y_px > kClassicChoreoPitchHeightPx ||
        s.ball_vx < -kClassicChoreoMaxVelocityPxPerFrame ||
        s.ball_vx > kClassicChoreoMaxVelocityPxPerFrame ||
        s.ball_vy < -kClassicChoreoMaxVelocityPxPerFrame ||
        s.ball_vy > kClassicChoreoMaxVelocityPxPerFrame ||
        s.intensity < 0.0f || s.intensity > kClassicChoreoMaxIntensity) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoMatchPhaseCategory classic_choreo_classify_field_session_phase(
    FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::goal_celebration_pending:
    case FieldSessionPhase::area_action4_keeper_result0_goal:
    case FieldSessionPhase::player3_area_goal_scored:
    case FieldSessionPhase::ordinary_return_goal_area_goal_scored:
        return ClassicChoreoMatchPhaseCategory::goal_scored;

    case FieldSessionPhase::penalty_shootout_pending:
        return ClassicChoreoMatchPhaseCategory::penalty_kick;

    case FieldSessionPhase::period_end:
    case FieldSessionPhase::added_time:
    case FieldSessionPhase::keeper_area_contact_period_end:
    case FieldSessionPhase::keeper_area_prefix_period_end:
    case FieldSessionPhase::observed_period_display:
    case FieldSessionPhase::observed_period_dispatch:
        return ClassicChoreoMatchPhaseCategory::halftime;

    case FieldSessionPhase::match_result_pending:
        return ClassicChoreoMatchPhaseCategory::fulltime;

    case FieldSessionPhase::goal_kickoff_pending:
    case FieldSessionPhase::kickoff_formation_placed:
    case FieldSessionPhase::kickoff_receiver_selected:
    case FieldSessionPhase::kickoff_ball_placed:
    case FieldSessionPhase::kickoff_control_pending:
    case FieldSessionPhase::boundary_restart:
    case FieldSessionPhase::selected_restart_entry:
    case FieldSessionPhase::selected_boundary_restart:
    case FieldSessionPhase::selected_field_restart:
    case FieldSessionPhase::selected_goal_restart:
    case FieldSessionPhase::restart_position_ready:
    case FieldSessionPhase::restart_formation_ready:
    case FieldSessionPhase::restart_formation_confirm:
        return ClassicChoreoMatchPhaseCategory::kickoff;

    case FieldSessionPhase::keeper_interaction:
    case FieldSessionPhase::shot_keeper_entry:
    case FieldSessionPhase::keeper_presentation_pending:
    case FieldSessionPhase::stunned_keeper_pending:
    case FieldSessionPhase::stunned_keeper_decided:
    case FieldSessionPhase::keeper_decided:
    case FieldSessionPhase::keeper_possession:
    case FieldSessionPhase::keeper_punch_recovery:
    case FieldSessionPhase::direct_keeper_prepared:
    case FieldSessionPhase::direct_keeper_compared:
    case FieldSessionPhase::direct_keeper_possession:
    case FieldSessionPhase::direct_keeper_entry:
    case FieldSessionPhase::direct_keeper_menu_pending:
    case FieldSessionPhase::direct_keeper_attack_ready:
    case FieldSessionPhase::direct_keeper_result_pending:
    case FieldSessionPhase::direct_keeper_dribble_result_pending:
    case FieldSessionPhase::direct_keeper_recovery_pending:
    case FieldSessionPhase::direct_keeper_foul_pending:
    case FieldSessionPhase::keeper_outlet_pending:
    case FieldSessionPhase::keeper_outlet_entry:
    case FieldSessionPhase::restart_shot_keeper_entry:
    case FieldSessionPhase::restart_shot_stunned_keeper_entry:
        return ClassicChoreoMatchPhaseCategory::keeper_save;

    case FieldSessionPhase::shot_flight_pending:
    case FieldSessionPhase::ball_advance_ready:
    case FieldSessionPhase::ball_cell_callback:
    case FieldSessionPhase::ball_arrival_callback:
    case FieldSessionPhase::ball_already_arrived:
    case FieldSessionPhase::capture_clearance_flight:
    case FieldSessionPhase::area_ball_advance_ready:
    case FieldSessionPhase::area_ball_already_arrived:
    case FieldSessionPhase::area_ball_cell_callback:
    case FieldSessionPhase::area_ball_arrival_callback:
    case FieldSessionPhase::restart_flight_ready:
    case FieldSessionPhase::restart_flight_callback:
    case FieldSessionPhase::restart_flight_arrival:
        return ClassicChoreoMatchPhaseCategory::shot_flight;

    case FieldSessionPhase::special_callback:
    case FieldSessionPhase::attack_prepared:
    case FieldSessionPhase::selected_attack_presentation:
    case FieldSessionPhase::shot_approach_ready:
    case FieldSessionPhase::shot_dispatch_ready:
    case FieldSessionPhase::field_attack_prepared:
    case FieldSessionPhase::field_attack_presentation:
    case FieldSessionPhase::field_dispatch_ready:
    case FieldSessionPhase::keeper_area_special_ready:
    case FieldSessionPhase::keeper_area_attack_prepared:
        return ClassicChoreoMatchPhaseCategory::shot_windup;

    case FieldSessionPhase::shot_field_complete:
    case FieldSessionPhase::shot_defender_next:
    case FieldSessionPhase::shot_loose_recovery:
    case FieldSessionPhase::restart_wall_result_pending:
    case FieldSessionPhase::restart_wall_result_ready:
        return ClassicChoreoMatchPhaseCategory::shot_impact;

    case FieldSessionPhase::field_contact_pending:
    case FieldSessionPhase::field_defense_menu:
    case FieldSessionPhase::field_contact_ready:
    case FieldSessionPhase::field_contact_prepared:
    case FieldSessionPhase::field_contact_compared:
    case FieldSessionPhase::field_contact_result:
    case FieldSessionPhase::selected_defense_animation:
    case FieldSessionPhase::keeper_area_defense_pending:
    case FieldSessionPhase::keeper_area_defender_compared:
    case FieldSessionPhase::keeper_area_contact_presented:
    case FieldSessionPhase::flight_contact_pending:
    case FieldSessionPhase::flight_contact_result:
        return ClassicChoreoMatchPhaseCategory::field_duel;

    case FieldSessionPhase::area_pass_received:
    case FieldSessionPhase::area_pass_defenders_pending:
    case FieldSessionPhase::direct_keeper_outlet_pass:
    case FieldSessionPhase::direct_keeper_outlet_flight:
    case FieldSessionPhase::direct_keeper_outlet_received:
        return ClassicChoreoMatchPhaseCategory::field_pass;

    case FieldSessionPhase::field:
    case FieldSessionPhase::player_control:
    case FieldSessionPhase::control_ready:
    default:
        return ClassicChoreoMatchPhaseCategory::field_dribble;
    }
}

void ClassicChoreoHostBridge::reset() noexcept {
    classic_choreo_reset(choreo_state_);
    classic_choreo_history_init(history_, choreo_state_);
    last_snapshot_ = ClassicChoreoHostSnapshot{};
    last_category_ = ClassicChoreoMatchPhaseCategory::field_dribble;
    active_archetype_ = ClassicChoreoShotArchetype::ordinary;
    has_last_snapshot_ = false;
    reserved0_ = 0u;
}

ClassicChoreoStatus ClassicChoreoHostBridge::sync_snapshot(
    const ClassicChoreoHostSnapshot& snapshot) noexcept {
    const ClassicChoreoStatus val_st = validate_classic_choreo_host_snapshot(snapshot);
    if (val_st != ClassicChoreoStatus::ok) {
        return val_st;
    }

    ClassicChoreoMatchPhaseCategory category =
        classic_choreo_classify_field_session_phase(snapshot.phase);
    if (snapshot.is_goal_scored) {
        category = ClassicChoreoMatchPhaseCategory::goal_scored;
    } else if (snapshot.is_pk_active) {
        category = ClassicChoreoMatchPhaseCategory::penalty_kick;
    } else if (snapshot.is_keeper_interaction &&
               category != ClassicChoreoMatchPhaseCategory::goal_scored) {
        category = ClassicChoreoMatchPhaseCategory::keeper_save;
    }

    const bool transition_needed =
        !has_last_snapshot_ ||
        category != last_category_ ||
        snapshot.is_pk_active != last_snapshot_.is_pk_active ||
        snapshot.is_ceremony_active != last_snapshot_.is_ceremony_active ||
        snapshot.is_goal_scored != last_snapshot_.is_goal_scored ||
        (snapshot.has_special_move && !last_snapshot_.has_special_move);

    if (!transition_needed) {
        last_snapshot_ = snapshot;
        return ClassicChoreoStatus::ok;
    }

    // Build any multi-beat plan first so invalid build never mutates *this.
    if (snapshot.is_pk_active) {
        ClassicChoreoPkInput pk_in{};
        pk_in.outcome = snapshot.pk_outcome;
        pk_in.shot_archetype = snapshot.shot_archetype;
        pk_in.kicker_actor_id = snapshot.primary_actor_id;
        pk_in.keeper_actor_id = snapshot.secondary_actor_id;
        pk_in.kicker_team_id = snapshot.primary_team_id;
        pk_in.keeper_team_id = snapshot.secondary_team_id;
        pk_in.kicker_stamina_pct = snapshot.primary_stamina_pct;
        pk_in.keeper_stamina_pct = snapshot.secondary_stamina_pct;
        pk_in.flags = build_common_cmd_flags(snapshot);
        pk_in.kick_direction = snapshot.kick_direction;
        pk_in.keeper_direction = snapshot.keeper_direction;
        pk_in.intensity = snapshot.intensity;

        ClassicChoreoDirectorPlan plan{};
        const ClassicChoreoStatus bst = classic_choreo_build_pk_plan(pk_in, plan);
        if (bst != ClassicChoreoStatus::ok) {
            return bst;
        }
        const ClassicChoreoStatus tst =
            classic_choreo_history_trigger_plan(choreo_state_, history_, plan);
        if (tst != ClassicChoreoStatus::ok) {
            return tst;
        }
        active_archetype_ = snapshot.shot_archetype;
    } else if (snapshot.is_ceremony_active) {
        ClassicChoreoCeremonyInput cer_in{};
        cer_in.ceremony = snapshot.ceremony;
        cer_in.captain_actor_id = snapshot.primary_actor_id;
        cer_in.rival_captain_actor_id = snapshot.secondary_actor_id;
        cer_in.home_team_id = snapshot.primary_team_id;
        cer_in.away_team_id = snapshot.secondary_team_id;
        cer_in.home_stamina_pct = snapshot.primary_stamina_pct;
        cer_in.away_stamina_pct = snapshot.secondary_stamina_pct;
        cer_in.flags = build_common_cmd_flags(snapshot);
        cer_in.intensity = snapshot.intensity;

        ClassicChoreoDirectorPlan plan{};
        const ClassicChoreoStatus bst = classic_choreo_build_ceremony_plan(cer_in, plan);
        if (bst != ClassicChoreoStatus::ok) {
            return bst;
        }
        const ClassicChoreoStatus tst =
            classic_choreo_history_trigger_plan(choreo_state_, history_, plan);
        if (tst != ClassicChoreoStatus::ok) {
            return tst;
        }
        active_archetype_ = ClassicChoreoShotArchetype::ordinary;
    } else if (category == ClassicChoreoMatchPhaseCategory::shot_windup &&
               snapshot.has_special_move) {
        const ClassicChoreoDirectorInput din = make_director_input(snapshot, category);
        ClassicChoreoDirectorPlan plan{};
        const ClassicChoreoStatus bst = classic_choreo_build_director_plan(din, plan);
        if (bst != ClassicChoreoStatus::ok) {
            return bst;
        }
        const ClassicChoreoStatus tst =
            classic_choreo_history_trigger_plan(choreo_state_, history_, plan);
        if (tst != ClassicChoreoStatus::ok) {
            return tst;
        }
        active_archetype_ = snapshot.shot_archetype;
    } else if (category == ClassicChoreoMatchPhaseCategory::keeper_save) {
        ClassicChoreoBeatKind kbeat = ClassicChoreoBeatKind::keeper_dive;
        if (snapshot.keeper_reaction == ClassicChoreoKeeperReaction::catch_clean) {
            kbeat = ClassicChoreoBeatKind::keeper_catch;
        } else if (snapshot.keeper_reaction == ClassicChoreoKeeperReaction::punch_rebound) {
            kbeat = ClassicChoreoBeatKind::keeper_punch;
        } else if (snapshot.keeper_reaction == ClassicChoreoKeeperReaction::blow_away_net) {
            kbeat = ClassicChoreoBeatKind::keeper_blow_away;
        }
        const ClassicChoreoCommand cmd = make_single_beat_cmd(snapshot, kbeat, category, false);
        const ClassicChoreoStatus tst =
            classic_choreo_history_trigger(choreo_state_, history_, cmd);
        if (tst != ClassicChoreoStatus::ok) {
            return tst;
        }
        active_archetype_ = snapshot.has_special_move
            ? snapshot.shot_archetype
            : ClassicChoreoShotArchetype::ordinary;
    } else {
        const ClassicChoreoBeatKind beat =
            classic_choreo_default_beat_for_phase(category, snapshot.has_special_move);
        const bool loop_stride = (beat == ClassicChoreoBeatKind::dribble_stride);
        const ClassicChoreoCommand cmd = make_single_beat_cmd(snapshot, beat, category, loop_stride);
        const ClassicChoreoStatus tst =
            classic_choreo_history_trigger(choreo_state_, history_, cmd);
        if (tst != ClassicChoreoStatus::ok) {
            return tst;
        }
        active_archetype_ = snapshot.has_special_move
            ? snapshot.shot_archetype
            : ClassicChoreoShotArchetype::ordinary;
    }

    last_snapshot_ = snapshot;
    last_category_ = category;
    has_last_snapshot_ = true;
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus ClassicChoreoHostBridge::step_frame(std::uint16_t frames) noexcept {
    return classic_choreo_history_advance(choreo_state_, history_, frames);
}

ClassicChoreoStatus ClassicChoreoHostBridge::set_speed_mode(ClassicChoreoSpeedMode mode) noexcept {
    return classic_choreo_history_set_speed_mode(choreo_state_, history_, mode);
}

ClassicChoreoStatus ClassicChoreoHostBridge::seek_replay_frame(
    std::uint32_t target_tick) noexcept {
    return classic_choreo_seek_frame(choreo_state_, history_, target_tick);
}

ClassicChoreoHostResolvedClips ClassicChoreoHostBridge::resolve_presentation() const noexcept {
    const ClassicChoreographyFrameOutput frame = classic_choreo_sample_frame(choreo_state_);
    const ClassicChoreoCutInFraming framing =
        classic_choreo_resolve_cutin_framing(choreo_state_, active_archetype_);
    const ClassicChoreoNetAndPostCurve curve =
        classic_choreo_evaluate_net_and_post_curve(choreo_state_);

    ClassicChoreoHostResolvedClips out{};
    out.active = frame.active;
    out.hitstop_active = frame.hitstop_active;
    out.banner_visible = frame.banner_visible;
    out.net_active = curve.net_active;
    out.post_clang_active = curve.post_clang_active;
    out.primary_flip_x = frame.primary_flip_x;
    out.secondary_flip_x = frame.secondary_flip_x;
    out.rtl_mirrored = framing.rtl_mirrored;
    out.beat_kind = frame.beat_kind;
    out.sub_phase = frame.sub_phase;
    out.banner_kind = frame.banner_kind;
    out.camera_mode = frame.camera_mode;
    out.primary_clip = frame.primary_clip;
    out.secondary_clip = frame.secondary_clip;
    out.primary_expr = frame.primary_expr;
    out.secondary_expr = frame.secondary_expr;
    out.primary_actor_id = frame.primary_actor_id;
    out.secondary_actor_id = frame.secondary_actor_id;
    out.flash_alpha = frame.flash_alpha;
    out.progress_pct = frame.progress_pct;
    out.hitstop_ticks = framing.hitstop_ticks;
    out.shake_impulse_px = framing.shake_impulse_px;
    out.zone_phase = curve.zone_phase;
    out.vibration_cycle = curve.vibration_cycle;
    out.camera_x_px = frame.camera_x_px;
    out.camera_y_px = frame.camera_y_px;
    out.camera_zoom = frame.camera_zoom;
    out.net_ripple_norm = curve.net_ripple_norm;
    out.post_clang_disp_x = curve.post_clang_disp_x;
    out.post_clang_disp_y = curve.post_clang_disp_y;
    return out;
}

ClassicChoreoCutInFraming ClassicChoreoHostBridge::resolve_cutin_framing() const noexcept {
    return classic_choreo_resolve_cutin_framing(choreo_state_, active_archetype_);
}

std::uint64_t ClassicChoreoHostBridge::state_digest() const noexcept {
    return classic_choreography_state_digest(choreo_state_);
}

} // namespace captain
