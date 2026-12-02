#pragma once

#include "captain/field_defender_preparation.hpp"
#include "captain/special_move_selection.hpp"

namespace captain {
enum class SpecialMoveMenuStage : std::uint8_t {
    choosing, raw_returned, inspected, denied, canceled, normalized, story_pending, story_prepared
};

struct SpecialMoveMenuInspection {
    std::uint16_t raw_cost{};
    // Decoded row metadata. D717 writes effect444/flags443; D746 writes
    // effect445 and cost only, preserving attack effect444/flags443.
    std::uint8_t effect{}, flags{};
    bool affordable{};
};

// A retained field-attack/field-defense D77A selection and its caller
// operations. Keeper menus do not call these affordability loaders. This
// value owns no energy debit, clock or eligibility re-evaluation.
struct SpecialMoveMenuState {
    std::uint8_t actor_slot{};
    SpecialMoveNamespace name_space{SpecialMoveNamespace::field_attack};
    std::uint8_t action{};
    RawSpecialMoveChooserState chooser{};
    SpecialMoveMenuStage stage{SpecialMoveMenuStage::choosing};
    std::optional<std::uint8_t> selected_raw_subtype{};
    std::optional<SpecialMoveMenuInspection> inspection{};
    std::optional<std::uint8_t> normalized_subtype{};
    // An empty attack catalog bypasses D77A and goes straight to raw row0.
    bool uses_chooser=true;
};

void validate_special_move_menu_state(const SpecialMoveMenuState&);
SpecialMoveMenuState begin_special_move_menu(std::uint8_t actor_slot,
    const SpecialMoveSelectionInput&, const SpecialMoveContent&);
SpecialMoveMenuState begin_ordinary_move_inspection(std::uint8_t actor_slot,std::uint8_t action);
SpecialMoveMenuState poll_special_move_menu(const SpecialMoveMenuState&, std::uint8_t pressed);

// The actual action table is resolved by the caller. Inspect the unadjusted
// selected row, using current stamina. Never debit or apply a type surcharge.
SpecialMoveMenuState inspect_special_move_menu(const SpecialMoveMenuState&,
    std::uint16_t current_stamina, const std::vector<FieldDefenseMove>& action_moves);

// D792 only: an ordinary field shot's selected0..2 becomes current variant.
// Special raw selections are retained. This stops before the17/18 branches.
SpecialMoveMenuState normalize_special_move_attack(const SpecialMoveMenuState&,
    std::uint8_t current_ball_variant);
}
