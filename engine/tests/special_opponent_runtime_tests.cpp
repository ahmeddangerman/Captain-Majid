#include "captain/opponent_area_shot_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_client.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
void require(bool value,const std::string& why){if(!value)throw std::runtime_error(why);}
std::string bytes(const MatchRuntimeState& m) {
 MatchContentIdentity id{};id[0]=29;std::ostringstream out(std::ios::binary);write_match_save(out,m,id);return out.str();
}
MatchRuntimeState reload(const MatchRuntimeState& m) {
 const auto expected=bytes(m);MatchContentIdentity id{};id[0]=29;
 std::istringstream full(expected,std::ios::binary);auto restored=load_match_save(full,id);
 require(bytes(restored)==expected,"Opponent runtime full codec changed bytes");
 std::ostringstream phase(std::ios::binary);write_phase_session(phase,restored.session);
 std::istringstream saved(phase.str(),std::ios::binary);restored.session=load_phase_session(saved);
 require(bytes(restored)==expected,"Opponent runtime phase codec changed outer state");return restored;
}
MatchContent content() {
 MatchContent c{};c.data=ShotContent{};auto& d=*c.data;
 d.field_encounter_comparison=FieldEncounterComparisonContent{};d.field_encounter_flow=FieldEncounterFlowContent{};
 d.movement=FieldPhaseContent{};d.movement->profiles.speeds.push_back({0,0});
 d.movement->geometry.direction_thresholds.fill(65535);
 for(auto& row:d.movement->targets.on_ball)row.fill(240);
 for(auto& row:d.movement->targets.off_ball)row.fill(240);
 d.pass_race=std::make_shared<ClearanceRaceContent>();
 d.capture_clearance=CaptureClearanceContent{};d.capture_clearance->destinations.fill({108,124});
 d.capture_clearance->distance_adjustment=2;return c;
}
MatchRuntimeState source(std::uint8_t code,bool hdc,std::uint8_t variant=1) {
 MatchRuntimeState m{};m.mode=MatchTimingMode::original_backed;m.retained_defense_action=std::uint8_t{3};
 m.ball_fraction=MatchBallFraction{17,211};auto& s=m.session;
 s.phase=code==2?FieldSessionPhase::ball_recovery:FieldSessionPhase::selected_defense_animation;
 s.action=ActionContext{};s.action->menu_route=1;s.action->power=80;s.action->move_effect=252;s.action->move_flags=4;
 s.recovery=RecoveryContext{};s.recovery->attack_subtype=variant==1?16:15;s.recovery->ball_variant=variant;s.recovery->opposing_player=2;
 s.control=ControlContext{};s.control->controlled_player=1;
 s.scheduling=SchedulingContext{};s.scheduling->selected_ids={0,1,2,3,0};
 s.keeper_area=KeeperAreaContext{};s.area_defense=KeeperAreaDefenseContext{};
 s.area_defense->actions={4,5,3,6};s.area_defense->subtypes={0,0,0,0};
 s.experience=ExperienceState{};s.score=MatchScoreContext{};s.area_defender_cursor=2;s.area_sequence_result=code;
 s.area_contact=AreaContactContext{2,3,0,0,40,20,20,5,128,code,false};
 s.special_move_context=SpecialMoveSessionContext{};auto& aliases=*s.special_move_context;
 aliases.story_stage2b=std::uint8_t{33};aliases.flags448=std::uint8_t{0};aliases.cursor622=std::uint8_t{7};
 aliases.move_cost43f=std::uint16_t{20};aliases.defense_effect445=std::uint8_t{0};aliases.defense_subtype43e=std::uint8_t{0};
 if(hdc) {
  s.human_defense_choices=HumanDefenseChoices{};
  for(unsigned i=0;i<4;++i){s.human_defense_choices->actions[i]=s.area_defense->actions[i];s.human_defense_choices->subtypes[i]=s.area_defense->subtypes[i];}
  s.human_defense_choices->actions[4]=0;s.human_defense_choices->subtypes[4]=27;
 }
 auto& f=s.current.field;f.side=11;f.ball_owner=12;f.ball_x=108;f.ball_y=124;f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=4;
 for(auto& p:f.roster)p={2,0,400};
 for(auto& p:f.motion){p.x=static_cast<std::uint16_t>((60u<<8)|17u);p.y=static_cast<std::uint16_t>((124u<<8)|211u);}
 auto& preferred=f.motion[field_motion_index(1)];preferred.x=static_cast<std::uint16_t>((180u<<8)|9u);preferred.y=static_cast<std::uint16_t>((84u<<8)|13u);
 s.current.clock.remaining=137;return reload(m);
}
MatchContent observed(const MatchContent& c,std::uint8_t first=0,std::uint8_t second=0) {
 auto out=c;out.field_encounter_observation=FieldEncounterObservation{};
 out.field_encounter_observation->random_values=std::array<std::uint8_t,2>{first,second};
 out.field_encounter_observation->movement_motion532=std::uint8_t{0};return out;
}
MatchStepResult accepted(const MatchRuntimeState& m,const MatchContent& c) {
 const auto input=client_input(m,0,0);auto result=step_match(m,input,c);
 require(!result.unsupported,"Opponent runtime phase "+std::to_string(static_cast<unsigned>(m.session.phase))+": "+result.diagnostic);
 result.state=reload(result.state);return result;
}
void rejects(const MatchRuntimeState& m,const MatchContent& c) {
 const auto before=bytes(reload(m));const auto result=step_match(m,client_input(m,0,0),c);
 require(result.unsupported.has_value(),"Opponent runtime missing strict observation was accepted");
 require(bytes(result.state)==before && bytes(m)==before,"Opponent rejected step changed full-match bytes");
}
bool script(const MatchStepResult& r,std::uint8_t id) {
 for(const auto& event:r.events)if(event.presentation.kind==ControlPresentationKind::script && event.presentation.id==id)return true;return false;
}
void invariant(const MatchRuntimeState& m,const MatchRuntimeState& start,bool controlled=false) {
 const auto& s=m.session;const auto& old=start.session;
 require(!s.shot_flight && !s.ball_trajectory,"Opponent tail fabricated a trajectory");
 require(m.ball_fraction && m.ball_fraction->x==17 && m.ball_fraction->y==211,"Opponent tail erased outer fractions");
 require(s.current.clock.remaining==137 && s.experience->totals==old.experience->totals && s.action->power==80,
  "Opponent tail repeated time, reward or power loss");
 for(unsigned i=0;i<s.current.field.roster.size();++i)require(s.current.field.roster[i].stamina==400,"Opponent tail repeated a debit");
 require(bool(s.human_defense_choices)==bool(old.human_defense_choices),"Opponent tail manufactured or erased optional HDC");
 if(old.human_defense_choices)require(s.human_defense_choices->actions==old.human_defense_choices->actions &&
  s.human_defense_choices->subtypes==old.human_defense_choices->subtypes,"Opponent tail rewrote HDC or fifth slot");
 require(s.area_defense && s.area_defense->actions==old.area_defense->actions && s.area_defense->subtypes==old.area_defense->subtypes,
  "Opponent tail erased the captured four choices");
 require(s.current.field.selected_defenders==(controlled?0:4),"Opponent prefix cleared before actual control");
 if(!controlled)require(s.scheduling->selected_ids==old.scheduling->selected_ids,"Opponent tail cleared retained selected IDs");
 else for(const auto id:s.scheduling->selected_ids)require(id==0,"Actual control retained active selected IDs");
}
MatchRuntimeState finish_inside(MatchRuntimeState m,const MatchRuntimeState& start,MatchContent c) {
 require(m.session.phase==FieldSessionPhase::restart_area_entry,"Recovery did not reach the actual area gate");invariant(m,start);
 auto gated=accepted(m,c);m=gated.state;
 require(m.session.phase==FieldSessionPhase::restart_possession_pending && script(gated,44),"Interior area gate did not request44");invariant(m,start);
 auto no_p=c;no_p.field_encounter_observation->presentation.reset();rejects(m,no_p);
 c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
 m=accepted(m,c).state;require(m.session.phase==FieldSessionPhase::restart_control_entry,"Actual44 ACK did not reach552");
 // Display1 aliases XPslot10 high byte; it was already observed in the source.
 invariant(m,start);c.field_encounter_observation->presentation.reset();m=accepted(m,c).state;
 require(m.session.phase==FieldSessionPhase::control_ready && m.session.current.field.ball_owner==1 && !m.session.current.field.side,
  "Opponent interior recovery did not reach actual player control");invariant(m,start,true);return m;
}
void blocked_inside_is_atomic_then_reaches_control() {
 for(const bool hdc:{false,true})for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
  auto m=source(2,hdc,variant);m.session.experience->totals[10]=256;m=reload(m);const auto start=m;
  auto c=observed(content());auto missing=c;missing.field_encounter_observation->random_values.reset();rejects(m,missing);
  missing=c;missing.field_encounter_observation->movement_motion532.reset();rejects(m,missing);
  m=accepted(m,c).state;require(m.session.current.field.ball_owner==1,"Recovery ignored the captured action5 preference");
  (void)finish_inside(m,start,c);
 }
}
void blocked_outside_keeps_old_cell_and_cleans_only_owned_status() {
 for(const bool hdc:{false,true})for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
  auto m=source(2,hdc,variant);m.session.current.field.ball_x=48;m.session.current.field.ball_cell=field_cell_at(48,124);
  m.session.current.field.motion[0].status=7;m.session.current.field.keepers[0].penalty=9;m.session.current.field.keepers[1].stun=6;
  m=reload(m);const auto start=m;const auto result=accepted(m,observed(content(),0,129));m=result.state;
  require(m.session.phase==FieldSessionPhase::boundary_restart && m.session.current.field.ball_x==40 && m.session.current.field.ball_cell==5 &&
   m.session.current.field.ball_owner==12 && m.session.current.field.side==11,"Outside recovery changed old cell/owner or skipped550");
  for(const auto& p:m.session.current.field.motion)require(!p.status,"Outside8CA4 cleanup retained status");
  for(const auto& k:m.session.current.field.keepers)require(!k.penalty && !k.stun,"Outside cleanup retained keeper aliases");
  invariant(m,start);
 }
}
void deflection_task_two_race_timeout_has_no_second_jitter() {
 for(const bool hdc:{false,true})for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
  auto m=source(3,hdc,variant);m.session.experience->totals[10]=256;m=reload(m);const auto start=m;
  auto c=observed(content());c.field_encounter_observation->presentation=FieldEncounterPresentation{0,2,std::uint8_t{1}};
  auto missing=c;missing.field_encounter_observation->random_values.reset();rejects(m,missing);
  missing=c;missing.field_encounter_observation->presentation.reset();rejects(m,missing);
  const auto task=prepare_opponent_area_shot_deflection(m.session,*c.data->capture_clearance,std::uint8_t{2});
  require(task.requested_task==2,"C630 deflection was substituted with a script acknowledgement");
  m=accepted(m,c).state;require(m.session.phase==FieldSessionPhase::capture_clearance_flight && m.session.control->motion_requested==2 &&
   !m.session.current.field.side && m.session.current.field.ball_owner==12,"Task2 placement lost flipped side or old owner");invariant(m,start);
  c.field_encounter_observation->presentation.reset();missing=c;missing.field_encounter_observation->movement_motion532.reset();rejects(m,missing);
  const auto raced=accepted(m,c);m=raced.state;
  require(m.session.phase==FieldSessionPhase::clearance_race_timeout && script(raced,52) && m.session.clearance_race &&
   !m.session.clearance_race->remaining,"Deflection race omitted actual52 timeout");invariant(m,start);
  rejects(m,c);c.field_encounter_observation->presentation=FieldEncounterPresentation{64,0,std::uint8_t{1}};
  m=accepted(m,c).state;require(m.session.phase==FieldSessionPhase::clearance_recovery_ready,"Actual52 ACK recovered prematurely");invariant(m,start);
  c.field_encounter_observation->presentation.reset();c.field_encounter_observation->random_values=std::array<std::uint8_t,2>{0,129};
  m=accepted(m,c).state;require(m.session.current.field.ball_x==108 && m.session.current.field.ball_y==124 && !m.session.clearance_race,
   "Timeout stationary recovery jittered twice or retained active race");(void)finish_inside(m,start,c);
 }
}
MatchRuntimeState foul_source(bool hdc,std::uint8_t variant) {
 auto m=source(3,hdc,variant);auto& s=m.session;s.phase=FieldSessionPhase::field_restart_pending;
 s.area_sequence_result=4;s.area_contact->result=4;s.current.field.ball_x=60;s.current.field.ball_y=108;
 s.current.field.ball_cell=field_cell_at(60,108);return m;
}
void foul_codec_keeps_optional_choice_knownness() {
 for(const bool hdc:{true,false})for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
  const auto input=foul_source(hdc,variant);validate_phase_session(input.session);
  const auto restored=reload(input);
  require(bool(restored.session.human_defense_choices)==hdc && restored.session.area_defense &&
   restored.session.area_defense->actions==input.session.area_defense->actions &&
   restored.session.area_defense->subtypes==input.session.area_defense->subtypes,
   "Foul codec manufactured a fifth choice or lost the four independently known slots");
 }
}
void foul_handoff_retires_only_logical_area_and_caps_unknown_fifth() {
 for(const bool hdc:{true,false})for(const auto variant:{std::uint8_t{1},std::uint8_t{2}}) {
  auto m=reload(foul_source(hdc,variant));const auto before=m;
  if(!hdc){rejects(m,content());continue;}
  const auto out=accepted(m,content());const auto& next=out.state.session;
  require(next.phase==FieldSessionPhase::restart_options_pending && next.boundary_restart &&
   next.boundary_restart->caller==BoundaryRestartCaller::goal_foul && !next.recovery->ball_variant &&
   script(out,31) && script(out,55),"Area foul did not reach its actual Task008 goal-foul handoff");
  require(!next.keeper_area && !next.area_defense && !next.area_contact && !next.area_ai_target &&
   !next.shot_flight && !next.ball_trajectory,"Foul handoff retained logical area caches or invented flight");
  require(next.human_defense_choices && next.human_defense_choices->actions==before.session.human_defense_choices->actions &&
   next.human_defense_choices->subtypes==before.session.human_defense_choices->subtypes &&
   next.current.field.selected_defenders==4 && next.scheduling->selected_ids==before.session.scheduling->selected_ids &&
   next.area_defender_cursor==2 && next.area_sequence_result==4 && out.state.retained_defense_action==std::optional<std::uint8_t>{std::uint8_t{3}},
   "Foul logical retirement erased actual HDC/prefix/cursor/result/043D history");
  require(out.state.ball_fraction && out.state.ball_fraction->x==17 && out.state.ball_fraction->y==211 &&
   next.current.clock.remaining==137 && next.experience->totals==before.session.experience->totals &&
   next.action->power==80 && next.current.field.ball_x==60 && next.current.field.ball_y==108,
   "Foul handoff repeated reward/time/power or changed actual ball bytes");
  for(const auto& p:next.current.field.roster)require(p.stamina==400,"Foul handoff repeated energy");
 }
}
}
int main() {
 unsigned failed=0;const std::pair<const char*,void(*)()> tests[]={
  {"blocked_inside",blocked_inside_is_atomic_then_reaches_control},
  {"blocked_outside",blocked_outside_keeps_old_cell_and_cleans_only_owned_status},
  {"deflection_timeout",deflection_task_two_race_timeout_has_no_second_jitter},
  {"foul_handoff",foul_handoff_retires_only_logical_area_and_caps_unknown_fifth},
  {"foul_codec",foul_codec_keeps_optional_choice_knownness}};
 for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
  catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
 return failed?1:0;
}
