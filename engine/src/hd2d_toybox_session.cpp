#include "captain/hd2d_toybox_session.hpp"

#include "captain/hd2d_gl_postprocess.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <utility>

namespace captain {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr std::uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

float clampf(float v, float lo, float hi) noexcept {
    if (!std::isfinite(v)) {
        return lo;
    }
    return std::max(lo, std::min(hi, v));
}

std::uint8_t clamp_u8(int v) noexcept {
    if (v <= 0) {
        return 0u;
    }
    if (v >= 255) {
        return 255u;
    }
    return static_cast<std::uint8_t>(v);
}

std::uint8_t float_to_u8(float v) noexcept {
    return clamp_u8(static_cast<int>(std::lround(clampf(v, 0.0f, 1.0f) * 255.0f)));
}

std::uint32_t xorshift32(std::uint32_t& s) noexcept {
    if (s == 0u) {
        s = 0x2468ACE1u;
    }
    s ^= s << 13u;
    s ^= s >> 17u;
    s ^= s << 5u;
    return s;
}

std::uint64_t fnv_bytes(std::uint64_t h, const void* ptr, std::size_t n) noexcept {
    const auto* bytes = static_cast<const unsigned char*>(ptr);
    for (std::size_t i = 0u; i < n; ++i) {
        h ^= static_cast<std::uint64_t>(bytes[i]);
        h *= kFnvPrime;
    }
    return h;
}

// ---------------------------------------------------------------------------
// Minimal built-in synthetic pixel-art test sprites (0=transparent, 1..5 palette)
// Strictly placeholder sandbox silhouettes so users/artists can hot-swap custom PNGs.
// ---------------------------------------------------------------------------
constexpr std::uint32_t kSynStrikerW = 12u;
constexpr std::uint32_t kSynStrikerH = 16u;
constexpr std::array<std::uint8_t, kSynStrikerW * kSynStrikerH> kSynStrikerRows = {
    0,0,0,0,1,1,1,1,0,0,0,0,
    0,0,0,1,1,1,1,1,1,0,0,0,
    0,0,0,1,2,2,2,1,0,0,0,0,
    0,0,0,2,2,5,2,2,0,0,0,0,
    0,0,0,0,2,2,2,0,0,0,0,0,
    0,0,3,3,3,3,3,3,3,0,0,0,
    0,3,3,3,4,3,4,3,3,3,0,0,
    0,2,2,3,3,3,3,3,2,2,0,0,
    0,0,0,3,3,3,3,3,0,0,0,0,
    0,0,0,4,4,4,4,4,0,0,0,0,
    0,0,0,4,4,0,4,4,0,0,0,0,
    0,0,0,2,2,0,2,2,0,0,0,0,
    0,0,3,3,0,0,0,3,3,0,0,0,
    0,0,3,3,0,0,0,3,3,0,0,0,
    0,5,5,5,0,0,0,5,5,5,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0
};

constexpr std::uint32_t kSynBallW = 8u;
constexpr std::uint32_t kSynBallH = 8u;
constexpr std::array<std::uint8_t, kSynBallW * kSynBallH> kSynBallRows = {
    0,0,4,4,4,4,0,0,
    0,4,5,4,4,5,4,0,
    4,4,4,5,5,4,4,4,
    4,5,4,5,5,4,5,4,
    4,4,5,4,4,5,4,4,
    4,4,4,5,5,4,4,4,
    0,4,4,4,4,4,4,0,
    0,0,4,4,4,4,0,0
};

void synthetic_palette_rgba(
    std::uint8_t idx,
    std::uint8_t kit_variant,
    bool classic_flat,
    std::uint8_t out_rgba[4]) noexcept {
    if (idx == 0u) {
        out_rgba[0] = 0u;
        out_rgba[1] = 0u;
        out_rgba[2] = 0u;
        out_rgba[3] = 0u;
        return;
    }
    const bool defender_variant = (kit_variant == 1u);
    const bool keeper_variant = (kit_variant == 2u);
    switch (idx) {
    case 1u: // Hair / cap
        out_rgba[0] = keeper_variant ? 22u : (defender_variant ? 40u : 56u);
        out_rgba[1] = keeper_variant ? 48u : (defender_variant ? 36u : 32u);
        out_rgba[2] = keeper_variant ? 64u : (defender_variant ? 44u : 24u);
        break;
    case 2u: // Skin
        out_rgba[0] = 248u;
        out_rgba[1] = 204u;
        out_rgba[2] = 160u;
        break;
    case 3u: // Jersey / socks
        out_rgba[0] = keeper_variant ? 240u : (defender_variant ? 216u : 32u);
        out_rgba[1] = keeper_variant ? 184u : (defender_variant ? 48u : 124u);
        out_rgba[2] = keeper_variant ? 36u : (defender_variant ? 52u : 236u);
        break;
    case 4u: // White / shorts / trim
        out_rgba[0] = keeper_variant ? 32u : (classic_flat ? 248u : 244u);
        out_rgba[1] = keeper_variant ? 44u : (classic_flat ? 248u : 246u);
        out_rgba[2] = keeper_variant ? 72u : 252u;
        break;
    default: // Boots / gloves / dark trim
        out_rgba[0] = keeper_variant ? 244u : 24u;
        out_rgba[1] = keeper_variant ? 248u : 28u;
        out_rgba[2] = keeper_variant ? 252u : 38u;
        break;
    }
    out_rgba[3] = 255u;
}

// Minimal JSON tokenizer/parser tailored specifically for Hd2dToyboxLookSpec.
struct JsonCursor {
    std::string_view src{};
    std::size_t pos = 0u;

    void skip_ws() noexcept {
        while (pos < src.size() &&
               (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\r' || src[pos] == '\n')) {
            ++pos;
        }
    }
    bool eof() const noexcept { return pos >= src.size(); }
    char peek() const noexcept { return eof() ? '\0' : src[pos]; }
    bool consume(char ch) noexcept {
        skip_ws();
        if (pos < src.size() && src[pos] == ch) {
            ++pos;
            return true;
        }
        return false;
    }
};

bool parse_json_string(JsonCursor& c, std::string& out) {
    c.skip_ws();
    if (c.peek() != '"') {
        return false;
    }
    ++c.pos;
    std::string val;
    while (!c.eof()) {
        const char ch = c.src[c.pos++];
        if (ch == '"') {
            out = std::move(val);
            return true;
        }
        if (static_cast<unsigned char>(ch) < 0x20u) {
            return false;
        }
        if (ch == '\\') {
            if (c.eof()) {
                return false;
            }
            const char esc = c.src[c.pos++];
            switch (esc) {
            case '"': val.push_back('"'); break;
            case '\\': val.push_back('\\'); break;
            case '/': val.push_back('/'); break;
            case 'b': val.push_back('\b'); break;
            case 'f': val.push_back('\f'); break;
            case 'n': val.push_back('\n'); break;
            case 'r': val.push_back('\r'); break;
            case 't': val.push_back('\t'); break;
            default: return false;
            }
        } else {
            val.push_back(ch);
        }
    }
    return false;
}

bool parse_json_bool(JsonCursor& c, bool& out) noexcept {
    c.skip_ws();
    if (c.src.substr(c.pos).rfind("true", 0u) == 0u) {
        c.pos += 4u;
        out = true;
        return true;
    }
    if (c.src.substr(c.pos).rfind("false", 0u) == 0u) {
        c.pos += 5u;
        out = false;
        return true;
    }
    return false;
}

bool parse_json_float(JsonCursor& c, float& out) noexcept {
    c.skip_ws();
    const std::size_t start = c.pos;
    while (c.pos < c.src.size()) {
        const char ch = c.src[c.pos];
        const bool ok = (ch >= '0' && ch <= '9') || ch == '-' || ch == '+' ||
                        ch == '.' || ch == 'e' || ch == 'E';
        if (!ok) {
            break;
        }
        ++c.pos;
    }
    if (c.pos == start || (c.pos - start) > 64u) {
        return false;
    }
    std::array<char, 65> buf{};
    std::memcpy(buf.data(), c.src.data() + start, c.pos - start);
    buf[c.pos - start] = '\0';
    char* end = nullptr;
    const float parsed = std::strtof(buf.data(), &end);
    if (end != buf.data() + (c.pos - start) || !std::isfinite(parsed)) {
        return false;
    }
    out = parsed;
    return true;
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

void append_json_float(std::string& out, const char* key, float val, bool trailing_comma) {
    char buf[96]{};
    std::snprintf(buf, sizeof(buf), "\"%s\":%.4f%s", key, static_cast<double>(val), trailing_comma ? "," : "");
    out += buf;
}

void append_json_bool(std::string& out, const char* key, bool val, bool trailing_comma) {
    out.push_back('"');
    out += key;
    out += "\":";
    out += (val ? "true" : "false");
    if (trailing_comma) {
        out.push_back(',');
    }
}

bool iequals_ascii_sv(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < a.size(); ++i) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') { ca = static_cast<char>(ca - 'A' + 'a'); }
        if (cb >= 'A' && cb <= 'Z') { cb = static_cast<char>(cb - 'A' + 'a'); }
        if (ca != cb) {
            return false;
        }
    }
    return true;
}

bool contains_ci_substr(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty() || haystack.size() < needle.size()) {
        return false;
    }
    for (std::size_t i = 0u; i + needle.size() <= haystack.size(); ++i) {
        if (iequals_ascii_sv(haystack.substr(i, needle.size()), needle)) {
            return true;
        }
    }
    return false;
}

bool path_component_eq_local(const std::filesystem::path& a, const std::filesystem::path& b) noexcept {
    const std::string sa = a.u8string();
    const std::string sb = b.u8string();
#ifdef _WIN32
    return iequals_ascii_sv(sa, sb);
#else
    return sa == sb;
#endif
}

std::vector<std::filesystem::path> normalized_path_parts(const std::filesystem::path& p) {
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

bool is_path_within_dir(const std::filesystem::path& child, const std::filesystem::path& parent) {
    const auto p_parts = normalized_path_parts(parent);
    const auto c_parts = normalized_path_parts(child);
    if (p_parts.empty() || c_parts.size() < p_parts.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < p_parts.size(); ++i) {
        if (!path_component_eq_local(c_parts[i], p_parts[i])) {
            return false;
        }
    }
    return true;
}

bool has_git_ancestor_dir(const std::filesystem::path& start_dir) noexcept {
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

bool has_symlink_component_path(const std::filesystem::path& abs_path) noexcept {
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

std::string_view trim_sv_local(std::string_view s) noexcept {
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

void append_xml_escaped(std::string& out, std::string_view sv) {
    for (const char ch : sv) {
        switch (ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out.push_back(ch); break;
        }
    }
}

bool parse_cdl_triplet_sv(
    std::string_view text,
    std::array<float, 3>& out_vals,
    bool has_min,
    float min_val,
    std::string_view field_name,
    std::string* err) {
    const std::string_view trimmed = trim_sv_local(text);
    if (trimmed.empty()) {
        if (err != nullptr) { *err = std::string("Missing ASC-CDL ") + std::string(field_name); }
        return false;
    }
    std::array<float, 3> parsed{};
    std::size_t count = 0u;
    std::size_t i = 0u;
    while (i < trimmed.size()) {
        while (i < trimmed.size() &&
               (trimmed[i] == ' ' || trimmed[i] == '\t' || trimmed[i] == '\r' || trimmed[i] == '\n')) {
            ++i;
        }
        if (i >= trimmed.size()) {
            break;
        }
        const std::size_t start = i;
        while (i < trimmed.size() &&
               trimmed[i] != ' ' && trimmed[i] != '\t' && trimmed[i] != '\r' && trimmed[i] != '\n') {
            ++i;
        }
        const std::string_view tok = trimmed.substr(start, i - start);
        if (count >= 3u || tok.size() > 64u) {
            if (err != nullptr) { *err = std::string("Malformed ASC-CDL ") + std::string(field_name) + " triplet"; }
            return false;
        }
        std::array<char, 65> buf{};
        std::memcpy(buf.data(), tok.data(), tok.size());
        buf[tok.size()] = '\0';
        char* end = nullptr;
        const float v = std::strtof(buf.data(), &end);
        if (end != buf.data() + tok.size() || !std::isfinite(v) || (has_min && v < min_val)) {
            if (err != nullptr) { *err = std::string("Invalid ASC-CDL ") + std::string(field_name) + " value"; }
            return false;
        }
        parsed[count++] = v;
    }
    if (count != 3u) {
        if (err != nullptr) { *err = std::string("ASC-CDL ") + std::string(field_name) + " must contain 3 floats"; }
        return false;
    }
    out_vals = parsed;
    return true;
}

bool parse_cdl_scalar_sv(std::string_view text, float& out_val, std::string* err) {
    const std::string_view trimmed = trim_sv_local(text);
    if (trimmed.empty() || trimmed.size() > 64u) {
        if (err != nullptr) { *err = "Missing or invalid ASC-CDL Saturation"; }
        return false;
    }
    std::array<char, 65> buf{};
    std::memcpy(buf.data(), trimmed.data(), trimmed.size());
    buf[trimmed.size()] = '\0';
    char* end = nullptr;
    const float v = std::strtof(buf.data(), &end);
    if (end != buf.data() + trimmed.size() || !std::isfinite(v) || v < 0.0f) {
        if (err != nullptr) { *err = "Invalid ASC-CDL Saturation value"; }
        return false;
    }
    out_val = v;
    return true;
}

bool extract_xml_element_inner(
    std::string_view xml,
    std::string_view tag_name,
    std::string_view& out_inner,
    std::string_view* out_attrs = nullptr) noexcept {
    std::size_t pos = 0u;
    while (pos < xml.size()) {
        const std::size_t open = xml.find('<', pos);
        if (open == std::string_view::npos) {
            return false;
        }
        if (open + 1u + tag_name.size() <= xml.size() &&
            xml.substr(open + 1u, tag_name.size()) == tag_name) {
            const char after = (open + 1u + tag_name.size() < xml.size())
                ? xml[open + 1u + tag_name.size()]
                : '\0';
            if (after == '>' || after == ' ' || after == '\t' || after == '\r' || after == '\n') {
                const std::size_t tag_end = xml.find('>', open + 1u + tag_name.size());
                if (tag_end == std::string_view::npos) {
                    return false;
                }
                if (tag_end > open && xml[tag_end - 1u] == '/') {
                    return false;
                }
                if (out_attrs != nullptr) {
                    *out_attrs = xml.substr(open + 1u + tag_name.size(), tag_end - (open + 1u + tag_name.size()));
                }
                std::string close_pat = "</";
                close_pat.append(tag_name);
                close_pat.push_back('>');
                const std::size_t close_pos = xml.find(close_pat, tag_end + 1u);
                if (close_pos == std::string_view::npos) {
                    return false;
                }
                out_inner = xml.substr(tag_end + 1u, close_pos - (tag_end + 1u));
                return true;
            }
        }
        pos = open + 1u;
    }
    return false;
}

bool write_bytes_atomic_file(
    const std::filesystem::path& target,
    std::string_view content,
    std::string* error_out) {
    std::error_code ec;
    std::filesystem::path tmp = target;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error_out != nullptr) { *error_out = "Unable to open temp file for writing: " + tmp.u8string(); }
            return false;
        }
        if (!content.empty()) {
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
        }
        out.flush();
        if (!out.good()) {
            out.close();
            std::filesystem::remove(tmp, ec);
            if (error_out != nullptr) { *error_out = "Failed writing temp file bytes: " + tmp.u8string(); }
            return false;
        }
    }
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::error_code rm_ec;
        std::filesystem::remove(target, rm_ec);
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            std::filesystem::remove(tmp, rm_ec);
            if (error_out != nullptr) { *error_out = "Failed committing atomic file: " + target.u8string(); }
            return false;
        }
    }
    return true;
}

bool read_utf8_file_bounded(
    const std::filesystem::path& p,
    std::size_t max_bytes,
    std::string& out_text,
    std::string* error_out) {
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::symlink_status(p, ec);
    if (ec || std::filesystem::is_symlink(st) || !std::filesystem::is_regular_file(p, ec)) {
        if (error_out != nullptr) { *error_out = "Missing or non-regular file: " + p.u8string(); }
        return false;
    }
    const auto sz = std::filesystem::file_size(p, ec);
    if (ec || sz == 0u || sz > max_bytes) {
        if (error_out != nullptr) { *error_out = "Invalid file size: " + p.u8string(); }
        return false;
    }
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        if (error_out != nullptr) { *error_out = "Unable to open file: " + p.u8string(); }
        return false;
    }
    out_text.assign(static_cast<std::size_t>(sz), '\0');
    if (!in.read(out_text.data(), static_cast<std::streamsize>(sz))) {
        if (error_out != nullptr) { *error_out = "Failed reading file: " + p.u8string(); }
        return false;
    }
    return true;
}

void set_err(std::string* err, std::string_view msg) {
    if (err != nullptr) {
        *err = std::string(msg);
    }
}

bool write_bmp_atomic_file(
    const std::filesystem::path& target,
    std::uint32_t width,
    std::uint32_t height,
    const std::uint8_t* rgba,
    std::string* error_out) {
    std::error_code ec;
    std::filesystem::path tmp = target;
    tmp += ".tmp";
    if (!write_hd2d_toybox_bmp_file(tmp.u8string(), width, height, rgba, error_out)) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::error_code rm_ec;
        std::filesystem::remove(target, rm_ec);
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            std::filesystem::remove(tmp, rm_ec);
            set_err(error_out, "Failed committing atomic BMP file: " + target.u8string());
            return false;
        }
    }
    return true;
}

const char* weather_mood_display_label(Hd2dToyboxWeatherMood mood) noexcept {
    switch (mood) {
    case Hd2dToyboxWeatherMood::clear_day: return "Afternoon Stadium";
    case Hd2dToyboxWeatherMood::golden_sunset: return "Golden Sunset";
    case Hd2dToyboxWeatherMood::night_floodlight: return "Championship Night";
    case Hd2dToyboxWeatherMood::rain_derby: return "Rain Derby";
    case Hd2dToyboxWeatherMood::snow: return "Winter Snow";
    default: return "Afternoon Stadium";
    }
}

std::string hex_u64_local(std::uint64_t v) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string s = "0x";
    for (int b = 15; b >= 0; --b) {
        s.push_back(kHex[(v >> (b * 4)) & 0xFu]);
    }
    return s;
}

void append_keyframe_json(std::string& out, const CameraKeyframe& kf) {
    char buf[280]{};
    const int n = std::snprintf(
        buf,
        sizeof(buf),
        "{\"tilt_deg\":%.4f,\"fov_deg\":%.4f,\"camera_height\":%.4f,\"zoom\":%.4f,"
        "\"focal_distance\":%.4f,\"aperture_blur\":%.4f,\"bloom_intensity\":%.4f}",
        static_cast<double>(kf.tilt_deg),
        static_cast<double>(kf.fov_deg),
        static_cast<double>(kf.camera_height),
        static_cast<double>(kf.zoom),
        static_cast<double>(kf.focal_distance),
        static_cast<double>(kf.aperture_blur),
        static_cast<double>(kf.bloom_intensity));
    if (n > 0 && static_cast<std::size_t>(n) < sizeof(buf)) {
        out.append(buf, static_cast<std::size_t>(n));
    }
}

struct PitchProj {
    std::size_t stride_w = 0u;
    std::size_t vp_x0 = 0u;
    std::size_t w = 0u;
    std::size_t h = 0u;
    std::size_t horizon_y = 0u;
    float eff_zoom = 1.0f;
    float scale_basis = 1.0f;
    float pan_x = 0.0f;
    float pitch_zoom = 1.0f;
    bool classic_flat = false;

    float ground_depth(float ground_v) const noexcept {
        return clampf(1.0f - ground_v * 0.78f, 0.15f, 0.90f);
    }

    float scale_at_v(float ground_v) const noexcept {
        const float persp = classic_flat ? 1.0f : (0.42f + ground_v * 0.68f) * eff_zoom;
        return std::max(0.35f, persp * scale_basis);
    }

    void project(float world_x, float ground_v, float height_px, int& out_px, int& out_py) const noexcept {
        const float base_div = classic_flat ? 1.0f : (0.35f + ground_v * 0.95f) / eff_zoom;
        const float proj_div = base_div * pitch_zoom;
        const float vx = ((world_x + pan_x) - 0.5f) * std::max(0.20f, proj_div) + 0.5f;
        const float ground_span = static_cast<float>(std::max<std::size_t>(1u, h - horizon_y));
        const float base_y = static_cast<float>(horizon_y) + ground_v * ground_span;
        out_px = static_cast<int>(vp_x0) + static_cast<int>(std::lround(vx * static_cast<float>(w)));
        out_py = static_cast<int>(std::lround(base_y - height_px * scale_at_v(ground_v)));
    }
};

void blend_pixel_depth(
    std::vector<std::uint8_t>& rgba,
    std::vector<float>& depth_buf,
    const PitchProj& proj,
    int px,
    int py,
    float depth,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    float alpha) noexcept {
    if (px < static_cast<int>(proj.vp_x0) || py < 0 ||
        px >= static_cast<int>(proj.vp_x0 + proj.w) || py >= static_cast<int>(proj.h)) {
        return;
    }
    const std::size_t di = static_cast<std::size_t>(py) * proj.stride_w + static_cast<std::size_t>(px);
    if (depth > depth_buf[di] + 0.03f) {
        return;
    }
    const float a = clampf(alpha, 0.0f, 1.0f);
    const std::size_t pi = di * 4u;
    if (a >= 0.999f) {
        rgba[pi + 0u] = r;
        rgba[pi + 1u] = g;
        rgba[pi + 2u] = b;
        depth_buf[di] = std::min(depth_buf[di], depth);
    } else {
        rgba[pi + 0u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(rgba[pi + 0u]) * (1.0f - a) + static_cast<float>(r) * a)));
        rgba[pi + 1u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(rgba[pi + 1u]) * (1.0f - a) + static_cast<float>(g) * a)));
        rgba[pi + 2u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(rgba[pi + 2u]) * (1.0f - a) + static_cast<float>(b) * a)));
        if (a >= 0.55f) {
            depth_buf[di] = std::min(depth_buf[di], depth);
        }
    }
}

void draw_line_depth(
    std::vector<std::uint8_t>& rgba,
    std::vector<float>& depth_buf,
    const PitchProj& proj,
    int x0,
    int y0,
    int x1,
    int y1,
    float depth0,
    float depth1,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    float alpha,
    int half_thick) noexcept {
    const int dx = x1 - x0;
    const int dy = y1 - y0;
    const int steps = std::max(1, std::max(std::abs(dx), std::abs(dy)));
    for (int s = 0; s <= steps; ++s) {
        const float t = static_cast<float>(s) / static_cast<float>(steps);
        const int cx = static_cast<int>(std::lround(static_cast<float>(x0) + static_cast<float>(dx) * t));
        const int cy = static_cast<int>(std::lround(static_cast<float>(y0) + static_cast<float>(dy) * t));
        const float d = depth0 + (depth1 - depth0) * t;
        for (int oy = -half_thick; oy <= half_thick; ++oy) {
            for (int ox = -half_thick; ox <= half_thick; ++ox) {
                blend_pixel_depth(rgba, depth_buf, proj, cx + ox, cy + oy, d, r, g, b, alpha);
            }
        }
    }
}

void draw_stadium_goal(
    const PitchProj& proj,
    const Hd2dToyboxLookSpec& spec,
    bool skip_postprocess,
    std::vector<std::uint8_t>& rgba,
    std::vector<float>& depth_buf,
    float goal_x,
    float back_x) noexcept {
    const float v_far = 0.34f;
    const float v_near = 0.68f;
    const float goal_h = 44.0f;
    const float back_h = 39.0f;

    int fx0 = 0, fy0 = 0, fx1 = 0, fy1 = 0;
    int tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0;
    int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    int btx0 = 0, bty0 = 0, btx1 = 0, bty1 = 0;

    proj.project(goal_x, v_far, 0.0f, fx0, fy0);
    proj.project(goal_x, v_near, 0.0f, fx1, fy1);
    proj.project(goal_x, v_far, goal_h, tx0, ty0);
    proj.project(goal_x, v_near, goal_h, tx1, ty1);

    proj.project(back_x, v_far, 0.0f, bx0, by0);
    proj.project(back_x, v_near, 0.0f, bx1, by1);
    proj.project(back_x, v_far, back_h, btx0, bty0);
    proj.project(back_x, v_near, back_h, btx1, bty1);

    const float d_far = proj.ground_depth(v_far);
    const float d_near = proj.ground_depth(v_near);

    // Grounded directional shadow of goal frame on turf in HD-2D mode.
    if (!proj.classic_flat && spec.shadows_enabled && spec.shadow_opacity > 0.01f) {
        const float az_rad = spec.sun_azimuth_deg * (kPi / 180.0f);
        const float el_rad = spec.sun_elevation_deg * (kPi / 180.0f);
        const float sh_len = 0.55f / std::max(0.25f, std::tan(el_rad));
        const float horiz_scale = static_cast<float>(proj.w) / static_cast<float>(std::max<std::size_t>(1u, proj.stride_w));
        const int sdx = static_cast<int>(std::lround(std::cos(az_rad) * sh_len * 20.0f * horiz_scale));
        const int sdy = static_cast<int>(std::lround((std::sin(az_rad) * 0.35f + 0.35f) * sh_len * 10.0f));
        const float sh_a = clampf(spec.shadow_opacity * 0.55f, 0.05f, 0.65f);
        draw_line_depth(rgba, depth_buf, proj, fx0, fy0, fx0 + sdx, fy0 + sdy, d_far + 0.01f, d_far + 0.01f, 12u, 36u, 18u, sh_a, 1);
        draw_line_depth(rgba, depth_buf, proj, fx1, fy1, fx1 + sdx, fy1 + sdy, d_near + 0.01f, d_near + 0.01f, 12u, 36u, 18u, sh_a, 1);
        draw_line_depth(rgba, depth_buf, proj, fx0 + sdx, fy0 + sdy, fx1 + sdx, fy1 + sdy, d_far + 0.01f, d_near + 0.01f, 12u, 36u, 18u, sh_a, 1);
    }

    // Net mesh lines (back face, side wings, and top roof).
    const std::uint8_t net_r = (proj.classic_flat || skip_postprocess) ? 215u : float_to_u8(0.84f * spec.ambient_r);
    const std::uint8_t net_g = (proj.classic_flat || skip_postprocess) ? 220u : float_to_u8(0.88f * spec.ambient_g);
    const std::uint8_t net_b = (proj.classic_flat || skip_postprocess) ? 230u : float_to_u8(0.92f * spec.ambient_b);
    const float net_a = proj.classic_flat ? 0.42f : 0.52f;

    // Horizontal & vertical mesh on back wall
    for (int row = 1; row <= 4; ++row) {
        const float h_frac = static_cast<float>(row) / 5.0f;
        int lx = 0, ly = 0, rx = 0, ry = 0;
        proj.project(back_x, v_far, back_h * h_frac, lx, ly);
        proj.project(back_x, v_near, back_h * h_frac, rx, ry);
        draw_line_depth(rgba, depth_buf, proj, lx, ly, rx, ry, d_far, d_near, net_r, net_g, net_b, net_a, 0);
    }
    for (int col = 1; col <= 7; ++col) {
        const float v = v_far + (v_near - v_far) * (static_cast<float>(col) / 8.0f);
        const float dv = proj.ground_depth(v);
        int gx = 0, gy = 0, ux = 0, uy = 0;
        proj.project(back_x, v, 0.0f, gx, gy);
        proj.project(back_x, v, back_h, ux, uy);
        draw_line_depth(rgba, depth_buf, proj, gx, gy, ux, uy, dv, dv, net_r, net_g, net_b, net_a, 0);
    }
    // Side net wings (far and near)
    for (int side = 0; side < 2; ++side) {
        const float sv = (side == 0) ? v_far : v_near;
        const float sd = (side == 0) ? d_far : d_near;
        for (int row = 1; row <= 4; ++row) {
            const float h_frac = static_cast<float>(row) / 5.0f;
            int p0x = 0, p0y = 0, p1x = 0, p1y = 0;
            proj.project(goal_x, sv, goal_h * h_frac, p0x, p0y);
            proj.project(back_x, sv, back_h * h_frac, p1x, p1y);
            draw_line_depth(rgba, depth_buf, proj, p0x, p0y, p1x, p1y, sd, sd, net_r, net_g, net_b, net_a, 0);
        }
        for (int s = 1; s <= 2; ++s) {
            const float mx = goal_x + (back_x - goal_x) * (static_cast<float>(s) / 3.0f);
            const float mh = goal_h + (back_h - goal_h) * (static_cast<float>(s) / 3.0f);
            int gpx = 0, gpy = 0, upx = 0, upy = 0;
            proj.project(mx, sv, 0.0f, gpx, gpy);
            proj.project(mx, sv, mh, upx, upy);
            draw_line_depth(rgba, depth_buf, proj, gpx, gpy, upx, upy, sd, sd, net_r, net_g, net_b, net_a, 0);
        }
    }
    // Roof net lines
    for (int col = 1; col <= 6; ++col) {
        const float v = v_far + (v_near - v_far) * (static_cast<float>(col) / 7.0f);
        const float dv = proj.ground_depth(v);
        int ux = 0, uy = 0, bux = 0, buy = 0;
        proj.project(goal_x, v, goal_h, ux, uy);
        proj.project(back_x, v, back_h, bux, buy);
        draw_line_depth(rgba, depth_buf, proj, ux, uy, bux, buy, dv, dv, net_r, net_g, net_b, net_a * 0.9f, 0);
    }

    // Rear stanchions + ground base bars
    const std::uint8_t frame_r = (proj.classic_flat || skip_postprocess) ? 245u : float_to_u8(0.95f * spec.ambient_r);
    const std::uint8_t frame_g = (proj.classic_flat || skip_postprocess) ? 245u : float_to_u8(0.96f * spec.ambient_g);
    const std::uint8_t frame_b = (proj.classic_flat || skip_postprocess) ? 248u : float_to_u8(0.98f * spec.ambient_b);
    draw_line_depth(rgba, depth_buf, proj, bx0, by0, btx0, bty0, d_far, d_far, frame_r, frame_g, frame_b, 0.85f, 0);
    draw_line_depth(rgba, depth_buf, proj, bx1, by1, btx1, bty1, d_near, d_near, frame_r, frame_g, frame_b, 0.85f, 0);
    draw_line_depth(rgba, depth_buf, proj, btx0, bty0, btx1, bty1, d_far, d_near, frame_r, frame_g, frame_b, 0.85f, 0);
    draw_line_depth(rgba, depth_buf, proj, fx0, fy0, bx0, by0, d_far, d_far, frame_r, frame_g, frame_b, 0.80f, 0);
    draw_line_depth(rgba, depth_buf, proj, fx1, fy1, bx1, by1, d_near, d_near, frame_r, frame_g, frame_b, 0.80f, 0);
    draw_line_depth(rgba, depth_buf, proj, tx0, ty0, btx0, bty0, d_far, d_far, frame_r, frame_g, frame_b, 0.88f, 0);
    draw_line_depth(rgba, depth_buf, proj, tx1, ty1, btx1, bty1, d_near, d_near, frame_r, frame_g, frame_b, 0.88f, 0);

    // Crisp front goalposts & crossbar
    const int thick = (proj.w >= 480u) ? 1 : 0;
    draw_line_depth(rgba, depth_buf, proj, fx0, fy0, tx0, ty0, d_far, d_far, frame_r, frame_g, frame_b, 1.0f, thick);
    draw_line_depth(rgba, depth_buf, proj, fx1, fy1, tx1, ty1, d_near, d_near, frame_r, frame_g, frame_b, 1.0f, thick);
    draw_line_depth(rgba, depth_buf, proj, tx0, ty0, tx1, ty1, d_far, d_near, frame_r, frame_g, frame_b, 1.0f, thick);
}

