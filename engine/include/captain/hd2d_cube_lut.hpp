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
