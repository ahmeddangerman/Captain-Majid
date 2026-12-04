#include "captain/classic_agy_shader_presets.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace captain {
namespace {

std::string ascii_lower_copy(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (const char ch : sv) {
        const unsigned char u = static_cast<unsigned char>(ch);
        out.push_back(static_cast<char>(std::tolower(u)));
    }
    return out;
}

bool is_valid_utf8_no_ctrl(std::string_view sv) noexcept {
    std::size_t i = 0;
    while (i < sv.size()) {
        const unsigned char b0 = static_cast<unsigned char>(sv[i]);
        if (b0 < 0x20u || b0 == 0x7Fu) {
            return false;
        }
        if (b0 <= 0x7Fu) {
            ++i;
            continue;
        }
        std::size_t extra = 0;
        if (b0 >= 0xC2u && b0 <= 0xDFu) extra = 1;
        else if (b0 >= 0xE0u && b0 <= 0xEFu) extra = 2;
        else if (b0 >= 0xF0u && b0 <= 0xF4u) extra = 3;
        else return false;
        if (i + extra >= sv.size()) return false;
        for (std::size_t k = 1; k <= extra; ++k) {
            const unsigned char bk = static_cast<unsigned char>(sv[i + k]);
            if ((bk & 0xC0u) != 0x80u) return false;
            if (k == 1) {
                if (b0 == 0xE0u && bk < 0xA0u) return false;
                if (b0 == 0xEDu && bk > 0x9Fu) return false;
                if (b0 == 0xF0u && bk < 0x90u) return false;
                if (b0 == 0xF4u && bk > 0x8Fu) return false;
            }
        }
        i += 1u + extra;
    }
    return true;
}

bool ends_with_ci(std::string_view sv, std::string_view suffix) noexcept {
    if (sv.size() < suffix.size()) return false;
    const std::size_t off = sv.size() - suffix.size();
    for (std::size_t i = 0; i < suffix.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(sv[off + i]);
        const unsigned char b = static_cast<unsigned char>(suffix[i]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

std::string_view shader_language_name(ClassicShaderLanguage lang) noexcept {
    return (lang == ClassicShaderLanguage::hlsl_sm4) ? "hlsl_sm4" : "glsl_330";
}

ClassicShaderLanguage parse_shader_language(std::string_view s) {
    const auto lower = ascii_lower_copy(s);
    if (lower.empty() || lower == "glsl" || lower == "glsl_330") {
        return ClassicShaderLanguage::glsl_330;
    }
    if (lower == "hlsl" || lower == "hlsl_sm4") {
        return ClassicShaderLanguage::hlsl_sm4;
    }
    throw std::invalid_argument("Unsupported shader_language: " + std::string(s));
}

// ---------------------------------------------------------------------------
// Locale-Independent JSON Parser & Formatter
// ---------------------------------------------------------------------------

struct ShaderJsonValue {
    enum class Kind : std::uint8_t {
        null_val,
        bool_val,
        number_val,
        string_val,
        array_val,
        object_val
    };
    Kind kind = Kind::null_val;
    bool bool_data = false;
    double number_data = 0.0;
    bool is_integer = false;
    std::string string_data{};
    std::vector<ShaderJsonValue> array_data{};
    std::vector<std::pair<std::string, ShaderJsonValue>> object_data{};

    const ShaderJsonValue* find(std::string_view key) const noexcept {
        if (kind != Kind::object_val) return nullptr;
        for (const auto& kv : object_data) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

class ShaderJsonParser {
public:
    explicit ShaderJsonParser(std::string_view src) : src_(src) {}

    ShaderJsonValue parse_root() {
        skip_ws();
        auto val = parse_value(0);
        skip_ws();
        if (pos_ != src_.size()) {
            throw std::invalid_argument("Trailing data after shader JSON document");
        }
        return val;
    }

private:
    static constexpr int kMaxDepth = 24;

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= src_.size()) throw std::invalid_argument("Unexpected end of shader JSON");
        return src_[pos_];
    }

    char take() {
        const char c = peek();
        ++pos_;
        return c;
    }

    void expect_literal(std::string_view lit) {
        if (src_.substr(pos_, lit.size()) != lit) {
            throw std::invalid_argument("Invalid literal in shader JSON");
        }
        pos_ += lit.size();
    }

    std::uint32_t parse_hex4() {
        if (pos_ + 4 > src_.size()) throw std::invalid_argument("Truncated JSON unicode escape");
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = src_[pos_++];
            v <<= 4u;
            if (c >= '0' && c <= '9') v |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<std::uint32_t>(c - 'A' + 10);
            else throw std::invalid_argument("Invalid hex escape in JSON");
        }
        return v;
    }

    static void append_utf8(char32_t cp, std::string& out) {
        if (cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
            throw std::invalid_argument("Invalid codepoint in JSON string");
        }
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
        if (take() != '"') throw std::invalid_argument("Expected JSON string");
        std::string out;
        while (true) {
            const char c = take();
            if (c == '"') break;
            if (static_cast<unsigned char>(c) < 0x20u) {
                throw std::invalid_argument("Control char in JSON string");
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            const char esc = take();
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
                const std::uint32_t u1 = parse_hex4();
                char32_t cp = u1;
                if (u1 >= 0xD800u && u1 <= 0xDBFFu) {
                    if (pos_ + 2 > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1] != 'u') {
                        throw std::invalid_argument("Unpaired JSON surrogate");
                    }
                    pos_ += 2;
                    const std::uint32_t u2 = parse_hex4();
                    if (u2 < 0xDC00u || u2 > 0xDFFFu) {
                        throw std::invalid_argument("Invalid JSON low surrogate");
                    }
                    cp = 0x10000u + (((u1 - 0xD800u) << 10u) | (u2 - 0xDC00u));
                } else if (u1 >= 0xDC00u && u1 <= 0xDFFFu) {
                    throw std::invalid_argument("Unexpected low surrogate");
                }
                append_utf8(cp, out);
                break;
            }
            default:
                throw std::invalid_argument("Invalid JSON escape");
            }
        }
        return out;
    }

    ShaderJsonValue parse_number() {
        const std::size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
            throw std::invalid_argument("Invalid JSON number");
        }
        if (src_[pos_] == '0') {
            ++pos_;
            if (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                throw std::invalid_argument("Leading zero in JSON number");
            }
        } else {
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        bool is_int = true;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_int = false;
            ++pos_;
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                throw std::invalid_argument("Expected fraction digits in JSON number");
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_int = false;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                throw std::invalid_argument("Expected exponent digits in JSON number");
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }

        const std::string token(src_.substr(start, pos_ - start));
        std::istringstream iss(token);
        iss.imbue(std::locale::classic());
        double num = 0.0;
        iss >> num;
        if (iss.fail() || !iss.eof() || !std::isfinite(num)) {
            throw std::invalid_argument("Out-of-range JSON number");
        }
        ShaderJsonValue val;
        val.kind = ShaderJsonValue::Kind::number_val;
        val.number_data = num;
        val.is_integer = is_int;
        return val;
    }