void draw_corner_flag(
    const PitchProj& proj,
    const Hd2dToyboxLookSpec& spec,
    bool skip_postprocess,
    std::vector<std::uint8_t>& rgba,
    std::vector<float>& depth_buf,
    float world_x,
    float ground_v,
    float anim_phase,
    int corner_idx,
    bool right_side) noexcept {
    int bx = 0, by = 0, tx = 0, ty = 0;
    proj.project(world_x, ground_v, 0.0f, bx, by);
    proj.project(world_x, ground_v, 18.0f, tx, ty);
    const float d = proj.ground_depth(ground_v);
    const float scale = proj.scale_at_v(ground_v);

    // Grounded flag shadow in HD-2D
    if (!proj.classic_flat && spec.shadows_enabled && spec.shadow_opacity > 0.01f) {
        const float az_rad = spec.sun_azimuth_deg * (kPi / 180.0f);
        const int sdx = static_cast<int>(std::lround(std::cos(az_rad) * 10.0f * scale));
        const int sdy = static_cast<int>(std::lround((std::sin(az_rad) * 0.35f + 0.35f) * 6.0f * scale));
        draw_line_depth(rgba, depth_buf, proj, bx, by, bx + sdx, by + sdy, d + 0.01f, d + 0.01f, 12u, 36u, 18u, spec.shadow_opacity * 0.6f, 0);
    }

    // Pole
    const std::uint8_t pole_r = (proj.classic_flat || skip_postprocess) ? 248u : float_to_u8(0.94f * spec.ambient_r);
    const std::uint8_t pole_g = (proj.classic_flat || skip_postprocess) ? 228u : float_to_u8(0.90f * spec.ambient_g);
    const std::uint8_t pole_b = (proj.classic_flat || skip_postprocess) ? 80u : float_to_u8(0.45f * spec.ambient_b);
    draw_line_depth(rgba, depth_buf, proj, bx, by, tx, ty, d, d, pole_r, pole_g, pole_b, 1.0f, 0);

    // Waving pennant
    const int flag_w = std::max(3, static_cast<int>(std::lround(7.0f * scale)));
    const int flag_h = std::max(2, static_cast<int>(std::lround(4.0f * scale)));
    const int dir = right_side ? -1 : 1;
    const float wave = std::sin(anim_phase * 4.0f * kPi + static_cast<float>(corner_idx) * 1.4f);
    const std::uint8_t fl_r = right_side ? 48u : 228u;
    const std::uint8_t fl_g = right_side ? 140u : 52u;
    const std::uint8_t fl_b = right_side ? 245u : 58u;
    for (int fx = 1; fx <= flag_w; ++fx) {
        const float taper = 1.0f - static_cast<float>(fx - 1) / static_cast<float>(flag_w);
        const int rows = std::max(1, static_cast<int>(std::lround(static_cast<float>(flag_h) * taper)));
        const int wy = static_cast<int>(std::lround(wave * (static_cast<float>(fx) / static_cast<float>(flag_w)) * 1.4f));
        for (int fy = 0; fy < rows; ++fy) {
            blend_pixel_depth(rgba, depth_buf, proj, tx + dir * fx, ty + fy + wy, d, fl_r, fl_g, fl_b, 1.0f);
        }
    }
}

struct CameraMetrics {
    float tilt_norm = 0.0f;
    float horizon_frac = 0.28f;
    float eff_zoom = 1.0f;
    float anim_phase = 0.0f;
    float run_bob = 0.0f;
};

struct SceneCameraView {
    float pan_x = 0.0f;
    float pitch_zoom = 1.0f;
    float horizon_bias = 0.0f;
    float shadow_contrast = 1.0f;
    float flood_boost = 1.0f;
    float spotlight_u = 0.50f;
    float spotlight_v = 0.62f;
    float spotlight_gain = 0.0f;
};

struct SceneActorSpec {
    std::size_t slot = 0u;
    float cx = 0.5f;
    float foot_y = 0.65f;
    float height_px = 0.0f;
    float depth = 0.5f;
    float scale = 2.5f;
    std::uint8_t kit_variant = 0u;
    bool is_ball = false;
    bool flip_x = false;
    bool active = true;
};

struct SceneStage {
    SceneCameraView cam{};
    std::array<SceneActorSpec, 4> actors{};
    bool draw_clash_aura = false;
    bool draw_ball_trail = false;
    float trail_dx = -0.10f;
    float trail_dy = 0.05f;
    bool draw_goal_net_ripple = false;
    bool draw_celebration_confetti = false;
};

SceneCameraView get_scene_camera_view(Hd2dToyboxShowcaseScene scene) noexcept {
    switch (scene) {
    case Hd2dToyboxShowcaseScene::dribble:
        return {0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.50f, 0.66f, 0.0f};
    case Hd2dToyboxShowcaseScene::duel_clash:
        return {0.02f, 1.18f, -0.02f, 1.12f, 1.15f, 0.49f, 0.63f, 0.16f};
    case Hd2dToyboxShowcaseScene::special_shot:
        return {-0.22f, 1.14f, -0.015f, 1.18f, 1.32f, 0.58f, 0.54f, 0.24f};
    case Hd2dToyboxShowcaseScene::keeper_save:
        return {-0.34f, 1.26f, 0.02f, 1.15f, 1.25f, 0.62f, 0.50f, 0.22f};
    case Hd2dToyboxShowcaseScene::goal_celebration:
        return {-0.28f, 1.16f, -0.03f, 1.08f, 1.40f, 0.46f, 0.56f, 0.26f};
    default:
        return {0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.50f, 0.66f, 0.0f};
    }
}

SceneStage build_scene_stage(
    Hd2dToyboxShowcaseScene scene,
    float eff_zoom,
    float anim_phase,
    float run_bob) noexcept {
    SceneStage st{};
    st.cam = get_scene_camera_view(scene);
    const float wave = std::sin(anim_phase * 2.0f * kPi);
    const float abs_wave = std::fabs(wave);

    switch (scene) {
    case Hd2dToyboxShowcaseScene::dribble:
        st.actors = {{
            {1u, 0.67f, 0.53f, 0.0f, 0.62f, 2.5f * eff_zoom, 1u, false, true,  true},
            {0u, 0.46f, 0.69f + run_bob, 0.0f, 0.49f, 3.1f * eff_zoom, 0u, false, false, true},
            {2u, 0.56f, 0.70f, 0.0f, 0.48f, 2.2f * eff_zoom, 0u, true,  false, true},
            {0u, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0u, false, false, false}
        }};
        break;
    case Hd2dToyboxShowcaseScene::duel_clash:
        st.actors = {{
            {1u, 0.74f, 0.48f, 0.0f, 0.70f, 2.1f * eff_zoom, 1u, false, true,  true},
            {1u, 0.59f, 0.68f, 0.0f, 0.45f, 3.4f * eff_zoom, 1u, false, true,  true},
            {0u, 0.39f, 0.71f + run_bob * 0.6f, 0.0f, 0.42f, 3.5f * eff_zoom, 0u, false, false, true},
            {2u, 0.49f, 0.64f, 6.0f + abs_wave * 2.5f, 0.41f, 2.4f * eff_zoom, 0u, true,  false, true}
        }};
        st.draw_clash_aura = true;
        break;
    case Hd2dToyboxShowcaseScene::special_shot:
        st.actors = {{
            {1u, 0.54f, 0.57f, 0.0f, 0.56f, 2.6f * eff_zoom, 1u, false, true,  true},
            {0u, 0.30f, 0.71f + run_bob * 0.4f, 0.0f, 0.46f, 3.3f * eff_zoom, 0u, false, false, true},
            {2u, 0.66f, 0.56f, 18.0f + wave * 3.5f, 0.40f, 2.5f * eff_zoom, 0u, true,  false, true},
            {0u, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0u, false, false, false}
        }};
        st.draw_ball_trail = true;
        st.trail_dx = -0.14f;
        st.trail_dy = 0.05f;
        break;
    case Hd2dToyboxShowcaseScene::keeper_save:
        st.actors = {{
            {1u, 0.68f, 0.58f, 11.0f + abs_wave * 5.0f, 0.54f, 3.1f * eff_zoom, 2u, false, true,  true},
            {2u, 0.56f, 0.52f, 23.0f, 0.45f, 2.4f * eff_zoom, 0u, true,  false, true},
            {0u, 0.25f, 0.78f, 0.0f, 0.34f, 3.4f * eff_zoom, 0u, false, false, true},
            {0u, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0u, false, false, false}
        }};
        st.draw_ball_trail = true;
        st.trail_dx = -0.12f;
        st.trail_dy = 0.08f;
        break;
    case Hd2dToyboxShowcaseScene::goal_celebration:
        st.actors = {{
            {1u, 0.59f, 0.54f, 0.0f, 0.64f, 2.4f * eff_zoom, 1u, false, true,  true},
            {2u, 0.80f, 0.53f, 4.0f + abs_wave * 2.0f, 0.60f, 2.1f * eff_zoom, 0u, true,  false, true},
            {0u, 0.43f, 0.67f, 12.0f * abs_wave, 0.43f, 3.4f * eff_zoom, 0u, false, false, true},
            {0u, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0u, false, false, false}
        }};
        st.draw_goal_net_ripple = true;
        st.draw_celebration_confetti = true;
        break;
    }
    return st;
}

CameraMetrics compute_camera_metrics(
    const Hd2dToyboxLookSpec& spec,
    std::uint32_t frame_index,
    bool classic_flat,
    Hd2dToyboxShowcaseScene scene = Hd2dToyboxShowcaseScene::dribble) noexcept {
    const SceneCameraView cv = get_scene_camera_view(scene);
    CameraMetrics m{};
    m.tilt_norm = classic_flat ? 0.0f : clampf(spec.tilt_deg / 45.0f, 0.0f, 1.0f);
    m.horizon_frac = classic_flat
        ? 0.28f
        : clampf(0.18f + m.tilt_norm * 0.16f - (spec.camera_height - 1.25f) * 0.06f + cv.horizon_bias, 0.12f, 0.42f);
    const float fov_scale = classic_flat ? 1.0f : (42.0f / clampf(spec.fov_deg, 25.0f, 75.0f));
    m.eff_zoom = classic_flat ? 1.0f : clampf(spec.zoom, 0.5f, 2.0f) * fov_scale;
    m.anim_phase = static_cast<float>(frame_index % 180u) / 180.0f;
    m.run_bob = std::sin(m.anim_phase * 2.0f * kPi) * 0.008f;
    return m;
}

void apply_depth_heatmap_overlay(
    const Hd2dToyboxLookSpec& spec,
    std::size_t w,
    std::size_t h,
    const std::vector<float>& depth_buf,
    std::vector<std::uint8_t>& rgba) noexcept {
    if (w == 0u || h == 0u || depth_buf.size() < w * h || rgba.size() < w * h * 4u) {
        return;
    }
    const float focal = clampf(spec.focal_distance, 0.0f, 1.0f);
    const float near_fall = std::max(0.02f, spec.near_falloff);
    const float far_fall = std::max(0.02f, spec.far_falloff);
    const float deadzone = clampf(0.032f + 0.045f * std::min(near_fall, far_fall), 0.032f, 0.060f);
    const float aperture_vis = 0.65f + 0.35f * clampf(spec.aperture_blur, 0.0f, 1.0f);
    const float dof_dim = spec.dof_enabled ? 1.0f : 0.72f;

    for (std::size_t y = 0u; y < h; ++y) {
        const bool grid_y = spec.show_pixel_grid && ((y % 3u) == 0u);
        for (std::size_t x = 0u; x < w; ++x) {
            const std::size_t di = y * w + x;
            const std::size_t pi = di * 4u;
            const float sr = static_cast<float>(rgba[pi + 0u]) / 255.0f;
            const float sg = static_cast<float>(rgba[pi + 1u]) / 255.0f;
            const float sb = static_cast<float>(rgba[pi + 2u]) / 255.0f;
            const float lum = clampf(0.2126f * sr + 0.7152f * sg + 0.0722f * sb, 0.0f, 1.0f);
            const float base_lum = 0.14f + lum * 0.74f;

            const float depth = clampf(depth_buf[di], 0.0f, 1.0f);
            const float dist = depth - focal;
            const float abs_dist = std::fabs(dist);

            float heat_r = 0.0f;
            float heat_g = 0.0f;
            float heat_b = 0.0f;
            float alpha = 0.60f;
            if (abs_dist <= deadzone) {
                const float band_edge = 1.0f - (abs_dist / deadzone);
                const float center_boost = (abs_dist <= 0.008f) ? 0.14f : 0.0f;
                heat_r = 0.08f + center_boost;
                heat_g = 0.88f + 0.12f * band_edge;
                heat_b = 0.46f + 0.16f * band_edge;
                alpha = spec.dof_enabled ? 0.66f : 0.48f;
            } else if (dist < 0.0f) {
                const float t = clampf((-dist - deadzone) / near_fall, 0.0f, 1.0f);
                heat_r = 0.96f;
                heat_g = 0.68f - 0.50f * t;
                heat_b = 0.12f + 0.04f * (1.0f - t);
                alpha = (0.56f + 0.20f * t) * aperture_vis * dof_dim;
            } else {
                const float t = clampf((dist - deadzone) / far_fall, 0.0f, 1.0f);
                heat_r = 0.12f - 0.04f * t;
                heat_g = 0.82f - 0.50f * t;
                heat_b = 0.96f - 0.06f * t;
                alpha = (0.56f + 0.20f * t) * aperture_vis * dof_dim;
            }

            float out_r = base_lum * (1.0f - alpha) + heat_r * alpha;
            float out_g = base_lum * (1.0f - alpha) + heat_g * alpha;
            float out_b = base_lum * (1.0f - alpha) + heat_b * alpha;

            if (spec.show_pixel_grid) {
                const bool grid_x = (x % 3u) == 0u;
                if (grid_x || grid_y) {
                    const float atten = (grid_x && grid_y) ? 0.80f : 0.88f;
                    out_r *= atten;
                    out_g *= atten;
                    out_b *= atten;
                }
            }

            rgba[pi + 0u] = float_to_u8(out_r);
            rgba[pi + 1u] = float_to_u8(out_g);
            rgba[pi + 2u] = float_to_u8(out_b);
            rgba[pi + 3u] = 255u;
        }
    }
}

} // namespace

std::string_view to_string(Hd2dToyboxWeatherMood mood) noexcept {
    switch (mood) {
    case Hd2dToyboxWeatherMood::clear_day: return "clear_day";
    case Hd2dToyboxWeatherMood::golden_sunset: return "golden_sunset";
    case Hd2dToyboxWeatherMood::night_floodlight: return "night_floodlight";
    case Hd2dToyboxWeatherMood::rain_derby: return "rain_derby";
    case Hd2dToyboxWeatherMood::snow: return "snow";
    default: return "clear_day";
    }
}

std::string_view to_weather_tod_string(Hd2dToyboxWeatherMood mood) noexcept {
    switch (mood) {
    case Hd2dToyboxWeatherMood::clear_day: return "afternoon";
    case Hd2dToyboxWeatherMood::golden_sunset: return "sunset";
    case Hd2dToyboxWeatherMood::night_floodlight: return "night";
    case Hd2dToyboxWeatherMood::rain_derby: return "rain";
    case Hd2dToyboxWeatherMood::snow: return "snow";
    default: return "afternoon";
    }
}

std::string_view to_string(Hd2dToyboxTextureTier tier) noexcept {
    switch (tier) {
    case Hd2dToyboxTextureTier::classic_1x: return "classic_1x";
    case Hd2dToyboxTextureTier::detailed_2x: return "detailed_2x";
    case Hd2dToyboxTextureTier::hybrid: return "hybrid";
    default: return "classic_1x";
    }
}

std::string_view to_string(Hd2dToyboxCompareMode mode) noexcept {
    switch (mode) {
    case Hd2dToyboxCompareMode::slot_a: return "slot_a";
    case Hd2dToyboxCompareMode::slot_b: return "slot_b";
    case Hd2dToyboxCompareMode::classic_original: return "classic_original";
    case Hd2dToyboxCompareMode::split_wipe: return "split_wipe";
    case Hd2dToyboxCompareMode::depth_map: return "depth_map";
    case Hd2dToyboxCompareMode::side_by_side: return "side_by_side";
    default: return "slot_a";
    }
}

std::string_view to_string(Hd2dToyboxBurstKind kind) noexcept {
    switch (kind) {
    case Hd2dToyboxBurstKind::turf_dust: return "turf_dust";
    case Hd2dToyboxBurstKind::kick_spark: return "kick_spark";
    case Hd2dToyboxBurstKind::rain_splash: return "rain_splash";
    case Hd2dToyboxBurstKind::snow_flake: return "snow_flake";
    default: return "turf_dust";
    }
}

std::string_view to_string(Hd2dToyboxBackend backend) noexcept {
    switch (backend) {
    case Hd2dToyboxBackend::auto_detect: return "auto";
    case Hd2dToyboxBackend::cpu: return "cpu";
    case Hd2dToyboxBackend::gl33: return "gl33";
    default: return "cpu";
    }
}

std::string_view to_string(Hd2dToyboxShowcaseScene scene) noexcept {
    switch (scene) {
    case Hd2dToyboxShowcaseScene::dribble: return "dribble";
    case Hd2dToyboxShowcaseScene::duel_clash: return "duel_clash";
    case Hd2dToyboxShowcaseScene::special_shot: return "special_shot";
    case Hd2dToyboxShowcaseScene::keeper_save: return "keeper_save";
    case Hd2dToyboxShowcaseScene::goal_celebration: return "goal_celebration";
    default: return "dribble";
    }
}

bool parse_hd2d_toybox_weather_mood(std::string_view name, Hd2dToyboxWeatherMood& out) noexcept {
    if (name == "clear_day" || name == "afternoon") { out = Hd2dToyboxWeatherMood::clear_day; return true; }
    if (name == "golden_sunset" || name == "sunset") { out = Hd2dToyboxWeatherMood::golden_sunset; return true; }
    if (name == "night_floodlight" || name == "night") { out = Hd2dToyboxWeatherMood::night_floodlight; return true; }
    if (name == "rain_derby" || name == "rain") { out = Hd2dToyboxWeatherMood::rain_derby; return true; }
    if (name == "snow" || name == "snow_match" || name == "snow_derby") { out = Hd2dToyboxWeatherMood::snow; return true; }
    return false;
}

bool parse_hd2d_toybox_texture_tier(std::string_view name, Hd2dToyboxTextureTier& out) noexcept {
    if (name == "classic_1x") { out = Hd2dToyboxTextureTier::classic_1x; return true; }
    if (name == "detailed_2x") { out = Hd2dToyboxTextureTier::detailed_2x; return true; }
    if (name == "hybrid") { out = Hd2dToyboxTextureTier::hybrid; return true; }
    return false;
}

bool parse_hd2d_toybox_compare_mode(std::string_view name, Hd2dToyboxCompareMode& out) noexcept {
    if (name == "slot_a" || name == "a") { out = Hd2dToyboxCompareMode::slot_a; return true; }
    if (name == "slot_b" || name == "b") { out = Hd2dToyboxCompareMode::slot_b; return true; }
    if (name == "classic_original" || name == "original") { out = Hd2dToyboxCompareMode::classic_original; return true; }
    if (name == "split_wipe" || name == "split") { out = Hd2dToyboxCompareMode::split_wipe; return true; }
    if (name == "depth_map" || name == "depth") { out = Hd2dToyboxCompareMode::depth_map; return true; }
    if (name == "side_by_side" || name == "sbs") { out = Hd2dToyboxCompareMode::side_by_side; return true; }
    return false;
}

bool parse_hd2d_toybox_burst_kind(std::string_view name, Hd2dToyboxBurstKind& out) noexcept {
    if (name == "turf_dust" || name == "dust") { out = Hd2dToyboxBurstKind::turf_dust; return true; }
    if (name == "kick_spark" || name == "spark") { out = Hd2dToyboxBurstKind::kick_spark; return true; }
    if (name == "rain_splash" || name == "rain") { out = Hd2dToyboxBurstKind::rain_splash; return true; }
    if (name == "snow_flake" || name == "snow") { out = Hd2dToyboxBurstKind::snow_flake; return true; }
    return false;
}

bool parse_hd2d_toybox_backend(std::string_view name, Hd2dToyboxBackend& out) noexcept {
    if (name == "auto") { out = Hd2dToyboxBackend::auto_detect; return true; }
    if (name == "cpu") { out = Hd2dToyboxBackend::cpu; return true; }
    if (name == "gl33") { out = Hd2dToyboxBackend::gl33; return true; }
    return false;
}

bool parse_hd2d_toybox_showcase_scene(std::string_view name, Hd2dToyboxShowcaseScene& out) noexcept {
    if (name == "dribble") { out = Hd2dToyboxShowcaseScene::dribble; return true; }
    if (name == "duel_clash") { out = Hd2dToyboxShowcaseScene::duel_clash; return true; }
    if (name == "special_shot") { out = Hd2dToyboxShowcaseScene::special_shot; return true; }
    if (name == "keeper_save") { out = Hd2dToyboxShowcaseScene::keeper_save; return true; }
    if (name == "goal_celebration") { out = Hd2dToyboxShowcaseScene::goal_celebration; return true; }
    return false;
}

std::string serialize_hd2d_toybox_scenes_json() {
    struct SceneMeta {
        Hd2dToyboxShowcaseScene scene;
        const char* label;
        const char* pitch_zone;
        float recommended_focal;
    };
    static constexpr std::array<SceneMeta, 5> kMeta = {{
        {Hd2dToyboxShowcaseScene::dribble, "Midfield Dribble", "midfield", 0.49f},
        {Hd2dToyboxShowcaseScene::duel_clash, "Midfield Duel Clash", "center_circle", 0.42f},
        {Hd2dToyboxShowcaseScene::special_shot, "Special Shot Wind-Up", "penalty_arc", 0.44f},
        {Hd2dToyboxShowcaseScene::keeper_save, "Keeper Save Dive", "goal_mouth", 0.54f},
        {Hd2dToyboxShowcaseScene::goal_celebration, "Goal Net Celebration", "corner_net", 0.44f},
    }};
    std::string out;
    out.reserve(640u);
    out += "{\"schema\":\"";
    out += kHd2dToyboxScenesSchema;
    out += "\",\"scenes\":[";
    for (std::size_t i = 0u; i < kMeta.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        char buf[220]{};
        std::snprintf(
            buf,
            sizeof(buf),
            "{\"scene\":\"%s\",\"label\":\"%s\",\"pitch_zone\":\"%s\",\"recommended_focal_distance\":%.2f}",
            std::string(to_string(kMeta[i].scene)).c_str(),
            kMeta[i].label,
            kMeta[i].pitch_zone,
            static_cast<double>(kMeta[i].recommended_focal));
        out += buf;
    }
    out += "]}";
    return out;
}

std::string serialize_hd2d_toybox_weather_moods_json() {
    struct MoodMeta {
        Hd2dToyboxWeatherMood mood;
        const char* label;
    };
    static constexpr std::array<MoodMeta, 5> kMoods = {{
        {Hd2dToyboxWeatherMood::clear_day, "Afternoon Stadium"},
        {Hd2dToyboxWeatherMood::golden_sunset, "Golden Sunset"},
        {Hd2dToyboxWeatherMood::night_floodlight, "Championship Night"},
        {Hd2dToyboxWeatherMood::rain_derby, "Rain Derby"},
        {Hd2dToyboxWeatherMood::snow, "Winter Snow"}
    }};
    std::string out;
    out.reserve(1280u);
    out += "{\"schema\":\"";
    out += kHd2dToyboxWeatherMoodsSchema;
    out += "\",\"moods\":[";
    for (std::size_t i = 0u; i < kMoods.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const Hd2dToyboxLookSpec spec = make_preset_hd2d_toybox_look(kMoods[i].mood);
        char buf[384]{};
        std::snprintf(
            buf,
            sizeof(buf),
            "{\"mood\":\"%s\",\"internal_mood\":\"%s\",\"label\":\"%s\",\"lut_mood_preset\":\"%s\","
            "\"sun_azimuth_deg\":%.2f,\"sun_elevation_deg\":%.2f,\"horizon_haze\":%.2f,"
            "\"shadow_softness\":%.2f,\"shadow_opacity\":%.2f,\"rain_density\":%.2f,\"snow_density\":%.2f}",
            std::string(to_weather_tod_string(kMoods[i].mood)).c_str(),
            std::string(to_string(kMoods[i].mood)).c_str(),
            kMoods[i].label,
            spec.lut_mood_preset.c_str(),
            static_cast<double>(spec.sun_azimuth_deg),
            static_cast<double>(spec.sun_elevation_deg),
            static_cast<double>(spec.horizon_haze),
            static_cast<double>(spec.shadow_softness),
            static_cast<double>(spec.shadow_opacity),
            static_cast<double>(spec.rain_density),
            static_cast<double>(spec.snow_density));
        out += buf;
    }
    out += "]}";
    return out;
}

