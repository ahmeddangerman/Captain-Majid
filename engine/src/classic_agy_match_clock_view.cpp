#include "captain/classic_agy_match_clock_view.hpp"

#include <stdexcept>

namespace captain {

ClassicMatchMinute classic_match_minute(ClassicMatchPeriod period, std::uint16_t half_clock, std::uint16_t remaining) {
    if (half_clock == 0u) throw std::invalid_argument("Half clock must be positive");
    if (remaining > half_clock) throw std::invalid_argument("Remaining ticks exceed the half clock");

    unsigned start = 0u;
    unsigned length = 45u;
    switch (period) {
    case ClassicMatchPeriod::first_half: start = 0u; length = 45u; break;
    case ClassicMatchPeriod::second_half: start = 45u; length = 45u; break;
    case ClassicMatchPeriod::extra_first_half: start = 90u; length = 15u; break;
    case ClassicMatchPeriod::extra_second_half: start = 105u; length = 15u; break;
    default: throw std::invalid_argument("Invalid Classic match period");
    }

    ClassicMatchMinute out{};
    out.period_end_minute = static_cast<std::uint8_t>(start + length);
    if (remaining == 0u) {
        out.minute = out.period_end_minute;
        out.in_stoppage = true;
        return out;
    }
    const unsigned elapsed = unsigned(half_clock) - remaining;
    // Elapsed minutes within the half, shown 1-based and capped at the half's last minute.
    unsigned within = (elapsed * length) / half_clock + 1u;
    if (within > length) within = length;
    out.minute = static_cast<std::uint8_t>(start + within);
    return out;
}

std::string format_classic_match_minute(const ClassicMatchMinute& minute) {
    std::string text = std::to_string(unsigned(minute.minute));
    if (minute.in_stoppage) text += '+';
    text += '\'';
    return text;
}

} // namespace captain
