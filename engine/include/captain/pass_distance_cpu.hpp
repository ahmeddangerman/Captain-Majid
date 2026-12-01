#pragma once

#include "captain/pass_distance.hpp"
#include <cstdint>

namespace captain {

// A bounded CPU-call result. Interrupts and per-instruction hardware events
// must still be handled by the caller; this is not an emulator replacement.
struct PassDistanceCpuInput {
    std::uint8_t ball_x = 0, ball_y = 0, target_cell = 0;
    std::uint8_t status = 0, stack_pointer = 0;
    std::uint16_t caller_return = 0, helper_return = 0;
};

struct CpuStackWrite {
    std::uint8_t offset = 0, value = 0;
};

struct PassDistanceCpuResult {
    std::uint8_t accumulator = 0, index_x = 0, index_y = 0;
    std::uint8_t status = 0, stack_pointer = 0;
    std::uint8_t scratch_x_distance = 0, distance = 0;
    std::uint16_t next_pc = 0;
    // Instruction cycles only: asynchronous DMA stalls and interrupts are
    // supplied by the runtime and must not be added here a second time.
    unsigned cycles = 0;
    CpuStackWrite helper_high{}, helper_low{};
};

// Valid for field positions and supported keeper outlets within the supplied
// distance table. Throws before returning effects for unsupported input.
PassDistanceCpuResult calculate_pass_distance_cpu(const PassDistanceCpuInput& input,
                                                 const PassDistanceContent& content);
}
