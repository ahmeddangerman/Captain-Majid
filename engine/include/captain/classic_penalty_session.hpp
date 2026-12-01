#pragma once

#include "captain/classic_result.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace captain {

enum class ClassicPenaltyDirection : std::uint8_t {
    left = 0,
    center = 1,
    right = 2
};

struct ClassicPenaltyOrder {
    // Five distinct outfield roster IDs: 1..10 for home, 12..21 for away.
    std::array<std::uint8_t, 5> home_kickers{9, 10, 8, 7, 6};
    std::array<std::uint8_t, 5> away_kickers{20, 21, 19, 18, 17};
};

struct ClassicPenaltyKickRecord {
    std::uint8_t kicking_side = 0; // 0 = home, 11 = away
    std::uint8_t kicker_id = 0;
    std::uint8_t keeper_id = 0;
    ClassicPenaltyDirection kick_direction = ClassicPenaltyDirection::center;
    ClassicPenaltyDirection keeper_direction = ClassicPenaltyDirection::center;
    bool goal_scored = false;
};

struct ClassicPenaltySessionState {
    ClassicPenaltyOrder order{};
    ClassicPenaltyShootoutState tally{};
    std::vector<ClassicPenaltyKickRecord> history{};
};

// Bank 26 $95F5..$9602 selects away (11) when bit 7 of random_e2 is set, else home (0).
std::uint8_t select_classic_penalty_first_kicker_side(std::uint8_t random_e2) noexcept;

void validate_classic_penalty_order(const ClassicPenaltyOrder& order);

ClassicPenaltySessionState start_classic_penalty_session(
    const ClassicPenaltyOrder& order,
    std::uint8_t first_kicker_side);

// Returns the active outfield kicker slot (1..10 or 12..21) and defending goalkeeper slot (0 or 11).
std::uint8_t current_classic_penalty_kicker(const ClassicPenaltySessionState& session);
std::uint8_t current_classic_penalty_keeper(const ClassicPenaltySessionState& session);

// Deterministic AI directional choice from an explicit random byte (0..255 -> left/center/right).
ClassicPenaltyDirection choose_classic_ai_penalty_direction(std::uint8_t random_byte) noexcept;

// Provisional directional PK comparison used when original bank-26 kick tables are not supplied:
// mismatched dive directions score unless wide-post miss threshold triggers; matched dive direction
// compares shooter_power vs keeper_power + random margin.
bool evaluate_provisional_penalty_duel(
    ClassicPenaltyDirection kick_direction,
    ClassicPenaltyDirection keeper_direction,
    std::uint8_t shooter_power,
    std::uint8_t keeper_power,
    std::uint8_t random_byte);

// Records an explicitly resolved penalty kick (supporting both original-verified outcomes and provisional duels).
ClassicPenaltySessionState apply_classic_penalty_kick_outcome(
    const ClassicPenaltySessionState& session,
    ClassicPenaltyDirection kick_direction,
    ClassicPenaltyDirection keeper_direction,
    bool goal_scored);

struct ClassicPenaltyCompletionResult {
    PhaseSessionState state;
    ClassicMatchResultSummary summary{};
    ClassicResultRoute result_route = ClassicResultRoute::home_win_scene;
};

// Transitions a tied PhaseSessionState at FieldSessionPhase::penalty_shootout_pending (522)
// into FieldSessionPhase::match_result_pending (521) once the penalty session is complete.
ClassicPenaltyCompletionResult finish_classic_penalty_session(
    const PhaseSessionState& pending_shootout_state,
    ClassicMatchPeriod final_period,
    const ClassicPenaltySessionState& completed_penalties);

} // namespace captain
