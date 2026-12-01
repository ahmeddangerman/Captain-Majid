#include "captain/classic_agy_match_flow.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {

template <typename Fn>
void expect_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

using captain::ClassicMatchFlowStage;
using captain::ClassicMatchPeriod;
using captain::ClassicPenaltyDirection;
using captain::ClassicResultRoute;

captain::ClassicOriginalPeriodContext context(std::uint8_t stage, std::uint8_t opponent = 3u) {
    captain::ClassicOriginalPeriodContext c{};
    c.stage = stage;
    c.opponent_team = opponent;
    c.opening_kickoff_side = 0u;
    return c;
}

void test_regulation_home_win() {
    auto flow = captain::begin_classic_match_flow(context(2u));
    flow = captain::record_classic_flow_goal(flow, 0u);
    flow = captain::end_classic_flow_period(flow);
    assert(flow.stage == ClassicMatchFlowStage::interval);
    assert(flow.last_resolution->next_clock_remaining == 180u);
    assert(flow.last_resolution->next_kickoff_side == 11u);
    expect_invalid([&] { captain::record_classic_flow_goal(flow, 0u); }); // no goals during interval

    flow = captain::start_classic_flow_next_period(flow);
    assert(flow.period == ClassicMatchPeriod::second_half && flow.stage == ClassicMatchFlowStage::playing);
    flow = captain::record_classic_flow_goal(flow, 11u);
    flow = captain::record_classic_flow_goal(flow, 0u);
    flow = captain::end_classic_flow_period(flow);
    assert(flow.stage == ClassicMatchFlowStage::finished);
    assert(flow.summary->outcome == captain::ClassicMatchOutcome::home_win);
    assert(flow.summary->home_goals == 2u && flow.summary->away_goals == 1u);
    assert(flow.result_route == ClassicResultRoute::home_win_scene);
    expect_invalid([&] { captain::end_classic_flow_period(flow); });
}

void test_extended_clock_and_immediate_penalties() {
    // Opponent 18 uses the 210-tick regulation row; stage 6 ties go straight to penalties.
    captain::ClassicOriginalPeriodContext c = context(6u, 18u);
    c.penalty_start_random = std::uint8_t{0x80u}; // bit 7 -> away kicks first
    auto flow = captain::begin_classic_match_flow(c);
    flow = captain::end_classic_flow_period(flow);
    assert(flow.last_resolution->next_clock_remaining == 210u);
    flow = captain::start_classic_flow_next_period(flow);
    flow = captain::end_classic_flow_period(flow);
    assert(flow.stage == ClassicMatchFlowStage::penalties);
    assert(flow.last_resolution->penalty_first_kicker_side == std::uint8_t{11u});

    const captain::ClassicPenaltyOrder order{};
    expect_invalid([&] { captain::begin_classic_flow_penalties(flow, order, 0u); }); // disagrees with sample
    flow = captain::begin_classic_flow_penalties(flow, order, 11u);

    // Away scores all, home misses all -> away clinches after home's 3rd miss (3-0, home 2 left).
    for (int round = 0; round < 3; ++round) {
        flow = captain::record_classic_flow_penalty(flow, ClassicPenaltyDirection::left, ClassicPenaltyDirection::right, true);
        if (flow.stage == ClassicMatchFlowStage::finished) break;
        flow = captain::record_classic_flow_penalty(flow, ClassicPenaltyDirection::center, ClassicPenaltyDirection::center, false);
    }
    assert(flow.stage == ClassicMatchFlowStage::finished);
    assert(flow.summary->decided_by_penalties);
    assert(flow.summary->outcome == captain::ClassicMatchOutcome::away_win);
    assert(flow.result_route == ClassicResultRoute::loss_scene);
}

void test_extra_time_routes() {
    // Normal stage: tie -> ET halves (90 ticks, kickoff sides 0 then 11) -> tie -> penalties.
    auto flow = captain::begin_classic_match_flow(context(3u));
    flow = captain::start_classic_flow_next_period(captain::end_classic_flow_period(flow));
    flow = captain::end_classic_flow_period(flow);
    assert(flow.stage == ClassicMatchFlowStage::interval);
    assert(flow.last_resolution->next_period == ClassicMatchPeriod::extra_first_half);
    assert(flow.last_resolution->next_clock_remaining == 90u);
    assert(flow.last_resolution->next_kickoff_side == 0u);
    flow = captain::start_classic_flow_next_period(flow);
    flow = captain::end_classic_flow_period(flow);
    assert(flow.last_resolution->next_kickoff_side == 11u);
    flow = captain::start_classic_flow_next_period(flow);
    flow = captain::end_classic_flow_period(flow);
    assert(flow.stage == ClassicMatchFlowStage::penalties);

    // Stage 22: tied regulation ends immediately on the loss scene.
    auto s22 = captain::begin_classic_match_flow(context(22u));
    s22 = captain::start_classic_flow_next_period(captain::end_classic_flow_period(s22));
    s22 = captain::end_classic_flow_period(s22);
    assert(s22.stage == ClassicMatchFlowStage::finished);
    assert(s22.result_route == ClassicResultRoute::loss_scene);

    // Stage 32: tie after extra time advances.
    auto s32 = captain::begin_classic_match_flow(context(32u));
    for (int i = 0; i < 3; ++i) s32 = captain::start_classic_flow_next_period(captain::end_classic_flow_period(s32));
    s32 = captain::end_classic_flow_period(s32);
    assert(s32.stage == ClassicMatchFlowStage::finished);
    assert(s32.result_route == ClassicResultRoute::advance_after_draw);

    expect_invalid([] { captain::begin_classic_match_flow(context(34u)); });
}

} // namespace

int main() {
    test_regulation_home_win();
    test_extended_clock_and_immediate_penalties();
    test_extra_time_routes();
    std::cout << "PASS classic_agy_match_flow_tests\n";
    return 0;
}
