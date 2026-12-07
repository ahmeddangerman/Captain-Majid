// Executes the same portable adapter used by JNI against the real engine code.
#include "classic_android_state.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <type_traits>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        using captain::android_classic::ClientState;
        using captain::agy::kTouchButtonA;
        using captain::agy::kTouchButtonB;
        using captain::agy::kTouchButtonRight;
        using captain::agy::kTouchButtonUp;
        using captain::agy::kTouchButtonLeft;
        static_assert(std::is_same<decltype(captain::ClassicCutsceneView{}.body_logical_revealed), std::string>::value);
        ClientState state;
        state.set_active(true);
        for (int mode = 0; mode != 3; ++mode) {
            const auto geometry = state.configure(1920, 1080, 40, 24, 32, 20, mode, true, false);
            check(geometry.size() == 35 && geometry[0] == 1, "geometry schema");
            check(geometry[2] == 40 && geometry[3] == 24 && geometry[4] == 1848 && geometry[5] == 1036,
                  "safe inset coordinate space");
            check(state.frame().configured && state.frame().pitch.width > 0 && state.frame().pitch.height > 0,
                  "configured pitch viewport");
            const auto& layout = state.touch_layout();
            check(captain::agy::touch_layout_within_safe_area(layout), "safe targets");
            check(!captain::agy::touch_layout_has_overlaps(layout), "nonoverlapping controls/HUD");
            check(!state.pointer(99, 17, layout.button_a.cx, layout.button_a.cy) && state.packed_buttons() == 0,
                  "invalid pointer action rejected cleanly");
            check(state.pointer(0, 17, layout.button_a.cx, layout.button_a.cy), "capture A");
            check(state.pointer(0, 99, layout.button_b.cx, layout.button_b.cy), "capture B");
            check(state.packed_buttons() == (kTouchButtonA | kTouchButtonB), "simultaneous stable IDs");
            check(state.pointer(2, 17, 0, 0) && state.packed_buttons() == kTouchButtonB, "independent pointer up");
            check(state.pointer(3, 99, 0, 0) && state.packed_buttons() == 0, "pointer cancel");
            check(!state.pointer(1, 1234, 0, 0), "unknown pointer ignored");
            check(state.pointer(0, 7, layout.dpad.cx + layout.dpad.radius * 3 / 4, layout.dpad.cy), "D-pad capture");
            check(state.packed_buttons() == kTouchButtonRight, "engine NES direction mapping");
            // Every Android pointer transition carries updated positions of the other IDs.
            state.pointer(1, 7, layout.dpad.cx, layout.dpad.cy - layout.dpad.radius * 3 / 4);
            state.pointer(0, 42, layout.button_a.cx, layout.button_a.cy);
            check(state.packed_buttons() == (kTouchButtonUp | kTouchButtonA), "other-pointer move before second down");
            state.pointer(1, 7, layout.dpad.cx - layout.dpad.radius * 3 / 4, layout.dpad.cy);
            state.pointer(2, 42, 0, 0);
            check(state.packed_buttons() == kTouchButtonLeft, "other-pointer move before second up");
            state.set_active(false);
            check(state.packed_buttons() == 0, "focus/pause clears input");
            check(!state.pointer(0, 8, layout.button_a.cx, layout.button_a.cy), "paused input rejected");
            state.set_active(true);
            state.pointer(0, 8, layout.button_a.cx, layout.button_a.cy);
            state.configure(1920, 1080, 40, 24, 32, 20, mode, false, true);
            check(state.packed_buttons() == 0, "relayout clears captures");
            check(state.touch_layout().dpad.cx > state.touch_layout().button_a.cx, "handedness independent of RTL");
        }
        state.configure(1920, 1080, 0, 0, 0, 0, 0, false, false);
        const auto layout = state.touch_layout();
        state.pointer(0, 1, layout.button_menu_tactics.x + 1, layout.button_menu_tactics.y + 1);
        check(state.packed_buttons() == 0x100, "tactics stays outside NES byte");
        check(state.configure(0, 0, 0, 0, 0, 0, 0, true, false).empty(), "zero-size view rejected");
        check(!state.frame().configured && state.packed_buttons() == 0, "zero-size invalidates native frame");
        check(state.configure(10, 10, 0, 0, 0, 0, 0, true, false).empty(), "small viewport rejected");
        check(state.packed_buttons() == 0 && !state.frame().configured, "invalid viewport clears stale layout");
        check(state.configure(1920, 1080, 0, 0, 0, 0, 99, false, false).empty(), "invalid layout mode rejected");
        check(state.configure(1920, 1080, -1, 0, 0, 0, 0, false, false).empty(), "negative inset rejected");
        const auto arabic = ClientState::demo_dialogue(1);
        check(arabic.right_to_left && arabic.body_logical_revealed.find("2-1") != std::string::npos, "logical Arabic/numerals");
        check(arabic.body_logical_revealed.find("113") != std::string::npos, "logical Latin number run");
        check(arabic.body_logical_revealed.find(u8"\U0001f3c6") != std::string::npos, "supplementary Unicode preserved");
        const auto english = ClientState::demo_dialogue(0);
        const auto japanese = ClientState::demo_dialogue(2);
        check(!english.right_to_left && !english.body_logical_revealed.empty(), "English logical text");
        check(!japanese.right_to_left && !japanese.body_logical_revealed.empty(), "Japanese logical text");
        check(english.body_logical_revealed.find("\xef\xbf\xbd") == std::string::npos, "English UTF-8 clean");
        check(arabic.body_logical_revealed.find("\xef\xbf\xbd") == std::string::npos, "Arabic UTF-8 clean");
        check(japanese.body_logical_revealed.find("\xef\xbf\xbd") == std::string::npos, "Japanese UTF-8 clean");
        std::cout << "native adapter contracts PASS (3 layouts, multitouch, lifecycle, insets, RTL)\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
