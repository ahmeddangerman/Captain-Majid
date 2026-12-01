#include "captain/chr_tile.hpp"

#include <stdexcept>

namespace captain {
namespace {

constexpr std::size_t ines_header_size = 16;
constexpr std::size_t ines_trainer_size = 512;
constexpr std::size_t ines_prg_unit = 16 * 1024;

int effective_stride(const Argb32SurfaceView& surface) {
    if (!surface.pixels || surface.width <= 0 || surface.height <= 0) {
        throw std::invalid_argument("Invalid ARGB32 target surface");
    }
    const int stride = surface.stride_pixels == 0 ? surface.width : surface.stride_pixels;
    if (stride < surface.width) {
        throw std::invalid_argument("ARGB32 surface stride is smaller than width");
    }
    return stride;
}

} // namespace

ChrTile decode_chr_tile(const std::uint8_t* bytes, std::size_t size) {
    if (!bytes || size != chr_tile_byte_size) {
        throw std::invalid_argument("NES CHR tile requires exactly 16 bytes");
    }
    ChrTile tile{};
    for (std::size_t row = 0; row < chr_tile_height; ++row) {
        const std::uint8_t low = bytes[row];
        const std::uint8_t high = bytes[row + 8];
        for (std::size_t col = 0; col < chr_tile_width; ++col) {
            const unsigned shift = static_cast<unsigned>(7u - col);
            const std::uint8_t color = static_cast<std::uint8_t>(
                (((high >> shift) & 1u) << 1u) | ((low >> shift) & 1u));
            tile.pixels[row * chr_tile_width + col] = color;
        }
    }
    return tile;
}

std::vector<ChrTile> decode_chr_tiles(const std::uint8_t* bytes, std::size_t size) {
    if (!bytes || size == 0 || (size % chr_tile_byte_size) != 0) {
        throw std::invalid_argument("CHR buffer size must be a positive multiple of 16 bytes");
    }
    const std::size_t count = size / chr_tile_byte_size;
    std::vector<ChrTile> out;
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        out.push_back(decode_chr_tile(bytes + i * chr_tile_byte_size, chr_tile_byte_size));
    }
    return out;
}

InesChrRom extract_ines_chr_rom(const std::uint8_t* rom_bytes, std::size_t rom_size) {
    if (!rom_bytes || rom_size < ines_header_size ||
        rom_bytes[0] != 'N' || rom_bytes[1] != 'E' || rom_bytes[2] != 'S' || rom_bytes[3] != 0x1au) {
        throw std::invalid_argument("Input is not a valid iNES ROM image");
    }
    const bool has_trainer = (rom_bytes[6] & 0x04u) != 0;
    const std::size_t trainer_size = has_trainer ? ines_trainer_size : 0u;
    const std::size_t prg_size = static_cast<std::size_t>(rom_bytes[4]) * ines_prg_unit;
    const std::size_t chr_banks = static_cast<std::size_t>(rom_bytes[5]);
    if (chr_banks == 0) {
        throw std::invalid_argument("iNES image contains 0 CHR-ROM banks (CHR-RAM cartridge)");
    }
    const std::size_t chr_size = chr_banks * chr_bank_byte_size;
    const std::size_t chr_offset = ines_header_size + trainer_size + prg_size;
    if (rom_size < chr_offset || rom_size - chr_offset < chr_size) {
        throw std::invalid_argument("iNES ROM is truncated inside PRG or CHR region");
    }

    InesChrRom out{};
    out.prg_byte_size = prg_size;
    out.chr_byte_size = chr_size;
    out.chr_bank_count = chr_banks;
    out.has_trainer = has_trainer;
    out.chr_bytes.assign(rom_bytes + chr_offset, rom_bytes + chr_offset + chr_size);
    return out;
}

void blit_chr_tile_argb32(const Argb32SurfaceView& surface,
                          const ChrTile& tile,
                          const ChrPalette& palette,
                          int dst_x,
                          int dst_y,
                          bool flip_x,
                          bool flip_y,
                          bool transparent_zero,
                          int scale) {
    if (scale < 1) {
        throw std::invalid_argument("CHR tile scale must be at least 1");
    }
    const int stride = effective_stride(surface);

    for (int ty = 0; ty < static_cast<int>(chr_tile_height); ++ty) {
        const std::size_t src_y = static_cast<std::size_t>(flip_y ? (7 - ty) : ty);
        for (int tx = 0; tx < static_cast<int>(chr_tile_width); ++tx) {
            const std::size_t src_x = static_cast<std::size_t>(flip_x ? (7 - tx) : tx);
            const std::uint8_t color_index = tile.at(src_x, src_y);
            if (transparent_zero && color_index == 0u) {
                continue;
            }
            const std::uint32_t argb = palette[color_index & 3u];
            const int base_x = dst_x + tx * scale;
            const int base_y = dst_y + ty * scale;
            for (int sy = 0; sy < scale; ++sy) {
                const int py = base_y + sy;
                if (py < 0 || py >= surface.height) continue;
                std::uint32_t* row = surface.pixels + static_cast<std::size_t>(py) * static_cast<std::size_t>(stride);
                for (int sx = 0; sx < scale; ++sx) {
                    const int px = base_x + sx;
                    if (px >= 0 && px < surface.width) {
                        row[px] = argb;
                    }
                }
            }
        }
    }
}

void blit_metasprite_argb32(const Argb32SurfaceView& surface,
                            const std::vector<ChrTile>& tiles,
                            const std::array<ChrPalette, 4>& palettes,
                            const std::vector<ChrSpriteSlice>& slices,
                            int origin_x,
                            int origin_y,
                            bool mirror_horizontally,
                            int scale) {
    if (scale < 1) {
        throw std::invalid_argument("Metasprite scale must be at least 1");
    }
    (void)effective_stride(surface);
    for (const auto& slice : slices) {
        if (slice.tile_index >= tiles.size() || slice.palette_index >= palettes.size()) {
            throw std::invalid_argument("Metasprite slice index out of range");
        }
    }
    const int tile_span = static_cast<int>(chr_tile_width) * scale;
    for (const auto& slice : slices) {
        const int dx = mirror_horizontally
            ? (origin_x - slice.offset_x * scale - tile_span)
            : (origin_x + slice.offset_x * scale);
        const int dy = origin_y + slice.offset_y * scale;
        const bool fx = mirror_horizontally ? !slice.flip_x : slice.flip_x;
        blit_chr_tile_argb32(
            surface,
            tiles[slice.tile_index],
            palettes[slice.palette_index],
            dx,
            dy,
            fx,
            slice.flip_y,
            true,
            scale);
    }
}

} // namespace captain
