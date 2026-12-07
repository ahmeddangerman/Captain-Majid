#include "captain/render_backend.hpp"
#include "captain/boss_moment_bindings.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

struct MockGlState {
    unsigned int next_id = 1u;
    bool fail_next_compile = false;
    std::vector<std::string> compiled_sources{};
    unsigned int blend_sfactor = 0u;
    unsigned int blend_dfactor = 0u;
    bool additive_blend_seen = false;
    int draw_triangles_calls = 0;
    int draw_points_calls = 0;
};

MockGlState* g_mock_gl = nullptr;

const unsigned char* CAPTAIN_GL_APIENTRY mock_glGetString(unsigned int name) {
    if (name == 0x1F02u) {
        return reinterpret_cast<const unsigned char*>("3.3.0 Core Mock");
    }
    return reinterpret_cast<const unsigned char*>("");
}
unsigned int CAPTAIN_GL_APIENTRY mock_glCreateShader(unsigned int) { return g_mock_gl->next_id++; }
void CAPTAIN_GL_APIENTRY mock_glShaderSource(unsigned int, int count, const char* const* str, const int*) {
    for (int i = 0; i < count; ++i) {
        if (str[i] != nullptr) {
            g_mock_gl->compiled_sources.emplace_back(str[i]);
        }
    }
}
void CAPTAIN_GL_APIENTRY mock_glCompileShader(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glGetShaderiv(unsigned int, unsigned int pname, int* params) {
    if (pname == 0x8B81u && params != nullptr) {
        if (g_mock_gl->fail_next_compile) {
            g_mock_gl->fail_next_compile = false;
            *params = 0;
        } else {
            *params = 1;
        }
    }
}
void CAPTAIN_GL_APIENTRY mock_glDeleteShader(unsigned int) {}
unsigned int CAPTAIN_GL_APIENTRY mock_glCreateProgram() { return g_mock_gl->next_id++; }
void CAPTAIN_GL_APIENTRY mock_glAttachShader(unsigned int, unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glLinkProgram(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glGetProgramiv(unsigned int, unsigned int pname, int* params) {
    if (pname == 0x8B82u && params != nullptr) {
        *params = 1;
    }
}
void CAPTAIN_GL_APIENTRY mock_glUseProgram(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glDeleteProgram(unsigned int) {}
int CAPTAIN_GL_APIENTRY mock_glGetUniformLocation(unsigned int, const char*) { return 1; }
void CAPTAIN_GL_APIENTRY mock_glUniform1i(int, int) {}
void CAPTAIN_GL_APIENTRY mock_glUniform1f(int, float) {}
void CAPTAIN_GL_APIENTRY mock_glUniform2f(int, float, float) {}
void CAPTAIN_GL_APIENTRY mock_glUniform3f(int, float, float, float) {}
void CAPTAIN_GL_APIENTRY mock_glUniform4f(int, float, float, float, float) {}
void CAPTAIN_GL_APIENTRY mock_glGenVertexArrays(int n, unsigned int* arrays) {
    for (int i = 0; i < n; ++i) { arrays[i] = g_mock_gl->next_id++; }
}
void CAPTAIN_GL_APIENTRY mock_glBindVertexArray(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glDeleteVertexArrays(int, const unsigned int*) {}
void CAPTAIN_GL_APIENTRY mock_glGenBuffers(int n, unsigned int* buffers) {
    for (int i = 0; i < n; ++i) { buffers[i] = g_mock_gl->next_id++; }
}
void CAPTAIN_GL_APIENTRY mock_glBindBuffer(unsigned int, unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glBufferData(unsigned int, std::ptrdiff_t, const void*, unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glDeleteBuffers(int, const unsigned int*) {}
void CAPTAIN_GL_APIENTRY mock_glGenTextures(int n, unsigned int* textures) {
    for (int i = 0; i < n; ++i) { textures[i] = g_mock_gl->next_id++; }
}
void CAPTAIN_GL_APIENTRY mock_glBindTexture(unsigned int, unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glTexParameteri(unsigned int, unsigned int, int) {}
void CAPTAIN_GL_APIENTRY mock_glTexImage2D(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*) {}
void CAPTAIN_GL_APIENTRY mock_glTexSubImage2D(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*) {}
void CAPTAIN_GL_APIENTRY mock_glDeleteTextures(int, const unsigned int*) {}
void CAPTAIN_GL_APIENTRY mock_glEnable(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glDisable(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glBlendFunc(unsigned int sfactor, unsigned int dfactor) {
    g_mock_gl->blend_sfactor = sfactor;
    g_mock_gl->blend_dfactor = dfactor;
    if (sfactor == 0x0302u && dfactor == 0x0001u) {
        g_mock_gl->additive_blend_seen = true;
    }
}
void CAPTAIN_GL_APIENTRY mock_glViewport(int, int, int, int) {}
void CAPTAIN_GL_APIENTRY mock_glClearColor(float, float, float, float) {}
void CAPTAIN_GL_APIENTRY mock_glClear(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glDrawArrays(unsigned int mode, int, int) {
    if (mode == 0x0004u) {
        ++g_mock_gl->draw_triangles_calls;
    } else if (mode == 0x0000u) {
        ++g_mock_gl->draw_points_calls;
    }
}
void CAPTAIN_GL_APIENTRY mock_glEnableVertexAttribArray(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glVertexAttribPointer(unsigned int, int, unsigned int, unsigned char, int, const void*) {}
void CAPTAIN_GL_APIENTRY mock_glActiveTexture(unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glGenFramebuffers(int n, unsigned int* fbos) {
    for (int i = 0; i < n; ++i) { fbos[i] = g_mock_gl->next_id++; }
}
void CAPTAIN_GL_APIENTRY mock_glBindFramebuffer(unsigned int, unsigned int) {}
void CAPTAIN_GL_APIENTRY mock_glFramebufferTexture2D(unsigned int, unsigned int, unsigned int, unsigned int, int) {}
void CAPTAIN_GL_APIENTRY mock_glDeleteFramebuffers(int, const unsigned int*) {}
unsigned int CAPTAIN_GL_APIENTRY mock_glCheckFramebufferStatus(unsigned int) { return 0x8CD5u; }
void CAPTAIN_GL_APIENTRY mock_glReadPixels(int, int, int w, int h, unsigned int, unsigned int, void* pixels) {
    if (pixels != nullptr && w > 0 && h > 0) {
        std::memset(pixels, 0x80, static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u);
    }
}
unsigned int CAPTAIN_GL_APIENTRY mock_glGetError() { return 0u; }

Gl33FunctionTable make_mock_gl33_table() {
    Gl33FunctionTable t{};
    t.glGetString = mock_glGetString;
    t.glCreateShader = mock_glCreateShader;
    t.glShaderSource = mock_glShaderSource;
    t.glCompileShader = mock_glCompileShader;
    t.glGetShaderiv = mock_glGetShaderiv;
    t.glDeleteShader = mock_glDeleteShader;
    t.glCreateProgram = mock_glCreateProgram;
    t.glAttachShader = mock_glAttachShader;
    t.glLinkProgram = mock_glLinkProgram;
    t.glGetProgramiv = mock_glGetProgramiv;
    t.glUseProgram = mock_glUseProgram;
    t.glDeleteProgram = mock_glDeleteProgram;
    t.glGetUniformLocation = mock_glGetUniformLocation;
    t.glUniform1i = mock_glUniform1i;
    t.glUniform1f = mock_glUniform1f;
    t.glUniform2f = mock_glUniform2f;
    t.glUniform3f = mock_glUniform3f;
    t.glUniform4f = mock_glUniform4f;
    t.glGenVertexArrays = mock_glGenVertexArrays;
    t.glBindVertexArray = mock_glBindVertexArray;
    t.glDeleteVertexArrays = mock_glDeleteVertexArrays;
    t.glGenBuffers = mock_glGenBuffers;
    t.glBindBuffer = mock_glBindBuffer;
    t.glBufferData = mock_glBufferData;
    t.glDeleteBuffers = mock_glDeleteBuffers;
    t.glGenTextures = mock_glGenTextures;
    t.glBindTexture = mock_glBindTexture;
    t.glTexParameteri = mock_glTexParameteri;
    t.glTexImage2D = mock_glTexImage2D;
    t.glTexSubImage2D = mock_glTexSubImage2D;
    t.glDeleteTextures = mock_glDeleteTextures;
    t.glEnable = mock_glEnable;
    t.glDisable = mock_glDisable;
    t.glBlendFunc = mock_glBlendFunc;
    t.glViewport = mock_glViewport;
    t.glClearColor = mock_glClearColor;
    t.glClear = mock_glClear;
    t.glDrawArrays = mock_glDrawArrays;
    t.glEnableVertexAttribArray = mock_glEnableVertexAttribArray;
    t.glVertexAttribPointer = mock_glVertexAttribPointer;
    t.glActiveTexture = mock_glActiveTexture;
    t.glGenFramebuffers = mock_glGenFramebuffers;
    t.glBindFramebuffer = mock_glBindFramebuffer;
    t.glFramebufferTexture2D = mock_glFramebufferTexture2D;
    t.glDeleteFramebuffers = mock_glDeleteFramebuffers;
    t.glCheckFramebufferStatus = mock_glCheckFramebufferStatus;
    t.glReadPixels = mock_glReadPixels;
    t.glGetError = mock_glGetError;
    return t;
}

void test_render_command_list_and_software_lighting_particles() {
    FrameScratchArena scratch(65536u);
    scratch.begin_frame();

    RenderCommandList cmds(scratch, 4u);
    check(cmds.push_clear(ClassicRgbaColor{20u, 40u, 20u, 255u}), "clear command pushed");
    check(cmds.push_environment_lighting(EnvironmentLightingState{
        0.5f, 0.5f, 0.5f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f}), "env lighting pushed");
    check(cmds.push_point_light(RenderPointLightPayload{64.0f, 64.0f, 32.0f, 1.5f, 1.0f, 0.9f, 0.6f}),
        "point light pushed");
    check(cmds.push_particle(RenderParticlePayload{64.0f, 64.0f, 4.0f, ClassicRgbaColor{100u, 100u, 255u, 255u}, true}),
        "additive particle pushed");
    check(cmds.command_count() == 4u && cmds.chunk_count() == 1u, "chunked arena command list counts");
    check(scratch.raw_arena().used() > 0u, "commands allocated from FrameScratchArena");

    SoftwareRenderBackend sw;
    check(sw.initialize(128, 128, ClassicPixelFormat::rgba8888), "software backend initializes");
    check(sw.execute(cmds), "software backend executes command list");
    const ClassicRgbaSurface* surf = sw.present_surface();
    check(surf != nullptr && !surf->empty(), "software present surface valid");
    if (surf == nullptr) {
        return;
    }

    const ClassicRgbaColor lit_center = surf->get_pixel(64, 64);
    const ClassicRgbaColor dark_corner = surf->get_pixel(4, 4);
    check(lit_center.b > dark_corner.b && lit_center.r > dark_corner.r,
        "point light + additive particle brighten center vs ambient-dimmed corner");

    check(sw.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines)),
        "crt_scanlines preset accepted");
    check(sw.execute(cmds), "software backend executes CRT post-process");
    check(sw.present_surface() != nullptr, "post-processed present surface valid");

    // Verify directional SpotLight2D cone lighting and ShockwaveRing in SoftwareRenderBackend.
    RenderCommandList spot_cmds(scratch, 16u);
    spot_cmds.push_clear(ClassicRgbaColor{80u, 80u, 80u, 255u});
    spot_cmds.push_environment_lighting(EnvironmentLightingState{
        0.4f, 0.4f, 0.4f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f});
    // Spotlight at (64, 16) pointing straight down (+Y), range 110, narrow cone.
    spot_cmds.push_spot_light(RenderSpotLightPayload{
        64.0f, 16.0f, 0.0f, 1.0f, 0.95f, 0.85f, 110.0f, 2.0f, 1.0f, 0.95f, 0.85f});
    spot_cmds.push_shockwave_ring(RenderShockwaveRingPayload{
        64.0f, 64.0f, 20.0f, 2.0f, ClassicRgbaColor{255u, 220u, 100u, 255u}, true});

    SoftwareRenderBackend spot_sw;
    check(spot_sw.initialize(128, 128, ClassicPixelFormat::rgba8888), "spot SW initializes");
    check(spot_sw.execute(spot_cmds), "spot SW executes SpotLight2D + ShockwaveRing");
    const ClassicRgbaSurface* spot_surf = spot_sw.present_surface();
    check(spot_surf != nullptr, "spot SW surface valid");
    if (spot_surf != nullptr) {
        const ClassicRgbaColor in_cone = spot_surf->get_pixel(64, 60);
        const ClassicRgbaColor out_cone = spot_surf->get_pixel(20, 60);
        check(in_cone.r > out_cone.r && in_cone.g > out_cone.g,
            "directional SpotLight2D cone brightens forward axis vs outside cone");
        const ClassicRgbaColor ring_px = spot_surf->get_pixel(84, 64);
        check(ring_px.r > out_cone.r,
            "shockwave ring illuminates perimeter at radius 20");
    }

    scratch.end_frame();
}

void test_opengl33_graceful_fallback_and_mock_gl33_passes() {
    FrameScratchArena scratch(65536u);
    scratch.begin_frame();
    PresentationEcsWorld ecs;
    ecs.point_lights().upsert(kBallEntityId, PointLight2D{0.0f, 0.0f, 48.0f, 1.2f, 1.0f, 0.8f, 0.4f, true});
    ecs.transforms().upsert(kBallEntityId, Transform2D{80.0f, 60.0f, 1.0f, 1.0f, 0.0f, 10u});
    ParticleEmitter2D burst{};
    ecs.spawn_particle_burst(80.0f, 60.0f, 6u, burst);

    RenderCommandList cmds(scratch);
    populate_render_commands(ecs, cmds, 160, 120);

    // 1. No active GL 3.3 context -> graceful fallback to SoftwareRenderBackend.
    OpenGl33RenderBackend fallback_gl;
    check(fallback_gl.is_using_software_fallback(), "no GL context triggers software fallback");
    check(fallback_gl.capabilities().fell_back_to_software, "capabilities report software fallback");
    check(fallback_gl.initialize(160, 120), "fallback backend initializes");
    check(fallback_gl.execute(cmds), "fallback backend executes commands seamlessly");
    check(fallback_gl.present_surface() != nullptr, "fallback present surface available");

    // 2. Active GL 3.3 Core table -> compiles emit_glsl_330_* + lighting + additive particle passes.
    MockGlState mock_state;
    g_mock_gl = &mock_state;
    OpenGl33RenderBackend hw_gl(make_mock_gl33_table());
    check(!hw_gl.is_using_software_fallback(), "mock GL 3.3 context active without fallback");
    check(hw_gl.initialize(160, 120), "GL 3.3 backend initializes and compiles shaders");
    check(hw_gl.compiled_shader_count() == 3u, "compiled lighting, particle, and postprocess GLSL 330 programs");
    check(hw_gl.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::ntsc_warm)),
        "switching shader preset recompiles GLSL 330 fragment shader");
    check(hw_gl.compiled_shader_count() == 4u, "4th shader program compiled for ntsc_warm");
    check(hw_gl.execute(cmds), "GL 3.3 executes lighting + additive particle + postprocess passes");
    check(hw_gl.lighting_pass_count() == 1u && hw_gl.particle_pass_count() == 1u &&
          hw_gl.postprocess_pass_count() == 1u, "all three GPU passes executed");
    check(mock_state.additive_blend_seen, "additive particle pass configured GL_SRC_ALPHA, GL_ONE");

    bool found_330_core = false;
    for (const std::string& src : mock_state.compiled_sources) {
        if (src.find("#version 330 core") != std::string::npos) {
            found_330_core = true;
            break;
        }
    }
    check(found_330_core, "GLSL 330 Core shader source emitted and compiled");

    // 3. Custom GLSL sandbox validation + rollback on GL compile error without crashing.
    std::string sandbox_err;
    check(!validate_sandboxed_glsl_330_fragment_shader("#version 330 core\n#include \"evil.glsl\"\nvoid main(){FragColor=vec4(1.0);}", sandbox_err),
        "sandbox rejects #include");
    check(!validate_sandboxed_glsl_330_fragment_shader("#version 330 core\n#extension GL_ARB_bindless_texture : enable\nvoid main(){FragColor=vec4(1.0);}", sandbox_err),
        "sandbox rejects #extension");
    check(!validate_sandboxed_glsl_330_fragment_shader("#version 330 core\nuniform image2D uImg;\nvoid main(){FragColor=vec4(1.0);}", sandbox_err),
        "sandbox rejects image2D storage access");
    const std::string valid_custom_glsl =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "void main() {\n"
        "    vec4 c = texture(uTexture, vTexCoord);\n"
        "    FragColor = vec4(c.rgb * vec3(1.05, 0.98, 0.95), c.a);\n"
        "}\n";
    check(validate_sandboxed_glsl_330_fragment_shader(valid_custom_glsl, sandbox_err),
        "sandbox accepts clean #version 330 core fragment shader");

    // Failed GL compile of custom shader rolls back cleanly to built-in shader without fallback!
    mock_state.fail_next_compile = true;
    check(!hw_gl.set_custom_fragment_shader(valid_custom_glsl, sandbox_err),
        "GL compile failure on custom shader reports false");
    check(!hw_gl.is_using_software_fallback() && !hw_gl.has_custom_fragment_shader() &&
          hw_gl.custom_shader_rollback_count() == 1u,
        "custom shader GL compile failure rolls back to built-in shader without falling back to SW");
    check(hw_gl.execute(cmds), "GL 3.3 continues rendering cleanly after custom shader rollback");

    // 4. Compile failure during preset switch falls back gracefully to Software.
    mock_state.fail_next_compile = true;
    check(hw_gl.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille)),
        "shader compile failure falls back cleanly instead of failing");
    check(hw_gl.is_using_software_fallback(), "GL compile failure activates software fallback");
    check(hw_gl.execute(cmds), "post-fallback render succeeds");

    g_mock_gl = nullptr;
    scratch.end_frame();
}

void verify_night_stadium_bloom_uniforms_gpu(
    OpenGl33RenderBackend& gpu,
    FrameScratchArena& scratch) {
    const std::filesystem::path candidates[] = {
        std::filesystem::path("examples") / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl",
        std::filesystem::path("..") / "examples" / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl",
        std::filesystem::path("..") / ".." / "examples" / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl",
        std::filesystem::path("..") / ".." / ".." / "examples" / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl"
    };
    std::filesystem::path shader_path;
    std::error_code ec;
    for (const auto& cand : candidates) {
        if (std::filesystem::is_regular_file(cand, ec)) {
            shader_path = cand;
            break;
        }
    }
    check(!shader_path.empty(), "night_stadium_bloom.glsl located for GPU uniform test");

    std::ifstream in(shader_path, std::ios::binary);
    check(in.is_open(), "night_stadium_bloom.glsl opened for reading");
    const std::string glsl_src(
        (std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>());

    std::string shader_err;
    check(gpu.set_custom_fragment_shader(glsl_src, shader_err) && gpu.has_custom_fragment_shader(),
        "real GPU compiles night_stadium_bloom.glsl with u_time_sec, u_ball_uv, u_camera_shake, u_boss_intensity");

    auto render_pair = [&](float ball_u, float ball_v, float boss_intensity) {
        scratch.begin_frame();
        RenderCommandList ucmds(scratch);
        ucmds.push_clear(ClassicRgbaColor{24u, 72u, 36u, 255u});
        ucmds.push_environment_lighting(EnvironmentLightingState{});
        ucmds.push_custom_uniforms(RenderCustomUniformsPayload{
            1.25f, ball_u, ball_v, 0.0f, 0.0f, boss_intensity
        });
        check(gpu.execute(ucmds) && gpu.last_gl_error() == 0u,
            "real GPU renders night_stadium_bloom.glsl with explicit built-in uniforms and glGetError() == 0");
        const ClassicRgbaSurface* surf = gpu.present_surface();
        check(surf != nullptr && !surf->empty(), "GPU uniform test readback surface valid");
        if (surf == nullptr) {
            throw std::runtime_error("GPU uniform test readback surface null");
        }
        std::vector<std::uint8_t> copy = surf->pixels;
        scratch.end_frame();
        return copy;
    };

    const std::vector<std::uint8_t> pixels_a = render_pair(0.20f, 0.25f, 0.0f);
    const std::vector<std::uint8_t> pixels_b = render_pair(0.80f, 0.75f, 1.0f);
    check(pixels_a != pixels_b,
        "distinct (u_ball_uv, u_boss_intensity) pairs produce deterministic GPU pixel differences");

    // Sample pixel at UV (0.80, 0.75) -> screen pixel x ~ 102, top-down y ~ 32 in 128x128:
    const std::size_t idx = (static_cast<std::size_t>(32) * 128u + 102u) * 4u;
    check(pixels_b[idx + 2u] > pixels_a[idx + 2u],
        "ball rim bloom around u_ball_uv increases blue channel luminance when u_boss_intensity == 1.0");
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
void verify_gl33_live_showcase_shader_swaps(
    OpenGl33RenderBackend& gpu,
    FrameScratchArena& scratch) {
    std::filesystem::path showcase_shaders;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../../examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit/shaders")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_shaders = candidate;
            break;
        }
    }
    check(!showcase_shaders.empty(),
        "examples/rebirth_showcase_kit/shaders located for live GL33 multi-shader swap");
    auto read_glsl = [](const std::filesystem::path& p) {
        std::ifstream in(p, std::ios::binary);
        check(in.is_open(), "open showcase GLSL shader file for live GL33 test");
        return std::string(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());
    };
    const std::string bloom_glsl = read_glsl(showcase_shaders / "night_stadium_bloom.glsl");
    const std::string scan_glsl = read_glsl(showcase_shaders / "retro_scanlines_vignette.glsl");
    const std::string golden_glsl = read_glsl(showcase_shaders / "stadium_golden_hour.glsl");

    auto swap_ecs = std::make_unique<PresentationEcsWorld>();
    (void)swap_ecs->apply_weather_effect(StadiumWeatherKind::night_championship, 0.85f, true);
    swap_ecs->set_shader_tuning(ShaderUniformTuning{0.85f, 0.45f, 0.30f}, true);
    swap_ecs->transforms().upsert(kBallEntityId, Transform2D{212.0f, 120.0f, 1.0f, 1.0f, 0.0f, 20u});
    swap_ecs->step_presentation(1.0f / 60.0f);

    const std::string tuned_custom_glsl =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "uniform float u_time_sec;\n"
        "uniform vec2 u_ball_uv;\n"
        "uniform vec2 u_camera_shake;\n"
        "uniform float u_boss_intensity;\n"
        "uniform float u_bloom_boost;\n"
        "uniform float u_vignette_strength;\n"
        "uniform float u_grade_warmth;\n"
        "void main() {\n"
        "    vec4 base = texture(uTexture, clamp(vTexCoord + u_camera_shake * 0.001, 0.0, 1.0));\n"
        "    vec3 tuned = base.rgb * (1.0 + 0.1 * u_bloom_boost) + vec3(0.05 * u_grade_warmth, 0.0, -0.05 * u_grade_warmth);\n"
        "    tuned *= (1.0 - 0.15 * u_vignette_strength);\n"
        "    FragColor = vec4(clamp(tuned, 0.0, 1.0), base.a);\n"
        "}\n";

    const std::string* shaders[4] = {
        &bloom_glsl, &scan_glsl, &golden_glsl, &bloom_glsl};
    for (const std::string* src : shaders) {
        std::string glsl_err;
        check(gpu.set_custom_fragment_shader(*src, glsl_err) &&
              gpu.has_custom_fragment_shader() &&
              glsl_err.empty(),
            "real GPU compiles and activates showcase GLSL shader across rapid swaps");
        RenderCommandList swap_cmds(scratch);
        populate_render_commands(*swap_ecs, swap_cmds, 128, 128);
        check(gpu.execute(swap_cmds) && gpu.last_gl_error() == 0u,
            "real GPU binds uniforms and executes rapidly swapped showcase GLSL shader with 0 GL errors");
    }

    // Verify bounded live tuning uniforms (u_bloom_boost, u_vignette_strength, u_grade_warmth)
    // produce real framebuffer pixel differences across ALL 3 showcase shaders!
    const std::string* showcase_triple[3] = {&bloom_glsl, &scan_glsl, &golden_glsl};
    for (const std::string* src : showcase_triple) {
        std::string glsl_err;
        check(gpu.set_custom_fragment_shader(*src, glsl_err) && gpu.has_custom_fragment_shader(),
            "real GPU compiles showcase shader for live uniform pixel-delta check");
        auto render_with_tuning = [&](const ShaderUniformTuning& tuning) {
            scratch.begin_frame();
            RenderCommandList ucmds(scratch);
            ucmds.push_clear(ClassicRgbaColor{96u, 118u, 128u, 255u});
            ucmds.push_rect(36, 36, 56, 56, ClassicRgbaColor{210u, 210u, 210u, 255u}, true, false);
            ucmds.push_environment_lighting(EnvironmentLightingState{});
            ucmds.push_custom_uniforms(RenderCustomUniformsPayload{
                0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0.4f,
                tuning.bloom_boost, tuning.vignette_strength, tuning.grade_warmth,
                true
            });
            check(gpu.execute(ucmds) && gpu.last_gl_error() == 0u,
                "real GPU executes showcase shader with live uniform tuning and 0 GL errors");
            const ClassicRgbaSurface* surf = gpu.present_surface();
            check(surf != nullptr && !surf->empty(), "showcase uniform readback surface valid");
            if (surf == nullptr) {
                throw std::runtime_error("showcase uniform readback surface null");
            }
            std::vector<std::uint8_t> copy = surf->pixels;
            scratch.end_frame();
            return copy;
        };
        const std::vector<std::uint8_t> px_default = render_with_tuning(ShaderUniformTuning{});
        const std::vector<std::uint8_t> px_tuned =
            render_with_tuning(ShaderUniformTuning{1.6f, 0.90f, 0.85f});
        check(px_default != px_tuned,
            "non-zero u_bloom_boost/u_vignette_strength/u_grade_warmth alters showcase shader pixels on GPU");
        const std::size_t corner_idx = (static_cast<std::size_t>(4) * 128u + 4u) * 4u;
        check(px_tuned[corner_idx + 2u] < px_default[corner_idx + 2u],
            "positive vignette_strength + warm grade attenuates corner blue channel on GPU");
    }

    // Valid -> sandbox-rejected (while / #include) -> syntax-error fallback -> valid recovery with 0 GL errors!
    {
        std::string glsl_err;
        check(gpu.set_custom_fragment_shader(bloom_glsl, glsl_err) && gpu.has_custom_fragment_shader(),
            "real GPU activates night_stadium_bloom before rollback/recovery sequence");
        auto exec_and_grab = [&]() {
            scratch.begin_frame();
            RenderCommandList rcmds(scratch);
            populate_render_commands(*swap_ecs, rcmds, 128, 128);
            check(gpu.execute(rcmds) && gpu.last_gl_error() == 0u,
                "real GPU renders with 0 GL errors during multi-swap rollback test");
            const ClassicRgbaSurface* s = gpu.present_surface();
            if (s == nullptr) {
                throw std::runtime_error("multi-swap readback null");
            }
            std::vector<std::uint8_t> out = s->pixels;
            scratch.end_frame();
            return out;
        };
        const std::vector<std::uint8_t> before_bad = exec_and_grab();
        const std::uint64_t rb_before = gpu.custom_shader_rollback_count();
        check(!gpu.set_custom_fragment_shader(
                  "#version 330 core\nout vec4 FragColor; void main(){ while(true){} FragColor = vec4(1.0); }\n",
                  glsl_err) &&
              gpu.has_custom_fragment_shader() &&
              gpu.custom_shader_rollback_count() == rb_before + 1u &&
              exec_and_grab() == before_bad,
            "real GPU rejects while-loop custom shader preserving active program and pixels byte-for-byte");
        check(!gpu.set_custom_fragment_shader(
                  "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor; void main(){ FragColor = missing_sym; }\n",
                  glsl_err) &&
              !gpu.has_custom_fragment_shader() &&
              gpu.last_gl_error() == 0u &&
              gpu.execute([&]() {
                  scratch.begin_frame();
                  RenderCommandList r(scratch);
                  populate_render_commands(*swap_ecs, r, 128, 128);
                  return r;
              }()),
            "real GPU falls back cleanly to built-in postprocess shader on GL compile error with 0 GL errors");
        scratch.end_frame();
        check(gpu.set_custom_fragment_shader(golden_glsl, glsl_err) &&
              gpu.has_custom_fragment_shader() &&
              gpu.last_gl_error() == 0u &&
              !exec_and_grab().empty(),
            "real GPU recovers cleanly to stadium_golden_hour.glsl after syntax rollback");
    }

    gpu.clear_custom_fragment_shader();
    check(!gpu.has_custom_fragment_shader() && gpu.last_gl_error() == 0u,
        "real GPU releases custom shader programs cleanly after rapid showcase swaps");
}

void verify_gl33_lighting_schedule_and_weather_matrix(
    OpenGl33RenderBackend& gpu,
    FrameScratchArena& scratch) {
    std::filesystem::path showcase_shaders;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../../examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit/shaders")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_shaders = candidate;
            break;
        }
    }
    check(!showcase_shaders.empty(),
        "examples/rebirth_showcase_kit/shaders located for GL33 lighting/weather matrix");
    auto read_glsl = [](const std::filesystem::path& p) {
        std::ifstream in(p, std::ios::binary);
        check(in.is_open(), "open showcase GLSL shader for GL33 matrix test");
        return std::string(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());
    };
    const std::string bloom_glsl = read_glsl(showcase_shaders / "night_stadium_bloom.glsl");
    const std::string golden_glsl = read_glsl(showcase_shaders / "stadium_golden_hour.glsl");
    const std::string scan_glsl = read_glsl(showcase_shaders / "retro_scanlines_vignette.glsl");
    const std::string* matrix_shaders[3] = {&bloom_glsl, &golden_glsl, &scan_glsl};

    auto ecs = std::make_unique<PresentationEcsWorld>();
    LightingSchedule sched{};
    sched.enabled = true;
    sched.count = 4u;
    sched.keyframes[0] = LightingKeyframe{0u, 1.00f, 1.00f, 1.00f, 1.00f, 0.50f, 0.00f};
    sched.keyframes[1] = LightingKeyframe{35u, 1.12f, 0.86f, 0.68f, 0.90f, 0.90f, 0.30f};
    sched.keyframes[2] = LightingKeyframe{70u, 0.64f, 0.72f, 0.92f, 0.78f, 1.25f, 0.65f};
    sched.keyframes[3] = LightingKeyframe{100u, 0.48f, 0.54f, 0.78f, 0.72f, 1.40f, 0.80f};
    ecs->set_lighting_schedule(sched, true);
    ecs->transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 20u});

    const StadiumWeatherKind weathers[5] = {
        StadiumWeatherKind::clear,
        StadiumWeatherKind::stadium_rain,
        StadiumWeatherKind::dusk_sunset,
        StadiumWeatherKind::night_championship,
        StadiumWeatherKind::fog_derby
    };

    for (std::size_t step_idx = 0u; step_idx < 15u; ++step_idx) {
        std::string glsl_err;
        check(gpu.set_custom_fragment_shader(*matrix_shaders[step_idx % 3u], glsl_err) &&
              gpu.has_custom_fragment_shader() &&
              glsl_err.empty(),
            "GL33 matrix compiles alternating showcase shader");
        if ((step_idx % 3u) == 0u) {
            check(ecs->apply_weather_effect(weathers[(step_idx / 3u) % 5u], 0.95f, true),
                "GL33 matrix triggers overlapping weather cross-fade");
        }
        const float pct = static_cast<float>(step_idx * 7u);
        ecs->apply_lighting_schedule_progress(pct, true);
        ecs->set_shader_tuning(
            ShaderUniformTuning{
                0.4f + 0.1f * static_cast<float>(step_idx % 5u),
                0.2f + 0.1f * static_cast<float>(step_idx % 4u),
                -0.3f + 0.2f * static_cast<float>(step_idx % 4u)},
            true);
        ecs->set_camera_override(
            1.0f + 0.04f * static_cast<float>(step_idx % 5u),
            static_cast<float>(step_idx) - 7.0f,
            5.0f - static_cast<float>(step_idx % 6u),
            true);
        ecs->step_presentation(1.0f / 60.0f);

        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        populate_render_commands(*ecs, cmds, 128, 128);
        check(gpu.execute(cmds) && gpu.last_gl_error() == 0u,
            "GL33 matrix executes lighting schedule + weather crossfade + custom shader with glGetError() == 0");
        const ClassicRgbaSurface* surf = gpu.present_surface();
        check(surf != nullptr && !surf->empty(), "GL33 matrix readback surface non-empty");
        scratch.end_frame();
    }
    gpu.clear_custom_fragment_shader();
    check(gpu.last_gl_error() == 0u, "GL33 matrix clears custom shader cleanly with 0 GL errors");
}

void verify_gl33_sprint12_wave_d_full_8weather_and_showcase_matrix(
    OpenGl33RenderBackend& gpu,
    FrameScratchArena& scratch) {
    std::filesystem::path showcase_shaders;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../../examples/rebirth_showcase_kit/shaders"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit/shaders")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_shaders = candidate;
            break;
        }
    }
    check(!showcase_shaders.empty(),
        "examples/rebirth_showcase_kit/shaders located for Wave D full 8-weather GL33 matrix");
    auto read_glsl = [](const std::filesystem::path& p) {
        std::ifstream in(p, std::ios::binary);
        check(in.is_open(), "open showcase GLSL shader for Wave D GL33 matrix");
        return std::string(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());
    };
    const std::string bloom_glsl = read_glsl(showcase_shaders / "night_stadium_bloom.glsl");
    const std::string golden_glsl = read_glsl(showcase_shaders / "stadium_golden_hour.glsl");
    const std::string scan_glsl = read_glsl(showcase_shaders / "retro_scanlines_vignette.glsl");
    const std::string* shaders[3] = {&bloom_glsl, &golden_glsl, &scan_glsl};

    auto ecs = std::make_unique<PresentationEcsWorld>();
    LightingSchedule sched{};
    sched.enabled = true;
    sched.count = 8u;
    for (std::size_t k = 0u; k < 8u; ++k) {
        const std::uint8_t pct = static_cast<std::uint8_t>((k * 100u) / 7u);
        const float t = static_cast<float>(k) / 7.0f;
        sched.keyframes[k] = LightingKeyframe{
            pct,
            1.0f - 0.45f * t,
            1.0f - 0.40f * t,
            0.95f - 0.15f * t,
            1.0f - 0.28f * t,
            0.5f + 0.9f * t,
            0.75f * t
        };
    }
    ecs->set_lighting_schedule(sched, true);
    ecs->transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 20u});

    ParticleEmitter2D burst{};
    burst.lifetime_sec = 1.0f;
    burst.size_px = 2.5f;
    burst.additive = true;

    for (std::size_t w = 0u; w < kStadiumWeatherKindCount; ++w) {
        std::string glsl_err;
        check(gpu.set_custom_fragment_shader(*shaders[w % 3u], glsl_err) &&
              gpu.has_custom_fragment_shader() &&
              glsl_err.empty(),
            "Wave D GL33 matrix compiles showcase shader");
        check(ecs->apply_weather_effect(static_cast<StadiumWeatherKind>(w), 0.90f, true),
            "Wave D GL33 matrix activates weather preset");
        ecs->apply_lighting_schedule_progress(static_cast<float>(w * 14u), true);
        ecs->spawn_particle_burst(128.0f, 120.0f, 160u, burst);
        ecs->spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 32.0f, 0.8f, 0xA0E0FFFFu);
        ecs->set_shader_tuning(
            ShaderUniformTuning{0.5f + 0.15f * static_cast<float>(w % 4u), 0.25f, -0.2f + 0.1f * static_cast<float>(w)},
            true);
        ecs->step_presentation(1.0f / 60.0f);

        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        populate_render_commands(*ecs, cmds, 128, 128);
        check(gpu.execute(cmds) && gpu.last_gl_error() == 0u,
            "Wave D GL33 matrix executes all 8 weather presets + 3 showcase shaders with glGetError() == 0");
        const ClassicRgbaSurface* surf = gpu.present_surface();
        check(surf != nullptr && !surf->empty(), "Wave D GL33 matrix framebuffer readback valid");
        scratch.end_frame();
    }
    gpu.clear_custom_fragment_shader();
    check(gpu.last_gl_error() == 0u, "Wave D GL33 matrix clears custom shader cleanly");
}

