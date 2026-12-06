#include "captain/boundary_restart_session.hpp"
#include "captain/restart_options.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/match_save.hpp"
#include "captain/match_client.hpp"
#include "captain/goal_foul_session.hpp"
#include "captain/clearance_race.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

using namespace captain;
static void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
static void roundtrip(const PhaseSessionState& state) {
 std::ostringstream first(std::ios::binary);write_phase_session(first,state);
 std::istringstream input(first.str(),std::ios::binary);const auto loaded=load_phase_session(input);
 std::ostringstream second(std::ios::binary);write_phase_session(second,loaded);
 require(first.str()==second.str(),"A real restart menu boundary failed byte-identical save/reload");
 MatchRuntimeState match{};match.session=state;match.mode=MatchTimingMode::original_backed;
 if(state.boundary_restart && (state.boundary_restart->caller==BoundaryRestartCaller::goal_kick ||
    state.boundary_restart->caller==BoundaryRestartCaller::keeper_outlet ||
    state.boundary_restart->caller==BoundaryRestartCaller::corner) && state.area_contact)
  match.retained_defense_action=state.area_contact->defense_action;
 if(state.boundary_restart && state.boundary_restart->caller==BoundaryRestartCaller::goal_foul && state.keeper_menu_action)
  match.retained_defense_action=*state.keeper_menu_action;
 if(state.boundary_restart && state.boundary_restart->caller==BoundaryRestartCaller::field_foul &&
    state.boundary_restart->foul_formation && state.action->action==0 && state.area_contact &&
    state.area_contact->defense_action==0 && state.area_contact->result<=3)
  match.retained_defense_action=std::uint8_t{0};
 MatchContentIdentity identity{};identity[0]=1;
 std::ostringstream outer(std::ios::binary);write_match_save(outer,match,identity);
 std::istringstream saved(outer.str(),std::ios::binary);const auto reopened=load_match_save(saved,identity);
 std::ostringstream again(std::ios::binary);write_match_save(again,reopened,identity);
 require(outer.str()==again.str(),"A real restart boundary failed match-save roundtrip");
}
static void verify_e233_active_control(const BoundaryRestartAdvance& out,std::uint8_t side,std::uint16_t prior_xp10) {
 const auto& s=out.state;
 require(s.current.clock.script_flags==128 && s.current.clock.ball_mode==128 &&
  s.control->travel_accumulator==0 && s.control->display_parameter==2 && s.control->motion_requested==0 &&
  s.experience->totals[10]==static_cast<std::uint16_t>((prior_xp10&255u)|256u),
  "1F:E233 added-time active control lost its clock/control/XP10 state writes");
 if(side==0) {
  require(out.presentation.size()==3 &&
   out.presentation[0].kind==ControlPresentationKind::script && out.presentation[0].id==30 &&
   out.presentation[1].kind==ControlPresentationKind::field_map && out.presentation[1].id==0 &&
   out.presentation[2].kind==ControlPresentationKind::display && out.presentation[2].id==48,
   "1F:E233 side0 added-time emitted the wrong presentation sequence");
 } else {
  require(out.presentation.size()==4 &&
   out.presentation[0].kind==ControlPresentationKind::script && out.presentation[0].id==30 &&
   out.presentation[1].kind==ControlPresentationKind::field_map && out.presentation[1].id==0 &&
   out.presentation[2].kind==ControlPresentationKind::display && out.presentation[2].id==49 &&
   out.presentation[3].kind==ControlPresentationKind::display && out.presentation[3].id==50,
   "1F:E233 side11 added-time emitted the wrong presentation sequence");
 }
}
static void retained_restart_action_roundtrip(const PhaseSessionState& state) {
 MatchContentIdentity identity{};identity[0]=1;
 auto match=std::make_unique<MatchRuntimeState>();
 auto config=std::make_unique<MatchConfig>();
 auto content=std::make_unique<MatchContent>();
 content->data=ShotContent{};
 for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
  for(const auto action:{std::uint8_t{0},std::uint8_t{6},std::uint8_t{7},std::uint8_t{8},std::uint8_t{9},std::uint8_t{18},std::uint8_t{19}}) {
   *match=MatchRuntimeState{};match->session=state;match->mode=mode;match->retained_defense_action=action;
   if(mode==MatchTimingMode::provisional_demo)match->demo_rng=1;
   std::ostringstream saved(std::ios::binary);write_match_save(saved,*match,identity);
   std::istringstream input(saved.str(),std::ios::binary);const auto loaded=load_match_save(input,identity);
   require(loaded.retained_defense_action==action,"Inactive restart lost actual retained043D on reload");
   std::ostringstream again(std::ios::binary);write_match_save(again,loaded,identity);
   require(saved.str()==again.str(),"Inactive retained043D restart changed its saved bytes");
   *config=MatchConfig{};config->initial=state;config->mode=mode;config->retained_defense_action=action;
   if(mode==MatchTimingMode::provisional_demo)config->seed=1;
   const auto created=create_match(*config,*content);
   require(!created.unsupported && created.state.retained_defense_action==action,
    "Restart snapshot initialization rejected an explicitly observed inactive043D");
  }
  for(const auto invalid:{std::uint8_t{10},std::uint8_t{17},std::uint8_t{20},std::uint8_t{255}}) {
   *match=MatchRuntimeState{};match->session=state;match->mode=mode;match->retained_defense_action=invalid;
   if(mode==MatchTimingMode::provisional_demo)match->demo_rng=1;
   std::ostringstream saved(std::ios::binary);bool rejected=false;
   try{write_match_save(saved,*match,identity);}catch(const std::invalid_argument&){rejected=true;}
   require(rejected && saved.str().empty(),"Unobserved inactive043D was saved or partially wrote output");
   *config=MatchConfig{};config->initial=state;config->mode=mode;config->retained_defense_action=invalid;
   if(mode==MatchTimingMode::provisional_demo)config->seed=1;
   require(create_match(*config,*content).unsupported==UnsupportedCapability::initialization,
    "Restart initialization admitted an unobserved inactive043D");
  }
 }
}
static ShotContent corner_content() {
 auto c=opponent_area_shot_tests::synthetic_content();
 c.boundary_restart=BoundaryRestartContent{};auto& b=*c.boundary_restart;
 b.throw_in_takers.fill(2);b.corner_team_flags=160;b.corner_action_row=30;b.corner_recipient_row=31;
 b.corner_action_choices.fill(34);
 for(unsigned i=0;i<10;++i)b.taker_navigation[i].fill(static_cast<std::uint8_t>(i+1u));
 b.taker_navigation[0][0]=2;
 c.ai_area_choice=AiAreaChoiceContent{};c.ai_area_choice->recipient_rows.resize(48);
 c.ai_area_choice->recipient_rows[31].fill(8);
 c.restart_formations=RestartFormationContent{};
 for(auto& row:c.restart_formations->cells)row.fill(255);
 c.restart_formations->taker_cells.fill(233);
 c.restart_formations->cells[6][3]=221;c.restart_formations->cells[7][3]=95;
 c.restart_formations->cells[6][6]=233;c.restart_formations->cells[6][17]=233;
 c.action_menu=ActionMenuContent{};c.action_menu->directions[4]={0,1,255,255};
 c.field_players.skills[0].fill(16);c.attack.strength_curve.fill(64);
 c.attack.skill_selectors[0]={1,1,1};c.attack.skill_selectors[1]={1,1,1};
 c.attack.moves[0]={{0,0,80,0}};c.attack.moves[1]={{0,0,20,0}};
 c.ai_keeper_choice=std::make_shared<AiKeeperContent>();c.ai_field_choice=AiFieldChoiceContent{};
 c.ai_field_choice->empty_pass_options=std::array<std::uint8_t,118>{};c.ai_field_choice->empty_pass_options->fill(1);
 c.ai_field_choice->no_variant_zero_shot_options=std::array<std::uint8_t,118>{};
 c.ai_field_choice->no_variant_zero_shot_options->fill(1);
 c.approach=ShotApproachContent{};c.approach->inner_distance.fill(1);c.approach->outer_distance.fill(1);
 return c;
}
static PhaseSessionState corner_after_options(std::uint8_t side,bool bottom,const ShotContent& content) {
 PhaseSessionState s{};s.phase=FieldSessionPhase::boundary_restart;
 s.control=ControlContext{};s.control->controlled_player=1;s.action=ActionContext{};s.recovery=RecoveryContext{};
 s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
 s.current.field.side=side;s.current.field.ball_owner=static_cast<std::uint8_t>(side+1u);
 s.current.field.ball_x=side?40:216;s.current.field.ball_y=bottom?172:84;s.current.field.ball_cell=255;
 s.current.clock.remaining=180;s.area_defender_cursor=5;s.area_sequence_result=3;s.area_special_cursor=7;
 for(auto& p:s.current.field.roster)p={4,0,400};
 for(auto& p:s.current.field.motion){p.x=(100u<<8)|17u;p.y=(132u<<8)|211u;}
 s.area_ai_target=PhaseSessionState::AreaAiTarget{19,78,0};
 BoundaryRestartObservation observed{};observed.caller_mode=std::uint8_t{0};
 s=begin_boundary_restart(s,observed,content).state;
 s=open_prepared_restart_options(s).state;s=poll_prepared_restart_options(s,128,0).state;
 s=advance_boundary_restart(s,{},content).state;
 s.boundary_restart->raw626=std::uint8_t{99};s.boundary_restart->depth627=std::uint8_t{203};
 s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(s.current.field.ball_x)<<8)|17u),
  static_cast<std::uint16_t>((unsigned(s.current.field.ball_y)<<8)|211u),0x1234,0xfedc,91,1};
 s.recovery->x_jitter_control=91;roundtrip(s);return s;
}
static void corner_selects_actual_taker_and_places_formation() {
 const auto content=corner_content();
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const bool bottom:{false,true}) {
  auto s=corner_after_options(side,bottom,content);const auto initial=s;
  BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{0,156};
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.action->cursor==(bottom?7:6),"Corner orientation did not initialize the original061E formation selection");
  if(side==0) {
   require(s.phase==FieldSessionPhase::restart_taker_poll && s.current.field.ball_owner==1,
    "Home corner did not enter actual9E7C with initial taker1");
   observed.buttons=std::array<std::uint8_t,2>{1,1};
   s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
   require(s.current.field.ball_owner==2 && s.phase==FieldSessionPhase::restart_taker_poll,
    "Home corner ignored the owning navigation table or prematurely confirmed a direction");
   observed.buttons=std::array<std::uint8_t,2>{128,128};
   s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  } else {
   require(s.current.field.ball_owner==20 && s.action->action==1 && s.recovery->attack_subtype==0 &&
    s.boundary_restart->recipient5fc==12 && s.area_ai_target->recipient==12 && s.area_ai_target->cell==78,
    "Away corner did not consume genuine TEAM selector9 and current pre-formation recipient geometry");
  }
  require(s.phase==FieldSessionPhase::restart_formation_ready,"Corner taker selection skipped its formation boundary");
  s=advance_boundary_restart(s,{},content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_formation_confirm && s.boundary_restart->cursor624==0 &&
   s.boundary_restart->raw626==(side?12:19) && s.boundary_restart->depth627==203,
   "Corner confirmation did not overwrite actual0626 from05FC while preserving known inactive0627");
  const auto taker=s.current.field.ball_owner;const auto& p=s.current.field.motion[field_motion_index(taker)];
  require(s.current.field.ball_x==(p.x>>8) && s.current.field.ball_y==(p.y>>8) &&
   (p.x&255u)==17 && (p.y&255u)==211,"Corner formation changed fractions or failed the current-taker ball snap");
  require(s.ball_trajectory && (s.ball_trajectory->x>>8)==s.current.field.ball_x &&
   (s.ball_trajectory->y>>8)==s.current.field.ball_y && (s.ball_trajectory->x&255u)==17 &&
   (s.ball_trajectory->y&255u)==211 && s.ball_trajectory->vx==0x1234 && s.ball_trajectory->vy==0xfedc,
   "Corner E6EC snap left stale ball-coordinate aliases or changed retained fractions/velocity");
  require(s.current.clock.remaining==180 && s.current.field.roster[taker].stamina==400 &&
   initial.current.field.motion[field_motion_index(2)].x==((100u<<8)|17u),
   "Corner taker/formation repeated preparation, time or mutated input");
 }
}
static PhaseSessionState corner_confirmation(std::uint8_t side,const ShotContent& content) {
 auto s=corner_after_options(side,false,content);BoundaryRestartObservation observed{};
 observed.random_values=std::array<std::uint8_t,2>{0,156};s=advance_boundary_restart(s,observed,content).state;
 if(!side){observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;}
 s=advance_boundary_restart(s,{},content).state;return s;
}
static void corner_confirmation_editor_preserves_real_scratch_and_both_sides() {
 const auto content=corner_content();
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto initial=corner_confirmation(side,content);BoundaryRestartObservation observed{};
  observed.buttons=std::array<std::uint8_t,2>{192,192};
  const auto cancelled=advance_boundary_restart(initial,observed,content).state;roundtrip(cancelled);
  require(cancelled.phase==(side?FieldSessionPhase::restart_attack_prepare:FieldSessionPhase::restart_taker_poll) &&
   cancelled.boundary_restart->recipient5fc==(side?12:19),"Corner B did not restore saved05FC or follow the actual side-specific reselect branch");
  auto s=initial;observed.buttons=std::array<std::uint8_t,2>{4,4};
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.boundary_restart->cursor624==64,"Corner confirmation did not toggle the real0624 option");
  observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_editor_opening,"Corner editor did not expose actual script56 before consuming it");
  BoundaryRestartObservation ack{};ack.presentation=BoundaryRestartPresentation{0,23,std::uint8_t{1}};
  s=advance_boundary_restart(s,ack,content).state;roundtrip(s);
  const auto original_cell=s.current.field.ball_cell;
  require(s.phase==FieldSessionPhase::restart_editor_options && s.area_special_cursor==1 &&
   s.boundary_restart->cursor624==original_cell && s.control->motion_requested==0,
   "Corner editor did not execute actual9D1B redraw clear after nonzero script56 motion");
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_editor_player && s.boundary_restart->recipient5fc==6,
   "Corner editor did not select the first home player at0624 on both possession sides");
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_editor_move && s.area_defender_cursor==original_cell,
   "Corner editor failed to save the selected player's original cell in0616");
  const auto direction=static_cast<std::uint8_t>(original_cell>=228?2:1);
  const auto moved_cell=static_cast<std::uint8_t>(unsigned(original_cell)+(direction==1?12u:244u));
  observed.buttons=std::array<std::uint8_t,2>{direction,direction};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.boundary_restart->cursor624==moved_cell,"Corner editor used held throw movement instead of the original pressed grid delta");
  observed.buttons=std::array<std::uint8_t,2>{64,64};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  const auto& restored=s.current.field.motion[field_motion_index(6)];
  require(s.phase==FieldSessionPhase::restart_editor_player && s.boundary_restart->cursor624==original_cell &&
   unsigned(restored.x>>8)==52u+8u*(original_cell/12u) && unsigned(restored.y>>8)==84u+8u*(original_cell%12u) &&
   (restored.x&255u)==17u && (restored.y&255u)==211u,"Corner editor B did not restore original cell coordinates and fractions");
  observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;
  observed.buttons=std::array<std::uint8_t,2>{direction,direction};s=advance_boundary_restart(s,observed,content).state;
  observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_editor_options && s.area_defender_cursor==original_cell,
   "Corner editor commit cleared retained0616 or returned to a fabricated phase");
  observed.buttons=std::array<std::uint8_t,2>{4,4};s=advance_boundary_restart(s,observed,content).state;
  observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==(side?FieldSessionPhase::restart_attack_prepare:FieldSessionPhase::restart_action_poll) &&
   s.boundary_restart->recipient5fc==(side?12:19) && s.current.clock.ball_mode==0 && s.area_defender_cursor==original_cell &&
   s.current.clock.remaining==180,"Corner editor finish lost saved05FC/0616 or repeated the clock");
 }
}
static void corner_actions_prepare_once_and_use_actual_delivery_tails() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto action:{std::uint8_t{0},std::uint8_t{1}}) {
  auto content=corner_content();content.boundary_restart->corner_action_choices.fill(action?34:17);
  auto s=corner_confirmation(side,content);BoundaryRestartObservation observed{};
  observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  if(!side) {
   require(s.phase==FieldSessionPhase::restart_action_poll && s.action->menu_route==4 && s.action->cursor==0,
    "Corner home menu did not initialize actual route4/061E/0628");
   const auto direction=static_cast<std::uint8_t>(action?2:1);observed.buttons=std::array<std::uint8_t,2>{direction,direction};
   s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
   require(s.action->action==action && (s.action->cursor&128u),"Corner route4 ignored the owning pressed direction table");
   observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
   if(action) {
    require(s.phase==FieldSessionPhase::restart_target_opening,"Corner pass did not expose actual script56 before its ordinary target grid");
    BoundaryRestartObservation ack{};ack.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
    s=advance_boundary_restart(s,ack,content).state;roundtrip(s);
    require(s.phase==FieldSessionPhase::restart_target_poll && s.area_special_cursor==0 && s.current.clock.ball_mode==129,
     "Corner pass target did not initialize real0625/0624/062D");
    observed.buttons=std::array<std::uint8_t,2>{2,2};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
    observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
    require(s.area_ai_target->recipient==3 && s.area_ai_target->cell==221,"Corner pass target failed its actual home candidate selection");
   }
  }
  require(s.phase==FieldSessionPhase::restart_attack_prepare && s.current.clock.remaining==180,
   "Corner action repeated time or skipped its once-only9335 preparation boundary");
  observed.random_values=std::array<std::uint8_t,2>{20,156};
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  const auto stamina=static_cast<std::uint16_t>(side?400:(action?380:320));const auto power=s.action->power;
  require(s.phase==FieldSessionPhase::restart_clock_ready && s.current.field.roster[s.current.field.ball_owner].stamina==stamina &&
   s.recovery->attack_subtype==0 && s.current.clock.remaining==180,"Corner preparation invented bit128 for E2>=8, charged the wrong side or advanced time");
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_delivery_ready && s.current.clock.remaining==162 && s.current.clock.extra_time==1 &&
   s.current.field.elapsed==18 && s.action->power==power && s.current.field.roster[s.current.field.ball_owner].stamina==stamina,
   "Corner clock did not apply elapsed18/extra1 exactly once after preparation");
  const auto presentation=advance_boundary_restart(s,{},content);
  require(presentation.state.phase==FieldSessionPhase::restart_delivery_presentation && presentation.presentation.size()==1 &&
   presentation.presentation[0].id==(action?38:37),"Corner action dispatched the wrong original delivery script");
  s=presentation.state;roundtrip(s);PassDistanceContent distance{};distance.values.fill(7);
  if(action) {
   const auto recipient=s.area_ai_target->recipient;auto& receiver=s.current.field.motion[field_motion_index(recipient)];
   receiver.x=(148u<<8)|31u;receiver.y=(108u<<8)|29u;
  }
  BoundaryRestartObservation ack{};ack.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};ack.random_values=std::array<std::uint8_t,2>{20,156};
  s=advance_boundary_restart(s,ack,content,&distance).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_flight_setup && s.shot_flight->counter==(action?77:102) &&
   s.shot_flight->distance==(action?7:9) && s.current.clock.remaining==162 && s.action->power==power &&
   s.current.field.roster[s.current.field.ball_owner].stamina==stamina && s.ball_trajectory->flags==action,
   "Corner prepared tail lost actual61B cached alias/counter/distance or repeated preparation/clock");
  require(action?(s.area_ai_target->cell==field_cell_at(148,108)):(s.current.field.random_first==10),
   "Corner delivery missed current receiver refresh or actual shot-target LSR E2");
  MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
  ack.position=AreaShotFlightPosition{17,211,0x1234,0xfedc};
  const auto flight=begin_boundary_restart_flight(s,ack,geometry,velocity);roundtrip(flight);
  require(flight.saved_ball_flight_flag==action && flight.shot_flight->counter==(action?77:102) &&
   flight.current.field.elapsed==0 && flight.current.clock.remaining==162 && flight.action->power==power &&
   flight.current.field.roster[flight.current.field.ball_owner].stamina==stamina,
   "Corner E73E entry reused ordinary field counter/flag or charged cost/time again");
 }
}
static PhaseSessionState caught_keeper_outlet(std::uint8_t side,std::uint8_t x,std::uint8_t y) {
 PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_outlet_pending;
 auto& f=s.current.field;f.side=side;f.ball_owner=side;f.ball_x=x;f.ball_y=y;f.ball_cell=field_cell_at(x,y);
 f.selected_defenders=1;f.random_first=1;f.random_second=157;
 for(auto& p:f.roster)p={4,0,400};
 for(auto& p:f.motion){p.x=(100u<<8)|17u;p.y=(132u<<8)|211u;}
 f.keepers[side?1:0].penalty_duration=x;
 s.current.clock.remaining=131;s.current.clock.extra_time=5;
 s.action=ActionContext{};s.action->action=1;s.action->power=57;s.action->menu_route=4;
 s.recovery=RecoveryContext{};s.recovery->opposing_player=side;s.recovery->ball_variant=2;s.recovery->x_jitter_control=91;
 s.control=ControlContext{};s.control->controlled_player=1;
 s.scheduling=SchedulingContext{};s.scheduling->selected_ids[0]=side;
 s.experience=ExperienceState{};s.experience->totals[3]=123;s.area_sequence_result=3;s.area_special_cursor=7;
 s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(x)<<8)|17u),
  static_cast<std::uint16_t>((unsigned(y)<<8)|211u),0x1234,0xfedc,91,0};
 s.boundary_restart=BoundaryRestartContext{};auto& c=*s.boundary_restart;c.caller=BoundaryRestartCaller::keeper_outlet;
 c.cursor624=std::uint8_t{64};c.raw626=std::uint8_t{19};c.depth627=std::uint8_t{203};c.recipient5fc=static_cast<std::uint8_t>(side+6u);
 c.retained_distance62b=std::uint8_t{45};c.target_candidates=BoundaryRestartTargetCandidates{77,{2,20,19,7},15};
 return s;
}
static void keeper_outlet_ack_prepares_the_actual_pass_without_another_clock() {
 PassDistanceContent distance{};for(unsigned i=0;i<distance.values.size();++i)distance.values[i]=static_cast<std::uint8_t>(i+1u);
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  for(const auto x:{std::uint8_t{4},std::uint8_t{60},std::uint8_t{196},std::uint8_t{204}}) {
   auto pending=caught_keeper_outlet(side,x,109);roundtrip(pending);
   const auto recipient=*pending.boundary_restart->recipient5fc;
   auto& receiver=pending.current.field.motion[field_motion_index(recipient)];
   receiver.x=(134u<<8)|29u;receiver.y=(126u<<8)|31u;
   const auto before=opponent_area_shot_tests::bytes(pending);
   BoundaryRestartObservation observed{};observed.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
   const auto setup=advance_boundary_restart(pending,observed,{},&distance);roundtrip(setup.state);
   const auto& s=setup.state;
   const auto target=field_cell_at(134,126);
   const auto expected=calculate_keeper_outlet_distance(x,109,target,distance);
   require(boundary_restart_needs_acknowledgement(FieldSessionPhase::keeper_outlet_pending) &&
    s.phase==FieldSessionPhase::restart_flight_setup && s.shot_flight && s.shot_flight->counter==26 &&
    s.shot_flight->distance==expected && s.shot_flight->destination==target && !s.shot_flight->loose_ball &&
    s.boundary_restart->retained_distance62b==expected && s.area_ai_target->recipient==recipient &&
    s.area_ai_target->cell==target && s.saved_ball_flight_flag==1 && s.ball_trajectory->flags==1,
    "Keeper script58 ACK missed actual E059/DF8B/counter26/flag1 preparation");
   require(s.current.clock.remaining==131 && s.current.clock.extra_time==5 && s.current.field.elapsed==0 &&
    s.current.field.ball_owner==side && s.current.field.selected_defenders==1 &&
    s.scheduling->selected_ids[0]==side && s.action->power==57 && s.experience->totals[3]==123 &&
    s.area_sequence_result==3 && s.area_special_cursor==7 && s.boundary_restart->cursor624==64 &&
    s.boundary_restart->raw626==19 && s.boundary_restart->depth627==203 &&
    s.boundary_restart->target_candidates->count==77 && s.boundary_restart->target_candidates->ids[3]==7 &&
    s.boundary_restart->target_candidates->known_mask==15 && s.ball_trajectory->vx==0x1234 &&
    s.ball_trajectory->vy==0xfedc && setup.presentation.empty(),
    "Keeper outlet ACK repeated cost/time or changed inactive physical history before E73E");
   for(const auto& player:s.current.field.roster)require(player.stamina==400,"Keeper outlet charged attacking energy");
   opponent_area_shot_tests::rejects_unchanged(pending,[&]{advance_boundary_restart(pending,{}, {},&distance);});
   opponent_area_shot_tests::rejects_unchanged(pending,[&]{advance_boundary_restart(pending,observed,{});});
   require(opponent_area_shot_tests::bytes(pending)==before,"Keeper outlet ACK changed its input");

   MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
   BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
   observed.position=AreaShotFlightPosition{17,211,0x1234,0xfedc};
   auto flight=begin_boundary_restart_flight(s,observed,geometry,velocity);roundtrip(flight);
   require(flight.shot_flight->counter==26 && flight.current.field.selected_defenders==0 &&
    flight.current.clock.remaining==131 && flight.area_sequence_result==3 &&
    (flight.ball_trajectory->x&255u)==17 && (flight.ball_trajectory->y&255u)==211,
    "Keeper E73E did not clear only its active prefix while preserving fractions/history");
   const auto step=advance_boundary_restart_flight(flight);roundtrip(step.state);
   require(step.state.current.clock.remaining==131 && step.state.shot_flight->counter==26,
    "Keeper-release numeric step rejected its original outside origin or repeated the clock");
   auto arrived=flight;arrived.phase=FieldSessionPhase::restart_flight_arrival;
   arrived.current.field.ball_x=132;arrived.current.field.ball_y=124;arrived.current.field.ball_cell=target;
   arrived.ball_trajectory->x=(132u<<8)|17u;arrived.ball_trajectory->y=(124u<<8)|211u;
   const auto received=advance_boundary_restart(arrived,{},{});roundtrip(received.state);
   require(received.state.phase==FieldSessionPhase::restart_area_entry && received.presentation.empty() &&
    received.state.current.field.ball_owner==recipient && received.state.current.field.ball_x==134 &&
    received.state.current.field.ball_y==126 && (received.state.ball_trajectory->x&255u)==17 &&
    (received.state.ball_trajectory->y&255u)==211 && received.state.current.clock.remaining==131 &&
    received.state.boundary_restart->target_candidates->count==77,
    "Keeper outlet receipt failed the current receiver snap or requested28 before area entry");
  }
 }
}
static void verify_goal_kick_flight_and_return(std::uint8_t side,const PhaseSessionState& s,
 const BoundaryRestartObservation& observed,const MovementGeometryContent& geometry,const BallVelocityContent& velocity) {
  bool rejected=false;
  const auto flight=begin_boundary_restart_flight(s,observed,geometry,velocity);roundtrip(flight);
  require(flight.phase==FieldSessionPhase::restart_flight_ready && flight.shot_flight &&
   flight.shot_flight->distance==77 && flight.shot_flight->counter==26 && flight.saved_ball_flight_flag==1 &&
   flight.current.field.elapsed==0 && flight.area_defender_cursor==5 && flight.area_sequence_result==3,
   "Goal-kick flight lost original counter/distance or reset unrelated inactive bytes");
  require(flight.ball_trajectory && (flight.ball_trajectory->x&255u)==17 &&
   (flight.ball_trajectory->y&255u)==211 && flight.current.clock.remaining==168 && flight.current.clock.extra_time==2,
   "Goal-kick delivery fabricated fractions or repeated its completed clock");
  for(const auto& player:flight.current.field.roster)require(player.stamina==400,"Goal-kick flight charged attacking energy");
  auto own_prefix=flight;own_prefix.current.field.selected_defenders=1;
  own_prefix.scheduling->selected_ids[0]=static_cast<std::uint8_t>(side+1);bool invalid_rejected=false;
  try{validate_phase_session(own_prefix);}catch(const std::invalid_argument&){invalid_rejected=true;}
  require(invalid_rejected,"Fresh goal-kick flight admitted an allied defender prefix");
  auto at_destination=flight;at_destination.current.field.ball_x=100;at_destination.current.field.ball_y=132;
  at_destination.current.field.ball_cell=78;at_destination.ball_trajectory->x=(100u<<8)|17u;
  at_destination.ball_trajectory->y=(132u<<8)|211u;invalid_rejected=false;
  try{validate_phase_session(at_destination);}catch(const std::invalid_argument&){invalid_rejected=true;}
  require(invalid_rejected,"Fresh goal-kick ready state bypassed its already-arrived boundary");
  auto missing=observed;missing.retained_flight_distance.reset();rejected=false;
  try{begin_boundary_restart_flight(s,missing,geometry,velocity);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected,"Goal-kick flight manufactured unknown retained062B distance");
  if(side==0) {
   const auto crossing=advance_boundary_restart_flight(flight);roundtrip(crossing.state);
   require(crossing.state.phase==FieldSessionPhase::restart_flight_callback && crossing.step.additions==3 &&
    crossing.state.current.field.ball_x==63 && crossing.state.current.field.ball_y==112 &&
    crossing.state.current.field.ball_cell==16 && crossing.state.current.clock.remaining==168,
    "Goal-kick numeric flight changed the original cell-crossing or repeated the clock");
   const auto callback=resolve_boundary_restart_flight_cell(crossing.state);roundtrip(callback);
   require(callback.phase==FieldSessionPhase::restart_flight_ready && callback.area_defender_cursor==5 &&
    callback.area_sequence_result==3,"A cell callback reset unrelated arrival-result scratch");
   rejected=false;try{advance_boundary_restart_flight(crossing.state);}catch(const std::invalid_argument&){rejected=true;}
   require(rejected,"Goal-kick flight advanced through an unconsumed defender callback");
  }
  auto same=s;same.current.field.ball_x=100;same.current.field.ball_y=132;same.current.field.ball_cell=78;
  same.recovery->x_jitter_control=91;auto unchanged=observed;
  unchanged.position=AreaShotFlightPosition{55,77,0x1234,0xfedc};
  const auto arrived=begin_boundary_restart_flight(same,unchanged,{},{});roundtrip(arrived);
  require(arrived.phase==FieldSessionPhase::restart_flight_arrival && arrived.ball_trajectory->direction==91 &&
   arrived.ball_trajectory->vx==0x1234 && arrived.ball_trajectory->vy==0xfedc &&
   arrived.ball_trajectory->x==((100u<<8)|55u) && arrived.ball_trajectory->y==((132u<<8)|77u),
   "Already-arrived goal kick calculated a new direction/velocity or snapped its retained position");
  auto offset=arrived;offset.current.field.ball_x=102;offset.current.field.ball_y=130;
  offset.ball_trajectory->x=(102u<<8)|55u;offset.ball_trajectory->y=(130u<<8)|77u;
  const auto received=advance_boundary_restart(offset,{},{});roundtrip(received.state);
  require(received.state.phase==FieldSessionPhase::restart_possession_pending &&
   received.state.current.field.ball_owner==side+6 && received.state.current.field.ball_x==102 &&
   received.state.current.field.ball_y==130 && received.presentation.size()==1 && received.presentation[0].id==28,
   "Goal-kick return failed to transfer possession or performed an ordinary recipient snap");
  auto ack=BoundaryRestartObservation{};ack.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  const auto control=advance_boundary_restart(received.state,ack,{});roundtrip(control.state);
  require(control.state.phase==FieldSessionPhase::restart_control_entry && control.state.control->facing==64 &&
   control.state.current.field.ball_x==102 && control.state.current.field.ball_y==130 &&
   control.state.area_defender_cursor==5 && control.state.area_sequence_result==3,
   "Goal-kick script acknowledgement changed numeric state or lost actual presentation postconditions");
  rejected=false;try{advance_boundary_restart(received.state,{},{});}catch(const std::invalid_argument&){rejected=true;}
  require(rejected,"Goal-kick possession script continued without its explicit postconditions");
}
static void goal_kick_uses_current_keeper_without_energy_debit() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::boundary_restart;
  s.control=ControlContext{};s.control->controlled_player=1;s.action=ActionContext{};
  s.recovery=RecoveryContext{};s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
  auto& f=s.current.field;f.side=side;f.ball_owner=side+2;f.ball_x=side?216:40;f.ball_y=124;f.ball_cell=255;
  s.current.clock.remaining=180;
  for(auto& p:f.roster)p={4,0,400};
  for(auto& p:f.motion){p.x=(100u<<8)|17u;p.y=(132u<<8)|211u;}
  f.keepers[side?1:0].penalty_duration=side?196:60;
  auto content=std::make_unique<ShotContent>();content->goal_kick_formation=std::array<std::uint8_t,22>{};
  content->goal_kick_formation->fill(255);
  BoundaryRestartObservation observed{};observed.caller_mode=std::uint8_t{0};
  s=begin_boundary_restart(s,observed,*content).state;
  s.kickoff_formation=KickoffFormationContext{{84,172}};
  s=poll_prepared_restart_options(open_prepared_restart_options(s).state,128,0).state;
  observed.home_keeper_y=std::uint8_t{109};observed.away_keeper_y=std::uint8_t{149};observed.random_values=std::array<std::uint8_t,2>{15,156};
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_attack_ready && s.current.field.ball_owner==side &&
   s.current.field.ball_x==(side?196:60) && s.current.field.ball_y==(side?149:109),
   "Goal kick used historical formation Y or lost its current keeper owner/position");
  require(s.area_ai_target && s.area_ai_target->recipient==side+6 && s.area_ai_target->cell==78,
   "Goal-kick recipient did not use original low-nibble/mod10 selection and current position");
  observed.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_clock_ready && s.current.clock.remaining==180 &&
   s.current.field.elapsed==0 && s.current.clock.extra_time==0,
   "Goal-kick script40 acknowledgement advanced the numeric clock before its actual caller");
  const auto before=s;
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_delivery_ready && s.current.clock.remaining==168 &&
   s.current.clock.extra_time==2 && s.current.field.elapsed==12,
   "Goal-kick clock/added-time allowance did not advance exactly once");
  for(unsigned id=0;id<22;++id)require(s.current.field.roster[id].stamina==400,"Goal kick invented an attacking energy debit");
  bool rejected=false;try{advance_boundary_restart(s,observed,*content);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected && before.current.clock.remaining==180,"A completed goal-kick clock could be applied twice or mutated its input");
  {
   auto active=before;active.current.clock.remaining=1;active.current.clock.extra_time=2;
   active.current.clock.script_flags=192;active.current.clock.ball_mode=128;
   active.control->travel_accumulator=17;active.control->display_parameter=9;active.control->motion_requested=5;
   active.experience->totals[10]=0x005au;
   auto active_obs=observed;active_obs.random_values=std::array<std::uint8_t,2>{128,156};
   const auto clock_out=advance_boundary_restart(active,active_obs,*content);
   auto pending_active=clock_out.state;roundtrip(pending_active);
   require(pending_active.phase==FieldSessionPhase::restart_clock_added_time && !pending_active.current.clock.remaining &&
    pending_active.current.clock.extra_time==16 && pending_active.current.clock.script_flags==128 &&
    !pending_active.current.clock.ball_mode && clock_out.presentation.size()==1 && clock_out.presentation[0].id==67,
    "Goal-kick clock added-time failed 192->128 bit6 clear or display67 pause");
   opponent_area_shot_tests::rejects_unchanged(pending_active,[&]{advance_boundary_restart(pending_active,active_obs,*content);});
   pending_active.lifecycle=ClassicMatchLifecycleContext{};pending_active.lifecycle->period27=std::uint8_t{0};
   pending_active.lifecycle->opening44f=std::uint8_t{0};pending_active.lifecycle->opponent2b=std::uint8_t{3};
   const auto resumed_active=advance_boundary_restart(pending_active,active_obs,*content);roundtrip(resumed_active.state);
   require(resumed_active.state.phase==FieldSessionPhase::restart_delivery_ready,
    "Restart clock added-time did not resume delivery_ready under active 0615 bit128");
   verify_e233_active_control(resumed_active,side,0x005au);
  }
  // A second energy debit, ordinary DF8B distance, or lost inactive cursor/result
  // would contradict the continuous955E/E73E caller observations.
  s.area_defender_cursor=5;s.area_sequence_result=3;
  MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
  BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
  observed.position=AreaShotFlightPosition{17,211,0,0};observed.retained_flight_distance=std::uint8_t{77};
  auto runtime=std::make_unique<MatchRuntimeState>();runtime->session=s;runtime->mode=MatchTimingMode::original_backed;
  auto delivered=std::make_unique<MatchContent>();delivered->data=*content;delivered->data->movement=FieldPhaseContent{};
  delivered->data->movement->geometry=geometry;delivered->ball_velocity=velocity;delivered->boundary_restart_observation=observed;
  const auto live_flight=step_match(*runtime,{MatchInputKind::tick,1},*delivered);
  require(!live_flight.unsupported && live_flight.state.session.phase==FieldSessionPhase::restart_flight_ready &&
   live_flight.state.session.current.clock.remaining==168 && live_flight.state.session.shot_flight->counter==26,
   "Actual goal-kick runtime did not hand its completed clock into the general flight");
  roundtrip(live_flight.state.session);
  verify_goal_kick_flight_and_return(side,s,observed,geometry,velocity);
 }
}
static void verify_goal_kick_defender_runtime_creation(const PhaseSessionState& prepared_session,const MatchContent& match_content) {
 auto config=std::make_unique<MatchConfig>();
 for(const auto mode:{MatchTimingMode::original_backed,MatchTimingMode::provisional_demo}) {
  for(const auto explicit_action:{false,true}) {
   *config=MatchConfig{};config->initial=prepared_session;config->mode=mode;
   config->seed=mode==MatchTimingMode::provisional_demo?1:0;
   if(explicit_action)config->retained_defense_action=std::uint8_t{2};
   const auto reopened=create_match(*config,match_content);
   require(!reopened.unsupported && reopened.state.retained_defense_action==2,
    "Opening a real restart snapshot discarded or rejected its serialized current action");
   config->retained_defense_action=std::uint8_t{6};
   require(create_match(*config,match_content).unsupported==UnsupportedCapability::initialization,
    "Restart snapshot creation admitted a conflicting declared current action");
  }
 }
}
static void verify_goal_kick_defender_runtime_demo(const MatchRuntimeState& prepared_state,const MatchContent& match_content) {
 MatchContentIdentity identity{};identity[0]=1;
 auto inconsistent=std::make_unique<MatchRuntimeState>();
 for(const auto corrupt_action:{true,false}) {
  *inconsistent=prepared_state;
  if(corrupt_action)inconsistent->retained_defense_action=std::uint8_t{6};
  else inconsistent->ball_fraction=MatchBallFraction{99,100};
  std::ostringstream invalid(std::ios::binary);bool rejected=false;
  try{write_match_save(invalid,*inconsistent,identity);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected && invalid.str().empty(),
   "Restart match save admitted contradictory active action/fraction bytes or wrote a partial rejection");
 }
 auto demo=std::make_unique<MatchRuntimeState>(prepared_state);demo->mode=MatchTimingMode::provisional_demo;demo->demo_rng=1;
 const auto demo_ready=step_match(*demo,client_input(*demo,0,0),match_content);
 require(!demo_ready.unsupported && demo_ready.state.session.phase==FieldSessionPhase::restart_contact_comparison_ready,
  "Provisional goal-kick announcement failed to acknowledge the actual pending script");
 const auto demo_compared=step_match(demo_ready.state,{MatchInputKind::tick,4},match_content);
 require(!demo_compared.unsupported && demo_compared.state.session.phase==FieldSessionPhase::restart_contact_compared &&
  demo_compared.state.demo_rng!=1,"Provisional restart comparison failed to obtain declared host random input");
 auto strict=std::make_unique<MatchRuntimeState>(demo_ready.state);strict->mode=MatchTimingMode::original_backed;
 const auto missing_random=step_match(*strict,{MatchInputKind::tick,4},match_content);
 require(missing_random.unsupported==UnsupportedCapability::random_state && missing_random.state.last_sequence==3 &&
  missing_random.state.session.phase==FieldSessionPhase::restart_contact_comparison_ready,
  "Strict restart comparison inferred missing random observations or changed rejected state");
}
static void verify_goal_kick_defender_runtime(const PhaseSessionState& s,const MatchContent& match_content) {
 auto runtime=std::make_unique<MatchRuntimeState>();runtime->session=s;runtime->mode=MatchTimingMode::original_backed;
 runtime->retained_defense_action=std::uint8_t{6};runtime->home_keeper_y=std::uint8_t{109};runtime->home_keeper_y_tracked=true;
 const auto runtime_wait=step_match(*runtime,{MatchInputKind::tick,1},match_content);
 require(!runtime_wait.unsupported,"Goal-kick runtime failed its genuine nonempty arrival handoff");
 const auto runtime_prepared=step_match(runtime_wait.state,{MatchInputKind::tick,2},match_content);
 require(!runtime_prepared.unsupported && runtime_prepared.state.retained_defense_action==2 &&
  runtime_prepared.state.session.phase==FieldSessionPhase::restart_contact_prepared &&
  runtime_prepared.state.home_keeper_y==109 && runtime_prepared.state.home_keeper_y_tracked,
  "Goal-kick runtime lost the actual defensive-action write or current keeper knowledge");
 verify_goal_kick_defender_runtime_creation(runtime_prepared.state.session,match_content);
 verify_goal_kick_defender_runtime_demo(runtime_prepared.state,match_content);
}
static void verify_goal_kick_defender_added_time(std::uint8_t side,const PhaseSessionState& result_state,
 const BoundaryRestartObservation& observed,const ShotContent& content) {
  auto active=result_state;active.current.clock.remaining=1;active.current.clock.extra_time=2;
  active.current.clock.script_flags=192;active.current.clock.ball_mode=128;
  active.control->travel_accumulator=17;active.control->display_parameter=9;active.control->motion_requested=5;
  active.experience->totals[10]=0x005au;
  const auto clock_out=advance_boundary_restart(active,observed,content);
  auto pending_active=clock_out.state;roundtrip(pending_active);
  require(pending_active.phase==FieldSessionPhase::restart_contact_added_time && pending_active.current.clock.script_flags==128 &&
   !pending_active.current.clock.ball_mode && clock_out.presentation.size()==1 && clock_out.presentation[0].id==67,
   "Contact added-time failed 192->128 bit6 clear or display67 pause");
  opponent_area_shot_tests::rejects_unchanged(pending_active,[&]{advance_boundary_restart(pending_active,observed,content);});
  pending_active.lifecycle=ClassicMatchLifecycleContext{};pending_active.lifecycle->period27=std::uint8_t{0};
  pending_active.lifecycle->opening44f=std::uint8_t{0};pending_active.lifecycle->opponent2b=std::uint8_t{3};
  const auto ack_active=advance_boundary_restart(pending_active,observed,content);roundtrip(ack_active.state);
  require(ack_active.state.phase==FieldSessionPhase::restart_contact_clock_resumed,
   "Restart contact added-time did not resume under active 0615 bit128");
  verify_e233_active_control(ack_active,side,0x005au);
  const auto finished_active=advance_boundary_restart(ack_active.state,observed,content);roundtrip(finished_active.state);
  require(finished_active.state.phase==FieldSessionPhase::restart_flight_arrival && !finished_active.state.current.field.selected_defenders &&
   finished_active.state.area_defender_cursor==1 && finished_active.state.current.clock.script_flags==128 &&
   finished_active.state.current.clock.ball_mode==128,
   "Restart contact continuation after E233 dropped active-control clock state");
}
static void goal_kick_defender_contact_preserves_saved_variant_and_clock() {
 auto content=std::make_unique<ShotContent>(opponent_area_shot_tests::synthetic_content());
 content->field_players.skills[0].fill(16);
 content->defense.skill_selectors[2]={1,1,1};content->defense.moves[2]={{0,0,0,0}};
 content->pass_flight_comparison=PassFlightComparisonContent{1,0,0,{0,0,0,0}};
 content->contact->field_elapsed[4]=2;content->contact->field_elapsed[5]=1;content->contact->defender_status[2]=6;
 auto match_content=std::make_unique<MatchContent>();match_content->data=*content;
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})
 for(const auto caller:{BoundaryRestartCaller::goal_kick,BoundaryRestartCaller::keeper_outlet}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::restart_flight_arrival;
  s.boundary_restart=BoundaryRestartContext{caller,std::uint8_t{4}};
  if(caller==BoundaryRestartCaller::keeper_outlet)s.boundary_restart->recipient5fc=static_cast<std::uint8_t>(side+6u);
  auto& f=s.current.field;f.side=side;f.ball_owner=side;f.ball_x=100;f.ball_y=132;f.ball_cell=78;f.selected_defenders=1;
  for(auto& player:f.roster)player={4,0,400};for(auto& player:f.motion){player.x=(100u<<8)|17u;player.y=(132u<<8)|211u;}
  s.current.clock.remaining=168;s.current.clock.extra_time=2;
  s.action=ActionContext{};s.action->action=1;s.action->power=17;
  s.recovery=RecoveryContext{};s.recovery->ball_variant=2;s.control=ControlContext{};s.control->controlled_player=1;
  s.experience=ExperienceState{};s.scheduling=SchedulingContext{};
  s.scheduling->selected_ids[0]=side?1:12;s.area_ai_target=PhaseSessionState::AreaAiTarget{static_cast<std::uint8_t>(side+6),78,0};
  s.shot_flight=ShotFlightContext{77,78,26,false};s.ball_trajectory=BallTrajectoryContext{(100u<<8)|17u,(132u<<8)|211u,256,0,0,1};
  s.saved_ball_flight_flag=1;s.area_defender_cursor=5;s.area_sequence_result=3;validate_phase_session(s);
  verify_goal_kick_defender_runtime(s,*match_content);
  const auto waiting=advance_boundary_restart(s,{},*content).state;roundtrip(waiting);
  require(waiting.phase==FieldSessionPhase::restart_contact_wait && !waiting.area_defender_cursor &&
   waiting.area_sequence_result==3 && waiting.recovery->ball_variant==2 && !waiting.boundary_restart->saved_variant44e,
   "Goal-kick arrival reset unrelated result/variant bytes before its actual defender wait");
  auto announced=advance_boundary_restart(waiting,{},*content);roundtrip(announced.state);
  require(announced.state.phase==FieldSessionPhase::restart_contact_prepared && announced.state.area_defender_cursor==0 &&
   announced.state.area_sequence_result==3 && announced.state.boundary_restart->saved_variant44e==2 &&
   announced.state.recovery->ball_variant==0 && announced.presentation.size()==1 && announced.presentation[0].id==7,
   "Goal-kick contact did not preserve the actual saved variant across its defender announcement");
  BoundaryRestartObservation observed{};observed.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  observed.random_values=std::array<std::uint8_t,2>{0,0};
  auto prepared=advance_boundary_restart(announced.state,observed,*content).state;roundtrip(prepared);
  require(prepared.phase==FieldSessionPhase::restart_contact_comparison_ready && prepared.recovery->ball_variant==0 &&
   prepared.boundary_restart->saved_variant44e==2,"Defender script7 acknowledgement lost the pending original stack byte");
  auto compared=advance_boundary_restart(prepared,observed,*content).state;roundtrip(compared);
  require(compared.phase==FieldSessionPhase::restart_contact_compared && compared.area_sequence_result==0 &&
   compared.recovery->ball_variant==0 && compared.boundary_restart->saved_variant44e==2 && compared.action->power==17,
   "Goal-kick comparison restored the saved variant or changed power before the original return");
  auto result=advance_boundary_restart(compared,{},*content);roundtrip(result.state);
  require(result.state.phase==FieldSessionPhase::restart_contact_result && result.state.recovery->ball_variant==2 &&
   !result.state.boundary_restart->saved_variant44e && result.presentation.size()==1 && result.presentation[0].id==11,
   "Goal-kick result did not restore the actual variant before script11");
  const auto finished=advance_boundary_restart(result.state,observed,*content).state;roundtrip(finished);
  require(finished.phase==FieldSessionPhase::restart_flight_arrival && finished.area_defender_cursor==1 &&
   !finished.current.field.selected_defenders && finished.current.clock.remaining==167 && !finished.current.field.elapsed &&
   finished.experience->totals[0]==32 && finished.current.field.ball_owner==side,
   "Goal-kick defender tail lost once-only XP/clock or transferred ownership before returning95D0");
  for(const auto& player:finished.current.field.roster)require(player.stamina==400,"Goal-kick flight defender was charged a new energy debit");
  auto last_tick=result.state;last_tick.current.clock.remaining=1;last_tick.current.clock.extra_time=2;
  observed.random_values=std::array<std::uint8_t,2>{128,0};
  const auto pending=advance_boundary_restart(last_tick,observed,*content).state;roundtrip(pending);
  require(pending.phase==FieldSessionPhase::restart_contact_added_time && !pending.current.clock.remaining &&
   pending.current.clock.extra_time==14 && pending.current.field.selected_defenders==1 && pending.experience->totals[0]==32,
   "Goal-kick contact added-time boundary lost its already-applied XP/clock state");
  const auto acknowledged=advance_boundary_restart(pending,observed,*content).state;roundtrip(acknowledged);
  require(acknowledged.phase==FieldSessionPhase::restart_contact_clock_resumed && acknowledged.current.field.selected_defenders==1 &&
   !acknowledged.area_defender_cursor && acknowledged.experience->totals[0]==32 && acknowledged.current.clock.extra_time==14,
   "Contact display acknowledgement skipped the actual post-clock caller boundary");
  const auto resumed=advance_boundary_restart(acknowledged,observed,*content).state;roundtrip(resumed);
  require(resumed.phase==FieldSessionPhase::restart_flight_arrival && !resumed.current.field.selected_defenders &&
   resumed.area_defender_cursor==1 && resumed.experience->totals[0]==32 && resumed.current.clock.extra_time==14,
   "Goal-kick contact resume repeated XP/time or failed its remaining prefix cleanup");
  verify_goal_kick_defender_added_time(side,result.state,observed,*content);
 }
}
static void corner_pass_contact_and_receipt_use_the_actual_caller() {
 auto content=std::make_unique<ShotContent>(corner_content());
 content->defense.skill_selectors[2]={1,1,1};content->defense.moves[2]={{0,0,0,0}};
 content->pass_flight_comparison=PassFlightComparisonContent{1,0,0,{0,0,0,0}};
 content->contact->field_elapsed[4]=2;content->contact->field_elapsed[5]=1;content->contact->defender_status[2]=6;
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::restart_flight_arrival;s.boundary_restart=BoundaryRestartContext{};
  auto& caller=*s.boundary_restart;caller.caller=BoundaryRestartCaller::corner;caller.cursor624=std::uint8_t(side?0:221);caller.raw626=std::uint8_t{19};
  caller.recipient5fc=static_cast<std::uint8_t>(side+6u);
  auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+2u);
  f.ball_x=100;f.ball_y=132;f.ball_cell=78;f.selected_defenders=1;
  for(auto& p:f.roster)p={4,0,400};for(auto& p:f.motion){p.x=(100u<<8)|17u;p.y=(132u<<8)|211u;}
  s.current.clock.remaining=162;s.current.clock.extra_time=1;s.action=ActionContext{};s.action->action=1;
  s.action->cursor=6;s.action->menu_route=side?0:4;s.action->power=17;
  s.recovery=RecoveryContext{};s.control=ControlContext{};s.control->controlled_player=1;
  s.experience=ExperienceState{};s.scheduling=SchedulingContext{};s.scheduling->selected_ids[0]=side?1:12;
  s.area_ai_target=PhaseSessionState::AreaAiTarget{static_cast<std::uint8_t>(side+6u),78,0};
  s.shot_flight=ShotFlightContext{7,78,77,false};s.ball_trajectory=BallTrajectoryContext{(100u<<8)|17u,(132u<<8)|211u,256,0,0,1};
  s.saved_ball_flight_flag=1;s.area_defender_cursor=5;s.area_sequence_result=3;validate_phase_session(s);roundtrip(s);
  const auto waiting=advance_boundary_restart(s,{},*content).state;roundtrip(waiting);
  require(waiting.phase==FieldSessionPhase::restart_contact_wait && waiting.area_defender_cursor==0 && waiting.area_sequence_result==3,
   "Corner pass did not initialize its actual nonempty defender loop without clearing unrelated result");
  auto prepared=advance_boundary_restart(waiting,{},*content).state;roundtrip(prepared);
  require(prepared.phase==FieldSessionPhase::restart_contact_prepared && prepared.area_contact->defense_action==2 &&
   prepared.boundary_restart->saved_variant44e==0 && prepared.shot_flight->counter==77,
   "Corner pass borrowed keeper-release counter or failed actual ordinary interceptor preparation");
  BoundaryRestartObservation observed{};observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
  observed.random_values=std::array<std::uint8_t,2>{0,0};
  prepared=advance_boundary_restart(prepared,observed,*content).state;roundtrip(prepared);
  auto compared=advance_boundary_restart(prepared,observed,*content).state;roundtrip(compared);
  require(compared.area_sequence_result==0,"Synthetic corner pass comparison did not reach its explicit result0 case");
  auto result=advance_boundary_restart(compared,{},*content).state;roundtrip(result);
  auto finished=advance_boundary_restart(result,observed,*content).state;roundtrip(finished);
  require(finished.phase==FieldSessionPhase::restart_flight_arrival && !finished.current.field.selected_defenders &&
   finished.area_defender_cursor==1 && finished.current.clock.remaining==161 && finished.current.field.ball_owner==side+2u,
   "Corner pass contact repeated or skipped numeric XP/clock or changed owner before DE6C");
  const auto recipient=static_cast<std::uint8_t>(side+6u);auto& receiver=finished.current.field.motion[field_motion_index(recipient)];
  receiver.x=(102u<<8)|31u;receiver.y=(130u<<8)|29u;
  const auto received=advance_boundary_restart(finished,{},*content);roundtrip(received.state);
  require(received.state.phase==FieldSessionPhase::restart_area_entry && received.state.current.field.ball_owner==recipient &&
   received.state.current.field.ball_x==102 && received.state.current.field.ball_y==130 &&
   (received.state.ball_trajectory->x&255u)==17 && (received.state.ball_trajectory->y&255u)==211 &&
   received.state.area_defender_cursor==1 && received.state.area_sequence_result==0 && received.presentation.empty(),
   "Corner DE6C receipt missed current position/fractions or requested script28 before actual801E area dispatch");
 }
}
static void corner_missing_dependencies_reject_atomically() {
 const auto content=std::make_unique<ShotContent>(corner_content());
 const auto opening=corner_after_options(11,false,*content);
 BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{20,156};
 auto missing=std::make_unique<ShotContent>(*content);missing->boundary_restart.reset();
 opponent_area_shot_tests::rejects_unchanged(opening,[&]{advance_boundary_restart(opening,observed,*missing);});
 *missing=*content;missing->ai_area_choice.reset();
 opponent_area_shot_tests::rejects_unchanged(opening,[&]{advance_boundary_restart(opening,observed,*missing);});
 *missing=*content;missing->boundary_restart->corner_action_choices.fill(17);
 auto special=std::make_shared<AiKeeperContent>();special->special_options[4]={1,0};missing->ai_keeper_choice=special;
 (*missing->ai_field_choice->no_variant_zero_shot_options)[4]=0;
 opponent_area_shot_tests::rejects_unchanged(opening,[&]{advance_boundary_restart(opening,observed,*missing);});
 auto menu=corner_confirmation(0,*content);observed.buttons=std::array<std::uint8_t,2>{128,128};
 menu=advance_boundary_restart(menu,observed,*content).state;observed.buttons=std::array<std::uint8_t,2>{2,2};
 menu=advance_boundary_restart(menu,observed,*content).state;observed.buttons=std::array<std::uint8_t,2>{128,128};
 *missing=*content;missing->ai_field_choice.reset();
 opponent_area_shot_tests::rejects_unchanged(menu,[&]{advance_boundary_restart(menu,observed,*missing);});
 auto ready=corner_confirmation(11,*content);ready=advance_boundary_restart(ready,observed,*content).state;
 ready=advance_boundary_restart(ready,observed,*content).state;ready=advance_boundary_restart(ready,observed,*content).state;
 ready=advance_boundary_restart(ready,{},*content).state;
 observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
 opponent_area_shot_tests::rejects_unchanged(ready,[&]{advance_boundary_restart(ready,observed,*content);});
}
static PhaseSessionState field_foul_after_options(std::uint8_t side) {
 PhaseSessionState s{};s.phase=FieldSessionPhase::restart_options_pending;
 s.boundary_restart=BoundaryRestartContext{};s.boundary_restart->caller=BoundaryRestartCaller::field_foul;
 s.control=ControlContext{};s.control->controlled_player=1;s.action=ActionContext{};s.action->cursor=9;s.action->power=37;
 s.recovery=RecoveryContext{};s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
 auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+2u);
 f.ball_x=side?156:100;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);s.current.clock.remaining=180;
 for(auto& p:f.roster)p={4,0,400};for(auto& p:f.motion){p.x=(180u<<8)|17u;p.y=(124u<<8)|211u;}
 auto& carrier=f.motion[field_motion_index(f.ball_owner)];carrier.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);
 carrier.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u);
 f.motion[field_motion_index(6)].x=(100u<<8)|17u;f.motion[field_motion_index(6)].y=(132u<<8)|211u;
 s.area_ai_target=PhaseSessionState::AreaAiTarget{static_cast<std::uint8_t>(side+5u),77,0};
 s.area_defender_cursor=5;s.area_sequence_result=4;
 s=open_prepared_restart_options(s).state;s=poll_prepared_restart_options(s,128,0).state;
 s=advance_boundary_restart(s,{},{}).state;roundtrip(s);return s;
}
static void boundary_cleanup_clears_the_represented_keeper_y_low_alias() {
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto mode:{std::uint8_t{0},std::uint8_t{1}}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::boundary_restart;
  s.control=ControlContext{};s.control->controlled_player=1;s.action=ActionContext{};s.recovery=RecoveryContext{};
  s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
  s.current.field.side=side;s.current.field.ball_owner=static_cast<std::uint8_t>(side+1u);
  s.current.field.ball_x=40;s.current.field.ball_y=124;s.current.field.ball_cell=255;
  s.current.field.keepers[0]={19,60,91,3};s.current.field.keepers[1]={19,196,83,3};
  for(auto& p:s.current.field.roster)p={4,0,400};for(auto& p:s.current.field.motion)p.status=7;
  BoundaryRestartObservation observed{};observed.caller_mode=mode;
  const auto out=begin_boundary_restart(s,observed,{});roundtrip(out.state);
  for(unsigned k=0;k<2;++k)require(out.state.current.field.keepers[k].penalty==0 &&
   out.state.current.field.keepers[k].stun==0 && out.state.current.field.keepers[k].timer==19 &&
   out.state.current.field.keepers[k].penalty_duration==(k?196:60),
   "CF4F failed to clear represented keeper penalty/Y-low(+7) while preserving timer(+5)/X(+6)");
  for(const auto& p:out.state.current.field.motion)require(p.status==0,"CF4F did not clear all field record+10 statuses");
 }
}
static void plain_field_foul_uses_actual_pass_and_clock_without_preparation() {
 const auto content=corner_content();
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto s=field_foul_after_options(side);BoundaryRestartObservation observed{};
  observed.random_values=std::array<std::uint8_t,2>{1,156};
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  if(!side) {
   require(s.phase==FieldSessionPhase::restart_target_opening,"Plain home foul did not call the actualC648 pass target chooser");
   observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
   observed.buttons=std::array<std::uint8_t,2>{4,4};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
   observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  }
  require(s.phase==FieldSessionPhase::restart_foul_attack_pending && s.action->action==1 && s.recovery->attack_subtype==0 &&
   s.boundary_restart->recipient5fc==(side?14:6) && s.current.clock.remaining==180 && s.action->power==37,
   "Plain field foul did not retain power or use actual low-nibble/owner-skip recipient selection before script24");
  observed.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_clock_ready && s.current.clock.remaining==180,
   "Foul script24 acknowledgement repeated or consumed numeric time");
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_delivery_ready && s.current.clock.remaining==162 && s.current.clock.extra_time==4 &&
   s.current.field.elapsed==18 && s.action->power==37,"Plain field foul did not apply actual extra4/elapsed18 once");
  PassDistanceContent distance{};distance.values.fill(7);
  s=advance_boundary_restart(s,{},content,&distance).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_flight_setup && s.shot_flight->counter==255 && s.shot_flight->distance==7 &&
   s.action->auxiliary==0 && s.action->power==37 && s.saved_ball_flight_flag==1,
   "Foul pass did not execute fullDE52 auxiliary/counter setup or incorrectly borrowed corner77");
  MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
  observed.position=AreaShotFlightPosition{17,211,0x1234,0xfedc};
  s=begin_boundary_restart_flight(s,observed,geometry,velocity);roundtrip(s);
  require(s.shot_flight->counter==255 && s.current.clock.remaining==162 && s.action->power==37 &&
   s.area_defender_cursor==5 && s.area_sequence_result==4,"Foul E73E repeated time or cleared inactive616/result");
  for(const auto& p:s.current.field.roster)require(p.stamina==400,"Plain field foul invented an8F72 attacking energy debit");
 }
}
static void blocked_corner_outside_reenters_the_actual_boundary_caller() {
 auto content=std::make_unique<ShotContent>(corner_content());PhaseSessionState s{};s.phase=FieldSessionPhase::restart_ball_recovery;
 s.boundary_restart=BoundaryRestartContext{};s.boundary_restart->caller=BoundaryRestartCaller::corner;
 s.boundary_restart->cursor624=std::uint8_t{0};s.boundary_restart->raw626=std::uint8_t{19};s.boundary_restart->recipient5fc=std::uint8_t{17};
 auto& f=s.current.field;f.side=11;f.ball_owner=13;f.ball_x=49;f.ball_y=124;f.ball_cell=78;f.elapsed=2;
 for(auto& p:f.roster)p={4,0,400};for(auto& p:f.motion){p.x=(100u<<8)|17u;p.y=(132u<<8)|211u;p.status=6;}
 for(auto& k:f.keepers){k.penalty=91;k.stun=3;}
 s.current.clock.remaining=160;s.current.clock.extra_time=1;s.action=ActionContext{};s.action->action=1;s.action->cursor=6;s.action->power=17;
 s.recovery=RecoveryContext{};s.recovery->opposing_player=1;s.control=ControlContext{};s.control->controlled_player=1;
 s.scheduling=SchedulingContext{};s.experience=ExperienceState{};
 s.area_ai_target=PhaseSessionState::AreaAiTarget{17,78,0};s.shot_flight=ShotFlightContext{7,78,77,false};
 s.ball_trajectory=BallTrajectoryContext{(49u<<8)|55u,(124u<<8)|77u,256,0,0,1};s.saved_ball_flight_flag=1;
 s.area_contact=AreaContactContext{0,2,0,0,64,0,16,4,0,2,false};s.area_sequence_result=2;
 validate_phase_session(s);roundtrip(s);BoundaryRestartObservation observed{};
 observed.random_values=std::array<std::uint8_t,2>{0,129};
 const auto out=advance_boundary_restart(s,observed,*content);roundtrip(out.state);
 require(out.state.phase==FieldSessionPhase::restart_options_pending && out.boundary==BoundaryRestartKind::corner &&
  out.state.boundary_restart->caller==BoundaryRestartCaller::corner && out.state.current.field.side==11 &&
  out.state.current.field.ball_owner==13 && out.state.current.field.ball_x==41 && out.state.current.field.ball_y==124 &&
  out.state.current.field.ball_cell==78 && out.state.area_defender_cursor==0 && out.state.area_sequence_result==2 &&
  !out.state.area_contact && !out.state.boundary_restart->cursor624 && !out.state.boundary_restart->raw626 &&
  out.presentation.size()==1 && out.presentation[0].id==36 && out.state.current.clock.remaining==160 && out.state.current.field.elapsed==2,
  "Blocked outside pass did not execute actual8C8C A0 boundary dispatch while preserving inactive fields");
 require((out.state.ball_trajectory->x&255u)==55 && (out.state.ball_trajectory->y&255u)==77,
  "Blocked outside boundary restart changed independent ball fractions");
 auto runtime=std::make_unique<MatchRuntimeState>();runtime->session=s;runtime->mode=MatchTimingMode::original_backed;
 runtime->retained_defense_action=std::uint8_t{2};runtime->ball_fraction=MatchBallFraction{55,77};
 auto live=std::make_unique<MatchContent>();live->data=*content;live->boundary_restart_observation=observed;
 const auto resumed=step_match(*runtime,{MatchInputKind::tick,1},*live);
 require(!resumed.unsupported && resumed.state.session.phase==FieldSessionPhase::restart_options_pending &&
  resumed.state.retained_defense_action==2 && resumed.state.ball_fraction->x==55 && resumed.state.ball_fraction->y==77,
  "Blocked boundary runtime lost actual inactive043D/fractions or rejected the real caller");
}
static void regional_field_foul_uses_ordered_formation_and_real_style_scratch() {
 auto content=corner_content();content.boundary_foul_regions=BoundaryFoulRegionsContent{};
 content.boundary_foul_regions->cells[4]={192};content.restart_formations->cells[4][6]=221;
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto s=field_foul_after_options(side);auto& f=s.current.field;f.ball_x=side?76:180;f.ball_y=side?171:84;
  f.ball_cell=field_cell_at(f.ball_x,f.ball_y);auto& carrier=f.motion[field_motion_index(f.ball_owner)];
  carrier.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);carrier.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u);
  BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{20,157};
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.boundary_restart->foul_formation==4 && s.area_sequence_result==4 && s.current.field.ball_owner==(side?20:1) &&
   s.phase==(side?FieldSessionPhase::restart_formation_ready:FieldSessionPhase::restart_taker_poll),
   "Regional foul did not preserve actual ordered region/callstack provenance or used corner TEAM taker selection");
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  if(!side)s=advance_boundary_restart(s,observed,content).state;
  s=advance_boundary_restart(s,{},content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_formation_confirm && s.action->cursor==9 && s.area_sequence_result==4,
   "Regional formation used061E instead of actual0612 or normalized unrelated menu scratch");
  auto cancel=observed;cancel.buttons=std::array<std::uint8_t,2>{64,64};
  const auto reselect=advance_boundary_restart(s,cancel,content).state;roundtrip(reselect);
  require(reselect.phase==(side?FieldSessionPhase::restart_formation_ready:FieldSessionPhase::restart_taker_poll) &&
   reselect.boundary_restart->foul_formation==4,"Regional foul B did not reselect the taker on BOTH sides");
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  if(!side) {
   require(s.phase==FieldSessionPhase::restart_action_poll && s.action->menu_route==4,
    "Regional home foul did not enter the actual route4 action menu");
   observed.buttons=std::array<std::uint8_t,2>{2,2};s=advance_boundary_restart(s,observed,content).state;
   observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;
   observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};s=advance_boundary_restart(s,observed,content).state;
   observed.buttons=std::array<std::uint8_t,2>{2,2};s=advance_boundary_restart(s,observed,content).state;
   observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;
  } else {
   require(s.phase==FieldSessionPhase::restart_foul_style_poll && s.area_sequence_result==3,
    "Regional away foul omitted actual9470 style chooser or initialized the wrong612 value");
   observed.buttons=std::array<std::uint8_t,2>{4,4};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
   require(s.area_sequence_result==67,"Regional style did not toggle the actual612 bit64");
   observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;
  }
  roundtrip(s);require(s.phase==FieldSessionPhase::restart_attack_prepare && s.action->power==37,
   "Regional foul repeated8F72 or skipped the actual selector14 boundary");
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_foul_attack_pending && s.action->action==1 &&
   s.boundary_restart->recipient5fc==(side?13:6) && s.area_sequence_result==(side?0:5) &&
   s.boundary_restart->foul_formation==4 && s.action->power==37,
   "Regional selector14 lost carry0 recipient/style XOR or confused reused612 with its owning formation");
  observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};s=advance_boundary_restart(s,observed,content).state;
  s=advance_boundary_restart(s,observed,content).state;PassDistanceContent distance{};distance.values.fill(7);
  s=advance_boundary_restart(s,{},content,&distance).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_flight_setup && s.shot_flight->counter==255 && s.current.clock.remaining==162 &&
   s.current.clock.extra_time==4 && s.action->power==37,"Regional pass did not retain actual power or use fullDE52 after elapsed18/extra4");
  for(const auto& p:s.current.field.roster)require(p.stamina==400,"Regional pass invented an8F72 energy debit");
 }
}
static void loose_shot_entry_runs_8be5_without_repeating_9070_or_jitter() {
 const auto content=corner_content();
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto s=corner_after_options(side,false,content);s.phase=FieldSessionPhase::restart_shot_loose_entry;
  s.action->action=0;s.action->menu_route=side?0:4;s.action->cursor=side?6:224;
  auto& caller=*s.boundary_restart;caller.cursor624=std::uint8_t{0};caller.raw626=std::uint8_t{19};caller.recipient5fc=std::uint8_t{19};
  auto& f=s.current.field;f.ball_owner=side?20:2;f.ball_x=132;f.ball_y=124;f.ball_cell=125;
  f.elapsed=0;f.selected_defenders=0;s.scheduling->selected_ids.fill(0);
  for(auto& p:f.motion){p.x=(180u<<8)|17u;p.y=(124u<<8)|211u;p.status=0;}
  const auto recipient=static_cast<std::uint8_t>(side+6u);auto& winner=f.motion[field_motion_index(recipient)];
  winner.x=(132u<<8)|31u;winner.y=(124u<<8)|29u;
  s.recovery->opposing_player=static_cast<std::uint8_t>((side^11u)+1u);s.recovery->special_owner_flags=128;
  s.recovery->attack_subtype=0;s.recovery->ball_variant=0;s.recovery->x_jitter_control=91;
  s.area_defender_cursor=5;s.area_sequence_result=3;s.saved_ball_flight_flag=0;
  s.area_ai_target=PhaseSessionState::AreaAiTarget{19,125,0};s.shot_flight=ShotFlightContext{7,125,102,true};
  s.ball_trajectory=BallTrajectoryContext{(132u<<8)|55u,(124u<<8)|77u,0x1234,0xfedc,91,0};roundtrip(s);
  BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{1,131};
  const auto next=advance_boundary_restart(s,observed,content).state;roundtrip(next);
  require(next.phase==FieldSessionPhase::restart_area_entry && next.current.field.ball_owner==recipient &&
   next.current.field.side==side && next.current.field.ball_x==132 && next.current.field.ball_y==124 &&
   next.recovery->x_jitter_control==91 && next.ball_trajectory->direction==91 &&
   next.recovery->special_owner_flags==128 && next.current.field.roster[20].stamina==400,
   "Actual801B/8BE5 recovery repeated9070 owner20 cleanup or loose-ball jitter");
  require(next.recovery->ball_variant==2 && next.current.field.random_first==1 && !next.current.field.elapsed &&
   next.area_defender_cursor==5 && next.area_sequence_result==3 && next.area_ai_target->recipient==19 &&
   (next.ball_trajectory->x&255u)==55 && (next.ball_trajectory->y&255u)==77 &&
   (next.current.field.motion[field_motion_index(recipient)].x&255u)==31 &&
   (next.current.field.motion[field_motion_index(recipient)].y&255u)==29,
   "8BE5 recovery invented C606 elapsed/random changes or reset inactive target/history/fractions");
 }
}
static PhaseSessionState free_corner_arrival(const ShotContent& content,std::uint8_t distance) {
  auto s=corner_after_options(0,false,content);s.phase=FieldSessionPhase::restart_flight_arrival;
  auto& caller=*s.boundary_restart;caller.cursor624=std::uint8_t{78};caller.raw626=std::uint8_t{19};caller.recipient5fc=std::uint8_t{255};
  caller.target_candidates=BoundaryRestartTargetCandidates{0,{7,8,9,10},15};
  s.action->action=1;s.action->menu_route=4;s.action->cursor=224;s.action->power=37;
  auto& f=s.current.field;f.ball_owner=2;f.ball_x=100;f.ball_y=132;f.ball_cell=78;f.elapsed=0;f.selected_defenders=0;
  s.scheduling->selected_ids.fill(0);f.roster[2].stamina=380;
  for(auto& p:f.motion){p.x=(180u<<8)|17u;p.y=(124u<<8)|211u;p.status=0;}
  s.area_defender_cursor=5;s.area_sequence_result=3;s.area_special_cursor=0;
  s.area_ai_target=PhaseSessionState::AreaAiTarget{255,78,0};s.shot_flight=ShotFlightContext{distance,78,77,false};
  s.saved_ball_flight_flag=1;s.recovery->x_jitter_control=91;
  s.ball_trajectory=BallTrajectoryContext{(100u<<8)|55u,(132u<<8)|77u,0x1234,0xfedc,91,1};return s;
}
static void free_restart_winner_reaches_area_gate_before_possession_presentation() {
 auto content=corner_content();content.pass_race=std::make_shared<ClearanceRaceContent>();
 content.movement->profiles.speeds.resize(1);content.movement->geometry.direction_thresholds.fill(65535);
 for(const auto distance:{std::uint8_t{0},std::uint8_t{9}})for(const bool opposing_wins:{false,true}) {
  auto s=free_corner_arrival(content,distance);auto& f=s.current.field;
  auto& home=f.motion[field_motion_index(6)];home.x=((opposing_wins?108u:100u)<<8)|31u;home.y=(132u<<8)|29u;
  auto& away=f.motion[field_motion_index(12)];away.x=(100u<<8)|41u;away.y=(132u<<8)|43u;roundtrip(s);
  const auto out=advance_boundary_restart(s,{},content);const auto& next=out.state;roundtrip(next);
  require(next.phase==FieldSessionPhase::restart_area_entry && out.presentation.empty() && next.clearance_race &&
   out.side_music_requested==opposing_wins &&
   next.clearance_race->remaining==distance && next.clearance_race->active_candidate==6 && next.clearance_race->opposing_candidate==12 &&
   next.current.field.ball_owner==(opposing_wins?12:6) && next.current.field.side==(opposing_wins?11:0),
   "Free restart winner requested28/62 before actualDF1C area gate or used wrong chaser priority");
  require(next.boundary_restart->target_candidates->count==distance &&
   next.boundary_restart->target_candidates->ids==std::array<std::uint8_t,4>{6,12,9,10} &&
   next.boundary_restart->target_candidates->known_mask==15 && next.boundary_restart->recipient5fc==255 &&
   next.area_ai_target->recipient==255 && next.area_defender_cursor==5 && next.area_sequence_result==3,
   "Race countdown was clipped to4, inactive433/434 were lost, or physical target/history changed");
  const auto& owner=next.current.field.motion[field_motion_index(next.current.field.ball_owner)];
  require(next.current.clock.remaining==s.current.clock.remaining && next.current.field.elapsed==1 &&
   next.current.field.roster[2].stamina==380 && (owner.x&255u)==(opposing_wins?41u:31u) &&
   (owner.y&255u)==(opposing_wins?43u:29u),"Free race invented clock/energy or lost winner placement fractions");
 }
}
static void field_foul_target_picker_exposes_its_actual_candidates() {
 const auto content=std::make_unique<ShotContent>(corner_content());auto s=field_foul_after_options(0);BoundaryRestartObservation observed{};
 observed.random_values=std::array<std::uint8_t,2>{1,0};s=advance_boundary_restart(s,observed,*content).state;
 observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};s=advance_boundary_restart(s,observed,*content).state;
 for(const auto id:{std::uint8_t{3},std::uint8_t{4},std::uint8_t{5},std::uint8_t{6}}){auto& p=s.current.field.motion[field_motion_index(id)];p.x=100u<<8;p.y=132u<<8;}
 observed.presentation.reset();observed.buttons=std::array<std::uint8_t,2>{4,4};s=advance_boundary_restart(s,observed,*content).state;
 observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
 require(s.phase==FieldSessionPhase::restart_target_choice && s.boundary_restart->target_candidates->count==4,
  "Synthetic field-foul input did not reach its genuine multi-recipient chooser");
 auto match=std::make_unique<MatchRuntimeState>();match->session=s;const auto view=match_teammate_target_view(*match);
 require(view && view->count==4 && view->index==0 && view->ids==std::array<std::uint8_t,4>{3,4,5,6},
  "Field-foul target chooser did not expose its actual D852 candidate list to the UI");
}
static void free_restart_timeout_acknowledges_52_before_unjittered_recovery() {
 auto content=corner_content();content.pass_race=std::make_shared<ClearanceRaceContent>();
 content.movement->profiles.speeds.resize(1);content.movement->geometry.direction_thresholds.fill(65535);
 auto initial=free_corner_arrival(content,3);initial.recovery->special_owner_flags=128;roundtrip(initial);
 auto out=advance_boundary_restart(initial,{},content);auto s=out.state;roundtrip(s);
 require(s.phase==FieldSessionPhase::restart_free_timeout_pending && out.presentation.size()==1 && out.presentation[0].id==52 &&
  !out.side_music_requested && s.clearance_race && !s.clearance_race->remaining &&
  s.clearance_race->active_candidate==1 && s.clearance_race->opposing_candidate==12 && s.current.field.elapsed==1,
  "Free timeout did not wait at actualDED4/script52 with real countdown and chasers");
 BoundaryRestartObservation observed{};observed.presentation=BoundaryRestartPresentation{0,23,std::uint8_t{1}};
 observed.random_values=std::array<std::uint8_t,2>{1,131};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
 require(s.phase==FieldSessionPhase::restart_free_recovery_entry && s.current.field.ball_owner==2 &&
  s.current.field.elapsed==1 && s.current.field.ball_x==100 && s.current.field.ball_y==132 && s.clearance_race,
  "Script52 ACK ran8BE5 before its actual801B boundary");
 observed.presentation.reset();s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
 require(s.phase==FieldSessionPhase::restart_area_entry && !s.clearance_race && s.current.field.ball_owner==1 &&
  s.current.field.side==0 && !s.current.field.elapsed && s.current.field.random_first==0 &&
  s.current.field.ball_x==100 && s.current.field.ball_y==132 && s.recovery->x_jitter_control==91 &&
  s.ball_trajectory->direction==91 && s.recovery->special_owner_flags==128,
  "Timeout8BE5 repeated9070/jitter, skipped C606 or retained consumed logical race intent");
 require(s.boundary_restart->target_candidates->count==0 &&
  s.boundary_restart->target_candidates->ids==std::array<std::uint8_t,4>{1,12,9,10} &&
  s.boundary_restart->target_candidates->known_mask==15 && s.boundary_restart->recipient5fc==255 &&
  s.area_defender_cursor==5 && s.area_sequence_result==3 && s.recovery->ball_variant==1 &&
  s.current.clock.remaining==initial.current.clock.remaining && s.current.field.roster[2].stamina==380,
  "Timeout retirement lost actual430..434, inactive target/history or invented clock/energy");
}
static void regional_wall_duel_preserves_count_and_uses_actual_counter_zero() {
 auto content=corner_content();content.boundary_foul_wall=BoundaryFoulWallContent{{1,128},{255,0,0,0}};
 content.defense.skill_selectors[0]={1,1,1};content.defense.moves[0]={{0,0,255,3}};
 content.defense.strength_curve.fill(64);
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto style:{std::uint8_t{0},std::uint8_t{1}}) {
  auto s=field_foul_after_options(side);s.phase=FieldSessionPhase::restart_delivery_ready;
  auto& caller=*s.boundary_restart;caller.foul_formation=std::uint8_t{4};caller.raw626=std::uint8_t{19};caller.recipient5fc=std::uint8_t{19};
  s.area_sequence_result=style;s.action->action=0;s.action->menu_route=side?0:4;s.action->auxiliary=91;
  auto& f=s.current.field;f.ball_owner=side?20:2;f.ball_x=side?76:180;f.ball_y=124;
  f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.elapsed=18;s.current.clock.remaining=162;s.current.clock.extra_time=4;
  f.selected_defenders=2;const auto opposing=static_cast<std::uint8_t>(side^11u),wall=static_cast<std::uint8_t>(opposing+3u);
  s.scheduling->selected_ids={static_cast<std::uint8_t>(opposing+1u),static_cast<std::uint8_t>(opposing+2u),0,0,0};
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions[1]=5;
  f.roster[f.ball_owner].level=4;f.roster[wall].level=5;
  s.area_contact=AreaContactContext{0,0,0,0,32,0,0,0,0,4,false};
  s.shot_flight=ShotFlightContext{7,78,255,false};s.saved_ball_flight_flag=1;
  s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|55u),(124u<<8)|77u,0x1234,0xfedc,0,1};
  roundtrip(s);BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{20,156};
  auto prepared=advance_boundary_restart(s,observed,content);s=prepared.state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_wall_result_pending && prepared.presentation.size()==1 &&
   prepared.presentation[0].id==20 && s.current.field.selected_defenders==2 && s.scheduling->selected_ids[0]==wall &&
   s.scheduling->selected_ids[1]==opposing+2u && s.recovery->opposing_player==wall && s.area_contact->defense_action==0 &&
   s.area_sequence_result==(style?0:1) && s.action->power==54 && s.action->auxiliary==91 && s.shot_flight->counter==255,
   "Regional wall omitted actual duel20, changed old600count, lost601wall write or applied result1 loss");
  require(s.current.field.roster[f.ball_owner].stamina==(side?400:320) && s.current.field.roster[wall].stamina==400 &&
   s.current.field.roster[f.ball_owner].level==4 && s.current.field.roster[wall].level==5 && !s.experience->totals[0],
   "Wall preparation did not restore temporary levels or invented XP/defender energy before20");
  observed.presentation=BoundaryRestartPresentation{0,23,std::uint8_t{1}};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_wall_result_ready && s.current.field.elapsed==2 &&
   s.shot_flight->counter==0 && s.action->auxiliary==91 && s.current.clock.remaining==162,
   "Wall post20 cleared628 instead ofactual61A, addedelapsed2, or clocked early");
  prepared=advance_boundary_restart(s,observed,content);s=prepared.state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_flight_setup && prepared.presentation.empty() &&
   s.shot_flight->counter==0 && s.shot_flight->distance==9 && !s.saved_ball_flight_flag && s.action->power==54 &&
   s.action->auxiliary==91 && s.current.field.elapsed==2 && s.current.clock.remaining==162,
   "Wall0/1 did not use actualDD02 counter0/no37/noextra clock while preserving fullpower1");
  MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
  observed.position=AreaShotFlightPosition{55,77,0x1234,0xfedc};
  s=begin_boundary_restart_flight(s,observed,geometry,velocity);roundtrip(s);
  require(!s.current.field.selected_defenders && !s.current.field.elapsed && s.shot_flight->counter==0 &&
   s.current.clock.remaining==162 && s.action->power==54,
   "Wall E73E borrowed corner102, retainedoldprefix, or changedtime/power");
 }
}
static void wall_terminal_results_keep_their_own_recovery_and_capture_rules() {
 auto content=std::make_unique<ShotContent>(corner_content());content->contact->field_elapsed[0]=2;
 content->movement->profiles.speeds.resize(1);content->movement->geometry.direction_thresholds.fill(65535);
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto result:{std::uint8_t{2},std::uint8_t{3}})
 for(unsigned clock_case=0;clock_case<(result==3?3u:1u);++clock_case) {
  auto s=field_foul_after_options(side);s.phase=FieldSessionPhase::restart_wall_result_ready;
  auto& caller=*s.boundary_restart;caller.foul_formation=std::uint8_t{4};caller.raw626=std::uint8_t{19};caller.recipient5fc=std::uint8_t{19};
  const auto opposing=static_cast<std::uint8_t>(side^11u),wall=static_cast<std::uint8_t>(opposing+3u);
  s.action->action=0;s.action->power=54;s.action->menu_route=side?0:4;s.action->auxiliary=91;
  s.recovery->opposing_player=wall;s.recovery->attack_subtype=0;s.recovery->ball_variant=0;
  auto& f=s.current.field;f.ball_owner=side?20:2;f.ball_x=side?76:180;f.ball_y=124;
  f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.elapsed=2;f.selected_defenders=2;
  const auto actor=f.ball_owner;s.scheduling->selected_ids={wall,static_cast<std::uint8_t>(opposing+2u),0,0,0};
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions[1]=5;
  s.area_sequence_result=result;s.area_contact=AreaContactContext{5,0,0,0,64,1023,32,8,0,result,false};
  s.shot_flight=ShotFlightContext{7,78,0,false};s.saved_ball_flight_flag=1;
  s.current.clock.remaining=clock_case==1?2:clock_case==2?0:162;s.current.clock.extra_time=clock_case==2?1:4;
  s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|55u),(124u<<8)|77u,0x1234,0xfedc,0,1};
  roundtrip(s);BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{20,156};
  const auto out=advance_boundary_restart(s,observed,*content);const auto& next=out.state;roundtrip(next);
  if(clock_case) {
   require(next.phase==(clock_case==1?FieldSessionPhase::restart_wall_capture_added_time:FieldSessionPhase::period_end) &&
    next.current.field.side==side && next.current.field.ball_owner==actor && next.current.field.elapsed==4 &&
    next.current.clock.remaining==0 && next.current.clock.extra_time==(clock_case==1?4:1) &&
    next.experience->totals[0]==32 && next.current.field.selected_defenders==2,
    "Wall capture clock moved ownership/field too early or lost actual D214/period oldowner/elapsed4");
   if(clock_case==1) {
    require(out.presentation.size()==1 && out.presentation[0].id==67,"Wall capture omitted its actual added-time presentation");
    observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};const auto resumed=advance_boundary_restart(next,observed,*content).state;roundtrip(resumed);
    require(resumed.phase==FieldSessionPhase::restart_intercepted_control && resumed.current.field.ball_owner==wall &&
     resumed.current.field.side==opposing && !resumed.current.field.elapsed && resumed.experience->totals[0]==32 &&
     resumed.current.clock.extra_time==4,"Wall capture67ACK repeated XP/clock or skipped transfer/C606");
    auto active=s;active.current.clock.script_flags=192;active.current.clock.ball_mode=128;
    active.control->travel_accumulator=17;active.control->display_parameter=9;active.control->motion_requested=5;
    active.experience->totals[10]=0x005au;
    auto pending_active=advance_boundary_restart(active,observed,*content).state;roundtrip(pending_active);
    require(pending_active.phase==FieldSessionPhase::restart_wall_capture_added_time && pending_active.current.clock.script_flags==128 &&
     !pending_active.current.clock.ball_mode,"Wall capture added-time failed 192->128 bit6 clear");
    opponent_area_shot_tests::rejects_unchanged(pending_active,[&]{advance_boundary_restart(pending_active,observed,*content);});
    pending_active.lifecycle=ClassicMatchLifecycleContext{};pending_active.lifecycle->period27=std::uint8_t{0};
    pending_active.lifecycle->opening44f=std::uint8_t{0};pending_active.lifecycle->opponent2b=std::uint8_t{3};
    const auto ack_active=advance_boundary_restart(pending_active,observed,*content);roundtrip(ack_active.state);
    require(ack_active.state.phase==FieldSessionPhase::restart_intercepted_control &&
     ack_active.state.current.field.ball_owner==wall && ack_active.state.current.field.side==opposing,
     "Wall capture added-time did not finish interception under active 0615 bit128");
    verify_e233_active_control(ack_active,side,0x005au);
   }
   continue;
  }
  require(next.phase==(result==2?FieldSessionPhase::restart_area_entry:FieldSessionPhase::restart_intercepted_control) &&
   next.current.field.side==opposing && next.current.field.ball_owner==(result==2?opposing+2u:wall) &&
   next.current.field.selected_defenders==2 && next.scheduling->selected_ids[0]==wall &&
   next.scheduling->selected_ids[1]==opposing+2u && next.human_defense_choices->actions[1]==5 &&
   next.action->power==54 && next.area_sequence_result==result && next.area_defender_cursor==5,
   "Wall2/3 borrowed goal/flight prefixclear, powerloss, area dispatch or history resets");
  require(next.experience->totals[0]==(result==3?32:0) && next.current.clock.remaining==(result==3?160:162) &&
   !next.current.field.elapsed && (result!=3 || next.current.field.motion[field_motion_index(actor)].status==5),
   "Wall capture lost fieldXP/CLCstatus/2tickclock or recovery invented terminal clock/XP");
  for(const auto& p:next.current.field.roster)require(p.stamina==400,"Wall terminal handling repeated actor energy or debited defender");
 }
}
static void ordinary_restart_shot_uses_the_actual_variant_zero_option_filter() {
 auto content=std::make_unique<ShotContent>(corner_content());content->boundary_restart->corner_action_choices.fill(17);
 auto pointers=std::make_shared<AiKeeperContent>();pointers->special_options[4]={1,2};content->ai_keeper_choice=pointers;
 auto opening=corner_after_options(11,false,*content);BoundaryRestartObservation observed{};
 observed.random_values=std::array<std::uint8_t,2>{20,156};
 const auto ordinary=advance_boundary_restart(opening,observed,*content).state;roundtrip(ordinary);
 require(ordinary.phase==FieldSessionPhase::restart_formation_ready && ordinary.action->action==0,
  "Restart shot rejected nonempty raw options despite positively empty actual variant0 filter");
 auto missing=std::make_unique<ShotContent>(*content);missing->ai_field_choice->no_variant_zero_shot_options.reset();
 opponent_area_shot_tests::rejects_unchanged(opening,[&]{advance_boundary_restart(opening,observed,*missing);});
 auto applicable=std::make_unique<ShotContent>(*content);(*applicable->ai_field_choice->no_variant_zero_shot_options)[4]=0;
 opponent_area_shot_tests::rejects_unchanged(opening,[&]{advance_boundary_restart(opening,observed,*applicable);});
}
static void corner_shot_contacts_use_flag_zero_then_the_actual_keeper_dispatch() {
 auto content=corner_content();content.flight=FlightContactContent{};
 content.flight->defense_actions={0,2};content.flight->variation={{{1,128},{1,0}}};
 content.defense.skill_selectors[0]={1,1,1};content.defense.moves[0]={{0,0,255,3}};
 content.defense.strength_curve.fill(64);content.contact->field_elapsed[0]=2;
 content.contact->field_elapsed[1]=1;content.contact->defender_status[0]=6;
 content.movement->profiles.speeds.resize(1);content.movement->geometry.direction_thresholds.fill(65535);
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto code:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{2},std::uint8_t{3}}) {
  content.flight->thresholds[0].fill(0);for(unsigned i=0;i<code;++i)content.flight->thresholds[0][i]=255;
  PhaseSessionState s{};s.phase=FieldSessionPhase::restart_flight_arrival;s.boundary_restart=BoundaryRestartContext{};
  auto& caller=*s.boundary_restart;caller.caller=BoundaryRestartCaller::corner;caller.cursor624=std::uint8_t{0};caller.raw626=std::uint8_t{19};
  caller.recipient5fc=std::uint8_t{19};auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+2u);
  f.ball_x=100;f.ball_y=132;f.ball_cell=78;f.selected_defenders=1;
  for(auto& p:f.roster)p={4,0,400};for(auto& p:f.motion){p.x=(100u<<8)|17u;p.y=(132u<<8)|211u;}
  s.current.clock.remaining=162;s.current.clock.extra_time=1;s.action=ActionContext{};s.action->power=17;
  s.action->cursor=6;s.action->menu_route=side?0:4;s.recovery=RecoveryContext{};
  s.control=ControlContext{};s.control->controlled_player=1;s.experience=ExperienceState{};s.scheduling=SchedulingContext{};
  s.scheduling->selected_ids[0]=side?1:12;s.area_ai_target=PhaseSessionState::AreaAiTarget{19,78,0};
  s.shot_flight=ShotFlightContext{7,78,102,false};s.ball_trajectory=BallTrajectoryContext{(100u<<8)|17u,(132u<<8)|211u,256,0,0,0};
  s.area_defender_cursor=5;s.area_sequence_result=3;roundtrip(s);
  s=advance_boundary_restart(s,{},content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_contact_wait && !s.area_defender_cursor,
   "Corner shot bypassed its real flight prefix before DD11");
  s=advance_boundary_restart(s,{},content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_contact_prepared && s.area_contact->defense_action==0 &&
   s.area_contact->cost==1023 && s.boundary_restart->saved_variant44e==0,
   "Corner shot did not execute actual888B slot0 / defense0 stat preparation");
  BoundaryRestartObservation observed{};observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};
  observed.random_values=std::array<std::uint8_t,2>{0,0};
  s=advance_boundary_restart(s,observed,content).state;
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.area_sequence_result==code,"Corner shot used pass rules instead of owning flag0 comparison content");
  s=advance_boundary_restart(s,{},content).state;
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==(code<2?FieldSessionPhase::restart_flight_arrival:code==2?
   FieldSessionPhase::restart_ball_recovery:FieldSessionPhase::restart_intercepted_control),
   "Corner shot result did not dispatch the actual shared flight handler");
  for(const auto& p:s.current.field.roster)require(p.stamina==400,"Corner numeric shot contact invented an energy debit");
  if(code<2) {
   require(!s.current.field.selected_defenders && s.area_defender_cursor==1 && s.action->power==(code?9:17),
    "Corner shot lost completion prefix/cursor or original result1 power loss");
   for(const bool loose:{false,true})for(const bool stunned:{false,true}) {
    auto ready=s;ready.shot_flight->loose_ball=loose;ready.current.field.keepers[side?0:1].stun=stunned?3:0;
    const auto dispatch=advance_boundary_restart(ready,{},content);const auto& dispatched=dispatch.state;roundtrip(dispatched);
    require(dispatched.phase==(loose?FieldSessionPhase::restart_shot_loose_pending:stunned?
     FieldSessionPhase::restart_shot_stunned_keeper_entry:FieldSessionPhase::restart_shot_keeper_entry),
     "DD11 did not prioritize saved approach carry then current opposing keeper stun");
    if(loose) {
     require(dispatch.presentation.size()==1 && dispatch.presentation[0].id==45,
      "DD11 loose branch skipped its actual script45 before801B");
     auto pending=dispatched;pending.control->facing=64;
     const auto acknowledged=advance_boundary_restart(pending,observed,content).state;roundtrip(acknowledged);
     require(acknowledged.phase==FieldSessionPhase::restart_shot_loose_entry && acknowledged.control->facing==0 &&
      acknowledged.current.field.ball_x==pending.current.field.ball_x && acknowledged.current.clock.remaining==pending.current.clock.remaining,
      "Actual45ACK ran8BE5 recovery or clock before801B");
    }
   }
  }
 }
}
static void goal_foul_recovery_retains_real_prefix_and_rewards_actual_stale_id() {
 auto content=corner_content();content.experience->player_mappings[5]=1;content.experience->player_mappings[6]=2;
 content.experience->reward_factors[3]=128;
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto result:{std::uint8_t{1},std::uint8_t{2}}) {
  auto s=field_foul_after_options(side);s.phase=FieldSessionPhase::restart_foul_result_ready;
  auto& caller=*s.boundary_restart;caller.caller=BoundaryRestartCaller::goal_foul;caller.foul_formation=std::uint8_t{5};
  caller.retained_distance62b=std::uint8_t{7};s.keeper_menu_action=std::uint8_t{9};s.action->menu_route=5;s.action->action=9;
  s.action->cursor=224;s.recovery->attack_subtype=0;s.recovery->ball_variant=0;
  auto& f=s.current.field;const auto opposing=static_cast<std::uint8_t>(side^11u),stale=static_cast<std::uint8_t>(opposing+1u);
  s.recovery->opposing_player=stale;f.roster[stale].type=5;f.roster[opposing].type=6;
  f.keepers[side?0:1]={3,60,0,0};f.ball_x=100;f.ball_y=124;f.ball_cell=77;f.elapsed=0;
  f.selected_defenders=2;s.scheduling->selected_ids={stale,static_cast<std::uint8_t>(opposing+2u),0,0,0};
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions[1]=5;
  s.area_defender_cursor=1;s.area_sequence_result=result;
  s.area_contact=AreaContactContext{5,9,0,0,64,40,32,0,static_cast<std::uint8_t>(result==1?80:255),result,false};
  for(auto& p:f.motion){p.x=(180u<<8)|17u;p.y=(124u<<8)|211u;}
  const auto nearest=static_cast<std::uint8_t>(opposing+3u);auto& winner=f.motion[field_motion_index(nearest)];
  winner.x=static_cast<std::uint16_t>((unsigned(side?81:177)<<8)|31u);winner.y=(136u<<8)|29u;
  s.ball_trajectory=BallTrajectoryContext{(100u<<8)|55u,(124u<<8)|77u,0x1234,0xfedc,91,0};
  s.recovery->x_jitter_control=91;roundtrip(s);BoundaryRestartObservation observed{};
  observed.random_values=std::array<std::uint8_t,2>{1,0};
  if(result==1) {
   auto missing=s;missing.human_defense_choices.reset();
   opponent_area_shot_tests::rejects_unchanged(missing,[&]{advance_boundary_restart(missing,observed,content);});
   auto outside=s;outside.current.field.ball_x=50;outside.ball_trajectory->x=(50u<<8)|55u;
   auto jitter=observed;jitter.random_values=std::array<std::uint8_t,2>{1,131};
   const auto reentered=advance_boundary_restart(outside,jitter,content).state;roundtrip(reentered);
   require(reentered.phase==FieldSessionPhase::restart_options_pending && reentered.current.field.side==side &&
    reentered.current.field.ball_x==(side?26:52) && reentered.action->action==9 &&
    reentered.boundary_restart->caller==(side?BoundaryRestartCaller::corner:BoundaryRestartCaller::goal_kick),
    "Goal recovery outside did not use actual8CA4 A0 with retained attack9");
  }
  const auto recovered=advance_boundary_restart(s,observed,content).state;roundtrip(recovered);
  const auto recipient=static_cast<std::uint8_t>(result==1?opposing+2u:nearest);
  require(recovered.phase==FieldSessionPhase::restart_area_entry && recovered.current.field.side==opposing &&
   recovered.current.field.ball_owner==recipient && recovered.current.field.selected_defenders==(result==1?2:0) &&
   recovered.action->action==9 && recovered.keeper_menu_action==9 && recovered.area_defender_cursor==1 &&
   recovered.area_sequence_result==result && recovered.human_defense_choices->actions[1]==5,
   "Goal recovery cleared real action5 prefix or lost inactive physical7..9/cursor/result history");
  const auto& owner=recovered.current.field.motion[field_motion_index(recipient)];
  require((owner.x>>8)==recovered.current.field.ball_x && (owner.y>>8)==recovered.current.field.ball_y &&
   (owner.x&255u)==(result==1?17u:31u) && (owner.y&255u)==(result==1?211u:29u) &&
   (recovered.ball_trajectory->x&255u)==55 && (recovered.ball_trajectory->y&255u)==77 &&
   recovered.ball_trajectory->vx==0x1234 && recovered.current.field.ball_cell==77,
   "Goal recovery lost actual jitter/owner placement fractions, retained velocity or stale ball cell");
  require(recovered.experience->totals[1]==(result==2?32:0) && !recovered.experience->totals[2],
   "Goal result2 XP rewarded current keeper instead of actual stale0442");
  const auto& keeper=recovered.current.field.keepers[side?0:1];
  require(keeper.timer==(result==2?10:3) && keeper.penalty==(result==2?79:0) &&
   keeper.penalty_duration==(result==2?4:60),"Goal result2 lost actual opposing keeper86D3/86BD state or modified result1");
 }
}
static void goal_foul_uses_real_roles_preparation_and_zero_elapsed_clock() {
 auto content=corner_content();content.goal_foul=GoalFoulContent{};content.goal_foul_menu=GoalFoulMenuContent{17,23};
 auto& rules=*content.goal_foul;
 rules.opponent_thresholds={{{200,100,0},{180,80,0}}};
 rules.attack_skill_selectors={{{1,255,255},{1,255,255},{1,255,255}}};
 rules.attack_moves={{{0,0,20,0},{0,0,20,0},{0,0,20,0}}};
 rules.keeper_skill_selectors={23,23,23};rules.keeper_moves={{{0,0,40,0},{0,0,40,0},{0,0,40,0}}};
 rules.comparison_variation={1,128};content.action_menu->directions[5]={9,7,255,8};
 content.goalkeepers.ordinary.fill(0);content.goalkeepers.skills.resize(1);content.goalkeepers.skills[0].fill(16);
 content.restart_formations->cells[5][3]=221;
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  auto s=field_foul_after_options(side);s.boundary_restart->caller=BoundaryRestartCaller::goal_foul;
  s.boundary_restart->retained_distance62b=std::uint8_t{7};s.recovery->opposing_player=static_cast<std::uint8_t>(side?3:17);
  s.action->power=37;s.current.field.keepers[side?0:1]={19,60,3,0};
  s.area_contact=AreaContactContext{5,2,0,0,9,0,0,0,0,4,false};
  s.action->cursor=9;BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{100,0};
  auto next=advance_boundary_restart(s,observed,content);s=next.state;roundtrip(s);
  require(s.boundary_restart->foul_formation==5 && s.current.field.ball_owner==(side?20:1) &&
   s.phase==(side?FieldSessionPhase::restart_formation_ready:FieldSessionPhase::restart_taker_poll),
   "Goal foul did not use actual94D7 home taker / away slot20");
  if(!side){observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;}
  next=advance_boundary_restart(s,observed,content);s=next.state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_foul_formation_pending && next.presentation.size()==1 &&
   next.presentation[0].id==32 && s.area_contact->result==4,
   "Goal foul omitted actual script32 or prematurely replaced its inactive old contact");
  observed.presentation=BoundaryRestartPresentation{0,0,std::uint8_t{1}};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_goal_foul_choice && s.action->menu_route==5 && s.action->cursor==0 &&
   s.recovery->attack_subtype==0 && s.recovery->ball_variant==0 && s.area_contact->result==4 &&
   s.boundary_restart->raw626==std::nullopt,
   "Goal foul invented9C0F target scratch or missed actual9509 clears/route5");
  const auto old_opponent=s.recovery->opposing_player,old_cursor=s.area_defender_cursor,old_result=s.area_sequence_result;
  observed.buttons=std::array<std::uint8_t,2>{4,4};s=advance_boundary_restart(s,observed,content).state;
  require(s.phase==FieldSessionPhase::restart_goal_foul_choice && !s.action->cursor,
   "Goal route5 accepted its invalid direction4");
  observed.buttons=std::array<std::uint8_t,2>{1,1};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require((side?s.keeper_menu_action.value_or(0):s.action->action)==9 && (s.action->cursor&128u),
   "Goal route5 confused human attacker043B with human keeper043D");
  observed.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_goal_foul_keeper_prepared && s.action->action==(side?8:9) &&
   s.keeper_menu_action==(side?9:8) && s.area_contact->result==255 && s.area_contact->defense_action==s.keeper_menu_action &&
   s.area_contact->cost==40 && s.area_contact->defender_power==64 &&
   s.recovery->opposing_player==old_opponent && s.area_defender_cursor==old_cursor && s.area_sequence_result==old_result,
   "Goal numeric preparation lost roles, old0442/prefix scratch, or actual keeper cost without debit");
  require(s.current.field.roster[s.current.field.ball_owner].stamina==(side?400:380) &&
   s.current.field.roster[side?0:11].stamina==400,
   "Goal-foul8F72 energy was repeated or charged to the keeper");
  const auto expected=compare_goal_foul({s.action->power,s.area_contact->defender_power,side,s.action->action,
   *s.keeper_menu_action,100,0,19,3,7},rules);
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_goal_foul_compared && s.area_sequence_result==expected.result &&
   s.area_contact->result==expected.result && s.area_contact->score==expected.score &&
   s.area_contact->strength==expected.strength && s.boundary_restart->retained_distance62b==7,
   "Goal comparison lost current keeper bonus/retained62B or owning0..2 result");
  next=advance_boundary_restart(s,{},content);s=next.state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_foul_attack_pending && next.presentation.size()==1 &&
   next.presentation[0].id==33,"Goal comparison did not wait at actual script33 before its clock");
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  const auto before=s.current.clock.remaining;const auto timer=s.current.field.keepers[side?0:1].timer;
  s=advance_boundary_restart(s,observed,content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_delivery_ready && s.current.clock.remaining==before &&
   s.current.clock.extra_time==5 && s.current.field.elapsed==0 && s.current.field.keepers[side?0:1].timer==timer,
   "Goal foul used ordinary elapsed18/fullDE52 instead of actual extra5/elapsed0");
  s=advance_boundary_restart(s,{},content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_foul_result_ready && s.area_defender_cursor==1 &&
   s.area_sequence_result==expected.result && !s.shot_flight && s.keeper_menu_action==(side?9:8),
   "Goal foul did not retain its true result/actions at94F8 before owning result tail");
 }
}
static void corner_and_foul_confirmation_without_prior_ai_target() {
 const auto content=std::make_unique<ShotContent>(corner_content());
 for(const bool life:{false,true})for(const bool stale_raw626:{false,true}) {
  auto s=corner_after_options(0,false,*content);
  s.area_ai_target.reset();
  if(stale_raw626)s.boundary_restart->raw626=std::uint8_t{99};else s.boundary_restart->raw626.reset();
  if(life) {
   s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
   s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
  }
  BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{0,156};
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_taker_poll && s.current.field.ball_owner==1 &&
   !s.boundary_restart->recipient5fc && !s.area_ai_target,
   "Home corner without prior pass invented a recipient before formation confirmation");
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_formation_ready,"Home corner skipped formation ready boundary");
  const auto confirm=advance_boundary_restart(s,{},*content);s=confirm.state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_formation_confirm &&
   s.boundary_restart->cursor624==0 && s.boundary_restart->raw626==0 &&
   s.boundary_restart->recipient5fc==0 && confirm.presentation.size()==1 &&
   confirm.presentation[0].kind==ControlPresentationKind::display && confirm.presentation[0].id==40,
   "Home corner formation confirmation did not initialize retained05FC/0626 from idle RAM 0");
  observed.buttons=std::array<std::uint8_t,2>{64,64};
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_taker_poll && s.boundary_restart->recipient5fc==0,
   "Home corner cancel did not retain idle 0 in 05FC");
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  s=advance_boundary_restart(s,observed,*content).state;
  s=advance_boundary_restart(s,{},*content).state;roundtrip(s);
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_action_poll && s.action->menu_route==4,
   "Home corner confirm did not enter route4 action menu");
  observed.buttons=std::array<std::uint8_t,2>{1,1};
  s=advance_boundary_restart(s,observed,*content).state;
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_attack_prepare && !s.action->action,
   "Home corner shot selection failed after idle05FC confirmation");
  observed.random_values=std::array<std::uint8_t,2>{20,156};
  s=advance_boundary_restart(s,observed,*content).state;
  s=advance_boundary_restart(s,observed,*content).state;
  s=advance_boundary_restart(s,{},*content).state;
  observed.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  s=advance_boundary_restart(s,observed,*content).state;roundtrip(s);
  require(s.phase==FieldSessionPhase::restart_flight_setup && s.shot_flight &&
   s.shot_flight->counter==102 && s.area_ai_target && s.area_ai_target->recipient==0,
   "Home corner DD02 shot lost retained idle05FC across delivery setup");
 }
 {
  auto shot_content=std::make_unique<ShotContent>(corner_content());shot_content->boundary_restart->corner_action_choices.fill(17);
  auto away=corner_after_options(11,false,*shot_content);
  away.area_ai_target.reset();away.boundary_restart->raw626.reset();
  BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{20,156};
  away=advance_boundary_restart(away,observed,*shot_content).state;roundtrip(away);
  require(away.phase==FieldSessionPhase::restart_formation_ready && !away.action->action &&
   !away.boundary_restart->recipient5fc && !away.area_ai_target,
   "Away corner AI shot fabricated a target before formation confirmation");
  away=advance_boundary_restart(away,{},*shot_content).state;roundtrip(away);
  require(away.phase==FieldSessionPhase::restart_formation_confirm &&
   away.boundary_restart->raw626==0 && away.boundary_restart->recipient5fc==0,
   "Away corner AI shot failed confirmation with unset prior target");
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  away=advance_boundary_restart(away,observed,*shot_content).state;
  away=advance_boundary_restart(away,observed,*shot_content).state;
  away=advance_boundary_restart(away,observed,*shot_content).state;
  away=advance_boundary_restart(away,{},*shot_content).state;
  observed.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  away=advance_boundary_restart(away,observed,*shot_content).state;roundtrip(away);
  require(away.phase==FieldSessionPhase::restart_flight_setup && away.shot_flight &&
   away.shot_flight->counter==102 && away.area_ai_target && away.area_ai_target->recipient==0,
   "Away corner AI shot failed DD02 flight setup without prior pass target");
 }
 {
  auto regional_content=std::make_unique<ShotContent>(corner_content());regional_content->boundary_foul_regions=BoundaryFoulRegionsContent{};
  regional_content->boundary_foul_regions->cells[4]={192};regional_content->restart_formations->cells[4][6]=221;
  for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
   auto s=field_foul_after_options(side);s.area_ai_target.reset();
   auto& f=s.current.field;f.ball_x=side?76:180;f.ball_y=side?171:84;
   f.ball_cell=field_cell_at(f.ball_x,f.ball_y);
   auto& carrier=f.motion[field_motion_index(f.ball_owner)];
   carrier.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);
   carrier.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u);
   BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{20,157};
   s=advance_boundary_restart(s,observed,*regional_content).state;roundtrip(s);
   observed.buttons=std::array<std::uint8_t,2>{128,128};
   if(!side)s=advance_boundary_restart(s,observed,*regional_content).state;
   s=advance_boundary_restart(s,{},*regional_content).state;roundtrip(s);
   require(s.phase==FieldSessionPhase::restart_formation_confirm &&
    s.boundary_restart->raw626==0 && s.boundary_restart->recipient5fc==0,
    "Regional foul confirmation without prior target failed to retain idle05FC 0");
   s=advance_boundary_restart(s,observed,*regional_content).state;roundtrip(s);
   require(s.phase==(side?FieldSessionPhase::restart_foul_style_poll:FieldSessionPhase::restart_action_poll) &&
    s.boundary_restart->recipient5fc==0,
    "Regional foul confirmation did not advance with idle05FC 0");
  }
 }
 {
  // Home corner pass tail starting from idle 05FC == 0 (no prior area_ai_target or recipient5fc).
  auto pass=corner_after_options(0,false,*content);
  pass.area_ai_target.reset();pass.boundary_restart->raw626.reset();
  BoundaryRestartObservation observed{};observed.random_values=std::array<std::uint8_t,2>{0,156};
  pass=advance_boundary_restart(pass,observed,*content).state;
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  pass=advance_boundary_restart(pass,observed,*content).state;
  pass=advance_boundary_restart(pass,{},*content).state;roundtrip(pass);
  pass=advance_boundary_restart(pass,observed,*content).state;roundtrip(pass);
  observed.buttons=std::array<std::uint8_t,2>{2,2};
  pass=advance_boundary_restart(pass,observed,*content).state;
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  pass=advance_boundary_restart(pass,observed,*content).state;roundtrip(pass);
  require(pass.phase==FieldSessionPhase::restart_target_opening && pass.action->action==1,"Home corner pass opening failed after idle confirmation");
  observed.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  pass=advance_boundary_restart(pass,observed,*content).state;roundtrip(pass);
  observed.presentation.reset();observed.buttons=std::array<std::uint8_t,2>{2,2};
  pass=advance_boundary_restart(pass,observed,*content).state;roundtrip(pass);
  require(pass.area_special_cursor==1 && pass.boundary_restart->target_candidates &&
   pass.boundary_restart->target_candidates->ids[0]==3,"Home corner pass target scan did not locate candidate player3");
  observed.buttons=std::array<std::uint8_t,2>{128,128};
  pass=advance_boundary_restart(pass,observed,*content).state;roundtrip(pass);
  require(pass.phase==FieldSessionPhase::restart_attack_prepare && pass.boundary_restart->recipient5fc==3 &&
   pass.area_ai_target && pass.area_ai_target->recipient==3 && pass.area_ai_target->cell==221,
   "Home corner pass confirmation did not replace idle05FC with chosen recipient3");
 }
 {
  auto missing_outlet=caught_keeper_outlet(0,4,109);
  missing_outlet.boundary_restart->recipient5fc.reset();
  PassDistanceContent distance{};distance.values.fill(7);
  BoundaryRestartObservation ack{};ack.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  bool rejected=false;
  try{(void)advance_boundary_restart(missing_outlet,ack,*content,&distance);}
  catch(const std::invalid_argument&){rejected=true;}
  require(rejected && !missing_outlet.boundary_restart->recipient5fc && !missing_outlet.area_ai_target,
   "Keeper outlet accepted or mutated a state without actual recipient5fc");
 }
}
static void cluster4_extended_corner_and_penalized_outlet_checks() {
 try {
  auto s=caught_keeper_outlet(0,4,84);
  s.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
  s.current.field.motion[field_motion_index(6)].x=(204u<<8)|17u;
  s.current.field.motion[field_motion_index(6)].y=(172u<<8)|211u;
  PassDistanceContent distance{};distance.values.fill(7);distance.values.back()=5;
  BoundaryRestartObservation ack{};ack.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
  const auto out=advance_boundary_restart(s,ack,{},&distance).state;
  require(out.phase==FieldSessionPhase::restart_flight_setup && out.shot_flight && out.shot_flight->distance==5,
   "Penalized keeper long outlet did not clamp pass-distance band in lifecycle");
  roundtrip(out);
 }catch(const std::exception& e){throw std::runtime_error(std::string("cluster4 sub1: ")+e.what());}
 try {
  auto setup=caught_keeper_outlet(0,4,109);
  setup.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
  setup.phase=FieldSessionPhase::restart_flight_setup;
  setup.current.field.selected_defenders=0;setup.scheduling->selected_ids.fill(0);
  setup.action->action=1;setup.recovery->attack_subtype=0;
  setup.area_ai_target=PhaseSessionState::AreaAiTarget{6,109,0};
  setup.shot_flight=ShotFlightContext{5,109,26,false};
  setup.saved_ball_flight_flag=1;
  setup.ball_trajectory->flags=1;
  setup.special_move_context=SpecialMoveSessionContext{std::uint8_t{3}};
  setup.human_defense_choices=HumanDefenseChoices{};
  validate_phase_session(setup);
 }catch(const std::exception& e){throw std::runtime_error(std::string("cluster4 sub2: ")+e.what());}
 try {
  auto blocked=caught_keeper_outlet(0,4,109);
  blocked.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
  blocked.phase=FieldSessionPhase::restart_possession_pending;
  blocked.current.field.side=11;blocked.current.field.ball_owner=21;blocked.current.field.selected_defenders=0;
  blocked.recovery->opposing_player=21;
  blocked.current.field.ball_x=100;blocked.current.field.ball_y=120;
  blocked.current.field.ball_cell=field_cell_at(100,120);
  blocked.scheduling->selected_ids.fill(0);
  blocked.area_defender_cursor=1;blocked.area_sequence_result=2;
  blocked.area_contact=AreaContactContext{1,2,0,0,50,60,30,8,0,2,false};
  blocked.saved_ball_flight_flag=1;
  blocked.ball_trajectory=BallTrajectoryContext{100u<<8,120u<<8,0,0,0,1};
  blocked.shot_flight=ShotFlightContext{5,109,26,false};
  blocked.area_ai_target=PhaseSessionState::AreaAiTarget{6,109,0};
  validate_phase_session(blocked);
 }catch(const std::exception& e){throw std::runtime_error(std::string("cluster4 sub3: ")+e.what());}
}
static void verify_home_throw_target_and_flight(const PhaseSessionState& targeted_state,const ShotContent& throw_content) {
   BoundaryRestartObservation ack{};ack.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};
   auto target=advance_boundary_restart(targeted_state,ack,throw_content).state;roundtrip(target);
   target.area_special_cursor=7;BoundaryRestartObservation poll{};poll.buttons=std::array<std::uint8_t,2>{128,128};
   bool unknown_rejected=false;try{advance_boundary_restart(target,poll,throw_content);}catch(const std::invalid_argument&){unknown_rejected=true;}
   require(unknown_rejected && target.area_special_cursor==7,
    "Initial throw A fabricated unknown retained candidate RAM or changed rejected state");
   {
    auto live_throw=target;
    live_throw.lifecycle=ClassicMatchLifecycleContext{
     ClassicMatchLifecycleStage::timed_match,std::uint8_t{1},std::uint8_t{0},std::uint8_t{3},std::nullopt};
    const auto scanned_throw=advance_boundary_restart(live_throw,poll,throw_content).state;
    require(!scanned_throw.area_special_cursor && scanned_throw.boundary_restart &&
     scanned_throw.boundary_restart->target_candidates &&
     scanned_throw.phase==FieldSessionPhase::restart_attack_ready,
     "Lifecycle initial throw A with stale cursor failed to scan candidates cleanly");
   }
   for(const auto id:{3,4,5,6,7,12}) {
    auto& player=target.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];
    player.x=(140u<<8)|17u;player.y=(84u<<8)|211u;player.status=8;
   }
   auto live_target=std::make_unique<MatchRuntimeState>();live_target->session=target;live_target->mode=MatchTimingMode::original_backed;
   auto target_content=std::make_unique<MatchContent>();target_content->data=throw_content;
   const auto moved_live=step_match(*live_target,{MatchInputKind::tick,1,1,0},*target_content);
   require(!moved_live.unsupported && moved_live.state.session.boundary_restart->cursor624==132 &&
    moved_live.state.session.area_special_cursor==4,
    "Actual throw target runtime failed to deliver logical input to its original chooser");
   poll.buttons=std::array<std::uint8_t,2>{1,0};target=advance_boundary_restart(target,poll,throw_content).state;roundtrip(target);
   require(target.boundary_restart->cursor624==132 && target.boundary_restart->raw626==12 &&
    target.area_special_cursor==4 && target.boundary_restart->target_candidates &&
    target.boundary_restart->target_candidates->count==4 &&
    target.boundary_restart->target_candidates->ids==std::array<std::uint8_t,4>{3,4,5,6},
    "Home throw movement failed its real four-candidate scan, home priority or status-independent selection");
   poll.buttons=std::array<std::uint8_t,2>{128,128};target=advance_boundary_restart(target,poll,throw_content).state;roundtrip(target);
   require(target.phase==FieldSessionPhase::restart_target_choice && !target.area_special_cursor,
    "Home throw A bypassed its actual multiple-candidate chooser");
   require(target.boundary_restart->recipient5fc==3,
    "Throw multiple-candidate opening failed to write its first highlighted recipient");
   auto chooser=std::make_unique<MatchRuntimeState>();chooser->session=target;
   const auto first_view=match_teammate_target_view(*chooser);
   require(first_view && first_view->count==4 && first_view->index==0 &&
    first_view->ids==std::array<std::uint8_t,4>{3,4,5,6},
    "Native throw picker did not expose actual candidate RAM and first highlight");
   poll.buttons=std::array<std::uint8_t,2>{4,4};target=advance_boundary_restart(target,poll,throw_content).state;roundtrip(target);
   require(target.area_special_cursor==1 && target.boundary_restart->recipient5fc==4,
    "Throw candidate selection did not advance and update its actual highlighted recipient");
   chooser->session=target;const auto moved_view=match_teammate_target_view(*chooser);
   require(moved_view && moved_view->index==1 && moved_view->ids[1]==4,
    "Native throw picker highlight did not follow actual0625");
   auto cancel=target;poll.buttons=std::array<std::uint8_t,2>{68,68};
   cancel=advance_boundary_restart(cancel,poll,throw_content).state;roundtrip(cancel);
   require(cancel.phase==FieldSessionPhase::restart_target_poll && cancel.area_special_cursor==4 &&
    cancel.boundary_restart->recipient5fc==4,"Throw B lost priority over movement or discarded its retained recipient");
   chooser->session=cancel;
   require(!match_teammate_target_view(*chooser),"Canceled throw picker retained a stale native candidate list");
   poll.buttons=std::array<std::uint8_t,2>{4,4};
   target=advance_boundary_restart(target,poll,throw_content).state;
   target=advance_boundary_restart(target,poll,throw_content).state;
   poll.buttons=std::array<std::uint8_t,2>{12,12};target=advance_boundary_restart(target,poll,throw_content).state;roundtrip(target);
   require(target.area_special_cursor==3,"Throw simultaneous Down/Up at the lower limit incorrectly moved upward");
   poll.buttons=std::array<std::uint8_t,2>{8,8};
   target=advance_boundary_restart(target,poll,throw_content).state;
   target=advance_boundary_restart(target,poll,throw_content).state;
   auto single=cancel;single.area_ai_target=PhaseSessionState::AreaAiTarget{19,75,0};single.boundary_restart->recipient5fc=std::uint8_t{19};
   single.current.field.motion[field_motion_index(3)].y=(92u<<8)|211u;
   poll.buttons=std::array<std::uint8_t,2>{4,0};single=advance_boundary_restart(single,poll,throw_content).state;roundtrip(single);
   require(single.boundary_restart->target_candidates->count==1 && single.area_special_cursor==1 &&
    single.boundary_restart->target_candidates->ids==std::array<std::uint8_t,4>{3,4,5,6} &&
    single.boundary_restart->recipient5fc==3 && single.area_ai_target->recipient==3 && single.area_ai_target->cell==75,
    "Throw single-candidate scan zeroed inactive ID bytes, missed05FC, or changed0638 before confirmation");
   auto unknown_tail=cancel;unknown_tail.boundary_restart->target_candidates.reset();
   unknown_tail.current.field.motion[field_motion_index(3)].y=(92u<<8)|211u;
   unknown_tail=advance_boundary_restart(unknown_tail,poll,throw_content).state;roundtrip(unknown_tail);
   require(unknown_tail.boundary_restart->target_candidates->count==1 &&
    unknown_tail.boundary_restart->target_candidates->known_mask==1,
    "A fresh throw scan fabricated knowledge of inactive candidate RAM");
   poll.buttons=std::array<std::uint8_t,2>{128,128};target=advance_boundary_restart(target,poll,throw_content).state;roundtrip(target);
   require(target.phase==FieldSessionPhase::restart_attack_ready && target.area_ai_target &&
    target.area_ai_target->recipient==4 && target.area_ai_target->cell==132 && target.current.clock.ball_mode==0,
    "Throw target confirmation lost the selected recipient/current target or retained control flag");
   ack.presentation=BoundaryRestartPresentation{64,0,std::uint8_t{1}};target=advance_boundary_restart(target,ack,throw_content).state;roundtrip(target);
   require(target.phase==FieldSessionPhase::restart_clock_ready && target.current.clock.remaining==200,
    "Throw script42 acknowledgement charged time before the actual clock call");
   ack.random_values=std::array<std::uint8_t,2>{3,77};target=advance_boundary_restart(target,ack,throw_content).state;roundtrip(target);
   require(target.phase==FieldSessionPhase::restart_delivery_ready && target.current.clock.remaining==190 &&
    target.current.clock.extra_time==2 && target.current.field.elapsed==10,
    "Throw clock did not apply elapsed10/extra2 exactly once");
   MovementGeometryContent geometry{};geometry.direction_thresholds.fill(65535);
   BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
   ack.position=AreaShotFlightPosition{17,211,0x1234,0xfedc};ack.retained_flight_distance=std::uint8_t{77};
   target.current.field.motion[field_motion_index(4)].x=(142u<<8)|31u;
   target.current.field.motion[field_motion_index(4)].y=(86u<<8)|29u;
   const auto flight=begin_boundary_restart_flight(target,ack,geometry,velocity);roundtrip(flight);
   require(flight.phase==FieldSessionPhase::restart_flight_ready && flight.current.field.ball_x==132 &&
    flight.current.field.ball_y==84 && flight.current.field.ball_cell==120 && flight.shot_flight->counter==0 &&
    flight.shot_flight->distance==77 && flight.shot_flight->destination==132 && flight.action->action==0 &&
    flight.recovery->attack_subtype==0 && flight.current.field.elapsed==0,
    "Throw flight lost its original inside origin/counter/stale distance or invented an action write");
   for(const auto& player:flight.current.field.roster)require(player.stamina==400,"Throw delivery invented an attacking stamina debit");
   auto incoming=flight;incoming.phase=FieldSessionPhase::restart_flight_arrival;
   incoming.current.field.ball_x=140;incoming.current.field.ball_y=84;incoming.current.field.ball_cell=132;
   incoming.ball_trajectory->x=(140u<<8)|17u;incoming.ball_trajectory->y=(84u<<8)|211u;
   const auto receipt=advance_boundary_restart(incoming,{},throw_content);roundtrip(receipt.state);
   require(receipt.state.phase==FieldSessionPhase::restart_area_entry && receipt.state.current.field.ball_owner==4 &&
    receipt.state.current.field.ball_x==142 && receipt.state.current.field.ball_y==86 &&
    (receipt.state.ball_trajectory->x&255u)==17 && (receipt.state.ball_trajectory->y&255u)==211 &&
    receipt.state.current.clock.remaining==190 && receipt.presentation.empty(),
    "Throw named receipt missed the current receiver snap or ran script28 before the actual area-entry caller");
}
static void throw_in_target_and_flight_roundtrip() {
 auto throw_content=std::make_unique<ShotContent>();throw_content->boundary_restart=BoundaryRestartContent{};
 auto& table=*throw_content->boundary_restart;table.throw_in_takers={1,2,3,4};
 for(auto& row:table.taker_navigation)row.fill(1);
 table.corner_team_flags=0x20;table.corner_action_choices.fill(0x22);
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::boundary_restart;
  s.control=ControlContext{};s.control->controlled_player=1;s.action=ActionContext{};
  s.recovery=RecoveryContext{};s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
  auto& f=s.current.field;f.side=side;f.ball_owner=static_cast<std::uint8_t>(side+7);f.ball_x=133;f.ball_y=76;f.ball_cell=255;
  s.current.clock.remaining=200;
  for(auto& player:f.roster)player={4,0,400};for(auto& p:f.motion){p.x=100u<<8;p.y=120u<<8;p.status=8;}
  for(auto& k:f.keepers){k.penalty=7;k.stun=9;}s.recovery->ball_variant=2;s.area_defender_cursor=5;s.area_sequence_result=3;
  BoundaryRestartObservation observed{};observed.caller_mode=std::uint8_t{0};
  const auto out=begin_boundary_restart(s,observed,{});
  require(out.boundary==BoundaryRestartKind::throw_in,"A general non-sampled touchline entry did not select its original restart caller");
  require(out.state.area_defender_cursor==5 && out.state.area_sequence_result==3 && s.current.field.motion[0].status==8,
   "Boundary initialization reset inactive residue or mutated its input");
  require(out.keeper_y_low_cleared && out.state.current.field.keepers[0].penalty==0 &&
   out.state.current.field.keepers[0].stun==0 && out.state.current.field.motion[0].status==0,
   "Boundary cleanup lost the keeper penalty/Y-low alias or changed current Y-high");
  roundtrip(out.state);
  retained_restart_action_roundtrip(out.state);
  auto opened=open_prepared_restart_options(out.state).state;roundtrip(opened);
  retained_restart_action_roundtrip(opened);
  auto tactics=poll_prepared_restart_options(opened,128,12).state;
  require(tactics.phase==FieldSessionPhase::restart_tactics,"Pressed vertical plus held A lost the original tactics choice");
  roundtrip(tactics);
  auto done=poll_prepared_restart_options(opened,128,0).state;roundtrip(done);
  const auto position=advance_boundary_restart(done,{},*throw_content).state;roundtrip(position);
  const auto targeted=advance_boundary_restart(position,{},*throw_content);roundtrip(targeted.state);
  retained_restart_action_roundtrip(targeted.state);
  require(targeted.state.current.field.ball_x==132 && targeted.state.current.field.ball_y==76 &&
   targeted.state.current.field.ball_cell==255 && targeted.state.action->cursor==120 &&
   targeted.state.boundary_restart->cursor624==120 && targeted.state.current.field.ball_owner==(side?14:2),
   "Throw-in failed its original snapped position/taker/origin or invented an early ball-cell write");
  const auto& taker=targeted.state.current.field.motion[field_motion_index(static_cast<std::uint8_t>(side?14:2))];
  require((taker.x>>8)==132 && (taker.y>>8)==76 && taker.target_cell==0 && targeted.state.area_defender_cursor==5 &&
   targeted.state.area_sequence_result==3,"Throw positioning changed record-cell or inactive contact residue");
  require(targeted.state.phase==(side?FieldSessionPhase::restart_target_poll:FieldSessionPhase::restart_target_opening),
   "Throw-in confused home target presentation with the away numeric chooser");
  if(!side) {
   verify_home_throw_target_and_flight(targeted.state,*throw_content);
  }
  observed.caller_mode=std::uint8_t{1};const auto flipped=begin_boundary_restart(s,observed,{});
  require(flipped.state.current.field.side==(side^11u) && flipped.state.current.field.ball_owner==s.current.field.ball_owner,
   "Original8CEA caller bit0 did not transfer possession while retaining the old owner before taker choice");
 }
}
static void lifecycle_corner_shot_keeper_save_retains_hdc_across_handoff() {
 auto content=corner_content();
 content.movement->profiles.speeds.resize(1);content.movement->geometry.direction_thresholds.fill(65535);
 content.punch_intervals=std::array<std::uint8_t,8>{};
 for(const auto code:{std::uint8_t{1},std::uint8_t{2}}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_decided;
  s.lifecycle=ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match,std::uint8_t{0},std::uint8_t{0},std::uint8_t{3},std::nullopt};
  s.boundary_restart=BoundaryRestartContext{};
  s.boundary_restart->caller=BoundaryRestartCaller::corner;
  s.boundary_restart->cursor624=std::uint8_t{0};s.boundary_restart->raw626=std::uint8_t{19};
  s.boundary_restart->recipient5fc=std::uint8_t{19};
  auto& f=s.current.field;f.side=0;f.ball_owner=1;f.ball_x=204;f.ball_y=124;f.ball_cell=field_cell_at(204,124);
  f.selected_defenders=1;f.random_first=17;f.random_second=43;
  for(auto& p:f.roster)p={4,0,400};
  for(auto& p:f.motion){p.x=(180u<<8)|17u;p.y=(124u<<8)|211u;}
  f.keepers[1]={0,204,124,0};
  s.current.clock.remaining=129;s.action=ActionContext{};s.action->menu_route=4;s.action->action=0;s.action->cursor=6;
  s.recovery=RecoveryContext{};s.recovery->opposing_player=11;s.recovery->attack_subtype=code==1?std::uint8_t{3}:std::uint8_t{0};
  s.control=ControlContext{};s.control->controlled_player=1;s.experience=ExperienceState{};
  s.scheduling=SchedulingContext{};s.scheduling->selected_ids[0]=11;
  s.score=MatchScoreContext{};
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,255,0};
  s.shot_flight=ShotFlightContext{7,f.ball_cell,102,false};
  s.ball_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>(204u<<8),static_cast<std::uint16_t>(124u<<8),0,0,0,0};
  s.keeper_decision=KeeperDecisionContext{0,code,0,0,0};
  auto check_match_roundtrip=[](const PhaseSessionState& st) {
   std::ostringstream first(std::ios::binary);write_phase_session(first,st);
   std::istringstream in(first.str(),std::ios::binary);const auto loaded=load_phase_session(in);
   std::ostringstream second(std::ios::binary);write_phase_session(second,loaded);
   require(first.str()==second.str(),"Lifecycle corner keeper save failed CMJSESSION roundtrip");
   MatchRuntimeState m{};m.session=st;m.mode=MatchTimingMode::original_backed;
   m.retained_defense_action=std::uint8_t{0};
   MatchContentIdentity id{};id[0]=1;
   std::ostringstream o1(std::ios::binary);write_match_save(o1,m,id);
   std::istringstream m_in(o1.str(),std::ios::binary);const auto m_loaded=load_match_save(m_in,id);
   std::ostringstream o2(std::ios::binary);write_match_save(o2,m_loaded,id);
   require(o1.str()==o2.str(),"Lifecycle corner keeper save failed CMJMATCH roundtrip");
  };
  check_match_roundtrip(s);
  const auto ack=acknowledge_session_keeper_outcome(s,*s.score,content,std::nullopt);
  check_match_roundtrip(ack.state);
  require(ack.state.human_defense_choices.has_value() && ack.state.human_defense_choices->actions[0]==4,
   "Lifecycle corner keeper save lost retained physical HDC");
  if(code==2 && (ack.state.phase==FieldSessionPhase::ball_recovery || ack.state.phase==FieldSessionPhase::keeper_punch_recovery)) {
   const auto rec=advance_session_keeper_recovery(ack.state,content,0);
   check_match_roundtrip(rec.recovery.state);
  }
 }
}
static void foul_option_scan_clears_0430_count() {
 auto content=corner_content();content.boundary_foul_regions=BoundaryFoulRegionsContent{};
 content.boundary_foul_regions->cells[4]={192};content.restart_formations->cells[4][6]=221;
 auto setup_foul=[&](std::uint8_t side) {
  auto s=field_foul_after_options(side);auto& f=s.current.field;f.ball_x=side?76:180;f.ball_y=side?171:84;
  f.ball_cell=field_cell_at(f.ball_x,f.ball_y);auto& carrier=f.motion[field_motion_index(f.ball_owner)];
  carrier.x=static_cast<std::uint16_t>((unsigned(f.ball_x)<<8)|17u);carrier.y=static_cast<std::uint16_t>((unsigned(f.ball_y)<<8)|211u);
  s.boundary_restart->target_candidates=BoundaryRestartTargetCandidates{1,{8,13,0,0},15};
  BoundaryRestartObservation obs{};obs.random_values=std::array<std::uint8_t,2>{1,0};
  s=advance_boundary_restart(s,obs,content).state;
  obs.buttons=std::array<std::uint8_t,2>{128,128};
  if(!side)s=advance_boundary_restart(s,obs,content).state;
  s=advance_boundary_restart(s,{},content).state;
  s=advance_boundary_restart(s,obs,content).state;
  return s;
 };
 {
  auto s=setup_foul(0);BoundaryRestartObservation obs{};
  obs.buttons=std::array<std::uint8_t,2>{2,2};s=advance_boundary_restart(s,obs,content).state;
  obs.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,obs,content).state;
  require(s.phase==FieldSessionPhase::restart_target_opening && s.boundary_restart->target_candidates &&
   s.boundary_restart->target_candidates->count==0,"28:8C28 home foul pass option scan did not clear 0430");
 }
 {
  auto s=setup_foul(0);BoundaryRestartObservation obs{};
  obs.buttons=std::array<std::uint8_t,2>{1,1};s=advance_boundary_restart(s,obs,content).state;
  obs.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,obs,content).state;
  require(s.phase==FieldSessionPhase::restart_foul_style_poll && s.boundary_restart->target_candidates &&
   s.boundary_restart->target_candidates->count==0,"28:8C28 home foul shot option scan did not clear 0430");
 }
 {
  auto s=setup_foul(11);BoundaryRestartObservation obs{};
  obs.buttons=std::array<std::uint8_t,2>{128,128};s=advance_boundary_restart(s,obs,content).state;
  obs.random_values=std::array<std::uint8_t,2>{1,0};s=advance_boundary_restart(s,obs,content).state;
  require(s.phase==FieldSessionPhase::restart_foul_attack_pending && s.boundary_restart->target_candidates &&
   s.boundary_restart->target_candidates->count==0,"26:944B away foul option scan did not clear 0430");
 }
}
int main(){try {
 lifecycle_corner_shot_keeper_save_retains_hdc_across_handoff();
 keeper_outlet_ack_prepares_the_actual_pass_without_another_clock();
 corner_actions_prepare_once_and_use_actual_delivery_tails();
 corner_shot_contacts_use_flag_zero_then_the_actual_keeper_dispatch();
 loose_shot_entry_runs_8be5_without_repeating_9070_or_jitter();
 free_restart_winner_reaches_area_gate_before_possession_presentation();
 free_restart_timeout_acknowledges_52_before_unjittered_recovery();
 field_foul_target_picker_exposes_its_actual_candidates();
 wall_terminal_results_keep_their_own_recovery_and_capture_rules();
 regional_wall_duel_preserves_count_and_uses_actual_counter_zero();
 ordinary_restart_shot_uses_the_actual_variant_zero_option_filter();
 goal_foul_recovery_retains_real_prefix_and_rewards_actual_stale_id();
 goal_foul_uses_real_roles_preparation_and_zero_elapsed_clock();
 boundary_cleanup_clears_the_represented_keeper_y_low_alias();
 plain_field_foul_uses_actual_pass_and_clock_without_preparation();
 blocked_corner_outside_reenters_the_actual_boundary_caller();
 regional_field_foul_uses_ordered_formation_and_real_style_scratch();
 corner_selects_actual_taker_and_places_formation();
 corner_confirmation_editor_preserves_real_scratch_and_both_sides();
 corner_pass_contact_and_receipt_use_the_actual_caller();
 corner_missing_dependencies_reject_atomically();
 corner_and_foul_confirmation_without_prior_ai_target();
 cluster4_extended_corner_and_penalized_outlet_checks();
 goal_kick_defender_contact_preserves_saved_variant_and_clock();
 goal_kick_uses_current_keeper_without_energy_debit();
 throw_in_target_and_flight_roundtrip();
 foul_option_scan_clears_0430_count();
 std::cout<<"Boundary restart session checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
