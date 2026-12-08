#include "captain/classic_agy_sprite_pack.hpp"

#include "captain/classic_agy_character_assets.hpp"
#include "captain/classic_agy_mod_roster.hpp"
#include "captain/classic_chr_catalog.hpp"
#include "captain/match_client.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace captain {
namespace {

constexpr int max_image_dimension = 8192;
constexpr int max_json_depth = 64;

int validate_scale(int scale) {
    if (scale < classic_min_sprite_scale || scale > classic_max_sprite_scale) {
        throw std::invalid_argument("Sprite scale must be between 1 and 6");
    }
    return scale;
}

std::size_t checked_surface_bytes(int width, int height, int stride) {
    if (width <= 0 || height <= 0 || width > max_image_dimension || height > max_image_dimension) {
        throw std::invalid_argument("Surface dimensions out of valid range");
    }
    const std::size_t min_stride = static_cast<std::size_t>(width) * 4u;
    if (stride < 0 || static_cast<std::size_t>(stride) < min_stride) {
        throw std::invalid_argument("Surface stride must be at least width * 4 bytes");
    }
    const std::size_t h = static_cast<std::size_t>(height);
    const std::size_t s = static_cast<std::size_t>(stride);
    if (h > std::numeric_limits<std::size_t>::max() / s) {
        throw std::overflow_error("Surface buffer size overflow");
    }
    return h * s;
}

ClassicRgbaColor read_pixel_bytes(const std::uint8_t* ptr, ClassicPixelFormat format) noexcept {
    if (format == ClassicPixelFormat::rgba8888) {
        return {ptr[0], ptr[1], ptr[2], ptr[3]};
    }
    return {ptr[2], ptr[1], ptr[0], ptr[3]};
}

void write_pixel_bytes(std::uint8_t* ptr, ClassicPixelFormat format, ClassicRgbaColor c) noexcept {
    if (format == ClassicPixelFormat::rgba8888) {
        ptr[0] = c.r;
        ptr[1] = c.g;
        ptr[2] = c.b;
        ptr[3] = c.a;
    } else {
        ptr[0] = c.b;
        ptr[1] = c.g;
        ptr[2] = c.r;
        ptr[3] = c.a;
    }
}

std::uint16_t read_le16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8u);
}

std::uint32_t read_le32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) |
           (static_cast<std::uint32_t>(p[3]) << 24u);
}

std::int32_t read_le32_signed(const std::uint8_t* p) noexcept {
    const std::uint32_t u = read_le32(p);
    std::int32_t s = 0;
    std::memcpy(&s, &u, sizeof(s));
    return s;
}

std::uint32_t read_be32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24u) |
           (static_cast<std::uint32_t>(p[1]) << 16u) |
           (static_cast<std::uint32_t>(p[2]) << 8u) |
           static_cast<std::uint32_t>(p[3]);
}

std::uint32_t crc32_ieee(const std::uint8_t* data, std::size_t length) noexcept {
    static const std::array<std::uint32_t, 256> table = []() {
        std::array<std::uint32_t, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            std::uint32_t c = static_cast<std::uint32_t>(i);
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
            }
            if (i < t.size()) {
                t[i] = c;
            }
        }
        return t;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < length; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8u);
    }
    return crc ^ 0xFFFFFFFFu;
}

std::uint32_t adler32_sum(const std::uint8_t* data, std::size_t length) noexcept {
    constexpr std::uint32_t mod_adler = 65521u;
    std::uint32_t a = 1u;
    std::uint32_t b = 0u;
    for (std::size_t i = 0; i < length; ++i) {
        a = (a + data[i]) % mod_adler;
        b = (b + a) % mod_adler;
    }
    return (b << 16u) | a;
}

// ============================================================================
// Pure C++17 RFC 1950 / RFC 1951 (zlib + DEFLATE) Inflate & PNG Decoder
// ============================================================================

struct BitStreamReader {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t byte_pos = 0;
    std::uint32_t bit_buf = 0;
    int bit_count = 0;

    void fill_bits(int needed) {
        while (bit_count < needed && byte_pos < size) {
            bit_buf |= static_cast<std::uint32_t>(data[byte_pos++]) << bit_count;
            bit_count += 8;
        }
        if (bit_count < needed) {
            throw std::runtime_error("Unexpected end of DEFLATE bitstream");
        }
    }

    std::uint32_t read_bits(int count) {
        if (count == 0) return 0;
        fill_bits(count);
        const std::uint32_t val = bit_buf & ((1u << count) - 1u);
        bit_buf >>= count;
        bit_count -= count;
        return val;
    }

    void align_to_byte() noexcept {
        const int discard = bit_count & 7;
        bit_buf >>= discard;
        bit_count -= discard;
    }

    std::uint16_t read_aligned_u16() {
        align_to_byte();
        if (bit_count >= 16) {
            const std::uint16_t val = static_cast<std::uint16_t>(bit_buf & 0xFFFFu);
            bit_buf >>= 16;
            bit_count -= 16;
            return val;
        }
        if (bit_count == 8) {
            if (byte_pos >= size) throw std::runtime_error("Truncated DEFLATE stored block header");
            const std::uint16_t lo = static_cast<std::uint16_t>(bit_buf & 0xFFu);
            const std::uint16_t hi = data[byte_pos++];
            bit_buf = 0;
            bit_count = 0;
            return static_cast<std::uint16_t>(lo | (hi << 8u));
        }
        if (byte_pos + 2 > size) throw std::runtime_error("Truncated DEFLATE stored block header");
        const std::uint16_t val = read_le16(data + byte_pos);
        byte_pos += 2;
        return val;
    }

    void read_aligned_bytes(std::uint8_t* dst, std::size_t len) {
        align_to_byte();
        std::size_t copied = 0;
        while (bit_count >= 8 && copied < len) {
            dst[copied++] = static_cast<std::uint8_t>(bit_buf & 0xFFu);
            bit_buf >>= 8;
            bit_count -= 8;
        }
        const std::size_t rem = len - copied;
        if (byte_pos + rem > size) {
            throw std::runtime_error("Truncated DEFLATE stored block payload");
        }
        if (rem > 0) {
            std::memcpy(dst + copied, data + byte_pos, rem);
            byte_pos += rem;
        }
    }
};

struct HuffmanTree {
    static constexpr int max_bits = 15;
    std::array<int, max_bits + 1> count{};
    std::array<int, max_bits + 1> offsets{};
    std::vector<std::uint16_t> symbols{};

    void build(const std::vector<int>& lengths) {
        count.fill(0);
        for (int len : lengths) {
            if (len < 0 || len > max_bits) {
                throw std::runtime_error("Invalid Huffman code length");
            }
            if (len > 0) count[len]++;
        }
        int left = 1;
        for (int len = 1; len <= max_bits; ++len) {
            left <<= 1;
            left -= count[len];
            if (left < 0) {
                throw std::runtime_error("Oversubscribed Huffman code table");
            }
        }
        offsets[1] = 0;
        for (int len = 1; len < max_bits; ++len) {
            offsets[len + 1] = offsets[len] + count[len];
        }
        std::array<int, max_bits + 1> next_code = offsets;
        const int total = offsets[max_bits] + count[max_bits];
        symbols.assign(static_cast<std::size_t>(total), 0u);
        for (std::size_t sym = 0; sym < lengths.size(); ++sym) {
            const int len = lengths[sym];
            if (len > 0) {
                symbols[static_cast<std::size_t>(next_code[len]++)] = static_cast<std::uint16_t>(sym);
            }
        }
    }

    int decode(BitStreamReader& reader) const {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= max_bits; ++len) {
            code |= static_cast<int>(reader.read_bits(1));
            const int c = count[len];
            if (code - c < first) {
                return static_cast<int>(symbols[static_cast<std::size_t>(index + (code - first))]);
            }
            index += c;
            first += c;
            first <<= 1;
            code <<= 1;
        }
        throw std::runtime_error("Invalid Huffman symbol in DEFLATE stream");
    }
};

