#pragma once
#include "captain/classic_away_area_menu_session.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/defender_selection.hpp"
#include "captain/phase_session.hpp"
#include "captain/shot_content.hpp"
#include "captain/control_session.hpp"
#include "captain/runtime_random.hpp"
#include "captain/pass_distance.hpp"
#include "captain/pass_outcome.hpp"
#include "captain/ball_velocity.hpp"
#include "captain/period_session.hpp"
#include "captain/classic_lifecycle.hpp"
#include "captain/area_shot_pipeline.hpp"
#include "captain/general_pass_session.hpp"
#include "captain/field_encounter_session.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/restart_execution_provider.hpp"
#include "captain/classic_original_penalty_session.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace captain {
enum class UnsupportedCapability { content, initialization, input_sequence, random_state, ball_fraction, timing, action, defender_contact, defensive_prompt, opponent_action, opponent_execution, period_transition, presentation, phase, defense_action_state, keeper_position, keeper_outlet, pass_receiver_position, loose_ball_contest };
enum class MatchTimingMode { original_backed, provisional_demo };
enum class MatchInputKind { tick, action, presentation_complete };
struct ClassicKickoffObservation {
 std::optional<std::uint8_t> random_e2{};
 std::optional<FieldEncounterPresentation> presentation{};
};
enum class MatchAction { none, pass, shot };
enum class MatchPassStage { none, awaiting_presentation, handoff, target_ready, flight_ready, flight_cell, flight_arrived };
struct MatchBallFraction { std::uint8_t x=0,y=0; };
// Legacy member names retain the save layout: x_fraction/y_fraction are the
// physical prior velocity LOW bytes639/63B, not current ball fractions634/636.
struct MatchAction5Projection { std::uint8_t direction=0,x_fraction=0,y_fraction=0; };
struct MatchPassTarget { std::uint8_t recipient=0,destination=0,counter=255,distance=0; };
struct MatchAiPassTarget { std::uint8_t recipient=0,cell=0; };
struct MatchTargetChooser { std::uint8_t index=0; };
enum class MatchDefenseStage { polling, choice_confirmed, complete, ai_chosen, attack_prepared, clock_pending, dispatch_pending, ai_pass_handoff, ai_pass_target_ready, ai_flight_ready, ai_flight_cell, ai_flight_arrived };
struct MatchDefenseMenu { MatchDefenseStage stage=MatchDefenseStage::polling; DefenseMenuPollState poll{}; std::uint8_t defender_count=0; std::optional<std::uint16_t> attack_cost{}; std::optional<MatchAiPassTarget> ai_pass_target{}; std::optional<std::uint8_t> ai_pass_distance{}; std::optional<BallTrajectoryContext> ai_trajectory{}; std::optional<std::uint8_t> ai_ball_cell{};
 // The passer runs forward for the return leg of an ordinary one-two.
 std::optional<std::uint8_t> one_two_runner{};
};
// Inputs express intent only; action outcomes and random samples are never supplied.
struct MatchInput { MatchInputKind kind; std::uint64_t sequence; std::uint8_t held=0, pressed=0; MatchAction action=MatchAction::none; std::optional<std::uint8_t> target{}; };
struct MatchEvent { ControlPresentationRequest presentation; };
// Initial state is a development snapshot, not independently verified match startup.
struct MatchConfig { std::optional<PhaseSessionState> initial{}; std::uint32_t seed=0; std::uint16_t clock=0; std::optional<std::uint8_t> random_index{}; MatchTimingMode mode=MatchTimingMode::original_backed; std::optional<MatchBallFraction> ball_fraction{}; std::optional<std::uint8_t> retained_defense_action{}; std::optional<std::uint8_t> home_keeper_y{}; bool random_values_known=false; };
struct MatchContent {
 std::optional<ShotContent> data{};
 std::optional<PassDistanceContent> pass_distance{};
 std::optional<BallVelocityContent> ball_velocity{};
 // Explicit original period/menu observations, supplied by the caller. These
 // are not inferred from coordinates or serialized as invented live state.
 std::optional<ClassicPeriodSessionInput> period_transition{};
 // Operation-local observations; persisted lifecycle facts remain authoritative.
 std::optional<ClassicLifecyclePeriodObservation> period_observation{};
 std::optional<ClassicKickoffObservation> kickoff_observation{};
 // Per-step original observations; absent values are never inferred in strict mode.
 std::optional<AreaShotPipelineInput> area_shot_observation{};
 std::optional<CaptureClearanceContent> area_shot_clearance{};
 std::optional<GeneralPassObservation> general_pass_observation{};
 std::optional<FieldEncounterObservation> field_encounter_observation{};
 std::optional<BoundaryRestartObservation> boundary_restart_observation{};
 // Explicit legacy execution dependency; distinct from the saved base identity.
 std::optional<RestartExecutionProvider> restart_execution_provider{};
 // Required owning entry bytes and independent per-operation original samples.
 std::optional<ClassicOriginalPenaltyEntry> original_penalty_entry{};
 std::optional<ClassicOriginalPenaltyObservation> original_penalty_observation{};
 std::optional<ClassicAwayAreaMenuObservation> away_area_menu_observation{};
 std::optional<ClassicDirectKeeperResultObservation> direct_keeper_result_observation{};
};
struct MatchRuntimeState { PhaseSessionState session{}; std::uint64_t last_sequence=0; std::optional<std::uint8_t> random_index{}; RuntimeRandomMemory random_memory{}; MatchTimingMode mode=MatchTimingMode::original_backed; std::uint32_t demo_rng=0; MatchPassStage pass_stage=MatchPassStage::none; std::optional<MatchPassTarget> pass_target{}; std::optional<MatchBallFraction> ball_fraction{}; std::optional<BallTrajectoryContext> pass_trajectory{}; std::optional<std::uint8_t> pass_cell{}; std::optional<MatchDefenseMenu> defense_menu{}; std::optional<MatchTargetChooser> target_chooser{}; std::vector<std::uint8_t> flight_defenders{},processed_flight_defenders{}; std::optional<std::uint8_t> retained_defense_action{}; std::optional<std::uint8_t> home_keeper_y{}; std::optional<std::uint8_t> keeper_outlet_recipient{}; std::optional<MatchAction5Projection> action5_projection{}; bool home_keeper_y_tracked=false; bool random_values_known=false;
 // Native position established by the numeric formation writer. Strict mode
 // still requires a current original observation after unmodeled frames.
 std::optional<std::uint8_t> native_away_keeper_y{}; };
