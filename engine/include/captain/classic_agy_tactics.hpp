#pragma once

#include "captain/classic_roster_setup.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace captain {

inline constexpr std::size_t kClassicBenchSlotCount = 10u;
inline constexpr std::size_t kClassicOutfieldBenchCount = 8u;
inline constexpr std::uint8_t kClassicMaxSubstitutions = 3u;
inline constexpr std::uint8_t kClassicMisugiType = 32u;          // 0x20 (Jun Misugi)
inline constexpr std::size_t kClassicMisugiBenchIndex = 7u;      // Bench slot 7 (player ID 29)

struct ClassicBenchEntry {
    std::uint8_t type = 0;     // Named home player type 1..34 (0 = unused slot)
    std::uint8_t level = 0;    // 0..127
    std::uint16_t stamina = 0; // Pre-computed current/initial stamina ($0408..$042F bytes +1..+2)
};

struct ClassicBenchState {
    std::uint8_t campaign = 2u; // $002A: 2 enables substitutions (stage >= 16)
    std::array<ClassicBenchEntry, kClassicBenchSlotCount> slots{}; // 0..7 outfield, 8..9 GK ($0408..$042F)
    std::vector<std::uint8_t> subbed_out_types{}; // $0451..$0453 outgoing starter types (no re-entry)
    std::uint8_t substitutions_used = 0u;         // $0450 (0..3)
    std::uint8_t max_substitutions = kClassicMaxSubstitutions;
};

void validate_classic_bench_state(const ClassicBenchState& bench, const FieldRoster& active_roster);

// Returns true when bench_index (0..7 outfield, 8..9 GK) can legally enter active_slot (1..10 outfield, 0 GK)
// under ROM rules: campaign == 2, substitutions_used < max_substitutions, non-empty slot, not previously subbed out.
bool is_classic_bench_slot_eligible(
    const ClassicBenchState& bench,
    std::uint8_t active_slot,
    std::size_t bench_index) noexcept;

// Updates formation (0..3) and defense_tactic (0..2) for side 0 (home) or 11 (away).
FieldPhaseState apply_classic_team_tactics(
    const FieldPhaseState& field,
    std::uint8_t side,
    FieldTeamShape new_shape);

// Swaps two distinct active home outfield slots (1..10). Per ROM 1A:9AC7 / 1A:9B7C..9B8B, Classic swaps ONLY
// the 4-byte roster payload (type, stamina, level), leaving slot coordinates and motion status untouched unless
// swap_coordinates is explicitly requested.
FieldPhaseState swap_classic_active_outfield_slots(
    const FieldPhaseState& field,
    std::uint8_t slot_a,
    std::uint8_t slot_b,
    bool swap_coordinates = false);

struct ClassicSubstitutionResult {
    FieldPhaseState field{};
    ClassicBenchState bench{};
    std::uint8_t outgoing_type = 0;
    std::uint16_t outgoing_stamina = 0;
    std::uint8_t incoming_type = 0;
    std::uint16_t incoming_stamina = 0;
};

// Substitutes fixed bench slot bench_index (0..7 for active outfield 1..10, 8..9 for GK 0) per ROM 1A:9979..9AC6:
// enforces campaign == 2 and substitutions_used < max_substitutions, blocks re-entry of $0451..$0453 subbed_out_types,
// swaps ONLY (type, stamina, level) between active_slot and bench.slots[bench_index] (preserving pre-computed bench
// stamina and leaving slot coords/status/keeper timers untouched), and records outgoing_type in subbed_out_types.
ClassicSubstitutionResult substitute_classic_bench_player(
    const FieldPhaseState& field,
    const ClassicBenchState& bench,
    std::uint8_t active_slot,
    std::size_t bench_index);

// Initializes bench stamina per ROM 1E:DB62: when campaign == 2, computes initial stamina for slots 0..7 (outfield)
// and 8..9 (goalkeeper), zeroing Misugi (type 0x20 at bench slot 7) when misugi44d != 0. When campaign != 2, clears
// bench slot stamina to 0.
ClassicBenchState initialize_classic_bench_stamina(
    const ClassicBenchState& bench,
    std::uint8_t misugi44d,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step);

// Updates post-match Misugi fatigue flag $044D per ROM 1E:D0D1: preserves current_misugi44d when campaign != 2;
// when campaign == 2, searches active slots 0..10 then bench slots 0..9 for type 0x20 (32), resetting != 0 to 0
// and otherwise setting (stamina < 100) ? 1 : 0.
std::uint8_t apply_classic_post_match_misugi_fatigue(
    const FieldRoster& active_roster,
    const ClassicBenchState& bench,
    std::uint8_t current_misugi44d);

// Completes FieldSessionPhase::restart_tactics (41) -> FieldSessionPhase::restart_options_done (42)
// (or returns to FieldSessionPhase::restart_options when return_to_options_menu is true),
// applying updated home FieldTeamShape and validating PhaseSessionState invariants.
PhaseSessionState complete_classic_restart_tactics(
    const PhaseSessionState& tactics_session,
    FieldTeamShape updated_home_shape,
    bool return_to_options_menu = false);

} // namespace captain
