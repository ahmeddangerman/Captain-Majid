#include "captain/classic_agy_match_stats.hpp"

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

} // namespace

int main() {
    test_event_accumulation_and_score_check();
    test_rejections_and_saturation();
    std::cout << "PASS classic_agy_match_stats_tests\n";
    return 0;
}
