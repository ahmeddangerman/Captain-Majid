#pragma once
#include "captain/control_session.hpp"
#include "captain/field_encounter_session.hpp"

namespace captain {
// LIFE away-area action4 retains its physical action/menu bytes through the
// ordinary low control states. These predicates do not capture103 or a new
// action chooser, and validation does not recurse through global validation.
bool is_classic_area_dribble_control(const PhaseSessionState&) noexcept;
void validate_classic_area_dribble_control(const PhaseSessionState&);
// Actual103/E590 -> E0DF/E233/E145. Delegate the real source directly to
// prepare_session_control: no phase substitution, C606, C60F, random sample,
// clock debit, input poll, new strength alias or raw601/HDC normalization.
// A coalesced entry requires the actual post-fieldmap/E233 observation;
// this is distinct from the intermediate script30 return.
ControlSetupResult prepare_classic_area_dribble_control(const PhaseSessionState&,
    std::optional<FieldEncounterPresentation> coalesced_post_e233={});
// Actual102/script46 return ->8003 ->803E/8041 ->8044 before C600.
// Require actual post46 P and full HDC. Four-known-only transport remains
// unsupported; never invent its fifth byte. Preserve raw601/HDC/620/616/612,
// action4/power/cost/43E and cached5FE, including a stale byte. Transfer61A
// while retiring consumed area-AI/keeper-menu adapters, set44E0/route0 and
// stop at field_contact_pending15 before a new menu, AI or strength operation.
PhaseSessionState acknowledge_classic_area_dribble_encounters(const PhaseSessionState&,
    std::optional<FieldEncounterPresentation> actual_post46={});
}
