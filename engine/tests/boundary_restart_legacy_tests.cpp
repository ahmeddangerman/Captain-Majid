#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/defender_selection.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace captain;
static void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
static PhaseSessionState legacy(FieldSessionPhase phase) {
 PhaseSessionState s{};s.phase=phase;s.action=ActionContext{};s.action->menu_route=4;s.action->cursor=7;
 s.control=ControlContext{};s.control->controlled_player=1;s.recovery=RecoveryContext{};
 s.scheduling=SchedulingContext{};s.experience=ExperienceState{};s.score=MatchScoreContext{9,4,0};
 auto& f=s.current.field;f.side=11;f.ball_owner=14;f.ball_x=32;f.ball_y=148;f.ball_cell=255;
 s.current.clock.remaining=91;
 for(auto& p:f.roster)p={4,0,400};for(auto& p:f.motion){p.x=100u<<8;p.y=132u<<8;}
 if(phase>=FieldSessionPhase::player21_corner_taker_chosen) {
  f.ball_owner=20;s.action->action=1;s.recovery->attack_subtype=1;
 }
 if(phase>=FieldSessionPhase::player21_corner_formation_placed) {
  f.ball_x=52;f.ball_y=84;f.ball_cell=0;
  auto& taker=f.motion[field_motion_index(f.ball_owner)];taker.x=52u<<8;taker.y=84u<<8;
 }
 if(phase==FieldSessionPhase::player21_corner_clocked){s.current.clock.remaining=73;f.elapsed=18;}
 return s;
}
static void structural_old_stages_roundtrip_without_coordinate_or_clock_profiles() {
 for(const auto phase:{FieldSessionPhase::player21_corner_position_selected,FieldSessionPhase::player21_corner_taker_chosen,
     FieldSessionPhase::player21_corner_formation_placed,FieldSessionPhase::player21_corner_clocked}) {
  const auto s=legacy(phase);validate_phase_session(s);
  std::ostringstream bytes(std::ios::binary);write_phase_session(bytes,s);
  std::istringstream input(bytes.str(),std::ios::binary);const auto loaded=load_phase_session(input);
  std::ostringstream again(std::ios::binary);write_phase_session(again,loaded);
  require(bytes.str()==again.str(),"Legacy corner reader rewrote valid inactive fields");
  if(phase==FieldSessionPhase::player21_corner_taker_chosen || phase==FieldSessionPhase::player21_corner_formation_placed)
   require(loaded.recovery->attack_subtype==1,"Reading a legacy intermediate corner erased retained subtype1");
 }
}
static void execution_requires_the_actual_provider_and_current_selector() {
 auto data=opponent_area_shot_tests::synthetic_content();
 MatchRuntimeState state{};state.session=legacy(FieldSessionPhase::player21_corner_position_selected);
 state.mode=MatchTimingMode::provisional_demo;state.demo_rng=1;
 MatchContent missing{};missing.data=data;
 const auto rejected=step_match(state,{MatchInputKind::tick,1},missing);
 require(rejected.unsupported==UnsupportedCapability::content && !rejected.state.last_sequence &&
  rejected.state.session.current.field.ball_owner==14,"Legacy corner invented absent TEAM selector data or mutated rejection");
 data.boundary_restart=BoundaryRestartContent{};auto& b=*data.boundary_restart;
 b.throw_in_takers.fill(1);for(auto& row:b.taker_navigation)row.fill(1);
 b.corner_team_flags=160;b.corner_action_row=30;b.corner_recipient_row=31;b.corner_action_choices.fill(34);
 data.ai_area_choice=AiAreaChoiceContent{};data.ai_area_choice->recipient_rows.resize(48);
 data.ai_area_choice->recipient_rows[31].fill(8);
 auto keeper=std::make_shared<AiKeeperContent>();keeper->team_id=4;data.ai_keeper_choice=keeper;
 MatchContent supplied{};supplied.data=data;
 const auto selected=step_match(state,{MatchInputKind::tick,1},supplied);
 require(!selected.unsupported && selected.state.session.phase==FieldSessionPhase::player21_corner_taker_chosen &&
  selected.state.session.current.field.ball_owner==20 && selected.state.session.action->action==1 &&
  !selected.state.session.recovery->attack_subtype && !selected.state.session.boundary_restart &&
  !selected.state.session.area_ai_target,"Legacy adapter lost actual selector or changed its serialized event cadence");
 auto outside=state;outside.session.phase=FieldSessionPhase::boundary_restart;
 outside.session.recovery->ball_variant=2;outside.session.current.field.keepers[0].penalty=7;
 const auto modern=step_match(outside,{MatchInputKind::tick,1},supplied);
 require(!modern.unsupported && modern.state.session.phase==FieldSessionPhase::restart_options_pending &&
  modern.state.session.boundary_restart && modern.state.session.current.field.keepers[0].penalty==0,
  "New boundary execution still depends on a sampled coordinate or missed actual keeper+7 cleanup");
 auto explicit_legacy=supplied;explicit_legacy.restart_execution_provider=RestartExecutionProvider{};
 explicit_legacy.restart_execution_provider->restart=b;
 explicit_legacy.restart_execution_provider->selected_team=data.ai_keeper_choice->team_id;
 explicit_legacy.data->boundary_restart.reset();
 const auto compatible=step_match(outside,{MatchInputKind::tick,1},explicit_legacy);
 require(!compatible.unsupported && compatible.state.session.phase==FieldSessionPhase::player21_corner_setup &&
  !compatible.state.session.boundary_restart && compatible.state.session.current.field.keepers[0].penalty==0,
  "Explicit old-content execution lost its declared legacy event cadence or original cleanup");
}
int main(){try {
 structural_old_stages_roundtrip_without_coordinate_or_clock_profiles();
 execution_requires_the_actual_provider_and_current_selector();
 std::cout<<"PASS boundary_restart_legacy_tests\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