float hd2d_toybox_smoothstep(float t) noexcept {
    const float u = clampf(t, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

CameraKeyframe make_hd2d_toybox_camera_keyframe(const Hd2dToyboxLookSpec& spec) noexcept {
    CameraKeyframe kf{};
    kf.tilt_deg = spec.tilt_deg;
    kf.fov_deg = spec.fov_deg;
    kf.camera_height = spec.camera_height;
    kf.zoom = spec.zoom;
    kf.focal_distance = spec.focal_distance;
    kf.aperture_blur = spec.aperture_blur;
    kf.bloom_intensity = spec.bloom_intensity;
    clamp_hd2d_toybox_camera_keyframe(kf);
    return kf;
}

void clamp_hd2d_toybox_camera_keyframe(CameraKeyframe& kf) noexcept {
    kf.tilt_deg = clampf(kf.tilt_deg, 0.0f, 45.0f);
    kf.fov_deg = clampf(kf.fov_deg, 25.0f, 75.0f);
    kf.camera_height = clampf(kf.camera_height, 0.5f, 3.0f);
    kf.zoom = clampf(kf.zoom, 0.5f, 2.0f);
    kf.focal_distance = clampf(kf.focal_distance, 0.0f, 1.0f);
    kf.aperture_blur = clampf(kf.aperture_blur, 0.0f, 1.0f);
    kf.bloom_intensity = clampf(kf.bloom_intensity, 0.0f, 2.0f);
}

CameraKeyframe interpolate_hd2d_toybox_camera_keyframe(
    const CameraKeyframe& start_kf,
    const CameraKeyframe& end_kf,
    float t) noexcept {
    CameraKeyframe a = start_kf;
    CameraKeyframe b = end_kf;
    clamp_hd2d_toybox_camera_keyframe(a);
    clamp_hd2d_toybox_camera_keyframe(b);
    const float s = hd2d_toybox_smoothstep(t);
    auto lerp_f = [s](float va, float vb) noexcept -> float {
        return va + (vb - va) * s;
    };
    CameraKeyframe out{};
    out.tilt_deg = lerp_f(a.tilt_deg, b.tilt_deg);
    out.fov_deg = lerp_f(a.fov_deg, b.fov_deg);
    out.camera_height = lerp_f(a.camera_height, b.camera_height);
    out.zoom = lerp_f(a.zoom, b.zoom);
    out.focal_distance = lerp_f(a.focal_distance, b.focal_distance);
    out.aperture_blur = lerp_f(a.aperture_blur, b.aperture_blur);
    out.bloom_intensity = lerp_f(a.bloom_intensity, b.bloom_intensity);
    clamp_hd2d_toybox_camera_keyframe(out);
    return out;
}

void apply_hd2d_toybox_camera_keyframe_in_place(
    const CameraKeyframe& kf,
    Hd2dToyboxLookSpec& spec) noexcept {
    CameraKeyframe clamped = kf;
    clamp_hd2d_toybox_camera_keyframe(clamped);
    spec.tilt_deg = clamped.tilt_deg;
    spec.fov_deg = clamped.fov_deg;
    spec.camera_height = clamped.camera_height;
    spec.zoom = clamped.zoom;
    spec.focal_distance = clamped.focal_distance;
    spec.aperture_blur = clamped.aperture_blur;
    spec.bloom_intensity = clamped.bloom_intensity;
    clamp_hd2d_toybox_look(spec);
}

Hd2dToyboxCameraSweepSpec make_default_hd2d_toybox_camera_sweep(
    const Hd2dToyboxLookSpec& base_spec) noexcept {
    const CameraKeyframe base = make_hd2d_toybox_camera_keyframe(base_spec);
    Hd2dToyboxCameraSweepSpec sweep{};
    sweep.start = base;
    sweep.start.tilt_deg = clampf(base.tilt_deg - 6.0f, 0.0f, 45.0f);
    sweep.start.fov_deg = clampf(base.fov_deg - 4.0f, 25.0f, 75.0f);
    sweep.start.focal_distance = clampf(base.focal_distance - 0.08f, 0.0f, 1.0f);

    sweep.end = base;
    sweep.end.tilt_deg = clampf(base.tilt_deg + 8.0f, 0.0f, 45.0f);
    sweep.end.fov_deg = clampf(base.fov_deg + 6.0f, 25.0f, 75.0f);
    sweep.end.focal_distance = clampf(base.focal_distance + 0.08f, 0.0f, 1.0f);
    sweep.end.aperture_blur = clampf(base.aperture_blur + 0.12f, 0.0f, 1.0f);
    sweep.end.bloom_intensity = clampf(base.bloom_intensity + 0.14f, 0.0f, 2.0f);

    sweep.frame_count = 24u;
    sweep.start_frame_num = 1u;
    sweep.fps = 24.0f;
    clamp_hd2d_toybox_camera_sweep_spec(sweep);
    return sweep;
}

void clamp_hd2d_toybox_camera_sweep_spec(Hd2dToyboxCameraSweepSpec& spec) noexcept {
    clamp_hd2d_toybox_camera_keyframe(spec.start);
    clamp_hd2d_toybox_camera_keyframe(spec.end);
    spec.frame_count = std::clamp(spec.frame_count, 1u, kHd2dToyboxMaxSweepFrames);
    if (spec.start_frame_num == 0u) {
        spec.start_frame_num = 1u;
    }
    spec.fps = clampf(spec.fps, 1.0f, 120.0f);
}

Hd2dCubeLutSynthParams make_weather_mood_lut_synth_params(
    Hd2dToyboxWeatherMood mood,
    std::uint32_t size) {
    const std::uint32_t clamped_sz = std::clamp(size, kHd2dCubeLutMinSize, kHd2dCubeLutMaxSize);
    switch (mood) {
    case Hd2dToyboxWeatherMood::clear_day:
        return make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::classic_neutral, clamped_sz);
    case Hd2dToyboxWeatherMood::golden_sunset:
        return make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::stadium_golden_hour, clamped_sz);
    case Hd2dToyboxWeatherMood::night_floodlight:
        return make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::championship_night, clamped_sz);
    case Hd2dToyboxWeatherMood::rain_derby:
        return make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::cool_drizzle, clamped_sz);
    case Hd2dToyboxWeatherMood::snow: {
        Hd2dCubeLutSynthParams p = make_preset_cube_lut_synth_params(
            Hd2dCubeLutMoodPreset::cool_drizzle, clamped_sz);
        p.title = "winter_snow";
        p.lift = Hd2dCubeLutRgb{-0.008f, 0.004f, 0.022f};
        p.gamma = Hd2dCubeLutRgb{0.98f, 1.01f, 1.06f};
        p.gain = Hd2dCubeLutRgb{0.98f, 1.02f, 1.08f};
        p.contrast = 1.03f;
        p.saturation = 0.86f;
        p.warmth = -0.24f;
        p.highlight_rolloff = 0.35f;
        clamp_hd2d_cube_lut_synth_params(p);
        return p;
    }
    default:
        return make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::classic_neutral, clamped_sz);
    }
}

Hd2dToyboxLookSpec make_default_hd2d_toybox_look() {
    Hd2dToyboxLookSpec s{};
    clamp_hd2d_toybox_look(s);
    return s;
}

Hd2dToyboxLookSpec make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood mood) {
    Hd2dToyboxLookSpec s = make_default_hd2d_toybox_look();
    s.weather_mood = mood;
    switch (mood) {
    case Hd2dToyboxWeatherMood::clear_day:
        s.look_name = "mood_clear_day";
        s.sun_azimuth_deg = 38.0f;
        s.sun_elevation_deg = 48.0f;
        s.shadow_softness = 0.35f;
        s.shadow_opacity = 0.56f;
        s.floodlight_intensity = 0.25f;
        s.rim_light_strength = 0.38f;
        s.ambient_r = 0.98f;
        s.ambient_g = 1.00f;
        s.ambient_b = 1.02f;
        s.horizon_haze = 0.14f;
        s.warmth = 0.03f;
        s.rain_density = 0.0f;
        s.snow_density = 0.0f;
        s.lut_mood_preset = "classic_neutral";
        break;
    case Hd2dToyboxWeatherMood::golden_sunset:
        s.look_name = "mood_golden_sunset";
        s.sun_azimuth_deg = -62.0f;
        s.sun_elevation_deg = 22.0f;
        s.shadow_softness = 0.52f;
        s.shadow_opacity = 0.68f;
        s.floodlight_intensity = 0.55f;
        s.rim_light_strength = 0.88f;
        s.ambient_r = 1.08f;
        s.ambient_g = 0.88f;
        s.ambient_b = 0.72f;
        s.horizon_haze = 0.38f;
        s.bloom_intensity = 0.54f;
        s.saturation = 1.14f;
        s.warmth = 0.34f;
        s.rain_density = 0.0f;
        s.snow_density = 0.0f;
        s.lut_mood_preset = "stadium_golden_hour";
        break;
    case Hd2dToyboxWeatherMood::night_floodlight:
        s.look_name = "mood_night_floodlight";
        s.sun_azimuth_deg = 0.0f;
        s.sun_elevation_deg = 62.0f;
        s.shadow_softness = 0.45f;
        s.shadow_opacity = 0.72f;
        s.floodlight_intensity = 1.35f;
        s.rim_light_strength = 1.05f;
        s.ambient_r = 0.62f;
        s.ambient_g = 0.74f;
        s.ambient_b = 0.96f;
        s.horizon_haze = 0.26f;
        s.bloom_threshold = 0.62f;
        s.bloom_intensity = 0.76f;
        s.contrast = 1.14f;
        s.warmth = -0.18f;
        s.rain_density = 0.0f;
        s.snow_density = 0.0f;
        s.lut_mood_preset = "championship_night";
        break;
    case Hd2dToyboxWeatherMood::rain_derby:
        s.look_name = "mood_rain_derby";
        s.sun_azimuth_deg = 20.0f;
        s.sun_elevation_deg = 50.0f;
        s.shadow_softness = 0.70f;
        s.shadow_opacity = 0.44f;
        s.floodlight_intensity = 1.10f;
        s.rim_light_strength = 0.80f;
        s.ambient_r = 0.64f;
        s.ambient_g = 0.76f;
        s.ambient_b = 0.88f;
        s.horizon_haze = 0.58f;
        s.bloom_intensity = 0.62f;
        s.saturation = 0.90f;
        s.warmth = -0.12f;
        s.rain_density = 0.78f;
        s.snow_density = 0.0f;
        s.lut_mood_preset = "cool_drizzle";
        break;
    case Hd2dToyboxWeatherMood::snow:
        s.look_name = "mood_snow";
        s.sun_azimuth_deg = -18.0f;
        s.sun_elevation_deg = 36.0f;
        s.shadow_softness = 0.82f;
        s.shadow_opacity = 0.36f;
        s.floodlight_intensity = 0.85f;
        s.rim_light_strength = 0.72f;
        s.ambient_r = 0.86f;
        s.ambient_g = 0.94f;
        s.ambient_b = 1.08f;
        s.horizon_haze = 0.66f;
        s.bloom_threshold = 0.66f;
        s.bloom_intensity = 0.56f;
        s.contrast = 1.03f;
        s.saturation = 0.86f;
        s.warmth = -0.24f;
        s.rain_density = 0.0f;
        s.snow_density = 0.82f;
        s.lut_mood_preset = "cool_drizzle";
        break;
    }
    clamp_hd2d_toybox_look(s);
    return s;
}

void clamp_hd2d_toybox_look(Hd2dToyboxLookSpec& s) noexcept {
    if (s.format_version == 0u) {
        s.format_version = kHd2dToyboxLookFormatVersion;
    }
    s.tilt_deg = clampf(s.tilt_deg, 0.0f, 45.0f);
    s.fov_deg = clampf(s.fov_deg, 25.0f, 75.0f);
    s.camera_height = clampf(s.camera_height, 0.5f, 3.0f);
    s.zoom = clampf(s.zoom, 0.5f, 2.0f);

    s.focal_distance = clampf(s.focal_distance, 0.0f, 1.0f);
    s.aperture_blur = clampf(s.aperture_blur, 0.0f, 1.0f);
    s.near_falloff = clampf(s.near_falloff, 0.02f, 1.0f);
    s.far_falloff = clampf(s.far_falloff, 0.02f, 1.0f);

    s.sun_azimuth_deg = clampf(s.sun_azimuth_deg, -180.0f, 180.0f);
    s.sun_elevation_deg = clampf(s.sun_elevation_deg, 10.0f, 85.0f);
    s.shadow_softness = clampf(s.shadow_softness, 0.0f, 1.0f);
    s.shadow_opacity = clampf(s.shadow_opacity, 0.0f, 1.0f);

    s.floodlight_intensity = clampf(s.floodlight_intensity, 0.0f, 2.0f);
    s.rim_light_strength = clampf(s.rim_light_strength, 0.0f, 2.0f);
    s.ambient_r = clampf(s.ambient_r, 0.1f, 1.8f);
    s.ambient_g = clampf(s.ambient_g, 0.1f, 1.8f);
    s.ambient_b = clampf(s.ambient_b, 0.1f, 1.8f);
    s.horizon_haze = clampf(s.horizon_haze, 0.0f, 1.0f);
    s.bloom_threshold = clampf(s.bloom_threshold, 0.1f, 1.0f);
    s.bloom_intensity = clampf(s.bloom_intensity, 0.0f, 2.0f);

    s.contrast = clampf(s.contrast, 0.5f, 1.8f);
    s.saturation = clampf(s.saturation, 0.0f, 2.0f);
    s.warmth = clampf(s.warmth, -1.0f, 1.0f);
    s.lut_intensity = clampf(s.lut_intensity, 0.0f, 1.0f);

    s.turf_dust_rate = clampf(s.turf_dust_rate, 0.0f, 1.0f);
    s.kick_spark_intensity = clampf(s.kick_spark_intensity, 0.0f, 1.0f);
    s.rain_density = clampf(s.rain_density, 0.0f, 1.0f);
    s.snow_density = clampf(s.snow_density, 0.0f, 1.0f);
}

