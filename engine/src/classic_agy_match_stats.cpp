#include "captain/classic_agy_match_stats.hpp"

#include <limits>
#include <stdexcept>

namespace captain {
namespace {

std::size_t team_index(std::uint8_t side) {
    if (side == 0u) return 0u;
    if (side == 11u) return 1u;
    throw std::invalid_argument("Classic stat side must be 0 (home) or 11 (away)");
}

void bump(std::uint16_t& counter) noexcept {
    if (counter < std::numeric_limits<std::uint16_t>::max()) ++counter;
}

void bump(std::uint32_t& counter) noexcept {
    if (counter < std::numeric_limits<std::uint32_t>::max()) ++counter;
}

void validate_player(const ClassicStatEvent& event) {
    if (event.player_id > 21u) {
        throw std::invalid_argument("Classic stat player slot must be in 0..21");
    }
    const std::uint8_t owner_side = event.player_id < 11u ? 0u : 11u;
    if (owner_side != event.side) {
        throw std::invalid_argument("Classic stat player slot does not belong to the acting side");
    }
}

} // namespace

ClassicMatchStats record_classic_stat_event(const ClassicMatchStats& stats, const ClassicStatEvent& event) {
    const auto index = team_index(event.side);
    if (static_cast<unsigned>(event.period) > static_cast<unsigned>(ClassicMatchPeriod::extra_second_half)) {
        throw std::invalid_argument("Invalid Classic stat period");
    }
    if (static_cast<unsigned>(event.kind) > static_cast<unsigned>(ClassicStatEventKind::special_move)) {
        throw std::invalid_argument("Unsupported Classic stat event kind");
    }
    if (event.kind != ClassicStatEventKind::possession_tick) {
        validate_player(event);
    }
    if (event.kind == ClassicStatEventKind::keeper_save && event.player_id != 0u && event.player_id != 11u) {
        throw std::invalid_argument("Keeper save must be credited to goalkeeper slot 0 or 11");
    }

    ClassicMatchStats next = stats;
    auto& team = next.teams[index];
    switch (event.kind) {
    case ClassicStatEventKind::possession_tick:
        bump(team.possession_ticks);
        break;
    case ClassicStatEventKind::shot:
        bump(team.shots);
        break;
    case ClassicStatEventKind::shot_on_target:
        bump(team.shots);
        bump(team.shots_on_target);
        break;
    case ClassicStatEventKind::goal:
        bump(team.shots);
        bump(team.shots_on_target);
        bump(team.goals);
        next.goals.push_back({event.side, event.player_id, event.player_type, event.period, event.clock_remaining});
        break;
    case ClassicStatEventKind::keeper_save:
        bump(team.keeper_saves);
        break;
    case ClassicStatEventKind::pass_attempt:
        bump(team.passes_attempted);
        break;
    case ClassicStatEventKind::pass_complete:
        bump(team.passes_attempted);
        bump(team.passes_completed);
        break;
    case ClassicStatEventKind::interception:
        bump(team.interceptions);
        break;
    case ClassicStatEventKind::special_move:
        bump(team.special_moves);
        break;
    }
    return next;
}

std::uint8_t classic_possession_percent(const ClassicMatchStats& stats, std::uint8_t side) {
    const auto index = team_index(side);
    const std::uint64_t mine = stats.teams[index].possession_ticks;
    const std::uint64_t total = mine + stats.teams[1u - index].possession_ticks;
    if (total == 0u) return 50u;
    return static_cast<std::uint8_t>((mine * 200u + total) / (total * 2u));
}

void verify_classic_stats_against_score(const ClassicMatchStats& stats, const MatchScoreContext& score) {
    if (stats.teams[0].goals != score.left_goals || stats.teams[1].goals != score.right_goals) {
        throw std::invalid_argument("Classic stat goal totals disagree with the match score");
    }
    std::size_t home_records = 0u;
    std::size_t away_records = 0u;
    for (const auto& goal : stats.goals) {
        if (goal.side == 0u) {
            ++home_records;
        } else if (goal.side == 11u) {
            ++away_records;
        } else {
            throw std::invalid_argument("Classic goal record has an invalid side");
        }
    }
    if (home_records != score.left_goals || away_records != score.right_goals) {
        throw std::invalid_argument("Classic goal records disagree with the match score");
    }
}

} // namespace captain
