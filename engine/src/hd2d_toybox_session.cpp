#include "captain/hd2d_toybox_session.hpp"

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
    bool defender_variant,
    bool classic_flat,
    std::uint8_t out_rgba[4]) noexcept {
    if (idx == 0u) {
        out_rgba[0] = 0u;
        out_rgba[1] = 0u;
        out_rgba[2] = 0u;
        out_rgba[3] = 0u;
        return;
    }
    switch (idx) {
    case 1u: // Hair / cap
        out_rgba[0] = defender_variant ? 40u : 56u;
        out_rgba[1] = defender_variant ? 36u : 32u;
        out_rgba[2] = defender_variant ? 44u : 24u;
        break;
    case 2u: // Skin
        out_rgba[0] = 248u;
        out_rgba[1] = 204u;
        out_rgba[2] = 160u;
        break;
    case 3u: // Jersey / socks
        out_rgba[0] = defender_variant ? 216u : 32u;
        out_rgba[1] = defender_variant ? 48u : 124u;
        out_rgba[2] = defender_variant ? 52u : 236u;
        break;
    case 4u: // White / trim
        out_rgba[0] = classic_flat ? 248u : 244u;
        out_rgba[1] = classic_flat ? 248u : 246u;
        out_rgba[2] = 252u;
        break;
    default: // Boots / dark trim
        out_rgba[0] = 24u;
        out_rgba[1] = 28u;
        out_rgba[2] = 38u;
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

void set_err(std::string* err, std::string_view msg) {
    if (err != nullptr) {
        *err = std::string(msg);
    }
}

} // namespace

std::string_view to_string(Hd2dToyboxWeatherMood mood) noexcept {
    switch (mood) {
    case Hd2dToyboxWeatherMood::clear_day: return "clear_day";
    case Hd2dToyboxWeatherMood::golden_sunset: return "golden_sunset";
    case Hd2dToyboxWeatherMood::night_floodlight: return "night_floodlight";
    case Hd2dToyboxWeatherMood::rain_derby: return "rain_derby";
    default: return "clear_day";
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
    default: return "slot_a";
    }
}

std::string_view to_string(Hd2dToyboxBurstKind kind) noexcept {
    switch (kind) {
    case Hd2dToyboxBurstKind::turf_dust: return "turf_dust";
    case Hd2dToyboxBurstKind::kick_spark: return "kick_spark";
    case Hd2dToyboxBurstKind::rain_splash: return "rain_splash";
    default: return "turf_dust";
    }
}

bool parse_hd2d_toybox_weather_mood(std::string_view name, Hd2dToyboxWeatherMood& out) noexcept {
    if (name == "clear_day") { out = Hd2dToyboxWeatherMood::clear_day; return true; }
    if (name == "golden_sunset") { out = Hd2dToyboxWeatherMood::golden_sunset; return true; }
    if (name == "night_floodlight") { out = Hd2dToyboxWeatherMood::night_floodlight; return true; }
    if (name == "rain_derby") { out = Hd2dToyboxWeatherMood::rain_derby; return true; }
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
    return false;
}

bool parse_hd2d_toybox_burst_kind(std::string_view name, Hd2dToyboxBurstKind& out) noexcept {
    if (name == "turf_dust" || name == "dust") { out = Hd2dToyboxBurstKind::turf_dust; return true; }
    if (name == "kick_spark" || name == "spark") { out = Hd2dToyboxBurstKind::kick_spark; return true; }
    if (name == "rain_splash" || name == "rain") { out = Hd2dToyboxBurstKind::rain_splash; return true; }
    return false;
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
        s.shadow_opacity = 0.56f;
        s.floodlight_intensity = 0.25f;
        s.rim_light_strength = 0.38f;
        s.ambient_r = 0.98f;
        s.ambient_g = 1.00f;
        s.ambient_b = 1.02f;
        s.warmth = 0.03f;
        s.rain_density = 0.0f;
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
        s.bloom_intensity = 0.54f;
        s.saturation = 1.14f;
        s.warmth = 0.34f;
        s.rain_density = 0.0f;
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
        s.bloom_threshold = 0.62f;
        s.bloom_intensity = 0.76f;
        s.contrast = 1.14f;
        s.warmth = -0.18f;
        s.rain_density = 0.0f;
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
        s.bloom_intensity = 0.62f;
        s.saturation = 0.90f;
        s.warmth = -0.12f;
        s.rain_density = 0.78f;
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
    s.bloom_threshold = clampf(s.bloom_threshold, 0.1f, 1.0f);
    s.bloom_intensity = clampf(s.bloom_intensity, 0.0f, 2.0f);

    s.contrast = clampf(s.contrast, 0.5f, 1.8f);
    s.saturation = clampf(s.saturation, 0.0f, 2.0f);
    s.warmth = clampf(s.warmth, -1.0f, 1.0f);
    s.lut_intensity = clampf(s.lut_intensity, 0.0f, 1.0f);

    s.turf_dust_rate = clampf(s.turf_dust_rate, 0.0f, 1.0f);
    s.kick_spark_intensity = clampf(s.kick_spark_intensity, 0.0f, 1.0f);
    s.rain_density = clampf(s.rain_density, 0.0f, 1.0f);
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
    append_json_float(out, "bloom_threshold", s.bloom_threshold, true);
    append_json_float(out, "bloom_intensity", s.bloom_intensity, true);
    append_json_float(out, "contrast", s.contrast, true);
    append_json_float(out, "saturation", s.saturation, true);
    append_json_float(out, "warmth", s.warmth, true);
    out += "\"lut_cube_path\":";
    append_json_escaped(out, s.lut_cube_path);
    out.push_back(',');
    append_json_float(out, "lut_intensity", s.lut_intensity, true);
    out += "\"texture_tier\":";
    append_json_escaped(out, to_string(s.texture_tier));
    out.push_back(',');
    out += "\"sprite_folder_override\":";
    append_json_escaped(out, s.sprite_folder_override);
    out.push_back(',');
    append_json_float(out, "turf_dust_rate", s.turf_dust_rate, true);
    append_json_float(out, "kick_spark_intensity", s.kick_spark_intensity, true);
    append_json_float(out, "rain_density", s.rain_density, true);
    append_json_bool(out, "show_cutin_overlay", s.show_cutin_overlay, false);
    out.push_back('}');
    return out;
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
    depth_buf_.assign(px_count, 1.0f);
    blur_tmp_.assign(px_count * 4u, 0u);
    return true;
}

void Hd2dToyboxRenderer::set_look_a(const Hd2dToyboxLookSpec& spec) {
    look_a_ = spec;
    clamp_hd2d_toybox_look(look_a_);
}

void Hd2dToyboxRenderer::set_look_b(const Hd2dToyboxLookSpec& spec) {
    look_b_ = spec;
    clamp_hd2d_toybox_look(look_b_);
}

void Hd2dToyboxRenderer::set_split_ratio(float ratio) noexcept {
    split_ratio_ = clampf(ratio, 0.0f, 1.0f);
}

void Hd2dToyboxRenderer::set_lut_a(const Hd2dCubeLut3D* lut) {
    if (lut != nullptr && lut->is_valid()) {
        lut_a_ = *lut;
        has_lut_a_ = true;
    } else {
        lut_a_ = Hd2dCubeLut3D{};
        has_lut_a_ = false;
    }
}

void Hd2dToyboxRenderer::set_lut_b(const Hd2dCubeLut3D* lut) {
    if (lut != nullptr && lut->is_valid()) {
        lut_b_ = *lut;
        has_lut_b_ = true;
    } else {
        lut_b_ = Hd2dCubeLut3D{};
        has_lut_b_ = false;
    }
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
    return true;
}

void Hd2dToyboxRenderer::clear_custom_sprites() noexcept {
    for (auto& s : custom_sprites_) {
        s.w = 0u;
        s.h = 0u;
        s.rgba.clear();
    }
}

void Hd2dToyboxRenderer::reset_particles() noexcept {
    for (auto& p : particles_) {
        p = Particle{};
    }
}

void Hd2dToyboxRenderer::trigger_particle_burst(Hd2dToyboxBurstKind kind, float intensity) noexcept {
    const float clamped_i = clampf(intensity, 0.1f, 2.0f);
    const std::size_t spawn_target = (kind == Hd2dToyboxBurstKind::rain_splash) ? 32u : 18u;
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
    const float rain_d = (compare_mode_ == Hd2dToyboxCompareMode::slot_b)
        ? look_b_.rain_density : look_a_.rain_density;
    if (rain_d > 0.08f && (frame_index % 2u) == 0u) {
        trigger_particle_burst(Hd2dToyboxBurstKind::rain_splash, rain_d);
    }
    for (Particle& p : particles_) {
        if (!p.active) {
            continue;
        }
        p.x += p.vx;
        p.y += p.vy;
        if (p.kind == Hd2dToyboxBurstKind::turf_dust) {
            p.vy += 0.0005f;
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
    std::vector<std::uint8_t>& target_rgba) noexcept {
    const std::size_t w = width_;
    const std::size_t h = height_;
    if (w == 0u || h == 0u || target_rgba.size() < w * h * 4u) {
        return;
    }

    const float tilt_norm = classic_flat ? 0.0f : clampf(spec.tilt_deg / 45.0f, 0.0f, 1.0f);
    const float horizon_frac = classic_flat
        ? 0.28f
        : clampf(0.18f + tilt_norm * 0.16f - (spec.camera_height - 1.25f) * 0.06f, 0.12f, 0.42f);
    const std::size_t horizon_y = static_cast<std::size_t>(std::lround(horizon_frac * static_cast<float>(h)));
    const float fov_scale = classic_flat ? 1.0f : (42.0f / clampf(spec.fov_deg, 25.0f, 75.0f));
    const float eff_zoom = classic_flat ? 1.0f : spec.zoom * fov_scale;

    const float anim_phase = static_cast<float>(frame_counter_ % 180u) / 180.0f;
    const float run_bob = std::sin(anim_phase * 2.0f * kPi) * 0.008f;

    // 1. Background sky + distant stadium stands + perspective mowed grass pitch + depth buffer
    for (std::size_t y = 0u; y < h; ++y) {
        const float vy = static_cast<float>(y) / static_cast<float>(h);
        for (std::size_t x = 0u; x < w; ++x) {
            const float vx = static_cast<float>(x) / static_cast<float>(w);
            const std::size_t idx = y * w + x;
            float r = 0.0f, g = 0.0f, b = 0.0f;
            float depth = 0.95f;

            if (y < horizon_y) {
                const float sky_t = static_cast<float>(y) / static_cast<float>(std::max<std::size_t>(1u, horizon_y));
                if (classic_flat) {
                    r = 0.26f;
                    g = 0.58f;
                    b = 0.96f;
                    if (y + 18u >= horizon_y) {
                        const bool stand_band = ((x / 10u + y / 4u) % 3u) != 0u;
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
                    } else {
                        r = 0.18f + 0.32f * sky_t;
                        g = 0.48f + 0.28f * sky_t;
                        b = 0.86f + 0.10f * sky_t;
                    }
                    // Stadium stands silhouette band + crowd flecks
                    const float stand_top = horizon_frac - 0.09f;
                    if (vy >= stand_top) {
                        const bool seat_dot = (((x / 5u) * 13u + (y / 3u) * 7u) % 11u) < 4u;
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
                depth = clampf(1.0f - ground_v * 0.78f, 0.15f, 0.90f);

                const float proj_div = classic_flat ? 1.0f : (0.35f + ground_v * 0.95f) / eff_zoom;
                const float world_x = (vx - 0.5f) / std::max(0.20f, proj_div) + 0.5f;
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
                    r = ((stripe != 0) ? 0.07f : 0.12f) + detail_boost;
                    g = ((stripe != 0) ? 0.56f : 0.66f) + detail_boost * 1.4f;
                    b = ((stripe != 0) ? 0.14f : 0.18f);
                }

                // Crisp white pitch markings (touchline, halfway, penalty box).
                const bool on_half = std::fabs(world_x - 0.50f) < 0.008f;
                const bool on_box_h = std::fabs(ground_v - 0.16f) < 0.015f || std::fabs(ground_v - 0.92f) < 0.015f;
                const bool on_mid_arc = std::fabs(std::hypot((world_x - 0.50f) * 1.15f, (ground_v - 0.54f)) - 0.16f) < 0.012f;
                if (on_half || on_box_h || on_mid_arc) {
                    r = 0.93f;
                    g = 0.95f;
                    b = 0.94f;
                }
            }

            if (!classic_flat) {
                r *= spec.ambient_r;
                g *= spec.ambient_g;
                b *= spec.ambient_b;

                // Additive floodlight cones anchored at top corners.
                if (spec.floodlight_intensity > 0.01f) {
                    const float d_left = std::hypot(vx - 0.16f, vy - 0.10f);
                    const float d_right = std::hypot(vx - 0.84f, vy - 0.10f);
                    const float beam = (std::max(0.0f, 1.0f - d_left * 1.5f) +
                                        std::max(0.0f, 1.0f - d_right * 1.5f)) *
                                       0.24f * spec.floodlight_intensity;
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

    // Helper for drawing a grounded directional shadow & crisp upright pixel sprite.
    struct ActorPlacement {
        std::size_t slot;
        float cx;
        float foot_y;
        float depth;
        float scale;
        bool defender;
        bool is_ball;
        bool flip_x;
    };
    const std::array<ActorPlacement, 3> actors = {{
        {1u, 0.67f, 0.53f, 0.62f, 2.5f * eff_zoom, true,  false, true},
        {0u, 0.46f, 0.69f + run_bob, 0.49f, 3.1f * eff_zoom, false, false, false},
        {2u, 0.56f, 0.70f, 0.48f, 2.2f * eff_zoom, false, true,  false}
    }};

    const float az_rad = spec.sun_azimuth_deg * (kPi / 180.0f);
    const float el_rad = spec.sun_elevation_deg * (kPi / 180.0f);
    const float shadow_len = 0.85f / std::max(0.20f, std::tan(el_rad));
    const float sh_dx = std::cos(az_rad) * shadow_len;
    const float sh_dy = std::max(0.22f, std::sin(az_rad) * 0.35f + 0.38f);

    for (const ActorPlacement& act : actors) {
        const CustomSpriteBuffer& custom = custom_sprites_[act.slot];
        const bool has_custom = !custom.rgba.empty() && custom.w > 0u && custom.h > 0u;
        const std::uint32_t spr_w = has_custom ? custom.w : (act.is_ball ? kSynBallW : kSynStrikerW);
        const std::uint32_t spr_h = has_custom ? custom.h : (act.is_ball ? kSynBallH : kSynStrikerH);

        const float tier_mult = (spec.texture_tier == Hd2dToyboxTextureTier::detailed_2x) ? 1.0f : 1.0f;
        const float px_scale = std::max(1.0f, act.scale * tier_mult * (static_cast<float>(h) / 270.0f));
        const int draw_w = std::max(4, static_cast<int>(std::lround(static_cast<float>(spr_w) * px_scale)));
        const int draw_h = std::max(4, static_cast<int>(std::lround(static_cast<float>(spr_h) * px_scale)));
        const int foot_px = static_cast<int>(std::lround(act.foot_y * static_cast<float>(h)));
        const int center_px = static_cast<int>(std::lround(act.cx * static_cast<float>(w)));
        const int x0 = center_px - draw_w / 2;
        const int y0 = foot_px - draw_h;

        // Grounded directional shadow silhouette (skipped in classic_flat if disabled).
        if (!classic_flat && spec.shadows_enabled && spec.shadow_opacity > 0.01f) {
            const int sh_h = std::max(3, static_cast<int>(std::lround(static_cast<float>(draw_h) * 0.42f)));
            for (int sy = 0; sy < sh_h; ++sy) {
                const float t = static_cast<float>(sy) / static_cast<float>(std::max(1, sh_h - 1));
                const int py = foot_px + static_cast<int>(std::lround(t * static_cast<float>(sh_h) * sh_dy));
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
                    const int px = x0 + skew_x + sx;
                    if (px < 0 || px >= static_cast<int>(w)) {
                        continue;
                    }
                    const std::size_t di = static_cast<std::size_t>(py) * w + static_cast<std::size_t>(px);
                    const float falloff = clampf(edge, 0.0f, 1.0f) * (1.0f - t * 0.45f) * spec.shadow_opacity;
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
                if (px < 0 || px >= static_cast<int>(w)) {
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
                    synthetic_palette_rgba(pal, false, classic_flat, rgba_px);
                } else {
                    const std::uint8_t pal = kSynStrikerRows[static_cast<std::size_t>(src_y) * spr_w + src_x];
                    synthetic_palette_rgba(pal, act.defender, classic_flat, rgba_px);
                }
                if (rgba_px[3] < 16u) {
                    continue;
                }

                float rr = static_cast<float>(rgba_px[0]) / 255.0f;
                float gg = static_cast<float>(rgba_px[1]) / 255.0f;
                float bb = static_cast<float>(rgba_px[2]) / 255.0f;

                if (!classic_flat) {
                    rr *= (0.70f + 0.35f * spec.ambient_r);
                    gg *= (0.70f + 0.35f * spec.ambient_g);
                    bb *= (0.70f + 0.35f * spec.ambient_b);
                    if ((dx < 2 || dx >= draw_w - 2 || dy < 2) && spec.rim_light_strength > 0.01f) {
                        const float rim = 0.24f * spec.rim_light_strength;
                        rr += rim * (0.85f + std::max(0.0f, spec.warmth) * 0.25f);
                        gg += rim * 0.90f;
                        bb += rim * (0.95f - std::max(0.0f, spec.warmth) * 0.25f);
                    }
                }

                const std::size_t di = static_cast<std::size_t>(py) * w + static_cast<std::size_t>(px);
                depth_buf_[di] = act.depth;
                const std::size_t pi = di * 4u;
                target_rgba[pi + 0u] = float_to_u8(rr);
                target_rgba[pi + 1u] = float_to_u8(gg);
                target_rgba[pi + 2u] = float_to_u8(bb);
                target_rgba[pi + 3u] = 255u;
            }
        }
    }

    // Optional cut-in inset card (resembling CT2_HD2D_PoC_1080p1.mp4 top-left box).
    if (!classic_flat && spec.show_cutin_overlay) {
        const std::size_t cw = std::max<std::size_t>(40u, w / 4u);
        const std::size_t ch = std::max<std::size_t>(26u, h / 5u);
        const std::size_t cx0 = std::max<std::size_t>(6u, w / 36u);
        const std::size_t cy0 = std::max<std::size_t>(6u, h / 24u);
        for (std::size_t dy = 0u; dy < ch && (cy0 + dy) < h; ++dy) {
            for (std::size_t dx = 0u; dx < cw && (cx0 + dx) < w; ++dx) {
                const bool border = (dx < 2u || dy < 2u || dx + 2u >= cw || dy + 2u >= ch);
                const std::size_t di = (cy0 + dy) * w + (cx0 + dx);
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
    if (!classic_flat) {
        for (const Particle& p : particles_) {
            if (!p.active) {
                continue;
            }
            const int px = static_cast<int>(std::lround(p.x * static_cast<float>(w)));
            const int py = static_cast<int>(std::lround(p.y * static_cast<float>(h)));
            const int rad = (p.kind == Hd2dToyboxBurstKind::rain_splash) ? 0 : 1;
            const int streak_h = (p.kind == Hd2dToyboxBurstKind::rain_splash) ? 5 : rad;
            const float fade = static_cast<float>(p.life) / static_cast<float>(std::max<std::uint16_t>(1u, p.max_life));
            for (int oy = -rad; oy <= streak_h; ++oy) {
                for (int ox = -rad; ox <= rad; ++ox) {
                    const int tx = px + ox;
                    const int ty = py + oy;
                    if (tx < 0 || tx >= static_cast<int>(w) || ty < 0 || ty >= static_cast<int>(h)) {
                        continue;
                    }
                    const std::size_t pi = (static_cast<std::size_t>(ty) * w + static_cast<std::size_t>(tx)) * 4u;
                    if (p.kind == Hd2dToyboxBurstKind::kick_spark) {
                        target_rgba[pi + 0u] = clamp_u8(static_cast<int>(target_rgba[pi + 0u]) + static_cast<int>(190.0f * fade * spec.kick_spark_intensity));
                        target_rgba[pi + 1u] = clamp_u8(static_cast<int>(target_rgba[pi + 1u]) + static_cast<int>(140.0f * fade * spec.kick_spark_intensity));
                        target_rgba[pi + 2u] = clamp_u8(static_cast<int>(target_rgba[pi + 2u]) + static_cast<int>(55.0f * fade * spec.kick_spark_intensity));
                    } else if (p.kind == Hd2dToyboxBurstKind::turf_dust) {
                        const float k = fade * 0.65f * spec.turf_dust_rate;
                        target_rgba[pi + 0u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 0u]) * (1.0f - k) + 178.0f * k));
                        target_rgba[pi + 1u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 1u]) * (1.0f - k) + 166.0f * k));
                        target_rgba[pi + 2u] = clamp_u8(static_cast<int>(static_cast<float>(target_rgba[pi + 2u]) * (1.0f - k) + 132.0f * k));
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
    if (!classic_flat && spec.dof_enabled && spec.aperture_blur > 0.01f && blur_tmp_.size() >= w * h * 4u) {
        std::memcpy(blur_tmp_.data(), target_rgba.data(), w * h * 4u);
        for (std::size_t y = 0u; y < h; ++y) {
            for (std::size_t x = 0u; x < w; ++x) {
                const std::size_t di = y * w + x;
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
                        const int sx = std::clamp(static_cast<int>(x) + ox, 0, static_cast<int>(w) - 1);
                        const std::size_t sp = (static_cast<std::size_t>(sy) * w + static_cast<std::size_t>(sx)) * 4u;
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
    if (!classic_flat) {
        const std::size_t px_count = w * h;
        for (std::size_t i = 0u; i < px_count; ++i) {
            const std::size_t pi = i * 4u;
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
        if (lut != nullptr && lut->is_valid() && spec.lut_intensity > 0.001f) {
            lut->apply_rgba8_buffer(target_rgba.data(), px_count, spec.lut_intensity);
        }
    }
}

bool Hd2dToyboxRenderer::render_sandbox_frame() noexcept {
    if (width_ == 0u || height_ == 0u || rgba_out_.empty()) {
        return false;
    }

    last_stats_ = Hd2dToyboxRenderStats{};
    last_stats_.width = width_;
    last_stats_.height = height_;
    for (const Particle& p : particles_) {
        if (p.active) {
            ++last_stats_.active_particles;
        }
    }
    for (const auto& cs : custom_sprites_) {
        if (!cs.rgba.empty()) {
            last_stats_.custom_sprite_active = true;
            break;
        }
    }

    if (compare_mode_ == Hd2dToyboxCompareMode::classic_original) {
        render_view_into(look_a_, nullptr, true, rgba_out_);
    } else if (compare_mode_ == Hd2dToyboxCompareMode::slot_b) {
        const Hd2dCubeLut3D* lb = has_lut_b_ ? &lut_b_ : (has_lut_a_ ? &lut_a_ : nullptr);
        render_view_into(look_b_, lb, false, rgba_out_);
        last_stats_.lut_applied = (lb != nullptr && look_b_.lut_intensity > 0.001f);
        last_stats_.shadows_drawn = look_b_.shadows_enabled;
        last_stats_.dof_applied = look_b_.dof_enabled && look_b_.aperture_blur > 0.01f;
    } else if (compare_mode_ == Hd2dToyboxCompareMode::split_wipe) {
        render_view_into(look_a_, nullptr, true, rgba_left_tmp_);
        const Hd2dCubeLut3D* la = has_lut_a_ ? &lut_a_ : nullptr;
        render_view_into(look_a_, la, false, rgba_out_);
        last_stats_.lut_applied = (la != nullptr && look_a_.lut_intensity > 0.001f);
        last_stats_.shadows_drawn = look_a_.shadows_enabled;
        last_stats_.dof_applied = look_a_.dof_enabled && look_a_.aperture_blur > 0.01f;
        const std::size_t split_x = std::min<std::size_t>(
            width_,
            static_cast<std::size_t>(std::lround(split_ratio_ * static_cast<float>(width_))));
        for (std::size_t y = 0u; y < height_; ++y) {
            for (std::size_t x = 0u; x < width_; ++x) {
                const std::size_t pi = (y * width_ + x) * 4u;
                if (x + 1u >= split_x && x <= split_x + 1u) {
                    rgba_out_[pi + 0u] = 250u;
                    rgba_out_[pi + 1u] = 250u;
                    rgba_out_[pi + 2u] = 250u;
                } else if (x < split_x) {
                    rgba_out_[pi + 0u] = rgba_left_tmp_[pi + 0u];
                    rgba_out_[pi + 1u] = rgba_left_tmp_[pi + 1u];
                    rgba_out_[pi + 2u] = rgba_left_tmp_[pi + 2u];
                }
            }
        }
    } else {
        const Hd2dCubeLut3D* la = has_lut_a_ ? &lut_a_ : nullptr;
        render_view_into(look_a_, la, false, rgba_out_);
        last_stats_.lut_applied = (la != nullptr && look_a_.lut_intensity > 0.001f);
        last_stats_.shadows_drawn = look_a_.shadows_enabled;
        last_stats_.dof_applied = look_a_.dof_enabled && look_a_.aperture_blur > 0.01f;
    }

    last_stats_.frame_hash_fnv1a = fnv_bytes(kFnvOffset, rgba_out_.data(), rgba_out_.size());
    return true;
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
    const Hd2dToyboxLookSpec def = make_default_hd2d_toybox_look();
    const std::string json = serialize_hd2d_toybox_look_json(def);
    Hd2dToyboxLookSpec parsed{};
    std::string err;
    const bool json_ok = parse_hd2d_toybox_look_json(json, parsed, &err) &&
                         parsed.look_name == def.look_name &&
                         std::fabs(parsed.tilt_deg - def.tilt_deg) < 0.01f;

    Hd2dToyboxLookSpec sentinel = parsed;
    const bool reject_ok = !parse_hd2d_toybox_look_json("{\"unknown_x\":1}", sentinel, &err) &&
                           sentinel.look_name == parsed.look_name;

    bool render_ok = r->resize(320u, 180u);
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

    const bool distinct_ok =
        st_a.lut_applied && st_a.shadows_drawn && st_a.dof_applied &&
        st_a.active_particles > 0u &&
        st_a.frame_hash_fnv1a != st_orig.frame_hash_fnv1a &&
        st_split.frame_hash_fnv1a != st_a.frame_hash_fnv1a &&
        st_split.frame_hash_fnv1a != st_orig.frame_hash_fnv1a;

    const std::uint64_t digest = st_a.frame_hash_fnv1a ^ (st_orig.frame_hash_fnv1a * 1315423911ULL) ^ st_split.frame_hash_fnv1a;
    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex = "0x";
    for (int b = 15; b >= 0; --b) {
        hex.push_back(kHex[(digest >> (b * 4)) & 0xFu]);
    }
    const bool all_ok = json_ok && reject_ok && render_ok && distinct_ok;
    std::string out;
    out.reserve(320u);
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
    out += ",\"digest\":\"";
    out += hex;
    out += "\"}";
    return out;
}

} // namespace captain
