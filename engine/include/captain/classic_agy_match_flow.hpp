#pragma once

#include "captain/classic_penalty_session.hpp"

#include <cstdint>
#include <optional>

namespace captain {

// Pure match-progression sequencer that chains the original period-end rule
// (resolve_original_classic_period_end), the penalty session and the result
// summary. It does not run field play, timing or presentation; callers report
// goals and period ends from the gameplay engine.
enum class ClassicMatchFlowStage : std::uint8_t { playing, interval, penalties, finished };

struct ClassicMatchFlowState {
    ClassicOriginalPeriodContext original{};
    ClassicMatchFlowStage stage = ClassicMatchFlowStage::playing;
    ClassicMatchPeriod period = ClassicMatchPeriod::first_half;
    std::uint8_t home_goals = 0;
    std::uint8_t away_goals = 0;
    std::optional<ClassicPeriodResolution> last_resolution{};
    std::optional<ClassicPenaltySessionState> penalties{};
    std::optional<ClassicMatchResultSummary> summary{};
    std::optional<ClassicResultRoute> result_route{};
};

ClassicMatchFlowState begin_classic_match_flow(const ClassicOriginalPeriodContext& original);

MatchScoreContext classic_match_flow_score(const ClassicMatchFlowState& flow) noexcept;

// side 0 = home goal, 11 = away goal. Only valid while playing; goal counts saturate at 255.
ClassicMatchFlowState record_classic_flow_goal(const ClassicMatchFlowState& flow, std::uint8_t side);

// Applies the original period-end decision for the current period and score.
ClassicMatchFlowState end_classic_flow_period(const ClassicMatchFlowState& flow);

// interval -> playing in the resolved next period.
ClassicMatchFlowState start_classic_flow_next_period(const ClassicMatchFlowState& flow);

// penalties stage only. first_kicker_side must match the resolved side when the
// original random sample was supplied; otherwise the caller provides it explicitly.
ClassicMatchFlowState begin_classic_flow_penalties(
    const ClassicMatchFlowState& flow,
    const ClassicPenaltyOrder& order,
    std::uint8_t first_kicker_side);

ClassicMatchFlowState record_classic_flow_penalty(
    const ClassicMatchFlowState& flow,
    ClassicPenaltyDirection kick_direction,
    ClassicPenaltyDirection keeper_direction,
    bool goal_scored);

} // namespace captain
