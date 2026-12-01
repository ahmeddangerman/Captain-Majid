#pragma once
#include "captain/field_defender_preparation.hpp"
#include <array>
#include <cstdint>

namespace captain {
// Original away route5 owning display IDs. Zero is a present value, not absence.
struct GoalFoulMenuContent {
    std::uint8_t away_background=0,away_title=0;
};
// Dedicated physical actions7..9, indexed by action-7. These are not entries in
// the ordinary five-action table. Goal-foul keeper preparation has no energy
// debit; move cost remains original scratch data for the owning caller.
struct GoalFoulContent {
    std::array<std::array<std::uint8_t,3>,2> opponent_thresholds{};
    std::array<std::array<std::uint8_t,3>,3> attack_skill_selectors{};
    std::array<FieldDefenseMove,3> attack_moves{};
    std::array<std::uint8_t,3> keeper_skill_selectors{};
    std::array<FieldDefenseMove,3> keeper_moves{};
    std::array<std::uint8_t,2> comparison_variation{};
};
void validate_goal_foul_content(const GoalFoulContent&);
}