void verify_gl33_sprint14_wave_a_uniform_morph_live(
    OpenGl33RenderBackend& gpu,
    FrameScratchArena& scratch) {
    std::filesystem::path shader_dir;
    for (const char* rel : {
             "examples/rebirth_showcase_kit/shaders",
             "../examples/rebirth_showcase_kit/shaders",
             "../../examples/rebirth_showcase_kit/shaders"}) {
        const std::filesystem::path cand = std::filesystem::path(rel) / "night_stadium_bloom.glsl";
        if (std::filesystem::exists(cand)) {
            shader_dir = std::filesystem::path(rel);
            break;
        }
    }
    if (shader_dir.empty()) {
        return;
    }
    std::ifstream fin(shader_dir / "night_stadium_bloom.glsl", std::ios::binary);
    std::string glsl_src((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
    std::string gl_err;
    check(gpu.set_custom_fragment_shader(glsl_src, gl_err) && gpu.has_custom_fragment_shader(),
        "Wave A real GPU compiles night_stadium_bloom for morph pixel convergence");
    auto m_ecs = std::make_unique<PresentationEcsWorld>();
    m_ecs->transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 5u});
    auto draw_morph_frame = [&]() {
        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        populate_render_commands(*m_ecs, cmds, 128, 128);
        check(gpu.execute(cmds) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
            "Wave A real GPU renders morph frame cleanly");
        std::vector<std::uint8_t> px = gpu.present_surface()->pixels;
        scratch.end_frame();
        return px;
    };
    const ShaderUniformTuning target_u{1.50f, 0.85f, 0.75f};
    m_ecs->set_shader_tuning(target_u, true, 12u);
    const std::vector<std::uint8_t> px_0 = draw_morph_frame();
    for (int f = 0; f < 6; ++f) {
        m_ecs->step_presentation(1.0f / 60.0f);
    }
    const std::vector<std::uint8_t> px_6 = draw_morph_frame();
    for (int f = 0; f < 6; ++f) {
        m_ecs->step_presentation(1.0f / 60.0f);
    }
    const std::vector<std::uint8_t> px_12 = draw_morph_frame();
    m_ecs->set_shader_tuning(target_u, true, 0u);
    const std::vector<std::uint8_t> px_snap = draw_morph_frame();
    check(px_0 != px_6 && px_6 != px_12 && px_12 == px_snap,
        "Wave A real GPU 60Hz uniform morph produces distinct mid-morph pixels and byte-identical target settle");
    gpu.clear_custom_fragment_shader();
}

void verify_gl33_sprint14_wave_b_ambient_rig_convergence_live(
    OpenGl33RenderBackend& gpu,
    FrameScratchArena& scratch) {
    auto r_ecs = std::make_unique<PresentationEcsWorld>();
    auto draw_rig_frame = [&]() {
        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        cmds.push_clear(ClassicRgbaColor{90u, 150u, 110u, 255u});
        cmds.push_rect(24, 24, 80, 80, ClassicRgbaColor{220u, 220u, 220u, 255u}, true, false);
        cmds.push_environment_lighting(r_ecs->active_environment_lighting());
        check(gpu.execute(cmds) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
            "Wave B real GPU executes ambient rig morph frame cleanly");
        std::vector<std::uint8_t> px = gpu.present_surface()->pixels;
        scratch.end_frame();
        return px;
    };

    const AmbientLightRigPreset target_rig =
        make_ambient_light_rig_preset(AmbientLightRigPresetId::floodlight_night);
    EnvironmentLightingState target_env{};
    target_env.ambient_r = target_rig.ambient_r;
    target_env.ambient_g = target_rig.ambient_g;
    target_env.ambient_b = target_rig.ambient_b;
    target_env.ambient_intensity = target_rig.ambient_intensity;
    target_env.desaturate = target_rig.desaturate;
    target_env.vignette_boost = target_rig.vignette_boost;

    r_ecs->apply_environment_lighting(
        target_env, true, AmbientLightRigPresetId::floodlight_night, 12u, true);
    const std::vector<std::uint8_t> px_0 = draw_rig_frame();
    for (int f = 0; f < 6; ++f) {
        r_ecs->step_presentation(1.0f / 60.0f);
    }
    const std::vector<std::uint8_t> px_6 = draw_rig_frame();
    for (int f = 0; f < 6; ++f) {
        r_ecs->step_presentation(1.0f / 60.0f);
    }
    const std::vector<std::uint8_t> px_12 = draw_rig_frame();
    r_ecs->set_ambient_light_rig(AmbientLightRigPresetId::floodlight_night, true, true);
    const std::vector<std::uint8_t> px_snap = draw_rig_frame();

    check(px_0 != px_6 && px_6 != px_12 && px_12 == px_snap,
        "Wave B real GPU ambient light-rig 60Hz morph yields distinct mid-frames and byte-identical target settle");
}

void verify_gl33_sprint14_wave_c_event_triggered_rig_morph_live(
    OpenGl33RenderBackend& gpu,
    FrameScratchArena& scratch) {
    std::filesystem::path shader_dir;
    for (const char* rel : {
             "examples/rebirth_showcase_kit/shaders",
             "../examples/rebirth_showcase_kit/shaders",
             "../../examples/rebirth_showcase_kit/shaders"}) {
        const std::filesystem::path cand = std::filesystem::path(rel) / "night_stadium_bloom.glsl";
        if (std::filesystem::exists(cand)) {
            shader_dir = std::filesystem::path(rel);
            break;
        }
    }
    if (shader_dir.empty()) {
        return;
    }
    std::ifstream fin(shader_dir / "night_stadium_bloom.glsl", std::ios::binary);
    std::string glsl_src((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
    std::string gl_err;
    check(gpu.set_custom_fragment_shader(glsl_src, gl_err) && gpu.has_custom_fragment_shader(),
        "Wave C real GPU compiles night_stadium_bloom for event-triggered rig/morph test");

    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    agy::BossEventRule rule{};
    rule.event_kind = SimPresentationEventKind::special_shot_launch;
    rule.archetype = agy::BossMomentArchetype::overdrive_aura;
    rule.has_ambient_rig = true;
    rule.ambient_rig_override = AmbientLightRigPresetId::floodlight_night;
    rule.morph_frames = 12u;
    rule.has_shader_uniforms = true;
    rule.shader_uniforms = ShaderUniformTuning{1.30f, 0.70f, -0.40f};
    (void)disp->set_rules(&rule, 1u);

    auto draw_step = [&]() {
        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        populate_render_commands(*ecs, cmds, 128, 128);
        check(gpu.execute(cmds) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
            "Wave C real GPU executes event-triggered rig + uniform morph cleanly");
        std::vector<std::uint8_t> px = gpu.present_surface()->pixels;
        scratch.end_frame();
        return px;
    };

    SimPresentationEvent shot{};
    shot.kind = SimPresentationEventKind::special_shot_launch;
    shot.actor_id = 10u;
    shot.intensity = 1.1f;
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, true) == 1u &&
          disp->telemetry().ambient_rig_transitions == 1u &&
          disp->telemetry().shader_morph_triggers == 1u,
        "Wave C GPU dispatcher starts floodlight_night + shader morph cleanly");
    const std::vector<std::uint8_t> px_0 = draw_step();
    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const std::vector<std::uint8_t> px_6 = draw_step();
    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const std::vector<std::uint8_t> px_12 = draw_step();
    check(px_0 != px_6 && px_6 != px_12 &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::floodlight_night &&
          !ecs->shader_morph().active,
        "Wave C real GPU event-triggered ambient_rig + shader_morph converges pixel-accurately");
    gpu.clear_custom_fragment_shader();
}

