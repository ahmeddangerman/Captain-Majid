#pragma once

#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace captain::agy {

// NES-style joypad button bitmask matching the Classic engine shift order
// (A=0x80, B=0x40, Select=0x20, Start=0x10, Up=0x08, Down=0x04, Left=0x02, Right=0x01).
inline constexpr std::uint8_t kTouchButtonRight  = 0x01u;
inline constexpr std::uint8_t kTouchButtonLeft   = 0x02u;
inline constexpr std::uint8_t kTouchButtonDown   = 0x04u;
inline constexpr std::uint8_t kTouchButtonUp     = 0x08u;
inline constexpr std::uint8_t kTouchButtonStart  = 0x10u;
inline constexpr std::uint8_t kTouchButtonSelect = 0x20u;
inline constexpr std::uint8_t kTouchButtonB      = 0x40u;
inline constexpr std::uint8_t kTouchButtonA      = 0x80u;

inline constexpr std::size_t kMaxTouchPointers = 8u;

// Validation bounds for TouchLayoutPreferences.
inline constexpr float kMinTouchButtonScale        = 0.60f;
inline constexpr float kMaxTouchButtonScale        = 1.50f;
inline constexpr float kMinTouchOpacity            = 0.15f;
inline constexpr float kMaxTouchOpacity            = 1.00f;
inline constexpr float kMinTouchDpadDeadzone       = 0.05f;
inline constexpr float kMaxTouchDpadDeadzone       = 0.50f;
inline constexpr float kMinTouchDiagonalThreshold  = 0.15f;
inline constexpr float kMaxTouchDiagonalThreshold  = 0.70f;

// Minimum supported viewport and usable safe-area dimensions (logical pixels).
inline constexpr int kMinTouchViewportWidth  = 240;
inline constexpr int kMinTouchViewportHeight = 200;
inline constexpr int kMinTouchSafeWidth      = 160;
inline constexpr int kMinTouchSafeHeight     = 140;

enum class TouchControlId : std::uint8_t {
    none = 0,
    dpad = 1,
    button_a = 2,
    button_b = 3,
    button_start = 4,
    button_select = 5,
    button_menu_tactics = 6
};

struct IntRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    // Use wide edges so even arbitrary rectangles have exact half-open bounds.
    constexpr std::int64_t right() const noexcept { return static_cast<std::int64_t>(x) + width; }
    constexpr std::int64_t bottom() const noexcept { return static_cast<std::int64_t>(y) + height; }
    constexpr bool empty() const noexcept { return width <= 0 || height <= 0; }

    constexpr bool contains(int px, int py) const noexcept {
        return !empty() && px >= x && px < right() && py >= y && py < bottom();
    }

    constexpr bool contains_rect(const IntRect& other) const noexcept {
        return !empty() && !other.empty() &&
               other.x >= x && other.y >= y &&
               other.right() <= right() && other.bottom() <= bottom();
    }

    constexpr bool intersects(const IntRect& other) const noexcept {
        if (empty() || other.empty()) {
            return false;
        }
        return x < other.right() && right() > other.x &&
               y < other.bottom() && bottom() > other.y;
    }

    constexpr bool operator==(const IntRect& other) const noexcept {
        return x == other.x && y == other.y && width == other.width && height == other.height;
    }

    constexpr bool operator!=(const IntRect& other) const noexcept {
        return !(*this == other);
    }
};

struct IntCircle {
    int cx = 0;
    int cy = 0;
    int radius = 0;

    constexpr bool empty() const noexcept { return radius <= 0; }

    // Returns geometric bounds, or an empty rectangle if its fields cannot fit in int.
    constexpr IntRect bounding_rect() const noexcept {
        const auto left = static_cast<std::int64_t>(cx) - radius;
        const auto top = static_cast<std::int64_t>(cy) - radius;
        if (empty() || radius > INT_MAX / 2 || left < INT_MIN || top < INT_MIN) {
            return IntRect{};
        }
        return IntRect{static_cast<int>(left), static_cast<int>(top), radius * 2, radius * 2};
    }

