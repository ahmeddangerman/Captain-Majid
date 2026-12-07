#include "captain/hd2d_cube_lut.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>

namespace captain {
namespace {

constexpr std::uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

std::uint64_t fnv_bytes(std::uint64_t h, const void* ptr, std::size_t len) noexcept {
    const auto* bytes = static_cast<const unsigned char*>(ptr);
    for (std::size_t i = 0u; i < len; ++i) {
        h ^= static_cast<std::uint64_t>(bytes[i]);
        h *= kFnvPrime;
    }
    return h;
}

float clamp01(float v) noexcept {
    if (!std::isfinite(v)) {
        return 0.0f;
    }
    if (v < 0.0f) {
        return 0.0f;
    }
    if (v > 1.0f) {
        return 1.0f;
    }
    return v;
}

std::string_view trim_sv(std::string_view s) noexcept {
    while (!s.empty() &&
           (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1u);
    }
    while (!s.empty() &&
           (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1u);
    }
    return s;
}

bool parse_float_token(std::string_view tok, float& out_val) noexcept {
    if (tok.empty() || tok.size() > 64u) {
        return false;
    }
    std::array<char, 65> buf{};
    for (std::size_t i = 0u; i < tok.size(); ++i) {
        buf[i] = tok[i];
    }
    buf[tok.size()] = '\0';
    char* end = nullptr;
    const float parsed = std::strtof(buf.data(), &end);
    if (end != buf.data() + tok.size() || !std::isfinite(parsed)) {
        return false;
    }
    out_val = parsed;
    return true;
}

bool parse_u32_token(std::string_view tok, std::uint32_t& out_val) noexcept {
    if (tok.empty() || tok.size() > 12u) {
        return false;
    }
    std::uint64_t acc = 0u;
    for (char ch : tok) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        acc = acc * 10u + static_cast<std::uint64_t>(ch - '0');
        if (acc > static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max())) {
            return false;
        }
    }
    out_val = static_cast<std::uint32_t>(acc);
    return true;
}

std::vector<std::string_view> split_ws_tokens(std::string_view line) {
    std::vector<std::string_view> toks;
    std::size_t i = 0u;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
            ++i;
        }
        if (i >= line.size()) {
            break;
        }
        const std::size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') {
            ++i;
        }
        toks.push_back(line.substr(start, i - start));
    }
    return toks;
}

void set_err(std::string* err, std::string_view msg) {
    if (err != nullptr) {
        *err = std::string(msg);
    }
}

Hd2dCubeLutRgb lerp_rgb(const Hd2dCubeLutRgb& a, const Hd2dCubeLutRgb& b, float t) noexcept {
    return Hd2dCubeLutRgb{
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t
    };
}

} // namespace

bool Hd2dCubeLut3D::is_valid() const noexcept {
    if (size < kHd2dCubeLutMinSize || size > kHd2dCubeLutMaxSize) {
        return false;
    }
    const std::size_t n = static_cast<std::size_t>(size);
    const std::size_t expected = n * n * n;
    if (entries.size() != expected) {
        return false;
    }
    if (!std::isfinite(domain_min.r) || !std::isfinite(domain_min.g) || !std::isfinite(domain_min.b) ||
        !std::isfinite(domain_max.r) || !std::isfinite(domain_max.g) || !std::isfinite(domain_max.b)) {
        return false;
    }
    if (!(domain_max.r > domain_min.r) ||
        !(domain_max.g > domain_min.g) ||
        !(domain_max.b > domain_min.b)) {
        return false;
    }
    return true;
}