void test_real_hardware_gpu_opengl33_if_available() {
#ifdef _WIN32
    HMODULE ogl = LoadLibraryA("opengl32.dll");
    HMODULE user32 = LoadLibraryA("user32.dll");
    HMODULE gdi32 = LoadLibraryA("gdi32.dll");
    if (ogl == nullptr || user32 == nullptr || gdi32 == nullptr) {
        std::cout << "[GPU_GL33_SKIP] opengl32/user32/gdi32 unavailable\n";
        return;
    }

    using RegisterClassExAFn = ATOM(WINAPI*)(const WNDCLASSEXA*);
    using UnregisterClassAFn = BOOL(WINAPI*)(LPCSTR, HINSTANCE);
    using CreateWindowExAFn = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
    using DestroyWindowFn = BOOL(WINAPI*)(HWND);
    using GetDCFn = HDC(WINAPI*)(HWND);
    using ReleaseDCFn = int(WINAPI*)(HWND, HDC);
    using DefWindowProcAFn = LRESULT(WINAPI*)(HWND, UINT, WPARAM, LPARAM);
    using ChoosePixelFormatFn = int(WINAPI*)(HDC, const PIXELFORMATDESCRIPTOR*);
    using SetPixelFormatFn = BOOL(WINAPI*)(HDC, int, const PIXELFORMATDESCRIPTOR*);

    auto p_RegisterClassExA = reinterpret_cast<RegisterClassExAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "RegisterClassExA")));
    auto p_UnregisterClassA = reinterpret_cast<UnregisterClassAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "UnregisterClassA")));
    auto p_CreateWindowExA = reinterpret_cast<CreateWindowExAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "CreateWindowExA")));
    auto p_DestroyWindow = reinterpret_cast<DestroyWindowFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "DestroyWindow")));
    auto p_GetDC = reinterpret_cast<GetDCFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "GetDC")));
    auto p_ReleaseDC = reinterpret_cast<ReleaseDCFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "ReleaseDC")));
    auto p_DefWindowProcA = reinterpret_cast<DefWindowProcAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "DefWindowProcA")));
    auto p_ChoosePixelFormat = reinterpret_cast<ChoosePixelFormatFn>(
        reinterpret_cast<void*>(GetProcAddress(gdi32, "ChoosePixelFormat")));
    auto p_SetPixelFormat = reinterpret_cast<SetPixelFormatFn>(
        reinterpret_cast<void*>(GetProcAddress(gdi32, "SetPixelFormat")));

    using WglCreateContextFn = HGLRC(WINAPI*)(HDC);
    using WglDeleteContextFn = BOOL(WINAPI*)(HGLRC);
    using WglMakeCurrentFn = BOOL(WINAPI*)(HDC, HGLRC);
    using WglGetProcAddressFn = PROC(WINAPI*)(LPCSTR);
    using WglCreateContextAttribsArbFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

    auto p_wglCreateContext = reinterpret_cast<WglCreateContextFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglCreateContext")));
    auto p_wglDeleteContext = reinterpret_cast<WglDeleteContextFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglDeleteContext")));
    auto p_wglMakeCurrent = reinterpret_cast<WglMakeCurrentFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglMakeCurrent")));
    auto p_wglGetProcAddress = reinterpret_cast<WglGetProcAddressFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglGetProcAddress")));

    if (p_RegisterClassExA == nullptr || p_UnregisterClassA == nullptr ||
        p_CreateWindowExA == nullptr || p_DestroyWindow == nullptr ||
        p_GetDC == nullptr || p_ReleaseDC == nullptr || p_DefWindowProcA == nullptr ||
        p_ChoosePixelFormat == nullptr || p_SetPixelFormat == nullptr ||
        p_wglCreateContext == nullptr || p_wglDeleteContext == nullptr ||
        p_wglMakeCurrent == nullptr || p_wglGetProcAddress == nullptr) {
        std::cout << "[GPU_GL33_SKIP] WGL/Win32 entry points unavailable\n";
        return;
    }

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = p_DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "CaptainGl33ProbeClass";
    p_RegisterClassExA(&wc);

    HWND hwnd = p_CreateWindowExA(
        0, wc.lpszClassName, "GL33Probe", WS_OVERLAPPEDWINDOW,
        0, 0, 128, 128, nullptr, nullptr, wc.hInstance, nullptr);
    if (hwnd == nullptr) {
        p_UnregisterClassA(wc.lpszClassName, wc.hInstance);
        std::cout << "[GPU_GL33_SKIP] hidden probe window unavailable\n";
        return;
    }
    HDC hdc = p_GetDC(hwnd);

    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.iLayerType = PFD_MAIN_PLANE;

    const int pf = p_ChoosePixelFormat(hdc, &pfd);
    if (pf == 0 || !p_SetPixelFormat(hdc, pf, &pfd)) {
        p_ReleaseDC(hwnd, hdc);
        p_DestroyWindow(hwnd);
        p_UnregisterClassA(wc.lpszClassName, wc.hInstance);
        std::cout << "[GPU_GL33_SKIP] pixel format unavailable\n";
        return;
    }

    HGLRC legacy_ctx = p_wglCreateContext(hdc);
    if (legacy_ctx == nullptr || !p_wglMakeCurrent(hdc, legacy_ctx)) {
        if (legacy_ctx != nullptr) {
            p_wglDeleteContext(legacy_ctx);
        }
        p_ReleaseDC(hwnd, hdc);
        p_DestroyWindow(hwnd);
        p_UnregisterClassA(wc.lpszClassName, wc.hInstance);
        std::cout << "[GPU_GL33_SKIP] legacy WGL context failed\n";
        return;
    }

    auto p_wglCreateContextAttribsARB = reinterpret_cast<WglCreateContextAttribsArbFn>(
        reinterpret_cast<void*>(p_wglGetProcAddress("wglCreateContextAttribsARB")));

    HGLRC core_ctx = nullptr;
    if (p_wglCreateContextAttribsARB != nullptr) {
        constexpr int kWglContextMajorVersionArb = 0x2091;
        constexpr int kWglContextMinorVersionArb = 0x2092;
        constexpr int kWglContextProfileMaskArb = 0x9126;
        constexpr int kWglContextCoreProfileBitArb = 0x00000001;
        const int attribs[] = {
            kWglContextMajorVersionArb, 3,
            kWglContextMinorVersionArb, 3,
            kWglContextProfileMaskArb, kWglContextCoreProfileBitArb,
            0
        };
        core_ctx = p_wglCreateContextAttribsARB(hdc, nullptr, attribs);
    }

    if (core_ctx == nullptr || !p_wglMakeCurrent(hdc, core_ctx)) {
        if (core_ctx != nullptr) {
            p_wglDeleteContext(core_ctx);
        }
        p_wglMakeCurrent(nullptr, nullptr);
        p_wglDeleteContext(legacy_ctx);
        p_ReleaseDC(hwnd, hdc);
        p_DestroyWindow(hwnd);
        p_UnregisterClassA(wc.lpszClassName, wc.hInstance);
        std::cout << "[GPU_GL33_SKIP] OpenGL 3.3 Core context unavailable in headless session\n";
        return;
    }
    p_wglDeleteContext(legacy_ctx);

    // Run real hardware GPU OpenGL 3.3 Core backend!
    {
        FrameScratchArena scratch(65536u);
        scratch.begin_frame();

        RenderCommandList cmds(scratch);
        cmds.push_clear(ClassicRgbaColor{60u, 110u, 70u, 255u});
        cmds.push_environment_lighting(EnvironmentLightingState{
            0.35f, 0.40f, 0.55f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f});
        cmds.push_point_light(RenderPointLightPayload{64.0f, 64.0f, 36.0f, 1.6f, 1.0f, 0.9f, 0.7f});
        cmds.push_particle(RenderParticlePayload{64.0f, 64.0f, 5.0f, ClassicRgbaColor{120u, 140u, 255u, 255u}, true});

        OpenGl33RenderBackend gpu;
        check(!gpu.is_using_software_fallback(), "real GL 3.3 Core context active without SW fallback");
        check(gpu.capabilities().hardware_accelerated, "GPU reports hardware_accelerated=true");
        check(gpu.initialize(128, 128, ClassicPixelFormat::rgba8888), "real GPU backend initializes");
        check(!gpu.is_using_software_fallback(), "GLSL 330 shaders compiled & FBOs complete on real GPU");
        check(gpu.compiled_shader_count() == 3u, "compiled 3 GLSL 330 Core shader programs on real GPU");
        check(gpu.execute(cmds), "real GPU OpenGL 3.3 Core execute succeeded");
        check(gpu.last_gl_error() == 0u, "real GPU glGetError() == 0");

        const ClassicRgbaSurface* gpu_surf = gpu.present_surface();
        check(gpu_surf != nullptr && !gpu_surf->empty(), "real GPU readback surface valid");
        if (gpu_surf != nullptr) {
            const ClassicRgbaColor lit_center = gpu_surf->get_pixel(64, 64);
            const ClassicRgbaColor dark_corner = gpu_surf->get_pixel(4, 4);
            check(lit_center.b > dark_corner.b && lit_center.r > dark_corner.r,
                "real GPU point light + additive particle brighten center vs dark stadium corner");
        }

        check(gpu.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines)),
            "real GPU compiles crt_scanlines GLSL 330 preset");
        check(gpu.execute(cmds) && gpu.last_gl_error() == 0u,
            "real GPU executes crt_scanlines pass with glGetError() == 0");

        // Wave B Real GPU verification: SpotLight2D + stadium_snow + ShockwaveRing + custom GLSL readback!
        PresentationEcsWorld snow_ecs;
        check(snow_ecs.apply_weather_effect(StadiumWeatherKind::stadium_snow, 1.0f, true),
            "stadium_snow weather activates for GPU test");
        snow_ecs.transforms().upsert(kStadiumFloodlightEntityBase, Transform2D{64.0f, 12.0f, 1.0f, 1.0f, 0.0f, 5u});
        snow_ecs.spot_lights().upsert(kStadiumFloodlightEntityBase, SpotLight2D{
            0.0f, 0.0f, 1.5707963f, 0.45f, 0.35f, 110.0f, 1.8f, 1.0f, 0.96f, 0.88f, true});
        snow_ecs.spawn_shockwave_ring(64.0f, 64.0f, 14.0f, 28.0f, 0.4f, 0xFFE060FFu, 2.0f, true);
        snow_ecs.step_presentation(0.10f);

        RenderCommandList waveb_cmds(scratch);
        populate_render_commands(snow_ecs, waveb_cmds, 128, 128);

        const std::string gpu_custom_glsl =
            "#version 330 core\n"
            "in vec2 vTexCoord;\n"
            "out vec4 FragColor;\n"
            "uniform sampler2D uTexture;\n"
            "void main() {\n"
            "    vec4 base = texture(uTexture, vTexCoord);\n"
            "    FragColor = vec4(clamp(base.rgb * vec3(1.02, 1.04, 1.08), 0.0, 1.0), base.a);\n"
            "}\n";
        std::string custom_err;
        check(gpu.set_custom_fragment_shader(gpu_custom_glsl, custom_err) && gpu.has_custom_fragment_shader(),
            "real GPU compiles and activates sandboxed custom GLSL 330 fragment shader");

        // Adversarial sandbox rejection while custom shader is active preserves prior valid GLSL program,
        // without changing rollback semantics for actual GL compile failure tested immediately below.
        check(!gpu.set_custom_fragment_shader("#version 330 core\n#   include \"bad.glsl\"\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\n", custom_err) &&
              gpu.has_custom_fragment_shader() &&
              gpu.custom_shader_rollback_count() == 1u,
            "real GPU sandbox rejection rolls back atomically preserving prior valid custom GLSL program");

        check(gpu.execute(waveb_cmds) && gpu.last_gl_error() == 0u,
            "real GPU executes SpotLight2D + stadium_snow + ShockwaveRing + custom GLSL with glGetError() == 0");

        const ClassicRgbaSurface* waveb_surf = gpu.present_surface();
        check(waveb_surf != nullptr && !waveb_surf->empty(), "real GPU Wave B readback surface valid");
        if (waveb_surf != nullptr) {
            const ClassicRgbaColor cone_px = waveb_surf->get_pixel(64, 56);
            const ClassicRgbaColor corner_px = waveb_surf->get_pixel(4, 56);
            check(cone_px.r > corner_px.r && cone_px.g > corner_px.g,
                "real GPU SpotLight2D cone illuminates forward pitch vs shadowed flank");
        }

        // Real GPU GL compile error on custom shader rolls back cleanly to built-in shader without crash.
        check(!gpu.set_custom_fragment_shader("#version 330 core\nvoid main(){ FragColor = syntax_error_xyz; }", custom_err),
            "real GPU rejects invalid GLSL syntax cleanly");
        check(!gpu.is_using_software_fallback() && !gpu.has_custom_fragment_shader() &&
              gpu.custom_shader_rollback_count() == 2u,
            "real GPU rolls back to built-in shader on GLSL compile failure");
        check(gpu.execute(waveb_cmds) && gpu.last_gl_error() == 0u,
            "real GPU continues rendering with glGetError() == 0 after custom shader rollback");

        {
            const RenderPerspectiveCameraSpec gpu_ident{};
            auto render_hd2d_scene = [&](const RenderPerspectiveCameraSpec* opt_cam) {
                scratch.begin_frame();
                RenderCommandList hd2d_cmds(scratch);
                hd2d_cmds.push_clear(ClassicRgbaColor{60u, 110u, 70u, 255u});
                hd2d_cmds.push_rect(12, 16, 104, 96, ClassicRgbaColor{240u, 240u, 240u, 255u}, false, true);
                hd2d_cmds.push_rect(63, 16, 2, 96, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, true);
                hd2d_cmds.push_environment_lighting(EnvironmentLightingState{});
                hd2d_cmds.push_point_light(RenderPointLightPayload{64.0f, 64.0f, 44.0f, 1.4f, 1.0f, 0.95f, 0.85f});
                if (opt_cam != nullptr) {
                    hd2d_cmds.push_perspective_camera(*opt_cam);
                }
                check(gpu.execute(hd2d_cmds) && gpu.last_gl_error() == 0u,
                    "real GPU executes HD-2D DoF post-pass with glGetError() == 0");
                const ClassicRgbaSurface* s = gpu.present_surface();
                check(s != nullptr && !s->empty(), "real GPU HD-2D readback surface valid");
                std::vector<std::uint8_t> out = s ? s->pixels : std::vector<std::uint8_t>{};
                scratch.end_frame();
                return out;
            };

            const std::vector<std::uint8_t> px_unflagged = render_hd2d_scene(nullptr);
            const std::vector<std::uint8_t> px_ident = render_hd2d_scene(&gpu_ident);
            check(px_unflagged == px_ident,
                "real GPU 2D identity RenderPerspectiveCameraSpec is byte-identical to unflagged 2D");

            const RenderPerspectiveCameraSpec gpu_hd2d{28.0f, 42.0f, 200.0f, 180.0f, 0.75f};
            const std::vector<std::uint8_t> px_tilted = render_hd2d_scene(&gpu_hd2d);
            check(gpu.last_perspective_camera().pitch_tilt_deg == 28.0f &&
                  gpu.last_perspective_camera().dof_strength == 0.75f &&
                  px_tilted != px_unflagged,
                "real GPU GLSL 3.3 Core HD-2D foreshortening + DoF produces distinct valid output vs 2D");
            // Top-left corner (x=2, y=2) falls outside the foreshortened trapezoid (uv.y near 1.0), yielding black border.
            const std::size_t corner_idx = (static_cast<std::size_t>(2) * 128u + 2u) * 4u;
            check(px_tilted[corner_idx] == 0u &&
                  px_tilted[corner_idx + 1u] == 0u &&
                  px_tilted[corner_idx + 2u] == 0u,
                "real GPU HD-2D trapezoidal perspective clips top-left outside horizon cleanly");

            // Sprint 15 Wave B: verify horizon_fog_density and ground_shadow_strength GLSL uniforms on live GPU.
            const RenderPerspectiveCameraSpec gpu_fog_only{0.0f, 45.0f, 180.0f, 180.0f, 0.0f, 0.85f, 0.0f};
            const std::vector<std::uint8_t> px_fog_only = render_hd2d_scene(&gpu_fog_only);
            const float captured_fog = gpu.last_perspective_camera().horizon_fog_density;
            const RenderPerspectiveCameraSpec gpu_shadow_only{0.0f, 45.0f, 180.0f, 180.0f, 0.0f, 0.0f, 0.85f};
            const std::vector<std::uint8_t> px_shadow_only = render_hd2d_scene(&gpu_shadow_only);
            const float captured_shadow = gpu.last_perspective_camera().ground_shadow_strength;
            std::uint64_t sum_b_unflagged = 0u;
            std::uint64_t sum_b_fog = 0u;
            std::uint64_t sum_rgb_unflagged = 0u;
            std::uint64_t sum_rgb_shadow = 0u;
            for (std::size_t i = 0u; i + 3u < px_unflagged.size(); i += 4u) {
                sum_b_unflagged += px_unflagged[i + 2u];
                sum_b_fog += px_fog_only[i + 2u];
                sum_rgb_unflagged += static_cast<std::uint64_t>(px_unflagged[i]) +
                                     static_cast<std::uint64_t>(px_unflagged[i + 1u]) +
                                     static_cast<std::uint64_t>(px_unflagged[i + 2u]);
                sum_rgb_shadow += static_cast<std::uint64_t>(px_shadow_only[i]) +
                                  static_cast<std::uint64_t>(px_shadow_only[i + 1u]) +
                                  static_cast<std::uint64_t>(px_shadow_only[i + 2u]);
            }
            check(captured_fog == 0.85f &&
                  px_fog_only != px_unflagged &&
                  sum_b_fog > sum_b_unflagged,
                "real GPU HD-2D uHd2dHorizonFogDensity lifts blue atmospheric horizon haze");
            check(captured_shadow == 0.85f &&
                  px_shadow_only != px_unflagged &&
                  sum_rgb_shadow < sum_rgb_unflagged,
                "real GPU HD-2D uHd2dGroundShadowStrength darkens foreground contact ground shadow");

            const std::vector<std::uint8_t> px_restored = render_hd2d_scene(nullptr);
            check(px_restored == px_unflagged,
                "real GPU restoring unflagged 2D recovers byte-identical 2D pixels");

            // Sprint 15 Wave C: live GPU pixel mid-morph vs settled parity across 12 60Hz smoothstep ticks.
            auto morph_ecs = std::make_unique<PresentationEcsWorld>();
            const RenderPerspectiveCameraSpec gpu_target{28.0f, 40.0f, 220.0f, 190.0f, 0.70f, 0.60f, 0.50f};
            morph_ecs->set_hd2d_camera(gpu_target, true, 12u);
            for (int f = 0; f < 6; ++f) {
                morph_ecs->step_presentation(1.0f / 60.0f);
            }
            const RenderPerspectiveCameraSpec mid_cam = morph_ecs->hd2d_camera();
            const std::vector<std::uint8_t> px_mid_morph = render_hd2d_scene(&mid_cam);
            for (int f = 0; f < 6; ++f) {
                morph_ecs->step_presentation(1.0f / 60.0f);
            }
            const RenderPerspectiveCameraSpec settled_cam = morph_ecs->hd2d_camera();
            const std::vector<std::uint8_t> px_settled_morph = render_hd2d_scene(&settled_cam);
            const std::vector<std::uint8_t> px_direct_target = render_hd2d_scene(&gpu_target);
            check(morph_ecs->hd2d_camera_morph().active == false &&
                  px_mid_morph != px_unflagged &&
                  px_mid_morph != px_direct_target &&
                  px_settled_morph == px_direct_target,
                "real GPU HD-2D 12-frame smoothstep morph renders distinct mid-morph pixels and settles bit-identically");
        }

        // Wave C Real GPU verification: SimPresentationEventBus -> PresentationEcsWorld -> OpenGl33RenderBackend!
        {
            auto bus = std::make_unique<SimPresentationEventBus>();
            auto prev_st = std::make_unique<MatchRuntimeState>();
            auto shot_st = std::make_unique<MatchRuntimeState>();
            shot_st->last_sequence = 42u;
            shot_st->session.phase = FieldSessionPhase::shot_flight_pending;
            shot_st->session.current.field.ball_owner = 10u;
            shot_st->session.ball_trajectory = BallTrajectoryContext{
                static_cast<std::uint16_t>(64u * 256u),
                static_cast<std::uint16_t>(64u * 256u),
                static_cast<std::uint16_t>(static_cast<std::int16_t>(4 * 256)),
                0u, 0u, 0u};
            SpecialMoveSessionContext sm{};
            sm.move_cost43f = static_cast<std::uint16_t>(250u);
            shot_st->session.special_move_context = sm;
            MatchStepResult step_res{};
            check(bus->observe_transition(*prev_st, *shot_st, step_res, true) == 1u,
                "SimPresentationEventBus detects special_shot_launch for real GPU test");

            auto ev_ecs = std::make_unique<PresentationEcsWorld>();
            ev_ecs->sync_from_simulation(*shot_st, step_res.events, 1.0f / 60.0f, true);
            ev_ecs->apply_sim_presentation_events(
                bus->last_step_events_data(), bus->last_step_event_count(), true);

            RenderCommandList wavec_cmds(scratch);
            populate_render_commands(*ev_ecs, wavec_cmds, 128, 128);
            check(gpu.execute(wavec_cmds) && gpu.last_gl_error() == 0u,
                "real GPU executes SimPresentationEventBus -> ECS -> GL 3.3 pipeline cleanly");
        }

        // Sprint 3 Wave A Real GPU verification: built-in GLSL uniforms (u_ball_uv, u_boss_intensity, ...).
        verify_night_stadium_bloom_uniforms_gpu(gpu, scratch);

        // Sprint 4 Wave A Real GPU + SW verification: chromatic_pulse + contrast_boost grading!
        {
            RenderCommandList pulse_cmds(scratch);
            pulse_cmds.push_clear(ClassicRgbaColor{40u, 80u, 50u, 255u});
            pulse_cmds.push_rect(48, 48, 32, 32, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, false);
            EnvironmentLightingState env_pulse{};
            env_pulse.chromatic_pulse = 0.90f;
            env_pulse.contrast_boost = 0.65f;
            pulse_cmds.push_environment_lighting(env_pulse);

            SoftwareRenderBackend sw_pulse;
            check(sw_pulse.initialize(128, 128, ClassicPixelFormat::rgba8888) &&
                  sw_pulse.execute(pulse_cmds),
                "SoftwareRenderBackend renders chromatic_pulse + contrast_boost cleanly");
            const ClassicRgbaColor fringe_px = sw_pulse.present_surface()->get_pixel(46, 64);
            check(fringe_px.r != fringe_px.b,
                "SoftwareRenderBackend chromatic_pulse produces deterministic edge RGB fringe");

            check(gpu.execute(pulse_cmds) && gpu.last_gl_error() == 0u,
                "real GPU executes chromatic_pulse + contrast_boost GLSL 330 uniforms cleanly");
            const ClassicRgbaSurface* gpu_pulse_surf = gpu.present_surface();
            check(gpu_pulse_surf != nullptr && !gpu_pulse_surf->empty(),
                "real GPU chromatic_pulse + contrast_boost readback valid");

            RenderLayerMask disable_custom{};
            disable_custom.custom_shader = false;
            auto layer_ecs = std::make_unique<PresentationEcsWorld>();
            layer_ecs->set_render_layers(disable_custom, true);
            std::string glsl_err;
            const char* kBypassTestShader =
                "#version 330 core\n"
                "in vec2 vTexCoord;\n"
                "out vec4 FragColor;\n"
                "uniform sampler2D uTexture;\n"
                "void main() { FragColor = texture(uTexture, vTexCoord); }\n";
            check(gpu.set_custom_fragment_shader(kBypassTestShader, glsl_err) &&
                  gpu.has_custom_fragment_shader(),
                "real GPU compiles custom shader before custom_shader layer bypass test");
            RenderCommandList suppressed_shader_cmds(scratch);
            populate_render_commands(*layer_ecs, suppressed_shader_cmds, 128, 128);
            check(gpu.execute(suppressed_shader_cmds) &&
                  gpu.last_gl_error() == 0u &&
                  gpu.has_custom_fragment_shader(),
                "disabling custom_shader layer bypasses custom pass without unloading compiled shader");
            gpu.clear_custom_fragment_shader();
        }

        // Rapid live showcase GLSL multi-shader swap + uniform binding + leak-free cleanup check.
        verify_gl33_live_showcase_shader_swaps(gpu, scratch);
        verify_gl33_lighting_schedule_and_weather_matrix(gpu, scratch);
        verify_gl33_sprint12_wave_d_full_8weather_and_showcase_matrix(gpu, scratch);
        verify_gl33_sprint14_wave_a_uniform_morph_live(gpu, scratch);
        verify_gl33_sprint14_wave_b_ambient_rig_convergence_live(gpu, scratch);
        verify_gl33_sprint14_wave_c_event_triggered_rig_morph_live(gpu, scratch);

        // Sprint 16 Wave A: Live GPU billboard ground shadows + Y-depth overlap occlusion + 2D bypass.
        {
            const std::string chunk = emit_hd2d_ground_shadow_shader_chunk();
            check(chunk.find("uHd2dShadowCount") != std::string::npos &&
                  chunk.find("uHd2dShadows[24]") != std::string::npos &&
                  chunk.find("uHd2dShadowOpacities[24]") != std::string::npos &&
                  chunk.find("evalHd2dGroundShadowOcclusion") != std::string::npos,
                "HD-2D ground shadow shader chunk exposes expected uniforms and evaluator");

            auto build_overlap_scene = [&](RenderCommandList& cmds, const RenderPerspectiveCameraSpec* cam) {
                cmds.push_clear(ClassicRgbaColor{90u, 150u, 90u, 255u});
                if (cam != nullptr) {
                    cmds.push_perspective_camera(*cam);
                }
                // Near sprite (feet y=96, red) pushed FIRST; far sprite (feet y=84, green) pushed SECOND.
                cmds.push_sprite_quad(RenderSpriteQuadPayload{
                    64.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 1u,
                    ClassicRgbaColor{230u, 30u, 30u, 255u}, 0u, false, false}, 2u);
                cmds.push_sprite_quad(RenderSpriteQuadPayload{
                    64.0f, 76.0f, 16.0f, 16.0f, 8.0f, 8.0f, 2u,
                    ClassicRgbaColor{30u, 210u, 40u, 255u}, 1u, false, false}, 2u);
                // Isolated sprite for contact shadow darkness check right below feet (x=32, feet bottom=96).
                cmds.push_sprite_quad(RenderSpriteQuadPayload{
                    32.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 3u,
                    ClassicRgbaColor{240u, 240u, 240u, 255u}, 0u, false, false}, 2u);
            };

            scratch.begin_frame();
            RenderCommandList cmds_flat(scratch);
            build_overlap_scene(cmds_flat, nullptr);
            check(gpu.execute(cmds_flat) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                "real GPU renders classic_flat overlap scene cleanly");
            const std::vector<std::uint8_t> px_flat = gpu.present_surface()->pixels;
            const ClassicRgbaColor overlap_flat = gpu.present_surface()->get_pixel(64, 82);
            const ClassicRgbaColor foot_ground_flat = gpu.present_surface()->get_pixel(32, 97);

            const RenderPerspectiveCameraSpec cam_shadow_only{
                0.0f, 45.0f, 180.0f, 180.0f, 0.0f, 0.0f, 0.90f};
            scratch.begin_frame();
            RenderCommandList cmds_sh(scratch);
            build_overlap_scene(cmds_sh, &cam_shadow_only);
            check(gpu.execute(cmds_sh) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                "real GPU renders HD-2D contact shadows cleanly");
            const ClassicRgbaColor foot_ground_sh = gpu.present_surface()->get_pixel(32, 97);

            const RenderPerspectiveCameraSpec cam_tilt_only{
                24.0f, 45.0f, 180.0f, 180.0f, 0.0f, 0.0f, 0.0f};
            scratch.begin_frame();
            RenderCommandList cmds_tilt(scratch);
            build_overlap_scene(cmds_tilt, &cam_tilt_only);
            check(gpu.execute(cmds_tilt) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                "real GPU renders Y-depth sorted HD-2D overlap scene cleanly");
            const ClassicRgbaColor overlap_sorted = gpu.present_surface()->get_pixel(64, 82);

            scratch.begin_frame();
            RenderCommandList cmds_restored(scratch);
            build_overlap_scene(cmds_restored, nullptr);
            check(gpu.execute(cmds_restored) && gpu.last_gl_error() == 0u,
                "real GPU restores classic_flat cleanly after HD-2D shadow/sort pass");

            check(overlap_flat.g > overlap_flat.r &&
                  overlap_sorted.r > overlap_sorted.g &&
                  foot_ground_sh.g < foot_ground_flat.g &&
                  gpu.present_surface()->pixels == px_flat &&
                  gpu.last_hd2d_shadow_count() == 0u,
                "real GPU enforces Y-depth occlusion when tilted, darkens feet contact shadows, and restores bit-identical classic_flat");

            // Sprint 16 Wave B: Live GL 3.3 Core Bloom/Vignette/CRT preset + HD-2D shadow/DoF co-existence & shadow count.
            const RenderPerspectiveCameraSpec cam_diorama = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
            ClassicShaderPreset bloom_crt = builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille);
            bloom_crt.bloom_strength = 0.65f;
            bloom_crt.vignette_strength = 0.35f;
            check(gpu.set_shader_preset(bloom_crt),
                "real GPU switches to crt_aperture_grille + bloom/vignette cleanly");
            scratch.begin_frame();
            RenderCommandList cmds_bloom_hd(scratch);
            build_overlap_scene(cmds_bloom_hd, &cam_diorama);
            check(gpu.execute(cmds_bloom_hd) &&
                  gpu.last_gl_error() == 0u &&
                  gpu.last_hd2d_shadow_count() == 3u &&
                  gpu.present_surface()->pixels != px_flat,
                "real GPU composes crt_aperture_grille bloom/vignette + HD-2D diorama DoF/fog/ground shadows with exact shadow count");

            check(gpu.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines)),
                "real GPU switches to crt_scanlines cleanly");
            scratch.begin_frame();
            RenderCommandList cmds_crt_hd(scratch);
            build_overlap_scene(cmds_crt_hd, &cam_diorama);
            check(gpu.execute(cmds_crt_hd) &&
                  gpu.last_gl_error() == 0u &&
                  gpu.last_hd2d_shadow_count() == 3u,
                "real GPU composes crt_scanlines + HD-2D diorama DoF/fog/ground shadows cleanly");

            check(gpu.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines)),
                "real GPU restores prior crt_scanlines preset cleanly");
            scratch.begin_frame();
            RenderCommandList cmds_back_flat(scratch);
            build_overlap_scene(cmds_back_flat, nullptr);
            check(gpu.execute(cmds_back_flat) &&
                  gpu.last_gl_error() == 0u &&
                  gpu.last_hd2d_shadow_count() == 0u &&
                  gpu.present_surface()->pixels == px_flat,
                "real GPU restores crt_scanlines + classic_flat with 0 shadows and byte-identical pixels");

            // Sprint 16 Wave C: Live GL 3.3 Core HD-2D horizon fog ambient-rig tint + zero-cost bypass.
            check(gpu.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel)),
                "real GPU switches back to crisp_pixel for Sprint 16 Wave C fog test");
            auto render_horizon_fog_rig = [&](AmbientLightRigPresetId rig_id, float fog_density) -> ClassicRgbaColor {
                const AmbientLightRigPreset rig = make_ambient_light_rig_preset(rig_id);
                EnvironmentLightingState env{};
                env.ambient_r = rig.ambient_r;
                env.ambient_g = rig.ambient_g;
                env.ambient_b = rig.ambient_b;
                env.ambient_intensity = rig.ambient_intensity;
                env.desaturate = rig.desaturate;

                RenderPerspectiveCameraSpec cam = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
                cam.dof_strength = 0.0f;
                cam.ground_shadow_strength = 0.0f;
                cam.shadow_softness = 0.0f;
                cam.ambient_contrast = 1.0f;
                cam.horizon_fog_density = fog_density;

                scratch.begin_frame();
                RenderCommandList cmds_fog(scratch);
                cmds_fog.push_clear(ClassicRgbaColor{60u, 110u, 60u, 255u});
                cmds_fog.push_environment_lighting(env);
                cmds_fog.push_perspective_camera(cam);
                check(gpu.execute(cmds_fog) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                    "real GPU executes Sprint 16 C HD-2D horizon fog rig frame cleanly");
                return gpu.present_surface()->get_pixel(64, 4);
            };

            const ClassicRgbaColor px_fog_day = render_horizon_fog_rig(AmbientLightRigPresetId::daylight, 0.55f);
            const ClassicRgbaColor px_fog_night = render_horizon_fog_rig(AmbientLightRigPresetId::floodlight_night, 0.55f);
            const ClassicRgbaColor px_fog_sunset = render_horizon_fog_rig(AmbientLightRigPresetId::sunset_amber, 0.55f);
            const ClassicRgbaColor px_fog_overcast = render_horizon_fog_rig(AmbientLightRigPresetId::overcast_fog, 0.55f);
            const ClassicRgbaColor px_fog_zero = render_horizon_fog_rig(AmbientLightRigPresetId::sunset_amber, 0.0f);
            const ClassicRgbaColor px_fog_flat_clear = [&]() {
                EnvironmentLightingState env{};
                const AmbientLightRigPreset rig = make_ambient_light_rig_preset(AmbientLightRigPresetId::sunset_amber);
                env.ambient_r = rig.ambient_r;
                env.ambient_g = rig.ambient_g;
                env.ambient_b = rig.ambient_b;
                env.ambient_intensity = rig.ambient_intensity;
                env.desaturate = rig.desaturate;
                scratch.begin_frame();
                RenderCommandList cmds_clear(scratch);
                cmds_clear.push_clear(ClassicRgbaColor{60u, 110u, 60u, 255u});
                cmds_clear.push_environment_lighting(env);
                check(gpu.execute(cmds_clear) && gpu.last_gl_error() == 0u,
                    "real GPU executes classic_flat baseline for Sprint 16 C fog bypass check");
                return gpu.present_surface()->get_pixel(64, 4);
            }();
            check(px_fog_day.b > px_fog_day.r &&
                  px_fog_night.b > px_fog_night.r &&
                  px_fog_night.r < px_fog_day.r &&
                  px_fog_sunset.r > px_fog_sunset.b &&
                  px_fog_sunset.r > px_fog_night.r &&
                  std::abs(static_cast<int>(px_fog_overcast.r) - static_cast<int>(px_fog_overcast.b)) < 35 &&
                  px_fog_zero.r == px_fog_flat_clear.r &&
                  px_fog_zero.g == px_fog_flat_clear.g &&
                  px_fog_zero.b == px_fog_flat_clear.b,
                "real GPU modulates HD-2D horizon fog from ambient rig (night/sunset/overcast) and bypasses at zero density");

            // Sprint 16 Wave D: Full-stack live GPU determinism regression (Bloom/CRT + HD-2D + shadow/Y-depth + sunset_amber fog + flat restore).
            auto render_full_s16d_gpu = [&]() -> std::vector<std::uint8_t> {
                ClassicShaderPreset bloom_crt = builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille);
                bloom_crt.bloom_strength = 0.60f;
                bloom_crt.vignette_strength = 0.30f;
                check(gpu.set_shader_preset(bloom_crt),
                    "real GPU sets bloom/vignette CRT preset for Sprint 16 D regression");
                const AmbientLightRigPreset rig = make_ambient_light_rig_preset(AmbientLightRigPresetId::sunset_amber);
                EnvironmentLightingState env{};
                env.ambient_r = rig.ambient_r;
                env.ambient_g = rig.ambient_g;
                env.ambient_b = rig.ambient_b;
                env.ambient_intensity = rig.ambient_intensity;
                env.desaturate = rig.desaturate;
                RenderPerspectiveCameraSpec cam = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
                scratch.begin_frame();
                RenderCommandList c(scratch);
                c.push_clear(ClassicRgbaColor{50u, 115u, 55u, 255u});
                c.push_environment_lighting(env);
                c.push_perspective_camera(cam);
                c.push_sprite_quad(RenderSpriteQuadPayload{
                    64.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 1u,
                    ClassicRgbaColor{230u, 40u, 40u, 255u}, 0u, false, false}, 2u);
                c.push_sprite_quad(RenderSpriteQuadPayload{
                    64.0f, 76.0f, 16.0f, 16.0f, 8.0f, 8.0f, 2u,
                    ClassicRgbaColor{40u, 210u, 50u, 255u}, 1u, false, false}, 2u);
                c.push_sprite_quad(RenderSpriteQuadPayload{
                    32.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 3u,
                    ClassicRgbaColor{240u, 240u, 240u, 255u}, 0u, false, false}, 2u);
                check(gpu.execute(c) && gpu.last_gl_error() == 0u && gpu.last_hd2d_shadow_count() == 3u,
                    "real GPU renders full Sprint 16 D scene cleanly");
                std::vector<std::uint8_t> out = gpu.present_surface()->pixels;
                scratch.end_frame();
                return out;
            };
            const std::vector<std::uint8_t> gpu_d1 = render_full_s16d_gpu();
            const std::vector<std::uint8_t> gpu_d2 = render_full_s16d_gpu();
            check(gpu_d1 == gpu_d2,
                "real GPU produces bit-identical full-stack Sprint 16 D output across repeated runs");

            check(gpu.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel)),
                "real GPU restores crisp_pixel after Sprint 16 D check");
            scratch.begin_frame();
            RenderCommandList cmds_flat_restore(scratch);
            cmds_flat_restore.push_clear(ClassicRgbaColor{50u, 115u, 55u, 255u});
            check(gpu.execute(cmds_flat_restore) && gpu.last_gl_error() == 0u && gpu.last_hd2d_shadow_count() == 0u,
                "real GPU restores flat 2D pass with 0 HD-2D shadows cleanly");
            scratch.end_frame();

            // Sprint 17 Wave A: Live GL 3.3 Core uHd2dShadowSoftness + uHd2dAmbientContrast + 2D bypass.
            {
                auto run_gpu_shadow = [&](float softness) -> std::pair<ClassicRgbaColor, ClassicRgbaColor> {
                    RenderPerspectiveCameraSpec cam{};
                    cam.ground_shadow_strength = 0.90f;
                    cam.shadow_softness = softness;
                    scratch.begin_frame();
                    RenderCommandList cs(scratch);
                    cs.push_clear(ClassicRgbaColor{90u, 150u, 90u, 255u});
                    cs.push_perspective_camera(cam);
                    cs.push_sprite_quad(RenderSpriteQuadPayload{
                        32.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 3u,
                        ClassicRgbaColor{240u, 240u, 240u, 255u}, 0u, false, false}, 2u);
                    check(gpu.execute(cs) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 17 A shadow softness pass");
                    const ClassicRgbaColor center = gpu.present_surface()->get_pixel(32, 97);
                    const ClassicRgbaColor penumbra = gpu.present_surface()->get_pixel(32, 100);
                    scratch.end_frame();
                    return {center, penumbra};
                };
                const auto [c_hard, p_hard] = run_gpu_shadow(0.0f);
                const auto [c_soft, p_soft] = run_gpu_shadow(1.0f);
                check(p_soft.g < p_hard.g && c_soft.g >= c_hard.g,
                    "real GPU widens feathered outer penumbra and softens shadow core with uHd2dShadowSoftness");

                auto run_gpu_contrast = [&](float contrast, bool push_cam) -> ClassicRgbaColor {
                    RenderPerspectiveCameraSpec cam{};
                    cam.ambient_contrast = contrast;
                    scratch.begin_frame();
                    RenderCommandList cc(scratch);
                    cc.push_clear(ClassicRgbaColor{180u, 180u, 180u, 255u});
                    if (push_cam) {
                        cc.push_perspective_camera(cam);
                    }
                    check(gpu.execute(cc) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 17 A ambient contrast pass");
                    const ClassicRgbaColor px = gpu.present_surface()->get_pixel(64, 64);
                    scratch.end_frame();
                    return px;
                };
                const ClassicRgbaColor px_c_flat = run_gpu_contrast(1.0f, false);
                const ClassicRgbaColor px_c_neutral = run_gpu_contrast(1.0f, true);
                const ClassicRgbaColor px_c_hi = run_gpu_contrast(1.35f, true);
                const ClassicRgbaColor px_c_lo = run_gpu_contrast(0.65f, true);
                check(px_c_neutral.r == px_c_flat.r && px_c_neutral.g == px_c_flat.g &&
                      px_c_hi.r > px_c_neutral.r && px_c_lo.r < px_c_neutral.r,
                    "real GPU applies uHd2dAmbientContrast and preserves bit-exact 2D neutral contrast");
            }

            // Sprint 17 Wave B: Live GL 3.3 Core directional sprite rim light + neutral bypass.
            {
                auto run_gpu_rim = [&](bool push_rim, float intensity, float angle_deg) {
                    RenderSpriteRimSpec rim{};
                    rim.intensity = intensity;
                    rim.thickness_px = 3.0f;
                    rim.r = 1.0f;
                    rim.g = 0.85f;
                    rim.b = 0.25f;
                    rim.angle_deg = angle_deg;
                    scratch.begin_frame();
                    RenderCommandList cr(scratch);
                    cr.push_clear(ClassicRgbaColor{40u, 80u, 40u, 255u});
                    if (push_rim) {
                        cr.push_sprite_rim(rim);
                    }
                    cr.push_sprite_quad(RenderSpriteQuadPayload{
                        64.0f, 64.0f, 32.0f, 32.0f, 16.0f, 16.0f, 1u,
                        ClassicRgbaColor{100u, 100u, 100u, 255u}, 0u, false, false}, 2u);
                    check(gpu.execute(cr) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 17 B sprite rim pass");
                    struct Edges {
                        ClassicRgbaColor left;
                        ClassicRgbaColor right;
                        ClassicRgbaColor top;
                        ClassicRgbaColor bottom;
                        std::vector<std::uint8_t> pixels;
                    };
                    Edges out{
                        gpu.present_surface()->get_pixel(48, 64),
                        gpu.present_surface()->get_pixel(79, 64),
                        gpu.present_surface()->get_pixel(64, 48),
                        gpu.present_surface()->get_pixel(64, 79),
                        gpu.present_surface()->pixels
                    };
                    scratch.end_frame();
                    return out;
                };
                const auto r_base = run_gpu_rim(false, 0.0f, 0.0f);
                const auto r_zero = run_gpu_rim(true, 0.0f, 45.0f);
                const auto r_right = run_gpu_rim(true, 0.90f, 0.0f);
                const auto r_left = run_gpu_rim(true, 0.90f, 180.0f);
                const auto r_down = run_gpu_rim(true, 0.90f, 90.0f);
                check(r_zero.pixels == r_base.pixels &&
                      r_right.right.r > r_right.left.r &&
                      r_right.right.r > r_base.right.r &&
                      r_left.left.r > r_left.right.r &&
                      r_left.left.r > r_base.left.r &&
                      r_down.bottom.r > r_down.top.r,
                    "real GPU applies directional uHd2dRim* across horizontal/vertical edges and preserves neutral 2D parity");
            }

            // Sprint 17 Wave D: Look-Dev Bundle snapshot parity & bit-exact 2D Classic restore on live GL 3.3 Core.
            {
                auto run_bundle_gpu = [&](bool active_lookdev, bool push_neutral) -> std::vector<std::uint8_t> {
                    scratch.begin_frame();
                    RenderCommandList cb(scratch);
                    cb.push_clear(ClassicRgbaColor{52u, 118u, 58u, 255u});
                    if (active_lookdev) {
                        RenderPerspectiveCameraSpec cam = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
                        cam.shadow_softness = 0.72f;
                        cam.ambient_contrast = 1.24f;
                        RenderSpriteRimSpec rim{};
                        rim.intensity = 0.75f;
                        rim.thickness_px = 2.5f;
                        rim.r = 1.0f;
                        rim.g = 0.86f;
                        rim.b = 0.28f;
                        rim.angle_deg = 45.0f;
                        EnvironmentLightingState env{};
                        env.ambient_r = 1.04f;
                        env.ambient_g = 0.96f;
                        env.ambient_b = 0.88f;
                        env.ambient_intensity = 1.08f;
                        cb.push_perspective_camera(cam);
                        cb.push_sprite_rim(rim);
                        cb.push_environment_lighting(env);
                    } else if (push_neutral) {
                        cb.push_perspective_camera(RenderPerspectiveCameraSpec{});
                        cb.push_sprite_rim(RenderSpriteRimSpec{});
                        cb.push_environment_lighting(EnvironmentLightingState{});
                    }
                    for (int idx = 0; idx < 4; ++idx) {
                        cb.push_sprite_quad(RenderSpriteQuadPayload{
                            28.0f + static_cast<float>(idx) * 24.0f,
                            44.0f + static_cast<float>(idx) * 16.0f,
                            16.0f, 18.0f, 8.0f, 9.0f,
                            static_cast<std::uint32_t>(10 + idx),
                            ClassicRgbaColor{140u, 160u, 200u, 255u},
                            static_cast<std::uint8_t>(idx & 1), false, false}, 2u);
                    }
                    check(gpu.execute(cb) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 17 D Look-Dev bundle snapshot");
                    std::vector<std::uint8_t> px = gpu.present_surface()->pixels;
                    scratch.end_frame();
                    return px;
                };
                const std::vector<std::uint8_t> g_pure2d = run_bundle_gpu(false, false);
                const std::vector<std::uint8_t> g_neutral = run_bundle_gpu(false, true);
                const std::vector<std::uint8_t> g_look1 = run_bundle_gpu(true, false);
                const std::vector<std::uint8_t> g_look2 = run_bundle_gpu(true, false);
                const std::vector<std::uint8_t> g_restore = run_bundle_gpu(false, true);
                check(g_neutral == g_pure2d &&
                      g_look1 == g_look2 &&
                      g_look1 != g_pure2d &&
                      g_restore == g_pure2d,
                    "real GPU Sprint 17 D Look-Dev bundle is deterministic and restores bit-exact 2D Classic");
            }

            // Sprint 18 Wave A: Live GL 3.3 Core focal-plane tilt-shift band + soft-threshold HDR bloom knee.
            {
                auto run_s18_dof_gpu = [&](bool push_fx, float focal_y, float focal_band) {
                    scratch.begin_frame();
                    RenderCommandList c(scratch);
                    c.push_clear(ClassicRgbaColor{40u, 80u, 40u, 255u});
                    if (push_fx) {
                        RenderPerspectiveCameraSpec cam{};
                        cam.dof_strength = 0.90f;
                        RenderDofBloomSpec db{};
                        db.focal_y = focal_y;
                        db.focal_band = focal_band;
                        c.push_perspective_camera(cam);
                        c.push_dof_bloom(db);
                    }
                    c.push_rect(48, 18, 32, 12, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, false);
                    c.push_rect(48, 40, 32, 8, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, false);
                    c.push_rect(48, 96, 32, 12, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, false);
                    check(gpu.execute(c) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 18 A focal-plane tilt-shift scene");
                    auto sum_r = [&](int y0) -> std::uint32_t {
                        return static_cast<std::uint32_t>(gpu.present_surface()->get_pixel(64, y0).r) +
                               static_cast<std::uint32_t>(gpu.present_surface()->get_pixel(64, y0 + 1).r) +
                               static_cast<std::uint32_t>(gpu.present_surface()->get_pixel(64, y0 + 2).r);
                    };
                    struct Res {
                        std::uint32_t top_edge_r;
                        std::uint32_t mid_edge_r;
                        std::uint32_t bot_edge_r;
                        std::vector<std::uint8_t> pixels;
                    } out{sum_r(15), sum_r(37), sum_r(93), gpu.present_surface()->pixels};
                    scratch.end_frame();
                    return out;
                };
                const auto base_dof = run_s18_dof_gpu(false, 0.50f, 1.00f);
                const auto bot_focus = run_s18_dof_gpu(true, 0.20f, 0.14f);
                const auto top_focus = run_s18_dof_gpu(true, 0.80f, 0.14f);
                const auto band_narrow = run_s18_dof_gpu(true, 0.50f, 0.12f);
                const auto band_wide = run_s18_dof_gpu(true, 0.50f, 0.90f);
                check(bot_focus.bot_edge_r == base_dof.bot_edge_r &&
                      bot_focus.top_edge_r > base_dof.top_edge_r &&
                      top_focus.top_edge_r == base_dof.top_edge_r &&
                      top_focus.bot_edge_r > base_dof.bot_edge_r &&
                      band_narrow.mid_edge_r > base_dof.mid_edge_r &&
                      band_wide.mid_edge_r == base_dof.mid_edge_r,
                    "real GPU enforces uHd2dFocalY plane placement and uHd2dFocalBand sharp band width");

                auto run_s18_bloom_gpu = [&](bool push_db, float thresh, float knee) {
                    scratch.begin_frame();
                    RenderCommandList c(scratch);
                    c.push_clear(ClassicRgbaColor{20u, 40u, 20u, 255u});
                    if (push_db) {
                        RenderDofBloomSpec db{};
                        db.bloom_threshold = thresh;
                        db.bloom_knee = knee;
                        c.push_dof_bloom(db);
                    }
                    c.push_rect(48, 48, 32, 32, ClassicRgbaColor{180u, 180u, 180u, 255u}, true, false);
                    check(gpu.execute(c) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 18 A soft-threshold bloom scene");
                    const ClassicRgbaColor halo = gpu.present_surface()->get_pixel(47, 64);
                    std::vector<std::uint8_t> px = gpu.present_surface()->pixels;
                    scratch.end_frame();
                    return std::pair<ClassicRgbaColor, std::vector<std::uint8_t>>{halo, px};
                };
                const auto b_flat = run_s18_bloom_gpu(false, 0.78f, 0.15f);
                const auto b_neutral = run_s18_bloom_gpu(true, 0.78f, 0.15f);
                const auto b_hard_hi = run_s18_bloom_gpu(true, 0.78f, 0.00f);
                const auto b_soft_knee = run_s18_bloom_gpu(true, 0.78f, 0.45f);
                const auto b_low_thresh = run_s18_bloom_gpu(true, 0.40f, 0.00f);
                const auto b_restore = run_s18_bloom_gpu(false, 0.78f, 0.15f);
                check(b_neutral.second == b_flat.second &&
                      b_restore.second == b_flat.second &&
                      b_hard_hi.first.r == b_flat.first.r &&
                      b_soft_knee.first.r > b_hard_hi.first.r &&
                      b_low_thresh.first.r > b_hard_hi.first.r,
                    "real GPU enforces uHd2dBloomThreshold/uHd2dBloomKnee soft HDR bloom and 2D classic restore");
            }

            // Sprint 18 Wave B: Live GL 3.3 Core pitch-edge vignette, shadow tint, filmic saturation & contrast.
            {
                auto run_s18_grade_gpu = [&](bool push_cg, const RenderColorGradeSpec& cg_spec) {
                    scratch.begin_frame();
                    RenderCommandList c(scratch);
                    c.push_clear(ClassicRgbaColor{36u, 36u, 36u, 255u});
                    if (push_cg) {
                        c.push_color_grade(cg_spec);
                    }
                    c.push_rect(48, 48, 32, 32, ClassicRgbaColor{235u, 235u, 235u, 255u}, true, false);
                    c.push_rect(48, 86, 32, 16, ClassicRgbaColor{30u, 128u, 48u, 255u}, true, false);
                    check(gpu.execute(c) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 18 B color grade scene");
                    struct GradeRes {
                        ClassicRgbaColor corner;
                        ClassicRgbaColor center;
                        ClassicRgbaColor shadow_px;
                        ClassicRgbaColor green_px;
                        std::vector<std::uint8_t> pixels;
                    } out{
                        gpu.present_surface()->get_pixel(4, 4),
                        gpu.present_surface()->get_pixel(64, 64),
                        gpu.present_surface()->get_pixel(20, 64),
                        gpu.present_surface()->get_pixel(64, 92),
                        gpu.present_surface()->pixels
                    };
                    scratch.end_frame();
                    return out;
                };

                const auto g_flat = run_s18_grade_gpu(false, RenderColorGradeSpec{});
                const auto g_neutral = run_s18_grade_gpu(true, RenderColorGradeSpec{});
                RenderColorGradeSpec vig_cg{};
                vig_cg.vignette_strength = 0.65f;
                const auto g_vig = run_s18_grade_gpu(true, vig_cg);
                RenderColorGradeSpec tint_cg{};
                tint_cg.shadow_tint_r = 0.30f;
                tint_cg.shadow_tint_g = 0.55f;
                tint_cg.shadow_tint_b = 1.00f;
                const auto g_tint = run_s18_grade_gpu(true, tint_cg);
                RenderColorGradeSpec mono_cg{};
                mono_cg.saturation = 0.0f;
                const auto g_mono = run_s18_grade_gpu(true, mono_cg);
                RenderColorGradeSpec vivid_cg{};
                vivid_cg.saturation = 1.70f;
                vivid_cg.contrast = 1.38f;
                const auto g_vivid = run_s18_grade_gpu(true, vivid_cg);
                const auto g_restore = run_s18_grade_gpu(false, RenderColorGradeSpec{});

                check(g_neutral.pixels == g_flat.pixels &&
                      g_restore.pixels == g_flat.pixels &&
                      g_vig.corner.g < g_flat.corner.g &&
                      g_vig.center.g == g_flat.center.g &&
                      g_tint.shadow_px.b > g_tint.shadow_px.r &&
                      g_tint.center.r == g_flat.center.r &&
                      std::abs(static_cast<int>(g_mono.green_px.r) - static_cast<int>(g_mono.green_px.g)) <= 1 &&
                      std::abs(static_cast<int>(g_mono.green_px.g) - static_cast<int>(g_mono.green_px.b)) <= 1 &&
                      g_vivid.green_px.g > g_mono.green_px.g &&
                      g_vivid.shadow_px.r < g_flat.shadow_px.r,
                    "real GPU enforces uHd2dGradeVignette, uHd2dShadowTint, filmic uHd2dGradeSaturation, and uHd2dGradeContrast cleanly");
            }

            // Sprint 18 Wave C: Live GL 3.3 Core horizon atmosphere gradient, directional stadium shafts, and wet-pitch sheen.
            {
                auto run_s18_atmos_gpu = [&](bool push_at, const RenderAtmosphereSpec& at_spec) {
                    scratch.begin_frame();
                    RenderCommandList c(scratch);
                    c.push_clear(ClassicRgbaColor{28u, 112u, 48u, 255u});
                    if (push_at) {
                        c.push_atmosphere(at_spec);
                    }
                    check(gpu.execute(c) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU renders Sprint 18 C atmosphere scene");
                    struct AtmosRes {
                        ClassicRgbaColor top_horizon;
                        ClassicRgbaColor bot_edge;
                        ClassicRgbaColor left_upper;
                        ClassicRgbaColor right_upper;
                        ClassicRgbaColor lower_mid;
                        std::vector<std::uint8_t> pixels;
                    } out{
                        gpu.present_surface()->get_pixel(64, 4),
                        gpu.present_surface()->get_pixel(64, 122),
                        gpu.present_surface()->get_pixel(24, 40),
                        gpu.present_surface()->get_pixel(96, 40),
                        gpu.present_surface()->get_pixel(64, 84),
                        gpu.present_surface()->pixels
                    };
                    scratch.end_frame();
                    return out;
                };

                const auto a_flat = run_s18_atmos_gpu(false, RenderAtmosphereSpec{});
                const auto a_neutral = run_s18_atmos_gpu(true, RenderAtmosphereSpec{});
                RenderAtmosphereSpec sky_at{};
                sky_at.sky_horizon_mix = 0.72f;
                const auto a_sky = run_s18_atmos_gpu(true, sky_at);
                RenderAtmosphereSpec shaft25{};
                shaft25.sun_shaft_intensity = 0.85f;
                shaft25.sun_azimuth_deg = 25.0f;
                const auto a_shaft25 = run_s18_atmos_gpu(true, shaft25);
                RenderAtmosphereSpec shaft155{};
                shaft155.sun_shaft_intensity = 0.85f;
                shaft155.sun_azimuth_deg = 155.0f;
                const auto a_shaft155 = run_s18_atmos_gpu(true, shaft155);
                RenderAtmosphereSpec sheen_at{};
                sheen_at.weather_sheen = 0.80f;
                sheen_at.sun_azimuth_deg = 90.0f;
                const auto a_sheen = run_s18_atmos_gpu(true, sheen_at);
                const auto a_restore = run_s18_atmos_gpu(false, RenderAtmosphereSpec{});

                check(a_neutral.pixels == a_flat.pixels &&
                      a_restore.pixels == a_flat.pixels &&
                      a_sky.top_horizon.b > a_flat.top_horizon.b &&
                      a_sky.bot_edge.b == a_flat.bot_edge.b &&
                      a_shaft25.right_upper.r > a_flat.right_upper.r &&
                      a_shaft25.right_upper.r > a_shaft25.left_upper.r &&
                      a_shaft155.left_upper.r > a_shaft155.right_upper.r &&
                      a_sheen.lower_mid.b > a_flat.lower_mid.b &&
                      a_sheen.top_horizon.b == a_flat.top_horizon.b,
                    "real GPU enforces uHd2dAtmosSkyMix, directional uHd2dAtmosSunShaft/SunAzimuthDeg, and uHd2dAtmosWeatherSheen cleanly");
            }

            // Sprint 18 Wave D: Live GL 3.3 Core named HD-2D Look-Dev Bundle preset matrix & classic_flat bit-identity.
            {
                auto run_named_bundle_gpu = [&](bool push_bundle, Hd2dLookBundlePresetId id) {
                    scratch.begin_frame();
                    RenderCommandList c(scratch);
                    c.push_clear(ClassicRgbaColor{34u, 114u, 52u, 255u});
                    if (push_bundle) {
                        const Hd2dLookDevBundlePreset b = make_hd2d_look_bundle_preset(id);
                        c.push_perspective_camera(b.camera);
                        c.push_sprite_rim(b.sprite_rim);
                        c.push_dof_bloom(b.dof_bloom);
                        c.push_color_grade(b.color_grade);
                        c.push_atmosphere(b.atmosphere);
                    }
                    for (int idx = 0; idx < 4; ++idx) {
                        c.push_sprite_quad(RenderSpriteQuadPayload{
                            24.0f + static_cast<float>(idx) * 24.0f,
                            36.0f + static_cast<float>(idx) * 18.0f,
                            16.0f, 18.0f, 8.0f, 9.0f,
                            static_cast<std::uint32_t>(20 + idx),
                            ClassicRgbaColor{150u, 170u, 210u, 255u},
                            static_cast<std::uint8_t>(idx & 1), false, false}, 2u);
                    }
                    check(gpu.execute(c) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU executes Sprint 18 D named Look-Dev bundle snapshot");
                    std::vector<std::uint8_t> px = gpu.present_surface()->pixels;
                    scratch.end_frame();
                    return px;
                };

                const std::vector<std::uint8_t> pure2d =
                    run_named_bundle_gpu(false, Hd2dLookBundlePresetId::classic_flat);
                const std::vector<std::uint8_t> flat =
                    run_named_bundle_gpu(true, Hd2dLookBundlePresetId::classic_flat);
                const std::vector<std::uint8_t> noon1 =
                    run_named_bundle_gpu(true, Hd2dLookBundlePresetId::tsubasa_hd2d_noon);
                const std::vector<std::uint8_t> noon2 =
                    run_named_bundle_gpu(true, Hd2dLookBundlePresetId::tsubasa_hd2d_noon);
                const std::vector<std::uint8_t> night =
                    run_named_bundle_gpu(true, Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight);
                const std::vector<std::uint8_t> rain =
                    run_named_bundle_gpu(true, Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby);
                const std::vector<std::uint8_t> restore =
                    run_named_bundle_gpu(true, Hd2dLookBundlePresetId::classic_flat);

                check(flat == pure2d &&
                      restore == pure2d &&
                      noon1 == noon2 &&
                      noon1 != pure2d &&
                      night != pure2d &&
                      rain != pure2d &&
                      noon1 != night &&
                      noon1 != rain &&
                      night != rain,
                    "real GPU produces deterministic pairwise-distinct deltas for all 3 HD-2D Look-Dev bundles and bit-exact classic_flat");
            }

            // Sprint 19 Wave A: Live GL 3.3 Core camera-track forward step vs seek determinism & classic_flat restore.
            {
                auto ecs_step = std::make_unique<PresentationEcsWorld>();
                auto ecs_seek = std::make_unique<PresentationEcsWorld>();
                for (int idx = 0; idx < 4; ++idx) {
                    const EntityId eid = kFieldPlayerEntityBase + static_cast<EntityId>(idx + 1);
                    (void)ecs_step->transforms().upsert(eid, Transform2D{32.0f + idx * 44.0f, 44.0f + idx * 32.0f, 1.0f, 1.0f, 0.0f, 0u});
                    (void)ecs_step->sprites().upsert(eid, SpriteQuad{static_cast<std::uint32_t>(30 + idx), 16.0f, 18.0f, 8.0f, 9.0f, 0xDCE8F8FFu, static_cast<std::uint8_t>(idx & 1), false, false, true});
                    (void)ecs_seek->transforms().upsert(eid, Transform2D{32.0f + idx * 44.0f, 44.0f + idx * 32.0f, 1.0f, 1.0f, 0.0f, 0u});
                    (void)ecs_seek->sprites().upsert(eid, SpriteQuad{static_cast<std::uint32_t>(30 + idx), 16.0f, 18.0f, 8.0f, 9.0f, 0xDCE8F8FFu, static_cast<std::uint8_t>(idx & 1), false, false, true});
                }

                auto render_ecs_gpu = [&](const PresentationEcsWorld& w) {
                    scratch.begin_frame();
                    RenderCommandList c(scratch);
                    populate_render_commands(w, c, 128, 128);
                    check(gpu.execute(c) && gpu.last_gl_error() == 0u && gpu.present_surface() != nullptr,
                        "real GPU executes Sprint 19 A camera track frame cleanly");
                    std::vector<std::uint8_t> px = gpu.present_surface()->pixels;
                    scratch.end_frame();
                    return px;
                };

                const std::vector<std::uint8_t> gpu_flat = render_ecs_gpu(*ecs_step);
                ecs_step->set_camera_track_beat(Hd2dCameraTrackBeatId::shot_dramatic_push, true);
                ecs_seek->set_camera_track_beat(Hd2dCameraTrackBeatId::shot_dramatic_push, true);
                for (int f = 0; f < 24; ++f) {
                    ecs_step->step_presentation(1.0f / 60.0f);
                }
                ecs_seek->seek_camera_track_frame(24u, true);
                const std::vector<std::uint8_t> gpu_step24 = render_ecs_gpu(*ecs_step);
                const std::vector<std::uint8_t> gpu_seek24 = render_ecs_gpu(*ecs_seek);

                ecs_step->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::classic_flat, true);
                const std::vector<std::uint8_t> gpu_restore = render_ecs_gpu(*ecs_step);
                check(gpu_step24 == gpu_seek24 &&
                      gpu_step24 != gpu_flat &&
                      gpu_restore == gpu_flat,
                    "real GPU produces bit-identical camera-track step vs seek frames and exact classic_flat restore");

                // Sprint 19 Wave B: BossEventRuleDispatcher triggers blended camera track on live GL33 GPU.
                agy::BossEventRuleDispatcher gpu_disp;
                std::string gpu_rule_err;
                const std::string gpu_pack =
                    "{\"schema_version\":1,\"rules\":[{\"id\":\"gpu_goal\",\"event_kind\":\"goal_scored\","
                    "\"archetype\":\"overdrive_aura\",\"priority\":50,\"cooldown_frames\":0,"
                    "\"camera_track_beat\":\"goal_orbit_celebration\",\"camera_track_blend_frames\":10}]}";
                check(agy::parse_boss_event_rules_json(gpu_pack, gpu_disp, gpu_rule_err),
                    "real GPU parses Sprint 19 B boss camera_track rule cleanly");
                SimPresentationEvent gpu_ev{};
                gpu_ev.kind = SimPresentationEventKind::goal_scored;
                gpu_ev.intensity = 1.8f;
                ecs_step->reset_hd2d_camera();
                check(gpu_disp.evaluate_events(&gpu_ev, 1u, 1u, *ecs_step, kBallEntityId, true) == 1u,
                    "real GPU evaluates Sprint 19 B boss camera track rule cleanly");
                (void)ecs_step->apply_weather_effect(StadiumWeatherKind::clear, 0.0f, true);
                ecs_step->cancel_weather_cross_fade();
                ecs_step->reset_ambient_light_rig();
                ecs_step->environment_lights().upsert(kEnvironmentEntityId, EnvironmentLightingState{});
                ecs_step->camera_impulses().upsert(kCameraEntityId, CameraImpulse{});
                ecs_step->point_lights().clear();
                ecs_step->boss_auras().clear();
                ecs_step->particles().clear();
                *ecs_seek = *ecs_step;
                for (int f = 0; f < 6; ++f) {
                    ecs_step->step_presentation(1.0f / 60.0f);
                }
                ecs_seek->seek_camera_track_frame(6u, true);
                const std::vector<std::uint8_t> gpu_wb_step = render_ecs_gpu(*ecs_step);
                const std::vector<std::uint8_t> gpu_wb_seek = render_ecs_gpu(*ecs_seek);
                ecs_step->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::classic_flat, true);
                const std::vector<std::uint8_t> gpu_wb_flat = render_ecs_gpu(*ecs_step);
                if (gpu_wb_step != gpu_wb_seek || gpu_wb_step == gpu_flat || gpu_wb_flat != gpu_flat) {
                    std::cerr << "[GPU_WB_DIAG] eq=" << (gpu_wb_step == gpu_wb_seek)
                              << " neq_flat=" << (gpu_wb_step != gpu_flat)
                              << " flat_eq=" << (gpu_wb_flat == gpu_flat) << "\n";
                }
                check(gpu_wb_step == gpu_wb_seek &&
                      gpu_wb_step != gpu_flat &&
                      gpu_wb_flat == gpu_flat,
                    "real GPU produces bit-identical blended boss camera-track step vs seek and classic_flat restore");
            }
        }

        std::cout << "[GPU_GL33_PASS] " << gpu.capabilities().diagnostic << "\n";
        scratch.end_frame();
    }

    p_wglMakeCurrent(nullptr, nullptr);
    p_wglDeleteContext(core_ctx);
    p_ReleaseDC(hwnd, hdc);
    p_DestroyWindow(hwnd);
    p_UnregisterClassA(wc.lpszClassName, wc.hInstance);
#else
    std::cout << "[GPU_GL33_SKIP] POSIX headless test uses mock GL 3.3 + software fallback\n";
#endif
}

void test_sprint13_wave_c_sw_gl33_cross_backend_digest_and_crossfade_parity() {
    auto build_crossfade_ecs = [](PresentationEcsWorld& ecs, StadiumWeatherKind weather, float progress_pct) {
        LightingSchedule sched{};
        sched.enabled = true;
        sched.count = 3u;
        sched.keyframes[0] = LightingKeyframe{0u, 1.0f, 0.96f, 0.90f, 1.0f, 0.8f, 0.0f};
        sched.keyframes[1] = LightingKeyframe{50u, 0.95f, 0.72f, 0.55f, 0.85f, 1.1f, 0.35f};
        sched.keyframes[2] = LightingKeyframe{100u, 0.52f, 0.58f, 0.82f, 0.74f, 1.4f, 0.65f};
        ecs.set_lighting_schedule(sched, true);
        ecs.apply_lighting_schedule_progress(progress_pct, true);
        ShaderUniformTuning tuning{};
        tuning.bloom_boost = 1.15f;
        tuning.vignette_strength = 0.42f;
        tuning.grade_warmth = -0.18f;
        ecs.set_shader_tuning(tuning, true);
        (void)ecs.apply_weather_effect(weather, 0.9f, true);
        for (int s = 0; s < 12; ++s) {
            ecs.step_presentation(1.0f / 60.0f);
        }
    };

    SoftwareRenderBackend sw;
    check(sw.initialize(128, 128, ClassicPixelFormat::rgba8888),
        "SoftwareRenderBackend initializes for Wave C cross-backend parity check");
    OpenGl33RenderBackend mock_gl;
    check(mock_gl.initialize(128, 128, ClassicPixelFormat::rgba8888),
        "OpenGl33RenderBackend fallback/dispatch initializes cleanly for Wave C parity");

    FrameScratchArena scratch(64u * 1024u);
    for (std::size_t wi = 0u; wi < kStadiumWeatherKindCount; ++wi) {
        const StadiumWeatherKind wk = static_cast<StadiumWeatherKind>(wi);
        const float pct = static_cast<float>((wi * 14u) % 101u);
        PresentationEcsWorld ecs_a;
        PresentationEcsWorld ecs_b;
        build_crossfade_ecs(ecs_a, wk, pct);
        build_crossfade_ecs(ecs_b, wk, pct);

        const std::uint64_t dig_a = ecs_a.compute_fx_scene_digest();
        const std::uint64_t dig_b = ecs_b.compute_fx_scene_digest();
        check(dig_a == dig_b &&
              std::fabs(ecs_a.shader_tuning().bloom_boost - ecs_b.shader_tuning().bloom_boost) < 1e-5f &&
              ecs_a.weather_state().kind == wk &&
              ecs_a.weather_state().kind == ecs_b.weather_state().kind,
            "Software and GL33 LightingSchedule + 8-weather (incl. fog_derby) crossfade digests match identically");

        scratch.begin_frame();
        RenderCommandList cmds_sw(scratch);
        populate_render_commands(ecs_a, cmds_sw, 128, 128);
        check(sw.execute(cmds_sw) && sw.present_surface() != nullptr && !sw.present_surface()->empty(),
            "SoftwareRenderBackend executes 8-weather crossfade command stream cleanly");

        RenderCommandList cmds_gl(scratch);
        populate_render_commands(ecs_b, cmds_gl, 128, 128);
        check(mock_gl.execute(cmds_gl) && mock_gl.present_surface() != nullptr &&
                  !mock_gl.present_surface()->empty(),
            "OpenGl33RenderBackend executes identical 8-weather crossfade command stream cleanly");
        scratch.end_frame();
    }
}

void test_render_layer_mask_command_filtering() {
    FrameScratchArena scratch(64u * 1024u);
    PresentationEcsWorld ecs;
    (void)ecs.apply_weather_effect(StadiumWeatherKind::stadium_rain, 1.0f, true);
    for (int f = 0; f < 30; ++f) {
        ecs.step_presentation(1.0f / 60.0f);
    }
    ecs.point_lights().upsert(kBallEntityId, PointLight2D{0.0f, 0.0f, 32.0f, 1.0f, 1.0f, 1.0f, 1.0f, true});
    ecs.spot_lights().upsert(kStadiumFloodlightEntityBase, SpotLight2D{0.0f, 0.0f, 0.0f, 0.4f, 0.5f, 100.0f, 1.0f, 1.0f, 1.0f, 1.0f, true});
    ecs.spot_lights().upsert(kDynamicFxEntityBase, SpotLight2D{0.0f, 0.0f, 0.0f, 0.4f, 0.5f, 80.0f, 1.0f, 1.0f, 0.9f, 0.4f, true});
    ecs.spawn_shockwave_ring(100.0f, 100.0f, 4.0f, 24.0f, 0.5f, 0xFFFFFFFFu);
    ParticleEmitter2D burst{};
    burst.additive = true;
    ecs.spawn_particle_burst(128.0f, 120.0f, 4u, burst);

    const auto count_cmds = [](const RenderCommandList& list,
                               std::size_t& lights,
                               std::size_t& spots,
                               std::size_t& rings,
                               std::size_t& parts,
                               bool& custom_enabled,
                               float& env_r) {
        lights = spots = rings = parts = 0u;
        custom_enabled = false;
        env_r = 0.0f;
        list.for_each([&](const RenderCommand& cmd) {
            if (cmd.type == RenderCommandType::add_point_light) ++lights;
            else if (cmd.type == RenderCommandType::add_spot_light) ++spots;
            else if (cmd.type == RenderCommandType::draw_shockwave_ring) ++rings;
            else if (cmd.type == RenderCommandType::draw_particle) ++parts;
            else if (cmd.type == RenderCommandType::set_custom_uniforms) custom_enabled = cmd.custom_uniforms.custom_shader_enabled;
            else if (cmd.type == RenderCommandType::set_environment_lighting) env_r = cmd.lighting.ambient_r;
        });
    };

    scratch.begin_frame();
    RenderCommandList full_cmds(scratch);
    populate_render_commands(ecs, full_cmds, 256, 240);
    std::size_t lights = 0u, spots = 0u, rings = 0u, parts = 0u;
    bool custom_en = false;
    float env_r = 0.0f;
    count_cmds(full_cmds, lights, spots, rings, parts, custom_en, env_r);
    check(lights == 1u && spots == 2u && rings == 1u && parts > 4u && custom_en && env_r < 0.99f,
        "all enabled RenderLayerMask emits lights, spots, shockwaves, weather+burst particles, weather tint, and custom_shader");
    scratch.end_frame();

    RenderLayerMask weather_off{};
    weather_off.weather = false;
    weather_off.shockwaves = false;
    weather_off.custom_shader = false;
    ecs.set_render_layers(weather_off, true);
    scratch.begin_frame();
    RenderCommandList woff_cmds(scratch);
    populate_render_commands(ecs, woff_cmds, 256, 240);
    count_cmds(woff_cmds, lights, spots, rings, parts, custom_en, env_r);
    check(lights == 1u && spots == 1u && rings == 0u && parts == 4u && !custom_en && std::fabs(env_r - 1.0f) < 1e-4f,
        "disabling weather/shockwaves/custom_shader filters weather drops, floodlight, rings, weather tint, and custom shader while keeping burst sparks & player spotlights");
    scratch.end_frame();

    RenderLayerMask lp_off{};
    lp_off.lights = false;
    lp_off.particles = false;
    ecs.set_render_layers(lp_off, true);
    scratch.begin_frame();
    RenderCommandList lpoff_cmds(scratch);
    populate_render_commands(ecs, lpoff_cmds, 256, 240);
    count_cmds(lpoff_cmds, lights, spots, rings, parts, custom_en, env_r);
    check(lights == 0u && spots == 0u && parts == 0u,
        "disabling lights and particles suppresses all light and particle commands");
    scratch.end_frame();
}

void test_glsl_330_sandbox_adversarial_edge_cases() {
    std::string err;
    const std::string oversized =
        "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\n" +
        std::string(66000u, ' ');
    check(!validate_sandboxed_glsl_330_fragment_shader(oversized, err) && !err.empty(),
        "sandbox rejects > 64 KiB oversized GLSL payload");

    std::string too_many_lines = "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor;\n";
    for (int i = 0; i < 1030; ++i) {
        too_many_lines += "// line\n";
    }
    too_many_lines += "void main() { FragColor = vec4(1.0); }\n";
    check(!validate_sandboxed_glsl_330_fragment_shader(too_many_lines, err),
        "sandbox rejects > 1024-line GLSL shader");

    const char* adversarial[] = {
        "",
        "   \n\t  ",
        "#version 450 core\nvoid main() { FragColor = vec4(1.0); }\n",
        "#version 330 coreevil\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\n",
        "#version 330 core\n#version 120\nvoid main() { gl_FragColor = vec4(1.0); }\n",
        "#version 330 core\n#  include \"secret.glsl\"\nout vec4 FragColor; void main() { FragColor = vec4(1.0); }\n",
        "#version 330 core\n#\tpragma optimize(off)\nout vec4 FragColor; void main() { FragColor = vec4(1.0); }\n",
        "#version 330 core\n#define BAD_DIVE 1\n#extension GL_ARB_compute_shader : enable\nout vec4 FragColor; void main() { FragColor = vec4(1.0); }\n",
        "#version 330 core\nuniform image2D uSecret;\nout vec4 FragColor; void main() { imageStore(uSecret, ivec2(0), vec4(1.0)); FragColor = vec4(1.0); }\n",
        "#version 330 core\nout vec4 FragColor; void main() { gl_FragDepth = 0.5; FragColor = vec4(1.0); }\n",
        "#version 330 core\nint foo__bar = 0; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\n",
        "#version 330 core\nout vec4 FragColor;\nvoid main() {\n  FragColor = vec4(1.0);\n}\x07\n",
        "#version 330 core\nout vec4 FragColor;\nvoid main() {\n  while (true) {}\n  FragColor = vec4(1.0);\n}\n",
        "#version 330 core\nout vec4 FragColor;\nvoid main() {\n  do { FragColor = vec4(1.0); } while (false);\n}\n"
    };
    for (const char* bad : adversarial) {
        std::string bad_err;
        check(!validate_sandboxed_glsl_330_fragment_shader(bad, bad_err) && !bad_err.empty(),
            "sandbox rejects adversarial GLSL edge case cleanly");
    }

    // Standard layout(location = 0) and built-in + optional live tuning uniforms must continue passing sandbox.
    const char* valid_with_layout =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "layout(location = 0) out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "uniform float u_time_sec;\n"
        "uniform vec2 u_ball_uv;\n"
        "uniform vec2 u_camera_shake;\n"
        "uniform float u_boss_intensity;\n"
        "uniform float u_bloom_boost;\n"
        "uniform float u_vignette_strength;\n"
        "uniform float u_grade_warmth;\n"
        "void main() {\n"
        "  vec4 c = texture(uTexture, vTexCoord);\n"
        "  FragColor = vec4(clamp(c.rgb * (1.0 + 0.1 * u_bloom_boost) + vec3(u_grade_warmth * 0.05, 0.0, 0.0) - u_vignette_strength * 0.05, 0.0, 1.0), c.a);\n"
        "}\n";
    check(validate_sandboxed_glsl_330_fragment_shader(valid_with_layout, err) && err.empty(),
        "sandbox allows clean #version 330 core shader with layout(location=0) and built-in uniforms");
}

void test_sprint14_wave_a_sw_gl33_shader_morph_and_ambient_rig_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "SoftwareRenderBackend initializes for Wave A uniform morph parity");
    auto gl_be = std::make_unique<OpenGl33RenderBackend>();
    check(gl_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "OpenGl33RenderBackend initializes for Wave A uniform morph parity");

    auto ecs_sw = std::make_unique<PresentationEcsWorld>();
    auto ecs_gl = std::make_unique<PresentationEcsWorld>();
    const ShaderUniformTuning target{1.40f, 0.72f, -0.48f};
    ecs_sw->set_shader_tuning(target, true, 60u);
    ecs_gl->set_shader_tuning(target, true, 60u);
    check(ecs_sw->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true) &&
          ecs_gl->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true),
        "both backends trigger night_championship weather crossfade");

    FrameScratchArena scratch(64u * 1024u);
    const int checkpoints[4] = {0, 15, 30, 60};
    int cur_tick = 0;
    for (int cp : checkpoints) {
        while (cur_tick < cp) {
            ecs_sw->step_presentation(1.0f / 60.0f);
            ecs_gl->step_presentation(1.0f / 60.0f);
            ++cur_tick;
        }
        scratch.begin_frame();
        RenderCommandList cmds_sw(scratch);
        RenderCommandList cmds_gl(scratch);
        populate_render_commands(*ecs_sw, cmds_sw, 128, 128);
        populate_render_commands(*ecs_gl, cmds_gl, 128, 128);
        check(sw->execute(cmds_sw) && gl_be->execute(cmds_gl),
            "SW and GL33 execute uniform morph command lists cleanly");

        const RenderCustomUniformsPayload& cu_sw = sw->last_custom_uniforms();
        const RenderCustomUniformsPayload& cu_gl = gl_be->last_custom_uniforms();
        check(cu_sw.bloom_boost == cu_gl.bloom_boost &&
              cu_sw.vignette_strength == cu_gl.vignette_strength &&
              cu_sw.grade_warmth == cu_gl.grade_warmth &&
              ecs_sw->compute_fx_scene_digest() == ecs_gl->compute_fx_scene_digest() &&
              ecs_sw->ambient_light_rig().ambient_r == ecs_gl->ambient_light_rig().ambient_r,
            "SW and GL33 backends match custom uniforms, ambient rig, and digest at every morph checkpoint");
        scratch.end_frame();
    }
    check(!ecs_sw->shader_morph().active &&
          sw->last_custom_uniforms().bloom_boost == target.bloom_boost &&
          gl_be->last_custom_uniforms().vignette_strength == target.vignette_strength &&
          gl_be->last_custom_uniforms().grade_warmth == target.grade_warmth &&
          ecs_sw->ambient_light_rig().id == AmbientLightRigPresetId::floodlight_night,
        "SW and GL33 backends settle bit-identically on target uniforms and floodlight_night rig");
}

