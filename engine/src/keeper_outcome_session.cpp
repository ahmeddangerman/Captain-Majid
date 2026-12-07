#include "captain/keeper_outcome_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/keeper_session.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/classic_direct_keeper_result.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {
using Phase = FieldSessionPhase;

bool field_player(std::uint8_t owner, std::uint8_t side) {
    return owner > side && owner <= side + 10u;
}

bool scored(std::uint8_t result, std::uint8_t attack_subtype) {
    return result == 0 || (result == 1 && (attack_subtype & 63u) < 3u);
}

bool normal_save(std::uint8_t side, const KeeperDecisionContext& decision) {
    return is_supported_session_keeper_choice(side,decision.defense_action,decision.defense_subtype);
}

std::size_t keeper_index(std::uint8_t side) {
    return side == 0 ? 0u : 1u;
}

bool matching_score(const MatchScoreContext& a, const MatchScoreContext& b) {
    return a.left_goals == b.left_goals && a.right_goals == b.right_goals && a.kickoff == b.kickoff;
}

void update_trajectory_position(PhaseSessionState& state) {
    if(!state.ball_trajectory)return;
    auto& ball = *state.ball_trajectory;
    const auto& field = state.current.field;
    ball.x = static_cast<std::uint16_t>((unsigned(field.ball_x) << 8) | (ball.x & 255u));
    ball.y = static_cast<std::uint16_t>((unsigned(field.ball_y) << 8) | (ball.y & 255u));
    ball.direction = state.recovery->x_jitter_control;
}

void discard_attack_context(PhaseSessionState& state) {
    if(state.lifecycle && state.shot_flight) {
        if(state.special_move_context && state.special_move_context->retained_area_counter61a)
            throw std::invalid_argument("Shot retirement has duplicate physical61A owners");
        if(!state.special_move_context)state.special_move_context=SpecialMoveSessionContext{};
        state.special_move_context->retained_area_counter61a=state.shot_flight->counter;
    } else if(state.lifecycle && state.keeper_area)retain_session_area_counter(state);
    state.shot_flight.reset();
    state.keeper_decision.reset();
    state.keeper_menu_action.reset();
    state.shot_progress.reset();
    state.keeper_area.reset();
    state.area_defense.reset();
    state.area_ai_target.reset();
    state.area_contact.reset();
    // C633/8BE5 retire the attempted shot, without writing606..60F.
    if(!state.lifecycle)state.human_defense_choices.reset();
}

BoundaryRestartKind enter_boundary_restart(FieldPhaseState& field) {
    // $8C6D enters $8CA4 with clear carry; $CF4F does the status cleanup.
    for (auto& player : field.motion) player.status = 0;
    for (auto& keeper : field.keepers) {
        keeper.stun = 0;
        keeper.penalty = 0;
    }
    if (field.ball_x >= 48 && field.ball_x < 208) return BoundaryRestartKind::throw_in;
    const auto end = (field.ball_x & 128u) ? 11u : 0u;
    return end == field.side ? BoundaryRestartKind::goal_kick : BoundaryRestartKind::corner;
}

bool scored_area_shot(const PhaseSessionState& state) {
    return state.phase == Phase::goal_celebration_pending &&
        (state.keeper_area || state.area_defense || state.area_ai_target || state.human_defense_choices);
}

bool is_direct_keeper_possession_handoff(const PhaseSessionState& state) noexcept {
    return is_classic_direct_keeper_result(state) && state.phase == Phase::keeper_possession &&
        !state.ball_trajectory && !state.shot_flight && !state.keeper_area && !state.keeper_decision;
}
}

bool is_session_keeper_outcome_handoff(const PhaseSessionState& state) noexcept {
    if (scored_area_shot(state)) return true;
    if(is_opponent_area_shot_session_continuation(state) &&
       (state.phase==Phase::keeper_possession || state.phase==Phase::keeper_outlet_entry))return true;
    if(is_home_area_shot_continuation_state(state) &&
       (state.phase==Phase::keeper_possession || state.phase==Phase::keeper_outlet_entry || state.phase==Phase::ball_recovery))return true;
    if (is_direct_keeper_possession_handoff(state)) return true;
    if (!state.ball_trajectory || state.shot_flight) return false;
    switch (state.phase) {
    case Phase::keeper_possession:
    case Phase::keeper_outlet_entry:
    case Phase::keeper_punch_recovery:
    case Phase::ball_recovery:
    case Phase::boundary_restart:
    case Phase::recovered_owner:
    case Phase::goal_kickoff_pending:
        return true;
    default:
        return false;
    }
}

