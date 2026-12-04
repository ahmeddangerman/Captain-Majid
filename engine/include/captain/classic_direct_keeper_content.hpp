#pragma once
#include "captain/field_comparison_content.hpp"
#include <array>
#include <cstdint>
#include <istream>
#include <optional>

namespace captain {
struct ClassicDirectKeeperFlowContent {
    std::array<std::uint8_t,2> human_keeper_menu_headers{};
    std::array<FieldComparisonSelection,2> dribble_comparisons{};
    // Z appends four opaque human-GK directions and three result thresholds.
    // Both are absent for Y and must be jointly present for an extended flow.
    std::optional<std::array<std::uint8_t,4>> human_keeper_directions{};
    std::optional<std::array<std::uint8_t,3>> dribble_result_thresholds{};
};
// The two rows own indices4/5, nonzero ranges and identical threshold arrays.
// Thresholds use classify_score's nonincreasing/final-zero contract. Header
// and offset bytes are opaque; this provider does not interpret display IDs.
void validate_classic_direct_keeper_flow_content(const ClassicDirectKeeperFlowContent&);
// Exactly8 suffix bytes: two header IDs, then range/offset/eligible for each
// row. Eligibility is encoded as0/1; row indices4/5 are implicit. The caller's
// existing four thresholds are copied unchanged, not added to the suffix.
// extended=true selects exactly15 bytes, adding directions then result cuts;
// false retains the exact8-byte Y contract. Result cuts descend and end in0.
ClassicDirectKeeperFlowContent read_classic_direct_keeper_flow_content(
    std::istream&,const std::array<std::uint8_t,4>& owning_thresholds,bool extended=false);
}
