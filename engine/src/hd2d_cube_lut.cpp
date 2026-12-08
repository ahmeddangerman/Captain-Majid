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

float clamp_range(float v, float lo, float hi, float fallback) noexcept {
    if (!std::isfinite(v)) {
        return fallback;
    }
    return std::max(lo, std::min(hi, v));
}

char ascii_tolower(char ch) noexcept {
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch - 'A' + 'a');
    }
    return ch;
}

bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < a.size(); ++i) {
        if (ascii_tolower(a[i]) != ascii_tolower(b[i])) {
            return false;
        }
    }
    return true;
}

bool path_component_equal(const std::filesystem::path& a, const std::filesystem::path& b) noexcept {
    const std::string sa = a.u8string();
    const std::string sb = b.u8string();
#ifdef _WIN32
    if (sa.size() != sb.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < sa.size(); ++i) {
        if (ascii_tolower(sa[i]) != ascii_tolower(sb[i])) {
            return false;
        }
    }
    return true;
#else
    return sa == sb;
#endif
}

std::vector<std::filesystem::path> normalized_components(const std::filesystem::path& p) {
    std::vector<std::filesystem::path> parts;
    for (const auto& comp : p.lexically_normal()) {
        const std::string s = comp.u8string();
        if (s.empty() || s == ".") {
            continue;
        }
        parts.push_back(comp);
    }
    return parts;
}

bool is_path_within(const std::filesystem::path& child, const std::filesystem::path& parent) {
    const auto p_parts = normalized_components(parent);
    const auto c_parts = normalized_components(child);
    if (p_parts.empty() || c_parts.size() < p_parts.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < p_parts.size(); ++i) {
        if (!path_component_equal(c_parts[i], p_parts[i])) {
            return false;
        }
    }
    return true;
}

bool has_git_ancestor(const std::filesystem::path& start_dir) noexcept {
    std::error_code ec;
    std::filesystem::path cur = start_dir.lexically_normal();
    while (!cur.empty()) {
        if (std::filesystem::exists(cur / ".git", ec)) {
            return true;
        }
        const std::filesystem::path parent = cur.parent_path();
        if (parent.empty() || parent == cur) {
            break;
        }
        cur = parent;
    }
    return false;
}

bool has_symlink_component(const std::filesystem::path& abs_path) noexcept {
    std::error_code ec;
    std::filesystem::path cur;
    for (const auto& comp : abs_path.lexically_normal()) {
        cur /= comp;
        const std::filesystem::file_status st = std::filesystem::symlink_status(cur, ec);
        if (ec) {
            continue;
        }
        if (std::filesystem::is_symlink(st)) {
            return true;
        }
    }
    return false;
}

float apply_highlight_rolloff(float v, float amount) noexcept {
    const float pos = std::max(0.0f, v);
    if (amount <= 0.0f) {
        return clamp01(pos);
    }
    constexpr float kKnee = 0.60f;
    constexpr float kSpan = 1.0f - kKnee;
    if (pos <= kKnee) {
        return pos;
    }
    const float excess = pos - kKnee;
    const float soft = kKnee + kSpan * (excess / (excess + kSpan));
    const float hard = std::min(1.0f, pos);
    return clamp01(hard + (soft - hard) * amount);
}

