#pragma once

#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/memory_arena.hpp"
#include "captain/presentation_ecs.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>

#ifdef _WIN32
#define CAPTAIN_GL_APIENTRY __stdcall
#else
#define CAPTAIN_GL_APIENTRY
#endif

namespace captain {

inline constexpr std::size_t kDefaultRenderCommandChunkCapacity = 128u;
inline constexpr std::size_t kMaxGpuPointLights = 16u;
inline constexpr std::size_t kMaxGpuSpotLights = 8u;
inline constexpr std::size_t kMaxGpuBillboardShadows = 24u;
inline constexpr std::size_t kMaxCustomGlslBytes = 64u * 1024u;

enum class RenderCommandType : std::uint8_t {
    clear = 0,
    draw_rect = 1,
    draw_sprite_quad = 2,
    set_environment_lighting = 3,
    add_point_light = 4,
    draw_particle = 5,
    draw_boss_aura = 6,
    set_camera_offset = 7,
    set_shader_params = 8,
    add_spot_light = 9,
    draw_shockwave_ring = 10,
    set_custom_uniforms = 11,
    set_perspective_camera = 12,
    set_sprite_rim = 13,
    set_dof_bloom = 14,
    set_color_grade = 15,
    set_atmosphere = 16
};

struct RenderClearPayload {
    ClassicRgbaColor color{};
};

struct RenderRectPayload {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    ClassicRgbaColor color{};
    bool filled = true;
    bool alpha_blend = true;
};

struct RenderSpriteQuadPayload {
    float x = 0.0f;
    float y = 0.0f;
    float w = 16.0f;
    float h = 16.0f;
    float anchor_x = 8.0f;
    float anchor_y = 8.0f;
    std::uint32_t sprite_key_hash = 0u;
    ClassicRgbaColor tint{255u, 255u, 255u, 255u};
    std::uint8_t team_id = 0u;
    bool flip_x = false;
    bool flip_y = false;
};

struct RenderPointLightPayload {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 48.0f;
    float intensity = 1.0f;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
};

struct RenderSpotLightPayload {
    float x = 0.0f;
    float y = 0.0f;
    float dir_x = 0.0f;
    float dir_y = 1.0f;
    float cos_inner = 0.92f;
    float cos_outer = 0.86f;
    float range = 160.0f;
    float intensity = 1.0f;
    float r = 1.0f;
    float g = 0.96f;
    float b = 0.90f;
};

struct RenderShockwaveRingPayload {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 12.0f;
    float thickness_px = 1.5f;
    ClassicRgbaColor color{};
    bool additive = true;
};

struct RenderParticlePayload {
    float x = 0.0f;
    float y = 0.0f;
    float size_px = 2.0f;
    ClassicRgbaColor color{};
    bool additive = true;
};

struct RenderBossAuraPayload {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 32.0f;
    float intensity = 1.0f;
    float phase_sec = 0.0f;
    float pulse_hz = 3.0f;
    ClassicRgbaColor primary{};
    ClassicRgbaColor secondary{};
};

struct RenderCameraOffsetPayload {
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float zoom_bias = 0.0f;
};

struct RenderShaderParamsPayload {
    ClassicShaderPresetId preset_id = ClassicShaderPresetId::crisp_pixel;
    float scanline_strength = 0.0f;
    float mask_strength = 0.0f;
    float curvature = 0.0f;
    float bloom_strength = 0.0f;
    float gamma = 2.2f;
    float saturation = 1.0f;
    float warmth = 0.0f;
    float vignette_strength = 0.0f;
};

struct RenderCustomUniformsPayload {
    float time_sec = 0.0f;
    float ball_u = 0.5f;
    float ball_v = 0.5f;
    float camera_shake_x = 0.0f;
    float camera_shake_y = 0.0f;
    float boss_intensity = 0.0f;
    float bloom_boost = 0.0f;
    float vignette_strength = 0.0f;
    float grade_warmth = 0.0f;
    bool custom_shader_enabled = true;
};

struct RenderBillboardShadowSpec {
    float ground_x = 0.0f;
    float ground_y = 0.0f;
    float radius_x = 6.0f;
    float radius_y = 3.0f;
    float opacity = 0.0f;
    float tilt_skew = 0.0f;
    std::uint16_t sort_layer = 0u;
};

struct RenderHorizonFogColor {
    float r = 0.76f;
    float g = 0.84f;
    float b = 0.94f;
};

RenderHorizonFogColor compute_hd2d_horizon_fog_color(
    const EnvironmentLightingState& env) noexcept;

RenderBillboardShadowSpec compute_hd2d_billboard_shadow(
    const RenderSpriteQuadPayload& quad,
    std::uint16_t sort_layer,
    const RenderPerspectiveCameraSpec& cam,
    float cam_x = 0.0f,
    float cam_y = 0.0f) noexcept;

struct RenderCommand {
    RenderCommandType type = RenderCommandType::clear;
    std::uint16_t sort_layer = 0u;
    union {
        RenderClearPayload clear;
        RenderRectPayload rect;
        RenderSpriteQuadPayload sprite_quad;
        EnvironmentLightingState lighting;
        RenderPointLightPayload point_light;
        RenderParticlePayload particle;
        RenderBossAuraPayload boss_aura;
        RenderCameraOffsetPayload camera_offset;
        RenderShaderParamsPayload shader_params;
        RenderSpotLightPayload spot_light;
        RenderShockwaveRingPayload shockwave_ring;
        RenderCustomUniformsPayload custom_uniforms;
        RenderPerspectiveCameraSpec perspective_camera;
        RenderSpriteRimSpec sprite_rim;
        RenderDofBloomSpec dof_bloom;
        RenderColorGradeSpec color_grade;
        RenderAtmosphereSpec atmosphere;
    };

