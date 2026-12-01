#include "captain/goal_foul_session.hpp"
#include "captain/shot_content.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
unsigned number(unsigned maximum) {
 unsigned value=0;
 if(!(std::cin>>value) || value>maximum)throw std::invalid_argument("Invalid original comparison operand");
 return value;
}
std::uint8_t byte(){return static_cast<std::uint8_t>(number(255));}
captain::FieldPlayerRecord player() {
 const auto id=byte(),type=byte(),flags=byte(),alternate=byte(),level=byte();
 return {id,type,flags,alternate,level};
}
}
int main(int argc,char** argv)try {
 using namespace captain;
 if(argc!=2)throw std::invalid_argument("Usage: goal-foul-original-driver PRIVATE_PACK < private-commands");
 std::ifstream input(argv[1],std::ios::binary);
 if(!input)throw std::invalid_argument("Missing private goal-foul content pack");
 const auto content=load_shot_content(input);
 if(!content.goal_foul)throw std::invalid_argument("Missing owning goal-foul content");
 const auto& goal=*content.goal_foul;std::string command;
 while(std::cin>>command) {
  if(command=="choose") {
   const auto side=byte(),human=byte(),first=byte(),second=byte();
   const auto selected=choose_goal_foul_actions(side,human,first,second,goal);
   std::cout<<+selected.attack<<' '<<+selected.defense<<'\n';
  } else if(command=="attack") {
   const auto side=byte();const auto actor=player();const auto action=byte(),first=byte(),second=byte();
   const auto prepared=prepare_goal_foul_attack(actor,side,action,first,second,content.field_players,
    content.attack.strength_curve,goal);
   const auto& p=prepared.preparation;const auto& e=prepared.energy;
   std::cout<<+prepared.profile.effective_type<<' '<<+prepared.profile.profile_id<<' '<<+p.skill_selector<<' '
    <<+p.skill_index<<' '<<+p.base_strength<<' '<<+p.move_effect<<' '<<p.stamina_cost<<' '<<e.stamina<<' '
    <<e.cost<<' '<<e.weakened<<' '<<e.carry<<' '<<+prepared.move_flags<<' '
    <<prepared.action_power.power<<' '<<+prepared.action_power.subtype<<'\n';
  } else if(command=="keeper") {
   const auto side=byte();const auto actor=player();const auto action=byte();
   const auto p=prepare_goal_foul_keeper(actor,side,action,content.goalkeepers,content.attack.strength_curve,goal);
   std::cout<<+p.skill_selector<<' '<<+p.skill_index<<' '<<+p.base_strength<<' '<<+p.move_effect<<' '<<p.stamina_cost<<'\n';
  } else if(command=="compare") {
   GoalFoulComparisonInput sample{};sample.attack_power=static_cast<std::uint16_t>(number(65535));
   sample.keeper_power=static_cast<std::uint16_t>(number(65535));sample.side=byte();
   sample.attack_action=byte();sample.defense_action=byte();sample.first=byte();sample.second=byte();
   sample.keeper_timer=byte();sample.keeper_penalty=byte();sample.retained_distance=byte();
   const auto result=compare_goal_foul(sample,goal);
   std::cout<<result.keeper_power<<' '<<+result.strength<<' '<<+result.subtype<<' '<<+result.score<<' '
    <<+result.result<<' '<<result.critical<<'\n';
  } else throw std::invalid_argument("Unknown original goal-foul command");
 }
 if(!std::cin.eof())throw std::invalid_argument("Malformed original goal-foul stream");
 return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
