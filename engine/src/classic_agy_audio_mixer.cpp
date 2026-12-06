#include "captain/classic_agy_audio_mixer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace captain {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kNtscCpuHz = 1789773.0;
constexpr std::uint64_t kMaxWavBytes = 128ull * 1024ull * 1024ull;
constexpr std::uint64_t kMaxManifestBytes = 4ull * 1024ull * 1024ull;
constexpr std::size_t kMaxJsonDepth = 64u;

constexpr std::array<ClassicAudioCue, kClassicAudioCueCount> kAllCues = {
    ClassicAudioCue::title_theme,
    ClassicAudioCue::pre_match_briefing,
    ClassicAudioCue::home_possession_bgm,
    ClassicAudioCue::away_possession_bgm,
    ClassicAudioCue::penalty_area_tension_bgm,
    ClassicAudioCue::special_duel_bgm,
    ClassicAudioCue::halftime_tactics_bgm,
    ClassicAudioCue::victory_result_bgm,
    ClassicAudioCue::defeat_result_bgm,
    ClassicAudioCue::penalty_shootout_bgm,
    ClassicAudioCue::menu_cursor,
    ClassicAudioCue::menu_confirm,
    ClassicAudioCue::menu_cancel,
    ClassicAudioCue::referee_whistle_short,
    ClassicAudioCue::referee_whistle_long,
    ClassicAudioCue::ball_kick_pass,
    ClassicAudioCue::ball_kick_shot,
    ClassicAudioCue::special_shot_charge,
    ClassicAudioCue::special_shot_roar,
    ClassicAudioCue::tackle_impact,
    ClassicAudioCue::player_blow_away,
    ClassicAudioCue::keeper_catch,
    ClassicAudioCue::keeper_punch,
    ClassicAudioCue::goal_post_clang,
    ClassicAudioCue::crowd_goal_cheer,
    ClassicAudioCue::text_typewriter_blip,
};

constexpr std::array<std::string_view, kClassicAudioCueCount> kCueIds = {
    "title_theme",
    "pre_match_briefing",
    "home_possession_bgm",
    "away_possession_bgm",
    "penalty_area_tension_bgm",
    "special_duel_bgm",
    "halftime_tactics_bgm",
    "victory_result_bgm",
    "defeat_result_bgm",
    "penalty_shootout_bgm",
    "menu_cursor",
    "menu_confirm",
    "menu_cancel",
    "referee_whistle_short",
    "referee_whistle_long",
    "ball_kick_pass",
    "ball_kick_shot",
    "special_shot_charge",
    "special_shot_roar",
    "tackle_impact",
    "player_blow_away",
    "keeper_catch",
    "keeper_punch",
    "goal_post_clang",
    "crowd_goal_cheer",
    "text_typewriter_blip",
};

std::size_t cue_index(ClassicAudioCue cue) {
    const auto idx = static_cast<std::size_t>(cue);
    if (idx >= kClassicAudioCueCount) {
        throw std::invalid_argument("Invalid ClassicAudioCue value");
    }
    return idx;
}

void validate_sample_rate(std::uint32_t sample_rate) {
    if (sample_rate != 44100u && sample_rate != 48000u) {
        throw std::invalid_argument("ClassicAudioMixer sample_rate must be 44100 or 48000 Hz");
    }
}

float validate_unit_volume(float volume, const char* label) {
    if (!std::isfinite(volume) || volume < 0.0f || volume > 1.0f) {
        throw std::invalid_argument(std::string(label) + " must be finite and in [0.0, 1.0]");
    }
    return volume;
}

float db_to_linear(float gain_db) {
    if (!std::isfinite(gain_db) || gain_db < -60.0f || gain_db > 24.0f) {
        throw std::invalid_argument("Audio pack gain_db must be finite and in [-60.0, +24.0] dB");
    }
    return std::pow(10.0f, gain_db / 20.0f);
}

std::vector<std::uint8_t> read_binary_file_bounded(
    const std::filesystem::path& file_path,
    std::uint64_t max_bytes,
    const char* description) {
    std::error_code ec;
    if (!std::filesystem::exists(file_path, ec) || ec) {
        throw std::invalid_argument(std::string(description) + " does not exist");
    }
    if (!std::filesystem::is_regular_file(file_path, ec) || ec) {
        throw std::invalid_argument(std::string(description) + " is not a regular file");
    }
    const auto file_size = std::filesystem::file_size(file_path, ec);
    if (ec || file_size == 0u || file_size > max_bytes) {
        throw std::invalid_argument(std::string(description) + " size is empty or exceeds limit");
    }
    std::ifstream input(file_path, std::ios::binary);
    if (!input) {
        throw std::invalid_argument(std::string("Unable to open ") + description);
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(file_size));
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!input || input.gcount() != static_cast<std::streamsize>(bytes.size())) {
        throw std::invalid_argument(std::string("Failed while reading ") + description);
    }
    return bytes;
}

std::uint16_t read_le16(const std::vector<std::uint8_t>& bytes, std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(bytes[offset]) |
        (static_cast<std::uint16_t>(bytes[offset + 1u]) << 8u));
}

std::uint32_t read_le32(const std::vector<std::uint8_t>& bytes, std::size_t offset) noexcept {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1u]) << 8u) |
           (static_cast<std::uint32_t>(bytes[offset + 2u]) << 16u) |
           (static_cast<std::uint32_t>(bytes[offset + 3u]) << 24u);
}

bool tag_equals(const std::vector<std::uint8_t>& bytes, std::size_t offset, const char (&tag)[5]) noexcept {
    return bytes[offset] == static_cast<std::uint8_t>(tag[0]) &&
           bytes[offset + 1u] == static_cast<std::uint8_t>(tag[1]) &&
           bytes[offset + 2u] == static_cast<std::uint8_t>(tag[2]) &&
           bytes[offset + 3u] == static_cast<std::uint8_t>(tag[3]);
}

// ============================================================================
// Strict RFC-8259 JSON parser (no external dependency)
// ============================================================================

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue, std::less<>>;

struct JsonNumber {
    bool is_integer = false;
    std::int64_t int_value = 0;
    double double_value = 0.0;
};

struct JsonValue {
    using Storage = std::variant<std::nullptr_t, bool, JsonNumber, std::string, JsonArray, JsonObject>;
    Storage data{nullptr};
};

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : src_(input) {}

    JsonValue parse() {
        skip_ws();
        JsonValue root = parse_value(0u);
        skip_ws();
        if (pos_ != src_.size()) {
            throw std::invalid_argument("Trailing characters after JSON document");
        }
        return root;
    }

private:
    std::string_view src_;
    std::size_t pos_ = 0u;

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
        if (pos_ >= src_.size()) {
            throw std::invalid_argument("Unexpected end of JSON input");
        }
        return src_[pos_];
    }

    char take() {
        const char c = peek();
        ++pos_;
        return c;
    }

    void expect_literal(std::string_view lit) {
        if (src_.substr(pos_, lit.size()) != lit) {
            throw std::invalid_argument("Invalid JSON literal");
        }
        pos_ += lit.size();
    }

    static void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | ((cp >> 6u) & 0x1Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | ((cp >> 12u) & 0x0Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0x10FFFFu) {
            out.push_back(static_cast<char>(0xF0u | ((cp >> 18u) & 0x07u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            throw std::invalid_argument("Invalid Unicode code point in JSON string");
        }
    }

    std::uint16_t parse_hex4() {
        if (pos_ + 4u > src_.size()) {
            throw std::invalid_argument("Truncated \\uXXXX escape in JSON string");
        }
        std::uint16_t val = 0u;
        for (int i = 0; i < 4; ++i) {
            const char c = src_[pos_++];
            std::uint16_t nibble = 0u;
            if (c >= '0' && c <= '9') {
                nibble = static_cast<std::uint16_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                nibble = static_cast<std::uint16_t>(10 + (c - 'a'));
            } else if (c >= 'A' && c <= 'F') {
                nibble = static_cast<std::uint16_t>(10 + (c - 'A'));
            } else {
                throw std::invalid_argument("Invalid hex digit in JSON \\u escape");
            }
            val = static_cast<std::uint16_t>((val << 4u) | nibble);
        }
        return val;
    }

    std::string parse_string() {
        if (take() != '"') {
            throw std::invalid_argument("Expected JSON string");
        }
        std::string out;
        while (pos_ < src_.size()) {
            const char c = take();
            if (c == '"') {
                return out;
            }
            const auto uc = static_cast<unsigned char>(c);
            if (uc < 0x20u) {
                throw std::invalid_argument("Unescaped control character in JSON string");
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
                const std::uint16_t hi = parse_hex4();
                if (hi >= 0xD800u && hi <= 0xDBFFu) {
                    if (pos_ + 2u > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1u] != 'u') {
                        throw std::invalid_argument("Unpaired UTF-16 high surrogate in JSON string");
                    }
                    pos_ += 2u;
                    const std::uint16_t lo = parse_hex4();
                    if (lo < 0xDC00u || lo > 0xDFFFu) {
                        throw std::invalid_argument("Invalid UTF-16 low surrogate in JSON string");
                    }
                    const std::uint32_t cp =
                        0x10000u + (((static_cast<std::uint32_t>(hi) - 0xD800u) << 10u) |
                                    (static_cast<std::uint32_t>(lo) - 0xDC00u));
                    append_utf8(out, cp);
                } else if (hi >= 0xDC00u && hi <= 0xDFFFu) {
                    throw std::invalid_argument("Unexpected UTF-16 low surrogate in JSON string");
                } else {
                    append_utf8(out, hi);
                }
                break;
            }
            default:
                throw std::invalid_argument("Invalid escape sequence in JSON string");
            }
        }
        throw std::invalid_argument("Unterminated JSON string");
    }

    JsonNumber parse_number() {
        const std::size_t start = pos_;
        if (src_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= src_.size()) {
            throw std::invalid_argument("Malformed JSON number");
        }
        if (src_[pos_] == '0') {
            ++pos_;
            if (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                throw std::invalid_argument("Leading zero in JSON number");
            }
        } else if (src_[pos_] >= '1' && src_[pos_] <= '9') {
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                ++pos_;
            }
        } else {
            throw std::invalid_argument("Malformed JSON number");
        }

        bool is_float = false;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                throw std::invalid_argument("Malformed fractional part in JSON number");
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                ++pos_;
            }
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                throw std::invalid_argument("Malformed exponent in JSON number");
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                ++pos_;
            }
        }

        const std::string token(src_.substr(start, pos_ - start));
        JsonNumber result{};
        if (!is_float) {
            try {
                std::size_t parsed_len = 0u;
                const long long iv = std::stoll(token, &parsed_len, 10);
                if (parsed_len == token.size()) {
                    result.is_integer = true;
                    result.int_value = static_cast<std::int64_t>(iv);
                    result.double_value = static_cast<double>(iv);
                    return result;
                }
            } catch (const std::out_of_range&) {
                throw std::invalid_argument("Integer out of 64-bit range in JSON");
            }
        }
        try {
            std::size_t parsed_len = 0u;
            const double dv = std::stod(token, &parsed_len);
            if (parsed_len != token.size() || !std::isfinite(dv)) {
                throw std::invalid_argument("Non-finite or invalid number in JSON");
            }
            result.is_integer = false;
            result.double_value = dv;
            return result;
        } catch (const std::exception&) {
            throw std::invalid_argument("Invalid numeric value in JSON");
        }
    }

    JsonValue parse_value(std::size_t depth) {
        if (depth >= kMaxJsonDepth) {
            throw std::invalid_argument("JSON nesting exceeds maximum allowed depth");
        }
        skip_ws();
        const char c = peek();
        if (c == '{') {
            take();
            JsonObject obj;
            skip_ws();
            if (peek() == '}') {
                take();
                return JsonValue{std::move(obj)};
            }
            while (true) {
                skip_ws();
                std::string key = parse_string();
                skip_ws();
                if (take() != ':') {
                    throw std::invalid_argument("Expected ':' after JSON object key");
                }
                JsonValue val = parse_value(depth + 1u);
                if (!obj.emplace(std::move(key), std::move(val)).second) {
                    throw std::invalid_argument("Duplicate key in JSON object");
                }
                skip_ws();
                const char next = take();
                if (next == '}') {
                    break;
                }
                if (next != ',') {
                    throw std::invalid_argument("Expected ',' or '}' in JSON object");
                }
            }
            return JsonValue{std::move(obj)};
        }
        if (c == '[') {
            take();
            JsonArray arr;
            skip_ws();
            if (peek() == ']') {
                take();
                return JsonValue{std::move(arr)};
            }
            while (true) {
                arr.push_back(parse_value(depth + 1u));
                skip_ws();
                const char next = take();
                if (next == ']') {
                    break;
                }
                if (next != ',') {
                    throw std::invalid_argument("Expected ',' or ']' in JSON array");
                }
            }
            return JsonValue{std::move(arr)};
        }
        if (c == '"') {
            return JsonValue{parse_string()};
        }
        if (c == 't') {
            expect_literal("true");
            return JsonValue{true};
        }
        if (c == 'f') {
            expect_literal("false");
            return JsonValue{false};
        }
        if (c == 'n') {
            expect_literal("null");
            return JsonValue{nullptr};
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return JsonValue{parse_number()};
        }
        throw std::invalid_argument("Unexpected token in JSON");
    }
};

const JsonObject& as_object(const JsonValue& val, const char* context) {
    const auto* obj = std::get_if<JsonObject>(&val.data);
    if (!obj) {
        throw std::invalid_argument(std::string(context) + " must be a JSON object");
    }
    return *obj;
}

const std::string& as_string(const JsonValue& val, const char* context) {
    const auto* str = std::get_if<std::string>(&val.data);
    if (!str) {
        throw std::invalid_argument(std::string(context) + " must be a JSON string");
    }
    return *str;
}

std::size_t as_nonneg_size(const JsonValue& val, const char* context) {
    const auto* num = std::get_if<JsonNumber>(&val.data);
    if (!num || !num->is_integer || num->int_value < 0) {
        throw std::invalid_argument(std::string(context) + " must be a non-negative integer");
    }
    const auto uval = static_cast<std::uint64_t>(num->int_value);
    if (uval > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        throw std::invalid_argument(std::string(context) + " overflows platform size_t");
    }
    return static_cast<std::size_t>(uval);
}

float as_finite_float(const JsonValue& val, const char* context) {
    const auto* num = std::get_if<JsonNumber>(&val.data);
    if (!num || !std::isfinite(num->double_value)) {
        throw std::invalid_argument(std::string(context) + " must be a finite number");
    }
    return static_cast<float>(num->double_value);
}

// ============================================================================
// 5-Channel NES APU Chiptune Synthesizer
// ============================================================================

constexpr std::array<std::array<std::uint8_t, 8>, 4> kPulseDutyTables = {{
    {0u, 1u, 0u, 0u, 0u, 0u, 0u, 0u}, // 12.5%
    {0u, 1u, 1u, 0u, 0u, 0u, 0u, 0u}, // 25%
    {0u, 1u, 1u, 1u, 1u, 0u, 0u, 0u}, // 50%
    {1u, 0u, 0u, 1u, 1u, 1u, 1u, 1u}, // 75%
}};

constexpr std::array<std::uint8_t, 32> kTriangleWaveform = {
    15u, 14u, 13u, 12u, 11u, 10u, 9u, 8u, 7u, 6u, 5u, 4u, 3u, 2u, 1u, 0u,
    0u,  1u,  2u,  3u,  4u,  5u,  6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u,
};

constexpr std::array<std::uint16_t, 16> kNtscNoisePeriods = {
    4u, 8u, 16u, 32u, 64u, 96u, 128u, 160u,
    202u, 254u, 380u, 508u, 762u, 1016u, 2034u, 4068u,
};

double midi_to_hz(std::uint8_t midi_note) noexcept {
    return 440.0 * std::pow(2.0, (static_cast<double>(midi_note) - 69.0) / 12.0);
}

std::uint16_t hz_to_pulse_timer(double hz) noexcept {
    if (hz <= 0.0) {
        return 0u;
    }
    const long raw = std::lround(kNtscCpuHz / (16.0 * hz)) - 1L;
    return static_cast<std::uint16_t>(std::clamp<long>(raw, 8L, 2047L));
}

std::uint16_t hz_to_triangle_timer(double hz) noexcept {
    if (hz <= 0.0) {
        return 0u;
    }
    const long raw = std::lround(kNtscCpuHz / (32.0 * hz)) - 1L;
    return static_cast<std::uint16_t>(std::clamp<long>(raw, 2L, 2047L));
}

