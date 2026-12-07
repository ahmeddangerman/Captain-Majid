#include "captain/classic_agy_tactics.hpp"
#include "captain/restart_options.hpp"
#include "../src/classic_host_offline_extras.hpp"

#include <cassert>
#include <cstdlib>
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
        field_profiles.ordinary[32] = 1u;

        keeper_profiles.skills.resize(2u);
        keeper_profiles.skills[0][0] = 18u;
        keeper_profiles.skills[1][0] = 28u;
        keeper_profiles.ordinary[34] = 1u;
        keeper_profiles.ordinary[15] = 0u;

        for (std::size_t i = 0; i < world.stamina_curve.size(); ++i) {
            world.stamina_curve[i] = static_cast<std::uint16_t>(300u + i * 10u);
        }

        field.roster[0] = {33u, 10u, 220u};
        field.keepers[0] = {96u, 3u, 2u, 4u};

        for (std::uint8_t slot = 1u; slot <= 10u; ++slot) {
            field.roster[slot] = {slot, 10u, static_cast<std::uint16_t>(100u + slot * 10u)};
            const auto motion_idx = captain::field_motion_index(slot);
            field.motion[motion_idx].x = static_cast<std::uint16_t>((80u + slot * 4u) << 8u);
            field.motion[motion_idx].y = static_cast<std::uint16_t>((90u + slot * 4u) << 8u);
            field.motion[motion_idx].target_cell = static_cast<std::uint8_t>(20u + slot);
            field.motion[motion_idx].status = static_cast<std::uint8_t>(slot & 3u);
        }
    }

    static captain::ClassicBenchState make_sample_bench(std::uint8_t campaign = 2u) {
        captain::ClassicBenchState bench{};
        bench.campaign = campaign;
        bench.slots = {{
            {12u, 14u, 0u}, // 0: outfield (profile 1 base 25 + 14 = 39 -> 690)
            {13u, 8u, 0u},  // 1: outfield
            {14u, 8u, 0u},  // 2: outfield
            {16u, 9u, 0u},  // 3: outfield
            {17u, 9u, 0u},  // 4: outfield
            {18u, 10u, 0u}, // 5: outfield
            {19u, 11u, 0u}, // 6: outfield
            {32u, 10u, 0u}, // 7: Misugi (type 0x20, profile 1 base 25 + 10 = 35 -> 650)
            {34u, 12u, 0u}, // 8: GK reserve (profile 1 base 28 + 12 = 40 -> 700)
            {15u, 6u, 0u},  // 9: GK reserve (profile 0 base 18 + 6 = 24 -> 540)
        }};
        return bench;
    }
};

void test_tactics_and_position_swaps() {
    SampleData d{};
    d.field.motion[captain::field_motion_index(2)].status = 7u;
    d.field.motion[captain::field_motion_index(9)].status = 2u;

    const auto updated = captain::apply_classic_team_tactics(d.field, 0u, {3u, 2u});
    assert(updated.teams[0].formation == 3u);
    assert(updated.teams[0].defense_tactic == 2u);

    expect_invalid([&] { captain::apply_classic_team_tactics(d.field, 0u, {4u, 0u}); });
    expect_invalid([&] { captain::apply_classic_team_tactics(d.field, 0u, {0u, 3u}); });
    expect_invalid([&] { captain::apply_classic_team_tactics(d.field, 2u, {0u, 0u}); });

    // Classic default swap (1A:9AC7 / 1A:9B7C..9B8B): swaps ONLY (type, stamina, level); coords & status stay!
    const auto swapped_classic = captain::swap_classic_active_outfield_slots(updated, 2u, 9u);
    const auto m2 = captain::field_motion_index(2);
    const auto m9 = captain::field_motion_index(9);
    assert(swapped_classic.roster[2].type == 9u && swapped_classic.roster[9].type == 2u);
    assert(swapped_classic.roster[2].stamina == 190u && swapped_classic.roster[9].stamina == 120u);
    assert(swapped_classic.roster[2].level == 10u && swapped_classic.roster[9].level == 10u);
    assert(swapped_classic.motion[m2].x == d.field.motion[m2].x);
    assert(swapped_classic.motion[m2].y == d.field.motion[m2].y);
    assert(swapped_classic.motion[m2].target_cell == d.field.motion[m2].target_cell);
    assert(swapped_classic.motion[m2].status == 7u);
    assert(swapped_classic.motion[m9].x == d.field.motion[m9].x);
    assert(swapped_classic.motion[m9].y == d.field.motion[m9].y);
    assert(swapped_classic.motion[m9].target_cell == d.field.motion[m9].target_cell);
    assert(swapped_classic.motion[m9].status == 2u);

    // Explicit opt-in swaps coordinates/motion state as well.
    const auto swapped_coords = captain::swap_classic_active_outfield_slots(updated, 2u, 9u, true);
    assert(swapped_coords.motion[m2].x == d.field.motion[m9].x);
    assert(swapped_coords.motion[m9].x == d.field.motion[m2].x);
    assert(swapped_coords.motion[m2].status == 2u && swapped_coords.motion[m9].status == 7u);

    // Goalkeeper slot 0 or identical slots rejected.
    expect_invalid([&] { captain::swap_classic_active_outfield_slots(updated, 0u, 9u); });
    expect_invalid([&] { captain::swap_classic_active_outfield_slots(updated, 9u, 0u); });
    expect_invalid([&] { captain::swap_classic_active_outfield_slots(updated, 4u, 4u); });
}

