#include "captain/goal_foul_session.hpp"
#include "captain/defender_contact.hpp"
#include <algorithm>
#include <stdexcept>

namespace captain {
namespace {
void side_valid(std::uint8_t side){if(side!=0 && side!=11)throw std::invalid_argument("Goal foul requires possession side0/11");}
unsigned action_slot(std::uint8_t action) {
 if(action<7 || action>9)throw std::invalid_argument("Goal foul requires an actual physical action7..9");
 return unsigned(action)-7u;
}
std::uint16_t move_cost(const FieldDefenseMove& move) {
 return static_cast<std::uint16_t>(unsigned(move.cost_low)|((unsigned(move.cost_high_flags)&3u)<<8));
}
}
GoalFoulActions choose_goal_foul_actions(std::uint8_t side,std::uint8_t human,std::uint8_t first,std::uint8_t second,
 const GoalFoulContent& content) {
 side_valid(side);action_slot(human);validate_goal_foul_content(content);
 const auto sample=static_cast<std::uint8_t>(unsigned(first)+second);
 const auto& thresholds=content.opponent_thresholds[side?1:0];unsigned slot=0;
 while(sample<thresholds[slot])++slot;
 const auto opponent=static_cast<std::uint8_t>(7u+slot);
 return side?GoalFoulActions{opponent,human}:GoalFoulActions{human,opponent};
}
PreparedAttackResult prepare_goal_foul_attack(const FieldPlayerRecord& player,std::uint8_t side,std::uint8_t action,
 std::uint8_t first,std::uint8_t second,const FieldPlayerProfiles& profiles,
 const std::array<std::uint8_t,192>& curve,const GoalFoulContent& content) {
 side_valid(side);const auto slot=action_slot(action);validate_goal_foul_content(content);
 if(player.player_id<=side || player.player_id>side+10u)throw std::invalid_argument("Goal-foul attacker must be the current own field taker");
 const auto profile=resolve_field_player_profile(player,profiles);const auto skill=content.attack_skill_selectors[slot][0];
 const auto& move=content.attack_moves[slot];const auto index=standard_skill_index(profile.skills[skill],player.level,move.skill_modifier);
 const FieldDefenderPreparationResult preparation{skill,index,curve[index],move.effect,move_cost(move)};
 const auto stamina=static_cast<std::uint16_t>(unsigned(player.flags)|(unsigned(player.alternate_type)<<8));
 const auto energy=side==0?calculate_energy({stamina,preparation.stamina_cost,player.type,side,action,0,false,false}):
  EnergyResult{stamina,preparation.stamina_cost,false,false};
 const auto power=calculate_action_power({preparation.base_strength,first,second,energy.weakened,0,side==0?energy.carry:false});
 return {profile,preparation,energy,static_cast<std::uint8_t>((move.cost_high_flags&248u)>>3),power};
}
FieldDefenderPreparationResult prepare_goal_foul_keeper(const FieldPlayerRecord& player,std::uint8_t side,std::uint8_t action,
 const GoalkeeperProfiles& profiles,const std::array<std::uint8_t,192>& curve,const GoalFoulContent& content) {
 side_valid(side);const auto slot=action_slot(action);validate_goal_foul_content(content);
 if(player.player_id!=(side^11u))throw std::invalid_argument("Goal-foul keeper must be the current opposing keeper slot");
 const auto profile=resolve_player_profile_reference(player,profiles);
 if(profile.profile_id>=profiles.skills.size())throw std::invalid_argument("Missing goal-foul keeper skill profile");
 const auto skill=content.keeper_skill_selectors[slot];const auto& move=content.keeper_moves[slot];
 const auto index=standard_skill_index(profiles.skills[profile.profile_id][skill-23u],player.level,move.skill_modifier);
 return {skill,index,curve[index],move.effect,move_cost(move)};
}
GoalFoulComparison compare_goal_foul(const GoalFoulComparisonInput& input,const GoalFoulContent& content) {
 side_valid(input.side);action_slot(input.attack_action);action_slot(input.defense_action);validate_goal_foul_content(content);
 if(input.keeper_power>255)throw std::invalid_argument("Goal foul requires its prepared byte keeper base");
 // Unlike calculate_goalkeeper, this caller fixes eligibility with X128. Its
 // context5 critical test reads E3, without an E2-threshold replacement.
 const auto roll=roll_defender_strength({input.keeper_power,input.first,input.second,content.comparison_variation[0],
  content.comparison_variation[1],false,true,5,static_cast<std::uint8_t>(input.side^11u),0});
 const auto numerator=static_cast<std::uint16_t>(std::uint32_t(input.attack_power)*192u);
 const unsigned quotient=roll.strength?unsigned(numerator)/roll.strength:65535u;
 const unsigned timer=input.keeper_timer>input.retained_distance?unsigned(input.keeper_timer)-input.retained_distance:0u;
 const auto score=static_cast<std::uint8_t>(std::min(255u,std::min(255u,quotient)+timer+input.keeper_penalty));
 const auto result=static_cast<std::uint8_t>(input.attack_action==input.defense_action && score<200?1:
  input.attack_action!=8 && input.first<31?2:0);
 return {roll.base,roll.strength,roll.subtype,score,result,roll.special};
}
}
