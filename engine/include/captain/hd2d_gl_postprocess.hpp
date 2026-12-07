#pragma once

#include "captain/hd2d_cube_lut.hpp"
#include "captain/hd2d_toybox_session.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#ifdef _WIN32
#define CAPTAIN_HD2D_GL_APIENTRY __stdcall
#else
#define CAPTAIN_HD2D_GL_APIENTRY
#endif

namespace captain {

inline constexpr std::uint32_t kHd2dGlMaxWidth = 4096u;
inline constexpr std::uint32_t kHd2dGlMaxHeight = 4096u;
inline constexpr std::size_t kHd2dGlMaxShaderBytes = 64u * 1024u;

// Minimal OpenGL 3.3 Core + 3D texture dispatch table (zero external GLAD/GLEW dependency).
struct Hd2dGl33Dispatch {
    using GLenum = unsigned int;
    using GLuint = unsigned int;
    using GLint = int;
    using GLsizei = int;
    using GLboolean = unsigned char;
    using GLchar = char;
    using GLfloat = float;
    using GLsizeiptr = std::ptrdiff_t;

    const unsigned char* (CAPTAIN_HD2D_GL_APIENTRY *glGetString)(GLenum name) = nullptr;
    GLuint (CAPTAIN_HD2D_GL_APIENTRY *glCreateShader)(GLenum type) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glShaderSource)(
        GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glCompileShader)(GLuint shader) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glGetShaderiv)(GLuint shader, GLenum pname, GLint* params) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDeleteShader)(GLuint shader) = nullptr;
    GLuint (CAPTAIN_HD2D_GL_APIENTRY *glCreateProgram)(void) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glAttachShader)(GLuint program, GLuint shader) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glLinkProgram)(GLuint program) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glGetProgramiv)(GLuint program, GLenum pname, GLint* params) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glUseProgram)(GLuint program) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDeleteProgram)(GLuint program) = nullptr;
    GLint (CAPTAIN_HD2D_GL_APIENTRY *glGetUniformLocation)(GLuint program, const GLchar* name) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glUniform1i)(GLint location, GLint v0) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glUniform1f)(GLint location, GLfloat v0) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glUniform2f)(GLint location, GLfloat v0, GLfloat v1) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glUniform3f)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glGenVertexArrays)(GLsizei n, GLuint* arrays) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glBindVertexArray)(GLuint array) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDeleteVertexArrays)(GLsizei n, const GLuint* arrays) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glGenBuffers)(GLsizei n, GLuint* buffers) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glBindBuffer)(GLenum target, GLuint buffer) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glBufferData)(
        GLenum target, GLsizeiptr size, const void* data, GLenum usage) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDeleteBuffers)(GLsizei n, const GLuint* buffers) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glGenTextures)(GLsizei n, GLuint* textures) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glBindTexture)(GLenum target, GLuint texture) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glTexParameteri)(GLenum target, GLenum pname, GLint param) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glTexImage2D)(
        GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height,
        GLint border, GLenum format, GLenum type, const void* pixels) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glTexSubImage2D)(
        GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height,
        GLenum format, GLenum type, const void* pixels) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glTexImage3D)(
        GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height,
        GLsizei depth, GLint border, GLenum format, GLenum type, const void* pixels) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glTexSubImage3D)(
        GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset,
        GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type, const void* pixels) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDeleteTextures)(GLsizei n, const GLuint* textures) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDisable)(GLenum cap) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glViewport)(GLint x, GLint y, GLsizei width, GLsizei height) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDrawArrays)(GLenum mode, GLint first, GLsizei count) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glEnableVertexAttribArray)(GLuint index) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glVertexAttribPointer)(
        GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glActiveTexture)(GLenum texture) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glGenFramebuffers)(GLsizei n, GLuint* framebuffers) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glBindFramebuffer)(GLenum target, GLuint framebuffer) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glFramebufferTexture2D)(
        GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glDeleteFramebuffers)(GLsizei n, const GLuint* framebuffers) = nullptr;
    GLenum (CAPTAIN_HD2D_GL_APIENTRY *glCheckFramebufferStatus)(GLenum target) = nullptr;
    void (CAPTAIN_HD2D_GL_APIENTRY *glReadPixels)(
        GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void* pixels) = nullptr;
    GLenum (CAPTAIN_HD2D_GL_APIENTRY *glGetError)(void) = nullptr;

    bool is_complete() const noexcept;
};

bool probe_current_hd2d_gl33_dispatch(Hd2dGl33Dispatch& out_dispatch, std::string& out_diagnostic);

