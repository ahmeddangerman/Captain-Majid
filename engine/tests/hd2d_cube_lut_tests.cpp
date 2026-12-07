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

    std::cout << "hd2d_cube_lut_tests: assertions=" << g_assertions << " failures=" << g_failures << '\n';
    return (g_failures == 0) ? 0 : 1;
}
