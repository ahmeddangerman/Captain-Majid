#include "captain/classic_agy_match_clock_view.hpp"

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

void test_minutes() {
    // Kickoff of each half shows the first minute of that half.
    assert(captain::classic_match_minute(ClassicMatchPeriod::first_half, 180u, 180u).minute == 1u);
    assert(captain::classic_match_minute(ClassicMatchPeriod::second_half, 180u, 180u).minute == 46u);
    assert(captain::classic_match_minute(ClassicMatchPeriod::extra_first_half, 90u, 90u).minute == 91u);
    assert(captain::classic_match_minute(ClassicMatchPeriod::extra_second_half, 90u, 90u).minute == 106u);

    // 180-tick half: 4 ticks per minute. 61 ticks remaining in 2nd half -> elapsed 119 -> 29 full minutes -> 75'.
    assert(captain::classic_match_minute(ClassicMatchPeriod::second_half, 180u, 61u).minute == 75u);
    // 210-tick regulation half scales the same 45 minutes.
    assert(captain::classic_match_minute(ClassicMatchPeriod::first_half, 210u, 105u).minute == 23u);
    // Last tick before zero stays inside the half.
    const auto last = captain::classic_match_minute(ClassicMatchPeriod::first_half, 180u, 1u);
    assert(last.minute == 45u && !last.in_stoppage);

    // Exhausted half -> stoppage marker.
    const auto stop = captain::classic_match_minute(ClassicMatchPeriod::second_half, 180u, 0u);
    assert(stop.minute == 90u && stop.in_stoppage && stop.period_end_minute == 90u);
    assert(captain::format_classic_match_minute(stop) == "90+'");
    assert(captain::format_classic_match_minute(captain::classic_match_minute(ClassicMatchPeriod::second_half, 180u, 61u)) == "75'");

    expect_invalid([] { captain::classic_match_minute(ClassicMatchPeriod::first_half, 0u, 0u); });
    expect_invalid([] { captain::classic_match_minute(ClassicMatchPeriod::first_half, 180u, 181u); });
}

} // namespace

int main() {
    test_minutes();
    std::cout << "PASS classic_agy_match_clock_view_tests\n";
    return 0;
}
