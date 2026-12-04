#include "captain/area_shot_terminal.hpp"
#include "captain/defender_selection.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {

bool outside_field(const FieldPhaseState& field) {
    return field_cell_at(field.ball_x, field.ball_y) == 255;
}

void sync_ball_position(PhaseSessionState& state) {
    auto& ball = *state.ball_trajectory;
    const auto& field = state.current.field;
    ball.x = static_cast<std::uint16_t>((unsigned(field.ball_x) << 8) | (ball.x & 255u));
    ball.y = static_cast<std::uint16_t>((unsigned(field.ball_y) << 8) | (ball.y & 255u));
    ball.direction = state.recovery->x_jitter_control;
}

BoundaryRestartKind route_boundary_restart(FieldPhaseState& field) {
    // CF4F runs before any of the three handlers. It clears field status,
    // keeper status and keeper penalty, while preserving the selected queue.
    for (auto& player : field.motion) player.status = 0;
    for (auto& keeper : field.keepers) {
        keeper.stun = 0;
        keeper.penalty = 0;
    }
    if (field.ball_x >= 48 && field.ball_x < 208) return BoundaryRestartKind::throw_in;
    const bool crossed_attacking_end = (field.ball_x & 128u) != (field.side == 11 ? 128u : 0u);
    return crossed_attacking_end ? BoundaryRestartKind::corner : BoundaryRestartKind::goal_kick;
}

}

bool is_opponent_area_shot_terminal_state(const PhaseSessionState& state) noexcept {
    using Phase = FieldSessionPhase;
    if (!state.action || state.action->action != 0 || !state.area_defense || !state.area_ai_target ||
        !state.keeper_area || !state.area_contact || state.area_contact->defense_action != 3)
        return false;
    switch (state.phase) {
    case Phase::keeper_area_recovery_ready:
    case Phase::keeper_area_recovered_owner:
    case Phase::selected_boundary_restart:
        return state.area_contact->result == 2;
    case Phase::selected_defense_animation:
    case Phase::capture_clearance_flight:
    case Phase::clearance_race_winner:
    case Phase::clearance_race_timeout:
    case Phase::clearance_recovery_ready:
    case Phase::clearance_recovered_owner:
        return state.area_contact->result == 3;
    default:
        return false;
    }
}

