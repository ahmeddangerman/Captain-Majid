#pragma once

#include "captain/classic_roster_setup.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace captain {

struct ClassicBenchEntry {
    std::uint8_t type = 0;  // Named home player type 1..34
    std::uint8_t level = 0; // 0..127
    bool is_goalkeeper = false;
};

struct ClassicBenchState {
    std::vector<ClassicBenchEntry> available{};
    std::vector<std::uint8_t> subbed_out_types{};
    std::uint8_t substitutions_used = 0;
    std::uint8_t max_substitutions = 3;
};

void validate_classic_bench_state(const ClassicBenchState& bench, const FieldRoster& active_roster);

// Updates formation (0..3) and defense_tactic (0..2) for side 0 (home) or 11 (away).
FieldPhaseState apply_classic_team_tactics(
    const FieldPhaseState& field,
    std::uint8_t side,
    FieldTeamShape new_shape);

// Swaps two distinct active home outfield slots (1..10), preserving each player's current stamina and level.
FieldPhaseState swap_classic_active_outfield_slots(
    const FieldPhaseState& field,
    std::uint8_t slot_a,
    std::uint8_t slot_b,
    bool swap_coordinates = true);

struct ClassicSubstitutionResult {
    FieldPhaseState field{};
    ClassicBenchState bench{};
    std::uint8_t outgoing_type = 0;
    std::uint8_t incoming_type = 0;
    std::uint16_t incoming_stamina = 0;
};

// Substitutes bench_index into active_slot (0 for goalkeeper, 1..10 for outfield), computing full initial
// stamina for the incoming bench player and marking the outgoing player as subbed_out (no re-entry).
ClassicSubstitutionResult substitute_classic_bench_player(
    const FieldPhaseState& field,
    const ClassicBenchState& bench,
    std::uint8_t active_slot,
    std::size_t bench_index,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step);

// Completes FieldSessionPhase::restart_tactics (41) -> FieldSessionPhase::restart_options_done (42)
// (or returns to FieldSessionPhase::restart_options when return_to_options_menu is true),
// applying updated home FieldTeamShape and validating PhaseSessionState invariants.
PhaseSessionState complete_classic_restart_tactics(
    const PhaseSessionState& tactics_session,
    FieldTeamShape updated_home_shape,
    bool return_to_options_menu = false);

} // namespace captain