bool parse_hd2d_toybox_look_json(
    std::string_view json_utf8,
    Hd2dToyboxLookSpec& out_spec,
    std::string* error_out) {
    if (json_utf8.empty() || json_utf8.size() > kHd2dToyboxMaxJsonBytes) {
        set_err(error_out, "Empty or oversized Toybox look JSON");
        return false;
    }
    JsonCursor c{json_utf8, 0u};
    if (!c.consume('{')) {
        set_err(error_out, "Expected '{' at start of Toybox look JSON");
        return false;
    }

    Hd2dToyboxLookSpec candidate = make_default_hd2d_toybox_look();
    bool first = true;
    while (true) {
        c.skip_ws();
        if (c.peek() == '}') {
            ++c.pos;
            break;
        }
        if (!first && !c.consume(',')) {
            set_err(error_out, "Expected ',' or '}' in Toybox look JSON");
            return false;
        }
        first = false;
        std::string key;
        if (!parse_json_string(c, key) || !c.consume(':')) {
            set_err(error_out, "Expected field key and ':' in Toybox look JSON");
            return false;
        }

        if (key == "schema") {
            std::string val;
            if (!parse_json_string(c, val) || val != kHd2dToyboxLookSchema) {
                set_err(error_out, "Unsupported Toybox look schema");
                return false;
            }
        } else if (key == "format_version") {
            float fv = 0.0f;
            if (!parse_json_float(c, fv) || static_cast<int>(std::lround(fv)) != 1) {
                set_err(error_out, "Unsupported Toybox look format_version");
                return false;
            }
            candidate.format_version = 1u;
        } else if (key == "look_name") {
            if (!parse_json_string(c, candidate.look_name)) {
                set_err(error_out, "Invalid look_name");
                return false;
            }
        } else if (key == "lut_cube_path") {
            if (!parse_json_string(c, candidate.lut_cube_path)) {
                set_err(error_out, "Invalid lut_cube_path");
                return false;
            }
        } else if (key == "lut_mood_preset") {
            if (!parse_json_string(c, candidate.lut_mood_preset)) {
                set_err(error_out, "Invalid lut_mood_preset");
                return false;
            }
        } else if (key == "custom_glsl_path") {
            if (!parse_json_string(c, candidate.custom_glsl_path)) {
                set_err(error_out, "Invalid custom_glsl_path");
                return false;
            }
        } else if (key == "sprite_folder_override") {
            if (!parse_json_string(c, candidate.sprite_folder_override)) {
                set_err(error_out, "Invalid sprite_folder_override");
                return false;
            }
        } else if (key == "weather_mood") {
            std::string val;
            if (!parse_json_string(c, val) || !parse_hd2d_toybox_weather_mood(val, candidate.weather_mood)) {
                set_err(error_out, "Invalid weather_mood value");
                return false;
            }
        } else if (key == "texture_tier") {
            std::string val;
            if (!parse_json_string(c, val) || !parse_hd2d_toybox_texture_tier(val, candidate.texture_tier)) {
                set_err(error_out, "Invalid texture_tier value");
                return false;
            }
        } else if (key == "dof_enabled") {
            if (!parse_json_bool(c, candidate.dof_enabled)) { set_err(error_out, "Invalid dof_enabled"); return false; }
        } else if (key == "shadows_enabled") {
            if (!parse_json_bool(c, candidate.shadows_enabled)) { set_err(error_out, "Invalid shadows_enabled"); return false; }
        } else if (key == "show_cutin_overlay") {
            if (!parse_json_bool(c, candidate.show_cutin_overlay)) { set_err(error_out, "Invalid show_cutin_overlay"); return false; }
        } else if (key == "show_pixel_grid") {
            if (!parse_json_bool(c, candidate.show_pixel_grid)) { set_err(error_out, "Invalid show_pixel_grid"); return false; }
        } else if (key == "tilt_deg") {
            if (!parse_json_float(c, candidate.tilt_deg)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "fov_deg") {
            if (!parse_json_float(c, candidate.fov_deg)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "camera_height") {
            if (!parse_json_float(c, candidate.camera_height)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "zoom") {
            if (!parse_json_float(c, candidate.zoom)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "focal_distance") {
            if (!parse_json_float(c, candidate.focal_distance)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "aperture_blur") {
            if (!parse_json_float(c, candidate.aperture_blur)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "near_falloff") {
            if (!parse_json_float(c, candidate.near_falloff)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "far_falloff") {
            if (!parse_json_float(c, candidate.far_falloff)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "sun_azimuth_deg") {
            if (!parse_json_float(c, candidate.sun_azimuth_deg)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "sun_elevation_deg") {
            if (!parse_json_float(c, candidate.sun_elevation_deg)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "shadow_softness") {
            if (!parse_json_float(c, candidate.shadow_softness)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "shadow_opacity") {
            if (!parse_json_float(c, candidate.shadow_opacity)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "floodlight_intensity") {
            if (!parse_json_float(c, candidate.floodlight_intensity)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "rim_light_strength") {
            if (!parse_json_float(c, candidate.rim_light_strength)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "ambient_r") {
            if (!parse_json_float(c, candidate.ambient_r)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "ambient_g") {
            if (!parse_json_float(c, candidate.ambient_g)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "ambient_b") {
            if (!parse_json_float(c, candidate.ambient_b)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "horizon_haze") {
            if (!parse_json_float(c, candidate.horizon_haze)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "bloom_threshold") {
            if (!parse_json_float(c, candidate.bloom_threshold)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "bloom_intensity") {
            if (!parse_json_float(c, candidate.bloom_intensity)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "contrast") {
            if (!parse_json_float(c, candidate.contrast)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "saturation") {
            if (!parse_json_float(c, candidate.saturation)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "warmth") {
            if (!parse_json_float(c, candidate.warmth)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "lut_intensity") {
            if (!parse_json_float(c, candidate.lut_intensity)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "turf_dust_rate") {
            if (!parse_json_float(c, candidate.turf_dust_rate)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "kick_spark_intensity") {
            if (!parse_json_float(c, candidate.kick_spark_intensity)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "rain_density") {
            if (!parse_json_float(c, candidate.rain_density)) { set_err(error_out, "Invalid float"); return false; }
        } else if (key == "snow_density") {
            if (!parse_json_float(c, candidate.snow_density)) { set_err(error_out, "Invalid float"); return false; }
        } else {
            set_err(error_out, "Unknown field key in Toybox look JSON");
            return false;
        }
    }

    c.skip_ws();
    if (!c.eof()) {
        set_err(error_out, "Trailing data after Toybox look JSON object");
        return false;
    }

    clamp_hd2d_toybox_look(candidate);
    out_spec = std::move(candidate);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

std::string serialize_hd2d_toybox_look_json(const Hd2dToyboxLookSpec& raw) {
    Hd2dToyboxLookSpec s = raw;
    clamp_hd2d_toybox_look(s);
    std::string out;
    out.reserve(1024u);
    out += "{\"schema\":";
    append_json_escaped(out, kHd2dToyboxLookSchema);
    out += ",\"format_version\":1,\"look_name\":";
    append_json_escaped(out, s.look_name);
    out.push_back(',');
    append_json_float(out, "tilt_deg", s.tilt_deg, true);
    append_json_float(out, "fov_deg", s.fov_deg, true);
    append_json_float(out, "camera_height", s.camera_height, true);
    append_json_float(out, "zoom", s.zoom, true);
    append_json_bool(out, "dof_enabled", s.dof_enabled, true);
    append_json_float(out, "focal_distance", s.focal_distance, true);
    append_json_float(out, "aperture_blur", s.aperture_blur, true);
    append_json_float(out, "near_falloff", s.near_falloff, true);
    append_json_float(out, "far_falloff", s.far_falloff, true);
    append_json_bool(out, "shadows_enabled", s.shadows_enabled, true);
    append_json_float(out, "sun_azimuth_deg", s.sun_azimuth_deg, true);
    append_json_float(out, "sun_elevation_deg", s.sun_elevation_deg, true);
    append_json_float(out, "shadow_softness", s.shadow_softness, true);
    append_json_float(out, "shadow_opacity", s.shadow_opacity, true);
    out += "\"weather_mood\":";
    append_json_escaped(out, to_string(s.weather_mood));
    out.push_back(',');
    append_json_float(out, "floodlight_intensity", s.floodlight_intensity, true);
    append_json_float(out, "rim_light_strength", s.rim_light_strength, true);
    append_json_float(out, "ambient_r", s.ambient_r, true);
    append_json_float(out, "ambient_g", s.ambient_g, true);
    append_json_float(out, "ambient_b", s.ambient_b, true);
    append_json_float(out, "horizon_haze", s.horizon_haze, true);
    append_json_float(out, "bloom_threshold", s.bloom_threshold, true);
    append_json_float(out, "bloom_intensity", s.bloom_intensity, true);
    append_json_float(out, "contrast", s.contrast, true);
    append_json_float(out, "saturation", s.saturation, true);
    append_json_float(out, "warmth", s.warmth, true);
    out += "\"lut_cube_path\":";
    append_json_escaped(out, s.lut_cube_path);
    out.push_back(',');
    out += "\"lut_mood_preset\":";
    append_json_escaped(out, s.lut_mood_preset);
    out.push_back(',');
    append_json_float(out, "lut_intensity", s.lut_intensity, true);
    out += "\"custom_glsl_path\":";
    append_json_escaped(out, s.custom_glsl_path);
    out.push_back(',');
    out += "\"texture_tier\":";
    append_json_escaped(out, to_string(s.texture_tier));
    out.push_back(',');
    out += "\"sprite_folder_override\":";
    append_json_escaped(out, s.sprite_folder_override);
    out.push_back(',');
    append_json_float(out, "turf_dust_rate", s.turf_dust_rate, true);
    append_json_float(out, "kick_spark_intensity", s.kick_spark_intensity, true);
    append_json_float(out, "rain_density", s.rain_density, true);
    append_json_float(out, "snow_density", s.snow_density, true);
    append_json_bool(out, "show_cutin_overlay", s.show_cutin_overlay, true);
    append_json_bool(out, "show_pixel_grid", s.show_pixel_grid, false);
    out.push_back('}');
    return out;
}

Hd2dToyboxAscCdl make_hd2d_toybox_asc_cdl(const Hd2dToyboxLookSpec& raw_spec) noexcept {
    Hd2dToyboxLookSpec s = raw_spec;
    clamp_hd2d_toybox_look(s);
    Hd2dToyboxAscCdl cdl{};
    if (!s.look_name.empty()) {
        cdl.id = s.look_name.substr(0u, 64u);
    } else {
        cdl.id = "sandbox_look";
    }
    cdl.slope = {{
        s.contrast * s.ambient_r,
        s.contrast * s.ambient_g,
        s.contrast * s.ambient_b
    }};
    const float base_off = 0.5f * (1.0f - s.contrast);
    cdl.offset = {{
        base_off + s.warmth * 0.08f,
        base_off + s.warmth * 0.02f,
        base_off - s.warmth * 0.08f
    }};
    cdl.power = {{1.0f, 1.0f, 1.0f}};
    cdl.saturation = s.saturation;
    return cdl;
}

std::string serialize_hd2d_toybox_cdl_xml(const Hd2dToyboxLookSpec& spec) {
    const Hd2dToyboxAscCdl cdl = make_hd2d_toybox_asc_cdl(spec);
    std::string out;
    out.reserve(512u);
    out += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out += "<ColorDecisionList xmlns=\"urn:ASC:CDL:v1.01\">\n";
    out += "    <ColorDecision>\n";
    out += "        <ColorCorrection id=\"";
    append_xml_escaped(out, cdl.id);
    out += "\">\n";
    out += "            <Description>Captain Tsubasa II HD-2D Toybox (";
    append_xml_escaped(out, cdl.id);
    out += ")</Description>\n";
    char buf[512]{};
    const int n = std::snprintf(
        buf,
        sizeof(buf),
        "            <SOPNode>\n"
        "                <Slope>%.6f %.6f %.6f</Slope>\n"
        "                <Offset>%.6f %.6f %.6f</Offset>\n"
        "                <Power>%.6f %.6f %.6f</Power>\n"
        "            </SOPNode>\n"
        "            <SatNode>\n"
        "                <Saturation>%.6f</Saturation>\n"
        "            </SatNode>\n",
        static_cast<double>(cdl.slope[0]),
        static_cast<double>(cdl.slope[1]),
        static_cast<double>(cdl.slope[2]),
        static_cast<double>(cdl.offset[0]),
        static_cast<double>(cdl.offset[1]),
        static_cast<double>(cdl.offset[2]),
        static_cast<double>(cdl.power[0]),
        static_cast<double>(cdl.power[1]),
        static_cast<double>(cdl.power[2]),
        static_cast<double>(cdl.saturation));
    if (n > 0 && static_cast<std::size_t>(n) < sizeof(buf)) {
        out.append(buf, static_cast<std::size_t>(n));
    }
    out += "        </ColorCorrection>\n";
    out += "    </ColorDecision>\n";
    out += "</ColorDecisionList>\n";
    return out;
}

bool parse_hd2d_toybox_cdl_xml(
    std::string_view xml_utf8,
    Hd2dToyboxAscCdl& out_cdl,
    std::string* error_out) {
    const std::string_view trimmed = trim_sv_local(xml_utf8);
    if (trimmed.empty() || trimmed.size() > 262144u) {
        set_err(error_out, "Empty or oversized ASC-CDL XML");
        return false;
    }
    if (trimmed.find('\0') != std::string_view::npos) {
        set_err(error_out, "Null byte is forbidden in ASC-CDL XML");
        return false;
    }
    if (contains_ci_substr(trimmed, "<!DOCTYPE") || contains_ci_substr(trimmed, "<!ENTITY")) {
        set_err(error_out, "DOCTYPE/ENTITY declarations are forbidden in ASC-CDL XML");
        return false;
    }

    // Basic tag bracket sanity check to catch truncated XML.
    int angle_depth = 0;
    for (const char ch : trimmed) {
        if (ch == '<') {
            if (angle_depth != 0) {
                set_err(error_out, "Malformed XML tag nesting in ASC-CDL");
                return false;
            }
            ++angle_depth;
        } else if (ch == '>') {
            if (angle_depth != 1) {
                set_err(error_out, "Malformed XML closing bracket in ASC-CDL");
                return false;
            }
            --angle_depth;
        }
    }
    if (angle_depth != 0) {
        set_err(error_out, "Truncated XML tag in ASC-CDL");
        return false;
    }

    std::string_view cdl_body = trimmed;
    std::string_view list_inner{};
    if (extract_xml_element_inner(trimmed, "ColorDecisionList", list_inner)) {
        cdl_body = list_inner;
    } else if (trimmed.find("<ColorCorrection") == std::string_view::npos) {
        set_err(error_out, "Unsupported or malformed ASC-CDL root element");
        return false;
    }

    std::string_view corr_inner{};
    std::string_view corr_attrs{};
    if (!extract_xml_element_inner(cdl_body, "ColorCorrection", corr_inner, &corr_attrs)) {
        set_err(error_out, "Missing ColorCorrection element in ASC-CDL XML");
        return false;
    }

    Hd2dToyboxAscCdl cand{};
    cand.id = "imported_cdl";
    const std::size_t id_pos = corr_attrs.find("id=");
    if (id_pos != std::string_view::npos && id_pos + 4u < corr_attrs.size()) {
        const char quote = corr_attrs[id_pos + 3u];
        if (quote == '"' || quote == '\'') {
            const std::size_t end_q = corr_attrs.find(quote, id_pos + 4u);
            if (end_q != std::string_view::npos && end_q > id_pos + 4u) {
                cand.id = std::string(corr_attrs.substr(id_pos + 4u, end_q - (id_pos + 4u))).substr(0u, 64u);
            }
        }
    }

    std::string_view sop_inner{};
    std::string_view sat_inner{};
    const bool has_sop = extract_xml_element_inner(corr_inner, "SOPNode", sop_inner);
    const bool has_sat = extract_xml_element_inner(corr_inner, "SatNode", sat_inner);
    if (!has_sop && !has_sat) {
        set_err(error_out, "ASC-CDL ColorCorrection must contain SOPNode or SatNode");
        return false;
    }

    if (has_sop) {
        std::string_view val_inner{};
        if (extract_xml_element_inner(sop_inner, "Slope", val_inner)) {
            if (!parse_cdl_triplet_sv(val_inner, cand.slope, true, 0.0f, "Slope", error_out)) {
                return false;
            }
        }
        if (extract_xml_element_inner(sop_inner, "Offset", val_inner)) {
            if (!parse_cdl_triplet_sv(val_inner, cand.offset, false, 0.0f, "Offset", error_out)) {
                return false;
            }
        }
        if (extract_xml_element_inner(sop_inner, "Power", val_inner)) {
            if (!parse_cdl_triplet_sv(val_inner, cand.power, true, 1e-4f, "Power", error_out)) {
                return false;
            }
        }
    }
    if (has_sat) {
        std::string_view sat_val{};
        if (extract_xml_element_inner(sat_inner, "Saturation", sat_val)) {
            if (!parse_cdl_scalar_sv(sat_val, cand.saturation, error_out)) {
                return false;
            }
        }
    }

    out_cdl = std::move(cand);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool validate_hd2d_toybox_pack_dir_outside_repo(
    const std::string& dir_utf8,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    if (dir_utf8.empty() || dir_utf8.find('\0') != std::string::npos) {
        set_err(error_out, "Empty or invalid Look Pack directory path");
        return false;
    }
    const std::filesystem::path raw_dir = std::filesystem::u8path(dir_utf8);
    std::error_code ec;
    const std::filesystem::path abs_dir = std::filesystem::absolute(raw_dir, ec);
    if (ec || abs_dir.empty()) {
        set_err(error_out, "Unable to resolve Look Pack directory path");
        return false;
    }
    if (has_symlink_component_path(abs_dir)) {
        set_err(error_out, "Refusing Look Pack path traversing symlink/reparse point");
        return false;
    }
    const std::filesystem::path abs_norm = abs_dir.lexically_normal();
    const std::filesystem::path canon = std::filesystem::weakly_canonical(abs_norm, ec);
    const std::filesystem::path norm_target = ec ? abs_norm : canon.lexically_normal();

    if (std::filesystem::is_regular_file(norm_target, ec)) {
        set_err(error_out, "Look Pack target path is an existing regular file");
        return false;
    }
    if (has_git_ancestor_dir(abs_norm) || has_git_ancestor_dir(norm_target)) {
        set_err(error_out, "Refusing to write Look Pack inside Git repository");
        return false;
    }
    if (!repo_root_utf8.empty()) {
        const std::filesystem::path repo_abs =
            std::filesystem::absolute(std::filesystem::u8path(repo_root_utf8), ec).lexically_normal();
        if (!ec && !repo_abs.empty()) {
            const std::filesystem::path repo_canon_raw = std::filesystem::weakly_canonical(repo_abs, ec);
            const std::filesystem::path repo_canon = ec ? repo_abs : repo_canon_raw.lexically_normal();
            if (is_path_within_dir(abs_norm, repo_abs) ||
                is_path_within_dir(norm_target, repo_abs) ||
                is_path_within_dir(abs_norm, repo_canon) ||
                is_path_within_dir(norm_target, repo_canon)) {
                set_err(error_out, "Refusing to write Look Pack inside Git repository root");
                return false;
            }
        }
    }
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool export_hd2d_toybox_look_pack(
    const std::string& dir_utf8,
    const Hd2dToyboxLookSpec& spec,
    const Hd2dCubeLut3D* lut,
    Hd2dToyboxLookPackResult* result_out,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    if (!validate_hd2d_toybox_pack_dir_outside_repo(dir_utf8, error_out, repo_root_utf8)) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path target_dir =
        std::filesystem::absolute(std::filesystem::u8path(dir_utf8), ec).lexically_normal();
    if (ec) {
        set_err(error_out, "Failed normalizing Look Pack output directory");
        return false;
    }

    const std::filesystem::path json_path = target_dir / "look_preset.json";
    const std::filesystem::path cube_path = target_dir / "grade.cube";
    const std::filesystem::path cdl_path = target_dir / "grade.cdl";

    if (!validate_hd2d_cube_lut_export_path(cube_path.u8string(), error_out, repo_root_utf8)) {
        return false;
    }

    Hd2dCubeLut3D eff_lut{};
    if (lut != nullptr && lut->is_valid()) {
        eff_lut = *lut;
    } else {
        Hd2dCubeLutMoodPreset mood_lut_p = Hd2dCubeLutMoodPreset::classic_neutral;
        Hd2dCubeLutSynthParams synth_p = (!spec.lut_mood_preset.empty() &&
                                          parse_hd2d_cube_lut_mood_preset(spec.lut_mood_preset, mood_lut_p))
            ? make_preset_cube_lut_synth_params(mood_lut_p, 17u)
            : make_weather_mood_lut_synth_params(spec.weather_mood, 17u);
        if (!synthesize_hd2d_cube_lut_into(synth_p, eff_lut, error_out)) {
            return false;
        }
    }

    Hd2dToyboxLookSpec packed_spec = spec;
    clamp_hd2d_toybox_look(packed_spec);
    packed_spec.lut_cube_path = "grade.cube";
    if (packed_spec.lut_mood_preset.empty()) {
        packed_spec.lut_mood_preset = std::string(
            make_weather_mood_lut_synth_params(packed_spec.weather_mood, 17u).title);
    }

    const std::string json_text = serialize_hd2d_toybox_look_json(packed_spec) + "\n";
    const std::string cube_text = serialize_hd2d_cube_lut_text(eff_lut);
    const std::string cdl_text = serialize_hd2d_toybox_cdl_xml(packed_spec);
    if (cube_text.empty() || cdl_text.empty()) {
        set_err(error_out, "Failed serializing Look Pack LUT or CDL payload");
        return false;
    }

    const bool dir_existed = std::filesystem::exists(target_dir, ec);
    if (!dir_existed) {
        std::filesystem::create_directories(target_dir, ec);
        if (ec) {
            set_err(error_out, "Failed creating Look Pack output directory");
            return false;
        }
    }

    auto rollback_partial = [&]() {
        std::error_code r_ec;
        std::filesystem::remove(target_dir / "look_preset.json.tmp", r_ec);
        std::filesystem::remove(target_dir / "grade.cube.tmp", r_ec);
        std::filesystem::remove(target_dir / "grade.cdl.tmp", r_ec);
        if (!dir_existed) {
            std::filesystem::remove_all(target_dir, r_ec);
        }
    };

    if (!write_bytes_atomic_file(json_path, json_text, error_out) ||
        !write_bytes_atomic_file(cube_path, cube_text, error_out) ||
        !write_bytes_atomic_file(cdl_path, cdl_text, error_out)) {
        rollback_partial();
        return false;
    }

    if (result_out != nullptr) {
        result_out->pack_dir = target_dir.u8string();
        result_out->look_preset_path = json_path.u8string();
        result_out->cube_path = cube_path.u8string();
        result_out->cdl_path = cdl_path.u8string();
        result_out->look = std::move(packed_spec);
        result_out->lut = std::move(eff_lut);
        result_out->cdl = make_hd2d_toybox_asc_cdl(result_out->look);
    }
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool import_hd2d_toybox_look_pack(
    const std::string& dir_utf8,
    Hd2dToyboxLookPackResult& out_pack,
    std::string* error_out) {
    if (dir_utf8.empty() || dir_utf8.find('\0') != std::string::npos) {
        set_err(error_out, "Empty or invalid Look Pack directory path");
        return false;
    }
    std::error_code ec;
    const std::filesystem::path raw_dir = std::filesystem::u8path(dir_utf8);
    const std::filesystem::path abs_dir = std::filesystem::absolute(raw_dir, ec).lexically_normal();
    if (ec || abs_dir.empty() || has_symlink_component_path(abs_dir)) {
        set_err(error_out, "Look Pack directory invalid or traverses symlink/reparse point");
        return false;
    }
    const std::filesystem::file_status dir_st = std::filesystem::symlink_status(abs_dir, ec);
    if (ec || std::filesystem::is_symlink(dir_st) || !std::filesystem::is_directory(abs_dir, ec)) {
        set_err(error_out, "Look Pack directory not found: " + dir_utf8);
        return false;
    }

    const std::filesystem::path json_path = abs_dir / "look_preset.json";
    std::string json_raw;
    if (!read_utf8_file_bounded(json_path, kHd2dToyboxMaxJsonBytes, json_raw, error_out)) {
        return false;
    }
    Hd2dToyboxLookSpec cand_look{};
    if (!parse_hd2d_toybox_look_json(json_raw, cand_look, error_out)) {
        return false;
    }

    std::filesystem::path cube_path = abs_dir / "grade.cube";
    if (!cand_look.lut_cube_path.empty()) {
        if (cand_look.lut_cube_path.find('\0') != std::string::npos ||
            cand_look.lut_cube_path.find('\\') != std::string::npos ||
            cand_look.lut_cube_path.find(':') != std::string::npos) {
            set_err(error_out, "Look Pack lut_cube_path must be a clean relative path inside pack");
            return false;
        }
        const std::filesystem::path rel_cube = std::filesystem::u8path(cand_look.lut_cube_path);
        if (rel_cube.is_absolute() || !iequals_ascii_sv(rel_cube.extension().u8string(), ".cube")) {
            set_err(error_out, "Look Pack lut_cube_path must be a relative .cube file inside pack");
            return false;
        }
        for (const auto& part : rel_cube) {
            if (part.u8string() == "..") {
                set_err(error_out, "Look Pack lut_cube_path must not escape pack directory");
                return false;
            }
        }
        cube_path = (abs_dir / rel_cube).lexically_normal();
        if (!is_path_within_dir(cube_path, abs_dir)) {
            set_err(error_out, "Look Pack lut_cube_path escapes pack directory");
            return false;
        }
    }
    if (has_symlink_component_path(cube_path)) {
        set_err(error_out, "Look Pack .cube file traverses symlink/reparse point");
        return false;
    }
    Hd2dCubeLut3D cand_lut{};
    if (!load_hd2d_cube_lut_file(cube_path.u8string(), cand_lut, error_out)) {
        return false;
    }

    std::filesystem::path cdl_path = abs_dir / "grade.cdl";
    if (!std::filesystem::exists(cdl_path, ec)) {
        std::vector<std::filesystem::path> cdl_candidates;
        for (const auto& entry : std::filesystem::directory_iterator(abs_dir, ec)) {
            if (ec) {
                break;
            }
            const auto est = std::filesystem::symlink_status(entry.path(), ec);
            if (!ec && !std::filesystem::is_symlink(est) && entry.is_regular_file(ec) &&
                iequals_ascii_sv(entry.path().extension().u8string(), ".cdl")) {
                cdl_candidates.push_back(entry.path());
            }
        }
        if (cdl_candidates.size() == 1u) {
            cdl_path = cdl_candidates.front();
        }
    }
    if (has_symlink_component_path(cdl_path)) {
        set_err(error_out, "Look Pack .cdl file traverses symlink/reparse point");
        return false;
    }
    std::string cdl_raw;
    if (!read_utf8_file_bounded(cdl_path, 262144u, cdl_raw, error_out)) {
        return false;
    }
    Hd2dToyboxAscCdl cand_cdl{};
    if (!parse_hd2d_toybox_cdl_xml(cdl_raw, cand_cdl, error_out)) {
        return false;
    }

    cand_look.lut_cube_path = cube_path.u8string();
    Hd2dToyboxLookPackResult res{};
    res.pack_dir = abs_dir.u8string();
    res.look_preset_path = json_path.u8string();
    res.cube_path = cube_path.u8string();
    res.cdl_path = cdl_path.u8string();
    res.look = std::move(cand_look);
    res.lut = std::move(cand_lut);
    res.cdl = std::move(cand_cdl);
    out_pack = std::move(res);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

Hd2dToyboxRenderer::Hd2dToyboxRenderer() = default;

Hd2dToyboxRenderer::~Hd2dToyboxRenderer() {
    if (gl_pass_) {
        gl_pass_->shutdown();
        gl_pass_.reset();
    }
    if (gl_ctx_) {
        gl_ctx_->destroy();
        gl_ctx_.reset();
    }
    if (cpu_pass_) {
        cpu_pass_->shutdown();
        cpu_pass_.reset();
    }
}

bool Hd2dToyboxRenderer::ensure_gl_pass_ready(std::string* error_out) {
    if (!gl_pass_ || !gl_pass_->status().gl_context_available || gl_pass_->status().using_cpu_fallback) {
        if (gl_pass_) {
            gl_pass_->shutdown();
            gl_pass_.reset();
        }
        Hd2dGl33Dispatch probe_tbl{};
        std::string probe_diag;
        if (!probe_current_hd2d_gl33_dispatch(probe_tbl, probe_diag)) {
            if (!gl_ctx_) {
                gl_ctx_ = std::make_unique<Hd2dGlOffscreenContext>();
            }
            if (!gl_ctx_->is_valid()) {
                std::string ctx_diag;
                if (!gl_ctx_->create(&ctx_diag)) {
                    gl_ctx_.reset();
                    set_err(error_out, ctx_diag.empty() ? "OpenGL 3.3 Core context unavailable" : ctx_diag);
                    return false;
                }
            }
        }
        auto pass = std::make_unique<Hd2dGlPostprocessPass>();
        if (!pass->status().gl_context_available || pass->status().using_cpu_fallback) {
            const std::string diag = pass->status().diagnostic.empty()
                ? std::string("OpenGL 3.3 Core dispatch unavailable")
                : pass->status().diagnostic;
            pass->shutdown();
            if (gl_ctx_) {
                gl_ctx_->destroy();
                gl_ctx_.reset();
            }
            set_err(error_out, diag);
            return false;
        }
        gl_pass_ = std::move(pass);
        uploaded_gl_lut_slot_ = 0u;
        gl_lut_dirty_a_ = has_lut_a_;
        gl_lut_dirty_b_ = has_lut_b_;
    }

    if (width_ > 0u && height_ > 0u) {
        const auto& st = gl_pass_->status();
        if (!st.initialized || st.width != width_ || st.height != height_) {
            std::string init_err;
            if (!gl_pass_->initialize(width_, height_, &init_err) ||
                !gl_pass_->status().gl_context_available ||
                gl_pass_->status().using_cpu_fallback) {
                const std::string diag = !init_err.empty()
                    ? init_err
                    : (!gl_pass_->status().diagnostic.empty()
                           ? gl_pass_->status().diagnostic
                           : std::string("OpenGL 3.3 postprocess initialization failed"));
                gl_pass_->shutdown();
                gl_pass_.reset();
                if (gl_ctx_) {
                    gl_ctx_->destroy();
                    gl_ctx_.reset();
                }
                set_err(error_out, diag);
                return false;
            }
        }
    }

    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dToyboxRenderer::ensure_cpu_pass_ready(std::string* error_out) {
    if (!cpu_pass_) {
        cpu_pass_ = std::make_unique<Hd2dGlPostprocessPass>(Hd2dGl33Dispatch{});
        uploaded_cpu_lut_slot_ = 0u;
        cpu_lut_dirty_a_ = has_lut_a_;
        cpu_lut_dirty_b_ = has_lut_b_;
    }
    if (width_ > 0u && height_ > 0u) {
        const auto& st = cpu_pass_->status();
        if (!st.initialized || st.width != width_ || st.height != height_) {
            if (!cpu_pass_->initialize(width_, height_, error_out)) {
                return false;
            }
        }
    }
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dToyboxRenderer::sync_pass_lut(
    Hd2dGlPostprocessPass& pass,
    std::uint8_t needed_slot,
    const Hd2dCubeLut3D* active_lut,
    std::uint8_t& uploaded_slot,
    bool& dirty_a,
    bool& dirty_b) noexcept {
    const bool need_sync =
        (uploaded_slot != needed_slot) ||
        (needed_slot == 1u && dirty_a) ||
        (needed_slot == 2u && dirty_b);
    if (!need_sync) {
        return true;
    }
    try {
        if (!pass.set_lut(active_lut, nullptr)) {
            return false;
        }
    } catch (...) {
        return false;
    }
    uploaded_slot = needed_slot;
    if (needed_slot == 1u) {
        dirty_a = false;
    } else if (needed_slot == 2u) {
        dirty_b = false;
    }
    return true;
}

bool Hd2dToyboxRenderer::set_backend(Hd2dToyboxBackend backend, std::string* error_out) {
    if (backend == Hd2dToyboxBackend::cpu) {
        std::string cpu_err;
        if (!ensure_cpu_pass_ready(&cpu_err)) {
            last_error_ = cpu_err;
            set_err(error_out, cpu_err);
            return false;
        }
        requested_backend_ = Hd2dToyboxBackend::cpu;
        active_backend_ = Hd2dToyboxBackend::cpu;
        backend_diagnostic_ = "CPU Reference active";
        last_error_.clear();
        if (error_out != nullptr) {
            error_out->clear();
        }
        return true;
    }

    if (backend == Hd2dToyboxBackend::gl33) {
        std::string gl_err;
        if (!ensure_gl_pass_ready(&gl_err)) {
            last_error_ = gl_err;
            set_err(error_out, gl_err);
            return false;
        }
        requested_backend_ = Hd2dToyboxBackend::gl33;
        active_backend_ = Hd2dToyboxBackend::gl33;
        backend_diagnostic_ = gl_pass_->status().diagnostic;
        last_error_.clear();
        if (error_out != nullptr) {
            error_out->clear();
        }
        return true;
    }

    // auto_detect: prefer GL33 when available, fall back cleanly to CPU otherwise.
    std::string gl_diag;
    if (ensure_gl_pass_ready(&gl_diag)) {
        requested_backend_ = Hd2dToyboxBackend::auto_detect;
        active_backend_ = Hd2dToyboxBackend::gl33;
        backend_diagnostic_ = gl_pass_->status().diagnostic;
        last_error_.clear();
        if (error_out != nullptr) {
            error_out->clear();
        }
        return true;
    }

    std::string cpu_err;
    if (!ensure_cpu_pass_ready(&cpu_err)) {
        last_error_ = cpu_err;
        set_err(error_out, cpu_err);
        return false;
    }
    requested_backend_ = Hd2dToyboxBackend::auto_detect;
    active_backend_ = Hd2dToyboxBackend::cpu;
    backend_diagnostic_ = gl_diag.empty() ? std::string("CPU fallback active") : gl_diag;
    last_error_.clear();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dToyboxRenderer::resize(std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u || width > 1920u || height > 1080u) {
        return false;
    }
    const std::size_t px_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    width_ = width;
    height_ = height;
    rgba_out_.assign(px_count * 4u, 0u);
    rgba_left_tmp_.assign(px_count * 4u, 0u);
    rgba_scene_tmp_.assign(px_count * 4u, 0u);
    depth_buf_.assign(px_count, 1.0f);
    blur_tmp_.assign(px_count * 4u, 0u);
    depth_dirty_ = true;
    return set_backend(requested_backend_, nullptr);
}

void Hd2dToyboxRenderer::set_look_a(const Hd2dToyboxLookSpec& spec) {
    look_a_ = spec;
    clamp_hd2d_toybox_look(look_a_);
    depth_dirty_ = true;
}

void Hd2dToyboxRenderer::set_look_b(const Hd2dToyboxLookSpec& spec) {
    look_b_ = spec;
    clamp_hd2d_toybox_look(look_b_);
    depth_dirty_ = true;
}

void Hd2dToyboxRenderer::apply_camera_keyframe_a(const CameraKeyframe& kf) noexcept {
    apply_hd2d_toybox_camera_keyframe_in_place(kf, look_a_);
    depth_dirty_ = true;
}

void Hd2dToyboxRenderer::apply_camera_keyframe_b(const CameraKeyframe& kf) noexcept {
    apply_hd2d_toybox_camera_keyframe_in_place(kf, look_b_);
    depth_dirty_ = true;
}

void Hd2dToyboxRenderer::set_split_ratio(float ratio) noexcept {
    split_ratio_ = clampf(ratio, 0.0f, 1.0f);
}

bool Hd2dToyboxRenderer::set_showcase_scene_by_name(std::string_view name, std::string* error_out) {
    Hd2dToyboxShowcaseScene parsed = showcase_scene_;
    if (!parse_hd2d_toybox_showcase_scene(name, parsed)) {
        set_err(error_out, "Invalid showcase scene (expected dribble|duel_clash|special_shot|keeper_save|goal_celebration)");
        last_error_ = (error_out != nullptr) ? *error_out : std::string("Invalid showcase scene");
        return false;
    }
    set_showcase_scene(parsed);
    last_error_.clear();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

void Hd2dToyboxRenderer::set_lut_a(const Hd2dCubeLut3D* lut) {
    if (lut != nullptr && lut->is_valid()) {
        lut_a_ = *lut;
        has_lut_a_ = true;
    } else {
        lut_a_ = Hd2dCubeLut3D{};
        has_lut_a_ = false;
    }
    lut_a_synthesized_ = false;
    gl_lut_dirty_a_ = true;
    cpu_lut_dirty_a_ = true;
}

void Hd2dToyboxRenderer::set_lut_b(const Hd2dCubeLut3D* lut) {
    if (lut != nullptr && lut->is_valid()) {
        lut_b_ = *lut;
        has_lut_b_ = true;
    } else {
        lut_b_ = Hd2dCubeLut3D{};
        has_lut_b_ = false;
    }
    lut_b_synthesized_ = false;
    gl_lut_dirty_b_ = true;
    cpu_lut_dirty_b_ = true;
}

bool Hd2dToyboxRenderer::set_synthesized_lut_a(
    const Hd2dCubeLutSynthParams& params,
    std::string* error_out) {
    if (params.size < kHd2dCubeLutMinSize || params.size > kHd2dCubeLutMaxSize) {
        set_err(error_out, "Synthesized LUT size out of supported [2..65] range");
        return false;
    }
    const std::size_t needed =
        static_cast<std::size_t>(params.size) * params.size * params.size;
    if (lut_a_.entries.capacity() >= needed) {
        if (!synthesize_hd2d_cube_lut_into(params, lut_a_, error_out)) {
            return false;
        }
    } else {
        Hd2dCubeLut3D tmp;
        if (!synthesize_hd2d_cube_lut_into(params, tmp, error_out)) {
            return false;
        }
        lut_a_ = std::move(tmp);
    }
    has_lut_a_ = true;
    lut_a_synthesized_ = true;
    gl_lut_dirty_a_ = true;
    cpu_lut_dirty_a_ = true;
    return true;
}

bool Hd2dToyboxRenderer::set_synthesized_lut_b(
    const Hd2dCubeLutSynthParams& params,
    std::string* error_out) {
    if (params.size < kHd2dCubeLutMinSize || params.size > kHd2dCubeLutMaxSize) {
        set_err(error_out, "Synthesized LUT size out of supported [2..65] range");
        return false;
    }
    const std::size_t needed =
        static_cast<std::size_t>(params.size) * params.size * params.size;
    if (lut_b_.entries.capacity() >= needed) {
        if (!synthesize_hd2d_cube_lut_into(params, lut_b_, error_out)) {
            return false;
        }
    } else {
        Hd2dCubeLut3D tmp;
        if (!synthesize_hd2d_cube_lut_into(params, tmp, error_out)) {
            return false;
        }
        lut_b_ = std::move(tmp);
    }
    has_lut_b_ = true;
    lut_b_synthesized_ = true;
    gl_lut_dirty_b_ = true;
    cpu_lut_dirty_b_ = true;
    return true;
}

bool Hd2dToyboxRenderer::export_active_lut_cube(
    std::size_t slot_index,
    const std::string& path_utf8,
    std::string* error_out,
    const std::string& repo_root_utf8) const {
    if (slot_index > 1u) {
        set_err(error_out, "LUT slot index out of range (expected 0 or 1)");
        return false;
    }
    const Hd2dCubeLut3D* slot = (slot_index == 0u) ? lut_a() : lut_b();
    if (slot == nullptr || !slot->is_valid()) {
        set_err(error_out, "No active valid LUT in requested slot");
        return false;
    }
    return save_hd2d_cube_lut_file(path_utf8, *slot, error_out, repo_root_utf8);
}

bool Hd2dToyboxRenderer::set_weather_mood_preset(
    Hd2dToyboxWeatherMood mood,
    bool apply_lut,
    std::string* error_out) {
    Hd2dToyboxLookSpec next_look = make_preset_hd2d_toybox_look(mood);
    next_look.tilt_deg = look_a_.tilt_deg;
    next_look.fov_deg = look_a_.fov_deg;
    next_look.camera_height = look_a_.camera_height;
    next_look.zoom = look_a_.zoom;
    next_look.dof_enabled = look_a_.dof_enabled;
    next_look.focal_distance = look_a_.focal_distance;
    next_look.aperture_blur = look_a_.aperture_blur;
    next_look.near_falloff = look_a_.near_falloff;
    next_look.far_falloff = look_a_.far_falloff;
    next_look.shadows_enabled = look_a_.shadows_enabled;
    next_look.texture_tier = look_a_.texture_tier;
    next_look.sprite_folder_override = look_a_.sprite_folder_override;
    next_look.custom_glsl_path = look_a_.custom_glsl_path;
    next_look.show_cutin_overlay = look_a_.show_cutin_overlay;
    next_look.show_pixel_grid = look_a_.show_pixel_grid;
    clamp_hd2d_toybox_look(next_look);

    if (apply_lut) {
        const Hd2dCubeLutSynthParams synth_p = make_weather_mood_lut_synth_params(mood, 17u);
        if (!set_synthesized_lut_a(synth_p, error_out)) {
            return false;
        }
    }
    set_look_a(next_look);
    last_error_.clear();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dToyboxRenderer::set_weather_mood_by_name(
    std::string_view name,
    bool apply_lut,
    std::string* error_out) {
    Hd2dToyboxWeatherMood parsed = look_a_.weather_mood;
    if (!parse_hd2d_toybox_weather_mood(name, parsed)) {
        set_err(error_out, "Invalid weather mood (expected afternoon|sunset|night|rain|snow)");
        last_error_ = (error_out != nullptr) ? *error_out : std::string("Invalid weather mood");
        return false;
    }
    return set_weather_mood_preset(parsed, apply_lut, error_out);
}

bool Hd2dToyboxRenderer::export_look_pack(
    std::size_t slot_index,
    const std::string& dir_utf8,
    std::string* error_out,
    const std::string& repo_root_utf8,
    Hd2dToyboxLookPackResult* result_out) const {
    if (slot_index > 1u) {
        set_err(error_out, "Look Pack slot index out of range (expected 0 or 1)");
        return false;
    }
    const Hd2dToyboxLookSpec& spec = (slot_index == 0u) ? look_a_ : look_b_;
    const Hd2dCubeLut3D* slot_lut = (slot_index == 0u) ? lut_a() : lut_b();
    return export_hd2d_toybox_look_pack(dir_utf8, spec, slot_lut, result_out, error_out, repo_root_utf8);
}

bool Hd2dToyboxRenderer::import_look_pack(
    std::size_t slot_index,
    const std::string& dir_utf8,
    std::string* error_out,
    Hd2dToyboxLookPackResult* result_out) {
    if (slot_index > 1u) {
        set_err(error_out, "Look Pack slot index out of range (expected 0 or 1)");
        return false;
    }
    Hd2dToyboxLookPackResult loaded{};
    if (!import_hd2d_toybox_look_pack(dir_utf8, loaded, error_out)) {
        if (error_out != nullptr && !error_out->empty()) {
            last_error_ = *error_out;
        }
        return false;
    }
    if (slot_index == 0u) {
        set_look_a(loaded.look);
        set_lut_a(&loaded.lut);
    } else {
        set_look_b(loaded.look);
        set_lut_b(&loaded.lut);
    }
    last_error_.clear();
    if (result_out != nullptr) {
        *result_out = std::move(loaded);
    }
    return true;
}

bool Hd2dToyboxRenderer::export_camera_sweep(
    const std::string& dir_utf8,
    const Hd2dToyboxCameraSweepSpec& sweep_spec,
    Hd2dToyboxCameraSweepResult* result_out,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    if (!validate_hd2d_toybox_pack_dir_outside_repo(dir_utf8, error_out, repo_root_utf8)) {
        return false;
    }
    if (width_ == 0u || height_ == 0u || rgba_out_.empty()) {
        set_err(error_out, "Renderer dimensions must be initialized before exporting camera sweep");
        return false;
    }

    std::error_code ec;
    const std::filesystem::path target_dir =
        std::filesystem::absolute(std::filesystem::u8path(dir_utf8), ec).lexically_normal();
    if (ec || target_dir.empty()) {
        set_err(error_out, "Failed normalizing camera sweep output directory");
        return false;
    }

    Hd2dToyboxCameraSweepSpec spec = sweep_spec;
    clamp_hd2d_toybox_camera_sweep_spec(spec);

    struct SavedSweepState {
        Hd2dToyboxLookSpec look_a{};
        Hd2dToyboxLookSpec look_b{};
        std::uint32_t frame_counter = 0u;
        std::uint32_t rng_state = 0x2468ACE1u;
        std::array<Particle, kHd2dToyboxMaxParticles> particles{};
        Hd2dToyboxRenderStats stats{};
        bool depth_dirty = true;
    };
    auto saved = std::make_unique<SavedSweepState>();
    saved->look_a = look_a_;
    saved->look_b = look_b_;
    saved->frame_counter = frame_counter_;
    saved->rng_state = rng_state_;
    saved->particles = particles_;
    saved->stats = last_stats_;
    saved->depth_dirty = depth_dirty_;

    auto restore_state = [&]() {
        look_a_ = saved->look_a;
        look_b_ = saved->look_b;
        frame_counter_ = saved->frame_counter;
        rng_state_ = saved->rng_state;
        particles_ = saved->particles;
        last_stats_ = saved->stats;
        depth_dirty_ = saved->depth_dirty;
    };

    const bool dir_existed = std::filesystem::exists(target_dir, ec);
    if (!dir_existed) {
        std::filesystem::create_directories(target_dir, ec);
        if (ec) {
            set_err(error_out, "Failed creating camera sweep output directory");
            return false;
        }
    }

    auto rollback_partial = [&]() {
        std::error_code r_ec;
        std::filesystem::remove(target_dir / "camera_sweep.json.tmp", r_ec);
        for (std::uint32_t idx = 1u; idx <= spec.frame_count; ++idx) {
            char tmp_name[48]{};
            std::snprintf(tmp_name, sizeof(tmp_name), "sweep_%04u.bmp.tmp", static_cast<unsigned>(idx));
            std::filesystem::remove(target_dir / tmp_name, r_ec);
        }
        if (!dir_existed) {
            std::filesystem::remove_all(target_dir, r_ec);
        }
        restore_state();
    };

    Hd2dToyboxCameraSweepResult res{};
    res.output_dir = target_dir.u8string();
    res.manifest_path = (target_dir / "camera_sweep.json").u8string();
    res.width = width_;
    res.height = height_;
    res.frame_count = spec.frame_count;
    res.showcase_scene = showcase_scene_;
    res.weather_mood = (compare_mode_ == Hd2dToyboxCompareMode::slot_b) ? look_b_.weather_mood : look_a_.weather_mood;
    res.active_backend = active_backend_;
    res.spec = spec;
    res.frames.reserve(spec.frame_count);

    reset_particles();
    for (std::uint32_t i = 0u; i < spec.frame_count; ++i) {
        const float t = (spec.frame_count <= 1u)
            ? 0.0f
            : static_cast<float>(i) / static_cast<float>(spec.frame_count - 1u);
        const float smooth_t = hd2d_toybox_smoothstep(t);
        const CameraKeyframe kf = interpolate_hd2d_toybox_camera_keyframe(spec.start, spec.end, t);
        apply_camera_keyframe_a(kf);
        if (compare_mode_ == Hd2dToyboxCompareMode::slot_b) {
            apply_camera_keyframe_b(kf);
        }
        const std::uint32_t f_num = spec.start_frame_num + i;
        step_frame(f_num);
        if (!render_sandbox_frame()) {
            set_err(error_out, "Camera sweep frame render failed");
            rollback_partial();
            return false;
        }
        char fname[32]{};
        std::snprintf(fname, sizeof(fname), "sweep_%04u.bmp", static_cast<unsigned>(i + 1u));
        const std::filesystem::path bmp_path = target_dir / fname;
        if (!write_bmp_atomic_file(bmp_path, width_, height_, rgba_data(), error_out)) {
            rollback_partial();
            return false;
        }
        Hd2dToyboxCameraSweepFrameInfo fi{};
        fi.index = i + 1u;
        fi.frame_num = f_num;
        fi.t = t;
        fi.smooth_t = smooth_t;
        fi.keyframe = kf;
        fi.frame_hash_fnv1a = last_stats_.frame_hash_fnv1a;
        fi.file = fname;
        res.frames.push_back(std::move(fi));
    }

    std::string json;
    json.reserve(1024u + spec.frame_count * 260u);
    json += "{\"schema\":";
    append_json_escaped(json, kHd2dToyboxCameraSweepSchema);
    json += ",\"format_version\":1,\"sequence_pattern\":\"sweep_%04d.bmp\"";
    json += ",\"interpolation\":\"smoothstep\"";
    {
        char hdr[320]{};
        std::snprintf(
            hdr,
            sizeof(hdr),
            ",\"frame_count\":%u,\"start_frame_num\":%u,\"fps\":%.2f,\"width\":%u,\"height\":%u",
            static_cast<unsigned>(spec.frame_count),
            static_cast<unsigned>(spec.start_frame_num),
            static_cast<double>(spec.fps),
            static_cast<unsigned>(width_),
            static_cast<unsigned>(height_));
        json += hdr;
    }
    json += ",\"compare_mode\":";
    append_json_escaped(json, to_string(compare_mode_));
    json += ",\"showcase_scene\":";
    append_json_escaped(json, to_string(showcase_scene_));
    json += ",\"weather_mood\":";
    append_json_escaped(json, to_string(res.weather_mood));
    json += ",\"weather_tod\":";
    append_json_escaped(json, to_weather_tod_string(res.weather_mood));
    json += ",\"active_backend\":";
    append_json_escaped(json, to_string(res.active_backend));
    json += ",\"start_keyframe\":";
    append_keyframe_json(json, spec.start);
    json += ",\"end_keyframe\":";
    append_keyframe_json(json, spec.end);
    json += ",\"frames\":[";
    for (std::size_t i = 0u; i < res.frames.size(); ++i) {
        if (i > 0u) {
            json.push_back(',');
        }
        const auto& fi = res.frames[i];
        char fbuf[360]{};
        std::snprintf(
            fbuf,
            sizeof(fbuf),
            "{\"index\":%u,\"file\":\"%s\",\"frame_num\":%u,\"t\":%.6f,\"smooth_t\":%.6f,"
            "\"frame_hash\":%llu,\"keyframe\":",
            static_cast<unsigned>(fi.index),
            fi.file.c_str(),
            static_cast<unsigned>(fi.frame_num),
            static_cast<double>(fi.t),
            static_cast<double>(fi.smooth_t),
            static_cast<unsigned long long>(fi.frame_hash_fnv1a));
        json += fbuf;
        append_keyframe_json(json, fi.keyframe);
        json.push_back('}');
    }
    json += "]}\n";

    if (!write_bytes_atomic_file(target_dir / "camera_sweep.json", json, error_out)) {
        rollback_partial();
        return false;
    }

    restore_state();
    if (result_out != nullptr) {
        *result_out = std::move(res);
    }
    last_error_.clear();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dToyboxRenderer::export_mood_matrix(
    const std::string& dir_utf8,
    std::uint32_t frame_num,
    Hd2dToyboxMoodMatrixResult* result_out,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    if (!validate_hd2d_toybox_pack_dir_outside_repo(dir_utf8, error_out, repo_root_utf8)) {
        return false;
    }
    if (width_ == 0u || height_ == 0u || rgba_out_.empty()) {
        set_err(error_out, "Renderer dimensions must be initialized before exporting 5-mood matrix");
        return false;
    }

    std::error_code ec;
    const std::filesystem::path target_dir =
        std::filesystem::absolute(std::filesystem::u8path(dir_utf8), ec).lexically_normal();
    if (ec || target_dir.empty()) {
        set_err(error_out, "Failed normalizing mood matrix output directory");
        return false;
    }

    struct SavedMatrixState {
        Hd2dToyboxLookSpec look_a{};
        Hd2dToyboxLookSpec look_b{};
        Hd2dCubeLut3D lut_a{};
        bool has_lut_a = false;
        bool lut_a_synthesized = false;
        Hd2dToyboxCompareMode compare_mode = Hd2dToyboxCompareMode::slot_a;
        std::uint32_t frame_counter = 0u;
        std::uint32_t rng_state = 0x2468ACE1u;
        std::array<Particle, kHd2dToyboxMaxParticles> particles{};
        Hd2dToyboxRenderStats stats{};
        bool depth_dirty = true;
    };
    auto saved = std::make_unique<SavedMatrixState>();
    saved->look_a = look_a_;
    saved->look_b = look_b_;
    saved->lut_a = lut_a_;
    saved->has_lut_a = has_lut_a_;
    saved->lut_a_synthesized = lut_a_synthesized_;
    saved->compare_mode = compare_mode_;
    saved->frame_counter = frame_counter_;
    saved->rng_state = rng_state_;
    saved->particles = particles_;
    saved->stats = last_stats_;
    saved->depth_dirty = depth_dirty_;

    auto restore_state = [&]() {
        look_a_ = saved->look_a;
        look_b_ = saved->look_b;
        lut_a_ = saved->lut_a;
        has_lut_a_ = saved->has_lut_a;
        lut_a_synthesized_ = saved->lut_a_synthesized;
        gl_lut_dirty_a_ = true;
        cpu_lut_dirty_a_ = true;
        compare_mode_ = saved->compare_mode;
        frame_counter_ = saved->frame_counter;
        rng_state_ = saved->rng_state;
        particles_ = saved->particles;
        last_stats_ = saved->stats;
        depth_dirty_ = saved->depth_dirty;
    };

    const bool dir_existed = std::filesystem::exists(target_dir, ec);
    if (!dir_existed) {
        std::filesystem::create_directories(target_dir, ec);
        if (ec) {
            set_err(error_out, "Failed creating mood matrix output directory");
            return false;
        }
    }

    static constexpr std::array<Hd2dToyboxWeatherMood, 5> kMatrixMoods = {{
        Hd2dToyboxWeatherMood::clear_day,
        Hd2dToyboxWeatherMood::golden_sunset,
        Hd2dToyboxWeatherMood::night_floodlight,
        Hd2dToyboxWeatherMood::rain_derby,
        Hd2dToyboxWeatherMood::snow
    }};

    auto rollback_partial = [&]() {
        std::error_code r_ec;
        std::filesystem::remove(target_dir / "matrix_manifest.json.tmp", r_ec);
        for (const auto mood : kMatrixMoods) {
            const std::string tod(to_weather_tod_string(mood));
            std::filesystem::remove(target_dir / (tod + ".bmp.tmp"), r_ec);
        }
        if (!dir_existed) {
            std::filesystem::remove_all(target_dir, r_ec);
        }
        restore_state();
    };

    const std::uint32_t eff_frame = std::max(1u, frame_num);
    Hd2dToyboxMoodMatrixResult res{};
    res.output_dir = target_dir.u8string();
    res.manifest_path = (target_dir / "matrix_manifest.json").u8string();
    res.width = width_;
    res.height = height_;
    res.frame_num = eff_frame;
    res.showcase_scene = showcase_scene_;
    res.active_backend = active_backend_;
    res.entries.reserve(kMatrixMoods.size());

    for (std::size_t mi = 0u; mi < kMatrixMoods.size(); ++mi) {
        const auto mood = kMatrixMoods[mi];
        const std::string tod(to_weather_tod_string(mood));
        look_a_ = saved->look_a;
        if (!set_weather_mood_preset(mood, true, error_out)) {
            rollback_partial();
            return false;
        }
        set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        reset_particles();
        step_frame(eff_frame);
        if (!render_sandbox_frame()) {
            set_err(error_out, "Mood matrix frame render failed");
            rollback_partial();
            return false;
        }

        const std::string bmp_rel = tod + ".bmp";
        const std::filesystem::path bmp_abs = target_dir / bmp_rel;
        if (!write_bmp_atomic_file(bmp_abs, width_, height_, rgba_data(), error_out)) {
            rollback_partial();
            return false;
        }

        const std::filesystem::path pack_abs = target_dir / tod;
        Hd2dToyboxLookPackResult pack_res{};
        if (!export_look_pack(0u, pack_abs.u8string(), error_out, repo_root_utf8, &pack_res)) {
            rollback_partial();
            return false;
        }

        const std::uint64_t lut_digest = pack_res.lut.entries.empty()
            ? kFnvOffset
            : fnv_bytes(kFnvOffset, pack_res.lut.entries.data(), pack_res.lut.entries.size() * sizeof(Hd2dCubeLutRgb));

        Hd2dToyboxMoodMatrixEntry entry{};
        entry.weather_mood = mood;
        entry.weather_tod = tod;
        entry.label = weather_mood_display_label(mood);
        entry.bmp_path = bmp_abs.u8string();
        entry.pack_dir = pack_abs.u8string();
        entry.look_preset_path = pack_res.look_preset_path;
        entry.cube_path = pack_res.cube_path;
        entry.cdl_path = pack_res.cdl_path;
        entry.lut_size = pack_res.lut.size;
        entry.lut_digest_fnv1a = lut_digest;
        entry.frame_hash_fnv1a = last_stats_.frame_hash_fnv1a;
        res.entries.push_back(std::move(entry));
    }

    std::string json;
    json.reserve(2048u);
    json += "{\"schema\":";
    append_json_escaped(json, kHd2dToyboxMoodMatrixSchema);
    json += ",\"format_version\":1,\"mood_count\":5";
    {
        char hdr[160]{};
        std::snprintf(
            hdr,
            sizeof(hdr),
            ",\"width\":%u,\"height\":%u,\"frame_num\":%u",
            static_cast<unsigned>(width_),
            static_cast<unsigned>(height_),
            static_cast<unsigned>(eff_frame));
        json += hdr;
    }
    json += ",\"showcase_scene\":";
    append_json_escaped(json, to_string(showcase_scene_));
    json += ",\"active_backend\":";
    append_json_escaped(json, to_string(active_backend_));
    json += ",\"moods\":[";
    for (std::size_t mi = 0u; mi < res.entries.size(); ++mi) {
        if (mi > 0u) {
            json.push_back(',');
        }
        const auto& e = res.entries[mi];
        json += "{\"index\":";
        json += std::to_string(mi);
        json += ",\"weather_tod\":";
        append_json_escaped(json, e.weather_tod);
        json += ",\"weather_mood\":";
        append_json_escaped(json, to_string(e.weather_mood));
        json += ",\"label\":";
        append_json_escaped(json, e.label);
        json += ",\"bmp\":";
        append_json_escaped(json, e.weather_tod + ".bmp");
        json += ",\"pack_dir\":";
        append_json_escaped(json, e.weather_tod);
        json += ",\"look_preset\":";
        append_json_escaped(json, e.weather_tod + "/look_preset.json");
        json += ",\"cube\":";
        append_json_escaped(json, e.weather_tod + "/grade.cube");
        json += ",\"cdl\":";
        append_json_escaped(json, e.weather_tod + "/grade.cdl");
        json += ",\"lut_size\":";
        json += std::to_string(e.lut_size);
        json += ",\"lut_digest\":";
        append_json_escaped(json, hex_u64_local(e.lut_digest_fnv1a));
        json += ",\"frame_hash\":";
        json += std::to_string(static_cast<unsigned long long>(e.frame_hash_fnv1a));
        json.push_back('}');
    }
    json += "]}\n";

    if (!write_bytes_atomic_file(target_dir / "matrix_manifest.json", json, error_out)) {
        rollback_partial();
        return false;
    }

    restore_state();
    if (result_out != nullptr) {
        *result_out = std::move(res);
    }
    last_error_.clear();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dToyboxRenderer::export_resolve_reference_bundle(
    const std::string& dir_utf8,
    std::uint32_t frame_num,
    Hd2dToyboxResolveBundleResult* result_out,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    return export_resolve_reference_bundle_impl(&dir_utf8, frame_num, result_out, error_out, repo_root_utf8);
}

bool Hd2dToyboxRenderer::export_resolve_reference_bundle_impl(
    const std::string* dir_utf8_or_null,
    std::uint32_t frame_num,
    Hd2dToyboxResolveBundleResult* result_out,
    std::string* error_out,
    const std::string& repo_root_utf8) {
    const bool write_files = (dir_utf8_or_null != nullptr);
    if (write_files && !validate_hd2d_toybox_pack_dir_outside_repo(*dir_utf8_or_null, error_out, repo_root_utf8)) {
        return false;
    }
    if (width_ == 0u || height_ == 0u || rgba_out_.empty()) {
        set_err(error_out, "Renderer dimensions must be initialized before exporting Resolve reference bundle");
        return false;
    }

    static constexpr std::array<const char*, 8> kBundleFiles = {{
        "classic_ref.bmp",
        "hd2d_ref.bmp",
        "depth_ref.bmp",
        "look.cube",
        "look.cdl",
        "camera_sweep.json",
        "resolve_import_guide.txt",
        "resolve_bundle.json"
    }};
    std::error_code ec;
    std::filesystem::path target_dir;
    if (write_files) {
        target_dir = std::filesystem::absolute(std::filesystem::u8path(*dir_utf8_or_null), ec).lexically_normal();
        if (ec || target_dir.empty()) {
            set_err(error_out, "Failed normalizing Resolve reference bundle output directory");
            return false;
        }
        for (const char* fname : kBundleFiles) {
            const std::filesystem::path fp = target_dir / fname;
            const std::filesystem::file_status st = std::filesystem::symlink_status(fp, ec);
            if (!ec && std::filesystem::is_symlink(st)) {
                set_err(error_out, std::string("Refusing Resolve bundle target file that is a symlink: ") + fp.u8string());
                return false;
            }
        }
    }

    const std::filesystem::path classic_path = target_dir / "classic_ref.bmp";
    const std::filesystem::path hd2d_path = target_dir / "hd2d_ref.bmp";
    const std::filesystem::path depth_path = target_dir / "depth_ref.bmp";
    const std::filesystem::path cube_path = target_dir / "look.cube";
    const std::filesystem::path cdl_path = target_dir / "look.cdl";
    const std::filesystem::path sweep_path = target_dir / "camera_sweep.json";
    const std::filesystem::path guide_path = target_dir / "resolve_import_guide.txt";
    const std::filesystem::path manifest_path = target_dir / "resolve_bundle.json";

    if (write_files && !validate_hd2d_cube_lut_export_path(cube_path.u8string(), error_out, repo_root_utf8)) {
        return false;
    }

    struct SavedBundleState {
        Hd2dToyboxLookSpec look_a{};
        Hd2dToyboxLookSpec look_b{};
        Hd2dToyboxCompareMode compare_mode = Hd2dToyboxCompareMode::slot_a;
        std::uint32_t frame_counter = 0u;
        std::uint32_t rng_state = 0x2468ACE1u;
        std::array<Particle, kHd2dToyboxMaxParticles> particles{};
        Hd2dToyboxRenderStats stats{};
        bool depth_dirty = true;
    };
    auto saved = std::make_unique<SavedBundleState>();
    saved->look_a = look_a_;
    saved->look_b = look_b_;
    saved->compare_mode = compare_mode_;
    saved->frame_counter = frame_counter_;
    saved->rng_state = rng_state_;
    saved->particles = particles_;
    saved->stats = last_stats_;
    saved->depth_dirty = depth_dirty_;

    auto restore_state = [&]() {
        look_a_ = saved->look_a;
        look_b_ = saved->look_b;
        compare_mode_ = saved->compare_mode;
        frame_counter_ = saved->frame_counter;
        rng_state_ = saved->rng_state;
        particles_ = saved->particles;
        last_stats_ = saved->stats;
        depth_dirty_ = saved->depth_dirty;
    };

    const std::uint32_t eff_frame = (frame_num > 0u) ? frame_num : std::max(1u, saved->frame_counter);
    const bool use_slot_b = (saved->compare_mode == Hd2dToyboxCompareMode::slot_b);
    Hd2dToyboxLookSpec active_spec = use_slot_b ? saved->look_b : saved->look_a;
    clamp_hd2d_toybox_look(active_spec);

    const Hd2dCubeLut3D* slot_lut = nullptr;
    if (use_slot_b && has_lut_b_) {
        slot_lut = &lut_b_;
    } else if (has_lut_a_) {
        slot_lut = &lut_a_;
    }

    Hd2dCubeLut3D eff_lut{};
    if (slot_lut != nullptr && slot_lut->is_valid()) {
        eff_lut = *slot_lut;
    } else {
        Hd2dCubeLutMoodPreset mood_lut_p = Hd2dCubeLutMoodPreset::classic_neutral;
        const Hd2dCubeLutSynthParams synth_p =
            (!active_spec.lut_mood_preset.empty() &&
             parse_hd2d_cube_lut_mood_preset(active_spec.lut_mood_preset, mood_lut_p))
            ? make_preset_cube_lut_synth_params(mood_lut_p, 17u)
            : make_weather_mood_lut_synth_params(active_spec.weather_mood, 17u);
        if (!synthesize_hd2d_cube_lut_into(synth_p, eff_lut, error_out)) {
            return false;
        }
    }

    const std::string cube_text = serialize_hd2d_cube_lut_text(eff_lut);
    const std::string cdl_text = serialize_hd2d_toybox_cdl_xml(active_spec);
    if (cube_text.empty() || cdl_text.empty()) {
        set_err(error_out, "Failed serializing Resolve bundle LUT or CDL payload");
        return false;
    }

    const bool dir_existed = write_files ? std::filesystem::exists(target_dir, ec) : true;
    if (write_files && !dir_existed) {
        std::filesystem::create_directories(target_dir, ec);
        if (ec) {
            set_err(error_out, "Failed creating Resolve reference bundle output directory");
            return false;
        }
    }

    auto rollback_partial = [&]() {
        if (write_files) {
            std::error_code r_ec;
            for (const char* fname : kBundleFiles) {
                std::filesystem::remove(target_dir / (std::string(fname) + ".tmp"), r_ec);
            }
            if (!dir_existed) {
                std::filesystem::remove_all(target_dir, r_ec);
            }
        }
        restore_state();
    };

    auto render_ref_frame = [&](Hd2dToyboxCompareMode mode, const std::filesystem::path& out_bmp, std::uint64_t& out_hash) -> bool {
        look_a_ = active_spec;
        particles_ = saved->particles;
        rng_state_ = saved->rng_state;
        set_compare_mode(mode);
        step_frame(eff_frame);
        if (!render_sandbox_frame()) {
            set_err(error_out, "Resolve reference bundle frame render failed");
            return false;
        }
        out_hash = last_stats_.frame_hash_fnv1a;
        if (!write_files) {
            return true;
        }
        return write_bmp_atomic_file(out_bmp, width_, height_, rgba_data(), error_out);
    };

    std::uint64_t classic_hash = 0u;
    std::uint64_t hd2d_hash = 0u;
    std::uint64_t depth_hash = 0u;
    if (!render_ref_frame(Hd2dToyboxCompareMode::classic_original, classic_path, classic_hash) ||
        !render_ref_frame(use_slot_b ? Hd2dToyboxCompareMode::slot_b : Hd2dToyboxCompareMode::slot_a, hd2d_path, hd2d_hash) ||
        !render_ref_frame(Hd2dToyboxCompareMode::depth_map, depth_path, depth_hash)) {
        rollback_partial();
        return false;
    }

    const Hd2dToyboxBackend eff_backend = active_backend_;
    restore_state();

    Hd2dToyboxCameraSweepSpec sweep_spec = make_default_hd2d_toybox_camera_sweep(active_spec);
    sweep_spec.start_frame_num = eff_frame;
    clamp_hd2d_toybox_camera_sweep_spec(sweep_spec);

    std::string sweep_json;
    sweep_json.reserve(1024u + sweep_spec.frame_count * 220u);
    sweep_json += "{\"schema\":";
    append_json_escaped(sweep_json, kHd2dToyboxCameraSweepSchema);
    sweep_json += ",\"format_version\":1,\"interpolation\":\"smoothstep\"";
    {
        char hdr[320]{};
        std::snprintf(
            hdr,
            sizeof(hdr),
            ",\"frame_count\":%u,\"start_frame_num\":%u,\"fps\":%.2f,\"width\":%u,\"height\":%u",
            static_cast<unsigned>(sweep_spec.frame_count),
            static_cast<unsigned>(sweep_spec.start_frame_num),
            static_cast<double>(sweep_spec.fps),
            static_cast<unsigned>(width_),
            static_cast<unsigned>(height_));
        sweep_json += hdr;
    }
    sweep_json += ",\"showcase_scene\":";
    append_json_escaped(sweep_json, to_string(showcase_scene_));
    sweep_json += ",\"weather_mood\":";
    append_json_escaped(sweep_json, to_string(active_spec.weather_mood));
    sweep_json += ",\"weather_tod\":";
    append_json_escaped(sweep_json, to_weather_tod_string(active_spec.weather_mood));
    sweep_json += ",\"active_backend\":";
    append_json_escaped(sweep_json, to_string(eff_backend));
    sweep_json += ",\"start_keyframe\":";
    append_keyframe_json(sweep_json, sweep_spec.start);
    sweep_json += ",\"end_keyframe\":";
    append_keyframe_json(sweep_json, sweep_spec.end);
    sweep_json += ",\"frames\":[";
    for (std::uint32_t i = 0u; i < sweep_spec.frame_count; ++i) {
        if (i > 0u) {
            sweep_json.push_back(',');
        }
        const float t = (sweep_spec.frame_count <= 1u)
            ? 0.0f
            : static_cast<float>(i) / static_cast<float>(sweep_spec.frame_count - 1u);
        const float smooth_t = hd2d_toybox_smoothstep(t);
        const CameraKeyframe kf = interpolate_hd2d_toybox_camera_keyframe(sweep_spec.start, sweep_spec.end, t);
        char fbuf[192]{};
        std::snprintf(
            fbuf,
            sizeof(fbuf),
            "{\"index\":%u,\"frame_num\":%u,\"t\":%.6f,\"smooth_t\":%.6f,\"keyframe\":",
            static_cast<unsigned>(i + 1u),
            static_cast<unsigned>(sweep_spec.start_frame_num + i),
            static_cast<double>(t),
            static_cast<double>(smooth_t));
        sweep_json += fbuf;
        append_keyframe_json(sweep_json, kf);
        sweep_json.push_back('}');
    }
    sweep_json += "]}\n";

    std::string guide_txt;
    guide_txt.reserve(1536u);
    guide_txt += "Captain Tsubasa II HD-2D Look-Dev Toybox — DaVinci Resolve Reference Bundle\n";
    guide_txt += "=========================================================================\n\n";
    guide_txt += "Look Name    : " + active_spec.look_name + "\n";
    guide_txt += "Scene        : " + std::string(to_string(showcase_scene_)) + "\n";
    guide_txt += "Weather Mood : " + std::string(to_string(active_spec.weather_mood)) +
                 " (" + std::string(to_weather_tod_string(active_spec.weather_mood)) + ")\n";
    guide_txt += "Resolution   : " + std::to_string(width_) + "x" + std::to_string(height_) +
                 " (frame " + std::to_string(eff_frame) + ")\n\n";
    guide_txt += "Bundle Contents:\n";
    guide_txt += "  - classic_ref.bmp        : Flat ungraded Classic reference frame\n";
    guide_txt += "  - hd2d_ref.bmp           : Current HD-2D graded target frame\n";
    guide_txt += "  - depth_ref.bmp          : Optical DoF depth heatmap (emerald=focus, amber=near, blue=far)\n";
    guide_txt += "  - look.cube              : 3D LUT (" + std::to_string(eff_lut.size) + "^3 DaVinci .cube)\n";
    guide_txt += "  - look.cdl               : ASC-CDL v1.01 XML grade\n";
    guide_txt += "  - camera_sweep.json      : Smoothstep camera turntable keyframe schedule\n";
    guide_txt += "  - resolve_bundle.json    : Bundle manifest & full Toybox look parameters\n\n";
    guide_txt += "DaVinci Resolve Setup Steps:\n";
    guide_txt += "  1. Import classic_ref.bmp, hd2d_ref.bmp, and depth_ref.bmp into the Media Pool.\n";
    guide_txt += "  2. Place classic_ref.bmp on V1 and hd2d_ref.bmp on V2 (or load as Reference Stills)\n";
    guide_txt += "     to compare ungraded Classic pixels against the HD-2D look.\n";
    guide_txt += "  3. In the Color page, load look.cube onto a serial node as a 3D LUT or import\n";
    guide_txt += "     look.cdl via Color -> Color Decision List -> Import CDL.\n";
    guide_txt += "  4. Use depth_ref.bmp as a visual matte guide when tuning DoF blur and haze.\n";
    guide_txt += "  5. Export your updated .cube LUT or .cdl XML outside the Git repository and\n";
    guide_txt += "     load it back in the HD-2D Toybox Control Deck.\n";

    const std::uint64_t lut_digest = eff_lut.entries.empty()
        ? kFnvOffset
        : fnv_bytes(kFnvOffset, eff_lut.entries.data(), eff_lut.entries.size() * sizeof(Hd2dCubeLutRgb));

    Hd2dToyboxLookSpec packed_spec = active_spec;
    packed_spec.lut_cube_path = "look.cube";

    std::string bundle_json;
    bundle_json.reserve(2048u);
    bundle_json += "{\"schema\":";
    append_json_escaped(bundle_json, kHd2dToyboxResolveBundleSchema);
    bundle_json += ",\"format_version\":1,\"look_name\":";
    append_json_escaped(bundle_json, active_spec.look_name);
    {
        char hdr[220]{};
        std::snprintf(
            hdr,
            sizeof(hdr),
            ",\"width\":%u,\"height\":%u,\"frame_num\":%u,\"lut_size\":%u",
            static_cast<unsigned>(width_),
            static_cast<unsigned>(height_),
            static_cast<unsigned>(eff_frame),
            static_cast<unsigned>(eff_lut.size));
        bundle_json += hdr;
    }
    bundle_json += ",\"lut_digest\":";
    append_json_escaped(bundle_json, hex_u64_local(lut_digest));
    bundle_json += ",\"showcase_scene\":";
    append_json_escaped(bundle_json, to_string(showcase_scene_));
    bundle_json += ",\"weather_mood\":";
    append_json_escaped(bundle_json, to_string(active_spec.weather_mood));
    bundle_json += ",\"weather_tod\":";
    append_json_escaped(bundle_json, to_weather_tod_string(active_spec.weather_mood));
    bundle_json += ",\"active_backend\":";
    append_json_escaped(bundle_json, to_string(eff_backend));
    bundle_json += ",\"frame_hashes\":{\"classic_ref\":";
    bundle_json += std::to_string(static_cast<unsigned long long>(classic_hash));
    bundle_json += ",\"hd2d_ref\":";
    bundle_json += std::to_string(static_cast<unsigned long long>(hd2d_hash));
    bundle_json += ",\"depth_ref\":";
    bundle_json += std::to_string(static_cast<unsigned long long>(depth_hash));
    bundle_json += "},\"files\":{\"classic_ref\":\"classic_ref.bmp\",\"hd2d_ref\":\"hd2d_ref.bmp\","
                   "\"depth_ref\":\"depth_ref.bmp\",\"cube\":\"look.cube\",\"cdl\":\"look.cdl\","
                   "\"camera_sweep\":\"camera_sweep.json\",\"import_guide\":\"resolve_import_guide.txt\","
                   "\"manifest\":\"resolve_bundle.json\"},\"look\":";
    bundle_json += serialize_hd2d_toybox_look_json(packed_spec);
    bundle_json += "}\n";

    if (write_files) {
        if (!write_bytes_atomic_file(cube_path, cube_text, error_out) ||
            !write_bytes_atomic_file(cdl_path, cdl_text, error_out) ||
            !write_bytes_atomic_file(sweep_path, sweep_json, error_out) ||
            !write_bytes_atomic_file(guide_path, guide_txt, error_out) ||
            !write_bytes_atomic_file(manifest_path, bundle_json, error_out)) {
            rollback_partial();
            return false;
        }
    } else {
        Hd2dCubeLut3D check_lut{};
        Hd2dToyboxAscCdl check_cdl{};
        if (!parse_hd2d_cube_lut_text(cube_text, check_lut, error_out) ||
            !parse_hd2d_toybox_cdl_xml(cdl_text, check_cdl, error_out) ||
            sweep_json.empty() ||
            guide_txt.empty() ||
            bundle_json.empty()) {
            return false;
        }
    }

    if (result_out != nullptr) {
        result_out->output_dir = target_dir.u8string();
        result_out->manifest_path = manifest_path.u8string();
        result_out->classic_ref_path = classic_path.u8string();
        result_out->hd2d_ref_path = hd2d_path.u8string();
        result_out->depth_ref_path = depth_path.u8string();
        result_out->cube_path = cube_path.u8string();
        result_out->cdl_path = cdl_path.u8string();
        result_out->camera_sweep_path = sweep_path.u8string();
        result_out->import_guide_path = guide_path.u8string();
        result_out->width = width_;
        result_out->height = height_;
        result_out->frame_num = eff_frame;
        result_out->lut_size = eff_lut.size;
        result_out->lut_digest_fnv1a = lut_digest;
        result_out->classic_frame_hash_fnv1a = classic_hash;
        result_out->hd2d_frame_hash_fnv1a = hd2d_hash;
        result_out->depth_frame_hash_fnv1a = depth_hash;
        result_out->showcase_scene = showcase_scene_;
        result_out->weather_mood = active_spec.weather_mood;
        result_out->active_backend = eff_backend;
    }
    last_error_.clear();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dToyboxRenderer::set_custom_fragment_shader_source(
    std::string_view fs_source,
    std::string* error_out) {
    if (!validate_hd2d_gl33_fragment_shader_source(fs_source, false, error_out)) {
        if (error_out != nullptr && !error_out->empty()) {
            last_error_ = *error_out;
        }
        return false;
    }
    if (requested_backend_ == Hd2dToyboxBackend::cpu) {
        static constexpr std::string_view kCpuMsg =
            "Custom GLSL shader compilation requires OpenGL 3.3 backend (currently cpu)";
        last_error_ = std::string(kCpuMsg);
        set_err(error_out, kCpuMsg);
        return false;
    }
    std::string gl_err;
    if (!ensure_gl_pass_ready(&gl_err)) {
        last_error_ = gl_err;
        set_err(error_out, gl_err);
        return false;
    }
    active_backend_ = Hd2dToyboxBackend::gl33;
    backend_diagnostic_ = gl_pass_->status().diagnostic;

    std::string shader_err;
    if (!gl_pass_->set_custom_fragment_shader(fs_source, &shader_err)) {
        last_error_ = shader_err;
        set_err(error_out, shader_err);
        return false;
    }
    last_error_.clear();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

void Hd2dToyboxRenderer::clear_custom_fragment_shader() noexcept {
    if (gl_pass_) {
        gl_pass_->clear_custom_fragment_shader();
    }
}

bool Hd2dToyboxRenderer::using_custom_shader() const noexcept {
    return active_backend_ == Hd2dToyboxBackend::gl33 &&
           gl_pass_ != nullptr &&
           gl_pass_->status().using_custom_shader;
}

bool Hd2dToyboxRenderer::set_custom_sprite_rgba(
    std::size_t slot_index,
    std::uint32_t w,
    std::uint32_t h,
    const std::uint8_t* rgba,
    std::size_t rgba_size) {
    if (slot_index >= kHd2dToyboxCustomSpriteSlots) {
        return false;
    }
    if (rgba == nullptr || rgba_size == 0u || w == 0u || h == 0u) {
        custom_sprites_[slot_index] = CustomSpriteBuffer{};
        return true;
    }
    const std::size_t expected = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u;
    if (w > 256u || h > 256u || rgba_size != expected) {
        return false;
    }
    custom_sprites_[slot_index].w = w;
    custom_sprites_[slot_index].h = h;
    custom_sprites_[slot_index].rgba.assign(rgba, rgba + expected);
    depth_dirty_ = true;
    return true;
}

void Hd2dToyboxRenderer::clear_custom_sprites() noexcept {
    for (auto& s : custom_sprites_) {
        s.w = 0u;
        s.h = 0u;
        s.rgba.clear();
    }
    depth_dirty_ = true;
}

void Hd2dToyboxRenderer::reset_particles() noexcept {
    for (auto& p : particles_) {
        p = Particle{};
    }
}

void Hd2dToyboxRenderer::trigger_particle_burst(Hd2dToyboxBurstKind kind, float intensity) noexcept {
    const float clamped_i = clampf(intensity, 0.1f, 2.0f);
    const std::size_t spawn_target =
        (kind == Hd2dToyboxBurstKind::rain_splash) ? 32u :
        ((kind == Hd2dToyboxBurstKind::snow_flake) ? 24u : 18u);
    std::size_t spawned = 0u;
    for (Particle& p : particles_) {
        if (p.active) {
            continue;
        }
        const std::uint32_t r1 = xorshift32(rng_state_);
        const std::uint32_t r2 = xorshift32(rng_state_);
        const float u1 = static_cast<float>(r1 & 0xFFFFu) / 65535.0f;
        const float u2 = static_cast<float>(r2 & 0xFFFFu) / 65535.0f;
        p.active = true;
        p.kind = kind;
        if (kind == Hd2dToyboxBurstKind::turf_dust) {
            p.x = 0.44f + (u1 - 0.5f) * 0.08f;
            p.y = 0.67f + (u2 - 0.5f) * 0.04f;
            p.z = 0.50f;
            p.vx = (u1 - 0.5f) * 0.012f * clamped_i;
            p.vy = -(0.005f + u2 * 0.010f) * clamped_i;
            p.max_life = 28u;
        } else if (kind == Hd2dToyboxBurstKind::kick_spark) {
            p.x = 0.54f + (u1 - 0.5f) * 0.05f;
            p.y = 0.63f + (u2 - 0.5f) * 0.04f;
            p.z = 0.52f;
            const float ang = u1 * 2.0f * kPi;
            const float spd = (0.006f + u2 * 0.014f) * clamped_i;
            p.vx = std::cos(ang) * spd;
            p.vy = std::sin(ang) * spd;
            p.max_life = 22u;
        } else if (kind == Hd2dToyboxBurstKind::snow_flake) {
            p.x = u1;
            p.y = 0.08f + u2 * 0.74f;
            p.z = clampf(0.15f + u2 * 0.70f, 0.1f, 0.9f);
            p.vx = (u1 - 0.5f) * 0.006f;
            p.vy = (0.006f + u2 * 0.008f) * clamped_i;
            p.max_life = 44u;
        } else {
            p.x = u1;
            p.y = 0.25f + u2 * 0.55f;
            p.z = clampf(0.15f + u2 * 0.70f, 0.1f, 0.9f);
            p.vx = -0.003f;
            p.vy = 0.024f * clamped_i;
            p.max_life = 26u;
        }
        p.life = p.max_life;
        if (++spawned >= spawn_target) {
            break;
        }
    }
}

void Hd2dToyboxRenderer::step_frame(std::uint32_t frame_index) noexcept {
    frame_counter_ = frame_index;
    depth_dirty_ = true;
    const float rain_d = (compare_mode_ == Hd2dToyboxCompareMode::slot_b)
        ? look_b_.rain_density : look_a_.rain_density;
    const float snow_d = (compare_mode_ == Hd2dToyboxCompareMode::slot_b)
        ? look_b_.snow_density : look_a_.snow_density;
    if (rain_d > 0.08f && (frame_index % 2u) == 0u) {
        trigger_particle_burst(Hd2dToyboxBurstKind::rain_splash, rain_d);
    }
    if (snow_d > 0.08f && (frame_index % 2u) == 0u) {
        trigger_particle_burst(Hd2dToyboxBurstKind::snow_flake, snow_d);
    }
    for (Particle& p : particles_) {
        if (!p.active) {
            continue;
        }
        p.x += p.vx;
        p.y += p.vy;
        if (p.kind == Hd2dToyboxBurstKind::turf_dust) {
            p.vy += 0.0005f;
        } else if (p.kind == Hd2dToyboxBurstKind::snow_flake) {
            p.x += 0.0012f * std::sin(static_cast<float>(frame_index + p.life) * 0.25f);
        }
        if (p.life <= 1u || p.x < -0.05f || p.x > 1.05f || p.y < -0.05f || p.y > 1.05f) {
            p.active = false;
            p.life = 0u;
        } else {
            --p.life;
        }
    }
}

void Hd2dToyboxRenderer::render_view_into(
    const Hd2dToyboxLookSpec& spec,
    const Hd2dCubeLut3D* lut,
    bool classic_flat,
    bool skip_postprocess,
    std::vector<std::uint8_t>& target_rgba,
    std::size_t vp_x0,
    std::size_t vp_w) noexcept {
    const std::size_t stride_w = width_;
    const std::size_t h = height_;
    if (stride_w == 0u || h == 0u || target_rgba.size() < stride_w * h * 4u) {
        return;
    }
    const std::size_t sub_x0 = (vp_w == 0u) ? 0u : std::min(vp_x0, stride_w);
    const std::size_t sub_w = (vp_w == 0u) ? stride_w : std::min(vp_w, stride_w - sub_x0);
    if (sub_w == 0u) {
        return;
    }

    const CameraMetrics cam = compute_camera_metrics(spec, frame_counter_, classic_flat, showcase_scene_);
    const float tilt_norm = cam.tilt_norm;
    const std::size_t horizon_y = static_cast<std::size_t>(std::lround(cam.horizon_frac * static_cast<float>(h)));
    const float eff_zoom = cam.eff_zoom;
    const float horizon_frac = cam.horizon_frac;
    const float anim_phase = cam.anim_phase;
    const float run_bob = cam.run_bob;
    const SceneStage stage = build_scene_stage(showcase_scene_, eff_zoom, anim_phase, run_bob);
    const float scale_basis = (sub_w < stride_w)
        ? std::min(static_cast<float>(sub_w) / 640.0f, static_cast<float>(h) / 360.0f)
        : (static_cast<float>(h) / 360.0f);
    const float sprite_scale_basis = (sub_w < stride_w)
        ? std::min(static_cast<float>(sub_w) / 480.0f, static_cast<float>(h) / 270.0f)
        : (static_cast<float>(h) / 270.0f);
    const PitchProj proj{
        stride_w,
        sub_x0,
        sub_w,
        h,
        horizon_y,
        eff_zoom,
        scale_basis,
        stage.cam.pan_x,
        stage.cam.pitch_zoom,
        classic_flat};

    // 1. Background sky + distant stadium stands + perimeter ad-boards + perspective mowed grass pitch + depth buffer
    for (std::size_t y = 0u; y < h; ++y) {
        const float vy = static_cast<float>(y) / static_cast<float>(h);
        for (std::size_t x = sub_x0; x < sub_x0 + sub_w; ++x) {
            const std::size_t local_x = x - sub_x0;
            const float vx = static_cast<float>(local_x) / static_cast<float>(sub_w);
            const std::size_t idx = y * stride_w + x;
            float r = 0.0f, g = 0.0f, b = 0.0f;
            float depth = 0.95f;

            if (y < horizon_y) {
                const float sky_t = static_cast<float>(y) / static_cast<float>(std::max<std::size_t>(1u, horizon_y));
                if (classic_flat) {
                    r = 0.26f;
                    g = 0.58f;
                    b = 0.96f;
                    if (y + 18u >= horizon_y) {
                        const bool stand_band = ((local_x / 10u + y / 4u) % 3u) != 0u;
                        r = stand_band ? 0.82f : 0.28f;
                        g = stand_band ? 0.84f : 0.34f;
                        b = stand_band ? 0.90f : 0.46f;
                    }
                } else {
                    if (spec.weather_mood == Hd2dToyboxWeatherMood::night_floodlight ||
                        spec.weather_mood == Hd2dToyboxWeatherMood::rain_derby) {
                        r = 0.05f + 0.08f * sky_t;
                        g = 0.09f + 0.12f * sky_t;
                        b = 0.20f + 0.18f * sky_t;
                    } else if (spec.weather_mood == Hd2dToyboxWeatherMood::golden_sunset) {
                        r = 0.44f + 0.48f * sky_t;
                        g = 0.24f + 0.36f * sky_t;
                        b = 0.36f + 0.14f * sky_t;
                    } else if (spec.weather_mood == Hd2dToyboxWeatherMood::snow) {
                        r = 0.44f + 0.26f * sky_t;
                        g = 0.52f + 0.26f * sky_t;
                        b = 0.66f + 0.22f * sky_t;
                    } else {
                        r = 0.18f + 0.32f * sky_t;
                        g = 0.48f + 0.28f * sky_t;
                        b = 0.86f + 0.10f * sky_t;
                    }
                    // Floodlight pylon towers at left/right stadium corners
                    const bool left_pylon = std::fabs(vx - 0.16f) < 0.008f && vy >= 0.07f;
                    const bool right_pylon = std::fabs(vx - 0.84f) < 0.008f && vy >= 0.07f;
                    const bool lamp_head = (std::fabs(vx - 0.16f) < 0.025f || std::fabs(vx - 0.84f) < 0.025f) &&
                                           vy >= 0.065f && vy <= 0.105f;
                    if (lamp_head) {
                        const float glow = 0.55f + 0.45f * std::min(1.0f, spec.floodlight_intensity);
                        r = 0.92f * glow;
                        g = 0.94f * glow;
                        b = 0.98f * glow;
                    } else if (left_pylon || right_pylon) {
                        r = 0.14f;
                        g = 0.16f;
                        b = 0.22f;
                    }
                    // Stadium stands silhouette band + crowd flecks
                    const float stand_top = horizon_frac - 0.09f;
                    if (vy >= stand_top) {
                        const bool seat_dot = (((local_x / 5u) * 13u + (y / 3u) * 7u) % 11u) < 4u;
                        r = seat_dot ? 0.62f : 0.22f;
                        g = seat_dot ? 0.64f : 0.25f;
                        b = seat_dot ? 0.72f : 0.34f;
                    }
                }
                depth = 0.92f;
            } else {
                const float ground_v = static_cast<float>(y - horizon_y) /
                                       static_cast<float>(std::max<std::size_t>(1u, h - horizon_y));
                const float persp_z = classic_flat
                    ? ground_v
                    : clampf(0.16f + ground_v * (0.84f + 0.20f * tilt_norm), 0.12f, 1.0f);
                depth = proj.ground_depth(ground_v);

                const float base_div = classic_flat ? 1.0f : (0.35f + ground_v * 0.95f) / eff_zoom;
                const float proj_div = base_div * stage.cam.pitch_zoom;
                const float world_x = (vx - 0.5f) / std::max(0.20f, proj_div) + 0.5f - stage.cam.pan_x;
                const float world_z = persp_z * 14.0f;

                const int stripe = static_cast<int>(std::floor(world_x * 11.0f)) & 1;
                if (classic_flat) {
                    r = (stripe != 0) ? 0.08f : 0.14f;
                    g = (stripe != 0) ? 0.64f : 0.72f;
                    b = (stripe != 0) ? 0.16f : 0.20f;
                } else {
                    const float detail_boost =
                        (spec.texture_tier == Hd2dToyboxTextureTier::detailed_2x ||
                         spec.texture_tier == Hd2dToyboxTextureTier::hybrid)
                            ? 0.03f * std::sin(world_x * 90.0f) * std::cos(world_z * 6.0f)
                            : 0.0f;
                    const float frost = (spec.weather_mood == Hd2dToyboxWeatherMood::snow)
                        ? std::max(0.25f, spec.snow_density)
                        : (spec.snow_density * 0.75f);
                    r = ((stripe != 0) ? 0.07f : 0.12f) + detail_boost + frost * 0.18f;
                    g = ((stripe != 0) ? 0.56f : 0.66f) + detail_boost * 1.4f + frost * 0.14f;
                    b = ((stripe != 0) ? 0.14f : 0.18f) + frost * 0.26f;
                }

                // Perimeter ad-boards along far touchline (ground_v in [0.00, 0.065]).
                if (ground_v < 0.065f && world_x >= 0.04f && world_x <= 0.96f) {
                    const float board_u = (world_x - 0.04f) / 0.92f;
                    const float board_v = ground_v / 0.065f;
                    const float scaled_panel = board_u * 8.0f;
                    const int panel_idx = static_cast<int>(std::floor(scaled_panel)) & 3;
                    const float panel_u = scaled_panel - std::floor(scaled_panel);
                    if (board_v < 0.14f || board_v > 0.88f || panel_u < 0.05f || panel_u > 0.95f) {
                        r = 0.12f;
                        g = 0.14f;
                        b = 0.20f;
                    } else if (classic_flat) {
                        const bool alt_panel = (panel_idx & 1) != 0;
                        const bool emblem = board_v > 0.34f && board_v < 0.66f && panel_u > 0.22f && panel_u < 0.78f;
                        r = emblem ? 0.92f : (alt_panel ? 0.72f : 0.14f);
                        g = emblem ? 0.92f : (alt_panel ? 0.18f : 0.32f);
                        b = emblem ? 0.95f : (alt_panel ? 0.22f : 0.74f);
                    } else {
                        const bool motif =
                            (board_v > 0.32f && board_v < 0.68f && panel_u > 0.18f && panel_u < 0.82f) &&
                            (((static_cast<int>(panel_u * 6.0f) + static_cast<int>(board_v * 3.0f)) & 1) == 0);
                        const float led_boost = 1.0f + std::min(0.45f, spec.floodlight_intensity * 0.25f);
                        if (panel_idx == 0) {
                            r = (motif ? 0.94f : 0.10f) * led_boost;
                            g = (motif ? 0.96f : 0.30f) * led_boost;
                            b = (motif ? 0.98f : 0.78f) * led_boost;
                        } else if (panel_idx == 1) {
                            r = (motif ? 0.96f : 0.76f) * led_boost;
                            g = (motif ? 0.80f : 0.14f) * led_boost;
                            b = (motif ? 0.22f : 0.18f) * led_boost;
                        } else if (panel_idx == 2) {
                            r = (motif ? 0.94f : 0.10f) * led_boost;
                            g = (motif ? 0.96f : 0.52f) * led_boost;
                            b = (motif ? 0.90f : 0.28f) * led_boost;
                        } else {
                            r = (motif ? 0.24f : 0.12f) * led_boost;
                            g = (motif ? 0.80f : 0.16f) * led_boost;
                            b = (motif ? 0.96f : 0.34f) * led_boost;
                        }
                    }
                    depth = 0.89f;
                } else {
                    // Crisp white pitch markings (touchlines, goal lines, halfway, center circle, penalty boxes).
                    const bool in_pitch_x = world_x >= 0.105f && world_x <= 0.895f;
                    const bool in_pitch_v = ground_v >= 0.080f && ground_v <= 0.905f;
                    const bool on_half = in_pitch_v && std::fabs(world_x - 0.50f) < 0.007f;
                    const bool on_touch = in_pitch_x && (std::fabs(ground_v - 0.085f) < 0.012f || std::fabs(ground_v - 0.900f) < 0.014f);
                    const bool on_goal_line = in_pitch_v && (std::fabs(world_x - 0.110f) < 0.007f || std::fabs(world_x - 0.890f) < 0.007f);
                    const bool in_box_v = ground_v >= 0.24f && ground_v <= 0.78f;
                    const bool on_box_h = (world_x >= 0.110f && world_x <= 0.250f) || (world_x >= 0.750f && world_x <= 0.890f);
                    const bool on_box_top_bot = on_box_h && (std::fabs(ground_v - 0.24f) < 0.011f || std::fabs(ground_v - 0.78f) < 0.011f);
                    const bool on_box_edge = in_box_v && (std::fabs(world_x - 0.250f) < 0.006f || std::fabs(world_x - 0.750f) < 0.006f);
                    const bool on_mid_arc = std::fabs(std::hypot((world_x - 0.50f) * 1.15f, (ground_v - 0.50f)) - 0.15f) < 0.011f;
                    const bool on_pen_spot =
                        (std::hypot((world_x - 0.195f) * 1.1f, ground_v - 0.51f) < 0.014f) ||
                        (std::hypot((world_x - 0.805f) * 1.1f, ground_v - 0.51f) < 0.014f) ||
                        (std::hypot((world_x - 0.50f) * 1.1f, ground_v - 0.50f) < 0.014f);
                    if (on_half || on_touch || on_goal_line || on_box_top_bot || on_box_edge || on_mid_arc || on_pen_spot) {
                        r = 0.93f;
                        g = 0.95f;
                        b = 0.94f;
                    }
                }
            }

            if (!classic_flat) {
                if (spec.horizon_haze > 0.005f) {
                    float haze_band = 0.0f;
                    if (y < horizon_y) {
                        const float sky_t_h = static_cast<float>(y) / static_cast<float>(std::max<std::size_t>(1u, horizon_y));
                        haze_band = sky_t_h * sky_t_h;
                    } else {
                        const float ground_v_h = static_cast<float>(y - horizon_y) /
                                                 static_cast<float>(std::max<std::size_t>(1u, h - horizon_y));
                        haze_band = std::max(0.0f, 1.0f - ground_v_h * 3.0f);
                    }
                    const float haze_mix = clampf(spec.horizon_haze, 0.0f, 1.0f) * haze_band * 0.58f;
                    if (haze_mix > 0.001f) {
                        float hz_r = 0.68f, hz_g = 0.82f, hz_b = 0.96f;
                        if (spec.weather_mood == Hd2dToyboxWeatherMood::golden_sunset) {
                            hz_r = 0.96f; hz_g = 0.62f; hz_b = 0.38f;
                        } else if (spec.weather_mood == Hd2dToyboxWeatherMood::night_floodlight) {
                            hz_r = 0.14f; hz_g = 0.22f; hz_b = 0.38f;
                        } else if (spec.weather_mood == Hd2dToyboxWeatherMood::rain_derby) {
                            hz_r = 0.34f; hz_g = 0.42f; hz_b = 0.52f;
                        } else if (spec.weather_mood == Hd2dToyboxWeatherMood::snow) {
                            hz_r = 0.78f; hz_g = 0.86f; hz_b = 0.96f;
                        }
                        r = r + (hz_r - r) * haze_mix;
                        g = g + (hz_g - g) * haze_mix;
                        b = b + (hz_b - b) * haze_mix;
                    }
                }

                if (!skip_postprocess) {
                    r *= spec.ambient_r;
                    g *= spec.ambient_g;
                    b *= spec.ambient_b;
                }

                // Additive floodlight cones anchored at top corners + scene focal spotlight.
                if (spec.floodlight_intensity > 0.01f) {
                    const float d_left = std::hypot(vx - 0.16f, vy - 0.10f);
                    const float d_right = std::hypot(vx - 0.84f, vy - 0.10f);
                    float beam = (std::max(0.0f, 1.0f - d_left * 1.5f) +
                                  std::max(0.0f, 1.0f - d_right * 1.5f)) *
                                 0.24f * spec.floodlight_intensity * stage.cam.flood_boost;
                    if (stage.cam.spotlight_gain > 0.01f) {
                        const float d_spot = std::hypot(vx - stage.cam.spotlight_u, vy - stage.cam.spotlight_v);
                        beam += std::max(0.0f, 1.0f - d_spot * 2.2f) *
                                stage.cam.spotlight_gain * spec.floodlight_intensity;
                    }
                    r += beam * 0.96f;
                    g += beam * 0.98f;
                    b += beam * 1.05f;
                }
            }

            depth_buf_[idx] = depth;
            const std::size_t p = idx * 4u;
            target_rgba[p + 0u] = float_to_u8(r);
            target_rgba[p + 1u] = float_to_u8(g);
            target_rgba[p + 2u] = float_to_u8(b);
            target_rgba[p + 3u] = 255u;
        }
    }

    // 1b. 2.5D Stadium goalposts + net mesh lines + animated corner flags.
    const float right_back_x = (stage.draw_goal_net_ripple && !classic_flat)
        ? (0.942f + 0.010f * std::sin(anim_phase * 6.0f * kPi))
        : 0.942f;
    draw_stadium_goal(proj, spec, skip_postprocess, target_rgba, depth_buf_, 0.110f, 0.058f);
    draw_stadium_goal(proj, spec, skip_postprocess, target_rgba, depth_buf_, 0.890f, right_back_x);
    draw_corner_flag(proj, spec, skip_postprocess, target_rgba, depth_buf_, 0.110f, 0.085f, anim_phase, 0, false);
    draw_corner_flag(proj, spec, skip_postprocess, target_rgba, depth_buf_, 0.890f, 0.085f, anim_phase, 1, true);
    draw_corner_flag(proj, spec, skip_postprocess, target_rgba, depth_buf_, 0.110f, 0.900f, anim_phase, 2, false);
    draw_corner_flag(proj, spec, skip_postprocess, target_rgba, depth_buf_, 0.890f, 0.900f, anim_phase, 3, true);

    // 1c. Scene-specific energy trails & clash shock rays (HD-2D only, zero heap allocation).
    if (!classic_flat && stage.draw_clash_aura) {
        const int cx_px = static_cast<int>(sub_x0) + static_cast<int>(std::lround(0.49f * static_cast<float>(sub_w)));
        const int cy_px = static_cast<int>(std::lround(0.57f * static_cast<float>(h)));
        const float pulse = 0.85f + 0.15f * std::sin(anim_phase * 4.0f * kPi);
        const int ray_len = std::max(8, static_cast<int>(std::lround(26.0f * scale_basis * pulse)));
        for (int r_idx = 0; r_idx < 8; ++r_idx) {
            const float ang = static_cast<float>(r_idx) * (kPi * 0.25f) + anim_phase * 0.6f;
            const int rx = cx_px + static_cast<int>(std::lround(std::cos(ang) * static_cast<float>(ray_len)));
            const int ry = cy_px + static_cast<int>(std::lround(std::sin(ang) * static_cast<float>(ray_len)));
            draw_line_depth(
                target_rgba,
                depth_buf_,
                proj,
                cx_px,
                cy_px,
                rx,
                ry,
                0.42f,
                0.42f,
                252u,
                220u,
                118u,
                0.68f,
                0);
        }
    }

    if (!classic_flat && stage.draw_ball_trail) {
        for (const SceneActorSpec& act : stage.actors) {
            if (!act.active || !act.is_ball) {
                continue;
            }
            for (int k = 4; k >= 1; --k) {
                const float frac = static_cast<float>(k) * 0.25f;
                const float tx = act.cx + stage.trail_dx * frac;
                const float ty = act.foot_y + stage.trail_dy * frac;
                const float th = act.height_px * (1.0f - 0.12f * static_cast<float>(k));
                const int t_px = static_cast<int>(sub_x0) + static_cast<int>(std::lround(tx * static_cast<float>(sub_w)));
                const int t_py = static_cast<int>(std::lround(ty * static_cast<float>(h))) -
                                 static_cast<int>(std::lround(th * scale_basis * eff_zoom)) -
                                 std::max(3, static_cast<int>(std::lround(4.0f * act.scale * sprite_scale_basis * 0.5f)));
                const int rad = std::max(2, static_cast<int>(std::lround((6.0f - static_cast<float>(k)) * scale_basis)));
                const float alpha = 0.58f - static_cast<float>(k) * 0.10f;
                const float td = clampf(act.depth + static_cast<float>(k) * 0.015f, 0.15f, 0.90f);
                const std::uint8_t tr = (showcase_scene_ == Hd2dToyboxShowcaseScene::special_shot) ? 252u : 136u;
                const std::uint8_t tg = (showcase_scene_ == Hd2dToyboxShowcaseScene::special_shot) ? 186u : 224u;
                const std::uint8_t tb = (showcase_scene_ == Hd2dToyboxShowcaseScene::special_shot) ? 72u : 255u;
                for (int oy = -rad; oy <= rad; ++oy) {
                    for (int ox = -rad; ox <= rad; ++ox) {
                        if (ox * ox + oy * oy <= rad * rad) {
                            blend_pixel_depth(target_rgba, depth_buf_, proj, t_px + ox, t_py + oy, td, tr, tg, tb, alpha);
                        }
                    }
                }
            }
        }
    }

    // Helper for drawing a grounded directional shadow & crisp upright pixel sprite.
    const float az_rad = spec.sun_azimuth_deg * (kPi / 180.0f);
    const float el_rad = spec.sun_elevation_deg * (kPi / 180.0f);
    const float shadow_len = 0.85f / std::max(0.20f, std::tan(el_rad));
    const float sh_dx = std::cos(az_rad) * shadow_len;
    const float sh_dy = std::max(0.22f, std::sin(az_rad) * 0.35f + 0.38f);

    for (const SceneActorSpec& act : stage.actors) {
        if (!act.active) {
            continue;
        }
        const CustomSpriteBuffer& custom = custom_sprites_[act.slot];
        const bool has_custom = !custom.rgba.empty() && custom.w > 0u && custom.h > 0u;
        const std::uint32_t spr_w = has_custom ? custom.w : (act.is_ball ? kSynBallW : kSynStrikerW);
        const std::uint32_t spr_h = has_custom ? custom.h : (act.is_ball ? kSynBallH : kSynStrikerH);

        const float tier_mult = (spec.texture_tier == Hd2dToyboxTextureTier::detailed_2x) ? 1.0f : 1.0f;
        const float px_scale = std::max(1.0f, act.scale * tier_mult * sprite_scale_basis);
        const int draw_w = std::max(4, static_cast<int>(std::lround(static_cast<float>(spr_w) * px_scale)));
        const int draw_h = std::max(4, static_cast<int>(std::lround(static_cast<float>(spr_h) * px_scale)));
        const int ground_foot_px = static_cast<int>(std::lround(act.foot_y * static_cast<float>(h)));
        const int lift_px = static_cast<int>(std::lround(act.height_px * scale_basis * eff_zoom));
        const int foot_px = ground_foot_px - lift_px;
        const int center_px = static_cast<int>(sub_x0) + static_cast<int>(std::lround(act.cx * static_cast<float>(sub_w)));
        const int x0 = center_px - draw_w / 2;
        const int y0 = foot_px - draw_h;

        // Grounded directional shadow silhouette (stays on turf even when ball/keeper is airborne).
        if (!classic_flat && spec.shadows_enabled && spec.shadow_opacity > 0.01f) {
            const int sh_h = std::max(3, static_cast<int>(std::lround(static_cast<float>(draw_h) * 0.42f)));
            const int lift_sh_x = static_cast<int>(std::lround(static_cast<float>(lift_px) * sh_dx * 0.35f));
            const int lift_sh_y = static_cast<int>(std::lround(static_cast<float>(lift_px) * sh_dy * 0.20f));
            const float eff_shadow_op = clampf(
                (spec.shadow_opacity * stage.cam.shadow_contrast) / (1.0f + act.height_px * 0.018f),
                0.0f,
                0.95f);
            for (int sy = 0; sy < sh_h; ++sy) {
                const float t = static_cast<float>(sy) / static_cast<float>(std::max(1, sh_h - 1));
                const int py = ground_foot_px + lift_sh_y + static_cast<int>(std::lround(t * static_cast<float>(sh_h) * sh_dy));
                if (py < static_cast<int>(horizon_y) || py >= static_cast<int>(h)) {
                    continue;
                }
                const int skew_x = static_cast<int>(std::lround(t * static_cast<float>(draw_w) * sh_dx));
                const int soft_pad = static_cast<int>(std::lround(spec.shadow_softness * 3.0f));
                for (int sx = -soft_pad; sx < draw_w + soft_pad; ++sx) {
                    const float edge = (sx < 0)
                        ? 1.0f - static_cast<float>(-sx) / static_cast<float>(std::max(1, soft_pad + 1))
                        : ((sx >= draw_w)
                               ? 1.0f - static_cast<float>(sx - draw_w + 1) / static_cast<float>(std::max(1, soft_pad + 1))
                               : 1.0f);
                    const int px = x0 + lift_sh_x + skew_x + sx;
                    if (px < static_cast<int>(sub_x0) || px >= static_cast<int>(sub_x0 + sub_w)) {
                        continue;
                    }
                    const std::size_t di = static_cast<std::size_t>(py) * stride_w + static_cast<std::size_t>(px);
                    const float falloff = clampf(edge, 0.0f, 1.0f) * (1.0f - t * 0.45f) * eff_shadow_op;
                    const std::size_t pi = di * 4u;
                    target_rgba[pi + 0u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 0u]) * (1.0f - falloff)));
                    target_rgba[pi + 1u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 1u]) * (1.0f - falloff * 0.92f)));
                    target_rgba[pi + 2u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 2u]) * (1.0f - falloff * 0.85f)));
                    depth_buf_[di] = std::min(depth_buf_[di], act.depth + 0.01f);
                }
            }
        }

        // Crisp nearest-neighbor upright pixel sprite + directional rim highlight.
        for (int dy = 0; dy < draw_h; ++dy) {
            const int py = y0 + dy;
            if (py < 0 || py >= static_cast<int>(h)) {
                continue;
            }
            const std::uint32_t src_y = std::min<std::uint32_t>(
                spr_h - 1u,
                static_cast<std::uint32_t>((dy * static_cast<int>(spr_h)) / draw_h));
            for (int dx = 0; dx < draw_w; ++dx) {
                const int px = x0 + dx;
                if (px < static_cast<int>(sub_x0) || px >= static_cast<int>(sub_x0 + sub_w)) {
                    continue;
                }
                std::uint32_t src_x = std::min<std::uint32_t>(
                    spr_w - 1u,
                    static_cast<std::uint32_t>((dx * static_cast<int>(spr_w)) / draw_w));
                if (act.flip_x) {
                    src_x = (spr_w - 1u) - src_x;
                }

                std::uint8_t rgba_px[4]{0u, 0u, 0u, 0u};
                if (has_custom) {
                    const std::size_t si = (static_cast<std::size_t>(src_y) * spr_w + src_x) * 4u;
                    rgba_px[0] = custom.rgba[si + 0u];
                    rgba_px[1] = custom.rgba[si + 1u];
                    rgba_px[2] = custom.rgba[si + 2u];
                    rgba_px[3] = custom.rgba[si + 3u];
                } else if (act.is_ball) {
                    const std::uint8_t pal = kSynBallRows[static_cast<std::size_t>(src_y) * spr_w + src_x];
                    synthetic_palette_rgba(pal, 0u, classic_flat, rgba_px);
                } else {
                    const std::uint8_t pal = kSynStrikerRows[static_cast<std::size_t>(src_y) * spr_w + src_x];
                    synthetic_palette_rgba(pal, act.kit_variant, classic_flat, rgba_px);
                }
                if (rgba_px[3] < 16u) {
                    continue;
                }

                float rr = static_cast<float>(rgba_px[0]) / 255.0f;
                float gg = static_cast<float>(rgba_px[1]) / 255.0f;
                float bb = static_cast<float>(rgba_px[2]) / 255.0f;

                if (!classic_flat && !skip_postprocess) {
                    rr *= (0.70f + 0.35f * spec.ambient_r);
                    gg *= (0.70f + 0.35f * spec.ambient_g);
                    bb *= (0.70f + 0.35f * spec.ambient_b);
                    if ((dx < 2 || dx >= draw_w - 2 || dy < 2) && spec.rim_light_strength > 0.01f) {
                        const float rim = 0.24f * spec.rim_light_strength * stage.cam.flood_boost;
                        rr += rim * (0.85f + std::max(0.0f, spec.warmth) * 0.25f);
                        gg += rim * 0.90f;
                        bb += rim * (0.95f - std::max(0.0f, spec.warmth) * 0.25f);
                    }
                }

                const std::size_t di = static_cast<std::size_t>(py) * stride_w + static_cast<std::size_t>(px);
                depth_buf_[di] = act.depth;
                const std::size_t pi = di * 4u;
                target_rgba[pi + 0u] = float_to_u8(rr);
                target_rgba[pi + 1u] = float_to_u8(gg);
                target_rgba[pi + 2u] = float_to_u8(bb);
                target_rgba[pi + 3u] = 255u;
            }
        }
    }

    if (!classic_flat && stage.draw_celebration_confetti) {
        for (int ci = 0; ci < 24; ++ci) {
            const float fx = 0.14f + 0.72f * (static_cast<float>((ci * 37 + 11) % 100) / 100.0f);
            const float fy = 0.14f + std::fmod(0.07f * static_cast<float>(ci) + anim_phase * 0.85f, 0.42f);
            const int cpx = static_cast<int>(sub_x0) + static_cast<int>(std::lround(fx * static_cast<float>(sub_w)));
            const int cpy = static_cast<int>(std::lround(fy * static_cast<float>(h)));
            const std::uint8_t cr = (ci % 3 == 0) ? 250u : ((ci % 3 == 1) ? 92u : 252u);
            const std::uint8_t cg = (ci % 3 == 0) ? 215u : ((ci % 3 == 1) ? 196u : 246u);
            const std::uint8_t cb = (ci % 3 == 0) ? 72u : ((ci % 3 == 1) ? 255u : 244u);
            for (int oy = 0; oy <= 1; ++oy) {
                for (int ox = 0; ox <= 1; ++ox) {
                    blend_pixel_depth(target_rgba, depth_buf_, proj, cpx + ox, cpy + oy, 0.38f, cr, cg, cb, 0.90f);
                }
            }
        }
    }

    // Optional cut-in inset card (resembling CT2_HD2D_PoC_1080p1.mp4 top-left box).
    if (!classic_flat && spec.show_cutin_overlay) {
        const std::size_t cw = std::max<std::size_t>(20u, sub_w / 4u);
        const std::size_t ch = std::max<std::size_t>(20u, h / 5u);
        const std::size_t cx0 = sub_x0 + std::max<std::size_t>(4u, sub_w / 36u);
        const std::size_t cy0 = std::max<std::size_t>(6u, h / 24u);
        for (std::size_t dy = 0u; dy < ch && (cy0 + dy) < h; ++dy) {
            for (std::size_t dx = 0u; dx < cw && (cx0 + dx) < (sub_x0 + sub_w); ++dx) {
                const bool border = (dx < 2u || dy < 2u || dx + 2u >= cw || dy + 2u >= ch);
                const std::size_t di = (cy0 + dy) * stride_w + (cx0 + dx);
                depth_buf_[di] = spec.focal_distance; // keep cut-in tack sharp under DoF!
                const std::size_t pi = di * 4u;
                if (border) {
                    target_rgba[pi + 0u] = 248u;
                    target_rgba[pi + 1u] = 248u;
                    target_rgba[pi + 2u] = 248u;
                } else {
                    const bool stripe_line = ((dy * 3u + frame_counter_) % 7u) < 2u;
                    target_rgba[pi + 0u] = stripe_line ? 46u : 18u;
                    target_rgba[pi + 1u] = stripe_line ? 96u : 44u;
                    target_rgba[pi + 2u] = stripe_line ? 196u : 112u;
                }
            }
        }
    }

    // 2. Reactive particles (turf dust, kick sparks, rain streaks).
    depth_dirty_ = false;
    if (!classic_flat) {
        for (const Particle& p : particles_) {
            if (!p.active) {
                continue;
            }
            const int px = static_cast<int>(sub_x0) + static_cast<int>(std::lround(p.x * static_cast<float>(sub_w)));
            const int py = static_cast<int>(std::lround(p.y * static_cast<float>(h)));
            const int rad = (p.kind == Hd2dToyboxBurstKind::rain_splash) ? 0 : 1;
            const int streak_h = (p.kind == Hd2dToyboxBurstKind::rain_splash) ? 5 : rad;
            const float fade = static_cast<float>(p.life) / static_cast<float>(std::max<std::uint16_t>(1u, p.max_life));
            for (int oy = -rad; oy <= streak_h; ++oy) {
                for (int ox = -rad; ox <= rad; ++ox) {
                    const int tx = px + ox;
                    const int ty = py + oy;
                    if (tx < static_cast<int>(sub_x0) || tx >= static_cast<int>(sub_x0 + sub_w) ||
                        ty < 0 || ty >= static_cast<int>(h)) {
                        continue;
                    }
                    const std::size_t pi = (static_cast<std::size_t>(ty) * stride_w + static_cast<std::size_t>(tx)) * 4u;
                    if (p.kind == Hd2dToyboxBurstKind::kick_spark) {
                        target_rgba[pi + 0u] = clamp_u8(static_cast<int>(target_rgba[pi + 0u]) + static_cast<int>(190.0f * fade * spec.kick_spark_intensity));
                        target_rgba[pi + 1u] = clamp_u8(static_cast<int>(target_rgba[pi + 1u]) + static_cast<int>(140.0f * fade * spec.kick_spark_intensity));
                        target_rgba[pi + 2u] = clamp_u8(static_cast<int>(target_rgba[pi + 2u]) + static_cast<int>(55.0f * fade * spec.kick_spark_intensity));
                    } else if (p.kind == Hd2dToyboxBurstKind::turf_dust) {
                        const float k = fade * 0.65f * spec.turf_dust_rate;
                        target_rgba[pi + 0u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 0u]) * (1.0f - k) + 178.0f * k));
                        target_rgba[pi + 1u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 1u]) * (1.0f - k) + 166.0f * k));
                        target_rgba[pi + 2u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 2u]) * (1.0f - k) + 132.0f * k));
                    } else if (p.kind == Hd2dToyboxBurstKind::snow_flake) {
                        const float sk = fade * clampf(0.40f + spec.snow_density * 0.60f, 0.40f, 1.0f);
                        target_rgba[pi + 0u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 0u]) * (1.0f - sk) + 236.0f * sk));
                        target_rgba[pi + 1u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 1u]) * (1.0f - sk) + 244.0f * sk));
                        target_rgba[pi + 2u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 2u]) * (1.0f - sk) + 255.0f * sk));
                    } else {
                        target_rgba[pi + 0u] = clamp_u8(static_cast<int>(target_rgba[pi + 0u]) + 45);
                        target_rgba[pi + 1u] = clamp_u8(static_cast<int>(target_rgba[pi + 1u]) + 70);
                        target_rgba[pi + 2u] = clamp_u8(static_cast<int>(target_rgba[pi + 2u]) + 105);
                    }
                }
            }
        }
    }

    // 3. Depth-based Optical DoF (true per-pixel CoC blur driven by depth_buf_).
    if (!classic_flat && !skip_postprocess && spec.dof_enabled && spec.aperture_blur > 0.01f && blur_tmp_.size() >= stride_w * h * 4u) {
        std::memcpy(blur_tmp_.data(), target_rgba.data(), stride_w * h * 4u);
        for (std::size_t y = 0u; y < h; ++y) {
            for (std::size_t x = sub_x0; x < sub_x0 + sub_w; ++x) {
                const std::size_t di = y * stride_w + x;
                const float d = depth_buf_[di];
                const float dist = d - spec.focal_distance;
                const float norm_coc = (dist < 0.0f)
                    ? clampf((-dist) / spec.near_falloff, 0.0f, 1.0f)
                    : clampf(dist / spec.far_falloff, 0.0f, 1.0f);
                const float coc = norm_coc * spec.aperture_blur;
                if (coc < 0.05f) {
                    continue;
                }
                const int step = std::max(1, static_cast<int>(std::lround(coc * 3.0f)));
                int acc_r = 0, acc_g = 0, acc_b = 0;
                const std::array<int, 5> taps = {{-2 * step, -step, 0, step, 2 * step}};
                for (int oy : taps) {
                    const int sy = std::clamp(static_cast<int>(y) + oy, 0, static_cast<int>(h) - 1);
                    for (int ox : taps) {
                        const int sx = std::clamp(static_cast<int>(x) + ox, static_cast<int>(sub_x0), static_cast<int>(sub_x0 + sub_w) - 1);
                        const std::size_t sp = (static_cast<std::size_t>(sy) * stride_w + static_cast<std::size_t>(sx)) * 4u;
                        acc_r += blur_tmp_[sp + 0u];
                        acc_g += blur_tmp_[sp + 1u];
                        acc_b += blur_tmp_[sp + 2u];
                    }
                }
                const std::size_t pi = di * 4u;
                const float avg_r = static_cast<float>(acc_r) / 25.0f;
                const float avg_g = static_cast<float>(acc_g) / 25.0f;
                const float avg_b = static_cast<float>(acc_b) / 25.0f;
                target_rgba[pi + 0u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(blur_tmp_[pi + 0u]) * (1.0f - coc) + avg_r * coc)));
                target_rgba[pi + 1u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(blur_tmp_[pi + 1u]) * (1.0f - coc) + avg_g * coc)));
                target_rgba[pi + 2u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(blur_tmp_[pi + 2u]) * (1.0f - coc) + avg_b * coc)));
            }
        }
    }

    // 4. Bloom + Contrast/Saturation/Warmth + Optional Resolve .cube 3D LUT.
    if (!classic_flat && !skip_postprocess) {
        for (std::size_t y = 0u; y < h; ++y) {
            for (std::size_t x = sub_x0; x < sub_x0 + sub_w; ++x) {
                const std::size_t pi = (y * stride_w + x) * 4u;
                float r = static_cast<float>(target_rgba[pi + 0u]) / 255.0f;
                float g = static_cast<float>(target_rgba[pi + 1u]) / 255.0f;
                float b = static_cast<float>(target_rgba[pi + 2u]) / 255.0f;

                const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                if (spec.bloom_intensity > 0.01f && lum > spec.bloom_threshold) {
                    const float lift = (lum - spec.bloom_threshold) * spec.bloom_intensity * 0.45f;
                    r += lift;
                    g += lift;
                    b += lift;
                }

                r = (r - 0.5f) * spec.contrast + 0.5f;
                g = (g - 0.5f) * spec.contrast + 0.5f;
                b = (b - 0.5f) * spec.contrast + 0.5f;

                const float l2 = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                r = l2 + (r - l2) * spec.saturation + spec.warmth * 0.08f;
                g = l2 + (g - l2) * spec.saturation + spec.warmth * 0.02f;
                b = l2 + (b - l2) * spec.saturation - spec.warmth * 0.08f;

                target_rgba[pi + 0u] = float_to_u8(r);
                target_rgba[pi + 1u] = float_to_u8(g);
                target_rgba[pi + 2u] = float_to_u8(b);
            }
        }
        if (lut != nullptr && lut->is_valid() && spec.lut_intensity > 0.001f) {
            if (sub_x0 == 0u && sub_w == stride_w) {
                lut->apply_rgba8_buffer(target_rgba.data(), stride_w * h, spec.lut_intensity);
            } else {
                for (std::size_t y = 0u; y < h; ++y) {
                    lut->apply_rgba8_buffer(target_rgba.data() + (y * stride_w + sub_x0) * 4u, sub_w, spec.lut_intensity);
                }
            }
        }

        // 5. Optional crisp pixel-grid overlay (kept sharp post-DoF & post-grade).
        if (spec.show_pixel_grid) {
            for (std::size_t y = 0u; y < h; ++y) {
                const bool grid_y = (y % 3u) == 0u;
                for (std::size_t x = sub_x0; x < sub_x0 + sub_w; ++x) {
                    const bool grid_x = ((x - sub_x0) % 3u) == 0u;
                    if (!grid_x && !grid_y) {
                        continue;
                    }
                    const float atten = (grid_x && grid_y) ? 0.80f : 0.88f;
                    const std::size_t pi = (y * stride_w + x) * 4u;
                    target_rgba[pi + 0u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(target_rgba[pi + 0u]) * atten)));
                    target_rgba[pi + 1u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(target_rgba[pi + 1u]) * atten)));
                    target_rgba[pi + 2u] = clamp_u8(static_cast<int>(std::lround(static_cast<float>(target_rgba[pi + 2u]) * atten)));
                }
            }
        }
    }
}

bool Hd2dToyboxRenderer::render_sandbox_frame() noexcept {
    if (width_ == 0u || height_ == 0u || rgba_out_.empty() || rgba_scene_tmp_.empty()) {
        return false;
    }

    if (active_backend_ == Hd2dToyboxBackend::gl33) {
        if (!gl_pass_ || !gl_pass_->status().initialized ||
            gl_pass_->status().using_cpu_fallback ||
            gl_pass_->status().width != width_ || gl_pass_->status().height != height_) {
            try {
                if (!set_backend(requested_backend_, nullptr)) {
                    return false;
                }
            } catch (...) {
                return false;
            }
        }
    } else {
        if (!cpu_pass_ || !cpu_pass_->status().initialized ||
            cpu_pass_->status().width != width_ || cpu_pass_->status().height != height_) {
            try {
                if (!ensure_cpu_pass_ready(nullptr)) {
                    return false;
                }
            } catch (...) {
                return false;
            }
        }
    }

    Hd2dToyboxRenderStats next_stats{};
    next_stats.width = width_;
    next_stats.height = height_;
    next_stats.active_backend = active_backend_;
    next_stats.showcase_scene = showcase_scene_;
    for (const Particle& p : particles_) {
        if (p.active) {
            ++next_stats.active_particles;
        }
    }
    for (const auto& cs : custom_sprites_) {
        if (!cs.rgba.empty()) {
            next_stats.custom_sprite_active = true;
            break;
        }
    }

    const Hd2dToyboxLookSpec* active_spec = &look_a_;
    const Hd2dCubeLut3D* active_lut = nullptr;
    std::uint8_t needed_lut_slot = 0u;
    Hd2dToyboxCompareMode pass_compare_mode = compare_mode_;

    if (compare_mode_ == Hd2dToyboxCompareMode::classic_original) {
        render_view_into(look_a_, nullptr, true, true, rgba_scene_tmp_);
    } else if (compare_mode_ == Hd2dToyboxCompareMode::depth_map) {
        render_view_into(look_a_, nullptr, false, true, rgba_scene_tmp_);
        apply_depth_heatmap_overlay(look_a_, width_, height_, depth_buf_, rgba_scene_tmp_);
        next_stats.lut_applied = false;
        next_stats.shadows_drawn = look_a_.shadows_enabled;
        next_stats.dof_applied = false;
        pass_compare_mode = Hd2dToyboxCompareMode::classic_original;
    } else if (compare_mode_ == Hd2dToyboxCompareMode::slot_b) {
        active_spec = &look_b_;
        if (has_lut_b_) {
            active_lut = &lut_b_;
            needed_lut_slot = 2u;
        } else if (has_lut_a_) {
            active_lut = &lut_a_;
            needed_lut_slot = 1u;
        }
        render_view_into(look_b_, nullptr, false, true, rgba_scene_tmp_);
        next_stats.lut_applied = (active_lut != nullptr && look_b_.lut_intensity > 0.001f);
        next_stats.shadows_drawn = look_b_.shadows_enabled;
        next_stats.dof_applied = look_b_.dof_enabled && look_b_.aperture_blur > 0.01f;
    } else if (compare_mode_ == Hd2dToyboxCompareMode::split_wipe) {
        active_spec = &look_a_;
        if (has_lut_a_) {
            active_lut = &lut_a_;
            needed_lut_slot = 1u;
        }
        render_view_into(look_a_, nullptr, true, true, rgba_left_tmp_);
        render_view_into(look_a_, nullptr, false, true, rgba_scene_tmp_);
        const std::size_t split_x = std::min<std::size_t>(
            width_,
            static_cast<std::size_t>(std::floor(clampf(split_ratio_, 0.0f, 1.0f) * static_cast<float>(width_) + 0.5f)));
        if (split_x > 0u) {
            const std::size_t copy_bytes = split_x * 4u;
            const std::size_t row_bytes = static_cast<std::size_t>(width_) * 4u;
            for (std::size_t y = 0u; y < height_; ++y) {
                std::memcpy(rgba_scene_tmp_.data() + y * row_bytes, rgba_left_tmp_.data() + y * row_bytes, copy_bytes);
            }
        }
        next_stats.lut_applied = (active_lut != nullptr && look_a_.lut_intensity > 0.001f);
        next_stats.shadows_drawn = look_a_.shadows_enabled;
        next_stats.dof_applied = look_a_.dof_enabled && look_a_.aperture_blur > 0.01f;
    } else if (compare_mode_ == Hd2dToyboxCompareMode::side_by_side) {
        active_spec = &look_a_;
        if (has_lut_a_) {
            active_lut = &lut_a_;
            needed_lut_slot = 1u;
        }
        const std::size_t half_w = static_cast<std::size_t>(width_) / 2u;
        const std::size_t right_w = static_cast<std::size_t>(width_) - half_w;
        if (half_w > 0u) {
            render_view_into(look_a_, nullptr, true, true, rgba_left_tmp_, 0u, half_w);
        }
        if (right_w > 0u) {
            render_view_into(look_a_, nullptr, false, true, rgba_scene_tmp_, half_w, right_w);
        }
        // Clamp-pad right-half edge column across [0, half_w) so DoF/Bloom taps never bleed Classic pixels across x = width/2.
        if (half_w > 0u && right_w > 0u) {
            for (std::size_t y = 0u; y < height_; ++y) {
                const std::size_t row_off = y * static_cast<std::size_t>(width_);
                const std::size_t edge_di = row_off + half_w;
                const std::size_t edge_pi = edge_di * 4u;
                const std::uint8_t er = rgba_scene_tmp_[edge_pi + 0u];
                const std::uint8_t eg = rgba_scene_tmp_[edge_pi + 1u];
                const std::uint8_t eb = rgba_scene_tmp_[edge_pi + 2u];
                const std::uint8_t ea = rgba_scene_tmp_[edge_pi + 3u];
                const float ed = depth_buf_[edge_di];
                for (std::size_t x = 0u; x < half_w; ++x) {
                    const std::size_t di = row_off + x;
                    const std::size_t pi = di * 4u;
                    rgba_scene_tmp_[pi + 0u] = er;
                    rgba_scene_tmp_[pi + 1u] = eg;
                    rgba_scene_tmp_[pi + 2u] = eb;
                    rgba_scene_tmp_[pi + 3u] = ea;
                    depth_buf_[di] = ed;
                }
            }
        }
        pass_compare_mode = Hd2dToyboxCompareMode::slot_a;
        next_stats.lut_applied = (active_lut != nullptr && look_a_.lut_intensity > 0.001f);
        next_stats.shadows_drawn = look_a_.shadows_enabled;
        next_stats.dof_applied = look_a_.dof_enabled && look_a_.aperture_blur > 0.01f;
    } else {
        active_spec = &look_a_;
        if (has_lut_a_) {
            active_lut = &lut_a_;
            needed_lut_slot = 1u;
        }
        render_view_into(look_a_, nullptr, false, true, rgba_scene_tmp_);
        next_stats.lut_applied = (active_lut != nullptr && look_a_.lut_intensity > 0.001f);
        next_stats.shadows_drawn = look_a_.shadows_enabled;
        next_stats.dof_applied = look_a_.dof_enabled && look_a_.aperture_blur > 0.01f;
    }

    bool ok = false;
    if (active_lut != nullptr) {
        next_stats.lut_size = active_lut->size;
        next_stats.lut_synthesized = (needed_lut_slot == 2u) ? lut_b_synthesized_ : lut_a_synthesized_;
    }
    next_stats.weather_mood = active_spec->weather_mood;
    if (active_backend_ == Hd2dToyboxBackend::gl33 && gl_pass_) {
        if (sync_pass_lut(*gl_pass_, needed_lut_slot, active_lut, uploaded_gl_lut_slot_, gl_lut_dirty_a_, gl_lut_dirty_b_)) {
            try {
                ok = gl_pass_->execute(
                    rgba_scene_tmp_.data(), rgba_scene_tmp_.size(),
                    depth_buf_.data(), depth_buf_.size(),
                    *active_spec, pass_compare_mode, split_ratio_,
                    rgba_out_.data(), rgba_out_.size(),
                    nullptr);
            } catch (...) {
                ok = false;
            }
        }
        if (ok) {
            next_stats.custom_shader_active =
                (compare_mode_ != Hd2dToyboxCompareMode::classic_original &&
                 compare_mode_ != Hd2dToyboxCompareMode::depth_map) &&
                gl_pass_->status().using_custom_shader;
        } else {
            if (requested_backend_ == Hd2dToyboxBackend::gl33) {
                return false;
            }
            // Auto fallback to CPU reference on runtime GL error.
            try {
                if (!ensure_cpu_pass_ready(nullptr)) {
                    return false;
                }
            } catch (...) {
                return false;
            }
            active_backend_ = Hd2dToyboxBackend::cpu;
            next_stats.active_backend = Hd2dToyboxBackend::cpu;
            next_stats.custom_shader_active = false;
        }
    }

    if (!ok) {
        if (!cpu_pass_ ||
            !sync_pass_lut(*cpu_pass_, needed_lut_slot, active_lut, uploaded_cpu_lut_slot_, cpu_lut_dirty_a_, cpu_lut_dirty_b_)) {
            return false;
        }
        try {
            ok = cpu_pass_->execute_cpu_reference(
                rgba_scene_tmp_.data(), rgba_scene_tmp_.size(),
                depth_buf_.data(), depth_buf_.size(),
                *active_spec, pass_compare_mode, split_ratio_,
                rgba_out_.data(), rgba_out_.size(),
                nullptr);
        } catch (...) {
            return false;
        }
        if (!ok) {
            return false;
        }
    }

    if (compare_mode_ == Hd2dToyboxCompareMode::side_by_side) {
        const std::size_t half_w = static_cast<std::size_t>(width_) / 2u;
        const std::size_t row_bytes = static_cast<std::size_t>(width_) * 4u;
        if (half_w > 0u) {
            const std::size_t copy_bytes = half_w * 4u;
            for (std::size_t y = 0u; y < height_; ++y) {
                std::memcpy(rgba_out_.data() + y * row_bytes, rgba_left_tmp_.data() + y * row_bytes, copy_bytes);
            }
        }
        if (width_ >= 2u && half_w > 0u) {
            const std::size_t div_x0 = half_w - 1u;
            const std::size_t div_x1 = half_w;
            for (std::size_t y = 0u; y < height_; ++y) {
                const std::size_t row_off = y * row_bytes;
                for (const std::size_t dx : {div_x0, div_x1}) {
                    const std::size_t pi = row_off + dx * 4u;
                    rgba_out_[pi + 0u] = 228u;
                    rgba_out_[pi + 1u] = 232u;
                    rgba_out_[pi + 2u] = 238u;
                    rgba_out_[pi + 3u] = 255u;
                }
            }
        }
    }

    next_stats.frame_hash_fnv1a = fnv_bytes(kFnvOffset, rgba_out_.data(), rgba_out_.size());
    last_stats_ = next_stats;
    return true;
}

float Hd2dToyboxRenderer::sample_scene_depth_at_uv(float u, float v) const noexcept {
    const float uc = clampf(u, 0.0f, 1.0f);
    const float vc = clampf(v, 0.0f, 1.0f);
    if (compare_mode_ == Hd2dToyboxCompareMode::side_by_side) {
        if (uc < 0.5f) {
            return sample_hd2d_toybox_scene_depth_at_uv(look_a_, uc * 2.0f, vc, frame_counter_, true, showcase_scene_);
        }
        if (!depth_dirty_ && width_ > 0u && height_ > 0u &&
            depth_buf_.size() >= static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_)) {
            const std::size_t half_w = static_cast<std::size_t>(width_) / 2u;
            const std::size_t px = std::clamp<std::size_t>(
                static_cast<std::size_t>(std::lround(uc * static_cast<float>(width_ - 1u))),
                half_w,
                width_ - 1u);
            const std::size_t py = std::min<std::size_t>(
                height_ - 1u,
                static_cast<std::size_t>(std::lround(vc * static_cast<float>(height_ - 1u))));
            return clampf(depth_buf_[py * width_ + px], 0.0f, 1.0f);
        }
        return sample_hd2d_toybox_scene_depth_at_uv(look_a_, (uc - 0.5f) * 2.0f, vc, frame_counter_, false, showcase_scene_);
    }
    if (!depth_dirty_ && width_ > 0u && height_ > 0u &&
        depth_buf_.size() >= static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_)) {
        const std::size_t px = std::min<std::size_t>(
            width_ - 1u,
            static_cast<std::size_t>(std::lround(uc * static_cast<float>(width_ - 1u))));
        const std::size_t py = std::min<std::size_t>(
            height_ - 1u,
            static_cast<std::size_t>(std::lround(vc * static_cast<float>(height_ - 1u))));
        return clampf(depth_buf_[py * width_ + px], 0.0f, 1.0f);
    }
    const Hd2dToyboxLookSpec& active = (compare_mode_ == Hd2dToyboxCompareMode::slot_b) ? look_b_ : look_a_;
    const bool classic_flat = (compare_mode_ == Hd2dToyboxCompareMode::classic_original);
    return sample_hd2d_toybox_scene_depth_at_uv(active, uc, vc, frame_counter_, classic_flat, showcase_scene_);
}

