#pragma once
#include "captain/area_shot_continuation.hpp"
#include "captain/keeper_outcome_session.hpp"
#include <optional>
namespace captain {
// One original saved checkpoint per call. Observations belong to the caller,
// never a coordinate/clock profile or invented presentation/sound state.
enum class AreaShotPipelineInputKind { advance, acknowledge };
struct AreaShotPresentationObservation {
 std::uint8_t facing=0, motion=0;
 std::optional<std::uint8_t> effect_random_first{};
};
struct AreaShotPipelineInput {
 AreaShotPipelineInputKind kind=AreaShotPipelineInputKind::advance;
 std::optional<AreaShotPresentationObservation> presentation{};
 std::optional<AreaShotFlightPosition> position{};
 std::optional<std::uint8_t> unopposed_defense_action{};
 std::optional<std::uint8_t> keeper_action{};
 std::optional<std::uint8_t> current_keeper_y{};
 std::optional<MatchScoreContext> baseline_score{};
 std::optional<KeeperGoalAcknowledgement> goal_presentation{};
 std::optional<std::array<std::uint8_t,2>> stunned_thresholds{};
 std::optional<std::uint8_t> opponent_team{};
 // Explicit frozen original E2/E3 observation, never an inferred NMI frame.
 std::optional<std::array<std::uint8_t,2>> random_values{};
};
struct AreaShotPipelineContent {
 const ShotContent& shot;
 const BallVelocityContent* velocity=nullptr;
 const CaptureClearanceContent* clearance=nullptr;
};
struct AreaShotPipelineResult {
 PhaseSessionState state;
 std::vector<ControlPresentationRequest> presentation{};
 std::optional<BoundaryRestartKind> restart{};
 std::optional<std::uint8_t> outlet_recipient{};
};
bool supports_area_shot_pipeline(const PhaseSessionState&) noexcept;
bool area_shot_pipeline_consumes_random(const PhaseSessionState&) noexcept;
bool area_shot_pipeline_needs_acknowledgement(const PhaseSessionState&) noexcept;
// Missing observations/content or unsupported flight contact rejects atomically.
// Final kickoff/outlet/owner/restart states are explicit handoffs, not scripts.
AreaShotPipelineResult step_area_shot_pipeline(const PhaseSessionState&,
 const AreaShotPipelineInput&,const AreaShotPipelineContent&);
}