    constexpr bool contains(int px, int py) const noexcept {
        if (radius <= 0) {
            return false;
        }
        return distance_in_radius(static_cast<std::int64_t>(px) - cx,
                                  static_cast<std::int64_t>(py) - cy, radius, true);
    }

    constexpr bool intersects_circle(const IntCircle& other) const noexcept {
        if (empty() || other.empty()) {
            return false;
        }
        return distance_in_radius(static_cast<std::int64_t>(cx) - other.cx,
                                  static_cast<std::int64_t>(cy) - other.cy,
                                  static_cast<std::int64_t>(radius) + other.radius, false);
    }

    constexpr bool intersects_rect(const IntRect& rect) const noexcept {
        if (empty() || rect.empty()) {
            return false;
        }
        const auto clamped_x = (cx < rect.x) ? rect.x : ((cx > rect.right()) ? rect.right() : cx);
        const auto clamped_y = (cy < rect.y) ? rect.y : ((cy > rect.bottom()) ? rect.bottom() : cy);
        return distance_in_radius(cx - clamped_x, cy - clamped_y, radius, false);
    }

    constexpr bool operator==(const IntCircle& other) const noexcept {
        return cx == other.cx && cy == other.cy && radius == other.radius;
    }

    constexpr bool operator!=(const IntCircle& other) const noexcept {
        return !(*this == other);
    }

private:
    static constexpr bool distance_in_radius(std::int64_t dx, std::int64_t dy, std::int64_t radius,
                                             bool include_boundary) noexcept {
        if (dx < -radius || dx > radius || dy < -radius || dy > radius) {
            return false;
        }
        const auto x = static_cast<std::uint64_t>(dx < 0 ? -dx : dx);
        const auto y = static_cast<std::uint64_t>(dy < 0 ? -dy : dy);
        const auto r = static_cast<std::uint64_t>(radius);
        // Each square fits in uint64_t, even when the sum of the squares would overflow.
        const auto remainder = r * r - x * x;
        return include_boundary ? y * y <= remainder : y * y < remainder;
    }
};

struct SafeAreaInsets {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

struct TouchLayoutPreferences {
    float button_scale = 1.0f;
    float opacity = 0.75f;
    bool left_handed_flip = false;
    float dpad_deadzone = 0.20f;
    float dpad_diagonal_threshold = 0.38f;
};

struct TouchLayoutRequest {
    int viewport_width = 0;
    int viewport_height = 0;
    SafeAreaInsets safe_insets{};
    TouchLayoutPreferences preferences{};
    bool is_rtl = false;
};

struct TouchHudAnchors {
    IntRect scoreboard{};        // Top-center match score & clock bar.
    IntRect primary_status{};    // Top-left in LTR, mirrored to top-right in RTL.
    IntRect secondary_status{};  // Top-right in LTR, mirrored to top-left in RTL.
    IntRect action_prompt{};     // Side prompt anchored to primary side (mirrored in RTL).
    IntRect dialogue_banner{};   // Centered match commentary / dialogue banner.
};

struct TouchLayout {
    IntRect viewport{};
    IntRect safe_area{};
    bool is_landscape = false;
    bool is_rtl = false;
    bool left_handed_flip = false;
    float applied_scale = 1.0f;  // Validated preference. Available space may cap target sizes.
    float applied_opacity = 0.75f;
    float dpad_deadzone = 0.20f;
    float dpad_diagonal_threshold = 0.38f;
    int dpad_drag_release_radius = 0;

    IntCircle dpad{};
    IntCircle button_a{};           // Confirm / Shoot
    IntCircle button_b{};           // Cancel / Pass
    IntRect button_start{};         // Pause / Menu
    IntRect button_select{};        // Fast-Forward / Toggle
    IntRect button_menu_tactics{};  // Menu / Tactics overlay