void validate_session_keeper_outcome_handoff(const PhaseSessionState& state) {
    const auto& f = state.current.field;
    if(is_opponent_area_shot_session_continuation(state) &&
       (state.phase==Phase::keeper_possession || state.phase==Phase::keeper_outlet_entry)) {
        validate_opponent_area_shot_session_continuation(state);return;
    }
    if(is_home_area_shot_continuation_state(state) &&
       (state.phase==Phase::keeper_possession || state.phase==Phase::keeper_outlet_entry || state.phase==Phase::ball_recovery)) {
        validate_home_area_shot_continuation_state(state);return;
    }
    if(is_direct_keeper_possession_handoff(state)) {
        validate_classic_direct_keeper_result(state);return;
    }
    if (scored_area_shot(state)) {
        if (!state.score || !state.keeper_decision || !state.recovery ||
            !scored(state.keeper_decision->result_code, state.recovery->attack_subtype) ||
            !normal_save(f.side, *state.keeper_decision))
            throw std::invalid_argument("Shot goal needs its normal keeper decision and score");
        auto decision = state;
        decision.phase = f.keepers[keeper_index(f.side ^ 11u)].stun ? Phase::stunned_keeper_decided : Phase::keeper_decided;
        validate_phase_session(decision);
        return;
    }
    if (!is_session_keeper_outcome_handoff(state) || !state.action || !state.experience || !state.control ||
        !state.recovery || !state.scheduling || state.keeper_decision || state.keeper_menu_action || state.pending ||
        state.shot_progress || state.area_contact || state.keeper_area || state.area_defense || state.area_ai_target ||
        state.clearance_flight || state.clearance_race || state.restart_options || state.sampled_field_pass ||
        (state.human_defense_choices && !state.lifecycle) || state.human_pass_cursor || state.human_pass_steps ||
        state.ordinary_pass_candidates || state.ordinary_pass_recipient || state.ordinary_pass_defenses ||
        state.kickoff_receiver || state.area_special_option ||
        (state.lifecycle ? (state.area_special_cursor > 8 && state.area_special_cursor != 64 && state.area_special_cursor != 65)
                         : state.area_special_cursor > 8) ||
        state.area_special_pressed ||
        state.area_special_decision || state.area_action4_restart || state.area_action4_restart_power ||
        state.area_action4_restart_pass_counter || state.area_pass_contact)
        throw std::invalid_argument("Keeper outcome requires its ball and current match contexts");
    validate_experience_state(*state.experience);
    const auto& ball = *state.ball_trajectory;
    if ((f.side != 0 && f.side != 11) || state.area_defender_cursor ||
        (state.area_sequence_result > 4 && state.area_sequence_result != 255) ||
        ball.flags != state.saved_ball_flight_flag ||
        ball.direction != state.recovery->x_jitter_control || (ball.x >> 8) != f.ball_x || (ball.y >> 8) != f.ball_y ||
        (f.ball_cell >= 240 && f.ball_cell != 255) || f.selected_defenders > 1)
        throw std::invalid_argument("Keeper outcome ball, attack or selection context does not match");
    for (const auto& team : f.teams)
        if (team.formation >= 4 || team.defense_tactic >= 3)
            throw std::invalid_argument("Invalid keeper outcome team context");
    for (std::size_t i = f.selected_defenders; i < state.scheduling->selected_ids.size(); ++i)
        if (!state.lifecycle && state.scheduling->selected_ids[i]) throw std::invalid_argument("Invalid unused keeper outcome slot");

    const auto& own_keeper = f.keepers[keeper_index(f.side)];
    const auto other_side = static_cast<std::uint8_t>(f.side ^ 11u);
    const auto actual_cell = field_cell_at(f.ball_x, f.ball_y);
    if(state.phase==Phase::keeper_outlet_entry) {
        const bool stunned_entry=state.lifecycle && !f.selected_defenders && own_keeper.stun!=0;
        if(state.action->action || !field_player(f.ball_owner,other_side) ||
           state.recovery->opposing_player!=f.side ||
           (!stunned_entry && (f.selected_defenders!=1 || state.scheduling->selected_ids[0]!=f.side)) ||
           f.elapsed || (state.recovery->attack_subtype&63u)<3)
            throw std::invalid_argument("Direct keeper outlet entry lost its side-flipped shot or old owner");
    } else if (state.phase == Phase::goal_kickoff_pending) {
        if (!state.score || state.score->kickoff != 4 || state.current.clock.ball_mode || state.action->action ||
            !field_player(f.ball_owner, other_side) || state.recovery->opposing_player != f.side ||
            own_keeper.timer || own_keeper.penalty || own_keeper.stun ||
            (f.selected_defenders && state.scheduling->selected_ids[0] != f.side))
            throw std::invalid_argument("Keeper goal kickoff requires the conceding side and cleared keeper");
    } else if (state.phase == Phase::keeper_possession) {
        const bool stunned_outlet=state.lifecycle && !f.selected_defenders && state.action->action==1 &&
            state.area_sequence_result==1 && !own_keeper.stun;
        if (state.action->action > 1 || f.ball_owner != f.side || state.recovery->opposing_player != f.side ||
            (!stunned_outlet && (f.selected_defenders != 1 || state.scheduling->selected_ids[0] != f.side)) ||
            own_keeper.stun || f.elapsed ||
            (state.action->action == 1 && (state.recovery->attack_subtype || state.action->auxiliary ||
             f.ball_cell != actual_cell || f.ball_x != own_keeper.penalty_duration)))
            throw std::invalid_argument("Keeper possession requires the caught ball or its positioned outlet");
    } else {
        if (state.action->action || f.selected_defenders ||
            (state.recovery->opposing_player != 0 && state.recovery->opposing_player != 11) ||
            !field_player(f.ball_owner, f.side))
            throw std::invalid_argument("Keeper recovery requires a field owner and an empty defender queue");
        if (state.phase == Phase::boundary_restart) {
            if (actual_cell != 255 || std::any_of(f.motion.begin(), f.motion.end(), [](const auto& p) { return p.status != 0; }) ||
                std::any_of(f.keepers.begin(), f.keepers.end(), [](const auto& k) { return k.stun || k.penalty; }))
                throw std::invalid_argument("Keeper boundary restart requires an out-of-play ball and cleared statuses");
        } else if (state.phase == Phase::recovered_owner) {
            const auto& player = f.motion[field_motion_index(f.ball_owner)];
            if (actual_cell == 255 || f.elapsed || state.recovery->attack_subtype ||
                (player.x >> 8) != f.ball_x || (player.y >> 8) != f.ball_y)
                throw std::invalid_argument("Recovered keeper rebound needs its placed field player");
        } else if (state.recovery->opposing_player != other_side ||
            f.elapsed != (state.phase == Phase::keeper_punch_recovery ? 1 : 0)) {
            throw std::invalid_argument("Keeper recovery has the wrong defending keeper or elapsed byte");
        }
    }
}

