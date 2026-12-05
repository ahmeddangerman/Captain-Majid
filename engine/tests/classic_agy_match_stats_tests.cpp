#include "captain/classic_agy_match_stats.hpp"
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

using captain::ClassicMatchPeriod;
using captain::ClassicStatEvent;
using captain::ClassicStatEventKind;

void test_event_accumulation_and_score_check() {
    captain::ClassicMatchStats stats{};

    // Home: 3 possession ticks, a completed pass, a saved shot on target, then Tsubasa (slot 9, type 1) scores.
    for (int i = 0; i < 3; ++i) {
        stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::possession_tick, 0u, 0u, 0u, ClassicMatchPeriod::first_half, 150u});
    }
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::pass_complete, 0u, 7u, 8u, ClassicMatchPeriod::first_half, 149u});
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::shot_on_target, 0u, 9u, 1u, ClassicMatchPeriod::first_half, 148u});
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::keeper_save, 11u, 11u, 40u, ClassicMatchPeriod::first_half, 148u});
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::goal, 0u, 9u, 1u, ClassicMatchPeriod::second_half, 61u});

    // Away: 1 possession tick, a missed shot, an interception and a special move.
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::possession_tick, 11u, 0u, 0u, ClassicMatchPeriod::second_half, 60u});
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::shot, 11u, 20u, 0u, ClassicMatchPeriod::second_half, 59u});
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::interception, 11u, 14u, 0u, ClassicMatchPeriod::second_half, 58u});
    stats = captain::record_classic_stat_event(stats, {ClassicStatEventKind::special_move, 11u, 21u, 36u, ClassicMatchPeriod::second_half, 57u});

    const auto& home = stats.teams[0];
    const auto& away = stats.teams[1];
    assert(home.goals == 1u && home.shots == 2u && home.shots_on_target == 2u);
    assert(home.passes_attempted == 1u && home.passes_completed == 1u);
    assert(home.possession_ticks == 3u);
    assert(away.keeper_saves == 1u && away.shots == 1u && away.shots_on_target == 0u);
    assert(away.interceptions == 1u && away.special_moves == 1u && away.possession_ticks == 1u);
    assert(stats.goals.size() == 1u);
    assert(stats.goals[0].scorer_id == 9u && stats.goals[0].scorer_type == 1u);
    assert(stats.goals[0].period == ClassicMatchPeriod::second_half && stats.goals[0].clock_remaining == 61u);

    // 3 of 4 ticks -> 75% / 25%; empty stats -> 50 / 50.
    assert(captain::classic_possession_percent(stats, 0u) == 75u);
    assert(captain::classic_possession_percent(stats, 11u) == 25u);
    assert(captain::classic_possession_percent(captain::ClassicMatchStats{}, 0u) == 50u);

    captain::verify_classic_stats_against_score(stats, {1u, 0u, 1u});
    expect_invalid([&] { captain::verify_classic_stats_against_score(stats, {1u, 1u, 1u}); });
    expect_invalid([&] { captain::verify_classic_stats_against_score(stats, {2u, 0u, 1u}); });
}

void test_rejections_and_saturation() {
    const captain::ClassicMatchStats empty{};
    // Invalid side, a slot from the other team, slot > 21, or an outfield player credited with a save.
    expect_invalid([&] { captain::record_classic_stat_event(empty, {ClassicStatEventKind::shot, 1u, 9u, 1u, ClassicMatchPeriod::first_half, 10u}); });
    expect_invalid([&] { captain::record_classic_stat_event(empty, {ClassicStatEventKind::shot, 0u, 15u, 0u, ClassicMatchPeriod::first_half, 10u}); });
    expect_invalid([&] { captain::record_classic_stat_event(empty, {ClassicStatEventKind::shot, 11u, 22u, 0u, ClassicMatchPeriod::first_half, 10u}); });
    expect_invalid([&] { captain::record_classic_stat_event(empty, {ClassicStatEventKind::keeper_save, 0u, 4u, 4u, ClassicMatchPeriod::first_half, 10u}); });

    // Counters saturate instead of wrapping.
    captain::ClassicMatchStats near_max{};
    near_max.teams[0].shots = 65535u;
    near_max.teams[0].shots_on_target = 65534u;
    const auto saturated = captain::record_classic_stat_event(
        near_max, {ClassicStatEventKind::shot_on_target, 0u, 10u, 2u, ClassicMatchPeriod::extra_first_half, 30u});
    assert(saturated.teams[0].shots == 65535u);
    assert(saturated.teams[0].shots_on_target == 65535u);
    // Source aggregate is unchanged (pure function).
    assert(near_max.teams[0].shots_on_target == 65534u);
}