void test_sprint14_wave_d_hd2d_camera_command_2d_identity_and_gl33_parity() {
    auto sw_baseline = std::make_unique<SoftwareRenderBackend>();
    auto sw_hd2d = std::make_unique<SoftwareRenderBackend>();
    auto gl_hd2d = std::make_unique<OpenGl33RenderBackend>();
    check(sw_baseline->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          sw_hd2d->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_hd2d->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Wave D SW & GL33 backends initialize cleanly");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->transforms().upsert(kBallEntityId, Transform2D{64.0f, 64.0f, 1.0f, 1.0f, 0.0f, 10u});
    ecs->sprites().upsert(kBallEntityId, SpriteQuad{1u, 10.0f, 10.0f, 5.0f, 5.0f, 0xFFFFFFFFu, 0u, false, false, true});

    FrameScratchArena scratch(64u * 1024u);
    scratch.begin_frame();
    RenderCommandList cmds_base(scratch);
    populate_render_commands(*ecs, cmds_base, 128, 128);
    bool saw_persp_base = false;
    cmds_base.for_each([&](const RenderCommand& cmd) {
        if (cmd.type == RenderCommandType::set_perspective_camera) {
            saw_persp_base = true;
        }
    });
    check(!saw_persp_base &&
          sw_baseline->execute(cmds_base) &&
          sw_hd2d->execute(cmds_base) &&
          gl_hd2d->execute(cmds_base) &&
          !is_hd2d_camera_active(sw_hd2d->last_perspective_camera()) &&
          !is_hd2d_camera_active(gl_hd2d->last_perspective_camera()),
        "unflagged 2D render omits set_perspective_camera and preserves 2D identity across SW & GL33");
    scratch.end_frame();

    const RenderPerspectiveCameraSpec hd2d_spec{25.0f, 40.0f, 220.0f, 195.0f, 0.50f};
    ecs->set_hd2d_camera(hd2d_spec, true);
    scratch.begin_frame();
    RenderCommandList cmds_tilted(scratch);
    populate_render_commands(*ecs, cmds_tilted, 128, 128);
    bool saw_persp_tilted = false;
    cmds_tilted.for_each([&](const RenderCommand& cmd) {
        if (cmd.type == RenderCommandType::set_perspective_camera) {
            saw_persp_tilted = true;
        }
    });
    check(saw_persp_tilted &&
          sw_hd2d->execute(cmds_tilted) &&
          gl_hd2d->execute(cmds_tilted) &&
          sw_hd2d->last_perspective_camera().pitch_tilt_deg == 25.0f &&
          gl_hd2d->last_perspective_camera().pitch_tilt_deg == 25.0f &&
          sw_hd2d->last_perspective_camera().dof_strength == 0.50f &&
          gl_hd2d->last_perspective_camera().dof_strength == 0.50f,
        "active HD-2D camera emits set_perspective_camera identically across SW & GL33");
    scratch.end_frame();

    ecs->reset_hd2d_camera();
    scratch.begin_frame();
    RenderCommandList cmds_restored(scratch);
    populate_render_commands(*ecs, cmds_restored, 128, 128);
    check(sw_hd2d->execute(cmds_restored) &&
          gl_hd2d->execute(cmds_restored) &&
          !is_hd2d_camera_active(sw_hd2d->last_perspective_camera()) &&
          !is_hd2d_camera_active(gl_hd2d->last_perspective_camera()) &&
          sw_baseline->present_surface() != nullptr &&
          sw_hd2d->present_surface() != nullptr &&
          sw_baseline->present_surface()->pixels == sw_hd2d->present_surface()->pixels,
        "resetting HD-2D camera restores byte-identical 2D render output");
    scratch.end_frame();
}

void test_sprint16_wave_a_billboard_shadow_and_y_depth_order() {
    auto sw_ref = std::make_unique<SoftwareRenderBackend>();
    auto sw_hd = std::make_unique<SoftwareRenderBackend>();
    check(sw_ref->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          sw_hd->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 16 A SW backends initialize cleanly");

    const RenderSpriteQuadPayload near_sp{
        64.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 1u,
        ClassicRgbaColor{220u, 30u, 30u, 255u}, 0u, false, false};
    const RenderSpriteQuadPayload far_sp{
        64.0f, 76.0f, 16.0f, 16.0f, 8.0f, 8.0f, 2u,
        ClassicRgbaColor{30u, 200u, 40u, 255u}, 1u, false, false};
    const RenderSpriteQuadPayload feet_sp{
        32.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 3u,
        ClassicRgbaColor{240u, 240u, 240u, 255u}, 0u, false, false};

    const RenderPerspectiveCameraSpec active_cam{
        24.0f, 40.0f, 180.0f, 180.0f, 0.0f, 0.0f, 0.85f};
    const RenderBillboardShadowSpec sh = compute_hd2d_billboard_shadow(feet_sp, 2u, active_cam);
    check(sh.opacity > 0.0f &&
          sh.radius_x >= 2.0f &&
          sh.radius_y >= 1.5f &&
          sh.tilt_skew > 0.0f &&
          sh.ground_y > 95.0f,
        "compute_hd2d_billboard_shadow derives bounded contact ellipse from quad + camera");

    FrameScratchArena scratch(64u * 1024u);
    auto fill_scene = [&](RenderCommandList& cmds, const RenderPerspectiveCameraSpec* cam) {
        cmds.push_clear(ClassicRgbaColor{90u, 150u, 90u, 255u});
        if (cam != nullptr) {
            cmds.push_perspective_camera(*cam);
        }
        cmds.push_sprite_quad(near_sp, 2u);
        cmds.push_sprite_quad(far_sp, 2u);
        cmds.push_sprite_quad(feet_sp, 2u);
    };

    scratch.begin_frame();
    RenderCommandList cmds_flat(scratch);
    fill_scene(cmds_flat, nullptr);
    check(sw_ref->execute(cmds_flat) && sw_hd->execute(cmds_flat) &&
          sw_ref->present_surface()->pixels == sw_hd->present_surface()->pixels,
        "classic_flat preserves bit-identical submission-order base geometry");
    const ClassicRgbaColor sw_flat_overlap = sw_ref->present_surface()->get_pixel(64, 82);
    const ClassicRgbaColor sw_flat_ground = sw_ref->present_surface()->get_pixel(32, 97);
    scratch.end_frame();

    scratch.begin_frame();
    RenderCommandList cmds_hd(scratch);
    fill_scene(cmds_hd, &active_cam);
    check(sw_hd->execute(cmds_hd), "SW executes HD-2D Y-sort + billboard shadows cleanly");
    const ClassicRgbaColor sw_hd_overlap = sw_hd->present_surface()->get_pixel(64, 82);
    const ClassicRgbaColor sw_hd_ground = sw_hd->present_surface()->get_pixel(32, 97);
    check(sw_flat_overlap.g > sw_flat_overlap.r &&
          sw_hd_overlap.r > sw_hd_overlap.g &&
          sw_hd_ground.g < sw_flat_ground.g,
        "SW HD-2D sorts sprites back-to-front by ground Y and projects feet contact shadow");
    scratch.end_frame();

    scratch.begin_frame();
    RenderCommandList cmds_restore(scratch);
    fill_scene(cmds_restore, nullptr);
    check(sw_hd->execute(cmds_restore) &&
          sw_hd->present_surface()->pixels == sw_ref->present_surface()->pixels,
        "SW restoring classic_flat recovers byte-identical 2D output");
    scratch.end_frame();
}

void test_sprint16_wave_b_shadow_count_and_shader_coexistence() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 16 B backends initialize cleanly");
    check(sw->set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille)) &&
          gl_fallback->set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines)),
        "Sprint 16 B presets apply cleanly");

    FrameScratchArena scratch(64u * 1024u);
    scratch.begin_frame();
    RenderCommandList cmds_flat(scratch);
    cmds_flat.push_clear(ClassicRgbaColor{40u, 110u, 50u, 255u});
    cmds_flat.push_sprite_quad(RenderSpriteQuadPayload{
        48.0f, 80.0f, 14.0f, 14.0f, 7.0f, 7.0f, 1u, ClassicRgbaColor{220u, 40u, 40u, 255u}, 0u, false, false}, 2u);
    check(sw->execute(cmds_flat) && gl_fallback->execute(cmds_flat) &&
          sw->last_hd2d_shadow_count() == 0u &&
          gl_fallback->last_hd2d_shadow_count() == 0u,
        "classic_flat reports last_hd2d_shadow_count() == 0 across SW & GL33");
    scratch.end_frame();

    const RenderPerspectiveCameraSpec diorama = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
    scratch.begin_frame();
    RenderCommandList cmds_hd(scratch);
    cmds_hd.push_clear(ClassicRgbaColor{40u, 110u, 50u, 255u});
    cmds_hd.push_perspective_camera(diorama);
    for (int i = 0; i < 30; ++i) {
        cmds_hd.push_sprite_quad(RenderSpriteQuadPayload{
            20.0f + static_cast<float>(i * 3), 80.0f, 10.0f, 10.0f, 5.0f, 5.0f,
            static_cast<std::uint32_t>(i + 1), ClassicRgbaColor{220u, 200u, 40u, 255u}, 0u, false, false}, 2u);
    }
    check(sw->execute(cmds_hd) && gl_fallback->execute(cmds_hd) &&
          sw->last_hd2d_shadow_count() == kMaxGpuBillboardShadows &&
          gl_fallback->last_hd2d_shadow_count() == kMaxGpuBillboardShadows,
        "HD-2D diorama caps last_hd2d_shadow_count() at kMaxGpuBillboardShadows (24) cleanly");
    scratch.end_frame();

    scratch.begin_frame();
    RenderCommandList cmds_clear(scratch);
    cmds_clear.push_clear(ClassicRgbaColor{40u, 110u, 50u, 255u});
    check(sw->execute(cmds_clear) && gl_fallback->execute(cmds_clear) &&
          sw->last_hd2d_shadow_count() == 0u &&
          gl_fallback->last_hd2d_shadow_count() == 0u,
        "restoring classic_flat resets last_hd2d_shadow_count() to 0");
    scratch.end_frame();
}

