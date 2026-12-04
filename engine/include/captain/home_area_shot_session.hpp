#pragma once
#include "captain/phase_session.hpp"
#include "captain/shot_content.hpp"
#include "captain/control_session.hpp"
#include "captain/capture_clearance.hpp"

namespace captain {
enum class BoundaryRestartKind : std::uint8_t;
struct AreaShotFlightPosition;
struct MovementGeometryContent;
struct BallVelocityContent;
struct HomeAreaShotPresentation {
    std::uint8_t facing{},motion{};
    std::optional<std::uint8_t> display_flags{}; // physical0469, not an inferred8E write
    // Actual F3 samples in result5/6, then7. These are distinct from the
    // final post-presentation E2/E3 observation and never inferred from it.
    std::optional<std::array<std::uint8_t,2>> result_effect_random_first{};
};
struct HomeAreaShotEffectResult {std::uint16_t stamina=0;bool hit=false;};
HomeAreaShotEffectResult apply_home_area_shot_presentation_effect(std::uint16_t stamina,
    std::uint8_t effect,std::uint8_t random_first);
struct HomeAreaShotAdvance {
    PhaseSessionState state;
    std::vector<ControlPresentationRequest> presentation{};
    ClockContinuation clock{ClockContinuation::ready};
};
bool is_home_area_shot_session_state(const PhaseSessionState&) noexcept;
void validate_home_area_shot_session_state(const PhaseSessionState&);
bool home_area_shot_needs_acknowledgement(const PhaseSessionState&) noexcept;
bool home_area_shot_consumes_random(const PhaseSessionState&) noexcept;
bool is_home_area_shot_continuation_state(const PhaseSessionState&) noexcept;
void validate_home_area_shot_continuation_state(const PhaseSessionState&);
SpecialMoveChoice choose_home_area_shot_defense_choice(const PhaseSessionState&,
    std::uint8_t defender,const ShotContent&);
// Entry829D is AFTER the real selector2 defensive choices. Neither this
// operation nor a later variant change re-evaluates the retained HDC bytes.
HomeAreaShotAdvance prepare_home_area_shot_attack(const PhaseSessionState&,const ShotContent&);
HomeAreaShotAdvance begin_home_area_shot_prefix(const PhaseSessionState&);
HomeAreaShotAdvance acknowledge_home_area_shot_prefix(const PhaseSessionState&,const HomeAreaShotPresentation&);
HomeAreaShotAdvance compare_home_area_shot_defender(const PhaseSessionState&,const ShotContent&);
HomeAreaShotAdvance advance_home_area_shot_contact_clock(const PhaseSessionState&,const ShotContent&);
HomeAreaShotAdvance resume_home_area_shot_contact_clock(const PhaseSessionState&);
HomeAreaShotAdvance acknowledge_home_area_shot_contact(const PhaseSessionState&,const HomeAreaShotPresentation&);
HomeAreaShotAdvance advance_home_area_shot_defender(const PhaseSessionState&);
HomeAreaShotAdvance advance_home_area_shot_prefix_clock(const PhaseSessionState&,const ShotContent&);
HomeAreaShotAdvance resume_home_area_shot_prefix_clock(const PhaseSessionState&);
HomeAreaShotAdvance dispatch_home_area_shot(const PhaseSessionState&,const ShotContent&);
HomeAreaShotAdvance dispatch_home_area_shot(const PhaseSessionState&,const ShotContent&,
    std::optional<std::uint8_t> observed_motion);
HomeAreaShotAdvance acknowledge_home_area_shot_attack(const PhaseSessionState&,const HomeAreaShotPresentation&,
    const ShotContent&,std::optional<std::uint8_t> unopposed_defense_action={});
HomeAreaShotAdvance resume_home_area_shot_attack_clock(const PhaseSessionState&);
// Actual home action1 C612/DE5E handoff. The confirmed D7E8 target is
// retained; no shot approach, target chooser, energy debit or RNG is invented.
PhaseSessionState begin_home_area_pass_flight(const PhaseSessionState&,
    const AreaShotFlightPosition&,std::uint8_t distance,
    const MovementGeometryContent&,const BallVelocityContent&);
ControlSetupResult prepare_home_area_shot_control(const PhaseSessionState&);
struct HomeAreaShotRecovery {
    PhaseSessionState state;
    std::optional<BoundaryRestartKind> restart{};
    bool side_music_requested=false;
};
HomeAreaShotRecovery recover_home_area_shot_ball(const PhaseSessionState&,const ShotContent&);
CaptureClearanceResult prepare_home_area_shot_deflection(const PhaseSessionState&,const CaptureClearanceContent&);
ClearanceRaceResult resolve_home_area_shot_deflection_race(const PhaseSessionState&,const ShotContent&);
HomeAreaShotAdvance acknowledge_home_area_shot_deflection_timeout(const PhaseSessionState&,const HomeAreaShotPresentation&);
}
