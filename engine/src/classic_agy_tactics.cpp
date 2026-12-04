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

struct BenchTypeSets {
    std::array<bool, 35> bench_types{};
    std::array<bool, 35> subbed_out_types{};
};

BenchTypeSets validate_bench_common(const ClassicBenchState& bench) {
    if (bench.campaign >= 3u) {
        throw std::invalid_argument("Classic bench campaign mode must be 0..2");
    }
    if (bench.max_substitutions > kClassicMaxSubstitutions || bench.substitutions_used > bench.max_substitutions) {
        throw std::invalid_argument("Substitutions used exceeds max_substitutions (0..3)");
    }

    BenchTypeSets seen{};
    for (const auto& entry : bench.slots) {
        if (entry.type == 0u) {
            if (entry.level != 0u || entry.stamina != 0u) {
                throw std::invalid_argument("Empty bench slot cannot carry nonzero level or stamina");
            }
            continue;
        }
        if (entry.type >= 35u || entry.level > 127u) {
            throw std::invalid_argument("Invalid bench player type or level");
        }
        if (seen.bench_types[entry.type]) {
            throw std::invalid_argument("Duplicate player type in bench slots");
        }
        seen.bench_types[entry.type] = true;
    }

    for (const auto out_type : bench.subbed_out_types) {
        if (out_type == 0u || out_type >= 35u) {
            throw std::invalid_argument("Invalid subbed_out player type");
        }
        if (seen.subbed_out_types[out_type]) {
            throw std::invalid_argument("Duplicate subbed_out player type");
        }
        seen.subbed_out_types[out_type] = true;
    }
    return seen;
}

bool contains_player_type(const std::vector<std::uint8_t>& types, std::uint8_t player_type) noexcept {
    return std::find(types.begin(), types.end(), player_type) != types.end();
}

} // namespace

void validate_classic_bench_state(const ClassicBenchState& bench, const FieldRoster& active_roster) {
    const auto seen = validate_bench_common(bench);

    std::array<bool, 35> seen_active{};
    for (std::uint8_t slot = 0; slot < 11u; ++slot) {
        const auto t = active_roster[slot].type;
        if (t == 0u || t >= 35u || active_roster[slot].level > 127u) {
            throw std::invalid_argument("Active home roster slots 0..10 require named types 1..34 and level 0..127");
        }
        if (seen_active[t]) {
            throw std::invalid_argument("Duplicate player type in active home roster");
        }
        if (seen.bench_types[t]) {
            throw std::invalid_argument("Bench player duplicates an active home roster player");
        }
        if (seen.subbed_out_types[t]) {
            throw std::invalid_argument("Subbed-out player cannot still be on the active roster");
        }
        seen_active[t] = true;
    }
}

