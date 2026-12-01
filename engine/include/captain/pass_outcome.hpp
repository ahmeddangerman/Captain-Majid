#pragma once

namespace captain {

enum class PassOutcomeKind { received, intercepted };

inline constexpr unsigned pass_notice_seconds=2;

// The player number matches the label used by that match's display.
struct PassOutcome {
 PassOutcomeKind kind;
 unsigned player_number;
 bool home_team;
};

}
