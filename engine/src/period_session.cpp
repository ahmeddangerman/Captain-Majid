#include "captain/period_session.hpp"
#include "captain/classic_lifecycle.hpp"
#include "captain/classic_campaign_session.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {

bool has_interval_selector(const PhaseSessionState& state) noexcept {
    return state.score && state.score->kickoff >= 1u && state.score->kickoff <= 3u;
}

bool interval_field_reset(const PhaseSessionState& state) noexcept {
    const auto& field = state.current.field;
    const auto& clock = state.current.clock;
    return clock.remaining && !clock.extra_time && !clock.flags && !clock.script_flags && !clock.ball_mode &&
        !field.ball_x && !field.ball_y && !field.ball_cell && !field.elapsed &&
        !field.selected_defenders && !field.movement_region;
}

bool authentic_interval_clock(const PhaseSessionState& state) noexcept {
    const auto remaining = state.current.clock.remaining;
    if (state.score->kickoff == 1u) return remaining == 180u || remaining == 210u;
    return remaining == 90u;
}

bool has_interval_transients(const PhaseSessionState& state) noexcept {
    return state.pending || state.shot_progress || state.clearance_flight || state.clearance_race ||
        state.restart_options || state.shot_flight || state.sampled_field_pass ||
        (state.human_defense_choices && (!state.lifecycle ||
            std::any_of(state.human_defense_choices->actions.begin(),state.human_defense_choices->actions.end(),[](auto n){return n!=0;}) ||
            std::any_of(state.human_defense_choices->subtypes.begin(),state.human_defense_choices->subtypes.end(),[](auto n){return n!=0;}))) ||
        state.human_pass_cursor || state.human_pass_steps || state.ordinary_pass_candidates ||
        state.ordinary_pass_recipient || state.ordinary_pass_defenses || state.ball_trajectory ||
        state.keeper_decision || (state.keeper_menu_action && !state.lifecycle) || state.kickoff_receiver || state.keeper_area ||
        state.area_defense || state.area_special_option || state.area_special_cursor || state.area_special_pressed ||
        state.area_special_decision || state.area_ai_target || state.area_contact || state.area_action4_restart ||
        state.area_action4_restart_power || state.area_action4_restart_pass_counter || state.area_pass_contact;
}

bool has_stopped_period_operation(const PhaseSessionState& state) noexcept {
    return state.pending || state.shot_progress || state.clearance_flight || state.clearance_race ||
        state.restart_options || state.boundary_restart || state.shot_flight || state.sampled_field_pass ||
        state.human_pass_cursor || state.human_pass_steps || state.ordinary_pass_candidates || state.ordinary_pass_recipient ||
        state.ordinary_pass_defenses || state.ball_trajectory || state.keeper_decision || state.kickoff_formation ||
        state.kickoff_receiver || state.keeper_area || state.area_defense || state.area_special_option || state.area_special_decision ||
        state.area_ai_target || state.area_contact || state.area_action4_restart || state.area_action4_restart_power ||
        state.area_action4_restart_pass_counter || state.area_pass_contact || state.original_penalty ||
        (state.special_move_context && state.special_move_context->menu);
}

void retire_stopped_period_operations(PhaseSessionState& state) {
    if(state.lifecycle && state.keeper_area && !state.shot_flight && !state.sampled_field_pass &&
       !state.area_action4_restart_pass_counter)retain_session_area_counter(state);
    // The whistle unwinds the previous gameplay operation. Retiring its
    // logical adapter makes no write/zero claim for the underlying RAM.
    state.pending.reset();state.shot_progress.reset();state.clearance_flight.reset();state.clearance_race.reset();
    state.restart_options.reset();state.boundary_restart.reset();state.shot_flight.reset();state.sampled_field_pass.reset();
    state.human_pass_cursor.reset();state.human_pass_steps=0;state.ordinary_pass_candidates.reset();state.ordinary_pass_recipient.reset();
    state.ordinary_pass_defenses.reset();state.ball_trajectory.reset();state.keeper_decision.reset();
    state.kickoff_formation.reset();state.kickoff_receiver.reset();state.keeper_area.reset();state.area_defense.reset();
    state.area_special_option.reset();state.area_special_decision.reset();state.area_ai_target.reset();state.area_contact.reset();
    state.area_action4_restart.reset();state.area_action4_restart_power.reset();
    state.area_action4_restart_pass_counter.reset();state.area_pass_contact.reset();
    if(state.special_move_context) {
        state.special_move_context->menu.reset();
        if(!has_special_move_context_data(*state.special_move_context))state.special_move_context.reset();
    }
}

