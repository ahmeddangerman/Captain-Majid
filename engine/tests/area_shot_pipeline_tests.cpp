#include "captain/area_shot_pipeline.hpp"
#include "captain/match_runtime.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <iostream>
using namespace captain;
using namespace opponent_area_shot_tests;
namespace {
using Ram=std::array<std::uint8_t,2048>;
Ram decode(const std::string& hex) {
 require(hex.size()==4096,"Expected private 2048-byte RAM observation");Ram r{};
 for(unsigned n=0;n<r.size();++n)r[n]=static_cast<std::uint8_t>(std::stoul(hex.substr(2*n,2),nullptr,16));return r;
}
void project_pipeline(PhaseSessionState s) {
 const auto emit=[](auto v){std::cout<<+v<<' ';};const auto& f=s.current.field;
 emit(f.selected_defenders);for(auto id:s.scheduling->selected_ids)emit(id);
 emit(f.movement_region);emit(s.recovery->attack_subtype);emit(s.recovery->ball_variant);emit(s.recovery->x_jitter_control);
 if(s.shot_flight){emit(s.shot_flight->distance);emit(s.shot_flight->destination);emit(s.shot_flight->counter);emit(s.shot_flight->loose_ball);}
 else for(unsigned i=0;i<4;++i)emit(0);
 if(s.ball_trajectory){const auto& t=*s.ball_trajectory;emit(t.x);emit(t.y);emit(t.vx);emit(t.vy);emit(t.direction);emit(t.flags);}
 else for(unsigned i=0;i<6;++i)emit(0);
 if(s.keeper_decision){emit(s.keeper_decision->result_code);emit(s.keeper_decision->defense_action);emit(s.keeper_decision->defense_subtype);emit(s.keeper_decision->effect);}
 else for(unsigned i=0;i<4;++i)emit(0);
 emit(s.score->left_goals);emit(s.score->right_goals);emit(s.score->kickoff);
 s.area_contact.reset();projection(s,-1);
}
int oracle(int argc,char** argv) {
 require(argc==6,"Expected PACK VELOCITY CLEARANCE RACE --original");
 std::ifstream pf(argv[1],std::ios::binary),vf(argv[2],std::ios::binary),cf(argv[3]),rf(argv[4]);
 auto content=load_shot_content(pf);const auto velocity=read_ball_velocity_content(vf);
 CaptureClearanceContent clearance{};unsigned value;
 for(auto& xy:clearance.destinations)for(auto& v:xy){require(bool(cf>>value)&&value<256,"Invalid private clearance data");v=static_cast<std::uint8_t>(value);}
 require(bool(cf>>value)&&value<256,"Invalid private clearance distance");clearance.distance_adjustment=static_cast<std::uint8_t>(value);
 auto race=std::make_shared<ClearanceRaceContent>();for(auto& xy:race->speeds)require(bool(rf>>xy[0]>>xy[1]),"Invalid private race data");content.pass_race=race;
 MatchRuntimeState runtime{};runtime.mode=MatchTimingMode::original_backed;
 const bool use_runtime=std::string(argv[5])=="--runtime-original";
 PhaseSessionState state{};std::string command,hex;unsigned phase,ack,facing,motion,choice,team,y,flags;
 while(std::cin>>command) {
  if(command=="start") {
   std::cin>>phase>>hex;const auto r=decode(hex);state=captured(r);state.phase=static_cast<FieldSessionPhase>(phase);
   state.score=MatchScoreContext{r[0x28],r[0x29],r[0x629]};state.saved_ball_flight_flag=r[0x61b];
   state.current.field.teams={{{r[0x2c],r[0x2d]},{r[0x2e],r[0x2f]}}};
   state.scheduling->special_flags=r[0x44b];state.scheduling->field_cycle=r[0x613];state.scheduling->energy_cycle=r[0x618];
   runtime.session=state;runtime.last_sequence=0;roundtrip(state);continue;
  }
  require(command=="step","Unknown pipeline command");std::cin>>ack>>facing>>motion>>choice>>team>>y>>flags>>hex;
  const auto r=decode(hex);AreaShotPipelineInput in{};
  in.kind=ack?AreaShotPipelineInputKind::acknowledge:AreaShotPipelineInputKind::advance;
  in.presentation=AreaShotPresentationObservation{static_cast<std::uint8_t>(facing),static_cast<std::uint8_t>(motion)};
  in.position=AreaShotFlightPosition{r[0x634],r[0x636],static_cast<std::uint16_t>(word(r,0x639)),static_cast<std::uint16_t>(word(r,0x63b))};
  if(!state.current.field.selected_defenders)in.unopposed_defense_action=r[0x43d];
  in.random_values=std::array<std::uint8_t,2>{r[0xe2],r[0xe3]};
  in.keeper_action=static_cast<std::uint8_t>(choice);in.opponent_team=static_cast<std::uint8_t>(team);
  in.current_keeper_y=static_cast<std::uint8_t>(y);in.stunned_thresholds=std::array<std::uint8_t,2>{16,0};
  in.goal_presentation=KeeperGoalAcknowledgement{static_cast<std::uint8_t>(facing),static_cast<std::uint8_t>(motion),static_cast<std::uint8_t>(flags),0};
  if(use_runtime) {
   MatchContent match{};match.data=content;match.ball_velocity=velocity;if(!content.capture_clearance)match.area_shot_clearance=clearance;match.area_shot_observation=in;
   const auto stepped=step_match(runtime,{ack?MatchInputKind::presentation_complete:MatchInputKind::tick,runtime.last_sequence+1},match);
   if(stepped.unsupported)throw std::invalid_argument("Strict runtime pipeline rejected: "+stepped.diagnostic);
   runtime=stepped.state;state=runtime.session;
  } else state=step_area_shot_pipeline(state,in,{content,&velocity,&clearance}).state;
  roundtrip(state);project_pipeline(state);
 }
 return std::cin.eof()?0:2;
}
void catch_pipeline_units() {
 for(unsigned scenario=0;scenario<3;++scenario) {
 auto c=synthetic_content();c.movement->profiles.speeds.resize(1);c.movement->geometry.direction_thresholds.fill(65535);
 c.approach=ShotApproachContent{};c.approach->outer_distance.fill(2);c.approach->inner_distance.fill(3);c.approach->inner_distance_next=3;
 c.goalkeepers.skills.resize(1);c.goalkeepers.skills[0].fill(20);
 c.keeper.skill_selectors={25,26,25,28};c.keeper.strength_curve.fill(240);for(auto& moves:c.keeper.moves)moves={{0,0,10,0}};
 c.keeper_range=255;c.keeper_offset=128;c.keeper_thresholds=scenario==1?std::array<std::uint8_t,4>{0,0,0,0}:std::array<std::uint8_t,4>{255,254,253,0};c.punch_intervals.fill(8);
 BallVelocityContent velocity{};velocity.quarter_wave.fill(256);
 auto state=fixture();state.score=MatchScoreContext{};state.phase=FieldSessionPhase::keeper_area_prefix_done;state.current.field.selected_defenders=0;
 state.action->cursor=0;state.action->power=1;state.current.field.ball_x=52;state.current.field.ball_y=132;state.current.field.ball_cell=6;
 state.current.field.random_first=1;state.area_defender_cursor=0;state.scheduling->selected_ids.fill(0);state.area_defense->actions.fill(255);
 for(auto& player:state.current.field.roster)player={4,0,400};
 for(unsigned guard=0;guard<16 && state.phase!=FieldSessionPhase::keeper_possession && state.phase!=FieldSessionPhase::goal_kickoff_pending && state.phase!=FieldSessionPhase::recovered_owner && state.phase!=FieldSessionPhase::boundary_restart;++guard) {
  AreaShotPipelineInput in{};in.kind=area_shot_pipeline_needs_acknowledgement(state)?AreaShotPipelineInputKind::acknowledge:AreaShotPipelineInputKind::advance;
  in.presentation=AreaShotPresentationObservation{0,0};in.unopposed_defense_action=3;in.position=AreaShotFlightPosition{19,23,0,0};
  if(state.current.field.selected_defenders)in.unopposed_defense_action.reset();
  in.keeper_action=scenario==2?1:0;in.opponent_team=3;in.goal_presentation=KeeperGoalAcknowledgement{0,0,0,0};
  state=step_area_shot_pipeline(state,in,{c,&velocity}).state;roundtrip(state);
 }
 if(scenario==1) {
  require(state.phase==FieldSessionPhase::goal_kickoff_pending && state.score->right_goals==1 && state.score->kickoff==4,
   "Synthetic contiguous goal lost its one score increment or kickoff handoff");continue;
 }
 if(scenario==2) {
  require(state.phase==FieldSessionPhase::recovered_owner || state.phase==FieldSessionPhase::boundary_restart,
   "Synthetic contiguous punch lost its recovery/restart handoff");continue;
 }
 require(state.phase==FieldSessionPhase::keeper_possession,"Synthetic contiguous keeper catch did not finish");
 auto absent=AreaShotPipelineInput{};
 state.kickoff_formation=KickoffFormationContext{{124,132}};
 rejects_unchanged(state,[&]{step_area_shot_pipeline(state,absent,{c});});
 absent.current_keeper_y=139;
 const auto outlet=step_area_shot_pipeline(state,absent,{c});
 require(outlet.state.current.field.ball_y==139 && outlet.outlet_recipient && outlet.state.action->action==1,
  "Pipeline outlet inferred historical keeper Y or lost explicit recipient");roundtrip(outlet.state);
 rejects_unchanged(outlet.state,[&]{step_area_shot_pipeline(outlet.state,absent,{c});});
 }
}
void strict_clock_random_units() {
 auto c=synthetic_content();c.movement->profiles.speeds.resize(1);
 c.movement->geometry.direction_thresholds.fill(65535);
 c.area_prefix_elapsed->at(0)=2;c.contact->keeper_elapsed[7]=2;
 auto prefix=fixture();for(auto& player:prefix.current.field.roster)player={4,0,400};
 const auto skipped=step_area_shot_pipeline(prefix,{}, {c}).state;
 const auto compared=step_area_shot_pipeline(skipped,{}, {c}).state;
 prefix.phase=FieldSessionPhase::keeper_area_prefix_done;
 prefix.current.field.selected_defenders=0;prefix.area_defender_cursor=0;
 prefix.scheduling->selected_ids.fill(0);prefix.area_defense->actions.fill(255);prefix.action->cursor=0;
 const auto dispatched=step_area_shot_pipeline(prefix,{}, {c}).state;
 const auto continuation=step_area_shot_pipeline(dispatched,{}, {c}).state;
 for(auto source:{compared,prefix,continuation}) {
  source.current.clock.remaining=1;source.current.clock.extra_time=0;
  source.current.field.random_first=0;
  MatchRuntimeState runtime{};runtime.session=source;runtime.mode=MatchTimingMode::original_backed;
  MatchContent content{};content.data=c;content.area_shot_observation=AreaShotPipelineInput{};
  auto& observation=*content.area_shot_observation;
  observation.presentation=AreaShotPresentationObservation{0,0};observation.unopposed_defense_action=3;
  const auto kind=area_shot_pipeline_needs_acknowledgement(source)?MatchInputKind::presentation_complete:MatchInputKind::tick;
  const auto before=bytes(runtime.session);
  const auto unknown=step_match(runtime,{kind,1},content);
  require(unknown.unsupported==UnsupportedCapability::timing && bytes(unknown.state.session)==before,
   "Strict zero-crossing clock accepted unknown added-time random provenance");
  observation.random_values=std::array<std::uint8_t,2>{0,0};
  const auto low=step_match(runtime,{kind,1},content);
  require(!low.unsupported && low.state.session.current.clock.remaining==0 && low.state.session.current.clock.extra_time==0,
   "Explicit low E2 clock observation did not suppress added time");
  observation.random_values=std::array<std::uint8_t,2>{128,0};
  const auto high=step_match(runtime,{kind,1},content);
  require(!high.unsupported && high.state.session.current.clock.remaining==0 && high.state.session.current.clock.extra_time==12,
   "Explicit high E2 clock observation did not select original added time");
  require(bytes(runtime.session)==before,"Clock observation mutated its strict source");
 }
}
void pipeline_units() {
 auto c=synthetic_content();c.movement->profiles.speeds.resize(1);c.movement->geometry.direction_thresholds.fill(65535);
 auto s=fixture();for(auto& p:s.current.field.roster)p={4,0,400};const auto old=bytes(s);
 const auto skipped=step_area_shot_pipeline(s,{}, {c});
 require(skipped.state.phase==FieldSessionPhase::keeper_area_defender_next && bytes(s)==old,"Pipeline skipped slot or input atomicity differs");
 roundtrip(skipped.state);
 const auto compared=step_area_shot_pipeline(skipped.state,{}, {c}).state;
 require(compared.phase==FieldSessionPhase::keeper_area_defender_compared,"Pipeline did not compare its next field defender");
 const auto clocked=step_area_shot_pipeline(compared,{}, {c}).state;
 rejects_unchanged(clocked,[&]{step_area_shot_pipeline(clocked,{}, {c});});
 AreaShotPipelineInput ack{};ack.kind=AreaShotPipelineInputKind::acknowledge;
 rejects_unchanged(clocked,[&]{step_area_shot_pipeline(clocked,ack,{c});});
 ack.presentation=AreaShotPresentationObservation{0,0};
 const auto shown=step_area_shot_pipeline(clocked,ack,{c}).state;
 const auto finished=step_area_shot_pipeline(shown,{}, {c}).state;
 require(finished.phase==FieldSessionPhase::keeper_area_terminal_result,"Pipeline result3 terminal entry differs");
 AreaShotPipelineInput position{};position.position=AreaShotFlightPosition{3,7,0,0};
 const auto terminal=step_area_shot_pipeline(finished,position,{c}).state;
 require(terminal.phase==FieldSessionPhase::selected_defense_animation,"Pipeline failed to dispatch defender deflection");roundtrip(terminal);
 // Runtime fallback must be accessible without an opt-in content profile.
 MatchRuntimeState r{};r.session=s;r.mode=MatchTimingMode::provisional_demo;r.demo_rng=1234567;
 MatchContent content{};content.data=c;
 const auto runtime=step_match(r,{MatchInputKind::tick,1},content);
 require(!runtime.unsupported && runtime.state.session.phase==FieldSessionPhase::keeper_area_defender_next &&
  !runtime.state.random_values_known && !runtime.state.random_index,"General provisional runtime rejected an ordinary skipped slot");
 // Strict mode requires caller observations and must not silently reuse demo state.
 r.mode=MatchTimingMode::original_backed;
 const auto rejected=step_match(r,{MatchInputKind::tick,1},content);
 require(rejected.unsupported.has_value() && bytes(rejected.state.session)==bytes(r.session),"Strict runtime invented an observation");
 content.area_shot_observation=AreaShotPipelineInput{};
 const auto strict=step_match(r,{MatchInputKind::tick,1},content);
 require(!strict.unsupported && bytes(strict.state.session)==bytes(skipped.state),"Explicit strict runtime differs from the pure pipeline");
 r.session=skipped.state;
 const auto unknown=step_match(r,{MatchInputKind::tick,1},content);
 require(unknown.unsupported==UnsupportedCapability::timing && bytes(unknown.state.session)==bytes(r.session),
  "Empty observation bypassed strict comparison random provenance");
 content.area_shot_observation->random_values=std::array<std::uint8_t,2>{64,64};
 const auto known=step_match(r,{MatchInputKind::tick,1},content);
 require(!known.unsupported && bytes(known.state.session)==bytes(compared),"Explicit frozen original random sample differs");
 content.area_shot_observation->random_values.reset();r.random_values_known=true;
 require(!step_match(r,{MatchInputKind::tick,1},content).unsupported,"Known original random projection rejected");

}
}
int main(int argc,char** argv){try{if(argc>1)return oracle(argc,argv);pipeline_units();catch_pipeline_units();strict_clock_random_units();std::cout<<"General area-shot pipeline checks passed\n";return 0;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}





