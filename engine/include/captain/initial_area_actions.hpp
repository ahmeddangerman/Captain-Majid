#pragma once
#include <array>
#include <cstdint>

namespace captain {
struct ShotContent;
// Owning initial-area tables83D7/9109, through actions0..5. They are
// independent of the own-area8A63 groups and field80C2 comparisons.
struct InitialAreaActionContent {
    std::array<std::uint8_t,6> attack_groups{};
    std::array<std::uint8_t,6> empty_elapsed{};
};
void validate_initial_area_action_content(const InitialAreaActionContent&);
std::uint8_t initial_area_attack_group(const ShotContent&,std::uint8_t action);
std::uint8_t initial_area_empty_elapsed(const ShotContent&,std::uint8_t action);
}