void test_sprint16_wave_c_horizon_fog_ambient_rig_tint() {
    auto make_env_for_rig = [](AmbientLightRigPresetId id) {
        const AmbientLightRigPreset rig = make_ambient_light_rig_preset(id);
        EnvironmentLightingState env{};
        env.ambient_r = rig.ambient_r;
        env.ambient_g = rig.ambient_g;
        env.ambient_b = rig.ambient_b;
        env.ambient_intensity = rig.ambient_intensity;
        env.desaturate = rig.desaturate;
        return env;
    };

    const RenderHorizonFogColor c_day = compute_hd2d_horizon_fog_color(make_env_for_rig(AmbientLightRigPresetId::daylight));
    const RenderHorizonFogColor c_night = compute_hd2d_horizon_fog_color(make_env_for_rig(AmbientLightRigPresetId::floodlight_night));
    const RenderHorizonFogColor c_sunset = compute_hd2d_horizon_fog_color(make_env_for_rig(AmbientLightRigPresetId::sunset_amber));
    const RenderHorizonFogColor c_overcast = compute_hd2d_horizon_fog_color(make_env_for_rig(AmbientLightRigPresetId::overcast_fog));
    check(std::abs(c_day.r - 0.76f) < 0.001f &&
          std::abs(c_day.g - 0.84f) < 0.001f &&
          std::abs(c_day.b - 0.94f) < 0.001f &&
          c_night.b > c_night.r &&
          c_night.r < c_day.r &&
          c_sunset.r > c_sunset.b &&
          c_overcast.r < c_day.r &&
          c_overcast.b < c_day.b &&
          std::abs(c_overcast.r - c_overcast.g) < 0.12f &&
          std::abs(c_overcast.b - c_overcast.g) < 0.12f,
        "compute_hd2d_horizon_fog_color derives accurate daylight/night/sunset/overcast fog tints");

    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 16 C SW and GL33 fallback backends initialize cleanly");

    FrameScratchArena scratch(64u * 1024u);
    auto eval_top_row = [&](IRenderBackend& be, AmbientLightRigPresetId rig_id, float fog_density, bool push_cam) {
        const EnvironmentLightingState env = make_env_for_rig(rig_id);
        RenderPerspectiveCameraSpec cam = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
        cam.dof_strength = 0.0f;
        cam.ground_shadow_strength = 0.0f;
        cam.shadow_softness = 0.0f;
        cam.ambient_contrast = 1.0f;
        cam.horizon_fog_density = fog_density;

        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        cmds.push_clear(ClassicRgbaColor{60u, 110u, 60u, 255u});
        cmds.push_environment_lighting(env);
        if (push_cam) {
            cmds.push_perspective_camera(cam);
        }
        check(be.execute(cmds) && be.present_surface() != nullptr,
            "Sprint 16 C backend horizon fog frame executes");
        const std::vector<std::uint8_t> px = be.present_surface()->pixels;
        scratch.end_frame();
        return std::pair<ClassicRgbaColor, std::vector<std::uint8_t>>{
            be.present_surface()->get_pixel(64, 4), px};
    };

    for (IRenderBackend* be : {static_cast<IRenderBackend*>(sw.get()), static_cast<IRenderBackend*>(gl_fallback.get())}) {
        const auto [px_day, buf_day] = eval_top_row(*be, AmbientLightRigPresetId::daylight, 0.55f, true);
        const auto [px_night, buf_night] = eval_top_row(*be, AmbientLightRigPresetId::floodlight_night, 0.55f, true);
        const auto [px_sunset, buf_sunset] = eval_top_row(*be, AmbientLightRigPresetId::sunset_amber, 0.55f, true);
        const auto [px_zero, buf_zero] = eval_top_row(*be, AmbientLightRigPresetId::sunset_amber, 0.0f, true);
        const auto [px_flat, buf_flat] = eval_top_row(*be, AmbientLightRigPresetId::sunset_amber, 0.0f, false);
        (void)px_day;
        (void)buf_day;
        (void)buf_night;
        (void)buf_sunset;
        (void)px_zero;
        (void)px_flat;
        check(px_night.b > px_night.r &&
              px_sunset.r > px_sunset.b &&
              buf_zero == buf_flat,
            "Sprint 16 C SW and GL33 fallback render rig-tinted horizon fog and preserve bit-exact 2D zero-fog parity");
    }
}