void append_json_escaped(std::string& out, std::string_view sv) {
    out.push_back('"');
    for (unsigned char ch : sv) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (ch < 0x20u) {
                char hex_buf[8]{};
                std::snprintf(hex_buf, sizeof(hex_buf), "\\u%04x", static_cast<unsigned>(ch));
                out += hex_buf;
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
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

std::string_view to_string(Hd2dCubeLutMoodPreset preset) noexcept {
    switch (preset) {
    case Hd2dCubeLutMoodPreset::classic_neutral: return "classic_neutral";
    case Hd2dCubeLutMoodPreset::stadium_golden_hour: return "stadium_golden_hour";
    case Hd2dCubeLutMoodPreset::championship_night: return "championship_night";
    case Hd2dCubeLutMoodPreset::cool_drizzle: return "cool_drizzle";
    case Hd2dCubeLutMoodPreset::retro_crt_warm: return "retro_crt_warm";
    default: return "classic_neutral";
    }
}

bool parse_hd2d_cube_lut_mood_preset(
    std::string_view name,
    Hd2dCubeLutMoodPreset& out) noexcept {
    if (name == "classic_neutral") { out = Hd2dCubeLutMoodPreset::classic_neutral; return true; }
    if (name == "stadium_golden_hour") { out = Hd2dCubeLutMoodPreset::stadium_golden_hour; return true; }
    if (name == "championship_night") { out = Hd2dCubeLutMoodPreset::championship_night; return true; }
    if (name == "cool_drizzle") { out = Hd2dCubeLutMoodPreset::cool_drizzle; return true; }
    if (name == "retro_crt_warm") { out = Hd2dCubeLutMoodPreset::retro_crt_warm; return true; }
    return false;
}

Hd2dCubeLutSynthParams make_default_cube_lut_synth_params(std::uint32_t size) {
    Hd2dCubeLutSynthParams p{};
    p.size = std::clamp(size, kHd2dCubeLutMinSize, kHd2dCubeLutMaxSize);
    p.title = "classic_neutral";
    p.preset = Hd2dCubeLutMoodPreset::classic_neutral;
    return p;
}

Hd2dCubeLutSynthParams make_preset_cube_lut_synth_params(
    Hd2dCubeLutMoodPreset preset,
    std::uint32_t size) {
    Hd2dCubeLutSynthParams p = make_default_cube_lut_synth_params(size);
    p.preset = preset;
    p.title = std::string(to_string(preset));
    switch (preset) {
    case Hd2dCubeLutMoodPreset::classic_neutral:
        break;
    case Hd2dCubeLutMoodPreset::stadium_golden_hour:
        p.lift = Hd2dCubeLutRgb{-0.010f, -0.004f, 0.014f};
        p.gamma = Hd2dCubeLutRgb{1.05f, 1.00f, 0.91f};
        p.gain = Hd2dCubeLutRgb{1.12f, 1.02f, 0.84f};
        p.contrast = 1.08f;
        p.saturation = 1.14f;
        p.warmth = 0.28f;
        p.highlight_rolloff = 0.35f;
        break;
    case Hd2dCubeLutMoodPreset::championship_night:
        p.lift = Hd2dCubeLutRgb{-0.024f, -0.004f, 0.036f};
        p.gamma = Hd2dCubeLutRgb{0.95f, 1.00f, 1.08f};
        p.gain = Hd2dCubeLutRgb{0.96f, 1.02f, 1.12f};
        p.contrast = 1.14f;
        p.saturation = 1.04f;
        p.warmth = -0.16f;
        p.highlight_rolloff = 0.40f;
        break;
    case Hd2dCubeLutMoodPreset::cool_drizzle:
        p.lift = Hd2dCubeLutRgb{-0.015f, 0.005f, 0.025f};
        p.gamma = Hd2dCubeLutRgb{0.96f, 0.99f, 1.04f};
        p.gain = Hd2dCubeLutRgb{0.92f, 0.97f, 1.05f};
        p.contrast = 1.04f;
        p.saturation = 0.84f;
        p.warmth = -0.22f;
        p.highlight_rolloff = 0.25f;
        break;
    case Hd2dCubeLutMoodPreset::retro_crt_warm:
        p.lift = Hd2dCubeLutRgb{0.018f, 0.012f, 0.004f};
        p.gamma = Hd2dCubeLutRgb{1.06f, 1.02f, 0.94f};
        p.gain = Hd2dCubeLutRgb{1.06f, 1.00f, 0.90f};
        p.contrast = 1.06f;
        p.saturation = 1.10f;
        p.warmth = 0.22f;
        p.highlight_rolloff = 0.45f;
        break;
    }
    clamp_hd2d_cube_lut_synth_params(p);
    return p;
}

void clamp_hd2d_cube_lut_synth_params(Hd2dCubeLutSynthParams& params) noexcept {
    params.size = std::clamp(params.size, kHd2dCubeLutMinSize, kHd2dCubeLutMaxSize);
    params.lift.r = clamp_range(params.lift.r, -0.5f, 0.5f, 0.0f);
    params.lift.g = clamp_range(params.lift.g, -0.5f, 0.5f, 0.0f);
    params.lift.b = clamp_range(params.lift.b, -0.5f, 0.5f, 0.0f);
    params.gamma.r = clamp_range(params.gamma.r, 0.25f, 3.0f, 1.0f);
    params.gamma.g = clamp_range(params.gamma.g, 0.25f, 3.0f, 1.0f);
    params.gamma.b = clamp_range(params.gamma.b, 0.25f, 3.0f, 1.0f);
    params.gain.r = clamp_range(params.gain.r, 0.25f, 2.5f, 1.0f);
    params.gain.g = clamp_range(params.gain.g, 0.25f, 2.5f, 1.0f);
    params.gain.b = clamp_range(params.gain.b, 0.25f, 2.5f, 1.0f);
    params.contrast = clamp_range(params.contrast, 0.5f, 1.8f, 1.0f);
    params.saturation = clamp_range(params.saturation, 0.0f, 2.0f, 1.0f);
    params.warmth = clamp_range(params.warmth, -1.0f, 1.0f, 0.0f);
    params.highlight_rolloff = clamp_range(params.highlight_rolloff, 0.0f, 1.0f, 0.0f);
}

Hd2dCubeLutRgb evaluate_hd2d_cube_lut_synth_rgb(
    const Hd2dCubeLutSynthParams& raw_params,
    float r_in,
    float g_in,
    float b_in) noexcept {
    const float lift_r = clamp_range(raw_params.lift.r, -0.5f, 0.5f, 0.0f);
    const float lift_g = clamp_range(raw_params.lift.g, -0.5f, 0.5f, 0.0f);
    const float lift_b = clamp_range(raw_params.lift.b, -0.5f, 0.5f, 0.0f);
    const float gamma_r = clamp_range(raw_params.gamma.r, 0.25f, 3.0f, 1.0f);
    const float gamma_g = clamp_range(raw_params.gamma.g, 0.25f, 3.0f, 1.0f);
    const float gamma_b = clamp_range(raw_params.gamma.b, 0.25f, 3.0f, 1.0f);
    const float gain_r = clamp_range(raw_params.gain.r, 0.25f, 2.5f, 1.0f);
    const float gain_g = clamp_range(raw_params.gain.g, 0.25f, 2.5f, 1.0f);
    const float gain_b = clamp_range(raw_params.gain.b, 0.25f, 2.5f, 1.0f);
    const float contrast = clamp_range(raw_params.contrast, 0.5f, 1.8f, 1.0f);
    const float saturation = clamp_range(raw_params.saturation, 0.0f, 2.0f, 1.0f);
    const float warmth = clamp_range(raw_params.warmth, -1.0f, 1.0f, 0.0f);
    const float highlight_rolloff = clamp_range(raw_params.highlight_rolloff, 0.0f, 1.0f, 0.0f);

    const float sr = clamp01(r_in);
    const float sg = clamp01(g_in);
    const float sb = clamp01(b_in);

    auto lgg_channel = [](float x, float lift_v, float gamma_v, float gain_v) noexcept -> float {
        const float lg = std::max(0.0f, x * gain_v + lift_v * (1.0f - x));
        if (std::fabs(gamma_v - 1.0f) <= 1e-6f) {
            return lg;
        }
        return std::pow(lg, 1.0f / gamma_v);
    };

    float r = lgg_channel(sr, lift_r, gamma_r, gain_r);
    float g = lgg_channel(sg, lift_g, gamma_g, gain_g);
    float b = lgg_channel(sb, lift_b, gamma_b, gain_b);

    r = (r - 0.5f) * contrast + 0.5f;
    g = (g - 0.5f) * contrast + 0.5f;
    b = (b - 0.5f) * contrast + 0.5f;

    const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    r = lum + (r - lum) * saturation + warmth * 0.08f;
    g = lum + (g - lum) * saturation + warmth * 0.02f;
    b = lum + (b - lum) * saturation - warmth * 0.08f;

    return Hd2dCubeLutRgb{
        apply_highlight_rolloff(r, highlight_rolloff),
        apply_highlight_rolloff(g, highlight_rolloff),
        apply_highlight_rolloff(b, highlight_rolloff)
    };
}

bool synthesize_hd2d_cube_lut_into(
    const Hd2dCubeLutSynthParams& params,
    Hd2dCubeLut3D& out_lut,
    std::string* error_out) {
    if (params.size < kHd2dCubeLutMinSize || params.size > kHd2dCubeLutMaxSize) {
        set_err(error_out, "Synthesized LUT size out of supported [2..65] range");
        return false;
    }

    const std::string_view title_sv =
        params.title.empty() ? to_string(params.preset) : std::string_view(params.title);
    out_lut.title.assign(title_sv.data(), title_sv.size());
    out_lut.size = params.size;
    out_lut.domain_min = Hd2dCubeLutRgb{0.0f, 0.0f, 0.0f};
    out_lut.domain_max = Hd2dCubeLutRgb{1.0f, 1.0f, 1.0f};

    const std::size_t s = static_cast<std::size_t>(params.size);
    const std::size_t total = s * s * s;
    out_lut.entries.resize(total);

    const float inv = 1.0f / static_cast<float>(params.size - 1u);
    std::size_t idx = 0u;
    for (std::uint32_t bi = 0u; bi < params.size; ++bi) {
        const float fb = static_cast<float>(bi) * inv;
        for (std::uint32_t gi = 0u; gi < params.size; ++gi) {
            const float fg = static_cast<float>(gi) * inv;
            for (std::uint32_t ri = 0u; ri < params.size; ++ri) {
                const float fr = static_cast<float>(ri) * inv;
                out_lut.entries[idx++] = evaluate_hd2d_cube_lut_synth_rgb(params, fr, fg, fb);
            }
        }
    }

    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

Hd2dCubeLut3D synthesize_hd2d_cube_lut(const Hd2dCubeLutSynthParams& params) {
    Hd2dCubeLutSynthParams clamped = params;
    clamp_hd2d_cube_lut_synth_params(clamped);
    Hd2dCubeLut3D lut{};
    (void)synthesize_hd2d_cube_lut_into(clamped, lut, nullptr);
    return lut;
}

std::string serialize_hd2d_cube_lut_synth_params_json(const Hd2dCubeLutSynthParams& raw) {
    Hd2dCubeLutSynthParams p = raw;
    clamp_hd2d_cube_lut_synth_params(p);
    const std::string_view effective_title =
        p.title.empty() ? to_string(p.preset) : std::string_view(p.title);

    std::string out;
    out.reserve(384u);
    out += "{\"schema\":\"captain.hd2d.cube_lut_synth.v1\",\"preset\":";
    append_json_escaped(out, to_string(p.preset));
    out += ",\"title\":";
    append_json_escaped(out, effective_title);
    char buf[512]{};
    std::snprintf(
        buf,
        sizeof(buf),
        ",\"size\":%u,\"lift\":[%.4f,%.4f,%.4f],\"gamma\":[%.4f,%.4f,%.4f],"
        "\"gain\":[%.4f,%.4f,%.4f],\"contrast\":%.4f,\"saturation\":%.4f,"
        "\"warmth\":%.4f,\"highlight_rolloff\":%.4f}",
        p.size,
        static_cast<double>(p.lift.r),
        static_cast<double>(p.lift.g),
        static_cast<double>(p.lift.b),
        static_cast<double>(p.gamma.r),
        static_cast<double>(p.gamma.g),
        static_cast<double>(p.gamma.b),
        static_cast<double>(p.gain.r),
        static_cast<double>(p.gain.g),
        static_cast<double>(p.gain.b),
        static_cast<double>(p.contrast),
        static_cast<double>(p.saturation),
        static_cast<double>(p.warmth),
        static_cast<double>(p.highlight_rolloff));
    out += buf;
    return out;
}

bool validate_hd2d_cube_lut_export_path(
    const std::string& path_utf8,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    if (path_utf8.empty() || path_utf8.find('\0') != std::string::npos) {
        set_err(error_out, "Empty or invalid .cube LUT output path");
        return false;
    }

    const std::filesystem::path raw_path = std::filesystem::u8path(path_utf8);
    const std::string ext = raw_path.extension().u8string();
    if (!iequals_ascii(ext, ".cube")) {
        set_err(error_out, "LUT export path must use .cube extension");
        return false;
    }

    std::error_code ec;
    const std::filesystem::path abs_path = std::filesystem::absolute(raw_path, ec);
    if (ec || abs_path.empty()) {
        set_err(error_out, "Unable to resolve absolute .cube output path");
        return false;
    }
    if (has_symlink_component(abs_path)) {
        set_err(error_out, "Refusing to write .cube LUT through symlink/reparse point");
        return false;
    }

    const std::filesystem::path abs_norm = abs_path.lexically_normal();
    const std::filesystem::path canon = std::filesystem::weakly_canonical(abs_norm, ec);
    const std::filesystem::path norm_target = ec ? abs_norm : canon.lexically_normal();

    if (std::filesystem::is_directory(norm_target, ec)) {
        set_err(error_out, "LUT export target path is an existing directory");
        return false;
    }

    if (has_git_ancestor(abs_norm.parent_path()) || has_git_ancestor(norm_target.parent_path())) {
        set_err(error_out, "Refusing to write .cube LUT inside Git repository");
        return false;
    }

    if (!repo_root_utf8.empty()) {
        const std::filesystem::path repo_abs = std::filesystem::absolute(
            std::filesystem::u8path(repo_root_utf8), ec).lexically_normal();
        if (!ec && !repo_abs.empty()) {
            const std::filesystem::path repo_canon_raw = std::filesystem::weakly_canonical(repo_abs, ec);
            const std::filesystem::path repo_canon = ec ? repo_abs : repo_canon_raw.lexically_normal();
            if (is_path_within(abs_norm, repo_abs) ||
                is_path_within(norm_target, repo_abs) ||
                is_path_within(abs_norm, repo_canon) ||
                is_path_within(norm_target, repo_canon)) {
                set_err(error_out, "Refusing to write .cube LUT inside Git repository root");
                return false;
            }
        }
    }

    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool save_hd2d_cube_lut_file(
    const std::string& path_utf8,
    const Hd2dCubeLut3D& lut,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    if (!lut.is_valid()) {
        set_err(error_out, "Cannot export invalid 3D .cube LUT");
        return false;
    }
    if (!validate_hd2d_cube_lut_export_path(path_utf8, error_out, repo_root_utf8)) {
        return false;
    }

    const std::string cube_text = serialize_hd2d_cube_lut_text(lut);
    if (cube_text.empty()) {
        set_err(error_out, "Failed serializing .cube LUT text");
        return false;
    }

    std::error_code ec;
    const std::filesystem::path target = std::filesystem::absolute(std::filesystem::u8path(path_utf8), ec).lexically_normal();
    if (ec) {
        set_err(error_out, "Failed normalizing .cube LUT output path");
        return false;
    }
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) {
            set_err(error_out, "Failed creating parent directory for .cube LUT export");
            return false;
        }
    }

    std::filesystem::path tmp_path = target;
    tmp_path += ".tmp";
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            set_err(error_out, "Unable to open temporary .cube LUT file for writing");
            return false;
        }
        out.write(cube_text.data(), static_cast<std::streamsize>(cube_text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::filesystem::remove(tmp_path, ec);
            set_err(error_out, "Failed writing .cube LUT bytes");
            return false;
        }
    }

    std::filesystem::rename(tmp_path, target, ec);
    if (ec) {
        std::error_code rm_ec;
        std::filesystem::remove(target, rm_ec);
        std::filesystem::rename(tmp_path, target, ec);
        if (ec) {
            std::filesystem::remove(tmp_path, rm_ec);
            set_err(error_out, "Failed committing atomic .cube LUT file");
            return false;
        }
    }

    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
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

    const auto synth_neutral = synthesize_hd2d_cube_lut(
        make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::classic_neutral, 17u));
    const auto synth_golden = synthesize_hd2d_cube_lut(
        make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::stadium_golden_hour, 17u));
    const std::string synth_text = serialize_hd2d_cube_lut_text(synth_golden);
    Hd2dCubeLut3D synth_parsed{};
    const auto neutral_mid = synth_neutral.sample_trilinear(0.5f, 0.5f, 0.5f);
    const bool synth_ok =
        synth_neutral.is_valid() &&
        synth_golden.is_valid() &&
        std::fabs(neutral_mid.r - 0.5f) < 1e-4f &&
        std::fabs(neutral_mid.g - 0.5f) < 1e-4f &&
        std::fabs(neutral_mid.b - 0.5f) < 1e-4f &&
        parse_hd2d_cube_lut_text(synth_text, synth_parsed, &err) &&
        synth_parsed.size == 17u;

    std::uint64_t digest = kFnvOffset;
    digest = fnv_bytes(digest, rgba.data(), rgba.size());
    digest = fnv_bytes(digest, tex.data(), std::min<std::size_t>(tex.size(), 256u));

    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex = "0x";
    for (int b = 15; b >= 0; --b) {
        hex.push_back(kHex[(digest >> (b * 4)) & 0xFu]);
    }
    const bool all_ok = roundtrip_ok && reject_ok && trilinear_ok && apply_ok && synth_ok;
    std::string out;
    out.reserve(288u);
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
    out += ",\"synth_ok\":";
    out += (synth_ok ? "true" : "false");
    out += ",\"digest\":\"";
    out += hex;
    out += "\"}";
    return out;
}

} // namespace captain