void decode_huffman_block(
    BitStreamReader& reader,
    const HuffmanTree& lit_tree,
    const HuffmanTree& dist_tree,
    std::vector<std::uint8_t>& out,
    std::size_t expected_max_size) {
    static constexpr std::array<int, 29> len_base{
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr std::array<int, 29> len_extra{
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr std::array<int, 30> dist_base{
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr std::array<int, 30> dist_extra{
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

    while (true) {
        const int sym = lit_tree.decode(reader);
        if (sym < 256) {
            if (out.size() >= expected_max_size) {
                throw std::runtime_error("DEFLATE stream exceeds expected image output size");
            }
            out.push_back(static_cast<std::uint8_t>(sym));
        } else if (sym == 256) {
            break;
        } else {
            const int len_idx = sym - 257;
            if (len_idx < 0 || len_idx >= 29) {
                throw std::runtime_error("Invalid DEFLATE length code");
            }
            const int length = len_base[static_cast<std::size_t>(len_idx)] +
                               static_cast<int>(reader.read_bits(len_extra[static_cast<std::size_t>(len_idx)]));
            const int dist_sym = dist_tree.decode(reader);
            if (dist_sym < 0 || dist_sym >= 30) {
                throw std::runtime_error("Invalid DEFLATE distance code");
            }
            const std::size_t dist = static_cast<std::size_t>(
                dist_base[static_cast<std::size_t>(dist_sym)] +
                static_cast<int>(reader.read_bits(dist_extra[static_cast<std::size_t>(dist_sym)])));
            if (dist == 0 || dist > out.size()) {
                throw std::runtime_error("DEFLATE back-reference before start of buffer");
            }
            if (out.size() + static_cast<std::size_t>(length) > expected_max_size) {
                throw std::runtime_error("DEFLATE back-reference exceeds expected output size");
            }
            for (int i = 0; i < length; ++i) {
                out.push_back(out[out.size() - dist]);
            }
        }
    }
}

std::vector<std::uint8_t> inflate_zlib(
    const std::uint8_t* data,
    std::size_t size,
    std::size_t expected_max_size) {
    if (!data || size < 6) {
        throw std::runtime_error("Truncated zlib stream");
    }
    const std::uint8_t cmf = data[0];
    const std::uint8_t flg = data[1];
    if ((cmf & 0x0Fu) != 8u || (cmf >> 4u) > 7u) {
        throw std::runtime_error("Unsupported zlib compression method or window");
    }
    if ((((static_cast<unsigned>(cmf) << 8u) | flg) % 31u) != 0u) {
        throw std::runtime_error("Invalid zlib header checksum");
    }
    if ((flg & 0x20u) != 0u) {
        throw std::runtime_error("Preset zlib dictionaries are unsupported in PNG");
    }

    BitStreamReader reader{data + 2, size - 6, 0, 0, 0};
    std::vector<std::uint8_t> out;
    out.reserve(std::min<std::size_t>(expected_max_size, 1024u * 1024u));

    bool final_block = false;
    while (!final_block) {
        final_block = reader.read_bits(1) != 0u;
        const std::uint32_t btype = reader.read_bits(2);
        if (btype == 0u) {
            const std::uint16_t len = reader.read_aligned_u16();
            const std::uint16_t nlen = reader.read_aligned_u16();
            if (static_cast<std::uint16_t>(len ^ 0xFFFFu) != nlen) {
                throw std::runtime_error("Corrupt DEFLATE stored block length");
            }
            if (out.size() + len > expected_max_size) {
                throw std::runtime_error("DEFLATE stored block exceeds expected output size");
            }
            const std::size_t old_size = out.size();
            out.resize(old_size + len);
            if (len > 0) {
                reader.read_aligned_bytes(out.data() + old_size, len);
            }
        } else if (btype == 1u) {
            std::vector<int> lit_lengths(288, 0);
            for (int i = 0; i <= 143; ++i) lit_lengths[static_cast<std::size_t>(i)] = 8;
            for (int i = 144; i <= 255; ++i) lit_lengths[static_cast<std::size_t>(i)] = 9;
            for (int i = 256; i <= 279; ++i) lit_lengths[static_cast<std::size_t>(i)] = 7;
            for (int i = 280; i <= 287; ++i) lit_lengths[static_cast<std::size_t>(i)] = 8;
            std::vector<int> dist_lengths(32, 5);
            HuffmanTree lit_tree;
            HuffmanTree dist_tree;
            lit_tree.build(lit_lengths);
            dist_tree.build(dist_lengths);
            decode_huffman_block(reader, lit_tree, dist_tree, out, expected_max_size);
        } else if (btype == 2u) {
            static constexpr std::array<int, 19> cl_order{
                16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const std::size_t hlit = 257u + reader.read_bits(5);
            const std::size_t hdist = 1u + reader.read_bits(5);
            const std::size_t hclen = 4u + reader.read_bits(4);
            if (hlit > 286u || hdist > 30u || hclen > 19u) {
                throw std::runtime_error("Invalid dynamic Huffman code counts");
            }
            std::vector<int> cl_lengths(19, 0);
            for (std::size_t i = 0; i < hclen; ++i) {
                cl_lengths[static_cast<std::size_t>(cl_order[i])] = static_cast<int>(reader.read_bits(3));
            }
            HuffmanTree cl_tree;
            cl_tree.build(cl_lengths);

            std::vector<int> all_lengths;
            all_lengths.reserve(hlit + hdist);
            while (all_lengths.size() < hlit + hdist) {
                const int sym = cl_tree.decode(reader);
                if (sym < 16) {
                    all_lengths.push_back(sym);
                } else {
                    int rep = 0;
                    int val = 0;
                    if (sym == 16) {
                        if (all_lengths.empty()) throw std::runtime_error("Invalid DEFLATE code length repeat");
                        val = all_lengths.back();
                        rep = 3 + static_cast<int>(reader.read_bits(2));
                    } else if (sym == 17) {
                        rep = 3 + static_cast<int>(reader.read_bits(3));
                    } else if (sym == 18) {
                        rep = 11 + static_cast<int>(reader.read_bits(7));
                    } else {
                        throw std::runtime_error("Invalid code-length symbol in DEFLATE");
                    }
                    if (all_lengths.size() + static_cast<std::size_t>(rep) > hlit + hdist) {
                        throw std::runtime_error("DEFLATE dynamic code length overflow");
                    }
                    for (int r = 0; r < rep; ++r) {
                        all_lengths.push_back(val);
                    }
                }
            }
            std::vector<int> lit_lengths(all_lengths.begin(), all_lengths.begin() + static_cast<std::ptrdiff_t>(hlit));
            std::vector<int> dist_lengths(all_lengths.begin() + static_cast<std::ptrdiff_t>(hlit), all_lengths.end());
            if (lit_lengths.size() <= 256 || lit_lengths[256] == 0) {
                throw std::runtime_error("DEFLATE dynamic block missing end-of-block symbol");
            }
            HuffmanTree lit_tree;
            HuffmanTree dist_tree;
            lit_tree.build(lit_lengths);
            dist_tree.build(dist_lengths);
            decode_huffman_block(reader, lit_tree, dist_tree, out, expected_max_size);
        } else {
            throw std::runtime_error("Invalid DEFLATE block type 3");
        }
    }

    const std::uint32_t expected_adler = read_be32(data + size - 4);
    const std::uint32_t actual_adler = adler32_sum(out.data(), out.size());
    if (expected_adler != actual_adler) {
        throw std::runtime_error("PNG zlib Adler-32 checksum mismatch");
    }
    return out;
}

std::uint8_t paeth_predictor(int a, int b, int c) noexcept {
    const int p = a + b - c;
    const int pa = std::abs(p - a);
    const int pb = std::abs(p - b);
    const int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<std::uint8_t>(a);
    if (pb <= pc) return static_cast<std::uint8_t>(b);
    return static_cast<std::uint8_t>(c);
}

ClassicRgbaSurface decode_png_bytes(const std::uint8_t* data, std::size_t size) {
    static constexpr std::array<std::uint8_t, 8> png_sig{0x89u, 'P', 'N', 'G', '\r', '\n', 0x1Au, '\n'};
    if (!data || size < 8 + 12 + 13 + 12 || !std::equal(png_sig.begin(), png_sig.end(), data)) {
        throw std::runtime_error("Invalid PNG signature");
    }

    std::size_t pos = 8;
    bool seen_ihdr = false;
    bool seen_iend = false;
    int width = 0;
    int height = 0;
    std::uint8_t bit_depth = 0;
    std::uint8_t color_type = 0;
    std::vector<std::uint8_t> idat_bytes;
    std::vector<ClassicRgbaColor> plte;
    std::vector<std::uint8_t> trns;

    while (pos < size) {
        if (pos + 12 > size) {
            throw std::runtime_error("Truncated PNG chunk header");
        }
        const std::uint32_t chunk_len = read_be32(data + pos);
        const char* type_ptr = reinterpret_cast<const char*>(data + pos + 4);
        const std::string_view chunk_type(type_ptr, 4);
        pos += 8;
        if (chunk_len > size - pos || pos + chunk_len + 4 > size) {
            throw std::runtime_error("Truncated PNG chunk payload");
        }
        const std::uint8_t* chunk_data = data + pos;
        const std::uint32_t expected_crc = read_be32(chunk_data + chunk_len);
        const std::uint32_t actual_crc = crc32_ieee(data + pos - 4, 4u + chunk_len);
        if (expected_crc != actual_crc) {
            throw std::runtime_error("Corrupt PNG chunk CRC");
        }
        pos += chunk_len + 4;

        if (!seen_ihdr) {
            if (chunk_type != "IHDR" || chunk_len != 13) {
                throw std::runtime_error("PNG must start with valid 13-byte IHDR");
            }
            const std::uint32_t w_u32 = read_be32(chunk_data);
            const std::uint32_t h_u32 = read_be32(chunk_data + 4);
            if (w_u32 == 0 || h_u32 == 0 ||
                w_u32 > static_cast<std::uint32_t>(max_image_dimension) ||
                h_u32 > static_cast<std::uint32_t>(max_image_dimension)) {
                throw std::runtime_error("PNG dimensions out of range");
            }
            width = static_cast<int>(w_u32);
            height = static_cast<int>(h_u32);
            bit_depth = chunk_data[8];
            color_type = chunk_data[9];
            if (chunk_data[10] != 0 || chunk_data[11] != 0 || chunk_data[12] != 0) {
                throw std::runtime_error("Unsupported PNG compression/filter/interlace method");
            }
            seen_ihdr = true;
        } else if (chunk_type == "PLTE") {
            if ((chunk_len % 3u) != 0 || chunk_len == 0 || chunk_len > 256u * 3u) {
                throw std::runtime_error("Invalid PNG PLTE chunk");
            }
            plte.resize(chunk_len / 3u);
            for (std::size_t i = 0; i < plte.size(); ++i) {
                plte[i] = {chunk_data[i * 3u], chunk_data[i * 3u + 1u], chunk_data[i * 3u + 2u], 255u};
            }
        } else if (chunk_type == "tRNS") {
            trns.assign(chunk_data, chunk_data + chunk_len);
        } else if (chunk_type == "IDAT") {
            idat_bytes.insert(idat_bytes.end(), chunk_data, chunk_data + chunk_len);
        } else if (chunk_type == "IEND") {
            seen_iend = true;
            break;
        }
    }

    if (!seen_ihdr || !seen_iend || idat_bytes.empty()) {
        throw std::runtime_error("Incomplete PNG image stream");
    }

    int channels = 0;
    bool valid_combo = false;
    switch (color_type) {
    case 0: // Grayscale
        channels = 1;
        valid_combo = (bit_depth == 1 || bit_depth == 2 || bit_depth == 4 || bit_depth == 8 || bit_depth == 16);
        break;
    case 2: // Truecolor RGB
        channels = 3;
        valid_combo = (bit_depth == 8 || bit_depth == 16);
        break;
    case 3: // Indexed palette
        channels = 1;
        valid_combo = (bit_depth == 1 || bit_depth == 2 || bit_depth == 4 || bit_depth == 8);
        if (plte.empty()) throw std::runtime_error("Indexed PNG missing PLTE chunk");
        break;
    case 4: // Grayscale + Alpha
        channels = 2;
        valid_combo = (bit_depth == 8 || bit_depth == 16);
        break;
    case 6: // RGBA
        channels = 4;
        valid_combo = (bit_depth == 8 || bit_depth == 16);
        break;
    default:
        break;
    }
    if (!valid_combo) {
        throw std::runtime_error("Unsupported PNG bit depth or color type");
    }

    if (color_type == 3 && !trns.empty()) {
        for (std::size_t i = 0; i < trns.size() && i < plte.size(); ++i) {
            plte[i].a = trns[i];
        }
    }

    const std::size_t bits_per_pixel = static_cast<std::size_t>(channels) * static_cast<std::size_t>(bit_depth);
    const std::size_t scanline_bytes = (static_cast<std::size_t>(width) * bits_per_pixel + 7u) / 8u;
    const std::size_t filter_bpp = std::max<std::size_t>(1u, bits_per_pixel / 8u);
    const std::size_t raw_size = static_cast<std::size_t>(height) * (1u + scanline_bytes);

    const std::vector<std::uint8_t> raw = inflate_zlib(idat_bytes.data(), idat_bytes.size(), raw_size);
    if (raw.size() != raw_size) {
        throw std::runtime_error("PNG decompressed byte count mismatch");
    }

    std::vector<std::uint8_t> prev_row(scanline_bytes, 0);
    std::vector<std::uint8_t> curr_row(scanline_bytes, 0);
    ClassicRgbaSurface out = ClassicRgbaSurface::create(width, height, ClassicPixelFormat::rgba8888);

    const auto read_sample = [&](const std::vector<std::uint8_t>& row, int pixel_x, int channel) -> std::uint16_t {
        if (bit_depth == 8) {
            return row[static_cast<std::size_t>(pixel_x) * static_cast<std::size_t>(channels) + static_cast<std::size_t>(channel)];
        }
        if (bit_depth == 16) {
            const std::size_t idx = (static_cast<std::size_t>(pixel_x) * static_cast<std::size_t>(channels) + static_cast<std::size_t>(channel)) * 2u;
            return static_cast<std::uint16_t>((static_cast<std::uint16_t>(row[idx]) << 8u) | row[idx + 1u]);
        }
        const std::size_t bit_offset = static_cast<std::size_t>(pixel_x) * static_cast<std::size_t>(bit_depth);
        const std::size_t byte_idx = bit_offset / 8u;
        const int shift = 8 - static_cast<int>(bit_depth) - static_cast<int>(bit_offset % 8u);
        const std::uint8_t mask = static_cast<std::uint8_t>((1u << bit_depth) - 1u);
        return static_cast<std::uint16_t>((row[byte_idx] >> shift) & mask);
    };

    const auto scale_gray = [&](std::uint16_t v) -> std::uint8_t {
        if (bit_depth == 8) return static_cast<std::uint8_t>(v);
        if (bit_depth == 16) return static_cast<std::uint8_t>(v >> 8u);
        const int max_val = (1 << bit_depth) - 1;
        return static_cast<std::uint8_t>((static_cast<int>(v) * 255 + max_val / 2) / max_val);
    };

    for (int y = 0; y < height; ++y) {
        const std::uint8_t* src_scan = raw.data() + static_cast<std::size_t>(y) * (1u + scanline_bytes);
        const std::uint8_t filter_type = src_scan[0];
        const std::uint8_t* filtered = src_scan + 1;
        for (std::size_t x = 0; x < scanline_bytes; ++x) {
            const std::uint8_t a = x >= filter_bpp ? curr_row[x - filter_bpp] : 0u;
            const std::uint8_t b = prev_row[x];
            const std::uint8_t c = x >= filter_bpp ? prev_row[x - filter_bpp] : 0u;
            std::uint8_t recon = 0;
            switch (filter_type) {
            case 0: recon = filtered[x]; break;
            case 1: recon = static_cast<std::uint8_t>(filtered[x] + a); break;
            case 2: recon = static_cast<std::uint8_t>(filtered[x] + b); break;
            case 3: recon = static_cast<std::uint8_t>(filtered[x] + ((static_cast<int>(a) + static_cast<int>(b)) >> 1)); break;
            case 4: recon = static_cast<std::uint8_t>(filtered[x] + paeth_predictor(a, b, c)); break;
            default: throw std::runtime_error("Unsupported PNG scanline filter type");
            }
            curr_row[x] = recon;
        }

        std::uint8_t* dst_row = out.row_bytes(y);
        for (int x = 0; x < width; ++x) {
            ClassicRgbaColor color{};
            if (color_type == 6) {
                const int shift = bit_depth == 16 ? 8 : 0;
                color = {
                    static_cast<std::uint8_t>(read_sample(curr_row, x, 0) >> shift),
                    static_cast<std::uint8_t>(read_sample(curr_row, x, 1) >> shift),
                    static_cast<std::uint8_t>(read_sample(curr_row, x, 2) >> shift),
                    static_cast<std::uint8_t>(read_sample(curr_row, x, 3) >> shift),
                };
            } else if (color_type == 2) {
                const int shift = bit_depth == 16 ? 8 : 0;
                const std::uint16_t r_raw = read_sample(curr_row, x, 0);
                const std::uint16_t g_raw = read_sample(curr_row, x, 1);
                const std::uint16_t b_raw = read_sample(curr_row, x, 2);
                std::uint8_t alpha = 255u;
                if (trns.size() >= 6) {
                    const std::uint16_t tr = static_cast<std::uint16_t>((trns[0] << 8u) | trns[1]);
                    const std::uint16_t tg = static_cast<std::uint16_t>((trns[2] << 8u) | trns[3]);
                    const std::uint16_t tb = static_cast<std::uint16_t>((trns[4] << 8u) | trns[5]);
                    if (r_raw == tr && g_raw == tg && b_raw == tb) alpha = 0u;
                }
                color = {
                    static_cast<std::uint8_t>(r_raw >> shift),
                    static_cast<std::uint8_t>(g_raw >> shift),
                    static_cast<std::uint8_t>(b_raw >> shift),
                    alpha,
                };
            } else if (color_type == 3) {
                const std::size_t idx = static_cast<std::size_t>(read_sample(curr_row, x, 0));
                if (idx >= plte.size()) throw std::runtime_error("PNG palette index out of range");
                color = plte[idx];
            } else if (color_type == 0) {
                const std::uint16_t raw_g = read_sample(curr_row, x, 0);
                const std::uint8_t g = scale_gray(raw_g);
                std::uint8_t alpha = 255u;
                if (trns.size() >= 2) {
                    const std::uint16_t tg = static_cast<std::uint16_t>((trns[0] << 8u) | trns[1]);
                    if (raw_g == tg) alpha = 0u;
                }
                color = {g, g, g, alpha};
            } else if (color_type == 4) {
                const int shift = bit_depth == 16 ? 8 : 0;
                const std::uint8_t g = static_cast<std::uint8_t>(read_sample(curr_row, x, 0) >> shift);
                const std::uint8_t a = static_cast<std::uint8_t>(read_sample(curr_row, x, 1) >> shift);
                color = {g, g, g, a};
            }
            write_pixel_bytes(dst_row + static_cast<std::size_t>(x) * 4u, ClassicPixelFormat::rgba8888, color);
        }
        std::swap(prev_row, curr_row);
    }
    return out;
}

// ============================================================================
// Pure C++17 BMP, TGA, PAM Decoders
// ============================================================================

ClassicRgbaSurface decode_bmp_bytes(const std::uint8_t* data, std::size_t size) {
    if (!data || size < 54 || data[0] != 'B' || data[1] != 'M') {
        throw std::runtime_error("Invalid BMP header");
    }
    const std::uint32_t pixel_offset = read_le32(data + 10);
    const std::uint32_t dib_size = read_le32(data + 14);
    if (dib_size < 40 || 14u + dib_size > size || pixel_offset > size) {
        throw std::runtime_error("Invalid or truncated BMP DIB header");
    }
    const std::int32_t raw_w = read_le32_signed(data + 18);
    const std::int32_t raw_h = read_le32_signed(data + 22);
    const std::uint16_t planes = read_le16(data + 26);
    const std::uint16_t bpp = read_le16(data + 28);
    const std::uint32_t compression = read_le32(data + 30);

    if (planes != 1 || raw_w <= 0 || raw_h == 0 ||
        raw_w > max_image_dimension || std::abs(static_cast<long long>(raw_h)) > max_image_dimension) {
        throw std::runtime_error("Unsupported BMP dimensions or plane count");
    }
    if ((bpp != 24 && bpp != 32) || (compression != 0u && compression != 3u)) {
        throw std::runtime_error("Only uncompressed 24bpp/32bpp BMP is supported");
    }

    const int width = raw_w;
    const bool top_down = raw_h < 0;
    const int height = top_down ? -raw_h : raw_h;
    const std::size_t src_row_stride =
        ((static_cast<std::size_t>(width) * static_cast<std::size_t>(bpp) + 31u) / 32u) * 4u;
    if (pixel_offset + src_row_stride * static_cast<std::size_t>(height) > size) {
        throw std::runtime_error("Truncated BMP pixel payload");
    }

    // Default BGRA channel byte indices for BI_RGB; adjust for BI_BITFIELDS if provided.
    int r_shift = 16, g_shift = 8, b_shift = 0, a_shift = 24;
    bool has_alpha_mask = (bpp == 32 && compression == 0);
    if (compression == 3u) {
        if (bpp != 32) throw std::runtime_error("BMP BI_BITFIELDS requires 32bpp");
        const std::uint32_t* masks_base = nullptr;
        std::array<std::uint32_t, 4> masks{};
        if (dib_size >= 56) {
            for (int i = 0; i < 4; ++i) masks[static_cast<std::size_t>(i)] = read_le32(data + 54 + i * 4);
            masks_base = masks.data();
        } else if (14u + dib_size + 12u <= pixel_offset) {
            for (int i = 0; i < 3; ++i) masks[static_cast<std::size_t>(i)] = read_le32(data + 14 + dib_size + i * 4);
            masks[3] = ~(masks[0] | masks[1] | masks[2]);
            masks_base = masks.data();
        }
        if (masks_base) {
            const auto find_shift = [](std::uint32_t mask) -> int {
                if (mask == 0) return -1;
                for (int s = 0; s <= 24; s += 8) {
                    if (mask == (0xFFu << s)) return s;
                }
                return -2;
            };
            r_shift = find_shift(masks[0]);
            g_shift = find_shift(masks[1]);
            b_shift = find_shift(masks[2]);
            a_shift = find_shift(masks[3]);
            if (r_shift < 0 || g_shift < 0 || b_shift < 0 || a_shift == -2) {
                throw std::runtime_error("Unsupported BMP bitfield mask layout");
            }
            has_alpha_mask = (a_shift >= 0);
        }
    }

    ClassicRgbaSurface out = ClassicRgbaSurface::create(width, height, ClassicPixelFormat::rgba8888);
    for (int y = 0; y < height; ++y) {
        const int src_y = top_down ? y : (height - 1 - y);
        const std::uint8_t* src_row = data + pixel_offset + static_cast<std::size_t>(src_y) * src_row_stride;
        std::uint8_t* dst_row = out.row_bytes(y);
        for (int x = 0; x < width; ++x) {
            ClassicRgbaColor c{};
            if (bpp == 24) {
                const std::uint8_t* p = src_row + static_cast<std::size_t>(x) * 3u;
                c = {p[2], p[1], p[0], 255u};
            } else {
                const std::uint32_t px = read_le32(src_row + static_cast<std::size_t>(x) * 4u);
                c = {
                    static_cast<std::uint8_t>((px >> r_shift) & 0xFFu),
                    static_cast<std::uint8_t>((px >> g_shift) & 0xFFu),
                    static_cast<std::uint8_t>((px >> b_shift) & 0xFFu),
                    has_alpha_mask ? static_cast<std::uint8_t>((px >> a_shift) & 0xFFu) : std::uint8_t{255u},
                };
            }
            write_pixel_bytes(dst_row + static_cast<std::size_t>(x) * 4u, ClassicPixelFormat::rgba8888, c);
        }
    }
    return out;
}

ClassicRgbaSurface decode_tga_bytes(const std::uint8_t* data, std::size_t size) {
    if (!data || size < 18) {
        throw std::runtime_error("Truncated TGA header");
    }
    const std::uint8_t id_len = data[0];
    const std::uint8_t color_map_type = data[1];
    const std::uint8_t image_type = data[2];
    const int width = static_cast<int>(read_le16(data + 12));
    const int height = static_cast<int>(read_le16(data + 14));
    const std::uint8_t bpp = data[16];
    const std::uint8_t descriptor = data[17];

    if (color_map_type != 0 || width <= 0 || height <= 0 ||
        width > max_image_dimension || height > max_image_dimension) {
        throw std::runtime_error("Unsupported TGA dimensions or color map");
    }
    const bool rle = (image_type == 10 || image_type == 11);
    const bool gray = (image_type == 3 || image_type == 11);
    const bool true_color = (image_type == 2 || image_type == 10);
    if (!gray && !true_color) {
        throw std::runtime_error("Unsupported TGA image type");
    }
    if ((gray && bpp != 8) || (true_color && bpp != 24 && bpp != 32)) {
        throw std::runtime_error("Unsupported TGA bits per pixel");
    }

    std::size_t pos = 18u + static_cast<std::size_t>(id_len);
    if (pos > size) {
        throw std::runtime_error("Truncated TGA image ID");
    }

    const std::size_t pixel_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const std::size_t bytes_pp = bpp / 8u;
    std::vector<ClassicRgbaColor> decoded(pixel_count);

    const auto read_tga_pixel = [&](const std::uint8_t* p) -> ClassicRgbaColor {
        if (bpp == 8) return {p[0], p[0], p[0], 255u};
        if (bpp == 24) return {p[2], p[1], p[0], 255u};
        return {p[2], p[1], p[0], p[3]};
    };

    if (!rle) {
        if (pos + pixel_count * bytes_pp > size) {
            throw std::runtime_error("Truncated uncompressed TGA payload");
        }
        for (std::size_t i = 0; i < pixel_count; ++i) {
            decoded[i] = read_tga_pixel(data + pos + i * bytes_pp);
        }
    } else {
        std::size_t idx = 0;
        while (idx < pixel_count) {
            if (pos >= size) throw std::runtime_error("Truncated RLE TGA stream");
            const std::uint8_t packet = data[pos++];
            const std::size_t run_len = static_cast<std::size_t>(packet & 0x7Fu) + 1u;
            if (idx + run_len > pixel_count) throw std::runtime_error("TGA RLE packet overflows image");
            if ((packet & 0x80u) != 0) {
                if (pos + bytes_pp > size) throw std::runtime_error("Truncated TGA RLE pixel");
                const ClassicRgbaColor c = read_tga_pixel(data + pos);
                pos += bytes_pp;
                for (std::size_t r = 0; r < run_len; ++r) decoded[idx++] = c;
            } else {
                if (pos + run_len * bytes_pp > size) throw std::runtime_error("Truncated TGA raw run");
                for (std::size_t r = 0; r < run_len; ++r) {
                    decoded[idx++] = read_tga_pixel(data + pos);
                    pos += bytes_pp;
                }
            }
        }
    }

    const bool top_origin = (descriptor & 0x20u) != 0;
    const bool right_origin = (descriptor & 0x10u) != 0;
    ClassicRgbaSurface out = ClassicRgbaSurface::create(width, height, ClassicPixelFormat::rgba8888);
    for (int y = 0; y < height; ++y) {
        const int src_y = top_origin ? y : (height - 1 - y);
        std::uint8_t* dst_row = out.row_bytes(y);
        for (int x = 0; x < width; ++x) {
            const int src_x = right_origin ? (width - 1 - x) : x;
            const ClassicRgbaColor c = decoded[static_cast<std::size_t>(src_y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(src_x)];
            write_pixel_bytes(dst_row + static_cast<std::size_t>(x) * 4u, ClassicPixelFormat::rgba8888, c);
        }
    }
    return out;
}

ClassicRgbaSurface decode_pam_bytes(const std::uint8_t* data, std::size_t size) {
    if (!data || size < 10 || data[0] != 'P' || data[1] != '7' || (data[2] != '\n' && data[2] != '\r')) {
        throw std::runtime_error("Invalid PAM P7 magic");
    }
    std::size_t pos = 2;
    int width = 0;
    int height = 0;
    int depth = 0;
    int maxval = 0;
    std::string tupltype;
    bool endhdr = false;

    while (pos < size) {
        if (data[pos] == '\r' || data[pos] == '\n') {
            ++pos;
            continue;
        }
        std::size_t line_end = pos;
        while (line_end < size && data[line_end] != '\n' && data[line_end] != '\r') {
            ++line_end;
        }
        const std::string_view line(reinterpret_cast<const char*>(data + pos), line_end - pos);
        pos = line_end;
        if (pos < size && data[pos] == '\r') ++pos;
        if (pos < size && data[pos] == '\n') ++pos;

        if (line.empty() || line[0] == '#') continue;
        if (line == "ENDHDR") {
            endhdr = true;
            break;
        }
        const std::size_t sp = line.find_first_of(" \t");
        if (sp == std::string_view::npos) {
            throw std::runtime_error("Malformed PAM header line");
        }
        const std::string_view key = line.substr(0, sp);
        std::string_view val = line.substr(sp + 1);
        while (!val.empty() && (val.front() == ' ' || val.front() == '\t')) val.remove_prefix(1);
        const auto parse_int = [](std::string_view s) -> int {
            if (s.empty()) throw std::runtime_error("Empty PAM numeric field");
            int v = 0;
            for (char ch : s) {
                if (ch < '0' || ch > '9') throw std::runtime_error("Invalid PAM integer");
                if (v > (std::numeric_limits<int>::max() - 9) / 10) throw std::runtime_error("PAM integer overflow");
                v = v * 10 + (ch - '0');
            }
            return v;
        };
        if (key == "WIDTH") width = parse_int(val);
        else if (key == "HEIGHT") height = parse_int(val);
        else if (key == "DEPTH") depth = parse_int(val);
        else if (key == "MAXVAL") maxval = parse_int(val);
        else if (key == "TUPLTYPE") tupltype = std::string(val);
    }

    if (!endhdr || width <= 0 || height <= 0 || width > max_image_dimension || height > max_image_dimension ||
        depth < 1 || depth > 4 || maxval != 255) {
        throw std::runtime_error("Unsupported or incomplete PAM header");
    }
    const std::size_t payload = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * static_cast<std::size_t>(depth);
    if (pos + payload > size) {
        throw std::runtime_error("Truncated PAM pixel payload");
    }

    ClassicRgbaSurface out = ClassicRgbaSurface::create(width, height, ClassicPixelFormat::rgba8888);
    const std::uint8_t* src = data + pos;
    for (int y = 0; y < height; ++y) {
        std::uint8_t* dst_row = out.row_bytes(y);
        for (int x = 0; x < width; ++x) {
            const std::uint8_t* p = src + (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * static_cast<std::size_t>(depth);
            ClassicRgbaColor c{};
            if (depth == 1) c = {p[0], p[0], p[0], 255u};
            else if (depth == 2) c = {p[0], p[0], p[0], p[1]};
            else if (depth == 3) c = {p[0], p[1], p[2], 255u};
            else c = {p[0], p[1], p[2], p[3]};
            write_pixel_bytes(dst_row + static_cast<std::size_t>(x) * 4u, ClassicPixelFormat::rgba8888, c);
        }
    }
    return out;
}

// ============================================================================
// Pure C++17 RFC 8259 JSON Parser
// ============================================================================

struct JsonValue {
    enum class Kind { null_val, bool_val, number_val, string_val, array_val, object_val };
    Kind kind = Kind::null_val;
    bool bool_v = false;
    double number_v = 0.0;
    std::int64_t int_v = 0;
    bool is_integer = false;
    std::string string_v{};
    std::vector<JsonValue> array_v{};
    std::unordered_map<std::string, JsonValue> object_v{};

    const JsonValue* find(std::string_view key) const {
        if (kind != Kind::object_val) return nullptr;
        const auto it = object_v.find(std::string(key));
        return it == object_v.end() ? nullptr : &it->second;
    }

    int as_int(std::string_view context) const {
        if (kind != Kind::number_val || !is_integer ||
            int_v < std::numeric_limits<int>::min() || int_v > std::numeric_limits<int>::max()) {
            throw std::invalid_argument("Expected integer for " + std::string(context));
        }
        return static_cast<int>(int_v);
    }

    bool as_bool(std::string_view context) const {
        if (kind != Kind::bool_val) {
            throw std::invalid_argument("Expected boolean for " + std::string(context));
        }
        return bool_v;
    }

    const std::string& as_string(std::string_view context) const {
        if (kind != Kind::string_val) {
            throw std::invalid_argument("Expected string for " + std::string(context));
        }
        return string_v;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view text) : text_(text) {}

    JsonValue parse_root() {
        skip_ws();
        JsonValue val = parse_value(0);
        skip_ws();
        if (pos_ != text_.size()) {
            throw std::invalid_argument("Unexpected trailing characters in JSON manifest");
        }
        return val;
    }

private:
    std::string_view text_;
    std::size_t pos_ = 0;

    void skip_ws() noexcept {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= text_.size()) {
            throw std::invalid_argument("Unexpected end of JSON manifest");
        }
        return text_[pos_];
    }

    char consume() {
        const char c = peek();
        ++pos_;
        return c;
    }

    JsonValue parse_value(int depth) {
        if (depth > max_json_depth) {
            throw std::invalid_argument("JSON nesting depth exceeded limit");
        }
        skip_ws();
        const char c = peek();
        if (c == '{') return parse_object(depth + 1);
        if (c == '[') return parse_array(depth + 1);
        if (c == '"') {
            JsonValue v;
            v.kind = JsonValue::Kind::string_val;
            v.string_v = parse_string();
            return v;
        }
        if (c == 't') return parse_literal("true", true);
        if (c == 'f') return parse_literal("false", false);
        if (c == 'n') return parse_null();
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
        throw std::invalid_argument("Unexpected JSON token");
    }

    JsonValue parse_literal(std::string_view lit, bool value) {
        if (text_.substr(pos_, lit.size()) != lit) {
            throw std::invalid_argument("Invalid JSON boolean literal");
        }
        pos_ += lit.size();
        JsonValue v;
        v.kind = JsonValue::Kind::bool_val;
        v.bool_v = value;
        return v;
    }

    JsonValue parse_null() {
        if (text_.substr(pos_, 4) != "null") {
            throw std::invalid_argument("Invalid JSON null literal");
        }
        pos_ += 4;
        return JsonValue{};
    }

    static std::uint32_t parse_hex4(std::string_view s) {
        std::uint32_t v = 0;
        for (char c : s) {
            v <<= 4u;
            if (c >= '0' && c <= '9') v |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint32_t>(10 + (c - 'a'));
            else if (c >= 'A' && c <= 'F') v |= static_cast<std::uint32_t>(10 + (c - 'A'));
            else throw std::invalid_argument("Invalid \\uXXXX hex escape in JSON string");
        }
        return v;
    }

    static void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    std::string parse_string() {
        if (consume() != '"') throw std::invalid_argument("Expected '\"'");
        std::string out;
        while (pos_ < text_.size()) {
            const unsigned char uc = static_cast<unsigned char>(consume());
            if (uc == '"') return out;
            if (uc < 0x20u) throw std::invalid_argument("Unescaped control character in JSON string");
            if (uc != '\\') {
                out.push_back(static_cast<char>(uc));
                continue;
            }
            const char esc = consume();
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (pos_ + 4 > text_.size()) throw std::invalid_argument("Truncated \\uXXXX escape");
                std::uint32_t cp = parse_hex4(text_.substr(pos_, 4));
                pos_ += 4;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (pos_ + 6 > text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u') {
                        throw std::invalid_argument("Unpaired UTF-16 high surrogate in JSON string");
                    }
                    const std::uint32_t lo = parse_hex4(text_.substr(pos_ + 2, 4));
                    if (lo < 0xDC00u || lo > 0xDFFFu) {
                        throw std::invalid_argument("Invalid UTF-16 low surrogate in JSON string");
                    }
                    pos_ += 6;
                    cp = 0x10000u + (((cp - 0xD800u) << 10u) | (lo - 0xDC00u));
                }
                append_utf8(out, cp);
                break;
            }
            default:
                throw std::invalid_argument("Unsupported JSON escape sequence");
            }
        }
        throw std::invalid_argument("Unterminated JSON string");
    }

    JsonValue parse_number() {
        const std::size_t start = pos_;
        if (text_[pos_] == '-') ++pos_;
        if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
            throw std::invalid_argument("Invalid JSON number");
        }
        if (text_[pos_] == '0') {
            ++pos_;
            if (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                throw std::invalid_argument("Leading zeros disallowed in JSON numbers");
            }
        } else {
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        bool is_float = false;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
                throw std::invalid_argument("Invalid fraction in JSON number");
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
                throw std::invalid_argument("Invalid exponent in JSON number");
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        const std::string num_str(text_.substr(start, pos_ - start));
        JsonValue v;
        v.kind = JsonValue::Kind::number_val;
        v.number_v = std::stod(num_str);
        if (!is_float) {
            try {
                std::size_t idx = 0;
                v.int_v = std::stoll(num_str, &idx, 10);
                v.is_integer = (idx == num_str.size());
            } catch (...) {
                v.is_integer = false;
            }
        }
        return v;
    }

    JsonValue parse_array(int depth) {
        consume(); // '['
        JsonValue v;
        v.kind = JsonValue::Kind::array_val;
        skip_ws();
        if (peek() == ']') {
            consume();
            return v;
        }
        while (true) {
            v.array_v.push_back(parse_value(depth));
            skip_ws();
            const char sep = consume();
            if (sep == ']') break;
            if (sep != ',') throw std::invalid_argument("Expected ',' or ']' in JSON array");
        }
        return v;
    }

    JsonValue parse_object(int depth) {
        consume(); // '{'
        JsonValue v;
        v.kind = JsonValue::Kind::object_val;
        skip_ws();
        if (peek() == '}') {
            consume();
            return v;
        }
        while (true) {
            skip_ws();
            std::string key = parse_string();
            skip_ws();
            if (consume() != ':') throw std::invalid_argument("Expected ':' in JSON object");
            JsonValue val = parse_value(depth);
            if (!v.object_v.emplace(std::move(key), std::move(val)).second) {
                throw std::invalid_argument("Duplicate key in JSON object");
            }
            skip_ws();
            const char sep = consume();
            if (sep == '}') break;
            if (sep != ',') throw std::invalid_argument("Expected ',' or '}' in JSON object");
        }
        return v;
    }
};

ClassicImageFormat parse_image_format_name(std::string_view s) {
    if (s.empty() || s == "auto") return ClassicImageFormat::auto_detect;
    if (s == "png") return ClassicImageFormat::png;
    if (s == "bmp") return ClassicImageFormat::bmp;
    if (s == "tga") return ClassicImageFormat::tga;
    if (s == "pam") return ClassicImageFormat::pam;
    if (s == "raw_rgba" || s == "rgba") return ClassicImageFormat::raw_rgba;
    throw std::invalid_argument("Unknown image format in manifest: " + std::string(s));
}

std::uint8_t parse_rgb_component(const JsonValue& v, std::string_view context) {
    const int val = v.as_int(context);
    if (val < 0 || val > 255) {
        throw std::invalid_argument("RGB color component out of range 0..255 for " + std::string(context));
    }
    return static_cast<std::uint8_t>(val);
}

ClassicRgbaColor parse_required_kit_color(const JsonValue& v, std::string_view context) {
    if (v.kind == JsonValue::Kind::string_val) {
        const auto parsed = parse_hex_color(v.string_v);
        if (!parsed) {
            throw std::invalid_argument("Invalid hex color for " + std::string(context));
        }
        return *parsed;
    }
    if (v.kind == JsonValue::Kind::array_val) {
        if (v.array_v.size() != 3u && v.array_v.size() != 4u) {
            throw std::invalid_argument("RGB array must have 3 or 4 elements for " + std::string(context));
        }
        return ClassicRgbaColor{
            parse_rgb_component(v.array_v[0], context),
            parse_rgb_component(v.array_v[1], context),
            parse_rgb_component(v.array_v[2], context),
            v.array_v.size() == 4u ? parse_rgb_component(v.array_v[3], context) : std::uint8_t{255u}};
    }
    if (v.kind == JsonValue::Kind::object_val) {
        const auto* r = v.find("r");
        const auto* g = v.find("g");
        const auto* b = v.find("b");
        if (!r || !g || !b) {
            throw std::invalid_argument("RGB object must contain r, g, b for " + std::string(context));
        }
        const auto* a = v.find("a");
        return ClassicRgbaColor{
            parse_rgb_component(*r, context),
            parse_rgb_component(*g, context),
            parse_rgb_component(*b, context),
            a ? parse_rgb_component(*a, context) : std::uint8_t{255u}};
    }
    throw std::invalid_argument("Color must be hex string or RGB array/object for " + std::string(context));
}

int parse_strict_decimal_id(std::string_view text, int min_val, int max_val, std::string_view context) {
    if (text.empty()) {
        throw std::invalid_argument("Empty numeric ID in " + std::string(context));
    }
    for (const char ch : text) {
        if (ch < '0' || ch > '9') {
            throw std::invalid_argument("Invalid numeric ID in " + std::string(context) + ": " + std::string(text));
        }
    }
    int id = -1;
    try {
        std::size_t idx = 0u;
        id = std::stoi(std::string(text), &idx, 10);
        if (idx != text.size()) id = -1;
    } catch (...) {
        id = -1;
    }
    if (id < min_val || id > max_val) {
        throw std::invalid_argument("ID out of range in " + std::string(context) + ": " + std::string(text));
    }
    return id;
}

void parse_kit_color_fields_into(ClassicTeamKit& kit, const JsonValue& obj, std::string_view prefix) {
    if (obj.kind != JsonValue::Kind::object_val) {
        throw std::invalid_argument("Kit definition must be an object in " + std::string(prefix));
    }
    if (const auto* c = obj.find("jersey_primary")) kit.jersey_primary = parse_required_kit_color(*c, "jersey_primary");
    if (const auto* c = obj.find("jersey_secondary")) kit.jersey_secondary = parse_required_kit_color(*c, "jersey_secondary");
    if (const auto* c = obj.find("shorts")) kit.shorts = parse_required_kit_color(*c, "shorts");
    if (const auto* c = obj.find("socks")) kit.socks = parse_required_kit_color(*c, "socks");
    if (const auto* c = obj.find("keeper_jersey")) kit.keeper_jersey = parse_required_kit_color(*c, "keeper_jersey");
    if (const auto* c = obj.find("keeper_accent")) kit.keeper_accent = parse_required_kit_color(*c, "keeper_accent");
}

template <typename Loader>
ClassicSpritePackManifest parse_manifest_impl(const std::string& json_text, Loader&& load_bytes) {
    const JsonValue root = JsonParser(json_text).parse_root();
    if (root.kind != JsonValue::Kind::object_val) {
        throw std::invalid_argument("Sprite manifest root must be a JSON object");
    }

    ClassicSpritePackManifest manifest;
    if (const auto* ver = root.find("format_version")) {
        manifest.format_version = ver->as_int("format_version");
        if (manifest.format_version != 1) {
            throw std::invalid_argument("Unsupported sprite manifest format_version");
        }
    }
    if (const auto* name = root.find("pack_name")) manifest.pack_name = name->as_string("pack_name");
    if (const auto* author = root.find("author")) manifest.author = author->as_string("author");
    if (const auto* ts = root.find("tile_size")) {
        manifest.tile_size = ts->as_int("tile_size");
        if (manifest.tile_size <= 0 || manifest.tile_size > 256) {
            throw std::invalid_argument("tile_size out of range");
        }
    }
    if (const auto* ds = root.find("default_scale")) {
        manifest.default_scale = validate_scale(ds->as_int("default_scale"));
    }

    if (const auto* keys = root.find("kit_keys")) {
        if (keys->kind != JsonValue::Kind::object_val) throw std::invalid_argument("kit_keys must be an object");
        if (const auto* p = keys->find("jersey_primary")) manifest.kit_keys.jersey_primary = parse_required_kit_color(*p, "kit_keys.jersey_primary");
        if (const auto* p = keys->find("jersey_secondary")) manifest.kit_keys.jersey_secondary = parse_required_kit_color(*p, "kit_keys.jersey_secondary");
        if (const auto* p = keys->find("shorts")) manifest.kit_keys.shorts = parse_required_kit_color(*p, "kit_keys.shorts");
        if (const auto* p = keys->find("socks")) manifest.kit_keys.socks = parse_required_kit_color(*p, "kit_keys.socks");
        if (const auto* p = keys->find("keeper_jersey")) manifest.kit_keys.keeper_jersey = parse_required_kit_color(*p, "kit_keys.keeper_jersey");
        if (const auto* p = keys->find("keeper_accent")) manifest.kit_keys.keeper_accent = parse_required_kit_color(*p, "kit_keys.keeper_accent");
    }

    const auto load_sheet_from_obj = [&](const JsonValue& obj, std::string_view ctx) -> ClassicRgbaSurface {
        if (obj.kind == JsonValue::Kind::string_val) {
            const auto bytes = load_bytes(obj.string_v);
            return decode_image_bytes(bytes.data(), bytes.size(), ClassicImageFormat::auto_detect, 0, 0);
        }
        if (obj.kind != JsonValue::Kind::object_val) {
            throw std::invalid_argument("Sheet entry must be a string or object: " + std::string(ctx));
        }
        const auto* img = obj.find("image");
        if (!img) throw std::invalid_argument("Sheet missing 'image': " + std::string(ctx));
        ClassicImageFormat fmt = ClassicImageFormat::auto_detect;
        if (const auto* f = obj.find("format")) fmt = parse_image_format_name(f->as_string("sheet.format"));
        const int rw = obj.find("width") ? obj.find("width")->as_int("sheet.width") : 0;
        const int rh = obj.find("height") ? obj.find("height")->as_int("sheet.height") : 0;
        const auto bytes = load_bytes(img->as_string("sheet.image"));
        return decode_image_bytes(bytes.data(), bytes.size(), fmt, rw, rh);
    };

    if (const auto* top_img = root.find("image")) {
        const auto bytes = load_bytes(top_img->as_string("image"));
        manifest.sheets.emplace("default", decode_image_bytes(bytes.data(), bytes.size()));
    }

    if (const auto* sheets = root.find("sheets")) {
        if (sheets->kind != JsonValue::Kind::object_val) {
            throw std::invalid_argument("Manifest 'sheets' must be an object");
        }
        for (const auto& kv : sheets->object_v) {
            manifest.sheets[kv.first] = load_sheet_from_obj(kv.second, kv.first);
        }
    }

    const auto apply_team_kit_override = [&](std::uint8_t tid, bool away, const JsonValue& obj) {
        ClassicTeamKit kit = (away ? manifest.custom_away_kits[tid] : manifest.custom_home_kits[tid])
                                 .value_or(default_team_kit(tid, away));
        parse_kit_color_fields_into(kit, obj, "team_kits");
        if (away) manifest.custom_away_kits[tid] = kit;
        else manifest.custom_home_kits[tid] = kit;
    };

    if (const auto* teams = root.find("team_palettes")) {
        if (teams->kind != JsonValue::Kind::object_val) {
            throw std::invalid_argument("Manifest 'team_palettes' must be an object");
        }
        for (const auto& kv : teams->object_v) {
            const std::uint8_t tid = static_cast<std::uint8_t>(
                parse_strict_decimal_id(kv.first, 0, static_cast<int>(classic_team_kit_count) - 1, "team_palettes"));
            if (kv.second.kind != JsonValue::Kind::object_val) {
                throw std::invalid_argument("team_palettes entry must be an object");
            }
            if (const auto* home = kv.second.find("home")) {
                apply_team_kit_override(tid, false, *home);
            }
            if (const auto* away = kv.second.find("away")) {
                apply_team_kit_override(tid, true, *away);
            }
        }
    }

    if (const auto* team_kits = root.find("team_kits")) {
        if (team_kits->kind == JsonValue::Kind::array_val) {
            for (const auto& item : team_kits->array_v) {
                if (item.kind != JsonValue::Kind::object_val) {
                    throw std::invalid_argument("Each entry in 'team_kits' array must be an object");
                }
                const auto* tid_v = item.find("team_id");
                if (!tid_v) {
                    throw std::invalid_argument("Entry in 'team_kits' array missing 'team_id'");
                }
                const int tid = tid_v->as_int("team_kits.team_id");
                if (tid < 0 || tid >= static_cast<int>(classic_team_kit_count)) {
                    throw std::invalid_argument("team_id out of range 0..33 in 'team_kits'");
                }
                const bool away = item.find("away_kit") ? item.find("away_kit")->as_bool("team_kits.away_kit") : false;
                apply_team_kit_override(static_cast<std::uint8_t>(tid), away, item);
            }
        } else if (team_kits->kind == JsonValue::Kind::object_val) {
            for (const auto& kv : team_kits->object_v) {
                const std::uint8_t tid = static_cast<std::uint8_t>(
                    parse_strict_decimal_id(kv.first, 0, static_cast<int>(classic_team_kit_count) - 1, "team_kits"));
                if (kv.second.kind != JsonValue::Kind::object_val) {
                    throw std::invalid_argument("team_kits entry must be an object");
                }
                const auto* home = kv.second.find("home");
                const auto* away = kv.second.find("away");
                if (home || away) {
                    if (home) apply_team_kit_override(tid, false, *home);
                    if (away) apply_team_kit_override(tid, true, *away);
                } else {
                    const bool is_away =
                        kv.second.find("away_kit") ? kv.second.find("away_kit")->as_bool("team_kits.away_kit") : false;
                    apply_team_kit_override(tid, is_away, kv.second);
                }
            }
        } else {
            throw std::invalid_argument("Manifest 'team_kits' must be an array or object");
        }
    }

    if (const auto* actor_kits = root.find("actor_kits")) {
        const auto apply_actor_kit_override = [&](std::uint8_t aid, const JsonValue& obj) {
            const bool is_away = obj.find("away_kit") ? obj.find("away_kit")->as_bool("actor_kits.away_kit") : false;
            ClassicTeamKit kit = default_team_kit(0u, is_away);
            const auto existing = manifest.actor_kits.find(aid);
            if (existing != manifest.actor_kits.end()) kit = existing->second;
            parse_kit_color_fields_into(kit, obj, "actor_kits");
            manifest.actor_kits[aid] = kit;
        };
        if (actor_kits->kind == JsonValue::Kind::array_val) {
            for (const auto& item : actor_kits->array_v) {
                if (item.kind != JsonValue::Kind::object_val) {
                    throw std::invalid_argument("Each entry in 'actor_kits' array must be an object");
                }
                const auto* aid_v = item.find("actor_id");
                if (!aid_v) {
                    throw std::invalid_argument("Entry in 'actor_kits' array missing 'actor_id'");
                }
                const int aid = aid_v->as_int("actor_kits.actor_id");
                if (aid < 0 || aid > 255) {
                    throw std::invalid_argument("actor_id out of range 0..255 in 'actor_kits'");
                }
                apply_actor_kit_override(static_cast<std::uint8_t>(aid), item);
            }
        } else if (actor_kits->kind == JsonValue::Kind::object_val) {
            for (const auto& kv : actor_kits->object_v) {
                const int aid = parse_strict_decimal_id(kv.first, 0, 255, "actor_kits");
                apply_actor_kit_override(static_cast<std::uint8_t>(aid), kv.second);
            }
        } else {
            throw std::invalid_argument("Manifest 'actor_kits' must be an array or object");
        }
    }

    if (const auto* sprites = root.find("sprites")) {
        if (sprites->kind != JsonValue::Kind::object_val) {
            throw std::invalid_argument("Manifest 'sprites' must be an object");
        }
        for (const auto& kv : sprites->object_v) {
            const std::string& key = kv.first;
            const JsonValue& def = kv.second;
            if (def.kind != JsonValue::Kind::object_val) {
                throw std::invalid_argument("Sprite definition must be an object: " + key);
            }
            ClassicAtlasSpriteDef out_def;
            out_def.key = key;
            if (const auto* sheet = def.find("sheet")) {
                out_def.sheet_id = sheet->as_string("sprite.sheet");
            } else if (const auto* inline_img = def.find("image")) {
                const std::string inline_id = "__inline__:" + key;
                ClassicImageFormat fmt = ClassicImageFormat::auto_detect;
                if (const auto* f = def.find("format")) fmt = parse_image_format_name(f->as_string("sprite.format"));
                const int rw = def.find("raw_width") ? def.find("raw_width")->as_int("sprite.raw_width") : 0;
                const int rh = def.find("raw_height") ? def.find("raw_height")->as_int("sprite.raw_height") : 0;
                const auto bytes = load_bytes(inline_img->as_string("sprite.image"));
                manifest.sheets[inline_id] = decode_image_bytes(bytes.data(), bytes.size(), fmt, rw, rh);
                out_def.sheet_id = inline_id;
            } else if (manifest.sheets.count("default") != 0) {
                out_def.sheet_id = "default";
            } else if (manifest.sheets.size() == 1) {
                out_def.sheet_id = manifest.sheets.begin()->first;
            } else {
                throw std::invalid_argument("Sprite missing 'sheet' or 'image': " + key);
            }

            const auto sheet_it = manifest.sheets.find(out_def.sheet_id);
            if (sheet_it == manifest.sheets.end()) {
                throw std::invalid_argument("Sprite references unknown sheet '" + out_def.sheet_id + "'");
            }
            const ClassicRgbaSurface& sheet_surf = sheet_it->second;
            out_def.x = def.find("x") ? def.find("x")->as_int("sprite.x") : 0;
            out_def.y = def.find("y") ? def.find("y")->as_int("sprite.y") : 0;
            out_def.w = def.find("w") ? def.find("w")->as_int("sprite.w") : (sheet_surf.width - out_def.x);
            out_def.h = def.find("h") ? def.find("h")->as_int("sprite.h") : (sheet_surf.height - out_def.y);

            if (out_def.x < 0 || out_def.y < 0 || out_def.w <= 0 || out_def.h <= 0 ||
                out_def.x + out_def.w > sheet_surf.width || out_def.y + out_def.h > sheet_surf.height) {
                throw std::invalid_argument("Sprite rectangle out of sheet bounds for key: " + key);
            }

            const bool default_center_anchor =
                key.rfind("player_", 0) == 0 || key.rfind("keeper_", 0) == 0 || key.rfind("ball_", 0) == 0;
            out_def.anchor_x = def.find("anchor_x")
                                   ? def.find("anchor_x")->as_int("sprite.anchor_x")
                                   : (default_center_anchor ? out_def.w / 2 : 0);
            out_def.anchor_y = def.find("anchor_y")
                                   ? def.find("anchor_y")->as_int("sprite.anchor_y")
                                   : (key.rfind("player_", 0) == 0 || key.rfind("keeper_", 0) == 0
                                          ? (out_def.h * 5) / 6
                                          : (key.rfind("ball_", 0) == 0 ? out_def.h / 2 : 0));
            out_def.flip_x = def.find("flip_x") ? def.find("flip_x")->as_bool("sprite.flip_x") : false;
            out_def.flip_y = def.find("flip_y") ? def.find("flip_y")->as_bool("sprite.flip_y") : false;
            out_def.palette_swap = def.find("palette_swap")
                                       ? def.find("palette_swap")->as_bool("sprite.palette_swap")
                                       : (key.rfind("player_", 0) == 0 || key.rfind("keeper_", 0) == 0 ||
                                          key.rfind("portrait_actor_", 0) == 0);
            manifest.sprites.emplace(key, std::move(out_def));
        }
    }

    if (const auto* chr_meta = root.find("chr_metasprites")) {
        if (chr_meta->kind != JsonValue::Kind::object_val) {
            throw std::invalid_argument("Manifest 'chr_metasprites' must be an object");
        }
        for (const auto& kv : chr_meta->object_v) {
            const JsonValue& entry = kv.second;
            if (entry.kind != JsonValue::Kind::object_val) {
                throw std::invalid_argument("CHR metasprite entry must be an object: " + kv.first);
            }
            const auto* slices_v = entry.find("slices");
            if (!slices_v || slices_v->kind != JsonValue::Kind::array_val) {
                throw std::invalid_argument("CHR metasprite missing 'slices' array: " + kv.first);
            }
            ClassicChrSprite sprite;
            sprite.width = entry.find("width") ? entry.find("width")->as_int("chr.width") : 16;
            sprite.height = entry.find("height") ? entry.find("height")->as_int("chr.height") : 16;
            sprite.anchor_x = entry.find("anchor_x") ? entry.find("anchor_x")->as_int("chr.anchor_x") : sprite.width / 2;
            sprite.anchor_y = entry.find("anchor_y") ? entry.find("anchor_y")->as_int("chr.anchor_y") : sprite.height / 2;
            for (const auto& sv : slices_v->array_v) {
                if (sv.kind != JsonValue::Kind::object_val) {
                    throw std::invalid_argument("CHR slice must be an object");
                }
                const auto* tile_v = sv.find("tile");
                if (!tile_v) throw std::invalid_argument("CHR slice missing 'tile'");
                const int tile_idx = tile_v->as_int("slice.tile");
                if (tile_idx < 0) throw std::invalid_argument("CHR slice tile index cannot be negative");
                ClassicOamSlice slice{};
                slice.tile_index = static_cast<std::size_t>(tile_idx);
                slice.offset_x = sv.find("dx") ? sv.find("dx")->as_int("slice.dx") : 0;
                slice.offset_y = sv.find("dy") ? sv.find("dy")->as_int("slice.dy") : 0;
                const int pal = sv.find("palette") ? sv.find("palette")->as_int("slice.palette") : 0;
                if (pal < 0 || pal > 3) throw std::invalid_argument("CHR slice palette must be in 0..3");
                slice.palette_index = static_cast<std::uint8_t>(pal);
                slice.flip_x = sv.find("flip_x") ? sv.find("flip_x")->as_bool("slice.flip_x") : false;
                slice.flip_y = sv.find("flip_y") ? sv.find("flip_y")->as_bool("slice.flip_y") : false;
                slice.behind_background = sv.find("behind_bg") ? sv.find("behind_bg")->as_bool("slice.behind_bg") : false;
                slice.tall_8x16 = sv.find("tall_8x16") ? sv.find("tall_8x16")->as_bool("slice.tall_8x16") : false;
                sprite.slices.push_back(slice);
            }
            manifest.chr_metasprites.emplace(kv.first, std::move(sprite));
        }
    }

    if (const auto* animations = root.find("animations")) {
        if (animations->kind != JsonValue::Kind::object_val) {
            throw std::invalid_argument("Manifest 'animations' must be an object");
        }
        for (const auto& kv : animations->object_v) {
            const JsonValue& entry = kv.second;
            if (entry.kind != JsonValue::Kind::object_val) {
                throw std::invalid_argument("Animation clip entry must be an object: " + kv.first);
            }
            const auto* frames_v = entry.find("frames");
            if (!frames_v || frames_v->kind != JsonValue::Kind::array_val || frames_v->array_v.empty()) {
                throw std::invalid_argument("Animation clip missing non-empty 'frames' array: " + kv.first);
            }
            ClassicSpriteAnimationClip clip;
            clip.frames.reserve(frames_v->array_v.size());
            for (const auto& fv : frames_v->array_v) {
                const std::string fk = fv.as_string("animation.frame");
                if (fk.empty()) {
                    throw std::invalid_argument("Animation frame key cannot be empty: " + kv.first);
                }
                clip.frames.push_back(fk);
            }
            if (const auto* dur_v = entry.find("frame_duration_ms")) {
                const int dur = dur_v->as_int("animation.frame_duration_ms");
                if (dur <= 0 || dur > 60000) {
                    throw std::invalid_argument("animation.frame_duration_ms must be in 1..60000");
                }
                clip.frame_duration_ms = static_cast<std::uint32_t>(dur);
            }
            clip.loop = entry.find("loop") ? entry.find("loop")->as_bool("animation.loop") : true;
            clip.ping_pong = entry.find("ping_pong") ? entry.find("ping_pong")->as_bool("animation.ping_pong") : false;
            if (const auto* srx_v = entry.find("shadow_radius_x")) {
                const int srx = srx_v->as_int("animation.shadow_radius_x");
                if (srx < 0 || srx > 32) {
                    throw std::invalid_argument("animation.shadow_radius_x must be in 0..32");
                }
                clip.shadow_radius_x = srx;
            }
            if (const auto* sry_v = entry.find("shadow_radius_y")) {
                const int sry = sry_v->as_int("animation.shadow_radius_y");
                if (sry < 0 || sry > 16) {
                    throw std::invalid_argument("animation.shadow_radius_y must be in 0..16");
                }
                clip.shadow_radius_y = sry;
            }
            if (const auto* goy_v = entry.find("ground_offset_y")) {
                const int goy = goy_v->as_int("animation.ground_offset_y");
                if (goy < -32 || goy > 32) {
                    throw std::invalid_argument("animation.ground_offset_y must be in -32..32");
                }
                clip.ground_offset_y = goy;
            }
            manifest.animations.emplace(kv.first, std::move(clip));
        }
    }

    return manifest;
}

// ============================================================================
// Built-in Procedural Pixel-Art Templates (100% Original, Copyright-Free)
// ============================================================================

struct ProceduralGlyphSprite {
    ClassicRgbaSurface surface{};
    int anchor_x = 0;
    int anchor_y = 0;
};

ClassicRgbaColor map_template_symbol(
    char sym,
    const ClassicKitColorKeys& keys,
    std::uint8_t actor_variant = 0) noexcept {
    const std::array<ClassicRgbaColor, 4> hair_tones{{
        {0x18, 0x1E, 0x2A, 0xFF}, // Jet black
        {0x5A, 0x38, 0x20, 0xFF}, // Chestnut brown
        {0xD6, 0xA8, 0x42, 0xFF}, // Golden blonde
        {0x92, 0x32, 0x24, 0xFF}, // Auburn
    }};
    const std::array<ClassicRgbaColor, 3> skin_tones{{
        {0xF4, 0xC6, 0x9C, 0xFF},
        {0xE6, 0xAE, 0x7E, 0xFF},
        {0xF8, 0xD2, 0xAE, 0xFF},
    }};
    switch (sym) {
    case '.': return {0, 0, 0, 0};
    case '#': return {0x11, 0x24, 0x30, 0xFF}; // Crisp pixel ink outline
    case 'H': return hair_tones[actor_variant % hair_tones.size()];
    case 'S': return skin_tones[actor_variant % skin_tones.size()];
    case 'E': return {0x10, 0x18, 0x24, 0xFF}; // Eyes
    case 'P': return keys.jersey_primary;
    case 'C': return keys.jersey_secondary;
    case 'Q': return keys.shorts;
    case 'K': return keys.socks;
    case 'B': return {0x22, 0x24, 0x2B, 0xFF}; // Football boots
    case 'G': return keys.keeper_jersey;
    case 'A': return keys.keeper_accent;
    case 'W': return {0xF5, 0xF7, 0xEB, 0xFF}; // Crisp white / gloves / ball panel
    case 'D': return {0x2C, 0x3E, 0x50, 0xFF}; // Dark panel / visor
    case 'Y': return {0xFA, 0xCE, 0x5F, 0xFF}; // Gold accent
    case 'R': return {0xE5, 0x59, 0x55, 0xFF}; // Red accent
    default: return {0, 0, 0, 0};
    }
}

template <std::size_t H>
ClassicRgbaSurface rasterize_ascii_sprite(
    int width,
    const std::array<const char*, H>& rows,
    const ClassicKitColorKeys& keys,
    std::uint8_t actor_variant = 0) {
    ClassicRgbaSurface s = ClassicRgbaSurface::create(width, static_cast<int>(H), ClassicPixelFormat::rgba8888);
    for (int y = 0; y < static_cast<int>(H); ++y) {
        const char* row = rows[static_cast<std::size_t>(y)];
        for (int x = 0; x < width; ++x) {
            s.set_pixel(x, y, map_template_symbol(row[x], keys, actor_variant));
        }
    }
    return s;
}

ProceduralGlyphSprite make_procedural_player_sprite(std::string_view key) {
    const ClassicKitColorKeys keys{};
    if (key == "player_run_0") {
        static constexpr std::array<const char*, 24> rows{{
            ".....######.....",
            "....#HHHHHH#....",
            "...#HHHHHHHH#...",
            "...#HHSSSSHH#...",
            "...#SSESSSES#...",
            "...#SSSSSSSS#...",
            "....#SSSSSS#....",
            "...##PCCCCP##...",
            "..#PPCCCCCCPP#..",
            ".#SS#PPPPPP#SS#.",
            ".#S.#PPPPPP#.S#.",
            "..#.#PPCCPP#.#..",
            "....#QQQQQQ#....",
            "....#QQ##QQ#....",
            "...#QQ#..#QQ#...",
            "...#KK#..#KK#...",
            "..#KK#....#KK#..",
            "..#KK#....#KK#..",
            ".#BB#......#BB#.",
            ".#BB#......#BB#.",
            "..##........##..",
            "................",
            "................",
            "................",
        }};
        return {rasterize_ascii_sprite(16, rows, keys), 8, 20};
    }
    if (key == "player_run_1" || key == "player_run_3") {
        static constexpr std::array<const char*, 24> rows{{
            ".....######.....",
            "....#HHHHHH#....",
            "...#HHHHHHHH#...",
            "...#HHSSSSHH#...",
            "...#SSESSSES#...",
            "...#SSSSSSSS#...",
            "....#SSSSSS#....",
            "...##PCCCCP##...",
            "..#PPPPCCPPPP#..",
            "..#S#PPPPPP#S#..",
            "..#.#PPPPPP#.#..",
            "....#PPCCPP#....",
            "....#QQQQQQ#....",
            "....#QQ##QQ#....",
            "....#QQ##QQ#....",
            "....#KK##KK#....",
            "....#KK##KK#....",
            "....#KK##KK#....",
            "....#BB##BB#....",
            "...#BB#..#BB#...",
            "....##....##....",
            "................",
            "................",
            "................",
        }};
        return {rasterize_ascii_sprite(16, rows, keys), 8, 20};
    }
    if (key == "player_run_2") {
        static constexpr std::array<const char*, 24> rows{{
            ".....######.....",
            "....#HHHHHH#....",
            "...#HHHHHHHH#...",
            "...#HHSSSSHH#...",
            "...#SSESSSES#...",
            "...#SSSSSSSS#...",
            "....#SSSSSS#....",
            "...##PCCCCP##...",
            "..#PPCCCCCCPP#..",
            "..#S#PPPPPP#SS#.",
            "..#.#PPPPPP#.S#.",
            "....#PPCCPP#.#..",
            "....#QQQQQQ#....",
            "....#QQ##QQ#....",
            "...#QQ#..#QQ#...",
            "..#KK#....#KK#..",
            "..#KK#....#KK#..",
            "...#KK#..#KK#...",
            "...#BB#...#BB#..",
            "...#BB#...#BB#..",
            "....##.....##...",
            "................",
            "................",
            "................",
        }};
        return {rasterize_ascii_sprite(16, rows, keys), 8, 20};
    }
    if (key == "player_tackle") {
        static constexpr std::array<const char*, 24> rows{{
            "................",
            "................",
            "................",
            "................",
            "................",
            "..######........",
            ".#HHHHHH#.......",
            ".#HHSSSS#.......",
            ".#SSESSS#.......",
            "..#SSSSS#.......",
            "..#PPCCPP#......",
            ".#SS#PPPP#......",
            "..#.#PPPPP#.....",
            "....#QQQQQQ#....",
            ".....#QQQQQQQ#..",
            "......#KKKKKKBB#",
            ".....#KK##KK#BB#",
            "....#BB#..##..#.",
            "....###.........",
            "................",
            "................",
            "................",
            "................",
            "................",
        }};
        return {rasterize_ascii_sprite(16, rows, keys), 8, 18};
    }
    if (key == "player_shot") {
        static constexpr std::array<const char*, 24> rows{{
            "....######......",
            "...#HHHHHH#.....",
            "..#HHHHHHHH#....",
            "..#HHSSSSHH#....",
            "..#SSESSSES#....",
            "..#SSSSSSSS#....",
            "...#SSSSSS#.....",
            ".###PCCCCP###...",
            "#SS#PPCCPP#SS#..",
            ".##.#PPPP#.##...",
            "....#PPPP#......",
            "....#QQQQQQ#....",
            "....#QQ##QQQQ#..",
            "...#QQ#...#KKBB#",
            "...#KK#....#KBB#",
            "..#KK#......###.",
            "..#BB#..........",
            "..#BB#..........",
            "...##...........",
            "................",
            "................",
            "................",
            "................",
            "................",
        }};
        return {rasterize_ascii_sprite(16, rows, keys), 8, 19};
    }
    if (key == "keeper_idle") {
        static constexpr std::array<const char*, 24> rows{{
            "....########....",
            "...#DDDDDDDD#...",
            "..#DDDDDDDDDD#..",
            "...#HHSSSSHH#...",
            "...#SSESSSES#...",
            "...#SSSSSSSS#...",
            "....#SSSSSS#....",
            "..###GAAAAG###..",
            ".#WW#GGGGGG#WW#.",
            ".#WW#GAAAAG#WW#.",
            "..##.#GGGG#.##..",
            ".....#GGGG#.....",
            "....#QQQQQQ#....",
            "....#QQ##QQ#....",
            "...#QQ#..#QQ#...",
            "...#KK#..#KK#...",
            "...#KK#..#KK#...",
            "...#KK#..#KK#...",
            "..#BB#....#BB#..",
            "..#BB#....#BB#..",
            "...##......##...",
            "................",
            "................",
            "................",
        }};
        return {rasterize_ascii_sprite(16, rows, keys), 8, 20};
    }
    // keeper_dive (24x16 stretched dive)
    static constexpr std::array<const char*, 16> dive_rows{{
        "........................",
        "......######............",
        ".....#DDDDDD#...........",
        "....#HHSSSSHH#..........",
        "....#SSESSSES#..........",
        ".####SSSSSSSS#####......",
        "#WWW#GGGAAAGGGGGQQ#.....",
        "#WWW#GGGAAAGGGGGQQQQ#...",
        ".####GGGGGGGGQQQQ#KKKK#.",
        ".....##########..#KK#BB#",
        "..................##.##.",
        "........................",
        "........................",
        "........................",
        "........................",
        "........................",
    }};
    return {rasterize_ascii_sprite(24, dive_rows, keys), 12, 11};
}

ProceduralGlyphSprite make_procedural_ball_sprite(int frame) {
    const ClassicKitColorKeys keys{};
    const int f = frame & 3;
    if (f == 0) {
        static constexpr std::array<const char*, 10> rows{{
            "..######..",
            ".#WWWWWW#.",
            "#WW#DD#WW#",
            "#W#DDDD#W#",
            "#WW#DD#WW#",
            "#D#WWWW#D#",
            "#DDWWWWDD#",
            "#W#DDDD#W#",
            ".#WWWWWW#.",
            "..######..",
        }};
        return {rasterize_ascii_sprite(10, rows, keys), 5, 5};
    }
    if (f == 1) {
        static constexpr std::array<const char*, 10> rows{{
            "..######..",
            ".#WWDDWW#.",
            "#WWWDDWWW#",
            "#WWWW#DDW#",
            "#DDWW#DDW#",
            "#DDWWWWWW#",
            "#WW#DD#WW#",
            "#WW#DD#WW#",
            ".#WWWWWW#.",
            "..######..",
        }};
        return {rasterize_ascii_sprite(10, rows, keys), 5, 5};
    }
    if (f == 2) {
        static constexpr std::array<const char*, 10> rows{{
            "..######..",
            ".#WWWWWW#.",
            "#W#DDDD#W#",
            "#DDWWWWDD#",
            "#D#WWWW#D#",
            "#WW#DD#WW#",
            "#W#DDDD#W#",
            "#WW#DD#WW#",
            ".#WWWWWW#.",
            "..######..",
        }};
        return {rasterize_ascii_sprite(10, rows, keys), 5, 5};
    }
    static constexpr std::array<const char*, 10> rows{{
        "..######..",
        ".#WWWWWW#.",
        "#WW#DD#WW#",
        "#WW#DD#WW#",
        "#WWWWWWDD#",
        "#WDD#WWDD#",
        "#WDD#WWWW#",
        "#WWWDDWWW#",
        ".#WWDDWW#.",
        "..######..",
    }};
    return {rasterize_ascii_sprite(10, rows, keys), 5, 5};
}

ProceduralGlyphSprite make_procedural_pitch_tile(std::string_view key) {
    ClassicRgbaSurface s = ClassicRgbaSurface::create(16, 16, ClassicPixelFormat::rgba8888);
    if (key == "pitch_tile_grass_light" || key == "pitch_tile_grass_dark") {
        const bool light = (key == "pitch_tile_grass_light");
        const ClassicRgbaColor base = light ? ClassicRgbaColor{0x2D, 0x7A, 0x52, 0xFF}
                                            : ClassicRgbaColor{0x23, 0x64, 0x43, 0xFF};
        const ClassicRgbaColor tuft = light ? ClassicRgbaColor{0x36, 0x89, 0x5D, 0xFF}
                                            : ClassicRgbaColor{0x2A, 0x70, 0x4C, 0xFF};
        const ClassicRgbaColor shade = light ? ClassicRgbaColor{0x26, 0x6D, 0x48, 0xFF}
                                             : ClassicRgbaColor{0x1D, 0x58, 0x3A, 0xFF};
        s.clear(base);
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                if (((x + y * 3) % 11) == 0) s.set_pixel(x, y, tuft);
                else if (((x * 5 + y) % 13) == 0) s.set_pixel(x, y, shade);
            }
        }
        return {std::move(s), 0, 0};
    }
    if (key == "pitch_tile_line") {
        s.clear({0xF5, 0xF7, 0xEB, 0xFF});
        return {std::move(s), 0, 0};
    }
    if (key == "pitch_tile_goal_net") {
        s.clear({0, 0, 0, 0});
        const ClassicRgbaColor mesh{0xD8, 0xE6, 0xDF, 0xDC};
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                if ((x % 4) == 0 || (y % 4) == 0) {
                    s.set_pixel(x, y, mesh);
                }
            }
        }
        return {std::move(s), 0, 0};
    }
    if (key == "pitch_tile_goal_post") {
        s.clear({0xE8, 0xEE, 0xEC, 0xFF});
        s.fill_rect(0, 0, 16, 2, {0x11, 0x24, 0x30, 0xFF}, false);
        s.fill_rect(0, 14, 16, 2, {0x11, 0x24, 0x30, 0xFF}, false);
        return {std::move(s), 0, 0};
    }
    // Crowd / stadium stand tile
    s.clear({0x1B, 0x30, 0x3D, 0xFF});
    for (int row = 0; row < 16; row += 4) {
        s.fill_rect(0, row + 3, 16, 1, {0x11, 0x24, 0x30, 0xFF}, false);
        for (int col = 1; col < 16; col += 4) {
            const ClassicRgbaColor shirt = ((col + row) & 4)
                                               ? ClassicRgbaColor{0x4C, 0x9D, 0xE3, 0xFF}
                                               : ClassicRgbaColor{0xE5, 0x59, 0x55, 0xFF};
            s.fill_rect(col, row + 1, 2, 2, shirt, false);
            s.set_pixel(col, row, {0xF4, 0xC6, 0x9C, 0xFF});
        }
    }
    return {std::move(s), 0, 0};
}