// RAII offscreen Win32 WGL OpenGL 3.3 Core context for headless GPU smoke/verification.
// On POSIX/headless hosts without Win32 WGL, create() cleanly returns false with a status message.
class Hd2dGlOffscreenContext {
public:
    Hd2dGlOffscreenContext() = default;
    ~Hd2dGlOffscreenContext();

    Hd2dGlOffscreenContext(const Hd2dGlOffscreenContext&) = delete;
    Hd2dGlOffscreenContext& operator=(const Hd2dGlOffscreenContext&) = delete;

    bool create(std::string* diagnostic_out = nullptr);
    void destroy() noexcept;

    bool is_valid() const noexcept { return valid_; }
    const std::string& diagnostic() const noexcept { return diagnostic_; }

private:
    bool valid_ = false;
    std::string diagnostic_{};
    void* opengl_dll_ = nullptr;
    void* user32_dll_ = nullptr;
    void* gdi32_dll_ = nullptr;
    void* hwnd_ = nullptr;
    void* hdc_ = nullptr;
    void* hglrc_ = nullptr;
};

struct Hd2dGlPostprocessUniforms {
    float width = 0.0f;
    float height = 0.0f;
    float texel_size_x = 0.0f;
    float texel_size_y = 0.0f;

    std::int32_t dof_enabled = 1;
    float focal_distance = 0.52f;
    float aperture_blur = 0.42f;
    float near_falloff = 0.22f;
    float far_falloff = 0.24f;

    float bloom_threshold = 0.72f;
    float bloom_intensity = 0.32f;
    float rim_light_strength = 0.45f;
    float floodlight_intensity = 0.35f;

    float ambient_r = 0.96f;
    float ambient_g = 0.98f;
    float ambient_b = 1.00f;
    float contrast = 1.05f;
    float saturation = 1.08f;
    float warmth = 0.02f;

    float lut_intensity = 0.0f;
    float lut_size = 0.0f;
    float lut_domain_min_r = 0.0f;
    float lut_domain_min_g = 0.0f;
    float lut_domain_min_b = 0.0f;
    float lut_domain_max_r = 1.0f;
    float lut_domain_max_g = 1.0f;
    float lut_domain_max_b = 1.0f;

    std::int32_t compare_mode = 0;
    float split_ratio = 0.5f;
    std::int32_t show_pixel_grid = 0;
};

static_assert(std::is_trivially_copyable<Hd2dGlPostprocessUniforms>::value,
    "Hd2dGlPostprocessUniforms must remain trivially copyable");

Hd2dGlPostprocessUniforms pack_hd2d_gl_postprocess_uniforms(
    const Hd2dToyboxLookSpec& spec,
    std::uint32_t width,
    std::uint32_t height,
    Hd2dToyboxCompareMode compare_mode,
    float split_ratio,
    const Hd2dCubeLut3D* active_lut) noexcept;

std::string emit_hd2d_gl33_postprocess_vertex_shader();
std::string emit_hd2d_gl33_postprocess_fragment_shader();

bool validate_hd2d_gl33_vertex_shader_source(
    std::string_view source,
    std::string* error_out = nullptr);

bool validate_hd2d_gl33_fragment_shader_source(
    std::string_view source,
    bool require_builtin_uniforms = false,
    std::string* error_out = nullptr);

// Packs valid Hd2dCubeLut3D entries (R-fastest) into 4-byte-aligned RGBA8 payload for GL_TEXTURE_3D.
// Strictly atomic: on invalid LUT, out_rgba remains unchanged and returns false.
bool pack_hd2d_cube_lut_rgba8_3d(
    const Hd2dCubeLut3D& lut,
    std::vector<std::uint8_t>& out_rgba,
    std::string* error_out = nullptr);

struct Hd2dGlPostprocessStatus {
    bool gl_context_available = false;
    bool using_cpu_fallback = true;
    bool initialized = false;
    bool lut_bound = false;
    bool using_custom_shader = false;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t lut_size = 0u;
    std::uint64_t gl_executions = 0u;
    std::uint64_t cpu_executions = 0u;
    std::uint64_t shader_rollbacks = 0u;
    unsigned int last_gl_error = 0u;
    std::string diagnostic{};
};

// Phase 1 OpenGL 3.3 Core HD-2D Look-Dev Postprocess Pass with deterministic CPU parity fallback.
// Steady-state execute() / execute_cpu_reference() perform strictly zero heap allocations.
class Hd2dGlPostprocessPass {
public:
    Hd2dGlPostprocessPass();
    explicit Hd2dGlPostprocessPass(const Hd2dGl33Dispatch& custom_dispatch);
    ~Hd2dGlPostprocessPass();