struct NesEnvelope {
    bool enabled = false;
    bool constant_volume = true;
    bool loop = false;
    std::uint8_t period_or_vol = 0u; // 0..15
    std::uint8_t divider = 0u;
    std::uint8_t decay = 0u;
    bool start_flag = false;

    void trigger(std::uint8_t vol_or_rate, bool use_constant, bool should_loop = false) noexcept {
        enabled = true;
        constant_volume = use_constant;
        loop = should_loop;
        period_or_vol = static_cast<std::uint8_t>(vol_or_rate & 15u);
        start_flag = true;
    }

    void silence() noexcept {
        enabled = false;
        constant_volume = true;
        period_or_vol = 0u;
        decay = 0u;
    }

    void clock_quarter_frame() noexcept {
        if (!enabled) {
            return;
        }
        if (start_flag) {
            start_flag = false;
            decay = 15u;
            divider = period_or_vol;
            return;
        }
        if (divider == 0u) {
            divider = period_or_vol;
            if (decay > 0u) {
                --decay;
            } else if (loop) {
                decay = 15u;
            }
        } else {
            --divider;
        }
    }

    std::uint8_t output_volume() const noexcept {
        if (!enabled) {
            return 0u;
        }
        return constant_volume ? period_or_vol : decay;
    }
};

struct PulseChannel {
    bool is_pulse1 = true;
    bool active = false;
    NesPulseDuty duty = NesPulseDuty::duty_50;
    std::uint16_t timer = 0u;
    double phase = 0.0;
    std::uint8_t max_scale_vol = 15u; // Allows mixing decayed envelope with channel balance
    NesEnvelope envelope{};

    bool sweep_enabled = false;
    bool sweep_negate = false;
    std::uint8_t sweep_period = 0u;
    std::uint8_t sweep_shift = 0u;
    std::uint8_t sweep_divider = 0u;
    bool sweep_reload = false;

    void reset(bool pulse1) noexcept {
        is_pulse1 = pulse1;
        active = false;
        duty = NesPulseDuty::duty_50;
        timer = 0u;
        phase = 0.0;
        max_scale_vol = 15u;
        envelope.silence();
        clear_sweep();
    }

    void clear_sweep() noexcept {
        sweep_enabled = false;
        sweep_negate = false;
        sweep_period = 0u;
        sweep_shift = 0u;
        sweep_divider = 0u;
        sweep_reload = false;
    }

    void set_sweep(bool enable, std::uint8_t period, bool negate, std::uint8_t shift) noexcept {
        sweep_enabled = enable;
        sweep_period = static_cast<std::uint8_t>(period & 7u);
        sweep_negate = negate;
        sweep_shift = static_cast<std::uint8_t>(shift & 7u);
        sweep_reload = true;
    }

    std::int32_t sweep_target_timer() const noexcept {
        const std::int32_t delta = static_cast<std::int32_t>(timer >> sweep_shift);
        std::int32_t target = static_cast<std::int32_t>(timer);
        if (sweep_negate) {
            target -= delta;
            if (is_pulse1 && delta > 0) {
                target -= 1;
            }
        } else {
            target += delta;
        }
        return target;
    }

    bool sweep_muted() const noexcept {
        if (timer < 8u) {
            return true;
        }
        if (sweep_enabled && !sweep_negate && sweep_target_timer() > 0x7FF) {
            return true;
        }
        return false;
    }

    void clock_quarter_frame() noexcept {
        envelope.clock_quarter_frame();
    }

    void clock_half_frame() noexcept {
        const std::int32_t target = sweep_target_timer();
        if (sweep_divider == 0u && sweep_enabled && sweep_shift > 0u && !sweep_muted() && target >= 8) {
            timer = static_cast<std::uint16_t>(target);
        }
        if (sweep_divider == 0u || sweep_reload) {
            sweep_divider = sweep_period;
            sweep_reload = false;
        } else {
            --sweep_divider;
        }
    }

    float step_sample(double substep_rate_hz) noexcept {
        if (!active || sweep_muted()) {
            return 0.0f;
        }
        const std::uint8_t env = envelope.output_volume();
        if (env == 0u) {
            return 0.0f;
        }
        const double freq = kNtscCpuHz / (16.0 * static_cast<double>(timer + 1u));
        phase += freq / substep_rate_hz;
        if (phase >= 1.0) {
            phase -= std::floor(phase);
        }
        const std::size_t duty_idx = static_cast<std::size_t>(duty) & 3u;
        const std::size_t step = static_cast<std::size_t>(phase * 8.0) & 7u;
        if (kPulseDutyTables[duty_idx][step] == 0u) {
            return 0.0f;
        }
        const float scaled = (static_cast<float>(env) * static_cast<float>(max_scale_vol)) / 15.0f;
        return scaled;
    }
};

struct TriangleChannel {
    bool gated = false;
    std::uint16_t timer = 0u;
    std::size_t step_index = 0u;
    double step_phase = 0.0;
    float declick_gain = 0.0f;

    void reset() noexcept {
        gated = false;
        timer = 0u;
        step_index = 0u;
        step_phase = 0.0;
        declick_gain = 0.0f;
    }

    float step_sample(double substep_rate_hz) noexcept {
        const float target_gain = (gated && timer >= 2u) ? 1.0f : 0.0f;
        const float slew = 0.008f; // ~0.7ms anti-click ramp at 4x oversample
        if (declick_gain < target_gain) {
            declick_gain = std::min(target_gain, declick_gain + slew);
        } else if (declick_gain > target_gain) {
            declick_gain = std::max(target_gain, declick_gain - slew);
        }
        if (declick_gain <= 0.0f || timer < 2u) {
            return 0.0f;
        }
        const double step_freq = kNtscCpuHz / static_cast<double>(timer + 1u);
        step_phase += step_freq / substep_rate_hz;
        while (step_phase >= 1.0) {
            step_phase -= 1.0;
            step_index = (step_index + 1u) & 31u;
        }
        const std::size_t safe_step = step_index & 31u;
        if (safe_step >= 32u) {
            return 0.0f;
        }
        return static_cast<float>(kTriangleWaveform[safe_step]) * declick_gain;
    }
};

struct NoiseChannel {
    bool active = false;
    bool short_mode = false;
    std::uint8_t period_index = 0u; // 0..15
    std::uint8_t max_scale_vol = 15u;
    std::uint16_t lfsr = 1u;
    double cycle_accum = 0.0;
    NesEnvelope envelope{};

    void reset() noexcept {
        active = false;
        short_mode = false;
        period_index = 0u;
        max_scale_vol = 15u;
        lfsr = 1u;
        cycle_accum = 0.0;
        envelope.silence();
    }

    void clock_quarter_frame() noexcept {
        envelope.clock_quarter_frame();
    }

    float step_sample(double substep_rate_hz) noexcept {
        if (!active) {
            return 0.0f;
        }
        const std::uint8_t env = envelope.output_volume();
        if (env == 0u) {
            return 0.0f;
        }
        const double period = static_cast<double>(kNtscNoisePeriods[period_index & 15u]);
        cycle_accum += kNtscCpuHz / substep_rate_hz;
        while (cycle_accum >= period) {
            cycle_accum -= period;
            const std::uint16_t tap = short_mode ? static_cast<std::uint16_t>((lfsr >> 6u) & 1u)
                                                 : static_cast<std::uint16_t>((lfsr >> 1u) & 1u);
            const std::uint16_t feedback = static_cast<std::uint16_t>((lfsr & 1u) ^ tap);
            lfsr = static_cast<std::uint16_t>((lfsr >> 1u) | (feedback << 14u));
            if (lfsr == 0u) {
                lfsr = 1u;
            }
        }
        if ((lfsr & 1u) != 0u) {
            return 0.0f;
        }
        return (static_cast<float>(env) * static_cast<float>(max_scale_vol)) / 15.0f;
    }
};

enum class DmcHitKind : std::uint8_t {
    none = 0,
    kick = 1,
    tom_hi = 2,
    tom_lo = 3,
    snare_punch = 4,
    impact = 5
};

struct DmcChannel {
    bool active = false;
    DmcHitKind kind = DmcHitKind::none;
    double elapsed_sec = 0.0;
    double duration_sec = 0.0;
    double phase = 0.0;
    float dac_level = 0.0f; // 0..127 quantized 7-bit delta counter

    void reset() noexcept {
        active = false;
        kind = DmcHitKind::none;
        elapsed_sec = 0.0;
        duration_sec = 0.0;
        phase = 0.0;
        dac_level = 0.0f;
    }

    void trigger(DmcHitKind hit) noexcept {
        if (hit == DmcHitKind::none) {
            return;
        }
        active = true;
        kind = hit;
        elapsed_sec = 0.0;
        phase = 0.0;
        switch (hit) {
        case DmcHitKind::kick:
            duration_sec = 0.085;
            dac_level = 92.0f;
            break;
        case DmcHitKind::tom_hi:
            duration_sec = 0.075;
            dac_level = 76.0f;
            break;
        case DmcHitKind::tom_lo:
            duration_sec = 0.090;
            dac_level = 82.0f;
            break;
        case DmcHitKind::snare_punch:
            duration_sec = 0.065;
            dac_level = 72.0f;
            break;
        case DmcHitKind::impact:
            duration_sec = 0.140;
            dac_level = 112.0f;
            break;
        case DmcHitKind::none:
            break;
        }
    }

    float step_sample(double substep_rate_hz) noexcept {
        if (!active) {
            if (dac_level > 0.0f) {
                dac_level = std::max(0.0f, dac_level - 0.5f);
            }
            return dac_level;
        }
        const double dt = 1.0 / substep_rate_hz;
        elapsed_sec += dt;
        if (elapsed_sec >= duration_sec) {
            active = false;
            return dac_level;
        }
        const double progress = elapsed_sec / duration_sec;
        double freq = 110.0;
        double amp = 78.0 * (1.0 - progress);
        switch (kind) {
        case DmcHitKind::kick:
            freq = 165.0 * std::pow(0.28, progress);
            break;
        case DmcHitKind::tom_hi:
            freq = 230.0 * std::pow(0.45, progress);
            break;
        case DmcHitKind::tom_lo:
            freq = 145.0 * std::pow(0.42, progress);
            break;
        case DmcHitKind::snare_punch:
            freq = 280.0 * std::pow(0.35, progress);
            break;
        case DmcHitKind::impact:
            freq = 130.0 * std::pow(0.25, progress);
            amp = 104.0 * (1.0 - progress * 0.85);
            break;
        case DmcHitKind::none:
            break;
        }
        phase += freq * dt;
        if (phase >= 1.0) {
            phase -= std::floor(phase);
        }
        // Quantize to 7-bit 2-step delta increments (authentic DPCM stepped character)
        const double raw = 0.5 * amp * (1.0 + std::sin(2.0 * kPi * phase));
        const double quantized = std::round(raw * 0.5) * 2.0;
        dac_level = static_cast<float>(std::clamp(quantized, 0.0, 127.0));
        return dac_level;
    }
};

struct StereoDcBlocker {
    float prev_in_l = 0.0f;
    float prev_out_l = 0.0f;
    float prev_in_r = 0.0f;
    float prev_out_r = 0.0f;

    void reset() noexcept {
        prev_in_l = 0.0f;
        prev_out_l = 0.0f;
        prev_in_r = 0.0f;
        prev_out_r = 0.0f;
    }

    void process(float in_l, float in_r, bool source_idle, float& out_l, float& out_r) noexcept {
        if (source_idle && std::fabs(prev_out_l) < 1e-6f && std::fabs(prev_out_r) < 1e-6f) {
            reset();
            out_l = 0.0f;
            out_r = 0.0f;
            return;
        }
        constexpr float kCoeff = 0.996f;
        const float y_l = in_l - prev_in_l + kCoeff * prev_out_l;
        const float y_r = in_r - prev_in_r + kCoeff * prev_out_r;
        prev_in_l = in_l;
        prev_out_l = y_l;
        prev_in_r = in_r;
        prev_out_r = y_r;
        out_l = y_l;
        out_r = y_r;
    }
};

struct NesApuEngine {
    PulseChannel pulse1{};
    PulseChannel pulse2{};
    TriangleChannel triangle{};
    NoiseChannel noise{};
    DmcChannel dmc{};
    StereoDcBlocker dc_blocker{};
    std::uint32_t frame_accum = 0u;
    std::uint8_t quarter_phase = 0u;

    void reset() noexcept {
        pulse1.reset(true);
        pulse2.reset(false);
        triangle.reset();
        noise.reset();
        dmc.reset();
        dc_blocker.reset();
        frame_accum = 0u;
        quarter_phase = 0u;
    }

    void tick_frame_counter(std::uint32_t sample_rate) noexcept {
        frame_accum += 240u;
        if (frame_accum >= sample_rate) {
            frame_accum -= sample_rate;
            pulse1.clock_quarter_frame();
            pulse2.clock_quarter_frame();
            noise.clock_quarter_frame();
            if ((quarter_phase & 1u) != 0u) {
                pulse1.clock_half_frame();
                pulse2.clock_half_frame();
            }
            quarter_phase = static_cast<std::uint8_t>((quarter_phase + 1u) & 3u);
        }
    }

    static float mix_nes_pulse(float sum) noexcept {
        if (sum <= 0.0001f) {
            return 0.0f;
        }
        return 95.88f / ((8128.0f / sum) + 100.0f);
    }

    static float mix_nes_tnd(float tri, float noi, float dmc_val) noexcept {
        const float tnd = tri / 8227.0f + noi / 12241.0f + dmc_val / 22638.0f;
        if (tnd <= 1e-7f) {
            return 0.0f;
        }
        return 159.79f / ((1.0f / tnd) + 100.0f);
    }

    bool is_idle() const noexcept {
        return !pulse1.active && !pulse2.active && !triangle.gated &&
               triangle.declick_gain <= 0.0f && !noise.active &&
               !dmc.active && dmc.dac_level <= 0.0f;
    }

    void render_sample(std::uint32_t sample_rate, float output_gain, float& out_l, float& out_r) noexcept {
        tick_frame_counter(sample_rate);
        constexpr int kOversample = 4;
        const double sub_rate = static_cast<double>(sample_rate) * static_cast<double>(kOversample);

        float acc_l = 0.0f;
        float acc_r = 0.0f;
        for (int s = 0; s < kOversample; ++s) {
            const float p1 = pulse1.step_sample(sub_rate);
            const float p2 = pulse2.step_sample(sub_rate);
            const float tri = triangle.step_sample(sub_rate);
            const float noi = noise.step_sample(sub_rate);
            const float dmc_val = dmc.step_sample(sub_rate);

            const float pulse_l = mix_nes_pulse(p1 * 1.12f + p2 * 0.88f);
            const float pulse_r = mix_nes_pulse(p1 * 0.88f + p2 * 1.12f);
            const float tnd = mix_nes_tnd(tri, noi, dmc_val);
            acc_l += pulse_l + tnd;
            acc_r += pulse_r + tnd;
        }
        const float raw_l = acc_l * (0.25f * output_gain);
        const float raw_r = acc_r * (0.25f * output_gain);
        dc_blocker.process(raw_l, raw_r, is_idle(), out_l, out_r);
    }
};

// ============================================================================
// Original Non-Copyrighted BGM Sequencer Data (10 BGM Tracks)
// ============================================================================

constexpr std::uint8_t kRest = 0u;
constexpr std::uint8_t kTie = 1u;

namespace notes {
constexpr std::uint8_t C2 = 36u, Cs2 = 37u, D2 = 38u, Ds2 = 39u, E2 = 40u, F2 = 41u;
constexpr std::uint8_t Fs2 = 42u, G2 = 43u, Gs2 = 44u, A2 = 45u, As2 = 46u, B2 = 47u;
constexpr std::uint8_t C3 = 48u, Cs3 = 49u, D3 = 50u, Ds3 = 51u, E3 = 52u, F3 = 53u;
constexpr std::uint8_t Fs3 = 54u, G3 = 55u, Gs3 = 56u, A3 = 57u, As3 = 58u, B3 = 59u;
constexpr std::uint8_t C4 = 60u, Cs4 = 61u, D4 = 62u, Ds4 = 63u, E4 = 64u, F4 = 65u;
constexpr std::uint8_t Fs4 = 66u, G4 = 67u, Gs4 = 68u, A4 = 69u, As4 = 70u, B4 = 71u;
constexpr std::uint8_t C5 = 72u, Cs5 = 73u, D5 = 74u, Ds5 = 75u, E5 = 76u, F5 = 77u;
constexpr std::uint8_t Fs5 = 78u, G5 = 79u, Gs5 = 80u, A5 = 81u, As5 = 82u, B5 = 83u;
constexpr std::uint8_t C6 = 84u;
} // namespace notes