void test_bench_initialization_and_misugi_44d() {
    const SampleData d{};
    auto bench = SampleData::make_sample_bench(2u);

    const auto fresh = captain::initialize_classic_bench_stamina(
        bench, 0u, d.field_profiles, d.keeper_profiles, d.world);
    assert(fresh.slots[0].stamina == 690u);
    assert(fresh.slots[7].type == captain::kClassicMisugiType);
    assert(fresh.slots[7].stamina == 650u);
    assert(fresh.slots[8].stamina == 700u); // Keeper profile 1: 28 + 12 = 40 -> 700
    assert(fresh.slots[9].stamina == 540u); // Keeper profile 0: 18 + 6 = 24 -> 540

    const auto fatigued_misugi = captain::initialize_classic_bench_stamina(
        bench, 1u, d.field_profiles, d.keeper_profiles, d.world);
    assert(fatigued_misugi.slots[0].stamina == 690u);
    assert(fatigued_misugi.slots[7].stamina == 0u); // 1E:DB86: $044D != 0 zeros bench[7] Misugi
    assert(fatigued_misugi.slots[8].stamina == 700u);

    // Campaign != 2 clears bench stamina (1E:DB62 skips 22..31).
    auto non_campaign2 = fresh;
    non_campaign2.campaign = 1u;
    const auto cleared = captain::initialize_classic_bench_stamina(
        non_campaign2, 1u, d.field_profiles, d.keeper_profiles, d.world);
    for (const auto& entry : cleared.slots) {
        assert(entry.stamina == 0u);
    }
}

