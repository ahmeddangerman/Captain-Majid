#pragma once

#include "captain/field_phase.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace captain {

enum class SpecialMoveBallContext : std::uint8_t {
    any = 0,
    ground_only = 1,   // ball_variant == 0
    low_ball_only = 2, // ball_variant == 1
    high_ball_only = 3 // ball_variant == 2
};

struct SpecialMoveRule {
    std::uint8_t player_type = 0;  // Acting player's NES type (1..64)
    std::uint8_t action = 0;       // Action category (0 = shot, 1 = pass, 2 = dribble/intercept, etc.)
    std::uint8_t subtype = 1;      // Nonzero move subtype (1..63)
    SpecialMoveBallContext ball_context = SpecialMoveBallContext::any;
    std::optional<std::uint8_t> required_teammate_type{};
    bool require_unstunned_teammate = false;
};

struct SpecialMoveCatalog {
    std::vector<SpecialMoveRule> rules{};
};

struct SpecialMoveEntry {
    std::uint8_t subtype = 0;        // 0 = ordinary move, 1..63 = special move
    std::uint16_t raw_cost = 0;      // 10-bit move table cost
    std::uint16_t effective_cost = 0;// Includes type-32 (Misugi) +50% adjustment when applicable
    std::uint8_t move_effect = 0;
    bool affordable = true;
};

enum class SpecialChooserOutcome : std::uint8_t {
    polling = 0,
    confirmed = 1,
    insufficient_stamina = 2,
    canceled = 3
};

struct SpecialMoveChooserState {
    std::uint8_t actor_slot = 0;
    std::uint8_t action = 0;
    std::uint8_t cursor = 0;
    std::vector<SpecialMoveEntry> entries{}; // entries[0] is ordinary subtype 0; entries[1..] are eligible specials
};

struct SpecialMoveChooserStep {
    SpecialMoveChooserState state{};
    SpecialChooserOutcome outcome = SpecialChooserOutcome::polling;
    std::optional<SpecialMoveEntry> selected{};
};

// Computes the 10-bit table cost and later energy debit (Jun Misugi type32 pays
// +50%, except a home shot with raw subtype >= 3). Chooser affordability uses
// the table cost before that debit; ordinary defense subtype0 is exempt.
std::uint16_t unpack_move_stamina_cost(const FieldDefenseMove& move) noexcept;
std::uint16_t effective_move_stamina_cost(std::uint16_t raw_cost,
                                          std::uint8_t player_type,
                                          std::uint8_t possession_side,
                                          std::uint8_t action,
                                          std::uint8_t subtype,
                                          bool is_defense) noexcept;
bool is_move_stamina_affordable(std::uint16_t current_stamina,
                                std::uint16_t table_cost,
                                std::uint8_t subtype,
                                bool is_defense) noexcept;

// Resolves all eligible moves (ordinary subtype 0 + matching special rules whose context and
// teammate requirements are satisfied on the acting player's team) up to max 8 chooser rows.
std::vector<SpecialMoveEntry> collect_available_moves(
    const FieldPhaseState& field,
    std::uint8_t actor_slot,
    std::uint8_t action,
    std::uint8_t ball_variant,
    bool is_defense,
    const std::vector<FieldDefenseMove>& action_moves,
    const SpecialMoveCatalog& catalog);

SpecialMoveChooserState open_special_move_chooser(
    const FieldPhaseState& field,
    std::uint8_t actor_slot,
    std::uint8_t action,
    std::uint8_t ball_variant,
    bool is_defense,
    const std::vector<FieldDefenseMove>& action_moves,
    const SpecialMoveCatalog& catalog);

// Polls one NES button press mask (Up = 8, Down = 4, B = 64 cancel, A = 128 confirm).
SpecialMoveChooserStep poll_special_move_chooser(
    const SpecialMoveChooserState& chooser,
    std::uint8_t pressed_mask);

} // namespace captain
