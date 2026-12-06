#include "captain/classic_agy_sprite_pack.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace captain;

int g_assertions_passed = 0;

void require(bool condition, const char* expr, int line) {
    if (!condition) {
        throw std::runtime_error(
            std::string("Assertion failed at line ") + std::to_string(line) + ": " + expr);
    }
    ++g_assertions_passed;
}

#define REQUIRE(...) require((__VA_ARGS__), #__VA_ARGS__, __LINE__)

template <typename Fn>
void require_throws(Fn&& fn, const char* expr, int line) {
    bool threw = false;
    try {
        fn();
    } catch (const std::exception&) {
        threw = true;
    }
    if (!threw) {
        throw std::runtime_error(
            std::string("Expected exception at line ") + std::to_string(line) + ": " + expr);
    }
    ++g_assertions_passed;
}

#define REQUIRE_THROWS(...) require_throws([&]() { __VA_ARGS__; }, #__VA_ARGS__, __LINE__)

// ---------------------------------------------------------------------------
// Minimal in-memory image encoders (PNG / BMP / TGA / PAM) for unit tests
// ---------------------------------------------------------------------------

void append_be32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

void append_le16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void append_le32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
}

std::uint32_t test_crc32(const std::uint8_t* data, std::size_t len) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? (0xEDB88320u ^ (crc >> 1u)) : (crc >> 1u);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

std::uint32_t test_adler32(const std::uint8_t* data, std::size_t len) {
    std::uint32_t a = 1u;
    std::uint32_t b = 0u;
    for (std::size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16u) | a;
}

void append_png_chunk(
    std::vector<std::uint8_t>& out,
    const char type[4],
    const std::vector<std::uint8_t>& payload) {
    append_be32(out, static_cast<std::uint32_t>(payload.size()));
    const std::size_t type_offset = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), payload.begin(), payload.end());
    const std::uint32_t crc = test_crc32(out.data() + type_offset, 4u + payload.size());
    append_be32(out, crc);
}

std::vector<std::uint8_t> zlib_store_uncompressed(const std::vector<std::uint8_t>& raw) {
    std::vector<std::uint8_t> z;
    z.push_back(0x78u); // CMF: DEFLATE, 32K window
    z.push_back(0x01u); // FLG: valid FCHECK ((0x7801 % 31) == 0)
    std::size_t offset = 0;
    while (offset < raw.size() || raw.empty()) {
        const std::size_t chunk = std::min<std::size_t>(65535u, raw.size() - offset);
        const bool is_final = (offset + chunk) >= raw.size();
        z.push_back(is_final ? 0x01u : 0x00u); // BFINAL + BTYPE=00 (stored)
        const std::uint16_t len = static_cast<std::uint16_t>(chunk);
        const std::uint16_t nlen = static_cast<std::uint16_t>(~len);
        append_le16(z, len);
        append_le16(z, nlen);
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                 raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
        offset += chunk;
        if (raw.empty()) break;
    }
    append_be32(z, test_adler32(raw.data(), raw.size()));
    return z;
}

std::vector<std::uint8_t> make_test_png_rgba(
    int width,
    int height,
    const std::vector<ClassicRgbaColor>& pixels,
    std::uint8_t filter_type = 0) {
    std::vector<std::uint8_t> png = {0x89u, 'P', 'N', 'G', '\r', '\n', 0x1Au, '\n'};
    std::vector<std::uint8_t> ihdr;
    append_be32(ihdr, static_cast<std::uint32_t>(width));
    append_be32(ihdr, static_cast<std::uint32_t>(height));
    ihdr.push_back(8u); // bit depth
    ihdr.push_back(6u); // RGBA
    ihdr.push_back(0u);
    ihdr.push_back(0u);
    ihdr.push_back(0u);
    append_png_chunk(png, "IHDR", ihdr);

    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
    std::vector<std::uint8_t> raw;
    std::vector<std::uint8_t> prev(row_bytes, 0u);
    for (int y = 0; y < height; ++y) {
        std::vector<std::uint8_t> curr(row_bytes, 0u);
        for (int x = 0; x < width; ++x) {
            const ClassicRgbaColor& c = pixels[static_cast<std::size_t>(y * width + x)];
            curr[static_cast<std::size_t>(x) * 4u + 0u] = c.r;
            curr[static_cast<std::size_t>(x) * 4u + 1u] = c.g;
            curr[static_cast<std::size_t>(x) * 4u + 2u] = c.b;
            curr[static_cast<std::size_t>(x) * 4u + 3u] = c.a;
        }
        raw.push_back(filter_type);
        for (std::size_t i = 0; i < row_bytes; ++i) {
            const std::uint8_t a = i >= 4u ? curr[i - 4u] : 0u;
            const std::uint8_t b = prev[i];
            if (filter_type == 0u) {
                raw.push_back(curr[i]);
            } else if (filter_type == 1u) {
                raw.push_back(static_cast<std::uint8_t>(curr[i] - a));
            } else if (filter_type == 2u) {
                raw.push_back(static_cast<std::uint8_t>(curr[i] - b));
            } else {
                raw.push_back(static_cast<std::uint8_t>(curr[i] - ((static_cast<int>(a) + static_cast<int>(b)) >> 1)));
            }
        }
        prev = std::move(curr);
    }

    append_png_chunk(png, "IDAT", zlib_store_uncompressed(raw));
    append_png_chunk(png, "IEND", {});
    return png;
}

std::vector<std::uint8_t> make_test_png_indexed(
    int width,
    int height,
    const std::vector<ClassicRgbaColor>& palette,
    const std::vector<std::uint8_t>& indices) {
    std::vector<std::uint8_t> png = {0x89u, 'P', 'N', 'G', '\r', '\n', 0x1Au, '\n'};
    std::vector<std::uint8_t> ihdr;
    append_be32(ihdr, static_cast<std::uint32_t>(width));
    append_be32(ihdr, static_cast<std::uint32_t>(height));
    ihdr.push_back(8u); // bit depth
    ihdr.push_back(3u); // indexed
    ihdr.push_back(0u);
    ihdr.push_back(0u);
    ihdr.push_back(0u);
    append_png_chunk(png, "IHDR", ihdr);

    std::vector<std::uint8_t> plte;
    std::vector<std::uint8_t> trns;
    for (const auto& c : palette) {
        plte.push_back(c.r);
        plte.push_back(c.g);
        plte.push_back(c.b);
        trns.push_back(c.a);
    }
    append_png_chunk(png, "PLTE", plte);
    append_png_chunk(png, "tRNS", trns);

    std::vector<std::uint8_t> raw;
    for (int y = 0; y < height; ++y) {
        raw.push_back(0u);
        for (int x = 0; x < width; ++x) {
            raw.push_back(indices[static_cast<std::size_t>(y * width + x)]);
        }
    }
    append_png_chunk(png, "IDAT", zlib_store_uncompressed(raw));
    append_png_chunk(png, "IEND", {});
    return png;
}

std::vector<std::uint8_t> make_test_bmp_32(
    int width,
    int height,
    const std::vector<ClassicRgbaColor>& pixels,
    bool top_down) {
    const std::uint32_t pixel_bytes = static_cast<std::uint32_t>(width * height * 4);
    std::vector<std::uint8_t> bmp;
    bmp.push_back('B');
    bmp.push_back('M');
    append_le32(bmp, 54u + pixel_bytes);
    append_le32(bmp, 0u);
    append_le32(bmp, 54u); // pixel offset
    append_le32(bmp, 40u); // DIB header size
    append_le32(bmp, static_cast<std::uint32_t>(width));
    const std::int32_t signed_h = top_down ? -height : height;
    std::uint32_t h_bits = 0;
    std::memcpy(&h_bits, &signed_h, sizeof(h_bits));
    append_le32(bmp, h_bits);
    append_le16(bmp, 1u);  // planes
    append_le16(bmp, 32u); // bpp
    append_le32(bmp, 0u);  // BI_RGB
    append_le32(bmp, pixel_bytes);
    append_le32(bmp, 2835u);
    append_le32(bmp, 2835u);
    append_le32(bmp, 0u);
    append_le32(bmp, 0u);

    for (int row = 0; row < height; ++row) {
        const int y = top_down ? row : (height - 1 - row);
        for (int x = 0; x < width; ++x) {
            const ClassicRgbaColor& c = pixels[static_cast<std::size_t>(y * width + x)];
            bmp.push_back(c.b);
            bmp.push_back(c.g);
            bmp.push_back(c.r);
            bmp.push_back(c.a);
        }
    }
    return bmp;
}

std::vector<std::uint8_t> make_test_tga_32(
    int width,
    int height,
    const std::vector<ClassicRgbaColor>& pixels,
    bool rle,
    bool top_origin) {
    std::vector<std::uint8_t> tga(18u, 0u);
    tga[2] = rle ? 10u : 2u;
    tga[12] = static_cast<std::uint8_t>(width & 0xFF);
    tga[13] = static_cast<std::uint8_t>((width >> 8) & 0xFF);
    tga[14] = static_cast<std::uint8_t>(height & 0xFF);
    tga[15] = static_cast<std::uint8_t>((height >> 8) & 0xFF);
    tga[16] = 32u;
    tga[17] = top_origin ? 0x28u : 0x08u;

    auto ordered_pixel = [&](int idx) -> ClassicRgbaColor {
        const int row = idx / width;
        const int col = idx % width;
        const int y = top_origin ? row : (height - 1 - row);
        return pixels[static_cast<std::size_t>(y * width + col)];
    };

    const int total = width * height;
    if (!rle) {
        for (int i = 0; i < total; ++i) {
            const ClassicRgbaColor c = ordered_pixel(i);
            tga.push_back(c.b);
            tga.push_back(c.g);
            tga.push_back(c.r);
            tga.push_back(c.a);
        }
    } else {
        int i = 0;
        while (i < total) {
            const ClassicRgbaColor c = ordered_pixel(i);
            int run = 1;
            while (i + run < total && run < 128 && ordered_pixel(i + run) == c) {
                ++run;
            }
            tga.push_back(static_cast<std::uint8_t>(0x80u | static_cast<std::uint8_t>(run - 1)));
            tga.push_back(c.b);
            tga.push_back(c.g);
            tga.push_back(c.r);
            tga.push_back(c.a);
            i += run;
        }
    }
    return tga;
}

std::vector<std::uint8_t> make_test_pam_rgba(
    int width,
    int height,
    const std::vector<ClassicRgbaColor>& pixels) {
    const std::string hdr =
        "P7\n"
        "# test PAM\n"
        "WIDTH " + std::to_string(width) + "\n"
        "HEIGHT " + std::to_string(height) + "\n"
        "DEPTH 4\n"
        "MAXVAL 255\n"
        "TUPLTYPE RGB_ALPHA\n"
        "ENDHDR\n";
    std::vector<std::uint8_t> out(hdr.begin(), hdr.end());
    for (const auto& c : pixels) {
        out.push_back(c.r);
        out.push_back(c.g);
        out.push_back(c.b);
        out.push_back(c.a);
    }
    return out;
}

std::vector<std::uint8_t> make_solid_chr_tile_bytes(std::uint8_t color_idx) {
    std::vector<std::uint8_t> bytes(16u, 0u);
    const std::uint8_t p0 = (color_idx & 1u) ? 0xFFu : 0x00u;
    const std::uint8_t p1 = (color_idx & 2u) ? 0xFFu : 0x00u;
    for (std::size_t row = 0; row < 8u; ++row) {
        bytes[row] = p0;
        bytes[8u + row] = p1;
    }
    return bytes;
}

// ---------------------------------------------------------------------------
// Test Groups
// ---------------------------------------------------------------------------

void test_color_and_hex_parsing() {
    const ClassicRgbaColor c{0x12, 0x34, 0x56, 0x78};
    REQUIRE(c.to_rgba32_u32() == 0x78563412u);
    REQUIRE(c.to_argb32_u32() == 0x78123456u);
    REQUIRE(ClassicRgbaColor::from_argb32_u32(0x78123456u) == c);
    REQUIRE(ClassicRgbaColor::from_rgba_u32(0x12345678u) == c);
    REQUIRE(c != ClassicRgbaColor{0x12, 0x34, 0x56, 0xFF});

    const auto hex6 = parse_hex_color("#4c9De3");
    REQUIRE(hex6.has_value());
    REQUIRE(*hex6 == ClassicRgbaColor{0x4C, 0x9D, 0xE3, 0xFF});

    const auto hex8 = parse_hex_color("#10203080");
    REQUIRE(hex8.has_value());
    REQUIRE(*hex8 == ClassicRgbaColor{0x10, 0x20, 0x30, 0x80});

    REQUIRE(!parse_hex_color("").has_value());
    REQUIRE(!parse_hex_color("4C9DE3").has_value());
    REQUIRE(!parse_hex_color("#12345").has_value());
    REQUIRE(!parse_hex_color("#1234567").has_value());
    REQUIRE(!parse_hex_color("#GGGGGG").has_value());

    // Alpha blending
    const ClassicRgbaColor dst{0x00, 0x00, 0xFF, 0xFF};
    const ClassicRgbaColor transparent{0xFF, 0x00, 0x00, 0x00};
    const ClassicRgbaColor opaque_red{0xFF, 0x00, 0x00, 0xFF};
    const ClassicRgbaColor half_red{0xFF, 0x00, 0x00, 0x80};
    REQUIRE(blend_rgba_over(dst, transparent) == dst);
    REQUIRE(blend_rgba_over(dst, opaque_red) == opaque_red);
    REQUIRE(blend_rgba_over(ClassicRgbaColor{0, 0, 0, 0}, half_red) == half_red);
    const ClassicRgbaColor blended = blend_rgba_over(dst, half_red);
    REQUIRE(blended.a == 0xFFu);
    REQUIRE(blended.r >= 127u && blended.r <= 129u);
    REQUIRE(blended.b >= 126u && blended.b <= 128u);
}

