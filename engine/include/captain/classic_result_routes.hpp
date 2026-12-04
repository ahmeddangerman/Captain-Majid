#pragma once
#include "captain/classic_original_campaign_progression.hpp"
#include "captain/classic_result_route.hpp"
#include <array>
#include <cstdint>
#include <istream>
#include <optional>

namespace captain {
struct ClassicOriginalResultRoutes {
    std::array<std::uint8_t,34> loss_destination{};
    std::array<std::uint8_t,34> win_event{};
};
void validate_classic_original_result_routes(const ClassicOriginalResultRoutes&);
// Exactly68 bounded bytes. The enclosing pack reader owns trailing-data checks.
ClassicOriginalResultRoutes read_classic_original_result_routes(std::istream&);

struct ClassicOriginalResultPlan {
    // Award consumes the OLD stage before a subsequent stage26 store.
    std::optional<ClassicOriginalCampaignResult> award{};
    std::optional<std::uint8_t> stage26_written{};
    bool ending=false;
    bool run_c578=false;
    bool run_b050=false;
    std::optional<std::uint8_t> mode446_written{};
};
// Pure operation plan, not an XP/metadata/fixture mutation or event executor.
// finished_stage is the immutable completed-match source, not the mutable
// current stage. Draw advancement32->33 has already been committed upstream.
ClassicOriginalResultPlan resolve_classic_original_result_plan(
    std::uint8_t finished_stage,ClassicResultRoute,const ClassicOriginalResultRoutes&);
}
