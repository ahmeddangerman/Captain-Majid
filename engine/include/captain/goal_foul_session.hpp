#pragma once
#include "captain/goal_foul_content.hpp"
#include "captain/prepared_attack.hpp"
#include "captain/prepared_keeper.hpp"

namespace captain {
struct GoalFoulActions { std::uint8_t attack=0,defense=0; };
// Actual selector13 wrapper supplies carry0; human home attack or home keeper.
GoalFoulActions choose_goal_foul_actions(std::uint8_t side,std::uint8_t human_action,
 std::uint8_t first,std::uint8_t second,const GoalFoulContent&);
// Physical actions7..9 use their dedicated standard skill/move rows. Only the
// attacker executes8F72/energy; the keeper helper returns cost scratch alone.
PreparedAttackResult prepare_goal_foul_attack(const FieldPlayerRecord&,std::uint8_t side,
 std::uint8_t action,std::uint8_t first,std::uint8_t second,const FieldPlayerProfiles&,
 const std::array<std::uint8_t,192>& curve,const GoalFoulContent&);
FieldDefenderPreparationResult prepare_goal_foul_keeper(const FieldPlayerRecord&,std::uint8_t side,
 std::uint8_t action,const GoalkeeperProfiles&,const std::array<std::uint8_t,192>& curve,const GoalFoulContent&);
struct GoalFoulComparisonInput {
 std::uint16_t attack_power=0,keeper_power=0;
 std::uint8_t side=0,attack_action=0,defense_action=0,first=0,second=0;
 std::uint8_t keeper_timer=0,keeper_penalty=0,retained_distance=0;
};
struct GoalFoulComparison {
 std::uint16_t keeper_power=0;
 std::uint8_t strength=0,subtype=0,score=0,result=0;
 bool critical=false;
};
// Actual8F1F low16(power*192), keeper-role bonus and9509 result0..2; no
// ordinary four-result thresholds, stamina, XP, clock or ownership effects.
GoalFoulComparison compare_goal_foul(const GoalFoulComparisonInput&,const GoalFoulContent&);
}
