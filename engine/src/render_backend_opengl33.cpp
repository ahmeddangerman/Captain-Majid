#include "captain/render_backend.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace captain {
namespace {

constexpr unsigned int kGlVersionEnum = 0x1F02u;
constexpr unsigned int kGlVertexShader = 0x8B31u;
constexpr unsigned int kGlFragmentShader = 0x8B30u;
constexpr unsigned int kGlCompileStatus = 0x8B81u;
constexpr unsigned int kGlLinkStatus = 0x8B82u;
constexpr unsigned int kGlArrayBuffer = 0x8892u;
constexpr unsigned int kGlStaticDraw = 0x88E4u;
constexpr unsigned int kGlTexture2D = 0x0DE1u;
constexpr unsigned int kGlTextureMinFilter = 0x2801u;
constexpr unsigned int kGlTextureMagFilter = 0x2800u;
constexpr unsigned int kGlNearest = 0x2600u;
constexpr unsigned int kGlRgba = 0x1908u;
constexpr unsigned int kGlUnsignedByte = 0x1401u;
constexpr unsigned int kGlBlend = 0x0BE2u;
constexpr unsigned int kGlSrcAlpha = 0x0302u;
constexpr unsigned int kGlOne = 0x0001u;
constexpr unsigned int kGlTriangles = 0x0004u;
constexpr unsigned int kGlPoints = 0x0000u;
constexpr unsigned int kGlColorBufferBit = 0x00004000u;

bool parse_gl_major_minor(const char* version_str, int& major, int& minor) noexcept {
    if (version_str == nullptr) {
        return false;
    }
    int mj = 0;
    int mn = 0;
    int idx = 0;
    while (version_str[idx] >= '0' && version_str[idx] <= '9') {
        mj = mj * 10 + (version_str[idx] - '0');
        ++idx;
    }
    if (version_str[idx] != '.') {
        return false;
    }
    ++idx;
    if (version_str[idx] < '0' || version_str[idx] > '9') {
        return false;
    }
    while (version_str[idx] >= '0' && version_str[idx] <= '9') {
        mn = mn * 10 + (version_str[idx] - '0');
        ++idx;
    }
    major = mj;
    minor = mn;
    return true;
}

} // namespace

bool Gl33FunctionTable::is_complete() const noexcept {
    return glGetString != nullptr &&
           glCreateShader != nullptr &&
           glShaderSource != nullptr &&
           glCompileShader != nullptr &&
           glGetShaderiv != nullptr &&
           glDeleteShader != nullptr &&
           glCreateProgram != nullptr &&
           glAttachShader != nullptr &&
           glLinkProgram != nullptr &&
           glGetProgramiv != nullptr &&
           glUseProgram != nullptr &&
           glDeleteProgram != nullptr &&
           glGetUniformLocation != nullptr &&
           glUniform1i != nullptr &&
           glUniform1f != nullptr &&
           glUniform2f != nullptr &&
           glUniform3f != nullptr &&
           glUniform4f != nullptr &&
           glGenVertexArrays != nullptr &&
           glBindVertexArray != nullptr &&
           glDeleteVertexArrays != nullptr &&
           glGenBuffers != nullptr &&
           glBindBuffer != nullptr &&
           glBufferData != nullptr &&
           glDeleteBuffers != nullptr &&
           glGenTextures != nullptr &&
           glBindTexture != nullptr &&
           glTexParameteri != nullptr &&
           glTexImage2D != nullptr &&
           glTexSubImage2D != nullptr &&
           glDeleteTextures != nullptr &&
           glEnable != nullptr &&
           glDisable != nullptr &&
           glBlendFunc != nullptr &&
           glViewport != nullptr &&
           glClearColor != nullptr &&
           glClear != nullptr &&
           glDrawArrays != nullptr;
}

std::string emit_glsl_330_lighting_vertex_shader() {
    return
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "layout(location = 1) in vec2 aTexCoord;\n"
        "out vec2 vTexCoord;\n"
        "void main() {\n"
        "    vTexCoord = aTexCoord;\n"
        "    gl_Position = vec4(aPosition, 0.0, 1.0);\n"
        "}\n";
}

