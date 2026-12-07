#include "captain/classic_agy_widescreen_layout.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace captain::agy;

std::size_t checks = 0;
int groups = 0;

void check(bool condition, const char* expression, int line) {
    ++checks;
    if (!condition) {
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
        std::exit(EXIT_FAILURE);
    }
}

#define CHECK(expression) check((expression), #expression, __LINE__)

template <typename Function>
void throws_invalid(Function function, int line) {
    bool caught = false;
    try {
        function();
    } catch (const std::invalid_argument&) {
        caught = true;
    }
    check(caught, "expected std::invalid_argument", line);
}

#define THROWS(expression) throws_invalid([&]() { (void)(expression); }, __LINE__)

constexpr std::array<WidescreenLayoutMode, 3> modes{{
    WidescreenLayoutMode::Classic4x3,
    WidescreenLayoutMode::Widescreen16x9ExpandedPitch,
    WidescreenLayoutMode::Widescreen16x9SideHud
}};
constexpr std::array<CinemaFramingMode, 2> cinema_modes{{
    CinemaFramingMode::Framed4x3WithSideArt, CinemaFramingMode::Panoramic16x9SafeZone
}};

bool same(WidescreenRect a, WidescreenRect b) noexcept {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

bool same(WidescreenPitchPoint a, WidescreenPitchPoint b) noexcept {
    return a.x == b.x && a.y == b.y;
}

bool contains(WidescreenRect outer, WidescreenRect inner) noexcept {
    return inner.width > 0 && inner.height > 0 && inner.x >= outer.x && inner.y >= outer.y
        && inner.x + inner.width <= outer.x + outer.width
        && inner.y + inner.height <= outer.y + outer.height;
}

bool overlaps(WidescreenRect a, WidescreenRect b) noexcept {
    return a.width > 0 && a.height > 0 && b.width > 0 && b.height > 0
        && a.x < b.x + b.width && b.x < a.x + a.width
        && a.y < b.y + b.height && b.y < a.y + a.height;
}

bool reflected(WidescreenRect a, WidescreenRect b, WidescreenRect canvas) noexcept {
    return b.x == 2 * canvas.x + canvas.width - a.x - a.width
        && a.y == b.y && a.width == b.width && a.height == b.height;
}

bool equal_fraction(WidescreenRational a, WidescreenRational b) noexcept {
    return a.numerator * b.denominator == b.numerator * a.denominator;
}

std::string json_of(const WidescreenLayoutConfig& config) {
    std::string result;
    CHECK(serialize_widescreen_layout_config_json(config, result));
    return result;
}

std::string replace_once(std::string source, std::string_view old_text, std::string_view new_text) {
    const auto position = source.find(old_text);
    CHECK(position != std::string::npos);
    source.replace(position, old_text.size(), new_text);
    return source;
}

void check_geometry(const WidescreenLayout& layout, const WidescreenLayoutConfig& config) {
    const WidescreenRect window{0, 0, layout.window_width, layout.window_height};
    CHECK(contains(window, layout.content));
    const bool classic = config.mode == WidescreenLayoutMode::Classic4x3;
    CHECK(layout.content.width * (classic ? 3 : 9) == layout.content.height * (classic ? 4 : 16));
    CHECK(layout.content.x == (layout.window_width - layout.content.width) / 2);
    CHECK(layout.content.y == (layout.window_height - layout.content.height) / 2);
    CHECK(layout.mode == config.mode);
    const std::array<WidescreenRect, 4> regions{{
        layout.pitch_viewport, layout.scoreboard_hud, layout.radar_panel, layout.action_menu_dock
    }};
    for (std::size_t index = 0; index < regions.size(); ++index) {
        CHECK(contains(layout.content, regions[index]));
        for (std::size_t other = index + 1; other < regions.size(); ++other) {
            CHECK(!overlaps(regions[index], regions[other]));
        }
    }
    if (config.mode == WidescreenLayoutMode::Widescreen16x9SideHud) {
        CHECK(layout.pitch_viewport.width * 3 == layout.pitch_viewport.height * 4);
        CHECK(layout.scoreboard_hud.x == layout.radar_panel.x);
        CHECK(layout.scoreboard_hud.x == layout.action_menu_dock.x);
        CHECK(layout.scoreboard_hud.width == layout.radar_panel.width);
        CHECK(layout.scoreboard_hud.width == layout.action_menu_dock.width);
    }
    const auto& cinema = layout.cinema;
    CHECK(contains(layout.content, cinema.viewport));
    const bool framed = config.cinema_mode == CinemaFramingMode::Framed4x3WithSideArt;
    CHECK(cinema.viewport.width * (framed ? 3 : 9) == cinema.viewport.height * (framed ? 4 : 16));
    CHECK(contains(cinema.viewport, cinema.safe_action));
    CHECK(contains(cinema.safe_action, cinema.safe_title));
    CHECK(contains(cinema.safe_title, cinema.portrait));
    CHECK(contains(cinema.safe_title, cinema.dialogue));
    CHECK(!overlaps(cinema.portrait, cinema.dialogue));
    if (framed && !classic) {
        CHECK(contains(layout.content, cinema.side_art_left));
        CHECK(contains(layout.content, cinema.side_art_right));
        CHECK(!overlaps(cinema.side_art_left, cinema.viewport));
        CHECK(!overlaps(cinema.side_art_right, cinema.viewport));
        CHECK(!overlaps(cinema.side_art_left, cinema.side_art_right));
        CHECK(cinema.side_art_left.width + cinema.viewport.width + cinema.side_art_right.width
            == layout.content.width);
    } else {
        CHECK(same(cinema.side_art_left, {}));
        CHECK(same(cinema.side_art_right, {}));
    }
}

void test_classic_known_rectangles() {
    ++groups;
    const WidescreenLayoutConfig config;
    std::string error = "stale";
    CHECK(validate_widescreen_layout_config(config, &error));
    CHECK(error.empty());
    const auto layout = compute_widescreen_layout(640, 480, config, false);
    CHECK(same(layout.content, {0, 0, 640, 480}));
    CHECK(same(layout.scoreboard_hud, {9, 9, 622, 46}));
    CHECK(same(layout.pitch_viewport, {9, 59, 622, 316}));
    CHECK(same(layout.radar_panel, {9, 379, 155, 92}));
    CHECK(same(layout.action_menu_dock, {168, 379, 463, 92}));
    CHECK(!layout.is_rtl);
    check_geometry(layout, config);
    const auto wide_window = compute_widescreen_layout(1280, 720, config, false);
    CHECK(same(wide_window.content, {160, 0, 960, 720}));
    check_geometry(wide_window, config);
}

void test_widescreen_known_rectangles() {
    ++groups;
    WidescreenLayoutConfig config;
    config.mode = WidescreenLayoutMode::Widescreen16x9ExpandedPitch;
    const auto expanded = compute_widescreen_layout(1280, 720, config, false);
    CHECK(same(expanded.content, {0, 0, 1280, 720}));
    CHECK(same(expanded.scoreboard_hud, {14, 14, 1252, 69}));
    CHECK(same(expanded.pitch_viewport, {14, 90, 1252, 471}));
    CHECK(same(expanded.radar_panel, {14, 568, 313, 138}));
    CHECK(same(expanded.action_menu_dock, {334, 568, 932, 138}));
    check_geometry(expanded, config);
    config.mode = WidescreenLayoutMode::Widescreen16x9SideHud;
    const auto side = compute_widescreen_layout(1280, 720, config, false);
    CHECK(same(side.pitch_viewport, {14, 15, 920, 690}));
    CHECK(same(side.scoreboard_hud, {941, 14, 325, 69}));
    CHECK(same(side.radar_panel, {941, 90, 325, 471}));
    CHECK(same(side.action_menu_dock, {941, 568, 325, 138}));
    check_geometry(side, config);
}

void test_ultrawide_and_portrait() {
    ++groups;
    WidescreenLayoutConfig config;
    config.mode = WidescreenLayoutMode::Widescreen16x9ExpandedPitch;
    const auto ultrawide = compute_widescreen_layout(2520, 1080, config, false); // Exactly 21:9.
    CHECK(same(ultrawide.content, {300, 0, 1920, 1080}));
    check_geometry(ultrawide, config);
    const auto portrait = compute_widescreen_layout(721, 1283, config, false);
    CHECK(same(portrait.content, {0, 439, 720, 405}));
    check_geometry(portrait, config);
    config.mode = WidescreenLayoutMode::Classic4x3;
    CHECK(same(compute_widescreen_layout(2520, 1080, config, false).content,
               {540, 0, 1440, 1080}));
}

void test_minimum_and_invalid_windows() {
    ++groups;
    WidescreenLayoutConfig config;
    for (const auto mode : modes) {
        config.mode = mode;
        const bool classic = mode == WidescreenLayoutMode::Classic4x3;
        const int min_w = classic ? 16 : 64;
        const int min_h = classic ? 12 : 36;
        check_geometry(compute_widescreen_layout(min_w, min_h, config, false), config);
        check_geometry(compute_widescreen_layout(320, 180, config, false), config);
        THROWS(compute_widescreen_layout(min_w - 1, min_h, config, false));
        THROWS(compute_widescreen_layout(min_w, min_h - 1, config, false));
        THROWS(compute_widescreen_layout(1, 1, config, false));
        THROWS(compute_widescreen_layout(0, 720, config, false));
        THROWS(compute_widescreen_layout(1280, -1, config, false));
        THROWS(compute_widescreen_layout(32769, 720, config, false));
        THROWS(compute_widescreen_layout(1280, (std::numeric_limits<int>::max)(), config, false));
        THROWS(compute_widescreen_layout((std::numeric_limits<int>::min)(), 720, config, false));
        check_geometry(compute_widescreen_layout(32768, 32768, config, true), config);
    }
}

void test_rtl_mirroring() {
    ++groups;
    for (const auto mode : modes) {
        for (const auto cinema_mode : cinema_modes) {
            WidescreenLayoutConfig config;
            config.mode = mode;
            config.cinema_mode = cinema_mode;
            const auto ltr = compute_widescreen_layout(1283, 725, config, false);
            const auto rtl = compute_widescreen_layout(1283, 725, config, true);
            CHECK(rtl.is_rtl);
            CHECK(same(ltr.content, rtl.content));
            CHECK(reflected(ltr.pitch_viewport, rtl.pitch_viewport, ltr.content));
            CHECK(reflected(ltr.scoreboard_hud, rtl.scoreboard_hud, ltr.content));
            CHECK(reflected(ltr.radar_panel, rtl.radar_panel, ltr.content));
            CHECK(reflected(ltr.action_menu_dock, rtl.action_menu_dock, ltr.content));
            CHECK(reflected(ltr.cinema.portrait, rtl.cinema.portrait, ltr.content));
            CHECK(reflected(ltr.cinema.dialogue, rtl.cinema.dialogue, ltr.content));
            CHECK(same(ltr.cinema.viewport, rtl.cinema.viewport));
            CHECK(same(ltr.cinema.safe_action, rtl.cinema.safe_action));
            CHECK(same(ltr.cinema.safe_title, rtl.cinema.safe_title));
            check_geometry(rtl, config);
            const auto camera = compute_widescreen_camera(rtl);
            const auto left = project_pitch_to_screen(camera, {48, 128});
            const auto right = project_pitch_to_screen(camera, {207, 128});
            CHECK(left.x.numerator * right.x.denominator < right.x.numerator * left.x.denominator);
        }
    }
}

void test_cinema_known_safe_zones() {
    ++groups;
    WidescreenLayoutConfig config;
    config.mode = WidescreenLayoutMode::Widescreen16x9ExpandedPitch;
    auto layout = compute_widescreen_layout(1280, 720, config, false);
    CHECK(same(layout.cinema.viewport, {160, 0, 960, 720}));
    CHECK(same(layout.cinema.side_art_left, {0, 0, 160, 720}));
    CHECK(same(layout.cinema.side_art_right, {1120, 0, 160, 720}));
    CHECK(same(layout.cinema.safe_action, {208, 36, 864, 648}));
    CHECK(same(layout.cinema.safe_title, {256, 72, 768, 576}));
    CHECK(same(layout.cinema.portrait, {256, 487, 184, 161}));
    CHECK(same(layout.cinema.dialogue, {447, 487, 577, 161}));
    config.cinema_mode = CinemaFramingMode::Panoramic16x9SafeZone;
    layout = compute_widescreen_layout(1280, 720, config, false);
    CHECK(same(layout.cinema.viewport, {0, 0, 1280, 720}));
    CHECK(same(layout.cinema.safe_title, {128, 72, 1024, 576}));
    check_geometry(layout, config);
    config.mode = WidescreenLayoutMode::Classic4x3;
    layout = compute_widescreen_layout(640, 480, config, false);
    CHECK(same(layout.cinema.viewport, {0, 60, 640, 360}));
    CHECK(same(layout.cinema.safe_title, {64, 96, 512, 288}));
    check_geometry(layout, config);
}

void test_configuration_envelope() {
    ++groups;
    const std::array<WidescreenPixelPoint, 8> windows{{
        {64, 36}, {65, 37}, {113, 67}, {320, 180}, {641, 481},
        {1283, 725}, {2520, 1080}, {32768, 32768}
    }};
    // Exercise every low/high corner of the nine numeric parameters, excluding
    // only safe-title < safe-action. Independent rectangle checks, not snapshots.
    for (unsigned int mask = 0; mask < 512; ++mask) {
        WidescreenLayoutConfig config;
        config.margin_permille = (mask & 1U) != 0 ? 80 : 0;
        config.gap_permille = (mask & 2U) != 0 ? 40 : 0;
        config.scoreboard_permille = (mask & 4U) != 0 ? 200 : 60;
        config.action_dock_permille = (mask & 8U) != 0 ? 300 : 100;
        config.radar_permille = (mask & 16U) != 0 ? 400 : 150;
        config.safe_action_permille = (mask & 32U) != 0 ? 150 : 0;
        config.safe_title_permille = (mask & 64U) != 0 ? 200 : config.safe_action_permille;
        config.dialogue_permille = (mask & 128U) != 0 ? 400 : 150;
        config.portrait_permille = (mask & 256U) != 0 ? 400 : 150;
        for (const auto mode : modes) {
            config.mode = mode;
            for (const auto cinema_mode : cinema_modes) {
                config.cinema_mode = cinema_mode;
                for (const auto window : windows) {
                    check_geometry(compute_widescreen_layout(window.x, window.y, config,
                        (mask & 1U) != 0), config);
                }
            }
        }
    }
}

void test_camera_analytic_values() {
    ++groups;
    WidescreenLayout layout;
    layout.window_width = 160;
    layout.window_height = 96;
    layout.pitch_viewport = {0, 0, 160, 96};
    const auto camera = compute_widescreen_camera(layout);
    CHECK(equal_fraction(camera.pixels_per_pitch_unit, {1, 1}));
    const auto start = project_pitch_to_screen(camera, {48, 80});
    const auto finish = project_pitch_to_screen(camera, {207, 175});
    CHECK(equal_fraction(start.x, {0, 1}) && equal_fraction(start.y, {0, 1}));
    CHECK(equal_fraction(finish.x, {159, 1}) && equal_fraction(finish.y, {95, 1}));
    const auto middle = project_pitch_to_screen(camera, {128, 128});
    CHECK(equal_fraction(middle.x, {80, 1}) && equal_fraction(middle.y, {48, 1}));
    layout.window_width = 340;
    layout.window_height = 220;
    layout.pitch_viewport = {10, 20, 319, 191};
    const auto scaled = compute_widescreen_camera(layout);
    CHECK(equal_fraction(scaled.pixels_per_pitch_unit, {2, 1}));
    const auto scaled_start = project_pitch_to_screen(scaled, {48, 80});
    CHECK(equal_fraction(scaled_start.x, {10, 1}) && equal_fraction(scaled_start.y, {20, 1}));
    const auto a = project_pitch_to_screen(scaled, {128, 128});
    const auto dx = project_pitch_to_screen(scaled, {129, 128});
    const auto dy = project_pitch_to_screen(scaled, {128, 129});
    CHECK(equal_fraction({dx.x.numerator * a.x.denominator - a.x.numerator * dx.x.denominator,
                           dx.x.denominator * a.x.denominator}, {2, 1}));
    CHECK(equal_fraction({dy.y.numerator * a.y.denominator - a.y.numerator * dy.y.denominator,
                           dy.y.denominator * a.y.denominator}, {2, 1}));
}

void test_full_grid_exact_projection() {
    ++groups;
    const std::array<WidescreenPixelPoint, 4> windows{{{64, 36}, {1283, 725}, {2520, 1080}, {32768, 32768}}};
    for (const auto mode : modes) {
        WidescreenLayoutConfig config;
        config.mode = mode;
        for (const auto window : windows) {
            for (const bool rtl : {false, true}) {
                const auto layout = compute_widescreen_layout(window.x, window.y, config, rtl);
                const auto camera = compute_widescreen_camera(layout);
                for (int y = 80; y <= 175; ++y) {
                    for (int x = 48; x <= 207; ++x) {
                        const WidescreenPitchPoint original{x, y};
                        auto screen = project_pitch_to_screen(camera, original);
                        const auto viewport = camera.viewport;
                        CHECK(screen.x.numerator >= viewport.x * screen.x.denominator);
                        CHECK(screen.x.numerator <= (viewport.x + viewport.width - 1) * screen.x.denominator);
                        CHECK(screen.y.numerator >= viewport.y * screen.y.denominator);
                        CHECK(screen.y.numerator <= (viewport.y + viewport.height - 1) * screen.y.denominator);
                        // Deliberately send unreduced fractions to the public inverse.
                        screen.x.numerator *= 2;
                        screen.x.denominator *= 2;
                        WidescreenPitchPoint recovered;
                        CHECK(unproject_screen_to_pitch(camera, screen, recovered));
                        CHECK(same(original, recovered));
                        const auto raster = round_screen_to_pixel(screen);
                        CHECK(raster.x >= viewport.x && raster.x < viewport.x + viewport.width);
                        CHECK(raster.y >= viewport.y && raster.y < viewport.y + viewport.height);
                    }
                }
            }
        }
    }
}

void test_aspect_proofs_and_geometry_thresholds() {
    ++groups;
    CHECK(logical_pitch_distance_squared({48, 80}, {207, 175}) == 34306U);
    CHECK(logical_pitch_distance_squared({128, 128}, {131, 132}) == 25U);
    CHECK(logical_defender_reaches({128, 128}, {131, 132}, 25));
    CHECK(!logical_defender_reaches({128, 128}, {131, 132}, 24));
    CHECK(logical_defender_reaches({128, 128}, {128, 128}, 0));
    THROWS(logical_pitch_distance_squared({47, 80}, {207, 175}));
    THROWS(logical_defender_reaches({48, 79}, {207, 175}, 25));
    WidescreenLayoutConfig config;
    const auto classic = compute_widescreen_layout(640, 480, config, false);
    const std::array<WidescreenPixelPoint, 3> windows{{{64, 36}, {1280, 720}, {2520, 1080}}};
    for (const auto mode : {modes[1], modes[2]}) {
        config.mode = mode;
        for (const auto window : windows) {
            for (const bool rtl : {false, true}) {
                const auto wide = compute_widescreen_layout(window.x, window.y, config, rtl);
                AspectInvarianceReport report;
                std::string error = "stale";
                CHECK(verify_aspect_invariance(classic, wide, &report, &error));
                CHECK(error.empty());
                CHECK(report.pitch_points_checked == 15360);
                CHECK(report.pass_distance_checks == 76800);
                CHECK(report.defender_reach_checks == 460800);
            }
        }
    }
    AspectInvarianceReport sentinel{7, 8, 9};
    std::string error;
    CHECK(!verify_aspect_invariance(classic, classic, &sentinel, &error));
    CHECK(sentinel.pitch_points_checked == 7 && sentinel.pass_distance_checks == 8
        && sentinel.defender_reach_checks == 9);
    CHECK(!error.empty());
    auto invalid_wide = compute_widescreen_layout(1280, 720, config, false);
    invalid_wide.pitch_viewport.width = 0;
    CHECK(!verify_aspect_invariance(classic, invalid_wide, &sentinel));
    CHECK(sentinel.pitch_points_checked == 7 && sentinel.pass_distance_checks == 8
        && sentinel.defender_reach_checks == 9);
}

void test_camera_failures_and_pixel_picking() {
    ++groups;
    WidescreenLayout layout;
    layout.window_width = 320;
    layout.window_height = 240;
    layout.pitch_viewport = {0, 0, 160, 96};
    const auto camera = compute_widescreen_camera(layout);
    WidescreenPitchPoint sentinel{123, 124};
    std::string error = "stale";
    CHECK(pick_pitch_from_pixel(camera, {80, 48}, sentinel, &error));
    CHECK(same(sentinel, {128, 128}));
    CHECK(error.empty());
    const std::array<WidescreenScreenPoint, 11> invalid_points{{
        {{1, 2}, {0, 1}}, {{-1, 1}, {0, 1}},
        {{160, 1}, {0, 1}}, {{0, 0}, {0, 1}},
        {{0, -1}, {0, 1}}, {{0, 1}, {0, 1048577}},
        {{(std::numeric_limits<std::int64_t>::max)(), 1}, {0, 1}},
        {{(std::numeric_limits<std::int64_t>::min)(), 1}, {0, 1}},
        {{std::int64_t{1} << 40, 1}, {0, 1}},
        {{-(std::int64_t{1} << 40), 1048576}, {0, 1}},
        {{0, 1}, {1, 1048576}}
    }};
    for (const auto& point : invalid_points) {
        sentinel = {123, 124};
        CHECK(!unproject_screen_to_pitch(camera, point, sentinel, &error));
        CHECK(same(sentinel, {123, 124}));
        CHECK(!error.empty());
    }
    sentinel = {123, 124};
    CHECK(!pick_pitch_from_pixel(camera, {-1, 0}, sentinel, &error));
    CHECK(!pick_pitch_from_pixel(camera, {160, 95}, sentinel));
    CHECK(same(sentinel, {123, 124}));
    auto invalid_camera = camera;
    invalid_camera.pixels_per_pitch_unit = {1, 0};
    THROWS(project_pitch_to_screen(invalid_camera, {48, 80}));
    CHECK(!unproject_screen_to_pitch(invalid_camera, {{0, 1}, {0, 1}}, sentinel));
    CHECK(!pick_pitch_from_pixel(invalid_camera, {0, 0}, sentinel));
    THROWS(project_pitch_to_screen(camera, {208, 80}));
    THROWS(project_pitch_to_screen(camera, {48, 176}));
    layout.pitch_viewport = {0, 0, 1, 96};
    THROWS(compute_widescreen_camera(layout));
    layout.pitch_viewport = {300, 200, 160, 96};
    THROWS(compute_widescreen_camera(layout));
    layout.pitch_viewport = {-1, 0, 160, 96};
    THROWS(compute_widescreen_camera(layout));
    layout.pitch_viewport = {0, 0, 320, 240};
    const auto padded = compute_widescreen_camera(layout);
    CHECK(!pick_pitch_from_pixel(padded, {0, 0}, sentinel)); // Camera's surrounding space.
    const auto rounded = round_screen_to_pixel({{1, 2}, {-1, 2}});
    CHECK(rounded.x == 1 && rounded.y == 0);
    THROWS(round_screen_to_pixel({{1, 0}, {0, 1}}));
    THROWS(round_screen_to_pixel({{std::int64_t{1} << 40, 1}, {0, 1}}));
}

void test_json_roundtrips_and_canonical_order() {
    ++groups;
    const std::string expected = "{\"format_version\":1,\"mode\":\"Classic4x3\","
        "\"cinema_mode\":\"Framed4x3WithSideArt\",\"margin_permille\":20,\"gap_permille\":10,"
        "\"scoreboard_permille\":100,\"action_dock_permille\":200,\"radar_permille\":250,"
        "\"safe_action_permille\":50,\"safe_title_permille\":100,\"dialogue_permille\":280,"
        "\"portrait_permille\":240}";
    CHECK(json_of({}) == expected);
    for (const auto mode : modes) {
        for (const auto cinema_mode : cinema_modes) {
            WidescreenLayoutConfig original;
            original.mode = mode;
            original.cinema_mode = cinema_mode;
            original.margin_permille = 37;
            original.gap_permille = 13;
            original.scoreboard_permille = 123;
            original.action_dock_permille = 234;
            original.radar_permille = 345;
            original.safe_action_permille = 77;
            original.safe_title_permille = 123;
            original.dialogue_permille = 321;
            original.portrait_permille = 333;
            const auto json = json_of(original);
            WidescreenLayoutConfig parsed;
            std::string error = "stale";
            CHECK(parse_widescreen_layout_config_json(json, parsed, &error));
            CHECK(error.empty());
            CHECK(json_of(parsed) == json);
            CHECK(json_of(parsed) == json_of(original));
            CHECK(same(compute_widescreen_layout(1280, 720, original, true).pitch_viewport,
                       compute_widescreen_layout(1280, 720, parsed, true).pitch_viewport));
        }
    }
    const std::string reordered = " \n{\"portrait_permille\":240,\"dialogue_permille\":280,"
        "\"safe_title_permille\":100,\"safe_action_permille\":50,\"radar_permille\":250,"
        "\"action_dock_permille\":200,\"scoreboard_permille\":100,\"gap_permille\":10,"
        "\"margin_permille\":20,\"cinema_mode\":\"Framed4x3WithSideArt\","
        "\"mode\":\"Classic4x3\",\"format_version\":1}\t\r";
    WidescreenLayoutConfig parsed;
    CHECK(parse_widescreen_layout_config_json(reordered, parsed));
    CHECK(json_of(parsed) == expected);
    const auto escaped = replace_once(replace_once(expected, "format_version", "\\u0066ormat_version"),
                                      "Classic4x3", "\\u0043lassic4x3");
    CHECK(parse_widescreen_layout_config_json(escaped, parsed));
    CHECK(json_of(parsed) == expected);
    std::string output = "old output";
    std::string error = "stale";
    CHECK(serialize_widescreen_layout_config_json(parsed, output, &error));
    CHECK(error.empty());
    CHECK(output == expected);
    CHECK(serialize_widescreen_layout_config_json(parsed, output, &output));
    CHECK(output == expected);
    parsed.format_version = 2;
    CHECK(!serialize_widescreen_layout_config_json(parsed, output, &output));
    CHECK(output == expected);
}

void test_config_bounds_and_serialization_atomicity() {
    ++groups;
    using Member = int WidescreenLayoutConfig::*;
    struct Bound { Member member; int low; int high; };
    const std::array<Bound, 9> bounds{{
        {&WidescreenLayoutConfig::margin_permille, 0, 80},
        {&WidescreenLayoutConfig::gap_permille, 0, 40},
        {&WidescreenLayoutConfig::scoreboard_permille, 60, 200},
        {&WidescreenLayoutConfig::action_dock_permille, 100, 300},
        {&WidescreenLayoutConfig::radar_permille, 150, 400},
        {&WidescreenLayoutConfig::safe_action_permille, 0, 150},
        {&WidescreenLayoutConfig::safe_title_permille, 0, 200},
        {&WidescreenLayoutConfig::dialogue_permille, 150, 400},
        {&WidescreenLayoutConfig::portrait_permille, 150, 400}
    }};
    for (const auto bound : bounds) {
        for (const int value : {bound.low - 1, bound.high + 1,
                               (std::numeric_limits<int>::min)(), (std::numeric_limits<int>::max)()}) {
            WidescreenLayoutConfig invalid;
            invalid.safe_action_permille = 0;
            invalid.safe_title_permille = 200;
            invalid.*(bound.member) = value;
            std::string output = "unchanged";
            std::string error;
            CHECK(!validate_widescreen_layout_config(invalid, &error));
            CHECK(!error.empty());
            CHECK(!serialize_widescreen_layout_config_json(invalid, output, &error));
            CHECK(output == "unchanged");
            THROWS(compute_widescreen_layout(1280, 720, invalid, false));
        }
    }
    std::array<WidescreenLayoutConfig, 5> invalids{};
    invalids[0].format_version = 0;
    invalids[1].format_version = (std::numeric_limits<std::uint32_t>::max)();
    invalids[2].mode = static_cast<WidescreenLayoutMode>(255);
    invalids[3].cinema_mode = static_cast<CinemaFramingMode>(255);
    invalids[4].safe_action_permille = 101; // Title is 100, so nesting would be invalid.
    for (const auto& invalid : invalids) {
        std::string output = "unchanged";
        CHECK(!serialize_widescreen_layout_config_json(invalid, output));
        CHECK(output == "unchanged");
    }
}

void test_malformed_json_atomicity() {
    ++groups;
    const auto valid = json_of({});
    std::vector<std::string> invalids{
        "", "{}", "[]", "null", "true", "{", valid + "x", valid + "{}", "\xEF\xBB\xBF" + valid,
        valid.substr(0, valid.size() - 1) + ",}", std::string(4097, ' '),
        replace_once(valid, "\"format_version\":1", "\"format_version\":2"),
        replace_once(valid, "\"format_version\":1", "\"format_version\":4294967297"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":-1"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":+20"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":020"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":20.0"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":2e1"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":2147483648"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":null"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":true"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":[]"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":{}"),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":\"20\""),
        replace_once(valid, "\"margin_permille\":20", "\"margin_permille\":81"),
        replace_once(valid, "\"safe_title_permille\":100", "\"safe_title_permille\":49"),
        replace_once(valid, "\"portrait_permille\":240", "\"portrait_permille\":401"),
        replace_once(valid, "\"format_version\":1", "\"mode\":\"Classic4x3\""),
        replace_once(valid, "portrait_permille", "unknown_key"),
        replace_once(valid, "portrait_permille", "mode"),
        replace_once(valid, "portrait_permille", "\\u006dode"),
        replace_once(valid, "Classic4x3", "classic4x3"),
        replace_once(valid, "Framed4x3WithSideArt", "invalid"),
        replace_once(valid, "Classic4x3", "\\qClassic4x3"),
        replace_once(valid, "Classic4x3", "\\u00G0Classic4x3"),
        replace_once(valid, "Classic4x3", "\\uD800"),
        replace_once(valid, "Classic4x3", "\\uDC00"),
        replace_once(valid, "Classic4x3", "\\uD83D\\uDE00"),
        replace_once(valid, "Classic4x3", "\\u0000Classic4x3"),
        replace_once(valid, "Classic4x3", std::string("\xC0\xAF", 2)),
        replace_once(valid, "Classic4x3", std::string("\xED\xA0\x80", 3)),
        replace_once(valid, "Classic4x3", "عربي"),
        replace_once(valid, "Classic4x3", "Classic\n4x3"),
        replace_once(valid, "Classic4x3", std::string(65, 'x')),
        replace_once(valid, "\"mode\":", "mode:"),
        replace_once(valid, ",\"mode\":", "/*comment*/,\"mode\":"),
        valid + std::string(1, '\0')
    };
    for (std::size_t length = 0; length < valid.size(); ++length) {
        invalids.push_back(valid.substr(0, length));
    }
    WidescreenLayoutConfig sentinel;
    sentinel.mode = WidescreenLayoutMode::Widescreen16x9SideHud;
    sentinel.cinema_mode = CinemaFramingMode::Panoramic16x9SafeZone;
    sentinel.margin_permille = 73;
    const auto original = json_of(sentinel);
    for (const auto& json : invalids) {
        std::string error;
        CHECK(!parse_widescreen_layout_config_json(json, sentinel, &error));
        CHECK(!error.empty());
        CHECK(json_of(sentinel) == original);
    }
    CHECK(!parse_widescreen_layout_config_json(valid.substr(0, 7), sentinel));
    CHECK(json_of(sentinel) == original);
}

