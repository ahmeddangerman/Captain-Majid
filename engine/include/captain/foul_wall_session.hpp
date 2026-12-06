#pragma once
#include "captain/boundary_restart_content.hpp"
#include "captain/prepared_attack.hpp"
#include "captain/defender_contact.hpp"

namespace captain {
std::uint8_t select_foul_wall_defender(std::uint8_t side,std::uint8_t first);
struct FoulWallPreparation {
 PreparedAttackResult attack;
 FieldDefenderPreparationResult defense;
};
// Actual8AB0 temporary byte levels+2/+3 are used for these preparations only.
// Actor8F72 owns its ordinary shot energy; wall selector7 has no energy debit.
FoulWallPreparation prepare_foul_wall(const FieldPlayerRecord& attacker,const FieldPlayerRecord& wall,
 std::uint8_t side,std::uint8_t first,std::uint8_t second,const FieldPlayerProfiles&,
 const FieldDefenseContent& attack,const FieldDefenseContent& defense);
struct FoulWallComparisonInput {
 std::uint16_t attack_power=0,defender_power=0;
 std::uint8_t side=0,first=0,second=0,style=0;
 bool weakened=false;
};
// Owning A10 comparison; this does not execute ordinary-flight result1 loss,
// XP, status, clock, temporary-level writes, script20 or the result dispatch.
DefenderContactResult compare_foul_wall(const FoulWallComparisonInput&,const BoundaryFoulWallContent&);
}
