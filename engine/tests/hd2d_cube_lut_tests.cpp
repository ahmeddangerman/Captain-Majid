#include "captain/hd2d_cube_lut.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <new>
#include <string>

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
#define CAPTAIN_LUT_NEW_THROW_SAL _NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_LUT_CRTDECL __CRTDECL
#else
#define CAPTAIN_LUT_NEW_THROW_SAL
#define CAPTAIN_LUT_CRTDECL
#endif

CAPTAIN_LUT_NEW_THROW_SAL
void* CAPTAIN_LUT_CRTDECL operator new(std::size_t size) { return tracked_malloc(size); }
CAPTAIN_LUT_NEW_THROW_SAL
void* CAPTAIN_LUT_CRTDECL operator new[](std::size_t size) { return tracked_malloc(size); }
void CAPTAIN_LUT_CRTDECL operator delete(void* ptr) noexcept { std::free(ptr); }
void CAPTAIN_LUT_CRTDECL operator delete[](void* ptr) noexcept { std::free(ptr); }
void CAPTAIN_LUT_CRTDECL operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void CAPTAIN_LUT_CRTDECL operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }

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
    const auto id = make_identity_cube_lut(17u, "identity_17");
    CHECK(id.is_valid());
    CHECK(id.entries.size() == 17u * 17u * 17u);

    for (float f : {0.0f, 0.13f, 0.5f, 0.87f, 1.0f}) {
        const auto s = id.sample_trilinear(f, 1.0f - f, 0.5f * f);
        CHECK(std::fabs(s.r - f) < 1e-4f);
        CHECK(std::fabs(s.g - (1.0f - f)) < 1e-4f);
        CHECK(std::fabs(s.b - 0.5f * f) < 1e-4f);
    }

    const auto warm = make_synthetic_test_cube_lut(9u);
    const std::string text = serialize_hd2d_cube_lut_text(warm);
    Hd2dCubeLut3D parsed{};
    std::string err;
    CHECK(parse_hd2d_cube_lut_text(text, parsed, &err));
    CHECK(err.empty());
    CHECK(parsed.title == warm.title);
    CHECK(parsed.size == 9u);
    CHECK(parsed.entries.size() == 9u * 9u * 9u);

    // Atomic rollback checks on malformed LUT inputs.
    Hd2dCubeLut3D sentinel = parsed;
    CHECK(!parse_hd2d_cube_lut_text("", sentinel, &err) && !err.empty());
    CHECK(sentinel.title == parsed.title && sentinel.size == parsed.size);
    CHECK(!parse_hd2d_cube_lut_text("LUT_1D_SIZE 32\n0 0 0\n", sentinel, &err));
    CHECK(sentinel.title == parsed.title);
    CHECK(!parse_hd2d_cube_lut_text("LUT_3D_SIZE 2\n0 0 0\n", sentinel, &err));
    CHECK(sentinel.size == parsed.size);
    CHECK(!parse_hd2d_cube_lut_text("LUT_3D_SIZE 2\nDOMAIN_MIN 1 1 1\nDOMAIN_MAX 0 0 0\n0 0 0\n", sentinel, &err));
    CHECK(sentinel.entries.size() == parsed.entries.size());

    // Resolve comments & custom domain scaling check.
    const char* custom_domain =
        "# DaVinci Resolve test LUT\n"
        "TITLE \"Custom Domain\"\n"
        "LUT_3D_SIZE 2\n"
        "DOMAIN_MIN 0.10 0.10 0.10\n"
        "DOMAIN_MAX 0.90 0.90 0.90\n"
        "0.0 0.0 0.0\n"
        "1.0 0.0 0.0\n"
        "0.0 1.0 0.0\n"
        "1.0 1.0 0.0\n"
        "0.0 0.0 1.0\n"
        "1.0 0.0 1.0\n"
        "0.0 1.0 1.0\n"
        "1.0 1.0 1.0\n";
    Hd2dCubeLut3D dom{};
    CHECK(parse_hd2d_cube_lut_text(custom_domain, dom, &err));
    const auto mid = dom.sample_trilinear(0.5f, 0.5f, 0.5f);
    CHECK(std::fabs(mid.r - 0.5f) < 1e-4f);
    CHECK(std::fabs(mid.g - 0.5f) < 1e-4f);
    CHECK(std::fabs(mid.b - 0.5f) < 1e-4f);

    // Zero-alloc hot path check.
    std::array<std::uint8_t, 64u * 4u> buf{};
    for (std::size_t i = 0u; i < buf.size(); ++i) {
        buf[i] = static_cast<std::uint8_t>((i * 37u) & 0xFFu);
    }
    {
        ZeroAllocScope guard;
        for (int iter = 0; iter < 120; ++iter) {
            const auto sample = warm.sample_trilinear(0.25f, 0.5f, 0.75f);
            (void)sample;
            warm.apply_rgba8_buffer(buf.data(), 64u, 0.85f);
        }
        CHECK(guard.count() == 0u);
    }

    const auto tex = warm.export_rgb8_3d_texture();
    CHECK(tex.size() == warm.entries.size() * 3u);

    // Temp disk load check.
    std::error_code ec;
    const auto tmp_path = std::filesystem::temp_directory_path(ec) / "captain_hd2d_cube_lut_test.cube";
    {
        std::ofstream f(tmp_path, std::ios::binary | std::ios::trunc);
        f.write(text.data(), static_cast<std::streamsize>(text.size()));
    }
    Hd2dCubeLut3D disk_lut{};
    CHECK(load_hd2d_cube_lut_file(tmp_path.u8string(), disk_lut, &err));
    CHECK(disk_lut.size == warm.size);
    std::filesystem::remove(tmp_path, ec);

    const std::string sc = run_hd2d_cube_lut_self_check_json();
    CHECK(sc.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(sc.find("\"synth_ok\":true") != std::string::npos);

    // Phase 1.6 Procedural 3D .cube LUT synthesis & split-tone presets.
    {
        Hd2dCubeLutMoodPreset parsed_preset = Hd2dCubeLutMoodPreset::classic_neutral;
        for (const auto p : {
                 Hd2dCubeLutMoodPreset::classic_neutral,
                 Hd2dCubeLutMoodPreset::stadium_golden_hour,
                 Hd2dCubeLutMoodPreset::championship_night,
                 Hd2dCubeLutMoodPreset::cool_drizzle,
                 Hd2dCubeLutMoodPreset::retro_crt_warm}) {
            const std::string_view sv = to_string(p);
            CHECK(!sv.empty());
            CHECK(parse_hd2d_cube_lut_mood_preset(sv, parsed_preset) && parsed_preset == p);
        }
        parsed_preset = Hd2dCubeLutMoodPreset::retro_crt_warm;
        CHECK(!parse_hd2d_cube_lut_mood_preset("unknown_mood_lut", parsed_preset));
        CHECK(parsed_preset == Hd2dCubeLutMoodPreset::retro_crt_warm);

        // classic_neutral matches identity at 17^3 and 33^3.
        for (const std::uint32_t sz : {17u, 33u}) {
            const auto neutral_params = make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::classic_neutral, sz);
            const auto neutral_lut = synthesize_hd2d_cube_lut(neutral_params);
            CHECK(neutral_lut.is_valid());
            CHECK(neutral_lut.size == sz);
            CHECK(neutral_lut.entries.size() == static_cast<std::size_t>(sz) * sz * sz);
            for (float f : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
                const auto s = neutral_lut.sample_trilinear(f, 1.0f - f, 0.5f * f);
                CHECK(std::fabs(s.r - f) < 1e-4f);
                CHECK(std::fabs(s.g - (1.0f - f)) < 1e-4f);
                CHECK(std::fabs(s.b - 0.5f * f) < 1e-4f);
            }
        }

        // Golden hour vs Championship night produce distinct warm vs cool grades + valid DaVinci .cube text.
        const auto golden_params = make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::stadium_golden_hour, 17u);
        const auto night_params = make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::championship_night, 33u);
        const auto golden_lut = synthesize_hd2d_cube_lut(golden_params);
        const auto night_lut = synthesize_hd2d_cube_lut(night_params);
        CHECK(golden_lut.is_valid() && golden_lut.size == 17u);
        CHECK(night_lut.is_valid() && night_lut.size == 33u);

        const auto g_mid = golden_lut.sample_trilinear(0.5f, 0.5f, 0.5f);
        const auto n_mid = night_lut.sample_trilinear(0.5f, 0.5f, 0.5f);
        CHECK(g_mid.r > g_mid.b);
        CHECK(n_mid.b > n_mid.r);

        const std::string golden_cube_txt = serialize_hd2d_cube_lut_text(golden_lut);
        Hd2dCubeLut3D golden_rt{};
        CHECK(parse_hd2d_cube_lut_text(golden_cube_txt, golden_rt, &err));
        CHECK(golden_rt.size == 17u);
        CHECK(golden_rt.entries.size() == 17u * 17u * 17u);

        // Split-tone Lift/Gamma/Gain & highlight rolloff curve verification.
        auto lgg = make_default_cube_lut_synth_params(17u);
        lgg.lift = Hd2dCubeLutRgb{0.12f, 0.02f, -0.02f};
        lgg.gain = Hd2dCubeLutRgb{1.35f, 1.35f, 1.35f};
        lgg.highlight_rolloff = 0.0f;
        const auto black_lifted = evaluate_hd2d_cube_lut_synth_rgb(lgg, 0.0f, 0.0f, 0.0f);
        CHECK(black_lifted.r > 0.10f && black_lifted.b < 0.001f);
        const auto hard_hi = evaluate_hd2d_cube_lut_synth_rgb(lgg, 0.85f, 0.85f, 0.85f);
        lgg.highlight_rolloff = 1.0f;
        const auto soft_hi = evaluate_hd2d_cube_lut_synth_rgb(lgg, 0.85f, 0.85f, 0.85f);
        CHECK(hard_hi.r >= 0.99f && soft_hi.r < hard_hi.r && soft_hi.r > 0.60f);

        // Atomic failure on invalid size + ZeroAllocScope on pre-reserved runtime slot & hot grading.
        Hd2dCubeLut3D pre_slot{};
        pre_slot.title.reserve(64u);
        pre_slot.entries.reserve(33u * 33u * 33u);
        CHECK(synthesize_hd2d_cube_lut_into(golden_params, pre_slot, &err));
        auto bad_params = golden_params;
        bad_params.size = 1u;
        CHECK(!synthesize_hd2d_cube_lut_into(bad_params, pre_slot, &err) && !err.empty());
        CHECK(pre_slot.size == 17u);

        {
            ZeroAllocScope synth_guard;
            CHECK(synthesize_hd2d_cube_lut_into(night_params, pre_slot, &err));
            for (int iter = 0; iter < 60; ++iter) {
                const auto s = pre_slot.sample_trilinear(0.4f, 0.6f, 0.2f);
                (void)s;
                pre_slot.apply_rgba8_buffer(buf.data(), 64u, 0.85f);
            }
            CHECK(synth_guard.count() == 0u);
        }

        // Strict outside-Git-repo path guard & atomic .cube write/reload.
        CHECK(!save_hd2d_cube_lut_file("illegal_inside_repo.cube", golden_lut, &err));
        CHECK(!err.empty());
        const auto cwd_build_illegal = std::filesystem::current_path(ec) / "build" / "illegal_inside_repo.cube";
        CHECK(!save_hd2d_cube_lut_file(cwd_build_illegal.u8string(), golden_lut, &err));
        const auto fake_repo = std::filesystem::temp_directory_path(ec) / "captain_fake_repo_guard";
        CHECK(!save_hd2d_cube_lut_file((fake_repo / "sub" / "illegal.cube").u8string(), golden_lut, &err, fake_repo.u8string()));
        CHECK(!save_hd2d_cube_lut_file((std::filesystem::temp_directory_path(ec) / "bad_ext.txt").u8string(), golden_lut, &err));

        const auto ext_cube = std::filesystem::temp_directory_path(ec) / "captain_phase16_synth_test.cube";
        CHECK(save_hd2d_cube_lut_file(ext_cube.u8string(), golden_lut, &err));
        CHECK(err.empty());
        Hd2dCubeLut3D reloaded{};
        CHECK(load_hd2d_cube_lut_file(ext_cube.u8string(), reloaded, &err));
        CHECK(reloaded.size == 17u && reloaded.entries.size() == golden_lut.entries.size());
        std::filesystem::remove(ext_cube, ec);

        const std::string params_json = serialize_hd2d_cube_lut_synth_params_json(golden_params);
        CHECK(params_json.find("\"schema\":\"captain.hd2d.cube_lut_synth.v1\"") != std::string::npos);
        CHECK(params_json.find("\"preset\":\"stadium_golden_hour\"") != std::string::npos);
    }

    std::cout << "hd2d_cube_lut_tests: assertions=" << g_assertions << " failures=" << g_failures << '\n';
    return (g_failures == 0) ? 0 : 1;
}