void validate_reset_field(const PhaseSessionState& state) {
    const auto& field = state.current.field;
    if ((field.side != 0 && field.side != 11) || field.ball_owner > 21 || !has_interval_selector(state) ||
        !interval_field_reset(state) || !authentic_interval_clock(state) || has_interval_transients(state) || state.area_defender_cursor ||
        (state.recovery && (state.recovery->opposing_player > 21 || state.recovery->x_jitter_control)) ||
        (state.scheduling && (state.scheduling->field_cycle ||
            std::any_of(state.scheduling->selected_ids.begin(), state.scheduling->selected_ids.end(),
                        [](std::uint8_t id) { return id != 0; })))) {
        throw std::invalid_argument("Invalid Classic interval field reset");
    }
    if (state.experience) validate_experience_state(*state.experience);
    const bool kickoff = state.phase == FieldSessionPhase::goal_kickoff_pending;
    const bool canonical = !state.area_sequence_result && !state.saved_ball_flight_flag;
    // Task003's archived interval format retained these two consumed bytes.
    // Keep those old saves readable; new transitions always write CF32's zeros.
    const bool legacy = state.area_sequence_result == 3 && state.saved_ball_flight_flag == 1 &&
        state.score->kickoff == 1 && state.current.clock.remaining == 180;
    if ((!canonical && !legacy) ||
        (state.experience && state.experience->totals[10] != 256u) ||
        (state.scheduling && (state.scheduling->energy_cycle || (kickoff && (state.scheduling->special_flags & 128u)))) ||
        (state.action && (state.action->menu_route || state.action->cursor || state.action->flash_counter ||
                          state.action->auxiliary || state.action->power)) ||
        (state.control && (state.control->decision_timer || state.control->facing || state.control->controlled_player ||
                           state.control->last_carrier_cell || state.control->display_parameter || state.control->motion_requested ||
                           (!kickoff && state.control->travel_accumulator)))) {
        throw std::invalid_argument("Classic interval retained a cleared scratch byte");
    }
    for (const auto& team : field.teams) {
        if (team.formation >= 4 || team.defense_tactic >= 3) {
            throw std::invalid_argument("Invalid Classic interval team setup");
        }
    }
}

