#include "captain/pass_distance_cpu.hpp"

namespace captain {
namespace {
using Byte = std::uint8_t;
constexpr int carry = 0x01, zero = 0x02, overflow = 0x40, negative = 0x80;

struct CpuArithmetic {
    Byte a = 0, x = 0, y = 0, p = 0;
    unsigned cycles = 0;

    void flag(int bit, bool on) { p = static_cast<Byte>((p & ~bit) | (on ? bit : 0)); }
    void zn(Byte value) { flag(zero, value == 0); flag(negative, (value & negative) != 0); }
    void lda(Byte value) { a = value; zn(a); }
    void ldx(Byte value) { x = value; zn(x); }
    void ldy(Byte value) { y = value; zn(y); }
    void cmp(Byte value) { const Byte result = static_cast<Byte>(a - value); flag(carry, a >= value); zn(result); }
    void sbc(Byte value) {
        const int total = static_cast<int>(a) - value - ((p & carry) ? 0 : 1);
        const Byte result = static_cast<Byte>(total);
        flag(overflow, ((a ^ value) & (a ^ result) & negative) != 0);
        flag(carry, total >= 0); a = result; zn(a);
    }
    void adc(Byte value) {
        const unsigned total = static_cast<unsigned>(a) + value + ((p & carry) ? 1u : 0u);
        const Byte result = static_cast<Byte>(total);
        flag(overflow, ((~(a ^ value)) & (a ^ result) & negative) != 0);
        flag(carry, total > 255); a = result; zn(a);
    }
    void asl() { flag(carry, (a & negative) != 0); a = static_cast<Byte>(a << 1); zn(a); }
    void lsr() { flag(carry, (a & 1) != 0); a = static_cast<Byte>(a >> 1); zn(a); }
    void branch(bool taken) { cycles += 2 + (taken ? 1 : 0); }
};
}

PassDistanceCpuResult calculate_pass_distance_cpu(const PassDistanceCpuInput& input,
                                                 const PassDistanceContent& content) {
    const Byte distance = calculate_keeper_outlet_distance(input.ball_x, input.ball_y, input.target_cell, content);
    CpuArithmetic cpu;
    cpu.p = input.status;
    cpu.lda(input.target_cell); cpu.cycles += 4;
    cpu.cycles += 6; // helper call
    cpu.ldx(0); cpu.cycles += 2;
    for (;;) {
        cpu.cmp(12); cpu.cycles += 2;
        const bool done = !(cpu.p & carry); cpu.branch(done);
        if (done) break;
        cpu.sbc(12); cpu.cycles += 2;
        cpu.ldx(static_cast<Byte>(cpu.x + 1)); cpu.cycles += 2;
        cpu.branch(cpu.x != 0);
    }
    for (int i = 0; i < 3; ++i) { cpu.asl(); cpu.cycles += 2; }
    cpu.adc(84); cpu.cycles += 2; cpu.ldy(cpu.a); cpu.cycles += 2;
    cpu.lda(cpu.x); cpu.cycles += 2;
    for (int i = 0; i < 3; ++i) { cpu.asl(); cpu.cycles += 2; }
    cpu.adc(52); cpu.cycles += 2; cpu.ldx(cpu.a); cpu.cycles += 2;
    cpu.cycles += 6; // helper return

    cpu.lda(cpu.x); cpu.cycles += 2; cpu.flag(carry, true); cpu.cycles += 2;
    cpu.sbc(input.ball_x); cpu.cycles += 4;
    bool nonnegative = (cpu.p & carry) != 0; cpu.branch(nonnegative);
    if (!nonnegative) { cpu.lda(static_cast<Byte>(cpu.a ^ 0xff)); cpu.cycles += 2; cpu.adc(1); cpu.cycles += 2; }
    const Byte scratch = cpu.a; cpu.cycles += 3;

    cpu.lda(cpu.y); cpu.cycles += 2; cpu.flag(carry, true); cpu.cycles += 2;
    cpu.sbc(input.ball_y); cpu.cycles += 4;
    nonnegative = (cpu.p & carry) != 0; cpu.branch(nonnegative);
    if (!nonnegative) { cpu.lda(static_cast<Byte>(cpu.a ^ 0xff)); cpu.cycles += 2; cpu.adc(1); cpu.cycles += 2; }
    cpu.ldy(cpu.a); cpu.cycles += 2; cpu.flag(carry, true); cpu.cycles += 2;
    cpu.sbc(scratch); cpu.cycles += 3;
    nonnegative = (cpu.p & carry) != 0; cpu.branch(nonnegative);
    if (!nonnegative) { cpu.ldy(scratch); cpu.cycles += 3; }
    cpu.lda(cpu.y); cpu.cycles += 2;
    for (int i = 0; i < 3; ++i) { cpu.lsr(); cpu.cycles += 2; }
    cpu.ldx(cpu.a); cpu.cycles += 2;
    cpu.lda(distance); cpu.cycles += 4; // indexed table load
    cpu.cycles += 4; // distance write
    cpu.cycles += 6; // caller return

    PassDistanceCpuResult result;
    result.accumulator = cpu.a; result.index_x = cpu.x; result.index_y = cpu.y;
    result.status = cpu.p; result.stack_pointer = static_cast<Byte>(input.stack_pointer + 2);
    result.scratch_x_distance = scratch; result.distance = distance;
    result.next_pc = static_cast<std::uint16_t>(input.caller_return + 1);
    result.cycles = cpu.cycles;
    result.helper_high = {input.stack_pointer, static_cast<Byte>(input.helper_return >> 8)};
    result.helper_low = {static_cast<Byte>(input.stack_pointer - 1), static_cast<Byte>(input.helper_return)};
    return result;
}
}