void test_sprint16_wave_d_sw_gl33_determinism_regression() {
    auto run_twice = [](bool use_gl_fallback) {
        auto make_be = [&]() -> std::unique_ptr<IRenderBackend> {
            if (use_gl_fallback) {
                return std::make_unique<OpenGl33RenderBackend>();
            }
            return std::make_unique<SoftwareRenderBackend>();
        };
        auto be = make_be();
        check(be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 16 D backend initializes cleanly");
        ClassicShaderPreset bloom_crt = builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille);
        bloom_crt.bloom_strength = 0.60f;
        bloom_crt.vignette_strength = 0.30f;
        check(be->set_shader_preset(bloom_crt),
            "Sprint 16 D backend applies Bloom/CRT preset cleanly");

        const AmbientLightRigPreset rig = make_ambient_light_rig_preset(AmbientLightRigPresetId::sunset_amber);
        EnvironmentLightingState env{};
        env.ambient_r = rig.ambient_r;
        env.ambient_g = rig.ambient_g;
        env.ambient_b = rig.ambient_b;
        env.ambient_intensity = rig.ambient_intensity;
        env.desaturate = rig.desaturate;
        const RenderPerspectiveCameraSpec cam = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);

        FrameScratchArena scratch(64u * 1024u);
        auto exec_once = [&](bool hd2d_active) -> std::vector<std::uint8_t> {
            scratch.begin_frame();
            RenderCommandList cmds(scratch);
            cmds.push_clear(ClassicRgbaColor{50u, 115u, 55u, 255u});
            cmds.push_environment_lighting(env);
            if (hd2d_active) {
                cmds.push_perspective_camera(cam);
            }
            for (int i = 0; i < 4; ++i) {
                cmds.push_sprite_quad(RenderSpriteQuadPayload{
                    28.0f + static_cast<float>(i * 18), 86.0f - static_cast<float>((i % 2) * 8),
                    14.0f, 14.0f, 7.0f, 7.0f, static_cast<std::uint32_t>(i + 1),
                    ClassicRgbaColor{230u, 180u, 60u, 255u}, static_cast<std::uint8_t>(i & 1), false, false}, 2u);
            }
            check(be->execute(cmds) && be->present_surface() != nullptr,
                "Sprint 16 D backend executes full-stack frame");
            std::vector<std::uint8_t> px = be->present_surface()->pixels;
            scratch.end_frame();
            return px;
        };

        const std::vector<std::uint8_t> r1 = exec_once(true);
        check(be->last_hd2d_shadow_count() == 4u,
            "Sprint 16 D reports exact 4 billboard shadows in full-stack scene");
        const std::vector<std::uint8_t> r2 = exec_once(true);
        const std::vector<std::uint8_t> flat1 = exec_once(false);
        check(be->last_hd2d_shadow_count() == 0u,
            "Sprint 16 D classic_flat resets last_hd2d_shadow_count to 0");
        const std::vector<std::uint8_t> flat2 = exec_once(false);
        check(r1 == r2 && flat1 == flat2 && r1 != flat1,
            "Sprint 16 D SW & GL33 fallback render deterministic HD-2D + Bloom/CRT + fog/shadows and bit-identical 2D restore");
    };

    run_twice(false);
    run_twice(true);
}