void test_surface_operations_and_conversions() {
    ClassicRgbaSurface empty_surf{};
    REQUIRE(empty_surf.empty());
    REQUIRE_THROWS(empty_surf.get_pixel(0, 0));
    REQUIRE_THROWS(empty_surf.row_bytes(0));
    REQUIRE_THROWS(empty_surf.as_argb32_view());
    REQUIRE_THROWS(empty_surf.to_bgra_bytes());
    REQUIRE_THROWS(empty_surf.scaled_integer(2));

    REQUIRE_THROWS(ClassicRgbaSurface::create(0, 4));
    REQUIRE_THROWS(ClassicRgbaSurface::create(4, -1));
    REQUIRE_THROWS(ClassicRgbaSurface::create(4, 4, ClassicPixelFormat::rgba8888, 8)); // stride < width*4
    REQUIRE_THROWS(ClassicRgbaSurface::wrap_external(nullptr, 4, 4, 16, ClassicPixelFormat::bgra8888));

    // Padded stride RGBA surface
    ClassicRgbaSurface surf = ClassicRgbaSurface::create(4, 3, ClassicPixelFormat::rgba8888, 24);
    REQUIRE(!surf.empty());
    REQUIRE(!surf.is_external());
    REQUIRE(surf.stride == 24);
    REQUIRE(surf.stride_pixels() == 6);

    const ClassicRgbaColor c1{0xAA, 0xBB, 0xCC, 0xFF};
    const ClassicRgbaColor c2{0x11, 0x22, 0x33, 0xEE};
    surf.clear(c1);
    REQUIRE(surf.get_pixel(0, 0) == c1);
    REQUIRE(surf.get_pixel(3, 2) == c1);
    surf.set_pixel(2, 1, c2);
    REQUIRE(surf.get_pixel(2, 1) == c2);
    // Out-of-bounds set_pixel is a safe no-op; get_pixel throws.
    surf.set_pixel(-1, 0, c2);
    surf.set_pixel(4, 0, c2);
    REQUIRE_THROWS(surf.get_pixel(-1, 0));
    REQUIRE_THROWS(surf.get_pixel(4, 0));
    REQUIRE_THROWS(surf.get_pixel(0, 3));

    // Top-down & bottom-up BGRA/RGBA export
    const std::vector<std::uint8_t> bgra_top = surf.to_bgra_bytes(false);
    REQUIRE(bgra_top.size() == 4u * 3u * 4u);
    const std::size_t off_2_1 = (1u * 4u + 2u) * 4u;
    REQUIRE(bgra_top[off_2_1 + 0] == c2.b);
    REQUIRE(bgra_top[off_2_1 + 1] == c2.g);
    REQUIRE(bgra_top[off_2_1 + 2] == c2.r);
    REQUIRE(bgra_top[off_2_1 + 3] == c2.a);

    const std::vector<std::uint8_t> rgba_bot = surf.to_rgba_bytes(true);
    // Row 0 of bottom-up is source row 2 (all c1); row 1 is source row 1 (contains c2 at x=2).
    REQUIRE(rgba_bot[0] == c1.r && rgba_bot[1] == c1.g && rgba_bot[2] == c1.b);
    REQUIRE(rgba_bot[off_2_1 + 0] == c2.r && rgba_bot[off_2_1 + 3] == c2.a);

    // Format conversion & Argb32SurfaceView
    REQUIRE_THROWS(surf.as_argb32_view()); // rgba8888 not allowed
    ClassicRgbaSurface bgra_copy = surf.converted(ClassicPixelFormat::bgra8888);
    REQUIRE(bgra_copy.format == ClassicPixelFormat::bgra8888);
    REQUIRE(bgra_copy.get_pixel(2, 1) == c2);
    const Argb32SurfaceView view = bgra_copy.as_argb32_view();
    REQUIRE(view.width == 4 && view.height == 3 && view.stride_pixels == 4);
    REQUIRE(view.pixels[1 * 4 + 2] == c2.to_argb32_u32());

    bgra_copy.convert_in_place(ClassicPixelFormat::rgba8888);
    REQUIRE(bgra_copy.format == ClassicPixelFormat::rgba8888);
    REQUIRE(bgra_copy.get_pixel(2, 1) == c2);

    // Integer scaling
    const ClassicRgbaSurface scaled = surf.scaled_integer(2);
    REQUIRE(scaled.width == 8 && scaled.height == 6);
    REQUIRE(scaled.get_pixel(4, 2) == c2);
    REQUIRE(scaled.get_pixel(5, 3) == c2);
    REQUIRE(scaled.get_pixel(0, 0) == c1);
    REQUIRE_THROWS(surf.scaled_integer(0));
    REQUIRE_THROWS(surf.scaled_integer(7));

    // External buffer wrapping
    std::vector<std::uint32_t> ext_buf(4u * 4u, 0u);
    ClassicRgbaSurface ext = ClassicRgbaSurface::wrap_external(
        ext_buf.data(), 4, 4, 16, ClassicPixelFormat::bgra8888);
    REQUIRE(ext.is_external());
    ext.fill_rect(1, 1, 2, 2, c2, false);
    REQUIRE(ext_buf[1 * 4 + 1] == c2.to_argb32_u32());
    ext.stroke_rect(0, 0, 4, 4, c1, 1);
    REQUIRE(ext.get_pixel(0, 0) == c1);
    REQUIRE(ext.get_pixel(3, 3) == c1);
    REQUIRE(ext.get_pixel(1, 1) == c2);
}

void test_palettes_and_team_kits() {
    const auto& master = nes_master_palette();
    REQUIRE(master.size() == 64u);
    for (const auto& entry : master) {
        REQUIRE(entry.a == 0xFFu);
    }

    const ClassicNesSubpaletteIndices sub{0x0Fu, 0x20u, 0x11u, 0x76u}; // 0x76 masks to 0x36
    const ChrPalette chr_trans = make_chr_palette(sub, true);
    const ChrPalette chr_opaque = make_chr_palette(sub, false);
    REQUIRE((chr_trans[0] >> 24u) == 0x00u);
    REQUIRE((chr_opaque[0] >> 24u) == 0xFFu);
    REQUIRE(ClassicRgbaColor::from_argb32_u32(chr_trans[3]) == master[0x36u]);

    const auto rgba_pal = make_nes_rgba_palette(sub, true);
    REQUIRE(rgba_pal[0].a == 0u);
    REQUIRE(rgba_pal[1] == master[0x20u]);

    for (std::uint8_t tid = 0; tid < classic_team_kit_count; ++tid) {
        const ClassicTeamKit home = default_team_kit(tid, false);
        const ClassicTeamKit away = default_team_kit(tid, true);
        REQUIRE(home.team_id == tid);
        REQUIRE(away.team_id == tid);
        REQUIRE(home.jersey_primary != away.jersey_primary);
        REQUIRE(home.keeper_jersey != away.keeper_jersey);
    }
    REQUIRE_THROWS(default_team_kit(34, false));
    REQUIRE_THROWS(default_team_kit(255, true));

    const ClassicKitColorKeys keys{};
    const ClassicTeamKit kit3 = default_team_kit(3, false);
    const auto field_swap = build_kit_swap_table(keys, kit3, false);
    REQUIRE(field_swap.size() == 4u);
    REQUIRE(field_swap[0].source == keys.jersey_primary && field_swap[0].target == kit3.jersey_primary);
    REQUIRE(field_swap[1].source == keys.jersey_secondary && field_swap[1].target == kit3.jersey_secondary);
    REQUIRE(field_swap[2].source == keys.shorts && field_swap[2].target == kit3.shorts);
    REQUIRE(field_swap[3].source == keys.socks && field_swap[3].target == kit3.socks);

    const auto gk_swap = build_kit_swap_table(keys, kit3, true);
    REQUIRE(gk_swap.size() == 4u);
    REQUIRE(gk_swap[0].source == keys.keeper_jersey && gk_swap[0].target == kit3.keeper_jersey);
    REQUIRE(gk_swap[1].source == keys.keeper_accent && gk_swap[1].target == kit3.keeper_accent);
}

void test_image_decoders_and_malformed_rejection() {
    const std::vector<ClassicRgbaColor> pixels = {
        {0xFF, 0x00, 0x00, 0xFF}, {0x00, 0xFF, 0x00, 0x80},
        {0x00, 0x00, 0xFF, 0xFF}, {0xF0, 0xE0, 0xD0, 0x00},
    };

    // Raw RGBA
    std::vector<std::uint8_t> raw_bytes;
    for (const auto& c : pixels) {
        raw_bytes.push_back(c.r);
        raw_bytes.push_back(c.g);
        raw_bytes.push_back(c.b);
        raw_bytes.push_back(c.a);
    }
    const ClassicRgbaSurface raw_surf = decode_raw_rgba_image(raw_bytes.data(), raw_bytes.size(), 2, 2);
    REQUIRE(raw_surf.width == 2 && raw_surf.height == 2);
    REQUIRE(raw_surf.get_pixel(0, 0) == pixels[0]);
    REQUIRE(raw_surf.get_pixel(1, 0) == pixels[1]);
    REQUIRE(raw_surf.get_pixel(0, 1) == pixels[2]);
    REQUIRE(raw_surf.get_pixel(1, 1) == pixels[3]);
    REQUIRE_THROWS(decode_raw_rgba_image(raw_bytes.data(), raw_bytes.size() - 1, 2, 2));
    REQUIRE_THROWS(decode_raw_rgba_image(nullptr, 16, 2, 2));

    // PNG RGBA with filters 0 (None), 1 (Sub), 2 (Up), 3 (Average)
    for (std::uint8_t filt = 0; filt <= 3; ++filt) {
        const auto png = make_test_png_rgba(2, 2, pixels, filt);
        const ClassicRgbaSurface s = decode_image_bytes(png.data(), png.size(), ClassicImageFormat::auto_detect);
        REQUIRE(s.width == 2 && s.height == 2);
        REQUIRE(s.get_pixel(0, 0) == pixels[0]);
        REQUIRE(s.get_pixel(1, 0) == pixels[1]);
        REQUIRE(s.get_pixel(0, 1) == pixels[2]);
        REQUIRE(s.get_pixel(1, 1) == pixels[3]);
    }

    // PNG Indexed PLTE + tRNS
    const auto png_idx = make_test_png_indexed(2, 2, pixels, {0, 1, 2, 3});
    const ClassicRgbaSurface idx_surf = decode_image_bytes(png_idx.data(), png_idx.size());
    REQUIRE(idx_surf.get_pixel(1, 0) == pixels[1]);
    REQUIRE(idx_surf.get_pixel(1, 1) == pixels[3]);

    // BMP 32bpp bottom-up & top-down
    for (bool top_down : {false, true}) {
        const auto bmp = make_test_bmp_32(2, 2, pixels, top_down);
        const ClassicRgbaSurface s = decode_image_bytes(bmp.data(), bmp.size());
        REQUIRE(s.get_pixel(0, 0) == pixels[0]);
        REQUIRE(s.get_pixel(1, 1) == pixels[3]);
    }

    // TGA 32bpp uncompressed & RLE, bottom & top origin
    for (bool rle : {false, true}) {
        for (bool top_origin : {false, true}) {
            const auto tga = make_test_tga_32(2, 2, pixels, rle, top_origin);
            const ClassicRgbaSurface s = decode_image_bytes(tga.data(), tga.size());
            REQUIRE(s.get_pixel(0, 0) == pixels[0]);
            REQUIRE(s.get_pixel(1, 0) == pixels[1]);
            REQUIRE(s.get_pixel(0, 1) == pixels[2]);
            REQUIRE(s.get_pixel(1, 1) == pixels[3]);
        }
    }

    // PAM P7 RGBA
    const auto pam = make_test_pam_rgba(2, 2, pixels);
    const ClassicRgbaSurface pam_surf = decode_image_bytes(pam.data(), pam.size());
    REQUIRE(pam_surf.get_pixel(0, 0) == pixels[0]);
    REQUIRE(pam_surf.get_pixel(1, 1) == pixels[3]);

    // Malformed image rejections
    REQUIRE_THROWS(decode_image_bytes(nullptr, 0));
    const std::vector<std::uint8_t> junk = {0x01, 0x02, 0x03, 0x04, 0x05};
    REQUIRE_THROWS(decode_image_bytes(junk.data(), junk.size()));

    // Corrupt PNG CRC
    auto bad_crc_png = make_test_png_rgba(2, 2, pixels);
    bad_crc_png[20] ^= 0xFFu;
    REQUIRE_THROWS(decode_image_bytes(bad_crc_png.data(), bad_crc_png.size(), ClassicImageFormat::png));

    // Truncated PNG
    auto trunc_png = make_test_png_rgba(2, 2, pixels);
    trunc_png.resize(24);
    REQUIRE_THROWS(decode_image_bytes(trunc_png.data(), trunc_png.size(), ClassicImageFormat::png));

    // Truncated BMP
    auto trunc_bmp = make_test_bmp_32(2, 2, pixels, false);
    trunc_bmp.resize(58);
    REQUIRE_THROWS(decode_image_bytes(trunc_bmp.data(), trunc_bmp.size(), ClassicImageFormat::bmp));

    // Truncated TGA
    auto trunc_tga = make_test_tga_32(2, 2, pixels, false, true);
    trunc_tga.resize(20);
    REQUIRE_THROWS(decode_image_bytes(trunc_tga.data(), trunc_tga.size(), ClassicImageFormat::tga));

    // Malformed PAM (bad MAXVAL)
    const std::string bad_pam = "P7\nWIDTH 1\nHEIGHT 1\nDEPTH 4\nMAXVAL 65535\nENDHDR\nABCD";
    REQUIRE_THROWS(decode_image_bytes(
        reinterpret_cast<const std::uint8_t*>(bad_pam.data()),
        bad_pam.size(),
        ClassicImageFormat::pam));
}