ProceduralGlyphSprite make_procedural_portrait(std::uint8_t actor_id) {
    const ClassicKitColorKeys keys{};
    static constexpr std::array<const char*, 24> base_rows{{
        "########################",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDD##########DDDDDD#",
        "#DDDDD#HHHHHHHHHH#DDDDD#",
        "#DDDD#HHHHHHHHHHHH#DDDD#",
        "#DDDD#HHSSSSSSSSHH#DDDD#",
        "#DDDD#HSSSSSSSSSSH#DDDD#",
        "#DDDD#SS##SSSS##SS#DDDD#",
        "#DDDD#SSEESSSSEESS#DDDD#",
        "#DDDD#SSSSSSSSSSSS#DDDD#",
        "#DDDD#SSSSS##SSSSS#DDDD#",
        "#DDDDD#SSSSSSSSSS#DDDDD#",
        "#DDDDD#SSSHHHHSSS#DDDDD#",
        "#DDDDDD#SSSSSSSS#DDDDDD#",
        "#DDDDDDD#SSSSSS#DDDDDDD#",
        "#DDDD###PCCCCCCP###DDDD#",
        "#DDD#PPPPCCCCCCPPPP#DDD#",
        "#DD#PPPPPPCCCCPPPPPP#DD#",
        "#D#PPPPPPPPCCPPPPPPPP#D#",
        "#D#PPPPPPPPPPPPPPPPPP#D#",
        "#D#PPPPPPPPPPPPPPPPPP#D#",
        "#D#PPPPPPPPPPPPPPPPPP#D#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "########################",
    }};
    ClassicRgbaSurface surf = rasterize_ascii_sprite(24, base_rows, keys, actor_id);
    // Add subtle deterministic headband/bangs accent per actor_id so portraits are distinct.
    if ((actor_id % 3u) == 1u) {
        surf.fill_rect(6, 4, 12, 2, {0xF5, 0xF7, 0xEB, 0xFF}, false);
    } else if ((actor_id % 3u) == 2u) {
        surf.fill_rect(7, 2, 10, 2, {0xFA, 0xCE, 0x5F, 0xFF}, false);
    }
    return {std::move(surf), 0, 0};
}

