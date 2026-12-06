#pragma once
#include "captain/field_encounter_session.hpp"

namespace captain {
struct OpponentAreaShotAdvance {
    PhaseSessionState state;
    std::vector<ControlPresentationRequest> presentation{};
    ClockContinuation clock=ClockContinuation::ready;
};
// Typed R-family entry. The area arrays alias the first four physical HDC
// actions/subtypes. Optional HDC also retains the independently known fifth.
bool is_opponent_area_shot_session_state(const PhaseSessionState&) noexcept;
void validate_opponent_area_shot_session_state(const PhaseSessionState&);
bool opponent_area_shot_needs_acknowledgement(const PhaseSessionState&) noexcept;
bool opponent_area_shot_consumes_random(const PhaseSessionState&) noexcept;
bool is_opponent_area_shot_session_continuation(const PhaseSessionState&) noexcept;
void validate_opponent_area_shot_session_continuation(const PhaseSessionState&);
// Without a saved lifecycle the original Task009 shot-only admission remains.
// Lifecycle category1 also owns the actual final actions1/4/5.
OpponentAreaShotAdvance choose_opponent_area_shot_attack(const PhaseSessionState&,const ShotContent&);
OpponentAreaShotAdvance prepare_opponent_area_shot_attack(const PhaseSessionState&,const ShotContent&);
OpponentAreaShotAdvance begin_opponent_area_shot_prefix(const PhaseSessionState&);
OpponentAreaShotAdvance acknowledge_opponent_area_shot_prefix(const PhaseSessionState&,const FieldEncounterPresentation&);
OpponentAreaShotAdvance compare_opponent_area_shot_defender(const PhaseSessionState&,const ShotContent&);
OpponentAreaShotAdvance advance_opponent_area_shot_contact_clock(const PhaseSessionState&,const ShotContent&);
OpponentAreaShotAdvance resume_opponent_area_shot_contact_clock(const PhaseSessionState&);
OpponentAreaShotAdvance acknowledge_opponent_area_shot_contact(const PhaseSessionState&,const FieldEncounterPresentation&);
OpponentAreaShotAdvance advance_opponent_area_shot_defender(const PhaseSessionState&);
OpponentAreaShotAdvance advance_opponent_area_shot_prefix_clock(const PhaseSessionState&,const ShotContent&);
OpponentAreaShotAdvance resume_opponent_area_shot_prefix_clock(const PhaseSessionState&);
OpponentAreaShotAdvance dispatch_opponent_area_shot(const PhaseSessionState&,const ShotContent&,
    std::optional<std::uint8_t> observed_motion={});
OpponentAreaShotAdvance acknowledge_opponent_area_shot_attack(const PhaseSessionState&,const FieldEncounterPresentation&,
    const ShotContent&,std::optional<std::uint8_t> unopposed_defense_action={});
OpponentAreaShotAdvance resume_opponent_area_shot_attack_clock(const PhaseSessionState&,
    const CaptureClearanceContent* =nullptr);
struct OpponentAreaKeeperEventProjection {
    // Bank20:8796 seeds its accumulators from639/63B, the LOW velocity
    // bytes. These are separate observations from634/636 ball fractions.
    std::uint8_t velocity_x_low{},velocity_y_low{},direction{};
};
//597 owns an actual66 ACK and requires its P;599 skipped66 and forbids P.
// Both project ball HIGH bytes and stop at598/E5CC, before8CA4/5FE writes.
// No current random sample is used to re-decide a saved597 presentation.
OpponentAreaShotAdvance project_opponent_area_keeper_event(const PhaseSessionState&,
    std::optional<FieldEncounterPresentation> after66,
    std::optional<OpponentAreaKeeperEventProjection>,const BallVelocityContent&);
SessionApproachResult prepare_opponent_area_shot_approach(const PhaseSessionState&,const ShotApproachContent&);
PhaseSessionState begin_opponent_area_shot_flight(const PhaseSessionState&,const AreaShotFlightPosition&,
    const MovementGeometryContent&,const BallVelocityContent&);
PhaseSessionState begin_opponent_area_pass_flight(const PhaseSessionState&,const AreaShotFlightPosition&,
    std::uint16_t distance,const MovementGeometryContent&,const BallVelocityContent&);
struct OpponentAreaShotRecovery {
    PhaseSessionState state;
    std::optional<BoundaryRestartKind> restart{};
    bool side_music_requested=false;
};
OpponentAreaShotRecovery recover_opponent_area_shot_ball(const PhaseSessionState&,const ShotContent&,
    std::optional<std::uint8_t> observed_motion={});
CaptureClearanceResult prepare_opponent_area_shot_deflection(const PhaseSessionState&,const CaptureClearanceContent&,
    std::optional<std::uint8_t> observed_motion={});
ClearanceRaceResult resolve_opponent_area_shot_deflection_race(const PhaseSessionState&,const ShotContent&,
    std::optional<std::uint8_t> observed_motion={});
OpponentAreaShotAdvance acknowledge_opponent_area_shot_timeout(const PhaseSessionState&,const FieldEncounterPresentation&);
ControlSetupResult prepare_opponent_area_shot_control(const PhaseSessionState&);
}