KeeperSaveResult resolve_session_keeper_outcome(const PhaseSessionState& input,
    MatchScoreContext baseline, const ShotContent& content) {
    validate_phase_session(input);
    const bool direct_area=(is_opponent_area_shot_session_continuation(input) ||
        is_home_area_shot_continuation_state(input)) && !input.shot_flight && !input.ball_trajectory;
    if ((input.phase != Phase::keeper_decided && input.phase != Phase::stunned_keeper_decided) ||
        !input.experience || !input.recovery || !input.control || !input.scheduling || !input.action ||
        !input.keeper_decision || (!input.ball_trajectory && !direct_area) || input.area_defender_cursor ||
        input.action->action || !normal_save(input.current.field.side, *input.keeper_decision) ||
        (input.score && !matching_score(*input.score, baseline)))
        throw std::invalid_argument("Keeper outcome requires a prepared normal decision, baseline and experience");

    const auto& decision = *input.keeper_decision;
    const auto side = input.current.field.side;
    const auto defending_side = static_cast<std::uint8_t>(side ^ 11u);
    const bool goal = scored(decision.result_code, input.recovery->attack_subtype);
    if(goal && is_opponent_area_shot_session_continuation(input) && !input.human_defense_choices)
        throw std::invalid_argument("Area goal handoff requires complete captured physical choice history");
    auto state = input;
    auto& field = state.current.field;
    if (!field_player(field.ball_owner, side))
        throw std::invalid_argument("Keeper outcome requires a field player on the shooting side");
    if(!goal && decision.result_code==1) {
        // 8605/C633 flips only the side. DDFD owns the later owner/position
        // transfer; the ordinary catch's reward and timer do not run here.
        field.side=defending_side;
        if(state.special_move_context)state.area_sequence_result=decision.result_code;
        if(direct_area)state.keeper_decision.reset();else discard_attack_context(state);
        state.phase=Phase::keeper_outlet_entry;validate_phase_session(state);
        return {std::move(state),ShotEvent::special_turnover,ExperienceRewardResult{*input.experience},true};
    }
    if(!content.experience)throw std::invalid_argument("Keeper reward requires original experience content");

    const auto rewarded_id = goal ? field.ball_owner : defending_side;
    const auto reward = award_player_experience(*state.experience, field.roster[rewarded_id].type,
        goal ? 0 : 3, *content.experience);
    state.experience = reward.state;
    if (goal) {
        if (side == 11 && (state.scheduling->special_flags & 128u)) {
            // $904E clears the away special state, tactic, and stamina low bytes.
            state.scheduling->special_flags = 0;
            field.teams[1].defense_tactic = 0;
            for (unsigned id = 12; id <= 21; ++id) field.roster[id].stamina &= 0xff00u;
        }
        auto& goals = side == 0 ? baseline.left_goals : baseline.right_goals;
        goals = static_cast<std::uint8_t>(unsigned(goals) + 1u);
        state.score = baseline;
        if(state.boundary_restart) {
            state.boundary_restart->scored_goal=true;
            state.keeper_area.reset();state.area_defense.reset();
        }
        else if(content.special_moves) {
            state.boundary_restart=BoundaryRestartContext{};
            state.boundary_restart->caller=BoundaryRestartCaller::scored_goal;
            state.boundary_restart->scored_goal=true;
            state.keeper_area.reset();state.area_defense.reset();state.area_contact.reset();state.area_ai_target.reset();
        }
        if(state.special_move_context)state.area_sequence_result=decision.result_code;
        state.phase = Phase::goal_celebration_pending;
        validate_phase_session(state);
        return {std::move(state), ShotEvent::goal, reward, false};
    }

    auto& keeper = field.keepers[keeper_index(defending_side)];
    ShotOutcomeInput outcome{};
    outcome.comparison_result = decision.result_code;
    outcome.possession_side = side;
    outcome.attack_subtype = input.recovery->attack_subtype;
    outcome.defense_action = decision.defense_action;
    outcome.random_first = field.random_first;
    outcome.random_second = field.random_second;
    outcome.timer_selector = input.action->move_flags;
    outcome.keeper_timer = keeper.timer;
    outcome.keeper_penalty = keeper.penalty;
    outcome.keeper_penalty_duration = keeper.penalty_duration;
    outcome.keeper_stun = keeper.stun;
    outcome.ball_owner = field.ball_owner;
    outcome.ball_x = field.ball_x;
    outcome.ball_y = field.ball_y;
    outcome.defenders = field.selected_defenders;
    outcome.ball_active = field.elapsed;
    outcome.punch_intervals = content.punch_intervals;
    const auto save = resolve_shot_outcome(outcome);
    field.side = save.possession_side;
    field.ball_owner = save.ball_owner;
    field.ball_x = save.ball_x;
    field.ball_y = save.ball_y;
    field.elapsed = save.ball_active;
    field.selected_defenders = save.defenders;
    keeper = {save.keeper_timer, save.keeper_penalty_duration, save.keeper_penalty, save.keeper_stun};
    if (!field.selected_defenders && !state.lifecycle) state.scheduling->selected_ids.fill(0);
    if(state.boundary_restart || state.special_move_context)state.area_sequence_result=decision.result_code;
    discard_attack_context(state);
    update_trajectory_position(state);
    state.phase = save.event == ShotEvent::rebound ? Phase::ball_recovery :
        save.event == ShotEvent::keeper_catch ? Phase::keeper_possession : Phase::keeper_punch_recovery;
    validate_phase_session(state);
    return {std::move(state), save.event, reward, side != save.possession_side};
}