ProceduralGlyphSprite make_procedural_action_card(std::string_view key) {
    const ClassicKitColorKeys keys{};
    if (key == "action_card_shot") {
        static constexpr std::array<const char*, 24> rows{{
            "########################",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDDDDDDDDDDRRDDDDDDD#",
            "#DDDDDDDDDDDRRYYRDDDDDD#",
            "#DDDDDDDDDRRYYYYYRDDDDD#",
            "#DDDDDDDRRYYWWWWYYRDDDD#",
            "#DDDDDRRYYWWWWWWWWYDDDD#",
            "#DDDRRYYWW##DD##WWYDDDD#",
            "#DDRYYWW#DDDDDDDD#YDDDD#",
            "#DRYYWW#DDWWWWWWDD#DDDD#",
            "#DRYYWW#DW#DDDD#WD#DDDD#",
            "#DRYYWW#DWDDDDDDWD#DDDD#",
            "#DRYYWW#DW#DDDD#WD#DDDD#",
            "#DRYYWW#DDWWWWWWDD#DDDD#",
            "#DDRYYWW#DDDDDDDD#DDDDD#",
            "#DDDRRYYWW##DD##WWDDDDD#",
            "#DDDDDRRYYWWWWWWDDDDDDD#",
            "#DDDDDDDRRYYYYYDDDDDDDD#",
            "#DDDDDDDDDRRRRDDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDYYYYYYYYYYYYYYYYYYDD#",
            "#DDYYYYYYYYYYYYYYYYYYDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "########################",
        }};
        return {rasterize_ascii_sprite(24, rows, keys), 0, 0};
    }
    if (key == "action_card_pass" || key == "action_card_onetwo") {
        static constexpr std::array<const char*, 24> rows{{
            "########################",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDDDDDDDDDYYDDDDDDDD#",
            "#DDDDDDDDDDDDYYYDDDDDDD#",
            "#DDDDDDDDDDDDYYYYDDDDDD#",
            "#DDDYYYYYYYYYYYYYYDDDDD#",
            "#DDDYYYYYYYYYYYYYYYDDDD#",
            "#DDDYYYYYYYYYYYYYYDDDDD#",
            "#DDDDDDDDDDDDYYYYDDDDDD#",
            "#DDDDDDDDDDDDYYYDDDDDDD#",
            "#DDDDDDDDDDDDYYDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDD##WWWWWW##DDDDDDDD#",
            "#DDD#WW#DDDD#WW#DDDDDDD#",
            "#DDD#WDDDDDDDDW#DDDDDDD#",
            "#DDD#WW#DDDD#WW#DDDDDDD#",
            "#DDDD##WWWWWW##DDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDPPPPPPPPPPPPPPPPPPDD#",
            "#DDPPPPPPPPPPPPPPPPPPDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "########################",
        }};
        return {rasterize_ascii_sprite(24, rows, keys), 0, 0};
    }
    if (key == "action_card_tackle" || key == "action_card_block" || key == "action_card_intercept") {
        static constexpr std::array<const char*, 24> rows{{
            "########################",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDD############DDDDD#",
            "#DDDD#RRRRRRRRRRRR#DDDD#",
            "#DDDD#RRWWWWWWWWRR#DDDD#",
            "#DDDD#RRW#RRRR#WRR#DDDD#",
            "#DDDD#RRW#RRRR#WRR#DDDD#",
            "#DDDD#RRW#RRRR#WRR#DDDD#",
            "#DDDD#RRW#RRRR#WRR#DDDD#",
            "#DDDD#RRWWWWWWWWRR#DDDD#",
            "#DDDDD#RRRRRRRRRR#DDDDD#",
            "#DDDDDD#RRRRRRRR#DDDDDD#",
            "#DDDDDDD#RRRRRR#DDDDDDD#",
            "#DDDDDDDD#RRRR#DDDDDDDD#",
            "#DDDDDDDDD#RR#DDDDDDDDD#",
            "#DDDDDDDDDD##DDDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "#DDRRRRRRRRRRRRRRRRRRDD#",
            "#DDRRRRRRRRRRRRRRRRRRDD#",
            "#DDDDDDDDDDDDDDDDDDDDDD#",
            "########################",
        }};
        return {rasterize_ascii_sprite(24, rows, keys), 0, 0};
    }
    // Keeper catch / punch or generic action card
    static constexpr std::array<const char*, 24> rows{{
        "########################",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDD##DD##DD##DDDDDD#",
        "#DDDDD#WW##WW##WW##DDDD#",
        "#DDDD#WWWWWWWWWWWW#DDDD#",
        "#DDDD#WWWWWWWWWWWW#DDDD#",
        "#DDDD#WWWWGGGGWWWW#DDDD#",
        "#DDDD#WWWWGGGGWWWW#DDDD#",
        "#DDDD#WWWWWWWWWWWW#DDDD#",
        "#DDDDD#WWWWWWWWWW#DDDDD#",
        "#DDDDDD#GGGGGGGG#DDDDDD#",
        "#DDDDDD#GGGGGGGG#DDDDDD#",
        "#DDDDDDD########DDDDDDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "#DDGGGGGGGGGGGGGGGGGGDD#",
        "#DDGGGGGGGGGGGGGGGGGGDD#",
        "#DDDDDDDDDDDDDDDDDDDDDD#",
        "########################",
    }};
    return {rasterize_ascii_sprite(24, rows, keys), 0, 0};
}

std::optional<ProceduralGlyphSprite> build_procedural_sprite(std::string_view key) {
    if (key == "player_run_0" || key == "player_run_1" || key == "player_run_2" ||
        key == "player_run_3" || key == "player_tackle" || key == "player_shot" ||
        key == "keeper_idle" || key == "keeper_dive") {
        return make_procedural_player_sprite(key);
    }
    if (key == "ball_spin_0") return make_procedural_ball_sprite(0);
    if (key == "ball_spin_1") return make_procedural_ball_sprite(1);
    if (key == "ball_spin_2") return make_procedural_ball_sprite(2);
    if (key == "ball_spin_3") return make_procedural_ball_sprite(3);
    if (key.rfind("pitch_tile_", 0) == 0) return make_procedural_pitch_tile(key);
    if (key.rfind("portrait_actor_", 0) == 0) {
        std::uint8_t actor_id = 1;
        const std::string_view suffix = key.substr(std::string_view("portrait_actor_").size());
        if (!suffix.empty()) {
            unsigned v = 0;
            bool ok = true;
            for (char c : suffix) {
                if (c < '0' || c > '9') {
                    ok = false;
                    break;
                }
                v = v * 10u + static_cast<unsigned>(c - '0');
            }
            if (ok) actor_id = static_cast<std::uint8_t>(v & 0xFFu);
        }
        return make_procedural_portrait(actor_id);
    }
    if (key.rfind("action_card_", 0) == 0) return make_procedural_action_card(key);
    return std::nullopt;
}

// Crisp 5x7 pixel font for numbers/labels in the framebuffer HUD.
std::array<std::uint8_t, 7> hud_glyph_5x7(char ch) noexcept {
    static constexpr std::array<std::array<std::uint8_t, 7>, 10> digits{{
        {{0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, // 0
        {{0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}}, // 1
        {{0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, // 2
        {{0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E}}, // 3
        {{0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, // 4
        {{0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E}}, // 5
        {{0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, // 6
        {{0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}}, // 7
        {{0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, // 8
        {{0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E}}, // 9
    }};
    if (ch >= '0' && ch <= '9') return digits[static_cast<std::size_t>(ch - '0')];
    if (ch == ':') return {{0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00}};
    if (ch == '-') return {{0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}};
    return {};
}

void draw_hud_text(
    ClassicRgbaSurface& surface,
    std::string_view text,
    int x,
    int y,
    int scale,
    ClassicRgbaColor color) {
    for (char ch : text) {
        const auto rows = hud_glyph_5x7(ch);
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if ((rows[static_cast<std::size_t>(r)] & (1u << (4 - c))) != 0u) {
                    surface.fill_rect(x + c * scale, y + r * scale, scale, scale, color, false);
                }
            }
        }
        x += 6 * scale;
    }
}

void draw_circle_outline(
    ClassicRgbaSurface& surface,
    int cx,
    int cy,
    int radius,
    ClassicRgbaColor color,
    int thickness) {
    if (radius <= 0 || thickness <= 0) return;
    const int r_out = radius;
    const int r_in = std::max(0, radius - thickness);
    const int r_out2 = r_out * r_out;
    const int r_in2 = r_in * r_in;
    for (int dy = -r_out; dy <= r_out; ++dy) {
        for (int dx = -r_out; dx <= r_out; ++dx) {
            const int d2 = dx * dx + dy * dy;
            if (d2 <= r_out2 && d2 >= r_in2) {
                surface.blend_pixel(cx + dx, cy + dy, color);
            }
        }
    }
}

void draw_shadow_ellipse(
    ClassicRgbaSurface& surface,
    int cx,
    int cy,
    int rx,
    int ry,
    ClassicRgbaColor color) {
    if (rx <= 0 || ry <= 0) return;
    const int rx2 = rx * rx;
    const int ry2 = ry * ry;
    for (int dy = -ry; dy <= ry; ++dy) {
        for (int dx = -rx; dx <= rx; ++dx) {
            if (dx * dx * ry2 + dy * dy * rx2 <= rx2 * ry2) {
                surface.blend_pixel(cx + dx, cy + dy, color);
            }
        }
    }
}

} // namespace

// ============================================================================
// Color & Surface Utilities
// ============================================================================

ClassicRgbaColor blend_rgba_over(ClassicRgbaColor dst, ClassicRgbaColor src) noexcept {
    if (src.a == 0u) return dst;
    if (src.a == 255u || dst.a == 0u) return src;
    const std::uint32_t sa = src.a;
    const std::uint32_t inv_sa = 255u - sa;
    if (dst.a == 255u) {
        return {
            static_cast<std::uint8_t>((src.r * sa + dst.r * inv_sa + 127u) / 255u),
            static_cast<std::uint8_t>((src.g * sa + dst.g * inv_sa + 127u) / 255u),
            static_cast<std::uint8_t>((src.b * sa + dst.b * inv_sa + 127u) / 255u),
            255u,
        };
    }
    const std::uint32_t da = dst.a;
    const std::uint32_t out_a = sa + (da * inv_sa + 127u) / 255u;
    if (out_a == 0u) return {0, 0, 0, 0};
    const std::uint32_t dst_factor = (da * inv_sa + 127u) / 255u;
    const std::uint32_t denom = out_a;
    return {
        static_cast<std::uint8_t>((src.r * sa + dst.r * dst_factor + denom / 2u) / denom),
        static_cast<std::uint8_t>((src.g * sa + dst.g * dst_factor + denom / 2u) / denom),
        static_cast<std::uint8_t>((src.b * sa + dst.b * dst_factor + denom / 2u) / denom),
        static_cast<std::uint8_t>(out_a),
    };
}

std::optional<ClassicRgbaColor> parse_hex_color(std::string_view hex) noexcept {
    if (hex.empty() || hex[0] != '#') return std::nullopt;
    hex.remove_prefix(1);
    if (hex.size() != 6 && hex.size() != 8) return std::nullopt;
    const auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    const auto byte_at = [&](std::size_t i) -> int {
        const int hi = nibble(hex[i]);
        const int lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) return -1;
        return (hi << 4) | lo;
    };
    const int r = byte_at(0);
    const int g = byte_at(2);
    const int b = byte_at(4);
    const int a = hex.size() == 8 ? byte_at(6) : 255;
    if (r < 0 || g < 0 || b < 0 || a < 0) return std::nullopt;
    return ClassicRgbaColor{
        static_cast<std::uint8_t>(r),
        static_cast<std::uint8_t>(g),
        static_cast<std::uint8_t>(b),
        static_cast<std::uint8_t>(a),
    };
}

ClassicRgbaSurface ClassicRgbaSurface::create(
    int width,
    int height,
    ClassicPixelFormat format,
    int stride_bytes) {
    const int effective_stride = stride_bytes == 0 ? width * 4 : stride_bytes;
    const std::size_t total_bytes = checked_surface_bytes(width, height, effective_stride);
    ClassicRgbaSurface surf;
    surf.width = width;
    surf.height = height;
    surf.stride = effective_stride;
    surf.format = format;
    surf.pixels.assign(total_bytes, 0u);
    surf.external_data_ = nullptr;
    return surf;
}

ClassicRgbaSurface ClassicRgbaSurface::wrap_external(
    void* external_pixels,
    int width,
    int height,
    int stride_bytes,
    ClassicPixelFormat format) {
    if (!external_pixels) {
        throw std::invalid_argument("External pixel buffer pointer cannot be null");
    }
    (void)checked_surface_bytes(width, height, stride_bytes);
    ClassicRgbaSurface surf;
    surf.width = width;
    surf.height = height;
    surf.stride = stride_bytes;
    surf.format = format;
    surf.external_data_ = static_cast<std::uint8_t*>(external_pixels);
    return surf;
}

std::uint8_t* ClassicRgbaSurface::row_bytes(int y) {
    if (empty() || y < 0 || y >= height) {
        throw std::out_of_range("Surface row index out of range");
    }
    return data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
}

const std::uint8_t* ClassicRgbaSurface::row_bytes(int y) const {
    if (empty() || y < 0 || y >= height) {
        throw std::out_of_range("Surface row index out of range");
    }
    return data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
}

std::uint32_t* ClassicRgbaSurface::row_u32(int y) {
    if ((stride % 4) != 0) {
        throw std::logic_error("Surface stride is not 4-byte aligned");
    }
    return reinterpret_cast<std::uint32_t*>(row_bytes(y));
}

const std::uint32_t* ClassicRgbaSurface::row_u32(int y) const {
    if ((stride % 4) != 0) {
        throw std::logic_error("Surface stride is not 4-byte aligned");
    }
    return reinterpret_cast<const std::uint32_t*>(row_bytes(y));
}

ClassicRgbaColor ClassicRgbaSurface::get_pixel(int x, int y) const {
    if (empty() || x < 0 || x >= width || y < 0 || y >= height) {
        throw std::out_of_range("Surface pixel coordinates out of range");
    }
    const std::uint8_t* p = row_bytes(y) + static_cast<std::size_t>(x) * 4u;
    return read_pixel_bytes(p, format);
}

void ClassicRgbaSurface::set_pixel(int x, int y, ClassicRgbaColor color) {
    if (empty() || x < 0 || x >= width || y < 0 || y >= height) return;
    std::uint8_t* p = data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride) +
                      static_cast<std::size_t>(x) * 4u;
    write_pixel_bytes(p, format, color);
}

void ClassicRgbaSurface::blend_pixel(int x, int y, ClassicRgbaColor src) {
    if (src.a == 0u || empty() || x < 0 || x >= width || y < 0 || y >= height) return;
    std::uint8_t* p = data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride) +
                      static_cast<std::size_t>(x) * 4u;
    if (src.a == 255u) {
        write_pixel_bytes(p, format, src);
        return;
    }
    const ClassicRgbaColor dst = read_pixel_bytes(p, format);
    write_pixel_bytes(p, format, blend_rgba_over(dst, src));
}

void ClassicRgbaSurface::clear(ClassicRgbaColor color) {
    if (empty()) return;
    for (int y = 0; y < height; ++y) {
        std::uint8_t* row = row_bytes(y);
        for (int x = 0; x < width; ++x) {
            write_pixel_bytes(row + static_cast<std::size_t>(x) * 4u, format, color);
        }
    }
}

void ClassicRgbaSurface::fill_rect(int x, int y, int w, int h, ClassicRgbaColor color, bool alpha_blend) {
    if (empty() || w <= 0 || h <= 0) return;
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(width, x + w);
    const int y1 = std::min(height, y + h);
    if (x0 >= x1 || y0 >= y1) return;
    if (!alpha_blend || color.a == 255u) {
        for (int py = y0; py < y1; ++py) {
            std::uint8_t* row = row_bytes(py);
            for (int px = x0; px < x1; ++px) {
                write_pixel_bytes(row + static_cast<std::size_t>(px) * 4u, format, color);
            }
        }
    } else if (color.a > 0u) {
        for (int py = y0; py < y1; ++py) {
            std::uint8_t* row = row_bytes(py);
            for (int px = x0; px < x1; ++px) {
                std::uint8_t* ptr = row + static_cast<std::size_t>(px) * 4u;
                write_pixel_bytes(ptr, format, blend_rgba_over(read_pixel_bytes(ptr, format), color));
            }
        }
    }
}

void ClassicRgbaSurface::stroke_rect(int x, int y, int w, int h, ClassicRgbaColor color, int thickness) {
    if (w <= 0 || h <= 0 || thickness <= 0) return;
    const int t = std::min({thickness, w, h});
    fill_rect(x, y, w, t, color, true);
    fill_rect(x, y + h - t, w, t, color, true);
    fill_rect(x, y + t, t, h - 2 * t, color, true);
    fill_rect(x + w - t, y + t, t, h - 2 * t, color, true);
}

Argb32SurfaceView ClassicRgbaSurface::as_argb32_view() {
    if (empty()) {
        throw std::invalid_argument("Cannot create Argb32SurfaceView from empty surface");
    }
    if (format != ClassicPixelFormat::bgra8888) {
        throw std::logic_error("Argb32SurfaceView requires bgra8888 pixel layout");
    }
    if ((stride % 4) != 0) {
        throw std::logic_error("Argb32SurfaceView requires 4-byte aligned stride");
    }
    return {
        reinterpret_cast<std::uint32_t*>(data()),
        width,
        height,
        stride / 4,
    };
}

void ClassicRgbaSurface::copy_to_bgra(std::uint8_t* dst, int dst_stride_bytes, bool bottom_up) const {
    if (empty() || !dst) {
        throw std::invalid_argument("Invalid surface or null destination buffer");
    }
    if (dst_stride_bytes < width * 4) {
        throw std::invalid_argument("Destination BGRA stride is smaller than width * 4");
    }
    for (int y = 0; y < height; ++y) {
        const int src_y = bottom_up ? (height - 1 - y) : y;
        const std::uint8_t* src_row = row_bytes(src_y);
        std::uint8_t* dst_row = dst + static_cast<std::size_t>(y) * static_cast<std::size_t>(dst_stride_bytes);
        if (format == ClassicPixelFormat::bgra8888) {
            std::memcpy(dst_row, src_row, static_cast<std::size_t>(width) * 4u);
        } else {
            for (int x = 0; x < width; ++x) {
                const std::size_t off = static_cast<std::size_t>(x) * 4u;
                dst_row[off + 0] = src_row[off + 2];
                dst_row[off + 1] = src_row[off + 1];
                dst_row[off + 2] = src_row[off + 0];
                dst_row[off + 3] = src_row[off + 3];
            }
        }
    }
}

void ClassicRgbaSurface::copy_to_rgba(std::uint8_t* dst, int dst_stride_bytes, bool bottom_up) const {
    if (empty() || !dst) {
        throw std::invalid_argument("Invalid surface or null destination buffer");
    }
    if (dst_stride_bytes < width * 4) {
        throw std::invalid_argument("Destination RGBA stride is smaller than width * 4");
    }
    for (int y = 0; y < height; ++y) {
        const int src_y = bottom_up ? (height - 1 - y) : y;
        const std::uint8_t* src_row = row_bytes(src_y);
        std::uint8_t* dst_row = dst + static_cast<std::size_t>(y) * static_cast<std::size_t>(dst_stride_bytes);
        if (format == ClassicPixelFormat::rgba8888) {
            std::memcpy(dst_row, src_row, static_cast<std::size_t>(width) * 4u);
        } else {
            for (int x = 0; x < width; ++x) {
                const std::size_t off = static_cast<std::size_t>(x) * 4u;
                dst_row[off + 0] = src_row[off + 2];
                dst_row[off + 1] = src_row[off + 1];
                dst_row[off + 2] = src_row[off + 0];
                dst_row[off + 3] = src_row[off + 3];
            }
        }
    }
}

std::vector<std::uint8_t> ClassicRgbaSurface::to_bgra_bytes(bool bottom_up) const {
    if (empty()) throw std::invalid_argument("Cannot convert empty surface to BGRA");
    const int tight_stride = width * 4;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(tight_stride) * static_cast<std::size_t>(height));
    copy_to_bgra(out.data(), tight_stride, bottom_up);
    return out;
}

std::vector<std::uint8_t> ClassicRgbaSurface::to_rgba_bytes(bool bottom_up) const {
    if (empty()) throw std::invalid_argument("Cannot convert empty surface to RGBA");
    const int tight_stride = width * 4;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(tight_stride) * static_cast<std::size_t>(height));
    copy_to_rgba(out.data(), tight_stride, bottom_up);
    return out;
}

ClassicRgbaSurface ClassicRgbaSurface::converted(ClassicPixelFormat target_format) const {
    if (empty()) throw std::invalid_argument("Cannot convert empty surface");
    ClassicRgbaSurface out = ClassicRgbaSurface::create(width, height, target_format);
    if (target_format == ClassicPixelFormat::bgra8888) {
        copy_to_bgra(out.data(), out.stride, false);
    } else {
        copy_to_rgba(out.data(), out.stride, false);
    }
    return out;
}

void ClassicRgbaSurface::convert_in_place(ClassicPixelFormat target_format) {
    if (empty()) throw std::invalid_argument("Cannot convert empty surface in place");
    if (format == target_format) return;
    for (int y = 0; y < height; ++y) {
        std::uint8_t* row = row_bytes(y);
        for (int x = 0; x < width; ++x) {
            std::uint8_t* p = row + static_cast<std::size_t>(x) * 4u;
            std::swap(p[0], p[2]);
        }
    }
    format = target_format;
}

ClassicRgbaSurface ClassicRgbaSurface::scaled_integer(int scale) const {
    if (empty()) throw std::invalid_argument("Cannot scale empty surface");
    const int s = validate_scale(scale);
    if (s == 1 && stride == width * 4) return *this;
    ClassicRgbaSurface out = ClassicRgbaSurface::create(width * s, height * s, format);
    for (int y = 0; y < height; ++y) {
        const std::uint8_t* src_row = row_bytes(y);
        for (int sy = 0; sy < s; ++sy) {
            std::uint8_t* dst_row = out.row_bytes(y * s + sy);
            for (int x = 0; x < width; ++x) {
                const std::uint8_t* sp = src_row + static_cast<std::size_t>(x) * 4u;
                for (int sx = 0; sx < s; ++sx) {
                    std::uint8_t* dp = dst_row + static_cast<std::size_t>(x * s + sx) * 4u;
                    std::memcpy(dp, sp, 4u);
                }
            }
        }
    }
    return out;
}

// ============================================================================
// 64-Entry NES Master Palette & 34-Team Kit Definitions
// ============================================================================

const std::array<ClassicRgbaColor, 64>& nes_master_palette() noexcept {
    static const std::array<ClassicRgbaColor, 64> palette{{
        {0x54, 0x54, 0x54, 0xFF}, {0x00, 0x1E, 0x74, 0xFF}, {0x08, 0x10, 0x90, 0xFF}, {0x30, 0x00, 0x88, 0xFF},
        {0x44, 0x00, 0x64, 0xFF}, {0x5C, 0x00, 0x30, 0xFF}, {0x54, 0x04, 0x00, 0xFF}, {0x3C, 0x18, 0x00, 0xFF},
        {0x20, 0x2A, 0x00, 0xFF}, {0x08, 0x3A, 0x00, 0xFF}, {0x00, 0x40, 0x00, 0xFF}, {0x00, 0x3C, 0x00, 0xFF},
        {0x00, 0x32, 0x3C, 0xFF}, {0x00, 0x00, 0x00, 0xFF}, {0x00, 0x00, 0x00, 0xFF}, {0x00, 0x00, 0x00, 0xFF},

        {0x98, 0x96, 0x98, 0xFF}, {0x08, 0x4C, 0xC4, 0xFF}, {0x30, 0x32, 0xEC, 0xFF}, {0x5C, 0x1E, 0xE4, 0xFF},
        {0x88, 0x14, 0xB0, 0xFF}, {0xA0, 0x14, 0x64, 0xFF}, {0x98, 0x22, 0x20, 0xFF}, {0x78, 0x3C, 0x00, 0xFF},
        {0x54, 0x5A, 0x00, 0xFF}, {0x28, 0x72, 0x00, 0xFF}, {0x08, 0x7C, 0x00, 0xFF}, {0x00, 0x76, 0x28, 0xFF},
        {0x00, 0x66, 0x78, 0xFF}, {0x00, 0x00, 0x00, 0xFF}, {0x00, 0x00, 0x00, 0xFF}, {0x00, 0x00, 0x00, 0xFF},

        {0xEC, 0xEE, 0xEC, 0xFF}, {0x4C, 0x9A, 0xEC, 0xFF}, {0x78, 0x7C, 0xEC, 0xFF}, {0xB0, 0x62, 0xEC, 0xFF},
        {0xE4, 0x54, 0xEC, 0xFF}, {0xEC, 0x58, 0xB4, 0xFF}, {0xEC, 0x6A, 0x64, 0xFF}, {0xD4, 0x88, 0x20, 0xFF},
        {0xA0, 0xAA, 0x00, 0xFF}, {0x74, 0xC4, 0x00, 0xFF}, {0x4C, 0xD0, 0x20, 0xFF}, {0x38, 0xCC, 0x6C, 0xFF},
        {0x38, 0xB4, 0xCC, 0xFF}, {0x3C, 0x3C, 0x3C, 0xFF}, {0x00, 0x00, 0x00, 0xFF}, {0x00, 0x00, 0x00, 0xFF},

        {0xEC, 0xEE, 0xEC, 0xFF}, {0xA8, 0xCC, 0xEC, 0xFF}, {0xBC, 0xBC, 0xEC, 0xFF}, {0xD4, 0xB2, 0xEC, 0xFF},
        {0xEC, 0xAE, 0xEC, 0xFF}, {0xEC, 0xAE, 0xD4, 0xFF}, {0xEC, 0xB4, 0xB0, 0xFF}, {0xE4, 0xC4, 0x90, 0xFF},
        {0xCC, 0xD2, 0x78, 0xFF}, {0xB4, 0xDE, 0x78, 0xFF}, {0xA8, 0xE2, 0x90, 0xFF}, {0x98, 0xE2, 0xB4, 0xFF},
        {0xA0, 0xD6, 0xE4, 0xFF}, {0xA0, 0xA2, 0xA0, 0xFF}, {0x00, 0x00, 0x00, 0xFF}, {0x00, 0x00, 0x00, 0xFF},
    }};
    return palette;
}

ChrPalette make_chr_palette(
    const ClassicNesSubpaletteIndices& indices,
    bool transparent_index_zero) noexcept {
    const auto& master = nes_master_palette();
    ChrPalette out{};
    for (std::size_t i = 0; i < 4; ++i) {
        ClassicRgbaColor c = master[indices[i] & 0x3Fu];
        if (i == 0 && transparent_index_zero) {
            c.a = 0u;
        }
        out[i] = c.to_argb32_u32();
    }
    return out;
}

std::array<ClassicRgbaColor, 4> make_nes_rgba_palette(
    const ClassicNesSubpaletteIndices& indices,
    bool transparent_index_zero) noexcept {
    const auto& master = nes_master_palette();
    std::array<ClassicRgbaColor, 4> out{};
    for (std::size_t i = 0; i < 4; ++i) {
        ClassicRgbaColor c = master[indices[i] & 0x3Fu];
        if (i == 0 && transparent_index_zero) {
            c.a = 0u;
        }
        out[i] = c;
    }
    return out;
}

ClassicTeamKit default_team_kit(std::uint8_t team_id, bool away_kit) {
    if (team_id >= classic_team_kit_count) {
        throw std::out_of_range("Classic team_id must be in 0..33");
    }
    struct KitColors {
        ClassicRgbaColor primary;
        ClassicRgbaColor secondary;
        ClassicRgbaColor shorts;
        ClassicRgbaColor socks;
        std::uint8_t nes_primary;
        std::uint8_t nes_secondary;
    };
    static constexpr std::array<KitColors, 12> kit_bank{{
        {{0xF5, 0xF7, 0xEB, 0xFF}, {0x24, 0x70, 0xD8, 0xFF}, {0x1B, 0x45, 0x8F, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, 0x20, 0x11}, // 0: White / Royal Blue
        {{0x24, 0x70, 0xD8, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0x24, 0x70, 0xD8, 0xFF}, 0x11, 0x20}, // 1: Royal Blue / White
        {{0xE0, 0x43, 0x3E, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0x22, 0x26, 0x30, 0xFF}, {0xE0, 0x43, 0x3E, 0xFF}, 0x16, 0x20}, // 2: Crimson / White
        {{0xF2, 0xC6, 0x36, 0xFF}, {0x1E, 0x7E, 0x48, 0xFF}, {0x1E, 0x52, 0xA8, 0xFF}, {0xF2, 0xC6, 0x36, 0xFF}, 0x28, 0x1A}, // 3: Brazil Gold / Green
        {{0x58, 0xB8, 0xEC, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0x1B, 0x23, 0x32, 0xFF}, {0x58, 0xB8, 0xEC, 0xFF}, 0x21, 0x20}, // 4: Sky Blue / White
        {{0x25, 0x8E, 0x52, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0x25, 0x8E, 0x52, 0xFF}, 0x1A, 0x20}, // 5: Emerald / White
        {{0xF0, 0x82, 0x28, 0xFF}, {0x1E, 0x22, 0x2C, 0xFF}, {0x1E, 0x22, 0x2C, 0xFF}, {0xF0, 0x82, 0x28, 0xFF}, 0x27, 0x0F}, // 6: Orange / Black
        {{0x7A, 0x42, 0xC4, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0x28, 0x22, 0x44, 0xFF}, {0x7A, 0x42, 0xC4, 0xFF}, 0x14, 0x20}, // 7: Violet / White
        {{0x28, 0x32, 0x46, 0xFF}, {0xFA, 0xCE, 0x5F, 0xFF}, {0x28, 0x32, 0x46, 0xFF}, {0xFA, 0xCE, 0x5F, 0xFF}, 0x01, 0x28}, // 8: Navy / Gold
        {{0xE8, 0xEC, 0xEC, 0xFF}, {0x20, 0x24, 0x2A, 0xFF}, {0x20, 0x24, 0x2A, 0xFF}, {0xE8, 0xEC, 0xEC, 0xFF}, 0x30, 0x0F}, // 9: Silver / Black
        {{0x1E, 0x86, 0x8E, 0xFF}, {0xF5, 0xF7, 0xEB, 0xFF}, {0x14, 0x46, 0x54, 0xFF}, {0x1E, 0x86, 0x8E, 0xFF}, 0x1C, 0x20}, // 10: Teal / White
        {{0xB8, 0x2C, 0x5A, 0xFF}, {0x58, 0xB8, 0xEC, 0xFF}, {0x2C, 0x24, 0x44, 0xFF}, {0xB8, 0x2C, 0x5A, 0xFF}, 0x15, 0x21}, // 11: Claret / Sky
    }};

    const std::size_t home_idx = team_id % kit_bank.size();
    const std::size_t away_idx = (home_idx + 1u + (team_id % 5u)) % kit_bank.size();
    const KitColors& chosen = kit_bank[away_kit ? away_idx : home_idx];

    ClassicTeamKit kit{};
    kit.team_id = team_id;
    kit.jersey_primary = chosen.primary;
    kit.jersey_secondary = chosen.secondary;
    kit.shorts = chosen.shorts;
    kit.socks = chosen.socks;
    kit.keeper_jersey = away_kit ? ClassicRgbaColor{0xA4, 0x54, 0xCC, 0xFF}
                                 : ClassicRgbaColor{0xFA, 0xCE, 0x5F, 0xFF};
    kit.keeper_accent = away_kit ? ClassicRgbaColor{0xF5, 0xF7, 0xEB, 0xFF}
                                 : ClassicRgbaColor{0x21, 0x65, 0x46, 0xFF};
    kit.nes_field_palette = {0x0Fu, chosen.nes_primary, chosen.nes_secondary, 0x36u};
    kit.nes_keeper_palette = {0x0Fu, static_cast<std::uint8_t>(away_kit ? 0x14u : 0x27u), 0x20u, 0x36u};
    return kit;
}

std::vector<ClassicColorReplacement> build_kit_swap_table(
    const ClassicKitColorKeys& keys,
    const ClassicTeamKit& kit,
    bool is_keeper) {
    std::vector<ClassicColorReplacement> table;
    if (is_keeper) {
        table.push_back({keys.keeper_jersey, kit.keeper_jersey});
        table.push_back({keys.keeper_accent, kit.keeper_accent});
    } else {
        table.push_back({keys.jersey_primary, kit.jersey_primary});
        table.push_back({keys.jersey_secondary, kit.jersey_secondary});
    }
    table.push_back({keys.shorts, kit.shorts});
    table.push_back({keys.socks, kit.socks});
    return table;
}

// ============================================================================
// Image Format Dispatchers
// ============================================================================

ClassicRgbaSurface decode_raw_rgba_image(
    const std::uint8_t* data,
    std::size_t size,
    int width,
    int height) {
    if (!data || width <= 0 || height <= 0 || width > max_image_dimension || height > max_image_dimension) {
        throw std::invalid_argument("Invalid raw RGBA image dimensions or pointer");
    }
    const std::size_t expected = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    if (size != expected) {
        throw std::invalid_argument("Raw RGBA buffer size does not match width * height * 4");
    }
    ClassicRgbaSurface out = ClassicRgbaSurface::create(width, height, ClassicPixelFormat::rgba8888);
    std::memcpy(out.data(), data, expected);
    return out;
}

ClassicRgbaSurface decode_image_bytes(
    const std::uint8_t* data,
    std::size_t size,
    ClassicImageFormat format,
    int raw_width,
    int raw_height) {
    if (!data || size == 0) {
        throw std::invalid_argument("Empty image byte buffer");
    }
    ClassicImageFormat effective = format;
    if (effective == ClassicImageFormat::auto_detect) {
        if (size >= 8 && data[0] == 0x89u && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') {
            effective = ClassicImageFormat::png;
        } else if (size >= 2 && data[0] == 'B' && data[1] == 'M') {
            effective = ClassicImageFormat::bmp;
        } else if (size >= 3 && data[0] == 'P' && data[1] == '7' && (data[2] == '\n' || data[2] == '\r')) {
            effective = ClassicImageFormat::pam;
        } else if (size >= 18 && (data[2] == 2 || data[2] == 3 || data[2] == 10 || data[2] == 11) && data[1] == 0) {
            effective = ClassicImageFormat::tga;
        } else if (raw_width > 0 && raw_height > 0) {
            effective = ClassicImageFormat::raw_rgba;
        } else {
            throw std::runtime_error("Unable to auto-detect image format");
        }
    }

    switch (effective) {
    case ClassicImageFormat::png: return decode_png_bytes(data, size);
    case ClassicImageFormat::bmp: return decode_bmp_bytes(data, size);
    case ClassicImageFormat::tga: return decode_tga_bytes(data, size);
    case ClassicImageFormat::pam: return decode_pam_bytes(data, size);
    case ClassicImageFormat::raw_rgba: return decode_raw_rgba_image(data, size, raw_width, raw_height);
    default: throw std::invalid_argument("Unsupported image format");
    }
}

ClassicRgbaSurface load_image_file(
    const std::filesystem::path& path,
    ClassicImageFormat format,
    int raw_width,
    int raw_height) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open image file: " + path.u8string());
    }
    const std::vector<std::uint8_t> bytes(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>());
    if (file.bad()) {
        throw std::runtime_error("Failed reading image file: " + path.u8string());
    }
    return decode_image_bytes(bytes.data(), bytes.size(), format, raw_width, raw_height);
}

ClassicSpritePackManifest parse_sprite_pack_manifest_json(
    const std::string& json_text,
    const std::filesystem::path& asset_root) {
    const auto loader = [&](const std::string& rel_path) -> std::vector<std::uint8_t> {
        const std::filesystem::path p = std::filesystem::u8path(rel_path);
        const std::filesystem::path resolved = p.is_absolute() ? p : (asset_root / p);
        std::ifstream file(resolved, std::ios::binary);
        if (!file) {
            throw std::runtime_error("Cannot open sprite sheet asset: " + resolved.u8string());
        }
        std::vector<std::uint8_t> bytes(
            (std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>());
        if (file.bad()) {
            throw std::runtime_error("Failed reading sprite sheet asset: " + resolved.u8string());
        }
        return bytes;
    };
    return parse_manifest_impl(json_text, loader);
}

ClassicSpritePackManifest parse_sprite_pack_manifest_memory(
    const std::string& json_text,
    const ClassicVirtualFileMap& virtual_files) {
    const auto loader = [&](const std::string& rel_path) -> std::vector<std::uint8_t> {
        const auto it = virtual_files.find(rel_path);
        if (it == virtual_files.end()) {
            throw std::runtime_error("Missing virtual sprite asset: " + rel_path);
        }
        return it->second;
    };
    return parse_manifest_impl(json_text, loader);
}

namespace {

bool ends_with_png_icase(std::string_view path) noexcept {
    if (path.size() < 4u) return false;
    const std::string_view ext = path.substr(path.size() - 4u);
    auto eq = [](char a, char b) noexcept {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(a))) == b;
    };
    return ext[0] == '.' && eq(ext[1], 'p') && eq(ext[2], 'n') && eq(ext[3], 'g');
}

std::vector<std::uint8_t> read_regular_non_symlink_bytes(
    const std::filesystem::path& path,
    std::size_t max_bytes,
    std::string_view label) {
    std::error_code ec;
    const auto st = std::filesystem::symlink_status(path, ec);
    if (ec || st.type() == std::filesystem::file_type::not_found) {
        throw std::runtime_error(std::string(label) + " not found: " + path.u8string());
    }
    if (st.type() == std::filesystem::file_type::symlink || !std::filesystem::is_regular_file(st)) {
        throw std::runtime_error(std::string(label) + " must be a regular non-symlink file: " + path.u8string());
    }
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("Cannot open " + std::string(label) + ": " + path.u8string());
    }
    const std::streamoff sz = file.tellg();
    if (sz < 0 || static_cast<std::uint64_t>(sz) > static_cast<std::uint64_t>(max_bytes)) {
        throw std::runtime_error(std::string(label) + " exceeds size limit: " + path.u8string());
    }
    file.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
    if (!bytes.empty()) {
        file.read(reinterpret_cast<char*>(bytes.data()), sz);
        if (!file || file.gcount() != sz) {
            throw std::runtime_error("Failed reading " + std::string(label) + ": " + path.u8string());
        }
    }
    return bytes;
}

