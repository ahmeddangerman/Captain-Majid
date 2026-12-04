#pragma once
#include "captain/classic_level_progression.hpp"
#include "captain/classic_original_campaign_progression.hpp"
#include <array>
#include <cstdint>
#include <istream>

namespace captain {
struct ClassicProgressionContent {
    ClassicLevelProgressionContent levels{};
    ClassicOriginalCampaignRemapContent xp_remaps{};
    std::array<std::uint8_t,34> campaign_by_stage{};
};
void validate_classic_progression_content(const ClassicProgressionContent&);
// Exactly192 bytes:64 LE threshold words,3x10 normalized XP sources,34 campaigns.
ClassicProgressionContent read_classic_progression_content(std::istream&);
}
