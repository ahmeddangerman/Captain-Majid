#pragma once
#include "captain/special_move_content.hpp"

namespace captain {
enum class SpecialMoveNamespace : std::uint8_t { field_attack, field_defense, keeper };
struct SpecialMoveSelectionInput {
    SpecialMoveNamespace name_space{SpecialMoveNamespace::field_attack};
    std::uint8_t action{}, raw_type{}, ball_variant{}, mode446{}, route621{}, story2b{}, flags448{}, flags449{};
    // Absolute home roster slots1..10, independently of the acting side.
    std::array<std::uint8_t,10> home_types{};
};
// Raw special entries only; ordinary selection is not inserted here.
std::vector<std::uint8_t> select_special_move_options(const SpecialMoveSelectionInput&, const SpecialMoveContent&);
struct SpecialMoveChoice { std::uint8_t action{}, raw_subtype{}; };
// Human keeper-menu eligibility is distinct from the scalar catalog helper.
std::optional<SpecialMoveChoice> home_keeper_special_choice(std::uint8_t raw_type, const SpecialMoveContent&);

struct RawSpecialMoveChooserState {
    std::vector<std::uint8_t> special_options{};
    std::uint8_t cursor{};
    // Actual D77A return: ordinary0, a selected raw subtype, or cancel128.
    std::optional<std::uint8_t> result{};
};
// Isolated D77A cursor/return contract. No affordability, debit or D792 normalization.
RawSpecialMoveChooserState start_raw_special_move_chooser(std::vector<std::uint8_t> special_options);
RawSpecialMoveChooserState poll_raw_special_move_chooser(const RawSpecialMoveChooserState&, std::uint8_t pressed);
}
