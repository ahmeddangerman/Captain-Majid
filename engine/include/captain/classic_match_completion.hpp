#pragma once
#include "captain/classic_result_routes.hpp"
#include "captain/phase_session.hpp"
#include <cstdint>
#include <optional>

namespace captain {
// Inserts only the immutable summary. No reward, roster or fixture mutation.
PhaseSessionState prepare_classic_original_match_summary(const PhaseSessionState&);

struct ClassicOriginalMatchRewards {
    ClassicOriginalResultPlan plan;
    ExperienceState experience;
    std::optional<std::uint8_t> misugi44d{};
    std::optional<std::uint16_t> awarded_base{};
};
// Pure proposal from a canonical pending summary. Only ten persistent XP
// words are returned as awarded/remapped; physical scratchword10 is retained.
// The caller separately commits result history, levels and fixture metadata.
ClassicOriginalMatchRewards resolve_classic_original_match_rewards(
    const PhaseSessionState&,const ClassicOriginalResultRoutes&,const ExperienceContent&,
    const ClassicOriginalCampaignRemapContent&);
}