std::string emit_glsl_330_lighting_fragment_shader() {
    return
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uSceneTex;\n"
        "uniform vec2 uCanvasSize;\n"
        "uniform vec4 uAmbient;\n"
        "uniform vec4 uFlash;\n"
        "uniform float uVignetteBoost;\n"
        "uniform float uDesaturate;\n"
        "uniform int uLightCount;\n"
        "uniform vec4 uLightPosRadius[16];\n"
        "uniform vec4 uLightColorIntensity[16];\n"
        "void main() {\n"
        "    vec4 base = texture(uSceneTex, vTexCoord);\n"
        "    vec2 pixelPos = vTexCoord * uCanvasSize;\n"
        "    vec3 lightAccum = uAmbient.rgb * uAmbient.a;\n"
        "    for (int i = 0; i < uLightCount && i < 16; ++i) {\n"
        "        vec2 delta = pixelPos - uLightPosRadius[i].xy;\n"
        "        float radius = max(uLightPosRadius[i].z, 0.001);\n"
        "        float dist = length(delta);\n"
        "        if (dist < radius) {\n"
        "            float falloff = 1.0 - (dist / radius);\n"
        "            lightAccum += uLightColorIntensity[i].rgb * (falloff * falloff * uLightColorIntensity[i].a);\n"
        "        }\n"
        "    }\n"
        "    vec3 col = base.rgb * lightAccum;\n"
        "    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n"
        "    col = mix(col, vec3(luma), clamp(uDesaturate, 0.0, 1.0));\n"
        "    vec2 d = vTexCoord - vec2(0.5);\n"
        "    col *= clamp(1.0 - uVignetteBoost * 1.4 * dot(d, d), 0.0, 1.0);\n"
        "    col = mix(col, uFlash.rgb, clamp(uFlash.a, 0.0, 1.0));\n"
        "    FragColor = vec4(clamp(col, 0.0, 1.0), base.a);\n"
        "}\n";
}

std::string emit_glsl_330_particle_vertex_shader() {
    return
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "uniform vec2 uCanvasSize;\n"
        "uniform float uPointSize;\n"
        "void main() {\n"
        "    vec2 ndc = (aPosition / max(uCanvasSize, vec2(1.0))) * 2.0 - 1.0;\n"
        "    ndc.y = -ndc.y;\n"
        "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
        "    gl_PointSize = max(1.0, uPointSize);\n"
        "}\n";
}

std::string emit_glsl_330_particle_fragment_shader() {
    return
        "#version 330 core\n"
        "out vec4 FragColor;\n"
        "uniform vec4 uParticleColor;\n"
        "void main() {\n"
        "    FragColor = uParticleColor;\n"
        "}\n";
}

