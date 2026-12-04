#include "captain/classic_agy_touch_controls.hpp"

#include <array>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using namespace captain::agy;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

bool equal_preferences(const TouchLayoutPreferences& a, const TouchLayoutPreferences& b) {
    return a.button_scale == b.button_scale &&
           a.opacity == b.opacity &&
           a.left_handed_flip == b.left_handed_flip &&
           a.dpad_deadzone == b.dpad_deadzone &&
           a.dpad_diagonal_threshold == b.dpad_diagonal_threshold;
}

TouchLayoutRequest sample_request() {
    TouchLayoutRequest request{};
    request.viewport_width = 834;
    request.viewport_height = 393;
    request.safe_insets = {21, 10, 37, 24};
    return request;
}

TouchLayout solve(const TouchLayoutRequest& request) {
    TouchLayout layout;
    std::string error = "stale";
    require(compute_touch_layout(request, layout, &error), "valid layout must solve");
    require(error.empty(), "successful layout clears stale diagnostic");
    return layout;
}

bool same_controls(const TouchLayout& a, const TouchLayout& b) {
    return a.dpad == b.dpad && a.button_a == b.button_a && a.button_b == b.button_b &&
           a.button_start == b.button_start && a.button_select == b.button_select &&
           a.button_menu_tactics == b.button_menu_tactics;
}

bool same_hud(const TouchHudAnchors& a, const TouchHudAnchors& b) {
    return a.scoreboard == b.scoreboard && a.primary_status == b.primary_status &&
           a.secondary_status == b.secondary_status && a.action_prompt == b.action_prompt &&
           a.dialogue_banner == b.dialogue_banner;
}

constexpr int low = std::numeric_limits<int>::min();
constexpr int high = std::numeric_limits<int>::max();

void test_geometry_extremes() {
    constexpr IntRect wide{high - 1, low, 3, high};
    require(wide.contains(high, low), "rectangle right edge is calculated without overflow");
    require(!wide.contains(high, -1), "rectangle bottom edge is exclusive");
    require(wide.intersects({high, low + 1, 1, 1}), "wide rectangle overlap");
    require(wide.contains_rect({high, low + 1, 1, 1}), "wide rectangle containment");
    require(!wide.intersects({high, -1, 1, 1}), "touching rectangle edges do not overlap");
    require(!IntRect{0, 0, -1, 1}.contains(0, 0), "negative width is empty");
    require(IntCircle{12, 16, 4}.bounding_rect() == IntRect{8, 12, 8, 8},
            "usual circle bounds");
    require(IntCircle{0, 0, high}.bounding_rect().empty(), "unrepresentable diameter is empty");
    require(IntCircle{low, 0, 5}.bounding_rect().empty(), "unrepresentable bounds origin is empty");
    require(!IntCircle{low, low, high}.contains(high, high), "distant point is outside");
    require(!IntCircle{0, 0, high}.contains(high, high), "sum of squares must not overflow");
    require(IntCircle{0, 0, high}.contains(high, 0), "point on circle edge is included");
    require(IntCircle{low, 0, high}.intersects_circle({high - 2, 0, high}),
            "near-tangent huge circles overlap by one pixel");
    require(!IntCircle{low, 0, high}.intersects_circle({high - 1, 0, high}),
            "large circles tangent along one axis do not overlap");
    require(!IntCircle{low, low, high}.intersects_circle({high, high, high}),
            "distant huge circles do not overlap");
    require(IntCircle{0, 0, 4}.intersects_rect({3, -1, 2, 2}), "circle crosses rectangle edge");
    require(!IntCircle{0, 0, 4}.intersects_rect({4, -1, 2, 2}), "tangent circle/rect");
    require(!IntCircle{low, low, high}.intersects_rect({high, high, high, high}),
            "distant wide circle/rect");
    const IntRect container{-50, 8, 81, 55};
    require(mirror_rect_horizontal({-42, 15, 13, 9}, container) == IntRect{10, 15, 13, 9},
            "asymmetric mirror honors container origin and width");
    require(mirror_rect_horizontal({low, 0, 1, 1}, {high, 0, 1, 1}).empty(),
            "unrepresentable mirror returns an empty rectangle");
}