bool is_classic_bench_slot_eligible(
    const ClassicBenchState& bench,
    std::uint8_t active_slot,
    std::size_t bench_index) noexcept {
    if (bench.campaign != 2u || active_slot > 10u || bench_index >= kClassicBenchSlotCount) {
        return false;
    }
    if (bench.substitutions_used >= bench.max_substitutions) {
        return false;
    }
    const bool slot_is_gk = (active_slot == 0u);
    const bool bench_is_gk = (bench_index >= kClassicOutfieldBenchCount);
    if (bench_is_gk != slot_is_gk) {
        return false;
    }
    const auto incoming_type = bench.slots[bench_index].type;
    if (incoming_type == 0u || incoming_type >= 35u) {
        return false;
    }
    return !contains_player_type(bench.subbed_out_types, incoming_type);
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
    std::size_t bench_index) {
    if (active_slot > 10u) {
        throw std::invalid_argument("Substitution active_slot must be a home slot in 0..10");
    }
    validate_classic_bench_state(bench, field.roster);
    if (bench.campaign != 2u) {
        throw std::invalid_argument("Substitutions are only enabled in campaign mode 2 ($002A == 2)");
    }
    if (bench.substitutions_used >= bench.max_substitutions) {
        throw std::invalid_argument("Maximum substitutions already used");
    }
    if (bench_index >= kClassicBenchSlotCount) {
        throw std::invalid_argument("Bench index out of range (must be 0..9)");
    }

    const bool slot_is_gk = (active_slot == 0u);
    const bool bench_is_gk = (bench_index >= kClassicOutfieldBenchCount);
    if (bench_is_gk != slot_is_gk) {
        throw std::invalid_argument(
            "Bench slots 0..7 only substitute into outfield 1..10 and slots 8..9 only into GK slot 0");
    }

    const auto& incoming = bench.slots[bench_index];
    if (incoming.type == 0u) {
        throw std::invalid_argument("Selected bench slot is empty");
    }
    if (contains_player_type(bench.subbed_out_types, incoming.type)) {
        throw std::invalid_argument("Substituted-out player cannot re-enter ($0451..$0453)");
    }

    // 1A:9A5A..9A8E swaps ONLY the 4-byte roster record (type, stamina, level); coordinates, motion status,
    // and keeper stun/penalty fields stay at their active slot addresses untouched.
    ClassicSubstitutionResult out{};
    out.field = field;
    out.bench = bench;

    const FieldPlayerState outgoing = out.field.roster[active_slot];
    out.outgoing_type = outgoing.type;
    out.outgoing_stamina = outgoing.stamina;
    out.incoming_type = incoming.type;
    out.incoming_stamina = incoming.stamina;

    out.field.roster[active_slot] = {incoming.type, incoming.level, incoming.stamina};
    out.bench.slots[bench_index] = {outgoing.type, outgoing.level, outgoing.stamina};
    out.bench.subbed_out_types.push_back(outgoing.type);
    ++out.bench.substitutions_used;
    return out;
}

ClassicBenchState initialize_classic_bench_stamina(
    const ClassicBenchState& bench,
    std::uint8_t misugi44d,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step) {
    validate_bench_common(bench);

    ClassicBenchState next = bench;
    if (next.campaign != 2u) {
        for (auto& slot : next.slots) {
            slot.stamina = 0u;
        }
        return next;
    }

    for (std::size_t j = 0; j < kClassicBenchSlotCount; ++j) {
        auto& slot = next.slots[j];
        if (slot.type == 0u) {
            slot.stamina = 0u;
            continue;
        }
        // Bench 0..7 are outfield reserves (lookup slot 1..8 -> field_profiles); 8..9 are GK reserves (0 -> keeper_profiles).
        const std::uint8_t lookup_slot = (j >= kClassicOutfieldBenchCount)
            ? 0u
            : static_cast<std::uint8_t>(j + 1u);
        slot.stamina = calculate_classic_initial_stamina(
            lookup_slot,
            {slot.type, slot.level, std::nullopt},
            field_profiles,
            keeper_profiles,
            world_step);
    }

    // 1E:DB86: when $044D != 0, Misugi (type 0x20 at bench slot 7 / player ID 29) starts with 0 stamina.
    if (misugi44d != 0u && next.slots[kClassicMisugiBenchIndex].type == kClassicMisugiType) {
        next.slots[kClassicMisugiBenchIndex].stamina = 0u;
    }
    return next;
}

std::uint8_t apply_classic_post_match_misugi_fatigue(
    const FieldRoster& active_roster,
    const ClassicBenchState& bench,
    std::uint8_t current_misugi44d) {
    validate_classic_bench_state(bench, active_roster);
    if (bench.campaign != 2u) {
        return current_misugi44d;
    }

    const auto update_from_stamina = [current_misugi44d](std::uint16_t stamina) noexcept -> std::uint8_t {
        if (current_misugi44d != 0u) {
            return 0u;
        }
        return stamina < 100u ? std::uint8_t{1u} : std::uint8_t{0u};
    };

    for (std::uint8_t slot = 0; slot < 11u; ++slot) {
        if (active_roster[slot].type == kClassicMisugiType) {
            return update_from_stamina(active_roster[slot].stamina);
        }
    }
    for (std::size_t j = 0; j < kClassicBenchSlotCount; ++j) {
        if (bench.slots[j].type == kClassicMisugiType) {
            return update_from_stamina(bench.slots[j].stamina);
        }
    }
    return current_misugi44d;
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
