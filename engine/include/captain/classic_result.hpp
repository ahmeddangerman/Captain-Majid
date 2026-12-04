#pragma once

#include "captain/control_tick.hpp"
#include "captain/experience.hpp"
#include "captain/phase_session.hpp"
#include "captain/classic_result_route.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace captain {

// Classic period indices matching NES $0027 progression:
// 0 = 1st half, 1 = 2nd half, 2 = extra-time 1st half, 3 = extra-time 2nd half.
enum class ClassicMatchPeriod : std::uint8_t {
    first_half = 0,
    second_half = 1,
    extra_first_half = 2,
    extra_second_half = 3
};

enum class ClassicTiebreakerRule : std::uint8_t {
    extra_time_and_penalties = 0,
    penalties_immediately = 1,
    allow_draw = 2
};

enum class ClassicMatchOutcome : std::uint8_t {
    home_win = 0,
    away_win = 1,
    draw = 2
};

enum class ClassicPeriodActionKind : std::uint8_t {
    start_next_period = 0,
    start_penalty_shootout = 1,
    finish_match = 2
};

// Explicit inputs from the original match. The opening side at $044F is
// independent of current possession ($05FB) and the restart selector ($0629).
struct ClassicOriginalPeriodContext {
    std::uint8_t stage = 0;
    std::uint8_t opponent_team = 3;
    std::uint8_t opening_kickoff_side = 0;
    std::optional<std::uint8_t> penalty_start_random{};
};

// Optional custom policy. The defaults match the opening campaign fixture.
// Custom policies do not select the original campaign's stage-specific branch.
struct ClassicPeriodConfig {
    std::uint16_t regulation_half_clock = 180;
    std::uint16_t extra_time_half_clock = 90;
    ClassicTiebreakerRule tiebreaker = ClassicTiebreakerRule::extra_time_and_penalties;
};

struct ClassicPeriodResolution {
    ClassicPeriodActionKind action = ClassicPeriodActionKind::finish_match;
    std::optional<ClassicMatchPeriod> next_period{};
    std::uint16_t next_clock_remaining = 0;
    std::uint8_t next_kickoff_side = 0;      // 0 = home, 11 = away
    std::uint8_t stamina_recovery_index = 0; // 1 = halftime (1/8; 1/16 type 32), 2 = pre-ET (1/4; 1/8 type 32), 0 = none
    std::optional<ClassicMatchOutcome> outcome{};
    std::optional<ClassicResultRoute> result_route{};
    std::optional<std::uint8_t> penalty_first_kicker_side{};
};

// Pure decision rule at ClockContinuation::period_end (remaining == 0).
ClassicPeriodResolution resolve_classic_period_end(
    ClassicMatchPeriod finished_period,
    const MatchScoreContext& score,
    const ClassicPeriodConfig& config = {});

ClassicPeriodResolution resolve_original_classic_period_end(
    ClassicMatchPeriod finished_period,
    const MatchScoreContext& score,
    const ClassicOriginalPeriodContext& original);

// D128/D155 select the same regulation duration for initial and later halves.
std::uint16_t original_classic_regulation_half_clock(std::uint8_t opponent_team) noexcept;

// Applies general inter-period field/clock/status reset and interval stamina recovery
// when transitioning into next_period (stamina_recovery_index 1 or 2 calls restore_period_stamina).
FieldPhaseState prepare_classic_next_period_field(
    const FieldPhaseState& field,
    const ClassicPeriodResolution& resolution,
    const FieldPlayerProfiles& field_profiles,
    const GoalkeeperProfiles& keeper_profiles,
    const WorldStepContent& world_step,
    const ClassicOriginalPeriodContext& original = {},
    std::uint8_t special_flags = 0);

// $CF1F clears field scratch before the bank-30 kickoff status/side setup.
FieldPhaseState reset_classic_interval_field_scratch(const FieldPhaseState& field);
FieldPhaseState apply_classic_interval_kickoff_setup(
    const FieldPhaseState& field,
    const ClassicPeriodResolution& resolution,
    const ClassicOriginalPeriodContext& original,
    std::uint8_t special_flags);

// Configurable 5-round alternating and sudden-death shootout rule. The
// supported original boundary above stops before the original kicks.
struct ClassicPenaltyShootoutState {
    std::uint8_t first_kicker_side = 0; // 0 = home kicks first, 11 = away kicks first
    std::uint8_t current_side = 0;
    std::uint8_t home_taken = 0;
    std::uint8_t away_taken = 0;
    std::uint8_t home_scored = 0;
    std::uint8_t away_scored = 0;
    bool complete = false;
    std::optional<ClassicMatchOutcome> winner{};
};

ClassicPenaltyShootoutState begin_classic_penalty_shootout(std::uint8_t first_kicker_side = 0);
ClassicPenaltyShootoutState record_classic_penalty_kick(
    const ClassicPenaltyShootoutState& state,
    bool goal_scored);

struct ClassicMatchResultSummary {
    ClassicMatchOutcome outcome = ClassicMatchOutcome::draw;
    std::uint8_t home_goals = 0;
    std::uint8_t away_goals = 0;
    bool decided_by_extra_time = false;
    bool decided_by_penalties = false;
    std::optional<ClassicPenaltyShootoutState> penalties{};
    bool campaign_advances = false;
};

ClassicMatchResultSummary summarize_classic_match_result(
    ClassicMatchPeriod final_period,
    const MatchScoreContext& score,
    const std::optional<ClassicPenaltyShootoutState>& penalties = std::nullopt);

// Replaceable experience-to-level threshold curve (strictly monotonically increasing XP requirements).
struct ClassicLevelCurve {
    // thresholds[L - 1] = minimum cumulative XP required to reach level L (1..thresholds.size()).
    std::vector<std::uint16_t> thresholds{};
};

void validate_classic_level_curve(const ClassicLevelCurve& curve);
std::uint8_t calculate_classic_level_for_xp(std::uint16_t total_xp, const ClassicLevelCurve& curve);

struct ClassicPlayerLevelUp {
    std::uint8_t roster_slot = 0; // 0..10 home roster index
    std::uint8_t player_type = 0;
    std::uint8_t old_level = 0;
    std::uint8_t new_level = 0;
    std::uint16_t total_xp = 0;
};

struct ClassicRosterProgressionResult {
    FieldRoster roster{};
    std::vector<ClassicPlayerLevelUp> level_ups{};
};

// Promotes home roster slots (0..10) whose named player_type maps to a valid ExperienceState
// slot and crosses one or more thresholds in curve. Never lowers an existing player level.
ClassicRosterProgressionResult apply_classic_post_match_levels(
    const FieldRoster& roster,
    const ExperienceState& experience,
    const ExperienceContent& content,
    const ClassicLevelCurve& curve);

} // namespace captain
