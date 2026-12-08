#include "captain/hd2d_cube_lut.hpp"
#include "captain/hd2d_gl_postprocess.hpp"
#include "captain/hd2d_toybox_session.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace {

thread_local bool g_track_allocs = false;
thread_local std::size_t g_allocs = 0u;

void* tracked_malloc(std::size_t sz) {
    if (g_track_allocs) {
        ++g_allocs;
    }
    void* p = std::malloc(sz == 0u ? 1u : sz);
    if (!p) {
        throw std::bad_alloc();
    }
    return p;
}

} // namespace

#if defined(_MSC_VER)
#define CAPTAIN_TOYBOX_NEW_THROW_SAL _NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_TOYBOX_CRTDECL __CRTDECL
#else
#define CAPTAIN_TOYBOX_NEW_THROW_SAL
#define CAPTAIN_TOYBOX_CRTDECL
#endif

CAPTAIN_TOYBOX_NEW_THROW_SAL
void* CAPTAIN_TOYBOX_CRTDECL operator new(std::size_t size) { return tracked_malloc(size); }
CAPTAIN_TOYBOX_NEW_THROW_SAL
void* CAPTAIN_TOYBOX_CRTDECL operator new[](std::size_t size) { return tracked_malloc(size); }
void CAPTAIN_TOYBOX_CRTDECL operator delete(void* ptr) noexcept { std::free(ptr); }
void CAPTAIN_TOYBOX_CRTDECL operator delete[](void* ptr) noexcept { std::free(ptr); }
void CAPTAIN_TOYBOX_CRTDECL operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void CAPTAIN_TOYBOX_CRTDECL operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }

namespace {

using namespace captain;

int g_assertions = 0;
int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
    }
}

#define CHECK(x) check_impl(static_cast<bool>(x), #x, __LINE__)

struct ZeroAllocScope {
    ZeroAllocScope() noexcept {
        g_allocs = 0u;
        g_track_allocs = true;
    }
    ~ZeroAllocScope() noexcept {
        g_track_allocs = false;
    }
    std::size_t count() const noexcept { return g_allocs; }
};

void run_ct2_eye_level_camera_tests() {
    // CT2 Eye-Level Action Camera view preset, JSON roundtrip, horizon/DoF profile & zero steady allocs.
    const Hd2dToyboxLookSpec def_look = make_default_hd2d_toybox_look();
    CHECK(def_look.camera_view == Hd2dToyboxCameraView::ct2_eye_level);
    CHECK(to_string(Hd2dToyboxCameraView::ct2_eye_level) == "ct2_eye_level");
    CHECK(to_string(Hd2dToyboxCameraView::diorama_3d) == "diorama_3d");

    Hd2dToyboxCameraView parsed_cv = Hd2dToyboxCameraView::diorama_3d;
    CHECK(parse_hd2d_toybox_camera_view("ct2_eye_level", parsed_cv) && parsed_cv == Hd2dToyboxCameraView::ct2_eye_level);
    CHECK(parse_hd2d_toybox_camera_view("eye_level", parsed_cv) && parsed_cv == Hd2dToyboxCameraView::ct2_eye_level);
    CHECK(parse_hd2d_toybox_camera_view("diorama_3d", parsed_cv) && parsed_cv == Hd2dToyboxCameraView::diorama_3d);
    CHECK(!parse_hd2d_toybox_camera_view("overhead_bad", parsed_cv) && parsed_cv == Hd2dToyboxCameraView::diorama_3d);

    auto eye_r = std::make_unique<Hd2dToyboxRenderer>();
    std::string eye_err;
    CHECK(eye_r->set_backend(Hd2dToyboxBackend::cpu, &eye_err));
    CHECK(eye_r->resize(320u, 180u));
    CHECK(eye_r->camera_view() == Hd2dToyboxCameraView::ct2_eye_level);
    CHECK(!eye_r->set_camera_view_by_name("invalid_view", &eye_err) && !eye_err.empty());
    CHECK(eye_r->camera_view() == Hd2dToyboxCameraView::ct2_eye_level);

    eye_r->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);
    eye_r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
    eye_r->step_frame(1u);
    CHECK(eye_r->render_sandbox_frame());
    const auto st_eye = eye_r->last_stats();
    CHECK(st_eye.camera_view == Hd2dToyboxCameraView::ct2_eye_level);

    // Verify eye-level DoF depth layout: sky (~0.94), stands (~0.86), striker (~0.50), cut-in box (focal_distance).
    CHECK(eye_r->sample_scene_depth_at_uv(0.50f, 0.08f) >= 0.90f);
    CHECK(std::fabs(eye_r->sample_scene_depth_at_uv(0.50f, 0.36f) - 0.86f) < 0.03f);
    CHECK(std::fabs(eye_r->sample_scene_depth_at_uv(0.48f, 0.70f) - 0.50f) < 0.03f);

    auto cutin_look = std::make_unique<Hd2dToyboxLookSpec>(def_look);
    cutin_look->show_cutin_overlay = true;
    cutin_look->focal_distance = 0.33f;
    eye_r->set_look_a(*cutin_look);
    CHECK(eye_r->render_sandbox_frame());
    CHECK(std::fabs(eye_r->sample_scene_depth_at_uv(0.10f, 0.10f) - 0.33f) < 0.01f);

    CHECK(eye_r->set_camera_view_by_name("diorama_3d", &eye_err));
    CHECK(eye_r->render_sandbox_frame());
    const auto st_dio = eye_r->last_stats();
    CHECK(st_dio.camera_view == Hd2dToyboxCameraView::diorama_3d);
    CHECK(st_dio.frame_hash_fnv1a != st_eye.frame_hash_fnv1a);

    // ZeroAllocScope on ct2_eye_level across dribble / special_shot / keeper_save / penalty_kick.
    CHECK(eye_r->set_camera_view_by_name("ct2_eye_level", &eye_err));
    CHECK(eye_r->render_sandbox_frame());
    ZeroAllocScope eye_guard;
    for (const auto sc_item : {
             Hd2dToyboxShowcaseScene::dribble,
             Hd2dToyboxShowcaseScene::special_shot,
             Hd2dToyboxShowcaseScene::keeper_save,
             Hd2dToyboxShowcaseScene::penalty_kick}) {
        eye_r->set_showcase_scene(sc_item);
        eye_r->step_frame(3u);
        CHECK(eye_r->render_sandbox_frame());
    }
    CHECK(eye_guard.count() == 0u);
}

} // namespace