enum class NoiseDrumHit : std::uint8_t {
    none = 0,
    hat_closed = 1,
    hat_open = 2,
    snare = 3,
    crash = 4,
    soft_tick = 5
};

struct PulseStep {
    std::uint8_t note = kRest;
    NesPulseDuty duty = NesPulseDuty::duty_50;
    std::uint8_t volume = 10u;
    std::uint8_t decay_rate = 3u; // 0 = constant, 1..15 = decaying
};

struct BgmStep {
    PulseStep p1{};
    PulseStep p2{};
    std::uint8_t tri_note = kRest;
    NoiseDrumHit noise = NoiseDrumHit::none;
    DmcHitKind dmc = DmcHitKind::none;
};

struct BgmSequenceData {
    std::uint32_t step_300ths = 30u; // Exact integer samples at both 44100 (x147) and 48000 (x160)
    std::vector<BgmStep> intro_steps{};
    std::vector<BgmStep> loop_steps{};
};

void append_phrase(
    std::vector<BgmStep>& dest,
    const std::vector<std::uint8_t>& p1_notes,
    NesPulseDuty p1_duty,
    std::uint8_t p1_vol,
    std::uint8_t p1_decay,
    const std::vector<std::uint8_t>& p2_notes,
    NesPulseDuty p2_duty,
    std::uint8_t p2_vol,
    std::uint8_t p2_decay,
    const std::vector<std::uint8_t>& tri_notes,
    const std::vector<NoiseDrumHit>& noise_hits,
    const std::vector<DmcHitKind>& dmc_hits) {
    const std::size_t n = p1_notes.size();
    dest.reserve(dest.size() + n);
    for (std::size_t i = 0u; i < n; ++i) {
        BgmStep s{};
        s.p1 = {p1_notes[i], p1_duty, p1_vol, p1_decay};
        s.p2 = {p2_notes[i], p2_duty, p2_vol, p2_decay};
        s.tri_note = tri_notes[i];
        s.noise = noise_hits[i];
        s.dmc = dmc_hits[i];
        dest.push_back(s);
    }
}

void trigger_pulse_step(PulseChannel& ch, const PulseStep& st) noexcept {
    if (st.note == kTie) {
        return;
    }
    if (st.note == kRest) {
        ch.active = false;
        ch.envelope.silence();
        ch.clear_sweep();
        return;
    }
    ch.active = true;
    ch.clear_sweep();
    ch.duty = st.duty;
    ch.timer = hz_to_pulse_timer(midi_to_hz(st.note));
    ch.max_scale_vol = static_cast<std::uint8_t>(std::min<std::uint8_t>(st.volume, 15u));
    if (st.decay_rate == 0u) {
        ch.envelope.trigger(15u, true, false);
    } else {
        ch.envelope.trigger(st.decay_rate, false, false);
    }
}

void trigger_noise_drum(NoiseChannel& ch, NoiseDrumHit hit) noexcept {
    switch (hit) {
    case NoiseDrumHit::none:
        break;
    case NoiseDrumHit::hat_closed:
        ch.active = true;
        ch.short_mode = false;
        ch.period_index = 2u;
        ch.max_scale_vol = 6u;
        ch.envelope.trigger(0u, false, false);
        break;
    case NoiseDrumHit::hat_open:
        ch.active = true;
        ch.short_mode = false;
        ch.period_index = 3u;
        ch.max_scale_vol = 7u;
        ch.envelope.trigger(2u, false, false);
        break;
    case NoiseDrumHit::snare:
        ch.active = true;
        ch.short_mode = false;
        ch.period_index = 7u;
        ch.max_scale_vol = 11u;
        ch.envelope.trigger(1u, false, false);
        break;
    case NoiseDrumHit::crash:
        ch.active = true;
        ch.short_mode = false;
        ch.period_index = 5u;
        ch.max_scale_vol = 11u;
        ch.envelope.trigger(4u, false, false);
        break;
    case NoiseDrumHit::soft_tick:
        ch.active = true;
        ch.short_mode = false;
        ch.period_index = 1u;
        ch.max_scale_vol = 4u;
        ch.envelope.trigger(0u, false, false);
        break;
    }
}

void apply_bgm_step(NesApuEngine& apu, const BgmStep& step) noexcept {
    trigger_pulse_step(apu.pulse1, step.p1);
    trigger_pulse_step(apu.pulse2, step.p2);
    if (step.tri_note == kRest) {
        apu.triangle.gated = false;
    } else if (step.tri_note != kTie) {
        apu.triangle.gated = true;
        apu.triangle.timer = hz_to_triangle_timer(midi_to_hz(step.tri_note));
    }
    trigger_noise_drum(apu.noise, step.noise);
    if (step.dmc != DmcHitKind::none) {
        apu.dmc.trigger(step.dmc);
    }
}

