#include "captain/classic_agy_match_flow.hpp"
#include "captain/match_runtime.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {

void require(bool condition, const char* message) {
    assert(condition);
    if (!condition) throw std::runtime_error(message);
}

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

void test_halftime_commentary_and_cutscenes() {
    for (std::uint8_t stage = 0u; stage < 34u; ++stage) {
        const std::uint8_t expected = (stage >= 6u && stage <= 11u) ? 73u
            : (stage >= 22u && stage <= 24u) ? 75u
                                             : 71u;
        require(captain::classic_halftime_commentary_id(stage) == expected, "Unexpected halftime commentary ID");

        const auto cutscene = captain::classic_halftime_story_cutscene_id(stage, 0u);
        if (stage == 9u) {
            require(cutscene == std::optional<std::uint8_t>{std::uint8_t{10}}, "Stage 9 halftime should trigger cutscene 10");
        } else if (stage == 32u) {
            require(cutscene == std::optional<std::uint8_t>{std::uint8_t{33}}, "Stage 32 halftime should trigger cutscene 33");
        } else {
            require(!cutscene.has_value(), "Other stages have no halftime $83FE story cutscene");
        }
    }

    require(captain::classic_halftime_story_cutscene_id(9u, 8u) == std::optional<std::uint8_t>{std::uint8_t{10}},
        "Stage 9 with seen_story=8 should play cutscene 10");
    require(!captain::classic_halftime_story_cutscene_id(9u, 9u).has_value(),
        "Stage 9 with seen_story=9 should skip cutscene");
    require(captain::classic_halftime_story_cutscene_id(32u, 31u) == std::optional<std::uint8_t>{std::uint8_t{33}},
        "Stage 32 with seen_story=31 should play cutscene 33");
    require(!captain::classic_halftime_story_cutscene_id(32u, 32u).has_value(),
        "Stage 32 with seen_story=32 should skip cutscene");

    expect_invalid([] { captain::classic_halftime_commentary_id(34u); });
    expect_invalid([] { captain::classic_halftime_story_cutscene_id(34u, 0u); });
}

std::unique_ptr<captain::MatchRuntimeState> make_lifecycle_runtime(
    std::uint8_t stage,
    std::uint8_t period27,
    captain::ClassicMatchLifecycleStage lc_stage,
    captain::FieldSessionPhase phase,
    std::uint8_t left_goals,
    std::uint8_t right_goals) {
    auto rt = std::make_unique<captain::MatchRuntimeState>();
    auto& s = rt->session;
    s.phase = phase;
    s.current.field.side = 0u;
    s.score = captain::MatchScoreContext{left_goals, right_goals, period27 <= 3u ? period27 : std::uint8_t{4}};
    s.experience = captain::ExperienceState{};
    s.experience->opponent_stage = stage;
    s.action = captain::ActionContext{};
    s.recovery = captain::RecoveryContext{};
    s.control = captain::ControlContext{};
    s.scheduling = captain::SchedulingContext{};
    s.lifecycle = captain::ClassicMatchLifecycleContext{};
    s.lifecycle->stage = lc_stage;
    s.lifecycle->period27 = period27;
    s.lifecycle->opening44f = std::uint8_t{0};
    s.lifecycle->opponent2b = static_cast<std::uint8_t>(stage + 3u);
    return rt;
}