void test_responsive_layouts() {
    const std::array<TouchLayoutRequest, 9> requests{{
        sample_request(),
        {393, 834, {21, 37, 19, 11}},
        {240, 200, {50, 20, 30, 40}},
        {720, 721, {}},
        {480, 480, {}},
        {high, 200, {1, 5, 1, 5}},
        {240, high, {0, 13, 0, 1}},
        {high, high, {1, 3, 2, 4}},
        {high, high, {high - 161, high - 140, 1, 0}},
    }};

    for (auto request : requests) {
        for (bool flipped : {false, true}) {
            for (bool rtl : {false, true}) {
                for (float scale : {kMinTouchButtonScale, 1.0f, kMaxTouchButtonScale}) {
                    request.preferences.button_scale = scale;
                    request.preferences.opacity = kMinTouchOpacity;
                    request.preferences.left_handed_flip = flipped;
                    request.is_rtl = rtl;
                    const auto layout = solve(request);
                    require(layout.viewport == IntRect{0, 0, request.viewport_width, request.viewport_height},
                            "viewport dimensions are retained");
                    require(touch_layout_within_safe_area(layout), "all hit targets and HUD fit safe area");
                    require(!touch_layout_has_overlaps(layout), "hit targets and HUD are disjoint");
                    require(layout.dpad.radius > 0 && layout.button_a.radius > 0 && layout.button_b.radius > 0,
                            "D-pad and action circles are usable");
                    require(!layout.button_start.empty() && !layout.button_select.empty() &&
                                !layout.button_menu_tactics.empty(), "all utility buttons are usable");
                    require(!layout.hud.scoreboard.empty() && !layout.hud.primary_status.empty() &&
                                !layout.hud.secondary_status.empty() && !layout.hud.action_prompt.empty() &&
                                !layout.hud.dialogue_banner.empty(), "all HUD anchors are usable");
                    require(layout.dpad_drag_release_radius > layout.dpad.radius, "D-pad has drag tolerance");
                    require(layout.applied_opacity == kMinTouchOpacity, "opacity is preserved");
                    require(layout.applied_scale == scale, "requested scale is preserved");
                    require(layout.is_rtl == rtl && layout.left_handed_flip == flipped,
                            "layout flags are preserved independently");
                    require(layout.is_landscape == (request.viewport_width >= request.viewport_height),
                            "viewport determines orientation");
                }
            }
        }
    }
    auto request = sample_request();
    request.preferences.button_scale = kMinTouchButtonScale;
    const auto small = solve(request);
    request.preferences.button_scale = kMaxTouchButtonScale;
    const auto large = solve(request);
    require(small.dpad.radius < large.dpad.radius && small.button_a.radius < large.button_a.radius,
            "scale affects control geometry");
    require(large.safe_area == IntRect{21, 10, 776, 359}, "asymmetric insets applied to the correct sides");
    auto overlapped = large;
    overlapped.button_a = overlapped.dpad;
    require(touch_layout_has_overlaps(overlapped), "circle-circle overlap is detected");
    overlapped = large;
    overlapped.button_menu_tactics = overlapped.button_start;
    require(touch_layout_has_overlaps(overlapped), "rectangle overlap is detected");
    overlapped = large;
    overlapped.button_menu_tactics = overlapped.dpad.bounding_rect();
    require(touch_layout_has_overlaps(overlapped), "circle-rectangle overlap is detected");
    auto outside = large;
    outside.button_a.cx = high;
    require(!touch_layout_within_safe_area(outside), "out-of-safe-area circle is detected");
    outside = large;
    outside.hud.primary_status = {};
    require(!touch_layout_within_safe_area(outside), "empty HUD target is detected");
}