    ShaderJsonValue parse_value(int depth) {
        if (depth > kMaxDepth) throw std::invalid_argument("Shader JSON nesting limit exceeded");
        skip_ws();
        const char c = peek();
        if (c == '"') {
            ShaderJsonValue v;
            v.kind = ShaderJsonValue::Kind::string_val;
            v.string_data = parse_string();
            return v;
        }
        if (c == '{') {
            take();
            ShaderJsonValue v;
            v.kind = ShaderJsonValue::Kind::object_val;
            skip_ws();
            if (peek() == '}') {
                take();
                return v;
            }
            while (true) {
                skip_ws();
                std::string key = parse_string();
                skip_ws();
                if (take() != ':') throw std::invalid_argument("Expected ':' in shader JSON");
                ShaderJsonValue val = parse_value(depth + 1);
                for (const auto& kv : v.object_data) {
                    if (kv.first == key) throw std::invalid_argument("Duplicate JSON key: " + key);
                }
                v.object_data.emplace_back(std::move(key), std::move(val));
                skip_ws();
                const char sep = take();
                if (sep == '}') break;
                if (sep != ',') throw std::invalid_argument("Expected ',' or '}' in shader JSON");
            }
            return v;
        }
        if (c == '[') {
            take();
            ShaderJsonValue v;
            v.kind = ShaderJsonValue::Kind::array_val;
            skip_ws();
            if (peek() == ']') {
                take();
                return v;
            }
            while (true) {
                v.array_data.push_back(parse_value(depth + 1));
                skip_ws();
                const char sep = take();
                if (sep == ']') break;
                if (sep != ',') throw std::invalid_argument("Expected ',' or ']' in shader JSON");
            }
            return v;
        }
        if (c == 't') {
            expect_literal("true");
            ShaderJsonValue v;
            v.kind = ShaderJsonValue::Kind::bool_val;
            v.bool_data = true;
            return v;
        }
        if (c == 'f') {
            expect_literal("false");
            ShaderJsonValue v;
            v.kind = ShaderJsonValue::Kind::bool_val;
            v.bool_data = false;
            return v;
        }
        if (c == 'n') {
            expect_literal("null");
            return ShaderJsonValue{};
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return parse_number();
        }
        throw std::invalid_argument("Unexpected token in shader JSON");
    }

    std::string_view src_;
    std::size_t pos_ = 0;
};

void append_json_str(std::string_view text, std::string& out) {
    out.push_back('"');
    for (const char ch : text) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out.push_back(ch); break;
        }
    }
    out.push_back('"');
}

std::string format_float(float val) {
    if (!std::isfinite(val)) {
        throw std::invalid_argument("Cannot format non-finite float");
    }
    if (std::fabs(val) < 1e-6f) {
        val = 0.0f;
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(4) << val;
    std::string s = oss.str();
    const auto dot = s.find('.');
    if (dot != std::string::npos) {
        while (s.size() > dot + 2u && s.back() == '0') {
            s.pop_back();
        }
    }
    return s;
}

float opt_float(const ShaderJsonValue& obj, std::string_view key, float def) {
    const auto* v = obj.find(key);
    if (!v) return def;
    if (v->kind != ShaderJsonValue::Kind::number_val) {
        throw std::invalid_argument(std::string("Expected number field '") + std::string(key) + "'");
    }
    return static_cast<float>(v->number_data);
}

std::string opt_string(const ShaderJsonValue& obj, std::string_view key, std::string_view def = "") {
    const auto* v = obj.find(key);
    if (!v) return std::string(def);
    if (v->kind != ShaderJsonValue::Kind::string_val) {
        throw std::invalid_argument(std::string("Expected string field '") + std::string(key) + "'");
    }
    return v->string_data;
}

bool opt_bool(const ShaderJsonValue& obj, std::string_view key, bool def) {
    const auto* v = obj.find(key);
    if (!v) return def;
    if (v->kind != ShaderJsonValue::Kind::bool_val) {
        throw std::invalid_argument(std::string("Expected boolean field '") + std::string(key) + "'");
    }
    return v->bool_data;
}

ClassicShaderPreset parse_preset_object(const ShaderJsonValue& obj) {
    if (obj.kind != ShaderJsonValue::Kind::object_val) {
        throw std::invalid_argument("Shader preset entry must be a JSON object");
    }
    const auto* id_val = obj.find("id");
    if (!id_val || id_val->kind != ShaderJsonValue::Kind::string_val) {
        throw std::invalid_argument("Missing or invalid 'id' field in shader preset");
    }
    const auto parsed_id = parse_classic_shader_preset_id(id_val->string_data);
    if (!parsed_id) {
        throw std::invalid_argument("Unknown shader preset id: " + id_val->string_data);
    }

    ClassicShaderPreset preset = builtin_classic_shader_preset(*parsed_id);
    preset.name = opt_string(obj, "name", preset.name);
    preset.scanline_strength = opt_float(obj, "scanline_strength", preset.scanline_strength);
    preset.mask_strength = opt_float(obj, "mask_strength", preset.mask_strength);
    preset.curvature = opt_float(obj, "curvature", preset.curvature);
    preset.bloom_strength = opt_float(obj, "bloom_strength", preset.bloom_strength);
    preset.gamma = opt_float(obj, "gamma", preset.gamma);
    preset.saturation = opt_float(obj, "saturation", preset.saturation);
    preset.warmth = opt_float(obj, "warmth", preset.warmth);
    preset.vignette_strength = opt_float(obj, "vignette_strength", preset.vignette_strength);
    preset.shader_language = parse_shader_language(opt_string(obj, "shader_language", "glsl_330"));
    preset.external_shader_path = opt_string(obj, "external_shader_path", preset.external_shader_path);
    validate_classic_shader_preset(preset);
    return preset;
}

void append_preset_json(const ClassicShaderPreset& preset, std::string& out) {
    out += "{\"id\":";
    append_json_str(classic_shader_preset_id_name(preset.id), out);
    out += ",\"name\":";
    append_json_str(preset.name, out);
    out += ",\"scanline_strength\":";
    out += format_float(preset.scanline_strength);
    out += ",\"mask_strength\":";
    out += format_float(preset.mask_strength);
    out += ",\"curvature\":";
    out += format_float(preset.curvature);
    out += ",\"bloom_strength\":";
    out += format_float(preset.bloom_strength);
    out += ",\"gamma\":";
    out += format_float(preset.gamma);
    out += ",\"saturation\":";
    out += format_float(preset.saturation);
    out += ",\"warmth\":";
    out += format_float(preset.warmth);
    out += ",\"vignette_strength\":";
    out += format_float(preset.vignette_strength);
    out += ",\"shader_language\":";
    append_json_str(shader_language_name(preset.shader_language), out);
    out += ",\"external_shader_path\":";
    append_json_str(preset.external_shader_path, out);
    out += "}";
}

float clamp01(float v) noexcept {
    return std::max(0.0f, std::min(1.0f, v));
}

std::uint8_t to_byte(float v) noexcept {
    const float clamped = clamp01(v) * 255.0f;
    return static_cast<std::uint8_t>(std::lround(clamped));
}

bool is_identity_preset(const ClassicShaderPreset& p) noexcept {
    return p.scanline_strength == 0.0f &&
           p.mask_strength == 0.0f &&
           p.curvature == 0.0f &&
           p.bloom_strength == 0.0f &&
           p.vignette_strength == 0.0f &&
           p.warmth == 0.0f &&
           std::fabs(p.saturation - 1.0f) < 1e-5f &&
           std::fabs(p.gamma - 2.2f) < 1e-5f;
}

} // namespace

