#include "captain/classic_original_campaign_progression.hpp"
#include <stdexcept>

namespace captain {
ExperienceState award_classic_original_campaign_experience(
    const ExperienceState& state, ClassicOriginalCampaignResult result, const ExperienceContent& content) {
    if (state.opponent_stage >= content.stage_bases.size())
        throw std::invalid_argument("Original campaign award stage outside content");
    if (result != ClassicOriginalCampaignResult::win && result != ClassicOriginalCampaignResult::loss)
        throw std::invalid_argument("Invalid original campaign result");
    const auto reward = static_cast<std::uint32_t>(content.stage_bases[state.opponent_stage]) >>
        (result == ClassicOriginalCampaignResult::loss ? 2u : 0u);
    auto out = state;
    for (auto& value : out.totals) {
        const auto total = static_cast<std::uint32_t>(value) + reward;
        value = static_cast<std::uint16_t>(total > 65535u ? 65535u : total);
    }
    return out;
}
std::array<std::uint16_t, 11> remap_classic_original_campaign_experience(
    const std::array<std::uint16_t, 11>& totals, std::uint8_t new_stage,
    const ClassicOriginalCampaignRemapContent& content) {
    std::size_t row_index = 0;
    switch (new_stage) {
    case 6: row_index = 0; break;
    case 12: row_index = 1; break;
    case 16: row_index = 2; break;
    default: return totals;
    }
    const auto& row = content.source_slots[row_index];
    for (const auto source : row)
        if (source >= 10) throw std::invalid_argument("Original campaign remap source outside ten-word image");
    auto out = totals;
    for (std::size_t destination = 0; destination < row.size(); ++destination)
        out[destination] = totals[row[destination]];
    return out;
}
}
