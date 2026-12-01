#pragma once

#include "captain/ball_velocity.hpp"
#include <cstdint>

namespace captain {

enum class BallVelocityAxis { horizontal, vertical };

// Results of one bounded original-style CPU call. This does not schedule
// interrupts, DMA, audio, display or any other hardware events.
struct BallVelocityCpuInput {
    BallVelocityAxis axis = BallVelocityAxis::vertical;
    std::uint8_t direction = 0, status = 0, stack_pointer = 0;
    std::uint16_t caller_return = 0;
};

struct BallVelocityCpuResult {
    std::uint8_t accumulator = 0, index_x = 0, index_y = 0, status = 0;
    std::uint8_t stack_pointer = 0, status_stack_offset = 0, status_stack_value = 0;
    std::uint16_t next_pc = 0;
    unsigned cycles = 0;
};

BallVelocityCpuResult calculate_ball_velocity_cpu(const BallVelocityCpuInput& input,
                                                  const BallVelocityContent& content);
}
