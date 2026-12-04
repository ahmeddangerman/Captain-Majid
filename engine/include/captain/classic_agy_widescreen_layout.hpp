#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace captain::agy {

enum class WidescreenLayoutMode : std::uint8_t {
    Classic4x3,
    Widescreen16x9ExpandedPitch,
    Widescreen16x9SideHud
};

enum class CinemaFramingMode : std::uint8_t {
    Framed4x3WithSideArt,
    Panoramic16x9SafeZone
};

struct WidescreenLayoutConfig {
    std::uint32_t format_version = 1;
    WidescreenLayoutMode mode = WidescreenLayoutMode::Classic4x3;
    CinemaFramingMode cinema_mode = CinemaFramingMode::Framed4x3WithSideArt;
    int margin_permille = 20;          // [0, 80], relative to shorter canvas edge.
    int gap_permille = 10;             // [0, 40], relative to shorter canvas edge.
    int scoreboard_permille = 100;     // [60, 200], relative to available height.
    int action_dock_permille = 200;    // [100, 300], relative to available height.
    int radar_permille = 250;          // [150, 400], bottom-row width in row modes.
    int safe_action_permille = 50;     // [0, 150], inset on each cinema-frame edge.
    int safe_title_permille = 100;     // [0, 200], must be >= safe_action_permille.
    int dialogue_permille = 280;       // [150, 400], fraction of safe-title height.
    int portrait_permille = 240;       // [150, 400], fraction of safe-title width.
};

// Half-open pixel rectangles: [x, x + width) x [y, y + height).
// An unavailable side-art region is the canonical empty rectangle {0,0,0,0}.
struct WidescreenRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct WidescreenCinemaLayout {
    WidescreenRect viewport;
    WidescreenRect side_art_left;
    WidescreenRect side_art_right;
    WidescreenRect safe_action;
    WidescreenRect safe_title;
    WidescreenRect dialogue;
    WidescreenRect portrait;
};

struct WidescreenLayout {
    int window_width = 0;
    int window_height = 0;
    WidescreenLayoutMode mode = WidescreenLayoutMode::Classic4x3;
    bool is_rtl = false;
    WidescreenRect content;
    WidescreenRect pitch_viewport;
    WidescreenRect scoreboard_hud;
    WidescreenRect radar_panel;
    WidescreenRect action_menu_dock;
    // Cinema is an alternative scene, not an overlay on the gameplay regions.
    // safe_title is nested in safe_action; dialogue/portrait are disjoint siblings.
    WidescreenCinemaLayout cinema;
};

// Exact 4:3 / 16:9 centered canvas with integral pixel edges. The four gameplay
// regions never overlap. ExpandedPitch uses the wider central row; SideHud keeps
// a 4:3 pitch viewport and stacks all three HUD panels beside it.
// RTL reflects horizontal placement about the content canvas, never pitch rules.
// Throws std::invalid_argument for invalid config, dimensions outside [1,32768],
// or a canvas below 16x12 (Classic) / 64x36 (widescreen). No hidden fallback mode.
WidescreenLayout compute_widescreen_layout(
    int window_w, int window_h, const WidescreenLayoutConfig& config, bool is_rtl);

bool validate_widescreen_layout_config(
    const WidescreenLayoutConfig& config, std::string* error_out = nullptr);

struct WidescreenPitchPoint {
    int x = 48; // Inclusive logical NES pitch bounds: X 48..207, Y 80..175.
    int y = 80;
};

struct WidescreenRational {
    std::int64_t numerator = 0;
    std::int64_t denominator = 1;
};

struct WidescreenScreenPoint {
    WidescreenRational x;
    WidescreenRational y;
};

struct WidescreenPixelPoint {
    int x = 0;
    int y = 0;
};

// A stateless, full-pitch camera centered at logical (127.5,127.5). Uniform scale
// fits all pitch coordinates inside the viewport's inclusive pixel centers.
// A wider viewport exposes more surrounding space without stretching players.
struct WidescreenCamera {
    WidescreenRect viewport;
    WidescreenRational pixels_per_pitch_unit;
};

WidescreenCamera compute_widescreen_camera(const WidescreenLayout& layout);
WidescreenScreenPoint project_pitch_to_screen(
    const WidescreenCamera& camera, WidescreenPitchPoint point);

// Exact inverse: rejects off-grid/out-of-pitch coordinates and preserves out_point
// on failure. Caller-supplied screen fractions require |numerator| <= 2^40 and
// denominator in [1,2^20]. Equivalent unreduced fractions are accepted.
bool unproject_screen_to_pitch(
    const WidescreenCamera& camera, const WidescreenScreenPoint& screen,
    WidescreenPitchPoint& out_point, std::string* error_out = nullptr);

// Rasterization is explicit and lossy (nearest pixel, ties toward positive).
// Small windows cannot provide a one-to-one pixel inverse for every pitch point.
WidescreenPixelPoint round_screen_to_pixel(const WidescreenScreenPoint& screen);
// Mouse/touch picking rounds to the nearest logical point, ties toward positive;
// rejects pixels outside the viewport or full-pitch extent. Atomic on failure.
bool pick_pitch_from_pixel(
    const WidescreenCamera& camera, WidescreenPixelPoint pixel,
    WidescreenPitchPoint& out_point, std::string* error_out = nullptr);

// Geometry utilities only: no original gameplay distance/reach rule is invented.
// The caller supplies the squared reach threshold in unchanged logical units.
std::uint32_t logical_pitch_distance_squared(
    WidescreenPitchPoint from, WidescreenPitchPoint to);
bool logical_defender_reaches(
    WidescreenPitchPoint defender, WidescreenPitchPoint target,
    std::uint32_t reach_squared);

struct AspectInvarianceReport {
    std::size_t pitch_points_checked = 0;
    std::size_t pass_distance_checks = 0;
    std::size_t defender_reach_checks = 0;
};

// Exhausts the 160x96 logical grid through both exact camera inverses and checks
// distances/reach to five anchors. Equality of recovered endpoints also proves
// invariance for any pair and any caller-supplied logical distance/reach rule.
// Requires a Classic4x3 layout followed by either widescreen mode. Atomic report.
bool verify_aspect_invariance(
    const WidescreenLayout& classic_layout, const WidescreenLayout& wide_layout,
    AspectInvarianceReport* out_report = nullptr, std::string* error_out = nullptr);

// Canonical, locale-independent JSON. All 12 fields are mandatory in any order;
// unknown/duplicate fields, unsupported versions, noninteger numbers, and trailing
// data are errors. Schema strings are ASCII; JSON escapes for ASCII are accepted.
// Input is limited to 4096 bytes. out_json/out_config are unchanged on failure.
// error_out is set on failure and cleared on success, except when it aliases
// out_json: diagnostics are then suppressed to preserve the primary output.
bool serialize_widescreen_layout_config_json(
    const WidescreenLayoutConfig& config, std::string& out_json,
    std::string* error_out = nullptr);
bool parse_widescreen_layout_config_json(
    std::string_view json, WidescreenLayoutConfig& out_config,
    std::string* error_out = nullptr);

} // namespace captain::agy