void validate_opponent_area_shot_terminal_state(const PhaseSessionState& state) {
    using Phase = FieldSessionPhase;
    const auto phase = state.phase;
    const auto& field = state.current.field;
    if (!is_opponent_area_shot_terminal_state(state) || !state.recovery || !state.control || !state.scheduling ||
        !state.experience || !state.ball_trajectory || state.pending || state.shot_progress || state.shot_flight ||
        state.area_pass_contact || state.ordinary_pass_defenses || state.ordinary_pass_candidates ||
        state.human_defense_choices || state.keeper_decision || state.area_action4_restart ||
        state.area_action4_restart_power || state.area_action4_restart_pass_counter || state.restart_options ||
        state.sampled_field_pass || state.human_pass_cursor || state.human_pass_steps || state.ordinary_pass_recipient ||
        state.keeper_menu_action || state.kickoff_receiver || state.area_special_option || state.area_special_cursor ||
        state.area_special_pressed || state.area_special_decision)
        throw std::invalid_argument("Area-shot terminal state requires its captured result contexts");
    validate_experience_state(*state.experience);

    const bool pre_deflection = phase == Phase::selected_defense_animation || phase == Phase::keeper_area_recovery_ready;
    const bool restart = phase == Phase::selected_boundary_restart;
    const bool race_setup = phase == Phase::capture_clearance_flight;
    const bool winner = phase == Phase::clearance_race_winner;
    const bool timeout = phase == Phase::clearance_race_timeout || phase == Phase::clearance_recovery_ready;
    const bool recovered = phase == Phase::keeper_area_recovered_owner || phase == Phase::clearance_recovered_owner;
    const auto& ball = *state.ball_trajectory;
    if ((field.side != 0 && field.side != 11) || state.saved_ball_flight_flag > 1 ||
        field.selected_defenders > 4 || state.area_defender_cursor >= field.selected_defenders ||
        state.action->menu_route != 1 || state.action->cursor != field.selected_defenders ||
        state.area_ai_target->recipient || state.area_ai_target->cell || state.area_ai_target->cost > 1023 ||
        state.keeper_area->selection_counter != 255 || state.control->controlled_player < 1 ||
        state.control->controlled_player > 10 || (state.control->facing != 0 && state.control->facing != 64) ||
        (state.recovery->ball_variant != 1 && state.recovery->ball_variant != 2) ||
        (recovered ? state.recovery->attack_subtype != 0 :
         (state.recovery->attack_subtype != 1 && state.recovery->attack_subtype != 2)) ||
        field.elapsed != (winner || timeout ? 1 : 0) ||
        ((pre_deflection || restart) && (field.side != 11 || field.ball_owner < 12 || field.ball_owner > 21)) ||
        ((race_setup || timeout) && (field.side != 0 || field.ball_owner < 12 || field.ball_owner > 21)) ||
        ((winner || recovered) && (field.ball_owner == 0 || field.ball_owner == 11 || field.ball_owner > 21 ||
          (field.ball_owner < 11 ? 0 : 11) != field.side)) ||
        ((race_setup || winner || timeout || recovered) && outside_field(field)) ||
        (restart && !outside_field(field)) || (field.ball_cell >= 240 && field.ball_cell != 255) ||
        ((race_setup || winner || timeout || phase == Phase::clearance_recovered_owner) &&
          field_cell_at(field.ball_x, field.ball_y) != field.ball_cell) ||
        (ball.x >> 8) != field.ball_x || (ball.y >> 8) != field.ball_y || ball.vx || ball.vy ||
        ball.direction != state.recovery->x_jitter_control || ball.flags != state.saved_ball_flight_flag)
        throw std::invalid_argument("Invalid area-shot terminal stage, ball or owner");

    // DF0D and 8C31 follow integer position writes to the new owner.
    if (winner || recovered) {
        const auto& owner = field.motion[field_motion_index(field.ball_owner)];
        if ((owner.x >> 8) != field.ball_x || (owner.y >> 8) != field.ball_y)
            throw std::invalid_argument("Area-shot terminal owner must be positioned on the ball");
    }
    if (restart && (std::any_of(field.motion.begin(), field.motion.end(),
                        [](const auto& player) { return player.status != 0; }) ||
                    std::any_of(field.keepers.begin(), field.keepers.end(),
                        [](const auto& keeper) { return keeper.stun || keeper.penalty; })))
        throw std::invalid_argument("Area-shot boundary restart requires cleared player and keeper status");

    for (const auto& team : field.teams) {
        if (team.formation >= 4 || team.defense_tactic >= 3)
            throw std::invalid_argument("Invalid area-shot terminal team");
    }
    std::array<bool, 11> selected{};
    for (unsigned slot = 0; slot < state.scheduling->selected_ids.size(); ++slot) {
        const auto id = state.scheduling->selected_ids[slot];
        if (slot >= field.selected_defenders) {
            if (id || (slot < 4 && (state.area_defense->actions[slot] != 255 || state.area_defense->subtypes[slot])))
                throw std::invalid_argument("Nonzero unused area-shot terminal defender");
            continue;
        }
        if (id > 10 || selected[id] || state.area_defense->subtypes[slot] ||
            (id == 0 ? state.area_defense->actions[slot] != 4 :
             (state.area_defense->actions[slot] != 3 && state.area_defense->actions[slot] != 5 && state.area_defense->actions[slot] != 6)))
            throw std::invalid_argument("Invalid area-shot terminal defender prefix");
        selected[id] = true;
    }
    const auto& contact = *state.area_contact;
    const auto id = state.scheduling->selected_ids[state.area_defender_cursor];
    if (!id || id != state.recovery->opposing_player || contact.cursor != state.area_defender_cursor ||
        state.area_defense->actions[contact.cursor] != 3 ||
        (contact.defense_subtype != 0 && contact.defense_subtype != 128) ||
        contact.result != state.area_sequence_result || contact.loss != contact.strength / 4)
        throw std::invalid_argument("Invalid area-shot terminal comparison");

    const bool has_race = winner || timeout || phase == Phase::clearance_recovered_owner;
    if (bool(state.clearance_flight) != (race_setup || has_race) || bool(state.clearance_race) != has_race ||
        (state.clearance_flight && !state.clearance_flight->distance_adjustment))
        throw std::invalid_argument("Invalid area-shot clearance contexts");
    if (has_race) {
        const auto& race = *state.clearance_race;
        if (race.active_candidate < 1 || race.active_candidate > 10 || race.opposing_candidate < 12 ||
            race.opposing_candidate > 21 || (!winner && race.remaining) ||
            (winner && (!race.remaining || race.remaining > state.clearance_flight->distance_adjustment ||
             (field.ball_owner != race.active_candidate && field.ball_owner != race.opposing_candidate))))
            throw std::invalid_argument("Invalid area-shot ball race");
    }
}

AreaResultDispatch advance_session_opponent_area_shot_terminal(const PhaseSessionState& input,
    const ShotContent& content, std::uint8_t x_fraction, std::uint8_t y_fraction) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::keeper_area_terminal_result || !input.action || input.action->action != 0 ||
        input.current.field.side != 11 || !input.area_contact || input.area_contact->defense_action != 3 ||
        (input.area_contact->result != 2 && input.area_contact->result != 3) || !input.experience || !content.experience)
        throw std::invalid_argument("Area-shot terminal dispatch requires result2 or result3/action3");
    auto preview = preview_area_result_dispatch(input, content);
    AreaResultDispatch result{input, std::move(preview.movement), std::nullopt, preview.route, false};
    auto& state = result.state;
    state.current.field = result.movement.state;
    const auto defender = state.recovery->opposing_player;
    result.reward = award_player_experience(*state.experience, state.current.field.roster[defender].type, 2, *content.experience);
    state.experience = result.reward->state;
    state.ball_trajectory = BallTrajectoryContext{x_fraction, y_fraction, 0, 0,
        state.recovery->x_jitter_control, state.saved_ball_flight_flag};
    sync_ball_position(state);
    if (preview.route == 2) {
        // 847F stuns the defending keeper only when the active-defender byte is set.
        if (state.control->last_carrier_cell) state.current.field.keepers[0].stun = 6;
        state.phase = FieldSessionPhase::keeper_area_recovery_ready;
    } else {
        state.phase = FieldSessionPhase::selected_defense_animation;
    }
    validate_phase_session(state);
    return result;
}