void test_manifest_parsing_and_malformed_rejection() {
    // 8x4 test sheet where left 4x4 uses kit jersey_primary key and right 4x4 is solid magenta
    const ClassicKitColorKeys custom_keys{
        {0x01, 0x02, 0x03, 0xFF},
        {0x04, 0x05, 0x06, 0xFF},
        {0x07, 0x08, 0x09, 0xFF},
        {0x0A, 0x0B, 0x0C, 0xFF},
        {0x0D, 0x0E, 0x0F, 0xFF},
        {0x10, 0x11, 0x12, 0xFF},
    };
    const ClassicRgbaColor magenta{0xFF, 0x00, 0xFF, 0xFF};
    std::vector<ClassicRgbaColor> sheet_pixels(8u * 4u, custom_keys.jersey_primary);
    for (int y = 0; y < 4; ++y) {
        for (int x = 4; x < 8; ++x) {
            sheet_pixels[static_cast<std::size_t>(y * 8 + x)] = magenta;
        }
    }

    ClassicVirtualFileMap vfiles;
    vfiles["atlas.png"] = make_test_png_rgba(8, 4, sheet_pixels);
    vfiles["ball.pam"] = make_test_pam_rgba(2, 2, std::vector<ClassicRgbaColor>(4u, {0xEE, 0xDD, 0xCC, 0xFF}));

    const std::string valid_json = R"({
        "format_version": 1,
        "pack_name": "UnitTestPack",
        "author": "QA",
        "tile_size": 16,
        "default_scale": 2,
        "kit_keys": {
            "jersey_primary": "#010203",
            "jersey_secondary": "#040506",
            "shorts": "#070809",
            "socks": "#0A0B0C",
            "keeper_jersey": "#0D0E0F",
            "keeper_accent": "#101112"
        },
        "sheets": {
            "main": "atlas.png"
        },
        "team_palettes": {
            "2": {
                "home": { "jersey_primary": "#112233", "shorts": "#445566" },
                "away": { "jersey_primary": "#778899" }
            }
        },
        "sprites": {
            "player_run_0": {
                "sheet": "main",
                "x": 0, "y": 0, "w": 4, "h": 4,
                "anchor_x": 0, "anchor_y": 0,
                "palette_swap": true
            },
            "badge_raw": {
                "sheet": "main",
                "x": 4, "y": 0, "w": 4, "h": 4,
                "palette_swap": false
            },
            "ball_spin_0": {
                "image": "ball.pam",
                "x": 0, "y": 0, "w": 2, "h": 2
            }
        },
        "chr_metasprites": {
            "player_shot": {
                "width": 8,
                "height": 8,
                "anchor_x": 4,
                "anchor_y": 4,
                "slices": [
                    { "tile": 0, "dx": 0, "dy": 0, "palette": 0, "flip_x": false, "behind_bg": false }
                ]
            }
        }
    })";

    const ClassicSpritePackManifest manifest = parse_sprite_pack_manifest_memory(valid_json, vfiles);
    REQUIRE(manifest.format_version == 1);
    REQUIRE(manifest.pack_name == "UnitTestPack");
    REQUIRE(manifest.author == "QA");
    REQUIRE(manifest.tile_size == 16);
    REQUIRE(manifest.default_scale == 2);
    REQUIRE(manifest.kit_keys.jersey_primary == custom_keys.jersey_primary);
    REQUIRE(manifest.sheets.size() == 2u); // "main" + inline "__inline__:ball_spin_0"
    REQUIRE(manifest.sprites.size() == 3u);
    REQUIRE(manifest.chr_metasprites.size() == 1u);
    REQUIRE(manifest.custom_home_kits[2].has_value());
    REQUIRE(manifest.custom_home_kits[2]->jersey_primary == ClassicRgbaColor{0x11, 0x22, 0x33, 0xFF});
    REQUIRE(manifest.custom_home_kits[2]->shorts == ClassicRgbaColor{0x44, 0x55, 0x66, 0xFF});
    REQUIRE(manifest.custom_away_kits[2].has_value());
    REQUIRE(manifest.custom_away_kits[2]->jersey_primary == ClassicRgbaColor{0x77, 0x88, 0x99, 0xFF});

    // Disk manifest round-trip via load_manifest_file
    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "agy-scratch-sprite-pack-test-tmp";
    std::filesystem::create_directories(tmp_dir);
    {
        std::ofstream f_img(tmp_dir / "atlas.png", std::ios::binary);
        f_img.write(reinterpret_cast<const char*>(vfiles["atlas.png"].data()),
                    static_cast<std::streamsize>(vfiles["atlas.png"].size()));
        std::ofstream f_ball(tmp_dir / "ball.pam", std::ios::binary);
        f_ball.write(reinterpret_cast<const char*>(vfiles["ball.pam"].data()),
                     static_cast<std::streamsize>(vfiles["ball.pam"].size()));
        std::ofstream f_json(tmp_dir / "manifest.json", std::ios::binary);
        f_json << valid_json;
    }

    ClassicSpritePackRenderer disk_renderer;
    disk_renderer.load_manifest_file(tmp_dir / "manifest.json");
    REQUIRE(disk_renderer.pack_name().has_value());
    REQUIRE(*disk_renderer.pack_name() == "UnitTestPack");
    REQUIRE(disk_renderer.external_sprite_count() == 3u);
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);

    // Malformed manifest rejections
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("[]", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"a\":1} trailing", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"a\":1, \"a\":2}", vfiles)); // duplicate key
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"format_version\": 2}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"tile_size\": 0}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"default_scale\": 7}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"kit_keys\": {\"shorts\": \"not-hex\"}}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"team_palettes\": {\"34\": {\"home\": {}}}}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"team_palettes\": {\"abc\": {\"home\": {}}}}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"sheets\": {\"m\": \"missing.png\"}}", vfiles));
    // Unknown sheet reference
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory(
        R"({"sprites": {"x": {"sheet": "nope", "x": 0, "y": 0, "w": 1, "h": 1}}})", vfiles));
    // Sprite rect out of sheet bounds
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory(
        R"({"sheets": {"m": "atlas.png"}, "sprites": {"x": {"sheet": "m", "x": 6, "y": 0, "w": 4, "h": 4}}})", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory(
        R"({"sheets": {"m": "atlas.png"}, "sprites": {"x": {"sheet": "m", "x": -1, "y": 0, "w": 2, "h": 2}}})", vfiles));
    // Invalid CHR metasprite slice
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory(
        R"({"chr_metasprites": {"s": {"slices": [{"tile": -1}]}}})", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory(
        R"({"chr_metasprites": {"s": {"slices": [{"tile": 0, "palette": 4}]}}})", vfiles));

    // Deep nesting guard (> 64)
    std::string deep_json(70, '[');
    deep_json += std::string(70, ']');
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory(deep_json, vfiles));

    // Atomic load failure: existing manifest remains intact
    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(valid_json, vfiles);
    REQUIRE(renderer.pack_name().value_or("") == "UnitTestPack");
    REQUIRE_THROWS(renderer.load_manifest_memory("{\"format_version\": 99}", vfiles));
    REQUIRE(renderer.pack_name().value_or("") == "UnitTestPack");
    REQUIRE(renderer.external_sprite_count() == 3u);
}

void test_resolution_priority_overrides_and_blitting() {
    ClassicSpritePackRenderer renderer;
    REQUIRE(!renderer.pack_name().has_value());
    REQUIRE(renderer.external_sprite_count() == 0u);
    REQUIRE(renderer.chr_tile_count() == 0u);
    REQUIRE(renderer.resolve_sprite_source("player_run_0") == ClassicSpriteSourceKind::procedural_fallback);

    // Load 2 CHR tiles: tile 0 solid index 1, tile 1 solid index 2
    std::vector<std::uint8_t> chr_bytes = make_solid_chr_tile_bytes(1u);
    const auto tile1 = make_solid_chr_tile_bytes(2u);
    chr_bytes.insert(chr_bytes.end(), tile1.begin(), tile1.end());
    renderer.load_chr_bytes(chr_bytes.data(), chr_bytes.size());
    REQUIRE(renderer.chr_tile_count() == 2u);

    ClassicChrSprite chr_sprite;
    chr_sprite.width = 8;
    chr_sprite.height = 16;
    chr_sprite.anchor_x = 0;
    chr_sprite.anchor_y = 0;
    chr_sprite.slices.push_back(ClassicOamSlice::from_oam_attributes(0u, 0, 0, 0x00u, true));
    renderer.register_chr_sprite("player_run_0", chr_sprite);
    REQUIRE(renderer.has_chr_sprite("player_run_0"));
    REQUIRE(renderer.resolve_sprite_source("player_run_0") == ClassicSpriteSourceKind::chr_rom);

    // Also verify iNES CHR-ROM loading (16-byte header + 16KB PRG + 8KB CHR)
    std::vector<std::uint8_t> ines(16u + 16384u + 8192u, 0u);
    ines[0] = 'N';
    ines[1] = 'E';
    ines[2] = 'S';
    ines[3] = 0x1Au;
    ines[4] = 1u; // 1 x 16KB PRG
    ines[5] = 1u; // 1 x 8KB CHR (512 tiles)
    std::memcpy(ines.data() + 16u + 16384u, chr_bytes.data(), chr_bytes.size());
    ClassicSpritePackRenderer ines_renderer;
    ines_renderer.load_ines_chr_rom(ines.data(), ines.size());
    REQUIRE(ines_renderer.chr_tile_count() == 512u);

    // Verify 8x16 vertical flip swaps top and bottom tiles and behind_bg respects bg_opaque_mask
    ClassicRgbaSurface chr_surf = ClassicRgbaSurface::create(16, 16);
    std::array<ChrPalette, 4> test_pals{};
    test_pals[0] = {0x00000000u, 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu};
    std::vector<ClassicOamSlice> tall_slices = {
        ClassicOamSlice::from_oam_attributes(0u, 0, 0, 0x20u, true), // behind_bg = true, tall_8x16 = true
    };
    std::vector<std::uint8_t> bg_mask(16u * 16u, 0u);
    bg_mask[0] = 1u; // mask out pixel (0, 0)

    renderer.blit_chr_metasprite(chr_surf, tall_slices, 0, 0, 8, false, true, 1, &test_pals, &bg_mask);
    // Vertically flipped 8x16: tile 1 (green) is on top (y=0..7), tile 0 (red) is on bottom (y=8..15).
    REQUIRE(chr_surf.get_pixel(0, 0) == ClassicRgbaColor{0, 0, 0, 0}); // masked by bg_opaque_mask
    REQUIRE(chr_surf.get_pixel(1, 0) == ClassicRgbaColor{0x00, 0xFF, 0x00, 0xFF});
    REQUIRE(chr_surf.get_pixel(0, 8) == ClassicRgbaColor{0xFF, 0x00, 0x00, 0xFF});

    // Atomic error on invalid slice leaves surface untouched
    const std::vector<std::uint8_t> before_bytes = chr_surf.pixels;
    std::vector<ClassicOamSlice> bad_slices = {
        ClassicOamSlice::from_oam_attributes(0u, 0, 0, 0x00u, false),
        ClassicOamSlice::from_oam_attributes(99u, 0, 0, 0x00u, false), // out of range
    };
    REQUIRE_THROWS(renderer.blit_chr_metasprite(chr_surf, bad_slices, 0, 0, 8));
    REQUIRE(chr_surf.pixels == before_bytes);

    // Load external pack overriding player_run_0 -> priority becomes external_pack
    const ClassicKitColorKeys keys{};
    ClassicVirtualFileMap vfiles;
    vfiles["p.png"] = make_test_png_rgba(4, 4, std::vector<ClassicRgbaColor>(16u, keys.jersey_primary));
    const std::string pack_json = R"({
        "format_version": 1,
        "pack_name": "OverridePack",
        "sheets": { "s": "p.png" },
        "team_palettes": {
            "5": { "home": { "jersey_primary": "#123456" } }
        },
        "sprites": {
            "player_run_0": {
                "sheet": "s", "x": 0, "y": 0, "w": 4, "h": 4,
                "anchor_x": 0, "anchor_y": 0, "palette_swap": true
            }
        }
    })";
    renderer.load_manifest_memory(pack_json, vfiles);
    REQUIRE(renderer.has_external_sprite("player_run_0"));
    REQUIRE(renderer.resolve_sprite_source("player_run_0") == ClassicSpriteSourceKind::external_pack);

    // Kit override hierarchy: renderer custom > manifest team_palettes > default
    REQUIRE(renderer.team_kit(5, false).jersey_primary == ClassicRgbaColor{0x12, 0x34, 0x56, 0xFF});
    ClassicTeamKit custom_kit = default_team_kit(5, false);
    custom_kit.jersey_primary = ClassicRgbaColor{0xAA, 0x55, 0x22, 0xFF};
    renderer.set_custom_team_kit(5, false, custom_kit);
    REQUIRE(renderer.team_kit(5, false).jersey_primary == ClassicRgbaColor{0xAA, 0x55, 0x22, 0xFF});

    // Draw external sprite with kit swap
    ClassicRgbaSurface draw_surf = ClassicRgbaSurface::create(16, 16);
    renderer.draw_sprite(draw_surf, "player_run_0", 2, 2, false, false, 2, 5, false, false);
    REQUIRE(draw_surf.get_pixel(2, 2) == ClassicRgbaColor{0xAA, 0x55, 0x22, 0xFF});
    REQUIRE(draw_surf.get_pixel(9, 9) == ClassicRgbaColor{0xAA, 0x55, 0x22, 0xFF});
    REQUIRE(draw_surf.get_pixel(10, 10) == ClassicRgbaColor{0, 0, 0, 0});

    // Clearing external pack falls back to CHR, clearing CHR falls back to procedural
    renderer.clear_external_pack();
    REQUIRE(renderer.resolve_sprite_source("player_run_0") == ClassicSpriteSourceKind::chr_rom);
    renderer.clear_chr_tiles();
    REQUIRE(renderer.resolve_sprite_source("player_run_0") == ClassicSpriteSourceKind::procedural_fallback);

    // Procedural fallback draws non-empty pixels for players, ball, portraits, action cards
    ClassicRgbaSurface proc_surf = ClassicRgbaSurface::create(64, 64);
    renderer.draw_sprite(proc_surf, "player_run_0", 32, 32, false, false, 1, 0, false, false);
    renderer.draw_portrait(proc_surf, 10, 0, 0, 1, 0, false, false);
    renderer.draw_action_card(proc_surf, "shot", 36, 0, 1, false);
    bool any_nonzero = false;
    for (std::uint8_t b : proc_surf.pixels) {
        if (b != 0u) {
            any_nonzero = true;
            break;
        }
    }
    REQUIRE(any_nonzero);

    // Team kit bounds validation
    renderer.set_team_kits(0, 33, true);
    REQUIRE(renderer.home_team_id() == 0);
    REQUIRE(renderer.away_team_id() == 33);
    REQUIRE(renderer.away_uses_alternate_kit());
    REQUIRE_THROWS(renderer.set_team_kits(34, 0, false));
    REQUIRE_THROWS(renderer.set_custom_team_kit(34, false, custom_kit));
    REQUIRE_THROWS(renderer.register_chr_sprite("", chr_sprite));
}