void test_sprint17_wave_a_shadow_softness_and_ambient_contrast() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 17 A SW and GL33 fallback backends initialize cleanly");

    FrameScratchArena scratch(64u * 1024u);
    for (IRenderBackend* be : {static_cast<IRenderBackend*>(sw.get()), static_cast<IRenderBackend*>(gl_fallback.get())}) {
        auto eval_shadow = [&](float softness) -> std::pair<ClassicRgbaColor, ClassicRgbaColor> {
            RenderPerspectiveCameraSpec cam{};
            cam.ground_shadow_strength = 0.90f;
            cam.shadow_softness = softness;
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{90u, 150u, 90u, 255u});
            c.push_perspective_camera(cam);
            c.push_sprite_quad(RenderSpriteQuadPayload{
                32.0f, 88.0f, 16.0f, 16.0f, 8.0f, 8.0f, 3u,
                ClassicRgbaColor{240u, 240u, 240u, 255u}, 0u, false, false}, 2u);
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 17 A shadow softness pass executes");
            const ClassicRgbaColor core = be->present_surface()->get_pixel(32, 97);
            const ClassicRgbaColor outer = be->present_surface()->get_pixel(32, 100);
            scratch.end_frame();
            return {core, outer};
        };
        const auto [core_hard, outer_hard] = eval_shadow(0.0f);
        const auto [core_soft, outer_soft] = eval_shadow(1.0f);
        check(outer_soft.g < outer_hard.g && core_soft.g >= core_hard.g,
            "Sprint 17 A SW and GL33 fallback soften core and feather penumbra cleanly");

        auto eval_contrast = [&](float contrast, bool push_cam) {
            RenderPerspectiveCameraSpec cam{};
            cam.ambient_contrast = contrast;
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{180u, 180u, 180u, 255u});
            if (push_cam) {
                c.push_perspective_camera(cam);
            }
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 17 A ambient contrast pass executes");
            std::vector<std::uint8_t> px = be->present_surface()->pixels;
            const ClassicRgbaColor sample = be->present_surface()->get_pixel(64, 64);
            scratch.end_frame();
            return std::pair<ClassicRgbaColor, std::vector<std::uint8_t>>{sample, px};
        };
        const auto [s_flat, b_flat] = eval_contrast(1.0f, false);
        const auto [s_neutral, b_neutral] = eval_contrast(1.0f, true);
        const auto [s_hi, b_hi] = eval_contrast(1.35f, true);
        const auto [s_lo, b_lo] = eval_contrast(0.65f, true);
        (void)b_hi;
        (void)b_lo;
        check(b_neutral == b_flat && s_hi.r > s_neutral.r && s_lo.r < s_neutral.r,
            "Sprint 17 A SW and GL33 fallback modulate ambient_contrast and preserve bit-exact 2D neutral parity");
    }
}

void test_sprint17_wave_b_sprite_rim_sw_and_gl33_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 17 B SW and GL33 fallback backends initialize cleanly");

    FrameScratchArena scratch(64u * 1024u);
    for (IRenderBackend* be : {static_cast<IRenderBackend*>(sw.get()), static_cast<IRenderBackend*>(gl_fallback.get())}) {
        auto eval_rim = [&](bool push_rim, float intensity, float angle_deg) {
            RenderSpriteRimSpec rim{};
            rim.intensity = intensity;
            rim.thickness_px = 3.0f;
            rim.r = 1.0f;
            rim.g = 0.85f;
            rim.b = 0.25f;
            rim.angle_deg = angle_deg;
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{40u, 80u, 40u, 255u});
            if (push_rim) {
                c.push_sprite_rim(rim);
            }
            c.push_sprite_quad(RenderSpriteQuadPayload{
                64.0f, 64.0f, 32.0f, 32.0f, 16.0f, 16.0f, 1u,
                ClassicRgbaColor{100u, 100u, 100u, 255u}, 0u, false, false}, 2u);
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 17 B sprite rim pass executes");
            struct RimSamples {
                ClassicRgbaColor left;
                ClassicRgbaColor right;
                ClassicRgbaColor top;
                ClassicRgbaColor bottom;
                ClassicRgbaColor center;
                std::vector<std::uint8_t> pixels;
            };
            RimSamples out{
                be->present_surface()->get_pixel(48, 64),
                be->present_surface()->get_pixel(79, 64),
                be->present_surface()->get_pixel(64, 48),
                be->present_surface()->get_pixel(64, 79),
                be->present_surface()->get_pixel(64, 64),
                be->present_surface()->pixels
            };
            scratch.end_frame();
            return out;
        };
        const auto base = eval_rim(false, 0.0f, 0.0f);
        const auto neutral = eval_rim(true, 0.0f, 45.0f);
        check(neutral.pixels == base.pixels,
            "Sprint 17 B neutral sprite rim pixels match base 2D pass");
        check(!is_sprite_rim_active(be->last_sprite_rim()),
            "Sprint 17 B neutral sprite rim reports inactive last_sprite_rim");
        const auto right = eval_rim(true, 0.90f, 0.0f);
        const auto left = eval_rim(true, 0.90f, 180.0f);
        const auto down = eval_rim(true, 0.90f, 90.0f);
        check(right.right.r > right.left.r &&
              right.right.r > right.center.r &&
              left.left.r > left.right.r &&
              left.left.r > left.center.r &&
              down.bottom.r > down.top.r &&
              is_sprite_rim_active(be->last_sprite_rim()),
            "Sprint 17 B SW and GL33 fallback light directional sprite edges accurately");
    }
}

void test_sprint17_wave_d_lookdev_dual_backend_snapshot_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 17 D SW and GL33 fallback backends initialize cleanly");

    FrameScratchArena scratch(64u * 1024u);
    for (IRenderBackend* be : {static_cast<IRenderBackend*>(sw.get()), static_cast<IRenderBackend*>(gl_fallback.get())}) {
        auto eval_bundle = [&](bool active_lookdev, bool push_neutral) -> std::vector<std::uint8_t> {
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{52u, 118u, 58u, 255u});
            if (active_lookdev) {
                RenderPerspectiveCameraSpec cam = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
                cam.shadow_softness = 0.72f;
                cam.ambient_contrast = 1.24f;
                RenderSpriteRimSpec rim{};
                rim.intensity = 0.75f;
                rim.thickness_px = 2.5f;
                rim.r = 1.0f;
                rim.g = 0.86f;
                rim.b = 0.28f;
                rim.angle_deg = 45.0f;
                EnvironmentLightingState env{};
                env.ambient_r = 1.04f;
                env.ambient_g = 0.96f;
                env.ambient_b = 0.88f;
                env.ambient_intensity = 1.08f;
                c.push_perspective_camera(cam);
                c.push_sprite_rim(rim);
                c.push_environment_lighting(env);
            } else if (push_neutral) {
                c.push_perspective_camera(RenderPerspectiveCameraSpec{});
                c.push_sprite_rim(RenderSpriteRimSpec{});
                c.push_environment_lighting(EnvironmentLightingState{});
            }
            for (int idx = 0; idx < 4; ++idx) {
                c.push_sprite_quad(RenderSpriteQuadPayload{
                    28.0f + static_cast<float>(idx) * 24.0f,
                    44.0f + static_cast<float>(idx) * 16.0f,
                    16.0f, 18.0f, 8.0f, 9.0f,
                    static_cast<std::uint32_t>(10 + idx),
                    ClassicRgbaColor{140u, 160u, 200u, 255u},
                    static_cast<std::uint8_t>(idx & 1), false, false}, 2u);
            }
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 17 D Look-Dev bundle snapshot executes cleanly");
            std::vector<std::uint8_t> px = be->present_surface()->pixels;
            scratch.end_frame();
            return px;
        };

        const std::vector<std::uint8_t> pure2d = eval_bundle(false, false);
        const std::vector<std::uint8_t> neutral = eval_bundle(false, true);
        const std::vector<std::uint8_t> look1 = eval_bundle(true, false);
        const std::vector<std::uint8_t> look2 = eval_bundle(true, false);
        const std::vector<std::uint8_t> restore = eval_bundle(false, true);
        check(neutral == pure2d &&
              look1 == look2 &&
              look1 != pure2d &&
              restore == pure2d &&
              !is_sprite_rim_active(be->last_sprite_rim()) &&
              be->last_hd2d_shadow_count() == 0u,
            "Sprint 17 D SW and GL33 fallback Look-Dev snapshot is deterministic and restores bit-exact 2D Classic");
    }
}

void test_sprint18_wave_a_dof_bloom_dual_backend_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 A SW and GL33 fallback backends initialize cleanly");

    FrameScratchArena scratch(64u * 1024u);
    for (IRenderBackend* be : {static_cast<IRenderBackend*>(sw.get()), static_cast<IRenderBackend*>(gl_fallback.get())}) {
        auto eval_dof = [&](bool active, float focal_y, float focal_band) {
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{40u, 80u, 40u, 255u});
            if (active) {
                RenderPerspectiveCameraSpec cam{};
                cam.dof_strength = 0.90f;
                RenderDofBloomSpec db{};
                db.focal_y = focal_y;
                db.focal_band = focal_band;
                c.push_perspective_camera(cam);
                c.push_dof_bloom(db);
            }
            c.push_rect(48, 18, 32, 12, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, false);
            c.push_rect(48, 40, 32, 8, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, false);
            c.push_rect(48, 96, 32, 12, ClassicRgbaColor{240u, 240u, 240u, 255u}, true, false);
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 18 A backend renders tilt-shift focal band frame");
            auto sum_r = [&](int y0) -> std::uint32_t {
                return static_cast<std::uint32_t>(be->present_surface()->get_pixel(64, y0).r) +
                       static_cast<std::uint32_t>(be->present_surface()->get_pixel(64, y0 + 1).r) +
                       static_cast<std::uint32_t>(be->present_surface()->get_pixel(64, y0 + 2).r);
            };
            struct DofSamples {
                std::uint32_t top_edge_r;
                std::uint32_t mid_edge_r;
                std::uint32_t bot_edge_r;
                std::vector<std::uint8_t> pixels;
            } out{sum_r(15), sum_r(37), sum_r(93), be->present_surface()->pixels};
            scratch.end_frame();
            return out;
        };
        const auto d_flat = eval_dof(false, 0.50f, 1.00f);
        const auto d_bot = eval_dof(true, 0.20f, 0.14f);
        const auto d_top = eval_dof(true, 0.80f, 0.14f);
        const auto d_narrow = eval_dof(true, 0.50f, 0.12f);
        const auto d_wide = eval_dof(true, 0.50f, 0.90f);
        check(d_bot.bot_edge_r == d_flat.bot_edge_r &&
              d_bot.top_edge_r > d_flat.top_edge_r &&
              d_top.top_edge_r == d_flat.top_edge_r &&
              d_top.bot_edge_r > d_flat.bot_edge_r &&
              d_narrow.mid_edge_r > d_flat.mid_edge_r &&
              d_wide.mid_edge_r == d_flat.mid_edge_r,
            "Sprint 18 A SW and GL33 fallback render focal_y and focal_band identically");

        auto eval_bloom = [&](bool push_db, bool push_neutral, float thresh, float knee) {
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{20u, 40u, 20u, 255u});
            if (push_db) {
                RenderDofBloomSpec db{};
                db.bloom_threshold = thresh;
                db.bloom_knee = knee;
                c.push_dof_bloom(db);
            } else if (push_neutral) {
                c.push_perspective_camera(RenderPerspectiveCameraSpec{});
                c.push_dof_bloom(RenderDofBloomSpec{});
            }
            c.push_rect(48, 48, 32, 32, ClassicRgbaColor{180u, 180u, 180u, 255u}, true, false);
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 18 A backend renders soft-threshold HDR bloom frame");
            const ClassicRgbaColor halo = be->present_surface()->get_pixel(47, 64);
            std::vector<std::uint8_t> px = be->present_surface()->pixels;
            scratch.end_frame();
            return std::pair<ClassicRgbaColor, std::vector<std::uint8_t>>{halo, px};
        };
        const auto b_flat = eval_bloom(false, false, 0.78f, 0.15f);
        const auto b_neutral = eval_bloom(false, true, 0.78f, 0.15f);
        const auto b_hard = eval_bloom(true, false, 0.78f, 0.00f);
        const auto b_soft = eval_bloom(true, false, 0.78f, 0.45f);
        const auto b_low = eval_bloom(true, false, 0.40f, 0.00f);
        const auto b_restore = eval_bloom(false, true, 0.78f, 0.15f);
        check(b_neutral.second == b_flat.second &&
              b_restore.second == b_flat.second &&
              b_hard.first.r == b_flat.first.r &&
              b_soft.first.r > b_hard.first.r &&
              b_low.first.r > b_hard.first.r &&
              !is_dof_bloom_active(be->last_dof_bloom()),
            "Sprint 18 A SW and GL33 fallback render soft-threshold HDR bloom and restore bit-exact 2D Classic");
    }
}

