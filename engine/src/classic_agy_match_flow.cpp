#include "captain/classic_agy_match_flow.hpp"

#include <stdexcept>

namespace captain {
namespace {

void require_stage(const ClassicMatchFlowState& flow, ClassicMatchFlowStage stage, const char* message) {
    if (flow.stage != stage) throw std::invalid_argument(message);
}

ClassicResultRoute route_for(ClassicMatchOutcome outcome) {
    return outcome == ClassicMatchOutcome::home_win ? ClassicResultRoute::home_win_scene
                                                     : ClassicResultRoute::loss_scene;
}

} // namespace

ClassicMatchFlowState begin_classic_match_flow(const ClassicOriginalPeriodContext& original) {
    if (original.opening_kickoff_side != 0u && original.opening_kickoff_side != 11u) {
        throw std::invalid_argument("Opening kickoff side must be 0 or 11");
    }
    if (original.stage >= 34u) throw std::invalid_argument("Classic stage must be in 0..33");
    ClassicMatchFlowState flow{};
    flow.original = original;
    return flow;
}

MatchScoreContext classic_match_flow_score(const ClassicMatchFlowState& flow) noexcept {
    return MatchScoreContext{flow.home_goals, flow.away_goals,
                             static_cast<std::uint8_t>(flow.period)};
}

ClassicMatchFlowState record_classic_flow_goal(const ClassicMatchFlowState& flow, std::uint8_t side) {
    require_stage(flow, ClassicMatchFlowStage::playing, "Goals can only be recorded during play");
    ClassicMatchFlowState next = flow;
    if (side == 0u) {
        if (next.home_goals < 255u) ++next.home_goals;
    } else if (side == 11u) {
        if (next.away_goals < 255u) ++next.away_goals;
    } else {
        throw std::invalid_argument("Goal side must be 0 or 11");
    }
    return next;
}

ClassicMatchFlowState end_classic_flow_period(const ClassicMatchFlowState& flow) {
    require_stage(flow, ClassicMatchFlowStage::playing, "Period end requires active play");
    const auto resolution = resolve_original_classic_period_end(
        flow.period, classic_match_flow_score(flow), flow.original);

    ClassicMatchFlowState next = flow;
    next.last_resolution = resolution;
    switch (resolution.action) {
    case ClassicPeriodActionKind::start_next_period:
        next.stage = ClassicMatchFlowStage::interval;
        break;
    case ClassicPeriodActionKind::start_penalty_shootout:
        next.stage = ClassicMatchFlowStage::penalties;
        break;
    case ClassicPeriodActionKind::finish_match:
        next.stage = ClassicMatchFlowStage::finished;
        next.summary = summarize_classic_match_result(flow.period, classic_match_flow_score(flow));
        next.result_route = resolution.result_route;
        break;
    }
    return next;
}

ClassicMatchFlowState start_classic_flow_next_period(const ClassicMatchFlowState& flow) {
    require_stage(flow, ClassicMatchFlowStage::interval, "Next period requires the interval stage");
    if (!flow.last_resolution || !flow.last_resolution->next_period) {
        throw std::invalid_argument("Interval is missing its resolved next period");
    }
    ClassicMatchFlowState next = flow;
    next.period = *flow.last_resolution->next_period;
    next.stage = ClassicMatchFlowStage::playing;
    return next;
}

ClassicMatchFlowState begin_classic_flow_penalties(
    const ClassicMatchFlowState& flow,
    const ClassicPenaltyOrder& order,
    std::uint8_t first_kicker_side) {
    require_stage(flow, ClassicMatchFlowStage::penalties, "Penalty setup requires the penalties stage");
    if (flow.penalties) throw std::invalid_argument("Penalty shootout already started");
    if (flow.last_resolution && flow.last_resolution->penalty_first_kicker_side &&
        *flow.last_resolution->penalty_first_kicker_side != first_kicker_side) {
        throw std::invalid_argument("First kicker disagrees with the original random sample");
    }
    ClassicMatchFlowState next = flow;
    next.penalties = start_classic_penalty_session(order, first_kicker_side);
    return next;
}

ClassicMatchFlowState record_classic_flow_penalty(
    const ClassicMatchFlowState& flow,
    ClassicPenaltyDirection kick_direction,
    ClassicPenaltyDirection keeper_direction,
    bool goal_scored) {
    require_stage(flow, ClassicMatchFlowStage::penalties, "Penalty kick requires the penalties stage");
    if (!flow.penalties) throw std::invalid_argument("Penalty shootout has not been set up");

    ClassicMatchFlowState next = flow;
    next.penalties = apply_classic_penalty_kick_outcome(*flow.penalties, kick_direction, keeper_direction, goal_scored);
    if (next.penalties->tally.complete) {
        next.stage = ClassicMatchFlowStage::finished;
        next.summary = summarize_classic_match_result(flow.period, classic_match_flow_score(flow), next.penalties->tally);
        next.result_route = route_for(next.summary->outcome);
    }
    return next;
}

} // namespace captain
