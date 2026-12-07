#include "captain/classic_agy_input_map.hpp"
#include "../src/classic_host_offline_extras.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

using captain::ClassicPadButton;

void test_masks_and_default_map() {
    assert(captain::classic_pad_mask(ClassicPadButton::a) == 0x80u);
    assert(captain::classic_pad_mask(ClassicPadButton::b) == 0x40u);
    assert(captain::classic_pad_mask(ClassicPadButton::select) == 0x20u);
    assert(captain::classic_pad_mask(ClassicPadButton::start) == 0x10u);
    assert(captain::classic_pad_mask(ClassicPadButton::up) == 0x08u);
    assert(captain::classic_pad_mask(ClassicPadButton::down) == 0x04u);
    assert(captain::classic_pad_mask(ClassicPadButton::left) == 0x02u);
    assert(captain::classic_pad_mask(ClassicPadButton::right) == 0x01u);

    const auto map = captain::default_classic_keyboard_map();
    captain::validate_classic_input_map(map);
    assert(!map.neutralize_opposite_directions);
}

void test_sampling_edges_and_opposites() {
    auto map = captain::default_classic_keyboard_map();
    captain::ClassicPadSampler sampler{};

    // Frame 1: Right + X (A) pressed -> held 0x81, pressed 0x81. Unknown code 0x41 ignored.
    auto s1 = captain::sample_classic_pad(sampler, map, {0x27u, 0x58u, 0x41u});
    assert(s1.buttons.held == 0x81u && s1.buttons.pressed == 0x81u);

    // Frame 2: still holding both -> held 0x81, no new edges.
    auto s2 = captain::sample_classic_pad(s1.sampler, map, {0x27u, 0x58u});
    assert(s2.buttons.held == 0x81u && s2.buttons.pressed == 0u);

    // Frame 3: release A, add Up -> held 0x09, pressed only Up (0x08).
    auto s3 = captain::sample_classic_pad(s2.sampler, map, {0x27u, 0x26u});
    assert(s3.buttons.held == 0x09u && s3.buttons.pressed == 0x08u);

    // Faithful default reports Up+Down together; neutral mode clears that axis only.
    auto both = captain::sample_classic_pad({}, map, {0x26u, 0x28u, 0x25u});
    assert(both.buttons.held == 0x0Eu);
    map.neutralize_opposite_directions = true;
    auto neutral = captain::sample_classic_pad({}, map, {0x26u, 0x28u, 0x25u});
    assert(neutral.buttons.held == 0x02u);
}

void test_rebinding_and_validation() {
    const auto map = captain::default_classic_keyboard_map();

    // Add a second A key (Space) -> both X and Space produce A.
    const auto extra = captain::rebind_classic_input(map, ClassicPadButton::a, 0x20u);
    assert(captain::sample_classic_pad({}, extra, {0x20u}).buttons.held == 0x80u);
    assert(captain::sample_classic_pad({}, extra, {0x58u}).buttons.held == 0x80u);

    // Moving Z (the only B key) onto A would leave B unbound -> rejected atomically.
    expect_invalid([&] { captain::rebind_classic_input(map, ClassicPadButton::a, 0x5Au); });

    // Duplicate physical code or missing button is invalid.
    auto dup = map;
    dup.bindings.push_back({0x26u, ClassicPadButton::start});
    expect_invalid([&] { captain::validate_classic_input_map(dup); });
    auto missing = map;
    missing.bindings.pop_back();
    expect_invalid([&] { captain::validate_classic_input_map(missing); });
}

void test_host_check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "classic_agy_input_map_tests FAIL: " << msg << '\n';
        std::exit(1);
    }
}