void test_independent_mirroring() {
    auto request = sample_request();
    const auto ltr = solve(request);
    request.is_rtl = true;
    const auto rtl = solve(request);
    require(same_controls(ltr, rtl), "RTL keeps touch targets for the chosen hand");
    require(rtl.hud.scoreboard == ltr.hud.scoreboard && rtl.hud.dialogue_banner == ltr.hud.dialogue_banner,
            "centered HUD remains anchored");
    require(rtl.hud.primary_status == mirror_rect_horizontal(ltr.hud.primary_status, ltr.safe_area) &&
                rtl.hud.secondary_status == mirror_rect_horizontal(ltr.hud.secondary_status, ltr.safe_area) &&
                rtl.hud.action_prompt == mirror_rect_horizontal(ltr.hud.action_prompt, ltr.safe_area),
            "RTL mirrors each side HUD anchor");
    request.preferences.left_handed_flip = true;
    const auto flipped_rtl = solve(request);
    request.is_rtl = false;
    const auto flipped_ltr = solve(request);
    require(same_hud(ltr.hud, flipped_ltr.hud) && same_hud(rtl.hud, flipped_rtl.hud),
            "handedness preserves HUD orientation");
    require(same_controls(flipped_ltr, flipped_rtl), "flipped geometry remains independent of RTL");
    require(flipped_ltr.dpad.cx > flipped_ltr.button_a.cx && ltr.dpad.cx < ltr.button_a.cx,
            "handedness swaps the D-pad and action clusters");
    require(flipped_ltr.dpad.bounding_rect() == mirror_rect_horizontal(ltr.dpad.bounding_rect(), ltr.safe_area) &&
                flipped_ltr.button_a.bounding_rect() == mirror_rect_horizontal(ltr.button_a.bounding_rect(), ltr.safe_area) &&
                flipped_ltr.button_b.bounding_rect() == mirror_rect_horizontal(ltr.button_b.bounding_rect(), ltr.safe_area) &&
                flipped_ltr.button_start == mirror_rect_horizontal(ltr.button_start, ltr.safe_area) &&
                flipped_ltr.button_select == mirror_rect_horizontal(ltr.button_select, ltr.safe_area) &&
                flipped_ltr.button_menu_tactics == mirror_rect_horizontal(ltr.button_menu_tactics, ltr.safe_area),
            "flip mirrors each touch target around the safe area");
}

void test_rejection_is_atomic() {
    auto request = sample_request();
    const auto original = solve(request);
    auto expect_rejected = [&](const TouchLayoutRequest& invalid) {
        auto output = original;
        std::string diagnostic;
        require(!compute_touch_layout(invalid, output, &diagnostic), "invalid layout rejects");
        require(!diagnostic.empty(), "invalid layout has a diagnostic");
        require(same_controls(original, output) && same_hud(original.hud, output.hud) &&
                    output.viewport == original.viewport && output.safe_area == original.safe_area &&
                    output.applied_opacity == original.applied_opacity && output.applied_scale == original.applied_scale &&
                    output.is_landscape == original.is_landscape && output.is_rtl == original.is_rtl &&
                    output.left_handed_flip == original.left_handed_flip &&
                    output.dpad_deadzone == original.dpad_deadzone &&
                    output.dpad_diagonal_threshold == original.dpad_diagonal_threshold &&
                    output.dpad_drag_release_radius == original.dpad_drag_release_radius,
                "invalid layout preserves prior output");
    };
    request.viewport_width = kMinTouchViewportWidth - 1;
    expect_rejected(request);
    request = sample_request();
    request.viewport_height = kMinTouchViewportHeight - 1;
    expect_rejected(request);
    request = sample_request();
    request.safe_insets.left = -1;
    expect_rejected(request);
    request = sample_request();
    request.safe_insets = {high, high, high, high};
    expect_rejected(request);
    request = {240, 200, {50, 20, 31, 40}};
    expect_rejected(request);
    request = {240, 200, {50, 21, 30, 40}};
    expect_rejected(request);
    request = sample_request();
    request.preferences.button_scale = std::numeric_limits<float>::quiet_NaN();
    expect_rejected(request);
    request = sample_request();
    request.preferences.dpad_diagonal_threshold = std::numeric_limits<float>::infinity();
    expect_rejected(request);
    require(!validate_touch_preferences({1.0f, 0.14f}), "opacity below minimum rejects");
    require(!validate_touch_preferences({1.0f, 1.01f}), "opacity above maximum rejects");
    require(!validate_touch_preferences({1.0f, 0.75f, false, 0.51f}), "deadzone above maximum rejects");
    require(!validate_touch_preferences({1.0f, 0.75f, false, 0.04f}), "deadzone below minimum rejects");
    require(!validate_touch_preferences({1.0f, 0.75f, false, 0.20f, 0.71f}), "wide diagonal threshold rejects");
    require(!validate_touch_preferences({1.0f, 0.75f, false, 0.20f, 0.14f}), "narrow diagonal threshold rejects");
}