void test_bench_substitutions_and_reentry_ban() {
    SampleData d{};
    d.field.motion[captain::field_motion_index(5)].status = 6u;
    d.field.keepers[0].stun = 4u;
    d.field.keepers[0].penalty = 2u;

    auto bench = captain::initialize_classic_bench_stamina(
        SampleData::make_sample_bench(2u), 1u, d.field_profiles, d.keeper_profiles, d.world);
    bench.slots[0].stamina = 415u; // Distinguish pre-computed bench stamina from max 690

    // Campaign != 2 ($002A != 2) disables substitutions atomically.
    auto wrong_campaign = bench;
    wrong_campaign.campaign = 1u;
    assert(!captain::is_classic_bench_slot_eligible(wrong_campaign, 5u, 0u));
    expect_invalid([&] { captain::substitute_classic_bench_player(d.field, wrong_campaign, 5u, 0u); });

    // Partition: bench 0..7 only -> outfield 1..10; bench 8..9 only -> GK 0.
    assert(!captain::is_classic_bench_slot_eligible(bench, 0u, 0u));
    assert(!captain::is_classic_bench_slot_eligible(bench, 5u, 8u));
    expect_invalid([&] { captain::substitute_classic_bench_player(d.field, bench, 0u, 0u); });
    expect_invalid([&] { captain::substitute_classic_bench_player(d.field, bench, 5u, 8u); });

    // Empty bench slot cannot enter.
    auto with_empty_slot = bench;
    with_empty_slot.slots[2] = {};
    assert(!captain::is_classic_bench_slot_eligible(with_empty_slot, 5u, 2u));
    expect_invalid([&] { captain::substitute_classic_bench_player(d.field, with_empty_slot, 5u, 2u); });

    // Sub 1: Outfield bench[0] (type 12, precomputed stamina 415) -> slot 5 (starter type 5, stamina 150).
    assert(captain::is_classic_bench_slot_eligible(bench, 5u, 0u));
    const auto sub1 = captain::substitute_classic_bench_player(d.field, bench, 5u, 0u);
    assert(sub1.outgoing_type == 5u && sub1.outgoing_stamina == 150u);
    assert(sub1.incoming_type == 12u && sub1.incoming_stamina == 415u);
    assert(sub1.field.roster[5].type == 12u && sub1.field.roster[5].level == 14u && sub1.field.roster[5].stamina == 415u);
    assert(sub1.bench.slots[0].type == 5u && sub1.bench.slots[0].level == 10u && sub1.bench.slots[0].stamina == 150u);
    // Active slot motion coords/target_cell/status remain untouched!
    assert(sub1.field.motion[captain::field_motion_index(5)].x == d.field.motion[captain::field_motion_index(5)].x);
    assert(sub1.field.motion[captain::field_motion_index(5)].y == d.field.motion[captain::field_motion_index(5)].y);
    assert(sub1.field.motion[captain::field_motion_index(5)].target_cell == d.field.motion[captain::field_motion_index(5)].target_cell);
    assert(sub1.field.motion[captain::field_motion_index(5)].status == 6u);
    assert(sub1.bench.substitutions_used == 1u);
    assert(sub1.bench.subbed_out_types.size() == 1u && sub1.bench.subbed_out_types[0] == 5u);

    // Outgoing starter (now sitting at bench[0]) cannot re-enter (1A:9AAC).
    assert(!captain::is_classic_bench_slot_eligible(sub1.bench, 5u, 0u));
    expect_invalid([&] { captain::substitute_classic_bench_player(sub1.field, sub1.bench, 5u, 0u); });

    // Sub 2: GK bench[8] (type 34, stamina 700) -> GK slot 0 (replaces type 33, stamina 220).
    // Fixed bench index 9 (type 15) must remain at index 9; keeper stun/penalty/coords stay untouched!
    assert(captain::is_classic_bench_slot_eligible(sub1.bench, 0u, 8u));
    const auto sub2 = captain::substitute_classic_bench_player(sub1.field, sub1.bench, 0u, 8u);
    assert(sub2.field.roster[0].type == 34u && sub2.field.roster[0].stamina == 700u);
    assert(sub2.bench.slots[8].type == 33u && sub2.bench.slots[8].stamina == 220u);
    assert(sub2.bench.slots[9].type == 15u);
    assert(sub2.field.keepers[0].timer == 96u);
    assert(sub2.field.keepers[0].penalty_duration == 3u);
    assert(sub2.field.keepers[0].stun == 4u);
    assert(sub2.field.keepers[0].penalty == 2u);
    assert(sub2.bench.substitutions_used == 2u);

    // Sub 3: Fatigued Misugi bench[7] (pre-zeroed stamina 0) -> slot 4 keeps stamina == 0!
    const auto sub3 = captain::substitute_classic_bench_player(sub2.field, sub2.bench, 4u, 7u);
    assert(sub3.field.roster[4].type == captain::kClassicMisugiType && sub3.field.roster[4].stamina == 0u);
    assert(sub3.bench.slots[7].type == 4u && sub3.bench.slots[7].stamina == 140u);
    assert(sub3.bench.substitutions_used == 3u);
    assert(sub3.bench.subbed_out_types == (std::vector<std::uint8_t>{5u, 33u, 4u}));

    // Sub 4 exceeds ROM max 3 ($0450 < 3) -> rejected atomically!
    assert(!captain::is_classic_bench_slot_eligible(sub3.bench, 6u, 1u));
    expect_invalid([&] { captain::substitute_classic_bench_player(sub3.field, sub3.bench, 6u, 1u); });

    // Putting a subbed-out type onto the active roster violates bench invariants.
    auto illegal_active = sub3.field.roster;
    illegal_active[6].type = 5u;
    expect_invalid([&] { captain::validate_classic_bench_state(sub3.bench, illegal_active); });
}

