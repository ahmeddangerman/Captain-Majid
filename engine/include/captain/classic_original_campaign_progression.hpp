#pragma once
#include "captain/experience.hpp"
#include <array>
#include <cstdint>

namespace captain {
enum class ClassicOriginalCampaignResult : std::uint8_t { win, loss };

// AF79/AF8A followed by AF9E. Uses the full stage word (loss: word >> 2),
// then adds to all eleven physical words454..469 with unsigned saturation.
// The last word may be a display alias; this operation does not assign levels
// or change campaign/opponent-stage metadata.
ExperienceState award_classic_original_campaign_experience(
    const ExperienceState&, ClassicOriginalCampaignResult, const ExperienceContent&);

struct ClassicOriginalCampaignRemapContent {
    // B050 rows for new stages6,12,16 respectively. Values are normalized
    // source-word slots0..9, not raw byte offsets or player IDs.
    std::array<std::array<std::uint8_t, 10>, 3> source_slots{};
};

// B076 saves the ten persistent words before B08A writes any destination.
// Duplicate sources are valid. Word10 is preserved; all other stages are a
// no-op and consume no row. Only the selected row needs valid source slots.
std::array<std::uint16_t, 11> remap_classic_original_campaign_experience(
    const std::array<std::uint16_t, 11>&, std::uint8_t new_stage,
    const ClassicOriginalCampaignRemapContent&);
}