void test_dpad_and_socd() {
    const IntCircle dpad{100, 100, 50};
    auto direction = [&](int x, int y) { return evaluate_dpad_direction(dpad, 0.20f, 0.38f, x, y); };
    require(direction(105, 94) == 0, "radial deadzone is neutral");
    require(direction(110, 100) == 0 && direction(111, 100) == kTouchButtonRight, "deadzone boundary is inclusive");
    require(direction(135, 104) == kTouchButtonRight && direction(65, 96) == kTouchButtonLeft &&
                direction(96, 65) == kTouchButtonUp && direction(104, 135) == kTouchButtonDown,
            "cardinal directions follow screen coordinates");
    require(direction(130, 70) == (kTouchButtonRight | kTouchButtonUp) &&
                direction(70, 70) == (kTouchButtonLeft | kTouchButtonUp) &&
                direction(130, 130) == (kTouchButtonRight | kTouchButtonDown) &&
                direction(70, 130) == (kTouchButtonLeft | kTouchButtonDown), "all diagonal combinations");
    require(direction(130, 115) == (kTouchButtonRight | kTouchButtonDown), "default threshold allows a diagonal");
    require(evaluate_dpad_direction(dpad, 0.20f, 0.70f, 130, 115) == kTouchButtonRight,
            "larger threshold demands a more balanced diagonal");
    require(direction(high, low) == (kTouchButtonRight | kTouchButtonUp), "extreme drag does not overflow");
    require(evaluate_dpad_direction(dpad, std::numeric_limits<float>::quiet_NaN(), 0.38f, 130, 100) == 0 &&
                evaluate_dpad_direction(dpad, 0.20f, std::numeric_limits<float>::infinity(), 130, 100) == 0 &&
                evaluate_dpad_direction(dpad, 0.0f, 0.38f, 130, 100) == 0 &&
                evaluate_dpad_direction({}, 0.20f, 0.38f, 130, 100) == 0, "invalid evaluation inputs are neutral");
    for (unsigned raw = 0; raw < 256; ++raw) {
        unsigned expected = raw;
        if ((raw & 0x03u) == 0x03u) {
            expected &= ~0x03u;
        }
        if ((raw & 0x0cu) == 0x0cu) {
            expected &= ~0x0cu;
        }
        require(clean_socd_mask(static_cast<std::uint8_t>(raw)) == expected, "neutral SOCD across all masks");
    }
}

