#pragma once
#include "captain/shot_content.hpp"
#include "captain/area_shot_terminal.hpp"
#include "captain/area_shot_continuation.hpp"
namespace captain {
struct FieldEncounterPresentation {
 std::uint8_t facing=0,motion=0;
 // Observed0469 aliases XPslot10's high byte; never infer a display write.
 std::optional<std::uint8_t> display_flags{};
};
struct FieldEncounterObservation {
 std::optional<std::array<std::uint8_t,2>> random_values{};
 std::optional<FieldEncounterPresentation> presentation{};
 // Fresh actual060F for strict full-prefix field direction polling.
 std::optional<std::uint8_t> fifth_raw_choice{};
 std::optional<std::uint8_t> full_prefix_raw_player{};
 std::optional<std::uint8_t> opening_blink{};
 std::optional<std::uint8_t> current_home_keeper_y{};
 std::optional<AreaShotFlightPosition> position{};
 // DFD9 does not write062B; strict one-two flight retains the supplied byte.
 std::optional<std::uint8_t> retained_flight_distance{};
};
enum class FieldEncounterBoundary {
 attack_chosen,attack_prepared,contact_ready,attack_presentation,contact_prepared,
 contact_compared,contact_result,next_defender,prefix_done,added_time,
 dispatch_ready,ball_recovery,control,restart,period_end
};
struct FieldEncounterAdvance {
 PhaseSessionState state;
 FieldEncounterBoundary boundary=FieldEncounterBoundary::contact_ready;
 ClockContinuation clock=ClockContinuation::ready;
 std::vector<ControlPresentationRequest> presentation{};
 std::optional<BoundaryRestartKind> restart{};
 std::optional<FieldRestartDecision> field_restart{};
};
bool field_encounter_needs_acknowledgement(FieldSessionPhase);
// D979 scans every other home player in ID order; statuses are not consulted.
std::vector<std::uint8_t> field_one_two_partners(const FieldPhaseState&);
// Original route0 ordinary choices; present special lists remain explicit.
void require_ordinary_field_encounter_defense(const PhaseSessionState&,std::uint8_t defender,std::uint8_t action,const ShotContent&);
std::uint8_t choose_field_encounter_defense(const PhaseSessionState&,std::uint8_t defender,const ShotContent&);
FieldEncounterAdvance choose_field_encounter_attack(const PhaseSessionState&,const ShotContent&);
// Actual804C preparation: debit the carrier once, retain pre805F cursor residue.
FieldEncounterAdvance prepare_field_encounter_attack(const PhaseSessionState&,const ShotContent&);
// Actual805F..8071. Empty prefixes skip cursor initialization entirely.
FieldEncounterAdvance initialize_field_encounter_prefix(const PhaseSessionState&);
// Actual8074..80B9, with a separate explicit8176 presentation boundary.
FieldEncounterAdvance prepare_field_encounter_contact(const PhaseSessionState&,const ShotContent&);
FieldEncounterAdvance acknowledge_field_encounter_attack(const PhaseSessionState&,const FieldEncounterPresentation&);
// Raw selector0 comparison; grouped834C area tables are never a fallback.
FieldEncounterAdvance compare_field_encounter_contact(const PhaseSessionState&,const ShotContent&);
// Actual814C..8154 postcheck, before script0. Does not award XP or advance clock.
FieldEncounterAdvance postcheck_field_encounter_contact(const PhaseSessionState&);
PhaseSessionState apply_field_encounter_presentation(const PhaseSessionState&,const FieldEncounterPresentation&);
// Actual8169/819C/81BC/81D1. XP/loss/clock occur once;531 is resumable.
FieldEncounterAdvance finish_field_encounter_contact(const PhaseSessionState&,const ShotContent&);
FieldEncounterAdvance resume_field_encounter_contact_after_clock(const PhaseSessionState&,const ShotContent&);
// Actual9085 or empty90DD timing, then80ED dispatch. No implicit acknowledgement.
FieldEncounterAdvance advance_field_encounter_prefix_clock(const PhaseSessionState&,const ShotContent&);
FieldEncounterAdvance resume_field_encounter_prefix_after_clock(const PhaseSessionState&,const ShotContent&);
FieldEncounterAdvance dispatch_field_encounter(const PhaseSessionState&,const ShotContent&);
FieldEncounterAdvance recover_field_encounter_ball(const PhaseSessionState&,const ShotContent&);
// C61E/E059 then bank28:846A. No cost, clock, subtype or move-flags write.
PhaseSessionState prepare_field_encounter_pass_target(const PhaseSessionState&,const AiPassDefenseContent&);
PhaseSessionState begin_field_encounter_pass_flight(const PhaseSessionState&,const AreaShotFlightPosition&,
 std::uint8_t distance,const MovementGeometryContent&,const BallVelocityContent&);
PhaseSessionState begin_field_encounter_one_two_return(const PhaseSessionState&,
 const MovementGeometryContent&,const BallVelocityContent&);
}
