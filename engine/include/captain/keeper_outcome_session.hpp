#pragma once

#include "captain/area_shot_terminal.hpp"
#include "captain/keeper_save_session.hpp"

namespace captain {

// Bank 26 after the caller has acknowledged the keeper result display.
KeeperSaveResult resolve_session_keeper_outcome(const PhaseSessionState& input,
    MatchScoreContext baseline, const ShotContent& content);
// Script9 invokes822C once before the numeric outcome. Script12 has no F3
// call. The actual invocation byte is distinct from final E2/E3; this combined
// acknowledgement leaves the pending phase before a save can repeat the hit.
KeeperSaveResult acknowledge_session_keeper_outcome(const PhaseSessionState& input,
    MatchScoreContext baseline,const ShotContent& content,
    std::optional<std::uint8_t> effect_random_first={});

struct KeeperGoalAcknowledgement {
    std::uint8_t facing, motion_requested, script_flags;
    std::uint8_t ball_mode = 0;
};

// Bank 26 $85BF through $85DD after the celebration and menu.
PhaseSessionState acknowledge_session_keeper_goal(const PhaseSessionState& input,
    KeeperGoalAcknowledgement presented);

// Bank 26 $8BDF / $8BE5 through recovery or the restart handler entry.
AreaShotRecoveryResult advance_session_keeper_recovery(const PhaseSessionState& input,
    const ShotContent& content, std::uint8_t captured_motion);

struct KeeperOutletResult {
    PhaseSessionState state;
    std::uint8_t recipient;
};

// Bank 30 $DDFD through $DE38. Always supply current/tracked original keeper Y;
// historical formation coordinates are not current evidence. The caller owns
// the following pass. Missing current evidence rejects atomically.
KeeperOutletResult prepare_session_keeper_outlet(const PhaseSessionState& input,
    std::optional<std::uint8_t> captured_keeper_y = std::nullopt);

bool is_session_keeper_outcome_handoff(const PhaseSessionState& input) noexcept;
void validate_session_keeper_outcome_handoff(const PhaseSessionState& input);

}