void test_pointer_capture_lifecycle() {
    const auto layout = solve(sample_request());
    TouchControlState inactive;
    require(!inactive.pointer_down(0, 0, 0) && inactive.active_pointer_count() == 0,
            "default state has no hit targets");
    TouchControlState state(layout);
    require(!state.pointer_down(42, 0, 0), "down outside controls is ignored");
    require(!state.pointer_move(42, layout.button_a.cx, layout.button_a.cy), "move cannot capture a target");
    require(!state.pointer_up(42) && !state.pointer_cancel(42), "unknown end events ignored");
    require(state.pointer_down(low, layout.button_a.cx, layout.button_a.cy), "A down captures");
    require(!state.pointer_down(low, layout.button_b.cx, layout.button_b.cy), "duplicate down is ignored");
    require(state.snapshot().nes_buttons == kTouchButtonA && state.active_pointer_count() == 1,
            "duplicate down preserves first capture");
    require(state.pointer_down(0, layout.button_a.cx, layout.button_a.cy), "second contact may hold same button");
    require(state.pointer_up(low) && state.nes_button_mask() == kTouchButtonA, "one release leaves other A held");
    require(state.pointer_move(0, layout.button_b.cx, layout.button_b.cy), "captured move is tracked");
    require(state.nes_button_mask() == 0 && state.active_pointer_count() == 1, "drag off A releases without pressing B");
    require(state.pointer_move(0, layout.button_a.cx, layout.button_a.cy) && state.nes_button_mask() == kTouchButtonA,
            "return to the captured target restores A");
    require(state.pointer_down(high, layout.button_b.cx, layout.button_b.cy), "independent B down");
    require(state.pointer_down(2, layout.button_start.x, layout.button_start.y), "start accepts top-left boundary");
    require(state.pointer_down(3, layout.button_select.x, layout.button_select.y), "select accepts top-left boundary");
    require(state.pointer_down(4, layout.button_menu_tactics.x, layout.button_menu_tactics.y),
            "tactics accepts top-left boundary");
    require(state.snapshot().menu_tactics_held && state.snapshot().active_pointer_count == 5 &&
                state.snapshot().nes_buttons == (kTouchButtonA | kTouchButtonB | kTouchButtonStart | kTouchButtonSelect),
            "tactics is independent of the four NES buttons");
    require(state.pointer_cancel(4) && !state.menu_tactics_held() && state.active_pointer_count() == 4,
            "cancel releases only its own capture");
    state.reset();
    require(state.nes_button_mask() == 0 && !state.menu_tactics_held() && state.active_pointer_count() == 0,
            "focus-loss reset clears all contacts");
    require(!state.pointer_move(0, layout.button_a.cx, layout.button_a.cy), "late move after reset stays ignored");
    require(state.pointer_down(0, layout.button_a.cx, layout.button_a.cy), "pointer id can be reused after reset");
    state.set_layout(layout);
    require(state.active_pointer_count() == 0 && state.nes_button_mask() == 0,
            "setting even the same layout discards old captures");
}

