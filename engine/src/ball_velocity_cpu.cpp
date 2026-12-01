#include "captain/ball_velocity_cpu.hpp"
#include <stdexcept>

namespace captain {
namespace {
constexpr unsigned carry = 0x01, zero = 0x02, overflow = 0x40, negative = 0x80;

void set_flag(std::uint8_t& status, unsigned flag, bool value) {
    status = static_cast<std::uint8_t>((status & ~flag) | (value ? flag : 0));
}

void set_zn(std::uint8_t& status, std::uint8_t value) {
    set_flag(status, zero, value == 0);
    set_flag(status, negative, (value & 0x80) != 0);
}
}

BallVelocityCpuResult calculate_ball_velocity_cpu(const BallVelocityCpuInput& input,
                                                  const BallVelocityContent& content) {
    if (input.axis != BallVelocityAxis::horizontal && input.axis != BallVelocityAxis::vertical)
        throw std::invalid_argument("Invalid ball velocity axis");

    BallVelocityCpuResult result;
    std::uint8_t status = input.status;
    std::uint8_t angle = input.direction;
    if (input.axis == BallVelocityAxis::horizontal) {
        const auto sum = static_cast<std::uint8_t>(unsigned(angle) + 64u);
        set_flag(status, overflow, ((~(angle ^ 64u)) & (angle ^ sum) & 0x80u) != 0);
        angle = sum;
        result.cycles += 4;
    }

    const auto shifted = static_cast<std::uint8_t>(unsigned(angle) << 1);
    set_flag(status, carry, (angle & 0x80) != 0);
    set_zn(status, shifted);
    result.status_stack_offset = input.stack_pointer;
    result.status_stack_value = static_cast<std::uint8_t>(status | 0x30);
    status = result.status_stack_value;

    // The shared game rule supplies the value; this boundary additionally
    // describes the instruction-visible flags, stack write and timing.
    const auto velocity = calculate_ball_velocity(input.direction, content);
    const std::uint16_t value = input.axis == BallVelocityAxis::horizontal ? velocity.x : velocity.y;
    result.index_x = static_cast<std::uint8_t>(value);
    result.index_y = static_cast<std::uint8_t>(value >> 8);
    result.cycles += 35;
    if ((shifted & 0x80) == 0) ++result.cycles;
    else result.cycles += 2;

    if ((angle & 0x80) == 0) {
        ++result.cycles;
        result.accumulator = result.index_x;
    } else {
        const auto magnitude_high = static_cast<std::uint8_t>((0u - unsigned(value)) >> 8);
        result.accumulator = static_cast<std::uint8_t>(magnitude_high ^ 0xff);
        result.cycles += 16;
        if (result.index_x != 0) {
            ++result.cycles;
            set_zn(status, result.index_x);
        } else {
            result.cycles += 2;
            set_zn(status, result.index_y);
        }
    }
    result.status = status;
    result.stack_pointer = static_cast<std::uint8_t>(input.stack_pointer + 2);
    result.next_pc = static_cast<std::uint16_t>(input.caller_return + 1);
    return result;
}
}