Hd2dCubeLutRgb Hd2dCubeLut3D::sample_trilinear(float r, float g, float b) const noexcept {
    if (!is_valid()) {
        return Hd2dCubeLutRgb{clamp01(r), clamp01(g), clamp01(b)};
    }
    const float nr = clamp01((r - domain_min.r) / (domain_max.r - domain_min.r));
    const float ng = clamp01((g - domain_min.g) / (domain_max.g - domain_min.g));
    const float nb = clamp01((b - domain_min.b) / (domain_max.b - domain_min.b));

    const float scale = static_cast<float>(size - 1u);
    const float fx = nr * scale;
    const float fy = ng * scale;
    const float fz = nb * scale;

    const std::size_t s = static_cast<std::size_t>(size);
    const std::size_t max_i = s - 1u;
    const std::size_t x0 = std::min<std::size_t>(max_i, static_cast<std::size_t>(fx));
    const std::size_t y0 = std::min<std::size_t>(max_i, static_cast<std::size_t>(fy));
    const std::size_t z0 = std::min<std::size_t>(max_i, static_cast<std::size_t>(fz));
    const std::size_t x1 = std::min<std::size_t>(max_i, x0 + 1u);
    const std::size_t y1 = std::min<std::size_t>(max_i, y0 + 1u);
    const std::size_t z1 = std::min<std::size_t>(max_i, z0 + 1u);

    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    const float tz = fz - static_cast<float>(z0);

    const auto at = [&](std::size_t x, std::size_t y, std::size_t z) noexcept -> const Hd2dCubeLutRgb& {
        return entries[x + s * (y + s * z)];
    };

    const Hd2dCubeLutRgb c00 = lerp_rgb(at(x0, y0, z0), at(x1, y0, z0), tx);
    const Hd2dCubeLutRgb c10 = lerp_rgb(at(x0, y1, z0), at(x1, y1, z0), tx);
    const Hd2dCubeLutRgb c01 = lerp_rgb(at(x0, y0, z1), at(x1, y0, z1), tx);
    const Hd2dCubeLutRgb c11 = lerp_rgb(at(x0, y1, z1), at(x1, y1, z1), tx);

    const Hd2dCubeLutRgb c0 = lerp_rgb(c00, c10, ty);
    const Hd2dCubeLutRgb c1 = lerp_rgb(c01, c11, ty);
    const Hd2dCubeLutRgb out = lerp_rgb(c0, c1, tz);
    return Hd2dCubeLutRgb{clamp01(out.r), clamp01(out.g), clamp01(out.b)};
}

void Hd2dCubeLut3D::apply_rgba8_buffer(
    std::uint8_t* rgba,
    std::size_t pixel_count,
    float intensity) const noexcept {
    if (rgba == nullptr || pixel_count == 0u || !is_valid()) {
        return;
    }
    const float blend = clamp01(intensity);
    if (blend <= 0.0f) {
        return;
    }
    constexpr float kInv255 = 1.0f / 255.0f;
    for (std::size_t i = 0u; i < pixel_count; ++i) {
        std::uint8_t* px = rgba + i * 4u;
        const float sr = static_cast<float>(px[0]) * kInv255;
        const float sg = static_cast<float>(px[1]) * kInv255;
        const float sb = static_cast<float>(px[2]) * kInv255;
        const Hd2dCubeLutRgb graded = sample_trilinear(sr, sg, sb);
        const float fr = sr + (graded.r - sr) * blend;
        const float fg = sg + (graded.g - sg) * blend;
        const float fb = sb + (graded.b - sb) * blend;
        px[0] = static_cast<std::uint8_t>(std::lround(clamp01(fr) * 255.0f));
        px[1] = static_cast<std::uint8_t>(std::lround(clamp01(fg) * 255.0f));
        px[2] = static_cast<std::uint8_t>(std::lround(clamp01(fb) * 255.0f));
    }
}

std::vector<std::uint8_t> Hd2dCubeLut3D::export_rgb8_3d_texture() const {
    if (!is_valid()) {
        return {};
    }
    std::vector<std::uint8_t> out;
    out.reserve(entries.size() * 3u);
    for (const Hd2dCubeLutRgb& e : entries) {
        out.push_back(static_cast<std::uint8_t>(std::lround(clamp01(e.r) * 255.0f)));
        out.push_back(static_cast<std::uint8_t>(std::lround(clamp01(e.g) * 255.0f)));
        out.push_back(static_cast<std::uint8_t>(std::lround(clamp01(e.b) * 255.0f)));
    }
    return out;
}