    RenderCommand() noexcept : clear{} {}
};

struct RenderCommandChunk {
    RenderCommand* items = nullptr;
    std::uint32_t count = 0u;
    std::uint32_t capacity = 0u;
    RenderCommandChunk* next = nullptr;
};

// Frame-scoped command list whose storage is allocated exclusively inside FrameScratchArena.
class RenderCommandList {
public:
    explicit RenderCommandList(
        FrameScratchArena& arena,
        std::size_t chunk_capacity = kDefaultRenderCommandChunkCapacity) noexcept;

    void reset() noexcept;

    bool push(const RenderCommand& cmd) noexcept;
    bool push_clear(ClassicRgbaColor color) noexcept;
    bool push_rect(int x, int y, int w, int h, ClassicRgbaColor color, bool filled = true, bool alpha_blend = true) noexcept;
    bool push_sprite_quad(const RenderSpriteQuadPayload& payload, std::uint16_t sort_layer = 10u) noexcept;
    bool push_environment_lighting(const EnvironmentLightingState& lighting) noexcept;
    bool push_point_light(const RenderPointLightPayload& light) noexcept;
    bool push_particle(const RenderParticlePayload& particle) noexcept;
    bool push_boss_aura(const RenderBossAuraPayload& aura) noexcept;
    bool push_camera_offset(float offset_x, float offset_y, float zoom_bias = 0.0f) noexcept;
    bool push_shader_params(const ClassicShaderPreset& preset) noexcept;
    bool push_spot_light(const RenderSpotLightPayload& spot) noexcept;
    bool push_shockwave_ring(const RenderShockwaveRingPayload& ring) noexcept;
    bool push_custom_uniforms(const RenderCustomUniformsPayload& uniforms) noexcept;
    bool push_perspective_camera(const RenderPerspectiveCameraSpec& spec) noexcept;
    bool push_sprite_rim(const RenderSpriteRimSpec& spec) noexcept;
    bool push_dof_bloom(const RenderDofBloomSpec& spec) noexcept;
    bool push_color_grade(const RenderColorGradeSpec& spec) noexcept;
    bool push_atmosphere(const RenderAtmosphereSpec& spec) noexcept;

