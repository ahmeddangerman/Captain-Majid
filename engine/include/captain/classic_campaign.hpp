#pragma once

#include "captain/classic_fixture_catalog.hpp"
#include "captain/classic_original_password.hpp"
#include "captain/classic_original_roster_progression.hpp"
#include "captain/classic_progression_content.hpp"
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

// Restored original continue state produced by the NES ROM sequence:
// 00:826A -> 01:A003 -> 00:8277 -> 02:A86E -> 00:827F -> 01:A39B.
struct ClassicOriginalCampaignContinueState {
    ClassicCampaignState campaign{};
    std::uint8_t campaign_act = 0;    // $002A (0..2 from ClassicProgressionContent::campaign_by_stage)
    std::uint8_t opponent_team = 3;   // $002B (stage + 3)
    std::uint8_t home_formation = 0;  // $002C (0..3 from 02:A86E home seeds)
    std::uint8_t mode446 = 0;         // $0446 (0 or restored_mode)
    std::uint8_t flags448 = 0;        // $0448 bit 0 (losses & 1)
    std::uint8_t misugi44d = 0;       // $044D (0 or 1; zeros type 32 initial stamina in 1E:DB62 when nonzero)
    std::array<ClassicOriginalLevelPlayer, 11> home_players{};    // active 0..10
    std::array<ClassicOriginalLevelPlayer, 10> reserve_players{}; // bench 22..31 ({0,0} when stage < 16)
};

// Builds an original password encoder input from ClassicCampaignState using
// ClassicProgressionContent::campaign_by_stage[state.current_stage] for the 10 persistent
// XP words ($0454..$0467; slot 10 display alias is omitted) and (retries & 1) for flags448.
ClassicOriginalPasswordEncodeInput make_classic_original_password_input(
    const ClassicCampaignState& state,
    const ClassicProgressionContent& progression,
    std::uint8_t mode446 = 0u,
    std::uint8_t misugi44d = 0u,
    std::optional<std::array<std::uint8_t, 2>> entropy_e1_e2 = std::nullopt);

ClassicOriginalPasswordEncodeInput make_classic_original_password_input(
    const ClassicOriginalCampaignContinueState& state,
    const ClassicProgressionContent& progression,
    std::optional<std::array<std::uint8_t, 2>> entropy_e1_e2 = std::nullopt);

// Encodes ClassicCampaignState (or ClassicOriginalCampaignContinueState) directly into 18
// original password symbols using ClassicProgressionContent and CMJPWD01 content.
ClassicOriginalPasswordSymbols encode_classic_campaign_original_password(
    const ClassicCampaignState& state,
    const ClassicProgressionContent& progression,
    const ClassicOriginalPasswordContent& password_content,
    std::array<std::uint8_t, 2> entropy_e1_e2,
    std::uint8_t mode446 = 0u,
    std::uint8_t misugi44d = 0u);

ClassicOriginalPasswordSymbols encode_classic_campaign_original_password(
    const ClassicOriginalCampaignContinueState& state,
    const ClassicProgressionContent& progression,
    const ClassicOriginalPasswordContent& password_content,
    std::array<std::uint8_t, 2> entropy_e1_e2);

// Reconstructs active campaign state, 02:A86E home/reserve lineup (11 active when stage < 16;
// +10 reserves when stage >= 16), and 01:A39B levels from a decoded original password.
ClassicOriginalCampaignContinueState restore_classic_campaign_from_original_password(
    const ClassicOriginalPasswordDecoded& decoded,
    const ClassicProgressionContent& progression,
    const ExperienceContent& xp_content,
    const ClassicFixtureCatalog& fixture_catalog);

// Full atomic original continue flow (00:826A -> 01:A003 -> 01:A276 -> 02:A86E -> 01:A39B):
// - Checksum mismatch returns false (01:A276 -> 01:A2BB) and leaves `state` unchanged byte-for-byte.
// - Malformed symbols/providers or decoded stage >= 34 throw std::invalid_argument without mutating `state`.
bool apply_classic_original_password(
    ClassicOriginalCampaignContinueState& state,
    const std::vector<std::uint8_t>& symbols,
    const ClassicOriginalPasswordContent& password_content,
    const ClassicProgressionContent& progression,
    const ExperienceContent& xp_content,
    const ClassicFixtureCatalog& fixture_catalog);

bool apply_classic_original_password(
    ClassicOriginalCampaignContinueState& state,
    const ClassicOriginalPasswordSymbols& symbols,
    const ClassicOriginalPasswordContent& password_content,
    const ClassicProgressionContent& progression,
    const ExperienceContent& xp_content,
    const ClassicFixtureCatalog& fixture_catalog);

} // namespace captain