BgmSequenceData build_bgm_sequence(ClassicAudioCue cue) {
    using namespace notes;
    constexpr auto N_ = NoiseDrumHit::none;
    constexpr auto HC = NoiseDrumHit::hat_closed;
    constexpr auto HO = NoiseDrumHit::hat_open;
    constexpr auto SN = NoiseDrumHit::snare;
    constexpr auto CR = NoiseDrumHit::crash;
    constexpr auto ST = NoiseDrumHit::soft_tick;
    constexpr auto D0 = DmcHitKind::none;
    constexpr auto DK = DmcHitKind::kick;
    constexpr auto DH = DmcHitKind::tom_hi;
    constexpr auto DL = DmcHitKind::tom_lo;
    constexpr auto DS = DmcHitKind::snare_punch;

    BgmSequenceData seq{};
    switch (cue) {
    case ClassicAudioCue::title_theme: {
        seq.step_300ths = 30u; // 150 BPM 16ths
        // Intro: 16 steps heroic ascending fanfare
        append_phrase(seq.intro_steps,
            {C5, kTie, E5, kTie, G5, kTie, C6, kTie, G5, kTie, E5, G5, A5, kTie, B5, kTie},
            NesPulseDuty::duty_50, 12u, 3u,
            {G4, kTie, C5, kTie, E5, kTie, G5, kTie, E5, kTie, C5, E5, F5, kTie, G5, kTie},
            NesPulseDuty::duty_25, 9u, 3u,
            {C3, C3, G3, kTie, C3, C3, E3, kTie, F3, F3, C3, F3, G3, G3, G2, G2},
            {CR, N_, HC, N_, SN, N_, HC, N_, SN, SN, HC, SN, SN, HC, SN, SN},
            {DK, D0, D0, D0, DK, D0, D0, D0, DK, D0, DH, D0, DL, D0, DS, D0});
        // Loop Bar 1..4 (64 steps)
        append_phrase(seq.loop_steps,
            {C5, kTie, D5, E5, G5, kTie, E5, D5, C5, kTie, G4, A4, B4, kTie, G4, kRest},
            NesPulseDuty::duty_50, 12u, 2u,
            {E4, G4, C5, G4, E4, G4, C5, G4, E4, G4, C5, G4, D4, G4, B4, G4},
            NesPulseDuty::duty_12_5, 8u, 1u,
            {C3, kRest, C3, C4, C3, kRest, G3, kRest, A2, kRest, A2, A3, G2, kRest, G2, G3},
            {CR, HC, HC, HC, SN, HC, HO, HC, HC, HC, HC, HC, SN, HC, SN, HC},
            {DK, D0, D0, D0, DS, D0, D0, DK, DK, D0, D0, D0, DS, D0, DH, D0});
        append_phrase(seq.loop_steps,
            {A4, kTie, B4, C5, D5, kTie, E5, F5, E5, kTie, D5, C5, D5, kTie, B4, kRest},
            NesPulseDuty::duty_50, 12u, 2u,
            {F4, A4, C5, A4, D4, F4, A4, F4, G4, C5, E5, C5, G4, B4, D5, B4},
            NesPulseDuty::duty_12_5, 8u, 1u,
            {F2, kRest, F2, F3, D2, kRest, D2, D3, G2, kRest, G2, G3, G2, A2, B2, G2},
            {HC, HC, HC, HC, SN, HC, HC, HC, HC, HC, HO, HC, SN, HC, SN, SN},
            {DK, D0, D0, D0, DS, D0, D0, DK, DK, D0, D0, D0, DS, D0, DH, DL});
        append_phrase(seq.loop_steps,
            {E5, kTie, F5, G5, C6, kTie, B5, A5, G5, kTie, E5, C5, D5, kTie, E5, kRest},
            NesPulseDuty::duty_25, 13u, 2u,
            {C5, E5, G5, E5, E5, G5, C5, G4, E4, G4, C5, G4, F4, A4, D5, A4},
            NesPulseDuty::duty_25, 9u, 1u,
            {C3, kRest, C3, C4, A2, kRest, A2, A3, E2, kRest, E2, E3, D2, kRest, D2, D3},
            {CR, HC, HC, HC, SN, HC, HC, HC, HC, HC, HO, HC, SN, HC, SN, HC},
            {DK, D0, D0, D0, DS, D0, D0, DK, DK, D0, D0, D0, DS, D0, DH, D0});
        append_phrase(seq.loop_steps,
            {F5, kTie, E5, D5, E5, kTie, D5, C5, D5, kTie, G5, kTie, B5, kTie, G5, kRest},
            NesPulseDuty::duty_50, 13u, 3u,
            {A4, C5, F5, C5, G4, C5, E5, C5, G4, B4, D5, B4, G4, B4, D5, G4},
            NesPulseDuty::duty_12_5, 9u, 2u,
            {F2, kRest, F2, F3, C3, kRest, C3, G2, G2, kRest, G2, G3, G2, A2, B2, D3},
            {HC, HC, HC, HC, SN, HC, HC, HC, SN, HC, SN, HC, SN, SN, SN, CR},
            {DK, D0, D0, D0, DS, D0, DK, D0, DS, D0, DH, D0, DL, D0, DS, DK});
        break;
    }
    case ClassicAudioCue::pre_match_briefing: {
        seq.step_300ths = 36u; // 125 BPM
        append_phrase(seq.intro_steps,
            {D4, kRest, A4, kRest, F4, kTie, E4, kRest},
            NesPulseDuty::duty_25, 10u, 2u,
            {A3, D4, F4, D4, A3, D4, E4, D4},
            NesPulseDuty::duty_12_5, 7u, 1u,
            {D3, kRest, D3, kRest, A2, kRest, C3, kRest},
            {ST, N_, ST, N_, SN, N_, ST, HC},
            {DK, D0, D0, D0, DH, D0, DL, D0});
        for (int pass = 0; pass < 2; ++pass) {
            append_phrase(seq.loop_steps,
                {D4, kTie, F4, G4, A4, kTie, G4, F4, E4, kTie, C4, D4, E4, kTie, A3, kRest},
                NesPulseDuty::duty_25, 10u, 2u,
                {A3, D4, F4, D4, A3, D4, F4, D4, G3, C4, E4, C4, G3, C4, E4, C4},
                NesPulseDuty::duty_12_5, 7u, 1u,
                {D3, kRest, D3, A2, D3, kRest, F3, D3, C3, kRest, C3, G2, C3, kRest, E3, C3},
                {ST, N_, HC, N_, SN, N_, HC, N_, ST, N_, HC, N_, SN, N_, HC, ST},
                {DK, D0, D0, D0, D0, D0, DK, D0, DK, D0, D0, D0, DS, D0, D0, D0});
            append_phrase(seq.loop_steps,
                {As4, kTie, A4, G4, A4, kTie, F4, D4, E4, kTie, G4, F4, E4, kTie, D4, kRest},
                NesPulseDuty::duty_25, 11u, 2u,
                {F4, As4, D5, As4, F4, A4, D5, A4, E4, G4, Cs5, G4, E4, A4, Cs5, A4},
                NesPulseDuty::duty_12_5, 7u, 1u,
                {As2, kRest, As2, F2, D3, kRest, D3, A2, A2, kRest, A2, E2, A2, kRest, Cs3, A2},
                {ST, N_, HC, N_, SN, N_, HC, N_, ST, N_, HC, N_, SN, N_, SN, HC},
                {DK, D0, D0, D0, D0, D0, DK, D0, DK, D0, DH, D0, DS, D0, DL, D0});
        }
        break;
    }
    case ClassicAudioCue::home_possession_bgm: {
        seq.step_300ths = 30u; // 150 BPM
        append_phrase(seq.intro_steps,
            {E4, G4, B4, E5, Fs5, G5, B5, kRest},
            NesPulseDuty::duty_50, 12u, 2u,
            {B3, E4, G4, B4, D5, E5, G5, kRest},
            NesPulseDuty::duty_25, 9u, 2u,
            {E3, kRest, G3, kRest, B3, kRest, E3, B2},
            {CR, N_, HC, N_, SN, N_, SN, SN},
            {DK, D0, D0, D0, DK, D0, DS, D0});
        for (int bar = 0; bar < 2; ++bar) {
            append_phrase(seq.loop_steps,
                {E5, kTie, B4, D5, E5, kTie, Fs5, G5, Fs5, kTie, D5, B4, D5, kTie, B4, kRest},
                NesPulseDuty::duty_50, 12u, 2u,
                {G4, B4, E5, B4, G4, B4, E5, B4, Fs4, A4, D5, A4, Fs4, A4, D5, A4},
                NesPulseDuty::duty_12_5, 8u, 1u,
                {E3, E3, E4, E3, E3, E3, G3, B3, D3, D3, D4, D3, D3, D3, Fs3, A3},
                {HC, HC, HC, HC, SN, HC, HO, HC, HC, HC, HC, HC, SN, HC, SN, HC},
                {DK, D0, D0, DK, DS, D0, D0, D0, DK, D0, D0, DK, DS, D0, DH, D0});
            append_phrase(seq.loop_steps,
                {C5, kTie, D5, E5, G5, kTie, Fs5, E5, D5, kTie, E5, Fs5, B4, kTie, Fs5, kRest},
                NesPulseDuty::duty_25, 13u, 2u,
                {E4, G4, C5, G4, E4, G4, C5, G4, Fs4, B4, D5, B4, Fs4, B4, Ds5, B4},
                NesPulseDuty::duty_25, 9u, 1u,
                {C3, C3, C4, C3, C3, C3, G2, C3, B2, B2, B3, B2, B2, Cs3, Ds3, B2},
                {HC, HC, HC, HC, SN, HC, HO, HC, SN, HC, HC, HC, SN, SN, SN, CR},
                {DK, D0, D0, DK, DS, D0, D0, D0, DK, D0, DH, D0, DS, D0, DL, DK});
        }
        break;
    }
    case ClassicAudioCue::away_possession_bgm: {
        seq.step_300ths = 30u; // 150 BPM
        append_phrase(seq.intro_steps,
            {Fs4, A4, Cs5, Fs5, E5, D5, Cs5, kRest},
            NesPulseDuty::duty_12_5, 12u, 2u,
            {Cs4, Fs4, A4, Cs5, B4, A4, Gs4, kRest},
            NesPulseDuty::duty_25, 9u, 2u,
            {Fs2, kRest, Cs3, kRest, Fs3, kRest, Cs3, Fs2},
            {CR, N_, SN, N_, HC, N_, SN, SN},
            {DK, D0, DS, D0, DK, D0, DS, DL});
        for (int bar = 0; bar < 2; ++bar) {
            append_phrase(seq.loop_steps,
                {Fs5, kRest, Fs5, E5, Fs5, kRest, Cs5, D5, E5, kTie, D5, Cs5, D5, kTie, B4, kRest},
                NesPulseDuty::duty_25, 12u, 2u,
                {Cs4, Fs4, A4, Fs4, Cs4, Fs4, A4, Fs4, B3, E4, Gs4, E4, B3, D4, Fs4, D4},
                NesPulseDuty::duty_12_5, 8u, 1u,
                {Fs2, Fs3, Fs2, Fs3, Fs2, Fs3, Cs3, E3, E2, E3, E2, E3, D2, D3, B2, D3},
                {HC, HC, SN, HC, HC, HC, SN, HC, HC, HC, SN, HC, SN, HC, SN, HC},
                {DK, D0, DS, D0, DK, D0, DS, D0, DK, D0, DS, D0, DS, D0, DH, D0});
            append_phrase(seq.loop_steps,
                {Cs5, kTie, D5, E5, Fs5, kTie, G5, Fs5, E5, kTie, Cs5, A4, Gs4, kTie, Cs5, kRest},
                NesPulseDuty::duty_12_5, 13u, 2u,
                {A3, Cs4, E4, Cs4, A3, D4, Fs4, D4, Gs3, Cs4, E4, Cs4, Gs3, B3, F4, B3},
                NesPulseDuty::duty_25, 8u, 1u,
                {A2, A3, A2, A3, D2, D3, D2, D3, Cs2, Cs3, Cs2, Cs3, Cs2, Gs2, B2, Cs3},
                {HC, HC, SN, HC, HC, HC, SN, HC, SN, HC, SN, HC, SN, SN, SN, CR},
                {DK, D0, DS, D0, DK, D0, DS, D0, DK, DH, DS, DL, DS, D0, DS, DK});
        }
        break;
    }
    case ClassicAudioCue::penalty_area_tension_bgm: {
        seq.step_300ths = 25u; // 180 BPM fast urgency
        append_phrase(seq.intro_steps,
            {Cs5, kRest, D5, kRest, Ds5, kRest, E5, kRest},
            NesPulseDuty::duty_12_5, 13u, 2u,
            {Gs4, kRest, A4, kRest, As4, kRest, B4, kRest},
            NesPulseDuty::duty_25, 10u, 2u,
            {Cs3, Cs3, D3, D3, Ds3, Ds3, E3, E3},
            {SN, N_, SN, N_, SN, SN, CR, SN},
            {DK, D0, DK, D0, DS, DS, DK, DS});
        for (int rep = 0; rep < 3; ++rep) {
            append_phrase(seq.loop_steps,
                {Cs5, Cs5, Gs5, Cs5, D5, D5, A5, D5, Cs5, Cs5, Gs5, E5, Ds5, D5, Cs5, B4},
                NesPulseDuty::duty_12_5, 13u, 2u,
                {Gs4, kRest, E5, kRest, A4, kRest, Fs5, kRest, Gs4, kRest, E5, Cs5, B4, A4, Gs4, Fs4},
                NesPulseDuty::duty_25, 9u, 1u,
                {Cs3, Cs3, Cs4, Cs3, D3, D3, D4, D3, Cs3, Cs3, Cs4, Cs3, B2, A2, Gs2, Fs2},
                {HC, SN, HC, SN, HC, SN, HO, SN, HC, SN, HC, SN, SN, SN, SN, CR},
                {DK, DS, DK, DS, DK, DS, DH, DL, DK, DS, DK, DS, DS, DH, DL, DS});
        }
        break;
    }
    case ClassicAudioCue::special_duel_bgm: {
        seq.step_300ths = 25u; // 180 BPM blazing showdown
        append_phrase(seq.intro_steps,
            {E5, Ds5, E5, G5, A5, B5, C6, kRest},
            NesPulseDuty::duty_50, 14u, 2u,
            {A4, Gs4, A4, C5, E5, Gs5, A5, kRest},
            NesPulseDuty::duty_25, 10u, 2u,
            {A2, A2, C3, C3, E3, E3, A3, A2},
            {CR, SN, HC, SN, CR, SN, SN, CR},
            {DK, DS, DK, DS, DH, DL, DS, DK});
        for (int rep = 0; rep < 2; ++rep) {
            append_phrase(seq.loop_steps,
                {A5, kTie, E5, F5, G5, kTie, F5, E5, D5, kTie, E5, F5, E5, kTie, B4, kRest},
                NesPulseDuty::duty_50, 13u, 2u,
                {A4, C5, E5, C5, G4, B4, D5, B4, F4, A4, D5, A4, E4, Gs4, B4, Gs4},
                NesPulseDuty::duty_12_5, 9u, 1u,
                {A2, A3, A2, A3, G2, G3, G2, G3, F2, F3, F2, F3, E2, E3, E2, Gs2},
                {CR, HC, SN, HC, HC, HC, SN, HC, HC, HC, SN, HC, SN, HC, SN, SN},
                {DK, D0, DS, D0, DK, D0, DS, DK, DK, D0, DS, D0, DS, DH, DL, DS});
            append_phrase(seq.loop_steps,
                {C5, kTie, D5, E5, A5, kTie, G5, F5, E5, kTie, D5, C5, B4, kTie, Gs5, kRest},
                NesPulseDuty::duty_25, 14u, 2u,
                {C4, E4, G4, E4, F4, A4, C5, A4, E4, A4, C5, A4, E4, Gs4, B4, E5},
                NesPulseDuty::duty_25, 9u, 1u,
                {C3, C4, C3, C4, F2, F3, F2, F3, A2, A3, E2, A2, E2, E3, B2, E3},
                {HC, HC, SN, HC, HC, HC, SN, HC, HC, HC, SN, HC, SN, SN, CR, SN},
                {DK, D0, DS, D0, DK, D0, DS, DK, DK, D0, DS, D0, DS, DH, DS, DK});
        }
        break;
    }
    case ClassicAudioCue::halftime_tactics_bgm: {
        seq.step_300ths = 40u; // 112.5 BPM warm strategy
        append_phrase(seq.intro_steps,
            {F4, kTie, A4, kTie, C5, kTie, A4, kRest},
            NesPulseDuty::duty_50, 9u, 3u,
            {C4, F4, A4, F4, C4, F4, A4, F4},
            NesPulseDuty::duty_25, 6u, 2u,
            {F3, kRest, C3, kRest, F3, kRest, A3, kRest},
            {ST, N_, ST, N_, ST, N_, ST, N_},
            {DK, D0, D0, D0, D0, D0, D0, D0});
        for (int rep = 0; rep < 2; ++rep) {
            append_phrase(seq.loop_steps,
                {A4, kTie, G4, F4, G4, kTie, A4, kRest, As4, kTie, A4, G4, A4, kTie, F4, kRest},
                NesPulseDuty::duty_50, 9u, 2u,
                {C4, F4, A4, F4, C4, E4, G4, E4, D4, F4, As4, F4, C4, F4, A4, F4},
                NesPulseDuty::duty_25, 6u, 1u,
                {F3, kRest, C3, kRest, C3, kRest, G2, kRest, As2, kRest, F2, kRest, F3, kRest, C3, kRest},
                {ST, N_, HC, N_, ST, N_, HC, N_, ST, N_, HC, N_, ST, N_, HC, N_},
                {DK, D0, D0, D0, D0, D0, D0, D0, DK, D0, D0, D0, D0, D0, D0, D0});
            append_phrase(seq.loop_steps,
                {D5, kTie, C5, As4, C5, kTie, A4, F4, G4, kTie, A4, G4, F4, kTie, C5, kRest},
                NesPulseDuty::duty_50, 10u, 2u,
                {F4, As4, D5, As4, F4, A4, C5, A4, E4, G4, C5, G4, F4, A4, C5, A4},
                NesPulseDuty::duty_25, 6u, 1u,
                {As2, kRest, F3, kRest, A2, kRest, F3, kRest, C3, kRest, G2, kRest, F3, kRest, C3, F2},
                {ST, N_, HC, N_, ST, N_, HC, N_, ST, N_, HC, N_, ST, N_, SN, ST},
                {DK, D0, D0, D0, D0, D0, D0, D0, DK, D0, D0, D0, D0, D0, DL, D0});
        }
        break;
    }
    case ClassicAudioCue::victory_result_bgm: {
        seq.step_300ths = 30u; // 150 BPM triumph
        append_phrase(seq.intro_steps,
            {G4, kTie, B4, kTie, D5, kTie, G5, kTie, Fs5, G5, A5, kTie, B5, kTie, D5, kRest},
            NesPulseDuty::duty_50, 13u, 3u,
            {D4, kTie, G4, kTie, B4, kTie, D5, kTie, D5, E5, Fs5, kTie, G5, kTie, B4, kRest},
            NesPulseDuty::duty_25, 10u, 3u,
            {G2, G2, D3, kTie, G2, G2, B2, kTie, D3, D3, Fs3, D3, G3, kTie, D3, G2},
            {CR, N_, HC, N_, CR, N_, HC, N_, SN, SN, HC, SN, CR, HC, SN, SN},
            {DK, D0, D0, D0, DK, D0, DH, D0, DS, D0, DH, D0, DK, D0, DS, DK});
        for (int rep = 0; rep < 2; ++rep) {
            append_phrase(seq.loop_steps,
                {G5, kTie, Fs5, E5, D5, kTie, B4, D5, E5, kTie, Fs5, G5, Fs5, kTie, D5, kRest},
                NesPulseDuty::duty_50, 12u, 2u,
                {B4, D5, G5, D5, B4, D5, G5, D5, C5, E5, G5, E5, A4, D5, Fs5, D5},
                NesPulseDuty::duty_25, 8u, 1u,
                {G3, kRest, G3, D3, G3, kRest, B2, D3, C3, kRest, C3, G2, D3, kRest, D3, A2},
                {CR, HC, HC, HC, SN, HC, HO, HC, HC, HC, HC, HC, SN, HC, SN, HC},
                {DK, D0, D0, D0, DS, D0, D0, DK, DK, D0, D0, D0, DS, D0, DH, D0});
            append_phrase(seq.loop_steps,
                {E5, kTie, Fs5, G5, A5, kTie, G5, Fs5, G5, kTie, D5, B4, G5, kTie, D5, kRest},
                NesPulseDuty::duty_50, 13u, 2u,
                {C5, E5, G5, E5, D5, Fs5, A5, Fs5, B4, D5, G5, D5, B4, D5, G5, D5},
                NesPulseDuty::duty_12_5, 9u, 1u,
                {C3, kRest, C3, G2, D3, kRest, D3, A2, G2, kRest, B2, D3, G3, D3, B2, G2},
                {HC, HC, HC, HC, SN, HC, HC, HC, SN, HC, SN, HC, CR, HC, SN, SN},
                {DK, D0, D0, D0, DS, D0, D0, DK, DK, D0, DH, D0, DK, D0, DS, DK});
        }
        break;
    }
    case ClassicAudioCue::defeat_result_bgm: {
        seq.step_300ths = 45u; // 100 BPM somber reflective
        append_phrase(seq.intro_steps,
            {A4, kTie, G4, kTie, F4, kTie, E4, kRest},
            NesPulseDuty::duty_50, 9u, 3u,
            {D4, kTie, C4, kTie, D4, kTie, Cs4, kRest},
            NesPulseDuty::duty_25, 6u, 3u,
            {D3, kRest, C3, kRest, As2, kRest, A2, kRest},
            {ST, N_, N_, N_, ST, N_, SN, N_},
            {DL, D0, D0, D0, D0, D0, D0, D0});
        for (int rep = 0; rep < 3; ++rep) {
            append_phrase(seq.loop_steps,
                {F4, kTie, E4, D4, E4, kTie, C4, kRest, D4, kTie, C4, As3, A3, kTie, E4, kRest},
                NesPulseDuty::duty_50, 9u, 2u,
                {A3, D4, F4, D4, G3, C4, E4, C4, F3, As3, D4, As3, E3, A3, Cs4, A3},
                NesPulseDuty::duty_12_5, 6u, 1u,
                {D3, kRest, A2, kRest, C3, kRest, G2, kRest, As2, kRest, F2, kRest, A2, kRest, E2, kRest},
                {ST, N_, N_, N_, ST, N_, N_, N_, ST, N_, N_, N_, ST, N_, HC, N_},
                {DL, D0, D0, D0, D0, D0, D0, D0, DL, D0, D0, D0, D0, D0, D0, D0});
        }
        break;
    }
    case ClassicAudioCue::penalty_shootout_bgm: {
        seq.step_300ths = 36u; // 125 BPM heartbeat suspense
        append_phrase(seq.intro_steps,
            {E4, kRest, kRest, E4, kRest, kRest, G4, kRest},
            NesPulseDuty::duty_12_5, 10u, 2u,
            {B3, kRest, kRest, B3, kRest, kRest, E4, kRest},
            NesPulseDuty::duty_25, 7u, 2u,
            {E2, kRest, E2, kRest, E2, kRest, B2, kRest},
            {ST, N_, N_, ST, N_, N_, SN, N_},
            {DK, D0, DK, D0, DK, D0, DS, D0});
        for (int rep = 0; rep < 3; ++rep) {
            append_phrase(seq.loop_steps,
                {E4, kRest, G4, kRest, Fs4, kRest, B4, kRest, C5, kRest, B4, A4, B4, kTie, Ds5, kRest},
                NesPulseDuty::duty_25, 11u, 2u,
                {B3, E4, B3, E4, B3, Ds4, B3, Ds4, C4, E4, C4, E4, B3, Ds4, Fs4, Ds4},
                NesPulseDuty::duty_12_5, 7u, 1u,
                {E2, E2, E3, E2, B2, B2, B3, B2, C3, C3, C4, C3, B2, B2, Fs2, B2},
                {ST, HC, ST, HC, SN, HC, ST, HC, ST, HC, ST, HC, SN, HC, SN, ST},
                {DK, D0, DK, D0, DS, D0, DK, D0, DK, D0, DK, D0, DS, D0, DH, D0});
        }
        break;
    }
    default:
        throw std::invalid_argument("BGM sequence requested for non-BGM cue");
    }
    return seq;
}

// ============================================================================
// Original 5-Channel NES APU SFX Programs (16 SFX Cues)
// ============================================================================

struct SfxFrameStep {
    bool set_p1 = false;
    bool p1_on = false;
    double p1_hz = 0.0;
    NesPulseDuty p1_duty = NesPulseDuty::duty_50;
    std::uint8_t p1_vol = 12u;
    bool p1_sweep = false;
    std::uint8_t p1_sweep_period = 0u;
    bool p1_sweep_negate = false;
    std::uint8_t p1_sweep_shift = 0u;

    bool set_p2 = false;
    bool p2_on = false;
    double p2_hz = 0.0;
    NesPulseDuty p2_duty = NesPulseDuty::duty_50;
    std::uint8_t p2_vol = 10u;
    bool p2_sweep = false;
    std::uint8_t p2_sweep_period = 0u;
    bool p2_sweep_negate = false;
    std::uint8_t p2_sweep_shift = 0u;

    bool set_tri = false;
    bool tri_on = false;
    double tri_hz = 0.0;

    bool set_noise = false;
    bool noise_on = false;
    bool noise_short = false;
    std::uint8_t noise_period = 4u;
    std::uint8_t noise_vol = 12u;

    DmcHitKind dmc_hit = DmcHitKind::none;
};

struct SfxProgramData {
    std::uint32_t frame_300ths = 5u; // 5/300s = 1/60s = 735 @ 44.1k, 800 @ 48k
    std::vector<SfxFrameStep> frames{};
};

void apply_sfx_pulse(PulseChannel& ch, bool on, double hz, NesPulseDuty duty, std::uint8_t vol,
                     bool sweep, std::uint8_t sw_period, bool sw_negate, std::uint8_t sw_shift) noexcept {
    if (!on) {
        ch.active = false;
        ch.envelope.silence();
        ch.clear_sweep();
        return;
    }
    ch.active = true;
    ch.duty = duty;
    ch.timer = hz_to_pulse_timer(hz);
    ch.max_scale_vol = 15u;
    ch.envelope.trigger(std::min<std::uint8_t>(vol, 15u), true, false);
    if (sweep) {
        ch.set_sweep(true, sw_period, sw_negate, sw_shift);
    } else {
        ch.clear_sweep();
    }
}

void apply_sfx_frame(NesApuEngine& apu, const SfxFrameStep& f) noexcept {
    if (f.set_p1) {
        apply_sfx_pulse(apu.pulse1, f.p1_on, f.p1_hz, f.p1_duty, f.p1_vol,
                        f.p1_sweep, f.p1_sweep_period, f.p1_sweep_negate, f.p1_sweep_shift);
    }
    if (f.set_p2) {
        apply_sfx_pulse(apu.pulse2, f.p2_on, f.p2_hz, f.p2_duty, f.p2_vol,
                        f.p2_sweep, f.p2_sweep_period, f.p2_sweep_negate, f.p2_sweep_shift);
    }
    if (f.set_tri) {
        apu.triangle.gated = f.tri_on;
        if (f.tri_on) {
            apu.triangle.timer = hz_to_triangle_timer(f.tri_hz);
        }
    }
    if (f.set_noise) {
        if (!f.noise_on) {
            apu.noise.active = false;
            apu.noise.envelope.silence();
        } else {
            apu.noise.active = true;
            apu.noise.short_mode = f.noise_short;
            apu.noise.period_index = static_cast<std::uint8_t>(f.noise_period & 15u);
            apu.noise.max_scale_vol = 15u;
            apu.noise.envelope.trigger(std::min<std::uint8_t>(f.noise_vol, 15u), true, false);
        }
    }
    if (f.dmc_hit != DmcHitKind::none) {
        apu.dmc.trigger(f.dmc_hit);
    }
}