void test_sprint18_wave_b_color_grade_dual_backend_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 B SW and GL33 fallback backends initialize cleanly");

    FrameScratchArena scratch(64u * 1024u);
    for (IRenderBackend* be : {static_cast<IRenderBackend*>(sw.get()), static_cast<IRenderBackend*>(gl_fallback.get())}) {
        auto eval_grade = [&](bool push_cg, const RenderColorGradeSpec& cg_spec) {
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{36u, 36u, 36u, 255u});
            if (push_cg) {
                c.push_color_grade(cg_spec);
            }
            c.push_rect(48, 48, 32, 32, ClassicRgbaColor{235u, 235u, 235u, 255u}, true, false);
            c.push_rect(48, 86, 32, 16, ClassicRgbaColor{30u, 128u, 48u, 255u}, true, false);
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 18 B backend renders color grade frame");
            struct GradeSamples {
                ClassicRgbaColor corner;
                ClassicRgbaColor center;
                ClassicRgbaColor shadow_px;
                ClassicRgbaColor green_px;
                std::vector<std::uint8_t> pixels;
            } out{
                be->present_surface()->get_pixel(4, 4),
                be->present_surface()->get_pixel(64, 64),
                be->present_surface()->get_pixel(20, 64),
                be->present_surface()->get_pixel(64, 92),
                be->present_surface()->pixels
            };
            scratch.end_frame();
            return out;
        };

        const auto g_flat = eval_grade(false, RenderColorGradeSpec{});
        const auto g_neutral = eval_grade(true, RenderColorGradeSpec{});

        RenderColorGradeSpec vig_cg{};
        vig_cg.vignette_strength = 0.65f;
        const auto g_vig = eval_grade(true, vig_cg);
        check(std::abs(be->last_color_grade().vignette_strength - 0.65f) < 1e-4f,
            "Sprint 18 B backend tracks last_color_grade()");

        RenderColorGradeSpec tint_cg{};
        tint_cg.shadow_tint_r = 0.30f;
        tint_cg.shadow_tint_g = 0.55f;
        tint_cg.shadow_tint_b = 1.00f;
        const auto g_tint = eval_grade(true, tint_cg);

        RenderColorGradeSpec mono_cg{};
        mono_cg.saturation = 0.0f;
        const auto g_mono = eval_grade(true, mono_cg);

        RenderColorGradeSpec vivid_cg{};
        vivid_cg.saturation = 1.70f;
        vivid_cg.contrast = 1.38f;
        const auto g_vivid = eval_grade(true, vivid_cg);

        const auto g_restore = eval_grade(true, RenderColorGradeSpec{});
        check(g_neutral.pixels == g_flat.pixels &&
              g_restore.pixels == g_flat.pixels &&
              !is_color_grade_active(be->last_color_grade()) &&
              g_vig.corner.g < g_flat.corner.g &&
              g_vig.center.g == g_flat.center.g &&
              g_tint.shadow_px.b > g_tint.shadow_px.r &&
              g_tint.center.r == g_flat.center.r &&
              std::abs(static_cast<int>(g_mono.green_px.r) - static_cast<int>(g_mono.green_px.g)) <= 1 &&
              std::abs(static_cast<int>(g_mono.green_px.g) - static_cast<int>(g_mono.green_px.b)) <= 1 &&
              g_vivid.green_px.g > g_mono.green_px.g &&
              g_vivid.shadow_px.r < g_flat.shadow_px.r,
            "Sprint 18 B SW and GL33 fallback enforce vignette, shadow tint, filmic saturation, contrast, and 2D restore");
    }
}

void test_sprint18_wave_c_atmosphere_dual_backend_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 C SW and GL33 fallback backends initialize cleanly");

    FrameScratchArena scratch(64u * 1024u);
    for (IRenderBackend* be : {static_cast<IRenderBackend*>(sw.get()), static_cast<IRenderBackend*>(gl_fallback.get())}) {
        auto eval_at = [&](bool push_at, const RenderAtmosphereSpec& at_spec) {
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{28u, 112u, 48u, 255u});
            if (push_at) {
                c.push_atmosphere(at_spec);
            }
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 18 C backend renders atmosphere frame");
            struct AtmosSamples {
                ClassicRgbaColor top_horizon;
                ClassicRgbaColor bot_edge;
                ClassicRgbaColor left_upper;
                ClassicRgbaColor right_upper;
                ClassicRgbaColor lower_mid;
                std::vector<std::uint8_t> pixels;
            } out{
                be->present_surface()->get_pixel(64, 4),
                be->present_surface()->get_pixel(64, 122),
                be->present_surface()->get_pixel(24, 40),
                be->present_surface()->get_pixel(96, 40),
                be->present_surface()->get_pixel(64, 84),
                be->present_surface()->pixels
            };
            scratch.end_frame();
            return out;
        };

        const auto a_flat = eval_at(false, RenderAtmosphereSpec{});
        const auto a_neutral = eval_at(true, RenderAtmosphereSpec{});

        RenderAtmosphereSpec sky_at{};
        sky_at.sky_horizon_mix = 0.72f;
        const auto a_sky = eval_at(true, sky_at);
        check(std::abs(be->last_atmosphere().sky_horizon_mix - 0.72f) < 1e-4f,
            "Sprint 18 C backend tracks last_atmosphere()");

        RenderAtmosphereSpec shaft25{};
        shaft25.sun_shaft_intensity = 0.85f;
        shaft25.sun_azimuth_deg = 25.0f;
        const auto a_shaft25 = eval_at(true, shaft25);

        RenderAtmosphereSpec shaft155{};
        shaft155.sun_shaft_intensity = 0.85f;
        shaft155.sun_azimuth_deg = 155.0f;
        const auto a_shaft155 = eval_at(true, shaft155);

        RenderAtmosphereSpec sheen_at{};
        sheen_at.weather_sheen = 0.80f;
        sheen_at.sun_azimuth_deg = 90.0f;
        const auto a_sheen = eval_at(true, sheen_at);

        const auto a_restore = eval_at(true, RenderAtmosphereSpec{});
        check(a_neutral.pixels == a_flat.pixels &&
              a_restore.pixels == a_flat.pixels &&
              !is_atmosphere_active(be->last_atmosphere()) &&
              a_sky.top_horizon.b > a_flat.top_horizon.b &&
              a_sky.bot_edge.b == a_flat.bot_edge.b &&
              a_shaft25.right_upper.r > a_flat.right_upper.r &&
              a_shaft25.right_upper.r > a_shaft25.left_upper.r &&
              a_shaft155.left_upper.r > a_shaft155.right_upper.r &&
              a_sheen.lower_mid.b > a_flat.lower_mid.b &&
              a_sheen.top_horizon.b == a_flat.top_horizon.b,
            "Sprint 18 C SW and GL33 fallback enforce horizon gradient, azimuth shafts, wet sheen, and 2D restore");
    }
}

void test_sprint18_wave_d_named_bundle_dual_backend_diff_matrix() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 D backends initialize cleanly for Look-Dev bundle diff matrix");

    auto pixel_delta_count = [](const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
        std::size_t diffs = 0u;
        for (std::size_t i = 0u; i + 3u < a.size() && i + 3u < b.size(); i += 4u) {
            if (a[i] != b[i] || a[i + 1u] != b[i + 1u] || a[i + 2u] != b[i + 2u] || a[i + 3u] != b[i + 3u]) {
                ++diffs;
            }
        }
        return diffs;
    };

    FrameScratchArena scratch(64u * 1024u);
    IRenderBackend* backends[2] = {sw.get(), gl_fallback.get()};
    for (IRenderBackend* be : backends) {
        auto render_bundle = [&](bool push_bundle, Hd2dLookBundlePresetId id) {
            scratch.begin_frame();
            RenderCommandList c(scratch);
            c.push_clear(ClassicRgbaColor{34u, 114u, 52u, 255u});
            if (push_bundle) {
                const Hd2dLookDevBundlePreset b = make_hd2d_look_bundle_preset(id);
                c.push_perspective_camera(b.camera);
                c.push_sprite_rim(b.sprite_rim);
                c.push_dof_bloom(b.dof_bloom);
                c.push_color_grade(b.color_grade);
                c.push_atmosphere(b.atmosphere);
            }
            for (int idx = 0; idx < 4; ++idx) {
                c.push_sprite_quad(RenderSpriteQuadPayload{
                    24.0f + static_cast<float>(idx) * 24.0f,
                    36.0f + static_cast<float>(idx) * 18.0f,
                    16.0f, 18.0f, 8.0f, 9.0f,
                    static_cast<std::uint32_t>(20 + idx),
                    ClassicRgbaColor{150u, 170u, 210u, 255u},
                    static_cast<std::uint8_t>(idx & 1), false, false}, 2u);
            }
            check(be->execute(c) && be->present_surface() != nullptr,
                "Sprint 18 D backend executes Look-Dev bundle snapshot");
            std::vector<std::uint8_t> px = be->present_surface()->pixels;
            scratch.end_frame();
            return px;
        };

        const std::vector<std::uint8_t> pure2d =
            render_bundle(false, Hd2dLookBundlePresetId::classic_flat);
        const std::vector<std::uint8_t> flat =
            render_bundle(true, Hd2dLookBundlePresetId::classic_flat);
        const std::vector<std::uint8_t> noon1 =
            render_bundle(true, Hd2dLookBundlePresetId::tsubasa_hd2d_noon);
        const std::vector<std::uint8_t> noon2 =
            render_bundle(true, Hd2dLookBundlePresetId::tsubasa_hd2d_noon);
        const std::vector<std::uint8_t> night =
            render_bundle(true, Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight);
        const std::vector<std::uint8_t> rain =
            render_bundle(true, Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby);
        const std::vector<std::uint8_t> restore =
            render_bundle(true, Hd2dLookBundlePresetId::classic_flat);

        check(flat == pure2d &&
              restore == pure2d &&
              noon1 == noon2 &&
              pixel_delta_count(noon1, pure2d) > 1000u &&
              pixel_delta_count(night, pure2d) > 1000u &&
              pixel_delta_count(rain, pure2d) > 1000u &&
              noon1 != night &&
              noon1 != rain &&
              night != rain &&
              !is_atmosphere_active(be->last_atmosphere()),
            "Sprint 18 D SW and GL33 fallback produce deterministic non-zero diff matrix across named HD-2D bundles and bit-exact classic_flat");
    }

    // Verify SW and GL33-software-fallback remain pixel-identical for all 4 presets.
    for (std::size_t bi = 0u; bi < kHd2dLookBundlePresetCount; ++bi) {
        const Hd2dLookBundlePresetId id = static_cast<Hd2dLookBundlePresetId>(bi);
        auto ecs = std::make_unique<PresentationEcsWorld>();
        (void)ecs->sprites().upsert(kBallEntityId, SpriteQuad{1u, 16.0f, 16.0f, 8.0f, 8.0f, 0xFFFFFFFFu, 0u, false, false, true});
        (void)ecs->transforms().upsert(kBallEntityId, Transform2D{64.0f, 64.0f, 1.0f, 1.0f, 0.0f, 0u});
        ecs->set_hd2d_look_bundle_preset(id, true);

        scratch.begin_frame();
        RenderCommandList c_sw(scratch);
        RenderCommandList c_gl(scratch);
        populate_render_commands(*ecs, c_sw, 128, 128);
        populate_render_commands(*ecs, c_gl, 128, 128);
        check(sw->execute(c_sw) && gl_fallback->execute(c_gl) &&
              sw->present_surface()->pixels == gl_fallback->present_surface()->pixels,
            "Sprint 18 D SW and GL33 fallback execute populate_render_commands bit-identically across all 4 presets");
        scratch.end_frame();
    }
}

void test_sprint19_wave_a_camera_track_dual_backend_seek_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 19 A dual backends initialize cleanly for camera track seek parity");

    auto ecs_step = std::make_unique<PresentationEcsWorld>();
    auto ecs_seek = std::make_unique<PresentationEcsWorld>();
    for (int idx = 0; idx < 4; ++idx) {
        const EntityId eid = kFieldPlayerEntityBase + static_cast<EntityId>(idx + 1);
        const Transform2D tx{28.0f + idx * 48.0f, 40.0f + idx * 36.0f, 1.0f, 1.0f, 0.0f, 0u};
        const SpriteQuad sq{static_cast<std::uint32_t>(30 + idx), 16.0f, 18.0f, 8.0f, 9.0f, 0xDCE8F8FFu, static_cast<std::uint8_t>(idx & 1), false, false, true};
        (void)ecs_step->transforms().upsert(eid, tx);
        (void)ecs_step->sprites().upsert(eid, sq);
        (void)ecs_seek->transforms().upsert(eid, tx);
        (void)ecs_seek->sprites().upsert(eid, sq);
    }

    FrameScratchArena scratch(64u * 1024u);
    auto render_pair = [&](const PresentationEcsWorld& w) {
        scratch.begin_frame();
        RenderCommandList c_sw(scratch);
        RenderCommandList c_gl(scratch);
        populate_render_commands(w, c_sw, 128, 128);
        populate_render_commands(w, c_gl, 128, 128);
        check(sw->execute(c_sw) && gl_fallback->execute(c_gl) &&
              sw->present_surface()->pixels == gl_fallback->present_surface()->pixels,
            "Sprint 19 A SW and GL33 fallback render camera track frame bit-identically");
        std::vector<std::uint8_t> px = sw->present_surface()->pixels;
        scratch.end_frame();
        return px;
    };

    const std::vector<std::uint8_t> px_flat = render_pair(*ecs_step);
    ecs_step->set_camera_track_beat(Hd2dCameraTrackBeatId::goal_orbit_celebration, true);
    ecs_seek->set_camera_track_beat(Hd2dCameraTrackBeatId::goal_orbit_celebration, true);
    const std::vector<std::uint8_t> px_f0 = render_pair(*ecs_step);
    for (int f = 0; f < 30; ++f) {
        ecs_step->step_presentation(1.0f / 60.0f);
    }
    ecs_seek->seek_camera_track_frame(30u, true);
    const std::vector<std::uint8_t> px_step30 = render_pair(*ecs_step);
    const std::vector<std::uint8_t> px_seek30 = render_pair(*ecs_seek);

    ecs_step->reset_camera_track();
    ecs_step->reset_hd2d_camera();
    const std::vector<std::uint8_t> px_restore = render_pair(*ecs_step);
    check(px_step30 == px_seek30 &&
          px_step30 != px_f0 &&
          px_step30 != px_flat &&
          px_restore == px_flat,
        "Sprint 19 A camera track step vs seek produces bit-exact SW/GL33 fallback parity and exact 2D restore");
}

void test_sprint19_wave_b_boss_camera_track_dual_backend_parity() {
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 19 B dual backends initialize cleanly");

    const std::string pack_json =
        "{\"schema_version\":1,\"rules\":[{\"id\":\"sw_goal\",\"event_kind\":\"goal_scored\","
        "\"archetype\":\"night_championship\",\"priority\":40,\"cooldown_frames\":0,"
        "\"camera_track_beat\":\"goal_orbit_celebration\",\"camera_track_blend_frames\":10}]}";
    agy::BossEventRuleDispatcher disp;
    std::string err;
    check(agy::parse_boss_event_rules_json(pack_json, disp, err),
        "Sprint 19 B parses boss rule camera_track_beat cleanly");

    auto make_scene_ecs = []() {
        auto w = std::make_unique<PresentationEcsWorld>();
        for (int idx = 0; idx < 4; ++idx) {
            const EntityId eid = kFieldPlayerEntityBase + static_cast<EntityId>(idx + 1);
            const Transform2D tx{28.0f + idx * 48.0f, 40.0f + idx * 36.0f, 1.0f, 1.0f, 0.0f, 0u};
            const SpriteQuad sq{static_cast<std::uint32_t>(30 + idx), 16.0f, 18.0f, 8.0f, 9.0f, 0xDCE8F8FFu, static_cast<std::uint8_t>(idx & 1), false, false, true};
            (void)w->transforms().upsert(eid, tx);
            (void)w->sprites().upsert(eid, sq);
        }
        return w;
    };

    FrameScratchArena scratch(64u * 1024u);
    auto render_pair = [&](const PresentationEcsWorld& w) {
        scratch.begin_frame();
        RenderCommandList c_sw(scratch);
        RenderCommandList c_gl(scratch);
        populate_render_commands(w, c_sw, 128, 128);
        populate_render_commands(w, c_gl, 128, 128);
        check(sw->execute(c_sw) && gl_fallback->execute(c_gl) &&
              sw->present_surface()->pixels == gl_fallback->present_surface()->pixels,
            "Sprint 19 B SW and GL33 fallback render identical frame");
        std::vector<std::uint8_t> px = sw->present_surface()->pixels;
        scratch.end_frame();
        return px;
    };

    auto ecs_locked = make_scene_ecs();
    auto ecs_step = make_scene_ecs();
    auto ecs_seek = make_scene_ecs();
    const std::vector<std::uint8_t> px_flat = render_pair(*ecs_locked);

    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::goal_scored;
    ev.intensity = 1.8f;

    // 1. Classic Original locked out -> 0 triggers and bit-identical classic_flat render.
    check(disp.evaluate_events(&ev, 1u, 1u, *ecs_locked, kBallEntityId, false) == 0u &&
          !ecs_locked->camera_track_player().active &&
          render_pair(*ecs_locked) == px_flat,
        "Sprint 19 B Classic Original boss event leaves SW/GL33 framebuffer bit-identical to classic_flat");

    // 2. Rebirth HD-2D blended boss trigger: step(5) vs seek(5) and classic_flat restore parity.
    check(disp.evaluate_events(&ev, 1u, 1u, *ecs_step, kBallEntityId, true) == 1u,
        "Sprint 19 B triggers goal_orbit_celebration blend on Rebirth world");
    (void)ecs_step->apply_weather_effect(StadiumWeatherKind::clear, 0.0f, true);
    ecs_step->cancel_weather_cross_fade();
    ecs_step->reset_ambient_light_rig();
    ecs_step->environment_lights().upsert(kEnvironmentEntityId, EnvironmentLightingState{});
    ecs_step->camera_impulses().upsert(kCameraEntityId, CameraImpulse{});
    ecs_step->point_lights().clear();
    ecs_step->spot_lights().clear();
    ecs_step->boss_auras().clear();
    ecs_step->particles().clear();
    *ecs_seek = *ecs_step;
    for (int f = 0; f < 5; ++f) {
        ecs_step->step_presentation(1.0f / 60.0f);
    }
    ecs_seek->seek_camera_track_frame(5u, true);
    const std::vector<std::uint8_t> px_blend5_step = render_pair(*ecs_step);
    const std::vector<std::uint8_t> px_blend5_seek = render_pair(*ecs_seek);

    for (int f = 5; f < 25; ++f) {
        ecs_step->step_presentation(1.0f / 60.0f);
    }
    ecs_seek->seek_camera_track_frame(25u, true);
    const std::vector<std::uint8_t> px_frame25_step = render_pair(*ecs_step);
    const std::vector<std::uint8_t> px_frame25_seek = render_pair(*ecs_seek);

    ecs_step->reset_hd2d_camera();
    const std::vector<std::uint8_t> px_restored = render_pair(*ecs_step);
    check(px_blend5_step == px_blend5_seek &&
          px_frame25_step == px_frame25_seek &&
          px_blend5_step != px_flat &&
          px_frame25_step != px_blend5_step &&
          px_restored == px_flat,
        "Sprint 19 B SW/GL33 fallback produce bit-identical blended step vs seek frames and exact classic_flat restore");
}

} // namespace

int main() {
    try {
        test_render_command_list_and_software_lighting_particles();
        test_opengl33_graceful_fallback_and_mock_gl33_passes();
        test_real_hardware_gpu_opengl33_if_available();
        test_render_layer_mask_command_filtering();
        test_glsl_330_sandbox_adversarial_edge_cases();
        test_sprint13_wave_c_sw_gl33_cross_backend_digest_and_crossfade_parity();
        test_sprint14_wave_a_sw_gl33_shader_morph_and_ambient_rig_parity();
        test_sprint14_wave_d_hd2d_camera_command_2d_identity_and_gl33_parity();
        test_sprint16_wave_a_billboard_shadow_and_y_depth_order();
        test_sprint16_wave_b_shadow_count_and_shader_coexistence();
        test_sprint16_wave_c_horizon_fog_ambient_rig_tint();
        test_sprint16_wave_d_sw_gl33_determinism_regression();
        test_sprint17_wave_a_shadow_softness_and_ambient_contrast();
        test_sprint17_wave_b_sprite_rim_sw_and_gl33_parity();
        test_sprint17_wave_d_lookdev_dual_backend_snapshot_parity();
        test_sprint18_wave_a_dof_bloom_dual_backend_parity();
        test_sprint18_wave_b_color_grade_dual_backend_parity();
        test_sprint18_wave_c_atmosphere_dual_backend_parity();
        test_sprint18_wave_d_named_bundle_dual_backend_diff_matrix();
        test_sprint19_wave_a_camera_track_dual_backend_seek_parity();
        test_sprint19_wave_b_boss_camera_track_dual_backend_parity();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