// ---------------------------------------------------------------------------
// Aspect Mode & Viewport Calculation
// ---------------------------------------------------------------------------

ClassicAspectMode parse_classic_aspect_mode(std::string_view text) {
    const auto lower = ascii_lower_copy(text);
    if (lower == "4:3" || lower == "4_3" || lower == "standard") {
        return ClassicAspectMode::aspect_4_3;
    }
    if (lower == "16:9" || lower == "16_9" || lower == "wide") {
        return ClassicAspectMode::aspect_16_9;
    }
    throw std::invalid_argument("Aspect mode must be 4:3 or 16:9");
}

std::string_view classic_aspect_mode_name(ClassicAspectMode mode) noexcept {
    return (mode == ClassicAspectMode::aspect_16_9) ? "16:9" : "4:3";
}

ClassicPresentViewport compute_present_viewport(
    int window_w,
    int window_h,
    ClassicAspectMode aspect_mode,
    bool integer_scale_only,
    int source_w,
    int source_h) {
    if (window_w <= 0 || window_h <= 0) {
        throw std::invalid_argument("Window width and height must be positive");
    }
    if (source_w < 0 || source_h < 0 || (source_w == 0) != (source_h == 0)) {
        throw std::invalid_argument("Source width and height must both be zero or both positive");
    }

    const int logical_w = (source_w > 0) ? source_w : ((aspect_mode == ClassicAspectMode::aspect_16_9) ? 640 : 320);
    const int logical_h = (source_h > 0) ? source_h : ((aspect_mode == ClassicAspectMode::aspect_16_9) ? 360 : 240);
    const int target_num = (aspect_mode == ClassicAspectMode::aspect_16_9) ? 16 : 4;
    const int target_den = (aspect_mode == ClassicAspectMode::aspect_16_9) ? 9 : 3;

    ClassicPresentViewport vp{};
    vp.window_width = window_w;
    vp.window_height = window_h;
    vp.logical_width = logical_w;
    vp.logical_height = logical_h;
    vp.aspect_mode = aspect_mode;

    if (integer_scale_only) {
        const int scale = std::min(window_w / logical_w, window_h / logical_h);
        if (scale >= 1) {
            vp.content_width = logical_w * scale;
            vp.content_height = logical_h * scale;
            vp.content_x = (window_w - vp.content_width) / 2;
            vp.content_y = (window_h - vp.content_height) / 2;
            vp.integer_scale = scale;
            vp.integer_scaled = true;
            vp.pillarboxed = (vp.content_width < window_w);
            vp.letterboxed = (vp.content_height < window_h);
            return vp;
        }
    }

    const std::int64_t lhs = static_cast<std::int64_t>(window_w) * target_den;
    const std::int64_t rhs = static_cast<std::int64_t>(window_h) * target_num;
    if (lhs > rhs) {
        vp.content_height = window_h;
        vp.content_width = std::max(1, static_cast<int>((static_cast<std::int64_t>(window_h) * target_num) / target_den));
    } else if (lhs < rhs) {
        vp.content_width = window_w;
        vp.content_height = std::max(1, static_cast<int>((static_cast<std::int64_t>(window_w) * target_den) / target_num));
    } else {
        vp.content_width = window_w;
        vp.content_height = window_h;
    }

    vp.content_x = (window_w - vp.content_width) / 2;
    vp.content_y = (window_h - vp.content_height) / 2;
    vp.pillarboxed = (vp.content_width < window_w);
    vp.letterboxed = (vp.content_height < window_h);

    if ((vp.content_width % logical_w) == 0 && (vp.content_height % logical_h) == 0) {
        const int sx = vp.content_width / logical_w;
        const int sy = vp.content_height / logical_h;
        if (sx == sy && sx >= 1) {
            vp.integer_scale = sx;
            vp.integer_scaled = true;
        }
    }
    return vp;
}

