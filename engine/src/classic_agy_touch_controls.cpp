#include "captain/classic_agy_touch_controls.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace captain::agy {
namespace {

struct PreferenceField {
    std::string_view name;
    float TouchLayoutPreferences::* number;
    float minimum;
    float maximum;
};

constexpr std::array<PreferenceField, 5> kPreferenceFields{{
    {"button_scale", &TouchLayoutPreferences::button_scale, kMinTouchButtonScale, kMaxTouchButtonScale},
    {"opacity", &TouchLayoutPreferences::opacity, kMinTouchOpacity, kMaxTouchOpacity},
    {"left_handed_flip", nullptr, 0.0f, 0.0f},
    {"dpad_deadzone", &TouchLayoutPreferences::dpad_deadzone, kMinTouchDpadDeadzone, kMaxTouchDpadDeadzone},
    {"dpad_diagonal_threshold", &TouchLayoutPreferences::dpad_diagonal_threshold,
     kMinTouchDiagonalThreshold, kMaxTouchDiagonalThreshold},
}};

bool fail(std::string* error_out, std::string_view message) {
    if (error_out != nullptr) {
        error_out->assign(message);
    }
    return false;
}

bool succeed(std::string* error_out) noexcept {
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool within_bounds(float number, float minimum, float maximum) noexcept {
    // Both comparisons are false for NaN. Infinities exceed the finite bounds.
    return number >= minimum && number <= maximum;
}

IntRect centered_rect(const IntRect& area, int y, int width, int height) noexcept {
    return {area.x + (area.width - width) / 2, y, width, height};
}

void mirror_circle(IntCircle& circle, const IntRect& safe) noexcept {
    // The circle center is already inside safe, so this difference fits in int.
    circle.cx = static_cast<int>(safe.right() - (circle.cx - safe.x));
}

void place_controls(TouchLayout& layout) noexcept {
    const IntRect& safe = layout.safe_area;
    const int short_side = std::min(safe.width, safe.height);
    const int margin = std::clamp(short_side / 32, 4, 24);
    const int band_height = std::clamp(short_side / 10, 14, 58);
    const int nominal_radius = std::min(short_side / 7, 112);
    const int scaled_radius = static_cast<int>(static_cast<float>(nominal_radius) * layout.applied_scale + 0.5f);

    // Reserve four bands for the HUD and utility buttons and enough width for
    // all three circles. Bound the requested scale by the available space.
    const int max_radius = std::min((safe.width - 4 * margin - 2) / 6,
                                    (safe.height - 6 * margin - 4 * band_height) / 2);
    const int dpad_radius = std::min(scaled_radius, max_radius);
    const int action_radius = (dpad_radius * 3 + 3) / 4;
    const int right = static_cast<int>(safe.right());
    const int bottom = static_cast<int>(safe.bottom());
    const int circle_y = bottom - margin - dpad_radius;

    layout.dpad = {safe.x + margin + dpad_radius, circle_y, dpad_radius};
    layout.button_a = {right - margin - action_radius, circle_y, action_radius};
    layout.button_b = {right - 2 * margin - 3 * action_radius, circle_y, action_radius};
    layout.dpad_drag_release_radius = dpad_radius + dpad_radius / 2;

    const int utility_y = circle_y - dpad_radius - margin - band_height;
    const int utility_width = std::min(safe.width / 5, 3 * dpad_radius + margin);
    const int utility_step = utility_width + margin;
    layout.button_start = centered_rect(safe, utility_y, utility_width, band_height);
    layout.button_select = {layout.button_start.x - utility_step, utility_y, utility_width, band_height};
    layout.button_menu_tactics = {layout.button_start.x + utility_step, utility_y, utility_width, band_height};
    if (layout.left_handed_flip) {
        mirror_circle(layout.dpad, safe);
        mirror_circle(layout.button_a, safe);
        mirror_circle(layout.button_b, safe);
        layout.button_start = mirror_rect_horizontal(layout.button_start, safe);
        layout.button_select = mirror_rect_horizontal(layout.button_select, safe);
        layout.button_menu_tactics = mirror_rect_horizontal(layout.button_menu_tactics, safe);
    }

    const int hud_y = safe.y + margin;
    const int status_width = safe.width / 4;
    const int prompt_y = hud_y + band_height + margin;
    const int dialogue_y = prompt_y + band_height + margin;
    layout.hud.scoreboard = centered_rect(safe, hud_y, safe.width / 3, band_height);
    layout.hud.primary_status = {safe.x + margin, hud_y, status_width, band_height};
    layout.hud.secondary_status = {right - margin - status_width, hud_y, status_width, band_height};
    layout.hud.action_prompt = {safe.x + margin, prompt_y, safe.width / 3, band_height};
    layout.hud.dialogue_banner = centered_rect(safe, dialogue_y, safe.width - safe.width / 4, band_height);
    if (layout.is_rtl) {
        layout.hud.primary_status = mirror_rect_horizontal(layout.hud.primary_status, safe);
        layout.hud.secondary_status = mirror_rect_horizontal(layout.hud.secondary_status, safe);
        layout.hud.action_prompt = mirror_rect_horizontal(layout.hud.action_prompt, safe);
    }
}

std::array<IntCircle, 3> circle_targets(const TouchLayout& layout) noexcept {
    return {layout.dpad, layout.button_a, layout.button_b};
}

std::array<IntRect, 8> rectangle_targets(const TouchLayout& layout) noexcept {
    return {layout.button_start, layout.button_select, layout.button_menu_tactics,
            layout.hud.scoreboard, layout.hud.primary_status, layout.hud.secondary_status,
            layout.hud.action_prompt, layout.hud.dialogue_banner};
}

constexpr std::array<TouchControlId, 5> kButtonTargets{
    TouchControlId::button_a, TouchControlId::button_b, TouchControlId::button_start,
    TouchControlId::button_select, TouchControlId::button_menu_tactics,
};

constexpr bool is_digit(char value) noexcept {
    return value >= '0' && value <= '9';
}

constexpr int hex_digit(char value) noexcept {
    if (is_digit(value)) {
        return value - '0';
    }
    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }
    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }
    return -1;
}