std::unique_ptr<captain::MatchRuntimeState> make_stats_runtime(
    std::uint64_t seq,
    captain::FieldSessionPhase phase,
    std::uint8_t side,
    std::uint8_t ball_owner,
    std::uint16_t clock_remaining,
    std::uint8_t left_goals = 0u,
    std::uint8_t right_goals = 0u,
    std::uint8_t period27 = 0u) {
    auto rt = std::make_unique<captain::MatchRuntimeState>();
    rt->last_sequence = seq;
    auto& s = rt->session;
    s.phase = phase;
    s.current.field.side = side;
    s.current.field.ball_owner = ball_owner;
    s.current.field.roster[9].type = 1u;
    s.current.field.roster[10].type = 2u;
    s.current.field.roster[20].type = 23u;
    s.current.field.roster[11].type = 40u;
    s.current.clock.remaining = clock_remaining;
    s.score = captain::MatchScoreContext{left_goals, right_goals, period27};
    s.action = captain::ActionContext{};
    s.recovery = captain::RecoveryContext{};
    s.control = captain::ControlContext{};
    s.scheduling = captain::SchedulingContext{};
    s.lifecycle = captain::ClassicMatchLifecycleContext{};
    s.lifecycle->stage = captain::ClassicMatchLifecycleStage::timed_match;
    s.lifecycle->period27 = period27;
    return rt;
}