// ---------------------------------------------------------------------------
// Shader Presets & Security Validation
// ---------------------------------------------------------------------------

std::optional<ClassicShaderPresetId> parse_classic_shader_preset_id(std::string_view name) noexcept {
    const auto lower = ascii_lower_copy(name);
    if (lower == "crisp_pixel") return ClassicShaderPresetId::crisp_pixel;
    if (lower == "crt_scanlines") return ClassicShaderPresetId::crt_scanlines;
    if (lower == "crt_aperture_grille") return ClassicShaderPresetId::crt_aperture_grille;
    if (lower == "ntsc_warm") return ClassicShaderPresetId::ntsc_warm;
    if (lower == "lcd_handheld") return ClassicShaderPresetId::lcd_handheld;
    if (lower == "custom_external") return ClassicShaderPresetId::custom_external;
    return std::nullopt;
}

std::string_view classic_shader_preset_id_name(ClassicShaderPresetId id) noexcept {
    switch (id) {
    case ClassicShaderPresetId::crisp_pixel: return "crisp_pixel";
    case ClassicShaderPresetId::crt_scanlines: return "crt_scanlines";
    case ClassicShaderPresetId::crt_aperture_grille: return "crt_aperture_grille";
    case ClassicShaderPresetId::ntsc_warm: return "ntsc_warm";
    case ClassicShaderPresetId::lcd_handheld: return "lcd_handheld";
    case ClassicShaderPresetId::custom_external: return "custom_external";
    }
    return "crisp_pixel";
}

ClassicShaderPreset builtin_classic_shader_preset(ClassicShaderPresetId id) {
    ClassicShaderPreset p{};
    p.id = id;
    p.name = std::string(classic_shader_preset_id_name(id));
    switch (id) {
    case ClassicShaderPresetId::crisp_pixel:
        break;
    case ClassicShaderPresetId::crt_scanlines:
        p.scanline_strength = 0.38f;
        p.mask_strength = 0.10f;
        p.curvature = 0.06f;
        p.bloom_strength = 0.12f;
        p.gamma = 2.35f;
        p.saturation = 1.08f;
        p.warmth = 0.05f;
        p.vignette_strength = 0.15f;
        break;
    case ClassicShaderPresetId::crt_aperture_grille:
        p.scanline_strength = 0.30f;
        p.mask_strength = 0.36f;
        p.curvature = 0.04f;
        p.bloom_strength = 0.18f;
        p.gamma = 2.35f;
        p.saturation = 1.12f;
        p.warmth = 0.04f;
        p.vignette_strength = 0.12f;
        break;
    case ClassicShaderPresetId::ntsc_warm:
        p.scanline_strength = 0.25f;
        p.mask_strength = 0.15f;
        p.curvature = 0.05f;
        p.bloom_strength = 0.15f;
        p.gamma = 2.40f;
        p.saturation = 1.15f;
        p.warmth = 0.28f;
        p.vignette_strength = 0.18f;
        break;
    case ClassicShaderPresetId::lcd_handheld:
        p.scanline_strength = 0.18f;
        p.mask_strength = 0.26f;
        p.curvature = 0.0f;
        p.bloom_strength = 0.0f;
        p.gamma = 2.10f;
        p.saturation = 0.90f;
        p.warmth = 0.08f;
        p.vignette_strength = 0.05f;
        break;
    case ClassicShaderPresetId::custom_external:
        break;
    }
    return p;
}

std::vector<ClassicShaderPreset> list_builtin_classic_shader_presets() {
    return {
        builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel),
        builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines),
        builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille),
        builtin_classic_shader_preset(ClassicShaderPresetId::ntsc_warm),
        builtin_classic_shader_preset(ClassicShaderPresetId::lcd_handheld)
    };
}

void validate_external_shader_path(std::string_view relative_path) {
    if (relative_path.empty()) {
        throw std::invalid_argument("External shader path cannot be empty");
    }
    if (relative_path.size() > 260u) {
        throw std::invalid_argument("External shader path exceeds maximum length");
    }
    for (const char ch : relative_path) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u < 0x20u || u == 0x7Fu) {
            throw std::invalid_argument("Control character in external shader path");
        }
        if (ch == ':' || ch == '%' || ch == '?' || ch == '*' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            throw std::invalid_argument("Forbidden character in external shader path");
        }
    }
    if (relative_path.front() == '/' || relative_path.front() == '\\') {
        throw std::invalid_argument("Absolute shader path is not allowed");
    }
    if (!ends_with_ci(relative_path, ".glsl") && !ends_with_ci(relative_path, ".hlsl")) {
        throw std::invalid_argument("External shader path must end with .glsl or .hlsl");
    }

    // Split on '/' and '\' and inspect every path segment.
    std::size_t start = 0;
    std::string_view last_segment;
    while (start <= relative_path.size()) {
        std::size_t sep = relative_path.find_first_of("/\\", start);
        if (sep == std::string_view::npos) {
            sep = relative_path.size();
        }
        const std::string_view seg = relative_path.substr(start, sep - start);
        if (seg.empty() || seg == "." || seg == "..") {
            throw std::invalid_argument("Invalid or traversing segment in external shader path");
        }
        last_segment = seg;
        if (sep == relative_path.size()) break;
        start = sep + 1u;
    }

    // Reject dot-only stems such as ".glsl" or "shaders/.hlsl".
    const std::size_t ext_len = 5u; // ".glsl" or ".hlsl"
    if (last_segment.size() <= ext_len || last_segment.front() == '.') {
        throw std::invalid_argument("External shader filename must have a valid stem");
    }
}