// A scanner for the versionless preference object. Values are limited to its
// four numbers and one bool, and the known keys need only ASCII code points.
class PreferenceJson {
public:
    explicit PreferenceJson(std::string_view input) noexcept : input_(input) {}

    bool consume(char expected) noexcept {
        skip_space();
        return take(expected);
    }

    bool at_end() noexcept {
        skip_space();
        return cursor_ == input_.size();
    }

    bool read_key(std::string_view& key) noexcept {
        if (!consume('"')) {
            return false;
        }
        std::size_t length = 0;
        while (!take('"')) {
            if (length == key_buffer_.size() || cursor_ == input_.size()) {
                return false;
            }
            char character = input_[cursor_++];
            if (character == '\\') {
                if (!take('u') || !read_ascii_escape(character)) {
                    return false;
                }
            }
            if (static_cast<unsigned char>(character) < 0x20u || static_cast<unsigned char>(character) > 0x7fu) {
                return false;
            }
            key_buffer_[length++] = character;
        }
        key = std::string_view(key_buffer_.data(), length);
        return true;
    }

    bool read_bool(bool& value) noexcept {
        skip_space();
        const bool is_true = peek() == 't';
        const std::string_view keyword = is_true ? "true" : "false";
        if (input_.substr(cursor_, keyword.size()) != keyword) {
            return false;
        }
        cursor_ += keyword.size();
        value = is_true;
        return true;
    }

    bool read_number(float& value) {
        skip_space();
        const auto start = cursor_;
        take('-');
        if (!take('0') && !take_digits()) {
            return false;
        }
        if (take('.') && !take_digits()) {
            return false;
        }
        if (take('e') || take('E')) {
            if (!take('+')) {
                take('-');
            }
            if (!take_digits()) {
                return false;
            }
        }
        std::istringstream number{std::string(input_.substr(start, cursor_ - start))};
        number.imbue(std::locale::classic());
        return (number >> value) && number.eof();
    }

private:
    char peek() const noexcept {
        return cursor_ < input_.size() ? input_[cursor_] : '\0';
    }

    bool take(char expected) noexcept {
        if (peek() != expected) {
            return false;
        }
        ++cursor_;
        return true;
    }

    bool take_digits() noexcept {
        const auto start = cursor_;
        while (is_digit(peek())) {
            ++cursor_;
        }
        return cursor_ != start;
    }

    void skip_space() noexcept {
        while (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r') {
            ++cursor_;
        }
    }

    bool read_ascii_escape(char& character) noexcept {
        int code_point = 0;
        for (int index = 0; index < 4; ++index) {
            const int digit = hex_digit(peek());
            if (digit < 0) {
                return false;
            }
            ++cursor_;
            code_point = code_point * 16 + digit;
        }
        if (code_point > 0x7f) {
            return false;
        }
        character = static_cast<char>(code_point);
        return true;
    }

