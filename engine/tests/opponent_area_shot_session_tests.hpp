#pragma once
#include "captain/area_ai_session.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/player_movement.hpp"
#include "captain/defender_selection.hpp"
#include "captain/action_strength.hpp"
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <array>
#include <vector>

namespace opponent_area_shot_tests {
using namespace captain;
inline void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
inline PhaseSessionState fixture() {
 PhaseSessionState s{};s.phase=FieldSessionPhase::keeper_area_defenders_announced;
 s.current.field.side=11;s.current.field.ball_owner=12;s.current.field.ball_x=53;s.current.field.ball_y=132;
 s.current.field.ball_cell=field_cell_at(53,132);s.current.field.selected_defenders=2;
 s.current.field.random_first=64;s.current.field.random_second=64;s.current.clock.remaining=177;
 s.experience=ExperienceState{};s.recovery=RecoveryContext{};s.recovery->attack_subtype=1;s.recovery->ball_variant=1;s.recovery->game_mode=1;
 s.control=ControlContext{};s.control->controlled_player=1;s.control->motion_requested=16;
 s.scheduling=SchedulingContext{};s.scheduling->selected_ids={0,1,0,0,0};
 s.action=ActionContext{};s.action->action=0;s.action->menu_route=1;s.action->cursor=2;s.action->power=8;
 s.area_defense=KeeperAreaDefenseContext{};s.area_defense->actions={4,3,255,255};
 s.area_ai_target=PhaseSessionState::AreaAiTarget{};s.area_ai_target->cost=90;
 s.keeper_area=KeeperAreaContext{};
 s.area_sequence_result=0;s.current.field.roster[1]={4,0,400};return s;
}
inline ShotContent synthetic_content() {
 ShotContent c{};c.field_players.ordinary.fill(0);c.field_players.skills.resize(1);
 c.defense.skill_selectors[3]={1,1,1};c.defense.moves[3]={{3,0,9,0}};c.defense.strength_curve.fill(64);
 c.field_comparison.attack_groups[0]=2;c.field_comparison.defense_groups[3]=1;
 c.field_comparison.eligibility.resize(10);c.field_comparison.variation.resize(10,{100,100});
 c.field_comparison.thresholds={200,100,50,0};c.contact=ContactPreludeContent{};
 c.contact->field_elapsed[6]=1;c.contact->field_elapsed[7]=2;c.contact->defender_status[3]=7;
 c.area_prefix_elapsed=std::array<std::uint8_t,7>{2,1,1,1,1,1,1};
 c.experience=ExperienceContent{};c.experience->stage_bases.fill(128);c.experience->reward_factors.fill(64);
 c.movement=FieldPhaseContent{};return c;
}
inline std::string bytes(const PhaseSessionState& s) {std::ostringstream o(std::ios::binary);write_phase_session(o,s);return o.str();}
inline void roundtrip(const PhaseSessionState& s) {
 const auto raw=bytes(s);std::istringstream in(raw,std::ios::binary);
 require(bytes(load_phase_session(in))==raw,"General area-shot phase did not roundtrip");
}
template<class F> inline void rejects_unchanged(const PhaseSessionState& input,F operation) {
 const auto original=bytes(input);bool rejected=false;
 try{operation();}catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"Unsupported general area-shot step was accepted");
 require(bytes(input)==original,"Rejected general area-shot step mutated input");
}
inline PhaseSessionState field_fixture() {
 auto s=fixture();s.current.field.selected_defenders=1;s.action->cursor=1;
 s.scheduling->selected_ids={1,0,0,0,0};s.area_defense->actions={3,255,255,255};
 s.current.field.roster[12].type=23;s.action->move_effect=7;return s;
}
inline void malformed_context_units() {
 using State=PhaseSessionState;
 const std::vector<void(*)(State&)> invalidators={
   [](State& s){s.ordinary_pass_recipient=std::uint8_t{1};},[](State& s){s.human_pass_steps=std::uint8_t{1};},
  [](State& s){s.restart_options=RestartOptionsContext{};},[](State& s){s.sampled_field_pass=SampledFieldPassContext{};},
   [](State& s){s.human_pass_cursor=std::uint8_t{0};},[](State& s){s.keeper_menu_action=std::uint8_t{0};},
   [](State& s){s.area_special_option=std::uint8_t{0};},[](State& s){s.area_special_cursor=std::uint8_t{1};},[](State& s){s.area_special_pressed=std::uint8_t{1};},
   [](State& s){s.area_special_decision=State::SpecialDecision{};},[](State& s){s.kickoff_receiver=std::uint8_t{1};},
  [](State& s){s.ordinary_pass_candidates=OrdinaryPassCandidateContext{};},
  [](State& s){s.ordinary_pass_defenses=OrdinaryPassDefenseContext{};},[](State& s){s.keeper_decision=KeeperDecisionContext{};},
  [](State& s){s.shot_flight=ShotFlightContext{};},[](State& s){s.clearance_flight=ClearanceFlightContext{};},
  [](State& s){s.clearance_race=ClearanceRaceContext{};},[](State& s){s.area_pass_contact=AreaPassContactContext{};},
  [](State& s){s.area_action4_restart=AreaAction4RestartContext{};},
  [](State& s){s.area_action4_restart_power=AreaAction4RestartPowerContext{};},
   [](State& s){s.area_action4_restart_pass_counter=std::uint8_t{1};},[](State& s){s.keeper_area->selection_counter=std::uint8_t{0};},
  [](State& s){s.current.field.teams[0].formation=4;},[](State& s){s.current.field.teams[1].defense_tactic=3;},
  [](State& s){s.area_defense->actions[3]=3;},[](State& s){s.area_defense->subtypes[3]=1;}
 };
 for(const auto invalidate:invalidators) {
  auto bad=field_fixture();invalidate(bad);bool rejected=false;
  try{validate_phase_session(bad);}catch(const std::invalid_argument&){rejected=true;}
  require(rejected,"Unrelated malformed area-shot saved context was accepted");
 }
}
inline void legacy_api_units() {
 const auto content=std::make_unique<ShotContent>(synthetic_content());
 auto skipped=std::make_unique<PhaseSessionState>(field_fixture());skipped->area_defense->actions[0]=5;
 rejects_unchanged(*skipped,[&]{skip_session_area_defender(*skipped);});
 *skipped=fixture();skipped->area_defense->actions[0]=5;
 rejects_unchanged(*skipped,[&]{skip_session_area_defender(*skipped);});
 auto compared=std::make_unique<PhaseSessionState>(field_fixture());compared->action->power=1;
 const auto clocked=std::make_unique<PhaseSessionState>(advance_session_area_contact_clock(step_session_opponent_area_shot_defender(*compared,*content).state,*content->contact).state);
 rejects_unchanged(*clocked,[&]{present_session_area_contact_result(*clocked);});
 rejects_unchanged(*clocked,[&]{acknowledge_session_opponent_area_shot_contact_result(*clocked,1,0);});
}
inline void story_units() {
 const auto content=std::make_unique<ShotContent>(synthetic_content());
 auto s=std::make_unique<PhaseSessionState>();
 auto compared=std::make_unique<PhaseSessionState>();
 for(unsigned story:{0u,5u,128u,255u}) {
  *s=field_fixture();s->recovery->game_mode=static_cast<std::uint8_t>(story);s->action->power=80;
  *compared=step_session_opponent_area_shot_defender(*s,*content).state;
  require(compared->area_contact->result==1 && compared->recovery->game_mode==story,
   "Area shot confused story state and comparison menu context");
 }
}
inline void units() {
 malformed_context_units();legacy_api_units();story_units();
 auto s=std::make_unique<PhaseSessionState>(fixture());validate_phase_session(*s);
 const auto content=std::make_unique<ShotContent>(synthetic_content());
 auto tmp=std::make_unique<PhaseSessionState>(*s);
 {
  const auto skipped=std::make_unique<PhaseSessionState>(step_session_opponent_area_shot_defender(*s,*content).state);
  require(skipped->phase==FieldSessionPhase::keeper_area_defender_next && skipped->area_defender_cursor==1,
   "Skipped keeper did not advance the general shot cursor");
  require(skipped->current.field.roster[1].stamina==400 && skipped->action->power==8 &&
   skipped->current.clock.remaining==177 && skipped->experience->totals==tmp->experience->totals &&
   !skipped->area_contact && skipped->area_sequence_result==0,"Skipped keeper changed contact state");
  roundtrip(*skipped);
 }
 for(unsigned action=0;action<=6;++action) {
  *tmp=*s;tmp->area_defense->actions[0]=static_cast<std::uint8_t>(action);
  if(action!=4)rejects_unchanged(*tmp,[&]{step_session_opponent_area_shot_defender(*tmp,*content);});
  *tmp=field_fixture();tmp->area_defense->actions[0]=static_cast<std::uint8_t>(action);
  if(action!=3 && action!=5 && action!=6)rejects_unchanged(*tmp,[&]{step_session_opponent_area_shot_defender(*tmp,*content);});
 }
 auto aux1=std::make_unique<PhaseSessionState>();
 auto aux2=std::make_unique<PhaseSessionState>();
 for(unsigned code=0;code<4;++code) {
  *tmp=field_fixture();tmp->action->power=std::array<std::uint16_t,4>{150,80,40,1}[code];
  const auto original=bytes(*tmp);*aux1=step_session_opponent_area_shot_defender(*tmp,*content).state;
  require(aux1->area_contact && aux1->area_contact->result==code && aux1->current.field.roster[1].stamina==391,
   "General shot comparison did not store its result or spend stamina");
  require(aux1->action->power==tmp->action->power && aux1->action->move_effect==7 && aux1->experience->totals==tmp->experience->totals,
   "Area contact incorrectly reduced power/attack effect or awarded per-slot experience");
  require(bytes(*tmp)==original,"Successful comparison mutated source");roundtrip(*aux1);
  *aux2=advance_session_area_contact_clock(*aux1,*content->contact).state;roundtrip(*aux2);
  require(aux2->current.clock.remaining==177-(code<2?2:1),"Wrong result-specific contact carry/timing");
  *aux1=acknowledge_session_opponent_area_shot_contact_result(*aux2,0,0);roundtrip(*aux1);
  const auto advanced=advance_session_opponent_area_shot_defender(*aux1);
  require(advanced.next.state.phase==(code<2?FieldSessionPhase::keeper_area_prefix_done:FieldSessionPhase::keeper_area_terminal_result),
   "General shot result did not retain its prefix or terminal boundary");
  require(code<2 ? !advanced.terminal_route : advanced.terminal_route==std::optional<DefenderRoute>(code==2?DefenderRoute::recover_ball:DefenderRoute::defense_animation),
   "General shot terminal route confused direct capture and deflected flight");
  require(advanced.next.state.current.field.side==11 && advanced.next.state.current.field.ball_owner==12,
   "Terminal handler entry transferred possession prematurely");roundtrip(advanced.next.state);
 }
 for(unsigned flag:{0u,128u}) {
  *tmp=field_fixture();tmp->action->power=150;tmp->current.field.random_first=tmp->current.field.random_second=0;
  tmp->control->last_carrier_cell=static_cast<std::uint8_t>(flag);
  for(auto& motion:tmp->current.field.motion)motion.status=6;
  for(auto& keeper:tmp->current.field.keepers){keeper.stun=7;keeper.penalty=9;}
  *aux1=step_session_opponent_area_shot_defender(*tmp,*content).state;
  require(aux1->area_contact->result==4,"Area postcompare incorrectly used the field bit7 gate");
  for(const auto& motion:aux1->current.field.motion)require(!motion.status,"Restart check retained field status");
  for(const auto& keeper:aux1->current.field.keepers)require(!keeper.stun && !keeper.penalty,"Restart check retained keeper status/Y-low");
  *aux2=advance_session_area_contact_clock(*aux1,*content->contact).state;
  const auto advanced=advance_session_opponent_area_shot_defender(acknowledge_session_opponent_area_shot_contact_result(*aux2,0,0));
  require(advanced.terminal_route==DefenderRoute::restart_decision,"Result4 did not enter its pending restart handler");
 }
 *tmp=field_fixture();tmp->current.field.roster[1].stamina=1;tmp->action->power=80;
 *aux1=step_session_opponent_area_shot_defender(*tmp,*content).state;
 require(!aux1->current.field.roster[1].stamina && aux1->area_contact->weakened,"Insufficient defender stamina was not represented");
 // A trailing skipped slot clears the prior result1 and does not spend time/XP.
 *tmp=field_fixture();tmp->current.field.selected_defenders=2;tmp->action->cursor=2;
 tmp->scheduling->selected_ids={1,2,0,0,0};tmp->area_defense->actions={3,6,255,255};tmp->action->power=80;
 *aux1=step_session_opponent_area_shot_defender(*tmp,*content).state;
 *aux2=advance_session_area_contact_clock(*aux1,*content->contact).state;
 *aux1=advance_session_opponent_area_shot_defender(acknowledge_session_opponent_area_shot_contact_result(*aux2,0,16)).next.state;
 auto done=std::make_unique<PhaseSessionState>(step_session_opponent_area_shot_defender(*aux1,*content).state);
 require(done->phase==FieldSessionPhase::keeper_area_prefix_done && done->area_sequence_result==0 && done->recovery->opposing_player==2 &&
  done->current.clock.remaining==aux2->current.clock.remaining && done->action->power==80,"Trailing skipped slot retained stale result or changed clock/power");
 for(auto timing:std::array<std::array<unsigned,3>,3>{{{{20,0,83}},{{1,5,84}},{{0,0,85}}}}) {
  *tmp=field_fixture();tmp->action->power=150;tmp->current.field.random_first=128;
  tmp->current.clock.remaining=static_cast<std::uint16_t>(timing[0]);tmp->current.clock.extra_time=static_cast<std::uint8_t>(timing[1]);
  *aux1=step_session_opponent_area_shot_defender(*tmp,*content).state;
  *aux2=advance_session_area_contact_clock(*aux1,*content->contact).state;
  require(static_cast<unsigned>(aux2->phase)==timing[2],"Contact normal/added-time/period-end stage differs");roundtrip(*aux2);
  if(aux2->phase==FieldSessionPhase::keeper_area_contact_added_time) {
   *aux1=resume_session_area_contact_clock(*aux2);require(aux1->current.clock.remaining==aux2->current.clock.remaining && aux1->current.clock.extra_time==aux2->current.clock.extra_time,"Added-time resume repeated clock effects");
  }
 }
 *tmp=*done;tmp->current.field.elapsed=0;tmp->current.clock.remaining=20;
 *aux1=advance_profiled_area_prefix_clock(*tmp,*content).state;roundtrip(*aux1);
 require(aux1->current.clock.remaining==18 && aux1->phase==FieldSessionPhase::keeper_area_prefix_clock_done,"Exhausted shot prefix clock differs");
 aux1->current.field.elapsed=0;
 {
  const auto continued=advance_session_area_result_dispatch(*aux1,*content);
  require(continued.state.phase==FieldSessionPhase::keeper_area_attack_continuation && continued.reward && continued.reward->award==32 &&
   continued.state.experience->totals[0]==32 && continued.state.action->power==80,"Attacker reward was not applied once at the nonterminal continuation");roundtrip(continued.state);
  rejects_unchanged(continued.state,[&]{advance_session_area_result_dispatch(continued.state,*content);});
 }
 // This clamp belongs to the separately traced ordinary field result1 handler.
 require(reduce_action_strength(1,2)==0,"Verified ordinary-field power clamp changed");
 *tmp=fixture();tmp->current.field.selected_defenders=3;tmp->action->cursor=3;
 tmp->current.field.roster[12].type=23;tmp->scheduling->selected_ids={0,1,2,0,0};tmp->area_defense->actions={4,5,6,255};
 for(unsigned i=0;i<3;++i)*tmp=step_session_opponent_area_shot_defender(*tmp,*content).state;
 require(tmp->phase==FieldSessionPhase::keeper_area_prefix_done && tmp->current.clock.remaining==177 &&
  tmp->current.field.roster[1].stamina==400 && !tmp->experience->totals[0],"All-skipped prefix consumed contact effects");
 for(auto timing:std::array<std::array<unsigned,3>,3>{{{{20,0,90}},{{1,5,91}},{{0,0,92}}}}) {
  *aux1=*tmp;aux1->current.clock.remaining=static_cast<std::uint16_t>(timing[0]);aux1->current.clock.extra_time=static_cast<std::uint8_t>(timing[1]);
  *aux2=advance_profiled_area_prefix_clock(*aux1,*content).state;
  require(static_cast<unsigned>(aux2->phase)==timing[2],"Prefix normal/added-time/period-end stage differs");roundtrip(*aux2);
 }
 *aux1=advance_profiled_area_prefix_clock(*tmp,*content).state;aux1->current.field.elapsed=0;
 {
  const auto skipped_reward=advance_session_area_result_dispatch(*aux1,*content);
  require(skipped_reward.reward && skipped_reward.state.experience->totals[0]==32,"All-skipped selected prefix lost its one attacker reward");
 }
 *tmp=fixture();tmp->phase=FieldSessionPhase::keeper_area_prefix_clock_done;tmp->current.field.selected_defenders=0;tmp->action->cursor=0;
 tmp->scheduling->selected_ids.fill(0);tmp->area_defense->actions.fill(255);tmp->area_sequence_result=0;tmp->current.field.roster[12].type=23;
 {
  const auto unselected=advance_session_area_result_dispatch(*tmp,*content);
  require(!unselected.reward && !unselected.state.experience->totals[0],"Empty selected prefix incorrectly earned attacker XP");
 }
 for(unsigned attacker=12;attacker<=21;++attacker) {
  s->current.field.ball_owner=static_cast<std::uint8_t>(attacker);
  s->current.field.ball_x=static_cast<std::uint8_t>(40+attacker*7);
  s->current.field.ball_y=static_cast<std::uint8_t>(79+attacker*3);
  s->current.field.ball_cell=field_cell_at(s->current.field.ball_x,s->current.field.ball_y);
  s->current.clock.remaining=static_cast<std::uint16_t>(attacker*19);validate_phase_session(*s);
 }
 std::cout<<"General opponent area-shot session checks passed\n";
}

