#pragma once
#include "captain/field_encounter_session.hpp"
#include "captain/general_pass_session.hpp"

namespace captain {
bool is_special_flight_session_state(const PhaseSessionState& state) noexcept;
// Independent owning-state checks; never calls the global phase validator.
void validate_special_flight_session_state(const PhaseSessionState& state);
bool is_special_flight_terminal_state(const PhaseSessionState& state) noexcept;
void validate_special_flight_terminal_state(const PhaseSessionState& state);
// Actual8835..8840, before wait1. The runtime owns that genuine wait request.
PhaseSessionState begin_special_flight_contacts(const PhaseSessionState& state);
// After the observed wait1: numeric selector7,888D comparison and44E restore
// are atomic. Output595 is before the actual script11 request/acknowledgement.
PhaseSessionState compare_special_flight_contact(const PhaseSessionState& state,const ShotContent& content);
// Apply actual script11 postconditions and its ONE8677 sample, then XP/loss/
// status/clock once. The caller MUST map the returned route to its owning
// phase atomically before global validation or saving the numeric result.
GeneralPassContactAdvance finish_special_flight_contact(const PhaseSessionState& state,
    const FieldEncounterPresentation& observed,const ShotContent& content);
// Already-applied XP/loss/clock/effect are not repeated after display67.
// The same route-mapping obligation applies to this numeric result.
GeneralPassContactAdvance resume_special_flight_contact_after_clock(
    const PhaseSessionState& state,const ShotContent& content);
}