CaptureClearanceResult prepare_session_opponent_area_shot_deflection(const PhaseSessionState& input,
    const CaptureClearanceContent& content) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::selected_defense_animation || !is_opponent_area_shot_terminal_state(input))
        throw std::invalid_argument("Deflection requires the opponent area-shot action3 animation entry");
    auto state = input;
    apply_capture_clearance_placement(state.current.field, content);
    state.clearance_flight = ClearanceFlightContext{content.distance_adjustment};
    if(state.lifecycle)state.physical_ball_distance62b=content.distance_adjustment;
    state.phase = FieldSessionPhase::capture_clearance_flight;
    sync_ball_position(state);
    validate_phase_session(state);
    return {std::move(state), true, 2};
}

PhaseSessionState acknowledge_session_opponent_area_shot_timeout(const PhaseSessionState& input,
    std::uint8_t captured_facing, std::uint8_t captured_motion) {
    validate_phase_session(input);
    if (input.phase != FieldSessionPhase::clearance_race_timeout || !is_opponent_area_shot_terminal_state(input))
        throw std::invalid_argument("Area-shot timeout acknowledgement requires the pending presentation");
    auto state = input;
    state.control->facing = captured_facing;
    state.control->motion_requested = captured_motion;
    state.phase = FieldSessionPhase::clearance_recovery_ready;
    validate_phase_session(state);
    return state;
}

AreaShotRecoveryResult advance_session_opponent_area_shot_recovery(const PhaseSessionState& input,
    const ShotContent& content) {
    validate_phase_session(input);
    const bool jitter = input.phase == FieldSessionPhase::keeper_area_recovery_ready;
    if ((!jitter && input.phase != FieldSessionPhase::clearance_recovery_ready) ||
        !is_opponent_area_shot_terminal_state(input) || !content.movement)
        throw std::invalid_argument("Area-shot stationary recovery requires its prepared entry and movement content");
    AreaShotRecoveryResult result{{input}};
    auto& state = result.recovery.state;
    auto& field = state.current.field;
    auto& recovery = *state.recovery;
    if (jitter) {
        // The original special-owner cleanup at 9070 precedes result2 jitter.
        if ((recovery.special_owner_flags & 128u) && field.ball_owner == 20) {
            recovery.special_owner_flags = 0;
            field.roster[20].stamina &= 0xff00u;
            result.recovery.special_owner_cleared = true;
        }
        const auto position = jitter_loose_ball(field.ball_x, field.ball_y, field.random_first, field.random_second);
        field.ball_x = position.x;
        field.ball_y = position.y;
        recovery.x_jitter_control = position.x_jitter_control;
        sync_ball_position(state);
        if (!position.inside_field) {
            result.restart = route_boundary_restart(field);
            state.phase = FieldSessionPhase::selected_boundary_restart;
            validate_phase_session(state);
            return result;
        }
    }

    result.recovery.movement = advance_field_phase(field, content.field_players, *content.movement);
    field = result.recovery.movement->state;
    BallRecoveryInput choice{field.ball_x, field.ball_y, field.ball_owner, recovery.opposing_player,
        field.random_first, field.random_second, field.elapsed != 0, {}, {}};
    for (unsigned i = 0; i < field.motion.size(); ++i) {
        const auto& player = field.motion[i];
        choice.players[i] = {static_cast<std::uint8_t>(player.x >> 8),
            static_cast<std::uint8_t>(player.y >> 8), player.status != 0};
    }
    for (unsigned i = 0; i < field.selected_defenders; ++i)
        choice.selected_defenders.push_back({state.scheduling->selected_ids[i], state.area_defense->actions[i]});
    result.recovery.recipient = recover_stationary_ball(choice);
    const auto& recipient = *result.recovery.recipient;
    result.recovery.request_possession_sound = field.side != recipient.possession_side;
    field.side = recipient.possession_side;
    field.ball_owner = recipient.ball_owner;
    auto& owner = field.motion[field_motion_index(field.ball_owner)];
    owner.x = static_cast<std::uint16_t>((unsigned(field.ball_x) << 8) | (owner.x & 255u));
    owner.y = static_cast<std::uint16_t>((unsigned(field.ball_y) << 8) | (owner.y & 255u));
    recovery.attack_subtype = recipient.attack_subtype;
    state.phase = jitter ? FieldSessionPhase::keeper_area_recovered_owner : FieldSessionPhase::clearance_recovered_owner;
    validate_phase_session(state);
    return result;
}

}
