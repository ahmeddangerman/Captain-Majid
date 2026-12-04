#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace captain {
// Operation stages inside the existing PK endpoint, not gameplay route phases.
enum class ClassicOriginalPenaltyStage : std::uint8_t {
    order_entry,order_menu,order_returned,opening_sample,
    opening_presentation,select_kicker,sudden_death_presentation,
    kicker_presentation,action_menu,actions_selected,
    result_presentation,credit_result,decide_round,
    merge_score,final_presentation,complete
};
struct ClassicOriginalPenaltyContext {
    ClassicOriginalPenaltyStage stage=ClassicOriginalPenaltyStage::order_entry;
    // Physical order bytes. Unknown inactive slots make no zero-RAM claim.
    std::array<std::uint8_t,10> order431{};
    std::uint16_t order_known_mask=0;
    // Physical430 can become0 during a HOME mini-game while all ten order
    // bytes remain valid. It is not a permanent logical order length.
    std::optional<std::uint8_t> count430{};
    std::optional<std::uint8_t> cursor624{};
    std::array<std::uint8_t,2> goals610{};
    //95FF owns this first-side byte; it is distinct from current possession.
    std::optional<std::uint8_t> first_side619{};
    // Existing062B is read by9533; absence is not an observed zero.
    std::optional<std::uint8_t> retained_distance62b{};
    // Immutable logical baseline, not a second current28/29 owner.
    std::array<std::uint8_t,2> regulation_goals{};
};
}