void test_viewport_and_scene_rendering() {
    ClassicViewportSpec spec43{};
    spec43.aspect = ClassicViewportAspect::aspect_4_3;
    spec43.camera_mode = ClassicCameraMode::fit_pitch;
    spec43.render_scale = 1;
    const ClassicPitchViewport vp43 = ClassicPitchViewport::create(spec43);
    REQUIRE(vp43.canvas_width == classic_base_width_4_3);
    REQUIRE(vp43.canvas_height == classic_base_height);
    REQUIRE(vp43.pitch_w == 240);
    REQUIRE(vp43.pitch_h == 144);

    const ClassicScreenPoint tl = vp43.project_byte(classic_pitch_min_x, classic_pitch_min_y);
    const ClassicScreenPoint br = vp43.project_byte(classic_pitch_max_x + 1, classic_pitch_max_y + 1);
    REQUIRE(tl.visible && br.visible);
    REQUIRE(tl.x == vp43.pitch_x && tl.y == vp43.pitch_y);
    REQUIRE(br.x == vp43.pitch_x + vp43.pitch_w && br.y == vp43.pitch_y + vp43.pitch_h);

    ClassicViewportSpec spec169{};
    spec169.aspect = ClassicViewportAspect::aspect_16_9;
    spec169.camera_mode = ClassicCameraMode::follow_ball;
    spec169.render_scale = 2;
    const ClassicPitchViewport vp169 = ClassicPitchViewport::create(spec169);
    REQUIRE(vp169.canvas_width == classic_base_width_16_9 * 2);
    REQUIRE(vp169.canvas_height == classic_base_height * 2);

    // 4:3 follow_ball camera scrolls between left and right focus
    ClassicViewportSpec follow43{};
    follow43.aspect = ClassicViewportAspect::aspect_4_3;
    follow43.camera_mode = ClassicCameraMode::follow_ball;
    follow43.render_scale = 1;
    const ClassicPitchViewport vp_left = ClassicPitchViewport::create(follow43, static_cast<std::uint16_t>(50u << 8u));
    const ClassicPitchViewport vp_right = ClassicPitchViewport::create(follow43, static_cast<std::uint16_t>(200u << 8u));
    REQUIRE(vp_left.world_origin_x > vp_right.world_origin_x);

    ClassicViewportSpec bad_spec{};
    bad_spec.render_scale = 0;
    REQUIRE_THROWS(ClassicPitchViewport::create(bad_spec));

    // Pitch + opaque mask + full match frame rendering
    ClassicSpritePackRenderer renderer;
    ClassicRgbaSurface frame = renderer.create_surface_for_viewport(spec43);
    REQUIRE(frame.width == classic_base_width_4_3 && frame.height == classic_base_height);

    std::vector<std::uint8_t> mask;
    renderer.render_pitch(frame, vp43, &mask);
    REQUIRE(mask.size() == static_cast<std::size_t>(frame.width) * static_cast<std::size_t>(frame.height));
    const std::size_t masked_pixels = static_cast<std::size_t>(std::count(mask.begin(), mask.end(), std::uint8_t{1u}));
    REQUIRE(masked_pixels > 0u);

    MatchRuntimeState state{};
    state.session.current.clock.remaining = 45;
    state.session.current.field.ball_owner = 10;
    state.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(128u << 8u);
    state.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    state.session.current.field.motion[field_motion_index(12)].x = static_cast<std::uint16_t>(150u << 8u);
    state.session.current.field.motion[field_motion_index(12)].y = static_cast<std::uint16_t>(120u << 8u);

    renderer.render_match_frame(frame, state, spec43, 1);

    // RTL HUD mode
    ClassicViewportSpec rtl_spec = spec43;
    rtl_spec.rtl_hud = true;
    ClassicRgbaSurface rtl_frame = renderer.create_surface_for_viewport(rtl_spec);
    renderer.render_match_frame(rtl_frame, state, rtl_spec, 2);
    REQUIRE(rtl_frame.pixels != frame.pixels);

    // Mismatched surface size throws
    ClassicRgbaSurface wrong_size = ClassicRgbaSurface::create(32, 32);
    REQUIRE_THROWS(renderer.render_match_frame(wrong_size, state, spec43, 0));
}

void test_animation_clips_manifest_and_frame_resolution() {
    ClassicVirtualFileMap vfiles;
    std::vector<ClassicRgbaColor> sheet_pixels(8u * 4u, ClassicRgbaColor{0x20, 0x80, 0xE0, 0xFF});
    for (int y = 0; y < 4; ++y) {
        for (int x = 4; x < 8; ++x) {
            sheet_pixels[static_cast<std::size_t>(y * 8 + x)] = ClassicRgbaColor{0xFA, 0xCE, 0x5F, 0xFF};
        }
    }
    vfiles["atlas.png"] = make_test_png_rgba(8, 4, sheet_pixels);

    const std::string json = R"({
        "format_version": 1,
        "pack_name": "AnimatedPack",
        "sheets": { "main": "atlas.png" },
        "sprites": {
            "dribble_0": { "sheet": "main", "x": 0, "y": 0, "w": 2, "h": 2, "palette_swap": false },
            "dribble_1": { "sheet": "main", "x": 4, "y": 0, "w": 2, "h": 2, "palette_swap": false },
            "celebrate_0": { "sheet": "main", "x": 0, "y": 0, "w": 2, "h": 2, "palette_swap": false },
            "celebrate_1": { "sheet": "main", "x": 4, "y": 0, "w": 2, "h": 2, "palette_swap": false }
        },
        "animations": {
            "dribble": {
                "frames": ["dribble_0", "dribble_1"],
                "frame_duration_ms": 80,
                "loop": true
            },
            "celebrate": {
                "frames": ["celebrate_0", "celebrate_1"],
                "frame_duration_ms": 100,
                "loop": false
            }
        }
    })";

    const ClassicSpritePackManifest manifest = parse_sprite_pack_manifest_memory(json, vfiles);
    REQUIRE(manifest.animations.size() == 2u);
    REQUIRE(resolve_sprite_animation_frame(&manifest, "dribble", 0u, "fallback") == "dribble_0");
    REQUIRE(resolve_sprite_animation_frame(&manifest, "dribble", 80u, "fallback") == "dribble_1");
    REQUIRE(resolve_sprite_animation_frame(&manifest, "dribble", 160u, "fallback") == "dribble_0");
    REQUIRE(resolve_sprite_animation_frame(&manifest, "celebrate", 500u, "fallback") == "celebrate_1");
    REQUIRE(resolve_sprite_animation_frame(&manifest, "missing_clip", 50u, "fallback") == "fallback");

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(json, vfiles);
    REQUIRE(renderer.has_animation_clip("dribble"));
    REQUIRE(!renderer.has_animation_clip("nonexistent"));
    REQUIRE(renderer.resolve_animation_frame("dribble", 80u, "fallback") == "dribble_1");

    MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.ball_x = 128u;
    st.session.current.field.ball_y = 128u;
    st.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, false};
    ClassicRgbaSurface surf0 = renderer.create_surface_for_viewport(spec);
    ClassicRgbaSurface surf1 = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(surf0, st, spec, 0u);
    renderer.render_match_frame(surf1, st, spec, 5u);
    REQUIRE(surf0.pixels != surf1.pixels);

    // Malformed animations rejections
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"animations\": []}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"animations\": {\"run\": {\"frames\": []}}}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"animations\": {\"run\": {\"frames\": [\"\"]}}}", vfiles));
    REQUIRE_THROWS(parse_sprite_pack_manifest_memory("{\"animations\": {\"run\": {\"frames\": [\"a\"], \"frame_duration_ms\": 0}}}", vfiles));
}