class GroupedNumbers final : public std::numpunct<char> {
protected:
    char do_thousands_sep() const override { return '_'; }
    std::string do_grouping() const override { return "\1"; }
};

void test_determinism_and_locale_independence() {
    ++groups;
    WidescreenLayoutConfig config;
    config.mode = WidescreenLayoutMode::Widescreen16x9SideHud;
    const auto expected_json = json_of(config);
    const auto expected = compute_widescreen_layout(1283, 725, config, true);
    const auto previous = std::locale();
    std::locale::global(std::locale(previous, new GroupedNumbers));
    for (int iteration = 0; iteration < 100; ++iteration) {
        CHECK(json_of(config) == expected_json);
        WidescreenLayoutConfig parsed;
        CHECK(parse_widescreen_layout_config_json(expected_json, parsed));
        const auto actual = compute_widescreen_layout(1283, 725, parsed, true);
        CHECK(same(expected.content, actual.content));
        CHECK(same(expected.pitch_viewport, actual.pitch_viewport));
        CHECK(same(expected.radar_panel, actual.radar_panel));
        CHECK(same(expected.cinema.dialogue, actual.cinema.dialogue));
    }
    std::locale::global(previous);
}

void test_sprint16_wave_d_safe_area_resolutions_and_rtl_bounds() {
    ++groups;
    constexpr std::array<std::pair<int, int>, 4> resolutions{{
        {960, 720},
        {1200, 760},
        {1280, 720},
        {1920, 1080},
    }};
    for (const auto& [w, h] : resolutions) {
        const WidescreenRect win{0, 0, w, h};
        for (const auto mode : modes) {
            WidescreenLayoutConfig config;
            config.mode = mode;
            const auto ltr = compute_widescreen_layout(w, h, config, false);
            const auto rtl = compute_widescreen_layout(w, h, config, true);
            check_geometry(ltr, config);
            check_geometry(rtl, config);
            CHECK(contains(win, ltr.content) && contains(win, rtl.content));
            CHECK(same(ltr.content, rtl.content));
            CHECK(reflected(ltr.pitch_viewport, rtl.pitch_viewport, ltr.content));
            CHECK(reflected(ltr.scoreboard_hud, rtl.scoreboard_hud, ltr.content));
            CHECK(reflected(ltr.radar_panel, rtl.radar_panel, ltr.content));
            CHECK(reflected(ltr.action_menu_dock, rtl.action_menu_dock, ltr.content));
        }
        for (const auto cmode : cinema_modes) {
            WidescreenLayoutConfig config;
            config.mode = WidescreenLayoutMode::Widescreen16x9ExpandedPitch;
            config.cinema_mode = cmode;
            const auto ltr = compute_widescreen_layout(w, h, config, false);
            const auto rtl = compute_widescreen_layout(w, h, config, true);
            CHECK(contains(ltr.cinema.safe_action, ltr.cinema.safe_title));
            CHECK(contains(ltr.cinema.safe_title, ltr.cinema.dialogue));
            CHECK(contains(ltr.cinema.safe_title, ltr.cinema.portrait));
            CHECK(!overlaps(ltr.cinema.dialogue, ltr.cinema.portrait));
            CHECK(reflected(ltr.cinema.portrait, rtl.cinema.portrait, ltr.cinema.viewport));
            CHECK(reflected(ltr.cinema.dialogue, rtl.cinema.dialogue, ltr.cinema.viewport));
        }
    }
}

} // namespace

int main() {
    try {
        test_classic_known_rectangles();
        test_widescreen_known_rectangles();
        test_ultrawide_and_portrait();
        test_minimum_and_invalid_windows();
        test_rtl_mirroring();
        test_cinema_known_safe_zones();
        test_configuration_envelope();
        test_camera_analytic_values();
        test_full_grid_exact_projection();
        test_aspect_proofs_and_geometry_thresholds();
        test_camera_failures_and_pixel_picking();
        test_json_roundtrips_and_canonical_order();
        test_config_bounds_and_serialization_atomicity();
        test_malformed_json_atomicity();
        test_determinism_and_locale_independence();
        test_sprint16_wave_d_safe_area_resolutions_and_rtl_bounds();
    } catch (const std::exception& error) {
        std::cerr << "Unexpected exception: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    std::cout << "PASS: " << groups << " groups, " << checks << " checks\n";
    return EXIT_SUCCESS;
}