void validate_classic_shader_preset(const ClassicShaderPreset& preset) {
    if (preset.name.empty() || !is_valid_utf8_no_ctrl(preset.name)) {
        throw std::invalid_argument("Shader preset name must be non-empty valid UTF-8");
    }
    auto check_range = [](float v, float lo, float hi, const char* label) {
        if (!std::isfinite(v) || v < lo || v > hi) {
            throw std::invalid_argument(std::string("Shader parameter out of range: ") + label);
        }
    };
    check_range(preset.scanline_strength, 0.0f, 1.0f, "scanline_strength");
    check_range(preset.mask_strength, 0.0f, 1.0f, "mask_strength");
    check_range(preset.curvature, 0.0f, 0.5f, "curvature");
    check_range(preset.bloom_strength, 0.0f, 1.0f, "bloom_strength");
    check_range(preset.gamma, 1.0f, 3.2f, "gamma");
    check_range(preset.saturation, 0.0f, 2.0f, "saturation");
    check_range(preset.warmth, -1.0f, 1.0f, "warmth");
    check_range(preset.vignette_strength, 0.0f, 1.0f, "vignette_strength");

    if (preset.id == ClassicShaderPresetId::custom_external) {
        validate_external_shader_path(preset.external_shader_path);
    } else if (!preset.external_shader_path.empty()) {
        throw std::invalid_argument("Built-in shader presets must not specify external_shader_path");
    }
}

void validate_classic_shader_manifest(const ClassicShaderManifest& manifest) {
    if (manifest.format_version == 0u) {
        throw std::invalid_argument("Shader manifest format_version must be >= 1");
    }
    if (manifest.presets.empty()) {
        throw std::invalid_argument("Shader manifest must contain at least one preset");
    }
    std::unordered_set<std::string_view> names;
    bool found_active = false;
    for (const auto& preset : manifest.presets) {
        validate_classic_shader_preset(preset);
        if (!names.insert(preset.name).second) {
            throw std::invalid_argument("Duplicate preset name in manifest: " + preset.name);
        }
        if (preset.name == manifest.active_preset) {
            found_active = true;
        }
    }
    if (!found_active) {
        throw std::invalid_argument("Manifest active_preset not found in presets list: " + manifest.active_preset);
    }
}

ClassicShaderPreset parse_classic_shader_preset_json(std::string_view json_utf8) {
    ShaderJsonParser parser(json_utf8);
    const auto root = parser.parse_root();
    return parse_preset_object(root);
}

std::string serialize_classic_shader_preset_json(const ClassicShaderPreset& preset) {
    validate_classic_shader_preset(preset);
    std::string out;
    append_preset_json(preset, out);
    return out;
}

ClassicShaderManifest parse_classic_shader_manifest_json(std::string_view json_utf8) {
    ShaderJsonParser parser(json_utf8);
    const auto root = parser.parse_root();
    if (root.kind != ShaderJsonValue::Kind::object_val) {
        throw std::invalid_argument("Shader manifest JSON root must be an object");
    }
    ClassicShaderManifest m;
    if (const auto* fv = root.find("format_version")) {
        if (fv->kind != ShaderJsonValue::Kind::number_val || !fv->is_integer || fv->number_data < 1.0) {
            throw std::invalid_argument("Invalid format_version in shader manifest");
        }
        m.format_version = static_cast<std::uint32_t>(fv->number_data);
    }
    m.active_preset = opt_string(root, "active_preset", "");
    m.aspect_mode = parse_classic_aspect_mode(opt_string(root, "aspect_mode", "4:3"));
    m.integer_scale_only = opt_bool(root, "integer_scale_only", false);

    const auto* arr = root.find("presets");
    if (!arr || arr->kind != ShaderJsonValue::Kind::array_val) {
        throw std::invalid_argument("Missing 'presets' array in shader manifest");
    }
    for (const auto& entry : arr->array_data) {
        m.presets.push_back(parse_preset_object(entry));
    }
    if (m.active_preset.empty() && !m.presets.empty()) {
        m.active_preset = m.presets.front().name;
    }
    validate_classic_shader_manifest(m);
    return m;
}

std::string serialize_classic_shader_manifest_json(const ClassicShaderManifest& manifest) {
    validate_classic_shader_manifest(manifest);
    std::string out;
    out += "{\"format_version\":";
    out += std::to_string(manifest.format_version);
    out += ",\"active_preset\":";
    append_json_str(manifest.active_preset, out);
    out += ",\"aspect_mode\":";
    append_json_str(classic_aspect_mode_name(manifest.aspect_mode), out);
    out += ",\"integer_scale_only\":";
    out += (manifest.integer_scale_only ? "true" : "false");
    out += ",\"presets\":[";
    for (std::size_t i = 0; i < manifest.presets.size(); ++i) {
        if (i > 0u) out.push_back(',');
        append_preset_json(manifest.presets[i], out);
    }
    out += "]}";
    return out;
}

// ---------------------------------------------------------------------------
// GLSL 330 & HLSL SM4.0 Shader Source Emitters
// ---------------------------------------------------------------------------

std::string emit_glsl_330_vertex_shader() {
    return
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "layout(location = 1) in vec2 aTexCoord;\n"
        "out vec2 vTexCoord;\n"
        "void main() {\n"
        "    vTexCoord = aTexCoord;\n"
        "    gl_Position = vec4(aPosition, 0.0, 1.0);\n"
        "}\n";
}