SfxProgramData build_sfx_program(ClassicAudioCue cue) {
    SfxProgramData prog{};
    prog.frame_300ths = 5u; // 60 Hz frame steps
    auto& f = prog.frames;

    switch (cue) {
    case ClassicAudioCue::menu_cursor: {
        f.resize(3u);
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz = 1046.5; f[0].p1_duty = NesPulseDuty::duty_25; f[0].p1_vol = 12u;
        f[1].set_p1 = true; f[1].p1_on = true; f[1].p1_hz = 1568.0; f[1].p1_duty = NesPulseDuty::duty_25; f[1].p1_vol = 9u;
        f[2].set_p1 = true; f[2].p1_on = true; f[2].p1_hz = 1568.0; f[2].p1_duty = NesPulseDuty::duty_25; f[2].p1_vol = 4u;
        break;
    }
    case ClassicAudioCue::menu_confirm: {
        f.resize(9u);
        const std::array<double, 4> pitches = {523.25, 659.25, 783.99, 1046.5};
        for (std::size_t i = 0u; i < 9u; ++i) {
            const double hz = pitches[std::min<std::size_t>(i / 2u, 3u)];
            const std::uint8_t vol = static_cast<std::uint8_t>(std::max<int>(2, 13 - static_cast<int>(i)));
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz = hz; f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz = hz * 0.5; f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(vol / 2u);
        }
        break;
    }
    case ClassicAudioCue::menu_cancel: {
        f.resize(7u);
        const std::array<double, 7> pitches = {440.0, 392.0, 329.63, 293.66, 261.63, 220.0, 196.0};
        for (std::size_t i = 0u; i < 7u; ++i) {
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz = pitches[i]; f[i].p1_duty = NesPulseDuty::duty_25;
            f[i].p1_vol = static_cast<std::uint8_t>(12u - i);
        }
        break;
    }
    case ClassicAudioCue::referee_whistle_short: {
        f.resize(14u);
        for (std::size_t i = 0u; i < 14u; ++i) {
            const double trill = (i % 2u == 0u) ? 2680.0 : 2840.0;
            const std::uint8_t vol = (i < 10u) ? 13u : static_cast<std::uint8_t>(13u - (i - 9u) * 3u);
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz = trill; f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz = trill * 0.99; f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(vol / 2u);
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false; f[i].noise_period = 1u;
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, static_cast<int>(vol) / 3));
        }
        break;
    }
    case ClassicAudioCue::referee_whistle_long: {
        f.resize(38u);
        for (std::size_t i = 0u; i < 38u; ++i) {
            const bool gap = (i >= 18u && i <= 21u);
            if (gap) {
                f[i].set_p1 = true; f[i].p1_on = false;
                f[i].set_p2 = true; f[i].p2_on = false;
                f[i].set_noise = true; f[i].noise_on = false;
                continue;
            }
            const double trill = (i % 2u == 0u) ? 2640.0 : 2830.0;
            std::uint8_t vol = 13u;
            if (i >= 32u) {
                vol = static_cast<std::uint8_t>(std::max<int>(2, 13 - static_cast<int>(i - 32u) * 2));
            }
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz = trill; f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz = trill * 1.015; f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = static_cast<std::uint8_t>(vol / 2u);
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false; f[i].noise_period = 2u; f[i].noise_vol = 4u;
        }
        break;
    }
    case ClassicAudioCue::ball_kick_pass: {
        f.resize(6u);
        const std::array<double, 6> tri_drop = {260.0, 200.0, 150.0, 110.0, 82.0, 64.0};
        for (std::size_t i = 0u; i < 6u; ++i) {
            f[i].set_tri = true; f[i].tri_on = true; f[i].tri_hz = tri_drop[i];
            f[i].set_noise = true; f[i].noise_on = (i < 4u); f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>(6u + i * 2u);
            f[i].noise_vol = static_cast<std::uint8_t>(11u - i * 2u);
        }
        f[0].dmc_hit = DmcHitKind::tom_hi;
        break;
    }
    case ClassicAudioCue::ball_kick_shot: {
        f.resize(12u);
        f[0].dmc_hit = DmcHitKind::impact;
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz = 380.0; f[0].p1_duty = NesPulseDuty::duty_25;
        f[0].p1_vol = 12u; f[0].p1_sweep = true; f[0].p1_sweep_period = 0u; f[0].p1_sweep_negate = false; f[0].p1_sweep_shift = 2u;
        for (std::size_t i = 0u; i < 12u; ++i) {
            f[i].set_tri = true; f[i].tri_on = (i < 9u); f[i].tri_hz = std::max(45.0, 340.0 - static_cast<double>(i) * 32.0);
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>(std::min<std::size_t>(13u, 5u + i));
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, 15 - static_cast<int>(i)));
            if (i >= 5u) {
                f[i].set_p1 = true; f[i].p1_on = false;
            }
        }
        break;
    }
    case ClassicAudioCue::special_shot_charge: {
        f.resize(28u);
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz = 190.0; f[0].p1_duty = NesPulseDuty::duty_12_5;
        f[0].p1_vol = 12u; f[0].p1_sweep = true; f[0].p1_sweep_period = 0u; f[0].p1_sweep_negate = true; f[0].p1_sweep_shift = 4u;
        f[0].set_p2 = true; f[0].p2_on = true; f[0].p2_hz = 285.0; f[0].p2_duty = NesPulseDuty::duty_25;
        f[0].p2_vol = 10u; f[0].p2_sweep = true; f[0].p2_sweep_period = 0u; f[0].p2_sweep_negate = true; f[0].p2_sweep_shift = 4u;
        for (std::size_t i = 0u; i < 28u; ++i) {
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = true;
            f[i].noise_period = static_cast<std::uint8_t>(std::max<int>(2, 10 - static_cast<int>(i / 3u)));
            f[i].noise_vol = static_cast<std::uint8_t>(std::min<std::size_t>(12u, 4u + i / 3u));
            f[i].set_tri = true; f[i].tri_on = true; f[i].tri_hz = 110.0 + static_cast<double>(i) * 14.0;
        }
        break;
    }
    case ClassicAudioCue::special_shot_roar: {
        f.resize(32u);
        f[0].dmc_hit = DmcHitKind::impact;
        f[4].dmc_hit = DmcHitKind::kick;
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz = 520.0; f[0].p1_duty = NesPulseDuty::duty_50;
        f[0].p1_vol = 14u; f[0].p1_sweep = true; f[0].p1_sweep_period = 1u; f[0].p1_sweep_negate = false; f[0].p1_sweep_shift = 3u;
        f[0].set_p2 = true; f[0].p2_on = true; f[0].p2_hz = 390.0; f[0].p2_duty = NesPulseDuty::duty_75;
        f[0].p2_vol = 12u; f[0].p2_sweep = true; f[0].p2_sweep_period = 1u; f[0].p2_sweep_negate = false; f[0].p2_sweep_shift = 3u;
        for (std::size_t i = 0u; i < 32u; ++i) {
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = (i % 4u == 1u);
            f[i].noise_period = static_cast<std::uint8_t>(std::min<std::size_t>(14u, 7u + i / 4u));
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, 15 - static_cast<int>(i / 2u)));
            f[i].set_tri = true; f[i].tri_on = (i < 24u); f[i].tri_hz = std::max(45.0, 260.0 - static_cast<double>(i) * 8.0);
        }
        break;
    }
    case ClassicAudioCue::tackle_impact: {
        f.resize(11u);
        f[0].dmc_hit = DmcHitKind::impact;
        for (std::size_t i = 0u; i < 11u; ++i) {
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>(std::min<std::size_t>(14u, 8u + i));
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(2, 15 - static_cast<int>(i)));
            f[i].set_tri = true; f[i].tri_on = (i < 7u); f[i].tri_hz = 190.0 - static_cast<double>(i) * 20.0;
        }
        break;
    }
    case ClassicAudioCue::player_blow_away: {
        f.resize(24u);
        f[0].dmc_hit = DmcHitKind::tom_lo;
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz = 740.0; f[0].p1_duty = NesPulseDuty::duty_25;
        f[0].p1_vol = 12u; f[0].p1_sweep = true; f[0].p1_sweep_period = 0u; f[0].p1_sweep_negate = false; f[0].p1_sweep_shift = 3u;
        for (std::size_t i = 0u; i < 24u; ++i) {
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>(std::min<std::size_t>(13u, 4u + i / 2u));
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, 13 - static_cast<int>(i / 2u)));
            f[i].set_tri = true; f[i].tri_on = (i < 18u); f[i].tri_hz = std::max(55.0, 360.0 - static_cast<double>(i) * 15.0);
        }
        break;
    }
    case ClassicAudioCue::keeper_catch: {
        f.resize(8u);
        f[0].dmc_hit = DmcHitKind::tom_hi;
        for (std::size_t i = 0u; i < 8u; ++i) {
            f[i].set_noise = true; f[i].noise_on = (i < 5u); f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>(5u + i);
            f[i].noise_vol = static_cast<std::uint8_t>(13u - i * 2u);
            f[i].set_tri = true; f[i].tri_on = true; f[i].tri_hz = 160.0 - static_cast<double>(i) * 10.0;
        }
        break;
    }
    case ClassicAudioCue::keeper_punch: {
        f.resize(11u);
        f[0].dmc_hit = DmcHitKind::snare_punch;
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz = 480.0; f[0].p1_duty = NesPulseDuty::duty_12_5;
        f[0].p1_vol = 12u; f[0].p1_sweep = true; f[0].p1_sweep_period = 0u; f[0].p1_sweep_negate = true; f[0].p1_sweep_shift = 3u;
        for (std::size_t i = 0u; i < 11u; ++i) {
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = (i < 3u);
            f[i].noise_period = static_cast<std::uint8_t>(4u + i);
            f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, 14 - static_cast<int>(i)));
            f[i].set_tri = true; f[i].tri_on = (i < 6u); f[i].tri_hz = 220.0 - static_cast<double>(i) * 20.0;
            if (i >= 6u) {
                f[i].set_p1 = true; f[i].p1_on = false;
            }
        }
        break;
    }
    case ClassicAudioCue::goal_post_clang: {
        f.resize(22u);
        for (std::size_t i = 0u; i < 22u; ++i) {
            const std::uint8_t vol = static_cast<std::uint8_t>(std::max<int>(1, 14 - static_cast<int>((i * 13u) / 22u)));
            f[i].set_p1 = true; f[i].p1_on = true; f[i].p1_hz = 892.0; f[i].p1_duty = NesPulseDuty::duty_12_5; f[i].p1_vol = vol;
            f[i].set_p2 = true; f[i].p2_on = true; f[i].p2_hz = 1317.0; f[i].p2_duty = NesPulseDuty::duty_25; f[i].p2_vol = vol;
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = true;
            f[i].noise_period = 3u; f[i].noise_vol = static_cast<std::uint8_t>(std::max<int>(1, static_cast<int>(vol) / 2));
        }
        break;
    }
    case ClassicAudioCue::crowd_goal_cheer: {
        f.resize(46u);
        f[0].dmc_hit = DmcHitKind::impact;
        const std::array<double, 4> fanfare = {523.25, 659.25, 783.99, 1046.5};
        for (std::size_t i = 0u; i < 46u; ++i) {
            std::uint8_t nvol = 13u;
            if (i < 6u) {
                nvol = static_cast<std::uint8_t>(5u + i);
            } else if (i >= 30u) {
                nvol = static_cast<std::uint8_t>(std::max<int>(1, 13 - static_cast<int>(i - 30u)));
            }
            f[i].set_noise = true; f[i].noise_on = true; f[i].noise_short = false;
            f[i].noise_period = static_cast<std::uint8_t>((i % 3u == 0u) ? 5u : 6u);
            f[i].noise_vol = nvol;
            const std::size_t chord_idx = std::min<std::size_t>(i / 6u, 3u);
            const std::uint8_t pvol = (i < 34u) ? static_cast<std::uint8_t>(std::max<int>(2, 11 - static_cast<int>(i / 4u))) : 0u;
            f[i].set_p1 = true; f[i].p1_on = (pvol > 0u); f[i].p1_hz = fanfare[chord_idx];
            f[i].p1_duty = NesPulseDuty::duty_50; f[i].p1_vol = pvol;
        }
        break;
    }
    case ClassicAudioCue::text_typewriter_blip: {
        f.resize(2u);
        f[0].set_p1 = true; f[0].p1_on = true; f[0].p1_hz = 880.0; f[0].p1_duty = NesPulseDuty::duty_12_5; f[0].p1_vol = 10u;
        f[1].set_p1 = true; f[1].p1_on = true; f[1].p1_hz = 880.0; f[1].p1_duty = NesPulseDuty::duty_12_5; f[1].p1_vol = 4u;
        break;
    }
    default:
        throw std::invalid_argument("SFX program requested for non-SFX cue");
    }
    return prog;
}

// ============================================================================
// Runtime Audio State Structures
// ============================================================================

struct LoadedAudioOverride {
    ClassicAudioCue cue = ClassicAudioCue::title_theme;
    DecodedWavAudio wav{};
    std::size_t loop_start_sample = 0u;
    std::size_t loop_end_sample = 0u;
    float gain_db = 0.0f;
    float linear_gain = 1.0f;
};

struct BgmStream {
    ClassicAudioCue cue = ClassicAudioCue::title_theme;
    std::uint32_t mixer_sample_rate = 44100u;
    std::shared_ptr<const LoadedAudioOverride> wav_override{};
    BgmSequenceData synth_seq{};
    NesApuEngine synth_apu{};
    std::uint64_t samples_per_step = 4410u;
    std::uint64_t intro_samples = 0u;
    std::uint64_t total_samples = 0u;
    std::uint64_t sample_cursor = 0u;
    double fractional_wav_cursor = 0.0;
    std::uint64_t loop_count = 0u;
    float fade_level = 1.0f;
    std::uint64_t fade_pos = 0u;
    std::uint64_t fade_total = 0u;
    bool fading_in = false;
    bool fading_out = false;
    float fade_out_start_level = 1.0f;

    void init_synth(ClassicAudioCue track, std::uint32_t sample_rate) {
        cue = track;
        mixer_sample_rate = sample_rate;
        wav_override.reset();
        synth_seq = build_bgm_sequence(track);
        synth_apu.reset();
        const std::uint64_t unit = static_cast<std::uint64_t>(sample_rate / 300u);
        samples_per_step = unit * static_cast<std::uint64_t>(synth_seq.step_300ths);
        intro_samples = static_cast<std::uint64_t>(synth_seq.intro_steps.size()) * samples_per_step;
        total_samples = (static_cast<std::uint64_t>(synth_seq.intro_steps.size()) +
                         static_cast<std::uint64_t>(synth_seq.loop_steps.size())) *
                        samples_per_step;
        sample_cursor = 0u;
        fractional_wav_cursor = 0.0;
        loop_count = 0u;
    }

    void init_wav(ClassicAudioCue track, std::uint32_t sample_rate, std::shared_ptr<const LoadedAudioOverride> ov) {
        cue = track;
        mixer_sample_rate = sample_rate;
        wav_override = std::move(ov);
        synth_seq = {};
        synth_apu.reset();
        samples_per_step = 0u;
        intro_samples = static_cast<std::uint64_t>(wav_override->loop_start_sample);
        total_samples = static_cast<std::uint64_t>(wav_override->loop_end_sample);
        sample_cursor = 0u;
        fractional_wav_cursor = 0.0;
        loop_count = 0u;
    }

    std::uint64_t position_samples() const noexcept {
        if (wav_override && wav_override->wav.sample_rate != mixer_sample_rate) {
            return static_cast<std::uint64_t>(fractional_wav_cursor);
        }
        return sample_cursor;
    }

