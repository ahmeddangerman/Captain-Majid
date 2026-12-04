#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <iostream>
using namespace captain;
using opponent_area_shot_tests::require;
namespace {
template<class F>void reject(F f) {bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}require(rejected,"Invalid general pass input was accepted");}
void kernel_units() {
 auto c=opponent_area_shot_tests::synthetic_content();c.field_players.skills[0].fill(16);
 c.defense.skill_selectors[2]={1,1,1};c.defense.moves[2]={{0,0,0,0}};
 c.pass_flight_comparison=PassFlightComparisonContent{1,0,0,{200,100,50,0}};
 c.one_two_flight_comparison=PassFlightComparisonContent{1,255,0,{200,100,50,0}};
 c.contact->field_elapsed[4]=2;c.contact->field_elapsed[5]=1;
 c.movement->profiles.speeds.resize(1);c.movement->geometry.direction_thresholds.fill(65535);
 c.pass_race=std::make_shared<ClearanceRaceContent>();
 for(unsigned side:{0u,11u})for(unsigned owner=side+1;owner<=side+10;++owner)for(unsigned action:{1u,3u}) {
  auto state=opponent_area_shot_tests::fixture();auto& f=state.current.field;f.side=static_cast<std::uint8_t>(side);f.ball_owner=static_cast<std::uint8_t>(owner);
  state.action->action=static_cast<std::uint8_t>(action);state.action->power=17;
  for(auto& player:f.roster)player={4,0,400};
  const auto id=static_cast<std::uint8_t>(side==0?12:1);
  const auto compared=compare_general_pass_defender(state,id,1,c);
  require(compared.defender==id && compared.defense_action==2 &&
   &general_pass_comparison_content(static_cast<std::uint8_t>(action),1,c)==(action==3?&*c.one_two_flight_comparison:&*c.pass_flight_comparison),
   "Pass/one-two comparison selected a route or side-specific table");
  reject([&]{compare_general_pass_defender(state,id,0,c);});reject([&]{compare_general_pass_defender(state,static_cast<std::uint8_t>(side+2),1,c);});
  f.selected_defenders=1;state.scheduling->selected_ids={id,0,0,0,0};state.area_defender_cursor=0;
  for(unsigned code=0;code<4;++code) {
   auto prepared=compared;prepared.contact.result_code=static_cast<std::uint8_t>(code);prepared.contact.loss=2;
   const auto out=finish_general_pass_contact(state,prepared,c);
   require(out.state.experience->totals[0]==(code==2?64:32) && out.state.current.clock.remaining==177-(code<2?1:2),
    "General pass result XP count or contact clock order differs");
   require(out.state.control->facing==state.control->facing && out.state.control->motion_requested==state.control->motion_requested,
    "Numeric pass result invented presentation-facing or motion");
   if(code<2)require(out.route==GeneralPassContactRoute::loop_complete && out.state.area_defender_cursor==1 && !out.state.current.field.selected_defenders &&
    out.state.action->power==(code==1?15:17),"Nonterminal pass loop lost its cursor/result/power/clearance semantics");
   if(code==2)require(out.route==GeneralPassContactRoute::blocked_ball && !out.state.current.field.selected_defenders && !out.state.area_defender_cursor,
    "Blocked pass did not preserve active cursor while clearing selection");
   if(code==3)require(out.route==GeneralPassContactRoute::intercepted && out.state.current.field.ball_owner==id && out.state.current.field.selected_defenders==1,
    "Interception changed original selected queue or missed owner transfer");
  }
  for(unsigned first:{0u,128u}) {
   auto last_tick=state;last_tick.current.clock.remaining=1;last_tick.current.clock.extra_time=0;last_tick.current.field.random_first=static_cast<std::uint8_t>(first);
   auto prepared=compared;prepared.contact.result_code=0;
   const auto clock=finish_general_pass_contact(last_tick,prepared,c);
   require(clock.state.current.clock.remaining==0 && clock.state.current.clock.extra_time==(first?12:0) &&
    clock.route==(first?GeneralPassContactRoute::added_time:GeneralPassContactRoute::loop_complete),
    "General pass zero-clock E2 low/high boundary differs");
   last_tick.current.clock.remaining=0;
   const auto ended=finish_general_pass_contact(last_tick,prepared,c);
   require(ended.route==GeneralPassContactRoute::period_end && ended.state.current.clock.extra_time==0,
    "General pass period end stored a wrapped added-time byte");
  }
  for(auto& player:f.motion){player.x=52u<<8;player.y=84u<<8;player.status=0;}
  f.selected_defenders=0;state.scheduling->selected_ids.fill(0);state.area_defender_cursor=5;state.area_sequence_result=1;
  const BallTrajectoryContext trajectory{204u<<8,172u<<8,0,0,64,1};
  for(unsigned distance:{6u,0u}) {
   const auto race=race_general_free_pass(state,trajectory,static_cast<std::uint8_t>(distance),c);
   require(!race.race.winner && race.race.rounds==(distance?6:256) && race.state.area_defender_cursor==5 && race.state.area_sequence_result==1,
    "General free race imposed a five-round cap or erased inactive residue");
  }
  {
   auto intercepted_state=state;
   intercepted_state.current.field.selected_defenders=1;
   intercepted_state.scheduling->selected_ids={id,0,0,0,0};
   intercepted_state.area_defender_cursor=0;
   intercepted_state.area_sequence_result=3;
   intercepted_state.recovery->opposing_player=id;
   intercepted_state.current.field.elapsed=1;
   intercepted_state.special_move_context=SpecialMoveSessionContext{};
   intercepted_state.special_move_context->prepared_strength32=std::uint16_t{21};
   const auto non_life_intercept=resume_general_pass_contact_after_clock(intercepted_state,c);
   require(non_life_intercept.route==GeneralPassContactRoute::intercepted &&
    non_life_intercept.state.special_move_context &&
    non_life_intercept.state.special_move_context->prepared_strength32==std::uint16_t{21},
    "Non-lifecycle pass interception unexpectedly cleared prepared_strength32");
   intercepted_state.lifecycle=ClassicMatchLifecycleContext{};
   intercepted_state.lifecycle->period27=std::uint8_t{0};
   const auto life_empty_intercept=resume_general_pass_contact_after_clock(intercepted_state,c);
   require(!life_empty_intercept.state.special_move_context,
    "Lifecycle pass interception leaked empty special_move_context after movement");
   intercepted_state.special_move_context->story_stage2b=std::uint8_t{3};
   const auto life_kept_intercept=resume_general_pass_contact_after_clock(intercepted_state,c);
   require(life_kept_intercept.state.special_move_context &&
    !life_kept_intercept.state.special_move_context->prepared_strength32 &&
    life_kept_intercept.state.special_move_context->story_stage2b==std::uint8_t{3},
    "Lifecycle pass interception did not retire prepared_strength32 while retaining other aliases");

   auto blocked_state=state;
   blocked_state.current.field.ball_x=120;blocked_state.current.field.ball_y=120;
   blocked_state.current.field.ball_cell=field_cell_at(120,120);
   blocked_state.current.field.random_first=0;blocked_state.current.field.random_second=0;
   blocked_state.current.field.elapsed=1;
   blocked_state.special_move_context=SpecialMoveSessionContext{};
   blocked_state.special_move_context->prepared_strength32=std::uint16_t{21};
   const BallTrajectoryContext blocked_ball{120u<<8,120u<<8,0,0,64,1};
   const auto non_life_blocked=recover_general_blocked_pass(blocked_state,blocked_ball,c);
   require(!non_life_blocked.restart && non_life_blocked.state.special_move_context &&
    non_life_blocked.state.special_move_context->prepared_strength32==std::uint16_t{21},
    "Non-lifecycle blocked pass recovery unexpectedly cleared prepared_strength32");
   blocked_state.lifecycle=ClassicMatchLifecycleContext{};
   blocked_state.lifecycle->period27=std::uint8_t{0};
   const auto life_empty_blocked=recover_general_blocked_pass(blocked_state,blocked_ball,c);
   require(!life_empty_blocked.restart && !life_empty_blocked.state.special_move_context,
    "Lifecycle blocked pass recovery leaked empty special_move_context after movement");
   blocked_state.special_move_context->story_stage2b=std::uint8_t{3};
   const auto life_kept_blocked=recover_general_blocked_pass(blocked_state,blocked_ball,c);
   require(!life_kept_blocked.restart && life_kept_blocked.state.special_move_context &&
    !life_kept_blocked.state.special_move_context->prepared_strength32 &&
    life_kept_blocked.state.special_move_context->story_stage2b==std::uint8_t{3},
    "Lifecycle blocked pass recovery did not retire prepared_strength32 while retaining other aliases");
  }
 }
 for(const auto probe:std::array<std::array<unsigned,5>,5>{{{{0,200,3,207,1}},{{0,250,3,48,1}},{{11,52,3,48,12}},{{11,50,255,58,12}},{{0,100,32,100,1}}}}) {
  auto state=opponent_area_shot_tests::fixture();state.current.field.side=static_cast<std::uint8_t>(probe[0]);state.current.field.ball_owner=static_cast<std::uint8_t>(probe[4]);
  state.action->action=3;state.action->move_flags=static_cast<std::uint8_t>(probe[2]);
  auto& runner=state.current.field.motion[field_motion_index(state.current.field.ball_owner)];runner.x=static_cast<std::uint16_t>((probe[1]<<8)|17u);runner.y=124u<<8|34u;
  const auto result=prepare_general_one_two_return(state,static_cast<std::uint8_t>(probe[4]+1));
  const auto& moved=result.state.current.field.motion[field_motion_index(static_cast<std::uint8_t>(probe[4]))];
  require((moved.x>>8)==probe[3] && (moved.x&255u)==17 && moved.y==runner.y && result.recipient==probe[4] && result.state.current.field.ball_owner==probe[4]+1,
   "One-two runner byte wrap/clamp/owner swap differs");
 }
}
}
int main(){try {
 kernel_units();
 // RED on Task005: a moving receiver is rejected unless a recorded route matches.
 MatchRuntimeState r{};r.mode=MatchTimingMode::provisional_demo;r.demo_rng=123;
 auto& s=r.session;s.phase=FieldSessionPhase::ordinary_pass_prepared;
 s.current.field.side=0;s.current.field.ball_owner=2;s.current.field.ball_x=108;s.current.field.ball_y=120;s.current.field.ball_cell=field_cell_at(108,120);
 s.current.field.motion[field_motion_index(2)].x=108u<<8;s.current.field.motion[field_motion_index(2)].y=120u<<8;
 s.current.clock.remaining=137;s.experience=ExperienceState{};s.recovery=RecoveryContext{};s.control=ControlContext{};
 s.control->controlled_player=1;s.scheduling=SchedulingContext{};s.action=ActionContext{};s.action->action=1;
 s.ordinary_pass_candidates=OrdinaryPassCandidateContext{};s.ordinary_pass_candidates->scanned=true;s.ordinary_pass_candidates->candidates.count=1;s.ordinary_pass_candidates->candidates.allied_count=1;s.ordinary_pass_candidates->candidates.ids[0]=8;
 s.ordinary_pass_recipient=8;s.human_pass_cursor=100;s.ordinary_pass_defenses=OrdinaryPassDefenseContext{};
 s.current.field.motion[field_motion_index(8)].x=static_cast<std::uint16_t>((145u<<8)|9u);
 s.current.field.motion[field_motion_index(8)].y=static_cast<std::uint16_t>((125u<<8)|11u);
 r.pass_stage=MatchPassStage::flight_arrived;r.pass_target=MatchPassTarget{8,113,255,4};
 r.pass_cell=113;r.pass_trajectory=BallTrajectoryContext{static_cast<std::uint16_t>((124u<<8)|17u),static_cast<std::uint16_t>((124u<<8)|34u),0,0,64,1};
 MatchContent c{};c.data=ShotContent{};
 const auto result=step_match(r,{MatchInputKind::presentation_complete,1},c);
 require(!result.unsupported,"General moving receiver remains route-guarded");
 require(result.state.session.current.field.ball_x==145 && result.state.session.current.field.ball_y==125 &&
  result.state.session.current.field.ball_cell==field_cell_at(145,125) && result.state.ball_fraction &&
  result.state.ball_fraction->x==17 && result.state.ball_fraction->y==34,"General receipt did not preserve E6EC current coordinates/cell/fractions");
 // Both named pass actions use the original post-receipt numeric area handoff.
 for(unsigned side:{0u,11u})for(unsigned action:{1u,3u})for(unsigned x:{77u,194u}) {
  auto arrival=r;auto& a=arrival.session;a.current.field.side=static_cast<std::uint8_t>(side);
  a.current.field.ball_owner=static_cast<std::uint8_t>(side+2);a.action->action=static_cast<std::uint8_t>(action);
  const auto recipient=static_cast<std::uint8_t>(side+8);auto& receiver=a.current.field.motion[field_motion_index(recipient)];
  receiver.x=static_cast<std::uint16_t>((x<<8)|9u);receiver.y=(146u<<8)|11u;
  if(side) {
   a.phase=FieldSessionPhase::field;arrival.defense_menu=MatchDefenseMenu{};
   a.human_pass_cursor.reset();a.ordinary_pass_candidates.reset();a.ordinary_pass_recipient.reset();a.ordinary_pass_defenses.reset();
   arrival.defense_menu->stage=MatchDefenseStage::ai_flight_arrived;
   arrival.defense_menu->ai_pass_target=MatchAiPassTarget{recipient,113};
   arrival.defense_menu->ai_trajectory=arrival.pass_trajectory;arrival.defense_menu->ai_ball_cell=113;
   arrival.pass_target.reset();arrival.pass_trajectory.reset();arrival.pass_cell.reset();arrival.pass_stage=MatchPassStage::none;
  } else arrival.pass_target->recipient=recipient;
  const auto received=step_match(arrival,{MatchInputKind::presentation_complete,1},c);
  if(received.unsupported)throw std::runtime_error("External area receipt rejected: "+received.diagnostic);
  require(received.state.session.phase==FieldSessionPhase::keeper_interaction &&
   received.state.session.current.field.ball_owner==recipient && received.state.session.current.field.ball_x==x &&
   received.state.session.current.field.ball_y==146 && received.state.ball_fraction->x==17 && received.state.ball_fraction->y==34 &&
   !received.state.defense_menu && !received.state.pass_target && !received.state.pass_trajectory,
   "External receipt lost the original numeric area handoff");
  arrival.mode=MatchTimingMode::original_backed;arrival.demo_rng=0;
  auto observed=c;observed.general_pass_observation=GeneralPassObservation{};
  const auto strict=step_match(arrival,{MatchInputKind::presentation_complete,1},observed);
  if(strict.unsupported)throw std::runtime_error("Strict external area receipt rejected: "+strict.diagnostic);
  require(strict.state.session.phase==FieldSessionPhase::keeper_interaction &&
   strict.state.session.current.field.ball_owner==recipient && !strict.state.defense_menu && !strict.state.pass_trajectory,
   "Strict receipt lost its explicit numeric area handoff");
 }
 // Automatic one-two area entry previews real pending choices without applying
 // its numeric writes or provisional random sample until the next input.
 for(unsigned owner=12;owner<=21;++owner) {
  auto incoming=r;auto& a=incoming.session;a.phase=FieldSessionPhase::field;a.current.field.side=11;
  a.current.field.ball_owner=static_cast<std::uint8_t>(owner==12?13:12);a.action->action=3;a.score=MatchScoreContext{};a.saved_ball_flight_flag=1;
  a.recovery->ball_variant=1;a.human_pass_cursor.reset();a.ordinary_pass_candidates.reset();a.ordinary_pass_recipient.reset();a.ordinary_pass_defenses.reset();
  for(auto& player:a.current.field.motion){player.x=100u<<8;player.y=120u<<8;player.status=0;}
  auto& recipient=a.current.field.motion[field_motion_index(static_cast<std::uint8_t>(owner))];recipient.x=77u<<8;recipient.y=146u<<8;
  incoming.defense_menu=MatchDefenseMenu{};auto& menu=*incoming.defense_menu;menu.stage=MatchDefenseStage::ai_flight_arrived;
  menu.one_two_runner=static_cast<std::uint8_t>(owner);menu.ai_pass_target=MatchAiPassTarget{static_cast<std::uint8_t>(owner),113};
  menu.ai_pass_distance=3;menu.ai_ball_cell=113;menu.ai_trajectory=incoming.pass_trajectory;
  incoming.pass_target.reset();incoming.pass_trajectory.reset();incoming.pass_cell.reset();incoming.pass_stage=MatchPassStage::none;
  auto automatic=c;automatic.data->goal_area_keeper_cells=std::array<std::uint8_t,9>{239,239,239,239,239,239,239,239,239};
  automatic.data->ai_keeper_choice=std::make_shared<AiKeeperContent>();automatic.data->ai_area_choice=AiAreaChoiceContent{};
  automatic.data->ai_area_choice->cells.fill({39,0});automatic.data->ai_goal_area_choice=AiGoalAreaChoiceContent{};
  automatic.data->ai_goal_area_choice->rows.resize(1);automatic.data->field_players.team_types={1};automatic.data->field_players.generic_slot_offsets.fill(0);
  const auto receipt=step_match(incoming,{MatchInputKind::presentation_complete,1},automatic);
  if(receipt.unsupported)throw std::runtime_error("Automatic area receipt rejected: "+receipt.diagnostic);
  require(receipt.state.session.phase==FieldSessionPhase::player_control && receipt.state.demo_rng==incoming.demo_rng &&
   receipt.state.session.action->action==3 && !receipt.state.session.keeper_area,
   "Unopposed one-two preview applied future AI writes or lost its pending operation");
  const auto prepared=step_match(receipt.state,{MatchInputKind::tick,2},automatic);
  if(prepared.unsupported)throw std::runtime_error("Automatic area preparation rejected: "+prepared.diagnostic);
  require(prepared.state.session.phase==FieldSessionPhase::keeper_area_ai_chosen && prepared.state.session.action->action==0 &&
   prepared.state.session.recovery->attack_subtype==1 && prepared.state.demo_rng!=receipt.state.demo_rng &&
   receipt.state.session.action->action==3,"Automatic area preparation did not apply one ordinary AI operation atomically");
  auto defended=incoming;auto& defender=defended.session.current.field.motion[field_motion_index(1)];defender.x=77u<<8;defender.y=146u<<8;
  const auto prompt=step_match(defended,{MatchInputKind::presentation_complete,1},automatic);
  require(!prompt.unsupported && prompt.state.session.phase==FieldSessionPhase::keeper_interaction,
   "A real pending human area choice was collapsed as automatic");
  auto special=automatic;auto pointers=std::make_shared<AiKeeperContent>();pointers->special_options[0]={1,0};special.data->ai_keeper_choice=pointers;
  const auto unknown_special=step_match(incoming,{MatchInputKind::presentation_complete,1},special);
  require(!unknown_special.unsupported && unknown_special.state.session.phase==FieldSessionPhase::keeper_interaction,
   "A nonempty special pointer was silently treated as an ordinary automatic shot");
 }
 // Empty capture cannot authorize unknown E2/E3 at a comparison boundary.
 r.mode=MatchTimingMode::original_backed;r.demo_rng=0;r.flight_defenders={12};s.action->power=250;
 for(auto& player:s.current.field.roster)player={4,0,400};
 auto data=opponent_area_shot_tests::synthetic_content();data.field_players.skills[0].fill(16);
 data.defense.skill_selectors[2]={1,1,1};data.defense.moves[2]={{0,0,0,0}};
 data.pass_flight_comparison=PassFlightComparisonContent{1,0,0,{200,100,50,0}};
 data.contact->field_elapsed[4]=2;data.contact->field_elapsed[5]=1;
 c.data=data;c.general_pass_observation=GeneralPassObservation{};
 const auto unknown=step_match(r,{MatchInputKind::presentation_complete,2},c);
 require(unknown.unsupported==UnsupportedCapability::random_state && unknown.state.last_sequence==r.last_sequence,
  "Empty general pass capture bypassed strict random provenance");
 c.general_pass_observation->random_values=std::array<std::uint8_t,2>{64,64};
 const auto known=step_match(r,{MatchInputKind::presentation_complete,2},c);
 if(known.unsupported)throw std::runtime_error("Captured general pass comparison rejected: "+known.diagnostic);
 require(known.state.retained_defense_action==2 && known.state.flight_defenders.empty(),"Performed general pass comparison lost retained action2");
 // A provisional flight interception enters control before the next area decision.
 for(unsigned side:{0u,11u})for(unsigned action:{1u,3u})for(unsigned count:{1u,2u}) {
  auto intercepted=r;auto& a=intercepted.session;a.current.field.side=static_cast<std::uint8_t>(side);
  a.current.field.ball_owner=static_cast<std::uint8_t>(side+2);a.action->action=static_cast<std::uint8_t>(action);a.action->power=0;
  const auto defender=static_cast<std::uint8_t>(side?1:12);
  for(auto& player:a.current.field.motion){player.x=100u<<8;player.y=120u<<8;player.status=0;}
  auto& winner=a.current.field.motion[field_motion_index(defender)];winner.x=60u<<8;winner.y=148u<<8;
  intercepted.pass_trajectory->x=60u<<8;intercepted.pass_trajectory->y=148u<<8;
  intercepted.pass_cell=field_cell_at(60,148);intercepted.pass_target->destination=*intercepted.pass_cell;
  intercepted.flight_defenders={defender};if(count==2)intercepted.flight_defenders.push_back(static_cast<std::uint8_t>(defender+1));
  if(side) {
   a.phase=FieldSessionPhase::field;a.human_pass_cursor.reset();a.ordinary_pass_candidates.reset();a.ordinary_pass_recipient.reset();a.ordinary_pass_defenses.reset();
   intercepted.defense_menu=MatchDefenseMenu{};intercepted.defense_menu->stage=MatchDefenseStage::ai_flight_arrived;
   intercepted.defense_menu->ai_pass_target=MatchAiPassTarget{19,*intercepted.pass_cell};intercepted.defense_menu->ai_ball_cell=intercepted.pass_cell;
   intercepted.defense_menu->ai_trajectory=intercepted.pass_trajectory;
   intercepted.pass_target.reset();intercepted.pass_trajectory.reset();intercepted.pass_cell.reset();intercepted.pass_stage=MatchPassStage::none;
  }
  auto observed=c;observed.data->pass_flight_comparison=PassFlightComparisonContent{1,255,0,{255,255,255,0}};
  observed.data->movement->profiles.speeds.resize(1);observed.data->movement->geometry.direction_thresholds.fill(65535);
  observed.data->one_two_flight_comparison=observed.data->pass_flight_comparison;
  intercepted.mode=MatchTimingMode::provisional_demo;intercepted.demo_rng=123;
  const auto out=step_match(intercepted,{MatchInputKind::presentation_complete,2},observed);
  if(out.unsupported)throw std::runtime_error("Provisional flight interception rejected: "+out.diagnostic);
  require(out.state.session.phase==FieldSessionPhase::player_control && out.state.session.current.field.ball_owner==defender &&
   out.state.session.current.field.selected_defenders==count && out.state.session.area_sequence_result==3 &&
   out.state.retained_defense_action==2 && !out.state.defense_menu && !out.state.pass_target && out.state.flight_defenders.empty(),
   "Provisional flight interception skipped its direct control handoff");
  intercepted.mode=MatchTimingMode::original_backed;intercepted.demo_rng=0;
  const auto strict=step_match(intercepted,{MatchInputKind::presentation_complete,2},observed);
  require(!strict.unsupported && strict.state.session.phase==FieldSessionPhase::keeper_interaction &&
   strict.state.session.current.field.ball_owner==defender && strict.state.session.area_sequence_result==3,
   "Strict flight interception lost its explicit numeric handoff");
 }
 // Free-pass race winners use provisional control entry regardless of side.
 for(unsigned side:{0u,11u})for(bool opponent:{false,true}) {
  auto free=r;auto& a=free.session;a.current.field.side=static_cast<std::uint8_t>(side);
  a.current.field.ball_owner=static_cast<std::uint8_t>(side+2);a.action->action=1;
  free.mode=MatchTimingMode::provisional_demo;free.demo_rng=123;free.flight_defenders.clear();free.processed_flight_defenders.clear();
  for(auto& player:a.current.field.motion){player.x=100u<<8;player.y=120u<<8;player.status=0;}
  const auto winner=static_cast<std::uint8_t>((opponent?(side?0:11):side)+4);
  auto& player=a.current.field.motion[field_motion_index(winner)];player.x=60u<<8;player.y=148u<<8;
  free.pass_trajectory->x=60u<<8;free.pass_trajectory->y=148u<<8;free.pass_cell=field_cell_at(60,148);
  free.pass_target->recipient=255;free.pass_target->destination=*free.pass_cell;a.ordinary_pass_recipient=255;
  if(side) {
   a.phase=FieldSessionPhase::field;a.human_pass_cursor.reset();a.ordinary_pass_candidates.reset();a.ordinary_pass_recipient.reset();a.ordinary_pass_defenses.reset();
   free.defense_menu=MatchDefenseMenu{};free.defense_menu->stage=MatchDefenseStage::ai_flight_arrived;
   free.defense_menu->ai_pass_target=MatchAiPassTarget{255,*free.pass_cell};free.defense_menu->ai_ball_cell=free.pass_cell;
   free.defense_menu->ai_pass_distance=4;free.defense_menu->ai_trajectory=free.pass_trajectory;
   free.pass_target.reset();free.pass_trajectory.reset();free.pass_cell.reset();free.pass_stage=MatchPassStage::none;
  }
  auto race_content=c;race_content.data->pass_race=std::make_shared<ClearanceRaceContent>();
  race_content.data->movement->profiles.speeds.resize(1);race_content.data->movement->geometry.direction_thresholds.fill(65535);
  const auto out=step_match(free,{MatchInputKind::presentation_complete,2},race_content);
  if(out.unsupported)throw std::runtime_error("Provisional free winner rejected: "+out.diagnostic);
  require(out.state.session.phase==FieldSessionPhase::player_control && out.state.session.current.field.ball_owner==winner &&
   !out.state.defense_menu && !out.state.pass_target && out.state.flight_defenders.empty(),
   "Provisional free winner skipped control entry for its possession side");
  free.mode=MatchTimingMode::original_backed;free.demo_rng=0;
  const auto strict=step_match(free,{MatchInputKind::presentation_complete,2},race_content);
  require(!strict.unsupported && strict.state.session.phase==FieldSessionPhase::keeper_interaction && strict.state.session.current.field.ball_owner==winner,
   "Strict external free winner lost its explicit numeric handoff");
  free.mode=MatchTimingMode::provisional_demo;free.demo_rng=123;
  for(auto& field_player:free.session.current.field.motion){field_player.x=100u<<8;field_player.y=120u<<8;field_player.status=0;}
  auto& nearest=free.session.current.field.motion[field_motion_index(winner)];nearest.x=68u<<8;nearest.y=148u<<8;
  const auto timeout=step_match(free,{MatchInputKind::presentation_complete,2},race_content);
  if(timeout.unsupported)throw std::runtime_error("Provisional stationary free recovery rejected: "+timeout.diagnostic);
  require(timeout.state.session.phase==(opponent?FieldSessionPhase::player_control:FieldSessionPhase::keeper_interaction) &&
   timeout.state.session.current.field.ball_owner==winner && !timeout.state.session.current.field.elapsed,
   "Stationary timeout recovery lost its possession-change handoff");
 }
 // General pending clock retains the already-applied effects across reload/ack.
 s.current.clock.remaining=1;c.general_pass_observation->random_values.reset();
 require(step_match(r,{MatchInputKind::presentation_complete,3},c).unsupported==UnsupportedCapability::random_state,
  "General pass clock reaching zero bypassed strict E2 provenance");
 c.general_pass_observation->random_values=std::array<std::uint8_t,2>{128,64};
 const auto pause=step_match(r,{MatchInputKind::presentation_complete,3},c);
 if(pause.unsupported)throw std::runtime_error("General added-time pass handoff rejected: "+pause.diagnostic);
 require(pause.state.session.phase==FieldSessionPhase::pass_contact_added_time && pause.state.session.current.clock.extra_time==12,
  "General pass failed to retain the original added-time clock boundary");
 const auto xp=pause.state.session.experience->totals;
 opponent_area_shot_tests::roundtrip(pause.state.session);
 MatchContentIdentity identity{};identity[0]=1;
 std::ostringstream saved(std::ios::binary);write_match_save(saved,pause.state,identity);
 std::istringstream loaded(saved.str(),std::ios::binary);auto acknowledged=load_match_save(loaded,identity);
 std::ostringstream saved_again(std::ios::binary);write_match_save(saved_again,acknowledged,identity);
 require(saved_again.str()==saved.str(),"General added-time runtime save did not roundtrip byte-identically");
 c.general_pass_observation->random_values.reset();
 const auto resume=step_match(acknowledged,{MatchInputKind::presentation_complete,4},c);
 if(resume.unsupported)throw std::runtime_error("General added-time pass resume rejected: "+resume.diagnostic);
 require(resume.state.session.phase==FieldSessionPhase::ordinary_pass_prepared && resume.state.session.experience->totals==xp &&
  resume.state.session.current.clock.remaining==0 && resume.state.session.current.clock.extra_time==12 && resume.state.flight_defenders.empty(),
  "Added-time pass acknowledgement repeated XP, clock or comparison");
 s.current.clock.remaining=0;c.general_pass_observation->random_values=std::array<std::uint8_t,2>{0,64};
 s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};
 s.lifecycle->opening44f=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{3};
 s.campaign=ClassicCampaignSessionContext{};s.campaign->misugi44d=std::uint8_t{0};
 s.campaign->reserves=std::array<FieldPlayerState,10>{};s.campaign->reserves->at(3)={32,17,0x3456};
 s.special_move_context=SpecialMoveSessionContext{};s.special_move_context->story_stage2b=std::uint8_t{3};
 s.special_move_context->flags448=std::uint8_t{0xa1};
 const auto period=step_match(r,{MatchInputKind::presentation_complete,5},c);
 if(period.unsupported)throw std::runtime_error("General pass period handoff rejected: "+period.diagnostic);
 require(period.state.session.phase==FieldSessionPhase::period_end && period.state.session.current.clock.extra_time==0 &&
  period.state.pass_stage==MatchPassStage::none && period.state.ball_fraction && period.state.ball_fraction->x==17 && period.state.ball_fraction->y==34,
  "General pass did not clear consumed adapters or preserve fractions at period end");
 require(period.state.session.lifecycle && period.state.session.lifecycle->period27==0 &&
  period.state.session.lifecycle->opening44f==0 && period.state.session.campaign &&
  period.state.session.campaign->misugi44d==0 && period.state.session.campaign->reserves &&
  period.state.session.campaign->reserves->at(3).stamina==0x3456 && period.state.session.special_move_context &&
  period.state.session.special_move_context->flags448==0xa1,
  "General pass period handoff dropped persistent lifecycle/campaign/special observations");
 opponent_area_shot_tests::roundtrip(period.state.session);
 const auto whistle=step_match(period.state,{MatchInputKind::tick,6},c);
 if(whistle.unsupported)throw std::runtime_error("General pass did not enter existing period driver: "+whistle.diagnostic);
 require(whistle.state.session.phase==FieldSessionPhase::observed_period_display && !whistle.events.empty() &&
  whistle.events[0].presentation.id==51,"General pass period end did not request original display51");
 std::cout<<"General pass session checks passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}