struct MatchBallView { std::uint8_t x=0,y=0,cell=0; bool in_flight=false; };
// Host display page only; the full one-two list and global cursor are retained.
struct MatchTeammateTargetView {std::array<std::uint8_t,4> ids{};std::uint8_t count=0,index=0;};
std::optional<MatchTeammateTargetView> match_teammate_target_view(const MatchRuntimeState&);
struct MatchStepResult {
 MatchRuntimeState state{};
 std::vector<MatchEvent> events{};
 std::optional<UnsupportedCapability> unsupported{};
 std::string diagnostic{};
 std::optional<PassOutcome> pass_outcome{};
 std::optional<ClassicPeriodResolution> period_resolution{};
};
// Runtime trajectory is authoritative for the visible ball while a pass is in flight.
MatchBallView match_ball_view(const MatchRuntimeState&);
MatchStepResult create_match(const MatchConfig&,const MatchContent&);
// Starts only the original campaign's first fixture with provisional demo timing.
MatchStepResult create_first_match(std::uint32_t seed,const MatchContent&);
// Validates explicitly established CURRENT keeper-position knowledge. Numeric
// operations preserve it; a fresh modeled formation write replaces it.
bool supports_tracked_home_keeper_y(const MatchRuntimeState&);
MatchStepResult step_match(const MatchRuntimeState&,const MatchInput&,const MatchContent&);
const char* capability_name(UnsupportedCapability);
}
