#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace captain {
// Distinct A10 wall comparison provider, not the A9 goal-foul variation pair.
struct BoundaryFoulWallContent {
    std::array<std::uint8_t,2> comparison_variation{};
    std::array<std::uint8_t,4> thresholds{};
};
void validate_boundary_foul_wall_content(const BoundaryFoulWallContent&);
struct BoundaryFoulRegionsContent {
    std::array<std::vector<std::uint8_t>,5> cells{};
};
void validate_boundary_foul_regions_content(const BoundaryFoulRegionsContent&);
// Original9381: mirror X with byte negation and Y with XOR255 for side11,
// skip regions below normalizedX160, otherwise take the first owning list match.
std::optional<std::uint8_t> select_boundary_foul_formation(std::uint8_t side,
    std::uint8_t ball_x,std::uint8_t ball_y,const BoundaryFoulRegionsContent&);
// Original boundary callers own different tables from area/player AI selectors.
// The selected team record's offsets6..8 are not generic player-type slots.
struct BoundaryRestartContent {
    std::array<std::uint8_t,4> throw_in_takers{};
    std::array<std::array<std::uint8_t,4>,10> taker_navigation{};
    std::uint8_t corner_team_flags=0,corner_action_row=0,corner_recipient_row=0;
    std::array<std::uint8_t,4> corner_action_choices{};
};
struct BoundaryCornerChoice {
    std::uint8_t formation=0,taker=0,candidate=0,recipient_row=0;
};
struct BoundaryThrowTarget {
    std::uint8_t cell=0,horizontal_offset=0,depth=0;
    bool scan_candidates=false;
};
void validate_boundary_restart_content(const BoundaryRestartContent&);
std::uint8_t select_boundary_throw_in_taker(std::uint8_t side,std::uint8_t x,
    std::uint8_t y,const BoundaryRestartContent&);
std::uint8_t navigate_boundary_restart_taker(std::uint8_t current,std::uint8_t pressed,
    const BoundaryRestartContent&);
BoundaryCornerChoice choose_boundary_corner(std::uint8_t formation,std::uint8_t random,
    const BoundaryRestartContent&);
// Physical061E/0626/0627 and the91FC held-input branch, including clamped scans.
BoundaryThrowTarget move_boundary_throw_target(std::uint8_t origin,std::uint8_t raw_offset,
    std::uint8_t depth,bool bottom,std::uint8_t held);
// The selected TEAM+8 owning recipient row; low two entry bits are unused here.
std::uint8_t select_boundary_corner_recipient(const std::array<std::uint8_t,8>& row,
    std::uint8_t taker,std::uint8_t random_first,std::uint8_t random_second);
}
