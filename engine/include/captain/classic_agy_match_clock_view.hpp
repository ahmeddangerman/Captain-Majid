#pragma once

#include "captain/classic_result.hpp"

#include <cstdint>
#include <string>

namespace captain {

// Native HUD/result-screen helper that converts the engine's remaining clock ticks
// into conventional football minutes (45-minute halves, 15-minute extra-time halves).
// This is a presentation enhancement only; it never alters the Classic clock.
struct ClassicMatchMinute {
    std::uint8_t minute = 0;        // 1-based elapsed minute shown to the player (e.g. 61)
    std::uint8_t period_end_minute = 45; // 45, 90, 105 or 120
    bool in_stoppage = false;       // true once the half's ticks are exhausted (remaining == 0)
};

// half_clock is the full tick count for this half (180/210 regulation, 90 extra time).
// Rejects remaining > half_clock or half_clock == 0.
ClassicMatchMinute classic_match_minute(ClassicMatchPeriod period, std::uint16_t half_clock, std::uint16_t remaining);

// Formats e.g. "61'" or "45+'" (stoppage) for HUD/goal lists.
std::string format_classic_match_minute(const ClassicMatchMinute& minute);

} // namespace captain