    Hd2dGlPostprocessPass(const Hd2dGlPostprocessPass&) = delete;
    Hd2dGlPostprocessPass& operator=(const Hd2dGlPostprocessPass&) = delete;

    bool initialize(
        std::uint32_t width,
        std::uint32_t height,
        std::string* error_out = nullptr);
    void shutdown() noexcept;

    // Atomic LUT binding: invalid non-null LUT leaves active LUT untouched and returns false.
    bool set_lut(const Hd2dCubeLut3D* lut, std::string* error_out = nullptr);

    // Atomic custom GLSL 3.30 fragment shader hot-swap: validation/compile failure preserves active shader.
    bool set_custom_fragment_shader(std::string_view fs_source, std::string* error_out = nullptr);
    void clear_custom_fragment_shader() noexcept;

    // Executes post-process pass on top-down RGBA8 scene + optional R32F depth buffer.
    // Runs on OpenGL 3.3 Core when active, otherwise runs deterministic CPU fallback.
    // Strictly zero heap allocations on steady-state valid calls.
    bool execute(
        const std::uint8_t* scene_rgba,
        std::size_t scene_rgba_bytes,
        const float* depth_r32f,
        std::size_t depth_float_count,
        const Hd2dToyboxLookSpec& spec,
        Hd2dToyboxCompareMode compare_mode,
        float split_ratio,
        std::uint8_t* out_rgba,
        std::size_t out_rgba_bytes,
        std::string* error_out = nullptr);

    // Deterministic CPU reference evaluator matching the GLSL 3.30 pipeline (zero heap allocations).
    bool execute_cpu_reference(
        const std::uint8_t* scene_rgba,
        std::size_t scene_rgba_bytes,
        const float* depth_r32f,
        std::size_t depth_float_count,
        const Hd2dToyboxLookSpec& spec,
        Hd2dToyboxCompareMode compare_mode,
        float split_ratio,
        std::uint8_t* out_rgba,
        std::size_t out_rgba_bytes,
        std::string* error_out = nullptr);

    const Hd2dGlPostprocessStatus& status() const noexcept { return status_; }
    const Hd2dGlPostprocessUniforms& last_uniforms() const noexcept { return last_uniforms_; }

private:
    struct CachedUniformLocations {
        int scene_tex = -1;
        int depth_tex = -1;
        int lut_tex = -1;
        int resolution = -1;
        int texel_size = -1;
        int dof_enabled = -1;
        int focal_distance = -1;
        int aperture_blur = -1;
        int near_falloff = -1;
        int far_falloff = -1;
        int bloom_threshold = -1;
        int bloom_intensity = -1;
        int rim_light_strength = -1;
        int floodlight_intensity = -1;
        int ambient = -1;
        int contrast = -1;
        int saturation = -1;
        int warmth = -1;
        int lut_intensity = -1;
        int lut_size = -1;
        int lut_domain_min = -1;
        int lut_domain_max = -1;
        int compare_mode = -1;
        int split_ratio = -1;
        int show_pixel_grid = -1;
    };

    bool compile_program(
        const std::string& vs_src,
        const std::string& fs_src,
        unsigned int& out_program) noexcept;
    void cache_uniform_locations(unsigned int program, CachedUniformLocations& out_locs) noexcept;
    void upload_uniforms(const CachedUniformLocations& locs, const Hd2dGlPostprocessUniforms& u) noexcept;
    void upload_lut_texture_3d(std::uint32_t dim, const std::uint8_t* rgba8_bytes) noexcept;
    void release_gl_resources() noexcept;
    void activate_cpu_fallback(std::string_view reason) noexcept;

    Hd2dGl33Dispatch gl_{};
    bool has_custom_dispatch_ = false;
    Hd2dGlPostprocessStatus status_{};
    Hd2dGlPostprocessUniforms last_uniforms_{};

    unsigned int builtin_program_ = 0u;
    unsigned int custom_program_ = 0u;
    CachedUniformLocations builtin_locs_{};
    CachedUniformLocations custom_locs_{};

    unsigned int quad_vao_ = 0u;
    unsigned int quad_vbo_ = 0u;
    unsigned int scene_tex_ = 0u;
    unsigned int depth_tex_ = 0u;
    unsigned int lut_tex_ = 0u;
    unsigned int output_tex_ = 0u;
    unsigned int output_fbo_ = 0u;

    bool has_lut_ = false;
    Hd2dCubeLut3D lut_{};
    std::vector<std::uint8_t> lut_upload_rgba8_{};
    std::vector<float> default_depth_{};
};

std::string run_hd2d_gl_postprocess_self_check_json();

} // namespace captain