std::string emit_glsl_330_fragment_shader(const ClassicShaderPreset& preset) {
    validate_classic_shader_preset(preset);
    std::string s;
    s += "#version 330 core\n";
    s += "// Captain Majid Preset: " + preset.name + " (" + std::string(classic_shader_preset_id_name(preset.id)) + ")\n";
    s += "in vec2 vTexCoord;\n";
    s += "out vec4 FragColor;\n";
    s += "uniform sampler2D uTexture;\n";
    s += "uniform vec2 uSourceSize;\n";
    s += "uniform vec2 uOutputSize;\n";
    s += "uniform float uScanlineStrength = " + format_float(preset.scanline_strength) + ";\n";
    s += "uniform float uMaskStrength = " + format_float(preset.mask_strength) + ";\n";
    s += "uniform float uCurvature = " + format_float(preset.curvature) + ";\n";
    s += "uniform float uBloomStrength = " + format_float(preset.bloom_strength) + ";\n";
    s += "uniform float uGamma = " + format_float(preset.gamma) + ";\n";
    s += "uniform float uSaturation = " + format_float(preset.saturation) + ";\n";
    s += "uniform float uWarmth = " + format_float(preset.warmth) + ";\n";
    s += "uniform float uVignetteStrength = " + format_float(preset.vignette_strength) + ";\n\n";
    s += "void main() {\n";
    s += "    vec2 uv = vTexCoord;\n";
    s += "    if (uCurvature > 0.0) {\n";
    s += "        vec2 c = uv - vec2(0.5);\n";
    s += "        uv = vec2(0.5) + c * (1.0 + uCurvature * dot(c, c));\n";
    s += "    }\n";
    s += "    if (uv.x < 0.0 || uv.x >= 1.0 || uv.y < 0.0 || uv.y >= 1.0) {\n";
    s += "        FragColor = vec4(0.0, 0.0, 0.0, 1.0);\n";
    s += "        return;\n";
    s += "    }\n";
    s += "    vec2 srcCoord = uv * uSourceSize;\n";
    s += "    vec2 crispUv = (floor(srcCoord) + vec2(0.5)) / max(uSourceSize, vec2(1.0));\n";
    s += "    vec4 base = texture(uTexture, crispUv);\n";
    s += "    vec3 col = base.rgb;\n";
    s += "    if (uBloomStrength > 0.0) {\n";
    s += "        vec2 texel = 1.0 / max(uSourceSize, vec2(1.0));\n";
    s += "        vec3 halo = 0.25 * (\n";
    s += "            texture(uTexture, clamp(crispUv + vec2(texel.x, 0.0), 0.0, 1.0)).rgb +\n";
    s += "            texture(uTexture, clamp(crispUv - vec2(texel.x, 0.0), 0.0, 1.0)).rgb +\n";
    s += "            texture(uTexture, clamp(crispUv + vec2(0.0, texel.y), 0.0, 1.0)).rgb +\n";
    s += "            texture(uTexture, clamp(crispUv - vec2(0.0, texel.y), 0.0, 1.0)).rgb);\n";
    s += "        col += halo * (uBloomStrength * 0.35);\n";
    s += "    }\n";
    s += "    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n";
    s += "    col = mix(vec3(luma), col, uSaturation);\n";
    s += "    col *= vec3(1.0 + 0.14 * uWarmth, 1.0 + 0.02 * uWarmth, 1.0 - 0.14 * uWarmth);\n";
    s += "    if (uScanlineStrength > 0.0) {\n";
    s += "        float beam = 0.5 + 0.5 * sin(6.2831853 * fract(srcCoord.y));\n";
    s += "        col *= (1.0 - uScanlineStrength * (1.0 - beam));\n";
    s += "    }\n";
    s += "    if (uMaskStrength > 0.0) {\n";
    s += "        int sub = int(mod(gl_FragCoord.x, 3.0));\n";
    s += "        vec3 mask = (sub == 0) ? vec3(1.0 + 0.30 * uMaskStrength, 1.0 - 0.50 * uMaskStrength, 1.0 - 0.50 * uMaskStrength)\n";
    s += "                  : ((sub == 1) ? vec3(1.0 - 0.50 * uMaskStrength, 1.0 + 0.30 * uMaskStrength, 1.0 - 0.50 * uMaskStrength)\n";
    s += "                                : vec3(1.0 - 0.50 * uMaskStrength, 1.0 - 0.50 * uMaskStrength, 1.0 + 0.30 * uMaskStrength));\n";
    s += "        col *= mask;\n";
    s += "    }\n";
    s += "    if (uVignetteStrength > 0.0) {\n";
    s += "        vec2 d = uv - vec2(0.5);\n";
    s += "        col *= clamp(1.0 - uVignetteStrength * 0.9 * dot(d, d), 0.0, 1.0);\n";
    s += "    }\n";
    s += "    col = pow(clamp(col, 0.0, 1.0), vec3(uGamma / 2.2));\n";
    s += "    FragColor = vec4(col, base.a);\n";
    s += "}\n";
    return s;
}

std::string emit_hlsl_sm4_vertex_shader() {
    return
        "struct VSInput {\n"
        "    float2 position : POSITION;\n"
        "    float2 texcoord : TEXCOORD0;\n"
        "};\n"
        "struct VSOutput {\n"
        "    float4 position : SV_Position;\n"
        "    float2 texcoord : TEXCOORD0;\n"
        "};\n"
        "VSOutput main(VSInput input) {\n"
        "    VSOutput output;\n"
        "    output.position = float4(input.position, 0.0, 1.0);\n"
        "    output.texcoord = input.texcoord;\n"
        "    return output;\n"
        "}\n";
}

