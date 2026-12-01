#include "captain/classic_agy_tactics.hpp"
#include "captain/restart_options.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {

template <typename Fn>
void expect_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

struct SampleData {
    captain::FieldPlayerProfiles field_profiles{};
    captain::GoalkeeperProfiles keeper_profiles{};
    captain::WorldStepContent world{};
    captain::FieldPhaseState field{};

    SampleData() {
        field_profiles.ordinary.fill(0u);
        keeper_profiles.ordinary.fill(0u);
        field_profiles.skills.resize(2u);
        field_profiles.skills[0][0] = 15u;
        field_profiles.skills[1][0] = 25u;
        field_profiles.ordinary[12] = 1u;

        keeper_profiles.skills.resize(2u);
        keeper_profiles.skills[0][0] = 18u;
        keeper_profiles.skills[1][0] = 28u;
        keeper_profiles.ordinary[34] = 1u;

        for (std::size_t i = 0; i < world.stamina_curve.size(); ++i) {
            world.stamina_curve[i] = static_cast<std::uint16_t>(300u + i * 10u);
        }

        field.roster[0] = {33u, 10u, 220u};
        for (std::uint8_t slot = 1u; slot <= 10u; ++slot) {
            field.roster[slot] = {slot, 10u, static_cast<std::uint16_t>(100u + slot * 10u)};
            field.motion[captain::field_motion_index(slot)].x = static_cast<std::uint16_t>((80u + slot * 4u) << 8u);
            field.motion[captain::field_motion_index(slot)].y = static_cast<std::uint16_t>((90u + slot * 4u) << 8u);
        }
    }
};

void test_tactics_and_position_swaps() {
    const SampleData d{};
    const auto updated = captain::apply_classic_team_tactics(d.field, 0u, {3u, 2u});
    assert(updated.teams[0].formation == 3u);
    assert(updated.teams[0].defense_tactic == 2u);

    expect_invalid([&] { captain::apply_classic_team_tactics(d.field, 0u, {4u, 0u}); });
    expect_invalid([&] { captain::apply_classic_team_tactics(d.field, 0u, {0u, 3u}); });
    expect_invalid([&] { captain::apply_classic_team_tactics(d.field, 2u, {0u, 0u}); });

    const auto swapped = captain::swap_classic_active_outfield_slots(updated, 2u, 9u, true);
    assert(swapped.roster[2].type == 9u && swapped.roster[9].type == 2u);
    assert(swapped.roster[2].stamina == 190u && swapped.roster[9].stamina == 120u);
    assert(swapped.motion[captain::field_motion_index(2)].x == d.field.motion[captain::field_motion_index(9)].x);
    assert(swapped.motion[captain::field_motion_index(9)].x == d.field.motion[captain::field_motion_index(2)].x);

    // Goalkeeper slot 0 or identical slots rejected.
    expect_invalid([&] { captain::swap_classic_active_outfield_slots(updated, 0u, 9u); });
    expect_invalid([&] { captain::swap_classic_active_outfield_slots(updated, 4u, 4u); });
}

