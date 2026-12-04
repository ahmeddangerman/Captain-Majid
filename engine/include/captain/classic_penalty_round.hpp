#pragma once
#include "captain/goal_foul_session.hpp"
#include <array>
#include <cstdint>

namespace captain {
// Selected9509 actions are explicit; menus and selector13 run before this
// operation. Separate RNG pairs describe the actual8F72 and9533 consumers.
struct ClassicPenaltyDuelInput {
    FieldPlayerRecord attacker{},keeper{};
    std::uint8_t side=0,attack_action=0,defense_action=0;
    std::array<std::uint8_t,2> attack_random{},comparison_random{};
    std::uint8_t keeper_timer=0,keeper_penalty=0,retained_distance62b=0;
};
struct ClassicPenaltyDuelResult {
    PreparedAttackResult attack;
    FieldDefenderPreparationResult keeper;
    GoalFoulComparison comparison;
};
// Actual9521 attack energy,9524 keeper stats ONLY,9533 shared comparison.
// Final cost43F belongs to keeper.stamina_cost; prepared/rolled32 and43E
// belong to comparison. No keeper energy, tally, XP, clock or result tail.
ClassicPenaltyDuelResult resolve_classic_penalty_duel(const ClassicPenaltyDuelInput&,
    const FieldPlayerProfiles&,const GoalkeeperProfiles&,
    const std::array<std::uint8_t,192>& strength_curve,const GoalFoulContent&);

struct ClassicPenaltyRoundState {
    std::uint8_t counter616=0,current_side=0;
    std::array<std::uint8_t,2> goals610{};
};
void validate_classic_penalty_round(const ClassicPenaltyRoundState&);
// Actual96AE..96C9: only result0 increments the active side, with byte wrap.
// This is distinct from the subsequent965A counter/termination operation.
ClassicPenaltyRoundState credit_classic_penalty_result(const ClassicPenaltyRoundState&,
    std::uint8_t result612);
struct ClassicPenaltyRoundAdvance {
    ClassicPenaltyRoundState state;
    std::uint8_t remaining_bound3a=0;
    bool continues=false;
};
// Uses OLD616 for remaining/parity, then retains byte(INC616). Side flips
// only on the actual9687 continue branch; a terminal result keeps it intact.
ClassicPenaltyRoundAdvance advance_classic_penalty_round(const ClassicPenaltyRoundState&);
// Actual96A3 is called once per score byte, without carry between teams.
std::array<std::uint8_t,2> merge_classic_penalty_scores(
    const std::array<std::uint8_t,2>& match_score,const std::array<std::uint8_t,2>& penalty_score) noexcept;
}