std::string emit_hlsl_sm4_pixel_shader(const ClassicShaderPreset& preset) {
    validate_classic_shader_preset(preset);
    std::string s;
    s += "// Captain Majid Preset: " + preset.name + " (" + std::string(classic_shader_preset_id_name(preset.id)) + ")\n";
    s += "Texture2D uTexture : register(t0);\n";
    s += "SamplerState uSampler : register(s0);\n";
    s += "cbuffer ShaderParams : register(b0) {\n";
    s += "    float2 uSourceSize;\n";
    s += "    float2 uOutputSize;\n";
    s += "    float uScanlineStrength; // default: " + format_float(preset.scanline_strength) + "\n";
    s += "    float uMaskStrength;     // default: " + format_float(preset.mask_strength) + "\n";
    s += "    float uCurvature;        // default: " + format_float(preset.curvature) + "\n";
    s += "    float uBloomStrength;    // default: " + format_float(preset.bloom_strength) + "\n";
    s += "    float uGamma;            // default: " + format_float(preset.gamma) + "\n";
    s += "    float uSaturation;       // default: " + format_float(preset.saturation) + "\n";
    s += "    float uWarmth;           // default: " + format_float(preset.warmth) + "\n";
    s += "    float uVignetteStrength; // default: " + format_float(preset.vignette_strength) + "\n";
    s += "};\n";
    s += "struct PSInput {\n";
    s += "    float4 position : SV_Position;\n";
    s += "    float2 texcoord : TEXCOORD0;\n";
    s += "};\n";
    s += "float4 main(PSInput input) : SV_Target {\n";
    s += "    float2 uv = input.texcoord;\n";
    s += "    if (uCurvature > 0.0) {\n";
    s += "        float2 c = uv - 0.5;\n";
    s += "        uv = 0.5 + c * (1.0 + uCurvature * dot(c, c));\n";
    s += "    }\n";
    s += "    if (uv.x < 0.0 || uv.x >= 1.0 || uv.y < 0.0 || uv.y >= 1.0) {\n";
    s += "        return float4(0.0, 0.0, 0.0, 1.0);\n";
    s += "    }\n";
    s += "    float2 srcCoord = uv * uSourceSize;\n";
    s += "    float2 crispUv = (floor(srcCoord) + 0.5) / max(uSourceSize, float2(1.0, 1.0));\n";
    s += "    float4 base = uTexture.Sample(uSampler, crispUv);\n";
    s += "    float3 col = base.rgb;\n";
    s += "    if (uBloomStrength > 0.0) {\n";
    s += "        float2 texel = 1.0 / max(uSourceSize, float2(1.0, 1.0));\n";
    s += "        float3 halo = 0.25 * (\n";
    s += "            uTexture.Sample(uSampler, saturate(crispUv + float2(texel.x, 0.0))).rgb +\n";
    s += "            uTexture.Sample(uSampler, saturate(crispUv - float2(texel.x, 0.0))).rgb +\n";
    s += "            uTexture.Sample(uSampler, saturate(crispUv + float2(0.0, texel.y))).rgb +\n";
    s += "            uTexture.Sample(uSampler, saturate(crispUv - float2(0.0, texel.y))).rgb);\n";
    s += "        col += halo * (uBloomStrength * 0.35);\n";
    s += "    }\n";
    s += "    float luma = dot(col, float3(0.2126, 0.7152, 0.0722));\n";
    s += "    col = lerp(float3(luma, luma, luma), col, uSaturation);\n";
    s += "    col *= float3(1.0 + 0.14 * uWarmth, 1.0 + 0.02 * uWarmth, 1.0 - 0.14 * uWarmth);\n";
    s += "    if (uScanlineStrength > 0.0) {\n";
    s += "        float beam = 0.5 + 0.5 * sin(6.2831853 * frac(srcCoord.y));\n";
    s += "        col *= (1.0 - uScanlineStrength * (1.0 - beam));\n";
    s += "    }\n";
    s += "    if (uMaskStrength > 0.0) {\n";
    s += "        int sub = ((int)floor(input.position.x)) % 3;\n";
    s += "        float3 mask = (sub == 0) ? float3(1.0 + 0.30 * uMaskStrength, 1.0 - 0.50 * uMaskStrength, 1.0 - 0.50 * uMaskStrength)\n";
    s += "                   : ((sub == 1) ? float3(1.0 - 0.50 * uMaskStrength, 1.0 + 0.30 * uMaskStrength, 1.0 - 0.50 * uMaskStrength)\n";
    s += "                                 : float3(1.0 - 0.50 * uMaskStrength, 1.0 - 0.50 * uMaskStrength, 1.0 + 0.30 * uMaskStrength));\n";
    s += "        col *= mask;\n";
    s += "    }\n";
    s += "    if (uVignetteStrength > 0.0) {\n";
    s += "        float2 d = uv - 0.5;\n";
    s += "        col *= saturate(1.0 - uVignetteStrength * 0.9 * dot(d, d));\n";
    s += "    }\n";
    s += "    col = pow(saturate(col), uGamma / 2.2);\n";
    s += "    return float4(col, base.a);\n";
    s += "}\n";
    return s;
}

// ---------------------------------------------------------------------------
// Software Post-Processing Fallback (CPU / GDI / SDL / Headless Verification)
// ---------------------------------------------------------------------------