int main() {
    // 1. JSON round-trip, presets & strict atomic rollback checks.
    const auto def = make_default_hd2d_toybox_look();
    const auto sunset = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::golden_sunset);
    const auto night = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::night_floodlight);
    const auto rain = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::rain_derby);
    CHECK(sunset.warmth > def.warmth);
    CHECK(night.floodlight_intensity > def.floodlight_intensity);
    CHECK(rain.rain_density > 0.5f);

    const std::string json_rt = serialize_hd2d_toybox_look_json(sunset);
    Hd2dToyboxLookSpec parsed{};
    std::string err;
    CHECK(parse_hd2d_toybox_look_json(json_rt, parsed, &err));
    CHECK(parsed.look_name == sunset.look_name);
    CHECK(parsed.weather_mood == Hd2dToyboxWeatherMood::golden_sunset);
    CHECK(std::fabs(parsed.sun_azimuth_deg - sunset.sun_azimuth_deg) < 0.01f);

    Hd2dToyboxLookSpec parsed_legacy{};
    const char* legacy_json = "{\"schema\":\"captain.hd2d.toybox_look.v1\",\"format_version\":1,\"look_name\":\"phase0_legacy\",\"show_cutin_overlay\":true}";
    CHECK(parse_hd2d_toybox_look_json(legacy_json, parsed_legacy, &err));
    CHECK(parsed_legacy.look_name == "phase0_legacy");
    CHECK(parsed_legacy.show_cutin_overlay);
    CHECK(!parsed_legacy.show_pixel_grid);
    CHECK(parsed_legacy.custom_glsl_path.empty());

    auto grid_look = sunset;
    grid_look.show_pixel_grid = true;
    grid_look.custom_glsl_path = "C:/sandbox/shaders/night_stadium.frag";
    Hd2dToyboxLookSpec parsed_grid{};
    CHECK(parse_hd2d_toybox_look_json(serialize_hd2d_toybox_look_json(grid_look), parsed_grid, &err));
    CHECK(parsed_grid.show_pixel_grid);
    CHECK(parsed_grid.custom_glsl_path == grid_look.custom_glsl_path);

    Hd2dToyboxLookSpec sentinel = sunset;
    CHECK(!parse_hd2d_toybox_look_json("{\"unknown_field\":123}", sentinel, &err));
    CHECK(sentinel.look_name == sunset.look_name);
    CHECK(!parse_hd2d_toybox_look_json("{not valid json", sentinel, &err));
    CHECK(sentinel.look_name == sunset.look_name);

    // 2. Renderer tests: shadows, optical DoF, LUT, particles, split wipe & zero steady allocs.
    auto renderer = std::make_unique<Hd2dToyboxRenderer>();
    CHECK(renderer->resize(240u, 135u));
    renderer->set_look_a(def);
    renderer->set_look_b(night);

    CHECK(renderer->render_sandbox_frame());
    const auto st_default = renderer->last_stats();
    CHECK(st_default.width == 240u && st_default.height == 135u);
    CHECK(st_default.shadows_drawn && st_default.dof_applied && !st_default.lut_applied);

    // Turning off shadows or changing sun azimuth changes pixels.
    auto no_sh = def;
    no_sh.shadows_enabled = false;
    renderer->set_look_a(no_sh);
    CHECK(renderer->render_sandbox_frame());
    CHECK(renderer->last_stats().frame_hash_fnv1a != st_default.frame_hash_fnv1a);

    // Enabling .cube 3D LUT changes pixels cleanly.
    renderer->set_look_a(def);
    const auto test_lut = make_synthetic_test_cube_lut(9u);
    renderer->set_lut_a(&test_lut);
    CHECK(renderer->render_sandbox_frame());
    const auto st_lut = renderer->last_stats();
    CHECK(st_lut.lut_applied);
    CHECK(st_lut.frame_hash_fnv1a != st_default.frame_hash_fnv1a);

    // Classic original comparison, split-wipe reveal, & Optical DoF depth_map heatmap differ cleanly.
    renderer->set_compare_mode(Hd2dToyboxCompareMode::classic_original);
    CHECK(renderer->render_sandbox_frame());
    const auto st_orig = renderer->last_stats();
    renderer->set_compare_mode(Hd2dToyboxCompareMode::split_wipe);
    renderer->set_split_ratio(0.45f);
    CHECK(renderer->render_sandbox_frame());
    const auto st_split = renderer->last_stats();
    CHECK(st_orig.frame_hash_fnv1a != st_lut.frame_hash_fnv1a);
    CHECK(st_split.frame_hash_fnv1a != st_orig.frame_hash_fnv1a);
    CHECK(st_split.frame_hash_fnv1a != st_lut.frame_hash_fnv1a);

    {
        Hd2dToyboxCompareMode parsed_dm = Hd2dToyboxCompareMode::slot_a;
        CHECK(parse_hd2d_toybox_compare_mode("depth_map", parsed_dm) && parsed_dm == Hd2dToyboxCompareMode::depth_map);
        CHECK(parse_hd2d_toybox_compare_mode("depth", parsed_dm) && parsed_dm == Hd2dToyboxCompareMode::depth_map);
        CHECK(to_string(Hd2dToyboxCompareMode::depth_map) == "depth_map");
    }

    {
        auto diorama_def = std::make_unique<Hd2dToyboxLookSpec>(def);
        diorama_def->camera_view = Hd2dToyboxCameraView::diorama_3d;
        auto diorama_night = std::make_unique<Hd2dToyboxLookSpec>(night);
        diorama_night->camera_view = Hd2dToyboxCameraView::diorama_3d;
        renderer->set_look_a(*diorama_def);
        renderer->set_compare_mode(Hd2dToyboxCompareMode::depth_map);
        CHECK(renderer->render_sandbox_frame());
        const auto st_depth_mid = renderer->last_stats();
        CHECK(st_depth_mid.frame_hash_fnv1a != st_default.frame_hash_fnv1a);
        CHECK(st_depth_mid.frame_hash_fnv1a != st_orig.frame_hash_fnv1a);
        CHECK(st_depth_mid.frame_hash_fnv1a != st_split.frame_hash_fnv1a);

        // Verify depth_map color bands: sky (far -> cool blue), near pitch (near -> warm amber-red), striker (in-focus -> emerald).
        {
            const auto* px = renderer->rgba_data();
            const std::uint32_t rw = renderer->width();
            const std::uint32_t rh = renderer->height();
            CHECK(px != nullptr && rw == 240u && rh == 135u);
            auto sample_px = [&](float u, float v, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
                const std::size_t sx = static_cast<std::size_t>(std::lround(u * static_cast<float>(rw - 1u)));
                const std::size_t sy = static_cast<std::size_t>(std::lround(v * static_cast<float>(rh - 1u)));
                const std::size_t off = (sy * rw + sx) * 4u;
                r = px[off + 0u];
                g = px[off + 1u];
                b = px[off + 2u];
            };
            std::uint8_t r = 0u, g = 0u, b = 0u;
            sample_px(0.50f, 0.05f, r, g, b); // sky: depth ~0.92 > focal 0.52 -> cool blue
            CHECK(b > r + 40u);
            sample_px(0.46f, 0.59f, r, g, b); // striker torso: depth 0.49 near focal 0.52 -> emerald band
            CHECK(g > r + 20u && g > b + 15u);
            sample_px(0.50f, 0.96f, r, g, b); // bottom pitch: depth ~0.25 < focal 0.52 -> warm amber-red
            CHECK(r > b + 40u);
        }

        {
            auto shifted_focus = std::make_unique<Hd2dToyboxLookSpec>(*diorama_def);
            shifted_focus->focal_distance = 0.85f;
            renderer->set_look_a(*shifted_focus);
            CHECK(renderer->render_sandbox_frame());
            CHECK(renderer->last_stats().frame_hash_fnv1a != st_depth_mid.frame_hash_fnv1a);
        }

        // Side-by-Side (side_by_side / sbs) parsing, full-pitch left/right halves, 2px neutral divider, distinct hash & zero allocs.
        {
            Hd2dToyboxCompareMode parsed_sbs = Hd2dToyboxCompareMode::slot_a;
            CHECK(static_cast<std::uint8_t>(Hd2dToyboxCompareMode::side_by_side) == 5u);
            CHECK(parse_hd2d_toybox_compare_mode("side_by_side", parsed_sbs) && parsed_sbs == Hd2dToyboxCompareMode::side_by_side);
            CHECK(parse_hd2d_toybox_compare_mode("sbs", parsed_sbs) && parsed_sbs == Hd2dToyboxCompareMode::side_by_side);
            CHECK(to_string(Hd2dToyboxCompareMode::side_by_side) == "side_by_side");

            renderer->set_look_a(*diorama_night);
            renderer->set_lut_a(nullptr);
            renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
            CHECK(renderer->render_sandbox_frame());
            const auto st_night_a = renderer->last_stats();

            renderer->set_compare_mode(Hd2dToyboxCompareMode::split_wipe);
            renderer->set_split_ratio(0.5f);
            CHECK(renderer->render_sandbox_frame());
            const auto st_night_split = renderer->last_stats();

            renderer->set_compare_mode(Hd2dToyboxCompareMode::side_by_side);
            CHECK(renderer->render_sandbox_frame());
            const auto st_sbs = renderer->last_stats();
            CHECK(st_sbs.frame_hash_fnv1a != st_night_a.frame_hash_fnv1a);
            CHECK(st_sbs.frame_hash_fnv1a != st_night_split.frame_hash_fnv1a);
            CHECK(st_sbs.frame_hash_fnv1a != st_orig.frame_hash_fnv1a);
            CHECK(st_sbs.frame_hash_fnv1a != st_depth_mid.frame_hash_fnv1a);

            // Verify left half (Classic Original sky) vs right half (HD-2D night sky), centered halfway lines, and 2px neutral divider.
            const auto* px = renderer->rgba_data();
            const std::uint32_t rw = renderer->width();
            const std::uint32_t rh = renderer->height();
            CHECK(px != nullptr && rw == 240u && rh == 135u);
            auto px_at = [&](std::uint32_t x, std::uint32_t y) -> std::array<std::uint8_t, 4> {
                const std::size_t off = (static_cast<std::size_t>(y) * rw + x) * 4u;
                return {{px[off + 0u], px[off + 1u], px[off + 2u], px[off + 3u]}};
            };
            const auto left_sky = px_at(rw / 4u, 6u);
            const auto right_sky = px_at((rw * 3u) / 4u, 6u);
            CHECK(left_sky[2] > 200u && left_sky[0] < 100u); // Classic bright blue sky
            CHECK(right_sky[2] < left_sky[2] - 80u);           // Night floodlight HD-2D dark sky

            // Both left & right halves render a centered full-pitch halfway white line near x = rw/4 and x = 3*rw/4.
            const auto left_mid_pitch = px_at(rw / 4u, (rh * 2u) / 3u);
            const auto right_mid_pitch = px_at((rw * 3u) / 4u, (rh * 2u) / 3u);
            CHECK(left_mid_pitch[0] > 200u && left_mid_pitch[1] > 200u && left_mid_pitch[2] > 200u);
            CHECK(right_mid_pitch[1] > 120u || right_mid_pitch[2] > 120u);

            // Crisp 2px neutral divider at x = rw/2 - 1 and x = rw/2.
            const auto div0 = px_at(rw / 2u - 1u, rh / 2u);
            const auto div1 = px_at(rw / 2u, rh / 2u);
            CHECK(div0[0] == 228u && div0[1] == 232u && div0[2] == 238u);
            CHECK(div1[0] == 228u && div1[1] == 232u && div1[2] == 238u);

            ZeroAllocScope sbs_guard;
            for (std::uint32_t f = 1u; f <= 6u; ++f) {
                renderer->step_frame(f);
                CHECK(renderer->render_sandbox_frame());
                const float dl = renderer->sample_scene_depth_at_uv(0.25f, 0.50f);
                const float dr = renderer->sample_scene_depth_at_uv(0.75f, 0.50f);
                CHECK(dl >= 0.0f && dl <= 1.0f && dr >= 0.0f && dr <= 1.0f);
            }
            CHECK(sbs_guard.count() == 0u);
            renderer->set_look_a(def);
        }

        // Zero-alloc check specifically for depth_map rendering & sample_scene_depth_at_uv().
        {
            ZeroAllocScope depth_guard;
            for (std::uint32_t f = 1u; f <= 6u; ++f) {
                renderer->step_frame(f);
                CHECK(renderer->render_sandbox_frame());
                const float d_samp = renderer->sample_scene_depth_at_uv(0.46f, 0.62f);
                CHECK(d_samp >= 0.0f && d_samp <= 1.0f);
            }
            CHECK(depth_guard.count() == 0u);
        }

        // Scene depth sampling across sky, pitch, striker, defender, ball, and camera tilts.
        {
            renderer->set_look_a(*diorama_def);
            renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
            renderer->step_frame(1u);
            CHECK(renderer->render_sandbox_frame());
            const float d_sky = renderer->sample_scene_depth_at_uv(0.50f, 0.05f);
            const float d_far_pitch = renderer->sample_scene_depth_at_uv(0.50f, 0.36f);
            const float d_near_pitch = renderer->sample_scene_depth_at_uv(0.50f, 0.94f);
            const float d_striker = renderer->sample_scene_depth_at_uv(0.46f, 0.59f);
            const float d_defender = renderer->sample_scene_depth_at_uv(0.67f, 0.45f);
            const float d_ball = renderer->sample_scene_depth_at_uv(0.56f, 0.67f);
            CHECK(d_sky >= 0.90f && d_sky <= 1.0f);
            CHECK(d_far_pitch > d_near_pitch);
            CHECK(std::fabs(d_striker - 0.49f) < 0.02f);
            CHECK(std::fabs(d_defender - 0.62f) < 0.02f);
            CHECK(std::fabs(d_ball - 0.48f) < 0.02f);

            // Camera tilt / height / FOV changes horizon and therefore ground depth at fixed UV (0.50, 0.32).
            auto low_tilt = std::make_unique<Hd2dToyboxLookSpec>(*diorama_def);
            low_tilt->tilt_deg = 4.0f;
            low_tilt->camera_height = 2.6f;
            auto high_tilt = std::make_unique<Hd2dToyboxLookSpec>(*diorama_def);
            high_tilt->tilt_deg = 42.0f;
            high_tilt->camera_height = 0.65f;
            const float d_low_tilt = sample_hd2d_toybox_scene_depth_at_uv(*low_tilt, 0.50f, 0.32f, 1u, false);
            const float d_high_tilt = sample_hd2d_toybox_scene_depth_at_uv(*high_tilt, 0.50f, 0.32f, 1u, false);
            CHECK(d_low_tilt < d_high_tilt);

            renderer->set_look_a(*low_tilt);
            CHECK(renderer->render_sandbox_frame());
            const float r_low = renderer->sample_scene_depth_at_uv(0.50f, 0.32f);
            renderer->set_look_a(*high_tilt);
            CHECK(renderer->render_sandbox_frame());
            const float r_high = renderer->sample_scene_depth_at_uv(0.50f, 0.32f);
            CHECK(r_low < r_high);
            renderer->set_look_a(def);
        }
    }

    // Custom 2x sprite override & BMP export check.
    std::vector<std::uint8_t> custom_2x(24u * 32u * 4u, 255u);
    CHECK(renderer->set_custom_sprite_rgba(0u, 24u, 32u, custom_2x.data(), custom_2x.size()));
    renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
    CHECK(renderer->render_sandbox_frame());
    CHECK(renderer->last_stats().custom_sprite_active);

    // Pixel-grid overlay toggle deterministically updates frame hash.
    auto with_grid = def;
    with_grid.show_pixel_grid = true;
    renderer->set_look_a(with_grid);
    renderer->set_lut_a(nullptr);
    renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
    CHECK(renderer->render_sandbox_frame());
    CHECK(renderer->last_stats().frame_hash_fnv1a != st_default.frame_hash_fnv1a);

    // Zero-alloc steady loop check across particles + step + render (with pixel grid + stadium details).
    {
        ZeroAllocScope guard;
        renderer->trigger_particle_burst(Hd2dToyboxBurstKind::turf_dust, 1.0f);
        renderer->trigger_particle_burst(Hd2dToyboxBurstKind::kick_spark, 1.0f);
        for (std::uint32_t f = 1u; f <= 20u; ++f) {
            renderer->step_frame(f);
            CHECK(renderer->render_sandbox_frame());
        }
        CHECK(guard.count() == 0u);
    }

    std::error_code ec;
    const auto bmp_path = std::filesystem::temp_directory_path(ec) / "captain_hd2d_toybox_test.bmp";
    CHECK(write_hd2d_toybox_bmp_file(bmp_path.u8string(), renderer->width(), renderer->height(), renderer->rgba_data(), &err));
    CHECK(std::filesystem::file_size(bmp_path, ec) > 54u);
    std::filesystem::remove(bmp_path, ec);

    const std::string sc = run_hd2d_toybox_self_check_json();
    CHECK(sc.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(sc.find("\"synth_lut_ok\":true") != std::string::npos);
    CHECK(sc.find("\"scenes_ok\":true") != std::string::npos);
    CHECK(sc.find("\"weather_moods_ok\":true") != std::string::npos);
    CHECK(sc.find("\"camera_sweep_ok\":true") != std::string::npos);

    // Phase 1.6 Procedural 3D .cube LUT synthesis into runtime slots + zero-alloc hot grading + safe export.
    {
        renderer->set_look_a(def);
        renderer->set_look_b(def);
        renderer->set_lut_a(nullptr);
        renderer->set_lut_b(nullptr);
        renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        CHECK(renderer->render_sandbox_frame());
        const auto st_no_lut = renderer->last_stats();
        CHECK(!st_no_lut.lut_applied && !st_no_lut.lut_synthesized && st_no_lut.lut_size == 0u);

        const auto golden_p = make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::stadium_golden_hour, 17u);
        const auto night_p = make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::championship_night, 33u);
        CHECK(renderer->set_synthesized_lut_a(golden_p, &err) && err.empty());
        CHECK(renderer->lut_a() != nullptr && renderer->lut_a_synthesized());
        CHECK(renderer->render_sandbox_frame());
        const auto st_golden = renderer->last_stats();
        CHECK(st_golden.lut_applied && st_golden.lut_synthesized && st_golden.lut_size == 17u);
        CHECK(st_golden.frame_hash_fnv1a != st_no_lut.frame_hash_fnv1a);

        // Atomic rejection of invalid synth size leaves slot A intact.
        auto bad_p = night_p;
        bad_p.size = 1u;
        CHECK(!renderer->set_synthesized_lut_a(bad_p, &err) && !err.empty());
        CHECK(renderer->lut_a() != nullptr && renderer->lut_a()->size == 17u);

        // Slot B synthesized 33^3 LUT differs cleanly from slot A.
        CHECK(renderer->set_synthesized_lut_b(night_p, &err) && err.empty());
        CHECK(renderer->lut_b() != nullptr && renderer->lut_b_synthesized());
        renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_b);
        CHECK(renderer->render_sandbox_frame());
        const auto st_night_33 = renderer->last_stats();
        CHECK(st_night_33.lut_applied && st_night_33.lut_synthesized && st_night_33.lut_size == 33u);
        CHECK(st_night_33.frame_hash_fnv1a != st_golden.frame_hash_fnv1a);

        // Zero-alloc hot ticks & grading after slot upload.
        {
            ZeroAllocScope lut_hot_guard;
            for (std::uint32_t f = 1u; f <= 12u; ++f) {
                renderer->step_frame(f);
                CHECK(renderer->render_sandbox_frame());
            }
            CHECK(lut_hot_guard.count() == 0u);
        }

        // Safe export guard rejects inside-repo writes and succeeds outside repo.
        const auto fake_repo = std::filesystem::temp_directory_path(ec) / "captain_toybox_fake_repo";
        CHECK(!renderer->export_active_lut_cube(1u, (fake_repo / "bad.cube").u8string(), &err, fake_repo.u8string()));
        CHECK(!err.empty());
        const auto ext_cube = std::filesystem::temp_directory_path(ec) / "captain_toybox_synth_slot_b.cube";
        CHECK(renderer->export_active_lut_cube(1u, ext_cube.u8string(), &err) && err.empty());
        Hd2dCubeLut3D loaded_b{};
        CHECK(load_hd2d_cube_lut_file(ext_cube.u8string(), loaded_b, &err));
        CHECK(loaded_b.size == 33u);
        std::filesystem::remove(ext_cube, ec);
    }

    // Phase 1.7 Multi-Scene Match/Cut-In Showcase Camera Views: parsing, atomic rejection, distinct digests, depth & ZeroAllocScope.
    {
        Hd2dToyboxShowcaseScene parsed_sc = Hd2dToyboxShowcaseScene::keeper_save;
        CHECK(!parse_hd2d_toybox_showcase_scene("unknown_scene", parsed_sc) && parsed_sc == Hd2dToyboxShowcaseScene::keeper_save);
        CHECK(!parse_hd2d_toybox_showcase_scene("", parsed_sc) && parsed_sc == Hd2dToyboxShowcaseScene::keeper_save);
        CHECK(parse_hd2d_toybox_showcase_scene("dribble", parsed_sc) && parsed_sc == Hd2dToyboxShowcaseScene::dribble);
        CHECK(parse_hd2d_toybox_showcase_scene("duel_clash", parsed_sc) && parsed_sc == Hd2dToyboxShowcaseScene::duel_clash);
        CHECK(parse_hd2d_toybox_showcase_scene("special_shot", parsed_sc) && parsed_sc == Hd2dToyboxShowcaseScene::special_shot);
        CHECK(parse_hd2d_toybox_showcase_scene("keeper_save", parsed_sc) && parsed_sc == Hd2dToyboxShowcaseScene::keeper_save);
        CHECK(parse_hd2d_toybox_showcase_scene("goal_celebration", parsed_sc) && parsed_sc == Hd2dToyboxShowcaseScene::goal_celebration);

        const std::string scenes_json = serialize_hd2d_toybox_scenes_json();
        CHECK(scenes_json.find("captain.hd2d.toybox_scenes.v1") != std::string::npos);
        for (const char* nm : {
                 "dribble",
                 "duel_clash",
                 "special_shot",
                 "ball_flight",
                 "keeper_save",
                 "goal_celebration",
                 "penalty_kick",
                 "story_cutscene"}) {
            CHECK(scenes_json.find(nm) != std::string::npos);
        }

        renderer->set_look_a(night);
        renderer->set_lut_a(nullptr);
        renderer->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);
        CHECK(!renderer->set_showcase_scene_by_name("bad_scene", &err) && !err.empty());
        CHECK(renderer->showcase_scene() == Hd2dToyboxShowcaseScene::dribble);
        CHECK(renderer->set_showcase_scene_by_name("special_shot", &err) && err.empty());
        CHECK(renderer->showcase_scene() == Hd2dToyboxShowcaseScene::special_shot);

        const std::array<Hd2dToyboxShowcaseScene, kHd2dToyboxShowcaseSceneCount> all_scenes = {{
            Hd2dToyboxShowcaseScene::dribble,
            Hd2dToyboxShowcaseScene::duel_clash,
            Hd2dToyboxShowcaseScene::special_shot,
            Hd2dToyboxShowcaseScene::ball_flight,
            Hd2dToyboxShowcaseScene::keeper_save,
            Hd2dToyboxShowcaseScene::goal_celebration,
            Hd2dToyboxShowcaseScene::penalty_kick,
            Hd2dToyboxShowcaseScene::story_cutscene
        }};
        for (const auto mode : {
                 Hd2dToyboxCompareMode::slot_a,
                 Hd2dToyboxCompareMode::side_by_side,
                 Hd2dToyboxCompareMode::depth_map}) {
            renderer->set_compare_mode(mode);
            std::array<std::uint64_t, kHd2dToyboxShowcaseSceneCount> mode_hashes{};
            for (std::size_t si = 0u; si < all_scenes.size(); ++si) {
                renderer->set_showcase_scene(all_scenes[si]);
                renderer->step_frame(5u);
                CHECK(renderer->render_sandbox_frame());
                const auto st = renderer->last_stats();
                CHECK(st.showcase_scene == all_scenes[si]);
                mode_hashes[si] = st.frame_hash_fnv1a;
                for (std::size_t sj = 0u; sj < si; ++sj) {
                    CHECK(mode_hashes[si] != mode_hashes[sj]);
                }
            }
        }

        // Scene-aware depth sampling in diorama_3d: keeper_save diving keeper at (0.68, 0.44) vs special_shot ball at (0.66, 0.46)
        renderer->set_camera_view(Hd2dToyboxCameraView::diorama_3d);
        renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        renderer->set_showcase_scene(Hd2dToyboxShowcaseScene::keeper_save);
        renderer->step_frame(1u);
        CHECK(renderer->render_sandbox_frame());
        const float d_keeper = renderer->sample_scene_depth_at_uv(0.68f, 0.44f);
        CHECK(std::fabs(d_keeper - 0.54f) < 0.03f);

        renderer->set_showcase_scene(Hd2dToyboxShowcaseScene::special_shot);
        renderer->step_frame(1u);
        CHECK(renderer->render_sandbox_frame());
        const float d_shot_ball = renderer->sample_scene_depth_at_uv(0.66f, 0.46f);
        CHECK(std::fabs(d_shot_ball - 0.40f) < 0.03f);
        renderer->set_camera_view(Hd2dToyboxCameraView::ct2_eye_level);

        // Zero-alloc loop cycling across all 5 showcase scenes
        {
            ZeroAllocScope scene_guard;
            for (const auto sc_item : all_scenes) {
                renderer->set_showcase_scene(sc_item);
                renderer->step_frame(9u);
                CHECK(renderer->render_sandbox_frame());
            }
            CHECK(scene_guard.count() == 0u);
        }
        renderer->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);
    }

    // Phase 1.8 Weather/Time-of-Day presets (afternoon, sunset, night, rain, snow) & Look Pack import/export.
    {
        Hd2dToyboxWeatherMood parsed_m = Hd2dToyboxWeatherMood::clear_day;
        CHECK(!parse_hd2d_toybox_weather_mood("blizzard_invalid", parsed_m) && parsed_m == Hd2dToyboxWeatherMood::clear_day);
        CHECK(parse_hd2d_toybox_weather_mood("afternoon", parsed_m) && parsed_m == Hd2dToyboxWeatherMood::clear_day);
        CHECK(parse_hd2d_toybox_weather_mood("sunset", parsed_m) && parsed_m == Hd2dToyboxWeatherMood::golden_sunset);
        CHECK(parse_hd2d_toybox_weather_mood("night", parsed_m) && parsed_m == Hd2dToyboxWeatherMood::night_floodlight);
        CHECK(parse_hd2d_toybox_weather_mood("rain", parsed_m) && parsed_m == Hd2dToyboxWeatherMood::rain_derby);
        CHECK(parse_hd2d_toybox_weather_mood("snow", parsed_m) && parsed_m == Hd2dToyboxWeatherMood::snow);
        CHECK(to_weather_tod_string(Hd2dToyboxWeatherMood::clear_day) == "afternoon");
        CHECK(to_weather_tod_string(Hd2dToyboxWeatherMood::golden_sunset) == "sunset");
        CHECK(to_weather_tod_string(Hd2dToyboxWeatherMood::night_floodlight) == "night");
        CHECK(to_weather_tod_string(Hd2dToyboxWeatherMood::rain_derby) == "rain");
        CHECK(to_weather_tod_string(Hd2dToyboxWeatherMood::snow) == "snow");

        Hd2dToyboxBurstKind parsed_bk = Hd2dToyboxBurstKind::turf_dust;
        CHECK(parse_hd2d_toybox_burst_kind("snow", parsed_bk) && parsed_bk == Hd2dToyboxBurstKind::snow_flake);
        CHECK(to_string(Hd2dToyboxBurstKind::snow_flake) == "snow_flake");

        const std::string moods_json = serialize_hd2d_toybox_weather_moods_json();
        CHECK(moods_json.find("captain.hd2d.toybox_weather_moods.v1") != std::string::npos);
        for (const char* nm : {"afternoon", "sunset", "night", "rain", "snow"}) {
            CHECK(moods_json.find(nm) != std::string::npos);
        }

        const auto snow_p = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::snow);
        CHECK(snow_p.snow_density > 0.7f && snow_p.horizon_haze > 0.5f && snow_p.shadow_softness > 0.7f);
        Hd2dToyboxLookSpec snow_rt{};
        CHECK(parse_hd2d_toybox_look_json(serialize_hd2d_toybox_look_json(snow_p), snow_rt, &err));
        CHECK(snow_rt.weather_mood == Hd2dToyboxWeatherMood::snow);
        CHECK(std::fabs(snow_rt.snow_density - snow_p.snow_density) < 0.01f);
        CHECK(std::fabs(snow_rt.horizon_haze - snow_p.horizon_haze) < 0.01f);

        // Distinct renders & ZeroAllocScope across all 5 Weather/Time-of-Day moods.
        renderer->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        renderer->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);
        CHECK(!renderer->set_weather_mood_by_name("bad_mood", true, &err) && !err.empty());
        const std::array<const char*, 5> tod_names = {{"afternoon", "sunset", "night", "rain", "snow"}};
        std::array<std::uint64_t, 5> tod_hashes{};
        for (std::size_t mi = 0u; mi < tod_names.size(); ++mi) {
            CHECK(renderer->set_weather_mood_by_name(tod_names[mi], true, &err) && err.empty());
            renderer->step_frame(10u + static_cast<std::uint32_t>(mi));
            CHECK(renderer->render_sandbox_frame());
            tod_hashes[mi] = renderer->last_stats().frame_hash_fnv1a;
            CHECK(renderer->last_stats().lut_applied);
            {
                ZeroAllocScope mood_guard;
                for (std::uint32_t hf = 1u; hf <= 4u; ++hf) {
                    renderer->step_frame(20u + hf);
                    CHECK(renderer->render_sandbox_frame());
                }
                CHECK(mood_guard.count() == 0u);
            }
            for (std::size_t mj = 0u; mj < mi; ++mj) {
                CHECK(tod_hashes[mi] != tod_hashes[mj]);
            }
        }

        // Look Pack export/import outside Git + strict repo rejection + atomic malformed pack rollback.
        const auto fake_repo_pack = std::filesystem::temp_directory_path(ec) / "captain_toybox_fake_repo_pack";
        std::filesystem::create_directories(fake_repo_pack / ".git", ec);
        CHECK(!renderer->export_look_pack(0u, (fake_repo_pack / "illegal_pack").u8string(), &err, fake_repo_pack.u8string()));
        CHECK(!err.empty());
        CHECK(!std::filesystem::exists(fake_repo_pack / "illegal_pack", ec));
        std::filesystem::remove_all(fake_repo_pack, ec);

        const auto pack_dir = std::filesystem::temp_directory_path(ec) / "captain_toybox_phase18_snow_pack";
        std::filesystem::remove_all(pack_dir, ec);

        auto pack_direct = std::make_unique<Hd2dToyboxRenderer>();
        CHECK(pack_direct->set_backend(renderer->active_backend(), &err));
        CHECK(pack_direct->resize(240u, 135u));
        CHECK(pack_direct->set_weather_mood_by_name("snow", true, &err) && err.empty());
        pack_direct->step_frame(12u);
        CHECK(pack_direct->render_sandbox_frame());
        const std::uint64_t snow_hash = pack_direct->last_stats().frame_hash_fnv1a;

        Hd2dToyboxLookPackResult exp_res{};
        CHECK(pack_direct->export_look_pack(0u, pack_dir.u8string(), &err, "", &exp_res) && err.empty());
        CHECK(std::filesystem::is_regular_file(pack_dir / "look_preset.json", ec));
        CHECK(std::filesystem::is_regular_file(pack_dir / "grade.cube", ec));
        CHECK(std::filesystem::is_regular_file(pack_dir / "grade.cdl", ec));

        // Import into a separate renderer seeded with a different mood and confirm identical render hash.
        auto pack_imp = std::make_unique<Hd2dToyboxRenderer>();
        CHECK(pack_imp->set_backend(renderer->active_backend(), &err));
        CHECK(pack_imp->resize(240u, 135u));
        CHECK(pack_imp->set_weather_mood_by_name("sunset", true, &err) && err.empty());
        CHECK(pack_imp->render_sandbox_frame());
        const std::uint64_t sunset_hash = pack_imp->last_stats().frame_hash_fnv1a;
        CHECK(sunset_hash != snow_hash);

        Hd2dToyboxLookPackResult imp_res{};
        CHECK(pack_imp->import_look_pack(0u, pack_dir.u8string(), &err, &imp_res) && err.empty());
        CHECK(pack_imp->look_a().weather_mood == Hd2dToyboxWeatherMood::snow);
        CHECK(std::fabs(pack_imp->look_a().snow_density - pack_direct->look_a().snow_density) < 0.001f);
        CHECK(std::fabs(pack_imp->look_a().horizon_haze - pack_direct->look_a().horizon_haze) < 0.001f);
        CHECK(pack_imp->lut_a() != nullptr && pack_imp->lut_a()->is_valid() && pack_imp->lut_a()->size == 17u);
        pack_imp->step_frame(12u);
        CHECK(pack_imp->render_sandbox_frame());
        {
            const auto* dir_px = pack_direct->rgba_data();
            const auto* imp_px = pack_imp->rgba_data();
            const std::size_t pbytes = pack_direct->rgba_size_bytes();
            CHECK(dir_px != nullptr && imp_px != nullptr && pbytes == pack_imp->rgba_size_bytes());
            int pack_max_diff = 0;
            for (std::size_t pi = 0u; pi < pbytes; ++pi) {
                const int d = std::abs(static_cast<int>(dir_px[pi]) - static_cast<int>(imp_px[pi]));
                if (d > pack_max_diff) {
                    pack_max_diff = d;
                }
            }
            CHECK(pack_max_diff <= 1);
        }
        auto pack_imp2 = std::make_unique<Hd2dToyboxRenderer>();
        CHECK(pack_imp2->set_backend(renderer->active_backend(), &err));
        CHECK(pack_imp2->resize(240u, 135u));
        CHECK(pack_imp2->import_look_pack(0u, pack_dir.u8string(), &err) && err.empty());
        pack_imp2->step_frame(12u);
        CHECK(pack_imp2->render_sandbox_frame());
        CHECK(pack_imp2->last_stats().frame_hash_fnv1a == pack_imp->last_stats().frame_hash_fnv1a);

        // Atomic rollback tests: malformed JSON, malformed .cube, XXE .cdl, traversal path.
        CHECK(renderer->set_weather_mood_by_name("sunset", true, &err) && err.empty());
        renderer->step_frame(12u);
        CHECK(renderer->render_sandbox_frame());
        const std::uint64_t sentinel_hash = renderer->last_stats().frame_hash_fnv1a;

        auto write_str = [](const std::filesystem::path& p, const std::string& txt) {
            std::ofstream out(p, std::ios::binary | std::ios::trunc);
            out.write(txt.data(), static_cast<std::streamsize>(txt.size()));
        };

        // 1) Malformed JSON
        const auto bad_json_pack = std::filesystem::temp_directory_path(ec) / "captain_toybox_bad_json_pack";
        std::filesystem::create_directories(bad_json_pack, ec);
        write_str(bad_json_pack / "look_preset.json", "{broken_json");
        std::filesystem::copy_file(pack_dir / "grade.cube", bad_json_pack / "grade.cube", std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::copy_file(pack_dir / "grade.cdl", bad_json_pack / "grade.cdl", std::filesystem::copy_options::overwrite_existing, ec);
        CHECK(!renderer->import_look_pack(0u, bad_json_pack.u8string(), &err) && !err.empty());
        CHECK(renderer->look_a().weather_mood == Hd2dToyboxWeatherMood::golden_sunset);
        CHECK(renderer->render_sandbox_frame() && renderer->last_stats().frame_hash_fnv1a == sentinel_hash);

        // 2) Malformed .cube
        const auto bad_cube_pack = std::filesystem::temp_directory_path(ec) / "captain_toybox_bad_cube_pack";
        std::filesystem::create_directories(bad_cube_pack, ec);
        std::filesystem::copy_file(pack_dir / "look_preset.json", bad_cube_pack / "look_preset.json", std::filesystem::copy_options::overwrite_existing, ec);
        write_str(bad_cube_pack / "grade.cube", "LUT_3D_SIZE 4\n0.0 0.0 0.0\n");
        std::filesystem::copy_file(pack_dir / "grade.cdl", bad_cube_pack / "grade.cdl", std::filesystem::copy_options::overwrite_existing, ec);
        CHECK(!renderer->import_look_pack(0u, bad_cube_pack.u8string(), &err) && !err.empty());
        CHECK(renderer->look_a().weather_mood == Hd2dToyboxWeatherMood::golden_sunset);
        CHECK(renderer->render_sandbox_frame() && renderer->last_stats().frame_hash_fnv1a == sentinel_hash);

        // 3) XXE / malformed .cdl
        const auto bad_cdl_pack = std::filesystem::temp_directory_path(ec) / "captain_toybox_bad_cdl_pack";
        std::filesystem::create_directories(bad_cdl_pack, ec);
        std::filesystem::copy_file(pack_dir / "look_preset.json", bad_cdl_pack / "look_preset.json", std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::copy_file(pack_dir / "grade.cube", bad_cdl_pack / "grade.cube", std::filesystem::copy_options::overwrite_existing, ec);
        write_str(bad_cdl_pack / "grade.cdl", "<?xml version=\"1.0\"?><!DOCTYPE x><ColorDecisionList/>");
        CHECK(!renderer->import_look_pack(0u, bad_cdl_pack.u8string(), &err) && !err.empty());
        CHECK(renderer->look_a().weather_mood == Hd2dToyboxWeatherMood::golden_sunset);
        CHECK(renderer->render_sandbox_frame() && renderer->last_stats().frame_hash_fnv1a == sentinel_hash);

        std::filesystem::remove_all(pack_dir, ec);
        std::filesystem::remove_all(bad_json_pack, ec);
        std::filesystem::remove_all(bad_cube_pack, ec);
        std::filesystem::remove_all(bad_cdl_pack, ec);
        renderer->set_look_a(def);
        renderer->set_lut_a(nullptr);
    }

    // Release earlier renderer before testing explicit backend switching / GL33 parity.
    renderer.reset();

    // 3. Backend parsing (atomic failure), cpu vs auto/gl33 parity & zero-alloc verification.
    {
        Hd2dToyboxBackend parsed_be = Hd2dToyboxBackend::cpu;
        CHECK(parse_hd2d_toybox_backend("auto", parsed_be) && parsed_be == Hd2dToyboxBackend::auto_detect);
        CHECK(parse_hd2d_toybox_backend("gl33", parsed_be) && parsed_be == Hd2dToyboxBackend::gl33);
        CHECK(parse_hd2d_toybox_backend("cpu", parsed_be) && parsed_be == Hd2dToyboxBackend::cpu);
        CHECK(!parse_hd2d_toybox_backend("vulkan_invalid", parsed_be) && parsed_be == Hd2dToyboxBackend::cpu);
        CHECK(to_string(Hd2dToyboxBackend::auto_detect) == "auto");
        CHECK(to_string(Hd2dToyboxBackend::cpu) == "cpu");
        CHECK(to_string(Hd2dToyboxBackend::gl33) == "gl33");
    }

    auto cpu_r = std::make_unique<Hd2dToyboxRenderer>();
    CHECK(cpu_r->set_backend(Hd2dToyboxBackend::cpu, &err));
    CHECK(cpu_r->resize(192u, 108u));
    auto auto_r = std::make_unique<Hd2dToyboxRenderer>();
    CHECK(auto_r->set_backend(Hd2dToyboxBackend::auto_detect, &err));
    CHECK(auto_r->resize(192u, 108u));

    auto sunset_grid = sunset;
    sunset_grid.show_pixel_grid = true;
    const auto lut_parity = make_synthetic_test_cube_lut(9u);

    for (Hd2dToyboxRenderer* r_ptr : {cpu_r.get(), auto_r.get()}) {
        r_ptr->set_look_a(def);
        r_ptr->set_look_b(sunset_grid);
        r_ptr->set_lut_a(&lut_parity);
        r_ptr->set_lut_b(&lut_parity);
        r_ptr->trigger_particle_burst(Hd2dToyboxBurstKind::turf_dust, 1.0f);
        r_ptr->step_frame(7u);
    }

    // Check CPU zero-alloc loop explicitly.
    CHECK(cpu_r->render_sandbox_frame());
    CHECK(cpu_r->last_stats().active_backend == Hd2dToyboxBackend::cpu);
    {
        ZeroAllocScope guard;
        for (std::uint32_t f = 8u; f <= 15u; ++f) {
            cpu_r->step_frame(f);
            CHECK(cpu_r->render_sandbox_frame());
        }
        CHECK(guard.count() == 0u);
    }

    // Reset both to deterministic frame 7 for parity comparison across all compare modes.
    for (Hd2dToyboxRenderer* r_ptr : {cpu_r.get(), auto_r.get()}) {
        r_ptr->reset_particles();
        r_ptr->step_frame(7u);
    }

    const std::array<Hd2dToyboxCompareMode, 6> modes = {{
        Hd2dToyboxCompareMode::slot_a,
        Hd2dToyboxCompareMode::slot_b,
        Hd2dToyboxCompareMode::classic_original,
        Hd2dToyboxCompareMode::split_wipe,
        Hd2dToyboxCompareMode::depth_map,
        Hd2dToyboxCompareMode::side_by_side
    }};

    for (const auto mode : modes) {
        cpu_r->set_compare_mode(mode);
        cpu_r->set_split_ratio(0.45f);
        auto_r->set_compare_mode(mode);
        auto_r->set_split_ratio(0.45f);
        CHECK(cpu_r->render_sandbox_frame());
        CHECK(auto_r->render_sandbox_frame());

        const auto* cpu_px = cpu_r->rgba_data();
        const auto* auto_px = auto_r->rgba_data();
        const std::size_t bytes = cpu_r->rgba_size_bytes();
        CHECK(cpu_px != nullptr && auto_px != nullptr && bytes == auto_r->rgba_size_bytes());
        int worst_diff = 0;
        for (std::size_t i = 0u; i < bytes; ++i) {
            const int d = std::abs(static_cast<int>(cpu_px[i]) - static_cast<int>(auto_px[i]));
            if (d > worst_diff) {
                worst_diff = d;
            }
        }
        CHECK(worst_diff <= 2);
    }

    // CPU vs GL33 parity and ZeroAllocScope across all 8 showcase scenes.
    {
        const std::array<Hd2dToyboxShowcaseScene, kHd2dToyboxShowcaseSceneCount> all_scenes = {{
            Hd2dToyboxShowcaseScene::dribble,
            Hd2dToyboxShowcaseScene::duel_clash,
            Hd2dToyboxShowcaseScene::special_shot,
            Hd2dToyboxShowcaseScene::ball_flight,
            Hd2dToyboxShowcaseScene::keeper_save,
            Hd2dToyboxShowcaseScene::goal_celebration,
            Hd2dToyboxShowcaseScene::penalty_kick,
            Hd2dToyboxShowcaseScene::story_cutscene
        }};
        cpu_r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        auto_r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        for (const auto sc_item : all_scenes) {
            cpu_r->set_showcase_scene(sc_item);
            auto_r->set_showcase_scene(sc_item);
            {
                ZeroAllocScope cpu_sc_guard;
                cpu_r->step_frame(11u);
                CHECK(cpu_r->render_sandbox_frame());
                CHECK(cpu_sc_guard.count() == 0u);
            }
            {
                ZeroAllocScope auto_sc_guard;
                auto_r->step_frame(11u);
                CHECK(auto_r->render_sandbox_frame());
                CHECK(auto_sc_guard.count() == 0u);
            }
            const auto* c_px = cpu_r->rgba_data();
            const auto* a_px = auto_r->rgba_data();
            const std::size_t nbytes = cpu_r->rgba_size_bytes();
            int max_d = 0;
            for (std::size_t i = 0u; i < nbytes; ++i) {
                const int d = std::abs(static_cast<int>(c_px[i]) - static_cast<int>(a_px[i]));
                if (d > max_d) {
                    max_d = d;
                }
            }
            CHECK(max_d <= 2);
        }
        cpu_r->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);
        auto_r->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);
    }

    // CPU vs GL33 parity and ZeroAllocScope across all 5 Weather/Time-of-Day moods.
    {
        for (const char* mood_nm : {"afternoon", "sunset", "night", "rain", "snow"}) {
            CHECK(cpu_r->set_weather_mood_by_name(mood_nm, true, &err));
            CHECK(auto_r->set_weather_mood_by_name(mood_nm, true, &err));
            cpu_r->reset_particles();
            auto_r->reset_particles();
            cpu_r->step_frame(14u);
            auto_r->step_frame(14u);
            CHECK(cpu_r->render_sandbox_frame());
            CHECK(auto_r->render_sandbox_frame());
            {
                ZeroAllocScope cpu_m_guard;
                for (std::uint32_t hf = 1u; hf <= 3u; ++hf) {
                    cpu_r->step_frame(14u + hf);
                    CHECK(cpu_r->render_sandbox_frame());
                }
                CHECK(cpu_m_guard.count() == 0u);
            }
            {
                ZeroAllocScope auto_m_guard;
                for (std::uint32_t hf = 1u; hf <= 3u; ++hf) {
                    auto_r->step_frame(14u + hf);
                    CHECK(auto_r->render_sandbox_frame());
                }
                CHECK(auto_m_guard.count() == 0u);
            }
            const auto* c_px = cpu_r->rgba_data();
            const auto* a_px = auto_r->rgba_data();
            const std::size_t nbytes = cpu_r->rgba_size_bytes();
            int max_d = 0;
            for (std::size_t i = 0u; i < nbytes; ++i) {
                const int d = std::abs(static_cast<int>(c_px[i]) - static_cast<int>(a_px[i]));
                if (d > max_d) {
                    max_d = d;
                }
            }
            CHECK(max_d <= 2);
        }
    }

    // Check explicit gl33 enforcement vs atomic error on hosts without GL33.
    const std::string valid_custom_frag_a =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uSceneTex;\n"
        "uniform float uContrast;\n"
        "void main() {\n"
        "    vec4 src = texture(uSceneTex, vTexCoord);\n"
        "    vec3 tinted = clamp(vec3(1.0 - src.r, src.g * 0.5 + 0.25, src.b * uContrast), 0.0, 1.0);\n"
        "    FragColor = vec4(tinted, src.a);\n"
        "}\n";
    const std::string valid_custom_frag_b =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uSceneTex;\n"
        "void main() {\n"
        "    vec4 src = texture(uSceneTex, vTexCoord);\n"
        "    FragColor = vec4(src.bgr, src.a);\n"
        "}\n";
    const std::string invalid_compile_frag =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "void main() {\n"
        "    FragColor = undeclared_custom_symbol;\n"
        "}\n";

    // CPU backend rejects custom GLSL shaders atomically without modifying state.
    CHECK(!cpu_r->set_custom_fragment_shader_source("", &err) && !err.empty());
    CHECK(!cpu_r->set_custom_fragment_shader_source(valid_custom_frag_a, &err) && !err.empty());
    CHECK(!cpu_r->using_custom_shader());

    if (auto_r->active_backend() == Hd2dToyboxBackend::gl33) {
        CHECK(auto_r->set_backend(Hd2dToyboxBackend::gl33, &err) && err.empty());
        auto_r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        CHECK(auto_r->render_sandbox_frame());
        const auto st_builtin = auto_r->last_stats();
        CHECK(st_builtin.active_backend == Hd2dToyboxBackend::gl33);
        CHECK(!st_builtin.custom_shader_active);
        CHECK(!auto_r->using_custom_shader());

        // Valid custom GLSL 3.30 override alters rendered pixels.
        CHECK(auto_r->set_custom_fragment_shader_source(valid_custom_frag_a, &err) && err.empty());
        CHECK(auto_r->using_custom_shader());
        CHECK(auto_r->render_sandbox_frame());
        const auto st_custom_a = auto_r->last_stats();
        CHECK(st_custom_a.custom_shader_active);
        CHECK(st_custom_a.frame_hash_fnv1a != st_builtin.frame_hash_fnv1a);

        // Invalid GLSL (validator rejection + GL compiler error) preserves prior valid custom shader atomically.
        CHECK(!auto_r->set_custom_fragment_shader_source("#version 120\nvoid main(){}\n", &err) && !err.empty());
        CHECK(auto_r->using_custom_shader());
        CHECK(!auto_r->set_custom_fragment_shader_source(invalid_compile_frag, &err) && !err.empty());
        CHECK(auto_r->using_custom_shader());
        CHECK(auto_r->render_sandbox_frame());
        CHECK(auto_r->last_stats().custom_shader_active);
        CHECK(auto_r->last_stats().frame_hash_fnv1a == st_custom_a.frame_hash_fnv1a);

        // Hot-swap to second valid custom shader updates output.
        CHECK(auto_r->set_custom_fragment_shader_source(valid_custom_frag_b, &err) && err.empty());
        CHECK(auto_r->render_sandbox_frame());
        CHECK(auto_r->last_stats().frame_hash_fnv1a != st_custom_a.frame_hash_fnv1a);

        // Clearing custom shader restores exact built-in HD-2D shader output.
        auto_r->clear_custom_fragment_shader();
        CHECK(!auto_r->using_custom_shader());
        CHECK(auto_r->render_sandbox_frame());
        CHECK(!auto_r->last_stats().custom_shader_active);
        CHECK(auto_r->last_stats().frame_hash_fnv1a == st_builtin.frame_hash_fnv1a);

        std::cout << "[TOYBOX_GL33_PASS] " << auto_r->backend_diagnostic() << '\n';
    } else {
        CHECK(auto_r->last_stats().active_backend == Hd2dToyboxBackend::cpu);
        CHECK(!cpu_r->set_backend(Hd2dToyboxBackend::gl33, &err));
        CHECK(!err.empty());
        CHECK(cpu_r->requested_backend() == Hd2dToyboxBackend::cpu);
        CHECK(cpu_r->active_backend() == Hd2dToyboxBackend::cpu);
        CHECK(!auto_r->set_custom_fragment_shader_source(valid_custom_frag_a, &err) && !err.empty());
        CHECK(!auto_r->using_custom_shader());
    }

    // Phase 1.9 Camera-Sweep Smoothstep Keyframe Interpolation, ZeroAllocScope Parity, Sweep Export & 5-Mood Matrix Batch Export.
    {
        CHECK(std::fabs(hd2d_toybox_smoothstep(-0.5f) - 0.0f) < 1e-6f);
        CHECK(std::fabs(hd2d_toybox_smoothstep(0.0f) - 0.0f) < 1e-6f);
        CHECK(std::fabs(hd2d_toybox_smoothstep(0.25f) - 0.15625f) < 1e-5f);
        CHECK(std::fabs(hd2d_toybox_smoothstep(0.5f) - 0.5f) < 1e-6f);
        CHECK(std::fabs(hd2d_toybox_smoothstep(1.0f) - 1.0f) < 1e-6f);
        CHECK(std::fabs(hd2d_toybox_smoothstep(2.0f) - 1.0f) < 1e-6f);

        CameraKeyframe kf_start{};
        kf_start.tilt_deg = 12.0f;
        kf_start.fov_deg = 34.0f;
        kf_start.camera_height = 0.90f;
        kf_start.zoom = 0.85f;
        kf_start.focal_distance = 0.35f;
        kf_start.aperture_blur = 0.25f;
        kf_start.bloom_intensity = 0.20f;

        CameraKeyframe kf_end{};
        kf_end.tilt_deg = 36.0f;
        kf_end.fov_deg = 58.0f;
        kf_end.camera_height = 1.90f;
        kf_end.zoom = 1.25f;
        kf_end.focal_distance = 0.75f;
        kf_end.aperture_blur = 0.85f;
        kf_end.bloom_intensity = 0.92f;

        const CameraKeyframe kf_0 = interpolate_hd2d_toybox_camera_keyframe(kf_start, kf_end, 0.0f);
        const CameraKeyframe kf_q = interpolate_hd2d_toybox_camera_keyframe(kf_start, kf_end, 0.25f);
        const CameraKeyframe kf_m = interpolate_hd2d_toybox_camera_keyframe(kf_start, kf_end, 0.5f);
        const CameraKeyframe kf_1 = interpolate_hd2d_toybox_camera_keyframe(kf_start, kf_end, 1.0f);
        CHECK(std::fabs(kf_0.tilt_deg - 12.0f) < 1e-4f && std::fabs(kf_1.tilt_deg - 36.0f) < 1e-4f);
        CHECK(std::fabs(kf_m.tilt_deg - 24.0f) < 1e-4f && std::fabs(kf_m.focal_distance - 0.55f) < 1e-4f);
        CHECK(std::fabs(kf_q.tilt_deg - (12.0f + 24.0f * 0.15625f)) < 1e-3f);
        CHECK(std::fabs(kf_q.fov_deg - (34.0f + 24.0f * 0.15625f)) < 1e-3f);
        CHECK(std::fabs(kf_q.aperture_blur - (0.25f + 0.60f * 0.15625f)) < 1e-4f);
        CHECK(std::fabs(kf_q.bloom_intensity - (0.20f + 0.72f * 0.15625f)) < 1e-4f);

        // ZeroAllocScope + CPU vs GL33 parity during live interpolated camera sweep.
        for (Hd2dToyboxRenderer* r_ptr : {cpu_r.get(), auto_r.get()}) {
            CHECK(r_ptr->set_weather_mood_by_name("sunset", true, &err));
            r_ptr->set_showcase_scene(Hd2dToyboxShowcaseScene::special_shot);
            r_ptr->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
            r_ptr->reset_particles();
            r_ptr->step_frame(1u);
            CHECK(r_ptr->render_sandbox_frame());
        }
        {
            ZeroAllocScope cpu_sweep_guard;
            for (std::uint32_t sf = 0u; sf < 5u; ++sf) {
                const float t = static_cast<float>(sf) / 4.0f;
                const CameraKeyframe kf = interpolate_hd2d_toybox_camera_keyframe(kf_start, kf_end, t);
                cpu_r->apply_camera_keyframe_a(kf);
                cpu_r->step_frame(1u + sf);
                CHECK(cpu_r->render_sandbox_frame());
            }
            CHECK(cpu_sweep_guard.count() == 0u);
        }
        {
            ZeroAllocScope auto_sweep_guard;
            for (std::uint32_t sf = 0u; sf < 5u; ++sf) {
                const float t = static_cast<float>(sf) / 4.0f;
                const CameraKeyframe kf = interpolate_hd2d_toybox_camera_keyframe(kf_start, kf_end, t);
                auto_r->apply_camera_keyframe_a(kf);
                auto_r->step_frame(1u + sf);
                CHECK(auto_r->render_sandbox_frame());
            }
            CHECK(auto_sweep_guard.count() == 0u);
        }
        {
            const auto* c_px = cpu_r->rgba_data();
            const auto* a_px = auto_r->rgba_data();
            const std::size_t nbytes = cpu_r->rgba_size_bytes();
            int sweep_max_d = 0;
            for (std::size_t i = 0u; i < nbytes; ++i) {
                const int d = std::abs(static_cast<int>(c_px[i]) - static_cast<int>(a_px[i]));
                if (d > sweep_max_d) {
                    sweep_max_d = d;
                }
            }
            CHECK(sweep_max_d <= 2);
        }

        // Strict outside-Git rejection for both --export-camera-sweep and --export-mood-matrix paths.
        const auto fake_repo = std::filesystem::temp_directory_path(ec) / "captain_toybox_phase19_fake_repo";
        std::filesystem::create_directories(fake_repo / ".git", ec);
        Hd2dToyboxCameraSweepSpec sweep_spec{};
        sweep_spec.start = kf_start;
        sweep_spec.end = kf_end;
        sweep_spec.frame_count = 4u;
        sweep_spec.start_frame_num = 1u;
        sweep_spec.fps = 24.0f;
        CHECK(!auto_r->export_camera_sweep((fake_repo / "illegal_sweep").u8string(), sweep_spec, nullptr, &err, fake_repo.u8string()));
        CHECK(!err.empty());
        CHECK(!std::filesystem::exists(fake_repo / "illegal_sweep", ec));

        CHECK(!auto_r->export_mood_matrix((fake_repo / "illegal_matrix").u8string(), 1u, nullptr, &err, fake_repo.u8string()));
        CHECK(!err.empty());
        CHECK(!std::filesystem::exists(fake_repo / "illegal_matrix", ec));
        std::filesystem::remove_all(fake_repo, ec);

        // Camera sweep batch export outside Git (4 BMP frames + camera_sweep.json + preserved renderer state).
        const auto sweep_dir = std::filesystem::temp_directory_path(ec) / "captain_toybox_phase19_sweep";
        std::filesystem::remove_all(sweep_dir, ec);
        const float pre_tilt = auto_r->look_a().tilt_deg;
        Hd2dToyboxCameraSweepResult sweep_res{};
        CHECK(auto_r->export_camera_sweep(sweep_dir.u8string(), sweep_spec, &sweep_res, &err) && err.empty());
        CHECK(sweep_res.frame_count == 4u && sweep_res.frames.size() == 4u);
        CHECK(std::fabs(auto_r->look_a().tilt_deg - pre_tilt) < 1e-4f);
        CHECK(std::filesystem::is_regular_file(sweep_dir / "camera_sweep.json", ec));
        for (std::size_t si = 0u; si < sweep_res.frames.size(); ++si) {
            const auto fp = sweep_dir / sweep_res.frames[si].file;
            CHECK(std::filesystem::is_regular_file(fp, ec));
            CHECK(std::filesystem::file_size(fp, ec) > 54u);
            for (std::size_t sj = 0u; sj < si; ++sj) {
                CHECK(sweep_res.frames[si].frame_hash_fnv1a != sweep_res.frames[sj].frame_hash_fnv1a);
            }
        }
        {
            std::ifstream min_s(sweep_dir / "camera_sweep.json", std::ios::binary);
            std::string mtxt((std::istreambuf_iterator<char>(min_s)), std::istreambuf_iterator<char>());
            CHECK(mtxt.find("captain.hd2d.toybox_camera_sweep.v1") != std::string::npos);
            CHECK(mtxt.find("\"interpolation\":\"smoothstep\"") != std::string::npos);
            CHECK(mtxt.find("sweep_0001.bmp") != std::string::npos);
            CHECK(mtxt.find("sweep_0004.bmp") != std::string::npos);
        }

        // Clamp check: frame_count=0 -> 1, frame_count=99 -> 60
        {
            Hd2dToyboxCameraSweepSpec clamp_s = sweep_spec;
            clamp_s.frame_count = 0u;
            clamp_hd2d_toybox_camera_sweep_spec(clamp_s);
            CHECK(clamp_s.frame_count == 1u);
            clamp_s.frame_count = 99u;
            clamp_hd2d_toybox_camera_sweep_spec(clamp_s);
            CHECK(clamp_s.frame_count == 60u);
        }

        // 5-Mood Matrix batch export outside Git (5 BMPs + 5 Look Packs + matrix_manifest.json).
        const auto matrix_dir = std::filesystem::temp_directory_path(ec) / "captain_toybox_phase19_matrix";
        std::filesystem::remove_all(matrix_dir, ec);
        Hd2dToyboxMoodMatrixResult matrix_res{};
        CHECK(auto_r->export_mood_matrix(matrix_dir.u8string(), 14u, &matrix_res, &err) && err.empty());
        CHECK(matrix_res.entries.size() == 5u);
        CHECK(std::filesystem::is_regular_file(matrix_dir / "matrix_manifest.json", ec));
        const std::array<const char*, 5> exp_tods = {{"afternoon", "sunset", "night", "rain", "snow"}};
        for (std::size_t mi = 0u; mi < 5u; ++mi) {
            CHECK(matrix_res.entries[mi].weather_tod == exp_tods[mi]);
            CHECK(std::filesystem::is_regular_file(matrix_dir / (std::string(exp_tods[mi]) + ".bmp"), ec));
            CHECK(std::filesystem::is_regular_file(matrix_dir / exp_tods[mi] / "look_preset.json", ec));
            CHECK(std::filesystem::is_regular_file(matrix_dir / exp_tods[mi] / "grade.cube", ec));
            CHECK(std::filesystem::is_regular_file(matrix_dir / exp_tods[mi] / "grade.cdl", ec));
            for (std::size_t mj = 0u; mj < mi; ++mj) {
                CHECK(matrix_res.entries[mi].frame_hash_fnv1a != matrix_res.entries[mj].frame_hash_fnv1a);
            }
        }
        {
            std::ifstream mtx_s(matrix_dir / "matrix_manifest.json", std::ios::binary);
            std::string mtx_txt((std::istreambuf_iterator<char>(mtx_s)), std::istreambuf_iterator<char>());
            CHECK(mtx_txt.find("captain.hd2d.toybox_mood_matrix.v1") != std::string::npos);
            for (const char* tod : exp_tods) {
                CHECK(mtx_txt.find(tod) != std::string::npos);
            }
        }
        // Verify each mood subdir in matrix is a valid importable Look Pack.
        Hd2dToyboxLookPackResult imp_snow{};
        CHECK(import_hd2d_toybox_look_pack((matrix_dir / "snow").u8string(), imp_snow, &err) && err.empty());
        CHECK(imp_snow.look.weather_mood == Hd2dToyboxWeatherMood::snow);

        std::filesystem::remove_all(sweep_dir, ec);
        std::filesystem::remove_all(matrix_dir, ec);
    }

    // Phase 2.0 DaVinci Resolve Reference Bundle Exporter, outside-Git/symlink guards, state preservation & ZeroAllocScope.
    {
        const auto fake_repo = std::filesystem::temp_directory_path(ec) / "captain_toybox_phase20_fake_repo";
        std::filesystem::create_directories(fake_repo / ".git", ec);
        CHECK(!auto_r->export_resolve_reference_bundle((fake_repo / "illegal_bundle").u8string(), 1u, nullptr, &err, fake_repo.u8string()));
        CHECK(!err.empty());
        CHECK(!std::filesystem::exists(fake_repo / "illegal_bundle", ec));
        std::filesystem::remove_all(fake_repo, ec);

        // Existing regular file target must be rejected atomically.
        const auto file_target = std::filesystem::temp_directory_path(ec) / "captain_toybox_phase20_file_target";
        {
            std::ofstream f(file_target, std::ios::binary | std::ios::trunc);
            f << "not a dir";
        }
        CHECK(!auto_r->export_resolve_reference_bundle(file_target.u8string(), 1u, nullptr, &err));
        CHECK(!err.empty());
        std::filesystem::remove(file_target, ec);

        const auto bundle_dir = std::filesystem::temp_directory_path(ec) / "captain_toybox_phase20_resolve_bundle";
        std::filesystem::remove_all(bundle_dir, ec);

        CHECK(auto_r->set_weather_mood_by_name("sunset", true, &err));
        auto_r->set_showcase_scene(Hd2dToyboxShowcaseScene::special_shot);
        auto_r->set_compare_mode(Hd2dToyboxCompareMode::split_wipe);
        auto_r->step_frame(9u);
        CHECK(auto_r->render_sandbox_frame());
        const auto pre_stats = auto_r->last_stats();
        const float pre_tilt = auto_r->look_a().tilt_deg;

        Hd2dToyboxResolveBundleResult rb_res{};
        CHECK(auto_r->export_resolve_reference_bundle(bundle_dir.u8string(), 0u, &rb_res, &err) && err.empty());
        CHECK(rb_res.frame_num == 9u);
        CHECK(rb_res.width == auto_r->width() && rb_res.height == auto_r->height());
        CHECK(rb_res.showcase_scene == Hd2dToyboxShowcaseScene::special_shot);
        CHECK(rb_res.weather_mood == Hd2dToyboxWeatherMood::golden_sunset);
        CHECK(rb_res.lut_size >= 2u);
        CHECK(rb_res.classic_frame_hash_fnv1a != 0u);
        CHECK(rb_res.hd2d_frame_hash_fnv1a != 0u);
        CHECK(rb_res.depth_frame_hash_fnv1a != 0u);
        CHECK(rb_res.classic_frame_hash_fnv1a != rb_res.hd2d_frame_hash_fnv1a);
        CHECK(rb_res.hd2d_frame_hash_fnv1a != rb_res.depth_frame_hash_fnv1a);
        CHECK(rb_res.classic_frame_hash_fnv1a != rb_res.depth_frame_hash_fnv1a);

        // Renderer state preserved across export.
        CHECK(auto_r->compare_mode() == Hd2dToyboxCompareMode::split_wipe);
        CHECK(std::fabs(auto_r->look_a().tilt_deg - pre_tilt) < 1e-4f);
        CHECK(auto_r->last_stats().frame_hash_fnv1a == pre_stats.frame_hash_fnv1a);

        // Verify all 8 files written cleanly and parseable.
        for (const char* req_file : {
                 "classic_ref.bmp",
                 "hd2d_ref.bmp",
                 "depth_ref.bmp",
                 "look.cube",
                 "look.cdl",
                 "camera_sweep.json",
                 "resolve_import_guide.txt",
                 "resolve_bundle.json"}) {
            const auto fp = bundle_dir / req_file;
            CHECK(std::filesystem::is_regular_file(fp, ec));
            CHECK(std::filesystem::file_size(fp, ec) > 0u);
        }
        for (const char* bmp_file : {"classic_ref.bmp", "hd2d_ref.bmp", "depth_ref.bmp"}) {
            std::ifstream bs(bundle_dir / bmp_file, std::ios::binary);
            char sig[2]{};
            bs.read(sig, 2);
            CHECK(bs.good() && sig[0] == 'B' && sig[1] == 'M');
        }
        {
            Hd2dCubeLut3D parsed_lut{};
            CHECK(load_hd2d_cube_lut_file((bundle_dir / "look.cube").u8string(), parsed_lut, &err) && err.empty());
            CHECK(parsed_lut.size == rb_res.lut_size);
        }
        {
            std::ifstream cs(bundle_dir / "look.cdl", std::ios::binary);
            std::string cdl_txt((std::istreambuf_iterator<char>(cs)), std::istreambuf_iterator<char>());
            Hd2dToyboxAscCdl parsed_cdl{};
            CHECK(parse_hd2d_toybox_cdl_xml(cdl_txt, parsed_cdl, &err) && err.empty());
        }
        {
            std::ifstream sws(bundle_dir / "camera_sweep.json", std::ios::binary);
            std::string sw_txt((std::istreambuf_iterator<char>(sws)), std::istreambuf_iterator<char>());
            CHECK(sw_txt.find("captain.hd2d.toybox_camera_sweep.v1") != std::string::npos);
            CHECK(sw_txt.find("\"interpolation\":\"smoothstep\"") != std::string::npos);
        }
        {
            std::ifstream gs(bundle_dir / "resolve_import_guide.txt", std::ios::binary);
            std::string g_txt((std::istreambuf_iterator<char>(gs)), std::istreambuf_iterator<char>());
            CHECK(g_txt.find("classic_ref.bmp") != std::string::npos);
            CHECK(g_txt.find("hd2d_ref.bmp") != std::string::npos);
            CHECK(g_txt.find("depth_ref.bmp") != std::string::npos);
            CHECK(g_txt.find("look.cube") != std::string::npos);
            CHECK(g_txt.find("look.cdl") != std::string::npos);
        }
        {
            std::ifstream ms(bundle_dir / "resolve_bundle.json", std::ios::binary);
            std::string m_txt((std::istreambuf_iterator<char>(ms)), std::istreambuf_iterator<char>());
            CHECK(m_txt.find("captain.hd2d.toybox_resolve_bundle.v1") != std::string::npos);
            CHECK(m_txt.find("\"classic_ref\":\"classic_ref.bmp\"") != std::string::npos);
            CHECK(m_txt.find("\"hd2d_ref\":\"hd2d_ref.bmp\"") != std::string::npos);
            CHECK(m_txt.find("\"depth_ref\":\"depth_ref.bmp\"") != std::string::npos);
        }

        // ZeroAllocScope preserved on render hot path after Resolve bundle export.
        for (const auto mode_check : {
                 Hd2dToyboxCompareMode::classic_original,
                 Hd2dToyboxCompareMode::slot_a,
                 Hd2dToyboxCompareMode::depth_map}) {
            auto_r->set_compare_mode(mode_check);
            CHECK(auto_r->render_sandbox_frame());
            ZeroAllocScope post_bundle_guard;
            auto_r->step_frame(10u);
            CHECK(auto_r->render_sandbox_frame());
            CHECK(post_bundle_guard.count() == 0u);
        }

        const std::string sc_json = run_hd2d_toybox_self_check_json();
        CHECK(sc_json.find("\"all_checks_passed\":true") != std::string::npos);
        CHECK(sc_json.find("\"resolve_bundle_ok\":true") != std::string::npos);

        std::filesystem::remove_all(bundle_dir, ec);
    }

    // Authentic CT2 Stage 1..34 kits, CHR-ROM & sprite pack baking, live scene snapshot, and ZeroAllocScope.
    {
        auto live_r = std::make_unique<Hd2dToyboxRenderer>();
        CHECK(live_r->set_backend(Hd2dToyboxBackend::cpu, &err) && err.empty());
        CHECK(live_r->resize(320u, 180u));
        CHECK(live_r->texture_source() == Hd2dToyboxTextureSource::synthetic_fallback);
        CHECK(live_r->stage() == 1u);

        // Atomic Stage 1..34 bounds check
        CHECK(!live_r->set_stage(0u, &err) && !err.empty() && live_r->stage() == 1u);
        CHECK(!live_r->set_stage(35u, &err) && !err.empty() && live_r->stage() == 1u);
        CHECK(live_r->set_stage(1u, &err) && err.empty() && live_r->render_sandbox_frame());
        const std::uint64_t st1_hash = live_r->last_stats().frame_hash_fnv1a;
        CHECK(live_r->set_stage(7u, &err) && err.empty() && live_r->render_sandbox_frame());
        const std::uint64_t st7_hash = live_r->last_stats().frame_hash_fnv1a;
        CHECK(live_r->set_stage(15u, &err) && err.empty() && live_r->render_sandbox_frame());
        const std::uint64_t st15_hash = live_r->last_stats().frame_hash_fnv1a;
        CHECK(st1_hash != st7_hash && st7_hash != st15_hash && st1_hash != st15_hash);
        CHECK(live_r->last_stats().stage == 15u);

        // Synthetic minimal iNES ROM (16-byte header + 16KB PRG + 8KB CHR)
        const auto tmp_nes = std::filesystem::temp_directory_path(ec) / "captain_toybox_test_chr.nes";
        const auto bad_nes = std::filesystem::temp_directory_path(ec) / "captain_toybox_bad_chr.nes";
        {
            std::vector<std::uint8_t> rom(16u + 16384u + 8192u, 0u);
            rom[0] = 'N';
            rom[1] = 'E';
            rom[2] = 'S';
            rom[3] = 0x1Au;
            rom[4] = 1u; // 1x16KB PRG
            rom[5] = 1u; // 1x8KB CHR
            for (std::size_t k = 0u; k < 8192u; ++k) {
                rom[16u + 16384u + k] = static_cast<std::uint8_t>((k * 13u + 5u) & 0xFFu);
            }
            std::ofstream ns(tmp_nes, std::ios::binary | std::ios::trunc);
            ns.write(reinterpret_cast<const char*>(rom.data()), static_cast<std::streamsize>(rom.size()));
            std::ofstream bs(bad_nes, std::ios::binary | std::ios::trunc);
            bs.write("BAD!", 4);
        }
        CHECK(live_r->load_chr_rom_file(tmp_nes.u8string(), &err) && err.empty());
        CHECK(live_r->texture_source() == Hd2dToyboxTextureSource::chr_rom);
        CHECK(live_r->loaded_chr_tile_count() == 512u);
        CHECK(live_r->render_sandbox_frame());
        CHECK(live_r->last_stats().texture_source == Hd2dToyboxTextureSource::chr_rom);
        CHECK(live_r->last_stats().chr_tile_count == 512u);

        // Atomic rejection on corrupt CHR ROM or missing explicit override
        CHECK(!live_r->load_chr_rom_file(bad_nes.u8string(), &err) && !err.empty());
        CHECK(live_r->texture_source() == Hd2dToyboxTextureSource::chr_rom);
        CHECK(live_r->loaded_chr_tile_count() == 512u);
        CHECK(!live_r->discover_and_load_local_graphics(bad_nes.u8string(), "", &err) && !err.empty());
        CHECK(live_r->texture_source() == Hd2dToyboxTextureSource::chr_rom);

        // Live scene snapshot JSON roundtrip & telemetry fallback + atomic rejection
        const std::string bad_snap = "{\"schema\":\"wrong\",\"stage\":99}";
        CHECK(!live_r->load_live_scene_snapshot_json(bad_snap, &err) && !err.empty());
        CHECK(!live_r->has_live_scene_snapshot());

        const std::string snap_json =
            "{\"schema\":\"captain.hd2d.toybox_live_snapshot.v1\","
            "\"scene\":\"penalty_kick\",\"stage\":12,\"frame_index\":42,"
            "\"match_clock\":\"34:10\",\"score_home\":2,\"score_away\":1,"
            "\"camera\":{\"tilt_deg\":28.0,\"fov_deg\":40.0,\"camera_height\":1.15,\"zoom\":1.18,\"focal_distance\":0.47},"
            "\"actors\":["
            "{\"x\":0.40,\"y\":0.70,\"height_px\":0.0,\"depth\":0.44,\"scale\":3.2,\"away_team\":false,\"is_keeper\":false,\"flip_x\":false},"
            "{\"x\":0.76,\"y\":0.54,\"height_px\":2.0,\"depth\":0.62,\"scale\":2.7,\"away_team\":true,\"is_keeper\":true,\"flip_x\":true}],"
            "\"ball\":{\"x\":0.53,\"y\":0.65,\"height_px\":0.0,\"depth\":0.47,\"scale\":2.2}}";
        CHECK(live_r->load_live_scene_snapshot_json(snap_json, &err) && err.empty());
        CHECK(live_r->has_live_scene_snapshot());
        CHECK(live_r->showcase_scene() == Hd2dToyboxShowcaseScene::penalty_kick);
        CHECK(live_r->stage() == 12u);
        CHECK(live_r->render_sandbox_frame());
        CHECK(live_r->last_stats().live_snapshot_active);
        CHECK(live_r->last_stats().stage == 12u);

        // Telemetry fallback JSON parsing
        Hd2dToyboxLiveSceneSnapshot telem_snap{};
        const std::string telem_json =
            "{\"ok\":true,\"match_phase\":\"shot_resolution\",\"match_clock\":\"18:30\","
            "\"home_goals\":1,\"away_goals\":0,\"frame_index\":120,"
            "\"hd2d_camera\":{\"tilt_deg\":21.0,\"fov_deg\":44.0}}";
        CHECK(parse_hd2d_toybox_live_scene_snapshot_json(telem_json, telem_snap, &err) && err.empty());
        CHECK(telem_snap.valid && telem_snap.scene == Hd2dToyboxShowcaseScene::special_shot && telem_snap.has_camera);

        // ZeroAllocScope across all 8 scenes with CHR ROM + live snapshot active
        CHECK(live_r->render_sandbox_frame());
        {
            ZeroAllocScope chr_guard;
            for (const auto sc_item : {
                     Hd2dToyboxShowcaseScene::dribble,
                     Hd2dToyboxShowcaseScene::duel_clash,
                     Hd2dToyboxShowcaseScene::special_shot,
                     Hd2dToyboxShowcaseScene::ball_flight,
                     Hd2dToyboxShowcaseScene::keeper_save,
                     Hd2dToyboxShowcaseScene::goal_celebration,
                     Hd2dToyboxShowcaseScene::penalty_kick,
                     Hd2dToyboxShowcaseScene::story_cutscene}) {
                live_r->set_showcase_scene(sc_item);
                live_r->step_frame(15u);
                CHECK(live_r->render_sandbox_frame());
                const float sd = live_r->sample_scene_depth_at_uv(0.50f, 0.55f);
                CHECK(sd >= 0.0f && sd <= 1.0f);
            }
            CHECK(chr_guard.count() == 0u);
        }

        live_r->clear_live_scene_snapshot();
        CHECK(!live_r->has_live_scene_snapshot());
        live_r->clear_classic_graphics();
        CHECK(live_r->texture_source() == Hd2dToyboxTextureSource::synthetic_fallback);

#ifdef _WIN32
        // Optional host check if local_ct2_texture_pack is present on developer workstation.
        const std::filesystem::path dev_pack("F:/Captain-Majid-analysis/local_ct2_texture_pack/sprite_pack.json");
        if (std::filesystem::is_regular_file(dev_pack, ec)) {
            CHECK(live_r->load_sprite_pack_path(dev_pack.parent_path().u8string(), &err) && err.empty());
            CHECK(live_r->loaded_pack_sprite_count() > 50u);
            CHECK(live_r->render_sandbox_frame());
            ZeroAllocScope pack_guard;
            for (const auto sc_item : {
                     Hd2dToyboxShowcaseScene::dribble,
                     Hd2dToyboxShowcaseScene::duel_clash,
                     Hd2dToyboxShowcaseScene::special_shot,
                     Hd2dToyboxShowcaseScene::ball_flight,
                     Hd2dToyboxShowcaseScene::keeper_save,
                     Hd2dToyboxShowcaseScene::goal_celebration,
                     Hd2dToyboxShowcaseScene::penalty_kick,
                     Hd2dToyboxShowcaseScene::story_cutscene}) {
                live_r->set_showcase_scene(sc_item);
                live_r->step_frame(17u);
                CHECK(live_r->render_sandbox_frame());
            }
            CHECK(pack_guard.count() == 0u);

            // Verify alpha-keying eliminated opaque black corner boxes on sprite_pack balls (diorama_3d & ct2_eye_level).
            live_r->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);
            live_r->set_compare_mode(Hd2dToyboxCompareMode::classic_original);
            live_r->set_camera_view(Hd2dToyboxCameraView::diorama_3d);
            live_r->step_frame(1u);
            CHECK(live_r->render_sandbox_frame());
            {
                const auto* px = live_r->rgba_data();
                const std::uint32_t rw = live_r->width();
                const std::uint32_t rh = live_r->height();
                // Sample corner pixel of ball bounding box around (0.56, 0.70): in green turf, NOT opaque (0,0,0) square!
                const std::uint32_t bx = static_cast<std::uint32_t>(std::lround(0.56f * static_cast<float>(rw))) - 10u;
                const std::uint32_t by = static_cast<std::uint32_t>(std::lround(0.70f * static_cast<float>(rh))) - 20u;
                const std::size_t off = (static_cast<std::size_t>(by) * rw + bx) * 4u;
                CHECK(px[off + 1u] > px[off + 0u] + 30u); // green turf visible around ball circle
            }
        }
#endif

        std::filesystem::remove(tmp_nes, ec);
        std::filesystem::remove(bad_nes, ec);
    }

    run_ct2_eye_level_camera_tests();

    std::cout << "hd2d_toybox_session_tests: assertions=" << g_assertions << " failures=" << g_failures << '\n';
    return (g_failures == 0) ? 0 : 1;
}
