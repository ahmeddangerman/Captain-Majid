#pragma once

#include "captain/classic_result.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace captain {

struct MatchRuntimeState;

// Native match-statistics aggregator for result/summary screens. This is an
// enhancement layer: the original cartridge does not display these totals, and
// nothing here feeds back into Classic gameplay decisions.
enum class ClassicStatEventKind : std::uint8_t {
    possession_tick = 0,
    shot = 1,
    shot_on_target = 2,
    goal = 3,
    keeper_save = 4,
    pass_attempt = 5,
    pass_complete = 6,
    interception = 7,
    special_move = 8
};

struct ClassicStatEvent {
    ClassicStatEventKind kind = ClassicStatEventKind::possession_tick;
    std::uint8_t side = 0;      // Acting team: 0 = home, 11 = away
    std::uint8_t player_id = 0; // Roster slot 0..21 of the acting player (ignored for possession ticks)
    std::uint8_t player_type = 0;
    ClassicMatchPeriod period = ClassicMatchPeriod::first_half;
    std::uint16_t clock_remaining = 0;
};

struct ClassicTeamStats {
    std::uint16_t goals = 0;
    std::uint16_t shots = 0;
    std::uint16_t shots_on_target = 0;
    std::uint16_t keeper_saves = 0;
    std::uint32_t possession_ticks = 0;
    std::uint16_t passes_attempted = 0;
    std::uint16_t passes_completed = 0;
    std::uint16_t interceptions = 0;
    std::uint16_t special_moves = 0;
};

struct ClassicGoalRecord {
    std::uint8_t side = 0;
    std::uint8_t scorer_id = 0;
    std::uint8_t scorer_type = 0;
    ClassicMatchPeriod period = ClassicMatchPeriod::first_half;
    std::uint16_t clock_remaining = 0;
};

struct ClassicMatchStats {
    std::array<ClassicTeamStats, 2> teams{}; // [0] home, [1] away
    std::vector<ClassicGoalRecord> goals{};
};

// Returns a new aggregate with one event applied. Counters saturate rather than wrap.
// Shot-on-target implies a shot; a goal implies a shot on target. Rejects invalid side,
// a player slot not belonging to the acting side, or a keeper save not made by slot 0/11.
ClassicMatchStats record_classic_stat_event(const ClassicMatchStats& stats, const ClassicStatEvent& event);

// Integer possession percentage for side (0 or 11), rounded half-up; returns 50 when no ticks were recorded.
std::uint8_t classic_possession_percent(const ClassicMatchStats& stats, std::uint8_t side);

// Confirms aggregate goals and goal records agree with the match score (left = home, right = away).
void verify_classic_stats_against_score(const ClassicMatchStats& stats, const MatchScoreContext& score);

// Non-invasive runtime step observer: derives stat events from an accepted
// step_match transition (before -> after) and appends them to stats.
void observe_classic_match_stats_step(
    const MatchRuntimeState& before,
    const MatchRuntimeState& after,
    ClassicMatchStats& stats);

} // namespace captain