void test_wave_d_actor_overrides_facing_ball_spin_and_atomic_reload() {
    ClassicVirtualFileMap vfiles;
    // 16x4 RGBA sheet: 4 4x4 tiles with distinct asymmetric halves for directional flip testing.
    std::vector<ClassicRgbaColor> sheet_pixels(16u * 4u, ClassicRgbaColor{0x00, 0x00, 0x00, 0xFF});
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            // Tile 0 (x=0..3): asymmetric left red, right cyan
            sheet_pixels[static_cast<std::size_t>(y * 16 + x)] =
                (x < 2) ? ClassicRgbaColor{0xE8, 0x30, 0x30, 0xFF} : ClassicRgbaColor{0x20, 0xE0, 0xE8, 0xFF};
            // Tile 1 (x=4..7): gold
            sheet_pixels[static_cast<std::size_t>(y * 16 + (x + 4))] = ClassicRgbaColor{0xFA, 0xCE, 0x5F, 0xFF};
            // Tile 2 (x=8..11): green ball frame 0
            sheet_pixels[static_cast<std::size_t>(y * 16 + (x + 8))] = ClassicRgbaColor{0x30, 0xD8, 0x50, 0xFF};
            // Tile 3 (x=12..15): magenta ball frame 1
            sheet_pixels[static_cast<std::size_t>(y * 16 + (x + 12))] = ClassicRgbaColor{0xE0, 0x40, 0xD0, 0xFF};
        }
    }
    vfiles["atlas.png"] = make_test_png_rgba(16, 4, sheet_pixels);

    const std::string json = R"({
        "format_version": 1,
        "pack_name": "WaveDActorPack",
        "sheets": { "main": "atlas.png" },
        "sprites": {
            "a10_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "a10_1": { "sheet": "main", "x": 4, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "g_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "g_1": { "sheet": "main", "x": 4, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "actor_10_kick": { "sheet": "main", "x": 4, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "actor_10_player_tackle": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "b_0": { "sheet": "main", "x": 8, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "b_1": { "sheet": "main", "x": 12, "y": 0, "w": 4, "h": 4, "palette_swap": false }
        },
        "animations": {
            "actor_10_dribble": { "frames": ["a10_0", "a10_1"], "frame_duration_ms": 80, "loop": true },
            "dribble": { "frames": ["g_0", "g_1"], "frame_duration_ms": 80, "loop": true },
            "run": { "frames": ["g_0", "g_1"], "frame_duration_ms": 80, "loop": true },
            "ball_spin": { "frames": ["b_0", "b_1"], "frame_duration_ms": 64, "loop": true }
        }
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(json, vfiles);

    // 1. Priority: actor_<id>_<clip> -> actor_<id> static -> <clip> -> fallback_key
    REQUIRE(renderer.has_actor_animation_override(10u, "dribble", "player_run_0"));
    REQUIRE(!renderer.has_actor_animation_override(9u, "dribble", "player_run_0"));
    REQUIRE(renderer.resolve_actor_animation_frame(10u, "dribble", 0u, "player_run_0") == "a10_0");
    REQUIRE(renderer.resolve_actor_animation_frame(10u, "dribble", 80u, "player_run_0") == "a10_1");
    REQUIRE(renderer.resolve_actor_animation_frame(9u, "dribble", 80u, "player_run_0") == "g_1");
    REQUIRE(renderer.resolve_actor_animation_frame(10u, "kick", 0u, "player_shot") == "actor_10_kick");
    REQUIRE(renderer.resolve_actor_animation_frame(10u, "tackle", 0u, "player_tackle") == "actor_10_player_tackle");
    REQUIRE(renderer.resolve_actor_animation_frame(7u, "missing", 0u, "player_shot") == "player_shot");

    // 2. Directional flip_x from target_cell + ball_spin sync in render_match_frame
    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, false};
    MatchRuntimeState st_right{};
    st_right.session.current.field.ball_owner = 10u;
    st_right.session.current.field.ball_x = 128u;
    st_right.session.current.field.ball_y = 128u;
    st_right.session.current.field.motion[field_motion_index(9)].x = static_cast<std::uint16_t>(140u << 8u);
    st_right.session.current.field.motion[field_motion_index(9)].y = static_cast<std::uint16_t>(120u << 8u);
    st_right.session.current.field.motion[field_motion_index(9)].target_cell = 200u; // target_x = 180 > 140 (right)

    MatchRuntimeState st_left = st_right;
    st_left.session.current.field.motion[field_motion_index(9)].target_cell = 60u; // target_x = 92 < 140 (left)

    ClassicRgbaSurface surf_right = renderer.create_surface_for_viewport(spec);
    ClassicRgbaSurface surf_left = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(surf_right, st_right, spec, 0u);
    renderer.render_match_frame(surf_left, st_left, spec, 0u);
    REQUIRE(surf_right.pixels != surf_left.pixels);

    // Ball-spin animation advances between anim_tick 0 (0ms -> b_0) and anim_tick 4 (64ms -> b_1)
    ClassicRgbaSurface surf_ball0 = renderer.create_surface_for_viewport(spec);
    ClassicRgbaSurface surf_ball1 = renderer.create_surface_for_viewport(spec);
    st_right.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(128u << 8u);
    st_right.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    renderer.render_match_frame(surf_ball0, st_right, spec, 0u);
    renderer.render_match_frame(surf_ball1, st_right, spec, 4u);
    REQUIRE(surf_ball0.pixels != surf_ball1.pixels);

    // 3. Atomic reload + rollback preserving old pack byte-for-byte on error + trilingual labels
    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_wave_d_atomic_reload_tests";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir, ec);

    const std::filesystem::path raw_path = tmp_dir / "sheet.raw";
    {
        std::ofstream raw_out(raw_path, std::ios::binary);
        std::vector<std::uint8_t> raw(4u * 4u * 4u, 0xFFu);
        raw_out.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
    }
    const std::filesystem::path manifest_path = tmp_dir / "manifest.json";
    auto write_manifest = [&](const std::string& content) {
        std::ofstream out(manifest_path, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    };

    write_manifest(R"({
        "format_version": 1,
        "pack_name": "WaveD_V1",
        "sheets": { "main": { "image": "sheet.raw", "format": "raw_rgba", "width": 4, "height": 4 } },
        "sprites": { "hero_v1": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false } }
    })");

    ClassicSpritePackRenderer disk_renderer;
    std::string err;
    REQUIRE(disk_renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    REQUIRE(err.empty());
    REQUIRE(disk_renderer.pack_name().value_or("") == "WaveD_V1");
    REQUIRE(disk_renderer.has_external_sprite("hero_v1"));

    write_manifest(R"({
        "format_version": 1,
        "pack_name": "WaveD_V2",
        "sheets": { "main": { "image": "sheet.raw", "format": "raw_rgba", "width": 4, "height": 4 } },
        "sprites": { "hero_v2": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false } }
    })");
    REQUIRE(disk_renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    REQUIRE(disk_renderer.pack_name().value_or("") == "WaveD_V2");
    REQUIRE(disk_renderer.has_external_sprite("hero_v2"));
    REQUIRE(!disk_renderer.has_external_sprite("hero_v1"));

    // Malformed JSON must fail cleanly AND keep WaveD_V2 untouched
    write_manifest("{ invalid_json: [ ");
    REQUIRE(!disk_renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    REQUIRE(!err.empty());
    REQUIRE(disk_renderer.pack_name().value_or("") == "WaveD_V2");
    REQUIRE(disk_renderer.has_external_sprite("hero_v2"));

    // Missing or empty path also leaves WaveD_V2 untouched
    REQUIRE(!disk_renderer.try_reload_manifest_file_atomic(tmp_dir / "nonexistent.json", &err));
    REQUIRE(disk_renderer.pack_name().value_or("") == "WaveD_V2");
    REQUIRE(!disk_renderer.try_reload_manifest_file_atomic(std::filesystem::path{}, &err));
    REQUIRE(disk_renderer.pack_name().value_or("") == "WaveD_V2");

    for (const ClassicLanguage lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
        REQUIRE(!classic_sprite_pack_reload_toast_label(true, lang).empty());
        REQUIRE(!classic_sprite_pack_reload_toast_label(false, lang).empty());
    }

    std::filesystem::remove_all(tmp_dir, ec);
}

void test_sprint13_wave_a_portrait_action_clips_and_reload_counters() {
    ClassicVirtualFileMap vfiles;
    std::vector<ClassicRgbaColor> sheet_pixels(24u * 4u, ClassicRgbaColor{0x00, 0x00, 0x00, 0xFF});
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            sheet_pixels[static_cast<std::size_t>(y * 24 + (x + 0))] = ClassicRgbaColor{0xFA, 0x40, 0x30, 0xFF};  // tile 0: fire 0
            sheet_pixels[static_cast<std::size_t>(y * 24 + (x + 4))] = ClassicRgbaColor{0xFA, 0xE0, 0x30, 0xFF};  // tile 1: fire 1
            sheet_pixels[static_cast<std::size_t>(y * 24 + (x + 8))] = ClassicRgbaColor{0x30, 0xA0, 0xFA, 0xFF};  // tile 2: actor 10 base
            sheet_pixels[static_cast<std::size_t>(y * 24 + (x + 12))] = ClassicRgbaColor{0x40, 0xE8, 0x60, 0xFF}; // tile 3: happy 0
            sheet_pixels[static_cast<std::size_t>(y * 24 + (x + 16))] = ClassicRgbaColor{0xD0, 0x50, 0xE8, 0xFF}; // tile 4: shot 0
            sheet_pixels[static_cast<std::size_t>(y * 24 + (x + 20))] = ClassicRgbaColor{0xF0, 0xF0, 0xF0, 0xFF}; // tile 5: shot 1
        }
    }
    vfiles["atlas.png"] = make_test_png_rgba(24, 4, sheet_pixels);

    const std::string json = R"({
        "format_version": 1,
        "pack_name": "Sprint13WaveAPack",
        "sheets": { "main": "atlas.png" },
        "sprites": {
            "p_fire_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "p_fire_1": { "sheet": "main", "x": 4, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "portrait_actor_10": { "sheet": "main", "x": 8, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "p_happy_0": { "sheet": "main", "x": 12, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "ac_shot_0": { "sheet": "main", "x": 16, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "ac_shot_1": { "sheet": "main", "x": 20, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "action_card_pass": { "sheet": "main", "x": 8, "y": 0, "w": 4, "h": 4, "palette_swap": false }
        },
        "animations": {
            "portrait_actor_10_fire": { "frames": ["p_fire_0", "p_fire_1"], "frame_duration_ms": 50, "loop": true },
            "portrait_happy": { "frames": ["p_happy_0"], "frame_duration_ms": 50, "loop": true },
            "action_shot": { "frames": ["ac_shot_0", "ac_shot_1"], "frame_duration_ms": 60, "loop": true }
        }
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(json, vfiles);

    // Portrait priority: portrait_actor_<id>_<expr> -> portrait_actor_<id> -> portrait_<expr> -> procedural fallback
    REQUIRE(renderer.resolve_portrait_frame(10u, "fire", 0u) == "p_fire_0");
    REQUIRE(renderer.resolve_portrait_frame(10u, "fire", 50u) == "p_fire_1");
    REQUIRE(renderer.resolve_portrait_frame(10u, "happy", 0u) == "portrait_actor_10");
    REQUIRE(renderer.resolve_portrait_frame(7u, "happy", 0u) == "p_happy_0");
    REQUIRE(renderer.resolve_portrait_frame(7u, "sad", 0u) == "portrait_actor_7");

    ClassicRgbaSurface port_a = ClassicRgbaSurface::create(24, 24);
    ClassicRgbaSurface port_b = ClassicRgbaSurface::create(24, 24);
    renderer.draw_portrait(port_a, 10u, 0, 0, 1, 0, false, false, "fire", 0u);
    renderer.draw_portrait(port_b, 10u, 0, 0, 1, 0, false, false, "fire", 50u);
    REQUIRE(port_a.pixels != port_b.pixels);

    // Action-card priority: action_<key> -> action_card_<key> -> procedural fallback
    REQUIRE(renderer.resolve_action_card_frame("shot", 0u) == "ac_shot_0");
    REQUIRE(renderer.resolve_action_card_frame("action_card_shot", 60u) == "ac_shot_1");
    REQUIRE(renderer.resolve_action_card_frame("pass", 0u) == "action_card_pass");
    REQUIRE(renderer.resolve_action_card_frame("tackle", 0u) == "action_card_tackle");

    ClassicRgbaSurface card_a = ClassicRgbaSurface::create(24, 24);
    ClassicRgbaSurface card_b = ClassicRgbaSurface::create(24, 24);
    renderer.draw_action_card(card_a, "shot", 0, 0, 1, false, 0u);
    renderer.draw_action_card(card_b, "shot", 0, 0, 1, false, 60u);
    REQUIRE(card_a.pixels != card_b.pixels);

    // Telemetry counters across atomic disk reload success & failure
    const auto base_tel = renderer.reload_telemetry();
    REQUIRE(base_tel.reload_ok_count == 0u);
    REQUIRE(base_tel.reload_fail_count == 0u);
    REQUIRE(base_tel.last_loaded_sprite_count == 7u);
    REQUIRE(base_tel.active_clip_count == 3u);

    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_sprint13_wave_a_counters";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir, ec);
    {
        std::ofstream raw_out(tmp_dir / "sheet.raw", std::ios::binary);
        std::vector<std::uint8_t> raw(4u * 4u * 4u, 0xFFu);
        raw_out.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
    }
    const std::filesystem::path manifest_path = tmp_dir / "manifest.json";
    auto write_manifest = [&](const std::string& content) {
        std::ofstream out(manifest_path, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    };
    write_manifest(R"({
        "format_version": 1,
        "pack_name": "CounterPack",
        "sheets": { "main": { "image": "sheet.raw", "format": "raw_rgba", "width": 4, "height": 4 } },
        "sprites": {
            "s0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "s1": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false }
        },
        "animations": {
            "action_shot": { "frames": ["s0", "s1"], "frame_duration_ms": 60, "loop": true }
        }
    })");

    std::string err;
    REQUIRE(renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    const auto after_ok = renderer.reload_telemetry();
    REQUIRE(after_ok.reload_ok_count == 1u);
    REQUIRE(after_ok.reload_fail_count == 0u);
    REQUIRE(after_ok.last_loaded_sprite_count == 2u);
    REQUIRE(after_ok.active_clip_count == 1u);

    write_manifest("{ broken");
    REQUIRE(!renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    const auto after_fail = renderer.reload_telemetry();
    REQUIRE(after_fail.reload_ok_count == 1u);
    REQUIRE(after_fail.reload_fail_count == 1u);
    REQUIRE(after_fail.last_loaded_sprite_count == 2u);
    REQUIRE(after_fail.active_clip_count == 1u);

    for (const ClassicLanguage lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
        const std::wstring ok_lbl = classic_sprite_pack_reload_toast_label(true, lang, &after_fail);
        const std::wstring fail_lbl = classic_sprite_pack_reload_toast_label(false, lang, &after_fail);
        REQUIRE(ok_lbl.find(L"[2S/1C #1]") != std::wstring::npos);
        REQUIRE(fail_lbl.find(L"[2S/1C #1]") != std::wstring::npos);
    }

    std::filesystem::remove_all(tmp_dir, ec);
}

void test_sprint13_wave_b_team_and_actor_kit_overrides() {
    ClassicVirtualFileMap vfiles;
    // 4x4 RGBA sprite painted with default jersey_primary key (0x4C, 0x9D, 0xE3, 0xFF)
    const ClassicRgbaColor key_primary{0x4C, 0x9D, 0xE3, 0xFF};
    vfiles["kit_sheet.png"] = make_test_png_rgba(4, 4, std::vector<ClassicRgbaColor>(16u, key_primary));

    const std::string json_v1 = R"({
        "format_version": 1,
        "pack_name": "WaveBKitPack",
        "sheets": { "main": "kit_sheet.png" },
        "sprites": {
            "player_run_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": true }
        },
        "team_kits": [
            {
                "team_id": 0,
                "away_kit": false,
                "jersey_primary": [240, 60, 40],
                "shorts": "#102030",
                "socks": { "r": 250, "g": 240, "b": 120 }
            },
            {
                "team_id": 3,
                "away_kit": true,
                "jersey_primary": [30, 210, 90],
                "keeper_jersey": "#E8A020"
            }
        ],
        "actor_kits": {
            "10": { "jersey_primary": "#20E8B0", "shorts": [15, 25, 45] }
        }
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(json_v1, vfiles);

    const ClassicTeamKit t0 = renderer.team_kit(0u, false);
    REQUIRE(t0.jersey_primary == (ClassicRgbaColor{240, 60, 40, 255}));
    REQUIRE(t0.shorts == (ClassicRgbaColor{0x10, 0x20, 0x30, 255}));
    REQUIRE(t0.socks == (ClassicRgbaColor{250, 240, 120, 255}));

    const ClassicTeamKit t3 = renderer.team_kit(3u, true);
    REQUIRE(t3.jersey_primary == (ClassicRgbaColor{30, 210, 90, 255}));
    REQUIRE(t3.keeper_jersey == (ClassicRgbaColor{0xE8, 0xA0, 0x20, 255}));

    const auto a10 = renderer.actor_kit(10u);
    REQUIRE(a10.has_value());
    REQUIRE(a10->jersey_primary == (ClassicRgbaColor{0x20, 0xE8, 0xB0, 255}));
    REQUIRE(a10->shorts == (ClassicRgbaColor{15, 25, 45, 255}));

    // Render verification: team 0 draw_sprite uses [240, 60, 40]
    ClassicRgbaSurface s_team0 = ClassicRgbaSurface::create(8, 8);
    renderer.draw_sprite(s_team0, "player_run_0", 4, 4, false, false, 1, 0u, false, false);
    bool saw_team0_rgb = false;
    for (std::size_t i = 0; i < s_team0.pixels.size(); i += 4u) {
        if (s_team0.pixels[i] == 240u && s_team0.pixels[i + 1u] == 60u && s_team0.pixels[i + 2u] == 40u) {
            saw_team0_rgb = true;
            break;
        }
    }
    REQUIRE(saw_team0_rgb);

    // In render_match_frame, actor 10 gets actor_kits[10] (#20E8B0) while actor 9 gets team_kits[0] (240,60,40)!
    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, false};
    MatchRuntimeState st{};
    st.session.current.field.ball_x = 128u;
    st.session.current.field.ball_y = 128u;
    st.session.current.field.motion[field_motion_index(9)].x = static_cast<std::uint16_t>(100u << 8u);
    st.session.current.field.motion[field_motion_index(9)].y = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(148u << 8u);
    st.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    ClassicRgbaSurface frame = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(frame, st, spec, 0u);
    bool saw_actor10_rgb = false;
    bool saw_team0_frame_rgb = false;
    for (std::size_t i = 0; i < frame.pixels.size(); i += 4u) {
        if (frame.pixels[i] == 0x20u && frame.pixels[i + 1u] == 0xE8u && frame.pixels[i + 2u] == 0xB0u) {
            saw_actor10_rgb = true;
        }
        if (frame.pixels[i] == 240u && frame.pixels[i + 1u] == 60u && frame.pixels[i + 2u] == 40u) {
            saw_team0_frame_rgb = true;
        }
    }
    REQUIRE(saw_actor10_rgb && saw_team0_frame_rgb);

    // Deterministic round-trip into set_custom_team_kit
    REQUIRE(renderer.sync_manifest_kits_to_custom_overrides() == 3u);
    REQUIRE(renderer.team_kit(0u, false).jersey_primary == (ClassicRgbaColor{240, 60, 40, 255}));
    REQUIRE(renderer.team_kit(3u, true).jersey_primary == (ClassicRgbaColor{30, 210, 90, 255}));
    renderer.clear_custom_team_kits();
    renderer.clear_custom_actor_kits();

    // Atomic rollback on malformed / out-of-range team_kits / actor_kits
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"team_kits": [{"team_id": 34, "jersey_primary": "#FFFFFF"}]})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"team_kits": [{"team_id": -1, "jersey_primary": "#FFFFFF"}]})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"team_kits": [{"team_id": 0, "away_kit": "yes"}]})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"team_kits": [{"team_id": 0, "jersey_primary": [256, 0, 0]}]})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"team_kits": [{"team_id": 0, "jersey_primary": [1, 2]}]})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"actor_kits": [{"actor_id": 256, "jersey_primary": "#FFFFFF"}]})", vfiles));
    REQUIRE(renderer.pack_name().value_or("") == "WaveBKitPack");
    REQUIRE(renderer.team_kit(0u, false).jersey_primary == (ClassicRgbaColor{240, 60, 40, 255}));
    REQUIRE(renderer.actor_kit(10u)->jersey_primary == (ClassicRgbaColor{0x20, 0xE8, 0xB0, 255}));
}

