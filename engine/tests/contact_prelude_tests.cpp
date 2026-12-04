#include "captain/contact_prelude.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
template <class F>
void rejects(F fn) {
    bool rejected = false;
    try {
        (void)fn();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "Invalid contact prelude call was accepted");
}
ContactPreludeContent rom_content() {
    ContactPreludeContent c{};
    c.field_elapsed = {2, 1, 1, 1, 2, 1, 1, 0, 1, 0, 0, 0, 0, 0};
    c.keeper_elapsed = {0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0};
    c.defender_status = {6, 6, 6, 6, 6, 0, 0};
    return c;
}
constexpr std::array<std::uint8_t, 6> kRomEmptyElapsed{1, 0, 0, 1, 2, 0};

ContactPreludeState make_state(std::uint8_t side, std::uint8_t owner) {
    ContactPreludeState s{};
    s.field.side = side;
    s.field.ball_owner = owner;
    s.field.elapsed = 1;
    s.field.random_first = 128;
    for (unsigned i = 0; i < s.field.motion.size(); ++i)
        s.field.motion[i].status = static_cast<std::uint8_t>(90u + i);
    s.field.keepers[0] = {0, 4, 79, 0};
    s.field.keepers[1] = {0, 4, 79, 0};
    s.shared_recovery_flags = 128;
    s.shared_recovery_timer = 20;
    s.clock.remaining = 130;
    return s;
}

void rom_keeper_overflow_actions_7_to_9() {
    const auto c = rom_content();
    const std::array<std::uint8_t, 3> expected_elapsed{6, 6, 0};
    for (const auto& [side, owner, keeper_id] :
         std::array<std::array<std::uint8_t, 3>, 2>{{{0, 6, 11}, {11, 19, 0}}}) {
        for (unsigned idx = 0; idx < 3; ++idx) {
            const auto action = static_cast<std::uint8_t>(7u + idx);
            const auto base = make_state(side, owner);
            const auto r_opt = apply_contact_prelude({base, keeper_id, action, true}, c);
            const auto r_with = apply_contact_prelude({base, keeper_id, action, true}, c, kRomEmptyElapsed);
            const auto exp = expected_elapsed[idx];
            require(r_opt.elapsed_step == exp && r_with.elapsed_step == exp,
                    "Keeper overflow action read wrong elapsed step");
            require(r_opt.state.field.elapsed == static_cast<std::uint8_t>(1u + exp) &&
                    r_opt.state.clock.remaining == static_cast<std::uint16_t>(130u - exp) &&
                    r_opt.clock.request_clock_display == (exp != 0),
                    "Keeper overflow action applied wrong clock/elapsed update");
            for (unsigned m = 0; m < base.field.motion.size(); ++m)
                require(r_opt.state.field.motion[m].status == base.field.motion[m].status,
                        "Keeper overflow action mutated field slot10 status");
            if (exp == 6)
                require(r_opt.state.field.keepers[keeper_id == 0 ? 0 : 1].penalty == 54 &&
                        r_opt.state.field.keepers[keeper_id == 0 ? 0 : 1].penalty_duration == 1 &&
                        r_opt.state.shared_recovery_timer == 14,
                        "Keeper 6-tick overflow failed to decay keeper recovery");
            else
                require(r_opt.state.field.keepers[0].penalty == 79 &&
                        r_opt.state.field.keepers[1].penalty == 79 &&
                        r_opt.state.shared_recovery_timer == 20,
                        "Keeper action9 (0 ticks) mutated recovery");
        }
    }
    auto edge_added = make_state(0, 6);
    edge_added.clock.remaining = 6;
    const auto added = apply_contact_prelude({edge_added, 11, 7, true}, c);
    require(added.clock.continuation == ClockContinuation::added_time_presentation &&
            added.state.clock.remaining == 0 && added.state.clock.extra_time == 12,
            "Keeper action7 6-tick crossing failed to enter added time");
    auto edge_end = make_state(0, 6);
    edge_end.clock.remaining = 0;
    edge_end.clock.extra_time = 3;
    const auto ended = apply_contact_prelude({edge_end, 11, 8, true}, c);
    require(ended.clock.continuation == ClockContinuation::period_end &&
            ended.state.field.elapsed == 7,
            "Keeper action8 6-tick overflow failed to reach period_end");
}

void rom_field_overflow_actions_7_to_9() {
    const auto c = rom_content();
    const std::array<std::uint8_t, 3> expected_status{1, 0, 0};
    for (const auto& [side, owner, defender_id] :
         std::array<std::array<std::uint8_t, 3>, 3>{{{0, 6, 12}, {11, 19, 1}, {0, 9, 21}}}) {
        const auto target_slot = field_motion_index(defender_id);
        for (unsigned idx = 0; idx < 3; ++idx) {
            const auto action = static_cast<std::uint8_t>(7u + idx);
            const auto base = make_state(side, owner);
            const auto r = apply_contact_prelude({base, defender_id, action, true}, c, kRomEmptyElapsed);
            require(r.elapsed_step == 0 && r.state.field.elapsed == 1 &&
                    r.state.clock.remaining == 130 && !r.clock.request_clock_display &&
                    r.state.shared_recovery_timer == 20,
                    "Field overflow action on ROM tables failed to deliver 0 ticks");
            require(r.state.field.motion[target_slot].status == expected_status[idx],
                    "Field overflow action wrote wrong empty_elapsed status byte");
            for (unsigned m = 0; m < base.field.motion.size(); ++m) {
                if (m == target_slot) continue;
                require(r.state.field.motion[m].status == base.field.motion[m].status,
                        "Field overflow action wrote an unrelated player's slot10 status");
            }
        }
    }
}