void test_multitouch_dpad_and_capacity() {
    const auto layout = solve(sample_request());
    const auto left = layout.dpad.cx - layout.dpad.radius;
    const auto right = layout.dpad.cx + layout.dpad.radius;
    const auto y = layout.dpad.cy;
    TouchControlState state(layout);
    require(state.pointer_down(1, left, y) && state.nes_button_mask() == kTouchButtonLeft, "D-pad left capture");
    require(state.pointer_down(2, right, y) && state.nes_button_mask() == 0, "opposing horizontal captures neutralize");
    require(state.pointer_down(3, layout.button_a.cx, layout.button_a.cy) && state.nes_button_mask() == kTouchButtonA,
            "SOCD preserves independent buttons");
    require(state.pointer_up(2) && state.nes_button_mask() == (kTouchButtonA | kTouchButtonLeft),
            "other direction resumes after release");
    require(state.pointer_move(1, layout.dpad.cx, y - layout.dpad.radius) &&
                state.nes_button_mask() == (kTouchButtonA | kTouchButtonUp), "captured D-pad changes axes");
    require(state.pointer_down(4, layout.dpad.cx, y + layout.dpad.radius) && state.nes_button_mask() == kTouchButtonA,
            "opposing vertical captures neutralize");
    require(state.pointer_cancel(4) && state.nes_button_mask() == (kTouchButtonA | kTouchButtonUp),
            "cancellation recalculates opposite direction");
    const int drag = layout.dpad.radius + 1;
    require(state.pointer_move(1, layout.dpad.cx + drag, y) &&
                state.nes_button_mask() == (kTouchButtonA | kTouchButtonRight), "D-pad remains active outside initial circle");
    const int below_safe = static_cast<int>(layout.safe_area.bottom());
    const IntCircle drag_area{layout.dpad.cx, y, layout.dpad_drag_release_radius};
    require(drag_area.contains(layout.dpad.cx, below_safe), "test point is within drag radius");
    require(state.pointer_move(1, layout.dpad.cx, below_safe) && state.nes_button_mask() == kTouchButtonA,
            "safe-area boundary clips the D-pad drag area");
    require(state.pointer_move(1, high, low) && state.nes_button_mask() == kTouchButtonA,
            "far out-of-bounds D-pad drag is inactive");
    require(state.pointer_move(1, layout.dpad.cx, y) && state.nes_button_mask() == kTouchButtonA,
            "return to D-pad center stays in its deadzone");
    require(state.pointer_move(1, left, y) && state.nes_button_mask() == (kTouchButtonA | kTouchButtonLeft),
            "D-pad re-entry restores input");
    state.reset();
    for (std::size_t slot = 0; slot < kMaxTouchPointers; ++slot) {
        require(state.pointer_down(static_cast<std::int32_t>(slot), layout.button_b.cx, layout.button_b.cy),
                "capacity holds all advertised slots");
    }
    require(!state.pointer_down(50, layout.button_a.cx, layout.button_a.cy) &&
                state.active_pointer_count() == kMaxTouchPointers && state.nes_button_mask() == kTouchButtonB,
            "overflow cannot evict existing captures");
    require(state.pointer_cancel(0) && state.pointer_down(50, layout.button_a.cx, layout.button_a.cy) &&
                state.nes_button_mask() == (kTouchButtonA | kTouchButtonB), "slot can be reused after cancellation");
}

class CommaDecimal final : public std::numpunct<char> {
    char do_decimal_point() const override { return ','; }
};

class TemporaryLocale {
public:
    explicit TemporaryLocale(const std::locale& locale) : previous_(std::locale::global(locale)) {}
    ~TemporaryLocale() { std::locale::global(previous_); }
    TemporaryLocale(const TemporaryLocale&) = delete;
    TemporaryLocale& operator=(const TemporaryLocale&) = delete;

private:
    std::locale previous_;
};

void test_json_roundtrip_and_locale() {
    const TemporaryLocale locale(std::locale(std::locale::classic(), new CommaDecimal));
    const std::array<TouchLayoutPreferences, 4> values{{
        {},
        {0.60f, 0.15f, true, 0.05f, 0.15f},
        {1.50f, 1.00f, false, 0.50f, 0.70f},
        {1.23125648f, 0.71125649f, true, 0.21367812f, 0.49218753f},
    }};
    for (const auto& value : values) {
        std::string json = "previous";
        std::string diagnostic = "stale";
        require(serialize_touch_preferences_json(value, json, &diagnostic), "preferences serialize");
        require(diagnostic.empty() && json.find("\"button_scale\":") != std::string::npos,
                "serializer uses fixed names and clears diagnostics");
        TouchLayoutPreferences parsed{};
        require(deserialize_touch_preferences_json(json, parsed, &diagnostic) && equal_preferences(value, parsed),
                "serializer preserves every float and bool exactly in a comma locale");
        std::string reencoded;
        require(serialize_touch_preferences_json(parsed, reencoded) && reencoded == json,
                "serialization is stable for equal preferences");
    }
    const auto reordered = R"json({
        "dpad_diagonal_threshold" : 3.8e-1,
        "dpad_deadzone" : 2E-1,
        "left_handed_flip" : false,
        "opacity" : 75e-2,
        "\u0062utton_scale" : 1.0
    })json";
    TouchLayoutPreferences parsed;
    require(deserialize_touch_preferences_json(reordered, parsed) && equal_preferences(parsed, {}),
            "JSON key order, escapes, number exponents and legal whitespace are accepted");
}

