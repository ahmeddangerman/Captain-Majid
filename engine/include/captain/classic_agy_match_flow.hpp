#pragma once

#include "captain/classic_penalty_session.hpp"

#include <cstdint>
#include <optional>

namespace captain {

struct MatchRuntimeState;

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

// Bank 01 $B3B5,X halftime commentary ID indexed by original stage $0026 (0..33):
// stages 6..11 -> 73, stages 22..24 -> 75, all other stages -> 71.
std::uint8_t classic_halftime_commentary_id(std::uint8_t stage);

// Bank 00 $8170..$8188 & $83FE,X stage story cutscene gate: returns the
// cutscene ID only when stage > seen_story and $83FE[stage] != 0
// (stage 9 -> 10, stage 32 -> 33; otherwise std::nullopt).
std::optional<std::uint8_t> classic_halftime_story_cutscene_id(
    std::uint8_t stage,
    std::uint8_t seen_story);

// Synchronizes ClassicMatchFlowState from a live MatchRuntimeState snapshot so
// Win32/SDL2 frontends can drive flow progression directly after step_match.
void sync_classic_match_flow(const MatchRuntimeState& runtime, ClassicMatchFlowState& flow);

} // namespace captain
