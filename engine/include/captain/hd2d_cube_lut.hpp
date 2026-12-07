#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

inline constexpr std::uint32_t kHd2dCubeLutMinSize = 2u;
inline constexpr std::uint32_t kHd2dCubeLutMaxSize = 65u;
inline constexpr std::size_t kHd2dCubeLutMaxBytes = 16u * 1024u * 1024u;

struct Hd2dCubeLutRgb {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

// Standard Adobe / DaVinci Resolve 3D .cube LUT (R-fastest lattice ordering:
// entry[r + size * (g + size * b)]).
struct Hd2dCubeLut3D {
    std::string title{};
    std::uint32_t size = 0u;
    Hd2dCubeLutRgb domain_min{0.0f, 0.0f, 0.0f};
    Hd2dCubeLutRgb domain_max{1.0f, 1.0f, 1.0f};
    std::vector<Hd2dCubeLutRgb> entries{};

    bool is_valid() const noexcept;

    // Hot-path evaluators (STRICTLY ZERO HEAP ALLOCATIONS).
    Hd2dCubeLutRgb sample_trilinear(float r, float g, float b) const noexcept;
    void apply_rgba8_buffer(
        std::uint8_t* rgba,
        std::size_t pixel_count,
        float intensity = 1.0f) const noexcept;

    // Packed RGB8 3D texture payload suitable for GL_TEXTURE_3D upload.
    std::vector<std::uint8_t> export_rgb8_3d_texture() const;
};

Hd2dCubeLut3D make_identity_cube_lut(
    std::uint32_t size = 17u,
    std::string_view title = "identity");

Hd2dCubeLut3D make_synthetic_test_cube_lut(std::uint32_t size = 17u);

enum class Hd2dCubeLutMoodPreset : std::uint8_t {
    classic_neutral = 0u,
    stadium_golden_hour = 1u,
    championship_night = 2u,
    cool_drizzle = 3u,
    retro_crt_warm = 4u
};

std::string_view to_string(Hd2dCubeLutMoodPreset preset) noexcept;
bool parse_hd2d_cube_lut_mood_preset(
    std::string_view name,
    Hd2dCubeLutMoodPreset& out) noexcept;

// Procedural 3D .cube LUT synthesis parameters (split-tone Lift/Gamma/Gain + global grade).
struct Hd2dCubeLutSynthParams {
    std::uint32_t size = 17u;
    std::string title{"classic_neutral"};
    Hd2dCubeLutMoodPreset preset = Hd2dCubeLutMoodPreset::classic_neutral;

    Hd2dCubeLutRgb lift{0.0f, 0.0f, 0.0f};   // Shadow offset [-0.5, 0.5]
    Hd2dCubeLutRgb gamma{1.0f, 1.0f, 1.0f};  // Midtone power [0.25, 3.0]
    Hd2dCubeLutRgb gain{1.0f, 1.0f, 1.0f};   // Highlight gain [0.25, 2.5]

    float contrast = 1.0f;          // [0.5, 1.8]
    float saturation = 1.0f;        // [0.0, 2.0]
    float warmth = 0.0f;            // [-1.0, 1.0]
    float highlight_rolloff = 0.0f; // [0.0, 1.0]
};

Hd2dCubeLutSynthParams make_default_cube_lut_synth_params(std::uint32_t size = 17u);
Hd2dCubeLutSynthParams make_preset_cube_lut_synth_params(
    Hd2dCubeLutMoodPreset preset,
    std::uint32_t size = 17u);
void clamp_hd2d_cube_lut_synth_params(Hd2dCubeLutSynthParams& params) noexcept;

// Pure zero-alloc single-triplet synthesis evaluator.
Hd2dCubeLutRgb evaluate_hd2d_cube_lut_synth_rgb(
    const Hd2dCubeLutSynthParams& params,
    float r,
    float g,
    float b) noexcept;

// Deterministic procedural 3D .cube LUT synthesis (size in [kHd2dCubeLutMinSize..kHd2dCubeLutMaxSize], typically 17 or 33).
// synthesize_hd2d_cube_lut_into is atomic on error and performs zero heap allocations when out_lut capacity is pre-reserved.
Hd2dCubeLut3D synthesize_hd2d_cube_lut(const Hd2dCubeLutSynthParams& params);
bool synthesize_hd2d_cube_lut_into(
    const Hd2dCubeLutSynthParams& params,
    Hd2dCubeLut3D& out_lut,
    std::string* error_out = nullptr);

std::string serialize_hd2d_cube_lut_synth_params_json(const Hd2dCubeLutSynthParams& params);

// Validates that an output .cube path is outside any Git repository (including worktrees) and has no symlink traversal.
bool validate_hd2d_cube_lut_export_path(
    const std::string& path_utf8,
    std::string* error_out = nullptr,
    const std::string& repo_root_utf8 = {});

// Strictly atomic .cube writer guarded outside any Git repository.
bool save_hd2d_cube_lut_file(
    const std::string& path_utf8,
    const Hd2dCubeLut3D& lut,
    std::string* error_out = nullptr,
    const std::string& repo_root_utf8 = {});

// Strictly atomic parser: on error, out_lut remains byte-for-byte unchanged.
bool parse_hd2d_cube_lut_text(
    std::string_view cube_text,
    Hd2dCubeLut3D& out_lut,
    std::string* error_out = nullptr);

bool load_hd2d_cube_lut_file(
    const std::string& path_utf8,
    Hd2dCubeLut3D& out_lut,
    std::string* error_out = nullptr);

std::string serialize_hd2d_cube_lut_text(const Hd2dCubeLut3D& lut);

std::string run_hd2d_cube_lut_self_check_json();

} // namespace captain