void test_json_rejections() {
    const TouchLayoutPreferences initial{1.25f, 0.65f, true, 0.22f, 0.44f};
    const std::string_view tail = R"json(,"opacity":0.75,"left_handed_flip":false,"dpad_deadzone":0.2,"dpad_diagonal_threshold":0.38})json";
    auto expect_rejected = [&](std::string_view json) {
        TouchLayoutPreferences parsed = initial;
        std::string diagnostic;
        require(!deserialize_touch_preferences_json(json, parsed, &diagnostic), "malformed preferences reject");
        require(equal_preferences(parsed, initial) && !diagnostic.empty(), "failed parse is atomic and diagnosed");
    };
    for (const auto invalid : {"", "{}", "[]", "null", "{", "\v{}", "{\"button_scale\":1}"}) {
        expect_rejected(invalid);
    }
    for (const auto invalid_number : {"01", "1.", "+1", ".9", "1e", "1e+", "NaN", "Infinity",
                                      "1e99999", "1e-99999", "1.501", "0.59", "\"1\"", "true", "null", "[]"}) {
        std::string json = "{\"button_scale\":";
        json += invalid_number;
        json += tail;
        expect_rejected(json);
    }
    std::string valid = "{\"button_scale\":1";
    valid += tail;
    expect_rejected(valid + " trailing");
    expect_rejected(valid.substr(0, valid.size() - 1) + ",}");
    expect_rejected("{\"button_scale\":1," + valid.substr(1));
    expect_rejected("{\"\\u0062utton_scale\":1," + valid.substr(1));
    expect_rejected("{\"unknown\":1," + valid.substr(1));
    expect_rejected("{\"button_scale\":1,\"opacity\":0.75,\"left_handed_flip\":0,"
                    "\"dpad_deadzone\":0.2,\"dpad_diagonal_threshold\":0.38}");
    std::string nul = valid;
    nul.push_back('\0');
    expect_rejected(nul);
    std::string output = "retained";
    std::string diagnostic;
    auto invalid = initial;
    invalid.opacity = std::numeric_limits<float>::infinity();
    require(!serialize_touch_preferences_json(invalid, output, &diagnostic) &&
                output == "retained" && !diagnostic.empty(), "invalid serialization preserves old string");
    require(!serialize_touch_preferences_json(invalid, output, &output) && output == "retained",
            "aliased diagnostic cannot mutate failed serialized output");
    require(serialize_touch_preferences_json(initial, output, &output) && output.front() == '{',
            "serialized output wins over aliased success diagnostic");
}

}  // namespace

int main() {
    struct Test {
        const char* name;
        void (*run)();
    };
    const Test tests[] = {
        {"geometry extremes", test_geometry_extremes},
        {"responsive safe layouts", test_responsive_layouts},
        {"independent mirroring", test_independent_mirroring},
        {"atomic layout rejection", test_rejection_is_atomic},
        {"D-pad and SOCD", test_dpad_and_socd},
        {"pointer capture lifecycle", test_pointer_capture_lifecycle},
        {"multi-touch capacity and D-pad drag", test_multitouch_dpad_and_capacity},
        {"JSON roundtrip and locale", test_json_roundtrip_and_locale},
        {"atomic JSON rejection", test_json_rejections},
    };

    int passed = 0;
    for (const auto& test : tests) {
        try {
            test.run();
            ++passed;
            std::cout << "PASS " << test.name << '\n';
        } catch (const std::exception& error) {
            std::cerr << "FAIL " << test.name << ": " << error.what() << '\n';
        }
    }
    constexpr int total = static_cast<int>(sizeof(tests) / sizeof(tests[0]));
    std::cout << passed << '/' << total << " touch control groups passed\n";
    return passed == total ? 0 : 1;
}
