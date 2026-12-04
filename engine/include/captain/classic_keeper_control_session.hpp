#pragma once
#include "captain/control_session.hpp"
#include "captain/field_encounter_session.hpp"

namespace captain {
// Only the saved610 caller/presentation boundary is owned here. Validation
// independently reprojects its retained caller to608; it does not recurse
// through the global phase validator or own the later low control states.
bool is_classic_keeper_control(const PhaseSessionState&) noexcept;
void validate_classic_keeper_control(const PhaseSessionState&);
//608 race winners test801E first: nonarea requests28 when possession stayed
// away,62 when the original away possession changed to home. Nonarea timeout
// or result2 recovery requests44. Result3's C60F directly enters E0DF, even
// in the goal area;30 is its coalesced control placeholder, not a preliminary
// script. Begin changes only the phase and preserves the owning caller tuple.
ControlSetupResult begin_classic_keeper_control(const PhaseSessionState&);
//610 requires actual coalesced post-fieldmap/E233 P, distinct from the earlier
// script30 return. The supplied single/pair effect samples are unconsumed.
// Delegate the actual610 source directly to shared E0DF/E233 numeric setup;
// no phase substitution, C606, clock/XP reward, RNG sample or attack preparation.
ControlSetupResult prepare_classic_keeper_control(const PhaseSessionState&,
    std::optional<FieldEncounterPresentation> coalesced_post_e233={});
}