void test_observe_classic_match_stats_step_progression() {
    captain::ClassicMatchStats stats{};

    // 1. Sequence rejection / non-progression must leave stats untouched.
    {
        auto b = make_stats_runtime(5u, captain::FieldSessionPhase::player_control, 0u, 9u, 150u);
        auto a = make_stats_runtime(5u, captain::FieldSessionPhase::keeper_decided, 0u, 9u, 145u, 1u, 0u);
        captain::observe_classic_match_stats_step(*b, *a, stats);
        require(stats.teams[0].possession_ticks == 0u && stats.goals.empty(),
            "Non-advancing sequence must not record stats");
    }

    // 2. PK shootout / interval / stage reset transitions must be ignored.
    {
        auto b = make_stats_runtime(10u, captain::FieldSessionPhase::penalty_shootout_pending, 0u, 9u, 0u, 1u, 1u, 4u);
        b->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::penalties;
        b->session.original_penalty = captain::ClassicOriginalPenaltyContext{};
        auto a = std::make_unique<captain::MatchRuntimeState>(*b);
        a->last_sequence = 11u;
        a->session.score = captain::MatchScoreContext{5u, 4u, 4u};
        captain::observe_classic_match_stats_step(*b, *a, stats);
        require(stats.teams[0].goals == 0u && stats.goals.empty(),
            "Original PK score merge must not emit live goals");

        auto post_match = make_stats_runtime(12u, captain::FieldSessionPhase::match_result_pending, 0u, 9u, 0u, 2u, 1u, 1u);
        post_match->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::result_pending;
        auto next_stage = make_stats_runtime(13u, captain::FieldSessionPhase::goal_kickoff_pending, 0u, 9u, 180u, 0u, 0u, 0u);
        next_stage->session.lifecycle->stage = captain::ClassicMatchLifecycleStage::opening_kickoff;
        captain::observe_classic_match_stats_step(*post_match, *next_stage, stats);
        require(stats.teams[0].possession_ticks == 0u,
            "Period/stage boundary transitions must not record possession ticks");
    }

    // 3. Regulation & stoppage clock ticks attribute possession by side without menu inflation.
    {
        auto b = make_stats_runtime(20u, captain::FieldSessionPhase::control_clock_pending, 0u, 9u, 180u);
        auto a = std::make_unique<captain::MatchRuntimeState>(*b);
        a->last_sequence = 21u;
        a->session.phase = captain::FieldSessionPhase::field_round_pending;
        a->session.current.clock.remaining = 177u;
        captain::observe_classic_match_stats_step(*b, *a, stats);

        auto menu = std::make_unique<captain::MatchRuntimeState>(*a);
        menu->last_sequence = 22u;
        menu->session.phase = captain::FieldSessionPhase::action_menu_pending;
        captain::observe_classic_match_stats_step(*a, *menu, stats);

        auto extra_b = make_stats_runtime(23u, captain::FieldSessionPhase::control_clock_pending, 11u, 20u, 0u);
        extra_b->session.current.clock.extra_time = 12u;
        auto extra_a = std::make_unique<captain::MatchRuntimeState>(*extra_b);
        extra_a->last_sequence = 24u;
        extra_a->session.phase = captain::FieldSessionPhase::field_round_pending;
        extra_a->session.current.clock.extra_time = 10u;
        captain::observe_classic_match_stats_step(*extra_b, *extra_a, stats);

        require(stats.teams[0].possession_ticks == 3u && stats.teams[1].possession_ticks == 2u,
            "Clock deltas should increment regulation and stoppage possession cleanly");
        require(captain::classic_possession_percent(stats, 0u) == 60u,
            "Possession percent should match 3 vs 2 ticks");
    }

    // 4. Passes completed, intercepted, and direct keeper outlet without double-counting.
    {
        // External flight_arrived -> keeper_interaction (completed pass).
        auto b = make_stats_runtime(30u, captain::FieldSessionPhase::player_control, 0u, 7u, 170u);
        b->pass_stage = captain::MatchPassStage::flight_arrived;
        auto a = make_stats_runtime(31u, captain::FieldSessionPhase::keeper_interaction, 0u, 9u, 170u);
        a->pass_stage = captain::MatchPassStage::none;
        captain::observe_classic_match_stats_step(*b, *a, stats);

        // Ordinary pass flight -> received -> positioned (count once).
        auto ob = make_stats_runtime(32u, captain::FieldSessionPhase::ordinary_pass_flight_arrival, 0u, 9u, 169u);
        auto oa = make_stats_runtime(33u, captain::FieldSessionPhase::ordinary_pass_received, 0u, 10u, 169u);
        auto oa2 = make_stats_runtime(34u, captain::FieldSessionPhase::ordinary_pass_recipient_positioned, 0u, 10u, 169u);
        captain::observe_classic_match_stats_step(*ob, *oa, stats);
        captain::observe_classic_match_stats_step(*oa, *oa2, stats);

        // External flight_cell -> ball_recovery blocked/intercepted by away defender 14.
        auto ib = make_stats_runtime(35u, captain::FieldSessionPhase::player_control, 0u, 3u, 168u);
        ib->pass_stage = captain::MatchPassStage::flight_cell;
        auto ia = make_stats_runtime(36u, captain::FieldSessionPhase::ball_recovery, 0u, 3u, 168u);
        ia->pass_stage = captain::MatchPassStage::none;
        ia->session.recovery->opposing_player = 14u;
        captain::observe_classic_match_stats_step(*ib, *ia, stats);

        // Direct keeper outlet completed pass (away GK 11 -> 20).
        auto kb = make_stats_runtime(37u, captain::FieldSessionPhase::direct_keeper_outlet_flight, 11u, 11u, 165u);
        auto ka = make_stats_runtime(38u, captain::FieldSessionPhase::direct_keeper_outlet_received, 11u, 20u, 165u);
        captain::observe_classic_match_stats_step(*kb, *ka, stats);

        // Restart flight arrival -> area_entry -> possession_pending (count once at flight arrival!).
        auto rb = make_stats_runtime(39u, captain::FieldSessionPhase::restart_flight_arrival, 11u, 14u, 160u);
        auto ra = make_stats_runtime(40u, captain::FieldSessionPhase::restart_area_entry, 11u, 20u, 160u);
        auto ra2 = make_stats_runtime(41u, captain::FieldSessionPhase::restart_possession_pending, 11u, 20u, 160u);
        captain::observe_classic_match_stats_step(*rb, *ra, stats);
        captain::observe_classic_match_stats_step(*ra, *ra2, stats);

        require(stats.teams[0].passes_attempted == 3u && stats.teams[0].passes_completed == 2u,
            "Home pass counts should include 2 completed and 1 intercepted");
        require(stats.teams[1].passes_attempted == 2u && stats.teams[1].passes_completed == 2u &&
                stats.teams[1].interceptions == 1u,
            "Away pass completions and interception count mismatch");
    }

    // 5. Shots: keeper catch save, direct keeper deflect, wall block, post rebound, and goals.
    {
        // Home shot saved cleanly by away GK 11.
        auto sb = make_stats_runtime(50u, captain::FieldSessionPhase::keeper_decided, 0u, 9u, 155u);
        auto sa = make_stats_runtime(51u, captain::FieldSessionPhase::keeper_possession, 11u, 11u, 155u);
        captain::observe_classic_match_stats_step(*sb, *sa, stats);

        // Home shot hits post / rebounds (shot only, not on target).
        auto pb = make_stats_runtime(52u, captain::FieldSessionPhase::keeper_decided, 0u, 10u, 150u);
        auto pa = make_stats_runtime(53u, captain::FieldSessionPhase::ball_recovery, 0u, 10u, 150u);
        captain::observe_classic_match_stats_step(*pb, *pa, stats);

        // Home direct keeper shot deflected (area_sequence_result == 1 -> keeper save + SOT).
        auto db = make_stats_runtime(54u, captain::FieldSessionPhase::direct_keeper_result_pending, 0u, 9u, 148u);
        db->session.action->action = 0u;
        auto da = make_stats_runtime(55u, captain::FieldSessionPhase::direct_keeper_recovery_pending, 0u, 9u, 148u);
        da->session.action->action = 0u;
        da->session.area_sequence_result = 1u;
        captain::observe_classic_match_stats_step(*db, *da, stats);

        // Foul wall blocks home free-kick shot.
        auto wb = make_stats_runtime(56u, captain::FieldSessionPhase::restart_wall_result_ready, 0u, 9u, 140u);
        wb->session.action->action = 0u;
        auto wa = make_stats_runtime(57u, captain::FieldSessionPhase::restart_ball_recovery, 0u, 9u, 140u);
        wa->session.action->action = 0u;
        wa->session.recovery->opposing_player = 13u;
        captain::observe_classic_match_stats_step(*wb, *wa, stats);

        // Attacking special move + defending area_contact special move + keeper special move + goal.
        auto sp_b = make_stats_runtime(58u, captain::FieldSessionPhase::player_control, 0u, 9u, 130u);
        auto sp_a = make_stats_runtime(59u, captain::FieldSessionPhase::field_attack_prepared, 0u, 9u, 130u);
        sp_a->session.recovery->attack_subtype = 5u;
        captain::observe_classic_match_stats_step(*sp_b, *sp_a, stats);

        auto sp_c = make_stats_runtime(60u, captain::FieldSessionPhase::field_contact_prepared, 0u, 9u, 130u);
        sp_c->session.recovery->attack_subtype = 5u;
        sp_c->session.recovery->opposing_player = 14u;
        sp_c->session.area_contact = captain::AreaContactContext{0u, 1u, 4u, 0u, 10u, 5u, 0u, 0u, 0u, 0u, false};
        // Step with same attack_subtype and fresh area_contact (cursor 0): must count def special once, not atk again!
        captain::observe_classic_match_stats_step(*sp_a, *sp_c, stats);

        // Keeper special move prepared (defense_subtype 3).
        auto gk_b = make_stats_runtime(61u, captain::FieldSessionPhase::keeper_presentation_pending, 0u, 9u, 129u);
        gk_b->session.recovery->attack_subtype = 5u;
        auto gk_a = std::make_unique<captain::MatchRuntimeState>(*gk_b);
        gk_a->last_sequence = 62u;
        gk_a->session.phase = captain::FieldSessionPhase::keeper_decided;
        gk_a->session.keeper_decision = captain::KeeperDecisionContext{0u, 0u, 0u, 3u, 0u};
        captain::observe_classic_match_stats_step(*gk_b, *gk_a, stats);

        // Home goal by slot 9 (Drive Shot!). No keeper_save double-count!
        auto gb = std::make_unique<captain::MatchRuntimeState>(*gk_a);
        auto ga = std::make_unique<captain::MatchRuntimeState>(*gb);
        ga->last_sequence = 63u;
        ga->session.phase = captain::FieldSessionPhase::goal_celebration_pending;
        ga->session.score = captain::MatchScoreContext{1u, 0u, 0u};
        captain::observe_classic_match_stats_step(*gb, *ga, stats);

        // Away goal by slot 20 in 2nd half.
        auto ag_b = make_stats_runtime(64u, captain::FieldSessionPhase::keeper_decided, 11u, 20u, 75u, 1u, 0u, 1u);
        auto ag_a = make_stats_runtime(65u, captain::FieldSessionPhase::goal_celebration_pending, 11u, 20u, 75u, 1u, 1u, 1u);
        captain::observe_classic_match_stats_step(*ag_b, *ag_a, stats);
    }

    require(stats.teams[0].goals == 1u && stats.teams[0].shots == 5u && stats.teams[0].shots_on_target == 3u,
        "Home shot/SOT/goal breakdown mismatch");
    require(stats.teams[1].goals == 1u && stats.teams[1].shots == 1u && stats.teams[1].shots_on_target == 1u &&
            stats.teams[1].keeper_saves == 2u && stats.teams[1].interceptions == 2u,
        "Away goal/saves/interceptions breakdown mismatch");
    require(stats.teams[0].special_moves == 1u && stats.teams[1].special_moves == 2u,
        "Special move counts should track 1 home attacking move and 2 away defending moves");
    require(stats.goals.size() == 2u && stats.goals[0].scorer_id == 9u && stats.goals[0].scorer_type == 1u &&
            stats.goals[1].scorer_id == 20u && stats.goals[1].scorer_type == 23u &&
            stats.goals[1].period == ClassicMatchPeriod::second_half && stats.goals[1].clock_remaining == 75u,
        "Recorded goal scorer metadata mismatch");

    captain::verify_classic_stats_against_score(stats, {1u, 1u, 1u});
}

} // namespace

int main() {
    test_event_accumulation_and_score_check();
    test_rejections_and_saturation();
    test_observe_classic_match_stats_step_progression();
    std::cout << "PASS classic_agy_match_stats_tests\n";
    return 0;
}