float sample_hd2d_toybox_scene_depth_at_uv(
    const Hd2dToyboxLookSpec& spec,
    float u,
    float v,
    std::uint32_t frame_index,
    bool classic_flat,
    Hd2dToyboxShowcaseScene scene) noexcept {
    const float tilt_deg = clampf(spec.tilt_deg, 0.0f, 45.0f);
    const float fov_deg = clampf(spec.fov_deg, 25.0f, 75.0f);
    const float camera_height = clampf(spec.camera_height, 0.5f, 3.0f);
    const float zoom = clampf(spec.zoom, 0.5f, 2.0f);
    const float focal_distance = clampf(spec.focal_distance, 0.0f, 1.0f);

    const float uc = clampf(u, 0.0f, 1.0f);
    const float vc = clampf(v, 0.0f, 1.0f);
    const SceneCameraView cv = get_scene_camera_view(scene);
    const float tilt_norm = classic_flat ? 0.0f : clampf(tilt_deg / 45.0f, 0.0f, 1.0f);
    const float horizon_frac = classic_flat
        ? 0.28f
        : clampf(0.18f + tilt_norm * 0.16f - (camera_height - 1.25f) * 0.06f + cv.horizon_bias, 0.12f, 0.42f);
    const float fov_scale = classic_flat ? 1.0f : (42.0f / clampf(fov_deg, 25.0f, 75.0f));
    const float eff_zoom = classic_flat ? 1.0f : clampf(zoom, 0.5f, 2.0f) * fov_scale;
    const float anim_phase = static_cast<float>(frame_index % 180u) / 180.0f;
    const float run_bob = std::sin(anim_phase * 2.0f * kPi) * 0.008f;

    if (!classic_flat && spec.show_cutin_overlay &&
        uc >= (1.0f / 36.0f) && uc <= (1.0f / 36.0f + 0.25f) &&
        vc >= (1.0f / 24.0f) && vc <= (1.0f / 24.0f + 0.20f)) {
        return focal_distance;
    }

    const SceneStage stage = build_scene_stage(scene, eff_zoom, anim_phase, run_bob);
    bool hit_actor = false;
    float best_actor_depth = 1.0f;
    for (const SceneActorSpec& act : stage.actors) {
        if (!act.active) {
            continue;
        }
        const std::uint32_t spr_w = act.is_ball ? kSynBallW : kSynStrikerW;
        const std::uint32_t spr_h = act.is_ball ? kSynBallH : kSynStrikerH;
        const float px_scale = act.scale * (360.0f / 270.0f);
        const float box_w = (static_cast<float>(spr_w) * px_scale) / 640.0f;
        const float box_h = (static_cast<float>(spr_h) * px_scale) / 360.0f;
        const float lift_v = (act.height_px * eff_zoom) / 360.0f;
        const float y1 = act.foot_y - lift_v;
        const float x0 = act.cx - box_w * 0.5f;
        const float y0 = y1 - box_h;
        if (uc >= x0 && uc <= x0 + box_w && vc >= y0 && vc <= y1) {
            if (!hit_actor || act.depth < best_actor_depth) {
                best_actor_depth = act.depth;
                hit_actor = true;
            }
        }
    }
    if (hit_actor) {
        return best_actor_depth;
    }

    if (vc < horizon_frac) {
        return 0.92f;
    }
    const float ground_v = clampf(
        (vc - horizon_frac) / std::max(0.001f, 1.0f - horizon_frac),
        0.0f,
        1.0f);
    const float base_div = classic_flat ? 1.0f : (0.35f + ground_v * 0.95f) / eff_zoom;
    const float proj_div = base_div * cv.pitch_zoom;
    const float world_x = (uc - 0.5f) / std::max(0.20f, proj_div) + 0.5f - cv.pan_x;
    if (ground_v < 0.065f && world_x >= 0.04f && world_x <= 0.96f) {
        return 0.89f;
    }
    return clampf(1.0f - ground_v * 0.78f, 0.15f, 0.90f);
}