    float step_fade_multiplier() noexcept {
        if (fading_in) {
            if (fade_total == 0u || fade_pos >= fade_total) {
                fading_in = false;
                fade_level = 1.0f;
                return 1.0f;
            }
            const float t = static_cast<float>(fade_pos) / static_cast<float>(fade_total);
            fade_level = std::sin(t * static_cast<float>(kPi * 0.5));
            ++fade_pos;
            if (fade_pos >= fade_total) {
                fading_in = false;
            }
            return fade_level;
        }
        if (fading_out) {
            if (fade_total == 0u || fade_pos >= fade_total) {
                fade_level = 0.0f;
                return 0.0f;
            }
            const float t = static_cast<float>(fade_pos) / static_cast<float>(fade_total);
            fade_level = fade_out_start_level * std::cos(t * static_cast<float>(kPi * 0.5));
            ++fade_pos;
            return fade_level;
        }
        fade_level = 1.0f;
        return 1.0f;
    }

    bool fade_out_finished() const noexcept {
        return fading_out && (fade_total == 0u || fade_pos >= fade_total);
    }

    void render_sample(bool produce_audio, float& out_l, float& out_r) noexcept {
        const float fade_gain = step_fade_multiplier();
        out_l = 0.0f;
        out_r = 0.0f;

        if (wav_override) {
            const auto& wav = wav_override->wav;
            const std::size_t loop_start = wav_override->loop_start_sample;
            const std::size_t loop_end = wav_override->loop_end_sample;
            if (wav.sample_rate == mixer_sample_rate) {
                if (produce_audio) {
                    const std::size_t idx = static_cast<std::size_t>(sample_cursor);
                    const float g = wav_override->linear_gain * fade_gain;
                    out_l = wav.stereo_frames[idx * 2u] * g;
                    out_r = wav.stereo_frames[idx * 2u + 1u] * g;
                }
                ++sample_cursor;
                if (sample_cursor >= static_cast<std::uint64_t>(loop_end)) {
                    sample_cursor = static_cast<std::uint64_t>(loop_start);
                    ++loop_count;
                }
            } else {
                const std::size_t i0 = static_cast<std::size_t>(fractional_wav_cursor);
                const std::size_t i1 = (i0 + 1u >= loop_end) ? loop_start : (i0 + 1u);
                const float frac = static_cast<float>(fractional_wav_cursor - static_cast<double>(i0));
                if (produce_audio) {
                    const float g = wav_override->linear_gain * fade_gain;
                    const float l0 = wav.stereo_frames[i0 * 2u];
                    const float r0 = wav.stereo_frames[i0 * 2u + 1u];
                    const float l1 = wav.stereo_frames[i1 * 2u];
                    const float r1 = wav.stereo_frames[i1 * 2u + 1u];
                    out_l = (l0 + (l1 - l0) * frac) * g;
                    out_r = (r0 + (r1 - r0) * frac) * g;
                }
                const double ratio = static_cast<double>(wav.sample_rate) / static_cast<double>(mixer_sample_rate);
                const double span = static_cast<double>(loop_end - loop_start);
                fractional_wav_cursor += ratio;
                while (fractional_wav_cursor >= static_cast<double>(loop_end)) {
                    fractional_wav_cursor -= span;
                    ++loop_count;
                }
            }
            return;
        }

        if (total_samples == 0u || samples_per_step == 0u) {
            return;
        }
        if ((sample_cursor % samples_per_step) == 0u) {
            if (sample_cursor < intro_samples) {
                const std::size_t step_idx = static_cast<std::size_t>(sample_cursor / samples_per_step);
                apply_bgm_step(synth_apu, synth_seq.intro_steps[step_idx]);
            } else {
                const std::size_t step_idx = static_cast<std::size_t>((sample_cursor - intro_samples) / samples_per_step);
                apply_bgm_step(synth_apu, synth_seq.loop_steps[step_idx]);
            }
        }
        if (produce_audio) {
            constexpr float kSynthBgmTrim = 1.65f;
            float sl = 0.0f;
            float sr = 0.0f;
            synth_apu.render_sample(mixer_sample_rate, kSynthBgmTrim * fade_gain, sl, sr);
            out_l = sl;
            out_r = sr;
        }
        ++sample_cursor;
        if (sample_cursor >= total_samples) {
            sample_cursor = intro_samples;
            ++loop_count;
        }
    }
};

struct SfxVoice {
    bool active = false;
    ClassicAudioCue cue = ClassicAudioCue::menu_cursor;
    std::uint64_t birth_order = 0u;
    std::uint32_t mixer_sample_rate = 44100u;
    float pan_l = 1.0f;
    float pan_r = 1.0f;
    float gain_scale = 1.0f;

    std::shared_ptr<const LoadedAudioOverride> wav_override{};
    std::size_t wav_cursor = 0u;
    double fractional_wav_cursor = 0.0;

    SfxProgramData synth_prog{};
    NesApuEngine synth_apu{};
    std::uint64_t samples_per_frame = 735u;
    std::uint64_t sample_cursor = 0u;
    std::uint64_t total_samples = 0u;

    void start(
        ClassicAudioCue sfx_cue,
        std::uint64_t order,
        std::uint32_t sample_rate,
        float pan,
        float gain,
        std::shared_ptr<const LoadedAudioOverride> ov) {
        active = true;
        cue = sfx_cue;
        birth_order = order;
        mixer_sample_rate = sample_rate;
        // Constant-power-like stereo pan in [-1, 1] with unity center (1.0, 1.0)
        pan_l = std::clamp(1.0f - std::max(0.0f, pan), 0.0f, 1.0f);
        pan_r = std::clamp(1.0f + std::min(0.0f, pan), 0.0f, 1.0f);
        gain_scale = gain;
        wav_cursor = 0u;
        fractional_wav_cursor = 0.0;
        sample_cursor = 0u;

        if (ov) {
            wav_override = std::move(ov);
            synth_prog = {};
            synth_apu.reset();
            samples_per_frame = 0u;
            total_samples = static_cast<std::uint64_t>(wav_override->wav.frame_count);
        } else {
            wav_override.reset();
            synth_prog = build_sfx_program(sfx_cue);
            synth_apu.reset();
            samples_per_frame = static_cast<std::uint64_t>(sample_rate / 300u) *
                                static_cast<std::uint64_t>(synth_prog.frame_300ths);
            total_samples = static_cast<std::uint64_t>(synth_prog.frames.size()) * samples_per_frame;
        }
    }

    void render_sample(bool produce_audio, float& out_l, float& out_r) noexcept {
        if (!active) {
            out_l = 0.0f;
            out_r = 0.0f;
            return;
        }

        if (wav_override) {
            const auto& wav = wav_override->wav;
            if (wav.sample_rate == mixer_sample_rate) {
                if (wav_cursor >= wav.frame_count) {
                    active = false;
                    out_l = 0.0f;
                    out_r = 0.0f;
                    return;
                }
                if (produce_audio) {
                    const float g = wav_override->linear_gain * gain_scale;
                    out_l = wav.stereo_frames[wav_cursor * 2u] * g * pan_l;
                    out_r = wav.stereo_frames[wav_cursor * 2u + 1u] * g * pan_r;
                }
                ++wav_cursor;
                if (wav_cursor >= wav.frame_count) {
                    active = false;
                }
            } else {
                const std::size_t i0 = static_cast<std::size_t>(fractional_wav_cursor);
                if (i0 >= wav.frame_count) {
                    active = false;
                    out_l = 0.0f;
                    out_r = 0.0f;
                    return;
                }
                if (produce_audio) {
                    const std::size_t i1 = std::min(i0 + 1u, wav.frame_count - 1u);
                    const float frac = static_cast<float>(fractional_wav_cursor - static_cast<double>(i0));
                    const float g = wav_override->linear_gain * gain_scale;
                    const float l0 = wav.stereo_frames[i0 * 2u];
                    const float r0 = wav.stereo_frames[i0 * 2u + 1u];
                    const float l1 = wav.stereo_frames[i1 * 2u];
                    const float r1 = wav.stereo_frames[i1 * 2u + 1u];
                    out_l = (l0 + (l1 - l0) * frac) * g * pan_l;
                    out_r = (r0 + (r1 - r0) * frac) * g * pan_r;
                }
                fractional_wav_cursor += static_cast<double>(wav.sample_rate) / static_cast<double>(mixer_sample_rate);
                if (static_cast<std::size_t>(fractional_wav_cursor) >= wav.frame_count) {
                    active = false;
                }
            }
            return;
        }

        if (sample_cursor >= total_samples || samples_per_frame == 0u) {
            active = false;
            out_l = 0.0f;
            out_r = 0.0f;
            return;
        }
        if ((sample_cursor % samples_per_frame) == 0u) {
            const std::size_t frame_idx = static_cast<std::size_t>(sample_cursor / samples_per_frame);
            apply_sfx_frame(synth_apu, synth_prog.frames[frame_idx]);
        }
        if (produce_audio) {
            constexpr float kSynthSfxTrim = 1.85f;
            float sl = 0.0f;
            float sr = 0.0f;
            synth_apu.render_sample(mixer_sample_rate, kSynthSfxTrim * gain_scale, sl, sr);
            out_l = sl * pan_l;
            out_r = sr * pan_r;
        }
        ++sample_cursor;
        if (sample_cursor >= total_samples) {
            active = false;
        }
    }
};

} // namespace

// ============================================================================
// Public Catalog Helpers
// ============================================================================

std::string_view classic_audio_cue_id(ClassicAudioCue cue) {
    return kCueIds[cue_index(cue)];
}

std::optional<ClassicAudioCue> parse_classic_audio_cue(std::string_view cue_id) noexcept {
    for (std::size_t i = 0u; i < kClassicAudioCueCount; ++i) {
        if (kCueIds[i] == cue_id) {
            return kAllCues[i];
        }
    }
    return std::nullopt;
}

const std::array<ClassicAudioCue, kClassicAudioCueCount>& all_classic_audio_cues() noexcept {
    return kAllCues;
}

// ============================================================================
// Standard RIFF WAVE Decoder (PCM8, PCM16, IEEE Float32; Mono / Stereo)
// ============================================================================

DecodedWavAudio decode_wav_bytes(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < 12u) {
        throw std::invalid_argument("WAV file is truncated (smaller than 12-byte RIFF header)");
    }
    if (!tag_equals(bytes, 0u, "RIFF") || !tag_equals(bytes, 8u, "WAVE")) {
        throw std::invalid_argument("Invalid RIFF/WAVE header signature");
    }
    const std::uint32_t riff_size = read_le32(bytes, 4u);
    if (riff_size < 4u) {
        throw std::invalid_argument("Malformed RIFF chunk size in WAV header");
    }
    const std::uint64_t riff_end_u64 = static_cast<std::uint64_t>(riff_size) + 8ull;
    if (riff_end_u64 > static_cast<std::uint64_t>(bytes.size())) {
        throw std::invalid_argument("Truncated WAV payload (RIFF size exceeds buffer)");
    }
    const std::size_t riff_end = static_cast<std::size_t>(riff_end_u64);

    bool seen_fmt = false;
    bool seen_data = false;
    std::uint16_t audio_format = 0u;
    std::uint16_t channels = 0u;
    std::uint32_t sample_rate = 0u;
    std::uint16_t block_align = 0u;
    std::uint16_t bits_per_sample = 0u;
    std::size_t data_offset = 0u;
    std::size_t data_size = 0u;

    std::size_t offset = 12u;
    while (offset < riff_end) {
        if (offset + 8u > riff_end) {
            throw std::invalid_argument("Truncated RIFF subchunk header in WAV");
        }
        const std::uint32_t chunk_size = read_le32(bytes, offset + 4u);
        const std::uint64_t payload_offset_u64 = static_cast<std::uint64_t>(offset) + 8ull;
        const std::uint64_t payload_end_u64 = payload_offset_u64 + static_cast<std::uint64_t>(chunk_size);
        if (payload_end_u64 > static_cast<std::uint64_t>(riff_end)) {
            throw std::invalid_argument("Truncated RIFF subchunk payload in WAV");
        }
        const std::size_t payload_offset = static_cast<std::size_t>(payload_offset_u64);

        if (tag_equals(bytes, offset, "fmt ")) {
            if (seen_fmt) {
                throw std::invalid_argument("Duplicate fmt chunk in WAV");
            }
            if (chunk_size < 16u) {
                throw std::invalid_argument("Truncated fmt chunk in WAV");
            }
            seen_fmt = true;
            audio_format = read_le16(bytes, payload_offset);
            channels = read_le16(bytes, payload_offset + 2u);
            sample_rate = read_le32(bytes, payload_offset + 4u);
            const std::uint32_t byte_rate = read_le32(bytes, payload_offset + 8u);
            block_align = read_le16(bytes, payload_offset + 12u);
            bits_per_sample = read_le16(bytes, payload_offset + 14u);

            if (audio_format == 0xFFFEu) {
                if (chunk_size < 40u) {
                    throw std::invalid_argument("Truncated WAVE_FORMAT_EXTENSIBLE fmt chunk");
                }
                const std::uint16_t valid_bits = read_le16(bytes, payload_offset + 18u);
                if (valid_bits != 0u && valid_bits != bits_per_sample) {
                    throw std::invalid_argument("Unsupported validBitsPerSample in extensible WAV");
                }
                const std::uint16_t subfmt = read_le16(bytes, payload_offset + 24u);
                const std::uint16_t subfmt_hi = read_le16(bytes, payload_offset + 26u);
                static constexpr std::array<std::uint8_t, 12> kExpectedSubformatTail = {
                    0x00u, 0x00u, 0x10u, 0x00u, 0x80u, 0x00u,
                    0x00u, 0xAAu, 0x00u, 0x38u, 0x9Bu, 0x71u,
                };
                if (subfmt_hi != 0u ||
                    std::memcmp(&bytes[payload_offset + 28u], kExpectedSubformatTail.data(), 12u) != 0 ||
                    (subfmt != 1u && subfmt != 3u)) {
                    throw std::invalid_argument("Unsupported WAVE_FORMAT_EXTENSIBLE subformat");
                }
                audio_format = subfmt;
            }

            if (channels != 1u && channels != 2u) {
                throw std::invalid_argument("WAV channel count must be 1 (mono) or 2 (stereo)");
            }
            if (sample_rate < 8000u || sample_rate > 192000u) {
                throw std::invalid_argument("WAV sample rate outside supported 8000..192000 Hz range");
            }
            if (audio_format == 1u) {
                if (bits_per_sample != 8u && bits_per_sample != 16u) {
                    throw std::invalid_argument("PCM WAV bits per sample must be 8 or 16");
                }
            } else if (audio_format == 3u) {
                if (bits_per_sample != 32u) {
                    throw std::invalid_argument("IEEE float WAV bits per sample must be 32");
                }
            } else {
                throw std::invalid_argument("Unsupported WAV audio format (expected PCM or IEEE float)");
            }

            const std::uint16_t expected_align = static_cast<std::uint16_t>(channels * (bits_per_sample / 8u));
            if (block_align != expected_align) {
                throw std::invalid_argument("Inconsistent WAV block_align in fmt chunk");
            }
            const std::uint64_t expected_byte_rate =
                static_cast<std::uint64_t>(sample_rate) * static_cast<std::uint64_t>(expected_align);
            if (byte_rate != 0u && static_cast<std::uint64_t>(byte_rate) != expected_byte_rate) {
                throw std::invalid_argument("Inconsistent WAV byte_rate in fmt chunk");
            }
        } else if (tag_equals(bytes, offset, "data")) {
            if (seen_data) {
                throw std::invalid_argument("Duplicate data chunk in WAV");
            }
            seen_data = true;
            data_offset = payload_offset;
            data_size = static_cast<std::size_t>(chunk_size);
        }

        offset = static_cast<std::size_t>(payload_end_u64);
        if ((chunk_size & 1u) != 0u && offset < riff_end) {
            ++offset;
        }
    }

    if (!seen_fmt || !seen_data || data_size == 0u) {
        throw std::invalid_argument("WAV missing required fmt/data chunks or audio frames");
    }
    if ((data_size % static_cast<std::size_t>(block_align)) != 0u) {
        throw std::invalid_argument("Truncated trailing frame bytes in WAV data chunk");
    }

    const std::size_t frame_count = data_size / static_cast<std::size_t>(block_align);
    if (frame_count == 0u || frame_count > (kMaxWavBytes / 2u)) {
        throw std::invalid_argument("WAV frame count out of bounds");
    }

    DecodedWavAudio decoded{};
    decoded.sample_rate = sample_rate;
    decoded.source_channels = channels;
    decoded.source_bits_per_sample = bits_per_sample;
    decoded.frame_count = frame_count;
    decoded.stereo_frames.resize(frame_count * 2u);

    const std::size_t bytes_per_sample = static_cast<std::size_t>(bits_per_sample / 8u);
    auto read_sample = [&](std::size_t sample_offset) -> float {
        if (audio_format == 1u && bits_per_sample == 8u) {
            return (static_cast<float>(bytes[sample_offset]) - 128.0f) / 128.0f;
        }
        if (audio_format == 1u && bits_per_sample == 16u) {
            const std::uint16_t raw = read_le16(bytes, sample_offset);
            std::int16_t signed_val = 0;
            std::memcpy(&signed_val, &raw, sizeof(signed_val));
            return static_cast<float>(signed_val) / 32768.0f;
        }
        const std::uint32_t raw_u32 = read_le32(bytes, sample_offset);
        float val = 0.0f;
        std::memcpy(&val, &raw_u32, sizeof(val));
        if (!std::isfinite(val)) {
            throw std::invalid_argument("WAV IEEE float sample is non-finite (NaN/Inf)");
        }
        return val;
    };

    for (std::size_t frame = 0u; frame < frame_count; ++frame) {
        const std::size_t base = data_offset + frame * static_cast<std::size_t>(block_align);
        const float left = read_sample(base);
        const float right = (channels == 2u) ? read_sample(base + bytes_per_sample) : left;
        decoded.stereo_frames[frame * 2u] = left;
        decoded.stereo_frames[frame * 2u + 1u] = right;
    }

    return decoded;
}