void distinct_table_offsets_and_ordinary_two_arg_compatibility() {
    ContactPreludeContent c{};
    for (unsigned i = 0; i < c.field_elapsed.size(); ++i)
        c.field_elapsed[i] = static_cast<std::uint8_t>(50u + i);
    for (unsigned i = 0; i < c.keeper_elapsed.size(); ++i)
        c.keeper_elapsed[i] = static_cast<std::uint8_t>(1u + i);
    c.defender_status = {11, 22, 33, 44, 55, 66, 77};
    const std::array<std::uint8_t, 6> empty{101, 102, 103, 104, 105, 106};

    const auto k7 = apply_contact_prelude({make_state(0, 6), 11, 7, true}, c);
    const auto k8 = apply_contact_prelude({make_state(0, 6), 11, 8, true}, c);
    const auto k9 = apply_contact_prelude({make_state(0, 6), 11, 9, true}, c);
    require(k7.elapsed_step == 22 && k8.elapsed_step == 44 && k9.elapsed_step == 66,
            "Keeper overflow offset calculation (2*d + 1 - 14) did not index defender_status[1,3,5]");

    const auto f7 = apply_contact_prelude({make_state(0, 6), 12, 7, true}, c, empty);
    const auto f8 = apply_contact_prelude({make_state(0, 6), 12, 8, true}, c, empty);
    const auto f9 = apply_contact_prelude({make_state(0, 6), 12, 9, true}, c, empty);
    const auto slot12 = field_motion_index(12);
    require(f7.elapsed_step == 2 && f7.state.field.motion[slot12].status == 101 &&
            f8.elapsed_step == 4 && f8.state.field.motion[slot12].status == 102 &&
            f9.elapsed_step == 6 && f9.state.field.motion[slot12].status == 103,
            "Field overflow offset calculation did not index keeper_elapsed[1,3,5] and empty_elapsed[0,1,2]");

    const auto ord_def = apply_contact_prelude({make_state(0, 6), 12, 2, true}, c);
    require(ord_def.elapsed_step == c.field_elapsed[5] &&
            ord_def.state.field.motion[slot12].status == 33,
            "Ordinary 2-arg affect_defender==true behavior changed");
    const auto ord_atk = apply_contact_prelude({make_state(0, 6), 12, 2, false}, c);
    require(ord_atk.elapsed_step == c.field_elapsed[4] &&
            ord_atk.state.field.motion[field_motion_index(6)].status == 5 &&
            ord_atk.state.field.motion[slot12].status == make_state(0, 6).field.motion[slot12].status,
            "Ordinary 2-arg affect_defender==false behavior changed");
}

void invalid_overflow_and_boundary_inputs_reject() {
    const auto c = rom_content();
    const auto s = make_state(0, 6);
    rejects([&] { return apply_contact_prelude({s, 11, 10, true}, c, kRomEmptyElapsed); });
    rejects([&] { return apply_contact_prelude({s, 12, 10, true}, c, kRomEmptyElapsed); });
    rejects([&] { return apply_contact_prelude({s, 12, 255, true}, c, kRomEmptyElapsed); });
    for (const std::uint8_t action : {std::uint8_t{7}, std::uint8_t{8}, std::uint8_t{9}}) {
        rejects([&] { return apply_contact_prelude({s, 11, action, false}, c, kRomEmptyElapsed); });
        rejects([&] { return apply_contact_prelude({s, 0, action, false}, c, kRomEmptyElapsed); });
        rejects([&] { return apply_contact_prelude({s, 12, action, false}, c, kRomEmptyElapsed); });
        rejects([&] { return apply_contact_prelude({s, 12, action, true}, c); });
        rejects([&] { return apply_contact_prelude({make_state(11, 19), 1, action, true}, c); });
    }
    auto bad_side = s;
    bad_side.field.side = 1;
    rejects([&] { return apply_contact_prelude({bad_side, 11, 7, true}, c, kRomEmptyElapsed); });
    auto bad_owner = s;
    bad_owner.field.ball_owner = 22;
    rejects([&] { return apply_contact_prelude({bad_owner, 11, 7, true}, c, kRomEmptyElapsed); });
    rejects([&] { return apply_contact_prelude({s, 22, 7, true}, c, kRomEmptyElapsed); });
}
}  // namespace

int main() {
    const std::pair<const char*, void (*)()> tests[] = {
        {"rom_keeper_overflow", rom_keeper_overflow_actions_7_to_9},
        {"rom_field_overflow", rom_field_overflow_actions_7_to_9},
        {"distinct_offsets_and_compat", distinct_table_offsets_and_ordinary_two_arg_compatibility},
        {"rejections", invalid_overflow_and_boundary_inputs_reject},
    };
    unsigned failed = 0;
    for (const auto& test : tests) {
        try {
            test.second();
            std::cout << "PASS " << test.first << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cerr << "FAIL " << test.first << ": " << e.what() << '\n';
        }
    }
    return failed ? 1 : 0;
}