void test_sync_classic_match_flow_lifecycle_and_pk() {
    captain::ClassicMatchFlowState flow{};

    // Opening kickoff -> timed play (2nd half, 2-1) -> ET interval (dispatch wins over incremented period27).
    auto rt = make_lifecycle_runtime(1u, 0u, captain::ClassicMatchLifecycleStage::opening_kickoff,
        captain::FieldSessionPhase::goal_kickoff_pending, 0u, 0u);
    captain::sync_classic_match_flow(*rt, flow);
    require(flow.stage == ClassicMatchFlowStage::playing && flow.period == ClassicMatchPeriod::first_half &&
            flow.original.stage == 1u && flow.home_goals == 0u && flow.away_goals == 0u,
        "Opening kickoff should sync to clean first-half playing state");

    rt = make_lifecycle_runtime(1u, 1u, captain::ClassicMatchLifecycleStage::timed_match,
        captain::FieldSessionPhase::player_control, 2u, 1u);
    captain::sync_classic_match_flow(*rt, flow);
    require(flow.stage == ClassicMatchFlowStage::playing && flow.period == ClassicMatchPeriod::second_half &&
            flow.home_goals == 2u && flow.away_goals == 1u,
        "Timed match sync should reflect current period and score");

    rt = make_lifecycle_runtime(1u, 2u, captain::ClassicMatchLifecycleStage::interval,
        captain::FieldSessionPhase::observed_interval_stamina, 1u, 1u);
    rt->session.lifecycle->dispatch = captain::ClassicPeriodDispatchContext{1u, 1u, 4u, 0u, {1u, 1u}};
    captain::sync_classic_match_flow(*rt, flow);
    require(flow.stage == ClassicMatchFlowStage::interval && flow.period == ClassicMatchPeriod::second_half &&
            flow.last_resolution && flow.last_resolution->next_period == ClassicMatchPeriod::extra_first_half &&
            flow.last_resolution->next_clock_remaining == 90u,
        "Interval sync should use dispatch->finished_period27 and resolve ET interval");

    // Penalty shootout progression: order -> 1st kick -> completion -> 521 (with merged score 5-4 over 1-1 reg).
    auto pk_rt = make_lifecycle_runtime(6u, 4u, captain::ClassicMatchLifecycleStage::penalties,
        captain::FieldSessionPhase::penalty_shootout_pending, 1u, 1u);
    pk_rt->session.lifecycle->dispatch = captain::ClassicPeriodDispatchContext{1u, 6u, 9u, 0u, {1u, 1u}};
    pk_rt->session.original_penalty = captain::ClassicOriginalPenaltyContext{};
    pk_rt->session.original_penalty->stage = captain::ClassicOriginalPenaltyStage::order_entry;
    pk_rt->session.original_penalty->goals610 = {0u, 0u};
    pk_rt->session.original_penalty->regulation_goals = {1u, 1u};
    captain::sync_classic_match_flow(*pk_rt, flow);
    require(flow.stage == ClassicMatchFlowStage::penalties && !flow.penalties.has_value(),
        "PK order entry should sync to penalties without active duel order");

    pk_rt->session.original_penalty->stage = captain::ClassicOriginalPenaltyStage::opening_presentation;
    pk_rt->session.original_penalty->order431 = {9u, 10u, 8u, 7u, 6u, 1u, 2u, 3u, 4u, 5u};
    pk_rt->session.original_penalty->order_known_mask = 1023u;
    pk_rt->session.original_penalty->first_side619 = std::uint8_t{0};
    captain::sync_classic_match_flow(*pk_rt, flow);
    require(flow.stage == ClassicMatchFlowStage::penalties && flow.penalties &&
            flow.penalties->order.home_kickers[0] == 9u && flow.penalties->order.away_kickers[0] == 16u &&
            flow.penalties->tally.first_kicker_side == 0u,
        "PK opening presentation should populate kicker order and first side");

    // First kick at credit_result -> decide_round increments goals610 before cursor updates.
    pk_rt->session.action->action = 7u;                      // left
    pk_rt->session.keeper_menu_action = std::uint8_t{9};     // right
    pk_rt->session.area_sequence_result = 0u; // goal
    pk_rt->session.original_penalty->stage = captain::ClassicOriginalPenaltyStage::decide_round;
    pk_rt->session.original_penalty->goals610 = {1u, 0u};
    captain::sync_classic_match_flow(*pk_rt, flow);
    require(flow.penalties && flow.penalties->history.size() == 1u &&
            flow.penalties->history[0].goal_scored &&
            flow.penalties->history[0].kick_direction == ClassicPenaltyDirection::left &&
            flow.penalties->history[0].keeper_direction == ClassicPenaltyDirection::right &&
            flow.penalties->tally.home_taken == 1u && flow.penalties->tally.home_scored == 1u,
        "PK decide_round should append the settled kick record");

    // Jump straight to 521 with merged score 5-4 over 1-1 regulation (e.g. cold sync at match end).
    captain::ClassicMatchFlowState cold_flow{};
    pk_rt->session.phase = captain::FieldSessionPhase::match_result_pending;
    pk_rt->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::result_pending;
    pk_rt->session.score = captain::MatchScoreContext{5u, 4u, 4u};
    pk_rt->session.area_defender_cursor = 8u;
    pk_rt->session.original_penalty->stage = captain::ClassicOriginalPenaltyStage::complete;
    pk_rt->session.original_penalty->goals610 = {4u, 3u};
    captain::sync_classic_match_flow(*pk_rt, cold_flow);
    require(cold_flow.stage == ClassicMatchFlowStage::finished &&
            cold_flow.home_goals == 1u && cold_flow.away_goals == 1u &&
            cold_flow.summary && cold_flow.summary->decided_by_penalties &&
            cold_flow.summary->outcome == captain::ClassicMatchOutcome::home_win &&
            cold_flow.result_route == ClassicResultRoute::home_win_scene,
        "PK completion at 521 should summarize tied regulation score with shootout outcome");

    // Stage 32 draw after ET where experience->opponent_stage already advanced to 33.
    auto draw32 = make_lifecycle_runtime(33u, 3u, captain::ClassicMatchLifecycleStage::result_pending,
        captain::FieldSessionPhase::match_result_pending, 1u, 1u);
    draw32->session.lifecycle->dispatch = captain::ClassicPeriodDispatchContext{3u, 32u, 35u, 0u, {1u, 1u}};
    captain::ClassicMatchFlowState flow32{};
    captain::sync_classic_match_flow(*draw32, flow32);
    require(flow32.stage == ClassicMatchFlowStage::finished &&
            flow32.original.stage == 32u &&
            flow32.summary && flow32.summary->outcome == captain::ClassicMatchOutcome::draw &&
            flow32.result_route == ClassicResultRoute::advance_after_draw,
        "Stage 32 draw should preserve stage 32 from dispatch and select advance_after_draw");

    // Stage 33 ending after ET + PK summary (dispatch/original_penalty reset, last_result preserved).
    auto ending = make_lifecycle_runtime(33u, 5u, captain::ClassicMatchLifecycleStage::ending,
        captain::FieldSessionPhase::match_result_pending, 6u, 5u);
    ending->session.campaign = captain::ClassicCampaignSessionContext{};
    ending->session.campaign->last_result = captain::ClassicCompletedMatchRecord{
        captain::ClassicCompletedMatchStage::ending,
        32u, 4u, ClassicResultRoute::home_win_scene, {6u, 5u},
        captain::ClassicOriginalPenaltySummary{{1u, 1u}, {5u, 4u}, 10u, 4u, 0u},
        std::nullopt, std::nullopt, {}
    };
    captain::ClassicMatchFlowState end_flow{};
    captain::sync_classic_match_flow(*ending, end_flow);
    require(end_flow.stage == ClassicMatchFlowStage::finished &&
            end_flow.original.stage == 32u &&
            end_flow.period == ClassicMatchPeriod::extra_second_half &&
            end_flow.summary && end_flow.summary->decided_by_penalties &&
            end_flow.summary->outcome == captain::ClassicMatchOutcome::home_win &&
            end_flow.result_route == ClassicResultRoute::home_win_scene,
        "Ending stage should reconstruct PK summary and finished stage from last_result");

    // Next fixture opening kickoff resets previous finished flow cleanly.
    auto next_fixture = make_lifecycle_runtime(1u, 0u, captain::ClassicMatchLifecycleStage::opening_kickoff,
        captain::FieldSessionPhase::goal_kickoff_pending, 0u, 0u);
    next_fixture->session.campaign = captain::ClassicCampaignSessionContext{};
    next_fixture->session.campaign->last_result = captain::ClassicCompletedMatchRecord{};
    next_fixture->session.campaign->last_result->stage = captain::ClassicCompletedMatchStage::continued;
    next_fixture->session.campaign->last_result->finished_stage26 = 0u;
    next_fixture->session.campaign->last_result->resumed_stage26 = std::uint8_t{1};
    captain::sync_classic_match_flow(*next_fixture, cold_flow);
    require(cold_flow.stage == ClassicMatchFlowStage::playing &&
            cold_flow.original.stage == 1u && !cold_flow.penalties && !cold_flow.summary &&
            !cold_flow.result_route,
        "New fixture opening kickoff should clear prior finished match summary/penalties");
}

} // namespace

int main() {
    test_regulation_home_win();
    test_extended_clock_and_immediate_penalties();
    test_extra_time_routes();
    test_halftime_commentary_and_cutscenes();
    test_sync_classic_match_flow_lifecycle_and_pk();
    std::cout << "PASS classic_agy_match_flow_tests\n";
    return 0;
}
