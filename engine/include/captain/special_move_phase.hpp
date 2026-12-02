#pragma once

#include "captain/phase_session.hpp"
#include "captain/shot_content.hpp"

namespace captain {
// Queries the retained physical context. Missing2B/448 are allowed only when
// every completion of the unknown bytes gives the same ordered catalog.
std::vector<std::uint8_t> session_special_move_options(const PhaseSessionState&,
    std::uint8_t actor,SpecialMoveNamespace,std::uint8_t action,const ShotContent&);
PhaseSessionState begin_session_special_move_menu(const PhaseSessionState&,
    std::uint8_t actor,SpecialMoveNamespace,std::uint8_t action,const ShotContent&);
PhaseSessionState poll_session_special_move_menu(const PhaseSessionState&,std::uint8_t pressed);
// D717/D746 inspection only: no energy, clock or D406 defensive registration.
PhaseSessionState inspect_session_special_move_menu(const PhaseSessionState&,const ShotContent&);
// D792 only; story17/18 continuations remain separate owning operations.
PhaseSessionState normalize_session_special_move_attack(const PhaseSessionState&);
}
