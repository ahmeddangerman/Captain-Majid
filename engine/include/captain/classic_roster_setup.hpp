#pragma once

#include "captain/control_tick.hpp"
#include "captain/experience.hpp"
#include "captain/phase_session.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace captain {

struct ClassicPlayerSpec {
    std::uint8_t type = 0;  // Home: 1..34; Away: 0 (generic team slot), 1..34, or >= 35 (alternate/rival star)
    std::uint8_t level = 0; // 0..127
    std::optional<std::uint8_t> alternate_override{}; // Optional explicit alternate type (>= 35) when bit 7 override applies
};

struct ClassicMatchFixtureSpec {
    std::array<ClassicPlayerSpec, 11> home_lineup{};
    std::array<ClassicPlayerSpec, 11> away_lineup{};
    FieldTeamShape home_shape{};
    FieldTeamShape away_shape{};
    std::uint8_t campaign = 0;
    std::uint8_t opponent_stage = 0;
    std::uint16_t half_clock = 180; // Explicit positive fixture clock; original teams14/18/>=26 use210.
    std::uint8_t initial_kickoff_side = 0; // 0 = home, 11 = away
    std::optional<std::array<std::uint16_t, 11>> prior_experience_totals{};
};

// Computes initial maximum stamina for any slot 0..21 at arbitrary player level using
// the ROM-derived profile skill byte 0 and 96-word stamina_curve (uint8_t(base + level) clamped to 95).
std::uint16_t calculate_classic_initial_stamina(
    std::uint8_t slot_id,
    const ClassicPlayerSpec& spec,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step);

// Initializes all 22 roster slots (supporting nonzero levels and arbitrary opponent lineups)
// while clearing motion statuses and keeper penalties/stuns.
FieldPhaseState initialize_classic_match_roster(
    const FieldPhaseState& base_field,
    const ClassicMatchFixtureSpec& fixture,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step);

// Builds a validated kickoff-ready PhaseSessionState (FieldSessionPhase::goal_kickoff_pending)
// for any campaign match fixture and home player levels.
PhaseSessionState create_classic_match_session(
    const ClassicMatchFixtureSpec& fixture,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step);

} // namespace captain