void test_sprint16_wave_b_keybind_scroll_reset_and_atomic_rollback() {
    const auto temp_dir = std::filesystem::temp_directory_path() / "cmj_s16_wave_b_input_map_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);

    captain::ClassicHostOfflineExtras extras;
    extras.configure_save_directory(temp_dir);
    auto input_map = captain::default_classic_keyboard_map();
    extras.custom_keybinds().apply_to_input_map(input_map);

    auto& help = extras.mutable_keybind_help();
    help.open();
    test_host_check(help.scroll_offset() == 0u, "initial scroll_offset expected 0");
    test_host_check(help.max_scroll_offset() == 3u, "expected 9-6 == 3 max scroll");

    // 1. Scroll window across 9 rows (1-6/9 .. 4-9/9) and snap back via cursor / Home / End.
    help.scroll_rows(1);
    test_host_check(help.scroll_offset() == 1u, "scroll_rows(+1) failed");
    help.scroll_end();
    test_host_check(help.scroll_offset() == 3u, "scroll_end() failed");
    test_host_check(help.rows_window_label(captain::ClassicLanguage::english).find(L"4-9/9") != std::wstring::npos,
                    "EN rows_window_label 4-9/9 missing");
    test_host_check(!help.rows_window_label(captain::ClassicLanguage::arabic).empty(), "AR rows_window_label empty");
    test_host_check(!help.rows_window_label(captain::ClassicLanguage::japanese).empty(), "JA rows_window_label empty");
    help.move_cursor(1);
    test_host_check(help.scroll_offset() == 0u && help.cursor() == 1u, "move_cursor should snap scroll back to 0");
    help.scroll_end();
    help.scroll_home();
    test_host_check(help.scroll_offset() == 0u && help.cursor() == 0u, "scroll_home failed");

    // 2. Valid rebind Confirm -> 'K' clears error flag and emits toast.
    help.begin_listening(captain::ClassicLanguage::english);
    test_host_check(help.handle_listen_key('K', extras, input_map, captain::ClassicLanguage::english),
                    "failed rebinding Confirm to K");
    test_host_check(!help.status_is_error() && extras.custom_keybinds().confirm_vk == 'K',
                    "rebind to K did not persist cleanly");

    // 3. Reject duplicate key ('K' for Cancel) & reserved key (F1 = 0x70) atomically across EN/AR/JA.
    help.move_cursor(1);
    const auto saved_binds = extras.custom_keybinds();
    const auto saved_map = input_map;
    const captain::MatchRuntimeState dummy_state{};
    const captain::ClassicMatchFlowState dummy_flow{};
    for (const auto lang : {captain::ClassicLanguage::english,
                            captain::ClassicLanguage::arabic,
                            captain::ClassicLanguage::japanese}) {
        help.begin_listening(lang);
        test_host_check(!help.handle_listen_key('K', extras, input_map, lang),
                        "duplicate keybind should be rejected");
        test_host_check(help.status_is_error() &&
                        help.last_feedback() == captain::ClassicKeybindFeedbackKind::rejected_duplicate,
                        "expected rejected_duplicate status");
        test_host_check(extras.custom_keybinds().cancel_vk == saved_binds.cancel_vk &&
                        input_map.bindings.size() == saved_map.bindings.size(),
                        "duplicate rejection mutated keybinds");
        const auto t_dup = extras.build_event_toast_view(dummy_state, dummy_flow, lang);
        test_host_check(t_dup.active && !t_dup.label.empty(), "duplicate rejection toast missing");

        help.begin_listening(lang);
        test_host_check(!help.handle_listen_key(0x70u, extras, input_map, lang),
                        "reserved F1 keybind should be rejected");
        test_host_check(help.status_is_error() &&
                        help.last_feedback() == captain::ClassicKeybindFeedbackKind::rejected_reserved,
                        "expected rejected_reserved status");
        const auto t_res = extras.build_event_toast_view(dummy_state, dummy_flow, lang);
        test_host_check(t_res.active && !t_res.label.empty(), "reserved rejection toast missing");
    }

    // 4. Malformed and duplicate keybinds.json rollback atomically without clobbering 'K'.
    test_host_check(!extras.load_keybinds_json("{malformed", captain::ClassicLanguage::arabic),
                    "malformed keybinds.json unexpectedly accepted");
    test_host_check(extras.custom_keybinds().confirm_vk == 'K' &&
                    help.status_is_error() &&
                    help.last_feedback() == captain::ClassicKeybindFeedbackKind::rejected_malformed_json,
                    "malformed JSON did not preserve K or set error status");
    test_host_check(!extras.load_keybinds_json(
                        "{\"confirm\":75,\"cancel\":75,\"pause\":32,\"speed_tab\":9,\"tactics\":84,\"password\":80}",
                        captain::ClassicLanguage::japanese),
                    "duplicate JSON keybinds unexpectedly accepted");
    test_host_check(extras.custom_keybinds().confirm_vk == 'K' &&
                    help.status_is_error() &&
                    help.last_feedback() == captain::ClassicKeybindFeedbackKind::rejected_duplicate,
                    "duplicate JSON did not preserve K or set duplicate error");

    // 5. Reset to defaults restores Z/X/Space/Tab/T/P cleanly.
    help.reset_to_defaults(extras, input_map, captain::ClassicLanguage::arabic);
    test_host_check(!help.status_is_error() &&
                    help.last_feedback() == captain::ClassicKeybindFeedbackKind::reset_ok &&
                    extras.custom_keybinds().confirm_vk == 'Z' &&
                    extras.custom_keybinds().cancel_vk == 'X',
                    "reset_to_defaults failed");
    const auto t_reset = extras.build_event_toast_view(dummy_state, dummy_flow, captain::ClassicLanguage::arabic);
    test_host_check(t_reset.active && t_reset.right_to_left && !t_reset.label.empty(),
                    "reset_to_defaults AR toast missing");

    std::filesystem::remove_all(temp_dir, ec);
}

} // namespace

int main() {
    test_masks_and_default_map();
    test_sampling_edges_and_opposites();
    test_rebinding_and_validation();
    test_sprint16_wave_b_keybind_scroll_reset_and_atomic_rollback();
    std::cout << "PASS classic_agy_input_map_tests\n";
    return 0;
}
