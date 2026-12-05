#include "captain/render_backend.hpp"

#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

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

    // Verify CRT shader preset applies cleanly.
    check(sw.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines)),
        "crt_scanlines preset accepted");
    check(sw.execute(cmds), "software backend executes CRT post-process");
    check(sw.present_surface() != nullptr, "post-processed present surface valid");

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

    // 3. Compile failure during preset switch falls back gracefully to Software.
    mock_state.fail_next_compile = true;
    check(hw_gl.set_shader_preset(builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille)),
        "shader compile failure falls back cleanly instead of failing");
    check(hw_gl.is_using_software_fallback(), "GL compile failure activates software fallback");
    check(hw_gl.execute(cmds), "post-fallback render succeeds");

    g_mock_gl = nullptr;
    scratch.end_frame();
}

} // namespace

int main() {
    test_render_command_list_and_software_lighting_particles();
    test_opengl33_graceful_fallback_and_mock_gl33_passes();
    return g_checks > 0u ? 0 : 1;
}
