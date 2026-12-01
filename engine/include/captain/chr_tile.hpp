#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace captain {

constexpr std::size_t chr_tile_byte_size = 16;
constexpr std::size_t chr_tile_width = 8;
constexpr std::size_t chr_tile_height = 8;
constexpr std::size_t chr_bank_byte_size = 8 * 1024;

struct ChrTile {
    // Row-major 8x8 2-bit palette indices in [0..3].
    std::array<std::uint8_t, chr_tile_width * chr_tile_height> pixels{};

    constexpr std::uint8_t at(std::size_t x, std::size_t y) const noexcept {
        return pixels[y * chr_tile_width + x];
    }
};

// 4-color NES sub-palette encoded as 0xAARRGGBB (Win32 32bpp DIB & SDL_PIXELFORMAT_ARGB8888).
using ChrPalette = std::array<std::uint32_t, 4>;

struct InesChrRom {
    std::size_t prg_byte_size = 0;
    std::size_t chr_byte_size = 0;
    std::size_t chr_bank_count = 0;
    bool has_trainer = false;
    std::vector<std::uint8_t> chr_bytes{};
};

struct ChrSpriteSlice {
    std::size_t tile_index = 0;
    int offset_x = 0;
    int offset_y = 0;
    std::uint8_t palette_index = 0;
    bool flip_x = false;
    bool flip_y = false;
};

struct Argb32SurfaceView {
    std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    int stride_pixels = 0; // If 0, defaults to width.
};

// Decodes one 16-byte 2bpp planar NES CHR tile into 64 palette indices (0..3).
ChrTile decode_chr_tile(const std::uint8_t* bytes, std::size_t size);
std::vector<ChrTile> decode_chr_tiles(const std::uint8_t* bytes, std::size_t size);

// Validates an iNES ("NES\x1a") image and extracts its raw CHR-ROM region.
InesChrRom extract_ines_chr_rom(const std::uint8_t* rom_bytes, std::size_t rom_size);

// Blits a single 8x8 tile (with optional H/V flip, integer nearest-neighbor scale >= 1,
// and full viewport clipping). When transparent_zero is true, color index 0 is skipped.
void blit_chr_tile_argb32(const Argb32SurfaceView& surface,
                          const ChrTile& tile,
                          const ChrPalette& palette,
                          int dst_x,
                          int dst_y,
                          bool flip_x = false,
                          bool flip_y = false,
                          bool transparent_zero = true,
                          int scale = 1);

// Blits an ordered multi-tile OAM metasprite using up to 4 sprite sub-palettes.
void blit_metasprite_argb32(const Argb32SurfaceView& surface,
                            const std::vector<ChrTile>& tiles,
                            const std::array<ChrPalette, 4>& palettes,
                            const std::vector<ChrSpriteSlice>& slices,
                            int origin_x,
                            int origin_y,
                            bool mirror_horizontally = false,
                            int scale = 1);

} // namespace captain
