#include "captain/chr_tile.hpp"

#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace captain;

namespace {
void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}
} // namespace

int main() {
    try {
        // 1. Exact 2bpp planar bitplane decoding (matches tools/extract_chr.py)
        std::array<std::uint8_t, 16> raw{};
        raw[0] = 0b10100001; // row 0 low plane
        raw[8] = 0b11000001; // row 0 high plane -> colors: 3, 2, 1, 0, 0, 0, 0, 3
        raw[7] = 0b00001111;
        raw[15] = 0b11110000;

        const auto tile = decode_chr_tile(raw.data(), raw.size());
        require(tile.at(0, 0) == 3 && tile.at(1, 0) == 2 && tile.at(2, 0) == 1 && tile.at(3, 0) == 0 && tile.at(7, 0) == 3,
                "row 0 planar decode mismatch");
        require(tile.at(0, 7) == 2 && tile.at(3, 7) == 2 && tile.at(4, 7) == 1 && tile.at(7, 7) == 1,
                "row 7 planar decode mismatch");

        // Reject invalid tile byte lengths
        bool rejected_short = false;
        try { (void)decode_chr_tile(raw.data(), 15); } catch (const std::invalid_argument&) { rejected_short = true; }
        require(rejected_short, "15-byte tile should reject");

        // 2. iNES header + trainer + CHR-ROM extraction & truncation rejection
        std::vector<std::uint8_t> rom(16 + 512 + 16384 + 8192, 0);
        rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1a;
        rom[4] = 1; // 1 x 16 KiB PRG
        rom[5] = 1; // 1 x 8 KiB CHR
        rom[6] = 0x04; // 512B trainer present
        const std::size_t chr_start = 16 + 512 + 16384;
        for (std::size_t i = 0; i < 16; ++i) rom[chr_start + i] = raw[i];

        const auto parsed = extract_ines_chr_rom(rom.data(), rom.size());
        require(parsed.has_trainer && parsed.prg_byte_size == 16384 && parsed.chr_byte_size == 8192 && parsed.chr_bank_count == 1,
                "iNES metadata mismatch");
        const auto bank_tiles = decode_chr_tiles(parsed.chr_bytes.data(), parsed.chr_bytes.size());
        require(bank_tiles.size() == 512 && bank_tiles[0].at(0, 0) == 3 && bank_tiles[0].at(1, 0) == 2,
                "decoded CHR bank tile 0 mismatch");

        bool rejected_truncated = false;
        try { (void)extract_ines_chr_rom(rom.data(), rom.size() - 1); } catch (const std::invalid_argument&) { rejected_truncated = true; }
        require(rejected_truncated, "truncated iNES CHR must reject");

        // 3. Blit with transparency, H/V flip, 2x nearest scale, and negative-edge clipping
        std::vector<std::uint32_t> pixels(20 * 20, 0xFF000000u);
        const Argb32SurfaceView surface{pixels.data(), 20, 20, 20};
        const ChrPalette pal{0x00000000u, 0xFF112233u, 0xFF445566u, 0xFF778899u};

        // Blit unflipped at (2, 3) with scale 2: pixel (0,0)=3 covers [2..3, 3..4]; pixel (3,0)=0 stays background 0xFF000000u
        blit_chr_tile_argb32(surface, tile, pal, 2, 3, false, false, true, 2);
        require(pixels[3 * 20 + 2] == 0xFF778899u && pixels[4 * 20 + 3] == 0xFF778899u, "2x scaled pixel (0,0) mismatch");
        require(pixels[3 * 20 + 4] == 0xFF445566u, "2x scaled pixel (1,0) mismatch");
        require(pixels[3 * 20 + 8] == 0xFF000000u, "transparent index 0 overwrote background");

        // Clipping at negative & bottom-right edges must not crash or overwrite neighbors
        blit_chr_tile_argb32(surface, tile, pal, -4, -4, true, true, false, 1);
        blit_chr_tile_argb32(surface, tile, pal, 16, 16, false, false, true, 1);

        // 4. Mirrored multi-tile metasprite blitting & atomic bounds validation
        std::vector<std::uint32_t> sprite_buf(32 * 16, 0u);
        const Argb32SurfaceView sprite_surface{sprite_buf.data(), 32, 16, 32};
        const std::array<ChrPalette, 4> palettes{pal, pal, pal, pal};
        const std::vector<ChrSpriteSlice> slices{
            {0, 0, 0, 0, false, false},
            {0, 8, 0, 0, false, false}
        };
        blit_metasprite_argb32(sprite_surface, {tile}, palettes, slices, 16, 0, true, 1);
        // Mirrored around origin_x=16: slice at +0 lands at [8..15] H-flipped, so src(0,0)=3 lands at x=15!
        require(sprite_buf[15] == 0xFF778899u && sprite_buf[14] == 0xFF445566u, "mirrored metasprite placement mismatch");

        bool rejected_oob_slice = false;
        try {
            blit_metasprite_argb32(sprite_surface, {tile}, palettes, {{5, 0, 0, 0, false, false}}, 0, 0, false, 1);
        } catch (const std::invalid_argument&) {
            rejected_oob_slice = true;
        }
        require(rejected_oob_slice, "OOB metasprite tile index must reject atomically");

        std::cout << "PASS chr_tile_tests\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