bool probe_current_gl33_table(Gl33FunctionTable& out_table, std::string& out_diagnostic) {
#ifdef _WIN32
    HMODULE opengl_dll = GetModuleHandleA("opengl32.dll");
    if (opengl_dll == nullptr) {
        opengl_dll = LoadLibraryA("opengl32.dll");
    }
    if (opengl_dll == nullptr) {
        out_diagnostic = "opengl32.dll unavailable; falling back to software renderer";
        return false;
    }

    using WglGetCurrentContextFn = void* (WINAPI*)(void);
    using WglGetProcAddressFn = void* (WINAPI*)(const char*);
    auto wgl_get_ctx = reinterpret_cast<WglGetCurrentContextFn>(
        reinterpret_cast<void*>(GetProcAddress(opengl_dll, "wglGetCurrentContext")));
    auto wgl_get_proc = reinterpret_cast<WglGetProcAddressFn>(
        reinterpret_cast<void*>(GetProcAddress(opengl_dll, "wglGetProcAddress")));

    if (wgl_get_ctx == nullptr || wgl_get_proc == nullptr || wgl_get_ctx() == nullptr) {
        out_diagnostic = "No active OpenGL 3.3 Core context; falling back to software renderer";
        return false;
    }

    auto resolve_proc = [&](const char* name) -> void* {
        void* fn = wgl_get_proc(name);
        if (fn == nullptr) {
            fn = reinterpret_cast<void*>(GetProcAddress(opengl_dll, name));
        }
        return fn;
    };

    Gl33FunctionTable tbl{};
    tbl.glGetString = reinterpret_cast<decltype(tbl.glGetString)>(resolve_proc("glGetString"));
    tbl.glCreateShader = reinterpret_cast<decltype(tbl.glCreateShader)>(resolve_proc("glCreateShader"));
    tbl.glShaderSource = reinterpret_cast<decltype(tbl.glShaderSource)>(resolve_proc("glShaderSource"));
    tbl.glCompileShader = reinterpret_cast<decltype(tbl.glCompileShader)>(resolve_proc("glCompileShader"));
    tbl.glGetShaderiv = reinterpret_cast<decltype(tbl.glGetShaderiv)>(resolve_proc("glGetShaderiv"));
    tbl.glDeleteShader = reinterpret_cast<decltype(tbl.glDeleteShader)>(resolve_proc("glDeleteShader"));
    tbl.glCreateProgram = reinterpret_cast<decltype(tbl.glCreateProgram)>(resolve_proc("glCreateProgram"));
    tbl.glAttachShader = reinterpret_cast<decltype(tbl.glAttachShader)>(resolve_proc("glAttachShader"));
    tbl.glLinkProgram = reinterpret_cast<decltype(tbl.glLinkProgram)>(resolve_proc("glLinkProgram"));
    tbl.glGetProgramiv = reinterpret_cast<decltype(tbl.glGetProgramiv)>(resolve_proc("glGetProgramiv"));
    tbl.glUseProgram = reinterpret_cast<decltype(tbl.glUseProgram)>(resolve_proc("glUseProgram"));
    tbl.glDeleteProgram = reinterpret_cast<decltype(tbl.glDeleteProgram)>(resolve_proc("glDeleteProgram"));
    tbl.glGetUniformLocation = reinterpret_cast<decltype(tbl.glGetUniformLocation)>(resolve_proc("glGetUniformLocation"));
    tbl.glUniform1i = reinterpret_cast<decltype(tbl.glUniform1i)>(resolve_proc("glUniform1i"));
    tbl.glUniform1f = reinterpret_cast<decltype(tbl.glUniform1f)>(resolve_proc("glUniform1f"));
    tbl.glUniform2f = reinterpret_cast<decltype(tbl.glUniform2f)>(resolve_proc("glUniform2f"));
    tbl.glUniform3f = reinterpret_cast<decltype(tbl.glUniform3f)>(resolve_proc("glUniform3f"));
    tbl.glUniform4f = reinterpret_cast<decltype(tbl.glUniform4f)>(resolve_proc("glUniform4f"));
    tbl.glGenVertexArrays = reinterpret_cast<decltype(tbl.glGenVertexArrays)>(resolve_proc("glGenVertexArrays"));
    tbl.glBindVertexArray = reinterpret_cast<decltype(tbl.glBindVertexArray)>(resolve_proc("glBindVertexArray"));
    tbl.glDeleteVertexArrays = reinterpret_cast<decltype(tbl.glDeleteVertexArrays)>(resolve_proc("glDeleteVertexArrays"));
    tbl.glGenBuffers = reinterpret_cast<decltype(tbl.glGenBuffers)>(resolve_proc("glGenBuffers"));
    tbl.glBindBuffer = reinterpret_cast<decltype(tbl.glBindBuffer)>(resolve_proc("glBindBuffer"));
    tbl.glBufferData = reinterpret_cast<decltype(tbl.glBufferData)>(resolve_proc("glBufferData"));
    tbl.glDeleteBuffers = reinterpret_cast<decltype(tbl.glDeleteBuffers)>(resolve_proc("glDeleteBuffers"));
    tbl.glGenTextures = reinterpret_cast<decltype(tbl.glGenTextures)>(resolve_proc("glGenTextures"));
    tbl.glBindTexture = reinterpret_cast<decltype(tbl.glBindTexture)>(resolve_proc("glBindTexture"));
    tbl.glTexParameteri = reinterpret_cast<decltype(tbl.glTexParameteri)>(resolve_proc("glTexParameteri"));
    tbl.glTexImage2D = reinterpret_cast<decltype(tbl.glTexImage2D)>(resolve_proc("glTexImage2D"));
    tbl.glTexSubImage2D = reinterpret_cast<decltype(tbl.glTexSubImage2D)>(resolve_proc("glTexSubImage2D"));
    tbl.glDeleteTextures = reinterpret_cast<decltype(tbl.glDeleteTextures)>(resolve_proc("glDeleteTextures"));
    tbl.glEnable = reinterpret_cast<decltype(tbl.glEnable)>(resolve_proc("glEnable"));
    tbl.glDisable = reinterpret_cast<decltype(tbl.glDisable)>(resolve_proc("glDisable"));
    tbl.glBlendFunc = reinterpret_cast<decltype(tbl.glBlendFunc)>(resolve_proc("glBlendFunc"));
    tbl.glViewport = reinterpret_cast<decltype(tbl.glViewport)>(resolve_proc("glViewport"));
    tbl.glClearColor = reinterpret_cast<decltype(tbl.glClearColor)>(resolve_proc("glClearColor"));
    tbl.glClear = reinterpret_cast<decltype(tbl.glClear)>(resolve_proc("glClear"));
    tbl.glDrawArrays = reinterpret_cast<decltype(tbl.glDrawArrays)>(resolve_proc("glDrawArrays"));

    if (!tbl.is_complete()) {
        out_diagnostic = "Incomplete OpenGL 3.3 entry points; falling back to software renderer";
        return false;
    }
    const char* ver = reinterpret_cast<const char*>(tbl.glGetString(kGlVersionEnum));
    int major = 0;
    int minor = 0;
    if (!parse_gl_major_minor(ver, major, minor) || major < 3 || (major == 3 && minor < 3)) {
        out_diagnostic = "OpenGL version < 3.3 Core; falling back to software renderer";
        return false;
    }
    out_table = tbl;
    out_diagnostic = std::string("OpenGL ") + (ver != nullptr ? ver : "3.3") + " Core active";
    return true;
#else
    out_table = Gl33FunctionTable{};
    out_diagnostic = "No active OpenGL 3.3 Core context provided; falling back to software renderer";
    return false;
#endif
}

