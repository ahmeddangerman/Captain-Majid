#pragma once
#include <array>
#include <cstdint>

namespace captain {
// One home-ID order is reused, reversed and offset, for the away kickers.
// This is distinct from the older provisional pair of five-player orders.
struct ClassicPenaltyKickerOrder {
    std::array<std::uint8_t,10> ids{};
};
void validate_classic_penalty_kicker_order(const ClassicPenaltyKickerOrder& order);
// Completed96CC menu output: retain the five unique selections in order,
// then append the other home outfield IDs in ascending order.
ClassicPenaltyKickerOrder complete_classic_penalty_kicker_order(
    const std::array<std::uint8_t,5>& selected);
// 9611 derives physical617 from the physical616 byte, before modulo reduction.
std::uint8_t classic_penalty_pair_index(std::uint8_t counter616) noexcept;
// Actual9623..964A helper result441. Current side must be0 or11. The helper
// accepts the raw617 byte; the owning9611 caller only produces values0..127.
std::uint8_t select_classic_penalty_order_kicker(const ClassicPenaltyKickerOrder& order,
    std::uint8_t round617,std::uint8_t current_side);
// Lower95F5 BIT/BPL behavior: the positive branch preserves incoming A.
// Establish the caller's incoming A before treating this byte as a valid side;
// this helper does not infer an unobserved home-side zero.
std::uint8_t classic_penalty_order_first_side(std::uint8_t random_e2,
    std::uint8_t incoming_accumulator) noexcept;
}
