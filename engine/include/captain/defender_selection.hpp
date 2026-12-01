#pragma once

#include <array>
#include <cstdint>
#include <istream>
#include <vector>

namespace captain {
struct DefenderSelectionPlayer {
    std::uint8_t x;
    std::uint8_t y;
    bool status_nonzero;
};

struct DefenderSelectionInput {
    std::uint8_t possession_side; // The ROM's $05FB: 0 or 11.
    std::uint8_t ball_x;
    std::uint8_t ball_y;
    std::uint8_t radius;
    std::array<DefenderSelectionPlayer, 20> players; // IDs 1–10, then 12–21.
};

// Mirrors the ROM selector at $E4D7. Returns opposing field-player IDs in
// scan order when both coordinate deltas are strictly smaller than radius.
std::vector<std::uint8_t> select_field_defenders(const DefenderSelectionInput& input);

struct GoalAreaKeeperSelectionInput {
    std::uint8_t possession_side, ball_x, ball_y, random_first, selected_count;
    bool keeper_unavailable;
};
std::array<std::uint8_t,9> load_goal_area_keeper_cells(std::istream& input);
// The nine cell IDs are caller-supplied content; this does not mutate a defender prefix.
bool select_goal_area_keeper(const GoalAreaKeeperSelectionInput& input,
                             const std::array<std::uint8_t,9>& cells);

// Original CDE2 field cell, or255 for coordinates outside the field.
std::uint8_t field_cell_at(std::uint8_t x, std::uint8_t y);
constexpr bool in_field_goal_area(std::uint8_t x,std::uint8_t y) {
    return y>=96 && y<160 && (x<80 || x>=176);
}

struct FlightDefenderSelectionInput {
    std::uint8_t possession_side, ball_cell;
    std::uint8_t random_first, random_second, threshold;
    std::array<DefenderSelectionPlayer, 20> players; // IDs1–10, then12–21.
};
// Empty-list original87E1 selection. No movement or random-state consumption.
std::vector<std::uint8_t> select_flight_defenders(const FlightDefenderSelectionInput& input);
// Retains the prior prefix, including duplicate IDs, up to the original side capacity.
std::vector<std::uint8_t> accumulate_flight_defenders(const FlightDefenderSelectionInput& input,const std::vector<std::uint8_t>& prior);
}
