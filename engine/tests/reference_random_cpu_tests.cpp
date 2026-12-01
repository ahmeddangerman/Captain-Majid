#include "captain/reference_random_cpu.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
}
int main() {
    try {
        captain::ReferenceRandomCpuInput input{};
        input.state = {0, 0, 73}; input.index_y = 0x42; input.stack_pointer = 0xfd; input.caller_return = 0x01ff;
        const auto first = captain::advance_reference_random_cpu(input);
        check(first.state.index == 1 && first.state.first == 255 && first.state.second == 255,
              "Zero inputs must follow the shared random rule");
        check(first.accumulator == 255 && first.index_x == 0 && first.index_y == 0x42 && first.status == 0,
              "Zero-input CPU registers and status");
        check(first.first_rotation == 0 && first.second_rotation == 0 && first.cycles == 58,
              "Intermediate rotations and instruction cycles");
        check(first.stack_pointer == 0xff && first.next_pc == 0x0200, "Caller return");

        input.state = {255, 255, 73}; input.player_byte = 255; input.sound_byte = 255; input.tail_byte = 255;
        input.status = 1; input.index_y = 0xab; input.stack_pointer = 0; input.caller_return = 0xffff;
        const auto wrapped = captain::advance_reference_random_cpu(input);
        check(wrapped.state.index == 0 && wrapped.state.first == 0 && wrapped.state.second == 0,
              "Random state and index must wrap");
        check(wrapped.accumulator == 0 && wrapped.index_x == 255 && wrapped.index_y == 0xab && wrapped.status == 3,
              "Wrapped CPU registers and status");
        check(wrapped.first_rotation == 255 && wrapped.second_rotation == 255 && wrapped.cycles == 59,
              "Page crossing and rotations");
        check(wrapped.stack_pointer == 2 && wrapped.next_pc == 0, "Stack and return wrap");
        std::cout << "Reference random CPU boundary checks passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
