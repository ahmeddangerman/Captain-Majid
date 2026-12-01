#pragma once
#include "captain/area_ai_session.hpp"
#include "captain/approach_session.hpp"
#include "captain/ball_flight_session.hpp"
namespace captain {
struct AreaShotFlightPosition {
 std::uint8_t x_fraction=0,y_fraction=0;
 std::uint16_t prior_vx=0,prior_vy=0;
};
bool is_opponent_area_shot_continuation_state(const PhaseSessionState&) noexcept;
void validate_opponent_area_shot_continuation_state(const PhaseSessionState&);
// Explicit post-script8 facing/motion; no presentation, frame or RNG is inferred.
PhaseSessionResult continue_session_opponent_area_shot_after_presentation(const PhaseSessionState&,
 std::uint8_t captured_facing,std::uint8_t captured_motion,const ContactPreludeContent&,
 std::optional<std::uint8_t> unopposed_defense_action=std::nullopt);
PhaseSessionState resume_session_opponent_area_shot_attack_clock(const PhaseSessionState&);
SessionApproachResult prepare_session_opponent_area_shot_approach(const PhaseSessionState&,const ShotApproachContent&);
PhaseSessionState begin_session_opponent_area_shot_flight(const PhaseSessionState&,const AreaShotFlightPosition&,
 const MovementGeometryContent&,const BallVelocityContent&);
SessionBallStepResult advance_session_opponent_area_shot_ball_cell(const PhaseSessionState&);
PhaseSessionState resolve_session_opponent_area_shot_ball_cell(const PhaseSessionState&);
PhaseSessionState enter_session_opponent_area_shot_keeper(const PhaseSessionState&);
}
