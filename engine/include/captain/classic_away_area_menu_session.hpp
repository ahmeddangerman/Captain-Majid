#pragma once
#include "captain/action_menu.hpp"
#include "captain/field_encounter_session.hpp"
#include <array>
#include <cstdint>
#include <optional>

namespace captain {
struct ClassicAwayAreaMenuObservation {
    FieldEncounterPresentation presentation;
    // D378 does not establish either of these retained values. When a
    // nonempty menu lacks their saved owners, the caller must observe them.
    std::optional<std::uint8_t> blink620{};
    std::optional<std::array<std::uint8_t,4>> retained_subtypes606{};
};
bool is_saved_classic_away_area_menu(const PhaseSessionState&) noexcept;
void validate_saved_classic_away_area_menu(const PhaseSessionState&);
// Existing65, away route1: conditional keeper insertion, script47 return,
// common D575/D578 writes, then empty68 or the first ready69 button boundary.
ActionMenuResult open_saved_classic_away_area_menu(const PhaseSessionState&,
    const ShotContent&,const ClassicAwayAreaMenuObservation&);
// D3A6 buttons only. A-confirm owns043D/0442 and stops at preparation71;
// a separate A at the completed cursor exits to72. No AI is selected here.
ActionMenuResult poll_saved_classic_away_area_menu(const PhaseSessionState&,
    std::uint8_t pressed,const ShotContent&);
// Empty-catalog D424 registration: writes606[cursor]=0 and advances61E,
// without inventing a43E store or loader/debit. Nonempty catalogs remain a
// bounded pending71 chooser operation, with atomic rejection by this helper.
ActionMenuResult register_saved_classic_away_area_choice(const PhaseSessionState&,
    const ShotContent&);
}