    TouchHudAnchors hud{};
};

// Mirrors a rectangle through the center of the container, or returns an empty
// rectangle for empty inputs or if the mirrored origin cannot fit in int.
IntRect mirror_rect_horizontal(const IntRect& rect, const IntRect& container) noexcept;

// Validates layout preferences against strict finite/bounds constraints.
bool validate_touch_preferences(const TouchLayoutPreferences& prefs, std::string* error_out = nullptr);

// Fits non-overlapping hit targets and HUD anchors to the inset viewport.
// RTL mirrors side HUD anchors. Handedness independently mirrors every hit target.
// Atomic on failure: out_layout is only modified when this returns true.
bool compute_touch_layout(
    const TouchLayoutRequest& request,
    TouchLayout& out_layout,
    std::string* error_out = nullptr);

// Checks interior overlap of six hit targets and five HUD anchors (tangent edges
// are allowed). Empty targets do not overlap; all must be nonempty for the safe-
// area check. Custom layouts sharing a boundary hit use D-pad, A, B, Start, Select,
// then tactics priority; computed layouts leave margins between all hit targets.
bool touch_layout_has_overlaps(const TouchLayout& layout) noexcept;
bool touch_layout_within_safe_area(const TouchLayout& layout) noexcept;

// Applies neutral SOCD cleaning: simultaneous Left+Right or Up+Down cancel to neutral.
std::uint8_t clean_socd_mask(std::uint8_t raw_mask) noexcept;

// Evaluates an 8-way direction, including points outside the initial circle.
// The radial deadzone includes its boundary. A diagonal requires the smaller
// axis to reach diagonal_threshold times the larger axis. Invalid inputs are neutral.
std::uint8_t evaluate_dpad_direction(
    const IntCircle& dpad,
    float deadzone,
    float diagonal_threshold,
    int px,
    int py) noexcept;

struct TouchControlSnapshot {
    std::uint8_t nes_buttons = 0;
    bool menu_tactics_held = false;
    std::size_t active_pointer_count = 0;
};

struct TouchPointerSlot {
    bool active = false;
    std::int32_t pointer_id = 0;
    int x = 0;
    int y = 0;
    TouchControlId captured_control = TouchControlId::none;
    bool inside_target = false;
};

class TouchControlState {
public:
    TouchControlState() = default;
    explicit TouchControlState(const TouchLayout& layout) noexcept;

    void set_layout(const TouchLayout& layout) noexcept;
    const TouchLayout& layout() const noexcept { return layout_; }

    // A down captures one hit target. Misses, duplicate IDs and overflow are ignored.
    // Moves can leave and re-enter the original target. D-pad drags have a larger
    // radius after capture. Active count includes captures outside their target.
    // An event returns true if it was handled for a captured pointer.
    bool pointer_down(std::int32_t pointer_id, int x, int y) noexcept;
    bool pointer_move(std::int32_t pointer_id, int x, int y) noexcept;
    bool pointer_up(std::int32_t pointer_id) noexcept;
    bool pointer_cancel(std::int32_t pointer_id) noexcept;
    // Use on focus loss. set_layout also discards every existing capture.
    void reset() noexcept;

    TouchControlSnapshot snapshot() const noexcept { return snapshot_; }
    std::uint8_t nes_button_mask() const noexcept { return snapshot_.nes_buttons; }
    bool menu_tactics_held() const noexcept { return snapshot_.menu_tactics_held; }
    std::size_t active_pointer_count() const noexcept { return snapshot_.active_pointer_count; }

private:
    TouchControlId hit_test_control(int x, int y) const noexcept;
    bool is_within_captured_target(TouchControlId control, int x, int y) const noexcept;
    TouchPointerSlot* find_pointer(std::int32_t pointer_id) noexcept;
    void recompute_snapshot() noexcept;

    TouchLayout layout_{};
    std::array<TouchPointerSlot, kMaxTouchPointers> pointers_{};
    TouchControlSnapshot snapshot_{};
};

// Deterministic, locale-independent JSON serialization of TouchLayoutPreferences.
// Atomic on failure: out_json is only modified when this returns true.
bool serialize_touch_preferences_json(
    const TouchLayoutPreferences& prefs,
    std::string& out_json,
    std::string* error_out = nullptr);

// Strict JSON deserialization requires all five fields, in any order, with no
// duplicate or unknown keys. out_prefs is only modified when this returns true.
bool deserialize_touch_preferences_json(
    std::string_view json,
    TouchLayoutPreferences& out_prefs,
    std::string* error_out = nullptr);

} // namespace captain::agy