    std::size_t command_count() const noexcept { return total_count_; }
    std::size_t chunk_count() const noexcept { return chunk_count_; }
    const RenderCommandChunk* head_chunk() const noexcept { return head_; }

    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (const RenderCommandChunk* chunk = head_; chunk != nullptr; chunk = chunk->next) {
            for (std::uint32_t i = 0u; i < chunk->count; ++i) {
                fn(chunk->items[i]);
            }
        }
    }

private:
    RenderCommandChunk* allocate_chunk() noexcept;

    FrameScratchArena* arena_ = nullptr;
    std::size_t chunk_capacity_ = kDefaultRenderCommandChunkCapacity;
    RenderCommandChunk* head_ = nullptr;
    RenderCommandChunk* tail_ = nullptr;
    std::size_t total_count_ = 0u;
    std::size_t chunk_count_ = 0u;
};

void populate_render_commands(
    const PresentationEcsWorld& ecs,
    RenderCommandList& out_commands,
    int canvas_w,
    int canvas_h,
    ClassicRgbaColor pitch_clear_color = ClassicRgbaColor{28u, 112u, 48u, 255u});

enum class RenderBackendKind : std::uint8_t {
    software_reference = 0,
    opengl_33_core = 1
};

struct RenderBackendCapabilities {
    RenderBackendKind active_kind = RenderBackendKind::software_reference;
    bool hardware_accelerated = false;
    bool gl_33_context_available = false;
    bool fell_back_to_software = false;
    std::string diagnostic{};
};

class IRenderBackend {
public:
    virtual ~IRenderBackend() = default;

    virtual RenderBackendKind kind() const noexcept = 0;
    virtual RenderBackendCapabilities capabilities() const = 0;
    virtual bool initialize(
        int width,
        int height,
        ClassicPixelFormat format = ClassicPixelFormat::rgba8888) = 0;
    virtual bool resize(int width, int height) = 0;
    virtual bool set_shader_preset(const ClassicShaderPreset& preset) = 0;
    virtual bool set_custom_fragment_shader(std::string_view glsl_source, std::string& out_error) {
        (void)glsl_source;
        out_error = "Custom GLSL fragment shaders require OpenGL 3.3 Core backend";
        return false;
    }
    virtual void clear_custom_fragment_shader() {}
    virtual bool has_custom_fragment_shader() const noexcept { return false; }
    virtual bool execute(const RenderCommandList& commands) = 0;
    virtual const ClassicRgbaSurface* present_surface() const noexcept = 0;
    virtual std::uint64_t compiled_shader_count() const noexcept = 0;
    virtual std::size_t last_hd2d_shadow_count() const noexcept { return 0u; }
    virtual RenderSpriteRimSpec last_sprite_rim() const noexcept { return RenderSpriteRimSpec{}; }
    virtual RenderDofBloomSpec last_dof_bloom() const noexcept { return RenderDofBloomSpec{}; }
    virtual RenderColorGradeSpec last_color_grade() const noexcept { return RenderColorGradeSpec{}; }
    virtual RenderAtmosphereSpec last_atmosphere() const noexcept { return RenderAtmosphereSpec{}; }
};

class SoftwareRenderBackend final : public IRenderBackend {
public:
    SoftwareRenderBackend() = default;

    RenderBackendKind kind() const noexcept override { return RenderBackendKind::software_reference; }
    RenderBackendCapabilities capabilities() const override;
    bool initialize(
        int width,
        int height,
        ClassicPixelFormat format = ClassicPixelFormat::rgba8888) override;
    bool resize(int width, int height) override;
    bool set_shader_preset(const ClassicShaderPreset& preset) override;
    bool execute(const RenderCommandList& commands) override;
    bool execute_base_geometry_only(const RenderCommandList& commands);
    bool execute_base_geometry_sorted_hd2d(
        const RenderCommandList& commands,
        const RenderPerspectiveCameraSpec& cam,
        RenderBillboardShadowSpec* out_shadows,
        std::size_t max_shadows,
        std::size_t& out_shadow_count,
        bool rasterize_shadows = true,
        bool rasterize_rim = true);
    const ClassicRgbaSurface* present_surface() const noexcept override;
    std::uint64_t compiled_shader_count() const noexcept override { return 0u; }