KeeperSaveResult acknowledge_session_keeper_outcome(const PhaseSessionState& input,
    MatchScoreContext baseline,const ShotContent& content,std::optional<std::uint8_t> sample) {
    validate_phase_session(input);
    if(input.phase!=Phase::keeper_decided && input.phase!=Phase::stunned_keeper_decided)
        throw std::invalid_argument("Keeper result acknowledgement requires its pending9 or12 outcome");
    if(input.phase==Phase::stunned_keeper_decided)return resolve_session_keeper_outcome(input,baseline,content);
    if(!input.keeper_decision || !input.action || !input.recovery)
        throw std::invalid_argument("Keeper9 effect requires its actual comparison and attacking aliases");
    const bool attack_effect=input.keeper_decision->result_code<2;
    const auto effect=attack_effect?input.action->move_effect:input.keeper_decision->effect;
    if((effect&252u)>=132u && !sample)
        throw std::invalid_argument("Keeper9 requires its actual single F3 invocation sample");
    auto state=input;
    if(sample) {
        const auto target=attack_effect?input.recovery->opposing_player:input.current.field.ball_owner;
        state.current.field.roster[target].stamina=apply_home_area_shot_presentation_effect(
            state.current.field.roster[target].stamina,effect,*sample).stamina;
    }
    return resolve_session_keeper_outcome(state,baseline,content);
}

