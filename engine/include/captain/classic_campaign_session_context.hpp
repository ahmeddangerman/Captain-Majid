#pragma once
#include "captain/classic_result_route.hpp"
#include "captain/prepared_defender_sequence.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace captain {
enum class ClassicCompletedMatchStage : std::uint8_t { summary,continued,ending };
// Exact original facts. There are no fabricated five-kick taken counts.
struct ClassicOriginalPenaltySummary {
    std::array<std::uint8_t,2> regulation_goals{},goals610{};
    std::uint8_t counter616=0,pair617=0,first_side619=0;
};
// Historical summary, independent of the next fixture's mutable goals/XP.
struct ClassicCompletedMatchRecord {
    ClassicCompletedMatchStage stage=ClassicCompletedMatchStage::summary;
    std::uint8_t finished_stage26=0,finished_period27=1;
    ClassicResultRoute route=ClassicResultRoute::home_win_scene;
    std::array<std::uint8_t,2> goals{};
    std::optional<ClassicOriginalPenaltySummary> penalties{};
    std::optional<std::uint8_t> resumed_stage26{};
    std::optional<std::uint16_t> awarded_base{};
    std::vector<std::uint8_t> changed_types{};
};
struct ClassicCampaignSessionContext {
    // Physical408..42F records, not a second copy of the active home roster.
    std::optional<std::array<FieldPlayerState,10>> reserves{};
    std::optional<std::uint8_t> misugi44d{};
    std::optional<ClassicCompletedMatchRecord> last_result{};
};
}