bool write_hd2d_toybox_bmp_file(
    const std::string& path_utf8,
    std::uint32_t width,
    std::uint32_t height,
    const std::uint8_t* rgba,
    std::string* error_out) {
    if (rgba == nullptr || width == 0u || height == 0u) {
        set_err(error_out, "Empty framebuffer passed to BMP writer");
        return false;
    }
    const std::size_t row_bytes = static_cast<std::size_t>(width) * 3u;
    const std::size_t row_stride = (row_bytes + 3u) & ~std::size_t(3u);
    const std::size_t pixel_bytes = row_stride * static_cast<std::size_t>(height);
    const std::uint32_t file_size = static_cast<std::uint32_t>(54u + pixel_bytes);

    std::array<std::uint8_t, 54> hdr{};
    hdr[0] = 'B';
    hdr[1] = 'M';
    hdr[2] = static_cast<std::uint8_t>(file_size & 0xFFu);
    hdr[3] = static_cast<std::uint8_t>((file_size >> 8u) & 0xFFu);
    hdr[4] = static_cast<std::uint8_t>((file_size >> 16u) & 0xFFu);
    hdr[5] = static_cast<std::uint8_t>((file_size >> 24u) & 0xFFu);
    hdr[10] = 54u;
    hdr[14] = 40u;
    hdr[18] = static_cast<std::uint8_t>(width & 0xFFu);
    hdr[19] = static_cast<std::uint8_t>((width >> 8u) & 0xFFu);
    hdr[20] = static_cast<std::uint8_t>((width >> 16u) & 0xFFu);
    hdr[21] = static_cast<std::uint8_t>((width >> 24u) & 0xFFu);
    hdr[22] = static_cast<std::uint8_t>(height & 0xFFu);
    hdr[23] = static_cast<std::uint8_t>((height >> 8u) & 0xFFu);
    hdr[24] = static_cast<std::uint8_t>((height >> 16u) & 0xFFu);
    hdr[25] = static_cast<std::uint8_t>((height >> 24u) & 0xFFu);
    hdr[26] = 1u;
    hdr[28] = 24u;

    const auto out_path = std::filesystem::u8path(path_utf8);
    std::error_code ec;
    if (out_path.has_parent_path()) {
        std::filesystem::create_directories(out_path.parent_path(), ec);
    }
    std::ofstream f(out_path, std::ios::binary | std::ios::trunc);
    if (!f) {
        set_err(error_out, "Unable to open BMP output path");
        return false;
    }
    f.write(reinterpret_cast<const char*>(hdr.data()), 54);
    std::vector<std::uint8_t> row(row_stride, 0u);
    for (std::uint32_t y_inv = 0u; y_inv < height; ++y_inv) {
        const std::uint32_t y = height - 1u - y_inv;
        for (std::uint32_t x = 0u; x < width; ++x) {
            const std::size_t si = (static_cast<std::size_t>(y) * width + x) * 4u;
            row[x * 3u + 0u] = rgba[si + 2u];
            row[x * 3u + 1u] = rgba[si + 1u];
            row[x * 3u + 2u] = rgba[si + 0u];
        }
        f.write(reinterpret_cast<const char*>(row.data()), static_cast<std::streamsize>(row_stride));
    }
    if (!f.good()) {
        set_err(error_out, "Failed writing BMP output bytes");
        return false;
    }
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

std::string run_hd2d_toybox_self_check_json() {
    auto r = std::make_unique<Hd2dToyboxRenderer>();
    std::string err;
    const bool backend_ok = r->set_backend(Hd2dToyboxBackend::cpu, &err);
    const Hd2dToyboxLookSpec def = make_default_hd2d_toybox_look();
    const std::string json = serialize_hd2d_toybox_look_json(def);
    Hd2dToyboxLookSpec parsed{};
    const bool json_ok = parse_hd2d_toybox_look_json(json, parsed, &err) &&
                         parsed.look_name == def.look_name &&
                         std::fabs(parsed.tilt_deg - def.tilt_deg) < 0.01f;

    Hd2dToyboxLookSpec sentinel = parsed;
    const bool reject_ok = !parse_hd2d_toybox_look_json("{\"unknown_x\":1}", sentinel, &err) &&
                           sentinel.look_name == parsed.look_name;

    bool render_ok = backend_ok && r->resize(320u, 180u);
    const auto lut = make_synthetic_test_cube_lut(9u);
    r->set_look_a(def);
    r->set_look_b(make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::night_floodlight));
    r->set_lut_a(&lut);
    r->trigger_particle_burst(Hd2dToyboxBurstKind::turf_dust, 1.0f);
    r->step_frame(12u);

    r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
    render_ok = render_ok && r->render_sandbox_frame();
    const auto st_a = r->last_stats();

    r->set_compare_mode(Hd2dToyboxCompareMode::classic_original);
    render_ok = render_ok && r->render_sandbox_frame();
    const auto st_orig = r->last_stats();

    r->set_compare_mode(Hd2dToyboxCompareMode::split_wipe);
    r->set_split_ratio(0.5f);
    render_ok = render_ok && r->render_sandbox_frame();
    const auto st_split = r->last_stats();

    r->set_compare_mode(Hd2dToyboxCompareMode::side_by_side);
    render_ok = render_ok && r->render_sandbox_frame();
    const auto st_sbs = r->last_stats();

    const auto synth_p = make_preset_cube_lut_synth_params(Hd2dCubeLutMoodPreset::stadium_golden_hour, 17u);
    const bool synth_set_ok = r->set_synthesized_lut_a(synth_p, &err);
    r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
    render_ok = render_ok && synth_set_ok && r->render_sandbox_frame();
    const auto st_synth = r->last_stats();
    const bool synth_ok =
        synth_set_ok &&
        st_synth.lut_applied &&
        st_synth.lut_synthesized &&
        st_synth.lut_size == 17u &&
        st_synth.frame_hash_fnv1a != st_a.frame_hash_fnv1a;

    // Phase 1.7 Showcase Scenes distinct digest + atomic rejection check.
    const std::array<Hd2dToyboxShowcaseScene, 5> all_scenes = {{
        Hd2dToyboxShowcaseScene::dribble,
        Hd2dToyboxShowcaseScene::duel_clash,
        Hd2dToyboxShowcaseScene::special_shot,
        Hd2dToyboxShowcaseScene::keeper_save,
        Hd2dToyboxShowcaseScene::goal_celebration
    }};
    std::array<std::uint64_t, 5> scene_hashes{};
    bool scenes_ok = !r->set_showcase_scene_by_name("invalid_scene_name", &err) &&
                     r->showcase_scene() == Hd2dToyboxShowcaseScene::dribble;
    std::uint64_t scenes_mix = 0u;
    for (std::size_t si = 0u; si < all_scenes.size(); ++si) {
        r->set_showcase_scene(all_scenes[si]);
        r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        const bool ok_s = r->render_sandbox_frame();
        render_ok = render_ok && ok_s;
        scene_hashes[si] = r->last_stats().frame_hash_fnv1a;
        scenes_mix ^= scene_hashes[si] * (1315423911ULL + si * 2654435761ULL);
        for (std::size_t sj = 0u; sj < si; ++sj) {
            if (scene_hashes[si] == scene_hashes[sj]) {
                scenes_ok = false;
            }
        }
    }
    r->set_showcase_scene(Hd2dToyboxShowcaseScene::dribble);

    // Phase 1.8 Weather/Time-of-Day presets (afternoon, sunset, night, rain, snow) distinct digest + atomic rejection check.
    bool weather_moods_ok = !r->set_weather_mood_by_name("invalid_weather_mood", true, &err) &&
                            (to_weather_tod_string(Hd2dToyboxWeatherMood::snow) == "snow");
    const std::array<const char*, 5> all_tod_names = {{"afternoon", "sunset", "night", "rain", "snow"}};
    std::array<std::uint64_t, 5> mood_hashes{};
    std::uint64_t moods_mix = 0u;
    for (std::size_t mi = 0u; mi < all_tod_names.size(); ++mi) {
        if (!r->set_weather_mood_by_name(all_tod_names[mi], true, &err)) {
            weather_moods_ok = false;
        }
        r->step_frame(14u);
        r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        const bool ok_m = r->render_sandbox_frame();
        render_ok = render_ok && ok_m;
        mood_hashes[mi] = r->last_stats().frame_hash_fnv1a;
        moods_mix ^= mood_hashes[mi] * (1315423911ULL + mi * 2654435761ULL);
        for (std::size_t mj = 0u; mj < mi; ++mj) {
            if (mood_hashes[mi] == mood_hashes[mj]) {
                weather_moods_ok = false;
            }
        }
    }
    const auto snow_spec = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::snow);
    if (snow_spec.snow_density <= 0.5f || snow_spec.horizon_haze <= 0.5f) {
        weather_moods_ok = false;
    }

    // Phase 1.9 Camera-Sweep smoothstep keyframe interpolation + distinct render check.
    bool camera_sweep_ok = true;
    std::uint64_t sweep_mix = 0u;
    {
        r->set_weather_mood_by_name("afternoon", true, &err);
        r->set_showcase_scene(Hd2dToyboxShowcaseScene::special_shot);
        r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        const auto sweep_spec = make_default_hd2d_toybox_camera_sweep(r->look_a());
        const float s25 = hd2d_toybox_smoothstep(0.25f);
        if (std::fabs(s25 - 0.15625f) > 0.0005f) {
            camera_sweep_ok = false;
        }
        std::array<std::uint64_t, 3> sweep_hashes{};
        const std::array<float, 3> ts = {{0.0f, 0.5f, 1.0f}};
        for (std::size_t ki = 0u; ki < ts.size(); ++ki) {
            const CameraKeyframe kf = interpolate_hd2d_toybox_camera_keyframe(sweep_spec.start, sweep_spec.end, ts[ki]);
            r->apply_camera_keyframe_a(kf);
            r->step_frame(1u + static_cast<std::uint32_t>(ki));
            const bool ok_sw = r->render_sandbox_frame();
            render_ok = render_ok && ok_sw;
            sweep_hashes[ki] = r->last_stats().frame_hash_fnv1a;
            sweep_mix ^= sweep_hashes[ki] * (1315423911ULL + ki * 2654435761ULL);
            for (std::size_t kj = 0u; kj < ki; ++kj) {
                if (sweep_hashes[ki] == sweep_hashes[kj]) {
                    camera_sweep_ok = false;
                }
            }
        }
    }

    // Phase 2.0 DaVinci Resolve Reference Bundle export + atomic outside-repo check.
    bool resolve_bundle_ok = false;
    std::uint64_t resolve_bundle_mix = 0u;
    {
        std::error_code tmp_ec;
        r->set_weather_mood_by_name("sunset", true, &err);
        r->set_showcase_scene(Hd2dToyboxShowcaseScene::special_shot);
        r->set_compare_mode(Hd2dToyboxCompareMode::slot_a);
        const bool empty_rejected = !r->export_resolve_reference_bundle("", 7u, nullptr, &err);
        Hd2dToyboxResolveBundleResult rb_res{};
        bool io_or_mem_ok = false;

        const auto tmp_base = std::filesystem::temp_directory_path(tmp_ec);
        bool disk_writable = false;
        std::filesystem::path sc_dir;
        if (!tmp_ec && !tmp_base.empty()) {
            sc_dir = tmp_base / "captain_toybox_selfcheck_resolve_bundle";
            std::filesystem::remove_all(sc_dir, tmp_ec);
            if (std::filesystem::create_directories(sc_dir, tmp_ec) && !tmp_ec) {
                disk_writable = true;
            }
        }
        if (disk_writable) {
            const bool exp_ok = r->export_resolve_reference_bundle(sc_dir.u8string(), 7u, &rb_res, &err);
            io_or_mem_ok =
                exp_ok &&
                std::filesystem::is_regular_file(sc_dir / "classic_ref.bmp", tmp_ec) &&
                std::filesystem::is_regular_file(sc_dir / "hd2d_ref.bmp", tmp_ec) &&
                std::filesystem::is_regular_file(sc_dir / "depth_ref.bmp", tmp_ec) &&
                std::filesystem::is_regular_file(sc_dir / "look.cube", tmp_ec) &&
                std::filesystem::is_regular_file(sc_dir / "look.cdl", tmp_ec) &&
                std::filesystem::is_regular_file(sc_dir / "camera_sweep.json", tmp_ec) &&
                std::filesystem::is_regular_file(sc_dir / "resolve_import_guide.txt", tmp_ec) &&
                std::filesystem::is_regular_file(sc_dir / "resolve_bundle.json", tmp_ec);
            std::filesystem::remove_all(sc_dir, tmp_ec);
        } else {
            io_or_mem_ok = r->export_resolve_reference_bundle_impl(nullptr, 7u, &rb_res, &err, {});
        }
        const bool hashes_distinct =
            rb_res.classic_frame_hash_fnv1a != 0u &&
            rb_res.hd2d_frame_hash_fnv1a != 0u &&
            rb_res.depth_frame_hash_fnv1a != 0u &&
            rb_res.classic_frame_hash_fnv1a != rb_res.hd2d_frame_hash_fnv1a &&
            rb_res.hd2d_frame_hash_fnv1a != rb_res.depth_frame_hash_fnv1a &&
            rb_res.classic_frame_hash_fnv1a != rb_res.depth_frame_hash_fnv1a;
        resolve_bundle_ok = empty_rejected && io_or_mem_ok && hashes_distinct;
        resolve_bundle_mix =
            rb_res.classic_frame_hash_fnv1a ^
            (rb_res.hd2d_frame_hash_fnv1a * 1315423911ULL) ^
            (rb_res.depth_frame_hash_fnv1a * 2654435761ULL);
    }

    const bool distinct_ok =
        st_a.lut_applied && st_a.shadows_drawn && st_a.dof_applied &&
        st_a.active_particles > 0u &&
        st_a.frame_hash_fnv1a != st_orig.frame_hash_fnv1a &&
        st_split.frame_hash_fnv1a != st_a.frame_hash_fnv1a &&
        st_split.frame_hash_fnv1a != st_orig.frame_hash_fnv1a &&
        st_sbs.frame_hash_fnv1a != st_a.frame_hash_fnv1a &&
        st_sbs.frame_hash_fnv1a != st_orig.frame_hash_fnv1a &&
        st_sbs.frame_hash_fnv1a != st_split.frame_hash_fnv1a &&
        synth_ok &&
        scenes_ok &&
        weather_moods_ok &&
        camera_sweep_ok &&
        resolve_bundle_ok;

    const std::uint64_t digest =
        st_a.frame_hash_fnv1a ^
        (st_orig.frame_hash_fnv1a * 1315423911ULL) ^
        st_split.frame_hash_fnv1a ^
        (st_sbs.frame_hash_fnv1a * 2654435761ULL) ^
        scenes_mix ^
        moods_mix ^
        sweep_mix ^
        resolve_bundle_mix;
    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex = "0x";
    for (int b = 15; b >= 0; --b) {
        hex.push_back(kHex[(digest >> (b * 4)) & 0xFu]);
    }
    const bool all_ok = json_ok && reject_ok && render_ok && distinct_ok;
    std::string out;
    out.reserve(490u);
    out += "{\"schema\":\"captain.hd2d.toybox_self_check.v1\",\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"json_ok\":";
    out += (json_ok ? "true" : "false");
    out += ",\"reject_ok\":";
    out += (reject_ok ? "true" : "false");
    out += ",\"render_ok\":";
    out += (render_ok ? "true" : "false");
    out += ",\"distinct_ok\":";
    out += (distinct_ok ? "true" : "false");
    out += ",\"synth_lut_ok\":";
    out += (synth_ok ? "true" : "false");
    out += ",\"scenes_ok\":";
    out += (scenes_ok ? "true" : "false");
    out += ",\"weather_moods_ok\":";
    out += (weather_moods_ok ? "true" : "false");
    out += ",\"camera_sweep_ok\":";
    out += (camera_sweep_ok ? "true" : "false");
    out += ",\"resolve_bundle_ok\":";
    out += (resolve_bundle_ok ? "true" : "false");
    out += ",\"digest\":\"";
    out += hex;
    out += "\"}";
    return out;
}

} // namespace captain
