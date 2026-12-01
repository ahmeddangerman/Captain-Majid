#include "captain/field_encounter_session.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include <sstream>
#include "captain/defender_selection.hpp"
#include <stdexcept>
#include <iostream>
using namespace captain;
static void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){try {
 {
  FieldPhaseState f{};f.ball_owner=5;
  for(unsigned id=1;id<=10;++id){auto& m=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];m.x=100u<<8;m.y=120u<<8;m.status=static_cast<std::uint8_t>(id*17);}
  const auto partners=field_one_two_partners(f);
  require(partners==std::vector<std::uint8_t>{1,2,3,4,6,7,8,9,10},"One-two picker truncated or filtered the original nine ordered partners");
  f.motion[field_motion_index(1)].x=120u<<8;f.motion[field_motion_index(2)].y=100u<<8;
  require(field_one_two_partners(f)==std::vector<std::uint8_t>{3,4,6,7,8,9,10},"One-two picker admitted the excluded twenty-pixel box edge");
 }
 for(unsigned side:{0u,11u}) {
  PhaseSessionState s{};s.phase=FieldSessionPhase::field_attack_prepared;
  s.action=ActionContext{};s.control=ControlContext{};s.control->controlled_player=1;s.recovery=RecoveryContext{};
  s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{};
  s.current.clock.remaining=137;s.current.field.ball_x=100;s.current.field.ball_y=120;
  s.current.field.ball_cell=field_cell_at(100,120);
  for(auto& player:s.current.field.motion){player.x=100u<<8;player.y=120u<<8;}
  for(auto& player:s.current.field.roster)player={4,0,400};
  s.current.field.side=static_cast<std::uint8_t>(side);s.current.field.ball_owner=static_cast<std::uint8_t>(side+7);
  s.current.field.selected_defenders=2;s.scheduling->selected_ids=side?std::array<std::uint8_t,5>{1,4,0,0,0}:std::array<std::uint8_t,5>{12,17,0,0,0};
  s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={0,2,255,255,255};
  s.current.field.random_first=13;s.area_defender_cursor=5;s.area_sequence_result=3;s.action->action=2;
  const auto original=s;const auto initialized=initialize_field_encounter_prefix(s);
  require(initialized.state.phase==FieldSessionPhase::field_contact_ready && initialized.state.area_defender_cursor==0 &&
   initialized.state.control->last_carrier_cell==1,"General non-skip field prefix did not initialize at805F..8071");
  require(s.area_defender_cursor==original.area_defender_cursor && s.area_sequence_result==original.area_sequence_result &&
   initialized.state.current.clock.remaining==s.current.clock.remaining,"Field prefix initialization changed input or advanced contact clock");
 }
 // A real non-skip external menu must use canonical choices and saved UI projection.
 MatchRuntimeState runtime{};runtime.mode=MatchTimingMode::provisional_demo;runtime.demo_rng=123;
 auto& menu_state=runtime.session;menu_state.phase=FieldSessionPhase::field_contact_pending;
 menu_state.action=ActionContext{};menu_state.action->action=2;menu_state.control=ControlContext{};menu_state.control->controlled_player=1;
 menu_state.recovery=RecoveryContext{};menu_state.recovery->ball_variant=2;menu_state.scheduling=SchedulingContext{};
 menu_state.experience=ExperienceState{};menu_state.score=MatchScoreContext{};menu_state.area_defender_cursor=5;menu_state.area_sequence_result=3;
 auto& field=menu_state.current.field;field.side=11;field.ball_owner=17;field.ball_x=100;field.ball_y=120;field.ball_cell=field_cell_at(100,120);
 field.selected_defenders=1;menu_state.scheduling->selected_ids={1,0,0,0,0};menu_state.current.clock.remaining=139;
 for(auto& player:field.roster)player={4,0,400};for(auto& player:field.motion){player.x=100u<<8;player.y=120u<<8;}
 MatchContent content{};content.data=ShotContent{};content.data->field_encounter_comparison=FieldEncounterComparisonContent{};
 content.data->field_encounter_flow=FieldEncounterFlowContent{};content.data->area_defense_menu=AreaDefenseMenuContent{};
 auto& menu=*content.data->area_defense_menu;menu.directions[0]={2,1,0,6};menu.field_icons=std::array<std::uint8_t,7>{1,2,3,4,5,6,7};
 menu.titles={21,22,23};menu.special_options=AreaDefenseSpecialOptions{};menu.special_options->field_action2.resize(24);
 const auto opened=step_match(runtime,{MatchInputKind::presentation_complete,1},content);
 require(!opened.unsupported && opened.state.session.phase==FieldSessionPhase::field_contact_pending && opened.state.defense_menu &&
  opened.state.session.human_defense_choices && opened.state.session.recovery->ball_variant==0 &&
  opened.state.session.area_defender_cursor==5 && opened.state.session.area_sequence_result==3,
  "General field defensive entry did not create canonical choices while preserving inactive residue");
 const auto direction=step_match(opened.state,{MatchInputKind::tick,2,1,1},content);
 require(!direction.unsupported && direction.state.defense_menu->poll.defense.actions[0]==2 &&
  direction.state.session.human_defense_choices->actions[0]==2,"General field menu ignored its content-defined non-skip direction");
 const auto confirmed=step_match(direction.state,{MatchInputKind::tick,3,128,128},content);
 require(!confirmed.unsupported && confirmed.state.defense_menu->stage==MatchDefenseStage::choice_confirmed,
  "General field menu did not retain its confirmed non-skip choice");
 auto special=content;special.data->area_defense_menu->special_options->field_action2[4]=AreaDefenseSpecialOption{1,std::nullopt};
 const auto blocked=step_match(confirmed.state,{MatchInputKind::tick,4},special);
 require(blocked.unsupported && blocked.state.last_sequence==confirmed.state.last_sequence &&
  blocked.state.demo_rng==confirmed.state.demo_rng && blocked.state.defense_menu->poll.cursor==0,
  "A pending defensive special chooser changed the ordinary field input");
 const auto registered=step_match(confirmed.state,{MatchInputKind::tick,4},content);
 require(!registered.unsupported && registered.state.defense_menu->poll.cursor==1 &&
  registered.state.session.human_defense_choices->actions[0]==2 && registered.state.session.human_defense_choices->subtypes[0]==0,
  "General field defensive registration remains skip-only");
 MatchContentIdentity identity{};identity[0]=1;std::ostringstream saved(std::ios::binary);write_match_save(saved,registered.state,identity);
 std::istringstream saved_input(saved.str(),std::ios::binary);const auto restored=load_match_save(saved_input,identity);
 std::ostringstream again(std::ios::binary);write_match_save(again,restored,identity);
 require(saved.str()==again.str(),"General field menu changed its canonical/UI choices on reload");
 auto known=registered.state;known.mode=MatchTimingMode::original_backed;known.demo_rng=0;
 known.home_keeper_y=std::uint8_t{109};known.home_keeper_y_tracked=true;
 require(supports_tracked_home_keeper_y(known),"An authentic current keeper-Y capture was rejected by timing/coordinate profiles");
 {
  auto human=known;human.random_values_known=true;human.defense_menu.reset();human.session.human_defense_choices.reset();
  human.session.current.field.side=0;human.session.current.field.ball_owner=5;human.session.scheduling->selected_ids={12,0,0,0,0};
  auto c=content;c.data->action_menu=ActionMenuContent{};
  const auto blocked_home=step_match(human,{MatchInputKind::tick,human.last_sequence+1},c);
  require(blocked_home.unsupported==UnsupportedCapability::presentation && blocked_home.state.last_sequence==human.last_sequence,
   "Strict home field opening fabricated a completed menu presentation");
  c.field_encounter_observation=FieldEncounterObservation{};
  c.field_encounter_observation->presentation=FieldEncounterPresentation{64,3,std::uint8_t{7}};
  const auto captured=step_match(human,{MatchInputKind::tick,human.last_sequence+1},c);
  require(!captured.unsupported && captured.state.session.phase==FieldSessionPhase::human_action_menu &&
   captured.state.session.control->facing==64 && captured.state.session.control->motion_requested==3 &&
   (captured.state.session.experience->totals[10]>>8)==7 && !captured.state.random_values_known,"Strict home menu overwrote its authentic presentation result or retained stale script RNG provenance");
 }
 {
  auto shot=registered.state;auto& s=shot.session;s.phase=FieldSessionPhase::keeper_presentation_pending;
  shot.defense_menu.reset();s.action->action=0;s.action->cursor=0;s.action->menu_route=0;
  s.current.field.ball_x=52;s.current.field.ball_y=124;s.current.field.ball_cell=5;s.current.field.selected_defenders=1;
  s.scheduling->selected_ids.fill(0);s.saved_ball_flight_flag=0;s.recovery->opposing_player=0;
  s.shot_flight=ShotFlightContext{0,5,255,false};s.ball_trajectory=BallTrajectoryContext{52u<<8,124u<<8,0,0,0,0};
  auto c=content;c.data->action_menu=ActionMenuContent{};
  c.data->action_menu->keeper_directions=std::array<std::uint8_t,4>{0,1,255,255};
  c.data->action_menu->keeper_icons=std::array<std::uint8_t,2>{10,11};
  const auto opened_keeper=step_match(shot,{MatchInputKind::presentation_complete,shot.last_sequence+1},c);
  require(!opened_keeper.unsupported && opened_keeper.state.session.action->menu_route==4,
   "Field-origin shot did not enter the real human goalkeeper menu");
  const auto selected_keeper=step_match(opened_keeper.state,{MatchInputKind::tick,opened_keeper.state.last_sequence+1,2,2},c);
  require(!selected_keeper.unsupported && selected_keeper.state.retained_defense_action==1 &&
   (selected_keeper.state.session.action->cursor&128u),"Field-origin keeper menu ignored its ordinary punch direction");
  auto prepared=shot;prepared.session.phase=FieldSessionPhase::field_action_handoff;
  prepared.session.current.field.selected_defenders=0;prepared.session.shot_flight.reset();prepared.session.ball_trajectory.reset();
  prepared.session.control->last_carrier_cell=128;prepared.ball_fraction=MatchBallFraction{91,37};
  const auto approach=step_match(prepared,{MatchInputKind::tick,prepared.last_sequence+1},c);
  require(!approach.unsupported && approach.state.session.phase==FieldSessionPhase::shot_approach_ready &&
   approach.state.ball_fraction && approach.state.ball_fraction->x==91 && approach.state.ball_fraction->y==37,
   "A non-flight field handoff discarded authentic ball fractions beforeDD0B");
  prepared.ball_fraction.reset();auto observed_position=c;observed_position.field_encounter_observation=FieldEncounterObservation{};
  observed_position.field_encounter_observation->position=AreaShotFlightPosition{91,37,0,0};
  const auto positioned=step_match(prepared,{MatchInputKind::tick,prepared.last_sequence+1},observed_position);
  require(!positioned.unsupported && positioned.state.ball_fraction && positioned.state.ball_fraction->x==91 &&
   positioned.state.ball_fraction->y==37,"An explicit current ball-position observation did not establish its low bytes");
 }
 {
  auto strict=known;strict.defense_menu.reset();strict.session.phase=FieldSessionPhase::field_attack_prepared;
  strict.random_values_known=false;const auto blocked_rng=step_match(strict,{MatchInputKind::tick,strict.last_sequence+1},content);
  require(blocked_rng.unsupported==UnsupportedCapability::random_state && blocked_rng.state.last_sequence==strict.last_sequence,
   "Strict field prefix initialization consumed unknown E2");
  auto observed=content;observed.field_encounter_observation=FieldEncounterObservation{};
  observed.field_encounter_observation->random_values=std::array<std::uint8_t,2>{13,3};
  const auto initialized=step_match(strict,{MatchInputKind::tick,strict.last_sequence+1},observed);
  require(!initialized.unsupported && initialized.state.session.phase==FieldSessionPhase::field_contact_ready &&
   initialized.state.home_keeper_y==109 && initialized.state.home_keeper_y_tracked,
   "Explicit strict prefix sampling lost current keeper position");
  strict.home_keeper_y.reset();strict.home_keeper_y_tracked=false;
  const auto unknown=step_match(strict,{MatchInputKind::tick,strict.last_sequence+1},observed);
  require(!unknown.unsupported && !unknown.state.home_keeper_y && !unknown.state.home_keeper_y_tracked,
   "A field operation reconstructed an unknown current keeper coordinate");
 }
 {
  auto full=known;auto& s=full.session;s.current.field.selected_defenders=4;s.scheduling->selected_ids={1,2,3,4,0};
  s.action->cursor=4;full.defense_menu->defender_count=4;full.defense_menu->poll.cursor=4;
  for(unsigned i=0;i<4;++i){full.defense_menu->poll.defense.actions[i]=6;s.human_defense_choices->actions[i]=6;}
  full.retained_defense_action=std::uint8_t{6};
  const MatchInput input{MatchInputKind::tick,full.last_sequence+1,1,1};
  require(step_match(full,input,content).unsupported.has_value(),"Strict full prefix invented the unused selected-player byte");
  auto observed=content;observed.field_encounter_observation=FieldEncounterObservation{};
  observed.field_encounter_observation->full_prefix_raw_player=std::uint8_t{7};
  require(step_match(full,input,observed).unsupported.has_value(),"Strict count4 invented its raw060F scratch choice");
  observed.field_encounter_observation->fifth_raw_choice=std::uint8_t{255};
  const auto written=step_match(full,input,observed);
  require(!written.unsupported && written.state.session.human_defense_choices->actions[4]==2 &&
   written.state.session.scheduling->selected_ids[4]==0,"Strict field scratch write changed padding or omitted observed060F");
 }
 {
  auto r=runtime;r.defense_menu.reset();r.session.phase=FieldSessionPhase::attack_choice_pending;
  r.session.current.field.side=0;r.session.current.field.ball_owner=5;r.session.current.field.selected_defenders=0;
  r.session.scheduling->selected_ids.fill(0);r.session.action->action=3;r.session.recovery->ball_variant=0;
  r.session.area_defender_cursor=4;r.session.area_sequence_result=2;
  auto c=content;c.data->ai_field_choice=AiFieldChoiceContent{};
  c.data->field_encounter_one_two_options=std::array<std::uint8_t,118>{};c.data->field_encounter_one_two_options->fill(1);
  c.data->attack.moves[3].push_back({0,0,5,24});
  const auto opened_partner=step_match(r,{MatchInputKind::tick,1},c);
  require(!opened_partner.unsupported && opened_partner.state.session.phase==FieldSessionPhase::field_one_two_partner &&
   opened_partner.state.target_chooser && opened_partner.state.session.area_ai_target->recipient==1,
   "Human one-two did not open the actual full-list chooser");
  auto chosen=opened_partner.state;
  for(unsigned cursor=0;cursor<9;++cursor) {
   const auto view=match_teammate_target_view(chosen);
   require(view && view->count==(cursor<8?4:1) && view->index==cursor%4 &&
    view->ids[view->index]==chosen.session.area_ai_target->recipient,"One-two display page lost its full-list global cursor");
   std::ostringstream bytes(std::ios::binary);write_match_save(bytes,chosen,identity);
   std::istringstream reload(bytes.str(),std::ios::binary);chosen=load_match_save(reload,identity);
   const auto right=step_match(chosen,{MatchInputKind::tick,chosen.last_sequence+1,1,1},c);
   require(!right.unsupported,"One-two failed to move through its ninth partner");chosen=right.state;
  }
  require(chosen.target_chooser->index==0 && chosen.session.area_ai_target->recipient==1,"One-two right wrap differs from its original full list");
  const auto left=step_match(chosen,{MatchInputKind::tick,chosen.last_sequence+1,2,2},c);
  require(!left.unsupported && left.state.target_chooser->index==8 && left.state.session.area_ai_target->recipient==10,
   "One-two left wrap truncated the ninth partner");
  const auto cancel=step_match(left.state,{MatchInputKind::tick,left.state.last_sequence+1,64,64},c);
  require(!cancel.unsupported && cancel.state.session.phase==FieldSessionPhase::human_action_menu &&
   !cancel.state.target_chooser && !cancel.state.session.area_ai_target && cancel.state.session.current.clock.remaining==r.session.current.clock.remaining,
   "One-two cancel charged a field preparation or lost the human menu");
  auto empty=r;for(unsigned id=1;id<=10;++id)if(id!=5){auto& m=empty.session.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];m.x=180u<<8;m.y=160u<<8;}
  const auto unavailable=step_match(empty,{MatchInputKind::tick,1},c);
  require(!unavailable.unsupported && unavailable.state.session.phase==FieldSessionPhase::field_one_two_partner &&
   !unavailable.state.session.area_ai_target && unavailable.events.size()==1 && unavailable.events[0].presentation.id==17,
   "An empty one-two partner list did not retain the genuine display17 input boundary");
  for(const auto button:{std::uint8_t{64},std::uint8_t{128}}) {
   const auto back=step_match(unavailable.state,{MatchInputKind::tick,2,button,button},c);
   require(!back.unsupported && back.state.session.phase==FieldSessionPhase::human_action_menu &&
    back.state.session.current.field.roster[5].stamina==r.session.current.field.roster[5].stamina,
    "No-partner A/B did not return without a stamina charge");
  }
 }
 std::cout<<"Field encounter session checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
