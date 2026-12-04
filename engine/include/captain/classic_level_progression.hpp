#pragma once
#include <array>
#include <cstdint>

namespace captain {
struct ClassicLevelProgressionContent {
    std::array<std::uint16_t,64> thresholds{};
};
void validate_classic_level_progression_content(const ClassicLevelProgressionContent& content);
// Bank0 B02E: highest threshold <= the physical unsigned XP word.
std::uint8_t classic_level_for_experience(std::uint16_t experience,
    const ClassicLevelProgressionContent& content);
struct ClassicLevelAssignment {
    std::uint8_t level{};
    bool changed{};
};
// A611 compares equality, so an inconsistent previous byte can be lowered.
// Roster mapping, changed-player lists and campaign progression are separate.
ClassicLevelAssignment assign_classic_level(std::uint8_t previous_level,
    std::uint16_t experience,const ClassicLevelProgressionContent& content);
}