void test_sprint13_wave_c_ping_pong_shadow_hints_and_y_depth_sort() {
    ClassicVirtualFileMap vfiles;
    // 12x4 RGBA sheet: 3 4x4 sprites (f0=blue, f1=green, f2=gold)
    std::vector<ClassicRgbaColor> sheet_pixels(12u * 4u, ClassicRgbaColor{0x00, 0x00, 0x00, 0xFF});
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            sheet_pixels[static_cast<std::size_t>(y * 12 + (x + 0))] = ClassicRgbaColor{0x20, 0x60, 0xF0, 0xFF};
            sheet_pixels[static_cast<std::size_t>(y * 12 + (x + 4))] = ClassicRgbaColor{0x30, 0xD0, 0x60, 0xFF};
            sheet_pixels[static_cast<std::size_t>(y * 12 + (x + 8))] = ClassicRgbaColor{0xFA, 0xD0, 0x30, 0xFF};
        }
    }
    vfiles["pp.png"] = make_test_png_rgba(12, 4, sheet_pixels);

    const std::string json = R"({
        "format_version": 1,
        "pack_name": "WaveCPingPongPack",
        "sheets": { "main": "pp.png" },
        "sprites": {
            "f0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "anchor_x": 2, "anchor_y": 2, "palette_swap": false },
            "f1": { "sheet": "main", "x": 4, "y": 0, "w": 4, "h": 4, "anchor_x": 2, "anchor_y": 2, "palette_swap": false },
            "f2": { "sheet": "main", "x": 8, "y": 0, "w": 4, "h": 4, "anchor_x": 2, "anchor_y": 2, "palette_swap": false }
        },
        "animations": {
            "run": {
                "frames": ["f0", "f1", "f2"],
                "frame_duration_ms": 50,
                "loop": true,
                "ping_pong": true,
                "shadow_radius_x": 8,
                "shadow_radius_y": 3,
                "ground_offset_y": -4
            },
            "actor_10_dribble": {
                "frames": ["f2"],
                "frame_duration_ms": 50,
                "loop": false,
                "ping_pong": true,
                "shadow_radius_x": 4,
                "shadow_radius_y": 2,
                "ground_offset_y": 0
            },
            "once_pp": {
                "frames": ["f0", "f1", "f2"],
                "frame_duration_ms": 50,
                "loop": false,
                "ping_pong": true
            }
        }
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(json, vfiles);

    // Ping-pong indexing: 0->f0, 50->f1, 100->f2, 150->f1, 200->f0, 250->f1
    REQUIRE(renderer.resolve_animation_frame("run", 0u, "fallback") == "f0");
    REQUIRE(renderer.resolve_animation_frame("run", 50u, "fallback") == "f1");
    REQUIRE(renderer.resolve_animation_frame("run", 100u, "fallback") == "f2");
    REQUIRE(renderer.resolve_animation_frame("run", 150u, "fallback") == "f1");
    REQUIRE(renderer.resolve_animation_frame("run", 200u, "fallback") == "f0");
    REQUIRE(renderer.resolve_animation_frame("run", 250u, "fallback") == "f1");
    // Non-looping ping-pong returns to start frame and stops
    REQUIRE(renderer.resolve_animation_frame("once_pp", 100u, "fallback") == "f2");
    REQUIRE(renderer.resolve_animation_frame("once_pp", 150u, "fallback") == "f1");
    REQUIRE(renderer.resolve_animation_frame("once_pp", 500u, "fallback") == "f0");

    const auto* run_clip = renderer.find_animation_clip("run");
    REQUIRE(run_clip != nullptr);
    REQUIRE(run_clip->ping_pong);
    REQUIRE(run_clip->shadow_radius_x == 8);
    REQUIRE(run_clip->shadow_radius_y == 3);
    REQUIRE(run_clip->ground_offset_y == -4);

    // Deterministic Y-depth sort stability when two entities share exact same Y coordinate:
    // id=9 (run -> f0 blue at ground_offset_y=-4) and id=10 (dribble -> f2 gold at ground_offset_y=0)
    // share wy=128 (with ball moved aside so ball sprite does not cover cp); id=10 always draws after id=9!
    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, false};
    MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.ball_x = 160u;
    st.session.current.field.ball_y = 128u;
    st.session.current.field.motion[field_motion_index(9)].x = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(9)].y = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    ClassicRgbaSurface surf = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(surf, st, spec, 0u);
    const ClassicPitchViewport vp = ClassicPitchViewport::create(spec);
    const ClassicScreenPoint cp = vp.project_byte(128u, 128u);
    const ClassicRgbaColor center_px = surf.get_pixel(cp.x, cp.y);
    REQUIRE(center_px.r == 0xFAu && center_px.g == 0xD0u && center_px.b == 0x30u);

    // Validation & atomic rollback on invalid Wave C animation fields
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"animations": {"run": {"frames": ["a"], "shadow_radius_x": 33}}})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"animations": {"run": {"frames": ["a"], "shadow_radius_y": -1}}})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"animations": {"run": {"frames": ["a"], "ground_offset_y": 33}}})", vfiles));
    REQUIRE_THROWS(renderer.load_manifest_memory(R"({"animations": {"run": {"frames": ["a"], "ping_pong": 123}}})", vfiles));
    REQUIRE(renderer.pack_name().value_or("") == "WaveCPingPongPack");
}

void test_sprint13_wave_d_validation_diagnostics_and_error_recovery() {
    ClassicVirtualFileMap vfiles;
    vfiles["atlas.png"] = make_test_png_rgba(4, 4, std::vector<ClassicRgbaColor>(16u, {0x40, 0xC0, 0xF0, 0xFF}));

    const std::string json_with_missing = R"({
        "format_version": 1,
        "pack_name": "WaveDValidationPack",
        "sheets": { "main": "atlas.png" },
        "sprites": {
            "f0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false }
        },
        "animations": {
            "run": { "frames": ["f0"], "frame_duration_ms": 80, "loop": true },
            "builtin": { "frames": ["player_run_0"], "frame_duration_ms": 80, "loop": true },
            "dribble": { "frames": ["f0", "typo_missing"], "frame_duration_ms": 80, "loop": true },
            "kick": { "frames": ["bad_kick_frame"], "frame_duration_ms": 80, "loop": true }
        }
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(json_with_missing, vfiles);

    const auto issues = renderer.validate_animation_clip_references();
    REQUIRE(issues.size() == 2u);
    REQUIRE(issues[0].clip_name == "dribble" && issues[0].missing_frame_key == "typo_missing");
    REQUIRE(issues[1].clip_name == "kick" && issues[1].missing_frame_key == "bad_kick_frame");
    REQUIRE(renderer.reload_telemetry().unresolved_clip_frame_count == 2u);
    REQUIRE(renderer.reload_telemetry().last_reload_error.empty());

    // Fast-path render without actor_* overrides executes cleanly across all 22 entities
    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, false};
    MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.ball_x = 128u;
    st.session.current.field.ball_y = 128u;
    ClassicRgbaSurface surf = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(surf, st, spec, 0u);

    // Bounded error capture (<= 128 bytes) & clear-on-recovery over disk reloads
    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_sprint13_wave_d_diag";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir, ec);
    {
        std::ofstream raw_out(tmp_dir / "sheet.raw", std::ios::binary);
        std::vector<std::uint8_t> raw(4u * 4u * 4u, 0xFFu);
        raw_out.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
    }
    const std::filesystem::path manifest_path = tmp_dir / "manifest.json";
    auto write_manifest = [&](const std::string& content) {
        std::ofstream out(manifest_path, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    };

    write_manifest(R"({
        "format_version": 1,
        "pack_name": "WaveDV1",
        "sheets": { "main": { "image": "sheet.raw", "format": "raw_rgba", "width": 4, "height": 4 } },
        "sprites": { "s0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false } },
        "animations": { "run": { "frames": ["s0"], "frame_duration_ms": 80, "loop": true } }
    })");

    ClassicSpritePackRenderer disk_renderer;
    std::string err;
    REQUIRE(disk_renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    REQUIRE(disk_renderer.reload_telemetry().reload_ok_count == 1u);
    REQUIRE(disk_renderer.reload_telemetry().unresolved_clip_frame_count == 0u);
    REQUIRE(disk_renderer.reload_telemetry().last_reload_error.empty());

    // Very long bad key triggers bounded <= 128-byte error summary & atomic preservation of WaveDV1
    const std::string long_missing(200u, 'x');
    write_manifest("{\"format_version\":1,\"sprites\":{\"s\":{\"sheet\":\"" + long_missing + "\",\"x\":0,\"y\":0,\"w\":1,\"h\":1}}}");
    REQUIRE(!disk_renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    const auto fail_tel = disk_renderer.reload_telemetry();
    REQUIRE(fail_tel.reload_fail_count == 1u);
    REQUIRE(!fail_tel.last_reload_error.empty());
    REQUIRE(fail_tel.last_reload_error.size() <= classic_max_reload_error_bytes);
    REQUIRE(disk_renderer.pack_name().value_or("") == "WaveDV1");
    REQUIRE(disk_renderer.has_external_sprite("s0"));

    // Valid V2 reload clears last_reload_error cleanly
    write_manifest(R"({
        "format_version": 1,
        "pack_name": "WaveDV2",
        "sheets": { "main": { "image": "sheet.raw", "format": "raw_rgba", "width": 4, "height": 4 } },
        "sprites": { "s1": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false } },
        "animations": { "run": { "frames": ["s1"], "frame_duration_ms": 80, "loop": true } }
    })");
    REQUIRE(disk_renderer.try_reload_manifest_file_atomic(manifest_path, &err));
    const auto rec_tel = disk_renderer.reload_telemetry();
    REQUIRE(rec_tel.reload_ok_count == 2u);
    REQUIRE(rec_tel.reload_fail_count == 1u);
    REQUIRE(rec_tel.last_reload_error.empty());
    REQUIRE(disk_renderer.pack_name().value_or("") == "WaveDV2");

    std::filesystem::remove_all(tmp_dir, ec);
}

