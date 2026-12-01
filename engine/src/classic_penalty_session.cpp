#include "captain/classic_penalty_session.hpp"

#include <stdexcept>

namespace captain {
namespace {

void validate_direction(ClassicPenaltyDirection dir) {
    if (static_cast<unsigned>(dir) > 2u) {
        throw std::invalid_argument("Classic penalty direction must be left (0), center (1), or right (2)");
    }
}

void validate_kicker_lineup(const std::array<std::uint8_t, 5>& kickers, std::uint8_t min_id, std::uint8_t max_id) {
    std::array<bool, 22> seen{};
    for (const auto id : kickers) {
        if (id < min_id || id > max_id) {
            throw std::invalid_argument("Penalty kicker slot outside valid team outfield range");
        }
        if (seen[id]) {
            throw std::invalid_argument("Duplicate player slot in 5-kicker penalty order");
        }
        seen[id] = true;
    }
}

} // namespace

std::uint8_t select_classic_penalty_first_kicker_side(std::uint8_t random_e2) noexcept {
    return (random_e2 & 128u) != 0u ? 11u : 0u;
}

void validate_classic_penalty_order(const ClassicPenaltyOrder& order) {
    validate_kicker_lineup(order.home_kickers, 1u, 10u);
    validate_kicker_lineup(order.away_kickers, 12u, 21u);
}

ClassicPenaltySessionState start_classic_penalty_session(
    const ClassicPenaltyOrder& order,
    std::uint8_t first_kicker_side) {
    validate_classic_penalty_order(order);
    ClassicPenaltySessionState state{};
    state.order = order;
    state.tally = begin_classic_penalty_shootout(first_kicker_side);
    return state;
}

std::uint8_t current_classic_penalty_kicker(const ClassicPenaltySessionState& session) {
    if (session.tally.complete) {
        throw std::invalid_argument("Completed penalty shootout has no active kicker");
    }
    validate_classic_penalty_order(session.order);
    if (session.tally.current_side == 0u) {
        return session.order.home_kickers[session.tally.home_taken % 5u];
    }
    if (session.tally.current_side == 11u) {
        return session.order.away_kickers[session.tally.away_taken % 5u];
    }
    throw std::invalid_argument("Invalid active penalty side");
}

std::uint8_t current_classic_penalty_keeper(const ClassicPenaltySessionState& session) {
    if (session.tally.complete) {
        throw std::invalid_argument("Completed penalty shootout has no active goalkeeper");
    }
    if (session.tally.current_side == 0u) return 11u;
    if (session.tally.current_side == 11u) return 0u;
    throw std::invalid_argument("Invalid active penalty side");
}

ClassicPenaltyDirection choose_classic_ai_penalty_direction(std::uint8_t random_byte) noexcept {
    // Nearly uniform 3-way split across 0..255 (86 / 85 / 85).
    if (random_byte < 86u) return ClassicPenaltyDirection::left;
    if (random_byte < 171u) return ClassicPenaltyDirection::center;
    return ClassicPenaltyDirection::right;
}

bool evaluate_provisional_penalty_duel(
    ClassicPenaltyDirection kick_direction,
    ClassicPenaltyDirection keeper_direction,
    std::uint8_t shooter_power,
    std::uint8_t keeper_power,
    std::uint8_t random_byte) {
    validate_direction(kick_direction);
    validate_direction(keeper_direction);

    if (kick_direction != keeper_direction) {
        // Wrong-way dive scores unless an extreme wide-corner post miss triggers on low power.
        if (kick_direction != ClassicPenaltyDirection::center && shooter_power < 4u && random_byte >= 248u) {
            return false;
        }
        return true;
    }

    // Keeper guessed the exact direction: compare attack power + jitter against keeper save power.
    const unsigned attack_roll = unsigned(shooter_power) * 4u + (unsigned(random_byte) & 31u);
    const unsigned save_threshold = unsigned(keeper_power) * 4u + 20u;
    return attack_roll > save_threshold;
}

ClassicPenaltySessionState apply_classic_penalty_kick_outcome(
    const ClassicPenaltySessionState& session,
    ClassicPenaltyDirection kick_direction,
    ClassicPenaltyDirection keeper_direction,
    bool goal_scored) {
    validate_direction(kick_direction);
    validate_direction(keeper_direction);
    const std::uint8_t kicker = current_classic_penalty_kicker(session);
    const std::uint8_t keeper = current_classic_penalty_keeper(session);

    ClassicPenaltySessionState next = session;
    next.history.push_back({
        session.tally.current_side,
        kicker,
        keeper,
        kick_direction,
        keeper_direction,
        goal_scored
    });
    next.tally = record_classic_penalty_kick(session.tally, goal_scored);
    return next;
}

ClassicPenaltyCompletionResult finish_classic_penalty_session(
    const PhaseSessionState& pending_shootout_state,
    ClassicMatchPeriod final_period,
    const ClassicPenaltySessionState& completed_penalties) {
    if (pending_shootout_state.phase != FieldSessionPhase::penalty_shootout_pending) {
        throw std::invalid_argument("Penalty completion requires FieldSessionPhase::penalty_shootout_pending");
    }
    if (!pending_shootout_state.score ||
        pending_shootout_state.score->left_goals != pending_shootout_state.score->right_goals) {
        throw std::invalid_argument("Penalty completion requires a tied MatchScoreContext");
    }
    if (!completed_penalties.tally.complete || !completed_penalties.tally.winner.has_value()) {
        throw std::invalid_argument("Penalty shootout must be complete before transitioning to match result");
    }

    const auto summary = summarize_classic_match_result(
        final_period, *pending_shootout_state.score, completed_penalties.tally);

    PhaseSessionState next = pending_shootout_state;
    next.phase = FieldSessionPhase::match_result_pending;

    const ClassicResultRoute route = summary.outcome == ClassicMatchOutcome::home_win
        ? ClassicResultRoute::home_win_scene
        : ClassicResultRoute::loss_scene;
    return {std::move(next), summary, route};
}

} // namespace captain