Hd2dCubeLut3D make_identity_cube_lut(std::uint32_t size, std::string_view title) {
    const std::uint32_t clamped = std::clamp(size, kHd2dCubeLutMinSize, kHd2dCubeLutMaxSize);
    Hd2dCubeLut3D lut{};
    lut.title = std::string(title);
    lut.size = clamped;
    lut.domain_min = Hd2dCubeLutRgb{0.0f, 0.0f, 0.0f};
    lut.domain_max = Hd2dCubeLutRgb{1.0f, 1.0f, 1.0f};
    const std::size_t s = static_cast<std::size_t>(clamped);
    lut.entries.reserve(s * s * s);
    const float inv = 1.0f / static_cast<float>(clamped - 1u);
    for (std::uint32_t b = 0u; b < clamped; ++b) {
        for (std::uint32_t g = 0u; g < clamped; ++g) {
            for (std::uint32_t r = 0u; r < clamped; ++r) {
                lut.entries.push_back(Hd2dCubeLutRgb{
                    static_cast<float>(r) * inv,
                    static_cast<float>(g) * inv,
                    static_cast<float>(b) * inv});
            }
        }
    }
    return lut;
}

Hd2dCubeLut3D make_synthetic_test_cube_lut(std::uint32_t size) {
    Hd2dCubeLut3D lut = make_identity_cube_lut(size, "synthetic_warm_sunset_grade");
    for (Hd2dCubeLutRgb& e : lut.entries) {
        e.r = clamp01(e.r * 1.08f + 0.03f);
        e.g = clamp01(e.g * 1.01f + 0.01f);
        e.b = clamp01(e.b * 0.90f);
    }
    return lut;
}

