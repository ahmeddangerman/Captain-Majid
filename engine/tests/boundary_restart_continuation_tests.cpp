#include "captain/control_session.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/keeper_session.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/goal_session.hpp"
#include "captain/kickoff_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/recovery_session.hpp"
#include "captain/restart_options.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace captain;
static void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
static PhaseSessionState goal_return(std::uint8_t side) {
 PhaseSessionState s{};s.phase=FieldSessionPhase::restart_control_entry;
 s.boundary_restart=BoundaryRestartContext{};s.boundary_restart->caller=BoundaryRestartCaller::goal_kick;
 s.boundary_restart->cursor624=4;s.action=ActionContext{};s.action->action=1;
 s.control=ControlContext{};s.control->controlled_player=1;s.control->facing=64;
 s.recovery=RecoveryContext{};s.recovery->ball_variant=2;
 s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
 auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+6);
 f.ball_x=100;f.ball_y=132;f.ball_cell=78;s.current.clock.remaining=123;
 for(auto& p:f.roster)p={4,0,400};for(auto& p:f.motion){p.x=100u<<8;p.y=132u<<8;}
 auto& receiver=f.motion[field_motion_index(f.ball_owner)];receiver.x=(102u<<8)|17u;receiver.y=(130u<<8)|211u;
 s.area_ai_target=PhaseSessionState::AreaAiTarget{f.ball_owner,78,0};
 s.shot_flight=ShotFlightContext{77,78,26,false};
 s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((100u<<8)|55u),
  static_cast<std::uint16_t>((132u<<8)|77u),0,0,0,1};
 s.saved_ball_flight_flag=1;s.area_defender_cursor=5;s.area_sequence_result=3;
 validate_phase_session(s);return s;
}
static PhaseSessionState throw_return(std::uint8_t side,std::uint8_t x) {
 auto s=goal_return(side);s.phase=FieldSessionPhase::restart_area_entry;
 auto& c=*s.boundary_restart;c.caller=BoundaryRestartCaller::throw_in;
 c.cursor624=84;c.raw626=12;c.depth627=0;c.recipient5fc=s.current.field.ball_owner;
 s.action->cursor=72;s.area_ai_target->cell=84;s.shot_flight->destination=84;s.shot_flight->counter=0;
 s.current.field.ball_x=x;s.current.field.ball_cell=field_cell_at(x,132);
 s.ball_trajectory->x=static_cast<std::uint16_t>((unsigned(x)<<8)|55u);
 auto& p=s.current.field.motion[field_motion_index(s.current.field.ball_owner)];p.x=static_cast<std::uint16_t>((unsigned(x)<<8)|17u);
 p.y=(132u<<8)|211u;validate_phase_session(s);return s;
}
static void throw_area_gate_preserves_actual_action_and_inactive_history() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto action:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{2}}) {
  auto incoming=throw_return(side,60);incoming.action->action=action;incoming.recovery->ball_variant=0;
  incoming.current.field.random_first=0;incoming.current.field.random_second=156;
  const auto area=prepare_session_keeper_area(incoming);
  require(area.phase==FieldSessionPhase::keeper_area_prepared && area.keeper_area &&
   area.keeper_area->selection_counter==255 && area.recovery->ball_variant==1 &&
   area.action->menu_route==(side?1:2) && area.action->action==action,
   "Actual throw DE88 area gate forced a pass action or lost owning selection/variant bytes");
  require(area.area_defender_cursor==5 && area.area_sequence_result==3 && area.saved_ball_flight_flag==1 &&
   area.current.clock.remaining==123,"Area entry changed inactive restart result, cursor, flag or clock");
  std::ostringstream encoded(std::ios::binary);write_phase_session(encoded,area);
  std::istringstream stream(encoded.str(),std::ios::binary);const auto loaded=load_phase_session(stream);
  std::ostringstream repeated(std::ios::binary);write_phase_session(repeated,loaded);
  require(encoded.str()==repeated.str(),"Actual throw area entry changed bytes on reload");
 }
}
static void corner_contact_initialization_preserves_actual_defense_knowledge() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto prepared=goal_return(side);prepared.phase=FieldSessionPhase::restart_contact_prepared;
  prepared.boundary_restart->caller=BoundaryRestartCaller::corner;prepared.boundary_restart->cursor624=0;
  prepared.boundary_restart->raw626=7;prepared.boundary_restart->depth627=8;
  prepared.boundary_restart->recipient5fc=prepared.area_ai_target->recipient;
  prepared.boundary_restart->saved_variant44e=2;prepared.recovery->ball_variant=0;
  prepared.current.field.ball_owner=static_cast<std::uint8_t>(side+4);prepared.current.field.selected_defenders=1;
  prepared.scheduling->selected_ids[0]=static_cast<std::uint8_t>((side^11u)+1u);
  prepared.recovery->opposing_player=prepared.scheduling->selected_ids[0];prepared.area_defender_cursor=0;
  prepared.shot_flight->counter=77;prepared.area_contact=AreaContactContext{0,2,0,0,7,50,0,0,0,255,false};
  validate_phase_session(prepared);MatchContent content{};content.data=ShotContent{};
  for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
   MatchConfig config{};config.initial=prepared;config.mode=mode;if(mode==MatchTimingMode::provisional_demo)config.seed=1;
   const auto opened=create_match(config,content);
   require(!opened.unsupported && opened.state.retained_defense_action==2,
    "Reopening a genuine corner defender announcement lost known actual043D2");
   config.retained_defense_action=19;
   require(create_match(config,content).unsupported==UnsupportedCapability::initialization,
    "Corner announcement initialization accepted contradictory retained043D");
  }
  MatchRuntimeState inconsistent{};inconsistent.session=prepared;inconsistent.mode=MatchTimingMode::original_backed;
  inconsistent.retained_defense_action=19;MatchContentIdentity identity{};identity[0]=1;
  std::ostringstream bytes(std::ios::binary);bool rejected=false;
  try{write_match_save(bytes,inconsistent,identity);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected && bytes.str().empty(),"Corner contact saved a contradictory current defensive action or partial output");
 }
}
static void new_foul_observations_roundtrip_without_rewriting_old_envelopes() {
 auto s=goal_return(0);s.boundary_restart->caller=BoundaryRestartCaller::field_foul;
 s.boundary_restart->recipient5fc=s.current.field.ball_owner;s.shot_flight->counter=255;
 std::ostringstream old(std::ios::binary);write_phase_session(old,s);
 require(static_cast<unsigned char>(old.str().at(10))==152,"Existing restart envelope version changed without new fields");
 for(const std::uint8_t region:{0,4})for(const std::uint8_t distance:{0,255}) {
  auto observed=s;observed.boundary_restart->foul_formation=region;
  observed.boundary_restart->retained_distance62b=distance;
  std::ostringstream encoded(std::ios::binary);write_phase_session(encoded,observed);
  require(static_cast<unsigned char>(encoded.str().at(10))==153,"New foul observations lack an explicit compatible envelope");
  std::istringstream stream(encoded.str(),std::ios::binary);auto loaded=load_phase_session(stream);
  require(loaded.boundary_restart->foul_formation==region && loaded.boundary_restart->retained_distance62b==distance,
   "Foul branch provenance or actual062B zero was lost on resume");
  std::ostringstream again(std::ios::binary);write_phase_session(again,loaded);
  require(encoded.str()==again.str(),"New foul snapshot changed bytes on reload");
  loaded.boundary_restart->foul_formation.reset();loaded.boundary_restart->retained_distance62b.reset();
  std::ostringstream legacy_bytes(std::ios::binary);write_phase_session(legacy_bytes,loaded);
  require(legacy_bytes.str()==old.str(),"New optional fields changed an old152 payload when absent");
 }
}
static void goal_foul_actions_survive_new_boundary_entry() {
 // Continuous9509 result1/2 ->8BDF ->8CA4 ->92EE traces retain043B/043D.
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
  for(const auto attack:{std::uint8_t{7},std::uint8_t{8},std::uint8_t{9}})
   for(const auto defense:{std::uint8_t{7},std::uint8_t{8},std::uint8_t{9}}) {
    auto incoming=goal_return(side);incoming.boundary_restart.reset();
    incoming.phase=FieldSessionPhase::boundary_restart;incoming.action->action=attack;
    incoming.current.field.ball_x=side?40:220;
    incoming.current.field.ball_cell=255;
    incoming.ball_trajectory->x=static_cast<std::uint16_t>((unsigned(incoming.current.field.ball_x)<<8)|55u);
    BoundaryRestartObservation observed{};observed.caller_mode=0;
    ShotContent data{};const auto entered=begin_boundary_restart(incoming,observed,data);
    require(entered.state.action->action==attack && entered.state.boundary_restart->caller==BoundaryRestartCaller::corner,
     "New corner entry rewrote actual retained goal-foul attack7..9");
    MatchContent content{};content.data=data;MatchConfig config{};
    config.initial=entered.state;config.retained_defense_action=defense;
    const auto opened=create_match(config,content);
    require(!opened.unsupported && opened.state.retained_defense_action==defense,
     "New corner entry rejected genuine retained goal-foul defense7..9");
    MatchContentIdentity identity{};identity[0]=1;
    std::ostringstream bytes(std::ios::binary);write_match_save(bytes,opened.state,identity);
    std::istringstream input(bytes.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
    require(loaded.session.action->action==attack && loaded.retained_defense_action==defense,
     "New restart save lost physical goal-foul actions before a later chooser writes them");
   }
}
static void goal_foul_resume_uses_its_actual_keeper_choice() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto s=goal_return(side);s.phase=FieldSessionPhase::restart_goal_foul_keeper_prepared;
  auto& c=*s.boundary_restart;c.caller=BoundaryRestartCaller::goal_foul;
  c.foul_formation=5;c.retained_distance62b=7;
  s.shot_flight.reset();s.ball_trajectory.reset();s.area_ai_target.reset();
  s.action->action=8;s.action->menu_route=5;s.recovery->ball_variant=0;
  s.keeper_menu_action=9;s.area_sequence_result=4;
  s.area_contact=AreaContactContext{5,9,0,0,64,40,0,0,0,255,false};
  validate_phase_session(s);MatchContent content{};content.data=ShotContent{};
  MatchConfig config{};config.initial=s;
  const auto opened=create_match(config,content);
  require(!opened.unsupported && opened.state.retained_defense_action==9,
   "Goal-foul resume lost its known current043D keeper choice");
  MatchContentIdentity identity{};identity[0]=1;std::ostringstream valid(std::ios::binary);
  write_match_save(valid,opened.state,identity);std::istringstream decoded(valid.str(),std::ios::binary);
  const auto resumed=load_match_save(decoded,identity);std::ostringstream repeated(std::ios::binary);
  write_match_save(repeated,resumed,identity);
  require(repeated.str()==valid.str() && resumed.session.keeper_menu_action==9 && resumed.retained_defense_action==9,
   "Goal-foul keeper choice did not survive exact match/session resume");
  config.retained_defense_action=7;
  require(create_match(config,content).unsupported==UnsupportedCapability::initialization,
   "Goal-foul initialization accepted a contradictory physical keeper choice");
  auto contradictory=opened.state;contradictory.retained_defense_action=7;
  std::ostringstream bytes(std::ios::binary);
  bool rejected=false;try{write_match_save(bytes,contradictory,identity);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected && bytes.str().empty(),"Goal-foul save accepted contradictory043D or partial output");
 }
}
static void restart_shot_enters_real_keeper_prefix_without_choices() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto s=goal_return(side);s.phase=FieldSessionPhase::restart_shot_keeper_entry;
  auto& c=*s.boundary_restart;c.caller=BoundaryRestartCaller::corner;c.cursor624=0;c.raw626=7;c.depth627=8;
  c.recipient5fc=s.area_ai_target->recipient;
  s.action->action=0;s.action->menu_route=0;s.shot_flight->counter=102;
  s.saved_ball_flight_flag=0;s.ball_trajectory->flags=0;s.area_defender_cursor=2;s.area_sequence_result=0;
  s.area_contact=AreaContactContext{1,0,0,0,7,50,7,1,200,0,false};
  const auto prepared=prepare_session_keeper_entry(s);const auto& f=prepared.current.field;
  require(prepared.phase==FieldSessionPhase::keeper_presentation_pending && f.selected_defenders==1 &&
   prepared.scheduling->selected_ids[0]==(side^11u) && prepared.recovery->opposing_player==(side^11u),
   "DD11/8006 did not enter the actual84F8 goalkeeper prefix");
  require(prepared.area_defender_cursor==2 && prepared.area_sequence_result==0 &&
   !prepared.human_defense_choices && !prepared.area_defense && !prepared.keeper_area &&
   prepared.area_contact->defense_action==0 && prepared.area_contact->result==0,
   "Restart keeper entry invented choices or overwrote inactive completed shot bytes");
  std::ostringstream bytes(std::ios::binary);write_phase_session(bytes,prepared);
  std::istringstream input(bytes.str(),std::ios::binary);const auto loaded=load_phase_session(input);
  std::ostringstream repeated(std::ios::binary);write_phase_session(repeated,loaded);
  require(bytes.str()==repeated.str(),"Restart keeper prefix failed exact phase resume");
  MatchRuntimeState runtime{};runtime.session=s;runtime.retained_defense_action=0;
  MatchContent content{};content.data=ShotContent{};
  const auto advanced=step_match(runtime,{MatchInputKind::tick,1},content);
  require(!advanced.unsupported && advanced.state.session.phase==FieldSessionPhase::keeper_presentation_pending &&
   advanced.state.session.recovery->opposing_player==(side^11u) && advanced.state.retained_defense_action==0,
   "Restart runtime did not enter the actual goalkeeper prefix while preserving043D");
  auto& data=*content.data;data.goalkeepers.skills.resize(1);data.goalkeepers.skills[0].fill(20);
  data.keeper.skill_selectors={25,26,25,28};data.keeper.strength_curve.fill(30);
  for(auto& moves:data.keeper.moves)moves={{0,7,20,0}};
  data.keeper_range=128;data.keeper_offset=128;data.keeper_thresholds={192,128,32,0};
  auto keeper_ai=std::make_shared<AiKeeperContent>();keeper_ai->team_id=3;data.ai_keeper_choice=keeper_ai;
  const auto compared=resolve_prepared_session_keeper(prepared,1,0,3,data);
  MatchConfig config{};config.initial=compared;
  const auto resumed=create_match(config,content);
  require(!resumed.unsupported && resumed.state.retained_defense_action==1 &&
   compared.area_contact->defense_action==0 && compared.keeper_decision->defense_action==1,
   "Restart keeper resume confused inactive outfield defense0 with the actual new keeper choice1");
  MatchContentIdentity identity{};identity[0]=1;std::ostringstream outer(std::ios::binary);
  write_match_save(outer,resumed.state,identity);std::istringstream saved(outer.str(),std::ios::binary);
  const auto loaded_match=load_match_save(saved,identity);
  require(loaded_match.retained_defense_action==1 && loaded_match.session.keeper_decision->defense_action==1,
   "Restart goalkeeper decision lost actual043D on match resume");
  content.boundary_restart_observation=BoundaryRestartObservation{};
  content.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{64,64};
  content.boundary_restart_observation->presentation=BoundaryRestartPresentation{0,0,1};
  MatchInput keeper_choice{side?MatchInputKind::presentation_complete:MatchInputKind::tick,2};keeper_choice.target=1;
  const auto choice=step_match(advanced.state,keeper_choice,content);
  require(!choice.unsupported && choice.state.session.phase==FieldSessionPhase::keeper_decided &&
   choice.state.retained_defense_action==1 && choice.state.session.keeper_decision->defense_action==1,
   "Restart runtime failed the actual ordinary keeper comparison after its own prefix/presentation");
  auto outcome_data=data;outcome_data.experience=opponent_area_shot_tests::synthetic_content().experience;
  outcome_data.punch_intervals.fill(8);
  const auto outcome=resolve_session_keeper_outcome(choice.state.session,{1,0,0},outcome_data);
  require(outcome.state.area_sequence_result==choice.state.session.keeper_decision->result_code,
   "Restart keeper outcome discarded actual0612 with its consumed logical decision");
  require(outcome.state.phase==FieldSessionPhase::keeper_possession || outcome.state.phase==FieldSessionPhase::keeper_punch_recovery ||
   outcome.state.phase==FieldSessionPhase::ball_recovery,
   "Restart keeper save lost its actual catch/rebound/punch handoff");
  for(const auto invalid_caller:{false,true}) {
   auto malformed=outcome.state;
   if(invalid_caller)malformed.boundary_restart->caller=static_cast<BoundaryRestartCaller>(255);
   else {malformed.boundary_restart->target_candidates=BoundaryRestartTargetCandidates{};
    malformed.boundary_restart->target_candidates->known_mask=16;}
   std::ostringstream rejected_bytes(std::ios::binary);bool rejected=false;
   try{write_phase_session(rejected_bytes,malformed);}catch(const std::invalid_argument&){rejected=true;}
   require(rejected && rejected_bytes.str().empty(),
    "Keeper handoff wrote an invalid restart context which its own reader cannot load");
  }
  auto before_outcome=choice.state;before_outcome.session.score=MatchScoreContext{1,0,0};
  auto outcome_content=content;outcome_content.data=outcome_data;
  outcome_content.boundary_restart_observation->presentation->move_flags=165;
  const auto live_outcome=step_match(before_outcome,{MatchInputKind::presentation_complete,3},outcome_content);
  require(!live_outcome.unsupported && live_outcome.state.session.phase==outcome.state.phase &&
   live_outcome.state.retained_defense_action==1,
   "Restart runtime failed the actual post-keeper save outcome while retaining043D");
  require(live_outcome.state.session.action->move_flags==165,
   "Restart keeper ACK lost the observed script-written0443 postcondition");
  for(const auto code:{std::uint8_t{2},std::uint8_t{3}}) {
   auto decided=choice.state.session;decided.keeper_decision->result_code=code;
   decided.keeper_decision->defense_action=1;decided.score=MatchScoreContext{1,0,0};
   auto recovery_data=outcome_data;recovery_data.movement=FieldPhaseContent{};
   recovery_data.movement->profiles.speeds.resize(1);
   recovery_data.movement->geometry.direction_thresholds.fill(65535);
   auto recovery_content=content;recovery_content.data=recovery_data;
   auto handoff=before_outcome;handoff.session=resolve_session_keeper_outcome(decided,*decided.score,recovery_data).state;
   handoff.last_sequence=3;
   const auto recovery_input=client_input(handoff,0,0,true);
   require(recovery_input.kind==MatchInputKind::tick,
    "Restart client treated numeric keeper recovery as a presentation ACK");
   const auto recovered=step_match(handoff,recovery_input,recovery_content);
   if(recovered.unsupported)throw std::runtime_error("Restart keeper field recovery failed: "+recovered.diagnostic);
   require(recovered.state.session.phase==FieldSessionPhase::restart_area_entry &&
    recovered.state.session.area_sequence_result==code && recovered.state.retained_defense_action==1 &&
    recovered.state.session.experience->totals==handoff.session.experience->totals,
    "Restart keeper recovery lost its actual8C31 cut,0612,043D or repeated XP");
   opponent_area_shot_tests::roundtrip(recovered.state.session);
   if(code==2) {
    auto outside=handoff;
    auto& field=outside.session.current.field;field.ball_x=side?52:204;
    outside.session.ball_trajectory->x=static_cast<std::uint16_t>((unsigned(field.ball_x)<<8)|55u);
    auto outside_content=recovery_content;
    outside_content.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{0,static_cast<std::uint8_t>(side?131:3)};
    outside_content.boundary_restart_observation->caller_mode=0;
    const auto crossed=step_match(outside,{MatchInputKind::tick,4},outside_content);
    require(!crossed.unsupported && crossed.state.session.phase==FieldSessionPhase::boundary_restart &&
     crossed.state.session.boundary_restart,"Restart keeper rebound lost its genuine out-of-play entry");
    const auto entered=step_match(crossed.state,{MatchInputKind::tick,5},outside_content);
    if(entered.unsupported)throw std::runtime_error("Restart keeper boundary reentry failed: "+entered.diagnostic);
    require(entered.state.session.phase==FieldSessionPhase::restart_options_pending &&
     entered.state.session.boundary_restart->caller==BoundaryRestartCaller::corner && !entered.events.empty(),
     "Restart keeper rebound did not start the next actual8CA4 boundary caller");
   }
  }
  auto catch_decision=choice.state.session;catch_decision.keeper_decision->result_code=3;
  catch_decision.keeper_decision->defense_action=0;catch_decision.score=MatchScoreContext{1,0,0};
  catch_decision.current.field.keepers[side?0:1].penalty_duration=side?60:196;
  auto caught=before_outcome;caught.last_sequence=3;caught.retained_defense_action=0;
  caught.session=resolve_session_keeper_outcome(catch_decision,*catch_decision.score,outcome_data).state;
  auto outlet_content=outcome_content;
  outlet_content.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{1,157};
  outlet_content.boundary_restart_observation->home_keeper_y=109;
  outlet_content.boundary_restart_observation->away_keeper_y=109;
  const auto outlet=step_match(caught,{MatchInputKind::tick,4},outlet_content);
  if(outlet.unsupported)throw std::runtime_error("Restart caught-ball outlet failed: "+outlet.diagnostic);
  require(outlet.state.session.phase==FieldSessionPhase::keeper_outlet_pending && outlet.state.session.action->action==1 &&
   outlet.state.session.current.field.ball_owner==outlet.state.session.current.field.side &&
   outlet.state.session.current.field.ball_y==109 && outlet.state.session.recovery->ball_variant==2 &&
   outlet.state.session.boundary_restart->recipient5fc==outlet.state.session.current.field.side+6u &&
   outlet.state.session.current.clock.remaining==caught.session.current.clock.remaining &&
   outlet.state.session.experience->totals==caught.session.experience->totals &&
   outlet.events.size()==1 && outlet.events[0].presentation.id==58,
   "Catch outlet did not stop at actual script58 with current keeper position and unchanged clock/XP");
  opponent_area_shot_tests::roundtrip(outlet.state.session);
  outlet_content.pass_distance=PassDistanceContent{};outlet_content.pass_distance->values.fill(1);
  outlet_content.ball_velocity=BallVelocityContent{};outlet_content.ball_velocity->quarter_wave.fill(256);
  outlet_content.data->movement=FieldPhaseContent{};
  outlet_content.data->movement->geometry.direction_thresholds.fill(65535);
  auto shown=outlet.state;shown.mode=MatchTimingMode::provisional_demo;
  require(client_input(shown,0,0,true).kind==MatchInputKind::presentation_complete,
   "Keeper outlet client did not acknowledge its actual script58 boundary");
  const auto pass_ready=step_match(outlet.state,{MatchInputKind::presentation_complete,5},outlet_content);
  if(pass_ready.unsupported)throw std::runtime_error("Keeper outlet runtime ACK failed: "+pass_ready.diagnostic);
  const auto pass_flight=step_match(pass_ready.state,{MatchInputKind::tick,6},outlet_content);
  if(pass_flight.unsupported)throw std::runtime_error("Keeper outlet runtime lost known flight fractions: "+pass_flight.diagnostic);
  require(!pass_flight.state.session.current.field.selected_defenders && pass_flight.state.session.shot_flight->counter==26 &&
   (pass_flight.state.session.ball_trajectory->x&255u)==55 && (pass_flight.state.session.ball_trajectory->y&255u)==77 &&
   pass_flight.state.session.current.clock.remaining==caught.session.current.clock.remaining,
   "Keeper outlet E73E repeated the clock or lost saved physical fractions");
  auto forged=outlet.state.session;forged.phase=FieldSessionPhase::restart_options_pending;
  forged.boundary_restart->cursor624.reset();forged.boundary_restart->raw626.reset();forged.boundary_restart->depth627.reset();
  bool rejected=false;try{validate_phase_session(forged);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected,"Keeper outlet admitted a nonexistent boundary options caller");
  auto strong=prepared;strong.action->power=1000;strong.current.field.random_first=64;strong.current.field.random_second=64;
  const auto goal_compared=resolve_prepared_session_keeper(strong,0,0,3,outcome_data);
  const auto goal=resolve_session_keeper_outcome(goal_compared,{1,0,0},outcome_data);
  require(goal.state.phase==FieldSessionPhase::goal_celebration_pending && goal.state.boundary_restart->scored_goal,
   "Ordinary restart shot goal lost its actual scored-goal caller");
  auto goal_options=open_prepared_restart_options(goal.state).state;
  goal_options=poll_prepared_restart_options(goal_options,128,0).state;
  const auto kickoff=continue_prepared_goal_restart(goal_options);
  require(kickoff.phase==FieldSessionPhase::goal_kickoff_pending && kickoff.action->action==0 &&
   kickoff.boundary_restart->scored_goal && kickoff.ball_trajectory && kickoff.boundary_restart->cursor624==4,
   "Ordinary restart goal did not preserve its actual caller/fractions through post-goal options");
  std::ostringstream goal_bytes(std::ios::binary);write_phase_session(goal_bytes,kickoff);
  std::istringstream goal_input(goal_bytes.str(),std::ios::binary);const auto goal_loaded=load_phase_session(goal_input);
  std::ostringstream goal_repeat(std::ios::binary);write_phase_session(goal_repeat,goal_loaded);
  require(goal_bytes.str()==goal_repeat.str() && goal_loaded.boundary_restart->scored_goal,
   "Ordinary restart scored-goal caller did not survive exact phase resume");
 }
}
static void goal_foul_result_zero_uses_actual_score_and_scorer() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto flags:{std::uint8_t{0},std::uint8_t{128}}) {
  auto s=goal_return(side);s.phase=FieldSessionPhase::restart_foul_result_ready;
  auto& c=*s.boundary_restart;c.caller=BoundaryRestartCaller::goal_foul;c.foul_formation=5;c.retained_distance62b=7;
  s.shot_flight.reset();s.area_ai_target.reset();
  s.action->action=side?8:9;s.action->menu_route=5;s.recovery->ball_variant=0;
  s.keeper_menu_action=side?9:8;s.area_sequence_result=0;s.area_defender_cursor=1;
  s.area_contact=AreaContactContext{1,*s.keeper_menu_action,0,0,64,40,64,0,255,0,false};
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={0,5,0,0,0};
  s.current.field.selected_defenders=2;
  s.scheduling->selected_ids={static_cast<std::uint8_t>((side^11u)+1u),static_cast<std::uint8_t>((side^11u)+2u),0,0,0};
  s.score=MatchScoreContext{1,0,0};s.scheduling->special_flags=flags;s.current.field.teams[1].defense_tactic=2;
  const auto data=opponent_area_shot_tests::synthetic_content();
  const auto expected=award_player_experience(*s.experience,s.current.field.roster[s.current.field.ball_owner].type,0,*data.experience);
  const auto scored=prepare_session_scored_goal(s,*s.score,data);
  require(scored.phase==FieldSessionPhase::goal_celebration_pending &&
   scored.score->left_goals==(side?1:2) && scored.score->right_goals==(side?1:0) &&
   scored.experience->totals==expected.state.totals && scored.action->action==s.action->action &&
   scored.keeper_menu_action==s.keeper_menu_action && scored.area_defender_cursor==1 && !scored.area_sequence_result &&
   !scored.keeper_decision,"Goal-foul score tail invented keeper decision or lost actual scorer/actions/prefix");
  require(scored.scheduling->special_flags==(side && flags?0:flags) &&
   scored.current.field.teams[1].defense_tactic==(side && flags?0:2),
   "Goal-foul away904E cleanup lost actual44B/002F role or ran early for a home goal");
  for(unsigned id=12;id<=21;++id)
   require(scored.current.field.roster[id].stamina==(side && flags?256:400),
    "Goal-foul away904E cleanup did not preserve stamina high bytes exactly");
  std::ostringstream bytes(std::ios::binary);write_phase_session(bytes,scored);
  std::istringstream input(bytes.str(),std::ios::binary);const auto loaded=load_phase_session(input);
  std::ostringstream repeated(std::ios::binary);write_phase_session(repeated,loaded);
  require(bytes.str()==repeated.str(),"Goal-foul scored goal failed exact phase resume");
  auto post_script=scored;post_script.control->motion_requested=19;
  const auto opened=open_prepared_restart_options(post_script);
  require(opened.state.phase==FieldSessionPhase::restart_options && opened.state.restart_options &&
   opened.state.action->action==scored.action->action && opened.state.keeper_menu_action==scored.keeper_menu_action &&
   !opened.state.control->motion_requested,
   "Goal-foul script48 did not enter actual post-goal options without rewriting actions");
  const auto chosen=poll_prepared_restart_options(opened.state,128,0);
  require(chosen.state.phase==FieldSessionPhase::restart_options_done,"Goal-foul post-goal options lost actual continue choice");
  const auto restarted=continue_prepared_goal_restart(chosen.state);
  const auto& keeper=restarted.current.field.keepers[side?0:1];
  require(restarted.phase==FieldSessionPhase::goal_kickoff_pending && restarted.current.field.side==(side^11u) &&
   restarted.score->kickoff==4 && !keeper.timer && !keeper.penalty && !keeper.stun &&
   restarted.action->action==scored.action->action && restarted.keeper_menu_action==scored.keeper_menu_action &&
   restarted.area_defender_cursor==1 && !restarted.area_sequence_result && !restarted.restart_options,
   "Goal-foul post-goal menu did not flip side/clear only new keeper/retain actual mini-game bytes");
  KickoffFormationContent formation{};formation.on_ball.fill(78);formation.off_ball.fill(90);
  for(unsigned i=0;i<4;++i)formation.on_ball[i*11u+1u]=90;
  auto placed=prepare_session_kickoff_formation(restarted,restarted.current.field.side,formation);
  require(placed.current.field.ball_owner==restarted.current.field.ball_owner &&
   placed.current.field.motion[0].x==restarted.current.field.motion[0].x &&
   placed.current.field.motion[0].y==restarted.current.field.motion[0].y,
   "Scored kickoff moved owner/formation before actual DAE9/DAF2");
  require(!placed.scheduling->special_flags && placed.current.field.teams[1].defense_tactic==(flags?0:2),
   "Goal-foul C636 kickoff omitted actual8039/9055 special-state cleanup");
  const auto selected=prepare_session_kickoff_receiver(placed,0,{1,2,3,4,5},&formation);
  const auto ball=prepare_session_kickoff_ball(selected);
  require(ball.ball_trajectory && (ball.ball_trajectory->x>>8)==ball.current.field.ball_x &&
   (ball.ball_trajectory->y>>8)==ball.current.field.ball_y &&
   (ball.ball_trajectory->x&255u)==55 && (ball.ball_trajectory->y&255u)==77,
   "Goal-foul kickoff ball placement lost actual integer/fraction aliasing");
  const auto handed=continue_prepared_session_kickoff(ball);const auto ready=prepare_session_control(handed).state;
  require(ready.phase==FieldSessionPhase::control_ready && ready.action->action==scored.action->action &&
   ready.keeper_menu_action==scored.keeper_menu_action && ready.area_defender_cursor==1 && !ready.area_sequence_result &&
   ready.ball_trajectory && (ready.ball_trajectory->x>>8)==ready.current.field.ball_x &&
   (ready.ball_trajectory->y>>8)==ready.current.field.ball_y &&
   (ready.ball_trajectory->x&255u)==55 && (ready.ball_trajectory->y&255u)==77,
   "Goal-foul kickoff/E145 rewrote retained actions or lost actual carrier/fraction aliases");
  MatchContent live_content{};live_content.data=data;
  auto kickoff=std::make_shared<RuntimeKickoffContent>();kickoff->formation=formation;kickoff->receivers={1,2,3,4,5};
  live_content.data->kickoff=kickoff;live_content.boundary_restart_observation=BoundaryRestartObservation{};
  live_content.boundary_restart_observation->random_values=std::array<std::uint8_t,2>{0,0};
  live_content.boundary_restart_observation->presentation=BoundaryRestartPresentation{0,0,1};
  MatchRuntimeState live{};live.session=s;live.retained_defense_action=s.keeper_menu_action;
  MatchContentIdentity identity{};identity[0]=1;
  const auto step=[&](MatchInputKind kind,std::uint8_t held=0,std::uint8_t pressed=0) {
   const auto next=step_match(live,{kind,live.last_sequence+1,held,pressed},live_content);
   if(next.unsupported)throw std::runtime_error("Runtime goal-foul score/kickoff cannot continue: "+next.diagnostic);
   live=next.state;
   std::ostringstream saved(std::ios::binary);write_match_save(saved,live,identity);
   std::istringstream read(saved.str(),std::ios::binary);live=load_match_save(read,identity);
  };
  step(MatchInputKind::tick);require(live.session.phase==FieldSessionPhase::goal_celebration_pending,"Runtime omitted actual goal script48 boundary");
  step(MatchInputKind::presentation_complete);require(live.session.phase==FieldSessionPhase::restart_options,"Runtime omitted post-goal options");
  step(MatchInputKind::tick,128);step(MatchInputKind::tick);
  require(live.session.phase==FieldSessionPhase::goal_kickoff_pending,"Runtime omitted actual post-goal side/keeper handoff");
  for(unsigned i=0;i<3;++i)step(MatchInputKind::tick);
  step(MatchInputKind::presentation_complete);step(MatchInputKind::tick);
  require(live.session.phase==FieldSessionPhase::control_ready && live.session.action->action==s.action->action &&
   live.retained_defense_action==s.keeper_menu_action && live.session.score->left_goals==scored.score->left_goals &&
   live.session.score->right_goals==scored.score->right_goals,
   "Runtime goal-foul score/kickoff did not return to real E145 with physical actions intact");
 }
}
static void provisional_goal_menu_does_not_claim_original_random_provenance() {
 auto s=goal_return(0);s.phase=FieldSessionPhase::restart_goal_foul_choice;
 s.boundary_restart->caller=BoundaryRestartCaller::goal_foul;s.boundary_restart->foul_formation=5;
 s.boundary_restart->retained_distance62b=7;s.shot_flight.reset();s.ball_trajectory.reset();s.area_ai_target.reset();
 s.action->action=0;s.action->menu_route=5;s.action->cursor=0;s.recovery->ball_variant=0;s.area_sequence_result=4;
 MatchRuntimeState runtime{};runtime.session=s;runtime.mode=MatchTimingMode::provisional_demo;runtime.demo_rng=1;
 runtime.retained_defense_action=9;
 MatchContent content{};content.data=ShotContent{};content.data->action_menu=ActionMenuContent{};
 content.data->action_menu->directions[5]={9,7,255,8};
 const auto selected=step_match(runtime,{MatchInputKind::tick,1,1,1},content);
 require(!selected.unsupported && selected.state.session.action->action==9 && !selected.state.random_values_known,
  "Provisional goal menu falsely labelled generated E2/E3 as original observations");
 MatchContentIdentity identity{};identity[0]=1;std::ostringstream bytes(std::ios::binary);
 write_match_save(bytes,selected.state,identity);std::istringstream input(bytes.str(),std::ios::binary);
 const auto loaded=load_match_save(input,identity);
 require(!loaded.random_values_known && loaded.demo_rng==selected.state.demo_rng,
  "Provisional goal menu F5/resume lost explicit RNG provenance");
}
static void goal_foul_area_resume_preserves_keeper_choice_and_defense_history() {
 auto s=throw_return(0,60);s.boundary_restart->caller=BoundaryRestartCaller::goal_foul;
 s.boundary_restart->foul_formation=5;s.boundary_restart->retained_distance62b=7;
 s.action->action=8;s.keeper_menu_action=9;s.area_defender_cursor=1;s.area_sequence_result=1;
 s.area_contact=AreaContactContext{1,9,0,0,64,40,64,0,150,1,false};
 s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={0,5,0,0,0};
 s.current.field.selected_defenders=2;s.scheduling->selected_ids={12,13,0,0,0};
 s.recovery->ball_variant=0;s.current.field.random_first=0;s.current.field.random_second=156;
 const auto area=prepare_session_keeper_area(s);
 require(area.phase==FieldSessionPhase::keeper_area_prepared && area.keeper_menu_action==9 && area.human_defense_choices,
  "Goal-foul area setup discarded actual keeper choice or prior060B history");
 std::ostringstream bytes(std::ios::binary);write_phase_session(bytes,area);
 std::istringstream input(bytes.str(),std::ios::binary);const auto loaded=load_phase_session(input);
 std::ostringstream repeated(std::ios::binary);write_phase_session(repeated,loaded);
 require(bytes.str()==repeated.str() && loaded.keeper_menu_action==9 &&
  loaded.human_defense_choices->actions==area.human_defense_choices->actions,
  "Goal-foul area phase resume confused keeper byte with actual060B history");
}
static void post_restart_home_actions_continue_through_decoded_saves() {
 auto data=opponent_area_shot_tests::synthetic_content();
 data.field_encounter_comparison=FieldEncounterComparisonContent{};data.field_encounter_flow=FieldEncounterFlowContent{};
 data.control_movement=ControlMovementContent{};data.movement->profiles.speeds.resize(1);
 data.field_players.skills[0].fill(10);data.attack.strength_curve.fill(30);
 for(unsigned action=0;action<4;++action){data.attack.skill_selectors[action]={1,1,1};data.attack.moves[action]={{0,0,5,0}};}
 data.attack.moves[3][0].cost_high_flags=168;
 data.action_menu=ActionMenuContent{};data.action_menu->directions[0]={0,1,2,3};
 data.ai_field_choice=AiFieldChoiceContent{};data.ai_field_choice->empty_pass_options=std::array<std::uint8_t,118>{};
 data.ai_field_choice->empty_pass_options->fill(1);data.ai_field_choice->empty_action2_options=std::array<std::uint8_t,118>{};
 data.ai_field_choice->empty_action2_options->fill(1);data.field_encounter_one_two_options=std::array<std::uint8_t,118>{};
 data.field_encounter_one_two_options->fill(1);data.ai_keeper_choice=std::make_shared<AiKeeperContent>();
 MatchContent content{};content.data=data;
 for(const auto raw:{std::uint8_t{6},std::uint8_t{9},std::uint8_t{19},std::uint8_t{255}})for(unsigned action=0;action<4;++action) {
  auto ready=prepare_session_control(goal_return(0)).state;
  ready.human_defense_choices=HumanDefenseChoices{};ready.human_defense_choices->actions={4,3,255,255,0};
  ready.area_defender_cursor=65;ready.area_special_cursor=65;
  MatchRuntimeState live{};live.session=ready;live.mode=MatchTimingMode::provisional_demo;live.demo_rng=1;
  live.retained_defense_action=raw;live.ball_fraction=MatchBallFraction{55,77};
  const auto advance=[&](std::uint8_t held,std::uint8_t pressed) {
   const auto next=step_match(live,client_input(live,held,pressed,true),content);
   if(next.unsupported)throw std::runtime_error("Post-restart next action failed at "+
    std::to_string(static_cast<unsigned>(live.session.phase))+": "+next.diagnostic);
   live=next.state;
   std::ostringstream phase_bytes(std::ios::binary);write_phase_session(phase_bytes,live.session);
   std::istringstream phase_input(phase_bytes.str(),std::ios::binary);live.session=load_phase_session(phase_input);
   MatchContentIdentity identity{};identity[0]=1;std::ostringstream match_bytes(std::ios::binary);
   try{write_match_save(match_bytes,live,identity);}catch(const std::invalid_argument& e){throw std::runtime_error(
    "Next-action save failed (action "+std::to_string(action)+", phase "+std::to_string(static_cast<unsigned>(live.session.phase))+
    "): "+e.what());}
   std::istringstream match_input(match_bytes.str(),std::ios::binary);
   live=load_match_save(match_input,identity);
   MatchConfig config{};config.initial=live.session;config.mode=live.mode;config.seed=live.demo_rng;
   config.retained_defense_action=live.retained_defense_action;config.ball_fraction=live.ball_fraction;
   require(!create_match(config,content).unsupported,"Decoded next-action phase lost raw043D initialization provenance");
  };
  const auto choose=[&] {advance(static_cast<std::uint8_t>(1u<<action),static_cast<std::uint8_t>(1u<<action));advance(128,128);advance(0,0);};
  advance(64,64);advance(0,0);choose();
  if(action==1 || action==3) {
   const auto picker=action==1?FieldSessionPhase::ordinary_human_pass_target:FieldSessionPhase::field_one_two_partner;
   require(live.session.phase==picker,"Post-restart pass/one-two did not enter its general target picker");
   if(action==3)require(live.session.action->move_flags==21,
    "One-two partner entry lost actual affordability-loader flags before energy/stat preparation");
   const auto picker_mode=live.session.current.clock.ball_mode;
   advance(64,64);require(live.session.phase==FieldSessionPhase::human_action_menu &&
    live.session.current.field.roster[6].stamina==400 && live.session.current.clock.ball_mode==picker_mode,
    "Target cancellation changed retained62D, repeated a cost or lost the ordinary menu");
   choose();
   if(action==1)advance(1,1);
   advance(128,128);if(action==1)advance(0,0);
  }
  require(live.session.phase==FieldSessionPhase::field_attack_prepared && !live.session.boundary_restart &&
   live.session.area_defender_cursor==65 && live.session.area_sequence_result==3 &&
   live.session.human_defense_choices && live.session.human_defense_choices->actions==ready.human_defense_choices->actions &&
   live.retained_defense_action==raw && live.ball_fraction && live.ball_fraction->x==55 && live.ball_fraction->y==77,
   "Next ordinary preparation lost inactive616/612/HDC/043D or retained ball fractions");
  require(live.session.current.field.roster[6].stamina==(action==2?400:395),
   "Post-restart next action did not apply its actual once-only preparation cost");
  if(!action) {
   auto contact=live;contact.session.phase=FieldSessionPhase::field_contact_prepared;
   contact.session.current.field.selected_defenders=1;contact.session.scheduling->selected_ids={12,0,0,0,0};
   contact.session.human_defense_choices->actions[0]=0;contact.session.human_defense_choices->subtypes[0]=0;
   contact.session.area_defender_cursor=0;contact.session.control->last_carrier_cell=0;
   contact.session.recovery->opposing_player=12;
   contact.session.area_contact=AreaContactContext{0,0,0,0,30,5,0,0,0,0,false};
   contact.retained_defense_action=0;MatchContentIdentity identity{};identity[0]=1;
   std::ostringstream valid(std::ios::binary);write_match_save(valid,contact,identity);
   MatchConfig config{};config.initial=contact.session;config.mode=MatchTimingMode::original_backed;
   require(create_match(config,content).state.retained_defense_action==0,
    "Actual current field contact action was not derived from its decoded context");
   config.retained_defense_action=1;
   require(create_match(config,content).unsupported==UnsupportedCapability::initialization,
    "Inactive raw043D allowance overrode an actual current defender action");
   contact.retained_defense_action=raw;std::ostringstream invalid(std::ios::binary);bool rejected=false;
   try{write_match_save(invalid,contact,identity);}catch(const std::invalid_argument&){rejected=true;}
   require(rejected && invalid.str().empty(),"Active field contact accepted contradictory raw043D or partial save output");
   for(unsigned count=0;count<8 && live.session.phase!=FieldSessionPhase::shot_approach_ready;++count)advance(0,0);
   require(live.session.phase==FieldSessionPhase::shot_approach_ready && live.session.area_defender_cursor==65 &&
    live.session.area_special_cursor==65 && live.retained_defense_action==raw,
    "Empty next-shot prefix changed inactive616/625/043D before their owning writes");
  } else if(action==2) {
   for(unsigned count=0;count<5 && live.session.phase!=FieldSessionPhase::player_control;++count)advance(0,0);
   require(live.session.phase==FieldSessionPhase::player_control,
    "Post-restart ordinary dribble could not complete its field action");
   advance(0,0);
   require(live.session.phase==FieldSessionPhase::control_ready && live.session.area_defender_cursor==65 &&
    live.session.area_special_cursor==65 && live.retained_defense_action==raw,
    "Post-restart dribble did not return to ordinary control with its inactive bytes");
  }
 }
}
static void post_restart_ai_defense_replaces_only_its_active_subtypes() {
 auto data=opponent_area_shot_tests::synthetic_content();
 data.field_encounter_comparison=FieldEncounterComparisonContent{};data.field_encounter_flow=FieldEncounterFlowContent{};
 data.attack.skill_selectors[0]={1,1,1};data.attack.moves[0]={{0,0,5,0}};data.attack.strength_curve.fill(30);
 data.ai_keeper_choice=std::make_shared<AiKeeperContent>();data.ai_pass_defense=AiPassDefenseContent{};
 data.ai_pass_defense->profile_rows.resize(118);data.ai_pass_defense->rows.resize(1);
 data.ai_pass_defense->rows[0].fill(34);data.ai_pass_defense->block_options.resize(118);
 MatchContent content{};content.data=data;content.field_encounter_observation=FieldEncounterObservation{};
 content.field_encounter_observation->random_values=std::array<std::uint8_t,2>{13,3};
 for(const auto count:{0u,2u,5u}) {
  auto s=prepare_session_control(goal_return(0)).state;s.phase=FieldSessionPhase::attack_choice_pending;
  s.action->action=0;s.action->menu_route=0;s.action->cursor=128;s.current.clock.ball_mode=0;
  s.current.field.selected_defenders=static_cast<std::uint8_t>(count);s.scheduling->selected_ids.fill(0);
  for(unsigned i=0;i<count;++i)s.scheduling->selected_ids[i]=static_cast<std::uint8_t>(12+i);
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,255,0};
  s.human_defense_choices->subtypes={3,128,3,128,3};const auto before=s;
  MatchRuntimeState input{};input.session=s;input.retained_defense_action=19;input.ball_fraction=MatchBallFraction{55,77};
  const auto prepared=step_match(input,{MatchInputKind::tick,1},content);
  if(prepared.unsupported)throw std::runtime_error("Post-restart active subtype replacement failed: "+prepared.diagnostic);
  require(prepared.state.session.phase==FieldSessionPhase::field_attack_prepared && !prepared.state.session.boundary_restart,
   "New ordinary AI choices did not enter their actual field preparation");
  for(unsigned i=0;i<5;++i)require(prepared.state.session.human_defense_choices->subtypes[i]==(i<count?0:before.human_defense_choices->subtypes[i]) &&
   prepared.state.session.human_defense_choices->actions[i]==(i<count?0:before.human_defense_choices->actions[i]),
   "AI choice did not replace exactly its active action/subtype slots");
  require(input.session.human_defense_choices->subtypes==before.human_defense_choices->subtypes &&
   prepared.state.retained_defense_action==(count?0:19),"AI choice changed source history or invented an empty-prefix043D write");
  require(prepared.state.session.recovery->opposing_player==(count?11+count:before.recovery->opposing_player),
   "AI selector did not retain its actual last selected opposing player");
  opponent_area_shot_tests::roundtrip(prepared.state.session);
 }
}
int main(){try {
 post_restart_ai_defense_replaces_only_its_active_subtypes();
 post_restart_home_actions_continue_through_decoded_saves();
 goal_foul_area_resume_preserves_keeper_choice_and_defense_history();
 provisional_goal_menu_does_not_claim_original_random_provenance();
 restart_shot_enters_real_keeper_prefix_without_choices();
 goal_foul_result_zero_uses_actual_score_and_scorer();
 goal_foul_resume_uses_its_actual_keeper_choice();
 goal_foul_actions_survive_new_boundary_entry();
 new_foul_observations_roundtrip_without_rewriting_old_envelopes();
 corner_contact_initialization_preserves_actual_defense_knowledge();
 throw_area_gate_preserves_actual_action_and_inactive_history();
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  const auto incoming=goal_return(side);const auto ready=prepare_session_control(incoming);
  const auto& s=ready.state;
  require(s.phase==FieldSessionPhase::control_ready && s.current.field.ball_x==102 && s.current.field.ball_y==130 &&
   s.current.field.ball_cell==field_cell_at(102,130),"Restart E0DF did not refresh the actual current carrier position");
  require(s.area_defender_cursor==5 && s.area_sequence_result==3 && s.saved_ball_flight_flag==1 &&
   s.area_ai_target && s.area_ai_target->recipient==incoming.area_ai_target->recipient,
   "Control setup discarded original inactive616/result/flight/recipient bytes");
  require(!s.recovery->ball_variant && !s.current.field.selected_defenders && s.current.clock.ball_mode==128 &&
   s.current.clock.script_flags==128 && s.control->decision_timer==10 && s.current.field.movement_region==255 &&
   s.control->facing==(side?0:64) && s.experience->totals[10]==256,
   "Restart control setup missed genuine E0DF/E233 initialization");
  require(s.current.clock.remaining==123 && incoming.current.field.ball_x==100,
   "Restart control setup repeated clock or mutated its input");
  for(const auto& p:s.current.field.roster)require(p.stamina==400,"Restart control setup invented energy cost");
  require(s.ball_trajectory && (s.ball_trajectory->x&255u)==55 && (s.ball_trajectory->y&255u)==77,
   "Restart control setup changed retained ball fractions");
  std::ostringstream saved(std::ios::binary);write_phase_session(saved,s);
  std::istringstream input(saved.str(),std::ios::binary);const auto loaded=load_phase_session(input);
  std::ostringstream again(std::ios::binary);write_phase_session(again,loaded);
  require(saved.str()==again.str(),"Restart control boundary failed byte-identical phase reload");
  MatchRuntimeState runtime{};runtime.session=incoming;runtime.mode=MatchTimingMode::original_backed;
  runtime.retained_defense_action=19;runtime.ball_fraction=MatchBallFraction{55,77};
  MatchContent content{};content.data=ShotContent{};
  const auto live=step_match(runtime,{MatchInputKind::tick,1},content);
  require(!live.unsupported && live.state.session.phase==FieldSessionPhase::control_ready &&
   live.state.retained_defense_action==19,"Runtime failed to continue actual restart control without changing043D");
  MatchContentIdentity identity{};identity[0]=1;std::ostringstream outer(std::ios::binary);
  write_match_save(outer,live.state,identity);std::istringstream reload(outer.str(),std::ios::binary);
  const auto reopened=load_match_save(reload,identity);std::ostringstream repeated(std::ios::binary);
  write_match_save(repeated,reopened,identity);require(outer.str()==repeated.str(),"Restart control match reload changed bytes");
  auto playable=live.state;playable.mode=MatchTimingMode::provisional_demo;playable.demo_rng=1;
  auto live_data=opponent_area_shot_tests::synthetic_content();
  live_data.movement=FieldPhaseContent{};live_data.control_movement=ControlMovementContent{};
  MatchContent live_content{};live_content.data=live_data;
  if(!side) {
   auto moving=playable;moving.session.control->decision_timer=0;
   auto movement_content=live_content;movement_content.data->movement->profiles.speeds.resize(1);
   movement_content.data->control_movement->carrier_speeds[0]=256;
   const auto moved=step_match(moving,{MatchInputKind::tick,moving.last_sequence+1,1,0},movement_content);
   if(moved.unsupported)throw std::runtime_error("Post-restart integer movement failed: "+moved.diagnostic);
   require(moved.state.session.current.field.ball_x==103 && moved.state.session.ball_trajectory &&
    (moved.state.session.ball_trajectory->x>>8)==103 && (moved.state.session.ball_trajectory->x&255u)==55 &&
    (moved.state.session.ball_trajectory->y&255u)==77,
    "Post-restart carrier movement lost current ball high bytes or changed retained low bytes");
   opponent_area_shot_tests::roundtrip(moved.state.session);
  }
  for(unsigned tick=0;tick<10;++tick) {
   const auto next=step_match(playable,{MatchInputKind::tick,playable.last_sequence+1},live_content);
   require(!next.unsupported && next.state.session.phase==FieldSessionPhase::control_ready &&
    next.state.session.control->decision_timer==9-tick && next.state.retained_defense_action==19 &&
    next.state.session.area_defender_cursor==5 && next.state.session.area_sequence_result==3,
    "Restart control could not resume ordinary live input while preserving inactive bytes");
   playable=next.state;
  }
  const auto decision=step_match(playable,{MatchInputKind::tick,playable.last_sequence+1},live_content);
  require(!decision.unsupported && decision.state.session.phase==FieldSessionPhase::control_clock_pending &&
   decision.state.session.control->decision_timer==10 && decision.state.session.current.clock.remaining==123,
   "Restart control did not reach the ordinary once-only decision clock boundary");
  live_content.data->world_step=WorldStepContent{};
  live_content.data->world_step->stamina_curve.fill(500);
  live_content.data->goalkeepers.skills.resize(1);
  const auto clocked=step_match(decision.state,{MatchInputKind::tick,decision.state.last_sequence+1},live_content);
  require(!clocked.unsupported && clocked.state.session.phase==FieldSessionPhase::field_round_pending &&
   clocked.state.session.current.clock.remaining==122 && clocked.state.retained_defense_action==19 &&
   clocked.state.session.area_defender_cursor==5 && clocked.state.session.area_sequence_result==3,
   "Restart live control could not advance its once-only clock with retained inactive bytes");
  live_content.data->movement->profiles.speeds.resize(1);
  live_content.data->movement->geometry.direction_thresholds.fill(65535);
  const auto rounded=step_match(clocked.state,{MatchInputKind::tick,clocked.state.last_sequence+1},live_content);
  require(!rounded.unsupported && (rounded.state.session.phase==FieldSessionPhase::control_ready ||
   rounded.state.session.phase==FieldSessionPhase::field_contact_pending) &&
   rounded.state.session.current.clock.remaining==122,
   "Restart live control could not complete its following physical field round");
 }
 std::cout<<"PASS boundary_restart_continuation_tests\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