    const ClassicRgbaSurface& raw_surface() const noexcept { return surface_; }
    const ClassicShaderPreset& active_shader_preset() const noexcept { return shader_preset_; }
    const RenderCustomUniformsPayload& last_custom_uniforms() const noexcept { return last_custom_uniforms_; }
    const RenderPerspectiveCameraSpec& last_perspective_camera() const noexcept {
        return last_perspective_camera_;
    }
    std::size_t last_hd2d_shadow_count() const noexcept override {
        return last_hd2d_shadow_count_;
    }
    RenderSpriteRimSpec last_sprite_rim() const noexcept override {
        return last_sprite_rim_;
    }
    RenderDofBloomSpec last_dof_bloom() const noexcept override {
        return last_dof_bloom_;
    }
    RenderColorGradeSpec last_color_grade() const noexcept override {
        return last_color_grade_;
    }
    RenderAtmosphereSpec last_atmosphere() const noexcept override {
        return last_atmosphere_;
    }

private:
    void apply_lighting_and_particles(
        const EnvironmentLightingState& env,
        const RenderPointLightPayload* lights,
        std::size_t light_count,
        const RenderSpotLightPayload* spot_lights,
        std::size_t spot_light_count,
        const RenderParticlePayload* particles,
        std::size_t particle_count,
        float cam_x,
        float cam_y);

    int width_ = 0;
    int height_ = 0;
    ClassicPixelFormat format_ = ClassicPixelFormat::rgba8888;
    ClassicRgbaSurface surface_{};
    ClassicRgbaSurface post_surface_{};
    ClassicRgbaSurface fx_scratch_surface_{};
    std::vector<ClassicRgbaColor> lighting_row_scratch_{};
    std::vector<const RenderCommand*> hd2d_sprite_scratch_{};
    bool post_surface_active_ = false;
    ClassicShaderPreset shader_preset_{};
    RenderCustomUniformsPayload last_custom_uniforms_{};
    RenderPerspectiveCameraSpec last_perspective_camera_{};
    std::size_t last_hd2d_shadow_count_ = 0u;
    RenderSpriteRimSpec last_sprite_rim_{};
    RenderDofBloomSpec last_dof_bloom_{};
    RenderColorGradeSpec last_color_grade_{};
    RenderAtmosphereSpec last_atmosphere_{};
};

// Minimal OpenGL 3.3 Core function table allowing runtime probing or deterministic unit-test injection.
struct Gl33FunctionTable {
    using GLenum = unsigned int;
    using GLuint = unsigned int;
    using GLint = int;
    using GLsizei = int;
    using GLboolean = unsigned char;
    using GLchar = char;
    using GLfloat = float;
    using GLbitfield = unsigned int;
    using GLsizeiptr = std::ptrdiff_t;

