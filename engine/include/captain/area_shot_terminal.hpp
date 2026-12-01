#pragma once

#include "captain/area_ai_session.hpp"
#include "captain/capture_clearance.hpp"
#include "captain/recovery_session.hpp"

namespace captain {

enum class BoundaryRestartKind : std::uint8_t { throw_in, corner, goal_kick };

struct AreaShotRecoveryResult {
    RecoverySessionResult recovery;
    std::optional<BoundaryRestartKind> restart{};
};

// Original 83F5 movement and field-defender XP, stopping at 8BDF or C630.
// Carries the supplied fractional position in a stationary trajectory context.
AreaResultDispatch advance_session_opponent_area_shot_terminal(const PhaseSessionState& input,
    const ShotContent& content, std::uint8_t x_fraction, std::uint8_t y_fraction);

// Original E678 setup through DE96. Use the exported clearance content and
// the existing clearance race helper for the subsequent numeric contest.
CaptureClearanceResult prepare_session_opponent_area_shot_deflection(const PhaseSessionState& input,
    const CaptureClearanceContent& content);

// The original timeout script runs before entering stationary recovery at 8BE5.
PhaseSessionState acknowledge_session_opponent_area_shot_timeout(const PhaseSessionState& input,
    std::uint8_t captured_facing, std::uint8_t captured_motion);

// Original 8BDF (result2) or 8BE5 (deflected race timeout) through the owner
// placement or boundary restart handler entry. No restart script runs here.
AreaShotRecoveryResult advance_session_opponent_area_shot_recovery(const PhaseSessionState& input,
    const ShotContent& content);

bool is_opponent_area_shot_terminal_state(const PhaseSessionState& state) noexcept;
void validate_opponent_area_shot_terminal_state(const PhaseSessionState& state);

}
