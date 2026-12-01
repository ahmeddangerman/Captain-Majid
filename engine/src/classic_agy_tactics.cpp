#include "captain/classic_agy_tactics.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {

void validate_shape(FieldTeamShape shape) {
    if (shape.formation >= 4u || shape.defense_tactic >= 3u) {
        throw std::invalid_argument("Classic formation must be 0..3 and defense tactic 0..2");
    }
}

} // namespace

void validate_classic_bench_state(const ClassicBenchState& bench, const FieldRoster& active_roster) {
    if (bench.substitutions_used > bench.max_substitutions) {
        throw std::invalid_argument("Substitutions used exceeds max_substitutions");
    }

    std::array<bool, 35> seen_types{};
    for (std::uint8_t slot = 0; slot < 11u; ++slot) {
        const auto t = active_roster[slot].type;
        if (t == 0u || t >= 35u) {
            throw std::invalid_argument("Active home roster slots 0..10 require named types 1..34");
        }
        if (seen_types[t]) {
            throw std::invalid_argument("Duplicate player type in active home roster");
        }
        seen_types[t] = true;
    }

    for (const auto out_type : bench.subbed_out_types) {
        if (out_type == 0u || out_type >= 35u) {
            throw std::invalid_argument("Invalid subbed_out player type");
        }
        if (seen_types[out_type]) {
            throw std::invalid_argument("Subbed-out player cannot still be on the active roster");
        }
        seen_types[out_type] = true;
    }

    for (const auto& entry : bench.available) {
        if (entry.type == 0u || entry.type >= 35u || entry.level > 127u) {
            throw std::invalid_argument("Invalid bench player type or level");
        }
        if (seen_types[entry.type]) {
            throw std::invalid_argument("Bench player duplicates an active, subbed-out, or fellow bench player");
        }
        seen_types[entry.type] = true;
    }
}

FieldPhaseState apply_classic_team_tactics(
    const FieldPhaseState& field,
    std::uint8_t side,
    FieldTeamShape new_shape) {
    if (side != 0u && side != 11u) {
        throw std::invalid_argument("Team tactics side must be 0 (home) or 11 (away)");
    }
    validate_shape(new_shape);
    FieldPhaseState next = field;
    next.teams[side == 0u ? 0u : 1u] = new_shape;
    return next;
}

FieldPhaseState swap_classic_active_outfield_slots(
    const FieldPhaseState& field,
    std::uint8_t slot_a,
    std::uint8_t slot_b,
    bool swap_coordinates) {
    if (slot_a < 1u || slot_a > 10u || slot_b < 1u || slot_b > 10u || slot_a == slot_b) {
        throw std::invalid_argument("Outfield slot swap requires two distinct home slots in 1..10");
    }
    FieldPhaseState next = field;
    std::swap(next.roster[slot_a], next.roster[slot_b]);
    if (swap_coordinates) {
        std::swap(
            next.motion[field_motion_index(slot_a)],
            next.motion[field_motion_index(slot_b)]);
    }
    return next;
}

ClassicSubstitutionResult substitute_classic_bench_player(
    const FieldPhaseState& field,
    const ClassicBenchState& bench,
    std::uint8_t active_slot,
    std::size_t bench_index,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step) {
    if (active_slot > 10u) {
        throw std::invalid_argument("Substitution active_slot must be a home slot in 0..10");
    }
    validate_classic_bench_state(bench, field.roster);
    if (bench.substitutions_used >= bench.max_substitutions) {
        throw std::invalid_argument("Maximum substitutions already used");
    }
    if (bench_index >= bench.available.size()) {
        throw std::invalid_argument("Bench index out of range");
    }

    const auto& incoming = bench.available[bench_index];
    const bool slot_is_gk = (active_slot == 0u);
    if (incoming.is_goalkeeper != slot_is_gk) {
        throw std::invalid_argument("Goalkeeper slot 0 requires a goalkeeper bench entry (and outfield 1..10 requires outfield)");
    }

    const std::uint16_t fresh_stamina = calculate_classic_initial_stamina(
        active_slot,
        {incoming.type, incoming.level, std::nullopt},
        field_profiles,
        keeper_profiles,
        world_step);

    ClassicSubstitutionResult out{};
    out.field = field;
    out.bench = bench;
    out.outgoing_type = field.roster[active_slot].type;
    out.incoming_type = incoming.type;
    out.incoming_stamina = fresh_stamina;

    out.field.roster[active_slot] = {incoming.type, incoming.level, fresh_stamina};
    if (slot_is_gk) {
        out.field.keepers[0].stun = 0u;
        out.field.keepers[0].penalty = 0u;
    } else {
        out.field.motion[field_motion_index(active_slot)].status = 0u;
    }

    out.bench.available.erase(out.bench.available.begin() + static_cast<std::ptrdiff_t>(bench_index));
    out.bench.subbed_out_types.push_back(out.outgoing_type);
    ++out.bench.substitutions_used;
    return out;
}

PhaseSessionState complete_classic_restart_tactics(
    const PhaseSessionState& tactics_session,
    FieldTeamShape updated_home_shape,
    bool return_to_options_menu) {
    validate_phase_session(tactics_session);
    if (tactics_session.phase != FieldSessionPhase::restart_tactics || !tactics_session.restart_options) {
        throw std::invalid_argument("Expected FieldSessionPhase::restart_tactics with active RestartOptionsContext");
    }
    validate_shape(updated_home_shape);

    PhaseSessionState next = tactics_session;
    next.current.field.teams[0] = updated_home_shape;
    next.restart_options->cursor = 4u;
    next.phase = return_to_options_menu
        ? FieldSessionPhase::restart_options
        : FieldSessionPhase::restart_options_done;
    validate_phase_session(next);
    return next;
}

} // namespace captain
