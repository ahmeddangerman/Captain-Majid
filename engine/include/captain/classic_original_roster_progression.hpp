#pragma once
#include "captain/classic_level_progression.hpp"
#include "captain/experience.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace captain {
struct ClassicOriginalLevelPlayer {std::uint8_t type=0,level=0;};
// Home IDs0..10, followed by reserve IDs22..31. Other record bytes are untouched.
using ClassicOriginalLevelPlayers=std::array<ClassicOriginalLevelPlayer,21>;
struct ClassicOriginalRosterProgression {
    ClassicOriginalLevelPlayers players{};
    std::vector<std::uint8_t> changed_types{};
};
// A611/B013/B023. Raw stage>=16 includes reserves. Mapping addition wraps as
// a byte, and only its low nibble selects XP. Changes retain original order,
// including duplicates and level decreases. XPword10 is a graphics alias:
// its explicit observation is required only if a consumed mapping selects it.
ClassicOriginalRosterProgression apply_classic_original_roster_levels(
    const ClassicOriginalLevelPlayers&,const ExperienceState&,
    const ExperienceContent&,const ClassicLevelProgressionContent&,
    std::optional<std::uint16_t> actual_alias468=std::nullopt);
}