PhaseSessionState acknowledge_session_keeper_goal(const PhaseSessionState& input, KeeperGoalAcknowledgement presented) {
    validate_phase_session(input);
    if (input.phase != Phase::goal_celebration_pending || !input.control || !input.ball_trajectory ||
        input.area_defender_cursor || presented.ball_mode ||
        !scored(input.keeper_decision->result_code, input.recovery->attack_subtype) ||
        !normal_save(input.current.field.side, *input.keeper_decision))
        throw std::invalid_argument("Keeper goal requires the acknowledged post-menu ball mode and normal decision");
    auto state = input;
    state.control->facing = presented.facing;
    state.control->motion_requested = presented.motion_requested;
    state.current.clock.script_flags = presented.script_flags;
    state.current.clock.ball_mode = presented.ball_mode;
    auto& field = state.current.field;
    field.side ^= 11u;
    auto& keeper = field.keepers[keeper_index(field.side)];
    keeper.timer = 0;
    keeper.penalty = 0;
    keeper.stun = 0;
    state.score->kickoff = 4;
    discard_attack_context(state);
    if (state.boundary_restart && state.boundary_restart->caller == BoundaryRestartCaller::scored_goal &&
        state.boundary_restart->scored_goal) {
        state.boundary_restart.reset();
    }
    state.phase = Phase::goal_kickoff_pending;
    validate_phase_session(state);
    return state;
}