inline unsigned word(const std::array<std::uint8_t,2048>& r,unsigned a){return unsigned(r[a])|(unsigned(r[a+1])<<8);}
inline PhaseSessionState captured(const std::array<std::uint8_t,2048>& r) {
 auto s=fixture();auto& f=s.current.field;f.side=r[0x5fb];f.ball_owner=r[0x441];f.ball_x=r[0x635];f.ball_y=r[0x637];f.ball_cell=r[0x5fe];
 f.elapsed=r[0x5ff];f.random_first=r[0xe2];f.random_second=r[0xe3];f.selected_defenders=r[0x600];f.movement_region=r[0x62a];
 for(unsigned id=0;id<22;++id){const auto b=0x300+12*id;f.roster[id]={r[b],r[b+3],static_cast<std::uint16_t>(word(r,b+1))};
  if(id==0 || id==11)f.keepers[id==0?0:1]={r[b+5],r[b+6],r[b+7],r[b+10]};
  else f.motion[field_motion_index(static_cast<std::uint8_t>(id))]={static_cast<std::uint16_t>(word(r,b+5)),static_cast<std::uint16_t>(word(r,b+7)),r[b+9],r[b+10]};}
 s.current.clock={static_cast<std::uint16_t>(word(r,0x5f7)),r[0x5f9],r[0x63e],r[0x615],r[0x62d]};
 s.current.shared_recovery_flags=r[0x449];s.current.shared_recovery_timer=r[0x44a];
 s.experience->campaign=r[0x2a];s.experience->opponent_stage=r[0x26];
 for(unsigned i=0;i<11;++i)s.experience->totals[i]=static_cast<std::uint16_t>(word(r,0x454+2*i));
 s.recovery={r[0x442],r[0x43c],r[0x44c],r[0x44e],r[0x446],r[0x62c]};
 s.control->facing=r[0x517];s.control->motion_requested=r[0x532];s.control->controlled_player=r[0x5fd];s.control->last_carrier_cell=r[0x617];
 for(unsigned i=0;i<5;++i)s.scheduling->selected_ids[i]=r[0x601+i];
 for(unsigned i=0;i<4;++i){s.area_defense->actions[i]=r[0x60b+i];s.area_defense->subtypes[i]=r[0x606+i];}
 s.action->menu_route=r[0x621];s.action->cursor=r[0x61e];s.action->power=static_cast<std::uint16_t>(word(r,0x61c));s.action->move_effect=r[0x444];s.action->move_flags=r[0x443];
 s.area_defender_cursor=r[0x616];s.area_sequence_result=r[0x612];return s;
}
inline void projection(const PhaseSessionState& s,int route) {
 const auto& f=s.current.field;
 const auto emit=[](auto v){std::cout<<static_cast<unsigned>(v)<<' ';};
 emit(static_cast<unsigned>(s.phase));emit(route);emit(s.area_sequence_result);emit(s.area_defender_cursor);emit(s.recovery->opposing_player);emit(s.action->move_effect);emit(s.action->power);
 emit(s.current.shared_recovery_flags);emit(s.current.shared_recovery_timer);emit(s.current.clock.remaining);emit(s.current.clock.extra_time);emit(s.current.clock.flags);emit(s.current.clock.script_flags);emit(s.current.clock.ball_mode);emit(f.elapsed);
 emit(s.control->facing);emit(s.control->motion_requested);emit(s.control->last_carrier_cell);emit(f.side);emit(f.ball_owner);emit(f.ball_x);emit(f.ball_y);emit(f.ball_cell);emit(f.random_first);emit(f.random_second);
 for(const auto& p:f.roster){emit(p.type);emit(p.level);emit(p.stamina);}
 for(const auto& p:f.motion){emit(p.x);emit(p.y);emit(p.target_cell);emit(p.status);}
 for(const auto& p:f.keepers){emit(p.timer);emit(p.penalty_duration);emit(p.penalty);emit(p.stun);}
 for(auto total:s.experience->totals)emit(total);
 emit(s.recovery->game_mode);emit(s.action->menu_route);
 if(s.area_contact){const auto& c=*s.area_contact;emit(c.defender_power);emit(c.cost);emit(c.effect);emit(c.strength);emit(c.loss);emit(c.score);emit(c.result);emit(c.defense_subtype);emit(c.weakened);}
 else for(unsigned i=0;i<9;++i)emit(0);
 std::cout<<'\n';
}
inline int run(int argc,char** argv) {
 if(argc==1){
  std::array<std::uint8_t,2048> ram{};ram[0x5fe]=7;ram[0x638]=99;ram[0x446]=255;ram[0x621]=1;
  const auto decoded=std::make_unique<PhaseSessionState>(captured(ram));
  require(decoded->current.field.ball_cell==7 && decoded->recovery->game_mode==255 && decoded->action->menu_route==1,
   "Original RAM projection confused ball destination/cell or story/menu context");
  units();return 0;
 }
 if(argc==3 && std::string(argv[1])=="--legacy-empty-area-shot") {
  std::ifstream input(argv[2],std::ios::binary);const auto s=std::make_unique<PhaseSessionState>(load_phase_session(input));
  require(!s->area_defense && !s->current.field.selected_defenders && s->action && s->action->action==0,
   "Expected legacy empty area-shot context");roundtrip(*s);
  std::cout<<"Legacy empty area-shot snapshot roundtrip passed\n";return 0;
 }
 if(argc!=3 || std::string(argv[1])!="--opponent-area-shot-session")throw std::invalid_argument("Unknown opponent area-shot test mode");
 std::ifstream pack(argv[2],std::ios::binary);const auto content=std::make_unique<ShotContent>(load_shot_content(pack));
 std::string mode,hex;unsigned score,facing,motion;
 auto s=std::make_unique<PhaseSessionState>();
 while(std::cin>>mode>>score>>facing>>motion>>hex) {
  if(hex.size()!=4096 || score>255 || facing>255 || motion>255)throw std::invalid_argument("Expected captured RAM, score and presentation bytes");
  std::array<std::uint8_t,2048> r{};
  const auto nibble=[](char ch){if(ch>='0' && ch<='9')return unsigned(ch-'0');if(ch>='a' && ch<='f')return unsigned(ch-'a'+10);throw std::invalid_argument("Invalid captured RAM hex");};
  for(unsigned i=0;i<r.size();++i)r[i]=static_cast<std::uint8_t>(nibble(hex[2*i])*16+nibble(hex[2*i+1]));
  *s=captured(r);int route=-1;
  if(mode=="step") {
   s->phase=s->area_defender_cursor?FieldSessionPhase::keeper_area_defender_next:FieldSessionPhase::keeper_area_defenders_announced;
   *s=step_session_opponent_area_shot_defender(*s,*content).state;
  } else if(mode=="clock" || mode=="finish") {
   s->area_contact=AreaContactContext{s->area_defender_cursor,r[0x43d],r[0x43e],r[0x445],static_cast<std::uint16_t>(word(r,0x32)),static_cast<std::uint16_t>(word(r,0x43f)),r[0x71],r[0x619],static_cast<std::uint8_t>(score),r[0x612],bool(r[0x3a]&128)};
   s->phase=FieldSessionPhase::keeper_area_defender_compared;
   if(mode=="clock")*s=advance_session_area_contact_clock(*s,*content->contact).state;
   else {s->phase=FieldSessionPhase::keeper_area_contact_clock_done;auto advanced=advance_session_opponent_area_shot_defender(acknowledge_session_opponent_area_shot_contact_result(*s,static_cast<std::uint8_t>(facing),static_cast<std::uint8_t>(motion)));*s=std::move(advanced.next.state);if(advanced.terminal_route)route=static_cast<int>(*advanced.terminal_route);}
  } else if(mode=="prefix") {
   s->phase=FieldSessionPhase::keeper_area_prefix_done;*s=advance_profiled_area_prefix_clock(*s,*content).state;
  } else if(mode=="reward") {
   s->phase=FieldSessionPhase::keeper_area_prefix_clock_done;*s=advance_session_area_result_dispatch(*s,*content).state;
  } else throw std::invalid_argument("Unknown captured area-shot stage");
  roundtrip(*s);projection(*s,route);
 }
 return std::cin.eof()?0:2;
}
}