// ---------------------------------------------------------------------------
// OpenGl33RenderBackend
// ---------------------------------------------------------------------------

OpenGl33RenderBackend::OpenGl33RenderBackend() {
    if (probe_current_gl33_table(gl_, diagnostic_)) {
        gl_context_available_ = true;
        fallback_active_ = false;
    } else {
        gl_context_available_ = false;
        fallback_active_ = true;
    }
}

OpenGl33RenderBackend::OpenGl33RenderBackend(const Gl33FunctionTable& custom_table)
    : gl_(custom_table), has_custom_table_(true) {
    if (!gl_.is_complete()) {
        activate_software_fallback("Incomplete custom OpenGL 3.3 function table");
        return;
    }
    const char* ver = reinterpret_cast<const char*>(gl_.glGetString(kGlVersionEnum));
    int major = 0;
    int minor = 0;
    if (!parse_gl_major_minor(ver, major, minor) || major < 3 || (major == 3 && minor < 3)) {
        activate_software_fallback("OpenGL version below 3.3 Core");
        return;
    }
    gl_context_available_ = true;
    fallback_active_ = false;
    diagnostic_ = std::string("OpenGL ") + (ver != nullptr ? ver : "3.3") + " Core active";
}

OpenGl33RenderBackend::~OpenGl33RenderBackend() {
    release_gl_resources();
}

void OpenGl33RenderBackend::activate_software_fallback(std::string reason) {
    release_gl_resources();
    gl_context_available_ = false;
    fallback_active_ = true;
    diagnostic_ = std::move(reason);
}

void OpenGl33RenderBackend::release_gl_resources() noexcept {
    if (!gl_.is_complete()) {
        lighting_program_ = 0u;
        particle_program_ = 0u;
        postprocess_program_ = 0u;
        quad_vao_ = 0u;
        quad_vbo_ = 0u;
        scene_texture_ = 0u;
        return;
    }
    if (lighting_program_ != 0u) {
        gl_.glDeleteProgram(lighting_program_);
        lighting_program_ = 0u;
    }
    if (particle_program_ != 0u) {
        gl_.glDeleteProgram(particle_program_);
        particle_program_ = 0u;
    }
    if (postprocess_program_ != 0u) {
        gl_.glDeleteProgram(postprocess_program_);
        postprocess_program_ = 0u;
    }
    if (quad_vbo_ != 0u) {
        gl_.glDeleteBuffers(1, &quad_vbo_);
        quad_vbo_ = 0u;
    }
    if (quad_vao_ != 0u) {
        gl_.glDeleteVertexArrays(1, &quad_vao_);
        quad_vao_ = 0u;
    }
    if (scene_texture_ != 0u) {
        gl_.glDeleteTextures(1, &scene_texture_);
        scene_texture_ = 0u;
    }
}