std::string read_regular_non_symlink_text(
    const std::filesystem::path& path,
    std::size_t max_bytes,
    std::string_view label) {
    const auto bytes = read_regular_non_symlink_bytes(path, max_bytes, label);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

std::string_view field_animation_key(agy::FieldAnimation anim) noexcept {
    switch (anim) {
    case agy::FieldAnimation::idle: return "idle";
    case agy::FieldAnimation::run: return "run";
    case agy::FieldAnimation::dribble: return "dribble";
    case agy::FieldAnimation::shoot: return "shoot";
    case agy::FieldAnimation::pass: return "pass";
    case agy::FieldAnimation::tackle: return "tackle";
    case agy::FieldAnimation::block: return "block";
    case agy::FieldAnimation::intercept: return "intercept";
    case agy::FieldAnimation::stunned: return "stunned";
    case agy::FieldAnimation::celebrate: return "celebrate";
    }
    return "idle";
}

std::string_view portrait_expression_key(agy::PortraitExpression expr) noexcept {
    switch (expr) {
    case agy::PortraitExpression::neutral: return "neutral";
    case agy::PortraitExpression::determined: return "determined";
    case agy::PortraitExpression::shocked: return "shocked";
    case agy::PortraitExpression::shouting: return "shouting";
    case agy::PortraitExpression::smiling: return "smiling";
    case agy::PortraitExpression::exhausted: return "exhausted";
    }
    return "neutral";
}

template <typename Loader>
void overlay_character_assets_into_manifest(
    ClassicSpritePackManifest& manifest,
    const std::string& json_text,
    std::uint8_t home_team_id,
    std::uint8_t away_team_id,
    Loader&& load_png_bytes) {
    agy::CharacterAssetCatalog catalog;
    std::string parse_err;
    if (!agy::try_parse_character_asset_catalog_json(json_text, catalog, parse_err)) {
        throw std::invalid_argument(parse_err.empty() ? "Invalid character_assets.json" : parse_err);
    }

    std::unordered_map<std::string, std::string> sheet_by_path;
    std::unordered_map<std::string, std::string> sprite_by_role_path;

    auto ensure_png_sprite = [&](const std::string& rel_path, bool is_portrait, bool palette_swap) -> std::string {
        if (!agy::is_safe_character_asset_path(rel_path) || !ends_with_png_icase(rel_path)) {
            throw std::invalid_argument("Unsafe or unsupported character asset image path: " + rel_path);
        }
        const std::string role_key =
            std::string(is_portrait ? "P:" : (palette_swap ? "F1:" : "F0:")) + rel_path;
        if (const auto it_sp = sprite_by_role_path.find(role_key); it_sp != sprite_by_role_path.end()) {
            return it_sp->second;
        }
        std::string sheet_id;
        int img_w = 0;
        int img_h = 0;
        if (const auto it_sh = sheet_by_path.find(rel_path); it_sh != sheet_by_path.end()) {
            sheet_id = it_sh->second;
            const auto& existing = manifest.sheets.at(sheet_id);
            img_w = existing.width;
            img_h = existing.height;
        } else {
            const std::vector<std::uint8_t> bytes = load_png_bytes(rel_path);
            ClassicRgbaSurface decoded =
                decode_image_bytes(bytes.data(), bytes.size(), ClassicImageFormat::png, 0, 0);
            if (decoded.empty()) {
                throw std::invalid_argument("Decoded character PNG is empty: " + rel_path);
            }
            img_w = decoded.width;
            img_h = decoded.height;
            sheet_id = "__char_sheet_" + rel_path;
            manifest.sheets[sheet_id] = std::move(decoded);
            sheet_by_path.emplace(rel_path, sheet_id);
        }
        const std::string sprite_key =
            std::string(is_portrait ? "__char_portrait_" : (palette_swap ? "__char_field_swap_" : "__char_field_")) +
            rel_path;
        ClassicAtlasSpriteDef def;
        def.key = sprite_key;
        def.sheet_id = sheet_id;
        def.x = 0;
        def.y = 0;
        def.w = img_w;
        def.h = img_h;
        def.anchor_x = is_portrait ? 0 : (img_w / 2);
        def.anchor_y = is_portrait ? 0 : ((img_h * 5) / 6);
        def.palette_swap = !is_portrait && palette_swap;
        manifest.sprites[sprite_key] = std::move(def);
        sprite_by_role_path.emplace(role_key, sprite_key);
        return sprite_key;
    };

    for (const auto& ch : catalog.characters) {
        const std::string id_str = std::to_string(ch.character_id);
        const std::string actor_prefix = "actor_" + id_str + "_";
        const std::string portrait_prefix = "portrait_actor_" + id_str + "_";

        const bool apply_actor_kit = (ch.character_id <= 255u) && !ch.kit_palette.empty();
        if (apply_actor_kit) {
            const std::uint8_t aid = static_cast<std::uint8_t>(ch.character_id);
            const bool is_away = aid >= 12u;
            ClassicTeamKit kit = manifest.actor_kits.count(aid) != 0u
                ? manifest.actor_kits.at(aid)
                : default_team_kit(is_away ? away_team_id : home_team_id, is_away);
            for (const auto& kv : ch.kit_palette) {
                const ClassicRgbaColor c = ClassicRgbaColor::from_rgba_u32(kv.second);
                if (kv.first == "jersey_primary" || kv.first == "jersey" || kv.first == "primary") {
                    kit.jersey_primary = c;
                } else if (kv.first == "jersey_secondary" || kv.first == "secondary" || kv.first == "trim") {
                    kit.jersey_secondary = c;
                } else if (kv.first == "shorts") {
                    kit.shorts = c;
                } else if (kv.first == "socks") {
                    kit.socks = c;
                } else if (kv.first == "keeper_jersey" || kv.first == "gk_jersey") {
                    kit.keeper_jersey = c;
                } else if (kv.first == "keeper_accent" || kv.first == "gk_accent") {
                    kit.keeper_accent = c;
                }
            }
            manifest.actor_kits[aid] = kit;
        }

        for (const auto& fc : ch.field_clips) {
            const std::string_view anim_name = field_animation_key(fc.first);
            ClassicSpriteAnimationClip clip;
            clip.frame_duration_ms = static_cast<std::uint32_t>(std::min<std::uint64_t>(
                static_cast<std::uint64_t>(std::max<std::uint32_t>(fc.second.frame_ticks, 1u)) * 16ULL,
                60000ULL));
            clip.loop = fc.second.loop;
            clip.frames.reserve(fc.second.frames.size());
            for (const auto& frame_path : fc.second.frames) {
                clip.frames.push_back(ensure_png_sprite(frame_path, false, apply_actor_kit));
            }
            manifest.animations[actor_prefix + std::string(anim_name)] = std::move(clip);
        }

        for (const auto& pe : ch.portraits) {
            const std::string_view expr_name = portrait_expression_key(pe.first);
            const std::string sprite_key = ensure_png_sprite(pe.second, true, false);
            ClassicSpriteAnimationClip pclip;
            pclip.frames.push_back(sprite_key);
            pclip.frame_duration_ms = 120u;
            pclip.loop = true;
            manifest.animations[portrait_prefix + std::string(expr_name)] = std::move(pclip);
        }
    }

    manifest.character_asset_profile_count = catalog.characters.size();
}

std::vector<std::uint8_t> read_character_png_from_root(
    const std::filesystem::path& asset_root,
    const std::string& rel_path) {
    if (!agy::is_safe_character_asset_path(rel_path) || !ends_with_png_icase(rel_path)) {
        throw std::invalid_argument("Unsafe or unsupported character asset image path: " + rel_path);
    }
    const std::filesystem::path effective_root = asset_root.empty() ? std::filesystem::path(".") : asset_root;
    const std::filesystem::path resolved = resolve_safe_classic_mod_asset_path(effective_root, rel_path, true);
    return read_regular_non_symlink_bytes(resolved, 32u * 1024u * 1024u, "Character PNG asset");
}

bool is_known_character_field_clip_key(std::string_view key, bool allow_runtime_aliases) noexcept {
    static constexpr std::array<std::string_view, 10> kCharClips{
        "idle", "run", "dribble", "shoot", "pass", "tackle", "block", "intercept", "stunned", "celebrate"};
    for (const auto k : kCharClips) {
        if (key == k) return true;
    }
    if (allow_runtime_aliases) {
        return key == "kick" || key == "keeper_idle" || key == "keeper_dive";
    }
    return false;
}

bool is_known_character_portrait_key(std::string_view key) noexcept {
    static constexpr std::array<std::string_view, 6> kPortraits{
        "neutral", "determined", "shocked", "shouting", "smiling", "exhausted"};
    for (const auto k : kPortraits) {
        if (key == k) return true;
    }
    return false;
}

bool try_parse_u64_decimal(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) return false;
    std::uint64_t v = 0u;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');
        if (v > (std::numeric_limits<std::uint64_t>::max() - digit) / 10u) return false;
        v = v * 10u + digit;
    }
    out = v;
    return true;
}

template <typename Loader>
std::vector<ClassicCharacterAssetValidationIssue> validate_character_assets_overlay_impl(
    const std::string& json_text,
    Loader&& load_png_bytes) {
    std::vector<ClassicCharacterAssetValidationIssue> issues;
    JsonValue root;
    try {
        root = JsonParser(json_text).parse_root();
    } catch (const std::exception& ex) {
        issues.push_back(ClassicCharacterAssetValidationIssue{0u, "manifest", "", ex.what()});
        return issues;
    }
    if (root.kind != JsonValue::Kind::object_val) {
        issues.push_back(ClassicCharacterAssetValidationIssue{0u, "manifest", "", "Root must be a JSON object"});
        return issues;
    }
    const auto* ver = root.find("version");
    if (!ver || !ver->is_integer || ver->int_v != 1) {
        issues.push_back(ClassicCharacterAssetValidationIssue{0u, "manifest", "version", "Unsupported or missing character catalog version"});
    }
    const auto* chars = root.find("characters");
    if (!chars || chars->kind != JsonValue::Kind::array_val) {
        issues.push_back(ClassicCharacterAssetValidationIssue{0u, "manifest", "characters", "Missing or invalid 'characters' array"});
        return issues;
    }
    if (chars->array_v.size() > 4096u) {
        issues.push_back(ClassicCharacterAssetValidationIssue{0u, "manifest", "characters", "Character count exceeds 4096"});
    }

    std::vector<std::uint64_t> seen_ids;
    for (const auto& entry : chars->array_v) {
        if (entry.kind != JsonValue::Kind::object_val) {
            issues.push_back(ClassicCharacterAssetValidationIssue{0u, "character_id", "", "Character entry must be an object"});
            continue;
        }
        std::uint64_t cid = 0u;
        const auto* id_val = entry.find("id");
        if (!id_val || id_val->kind != JsonValue::Kind::number_val) {
            issues.push_back(ClassicCharacterAssetValidationIssue{0u, "character_id", "id", "Missing or non-numeric character id"});
        } else if (!id_val->is_integer || id_val->int_v < 0 ||
                   static_cast<std::uint64_t>(id_val->int_v) > std::numeric_limits<std::uint32_t>::max()) {
            const std::uint64_t diag_id = (id_val->is_integer && id_val->int_v >= 0)
                ? static_cast<std::uint64_t>(id_val->int_v)
                : 0u;
            issues.push_back(ClassicCharacterAssetValidationIssue{diag_id, "character_id", "id", "Character ID out of range 0..4294967295"});
            cid = diag_id;
        } else {
            cid = static_cast<std::uint64_t>(id_val->int_v);
            if (std::find(seen_ids.begin(), seen_ids.end(), cid) != seen_ids.end()) {
                issues.push_back(ClassicCharacterAssetValidationIssue{cid, "character_id", "id", "Duplicate character id"});
            } else {
                seen_ids.push_back(cid);
            }
        }

        auto check_png_ref = [&](const std::string& rel_path, std::string_view key_ctx) {
            if (!agy::is_safe_character_asset_path(rel_path) || !ends_with_png_icase(rel_path)) {
                issues.push_back(ClassicCharacterAssetValidationIssue{
                    cid, "security", rel_path, "Unsafe or non-PNG asset reference in " + std::string(key_ctx)});
                return;
            }
            try {
                const std::vector<std::uint8_t> bytes = load_png_bytes(rel_path);
                const ClassicRgbaSurface img = decode_image_bytes(bytes.data(), bytes.size(), ClassicImageFormat::png, 0, 0);
                if (img.empty()) {
                    issues.push_back(ClassicCharacterAssetValidationIssue{
                        cid, "png_asset", rel_path, "Decoded PNG image is empty"});
                }
            } catch (const std::exception& ex) {
                issues.push_back(ClassicCharacterAssetValidationIssue{
                    cid, "png_asset", rel_path, ex.what()});
            }
        };

        if (const auto* kit = entry.find("kit_palette")) {
            if (kit->kind != JsonValue::Kind::object_val) {
                issues.push_back(ClassicCharacterAssetValidationIssue{cid, "kit_palette", "", "kit_palette must be an object"});
            } else {
                for (const auto& kv : kit->object_v) {
                    if (!kv.second.is_integer || kv.second.int_v < 0 ||
                        static_cast<std::uint64_t>(kv.second.int_v) > std::numeric_limits<std::uint32_t>::max()) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "kit_palette", kv.first, "kit_palette color out of RRGGBBAA uint32 range"});
                    }
                }
            }
        }

        if (const auto* clips = entry.find("field_clips")) {
            if (clips->kind != JsonValue::Kind::object_val) {
                issues.push_back(ClassicCharacterAssetValidationIssue{cid, "field_clip", "", "field_clips must be an object"});
            } else {
                for (const auto& kv : clips->object_v) {
                    if (!is_known_character_field_clip_key(kv.first, false)) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "field_clip", kv.first, "Invalid field_clips key"});
                    }
                    if (kv.second.kind != JsonValue::Kind::object_val) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "field_clip", kv.first, "Clip entry must be an object"});
                        continue;
                    }
                    const auto* ticks = kv.second.find("frame_ticks");
                    if (!ticks || !ticks->is_integer || ticks->int_v < 1 ||
                        static_cast<std::uint64_t>(ticks->int_v) > std::numeric_limits<std::uint32_t>::max()) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "field_clip", kv.first, "Clip frame_ticks must be integer >= 1"});
                    }
                    const auto* loop = kv.second.find("loop");
                    if (!loop || loop->kind != JsonValue::Kind::bool_val) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "field_clip", kv.first, "Clip loop must be boolean"});
                    }
                    const auto* frames = kv.second.find("frames");
                    if (!frames || frames->kind != JsonValue::Kind::array_val || frames->array_v.empty()) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "field_clip", kv.first, "Clip requires non-empty frames array"});
                        continue;
                    }
                    for (const auto& f : frames->array_v) {
                        if (f.kind != JsonValue::Kind::string_val) {
                            issues.push_back(ClassicCharacterAssetValidationIssue{
                                cid, "png_asset", kv.first, "Frame path must be string"});
                        } else {
                            check_png_ref(f.string_v, kv.first);
                        }
                    }
                }
            }
        }

        if (const auto* ports = entry.find("portraits")) {
            if (ports->kind != JsonValue::Kind::object_val) {
                issues.push_back(ClassicCharacterAssetValidationIssue{cid, "portrait", "", "portraits must be an object"});
            } else {
                for (const auto& kv : ports->object_v) {
                    if (!is_known_character_portrait_key(kv.first)) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "portrait", kv.first, "Invalid portrait expression key"});
                    }
                    if (kv.second.kind != JsonValue::Kind::string_val) {
                        issues.push_back(ClassicCharacterAssetValidationIssue{
                            cid, "png_asset", kv.first, "Portrait path must be string"});
                    } else {
                        check_png_ref(kv.second.string_v, kv.first);
                    }
                }
            }
        }
    }
    return issues;
}

} // namespace

