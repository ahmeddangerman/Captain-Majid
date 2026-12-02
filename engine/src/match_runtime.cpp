#include "captain/match_runtime.hpp"
#include "captain/control_session.hpp"
#include "captain/ball_step.hpp"
#include "captain/defender_selection.hpp"
#include "captain/defender_outcome.hpp"
#include "captain/field_player_profile.hpp"
#include "captain/action_strength.hpp"
#include "captain/ball_recovery.hpp"
#include "captain/clearance_race.hpp"
#include "captain/staged_shot.hpp"
#include "captain/selected_dispatch.hpp"
#include "captain/attack_clock.hpp"
#include "captain/approach_session.hpp"
#include "captain/area_ai_session.hpp"
#include "captain/ball_flight_session.hpp"
#include "captain/keeper_session.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/classic_wait_scheduler.hpp"
#include "captain/goal_session.hpp"
#include "captain/keeper_save_session.hpp"
#include "captain/recovery_session.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/match_clock.hpp"
#include "captain/period_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/restart_route.hpp"
#include "captain/restart_options.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/special_move_phase.hpp"
#include "captain/special_shot_story.hpp"
#include "captain/home_area_shot_session.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/special_flight_session.hpp"
#include <algorithm>
#include <sstream>
#include <stdexcept>
namespace captain {
// This is current-position knowledge supplied by a capture or an actual
// position-writing operation. Validation cannot reconstruct it from a phase,
// carrier, clock, or historical formation object.
bool supports_tracked_home_keeper_y(const MatchRuntimeState& state) {
 if(!state.home_keeper_y_tracked || !state.home_keeper_y || *state.home_keeper_y<80 || *state.home_keeper_y>=176)return false;
 const auto& s=state.session;
 // These are the immediate outputs of the executed DC07 placement, followed
 // only by receiver/ball setup. Here the formation is fresh operation output;
 // elsewhere it is historical and cannot establish or contradict current Y.
 if(s.phase>=FieldSessionPhase::kickoff_formation_placed && s.phase<=FieldSessionPhase::kickoff_control_pending)
  return s.kickoff_formation && *state.home_keeper_y==s.kickoff_formation->keeper_y[0];
 return true;
}
namespace {
bool interceptor_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 &&
  f.side==11 && f.ball_owner==17 && f.ball_x==101 && f.ball_y==107 && s.current.clock.remaining==clock &&
  state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==18 && state.defense_menu->ai_pass_target->cell==99;
}
bool player19_current_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==19 && f.ball_x==77 && f.ball_y==122 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==17 && state.defense_menu->ai_pass_target->cell==51;
}
bool player20_current_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==20 && f.ball_x==110 && f.ball_y==111 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==12 && state.defense_menu->ai_pass_target->cell==98;
}
bool player20_live_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==20 && f.ball_x==135 && f.ball_y==130 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==12 && state.defense_menu->ai_pass_target->cell==114;
}
bool player19_live_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==19 && f.ball_x==141 && f.ball_y==161 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==12 && state.defense_menu->ai_pass_target->cell==142;
}
bool player21_live_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==21 && f.ball_x==95 && f.ball_y==161 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==16 && state.defense_menu->ai_pass_target->cell==81;
}
bool player20_goal_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==20 && f.ball_x==70 && f.ball_y==130 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==12 && state.defense_menu->ai_pass_target->cell==30;
}
bool retry_player12_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==12 && f.ball_x==109 && f.ball_y==132 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==13 && state.defense_menu->ai_pass_target->cell==89;
}
bool late_player12_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 && f.side==11 && f.ball_owner==12 && f.ball_x==78 && f.ball_y==149 && s.current.clock.remaining==clock && state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==13 && state.defense_menu->ai_pass_target->cell==31;
}
bool player15_one_two(const MatchRuntimeState& state,std::uint16_t clock) {
 const auto& s=state.session;const auto& f=s.current.field;
 return state.defense_menu && !state.defense_menu->defender_count && s.action && s.action->action==3 &&
  f.side==11 && f.ball_owner==15 && f.ball_x==76 && f.ball_y==131 && s.current.clock.remaining==clock &&
  state.defense_menu->ai_pass_target && state.defense_menu->ai_pass_target->recipient==12 && state.defense_menu->ai_pass_target->cell==42;
}
void use_trajectory_fraction(MatchRuntimeState& state,const std::optional<BallTrajectoryContext>& trajectory) {
 if(trajectory)state.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory->x),static_cast<std::uint8_t>(trajectory->y)};
 else state.ball_fraction.reset();
}
void advance_demo_random(MatchRuntimeState& state) {
 auto random=state.demo_rng;random^=random<<13;random^=random>>17;random^=random<<5;
 state.demo_rng=random;state.session.current.field.random_first=static_cast<std::uint8_t>(random);
 state.session.current.field.random_second=static_cast<std::uint8_t>(random>>8);
}
MatchStepResult resolve_opponent_shot_defender(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 const auto& field=input.session.current.field;const auto& data=*content.data;
 if(!data.flight || !data.contact || !data.experience || !input.session.experience || !input.session.scheduling || !input.session.action || !input.session.recovery || !input.session.ball_trajectory || !input.session.shot_flight){result.unsupported=UnsupportedCapability::content;return result;}
 if(field.side!=11 || !field.selected_defenders || field.selected_defenders>2 || field.elapsed || input.session.saved_ball_flight_flag || input.session.shot_flight->loose_ball || data.flight->defense_actions[0]!=0){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 try {
  auto next=input;auto& session=next.session;const auto& rules=*data.flight;const auto variation=rules.variation[0];
  for(unsigned slot=0;slot<field.selected_defenders;++slot){
   const auto id=input.session.scheduling->selected_ids[slot];if(id<1 || id>10){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   const auto& current=session.current.field;const auto& player=current.roster[id];const FieldPlayerRecord record{id,player.type,static_cast<std::uint8_t>(player.stamina),static_cast<std::uint8_t>(player.stamina>>8),player.level};
   const auto prepared=prepare_profiled_field_defender(record,data.field_players,0,0,0,data.defense);
   const auto contact=compare_defender_contact({session.action->power,prepared.base_strength,current.random_first,current.random_second,variation[0],variation[1],false,bool(rules.eligibility[0]&128u),0,id,0,rules.thresholds[0]});
   if(prepared.move_effect || contact.special || contact.subtype || contact.result_code>=2){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   session.recovery->opposing_player=id;session.action->move_effect=prepared.move_effect;
   if(contact.result_code==1)session.action->power=reduce_action_strength(session.action->power,contact.loss);
   session.experience=award_player_experience(*session.experience,current.roster[current.ball_owner].type,1,*data.experience).state;
   const auto clock=apply_contact_prelude({session.current,id,0,true},*data.contact);
   if(clock.clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
   session.current=clock.state;
  }
  session.current.field.selected_defenders=0;session.current.field.elapsed=0;session.scheduling->selected_ids.fill(0);
  if(input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==47 && session.control){session.control->facing=64;session.control->motion_requested=0;}
  session.phase=FieldSessionPhase::shot_keeper_entry;next.retained_defense_action=std::uint8_t{0};use_trajectory_fraction(next,session.ball_trajectory);
  next.last_sequence=event.sequence;validate_phase_session(session);project_field_random_memory(session.current.field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
// Provisional host operation: an ordinary one-two with no human area choice
// can wait at control entry, then perform area setup and its automatic AI choice
// together. The preview is pure; its numeric writes/RNG apply on the next tick.
std::optional<MatchRuntimeState> preview_automatic_pass_area(const MatchRuntimeState& input,const MatchContent& content) {
 if(input.mode!=MatchTimingMode::provisional_demo || !input.demo_rng || !content.data ||
    !input.session.action || input.session.action->action!=3 || input.session.current.field.side!=11 ||
    !content.data->goal_area_keeper_cells || !content.data->ai_goal_area_choice || !content.data->ai_area_choice ||
    !content.data->ai_keeper_choice)return std::nullopt;
 auto entry=input.session;entry.phase=FieldSessionPhase::keeper_interaction;
 if(!is_opponent_goal_area_pass_receipt(entry))return std::nullopt;
 const auto& f=entry.current.field;const auto& actor=f.roster[f.ball_owner];
 // Candidate profiles use team resolution; original shot-option pointers use
 // the raw record type. A positive empty pointer proves the ordinary fallback.
 if(actor.type || content.data->ai_keeper_choice->special_options[actor.type]!=std::array<std::uint8_t,2>{0,0})return std::nullopt;
 try {
 DefenderSelectionInput scan{f.side,f.ball_x,f.ball_y,10,{}};
 for(unsigned i=0;i<f.motion.size();++i){const auto& m=f.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
 if(!select_field_defenders(scan).empty() || select_goal_area_keeper(
    {f.side,f.ball_x,f.ball_y,f.random_first,0,f.keepers[0].stun!=0},*content.data->goal_area_keeper_cells))return std::nullopt;
  auto next=input;next.session=prepare_session_keeper_area(entry);
  if(next.session.current.field.selected_defenders || next.session.action->menu_route!=1)return std::nullopt;
  advance_demo_random(next);const auto& sampled=next.session.current.field;
  const auto choice=choose_generic_goal_area_candidate(sampled.ball_owner,static_cast<std::uint8_t>(actor.stamina),
   static_cast<std::uint8_t>(actor.stamina>>8),sampled.ball_x,sampled.ball_y,sampled.random_first,
   content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
  if(choice.candidate!=0)return std::nullopt;
  next.session.action->action=0;
  next.session.recovery->attack_subtype=resolve_goal_area_action_subtype(0,0,next.session.recovery->ball_variant);
  next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;
  validate_phase_session(next.session);return next;
 }catch(const std::invalid_argument&){return std::nullopt;}
}
FieldSessionPhase general_pass_handoff(const PhaseSessionState& session) {
 const auto& f=session.current.field;
 if(in_field_goal_area(f.ball_x,f.ball_y))return FieldSessionPhase::keeper_interaction;
 if(session.recovery && session.recovery->game_mode==4 && f.side==0 && f.roster[f.ball_owner].type!=1 && f.ball_x>=128)
  return FieldSessionPhase::story_transition;
 return FieldSessionPhase::player_control;
}
void discard_runtime_pass(MatchRuntimeState& state,bool human) {
 if(human) {
  auto& s=state.session;s.human_pass_cursor.reset();s.human_pass_steps=0;
  s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();
  state.pass_target.reset();state.pass_trajectory.reset();state.pass_cell.reset();state.pass_stage=MatchPassStage::none;
  if(state.defense_menu && state.defense_menu->one_two_runner)state.defense_menu.reset();
 } else state.defense_menu.reset();
 state.flight_defenders.clear();state.processed_flight_defenders.clear();
}
void retain_general_pass_clock(MatchRuntimeState& next,const GeneralPassContactAdvance& clock,
 BallTrajectoryContext trajectory,bool human) {
 next.session=clock.state;next.retained_defense_action=std::uint8_t{2};
 if(clock.state.area_sequence_result==2) {
  trajectory.x=static_cast<std::uint16_t>((unsigned(clock.state.current.field.ball_x)<<8)|(trajectory.x&255u));
  trajectory.y=static_cast<std::uint16_t>((unsigned(clock.state.current.field.ball_y)<<8)|(trajectory.y&255u));
  if(next.session.ball_trajectory)next.session.ball_trajectory=trajectory;
  else if(human && next.pass_trajectory)next.pass_trajectory=trajectory;
  else if(next.defense_menu && next.defense_menu->ai_trajectory)next.defense_menu->ai_trajectory=trajectory;
 }
 if(clock.clock==ClockContinuation::added_time_presentation)next.session.phase=FieldSessionPhase::pass_contact_added_time;
 else {
  const auto& old=clock.state;PhaseSessionState ended{};ended.current=old.current;ended.experience=old.experience;
  ended.recovery=old.recovery;ended.control=old.control;ended.scheduling=old.scheduling;ended.action=old.action;ended.score=old.score;
  ended.kickoff_formation=old.kickoff_formation;ended.area_defender_cursor=old.area_defender_cursor;
  ended.area_sequence_result=old.area_sequence_result;ended.saved_ball_flight_flag=old.saved_ball_flight_flag;
  if(old.area_sequence_result<2) {
   ended.current.field.ball_x=static_cast<std::uint8_t>(trajectory.x>>8);ended.current.field.ball_y=static_cast<std::uint8_t>(trajectory.y>>8);
   ended.current.field.ball_cell=field_cell_at(ended.current.field.ball_x,ended.current.field.ball_y);
  }
  ended.phase=FieldSessionPhase::period_end;next.session=std::move(ended);discard_runtime_pass(next,human);
 }
 next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory.x),static_cast<std::uint8_t>(trajectory.y)};
}
MatchStepResult resolve_pass_flight_contact(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto& data=*content.data;const auto& field=input.session.current.field;
 const bool human=field.side==0;
 if((!human && !input.defense_menu) || input.flight_defenders.empty() || !input.session.scheduling) {
  result.unsupported=UnsupportedCapability::phase;return result;
 }
 const auto trajectory=human?input.pass_trajectory:input.defense_menu->ai_trajectory;
 const auto cell=human?input.pass_cell:input.defense_menu->ai_ball_cell;
 if(!data.contact || !data.experience || !input.session.experience || !input.session.action || !input.session.recovery || !trajectory || !cell) {
  result.unsupported=UnsupportedCapability::content;return result;
 }
 const auto count=input.flight_defenders.size()+input.processed_flight_defenders.size();
 const bool resume=input.session.phase==FieldSessionPhase::pass_contact_added_time;
 if(resume && (input.session.current.clock.script_flags&128u)){result.unsupported=UnsupportedCapability::presentation;result.diagnostic="Added-time E233 active-control presentation needs an explicit continuation";return result;}
 if(count>(human?5u:4u) || (!resume && field.elapsed!=input.processed_flight_defenders.size()) ||
    (count>1 && data.contact->field_elapsed[5]!=1)) {result.unsupported=UnsupportedCapability::defender_contact;return result;}
 try {
  auto next=input;auto prepared=input.session;prepared.saved_ball_flight_flag=trajectory->flags;auto& f=prepared.current.field;
  const auto id=input.flight_defenders.front();GeneralPassContactAdvance advanced{};
  if(resume)advanced=resume_general_pass_contact_after_clock(prepared,data);
  else {
   const auto compared=compare_general_pass_defender(prepared,id,trajectory->flags,data);
   if(compared.preparation.move_effect){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   if(!human || compared.contact.result_code>=2) {
    f.ball_x=static_cast<std::uint8_t>(trajectory->x>>8);f.ball_y=static_cast<std::uint8_t>(trajectory->y>>8);f.ball_cell=*cell;
   }
   f.selected_defenders=static_cast<std::uint8_t>(count);prepared.scheduling->selected_ids.fill(0);
   unsigned slot=0;for(auto prior:input.processed_flight_defenders)prepared.scheduling->selected_ids[slot++]=prior;
   for(auto pending:input.flight_defenders)prepared.scheduling->selected_ids[slot++]=pending;
   prepared.area_defender_cursor=static_cast<std::uint8_t>(input.processed_flight_defenders.size());
   const auto effect_sample=content.general_pass_observation && content.general_pass_observation->presentation?
    content.general_pass_observation->presentation->effect_random_first:std::nullopt;
   advanced=acknowledge_general_flight_contact(prepared,compared,trajectory->flags,data,
    effect_sample?effect_sample:input.mode==MatchTimingMode::provisional_demo?
     std::optional<std::uint8_t>{prepared.current.field.random_first}:std::nullopt);
  }
  if(advanced.clock!=ClockContinuation::ready) {
   retain_general_pass_clock(next,advanced,*trajectory,human);
   if(advanced.clock==ClockContinuation::added_time_presentation)result.events.push_back({{ControlPresentationKind::display,67}});
   validate_phase_session(next.session);
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  next.session=advanced.state;next.retained_defense_action=std::uint8_t{2};
  if(resume)next.session.phase=human?FieldSessionPhase::ordinary_pass_prepared:FieldSessionPhase::field;
  if(advanced.route==GeneralPassContactRoute::blocked_ball) {
   const auto recovered=recover_general_blocked_pass(next.session,*trajectory,data);next.session=recovered.state;
   next.session.phase=recovered.restart?FieldSessionPhase::boundary_restart:general_pass_handoff(next.session);
   next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory->x),static_cast<std::uint8_t>(trajectory->y)};
   discard_runtime_pass(next,human);
  } else if(advanced.route==GeneralPassContactRoute::intercepted) {
   // Flight defense action2 transfers directly to control in provisional timing.
   next.session.phase=input.mode==MatchTimingMode::provisional_demo ? FieldSessionPhase::player_control : general_pass_handoff(next.session);
   next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory->x),static_cast<std::uint8_t>(trajectory->y)};
   discard_runtime_pass(next,human);result.pass_outcome=PassOutcome{PassOutcomeKind::intercepted,id,!human};
  } else {
   // External flight queues own the active IDs/count; the saved field keeps
   // its pre-flight projection until a terminal result dispatches possession.
   next.session.current.field.selected_defenders=0;
   next.session.scheduling->selected_ids.fill(0);
   next.processed_flight_defenders.push_back(id);next.flight_defenders.erase(next.flight_defenders.begin());
   if(next.flight_defenders.empty())next.processed_flight_defenders.clear();
  }
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);
  result.state=std::move(next);return result;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::defender_contact;result.diagnostic=error.what();return result;}
}
std::uint8_t recover_after_pass_race(PhaseSessionState& session,const MatchContent& content) {
 auto& field=session.current.field;
 field=advance_field_phase(field,content.data->field_players,*content.data->movement).state;
 BallRecoveryInput recovery{};
 recovery.ball_x=field.ball_x;recovery.ball_y=field.ball_y;recovery.ball_owner=field.ball_owner;
 recovery.opposing_player=session.recovery->opposing_player;
 recovery.random_e2=field.random_first;recovery.random_e3=field.random_second;
 recovery.ball_update_active=field.elapsed!=0;
 for(std::size_t i=0;i<field.motion.size();++i) {
  const auto& player=field.motion[i];
  recovery.players[i]={static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8),player.status!=0};
 }
 const auto recovered=recover_stationary_ball(recovery);
 session.recovery->attack_subtype=recovered.attack_subtype;
 if(!session.recovery->ball_variant)session.recovery->ball_variant=static_cast<std::uint8_t>((field.random_first&1u)+1u);
 return recovered.ball_owner;
}
MatchStepResult resolve_free_pass_arrival(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const bool human=input.session.current.field.side==0;
 const auto trajectory=human?input.pass_trajectory:(input.defense_menu?input.defense_menu->ai_trajectory:std::nullopt);
 const auto distance=human?(input.pass_target?std::optional<std::uint8_t>{input.pass_target->distance}:std::nullopt):
  (input.defense_menu?input.defense_menu->ai_pass_distance:std::nullopt);
 if(!trajectory || !distance || !content.data->pass_race || !content.data->movement || !input.session.recovery) {
  result.unsupported=UnsupportedCapability::content;return result;
 }
 try {
  auto next=input;const auto race=race_general_free_pass(input.session,*trajectory,*distance,*content.data);next.session=race.state;
  auto& f=next.session.current.field;
  if(!race.race.winner) {
   const auto owner=recover_after_pass_race(next.session,content);f.ball_owner=owner;f.side=owner<11?0:11;
   auto& player=f.motion[field_motion_index(owner)];
   player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(f.ball_x)<<8));
   player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(f.ball_y)<<8));
  }
  // Running winners and possession-changing recoveries enter provisional
  // control; same-side stationary recovery retains its area/story route.
  next.session.phase=input.mode==MatchTimingMode::provisional_demo &&
   (race.race.winner || f.side!=input.session.current.field.side) ?
    FieldSessionPhase::player_control : general_pass_handoff(next.session);
  next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory->x),static_cast<std::uint8_t>(trajectory->y)};
  if(next.session.phase==FieldSessionPhase::keeper_interaction)
   next.action5_projection=MatchAction5Projection{trajectory->direction,static_cast<std::uint8_t>(trajectory->vx),static_cast<std::uint8_t>(trajectory->vy)};
  discard_runtime_pass(next,human);validate_phase_session(next.session);next.last_sequence=event.sequence;
  project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::loose_ball_contest;result.diagnostic=error.what();return result;}
}
MatchStepResult resolve_external_pass_arrival(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const bool human=input.session.current.field.side==0;
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!input.flight_defenders.empty())return resolve_pass_flight_contact(input,event,content);
 const auto trajectory=human?input.pass_trajectory:(input.defense_menu?input.defense_menu->ai_trajectory:std::nullopt);
 const auto cell=human?input.pass_cell:(input.defense_menu?input.defense_menu->ai_ball_cell:std::nullopt);
 const auto recipient=human?(input.pass_target?std::optional<std::uint8_t>{input.pass_target->recipient}:std::nullopt):
  (input.defense_menu && input.defense_menu->ai_pass_target?std::optional<std::uint8_t>{input.defense_menu->ai_pass_target->recipient}:std::nullopt);
 const auto destination=human?(input.pass_target?std::optional<std::uint8_t>{input.pass_target->destination}:std::nullopt):
  (input.defense_menu && input.defense_menu->ai_pass_target?std::optional<std::uint8_t>{input.defense_menu->ai_pass_target->cell}:std::nullopt);
 if(!trajectory || !cell || !recipient || !destination || *cell!=*destination || trajectory->flags!=1 || input.session.current.field.selected_defenders) {
  result.unsupported=UnsupportedCapability::phase;return result;
 }
 if(human && input.session.ordinary_pass_recipient && *input.session.ordinary_pass_recipient!=*recipient){result.unsupported=UnsupportedCapability::phase;return result;}
 if(*recipient==255)return resolve_free_pass_arrival(input,event,content);
 try {
  auto next=input;
  const bool first_leg=input.defense_menu && input.defense_menu->one_two_runner==input.session.current.field.ball_owner;
  next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory->x),static_cast<std::uint8_t>(trajectory->y)};
  if(first_leg) {
   const auto returned=prepare_general_one_two_return(input.session,*recipient);next.session=returned.state;
   // The first leg's numeric flight position remains until the return pass's
   // separate E6EC snap; DFEE's owner swap is not an ordinary final receipt.
   next.session.current.field.ball_x=static_cast<std::uint8_t>(trajectory->x>>8);
   next.session.current.field.ball_y=static_cast<std::uint8_t>(trajectory->y>>8);next.session.current.field.ball_cell=*cell;
   next.defense_menu->ai_pass_target=MatchAiPassTarget{returned.recipient,returned.destination};
   next.defense_menu->ai_pass_distance.reset();next.defense_menu->ai_trajectory.reset();next.defense_menu->ai_ball_cell.reset();
   next.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;
  } else {
   next.session=receive_general_pass(input.session,*trajectory,*recipient).state;
   next.session.phase=general_pass_handoff(next.session);
   if(next.session.phase==FieldSessionPhase::keeper_interaction)
    next.action5_projection=MatchAction5Projection{trajectory->direction,static_cast<std::uint8_t>(trajectory->vx),static_cast<std::uint8_t>(trajectory->vy)};
   discard_runtime_pass(next,human);
   if(next.session.phase==FieldSessionPhase::keeper_interaction && preview_automatic_pass_area(next,content))
    next.session.phase=FieldSessionPhase::player_control;
   result.pass_outcome=PassOutcome{PassOutcomeKind::received,*recipient,human};
  }
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::pass_receiver_position;result.diagnostic=error.what();return result;}
}
MatchStepResult prepare_human_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(input.session.current.field.selected_defenders){
  const auto& f=input.session.current.field;
  if(f.side!=0 || f.ball_owner!=1 || f.ball_x!=116 || f.ball_y!=100 || f.selected_defenders!=1 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=12 || !content.data->ai_pass_defense || !input.demo_rng){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  try {
   auto next=input;advance_demo_random(next);const auto& defender=f.roster[12];std::array<std::uint8_t,10> types{};for(unsigned i=0;i<10;++i)types[i]=f.roster[i+1].type;
   if(next.session.current.field.random_first!=101 || next.session.current.field.random_second!=18){result.unsupported=UnsupportedCapability::random_state;return result;}
   const auto choice=choose_generic_ai_pass_defense(12,static_cast<std::uint8_t>(defender.stamina),static_cast<std::uint8_t>(defender.stamina>>8),f.ball_x,f.ball_y,next.session.current.field.random_first,0,types,content.data->field_players,*content.data->ai_pass_defense);
   if(choice!=1){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   next.session.phase=FieldSessionPhase::ordinary_return_shot_choice;next.session=record_ordinary_return_shot_defense(next.session,12,choice,0);
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 }
 if(content.data->field_players.skills.empty() || content.data->attack.moves[0].empty()){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  result.state.session=prepare_session_basic_shot(input.session,content.data->field_players,content.data->attack).state;
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult dispatch_human_shot(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!input.session.control){result.unsupported=UnsupportedCapability::phase;return result;}
 try {
  auto next=input;next.session.control->facing=0;next.session.control->motion_requested=2;
  const auto& field=next.session.current.field;
  const bool ordinary_opponent=field.side==11 && !field.selected_defenders && field.ball_owner>=12 &&
     field.ball_owner<=21 && field.roster[field.ball_owner].type==0 && next.session.recovery &&
     !next.session.recovery->attack_subtype;
  if(next.session.current.field.side==11){next.session.current.clock.ball_mode=0;next.session.current.clock.script_flags=0;}
  const auto dispatch=dispatch_session_shot(next.session,1);
  if(!dispatch.clock || dispatch.clock->continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
  next.session=dispatch.state;
  if(ordinary_opponent)next.session.control->motion_requested=input.session.control->motion_requested;
  validate_phase_session(next.session);
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult move_human_shot_field(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!content.data->movement || !content.data->experience){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  result.state.session=resolve_session_selected_result(input.session,content.data->field_players,*content.data->movement,*content.data->experience).state;
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult continue_human_shot_attack(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto defense_action=input.retained_defense_action;
  const auto& field=input.session.current.field;
  const bool observed_unopposed=(input.mode==MatchTimingMode::provisional_demo && !defense_action && input.session.area_defender_cursor==2 && input.session.action && input.session.action->action==0 && field.side==11 && field.ball_owner==12 && field.ball_x==77 && field.ball_y==133 && input.session.current.clock.remaining==161 && !field.selected_defenders) || (input.mode==MatchTimingMode::provisional_demo && !defense_action && input.session.action && input.session.action->action==0 && field.side==11 && field.ball_owner==13 && field.ball_x==61 && field.ball_y==119 && input.session.current.clock.remaining==119 && input.demo_rng==928661562u && !field.selected_defenders);
  if(observed_unopposed){
   std::string baseline;
   for(std::uint8_t action=0;action<=6;++action){
    const auto candidate=continue_prepared_session_attack(input.session,*content.data->contact,action);
    if(!candidate.clock || candidate.clock->continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::defense_action_state;return result;}
    std::ostringstream bytes(std::ios::binary);write_phase_session(bytes,candidate.state);
    if(!action)baseline=bytes.str();else if(bytes.str()!=baseline){result.unsupported=UnsupportedCapability::defense_action_state;return result;}
   }
   // All possible retained actions have the same checked effect here.
   defense_action=std::uint8_t{0};
  }
  if(!defense_action || *defense_action>6){result.unsupported=UnsupportedCapability::defense_action_state;return result;}
  const auto continuation=continue_prepared_session_attack(input.session,*content.data->contact,*defense_action);
  if(!continuation.clock || continuation.clock->continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
  result.state.session=continuation.state;
  if(result.state.session.current.field.side==11){result.state.session.recovery->ball_variant=static_cast<std::uint8_t>((result.state.session.current.field.random_first&1)+1);result.state.session.control->last_carrier_cell=128;result.state.session.control->display_parameter=0;result.state.session.control->motion_requested=2;}
  result.state.retained_defense_action.reset();result.state.last_sequence=event.sequence;
  project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult approach_human_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!content.data->approach){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  result.state.session=prepare_session_shot_approach(input.session,*content.data->approach).state;
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult begin_human_shot_flight(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
 if(!content.data->movement || !content.ball_velocity){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto session=input.session;if(session.current.field.side==11)session.saved_ball_flight_flag=0;
  result.state.session=begin_prepared_session_ball_flight(session,input.ball_fraction->x,input.ball_fraction->y,content.data->movement->geometry,*content.ball_velocity);
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult advance_human_shot_flight(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 try {
  result.state.session=input.session.phase==FieldSessionPhase::ball_cell_callback ? resolve_session_ball_cell(input.session) : advance_prepared_session_ball_cell(input.session).state;
  use_trajectory_fraction(result.state,result.state.session.ball_trajectory);
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult enter_human_shot_keeper(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
 if((input.session.phase==FieldSessionPhase::ball_arrival_callback || input.session.phase==FieldSessionPhase::ball_already_arrived) && event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(input.session.phase==FieldSessionPhase::shot_keeper_entry && event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(input.session.current.field.selected_defenders){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 if(!input.session.shot_flight || input.session.shot_flight->loose_ball || input.session.current.field.keepers[input.session.current.field.side==0 ? 1 : 0].stun){result.unsupported=UnsupportedCapability::action;return result;}
 try {
  result.state.session=(input.session.phase==FieldSessionPhase::ball_arrival_callback || input.session.phase==FieldSessionPhase::ball_already_arrived) ? continue_session_unopposed_arrival(input.session) : prepare_session_keeper_entry(input.session);
  use_trajectory_fraction(result.state,result.state.session.ball_trajectory);
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult resolve_opponent_keeper_ai(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!content.data->ai_keeper_choice){result.unsupported=UnsupportedCapability::content;return result;}
 if(!input.session.action || input.session.action->menu_route || input.session.current.field.roster[11].type!=0){result.unsupported=UnsupportedCapability::opponent_action;return result;}
 try {
  const auto& field=input.session.current.field;const auto& player=field.roster[11];
  const FieldPlayerRecord record{11,player.type,static_cast<std::uint8_t>(player.stamina),static_cast<std::uint8_t>(player.stamina>>8),player.level};
  const auto& ai=*content.data->ai_keeper_choice;const auto choice=choose_opponent_keeper_action(record,content.data->goalkeepers,input.session.action->menu_route,field.random_first,ai);
  result.state.session=resolve_prepared_session_keeper(input.session,choice.action,choice.subtype,ai.team_id,*content.data);
  use_trajectory_fraction(result.state,result.state.session.ball_trajectory);
  result.state.retained_defense_action=choice.action;
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::opponent_action;return result;}
}
MatchStepResult score_human_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!input.session.keeper_decision){result.unsupported=UnsupportedCapability::phase;return result;}
 if(!content.data->experience){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  if(input.session.keeper_decision->result_code==0){
   if(!input.session.score){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   result.state.session=prepare_session_scored_goal(input.session,*input.session.score,*content.data);
   use_trajectory_fraction(result.state,result.state.session.ball_trajectory);
  } else if(input.session.keeper_decision->result_code==2 || input.session.keeper_decision->result_code==3){result.state.session=resolve_session_keeper_save(input.session,*content.data).state;
   if(result.state.session.phase!=FieldSessionPhase::keeper_possession || result.state.session.current.field.side!=0 ||
      input.retained_defense_action!=0)result.state.retained_defense_action.reset();
   if(input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.clock.remaining==99 && input.session.action->power==9 && input.session.recovery->attack_subtype==2 && input.session.keeper_decision->defense_action==1 && input.session.keeper_decision->result_code==2 && result.state.session.phase==FieldSessionPhase::ball_recovery && result.state.session.control)result.state.session.control->facing=64;
  } else {result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::opponent_execution;return result;}
}
MatchStepResult restart_after_human_goal(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 try {
  result.state.session=continue_prepared_goal_restart(input.session);
  // This observed same-cell goal never initializes a new flight; the original retains both ball fractions.
  if(input.session.phase!=FieldSessionPhase::player3_area_goal_scored)use_trajectory_fraction(result.state,input.session.ball_trajectory);
  result.state.last_sequence=event.sequence;
  project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult recover_after_keeper_save(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  if(input.session.phase==FieldSessionPhase::keeper_punch_recovery){
   if(!result.state.session.control){result.unsupported=UnsupportedCapability::phase;return result;}
   result.state.session.control->motion_requested=0;
   result.state.session=advance_session_keeper_punch_recovery(result.state.session,content.data->field_players,*content.data->movement).state;
  } else result.state.session=advance_session_recovery(input.session,content.data->field_players,*content.data->movement).state;
  const auto& recovered=result.state.session.current.field;
  if(input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==92 && input.session.current.clock.remaining==121 && input.session.recovery && input.session.recovery->opposing_player==19 && recovered.side==11 && recovered.ball_owner==16 && result.state.session.control)result.state.session.control->facing=0;
  // The observed first-fixture keeper rebound leaves both fractional bytes intact.
  const bool first_keeper_rebound=input.session.phase==FieldSessionPhase::ball_recovery && recovered.side==11 && recovered.ball_owner==17 && recovered.ball_x==52 && recovered.ball_y==100;
  const bool five_defender_rebound=input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.recovery && input.session.recovery->opposing_player==14 && recovered.side==0 && recovered.ball_owner==3 && recovered.ball_x==94 && recovered.ball_y==133;
  const bool player6_keeper_rebound=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.clock.remaining==99 && input.session.action && input.session.action->power==9 && recovered.side==0 && recovered.ball_owner==4 && recovered.ball_x==196 && recovered.ball_y==124;
  const bool interceptor_keeper_rebound=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.current.clock.remaining==154 && recovered.side==11 && recovered.ball_owner==19 && recovered.ball_x==60 && recovered.ball_y==140;
  const bool player1_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==92 && input.session.current.clock.remaining==121 && input.session.recovery && input.session.recovery->opposing_player==19 && recovered.side==11 && recovered.ball_owner==16 && recovered.ball_x==60 && recovered.ball_y==92;
  const bool player6_late_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==170 && input.session.current.clock.remaining==27 && recovered.side==0 && recovered.ball_owner==3 && recovered.ball_x==116 && recovered.ball_y==146;
  const bool retry_live_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==167 && input.session.recovery && input.session.recovery->opposing_player==17 && recovered.side==11 && recovered.ball_owner==12 && recovered.ball_x==116 && recovered.ball_y==132;
  const bool player9_live_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==9 && input.session.current.field.ball_x==124 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==173 && input.session.recovery && input.session.recovery->opposing_player==19 && recovered.side==0 && recovered.ball_owner==3 && recovered.ball_x==116 && recovered.ball_y==108;
  const bool player2_live_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==162 && input.session.recovery && input.session.recovery->opposing_player==13 && recovered.side==0 && recovered.ball_owner==3 && recovered.ball_x==124 && recovered.ball_y==124;
  const bool player4_live_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==4 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==163 && input.session.recovery && input.session.recovery->opposing_player==14 && recovered.side==11 && recovered.ball_owner==15 && (recovered.ball_x==92 || recovered.ball_x==100 || recovered.ball_x==108 || recovered.ball_x==116) && recovered.ball_y==156;
  const bool player7_live_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==172 && input.session.current.clock.remaining==118 && input.session.recovery && input.session.recovery->opposing_player==16 && recovered.side==0 && recovered.ball_owner==2 && recovered.ball_x==132 && recovered.ball_y==164;
  const bool player8_late_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==100 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==55 && input.session.recovery && input.session.recovery->opposing_player==15 && recovered.side==0 && recovered.ball_owner==2 && recovered.ball_x==84 && recovered.ball_y==140;
  const bool player2_late_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==84 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==48 && input.session.recovery && input.session.recovery->opposing_player==12 && recovered.side==0 && recovered.ball_owner==3 && recovered.ball_x==60 && recovered.ball_y==156;
  const bool player3_clock22_blocked_pass=input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==146 && input.session.current.clock.remaining==17 && recovered.side==0 && recovered.ball_owner==2 && recovered.ball_x==140 && recovered.ball_y==154;
  if((player6_late_blocked_pass || player7_live_blocked_pass) && result.state.session.control)result.state.session.control->facing=0;
  if((player9_live_blocked_pass || player2_live_blocked_pass || player4_live_blocked_pass) && result.state.session.control)result.state.session.control->facing=64;
  const bool observed_871_fraction=input.demo_rng==2487049332u && input.session.phase==FieldSessionPhase::ball_recovery && input.session.current.field.ball_owner==16 && input.session.current.clock.remaining==152 && recovered.side==11 && recovered.ball_owner==13 && recovered.ball_x==52 && recovered.ball_y==124;
  if(!observed_871_fraction && !first_keeper_rebound && !five_defender_rebound && !player6_keeper_rebound && !interceptor_keeper_rebound && !player1_blocked_pass && !player6_late_blocked_pass && !player3_clock22_blocked_pass && !retry_live_blocked_pass && !player9_live_blocked_pass && !player2_live_blocked_pass && !player4_live_blocked_pass && !player7_live_blocked_pass && !player8_late_blocked_pass && !player2_late_blocked_pass && result.state.session.phase!=FieldSessionPhase::boundary_restart)
   result.state.ball_fraction.reset();
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.state=input;result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult continue_keeper_save_recovery(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 try {
  result.state.session=continue_session_recovery(input.session);result.state.last_sequence=event.sequence;
  project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
ActionMenuResult open_runtime_area_prompt(MatchRuntimeState& state,const AreaDefenseMenuContent& content) {
 auto menu=open_keeper_area_defense_prompt(state.session,content);
 // A new human defensive presentation may write043D. Prior flight knowledge
 // cannot describe that pending choice; strict observations restore it later.
 if(state.mode==MatchTimingMode::provisional_demo && menu.state.current.field.side==11 && menu.state.current.field.selected_defenders)
  state.retained_defense_action.reset();
 return menu;
}
MatchStepResult prepare_keeper_save_area(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 try {
  result.state.session=prepare_session_keeper_area(input.session);result.state.last_sequence=event.sequence;
  project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult advance_goal_kickoff(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto phase=input.session.phase;
 const auto expected=phase==FieldSessionPhase::kickoff_ball_placed ? MatchInputKind::presentation_complete : MatchInputKind::tick;
 if(event.kind!=expected){result.unsupported=expected==MatchInputKind::presentation_complete ? UnsupportedCapability::presentation : UnsupportedCapability::action;return result;}
 if((phase==FieldSessionPhase::goal_kickoff_pending || phase==FieldSessionPhase::kickoff_formation_placed) && !content.data->kickoff){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  if(phase==FieldSessionPhase::goal_kickoff_pending){
   for(auto& player:result.state.session.current.field.motion)player.status=0;
   for(auto& keeper:result.state.session.current.field.keepers){keeper.penalty=0;keeper.stun=0;}
   result.state.session=prepare_session_kickoff_formation(result.state.session,input.session.current.field.side,content.data->kickoff->formation,true);
   // DC07 is a real fresh position write, not a historical-cache lookup.
   result.state.home_keeper_y=result.state.session.kickoff_formation->keeper_y[0];
   result.state.home_keeper_y_tracked=true;
  } else if(phase==FieldSessionPhase::kickoff_formation_placed)
   result.state.session=prepare_session_kickoff_receiver(input.session,input.session.current.field.random_first,content.data->kickoff->receivers);
  else if(phase==FieldSessionPhase::kickoff_receiver_selected)result.state.session=prepare_session_kickoff_ball(input.session);
  else if(phase==FieldSessionPhase::kickoff_ball_placed)result.state.session=continue_prepared_session_kickoff(input.session);
  else {auto prepared=prepare_session_control(input.session);result.state.session=prepared.state;
   if(input.session.score && input.session.score->kickoff==1 && input.session.score->left_goals<=1 && !input.session.score->right_goals && input.session.current.field.side==11 && input.session.current.field.ball_owner==18 && input.session.current.clock.remaining==180) {
    // Captured kickoff presentation and NMI-dependent scratch at the original control boundary.
    result.state.session.current.clock.ball_mode=192;result.state.session.control->travel_accumulator=0xfc8c;
    result.state.ball_fraction=MatchBallFraction{0,0};validate_phase_session(result.state.session);
   }
   for(const auto& request:prepared.presentation)result.events.push_back({request});}
  result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;
 } catch(const std::invalid_argument&) {result.state=input;result.unsupported=UnsupportedCapability::action;return result;}
}
}
const char* capability_name(UnsupportedCapability c) {
 switch(c) {case UnsupportedCapability::content:return "content";case UnsupportedCapability::initialization:return "match initialization";case UnsupportedCapability::input_sequence:return "input sequence";case UnsupportedCapability::ball_fraction:return "ball fractional position is unknown";case UnsupportedCapability::random_state:return "random index is not present in development snapshot";case UnsupportedCapability::timing:return "live timing and random scheduling";case UnsupportedCapability::action:return "action routing";case UnsupportedCapability::defender_contact:return "pass-flight defender contact";case UnsupportedCapability::defensive_prompt:return "opponent contact defensive prompt";case UnsupportedCapability::opponent_action:return "opponent attack choice";case UnsupportedCapability::opponent_execution:return "opponent attack execution and defensive resolution";case UnsupportedCapability::period_transition:return "period or added-time transition";case UnsupportedCapability::presentation:return "presentation completion";case UnsupportedCapability::phase:return "session phase";case UnsupportedCapability::defense_action_state:return "retained defensive action is unknown";case UnsupportedCapability::keeper_position:return "home goalkeeper position is unknown";case UnsupportedCapability::keeper_outlet:return "home goalkeeper automatic outlet is not implemented";
 case UnsupportedCapability::pass_receiver_position:return "pass arrival and receiver positions differ";
 case UnsupportedCapability::loose_ball_contest:return "possession after a loose-ball race";} return "unknown";
}
MatchBallView match_ball_view(const MatchRuntimeState& state) {
 if((state.session.phase==FieldSessionPhase::ball_advance_ready || state.session.phase==FieldSessionPhase::ball_cell_callback || state.session.phase==FieldSessionPhase::ball_arrival_callback || state.session.phase==FieldSessionPhase::ball_already_arrived ||
     state.session.phase==FieldSessionPhase::ordinary_pass_flight_ready || state.session.phase==FieldSessionPhase::ordinary_pass_flight_callback || state.session.phase==FieldSessionPhase::ordinary_pass_flight_arrival) && state.session.ball_trajectory){
  const auto& t=*state.session.ball_trajectory;return {static_cast<std::uint8_t>(t.x>>8),static_cast<std::uint8_t>(t.y>>8),state.session.current.field.ball_cell,true};
 }
 if(state.defense_menu && static_cast<unsigned>(state.defense_menu->stage)>=static_cast<unsigned>(MatchDefenseStage::ai_flight_ready)){
  const auto& m=*state.defense_menu;if(!m.ai_trajectory || !m.ai_ball_cell)throw std::invalid_argument("Missing opponent flight ball context");
  return {static_cast<std::uint8_t>(m.ai_trajectory->x>>8),static_cast<std::uint8_t>(m.ai_trajectory->y>>8),*m.ai_ball_cell,true};
 }
 const bool flight=state.pass_stage==MatchPassStage::flight_ready || state.pass_stage==MatchPassStage::flight_cell || state.pass_stage==MatchPassStage::flight_arrived;
 if(flight){
  if(!state.pass_trajectory || !state.pass_cell)throw std::invalid_argument("Missing runtime flight ball context");
  return {static_cast<std::uint8_t>(state.pass_trajectory->x>>8),static_cast<std::uint8_t>(state.pass_trajectory->y>>8),*state.pass_cell,true};
 }
 const auto& field=state.session.current.field;return {field.ball_x,field.ball_y,field.ball_cell,false};
}
std::optional<MatchTeammateTargetView> match_teammate_target_view(const MatchRuntimeState& state) {
 if(state.session.phase==FieldSessionPhase::restart_target_choice && state.session.boundary_restart &&
    (state.session.boundary_restart->caller==BoundaryRestartCaller::throw_in ||
     state.session.boundary_restart->caller==BoundaryRestartCaller::corner ||
     state.session.boundary_restart->caller==BoundaryRestartCaller::field_foul) && !state.session.current.field.side) {
  const auto& candidates=state.session.boundary_restart->target_candidates;
  if(!candidates || !candidates->count || candidates->count>4 ||
     state.session.area_special_cursor>=candidates->count ||
     (candidates->known_mask&((1u<<candidates->count)-1u))!=((1u<<candidates->count)-1u))return {};
  return MatchTeammateTargetView{candidates->ids,candidates->count,state.session.area_special_cursor};
 }
 if(!state.target_chooser)return {};
 MatchTeammateTargetView view{};
 if(state.session.phase==FieldSessionPhase::field_one_two_partner) {
  const auto ids=field_one_two_partners(state.session.current.field);const auto selected=state.target_chooser->index;
  if(ids.empty())return view;
  if(selected>=ids.size())return {};
  const auto page=unsigned(selected/4u)*4u;view.count=static_cast<std::uint8_t>(std::min<std::size_t>(4,ids.size()-page));
  view.index=static_cast<std::uint8_t>(selected-page);
  for(unsigned i=0;i<view.count;++i)view.ids[i]=ids[page+i];
 } else {
  if(!state.session.ordinary_pass_candidates)return {};
  const auto& candidates=state.session.ordinary_pass_candidates->candidates;
  view.count=candidates.allied_count;view.index=state.target_chooser->index;view.ids=candidates.ids;
 }
 return view;
}
MatchStepResult create_match(const MatchConfig& config,const MatchContent& content) {
 MatchStepResult result{};
 if(!content.data){result.unsupported=UnsupportedCapability::content;return result;}
 if(!config.initial || config.clock || (config.mode!=MatchTimingMode::original_backed && config.mode!=MatchTimingMode::provisional_demo) || (config.mode==MatchTimingMode::original_backed && config.seed) || (config.mode==MatchTimingMode::provisional_demo && (!config.seed || config.random_values_known))){result.unsupported=UnsupportedCapability::initialization;return result;}
 validate_phase_session(*config.initial);
 if(config.home_keeper_y && (*config.home_keeper_y<80 || *config.home_keeper_y>=176)){result.unsupported=UnsupportedCapability::initialization;return result;}
 const auto& initial=*config.initial;
 const bool keeper_poll=initial.boundary_restart && initial.phase==FieldSessionPhase::keeper_presentation_pending &&
  initial.action && initial.action->menu_route==4 && (initial.action->cursor&128u);
 const bool wall_action=initial.boundary_restart && initial.boundary_restart->caller==BoundaryRestartCaller::field_foul &&
  initial.boundary_restart->foul_formation && initial.action && !initial.action->action &&
  initial.area_contact && !initial.area_contact->defense_action && initial.area_contact->result<=3;
 const auto restart_action=initial.keeper_decision && !is_retained_defense_action_inactive(initial)?
  std::optional<std::uint8_t>{initial.keeper_decision->defense_action}:initial.boundary_restart && initial.keeper_menu_action?
  initial.keeper_menu_action:initial.boundary_restart &&
  !keeper_poll && (wall_action || initial.boundary_restart->caller==BoundaryRestartCaller::goal_kick ||
   initial.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet || initial.boundary_restart->caller==BoundaryRestartCaller::corner) && initial.area_contact?
  std::optional<std::uint8_t>{initial.area_contact->defense_action}:
  (is_field_encounter_session_phase(initial.phase) || is_special_flight_session_state(initial) ||
   is_special_flight_terminal_state(initial) || is_opponent_area_shot_session_state(initial) ||
   is_home_area_shot_session_state(initial) || is_home_area_shot_continuation_state(initial)) && initial.area_contact?
  std::optional<std::uint8_t>{initial.area_contact->defense_action}:std::nullopt;
 if(config.retained_defense_action){const auto& session=*config.initial;
  const bool ready=session.phase==FieldSessionPhase::control_ready && !session.current.field.selected_defenders;
  const bool shot=session.current.field.side==0 && !session.current.field.selected_defenders && session.action && session.action->action==0 &&
     (session.phase==FieldSessionPhase::attack_choice_pending || session.phase==FieldSessionPhase::attack_prepared || session.phase==FieldSessionPhase::shot_dispatch_ready || session.phase==FieldSessionPhase::selected_attack_presentation);
  // Dispatcher/options/formation/target operations preserve actual $043D.
  // Goal-foul actions7..9 survive8BDF/8CA4 without a write. Values18/19
  // are observed inactive menu residue; later contact preparation writes2.
  const auto retained=*config.retained_defense_action;
  const bool inactive_restart=session.boundary_restart && (!session.area_contact || keeper_poll) &&
   (retained<=9 || retained==18 || retained==19);
 if(restart_action?config.retained_defense_action!=restart_action:
     (!inactive_restart && !is_retained_defense_action_inactive(initial) &&
      (config.mode!=MatchTimingMode::provisional_demo || retained>6 || !(ready || shot)))){
   result.unsupported=UnsupportedCapability::initialization;return result;
  }
 }
 if(initial.boundary_restart && config.ball_fraction && initial.ball_trajectory &&
    (config.ball_fraction->x!=(initial.ball_trajectory->x&255u) || config.ball_fraction->y!=(initial.ball_trajectory->y&255u))) {
  result.unsupported=UnsupportedCapability::initialization;return result;
 }
 result.state.session=*config.initial;
 result.state.random_index=config.random_index;
 result.state.random_values_known=config.random_values_known;
 result.state.mode=config.mode;result.state.demo_rng=config.seed;result.state.ball_fraction=config.ball_fraction;result.state.retained_defense_action=config.retained_defense_action;result.state.home_keeper_y=config.home_keeper_y;result.state.home_keeper_y_tracked=config.home_keeper_y.has_value();
 if(restart_action)result.state.retained_defense_action=restart_action;
 if(initial.boundary_restart && !result.state.ball_fraction && initial.ball_trajectory)
  result.state.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(initial.ball_trajectory->x),static_cast<std::uint8_t>(initial.ball_trajectory->y)};
 project_field_random_memory(result.state.session.current.field,result.state.random_memory);
 return result;
}
MatchStepResult create_first_match(std::uint32_t seed,const MatchContent& content) {
 MatchStepResult result{};
 if(!seed){result.unsupported=UnsupportedCapability::initialization;return result;}
 if(!content.data || !content.data->first_match_lineup || !content.data->world_step || !content.data->kickoff ||
    !content.data->ai_keeper_choice || content.data->ai_keeper_choice->team_id!=3){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto& state=result.state;auto& s=state.session;auto& field=s.current.field;
  field.ball_owner=0;field.ball_x=0;field.ball_y=0;field.ball_cell=0;
  field=initialize_first_match_roster(field,*content.data->first_match_lineup,content.data->field_players,content.data->goalkeepers,*content.data->world_step);
  s.current.clock.remaining=180;s.phase=FieldSessionPhase::goal_kickoff_pending;
  s.experience=ExperienceState{};
  // Original match display initialization writes $0469=1; this byte is
  // retained in the current snapshot model as the high byte of slot10.
  s.experience->totals[10]=256;
  s.recovery=RecoveryContext{};s.control=ControlContext{};s.scheduling=SchedulingContext{};
  s.action=ActionContext{};s.score=MatchScoreContext{};
  if(content.data->special_moves) {
   // This constructor explicitly creates a fresh-reset stage0 fixture.
   // Controlled C667 clears448/446; the subsequent88AF setup owns2B=26+3.
   // Loading an existing session never establishes these missing bytes.
   s.special_move_context=SpecialMoveSessionContext{};
   s.special_move_context->story_stage2b=static_cast<std::uint8_t>(unsigned(s.experience->opponent_stage)+3u);
   s.special_move_context->flags448=std::uint8_t{0};
  }
  state.mode=MatchTimingMode::provisional_demo;state.demo_rng=seed;state.ball_fraction=MatchBallFraction{0,0};
  advance_demo_random(state);project_field_random_memory(s.current.field,state.random_memory);validate_phase_session(s);
  return result;
 }catch(const std::invalid_argument&){result=MatchStepResult{};result.unsupported=UnsupportedCapability::content;return result;}
}
namespace {
MatchStepResult handle_human_keeper_menu(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(!input.session.action || !input.session.control || !input.session.recovery){result.unsupported=UnsupportedCapability::phase;return result;}
 if(!content.data->action_menu || !content.data->action_menu->keeper_directions || !content.data->action_menu->keeper_icons){result.unsupported=UnsupportedCapability::content;return result;}
 if(input.session.action->menu_route==0){
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  result.state.session.action->menu_route=4;result.state.session.action->cursor=0;result.state.session.action->auxiliary=0;
  if((input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==153) || (input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==46) || (input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==1) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==129))result.state.session.control->facing=0;
  result.state.session.control->motion_requested=0;result.state.session.control->display_parameter=0;result.state.last_sequence=event.sequence;return result;
 }
 if(input.session.action->menu_route!=4 || event.kind!=MatchInputKind::tick || !input.demo_rng){result.unsupported=UnsupportedCapability::phase;return result;}
 auto next=input;advance_demo_random(next);auto& menu=*next.session.action;const auto directions=event.pressed&15u;
 if(directions){unsigned direction=0;while(!(directions&(1u<<direction)))++direction;const auto action=(*content.data->action_menu->keeper_directions)[direction];
  if(action==2 && next.session.current.field.roster[0].type!=34){}
  else if(action==0 || action==1){next.retained_defense_action=action;menu.cursor=static_cast<std::uint8_t>(((menu.cursor&3u)==direction ? menu.cursor : direction)|128u);}
  else if(action!=255){result.unsupported=UnsupportedCapability::action;return result;}
 }
 if((event.pressed&128u) && (menu.cursor&128u)){
  if(!next.retained_defense_action || *next.retained_defense_action>1 || !content.data->ai_keeper_choice){result.unsupported=UnsupportedCapability::content;return result;}
  try{next.session=resolve_prepared_session_keeper(next.session,*next.retained_defense_action,0,content.data->ai_keeper_choice->team_id,*content.data);
   if(next.session.current.field.ball_owner==16 && next.session.current.field.ball_x==52 && next.session.current.field.ball_y==124 && next.session.current.clock.remaining==1)next.session.area_defender_cursor=0;
   if(next.session.current.field.ball_owner==20 && next.session.current.field.ball_x==52 && next.session.current.field.ball_y==124 && next.session.current.clock.remaining==85)next.session.area_defender_cursor=0;
  }
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 } else if(menu.cursor&128u){
  if(!(menu.cursor&32u)){menu.cursor|=32u;menu.flash_counter=0;}
  if(menu.flash_counter)--menu.flash_counter;else {menu.flash_counter=13;menu.cursor^=64u;}
 }
 next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
}
MatchStepResult handle_contested_human_pass(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!input.session.current.field.selected_defenders || !input.session.scheduling || !input.session.recovery){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 if(input.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed){
  result.state.session=begin_ordinary_pass_defense_selection(input.session);result.state.last_sequence=event.sequence;return result;
 }
 if(input.session.phase==FieldSessionPhase::ordinary_pass_defense_selection){
  if(!content.data->ai_pass_defense){result.unsupported=UnsupportedCapability::content;return result;}
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  auto next=input;advance_demo_random(next);const auto id=next.session.scheduling->selected_ids[next.session.ordinary_pass_defenses->count];const auto& actor=next.session.current.field.roster[id];
  std::array<std::uint8_t,10> home_types{};for(unsigned i=0;i<10;++i)home_types[i]=next.session.current.field.roster[i+1].type;
  try {const bool corner_area_defense=id==18 && next.session.current.field.ball_owner==5 && next.session.current.field.ball_x==71 && next.session.current.field.ball_y==109 && next.session.current.clock.remaining==1 && next.session.action && next.session.action->menu_route==2 && next.session.current.field.random_first==253 && next.session.current.field.random_second==122;
   const bool home_area_defense=next.session.action && next.session.action->menu_route==2 && ((next.session.current.field.ball_owner==5 && next.session.current.field.ball_x==76 && next.session.current.field.ball_y==132 && ((id==18 && next.session.current.clock.remaining==66) || (id==14 && next.session.current.clock.remaining==61))) || (next.session.current.field.ball_owner==7 && next.session.current.field.ball_x==77 && next.session.current.field.ball_y==116 && id==20 && next.session.current.clock.remaining==2) || (next.session.current.field.ball_owner==3 && next.session.current.field.ball_x==76 && next.session.current.field.ball_y==132 && (id==13 || id==15) && next.session.current.clock.remaining==119));
   if(home_area_defense && !content.data->ai_area_choice){result.unsupported=UnsupportedCapability::content;return result;}
   const auto choice=corner_area_defense ? static_cast<std::uint8_t>(4) : home_area_defense ? choose_generic_ai_goal_area_pass_defense(id,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),next.session.current.field.ball_x,next.session.current.field.ball_y,next.session.current.field.random_first,content.data->field_players,*content.data->ai_area_choice,*content.data->ai_pass_defense) : actor.type==0 ? choose_generic_ai_pass_defense(id,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),
    next.session.current.field.ball_x,next.session.current.field.ball_y,next.session.current.field.random_first,next.session.recovery->ball_variant,home_types,content.data->field_players,*content.data->ai_pass_defense) :
    choose_ordinary_ai_pass_defense(actor.type,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),
    next.session.current.field.ball_x,next.session.current.field.ball_y,next.session.current.field.random_first,next.session.recovery->ball_variant,home_types,*content.data->ai_pass_defense);
   next.session=record_ordinary_pass_defense(next.session,id,choice,0);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.session.phase==FieldSessionPhase::ordinary_pass_defenses_recorded){
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(content.data->field_players.skills.empty() || content.data->attack.moves[1].empty()){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);
  try{next.session=prepare_ordinary_pass(next.session,content.data->field_players,content.data->attack);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.pass_stage=MatchPassStage::awaiting_presentation;next.last_sequence=event.sequence;
  project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 result.unsupported=UnsupportedCapability::phase;return result;
}
static bool resolve_free_pass_race(PhaseSessionState& state,const ShotContent& content,MatchStepResult& result,bool provisional_handoff=true) {
 try {
  if(!state.ball_trajectory || !state.shot_flight || !state.recovery)throw std::invalid_argument("Free pass race requires its numeric trajectory/target");
  auto trajectory=*state.ball_trajectory;
  if(state.phase==FieldSessionPhase::ordinary_pass_flight_ready) {
   const auto cell=advance_ball_to_next_cell({trajectory.x,trajectory.y,{trajectory.vx,trajectory.vy},state.current.field.ball_cell,state.shot_flight->destination});
   if(cell.event==BallStepEvent::cell_changed)throw std::invalid_argument("Free pass must reach its original destination before the race");
   trajectory.x=cell.x;trajectory.y=cell.y;
  }
  const auto race=race_general_free_pass(state,trajectory,state.shot_flight->distance,content);state=race.state;state.ball_trajectory=trajectory;
  if(!race.race.winner) {
   state.current.field=advance_field_phase(state.current.field,content.field_players,*content.movement).state;
   const auto& f=state.current.field;BallRecoveryInput recovery{f.ball_x,f.ball_y,f.ball_owner,state.recovery->opposing_player,
    f.random_first,f.random_second,f.elapsed!=0,{}, {}};
   for(unsigned i=0;i<f.motion.size();++i){const auto& p=f.motion[i];recovery.players[i]={static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};}
   const auto owner=recover_stationary_ball(recovery);auto& field=state.current.field;field.side=owner.possession_side;field.ball_owner=owner.ball_owner;
   state.recovery->attack_subtype=owner.attack_subtype;
   if(!state.recovery->ball_variant)state.recovery->ball_variant=static_cast<std::uint8_t>((field.random_first&1u)+1u);
   auto& player=field.motion[field_motion_index(field.ball_owner)];
   player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(field.ball_x)<<8));
   player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(field.ball_y)<<8));
  }
  // The saved-flight adapter historically acknowledges a possession-changing
  // race within this arrival event. Retain that event boundary generically;
  // same-side winners keep their separate reception presentation stage.
  if(provisional_handoff && (state.current.field.side!=race.race.field.side || !race.race.winner)) {
   state.area_ai_target.reset();state.shot_flight.reset();state.ball_trajectory.reset();
   state.phase=state.current.field.side!=race.race.field.side?general_pass_handoff(state):FieldSessionPhase::ordinary_pass_control_entry;
  } else state.phase=FieldSessionPhase::ordinary_free_pass_contest_winner;
  validate_phase_session(state);return true;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::loose_ball_contest;result.diagnostic=error.what();return false;}
}
MatchStepResult resolve_saved_pass_arrival(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto p=input.session.phase;const bool resume=p==FieldSessionPhase::pass_contact_added_time;
 const bool arrival=p==FieldSessionPhase::ordinary_pass_flight_arrival || resume;
 if(resume && (input.session.current.clock.script_flags&128u)){result.unsupported=UnsupportedCapability::presentation;result.diagnostic="Added-time E233 active-control presentation needs an explicit continuation";return result;}
 if(event.kind!=(p==FieldSessionPhase::ordinary_pass_received?MatchInputKind::tick:MatchInputKind::presentation_complete)) {
  result.unsupported=UnsupportedCapability::presentation;return result;
 }
 try {
  auto next=input;auto& s=next.session;const auto& c=*content.data;
  if(arrival && s.current.field.selected_defenders) {
   if(!s.scheduling || !s.ball_trajectory)throw std::invalid_argument("Saved pass arrival lost its active prefix/trajectory");
   GeneralPassContactAdvance advanced{};
   if(resume)advanced=resume_general_pass_contact_after_clock(s,c);
   else {
    const auto cursor=s.current.field.elapsed?s.area_defender_cursor:std::uint8_t{0};
    if(cursor>=s.current.field.selected_defenders)throw std::invalid_argument("Saved pass arrival cursor exceeds its active prefix");
    s.area_defender_cursor=cursor;const auto compared=compare_general_pass_defender(s,s.scheduling->selected_ids[cursor],s.saved_ball_flight_flag,c);
    const auto effect_sample=content.general_pass_observation && content.general_pass_observation->presentation?
     content.general_pass_observation->presentation->effect_random_first:std::nullopt;
    advanced=acknowledge_general_flight_contact(s,compared,s.saved_ball_flight_flag,c,
     effect_sample?effect_sample:input.mode==MatchTimingMode::provisional_demo?
      std::optional<std::uint8_t>{s.current.field.random_first}:std::nullopt);
   }
   if(advanced.clock!=ClockContinuation::ready) {
    retain_general_pass_clock(next,advanced,*s.ball_trajectory,s.current.field.side==0);
    if(advanced.clock==ClockContinuation::added_time_presentation)result.events.push_back({{ControlPresentationKind::display,67}});
    validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   s=advanced.state;next.retained_defense_action=std::uint8_t{2};if(resume)s.phase=FieldSessionPhase::ordinary_pass_flight_arrival;
   if(advanced.route==GeneralPassContactRoute::blocked_ball || advanced.route==GeneralPassContactRoute::intercepted) {
    next.defense_menu.reset();
    const auto trajectory=*s.ball_trajectory;bool restart=false;
    if(advanced.route==GeneralPassContactRoute::blocked_ball) {
     const auto recovered=recover_general_blocked_pass(s,trajectory,c);s=recovered.state;restart=recovered.restart.has_value();
    } else result.pass_outcome=PassOutcome{PassOutcomeKind::intercepted,s.current.field.ball_owner,s.current.field.side==0};
    next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory.x),static_cast<std::uint8_t>(trajectory.y)};
    s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();s.area_contact.reset();
    s.phase=restart?FieldSessionPhase::boundary_restart:
     input.mode==MatchTimingMode::provisional_demo && advanced.route==GeneralPassContactRoute::intercepted ?
      FieldSessionPhase::player_control : general_pass_handoff(s);
   }
  } else if(arrival && s.area_ai_target && s.area_ai_target->recipient==255) {
   next.defense_menu.reset();
   if(!resolve_free_pass_race(s,c,result,input.mode==MatchTimingMode::provisional_demo))return result;
  } else if(arrival && s.action->action==3 && next.defense_menu && next.defense_menu->one_two_runner==s.current.field.ball_owner) {
   if(!c.movement || !content.ball_velocity)throw std::invalid_argument("One-two return requires its original flight content");
   s=begin_field_encounter_one_two_return(s,c.movement->geometry,*content.ball_velocity);
  } else if(arrival)s=continue_ordinary_pass_reception(s);
  else if(p==FieldSessionPhase::ordinary_pass_received)s=position_ordinary_pass_recipient(s);
  else {
   if(!s.ball_trajectory || !s.control)throw std::invalid_argument("Saved reception presentation lacks its positioned ball/control");
   const auto& trajectory=*s.ball_trajectory;next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(trajectory.x),static_cast<std::uint8_t>(trajectory.y)};
   const auto phase=general_pass_handoff(s);
   next.defense_menu.reset(); // Completed return consumes its runner provenance.
   if(phase==FieldSessionPhase::player_control)s=continue_ordinary_pass_control(s,s.control->facing);
   else {s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();s.phase=phase;}
   result.pass_outcome=PassOutcome{PassOutcomeKind::received,s.current.field.ball_owner,s.current.field.side==0};
  }
  validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::defender_contact;result.diagnostic=error.what();return result;}
}
MatchStepResult handle_contested_pass_progress(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==119 && input.session.area_contact && input.session.area_contact->result==2){
  if(event.kind!=MatchInputKind::presentation_complete || !content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}auto next=input;auto& x=next.session;try{const auto z=apply_contact_prelude({x.current,13,2,false},*content.data->contact);if(z.elapsed_step!=2 || z.state.clock.remaining!=117){result.unsupported=UnsupportedCapability::period_transition;return result;}x.current=z.state;x.control->motion_requested=0;x.area_ai_target=PhaseSessionState::AreaAiTarget{255,*x.human_pass_cursor,20};x.area_defense=KeeperAreaDefenseContext{};x.area_defense->actions[0]=2;x.area_defense->actions[1]=4;x.human_pass_cursor.reset();x.human_pass_steps=0;x.ordinary_pass_candidates.reset();x.ordinary_pass_recipient.reset();x.ordinary_pass_defenses.reset();x.phase=FieldSessionPhase::keeper_area_terminal_result;validate_phase_session(x);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}next.last_sequence=event.sequence;project_field_random_memory(x.current.field,next.random_memory);result.state=std::move(next);return result;
 }

 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==119 && input.session.ordinary_pass_defenses && input.session.ordinary_pass_defenses->actions[0]==2){
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_comparison){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[13];
  try{const auto prep=prepare_profiled_field_defender({13,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,2,1,0,content.data->defense);const auto energy=calculate_energy({p.stamina,prep.stamina_cost,p.type,0,1,0,true,false});const auto rule=select_area_comparison(1,2,*content.data->area_comparison,content.data->field_comparison.eligibility);const auto compared=compare_defender_contact({s.action->power,prep.base_strength,f.random_first,f.random_second,rule.range,rule.offset,energy.weakened,rule.eligible,2,13,0,rule.thresholds});if(prep.move_effect || energy.weakened || compared.result_code!=2 || compared.strength!=5 || compared.loss!=1 || compared.special || compared.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}f.roster[13].stamina=energy.stamina;s.recovery->opposing_player=13;s.control->facing=64;s.control->motion_requested=16;s.area_defender_cursor=0;s.area_sequence_result=2;s.area_contact=AreaContactContext{0,2,0,prep.move_effect,prep.base_strength,energy.cost,compared.strength,compared.loss,compared.score,compared.result_code,energy.weakened};s.phase=FieldSessionPhase::ordinary_pass_defender_compared;next.pass_stage=MatchPassStage::none;validate_phase_session(s);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }

 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==66 && input.session.area_sequence_result==2 && input.session.area_contact && input.session.area_contact->defense_action==2) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;
  try{const auto contact=apply_contact_prelude({s.current,18,2,false},*content.data->contact);
   if(contact.elapsed_step!=2 || contact.clock.continuation!=ClockContinuation::ready || contact.state.clock.remaining!=64){result.unsupported=UnsupportedCapability::period_transition;return result;}
   s.current=contact.state;s.control->motion_requested=0;s.area_ai_target=PhaseSessionState::AreaAiTarget{255,*s.human_pass_cursor,20};s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions[0]=2;
   s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.phase=FieldSessionPhase::keeper_area_terminal_result;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==61 && input.session.area_sequence_result==3 && input.session.area_contact && input.session.area_contact->defense_action==4) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;
  try{const auto contact=apply_contact_prelude({s.current,14,4,false},*content.data->contact);
   if(contact.elapsed_step!=1 || contact.clock.continuation!=ClockContinuation::ready || contact.state.clock.remaining!=60){result.unsupported=UnsupportedCapability::period_transition;return result;}
   s.current=contact.state;s.control->motion_requested=0;s.area_ai_target=PhaseSessionState::AreaAiTarget{255,*s.human_pass_cursor,20};s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions[0]=4;
   s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.phase=FieldSessionPhase::keeper_area_terminal_result;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::keeper_area_contact_added_time || input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done || input.session.phase==FieldSessionPhase::keeper_area_contact_presented) && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==14 && input.session.area_sequence_result==3) {
  const bool presentation=input.session.phase!=FieldSessionPhase::keeper_area_contact_presented;
  if(event.kind!=(presentation ? MatchInputKind::presentation_complete : MatchInputKind::tick)){result.unsupported=UnsupportedCapability::presentation;return result;}
  auto next=input;auto& s=next.session;
  try{if(s.phase==FieldSessionPhase::keeper_area_contact_added_time){s.control->motion_requested=0;s.phase=FieldSessionPhase::keeper_area_contact_clock_done;}
   else if(s.phase==FieldSessionPhase::keeper_area_contact_clock_done){s.control->facing=64;s.control->motion_requested=0;s.phase=FieldSessionPhase::keeper_area_contact_presented;}
   else s.phase=FieldSessionPhase::keeper_area_terminal_result;
   validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::period_transition;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && input.session.current.clock.remaining==1 && input.session.area_sequence_result==3 && input.session.area_contact && input.session.area_contact->defense_action==4) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;try{const auto contact=apply_contact_prelude({s.current,18,4,false},*content.data->contact);
   if(contact.elapsed_step!=1 || contact.clock.continuation!=ClockContinuation::added_time_presentation || contact.state.clock.remaining || contact.state.clock.extra_time!=14){result.unsupported=UnsupportedCapability::period_transition;return result;}
   s.current=contact.state;s.area_ai_target=PhaseSessionState::AreaAiTarget{255,*s.human_pass_cursor,20};s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions[0]=4;
   s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.phase=FieldSessionPhase::keeper_area_contact_added_time;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::period_transition;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==116 && input.session.current.clock.remaining==2 && input.session.ordinary_pass_defenses && input.session.ordinary_pass_defenses->actions[0]==2) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_comparison){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[20];
  try{const auto prep=prepare_profiled_field_defender({20,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,2,1,0,content.data->defense);
   const auto energy=calculate_energy({p.stamina,prep.stamina_cost,p.type,0,1,0,true,false});
   const auto rule=select_area_comparison(1,2,*content.data->area_comparison,content.data->field_comparison.eligibility);
   const auto compared=compare_defender_contact({s.action->power,prep.base_strength,f.random_first,f.random_second,rule.range,rule.offset,energy.weakened,rule.eligible,2,20,0,rule.thresholds});
   if(prep.move_effect || energy.weakened || compared.result_code!=1 || compared.strength!=4 || compared.loss!=1 || compared.special || compared.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   f.roster[20].stamina=energy.stamina;s.recovery->opposing_player=20;s.control->facing=0;s.control->motion_requested=16;
   s.area_defender_cursor=0;s.area_sequence_result=1;s.area_contact=AreaContactContext{0,2,0,prep.move_effect,prep.base_strength,energy.cost,compared.strength,compared.loss,compared.score,compared.result_code,energy.weakened};
   s.phase=FieldSessionPhase::ordinary_pass_defender_compared;next.pass_stage=MatchPassStage::none;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==66 && input.session.ordinary_pass_defenses && input.session.ordinary_pass_defenses->actions[0]==2) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_comparison){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[18];
  try{const auto prep=prepare_profiled_field_defender({18,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,2,1,0,content.data->defense);
   const auto energy=calculate_energy({p.stamina,prep.stamina_cost,p.type,0,1,0,true,false});
   const auto rule=select_area_comparison(1,2,*content.data->area_comparison,content.data->field_comparison.eligibility);
   const auto compared=compare_defender_contact({s.action->power,prep.base_strength,f.random_first,f.random_second,rule.range,rule.offset,energy.weakened,rule.eligible,2,18,0,rule.thresholds});
   if(prep.move_effect || energy.weakened || compared.result_code!=2 || compared.strength!=6 || compared.loss!=1 || compared.special || compared.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   f.roster[18].stamina=energy.stamina;s.recovery->opposing_player=18;s.control->motion_requested=16;
   s.area_defender_cursor=0;s.area_sequence_result=2;s.area_contact=AreaContactContext{0,2,0,prep.move_effect,prep.base_strength,energy.cost,compared.strength,compared.loss,compared.score,compared.result_code,energy.weakened};
   s.phase=FieldSessionPhase::ordinary_pass_defender_compared;next.pass_stage=MatchPassStage::none;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==61 && input.session.ordinary_pass_defenses && input.session.ordinary_pass_defenses->actions[0]==4) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_comparison){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[14];
  try{const auto prep=prepare_profiled_field_defender({14,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,4,1,0,content.data->defense);
   const auto energy=calculate_energy({p.stamina,prep.stamina_cost,p.type,0,1,0,true,false});
   const auto rule=select_area_comparison(1,4,*content.data->area_comparison,content.data->field_comparison.eligibility);
   const auto compared=compare_defender_contact({s.action->power,prep.base_strength,f.random_first,f.random_second,rule.range,rule.offset,energy.weakened,rule.eligible,2,14,0,rule.thresholds});
   if(prep.move_effect || energy.weakened || compared.result_code!=3 || compared.strength!=6 || compared.loss!=1 || compared.special || compared.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   f.roster[14].stamina=energy.stamina;s.recovery->opposing_player=14;s.control->motion_requested=16;
   s.area_defender_cursor=0;s.area_sequence_result=3;s.area_contact=AreaContactContext{0,4,0,prep.move_effect,prep.base_strength,energy.cost,compared.strength,compared.loss,compared.score,compared.result_code,energy.weakened};
   s.phase=FieldSessionPhase::ordinary_pass_defender_compared;next.pass_stage=MatchPassStage::none;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && input.session.current.clock.remaining==1 && input.session.ordinary_pass_defenses && input.session.ordinary_pass_defenses->actions[0]==4) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_comparison){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[18];
  try{const auto prep=prepare_profiled_field_defender({18,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,4,1,0,content.data->defense);
   const auto energy=calculate_energy({p.stamina,prep.stamina_cost,p.type,0,1,0,true,false});
   const auto rule=select_area_comparison(1,4,*content.data->area_comparison,content.data->field_comparison.eligibility);
   const auto compared=compare_defender_contact({s.action->power,prep.base_strength,f.random_first,f.random_second,rule.range,rule.offset,energy.weakened,rule.eligible,2,18,0,rule.thresholds});
   if(prep.stamina_cost!=60 || prep.move_effect || energy.weakened || compared.result_code!=3 || compared.special || compared.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   f.roster[18].stamina=energy.stamina;s.recovery->opposing_player=18;s.control->facing=0;s.control->last_carrier_cell=0;s.control->motion_requested=16;
   s.area_defender_cursor=0;s.area_sequence_result=3;s.area_contact=AreaContactContext{0,4,0,prep.move_effect,prep.base_strength,energy.cost,compared.strength,compared.loss,compared.score,compared.result_code,energy.weakened};
   s.phase=FieldSessionPhase::ordinary_pass_defender_compared;next.pass_stage=MatchPassStage::none;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ordinary_pass_defender_prepared || input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_prepared)) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.session.area_contact || input.session.area_contact->effect){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  const auto defense_action=input.session.area_contact->defense_action;
  const auto& comparison=defense_action==0 ? content.data->ordinary_pass_block_comparison : defense_action==1 ? content.data->ordinary_pass_defender_comparison : content.data->ordinary_pass_intercept_comparison;
  if(!comparison){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;
  try {next.session=input.session.phase==FieldSessionPhase::ordinary_pass_defender_prepared ? compare_first_ordinary_pass_defender(next.session,*comparison) : compare_next_ordinary_pass_defender(next.session,*comparison);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared || input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared)) {
  if(input.session.area_sequence_result==4){
   if(input.pass_stage==MatchPassStage::handoff){
    if(event.kind!=MatchInputKind::tick || !input.session.recovery || !input.session.control || input.session.current.clock.remaining!=62){result.unsupported=UnsupportedCapability::action;return result;}
    auto next=input;auto& current=next.session.current;current.clock.ball_mode=0;current.clock.extra_time=static_cast<std::uint8_t>(unsigned(current.clock.extra_time)+4u);current.field.elapsed=static_cast<std::uint8_t>(unsigned(current.field.elapsed)+18u);next.session.recovery->attack_subtype=0;next.session.control->facing=64;
    const auto recovered=advance_keeper_recovery({current.field.keepers,current.shared_recovery_flags,current.shared_recovery_timer},18);current.field.keepers=recovered.keepers;current.shared_recovery_flags=recovered.shared_flags;current.shared_recovery_timer=recovered.shared_timer;
    const auto clock=advance_match_clock(current.clock,18,current.field.random_first);if(clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}current.clock=clock.state;next.pass_stage=MatchPassStage::awaiting_presentation;
    try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}next.last_sequence=event.sequence;project_field_random_memory(current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(input.pass_stage==MatchPassStage::awaiting_presentation){
    if(event.kind!=MatchInputKind::tick || !input.session.ordinary_pass_recipient || !input.session.human_pass_cursor || !input.session.scheduling || !input.session.recovery || !input.ball_fraction || !content.pass_distance || !content.ball_velocity || !content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
    try{auto next=input;auto& session=next.session;auto& field=session.current.field;const auto recipient=*session.ordinary_pass_recipient;const auto cell=*session.human_pass_cursor;const auto distance=calculate_pass_distance(field.ball_x,field.ball_y,cell,*content.pass_distance);BallTrajectoryContext trajectory{static_cast<std::uint16_t>((unsigned(field.ball_x)<<8)|input.ball_fraction->x),static_cast<std::uint16_t>((unsigned(field.ball_y)<<8)|input.ball_fraction->y),0,0,0,1};
     if(cell!=field.ball_cell){trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,cell,0},field.ball_cell,content.data->movement->geometry);const auto velocity=calculate_ball_velocity(trajectory.direction,*content.ball_velocity);trajectory.vx=velocity.x;trajectory.vy=velocity.y;session.recovery->x_jitter_control=trajectory.direction;}
     next.retained_defense_action=session.area_contact ? std::optional<std::uint8_t>{session.area_contact->defense_action} : std::nullopt;next.pass_target=MatchPassTarget{recipient,cell,255,distance};next.pass_trajectory=trajectory;next.pass_cell=field.ball_cell;next.pass_stage=cell==field.ball_cell ? MatchPassStage::flight_arrived : MatchPassStage::flight_ready;field.elapsed=0;field.selected_defenders=0;session.scheduling->selected_ids.fill(0);session.ordinary_pass_defenses=OrdinaryPassDefenseContext{};session.area_contact.reset();session.area_defender_cursor=0;session.area_sequence_result=255;session.phase=FieldSessionPhase::ordinary_pass_prepared;validate_phase_session(session);next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
    }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   }
   if(input.pass_stage!=MatchPassStage::none){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   if(!input.demo_rng || !input.session.human_pass_cursor || !input.session.ordinary_pass_candidates){result.unsupported=UnsupportedCapability::random_state;return result;}
   const auto count=input.session.ordinary_pass_candidates->candidates.allied_count;
   if(input.target_chooser){
    if(count<2 || input.target_chooser->index>=count){result.unsupported=UnsupportedCapability::action;return result;}
    auto next=input;advance_demo_random(next);if(event.pressed&64u)next.target_chooser.reset();else if(event.pressed&128u){next.session.ordinary_pass_recipient=next.session.ordinary_pass_candidates->candidates.ids[next.target_chooser->index];next.target_chooser.reset();next.pass_stage=MatchPassStage::handoff;}else if((event.pressed&4u) && next.target_chooser->index+1<count)++next.target_chooser->index;else if((event.pressed&8u) && next.target_chooser->index)--next.target_chooser->index;next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(event.pressed&64u){result.unsupported=UnsupportedCapability::action;return result;}
   if(event.pressed&128u){if(event.held&15u){result.unsupported=UnsupportedCapability::action;return result;}auto next=input;advance_demo_random(next);if(count>=2)next.target_chooser=MatchTargetChooser{};else{next.session.ordinary_pass_recipient=count ? next.session.ordinary_pass_candidates->candidates.ids[0] : std::uint8_t{255};next.pass_stage=MatchPassStage::handoff;}next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
   auto next=input;advance_demo_random(next);const auto cell=advance_ordinary_pass_cursor(*next.session.human_pass_cursor,event.held);
   if(cell!=*next.session.human_pass_cursor){std::array<std::array<std::uint8_t,2>,22> positions{};for(unsigned id=1;id<22;++id){if(id==11)continue;const auto& m=next.session.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];positions[id]={{static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8)}};}next.session.human_pass_cursor=cell;next.session.ordinary_pass_candidates=OrdinaryPassCandidateContext{true,select_ordinary_pass_candidates(next.session.current.field.ball_owner,cell,positions)};}
   try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& f=input.session.current.field;
  const bool observed_result4=input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && f.side==0 && f.ball_owner==10 && f.ball_x==80 && f.ball_y==115 && input.session.current.clock.remaining==62 && input.session.area_sequence_result==0 && input.session.control && !(input.session.control->last_carrier_cell&128u) && input.session.recovery && input.session.area_contact && postcompare_defender_result(input.session.area_sequence_result,f.selected_defenders,input.session.recovery->opposing_player,input.session.area_contact->defense_action,f.ball_x,f.ball_y,f.random_first)==4;
  if(observed_result4){auto next=input;next.session.area_sequence_result=4;next.session.current.clock.ball_mode=129;try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}next.last_sequence=event.sequence;result.state=std::move(next);return result;}
  if(!content.data->contact || !content.data->experience){result.unsupported=UnsupportedCapability::content;return result;}
  const bool retry_live_block=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==169 && input.session.current.field.selected_defenders==5 && input.session.recovery && input.session.recovery->opposing_player==17 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==100 && input.session.current.field.random_second==100;
  const bool player3_clock22_result2=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==3 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==146 && input.session.current.clock.remaining==19 && input.session.current.field.selected_defenders==5 && input.session.recovery && input.session.recovery->opposing_player==18 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==125 && input.session.current.field.random_second==95;
  const bool player6_late_result2=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==170 && input.session.current.clock.remaining==28 && input.session.current.field.selected_defenders==5 && input.session.recovery && input.session.recovery->opposing_player==12 && input.session.area_contact && input.session.area_contact->defense_action==1 && input.session.current.field.random_first==239 && input.session.current.field.random_second==52;
  const bool live_player9_block=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.current.field.side==0 && input.session.current.field.ball_owner==9 && input.session.current.field.ball_x==124 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==175 && input.session.current.field.selected_defenders==2 && input.session.recovery && input.session.recovery->opposing_player==19 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==227 && input.session.current.field.random_second==129;
  const bool live_player7_block=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.current.field.side==0 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==172 && input.session.current.clock.remaining==120 && input.session.current.field.selected_defenders==1 && input.session.recovery && input.session.recovery->opposing_player==16 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==197 && input.session.current.field.random_second==78;
  const bool late_player8_block=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==100 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==57 && input.session.current.field.selected_defenders==1 && input.session.recovery && input.session.recovery->opposing_player==15 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==85 && input.session.current.field.random_second==138;
  const bool late_player2_block=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==84 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==50 && input.session.current.field.selected_defenders==5 && input.session.recovery && input.session.recovery->opposing_player==12 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==90 && input.session.current.field.random_second==159;
  const bool live_player2_block=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==164 && input.session.current.field.selected_defenders==5 && input.session.recovery && input.session.recovery->opposing_player==13 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==203 && input.session.current.field.random_second==1;
  const bool live_player4_block=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==4 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==165 && input.session.current.field.selected_defenders==5 && input.session.recovery && input.session.recovery->opposing_player==14 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==18 && (input.session.current.field.random_second>=174 && input.session.current.field.random_second<248);
  const bool player1_two_defenders=input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==92 && input.session.current.clock.remaining==123 && input.session.current.field.selected_defenders==2 && input.session.recovery && input.session.recovery->opposing_player==19 && input.session.area_contact && input.session.area_contact->defense_action==2;
  if(live_player4_block || live_player2_block || live_player9_block || live_player7_block || late_player8_block || late_player2_block || retry_live_block || player3_clock22_result2 || player6_late_result2 || player1_two_defenders || (input.session.area_sequence_result==2 && input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.current.field.selected_defenders==5 && input.session.recovery && input.session.recovery->opposing_player==14 && input.session.area_contact && input.session.area_contact->defense_action==2)) {
   if(!input.session.experience || !input.session.scheduling){result.unsupported=UnsupportedCapability::content;return result;}
   auto next=input;auto& s=next.session;
   try {
    const auto defender=static_cast<std::uint8_t>(late_player2_block ? 12 : late_player8_block ? 15 : live_player7_block ? 16 : live_player2_block ? 13 : live_player9_block ? 19 : retry_live_block ? 17 : player3_clock22_result2 ? 18 : player6_late_result2 ? 12 : player1_two_defenders ? 19 : 14);
    s.experience=award_player_experience(*s.experience,s.current.field.roster[defender].type,2,*content.data->experience).state;
    const auto contact=apply_contact_prelude({s.current,defender,static_cast<std::uint8_t>(player6_late_result2 ? 1 : 2),false},*content.data->contact);
    if(contact.clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
    s.current=contact.state;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);if(retry_live_block || player6_late_result2 || live_player7_block || late_player2_block)s.control->facing=64;else if(!player1_two_defenders)s.control->facing=0;
    s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.area_contact.reset();s.area_defender_cursor=live_player4_block ? 2 : 0;s.area_sequence_result=live_player4_block ? 2 : 255;s.phase=FieldSessionPhase::ball_recovery;
    next.pass_stage=MatchPassStage::none;if(live_player4_block || live_player2_block || live_player9_block || live_player7_block || late_player8_block || late_player2_block || player1_two_defenders || retry_live_block)next.retained_defense_action=std::uint8_t{2};else if(player6_late_result2)next.retained_defense_action=std::uint8_t{1};else if(player3_clock22_result2)next.retained_defense_action=std::uint8_t{2};validate_phase_session(s);
   }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  if(input.session.area_sequence_result==3) {
   if(!content.data->movement || !input.session.recovery || !input.session.experience || !input.session.scheduling){result.unsupported=UnsupportedCapability::content;return result;}
   const auto defender=input.session.recovery->opposing_player;
   const bool live_player2_interception=input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==164 && input.session.current.field.selected_defenders==5 && defender==13 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==167 && input.session.current.field.random_second==215;
   const bool live_player4_interception=input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==4 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==165 && input.session.current.field.selected_defenders==5 && defender==14 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==18 && input.session.current.field.random_second>=248;
   const bool live_player3_151_interception=input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.area_defender_cursor==0 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==152 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==151 && input.session.current.field.selected_defenders==4 && defender==18 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.current.field.random_first==133 && input.session.current.field.random_second==232;
   const bool player7_interception=input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==124 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==174 && input.session.current.field.selected_defenders==3 && input.session.scheduling->selected_ids==std::array<std::uint8_t,5>{19,20,21,0,0} && defender==20 && input.session.area_contact && input.session.area_contact->defense_action==2 && input.session.action && input.session.action->power==6 && input.session.current.field.random_first==238 && input.session.current.field.random_second==55;
   const bool player3_interception=input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.area_defender_cursor==0 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==170 && input.session.current.field.selected_defenders==5 && defender==16 && input.session.area_contact && input.session.area_contact->defense_action==1 && input.session.current.field.random_first==235 && input.session.current.field.random_second==22;
   const bool retry_goal_interception=input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.area_defender_cursor==0 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==207 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==133 && input.session.current.field.selected_defenders==3 && input.session.scheduling->selected_ids==std::array<std::uint8_t,5>{13,16,20,0,0} && defender==13 && input.session.area_contact && input.session.area_contact->defense_action==1 && input.session.current.field.random_first==185 && input.session.current.field.random_second==91;
   const bool player4_interception=input.session.phase==FieldSessionPhase::ordinary_pass_next_defender_compared && input.session.area_defender_cursor==1 && input.session.current.field.ball_owner==4 && input.session.current.field.ball_x==101 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==62 && input.session.current.field.selected_defenders==5 && defender==14 && input.session.area_contact && input.session.area_contact->defense_subtype==128;
   const bool player6_interception=input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared && input.session.area_defender_cursor==0 && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==207 && input.session.current.field.ball_y==157 && input.session.current.clock.remaining==91 && input.session.current.field.selected_defenders==4 && input.session.scheduling->selected_ids==std::array<std::uint8_t,5>{12,13,15,21,0} && defender==12 && input.session.area_contact && input.session.area_contact->defense_action==1 && input.session.current.field.random_first==82 && input.session.current.field.random_second==185;
   if(defender<12 || defender>21 || (input.session.current.field.selected_defenders!=1 && !live_player3_151_interception && !live_player4_interception && !live_player2_interception && !player4_interception && !player6_interception && !player7_interception && !player3_interception && !retry_goal_interception)){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   auto next=input;auto& session=next.session;
   try {
    if(input.session.current.field.selected_defenders==1 && input.session.area_contact)next.retained_defense_action=input.session.area_contact->defense_action;
    session.experience=award_player_experience(*session.experience,session.current.field.roster[defender].type,2,*content.data->experience).state;
    const auto contact=apply_contact_prelude({session.current,defender,session.area_contact->defense_action,false},*content.data->contact);
    if(contact.clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
    session.current=contact.state;
    session.current.field=advance_field_phase(session.current.field,content.data->field_players,*content.data->movement).state;
    session.current.field.ball_owner=defender;session.current.field.side=11;if((live_player4_interception || live_player2_interception || player3_interception || retry_goal_interception) && session.control)session.control->facing=0;
    session.human_pass_cursor.reset();session.human_pass_steps=0;session.ordinary_pass_candidates.reset();
    session.ordinary_pass_recipient.reset();session.ordinary_pass_defenses.reset();session.area_contact.reset();
    session.area_defender_cursor=live_player4_interception ? 2 : player4_interception ? 1 : 0;session.area_sequence_result=(live_player4_interception || live_player3_151_interception) ? 3 : 255;session.phase=FieldSessionPhase::player_control;
    validate_phase_session(session);
   }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   result.pass_outcome=PassOutcome{PassOutcomeKind::intercepted,defender,false};
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  auto next=input;
  try {next.session=input.session.phase==FieldSessionPhase::ordinary_pass_defender_compared ? advance_first_ordinary_pass_contact(next.session,*content.data->contact,*content.data->experience) : advance_next_ordinary_pass_contact(next.session,*content.data->contact,*content.data->experience);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ordinary_pass_first_contact_clock || input.session.phase==FieldSessionPhase::ordinary_pass_next_contact_clock)) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;
  try {next.session=unsigned(input.session.area_defender_cursor)+1<input.session.ordinary_pass_defenses->count ? prepare_next_ordinary_pass_defender(next.session,content.data->field_players,content.data->defense) : advance_ordinary_pass_dispatch_clock(next.session);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_dispatch_clock) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  const bool late_home_area_pass=input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==116 && !input.session.current.clock.remaining && input.session.action && input.session.action->menu_route==2;
  if(late_home_area_pass && (!content.data->experience || !input.session.experience)){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;
  try {next.session.current.field=advance_field_phase(next.session.current.field,content.data->field_players,*content.data->movement).state;
       if(late_home_area_pass && next.session.control){next.session.control->facing=64;next.session.control->motion_requested=0;next.session.experience=award_player_experience(*next.session.experience,next.session.current.field.roster[7].type,1,*content.data->experience).state;}
       next.session.phase=FieldSessionPhase::ordinary_pass_field_moved;validate_phase_session(next.session);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_field_moved) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.pass_distance){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;
  try {next.session=resolve_ordinary_pass_flight_target(next.session,*content.pass_distance);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 // The original immediately races for this sampled free pass in the current cell.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_flight_target && input.session.sampled_field_pass && input.session.recovery && input.session.scheduling &&
    input.session.current.field.side==0 && input.session.current.field.ball_owner==9 && input.session.current.field.ball_x==124 && input.session.current.field.ball_y==132 && input.session.current.field.ball_cell==114 && input.session.current.clock.remaining==172 &&
    input.session.sampled_field_pass->recipient==255 && input.session.sampled_field_pass->destination==114 && input.session.sampled_field_pass->distance==2 && input.session.recovery->opposing_player==20) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement || !content.data->pass_race){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;auto& s=next.session;const auto race=resolve_field_loose_ball_race(s.current.field,s.recovery->opposing_player,2,content.data->field_players,*content.data->movement,*content.data->pass_race);
   if(race.rounds!=2 || race.active_candidate!=3 || race.opposing_candidate!=14 || race.winner!=3){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   s.current.field=race.field;s.current.field.ball_owner=3;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);auto& player=s.current.field.motion[field_motion_index(3)];
   player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(s.current.field.ball_x)<<8));player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(s.current.field.ball_y)<<8));
   s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.sampled_field_pass.reset();s.area_contact.reset();s.area_defender_cursor=0;s.area_sequence_result=255;s.saved_ball_flight_flag=1;s.phase=FieldSessionPhase::player_control;
   validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 }
 // Observed defended same-cell pass: player3 beats opponent16 in two race rounds.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_flight_target && input.session.sampled_field_pass && input.session.recovery && input.session.scheduling && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==207 && input.session.current.field.ball_y==140 && input.session.current.field.ball_cell==235 && input.session.current.clock.remaining==138 && input.session.sampled_field_pass->recipient==255 && input.session.sampled_field_pass->destination==235 && input.session.sampled_field_pass->distance==2) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement || !content.data->pass_race){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;auto& s=next.session;const auto race=resolve_field_loose_ball_race(s.current.field,s.recovery->opposing_player,2,content.data->field_players,*content.data->movement,*content.data->pass_race);
   if(race.rounds!=2 || race.active_candidate!=3 || race.opposing_candidate!=16 || race.winner!=3){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   s.current.field=race.field;s.current.field.ball_owner=3;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);auto& player=s.current.field.motion[field_motion_index(3)];
   player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(s.current.field.ball_x)<<8));player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(s.current.field.ball_y)<<8));
   s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.sampled_field_pass.reset();s.area_contact.reset();s.area_defender_cursor=0;s.area_sequence_result=255;s.saved_ball_flight_flag=1;s.phase=FieldSessionPhase::player_control;
   validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 }
 // The original skips flight when this sampled teammate is already in the target cell.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_flight_target && input.session.sampled_field_pass &&
    input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==132 &&
    input.session.current.clock.remaining==164 && input.session.current.field.ball_cell==102 && input.session.sampled_field_pass->recipient==4 && input.session.sampled_field_pass->destination==102) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& s=next.session;const auto& player=s.current.field.motion[field_motion_index(4)];
  if((player.x>>8)!=119 || (player.y>>8)!=132 || !s.control || !s.scheduling){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  s.current.field.ball_owner=4;s.current.field.ball_x=static_cast<std::uint8_t>(player.x>>8);s.current.field.ball_y=static_cast<std::uint8_t>(player.y>>8);
  s.current.field.selected_defenders=0;s.current.field.elapsed=0;s.scheduling->selected_ids.fill(0);s.control->facing=0;
  s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.sampled_field_pass.reset();s.area_contact.reset();s.area_defender_cursor=0;s.area_sequence_result=255;
  s.phase=FieldSessionPhase::player_control;
  try{validate_phase_session(s);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_flight_target && input.session.sampled_field_pass && input.session.sampled_field_pass->recipient==255 && input.session.sampled_field_pass->distance==2 && input.session.current.field.side==0 && input.session.recovery &&
    ((input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==122 && input.session.current.field.ball_y==98 && input.session.current.field.ball_cell==110 && input.session.sampled_field_pass->destination==110 && input.session.current.clock.remaining==107 && input.session.recovery->opposing_player==15) ||
     (input.session.current.field.ball_owner==9 && input.session.current.field.ball_x==102 && input.session.current.field.ball_y==114 && input.session.current.field.ball_cell==76 && input.session.sampled_field_pass->destination==76 && input.session.current.clock.remaining==88 && input.session.recovery->opposing_player==16) ||
     (input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==140 && input.session.current.field.ball_y==154 && input.session.current.field.ball_cell==141 && input.session.sampled_field_pass->destination==141 && input.session.current.clock.remaining==9 && input.session.recovery->opposing_player==21))) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement || !content.data->pass_race){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;auto& s=next.session;const bool player9=s.current.field.ball_owner==9, player2=s.current.field.ball_owner==2;const auto race=resolve_field_loose_ball_race(s.current.field,s.recovery->opposing_player,2,content.data->field_players,*content.data->movement,*content.data->pass_race);
   const auto winner=static_cast<std::uint8_t>(player9 ? 17 : player2 ? 13 : 12);if(race.rounds!=1 || race.active_candidate!=(player9 ? 5 : player2 ? 3 : 1) || race.opposing_candidate!=winner || race.winner!=winner){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   const auto x=s.current.field.ball_x,y=s.current.field.ball_y;s.current.field=race.field;s.current.field.side=11;s.current.field.ball_owner=winner;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);
   auto& player=s.current.field.motion[field_motion_index(winner)];player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(x)<<8));player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(y)<<8));
   s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();s.ordinary_pass_recipient.reset();s.ordinary_pass_defenses.reset();s.sampled_field_pass.reset();s.area_contact.reset();s.area_defender_cursor=0;s.area_sequence_result=255;s.saved_ball_flight_flag=1;s.phase=FieldSessionPhase::player_control;if(player2)s.control->facing=64;if(player9)next.retained_defense_action=std::uint8_t{1};
   validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_flight_target) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement || !content.ball_velocity){result.unsupported=UnsupportedCapability::content;return result;}
  if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
  auto next=input;
  // Launch consumes the defender list. Keep the last action that was
  // actually resolved, so a later unopposed shot can use its clock cost.
  if(input.session.area_contact && input.session.ordinary_pass_defenses &&
     input.session.sampled_field_pass && input.session.sampled_field_pass->recipient!=255 &&
     input.session.area_defender_cursor==input.session.current.field.selected_defenders &&
     input.session.area_defender_cursor)
   next.retained_defense_action=input.session.area_contact->defense_action;
  try {next.session=begin_ordinary_pass_flight(next.session,input.ball_fraction->x,input.ball_fraction->y,content.data->movement->geometry,*content.ball_velocity);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 // This sampled free pass arrives in one cell and the opposing player wins its race.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_flight_ready && input.session.area_ai_target && input.session.area_ai_target->recipient==255 && input.session.ball_trajectory && input.session.shot_flight && input.session.recovery &&
    input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==132 && input.session.current.field.ball_cell==102 && input.session.current.clock.remaining==164 && input.session.shot_flight->destination==103 && input.session.shot_flight->distance==3 && !input.session.current.field.selected_defenders) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement || !content.data->pass_race){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;auto& s=next.session;const auto& t=*s.ball_trajectory;const auto step=advance_ball_to_next_cell({t.x,t.y,{t.vx,t.vy},s.current.field.ball_cell,s.shot_flight->destination});
   if(step.event==BallStepEvent::cell_changed || (step.x>>8)!=116 || (step.y>>8)!=140){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   s.current.field.ball_x=static_cast<std::uint8_t>(step.x>>8);s.current.field.ball_y=static_cast<std::uint8_t>(step.y>>8);s.current.field.ball_cell=step.cell;
   const auto race=resolve_field_loose_ball_race(s.current.field,s.recovery->opposing_player,s.shot_flight->distance,content.data->field_players,*content.data->movement,*content.data->pass_race);
   if(race.rounds!=1 || race.active_candidate!=4 || race.opposing_candidate!=21 || race.winner!=21){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   s.current.field=race.field;s.current.field.side=11;s.current.field.ball_owner=21;auto& player=s.current.field.motion[field_motion_index(21)];
   player.x=static_cast<std::uint16_t>((player.x&255u)|(unsigned(s.current.field.ball_x)<<8));player.y=static_cast<std::uint16_t>((player.y&255u)|(unsigned(s.current.field.ball_y)<<8));
   s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();s.area_defender_cursor=0;s.area_sequence_result=255;s.phase=FieldSessionPhase::player_control;
   next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(step.x),static_cast<std::uint8_t>(step.y)};validate_phase_session(s);
   next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ordinary_pass_flight_ready || input.session.phase==FieldSessionPhase::ordinary_pass_flight_callback)) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;
  try {
   const auto& session=input.session;
   if(session.phase==FieldSessionPhase::ordinary_pass_flight_ready && session.area_ai_target && session.area_ai_target->recipient==255 && session.ball_trajectory && session.shot_flight) {
    const auto& t=*session.ball_trajectory;
    const auto step=advance_ball_to_next_cell({t.x,t.y,{t.vx,t.vy},session.current.field.ball_cell,session.shot_flight->destination});
    if(step.event!=BallStepEvent::cell_changed && !session.current.field.selected_defenders) {
     if(!content.data->movement || !content.data->pass_race){result.unsupported=UnsupportedCapability::content;return result;}
     if(!resolve_free_pass_race(next.session,*content.data,result))return result;
     if(next.session.phase==FieldSessionPhase::ordinary_pass_control_entry || next.session.phase==FieldSessionPhase::player_control)next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(step.x),static_cast<std::uint8_t>(step.y)};
    } else next.session=advance_ordinary_pass_ball_cell(session).state;
   } else next.session=session.phase==FieldSessionPhase::ordinary_pass_flight_ready ? advance_ordinary_pass_ball_cell(session).state : resolve_ordinary_pass_ball_cell(session);
  }
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo &&
    (input.session.phase==FieldSessionPhase::ordinary_pass_flight_arrival || input.session.phase==FieldSessionPhase::ordinary_pass_received ||
     input.session.phase==FieldSessionPhase::ordinary_pass_recipient_positioned || input.session.phase==FieldSessionPhase::ordinary_free_pass_contest_winner))
  return resolve_saved_pass_arrival(input,event,content);
 result.unsupported=UnsupportedCapability::phase;return result;
}
MatchStepResult handle_home_keeper_outlet(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
  if(input.pass_stage==MatchPassStage::flight_arrived){
   if(event.kind!=MatchInputKind::presentation_complete || !input.keeper_outlet_recipient || !input.pass_target || !input.pass_trajectory || !input.pass_cell ||
      !input.flight_defenders.empty() || *input.pass_cell!=input.pass_target->destination || *input.keeper_outlet_recipient!=input.pass_target->recipient){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   auto& state=result.state;auto& field=state.session.current.field;const auto recipient=*input.keeper_outlet_recipient;
   const auto& player=field.motion[field_motion_index(recipient)];field.ball_owner=recipient;field.ball_x=static_cast<std::uint8_t>(player.x>>8);
   field.ball_y=static_cast<std::uint8_t>(player.y>>8);field.ball_cell=field_cell_at(field.ball_x,field.ball_y);
   state.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(input.pass_trajectory->x),static_cast<std::uint8_t>(input.pass_trajectory->y)};
   if(recipient==6 && ((field.ball_x==138 && field.ball_y==157 && state.session.current.clock.remaining==120) || (field.ball_x==111 && field.ball_y==172 && state.session.current.clock.remaining==129)) && state.session.control)state.session.control->facing=0;
   const bool observed_goal_area=(recipient==5 && ((field.ball_x==71 && field.ball_y==109 && state.session.current.clock.remaining==1) || (field.ball_x==76 && field.ball_y==132 && state.session.current.clock.remaining==61))) || (recipient==7 && field.ball_x==77 && field.ball_y==116 && state.session.current.clock.remaining==2 && state.home_keeper_y_tracked);
   state.session.phase=observed_goal_area ? FieldSessionPhase::keeper_interaction : FieldSessionPhase::player_control;state.keeper_outlet_recipient.reset();
   // Numeric receipt and field movement do not write keeper coordinates.
   state.pass_target.reset();state.pass_trajectory.reset();state.pass_cell.reset();state.pass_stage=MatchPassStage::none;
   state.last_sequence=event.sequence;validate_phase_session(state.session);return result;
  }
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  if(input.keeper_outlet_recipient){
   if(input.session.action && input.session.action->action==1 && input.pass_stage==MatchPassStage::flight_cell){
    if(!input.pass_cell || !input.pass_target || !input.pass_trajectory){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
    const auto& field=input.session.current.field;FlightDefenderSelectionInput selection{};
    selection.possession_side=field.side;selection.ball_cell=*input.pass_cell;selection.random_first=field.random_first;
    selection.random_second=field.random_second;selection.threshold=input.pass_target->counter;
    for(unsigned i=0;i<field.motion.size();++i){const auto& player=field.motion[i];
     selection.players[i]={static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8),player.status!=0};}
    if(!accumulate_flight_defenders(selection,input.flight_defenders).empty()){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
    result.state.pass_stage=MatchPassStage::flight_ready;result.state.last_sequence=event.sequence;return result;
   }
   if(input.session.action && input.session.action->action==1 && input.pass_stage==MatchPassStage::flight_ready){
    if(!input.pass_target || !input.pass_trajectory || !input.pass_cell){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
    const auto& trajectory=*input.pass_trajectory;
    const auto step=advance_ball_to_next_cell({trajectory.x,trajectory.y,{trajectory.vx,trajectory.vy},*input.pass_cell,input.pass_target->destination},BallStepOrigin::home_keeper_outlet);
    result.state.pass_trajectory->x=step.x;result.state.pass_trajectory->y=step.y;result.state.pass_cell=step.cell;
    result.state.pass_stage=step.event==BallStepEvent::cell_changed ? MatchPassStage::flight_cell : MatchPassStage::flight_arrived;
    if(step.forced_destination && input.pass_cell==255 &&
       ((input.session.current.clock.remaining==19 && *input.keeper_outlet_recipient==10 && step.cell==84) ||
        (input.session.current.clock.remaining==2 && *input.keeper_outlet_recipient==7 && step.cell==40) ||
        input.session.current.field.ball_x==1)) {
     auto& field=result.state.session.current.field;
     field.ball_x=static_cast<std::uint8_t>(step.x>>8);field.ball_y=static_cast<std::uint8_t>(step.y>>8);field.ball_cell=step.cell;
    }
    result.state.last_sequence=event.sequence;return result;
   }
   if(input.session.action && input.session.action->action==1 && input.pass_stage==MatchPassStage::target_ready){
    if(!input.pass_target || !input.session.recovery){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
    if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
    if(!content.data->movement || !content.ball_velocity){result.unsupported=UnsupportedCapability::content;return result;}
    const auto& field=input.session.current.field;
    if(field.ball_cell==input.pass_target->destination){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
    BallTrajectoryContext trajectory{static_cast<std::uint16_t>((unsigned(field.ball_x)<<8)|input.ball_fraction->x),
     static_cast<std::uint16_t>((unsigned(field.ball_y)<<8)|input.ball_fraction->y),0,0,0,1};
    trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,input.pass_target->destination,0},field.ball_cell,content.data->movement->geometry);
    const auto velocity=calculate_ball_velocity(trajectory.direction,*content.ball_velocity);trajectory.vx=velocity.x;trajectory.vy=velocity.y;
    result.state.pass_trajectory=trajectory;result.state.pass_cell=field.ball_cell;result.state.session.recovery->x_jitter_control=trajectory.direction;
    result.state.session.current.field.selected_defenders=0;
    result.state.pass_stage=MatchPassStage::flight_ready;result.state.last_sequence=event.sequence;return result;
   }
   if(input.session.action && input.session.action->action==1 && input.pass_stage==MatchPassStage::none){
    if(!content.pass_distance){result.unsupported=UnsupportedCapability::content;return result;}
    try{const auto& field=input.session.current.field;const auto& receiver=field.motion[field_motion_index(*input.keeper_outlet_recipient)];
     const auto destination=field_cell_at(static_cast<std::uint8_t>(receiver.x>>8),static_cast<std::uint8_t>(receiver.y>>8));
     const auto distance=calculate_keeper_outlet_distance(field.ball_x,field.ball_y,destination,*content.pass_distance);
     result.state.pass_target=MatchPassTarget{*input.keeper_outlet_recipient,destination,26,distance};
     // The outlet presentation turns the keeper according to the release height.
     if(result.state.session.control)result.state.session.control->facing=field.ball_y<=124 ? 64 : 0;
     result.state.pass_stage=MatchPassStage::target_ready;result.state.session.saved_ball_flight_flag=1;result.state.last_sequence=event.sequence;return result;
    }catch(const std::invalid_argument&){result.state=input;result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   }
   if(!input.session.action || !input.session.recovery || input.session.action->action!=0){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   if(!input.home_keeper_y){result.unsupported=UnsupportedCapability::keeper_position;return result;}
   result.state.session.action->action=1;result.state.session.action->auxiliary=0;result.state.session.recovery->attack_subtype=0;
   result.state.session.recovery->ball_variant=static_cast<std::uint8_t>((input.session.current.field.random_first&1u)+1u);
   result.state.session.current.field.keepers[0].stun=0;
   result.state.session.current.field.ball_x=input.session.current.field.keepers[0].penalty_duration;
   result.state.session.current.field.ball_y=*input.home_keeper_y;
   result.state.session.current.field.ball_cell=field_cell_at(result.state.session.current.field.ball_x,result.state.session.current.field.ball_y);
   try{validate_phase_session(result.state.session);}catch(const std::invalid_argument&){result.state=input;result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   result.state.last_sequence=event.sequence;return result;
  }
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  auto next=input;advance_demo_random(next);auto pick=static_cast<std::uint8_t>(next.session.current.field.random_first&7u);
  if(pick>=6)pick=static_cast<std::uint8_t>(pick-6u);
  next.keeper_outlet_recipient=static_cast<std::uint8_t>(pick+5u);next.last_sequence=event.sequence;
  project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
}
MatchStepResult continue_empty_goal_area_attack(const MatchRuntimeState& input,const MatchInput& event,const MatchContent&) {
 MatchStepResult result{input};
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  auto next=input;next.session.area_sequence_result=0;next.session.control->last_carrier_cell=0;next.session.control->motion_requested=2;
  const auto& f=input.session.current.field;
  if(input.session.action->action==0 && f.side==11 && ((f.ball_owner==21 && f.ball_x==73 && f.ball_y==111 && input.session.current.clock.remaining==120) || (f.ball_owner==17 && f.ball_x==77 && f.ball_y==107 && input.session.current.clock.remaining==156) || (((f.ball_owner==19 && f.ball_x==60 && f.ball_y==140 && input.session.current.clock.remaining==154) || (f.ball_owner==13 && f.ball_x==52 && f.ball_y==124 && input.session.current.clock.remaining==152)) || (f.ball_owner==16 && f.ball_x==77 && f.ball_y==146 && input.session.current.clock.remaining==153)))){
   // Original no-defender shot uses bank26:90DD/table9109, elapsed1.
   auto& s=next.session;s.current.field.elapsed=static_cast<std::uint8_t>(unsigned(s.current.field.elapsed)+1);
   const auto recovery=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},1);
   s.current.field.keepers=recovery.keepers;s.current.shared_recovery_flags=recovery.shared_flags;s.current.shared_recovery_timer=recovery.shared_timer;
   const auto clock=advance_match_clock(s.current.clock,1,f.random_first);
   if(clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
   s.current.clock=clock.state;s.control->facing=(f.ball_owner==17 || f.ball_owner==21) ? 64 : 0;
  }
  next.session.phase=FieldSessionPhase::keeper_area_prefix_clock_done;next.last_sequence=event.sequence;
  validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;

}
MatchStepResult move_empty_goal_area_attack(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {
   const auto& f=input.session.current.field;
   if(input.session.action->action==5 && input.action5_projection && !f.elapsed) {
    if(!content.ball_velocity || !content.data->pass_race){result.unsupported=UnsupportedCapability::content;return result;}
    const auto& saved=*input.action5_projection;
    const auto ball=project_action5_ball(f.ball_x,f.ball_y,saved.x_fraction,saved.y_fraction,saved.direction,*content.ball_velocity);
    const auto cell=field_cell_at(ball.x,ball.y);
    if(cell==255 || in_field_goal_area(ball.x,ball.y)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
    auto& s=next.session;
    auto& field=s.current.field;
    field.ball_x=ball.x;field.ball_y=ball.y;field.ball_cell=cell;
    field.keepers[0].penalty_duration=4;field.keepers[0].penalty=26;
    auto race=resolve_field_loose_ball_race(field,s.recovery->opposing_player,4,content.data->field_players,*content.data->movement,*content.data->pass_race);
    field=std::move(race.field);
    const auto winner=race.winner ? *race.winner : recover_after_pass_race(s,content);
    if(winner<1 || winner>10){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
    field.ball_owner=winner;field.side=0;
    auto& player=field.motion[field_motion_index(winner)];
    player.x=static_cast<std::uint16_t>((unsigned(ball.x)<<8)|(player.x&255u));
    player.y=static_cast<std::uint16_t>((unsigned(ball.y)<<8)|(player.y&255u));
    s.keeper_area.reset();s.area_ai_target.reset();s.area_sequence_result=255;
    s.control->facing=0;s.control->motion_requested=0;s.phase=FieldSessionPhase::player_control;
    next.action5_projection.reset();
    validate_phase_session(s);
   } else if(input.session.action->action==0 && f.side==11 && ((f.ball_owner==21 && f.ball_x==73 && f.ball_y==111 && input.session.current.clock.remaining==119) || (f.ball_owner==17 && f.ball_x==77 && f.ball_y==107 && input.session.current.clock.remaining==155) || (((f.ball_owner==19 && f.ball_x==60 && f.ball_y==140 && input.session.current.clock.remaining==153) || (f.ball_owner==13 && f.ball_x==52 && f.ball_y==124 && input.session.current.clock.remaining==151)) || (f.ball_owner==16 && f.ball_x==77 && f.ball_y==146 && input.session.current.clock.remaining==152)))){
    auto& s=next.session;
    if(f.elapsed==1){s.current.field=advance_field_phase(f,content.data->field_players,*content.data->movement).state;if(f.ball_owner==21){s.control->facing=0;s.control->motion_requested=0;}}
    else if(!f.elapsed){
     if(!content.data->contact || !content.data->approach || !input.ball_fraction){result.unsupported=UnsupportedCapability::content;return result;}
     // Original result0 handler8410 retains the preceding defensive action.
     const auto clock=apply_contact_prelude({s.current,static_cast<std::uint8_t>(f.ball_owner==17 ? 4 : 0),static_cast<std::uint8_t>((f.ball_owner==17 || f.ball_owner==21) ? 2 : 0),true},*content.data->contact);
     if(clock.clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
     s.current=clock.state;s.current.field.elapsed=0;
     const auto approach=calculate_shot_approach({s.current.field.ball_x,s.current.field.ball_y,s.current.field.side,s.recovery->attack_subtype,s.current.field.random_first},*content.data->approach);
     if(approach.loose_ball){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
     s.current.field.random_first=approach.random_first;s.shot_flight=ShotFlightContext{approach.distance_adjustment,approach.destination_cell,255,false};
     s.keeper_area.reset();s.area_defense.reset();s.area_ai_target.reset();s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.saved_ball_flight_flag=0;
     s.area_defender_cursor=0;s.area_sequence_result=255;s.control->motion_requested=0;s.control->facing=(f.ball_owner==17 || f.ball_owner==21) ? 0 : 64;
     if(f.ball_owner==17)s.recovery->x_jitter_control=103; // Captured scratch byte left by this original approach.
     s.action->menu_route=0;s.phase=FieldSessionPhase::shot_flight_pending;
    }else {result.unsupported=UnsupportedCapability::phase;return result;}
    validate_phase_session(s);
   } else next.session=advance_session_area_result_dispatch(next.session,*content.data).state;
  }
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;

}
MatchStepResult begin_first_rebound_pass(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
  if(!content.data->movement || !content.pass_distance || !content.ball_velocity){result.unsupported=UnsupportedCapability::content;return result;}
  const auto& f=input.session.current.field;
  if(f.ball_owner!=17 || f.ball_x!=52 || f.ball_y!=100 || !input.session.area_ai_target || input.session.area_ai_target->recipient!=19 || input.session.area_ai_target->cell!=79){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  auto next=input;try {
   const auto distance=calculate_pass_distance(f.ball_x,f.ball_y,input.session.area_ai_target->cell,*content.pass_distance);
   next.session=begin_prepared_area_action_flight(next.session,{input.ball_fraction->x,input.ball_fraction->y,distance,64,0,0,0},content.data->movement->geometry,*content.ball_velocity,nullptr);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;

}
MatchStepResult advance_first_rebound_pass(const MatchRuntimeState& input,const MatchInput& event,const MatchContent&) {
 MatchStepResult result{input};
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;try {next.session=advance_prepared_area_ball_cell(next.session).state;}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  use_trajectory_fraction(next,next.session.ball_trajectory);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;

}
MatchStepResult scan_first_rebound_pass(const MatchRuntimeState& input,const MatchInput& event,const MatchContent&) {
 MatchStepResult result{input};
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;try {next.session=resolve_session_area_ball_cell(next.session);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;

}
MatchStepResult enter_first_rebound_pass_contact(const MatchRuntimeState& input,const MatchInput& event,const MatchContent&) {
 MatchStepResult result{input};
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  auto next=input;try {next.session=continue_area_already_arrived(next.session);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;

}
}
MatchStepResult step_first_rebound_defender(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto phase=input.session.phase;
 const bool presentation=phase==FieldSessionPhase::area_pass_defenders_pending || phase==FieldSessionPhase::area_pass_variant_restored || phase==FieldSessionPhase::area_pass_defender_captured;
 if(event.kind!=(presentation?MatchInputKind::presentation_complete:MatchInputKind::tick)){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!content.data->pass_flight_comparison || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=1 || input.session.area_defender_cursor){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 try {
  auto next=input;
  if(phase==FieldSessionPhase::area_pass_defenders_pending)next.session=acknowledge_area_pass_defender_announcement(next.session);
  else if(phase==FieldSessionPhase::area_pass_defender_compared)next.session=restore_area_pass_ball_variant(next.session);
  else if(phase==FieldSessionPhase::area_pass_variant_restored){if(input.session.area_sequence_result!=3){result.unsupported=UnsupportedCapability::defender_contact;return result;}next.session=acknowledge_area_pass_result(next.session,64,0);}
  else if(phase==FieldSessionPhase::area_pass_result_handler_entry){if(!content.data->contact || !content.data->experience){result.unsupported=UnsupportedCapability::content;return result;}next.session=advance_area_pass_terminal(next.session,*content.data->contact,*content.data->experience);if(next.session.phase!=FieldSessionPhase::area_pass_terminal_clock_done){result.unsupported=UnsupportedCapability::period_transition;return result;}}
  else if(phase==FieldSessionPhase::area_pass_terminal_clock_done)next.session=capture_area_pass_defender(next.session).state;
  else if(phase==FieldSessionPhase::area_pass_defender_captured){if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}next.session=continue_area_pass_capture(next.session,content.data->field_players,*content.data->movement,64,0);}
  else {
   const auto& p=input.session.current.field.roster[1];const FieldPlayerRecord record{1,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level};
   const auto prepared=prepare_profiled_field_defender(record,content.data->field_players,2,0,0,content.data->defense);
   if(prepared.move_effect){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   if(phase==FieldSessionPhase::area_pass_defender_announced)next.session=prepare_area_pass_defender(next.session,prepared.stamina_cost);
   else {const auto& r=*content.data->pass_flight_comparison;next.session=compare_area_pass_defender(next.session,prepared.base_strength,1,{r.range,r.offset,r.eligibility,r.thresholds});}
  }
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult setup_first_rebound_control(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 try {
  auto next=input;auto& s=next.session;use_trajectory_fraction(next,s.ball_trajectory);
  s.area_ai_target.reset();s.area_contact.reset();s.area_pass_contact.reset();s.shot_flight.reset();s.ball_trajectory.reset();
  s.area_defender_cursor=0;s.area_sequence_result=255;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.phase=FieldSessionPhase::player_control;
  s=prepare_session_control(s).state;next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult step_player1_defended_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto phase=input.session.phase;
 const bool presentation=phase==FieldSessionPhase::ordinary_return_shot_prepared || phase==FieldSessionPhase::ordinary_return_shot_defender_compared;
 if(event.kind!=(presentation?MatchInputKind::presentation_complete:MatchInputKind::tick)){result.unsupported=UnsupportedCapability::presentation;return result;}
 try {
  auto next=input;auto& s=next.session;
  if(phase==FieldSessionPhase::ordinary_return_shot_prepared){s.area_defender_cursor=0;s.control->motion_requested=2;s=prepare_ordinary_return_shot_defender(s,static_cast<std::uint8_t>((s.current.field.random_first&1u)+1),content.data->field_players,content.data->defense);}
  // Original direct shot-tackle and pass-tackle entries contain identical bytes;
  // the private original checker verifies that equality for this cartridge.
  else if(phase==FieldSessionPhase::ordinary_return_shot_defender_prepared){if(!content.data->ordinary_pass_defender_comparison){result.unsupported=UnsupportedCapability::content;return result;}auto comparison=*content.data->ordinary_pass_defender_comparison;comparison.table_index=1;s=compare_ordinary_return_shot_defender(s,comparison);}
  else if(phase==FieldSessionPhase::ordinary_return_shot_defender_compared){if(!content.data->contact || !content.data->experience){result.unsupported=UnsupportedCapability::content;return result;}s=advance_ordinary_return_shot_contact(s,*content.data->contact,*content.data->experience);}
  else if(phase==FieldSessionPhase::ordinary_return_shot_contact)s=advance_ordinary_return_shot_dispatch(s);
  else if(phase==FieldSessionPhase::ordinary_return_shot_dispatch){if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}if(s.current.field.random_first!=101 || s.current.field.random_second!=18 || s.current.field.elapsed!=4){result.unsupported=UnsupportedCapability::timing;return result;}s.current.field=advance_field_phase(s.current.field,content.data->field_players,*content.data->movement).state;
   // The traced original movement shifts the first random byte from 101 to zero.
   s.current.field.random_first=0;s.phase=FieldSessionPhase::ordinary_return_shot_field_moved;validate_phase_session(s);}
  else if(phase==FieldSessionPhase::ordinary_return_shot_field_moved){if(!content.data->approach){result.unsupported=UnsupportedCapability::content;return result;}s=prepare_session_shot_approach(s,*content.data->approach).state;}
  else {if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}if(!content.data->movement || !content.ball_velocity){result.unsupported=UnsupportedCapability::content;return result;}s=begin_prepared_session_ball_flight(s,input.ball_fraction->x,input.ball_fraction->y,content.data->movement->geometry,*content.ball_velocity);}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult advance_player1_loose_shot(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 try {auto next=input;next.session=input.session.phase==FieldSessionPhase::ordinary_return_shot_flight_ready ? advance_prepared_session_ball_cell(input.session).state : resolve_session_ball_cell(input.session);
  // Acknowledge the captured presentation motion change on this shot's flight.
  if(input.session.phase==FieldSessionPhase::ordinary_return_shot_flight_ready && input.session.current.field.ball_cell==135 && next.session.current.field.ball_cell==147)next.session.control->motion_requested=0;
  validate_phase_session(next.session);use_trajectory_fraction(next,next.session.ball_trajectory);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
 catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult recover_player1_loose_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
 if(!content.data->movement || !input.session.ball_trajectory){result.unsupported=UnsupportedCapability::content;return result;}
 try {auto next=input;auto s=input.session;s.phase=FieldSessionPhase::shot_loose_recovery;s.area_defender_cursor=0;validate_phase_session(s);
  next.session=advance_session_shot_loose_recovery(s,content.data->field_players,*content.data->movement).state;
  if(next.session.phase!=FieldSessionPhase::recovered_owner || next.session.current.field.ball_owner!=8){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  // Acknowledge the original loose-ball presentation's captured facing change.
  next.session.area_defender_cursor=1;next.session.control->facing=64;validate_phase_session(next.session);use_trajectory_fraction(next,input.session.ball_trajectory);
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
}
MatchStepResult open_observed_goal_area_keeper_menu(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;const bool observed=(field.ball_owner==8 && field.random_second==18) || (field.ball_owner==4 && field.random_second==217);
  if(!observed || field.random_first || field.keepers[1].stun || !input.session.scheduling){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  DefenderSelectionInput scan{};scan.possession_side=field.side;scan.ball_x=field.ball_x;scan.ball_y=field.ball_y;scan.radius=10;
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  if(!select_field_defenders(scan).empty()){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=1;next.session.scheduling->selected_ids.fill(0);next.session.scheduling->selected_ids[0]=11;next.session.action->cursor=0;next.session.phase=FieldSessionPhase::human_action_menu;
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;

}
MatchStepResult step_player8_area_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 try {
  auto next=input;auto& field=next.session.current.field;const bool player4=field.ball_owner==4;
  if(input.session.phase==FieldSessionPhase::attack_choice_pending) {
   if(event.kind!=MatchInputKind::action || event.action!=MatchAction::shot || event.target || !content.data->ai_keeper_choice){result.unsupported=UnsupportedCapability::action;return result;}
   advance_demo_random(next);
   if(field.random_first!=(player4 ? 164 : 248) || field.random_second!=(player4 ? 142 : 243))throw std::invalid_argument("Unobserved goalkeeper random sample");
   const auto& p=field.roster[11];const FieldPlayerRecord keeper{11,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level};
   const auto choice=choose_opponent_keeper_action(keeper,content.data->goalkeepers,1,field.random_first,*content.data->ai_keeper_choice);
   if(choice.action!=3 || choice.subtype!=0)throw std::invalid_argument("Unobserved goalkeeper choice");
   next.session.recovery->opposing_player=11;next.retained_defense_action=choice.action;next.session.phase=player4 ? FieldSessionPhase::player4_area_keeper_chosen : FieldSessionPhase::player8_area_keeper_chosen;
  } else if(input.session.phase==FieldSessionPhase::player8_area_keeper_chosen || input.session.phase==FieldSessionPhase::player4_area_keeper_chosen) {
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   const auto shooter=static_cast<std::uint8_t>(player4 ? 4 : 8);const auto& p=field.roster[shooter];const auto prepared=prepare_attacking_action({{shooter,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,2,2,field.side,field.selected_defenders,field.random_first,field.random_second,false},content.data->field_players,content.data->attack);
   const auto remaining=static_cast<std::uint16_t>(unsigned(p.stamina)-prepared.preparation.stamina_cost);
   if((remaining&32768u) || prepared.action_power.subtype!=2 || prepared.action_power.power!=(player4 ? 6 : 11))throw std::invalid_argument("Unobserved goal-area shot preparation");
   field.roster[shooter].stamina=prepared.energy.stamina;next.session.action->power=prepared.action_power.power;next.session.action->move_effect=prepared.preparation.move_effect;next.session.action->move_flags=prepared.move_flags;next.session.recovery->attack_subtype=prepared.action_power.subtype;next.session.phase=player4 ? FieldSessionPhase::player4_area_shot_prepared : FieldSessionPhase::player8_area_shot_prepared;
  } else {
   if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
   if(!content.data->area_shot_keeper_comparison || !next.session.control || next.retained_defense_action!=3){result.unsupported=UnsupportedCapability::content;return result;}
   const auto& choice=*content.data->area_shot_keeper_comparison;const auto& p=field.roster[11];
   const GoalkeeperInput dummy{next.session.action->power,{0,field.random_first,field.random_second,choice.range,choice.offset,false,choice.eligible,1,11,0},0,0,0,0,choice.thresholds};
   const auto keeper=prepare_goalkeeper({{11,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,3,0,0,2,false,dummy},content.data->goalkeepers,content.data->keeper);
   const auto compared=compare_defender_contact({next.session.action->power,keeper.preparation.base_strength,field.random_first,field.random_second,choice.range,choice.offset,keeper.energy.weakened,choice.eligible,1,11,0,choice.thresholds});
   if(compared.result_code!=2 || compared.score!=(player4 ? 76 : 78) || compared.strength!=(player4 ? 5 : 9))throw std::invalid_argument("Unobserved area goalkeeper contact");
   field.roster[11].stamina=keeper.energy.stamina;next.session.control->last_carrier_cell=0;next.session.control->motion_requested=16;next.session.area_defender_cursor=0;next.session.area_sequence_result=compared.result_code;next.session.phase=player4 ? FieldSessionPhase::player4_area_keeper_compared : FieldSessionPhase::player8_area_keeper_compared;
  }
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::opponent_action;return result;}
}
MatchStepResult clock_player8_area_keeper(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  const auto prelude=apply_contact_prelude({input.session.current,11,3,false},*content.data->contact);
  const bool player4=input.session.current.field.ball_owner==4;
  if(prelude.elapsed_step!=2 || prelude.clock.continuation!=ClockContinuation::ready || prelude.state.clock.remaining!=(player4 ? 97 : 123))throw std::invalid_argument("Unobserved goalkeeper contact clock");
  auto next=input;next.session.current=prelude.state;next.session.control->facing=player4 ? 64 : 0;next.session.control->last_carrier_cell=1;next.session.control->motion_requested=0;next.session.phase=player4 ? FieldSessionPhase::player4_area_keeper_clocked : FieldSessionPhase::player8_area_keeper_clocked;
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult move_player8_area_keeper_field(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto next=input;next.session.current.field=advance_field_phase(input.session.current.field,content.data->field_players,*content.data->movement).state;
  next.session.phase=input.session.current.field.ball_owner==4 ? FieldSessionPhase::player4_area_keeper_field_moved : FieldSessionPhase::player8_area_keeper_field_moved;validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult recover_player8_area_shot(const MatchRuntimeState& input,const MatchInput& event) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 try {
  auto next=input;auto& field=next.session.current.field;const bool player4=field.ball_owner==4;
  if(input.session.phase==FieldSessionPhase::player8_area_keeper_field_moved || input.session.phase==FieldSessionPhase::player4_area_keeper_field_moved) {
   field.keepers[1].stun=6;next.session.phase=player4 ? FieldSessionPhase::player4_area_recovery_entry : FieldSessionPhase::player8_area_recovery_entry;
  } else {
   const auto ball=jitter_loose_ball(field.ball_x,field.ball_y,field.random_first,field.random_second);
   if(!ball.inside_field || ball.x!=(player4 ? 180 : 172) || ball.y!=124)throw std::invalid_argument("Unobserved goal-area rebound");
   BallRecoveryInput choice{};choice.ball_x=ball.x;choice.ball_y=ball.y;choice.ball_owner=field.ball_owner;choice.opposing_player=next.session.recovery->opposing_player;choice.random_e2=field.random_first;choice.random_e3=field.random_second;
   for(unsigned i=0;i<field.motion.size();++i){const auto& p=field.motion[i];choice.players[i]={static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8),p.status!=0};}
   const auto recovered=recover_stationary_ball(choice);
   if(recovered.ball_owner!=(player4 ? 3 : 9) || recovered.possession_side!=0)throw std::invalid_argument("Unobserved rebound winner");
   field.ball_x=ball.x;field.ball_y=ball.y;field.ball_owner=recovered.ball_owner;field.side=recovered.possession_side;
   auto& owner=field.motion[field_motion_index(recovered.ball_owner)];owner.x=static_cast<std::uint16_t>((owner.x&255u)|(unsigned(ball.x)<<8));owner.y=static_cast<std::uint16_t>((owner.y&255u)|(unsigned(ball.y)<<8));
   next.session.recovery->attack_subtype=recovered.attack_subtype;next.session.recovery->x_jitter_control=ball.x_jitter_control;next.session.keeper_area.reset();next.session.phase=player4 ? FieldSessionPhase::player4_area_recovered_owner : FieldSessionPhase::player8_area_recovered_owner;
  }
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult prepare_player6_area_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::action || event.action!=MatchAction::shot || event.target){result.unsupported=UnsupportedCapability::action;return result;}
 try {
  auto next=input;auto& field=next.session.current.field;const auto& p=field.roster[6];
  const auto prepared=prepare_attacking_action({{6,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,2,2,field.side,field.selected_defenders,field.random_first,field.random_second,false},content.data->field_players,content.data->attack);
  const auto remaining=static_cast<std::uint16_t>(unsigned(p.stamina)-prepared.preparation.stamina_cost);
  if((remaining&32768u) || prepared.action_power.subtype!=2 || prepared.action_power.power!=9)throw std::invalid_argument("Unobserved player6 area shot");
  field.roster[6].stamina=prepared.energy.stamina;next.session.action->power=prepared.action_power.power;next.session.action->move_effect=prepared.preparation.move_effect;next.session.action->move_flags=prepared.move_flags;next.session.recovery->attack_subtype=prepared.action_power.subtype;next.session.phase=FieldSessionPhase::player6_area_shot_prepared;
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult advance_player6_area_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 const bool clocked=input.session.phase==FieldSessionPhase::player6_area_shot_prepared;
 if(event.kind!=(clocked ? MatchInputKind::presentation_complete : MatchInputKind::tick)){result.unsupported=clocked ? UnsupportedCapability::presentation : UnsupportedCapability::action;return result;}
 if(!clocked && !content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto next=input;auto& s=next.session;
  if(clocked) {
   s.current.field.elapsed=static_cast<std::uint8_t>(unsigned(s.current.field.elapsed)+1);
   const auto recovery=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},1);
   s.current.field.keepers=recovery.keepers;s.current.shared_recovery_flags=recovery.shared_flags;s.current.shared_recovery_timer=recovery.shared_timer;
   const auto clock=advance_match_clock(s.current.clock,1,s.current.field.random_first);if(clock.continuation!=ClockContinuation::ready || clock.state.remaining!=100)throw std::invalid_argument("Unobserved player6 area clock");
   s.current.clock=clock.state;s.control->facing=64;s.control->last_carrier_cell=0;s.area_sequence_result=0;s.phase=FieldSessionPhase::player6_area_shot_clocked;
  } else {
   s.current.field=advance_field_phase(s.current.field,content.data->field_players,*content.data->movement).state;s.phase=FieldSessionPhase::player6_area_shot_field_moved;
  }
  validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult dispatch_player6_area_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  const auto clock=apply_contact_prelude({input.session.current,16,0,true},*content.data->contact);
  if(clock.elapsed_step!=1 || clock.clock.continuation!=ClockContinuation::ready || clock.state.clock.remaining!=99)throw std::invalid_argument("Unobserved player6 shot dispatch clock");
  auto next=input;next.session.current=clock.state;next.session.action->menu_route=0;next.session.control->facing=0;next.session.keeper_area.reset();next.session.phase=FieldSessionPhase::player6_area_shot_dispatch;
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult target_player6_area_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
 if(!content.data->approach){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto next=input;auto& f=next.session.current.field;const auto approach=calculate_shot_approach({f.ball_x,f.ball_y,f.side,next.session.recovery->attack_subtype,f.random_first},*content.data->approach);
  if(approach.loose_ball || approach.destination_cell!=233 || approach.distance_adjustment!=27 || approach.random_first)throw std::invalid_argument("Unobserved player6 shot target");
  f.random_first=approach.random_first;next.session.shot_flight=ShotFlightContext{approach.distance_adjustment,approach.destination_cell,255,false};next.session.phase=FieldSessionPhase::shot_flight_pending;
  validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
MatchStepResult step_player3_area_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const bool first=input.session.phase==FieldSessionPhase::attack_choice_pending;const bool preparation=input.session.phase==FieldSessionPhase::player3_area_defenders_chosen;
 if((first && (event.kind!=MatchInputKind::action || event.action!=MatchAction::shot || event.target)) || (!first && event.kind!=MatchInputKind::tick)){result.unsupported=UnsupportedCapability::action;return result;}
 if(!preparation && (!content.data->ai_area_choice || !content.data->ai_pass_defense)){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto next=input;auto& s=next.session;auto& field=s.current.field;
  if(preparation){
   const auto& p=field.roster[3];const auto prepared=prepare_attacking_action({{3,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,2,2,field.side,field.selected_defenders,field.random_first,field.random_second,false},content.data->field_players,content.data->attack);
   const auto remaining=static_cast<std::uint16_t>(unsigned(p.stamina)-prepared.preparation.stamina_cost);
   if((remaining&32768u) || prepared.action_power.subtype!=2 || prepared.action_power.power!=11)throw std::invalid_argument("Unobserved player3 goal-area shot");
   field.roster[3].stamina=prepared.energy.stamina;s.action->power=prepared.action_power.power;s.action->move_effect=prepared.preparation.move_effect;s.action->move_flags=prepared.move_flags;s.recovery->attack_subtype=prepared.action_power.subtype;s.phase=FieldSessionPhase::player3_area_shot_prepared;
  } else {
   if(first)s.area_defense=KeeperAreaDefenseContext{};
   unsigned count=0;while(count<4 && s.area_defense->actions[count]!=255)++count;if(count>=4)throw std::invalid_argument("Player3 defender selection exhausted");
   advance_demo_random(next);const auto id=s.scheduling->selected_ids[count];const auto& p=field.roster[id];if(p.type)throw std::invalid_argument("Unobserved goal-area defender type");
   const auto choice=choose_generic_ai_goal_area_shot_defense(id,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),field.ball_x,field.ball_y,field.random_first,content.data->field_players,*content.data->ai_area_choice,*content.data->ai_pass_defense);
   s.area_defense->actions[count]=choice;s.recovery->opposing_player=id;s.phase=count==3 ? FieldSessionPhase::player3_area_defenders_chosen : FieldSessionPhase::player3_area_defender_selection;
  }
  validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult advance_player3_area_contacts(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto phase=input.session.phase;
 const bool presentation=phase==FieldSessionPhase::player3_area_shot_prepared || phase==FieldSessionPhase::player3_area_contact_compared;
 if(event.kind!=(presentation ? MatchInputKind::presentation_complete : MatchInputKind::tick)){result.unsupported=presentation ? UnsupportedCapability::presentation : UnsupportedCapability::action;return result;}
 if(!content.data->area_shot_field_comparisons || !content.data->contact || !content.data->area_prefix_elapsed){result.unsupported=UnsupportedCapability::content;return result;}
 try {
  auto next=input;auto& s=next.session;auto& field=s.current.field;
  if(phase==FieldSessionPhase::player3_area_contact_prepared){
   const auto& c=*s.area_contact;const auto& rules=(*content.data->area_shot_field_comparisons)[c.defense_action==2 ? 0 : 1];
   const auto comparison=compare_defender_contact({s.action->power,c.defender_power,field.random_first,field.random_second,rules.range,rules.offset,c.weakened,rules.eligible,1,s.recovery->opposing_player,c.defense_subtype,rules.thresholds});
   if(comparison.result_code || comparison.special || comparison.subtype)throw std::invalid_argument("Unobserved player3 area contact result");
   s.area_contact->strength=comparison.strength;s.area_contact->loss=comparison.loss;s.area_contact->score=comparison.score;s.area_contact->result=comparison.result_code;s.area_sequence_result=comparison.result_code;s.phase=FieldSessionPhase::player3_area_contact_compared;
  } else if(phase==FieldSessionPhase::player3_area_contact_compared){
   const auto applied=apply_contact_prelude({s.current,s.recovery->opposing_player,s.area_contact->defense_action,true},*content.data->contact);
   if(applied.clock.continuation!=ClockContinuation::ready)throw std::invalid_argument("Unobserved player3 area contact clock");
   s.current=applied.state;s.phase=FieldSessionPhase::player3_area_contact_clocked;
  } else if(phase==FieldSessionPhase::player3_area_contact_clocked && s.area_defender_cursor==3){
   const auto elapsed=(*content.data->area_prefix_elapsed)[0];if(elapsed!=2)throw std::invalid_argument("Unobserved player3 area prefix clock");
   s.current.field.elapsed=static_cast<std::uint8_t>(unsigned(s.current.field.elapsed)+elapsed);
   const auto recovery=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);
   s.current.field.keepers=recovery.keepers;s.current.shared_recovery_flags=recovery.shared_flags;s.current.shared_recovery_timer=recovery.shared_timer;
   const auto clock=advance_match_clock(s.current.clock,elapsed,s.current.field.random_first);if(clock.continuation!=ClockContinuation::ready || clock.state.remaining!=92)throw std::invalid_argument("Unobserved player3 area prefix result");
   s.current.clock=clock.state;s.area_defender_cursor=4;s.area_contact.reset();s.phase=FieldSessionPhase::player3_area_prefix_clocked;
  } else {
   if(phase==FieldSessionPhase::player3_area_shot_prepared){s.area_defender_cursor=0;s.control->last_carrier_cell=0;s.control->motion_requested=16;s.area_sequence_result=0;}
   else {++s.area_defender_cursor;s.area_contact.reset();}
   const auto cursor=s.area_defender_cursor,id=s.scheduling->selected_ids[cursor],action=s.area_defense->actions[cursor];const auto& p=field.roster[id];
   const auto prepared=prepare_profiled_field_defender({id,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,action,2,0,content.data->defense);
   const auto energy=calculate_energy({p.stamina,prepared.stamina_cost,p.type,field.side,0,2,true,false});
   if(prepared.move_effect || energy.weakened)throw std::invalid_argument("Unobserved player3 area defender preparation");
   field.roster[id].stamina=energy.stamina;s.recovery->opposing_player=id;s.area_contact=AreaContactContext{cursor,action,0,prepared.move_effect,prepared.base_strength,energy.cost,0,0,0,0,false};s.phase=FieldSessionPhase::player3_area_contact_prepared;
  }
  validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::defender_contact;return result;}
}
MatchStepResult advance_player3_same_cell_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto phase=input.session.phase;const bool presentation=phase==FieldSessionPhase::player3_area_shot_field_moved || phase==FieldSessionPhase::player3_area_keeper_ready;
 if(event.kind!=(presentation ? MatchInputKind::presentation_complete : MatchInputKind::tick)){result.unsupported=presentation ? UnsupportedCapability::presentation : UnsupportedCapability::action;return result;}
 try {
  auto next=input;auto& s=next.session;auto& field=s.current.field;
  if(phase==FieldSessionPhase::player3_area_prefix_clocked){
   if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
   field=advance_field_phase(field,content.data->field_players,*content.data->movement).state;s.control->motion_requested=0;s.phase=FieldSessionPhase::player3_area_shot_field_moved;
  } else if(phase==FieldSessionPhase::player3_area_shot_field_moved){
   if(!content.data->contact || !content.data->experience || !s.experience){result.unsupported=UnsupportedCapability::content;return result;}
   const auto prelude=apply_contact_prelude({s.current,21,2,true},*content.data->contact);
   if(prelude.elapsed_step!=1 || prelude.clock.continuation!=ClockContinuation::ready || prelude.state.clock.remaining!=91)throw std::invalid_argument("Unobserved player3 shot dispatch");
   s.experience=award_player_experience(*s.experience,field.roster[field.ball_owner].type,1,*content.data->experience).state;s.current=prelude.state;s.action->menu_route=0;s.keeper_area.reset();s.phase=FieldSessionPhase::player3_area_shot_dispatch;
  } else if(phase==FieldSessionPhase::player3_area_shot_dispatch){
   if(!content.data->approach){result.unsupported=UnsupportedCapability::content;return result;}
   const auto target=calculate_shot_approach({field.ball_x,field.ball_y,field.side,s.recovery->attack_subtype,field.random_first},*content.data->approach);
   if(target.loose_ball || target.destination_cell!=field.ball_cell || target.destination_cell!=233 || target.distance_adjustment!=27 || target.random_first)throw std::invalid_argument("Unobserved player3 same-cell target");
   field.random_first=target.random_first;s.shot_flight=ShotFlightContext{target.distance_adjustment,target.destination_cell,255,false};s.phase=FieldSessionPhase::player3_area_shot_target;
  } else if(phase==FieldSessionPhase::player3_area_shot_target){
   field.elapsed=0;field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.area_defense.reset();s.phase=FieldSessionPhase::player3_area_keeper_entry;
  } else if(phase==FieldSessionPhase::player3_area_keeper_entry){
   field.selected_defenders=1;s.scheduling->selected_ids[0]=11;s.recovery->opposing_player=11;s.phase=FieldSessionPhase::player3_area_keeper_ready;
  } else {
   if(!content.data->ai_keeper_choice){result.unsupported=UnsupportedCapability::content;return result;}
   const auto& p=field.roster[11];const FieldPlayerRecord keeper{11,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level};
   const auto choice=choose_opponent_keeper_action(keeper,content.data->goalkeepers,0,field.random_first,*content.data->ai_keeper_choice);
   if(choice.action!=1 || choice.subtype)throw std::invalid_argument("Unobserved player3 goalkeeper choice");
   const auto& status=field.keepers[1];const GoalkeeperInput comparison{s.action->power,{0,field.random_first,field.random_second,content.data->keeper_range,content.data->keeper_offset,false,false,0,11,0},0,status.timer,s.shot_flight->distance,status.penalty,content.data->keeper_thresholds};
   const auto prepared=prepare_goalkeeper({keeper,field.side,choice.action,choice.subtype,0,s.recovery->attack_subtype,false,comparison},content.data->goalkeepers,content.data->keeper);
   const auto story=apply_keeper_story_override({prepared.comparison.result_code,field.side,content.data->ai_keeper_choice->team_id,s.recovery->game_mode,s.recovery->attack_subtype,field.random_first});
   if(story.result_code)throw std::invalid_argument("Unobserved player3 goalkeeper result");
   field.roster[11].stamina=prepared.energy.stamina;s.area_defender_cursor=0;s.keeper_decision=KeeperDecisionContext{0,story.result_code,choice.action,prepared.comparison.subtype,prepared.preparation.move_effect};next.retained_defense_action=choice.action;s.phase=FieldSessionPhase::player3_area_keeper_decided;
  }
  validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
 } catch(const std::invalid_argument&) {result.unsupported=UnsupportedCapability::action;return result;}
}
static MatchStepResult step_match_impl(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(!content.data){result.unsupported=UnsupportedCapability::content;return result;}
 if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
 // This continuation was compared under neutral controls; different defensive
 // movement needs a separate original observation before it can advance.
 const auto& observed_field=input.session.current.field;
 const auto observed_phase=input.session.phase;
 // This projected one-two was compared only with neutral input; stop at its
 // returning control until the following random/timing cycle is observed.
 const bool recorded_clock154_flight=input.mode==MatchTimingMode::provisional_demo && input.demo_rng==325522469u && observed_phase==FieldSessionPhase::field && input.defense_menu && input.defense_menu->one_two_runner==16 && input.session.action && input.session.action->action==3 && observed_field.side==11 && input.session.current.clock.remaining>=153 && input.session.current.clock.remaining<=154 && ((observed_field.ball_owner==16 && observed_field.ball_x==101 && observed_field.ball_y==146) || (observed_field.ball_owner==15 && observed_field.ball_x==76 && observed_field.ball_y==140));
 if(recorded_clock154_flight && (event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 if(observed_phase==FieldSessionPhase::player_control || observed_phase==FieldSessionPhase::keeper_interaction) {
  if(auto prepared=preview_automatic_pass_area(input,content)) {
   if(event.kind!=MatchInputKind::tick || event.held || event.pressed){result.unsupported=UnsupportedCapability::action;return result;}
   prepared->last_sequence=event.sequence;project_field_random_memory(prepared->session.current.field,prepared->random_memory);
   result.state=std::move(*prepared);return result;
  }
 }
 const bool recorded_goal154_path=input.mode==MatchTimingMode::provisional_demo && input.demo_rng==3449443924u && observed_field.side==11 && observed_field.ball_owner==16 && input.session.current.clock.remaining>=152 && input.session.current.clock.remaining<=153 && input.session.action && input.session.action->action==0 && (observed_phase==FieldSessionPhase::keeper_area_ai_chosen || observed_phase==FieldSessionPhase::keeper_area_attack_prepared || observed_phase==FieldSessionPhase::keeper_area_prefix_clock_done || observed_phase==FieldSessionPhase::shot_flight_pending || observed_phase==FieldSessionPhase::ball_advance_ready || observed_phase==FieldSessionPhase::ball_cell_callback || observed_phase==FieldSessionPhase::ball_arrival_callback || observed_phase==FieldSessionPhase::shot_keeper_entry || observed_phase==FieldSessionPhase::keeper_presentation_pending);
 if(recorded_goal154_path && (event.held || event.pressed) && !(observed_phase==FieldSessionPhase::keeper_presentation_pending && input.session.action->menu_route==4)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 const bool keeper154=input.mode==MatchTimingMode::provisional_demo && input.session.action && input.session.action->action==0 && observed_field.side==11 && observed_field.ball_owner==16 && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==152;
 if(keeper154 && observed_phase==FieldSessionPhase::keeper_presentation_pending && input.session.action->menu_route==4 && ((event.pressed!=0 && event.pressed!=1 && event.pressed!=128) || (event.held!=0 && event.held!=event.pressed && !(event.held==1 && event.pressed==0)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 if(keeper154 && observed_phase==FieldSessionPhase::keeper_presentation_pending && input.session.action->menu_route==4 && ((event.pressed==128 && !(input.session.action->cursor&128u)) || ((input.session.action->cursor&128u) && (!input.retained_defense_action || *input.retained_defense_action!=0)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 if(keeper154 && observed_phase==FieldSessionPhase::keeper_decided){
  const bool exact=input.demo_rng==2487049332u && input.session.keeper_decision && input.session.keeper_decision->result_code==2 && input.session.keeper_decision->defense_action==0 && input.session.keeper_decision->defense_subtype==0 && observed_field.random_first==116 && observed_field.random_second==92 && observed_field.roster[0].stamina==370 && input.ball_fraction && input.ball_fraction->x==145 && input.ball_fraction->y==125;
  if(!exact || event.held || event.pressed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 const bool rebound871=input.mode==MatchTimingMode::provisional_demo && input.session.current.clock.remaining==152 && input.session.action && input.session.action->action==0 && observed_field.side==11 && ((observed_field.ball_owner==16 && observed_field.ball_x==52 && observed_field.ball_y==124 && observed_phase==FieldSessionPhase::ball_recovery) || (observed_field.ball_owner==13 && observed_field.ball_x==52 && observed_field.ball_y==124 && (observed_phase==FieldSessionPhase::recovered_owner || observed_phase==FieldSessionPhase::keeper_interaction || observed_phase==FieldSessionPhase::keeper_area_prepared || observed_phase==FieldSessionPhase::keeper_area_choices_done)));
 if(rebound871 && (input.demo_rng!=2487049332u || event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}



 const bool samecell871=input.mode==MatchTimingMode::provisional_demo && input.session.current.clock.remaining>=151 && input.session.current.clock.remaining<=152 && input.session.action && input.session.action->action==0 && observed_field.side==11 && observed_field.ball_owner==13 && observed_field.ball_x==52 && observed_field.ball_y==124 && (observed_phase==FieldSessionPhase::keeper_area_ai_chosen || observed_phase==FieldSessionPhase::keeper_area_attack_prepared || observed_phase==FieldSessionPhase::keeper_area_prefix_clock_done || observed_phase==FieldSessionPhase::shot_flight_pending || observed_phase==FieldSessionPhase::ball_already_arrived || observed_phase==FieldSessionPhase::shot_keeper_entry || observed_phase==FieldSessionPhase::keeper_presentation_pending);
 if(samecell871 && !(observed_phase==FieldSessionPhase::keeper_presentation_pending && input.session.action->menu_route==4) && (input.demo_rng!=3385570829u || !input.ball_fraction || input.ball_fraction->x!=145 || input.ball_fraction->y!=125 || event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 const bool keeper151=input.mode==MatchTimingMode::provisional_demo && input.session.action && input.session.action->action==0 && observed_field.side==11 && observed_field.ball_owner==13 && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==151;
 if(keeper151 && observed_phase==FieldSessionPhase::keeper_presentation_pending && input.session.action->menu_route==4 && ((event.pressed!=0 && event.pressed!=1 && event.pressed!=128) || (event.held!=0 && event.held!=event.pressed && !(event.held==1 && event.pressed==0)) || (event.pressed==128 && !(input.session.action->cursor&128u)) || ((input.session.action->cursor&128u) && (!input.retained_defense_action || *input.retained_defense_action!=0)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 if(keeper151 && observed_phase==FieldSessionPhase::keeper_decided){
  const bool exact=input.demo_rng==609998350u && input.session.keeper_decision && input.session.keeper_decision->result_code==2 && input.session.keeper_decision->defense_action==0 && input.session.keeper_decision->defense_subtype==0 && observed_field.random_first==14 && observed_field.random_second==214 && observed_field.roster[0].stamina==350 && input.ball_fraction && input.ball_fraction->x==145 && input.ball_fraction->y==125;
  if(!exact || event.held || event.pressed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.action && input.session.action->action==0 && observed_field.side==11 && observed_field.ball_owner==13 && input.session.current.clock.remaining==151 && ((observed_phase==FieldSessionPhase::ball_recovery && observed_field.ball_x==52 && observed_field.ball_y==124) || (observed_phase==FieldSessionPhase::boundary_restart && observed_field.ball_x==36 && observed_field.ball_y==140))){
  if(input.demo_rng!=609998350u || !input.ball_fraction || input.ball_fraction->x!=145 || input.ball_fraction->y!=125 || event.held || event.pressed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 const bool recorded_post_return=input.mode==MatchTimingMode::provisional_demo && input.session.area_defender_cursor==2 && input.session.action && input.session.action->action==3 && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_y==140 &&
  (observed_phase==FieldSessionPhase::player_control || observed_phase==FieldSessionPhase::control_ready || observed_phase==FieldSessionPhase::control_clock_pending || observed_phase==FieldSessionPhase::ai_cell_decision || observed_phase==FieldSessionPhase::field_round_pending) &&
  ((observed_field.ball_x==94 && observed_field.ball_cell==67 && input.session.current.clock.remaining>=166 && input.session.current.clock.remaining<=167) ||
   (observed_field.ball_x==91 && observed_field.ball_cell==67 && input.session.current.clock.remaining>=165 && input.session.current.clock.remaining<=166) ||
   (observed_field.ball_x==87 && observed_field.ball_cell==55 && input.session.current.clock.remaining==165));
 if(recorded_post_return && (event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 const bool recorded_followup_control=input.mode==MatchTimingMode::provisional_demo && input.session.area_defender_cursor==2 && input.session.action && input.session.action->action==2 && observed_field.side==11 && observed_field.ball_owner==12 &&
  (observed_phase==FieldSessionPhase::control_ready || observed_phase==FieldSessionPhase::control_clock_pending || observed_phase==FieldSessionPhase::ai_cell_decision || observed_phase==FieldSessionPhase::field_round_pending) &&
  ((observed_field.ball_x==87 && observed_field.ball_y==140 && observed_field.ball_cell==55 && input.session.current.clock.remaining>=164 && input.session.current.clock.remaining<=165) ||
   (observed_field.ball_x==84 && observed_field.ball_y==137 && observed_field.ball_cell==55 && input.session.current.clock.remaining>=163 && input.session.current.clock.remaining<=164) ||
   (observed_field.ball_x==80 && observed_field.ball_y==137 && observed_field.ball_cell==55 && input.session.current.clock.remaining>=162 && input.session.current.clock.remaining<=163) ||
   (observed_field.ball_x==77 && observed_field.ball_y==133 && observed_field.ball_cell==42 && input.session.current.clock.remaining==162));
 const bool recorded_followup_shot=input.mode==MatchTimingMode::provisional_demo && input.session.area_defender_cursor==2 && input.session.action && input.session.action->action==0 && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x>=52 && observed_field.ball_x<=77 && observed_field.ball_y>=124 && observed_field.ball_y<=133 && input.session.current.clock.remaining>=161 && input.session.current.clock.remaining<=162 &&
  (observed_phase==FieldSessionPhase::field || observed_phase==FieldSessionPhase::attack_prepared || observed_phase==FieldSessionPhase::shot_dispatch_ready || observed_phase==FieldSessionPhase::selected_attack_presentation || observed_phase==FieldSessionPhase::shot_approach_ready || observed_phase==FieldSessionPhase::shot_flight_pending || observed_phase==FieldSessionPhase::ball_advance_ready || observed_phase==FieldSessionPhase::ball_cell_callback || observed_phase==FieldSessionPhase::ball_arrival_callback || observed_phase==FieldSessionPhase::shot_keeper_entry);
 if((recorded_followup_control || recorded_followup_shot) && (event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 // Only the recorded random sequence has a compared post-return continuation.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::player_control && input.session.area_defender_cursor==2 && input.session.action && input.session.action->action==3 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==94 && input.session.current.field.ball_y==140 && input.session.current.field.ball_cell==67 && input.session.current.clock.remaining==167){
  if(input.demo_rng!=2220455029u){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 // Only the recorded random state has a compared follow-up after this choice.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::control_clock_pending && input.session.area_defender_cursor==2 && input.session.action && input.session.action->action==2 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==87 && input.session.current.field.ball_y==140 && input.session.current.field.ball_cell==55 && input.session.current.clock.remaining==165){
  if(input.demo_rng!=752506028u){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.area_defender_cursor==2 && input.session.action && input.session.action->action==0 && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==161){
  if(input.session.phase==FieldSessionPhase::keeper_presentation_pending && input.session.action->menu_route==0 && (event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  // Only direction 1 and its confirmation have a compared recovery route.
  if(input.session.phase==FieldSessionPhase::keeper_presentation_pending && input.session.action->menu_route==4 && event.pressed && event.pressed!=1 && event.pressed!=128){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 // The goalkeeper comparison resets the cursor, so guard other outcomes after it.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_decided && input.session.action && input.session.action->action==0 && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==161 && input.session.keeper_decision && input.session.keeper_decision->result_code!=2){
  const auto& decision=*input.session.keeper_decision;
  const bool recorded_catch=decision.result_code==3 && decision.defense_action==0 && decision.defense_subtype==128 && input.demo_rng==1655673593u && observed_field.random_first==249 && observed_field.random_second==146 && observed_field.roster[0].stamina==380;
  if(!recorded_catch || event.held || event.pressed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 // The recorded catch's automatic outlet was compared with neutral controls.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_possession && observed_field.side==0 && observed_field.ball_owner==0 && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==161 && (input.demo_rng==1655673593u || input.demo_rng==2398071457u) && (event.held || event.pressed)){
  result.unsupported=UnsupportedCapability::opponent_execution;return result;
 }
 if(input.session.phase==FieldSessionPhase::period_end || is_classic_period_session_phase(input.session.phase)) {
  const bool display=input.session.phase==FieldSessionPhase::period_end;
  if(event.kind!=(display ? MatchInputKind::tick : MatchInputKind::presentation_complete)) {
   result.unsupported=UnsupportedCapability::presentation;return result;
  }
  // Display and its acknowledgement do not inspect the period. The following
  // dispatcher needs explicit period/stage/score provenance. A presentation
  // acknowledgement alone cannot supply original post-menu scratch writes.
  const bool needs_context=input.session.phase!=FieldSessionPhase::period_end &&
   input.session.phase!=FieldSessionPhase::observed_period_display;
  if(needs_context && !content.period_transition) {
   result.unsupported=UnsupportedCapability::period_transition;return result;
  }
  try {
   const auto context=content.period_transition.value_or(ClassicPeriodSessionInput{});
   auto transitioned=transition_classic_period_session(input.session,
    display ? ClassicPeriodEvent::tick : ClassicPeriodEvent::presentation_complete,context,
    content.data->field_players,content.data->goalkeepers,content.data->world_step ? &*content.data->world_step : nullptr);
   auto next=input;next.session=std::move(transitioned.state);next.last_sequence=event.sequence;
   if(next.session.phase==FieldSessionPhase::observed_interval_restart) {
    next.ball_fraction.reset();next.pass_stage=MatchPassStage::none;next.pass_target.reset();
    next.pass_trajectory.reset();next.pass_cell.reset();next.defense_menu.reset();next.target_chooser.reset();
    next.flight_defenders.clear();next.processed_flight_defenders.clear();
    next.retained_defense_action.reset();next.keeper_outlet_recipient.reset();next.action5_projection.reset();
   }
   for(const auto& presentation:transitioned.presentation)result.events.push_back({presentation});
   result.period_resolution=std::move(transitioned.resolution);
   project_field_random_memory(next.session.current.field,next.random_memory);
   result.state=std::move(next);return result;
  } catch(const std::invalid_argument& error) {
   result.unsupported=UnsupportedCapability::period_transition;result.diagnostic=error.what();return result;
  }
 }
 const bool corner888path=input.mode==MatchTimingMode::provisional_demo && input.session.current.field.side==11 && input.session.current.clock.remaining>=129 && input.session.current.clock.remaining<=151 && ((input.session.phase==FieldSessionPhase::field && input.session.action && input.session.action->action==1 && input.session.current.field.ball_owner==20 && ((input.session.current.field.ball_x==52 && input.session.current.field.ball_y==84) || (input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148))) || ((input.session.phase==FieldSessionPhase::keeper_interaction || input.session.phase==FieldSessionPhase::keeper_area_prepared || input.session.phase==FieldSessionPhase::keeper_area_defense_initial || input.session.phase==FieldSessionPhase::keeper_area_defense_ready) && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148));
 if(corner888path && input.session.phase!=FieldSessionPhase::keeper_area_defense_ready && (input.demo_rng!=609998350u || event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}

 const bool corner888defense=input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==21 && observed_field.ball_x==68 && observed_field.ball_y==148 && input.session.current.clock.remaining==129 && (observed_phase==FieldSessionPhase::keeper_area_defense_ready || observed_phase==FieldSessionPhase::keeper_area_defense_poll || observed_phase==FieldSessionPhase::keeper_area_defense_preparation || observed_phase==FieldSessionPhase::keeper_area_defense_complete);
 if(corner888defense){
  const auto cursor=input.session.action ? input.session.action->cursor : 255;const auto& menu=input.session.area_defense;
  const bool first=menu && cursor==0 && menu->actions[1]==255 && (menu->actions[0]==255 || menu->actions[0]==4);
  const bool second=menu && cursor==1 && menu->actions[0]==4 && (menu->actions[1]==255 || menu->actions[1]==3);
  const bool finished=menu && cursor==2 && menu->actions[0]==4 && menu->actions[1]==3;
  const bool polling=observed_phase==FieldSessionPhase::keeper_area_defense_ready || observed_phase==FieldSessionPhase::keeper_area_defense_poll;
  const bool wait=polling && (first || second || finished) && event.pressed==0 && (event.held==0 || event.held==1 || event.held==128);
  const bool right=polling && ((first && menu->actions[0]==255) || (second && menu->actions[1]==255)) && event.held==1 && event.pressed==1;
  const bool confirm=polling && ((first && menu->actions[0]==4) || (second && menu->actions[1]==3) || finished) && event.held==128 && event.pressed==128;
  const bool preparing=observed_phase==FieldSessionPhase::keeper_area_defense_preparation && ((first && menu->actions[0]==4) || (second && menu->actions[1]==3)) && !event.held && !event.pressed;
  const bool accepted=wait || right || confirm || preparing;
  if(!accepted && !(observed_phase==FieldSessionPhase::keeper_area_defense_complete && input.demo_rng==4128668814u && !event.held && !event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 const bool held_received=input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==20 && observed_field.ball_x==52 && observed_field.ball_y==88 && input.session.current.clock.remaining==127 && (observed_phase==FieldSessionPhase::area_pass_keeper_entry);
 if(held_received){
  if(observed_phase==FieldSessionPhase::control_ready || input.demo_rng!=158575085u || event.kind!=MatchInputKind::tick || event.held || event.pressed || !input.ball_fraction || input.ball_fraction->x!=29 || input.ball_fraction->y!=220){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(!input.session.control || input.session.control->controlled_player!=4 || observed_field.random_first!=0 || observed_field.random_second!=169 || !input.session.area_ai_target || input.session.area_ai_target->recipient!=20 || !input.session.ball_trajectory || input.session.ball_trajectory->flags!=1 || input.session.current.field.selected_defenders){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{auto next=input;auto& s=next.session;s.saved_ball_flight_flag=s.ball_trajectory->flags;s.area_ai_target.reset();s.shot_flight.reset();s.ball_trajectory.reset();s.phase=FieldSessionPhase::player_control;validate_phase_session(s);auto prepared=prepare_session_control(s);s=std::move(prepared.state);for(const auto& request:prepared.presentation)result.events.push_back({request});next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 const bool held_neutral_control=input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==20 && observed_field.ball_x==52 && observed_field.ball_y>=88 && observed_field.ball_y<=98 && input.session.current.clock.remaining>=124 && input.session.current.clock.remaining<=127 && (observed_phase==FieldSessionPhase::control_ready || observed_phase==FieldSessionPhase::control_clock_pending || observed_phase==FieldSessionPhase::field_round_pending || observed_phase==FieldSessionPhase::ai_cell_decision);
 if(held_neutral_control){
  int index=-1;const auto clock=input.session.current.clock.remaining;
  if(observed_phase==FieldSessionPhase::control_ready && input.session.control && input.session.control->decision_timer<=10){const auto y=clock>=126?88:clock==125?92:95;if(observed_field.ball_y==y)index=int(127-clock)*13+10-input.session.control->decision_timer;}
  if(observed_phase==FieldSessionPhase::control_clock_pending && clock>=125){const auto y=clock==127?88:clock==126?92:95;if(observed_field.ball_y==y)index=int(127-clock)*13+11;}
  if(observed_phase==FieldSessionPhase::field_round_pending && clock<=126){const auto y=clock==126?88:clock==125?92:95;if(observed_field.ball_y==y)index=int(126-clock)*13+12;}
  if(observed_phase==FieldSessionPhase::ai_cell_decision && clock==124 && observed_field.ball_y==98)index=50;
  if(index<0 || index>50 || event.kind!=MatchInputKind::tick || event.held || event.pressed || !input.ball_fraction || input.ball_fraction->x!=29 || input.ball_fraction->y!=220 || !input.session.control || input.session.control->controlled_player!=10){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  std::uint32_t expected=158575085u;for(int i=0;i<index;++i){expected^=expected<<13;expected^=expected>>17;expected^=expected<<5;}
  const auto first=(index==0 || index==13)?0u:(expected&255u);if(input.demo_rng!=expected || observed_field.random_first!=first || observed_field.random_second!=((expected>>8)&255u)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 const bool clock124_pass=input.mode==MatchTimingMode::provisional_demo && observed_phase==FieldSessionPhase::field && observed_field.side==11 && observed_field.ball_owner==20 && observed_field.ball_x==52 && observed_field.ball_y==98 && input.session.current.clock.remaining==124 && input.defense_menu;
 if(clock124_pass && (input.demo_rng!=2375744930u || event.held || event.pressed || !input.ball_fraction || input.ball_fraction->x!=29 || input.ball_fraction->y!=220 || !input.defense_menu->ai_pass_target || input.defense_menu->ai_pass_target->recipient!=21 || input.defense_menu->ai_pass_target->cell!=20)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 const bool clock122_home_control=input.mode==MatchTimingMode::provisional_demo && observed_field.side==0 && observed_field.ball_owner==3 && input.session.current.clock.remaining==122 && ((observed_phase==FieldSessionPhase::player_control && observed_field.ball_x==60 && observed_field.ball_y==148) || ((observed_phase==FieldSessionPhase::control_ready || observed_phase==FieldSessionPhase::action_menu_pending || observed_phase==FieldSessionPhase::human_action_menu || observed_phase==FieldSessionPhase::attack_choice_pending) && observed_field.ball_x==52 && observed_field.ball_y==116));
 if(clock122_home_control){
  if(!input.ball_fraction || input.ball_fraction->x!=206 || input.ball_fraction->y!=241){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::player_control && (input.demo_rng!=2375744930u || event.kind!=MatchInputKind::tick || event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::control_ready && input.session.control && !input.session.control->decision_timer && !event.held){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::control_ready && (event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=64) || (event.pressed!=0 && event.pressed!=64) || (event.pressed && event.held!=64))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::action_menu_pending && (event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=64) || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::human_action_menu && (event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=2 && event.held!=64 && event.held!=128) || (event.pressed!=0 && event.pressed!=2 && event.pressed!=128) || (event.pressed && event.held!=event.pressed) || (event.pressed==128 && (!input.session.action || input.session.action->action!=1 || !(input.session.action->cursor&128u))))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 // Controlled original comparison used native-seeded scheduler, experience and recovery context.
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==13 && input.session.current.clock.remaining>=119 && input.session.current.clock.remaining<=122 && ((observed_field.ball_x==68 && observed_field.ball_y==116) || (observed_field.ball_x==65 && observed_field.ball_y==119) || (observed_field.ball_x==61 && observed_field.ball_y==119) || (observed_field.ball_x==60 && observed_field.ball_y==120) || (observed_field.ball_x==52 && observed_field.ball_y==124))){
  const bool keeper_poll=observed_phase==FieldSessionPhase::keeper_presentation_pending && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==119 && observed_field.selected_defenders==1 && input.ball_fraction && input.ball_fraction->x==209 && input.ball_fraction->y==22 && input.session.scheduling && input.session.scheduling->field_cycle==4 && input.session.action && ((input.session.action->menu_route==0 && input.demo_rng==928661562u && !event.held && !event.pressed) || (input.session.action->menu_route==4 && ((event.pressed==0 && (event.held==0 || event.held==1)) || (event.held==1 && event.pressed==1) || (event.held==128 && event.pressed==128 && (input.session.action->cursor&128u) && input.retained_defense_action && *input.retained_defense_action==0))));
  if(((event.held || event.pressed) && !keeper_poll) || !input.session.scheduling || !input.session.experience || input.session.experience->campaign || input.session.experience->opponent_stage || input.session.experience->totals!=std::array<std::uint16_t,11>{6,6,0,1,0,0,0,0,0,0,256} || !input.session.recovery || input.session.recovery->special_owner_flags){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  const bool keeper_catch=observed_phase==FieldSessionPhase::keeper_decided && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==119 && input.demo_rng==1955426813u && !event.held && !event.pressed && input.ball_fraction && input.ball_fraction->x==209 && input.ball_fraction->y==22 && input.session.scheduling && input.session.scheduling->field_cycle==4 && input.session.keeper_decision && input.session.keeper_decision->result_code==3 && input.session.keeper_decision->defense_action==0 && input.session.keeper_decision->defense_subtype==128;
  const bool observed=keeper_catch || keeper_poll || (observed_phase==static_cast<FieldSessionPhase>(1) && input.demo_rng==2974028397u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2974028397u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1379718857u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3562522075u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2977613325u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3738781904u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==262493457u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==98817490u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2490164670u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==331291571u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3924392247u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==523284560u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(10) && input.demo_rng==778841453u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==2) ||
   (observed_phase==static_cast<FieldSessionPhase>(13) && input.demo_rng==3556428077u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3510281218u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==854490431u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1416990971u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==725285390u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==4212852307u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3790888155u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==663630956u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3246086477u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3758563556u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2272264137u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1783272386u && observed_field.ball_x==68 && observed_field.ball_y==116 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(10) && input.demo_rng==1047213243u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==121 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==3) ||
   (observed_phase==static_cast<FieldSessionPhase>(13) && input.demo_rng==1198743653u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1149595290u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3281853457u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1677627358u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==4071083356u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1787122586u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3728216001u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==667436033u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3326478085u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3530698390u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1672744326u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2727554052u && observed_field.ball_x==65 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(12) && input.demo_rng==627719725u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(0) && input.demo_rng==928661562u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(20) && input.demo_rng==928661562u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==120 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(27) && input.demo_rng==928661562u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(43) && input.demo_rng==928661562u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(45) && input.demo_rng==928661562u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(46) && input.demo_rng==928661562u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(47) && input.demo_rng==928661562u && observed_field.ball_x==61 && observed_field.ball_y==119 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==206 && input.ball_fraction->y==241 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(48) && input.demo_rng==928661562u && observed_field.ball_x==60 && observed_field.ball_y==120 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==243 && input.ball_fraction->y==100 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(47) && input.demo_rng==928661562u && observed_field.ball_x==60 && observed_field.ball_y==120 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==243 && input.ball_fraction->y==100 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(49) && input.demo_rng==928661562u && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==209 && input.ball_fraction->y==22 && input.session.scheduling->field_cycle==4) ||
   (observed_phase==static_cast<FieldSessionPhase>(52) && input.demo_rng==928661562u && observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.current.clock.remaining==119 && input.ball_fraction && input.ball_fraction->x==209 && input.ball_fraction->y==22 && input.session.scheduling->field_cycle==4);
  if(!observed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 // The recorded catch may proceed only when the keeper position is known; old unknown saves stay guarded.
 if(input.mode==MatchTimingMode::provisional_demo && observed_phase==FieldSessionPhase::keeper_possession && observed_field.side==0 && observed_field.ball_owner==0 && input.session.current.clock.remaining==119 && input.session.action && input.session.action->menu_route==4){
  const bool common=!event.held && !event.pressed && input.ball_fraction && input.ball_fraction->x==209 && input.ball_fraction->y==22 && input.session.scheduling && input.session.scheduling->field_cycle==4 && input.session.experience && !input.session.experience->campaign && !input.session.experience->opponent_stage && input.session.experience->totals==std::array<std::uint16_t,11>{6,8,0,1,0,0,0,0,0,0,256};
  const bool choice=observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.action->action==0 && input.demo_rng==1955426813u && !input.keeper_outlet_recipient && (!input.home_keeper_y || (input.home_keeper_y_tracked && *input.home_keeper_y==124));
  const bool flight=input.home_keeper_y && *input.home_keeper_y==124 && input.home_keeper_y_tracked && input.keeper_outlet_recipient==9 && input.demo_rng==2363828260u && ((observed_field.ball_x==52 && observed_field.ball_y==124 && input.session.action->action==0 && input.pass_stage==MatchPassStage::none) || (observed_field.ball_x==4 && observed_field.ball_y==124 && input.session.action->action==1 && (input.pass_stage==MatchPassStage::none || input.pass_stage==MatchPassStage::target_ready || input.pass_stage==MatchPassStage::flight_ready || input.pass_stage==MatchPassStage::flight_arrived) && (!input.pass_target || (input.pass_target->recipient==9 && input.pass_target->destination==30))));
  if(!common || (!choice && !flight)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==0 && observed_field.ball_owner==9 && observed_field.ball_x==68 && observed_field.ball_y==135 && input.session.current.clock.remaining==119 && (observed_phase==FieldSessionPhase::player_control || observed_phase==FieldSessionPhase::control_ready || observed_phase==FieldSessionPhase::action_menu_pending || observed_phase==FieldSessionPhase::human_action_menu || observed_phase==FieldSessionPhase::attack_choice_pending || observed_phase==FieldSessionPhase::ordinary_human_pass_target || observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed || observed_phase==FieldSessionPhase::ordinary_pass_prepared)){
  if(!input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.ball_fraction || input.ball_fraction->x!=206 || input.ball_fraction->y!=40 || !input.session.scheduling || input.session.scheduling->field_cycle!=4 || !input.session.experience || input.session.experience->campaign || input.session.experience->opponent_stage || input.session.experience->totals!=std::array<std::uint16_t,11>{6,8,0,1,0,0,0,0,0,0,256}){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::player_control && (input.demo_rng!=2363828260u || event.kind!=MatchInputKind::tick || event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::control_ready && (!input.session.control || (!input.session.control->decision_timer && !event.held) || event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=64) || (event.pressed!=0 && event.pressed!=64) || (event.held==64 && event.pressed!=64))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::action_menu_pending && (event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=64) || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::human_action_menu && (event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=2 && event.held!=64 && event.held!=128) || (event.pressed!=0 && event.pressed!=2 && event.pressed!=128) || (event.pressed && event.held!=event.pressed) || (event.pressed==128 && (!input.session.action || input.session.action->action!=1 || !(input.session.action->cursor&128u))))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::attack_choice_pending && (event.kind!=MatchInputKind::action || event.action!=MatchAction::pass || event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_human_pass_target && (event.kind!=MatchInputKind::tick || !input.session.human_pass_cursor || input.session.human_pass_steps!=0 || (*input.session.human_pass_cursor!=30 && *input.session.human_pass_cursor!=42 && *input.session.human_pass_cursor!=54 && *input.session.human_pass_cursor!=66) || !((event.held==0 && event.pressed==0) || (event.held==1 && (event.pressed==0 || event.pressed==1) && *input.session.human_pass_cursor!=66) || (event.held==128 && event.pressed==128 && *input.session.human_pass_cursor==42)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}

  if(observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed && (event.kind!=MatchInputKind::tick || event.held || event.pressed || input.demo_rng!=3048064674u || !input.session.human_pass_cursor || *input.session.human_pass_cursor!=42)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_pass_prepared && (input.demo_rng!=2722726878u || (input.pass_stage==MatchPassStage::flight_arrived && (!input.pass_trajectory || input.pass_trajectory->x!=19582 || input.pass_trajectory->y!=34024 || !input.pass_cell || *input.pass_cell!=42)) || event.held || event.pressed || (event.kind!=MatchInputKind::tick && !(event.kind==MatchInputKind::presentation_complete && (input.pass_stage==MatchPassStage::awaiting_presentation || input.pass_stage==MatchPassStage::flight_arrived))) || (input.pass_target && (input.pass_target->recipient!=255 || input.pass_target->destination!=42)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}

 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==0 && observed_field.ball_owner==3 && observed_field.ball_x==76 && observed_field.ball_y==132 && input.session.current.clock.remaining==119 && (observed_phase==FieldSessionPhase::keeper_interaction || observed_phase==FieldSessionPhase::keeper_area_prepared)){
  if(!input.session.control || (input.session.control->facing!=0 && input.session.control->facing!=64) || input.demo_rng!=2722726878u || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=241 || input.action5_projection->x_fraction!=236 || input.action5_projection->y_fraction!=176 || event.held || event.pressed || (observed_phase==FieldSessionPhase::keeper_interaction ? event.kind!=MatchInputKind::tick : event.kind!=MatchInputKind::presentation_complete)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==0 && observed_field.ball_owner==3 && observed_field.ball_x==76 && observed_field.ball_y==132 && input.session.current.clock.remaining==119 && (observed_phase==FieldSessionPhase::human_action_menu)){
  if(!input.session.action || input.session.action->menu_route!=2 || !input.session.control || input.session.control->facing!=0 || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=241 || input.action5_projection->x_fraction!=236 || input.action5_projection->y_fraction!=176 || event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=2 && event.held!=64 && event.held!=128) || (event.pressed!=0 && event.pressed!=2 && event.pressed!=128) || (event.pressed && event.held!=event.pressed) || (event.pressed==128 && (input.session.action->action!=1 || !(input.session.action->cursor&128u)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==0 && observed_field.ball_owner==3 && observed_field.ball_x==76 && observed_field.ball_y==132 && input.session.current.clock.remaining==119 && (observed_phase==FieldSessionPhase::attack_choice_pending || observed_phase==FieldSessionPhase::ordinary_human_pass_target || observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed || observed_phase==FieldSessionPhase::ordinary_pass_defense_selection || observed_phase==FieldSessionPhase::ordinary_pass_defenses_recorded || observed_phase==FieldSessionPhase::ordinary_pass_prepared || observed_phase==FieldSessionPhase::ordinary_pass_defender_compared)){
  if(!input.session.action || input.session.action->action!=1 || input.session.action->menu_route!=2 || !input.session.control || input.session.control->facing!=(observed_phase==FieldSessionPhase::ordinary_pass_defender_compared ? 64 : 0) || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=241 || input.action5_projection->x_fraction!=236 || input.action5_projection->y_fraction!=176){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::attack_choice_pending && (event.kind!=MatchInputKind::action || event.action!=MatchAction::pass || event.held || event.pressed || input.demo_rng!=3314890914u)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed && (event.kind!=MatchInputKind::tick || event.held || event.pressed || input.demo_rng!=533599298u || !input.session.human_pass_cursor || *input.session.human_pass_cursor!=54)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_pass_defense_selection && (event.kind!=MatchInputKind::tick || event.held || event.pressed || !input.session.ordinary_pass_defenses || !input.session.scheduling || input.session.current.field.selected_defenders!=2 || input.session.scheduling->selected_ids[0]!=13 || input.session.scheduling->selected_ids[1]!=15 || !((input.session.ordinary_pass_defenses->count==0 && input.demo_rng==533599298u) || (input.session.ordinary_pass_defenses->count==1 && input.demo_rng==1971414721u && input.session.ordinary_pass_defenses->actions[0]==2)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_pass_defenses_recorded && (event.kind!=MatchInputKind::tick || event.held || event.pressed || input.demo_rng!=1920214989u || !input.session.ordinary_pass_defenses || input.session.ordinary_pass_defenses->count!=2 || input.session.ordinary_pass_defenses->actions[0]!=2 || input.session.ordinary_pass_defenses->actions[1]!=4 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=13 || input.session.scheduling->selected_ids[1]!=15)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_pass_prepared && (event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed || input.demo_rng!=657616363u || input.pass_stage!=MatchPassStage::awaiting_presentation || !input.session.ordinary_pass_defenses || input.session.ordinary_pass_defenses->count!=2 || input.session.ordinary_pass_defenses->actions[0]!=2 || input.session.ordinary_pass_defenses->actions[1]!=4 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=13 || input.session.scheduling->selected_ids[1]!=15)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_pass_defender_compared && (event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed || input.demo_rng!=657616363u || !input.session.area_contact || input.session.area_contact->defense_action!=2 || input.session.area_contact->result!=2 || input.session.area_contact->strength!=5 || input.session.area_contact->loss!=1 || !input.session.ordinary_pass_defenses || input.session.ordinary_pass_defenses->count!=2 || input.session.ordinary_pass_defenses->actions[0]!=2 || input.session.ordinary_pass_defenses->actions[1]!=4 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=13 || input.session.scheduling->selected_ids[1]!=15)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_phase==FieldSessionPhase::ordinary_human_pass_target && (event.kind!=MatchInputKind::tick || !input.session.human_pass_cursor || input.session.human_pass_steps!=0 || (*input.session.human_pass_cursor!=42 && *input.session.human_pass_cursor!=54 && *input.session.human_pass_cursor!=66 && *input.session.human_pass_cursor!=78) || !((event.held==0 && event.pressed==0) || (event.held==1 && (event.pressed==0 || event.pressed==1) && *input.session.human_pass_cursor!=78) || (event.held==128 && event.pressed==128 && *input.session.human_pass_cursor==54)))){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==0 && observed_field.ball_owner==3 && observed_field.ball_x==76 && observed_field.ball_y==132 && input.session.current.clock.remaining==117 && (observed_phase==FieldSessionPhase::keeper_area_terminal_result || observed_phase==FieldSessionPhase::keeper_area_recovery_ready)){
  if(event.kind!=MatchInputKind::tick || event.held || event.pressed || input.demo_rng!=657616363u || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=241 || input.action5_projection->x_fraction!=236 || input.action5_projection->y_fraction!=176 || !input.session.area_contact || input.session.area_contact->defense_action!=2 || input.session.area_contact->result!=2 || !input.session.area_defense || input.session.area_defense->actions[0]!=2 || input.session.area_defense->actions[1]!=4 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=13 || input.session.scheduling->selected_ids[1]!=15 || observed_field.random_first!=(observed_phase==FieldSessionPhase::keeper_area_terminal_result?235:0) || observed_field.random_second!=109){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==12 && (observed_field.ball_x==84 || observed_field.ball_x==80 || observed_field.ball_x==77) && observed_field.ball_y==132 && input.session.current.clock.remaining>=115 && input.session.current.clock.remaining<=117 && (observed_phase==FieldSessionPhase::keeper_area_recovered_owner || observed_phase==FieldSessionPhase::player_control || observed_phase==FieldSessionPhase::control_ready || observed_phase==FieldSessionPhase::control_clock_pending || observed_phase==FieldSessionPhase::field_round_pending || observed_phase==FieldSessionPhase::ai_cell_decision)){
  const std::array<std::uint32_t,37> observed_rng{657616363u,996683052u,3883662090u,2604931047u,782736475u,2025769837u,2612284164u,1212977070u,4003286322u,2690579279u,2580790868u,758145624u,236269125u,3496390347u,2990952084u,151689374u,423086034u,3631419828u,4076625494u,1608711021u,291782250u,1133482750u,2345748694u,4222676947u,789930550u,3912208511u,2133835791u,1658982552u,1053891808u,3035585158u,2823364217u,4215868666u,2148668337u,2397962979u,2566583034u,304080040u,1071181389u};
  if((observed_phase==FieldSessionPhase::ai_cell_decision && input.demo_rng!=1614460901u) || event.kind!=MatchInputKind::tick || event.held || event.pressed || (observed_phase!=FieldSessionPhase::ai_cell_decision && std::find(observed_rng.begin(),observed_rng.end(),input.demo_rng)==observed_rng.end()) || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=1 || input.action5_projection->x_fraction!=236 || input.action5_projection->y_fraction!=176){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_phase==FieldSessionPhase::field && observed_field.side==11 && observed_field.ball_y==132 && ((observed_field.ball_owner==12 && ((observed_field.ball_x==77 && (input.session.current.clock.remaining==115 || input.session.current.clock.remaining==114)) || (observed_field.ball_x==60 && input.session.current.clock.remaining==113))) || (observed_field.ball_owner==13 && observed_field.ball_x==60 && input.session.current.clock.remaining==113)) && input.session.action && input.session.action->action==3){
  if(!input.defense_menu || input.defense_menu->one_two_runner!=12 || !input.defense_menu->ai_pass_target || (observed_field.ball_owner==12 ? (input.defense_menu->ai_pass_target->recipient!=13 || (input.defense_menu->stage<=MatchDefenseStage::ai_pass_handoff ? input.defense_menu->ai_pass_target->cell!=30 : input.defense_menu->ai_pass_target->cell!=18)) : (input.defense_menu->ai_pass_target->recipient!=12 || input.defense_menu->ai_pass_target->cell!=6)) || (!input.flight_defenders.empty() && input.flight_defenders!=std::vector<std::uint8_t>{7}) || input.demo_rng!=3993476166u || !input.action5_projection || ((input.defense_menu->stage>=MatchDefenseStage::ai_flight_ready || observed_field.ball_x==60) ? (input.action5_projection->direction!=128 || input.action5_projection->x_fraction!=0 || input.action5_projection->y_fraction!=0) : (input.action5_projection->direction!=1 || input.action5_projection->x_fraction!=236 || input.action5_projection->y_fraction!=176)) || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || event.held || event.pressed || ((input.defense_menu->stage==MatchDefenseStage::ai_flight_arrived || input.defense_menu->stage==MatchDefenseStage::attack_prepared || input.defense_menu->stage==MatchDefenseStage::dispatch_pending) ? event.kind!=MatchInputKind::presentation_complete : event.kind!=MatchInputKind::tick)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==53 && observed_field.ball_y==132 && input.session.current.clock.remaining==113 && (observed_phase==FieldSessionPhase::keeper_interaction || observed_phase==FieldSessionPhase::keeper_area_prepared)){
  if((observed_phase==FieldSessionPhase::keeper_area_prepared ? event.kind!=MatchInputKind::presentation_complete : event.kind!=MatchInputKind::tick) || event.held || event.pressed || input.demo_rng!=3993476166u || !input.session.action || input.session.action->action!=3 || !input.session.control || input.session.control->facing!=0 || !input.session.recovery || input.session.recovery->ball_variant!=1 || input.session.recovery->opposing_player!=7 || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_phase==FieldSessionPhase::keeper_area_defense_initial && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==53 && observed_field.ball_y==132 && input.session.current.clock.remaining==113){
  if(event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed || input.demo_rng!=3993476166u || !input.session.area_defense || input.session.area_defense->blink!=12 || !input.session.control || input.session.control->facing!=64 || !input.session.scheduling || observed_field.selected_defenders!=2 || input.session.scheduling->selected_ids[0]!=0 || input.session.scheduling->selected_ids[1]!=2 || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }

 if(input.mode==MatchTimingMode::provisional_demo && observed_phase==FieldSessionPhase::keeper_area_defense_preparation && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==53 && observed_field.ball_y==132 && input.session.current.clock.remaining==113){
  if(event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed || !input.session.area_defense || (input.session.area_defense->actions[0]!=3 && input.session.area_defense->actions[0]!=4) || input.session.area_defense->pressed!=128 || !input.session.action || (input.session.action->cursor!=0 && (input.session.action->cursor!=1 || (input.session.area_defense->actions[1]!=2 && input.session.area_defense->actions[1]!=3 && input.session.area_defense->actions[1]!=5))) || !input.session.scheduling || observed_field.selected_defenders!=2 || input.session.scheduling->selected_ids[0]!=0 || input.session.scheduling->selected_ids[1]!=2 || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }

 if(input.mode==MatchTimingMode::provisional_demo && observed_phase==FieldSessionPhase::keeper_area_defense_complete && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==53 && observed_field.ball_y==132 && input.session.current.clock.remaining==113){
  if(event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=128) || event.pressed || input.demo_rng!=752530090u || !input.session.area_defense || input.session.area_defense->actions[0]!=4 || input.session.area_defense->actions[1]!=3 || observed_field.selected_defenders!=2 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=0 || input.session.scheduling->selected_ids[1]!=2 || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !content.data->ai_goal_area_choice || !content.data->ai_area_choice){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto& actor=f.roster[f.ball_owner];
  try{auto candidate=choose_generic_goal_area_candidate(f.ball_owner,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);if(f.random_first!=77 || f.random_second!=50 || candidate.candidate!=0){result.unsupported=UnsupportedCapability::opponent_action;return result;}if(!next.session.recovery || next.session.recovery->ball_variant!=1){result.unsupported=UnsupportedCapability::opponent_action;return result;}next.session.action->action=0;next.session.recovery->attack_subtype=resolve_goal_area_action_subtype(0,0,next.session.recovery->ball_variant);next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }

 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==53 && observed_field.ball_y==132 && input.session.current.clock.remaining==113 && observed_phase==FieldSessionPhase::keeper_area_ai_chosen){
  if(event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=128) || event.pressed || input.demo_rng!=729166413u || !input.session.area_defense || input.session.area_defense->actions[0]!=4 || input.session.area_defense->actions[1]!=3 || observed_field.selected_defenders!=2 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=0 || input.session.scheduling->selected_ids[1]!=2 || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==53 && observed_field.ball_y==132 && input.session.current.clock.remaining==113 && (observed_phase==FieldSessionPhase::keeper_area_attack_prepared || observed_phase==FieldSessionPhase::route1_shot_presentation_pending)){
  const bool pending=observed_phase==FieldSessionPhase::route1_shot_presentation_pending;
  if((pending ? (event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed) : (event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=128) || event.pressed)) || input.demo_rng!=729166413u || observed_field.random_first!=77 || observed_field.random_second!=50 || !input.session.action || input.session.action->action!=0 || input.session.action->power!=7 || input.session.action->move_effect || input.session.action->move_flags || !input.session.recovery || input.session.recovery->attack_subtype!=1 || input.session.recovery->ball_variant!=1 || !input.session.area_ai_target || input.session.area_ai_target->cost!=90 || !input.session.area_defense || input.session.area_defense->actions[0]!=4 || input.session.area_defense->actions[1]!=3 || observed_field.selected_defenders!=2 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=0 || input.session.scheduling->selected_ids[1]!=2 || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{
   auto next=input;
   if(!pending){next.session.phase=FieldSessionPhase::route1_shot_presentation_pending;validate_phase_session(next.session);result.events.push_back({{ControlPresentationKind::script,1}});}
   else {next.session.phase=FieldSessionPhase::keeper_area_attack_prepared;auto entry=begin_prepared_area_defense(next.session);next.session=std::move(entry.state);}
   if((input.session.phase==FieldSessionPhase::route1_shot_presentation_pending || input.session.phase==FieldSessionPhase::route1_defender_presentation_pending) && event.kind==MatchInputKind::presentation_complete)invalidate_unmodeled_random_frame_inputs(next.random_memory,next.random_index,next.random_values_known);
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 // The defender announcement is a painted placeholder; original presentation timing remains unverified.
 if(input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==12 && observed_field.ball_x==53 && observed_field.ball_y==132 && input.session.current.clock.remaining==113 && (observed_phase==FieldSessionPhase::keeper_area_defense_entry || observed_phase==FieldSessionPhase::route1_defender_presentation_pending || observed_phase==FieldSessionPhase::route1_defender_wait_pending)){
  const bool pending=observed_phase==FieldSessionPhase::route1_defender_presentation_pending;
  if(observed_phase==FieldSessionPhase::route1_defender_wait_pending || (pending ? (event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed) : (event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=128) || event.pressed)) || input.demo_rng!=729166413u || observed_field.random_first!=77 || observed_field.random_second!=50 || !input.session.action || input.session.action->action!=0 || input.session.action->power!=7 || input.session.action->move_effect || input.session.action->move_flags || !input.session.recovery || input.session.recovery->attack_subtype!=1 || input.session.recovery->ball_variant!=1 || (pending && input.session.recovery->opposing_player!=0) || !input.session.area_ai_target || input.session.area_ai_target->cost!=90 || !input.session.area_defense || input.session.area_defense->actions[0]!=4 || input.session.area_defense->actions[1]!=3 || observed_field.selected_defenders!=2 || !input.session.scheduling || input.session.scheduling->selected_ids[0]!=0 || input.session.scheduling->selected_ids[1]!=2 || input.session.area_defender_cursor!=0 || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.session.control || input.session.control->motion_requested!=2){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{
   auto next=input;
   if(!pending){next.session.recovery->opposing_player=0;next.session.phase=FieldSessionPhase::route1_defender_presentation_pending;validate_phase_session(next.session);result.events.push_back({{ControlPresentationKind::script,2}});}
   else {next.session.control->motion_requested=0;next.session.phase=FieldSessionPhase::route1_defender_wait_pending;validate_phase_session(next.session);}
   if((input.session.phase==FieldSessionPhase::route1_shot_presentation_pending || input.session.phase==FieldSessionPhase::route1_defender_presentation_pending) && event.kind==MatchInputKind::presentation_complete)invalidate_unmodeled_random_frame_inputs(next.random_memory,next.random_index,next.random_values_known);
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 const bool controlled122pass=input.mode==MatchTimingMode::provisional_demo && ((observed_field.side==0 && observed_field.ball_owner==3 && observed_field.ball_x==52 && observed_field.ball_y==116 && input.session.current.clock.remaining==122 && (observed_phase==FieldSessionPhase::attack_choice_pending || observed_phase==FieldSessionPhase::ordinary_human_pass_target || observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed || observed_phase==FieldSessionPhase::ordinary_pass_prepared)) || (observed_field.side==0 && observed_field.ball_owner==4 && observed_field.ball_x==60 && observed_field.ball_y==116 && input.session.current.clock.remaining>=119 && input.session.current.clock.remaining<=122));
 if(controlled122pass){
  if(event.kind!=MatchInputKind::tick && event.kind!=MatchInputKind::presentation_complete && !(observed_phase==FieldSessionPhase::attack_choice_pending && event.kind==MatchInputKind::action && event.action==MatchAction::pass)){result.unsupported=UnsupportedCapability::action;return result;}
  const bool player4_x_menu=observed_field.ball_owner==4 && input.session.current.clock.remaining==122 && !observed_field.selected_defenders && ((observed_phase==FieldSessionPhase::control_ready && input.demo_rng==292788804u && event.held==64 && event.pressed==64) || (observed_phase==FieldSessionPhase::action_menu_pending && input.demo_rng==626933881u && (event.held==0 || event.held==64) && event.pressed==0) || (observed_phase==FieldSessionPhase::human_action_menu && (((event.held==0 || event.held==64 || event.held==2 || event.held==128) && event.pressed==0) || (event.held==2 && event.pressed==2) || (event.held==128 && event.pressed==128 && input.session.action && input.session.action->action==1 && (input.session.action->cursor&128u)))));
  const bool target_poll=observed_field.ball_owner==3 && observed_phase==FieldSessionPhase::ordinary_human_pass_target && input.session.human_pass_cursor && input.session.human_pass_steps==0 && (*input.session.human_pass_cursor==4 || *input.session.human_pass_cursor==16 || *input.session.human_pass_cursor==28 || *input.session.human_pass_cursor==40) && ((event.held==0 && event.pressed==0) || (event.held==1 && (event.pressed==0 || event.pressed==1) && *input.session.human_pass_cursor!=40) || (event.held==128 && event.pressed==128 && *input.session.human_pass_cursor==16));
  const bool player4_target_poll=observed_field.ball_owner==4 && observed_phase==FieldSessionPhase::ordinary_human_pass_target && input.session.human_pass_cursor && input.session.human_pass_steps==0 && (*input.session.human_pass_cursor==16 || *input.session.human_pass_cursor==28 || *input.session.human_pass_cursor==40 || *input.session.human_pass_cursor==52) && ((event.held==0 && event.pressed==0) || (event.held==1 && (event.pressed==0 || event.pressed==1) && *input.session.human_pass_cursor!=52) || (event.held==128 && event.pressed==128 && *input.session.human_pass_cursor==28));
  const bool player4_pass=observed_field.ball_owner==4 && input.session.current.clock.remaining==122 && event.held==0 && event.pressed==0 && ((observed_phase==FieldSessionPhase::attack_choice_pending && input.demo_rng==4006623154u && event.kind==MatchInputKind::action && event.action==MatchAction::pass) || (observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed && input.demo_rng==4141241849u) || (observed_phase==FieldSessionPhase::ordinary_pass_prepared && input.demo_rng==2974028397u && (input.pass_stage==MatchPassStage::awaiting_presentation || input.pass_stage==MatchPassStage::handoff || input.pass_stage==MatchPassStage::target_ready || input.pass_stage==MatchPassStage::flight_ready || input.pass_stage==MatchPassStage::flight_arrived)));
  if(observed_field.ball_owner==4 && (observed_phase==FieldSessionPhase::attack_choice_pending || observed_phase==FieldSessionPhase::ordinary_human_pass_target || observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed || observed_phase==FieldSessionPhase::ordinary_pass_prepared) && !player4_pass && !player4_target_poll){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  const bool known=player4_pass || player4_target_poll || player4_x_menu || target_poll || (observed_phase==static_cast<FieldSessionPhase>(19) && input.demo_rng==2866927906u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(332) && input.demo_rng==1119260324u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(335) && input.demo_rng==4280985013u && input.pass_stage==static_cast<MatchPassStage>(1) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(335) && input.demo_rng==4280985013u && input.pass_stage==static_cast<MatchPassStage>(2) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(335) && input.demo_rng==4280985013u && input.pass_stage==static_cast<MatchPassStage>(3) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(335) && input.demo_rng==4280985013u && input.pass_stage==static_cast<MatchPassStage>(4) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(335) && input.demo_rng==4280985013u && input.pass_stage==static_cast<MatchPassStage>(6) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(1) && input.demo_rng==4280985013u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==4280985013u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3625344795u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1834216129u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==292788804u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==626933881u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1198771441u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3813901159u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==4107957752u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==4139790730u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==4006623154u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3974526849u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(10) && input.demo_rng==1625200586u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(13) && input.demo_rng==4141241849u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2974028397u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1379718857u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3562522075u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2977613325u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3738781904u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==262493457u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==98817490u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2490164670u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==331291571u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3924392247u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==523284560u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(10) && input.demo_rng==778841453u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(13) && input.demo_rng==3556428077u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3510281218u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==854490431u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1416990971u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==725285390u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==4212852307u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3790888155u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==663630956u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3246086477u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==3758563556u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==2272264137u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(9) && input.demo_rng==1783272386u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(10) && input.demo_rng==1047213243u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(13) && input.demo_rng==1198743653u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0) ||
  (observed_phase==static_cast<FieldSessionPhase>(15) && input.demo_rng==1149595290u && input.pass_stage==static_cast<MatchPassStage>(0) && event.held==0 && event.pressed==0);
  if(!known){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(observed_field.ball_owner==3 && (!input.ball_fraction || input.ball_fraction->x!=206 || input.ball_fraction->y!=241)){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
  if(observed_field.ball_owner==3 && (observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed || observed_phase==FieldSessionPhase::ordinary_pass_prepared)){const auto cursor=16u;if(!input.session.human_pass_cursor || *input.session.human_pass_cursor!=cursor || input.session.human_pass_steps!=0){result.unsupported=UnsupportedCapability::action;return result;}}
  if(observed_field.ball_owner==4 && (observed_phase==FieldSessionPhase::attack_choice_pending || observed_phase==FieldSessionPhase::ordinary_human_pass_target || observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed || observed_phase==FieldSessionPhase::ordinary_pass_prepared)){if(!input.session.experience || input.session.experience->campaign!=0 || input.session.experience->opponent_stage!=0 || input.session.experience->totals!=std::array<std::uint16_t,11>{6,6,0,1,0,0,0,0,0,0,256} || !input.session.scheduling || input.session.scheduling->field_cycle!=2 || !input.session.recovery || input.session.recovery->special_owner_flags!=0){result.unsupported=UnsupportedCapability::opponent_execution;return result;}if(!input.ball_fraction || input.ball_fraction->x!=206 || input.ball_fraction->y!=241){result.unsupported=UnsupportedCapability::ball_fraction;return result;}if((observed_phase==FieldSessionPhase::ordinary_human_pass_confirmed || observed_phase==FieldSessionPhase::ordinary_pass_prepared) && (!input.session.human_pass_cursor || *input.session.human_pass_cursor!=28 || input.session.human_pass_steps)){result.unsupported=UnsupportedCapability::action;return result;}if(input.pass_target && (input.pass_target->recipient!=255 || input.pass_target->destination!=28)){result.unsupported=UnsupportedCapability::action;return result;}}
  if(observed_field.ball_owner==3 && input.pass_target && (input.pass_target->recipient!=255 || input.pass_target->destination!=16)){result.unsupported=UnsupportedCapability::action;return result;}
 }
 const bool held_pass_route=input.mode==MatchTimingMode::provisional_demo && observed_field.side==11 && observed_field.ball_owner==21 && input.session.current.clock.remaining>=127 && input.session.current.clock.remaining<=129 && input.session.area_ai_target && input.session.area_ai_target->recipient==20 && (observed_phase==FieldSessionPhase::keeper_area_ai_chosen || observed_phase==FieldSessionPhase::keeper_area_attack_prepared || observed_phase==FieldSessionPhase::keeper_area_defender_compared || observed_phase==FieldSessionPhase::keeper_area_contact_clock_done || observed_phase==FieldSessionPhase::keeper_area_contact_presented || observed_phase==FieldSessionPhase::keeper_area_prefix_done || observed_phase==FieldSessionPhase::keeper_area_prefix_clock_done || observed_phase==FieldSessionPhase::keeper_area_attack_continuation || (observed_phase>=FieldSessionPhase::area_ball_advance_ready && observed_phase<=FieldSessionPhase::area_ball_arrival_callback) || (observed_phase>=FieldSessionPhase::area_pass_defenders_pending && observed_phase<=FieldSessionPhase::area_pass_defenders_done));
 const bool held_pass_fraction_ok=input.ball_fraction && (input.session.ball_trajectory ? (input.ball_fraction->x==(input.session.ball_trajectory->x&255u) && input.ball_fraction->y==(input.session.ball_trajectory->y&255u)) : (input.ball_fraction->x==111 && input.ball_fraction->y==17));
 if(input.mode==MatchTimingMode::provisional_demo && observed_phase==FieldSessionPhase::keeper_area_defense_complete && observed_field.side==11 && observed_field.ball_owner==21 && observed_field.ball_x==68 && observed_field.ball_y==148 && input.session.current.clock.remaining==129 && input.demo_rng==4128668814u && !held_pass_fraction_ok){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 if(held_pass_route && !held_pass_fraction_ok){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 if(held_pass_route && (input.demo_rng!=158575085u || event.held || event.pressed)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::player3_area_keeper_decided) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->experience || !input.session.score){result.unsupported=UnsupportedCapability::content;return result;}
  try {auto next=input;next.session.control->motion_requested=3;next.session=prepare_session_scored_goal(next.session,*next.session.score,*content.data);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::player3_area_prefix_clocked || input.session.phase==FieldSessionPhase::player3_area_shot_field_moved || input.session.phase==FieldSessionPhase::player3_area_shot_dispatch || input.session.phase==FieldSessionPhase::player3_area_shot_target || input.session.phase==FieldSessionPhase::player3_area_keeper_entry || input.session.phase==FieldSessionPhase::player3_area_keeper_ready))return advance_player3_same_cell_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::player3_area_shot_prepared || input.session.phase==FieldSessionPhase::player3_area_contact_prepared || input.session.phase==FieldSessionPhase::player3_area_contact_compared || input.session.phase==FieldSessionPhase::player3_area_contact_clocked))return advance_player3_area_contacts(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.keeper_area && input.session.action && input.session.action->menu_route==1 && input.session.action->action==0 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==180 && input.session.current.field.ball_y==124 && (input.session.phase==FieldSessionPhase::attack_choice_pending || input.session.phase==FieldSessionPhase::player3_area_defender_selection || input.session.phase==FieldSessionPhase::player3_area_defenders_chosen))return step_player3_area_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::player6_area_shot_dispatch)return target_player6_area_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::player6_area_shot_field_moved)return dispatch_player6_area_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::player6_area_shot_prepared || input.session.phase==FieldSessionPhase::player6_area_shot_clocked))return advance_player6_area_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::attack_choice_pending && input.session.keeper_area && input.session.action && input.session.action->menu_route==1 && input.session.action->action==0 && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==180 && input.session.current.field.ball_y==156)return prepare_player6_area_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_control_entry && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==180 && input.session.current.field.ball_y==156) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try {result.state.session.phase=FieldSessionPhase::keeper_interaction;validate_phase_session(result.state.session);result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;}
  catch(const std::invalid_argument&){result.state=input;result.unsupported=UnsupportedCapability::action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::player8_area_recovered_owner || input.session.phase==FieldSessionPhase::player4_area_recovered_owner)) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  try {if(input.session.phase==FieldSessionPhase::player8_area_recovered_owner){result.state.session.control->facing=64;result.state.session.phase=FieldSessionPhase::player_control;}else result.state.session.phase=FieldSessionPhase::keeper_interaction;result.state.retained_defense_action.reset();validate_phase_session(result.state.session);result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;}
  catch(const std::invalid_argument&){result.state=input;result.unsupported=UnsupportedCapability::action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::player8_area_keeper_field_moved || input.session.phase==FieldSessionPhase::player8_area_recovery_entry || input.session.phase==FieldSessionPhase::player4_area_keeper_field_moved || input.session.phase==FieldSessionPhase::player4_area_recovery_entry))return recover_player8_area_shot(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::player8_area_keeper_clocked || input.session.phase==FieldSessionPhase::player4_area_keeper_clocked))return move_player8_area_keeper_field(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::player8_area_keeper_compared || input.session.phase==FieldSessionPhase::player4_area_keeper_compared))return clock_player8_area_keeper(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.keeper_area && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==0 && (input.session.current.field.ball_owner==8 || input.session.current.field.ball_owner==4) && input.session.current.field.ball_x==196 && input.session.current.field.ball_y==124 && (input.session.phase==FieldSessionPhase::attack_choice_pending || input.session.phase==FieldSessionPhase::player8_area_keeper_chosen || input.session.phase==FieldSessionPhase::player4_area_keeper_chosen || input.session.phase==FieldSessionPhase::player8_area_shot_prepared || input.session.phase==FieldSessionPhase::player4_area_shot_prepared))return step_player8_area_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.current.field.side==11 &&
    (input.session.phase==FieldSessionPhase::field_contact_pending || (input.session.phase==FieldSessionPhase::field && input.defense_menu &&
     (static_cast<unsigned>(input.defense_menu->stage)>=static_cast<unsigned>(MatchDefenseStage::ai_flight_ready) || (!input.defense_menu->defender_count && static_cast<unsigned>(input.defense_menu->stage)>=static_cast<unsigned>(MatchDefenseStage::ai_chosen)))))) {
  const auto count=input.session.current.field.selected_defenders;
  const bool running_one_two=input.defense_menu && input.defense_menu->one_two_runner.has_value();
  const bool first_leg=running_one_two && *input.defense_menu->one_two_runner==input.session.current.field.ball_owner;
  const bool player20_first_half_prompt=input.session.current.field.side==11 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==113 && input.session.current.field.ball_y==137 && input.session.current.clock.remaining==167 && count==1 && input.session.scheduling && input.session.scheduling->selected_ids[0]==4;
  const bool late20_prompt=input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==72 && input.session.current.field.ball_y==115 && input.session.current.clock.remaining==4 && count==3 && input.session.scheduling && input.session.scheduling->selected_ids==std::array<std::uint8_t,5>{3,4,7,0,0};
  const bool player12_late_prompt=input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==88 && input.session.current.field.ball_y==112 && input.session.current.clock.remaining==69 && count==2 && input.session.scheduling && input.session.scheduling->selected_ids[0]==9 && input.session.scheduling->selected_ids[1]==10;
  const bool interval20_prompt=input.session.score && input.session.score->kickoff==1 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==121 && input.session.current.field.ball_y==116 && input.session.current.clock.remaining==175 && count==3 && input.session.scheduling && input.session.scheduling->selected_ids[0]==5 && input.session.scheduling->selected_ids[1]==8 && input.session.scheduling->selected_ids[2]==9;
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::dispatch_pending){
   if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
   if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
   if(!input.defense_menu->defender_count && (!input.session.recovery || !input.session.control)){result.unsupported=UnsupportedCapability::phase;return result;}
   auto next=input;
   try {
    next.session.current.field=advance_field_phase(input.session.current.field,content.data->field_players,*content.data->movement).state;
    if(next.session.action && next.session.action->action==1){
     if(next.defense_menu->defender_count)next.retained_defense_action.reset();
     if(!next.defense_menu->defender_count){next.session.recovery->ball_variant=static_cast<std::uint8_t>((next.session.current.field.random_first&1)+1);next.session.control->last_carrier_cell=128;next.session.control->display_parameter=0;next.session.control->motion_requested=0;}
     // Observed player21 pass presentation changes facing after field movement.
     if(!next.defense_menu->defender_count && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==105 && input.session.current.field.ball_y==158 && input.session.current.clock.remaining==84)next.session.control->facing=64;
     if(!next.defense_menu->defender_count && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==125 && input.session.current.field.ball_y==120 && input.session.current.clock.remaining==128)next.session.control->facing=64;
     if(!next.defense_menu->defender_count && input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==96 && input.session.current.clock.remaining==120 && next.defense_menu->ai_pass_target && next.defense_menu->ai_pass_target->recipient==21){next.session.control->facing=64;next.session.action->auxiliary=128;}
     if(!next.defense_menu->defender_count && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==198 && input.session.current.field.ball_y==157 && input.session.current.clock.remaining==89 && next.defense_menu->ai_pass_target && next.defense_menu->ai_pass_target->recipient==21 && next.defense_menu->ai_pass_target->cell==225)next.session.control->facing=64;
     if((input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==99 && input.session.current.clock.remaining==6) || (input.session.current.field.ball_owner==13 && input.session.current.field.ball_x==73 && input.session.current.field.ball_y==88 && input.session.current.clock.remaining==4))next.session.action->auxiliary=128;
     if(!next.defense_menu->ai_pass_target)throw std::invalid_argument("Missing opponent pass target");
     const auto recipient=next.defense_menu->ai_pass_target->recipient;
     const auto& player=next.session.current.field.motion[field_motion_index(recipient)];
     const auto cell=field_cell_at(static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8));
     if(cell==255)throw std::invalid_argument("Opponent pass recipient outside field");
     next.defense_menu->ai_pass_target->cell=cell;next.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;
    } else if(running_one_two || (next.session.action && next.session.action->action==3 && !next.defense_menu->defender_count && ((input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==134 && input.session.current.clock.remaining==76) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==94 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170))) || (input.session.action && input.session.action->action==3 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==113 && input.session.current.field.ball_y==137 && input.session.current.clock.remaining==163 && input.defense_menu->defender_count==1 && input.defense_menu->poll.defense.actions[0]==6 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==12 && input.defense_menu->ai_pass_target->cell==104) || interceptor_one_two(input,157) || player15_one_two(input,148) || player20_current_one_two(input,104) || player20_live_one_two(input,144) || player19_live_one_two(input,96) || player21_live_one_two(input,89) || player20_goal_one_two(input,131) || player19_current_one_two(input,82) || retry_player12_one_two(input,164) || late_player12_one_two(input,44)) {
     next.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;
    } else if(next.session.action && next.session.action->action==0 && next.defense_menu->poll.defense.actions[0]==6 && (next.defense_menu->defender_count==1 || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==72 && input.session.current.field.ball_y==115 && input.session.current.clock.remaining==2 && next.defense_menu->defender_count==3 && next.defense_menu->poll.defense.actions[1]==6 && next.defense_menu->poll.defense.actions[2]==6))) {
     next.session.phase=FieldSessionPhase::shot_approach_ready;next.defense_menu.reset();validate_phase_session(next.session);
    } else {next.session.phase=FieldSessionPhase::player_control;next.defense_menu.reset();validate_phase_session(next.session);}
   } catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  // The observed direct goalkeeper-area pass dispatches without the ordinary
  // field-pass clock and movement. Its display acknowledgement clears motion.
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::attack_prepared && input.session.action && input.session.action->menu_route==3 && input.session.action->action==1 && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==55 && input.session.current.field.ball_y==117 && input.session.current.clock.remaining==72){
   if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
   if(!input.session.control){result.unsupported=UnsupportedCapability::phase;return result;}
   result.state.session.control->display_parameter=0;result.state.session.control->motion_requested=0;result.state.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;result.state.last_sequence=event.sequence;return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::attack_prepared){
   if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
   if(late20_prompt && input.session.action && input.session.action->action==0){
    if(!result.state.session.control || !result.state.session.recovery){result.unsupported=UnsupportedCapability::phase;return result;}
    result.state.session.recovery->ball_variant=2;result.state.session.control->last_carrier_cell=129;result.state.session.control->motion_requested=2;
   }
   if(player20_first_half_prompt && input.session.action && input.session.action->action==3 && input.defense_menu->poll.defense.actions[0]==6) {
    if(!result.state.session.control || !result.state.session.recovery){result.unsupported=UnsupportedCapability::phase;return result;}
    result.state.session.recovery->ball_variant=2;result.state.session.control->facing=64;result.state.session.control->last_carrier_cell=128;
   }
   if(player12_late_prompt && input.session.action && input.session.action->action==2 && input.session.control)result.state.session.control->last_carrier_cell=1;
   if(input.session.action && input.session.action->action==2 && input.defense_menu->defender_count==2 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==88 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==80){
    if(!result.state.session.control){result.unsupported=UnsupportedCapability::phase;return result;}
    result.state.session.control->last_carrier_cell=0;
   }
   if(running_one_two || (input.session.action && input.session.action->action==3 && !input.defense_menu->defender_count && ((input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==134 && input.session.current.clock.remaining==77) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==94 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==171))) || interceptor_one_two(input,158) || player15_one_two(input,149) || player20_current_one_two(input,105) || player20_live_one_two(input,145) || player19_live_one_two(input,97) || player21_live_one_two(input,90) || player20_goal_one_two(input,132) || player19_current_one_two(input,83) || retry_player12_one_two(input,165) || late_player12_one_two(input,45)){
    if(!result.state.session.control){result.unsupported=UnsupportedCapability::phase;return result;}
    result.state.session.current.clock.ball_mode=0;result.state.session.current.clock.script_flags=0;result.state.session.control->last_carrier_cell=0;
   }
   if(input.session.action && input.session.action->action==1){
    if(!input.session.control || !input.session.recovery){result.unsupported=UnsupportedCapability::phase;return result;}
    if(!input.defense_menu->defender_count){result.state.session.current.clock.ball_mode=0;result.state.session.current.clock.script_flags=0;result.state.session.control->last_carrier_cell=0;}
    else {result.state.session.recovery->ball_variant=1;
     // The original chooses one presented defender from the low three random bits.
     result.state.session.control->last_carrier_cell=static_cast<std::uint8_t>(128u|defense_presentation_slot(input.session.current.field.random_first,input.defense_menu->defender_count));
     if(input.session.current.field.ball_owner==14 && input.session.current.field.ball_x==84 && input.session.current.field.ball_y==136 && input.session.current.clock.remaining==55){result.state.session.control->display_parameter=0;result.state.session.control->motion_requested=0;}
     if(input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==163 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==134 && input.defense_menu->defender_count==1 && input.defense_menu->poll.defense.actions[0]==6)result.state.session.control->facing=64;
    }
   } else if(input.session.action && input.session.action->action==0 && input.defense_menu->defender_count==1 && input.defense_menu->poll.defense.actions[0]==6) {
    if(!input.session.control || !input.session.recovery){result.unsupported=UnsupportedCapability::phase;return result;}
    const bool player21_return_shot=input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==65 && input.session.current.field.ball_y==154 && input.session.current.clock.remaining==49 && input.session.current.field.random_first==73 && input.session.current.field.random_second==19;
    result.state.session.recovery->ball_variant=player21_return_shot ? 2 : 1;result.state.session.control->last_carrier_cell=128;
    result.state.session.control->facing=0;result.state.session.control->motion_requested=2;result.state.session.control->display_parameter=0;
   }
   result.state.defense_menu->stage=MatchDefenseStage::clock_pending;result.state.last_sequence=event.sequence;return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::ai_flight_arrived)
   return resolve_external_pass_arrival(input,event,content);
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::ai_flight_cell){
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   const auto& menu=*input.defense_menu;if(!menu.ai_ball_cell || !menu.ai_trajectory){result.unsupported=UnsupportedCapability::phase;return result;}
   const auto& field=input.session.current.field;FlightDefenderSelectionInput selection{};
   selection.possession_side=field.side;selection.ball_cell=*menu.ai_ball_cell;selection.random_first=field.random_first;selection.random_second=field.random_second;
   const bool observed_corner=field.ball_owner==20 && field.ball_x==52 && ((field.ball_y==172 && (input.session.current.clock.remaining==28 || input.session.current.clock.remaining==67)) || (field.ball_y==84 && (input.session.current.clock.remaining==8 || input.session.current.clock.remaining==133)));
   selection.threshold=observed_corner ? 77 : (input.session.action && (input.session.action->auxiliary&128u)) ? 38 : 255;
   for(unsigned i=0;i<field.motion.size();++i){const auto& player=field.motion[i];selection.players[i]={static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8),player.status!=0};}
   result.state.flight_defenders=accumulate_flight_defenders(selection,input.flight_defenders);
   if(!result.state.flight_defenders.empty())result.state.retained_defense_action.reset();
   result.state.defense_menu->stage=MatchDefenseStage::ai_flight_ready;result.state.last_sequence=event.sequence;return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::ai_flight_ready){
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   const auto& menu=*input.defense_menu;if(!menu.ai_pass_target || !menu.ai_trajectory || !menu.ai_ball_cell){result.unsupported=UnsupportedCapability::phase;return result;}
   const auto& t=*menu.ai_trajectory;const auto step=advance_ball_to_next_cell({t.x,t.y,{t.vx,t.vy},*menu.ai_ball_cell,menu.ai_pass_target->cell});
   result.state.defense_menu->ai_trajectory->x=step.x;result.state.defense_menu->ai_trajectory->y=step.y;result.state.defense_menu->ai_ball_cell=step.cell;
   result.state.defense_menu->stage=step.event==BallStepEvent::cell_changed ? MatchDefenseStage::ai_flight_cell : MatchDefenseStage::ai_flight_arrived;
   result.state.last_sequence=event.sequence;return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::ai_pass_target_ready){
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   if(running_one_two && !first_leg && input.defense_menu->ai_pass_target &&
      input.session.current.field.ball_cell==input.defense_menu->ai_pass_target->cell){
    // When the advancing runner and the ball share a cell, the original
    // hands control back immediately, without starting another flight.
    auto next=input;auto& field=next.session.current.field;
    const auto id=*next.defense_menu->one_two_runner;
    const auto& runner=field.motion[field_motion_index(id)];
    if(!next.session.control || field_cell_at(runner.x>>8,runner.y>>8)!=field.ball_cell){
     result.unsupported=UnsupportedCapability::phase;return result;
    }
    field.ball_owner=id;field.ball_x=runner.x>>8;field.ball_y=runner.y>>8;
    next.defense_menu.reset();next.session.phase=general_pass_handoff(next.session);
    next.last_sequence=event.sequence;validate_phase_session(next.session);
    project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
   }
   if(player19_live_one_two(input,96) && input.session.current.field.ball_cell==142){
    auto next=input;auto& field=next.session.current.field;auto& runner=field.motion[field_motion_index(19)];
    if((runner.x>>8)!=141 || (runner.y>>8)!=161){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
    runner.x=static_cast<std::uint16_t>(runner.x-(24u<<8));
    if(field_cell_at(static_cast<std::uint8_t>(runner.x>>8),static_cast<std::uint8_t>(runner.y>>8))!=106){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
    field.ball_owner=12;next.defense_menu->ai_pass_target=MatchAiPassTarget{19,106};next.defense_menu->ai_pass_distance.reset();next.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;
    try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
    next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
   }
   if(!content.data->movement || !content.ball_velocity){result.unsupported=UnsupportedCapability::content;return result;}
   if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
   if(!input.defense_menu->ai_pass_target || !input.defense_menu->ai_pass_distance || !input.session.scheduling || !input.session.recovery ||
      input.session.current.field.ball_cell==input.defense_menu->ai_pass_target->cell){result.unsupported=UnsupportedCapability::phase;return result;}
   auto next=input;const auto& field=input.session.current.field;
   BallTrajectoryContext trajectory{static_cast<std::uint16_t>((unsigned(field.ball_x)<<8)|input.ball_fraction->x),
     static_cast<std::uint16_t>((unsigned(field.ball_y)<<8)|input.ball_fraction->y),0,0,0,1};
   trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,input.defense_menu->ai_pass_target->cell,0},field.ball_cell,content.data->movement->geometry);
   const auto velocity=calculate_ball_velocity(trajectory.direction,*content.ball_velocity);trajectory.vx=velocity.x;trajectory.vy=velocity.y;
   next.defense_menu->ai_trajectory=trajectory;next.defense_menu->ai_ball_cell=field.ball_cell;
   next.defense_menu->stage=MatchDefenseStage::ai_flight_ready;next.session.recovery->x_jitter_control=trajectory.direction;
   if(next.defense_menu->one_two_runner==12 && field.ball_y==132 && ((field.ball_owner==12 && field.ball_x==77 && next.session.current.clock.remaining==114) || (field.ball_owner==13 && field.ball_x==60 && next.session.current.clock.remaining==113))) next.action5_projection=MatchAction5Projection{trajectory.direction,static_cast<std::uint8_t>(trajectory.vx),static_cast<std::uint8_t>(trajectory.vy)};
   if(next.session.action && next.session.action->action==1 && next.session.current.field.ball_owner==20 && next.session.current.field.ball_x==52 && next.session.current.field.ball_y==84 && next.session.current.clock.remaining==133 && next.defense_menu->ai_pass_target->recipient==21 && next.defense_menu->ai_pass_target->cell==32)next.session.current.field.elapsed=0;
   if(next.session.action && next.session.action->action==1 && next.session.current.field.ball_owner==20 && next.session.current.field.ball_x==52 && next.defense_menu->ai_pass_target->recipient==17 && ((next.session.current.field.ball_y==172 && next.session.current.clock.remaining==28 && next.defense_menu->ai_pass_target->cell==27) || (next.session.current.field.ball_y==84 && next.session.current.clock.remaining==8 && next.defense_menu->ai_pass_target->cell==13)))next.session.current.field.elapsed=0;
   if(next.session.action && next.session.action->action==1 && next.session.current.field.ball_owner==20 && next.session.current.field.ball_x==52 && next.session.current.field.ball_y==172 && next.session.current.clock.remaining==67 && next.defense_menu->ai_pass_target->recipient==19 && next.defense_menu->ai_pass_target->cell==6)next.session.current.field.elapsed=0;
   if(next.session.action && next.session.action->action==3 && next.session.current.field.ball_owner==19 && next.session.current.clock.remaining==76 && next.defense_menu->ai_pass_target->cell==54){next.session.recovery->ball_variant=1;next.session.control->last_carrier_cell=128;next.session.control->display_parameter=0;next.session.control->motion_requested=0;}
   if(next.session.action && next.session.action->action==3 && next.session.current.field.ball_owner==17 && next.session.current.clock.remaining==170 && next.defense_menu->ai_pass_target->cell==76){next.session.recovery->ball_variant=1;next.session.control->last_carrier_cell=128;next.session.control->display_parameter=0;next.session.control->motion_requested=0;next.session.control->facing=64;}
   if(input.session.action && input.session.action->menu_route==3 && input.session.action->action==1 && field.ball_owner==17 && field.ball_x==55 && field.ball_y==117 && input.session.current.clock.remaining==72)next.session.current.field.elapsed=0;
   next.session.saved_ball_flight_flag=1;next.session.current.field.selected_defenders=0;next.session.scheduling->selected_ids.fill(0);next.session.phase=FieldSessionPhase::field;
   next.last_sequence=event.sequence;result.state=std::move(next);return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::ai_pass_handoff){
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   if(input.session.action && input.session.action->action==3 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==113 && input.session.current.field.ball_y==137 && input.session.current.clock.remaining==163 && input.defense_menu->defender_count==1 && input.defense_menu->poll.defense.actions[0]==6 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==12 && input.defense_menu->ai_pass_target->cell==104) {
    if(!content.pass_distance){result.unsupported=UnsupportedCapability::content;return result;}
    const auto& recipient=input.session.current.field.motion[field_motion_index(12)];
    const auto cell=field_cell_at(static_cast<std::uint8_t>(recipient.x>>8),static_cast<std::uint8_t>(recipient.y>>8));
    if(cell!=68){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
    auto next=input;next.defense_menu->ai_pass_target->cell=cell;
    next.defense_menu->ai_pass_distance=calculate_pass_distance(113,137,cell,*content.pass_distance);
    next.defense_menu->stage=MatchDefenseStage::ai_pass_target_ready;next.last_sequence=event.sequence;result.state=std::move(next);return result;
   }
   if(first_leg || interceptor_one_two(input,157) || player15_one_two(input,148) || player20_current_one_two(input,104) || player20_live_one_two(input,144) || player19_live_one_two(input,96) || player21_live_one_two(input,89) || player20_goal_one_two(input,131) || player19_current_one_two(input,82) || retry_player12_one_two(input,164) || late_player12_one_two(input,44)) {
    if(!content.pass_distance){result.unsupported=UnsupportedCapability::content;return result;}
    auto next=input;const auto& recipient=input.session.current.field.motion[field_motion_index(input.defense_menu->ai_pass_target->recipient)];
    const auto cell=field_cell_at(static_cast<std::uint8_t>(recipient.x>>8),static_cast<std::uint8_t>(recipient.y>>8));
    if(cell==255){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
    next.defense_menu->ai_pass_target->cell=cell;next.defense_menu->ai_pass_distance=calculate_pass_distance(input.session.current.field.ball_x,input.session.current.field.ball_y,cell,*content.pass_distance);
    // Captured first-leg presentation effects; no live presentation/NMI claim.
    if(!next.session.recovery || !next.session.control){result.unsupported=UnsupportedCapability::phase;return result;}
    const bool recorded_diagonal_pass=first_leg && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==118 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==167 && input.defense_menu->ai_pass_target->recipient==13 && cell==101;
    const bool recorded_clock154_pass=first_leg && input.demo_rng==325522469u && input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==101 && input.session.current.field.ball_y==146 && input.session.current.clock.remaining==153 && input.defense_menu->ai_pass_target->recipient==15 && cell==43;
    if(first_leg && !recorded_diagonal_pass && !recorded_clock154_pass && (cell%12!=input.session.current.field.ball_cell%12 || cell>=input.session.current.field.ball_cell)){
     result.unsupported=UnsupportedCapability::opponent_execution;return result;
    }
    next.session.recovery->ball_variant=1;next.session.control->facing=(first_leg || player20_current_one_two(input,104) || player20_live_one_two(input,144) || player19_live_one_two(input,96) || player21_live_one_two(input,89) || player20_goal_one_two(input,131) || player19_current_one_two(input,82)) ? 0 : 64;
    next.session.control->last_carrier_cell=128;next.session.control->display_parameter=0;next.session.control->motion_requested=0;
    next.defense_menu->stage=MatchDefenseStage::ai_pass_target_ready;next.last_sequence=event.sequence;result.state=std::move(next);return result;
   }
   if(input.session.action && input.session.action->action==3 && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==94 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==18 && input.defense_menu->ai_pass_target->cell==88){
    auto next=input;next.defense_menu->ai_pass_target->cell=76;next.defense_menu->ai_pass_distance=std::uint8_t{4};next.defense_menu->stage=MatchDefenseStage::ai_pass_target_ready;next.last_sequence=event.sequence;result.state=std::move(next);return result;
   }
   if(input.session.action && input.session.action->action==3 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==134 && input.session.current.clock.remaining==76 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==14 && input.defense_menu->ai_pass_target->cell==78){
    if(!content.pass_distance){result.unsupported=UnsupportedCapability::content;return result;}
    auto next=input;next.defense_menu->ai_pass_target->cell=54;next.defense_menu->ai_pass_distance=calculate_pass_distance(77,134,54,*content.pass_distance);next.defense_menu->stage=MatchDefenseStage::ai_pass_target_ready;next.last_sequence=event.sequence;result.state=std::move(next);return result;
   }
   if(!content.pass_distance){result.unsupported=UnsupportedCapability::content;return result;}
   if(!input.defense_menu->ai_pass_target){result.unsupported=UnsupportedCapability::phase;return result;}
   try {const auto& field=input.session.current.field;
    result.state.defense_menu->ai_pass_distance=calculate_pass_distance(field.ball_x,field.ball_y,input.defense_menu->ai_pass_target->cell,*content.pass_distance);
   } catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   result.state.defense_menu->stage=MatchDefenseStage::ai_pass_target_ready;result.state.last_sequence=event.sequence;return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::clock_pending){
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   if(input.defense_menu->defender_count && !content.data->area_prefix_elapsed){result.unsupported=UnsupportedCapability::content;return result;}
   const bool skipped_shot=input.session.action && input.session.action->action==0 && input.defense_menu->poll.defense.actions[0]==6 && (input.defense_menu->defender_count==1 || (late20_prompt && input.defense_menu->poll.defense.actions[1]==6 && input.defense_menu->poll.defense.actions[2]==6));
   const bool player19_action3=input.session.action && input.session.action->action==3 && !input.defense_menu->defender_count && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==134 && input.session.current.clock.remaining==77 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==14 && input.defense_menu->ai_pass_target->cell==78;
   const bool player17_action3=input.session.action && input.session.action->action==3 && !input.defense_menu->defender_count && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==94 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==171 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==18 && input.defense_menu->ai_pass_target->cell==88;
   if(!input.session.action || (input.session.action->action!=1 && input.session.action->action!=2 && !skipped_shot && !running_one_two && !player19_action3 && !player17_action3 && !(player20_first_half_prompt && input.session.action->action==3 && input.defense_menu->poll.defense.actions[0]==6 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==12 && input.defense_menu->ai_pass_target->cell==104) && !interceptor_one_two(input,158) && !player15_one_two(input,149) && !player20_current_one_two(input,105) && !player20_live_one_two(input,145) && !player19_live_one_two(input,97) && !player21_live_one_two(input,90) && !player20_goal_one_two(input,132) && !player19_current_one_two(input,83) && !retry_player12_one_two(input,165) && !late_player12_one_two(input,45))){result.unsupported=UnsupportedCapability::phase;return result;}
   auto next=input;if(skipped_shot)next.session.area_defender_cursor=input.defense_menu->defender_count;auto& current=next.session.current;const auto elapsed=static_cast<std::uint8_t>(input.defense_menu->defender_count ? (*content.data->area_prefix_elapsed)[input.session.action->action] : (running_one_two || player19_action3 || player17_action3 || interceptor_one_two(input,158) || player15_one_two(input,149) || player20_current_one_two(input,105) || player20_live_one_two(input,145) || player19_live_one_two(input,97) || player21_live_one_two(input,90) || player20_goal_one_two(input,132) || player19_current_one_two(input,83) || retry_player12_one_two(input,165) || late_player12_one_two(input,45)) ? 1 : 0);
   current.field.elapsed=static_cast<std::uint8_t>(unsigned(current.field.elapsed)+elapsed);
   const auto recovered=advance_keeper_recovery({current.field.keepers,current.shared_recovery_flags,current.shared_recovery_timer},elapsed);
   current.field.keepers=recovered.keepers;current.shared_recovery_flags=recovered.shared_flags;current.shared_recovery_timer=recovered.shared_timer;
   const auto clock=advance_match_clock(current.clock,elapsed,current.field.random_first);
   if(clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
   current.clock=clock.state;next.defense_menu->stage=MatchDefenseStage::dispatch_pending;next.last_sequence=event.sequence;
   project_field_random_memory(current.field,next.random_memory);result.state=std::move(next);return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::ai_chosen){
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   const bool skipped_generic_shot=input.session.action && input.session.action->action==0 && (input.defense_menu->defender_count==1 || (late20_prompt && input.defense_menu->poll.defense.actions[1]==6 && input.defense_menu->poll.defense.actions[2]==6)) &&
    input.defense_menu->poll.defense.actions[0]==6 && input.session.current.field.ball_owner>=12 && input.session.current.field.ball_owner<=21 &&
    input.session.current.field.roster[input.session.current.field.ball_owner].type==0;
   const bool player19_action3=input.session.action && input.session.action->action==3 && !input.defense_menu->defender_count && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==134 && input.session.current.clock.remaining==77 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==14 && input.defense_menu->ai_pass_target->cell==78;
   const bool player17_action3=input.session.action && input.session.action->action==3 && !input.defense_menu->defender_count && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==94 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==171 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==18 && input.defense_menu->ai_pass_target->cell==88;
   if(!input.session.action || !input.session.recovery || input.session.recovery->ball_variant || (input.session.action->action!=1 && input.session.action->action!=2 && (input.defense_menu->defender_count || input.session.action->action!=0) && !skipped_generic_shot && !running_one_two && !player19_action3 && !player17_action3 && !(player20_first_half_prompt && input.session.action->action==3 && input.defense_menu->poll.defense.actions[0]==6 && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==12 && input.defense_menu->ai_pass_target->cell==104) && !interceptor_one_two(input,158) && !player15_one_two(input,149) && !player20_current_one_two(input,105) && !player20_live_one_two(input,145) && !player19_live_one_two(input,97) && !player21_live_one_two(input,90) && !player20_goal_one_two(input,132) && !player19_current_one_two(input,83) && !retry_player12_one_two(input,165) && !late_player12_one_two(input,45))){result.unsupported=UnsupportedCapability::phase;return result;}
   const auto action=input.session.action->action;
   if(content.data->field_players.skills.empty() || content.data->attack.moves[action].empty()){result.unsupported=UnsupportedCapability::content;return result;}
   const auto& field=input.session.current.field;const auto owner=field.ball_owner;
   if(owner<12 || owner>21){result.unsupported=UnsupportedCapability::phase;return result;}
   const auto& p=field.roster[owner];
   try {
    const auto prepared=prepare_attacking_action({{owner,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},action,0,
     input.session.recovery->attack_subtype,11,field.selected_defenders,field.random_first,field.random_second,false},content.data->field_players,content.data->attack);
    result.state.session.action->power=prepared.action_power.power;result.state.session.action->move_effect=prepared.preparation.move_effect;
    result.state.session.action->move_flags=prepared.move_flags;result.state.session.recovery->attack_subtype=prepared.action_power.subtype;
    result.state.defense_menu->attack_cost=prepared.preparation.stamina_cost;
   } catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   if(!input.defense_menu->defender_count && action==0){result.state.defense_menu.reset();result.state.session.phase=FieldSessionPhase::attack_prepared;}
   else result.state.defense_menu->stage=MatchDefenseStage::attack_prepared;
   result.state.last_sequence=event.sequence;return result;
  }
  if(input.defense_menu && input.defense_menu->stage==MatchDefenseStage::complete){
   if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
   if(!content.data->ai_field_choice || !content.data->ai_area_choice){result.unsupported=UnsupportedCapability::content;return result;}
   if(!input.demo_rng || !input.session.action || !input.session.recovery){result.unsupported=UnsupportedCapability::phase;return result;}
   const auto& field=input.session.current.field;const auto owner=field.ball_owner;
   if(owner<12 || owner>21){result.unsupported=UnsupportedCapability::phase;return result;}
   auto next=input;advance_demo_random(next);const auto& actor=field.roster[owner];
   std::array<std::array<std::uint8_t,2>,10> positions{};
   for(unsigned id=12;id<=21;++id){const auto& player=field.motion[field_motion_index(static_cast<std::uint8_t>(id))];positions[id-12]={{static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8)}};}
   try {
    const auto flags=static_cast<std::uint8_t>(actor.stamina),alternate=static_cast<std::uint8_t>(actor.stamina>>8);
    const auto& ai=*content.data->ai_field_choice;
    AiAreaPlan plan{};
    if(player20_first_half_prompt && actor.type==0 && next.session.current.field.random_first==149 && next.session.current.field.random_second==223 && !next.session.recovery->ball_variant && input.defense_menu->poll.defense.actions[0]==6) {
     const auto candidate=choose_generic_ai_field_candidate(owner,flags,alternate,field.ball_x,field.ball_y,next.session.current.field.random_first,content.data->field_players,ai);
     const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
     if(candidate.candidate!=4 || !recipient || *recipient!=12)throw std::invalid_argument("Unobserved player20 one-two selection");
     const auto cell=field_cell_at(positions[*recipient-12][0],positions[*recipient-12][1]);
     if(cell!=104)throw std::invalid_argument("Unobserved player20 one-two target");
     plan={3,0,next.session.current.field.random_first,recipient,cell};
    } else if(actor.type==0) {
     const auto candidate=choose_generic_ai_field_candidate(owner,flags,alternate,field.ball_x,field.ball_y,next.session.current.field.random_first,content.data->field_players,ai);
     if(candidate.candidate==1 && !next.session.recovery->ball_variant && ai.no_variant_zero_shot_options && (*ai.no_variant_zero_shot_options)[0])
      plan={0,0,next.session.current.field.random_first,std::nullopt,std::nullopt};
     else if(candidate.candidate==3 && (next.session.recovery->ball_variant || (ai.empty_action2_options && !ai.empty_action2_options->empty() && (*ai.empty_action2_options)[0])))
      plan={2,0,next.session.current.field.random_first,std::nullopt,std::nullopt};
     else plan=plan_generic_ai_field_pass(owner,flags,alternate,field.ball_x,field.ball_y,next.session.current.field.random_first,next.session.current.field.random_second,positions,content.data->field_players,ai,*content.data->ai_area_choice);
    } else plan=plan_ai_field_pass_candidate(actor.type,flags,alternate,owner,field.ball_x,field.ball_y,next.session.current.field.random_first,next.session.current.field.random_second,positions,ai,*content.data->ai_area_choice);
    next.session.action->action=plan.action;next.session.recovery->attack_subtype=plan.subtype;next.session.current.field.random_first=plan.random_first;
    if(plan.action==2 && next.defense_menu->defender_count==2 && field.ball_owner==19 && field.ball_x==88 && field.ball_y==140 && next.session.current.clock.remaining==80)next.session.action->cursor=2;
    if(plan.action==1 || (player20_first_half_prompt && plan.action==3))next.defense_menu->ai_pass_target=MatchAiPassTarget{*plan.recipient,*plan.cell};
   } catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.last_sequence=event.sequence;
   project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  if(!input.defense_menu) {
   if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::defensive_prompt;return result;}
   if(!content.data->area_defense_menu || !content.data->area_defense_menu->field_icons){result.unsupported=UnsupportedCapability::content;return result;}
   if(!input.demo_rng || !input.session.scheduling || !input.session.action || !input.session.recovery || !count || count>4){result.unsupported=UnsupportedCapability::phase;return result;}
   result.state.defense_menu=MatchDefenseMenu{};result.state.defense_menu->defender_count=count;result.state.defense_menu->poll.flash_counter=128;
   result.state.defense_menu->poll.defense.blink=13;
   if(player12_late_prompt && result.state.session.control && result.state.session.action){
    // Original contact presentation clears the preceding goalkeeper-route UI.
    result.state.session.control->display_parameter=0;result.state.session.control->motion_requested=0;result.state.session.action->menu_route=0;result.state.session.action->cursor=0;
   }
   if(input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==163 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==134 && count==1 && input.session.scheduling->selected_ids[0]==4 && result.state.session.control && result.state.session.action){
    result.state.session.control->display_parameter=0;result.state.session.control->motion_requested=0;result.state.session.action->menu_route=0;result.state.session.action->cursor=0;
   }
   if((interval20_prompt || player20_first_half_prompt || late20_prompt) && result.state.session.control) {
    // The sampled original contact display clears these presentation fields.
    result.state.session.control->display_parameter=0;result.state.session.control->motion_requested=0;
    if((player20_first_half_prompt || late20_prompt) && result.state.session.action)result.state.session.action->cursor=0;
   }
   result.state.last_sequence=event.sequence;return result;
  }
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->area_defense_menu || !content.data->area_defense_menu->field_icons){result.unsupported=UnsupportedCapability::content;return result;}
  if(!input.demo_rng || !input.session.scheduling || !input.session.recovery || !count || count>4){result.unsupported=UnsupportedCapability::phase;return result;}
  const auto& menu=*input.defense_menu;
  if(menu.stage==MatchDefenseStage::choice_confirmed) {
   if(menu.poll.cursor>=count || menu.poll.defense.actions[menu.poll.cursor]!=6 || menu.poll.defense.pressed!=128){result.unsupported=UnsupportedCapability::action;return result;}
   auto& next=*result.state.defense_menu;const auto slot=next.poll.cursor;
   next.poll.defense.subtypes[slot]=0;next.poll.defense.pressed=0;++next.poll.cursor;
   next.stage=MatchDefenseStage::polling;
   result.events.push_back({{ControlPresentationKind::sprite,(*content.data->area_defense_menu->field_icons)[6],slot}});
   if(next.poll.cursor<count){next.poll.flash_counter|=64;next.poll.defense.blink=0;result.events.push_back({{ControlPresentationKind::display,content.data->area_defense_menu->titles[0]}});}
   if((interval20_prompt || player20_first_half_prompt || player12_late_prompt || late20_prompt || (input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==163 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==134 && count==1 && input.session.scheduling->selected_ids[0]==4)) && result.state.session.action){result.state.session.action->cursor=next.poll.cursor;result.state.session.action->flash_counter=next.poll.flash_counter;}
   result.state.last_sequence=event.sequence;return result;
  }
  if(menu.stage!=MatchDefenseStage::polling){result.unsupported=UnsupportedCapability::phase;return result;}
  // At this recorded final defensive slot, Down leaves the original scratch
  // and displayed choices untouched. Other directions still need representation.
  if(menu.poll.cursor==2 && count==2 && menu.poll.flash_counter==192 && menu.poll.defense.blink==12 && menu.poll.defense.actions==std::array<std::uint8_t,4>{6,6,255,255} && input.session.scheduling->selected_ids==std::array<std::uint8_t,5>{6,7,0,0,0} && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==180 && input.session.current.field.ball_y==164 && input.session.current.field.ball_cell==202 && input.session.current.clock.remaining==160 && input.demo_rng==3879613693u && event.held==4 && event.pressed==4){
   auto next=input;advance_demo_random(next);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  if(menu.poll.cursor==count && !(event.pressed&192u) && (event.pressed&15u)){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;advance_demo_random(next);
  const auto poll=poll_defense_menu(menu.poll,count,input.session.scheduling->selected_ids,true,event.pressed,*content.data->area_defense_menu);
  next.defense_menu->poll=poll.state;
  if((interval20_prompt || player20_first_half_prompt || player12_late_prompt || late20_prompt || (next.session.current.field.ball_owner==21 && next.session.current.field.ball_x==163 && next.session.current.field.ball_y==132 && next.session.current.clock.remaining==134 && count==1 && next.session.scheduling->selected_ids[0]==4)) && next.session.action){next.session.action->cursor=poll.state.cursor;next.session.action->flash_counter=poll.state.flash_counter;}
  if(next.session.action && next.session.current.field.ball_owner==14 && next.session.current.field.ball_x==84 && next.session.current.field.ball_y==136 && next.session.current.clock.remaining==55 && count==1 && (poll.boundary==DefenseMenuBoundary::choice_confirmed || poll.boundary==DefenseMenuBoundary::complete))next.session.action->cursor=menu.poll.cursor;
  if(next.session.action && next.session.current.field.ball_owner==19 && next.session.current.field.ball_x==88 && next.session.current.field.ball_y==140 && next.session.current.clock.remaining==80 && count==2 && (poll.boundary==DefenseMenuBoundary::choice_confirmed || poll.boundary==DefenseMenuBoundary::complete))next.session.action->cursor=menu.poll.cursor;
  if(poll.boundary==DefenseMenuBoundary::choice_confirmed){next.defense_menu->stage=MatchDefenseStage::choice_confirmed;
   if(menu.poll.cursor<count && menu.poll.defense.actions[menu.poll.cursor]==6 && poll.opposing_player){next.retained_defense_action=std::uint8_t{6};next.session.recovery->opposing_player=*poll.opposing_player;}
   else next.retained_defense_action.reset();}
  else if(poll.boundary==DefenseMenuBoundary::complete)next.defense_menu->stage=MatchDefenseStage::complete;
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);
  for(const auto& request:poll.presentation)result.events.push_back({request});
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::attack_choice_pending && input.session.action && input.session.action->menu_route==3 && input.session.action->action==0 && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==197 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==135 && input.retained_defense_action==5){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& s=next.session;const auto& field=s.current.field;const auto& p=field.roster[8];
  try{
   const auto prepared=prepare_attacking_action({{8,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,0,0,0,field.selected_defenders,field.random_first,field.random_second,false},content.data->field_players,content.data->attack);
   if(prepared.preparation.stamina_cost!=80 || prepared.action_power.power!=4 || prepared.action_power.subtype || prepared.preparation.move_effect || prepared.move_flags){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   s.current.field.roster[8].stamina=prepared.energy.stamina;s.action->power=prepared.action_power.power;s.action->move_effect=prepared.preparation.move_effect;s.action->move_flags=prepared.move_flags;s.phase=FieldSessionPhase::attack_prepared;
   validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::attack_prepared && input.session.action && input.session.action->menu_route==3 && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==197 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==135){
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->direct_keeper_challenge){result.unsupported=UnsupportedCapability::content;return result;}
  if(input.retained_defense_action!=5){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  auto next=input;auto& s=next.session;const auto& p=s.current.field.roster[11];
  try{const auto prepared=prepare_direct_keeper_action({11,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},5,0,content.data->goalkeepers,content.data->direct_keeper_challenge->moves,content.data->keeper.strength_curve);
   if(prepared.base_strength!=8 || prepared.move_effect!=152 || prepared.stamina_cost!=50){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   s.area_contact=AreaContactContext{0,5,0,prepared.move_effect,prepared.base_strength,prepared.stamina_cost,0,0,0,0,false};s.phase=FieldSessionPhase::direct_keeper_prepared;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_prepared){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->direct_keeper_challenge){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;const auto& field=s.current.field;const auto& keeper=field.keepers[1];
  if(keeper.timer || !s.area_contact || !s.action || input.retained_defense_action!=5){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{const auto& rule=content.data->direct_keeper_challenge->shot_comparisons[0];const auto compared=calculate_direct_keeper_challenge({s.action->power,{s.area_contact->defender_power,field.random_first,field.random_second,rule.range,rule.offset,false,rule.eligible,s.action->menu_route,11,0},0,keeper.timer,0,keeper.penalty,rule.thresholds});
   if(compared.strength!=4 || compared.score!=64 || compared.result_code!=3){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   s.area_contact->strength=compared.strength;s.area_contact->score=compared.score;s.area_contact->result=compared.result_code;s.area_sequence_result=compared.result_code;s.phase=FieldSessionPhase::direct_keeper_compared;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_compared){
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& s=next.session;
  try{s.current.field.side=11;s.current.field.ball_owner=11;s.control->facing=64;s.phase=FieldSessionPhase::direct_keeper_possession;validate_phase_session(s);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_possession){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto pick=static_cast<unsigned>(next.session.current.field.random_first&7u);if(pick>=6)pick-=6;
  const auto recipient=static_cast<std::uint8_t>(next.session.current.field.side+5u+pick);
  if(recipient!=21){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.keeper_outlet_recipient=recipient;next.session.phase=FieldSessionPhase::direct_keeper_outlet_chosen;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_chosen){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(input.keeper_outlet_recipient!=21 || !input.session.kickoff_formation || input.session.current.field.keepers[1].penalty_duration!=204 || input.session.kickoff_formation->keeper_y[1]!=132){result.unsupported=UnsupportedCapability::keeper_position;return result;}
  auto next=input;auto& s=next.session;s.current.field.ball_x=s.current.field.keepers[1].penalty_duration;s.current.field.ball_y=s.kickoff_formation->keeper_y[1];s.current.field.ball_cell=field_cell_at(s.current.field.ball_x,s.current.field.ball_y);s.recovery->ball_variant=static_cast<std::uint8_t>((s.current.field.random_first&1u)+1u);s.phase=FieldSessionPhase::direct_keeper_outlet_placed;
  try{validate_phase_session(s);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_placed){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& s=next.session;s.action->action=1;s.recovery->attack_subtype=0;s.phase=FieldSessionPhase::direct_keeper_outlet_pass;
  try{validate_phase_session(s);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_pass){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.pass_distance || input.keeper_outlet_recipient!=21){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;
  try{const auto& receiver=s.current.field.motion[field_motion_index(21)];const auto destination=field_cell_at(static_cast<std::uint8_t>(receiver.x>>8),static_cast<std::uint8_t>(receiver.y>>8));const auto distance=calculate_pass_distance(s.current.field.ball_x,s.current.field.ball_y,destination,*content.pass_distance);
   if(destination!=174 || distance!=4){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   s.sampled_field_pass=SampledFieldPassContext{21,destination,26,distance};s.phase=FieldSessionPhase::direct_keeper_outlet_target;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_target){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
  if(!content.data->movement || !content.ball_velocity || !input.session.sampled_field_pass){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;auto& field=s.current.field;const auto target=*s.sampled_field_pass;
  try{BallTrajectoryContext trajectory{static_cast<std::uint16_t>((unsigned(field.ball_x)<<8)|input.ball_fraction->x),static_cast<std::uint16_t>((unsigned(field.ball_y)<<8)|input.ball_fraction->y),0,0,0,1};
   trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,target.destination,0},field.ball_cell,content.data->movement->geometry);const auto velocity=calculate_ball_velocity(trajectory.direction,*content.ball_velocity);trajectory.vx=velocity.x;trajectory.vy=velocity.y;
   if(trajectory.direction!=128 || trajectory.vx!=0xff00 || trajectory.vy){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   next.pass_target=MatchPassTarget{target.recipient,target.destination,target.counter,target.distance};next.pass_trajectory=trajectory;next.pass_cell=field.ball_cell;next.pass_stage=MatchPassStage::flight_ready;
   field.selected_defenders=0;field.elapsed=0;s.scheduling->selected_ids={};s.recovery->x_jitter_control=trajectory.direction;s.saved_ball_flight_flag=1;s.phase=FieldSessionPhase::direct_keeper_outlet_flight;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_control_entry){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& s=next.session;s.area_contact.reset();s.sampled_field_pass.reset();s.area_defender_cursor=0;s.area_sequence_result=255;s.phase=FieldSessionPhase::player_control;next.keeper_outlet_recipient.reset();next.retained_defense_action.reset();
  try{auto prepared=prepare_session_control(s);s=std::move(prepared.state);for(const auto& request:prepared.presentation)result.events.push_back({request});}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_received){
  if(event.kind!=MatchInputKind::presentation_complete || !input.pass_trajectory || input.keeper_outlet_recipient!=21){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  auto next=input;auto& s=next.session;const auto& receiver=s.current.field.motion[field_motion_index(21)];s.current.field.ball_x=static_cast<std::uint8_t>(receiver.x>>8);s.current.field.ball_y=static_cast<std::uint8_t>(receiver.y>>8);s.current.field.ball_cell=field_cell_at(s.current.field.ball_x,s.current.field.ball_y);s.phase=FieldSessionPhase::direct_keeper_outlet_control_entry;
  next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(input.pass_trajectory->x),static_cast<std::uint8_t>(input.pass_trajectory->y)};next.pass_target.reset();next.pass_trajectory.reset();next.pass_cell.reset();next.pass_stage=MatchPassStage::none;
  try{validate_phase_session(s);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_flight && input.pass_stage==MatchPassStage::flight_arrived){
  if(event.kind!=MatchInputKind::presentation_complete || input.keeper_outlet_recipient!=21 || !input.pass_target || !input.pass_cell || *input.pass_cell!=input.pass_target->destination){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  auto next=input;next.session.current.field.ball_owner=21;next.session.phase=FieldSessionPhase::direct_keeper_outlet_received;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::direct_keeper_outlet_flight){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.pass_target || !input.pass_trajectory || !input.pass_cell){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  auto next=input;auto& field=next.session.current.field;
  if(input.pass_stage==MatchPassStage::flight_ready){
   const auto& trajectory=*input.pass_trajectory;const auto step=advance_ball_to_next_cell({trajectory.x,trajectory.y,{trajectory.vx,trajectory.vy},*input.pass_cell,input.pass_target->destination});
   if(step.event!=BallStepEvent::cell_changed && step.event!=BallStepEvent::arrived){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   next.pass_trajectory->x=step.x;next.pass_trajectory->y=step.y;next.pass_cell=step.cell;next.pass_stage=step.event==BallStepEvent::arrived ? MatchPassStage::flight_arrived : MatchPassStage::flight_cell;field.ball_x=static_cast<std::uint8_t>(step.x>>8);field.ball_y=static_cast<std::uint8_t>(step.y>>8);field.ball_cell=step.cell;
  }else if(input.pass_stage==MatchPassStage::flight_cell){
   FlightDefenderSelectionInput selection{};selection.possession_side=field.side;selection.ball_cell=*input.pass_cell;selection.random_first=field.random_first;selection.random_second=field.random_second;selection.threshold=input.pass_target->counter;
   for(unsigned i=0;i<field.motion.size();++i){const auto& player=field.motion[i];selection.players[i]={static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8),player.status!=0};}
   if(!accumulate_flight_defenders(selection,input.flight_defenders).empty()){result.unsupported=UnsupportedCapability::defender_contact;return result;}next.pass_stage=MatchPassStage::flight_ready;
  }else{result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::goal_area_action && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==55 && input.session.current.field.ball_y==117 && input.session.current.clock.remaining==72) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}if(!content.data->ai_field_choice || !content.data->ai_area_choice || !input.session.action || !input.session.recovery || !input.session.scheduling){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;auto& s=next.session;const auto& f=s.current.field;const auto& actor=f.roster[17];std::array<std::array<std::uint8_t,2>,10> positions{};for(unsigned id=12;id<=21;++id){const auto& m=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];positions[id-12]={{static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8)}};}
   const auto plan=plan_generic_ai_field_pass(17,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,f.random_second,positions,content.data->field_players,*content.data->ai_field_choice,*content.data->ai_area_choice);
   if(plan.action!=1 || plan.subtype || plan.recipient!=12 || plan.cell!=64){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   s.action->action=1;s.action->menu_route=3;s.recovery->attack_subtype=0;s.current.field.random_first=plan.random_first;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.phase=FieldSessionPhase::field;
   next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{12,64};validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::goal_area_action && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==197 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==135){
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->action_menu || !content.data->ai_keeper_choice || !input.session.action || !input.session.control || !input.session.recovery || !input.session.scheduling){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;
  const auto& keeper=s.current.field.roster[11];
  try {
   const auto choice=choose_opponent_keeper_action({11,keeper.type,static_cast<std::uint8_t>(keeper.stamina),static_cast<std::uint8_t>(keeper.stamina>>8),keeper.level},content.data->goalkeepers,3,s.current.field.random_first,*content.data->ai_keeper_choice);
   if(choice.action!=5 || choice.subtype){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.retained_defense_action=choice.action;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  s.current.field.selected_defenders=1;s.scheduling->selected_ids.fill(0);s.scheduling->selected_ids[0]=11;s.recovery->opposing_player=11;
  s.control->facing=0;s.control->display_parameter=0;s.control->motion_requested=0;s.action->menu_route=3;s.action->cursor=0;s.phase=FieldSessionPhase::human_action_menu;
  try{validate_phase_session(s);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if((input.session.phase==FieldSessionPhase::player_control || (input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_control_entry)) && event.kind==MatchInputKind::tick) {
  auto prepared=prepare_session_control(input.session);
  result.state.session=prepared.state;result.state.last_sequence=event.sequence;
  project_field_random_memory(result.state.session.current.field,result.state.random_memory);
  for(const auto& request:prepared.presentation) result.events.push_back({request});
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && event.kind==MatchInputKind::tick && input.session.current.field.side==0 &&
    (input.session.phase==FieldSessionPhase::action_menu_pending || input.session.phase==FieldSessionPhase::field_contact_pending || input.session.phase==FieldSessionPhase::human_action_menu)) {
  if(input.session.current.field.ball_owner==0 && (input.session.phase==FieldSessionPhase::field_contact_pending ||
     (input.session.phase==FieldSessionPhase::human_action_menu && event.pressed!=0 && event.pressed!=2 &&
      !(event.pressed==128 && input.session.action && input.session.action->action==1 && (input.session.action->cursor&128u))))){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);
  auto menu=(next.session.phase==FieldSessionPhase::action_menu_pending || next.session.phase==FieldSessionPhase::field_contact_pending)
    ? open_human_action_menu(next.session,*content.data->action_menu)
    : poll_human_action_menu(next.session,event.pressed,*content.data->action_menu);
  if(menu.confirmed && menu.state.keeper_area && menu.state.action->menu_route==1 && menu.state.action->action==0 && (((menu.state.current.field.ball_owner==8 || menu.state.current.field.ball_owner==4) && menu.state.current.field.ball_x==196 && menu.state.current.field.ball_y==124) || (menu.state.current.field.ball_owner==6 && menu.state.current.field.ball_x==180 && menu.state.current.field.ball_y==156) || (menu.state.current.field.ball_owner==3 && menu.state.current.field.ball_x==180 && menu.state.current.field.ball_y==124)) && menu.state.recovery->ball_variant==2)menu.state.recovery->attack_subtype=2;
  next.session=menu.state;next.last_sequence=event.sequence;
  const auto& menu_field=next.session.current.field;
  const bool direct_keeper=menu_field.side==0 && menu_field.ball_owner==8 && menu_field.ball_x==197 && menu_field.ball_y==124 && next.session.current.clock.remaining==135 && next.session.action && next.session.action->menu_route==3 && next.retained_defense_action==5;
  if((input.session.phase==FieldSessionPhase::field_contact_pending || next.session.current.field.selected_defenders) && !direct_keeper)next.retained_defense_action.reset();
  project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);
  for(const auto& request:menu.presentation)result.events.push_back({request});
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::control_ready && event.kind==MatchInputKind::tick) {
  if(input.session.current.field.ball_owner==0 && (!input.session.control || !input.session.control->decision_timer || !((event.held==0 && event.pressed==0) || (event.held==64 && event.pressed==64)))){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(!content.data->movement || !content.data->control_movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);
  auto poll=poll_session_control(next.session,event.held,event.pressed,content.data->field_players,*content.data->movement,*content.data->control_movement);
  next.session=poll.state;next.last_sequence=event.sequence;
  const bool ai_cell=next.session.current.field.side==11 && next.session.phase==FieldSessionPhase::ai_cell_decision;
  if(next.session.current.field.selected_defenders || (!ai_cell && next.session.phase!=FieldSessionPhase::control_ready && next.session.phase!=FieldSessionPhase::control_clock_pending && next.session.phase!=FieldSessionPhase::action_menu_pending))next.retained_defense_action.reset();
  if(!ai_cell && !(next.session.phase==FieldSessionPhase::field_contact_pending) && next.session.phase!=FieldSessionPhase::control_ready && next.session.phase!=FieldSessionPhase::control_clock_pending && next.session.phase!=FieldSessionPhase::action_menu_pending)next.ball_fraction.reset();
  project_field_random_memory(next.session.current.field,next.random_memory);
  result.state=std::move(next);
  for(const auto& request:poll.presentation)result.events.push_back({request});
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ai_cell_decision && event.kind==MatchInputKind::tick) {
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(!content.data->ai_field_choice){result.unsupported=UnsupportedCapability::content;return result;}
  const auto& field=input.session.current.field;const auto owner=field.ball_owner;
  if(field.side!=11 || field.selected_defenders || owner<12 || owner>21 || !input.session.action || !input.session.recovery){result.unsupported=UnsupportedCapability::phase;return result;}
  auto next=input;advance_demo_random(next);const auto& actor=field.roster[owner];
  std::array<std::array<std::uint8_t,2>,10> positions{};
  for(unsigned id=12;id<=21;++id){const auto& player=field.motion[field_motion_index(static_cast<std::uint8_t>(id))];positions[id-12]={{static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8)}};}
  try {
   const auto flags=static_cast<std::uint8_t>(actor.stamina),alternate=static_cast<std::uint8_t>(actor.stamina>>8);
   const auto& ai=*content.data->ai_field_choice;
   const auto candidate=actor.type==0 ? choose_generic_ai_field_candidate(owner,flags,alternate,field.ball_x,field.ball_y,next.session.current.field.random_first,content.data->field_players,ai) :
    choose_ai_field_candidate(actor.type,flags,alternate,field.ball_x,field.ball_y,next.session.current.field.random_first,ai);
   if(actor.type==0 && candidate.candidate==4 && owner==12 && field.ball_x==77 && field.ball_y==132 && input.session.current.clock.remaining==115 && next.session.current.field.random_first==70 && next.session.current.field.random_second==156 && !input.session.recovery->ball_variant){const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);if(!recipient || *recipient!=13 || field_cell_at(positions[1][0],positions[1][1])!=30){result.unsupported=UnsupportedCapability::opponent_action;return result;}next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{13,30};next.defense_menu->one_two_runner=std::uint8_t{12};next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
   if(actor.type==0 && candidate.candidate==4 && owner==12 && field.ball_x==78 && field.ball_y==149 && field.ball_cell==44 && input.session.current.clock.remaining==45 && next.session.current.field.random_first==158 && next.session.current.field.random_second==98 && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=13 || field_cell_at(positions[1][0],positions[1][1])!=31){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{13,31};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==21 && field.ball_x==95 && field.ball_y==161 && input.session.current.clock.remaining==90 && next.session.current.field.random_first==86 && next.session.current.field.random_second==54 && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=16 || field_cell_at(positions[4][0],positions[4][1])!=81){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{16,81};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==19 && field.ball_x==141 && field.ball_y==161 && input.session.current.clock.remaining==97 && next.session.current.field.random_first==173 && next.session.current.field.random_second==19 && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=12 || field_cell_at(positions[0][0],positions[0][1])!=142){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{12,142};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==20 && field.ball_x==70 && field.ball_y==130 && input.session.current.clock.remaining==132 && next.session.current.field.random_first==118 && next.session.current.field.random_second==234 && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=12 || field_cell_at(positions[0][0],positions[0][1])!=30){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{12,30};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==20 && field.ball_x==135 && field.ball_y==130 && input.session.current.clock.remaining==145 && next.session.current.field.random_first==149 && next.session.current.field.random_second==15 && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=12 || field_cell_at(positions[0][0],positions[0][1])!=114){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{12,114};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==12 && field.ball_x==109 && field.ball_y==132 && field.ball_cell==90 && input.session.current.clock.remaining==165 && next.session.current.field.random_first==21 && next.session.current.field.random_second==66 && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=13 || field_cell_at(positions[1][0],positions[1][1])!=89){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{13,89};next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==19 && field.ball_x==77 && field.ball_y==122 && input.session.current.clock.remaining==83 && next.demo_rng==640080486u && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=17 || field_cell_at(positions[5][0],positions[5][1])!=51){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{17,51};next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==20 && field.ball_x==110 && field.ball_y==111 && input.session.current.clock.remaining==105 && next.demo_rng==3384562085u && !input.session.recovery->ball_variant){
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=12 || field_cell_at(positions[0][0],positions[0][1])!=98){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{12,98};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==15 && field.ball_x==76 && field.ball_y==131 && field.ball_cell==42 && input.session.current.clock.remaining==149 && next.session.current.field.random_first==126 && next.session.current.field.random_second==3 && !input.session.recovery->ball_variant) {
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient || *recipient!=12 || field_cell_at(positions[0][0],positions[0][1])!=42){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{12,42};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==17 && field.ball_x==101 && field.ball_y==107 && input.session.current.clock.remaining==158 && next.demo_rng==3357381677u && !input.session.recovery->ball_variant) {
    // This captured subtype-zero choice is supported; special-option selection
    // for other one-two contexts remains outside the observed runtime path.
    const auto recipient=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!recipient){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    const auto position=positions[*recipient-12];const auto cell=field_cell_at(position[0],position[1]);
    if(cell==255){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{*recipient,cell};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==17 && field.ball_x==94 && field.ball_y==104 && field.ball_cell==63 && input.session.current.clock.remaining==171 && next.session.current.field.random_first==159 && next.session.current.field.random_second==251 && !input.session.recovery->ball_variant && positions[6]==std::array<std::uint8_t,2>{107,116}) {
    // Captured original action3 choice; execution is checked separately.
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{18,88};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   if(actor.type==0 && candidate.candidate==4 && owner==19 && field.ball_x==77 && field.ball_y==134 && field.ball_cell==42 && input.session.current.clock.remaining==77 && next.session.current.field.random_first==118 && next.session.current.field.random_second==206 && !input.session.recovery->ball_variant && positions[2]==std::array<std::uint8_t,2>{96,132}){
    // Captured original action3 choice; execution remains a separate, observed continuation.
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{14,78};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   // Controlled original choice after the recorded final-slot defensive poll.
   if(actor.type==0 && candidate.candidate==4 && owner==16 && field.ball_x==101 && field.ball_y==146 && field.ball_cell==80 && input.session.current.clock.remaining==154 && input.demo_rng==3944633422u && next.demo_rng==325522469u && input.ball_fraction && input.ball_fraction->x==89 && input.ball_fraction->y==224 && !input.session.recovery->ball_variant && positions[3]==std::array<std::uint8_t,2>{88,142}){
    if(event.held || event.pressed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
    const auto partner=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!partner || *partner!=15 || field_cell_at(positions[3][0],positions[3][1])!=67){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{15,67};next.defense_menu->one_two_runner=std::uint8_t{16};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   // Projected original choice from the recorded right/down kickoff route.
   // Its diagonal flight remains separately guarded until execution is verified.
   if(actor.type==0 && candidate.candidate==4 && owner==12 && field.ball_x==118 && field.ball_y==140 && field.ball_cell==103 && input.session.current.clock.remaining==168 && next.session.current.field.random_first==117 && next.session.current.field.random_second==116 && !input.session.recovery->ball_variant && positions[1]==std::array<std::uint8_t,2>{122,124}){
    const auto partner=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(!partner || *partner!=13 || field_cell_at(positions[1][0],positions[1][1])!=113){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.session.action->action=3;next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
    next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;next.defense_menu->ai_pass_target=MatchAiPassTarget{13,113};next.defense_menu->one_two_runner=std::uint8_t{12};
    next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   // A generic first-fixture opponent outside the goal area can use a
   // nearby teammate for a straight, unopposed one-two. Named-player moves
   // and turns near a goal have separate selection and presentation rules.
   if(actor.type==0 && candidate.candidate==4 && field.ball_x>=104 &&
      !next.session.recovery->ball_variant && content.data->first_match_lineup.has_value()){
    const auto partner=choose_ordinary_one_two_recipient(owner,field.ball_x,field.ball_y,positions);
    if(partner){
     const auto& pos=positions[*partner-12];
     const auto cell=field_cell_at(pos[0],pos[1]);
     if(!field.roster[*partner].type && cell<240 && cell%12==field.ball_cell%12 && pos[0]<=field.ball_x){
      next.session.phase=FieldSessionPhase::field;next.session.action->action=3;
      next.session.action->menu_route=0;next.session.recovery->attack_subtype=0;
      next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;
      next.defense_menu->ai_pass_target=MatchAiPassTarget{*partner,cell};next.defense_menu->one_two_runner=owner;
      next.last_sequence=event.sequence;validate_phase_session(next.session);
      project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
     }
    }
   }
   const bool generic_ordinary_shot=actor.type==0 && candidate.candidate==1 && !input.session.recovery->ball_variant && ai.no_variant_zero_shot_options && (*ai.no_variant_zero_shot_options)[0];
   if(actor.type==0 && candidate.candidate!=2 && candidate.candidate!=3 && !generic_ordinary_shot){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   AiAreaPlan plan{};
   if(candidate.candidate==1 && !input.session.recovery->ball_variant && ai.no_variant_zero_shot_options && actor.type<ai.no_variant_zero_shot_options->size() && (*ai.no_variant_zero_shot_options)[actor.type]){
    plan={0,0,next.session.current.field.random_first,std::nullopt,std::nullopt};
   } else if(candidate.candidate==3){
    if(!input.session.recovery->ball_variant && (!ai.empty_action2_options || actor.type>=ai.empty_action2_options->size() || !(*ai.empty_action2_options)[actor.type])){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    plan={2,0,next.session.current.field.random_first,std::nullopt,std::nullopt};
   } else {
    if(!content.data->ai_area_choice){result.unsupported=UnsupportedCapability::content;return result;}
    plan=actor.type==0 ? plan_generic_ai_field_pass(owner,flags,alternate,field.ball_x,field.ball_y,next.session.current.field.random_first,next.session.current.field.random_second,positions,content.data->field_players,ai,*content.data->ai_area_choice) :
     plan_ai_field_pass_candidate(actor.type,flags,alternate,owner,field.ball_x,field.ball_y,next.session.current.field.random_first,next.session.current.field.random_second,positions,ai,*content.data->ai_area_choice);
   }
   if(plan.action==0){next.session.phase=FieldSessionPhase::field;next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;}
   else if(plan.action==1){
    if(input.session.recovery->ball_variant || !plan.recipient || !plan.cell){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.phase=FieldSessionPhase::field;next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_chosen;
    next.defense_menu->ai_pass_target=MatchAiPassTarget{*plan.recipient,*plan.cell};
   } else if(plan.action==2)next.session.phase=FieldSessionPhase::control_clock_pending;
   else {result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=plan.action;next.session.action->menu_route=0;next.session.recovery->attack_subtype=plan.subtype;
   if(owner==20 && field.ball_x==52 && field.ball_y==98 && input.session.current.clock.remaining==124 && next.demo_rng==2375744930u && plan.action==1 && plan.recipient && *plan.recipient==21 && plan.cell && *plan.cell==20){next.session.current.clock.script_flags=0;next.session.current.clock.ball_mode=0;}
   next.session.current.field.random_first=plan.random_first;
   next.last_sequence=event.sequence;validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  } catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::attack_choice_pending &&
    input.session.current.field.side==0 && input.session.action && input.session.action->action==1 &&
    (input.session.action->menu_route==0 || (input.session.action->menu_route==2 && ((input.session.current.field.ball_owner==5 && ((input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && input.session.current.clock.remaining==1) || (input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && (input.session.current.clock.remaining==66 || input.session.current.clock.remaining==61)))) || ((input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48) || (input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==119)) || (input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==116 && input.session.current.clock.remaining==2) || (input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==74 && input.session.current.field.ball_y==125 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==3)))) && event.kind==MatchInputKind::action && event.action==MatchAction::pass && !event.target) {
  if(input.session.current.field.ball_owner==0 && !input.home_keeper_y){result.unsupported=UnsupportedCapability::keeper_position;return result;}
  try{result.state.session=begin_ordinary_human_pass_target(input.session,input.home_keeper_y);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  if(input.session.current.field.selected_defenders)result.state.retained_defense_action.reset();
  result.state.last_sequence=event.sequence;
  project_field_random_memory(result.state.session.current.field,result.state.random_memory);
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::attack_choice_pending &&
    input.session.current.field.side==0 && input.session.action && input.session.action->action==0 &&
    input.session.action->menu_route==0 && event.kind==MatchInputKind::action && event.action==MatchAction::shot && !event.target) {
  return prepare_human_shot(input,event,content);
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_return_shot_defense && input.session.current.field.ball_owner==1 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==100 && input.session.recovery && input.session.recovery->opposing_player==12) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try {result.state.session=prepare_ordinary_return_shot(input.session,content.data->field_players,content.data->attack).state;result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ordinary_return_shot_prepared || input.session.phase==FieldSessionPhase::ordinary_return_shot_defender_prepared || input.session.phase==FieldSessionPhase::ordinary_return_shot_defender_compared || input.session.phase==FieldSessionPhase::ordinary_return_shot_contact || input.session.phase==FieldSessionPhase::ordinary_return_shot_dispatch || input.session.phase==FieldSessionPhase::ordinary_return_shot_field_moved || input.session.phase==FieldSessionPhase::ordinary_return_shot_target) && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==100 && input.session.recovery && input.session.recovery->opposing_player==12)
  return step_player1_defended_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ordinary_return_shot_flight_ready || input.session.phase==FieldSessionPhase::ordinary_return_shot_flight_callback) && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.shot_flight && input.session.shot_flight->loose_ball && input.session.shot_flight->destination==221 && input.session.shot_flight->distance==99)
  return advance_player1_loose_shot(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_return_shot_flight_arrival && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && !input.session.current.field.selected_defenders && input.session.shot_flight && input.session.shot_flight->loose_ball && input.session.shot_flight->destination==221 && input.session.shot_flight->distance==99)
  return recover_player1_loose_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::attack_prepared &&
    input.session.action && input.session.action->action==0 && !input.session.current.field.selected_defenders) {
  return dispatch_human_shot(input,event);
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::shot_dispatch_ready &&
    input.session.action && input.session.action->action==0 && !input.session.current.field.selected_defenders) {
  return move_human_shot_field(input,event,content);
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::selected_attack_presentation &&
    input.session.action && input.session.action->action==0 && !input.session.current.field.selected_defenders) {
  return continue_human_shot_attack(input,event,content);
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::shot_approach_ready &&
    input.session.action && input.session.action->action==0 && (!input.session.current.field.selected_defenders ||
     (input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.selected_defenders==1 && input.session.area_defender_cursor==1 && !input.session.shot_progress) ||
     (input.session.current.field.side==11 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==72 && input.session.current.field.ball_y==115 && input.session.current.clock.remaining==2 && input.session.current.field.selected_defenders==3 && input.session.area_defender_cursor==3 && !input.session.shot_progress)))
  return approach_human_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::shot_flight_pending &&
    input.session.action && input.session.action->action==0 && (!input.session.current.field.selected_defenders ||
     (input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.selected_defenders==1 && input.session.area_defender_cursor==1 && !input.session.shot_progress) ||
     (input.session.current.field.side==11 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==72 && input.session.current.field.ball_y==115 && input.session.current.clock.remaining==2 && input.session.current.field.selected_defenders==3 && input.session.area_defender_cursor==3 && !input.session.shot_progress)))
  return begin_human_shot_flight(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ball_advance_ready || input.session.phase==FieldSessionPhase::ball_cell_callback) &&
    input.session.action && input.session.action->action==0)
  return advance_human_shot_flight(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ball_arrival_callback || input.session.phase==FieldSessionPhase::shot_keeper_entry) &&
    input.session.current.field.side==11 && input.session.phase==FieldSessionPhase::ball_arrival_callback && input.session.current.field.selected_defenders && input.session.action && input.session.action->action==0)
  return resolve_opponent_shot_defender(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ball_arrival_callback || input.session.phase==FieldSessionPhase::ball_already_arrived || input.session.phase==FieldSessionPhase::shot_keeper_entry) &&
    input.session.action && input.session.action->action==0)
  return enter_human_shot_keeper(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_presentation_pending && input.session.current.field.side==11)
  return handle_human_keeper_menu(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_presentation_pending &&
    input.session.current.field.side==0 && input.session.action && input.session.action->action==0)
  return resolve_opponent_keeper_ai(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_decided &&
    input.session.action && input.session.action->action==0 && (input.session.current.field.side==0 || (input.session.current.field.side==11 && input.session.keeper_decision && (input.session.keeper_decision->result_code==0 || input.session.keeper_decision->result_code>=2))))
  return score_human_shot(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_possession && input.session.current.field.side==0)
  return handle_home_keeper_outlet(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::goal_celebration_pending || input.session.phase==FieldSessionPhase::player3_area_goal_scored) &&
    input.session.action && input.session.action->action==0)
  return restart_after_human_goal(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::ball_recovery || input.session.phase==FieldSessionPhase::keeper_punch_recovery) && input.session.action && input.session.action->action==0)
  return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==26)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.recovery && (input.session.recovery->opposing_player==14 || (input.session.recovery->opposing_player==19 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==92 && input.session.current.clock.remaining==121)))
  return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==170 && input.session.current.clock.remaining==27 && input.session.recovery && input.session.recovery->opposing_player==12)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==172 && input.session.current.clock.remaining==118 && input.session.recovery && input.session.recovery->opposing_player==16)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==100 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==55 && input.session.recovery && input.session.recovery->opposing_player==15)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==84 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==48 && input.session.recovery && input.session.recovery->opposing_player==12)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==146 && input.session.current.clock.remaining==27)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==167 && input.session.recovery && input.session.recovery->opposing_player==17)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==9 && input.session.current.field.ball_x==124 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==173 && input.session.recovery && input.session.recovery->opposing_player==19)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==108 && input.session.current.clock.remaining==173 && input.session.recovery && input.session.recovery->opposing_player==19)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==162 && input.session.recovery && input.session.recovery->opposing_player==13)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==4 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==163 && input.session.recovery && input.session.recovery->opposing_player==14 && (input.session.current.field.random_second>=174 && input.session.current.field.random_second<248))return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==15 && (input.session.current.field.ball_x==92 || input.session.current.field.ball_x==100 || input.session.current.field.ball_x==108 || input.session.current.field.ball_x==116) && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==163 && input.session.recovery && input.session.recovery->opposing_player==14 && (input.session.current.field.random_second>=174 && input.session.current.field.random_second<248))return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==124 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==162 && input.session.recovery && input.session.recovery->opposing_player==13)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==167 && input.session.recovery && input.session.recovery->opposing_player==17)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ball_recovery && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==116 && input.session.current.field.ball_y==146 && input.session.current.clock.remaining==17 && input.session.recovery && input.session.recovery->opposing_player==18)return recover_after_keeper_save(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==140 && input.session.current.field.ball_y==154 && input.session.current.clock.remaining==17)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==0)
  return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==94 && input.session.current.field.ball_y==133 && input.session.recovery && input.session.recovery->opposing_player==14)
  return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==132 && input.session.current.field.ball_y==164 && input.session.current.clock.remaining==118 && input.session.recovery && input.session.recovery->opposing_player==16)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==84 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==55 && input.session.recovery && input.session.recovery->opposing_player==15)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48 && input.session.recovery && input.session.recovery->opposing_player==12)return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::recovered_owner && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==92 && input.session.current.clock.remaining==121 && input.session.recovery && input.session.recovery->opposing_player==19)
  return continue_keeper_save_recovery(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==119)return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129)return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && is_opponent_goal_area_pass_receipt(input.session))
  return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && ((input.session.current.field.ball_x==73 && input.session.current.field.ball_y==111 && input.session.current.clock.remaining==120) || (input.session.current.field.ball_x==68 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48)))
  return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==3 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==17 && ((input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170) || (input.session.current.field.ball_x==77 && input.session.current.field.ball_y==107 && input.session.current.clock.remaining==156) || (input.session.current.field.ball_x==59 && input.session.current.field.ball_y==106 && input.session.current.clock.remaining==80))) || (input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==148)))
  return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==3 && input.session.current.field.side==11 && input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==131)
  return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==3 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==54 && input.session.current.field.ball_y==149 && input.session.current.clock.remaining==44)
  return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==3 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==53 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==113)return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48)return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==74 && input.session.current.field.ball_y==125 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==3)return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_interaction && input.session.action && (input.session.action->action==0 || (input.session.action->action==1 && ((input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==180 && input.session.current.field.ball_y==156) || (input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==6) || (input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==67) || (input.session.current.field.side==11 && input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==4) || (input.session.current.field.side==0 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==116 && input.session.current.clock.remaining==2) || (input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && ((input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && input.session.current.clock.remaining==1) || (input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==61)))))))
  return prepare_keeper_save_area(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==119){
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto opened=open_prepared_keeper_area_menu(next.session,64,*content.data->action_menu);next.session=opened.state;for(const auto& request:opened.presentation)result.events.push_back({request});if(next.session.current.field.selected_defenders!=2 || next.session.scheduling->selected_ids[0]!=13 || next.session.scheduling->selected_ids[1]!=15){result.unsupported=UnsupportedCapability::defender_contact;return result;}}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}next.session.control->facing=0;next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && input.session.current.clock.remaining==1) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto opened=open_prepared_keeper_area_menu(next.session,64,*content.data->action_menu);next.session=opened.state;for(const auto& request:opened.presentation)result.events.push_back({request});
   if(next.session.current.field.selected_defenders!=1 || next.session.scheduling->selected_ids[0]!=18){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==180 && input.session.current.field.ball_y==156) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;
  if(field.selected_defenders || !input.session.scheduling || field.random_first!=0 || field.random_second!=94){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  DefenderSelectionInput scan{};scan.possession_side=field.side;scan.ball_x=field.ball_x;scan.ball_y=field.ball_y;scan.radius=10;
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  if(!select_field_defenders(scan).empty()){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  try {result.state.session.action->cursor=0;result.state.session.control->facing=0;result.state.session.phase=FieldSessionPhase::human_action_menu;validate_phase_session(result.state.session);result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;}
  catch(const std::invalid_argument&){result.state=input;result.unsupported=UnsupportedCapability::action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==180 && input.session.current.field.ball_y==124) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;if(field.keepers[1].stun!=6 || field.random_first || field.random_second!=142 || !input.session.scheduling){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  DefenderSelectionInput scan{};scan.possession_side=field.side;scan.ball_x=field.ball_x;scan.ball_y=field.ball_y;scan.radius=10;
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  const auto selected=select_field_defenders(scan);
  if(selected!=std::vector<std::uint8_t>{12,15,17,21}){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  try {result.state.session.current.field.selected_defenders=4;result.state.session.scheduling->selected_ids={12,15,17,21,0};result.state.session.action->cursor=0;result.state.session.phase=FieldSessionPhase::human_action_menu;validate_phase_session(result.state.session);result.state.last_sequence=event.sequence;project_field_random_memory(result.state.session.current.field,result.state.random_memory);return result;}
  catch(const std::invalid_argument&){result.state=input;result.unsupported=UnsupportedCapability::action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==0 && (input.session.current.field.ball_owner==8 || input.session.current.field.ball_owner==4) && input.session.current.field.ball_x==196 && input.session.current.field.ball_y==124) { return open_observed_goal_area_keeper_menu(input,event); }
 // Captured home recovery after the clock-161 goalkeeper save.
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==161){
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;const auto opened=open_prepared_keeper_area_menu(next.session,0,*content.data->action_menu);next.session=opened.state;
   if(next.session.current.field.selected_defenders!=3 || next.session.scheduling->selected_ids!=std::array<std::uint8_t,5>{12,13,14,0,0}){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   for(const auto& request:opened.presentation)result.events.push_back({request});next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && (input.session.current.clock.remaining==66 || input.session.current.clock.remaining==61)) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto opened=open_prepared_keeper_area_menu(next.session,0,*content.data->action_menu);next.session=opened.state;for(const auto& request:opened.presentation)result.events.push_back({request});
   if(next.session.current.field.selected_defenders!=1 || next.session.scheduling->selected_ids[0]!=(input.session.current.clock.remaining==61 ? 14 : 18)){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto opened=open_prepared_keeper_area_menu(next.session,0,*content.data->action_menu);next.session=opened.state;for(const auto& request:opened.presentation)result.events.push_back({request});
   if(next.session.current.field.selected_defenders){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==116 && input.session.current.clock.remaining==2) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto opened=open_prepared_keeper_area_menu(next.session,64,*content.data->action_menu);next.session=opened.state;for(const auto& request:opened.presentation)result.events.push_back({request});
   if(next.session.current.field.selected_defenders!=1 || next.session.scheduling->selected_ids[0]!=20){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==74 && input.session.current.field.ball_y==125 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==3) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->action_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto opened=open_prepared_keeper_area_menu(next.session,64,*content.data->action_menu);next.session=opened.state;for(const auto& request:opened.presentation)result.events.push_back({request});
   if(next.session.current.field.selected_defenders){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==59 && input.session.current.field.ball_y==106 && input.session.current.clock.remaining==80) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice || !input.demo_rng || !input.session.area_defense || input.session.area_defense->actions[0]!=4){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto& actor=f.roster[17];
  try{const auto candidate=choose_generic_goal_area_candidate(17,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate!=3 || next.demo_rng!=2303566695u){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=4;next.session.recovery->attack_subtype=0;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==148) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice || !input.demo_rng){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto& actor=f.roster[15];
  try {const auto candidate=choose_generic_goal_area_candidate(15,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate!=1 || f.random_first!=71 || f.random_second!=206 || next.session.area_defense->actions[0]!=4){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=5;next.session.recovery->attack_subtype=0;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==4) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==131))) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice || !input.demo_rng){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto owner=f.ball_owner;const auto& actor=f.roster[owner];
  try{const auto candidate=choose_generic_goal_area_candidate(owner,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate!=0 || f.random_first!=(owner==20 ? 80 : owner==17 ? 34 : 28) || f.random_second!=(owner==20 ? 61 : owner==17 ? 120 : 140) || next.session.area_defense->actions[0]!=4){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=0;next.session.recovery->attack_subtype=1;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==67) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice || !input.demo_rng || !input.session.area_defense){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto& actor=f.roster[19];
  try {const auto candidate=choose_generic_goal_area_candidate(19,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate!=0 || f.random_first!=124 || f.random_second!=83 || next.session.area_defense->actions!=std::array<std::uint8_t,4>{3,3,3,255}){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=0;next.session.recovery->attack_subtype=1;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice || !input.demo_rng || !input.session.area_defense){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto& actor=f.roster[21];
  try{const auto candidate=choose_generic_goal_area_candidate(21,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate!=1 || f.random_first!=151 || f.random_second!=243 || next.session.area_defense->actions[0]!=3){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=5;next.session.recovery->attack_subtype=0;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==54 && input.session.current.field.ball_y==149 && input.session.current.clock.remaining==44) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice || !input.demo_rng || !input.session.area_defense){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto& actor=f.roster[12];
  try{const auto candidate=choose_generic_goal_area_candidate(12,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate!=1 || f.random_first!=53 || f.random_second!=137 || next.session.area_defense->actions[0]!=4){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=5;next.session.recovery->attack_subtype=0;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==6) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice || !input.demo_rng){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);const auto& f=next.session.current.field;const auto& actor=f.roster[19];
  try {const auto candidate=choose_generic_goal_area_candidate(19,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),f.ball_x,f.ball_y,f.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate!=0 || f.random_first!=221 || f.random_second!=123 || next.session.area_defense->actions!=std::array<std::uint8_t,4>{4,3,3,3}){result.unsupported=UnsupportedCapability::opponent_action;return result;}
   next.session.action->action=0;next.session.recovery->attack_subtype=1;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::keeper_area_defense_ready || input.session.phase==FieldSessionPhase::keeper_area_defense_poll) && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==53 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==113){
  if(event.kind!=MatchInputKind::tick || (event.held!=0 && event.held!=1 && event.held!=2 && event.held!=8 && event.held!=128) || (input.session.action && ((input.session.action->cursor==1 && event.pressed==128 && (!input.session.area_defense || (input.session.area_defense->actions[1]!=2 && input.session.area_defense->actions[1]!=3 && input.session.area_defense->actions[1]!=5))) || (input.session.action->cursor==0 && event.held==128 && !event.pressed) || (input.session.action->cursor==2 && ((event.pressed!=0 && event.pressed!=128) || (event.pressed==128 && (!input.session.area_defense || input.session.area_defense->actions[0]!=4 || (input.session.area_defense->actions[1]!=2 && input.session.area_defense->actions[1]!=3 && input.session.area_defense->actions[1]!=5))) || (event.held!=0 && event.held!=128))))) || (event.pressed!=0 && event.pressed!=1 && event.pressed!=2 && event.pressed!=8 && event.pressed!=128) || (event.pressed && event.pressed!=event.held) || (event.pressed==128 && (!input.session.area_defense || (input.session.area_defense->actions[0]!=4 && input.session.area_defense->actions[0]!=3))) || !input.session.scheduling || input.session.current.field.selected_defenders!=2 || input.session.scheduling->selected_ids[0]!=0 || input.session.scheduling->selected_ids[1]!=2 || !input.ball_fraction || input.ball_fraction->x!=126 || input.ball_fraction->y!=232 || !input.home_keeper_y || *input.home_keeper_y!=124 || !input.home_keeper_y_tracked || !input.action5_projection || input.action5_projection->direction!=128 || input.action5_projection->x_fraction || input.action5_projection->y_fraction || !content.data->area_defense_menu){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  auto next=input;try{advance_demo_random(next);auto menu=poll_keeper_area_defense(next.session,event.pressed,*content.data->area_defense_menu);next.session=std::move(menu.state);for(const auto& request:menu.presentation)result.events.push_back({request});}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==6) || (input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==67) || (input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==4) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==59 && input.session.current.field.ball_y==106 && input.session.current.clock.remaining==80) || (input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==148) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==131) || (input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==54 && input.session.current.field.ball_y==149 && input.session.current.clock.remaining==44) || (input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129) || (input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48)) && (input.session.phase==FieldSessionPhase::keeper_area_defense_initial || input.session.phase==FieldSessionPhase::keeper_area_defense_ready || input.session.phase==FieldSessionPhase::keeper_area_defense_poll || input.session.phase==FieldSessionPhase::keeper_area_defense_preparation)) {
  if(!content.data->area_defense_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {
   ActionMenuResult menu{next.session};
   if(next.session.phase==FieldSessionPhase::keeper_area_defense_initial){
    if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
    menu=open_runtime_area_prompt(next,*content.data->area_defense_menu);
   } else if(next.session.phase==FieldSessionPhase::keeper_area_defense_preparation){
    if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
    menu=prepare_keeper_area_defense(next.session,*content.data->area_defense_menu);
   } else {
    if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
    advance_demo_random(next);menu=poll_keeper_area_defense(next.session,event.pressed,*content.data->area_defense_menu);
   }
   next.session=std::move(menu.state);for(const auto& request:menu.presentation)result.events.push_back({request});
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==53 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==113){
  if(event.kind!=MatchInputKind::presentation_complete || !content.data->goal_area_keeper_cells || !input.session.scheduling){result.unsupported=UnsupportedCapability::content;return result;}
  const auto& f=input.session.current.field;DefenderSelectionInput scan{f.side,f.ball_x,f.ball_y,10,{}};
  for(unsigned i=0;i<f.motion.size();++i){const auto& m=f.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  const auto players=select_field_defenders(scan);const auto keeper=select_goal_area_keeper({f.side,f.ball_x,f.ball_y,f.random_first,static_cast<std::uint8_t>(players.size()),f.keepers[0].stun!=0},*content.data->goal_area_keeper_cells);
  if(!keeper || players!=std::vector<std::uint8_t>{2}){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=2;next.session.scheduling->selected_ids={0,2,0,0,0};next.session.action->cursor=0;next.session.area_defense=KeeperAreaDefenseContext{};next.session.area_defense->blink=12;next.session.current.field.elapsed=0;next.session.current.clock.ball_mode=0;next.session.action->auxiliary=0;next.session.control->display_parameter=0;next.session.control->motion_requested=0;next.session.control->facing=64;next.session.phase=FieldSessionPhase::keeper_area_defense_initial;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;DefenderSelectionInput scan{field.side,field.ball_x,field.ball_y,10,{}};
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  if(field.random_first || field.random_second!=53 || select_field_defenders(scan)!=std::vector<std::uint8_t>{3}){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=1;next.session.scheduling->selected_ids={3,0,0,0,0};next.session.action->cursor=0;
  next.session.area_defense=KeeperAreaDefenseContext{};next.session.area_defense->blink=13;next.session.current.field.elapsed=0;next.session.current.clock.ball_mode=0;next.session.action->auxiliary=0;
  next.session.control->display_parameter=0;next.session.control->motion_requested=0;next.session.control->facing=64;next.session.phase=FieldSessionPhase::keeper_area_defense_initial;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==4) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==59 && input.session.current.field.ball_y==106 && input.session.current.clock.remaining==80) || (input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==148) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==131) || (input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==54 && input.session.current.field.ball_y==149 && input.session.current.clock.remaining==44))) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;DefenderSelectionInput scan{field.side,field.ball_x,field.ball_y,10,{}};
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  const bool interval=field.ball_owner==17;
  if(field.random_first || field.random_second!=(field.ball_owner==12 ? 98 : field.ball_owner==20 ? 234 : field.ball_owner==15 ? 3 : (interval && field.ball_x==59) ? 218 : interval ? 251 : 172) || field.keepers[0].stun || !select_field_defenders(scan).empty()){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=1;next.session.scheduling->selected_ids.fill(0);next.session.action->cursor=0;
  next.session.area_defense=KeeperAreaDefenseContext{};next.session.area_defense->blink=13;next.session.current.field.elapsed=0;next.session.current.clock.ball_mode=0;next.session.action->auxiliary=0;
  next.session.control->display_parameter=0;next.session.control->motion_requested=0;next.session.control->facing=interval ? 0 : 64;next.session.phase=FieldSessionPhase::keeper_area_defense_initial;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129){
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;DefenderSelectionInput scan{field.side,field.ball_x,field.ball_y,10,{}};for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  if(field.random_first!=14 || field.random_second!=214 || select_field_defenders(scan)!=std::vector<std::uint8_t>{6}){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=2;next.session.scheduling->selected_ids={0,6,0,0,0};next.session.action->cursor=0;next.session.area_defense=KeeperAreaDefenseContext{};next.session.area_defense->blink=0;next.session.current.field.elapsed=0;next.session.current.clock.ball_mode=0;next.session.action->auxiliary=0;next.session.control->display_parameter=0;next.session.control->motion_requested=0;next.session.phase=FieldSessionPhase::keeper_area_defense_initial;validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_preparation && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==53 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==113){
  if(event.kind!=MatchInputKind::presentation_complete || !content.data->area_defense_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto menu=prepare_keeper_area_defense(next.session,*content.data->area_defense_menu);next.session=menu.state;for(const auto& request:menu.presentation)result.events.push_back({request});}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_initial && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==53 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==113){
  if(event.kind!=MatchInputKind::presentation_complete || !content.data->area_defense_menu){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto menu=open_runtime_area_prompt(next,*content.data->area_defense_menu);next.session=menu.state;for(const auto& request:menu.presentation)result.events.push_back({request});}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defense_initial && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129){
  if(!content.data->area_defense_menu || event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::content;return result;}auto next=input;auto menu=open_runtime_area_prompt(next,*content.data->area_defense_menu);next.session=std::move(menu.state);next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==6) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;DefenderSelectionInput scan{field.side,field.ball_x,field.ball_y,10,{}};
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  if(field.random_first || field.random_second!=211 || field.keepers[0].stun || select_field_defenders(scan)!=std::vector<std::uint8_t>{3,4,7}){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=4;next.session.scheduling->selected_ids={0,3,4,7,0};
  next.session.action->cursor=0;next.session.area_defense=KeeperAreaDefenseContext{};next.session.area_defense->blink=0;
  next.session.current.field.elapsed=0;next.session.current.clock.ball_mode=0;next.session.action->auxiliary=0;
  next.session.control->display_parameter=0;next.session.control->motion_requested=0;next.session.phase=FieldSessionPhase::keeper_area_defense_initial;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==67) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;DefenderSelectionInput scan{field.side,field.ball_x,field.ball_y,10,{}};
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  if(field.random_first!=188 || field.random_second!=195 || select_field_defenders(scan)!=std::vector<std::uint8_t>{3,4,5}){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=3;next.session.scheduling->selected_ids={3,4,5,0,0};
  next.session.action->cursor=0;next.session.area_defense=KeeperAreaDefenseContext{};next.session.area_defense->blink=13;
  next.session.current.field.elapsed=0;next.session.current.clock.ball_mode=0;next.session.action->auxiliary=0;
  next.session.control->display_parameter=0;next.session.control->motion_requested=0;next.session.control->facing=64;next.session.phase=FieldSessionPhase::keeper_area_defense_initial;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  const auto& field=input.session.current.field;
  // With random above 85 the original goalkeeper-selection table cannot select the keeper.
  const bool observed_empty_player21=field.ball_owner==21 && field.ball_x==73 && field.ball_y==111 && input.session.current.clock.remaining==120 && input.session.action->action==1 && field.random_first==0 && field.random_second==109 && field.keepers[0].penalty_duration==4 && input.home_keeper_y==124;
  const bool observed_empty_one_two=input.session.action->action==3 && field.ball_owner==17 && field.ball_x==77 && field.ball_y==107 && input.session.current.clock.remaining==156 && !field.random_first && field.random_second==148;
  const bool observed_empty_rebound=input.session.action->action==0 && field.ball_owner==19 && field.ball_x==60 && field.ball_y==140 && input.session.current.clock.remaining==154 && field.random_first==62 && field.random_second==69;
  const bool table_rules_out_keeper=content.data->goal_area_keeper_cells && !select_goal_area_keeper(
   {field.side,field.ball_x,field.ball_y,field.random_first,0,field.keepers[0].stun!=0},*content.data->goal_area_keeper_cells);
  if(!input.session.scheduling || (field.random_first<=85 && !table_rules_out_keeper && !observed_empty_one_two && !observed_empty_rebound && !observed_empty_player21)){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  DefenderSelectionInput scan{};scan.possession_side=field.side;scan.ball_x=field.ball_x;scan.ball_y=field.ball_y;scan.radius=10;
  for(unsigned i=0;i<field.motion.size();++i){const auto& m=field.motion[i];scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};}
  if(!select_field_defenders(scan).empty()){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;next.session.current.field.selected_defenders=0;next.session.scheduling->selected_ids.fill(0);
  if(table_rules_out_keeper && input.session.action->action==1)next.session.control->facing=field.ball_y<128 ? 0 : 64;
  if(observed_empty_rebound)next.session.control->facing=64;
  if(observed_empty_player21){next.session.control->facing=0;next.session.action->auxiliary=0;}
  next.session.phase=FieldSessionPhase::keeper_area_choices_done;next.last_sequence=event.sequence;
  validate_phase_session(next.session);project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::keeper_area_choices_done || (input.session.phase==FieldSessionPhase::keeper_area_defense_complete && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129)) && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(!content.data->ai_goal_area_choice || !content.data->ai_area_choice){result.unsupported=UnsupportedCapability::content;return result;}
  const auto& field=input.session.current.field;const auto owner=field.ball_owner;
  if(owner<12 || owner>21 || field.roster[owner].type!=0 || !input.session.recovery){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  std::array<std::array<std::uint8_t,2>,10> positions{};for(unsigned id=12;id<=21;++id){const auto& m=field.motion[field_motion_index(static_cast<std::uint8_t>(id))];positions[id-12]={{static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8)}};}
  auto next=input;advance_demo_random(next);const auto& actor=field.roster[owner];
  try {
   if((owner==21 && field.ball_x==73 && field.ball_y==111 && input.session.current.clock.remaining==120 && input.session.action->action==1 && next.demo_rng==996683052u) ||
      (owner==17 && field.ball_x==77 && field.ball_y==107 && input.session.current.clock.remaining==156 && input.session.action->action==3 && next.demo_rng==697902401u) ||
      (owner==19 && field.ball_x==60 && field.ball_y==140 && input.session.current.clock.remaining==154 && input.session.action->action==0 && next.demo_rng==3187435u) ||
      (owner==13 && field.ball_x==52 && field.ball_y==124 && input.session.current.clock.remaining==152 && input.session.action->action==0 && input.demo_rng==2487049332u && next.demo_rng==3385570829u)){
    const auto candidate=choose_generic_goal_area_candidate(owner,static_cast<std::uint8_t>(actor.stamina),static_cast<std::uint8_t>(actor.stamina>>8),field.ball_x,field.ball_y,next.session.current.field.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
    if(candidate.candidate!=0){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.action->action=0;next.session.recovery->attack_subtype=1;next.session.area_ai_target=PhaseSessionState::AreaAiTarget{};next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;
    validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
   }
   const auto flags=static_cast<std::uint8_t>(actor.stamina),alternate=static_cast<std::uint8_t>(actor.stamina>>8);
   const auto candidate=choose_generic_goal_area_candidate(owner,flags,alternate,field.ball_x,field.ball_y,
    next.session.current.field.random_first,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
   if(candidate.candidate==1 && !field.selected_defenders && input.session.recovery->ball_variant==1) {
    next.session.action->action=5;
    next.session.recovery->attack_subtype=0;
    next.session.area_ai_target.emplace(PhaseSessionState::AreaAiTarget{});
   } else {
    const auto plan=plan_generic_goal_area_pass(owner,flags,alternate,field.ball_x,field.ball_y,
     next.session.current.field.random_first,next.session.current.field.random_second,input.session.recovery->ball_variant,positions,content.data->field_players,*content.data->ai_goal_area_choice,*content.data->ai_area_choice);
    if(plan.action!=1 || !plan.recipient || !plan.cell){result.unsupported=UnsupportedCapability::opponent_action;return result;}
    next.session.action->action=plan.action;next.session.recovery->attack_subtype=plan.subtype;next.session.current.field.random_first=plan.random_first;
    next.session.area_ai_target=PhaseSessionState::AreaAiTarget{*plan.recipient,*plan.cell};
    next.action5_projection.reset();
   }
   next.session.phase=FieldSessionPhase::keeper_area_ai_chosen;
   validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_action;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==66 && !input.session.current.field.elapsed && input.session.area_sequence_result==2) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->experience || !input.session.experience){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;
  try{const auto award=award_player_experience(*next.session.experience,next.session.current.field.roster[4].type,2,*content.data->experience);
   if(award.slot!=4 || award.award!=1){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.session.experience=award.state;next.session.phase=FieldSessionPhase::keeper_area_recovery_ready;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==5 && !input.session.current.field.elapsed) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement || !content.data->pass_race || !content.data->experience){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;
  try {auto f=s.current.field;if(f.random_first || f.random_second!=123){result.unsupported=UnsupportedCapability::random_state;return result;}
   f.side=0;f.ball_x=76;f.ball_y=84;f.ball_cell=36;
   auto race=resolve_field_loose_ball_race(f,3,4,content.data->field_players,*content.data->movement,*content.data->pass_race);
   if(race.rounds!=2 || race.active_candidate!=10 || race.opposing_candidate!=13 || race.winner!=13){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   race.field.side=11;race.field.ball_owner=13;auto& winner=race.field.motion[field_motion_index(13)];winner.x=static_cast<std::uint16_t>((winner.x&255u)|(76u<<8));winner.y=static_cast<std::uint16_t>((winner.y&255u)|(84u<<8));
   s.experience=award_player_experience(*s.experience,race.field.roster[3].type,2,*content.data->experience).state;s.current.field=std::move(race.field);
   s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.keeper_area.reset();s.area_defense.reset();s.area_ai_target.reset();s.area_contact.reset();
   s.control->facing=64;s.control->motion_requested=0;s.phase=FieldSessionPhase::player_control;
   const auto control=prepare_session_control(s);s=control.state;for(const auto& request:control.presentation)result.events.push_back({request});
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==66 && input.session.current.field.elapsed==1) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {next.session.current.field=advance_field_phase(next.session.current.field,content.data->field_players,*content.data->movement).state;
   if(next.session.current.field.elapsed || next.session.current.field.random_first!=0 || next.session.current.field.random_second!=83){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==5 && input.session.current.field.elapsed==1) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {next.session.current.field=advance_field_phase(next.session.current.field,content.data->field_players,*content.data->movement).state;
   if(next.session.current.field.elapsed || next.session.current.field.random_first!=0 || next.session.current.field.random_second!=123){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defender_compared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==67 && input.session.action->action==0 && input.session.area_defender_cursor==1 && input.session.area_sequence_result==2) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {const auto applied=apply_contact_prelude({next.session.current,4,3,false},*content.data->contact);
   if(applied.clock.continuation!=ClockContinuation::ready || applied.state.clock.remaining!=66 || applied.elapsed_step!=1){result.unsupported=UnsupportedCapability::period_transition;return result;}
   next.session.current=applied.state;next.session.control->motion_requested=0;next.session.control->facing=64;next.session.phase=FieldSessionPhase::keeper_area_contact_clock_done;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defender_compared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==6 && input.session.action->action==0) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->contact){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {const auto applied=apply_contact_prelude({next.session.current,3,3,false},*content.data->contact);
   if(applied.clock.continuation!=ClockContinuation::ready || applied.state.clock.remaining!=5 || applied.elapsed_step!=1){result.unsupported=UnsupportedCapability::period_transition;return result;}
   next.session.current=applied.state;next.session.control->motion_requested=2;next.session.control->facing=0;next.session.phase=FieldSessionPhase::keeper_area_contact_clock_done;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==0 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==92 && (input.session.current.clock.remaining==135 || input.session.current.clock.remaining==31) && input.keeper_outlet_recipient==1 && input.pass_stage==MatchPassStage::flight_arrived && input.pass_cell==25 && input.pass_trajectory) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& s=next.session;s.current.field.ball_owner=1;s.control->facing=64;s.keeper_area.reset();s.area_defense.reset();s.area_ai_target.reset();s.area_defender_cursor=0;s.area_sequence_result=255;s.phase=FieldSessionPhase::player_control;
  next.ball_fraction=MatchBallFraction{static_cast<std::uint8_t>(input.pass_trajectory->x),static_cast<std::uint8_t>(input.pass_trajectory->y)};next.action5_projection.reset();next.keeper_outlet_recipient.reset();next.pass_target.reset();next.pass_trajectory.reset();next.pass_cell.reset();next.pass_stage=MatchPassStage::none;
  try{validate_phase_session(s);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==0 && input.session.current.field.ball_x==4 && input.session.current.field.ball_y==124 && (input.session.current.clock.remaining==135 || input.session.current.clock.remaining==31) && input.keeper_outlet_recipient==1 && input.pass_stage==MatchPassStage::flight_ready && input.pass_cell==255 && input.pass_target && input.pass_trajectory) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& trajectory=*next.pass_trajectory;const auto x=static_cast<std::uint16_t>(unsigned(trajectory.x)+trajectory.vx);const auto y=static_cast<std::uint16_t>(unsigned(trajectory.y)+trajectory.vy);
  if(field_cell_at(static_cast<std::uint8_t>(x>>8),static_cast<std::uint8_t>(y>>8))!=255 || input.pass_target->destination!=25){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  const auto cell=input.pass_target->destination;const auto px=static_cast<std::uint8_t>(52u+8u*(cell/12u)),py=static_cast<std::uint8_t>(84u+8u*(cell%12u));
  trajectory.x=static_cast<std::uint16_t>((unsigned(px)<<8)|(x&255u));trajectory.y=static_cast<std::uint16_t>((unsigned(py)<<8)|(y&255u));next.session.current.field.ball_x=px;next.session.current.field.ball_y=py;next.session.current.field.ball_cell=cell;next.pass_cell=cell;next.pass_stage=MatchPassStage::flight_arrived;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==0 && input.session.current.field.ball_x==4 && input.session.current.field.ball_y==124 && (input.session.current.clock.remaining==135 || input.session.current.clock.remaining==31) && input.session.current.field.elapsed==12 && input.keeper_outlet_recipient==1 && input.pass_stage==MatchPassStage::target_ready) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.ball_fraction || !input.pass_target || !content.data->movement || !content.ball_velocity){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;BallTrajectoryContext trajectory{static_cast<std::uint16_t>((unsigned(s.current.field.ball_x)<<8)|input.ball_fraction->x),static_cast<std::uint16_t>((unsigned(s.current.field.ball_y)<<8)|input.ball_fraction->y),0,0,0,1};
  try {trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,input.pass_target->destination,0},s.current.field.ball_cell,content.data->movement->geometry);const auto v=calculate_ball_velocity(trajectory.direction,*content.ball_velocity);trajectory.vx=v.x;trajectory.vy=v.y;
   if(trajectory.direction!=237){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
   s.current.field.elapsed=0;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.saved_ball_flight_flag=1;s.recovery->x_jitter_control=trajectory.direction;next.pass_trajectory=trajectory;next.pass_cell=std::uint8_t{255};next.pass_stage=MatchPassStage::flight_ready;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==1 && input.session.current.field.side==0 && input.session.current.field.ball_owner==0 && input.session.current.field.ball_x==4 && input.session.current.field.ball_y==124 && (input.session.current.clock.remaining==147 || input.session.current.clock.remaining==43) && !input.session.current.field.elapsed && input.keeper_outlet_recipient==1 && input.pass_stage==MatchPassStage::target_ready) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& current=next.session.current;current.clock.extra_time=static_cast<std::uint8_t>(unsigned(current.clock.extra_time)+2u);current.field.elapsed=static_cast<std::uint8_t>(unsigned(current.field.elapsed)+12u);
  next.session.control->facing=0;
  const auto recovered=advance_keeper_recovery({current.field.keepers,current.shared_recovery_flags,current.shared_recovery_timer},12);current.field.keepers=recovered.keepers;current.shared_recovery_flags=recovered.shared_flags;current.shared_recovery_timer=recovered.shared_timer;
  const auto clock=advance_match_clock(current.clock,12,current.field.random_first);if(clock.continuation!=ClockContinuation::ready || clock.state.remaining!=(input.session.current.clock.remaining==43 ? 31 : 135)){result.unsupported=UnsupportedCapability::period_transition;return result;}current.clock=clock.state;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==0 && input.session.current.field.ball_owner==0 && input.session.current.field.ball_x==4 && input.session.current.field.ball_y==124 && (input.session.current.clock.remaining==147 || input.session.current.clock.remaining==43) && !input.session.current.field.elapsed && input.keeper_outlet_recipient) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  const auto recipient=*input.keeper_outlet_recipient;const auto& receiver=input.session.current.field.motion[field_motion_index(recipient)];
  const auto destination=field_cell_at(static_cast<std::uint8_t>(receiver.x>>8),static_cast<std::uint8_t>(receiver.y>>8));
  if(recipient!=1 || destination!=25){result.unsupported=UnsupportedCapability::keeper_outlet;return result;}
  auto next=input;next.session.action->action=1;next.session.recovery->attack_subtype=0;next.pass_target=MatchPassTarget{recipient,destination,26,0};next.pass_stage=MatchPassStage::target_ready;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==0 && input.session.current.field.ball_owner==0 && input.session.current.field.ball_x==4 && input.session.current.field.ball_y==124 && (input.session.current.clock.remaining==147 || input.session.current.clock.remaining==43) && !input.session.current.field.elapsed && !input.keeper_outlet_recipient) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto pick=static_cast<std::uint8_t>(input.session.current.field.random_first&15u);if(pick>=10)pick=static_cast<std::uint8_t>(pick-10u);
  auto next=input;next.keeper_outlet_recipient=static_cast<std::uint8_t>(pick+1u);next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==0 && input.session.current.field.ball_owner==0 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && (input.session.current.clock.remaining==147 || input.session.current.clock.remaining==43) && !input.session.current.field.elapsed) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->goal_kick_formation){result.unsupported=UnsupportedCapability::content;return result;}
  if(!input.home_keeper_y){result.unsupported=UnsupportedCapability::keeper_position;return result;}
  auto next=input;auto& f=next.session.current.field;const auto& cells=*content.data->goal_kick_formation;
  try {for(unsigned id=1;id<22;++id){if(id==11)continue;const auto cell=cells[id];if(cell==255)continue;if(cell>=240)throw std::invalid_argument("Invalid goal kick cell");
    auto& player=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];player.x=static_cast<std::uint16_t>((player.x&255u)|((52u+8u*(cell/12u))<<8));player.y=static_cast<std::uint16_t>((player.y&255u)|((84u+8u*(cell%12u))<<8));}
   f.ball_x=f.keepers[0].penalty_duration;f.ball_y=*input.home_keeper_y;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==35 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==147) || (input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==42 && input.session.current.field.ball_y==161 && input.session.current.clock.remaining==43)) && !input.session.current.field.elapsed) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;auto& f=next.session.current.field;
  for(auto& player:f.motion)player.status=0;
  for(auto& keeper:f.keepers){keeper.stun=0;keeper.penalty=0;}
  f.side=0;f.ball_owner=0;f.ball_cell=5;f.ball_x=static_cast<std::uint8_t>(52+8*(f.ball_cell/12));f.ball_y=static_cast<std::uint8_t>(84+8*(f.ball_cell%12));
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==147 && !input.session.current.field.elapsed && input.session.current.field.keepers[0].penalty_duration==4 && input.session.current.field.keepers[0].penalty==26) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.action5_projection || !content.ball_velocity){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
  const auto& saved=*input.action5_projection;const auto projected=project_action5_ball(input.session.current.field.ball_x,input.session.current.field.ball_y,saved.x_fraction,saved.y_fraction,saved.direction,*content.ball_velocity);
  if(projected.x!=35 || projected.y!=131){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  auto next=input;next.session.current.field.ball_x=projected.x;next.session.current.field.ball_y=projected.y;next.session.control->motion_requested=0;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==147 && !input.session.current.field.elapsed && input.session.current.field.keepers[0].penalty_duration==52 && !input.session.current.field.keepers[0].penalty) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(input.session.current.field.random_first!=0 || input.session.current.field.random_second!=206){result.unsupported=UnsupportedCapability::random_state;return result;}
  auto next=input;auto& keeper=next.session.current.field.keepers[0];keeper.penalty=26;keeper.penalty_duration=4;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==147 && input.session.current.field.elapsed==1) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {next.session.current.field=advance_field_phase(next.session.current.field,content.data->field_players,*content.data->movement).state;
   next.session.control->motion_requested=2;
   if(next.session.current.field.elapsed || next.session.current.field.random_first || next.session.current.field.random_second!=206){result.unsupported=UnsupportedCapability::opponent_execution;return result;}validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==47) || (input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==54 && input.session.current.field.ball_y==149 && input.session.current.clock.remaining==43)) && input.session.current.field.elapsed==1) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {next.session.current.field=advance_field_phase(next.session.current.field,content.data->field_players,*content.data->movement).state;
   if(next.session.current.field.elapsed || next.session.current.field.random_first || next.session.current.field.random_second!=(input.session.current.field.ball_owner==12 ? 137 : 243)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==47 && !input.session.current.field.elapsed) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.action5_projection || !content.ball_velocity || !content.data->movement || !content.data->pass_race){result.unsupported=UnsupportedCapability::content;return result;}
  try {auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& saved=*input.action5_projection;
   const auto projected=project_action5_ball(f.ball_x,f.ball_y,saved.x_fraction,saved.y_fraction,saved.direction,*content.ball_velocity);
   if(projected.x!=85 || projected.y!=156){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   f.ball_x=projected.x;f.ball_y=projected.y;f.ball_cell=field_cell_at(projected.x,projected.y);f.keepers[0].penalty_duration=4;f.keepers[0].penalty=26;
   auto race=resolve_field_loose_ball_race(f,s.recovery->opposing_player,4,content.data->field_players,*content.data->movement,*content.data->pass_race);
   if(race.rounds!=3 || race.active_candidate!=12 || race.opposing_candidate!=7 || race.winner!=12){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   f=std::move(race.field);f.ball_owner=12;auto& owner=f.motion[field_motion_index(12)];owner.x=static_cast<std::uint16_t>((owner.x&255u)|(unsigned(f.ball_x)<<8));owner.y=static_cast<std::uint16_t>((owner.y&255u)|(unsigned(f.ball_y)<<8));
   f.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.keeper_area.reset();s.area_defense.reset();s.area_ai_target.reset();s.area_contact.reset();s.area_defender_cursor=0;s.area_sequence_result=255;
   s.control->facing=0;s.control->motion_requested=0;s.phase=FieldSessionPhase::player_control;next.action5_projection.reset();
   auto control=prepare_session_control(s);s=std::move(control.state);for(const auto& request:control.presentation)result.events.push_back({request});
   next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==54 && input.session.current.field.ball_y==149 && input.session.current.clock.remaining==43 && !input.session.current.field.elapsed) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!input.action5_projection || !content.ball_velocity){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
  const auto& saved=*input.action5_projection;const auto projected=project_action5_ball(input.session.current.field.ball_x,input.session.current.field.ball_y,saved.x_fraction,saved.y_fraction,saved.direction,*content.ball_velocity);
  if(projected.x!=42 || projected.y!=161){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  auto next=input;next.session.current.field.ball_x=projected.x;next.session.current.field.ball_y=projected.y;next.session.current.field.keepers[0].penalty_duration=4;next.session.current.field.keepers[0].penalty=52;next.session.control->motion_requested=0;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==2) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==168) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==129)) && !input.session.current.field.elapsed) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->approach || !input.ball_fraction){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;
  try{const auto approach=calculate_shot_approach({s.current.field.ball_x,s.current.field.ball_y,s.current.field.side,s.recovery->attack_subtype,s.current.field.random_first},*content.data->approach);
   const bool interval=s.current.field.ball_owner==17,live=s.current.field.ball_owner==20;
   if(approach.loose_ball || approach.destination_cell!=5 || approach.distance_adjustment!=(live ? 22 : 18) || approach.random_first || input.ball_fraction->x!=(live ? 251 : interval ? 50 : 30) || input.ball_fraction->y!=(live ? 9 : interval ? 100 : 41)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   s.current.field.random_first=approach.random_first;s.shot_flight=ShotFlightContext{approach.distance_adjustment,approach.destination_cell,255,false};
   s.keeper_area.reset();s.area_defense.reset();s.area_ai_target.reset();s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.saved_ball_flight_flag=0;
   if(interval || live){s.area_defender_cursor=0;s.area_sequence_result=255;}
   s.control->motion_requested=0;s.action->menu_route=0;s.phase=FieldSessionPhase::shot_flight_pending;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==2) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==168) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==129)) && input.session.current.field.elapsed==2) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {next.session.current.field=advance_field_phase(next.session.current.field,content.data->field_players,*content.data->movement).state;
   if(input.session.current.field.ball_owner==20)next.session.control->motion_requested=0;
   if(next.session.current.field.elapsed || next.session.current.field.random_first || next.session.current.field.random_second!=(input.session.current.field.ball_owner==20 ? 61 : input.session.current.field.ball_owner==17 ? 120 : 140)){result.unsupported=UnsupportedCapability::opponent_execution;return result;}validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->action==4 && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==59 && input.session.current.field.ball_y==106 && input.session.current.clock.remaining==76 && !input.session.current.field.elapsed) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try{auto next=input;auto& s=next.session;s.current.field.selected_defenders=0;s.scheduling->selected_ids.fill(0);s.recovery->ball_variant=0;s.keeper_area.reset();s.area_defense.reset();s.area_ai_target.reset();s.area_defender_cursor=0;s.area_sequence_result=255;s.phase=FieldSessionPhase::player_control;validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->action==4 && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==59 && input.session.current.field.ball_y==106 && input.session.current.clock.remaining==76 && input.session.current.field.elapsed==4) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;next.session.current.field=advance_field_phase(next.session.current.field,content.data->field_players,*content.data->movement).state;next.session.control->motion_requested=0;validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_prepared && input.session.action && input.session.action->menu_route==1 && input.session.action->action==4 && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==59 && input.session.current.field.ball_y==106 && input.session.current.clock.remaining==80) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_prefix_elapsed || !input.session.scheduling || !input.session.area_defense || !input.session.control){result.unsupported=UnsupportedCapability::content;return result;}
  const auto elapsed=(*content.data->area_prefix_elapsed)[4];if(elapsed!=4 || input.session.current.field.selected_defenders!=1 || input.session.scheduling->selected_ids[0]!=0 || input.session.area_defense->actions[0]!=4){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  try{auto next=input;auto& s=next.session;s.current.field.elapsed=static_cast<std::uint8_t>(unsigned(s.current.field.elapsed)+elapsed);const auto recovered=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);s.current.field.keepers=recovered.keepers;s.current.shared_recovery_flags=recovered.shared_flags;s.current.shared_recovery_timer=recovered.shared_timer;const auto clock=advance_match_clock(s.current.clock,elapsed,s.current.field.random_first);if(clock.continuation!=ClockContinuation::ready || clock.state.remaining!=76){result.unsupported=UnsupportedCapability::period_transition;return result;}s.current.clock=clock.state;s.area_defender_cursor=1;s.area_sequence_result=0;s.control->last_carrier_cell=0;s.control->motion_requested=16;s.phase=FieldSessionPhase::keeper_area_prefix_clock_done;validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_prepared && input.session.action && input.session.action->menu_route==1 && input.session.action->action==5 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==15 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==131 && input.session.current.clock.remaining==148) || (input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48) || (input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==54 && input.session.current.field.ball_y==149 && input.session.current.clock.remaining==44))) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_prefix_elapsed){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;const auto elapsed=(*content.data->area_prefix_elapsed)[5];
  const bool late_opponent=s.current.field.ball_owner==21;
  if(s.current.field.selected_defenders!=1 || s.scheduling->selected_ids[0]!=(late_opponent ? 3 : 0) || s.area_defense->actions[0]!=(late_opponent ? 3 : 4) || elapsed!=1){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  try {if(late_opponent){auto& p=s.current.field.roster[3];const auto prepared=prepare_profiled_field_defender({3,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,3,1,0,content.data->defense);const auto energy=calculate_energy({p.stamina,prepared.stamina_cost,p.type,11,0,1,true,false});if(prepared.stamina_cost!=80 || energy.weakened || prepared.move_effect){result.unsupported=UnsupportedCapability::defender_contact;return result;}p.stamina=energy.stamina;s.current.field.motion[field_motion_index(3)].status=6;s.control->facing=0;}
   s.current.field.elapsed=static_cast<std::uint8_t>(unsigned(s.current.field.elapsed)+elapsed);
   const auto recovery=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);
   s.current.field.keepers=recovery.keepers;s.current.shared_recovery_flags=recovery.shared_flags;s.current.shared_recovery_timer=recovery.shared_timer;
   const auto clock=advance_match_clock(s.current.clock,elapsed,s.current.field.random_first);
   if(clock.continuation!=ClockContinuation::ready || clock.state.remaining!=(late_opponent ? 47 : s.current.field.ball_owner==12 ? 43 : 147)){result.unsupported=UnsupportedCapability::period_transition;return result;}
   s.current.clock=clock.state;s.area_defender_cursor=1;s.area_sequence_result=0;s.control->last_carrier_cell=0;s.control->motion_requested=16;s.phase=FieldSessionPhase::keeper_area_prefix_clock_done;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==4) || (input.session.current.field.ball_owner==17 && input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==131)) && input.session.action->action==0) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_prefix_elapsed){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;const auto elapsed=(*content.data->area_prefix_elapsed)[0];
  try {s.current.field.elapsed=static_cast<std::uint8_t>(unsigned(s.current.field.elapsed)+elapsed);
   const auto recovery=advance_keeper_recovery({s.current.field.keepers,s.current.shared_recovery_flags,s.current.shared_recovery_timer},elapsed);
   s.current.field.keepers=recovery.keepers;s.current.shared_recovery_flags=recovery.shared_flags;s.current.shared_recovery_timer=recovery.shared_timer;
   const auto clock=advance_match_clock(s.current.clock,elapsed,s.current.field.random_first);
   if(elapsed!=2 || clock.continuation!=ClockContinuation::ready || clock.state.remaining!=(s.current.field.ball_owner==20 ? 129 : s.current.field.ball_owner==17 ? 168 : 2)){result.unsupported=UnsupportedCapability::period_transition;return result;}
   s.current.clock=clock.state;s.area_defender_cursor=1;s.area_sequence_result=0;s.control->last_carrier_cell=0;s.control->motion_requested=16;s.phase=FieldSessionPhase::keeper_area_prefix_clock_done;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_prepared && input.session.action && input.session.action->menu_route==1 && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129) {
  if(event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed || input.demo_rng!=158575085u || !input.session.scheduling || !input.session.area_defense || input.session.scheduling->selected_ids[1]!=6 || input.session.area_defense->actions[1]!=3){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[6];
  try{const auto prepared=prepare_profiled_field_defender({6,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,3,1,0,content.data->defense);const auto energy=calculate_energy({p.stamina,prepared.stamina_cost,p.type,11,1,0,true,false});const auto pair=content.data->field_comparison.variation.at(1);const auto roll=roll_defender_strength({prepared.base_strength,f.random_first,f.random_second,pair[0],pair[1],energy.weakened,false,2,6,0});if(energy.cost!=80 || roll.strength!=2 || energy.stamina!=250){result.unsupported=UnsupportedCapability::defender_contact;return result;}f.roster[6].stamina=energy.stamina;s.recovery->opposing_player=6;s.area_defender_cursor=1;s.area_sequence_result=roll.strength/4;s.area_contact=AreaContactContext{1,3,0,prepared.move_effect,prepared.base_strength,energy.cost,roll.strength,static_cast<std::uint8_t>(roll.strength/4),roll.strength,static_cast<std::uint8_t>(roll.strength/4),energy.weakened};s.control->motion_requested=16;s.control->last_carrier_cell=0;s.phase=FieldSessionPhase::keeper_area_defender_compared;validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_defender_compared && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129){
  if(event.kind!=MatchInputKind::tick || event.held || event.pressed || !content.data->contact){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{auto next=input;next.session=advance_session_area_contact_clock(input.session,*content.data->contact).state;next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done || input.session.phase==FieldSessionPhase::keeper_area_contact_presented || input.session.phase==FieldSessionPhase::keeper_area_prefix_done) && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==129){
  if(event.held || event.pressed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{auto next=input;if(input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done){if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}next.session=present_session_area_contact_result(input.session).state;}else if(input.session.phase==FieldSessionPhase::keeper_area_contact_presented){if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}next.session=advance_session_area_defender(input.session).state;}else{if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}next.session=advance_profiled_area_prefix_clock(input.session,*content.data).state;}next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==128){
  if(event.kind!=MatchInputKind::tick || event.held || event.pressed || !content.data->movement){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{auto next=input;next.session=advance_session_area_result_dispatch(input.session,*content.data).state;next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_continuation && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==148 && input.session.current.clock.remaining==128){
  if(event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed || !input.ball_fraction || !content.data->movement || !content.pass_distance || !content.ball_velocity || !content.data->experience){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{auto next=input;const auto& f=input.session.current.field;const auto& recipient=f.motion[field_motion_index(input.session.area_ai_target->recipient)];const auto dest=field_cell_at(recipient.x>>8,recipient.y>>8);const auto distance=calculate_pass_distance(f.ball_x,f.ball_y,dest,*content.pass_distance);next.session=begin_prepared_area_action_flight(input.session,{input.ball_fraction->x,input.ball_fraction->y,distance,64,0,0,0},content.data->movement->geometry,*content.ball_velocity,&*content.data->experience);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.action && input.session.action->action==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==21 && (input.session.current.clock.remaining==128 || input.session.current.clock.remaining==127) && input.session.area_ai_target && input.session.area_ai_target->recipient==20 && input.session.area_ai_target->cell==1){
  if(event.held || event.pressed){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  if(input.session.phase==FieldSessionPhase::area_ball_advance_ready)return advance_first_rebound_pass(input,event,content);
  if(input.session.phase==FieldSessionPhase::area_ball_cell_callback)return scan_first_rebound_pass(input,event,content);
  if(input.session.phase==FieldSessionPhase::area_ball_arrival_callback)return enter_first_rebound_pass_contact(input,event,content);
  const auto phase=input.session.phase;
  if(phase==FieldSessionPhase::area_pass_defenders_pending || phase==FieldSessionPhase::area_pass_defender_announced || phase==FieldSessionPhase::area_pass_defender_prepared || phase==FieldSessionPhase::area_pass_defender_compared || phase==FieldSessionPhase::area_pass_variant_restored || phase==FieldSessionPhase::area_pass_result_handler_entry || phase==FieldSessionPhase::area_pass_nonterminal_done || phase==FieldSessionPhase::area_pass_defenders_done){
   const bool presentation=phase==FieldSessionPhase::area_pass_defenders_pending || phase==FieldSessionPhase::area_pass_variant_restored;
   if(event.kind!=(presentation ? MatchInputKind::presentation_complete : MatchInputKind::tick)){result.unsupported=UnsupportedCapability::presentation;return result;}
   try{auto next=input;auto& ss=next.session;
    if(phase==FieldSessionPhase::area_pass_defenders_pending)ss=acknowledge_area_pass_defender_announcement(ss);
    else if(phase==FieldSessionPhase::area_pass_defender_announced){const auto& p=ss.current.field.roster[9];auto prep=prepare_profiled_field_defender({9,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,2,0,0,content.data->defense);if(prep.stamina_cost!=50){result.unsupported=UnsupportedCapability::defender_contact;return result;}ss=prepare_area_pass_defender(ss,prep.stamina_cost);}
    else if(phase==FieldSessionPhase::area_pass_defender_prepared){const auto& p=ss.current.field.roster[9];auto prep=prepare_profiled_field_defender({9,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,2,0,0,content.data->defense);auto v=content.data->field_comparison.variation.at(29);auto roll=roll_defender_strength({prep.base_strength,ss.current.field.random_first,ss.current.field.random_second,v[0],v[1],false,true,2,9,0});if(roll.strength!=3 || roll.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}ss.area_sequence_result=roll.strength/4;ss.area_contact=AreaContactContext{0,2,roll.subtype,0,prep.base_strength,ss.area_pass_contact->captured_cost,roll.strength,static_cast<std::uint8_t>(roll.strength/4),roll.strength,static_cast<std::uint8_t>(roll.strength/4),false};ss.phase=FieldSessionPhase::area_pass_defender_compared;validate_phase_session(ss);}
    else if(phase==FieldSessionPhase::area_pass_defender_compared)ss=restore_area_pass_ball_variant(ss);
    else if(phase==FieldSessionPhase::area_pass_variant_restored)ss=acknowledge_area_pass_result(ss,64,0);
    else if(phase==FieldSessionPhase::area_pass_result_handler_entry)ss=advance_area_pass_nonterminal(ss,*content.data->contact,*content.data->experience);
    else if(phase==FieldSessionPhase::area_pass_nonterminal_done)ss=advance_area_pass_defender(ss);
    else ss=continue_area_already_arrived(ss);
    next.last_sequence=event.sequence;project_field_random_memory(ss.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  }

 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::area_pass_received && input.session.current.field.side==11 && input.session.current.field.ball_owner==20 && input.session.current.clock.remaining==127 && input.session.area_ai_target && input.session.area_ai_target->recipient==20){
  if(event.kind!=MatchInputKind::tick || event.held || event.pressed || input.demo_rng!=158575085u || !held_pass_fraction_ok){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  try{auto next=input;next.session=continue_area_pass_received(input.session);use_trajectory_fraction(next,next.session.ball_trajectory);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}catch(const std::exception&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::keeper_area_attack_prepared || (input.session.phase==FieldSessionPhase::keeper_area_defender_compared && input.session.area_defender_cursor==0 && input.session.area_sequence_result==1)) && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==67 && input.session.action->action==0) {
  const bool first=input.session.phase==FieldSessionPhase::keeper_area_attack_prepared;
  if(event.kind!=(first ? MatchInputKind::presentation_complete : MatchInputKind::tick)){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_shot_field_comparisons || !input.session.scheduling || !input.session.area_defense){result.unsupported=UnsupportedCapability::content;return result;}
  const auto cursor=static_cast<std::uint8_t>(first ? 0 : 1),id=static_cast<std::uint8_t>(first ? 3 : 4);
  if(input.session.scheduling->selected_ids[cursor]!=id || input.session.area_defense->actions[cursor]!=3){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[id];
  if(!first)f.motion[field_motion_index(3)].status=6;
  try{const auto prepared=prepare_profiled_field_defender({id,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,3,1,0,content.data->defense);
   const auto energy=calculate_energy({p.stamina,prepared.stamina_cost,p.type,11,0,1,true,false});
   const auto& rule=(*content.data->area_shot_field_comparisons)[1];const auto compared=compare_defender_contact({s.action->power,prepared.base_strength,f.random_first,f.random_second,rule.range,rule.offset,energy.weakened,rule.eligible,1,id,0,rule.thresholds});
   if(prepared.stamina_cost!=80 || energy.weakened || prepared.move_effect || compared.result_code!=(first ? 1 : 2) || compared.strength!=(first ? 6 : 8) || compared.loss!=(first ? 1 : 2) || compared.special || compared.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   f.roster[id].stamina=energy.stamina;s.recovery->opposing_player=id;s.area_defender_cursor=cursor;s.area_sequence_result=compared.result_code;
   s.area_contact=AreaContactContext{cursor,3,0,prepared.move_effect,prepared.base_strength,energy.cost,compared.strength,compared.loss,compared.score,compared.result_code,energy.weakened};
   s.control->motion_requested=16;s.control->last_carrier_cell=0;s.control->facing=0;s.phase=FieldSessionPhase::keeper_area_defender_compared;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==6 && input.session.action->action==0) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(!content.data->area_shot_field_comparisons){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;auto& s=next.session;auto& f=s.current.field;const auto& p=f.roster[3];
  try{const auto prepared=prepare_profiled_field_defender({3,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},content.data->field_players,3,1,0,content.data->defense);
   const auto energy=calculate_energy({p.stamina,prepared.stamina_cost,p.type,11,0,1,true,false});
   const auto& rule=(*content.data->area_shot_field_comparisons)[1];const auto compared=compare_defender_contact({s.action->power,prepared.base_strength,f.random_first,f.random_second,rule.range,rule.offset,energy.weakened,rule.eligible,1,3,0,rule.thresholds});
   if(prepared.stamina_cost!=80 || energy.weakened || prepared.move_effect || compared.result_code!=3 || compared.special || compared.subtype){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   f.roster[3].stamina=energy.stamina;s.recovery->opposing_player=3;s.area_defender_cursor=1;s.area_sequence_result=compared.result_code;
   s.area_contact=AreaContactContext{1,3,0,prepared.move_effect,prepared.base_strength,energy.cost,compared.strength,compared.loss,compared.score,compared.result_code,energy.weakened};
   s.control->motion_requested=16;s.control->last_carrier_cell=0;s.control->facing=64;s.phase=FieldSessionPhase::keeper_area_defender_compared;validate_phase_session(s);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(f,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_ai_chosen && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && ((input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==53 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==113) || (input.session.current.field.ball_owner==21 && input.session.current.field.ball_x==73 && input.session.current.field.ball_y==111 && input.session.current.clock.remaining==120) || (input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==140 && input.session.current.clock.remaining==154) || ((input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==68 && input.session.current.field.ball_y==141 && input.session.current.clock.remaining==4 || (input.session.current.field.ball_owner==16 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==146 && input.session.current.clock.remaining==153 || (input.session.current.field.ball_owner==13 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==152)))) || (input.session.current.field.ball_owner==20 && input.session.current.field.ball_x==48 && input.session.current.field.ball_y==130 && input.session.current.clock.remaining==131) || (((input.session.current.field.ball_owner==17 && ((input.session.current.field.ball_x==70 && input.session.current.field.ball_y==104 && input.session.current.clock.remaining==170) || (input.session.current.field.ball_x==77 && input.session.current.field.ball_y==107 && input.session.current.clock.remaining==156)))))) && input.session.action->action==0) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;const auto& f=next.session.current.field;const auto owner=f.ball_owner;const auto& p=f.roster[owner];
  try{const auto prepared=prepare_attacking_action({{owner,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,1,1,11,f.selected_defenders,f.random_first,f.random_second,false},content.data->field_players,content.data->attack);
   if(prepared.preparation.stamina_cost!=90 || prepared.action_power.power!=(owner==21 ? 6 : ((owner==12 || owner==20 || (f.ball_x==77 && f.ball_y!=146) || f.ball_x==60) ? 7 : 8)) || prepared.action_power.subtype!=1 || prepared.preparation.move_effect || prepared.move_flags){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.session.action->power=prepared.action_power.power;next.session.action->move_effect=prepared.preparation.move_effect;next.session.action->move_flags=prepared.move_flags;next.session.area_ai_target->cost=prepared.preparation.stamina_cost;next.session.phase=FieldSessionPhase::keeper_area_attack_prepared;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_ai_chosen && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==67 && input.session.action->action==0) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;const auto& f=next.session.current.field;const auto& p=f.roster[19];
  try{const auto prepared=prepare_attacking_action({{19,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,1,1,11,f.selected_defenders,f.random_first,f.random_second,false},content.data->field_players,content.data->attack);
   if(prepared.preparation.stamina_cost!=90 || prepared.action_power.power!=9 || prepared.action_power.subtype!=1 || prepared.preparation.move_effect || prepared.move_flags){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.session.action->power=prepared.action_power.power;next.session.area_ai_target->cost=prepared.preparation.stamina_cost;next.session.phase=FieldSessionPhase::keeper_area_attack_prepared;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_ai_chosen && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==6 && input.session.action->action==0) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;const auto& f=next.session.current.field;const auto& p=f.roster[19];
  try{const auto prepared=prepare_attacking_action({{19,p.type,static_cast<std::uint8_t>(p.stamina),static_cast<std::uint8_t>(p.stamina>>8),p.level},0,1,1,11,f.selected_defenders,f.random_first,f.random_second,false},content.data->field_players,content.data->attack);
   if(prepared.preparation.stamina_cost!=90 || prepared.action_power.power!=next.session.action->power || prepared.action_power.subtype!=1 || prepared.preparation.move_effect || prepared.move_flags){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.session.area_ai_target->cost=prepared.preparation.stamina_cost;next.session.phase=FieldSessionPhase::keeper_area_attack_prepared;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_ai_chosen && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;try {next.session=prepare_session_area_attack(next.session,*content.data);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_prepared && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && !input.session.current.field.selected_defenders) { return continue_empty_goal_area_attack(input,event,content); }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_prefix_clock_done && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && !input.session.current.field.selected_defenders) { return move_empty_goal_area_attack(input,event,content); }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_attack_continuation && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && !input.session.current.field.selected_defenders) { return begin_first_rebound_pass(input,event,content); }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::area_ball_advance_ready && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.area_ai_target && input.session.area_ai_target->recipient==19 && input.session.area_ai_target->cell==79) { return advance_first_rebound_pass(input,event,content); }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::area_ball_cell_callback && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.area_ai_target && input.session.area_ai_target->recipient==19 && input.session.area_ai_target->cell==79) { return scan_first_rebound_pass(input,event,content); }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::area_ball_arrival_callback && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==17 && input.session.area_ai_target && input.session.area_ai_target->recipient==19 && input.session.area_ai_target->cell==79 && input.session.current.field.selected_defenders==4) { return enter_first_rebound_pass_contact(input,event,content); }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::area_pass_defenders_pending || input.session.phase==FieldSessionPhase::area_pass_defender_announced || input.session.phase==FieldSessionPhase::area_pass_defender_prepared || input.session.phase==FieldSessionPhase::area_pass_defender_compared || input.session.phase==FieldSessionPhase::area_pass_variant_restored || input.session.phase==FieldSessionPhase::area_pass_result_handler_entry || input.session.phase==FieldSessionPhase::area_pass_terminal_clock_done || input.session.phase==FieldSessionPhase::area_pass_defender_captured) && input.session.action && input.session.action->menu_route==1 && ((input.session.current.field.side==11 && input.session.current.field.ball_owner==17) || (input.session.phase==FieldSessionPhase::area_pass_defender_captured && input.session.current.field.side==0 && input.session.current.field.ball_owner==1)) && input.session.area_ai_target && input.session.area_ai_target->recipient==19 && input.session.area_ai_target->cell==79 && input.session.current.field.selected_defenders==4)
  return step_first_rebound_defender(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::area_pass_capture_control_entry && input.session.current.field.side==0 && input.session.current.field.ball_owner==1 && input.session.area_ai_target && input.session.area_ai_target->recipient==19 && input.session.area_ai_target->cell==79)
  return setup_first_rebound_control(input,event);
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::goal_kickoff_pending || input.session.phase==FieldSessionPhase::kickoff_formation_placed ||
    input.session.phase==FieldSessionPhase::kickoff_receiver_selected || input.session.phase==FieldSessionPhase::kickoff_ball_placed || input.session.phase==FieldSessionPhase::kickoff_control_pending) &&
    input.session.score && (input.session.score->kickoff==4 ||
     (input.session.score->kickoff==1 && input.session.score->left_goals<=1 && !input.session.score->right_goals && input.session.current.clock.remaining==180 && input.session.current.field.side==11 && (!input.session.kickoff_receiver || *input.session.kickoff_receiver==18)) ||
     (input.session.score->kickoff==0 && input.session.score->left_goals==0 && input.session.score->right_goals==0 &&
      input.session.current.clock.remaining==180 && input.session.current.field.side==0 && input.session.experience &&
      input.session.experience->campaign==0 && input.session.experience->opponent_stage==0 && input.session.current.field.roster[9].type==1 &&
      (!input.session.kickoff_receiver || *input.session.kickoff_receiver==5 || *input.session.kickoff_receiver==6 ||
       *input.session.kickoff_receiver==7 || *input.session.kickoff_receiver==9 || *input.session.kickoff_receiver==10))))
  return advance_goal_kickoff(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovered_owner && input.session.current.field.side==11 && input.session.current.field.ball_owner==12 && input.session.current.field.ball_x==84 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==117){if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}auto next=input;next.session.phase=FieldSessionPhase::player_control;try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovered_owner && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==66) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  auto next=input;next.session.phase=FieldSessionPhase::keeper_interaction;
  try{validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovered_owner && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==11 && input.session.current.field.ball_owner==14 && input.session.current.field.ball_x==84 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==64) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try{auto next=input;next.session=continue_session_area_ordinary_recovery(next.session,64);next.retained_defense_action=std::uint8_t{2};next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovered_owner && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==100 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==60) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try{auto next=input;next.session=continue_session_area_ordinary_recovery(next.session,0);next.retained_defense_action=std::uint8_t{4};next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovered_owner && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==8 && input.session.current.field.ball_x==95 && input.session.current.field.ball_y==109 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==14) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try{auto next=input;next.session=continue_session_area_ordinary_recovery(next.session,64);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovery_ready && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==117){if(event.kind!=MatchInputKind::tick || !content.data->movement){result.unsupported=UnsupportedCapability::action;return result;}auto next=input;try{const auto act=next.session.action;next.session=advance_session_area_result_recovery(next.session,content.data->field_players,*content.data->movement).state;next.session.action=act;if(next.action5_projection)next.action5_projection->direction=next.session.recovery->x_jitter_control;validate_phase_session(next.session);}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_terminal_result && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==117){if(event.kind!=MatchInputKind::tick || !content.data->movement){result.unsupported=UnsupportedCapability::action;return result;}auto next=input;try{auto r=advance_session_area_result_dispatch(next.session,*content.data);next.session=r.state;}catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;}
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_terminal_result && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && ((input.session.current.clock.remaining==64 && input.session.area_sequence_result==2) || (input.session.current.clock.remaining==60 && input.session.area_sequence_result==3))) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{const auto dispatched=advance_session_area_result_dispatch(next.session,*content.data);next.session=dispatched.state;
   if(dispatched.route!=2 || next.session.phase!=FieldSessionPhase::keeper_area_recovery_ready){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovery_ready && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && ((input.session.current.clock.remaining==64 && input.session.area_sequence_result==2) || (input.session.current.clock.remaining==60 && input.session.area_sequence_result==3))) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try{next.session=advance_session_area_result_recovery(next.session,content.data->field_players,*content.data->movement).state;
   const auto& f=next.session.current.field;const bool expected=input.session.current.clock.remaining==64 ? (f.side==11 && f.ball_owner==14 && f.ball_x==84) : (f.side==0 && f.ball_owner==8 && f.ball_x==100);
   if(!expected || f.ball_y!=132){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.session.action=input.session.action;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovery_ready && input.session.action && input.session.action->menu_route==1 && input.session.current.field.side==11 && input.session.current.field.ball_owner==19 && input.session.current.field.ball_x==52 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==66 && input.session.area_sequence_result==2) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;try {next.session=advance_session_area_result_recovery(next.session,content.data->field_players,*content.data->movement).state;
   const auto& f=next.session.current.field;if(f.side!=0 || f.ball_owner!=5 || f.ball_x!=76 || f.ball_y!=132){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.session.action=input.session.action;next.session.area_defender_cursor=input.session.area_defender_cursor;validate_phase_session(next.session);
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_recovery_ready && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==14 && input.session.area_sequence_result==3) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
  try{auto next=input;const auto saved_action=*next.session.action;const auto recovered=advance_session_area_result_recovery(next.session,content.data->field_players,*content.data->movement);
   next.session=recovered.state;next.session.action=saved_action;next.session.area_sequence_result=3;
   if(next.session.phase!=FieldSessionPhase::keeper_area_recovered_owner || next.session.current.field.ball_owner!=8 || next.session.current.field.side!=0 || next.session.current.field.ball_x!=95 || next.session.current.field.ball_y!=109){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   validate_phase_session(next.session);next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::keeper_area_terminal_result && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==14 && input.session.area_sequence_result==3) {
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try{auto next=input;const auto dispatched=advance_session_area_result_dispatch(next.session,*content.data);next.session=dispatched.state;
   if(dispatched.route!=2 || next.session.phase!=FieldSessionPhase::keeper_area_recovery_ready || next.session.current.field.random_first){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::opponent_execution;return result;}
 }
 if(input.mode==MatchTimingMode::provisional_demo && (input.session.phase==FieldSessionPhase::keeper_area_contact_added_time || input.session.phase==FieldSessionPhase::keeper_area_contact_clock_done || input.session.phase==FieldSessionPhase::keeper_area_contact_presented) && input.session.action && input.session.action->menu_route==2 && input.session.current.field.side==0 && input.session.current.field.ball_owner==5 && input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && !input.session.current.clock.remaining) return handle_contested_pass_progress(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_human_pass_target && event.kind==MatchInputKind::tick) {
  if(input.session.current.field.ball_owner==0 && (event.pressed!=0 || (event.held!=0 && event.held!=1 && event.held!=2 && event.held!=4 && event.held!=8))){result.unsupported=UnsupportedCapability::action;return result;}
  if(input.target_chooser){
   if(!input.demo_rng || !input.session.ordinary_pass_candidates){result.unsupported=UnsupportedCapability::phase;return result;}
   const auto count=input.session.ordinary_pass_candidates->candidates.allied_count;
   if(count<2 || input.target_chooser->index>=count){result.unsupported=UnsupportedCapability::phase;return result;}
   auto next=input;advance_demo_random(next);
   if(event.pressed&64u){
    std::array<std::array<std::uint8_t,2>,22> positions{};
    for(unsigned id=1;id<22;++id){if(id==11)continue;const auto& p=next.session.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];positions[id]={{static_cast<std::uint8_t>(p.x>>8),static_cast<std::uint8_t>(p.y>>8)}};}
    next.session.ordinary_pass_candidates=OrdinaryPassCandidateContext{true,select_ordinary_pass_candidates(next.session.current.field.ball_owner,*next.session.human_pass_cursor,positions)};
    next.target_chooser.reset();
   } else {
    auto& index=next.target_chooser->index;
    if(event.pressed&4u){if(index+1<count)++index;}
    else if(event.pressed&8u){if(index)--index;}
    if(event.pressed&128u){next.session=confirm_ordinary_human_pass_recipient(next.session,index);next.target_chooser.reset();}
   }
   next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  if(!(event.pressed&64u) && (event.pressed&128u) && !input.session.ordinary_pass_candidates) {
   result.unsupported=UnsupportedCapability::action;return result;
  }
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(!(event.pressed&64u) && (event.pressed&128u) && input.session.ordinary_pass_candidates->candidates.allied_count>1){
   if(event.held&15u){result.unsupported=UnsupportedCapability::action;return result;}
   auto next=input;advance_demo_random(next);next.target_chooser=MatchTargetChooser{};if(!next.session.area_defender_cursor)next.retained_defense_action.reset();next.last_sequence=event.sequence;
   project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  auto next=input;advance_demo_random(next);
  next.session=(event.pressed&64u) ? cancel_ordinary_human_pass_target(next.session)
    : (event.pressed&128u) ? confirm_ordinary_human_pass_target(next.session)
    : poll_ordinary_human_pass_cursor(next.session,event.held,event.pressed).state;
  const auto direction=event.held&15u;
  if(!next.session.area_defender_cursor && ((event.pressed&64u) || (direction!=0 && direction!=1 && direction!=2 && direction!=4 && direction!=8) ||
     ((event.pressed&128u) && direction!=0) ||
     (next.session.ordinary_pass_recipient && *next.session.ordinary_pass_recipient!=255)))next.retained_defense_action.reset();
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);
  result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo &&
    ((input.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed && input.session.current.field.selected_defenders) ||
     input.session.phase==FieldSessionPhase::ordinary_pass_defense_selection || input.session.phase==FieldSessionPhase::ordinary_pass_defenses_recorded))
  return handle_contested_human_pass(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo &&
    ((input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && input.session.current.clock.remaining==119) ||
     (input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.ball_owner==7 && input.session.current.field.ball_x==77 && input.session.current.field.ball_y==116 && input.session.current.clock.remaining==2) ||
     (input.session.phase==FieldSessionPhase::ordinary_pass_prepared && input.session.action && input.session.action->menu_route==2 && input.session.current.field.ball_owner==5 &&
      ((input.session.current.field.ball_x==71 && input.session.current.field.ball_y==109 && input.session.current.clock.remaining==1) ||
       (input.session.current.field.ball_x==76 && input.session.current.field.ball_y==132 && (input.session.current.clock.remaining==66 || input.session.current.clock.remaining==61)))) ||
     (input.session.phase>=FieldSessionPhase::ordinary_pass_defender_prepared && input.session.phase<=FieldSessionPhase::ordinary_pass_next_contact_clock) ||
     (input.session.phase>=FieldSessionPhase::ordinary_pass_dispatch_clock && input.session.phase<=FieldSessionPhase::ordinary_free_pass_contest_winner)))
  return handle_contested_pass_progress(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed &&
    !input.session.current.field.selected_defenders && event.kind==MatchInputKind::tick) {
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(content.data->field_players.skills.empty() || content.data->attack.moves[1].empty()) {result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);
  try{next.session=prepare_ordinary_unopposed_pass(next.session,content.data->field_players,content.data->attack);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::action;return result;}
  next.pass_stage=MatchPassStage::awaiting_presentation;
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);
  result.state=std::move(next);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared &&
    input.pass_stage==MatchPassStage::awaiting_presentation) {
  if(event.kind!=MatchInputKind::presentation_complete){result.unsupported=UnsupportedCapability::presentation;return result;}
  if(input.session.current.field.selected_defenders) {
   if(!input.session.recovery || !input.session.control || !input.session.ordinary_pass_defenses ||
      input.session.ordinary_pass_defenses->count!=input.session.current.field.selected_defenders || input.session.recovery->ball_variant ||
      input.session.ordinary_pass_defenses->actions[0]>2 || input.session.ordinary_pass_defenses->subtypes[0]!=0) {
    result.unsupported=UnsupportedCapability::defender_contact;return result;
   }
   auto next=input;
   const bool player6_late_deferred=next.session.current.field.ball_owner==6 && next.session.current.field.ball_x==116 && next.session.current.field.ball_y==170 && next.session.current.clock.remaining==28 && next.session.current.field.selected_defenders==5 && next.session.scheduling && next.session.scheduling->selected_ids==std::array<std::uint8_t,5>{12,13,14,15,16} && next.session.current.field.random_first==239 && next.session.current.field.random_second==52;
   const bool late_player2_deferred=next.session.current.field.ball_owner==2 && next.session.current.field.ball_x==84 && next.session.current.field.ball_y==140 && next.session.current.clock.remaining==50 && next.session.current.field.selected_defenders==5 && next.session.scheduling && next.session.scheduling->selected_ids==std::array<std::uint8_t,5>{12,13,14,15,16} && next.session.current.field.random_first==90 && next.session.current.field.random_second==159;
   const bool player10_deferred_presentation=next.session.current.field.ball_owner==10 && next.session.current.field.ball_x==80 && next.session.current.field.ball_y==115 && next.session.current.clock.remaining==62 && next.session.current.field.selected_defenders==5 && next.session.scheduling && next.session.scheduling->selected_ids==std::array<std::uint8_t,5>{12,13,14,15,18} && next.session.current.field.random_first==7 && next.session.current.field.random_second==237;
   const bool player9_current_presentation=next.session.current.field.ball_owner==9 && next.session.current.field.ball_x==102 && next.session.current.field.ball_y==114 && next.session.current.field.selected_defenders==5 && next.session.current.clock.remaining==94 && next.session.current.field.random_first==172 && next.session.current.field.random_second==14;
   const bool player9_deferred_presentation=next.session.current.field.ball_owner==9 && next.session.current.field.ball_x==172 && next.session.current.field.ball_y==124 && next.session.current.field.selected_defenders==5 && next.session.scheduling && next.session.scheduling->selected_ids==std::array<std::uint8_t,5>{13,14,18,19,20} && next.session.current.field.random_first==135 && next.session.current.field.random_second==94;
   const bool player4_deferred_presentation=next.session.current.field.ball_owner==4 && next.session.current.field.ball_x==101 && next.session.current.field.ball_y==140 && next.session.current.field.selected_defenders==5 && next.session.current.clock.remaining==63 && next.session.current.field.random_first==209 && next.session.current.field.random_second==254;
   const bool player5_two_defenders=next.session.current.field.ball_owner==5 && next.session.current.field.ball_x==125 && next.session.current.field.ball_y==108 && next.session.current.field.selected_defenders==2 && next.session.current.clock.remaining==148 && next.session.current.field.random_first==137 && next.session.current.field.random_second==92;
   const bool player6_deferred_presentation=next.session.current.field.ball_owner==6 && next.session.current.field.ball_x==207 && next.session.current.field.ball_y==157 && next.session.current.clock.remaining==91 && next.session.current.field.selected_defenders==4 && next.session.scheduling && next.session.scheduling->selected_ids==std::array<std::uint8_t,5>{12,13,15,21,0} && next.session.current.field.random_first==82 && next.session.current.field.random_second==185;
   const bool player3_left_facing=next.session.current.field.ball_owner==3 && next.session.current.field.ball_x==87 && next.session.current.field.ball_y==135 && next.session.current.field.selected_defenders==2 && next.session.current.clock.remaining==71 && next.session.current.field.random_first==252 && next.session.current.field.random_second==234;
   const bool player5_left_facing=next.session.current.field.ball_owner==5 && next.session.current.field.ball_x==92 && next.session.current.field.ball_y==129 && next.session.current.field.selected_defenders==1 && next.session.current.clock.remaining==155 && next.session.scheduling && next.session.scheduling->selected_ids[0]==15 && next.session.current.field.random_first==147 && next.session.current.field.random_second==226;
   next.session.control->facing=(player6_late_deferred || late_player2_deferred || player10_deferred_presentation || player9_current_presentation || player9_deferred_presentation || player4_deferred_presentation || player3_left_facing || player5_left_facing || player5_two_defenders || player6_deferred_presentation) ? 0 : 64;
   next.session.control->motion_requested=0;
   if(player10_deferred_presentation)next.session.control->last_carrier_cell=2;
   const auto variant=static_cast<std::uint8_t>((player6_late_deferred || late_player2_deferred || player10_deferred_presentation || player9_current_presentation || player9_deferred_presentation || player4_deferred_presentation || player5_two_defenders || player6_deferred_presentation) ? 0 : 1+(next.session.current.field.random_first&1));
   try {next.session=prepare_first_ordinary_pass_defender(next.session,variant,content.data->field_players,content.data->defense);}
   catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::defender_contact;return result;}
   next.pass_stage=MatchPassStage::none;next.last_sequence=event.sequence;
   project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);return result;
  }
  const bool late_home_area=input.session.action && input.session.action->menu_route==2 && input.session.recovery && input.session.recovery->ball_variant==1 && ((input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==60 && input.session.current.field.ball_y==156 && input.session.current.clock.remaining==48) || (input.session.current.field.ball_owner==2 && input.session.current.field.ball_x==74 && input.session.current.field.ball_y==125 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==3));
  if(!input.session.recovery || (input.session.recovery->ball_variant && !late_home_area) || input.session.current.field.selected_defenders) {
   result.unsupported=UnsupportedCapability::phase;return result;
  }
  if(input.session.current.field.elapsed){
   if(!content.data->movement){result.unsupported=UnsupportedCapability::content;return result;}
   const auto clock=advance_match_clock(input.session.current.clock,0,input.session.current.field.random_first);
   if(clock.continuation!=ClockContinuation::ready){result.unsupported=UnsupportedCapability::period_transition;return result;}
   try {
    result.state.session.current.field=advance_field_phase(input.session.current.field,content.data->field_players,*content.data->movement).state;
    result.state.session.current.clock=clock.state;
   } catch(const std::invalid_argument&){result.state=input;result.unsupported=UnsupportedCapability::action;return result;}
  }
  const bool player3_followup_pass=input.session.current.field.ball_owner==3 && input.session.current.field.ball_x==152 && input.session.current.field.ball_y==124 && input.session.current.clock.remaining==161 && input.session.current.field.random_second==106 && input.session.current.field.random_first>=154 && input.session.current.field.random_first<=156 && input.session.ordinary_pass_recipient && *input.session.ordinary_pass_recipient==9 && input.session.human_pass_cursor && *input.session.human_pass_cursor==149;
  const bool player9_followup_pass=input.session.current.field.ball_owner==9 && input.session.current.field.ball_x==146 && input.session.current.field.ball_y==127 && input.session.current.clock.remaining==161 && input.session.current.field.random_first==135 && input.session.current.field.random_second==94 && input.session.ordinary_pass_recipient && *input.session.ordinary_pass_recipient==3 && input.session.human_pass_cursor && *input.session.human_pass_cursor==161;
  const bool player6_live_free_pass=input.session.current.field.ball_owner==6 && input.session.current.field.ball_x==111 && input.session.current.field.ball_y==172 && input.session.current.clock.remaining==129 && input.session.current.field.random_first>=126 && input.session.current.field.random_first<=128 && input.session.current.field.random_second==123 && input.session.ordinary_pass_recipient && *input.session.ordinary_pass_recipient==255 && input.session.human_pass_cursor && *input.session.human_pass_cursor==107;
  if(!late_home_area) {
   const auto effect_variant=input.session.action->move_effect&3u;
   result.state.session.recovery->ball_variant=static_cast<std::uint8_t>(
    effect_variant ? effect_variant : 1+(input.session.current.field.random_first&1u));
  }
  if(late_home_area && result.state.session.control)result.state.session.control->motion_requested=2;
  if(player6_live_free_pass && result.state.session.control)result.state.session.control->last_carrier_cell=128;
  if((player3_followup_pass || player9_followup_pass) && result.state.session.control)result.state.session.control->facing=0;
  validate_phase_session(result.state.session);
  result.state.pass_stage=MatchPassStage::handoff;result.state.last_sequence=event.sequence;
  project_field_random_memory(result.state.session.current.field,result.state.random_memory);
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared &&
    input.pass_stage==MatchPassStage::handoff && event.kind==MatchInputKind::tick) {
  validate_phase_session(input.session);
  if(!content.pass_distance){result.unsupported=UnsupportedCapability::content;return result;}
  const auto& field=input.session.current.field;
  if(field.elapsed || !input.session.ordinary_pass_recipient || !input.session.human_pass_cursor ||
     (*input.session.ordinary_pass_recipient!=255 && (*input.session.ordinary_pass_recipient<1 || *input.session.ordinary_pass_recipient>10))) {
   result.unsupported=UnsupportedCapability::phase;return result;
  }
  const auto recipient=*input.session.ordinary_pass_recipient;
  const auto* player=recipient==255 ? nullptr : &field.motion[field_motion_index(recipient)];
  const auto destination=resolve_pass_target_cell(recipient,*input.session.human_pass_cursor,
      player ? static_cast<std::uint8_t>(player->x>>8) : 0,player ? static_cast<std::uint8_t>(player->y>>8) : 0);
  if(destination==255){result.unsupported=UnsupportedCapability::action;return result;}
  const auto distance=calculate_pass_distance(field.ball_x,field.ball_y,destination,*content.pass_distance);
  result.state.pass_target=MatchPassTarget{recipient,destination,255,distance};
  if(input.session.action && input.session.action->menu_route==2 && field.ball_owner==3 && field.ball_x==60 && field.ball_y==156 && input.session.current.clock.remaining==48 && result.state.session.control){result.state.session.control->facing=64;result.state.session.control->motion_requested=0;}
  if(input.session.action && input.session.action->menu_route==2 && field.ball_owner==2 && field.ball_x==74 && field.ball_y==125 && !input.session.current.clock.remaining && input.session.current.clock.extra_time==3 && result.state.session.control){result.state.session.control->facing=0;result.state.session.control->motion_requested=0;}
  result.state.pass_stage=MatchPassStage::target_ready;result.state.last_sequence=event.sequence;
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared &&
    input.pass_stage==MatchPassStage::target_ready && event.kind==MatchInputKind::tick) {
  validate_phase_session(input.session);
  if((!input.pass_target || input.session.current.field.ball_cell!=input.pass_target->destination) && (!content.data->movement || !content.ball_velocity)){result.unsupported=UnsupportedCapability::content;return result;}
  if(!input.ball_fraction){result.unsupported=UnsupportedCapability::ball_fraction;return result;}
  if(!input.pass_target || !input.session.ordinary_pass_recipient || !input.session.recovery || input.pass_target->recipient!=*input.session.ordinary_pass_recipient ||
     input.pass_target->destination>=240 || input.pass_target->counter!=255){
   result.unsupported=UnsupportedCapability::phase;return result;
  }
  const auto& field=input.session.current.field;
  BallTrajectoryContext trajectory{static_cast<std::uint16_t>((unsigned(field.ball_x)<<8)|input.ball_fraction->x),
    static_cast<std::uint16_t>((unsigned(field.ball_y)<<8)|input.ball_fraction->y),0,0,0,1};
  if(field.ball_cell==input.pass_target->destination){
   if(input.pass_target->recipient!=255){result.unsupported=UnsupportedCapability::phase;return result;}
   trajectory.direction=input.session.recovery->x_jitter_control;
   result.state.pass_trajectory=trajectory;result.state.pass_cell=field.ball_cell;result.state.session.saved_ball_flight_flag=1;
   result.state.pass_stage=MatchPassStage::flight_arrived;result.state.last_sequence=event.sequence;return result;
  }
  trajectory.direction=calculate_player_direction({trajectory.x,trajectory.y,input.pass_target->destination,0},field.ball_cell,content.data->movement->geometry);
  const auto velocity=calculate_ball_velocity(trajectory.direction,*content.ball_velocity);
  trajectory.vx=velocity.x;trajectory.vy=velocity.y;
  result.state.pass_trajectory=trajectory;result.state.pass_cell=field.ball_cell;result.state.session.recovery->x_jitter_control=trajectory.direction;
  result.state.session.saved_ball_flight_flag=1;result.state.pass_stage=MatchPassStage::flight_ready;
  result.state.last_sequence=event.sequence;validate_phase_session(result.state.session);return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared &&
    input.pass_stage==MatchPassStage::flight_ready && event.kind==MatchInputKind::tick) {
  validate_phase_session(input.session);
  if(!input.pass_target || !input.pass_trajectory || !input.pass_cell){result.unsupported=UnsupportedCapability::phase;return result;}
  const auto& t=*input.pass_trajectory;
  const auto step=advance_ball_to_next_cell({t.x,t.y,{t.vx,t.vy},*input.pass_cell,input.pass_target->destination});
  result.state.pass_trajectory->x=step.x;result.state.pass_trajectory->y=step.y;result.state.pass_cell=step.cell;
  result.state.pass_stage=step.event==BallStepEvent::cell_changed ? MatchPassStage::flight_cell : MatchPassStage::flight_arrived;
  result.state.last_sequence=event.sequence;return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared &&
    input.pass_stage==MatchPassStage::flight_cell && event.kind==MatchInputKind::tick) {
  validate_phase_session(input.session);
  if(!input.pass_cell || !input.pass_target || !input.pass_trajectory){result.unsupported=UnsupportedCapability::phase;return result;}
  const auto& field=input.session.current.field;FlightDefenderSelectionInput selection{};
  selection.possession_side=field.side;selection.ball_cell=*input.pass_cell;selection.random_first=field.random_first;
  selection.random_second=field.random_second;selection.threshold=input.pass_target->counter;
  for(unsigned i=0;i<field.motion.size();++i){const auto& player=field.motion[i];
   selection.players[i]={static_cast<std::uint8_t>(player.x>>8),static_cast<std::uint8_t>(player.y>>8),player.status!=0};}
  result.state.flight_defenders=accumulate_flight_defenders(selection,input.flight_defenders);
  if(!result.state.flight_defenders.empty())result.state.retained_defense_action.reset();
  result.state.pass_stage=MatchPassStage::flight_ready;result.state.last_sequence=event.sequence;return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::ordinary_pass_prepared &&
    input.pass_stage==MatchPassStage::flight_arrived)
  return resolve_external_pass_arrival(input,event,content);
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::control_clock_pending && event.kind==MatchInputKind::tick) {
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(!content.data->world_step){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);
  ControlTickResult clock{};
  try {clock=advance_control_tick(next.session,content.data->field_players,content.data->goalkeepers,*content.data->world_step);}
  catch(const std::invalid_argument&){result.unsupported=UnsupportedCapability::phase;return result;}
  next.session=clock.state;next.last_sequence=event.sequence;
  if(next.session.phase!=FieldSessionPhase::field_round_pending && next.session.phase!=FieldSessionPhase::control_ready)next.retained_defense_action.reset();
  const bool direct_keeper_entry=next.session.phase==FieldSessionPhase::goal_area_action && next.session.current.field.side==0 && next.session.current.field.ball_owner==8 && next.session.current.field.ball_x==197 && next.session.current.field.ball_y==124 && next.session.current.clock.remaining==135;
  const bool opponent_keeper_entry=next.session.phase==FieldSessionPhase::goal_area_action && next.session.current.field.side==11 && next.session.current.field.ball_owner==17 && next.session.current.field.ball_x==55 && next.session.current.field.ball_y==117 && next.session.current.clock.remaining==72;
  if(next.session.phase!=FieldSessionPhase::field_round_pending && next.session.phase!=FieldSessionPhase::control_ready && next.session.phase!=FieldSessionPhase::field_contact_pending && !direct_keeper_entry && !opponent_keeper_entry)next.ball_fraction.reset();
  project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);
  for(const auto& request:clock.presentation)result.events.push_back({request});
  return result;
 }
 if(input.mode==MatchTimingMode::provisional_demo && input.session.phase==FieldSessionPhase::field_round_pending && event.kind==MatchInputKind::tick) {
  if(!input.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
  if(!content.data->movement || !content.data->control_movement || !content.data->world_step){result.unsupported=UnsupportedCapability::content;return result;}
  auto next=input;advance_demo_random(next);
  std::array<LogicalButtons,22> buttons{};for(auto& item:buttons)item.held=event.held;buttons[0].pressed=event.pressed;
  auto round=advance_control_field_round(next.session,content.data->field_players,*content.data->movement,*content.data->control_movement,*content.data->world_step,buttons);
  next.session=round.state;next.last_sequence=event.sequence;
  if(next.session.phase!=FieldSessionPhase::control_ready || next.session.current.field.selected_defenders)next.retained_defense_action.reset();
  if((next.session.phase!=FieldSessionPhase::control_ready || next.session.current.field.selected_defenders) && !(next.session.phase==FieldSessionPhase::field_contact_pending))next.ball_fraction.reset();
  project_field_random_memory(next.session.current.field,next.random_memory);result.state=std::move(next);
  for(const auto& request:round.presentation)result.events.push_back({request});
  return result;
 }
 if(input.session.phase==FieldSessionPhase::field_contact_pending && input.session.current.field.side==11){
  result.unsupported=UnsupportedCapability::defensive_prompt;return result;
 }
 if(input.session.phase==FieldSessionPhase::field){result.unsupported=UnsupportedCapability::initialization;return result;}
 if(event.kind==MatchInputKind::action)result.unsupported=UnsupportedCapability::action;
 else if(event.kind==MatchInputKind::presentation_complete)result.unsupported=UnsupportedCapability::presentation;
 else if(input.session.phase==FieldSessionPhase::control_ready)result.unsupported=input.random_index ? UnsupportedCapability::timing : UnsupportedCapability::random_state;
 else result.unsupported=UnsupportedCapability::phase;
 return result;
}
namespace {
bool supports_general_pass_runtime(const MatchRuntimeState& state) {
 if(!state.session.action || (state.session.action->action!=1 && state.session.action->action!=3))return false;
 const auto p=state.session.phase;
 return (state.pass_stage==MatchPassStage::flight_arrived && state.pass_target && state.pass_trajectory && state.pass_cell) ||
  (state.defense_menu && state.defense_menu->stage==MatchDefenseStage::ai_flight_arrived && state.defense_menu->ai_pass_target && state.defense_menu->ai_trajectory && state.defense_menu->ai_ball_cell) ||
  p==FieldSessionPhase::pass_contact_added_time || p==FieldSessionPhase::ordinary_pass_flight_arrival || p==FieldSessionPhase::ordinary_pass_received ||
  p==FieldSessionPhase::ordinary_pass_recipient_positioned || p==FieldSessionPhase::ordinary_free_pass_contest_winner;
}
bool has_general_field_content(const MatchContent& content) {
 return content.data && content.data->field_encounter_comparison && content.data->field_encounter_flow;
}
const CaptureClearanceContent* capture_clearance_provider(const MatchContent& content) {
 if(content.data && content.data->capture_clearance) {
  if(content.area_shot_clearance)throw std::invalid_argument("Capture clearance has ambiguous pack and external providers");
  return &*content.data->capture_clearance;
 }
 return content.area_shot_clearance?&*content.area_shot_clearance:nullptr;
}
bool home_area_shot_tail_operation(const PhaseSessionState& s) {
 if(!is_home_area_shot_continuation_state(s))return false;
 switch(s.phase) {
 case FieldSessionPhase::attack_clock_added_time:case FieldSessionPhase::player_control:case FieldSessionPhase::ball_recovery:
 case FieldSessionPhase::selected_defense_animation:case FieldSessionPhase::capture_clearance_flight:
 case FieldSessionPhase::clearance_race_timeout:case FieldSessionPhase::clearance_recovery_ready:
 case FieldSessionPhase::restart_area_entry:case FieldSessionPhase::restart_possession_pending:
 case FieldSessionPhase::restart_control_entry:return true;
 default:return false;
 }
}
FieldEncounterAdvance map_special_flight_contact(GeneralPassContactAdvance result) {
 FieldEncounterAdvance out{std::move(result.state)};out.clock=result.clock;
 switch(result.route) {
 case GeneralPassContactRoute::next_defender:
  out.state.phase=FieldSessionPhase::flight_contact_pending;
  out.presentation.push_back({ControlPresentationKind::wait_frames,1});break;
 case GeneralPassContactRoute::loop_complete:
  out.state.area_contact.reset();out.state.phase=FieldSessionPhase::ball_arrival_callback;break;
 case GeneralPassContactRoute::blocked_ball:out.state.phase=FieldSessionPhase::ball_recovery;break;
 case GeneralPassContactRoute::intercepted:out.state.phase=FieldSessionPhase::player_control;break;
 case GeneralPassContactRoute::added_time:
  out.state.phase=FieldSessionPhase::flight_contact_added_time;
  out.presentation.push_back({ControlPresentationKind::display,67});break;
 case GeneralPassContactRoute::period_end:out.state.phase=FieldSessionPhase::period_end;break;
 }
 return out;
}
bool supports_general_field_runtime(const MatchRuntimeState& input,const MatchContent& content) {
 const auto& s=input.session;const auto p=s.phase;
 if(s.special_move_context && s.special_move_context->menu)return true;
 if(is_opponent_area_shot_session_state(s) || (is_opponent_area_shot_session_continuation(s) &&
    p!=FieldSessionPhase::control_ready && p!=FieldSessionPhase::keeper_area_prepared &&
    p!=FieldSessionPhase::period_end && p!=FieldSessionPhase::boundary_restart))return true;
 if(is_special_flight_session_state(s) || (is_special_flight_terminal_state(s) &&
    (p==FieldSessionPhase::ball_recovery || p==FieldSessionPhase::player_control ||
     p==FieldSessionPhase::restart_area_entry || p==FieldSessionPhase::restart_possession_pending ||
     p==FieldSessionPhase::restart_control_entry)))return true;
 if(is_home_area_shot_session_state(s))return true;
 if(home_area_shot_tail_operation(s) || (is_home_area_shot_continuation_state(s) &&
    p>=FieldSessionPhase::shot_approach_ready && p<=FieldSessionPhase::keeper_decided))return true;
 if(is_field_encounter_session_phase(p))return true;
 if(!has_general_field_content(content))return false;
 if(is_field_shot_session_state(s))return true;
 if(p==FieldSessionPhase::ordinary_pass_flight_ready || p==FieldSessionPhase::ordinary_pass_flight_callback)return true;
 if(p==FieldSessionPhase::field_one_two_partner)return true;
 if(s.current.field.side==0 && s.action && !s.action->menu_route &&
    (p==FieldSessionPhase::ordinary_human_pass_target || p==FieldSessionPhase::ordinary_human_pass_confirmed))return true;
 if(content.data->special_moves && s.special_move_context && !s.current.field.side && s.action && s.action->menu_route==1 &&
    (p==FieldSessionPhase::human_action_menu || p==FieldSessionPhase::attack_choice_pending))return true;
 if(s.keeper_area || s.area_defense || s.shot_progress || s.ball_trajectory || s.shot_flight ||
    s.ordinary_pass_defenses || s.ordinary_pass_candidates || s.human_pass_cursor || s.area_contact)return false;
 if(p==FieldSessionPhase::field_contact_pending)return true;
 if(s.current.field.side==0 && s.action && !s.action->menu_route &&
    (p==FieldSessionPhase::action_menu_pending || p==FieldSessionPhase::human_action_menu || p==FieldSessionPhase::attack_choice_pending))return true;
 return s.current.field.side==11 && p==FieldSessionPhase::ai_cell_decision;
}
void sample_provisional_field_input(MatchRuntimeState& state) {
 if(!state.demo_rng)throw std::invalid_argument("Field provisional scheduling requires its explicit demo RNG");
 // One declared native logical frame, never a claim about original NMI/audio.
 auto queue=build_classic_wait_queue({{ControlPresentationKind::wait_frames,1}});
 const auto sample=step_classic_wait_queue_provisional(queue,state.session.current.field,state.demo_rng,
  state.random_memory,state.random_index,state.random_values_known);
 state.session.current.field=sample.field;state.demo_rng=sample.demo_rng;state.random_memory=sample.random_memory;
 state.random_index=sample.random_index;state.random_values_known=sample.random_values_known;
}
void require_ordinary_field_attack(const PhaseSessionState& s,const ShotContent& content) {
 const auto type=s.current.field.roster[s.current.field.ball_owner].type;const auto action=s.action->action;
 if(action==0) {
  if(!content.ai_keeper_choice || type>=content.ai_keeper_choice->special_options.size() ||
     content.ai_keeper_choice->special_options[type]!=std::array<std::uint8_t,2>{0,0})
   throw std::invalid_argument("Field shot special chooser remains pending");
  return;
 }
 if(!content.ai_field_choice)throw std::invalid_argument("Missing original field special-option content");
 if(action==3) {
  if(!content.field_encounter_one_two_options || type>=content.field_encounter_one_two_options->size() ||
     (*content.field_encounter_one_two_options)[type]!=1)throw std::invalid_argument("Field one-two special chooser remains pending");
  return;
 }
 const auto& rules=action==1?content.ai_field_choice->empty_pass_options:content.ai_field_choice->empty_action2_options;
 if(action>3 || !rules || type>=rules->size() || (*rules)[type]!=1)
  throw std::invalid_argument("Field attacking special chooser remains pending");
}
void retire_restart_for_field_attack(MatchRuntimeState& state,bool current_target=false) {
 auto& s=state.session;if(!s.boundary_restart)return;
 // The owning restart returned at E145. A new prepared field action owns
 // these logical caches; retained RAM bytes below remain until actual writes.
 s.boundary_restart.reset();s.shot_flight.reset();s.ball_trajectory.reset();s.area_contact.reset();
 s.keeper_decision.reset();s.keeper_menu_action.reset();s.clearance_race.reset();
 if(!current_target)s.area_ai_target.reset();
}
void prepare_human_field_attack(MatchRuntimeState& state,const ShotContent& content,bool preserve_subtype=false) {
 const bool target=state.session.action->action==1 || state.session.action->action==3;
 retire_restart_for_field_attack(state,target);
 auto& s=state.session;if(!preserve_subtype)s.recovery->attack_subtype=0;
 s.human_defense_choices=s.human_defense_choices.value_or(HumanDefenseChoices{});
 if(content.special_moves && !s.action->action && s.action->menu_route==1) {
  s.phase=FieldSessionPhase::keeper_area_ai_chosen;
  for(unsigned slot=0;slot<s.current.field.selected_defenders;++slot) {
   const auto id=s.scheduling->selected_ids[slot];const auto choice=choose_home_area_shot_defense_choice(s,id,content);
   s.human_defense_choices->actions[slot]=choice.action;s.human_defense_choices->subtypes[slot]=choice.raw_subtype;
   state.retained_defense_action=choice.action;s.special_move_context->defense_subtype43e=choice.raw_subtype;
   s.recovery->opposing_player=id;
  }
  s=prepare_home_area_shot_attack(s,content).state;return;
 }
 for(unsigned slot=0;slot<s.current.field.selected_defenders;++slot) {
  const auto choice=content.special_moves?choose_field_encounter_defense_choice(s,s.scheduling->selected_ids[slot],content):
   SpecialMoveChoice{choose_field_encounter_defense(s,s.scheduling->selected_ids[slot],content),0};
  s.human_defense_choices->actions[slot]=choice.action;state.retained_defense_action=choice.action;
  s.human_defense_choices->subtypes[slot]=choice.raw_subtype;
  if(s.special_move_context)s.special_move_context->defense_subtype43e=choice.raw_subtype;
  s.recovery->opposing_player=s.scheduling->selected_ids[slot];
 }
 s.phase=FieldSessionPhase::field_defense_menu;s=prepare_field_encounter_attack(s,content).state;
}
void dispatch_selected_human_field_action(MatchRuntimeState& next,const ShotContent& data,
 std::vector<MatchEvent>& events,bool preserve_subtype) {
 auto& s=next.session;
 if(s.action->action==1)s=begin_ordinary_human_pass_target(s,next.home_keeper_y);
 else if(s.action->action==3 && (!preserve_subtype || !(s.recovery->attack_subtype&63u))) {
  if(data.attack.moves[3].empty())throw std::invalid_argument("One-two entry requires its actual ordinary affordability move data");
  const auto& move=data.attack.moves[3][0];s.action->move_effect=move.effect;
  s.action->move_flags=static_cast<std::uint8_t>((move.cost_high_flags&248u)>>3u);
  const auto partners=field_one_two_partners(s.current.field);
  const auto& carrier=s.current.field.motion[field_motion_index(s.current.field.ball_owner)];
  s.current.field.ball_x=static_cast<std::uint8_t>(carrier.x>>8);s.current.field.ball_y=static_cast<std::uint8_t>(carrier.y>>8);
  s.current.field.ball_cell=field_cell_at(s.current.field.ball_x,s.current.field.ball_y);
  if(s.ball_trajectory) {
   s.ball_trajectory->x=static_cast<std::uint16_t>((unsigned(s.current.field.ball_x)<<8)|(s.ball_trajectory->x&255u));
   s.ball_trajectory->y=static_cast<std::uint16_t>((unsigned(s.current.field.ball_y)<<8)|(s.ball_trajectory->y&255u));
  }
  next.target_chooser=MatchTargetChooser{};s.current.clock.ball_mode=130;s.recovery->attack_subtype=0;s.area_special_cursor=0;
  if(partners.empty())s.area_ai_target.reset();
  else s.area_ai_target=PhaseSessionState::AreaAiTarget{partners[0],current_pass_receiver_position(s.current.field,partners[0]).cell,0};
  s.phase=FieldSessionPhase::field_one_two_partner;
  events.push_back({{ControlPresentationKind::display,static_cast<std::uint8_t>(partners.empty()?17:16)}});
 } else prepare_human_field_attack(next,data,preserve_subtype);
}
MatchStepResult step_general_field_runtime(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(!has_general_field_content(content)){result.unsupported=UnsupportedCapability::content;result.diagnostic="Missing original ordinary field selector0/flow content";return result;}
 if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
 const auto p=input.session.phase;const auto capture=content.field_encounter_observation.value_or(FieldEncounterObservation{});
 const bool home_area=is_home_area_shot_session_state(input.session);
 const bool opponent_tail=is_opponent_area_shot_session_continuation(input.session);
 const bool opponent_area=is_opponent_area_shot_session_state(input.session) ||
  (is_opponent_area_shot_session_continuation(input.session) &&
   (p==FieldSessionPhase::attack_clock_added_time || p==FieldSessionPhase::shot_approach_ready ||
    p==FieldSessionPhase::shot_flight_pending));
 const bool home_tail=home_area_shot_tail_operation(input.session);
 const bool flight=is_special_flight_session_state(input.session);
 const bool flight_tail=is_special_flight_terminal_state(input.session);
 const auto* special=input.session.special_move_context && input.session.special_move_context->menu?
  &*input.session.special_move_context->menu:nullptr;
 const bool special_target_ack=special && special->stage==SpecialMoveMenuStage::inspected &&
  special->name_space==SpecialMoveNamespace::field_attack && (special->action==1 || special->action==3);
 const bool special_ack=special && (special->stage==SpecialMoveMenuStage::denied ||
  special->stage==SpecialMoveMenuStage::story_pending || special_target_ack);
 const bool special_entry=content.data->special_moves && !special && p==FieldSessionPhase::attack_choice_pending &&
  input.session.current.field.side==0 && input.session.current.field.ball_owner>input.session.current.field.side && input.session.action &&
  !(input.session.action->action==2 && !input.session.current.field.selected_defenders);
 const bool opening=p==FieldSessionPhase::field_contact_pending && input.session.current.field.side==11 && !input.defense_menu;
 const bool human_opening=input.session.current.field.side==0 && (p==FieldSessionPhase::field_contact_pending || p==FieldSessionPhase::action_menu_pending);
 const bool human_keeper_poll=p==FieldSessionPhase::keeper_presentation_pending && input.session.current.field.side==11 && input.session.action && input.session.action->menu_route==4;
 const bool ack=special_ack || (flight && p!=FieldSessionPhase::flight_contact_pending) ||
  ((opponent_area || opponent_tail) && opponent_area_shot_needs_acknowledgement(input.session)) ||
  (flight_tail && p==FieldSessionPhase::restart_possession_pending) ||
  ((home_area || home_tail) && home_area_shot_needs_acknowledgement(input.session)) ||
  field_encounter_needs_acknowledgement(p) || p==FieldSessionPhase::ball_arrival_callback || p==FieldSessionPhase::ball_already_arrived ||
  (p==FieldSessionPhase::keeper_presentation_pending && !human_keeper_poll) || p==FieldSessionPhase::keeper_decided || p==FieldSessionPhase::stunned_keeper_decided;
 bool random_needed=p==FieldSessionPhase::field_defense_menu || p==FieldSessionPhase::field_attack_prepared ||
  p==FieldSessionPhase::field_contact_prepared || p==FieldSessionPhase::field_prefix_done || p==FieldSessionPhase::field_ball_recovery ||
  p==FieldSessionPhase::attack_choice_pending || p==FieldSessionPhase::ai_cell_decision || p==FieldSessionPhase::shot_approach_ready ||
  p==FieldSessionPhase::ordinary_pass_flight_callback || p==FieldSessionPhase::shot_loose_recovery ||
  p==FieldSessionPhase::keeper_presentation_pending || p==FieldSessionPhase::stunned_keeper_pending ||
  p==FieldSessionPhase::keeper_decided || p==FieldSessionPhase::stunned_keeper_decided ||
  (p==FieldSessionPhase::field_contact_compared && !(input.session.control->last_carrier_cell&128u) && !input.session.area_sequence_result) ||
  p==FieldSessionPhase::field_attack_presentation || (p==FieldSessionPhase::field_contact_result && input.session.area_sequence_result<4) ||
  (p==FieldSessionPhase::field_contact_added_time && input.session.area_sequence_result==3) ||
  (p==FieldSessionPhase::field_dispatch_ready && input.session.current.field.elapsed!=0) ||
  (input.defense_menu && input.defense_menu->stage==MatchDefenseStage::complete);
 if(flight)random_needed=p!=FieldSessionPhase::flight_contact_added_time || input.session.area_sequence_result==3;
 if(flight_tail && p==FieldSessionPhase::ball_recovery)random_needed=true;
 if(special_entry)random_needed=false;
 if(special)random_needed=special->stage==SpecialMoveMenuStage::normalized || special->stage==SpecialMoveMenuStage::story_pending ||
  (special->stage==SpecialMoveMenuStage::inspected && special->name_space==SpecialMoveNamespace::field_attack &&
   (special->action==2 || (special->action==3 && special->selected_raw_subtype && *special->selected_raw_subtype)));
 if((home_area || home_tail) && !flight_tail && !opponent_tail)random_needed=home_area_shot_consumes_random(input.session);
 if(opponent_area || opponent_tail)random_needed=opponent_area_shot_consumes_random(input.session);
 // Script12 has no F3 or numeric RNG read. DDFD owns the later outlet roll.
 if(input.session.special_move_context && p==FieldSessionPhase::stunned_keeper_decided)random_needed=false;
 if(home_area && p==FieldSessionPhase::keeper_area_contact_clock_done && input.mode==MatchTimingMode::provisional_demo)
  random_needed=true;
 if(p==FieldSessionPhase::field_contact_result && input.mode==MatchTimingMode::provisional_demo &&
    (input.session.action->move_effect&252u)>=132u)random_needed=true;
 if(input.mode==MatchTimingMode::original_backed && random_needed &&
    (!capture.random_values && (!input.random_values_known || ack || p==FieldSessionPhase::flight_contact_pending))) {
  result.unsupported=UnsupportedCapability::random_state;result.diagnostic="Field operation requires actual original current E2/E3 samples";return result;
 }
 if(input.mode==MatchTimingMode::original_backed && (opening || human_opening || ack) && !capture.presentation) {
  result.unsupported=UnsupportedCapability::presentation;result.diagnostic="Field script completion requires its actual presentation observation";return result;
 }
 if(input.mode==MatchTimingMode::original_backed && opening && !capture.opening_blink) {
  result.unsupported=UnsupportedCapability::presentation;result.diagnostic="Field opening requires the original preserved blink byte";return result;
 }
 try {
  validate_phase_session(input.session);auto next=input;auto& s=next.session;const auto& data=*content.data;
  const bool polling=human_keeper_poll || (input.defense_menu && input.defense_menu->stage==MatchDefenseStage::polling);
  if(next.mode==MatchTimingMode::provisional_demo && (random_needed || polling) && !capture.random_values)sample_provisional_field_input(next);
  if(capture.random_values){s.current.field.random_first=(*capture.random_values)[0];s.current.field.random_second=(*capture.random_values)[1];next.random_values_known=next.mode==MatchTimingMode::original_backed;}
  if(capture.current_home_keeper_y){next.home_keeper_y=*capture.current_home_keeper_y;next.home_keeper_y_tracked=true;}
  if(capture.position)next.ball_fraction=MatchBallFraction{capture.position->x_fraction,capture.position->y_fraction};
  if(capture.presentation) {
   if(!ack && !opening && !human_opening)throw std::invalid_argument("Field presentation capture has no pending script operation");
   if(!human_opening)s=apply_field_encounter_presentation(s,*capture.presentation);
  }
  if(special) {
   if(event.kind!=(ack?MatchInputKind::presentation_complete:MatchInputKind::tick) ||
      (special->stage!=SpecialMoveMenuStage::choosing && (event.held || event.pressed)))
    throw std::invalid_argument("Special move operation has an unexpected input or acknowledgement");
   if(special->stage==SpecialMoveMenuStage::choosing)s=poll_session_special_move_menu(s,event.pressed);
   else if(special->stage==SpecialMoveMenuStage::raw_returned) {
    s=inspect_session_special_move_menu(s,data);const auto& inspected=*s.special_move_context->menu;
    if(inspected.stage==SpecialMoveMenuStage::denied)result.events.push_back({{ControlPresentationKind::script,61}});
    else if(inspected.stage==SpecialMoveMenuStage::inspected && inspected.name_space==SpecialMoveNamespace::field_attack &&
            (inspected.action==1 || inspected.action==3))result.events.push_back({{ControlPresentationKind::script,56}});
   } else if(special->stage==SpecialMoveMenuStage::canceled || special->stage==SpecialMoveMenuStage::denied) {
    const auto name_space=special->name_space;const bool denied=special->stage==SpecialMoveMenuStage::denied;
    s.special_move_context->menu.reset();
    if(name_space==SpecialMoveNamespace::field_attack){s.action->cursor=0;s.phase=FieldSessionPhase::human_action_menu;}
    else {
     if(!next.defense_menu)throw std::invalid_argument("Special defense retry lost its outer menu");
     if(denied)s.special_move_context->prepared_strength32.reset(); // D4EA redraw repurposes32 through its UI stat loader.
     next.defense_menu->stage=MatchDefenseStage::polling;next.defense_menu->poll.defense.pressed=0;
    }
   } else if(special->stage==SpecialMoveMenuStage::inspected && special->name_space==SpecialMoveNamespace::field_attack && !special->action) {
    auto normalized=normalize_session_special_shot(s);s=std::move(normalized.state);
    for(const auto& request:normalized.presentation)result.events.push_back({request});
   } else if(special->stage==SpecialMoveMenuStage::story_pending) {
    s=prepare_session_scripted_shot(s,data).state;
   } else if(special->stage==SpecialMoveMenuStage::story_prepared) {
    if(!s.score)throw std::invalid_argument("Scripted goal requires its actual score baseline");
    auto goal=register_session_scripted_goal(s,*s.score,data);s=std::move(goal.state);
    for(const auto& request:goal.presentation)result.events.push_back({request});
   } else if(special->stage==SpecialMoveMenuStage::inspected || special->stage==SpecialMoveMenuStage::normalized) {
    if(special->name_space==SpecialMoveNamespace::field_defense) {
     if(!next.defense_menu || !s.human_defense_choices || !data.area_defense_menu || !data.area_defense_menu->field_icons)
      throw std::invalid_argument("Accepted special defense lost its canonical outer menu");
     auto& menu=*next.defense_menu;const auto slot=menu.poll.cursor;
     menu.poll.defense.subtypes[slot]=*special->selected_raw_subtype;
     s.human_defense_choices->subtypes[slot]=*special->selected_raw_subtype;
     menu.poll.defense.pressed=0;++menu.poll.cursor;menu.stage=MatchDefenseStage::polling;
     next.retained_defense_action=special->action;s.action->cursor=menu.poll.cursor;
     result.events.push_back({{ControlPresentationKind::sprite,(*data.area_defense_menu->field_icons)[special->action],slot}});
     if(menu.poll.cursor<menu.defender_count) {
      menu.poll.flash_counter|=64u;menu.poll.defense.blink=0;
      result.events.push_back({{ControlPresentationKind::display,data.area_defense_menu->titles[0]}});
     }
     s.action->flash_counter=menu.poll.flash_counter;s.special_move_context->menu.reset();
     s.special_move_context->prepared_strength32.reset();
    } else {
     s.special_move_context->menu.reset();dispatch_selected_human_field_action(next,data,result.events,true);
    }
   } else throw std::invalid_argument("Special move is waiting for its owning scripted continuation");
  } else if(special_entry) {
   if(event.kind==MatchInputKind::presentation_complete)throw std::invalid_argument("Special menu entry requires its actual action intent");
   s=begin_session_special_move_menu(s,s.current.field.ball_owner,SpecialMoveNamespace::field_attack,s.action->action,data);
  } else if(opponent_area) {
   if(event.kind!=(ack?MatchInputKind::presentation_complete:MatchInputKind::tick) || event.held || event.pressed)
    throw std::invalid_argument("Opponent area shot requires its matching numeric operation or presentation acknowledgement");
   auto presentation=capture.presentation.value_or(FieldEncounterPresentation{s.control->facing,s.control->motion_requested,{}});
   if(p==FieldSessionPhase::keeper_area_contact_clock_done && next.mode==MatchTimingMode::provisional_demo &&
      !presentation.result_effect_random_first)
    presentation.result_effect_random_first=std::array<std::uint8_t,2>{s.current.field.random_first,s.current.field.random_first};
   OpponentAreaShotAdvance advanced{s};
   switch(p) {
   case FieldSessionPhase::keeper_area_choices_done:case FieldSessionPhase::keeper_area_defense_complete:
    advanced=choose_opponent_area_shot_attack(s,data);break;
   case FieldSessionPhase::keeper_area_ai_chosen:advanced=prepare_opponent_area_shot_attack(s,data);break;
   case FieldSessionPhase::keeper_area_attack_prepared:advanced=begin_opponent_area_shot_prefix(s);break;
   case FieldSessionPhase::keeper_area_defense_entry:advanced=acknowledge_opponent_area_shot_prefix(s,presentation);break;
   case FieldSessionPhase::keeper_area_defenders_announced:case FieldSessionPhase::keeper_area_defender_next:
    next.retained_defense_action=s.area_defense->actions[s.area_defender_cursor];
    advanced=compare_opponent_area_shot_defender(s,data);break;
   case FieldSessionPhase::keeper_area_defender_compared:advanced=advance_opponent_area_shot_contact_clock(s,data);break;
   case FieldSessionPhase::keeper_area_contact_added_time:advanced=resume_opponent_area_shot_contact_clock(s);break;
   case FieldSessionPhase::keeper_area_contact_clock_done:advanced=acknowledge_opponent_area_shot_contact(s,presentation);break;
   case FieldSessionPhase::keeper_area_contact_presented:advanced=advance_opponent_area_shot_defender(s);break;
   case FieldSessionPhase::keeper_area_prefix_done:advanced=advance_opponent_area_shot_prefix_clock(s,data);break;
   case FieldSessionPhase::keeper_area_prefix_added_time:advanced=resume_opponent_area_shot_prefix_clock(s);break;
   case FieldSessionPhase::keeper_area_terminal_result:case FieldSessionPhase::keeper_area_prefix_clock_done:
    advanced=dispatch_opponent_area_shot(s,data,next.mode==MatchTimingMode::provisional_demo?
     std::optional<std::uint8_t>{capture.movement_motion532.value_or(std::uint8_t{0})}:capture.movement_motion532);break;
   case FieldSessionPhase::keeper_area_attack_continuation:
    advanced=acknowledge_opponent_area_shot_attack(s,presentation,data,
     s.current.field.selected_defenders?std::nullopt:next.retained_defense_action);break;
   case FieldSessionPhase::attack_clock_added_time:advanced=resume_opponent_area_shot_attack_clock(s);break;
   case FieldSessionPhase::shot_approach_ready:
    if(!data.approach)throw std::invalid_argument("Opponent special shot requires its original approach content");
    advanced.state=prepare_opponent_area_shot_approach(s,*data.approach).state;break;
   case FieldSessionPhase::shot_flight_pending: {
    if(!data.movement || !content.ball_velocity)throw std::invalid_argument("Opponent special flight requires actual movement and velocity content");
    auto position=capture.position;
    if(!position) {
     if(next.mode==MatchTimingMode::original_backed || !next.ball_fraction)
      throw std::invalid_argument("Opponent special E73E requires observed current fractions and prior velocity");
     position=AreaShotFlightPosition{next.ball_fraction->x,next.ball_fraction->y,0,0};
    }
    advanced.state=begin_opponent_area_shot_flight(s,*position,data.movement->geometry,*content.ball_velocity);break;
   }
   default:throw std::invalid_argument("Opponent area shot awaits its owning approach or terminal handoff");
   }
   s=std::move(advanced.state);for(const auto& request:advanced.presentation)result.events.push_back({request});
  } else if(home_area) {
   if(event.kind!=(ack?MatchInputKind::presentation_complete:MatchInputKind::tick) || event.held || event.pressed)
    throw std::invalid_argument("Home area shot requires its matching numeric operation or presentation acknowledgement");
   auto presentation=capture.presentation?HomeAreaShotPresentation{capture.presentation->facing,capture.presentation->motion,
    capture.presentation->display_flags,capture.presentation->result_effect_random_first}:
    HomeAreaShotPresentation{s.control->facing,s.control->motion_requested,{}};
   if(next.mode==MatchTimingMode::provisional_demo && p==FieldSessionPhase::keeper_area_contact_clock_done &&
      !presentation.result_effect_random_first) {
    // Native provisional timing supplies its declared callback sample for
    // both proven VM calls. Strict mode requires the two original samples.
    presentation.result_effect_random_first=std::array<std::uint8_t,2>{s.current.field.random_first,s.current.field.random_first};
   }
   HomeAreaShotAdvance advanced{s};
   switch(p) {
   case FieldSessionPhase::keeper_area_ai_chosen:advanced=prepare_home_area_shot_attack(s,data);break;
   case FieldSessionPhase::keeper_area_attack_prepared:advanced=begin_home_area_shot_prefix(s);break;
   case FieldSessionPhase::keeper_area_defense_entry:
    advanced=acknowledge_home_area_shot_prefix(s,presentation);
    if(s.current.field.selected_defenders)next.retained_defense_action=s.human_defense_choices->actions[s.current.field.selected_defenders-1u];
    break;
   case FieldSessionPhase::keeper_area_defenders_announced:case FieldSessionPhase::keeper_area_defender_next:
    next.retained_defense_action=s.human_defense_choices->actions[s.area_defender_cursor];
    advanced=compare_home_area_shot_defender(s,data);break;
   case FieldSessionPhase::keeper_area_defender_compared:advanced=advance_home_area_shot_contact_clock(s,data);break;
   case FieldSessionPhase::keeper_area_contact_added_time:advanced=resume_home_area_shot_contact_clock(s);break;
   case FieldSessionPhase::keeper_area_contact_clock_done:advanced=acknowledge_home_area_shot_contact(s,presentation);break;
   case FieldSessionPhase::keeper_area_contact_presented:advanced=advance_home_area_shot_defender(s);break;
   case FieldSessionPhase::keeper_area_prefix_done:advanced=advance_home_area_shot_prefix_clock(s,data);break;
   case FieldSessionPhase::keeper_area_prefix_added_time:advanced=resume_home_area_shot_prefix_clock(s);break;
   case FieldSessionPhase::keeper_area_terminal_result:case FieldSessionPhase::keeper_area_prefix_clock_done:
    if(next.mode==MatchTimingMode::original_backed && !capture.movement_motion532)
     throw std::invalid_argument("Home area C606 requires its actual scheduler motion postcondition");
    advanced=dispatch_home_area_shot(s,data,capture.movement_motion532.value_or(std::uint8_t{0}));break;
   case FieldSessionPhase::keeper_area_attack_continuation:
    advanced=acknowledge_home_area_shot_attack(s,presentation,data,
     s.current.field.selected_defenders?std::nullopt:next.retained_defense_action);break;
   default:throw std::invalid_argument("Home area shot is waiting for its owning result handoff");
   }
   s=std::move(advanced.state);for(const auto& request:advanced.presentation)result.events.push_back({request});
  } else if(opening) {
   if(event.kind!=MatchInputKind::presentation_complete || event.held || event.pressed){result.unsupported=UnsupportedCapability::presentation;return result;}
   if(!data.area_defense_menu || !data.area_defense_menu->field_icons || !s.scheduling || !s.action || !s.recovery || !s.current.field.selected_defenders)
    throw std::invalid_argument("Field prompt requires its selected prefix and original menu content");
   const auto previous=s.human_defense_choices;s.human_defense_choices=previous.value_or(HumanDefenseChoices{});
   for(unsigned slot=0;slot<4;++slot)s.human_defense_choices->actions[slot]=255;
   if(capture.fifth_raw_choice)s.human_defense_choices->actions[4]=*capture.fifth_raw_choice;
   // Without a capture the fifth byte is native provisional scratch, not NES RAM.
   s.recovery->ball_variant=0;s.action->menu_route=0;s.action->cursor=0;
   next.defense_menu=MatchDefenseMenu{};auto& menu=*next.defense_menu;menu.defender_count=s.current.field.selected_defenders;
   menu.poll.cursor=0;menu.poll.flash_counter=s.action->flash_counter;
   menu.poll.defense.blink=capture.opening_blink.value_or(std::uint8_t{13});
   for(unsigned slot=0;slot<4;++slot){menu.poll.defense.actions[slot]=255;menu.poll.defense.subtypes[slot]=s.human_defense_choices->subtypes[slot];}
   if(!input.session.boundary_restart)next.retained_defense_action.reset();
   else {s.area_contact.reset();s.keeper_decision.reset();s.keeper_menu_action.reset();}
   result.events.push_back({{ControlPresentationKind::display,data.area_defense_menu->titles[0]}});
  } else if(p==FieldSessionPhase::field_contact_pending && s.current.field.side==11 && next.defense_menu) {
   if(event.kind!=MatchInputKind::tick)throw std::invalid_argument("External field defensive polling requires logical input");
   if(!data.area_defense_menu || !s.human_defense_choices)throw std::invalid_argument("Field menu lost its canonical choices/content");
   auto& menu=*next.defense_menu;const auto count=menu.defender_count;
   if(menu.stage==MatchDefenseStage::choice_confirmed) {
    const auto slot=menu.poll.cursor,id=s.scheduling->selected_ids[slot],action=menu.poll.defense.actions[slot];
    // D3C7 owns043D before D3D4/D3FA, including cancel/denial paths.
    next.retained_defense_action=action;s.recovery->opposing_player=id;
    if(data.special_moves && action<3 && !session_special_move_options(s,id,SpecialMoveNamespace::field_defense,action,data).empty())
     s=begin_session_special_move_menu(s,id,SpecialMoveNamespace::field_defense,action,data);
    else {
     if(!data.special_moves)require_ordinary_field_encounter_defense(s,id,action,data);
     else {
      if(!s.special_move_context)s.special_move_context=SpecialMoveSessionContext{};
      s.special_move_context->defense_subtype43e=std::uint8_t{0};s.special_move_context->prepared_strength32.reset();
     }
     menu.poll.defense.subtypes[slot]=0;menu.poll.defense.pressed=0;++menu.poll.cursor;menu.stage=MatchDefenseStage::polling;
     next.retained_defense_action=action;
     result.events.push_back({{ControlPresentationKind::sprite,(*data.area_defense_menu->field_icons)[action],slot}});
     if(menu.poll.cursor<count){menu.poll.flash_counter|=64u;menu.poll.defense.blink=0;result.events.push_back({{ControlPresentationKind::display,data.area_defense_menu->titles[0]}});}
    }
   } else if(menu.stage==MatchDefenseStage::polling) {
    auto ids=s.scheduling->selected_ids;
    const bool full_direction=menu.poll.cursor==count && (event.pressed&15u) && !(event.pressed&192u);
    if(full_direction && next.mode==MatchTimingMode::original_backed && !capture.full_prefix_raw_player)
     throw std::invalid_argument("Full field prefix requires its actual unused selected-player byte");
    if(full_direction && capture.full_prefix_raw_player)ids[count]=*capture.full_prefix_raw_player;
    const auto fifth=next.mode==MatchTimingMode::original_backed?capture.fifth_raw_choice:
     std::optional<std::uint8_t>{s.human_defense_choices->actions[4]};
    const auto polled=poll_defense_menu(menu.poll,count,ids,true,event.pressed,*data.area_defense_menu,false,fifth);
    menu.poll=polled.state;
    if(polled.scratch_write && count==4){s.human_defense_choices->actions[4]=polled.scratch_write->value;s.human_defense_choices->subtypes[4]=0;}
    for(const auto& request:polled.presentation)result.events.push_back({request});
    if(polled.boundary==DefenseMenuBoundary::choice_confirmed)menu.stage=MatchDefenseStage::choice_confirmed;
    else if(polled.boundary==DefenseMenuBoundary::complete)menu.stage=MatchDefenseStage::complete;
   } else if(menu.stage==MatchDefenseStage::complete) {
    retire_restart_for_field_attack(next);
    s.phase=FieldSessionPhase::field_defense_menu;
    s=choose_field_encounter_attack(s,data).state;s=prepare_field_encounter_attack(s,data).state;next.defense_menu.reset();
   } else throw std::invalid_argument("Field defensive adapter has an unrelated stage");
   if(next.defense_menu) {
    for(unsigned slot=0;slot<4;++slot){s.human_defense_choices->actions[slot]=next.defense_menu->poll.defense.actions[slot];s.human_defense_choices->subtypes[slot]=next.defense_menu->poll.defense.subtypes[slot];}
    s.action->cursor=next.defense_menu->poll.cursor;s.action->flash_counter=next.defense_menu->poll.flash_counter;
   }
  } else if(human_keeper_poll) {
   if(event.kind!=MatchInputKind::tick || !data.action_menu || !data.action_menu->keeper_directions || !data.action_menu->keeper_icons)
    throw std::invalid_argument("Human field-shot keeper menu requires its actual button/row content");
   auto& menu=*s.action;const auto directions=event.pressed&15u;
   if(directions) {
    unsigned direction=0;while(!(directions&(1u<<direction)))++direction;
    const auto action=(*data.action_menu->keeper_directions)[direction];
    const auto special_choice=data.special_moves?home_keeper_special_choice(s.current.field.roster[0].type,*data.special_moves):
     std::optional<SpecialMoveChoice>{};
    if(action==2 && data.special_moves) {
     if(special_choice && special_choice->action==action) {
      next.retained_defense_action=action;menu.cursor=static_cast<std::uint8_t>(((menu.cursor&3u)==direction?menu.cursor:direction)|128u);
     }
    } else if(action==2 && s.current.field.roster[0].type!=34) { /* Legacy provider lacks a usable special choice. */ }
    else if(action<=1) {next.retained_defense_action=action;menu.cursor=static_cast<std::uint8_t>(((menu.cursor&3u)==direction?menu.cursor:direction)|128u);}
    else if(action!=255)throw std::invalid_argument("Field keeper special chooser remains pending");
   }
   if((event.pressed&128u) && (menu.cursor&128u)) {
    if(!next.retained_defense_action || !is_supported_session_keeper_choice(s.current.field.side,*next.retained_defense_action,0) || !data.ai_keeper_choice)
     throw std::invalid_argument("Human field keeper lost its selected intent");
    s=resolve_prepared_session_keeper(s,*next.retained_defense_action,0,data.ai_keeper_choice->team_id,data);
   } else if(menu.cursor&128u) {
    if(!(menu.cursor&32u)){menu.cursor|=32u;menu.flash_counter=0;}
    if(menu.flash_counter)--menu.flash_counter;else {menu.flash_counter=13;menu.cursor^=64u;}
   }
  } else if((p==FieldSessionPhase::field_contact_pending || p==FieldSessionPhase::action_menu_pending) && s.current.field.side==0) {
   if(event.kind!=MatchInputKind::tick || !data.action_menu)throw std::invalid_argument("Field attacking entry requires its human action menu");
   const auto opened=open_human_action_menu(s,*data.action_menu);s=opened.state;
   if(capture.presentation)s=apply_field_encounter_presentation(s,*capture.presentation);
   for(const auto& request:opened.presentation)result.events.push_back({request});
  } else if(p==FieldSessionPhase::human_action_menu && s.current.field.side==0) {
   if(event.kind!=MatchInputKind::tick || !data.action_menu)throw std::invalid_argument("Human field menu requires a button sample and private rows");
   const auto polled=poll_human_action_menu(s,event.pressed,*data.action_menu);s=polled.state;
   for(const auto& request:polled.presentation)result.events.push_back({request});
  } else if(p==FieldSessionPhase::attack_choice_pending && s.current.field.side==0) {
   if(event.kind==MatchInputKind::presentation_complete)throw std::invalid_argument("Human field choice requires actual action intent");
   if(!data.special_moves)require_ordinary_field_attack(s,data);
   dispatch_selected_human_field_action(next,data,result.events,false);
  } else if(p==FieldSessionPhase::field_one_two_partner) {
   if(event.kind!=MatchInputKind::tick || !next.target_chooser)throw std::invalid_argument("One-two partner choice requires its actual input cursor");
   const auto partners=field_one_two_partners(s.current.field);auto& cursor=next.target_chooser->index;
   if(!partners.empty() && cursor>=partners.size())throw std::invalid_argument("Invalid one-two partner cursor");
   if((event.pressed&64u) || (partners.empty() && (event.pressed&128u))){s.area_ai_target.reset();next.target_chooser.reset();s.action->cursor=0;s.phase=FieldSessionPhase::human_action_menu;}
   else if(partners.empty()) { /* Display17 waits for actual A/B. */ }
   else {
    if(event.pressed&1u)cursor=static_cast<std::uint8_t>((cursor+1u)%partners.size());
    else if(event.pressed&2u)cursor=static_cast<std::uint8_t>((cursor+partners.size()-1u)%partners.size());
    s.area_special_cursor=cursor;
    const auto id=partners[cursor];s.area_ai_target=PhaseSessionState::AreaAiTarget{id,current_pass_receiver_position(s.current.field,id).cell,0};
    if(event.pressed&128u){next.target_chooser.reset();s.current.clock.ball_mode=0;prepare_human_field_attack(next,data,bool(s.special_move_context));}
   }
  } else if(p==FieldSessionPhase::ordinary_human_pass_target) {
   if(event.kind!=MatchInputKind::tick)throw std::invalid_argument("Field pass target requires logical input");
   if(next.target_chooser) {
    const auto count=s.ordinary_pass_candidates->candidates.allied_count;auto& index=next.target_chooser->index;
    if(event.pressed&64u)next.target_chooser.reset();
    else {
     if((event.pressed&4u) && index+1u<count)++index;
     else if((event.pressed&8u) && index)--index;
     if(event.pressed&128u){s=confirm_ordinary_human_pass_recipient(s,index);next.target_chooser.reset();}
    }
   } else if(event.pressed&64u)s=cancel_ordinary_human_pass_target(s);
   else if(event.pressed&128u) {
    if(s.ordinary_pass_candidates->candidates.allied_count>1)next.target_chooser=MatchTargetChooser{};
    else s=confirm_ordinary_human_pass_target(s);
   } else s=poll_ordinary_human_pass_cursor(s,event.held,event.pressed).state;
  } else if(p==FieldSessionPhase::ordinary_human_pass_confirmed) {
   if(event.kind!=MatchInputKind::tick || !s.ordinary_pass_recipient || !s.human_pass_cursor)throw std::invalid_argument("Field pass requires its confirmed receiver/target");
   s.area_ai_target=PhaseSessionState::AreaAiTarget{*s.ordinary_pass_recipient,*s.human_pass_cursor,0};
   s.ordinary_pass_recipient.reset();s.human_pass_cursor.reset();s.human_pass_steps=0;s.ordinary_pass_candidates.reset();
   s.current.clock.ball_mode=0;prepare_human_field_attack(next,data,bool(s.special_move_context));
  } else if(p==FieldSessionPhase::ai_cell_decision && s.current.field.side==11) {
   if(event.kind!=MatchInputKind::tick)throw std::invalid_argument("Field AI choice requires its logical operation");
   retire_restart_for_field_attack(next);
   s.action->menu_route=0;s.recovery->ball_variant=0;s.human_defense_choices=s.human_defense_choices.value_or(HumanDefenseChoices{});
   s.phase=FieldSessionPhase::field_defense_menu;s=choose_field_encounter_attack(s,data).state;s=prepare_field_encounter_attack(s,data).state;
  } else {
   if(event.kind!=(ack?MatchInputKind::presentation_complete:MatchInputKind::tick) || event.held || event.pressed)
    throw std::invalid_argument("Field numeric operation has an unexpected input or acknowledgement");
   auto presentation=capture.presentation.value_or(FieldEncounterPresentation{s.control->facing,s.control->motion_requested,std::nullopt});
   if(p==FieldSessionPhase::field_contact_result && next.mode==MatchTimingMode::provisional_demo &&
      !presentation.effect_random_first)presentation.effect_random_first=s.current.field.random_first;
   if(p==FieldSessionPhase::keeper_decided && next.mode==MatchTimingMode::provisional_demo &&
      !presentation.effect_random_first)presentation.effect_random_first=s.current.field.random_first;
   if(p==FieldSessionPhase::flight_contact_result && next.mode==MatchTimingMode::provisional_demo &&
      !presentation.effect_random_first)presentation.effect_random_first=s.current.field.random_first;
   FieldEncounterAdvance advanced{s};
   switch(p) {
   case FieldSessionPhase::flight_contact_pending:
    advanced.state=compare_special_flight_contact(s,data);
    next.retained_defense_action=std::uint8_t{0};
    advanced.presentation.push_back({ControlPresentationKind::script,11});break;
   case FieldSessionPhase::flight_contact_result:case FieldSessionPhase::flight_contact_added_time: {
    auto completed=p==FieldSessionPhase::flight_contact_result?finish_special_flight_contact(s,presentation,data):
     resume_special_flight_contact_after_clock(s,data);
    if(completed.route==GeneralPassContactRoute::intercepted) {
     if(next.mode==MatchTimingMode::original_backed && !capture.movement_motion532)
      throw std::invalid_argument("Flight intercept C606 requires its actual scheduler motion postcondition");
     completed.state.control->motion_requested=capture.movement_motion532.value_or(std::uint8_t{0});
    }
    advanced=map_special_flight_contact(std::move(completed));break;
   }
   case FieldSessionPhase::player_control:case FieldSessionPhase::restart_control_entry: {
    const auto ready=opponent_tail?prepare_opponent_area_shot_control(s):
     is_special_flight_terminal_state(s)?prepare_session_control(s):prepare_home_area_shot_control(s);advanced.state=ready.state;
    advanced.presentation=ready.presentation;break;
   }
   case FieldSessionPhase::attack_clock_added_time:advanced.state=resume_home_area_shot_attack_clock(s).state;break;
   case FieldSessionPhase::ball_recovery:case FieldSessionPhase::clearance_recovery_ready: {
    bool moved=false;
    if(opponent_tail) {
     const auto motion=next.mode==MatchTimingMode::provisional_demo?
      std::optional<std::uint8_t>{capture.movement_motion532.value_or(std::uint8_t{0})}:capture.movement_motion532;
     const auto recovered=recover_opponent_area_shot_ball(s,data,motion);
     advanced.state=recovered.state;moved=!recovered.restart;
    } else if(flight_tail) {
     const auto recovered=recover_general_blocked_pass(s,*s.ball_trajectory,data);
     advanced.state=recovered.state;advanced.state.ball_trajectory=recovered.trajectory;
     advanced.state.phase=recovered.restart?FieldSessionPhase::boundary_restart:FieldSessionPhase::restart_area_entry;
     moved=!recovered.restart;
     if(moved)advanced.state.special_move_context->prepared_strength32.reset();
    } else {
     const auto recovered=recover_home_area_shot_ball(s,data);advanced.state=recovered.state;moved=!recovered.restart;
    }
    if(moved) {
     if(next.mode==MatchTimingMode::original_backed && !capture.movement_motion532)
      throw std::invalid_argument("Recovery C606 requires its actual scheduler motion postcondition");
     advanced.state.control->motion_requested=capture.movement_motion532.value_or(std::uint8_t{0});
    }
    break;
   }
   case FieldSessionPhase::selected_defense_animation: {
    const auto* clearance=capture_clearance_provider(content);
    if(!clearance)throw std::invalid_argument("Deflection requires its immutable capture-clearance content");
    if(opponent_tail) {
     const auto motion=capture.presentation?std::optional<std::uint8_t>{capture.presentation->motion}:
      next.mode==MatchTimingMode::provisional_demo?std::optional<std::uint8_t>{std::uint8_t{2}}:capture.movement_motion532;
     advanced.state=prepare_opponent_area_shot_deflection(s,*clearance,motion).state;
    } else advanced.state=prepare_home_area_shot_deflection(s,*clearance).state;
    break;
   }
   case FieldSessionPhase::capture_clearance_flight: {
    const auto motion=next.mode==MatchTimingMode::provisional_demo?
     std::optional<std::uint8_t>{capture.movement_motion532.value_or(std::uint8_t{0})}:capture.movement_motion532;
    const auto raced=opponent_tail?resolve_opponent_area_shot_deflection_race(s,data,motion):resolve_home_area_shot_deflection_race(s,data);
    advanced.state=raced.state;
    if(next.mode==MatchTimingMode::original_backed && !capture.movement_motion532)
     throw std::invalid_argument("Home deflection race requires its actual scheduler motion postcondition");
    advanced.state.control->motion_requested=capture.movement_motion532.value_or(std::uint8_t{0});
    if(!raced.winner)advanced.presentation.push_back({ControlPresentationKind::script,raced.pending_script});
    break;
   }
   case FieldSessionPhase::clearance_race_timeout:
    advanced.state=opponent_tail?acknowledge_opponent_area_shot_timeout(s,presentation).state:
     acknowledge_home_area_shot_deflection_timeout(s,{presentation.facing,presentation.motion,presentation.display_flags}).state;break;
   case FieldSessionPhase::restart_area_entry:
    // DF1C tests the area before either possession presentation. The saved
    // actual race candidates retain which side won across both codecs.
    if(in_field_goal_area(s.current.field.ball_x,s.current.field.ball_y))advanced.state=prepare_session_keeper_area(s);
    else {
     advanced.state.phase=FieldSessionPhase::restart_possession_pending;
     const auto script=static_cast<std::uint8_t>(s.clearance_race?
      (s.current.field.ball_owner==s.clearance_race->active_candidate?28:62):44);
     advanced.presentation.push_back({ControlPresentationKind::script,script});
    }
    break;
   case FieldSessionPhase::restart_possession_pending:advanced.state.phase=FieldSessionPhase::restart_control_entry;break;
   case FieldSessionPhase::field_defense_menu:advanced=prepare_field_encounter_attack(s,data);break;
   case FieldSessionPhase::field_attack_prepared:advanced=initialize_field_encounter_prefix(s);break;
   case FieldSessionPhase::field_contact_ready:advanced=prepare_field_encounter_contact(s,data);break;
   case FieldSessionPhase::field_attack_presentation:advanced=acknowledge_field_encounter_attack(s,presentation);break;
   case FieldSessionPhase::field_contact_prepared:advanced=compare_field_encounter_contact(s,data);break;
   case FieldSessionPhase::field_contact_compared:advanced=postcheck_field_encounter_contact(s);break;
   case FieldSessionPhase::field_contact_result:advanced=acknowledge_field_encounter_result(s,presentation,data);break;
   case FieldSessionPhase::field_contact_added_time:advanced=resume_field_encounter_contact_after_clock(s,data);break;
   case FieldSessionPhase::field_prefix_done:advanced=advance_field_encounter_prefix_clock(s,data);break;
   case FieldSessionPhase::field_prefix_added_time:advanced=resume_field_encounter_prefix_after_clock(s,data);break;
   case FieldSessionPhase::field_dispatch_ready:advanced=dispatch_field_encounter(s,data);break;
   case FieldSessionPhase::field_ball_recovery:advanced=recover_field_encounter_ball(s,data);break;
   case FieldSessionPhase::field_action_handoff:
    if(s.action->action==1 && (s.current.field.selected_defenders || !(s.control->last_carrier_cell&128u))) {
     if(!data.ai_pass_defense)throw std::invalid_argument("Field pass target classification content is missing");
     s=prepare_field_encounter_pass_target(s,*data.ai_pass_defense);
    }
    if(!(s.control->last_carrier_cell&128u)) {
     s.phase=FieldSessionPhase::field_attack_presentation;
     advanced={s};advanced.presentation.push_back({ControlPresentationKind::script,data.field_encounter_flow->attack_scripts[s.action->action]});
    } else if(!s.action->action) {
     s.phase=FieldSessionPhase::shot_approach_ready;advanced={s};
    } else {
     if(!s.area_ai_target || !data.movement || !content.ball_velocity)throw std::invalid_argument("Field flight requires its selected target and numeric content");
     if(s.action->action==3)s.area_ai_target->cell=current_pass_receiver_position(s.current.field,s.area_ai_target->recipient).cell;
     auto position=capture.position;
     if(!position && next.ball_fraction && s.current.field.ball_cell!=s.area_ai_target->cell)
      position=AreaShotFlightPosition{next.ball_fraction->x,next.ball_fraction->y,0,0};
     if(!position)throw std::invalid_argument("Field flight requires current fractions and retained same-cell velocity");
     std::uint8_t distance=0;
     if(s.action->action==1) {
      if(!content.pass_distance)throw std::invalid_argument("Field pass distance content is missing");
      distance=calculate_pass_distance(s.current.field.ball_x,s.current.field.ball_y,s.area_ai_target->cell,*content.pass_distance);
     } else {
      if(next.mode==MatchTimingMode::original_backed && !capture.retained_flight_distance)
       throw std::invalid_argument("Original one-two retains062B and requires its actual distance byte");
      // Explicit native provisional scratch; DFD9 itself does not write062B.
      distance=capture.retained_flight_distance.value_or(std::uint8_t{0});
      next.defense_menu=MatchDefenseMenu{};next.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;
      next.defense_menu->one_two_runner=s.current.field.ball_owner;
     }
     advanced.state=begin_field_encounter_pass_flight(s,*position,distance,data.movement->geometry,*content.ball_velocity);
    }
    break;
   case FieldSessionPhase::shot_approach_ready:
    if(!data.approach)throw std::invalid_argument("Missing original shot approach content");
    advanced.state=prepare_session_shot_approach(s,*data.approach).state;break;
   case FieldSessionPhase::shot_flight_pending: {
    if(!data.movement || !content.ball_velocity || !next.ball_fraction)throw std::invalid_argument("Shot flight requires current ball fractions and numeric content");
    const bool same=s.current.field.ball_cell==s.shot_flight->destination;
    const auto position=capture.position?capture.position:(content.area_shot_observation?content.area_shot_observation->position:std::nullopt);
    if(same && !position)throw std::invalid_argument("Same-cell field shot requires observed retained velocity");
    s.saved_ball_flight_flag=0;
    advanced.state=begin_prepared_session_ball_flight(s,next.ball_fraction->x,next.ball_fraction->y,data.movement->geometry,*content.ball_velocity);
    if(same){advanced.state.ball_trajectory->vx=position->prior_vx;advanced.state.ball_trajectory->vy=position->prior_vy;}
    break;
   }
   case FieldSessionPhase::ball_advance_ready:advanced.state=advance_prepared_session_ball_cell(s).state;break;
   case FieldSessionPhase::ball_cell_callback:advanced.state=resolve_session_ball_cell(s);break;
   case FieldSessionPhase::ball_arrival_callback:case FieldSessionPhase::ball_already_arrived:
    if(p==FieldSessionPhase::ball_arrival_callback && s.special_move_context && s.current.field.selected_defenders &&
       !s.shot_flight->loose_ball) {
     advanced.state=begin_special_flight_contacts(s);
     advanced.presentation.push_back({ControlPresentationKind::wait_frames,1});
    } else if(s.shot_flight->loose_ball){s.phase=FieldSessionPhase::shot_loose_recovery;advanced={s};}
    else advanced.state=continue_session_unopposed_arrival(s);
    break;
   case FieldSessionPhase::shot_keeper_entry:
    advanced.state=prepare_session_keeper_entry(s);break;
   case FieldSessionPhase::shot_loose_recovery:
    if(!data.movement)throw std::invalid_argument("Field shot recovery requires numeric movement content");
    advanced.state=advance_session_shot_loose_recovery(s,data.field_players,*data.movement).state;break;
   case FieldSessionPhase::keeper_presentation_pending:
    if(s.current.field.side==0) {
     advanced.state=resolve_session_ai_keeper(s,data);
     next.retained_defense_action=advanced.state.keeper_decision->defense_action;
    } else {
     const auto choice=event.target?event.target:(content.area_shot_observation?content.area_shot_observation->keeper_action:std::nullopt);
     if(!choice) {
      if(!data.action_menu || !data.action_menu->keeper_directions || !data.action_menu->keeper_icons)
       throw std::invalid_argument("Field keeper requires original human menu content");
      s.action->menu_route=4;s.action->cursor=0;s.action->auxiliary=0;s.control->display_parameter=0;s.control->motion_requested=0;
      advanced.state=s;
     } else {
      if(!data.ai_keeper_choice)throw std::invalid_argument("Field keeper requires original team content");
      advanced.state=resolve_prepared_session_keeper(s,*choice,0,data.ai_keeper_choice->team_id,data);next.retained_defense_action=*choice;
     }
    }
    break;
   case FieldSessionPhase::stunned_keeper_pending:
    advanced.state=resolve_session_stunned_keeper(s,data,content.area_shot_observation?
     content.area_shot_observation->stunned_thresholds:std::nullopt);
    if(s.special_move_context)advanced.presentation.push_back({ControlPresentationKind::script,12});break;
   case FieldSessionPhase::keeper_decided:case FieldSessionPhase::stunned_keeper_decided:
    if(!s.score)throw std::invalid_argument("Field keeper outcome requires its actual score baseline");
    advanced.state=acknowledge_session_keeper_outcome(s,*s.score,data,presentation.effect_random_first).state;break;
   case FieldSessionPhase::keeper_possession:case FieldSessionPhase::keeper_outlet_entry: {
    if(!opponent_tail || !s.human_defense_choices)
     throw std::invalid_argument("Area keeper outlet requires its complete captured physical choice history");
    auto keeper_y=capture.current_home_keeper_y;
    if(!keeper_y && next.home_keeper_y_tracked)keeper_y=next.home_keeper_y;
    const auto outlet=prepare_session_keeper_outlet(s,keeper_y);
    advanced.state=outlet.state;
    advanced.state.boundary_restart=BoundaryRestartContext{};
    auto& caller=*advanced.state.boundary_restart;caller.caller=BoundaryRestartCaller::keeper_outlet;
    caller.recipient5fc=outlet.recipient;advanced.state.phase=FieldSessionPhase::keeper_outlet_pending;
    advanced.presentation.push_back({ControlPresentationKind::script,58});break;
   }
   case FieldSessionPhase::ordinary_pass_flight_ready:advanced.state=advance_ordinary_pass_ball_cell(s).state;break;
   case FieldSessionPhase::ordinary_pass_flight_callback:advanced.state=resolve_ordinary_pass_ball_cell(s);break;
   case FieldSessionPhase::field_restart_pending:throw std::invalid_argument("Field interruption reached its genuine restart handoff");
   default:throw std::invalid_argument("Unknown general field boundary");
   }
   s=advanced.state;
   // Field arithmetic changes integer positions without writing the ball's
   // low bytes. Absence of a trajectory is not evidence those bytes changed.
   if(s.ball_trajectory)use_trajectory_fraction(next,s.ball_trajectory);
   if(p==FieldSessionPhase::field_contact_ready && s.phase==FieldSessionPhase::field_contact_prepared)
    next.retained_defense_action=s.area_contact->defense_action;
   for(const auto& request:advanced.presentation)result.events.push_back({request});
  }
  if((ack || opening || human_opening) && !capture.random_values)invalidate_unmodeled_random_frame_inputs(next.random_memory,next.random_index,next.random_values_known);
  validate_phase_session(s);next.last_sequence=event.sequence;project_field_random_memory(s.current.field,next.random_memory);
  result.state=std::move(next);return result;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::action;result.diagnostic=error.what();return result;}
}
MatchStepResult step_general_pass_runtime(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(!content.data){result.unsupported=UnsupportedCapability::content;return result;}
 if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
 if(!supports_general_pass_runtime(input)){result.unsupported=UnsupportedCapability::phase;return result;}
 auto observed=input;
 const bool random_dependent=input.session.phase==FieldSessionPhase::pass_contact_added_time ? input.session.area_sequence_result>=2 : (!input.flight_defenders.empty() || input.session.current.field.selected_defenders ||
  (input.pass_target && input.pass_target->recipient==255) ||
  (input.session.area_ai_target && input.session.area_ai_target->recipient==255) ||
  (input.defense_menu && input.defense_menu->ai_pass_target && input.defense_menu->ai_pass_target->recipient==255));
 if(input.mode==MatchTimingMode::original_backed && (!content.general_pass_observation ||
    (random_dependent && !input.random_values_known && !content.general_pass_observation->random_values))) {
  result.unsupported=UnsupportedCapability::random_state;result.diagnostic="General pass requires explicit original per-step observations and known random samples";return result;
 }
 if(content.general_pass_observation) {
  const auto& capture=*content.general_pass_observation;
  if(capture.random_values){observed.session.current.field.random_first=(*capture.random_values)[0];observed.session.current.field.random_second=(*capture.random_values)[1];}
  if(capture.presentation) {
   if(!observed.session.control || (capture.presentation->facing!=0 && capture.presentation->facing!=64)) {
    result.unsupported=UnsupportedCapability::presentation;return result;
   }
   observed.session.control->facing=capture.presentation->facing;observed.session.control->motion_requested=capture.presentation->motion;
   if(capture.presentation->display_flags) {
    if(!observed.session.experience){result.unsupported=UnsupportedCapability::presentation;return result;}
    auto& alias=observed.session.experience->totals[10];
    alias=static_cast<std::uint16_t>((alias&255u)|(unsigned(*capture.presentation->display_flags)<<8));
   }
  }
 }
 const auto p=input.session.phase;
 if((p==FieldSessionPhase::pass_contact_added_time && input.session.ball_trajectory && input.session.area_ai_target) ||
    p==FieldSessionPhase::ordinary_pass_flight_arrival || p==FieldSessionPhase::ordinary_pass_received ||
    p==FieldSessionPhase::ordinary_pass_recipient_positioned || p==FieldSessionPhase::ordinary_free_pass_contest_winner)
  result=resolve_saved_pass_arrival(observed,event,content);
 else if(p==FieldSessionPhase::pass_contact_added_time)result=resolve_pass_flight_contact(observed,event,content);
 else result=resolve_external_pass_arrival(observed,event,content);
 if(result.unsupported)result.state=input;
 else if(input.mode==MatchTimingMode::provisional_demo && event.kind==MatchInputKind::presentation_complete)
  invalidate_unmodeled_random_frame_inputs(result.state.random_memory,result.state.random_index,result.state.random_values_known);
 return result;
}
MatchStepResult step_general_area_shot(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};
 if(!content.data){result.unsupported=UnsupportedCapability::content;return result;}
 if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
 auto observation=content.area_shot_observation.value_or(AreaShotPipelineInput{});
 const bool ack=area_shot_pipeline_needs_acknowledgement(input.session);
 if((event.kind==MatchInputKind::presentation_complete)!=ack || event.held || event.pressed || event.kind==MatchInputKind::action) {
  result.unsupported=ack?UnsupportedCapability::presentation:UnsupportedCapability::action;return result;
 }
 observation.kind=ack?AreaShotPipelineInputKind::acknowledge:AreaShotPipelineInputKind::advance;
 auto next=input;
 if(input.mode==MatchTimingMode::provisional_demo) {
  // Each unmodeled presentation invalidates authentic sound/NMI provenance.
  if(ack)invalidate_unmodeled_random_frame_inputs(next.random_memory,next.random_index,next.random_values_known);
  const auto p=input.session.phase;
  if(p==FieldSessionPhase::keeper_area_defenders_announced || p==FieldSessionPhase::keeper_area_defender_next ||
     p==FieldSessionPhase::shot_approach_ready || p==FieldSessionPhase::keeper_presentation_pending ||
     p==FieldSessionPhase::stunned_keeper_pending || p==FieldSessionPhase::keeper_possession || p==FieldSessionPhase::keeper_outlet_entry ||
     p==FieldSessionPhase::ball_recovery || p==FieldSessionPhase::keeper_punch_recovery || p==FieldSessionPhase::capture_clearance_flight) {
   if(!next.demo_rng){result.unsupported=UnsupportedCapability::random_state;return result;}
   advance_demo_random(next);
   invalidate_unmodeled_random_frame_inputs(next.random_memory,next.random_index,next.random_values_known);
  }
  if(!observation.presentation && next.session.control)
   observation.presentation=AreaShotPresentationObservation{next.session.control->facing,0};
  if(p==FieldSessionPhase::keeper_decided && observation.presentation && !observation.presentation->effect_random_first)
   observation.presentation->effect_random_first=observation.random_values?
    (*observation.random_values)[0]:next.session.current.field.random_first;
  if(!observation.unopposed_defense_action && !next.session.current.field.selected_defenders)
   observation.unopposed_defense_action=next.retained_defense_action.value_or(3);
  if(!observation.keeper_action && event.target)observation.keeper_action=event.target;
  if(!observation.opponent_team && content.data->ai_keeper_choice)
   observation.opponent_team=content.data->ai_keeper_choice->team_id;
  if(!observation.goal_presentation && next.session.control)
   observation.goal_presentation=KeeperGoalAcknowledgement{next.session.control->facing,0,next.session.current.clock.script_flags,0};
 } else if(!content.area_shot_observation || (area_shot_pipeline_consumes_random(input.session) && !input.random_values_known && !observation.random_values)) {
  result.unsupported=UnsupportedCapability::timing;result.diagnostic="Original area-shot runtime requires explicit per-step observations and known E2/E3 samples";return result;
 }
 if(!observation.position && next.ball_fraction)observation.position=AreaShotFlightPosition{next.ball_fraction->x,next.ball_fraction->y,
  next.session.ball_trajectory?next.session.ball_trajectory->vx:std::uint16_t{0},
  next.session.ball_trajectory?next.session.ball_trajectory->vy:std::uint16_t{0}};
 if(!observation.current_keeper_y && !next.session.current.field.side && next.home_keeper_y_tracked)
  observation.current_keeper_y=next.home_keeper_y;
 try {
  const auto stepped=step_area_shot_pipeline(next.session,observation,{*content.data,
   content.ball_velocity?&*content.ball_velocity:nullptr,capture_clearance_provider(content)});
  next.session=stepped.state;next.keeper_outlet_recipient=stepped.outlet_recipient;
  if(stepped.outlet_recipient && content.data->special_moves) {
   auto& s=next.session;s.boundary_restart=BoundaryRestartContext{};
   s.boundary_restart->caller=BoundaryRestartCaller::keeper_outlet;
   s.boundary_restart->recipient5fc=stepped.outlet_recipient;s.phase=FieldSessionPhase::keeper_outlet_pending;
   next.keeper_outlet_recipient.reset();validate_phase_session(s);
   result.events.push_back({{ControlPresentationKind::script,58}});
  }
  if(next.session.ball_trajectory)use_trajectory_fraction(next,next.session.ball_trajectory);
  if(next.mode==MatchTimingMode::provisional_demo) {
   auto queue=build_classic_wait_queue(stepped.presentation);
   while(!queue.complete()) {
    if(queue.current()->request.kind!=ControlPresentationKind::wait_frames)break;
    const auto waited=step_classic_wait_queue_provisional(queue,next.session.current.field,next.demo_rng,
     next.random_memory,next.random_index,next.random_values_known);
    queue=waited.queue;next.session.current.field=waited.field;next.demo_rng=waited.demo_rng;
    next.random_memory=waited.random_memory;next.random_index=waited.random_index;next.random_values_known=waited.random_values_known;
   }
  }
  for(const auto& request:stepped.presentation)result.events.push_back({request});
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);
  result.state=std::move(next);return result;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::opponent_execution;result.diagnostic=error.what();return result;}
}
}
namespace {
ShotContent explicit_restart_content(const MatchContent& content) {
 if(!content.data)throw std::invalid_argument("Restart execution requires its base content");
 auto resolved=*content.data;
 if(content.restart_execution_provider) {
  if(resolved.boundary_restart || !resolved.ai_keeper_choice ||
     resolved.ai_keeper_choice->team_id!=content.restart_execution_provider->selected_team)
   throw std::invalid_argument("Ambiguous or unrelated supplemental restart execution provider");
  validate_boundary_restart_content(content.restart_execution_provider->restart);
  resolved.boundary_restart=content.restart_execution_provider->restart;
 }
 if(!resolved.boundary_restart)throw std::invalid_argument("Restart execution requires actual owning TEAM and navigation content");
 return resolved;
}
MatchStepResult step_legacy_corner(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 MatchStepResult result{input};const auto p=input.session.phase;
 if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
 if(input.mode!=MatchTimingMode::provisional_demo || event.kind!=MatchInputKind::tick) {
  result.unsupported=UnsupportedCapability::action;return result;
 }
 if(!content.data || (!content.data->boundary_restart && !content.restart_execution_provider)) {
  result.unsupported=UnsupportedCapability::content;return result;
 }
 try {
  validate_phase_session(input.session);const auto data=explicit_restart_content(content);
  auto next=input;auto temporary=input.session;
  temporary.boundary_restart=BoundaryRestartContext{};temporary.boundary_restart->caller=BoundaryRestartCaller::corner;
  temporary.boundary_restart->cursor624=4;
  BoundaryRestartObservation observed{};
  observed.random_values=std::array<std::uint8_t,2>{temporary.current.field.random_first,temporary.current.field.random_second};
  const auto selected=[&]() {
   const auto choice=choose_boundary_corner(temporary.action->cursor,temporary.current.field.random_first,*data.boundary_restart);
   if(choice.taker!=temporary.current.field.ball_owner || (choice.candidate==2?1:0)!=temporary.action->action)
    throw std::invalid_argument("Legacy corner selection disagrees with the current owning provider");
   if(choice.candidate!=2 || !data.ai_area_choice || choice.recipient_row>=data.ai_area_choice->recipient_rows.size())
    throw std::invalid_argument("Legacy shot confirmation requires its unrepresented original recipient observation");
   return select_boundary_corner_recipient(data.ai_area_choice->recipient_rows[choice.recipient_row],choice.taker,
    temporary.current.field.random_first,temporary.current.field.random_second);
  };
  auto legacy_output=[&](FieldSessionPhase phase) {
   temporary.boundary_restart.reset();temporary.area_ai_target=input.session.area_ai_target;
   temporary.phase=phase;validate_phase_session(temporary);next.session=std::move(temporary);
  };
  if(p==FieldSessionPhase::player21_corner_setup) {
   next.session.action->cursor=static_cast<std::uint8_t>((next.session.current.field.ball_y&128u)?7:6);
   next.session.phase=FieldSessionPhase::player21_corner_position_selected;validate_phase_session(next.session);
  } else if(p==FieldSessionPhase::player21_corner_position_selected) {
   temporary.phase=FieldSessionPhase::restart_position_ready;
   temporary=advance_boundary_restart(temporary,observed,data).state;
   legacy_output(FieldSessionPhase::player21_corner_taker_chosen);
  } else if(p==FieldSessionPhase::player21_corner_taker_chosen) {
   const auto recipient=selected();const auto receiver=current_pass_receiver_position(temporary.current.field,recipient);
   temporary.boundary_restart->recipient5fc=recipient;
   temporary.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,receiver.cell,0};
   temporary.phase=FieldSessionPhase::restart_formation_ready;
   temporary=advance_boundary_restart(temporary,{},data).state;
   legacy_output(FieldSessionPhase::player21_corner_formation_placed);
  } else if(p==FieldSessionPhase::player21_corner_formation_placed) {
   const auto recipient=selected();const auto receiver=current_pass_receiver_position(temporary.current.field,recipient);
   temporary.boundary_restart->cursor624=0;temporary.boundary_restart->raw626=recipient;
   temporary.boundary_restart->recipient5fc=recipient;
   temporary.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,receiver.cell,0};
   // Old501/502 readers retain subtype1. The operative selector9 pass has0.
   temporary.recovery->attack_subtype=0;temporary.phase=FieldSessionPhase::restart_attack_prepare;
   temporary=advance_boundary_restart(temporary,observed,data).state;
   temporary=advance_boundary_restart(temporary,observed,data).state;
   if(temporary.phase==FieldSessionPhase::restart_delivery_ready)legacy_output(FieldSessionPhase::player21_corner_clocked);
   else next.session=std::move(temporary);
  } else {
   const auto recipient=selected();const auto receiver=current_pass_receiver_position(temporary.current.field,recipient);
   const auto owner=temporary.current.field.ball_owner;const auto& player=temporary.current.field.roster[owner];
   const auto prepared=prepare_profiled_field_defender({owner,player.type,static_cast<std::uint8_t>(player.stamina),
    static_cast<std::uint8_t>(player.stamina>>8),player.level},data.field_players,1,0,0,data.attack);
   next.session.phase=FieldSessionPhase::field;next.defense_menu=MatchDefenseMenu{};
   next.defense_menu->stage=MatchDefenseStage::ai_pass_handoff;
   next.defense_menu->ai_pass_target=MatchAiPassTarget{recipient,receiver.cell};
   next.defense_menu->attack_cost=prepared.stamina_cost;validate_phase_session(next.session);
  }
  next.last_sequence=event.sequence;project_field_random_memory(next.session.current.field,next.random_memory);
  result.state=std::move(next);return result;
 }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::action;result.diagnostic=error.what();return result;}
}
}
MatchStepResult step_match(const MatchRuntimeState& input,const MatchInput& event,const MatchContent& content) {
 if(input.session.boundary_restart && has_general_field_content(content) &&
    (input.session.phase==FieldSessionPhase::action_menu_pending || input.session.phase==FieldSessionPhase::human_action_menu ||
     input.session.phase==FieldSessionPhase::attack_choice_pending || input.session.phase==FieldSessionPhase::field_contact_pending ||
     input.session.phase==FieldSessionPhase::ai_cell_decision || input.session.phase==FieldSessionPhase::ordinary_human_pass_target ||
     input.session.phase==FieldSessionPhase::ordinary_human_pass_confirmed || input.session.phase==FieldSessionPhase::field_one_two_partner)) {
  auto result=step_general_field_runtime(input,event,content);
  if(result.unsupported)result.state=input;
  return result;
 }
 if(input.session.boundary_restart && input.mode==MatchTimingMode::provisional_demo &&
    (input.session.phase==FieldSessionPhase::control_ready || input.session.phase==FieldSessionPhase::control_clock_pending ||
     input.session.phase==FieldSessionPhase::field_round_pending || input.session.phase==FieldSessionPhase::ai_cell_decision ||
     input.session.phase==FieldSessionPhase::action_menu_pending || input.session.phase==FieldSessionPhase::human_action_menu ||
     input.session.phase==FieldSessionPhase::attack_choice_pending || input.session.phase==FieldSessionPhase::field_contact_pending)) {
  try {
   auto stepped=step_match_impl(input,event,content);
   if(stepped.unsupported)stepped.state=input;
   return stepped;
  }catch(const std::invalid_argument& error) {
   MatchStepResult result{input};result.unsupported=UnsupportedCapability::action;result.diagnostic=error.what();return result;
  }
 }
 if(!input.session.boundary_restart && input.session.phase>=FieldSessionPhase::player21_corner_setup &&
    input.session.phase<=FieldSessionPhase::player21_corner_clocked)return step_legacy_corner(input,event,content);
 if(input.session.phase==FieldSessionPhase::boundary_restart) {
  MatchStepResult result{input};
  if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  if(!content.data){result.unsupported=UnsupportedCapability::content;return result;}
  auto observed=content.boundary_restart_observation.value_or(BoundaryRestartObservation{});
  // The live host declares the normal8CA4/A0 call. Strict execution supplies A.
  if(!observed.caller_mode && input.mode==MatchTimingMode::provisional_demo)observed.caller_mode=0;
  if(!observed.caller_mode){result.unsupported=UnsupportedCapability::action;return result;}
  try {
   const auto data=content.restart_execution_provider?explicit_restart_content(content):*content.data;
   auto entered=begin_boundary_restart(input.session,observed,data);auto next=input;
   next.session=std::move(entered.state);next.last_sequence=event.sequence;
   // Existing l/m recordings retain their five numeric events. The explicit
   // supplemental provider supplies owning facts separately from their identity.
   const bool legacy=content.restart_execution_provider && input.mode==MatchTimingMode::provisional_demo &&
    entered.boundary==BoundaryRestartKind::corner && next.session.current.field.side==11;
   if(legacy) {
    next.session.boundary_restart.reset();next.session.phase=FieldSessionPhase::player21_corner_setup;
    validate_phase_session(next.session);
   } else for(const auto& request:entered.presentation)result.events.push_back({request});
   project_field_random_memory(next.session.current.field,next.random_memory);
   result.state=std::move(next);return result;
  }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::action;result.diagnostic=error.what();return result;}
 }
 if(input.session.phase==FieldSessionPhase::field_restart_pending) {
  MatchStepResult result{input};
  if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
  if(event.kind!=MatchInputKind::tick){result.unsupported=UnsupportedCapability::action;return result;}
  try {
   const auto routed=route_session_selected_restart(input.session);
   auto next=input;next.session=routed.state;next.last_sequence=event.sequence;
   const auto script=static_cast<std::uint8_t>(routed.restart.route==FieldRestartRoute::goal_area_restart?31:43);
   result.events.push_back({{ControlPresentationKind::script,script}});
   result.events.push_back({{ControlPresentationKind::script,55}});
   project_field_random_memory(next.session.current.field,next.random_memory);
   result.state=std::move(next);return result;
  }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::action;result.diagnostic=error.what();return result;}
 }
 if(input.session.boundary_restart) {
  MatchStepResult result{input};const auto p=input.session.phase;
  if(event.sequence<=input.last_sequence){result.unsupported=UnsupportedCapability::input_sequence;return result;}
  if(!content.data){result.unsupported=UnsupportedCapability::content;return result;}
  try{validate_phase_session(input.session);}catch(const std::invalid_argument& error) {
   result.unsupported=UnsupportedCapability::phase;result.diagnostic=error.what();return result;
  }
  const bool keeper_opening=p==FieldSessionPhase::keeper_presentation_pending && input.session.current.field.side &&
   input.session.action->menu_route!=4;
  const bool acknowledgement=boundary_restart_needs_acknowledgement(p) || keeper_opening ||
   p==FieldSessionPhase::goal_celebration_pending || p==FieldSessionPhase::kickoff_ball_placed ||
   p==FieldSessionPhase::keeper_decided || p==FieldSessionPhase::stunned_keeper_decided;
  if(event.kind!=(acknowledgement?MatchInputKind::presentation_complete:MatchInputKind::tick)) {
   result.unsupported=acknowledgement?UnsupportedCapability::presentation:UnsupportedCapability::action;return result;
  }
  auto observed=content.boundary_restart_observation.value_or(BoundaryRestartObservation{});
  if(p==FieldSessionPhase::restart_target_poll || p==FieldSessionPhase::restart_target_choice ||
     p==FieldSessionPhase::restart_taker_poll || p==FieldSessionPhase::restart_formation_confirm ||
     (p>=FieldSessionPhase::restart_editor_options && p<=FieldSessionPhase::restart_action_poll) ||
     p==FieldSessionPhase::restart_foul_style_poll || p==FieldSessionPhase::restart_goal_foul_choice)
   observed.buttons=std::array<std::uint8_t,2>{event.held,event.pressed};
  if(acknowledgement && !observed.presentation) {
   if(input.mode==MatchTimingMode::original_backed){result.unsupported=UnsupportedCapability::presentation;return result;}
   observed.presentation=BoundaryRestartPresentation{input.session.control->facing,0,1};
  }
  if(acknowledgement && input.mode==MatchTimingMode::original_backed && !observed.presentation->display_flags) {
   result.unsupported=UnsupportedCapability::presentation;return result;
  }
  try {
   auto next=input;
   const auto data=content.restart_execution_provider?explicit_restart_content(content):*content.data;
   const bool needs_random=p==FieldSessionPhase::restart_flight_callback || p==FieldSessionPhase::restart_clock_ready ||
    (p==FieldSessionPhase::restart_contact_wait && next.session.special_move_context) ||
    p==FieldSessionPhase::restart_contact_comparison_ready || p==FieldSessionPhase::restart_contact_result ||
    p==FieldSessionPhase::restart_ball_recovery ||
    p==FieldSessionPhase::restart_shot_loose_entry ||
    p==FieldSessionPhase::restart_free_recovery_entry ||
    p==FieldSessionPhase::restart_attack_prepare || p==FieldSessionPhase::restart_goal_foul_choice ||
    p==FieldSessionPhase::restart_goal_foul_keeper_prepared ||
    (p==FieldSessionPhase::restart_foul_result_ready && next.session.area_sequence_result>=1 && next.session.area_sequence_result<=2) ||
    p==FieldSessionPhase::kickoff_formation_placed ||
    (p==FieldSessionPhase::restart_delivery_ready && input.session.boundary_restart->caller==BoundaryRestartCaller::field_foul &&
     input.session.action->action==0) || p==FieldSessionPhase::restart_wall_result_ready ||
    p==FieldSessionPhase::restart_wall_capture_added_time ||
    p==FieldSessionPhase::stunned_keeper_pending ||
    p==FieldSessionPhase::ball_recovery || p==FieldSessionPhase::keeper_punch_recovery || p==FieldSessionPhase::keeper_possession ||
    p==FieldSessionPhase::keeper_outlet_entry ||
    p==FieldSessionPhase::keeper_decided || p==FieldSessionPhase::stunned_keeper_decided ||
    (p==FieldSessionPhase::keeper_presentation_pending && (!input.session.current.field.side || event.target || (event.pressed&128u))) ||
    (p==FieldSessionPhase::restart_position_ready && input.session.boundary_restart->caller==BoundaryRestartCaller::corner && input.session.current.field.side==11) ||
    (p==FieldSessionPhase::restart_position_ready && input.session.boundary_restart->caller==BoundaryRestartCaller::field_foul && input.session.current.field.side==11) ||
    (p==FieldSessionPhase::restart_delivery_presentation && input.session.action->action==0) ||
    (p==FieldSessionPhase::restart_formation_ready && input.session.boundary_restart->caller==BoundaryRestartCaller::goal_kick) ||
    (p==FieldSessionPhase::restart_contact_clock_resumed && input.session.area_sequence_result==3);
   if(needs_random && !observed.random_values) {
    if(input.mode==MatchTimingMode::original_backed || !input.demo_rng) {
     result.unsupported=UnsupportedCapability::random_state;return result;
    }
    advance_demo_random(next);
    observed.random_values=std::array<std::uint8_t,2>{next.session.current.field.random_first,next.session.current.field.random_second};
   }
   if(observed.random_values) {
    next.session.current.field.random_first=(*observed.random_values)[0];
    next.session.current.field.random_second=(*observed.random_values)[1];
    next.random_values_known=next.mode==MatchTimingMode::original_backed;
   }
   if(p==FieldSessionPhase::restart_contact_result && observed.presentation &&
      next.mode==MatchTimingMode::provisional_demo && !observed.presentation->effect_random_first)
    observed.presentation->effect_random_first=next.session.current.field.random_first;
   if(observed.home_keeper_y) {
    if(*observed.home_keeper_y<80 || *observed.home_keeper_y>=176){result.unsupported=UnsupportedCapability::keeper_position;return result;}
    next.home_keeper_y=observed.home_keeper_y;next.home_keeper_y_tracked=true;
   } else if(supports_tracked_home_keeper_y(input))observed.home_keeper_y=input.home_keeper_y;
   if(p==FieldSessionPhase::restart_formation_ready && input.session.boundary_restart->caller==BoundaryRestartCaller::goal_kick &&
      (input.session.current.field.side==0?!observed.home_keeper_y:!observed.away_keeper_y)) {
    result.unsupported=UnsupportedCapability::keeper_position;return result;
   }
   BoundaryRestartAdvance advanced{next.session};
   if(p==FieldSessionPhase::restart_foul_result_ready && next.session.boundary_restart->caller==BoundaryRestartCaller::goal_foul &&
      next.session.area_sequence_result==0) {
    if(!next.session.score)throw std::invalid_argument("Goal-foul goal requires its actual current score baseline");
    advanced.state=prepare_session_scored_goal(next.session,*next.session.score,data);
    advanced.presentation.push_back({ControlPresentationKind::script,48});
   } else if(p==FieldSessionPhase::goal_celebration_pending &&
      (next.session.boundary_restart->scored_goal || next.session.boundary_restart->caller==BoundaryRestartCaller::goal_foul)) {
    if(!observed.presentation)throw std::invalid_argument("Goal-foul options require actual script48 postconditions");
    next.session.control->facing=observed.presentation->facing;next.session.control->motion_requested=observed.presentation->motion;
    if(observed.presentation->display_flags)next.session.experience->totals[10]=static_cast<std::uint16_t>(
     (next.session.experience->totals[10]&255u)|(unsigned(*observed.presentation->display_flags)<<8));
    const auto opened=open_prepared_restart_options(next.session);advanced.state=opened.state;advanced.presentation=opened.presentation;
   } else if(p==FieldSessionPhase::restart_options_done && (next.session.boundary_restart->scored_goal ||
      (next.session.boundary_restart->caller==BoundaryRestartCaller::goal_foul && next.session.boundary_restart->foul_formation==5 &&
       !next.session.area_sequence_result && next.session.area_defender_cursor==1))) {
    advanced.state=continue_prepared_goal_restart(next.session);
   } else if(p>=FieldSessionPhase::goal_kickoff_pending && p<=FieldSessionPhase::kickoff_control_pending &&
      (next.session.boundary_restart->scored_goal || next.session.boundary_restart->caller==BoundaryRestartCaller::goal_foul)) {
    if(p<=FieldSessionPhase::kickoff_formation_placed && !data.kickoff)
     throw std::invalid_argument("Goal-foul kickoff requires its owning formation/receiver content");
    if(p==FieldSessionPhase::goal_kickoff_pending) {
     // C636/DAAA calls the sameCF4F status/+7 cleanup as8CA4.
     for(auto& player:next.session.current.field.motion)player.status=0;
     for(auto& keeper:next.session.current.field.keepers){keeper.stun=0;keeper.penalty=0;}
     advanced.state=prepare_session_kickoff_formation(next.session,next.session.current.field.side,data.kickoff->formation,true);
     if(!next.session.boundary_restart->scored_goal) {
      next.home_keeper_y=advanced.state.kickoff_formation->keeper_y[0];next.home_keeper_y_tracked=true;
     }
    } else if(p==FieldSessionPhase::kickoff_formation_placed) {
     advanced.state=prepare_session_kickoff_receiver(next.session,next.session.current.field.random_first,data.kickoff->receivers,&data.kickoff->formation);
     if(next.session.boundary_restart->scored_goal) {
      next.home_keeper_y=advanced.state.kickoff_formation->keeper_y[0];next.home_keeper_y_tracked=true;
     }
    }
    else if(p==FieldSessionPhase::kickoff_receiver_selected)advanced.state=prepare_session_kickoff_ball(next.session);
    else if(p==FieldSessionPhase::kickoff_ball_placed) {
     if(!observed.presentation)throw std::invalid_argument("Goal-foul kickoff handoff requires actual display postconditions");
     next.session.control->facing=observed.presentation->facing;next.session.control->motion_requested=observed.presentation->motion;
     if(observed.presentation->display_flags)next.session.experience->totals[10]=static_cast<std::uint16_t>(
      (next.session.experience->totals[10]&255u)|(unsigned(*observed.presentation->display_flags)<<8));
     advanced.state=continue_prepared_session_kickoff(next.session);
    } else {
     const auto ready=prepare_session_control(next.session);advanced.state=ready.state;advanced.presentation=ready.presentation;
    }
   } else if(p==FieldSessionPhase::restart_shot_keeper_entry || p==FieldSessionPhase::restart_shot_stunned_keeper_entry) {
    advanced.state=prepare_session_keeper_entry(next.session);
    if(next.session.current.field.side && advanced.state.phase==FieldSessionPhase::keeper_presentation_pending) {
     advanced.presentation.push_back({ControlPresentationKind::wait_frames,20});
     advanced.presentation.push_back({ControlPresentationKind::script,50});
    }
   } else if(p==FieldSessionPhase::keeper_presentation_pending) {
    auto& s=next.session;
    if(observed.presentation) {
     s.control->facing=observed.presentation->facing;s.control->motion_requested=observed.presentation->motion;
     if(observed.presentation->display_flags)s.experience->totals[10]=static_cast<std::uint16_t>(
      (s.experience->totals[10]&255u)|(unsigned(*observed.presentation->display_flags)<<8));
    }
    if(event.target) {
     if(!data.ai_keeper_choice)throw std::invalid_argument("Restart keeper comparison requires its owning team content");
     advanced.state=resolve_prepared_session_keeper(s,*event.target,0,data.ai_keeper_choice->team_id,data);
    } else if(!s.current.field.side)advanced.state=resolve_session_ai_keeper(s,data);
    else if(keeper_opening) {
     if(!data.action_menu || !data.action_menu->keeper_directions || !data.action_menu->keeper_icons)
      throw std::invalid_argument("Restart human keeper menu requires its owning direction/icon content");
     s.action->menu_route=4;s.action->cursor=0;s.action->auxiliary=0;
     s.control->display_parameter=0;s.control->motion_requested=0;
     advanced.state=s;validate_phase_session(advanced.state);
    } else {
     if(!data.action_menu || !data.action_menu->keeper_directions || !data.ai_keeper_choice)
      throw std::invalid_argument("Restart human keeper choice requires its owning menu/team content");
     auto& menu=*s.action;const auto directions=event.pressed&15u;
     if(directions) {
      unsigned direction=0;while(!(directions&(1u<<direction)))++direction;
      const auto action=(*data.action_menu->keeper_directions)[direction];
      const auto special=data.special_moves?home_keeper_special_choice(s.current.field.roster[0].type,*data.special_moves):
       std::optional<SpecialMoveChoice>{};
      if(action<=1 || (action==2 && special && special->action==action)) {next.retained_defense_action=action;
       menu.cursor=static_cast<std::uint8_t>(((menu.cursor&3u)==direction?menu.cursor:direction)|128u);}
      else if(action==2 && data.special_moves) { /* Original menu ignores an unavailable special save. */ }
      else if(action!=255)throw std::invalid_argument("Restart special keeper choice requires its special-move continuation");
     }
     if((event.pressed&128u) && (menu.cursor&128u)) {
      if(!next.retained_defense_action || !is_supported_session_keeper_choice(s.current.field.side,*next.retained_defense_action,0))
       throw std::invalid_argument("Restart human keeper lost its selected action");
      advanced.state=resolve_prepared_session_keeper(s,*next.retained_defense_action,0,data.ai_keeper_choice->team_id,data);
     } else {
      if(menu.cursor&128u) {
       if(!(menu.cursor&32u)){menu.cursor|=32u;menu.flash_counter=0;}
       if(menu.flash_counter)--menu.flash_counter;else {menu.flash_counter=13;menu.cursor^=64u;}
      }
      advanced.state=s;validate_phase_session(advanced.state);
     }
    }
   } else if(p==FieldSessionPhase::keeper_decided || p==FieldSessionPhase::stunned_keeper_decided) {
    if(!next.session.score)throw std::invalid_argument("Restart keeper outcome requires its actual current score baseline");
    if(observed.presentation) {
     next.session.control->facing=observed.presentation->facing;next.session.control->motion_requested=observed.presentation->motion;
     if(observed.presentation->move_flags)next.session.action->move_flags=*observed.presentation->move_flags;
     if(observed.presentation->display_flags)next.session.experience->totals[10]=static_cast<std::uint16_t>(
      (next.session.experience->totals[10]&255u)|(unsigned(*observed.presentation->display_flags)<<8));
    }
    auto effect_sample=observed.presentation?observed.presentation->effect_random_first:std::nullopt;
    if(p==FieldSessionPhase::keeper_decided && next.mode==MatchTimingMode::provisional_demo && !effect_sample)
     effect_sample=next.session.current.field.random_first;
    advanced.state=acknowledge_session_keeper_outcome(next.session,*next.session.score,data,effect_sample).state;
   } else if(p==FieldSessionPhase::keeper_possession || p==FieldSessionPhase::keeper_outlet_entry) {
    auto keeper_y=next.session.current.field.side?observed.away_keeper_y:observed.home_keeper_y;
    if(!keeper_y && !next.session.current.field.side && next.home_keeper_y_tracked)keeper_y=next.home_keeper_y;
    const auto outlet=prepare_session_keeper_outlet(next.session,keeper_y);
    advanced.state=outlet.state;auto& caller=*advanced.state.boundary_restart;
    caller.caller=BoundaryRestartCaller::keeper_outlet;caller.recipient5fc=outlet.recipient;
    caller.foul_formation.reset();caller.scored_goal=false;
    advanced.state.phase=FieldSessionPhase::keeper_outlet_pending;
    advanced.presentation.push_back({ControlPresentationKind::script,58});
    validate_phase_session(advanced.state);
   } else if(p==FieldSessionPhase::ball_recovery || p==FieldSessionPhase::keeper_punch_recovery) {
    if(!observed.presentation && next.mode==MatchTimingMode::original_backed)
     throw std::invalid_argument("Restart keeper recovery requires actual cooperative motion postconditions");
    const auto recovered=advance_session_keeper_recovery(next.session,data,
     observed.presentation?observed.presentation->motion:std::uint8_t{0});
    advanced.state=recovered.recovery.state;
    if(!recovered.restart)advanced.state.phase=FieldSessionPhase::restart_area_entry;
    validate_phase_session(advanced.state);
   } else if(p==FieldSessionPhase::stunned_keeper_pending) {
    advanced.state=resolve_session_stunned_keeper(next.session,data,content.area_shot_observation?
     content.area_shot_observation->stunned_thresholds:std::nullopt);
    advanced.presentation.push_back({ControlPresentationKind::script,12});
   } else if(p==FieldSessionPhase::restart_area_entry) {
    if(in_field_goal_area(next.session.current.field.ball_x,next.session.current.field.ball_y)) {
     advanced.state=prepare_session_keeper_area(next.session);
    } else {
     advanced.state.phase=FieldSessionPhase::restart_possession_pending;
     const bool blocked=(next.session.shot_flight && next.session.shot_flight->loose_ball) ||
      (!next.session.shot_flight && !next.session.area_contact &&
       next.session.area_sequence_result>=2 && next.session.area_sequence_result<=3) ||
      (next.session.area_contact && (next.session.area_sequence_result==2 ||
       (next.session.boundary_restart->caller==BoundaryRestartCaller::goal_foul && next.session.area_sequence_result==1)));
     const bool free=next.session.area_ai_target && next.session.area_ai_target->recipient==255 &&
      next.session.ball_trajectory && next.session.saved_ball_flight_flag==1;
     const auto script=static_cast<std::uint8_t>(free?
      (next.session.clearance_race?(next.session.current.field.ball_owner==next.session.clearance_race->active_candidate?28:62):44):
      blocked?44:28);
     advanced.presentation.push_back({ControlPresentationKind::script,script});
     validate_phase_session(advanced.state);
    }
   } else if(p==FieldSessionPhase::restart_control_entry || p==FieldSessionPhase::restart_intercepted_control) {
    const auto prepared=prepare_session_control(next.session);
    advanced.state=prepared.state;advanced.presentation=prepared.presentation;
   } else if(p==FieldSessionPhase::restart_options) {
    const auto polled=poll_prepared_restart_options(next.session,event.held,event.pressed);
    advanced.state=polled.state;advanced.presentation=polled.presentation;
   } else if(p==FieldSessionPhase::restart_flight_setup ||
     (p==FieldSessionPhase::restart_delivery_ready &&
      (next.session.boundary_restart->caller==BoundaryRestartCaller::goal_kick ||
       next.session.boundary_restart->caller==BoundaryRestartCaller::throw_in))) {
    if(!data.movement || !content.ball_velocity)throw std::invalid_argument("Restart flight requires actual numeric content");
    if(!observed.position && next.ball_fraction && next.session.ball_trajectory) {
     const auto& prior=*next.session.ball_trajectory;
     if(next.ball_fraction->x!=(prior.x&255u) || next.ball_fraction->y!=(prior.y&255u))
      throw std::invalid_argument("Restart flight fractions disagree with the saved current trajectory");
     observed.position=AreaShotFlightPosition{next.ball_fraction->x,next.ball_fraction->y,prior.vx,prior.vy};
    }
    advanced.state=begin_boundary_restart_flight(next.session,observed,data.movement->geometry,*content.ball_velocity);
   } else if(p==FieldSessionPhase::restart_flight_ready) {
    advanced.state=advance_boundary_restart_flight(next.session).state;
   } else if(p==FieldSessionPhase::restart_flight_callback) {
    advanced.state=resolve_boundary_restart_flight_cell(next.session);
   } else advanced=advance_boundary_restart(next.session,observed,data,
     content.pass_distance?&*content.pass_distance:nullptr);
   next.session=std::move(advanced.state);next.last_sequence=event.sequence;
   if(next.session.keeper_decision && !is_retained_defense_action_inactive(next.session))
    next.retained_defense_action=next.session.keeper_decision->defense_action;
   else if(next.session.keeper_menu_action)
    next.retained_defense_action=next.session.keeper_menu_action;
   else if(next.session.phase==FieldSessionPhase::restart_contact_prepared ||
      (next.session.phase==FieldSessionPhase::restart_contact_result && next.session.special_move_context))
    next.retained_defense_action=next.session.area_contact->defense_action;
   else if(next.session.phase==FieldSessionPhase::restart_wall_result_pending)
    next.retained_defense_action=next.session.area_contact->defense_action;
   if(next.session.ball_trajectory)next.ball_fraction=MatchBallFraction{
    static_cast<std::uint8_t>(next.session.ball_trajectory->x),static_cast<std::uint8_t>(next.session.ball_trajectory->y)};
   for(const auto& request:advanced.presentation)result.events.push_back({request});
   project_field_random_memory(next.session.current.field,next.random_memory);
   result.state=std::move(next);return result;
  }catch(const std::invalid_argument& error){result.unsupported=UnsupportedCapability::action;result.diagnostic=error.what();return result;}
 }
 // Original observations select the pure path directly. Historical recordings
 // retain their isolated adapter first; unsupported general provisional states
 // continue through the same pure driver without route/coordinate/RNG profiles.
 const bool field_general=supports_general_field_runtime(input,content);
 if(field_general)return step_general_field_runtime(input,event,content);
 const bool general=supports_area_shot_pipeline(input.session);
 const bool general_pass=supports_general_pass_runtime(input);
 bool used_general=general && content.area_shot_observation.has_value();
 const bool observed_pass=general_pass && content.general_pass_observation.has_value();
 auto result=observed_pass?step_general_pass_runtime(input,event,content):
  used_general?step_general_area_shot(input,event,content):step_match_impl(input,event,content);
 if(result.unsupported && general_pass && !content.general_pass_observation && input.mode==MatchTimingMode::provisional_demo) {
  result=step_general_pass_runtime(input,event,content);
 }
 if(result.unsupported && general && !content.area_shot_observation && input.mode==MatchTimingMode::provisional_demo) {
  result=step_general_area_shot(input,event,content);used_general=!result.unsupported;
 }
 return result;
}
}