bool OpenGl33RenderBackend::compile_program(
    const std::string& vs_src,
    const std::string& fs_src,
    unsigned int& out_program) {
    if (!gl_.is_complete()) {
        return false;
    }
    const unsigned int vs = gl_.glCreateShader(kGlVertexShader);
    const unsigned int fs = gl_.glCreateShader(kGlFragmentShader);
    if (vs == 0u || fs == 0u) {
        if (vs != 0u) {
            gl_.glDeleteShader(vs);
        }
        if (fs != 0u) {
            gl_.glDeleteShader(fs);
        }
        return false;
    }

    const char* vs_ptr = vs_src.c_str();
    const char* fs_ptr = fs_src.c_str();
    gl_.glShaderSource(vs, 1, &vs_ptr, nullptr);
    gl_.glCompileShader(vs);
    int vs_ok = 0;
    gl_.glGetShaderiv(vs, kGlCompileStatus, &vs_ok);

    gl_.glShaderSource(fs, 1, &fs_ptr, nullptr);
    gl_.glCompileShader(fs);
    int fs_ok = 0;
    gl_.glGetShaderiv(fs, kGlCompileStatus, &fs_ok);

    if (vs_ok == 0 || fs_ok == 0) {
        gl_.glDeleteShader(vs);
        gl_.glDeleteShader(fs);
        return false;
    }

    const unsigned int prog = gl_.glCreateProgram();
    if (prog == 0u) {
        gl_.glDeleteShader(vs);
        gl_.glDeleteShader(fs);
        return false;
    }
    gl_.glAttachShader(prog, vs);
    gl_.glAttachShader(prog, fs);
    gl_.glLinkProgram(prog);
    int link_ok = 0;
    gl_.glGetProgramiv(prog, kGlLinkStatus, &link_ok);
    gl_.glDeleteShader(vs);
    gl_.glDeleteShader(fs);

    if (link_ok == 0) {
        gl_.glDeleteProgram(prog);
        return false;
    }
    ++compiled_shader_count_;
    out_program = prog;
    return true;
}

bool OpenGl33RenderBackend::compile_all_pipelines() {
    unsigned int new_lighting = 0u;
    unsigned int new_particle = 0u;
    unsigned int new_post = 0u;

    if (!compile_program(
            emit_glsl_330_lighting_vertex_shader(),
            emit_glsl_330_lighting_fragment_shader(),
            new_lighting)) {
        return false;
    }
    if (!compile_program(
            emit_glsl_330_particle_vertex_shader(),
            emit_glsl_330_particle_fragment_shader(),
            new_particle)) {
        gl_.glDeleteProgram(new_lighting);
        return false;
    }
    if (!compile_program(
            emit_glsl_330_vertex_shader(),
            emit_glsl_330_fragment_shader(shader_preset_),
            new_post)) {
        gl_.glDeleteProgram(new_lighting);
        gl_.glDeleteProgram(new_particle);
        return false;
    }

    if (lighting_program_ != 0u) {
        gl_.glDeleteProgram(lighting_program_);
    }
    if (particle_program_ != 0u) {
        gl_.glDeleteProgram(particle_program_);
    }
    if (postprocess_program_ != 0u) {
        gl_.glDeleteProgram(postprocess_program_);
    }

    lighting_program_ = new_lighting;
    particle_program_ = new_particle;
    postprocess_program_ = new_post;
    return true;
}

RenderBackendKind OpenGl33RenderBackend::kind() const noexcept {
    return fallback_active_ ? RenderBackendKind::software_reference : RenderBackendKind::opengl_33_core;
}

RenderBackendCapabilities OpenGl33RenderBackend::capabilities() const {
    return RenderBackendCapabilities{
        kind(),
        !fallback_active_,
        gl_context_available_,
        fallback_active_,
        diagnostic_
    };
}