PhaseSessionState reset_interval_session(const PhaseSessionState& input, const ClassicPeriodResolution& resolution) {
    // $CF1F clears the gameplay scratch, while the earlier roster and
    // action/owner bytes remain. Keep only contexts owned by the new period.
    PhaseSessionState state{};
    state.current = input.current;
    state.current.field = reset_classic_interval_field_scratch(input.current.field);
    state.current.clock = {resolution.next_clock_remaining, 0, 0, 0, 0};
    state.phase = FieldSessionPhase::observed_interval_restart;
    if(input.lifecycle)state.human_defense_choices=HumanDefenseChoices{};
    state.area_sequence_result = 0;
    state.saved_ball_flight_flag = 0;
    state.experience = input.experience;
    // CF32 clears both 0468/0469; D128 later writes the display flag at 0469.
    // The final legacy experience-slot alias is exactly 0100, not old-low|0100.
    if (state.experience) state.experience->totals[10] = 256u;
    state.recovery = input.recovery;
    if (state.recovery) state.recovery->x_jitter_control = 0;
    state.control = input.control;
    if (state.control) *state.control = {};
    state.scheduling = input.scheduling;
    if (state.scheduling) {
        state.scheduling->field_cycle = 0;
        state.scheduling->energy_cycle = 0;
        state.scheduling->selected_ids.fill(0);
    }
    state.action = input.action;
    if(input.lifecycle)state.keeper_menu_action=input.keeper_menu_action;
    if (state.action) {
        state.action->menu_route = 0;
        state.action->cursor = 0;
        state.action->flash_counter = 0;
        state.action->auxiliary = 0;
        state.action->power = 0;
    }
    state.score = input.score;
    state.score->kickoff = static_cast<std::uint8_t>(*resolution.next_period);
    state.lifecycle = input.lifecycle;
    state.campaign = input.campaign;
    // CF32 actually clears062B. This new period owns a known zero, distinct
    // from preserving or discarding an unobserved predecessor byte.
    if(state.lifecycle)state.physical_ball_distance62b=std::uint8_t{0};
    // The interval does not write2B/448/43E/445/43F/440. AA0E/CF32
    // establish622=0; retire the inactive menu, preserving other knowledge.
    if (input.special_move_context || input.lifecycle) {
        state.special_move_context = input.special_move_context.value_or(SpecialMoveSessionContext{});
        state.special_move_context->retained_area_counter61a.reset();
        state.special_move_context->cursor622 = std::uint8_t{0};
        state.special_move_context->menu.reset();
    }
    return state;
}

bool same_goals(const MatchScoreContext& first, const MatchScoreContext& second) noexcept {
    return first.left_goals == second.left_goals && first.right_goals == second.right_goals;
}
void retire_period_prepared_strength(PhaseSessionState& state) {
    if (!state.special_move_context) return;
    auto& special = *state.special_move_context;
    special.prepared_strength32.reset();
    if (!has_special_move_context_data(special))
        state.special_move_context.reset();
}

} // namespace

bool is_classic_period_session_phase(FieldSessionPhase phase) noexcept {
    return phase == FieldSessionPhase::observed_period_display || phase == FieldSessionPhase::observed_period_dispatch ||
        phase == FieldSessionPhase::observed_interval_stamina || phase == FieldSessionPhase::observed_interval_restart ||
        phase == FieldSessionPhase::match_result_pending || phase == FieldSessionPhase::penalty_shootout_pending;
}