std::vector<std::uint8_t> apply_software_postprocess_rgba(
    const std::vector<std::uint8_t>& src_rgba,
    int src_w,
    int src_h,
    int dst_w,
    int dst_h,
    const ClassicShaderPreset& preset) {
    if (src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) {
        throw std::invalid_argument("Source and destination dimensions must be positive");
    }
    if (src_w > 8192 || src_h > 8192 || dst_w > 16384 || dst_h > 16384) {
        throw std::invalid_argument("Image dimensions exceed maximum supported software postprocess size");
    }
    const std::size_t expected_src =
        static_cast<std::size_t>(src_w) * static_cast<std::size_t>(src_h) * 4u;
    if (src_rgba.size() != expected_src) {
        throw std::invalid_argument("Source RGBA buffer size does not match src_w * src_h * 4");
    }
    validate_classic_shader_preset(preset);

    const std::size_t dst_bytes =
        static_cast<std::size_t>(dst_w) * static_cast<std::size_t>(dst_h) * 4u;
    std::vector<std::uint8_t> out(dst_bytes, 0u);

    auto load_px = [&](int sx, int sy, float& r, float& g, float& b, std::uint8_t& a) {
        sx = std::max(0, std::min(src_w - 1, sx));
        sy = std::max(0, std::min(src_h - 1, sy));
        const std::size_t idx = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(src_w) +
                                 static_cast<std::size_t>(sx)) * 4u;
        r = static_cast<float>(src_rgba[idx]) / 255.0f;
        g = static_cast<float>(src_rgba[idx + 1u]) / 255.0f;
        b = static_cast<float>(src_rgba[idx + 2u]) / 255.0f;
        a = src_rgba[idx + 3u];
    };

    if (is_identity_preset(preset)) {
        for (int y = 0; y < dst_h; ++y) {
            const int sy = std::min(src_h - 1, (y * src_h) / dst_h);
            for (int x = 0; x < dst_w; ++x) {
                const int sx = std::min(src_w - 1, (x * src_w) / dst_w);
                const std::size_t sidx = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(src_w) +
                                          static_cast<std::size_t>(sx)) * 4u;
                const std::size_t didx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(dst_w) +
                                          static_cast<std::size_t>(x)) * 4u;
                out[didx] = src_rgba[sidx];
                out[didx + 1u] = src_rgba[sidx + 1u];
                out[didx + 2u] = src_rgba[sidx + 2u];
                out[didx + 3u] = src_rgba[sidx + 3u];
            }
        }
        return out;
    }

    const bool do_gamma = std::fabs(preset.gamma - 2.2f) > 1e-5f;
    const float gamma_exp = preset.gamma / 2.2f;
    const float inv_dst_w = 1.0f / static_cast<float>(dst_w);
    const float inv_dst_h = 1.0f / static_cast<float>(dst_h);

    for (int y = 0; y < dst_h; ++y) {
        const float base_v = (static_cast<float>(y) + 0.5f) * inv_dst_h;
        for (int x = 0; x < dst_w; ++x) {
            float u = (static_cast<float>(x) + 0.5f) * inv_dst_w;
            float v = base_v;
            const std::size_t didx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(dst_w) +
                                      static_cast<std::size_t>(x)) * 4u;

            if (preset.curvature > 0.0f) {
                const float cu = u - 0.5f;
                const float cv = v - 0.5f;
                const float factor = 1.0f + preset.curvature * (cu * cu + cv * cv);
                u = 0.5f + cu * factor;
                v = 0.5f + cv * factor;
            }
            if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) {
                out[didx] = 0u;
                out[didx + 1u] = 0u;
                out[didx + 2u] = 0u;
                out[didx + 3u] = 255u;
                continue;
            }

            const float fx = u * static_cast<float>(src_w);
            const float fy = v * static_cast<float>(src_h);
            const int sx = std::max(0, std::min(src_w - 1, static_cast<int>(std::floor(fx))));
            const int sy = std::max(0, std::min(src_h - 1, static_cast<int>(std::floor(fy))));

            float r = 0.0f, g = 0.0f, b = 0.0f;
            std::uint8_t a = 255u;
            load_px(sx, sy, r, g, b, a);

            if (preset.bloom_strength > 0.0f) {
                float nr[4]{}, ng[4]{}, nb[4]{};
                std::uint8_t na = 255u;
                load_px(sx + 1, sy, nr[0], ng[0], nb[0], na);
                load_px(sx - 1, sy, nr[1], ng[1], nb[1], na);
                load_px(sx, sy + 1, nr[2], ng[2], nb[2], na);
                load_px(sx, sy - 1, nr[3], ng[3], nb[3], na);
                const float scale = preset.bloom_strength * 0.35f * 0.25f;
                r += (nr[0] + nr[1] + nr[2] + nr[3]) * scale;
                g += (ng[0] + ng[1] + ng[2] + ng[3]) * scale;
                b += (nb[0] + nb[1] + nb[2] + nb[3]) * scale;
            }

            if (std::fabs(preset.saturation - 1.0f) > 1e-5f) {
                const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                r = luma + (r - luma) * preset.saturation;
                g = luma + (g - luma) * preset.saturation;
                b = luma + (b - luma) * preset.saturation;
            }

            if (std::fabs(preset.warmth) > 1e-5f) {
                r *= (1.0f + 0.14f * preset.warmth);
                g *= (1.0f + 0.02f * preset.warmth);
                b *= (1.0f - 0.14f * preset.warmth);
            }

            if (preset.scanline_strength > 0.0f) {
                const float frac_y = fy - std::floor(fy);
                const float beam = 0.5f + 0.5f * std::sin(6.28318530718f * frac_y);
                const float scan = 1.0f - preset.scanline_strength * (1.0f - beam);
                r *= scan;
                g *= scan;
                b *= scan;
            }

            if (preset.mask_strength > 0.0f) {
                const float m = preset.mask_strength;
                const float boost = 1.0f + 0.30f * m;
                const float cut = 1.0f - 0.50f * m;
                const int sub = x % 3;
                if (sub == 0) {
                    r *= boost; g *= cut; b *= cut;
                } else if (sub == 1) {
                    r *= cut; g *= boost; b *= cut;
                } else {
                    r *= cut; g *= cut; b *= boost;
                }
            }

            if (preset.vignette_strength > 0.0f) {
                const float du = u - 0.5f;
                const float dv = v - 0.5f;
                const float vig = clamp01(1.0f - preset.vignette_strength * 0.9f * (du * du + dv * dv));
                r *= vig;
                g *= vig;
                b *= vig;
            }

            if (do_gamma) {
                r = std::pow(clamp01(r), gamma_exp);
                g = std::pow(clamp01(g), gamma_exp);
                b = std::pow(clamp01(b), gamma_exp);
            }

            out[didx] = to_byte(r);
            out[didx + 1u] = to_byte(g);
            out[didx + 2u] = to_byte(b);
            out[didx + 3u] = a;
        }
    }
    return out;
}

std::vector<std::uint8_t> render_software_present_frame_rgba(
    const std::vector<std::uint8_t>& src_rgba,
    int src_w,
    int src_h,
    int window_w,
    int window_h,
    ClassicAspectMode aspect_mode,
    bool integer_scale_only,
    const ClassicShaderPreset& preset) {
    const auto vp = compute_present_viewport(
        window_w, window_h, aspect_mode, integer_scale_only, src_w, src_h);
    const auto content = apply_software_postprocess_rgba(
        src_rgba, src_w, src_h, vp.content_width, vp.content_height, preset);

    const std::size_t frame_bytes =
        static_cast<std::size_t>(window_w) * static_cast<std::size_t>(window_h) * 4u;
    std::vector<std::uint8_t> frame(frame_bytes, 0u);
    for (std::size_t i = 3u; i < frame.size(); i += 4u) {
        frame[i] = 255u;
    }

    for (int y = 0; y < vp.content_height; ++y) {
        const int dst_y = vp.content_y + y;
        if (dst_y < 0 || dst_y >= window_h) continue;
        const std::size_t src_row = static_cast<std::size_t>(y) * static_cast<std::size_t>(vp.content_width) * 4u;
        const std::size_t dst_row = (static_cast<std::size_t>(dst_y) * static_cast<std::size_t>(window_w) +
                                     static_cast<std::size_t>(vp.content_x)) * 4u;
        const std::size_t row_bytes = static_cast<std::size_t>(vp.content_width) * 4u;
        std::copy_n(content.begin() + static_cast<std::ptrdiff_t>(src_row),
                    row_bytes,
                    frame.begin() + static_cast<std::ptrdiff_t>(dst_row));
    }
    return frame;
}

} // namespace captain