DecodedWavAudio decode_wav_file(const std::filesystem::path& wav_path) {
    const auto bytes = read_binary_file_bounded(wav_path, kMaxWavBytes, "WAV audio file");
    return decode_wav_bytes(bytes);
}

// ============================================================================
// Audio Pack Manifest Parser & Path-Traversal Security Guard
// ============================================================================

ClassicAudioPackManifest parse_audio_pack_manifest_json(std::string_view json_text) {
    JsonParser parser(json_text);
    const JsonValue root_val = parser.parse();
    const JsonObject& root = as_object(root_val, "Audio pack manifest root");

    ClassicAudioPackManifest manifest{};
    bool seen_overrides = false;

    for (const auto& kv : root) {
        if (kv.first == "format_version") {
            const std::size_t ver = as_nonneg_size(kv.second, "format_version");
            if (ver != 1u) {
                throw std::invalid_argument("Unsupported audio pack format_version (expected 1)");
            }
            manifest.format_version = static_cast<std::uint32_t>(ver);
        } else if (kv.first == "pack_name") {
            manifest.pack_name = as_string(kv.second, "pack_name");
        } else if (kv.first == "author" || kv.first == "description") {
            (void)as_string(kv.second, kv.first.c_str());
        } else if (kv.first == "track_overrides") {
            seen_overrides = true;
            const JsonObject& overrides = as_object(kv.second, "track_overrides");
            std::array<bool, kClassicAudioCueCount> seen_cues{};
            for (const auto& ov : overrides) {
                const auto cue = parse_classic_audio_cue(ov.first);
                if (!cue.has_value()) {
                    throw std::invalid_argument("Unknown ClassicAudioCue ID in track_overrides: " + ov.first);
                }
                const std::size_t idx = cue_index(*cue);
                if (seen_cues[idx]) {
                    throw std::invalid_argument("Duplicate cue entry in track_overrides");
                }
                seen_cues[idx] = true;

                const JsonObject& entry_obj = as_object(ov.second, "track_override entry");
                ClassicAudioTrackOverrideEntry entry{};
                entry.cue = *cue;
                bool seen_path = false;

                for (const auto& field : entry_obj) {
                    if (field.first == "path") {
                        entry.relative_path = as_string(field.second, "path");
                        seen_path = true;
                    } else if (field.first == "loop_start_sample") {
                        entry.loop_start_sample = as_nonneg_size(field.second, "loop_start_sample");
                    } else if (field.first == "loop_end_sample") {
                        const std::size_t end_val = as_nonneg_size(field.second, "loop_end_sample");
                        if (end_val == 0u) {
                            throw std::invalid_argument("loop_end_sample must be greater than zero");
                        }
                        entry.loop_end_sample = end_val;
                    } else if (field.first == "gain_db") {
                        entry.gain_db = as_finite_float(field.second, "gain_db");
                        (void)db_to_linear(entry.gain_db);
                    } else {
                        throw std::invalid_argument("Unknown field in track_override entry: " + field.first);
                    }
                }

                if (!seen_path || entry.relative_path.empty()) {
                    throw std::invalid_argument("track_override entry missing required path");
                }
                if (entry.loop_end_sample.has_value() && *entry.loop_end_sample <= entry.loop_start_sample) {
                    throw std::invalid_argument("loop_end_sample must exceed loop_start_sample");
                }
                manifest.track_overrides.push_back(std::move(entry));
            }
        } else {
            throw std::invalid_argument("Unknown top-level field in audio pack manifest: " + kv.first);
        }
    }

    if (!seen_overrides) {
        throw std::invalid_argument("Audio pack manifest missing required track_overrides object");
    }
    return manifest;
}

std::filesystem::path resolve_safe_pack_relative_path(
    const std::filesystem::path& pack_root,
    std::string_view relative_path) {
    if (relative_path.empty()) {
        throw std::invalid_argument("Audio pack track path must not be empty");
    }
    if (relative_path.front() == '/' || relative_path.front() == '\\') {
        throw std::invalid_argument("Absolute or root-relative audio pack paths are forbidden");
    }
    for (const char ch : relative_path) {
        const auto uch = static_cast<unsigned char>(ch);
        if (uch < 0x20u || ch == ':') {
            throw std::invalid_argument("Forbidden control character or drive/stream ':' in audio pack path");
        }
    }

    // Validate every path segment split on both '/' and '\\'.
    std::size_t seg_start = 0u;
    while (seg_start <= relative_path.size()) {
        const std::size_t sep = relative_path.find_first_of("/\\", seg_start);
        const std::size_t seg_end = (sep == std::string_view::npos) ? relative_path.size() : sep;
        const std::string_view seg = relative_path.substr(seg_start, seg_end - seg_start);
        if (seg.empty()) {
            throw std::invalid_argument("Empty path segment or trailing slash in audio pack path");
        }
        if (seg == "." || seg == "..") {
            throw std::invalid_argument("Path traversal segment ('.' or '..') forbidden in audio pack path");
        }
        if (seg.back() == ' ' || seg.back() == '.') {
            throw std::invalid_argument("Path segment cannot end with space or '.'");
        }
        if (sep == std::string_view::npos) {
            break;
        }
        seg_start = sep + 1u;
    }

    const std::filesystem::path rel_fs = std::filesystem::u8path(std::string(relative_path));
    if (rel_fs.is_absolute() || rel_fs.has_root_name() || rel_fs.has_root_directory() || rel_fs.has_root_path()) {
        throw std::invalid_argument("Absolute or rooted audio pack path forbidden");
    }
    const std::filesystem::path norm_rel = rel_fs.lexically_normal();
    if (norm_rel.empty()) {
        throw std::invalid_argument("Normalized audio pack path is empty");
    }
    const auto first_seg = *norm_rel.begin();
    if (first_seg == ".." || first_seg == ".") {
        throw std::invalid_argument("Normalized audio pack path escapes pack root");
    }

    const std::filesystem::path effective_root = pack_root.empty() ? std::filesystem::path(".") : pack_root;
    std::error_code ec;
    const bool root_exists = std::filesystem::exists(effective_root, ec) && !ec;
    if (root_exists) {
        if (!std::filesystem::is_directory(effective_root, ec) || ec) {
            throw std::invalid_argument("Audio pack root is not a directory");
        }
        const std::filesystem::path canon_root = std::filesystem::canonical(effective_root, ec);
        if (ec) {
            throw std::invalid_argument("Unable to canonicalize audio pack root");
        }
        const std::filesystem::path joined = canon_root / norm_rel;
        const std::filesystem::path canon_target = std::filesystem::weakly_canonical(joined, ec);
        if (ec) {
            throw std::invalid_argument("Unable to canonicalize audio pack target path");
        }

        auto root_it = canon_root.begin();
        auto target_it = canon_target.begin();
        while (root_it != canon_root.end()) {
            if (target_it == canon_target.end() || *root_it != *target_it) {
                throw std::invalid_argument("Audio pack target escapes pack root directory");
            }
            ++root_it;
            ++target_it;
        }
        if (target_it == canon_target.end()) {
            throw std::invalid_argument("Audio pack target must point to a file inside pack root");
        }
        return canon_target;
    }

    return effective_root / norm_rel;
}

// ============================================================================
// ClassicAudioMixer Implementation
// ============================================================================

struct ClassicAudioMixer::Impl {
    ClassicAudioConfig config{};
    std::array<std::shared_ptr<const LoadedAudioOverride>, kClassicAudioCueCount> overrides{};
    std::optional<ClassicAudioPackInfo> pack_info{};

    std::optional<BgmStream> active_bgm{};
    std::optional<BgmStream> outgoing_bgm{};
    std::vector<SfxVoice> sfx_voices{};
    std::uint64_t next_sfx_order = 1u;

    explicit Impl(const ClassicAudioConfig& cfg) : config(cfg) {
        validate_sample_rate(config.sample_rate);
        validate_unit_volume(config.master_volume, "master_volume");
        validate_unit_volume(config.bgm_volume, "bgm_volume");
        validate_unit_volume(config.sfx_volume, "sfx_volume");
        if (config.max_sfx_polyphony == 0u || config.max_sfx_polyphony > 64u) {
            throw std::invalid_argument("max_sfx_polyphony must be in [1, 64]");
        }
        sfx_voices.resize(config.max_sfx_polyphony);
    }

    void bind_bgm_stream(BgmStream& stream, ClassicAudioCue track) const {
        const auto& ov = overrides[cue_index(track)];
        if (ov) {
            stream.init_wav(track, config.sample_rate, ov);
        } else {
            stream.init_synth(track, config.sample_rate);
        }
    }

    std::uint64_t ms_to_samples(std::uint32_t ms) const noexcept {
        if (ms == 0u) {
            return 0u;
        }
        const std::uint64_t num = static_cast<std::uint64_t>(config.sample_rate) * static_cast<std::uint64_t>(ms);
        return std::max<std::uint64_t>(1u, (num + 500ull) / 1000ull);
    }

    void reset_playback() noexcept {
        active_bgm.reset();
        outgoing_bgm.reset();
        for (auto& voice : sfx_voices) {
            voice = SfxVoice{};
        }
        next_sfx_order = 1u;
    }
};

ClassicAudioMixer::ClassicAudioMixer(const ClassicAudioConfig& config)
    : impl_(std::make_unique<Impl>(config)) {}

ClassicAudioMixer::~ClassicAudioMixer() = default;
ClassicAudioMixer::ClassicAudioMixer(ClassicAudioMixer&&) noexcept = default;
ClassicAudioMixer& ClassicAudioMixer::operator=(ClassicAudioMixer&&) noexcept = default;

const ClassicAudioConfig& ClassicAudioMixer::config() const noexcept {
    return impl_->config;
}

std::uint32_t ClassicAudioMixer::sample_rate() const noexcept {
    return impl_->config.sample_rate;
}

void ClassicAudioMixer::set_master_volume(float volume) {
    impl_->config.master_volume = validate_unit_volume(volume, "master_volume");
}

void ClassicAudioMixer::set_bgm_volume(float volume) {
    impl_->config.bgm_volume = validate_unit_volume(volume, "bgm_volume");
}

void ClassicAudioMixer::set_sfx_volume(float volume) {
    impl_->config.sfx_volume = validate_unit_volume(volume, "sfx_volume");
}

void ClassicAudioMixer::set_muted(bool muted) noexcept {
    impl_->config.muted = muted;
}

void ClassicAudioMixer::set_headless_silent(bool headless_silent) noexcept {
    impl_->config.headless_silent = headless_silent;
}

float ClassicAudioMixer::master_volume() const noexcept {
    return impl_->config.master_volume;
}

float ClassicAudioMixer::bgm_volume() const noexcept {
    return impl_->config.bgm_volume;
}

float ClassicAudioMixer::sfx_volume() const noexcept {
    return impl_->config.sfx_volume;
}

bool ClassicAudioMixer::is_muted() const noexcept {
    return impl_->config.muted;
}

bool ClassicAudioMixer::is_headless_silent() const noexcept {
    return impl_->config.headless_silent;
}

void ClassicAudioMixer::load_audio_pack(const std::filesystem::path& manifest_json_path) {
    std::error_code ec;
    const std::filesystem::path canon_manifest = std::filesystem::canonical(manifest_json_path, ec);
    if (ec || !std::filesystem::is_regular_file(canon_manifest, ec) || ec) {
        throw std::invalid_argument("Audio pack manifest path does not exist or is not a regular file");
    }
    const std::filesystem::path pack_root = canon_manifest.parent_path();
    const auto manifest_bytes = read_binary_file_bounded(canon_manifest, kMaxManifestBytes, "audio pack manifest");
    const std::string json_text(reinterpret_cast<const char*>(manifest_bytes.data()), manifest_bytes.size());
    const ClassicAudioPackManifest parsed = parse_audio_pack_manifest_json(json_text);

    // Stage all overrides before touching impl_ (strict atomic load).
    std::array<std::shared_ptr<const LoadedAudioOverride>, kClassicAudioCueCount> next_overrides{};
    std::vector<ClassicAudioCue> overridden_cues;
    overridden_cues.reserve(parsed.track_overrides.size());

    for (const auto& entry : parsed.track_overrides) {
        const std::filesystem::path safe_wav_path = resolve_safe_pack_relative_path(pack_root, entry.relative_path);
        const std::filesystem::path canon_wav = std::filesystem::canonical(safe_wav_path, ec);
        if (ec || !std::filesystem::is_regular_file(canon_wav, ec) || ec) {
            throw std::invalid_argument("Audio pack WAV file does not exist: " + entry.relative_path);
        }
        DecodedWavAudio wav = decode_wav_file(canon_wav);
        const std::size_t end_sample = entry.loop_end_sample.value_or(wav.frame_count);
        if (entry.loop_start_sample >= wav.frame_count) {
            throw std::invalid_argument("loop_start_sample exceeds decoded WAV frame count");
        }
        if (end_sample <= entry.loop_start_sample || end_sample > wav.frame_count) {
            throw std::invalid_argument("loop_end_sample is out of decoded WAV frame bounds");
        }

        auto loaded = std::make_shared<LoadedAudioOverride>();
        loaded->cue = entry.cue;
        loaded->wav = std::move(wav);
        loaded->loop_start_sample = entry.loop_start_sample;
        loaded->loop_end_sample = end_sample;
        loaded->gain_db = entry.gain_db;
        loaded->linear_gain = db_to_linear(entry.gain_db);

        next_overrides[cue_index(entry.cue)] = std::move(loaded);
        overridden_cues.push_back(entry.cue);
    }

    ClassicAudioPackInfo info{};
    info.pack_name = parsed.pack_name;
    info.manifest_path = canon_manifest;
    info.overridden_cues = std::move(overridden_cues);

    // Commit atomically.
    impl_->overrides = std::move(next_overrides);
    impl_->pack_info = std::move(info);
    if (impl_->active_bgm.has_value()) {
        const ClassicAudioCue active_cue = impl_->active_bgm->cue;
        impl_->bind_bgm_stream(*impl_->active_bgm, active_cue);
    }
}

void ClassicAudioMixer::load_audio_pack_from_directory(const std::filesystem::path& pack_directory) {
    std::error_code ec;
    if (!std::filesystem::exists(pack_directory, ec) || !std::filesystem::is_directory(pack_directory, ec) || ec) {
        throw std::invalid_argument("Audio pack directory does not exist");
    }
    const std::filesystem::path primary = pack_directory / "audio_pack.json";
    if (std::filesystem::exists(primary, ec) && !ec) {
        load_audio_pack(primary);
        return;
    }
    const std::filesystem::path secondary = pack_directory / "audio_manifest.json";
    if (std::filesystem::exists(secondary, ec) && !ec) {
        load_audio_pack(secondary);
        return;
    }
    const std::filesystem::path fallback = pack_directory / "manifest.json";
    if (std::filesystem::exists(fallback, ec) && !ec) {
        load_audio_pack(fallback);
        return;
    }
    throw std::invalid_argument(
        "Audio pack directory lacks audio_pack.json, audio_manifest.json, or manifest.json");
}

