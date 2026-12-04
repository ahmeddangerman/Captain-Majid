#pragma once
#include "captain/defender_contact.hpp"
#include <vector>
#include <optional>
namespace captain {
struct FieldComparisonContent {
    std::array<std::uint8_t,5> attack_groups, defense_groups;
    std::vector<std::uint8_t> eligibility;
    std::vector<std::array<std::uint8_t,2>> variation;
    std::array<std::uint8_t,4> thresholds;
};
struct AreaComparisonContent {
    std::array<std::uint8_t,7> attack_groups;
    std::array<std::uint8_t,5> defense_groups;
    std::array<std::array<std::uint8_t,2>,10> variation;
    std::array<std::uint8_t,4> thresholds;
};
struct FieldComparisonSelection {
    std::uint8_t table_index, range, offset;
    bool eligible;
    std::array<std::uint8_t,4> thresholds;
};
// Ordinary field caller80C2 uses direct action pairs, independently of the
// grouped area caller834C. Defense3 entries are retained data, never executable.
struct FieldEncounterComparisonContent {
    std::array<std::array<std::uint8_t,2>,16> variation{};
    std::array<std::uint8_t,16> eligibility{};
    std::array<std::array<std::uint8_t,4>,3> thresholds{};
};
struct FieldEncounterFlowContent {
    std::array<std::uint8_t,4> attack_scripts{}, empty_elapsed{};
};
FieldComparisonSelection select_field_encounter_comparison(std::uint8_t attack_action,
    std::uint8_t defense_action, const FieldEncounterComparisonContent&);
DefenderContactInput configure_field_encounter_comparison(DefenderContactInput,
    std::uint8_t attack_action, std::uint8_t defense_action, std::uint8_t defender_id,
    const FieldEncounterComparisonContent&);
FieldComparisonSelection select_area_comparison(std::uint8_t attack_action,
    std::uint8_t defense_action, const AreaComparisonContent&,
    const std::vector<std::uint8_t>& eligibility);
FieldComparisonSelection select_field_comparison(std::uint8_t attack_action,
    std::uint8_t defense_action, std::uint8_t defender_id,
    const FieldComparisonContent& content,std::optional<std::uint8_t> owning_attack_group={});
DefenderContactInput configure_field_comparison(DefenderContactInput input,
    std::uint8_t attack_action, std::uint8_t defense_action,
    std::uint8_t defender_id, const FieldComparisonContent& content,std::optional<std::uint8_t> owning_attack_group={});
}