    std::string_view input_;
    std::size_t cursor_ = 0;
    std::array<char, std::string_view("dpad_diagonal_threshold").size()> key_buffer_{};
};

}  // namespace

IntRect mirror_rect_horizontal(const IntRect& rect, const IntRect& container) noexcept {
    if (rect.empty() || container.empty()) {
        return {};
    }
    const auto x = container.x + container.right() - rect.right();
    if (x < INT_MIN || x > INT_MAX) {
        return {};
    }
    return {static_cast<int>(x), rect.y, rect.width, rect.height};
}

bool validate_touch_preferences(const TouchLayoutPreferences& prefs, std::string* error_out) {
    for (const auto& field : kPreferenceFields) {
        if (field.number != nullptr && !within_bounds(prefs.*field.number, field.minimum, field.maximum)) {
            if (error_out != nullptr) {
                error_out->assign(field.name);
                error_out->append(" is outside its supported range");
            }
            return false;
        }
    }
    return succeed(error_out);
}

bool compute_touch_layout(const TouchLayoutRequest& request, TouchLayout& out_layout, std::string* error_out) {
    if (request.viewport_width < kMinTouchViewportWidth || request.viewport_height < kMinTouchViewportHeight) {
        return fail(error_out, "Touch viewport is below the minimum size");
    }
    const auto& insets = request.safe_insets;
    if (insets.left < 0 || insets.right < 0 || insets.top < 0 || insets.bottom < 0) {
        return fail(error_out, "Touch safe-area insets must be nonnegative");
    }
    const auto width = static_cast<std::int64_t>(request.viewport_width) - insets.left - insets.right;
    const auto height = static_cast<std::int64_t>(request.viewport_height) - insets.top - insets.bottom;
    if (width < kMinTouchSafeWidth || height < kMinTouchSafeHeight) {
        return fail(error_out, "Touch safe area is below the minimum size");
    }
    if (!validate_touch_preferences(request.preferences, error_out)) {
        return false;
    }

    TouchLayout layout{};
    layout.viewport = {0, 0, request.viewport_width, request.viewport_height};
    layout.safe_area = {insets.left, insets.top, static_cast<int>(width), static_cast<int>(height)};
    layout.is_landscape = request.viewport_width >= request.viewport_height;
    layout.is_rtl = request.is_rtl;
    layout.left_handed_flip = request.preferences.left_handed_flip;
    layout.applied_scale = request.preferences.button_scale;
    layout.applied_opacity = request.preferences.opacity;
    layout.dpad_deadzone = request.preferences.dpad_deadzone;
    layout.dpad_diagonal_threshold = request.preferences.dpad_diagonal_threshold;
    place_controls(layout);
    if (!touch_layout_within_safe_area(layout) || touch_layout_has_overlaps(layout)) {
        return fail(error_out, "Touch targets could not be fitted inside the safe area");
    }
    out_layout = layout;
    return true;
}

bool touch_layout_has_overlaps(const TouchLayout& layout) noexcept {
    const auto circles = circle_targets(layout);
    const auto rectangles = rectangle_targets(layout);
    for (std::size_t first = 0; first < circles.size(); ++first) {
        for (std::size_t second = first + 1; second < circles.size(); ++second) {
            if (circles[first].intersects_circle(circles[second])) {
                return true;
            }
        }
        for (const auto& rect : rectangles) {
            if (circles[first].intersects_rect(rect)) {
                return true;
            }
        }
    }
    for (std::size_t first = 0; first < rectangles.size(); ++first) {
        for (std::size_t second = first + 1; second < rectangles.size(); ++second) {
            if (rectangles[first].intersects(rectangles[second])) {
                return true;
            }
        }
    }
    return false;
}

bool touch_layout_within_safe_area(const TouchLayout& layout) noexcept {
    const auto& safe = layout.safe_area;
    for (const auto& circle : circle_targets(layout)) {
        const auto x = static_cast<std::int64_t>(circle.cx);
        const auto y = static_cast<std::int64_t>(circle.cy);
        const int radius = circle.radius;
        if (circle.empty() || x - radius < safe.x || x + radius >= safe.right() ||
            y - radius < safe.y || y + radius >= safe.bottom()) {
            return false;
        }
    }
    for (const auto& rect : rectangle_targets(layout)) {
        if (!safe.contains_rect(rect)) {
            return false;
        }
    }
    return true;
}

