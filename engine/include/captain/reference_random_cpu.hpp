#pragma once

#include "captain/reference_random.hpp"
#include <cstdint>

namespace captain {
// This boundary omits interrupt and hardware scheduling; the caller must not
// treat the returned instruction cycles as a complete emulated frame.
struct ReferenceRandomCpuInput {
    ReferenceRandomState state{};
    std::uint8_t player_byte = 0, sound_byte = 0, tail_byte = 0;
    std::uint8_t status = 0, index_y = 0, stack_pointer = 0;
    std::uint16_t caller_return = 0;
};
struct ReferenceRandomCpuResult {
    ReferenceRandomState state{};
    std::uint8_t accumulator = 0, index_x = 0, index_y = 0, status = 0, stack_pointer = 0;
    std::uint8_t first_rotation = 0, second_rotation = 0;
    std::uint16_t next_pc = 0;
    unsigned cycles = 0;
};
ReferenceRandomCpuResult advance_reference_random_cpu(const ReferenceRandomCpuInput& input);
}
