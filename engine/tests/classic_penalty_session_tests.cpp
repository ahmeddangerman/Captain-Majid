#include "captain/classic_penalty_session.hpp"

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

void test_first_kicker_and_lineup_validation() {
    assert(captain::select_classic_penalty_first_kicker_side(0x00u) == 0u);
    assert(captain::select_classic_penalty_first_kicker_side(0x7Fu) == 0u);
    assert(captain::select_classic_penalty_first_kicker_side(0x80u) == 11u);
    assert(captain::select_classic_penalty_first_kicker_side(0xFFu) == 11u);

    captain::ClassicPenaltyOrder valid{};
    captain::validate_classic_penalty_order(valid);

    // Goalkeeper slot 0 in outfield kickers is rejected.
    auto bad_gk = valid;
    bad_gk.home_kickers[0] = 0u;
    expect_invalid([&] { captain::validate_classic_penalty_order(bad_gk); });

    // Duplicate kicker is rejected.
    auto dup = valid;
    dup.away_kickers[4] = dup.away_kickers[0];
    expect_invalid([&] { captain::validate_classic_penalty_order(dup); });
}

void test_shootout_early_clinch_and_phase_transition() {
    using captain::ClassicPenaltyDirection;

    const captain::ClassicPenaltyOrder order{{9, 10, 8, 7, 6}, {20, 21, 19, 18, 17}};
    auto pk = captain::start_classic_penalty_session(order, 0u);

    // Round 1: Home #9 scores, Away #20 misses (1-0)
    assert(captain::current_classic_penalty_kicker(pk) == 9u);
    assert(captain::current_classic_penalty_keeper(pk) == 11u);
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::left, ClassicPenaltyDirection::right, true);

    assert(captain::current_classic_penalty_kicker(pk) == 20u);
    assert(captain::current_classic_penalty_keeper(pk) == 0u);
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::center, ClassicPenaltyDirection::center, false);

    // Round 2: Home #10 scores, Away #21 misses (2-0)
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::right, ClassicPenaltyDirection::left, true);
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::left, ClassicPenaltyDirection::left, false);

    // Round 3: Home #8 scores -> 3-0 with Away having 3 kicks left (not yet clinched: 3 == 0 + 3)
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::center, ClassicPenaltyDirection::left, true);
    assert(!pk.tally.complete);

    // Away #19 misses -> 3-0 with Away having 2 kicks left -> mathematically clinched!
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::right, ClassicPenaltyDirection::right, false);
    assert(pk.tally.complete);
    assert(pk.tally.winner == captain::ClassicMatchOutcome::home_win);
    assert(pk.history.size() == 6u);

    // Transition from FieldSessionPhase::penalty_shootout_pending (522) -> match_result_pending (521).
    captain::PhaseSessionState session{};
    session.phase = captain::FieldSessionPhase::penalty_shootout_pending;
    session.score = captain::MatchScoreContext{2u, 2u, 3u};

    const auto finished = captain::finish_classic_penalty_session(
        session, captain::ClassicMatchPeriod::extra_second_half, pk);
    assert(finished.state.phase == captain::FieldSessionPhase::match_result_pending);
    assert(finished.summary.decided_by_penalties);
    assert(finished.summary.outcome == captain::ClassicMatchOutcome::home_win);
    assert(finished.summary.campaign_advances);
    assert(finished.result_route == captain::ClassicResultRoute::home_win_scene);

    // Non-tied score or wrong phase is rejected atomically.
    auto untied = session;
    untied.score->left_goals = 3u;
    expect_invalid([&] {
        captain::finish_classic_penalty_session(untied, captain::ClassicMatchPeriod::extra_second_half, pk);
    });
}

void test_sudden_death_kicker_wrap_and_provisional_duel() {
    using captain::ClassicPenaltyDirection;

    const captain::ClassicPenaltyOrder order{{1, 2, 3, 4, 5}, {12, 13, 14, 15, 16}};
    auto pk = captain::start_classic_penalty_session(order, 11u);

    // 5-5 tie through 10 kicks -> Round 6 wraps back to away_kickers[0] (12) and home_kickers[0] (1).
    for (int i = 0; i < 10; ++i) {
        pk = captain::apply_classic_penalty_kick_outcome(
            pk, ClassicPenaltyDirection::left, ClassicPenaltyDirection::right, true);
    }
    assert(!pk.tally.complete);
    assert(captain::current_classic_penalty_kicker(pk) == 12u);
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::left, ClassicPenaltyDirection::left, false);
    assert(!pk.tally.complete);
    assert(captain::current_classic_penalty_kicker(pk) == 1u);
    pk = captain::apply_classic_penalty_kick_outcome(
        pk, ClassicPenaltyDirection::right, ClassicPenaltyDirection::left, true);
    assert(pk.tally.complete);
    assert(pk.tally.winner == captain::ClassicMatchOutcome::home_win);

    // Provisional duel checks: opposite dive with strong shooter scores; guessed dive with strong keeper saves.
    assert(captain::evaluate_provisional_penalty_duel(
        ClassicPenaltyDirection::left, ClassicPenaltyDirection::right, 20u, 20u, 100u));
    assert(!captain::evaluate_provisional_penalty_duel(
        ClassicPenaltyDirection::left, ClassicPenaltyDirection::left, 8u, 22u, 5u));
    assert(captain::choose_classic_ai_penalty_direction(0u) == ClassicPenaltyDirection::left);
    assert(captain::choose_classic_ai_penalty_direction(100u) == ClassicPenaltyDirection::center);
    assert(captain::choose_classic_ai_penalty_direction(220u) == ClassicPenaltyDirection::right);
}

} // namespace

int main() {
    test_first_kicker_and_lineup_validation();
    test_shootout_early_clinch_and_phase_transition();
    test_sudden_death_kicker_wrap_and_provisional_duel();
    std::cout << "PASS classic_penalty_session_tests\n";
    return 0;
}
