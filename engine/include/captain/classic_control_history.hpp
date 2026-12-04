#pragma once
#include "captain/phase_session.hpp"

namespace captain {
// General LIFE low-control owner. Active contact/menu/flight/pass/restart/PK
// adapters retain their separate owners; inactive43B/C/D/E/621/616/612,
// raw601 tails and known HDC bytes are not interpreted as current choices.
bool is_saved_classic_control(const PhaseSessionState&) noexcept;
// Independent validator only: no global-validation recursion, numeric writes,
// new contexts, normalization or inferred HDC fifth byte.
void validate_saved_classic_control(const PhaseSessionState&);
}