AreaShotRecoveryResult advance_session_keeper_recovery(const PhaseSessionState& input,
    const ShotContent& content, std::uint8_t captured_motion) {
    validate_phase_session(input);
    const bool rebound = input.phase == Phase::ball_recovery;
    if ((!rebound && input.phase != Phase::keeper_punch_recovery) || !is_session_keeper_outcome_handoff(input))
        throw std::invalid_argument("Keeper recovery requires a prepared rebound or punch");
    if (rebound) {
        const auto& field = input.current.field;
        const auto ball = jitter_loose_ball(field.ball_x, field.ball_y, field.random_first, field.random_second);
        if (!ball.inside_field) {
            AreaShotRecoveryResult result{{input}, {}};
            auto& state = result.recovery.state;
            auto& next = state.current.field;
            if ((state.recovery->special_owner_flags & 128u) && next.ball_owner == 20) {
                state.recovery->special_owner_flags = 0;
                next.roster[20].stamina &= 0xff00u;
                result.recovery.special_owner_cleared = true;
            }
            next.ball_x = ball.x;
            next.ball_y = ball.y;
            state.recovery->x_jitter_control = ball.x_jitter_control;
            result.restart = enter_boundary_restart(next);
            state.phase = Phase::boundary_restart;
            update_trajectory_position(state);
            validate_phase_session(state);
            return result;
        }
    }
    if (!content.movement) throw std::invalid_argument("Keeper field recovery needs movement content");
    auto prepared = input;
    // The restart caller is inactive during the shared8BDF/8BE5 arithmetic.
    // Restore its saved physical history before validating the returned handoff.
    prepared.boundary_restart.reset();
    prepared.ball_trajectory.reset();
    prepared.kickoff_formation.reset();
    prepared.area_sequence_result = 255;
    prepared.control->motion_requested = captured_motion;
    auto result = rebound ? advance_session_recovery(prepared, content.field_players, *content.movement) :
        advance_session_keeper_punch_recovery(prepared, content.field_players, *content.movement);
    if(result.state.lifecycle && result.state.special_move_context) {
        // The completed C606/CE08 has reused32/33 as pointer scratch.
        // Its previous goalkeeper strength no longer represents that word.
        auto& context=*result.state.special_move_context;context.prepared_strength32.reset();
        if(!has_special_move_context_data(context))result.state.special_move_context.reset();
    }
    result.state.boundary_restart = input.boundary_restart;
    result.state.ball_trajectory = input.ball_trajectory;
    result.state.kickoff_formation = input.kickoff_formation;
    result.state.area_sequence_result = input.area_sequence_result;
    update_trajectory_position(result.state);
    validate_phase_session(result.state);
    return {std::move(result), {}};
}

KeeperOutletResult prepare_session_keeper_outlet(const PhaseSessionState& input,
    std::optional<std::uint8_t> captured_keeper_y) {
    validate_phase_session(input);
    const bool area_catch=input.lifecycle && input.phase==Phase::keeper_possession &&
        input.area_contact && input.area_contact->result==3 &&
        (is_home_area_shot_continuation_state(input) || is_opponent_area_shot_session_continuation(input));
    const bool direct_catch=is_direct_keeper_possession_handoff(input);
    if ((input.phase != Phase::keeper_possession && input.phase!=Phase::keeper_outlet_entry) ||
        !is_session_keeper_outcome_handoff(input) || (input.action->action && !area_catch && !direct_catch))
        throw std::invalid_argument("Keeper outlet requires the saved catch handoff");
    const auto side = input.current.field.side;
    const auto index = keeper_index(side);
    // A formation snapshot does not establish the keeper's current position.
    // DDFD reads the live coordinate, supplied here by an explicit observation.
    if (!captured_keeper_y) throw std::invalid_argument("Keeper outlet needs the actual keeper Y");
    auto state = input;
    auto& field = state.current.field;
    field.ball_owner=side; // DE14; ordinary catches already store this owner.
    const auto roll = field.random_first & 7u;
    const auto receiver = static_cast<std::uint8_t>(side + 5u + (roll >= 6 ? roll - 6 : roll));
    field.ball_x = field.keepers[index].penalty_duration;
    field.ball_y = *captured_keeper_y;
    field.ball_cell = field_cell_at(field.ball_x, field.ball_y);
    state.action->auxiliary = 0;
    if(state.special_move_context)field.keepers[index].stun=0; // Actual DDFD/E6EC resets the receiving keeper.
    state.recovery->ball_variant = static_cast<std::uint8_t>((field.random_first & 1u) + 1u);
    state.action->action = 1;
    state.recovery->attack_subtype = 0;
    state.phase=Phase::keeper_possession;
    update_trajectory_position(state);
    if(state.lifecycle) {
        // DDFD has completed,58 is now pending. A distinct saved operation
        // prevents a second DDFD even when catch and outlet XY happen to match.
        BoundaryRestartContext outlet{};outlet.caller=BoundaryRestartCaller::keeper_outlet;
        outlet.recipient5fc=receiver;state.boundary_restart=outlet;
        state.phase=Phase::keeper_outlet_pending;
    }
    validate_phase_session(state);
    return {std::move(state), receiver};
}

}