bool OpenGl33RenderBackend::initialize(int width, int height, ClassicPixelFormat format) {
    if (!software_backend_.initialize(width, height, format)) {
        return false;
    }
    width_ = width;
    height_ = height;
    format_ = format;

    if (fallback_active_) {
        return true;
    }

    if (!compile_all_pipelines()) {
        activate_software_fallback("GLSL 330 shader compilation failed; falling back to software");
        return true;
    }

    if (quad_vao_ == 0u) {
        gl_.glGenVertexArrays(1, &quad_vao_);
        gl_.glGenBuffers(1, &quad_vbo_);
        gl_.glGenTextures(1, &scene_texture_);
    }

    static constexpr float kFullscreenQuad[24] = {
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f, 0.0f
    };
    gl_.glBindVertexArray(quad_vao_);
    gl_.glBindBuffer(kGlArrayBuffer, quad_vbo_);
    gl_.glBufferData(kGlArrayBuffer, sizeof(kFullscreenQuad), kFullscreenQuad, kGlStaticDraw);
    gl_.glBindTexture(kGlTexture2D, scene_texture_);
    gl_.glTexParameteri(kGlTexture2D, kGlTextureMinFilter, static_cast<int>(kGlNearest));
    gl_.glTexParameteri(kGlTexture2D, kGlTextureMagFilter, static_cast<int>(kGlNearest));
    gl_.glTexImage2D(kGlTexture2D, 0, static_cast<int>(kGlRgba), width_, height_, 0, kGlRgba, kGlUnsignedByte, nullptr);
    gl_.glViewport(0, 0, width_, height_);
    return true;
}

bool OpenGl33RenderBackend::resize(int width, int height) {
    return initialize(width, height, format_);
}

bool OpenGl33RenderBackend::set_shader_preset(const ClassicShaderPreset& preset) {
    if (!software_backend_.set_shader_preset(preset)) {
        return false;
    }
    shader_preset_ = preset;
    if (fallback_active_) {
        return true;
    }
    unsigned int new_post = 0u;
    if (!compile_program(
            emit_glsl_330_vertex_shader(),
            emit_glsl_330_fragment_shader(shader_preset_),
            new_post)) {
        activate_software_fallback("GLSL 330 preset shader compilation failed; falling back to software");
        return true;
    }
    if (postprocess_program_ != 0u) {
        gl_.glDeleteProgram(postprocess_program_);
    }
    postprocess_program_ = new_post;
    return true;
}