std::uint8_t clean_socd_mask(std::uint8_t raw_mask) noexcept {
    constexpr int horizontal = kTouchButtonLeft | kTouchButtonRight;
    constexpr int vertical = kTouchButtonUp | kTouchButtonDown;
    if ((raw_mask & horizontal) == horizontal) {
        raw_mask &= static_cast<std::uint8_t>(~horizontal);
    }
    if ((raw_mask & vertical) == vertical) {
        raw_mask &= static_cast<std::uint8_t>(~vertical);
    }
    return raw_mask;
}

std::uint8_t evaluate_dpad_direction(
    const IntCircle& dpad, float deadzone, float diagonal_threshold, int px, int py) noexcept {
    if (dpad.empty() || !within_bounds(deadzone, kMinTouchDpadDeadzone, kMaxTouchDpadDeadzone) ||
        !within_bounds(diagonal_threshold, kMinTouchDiagonalThreshold, kMaxTouchDiagonalThreshold)) {
        return 0;
    }
    const double dx = static_cast<double>(px) - dpad.cx;
    const double dy = static_cast<double>(py) - dpad.cy;
    const double deadzone_radius = static_cast<double>(deadzone) * dpad.radius;
    if (dx * dx + dy * dy <= deadzone_radius * deadzone_radius) {
        return 0;
    }
    const double x = std::abs(dx);
    const double y = std::abs(dy);
    const std::uint8_t horizontal = dx < 0.0 ? kTouchButtonLeft : kTouchButtonRight;
    const std::uint8_t vertical = dy < 0.0 ? kTouchButtonUp : kTouchButtonDown;
    if (std::min(x, y) >= std::max(x, y) * diagonal_threshold) {
        return static_cast<std::uint8_t>(horizontal | vertical);
    }
    return x > y ? horizontal : vertical;
}

TouchControlState::TouchControlState(const TouchLayout& layout) noexcept : layout_(layout) {}

void TouchControlState::set_layout(const TouchLayout& layout) noexcept {
    layout_ = layout;
    reset();
}

TouchControlId TouchControlState::hit_test_control(int x, int y) const noexcept {
    if (!layout_.safe_area.contains(x, y)) {
        return TouchControlId::none;
    }
    if (layout_.dpad.contains(x, y)) {
        return TouchControlId::dpad;
    }
    for (const auto button : kButtonTargets) {
        if (is_within_captured_target(button, x, y)) {
            return button;
        }
    }
    return TouchControlId::none;
}

bool TouchControlState::is_within_captured_target(TouchControlId control, int x, int y) const noexcept {
    if (!layout_.safe_area.contains(x, y)) {
        return false;
    }
    switch (control) {
    case TouchControlId::dpad: {
        auto drag_area = layout_.dpad;
        drag_area.radius = std::max(drag_area.radius, layout_.dpad_drag_release_radius);
        return drag_area.contains(x, y);
    }
    case TouchControlId::button_a:
        return layout_.button_a.contains(x, y);
    case TouchControlId::button_b:
        return layout_.button_b.contains(x, y);
    case TouchControlId::button_start:
        return layout_.button_start.contains(x, y);
    case TouchControlId::button_select:
        return layout_.button_select.contains(x, y);
    case TouchControlId::button_menu_tactics:
        return layout_.button_menu_tactics.contains(x, y);
    case TouchControlId::none:
        return false;
    }
    return false;
}

TouchPointerSlot* TouchControlState::find_pointer(std::int32_t pointer_id) noexcept {
    for (auto& pointer : pointers_) {
        if (pointer.active && pointer.pointer_id == pointer_id) {
            return &pointer;
        }
    }
    return nullptr;
}

bool TouchControlState::pointer_down(std::int32_t pointer_id, int x, int y) noexcept {
    if (find_pointer(pointer_id) != nullptr) {
        return false;
    }
    const auto captured = hit_test_control(x, y);
    if (captured == TouchControlId::none) {
        return false;
    }
    for (auto& pointer : pointers_) {
        if (!pointer.active) {
            pointer = {true, pointer_id, x, y, captured, true};
            recompute_snapshot();
            return true;
        }
    }
    return false;
}

bool TouchControlState::pointer_move(std::int32_t pointer_id, int x, int y) noexcept {
    auto* pointer = find_pointer(pointer_id);
    if (pointer == nullptr) {
        return false;
    }
    pointer->x = x;
    pointer->y = y;
    pointer->inside_target = is_within_captured_target(pointer->captured_control, x, y);
    recompute_snapshot();
    return true;
}

