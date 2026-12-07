#include "captain/hd2d_gl_postprocess.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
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
#define CAPTAIN_HD2D_GL_NEW_THROW_SAL _NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#define CAPTAIN_HD2D_GL_CRTDECL __CRTDECL
#else
#define CAPTAIN_HD2D_GL_NEW_THROW_SAL
#define CAPTAIN_HD2D_GL_CRTDECL
#endif

CAPTAIN_HD2D_GL_NEW_THROW_SAL
void* CAPTAIN_HD2D_GL_CRTDECL operator new(std::size_t size) { return tracked_malloc(size); }
CAPTAIN_HD2D_GL_NEW_THROW_SAL
void* CAPTAIN_HD2D_GL_CRTDECL operator new[](std::size_t size) { return tracked_malloc(size); }
void CAPTAIN_HD2D_GL_CRTDECL operator delete(void* ptr) noexcept { std::free(ptr); }
void CAPTAIN_HD2D_GL_CRTDECL operator delete[](void* ptr) noexcept { std::free(ptr); }
void CAPTAIN_HD2D_GL_CRTDECL operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void CAPTAIN_HD2D_GL_CRTDECL operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }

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

void build_test_scene(
    std::uint32_t w,
    std::uint32_t h,
    std::vector<std::uint8_t>& out_rgba,
    std::vector<float>& out_depth) {
    const std::size_t px_count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    out_rgba.assign(px_count * 4u, 0u);
    out_depth.assign(px_count, 0.90f);
    for (std::uint32_t y = 0u; y < h; ++y) {
        for (std::uint32_t x = 0u; x < w; ++x) {
            const std::size_t di = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                   static_cast<std::size_t>(x);
            const std::size_t pi = di * 4u;
            const bool stripe = ((x / 6u) & 1u) != 0u;
            std::uint8_t r = stripe ? 34u : 56u;
            std::uint8_t g = stripe ? 128u : 158u;
            std::uint8_t b = stripe ? 52u : 68u;
            float d = (y < h / 4u) ? 0.95f : (0.15f + 0.70f * (static_cast<float>(y) / static_cast<float>(h)));

            // Foreground focal-plane sprite block
            if (x >= w / 3u && x < (w * 2u) / 3u && y >= h / 3u && y < (h * 2u) / 3u) {
                const bool jersey_band = (y % 4u) < 2u;
                r = jersey_band ? 236u : 48u;
                g = jersey_band ? 228u : 112u;
                b = jersey_band ? 210u : 224u;
                d = 0.50f;
            }
            // Bright specular spark for bloom test
            if (x >= w / 2u - 3u && x <= w / 2u + 3u && y >= h / 2u - 3u && y <= h / 2u + 3u) {
                r = 252u;
                g = 248u;
                b = 232u;
                d = 0.50f;
            }

            out_rgba[pi + 0u] = r;
            out_rgba[pi + 1u] = g;
            out_rgba[pi + 2u] = b;
            out_rgba[pi + 3u] = 255u;
            out_depth[di] = d;
        }
    }
}

int max_channel_diff(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    if (a.size() != b.size()) {
        return 255;
    }
    int worst = 0;
    for (std::size_t i = 0u; i < a.size(); ++i) {
        const int d = std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
        if (d > worst) {
            worst = d;
        }
    }
    return worst;
}

// Mock GL 3.3 Core dispatch for deterministic unit verification on all hosts (including POSIX headless).
struct MockGlState {
    const char* version_str = "3.3.0 Mock";
    unsigned int next_id = 1u;
    int fail_compile_on_call = 0;
    int compile_calls = 0;
    int tex3d_uploads = 0;
    int draw_calls = 0;
    int uniform_calls = 0;
    unsigned int last_tex3d_dim = 0u;
    std::vector<std::uint8_t> last_tex3d_bytes{};
    std::uint32_t fb_w = 0u;
    std::uint32_t fb_h = 0u;
};

MockGlState* g_mock_gl = nullptr;

