#include "captain/area_shot_continuation.hpp"
#include "captain/keeper_session.hpp"
#include "captain/defender_selection.hpp"
#include <array>
#include <stdexcept>
namespace captain {
bool is_opponent_area_shot_continuation_state(const PhaseSessionState& s) noexcept {
 const auto p=s.phase;
 const bool stage=p==FieldSessionPhase::period_end || p==FieldSessionPhase::attack_clock_added_time ||
  (p>=FieldSessionPhase::shot_approach_ready && p<=FieldSessionPhase::stunned_keeper_pending && p!=FieldSessionPhase::shot_loose_recovery);
 return stage && s.current.field.side==11 && s.action && !s.action->action &&
  s.area_defense && s.area_ai_target && s.keeper_area && !s.area_contact;
}
void validate_opponent_area_shot_continuation_state(const PhaseSessionState& s) {
 const auto& f=s.current.field;const auto p=s.phase;
 if(!is_opponent_area_shot_continuation_state(s) || f.ball_owner<12 || f.ball_owner>21 ||
    !s.experience || !s.recovery || !s.control || !s.scheduling || s.pending || s.shot_progress ||
    s.clearance_flight || s.clearance_race || s.restart_options || s.sampled_field_pass ||
    s.human_defense_choices || s.human_pass_cursor || s.human_pass_steps || s.ordinary_pass_candidates ||
    s.ordinary_pass_recipient || s.ordinary_pass_defenses || s.keeper_decision || s.keeper_menu_action ||
    s.kickoff_receiver || s.area_special_option || s.area_special_cursor || s.area_special_pressed ||
    s.area_special_decision || s.area_action4_restart || s.area_action4_restart_power ||
    s.area_action4_restart_pass_counter || s.area_pass_contact)
  throw std::invalid_argument("Normal area-shot continuation requires only its captured contexts");
 validate_experience_state(*s.experience);
 const bool clock=p==FieldSessionPhase::period_end || p==FieldSessionPhase::attack_clock_added_time;
 const bool flight=p>=FieldSessionPhase::ball_advance_ready;
 const auto prefix=s.action->cursor;
 //82A5's empty branch skips82B8; DD0B later clears the pass flag without
 // touching0616. The retained area choices still identify an empty prefix.
 const bool empty_prefix_residue=!prefix && s.area_defender_cursor<=5;
 if(prefix>4 || (!empty_prefix_residue && s.area_defender_cursor!=prefix) || s.area_sequence_result>1 ||
    s.recovery->opposing_player>10 || (s.recovery->attack_subtype!=1 && s.recovery->attack_subtype!=2) ||
    (s.recovery->ball_variant!=1 && s.recovery->ball_variant!=2) ||
    s.action->menu_route!=(clock?1:0) || s.control->last_carrier_cell ||
    s.control->controlled_player<1 || s.control->controlled_player>10 ||
    (s.control->facing!=0 && s.control->facing!=64) || s.keeper_area->selection_counter!=255 ||
    s.area_ai_target->recipient || s.area_ai_target->cell || s.area_ai_target->cost>1023)
  throw std::invalid_argument("Invalid normal area-shot continuation context");
 for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)
  throw std::invalid_argument("Invalid normal area-shot team context");
 for(unsigned i=0;i<4;++i) {
  const auto a=s.area_defense->actions[i];
  if((i<prefix ? (a<3 || a>6) : a!=255) || s.area_defense->subtypes[i])
   throw std::invalid_argument("Invalid retained normal area-shot choices");
 }
 if(f.selected_defenders>4 || (!flight && f.selected_defenders!=prefix))
  throw std::invalid_argument("Invalid normal area-shot selected prefix");
 std::array<bool,11> ids{};
 for(unsigned i=0;i<s.scheduling->selected_ids.size();++i) {
  const auto id=s.scheduling->selected_ids[i];
  if(i>=f.selected_defenders){if(id)throw std::invalid_argument("Nonzero unused shot defender");continue;}
  if(id>10 || ids[id] || (flight && p!=FieldSessionPhase::keeper_presentation_pending && !id))
   throw std::invalid_argument("Invalid normal area-shot flight defender");
  if(!flight && (id ? (s.area_defense->actions[i]!=3 && s.area_defense->actions[i]!=5 && s.area_defense->actions[i]!=6) : s.area_defense->actions[i]!=4))
   throw std::invalid_argument("Unmodeled retained normal area-shot defender choice");
  ids[id]=true;
 }
 const bool target=p==FieldSessionPhase::shot_flight_pending || flight;
 if(bool(s.shot_flight)!=target || bool(s.ball_trajectory)!=flight)
  throw std::invalid_argument("Normal area-shot approach/flight context is missing or stale");
 // DD47 targets the home goal's two central cells for either normal subtype.
 if(target && ((s.shot_flight->destination!=5 && s.shot_flight->destination!=6) ||
    s.shot_flight->loose_ball || s.shot_flight->counter!=255))
  throw std::invalid_argument("Normal area subtypes require an on-target shot");
 if(flight) {
  const auto& t=*s.ball_trajectory;
  if(f.ball_cell>=240 || s.saved_ball_flight_flag || t.flags || t.direction!=s.recovery->x_jitter_control ||
     (t.x>>8)!=f.ball_x || (t.y>>8)!=f.ball_y || field_cell_at(f.ball_x,f.ball_y)!=f.ball_cell || f.elapsed)
   throw std::invalid_argument("Invalid normal area-shot trajectory projection");
  if((p==FieldSessionPhase::ball_advance_ready || p==FieldSessionPhase::ball_cell_callback) &&
     (f.ball_cell==s.shot_flight->destination || (!t.vx && !t.vy)))
   throw std::invalid_argument("Pending shot flight needs a moving ball before its destination");
  if(p==FieldSessionPhase::ball_arrival_callback &&
     (f.ball_x!=(f.ball_cell/12u)*8u+52u || f.ball_y!=(f.ball_cell%12u)*8u+84u))
   throw std::invalid_argument("Shot arrival must retain the original destination-center snap");
  if(p>=FieldSessionPhase::ball_arrival_callback && f.ball_cell!=s.shot_flight->destination)
   throw std::invalid_argument("Normal area-shot arrival has not reached its destination");
 }
 if(p==FieldSessionPhase::shot_keeper_entry && f.selected_defenders)
  throw std::invalid_argument("Shot keeper entry retains unresolved flight defenders");
 if((p==FieldSessionPhase::ball_already_arrived || p==FieldSessionPhase::stunned_keeper_pending) && f.selected_defenders)
  throw std::invalid_argument("Same-cell/stunned shot entry retains an impossible flight defender queue");
 if(p==FieldSessionPhase::keeper_presentation_pending &&
    (f.selected_defenders!=1 || s.scheduling->selected_ids[0] || s.recovery->opposing_player || f.keepers[0].stun))
  throw std::invalid_argument("Normal area-shot keeper setup needs the unstunned home keeper");
 if(p==FieldSessionPhase::stunned_keeper_pending && (!f.keepers[0].stun || s.recovery->opposing_player))
  throw std::invalid_argument("Normal area-shot stunned entry needs the home keeper");
 if((clock && s.current.clock.remaining) ||
    (p==FieldSessionPhase::period_end && !(static_cast<std::uint8_t>(unsigned(s.current.clock.extra_time)-f.elapsed)&128u)) ||
    (p==FieldSessionPhase::attack_clock_added_time && (!f.elapsed || !s.current.clock.extra_time || s.current.clock.ball_mode || (s.current.clock.script_flags&64u))))
  throw std::invalid_argument("Invalid normal area-shot attack clock boundary");
}
PhaseSessionResult continue_session_opponent_area_shot_after_presentation(const PhaseSessionState& input,
 std::uint8_t facing,std::uint8_t motion,const ContactPreludeContent& content,std::optional<std::uint8_t> unopposed) {
 validate_phase_session(input);
 if(input.phase!=FieldSessionPhase::keeper_area_attack_continuation || input.current.field.side!=11 ||
    !input.action || input.action->action || !input.area_defense || input.control->last_carrier_cell ||
    input.current.field.elapsed || (facing!=0 && facing!=64))
  throw std::invalid_argument("Normal area-shot continuation requires explicit post-script8 state");
 const auto count=input.current.field.selected_defenders;
 if(bool(count)==bool(unopposed) || (unopposed && *unopposed>6))
  throw std::invalid_argument("Unopposed area shot needs its captured defense action");
 for(unsigned i=0;i<count;++i) {
  const auto id=input.scheduling->selected_ids[i],action=input.area_defense->actions[i];
  if((!id && action!=4) || (id && action!=3 && action!=5 && action!=6))
   throw std::invalid_argument("Unmodeled prior area-shot defender");
 }
 if(count && input.recovery->opposing_player!=input.scheduling->selected_ids[count-1])
  throw std::invalid_argument("Area-shot continuation lost its last opposing player");
 const auto defense=count ? input.area_defense->actions[count-1] : *unopposed;
 auto state=input;state.control->facing=facing;state.control->motion_requested=motion;
 const auto applied=apply_contact_prelude({state.current,state.recovery->opposing_player,defense,true},content);
 state.current=applied.state;
 if(applied.clock.continuation==ClockContinuation::period_end)state.phase=FieldSessionPhase::period_end;
 else if(applied.clock.continuation==ClockContinuation::added_time_presentation)state.phase=FieldSessionPhase::attack_clock_added_time;
 else {state.action->menu_route=0;state.phase=FieldSessionPhase::shot_approach_ready;}
 validate_phase_session(state);return {std::move(state),applied,std::nullopt,{}};
}
PhaseSessionState resume_session_opponent_area_shot_attack_clock(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(!is_opponent_area_shot_continuation_state(input) || input.phase!=FieldSessionPhase::attack_clock_added_time)
  throw std::invalid_argument("No normal area-shot added-time presentation to resume");
 auto state=input;state.action->menu_route=0;state.phase=FieldSessionPhase::shot_approach_ready;
 validate_phase_session(state);return state;
}
SessionApproachResult prepare_session_opponent_area_shot_approach(const PhaseSessionState& input,const ShotApproachContent& content) {
 validate_phase_session(input);
 if(!is_opponent_area_shot_continuation_state(input) || input.phase!=FieldSessionPhase::shot_approach_ready)
  throw std::invalid_argument("Normal area-shot approach requires its completed attack clock");
 return prepare_session_shot_approach(input,content);
}
PhaseSessionState begin_session_opponent_area_shot_flight(const PhaseSessionState& input,const AreaShotFlightPosition& position,
 const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
 validate_phase_session(input);
 if(!is_opponent_area_shot_continuation_state(input) || input.phase!=FieldSessionPhase::shot_flight_pending)
  throw std::invalid_argument("Normal area-shot flight requires its saved approach");
 auto prepared=input;prepared.saved_ball_flight_flag=0;
 auto state=begin_prepared_session_ball_flight(prepared,position.x_fraction,position.y_fraction,geometry,velocity);
 if(state.phase==FieldSessionPhase::ball_already_arrived) {
  // E73E's same-cell return does not compute or overwrite the previous velocity.
  state.ball_trajectory->vx=position.prior_vx;state.ball_trajectory->vy=position.prior_vy;
 }
 validate_phase_session(state);return state;
}
SessionBallStepResult advance_session_opponent_area_shot_ball_cell(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(!is_opponent_area_shot_continuation_state(input))throw std::invalid_argument("Not a normal area-shot numeric flight");
 return advance_prepared_session_ball_cell(input);
}
PhaseSessionState resolve_session_opponent_area_shot_ball_cell(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(!is_opponent_area_shot_continuation_state(input))throw std::invalid_argument("Not a normal area-shot cell callback");
 return resolve_session_ball_cell(input);
}
PhaseSessionState enter_session_opponent_area_shot_keeper(const PhaseSessionState& input) {
 validate_phase_session(input);
 if(!is_opponent_area_shot_continuation_state(input) ||
    (input.phase!=FieldSessionPhase::ball_arrival_callback && input.phase!=FieldSessionPhase::ball_already_arrived) ||
    input.current.field.selected_defenders)
  throw std::invalid_argument("Normal area-shot arrival requires no unmodeled flight contacts");
 auto state=input;
 if(input.phase==FieldSessionPhase::ball_arrival_callback) {
  const auto cell=state.current.field.ball_cell;
  state.current.field.ball_x=static_cast<std::uint8_t>((cell/12u)*8u+52u);
  state.current.field.ball_y=static_cast<std::uint8_t>((cell%12u)*8u+84u);
  auto& t=*state.ball_trajectory;
  t.x=static_cast<std::uint16_t>((unsigned(state.current.field.ball_x)<<8)|(t.x&255u));
  t.y=static_cast<std::uint16_t>((unsigned(state.current.field.ball_y)<<8)|(t.y&255u));
 }
 state.phase=FieldSessionPhase::shot_keeper_entry;validate_phase_session(state);return state;
}
}