std::optional<std::filesystem::path> resolve_companion_character_assets_path(
    const std::filesystem::path& manifest_or_dir_path) {
    if (manifest_or_dir_path.empty()) return std::nullopt;
    std::error_code ec;
    const auto st = std::filesystem::symlink_status(manifest_or_dir_path, ec);
    std::filesystem::path candidate;
    if (!ec && std::filesystem::is_directory(st)) {
        candidate = manifest_or_dir_path / "character_assets.json";
    } else if (manifest_or_dir_path.filename() == "character_assets.json") {
        candidate = manifest_or_dir_path;
    } else {
        const std::filesystem::path parent = manifest_or_dir_path.parent_path();
        candidate = parent.empty() ? std::filesystem::path("character_assets.json") : (parent / "character_assets.json");
    }
    std::error_code comp_ec;
    const auto comp_st = std::filesystem::symlink_status(candidate, comp_ec);
    if (comp_ec || comp_st.type() == std::filesystem::file_type::not_found) {
        return std::nullopt;
    }
    return candidate;
}

// ============================================================================
// Aspect-Neutral 4:3 (256x240) & 16:9 (426x240) Camera & Viewport
// ============================================================================

ClassicPitchViewport ClassicPitchViewport::create(
    const ClassicViewportSpec& spec,
    std::uint16_t focus_x_8_8) {
    const int scale = validate_scale(spec.render_scale);
    const int base_w = spec.aspect == ClassicViewportAspect::aspect_16_9
                           ? classic_base_width_16_9
                           : classic_base_width_4_3;
    ClassicPitchViewport vp{};
    vp.aspect = spec.aspect;
    vp.camera_mode = spec.camera_mode;
    vp.render_scale = scale;
    vp.canvas_width = base_w * scale;
    vp.canvas_height = classic_base_height * scale;

    if (spec.camera_mode == ClassicCameraMode::fit_pitch) {
        const double base_ppu = 1.5; // 160x96 world -> 240x144 base pixels (exact square pixels).
        vp.pixels_per_world_unit = base_ppu * static_cast<double>(scale);
        vp.pitch_w = 240 * scale;
        vp.pitch_h = 144 * scale;
        vp.pitch_x = ((base_w - 240) / 2) * scale;
        vp.pitch_y = 48 * scale;
        vp.world_origin_x = static_cast<double>(vp.pitch_x);
        vp.world_origin_y = static_cast<double>(vp.pitch_y);
    } else {
        const double base_ppu = 2.0; // 160x96 world -> 320x192 base pixels (exact square pixels).
        vp.pixels_per_world_unit = base_ppu * static_cast<double>(scale);
        const double full_pitch_w = 160.0 * base_ppu;
        const int full_pitch_h = 192 * scale;
        vp.pitch_y = 24 * scale;
        vp.pitch_h = full_pitch_h;

        if (base_w >= 352) {
            // 16:9 (426px) holds the full 320px pitch + goal nets simultaneously without scrolling.
            const double origin_base_x = (static_cast<double>(base_w) - full_pitch_w) * 0.5;
            vp.world_origin_x = origin_base_x * static_cast<double>(scale);
            vp.pitch_x = static_cast<int>(std::llround(vp.world_origin_x));
            vp.pitch_w = static_cast<int>(std::llround(full_pitch_w * static_cast<double>(scale)));
        } else {
            // 4:3 (256px) scrolls cleanly horizontally around focus_x_8_8, clamped to stadium bounds.
            const double focus_world = static_cast<double>(focus_x_8_8) / 256.0 - static_cast<double>(classic_pitch_min_x);
            const double focus_px = focus_world * base_ppu;
            const double min_cam = -16.0;
            const double max_cam = full_pitch_w + 16.0 - static_cast<double>(base_w);
            const double cam_x = std::clamp(focus_px - static_cast<double>(base_w) * 0.5, min_cam, max_cam);
            vp.world_origin_x = (-cam_x) * static_cast<double>(scale);
            const int x0 = std::max(0, static_cast<int>(std::llround(vp.world_origin_x)));
            const int x1 = std::min(vp.canvas_width, static_cast<int>(std::llround(vp.world_origin_x + full_pitch_w * scale)));
            vp.pitch_x = x0;
            vp.pitch_w = std::max(0, x1 - x0);
        }
        vp.world_origin_y = static_cast<double>(vp.pitch_y);
    }
    return vp;
}

ClassicScreenPoint ClassicPitchViewport::project_8_8(
    std::uint16_t world_x_8_8,
    std::uint16_t world_y_8_8) const noexcept {
    const double wx = static_cast<double>(world_x_8_8) / 256.0 - static_cast<double>(classic_pitch_min_x);
    const double wy = static_cast<double>(world_y_8_8) / 256.0 - static_cast<double>(classic_pitch_min_y);
    const int sx = static_cast<int>(std::llround(world_origin_x + wx * pixels_per_world_unit));
    const int sy = static_cast<int>(std::llround(world_origin_y + wy * pixels_per_world_unit));
    const bool vis = sx >= -16 * render_scale && sx <= canvas_width + 16 * render_scale &&
                     sy >= -16 * render_scale && sy <= canvas_height + 16 * render_scale;
    return {sx, sy, vis};
}

ClassicScreenPoint ClassicPitchViewport::project_byte(
    std::uint8_t world_x,
    std::uint8_t world_y) const noexcept {
    return project_8_8(
        static_cast<std::uint16_t>(world_x) << 8u,
        static_cast<std::uint16_t>(world_y) << 8u);
}

// ============================================================================
// ClassicSpritePackRenderer
// ============================================================================

std::string_view resolve_sprite_animation_frame(
    const ClassicSpritePackManifest* manifest,
    std::string_view clip_name,
    std::uint64_t elapsed_ms,
    std::string_view fallback_key) noexcept {
    if (!manifest) {
        return fallback_key;
    }
    const auto it = manifest->animations.find(std::string(clip_name));
    if (it == manifest->animations.end() || it->second.frames.empty()) {
        return fallback_key;
    }
    const ClassicSpriteAnimationClip& clip = it->second;
    const std::size_t frame_count = clip.frames.size();
    if (frame_count <= 1u) {
        return clip.frames.front();
    }
    const std::uint64_t dur = std::max<std::uint64_t>(1u, static_cast<std::uint64_t>(clip.frame_duration_ms));
    const std::size_t raw_idx = static_cast<std::size_t>(elapsed_ms / dur);
    std::size_t idx = 0u;
    if (clip.ping_pong) {
        const std::size_t period = (frame_count - 1u) * 2u;
        const std::size_t cycle_pos = clip.loop
            ? (raw_idx % period)
            : std::min<std::size_t>(raw_idx, period);
        idx = (cycle_pos < frame_count) ? cycle_pos : (period - cycle_pos);
    } else {
        idx = clip.loop
            ? (raw_idx % frame_count)
            : std::min<std::size_t>(raw_idx, frame_count - 1u);
    }
    return clip.frames[idx];
}

ClassicSpritePackRenderer::ClassicSpritePackRenderer() {
    chr_palettes_ = {
        make_chr_palette({0x0Fu, 0x20u, 0x11u, 0x36u}, true),
        make_chr_palette({0x0Fu, 0x20u, 0x16u, 0x36u}, true),
        make_chr_palette({0x0Fu, 0x28u, 0x1Au, 0x36u}, true),
        make_chr_palette({0x0Fu, 0x20u, 0x0Fu, 0x27u}, true),
    };
}