bool is_classic_period_end_phase(FieldSessionPhase phase) noexcept {
    switch (phase) {
    case FieldSessionPhase::period_end:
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

bool is_classic_interval_kickoff(const PhaseSessionState& state) noexcept {
    return state.phase == FieldSessionPhase::goal_kickoff_pending && has_interval_selector(state) && interval_field_reset(state);
}

void validate_classic_period_session(const PhaseSessionState& state) {
    validate_session_campaign(state);
    validate_session_lifecycle(state);
    if (is_classic_interval_kickoff(state)) {
        validate_reset_field(state);
        for (const auto& player : state.current.field.motion) {
            if (player.status) throw std::invalid_argument("Classic interval kickoff requires cleared field status");
        }
        for (const auto& keeper : state.current.field.keepers) {
            if (keeper.penalty || keeper.stun) throw std::invalid_argument("Classic interval kickoff requires cleared keeper status");
        }
        return;
    }
    if (state.phase == FieldSessionPhase::observed_interval_restart) {
        validate_reset_field(state);
        if (state.current.field.side) throw std::invalid_argument("Interval restart precedes the kickoff side write");
        return;
    }
    if (!is_classic_period_session_phase(state.phase) || state.current.clock.remaining ||
        state.current.clock.ball_mode || state.current.clock.script_flags ||
        (state.phase != FieldSessionPhase::observed_period_display && state.experience &&
         (state.experience->totals[10] & 0xff00u))) {
        throw std::invalid_argument("Invalid Classic period display or dispatcher state");
    }
    if ((state.phase == FieldSessionPhase::observed_interval_stamina || state.phase == FieldSessionPhase::match_result_pending ||
         state.phase == FieldSessionPhase::penalty_shootout_pending) && !state.score) {
        throw std::invalid_argument("Classic period outcome needs the captured match score");
    }
    if (state.phase == FieldSessionPhase::penalty_shootout_pending && state.score->left_goals != state.score->right_goals) {
        throw std::invalid_argument("Classic penalty shootout requires tied match goals");
    }
    if(state.lifecycle) {
        // A stopped typed period owns the previous possession's raw history.
        // Its HDC/043D/616 bytes are not another active field or keeper menu;
        // the next real setup operation owns their eventual clear/reuse.
        const auto& field=state.current.field;
        if((field.side!=0 && field.side!=11) || field.ball_owner>21 || field.selected_defenders>5 ||
           has_stopped_period_operation(state))
            throw std::invalid_argument("Saved period has invalid physical field owners");
        for(const auto& team:field.teams)if(team.formation>=4 || team.defense_tactic>=3)
            throw std::invalid_argument("Saved period has an invalid team shape");
        if(state.experience)validate_experience_state(*state.experience);
        return;
    }
    auto source = state;
    source.phase = FieldSessionPhase::period_end;
    // This temporary view checks the legacy field snapshot. Its lifecycle
    // metadata has already been validated at the actual owning phase above.
    source.lifecycle.reset();
    source.campaign.reset();
    source.physical_ball_distance62b.reset();
    validate_phase_session(source);
}

PeriodSessionResult transition_classic_period_session(
    const PhaseSessionState& input,
    ClassicPeriodEvent event,
    const ClassicPeriodSessionInput& transition,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent* world_step) {
    validate_phase_session(input);
    PeriodSessionResult result{input};
    auto& state = result.state;
    if (is_classic_period_end_phase(input.phase)) {
        if (event != ClassicPeriodEvent::tick || state.current.clock.remaining) {
            throw std::invalid_argument("Classic period end requires a tick at clock zero");
        }
        state.current.clock.ball_mode = 0;
        state.current.clock.script_flags = 0;
        if(state.lifecycle || input.phase != FieldSessionPhase::period_end)retire_stopped_period_operations(state);
        state.phase = FieldSessionPhase::observed_period_display;
        result.presentation.push_back({ControlPresentationKind::display, 51});
        validate_phase_session(state);
        return result;
    }
    if (event != ClassicPeriodEvent::presentation_complete) {
        throw std::invalid_argument("Classic period transition requires explicit presentation acknowledgement");
    }
    if (input.phase == FieldSessionPhase::observed_period_display) {
        if (state.experience) state.experience->totals[10] &= 255u;
        if (state.control) {
            state.control->facing = 0;
            state.control->display_parameter = 0;
            state.control->motion_requested = 0;
        }
        state.phase = FieldSessionPhase::observed_period_dispatch;
        validate_phase_session(state);
        return result;
    }
    if (input.phase != FieldSessionPhase::observed_period_dispatch && input.phase != FieldSessionPhase::observed_interval_stamina &&
        input.phase != FieldSessionPhase::observed_interval_restart) {
        throw std::invalid_argument("Classic period transition has no remaining period boundary");
    }
    const auto effective = input.lifecycle ? make_saved_classic_period_input(input, {}, transition) : transition;
    if (effective.captured_score && state.score && !same_goals(*effective.captured_score, *state.score)) {
        throw std::invalid_argument("Captured period score disagrees with the saved goals");
    }
    if (!state.score) state.score = effective.captured_score;
    if (!state.score || (state.experience && state.experience->opponent_stage != effective.original.stage)) {
        throw std::invalid_argument("Classic period dispatcher needs matching stage and score context");
    }
    if (effective.captured_special_flags && state.scheduling &&
        *effective.captured_special_flags != state.scheduling->special_flags) {
        throw std::invalid_argument("Observed period special flags conflict with saved scheduling");
    }
    result.resolution = resolve_original_classic_period_end(effective.finished_period, *state.score, effective.original);
    const auto& resolution = *result.resolution;
    if (input.phase != FieldSessionPhase::observed_period_dispatch && resolution.action != ClassicPeriodActionKind::start_next_period) {
        throw std::invalid_argument("Classic interval cannot apply a terminal match decision");
    }
    switch (input.phase) {
    case FieldSessionPhase::observed_period_dispatch:
        if (state.lifecycle) {
            const auto committed = commit_classic_period_dispatch(state, effective, resolution);
            state.lifecycle = committed.lifecycle;
            if (committed.stage26_written) {
                if (!state.experience) throw std::invalid_argument("Original stage write requires the current experience owner");
                state.experience->opponent_stage = *committed.stage26_written;
            }
        }
        switch (resolution.action) {
        case ClassicPeriodActionKind::start_next_period:
            if (resolution.stamina_recovery_index) {
                if (!world_step) throw std::invalid_argument("Classic interval stamina requires world-step content");
                state.current.field = restore_period_stamina(state.current.field, resolution.stamina_recovery_index,
                    field_profiles, keeper_profiles, *world_step);
                // 28:8066/806E repurpose32/33 while loading stamina stats.
                // No-stamina intervals do not establish this writer.
                retire_period_prepared_strength(state);
            }
            state.phase = FieldSessionPhase::observed_interval_stamina;
            break;
        case ClassicPeriodActionKind::start_penalty_shootout:
            state.phase = FieldSessionPhase::penalty_shootout_pending;
            break;
        case ClassicPeriodActionKind::finish_match:
            state.phase = FieldSessionPhase::match_result_pending;
            break;
        }
        break;
    case FieldSessionPhase::observed_interval_stamina:
        state = reset_interval_session(state, resolution);
        break;
    case FieldSessionPhase::observed_interval_restart: {
        if (state.score->kickoff != static_cast<std::uint8_t>(*resolution.next_period) ||
            state.current.clock.remaining != resolution.next_clock_remaining ||
            (state.control && !effective.kickoff_display_travel)) {
            throw std::invalid_argument("Classic kickoff requires the matching restart and observed display travel");
        }
        if (!state.scheduling && !effective.captured_special_flags) {
            throw std::invalid_argument("Classic kickoff needs the observed original special flags");
        }
        const auto lifecycle = state.lifecycle ? std::optional<ClassicMatchLifecycleContext>{finish_classic_period_interval(state)} : std::nullopt;
        const auto flags = state.scheduling ? state.scheduling->special_flags : *effective.captured_special_flags;
        state.current.field = apply_classic_interval_kickoff_setup(state.current.field, resolution, effective.original,
            static_cast<std::uint8_t>(flags));
        if (state.lifecycle && state.special_move_context && state.special_move_context->prepared_strength32) {
            // DAC9's admitted header callback reaches E3CA. CE08(A441,X32)
            // repurposes32/33 on away possession or nonzero held directions.
            // Retire the old numeric role, never synthesize the UI stat value.
            if (!state.current.field.side && !effective.kickoff_field_task_held1c)
                throw std::invalid_argument("Kickoff header needs the observed original controller byte");
            if (state.current.field.side || (*effective.kickoff_field_task_held1c & 15u))
                retire_period_prepared_strength(state);
        }
        if (state.scheduling && (flags & 128u)) state.scheduling->special_flags = 0;
        // Canonicalize consumed bytes only when advancing an old interval save.
        state.area_sequence_result = 0;
        state.saved_ball_flight_flag = 0;
        if (state.control) state.control->travel_accumulator = *effective.kickoff_display_travel;
        state.phase = FieldSessionPhase::goal_kickoff_pending;
        state.lifecycle = lifecycle;
        break;
    }
    default:
        throw std::invalid_argument("Unsupported Classic period continuation");
    }
    validate_phase_session(state);
    return result;
}

} // namespace captain
