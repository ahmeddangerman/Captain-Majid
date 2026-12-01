#include "captain/classic_special_moves.hpp"

#include <stdexcept>

namespace captain {
namespace {

constexpr std::size_t max_chooser_entries = 8;

bool matches_ball_context(SpecialMoveBallContext context, std::uint8_t ball_variant) {
    if (ball_variant > 2u) {
        throw std::invalid_argument("Unsupported ball variant for special-move check");
    }
    switch (context) {
    case SpecialMoveBallContext::any: return true;
    case SpecialMoveBallContext::ground_only: return ball_variant == 0u;
    case SpecialMoveBallContext::low_ball_only: return ball_variant == 1u;
    case SpecialMoveBallContext::high_ball_only: return ball_variant == 2u;
    }
    throw std::invalid_argument("Unsupported special-move ball context");
}

bool team_has_required_teammate(const FieldPhaseState& field,
                                std::uint8_t actor_slot,
                                std::uint8_t teammate_type,
                                bool require_unstunned) {
    const bool home_team = actor_slot < 11u;
    const std::uint8_t first_field_id = home_team ? 1u : 12u;
    const std::uint8_t last_field_id = home_team ? 10u : 21u;
    // Matches original NES behavior (action_menu.cpp:156-158): scans the team's 10 field slots.
    for (std::uint8_t id = first_field_id; id <= last_field_id; ++id) {
        if (field.roster[id].type != teammate_type) continue;
        if (require_unstunned && field.motion[field_motion_index(id)].status != 0u) continue;
        return true;
    }
    return false;
}

SpecialMoveEntry build_entry(std::uint8_t subtype,
                             std::uint16_t stamina,
                             std::uint8_t player_type,
                             std::uint8_t team_side,
                             std::uint8_t action,
                             bool is_defense,
                             const std::vector<FieldDefenseMove>& action_moves) {
    const std::size_t move_idx = static_cast<std::size_t>(subtype & 63u);
    if (move_idx >= action_moves.size()) {
        throw std::invalid_argument("Move subtype exceeds action move table");
    }
    const auto& record = action_moves[move_idx];
    const std::uint16_t raw = unpack_move_stamina_cost(record);
    const std::uint16_t eff = effective_move_stamina_cost(
        raw, player_type, team_side, action, subtype, is_defense);
    // $D717/$D746 inspect the unadjusted table cost. The later energy
    // debit ($8FFB) applies Misugi's surcharge separately. Ordinary attacks
    // other than shot/action3 remain selectable even when exhausted.
    const bool ordinary_attack = !is_defense && subtype == 0u && action != 0u && action != 3u;
    const bool ok = ordinary_attack || is_move_stamina_affordable(stamina, raw, subtype, is_defense);
    return {subtype, raw, eff, record.effect, ok};
}

} // namespace

std::uint16_t unpack_move_stamina_cost(const FieldDefenseMove& move) noexcept {
    return static_cast<std::uint16_t>(
        unsigned(move.cost_low) | ((unsigned(move.cost_high_flags) & 3u) << 8u));
}

std::uint16_t effective_move_stamina_cost(std::uint16_t raw_cost,
                                          std::uint8_t player_type,
                                          std::uint8_t possession_side,
                                          std::uint8_t action,
                                          std::uint8_t subtype,
                                          bool is_defense) noexcept {
    // Matches energy.cpp:10-13: Jun Misugi (type 32) pays +50% stamina cost unless
    // executing a home special shot (side == 0, action == 0, raw subtype >= 3).
    if (player_type != 32u) {
        return raw_cost;
    }
    const bool exempt_special_shot =
        !is_defense && possession_side == 0u && action == 0u && subtype >= 3u;
    if (exempt_special_shot) {
        return raw_cost;
    }
    return static_cast<std::uint16_t>(raw_cost + (raw_cost >> 1u));
}

bool is_move_stamina_affordable(std::uint16_t current_stamina,
                                std::uint16_t table_cost,
                                std::uint8_t subtype,
                                bool is_defense) noexcept {
    // Matches defense_affordability.cpp: ordinary defensive/keeper moves (subtype 0)
    // remain selectable at low/zero guts (they execute in weakened state instead).
    if (is_defense && subtype == 0u) {
        return true;
    }
    return (static_cast<std::uint16_t>(current_stamina - table_cost) & 0x8000u) == 0u;
}

std::vector<SpecialMoveEntry> collect_available_moves(
    const FieldPhaseState& field,
    std::uint8_t actor_slot,
    std::uint8_t action,
    std::uint8_t ball_variant,
    bool is_defense,
    const std::vector<FieldDefenseMove>& action_moves,
    const SpecialMoveCatalog& catalog) {
    if (actor_slot >= field.roster.size() || action > 6u || action_moves.empty()) {
        throw std::invalid_argument("Invalid actor, action, or empty move table");
    }
    (void)matches_ball_context(SpecialMoveBallContext::any, ball_variant);

    const auto& actor = field.roster[actor_slot];
    const std::uint8_t team_side = actor_slot < 11u ? 0u : 11u;

    std::vector<SpecialMoveEntry> entries;
    entries.reserve(max_chooser_entries);
    entries.push_back(build_entry(0u, actor.stamina, actor.type, team_side, action, is_defense, action_moves));

    for (const auto& rule : catalog.rules) {
        if (rule.subtype == 0u || rule.subtype > 63u) {
            throw std::invalid_argument("Special-move rule subtype must be in 1..63");
        }
        if (rule.player_type != actor.type || rule.action != action) {
            continue;
        }
        if (!matches_ball_context(rule.ball_context, ball_variant)) {
            continue;
        }
        if (rule.required_teammate_type.has_value() &&
            !team_has_required_teammate(field, actor_slot, *rule.required_teammate_type, rule.require_unstunned_teammate)) {
            continue;
        }
        bool duplicate = false;
        for (const auto& existing : entries) {
            if (existing.subtype == rule.subtype) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;

        entries.push_back(build_entry(
            rule.subtype, actor.stamina, actor.type, team_side, action, is_defense, action_moves));
        if (entries.size() == max_chooser_entries) {
            break;
        }
    }
    return entries;
}

SpecialMoveChooserState open_special_move_chooser(
    const FieldPhaseState& field,
    std::uint8_t actor_slot,
    std::uint8_t action,
    std::uint8_t ball_variant,
    bool is_defense,
    const std::vector<FieldDefenseMove>& action_moves,
    const SpecialMoveCatalog& catalog) {
    auto entries = collect_available_moves(
        field, actor_slot, action, ball_variant, is_defense, action_moves, catalog);
    if (entries.size() < 2u) {
        throw std::invalid_argument("Special move chooser requires at least one available special option");
    }
    return {actor_slot, action, 0u, std::move(entries)};
}

SpecialMoveChooserStep poll_special_move_chooser(
    const SpecialMoveChooserState& chooser,
    std::uint8_t pressed_mask) {
    if (chooser.entries.size() < 2u || chooser.entries.size() > max_chooser_entries ||
        chooser.cursor >= chooser.entries.size()) {
        throw std::invalid_argument("Invalid special move chooser state");
    }

    SpecialMoveChooserStep step{chooser, SpecialChooserOutcome::polling, std::nullopt};
    // Match action_menu.cpp:117-120 cursor precedence: Up (8) decrements without wrap, Down (4) increments without wrap.
    if ((pressed_mask & 12u) != 0u) {
        if ((pressed_mask & 8u) != 0u) {
            if (step.state.cursor > 0u) --step.state.cursor;
        } else if (step.state.cursor + 1u < step.state.entries.size()) {
            ++step.state.cursor;
        }
    }

    // Match action_menu.cpp:121-124 button precedence: A (128) confirms, else B (64) cancels.
    if ((pressed_mask & 128u) != 0u) {
        const auto& chosen = step.state.entries[step.state.cursor];
        step.selected = chosen;
        step.outcome = chosen.affordable
            ? SpecialChooserOutcome::confirmed
            : SpecialChooserOutcome::insufficient_stamina;
    } else if ((pressed_mask & 64u) != 0u) {
        step.outcome = SpecialChooserOutcome::canceled;
    }
    return step;
}

} // namespace captain