void test_halftime_preserves_bench_and_substitution_history() {
    SampleData d{};
    auto bench = captain::initialize_classic_bench_stamina(
        SampleData::make_sample_bench(2u), 0u, d.field_profiles, d.keeper_profiles, d.world);

    // Sub Misugi (bench[7], 650) onto slot 4 in 1st half, then drain his active stamina to 100.
    auto sub1 = captain::substitute_classic_bench_player(d.field, bench, 4u, 7u);
    sub1.field.roster[4].stamina = 100u; // Starter 4 sitting on bench[7] has stamina 140

    // Halftime recovery (1E:D022, period == 1) restores active 0..10 (Misugi gets max >> 4) without
    // touching bench reserve stamina or clearing $0450..$0453 substitution history.
    const auto after_halftime = captain::restore_period_stamina(
        sub1.field, 1u, d.field_profiles, d.keeper_profiles, d.world);
    assert(after_halftime.roster[4].stamina == static_cast<std::uint16_t>(100u + (650u >> 4u)));
    assert(sub1.bench.slots[7].stamina == 140u);
    assert(sub1.bench.slots[0].stamina == 690u);
    assert(sub1.bench.substitutions_used == 1u);
    assert(sub1.bench.subbed_out_types == std::vector<std::uint8_t>{4u});
    expect_invalid([&] { captain::substitute_classic_bench_player(after_halftime, sub1.bench, 4u, 7u); });
}

void test_post_match_misugi_fatigue_44d() {
    SampleData d{};
    auto bench = captain::initialize_classic_bench_stamina(
        SampleData::make_sample_bench(2u), 0u, d.field_profiles, d.keeper_profiles, d.world);

    // On bench with stamina >= 100 and $044D == 0 -> stays 0.
    assert(captain::apply_classic_post_match_misugi_fatigue(d.field.roster, bench, 0u) == 0u);

    // On bench with stamina == 99 and $044D == 0 -> sets $044D = 1.
    bench.slots[7].stamina = 99u;
    assert(captain::apply_classic_post_match_misugi_fatigue(d.field.roster, bench, 0u) == 1u);

    // Substituted onto active field: boundary 100 -> 0, 99 -> 1.
    auto sub = captain::substitute_classic_bench_player(d.field, bench, 4u, 7u);
    sub.field.roster[4].stamina = 100u;
    assert(captain::apply_classic_post_match_misugi_fatigue(sub.field.roster, sub.bench, 0u) == 0u);
    sub.field.roster[4].stamina = 99u;
    assert(captain::apply_classic_post_match_misugi_fatigue(sub.field.roster, sub.bench, 0u) == 1u);

    // Prior $044D != 0 resets to 0 regardless of stamina (both when sitting on bench at 0 or on field < 100).
    assert(captain::apply_classic_post_match_misugi_fatigue(sub.field.roster, sub.bench, 1u) == 0u);
    bench.slots[7].stamina = 0u;
    assert(captain::apply_classic_post_match_misugi_fatigue(d.field.roster, bench, 1u) == 0u);

    // Campaign != 2 preserves $044D unchanged.
    bench.campaign = 1u;
    assert(captain::apply_classic_post_match_misugi_fatigue(d.field.roster, bench, 1u) == 1u);
    assert(captain::apply_classic_post_match_misugi_fatigue(d.field.roster, bench, 0u) == 0u);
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

void test_tactics_host_check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "classic_agy_tactics_tests FAIL: " << msg << '\n';
        std::exit(1);
    }
}

