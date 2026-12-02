#include "captain/special_shot_story.hpp"
#include "captain/prepared_attack.hpp"
#include <stdexcept>
#include <utility>
namespace captain {
namespace {
SpecialShotStoryStep checked(SpecialShotStoryStep step) {
    validate_phase_session(step.state);return step;
}
void require_story_stage(const PhaseSessionState& state,SpecialMoveMenuStage stage) {
    validate_phase_session(state);
    if(!state.special_move_context || !state.special_move_context->menu || !state.action ||
       !state.recovery || !state.experience || !state.special_move_context->flags448 ||
       !*state.special_move_context->flags448)
        throw std::invalid_argument("Scripted shot requires its observed story caller");
    const auto& menu=*state.special_move_context->menu;
    if(menu.stage!=stage || menu.name_space!=SpecialMoveNamespace::field_attack || menu.action ||
       menu.normalized_subtype!=18 || menu.selected_raw_subtype!=18)
        throw std::invalid_argument("Scripted shot requires its once-only accepted special18 stage");
}
}
SpecialShotStoryStep normalize_session_special_shot(const PhaseSessionState& input) {
    SpecialShotStoryStep step{normalize_session_special_move_attack(input)};
    auto& state=step.state;auto& context=*state.special_move_context;
    const auto raw=state.recovery->attack_subtype;
    if(raw==17) {
        state.current.shared_recovery_flags=0;state.current.shared_recovery_timer=0;
    } else if(raw==18) {
        if(!context.flags448)throw std::invalid_argument("Special18 requires observed flags448 before its event test");
        if(!*context.flags448) {
            *context.flags448=static_cast<std::uint8_t>(unsigned(*context.flags448)+1u);
            state.current.clock.ball_mode=0;context.menu->stage=SpecialMoveMenuStage::story_pending;
            step.presentation.push_back({ControlPresentationKind::script,70});
        }
    }
    return checked(std::move(step));
}
SpecialShotStoryStep prepare_session_scripted_shot(const PhaseSessionState& input,const ShotContent& content) {
    require_story_stage(input,SpecialMoveMenuStage::story_pending);
    const auto actor=input.current.field.ball_owner;const auto& player=input.current.field.roster[actor];
    const auto prepared=prepare_attacking_action({{actor,player.type,static_cast<std::uint8_t>(player.stamina),
        static_cast<std::uint8_t>(player.stamina>>8u),player.level},input.action->action,input.recovery->ball_variant,
        input.recovery->attack_subtype,input.current.field.side,input.current.field.selected_defenders,
        input.current.field.random_first,input.current.field.random_second,false},content.field_players,content.attack);
    SpecialShotStoryStep step{input};auto& state=step.state;auto& context=*state.special_move_context;
    state.current.field.roster[actor].stamina=prepared.energy.stamina;
    state.action->power=prepared.action_power.power;state.action->move_effect=prepared.preparation.move_effect;
    state.action->move_flags=prepared.move_flags;state.recovery->attack_subtype=prepared.action_power.subtype;
    context.move_cost43f=prepared.energy.cost;context.prepared_strength32=prepared.action_power.base;
    context.menu->stage=SpecialMoveMenuStage::story_prepared;
    return checked(std::move(step));
}
SpecialShotStoryStep register_session_scripted_goal(const PhaseSessionState& input,MatchScoreContext baseline,const ShotContent& content) {
    require_story_stage(input,SpecialMoveMenuStage::story_prepared);
    if(!content.experience)throw std::invalid_argument("Scripted goal requires its actual experience content");
    if(input.score && (input.score->left_goals!=baseline.left_goals || input.score->right_goals!=baseline.right_goals ||
       input.score->kickoff!=baseline.kickoff))throw std::invalid_argument("Scripted goal score baseline differs from captured score");
    const auto owner=input.current.field.ball_owner;
    const auto reward=award_player_experience(*input.experience,input.current.field.roster[owner].type,0,*content.experience);
    SpecialShotStoryStep step{input};auto& state=step.state;
    auto& goals=state.current.field.side?baseline.right_goals:baseline.left_goals;
    goals=static_cast<std::uint8_t>(unsigned(goals)+1u);state.score=baseline;state.experience=reward.state;
    state.special_move_context->menu.reset();
    state.keeper_area.reset();state.area_defense.reset();state.area_contact.reset();state.area_ai_target.reset();
    state.keeper_decision.reset();state.keeper_menu_action.reset();state.shot_progress.reset();state.shot_flight.reset();
    state.ball_trajectory.reset();state.pending.reset();state.clearance_flight.reset();state.clearance_race.reset();
    state.restart_options.reset();state.sampled_field_pass.reset();state.human_pass_cursor.reset();state.human_pass_steps=0;
    state.ordinary_pass_candidates.reset();state.ordinary_pass_recipient.reset();state.ordinary_pass_defenses.reset();
    state.area_action4_restart.reset();state.area_action4_restart_power.reset();state.area_action4_restart_pass_counter.reset();
    state.area_pass_contact.reset();state.area_special_option.reset();state.area_special_decision.reset();state.kickoff_receiver.reset();
    auto caller=state.boundary_restart.value_or(BoundaryRestartContext{});
    caller.caller=BoundaryRestartCaller::scored_goal;caller.scored_goal=true;
    caller.foul_formation.reset();caller.saved_variant44e.reset();state.boundary_restart=caller;
    //612/616,43C/HDC and unconsumed physical cursor bytes remain history.
    state.phase=FieldSessionPhase::goal_celebration_pending;
    step.presentation.push_back({ControlPresentationKind::script,48});
    return checked(std::move(step));
}
}