    const unsigned char* (CAPTAIN_GL_APIENTRY *glGetString)(GLenum name) = nullptr;
    GLuint (CAPTAIN_GL_APIENTRY *glCreateShader)(GLenum type) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glShaderSource)(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glCompileShader)(GLuint shader) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glGetShaderiv)(GLuint shader, GLenum pname, GLint* params) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDeleteShader)(GLuint shader) = nullptr;
    GLuint (CAPTAIN_GL_APIENTRY *glCreateProgram)(void) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glAttachShader)(GLuint program, GLuint shader) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glLinkProgram)(GLuint program) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glGetProgramiv)(GLuint program, GLenum pname, GLint* params) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glUseProgram)(GLuint program) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDeleteProgram)(GLuint program) = nullptr;
    GLint (CAPTAIN_GL_APIENTRY *glGetUniformLocation)(GLuint program, const GLchar* name) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glUniform1i)(GLint location, GLint v0) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glUniform1f)(GLint location, GLfloat v0) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glUniform2f)(GLint location, GLfloat v0, GLfloat v1) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glUniform3f)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glUniform4f)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glGenVertexArrays)(GLsizei n, GLuint* arrays) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glBindVertexArray)(GLuint array) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDeleteVertexArrays)(GLsizei n, const GLuint* arrays) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glGenBuffers)(GLsizei n, GLuint* buffers) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glBindBuffer)(GLenum target, GLuint buffer) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glBufferData)(GLenum target, GLsizeiptr size, const void* data, GLenum usage) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDeleteBuffers)(GLsizei n, const GLuint* buffers) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glGenTextures)(GLsizei n, GLuint* textures) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glBindTexture)(GLenum target, GLuint texture) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glTexParameteri)(GLenum target, GLenum pname, GLint param) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glTexImage2D)(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void* pixels) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glTexSubImage2D)(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void* pixels) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDeleteTextures)(GLsizei n, const GLuint* textures) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glEnable)(GLenum cap) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDisable)(GLenum cap) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glBlendFunc)(GLenum sfactor, GLenum dfactor) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glViewport)(GLint x, GLint y, GLsizei width, GLsizei height) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glClearColor)(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glClear)(GLbitfield mask) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDrawArrays)(GLenum mode, GLint first, GLsizei count) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glEnableVertexAttribArray)(GLuint index) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glVertexAttribPointer)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glActiveTexture)(GLenum texture) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glGenFramebuffers)(GLsizei n, GLuint* framebuffers) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glBindFramebuffer)(GLenum target, GLuint framebuffer) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glFramebufferTexture2D)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glDeleteFramebuffers)(GLsizei n, const GLuint* framebuffers) = nullptr;
    GLenum (CAPTAIN_GL_APIENTRY *glCheckFramebufferStatus)(GLenum target) = nullptr;
    void (CAPTAIN_GL_APIENTRY *glReadPixels)(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void* pixels) = nullptr;
    GLenum (CAPTAIN_GL_APIENTRY *glGetError)(void) = nullptr;

    bool is_complete() const noexcept;
};

std::string emit_glsl_330_lighting_vertex_shader();
std::string emit_glsl_330_lighting_fragment_shader();
std::string emit_glsl_330_particle_vertex_shader();
std::string emit_glsl_330_particle_fragment_shader();
std::string emit_hd2d_ground_shadow_shader_chunk();
std::string emit_hd2d_sprite_rim_shader_chunk();

// Validates a mod-supplied GLSL 330 Core fragment shader against strict sandbox
// bounds (<=64 KiB, #version 330 core, no #include/#extension/image/compute/buffer/while/do loops;
// permits optional u_bloom_boost, u_vignette_strength, u_grade_warmth uniforms).
bool validate_sandboxed_glsl_330_fragment_shader(
    std::string_view source,
    std::string& out_error);

// Probes current OS OpenGL 3.3 Core context if available (no Vulkan SDK required).
bool probe_current_gl33_table(Gl33FunctionTable& out_table, std::string& out_diagnostic);

class OpenGl33RenderBackend final : public IRenderBackend {
public:
    OpenGl33RenderBackend();
    explicit OpenGl33RenderBackend(const Gl33FunctionTable& custom_table);
    ~OpenGl33RenderBackend() override;

    OpenGl33RenderBackend(const OpenGl33RenderBackend&) = delete;
    OpenGl33RenderBackend& operator=(const OpenGl33RenderBackend&) = delete;

