#pragma once
#include "captain/shot_content.hpp"
#include "captain/area_shot_terminal.hpp"
#include "captain/area_shot_continuation.hpp"

namespace captain {
struct BoundaryRestartPresentation {
 std::uint8_t facing=0,motion=0;
 std::optional<std::uint8_t> display_flags{};
 // Physical0443 may be written by the original presentation script itself.
 std::optional<std::uint8_t> move_flags{};
 // Actual single F3 invocation in the acknowledged11 or9 script.
 std::optional<std::uint8_t> effect_random_first{};
};
struct BoundaryRestartObservation {
 std::optional<std::array<std::uint8_t,2>> random_values{};
 std::optional<BoundaryRestartPresentation> presentation{};
 // CURRENT Y observations, never historical kickoff-formation lookups.
 std::optional<std::uint8_t> home_keeper_y{},away_keeper_y{};
 // Actual A at8CA4: its low bit controls possession transfer at8CEA.
 std::optional<std::uint8_t> caller_mode{};
 std::optional<AreaShotFlightPosition> position{};
 //062B is retained by goal-kick/throw callers that do not runDF8B.
 std::optional<std::uint8_t> retained_flight_distance{};
 // Logical held/pressed input, consumed only by an actual menu operation.
 std::optional<std::array<std::uint8_t,2>> buttons{};
 // Initial D852 may consume old candidate RAM before any new D8F7 scan.
 std::optional<BoundaryRestartTargetCandidates> retained_target_candidates{};
};
bool boundary_restart_needs_acknowledgement(FieldSessionPhase) noexcept;
struct BoundaryRestartAdvance {
 PhaseSessionState state;
 std::vector<ControlPresentationRequest> presentation{};
 std::optional<BoundaryRestartKind> boundary{};
 ClockContinuation clock=ClockContinuation::ready;
 // CF4F clears keeper Y-low bytes307/38B, represented by keeper.penalty(+7).
 bool keeper_y_low_cleared=false;
 // Actual D093 intent after an opposing free-ball winner; no audio engine runs.
 bool side_music_requested=false;
};
// Real8CA4 out-of-play entry. Foul-result4 routing has a distinct caller.
BoundaryRestartAdvance begin_boundary_restart(const PhaseSessionState&,const BoundaryRestartObservation&,const ShotContent&);
// Advance one owning restart/menu/contact or post-catch keeper-outlet operation.
BoundaryRestartAdvance advance_boundary_restart(const PhaseSessionState&,const BoundaryRestartObservation&,const ShotContent&,
 const PassDistanceContent* distance=nullptr);
// E73E setup from the genuine restart caller; no second preparation or clock.
PhaseSessionState begin_boundary_restart_flight(const PhaseSessionState&,
 const BoundaryRestartObservation&,const MovementGeometryContent&,const BallVelocityContent&);
SessionBallStepResult advance_boundary_restart_flight(const PhaseSessionState&);
PhaseSessionState resolve_boundary_restart_flight_cell(const PhaseSessionState&);
}
