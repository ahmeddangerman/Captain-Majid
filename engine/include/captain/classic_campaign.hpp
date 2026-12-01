#pragma once

#include "captain/classic_result.hpp"
#include "captain/classic_roster_setup.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace captain {

struct ClassicStageDefinition {
    std::uint8_t stage = 0;           // 0..33
    std::uint8_t campaign = 0;        // 0 = Rio Cup, 1 = High School, 2 = Japan Youth / World
    std::uint8_t opponent_team = 3;   // Original opponent team ID (governs 180 vs 210 half clock & halftime subs)
    std::array<std::uint8_t, 11> default_home_types{33, 2, 3, 4, 5, 6, 7, 8, 9, 1, 10};
    std::array<ClassicPlayerSpec, 11> away_lineup{};
    FieldTeamShape default_home_shape{0, 0};
    FieldTeamShape away_shape{0, 0};
};

struct ClassicCampaignState {
    std::uint8_t current_stage = 0; // 0..33
    bool completed = false;
    std::uint16_t total_matches_played = 0;
    std::uint16_t retries = 0;
    // Persistent levels for named home player types 1..34 (index 0 unused).
    std::array<std::uint8_t, 35> player_levels{};
    // Persistent cumulative XP slots per campaign act (0..2).
    std::array<std::array<std::uint16_t, 11>, 3> campaign_xp{};
};

// Bank 30 $D155..$D193: regulation half clock is 210 ticks for opponent_team 14, 18, or >= 26; otherwise 180.
std::uint16_t classic_regulation_half_clock(std::uint8_t opponent_team) noexcept;

// Default 3-act Classic campaign mapping for stages 0..33 (0..5 -> 0, 6..12 -> 1, 13..33 -> 2).
std::uint8_t default_classic_campaign_for_stage(std::uint8_t stage);

void validate_classic_campaign_state(const ClassicCampaignState& state, std::uint8_t total_stages = 34u);

// Builds a kickoff-ready ClassicMatchFixtureSpec for stage_def using persistent player levels and campaign XP.
ClassicMatchFixtureSpec build_classic_campaign_fixture(
    const ClassicCampaignState& state,
    const ClassicStageDefinition& stage_def,
    std::uint8_t opening_kickoff_side = 0u);

struct ClassicCampaignAdvanceResult {
    ClassicCampaignState state{};
    std::vector<ClassicPlayerLevelUp> level_ups{};
    bool stage_advanced = false;
    bool campaign_finished = false;
};

// Applies post-match XP retention, level promotions across named home types (1..34), and stage advancement/retry
// according to ClassicResultRoute (home_win_scene / advance_after_draw advance; replay_after_draw / loss_scene retry).
ClassicCampaignAdvanceResult apply_classic_campaign_match_outcome(
    const ClassicCampaignState& state,
    const FieldRoster& final_roster,
    const ExperienceState& final_experience,
    ClassicResultRoute result_route,
    const ExperienceContent& xp_content,
    const ClassicLevelCurve& level_curve,
    std::uint8_t total_stages = 34u,
    bool clear_slot10_display_alias = true);

// Deterministic binary serialization ("CMJCAMP1", 90 bytes) with atomic corruption/bounds validation.
std::vector<std::uint8_t> serialize_classic_campaign(const ClassicCampaignState& state);
ClassicCampaignState deserialize_classic_campaign(const std::vector<std::uint8_t>& bytes, std::uint8_t total_stages = 34u);

} // namespace captain