bool OpenGl33RenderBackend::execute(const RenderCommandList& commands) {
    if (!software_backend_.execute(commands)) {
        return false;
    }
    if (fallback_active_) {
        return true;
    }

    EnvironmentLightingState env{};
    std::vector<RenderPointLightPayload> lights;
    std::vector<RenderParticlePayload> particles;
    commands.for_each([&](const RenderCommand& cmd) {
        if (cmd.type == RenderCommandType::set_environment_lighting) {
            env = cmd.lighting;
        } else if (cmd.type == RenderCommandType::add_point_light && lights.size() < kMaxGpuPointLights) {
            lights.push_back(cmd.point_light);
        } else if (cmd.type == RenderCommandType::draw_particle) {
            particles.push_back(cmd.particle);
        }
    });

    const std::vector<std::uint8_t> rgba_upload = software_backend_.raw_surface().to_rgba_bytes(false);
    gl_.glViewport(0, 0, width_, height_);
    gl_.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    gl_.glClear(kGlColorBufferBit);

    gl_.glBindTexture(kGlTexture2D, scene_texture_);
    gl_.glTexSubImage2D(kGlTexture2D, 0, 0, 0, width_, height_, kGlRgba, kGlUnsignedByte, rgba_upload.data());
    gl_.glBindVertexArray(quad_vao_);

    // Pass 1: 2D ambient & multi-point-light shader pass.
    gl_.glDisable(kGlBlend);
    gl_.glUseProgram(lighting_program_);
    gl_.glUniform1i(gl_.glGetUniformLocation(lighting_program_, "uSceneTex"), 0);
    gl_.glUniform2f(gl_.glGetUniformLocation(lighting_program_, "uCanvasSize"),
        static_cast<float>(width_), static_cast<float>(height_));
    gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, "uAmbient"),
        env.ambient_r, env.ambient_g, env.ambient_b, env.ambient_intensity);
    gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, "uFlash"),
        env.flash_r, env.flash_g, env.flash_b, env.flash_alpha);
    gl_.glUniform1f(gl_.glGetUniformLocation(lighting_program_, "uVignetteBoost"), env.vignette_boost);
    gl_.glUniform1f(gl_.glGetUniformLocation(lighting_program_, "uDesaturate"), env.desaturate);
    gl_.glUniform1i(gl_.glGetUniformLocation(lighting_program_, "uLightCount"), static_cast<int>(lights.size()));
    for (std::size_t i = 0u; i < lights.size(); ++i) {
        char pos_name[32];
        char col_name[32];
        std::snprintf(pos_name, sizeof(pos_name), "uLightPosRadius[%u]", static_cast<unsigned>(i));
        std::snprintf(col_name, sizeof(col_name), "uLightColorIntensity[%u]", static_cast<unsigned>(i));
        gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, pos_name),
            lights[i].x, lights[i].y, lights[i].radius, 0.0f);
        gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, col_name),
            lights[i].r, lights[i].g, lights[i].b, lights[i].intensity);
    }
    gl_.glDrawArrays(kGlTriangles, 0, 6);
    ++lighting_pass_count_;

    // Pass 2: Additive particle pass.
    if (!particles.empty()) {
        gl_.glEnable(kGlBlend);
        gl_.glUseProgram(particle_program_);
        gl_.glUniform2f(gl_.glGetUniformLocation(particle_program_, "uCanvasSize"),
            static_cast<float>(width_), static_cast<float>(height_));
        for (const RenderParticlePayload& pt : particles) {
            if (pt.additive) {
                gl_.glBlendFunc(kGlSrcAlpha, kGlOne);
            } else {
                gl_.glBlendFunc(kGlSrcAlpha, 0x0303u);
            }
            gl_.glUniform1f(gl_.glGetUniformLocation(particle_program_, "uPointSize"), pt.size_px);
            gl_.glUniform4f(gl_.glGetUniformLocation(particle_program_, "uParticleColor"),
                static_cast<float>(pt.color.r) / 255.0f,
                static_cast<float>(pt.color.g) / 255.0f,
                static_cast<float>(pt.color.b) / 255.0f,
                static_cast<float>(pt.color.a) / 255.0f);
            gl_.glDrawArrays(kGlPoints, 0, 1);
        }
        gl_.glDisable(kGlBlend);
        ++particle_pass_count_;
    }

    // Pass 3: ClassicShaderPreset GLSL 330 post-processing pass.
    gl_.glUseProgram(postprocess_program_);
    gl_.glUniform1i(gl_.glGetUniformLocation(postprocess_program_, "uTexture"), 0);
    gl_.glUniform2f(gl_.glGetUniformLocation(postprocess_program_, "uSourceSize"),
        static_cast<float>(width_), static_cast<float>(height_));
    gl_.glUniform2f(gl_.glGetUniformLocation(postprocess_program_, "uOutputSize"),
        static_cast<float>(width_), static_cast<float>(height_));
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uScanlineStrength"),
        shader_preset_.scanline_strength);
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uMaskStrength"),
        shader_preset_.mask_strength);
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uCurvature"),
        shader_preset_.curvature);
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uBloomStrength"),
        shader_preset_.bloom_strength);
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uGamma"),
        shader_preset_.gamma);
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uSaturation"),
        shader_preset_.saturation);
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uWarmth"),
        shader_preset_.warmth);
    gl_.glUniform1f(gl_.glGetUniformLocation(postprocess_program_, "uVignetteStrength"),
        shader_preset_.vignette_strength);
    gl_.glDrawArrays(kGlTriangles, 0, 6);
    ++postprocess_pass_count_;

    return true;
}

const ClassicRgbaSurface* OpenGl33RenderBackend::present_surface() const noexcept {
    return software_backend_.present_surface();
}

std::unique_ptr<IRenderBackend> create_render_backend(RenderBackendKind preferred_kind) {
    if (preferred_kind == RenderBackendKind::opengl_33_core) {
        return std::make_unique<OpenGl33RenderBackend>();
    }
    return std::make_unique<SoftwareRenderBackend>();
}

} // namespace captain