void test_sprint16_wave_b_atomic_slot_swap_confirmation_and_toasts() {
    SampleData d{};
    captain::MatchRuntimeState st{};
    st.session.current.field = d.field;

    captain::ClassicHostOfflineExtras extras;
    captain::ClassicAudioMixer mixer;
    mixer.set_headless_silent(true);
    const captain::ClassicMatchFlowState flow{};

    // 1. Valid 4-byte outfield slot swap across EN/AR(RTL)/JA emits confirmation + toast.
    for (const auto lang : {captain::ClassicLanguage::english,
                            captain::ClassicLanguage::arabic,
                            captain::ClassicLanguage::japanese}) {
        const auto m2_before = st.session.current.field.motion[captain::field_motion_index(2u)];
        const auto m8_before = st.session.current.field.motion[captain::field_motion_index(8u)];
        const auto r2_before = st.session.current.field.roster[2];
        const auto r8_before = st.session.current.field.roster[8];
        const auto res = extras.apply_classic_outfield_slot_swap(st, 2u, 8u, lang, mixer);
        test_tactics_host_check(res.applied && res.slot_a == 2u && res.slot_b == 8u,
                                "valid slot swap 2<->8 failed");
        test_tactics_host_check(!res.toast_text.empty(), "slot swap toast_text empty");
        test_tactics_host_check(st.session.current.field.roster[2].type == r8_before.type &&
                                st.session.current.field.roster[8].type == r2_before.type,
                                "slot swap did not exchange roster records");
        test_tactics_host_check(st.session.current.field.motion[captain::field_motion_index(2u)].x == m2_before.x &&
                                st.session.current.field.motion[captain::field_motion_index(8u)].x == m8_before.x,
                                "slot swap mutated player coordinates");
        const auto tv = extras.build_event_toast_view(st, flow, lang);
        test_tactics_host_check(tv.active &&
                                tv.right_to_left == captain::is_classic_rtl(lang) &&
                                tv.label == res.toast_text,
                                "slot swap action toast mismatch");
    }

    // 2. Invalid swaps (GK slot 0 or identical slot 4<->4) roll back atomically and emit localized error toast.
    const auto field_snapshot = st.session.current.field;
    for (const auto lang : {captain::ClassicLanguage::english,
                            captain::ClassicLanguage::arabic,
                            captain::ClassicLanguage::japanese}) {
        const auto bad_gk = extras.apply_classic_outfield_slot_swap(st, 0u, 5u, lang, mixer);
        test_tactics_host_check(!bad_gk.applied && !bad_gk.error_text.empty() && !bad_gk.toast_text.empty(),
                                "GK swap 0<->5 should be rejected with localized toast");
        const auto bad_same = extras.apply_classic_outfield_slot_swap(st, 4u, 4u, lang, mixer);
        test_tactics_host_check(!bad_same.applied && !bad_same.error_text.empty(),
                                "identical swap 4<->4 should be rejected");
        for (std::size_t i = 0u; i < 11u; ++i) {
            test_tactics_host_check(st.session.current.field.roster[i].type == field_snapshot.roster[i].type &&
                                    st.session.current.field.roster[i].stamina == field_snapshot.roster[i].stamina,
                                    "failed swap mutated roster");
        }
        const auto tv_err = extras.build_event_toast_view(st, flow, lang);
        test_tactics_host_check(tv_err.active && tv_err.label == bad_same.toast_text,
                                "failed swap toast mismatch");
    }

    // 3. Formation update & Tactics confirm quick-feedback toasts across EN/AR/JA.
    extras.notify_tactics_formation_updated(1u, 2u, captain::ClassicLanguage::arabic);
    const auto tv_form = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::arabic);
    test_tactics_host_check(tv_form.active && tv_form.right_to_left && tv_form.label.find(L"4-3-3") != std::wstring::npos,
                            "AR formation quick toast missing 4-3-3");
    extras.notify_tactics_confirmed(captain::ClassicLanguage::japanese);
    const auto tv_conf = extras.build_event_toast_view(st, flow, captain::ClassicLanguage::japanese);
    test_tactics_host_check(tv_conf.active && !tv_conf.right_to_left && !tv_conf.label.empty(),
                            "JA tactics confirm toast missing");
}

} // namespace

int main() {
    test_tactics_and_position_swaps();
    test_bench_initialization_and_misugi_44d();
    test_bench_substitutions_and_reentry_ban();
    test_halftime_preserves_bench_and_substitution_history();
    test_post_match_misugi_fatigue_44d();
    test_restart_tactics_phase_transition();
    test_sprint16_wave_b_atomic_slot_swap_confirmation_and_toasts();
    std::cout << "PASS classic_agy_tactics_tests\n";
    return 0;
}