bool TouchControlState::pointer_up(std::int32_t pointer_id) noexcept {
    auto* pointer = find_pointer(pointer_id);
    if (pointer == nullptr) {
        return false;
    }
    *pointer = {};
    recompute_snapshot();
    return true;
}

bool TouchControlState::pointer_cancel(std::int32_t pointer_id) noexcept {
    return pointer_up(pointer_id);
}

void TouchControlState::reset() noexcept {
    pointers_ = {};
    snapshot_ = {};
}

void TouchControlState::recompute_snapshot() noexcept {
    TouchControlSnapshot snapshot{};
    for (const auto& pointer : pointers_) {
        if (!pointer.active) {
            continue;
        }
        ++snapshot.active_pointer_count;
        if (!pointer.inside_target) {
            continue;
        }
        switch (pointer.captured_control) {
        case TouchControlId::dpad:
            snapshot.nes_buttons |= evaluate_dpad_direction(
                layout_.dpad, layout_.dpad_deadzone, layout_.dpad_diagonal_threshold, pointer.x, pointer.y);
            break;
        case TouchControlId::button_a:
            snapshot.nes_buttons |= kTouchButtonA;
            break;
        case TouchControlId::button_b:
            snapshot.nes_buttons |= kTouchButtonB;
            break;
        case TouchControlId::button_start:
            snapshot.nes_buttons |= kTouchButtonStart;
            break;
        case TouchControlId::button_select:
            snapshot.nes_buttons |= kTouchButtonSelect;
            break;
        case TouchControlId::button_menu_tactics:
            snapshot.menu_tactics_held = true;
            break;
        case TouchControlId::none:
            break;
        }
    }
    snapshot.nes_buttons = clean_socd_mask(snapshot.nes_buttons);
    snapshot_ = snapshot;
}

bool serialize_touch_preferences_json(
    const TouchLayoutPreferences& prefs, std::string& out_json, std::string* error_out) {
    // If the caller aliases the two output arguments, preserve the JSON contract.
    if (error_out == &out_json) {
        error_out = nullptr;
    }
    if (!validate_touch_preferences(prefs, error_out)) {
        return false;
    }
    std::ostringstream json;
    json.imbue(std::locale::classic());
    json << std::setprecision(std::numeric_limits<float>::max_digits10) << '{';
    for (const auto& field : kPreferenceFields) {
        if (&field != &kPreferenceFields.front()) {
            json << ',';
        }
        json << '"' << field.name << "\":";
        if (field.number == nullptr) {
            json << (prefs.left_handed_flip ? "true" : "false");
        } else {
            json << prefs.*field.number;
        }
    }
    json << '}';
    if (!json) {
        return fail(error_out, "Could not encode touch preferences");
    }
    out_json = json.str();
    return true;
}

bool deserialize_touch_preferences_json(
    std::string_view json, TouchLayoutPreferences& out_prefs, std::string* error_out) {
    PreferenceJson reader(json);
    if (!reader.consume('{')) {
        return fail(error_out, "Touch preferences must be a JSON object");
    }

    TouchLayoutPreferences prefs{};
    std::array<bool, kPreferenceFields.size()> seen{};
    if (!reader.consume('}')) {
        do {
            std::string_view key;
            if (!reader.read_key(key) || !reader.consume(':')) {
                return fail(error_out, "Invalid touch preference member");
            }
            const auto match = std::find_if(kPreferenceFields.begin(), kPreferenceFields.end(),
                                            [key](const PreferenceField& field) { return key == field.name; });
            if (match == kPreferenceFields.end()) {
                return fail(error_out, "Unknown touch preference member");
            }
            const auto index = static_cast<std::size_t>(match - kPreferenceFields.begin());
            if (seen[index]) {
                return fail(error_out, "Duplicate touch preference member");
            }
            seen[index] = true;
            const bool valid = match->number == nullptr ? reader.read_bool(prefs.left_handed_flip)
                                                        : reader.read_number(prefs.*match->number);
            if (!valid) {
                return fail(error_out, "Invalid touch preference value");
            }
        } while (reader.consume(','));
        if (!reader.consume('}')) {
            return fail(error_out, "Invalid touch preference object ending");
        }
    }
    if (!reader.at_end()) {
        return fail(error_out, "Unexpected content after touch preferences");
    }
    if (std::find(seen.begin(), seen.end(), false) != seen.end()) {
        return fail(error_out, "Touch preference object is missing a required member");
    }
    if (!validate_touch_preferences(prefs, error_out)) {
        return false;
    }
    out_prefs = prefs;
    return true;
}

}  // namespace captain::agy