bool parse_hd2d_cube_lut_text(
    std::string_view cube_text,
    Hd2dCubeLut3D& out_lut,
    std::string* error_out) {
    if (cube_text.empty() || cube_text.size() > kHd2dCubeLutMaxBytes) {
        set_err(error_out, "Empty or oversized .cube LUT text");
        return false;
    }

    Hd2dCubeLut3D candidate{};
    bool saw_size = false;
    std::size_t pos = 0u;
    while (pos < cube_text.size()) {
        std::size_t eol = cube_text.find('\n', pos);
        if (eol == std::string_view::npos) {
            eol = cube_text.size();
        }
        std::string_view raw_line = cube_text.substr(pos, eol - pos);
        pos = eol + 1u;

        const std::size_t comment_pos = raw_line.find('#');
        if (comment_pos != std::string_view::npos) {
            raw_line = raw_line.substr(0u, comment_pos);
        }
        const std::string_view line = trim_sv(raw_line);
        if (line.empty()) {
            continue;
        }

        if (line.rfind("TITLE", 0u) == 0u &&
            (line.size() == 5u || line[5u] == ' ' || line[5u] == '\t')) {
            std::string_view rest = trim_sv(line.substr(5u));
            if (rest.size() >= 2u && rest.front() == '"' && rest.back() == '"') {
                rest = rest.substr(1u, rest.size() - 2u);
            }
            candidate.title = std::string(rest);
            continue;
        }

        const auto toks = split_ws_tokens(line);
        if (toks.empty()) {
            continue;
        }

        if (toks[0] == "LUT_1D_SIZE") {
            set_err(error_out, "1D .cube LUTs are not supported; export a 3D .cube LUT");
            return false;
        }
        if (toks[0] == "LUT_3D_SIZE") {
            if (saw_size || toks.size() != 2u) {
                set_err(error_out, "Duplicate or malformed LUT_3D_SIZE header");
                return false;
            }
            std::uint32_t sz = 0u;
            if (!parse_u32_token(toks[1], sz) ||
                sz < kHd2dCubeLutMinSize ||
                sz > kHd2dCubeLutMaxSize) {
                set_err(error_out, "LUT_3D_SIZE out of supported [2..65] range");
                return false;
            }
            candidate.size = sz;
            saw_size = true;
            const std::size_t n = static_cast<std::size_t>(sz);
            candidate.entries.reserve(n * n * n);
            continue;
        }
        if (toks[0] == "DOMAIN_MIN" || toks[0] == "DOMAIN_MAX") {
            if (toks.size() != 4u) {
                set_err(error_out, "Malformed DOMAIN_MIN / DOMAIN_MAX row");
                return false;
            }
            Hd2dCubeLutRgb vec{};
            if (!parse_float_token(toks[1], vec.r) ||
                !parse_float_token(toks[2], vec.g) ||
                !parse_float_token(toks[3], vec.b)) {
                set_err(error_out, "Invalid floating-point DOMAIN bound");
                return false;
            }
            if (toks[0] == "DOMAIN_MIN") {
                candidate.domain_min = vec;
            } else {
                candidate.domain_max = vec;
            }
            continue;
        }
        if (toks[0] == "LUT_3D_INPUT_RANGE") {
            continue;
        }

        if (toks.size() != 3u) {
            set_err(error_out, "Unexpected token or malformed RGB triplet in .cube LUT");
            return false;
        }
        if (!saw_size) {
            set_err(error_out, "LUT RGB entries encountered before LUT_3D_SIZE");
            return false;
        }
        Hd2dCubeLutRgb entry{};
        if (!parse_float_token(toks[0], entry.r) ||
            !parse_float_token(toks[1], entry.g) ||
            !parse_float_token(toks[2], entry.b)) {
            set_err(error_out, "Non-finite or invalid float in .cube LUT RGB triplet");
            return false;
        }
        const std::size_t n = static_cast<std::size_t>(candidate.size);
        if (candidate.entries.size() >= n * n * n) {
            set_err(error_out, "Too many RGB rows for declared LUT_3D_SIZE");
            return false;
        }
        candidate.entries.push_back(entry);
    }

    if (!saw_size || !candidate.is_valid()) {
        set_err(error_out, "Incomplete or invalid .cube 3D LUT domain/size");
        return false;
    }

    out_lut = std::move(candidate);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool load_hd2d_cube_lut_file(
    const std::string& path_utf8,
    Hd2dCubeLut3D& out_lut,
    std::string* error_out) {
    std::error_code ec;
    const auto p = std::filesystem::u8path(path_utf8);
    if (!std::filesystem::is_regular_file(p, ec)) {
        set_err(error_out, "LUT file not found");
        return false;
    }
    const auto sz = std::filesystem::file_size(p, ec);
    if (ec || sz == 0u || sz > kHd2dCubeLutMaxBytes) {
        set_err(error_out, "LUT file size invalid or exceeds 16 MiB limit");
        return false;
    }
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        set_err(error_out, "Unable to open LUT file");
        return false;
    }
    std::string raw(static_cast<std::size_t>(sz), '\0');
    if (!in.read(raw.data(), static_cast<std::streamsize>(sz))) {
        set_err(error_out, "Failed reading LUT file");
        return false;
    }
    return parse_hd2d_cube_lut_text(raw, out_lut, error_out);
}

