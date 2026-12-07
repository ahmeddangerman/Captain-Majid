#include "captain/area_shot_pipeline.hpp"
#include "captain/keeper_session.hpp"
#include <stdexcept>
#include <utility>
namespace captain {
namespace {
using P=FieldSessionPhase;
template<class T> const T& need(const std::optional<T>& v,const char* message) {
 if(!v)throw std::invalid_argument(message);return *v;
}
}
bool area_shot_pipeline_consumes_random(const PhaseSessionState& s) noexcept {
 switch(s.phase) {
 case P::keeper_area_defenders_announced:case P::keeper_area_defender_next:
  return s.area_defense && s.scheduling && s.area_defender_cursor<4 &&
   s.scheduling->selected_ids[s.area_defender_cursor] && s.area_defense->actions[s.area_defender_cursor]==3;
 case P::shot_approach_ready:case P::keeper_presentation_pending:case P::stunned_keeper_pending:
 // Contact/prefix/attack clocks read E2 when regulation reaches zero. Strict
 // calls require a frozen sample before any of these clock calculations.
 case P::keeper_area_defender_compared:case P::keeper_area_prefix_done:case P::keeper_area_attack_continuation:
 case P::keeper_possession:case P::keeper_outlet_entry:case P::ball_recovery:case P::keeper_punch_recovery:
 case P::keeper_area_recovery_ready:case P::clearance_recovery_ready:case P::capture_clearance_flight:
 case P::selected_defense_animation:case P::keeper_decided:case P::stunned_keeper_decided:return true;
 default:return false;
 }
}
bool area_shot_pipeline_needs_acknowledgement(const PhaseSessionState& s) noexcept {
 switch(s.phase) {
 case P::keeper_area_contact_clock_done: case P::keeper_area_contact_added_time:
 case P::keeper_area_prefix_added_time: case P::keeper_area_attack_continuation:
 case P::attack_clock_added_time: case P::keeper_presentation_pending:
 case P::keeper_decided: case P::stunned_keeper_decided: case P::goal_celebration_pending:
 case P::selected_defense_animation: case P::clearance_race_timeout:return true;
 default:return false;
 }
}
bool supports_area_shot_pipeline(const PhaseSessionState& s) noexcept {
 if(is_opponent_area_shot_continuation_state(s) || is_opponent_area_shot_terminal_state(s) ||
    is_general_keeper_session_state(s) || is_session_keeper_outcome_handoff(s) ||
    (s.phase==P::goal_celebration_pending && s.boundary_restart && s.boundary_restart->scored_goal &&
     s.keeper_decision && s.ball_trajectory))return true;
 return s.current.field.side==11 && s.action && !s.action->action && s.area_defense &&
  s.area_ai_target && s.keeper_area &&
  s.phase>=P::keeper_area_defenders_announced && s.phase<=P::keeper_area_attack_continuation;
}
AreaShotPipelineResult step_area_shot_pipeline(const PhaseSessionState& original,
 const AreaShotPipelineInput& input,const AreaShotPipelineContent& content) {
 auto source=original;
 if(input.random_values){source.current.field.random_first=(*input.random_values)[0];source.current.field.random_second=(*input.random_values)[1];}
 validate_phase_session(source);
 if(!supports_area_shot_pipeline(source))throw std::invalid_argument("Not a general area-shot pipeline state");
 const auto p=source.phase;
 if(area_shot_pipeline_needs_acknowledgement(source)!=(input.kind==AreaShotPipelineInputKind::acknowledge))
  throw std::invalid_argument("Area-shot checkpoint requires the matching advance or explicit presentation acknowledgement");
 AreaShotPipelineResult result{source};const auto& c=content.shot;
 auto action=[&](ActionMenuResult next){result.state=std::move(next.state);result.presentation=std::move(next.presentation);};
 auto presented=[&]() -> const AreaShotPresentationObservation& {
  return need(input.presentation,"Area-shot presentation needs explicit facing and motion");
 };
 switch(p) {
 case P::keeper_area_defenders_announced:case P::keeper_area_defender_next:
  action(step_session_opponent_area_shot_defender(source,c));break;
 case P::keeper_area_defender_compared:
  result.state=advance_session_area_contact_clock(source,need(c.contact,"Missing contact content")).state;break;
 case P::keeper_area_contact_added_time:result.state=resume_session_area_contact_clock(source);break;
 case P::keeper_area_contact_clock_done:
  result.state=acknowledge_session_opponent_area_shot_contact_result(source,presented().facing,presented().motion);break;
 case P::keeper_area_contact_presented:
  action(advance_session_opponent_area_shot_defender(source).next);break;
 case P::keeper_area_prefix_done:result.state=advance_profiled_area_prefix_clock(source,c).state;break;
 case P::keeper_area_prefix_added_time:result.state=resume_session_area_prefix_clock(source);break;
 case P::keeper_area_prefix_clock_done:
  result.state=advance_session_area_result_dispatch(source,c).state;
  result.presentation.push_back({ControlPresentationKind::script,8});break;
 case P::keeper_area_attack_continuation:
  result.state=continue_session_opponent_area_shot_after_presentation(source,presented().facing,
   presented().motion,need(c.contact,"Missing contact content"),input.unopposed_defense_action).state;break;
 case P::attack_clock_added_time:result.state=resume_session_opponent_area_shot_attack_clock(source);break;
 case P::shot_approach_ready:
  result.state=prepare_session_opponent_area_shot_approach(source,need(c.approach,"Missing approach content")).state;break;
 case P::shot_flight_pending:
  if(!c.movement || !content.velocity)throw std::invalid_argument("Missing numeric shot flight content");
  result.state=begin_session_opponent_area_shot_flight(source,need(input.position,"Missing original ball fractions/velocity"),
   c.movement->geometry,*content.velocity);break;
 case P::ball_advance_ready:result.state=advance_session_opponent_area_shot_ball_cell(source).state;break;
 case P::ball_cell_callback:result.state=resolve_session_opponent_area_shot_ball_cell(source);break;
 case P::ball_arrival_callback:case P::ball_already_arrived:
  result.state=enter_session_opponent_area_shot_keeper(source);break;
 case P::shot_keeper_entry:result.state=prepare_session_keeper_entry(source);break;
 case P::keeper_presentation_pending:
  result.state=resolve_prepared_session_keeper(source,need(input.keeper_action,"Missing explicit keeper catch/punch choice"),0,
   need(input.opponent_team,"Missing original opponent team"),c);break;
 case P::stunned_keeper_pending:
  result.state=resolve_session_stunned_keeper(source,c,input.stunned_thresholds);break;
 case P::keeper_decided:case P::stunned_keeper_decided:
  result.state=acknowledge_session_keeper_outcome(source,source.score?*source.score:
   need(input.baseline_score,"Missing original score baseline"),c,
   input.presentation?input.presentation->effect_random_first:std::nullopt).state;break;
 case P::goal_celebration_pending:
  result.state=acknowledge_session_keeper_goal(source,need(input.goal_presentation,"Missing original post-goal presentation/menu state"));break;
 case P::keeper_possession:case P::keeper_outlet_entry: {
  const auto outlet=prepare_session_keeper_outlet(source,input.current_keeper_y);
  result.state=outlet.state;result.outlet_recipient=outlet.recipient;break;
 }
 case P::keeper_punch_recovery:case P::ball_recovery: {
  const auto recovery=advance_session_keeper_recovery(source,c,presented().motion);
  result.state=recovery.recovery.state;result.restart=recovery.restart;break;
 }
 case P::keeper_area_terminal_result: {
  const auto& position=need(input.position,"Missing original terminal ball fractions");
  result.state=advance_session_opponent_area_shot_terminal(source,c,position.x_fraction,position.y_fraction).state;break;
 }
 case P::keeper_area_recovery_ready:case P::clearance_recovery_ready: {
  const auto recovery=advance_session_opponent_area_shot_recovery(source,c);
  result.state=recovery.recovery.state;result.restart=recovery.restart;break;
 }
 case P::selected_defense_animation:
  if(!content.clearance)throw std::invalid_argument("Missing original deflection destinations");
  result.state=prepare_session_opponent_area_shot_deflection(source,*content.clearance).state;break;
 case P::capture_clearance_flight:
  if(!c.movement || !c.pass_race)throw std::invalid_argument("Missing original clearance race content");
  result.state=resolve_session_clearance_race(source,c.field_players,*c.movement,*c.pass_race).state;break;
 case P::clearance_race_timeout:
  result.state=acknowledge_session_opponent_area_shot_timeout(source,presented().facing,presented().motion);break;
 default:throw std::invalid_argument("Area-shot pipeline reached a pending period, owner, kickoff, outlet or restart handoff");
 }
 validate_phase_session(result.state);return result;
}
}
