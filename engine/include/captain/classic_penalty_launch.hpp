#pragma once
#include "captain/phase_session.hpp"
#include "captain/field_encounter_session.hpp"

namespace captain {
// Saved original period dispatcher -> CF1F clear -> intro acknowledgement ->
// owning95E1 PK entry. Requires a consumed source that actually selects PK.
// No CF4F status/roster reset, timing policy or forecast opening RNG is applied.
// after_intro supplies only its actual presentation writes; absence of469 is
// distinct from an observed zero. Both cases retain CF1F's known-zero low468.
PhaseSessionState prepare_saved_classic_penalty_launch(
    const PhaseSessionState&,const FieldEncounterPresentation& after_intro);
}