void ClassicAudioMixer::clear_audio_pack() noexcept {
    for (auto& ov : impl_->overrides) {
        ov.reset();
    }
    impl_->pack_info.reset();
    if (impl_->active_bgm.has_value()) {
        const ClassicAudioCue active_cue = impl_->active_bgm->cue;
        impl_->bind_bgm_stream(*impl_->active_bgm, active_cue);
    }
}

bool ClassicAudioMixer::has_override(ClassicAudioCue cue) const noexcept {
    const auto idx = static_cast<std::size_t>(cue);
    if (idx >= kClassicAudioCueCount) {
        return false;
    }
    return impl_->overrides[idx] != nullptr;
}

std::optional<ClassicAudioPackInfo> ClassicAudioMixer::loaded_pack_info() const {
    return impl_->pack_info;
}

ClassicAudioTrackInfo ClassicAudioMixer::track_info(ClassicAudioCue cue) const {
    const std::size_t idx = cue_index(cue);
    ClassicAudioTrackInfo info{};
    info.cue = cue;
    const auto& ov = impl_->overrides[idx];
    if (ov) {
        info.source = ClassicAudioSourceKind::external_wav;
        info.sample_rate = ov->wav.sample_rate;
        info.total_samples = static_cast<std::uint64_t>(ov->wav.frame_count);
        info.loop_start_sample = static_cast<std::uint64_t>(ov->loop_start_sample);
        info.loop_end_sample = static_cast<std::uint64_t>(ov->loop_end_sample);
        info.gain_db = ov->gain_db;
        return info;
    }

    info.source = ClassicAudioSourceKind::builtin_apu_synth;
    info.sample_rate = impl_->config.sample_rate;
    info.gain_db = 0.0f;
    const std::uint64_t unit = static_cast<std::uint64_t>(impl_->config.sample_rate / 300u);
    if (is_bgm_audio_cue(cue)) {
        const auto seq = build_bgm_sequence(cue);
        const std::uint64_t sps = unit * static_cast<std::uint64_t>(seq.step_300ths);
        info.loop_start_sample = static_cast<std::uint64_t>(seq.intro_steps.size()) * sps;
        info.total_samples = (static_cast<std::uint64_t>(seq.intro_steps.size()) +
                              static_cast<std::uint64_t>(seq.loop_steps.size())) *
                             sps;
        info.loop_end_sample = info.total_samples;
    } else {
        const auto prog = build_sfx_program(cue);
        const std::uint64_t spf = unit * static_cast<std::uint64_t>(prog.frame_300ths);
        info.total_samples = static_cast<std::uint64_t>(prog.frames.size()) * spf;
        info.loop_start_sample = 0u;
        info.loop_end_sample = info.total_samples;
    }
    return info;
}

void ClassicAudioMixer::play_bgm(ClassicAudioCue bgm_track, std::uint32_t crossfade_ms) {
    if (!is_bgm_audio_cue(bgm_track)) {
        throw std::invalid_argument("play_bgm requires a BGM cue");
    }
    if (impl_->active_bgm.has_value() && impl_->active_bgm->cue == bgm_track && !impl_->active_bgm->fading_out) {
        return;
    }

    BgmStream next{};
    impl_->bind_bgm_stream(next, bgm_track);

    const std::uint64_t fade_samples = impl_->ms_to_samples(crossfade_ms);
    if (fade_samples > 0u && impl_->active_bgm.has_value()) {
        BgmStream outgoing = std::move(*impl_->active_bgm);
        outgoing.fading_in = false;
        outgoing.fading_out = true;
        outgoing.fade_out_start_level = outgoing.fade_level;
        outgoing.fade_pos = 0u;
        outgoing.fade_total = fade_samples;
        impl_->outgoing_bgm = std::move(outgoing);

        next.fading_in = true;
        next.fading_out = false;
        next.fade_level = 0.0f;
        next.fade_pos = 0u;
        next.fade_total = fade_samples;
    } else {
        impl_->outgoing_bgm.reset();
        next.fading_in = false;
        next.fading_out = false;
        next.fade_level = 1.0f;
    }

    impl_->active_bgm = std::move(next);
}

void ClassicAudioMixer::stop_bgm(std::uint32_t fade_out_ms) {
    if (!impl_->active_bgm.has_value()) {
        if (fade_out_ms == 0u) {
            impl_->outgoing_bgm.reset();
        }
        return;
    }
    const std::uint64_t fade_samples = impl_->ms_to_samples(fade_out_ms);
    if (fade_samples == 0u) {
        impl_->active_bgm.reset();
        impl_->outgoing_bgm.reset();
        return;
    }
    BgmStream outgoing = std::move(*impl_->active_bgm);
    outgoing.fading_in = false;
    outgoing.fading_out = true;
    outgoing.fade_out_start_level = outgoing.fade_level;
    outgoing.fade_pos = 0u;
    outgoing.fade_total = fade_samples;
    impl_->outgoing_bgm = std::move(outgoing);
    impl_->active_bgm.reset();
}

std::optional<ClassicAudioCue> ClassicAudioMixer::current_bgm() const noexcept {
    if (!impl_->active_bgm.has_value()) {
        return std::nullopt;
    }
    return impl_->active_bgm->cue;
}

bool ClassicAudioMixer::is_bgm_crossfading() const noexcept {
    return impl_->outgoing_bgm.has_value();
}

std::uint64_t ClassicAudioMixer::bgm_position_samples() const noexcept {
    if (!impl_->active_bgm.has_value()) {
        return 0u;
    }
    return impl_->active_bgm->position_samples();
}

std::uint64_t ClassicAudioMixer::bgm_loop_count() const noexcept {
    if (!impl_->active_bgm.has_value()) {
        return 0u;
    }
    return impl_->active_bgm->loop_count;
}

void ClassicAudioMixer::play_sfx(ClassicAudioCue sfx_cue, float pan, float gain_scale) {
    if (!is_sfx_audio_cue(sfx_cue)) {
        throw std::invalid_argument("play_sfx requires an SFX cue");
    }
    if (!std::isfinite(pan) || pan < -1.0f || pan > 1.0f) {
        throw std::invalid_argument("SFX pan must be finite and in [-1.0, +1.0]");
    }
    if (!std::isfinite(gain_scale) || gain_scale < 0.0f || gain_scale > 2.0f) {
        throw std::invalid_argument("SFX gain_scale must be finite and in [0.0, 2.0]");
    }

    std::size_t target_idx = impl_->sfx_voices.size();
    std::uint64_t oldest_order = std::numeric_limits<std::uint64_t>::max();
    std::size_t oldest_idx = 0u;

    for (std::size_t i = 0u; i < impl_->sfx_voices.size(); ++i) {
        if (!impl_->sfx_voices[i].active) {
            target_idx = i;
            break;
        }
        if (impl_->sfx_voices[i].birth_order < oldest_order) {
            oldest_order = impl_->sfx_voices[i].birth_order;
            oldest_idx = i;
        }
    }
    if (target_idx == impl_->sfx_voices.size()) {
        target_idx = oldest_idx;
    }

    const auto& ov = impl_->overrides[cue_index(sfx_cue)];
    impl_->sfx_voices[target_idx].start(
        sfx_cue,
        impl_->next_sfx_order++,
        impl_->config.sample_rate,
        pan,
        gain_scale,
        ov);
}

void ClassicAudioMixer::stop_all_sfx() noexcept {
    for (auto& voice : impl_->sfx_voices) {
        voice.active = false;
    }
}

std::size_t ClassicAudioMixer::active_sfx_count() const noexcept {
    std::size_t count = 0u;
    for (const auto& voice : impl_->sfx_voices) {
        if (voice.active) {
            ++count;
        }
    }
    return count;
}

void ClassicAudioMixer::reset() noexcept {
    impl_->reset_playback();
}

void ClassicAudioMixer::render_frames(std::int16_t* interleaved_stereo_out, std::size_t frame_count) {
    if (frame_count == 0u) {
        return;
    }
    if (interleaved_stereo_out == nullptr) {
        throw std::invalid_argument("render_frames requires non-null output buffer when frame_count > 0");
    }

    const bool produce_audio = !impl_->config.headless_silent &&
                               !impl_->config.muted &&
                               impl_->config.master_volume > 0.0f;
    const float master = impl_->config.master_volume;
    const float bgm_gain = impl_->config.bgm_volume;
    const float sfx_gain = impl_->config.sfx_volume;

    for (std::size_t frame = 0u; frame < frame_count; ++frame) {
        float mix_l = 0.0f;
        float mix_r = 0.0f;

        if (impl_->outgoing_bgm.has_value()) {
            float ol = 0.0f;
            float or_ = 0.0f;
            impl_->outgoing_bgm->render_sample(produce_audio && bgm_gain > 0.0f, ol, or_);
            mix_l += ol * bgm_gain;
            mix_r += or_ * bgm_gain;
            if (impl_->outgoing_bgm->fade_out_finished()) {
                impl_->outgoing_bgm.reset();
            }
        }

        if (impl_->active_bgm.has_value()) {
            float bl = 0.0f;
            float br = 0.0f;
            impl_->active_bgm->render_sample(produce_audio && bgm_gain > 0.0f, bl, br);
            mix_l += bl * bgm_gain;
            mix_r += br * bgm_gain;
        }

        const bool compute_sfx = produce_audio && sfx_gain > 0.0f;
        for (auto& voice : impl_->sfx_voices) {
            if (!voice.active) {
                continue;
            }
            float sl = 0.0f;
            float sr = 0.0f;
            voice.render_sample(compute_sfx, sl, sr);
            mix_l += sl * sfx_gain;
            mix_r += sr * sfx_gain;
        }

        if (!produce_audio) {
            interleaved_stereo_out[frame * 2u] = 0;
            interleaved_stereo_out[frame * 2u + 1u] = 0;
            continue;
        }

        const float final_l = mix_l * master;
        const float final_r = mix_r * master;
        const long pcm_l = std::clamp(std::lround(static_cast<double>(final_l) * 32768.0), -32768L, 32767L);
        const long pcm_r = std::clamp(std::lround(static_cast<double>(final_r) * 32768.0), -32768L, 32767L);
        interleaved_stereo_out[frame * 2u] = static_cast<std::int16_t>(pcm_l);
        interleaved_stereo_out[frame * 2u + 1u] = static_cast<std::int16_t>(pcm_r);
    }
}

std::vector<std::int16_t> ClassicAudioMixer::render_frames(std::size_t frame_count) {
    std::vector<std::int16_t> out(frame_count * 2u, 0);
    if (frame_count > 0u) {
        render_frames(out.data(), frame_count);
    }
    return out;
}

struct ClassicAudioPackSelfCheckAccess {
    static void clone_pack_into(const ClassicAudioMixer& src, ClassicAudioMixer& dst) {
        dst.impl_->overrides = src.impl_->overrides;
        dst.impl_->pack_info = src.impl_->pack_info;
    }
};

ClassicAudioPackSelfCheckReport run_classic_audio_pack_self_check(
    const ClassicAudioMixer& mixer,
    std::size_t test_frames) {
    ClassicAudioPackSelfCheckReport rep{};
    rep.sample_rate = mixer.sample_rate();
    if (const auto info = mixer.loaded_pack_info()) {
        rep.pack_name = info->pack_name;
    }

    for (const ClassicAudioCue cue : all_classic_audio_cues()) {
        ++rep.total_cue_count;
        if (is_bgm_audio_cue(cue)) {
            ++rep.bgm_cue_count;
        } else {
            ++rep.sfx_cue_count;
        }
        const ClassicAudioTrackInfo ti = mixer.track_info(cue);
        if (ti.source == ClassicAudioSourceKind::external_wav) {
            ++rep.custom_wav_cue_count;
        } else {
            ++rep.synth_fallback_cue_count;
        }
        if (ti.total_samples == 0u || ti.loop_end_sample > ti.total_samples) {
            ++rep.unresolved_cue_count;
        }
    }

    const std::size_t effective_frames = std::max<std::size_t>(test_frames, 64u);
    auto run_probe = [&](std::uint64_t& out_digest, std::uint16_t& out_peak, bool& out_peak_ok) {
        ClassicAudioConfig cfg = mixer.config();
        cfg.muted = false;
        cfg.headless_silent = false;
        cfg.master_volume = 1.0f;
        cfg.bgm_volume = 1.0f;
        cfg.sfx_volume = 1.0f;
        ClassicAudioMixer probe(cfg);
        ClassicAudioPackSelfCheckAccess::clone_pack_into(mixer, probe);
        probe.play_bgm(ClassicAudioCue::home_possession_bgm, 0u);
        probe.play_sfx(ClassicAudioCue::referee_whistle_short, 0.0f, 1.0f);
        probe.play_sfx(ClassicAudioCue::ball_kick_shot, 0.0f, 1.0f);
        probe.play_sfx(ClassicAudioCue::crowd_goal_cheer, 0.0f, 1.0f);
        const std::vector<std::int16_t> pcm = probe.render_frames(effective_frames);

        std::uint64_t h = 14695981039346656037ULL;
        std::uint16_t peak = 0u;
        bool peak_ok = !pcm.empty();
        for (const std::int16_t s : pcm) {
            const std::uint16_t u = static_cast<std::uint16_t>(s);
            h ^= static_cast<std::uint64_t>(u & 0xFFu);
            h *= 1099511628211ULL;
            h ^= static_cast<std::uint64_t>((u >> 8u) & 0xFFu);
            h *= 1099511628211ULL;
            const std::int32_t abs_v = s < 0 ? -static_cast<std::int32_t>(s) : static_cast<std::int32_t>(s);
            if (abs_v > 32767) {
                peak_ok = false;
            }
            const std::uint16_t clamped_abs = static_cast<std::uint16_t>(std::min<std::int32_t>(abs_v, 32767));
            if (clamped_abs > peak) {
                peak = clamped_abs;
            }
        }
        out_digest = h;
        out_peak = peak;
        out_peak_ok = peak_ok && peak > 0u;
    };

    std::uint64_t digest_a = 0u;
    std::uint64_t digest_b = 0u;
    std::uint16_t peak_a = 0u;
    std::uint16_t peak_b = 0u;
    bool peak_ok_a = false;
    bool peak_ok_b = false;
    run_probe(digest_a, peak_a, peak_ok_a);
    run_probe(digest_b, peak_b, peak_ok_b);

    rep.pcm_digest = digest_a;
    rep.peak_pcm_abs = peak_a;
    rep.peak_limit_valid = peak_ok_a && peak_ok_b;
    rep.deterministic_pcm_match = (digest_a == digest_b) && (peak_a == peak_b);
    return rep;
}

std::string format_classic_audio_pack_self_check_json(
    const ClassicAudioPackSelfCheckReport& report) {
    auto hex64 = [](std::uint64_t v) {
        static constexpr char kHex[] = "0123456789abcdef";
        std::string s(16u, '0');
        for (int i = 15; i >= 0; --i) {
            s[static_cast<std::size_t>(i)] = kHex[v & 0xFu];
            v >>= 4u;
        }
        return s;
    };
    auto escape_json = [](std::string_view text) {
        std::string out;
        out.reserve(text.size());
        for (const char c : text) {
            if (c == '\\') out += "\\\\";
            else if (c == '"') out += "\\\"";
            else if (static_cast<unsigned char>(c) >= 0x20u) out.push_back(c);
        }
        return out;
    };
    std::string out = "{\"total_cue_count\":" + std::to_string(report.total_cue_count);
    out += ",\"bgm_cue_count\":" + std::to_string(report.bgm_cue_count);
    out += ",\"sfx_cue_count\":" + std::to_string(report.sfx_cue_count);
    out += ",\"custom_wav_cue_count\":" + std::to_string(report.custom_wav_cue_count);
    out += ",\"synth_fallback_cue_count\":" + std::to_string(report.synth_fallback_cue_count);
    out += ",\"unresolved_cue_count\":" + std::to_string(report.unresolved_cue_count);
    out += ",\"sample_rate\":" + std::to_string(report.sample_rate);
    out += ",\"peak_pcm_abs\":" + std::to_string(report.peak_pcm_abs);
    out += ",\"peak_limit_valid\":";
    out += report.peak_limit_valid ? "true" : "false";
    out += ",\"deterministic_pcm_match\":";
    out += report.deterministic_pcm_match ? "true" : "false";
    out += ",\"pcm_digest\":\"" + hex64(report.pcm_digest) + "\"";
    out += ",\"pack_name\":\"" + escape_json(report.pack_name) + "\"";
    out += "}";
    return out;
}

} // namespace captain