void test_sprint14_wave_a_deterministic_self_check_and_bgra_parity() {
    ClassicVirtualFileMap vfiles;
    // 16x4 RGBA sheet using template key primary (0x4C, 0x9D, 0xE3, 0xFF) + 3 distinct tiles
    const ClassicRgbaColor key_primary{0x4C, 0x9D, 0xE3, 0xFF};
    std::vector<ClassicRgbaColor> sheet_pixels(16u * 4u, ClassicRgbaColor{0x00, 0x00, 0x00, 0xFF});
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            sheet_pixels[static_cast<std::size_t>(y * 16 + (x + 0))] = key_primary;
            sheet_pixels[static_cast<std::size_t>(y * 16 + (x + 4))] = ClassicRgbaColor{0xF0, 0xE0, 0x20, 0xFF};
            sheet_pixels[static_cast<std::size_t>(y * 16 + (x + 8))] = ClassicRgbaColor{0x30, 0xD8, 0x70, 0xFF};
            sheet_pixels[static_cast<std::size_t>(y * 16 + (x + 12))] = ClassicRgbaColor{0xE8, 0x40, 0xD0, 0xFF};
        }
    }
    vfiles["sc.png"] = make_test_png_rgba(16, 4, sheet_pixels);

    const std::string json = R"({
        "format_version": 1,
        "pack_name": "WaveASelfCheckPack",
        "sheets": { "main": "sc.png" },
        "sprites": {
            "d0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": true },
            "d1": { "sheet": "main", "x": 4, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "r0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": true },
            "r1": { "sheet": "main", "x": 8, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "r2": { "sheet": "main", "x": 12, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "pf0": { "sheet": "main", "x": 4, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "pf1": { "sheet": "main", "x": 8, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "as0": { "sheet": "main", "x": 8, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "as1": { "sheet": "main", "x": 12, "y": 0, "w": 4, "h": 4, "palette_swap": false }
        },
        "team_kits": [
            { "team_id": 0, "away_kit": false, "jersey_primary": [230, 50, 40] }
        ],
        "actor_kits": [
            { "actor_id": 10, "jersey_primary": "#20E8B0" }
        ],
        "animations": {
            "dribble": { "frames": ["d0", "d1"], "frame_duration_ms": 16, "loop": true },
            "run": { "frames": ["r0", "r1", "r2"], "frame_duration_ms": 16, "loop": true, "ping_pong": true },
            "portrait_actor_10_fire": { "frames": ["pf0", "pf1"], "frame_duration_ms": 64, "loop": true },
            "action_shot": { "frames": ["as0", "as1"], "frame_duration_ms": 64, "loop": true }
        }
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(json, vfiles);

    MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.ball_x = 128u;
    st.session.current.field.ball_y = 128u;
    st.session.current.field.motion[field_motion_index(9)].x = static_cast<std::uint16_t>(104u << 8u);
    st.session.current.field.motion[field_motion_index(9)].y = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(144u << 8u);
    st.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);

    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, true};
    const auto rep1 = run_classic_sprite_pack_self_check(renderer, st, spec, 10u, "fire", "shot", 64u);
    const auto rep2 = run_classic_sprite_pack_self_check(renderer, st, spec, 10u, "fire", "shot", 64u);

    REQUIRE(rep1.frames_progressed);
    REQUIRE(rep1.bgra_rgba_roundtrip_exact);
    REQUIRE(rep1.portrait_progressed);
    REQUIRE(rep1.action_card_progressed);
    REQUIRE(rep1.frame_hashes_rgba == rep2.frame_hashes_rgba);
    REQUIRE(rep1.frame_hashes_bgra == rep2.frame_hashes_bgra);
    REQUIRE(rep1.portrait_t0_hash == rep2.portrait_t0_hash);
    REQUIRE(rep1.action_t1_hash == rep2.action_t1_hash);
}

void test_sprint14_wave_b_character_assets_bridge_and_atomic_rollback() {
    ClassicVirtualFileMap vfiles;
    auto make_tile = [](ClassicRgbaColor c) {
        return make_test_png_rgba(4, 4, std::vector<ClassicRgbaColor>(16u, c));
    };
    const ClassicRgbaColor key_primary{0x4C, 0x9D, 0xE3, 0xFF};
    vfiles["chars/10/idle.png"] = make_tile(key_primary);
    vfiles["chars/10/run0.png"] = make_tile(ClassicRgbaColor{0x10, 0xD0, 0x40, 0xFF});
    vfiles["chars/10/run1.png"] = make_tile(ClassicRgbaColor{0xF0, 0xD8, 0x20, 0xFF});
    vfiles["chars/10/dribble0.png"] = make_tile(key_primary);
    vfiles["chars/10/dribble1.png"] = make_tile(ClassicRgbaColor{0x20, 0xE8, 0xC0, 0xFF});
    vfiles["chars/10/shoot.png"] = make_tile(ClassicRgbaColor{0xFF, 0x50, 0x30, 0xFF});
    vfiles["chars/10/pass.png"] = make_tile(ClassicRgbaColor{0x50, 0xA0, 0xFF, 0xFF});
    vfiles["chars/10/tackle.png"] = make_tile(ClassicRgbaColor{0xD0, 0x30, 0x90, 0xFF});
    vfiles["chars/10/block.png"] = make_tile(ClassicRgbaColor{0x90, 0x90, 0x30, 0xFF});
    vfiles["chars/10/intercept.png"] = make_tile(ClassicRgbaColor{0x40, 0xC0, 0xC0, 0xFF});
    vfiles["chars/10/stunned.png"] = make_tile(ClassicRgbaColor{0x70, 0x70, 0x70, 0xFF});
    vfiles["chars/10/celebrate.png"] = make_tile(ClassicRgbaColor{0xFA, 0xCE, 0x5F, 0xFF});
    vfiles["chars/10/p_neutral.png"] = make_tile(ClassicRgbaColor{0x20, 0x60, 0xE0, 0xFF});
    vfiles["chars/10/p_determined.png"] = make_tile(ClassicRgbaColor{0xE8, 0x30, 0x30, 0xFF});
    vfiles["chars/10/p_shocked.png"] = make_tile(ClassicRgbaColor{0xF8, 0xE8, 0x40, 0xFF});
    vfiles["chars/10/p_shouting.png"] = make_tile(ClassicRgbaColor{0xFF, 0x80, 0x20, 0xFF});
    vfiles["chars/10/p_smiling.png"] = make_tile(ClassicRgbaColor{0x40, 0xE0, 0x70, 0xFF});
    vfiles["chars/10/p_exhausted.png"] = make_tile(ClassicRgbaColor{0x60, 0x60, 0x90, 0xFF});
    vfiles["chars/300/idle.png"] = make_tile(ClassicRgbaColor{0xB0, 0x40, 0xE0, 0xFF});
    vfiles["base.png"] = make_tile(ClassicRgbaColor{0xF5, 0xF7, 0xEB, 0xFF});

    const std::string base_manifest = R"({
        "format_version": 1,
        "pack_name": "BaseWithCharOverlay",
        "sheets": { "main": "base.png" },
        "sprites": {
            "ball_spin_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false }
        }
    })";

    const std::string char_json = R"({
        "version": 1,
        "characters": [
            {
                "id": 10,
                "names": { "en": "Majid", "ar": "ماجد", "ja": "翼" },
                "kit_palette": { "jersey_primary": 3861389567, "shorts": 270545151 },
                "field_clips": {
                    "idle": { "frames": ["chars/10/idle.png"], "frame_ticks": 4, "loop": true },
                    "run": { "frames": ["chars/10/run0.png", "chars/10/run1.png"], "frame_ticks": 2, "loop": true },
                    "dribble": { "frames": ["chars/10/dribble0.png", "chars/10/dribble1.png"], "frame_ticks": 1, "loop": true },
                    "shoot": { "frames": ["chars/10/shoot.png"], "frame_ticks": 3, "loop": false },
                    "pass": { "frames": ["chars/10/pass.png"], "frame_ticks": 3, "loop": false },
                    "tackle": { "frames": ["chars/10/tackle.png"], "frame_ticks": 3, "loop": false },
                    "block": { "frames": ["chars/10/block.png"], "frame_ticks": 3, "loop": false },
                    "intercept": { "frames": ["chars/10/intercept.png"], "frame_ticks": 3, "loop": false },
                    "stunned": { "frames": ["chars/10/stunned.png"], "frame_ticks": 4, "loop": true },
                    "celebrate": { "frames": ["chars/10/celebrate.png"], "frame_ticks": 4, "loop": true }
                },
                "portraits": {
                    "neutral": "chars/10/p_neutral.png",
                    "determined": "chars/10/p_determined.png",
                    "shocked": "chars/10/p_shocked.png",
                    "shouting": "chars/10/p_shouting.png",
                    "smiling": "chars/10/p_smiling.png",
                    "exhausted": "chars/10/p_exhausted.png"
                }
            },
            {
                "id": 300,
                "names": { "en": "ExtraStar", "ar": "نجم", "ja": "新星" },
                "field_clips": {
                    "idle": { "frames": ["chars/300/idle.png"], "frame_ticks": 1, "loop": true }
                }
            }
        ]
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(base_manifest, vfiles);
    renderer.load_character_assets_overlay_memory(char_json, vfiles);

    REQUIRE(renderer.character_asset_profile_count() == 2u);
    REQUIRE(renderer.has_external_sprite("ball_spin_0"));
    for (const std::string_view anim : {"idle", "run", "dribble", "shoot", "pass", "tackle", "block", "intercept", "stunned", "celebrate"}) {
        const std::string key = "actor_10_" + std::string(anim);
        REQUIRE(renderer.has_animation_clip(key));
        REQUIRE(renderer.has_actor_animation_override(10u, anim));
    }
    REQUIRE(renderer.has_animation_clip("actor_300_idle"));
    for (const std::string_view expr : {"neutral", "determined", "shocked", "shouting", "smiling", "exhausted"}) {
        const std::string pkey = "portrait_actor_10_" + std::string(expr);
        REQUIRE(renderer.has_animation_clip(pkey));
        REQUIRE(!renderer.resolve_portrait_frame(10u, expr, 0u).empty());
    }
    REQUIRE(renderer.resolve_portrait_frame(10u, "", 0u) == "__char_portrait_chars/10/p_neutral.png");
    REQUIRE(renderer.resolve_actor_animation_frame(10u, "run", 0u, "player_run_0") == "__char_field_swap_chars/10/run0.png");
    REQUIRE(renderer.resolve_actor_animation_frame(10u, "run", 32u, "player_run_0") == "__char_field_swap_chars/10/run1.png");
    REQUIRE(renderer.validate_animation_clip_references().empty());

    const auto kit10 = renderer.actor_kit(10u);
    REQUIRE(kit10.has_value());
    REQUIRE(kit10->jersey_primary == (ClassicRgbaColor{0xE6, 0x28, 0x20, 0xFF}));
    REQUIRE(kit10->shorts == (ClassicRgbaColor{0x10, 0x20, 0x30, 0xFF}));

    MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.ball_x = 128u;
    st.session.current.field.ball_y = 128u;
    st.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, true};
    const auto sc1 = run_classic_sprite_pack_self_check(renderer, st, spec, 10u, "determined", "shot", 64u);
    const auto sc2 = run_classic_sprite_pack_self_check(renderer, st, spec, 10u, "determined", "shot", 64u);
    REQUIRE(sc1.frames_progressed);
    REQUIRE(sc1.bgra_rgba_roundtrip_exact);
    REQUIRE(sc1.frame_hashes_rgba == sc2.frame_hashes_rgba);
    REQUIRE(sc1.frame_hashes_bgra == sc2.frame_hashes_bgra);

    // Atomic rollback against traversal, forbidden extension, malformed JSON, and missing PNG
    const std::size_t saved_sprites = renderer.external_sprite_count();
    const std::size_t saved_clips = renderer.active_clip_count();
    for (const std::string& bad_json : {
             std::string("{ broken json"),
             std::string(R"({"version":1,"characters":[{"id":9,"portraits":{"neutral":"../outside.png"}}]})"),
             std::string(R"({"version":1,"characters":[{"id":9,"portraits":{"neutral":"chars/9/rom.nes"}}]})"),
             std::string(R"({"version":1,"characters":[{"id":9,"portraits":{"neutral":"chars/9/missing.png"}}]})")}) {
        bool threw = false;
        try {
            renderer.load_character_assets_overlay_memory(bad_json, vfiles);
        } catch (const std::exception&) {
            threw = true;
        }
        REQUIRE(threw);
        REQUIRE(renderer.character_asset_profile_count() == 2u);
        REQUIRE(renderer.external_sprite_count() == saved_sprites);
        REQUIRE(renderer.active_clip_count() == saved_clips);
        REQUIRE(renderer.has_animation_clip("actor_10_dribble"));
    }

    // Companion character_assets.json auto-discovery + atomic Shift+F9 reload rollback & recovery on disk
    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_sprint14_wave_b_char_companion";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir / "chars" / "10", ec);

    auto write_bytes = [](const std::filesystem::path& p, const std::vector<std::uint8_t>& b) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    };
    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
    };

    write_bytes(tmp_dir / "base.png", vfiles["base.png"]);
    write_bytes(tmp_dir / "chars" / "10" / "dribble0.png", vfiles["chars/10/dribble0.png"]);
    write_bytes(tmp_dir / "chars" / "10" / "dribble1.png", vfiles["chars/10/dribble1.png"]);
    write_bytes(tmp_dir / "chars" / "10" / "p_determined.png", vfiles["chars/10/p_determined.png"]);
    write_text(tmp_dir / "sprite_pack.json", base_manifest);
    const std::string companion_ok = R"({
        "version": 1,
        "characters": [
            {
                "id": 10,
                "field_clips": {
                    "dribble": { "frames": ["chars/10/dribble0.png", "chars/10/dribble1.png"], "frame_ticks": 1, "loop": true }
                },
                "portraits": {
                    "determined": "chars/10/p_determined.png"
                }
            }
        ]
    })";
    write_text(tmp_dir / "character_assets.json", companion_ok);
    REQUIRE(resolve_companion_character_assets_path(tmp_dir / "sprite_pack.json").has_value());

    ClassicSpritePackRenderer disk_renderer;
    std::string err;
    REQUIRE(disk_renderer.try_reload_manifest_file_atomic(tmp_dir / "sprite_pack.json", &err));
    REQUIRE(err.empty());
    REQUIRE(disk_renderer.character_asset_profile_count() == 1u);
    REQUIRE(disk_renderer.has_animation_clip("actor_10_dribble"));
    REQUIRE(disk_renderer.has_animation_clip("portrait_actor_10_determined"));
    REQUIRE(disk_renderer.reload_telemetry().reload_ok_count == 1u);

    // Malformed / traversal edit in companion character_assets.json rolls back atomically on reload
    write_text(
        tmp_dir / "character_assets.json",
        R"({"version":1,"characters":[{"id":10,"portraits":{"determined":"../evil.png"}}]})");
    REQUIRE(!disk_renderer.try_reload_manifest_file_atomic(tmp_dir / "sprite_pack.json", &err));
    REQUIRE(!err.empty());
    REQUIRE(disk_renderer.reload_telemetry().reload_fail_count == 1u);
    REQUIRE(!disk_renderer.reload_telemetry().last_reload_error.empty());
    REQUIRE(disk_renderer.character_asset_profile_count() == 1u);
    REQUIRE(disk_renderer.has_animation_clip("actor_10_dribble"));

    // Recover companion file cleanly
    write_text(tmp_dir / "character_assets.json", companion_ok);
    REQUIRE(disk_renderer.try_reload_manifest_file_atomic(tmp_dir / "sprite_pack.json", &err));
    REQUIRE(err.empty());
    REQUIRE(disk_renderer.reload_telemetry().reload_ok_count == 2u);
    REQUIRE(disk_renderer.reload_telemetry().last_reload_error.empty());

    // Direct standalone character_assets.json atomic overlay & failure rollback
    write_text(
        tmp_dir / "character_assets.json",
        R"({"version":1,"characters":[{"id":10,"portraits":{"neutral":"bad.ips"}}]})");
    REQUIRE(!disk_renderer.try_load_character_assets_file_atomic(tmp_dir / "character_assets.json", &err));
    REQUIRE(disk_renderer.reload_telemetry().reload_fail_count == 2u);
    REQUIRE(disk_renderer.has_animation_clip("actor_10_dribble"));

    std::filesystem::remove_all(tmp_dir, ec);
}

