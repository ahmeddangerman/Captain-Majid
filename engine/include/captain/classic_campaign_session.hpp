#pragma once

namespace captain {
struct PhaseSessionState;
// Representation and owner checks only; never executes gameplay or recurses.
void validate_session_campaign(const PhaseSessionState&);
void validate_classic_ending_session(const PhaseSessionState&);
}
