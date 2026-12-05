#pragma once
#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <vector>

namespace captain {
enum class SpecialMoveFirstSlotKind : std::uint8_t { empty, field_shot_list, keeper_scalar };
enum class SpecialMovePredicateKind : std::uint8_t {
    always, mode_equal, home_type, home_pair, flag449_home_type, route_story_or_flag448
};
struct SpecialMoveRuleContent {
    std::uint8_t subtype{};
    std::optional<std::uint8_t> variant{};
    SpecialMovePredicateKind predicate{SpecialMovePredicateKind::always};
    // Absent means wildcard, including bypass of the home-pair anchor.
    std::optional<std::uint8_t> home_type{};
};
struct SpecialMoveTypeContent {
    SpecialMoveFirstSlotKind first_slot_kind{SpecialMoveFirstSlotKind::empty};
    std::uint8_t keeper_subtype{};
    std::array<std::vector<SpecialMoveRuleContent>,7> slots{};
};
struct SpecialMovePredicateOperands {
    std::uint8_t mode_equal_value{}, pair_home_type{}, flag449_mask{};
    std::uint8_t excluded_route{}, minimum_story{}, flag448_mask{};
};
struct SpecialMoveDispatchContent {
    std::array<std::uint8_t,4> attack_slots{};
    std::array<std::uint8_t,3> field_defense_slots{};
    std::uint8_t non_ground_allowed_slots_mask{}, scalar_keeper_action{};
};
struct SpecialMoveHomeKeeperContent {
    std::uint8_t action{}, raw_subtype{};
    std::array<std::uint8_t,118> eligible{};
};
struct SpecialMoveContent {
    SpecialMovePredicateOperands predicates{};
    SpecialMoveDispatchContent dispatch{};
    std::array<SpecialMoveTypeContent,118> types{};
    SpecialMoveHomeKeeperContent home_keeper{};
};
void validate_special_move_content(const SpecialMoveContent& content);
// Reads exactly one r suffix; the owning pack reader checks trailing data.
// All counts/operands are bytes; optional variant/home use 255 on the wire.
void read_special_move_content(std::istream& input, SpecialMoveContent& content);
SpecialMoveContent read_special_move_content(std::istream& input);
}