void test_sprint14_wave_c_validator_char_miss_and_multi_actor_parity() {
    ClassicVirtualFileMap vfiles;
    auto make_tile = [](ClassicRgbaColor c) {
        return make_test_png_rgba(4, 4, std::vector<ClassicRgbaColor>(16u, c));
    };
    const ClassicRgbaColor key_primary{0x4C, 0x9D, 0xE3, 0xFF};
    vfiles["base.png"] = make_tile(ClassicRgbaColor{0xF5, 0xF7, 0xEB, 0xFF});
    vfiles["tackle_key.png"] = make_tile(key_primary);
    vfiles["chars/9/run0.png"] = make_tile(key_primary);
    vfiles["chars/9/p_neutral.png"] = make_tile(ClassicRgbaColor{0xE8, 0x40, 0x40, 0xFF});
    vfiles["chars/10/dribble0.png"] = make_tile(key_primary);
    vfiles["chars/10/shoot0.png"] = make_tile(key_primary);
    vfiles["chars/10/p_det.png"] = make_tile(ClassicRgbaColor{0x20, 0xE8, 0xB0, 0xFF});

    const std::string base_manifest = R"({
        "format_version": 1,
        "pack_name": "WaveCBase",
        "sheets": { "main": "base.png", "tackle_sheet": "tackle_key.png" },
        "sprites": {
            "ball_spin_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false },
            "player_tackle": { "sheet": "tackle_sheet", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": true },
            "player_run_0": { "sheet": "tackle_sheet", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": true }
        }
    })";

    const std::string char_valid = R"({
        "version": 1,
        "characters": [
            {
                "id": 9,
                "kit_palette": { "jersey_primary": 3894419711 },
                "field_clips": {
                    "run": { "frames": ["chars/9/run0.png"], "frame_ticks": 1, "loop": true }
                },
                "portraits": { "neutral": "chars/9/p_neutral.png" }
            },
            {
                "id": 10,
                "kit_palette": { "jersey_primary": 552120575 },
                "field_clips": {
                    "dribble": { "frames": ["chars/10/dribble0.png"], "frame_ticks": 1, "loop": true },
                    "shoot": { "frames": ["chars/10/shoot0.png"], "frame_ticks": 1, "loop": false }
                },
                "portraits": { "determined": "chars/10/p_det.png" }
            }
        ]
    })";

    ClassicSpritePackRenderer renderer;
    renderer.load_manifest_memory(base_manifest, vfiles);
    renderer.load_character_assets_overlay_memory(char_valid, vfiles);

    // 1. Pre-validation cleanly passes for valid bundle & reports all categories for invalid bundle without mutating state
    REQUIRE(renderer.validate_character_assets_overlay().empty());
    REQUIRE(renderer.validate_character_assets_overlay_memory(char_valid, vfiles).empty());
    REQUIRE(renderer.unresolved_character_asset_count() == 0u);

    const std::string char_multi_issues = R"({
        "version": 1,
        "characters": [
            {
                "id": 5000000000,
                "field_clips": {
                    "moonwalk": { "frames": ["chars/10/missing.png"], "frame_ticks": 1, "loop": true }
                },
                "portraits": {
                    "furious": "../evil.png"
                }
            },
            {
                "id": -3,
                "portraits": {
                    "neutral": "chars/9/absent.png"
                }
            }
        ]
    })";
    const auto issues = renderer.validate_character_assets_overlay_memory(char_multi_issues, vfiles);
    auto has_category = [&](std::string_view cat) {
        for (const auto& it : issues) {
            if (it.category == cat) return true;
        }
        return false;
    };
    REQUIRE(issues.size() >= 6u);
    REQUIRE(has_category("character_id"));
    REQUIRE(has_category("field_clip"));
    REQUIRE(has_category("portrait"));
    REQUIRE(has_category("security"));
    REQUIRE(has_category("png_asset"));
    // Non-mutating validation preserves loaded state cleanly
    REQUIRE(renderer.unresolved_character_asset_count() == 0u);
    REQUIRE(renderer.character_asset_profile_count() == 2u);

    // 2. Simultaneous multi-character kit-swap + shot/duel/portrait fallback parity
    MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.ball_x = 132u;
    st.session.current.field.ball_y = 128u;
    st.session.current.field.motion[field_motion_index(9)].x = static_cast<std::uint16_t>(104u << 8u);
    st.session.current.field.motion[field_motion_index(9)].y = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(132u << 8u);
    st.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(15)].x = static_cast<std::uint16_t>(156u << 8u);
    st.session.current.field.motion[field_motion_index(15)].y = static_cast<std::uint16_t>(128u << 8u);

    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, true};
    auto count_color = [](const ClassicRgbaSurface& s, ClassicRgbaColor target) {
        std::size_t hits = 0u;
        for (int y = 0; y < s.height; ++y) {
            for (int x = 0; x < s.width; ++x) {
                if (s.get_pixel(x, y) == target) ++hits;
            }
        }
        return hits;
    };
    const ClassicRgbaColor red9{0xE8, 0x20, 0x20, 0xFF};
    const ClassicRgbaColor mint10{0x20, 0xE8, 0xB0, 0xFF};
    // Match exact uint32 kit values: 3894411519 = 0xE82020FF, 552120575 = 0x20E8B0FF!
    REQUIRE(renderer.actor_kit(9u)->jersey_primary == red9);
    REQUIRE(renderer.actor_kit(10u)->jersey_primary == mint10);

    ClassicRgbaSurface surf_dribble = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(surf_dribble, st, spec, 0u);
    REQUIRE(count_color(surf_dribble, red9) > 0u);
    REQUIRE(count_color(surf_dribble, mint10) > 0u);

    // Tackle duel phase: actor 15 falls back to player_tackle while actor 9 & 10 keep simultaneous kit swaps
    st.session.phase = FieldSessionPhase::field_contact_prepared;
    ClassicRgbaSurface surf_duel = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(surf_duel, st, spec, 0u);
    REQUIRE(count_color(surf_duel, red9) > 0u);
    REQUIRE(count_color(surf_duel, mint10) > 0u);

    // Shot phase: actor 10 automatically picks up actor_10_shoot override with mint10 kit swap!
    st.session.phase = FieldSessionPhase::shot_flight_pending;
    ClassicRgbaSurface surf_shot = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(surf_shot, st, spec, 0u);
    REQUIRE(count_color(surf_shot, mint10) > 0u);

    // Portrait & action-card fallbacks:
    // - Actor 9 has only "neutral" -> requesting "shocked" falls back to actor 9's neutral PNG
    // - Actor 10 has "determined" -> resolves directly
    // - Actor 15 has no custom portraits -> falls back cleanly to "portrait_actor_15"
    REQUIRE(renderer.resolve_portrait_frame(9u, "shocked", 0u) == "__char_portrait_chars/9/p_neutral.png");
    REQUIRE(renderer.resolve_portrait_frame(10u, "determined", 0u) == "__char_portrait_chars/10/p_det.png");
    REQUIRE(renderer.resolve_portrait_frame(15u, "shocked", 0u) == "portrait_actor_15");
    REQUIRE(renderer.resolve_action_card_frame("shot", 0u) == "action_card_shot");

    // 3. Disk atomic reload failure sets unresolved_character_asset_count() (for CharMiss=) while preserving rollback, then clears on recovery
    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_sprint14_wave_c_validator";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir / "chars" / "10", ec);
    auto write_bytes = [](const std::filesystem::path& p, const std::vector<std::uint8_t>& b) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    };
    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
    };
    write_bytes(tmp_dir / "chars" / "10" / "dribble0.png", vfiles["chars/10/dribble0.png"]);
    write_bytes(tmp_dir / "chars" / "10" / "p_det.png", vfiles["chars/10/p_det.png"]);
    const std::string disk_ok = R"({
        "version": 1,
        "characters": [{
            "id": 10,
            "field_clips": { "dribble": { "frames": ["chars/10/dribble0.png"], "frame_ticks": 1, "loop": true } },
            "portraits": { "determined": "chars/10/p_det.png" }
        }]
    })";
    write_text(tmp_dir / "character_assets.json", disk_ok);

    ClassicSpritePackRenderer disk_r;
    std::string err;
    REQUIRE(disk_r.try_load_character_assets_file_atomic(tmp_dir / "character_assets.json", &err));
    REQUIRE(disk_r.unresolved_character_asset_count() == 0u);

    write_text(tmp_dir / "character_assets.json", char_multi_issues);
    const auto disk_issues = disk_r.validate_character_assets_overlay(char_multi_issues, tmp_dir);
    REQUIRE(disk_issues.size() >= 6u);
    REQUIRE(!disk_r.try_load_character_assets_file_atomic(tmp_dir / "character_assets.json", &err));
    REQUIRE(disk_r.unresolved_character_asset_count() >= 6u);
    REQUIRE(disk_r.has_animation_clip("actor_10_dribble")); // Atomic rollback intact

    write_text(tmp_dir / "character_assets.json", disk_ok);
    REQUIRE(disk_r.try_load_character_assets_file_atomic(tmp_dir / "character_assets.json", &err));
    REQUIRE(disk_r.unresolved_character_asset_count() == 0u);

    std::filesystem::remove_all(tmp_dir, ec);
}

void test_sprint14_wave_d_status_summary_json_and_reload_stress() {
    ClassicVirtualFileMap vfiles;
    auto make_tile = [](ClassicRgbaColor c) {
        return make_test_png_rgba(4, 4, std::vector<ClassicRgbaColor>(16u, c));
    };
    const ClassicRgbaColor key_primary{0x4C, 0x9D, 0xE3, 0xFF};
    vfiles["base.png"] = make_tile(ClassicRgbaColor{0xF5, 0xF7, 0xEB, 0xFF});
    vfiles["chars/10/d0.png"] = make_tile(key_primary);
    vfiles["chars/10/d1.png"] = make_tile(ClassicRgbaColor{0x20, 0xE8, 0xB0, 0xFF});
    vfiles["chars/10/p_det.png"] = make_tile(ClassicRgbaColor{0xE8, 0x30, 0x30, 0xFF});

    const std::string base_manifest = R"({
        "format_version": 1,
        "pack_name": "WaveDSummaryPack",
        "sheets": { "main": "base.png" },
        "sprites": {
            "ball_spin_0": { "sheet": "main", "x": 0, "y": 0, "w": 4, "h": 4, "palette_swap": false }
        }
    })";
    const std::string char_ok = R"({
        "version": 1,
        "characters": [
            {
                "id": 10,
                "kit_palette": { "jersey_primary": 552120575 },
                "field_clips": {
                    "dribble": { "frames": ["chars/10/d0.png", "chars/10/d1.png"], "frame_ticks": 2, "loop": true }
                },
                "portraits": { "determined": "chars/10/p_det.png" }
            }
        ]
    })";

    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() / "cmj_sprint14_wave_d_stress";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir / "chars" / "10", ec);

    auto write_bytes = [](const std::filesystem::path& p, const std::vector<std::uint8_t>& b) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    };
    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
    };

    write_bytes(tmp_dir / "base.png", vfiles["base.png"]);
    write_bytes(tmp_dir / "chars" / "10" / "d0.png", vfiles["chars/10/d0.png"]);
    write_bytes(tmp_dir / "chars" / "10" / "d1.png", vfiles["chars/10/d1.png"]);
    write_bytes(tmp_dir / "chars" / "10" / "p_det.png", vfiles["chars/10/p_det.png"]);
    write_text(tmp_dir / "sprite_pack.json", base_manifest);
    write_text(tmp_dir / "character_assets.json", char_ok);

    ClassicSpritePackRenderer renderer;
    std::string err;
    REQUIRE(renderer.try_reload_manifest_file_atomic(tmp_dir / "sprite_pack.json", &err));

    const auto sum0 = renderer.summarize_character_assets_status();
    REQUIRE(sum0.companion_profile_count == 1u);
    REQUIRE(sum0.actor_clip_count == 1u);
    REQUIRE(sum0.portrait_clip_count == 1u);
    REQUIRE(sum0.actor_kit_override_count == 1u);
    REQUIRE(sum0.unresolved_character_asset_count == 0u);
    REQUIRE(sum0.loaded_sprite_count == 4u);
    REQUIRE(sum0.active_clip_count == 2u);
    REQUIRE(sum0.reload_ok_count == 1u);
    REQUIRE(sum0.reload_fail_count == 0u);
    REQUIRE(summarize_character_assets_status(nullptr).loaded_sprite_count == 0u);

    MatchRuntimeState st{};
    st.session.current.field.ball_owner = 10u;
    st.session.current.field.ball_x = 128u;
    st.session.current.field.ball_y = 128u;
    st.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(128u << 8u);
    st.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    const ClassicViewportSpec spec{ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, 1, false, false, true};
    const auto rep = run_classic_sprite_pack_self_check(renderer, st, spec, 10u, "determined", "shot", 64u);
    const std::string json1 = format_classic_sprite_pack_self_check_json(rep, sum0);
    const std::string json2 = format_classic_sprite_pack_self_check_json(rep, sum0);
    REQUIRE(json1 == json2);
    REQUIRE(json1.find("\"companion_profile_count\":1") != std::string::npos);
    REQUIRE(json1.find("\"actor_clip_count\":1") != std::string::npos);
    REQUIRE(json1.find("\"portrait_clip_count\":1") != std::string::npos);
    REQUIRE(json1.find("\"actor_kit_override_count\":1") != std::string::npos);
    REQUIRE(json1.find("\"unresolved_character_asset_count\":0") != std::string::npos);
    REQUIRE(json1.find("\"frame_hashes_rgba\":[") != std::string::npos);

    // 24-cycle atomic partial-reload, malformed JSON, traversal & trilingual AR/EN/JA toast stress
    for (int iter = 0; iter < 24; ++iter) {
        const bool expect_ok = (iter % 3) == 2;
        if (expect_ok) {
            write_text(tmp_dir / "character_assets.json", char_ok);
            REQUIRE(renderer.try_reload_manifest_file_atomic(tmp_dir / "sprite_pack.json", &err));
            REQUIRE(err.empty());
            REQUIRE(renderer.unresolved_character_asset_count() == 0u);
        } else {
            const std::string bad_payload = (iter % 2 == 0)
                ? std::string("{ broken_json \n\t\x01")
                : std::string(R"({"version":1,"characters":[{"id":10,"portraits":{"determined":"../escape.png"}}]})");
            write_text(tmp_dir / "character_assets.json", bad_payload);
            REQUIRE(!renderer.try_reload_manifest_file_atomic(tmp_dir / "sprite_pack.json", &err));
            REQUIRE(!err.empty());
            REQUIRE(renderer.reload_telemetry().last_reload_error.size() <= classic_max_reload_error_bytes);
            REQUIRE(renderer.has_animation_clip("actor_10_dribble"));
        }
        const auto tel = renderer.reload_telemetry();
        for (const ClassicLanguage lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
            const std::wstring lbl = classic_sprite_pack_reload_toast_label(expect_ok, lang, &tel);
            REQUIRE(!lbl.empty());
            if (lang == ClassicLanguage::arabic) {
                REQUIRE(lbl.find(L"\u202A") != std::wstring::npos);
            }
        }
    }
    const auto final_sum = renderer.summarize_character_assets_status();
    REQUIRE(final_sum.reload_ok_count == 9u);
    REQUIRE(final_sum.reload_fail_count == 16u);
    REQUIRE(final_sum.unresolved_character_asset_count == 0u);

    std::filesystem::remove_all(tmp_dir, ec);
}

} // namespace

int main() {
    try {
        test_color_and_hex_parsing();
        test_surface_operations_and_conversions();
        test_palettes_and_team_kits();
        test_image_decoders_and_malformed_rejection();
        test_manifest_parsing_and_malformed_rejection();
        test_resolution_priority_overrides_and_blitting();
        test_viewport_and_scene_rendering();
        test_animation_clips_manifest_and_frame_resolution();
        test_wave_d_actor_overrides_facing_ball_spin_and_atomic_reload();
        test_sprint13_wave_a_portrait_action_clips_and_reload_counters();
        test_sprint13_wave_b_team_and_actor_kit_overrides();
        test_sprint13_wave_c_ping_pong_shadow_hints_and_y_depth_sort();
        test_sprint13_wave_d_validation_diagnostics_and_error_recovery();
        test_sprint14_wave_a_deterministic_self_check_and_bgra_parity();
        test_sprint14_wave_b_character_assets_bridge_and_atomic_rollback();
        test_sprint14_wave_c_validator_char_miss_and_multi_actor_parity();
        test_sprint14_wave_d_status_summary_json_and_reload_stress();
        std::cout << "classic_agy_sprite_pack_tests: PASS (" << g_assertions_passed << " assertions)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "classic_agy_sprite_pack_tests: FAIL - " << ex.what() << "\n";
        return 1;
    }
}