void test_bench_substitutions_and_reentry_ban() {
    SampleData d{};
    d.field.motion[captain::field_motion_index(5)].status = 6u;
    d.field.keepers[0].stun = 4u;

    captain::ClassicBenchState bench{};
    bench.available = {
        {12u, 14u, false}, // Outfield sub: base 25 + level 14 = curve[39] = 690
        {34u, 12u, true},  // GK sub: base 28 + level 12 = curve[40] = 700
        {13u, 8u, false},
        {14u, 8u, false},
    };
    bench.max_substitutions = 2u;

    // Cannot put outfield sub into GK slot 0 or GK sub into outfield slot 5.
    expect_invalid([&] {
        captain::substitute_classic_bench_player(
            d.field, bench, 0u, 0u, d.field_profiles, d.keeper_profiles, d.world);
    });
    expect_invalid([&] {
        captain::substitute_classic_bench_player(
            d.field, bench, 5u, 1u, d.field_profiles, d.keeper_profiles, d.world);
    });

    // Sub 1: Outfield bench[0] (type 12) -> slot 5 (replaces type 5).
    const auto sub1 = captain::substitute_classic_bench_player(
        d.field, bench, 5u, 0u, d.field_profiles, d.keeper_profiles, d.world);
    assert(sub1.outgoing_type == 5u);
    assert(sub1.incoming_type == 12u);
    assert(sub1.incoming_stamina == 690u);
    assert(sub1.field.roster[5].type == 12u && sub1.field.roster[5].stamina == 690u);
    assert(sub1.field.motion[captain::field_motion_index(5)].status == 0u);
    assert(sub1.bench.substitutions_used == 1u);
    assert(sub1.bench.subbed_out_types.size() == 1u && sub1.bench.subbed_out_types[0] == 5u);

    // Sub 2: GK bench[0] (now type 34) -> slot 0 (replaces type 33), clearing keeper stun!
    const auto sub2 = captain::substitute_classic_bench_player(
        sub1.field, sub1.bench, 0u, 0u, d.field_profiles, d.keeper_profiles, d.world);
    assert(sub2.field.roster[0].type == 34u && sub2.field.roster[0].stamina == 700u);
    assert(sub2.field.keepers[0].stun == 0u);
    assert(sub2.bench.substitutions_used == 2u);

    // Sub 3 exceeds max_substitutions (2) -> rejected atomically!
    expect_invalid([&] {
        captain::substitute_classic_bench_player(
            sub2.field, sub2.bench, 6u, 0u, d.field_profiles, d.keeper_profiles, d.world);
    });

    // Attempting to place subbed-out type 5 back onto bench is rejected by validate_classic_bench_state!
    auto illegal_reentry = sub2.bench;
    illegal_reentry.available.push_back({5u, 10u, false});
    expect_invalid([&] { captain::validate_classic_bench_state(illegal_reentry, sub2.field.roster); });
}

void test_restart_tactics_phase_transition() {
    SampleData d{};
    captain::PhaseSessionState s{};
    s.current.field = d.field;
    s.current.field.side = 0u;
    s.current.field.ball_owner = 3u;
    s.current.field.ball_x = 120u;
    s.current.field.ball_y = 124u;
    s.current.field.ball_cell = 100u;
    s.current.field.selected_defenders = 1u;
    s.current.clock.remaining = 140u;
    s.phase = captain::FieldSessionPhase::selected_field_restart;
    s.experience = captain::ExperienceState{};
    s.recovery = captain::RecoveryContext{};
    s.control = captain::ControlContext{};
    s.scheduling = captain::SchedulingContext{};
    s.scheduling->selected_ids = {12u, 0u, 0u, 0u, 0u};
    s.action = captain::ActionContext{};
    s.shot_progress = captain::ShotContactProgress{1u, 4u, 12u, 0u, 0u};

    // Open restart options (phase 40) -> toggle vertical (cursor 68) + press A (128) -> enters restart_tactics (phase 41).
    const auto opened = captain::open_prepared_restart_options(s);
    const auto in_tactics = captain::poll_prepared_restart_options(opened.state, 128u, 4u);
    assert(in_tactics.state.phase == captain::FieldSessionPhase::restart_tactics);

    const auto done = captain::complete_classic_restart_tactics(in_tactics.state, {2u, 1u}, false);
    assert(done.phase == captain::FieldSessionPhase::restart_options_done);
    assert(done.current.field.teams[0].formation == 2u);
    assert(done.current.field.teams[0].defense_tactic == 1u);
    assert(done.restart_options->cursor == 4u);
}

} // namespace

int main() {
    test_tactics_and_position_swaps();
    test_bench_substitutions_and_reentry_ban();
    test_restart_tactics_phase_transition();
    std::cout << "PASS classic_agy_tactics_tests\n";
    return 0;
}