    RenderBackendKind kind() const noexcept override;
    RenderBackendCapabilities capabilities() const override;
    bool initialize(
        int width,
        int height,
        ClassicPixelFormat format = ClassicPixelFormat::rgba8888) override;
    bool resize(int width, int height) override;
    bool set_shader_preset(const ClassicShaderPreset& preset) override;
    bool set_custom_fragment_shader(std::string_view glsl_source, std::string& out_error) override;
    void clear_custom_fragment_shader() override;
    bool has_custom_fragment_shader() const noexcept override { return using_custom_fragment_shader_; }
    bool execute(const RenderCommandList& commands) override;
    bool execute_base_geometry_only(const RenderCommandList& commands);
    bool execute_base_geometry_sorted_hd2d(
        const RenderCommandList& commands,
        const RenderPerspectiveCameraSpec& cam,
        RenderBillboardShadowSpec* out_shadows,
        std::size_t max_shadows,
        std::size_t& out_shadow_count,
        bool rasterize_shadows = true,
        bool rasterize_rim = true);
    const ClassicRgbaSurface* present_surface() const noexcept override;
    std::uint64_t compiled_shader_count() const noexcept override { return compiled_shader_count_; }

    bool is_using_software_fallback() const noexcept { return fallback_active_; }
    std::uint64_t lighting_pass_count() const noexcept { return lighting_pass_count_; }
    std::uint64_t particle_pass_count() const noexcept { return particle_pass_count_; }
    std::uint64_t postprocess_pass_count() const noexcept { return postprocess_pass_count_; }
    std::uint64_t custom_shader_rollback_count() const noexcept { return custom_shader_rollback_count_; }
    unsigned int last_gl_error() const noexcept { return last_gl_error_; }
    const RenderCustomUniformsPayload& last_custom_uniforms() const noexcept {
        return fallback_active_ ? software_backend_.last_custom_uniforms() : last_custom_uniforms_;
    }
    const RenderPerspectiveCameraSpec& last_perspective_camera() const noexcept {
        return fallback_active_ ? software_backend_.last_perspective_camera() : last_perspective_camera_;
    }
    std::size_t last_hd2d_shadow_count() const noexcept override {
        return fallback_active_ ? software_backend_.last_hd2d_shadow_count() : last_hd2d_shadow_count_;
    }
    RenderSpriteRimSpec last_sprite_rim() const noexcept override {
        return fallback_active_ ? software_backend_.last_sprite_rim() : last_sprite_rim_;
    }
    RenderDofBloomSpec last_dof_bloom() const noexcept override {
        return fallback_active_ ? software_backend_.last_dof_bloom() : last_dof_bloom_;
    }
    RenderColorGradeSpec last_color_grade() const noexcept override {
        return fallback_active_ ? software_backend_.last_color_grade() : last_color_grade_;
    }
    RenderAtmosphereSpec last_atmosphere() const noexcept override {
        return fallback_active_ ? software_backend_.last_atmosphere() : last_atmosphere_;
    }

private:
    bool compile_all_pipelines();
    bool compile_program(const std::string& vs_src, const std::string& fs_src, unsigned int& out_program);
    void refresh_postprocess_uniform_locations() noexcept;
    void release_gl_resources() noexcept;
    void activate_software_fallback(std::string reason);

    Gl33FunctionTable gl_{};
    bool has_custom_table_ = false;
    bool gl_context_available_ = false;
    bool fallback_active_ = true;
    std::string diagnostic_{};

    int width_ = 0;
    int height_ = 0;
    ClassicPixelFormat format_ = ClassicPixelFormat::rgba8888;
    ClassicShaderPreset shader_preset_{};

