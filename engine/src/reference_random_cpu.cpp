#include "captain/reference_random_cpu.hpp"

namespace captain {
ReferenceRandomCpuResult advance_reference_random_cpu(const ReferenceRandomCpuInput& input) {
    const bool carry_in = (input.status & 1) != 0;
    const auto shared = advance_reference_random(input.state,
        {input.player_byte, input.sound_byte, input.tail_byte, carry_in});
    const unsigned sum = unsigned(input.player_byte) + input.sound_byte + unsigned(carry_in);
    const auto first_rotation = static_cast<std::uint8_t>((unsigned(input.state.first) << 1) | (sum > 255));
    const auto second_rotation = static_cast<std::uint8_t>((unsigned(first_rotation) << 1) | (input.state.first >> 7));
    const unsigned mixed = ((sum & 255u) ^ 255u) + second_rotation + ((input.state.first >> 6) & 1u);
    const int difference = int(shared.state.first) - input.tail_byte - (mixed > 255 ? 0 : 1);
    const auto addend = static_cast<std::uint8_t>(difference);
    const bool overflow = ((~(addend ^ input.state.index)) & (addend ^ shared.state.second) & 0x80) != 0;

    ReferenceRandomCpuResult result;
    result.state = shared.state;
    result.accumulator = shared.state.second;
    result.index_x = input.state.index;
    result.index_y = input.index_y;
    result.status = static_cast<std::uint8_t>((input.status & ~0xc3u) |
        (shared.carry ? 1u : 0u) | (shared.state.index == 0 ? 2u : 0u) |
        (overflow ? 0x40u : 0u) | (shared.state.index & 0x80u));
    result.stack_pointer = static_cast<std::uint8_t>(input.stack_pointer + 2);
    result.next_pc = static_cast<std::uint16_t>(input.caller_return + 1);
    result.first_rotation = first_rotation;
    result.second_rotation = second_rotation;
    result.cycles = 58 + (input.state.index >= 128 ? 1u : 0u);
    return result;
}
}