const unsigned char* CAPTAIN_HD2D_GL_APIENTRY mock_glGetString(unsigned int name) {
    if (name == 0x1F02u && g_mock_gl != nullptr) {
        return reinterpret_cast<const unsigned char*>(g_mock_gl->version_str);
    }
    return reinterpret_cast<const unsigned char*>("Mock");
}
unsigned int CAPTAIN_HD2D_GL_APIENTRY mock_glCreateShader(unsigned int) {
    return g_mock_gl ? ++g_mock_gl->next_id : 1u;
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glShaderSource(unsigned int, int, const char* const*, const int*) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glCompileShader(unsigned int) {
    if (g_mock_gl != nullptr) {
        ++g_mock_gl->compile_calls;
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glGetShaderiv(unsigned int, unsigned int pname, int* params) {
    if (params == nullptr) {
        return;
    }
    if (pname == 0x8B81u && g_mock_gl != nullptr &&
        g_mock_gl->fail_compile_on_call > 0 &&
        g_mock_gl->compile_calls == g_mock_gl->fail_compile_on_call) {
        *params = 0;
        return;
    }
    *params = 1;
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDeleteShader(unsigned int) {}
unsigned int CAPTAIN_HD2D_GL_APIENTRY mock_glCreateProgram(void) {
    return g_mock_gl ? ++g_mock_gl->next_id : 2u;
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glAttachShader(unsigned int, unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glLinkProgram(unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glGetProgramiv(unsigned int, unsigned int, int* params) {
    if (params != nullptr) {
        *params = 1;
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glUseProgram(unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDeleteProgram(unsigned int) {}
int CAPTAIN_HD2D_GL_APIENTRY mock_glGetUniformLocation(unsigned int, const char*) {
    return 1;
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glUniform1i(int, int) {
    if (g_mock_gl != nullptr) {
        ++g_mock_gl->uniform_calls;
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glUniform1f(int, float) {
    if (g_mock_gl != nullptr) {
        ++g_mock_gl->uniform_calls;
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glUniform2f(int, float, float) {
    if (g_mock_gl != nullptr) {
        ++g_mock_gl->uniform_calls;
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glUniform3f(int, float, float, float) {
    if (g_mock_gl != nullptr) {
        ++g_mock_gl->uniform_calls;
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glGenVertexArrays(int n, unsigned int* arrays) {
    for (int i = 0; i < n; ++i) {
        arrays[i] = g_mock_gl ? ++g_mock_gl->next_id : static_cast<unsigned int>(i + 1);
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glBindVertexArray(unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDeleteVertexArrays(int, const unsigned int*) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glGenBuffers(int n, unsigned int* buffers) {
    for (int i = 0; i < n; ++i) {
        buffers[i] = g_mock_gl ? ++g_mock_gl->next_id : static_cast<unsigned int>(i + 1);
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glBindBuffer(unsigned int, unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glBufferData(unsigned int, std::ptrdiff_t, const void*, unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDeleteBuffers(int, const unsigned int*) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glGenTextures(int n, unsigned int* textures) {
    for (int i = 0; i < n; ++i) {
        textures[i] = g_mock_gl ? ++g_mock_gl->next_id : static_cast<unsigned int>(i + 1);
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glBindTexture(unsigned int, unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glTexParameteri(unsigned int, unsigned int, int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glTexImage2D(
    unsigned int, int, int, int w, int h, int, unsigned int, unsigned int, const void*) {
    if (g_mock_gl != nullptr) {
        g_mock_gl->fb_w = static_cast<std::uint32_t>(w);
        g_mock_gl->fb_h = static_cast<std::uint32_t>(h);
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glTexSubImage2D(
    unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glTexImage3D(
    unsigned int, int, int, int w, int h, int d, int, unsigned int, unsigned int, const void* pixels) {
    if (g_mock_gl != nullptr) {
        ++g_mock_gl->tex3d_uploads;
        g_mock_gl->last_tex3d_dim = static_cast<unsigned int>(w);
        if (pixels != nullptr && w > 0 && h > 0 && d > 0) {
            const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) *
                                  static_cast<std::size_t>(d) * 4u;
            g_mock_gl->last_tex3d_bytes.resize(n);
            std::memcpy(g_mock_gl->last_tex3d_bytes.data(), pixels, n);
        }
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glTexSubImage3D(
    unsigned int, int, int, int, int, int, int, int, unsigned int, unsigned int, const void*) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDeleteTextures(int, const unsigned int*) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDisable(unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glViewport(int, int, int, int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDrawArrays(unsigned int, int, int) {
    if (g_mock_gl != nullptr) {
        ++g_mock_gl->draw_calls;
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glEnableVertexAttribArray(unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glVertexAttribPointer(unsigned int, int, unsigned int, unsigned char, int, const void*) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glActiveTexture(unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glGenFramebuffers(int n, unsigned int* fbos) {
    for (int i = 0; i < n; ++i) {
        fbos[i] = g_mock_gl ? ++g_mock_gl->next_id : static_cast<unsigned int>(i + 1);
    }
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glBindFramebuffer(unsigned int, unsigned int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glFramebufferTexture2D(unsigned int, unsigned int, unsigned int, unsigned int, int) {}
void CAPTAIN_HD2D_GL_APIENTRY mock_glDeleteFramebuffers(int, const unsigned int*) {}
unsigned int CAPTAIN_HD2D_GL_APIENTRY mock_glCheckFramebufferStatus(unsigned int) {
    return 0x8CD5u;
}
void CAPTAIN_HD2D_GL_APIENTRY mock_glReadPixels(
    int, int, int w, int h, unsigned int, unsigned int, void* pixels) {
    if (pixels != nullptr && w > 0 && h > 0) {
        const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u;
        std::memset(pixels, 127, n);
    }
}
unsigned int CAPTAIN_HD2D_GL_APIENTRY mock_glGetError(void) {
    return 0u;
}

Hd2dGl33Dispatch make_mock_gl33_dispatch() {
    Hd2dGl33Dispatch d{};
    d.glGetString = mock_glGetString;
    d.glCreateShader = mock_glCreateShader;
    d.glShaderSource = mock_glShaderSource;
    d.glCompileShader = mock_glCompileShader;
    d.glGetShaderiv = mock_glGetShaderiv;
    d.glDeleteShader = mock_glDeleteShader;
    d.glCreateProgram = mock_glCreateProgram;
    d.glAttachShader = mock_glAttachShader;
    d.glLinkProgram = mock_glLinkProgram;
    d.glGetProgramiv = mock_glGetProgramiv;
    d.glUseProgram = mock_glUseProgram;
    d.glDeleteProgram = mock_glDeleteProgram;
    d.glGetUniformLocation = mock_glGetUniformLocation;
    d.glUniform1i = mock_glUniform1i;
    d.glUniform1f = mock_glUniform1f;
    d.glUniform2f = mock_glUniform2f;
    d.glUniform3f = mock_glUniform3f;
    d.glGenVertexArrays = mock_glGenVertexArrays;
    d.glBindVertexArray = mock_glBindVertexArray;
    d.glDeleteVertexArrays = mock_glDeleteVertexArrays;
    d.glGenBuffers = mock_glGenBuffers;
    d.glBindBuffer = mock_glBindBuffer;
    d.glBufferData = mock_glBufferData;
    d.glDeleteBuffers = mock_glDeleteBuffers;
    d.glGenTextures = mock_glGenTextures;
    d.glBindTexture = mock_glBindTexture;
    d.glTexParameteri = mock_glTexParameteri;
    d.glTexImage2D = mock_glTexImage2D;
    d.glTexSubImage2D = mock_glTexSubImage2D;
    d.glTexImage3D = mock_glTexImage3D;
    d.glTexSubImage3D = mock_glTexSubImage3D;
    d.glDeleteTextures = mock_glDeleteTextures;
    d.glDisable = mock_glDisable;
    d.glViewport = mock_glViewport;
    d.glDrawArrays = mock_glDrawArrays;
    d.glEnableVertexAttribArray = mock_glEnableVertexAttribArray;
    d.glVertexAttribPointer = mock_glVertexAttribPointer;
    d.glActiveTexture = mock_glActiveTexture;
    d.glGenFramebuffers = mock_glGenFramebuffers;
    d.glBindFramebuffer = mock_glBindFramebuffer;
    d.glFramebufferTexture2D = mock_glFramebufferTexture2D;
    d.glDeleteFramebuffers = mock_glDeleteFramebuffers;
    d.glCheckFramebufferStatus = mock_glCheckFramebufferStatus;
    d.glReadPixels = mock_glReadPixels;
    d.glGetError = mock_glGetError;
    return d;
}

void test_uniform_packing() {
    auto look = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::golden_sunset);
    look.dof_enabled = true;
    look.focal_distance = 0.48f;
    look.aperture_blur = 0.65f;
    look.near_falloff = 0.18f;
    look.far_falloff = 0.30f;
    look.bloom_threshold = 0.62f;
    look.bloom_intensity = 0.55f;
    look.rim_light_strength = 0.72f;
    look.warmth = 0.35f;
    look.contrast = 1.15f;
    look.saturation = 1.22f;
    look.lut_intensity = 0.80f;
    look.show_pixel_grid = true;

    const auto lut = make_synthetic_test_cube_lut(9u);
    const Hd2dGlPostprocessUniforms u = pack_hd2d_gl_postprocess_uniforms(
        look, 320u, 180u, Hd2dToyboxCompareMode::split_wipe, 0.38f, &lut);
    CHECK(std::fabs(u.width - 320.0f) < 1e-4f);
    CHECK(std::fabs(u.height - 180.0f) < 1e-4f);
    CHECK(std::fabs(u.texel_size_x - (1.0f / 320.0f)) < 1e-6f);
    CHECK(std::fabs(u.texel_size_y - (1.0f / 180.0f)) < 1e-6f);
    CHECK(u.dof_enabled == 1);
    CHECK(std::fabs(u.focal_distance - 0.48f) < 1e-4f);
    CHECK(std::fabs(u.aperture_blur - 0.65f) < 1e-4f);
    CHECK(std::fabs(u.bloom_intensity - 0.55f) < 1e-4f);
    CHECK(std::fabs(u.rim_light_strength - 0.72f) < 1e-4f);
    CHECK(std::fabs(u.lut_intensity - 0.80f) < 1e-4f);
    CHECK(std::fabs(u.lut_size - 9.0f) < 1e-4f);
    CHECK(u.compare_mode == static_cast<std::int32_t>(Hd2dToyboxCompareMode::split_wipe));
    CHECK(std::fabs(u.split_ratio - 0.38f) < 1e-4f);
    CHECK(u.show_pixel_grid == 1);

    // Null/invalid LUT clears LUT uniforms cleanly.
    const Hd2dGlPostprocessUniforms u_no_lut = pack_hd2d_gl_postprocess_uniforms(
        look, 320u, 180u, Hd2dToyboxCompareMode::slot_a, 1.5f, nullptr);
    CHECK(u_no_lut.lut_intensity == 0.0f);
    CHECK(u_no_lut.lut_size == 0.0f);
    CHECK(u_no_lut.split_ratio == 1.0f);
}

void test_shader_validators() {
    std::string err;
    const std::string vs = emit_hd2d_gl33_postprocess_vertex_shader();
    const std::string fs = emit_hd2d_gl33_postprocess_fragment_shader();
    CHECK(validate_hd2d_gl33_vertex_shader_source(vs, &err) && err.empty());
    CHECK(validate_hd2d_gl33_fragment_shader_source(fs, true, &err) && err.empty());

    // Reject malformed / sandbox-violating shaders cleanly.
    CHECK(!validate_hd2d_gl33_vertex_shader_source("", &err) && !err.empty());
    CHECK(!validate_hd2d_gl33_vertex_shader_source("#version 330 core\nvoid main() {}\n", &err));
    CHECK(!validate_hd2d_gl33_fragment_shader_source("#version 120\nvoid main(){}", false, &err));
    CHECK(!validate_hd2d_gl33_fragment_shader_source(
        "#version 330 core\n#include \"evil.glsl\"\nout vec4 FragColor;\nvoid main(){ FragColor = vec4(1.0); }\n",
        false, &err));
    CHECK(!validate_hd2d_gl33_fragment_shader_source(
        "#version 330 core\nout vec4 FragColor;\nvoid main(){ while(true){} FragColor = vec4(1.0); }\n",
        false, &err));
    CHECK(!validate_hd2d_gl33_fragment_shader_source(
        "#version 330 core\nout vec4 FragColor;\nvoid main(){ FragColor = vec4(1.0); }\n",
        true, &err));
}

void test_lut_texture_packing() {
    const auto lut = make_synthetic_test_cube_lut(9u);
    std::vector<std::uint8_t> packed;
    std::string err;
    CHECK(pack_hd2d_cube_lut_rgba8_3d(lut, packed, &err) && err.empty());
    CHECK(packed.size() == 9u * 9u * 9u * 4u);
    // Alpha channel always 255
    for (std::size_t i = 3u; i < packed.size(); i += 4u) {
        CHECK(packed[i] == 255u);
    }

    // Verify atomic preservation on invalid LUT.
    Hd2dCubeLut3D bad_lut{};
    bad_lut.size = 4u;
    const std::vector<std::uint8_t> sentinel = packed;
    CHECK(!pack_hd2d_cube_lut_rgba8_3d(bad_lut, packed, &err) && !err.empty());
    CHECK(packed == sentinel);
}

void test_cpu_fallback_and_atomic_errors() {
    auto pass = std::make_unique<Hd2dGlPostprocessPass>();
    std::string err;

    // Invalid init dims fail atomically.
    CHECK(!pass->initialize(0u, 48u, &err) && !err.empty());
    CHECK(!pass->status().initialized);
    CHECK(!pass->initialize(64u, 0u, &err) && !err.empty());
    CHECK(!pass->initialize(5000u, 48u, &err) && !err.empty());

    const std::uint32_t w = 64u;
    const std::uint32_t h = 48u;
    CHECK(pass->initialize(w, h, &err) && err.empty());
    CHECK(pass->status().initialized);

    std::vector<std::uint8_t> scene;
    std::vector<float> depth;
    build_test_scene(w, h, scene, depth);
    const std::size_t expected_bytes = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u;
    std::vector<std::uint8_t> out(expected_bytes, 0xA5u);
    const std::vector<std::uint8_t> sentinel_out = out;

    const auto def_look = make_default_hd2d_toybox_look();
    // Atomic buffer validation checks.
    CHECK(!pass->execute_cpu_reference(nullptr, expected_bytes, depth.data(), depth.size(),
        def_look, Hd2dToyboxCompareMode::slot_a, 0.5f, out.data(), out.size(), &err));
    CHECK(out == sentinel_out);
    CHECK(!pass->execute_cpu_reference(scene.data(), expected_bytes - 4u, depth.data(), depth.size(),
        def_look, Hd2dToyboxCompareMode::slot_a, 0.5f, out.data(), out.size(), &err));
    CHECK(out == sentinel_out);
    CHECK(!pass->execute_cpu_reference(scene.data(), expected_bytes, nullptr, 10u,
        def_look, Hd2dToyboxCompareMode::slot_a, 0.5f, out.data(), out.size(), &err));
    CHECK(out == sentinel_out);
    CHECK(!pass->execute_cpu_reference(scene.data(), expected_bytes, depth.data(), depth.size() - 1u,
        def_look, Hd2dToyboxCompareMode::slot_a, 0.5f, out.data(), out.size(), &err));
    CHECK(out == sentinel_out);

    // Valid LUT then invalid LUT preserves prior LUT atomically.
    const auto lut = make_synthetic_test_cube_lut(9u);
    CHECK(pass->set_lut(&lut, &err));
    CHECK(pass->status().lut_bound && pass->status().lut_size == 9u);
    Hd2dCubeLut3D bad_lut{};
    CHECK(!pass->set_lut(&bad_lut, &err));
    CHECK(pass->status().lut_bound && pass->status().lut_size == 9u);

    // CPU reference feature differentiation checks:
    std::vector<std::uint8_t> out_orig(expected_bytes, 0u);
    std::vector<std::uint8_t> out_nodof(expected_bytes, 0u);
    std::vector<std::uint8_t> out_dof(expected_bytes, 0u);
    std::vector<std::uint8_t> out_lut(expected_bytes, 0u);
    std::vector<std::uint8_t> out_split(expected_bytes, 0u);

    auto look_nodof = def_look;
    look_nodof.dof_enabled = false;
    look_nodof.rim_light_strength = 0.0f;
    look_nodof.bloom_intensity = 0.0f;
    look_nodof.contrast = 1.0f;
    look_nodof.saturation = 1.0f;
    look_nodof.warmth = 0.0f;
    look_nodof.ambient_r = 1.0f;
    look_nodof.ambient_g = 1.0f;
    look_nodof.ambient_b = 1.0f;
    look_nodof.floodlight_intensity = 0.0f;

    CHECK(pass->set_lut(nullptr, &err));
    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        look_nodof, Hd2dToyboxCompareMode::classic_original, 0.5f, out_orig.data(), out_orig.size(), &err));
    CHECK(out_orig == scene);

    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        look_nodof, Hd2dToyboxCompareMode::slot_a, 0.5f, out_nodof.data(), out_nodof.size(), &err));
    CHECK(out_nodof == scene);

    auto look_dof = look_nodof;
    look_dof.dof_enabled = true;
    look_dof.aperture_blur = 0.85f;
    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        look_dof, Hd2dToyboxCompareMode::slot_a, 0.5f, out_dof.data(), out_dof.size(), &err));
    CHECK(out_dof != out_nodof);

    // Focal-plane center pixel remains sharp while far background stripe blurs.
    const std::size_t center_idx = (static_cast<std::size_t>(h / 2u) * w + static_cast<std::size_t>(w / 2u)) * 4u;
    CHECK(out_dof[center_idx + 0u] == scene[center_idx + 0u]);

    // LUT grading shifts colors distinctly.
    CHECK(pass->set_lut(&lut, &err));
    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        def_look, Hd2dToyboxCompareMode::slot_a, 0.5f, out_lut.data(), out_lut.size(), &err));
    CHECK(out_lut != out_orig);

    // Split-wipe curtain check: left matches original, divider is (250,250,250), right matches graded.
    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        def_look, Hd2dToyboxCompareMode::split_wipe, 0.5f, out_split.data(), out_split.size(), &err));
    const std::size_t left_px = (static_cast<std::size_t>(h / 2u) * w + 4u) * 4u;
    const std::size_t div_px = (static_cast<std::size_t>(h / 2u) * w + (w / 2u)) * 4u;
    const std::size_t right_px = (static_cast<std::size_t>(h / 2u) * w + (w - 4u)) * 4u;
    CHECK(out_split[left_px + 0u] == scene[left_px + 0u]);
    CHECK(out_split[div_px + 0u] == 250u && out_split[div_px + 1u] == 250u && out_split[div_px + 2u] == 250u);
    CHECK(out_split[right_px + 0u] == out_lut[right_px + 0u]);

    // Zero-alloc steady CPU execution check.
    {
        ZeroAllocScope guard;
        for (int i = 0; i < 15; ++i) {
            CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), nullptr, 0u,
                def_look, Hd2dToyboxCompareMode::slot_a, 0.5f, out.data(), out.size(), &err));
        }
        CHECK(guard.count() == 0u);
    }
}

void test_mock_gl33_dispatch_and_rollback() {
    MockGlState state{};
    g_mock_gl = &state;
    const Hd2dGl33Dispatch dispatch = make_mock_gl33_dispatch();
    CHECK(dispatch.is_complete());

    // Version < 3.3 cleanly triggers CPU fallback.
    state.version_str = "2.1.0 Mock";
    {
        auto old_pass = std::make_unique<Hd2dGlPostprocessPass>(dispatch);
        CHECK(old_pass->status().using_cpu_fallback);
        CHECK(!old_pass->status().gl_context_available);
    }

    state.version_str = "3.3.0 Mock";
    auto pass = std::make_unique<Hd2dGlPostprocessPass>(dispatch);
    CHECK(!pass->status().using_cpu_fallback);
    CHECK(pass->status().gl_context_available);

    std::string err;
    CHECK(pass->initialize(64u, 48u, &err) && err.empty());
    CHECK(state.tex3d_uploads == 1 && state.last_tex3d_dim == 2u);

    const auto lut = make_synthetic_test_cube_lut(9u);
    CHECK(pass->set_lut(&lut, &err));
    CHECK(state.tex3d_uploads == 2 && state.last_tex3d_dim == 9u);
    CHECK(state.last_tex3d_bytes.size() == 9u * 9u * 9u * 4u);

    // Custom shader compile error rolls back atomically.
    state.fail_compile_on_call = state.compile_calls + 2;
    CHECK(!pass->set_custom_fragment_shader(
        "#version 330 core\nin vec2 vTexCoord;\nout vec4 FragColor;\nvoid main(){ FragColor = vec4(1.0); }\n",
        &err));
    CHECK(!pass->status().using_custom_shader);
    CHECK(pass->status().shader_rollbacks == 1u);

    // Valid custom shader swaps in cleanly, then clears cleanly.
    state.fail_compile_on_call = 0;
    CHECK(pass->set_custom_fragment_shader(
        "#version 330 core\nin vec2 vTexCoord;\nout vec4 FragColor;\nuniform sampler2D uSceneTex;\n"
        "void main(){ FragColor = texture(uSceneTex, vTexCoord); }\n",
        &err));
    CHECK(pass->status().using_custom_shader);
    pass->clear_custom_fragment_shader();
    CHECK(!pass->status().using_custom_shader);

    std::vector<std::uint8_t> scene;
    std::vector<float> depth;
    build_test_scene(64u, 48u, scene, depth);
    std::vector<std::uint8_t> out(scene.size(), 0u);
    const auto look = make_default_hd2d_toybox_look();

    {
        ZeroAllocScope guard;
        for (int f = 0; f < 20; ++f) {
            CHECK(pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
                look, Hd2dToyboxCompareMode::slot_a, 0.5f, out.data(), out.size(), &err));
        }
        CHECK(guard.count() == 0u);
    }
    CHECK(state.draw_calls == 20);
    CHECK(pass->status().gl_executions == 20u);

    pass->shutdown();
    g_mock_gl = nullptr;
}

void test_live_windows_gl33_gpu_parity() {
    Hd2dGlOffscreenContext ctx;
    std::string ctx_diag;
    if (!ctx.create(&ctx_diag)) {
        std::cout << "[HD2D_GL33_SKIP] " << ctx_diag << "\n";
        return;
    }

    auto pass = std::make_unique<Hd2dGlPostprocessPass>();
    CHECK(pass->status().gl_context_available);
    CHECK(!pass->status().using_cpu_fallback);

    const std::uint32_t w = 128u;
    const std::uint32_t h = 96u;
    std::string err;
    CHECK(pass->initialize(w, h, &err) && err.empty());

    std::vector<std::uint8_t> scene;
    std::vector<float> depth;
    build_test_scene(w, h, scene, depth);
    std::vector<std::uint8_t> gpu_out(scene.size(), 0u);
    std::vector<std::uint8_t> cpu_out(scene.size(), 0u);

    const auto lut9 = make_synthetic_test_cube_lut(9u);
    const auto lut17 = make_synthetic_test_cube_lut(17u);
    CHECK(pass->set_lut(&lut9, &err));

    const auto look_a = make_default_hd2d_toybox_look();
    auto look_b = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::golden_sunset);
    look_b.show_pixel_grid = true;

    // 1. Slot A (DoF + Rim + Bloom + Grade + 9x9x9 3D LUT) CPU vs GPU parity.
    CHECK(pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
        look_a, Hd2dToyboxCompareMode::slot_a, 0.5f, gpu_out.data(), gpu_out.size(), &err));
    CHECK(pass->status().last_gl_error == 0u);
    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        look_a, Hd2dToyboxCompareMode::slot_a, 0.5f, cpu_out.data(), cpu_out.size(), &err));
    CHECK(max_channel_diff(gpu_out, cpu_out) <= 2);

    // 2. Slot B (17x17x17 3D LUT + sunset grade + pixel grid) CPU vs GPU parity.
    CHECK(pass->set_lut(&lut17, &err));
    CHECK(pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
        look_b, Hd2dToyboxCompareMode::slot_b, 0.5f, gpu_out.data(), gpu_out.size(), &err));
    CHECK(pass->status().last_gl_error == 0u);
    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        look_b, Hd2dToyboxCompareMode::slot_b, 0.5f, cpu_out.data(), cpu_out.size(), &err));
    CHECK(max_channel_diff(gpu_out, cpu_out) <= 2);

    // 3. Classic original mode matches scene byte-for-byte on live GPU.
    CHECK(pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
        look_b, Hd2dToyboxCompareMode::classic_original, 0.5f, gpu_out.data(), gpu_out.size(), &err));
    CHECK(pass->status().last_gl_error == 0u);
    CHECK(gpu_out == scene);

    // 4. Split-wipe mode CPU vs GPU parity.
    CHECK(pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
        look_b, Hd2dToyboxCompareMode::split_wipe, 0.42f, gpu_out.data(), gpu_out.size(), &err));
    CHECK(pass->status().last_gl_error == 0u);
    CHECK(pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
        look_b, Hd2dToyboxCompareMode::split_wipe, 0.42f, cpu_out.data(), cpu_out.size(), &err));
    CHECK(max_channel_diff(gpu_out, cpu_out) <= 2);

    // 5. Custom shader swap + syntax error atomic rollback on real GPU.
    CHECK(!pass->set_custom_fragment_shader(
        "#version 330 core\nin vec2 vTexCoord;\nout vec4 FragColor;\nvoid main(){ FragColor = bad_token; }\n",
        &err));
    CHECK(!pass->status().using_custom_shader);
    CHECK(pass->status().shader_rollbacks == 1u);

    CHECK(pass->set_custom_fragment_shader(
        "#version 330 core\nin vec2 vTexCoord;\nout vec4 FragColor;\nuniform sampler2D uSceneTex;\n"
        "void main(){ FragColor = texture(uSceneTex, vTexCoord); }\n",
        &err));
    CHECK(pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
        look_a, Hd2dToyboxCompareMode::slot_a, 0.5f, gpu_out.data(), gpu_out.size(), &err));
    CHECK(pass->status().last_gl_error == 0u);
    CHECK(gpu_out == scene);
    pass->clear_custom_fragment_shader();

    // 6. Zero C++ heap allocations during steady live GPU post-process loop.
    {
        ZeroAllocScope guard;
        for (int f = 0; f < 30; ++f) {
            CHECK(pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
                look_a, Hd2dToyboxCompareMode::slot_a, 0.5f, gpu_out.data(), gpu_out.size(), &err));
        }
        CHECK(guard.count() == 0u);
    }

    std::cout << "[HD2D_GL33_PASS] " << pass->status().diagnostic
              << " gl_executions=" << pass->status().gl_executions << "\n";
    pass->shutdown();
    ctx.destroy();
}

} // namespace

int main() {
    test_uniform_packing();
    test_shader_validators();
    test_lut_texture_packing();
    test_cpu_fallback_and_atomic_errors();
    test_mock_gl33_dispatch_and_rollback();
    test_live_windows_gl33_gpu_parity();

    const std::string sc = run_hd2d_gl_postprocess_self_check_json();
    CHECK(sc.find("\"all_checks_passed\":true") != std::string::npos);

    std::cout << "hd2d_gl_postprocess_tests: assertions=" << g_assertions
              << " failures=" << g_failures << '\n';
    return (g_failures == 0) ? 0 : 1;
}