    unsigned int lighting_program_ = 0u;
    unsigned int particle_program_ = 0u;
    unsigned int postprocess_program_ = 0u;
    unsigned int custom_postprocess_program_ = 0u;
    unsigned int quad_vao_ = 0u;
    unsigned int quad_vbo_ = 0u;
    unsigned int particle_vao_ = 0u;
    unsigned int particle_vbo_ = 0u;
    unsigned int scene_texture_ = 0u;
    unsigned int lit_fbo_ = 0u;
    unsigned int lit_texture_ = 0u;
    unsigned int post_fbo_ = 0u;
    unsigned int post_texture_ = 0u;
    unsigned int last_gl_error_ = 0u;
    int u_time_sec_loc_ = -1;
    int u_ball_uv_loc_ = -1;
    int u_camera_shake_loc_ = -1;
    int u_boss_intensity_loc_ = -1;
    int u_bloom_boost_loc_ = -1;
    int u_vignette_strength_loc_ = -1;
    int u_grade_warmth_loc_ = -1;

    std::uint64_t compiled_shader_count_ = 0u;
    std::uint64_t lighting_pass_count_ = 0u;
    std::uint64_t particle_pass_count_ = 0u;
    std::uint64_t postprocess_pass_count_ = 0u;
    std::uint64_t custom_shader_rollback_count_ = 0u;
    bool using_custom_fragment_shader_ = false;
    std::string custom_glsl_source_{};

    ClassicRgbaSurface gpu_readback_surface_{};
    SoftwareRenderBackend software_backend_{};
    RenderCustomUniformsPayload last_custom_uniforms_{};
    RenderPerspectiveCameraSpec last_perspective_camera_{};
    std::size_t last_hd2d_shadow_count_ = 0u;
    RenderSpriteRimSpec last_sprite_rim_{};
    RenderDofBloomSpec last_dof_bloom_{};
    RenderColorGradeSpec last_color_grade_{};
    RenderAtmosphereSpec last_atmosphere_{};
};

std::unique_ptr<IRenderBackend> create_render_backend(RenderBackendKind preferred_kind);

static_assert(std::is_trivially_copyable<RenderCommand>::value && sizeof(RenderCommand) <= 64u,
    "RenderCommand must remain trivially copyable and <= 64B");
static_assert(sizeof(RenderCommandList) <= 64u,
    "RenderCommandList must remain <= 64B");
static_assert(std::is_trivially_copyable<RenderShaderParamsPayload>::value &&
                  sizeof(RenderShaderParamsPayload) <= 48u,
    "RenderShaderParamsPayload must remain trivially copyable and <= 48B");
static_assert(std::is_trivially_copyable<RenderCustomUniformsPayload>::value &&
                  sizeof(RenderCustomUniformsPayload) <= 48u,
    "RenderCustomUniformsPayload must remain trivially copyable and <= 48B");
static_assert(std::is_trivially_copyable<RenderBillboardShadowSpec>::value &&
                  sizeof(RenderBillboardShadowSpec) <= 32u,
    "RenderBillboardShadowSpec must remain trivially copyable and <= 32B");
static_assert(std::is_trivially_copyable<RenderHorizonFogColor>::value &&
                  sizeof(RenderHorizonFogColor) <= 16u,
    "RenderHorizonFogColor must remain trivially copyable and <= 16B");
static_assert(std::is_trivially_copyable<RenderSpriteRimSpec>::value &&
                  sizeof(RenderSpriteRimSpec) <= 24u,
    "RenderSpriteRimSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<RenderDofBloomSpec>::value &&
                  sizeof(RenderDofBloomSpec) <= 24u,
    "RenderDofBloomSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<RenderColorGradeSpec>::value &&
                  sizeof(RenderColorGradeSpec) <= 24u,
    "RenderColorGradeSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<RenderAtmosphereSpec>::value &&
                  sizeof(RenderAtmosphereSpec) <= 24u,
    "RenderAtmosphereSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<RenderSpotLightPayload>::value &&
                  sizeof(RenderSpotLightPayload) <= 64u,
    "RenderSpotLightPayload must remain trivially copyable and <= 64B");
static_assert(std::is_trivially_copyable<RenderShockwaveRingPayload>::value &&
                  sizeof(RenderShockwaveRingPayload) <= 32u,
    "RenderShockwaveRingPayload must remain trivially copyable and <= 32B");

} // namespace captain
