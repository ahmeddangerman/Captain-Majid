#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

enum class ClassicAspectMode : std::uint8_t {
    aspect_4_3 = 0,
    aspect_16_9 = 1
};

enum class ClassicShaderPresetId : std::uint8_t {
    crisp_pixel = 0,
    crt_scanlines = 1,
    crt_aperture_grille = 2,
    ntsc_warm = 3,
    lcd_handheld = 4,
    custom_external = 5
};

enum class ClassicShaderLanguage : std::uint8_t {
    glsl_330 = 0,
    hlsl_sm4 = 1
};

struct ClassicPresentViewport {
    int window_width = 0;
    int window_height = 0;
    int content_x = 0;
    int content_y = 0;
    int content_width = 0;
    int content_height = 0;
    int logical_width = 0;
    int logical_height = 0;
    int integer_scale = 0;
    bool integer_scaled = false;
    bool letterboxed = false;
    bool pillarboxed = false;
    ClassicAspectMode aspect_mode = ClassicAspectMode::aspect_4_3;
};

struct ClassicShaderPreset {
    ClassicShaderPresetId id = ClassicShaderPresetId::crisp_pixel;
    std::string name{"crisp_pixel"};
    float scanline_strength = 0.0f;  // [0.0, 1.0]
    float mask_strength = 0.0f;      // [0.0, 1.0]
    float curvature = 0.0f;          // [0.0, 0.5]
    float bloom_strength = 0.0f;     // [0.0, 1.0]
    float gamma = 2.2f;              // [1.0, 3.2]
    float saturation = 1.0f;         // [0.0, 2.0]
    float warmth = 0.0f;             // [-1.0, 1.0]
    float vignette_strength = 0.0f;  // [0.0, 1.0]
    ClassicShaderLanguage shader_language = ClassicShaderLanguage::glsl_330;
    std::string external_shader_path{}; // Relative .glsl/.hlsl path (custom_external only).
};

struct ClassicShaderManifest {
    std::uint32_t format_version = 1;
    std::string active_preset{"crisp_pixel"};
    ClassicAspectMode aspect_mode = ClassicAspectMode::aspect_4_3;
    bool integer_scale_only = false;
    std::vector<ClassicShaderPreset> presets{};
};

struct ClassicPresentationConfig {
    ClassicAspectMode aspect_mode = ClassicAspectMode::aspect_4_3;
    bool integer_scale_only = false;
    ClassicShaderPreset shader = {};
};

// ---------------------------------------------------------------------------
// Aspect-Neutral Presentation Viewport Calculation (Zero Gameplay Impact)
// ---------------------------------------------------------------------------

ClassicAspectMode parse_classic_aspect_mode(std::string_view text);
std::string_view classic_aspect_mode_name(ClassicAspectMode mode) noexcept;

// Computes centered letterbox/pillarbox destination viewport inside (window_w, window_h).
// When source_w/source_h are 0, uses the canonical base canvas for the chosen aspect mode
// (320x240 for 4:3, 640x360 for 16:9) so integer scaling aligns cleanly to 720p/1080p/4K.
ClassicPresentViewport compute_present_viewport(
    int window_w,
    int window_h,
    ClassicAspectMode aspect_mode,
    bool integer_scale_only = false,
    int source_w = 0,
    int source_h = 0);

// ---------------------------------------------------------------------------
// Shader Presets, Security Validation & JSON Serialization
// ---------------------------------------------------------------------------

std::optional<ClassicShaderPresetId> parse_classic_shader_preset_id(std::string_view name) noexcept;
std::string_view classic_shader_preset_id_name(ClassicShaderPresetId id) noexcept;

ClassicShaderPreset builtin_classic_shader_preset(ClassicShaderPresetId id);
std::vector<ClassicShaderPreset> list_builtin_classic_shader_presets();

// Strictly enforces relative safe .glsl / .hlsl paths; rejects "..", drive letters,
// leading slashes, UNC paths, URI schemes, percent-encoding, colons, and control characters.
void validate_external_shader_path(std::string_view relative_path);
void validate_classic_shader_preset(const ClassicShaderPreset& preset);
void validate_classic_shader_manifest(const ClassicShaderManifest& manifest);

ClassicShaderPreset parse_classic_shader_preset_json(std::string_view json_utf8);
std::string serialize_classic_shader_preset_json(const ClassicShaderPreset& preset);

ClassicShaderManifest parse_classic_shader_manifest_json(std::string_view json_utf8);
std::string serialize_classic_shader_manifest_json(const ClassicShaderManifest& manifest);

// ---------------------------------------------------------------------------
// GPU Shader Source Emitters (GLSL 330 Core & HLSL Shader Model 4.0)
// ---------------------------------------------------------------------------

std::string emit_glsl_330_vertex_shader();
std::string emit_glsl_330_fragment_shader(const ClassicShaderPreset& preset);

std::string emit_hlsl_sm4_vertex_shader();
std::string emit_hlsl_sm4_pixel_shader(const ClassicShaderPreset& preset);

// ---------------------------------------------------------------------------
// Pure C++17 Software Post-Processor (Headless / GDI / SDL Software Fallback)
// ---------------------------------------------------------------------------

// Applies scaling + shader preset post-processing onto an RGBA8888 pixel buffer of
// size (src_w * src_h * 4), returning a destination RGBA8888 buffer of size (dst_w * dst_h * 4).
std::vector<std::uint8_t> apply_software_postprocess_rgba(
    const std::vector<std::uint8_t>& src_rgba,
    int src_w,
    int src_h,
    int dst_w,
    int dst_h,
    const ClassicShaderPreset& preset);

// Renders into a full (window_w x window_h) RGBA8888 framebuffer with black letterbox/pillarbox
// bars surrounding compute_present_viewport(...).
std::vector<std::uint8_t> render_software_present_frame_rgba(
    const std::vector<std::uint8_t>& src_rgba,
    int src_w,
    int src_h,
    int window_w,
    int window_h,
    ClassicAspectMode aspect_mode,
    bool integer_scale_only,
    const ClassicShaderPreset& preset);

} // namespace captain
