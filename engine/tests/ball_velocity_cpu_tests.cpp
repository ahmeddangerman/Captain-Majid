#include "captain/ball_velocity_cpu.hpp"

#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        captain::BallVelocityContent content{};
        content.quarter_wave.fill(0x1234);
        captain::BallVelocityCpuInput input{};
        input.stack_pointer = 0xfd;
        input.caller_return = 0x01ff;
        const auto positive = captain::calculate_ball_velocity_cpu(input, content);
        check(positive.index_x == 0x34 && positive.index_y == 0x12 && positive.accumulator == 0x34,
              "Positive displacement and accumulator");
        check(positive.status == 0x32 && positive.status_stack_value == 0x32,
              "Saved and restored zero/carry flags");
        check(positive.status_stack_offset == 0xfd && positive.stack_pointer == 0xff && positive.next_pc == 0x0200,
              "Saved status and caller return");
        check(positive.cycles == 37, "Positive instruction cycles");

        input.direction = 128;
        const auto negative = captain::calculate_ball_velocity_cpu(input, content);
        check(negative.index_x == 0xcc && negative.index_y == 0xed && negative.accumulator == 0xed,
              "Negative displacement and accumulator");
        check(negative.status == 0xb1 && negative.status_stack_value == 0x33 && negative.cycles == 53,
              "Negative flags and instruction cycles");

        input.axis = captain::BallVelocityAxis::horizontal;
        input.direction = 192; input.stack_pointer = 0; input.caller_return = 0xffff;
        const auto horizontal = captain::calculate_ball_velocity_cpu(input, content);
        check(horizontal.index_x == 0x34 && horizontal.index_y == 0x12 && horizontal.cycles == 41,
              "Horizontal direction must wrap before the shared projection");
        check(horizontal.stack_pointer == 2 && horizontal.status_stack_offset == 0 && horizontal.next_pc == 0,
              "Stack pointer and caller return wrap");

        content.quarter_wave.fill(0x1200);
        input.direction = 64; input.status = 0x08;
        const auto carry_into_high = captain::calculate_ball_velocity_cpu(input, content);
        check(carry_into_high.index_x == 0 && carry_into_high.index_y == 0xee && carry_into_high.accumulator == 0xed,
              "Negative displacement carries into the high byte");
        check(carry_into_high.status == 0xf9 && carry_into_high.status_stack_value == 0x7b && carry_into_high.cycles == 58,
              "Overflow and decimal flags survive horizontal adjustment");

        input.axis = static_cast<captain::BallVelocityAxis>(2);
        bool invalid_rejected = false;
        try { (void)captain::calculate_ball_velocity_cpu(input, content); }
        catch (const std::invalid_argument&) { invalid_rejected = true; }
        check(invalid_rejected, "Invalid axis must be rejected");
        std::cout << "Ball velocity CPU boundary checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
