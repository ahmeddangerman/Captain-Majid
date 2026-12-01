#include "captain/goal_foul_session.hpp"
#include <iostream>
#include <stdexcept>

using namespace captain;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
GoalFoulContent content() {
 GoalFoulContent c{};c.opponent_thresholds={{{200,100,0},{180,80,0}}};
 c.attack_skill_selectors={{{1,255,255},{2,255,255},{3,255,255}}};
 c.attack_moves={{{1,0,20,0},{2,0,20,0},{3,0,20,0}}};
 c.keeper_skill_selectors={23,24,25};c.keeper_moves={{{4,0,40,0},{5,0,40,0},{6,0,40,0}}};
 c.comparison_variation={1,128};return c;
}
template<class F> void rejects(F operation){bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}require(rejected,"Malformed goal foul was accepted");}
void physical_actions() {
 const auto c=content();
 for(const auto side:{std::uint8_t{0},std::uint8_t{11}})for(const auto action:{std::uint8_t{7},std::uint8_t{8},std::uint8_t{9}}) {
  const auto chosen=choose_goal_foul_actions(side,action,250,0,c);
  require(chosen.attack==(side?7:action) && chosen.defense==(side?action:7),"Goal foul remapped a physical action or chose the wrong human side");
 }
 require(choose_goal_foul_actions(0,8,199,0,c).defense==8,"Selector13 invented an incoming carry");
 require(choose_goal_foul_actions(11,8,179,0,c).attack==8,"Away selector13 used home thresholds");
 require(choose_goal_foul_actions(0,7,255,1,c).defense==9,"Selector13 did not wrap the actual byte E2+E3");
}
void attack_preparation() {
 const auto c=content();FieldPlayerProfiles p{};p.ordinary.fill(0);p.skills.resize(1);p.skills[0].fill(16);
 std::array<std::uint8_t,192> curve{};curve.fill(64);
 const FieldPlayerRecord home{2,4,144,1,0},away{13,4,144,1,0};
 const auto prepared=prepare_goal_foul_attack(home,0,7,0,0,p,curve,c);
 require(prepared.preparation.skill_selector==1 && prepared.preparation.move_effect==1 && prepared.energy.stamina==380 &&
  prepared.action_power.power==64 && prepared.action_power.subtype==128,"Goal-foul attack did not use dedicated action7 preparation and original power/energy rules");
 const auto opponent=prepare_goal_foul_attack(away,11,9,20,156,p,curve,c);
 require(opponent.preparation.skill_selector==3 && opponent.energy.stamina==400 && opponent.action_power.subtype==0,
  "Goal-foul away preparation charged energy or invented bit128");
 auto special=home;special.type=32;require(prepare_goal_foul_attack(special,0,8,20,156,p,curve,c).energy.stamina==370,
  "Goal foul lost the original raw-type32 energy rule");
 auto exhausted=home;exhausted.flags=1;exhausted.alternate_type=0;
 require(prepare_goal_foul_attack(exhausted,0,7,0,0,p,curve,c).energy.weakened,"Goal-foul attack did not expose weakened energy preparation");
 require(home.flags==144 && home.alternate_type==1,"Goal-foul preparation mutated its input record");
}
void keeper_has_no_energy_step() {
 const auto c=content();GoalkeeperProfiles p{};p.ordinary.fill(0);p.skills.resize(1);p.skills[0].fill(16);
 std::array<std::uint8_t,192> curve{};curve.fill(32);const FieldPlayerRecord keeper{11,4,144,1,15};
 const auto prepared=prepare_goal_foul_keeper(keeper,0,8,p,curve,c);
 require(prepared.skill_selector==24 && prepared.move_effect==5 && prepared.stamina_cost==40 && prepared.base_strength==32,
  "Goal-foul keeper used an ordinary action index or discarded original cost scratch");
 require(keeper.flags==144 && keeper.alternate_type==1,"Goal-foul keeper preparation debited stamina");
}
void result_branches() {
 const auto c=content();GoalFoulComparisonInput i{1,32,0,7,7,0,0,0,0,0};
 require(compare_goal_foul(i,c).result==1,"Goal-foul same-action score<200 lost priority");
 i.defense_action=9;require(compare_goal_foul(i,c).result==2,"Goal-foul attack!=8/currentE2<31 did not select result2");
 i.attack_action=8;require(compare_goal_foul(i,c).result==0,"Goal-foul action8 incorrectly selected result2");
 i.attack_action=7;i.first=31;require(compare_goal_foul(i,c).result==0,"Goal-foul E2 boundary31 did not retain result0");
}
void byte_arithmetic_and_critical() {
 auto c=content();c.comparison_variation={1,255};
 GoalFoulComparisonInput i{1024,64,0,9,9,64,0,0,0,0};
 require(compare_goal_foul(i,c).score==0 && compare_goal_foul(i,c).result==1,"Goal-foul quotient ignored low16(power*192) wrap");
 i.keeper_timer=255;i.keeper_penalty=255;require(compare_goal_foul(i,c).score==255,"Goal-foul current keeper bonus did not saturate");
 i.keeper_timer=10;i.retained_distance=20;i.keeper_penalty=7;require(compare_goal_foul(i,c).score==7,
  "Goal-foul keeper timer-distance subtraction did not clamp before adding penalty");
 i={1,32,11,7,8,0,248,0,0,0};const auto critical=compare_goal_foul(i,content());
 require(critical.critical && critical.subtype==128 && critical.strength>16,"Goal-foul context5 did not use actual conditional critical multiplier");
}
void malformed_inputs() {
 auto c=content();rejects([&]{choose_goal_foul_actions(1,7,0,0,c);});rejects([&]{choose_goal_foul_actions(0,6,0,0,c);});
 GoalFoulComparisonInput i{1,32,0,7,7,0,0,0,0,0};i.defense_action=10;rejects([&]{compare_goal_foul(i,c);});
 i.defense_action=7;i.keeper_power=256;rejects([&]{compare_goal_foul(i,c);});
 require(choose_goal_foul_actions(0,7,0,0,c).attack==7,"Goal foul rejected the valid neighbor of malformed cases");
}
}
int main(){unsigned failures=0;const auto test=[&](const char* name,void(*body)()) {
 try{body();}catch(const std::exception& e){++failures;std::cerr<<"FAIL "<<name<<": "<<e.what()<<'\n';}
};
 test("physical actions",physical_actions);test("attacker preparation",attack_preparation);test("keeper without energy",keeper_has_no_energy_step);
 test("actual result branches",result_branches);test("byte arithmetic and critical",byte_arithmetic_and_critical);test("malformed inputs",malformed_inputs);
 if(failures)return 1;std::cout<<"PASS goal-foul session checks\n";return 0;
}