namespace {

std::string sanitize_reload_error_summary(std::string_view raw) {
    std::string out;
    out.reserve(std::min(raw.size(), classic_max_reload_error_bytes));
    for (const char ch : raw) {
        if (out.size() >= classic_max_reload_error_bytes) break;
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u == '\r' || u == '\n' || u == '\t') {
            if (!out.empty() && out.back() != ' ') out.push_back(' ');
        } else if (u >= 0x20u && u < 0x7Fu) {
            out.push_back(ch);
        } else {
            out.push_back('?');
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (out.empty()) out = "Reload failed";
    return out;
}

} // namespace

void ClassicSpritePackRenderer::refresh_manifest_cache_flags() noexcept {
    has_any_actor_overrides_ = false;
    auto has_actor_prefix = [](const auto& map) noexcept {
        for (const auto& kv : map) {
            if (kv.first.rfind("actor_", 0) == 0) return true;
        }
        return false;
    };
    if (has_actor_prefix(chr_sprites_)) {
        has_any_actor_overrides_ = true;
    } else if (manifest_) {
        has_any_actor_overrides_ = has_actor_prefix(manifest_->animations) ||
                                   has_actor_prefix(manifest_->sprites) ||
                                   has_actor_prefix(manifest_->chr_metasprites);
    }
    try {
        unresolved_clip_frame_count_ = validate_animation_clip_references().size();
        unresolved_character_asset_count_ = validate_character_assets_overlay().size();
    } catch (...) {
        unresolved_clip_frame_count_ = 0u;
        unresolved_character_asset_count_ = 0u;
    }
}

void ClassicSpritePackRenderer::clear_external_pack() noexcept {
    manifest_.reset();
    last_reload_error_.clear();
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::load_manifest_json(
    const std::string& json_text,
    const std::filesystem::path& asset_root) {
    ClassicSpritePackManifest parsed = parse_sprite_pack_manifest_json(json_text, asset_root);
    manifest_ = std::move(parsed);
    last_reload_error_.clear();
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::load_manifest_file(const std::filesystem::path& manifest_path) {
    const std::string json_text = read_regular_non_symlink_text(
        manifest_path, 8u * 1024u * 1024u, "Sprite manifest file");
    const std::filesystem::path asset_root = manifest_path.parent_path();

    ClassicSpritePackManifest parsed;
    if (manifest_path.filename() == "character_assets.json") {
        overlay_character_assets_into_manifest(
            parsed,
            json_text,
            home_team_id_,
            away_team_id_,
            [&](const std::string& rel_path) {
                return read_character_png_from_root(asset_root, rel_path);
            });
    } else {
        parsed = parse_sprite_pack_manifest_json(json_text, asset_root);
        if (const auto companion = resolve_companion_character_assets_path(manifest_path)) {
            const std::string companion_json = read_regular_non_symlink_text(
                *companion, 8u * 1024u * 1024u, "Companion character_assets.json");
            const std::filesystem::path comp_root = companion->parent_path();
            overlay_character_assets_into_manifest(
                parsed,
                companion_json,
                home_team_id_,
                away_team_id_,
                [&](const std::string& rel_path) {
                    return read_character_png_from_root(comp_root, rel_path);
                });
        }
    }
    manifest_ = std::move(parsed);
    last_reload_error_.clear();
    refresh_manifest_cache_flags();
}

bool ClassicSpritePackRenderer::try_reload_manifest_file_atomic(
    const std::filesystem::path& manifest_path,
    std::string* out_error) noexcept {
    if (manifest_path.empty()) {
        ++reload_fail_count_;
        last_reload_error_ = sanitize_reload_error_summary("Sprite manifest path is empty");
        if (out_error) *out_error = last_reload_error_;
        return false;
    }
    try {
        load_manifest_file(manifest_path);
        ++reload_ok_count_;
        last_reload_error_.clear();
        if (out_error) out_error->clear();
        return true;
    } catch (const std::exception& ex) {
        ++reload_fail_count_;
        last_reload_error_ = sanitize_reload_error_summary(ex.what());
        try {
            const auto char_path = manifest_path.filename() == "character_assets.json"
                ? std::optional<std::filesystem::path>(manifest_path)
                : resolve_companion_character_assets_path(manifest_path);
            if (char_path) {
                const std::string cjson = read_regular_non_symlink_text(
                    *char_path, 8u * 1024u * 1024u, "Character assets file");
                const auto cissues = validate_character_assets_overlay(cjson, char_path->parent_path());
                if (!cissues.empty()) {
                    unresolved_character_asset_count_ = cissues.size();
                }
            }
        } catch (...) {
            if (manifest_path.filename() == "character_assets.json") {
                unresolved_character_asset_count_ = std::max<std::size_t>(1u, unresolved_character_asset_count_);
            }
        }
        if (out_error) *out_error = last_reload_error_;
        return false;
    } catch (...) {
        ++reload_fail_count_;
        last_reload_error_ = sanitize_reload_error_summary("Unknown error reloading sprite manifest");
        if (out_error) *out_error = last_reload_error_;
        return false;
    }
}

void ClassicSpritePackRenderer::load_manifest_memory(
    const std::string& json_text,
    const ClassicVirtualFileMap& virtual_files) {
    ClassicSpritePackManifest parsed = parse_sprite_pack_manifest_memory(json_text, virtual_files);
    manifest_ = std::move(parsed);
    last_reload_error_.clear();
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::load_character_assets_overlay_json(
    const std::string& json_text,
    const std::filesystem::path& asset_root) {
    ClassicSpritePackManifest staged = manifest_ ? *manifest_ : ClassicSpritePackManifest{};
    overlay_character_assets_into_manifest(
        staged,
        json_text,
        home_team_id_,
        away_team_id_,
        [&](const std::string& rel_path) {
            return read_character_png_from_root(asset_root, rel_path);
        });
    manifest_ = std::move(staged);
    last_reload_error_.clear();
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::load_character_assets_overlay_memory(
    const std::string& json_text,
    const ClassicVirtualFileMap& virtual_files) {
    ClassicSpritePackManifest staged = manifest_ ? *manifest_ : ClassicSpritePackManifest{};
    overlay_character_assets_into_manifest(
        staged,
        json_text,
        home_team_id_,
        away_team_id_,
        [&](const std::string& rel_path) -> std::vector<std::uint8_t> {
            const auto it = virtual_files.find(rel_path);
            if (it == virtual_files.end()) {
                throw std::runtime_error("Missing virtual character PNG asset: " + rel_path);
            }
            return it->second;
        });
    manifest_ = std::move(staged);
    last_reload_error_.clear();
    refresh_manifest_cache_flags();
}

bool ClassicSpritePackRenderer::try_load_character_assets_file_atomic(
    const std::filesystem::path& character_assets_path,
    std::string* out_error) noexcept {
    if (character_assets_path.empty()) {
        ++reload_fail_count_;
        last_reload_error_ = sanitize_reload_error_summary("Character assets path is empty");
        if (out_error) *out_error = last_reload_error_;
        return false;
    }
    try {
        const std::string json_text = read_regular_non_symlink_text(
            character_assets_path, 8u * 1024u * 1024u, "Character assets file");
        load_character_assets_overlay_json(json_text, character_assets_path.parent_path());
        ++reload_ok_count_;
        last_reload_error_.clear();
        if (out_error) out_error->clear();
        return true;
    } catch (const std::exception& ex) {
        ++reload_fail_count_;
        last_reload_error_ = sanitize_reload_error_summary(ex.what());
        try {
            const std::string cjson = read_regular_non_symlink_text(
                character_assets_path, 8u * 1024u * 1024u, "Character assets file");
            const auto cissues = validate_character_assets_overlay(cjson, character_assets_path.parent_path());
            unresolved_character_asset_count_ = std::max<std::size_t>(1u, cissues.size());
        } catch (...) {
            unresolved_character_asset_count_ = 1u;
        }
        if (out_error) *out_error = last_reload_error_;
        return false;
    } catch (...) {
        ++reload_fail_count_;
        last_reload_error_ = sanitize_reload_error_summary("Unknown error loading character assets");
        unresolved_character_asset_count_ = std::max<std::size_t>(1u, unresolved_character_asset_count_);
        if (out_error) *out_error = last_reload_error_;
        return false;
    }
}

void ClassicSpritePackRenderer::set_manifest(ClassicSpritePackManifest manifest) {
    manifest_ = std::move(manifest);
    last_reload_error_.clear();
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::clear_chr_tiles() noexcept {
    chr_tiles_.clear();
    chr_sprites_.clear();
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::set_chr_tiles(std::vector<ChrTile> tiles) {
    chr_tiles_ = std::move(tiles);
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::load_chr_bytes(const std::uint8_t* bytes, std::size_t size) {
    chr_tiles_ = decode_chr_tiles(bytes, size);
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::load_ines_chr_rom(const std::uint8_t* rom_bytes, std::size_t rom_size) {
    const InesChrRom extracted = extract_ines_chr_rom(rom_bytes, rom_size);
    std::vector<ChrTile> decoded_tiles = decode_chr_tiles(extracted.chr_bytes.data(), extracted.chr_bytes.size());

    // Keep ROM replacement atomic: snapshot prior CHR state until catalog registration completes.
    auto prev_tiles = std::move(chr_tiles_);
    auto prev_sprites = std::move(chr_sprites_);
    const auto prev_palettes = chr_palettes_;
    try {
        chr_tiles_ = std::move(decoded_tiles);
        chr_sprites_.clear();
        register_default_ct2_chr_catalog(*this, false);
        refresh_manifest_cache_flags();
    } catch (...) {
        chr_tiles_ = std::move(prev_tiles);
        chr_sprites_ = std::move(prev_sprites);
        chr_palettes_ = prev_palettes;
        refresh_manifest_cache_flags();
        throw;
    }
}

void ClassicSpritePackRenderer::register_chr_sprite(std::string key, ClassicChrSprite sprite) {
    if (key.empty()) throw std::invalid_argument("CHR sprite key cannot be empty");
    chr_sprites_[std::move(key)] = std::move(sprite);
    refresh_manifest_cache_flags();
}

void ClassicSpritePackRenderer::set_chr_palettes(const std::array<ChrPalette, 4>& palettes) noexcept {
    chr_palettes_ = palettes;
}

void ClassicSpritePackRenderer::set_team_kits(
    std::uint8_t home_team_id,
    std::uint8_t away_team_id,
    bool away_uses_alternate_kit) {
    if (home_team_id >= classic_team_kit_count || away_team_id >= classic_team_kit_count) {
        throw std::out_of_range("Classic team_id must be in 0..33");
    }
    home_team_id_ = home_team_id;
    away_team_id_ = away_team_id;
    away_uses_alternate_kit_ = away_uses_alternate_kit;
}

void ClassicSpritePackRenderer::set_custom_team_kit(
    std::uint8_t team_id,
    bool away_kit,
    const ClassicTeamKit& kit) {
    if (team_id >= classic_team_kit_count) {
        throw std::out_of_range("Classic team_id must be in 0..33");
    }
    ClassicTeamKit stored = kit;
    stored.team_id = team_id;
    if (away_kit) custom_away_kits_[team_id] = stored;
    else custom_home_kits_[team_id] = stored;
}

void ClassicSpritePackRenderer::clear_custom_team_kits() noexcept {
    custom_home_kits_.fill(std::nullopt);
    custom_away_kits_.fill(std::nullopt);
}

ClassicTeamKit ClassicSpritePackRenderer::team_kit(std::uint8_t team_id, bool away_kit) const {
    if (team_id >= classic_team_kit_count) {
        throw std::out_of_range("Classic team_id must be in 0..33");
    }
    const auto& renderer_override = away_kit ? custom_away_kits_[team_id] : custom_home_kits_[team_id];
    if (renderer_override) return *renderer_override;
    if (manifest_) {
        const auto& manifest_override =
            away_kit ? manifest_->custom_away_kits[team_id] : manifest_->custom_home_kits[team_id];
        if (manifest_override) return *manifest_override;
    }
    return default_team_kit(team_id, away_kit);
}

void ClassicSpritePackRenderer::set_custom_actor_kit(std::uint8_t actor_id, const ClassicTeamKit& kit) {
    custom_actor_kits_[actor_id] = kit;
}

void ClassicSpritePackRenderer::clear_custom_actor_kits() noexcept {
    custom_actor_kits_.clear();
}

std::optional<ClassicTeamKit> ClassicSpritePackRenderer::actor_kit(std::uint8_t actor_id) const {
    const auto it_custom = custom_actor_kits_.find(actor_id);
    if (it_custom != custom_actor_kits_.end()) {
        return it_custom->second;
    }
    if (manifest_) {
        const auto it_manifest = manifest_->actor_kits.find(actor_id);
        if (it_manifest != manifest_->actor_kits.end()) {
            return it_manifest->second;
        }
    }
    return std::nullopt;
}

std::size_t ClassicSpritePackRenderer::sync_manifest_kits_to_custom_overrides() {
    clear_custom_team_kits();
    clear_custom_actor_kits();
    if (!manifest_) return 0u;
    std::size_t synced = 0u;
    for (std::uint8_t tid = 0u; tid < classic_team_kit_count; ++tid) {
        if (manifest_->custom_home_kits[tid]) {
            set_custom_team_kit(tid, false, *manifest_->custom_home_kits[tid]);
            ++synced;
        }
        if (manifest_->custom_away_kits[tid]) {
            set_custom_team_kit(tid, true, *manifest_->custom_away_kits[tid]);
            ++synced;
        }
    }
    for (const auto& kv : manifest_->actor_kits) {
        set_custom_actor_kit(kv.first, kv.second);
        ++synced;
    }
    return synced;
}

ClassicSpriteSourceKind ClassicSpritePackRenderer::resolve_sprite_source(std::string_view key) const noexcept {
    if (has_external_sprite(key)) return ClassicSpriteSourceKind::external_pack;
    if (has_chr_sprite(key)) return ClassicSpriteSourceKind::chr_rom;
    return ClassicSpriteSourceKind::procedural_fallback;
}

bool ClassicSpritePackRenderer::has_external_sprite(std::string_view key) const noexcept {
    if (!manifest_) return false;
    return manifest_->sprites.find(std::string(key)) != manifest_->sprites.end();
}

bool ClassicSpritePackRenderer::has_chr_sprite(std::string_view key) const noexcept {
    if (chr_tiles_.empty()) return false;
    const std::string k(key);
    if (chr_sprites_.find(k) != chr_sprites_.end()) return true;
    if (manifest_ && manifest_->chr_metasprites.find(k) != manifest_->chr_metasprites.end()) return true;
    return false;
}

bool ClassicSpritePackRenderer::has_animation_clip(std::string_view clip_name) const noexcept {
    return find_animation_clip(clip_name) != nullptr;
}

const ClassicSpriteAnimationClip* ClassicSpritePackRenderer::find_animation_clip(
    std::string_view clip_name) const noexcept {
    if (!manifest_ || clip_name.empty()) return nullptr;
    const auto it = manifest_->animations.find(std::string(clip_name));
    if (it == manifest_->animations.end() || it->second.frames.empty()) return nullptr;
    return &it->second;
}

std::string_view ClassicSpritePackRenderer::resolve_animation_frame(
    std::string_view clip_name,
    std::uint64_t elapsed_ms,
    std::string_view fallback_key) const noexcept {
    return resolve_sprite_animation_frame(
        manifest_ ? &*manifest_ : nullptr,
        clip_name,
        elapsed_ms,
        fallback_key);
}

bool ClassicSpritePackRenderer::has_actor_animation_override(
    std::uint8_t actor_id,
    std::string_view clip_name,
    std::string_view fallback_key) const {
    if (!has_any_actor_overrides_) return false;
    const std::string prefix = "actor_" + std::to_string(static_cast<unsigned>(actor_id)) + "_";
    if (!clip_name.empty()) {
        const std::string actor_clip = prefix + std::string(clip_name);
        if (has_animation_clip(actor_clip) || has_external_sprite(actor_clip) || has_chr_sprite(actor_clip)) {
            return true;
        }
    }
    if (!fallback_key.empty()) {
        const std::string actor_fallback = prefix + std::string(fallback_key);
        if (has_external_sprite(actor_fallback) || has_chr_sprite(actor_fallback)) {
            return true;
        }
    }
    return false;
}

namespace {

bool resolve_clip_or_static_key(
    const ClassicSpritePackRenderer& renderer,
    std::string_view key,
    std::uint64_t elapsed_ms,
    std::string& out_frame) {
    if (key.empty()) return false;
    if (renderer.has_animation_clip(key)) {
        out_frame = std::string(renderer.resolve_animation_frame(key, elapsed_ms, key));
        return true;
    }
    if (renderer.has_external_sprite(key) || renderer.has_chr_sprite(key)) {
        out_frame = std::string(key);
        return true;
    }
    return false;
}

} // namespace

std::string ClassicSpritePackRenderer::resolve_actor_animation_frame(
    std::uint8_t actor_id,
    std::string_view clip_name,
    std::uint64_t elapsed_ms,
    std::string_view fallback_key) const {
    std::string resolved;
    const std::string prefix = "actor_" + std::to_string(static_cast<unsigned>(actor_id)) + "_";
    if (!clip_name.empty()) {
        const std::string actor_clip = prefix + std::string(clip_name);
        if (resolve_clip_or_static_key(*this, actor_clip, elapsed_ms, resolved)) {
            return resolved;
        }
    }
    if (!fallback_key.empty()) {
        const std::string actor_fallback = prefix + std::string(fallback_key);
        if (has_external_sprite(actor_fallback) || has_chr_sprite(actor_fallback)) {
            return actor_fallback;
        }
    }
    if (!clip_name.empty() && has_animation_clip(clip_name)) {
        return std::string(resolve_animation_frame(clip_name, elapsed_ms, fallback_key));
    }
    return std::string(fallback_key);
}

std::string ClassicSpritePackRenderer::resolve_portrait_frame(
    std::uint8_t actor_id,
    std::string_view expression,
    std::uint64_t elapsed_ms) const {
    const std::string base_key = "portrait_actor_" + std::to_string(static_cast<unsigned>(actor_id));
    std::string resolved;
    if (!expression.empty()) {
        if (resolve_clip_or_static_key(*this, base_key + "_" + std::string(expression), elapsed_ms, resolved)) {
            return resolved;
        }
    }
    if (resolve_clip_or_static_key(*this, base_key, elapsed_ms, resolved)) {
        return resolved;
    }
    if (resolve_clip_or_static_key(*this, base_key + "_neutral", elapsed_ms, resolved)) {
        return resolved;
    }
    if (!expression.empty()) {
        if (resolve_clip_or_static_key(*this, "portrait_" + std::string(expression), elapsed_ms, resolved)) {
            return resolved;
        }
    }
    return base_key;
}

std::string ClassicSpritePackRenderer::resolve_action_card_frame(
    std::string_view action_key,
    std::uint64_t elapsed_ms) const {
    const bool has_card_prefix = action_key.rfind("action_card_", 0) == 0;
    const std::string_view short_key = has_card_prefix ? action_key.substr(12u) : action_key;
    const std::string card_key = has_card_prefix ? std::string(action_key) : ("action_card_" + std::string(action_key));
    const std::string action_prefixed = "action_" + std::string(short_key);
    std::string resolved;
    if (resolve_clip_or_static_key(*this, action_prefixed, elapsed_ms, resolved)) {
        return resolved;
    }
    if (resolve_clip_or_static_key(*this, card_key, elapsed_ms, resolved)) {
        return resolved;
    }
    return card_key;
}

std::size_t ClassicSpritePackRenderer::active_clip_count() const noexcept {
    if (!manifest_) return 0u;
    std::size_t count = 0u;
    for (const auto& kv : manifest_->animations) {
        if (!kv.second.frames.empty()) ++count;
    }
    return count;
}

std::vector<ClassicSpriteAnimationIssue> ClassicSpritePackRenderer::validate_animation_clip_references() const {
    std::vector<ClassicSpriteAnimationIssue> issues;
    if (!manifest_) return issues;
    std::vector<std::string> clip_names;
    clip_names.reserve(manifest_->animations.size());
    for (const auto& kv : manifest_->animations) {
        clip_names.push_back(kv.first);
    }
    std::sort(clip_names.begin(), clip_names.end());
    for (const std::string& clip_name : clip_names) {
        const auto& clip = manifest_->animations.at(clip_name);
        for (const std::string& frame_key : clip.frames) {
            if (has_external_sprite(frame_key) || has_chr_sprite(frame_key)) continue;
            if (build_procedural_sprite(frame_key).has_value()) continue;
            issues.push_back(ClassicSpriteAnimationIssue{clip_name, frame_key});
        }
    }
    return issues;
}

std::vector<ClassicCharacterAssetValidationIssue> ClassicSpritePackRenderer::validate_character_assets_overlay() const {
    std::vector<ClassicCharacterAssetValidationIssue> issues;
    if (!manifest_) return issues;
    std::vector<std::string> keys;
    keys.reserve(manifest_->animations.size());
    for (const auto& kv : manifest_->animations) {
        if (kv.first.rfind("actor_", 0) == 0 || kv.first.rfind("portrait_actor_", 0) == 0) {
            keys.push_back(kv.first);
        }
    }
    std::sort(keys.begin(), keys.end());
    for (const std::string& clip_key : keys) {
        std::uint64_t cid = 0u;
        if (clip_key.rfind("actor_", 0) == 0) {
            const std::string_view rest = std::string_view(clip_key).substr(6u);
            const std::size_t sep = rest.find('_');
            const std::string_view id_part = sep == std::string_view::npos ? rest : rest.substr(0u, sep);
            if (!try_parse_u64_decimal(id_part, cid) || cid > std::numeric_limits<std::uint32_t>::max()) {
                issues.push_back(ClassicCharacterAssetValidationIssue{cid, "character_id", clip_key, "Invalid or out-of-range actor ID in clip key"});
            }
            if (sep == std::string_view::npos || sep + 1u >= rest.size() ||
                !is_known_character_field_clip_key(rest.substr(sep + 1u), true)) {
                issues.push_back(ClassicCharacterAssetValidationIssue{cid, "field_clip", clip_key, "Invalid actor field clip suffix"});
            }
        } else {
            const std::string_view rest = std::string_view(clip_key).substr(15u); // after "portrait_actor_"
            const std::size_t sep = rest.find('_');
            const std::string_view id_part = sep == std::string_view::npos ? rest : rest.substr(0u, sep);
            if (!try_parse_u64_decimal(id_part, cid) || cid > std::numeric_limits<std::uint32_t>::max()) {
                issues.push_back(ClassicCharacterAssetValidationIssue{cid, "character_id", clip_key, "Invalid or out-of-range actor ID in portrait clip"});
            }
        }
        const auto& clip = manifest_->animations.at(clip_key);
        for (const std::string& frame_key : clip.frames) {
            const auto sp_it = manifest_->sprites.find(frame_key);
            if (sp_it != manifest_->sprites.end()) {
                const auto sh_it = manifest_->sheets.find(sp_it->second.sheet_id);
                if (sh_it == manifest_->sheets.end() || sh_it->second.empty()) {
                    issues.push_back(ClassicCharacterAssetValidationIssue{cid, "png_asset", frame_key, "Missing sheet surface for character sprite"});
                }
                continue;
            }
            if (has_chr_sprite(frame_key) || build_procedural_sprite(frame_key).has_value()) {
                continue;
            }
            issues.push_back(ClassicCharacterAssetValidationIssue{cid, "png_asset", frame_key, "Missing sprite frame for character clip"});
        }
    }
    return issues;
}

std::vector<ClassicCharacterAssetValidationIssue> ClassicSpritePackRenderer::validate_character_assets_overlay(
    const std::string& json_text,
    const std::filesystem::path& asset_root) const {
    return validate_character_assets_overlay_impl(
        json_text,
        [&](const std::string& rel_path) {
            return read_character_png_from_root(asset_root, rel_path);
        });
}

std::vector<ClassicCharacterAssetValidationIssue> ClassicSpritePackRenderer::validate_character_assets_overlay_memory(
    const std::string& json_text,
    const ClassicVirtualFileMap& virtual_files) const {
    return validate_character_assets_overlay_impl(
        json_text,
        [&](const std::string& rel_path) -> std::vector<std::uint8_t> {
            const auto it = virtual_files.find(rel_path);
            if (it == virtual_files.end()) {
                throw std::runtime_error("Missing virtual character PNG asset: " + rel_path);
            }
            return it->second;
        });
}

ClassicSpritePackReloadTelemetry ClassicSpritePackRenderer::reload_telemetry() const noexcept {
    return ClassicSpritePackReloadTelemetry{
        reload_ok_count_,
        reload_fail_count_,
        external_sprite_count(),
        active_clip_count(),
        unresolved_clip_frame_count_,
        last_reload_error_};
}

std::wstring classic_sprite_pack_reload_toast_label(
    bool ok,
    ClassicLanguage language,
    const ClassicSpritePackReloadTelemetry* telemetry) {
    std::wstring base;
    switch (language) {
    case ClassicLanguage::arabic:
        base = ok
            ? L"\u062A\u0645 \u062A\u062D\u0645\u064A\u0644 \u062D\u0632\u0645\u0629 \u0627\u0644\u0631\u0633\u0648\u0645"
            : L"\u0641\u0634\u0644 \u062A\u062D\u0645\u064A\u0644 \u062D\u0632\u0645\u0629 \u0627\u0644\u0631\u0633\u0648\u0645";
        break;
    case ClassicLanguage::japanese:
        base = ok
            ? L"\u30B0\u30E9\u30D5\u30A3\u30C3\u30AF\u30D1\u30C3\u30AF\u3092\u8AAD\u307F\u8FBC\u307F\u307E\u3057\u305F"
            : L"\u30B0\u30E9\u30D5\u30A3\u30C3\u30AF\u30D1\u30C3\u30AF\u306E\u8AAD\u8FBC\u306B\u5931\u6557\u3057\u307E\u3057\u305F";
        break;
    case ClassicLanguage::english:
    default:
        base = ok ? L"Sprites reloaded" : L"Sprite reload failed";
        break;
    }
    if (!telemetry) {
        return base;
    }
    const std::uint64_t count = ok ? telemetry->reload_ok_count : telemetry->reload_fail_count;
    const std::wstring stats =
        L"[" + std::to_wstring(telemetry->last_loaded_sprite_count) +
        L"S/" + std::to_wstring(telemetry->active_clip_count) +
        L"C #" + std::to_wstring(count) + L"]";
    if (language == ClassicLanguage::arabic) {
        return base + L" \u202A" + stats + L"\u202C";
    }
    return base + L" " + stats;
}

std::optional<std::string> ClassicSpritePackRenderer::pack_name() const {
    if (!manifest_ || manifest_->pack_name.empty()) return std::nullopt;
    return manifest_->pack_name;
}

std::size_t ClassicSpritePackRenderer::external_sprite_count() const noexcept {
    return manifest_ ? manifest_->sprites.size() : 0u;
}

std::size_t ClassicSpritePackRenderer::character_asset_profile_count() const noexcept {
    return manifest_ ? manifest_->character_asset_profile_count : 0u;
}

void ClassicSpritePackRenderer::blit_rgba_sprite(
    ClassicRgbaSurface& surface,
    const ClassicRgbaSurface& sprite,
    int src_x,
    int src_y,
    int src_w,
    int src_h,
    int dst_x,
    int dst_y,
    bool flip_x,
    bool flip_y,
    int scale,
    const std::vector<ClassicColorReplacement>* palette_swap,
    const std::vector<std::uint8_t>* bg_opaque_mask) const {
    if (surface.empty()) throw std::invalid_argument("Target surface cannot be empty");
    if (sprite.empty()) throw std::invalid_argument("Source sprite surface cannot be empty");
    const int s = validate_scale(scale);
    if (src_x < 0 || src_y < 0 || src_w <= 0 || src_h <= 0 ||
        src_x + src_w > sprite.width || src_y + src_h > sprite.height) {
        throw std::invalid_argument("Source sprite rectangle out of bounds");
    }
    if (bg_opaque_mask &&
        bg_opaque_mask->size() != static_cast<std::size_t>(surface.width) * static_cast<std::size_t>(surface.height)) {
        throw std::invalid_argument("Background opaque mask size does not match surface");
    }

    for (int ty = 0; ty < src_h; ++ty) {
        const int sy_src = src_y + (flip_y ? (src_h - 1 - ty) : ty);
        for (int tx = 0; tx < src_w; ++tx) {
            const int sx_src = src_x + (flip_x ? (src_w - 1 - tx) : tx);
            ClassicRgbaColor c = sprite.get_pixel(sx_src, sy_src);
            if (c.a == 0u) continue;
            if (palette_swap) {
                for (const auto& rule : *palette_swap) {
                    if (c.r == rule.source.r && c.g == rule.source.g && c.b == rule.source.b) {
                        c.r = rule.target.r;
                        c.g = rule.target.g;
                        c.b = rule.target.b;
                        if (rule.target.a != 255u) {
                            c.a = static_cast<std::uint8_t>((static_cast<unsigned>(c.a) * rule.target.a + 127u) / 255u);
                        }
                        break;
                    }
                }
            }
            if (c.a == 0u) continue;

            const int base_x = dst_x + tx * s;
            const int base_y = dst_y + ty * s;
            for (int oy = 0; oy < s; ++oy) {
                const int py = base_y + oy;
                if (py < 0 || py >= surface.height) continue;
                for (int ox = 0; ox < s; ++ox) {
                    const int px = base_x + ox;
                    if (px < 0 || px >= surface.width) continue;
                    if (bg_opaque_mask &&
                        (*bg_opaque_mask)[static_cast<std::size_t>(py) * static_cast<std::size_t>(surface.width) +
                                          static_cast<std::size_t>(px)] != 0u) {
                        continue;
                    }
                    surface.blend_pixel(px, py, c);
                }
            }
        }
    }
}

void ClassicSpritePackRenderer::blit_rgba_sprite(
    ClassicRgbaSurface& surface,
    const ClassicRgbaSurface& sprite,
    int dst_x,
    int dst_y,
    bool flip_x,
    bool flip_y,
    int scale,
    const std::vector<ClassicColorReplacement>* palette_swap,
    const std::vector<std::uint8_t>* bg_opaque_mask) const {
    blit_rgba_sprite(
        surface,
        sprite,
        0,
        0,
        sprite.width,
        sprite.height,
        dst_x,
        dst_y,
        flip_x,
        flip_y,
        scale,
        palette_swap,
        bg_opaque_mask);
}

void ClassicSpritePackRenderer::blit_chr_metasprite(
    ClassicRgbaSurface& surface,
    const std::vector<ClassicOamSlice>& slices,
    int origin_x,
    int origin_y,
    int sprite_width,
    bool flip_x,
    bool flip_y,
    int scale,
    const std::array<ChrPalette, 4>* override_palettes,
    const std::vector<std::uint8_t>* bg_opaque_mask) const {
    if (surface.empty()) throw std::invalid_argument("Target surface cannot be empty");
    const int s = validate_scale(scale);
    if (bg_opaque_mask &&
        bg_opaque_mask->size() != static_cast<std::size_t>(surface.width) * static_cast<std::size_t>(surface.height)) {
        throw std::invalid_argument("Background opaque mask size does not match surface");
    }
    // Atomic bounds check across all slices before writing any pixels.
    for (const auto& slice : slices) {
        if (slice.palette_index >= 4u) {
            throw std::invalid_argument("OAM slice palette index out of range 0..3");
        }
        if (slice.tile_index >= chr_tiles_.size()) {
            throw std::invalid_argument("OAM slice tile index out of range");
        }
        if (slice.tall_8x16 && (slice.tile_index + 1u) >= chr_tiles_.size()) {
            throw std::invalid_argument("8x16 OAM slice second tile index out of range");
        }
    }
    if (slices.empty()) return;

    int min_y = slices.front().offset_y;
    int max_y = slices.front().offset_y + (slices.front().tall_8x16 ? 16 : 8);
    for (const auto& slice : slices) {
        min_y = std::min(min_y, slice.offset_y);
        max_y = std::max(max_y, slice.offset_y + (slice.tall_8x16 ? 16 : 8));
    }

    const auto& palettes = override_palettes ? *override_palettes : chr_palettes_;

    const auto blit_single_8x8 = [&](
                                     const ChrTile& tile,
                                     const ChrPalette& pal,
                                     int dx,
                                     int dy,
                                     bool fx,
                                     bool fy,
                                     bool behind_bg) {
        for (int ty = 0; ty < 8; ++ty) {
            const std::size_t src_y = static_cast<std::size_t>(fy ? (7 - ty) : ty);
            for (int tx = 0; tx < 8; ++tx) {
                const std::size_t src_x = static_cast<std::size_t>(fx ? (7 - tx) : tx);
                const std::uint8_t idx = tile.at(src_x, src_y);
                if (idx == 0u) continue;
                const ClassicRgbaColor color = ClassicRgbaColor::from_argb32_u32(pal[idx]);
                if (color.a == 0u) continue;
                const int base_x = dx + tx * s;
                const int base_y = dy + ty * s;
                for (int oy = 0; oy < s; ++oy) {
                    const int py = base_y + oy;
                    if (py < 0 || py >= surface.height) continue;
                    for (int ox = 0; ox < s; ++ox) {
                        const int px = base_x + ox;
                        if (px < 0 || px >= surface.width) continue;
                        if (behind_bg && bg_opaque_mask &&
                            (*bg_opaque_mask)[static_cast<std::size_t>(py) * static_cast<std::size_t>(surface.width) +
                                              static_cast<std::size_t>(px)] != 0u) {
                            continue;
                        }
                        surface.blend_pixel(px, py, color);
                    }
                }
            }
        }
    };

    for (const auto& slice : slices) {
        const int slice_h = slice.tall_8x16 ? 16 : 8;
        const int rel_x = flip_x
                              ? (sprite_width > 0 ? (sprite_width - slice.offset_x - 8) : (-slice.offset_x - 8))
                              : slice.offset_x;
        const int rel_y = flip_y ? ((min_y + max_y) - slice.offset_y - slice_h) : slice.offset_y;
        const int dx = origin_x + rel_x * s;
        const int dy = origin_y + rel_y * s;
        const bool eff_fx = flip_x ? !slice.flip_x : slice.flip_x;
        const bool eff_fy = flip_y ? !slice.flip_y : slice.flip_y;
        const ChrPalette& pal = palettes[slice.palette_index];

        if (!slice.tall_8x16) {
            blit_single_8x8(chr_tiles_[slice.tile_index], pal, dx, dy, eff_fx, eff_fy, slice.behind_background);
        } else {
            // Authentic NES 8x16 vertical flip: top and bottom 8x8 tiles swap places when vertically flipped.
            const std::size_t top_tile = eff_fy ? (slice.tile_index + 1u) : slice.tile_index;
            const std::size_t bot_tile = eff_fy ? slice.tile_index : (slice.tile_index + 1u);
            blit_single_8x8(chr_tiles_[top_tile], pal, dx, dy, eff_fx, eff_fy, slice.behind_background);
            blit_single_8x8(chr_tiles_[bot_tile], pal, dx, dy + 8 * s, eff_fx, eff_fy, slice.behind_background);
        }
    }
}

void ClassicSpritePackRenderer::draw_sprite(
    ClassicRgbaSurface& surface,
    std::string_view key,
    int anchor_screen_x,
    int anchor_screen_y,
    bool flip_x,
    bool flip_y,
    int scale,
    std::uint8_t team_id,
    bool away_kit,
    bool is_keeper,
    const std::vector<std::uint8_t>* bg_opaque_mask) const {
    draw_sprite_with_kit(
        surface,
        key,
        anchor_screen_x,
        anchor_screen_y,
        flip_x,
        flip_y,
        scale,
        team_kit(team_id, away_kit),
        is_keeper,
        bg_opaque_mask);
}

void ClassicSpritePackRenderer::draw_sprite_with_kit(
    ClassicRgbaSurface& surface,
    std::string_view key,
    int anchor_screen_x,
    int anchor_screen_y,
    bool flip_x,
    bool flip_y,
    int scale,
    const ClassicTeamKit& kit,
    bool is_keeper,
    const std::vector<std::uint8_t>* bg_opaque_mask) const {
    const int s = validate_scale(scale);
    const std::string key_str(key);

    // Priority 1: External Replaceable Sprite Pack
    if (manifest_) {
        const auto it = manifest_->sprites.find(key_str);
        if (it != manifest_->sprites.end()) {
            const ClassicAtlasSpriteDef& def = it->second;
            const ClassicRgbaSurface& sheet = manifest_->sheets.at(def.sheet_id);
            const bool eff_fx = flip_x != def.flip_x;
            const bool eff_fy = flip_y != def.flip_y;
            const int ax = eff_fx ? (def.w - def.anchor_x) : def.anchor_x;
            const int ay = eff_fy ? (def.h - def.anchor_y) : def.anchor_y;
            std::vector<ClassicColorReplacement> swap;
            const std::vector<ClassicColorReplacement>* swap_ptr = nullptr;
            if (def.palette_swap) {
                swap = build_kit_swap_table(manifest_->kit_keys, kit, is_keeper);
                swap_ptr = &swap;
            }
            blit_rgba_sprite(
                surface,
                sheet,
                def.x,
                def.y,
                def.w,
                def.h,
                anchor_screen_x - ax * s,
                anchor_screen_y - ay * s,
                eff_fx,
                eff_fy,
                s,
                swap_ptr,
                bg_opaque_mask);
            return;
        }
    }

    // Priority 2: Decoded 2bpp NES CHR Metasprite
    if (!chr_tiles_.empty()) {
        const ClassicChrSprite* chr_def = nullptr;
        const auto it_local = chr_sprites_.find(key_str);
        if (it_local != chr_sprites_.end()) {
            chr_def = &it_local->second;
        } else if (manifest_) {
            const auto it_manifest = manifest_->chr_metasprites.find(key_str);
            if (it_manifest != manifest_->chr_metasprites.end()) {
                chr_def = &it_manifest->second;
            }
        }
        if (chr_def) {
            std::array<ChrPalette, 4> pals = chr_palettes_;
            pals[0] = make_chr_palette(is_keeper ? kit.nes_keeper_palette : kit.nes_field_palette, true);
            const int ax = flip_x ? (chr_def->width - chr_def->anchor_x) : chr_def->anchor_x;
            const int ay = flip_y ? (chr_def->height - chr_def->anchor_y) : chr_def->anchor_y;
            blit_chr_metasprite(
                surface,
                chr_def->slices,
                anchor_screen_x - ax * s,
                anchor_screen_y - ay * s,
                chr_def->width,
                flip_x,
                flip_y,
                s,
                &pals,
                bg_opaque_mask);
            return;
        }
    }

    // Priority 3: Procedural Pixel-Art Fallback
    if (const auto proc = build_procedural_sprite(key)) {
        const ClassicKitColorKeys default_keys{};
        const auto swap = build_kit_swap_table(default_keys, kit, is_keeper);
        const int ax = flip_x ? (proc->surface.width - proc->anchor_x) : proc->anchor_x;
        const int ay = flip_y ? (proc->surface.height - proc->anchor_y) : proc->anchor_y;
        blit_rgba_sprite(
            surface,
            proc->surface,
            anchor_screen_x - ax * s,
            anchor_screen_y - ay * s,
            flip_x,
            flip_y,
            s,
            &swap,
            bg_opaque_mask);
    }
}

ClassicRgbaSurface ClassicSpritePackRenderer::create_surface_for_viewport(
    const ClassicViewportSpec& spec,
    ClassicPixelFormat format) const {
    const ClassicPitchViewport vp = ClassicPitchViewport::create(spec);
    return ClassicRgbaSurface::create(vp.canvas_width, vp.canvas_height, format);
}

void ClassicSpritePackRenderer::render_pitch(
    ClassicRgbaSurface& surface,
    const ClassicPitchViewport& vp,
    std::vector<std::uint8_t>* out_bg_opaque_mask) const {
    if (surface.empty()) throw std::invalid_argument("Target pitch surface cannot be empty");
    const int s = vp.render_scale;
    const ClassicRgbaColor backdrop{0x12, 0x22, 0x2D, 0xFF};
    const ClassicRgbaColor chalk{0xF5, 0xF7, 0xEB, 0xFF};
    surface.clear(backdrop);

    if (out_bg_opaque_mask) {
        out_bg_opaque_mask->assign(
            static_cast<std::size_t>(surface.width) * static_cast<std::size_t>(surface.height),
            0u);
    }

    // Stadium crowd strip along top edge above pitch
    const int tile_span = 16 * s;
    for (int tx = 0; tx < vp.canvas_width; tx += tile_span) {
        draw_sprite(surface, "pitch_tile_crowd", tx, vp.pitch_y - tile_span, false, false, s);
    }

    // Striped grass turf across full world pitch bounds
    const int world_px0 = static_cast<int>(std::llround(vp.world_origin_x));
    const int world_py0 = static_cast<int>(std::llround(vp.world_origin_y));
    const int world_pw = static_cast<int>(std::llround(160.0 * vp.pixels_per_world_unit));
    const int world_ph = static_cast<int>(std::llround(96.0 * vp.pixels_per_world_unit));
    const int stripe_w = std::max(1, world_pw / 10);

    for (int stripe = 0; stripe < 10; ++stripe) {
        const int sx0 = world_px0 + stripe * stripe_w;
        const int sx1 = (stripe == 9) ? (world_px0 + world_pw) : (sx0 + stripe_w);
        const std::string_view tile_key = (stripe & 1) ? "pitch_tile_grass_dark" : "pitch_tile_grass_light";
        for (int ty = world_py0; ty < world_py0 + world_ph; ty += tile_span) {
            for (int tx = sx0; tx < sx1; tx += tile_span) {
                if (tx + tile_span <= 0 || tx >= surface.width) continue;
                draw_sprite(surface, tile_key, tx, ty, false, false, s);
            }
        }
    }

    // Pitch chalk markings
    const int line_t = std::max(1, s);
    surface.stroke_rect(world_px0, world_py0, world_pw, world_ph, chalk, line_t);
    surface.fill_rect(world_px0 + world_pw / 2 - line_t / 2, world_py0, line_t, world_ph, chalk, false);

    // Center circle & spot
    const int mid_x = world_px0 + world_pw / 2;
    const int mid_y = world_py0 + world_ph / 2;
    draw_circle_outline(surface, mid_x, mid_y, std::max(8, world_ph / 5), chalk, line_t);
    surface.fill_rect(mid_x - s, mid_y - s, 2 * s, 2 * s, chalk, false);

    // Penalty boxes & penalty spots
    const int box_w = std::max(12, world_pw / 7);
    const int box_h = std::max(24, (world_ph * 44) / 96);
    const int box_y = world_py0 + (world_ph - box_h) / 2;
    surface.stroke_rect(world_px0, box_y, box_w, box_h, chalk, line_t);
    surface.stroke_rect(world_px0 + world_pw - box_w, box_y, box_w, box_h, chalk, line_t);

    const int goal_area_w = std::max(6, box_w / 2);
    const int goal_area_h = std::max(14, box_h / 2);
    const int goal_area_y = world_py0 + (world_ph - goal_area_h) / 2;
    surface.stroke_rect(world_px0, goal_area_y, goal_area_w, goal_area_h, chalk, line_t);
    surface.stroke_rect(world_px0 + world_pw - goal_area_w, goal_area_y, goal_area_w, goal_area_h, chalk, line_t);

    // Left and right goal frames + cross-hatched goal nets
    const int net_depth = std::max(6, 7 * s);
    const int net_h = std::max(16, (world_ph * 30) / 96);
    const int net_y = world_py0 + (world_ph - net_h) / 2;
    const auto draw_goal = [&](int gx, bool right_side) {
        for (int ny = net_y; ny < net_y + net_h; ny += tile_span) {
            draw_sprite(surface, "pitch_tile_goal_net", right_side ? gx : (gx - net_depth), ny, right_side, false, s);
        }
        surface.stroke_rect(right_side ? gx : (gx - net_depth), net_y, net_depth, net_h, chalk, line_t);
        surface.fill_rect(gx - s / 2, net_y - s, std::max(2, 2 * s), net_h + 2 * s, {0xEC, 0xEE, 0xEC, 0xFF}, false);
        if (out_bg_opaque_mask) {
            const int x0 = std::max(0, right_side ? gx : (gx - net_depth));
            const int x1 = std::min(surface.width, right_side ? (gx + net_depth) : gx);
            const int y0 = std::max(0, net_y);
            const int y1 = std::min(surface.height, net_y + net_h);
            for (int py = y0; py < y1; ++py) {
                for (int px = x0; px < x1; ++px) {
                    (*out_bg_opaque_mask)[static_cast<std::size_t>(py) * static_cast<std::size_t>(surface.width) +
                                          static_cast<std::size_t>(px)] = 1u;
                }
            }
        }
    };
    draw_goal(world_px0, false);
    draw_goal(world_px0 + world_pw, true);
}

void ClassicSpritePackRenderer::render_radar_minimap(
    ClassicRgbaSurface& surface,
    const MatchRuntimeState& state,
    const ClassicViewportSpec& spec,
    int x,
    int y,
    int width,
    int height) const {
    if (surface.empty() || width < 16 || height < 10) return;
    const int s = validate_scale(spec.render_scale);
    const ClassicTeamKit home_kit = team_kit(home_team_id_, false);
    const ClassicTeamKit away_kit = team_kit(away_team_id_, away_uses_alternate_kit_);

    surface.fill_rect(x, y, width, height, {0x0E, 0x26, 0x1E, 0xDD}, true);
    surface.stroke_rect(x, y, width, height, {0xF5, 0xF7, 0xEB, 0xFF}, std::max(1, s));
    surface.fill_rect(x + width / 2, y + 1, std::max(1, s), height - 2, {0x98, 0xBE, 0xA8, 0xB0}, true);

    const auto& field = state.session.current.field;
    for (std::uint8_t id = 1; id <= 21; ++id) {
        if (id == 11) continue;
        const auto& p = field.motion[field_motion_index(id)];
        const int wx = static_cast<int>(p.x >> 8u);
        const int wy = static_cast<int>(p.y >> 8u);
        if (wx < classic_pitch_min_x || wx > classic_pitch_max_x + 1 ||
            wy < classic_pitch_min_y || wy > classic_pitch_max_y + 1) {
            continue;
        }
        const int rx = x + 2 + ((wx - classic_pitch_min_x) * (width - 4)) / 160;
        const int ry = y + 2 + ((wy - classic_pitch_min_y) * (height - 4)) / 96;
        const ClassicRgbaColor blip = (id < 11) ? home_kit.jersey_primary : away_kit.jersey_primary;
        const int dot = std::max(2, 2 * s);
        surface.fill_rect(rx - dot / 2, ry - dot / 2, dot, dot, blip, false);
        if (id == field.ball_owner) {
            surface.stroke_rect(rx - dot, ry - dot, dot * 2, dot * 2, {0xFA, 0xCE, 0x5F, 0xFF}, 1);
        }
    }

    const MatchBallView ball = match_ball_view(state);
    if (ball.x >= classic_pitch_min_x && ball.x <= classic_pitch_max_x + 1 &&
        ball.y >= classic_pitch_min_y && ball.y <= classic_pitch_max_y + 1) {
        const int bx = x + 2 + ((static_cast<int>(ball.x) - classic_pitch_min_x) * (width - 4)) / 160;
        const int by = y + 2 + ((static_cast<int>(ball.y) - classic_pitch_min_y) * (height - 4)) / 96;
        const int bdot = std::max(2, 2 * s);
        surface.fill_rect(bx - bdot / 2, by - bdot / 2, bdot, bdot, {0xFA, 0xCE, 0x5F, 0xFF}, false);
    }
}

void ClassicSpritePackRenderer::render_hud_overlay(
    ClassicRgbaSurface& surface,
    const MatchRuntimeState& state,
    const ClassicViewportSpec& spec) const {
    if (surface.empty()) return;
    const int s = validate_scale(spec.render_scale);
    const int bar_h = 22 * s;
    const ClassicTeamKit home_kit = team_kit(home_team_id_, false);
    const ClassicTeamKit away_kit = team_kit(away_team_id_, away_uses_alternate_kit_);
    const ClassicRgbaColor ink{0x11, 0x24, 0x30, 0xFF};
    const ClassicRgbaColor paper{0xF5, 0xF7, 0xEB, 0xFF};
    const ClassicRgbaColor gold{0xFA, 0xCE, 0x5F, 0xFF};

    surface.fill_rect(0, 0, surface.width, bar_h, ink, false);
    surface.fill_rect(0, bar_h - s, surface.width, s, gold, false);

    // Home / Away kit color badges (mirrored cleanly when Arabic RTL HUD is active)
    const int badge_w = 18 * s;
    const int badge_h = 12 * s;
    const int badge_y = 4 * s;
    const int left_badge_x = 8 * s;
    const int right_badge_x = surface.width - 8 * s - badge_w;
    const ClassicRgbaColor left_c = spec.rtl_hud ? away_kit.jersey_primary : home_kit.jersey_primary;
    const ClassicRgbaColor right_c = spec.rtl_hud ? home_kit.jersey_primary : away_kit.jersey_primary;
    surface.fill_rect(left_badge_x, badge_y, badge_w, badge_h, left_c, false);
    surface.stroke_rect(left_badge_x, badge_y, badge_w, badge_h, paper, s);
    surface.fill_rect(right_badge_x, badge_y, badge_w, badge_h, right_c, false);
    surface.stroke_rect(right_badge_x, badge_y, badge_w, badge_h, paper, s);

    // Score readout in center plaque
    const unsigned home_g = state.session.score ? state.session.score->left_goals : 0u;
    const unsigned away_g = state.session.score ? state.session.score->right_goals : 0u;
    const unsigned left_g = spec.rtl_hud ? away_g : home_g;
    const unsigned right_g = spec.rtl_hud ? home_g : away_g;
    const std::string score_str = std::to_string(left_g) + ":" + std::to_string(right_g);
    const int score_w = static_cast<int>(score_str.size()) * 6 * s;
    draw_hud_text(surface, score_str, (surface.width - score_w) / 2, 7 * s, s, paper);

    // Clock readout opposite the primary side
    const std::string clk = std::to_string(state.session.current.clock.remaining);
    const int clk_w = static_cast<int>(clk.size()) * 6 * s;
    const int clk_x = spec.rtl_hud ? (left_badge_x + badge_w + 10 * s) : (right_badge_x - 10 * s - clk_w);
    draw_hud_text(surface, clk, clk_x, 7 * s, s, gold);
}

void ClassicSpritePackRenderer::draw_portrait(
    ClassicRgbaSurface& surface,
    std::uint8_t actor_id,
    int dst_x,
    int dst_y,
    int scale,
    std::uint8_t team_id,
    bool away_kit,
    bool flip_x,
    std::string_view expression,
    std::uint64_t elapsed_ms) const {
    const std::string key = resolve_portrait_frame(actor_id, expression, elapsed_ms);
    draw_sprite(surface, key, dst_x, dst_y, flip_x, false, scale, team_id, away_kit, false, nullptr);
}

void ClassicSpritePackRenderer::draw_action_card(
    ClassicRgbaSurface& surface,
    std::string_view action_key,
    int dst_x,
    int dst_y,
    int scale,
    bool flip_x,
    std::uint64_t elapsed_ms) const {
    const std::string full_key = resolve_action_card_frame(action_key, elapsed_ms);
    draw_sprite(surface, full_key, dst_x, dst_y, flip_x, false, scale, home_team_id_, false, false, nullptr);
}

void ClassicSpritePackRenderer::render_match_frame(
    ClassicRgbaSurface& surface,
    const MatchRuntimeState& state,
    const ClassicViewportSpec& spec,
    std::uint8_t anim_tick,
    std::optional<std::uint16_t> focus_x_override) const {
    if (surface.empty()) throw std::invalid_argument("Target surface cannot be empty");
    const int s = validate_scale(spec.render_scale);
    const MatchBallView ball = match_ball_view(state);
    const std::uint16_t focus_x_8_8 = focus_x_override.has_value()
        ? *focus_x_override
        : ((ball.x >= classic_pitch_min_x && ball.x <= classic_pitch_max_x + 1)
               ? static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x) << 8u)
               : static_cast<std::uint16_t>(128u << 8u));
    const ClassicPitchViewport vp = ClassicPitchViewport::create(spec, focus_x_8_8);
    if (surface.width != vp.canvas_width || surface.height != vp.canvas_height) {
        throw std::invalid_argument("Surface dimensions do not match requested ClassicViewportSpec");
    }

    std::vector<std::uint8_t> bg_opaque_mask;
    render_pitch(surface, vp, &bg_opaque_mask);

    const auto& field = state.session.current.field;
    const auto controlled = open_play_player(state);

    struct RenderEntity {
        std::uint8_t id = 0;
        int sx = 0;
        int sy = 0;
        bool is_keeper = false;
        bool away = false;
        bool flip_x = false;
    };
    std::vector<RenderEntity> entities;
    entities.reserve(22);

    // Goalkeepers (0 = home left goal, 11 = away right goal)
    const std::uint8_t home_ky = state.home_keeper_y.value_or(128u);
    const ClassicScreenPoint home_gk = vp.project_byte(classic_pitch_min_x, home_ky);
    if (home_gk.visible) {
        entities.push_back({0u, home_gk.x, home_gk.y, true, false, false});
    }
    const ClassicScreenPoint away_gk = vp.project_byte(classic_pitch_max_x, 128u);
    if (away_gk.visible) {
        entities.push_back({11u, away_gk.x, away_gk.y, true, true, true});
    }

    // Outfielders (1..10 home, 12..21 away)
    for (std::uint8_t id = 1; id <= 21; ++id) {
        if (id == 11) continue;
        const auto& p = field.motion[field_motion_index(id)];
        const std::uint8_t wx = static_cast<std::uint8_t>(p.x >> 8u);
        const std::uint8_t wy = static_cast<std::uint8_t>(p.y >> 8u);
        if (wx < classic_pitch_min_x || wx > classic_pitch_max_x + 1 ||
            wy < classic_pitch_min_y || wy > classic_pitch_max_y + 1) {
            continue;
        }
        const ClassicScreenPoint sp = vp.project_8_8(p.x, p.y);
        if (!sp.visible) continue;
        const bool is_away = id >= 12u;
        bool face_left = is_away ? (ball.x <= wx) : (ball.x < wx);
        if (p.target_cell > 0u && p.target_cell < 240u) {
            const int target_x = static_cast<int>((p.target_cell / 12u) * 8u + 52u);
            if (target_x < static_cast<int>(wx)) face_left = true;
            else if (target_x > static_cast<int>(wx)) face_left = false;
            else if (id == field.ball_owner) face_left = is_away;
        } else if (id == field.ball_owner) {
            face_left = is_away;
        }
        entities.push_back({id, sp.x, sp.y, false, is_away, face_left});
    }

    std::stable_sort(entities.begin(), entities.end(), [](const RenderEntity& a, const RenderEntity& b) {
        if (a.sy != b.sy) return a.sy < b.sy;
        return a.id < b.id;
    });

    static constexpr std::array<std::string_view, 4> kRunKeys{
        "player_run_0", "player_run_1", "player_run_2", "player_run_3"};
    static constexpr std::array<std::string_view, 4> kBallSpinKeys{
        "ball_spin_0", "ball_spin_1", "ball_spin_2", "ball_spin_3"};
    const std::string_view run_key = kRunKeys[anim_tick & 3u];
    const std::uint64_t elapsed_ms =
        (static_cast<std::uint64_t>(anim_tick) + static_cast<std::uint64_t>(field.elapsed)) * 16u;
    const bool shot_phase = state.session.phase == FieldSessionPhase::route1_shot_presentation_pending ||
                            state.session.phase == FieldSessionPhase::keeper_presentation_pending ||
                            state.session.phase == FieldSessionPhase::shot_flight_pending ||
                            state.session.phase == FieldSessionPhase::shot_keeper_entry;
    const bool tackle_phase = state.session.phase == FieldSessionPhase::field_contact_prepared ||
                              state.session.phase == FieldSessionPhase::field_contact_compared ||
                              state.session.phase == FieldSessionPhase::restart_contact_prepared;
    const bool goal_phase = state.session.phase == FieldSessionPhase::goal_celebration_pending ||
                            state.session.phase == FieldSessionPhase::goal_kickoff_pending ||
                            state.session.phase == FieldSessionPhase::area_action4_keeper_result0_goal ||
                            state.session.phase == FieldSessionPhase::ordinary_return_goal_area_goal_scored ||
                            state.session.phase == FieldSessionPhase::player3_area_goal_scored;

    for (const auto& ent : entities) {
        std::string_view clip_name = "run";
        std::string_view fallback_key = run_key;
        if (ent.is_keeper) {
            clip_name = shot_phase ? "keeper_dive" : "keeper_idle";
            fallback_key = clip_name;
        } else if (goal_phase && ((field.side == 0u) == !ent.away)) {
            clip_name = "celebrate";
            fallback_key = run_key;
        } else if (shot_phase && ent.id == field.ball_owner) {
            clip_name = "kick";
            fallback_key = "player_shot";
        } else if (tackle_phase && ent.id != field.ball_owner) {
            clip_name = "tackle";
            fallback_key = "player_tackle";
        } else if (ent.id == field.ball_owner) {
            clip_name = "dribble";
            fallback_key = run_key;
        }
        const std::uint8_t ptype = field.roster[ent.id].type;
        const std::uint8_t resolved_actor =
            (has_any_actor_overrides_ && ptype != 0u && has_actor_animation_override(ptype, clip_name, fallback_key))
                ? ptype
                : (has_any_actor_overrides_ && shot_phase && ent.id == field.ball_owner && ptype != 0u &&
                   has_actor_animation_override(ptype, "shoot", fallback_key))
                    ? ptype
                    : ent.id;
        if (shot_phase && ent.id == field.ball_owner && has_any_actor_overrides_ &&
            !has_actor_animation_override(resolved_actor, "kick", fallback_key) &&
            has_actor_animation_override(resolved_actor, "shoot", fallback_key)) {
            clip_name = "shoot";
        }
        const ClassicSpriteAnimationClip* active_clip = nullptr;
        std::string_view fast_sprite_key = fallback_key;
        std::string actor_sprite_key_buf;
        if (has_any_actor_overrides_) {
            active_clip = find_animation_clip(
                "actor_" + std::to_string(static_cast<unsigned>(resolved_actor)) + "_" + std::string(clip_name));
            if (!active_clip) {
                active_clip = find_animation_clip(clip_name);
            }
            actor_sprite_key_buf = resolve_actor_animation_frame(resolved_actor, clip_name, elapsed_ms, fallback_key);
            fast_sprite_key = actor_sprite_key_buf;
        } else if (manifest_) {
            active_clip = find_animation_clip(clip_name);
            fast_sprite_key = active_clip
                ? resolve_sprite_animation_frame(&*manifest_, clip_name, elapsed_ms, fallback_key)
                : fallback_key;
        }
        const int shadow_rx = (active_clip && active_clip->shadow_radius_x > 0) ? (active_clip->shadow_radius_x * s) : (6 * s);
        const int shadow_ry = (active_clip && active_clip->shadow_radius_y > 0) ? (active_clip->shadow_radius_y * s) : (2 * s);
        const int ground_off_y = active_clip ? (active_clip->ground_offset_y * s) : 0;

        if (spec.show_shadows) {
            draw_shadow_ellipse(surface, ent.sx, ent.sy + s, shadow_rx, shadow_ry, {0x0A, 0x1A, 0x14, 0x6E});
        }
        if (ent.id == field.ball_owner) {
            draw_circle_outline(surface, ent.sx, ent.sy + s, 7 * s, {0xFA, 0xCE, 0x5F, 0xD0}, std::max(1, s));
        }
        if (controlled && *controlled == ent.id) {
            surface.stroke_rect(ent.sx - 9 * s, ent.sy - 20 * s + ground_off_y, 18 * s, 24 * s, {0xF5, 0xF7, 0xEB, 0xFF}, std::max(1, s));
        }

        const std::uint8_t tid = ent.away ? away_team_id_ : home_team_id_;
        const bool away_alt = ent.away && away_uses_alternate_kit_;
        std::optional<ClassicTeamKit> actor_override;
        if (ptype != 0u) actor_override = actor_kit(ptype);
        if (!actor_override) actor_override = actor_kit(ent.id);
        const ClassicTeamKit active_kit = actor_override ? *actor_override : team_kit(tid, away_alt);
        draw_sprite_with_kit(
            surface,
            fast_sprite_key,
            ent.sx,
            ent.sy + ground_off_y,
            ent.flip_x,
            false,
            s,
            active_kit,
            ent.is_keeper,
            nullptr);
    }

    // Pass target cursor reticle (if aiming)
    if (state.session.human_pass_cursor &&
        (state.session.phase == FieldSessionPhase::ordinary_human_pass_target ||
         (state.session.phase == FieldSessionPhase::ordinary_pass_defender_compared &&
          state.session.area_sequence_result == 4))) {
        const auto cell = *state.session.human_pass_cursor;
        const ClassicScreenPoint cp = vp.project_byte(
            static_cast<std::uint8_t>((cell / 12u) * 8u + 52u),
            static_cast<std::uint8_t>((cell % 12u) * 8u + 84u));
        if (cp.visible) {
            surface.stroke_rect(cp.x - 6 * s, cp.y - 6 * s, 12 * s, 12 * s, {0xFA, 0xCE, 0x5F, 0xFF}, std::max(1, s));
        }
    }

    // Ball shadow + spinning ball sprite
    const ClassicScreenPoint bp = vp.project_byte(ball.x, ball.y);
    if (bp.visible) {
        if (spec.show_shadows) {
            draw_shadow_ellipse(
                surface,
                bp.x,
                bp.y + (ball.in_flight ? 4 * s : 2 * s),
                4 * s,
                2 * s,
                {0x0A, 0x1A, 0x14, 0x7A});
        }
        const std::string_view ball_fallback = kBallSpinKeys[anim_tick & 3u];
        const std::string_view ball_key = resolve_animation_frame("ball_spin", elapsed_ms, ball_fallback);
        draw_sprite(surface, ball_key, bp.x, bp.y - (ball.in_flight ? 2 * s : 0), false, false, s);
    }

    render_hud_overlay(surface, state, spec);

    if (spec.show_radar) {
        const int rw = 64 * s;
        const int rh = 20 * s;
        const int rx = spec.rtl_hud ? (8 * s) : (surface.width - rw - 8 * s);
        const int ry = surface.height - rh - 3 * s;
        render_radar_minimap(surface, state, spec, rx, ry, rw, rh);
    }
}

namespace {

std::uint64_t fnv1a_64_bytes(const std::vector<std::uint8_t>& bytes) noexcept {
    std::uint64_t h = 14695981039346656037ull;
    for (const std::uint8_t b : bytes) {
        h ^= static_cast<std::uint64_t>(b);
        h *= 1099511628211ull;
    }
    return h;
}

} // namespace

void prepare_and_render_classic_sprite_surface(
    const ClassicSpritePackRenderer& renderer,
    ClassicRgbaSurface& surface,
    const MatchRuntimeState& state,
    const ClassicViewportSpec& spec,
    std::uint8_t anim_tick,
    std::optional<std::uint16_t> focus_x_override,
    ClassicPixelFormat format) {
    const ClassicPitchViewport vp = ClassicPitchViewport::create(
        spec,
        focus_x_override.value_or(static_cast<std::uint16_t>(128u << 8u)));
    if (surface.empty() || surface.width != vp.canvas_width ||
        surface.height != vp.canvas_height || surface.format != format) {
        surface = renderer.create_surface_for_viewport(spec, format);
    }
    renderer.render_match_frame(surface, state, spec, anim_tick, focus_x_override);
}

ClassicSpritePackParitySelfCheckReport run_classic_sprite_pack_self_check(
    const ClassicSpritePackRenderer& renderer,
    const MatchRuntimeState& state,
    const ClassicViewportSpec& spec,
    std::uint8_t portrait_actor_id,
    std::string_view portrait_expr,
    std::string_view action_key,
    std::uint64_t clip_step_ms) {
    ClassicSpritePackParitySelfCheckReport rep{};
    rep.bgra_rgba_roundtrip_exact = true;
    ClassicRgbaSurface rgba_surf;
    ClassicRgbaSurface bgra_surf;

    for (std::uint8_t t = 0u; t < 4u; ++t) {
        prepare_and_render_classic_sprite_surface(
            renderer, rgba_surf, state, spec, t, std::nullopt, ClassicPixelFormat::rgba8888);
        prepare_and_render_classic_sprite_surface(
            renderer, bgra_surf, state, spec, t, std::nullopt, ClassicPixelFormat::bgra8888);
        rep.frame_hashes_rgba[t] = fnv1a_64_bytes(rgba_surf.pixels);
        rep.frame_hashes_bgra[t] = fnv1a_64_bytes(bgra_surf.pixels);
        if (bgra_surf.to_rgba_bytes() != rgba_surf.pixels) {
            rep.bgra_rgba_roundtrip_exact = false;
        }
    }
    rep.frames_progressed =
        (rep.frame_hashes_rgba[0] != rep.frame_hashes_rgba[1]) ||
        (rep.frame_hashes_rgba[1] != rep.frame_hashes_rgba[2]) ||
        (rep.frame_hashes_rgba[2] != rep.frame_hashes_rgba[3]);

    const int s = validate_scale(spec.render_scale);
    ClassicRgbaSurface p0 = ClassicRgbaSurface::create(32 * s, 32 * s);
    ClassicRgbaSurface p1 = ClassicRgbaSurface::create(32 * s, 32 * s);
    renderer.draw_portrait(p0, portrait_actor_id, 0, 0, s, renderer.home_team_id(), false, false, portrait_expr, 0u);
    renderer.draw_portrait(p1, portrait_actor_id, 0, 0, s, renderer.home_team_id(), false, false, portrait_expr, clip_step_ms);
    rep.portrait_t0_hash = fnv1a_64_bytes(p0.pixels);
    rep.portrait_t1_hash = fnv1a_64_bytes(p1.pixels);
    rep.portrait_progressed = (rep.portrait_t0_hash != rep.portrait_t1_hash);

    ClassicRgbaSurface a0 = ClassicRgbaSurface::create(32 * s, 32 * s);
    ClassicRgbaSurface a1 = ClassicRgbaSurface::create(32 * s, 32 * s);
    renderer.draw_action_card(a0, action_key, 0, 0, s, false, 0u);
    renderer.draw_action_card(a1, action_key, 0, 0, s, false, clip_step_ms);
    rep.action_t0_hash = fnv1a_64_bytes(a0.pixels);
    rep.action_t1_hash = fnv1a_64_bytes(a1.pixels);
    rep.action_card_progressed = (rep.action_t0_hash != rep.action_t1_hash);

    return rep;
}

ClassicCharacterAssetStatusSummary ClassicSpritePackRenderer::summarize_character_assets_status() const noexcept {
    ClassicCharacterAssetStatusSummary out{};
    out.unresolved_character_asset_count = unresolved_character_asset_count_;
    out.loaded_sprite_count = external_sprite_count();
    out.active_clip_count = active_clip_count();
    out.reload_ok_count = reload_ok_count_;
    out.reload_fail_count = reload_fail_count_;

    std::array<bool, 256> seen_actor_kits{};
    std::size_t kit_count = 0u;
    for (const auto& kv : custom_actor_kits_) {
        if (!seen_actor_kits[kv.first]) {
            seen_actor_kits[kv.first] = true;
            ++kit_count;
        }
    }
    if (manifest_) {
        out.companion_profile_count = manifest_->character_asset_profile_count;
        for (const auto& kv : manifest_->actor_kits) {
            if (!seen_actor_kits[kv.first]) {
                seen_actor_kits[kv.first] = true;
                ++kit_count;
            }
        }
        for (const auto& kv : manifest_->animations) {
            if (kv.second.frames.empty()) continue;
            if (kv.first.rfind("actor_", 0) == 0) {
                ++out.actor_clip_count;
            } else if (kv.first.rfind("portrait_actor_", 0) == 0) {
                ++out.portrait_clip_count;
            }
        }
    }
    out.actor_kit_override_count = kit_count;
    return out;
}

ClassicCharacterAssetStatusSummary summarize_character_assets_status(
    const ClassicSpritePackRenderer* renderer) noexcept {
    return renderer != nullptr ? renderer->summarize_character_assets_status() : ClassicCharacterAssetStatusSummary{};
}

std::string format_classic_sprite_pack_self_check_json(
    const ClassicSpritePackParitySelfCheckReport& report,
    const ClassicCharacterAssetStatusSummary& status) {
    auto hex64 = [](std::uint64_t v) {
        static constexpr char kHex[] = "0123456789abcdef";
        std::string s(16u, '0');
        for (int i = 15; i >= 0; --i) {
            s[static_cast<std::size_t>(i)] = kHex[v & 0xFu];
            v >>= 4u;
        }
        return s;
    };
    std::string out = "{\"frames_progressed\":";
    out += report.frames_progressed ? "true" : "false";
    out += ",\"bgra_rgba_roundtrip_exact\":";
    out += report.bgra_rgba_roundtrip_exact ? "true" : "false";
    out += ",\"portrait_progressed\":";
    out += report.portrait_progressed ? "true" : "false";
    out += ",\"action_card_progressed\":";
    out += report.action_card_progressed ? "true" : "false";
    out += ",\"frame_hashes_rgba\":[";
    for (std::size_t i = 0u; i < 4u; ++i) {
        if (i > 0u) out += ",";
        out += "\"" + hex64(report.frame_hashes_rgba[i]) + "\"";
    }
    out += "],\"frame_hashes_bgra\":[";
    for (std::size_t i = 0u; i < 4u; ++i) {
        if (i > 0u) out += ",";
        out += "\"" + hex64(report.frame_hashes_bgra[i]) + "\"";
    }
    out += "],\"portrait_t0_hash\":\"" + hex64(report.portrait_t0_hash) + "\"";
    out += ",\"portrait_t1_hash\":\"" + hex64(report.portrait_t1_hash) + "\"";
    out += ",\"action_t0_hash\":\"" + hex64(report.action_t0_hash) + "\"";
    out += ",\"action_t1_hash\":\"" + hex64(report.action_t1_hash) + "\"";
    out += ",\"character_assets\":{\"companion_profile_count\":" + std::to_string(status.companion_profile_count);
    out += ",\"actor_clip_count\":" + std::to_string(status.actor_clip_count);
    out += ",\"portrait_clip_count\":" + std::to_string(status.portrait_clip_count);
    out += ",\"actor_kit_override_count\":" + std::to_string(status.actor_kit_override_count);
    out += ",\"unresolved_character_asset_count\":" + std::to_string(status.unresolved_character_asset_count);
    out += ",\"loaded_sprite_count\":" + std::to_string(status.loaded_sprite_count);
    out += ",\"active_clip_count\":" + std::to_string(status.active_clip_count);
    out += ",\"reload_ok_count\":" + std::to_string(status.reload_ok_count);
    out += ",\"reload_fail_count\":" + std::to_string(status.reload_fail_count);
    out += "}}";
    return out;
}

} // namespace captain
