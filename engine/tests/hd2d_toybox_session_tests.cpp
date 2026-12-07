#include "captain/hd2d_cube_lut.hpp"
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

    auto grid_look = sunset;
    grid_look.show_pixel_grid = true;
    Hd2dToyboxLookSpec parsed_grid{};
    CHECK(parse_hd2d_toybox_look_json(serialize_hd2d_toybox_look_json(grid_look), parsed_grid, &err));
    CHECK(parsed_grid.show_pixel_grid);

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

    // Classic original comparison & split-wipe reveal differ cleanly.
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

    std::cout << "hd2d_toybox_session_tests: assertions=" << g_assertions << " failures=" << g_failures << '\n';
    return (g_failures == 0) ? 0 : 1;
}