std::string serialize_hd2d_cube_lut_text(const Hd2dCubeLut3D& lut) {
    if (!lut.is_valid()) {
        return {};
    }
    std::string out;
    out.reserve(lut.entries.size() * 24u + 160u);
    if (!lut.title.empty()) {
        out += "TITLE \"";
        for (char c : lut.title) {
            if (c != '"' && c != '\n' && c != '\r') {
                out.push_back(c);
            }
        }
        out += "\"\n";
    }
    char line_buf[128]{};
    std::snprintf(line_buf, sizeof(line_buf), "LUT_3D_SIZE %u\n", lut.size);
    out += line_buf;
    std::snprintf(
        line_buf,
        sizeof(line_buf),
        "DOMAIN_MIN %.6f %.6f %.6f\n",
        lut.domain_min.r,
        lut.domain_min.g,
        lut.domain_min.b);
    out += line_buf;
    std::snprintf(
        line_buf,
        sizeof(line_buf),
        "DOMAIN_MAX %.6f %.6f %.6f\n",
        lut.domain_max.r,
        lut.domain_max.g,
        lut.domain_max.b);
    out += line_buf;
    for (const Hd2dCubeLutRgb& e : lut.entries) {
        std::snprintf(line_buf, sizeof(line_buf), "%.6f %.6f %.6f\n", e.r, e.g, e.b);
        out += line_buf;
    }
    return out;
}

std::string run_hd2d_cube_lut_self_check_json() {
    const Hd2dCubeLut3D id = make_identity_cube_lut(9u, "id_9");
    const Hd2dCubeLut3D warm = make_synthetic_test_cube_lut(9u);
    const std::string text = serialize_hd2d_cube_lut_text(warm);

    std::string err;
    Hd2dCubeLut3D parsed{};
    const bool roundtrip_ok =
        id.is_valid() &&
        warm.is_valid() &&
        parse_hd2d_cube_lut_text(text, parsed, &err) &&
        parsed.size == warm.size &&
        parsed.entries.size() == warm.entries.size();

    Hd2dCubeLut3D sentinel = warm;
    const bool reject_ok =
        !parse_hd2d_cube_lut_text("LUT_3D_SIZE 4\n0.0 0.0 0.0\n", sentinel, &err) &&
        sentinel.title == warm.title &&
        !parse_hd2d_cube_lut_text("LUT_1D_SIZE 16\n", sentinel, &err);

    const Hd2dCubeLutRgb s_id = id.sample_trilinear(0.5f, 0.25f, 0.75f);
    const bool trilinear_ok =
        std::fabs(s_id.r - 0.5f) < 1e-4f &&
        std::fabs(s_id.g - 0.25f) < 1e-4f &&
        std::fabs(s_id.b - 0.75f) < 1e-4f;

    std::array<std::uint8_t, 8> rgba{64u, 128u, 192u, 255u, 200u, 100u, 50u, 255u};
    parsed.apply_rgba8_buffer(rgba.data(), 2u, 1.0f);
    const auto tex = parsed.export_rgb8_3d_texture();
    const bool apply_ok = (rgba[0] > 64u) && (rgba[2] < 192u) && (tex.size() == parsed.entries.size() * 3u);

    std::uint64_t digest = kFnvOffset;
    digest = fnv_bytes(digest, rgba.data(), rgba.size());
    digest = fnv_bytes(digest, tex.data(), std::min<std::size_t>(tex.size(), 256u));

    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex = "0x";
    for (int b = 15; b >= 0; --b) {
        hex.push_back(kHex[(digest >> (b * 4)) & 0xFu]);
    }
    const bool all_ok = roundtrip_ok && reject_ok && trilinear_ok && apply_ok;
    std::string out;
    out.reserve(256u);
    out += "{\"schema\":\"captain.hd2d.cube_lut_self_check.v1\",\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"roundtrip_ok\":";
    out += (roundtrip_ok ? "true" : "false");
    out += ",\"reject_ok\":";
    out += (reject_ok ? "true" : "false");
    out += ",\"trilinear_ok\":";
    out += (trilinear_ok ? "true" : "false");
    out += ",\"apply_ok\":";
    out += (apply_ok ? "true" : "false");
    out += ",\"digest\":\"";
    out += hex;
    out += "\"}";
    return out;
}

} // namespace captain
