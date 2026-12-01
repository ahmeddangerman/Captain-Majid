#include "captain/pass_distance_cpu.hpp"

#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        captain::PassDistanceContent table{};
        for (std::size_t i = 0; i < table.values.size(); ++i)
            table.values[i] = static_cast<std::uint8_t>(i);
        captain::PassDistanceCpuInput input{};
        input.ball_x = 48; input.ball_y = 80; input.target_cell = 0;
        input.status = 0x3c; input.stack_pointer = 0;
        input.caller_return = 0xffff; input.helper_return = 0x1234;
        const auto result = captain::calculate_pass_distance_cpu(input, table);
        check(result.distance == captain::calculate_pass_distance(48, 80, 0, table), "Distance differs from shared rules");
        check(result.accumulator == result.distance, "Accumulator must contain the result");
        check(result.stack_pointer == 2 && result.next_pc == 0, "Caller return must wrap correctly");
        check(result.helper_high.offset == 0 && result.helper_high.value == 0x12, "Helper high-byte stack write");
        check(result.helper_low.offset == 255 && result.helper_low.value == 0x34, "Helper low-byte stack write wraps");
        check((result.status & 0x3c) == (input.status & 0x3c), "Unrelated status flags must be preserved");
        check(result.cycles > 0, "Cycle count must be present");

        auto binary = input; binary.status &= static_cast<std::uint8_t>(~0x08);
        const auto binary_result = captain::calculate_pass_distance_cpu(binary, table);
        check(binary_result.distance == result.distance && binary_result.cycles == result.cycles,
              "Decimal flag must not change the calculation");
        check((binary_result.status ^ result.status) == 0x08, "Decimal flag must be preserved");

        auto keeper = input; keeper.ball_x = 4; keeper.ball_y = 124; keeper.target_cell = 40;
        const auto keeper_result = captain::calculate_pass_distance_cpu(keeper, table);
        check(keeper_result.distance == captain::calculate_keeper_outlet_distance(4, 124, 40, table),
              "Supported keeper outlet must use the shared distance calculation");
        auto far_keeper = keeper; far_keeper.ball_x = 0; far_keeper.target_cell = 239;
        bool rejected_far_outlet = false;
        try { (void)captain::calculate_pass_distance_cpu(far_keeper, table); }
        catch (const std::invalid_argument&) { rejected_far_outlet = true; }
        check(rejected_far_outlet, "Out-of-table keeper outlet must be rejected");

        auto invalid = input; invalid.target_cell = 240;
        try { (void)captain::calculate_pass_distance_cpu(invalid, table); }
        catch (const std::invalid_argument&) { std::cout << "CPU boundary checks passed\n"; return 0; }
        throw std::runtime_error("Invalid target accepted");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
