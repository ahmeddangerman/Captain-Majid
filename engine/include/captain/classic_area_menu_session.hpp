#pragma once
namespace captain {
struct PhaseSessionState;
struct ShotContent;
struct FieldEncounterPresentation;
struct ActionMenuResult;
bool is_saved_classic_area_menu(const PhaseSessionState&) noexcept;
void validate_saved_classic_area_menu(const PhaseSessionState&);
ActionMenuResult open_saved_classic_home_area_menu(const PhaseSessionState&,
    const ShotContent&,const FieldEncounterPresentation&);
}
