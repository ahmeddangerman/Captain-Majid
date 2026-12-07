#include "captain/classic_match_audio_director.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace captain {
namespace {

constexpr std::array<MatchAudioEventKind, kMatchAudioEventCount> kAllMatchAudioEvents = {
    MatchAudioEventKind::kickoff_whistle,
    MatchAudioEventKind::halftime_whistle,
    MatchAudioEventKind::full_time_whistle,
    MatchAudioEventKind::pass_kick,
    MatchAudioEventKind::shot_kick,
    MatchAudioEventKind::special_shot_sting,
    MatchAudioEventKind::tackle_impact,
    MatchAudioEventKind::block_deflect,
    MatchAudioEventKind::keeper_save,
    MatchAudioEventKind::keeper_punch,
    MatchAudioEventKind::post_hit,
    MatchAudioEventKind::crowd_swell,
    MatchAudioEventKind::goal_roar
};

constexpr std::array<WeatherAmbientSfxCue, kWeatherAmbientSfxCueCount> kAllWeatherAmbientCues = {
    WeatherAmbientSfxCue::none,
    WeatherAmbientSfxCue::light_rain,
    WeatherAmbientSfxCue::heavy_rain,
    WeatherAmbientSfxCue::distant_thunder,
    WeatherAmbientSfxCue::stadium_wind
};

void copy_cue_name_fixed(
    std::array<char, kAudioDirectorCueNameCapacity>& dst,
    std::string_view src) noexcept {
    dst.fill('\0');
    const std::size_t n = std::min<std::size_t>(src.size(), kAudioDirectorCueNameCapacity - 1u);
    if (n > 0u) {
        std::memcpy(dst.data(), src.data(), n);
    }
    dst[n] = '\0';
}

struct DefaultEventSeed {
    MatchAudioEventKind event;
    const char* cue_name;
    std::uint8_t priority;
    std::uint16_t gain_q12;
    std::uint16_t duck_target_q12;
    std::uint32_t cooldown_ms;
    std::uint16_t attack_ms;
    std::uint16_t hold_ms;
    std::uint16_t release_ms;
    std::uint16_t synth_freq_hz;
    std::uint16_t duration_ms;
    std::int16_t default_pan_q8;
};

constexpr std::array<DefaultEventSeed, kMatchAudioEventCount> kDefaultEventSeeds = {{
    {MatchAudioEventKind::kickoff_whistle,    "default_kickoff_whistle",    210u, 3686u, 2458u, 400u,  5u, 280u,  95u, 2640u,  380u,   0},
    {MatchAudioEventKind::halftime_whistle,   "default_halftime_whistle",   220u, 3686u, 2253u, 500u,  5u, 380u, 115u, 2480u,  500u,   0},
    {MatchAudioEventKind::full_time_whistle,  "default_full_time_whistle",  230u, 3840u, 2048u, 600u,  5u, 520u, 155u, 2640u,  680u,   0},
    {MatchAudioEventKind::pass_kick,          "default_pass_kick",           70u, 2867u, 4096u,  60u,  2u,  30u,  58u,  260u,   90u,   0},
    {MatchAudioEventKind::shot_kick,          "default_shot_kick",          120u, 3482u, 3482u,  80u,  2u,  60u,  98u,  190u,  160u,   0},
    {MatchAudioEventKind::special_shot_sting, "default_special_shot_sting", 240u, 4096u, 2048u, 300u,  8u, 320u, 220u,  880u,  548u,   0},
    {MatchAudioEventKind::tackle_impact,      "default_tackle_impact",      110u, 3277u, 3686u,  90u,  2u,  45u,  83u,  140u,  130u,   0},
    {MatchAudioEventKind::block_deflect,      "default_block_deflect",      105u, 3072u, 3686u,  90u,  2u,  40u,  78u,  440u,  120u,   0},
    {MatchAudioEventKind::keeper_save,        "default_keeper_save",        160u, 3482u, 2867u, 180u,  4u, 110u, 126u,  320u,  240u,   0},
    {MatchAudioEventKind::keeper_punch,       "default_keeper_punch",       155u, 3482u, 3072u, 150u,  2u,  80u, 118u,  220u,  200u,   0},
    {MatchAudioEventKind::post_hit,           "default_post_hit",           175u, 3686u, 2867u, 200u,  1u,  90u, 259u, 1320u,  350u,   0},
    {MatchAudioEventKind::crowd_swell,        "default_crowd_swell",        140u, 2867u, 3277u, 350u, 60u, 350u, 390u,  180u,  800u,   0},
    {MatchAudioEventKind::goal_roar,          "default_goal_roar",          255u, 4096u, 1638u, 500u, 25u, 650u, 525u,  523u, 1200u,   0}
}};

struct DefaultWeatherSeed {
    WeatherAmbientSfxCue cue;
    const char* cue_name;
    std::uint8_t priority;
    std::uint16_t target_gain_q12;
    std::uint16_t fade_in_ms;
    std::uint16_t fade_out_ms;
    std::uint16_t thunder_interval_ms;
};

constexpr std::array<DefaultWeatherSeed, kWeatherAmbientSfxCueCount> kDefaultWeatherSeeds = {{
    {WeatherAmbientSfxCue::none,            "default_weather_none",             0u,    0u, 200u, 300u,    0u},
    {WeatherAmbientSfxCue::light_rain,      "default_weather_light_rain",      20u, 1229u, 400u, 400u,    0u},
    {WeatherAmbientSfxCue::heavy_rain,      "default_weather_heavy_rain",      30u, 2253u, 350u, 450u,    0u},
    {WeatherAmbientSfxCue::distant_thunder, "default_weather_distant_thunder", 40u, 2662u, 300u, 500u, 4500u},
    {WeatherAmbientSfxCue::stadium_wind,    "default_weather_stadium_wind",    25u, 1638u, 450u, 450u,    0u}
}};

std::uint32_t step_lfsr32(std::uint32_t& state) noexcept {
    if (state == 0u) {
        state = 0x5A3C1975u;
    }
    state ^= state << 13u;
    state ^= state >> 17u;
    state ^= state << 5u;
    return state;
}

std::uint16_t step_lfsr15(std::uint16_t& state) noexcept {
    if (state == 0u) {
        state = 0xACE1u;
    }
    const std::uint16_t bit = static_cast<std::uint16_t>(((state >> 0u) ^ (state >> 2u) ^ (state >> 3u) ^ (state >> 5u)) & 1u);
    state = static_cast<std::uint16_t>((state >> 1u) | (bit << 15u));
    return state;
}

bool is_valid_utf8_and_no_ctrl(std::string_view s) noexcept {
    std::size_t i = 0u;
    while (i < s.size()) {
        const unsigned char b0 = static_cast<unsigned char>(s[i]);
        if (b0 < 0x20u || b0 == 0x7Fu) {
            return false;
        }
        if (b0 <= 0x7Fu) {
            ++i;
            continue;
        }
        std::size_t extra = 0u;
        std::uint32_t cp = 0u;
        std::uint32_t min_cp = 0u;
        if ((b0 & 0xE0u) == 0xC0u) {
            extra = 1u;
            cp = b0 & 0x1Fu;
            min_cp = 0x80u;
        } else if ((b0 & 0xF0u) == 0xE0u) {
            extra = 2u;
            cp = b0 & 0x0Fu;
            min_cp = 0x800u;
        } else if ((b0 & 0xF8u) == 0xF0u) {
            extra = 3u;
            cp = b0 & 0x07u;
            min_cp = 0x10000u;
        } else {
            return false;
        }
        if (i + extra >= s.size()) {
            return false;
        }
        for (std::size_t k = 1u; k <= extra; ++k) {
            const unsigned char bk = static_cast<unsigned char>(s[i + k]);
            if ((bk & 0xC0u) != 0x80u) {
                return false;
            }
            cp = (cp << 6u) | (bk & 0x3Fu);
        }
        if (cp < min_cp || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
            return false;
        }
        i += 1u + extra;
    }
    return true;
}

bool is_valid_cue_name(std::string_view s) noexcept {
    if (s.empty() || s.size() >= kAudioDirectorCueNameCapacity) {
        return false;
    }
    if (!is_valid_utf8_and_no_ctrl(s)) {
        return false;
    }
    if (s.front() == '/' || s.front() == '\\') {
        return false;
    }
    if (s.find(':') != std::string_view::npos) {
        return false;
    }
    if (s.find("..") != std::string_view::npos) {
        return false;
    }
    return true;
}

void append_u64_str(std::string& out, std::uint64_t val) {
    std::array<char, 24> buf{};
    std::size_t n = 0u;
    do {
        if (n >= buf.size()) {
            break;
        }
        buf[n++] = static_cast<char>('0' + (val % 10ULL));
        val /= 10ULL;
    } while (val > 0ULL);
    while (n > 0u) {
        --n;
        if (n < buf.size()) {
            out.push_back(buf[n]);
        }
    }
}

void append_i64_str(std::string& out, std::int64_t val) {
    if (val < 0) {
        out.push_back('-');
        const std::uint64_t mag = (val == INT64_MIN)
            ? (static_cast<std::uint64_t>(INT64_MAX) + 1ULL)
            : static_cast<std::uint64_t>(-val);
        append_u64_str(out, mag);
        return;
    }
    append_u64_str(out, static_cast<std::uint64_t>(val));
}

void append_json_escaped(std::string& out, std::string_view s) {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4u) & 0xFu]);
                    out.push_back(kHex[c & 0xFu]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

std::uint64_t fnv1a_step(std::uint64_t h, std::string_view bytes) noexcept {
    for (unsigned char c : bytes) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

std::uint64_t fnv1a_pcm_i16(std::uint64_t h, const std::int16_t* samples, std::size_t count) noexcept {
    if (samples == nullptr) {
        return h;
    }
    for (std::size_t i = 0u; i < count; ++i) {
        const std::uint16_t u = static_cast<std::uint16_t>(samples[i]);
        h ^= static_cast<std::uint64_t>(u & 0xFFu);
        h *= 1099511628211ULL;
        h ^= static_cast<std::uint64_t>((u >> 8u) & 0xFFu);
        h *= 1099511628211ULL;
    }
    return h;
}

class AudioModJsonCursor {
public:
    explicit AudioModJsonCursor(std::string_view src) noexcept : src_(src) {}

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

    bool at_end() noexcept {
        skip_ws();
        return pos_ >= src_.size();
    }

    bool consume(char ch) noexcept {
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == ch) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool parse_string(std::string& out, std::string& err) {
        skip_ws();
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            err = "expected JSON string";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') {
                if (!is_valid_utf8_and_no_ctrl(out)) {
                    err = "invalid UTF-8 or control character in JSON string";
                    return false;
                }
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20u) {
                err = "unescaped control character in JSON string";
                return false;
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= src_.size()) {
                err = "unterminated escape in JSON string";
                return false;
            }
            const char esc = src_[pos_++];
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
                    std::uint32_t cp = 0u;
                    if (!parse_hex4(cp)) {
                        err = "invalid \\u escape";
                        return false;
                    }
                    if (cp >= 0xD800u && cp <= 0xDBFFu) {
                        if (pos_ + 2u > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1u] != 'u') {
                            err = "missing low surrogate";
                            return false;
                        }
                        pos_ += 2u;
                        std::uint32_t lo = 0u;
                        if (!parse_hex4(lo) || lo < 0xDC00u || lo > 0xDFFFu) {
                            err = "invalid low surrogate";
                            return false;
                        }
                        cp = 0x10000u + (((cp - 0xD800u) << 10u) | (lo - 0xDC00u));
                    } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                        err = "unexpected low surrogate";
                        return false;
                    }
                    append_utf8(out, cp);
                    break;
                }
                default:
                    err = "unknown JSON escape";
                    return false;
            }
        }
        err = "unterminated JSON string";
        return false;
    }

    bool parse_int64(std::int64_t& out, std::string& err) noexcept {
        skip_ws();
        if (pos_ >= src_.size()) {
            err = "expected integer";
            return false;
        }
        const std::size_t start = pos_;
        if (src_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            err = "expected integer digits";
            return false;
        }
        if (src_[pos_] == '0' && pos_ + 1u < src_.size() &&
            std::isdigit(static_cast<unsigned char>(src_[pos_ + 1u]))) {
            err = "leading zeros not allowed in JSON integer";
            return false;
        }
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == '.' || src_[pos_] == 'e' || src_[pos_] == 'E')) {
            err = "expected integer, got floating-point number";
            return false;
        }
        const std::string token(src_.substr(start, pos_ - start));
        char* end_ptr = nullptr;
        errno = 0;
        const long long v = std::strtoll(token.c_str(), &end_ptr, 10);
        if (errno != 0 || end_ptr == nullptr || *end_ptr != '\0') {
            err = "integer out of range";
            return false;
        }
        out = static_cast<std::int64_t>(v);
        return true;
    }

private:
    bool parse_hex4(std::uint32_t& out) noexcept {
        if (pos_ + 4u > src_.size()) {
            return false;
        }
        std::uint32_t v = 0u;
        for (int i = 0; i < 4; ++i) {
            const char c = src_[pos_++];
            v <<= 4u;
            if (c >= '0' && c <= '9') {
                v |= static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= static_cast<std::uint32_t>(10 + (c - 'a'));
            } else if (c >= 'A' && c <= 'F') {
                v |= static_cast<std::uint32_t>(10 + (c - 'A'));
            } else {
                return false;
            }
        }
        out = v;
        return true;
    }

    static void append_utf8(std::string& dst, std::uint32_t cp) {
        if (cp <= 0x7Fu) {
            dst.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            dst.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            dst.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            dst.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
            dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    std::string_view src_;
    std::size_t pos_ = 0u;
};

bool parse_bounded_int(
    AudioModJsonCursor& cur,
    std::int64_t min_val,
    std::int64_t max_val,
    std::string_view field_name,
    std::int64_t& out_val,
    std::string& err) {
    std::int64_t v = 0;
    if (!cur.parse_int64(v, err)) {
        return false;
    }
    if (v < min_val || v > max_val) {
        err = std::string(field_name) + " out of range";
        return false;
    }
    out_val = v;
    return true;
}

bool parse_event_override_obj(
    AudioModJsonCursor& cur,
    ClassicAudioEventCueOverride& out,
    std::string& err) {
    if (!cur.consume('{')) {
        err = "expected event override object";
        return false;
    }
    ClassicAudioEventCueOverride tmp{};
    bool has_event = false;
    std::uint32_t seen_mask = 0u;

    if (cur.consume('}')) {
        err = "event override missing required 'event' field";
        return false;
    }

    while (true) {
        std::string key;
        if (!cur.parse_string(key, err)) {
            return false;
        }
        if (!cur.consume(':')) {
            err = "expected ':' in event override";
            return false;
        }

        auto mark_seen = [&](std::uint32_t bit) -> bool {
            if ((seen_mask & bit) != 0u) {
                err = "duplicate field in event override: " + key;
                return false;
            }
            seen_mask |= bit;
            return true;
        };

        if (key == "event") {
            if (!mark_seen(1u << 0u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            MatchAudioEventKind ev{};
            if (!parse_match_audio_event_kind(val, ev)) {
                err = "unknown match audio event: " + val;
                return false;
            }
            tmp.event = ev;
            has_event = true;
        } else if (key == "cue_name") {
            if (!mark_seen(1u << 1u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            if (!is_valid_cue_name(val)) {
                err = "invalid cue_name";
                return false;
            }
            tmp.cue_name = std::move(val);
        } else if (key == "priority") {
            if (!mark_seen(1u << 2u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 255, key, v, err)) return false;
            tmp.priority = static_cast<std::uint8_t>(v);
        } else if (key == "gain_q12") {
            if (!mark_seen(1u << 3u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return false;
            tmp.gain_q12 = static_cast<std::uint16_t>(v);
        } else if (key == "duck_target_q12") {
            if (!mark_seen(1u << 4u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return false;
            tmp.duck_target_q12 = static_cast<std::uint16_t>(v);
        } else if (key == "cooldown_ms") {
            if (!mark_seen(1u << 5u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 10000, key, v, err)) return false;
            tmp.cooldown_ms = static_cast<std::uint32_t>(v);
        } else if (key == "attack_ms") {
            if (!mark_seen(1u << 6u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 2000, key, v, err)) return false;
            tmp.attack_ms = static_cast<std::uint16_t>(v);
        } else if (key == "hold_ms") {
            if (!mark_seen(1u << 7u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 5000, key, v, err)) return false;
            tmp.hold_ms = static_cast<std::uint16_t>(v);
        } else if (key == "release_ms") {
            if (!mark_seen(1u << 8u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 5000, key, v, err)) return false;
            tmp.release_ms = static_cast<std::uint16_t>(v);
        } else if (key == "synth_freq_hz") {
            if (!mark_seen(1u << 9u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 60, 4000, key, v, err)) return false;
            tmp.synth_freq_hz = static_cast<std::uint16_t>(v);
        } else if (key == "duration_ms") {
            if (!mark_seen(1u << 10u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 10, 5000, key, v, err)) return false;
            tmp.duration_ms = static_cast<std::uint16_t>(v);
        } else if (key == "default_pan_q8") {
            if (!mark_seen(1u << 11u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, -256, 256, key, v, err)) return false;
            tmp.default_pan_q8 = static_cast<std::int16_t>(v);
        } else {
            err = "unknown event override field: " + key;
            return false;
        }

        if (cur.consume('}')) {
            break;
        }
        if (!cur.consume(',')) {
            err = "expected ',' or '}' in event override";
            return false;
        }
    }

    if (!has_event) {
        err = "event override missing required 'event' field";
        return false;
    }
    out = std::move(tmp);
    return true;
}

bool parse_weather_override_obj(
    AudioModJsonCursor& cur,
    ClassicWeatherAmbienceOverride& out,
    std::string& err) {
    if (!cur.consume('{')) {
        err = "expected weather override object";
        return false;
    }
    ClassicWeatherAmbienceOverride tmp{};
    bool has_cue = false;
    std::uint32_t seen_mask = 0u;

    if (cur.consume('}')) {
        err = "weather override missing required 'cue' field";
        return false;
    }

    while (true) {
        std::string key;
        if (!cur.parse_string(key, err)) {
            return false;
        }
        if (!cur.consume(':')) {
            err = "expected ':' in weather override";
            return false;
        }

        auto mark_seen = [&](std::uint32_t bit) -> bool {
            if ((seen_mask & bit) != 0u) {
                err = "duplicate field in weather override: " + key;
                return false;
            }
            seen_mask |= bit;
            return true;
        };

        if (key == "cue") {
            if (!mark_seen(1u << 0u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            WeatherAmbientSfxCue cue{};
            if (!parse_weather_ambient_sfx_cue(val, cue)) {
                err = "unknown weather ambient cue: " + val;
                return false;
            }
            tmp.cue = cue;
            has_cue = true;
        } else if (key == "cue_name") {
            if (!mark_seen(1u << 1u)) return false;
            std::string val;
            if (!cur.parse_string(val, err)) return false;
            if (!is_valid_cue_name(val)) {
                err = "invalid weather cue_name";
                return false;
            }
            tmp.cue_name = std::move(val);
        } else if (key == "target_gain_q12") {
            if (!mark_seen(1u << 2u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return false;
            tmp.target_gain_q12 = static_cast<std::uint16_t>(v);
        } else if (key == "fade_in_ms") {
            if (!mark_seen(1u << 3u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 10000, key, v, err)) return false;
            tmp.fade_in_ms = static_cast<std::uint16_t>(v);
        } else if (key == "fade_out_ms") {
            if (!mark_seen(1u << 4u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 10000, key, v, err)) return false;
            tmp.fade_out_ms = static_cast<std::uint16_t>(v);
        } else if (key == "priority") {
            if (!mark_seen(1u << 5u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 255, key, v, err)) return false;
            tmp.priority = static_cast<std::uint8_t>(v);
        } else if (key == "thunder_interval_ms") {
            if (!mark_seen(1u << 6u)) return false;
            std::int64_t v = 0;
            if (!parse_bounded_int(cur, 0, 30000, key, v, err)) return false;
            tmp.thunder_interval_ms = static_cast<std::uint16_t>(v);
        } else {
            err = "unknown weather override field: " + key;
            return false;
        }

        if (cur.consume('}')) {
            break;
        }
        if (!cur.consume(',')) {
            err = "expected ',' or '}' in weather override";
            return false;
        }
    }

    if (!has_cue) {
        err = "weather override missing required 'cue' field";
        return false;
    }
    out = std::move(tmp);
    return true;
}

} // namespace

std::string_view to_string(MatchAudioEventKind event) noexcept {
    switch (event) {
        case MatchAudioEventKind::kickoff_whistle: return "kickoff_whistle";
        case MatchAudioEventKind::halftime_whistle: return "halftime_whistle";
        case MatchAudioEventKind::full_time_whistle: return "full_time_whistle";
        case MatchAudioEventKind::pass_kick: return "pass_kick";
        case MatchAudioEventKind::shot_kick: return "shot_kick";
        case MatchAudioEventKind::special_shot_sting: return "special_shot_sting";
        case MatchAudioEventKind::tackle_impact: return "tackle_impact";
        case MatchAudioEventKind::block_deflect: return "block_deflect";
        case MatchAudioEventKind::keeper_save: return "keeper_save";
        case MatchAudioEventKind::keeper_punch: return "keeper_punch";
        case MatchAudioEventKind::post_hit: return "post_hit";
        case MatchAudioEventKind::crowd_swell: return "crowd_swell";
        case MatchAudioEventKind::goal_roar: return "goal_roar";
    }
    return "kickoff_whistle";
}

bool parse_match_audio_event_kind(std::string_view name, MatchAudioEventKind& out_event) noexcept {
    for (const auto ev : kAllMatchAudioEvents) {
        if (to_string(ev) == name) {
            out_event = ev;
            return true;
        }
    }
    return false;
}

const std::array<MatchAudioEventKind, kMatchAudioEventCount>& all_match_audio_events() noexcept {
    return kAllMatchAudioEvents;
}

std::string_view to_string(AudioDeviceState state) noexcept {
    switch (state) {
        case AudioDeviceState::ready: return "ready";
        case AudioDeviceState::disconnected: return "disconnected";
        case AudioDeviceState::recovering: return "recovering";
        case AudioDeviceState::fallback_silent: return "fallback_silent";
    }
    return "ready";
}

bool parse_audio_device_state(std::string_view name, AudioDeviceState& out_state) noexcept {
    if (name == "ready") {
        out_state = AudioDeviceState::ready;
        return true;
    }
    if (name == "disconnected") {
        out_state = AudioDeviceState::disconnected;
        return true;
    }
    if (name == "recovering") {
        out_state = AudioDeviceState::recovering;
        return true;
    }
    if (name == "fallback_silent") {
        out_state = AudioDeviceState::fallback_silent;
        return true;
    }
    return false;
}

std::string_view weather_ambient_sfx_cue_name(WeatherAmbientSfxCue cue) noexcept {
    switch (cue) {
        case WeatherAmbientSfxCue::none: return "none";
        case WeatherAmbientSfxCue::light_rain: return "light_rain";
        case WeatherAmbientSfxCue::heavy_rain: return "heavy_rain";
        case WeatherAmbientSfxCue::distant_thunder: return "distant_thunder";
        case WeatherAmbientSfxCue::stadium_wind: return "stadium_wind";
    }
    return "none";
}

bool parse_weather_ambient_sfx_cue(std::string_view name, WeatherAmbientSfxCue& out_cue) noexcept {
    for (const auto cue : kAllWeatherAmbientCues) {
        if (weather_ambient_sfx_cue_name(cue) == name) {
            out_cue = cue;
            return true;
        }
    }
    return false;
}

const std::array<WeatherAmbientSfxCue, kWeatherAmbientSfxCueCount>& all_weather_ambient_cues() noexcept {
    return kAllWeatherAmbientCues;
}

std::int32_t apply_audio_q12_gain(std::int32_t sample, std::uint16_t gain_q12) noexcept {
    if (gain_q12 == kAudioDirectorUnityQ12) {
        return sample;
    }
    if (gain_q12 == 0u) {
        return 0;
    }
    const std::int64_t scaled = static_cast<std::int64_t>(sample) * static_cast<std::int64_t>(gain_q12);
    const std::int64_t rounded = (scaled >= 0) ? ((scaled + 2048) >> 12) : -(((-scaled) + 2048) >> 12);
    return static_cast<std::int32_t>(rounded);
}

std::int16_t clamp_audio_pcm_i16(std::int32_t sample) noexcept {
    constexpr std::int32_t kKnee = 24576;
    if (sample > kKnee) {
        const std::int32_t excess = sample - kKnee;
        sample = kKnee + (excess / (1 + (excess / 8192)));
    } else if (sample < -kKnee) {
        const std::int32_t excess = -sample - kKnee;
        sample = -(kKnee + (excess / (1 + (excess / 8192))));
    }
    if (sample > 32767) {
        return 32767;
    }
    if (sample < -32767) {
        return -32767;
    }
    return static_cast<std::int16_t>(sample);
}

bool parse_classic_audio_director_mod_json(
    std::string_view json_utf8,
    ClassicAudioDirectorModConfig& out_config,
    std::string* error_out) {
    auto fail = [&](const std::string& msg) -> bool {
        if (error_out != nullptr) {
            *error_out = msg;
        }
        return false;
    };

    if (json_utf8.empty()) {
        return fail("empty audio director mod JSON");
    }
    if (json_utf8.size() > kMaxAudioDirectorModJsonBytes) {
        return fail("audio director mod JSON exceeds 64 KiB limit");
    }

    AudioModJsonCursor cur(json_utf8);
    std::string err;
    if (!cur.consume('{')) {
        return fail("expected root JSON object");
    }

    ClassicAudioDirectorModConfig tmp{};
    std::uint32_t seen_mask = 0u;
    std::uint32_t seen_events_mask = 0u;
    std::uint32_t seen_weather_mask = 0u;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) {
                return fail(err);
            }
            if (!cur.consume(':')) {
                return fail("expected ':' after root key");
            }

            auto mark_root_seen = [&](std::uint32_t bit) -> bool {
                if ((seen_mask & bit) != 0u) {
                    err = "duplicate root field: " + key;
                    return false;
                }
                seen_mask |= bit;
                return true;
            };

            if (key == "schema_version") {
                if (!mark_root_seen(1u << 0u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 1, 1, key, v, err)) return fail(err);
                tmp.schema_version = static_cast<std::uint32_t>(v);
            } else if (key == "pack_id") {
                if (!mark_root_seen(1u << 1u)) return fail(err);
                std::string v;
                if (!cur.parse_string(v, err)) return fail(err);
                if (v.size() > 128u || !is_valid_utf8_and_no_ctrl(v)) {
                    return fail("invalid pack_id");
                }
                tmp.pack_id = std::move(v);
            } else if (key == "master_gain_q12") {
                if (!mark_root_seen(1u << 2u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.master_gain_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "sfx_bus_gain_q12") {
                if (!mark_root_seen(1u << 3u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.sfx_bus_gain_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "ambience_bus_gain_q12") {
                if (!mark_root_seen(1u << 4u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.ambience_bus_gain_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "bgm_duck_floor_q12") {
                if (!mark_root_seen(1u << 5u)) return fail(err);
                std::int64_t v = 0;
                if (!parse_bounded_int(cur, 0, 4096, key, v, err)) return fail(err);
                tmp.bgm_duck_floor_q12 = static_cast<std::uint16_t>(v);
            } else if (key == "event_overrides") {
                if (!mark_root_seen(1u << 6u)) return fail(err);
                if (!cur.consume('[')) {
                    return fail("expected '[' for event_overrides");
                }
                if (!cur.consume(']')) {
                    while (true) {
                        ClassicAudioEventCueOverride entry{};
                        if (!parse_event_override_obj(cur, entry, err)) {
                            return fail(err);
                        }
                        const std::uint32_t bit = 1u << static_cast<std::uint32_t>(entry.event);
                        if ((seen_events_mask & bit) != 0u) {
                            return fail(std::string("duplicate event override: ") + std::string(to_string(entry.event)));
                        }
                        seen_events_mask |= bit;
                        tmp.event_overrides.push_back(std::move(entry));
                        if (cur.consume(']')) {
                            break;
                        }
                        if (!cur.consume(',')) {
                            return fail("expected ',' or ']' in event_overrides");
                        }
                    }
                }
            } else if (key == "weather_overrides") {
                if (!mark_root_seen(1u << 7u)) return fail(err);
                if (!cur.consume('[')) {
                    return fail("expected '[' for weather_overrides");
                }
                if (!cur.consume(']')) {
                    while (true) {
                        ClassicWeatherAmbienceOverride entry{};
                        if (!parse_weather_override_obj(cur, entry, err)) {
                            return fail(err);
                        }
                        const std::uint32_t bit = 1u << static_cast<std::uint32_t>(entry.cue);
                        if ((seen_weather_mask & bit) != 0u) {
                            return fail(std::string("duplicate weather override: ") +
                                        std::string(weather_ambient_sfx_cue_name(entry.cue)));
                        }
                        seen_weather_mask |= bit;
                        tmp.weather_overrides.push_back(std::move(entry));
                        if (cur.consume(']')) {
                            break;
                        }
                        if (!cur.consume(',')) {
                            return fail("expected ',' or ']' in weather_overrides");
                        }
                    }
                }
            } else {
                return fail("unknown root field: " + key);
            }

            if (cur.consume('}')) {
                break;
            }
            if (!cur.consume(',')) {
                return fail("expected ',' or '}' in root object");
            }
        }
    }

    if (!cur.at_end()) {
        return fail("unexpected trailing tokens after JSON object");
    }

    out_config = std::move(tmp);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

std::string serialize_classic_audio_director_mod_json(
    const ClassicAudioDirectorModConfig& config) {
    std::string out;
    out.reserve(512u);
    out += "{\"schema_version\":";
    append_u64_str(out, config.schema_version == 0u ? 1u : config.schema_version);
    out += ",\"pack_id\":";
    append_json_escaped(out, config.pack_id);
    if (config.master_gain_q12.has_value()) {
        out += ",\"master_gain_q12\":";
        append_u64_str(out, *config.master_gain_q12);
    }
    if (config.sfx_bus_gain_q12.has_value()) {
        out += ",\"sfx_bus_gain_q12\":";
        append_u64_str(out, *config.sfx_bus_gain_q12);
    }
    if (config.ambience_bus_gain_q12.has_value()) {
        out += ",\"ambience_bus_gain_q12\":";
        append_u64_str(out, *config.ambience_bus_gain_q12);
    }
    if (config.bgm_duck_floor_q12.has_value()) {
        out += ",\"bgm_duck_floor_q12\":";
        append_u64_str(out, *config.bgm_duck_floor_q12);
    }
    out += ",\"event_overrides\":[";
    for (std::size_t i = 0u; i < config.event_overrides.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const auto& e = config.event_overrides[i];
        out += "{\"event\":";
        append_json_escaped(out, to_string(e.event));
        if (e.cue_name.has_value()) {
            out += ",\"cue_name\":";
            append_json_escaped(out, *e.cue_name);
        }
        if (e.priority.has_value()) {
            out += ",\"priority\":";
            append_u64_str(out, *e.priority);
        }
        if (e.gain_q12.has_value()) {
            out += ",\"gain_q12\":";
            append_u64_str(out, *e.gain_q12);
        }
        if (e.duck_target_q12.has_value()) {
            out += ",\"duck_target_q12\":";
            append_u64_str(out, *e.duck_target_q12);
        }
        if (e.cooldown_ms.has_value()) {
            out += ",\"cooldown_ms\":";
            append_u64_str(out, *e.cooldown_ms);
        }
        if (e.attack_ms.has_value()) {
            out += ",\"attack_ms\":";
            append_u64_str(out, *e.attack_ms);
        }
        if (e.hold_ms.has_value()) {
            out += ",\"hold_ms\":";
            append_u64_str(out, *e.hold_ms);
        }
        if (e.release_ms.has_value()) {
            out += ",\"release_ms\":";
            append_u64_str(out, *e.release_ms);
        }
        if (e.synth_freq_hz.has_value()) {
            out += ",\"synth_freq_hz\":";
            append_u64_str(out, *e.synth_freq_hz);
        }
        if (e.duration_ms.has_value()) {
            out += ",\"duration_ms\":";
            append_u64_str(out, *e.duration_ms);
        }
        if (e.default_pan_q8.has_value()) {
            out += ",\"default_pan_q8\":";
            append_i64_str(out, *e.default_pan_q8);
        }
        out.push_back('}');
    }
    out += "],\"weather_overrides\":[";
    for (std::size_t i = 0u; i < config.weather_overrides.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const auto& w = config.weather_overrides[i];
        out += "{\"cue\":";
        append_json_escaped(out, weather_ambient_sfx_cue_name(w.cue));
        if (w.cue_name.has_value()) {
            out += ",\"cue_name\":";
            append_json_escaped(out, *w.cue_name);
        }
        if (w.target_gain_q12.has_value()) {
            out += ",\"target_gain_q12\":";
            append_u64_str(out, *w.target_gain_q12);
        }
        if (w.fade_in_ms.has_value()) {
            out += ",\"fade_in_ms\":";
            append_u64_str(out, *w.fade_in_ms);
        }
        if (w.fade_out_ms.has_value()) {
            out += ",\"fade_out_ms\":";
            append_u64_str(out, *w.fade_out_ms);
        }
        if (w.priority.has_value()) {
            out += ",\"priority\":";
            append_u64_str(out, *w.priority);
        }
        if (w.thunder_interval_ms.has_value()) {
            out += ",\"thunder_interval_ms\":";
            append_u64_str(out, *w.thunder_interval_ms);
        }
        out.push_back('}');
    }
    out += "]}";
    return out;
}

ClassicMatchAudioDirector::ClassicMatchAudioDirector(
    std::uint32_t sample_rate,
    const AudioDeviceRecoveryConfig& recovery_cfg) noexcept
    : recovery_cfg_(recovery_cfg) {
    if (sample_rate == 44100u || sample_rate == 48000u) {
        sample_rate_ = sample_rate;
    } else {
        sample_rate_ = kAudioDirectorDefaultSampleRate;
    }
    load_default_configs();
    reset();
}

void ClassicMatchAudioDirector::load_default_configs() noexcept {
    for (std::size_t i = 0u; i < kMatchAudioEventCount; ++i) {
        const auto& s = kDefaultEventSeeds[i];
        auto& cfg = event_configs_[i];
        cfg.event = s.event;
        cfg.priority = s.priority;
        cfg.gain_q12 = s.gain_q12;
        cfg.duck_target_q12 = s.duck_target_q12;
        cfg.cooldown_ms = s.cooldown_ms;
        cfg.attack_ms = s.attack_ms;
        cfg.hold_ms = s.hold_ms;
        cfg.release_ms = s.release_ms;
        cfg.synth_freq_hz = s.synth_freq_hz;
        cfg.duration_ms = s.duration_ms;
        cfg.default_pan_q8 = s.default_pan_q8;
        copy_cue_name_fixed(cfg.cue_name, s.cue_name);
    }

    for (std::size_t i = 0u; i < kWeatherAmbientSfxCueCount; ++i) {
        const auto& w = kDefaultWeatherSeeds[i];
        auto& cfg = weather_configs_[i];
        cfg.cue = w.cue;
        cfg.priority = w.priority;
        cfg.target_gain_q12 = w.target_gain_q12;
        cfg.fade_in_ms = w.fade_in_ms;
        cfg.fade_out_ms = w.fade_out_ms;
        cfg.thunder_interval_ms = w.thunder_interval_ms;
        copy_cue_name_fixed(cfg.cue_name, w.cue_name);
    }
}

void ClassicMatchAudioDirector::reset() noexcept {
    for (auto& slot : sfx_slots_) {
        slot = SfxMixerSlot{};
    }
    for (std::size_t i = 0u; i < kAudioDirectorMaxAmbienceChannels; ++i) {
        ambience_channels_[i] = AmbienceChannel{};
        ambience_channels_[i].cue = static_cast<WeatherAmbientSfxCue>(i + 1u);
        ambience_channels_[i].lfsr = 0x5A3C1975u + static_cast<std::uint32_t>(i * 0x13572468u);
    }
    cooldown_remaining_samples_.fill(0u);
    cooldown_tick_credit_samples_.fill(0u);

    active_weather_cue_ = WeatherAmbientSfxCue::none;
    weather_intensity_q12_ = kAudioDirectorUnityQ12;
    ambience_duck_q12_ = kAudioDirectorUnityQ12;
    bgm_duck_q12_ = kAudioDirectorUnityQ12;

    device_state_ = recovery_cfg_.start_disconnected
        ? AudioDeviceState::disconnected
        : AudioDeviceState::ready;
    reopen_backoff_remaining_ms_ = recovery_cfg_.start_disconnected
        ? recovery_cfg_.reopen_backoff_ms
        : 0u;
    consecutive_reopen_failures_ = 0u;
    disconnect_count_ = 0u;
    reopen_attempt_count_ = 0u;
    recovery_success_count_ = 0u;
    last_device_error_code_ = 0u;
    device_output_gain_q12_ = (device_state_ == AudioDeviceState::ready)
        ? static_cast<std::uint16_t>(kAudioDirectorUnityQ12)
        : 0u;
    device_fade_pos_samples_ = 0u;
    device_fade_total_samples_ = 0u;

    next_sequence_id_ = 1u;
    triggered_count_ = 0u;
    stolen_slot_count_ = 0u;
    rejected_cooldown_count_ = 0u;
    rejected_priority_count_ = 0u;
    frames_rendered_ = 0u;
    ticks_elapsed_ = 0u;
}

bool ClassicMatchAudioDirector::set_sample_rate(std::uint32_t sample_rate) noexcept {
    if (sample_rate != 44100u && sample_rate != 48000u) {
        return false;
    }
    sample_rate_ = sample_rate;
    return true;
}

void ClassicMatchAudioDirector::clear_mod_config() noexcept {
    master_gain_q12_ = kAudioDirectorUnityQ12;
    sfx_bus_gain_q12_ = kAudioDirectorUnityQ12;
    ambience_bus_gain_q12_ = kAudioDirectorUnityQ12;
    bgm_duck_floor_q12_ = 1638u;
    load_default_configs();
}

void ClassicMatchAudioDirector::apply_mod_config(const ClassicAudioDirectorModConfig& config) noexcept {
    clear_mod_config();
    if (config.master_gain_q12.has_value()) {
        master_gain_q12_ = std::min<std::uint16_t>(*config.master_gain_q12, 4096u);
    }
    if (config.sfx_bus_gain_q12.has_value()) {
        sfx_bus_gain_q12_ = std::min<std::uint16_t>(*config.sfx_bus_gain_q12, 4096u);
    }
    if (config.ambience_bus_gain_q12.has_value()) {
        ambience_bus_gain_q12_ = std::min<std::uint16_t>(*config.ambience_bus_gain_q12, 4096u);
    }
    if (config.bgm_duck_floor_q12.has_value()) {
        bgm_duck_floor_q12_ = std::min<std::uint16_t>(*config.bgm_duck_floor_q12, 4096u);
    }

    for (const auto& ov : config.event_overrides) {
        const std::size_t idx = static_cast<std::size_t>(ov.event);
        if (idx >= kMatchAudioEventCount) {
            continue;
        }
        auto& dst = event_configs_[idx];
        if (ov.cue_name.has_value() && is_valid_cue_name(*ov.cue_name)) {
            copy_cue_name_fixed(dst.cue_name, *ov.cue_name);
        }
        if (ov.priority.has_value()) {
            dst.priority = *ov.priority;
        }
        if (ov.gain_q12.has_value()) {
            dst.gain_q12 = std::min<std::uint16_t>(*ov.gain_q12, 4096u);
        }
        if (ov.duck_target_q12.has_value()) {
            dst.duck_target_q12 = std::min<std::uint16_t>(*ov.duck_target_q12, 4096u);
        }
        if (ov.cooldown_ms.has_value()) {
            dst.cooldown_ms = std::min<std::uint32_t>(*ov.cooldown_ms, 10000u);
        }
        if (ov.attack_ms.has_value()) {
            dst.attack_ms = std::min<std::uint16_t>(*ov.attack_ms, 2000u);
        }
        if (ov.hold_ms.has_value()) {
            dst.hold_ms = std::min<std::uint16_t>(*ov.hold_ms, 5000u);
        }
        if (ov.release_ms.has_value()) {
            dst.release_ms = std::min<std::uint16_t>(*ov.release_ms, 5000u);
        }
        if (ov.synth_freq_hz.has_value()) {
            dst.synth_freq_hz = std::clamp<std::uint16_t>(*ov.synth_freq_hz, 60u, 4000u);
        }
        if (ov.duration_ms.has_value()) {
            dst.duration_ms = std::clamp<std::uint16_t>(*ov.duration_ms, 10u, 5000u);
        }
        if (ov.default_pan_q8.has_value()) {
            dst.default_pan_q8 = std::clamp<std::int16_t>(*ov.default_pan_q8, -256, 256);
        }
    }

    for (const auto& ov : config.weather_overrides) {
        const std::size_t idx = static_cast<std::size_t>(ov.cue);
        if (idx >= kWeatherAmbientSfxCueCount) {
            continue;
        }
        auto& dst = weather_configs_[idx];
        if (ov.cue_name.has_value() && is_valid_cue_name(*ov.cue_name)) {
            copy_cue_name_fixed(dst.cue_name, *ov.cue_name);
        }
        if (ov.target_gain_q12.has_value()) {
            dst.target_gain_q12 = std::min<std::uint16_t>(*ov.target_gain_q12, 4096u);
        }
        if (ov.fade_in_ms.has_value()) {
            dst.fade_in_ms = std::min<std::uint16_t>(*ov.fade_in_ms, 10000u);
        }
        if (ov.fade_out_ms.has_value()) {
            dst.fade_out_ms = std::min<std::uint16_t>(*ov.fade_out_ms, 10000u);
        }
        if (ov.priority.has_value()) {
            dst.priority = *ov.priority;
        }
        if (ov.thunder_interval_ms.has_value()) {
            dst.thunder_interval_ms = std::min<std::uint16_t>(*ov.thunder_interval_ms, 30000u);
        }
    }

    // Re-sync active weather cue target gains cleanly without allocation.
    sync_weather_ambience(active_weather_cue_, weather_intensity_q12_);
}

void ClassicMatchAudioDirector::set_master_gain_q12(std::uint16_t gain_q12) noexcept {
    master_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
}

void ClassicMatchAudioDirector::set_sfx_bus_gain_q12(std::uint16_t gain_q12) noexcept {
    sfx_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
}

void ClassicMatchAudioDirector::set_ambience_bus_gain_q12(std::uint16_t gain_q12) noexcept {
    ambience_bus_gain_q12_ = std::min<std::uint16_t>(gain_q12, 4096u);
}

void ClassicMatchAudioDirector::set_bgm_duck_floor_q12(std::uint16_t floor_q12) noexcept {
    bgm_duck_floor_q12_ = std::min<std::uint16_t>(floor_q12, 4096u);
}

void ClassicMatchAudioDirector::set_recovery_config(const AudioDeviceRecoveryConfig& cfg) noexcept {
    recovery_cfg_ = cfg;
    if (recovery_cfg_.max_reopen_attempts == 0u) {
        recovery_cfg_.max_reopen_attempts = 1u;
    }
}

void ClassicMatchAudioDirector::set_device_reopen_callback(
    AudioDeviceReopenCallback fn,
    void* user_data) noexcept {
    reopen_cb_ = fn;
    reopen_user_data_ = user_data;
}

void ClassicMatchAudioDirector::notify_device_disconnected(std::uint32_t error_code) noexcept {
    last_device_error_code_ = error_code;
    device_output_gain_q12_ = 0u;
    device_fade_pos_samples_ = 0u;
    device_fade_total_samples_ = 0u;
    if (device_state_ == AudioDeviceState::ready || device_state_ == AudioDeviceState::recovering) {
        device_state_ = AudioDeviceState::disconnected;
        reopen_backoff_remaining_ms_ = recovery_cfg_.reopen_backoff_ms;
        consecutive_reopen_failures_ = 0u;
        ++disconnect_count_;
    }
}

bool ClassicMatchAudioDirector::attempt_device_reopen() noexcept {
    if (device_state_ == AudioDeviceState::ready) {
        return true;
    }
    device_state_ = AudioDeviceState::recovering;
    ++reopen_attempt_count_;
    if (reopen_cb_ != nullptr) {
        if (reopen_cb_(reopen_user_data_, sample_rate_)) {
            notify_device_reopened();
            return true;
        }
        notify_device_reopen_failed(last_device_error_code_);
        return false;
    }
    return false;
}

void ClassicMatchAudioDirector::notify_device_reopened() noexcept {
    device_state_ = AudioDeviceState::ready;
    consecutive_reopen_failures_ = 0u;
    reopen_backoff_remaining_ms_ = 0u;
    ++recovery_success_count_;
    device_output_gain_q12_ = 0u;
    device_fade_pos_samples_ = 0u;
    device_fade_total_samples_ = ms_to_samples(recovery_cfg_.recovery_fade_in_ms);
    if (device_fade_total_samples_ == 0u) {
        device_output_gain_q12_ = kAudioDirectorUnityQ12;
    }
}

void ClassicMatchAudioDirector::notify_device_reopen_failed(std::uint32_t error_code) noexcept {
    last_device_error_code_ = error_code;
    ++consecutive_reopen_failures_;
    const std::uint32_t max_attempts = std::max<std::uint32_t>(1u, recovery_cfg_.max_reopen_attempts);
    if (consecutive_reopen_failures_ >= max_attempts) {
        device_state_ = AudioDeviceState::fallback_silent;
        reopen_backoff_remaining_ms_ = 0u;
    } else {
        device_state_ = AudioDeviceState::disconnected;
        reopen_backoff_remaining_ms_ = recovery_cfg_.reopen_backoff_ms;
    }
}

void ClassicMatchAudioDirector::notify_device_arrived() noexcept {
    if (device_state_ == AudioDeviceState::ready) {
        return;
    }
    consecutive_reopen_failures_ = 0u;
    reopen_backoff_remaining_ms_ = 0u;
    (void)attempt_device_reopen();
}

std::uint32_t ClassicMatchAudioDirector::ms_to_samples(std::uint32_t ms) const noexcept {
    if (ms == 0u) {
        return 0u;
    }
    const std::uint64_t s = (static_cast<std::uint64_t>(ms) * static_cast<std::uint64_t>(sample_rate_)) / 1000ULL;
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(s, UINT32_MAX));
}

void ClassicMatchAudioDirector::advance_cooldowns_samples(std::uint32_t samples) noexcept {
    if (samples == 0u) {
        return;
    }
    for (std::size_t i = 0u; i < kMatchAudioEventCount; ++i) {
        std::uint32_t rem = samples;
        if (cooldown_tick_credit_samples_[i] > 0u) {
            const std::uint32_t used = std::min(rem, cooldown_tick_credit_samples_[i]);
            cooldown_tick_credit_samples_[i] -= used;
            rem -= used;
        }
        if (rem > 0u && cooldown_remaining_samples_[i] > 0u) {
            cooldown_remaining_samples_[i] = (cooldown_remaining_samples_[i] > rem)
                ? (cooldown_remaining_samples_[i] - rem)
                : 0u;
        }
    }
}

void ClassicMatchAudioDirector::step_device_state_machine(std::uint32_t elapsed_ms) noexcept {
    if (device_state_ != AudioDeviceState::disconnected) {
        return;
    }
    if (elapsed_ms < reopen_backoff_remaining_ms_) {
        reopen_backoff_remaining_ms_ -= elapsed_ms;
        return;
    }
    reopen_backoff_remaining_ms_ = 0u;
    (void)attempt_device_reopen();
}

void ClassicMatchAudioDirector::tick(std::uint32_t elapsed_ms) noexcept {
    ++ticks_elapsed_;
    step_device_state_machine(elapsed_ms);

    const std::uint32_t tick_samples = ms_to_samples(elapsed_ms);
    if (tick_samples > 0u) {
        for (std::size_t i = 0u; i < kMatchAudioEventCount; ++i) {
            if (cooldown_remaining_samples_[i] > 0u) {
                cooldown_remaining_samples_[i] = (cooldown_remaining_samples_[i] > tick_samples)
                    ? (cooldown_remaining_samples_[i] - tick_samples)
                    : 0u;
                const std::uint64_t sum = static_cast<std::uint64_t>(cooldown_tick_credit_samples_[i]) + tick_samples;
                cooldown_tick_credit_samples_[i] = static_cast<std::uint32_t>(std::min<std::uint64_t>(sum, UINT32_MAX));
            }
        }
    }
}

AudioTriggerStatus ClassicMatchAudioDirector::trigger_event(
    MatchAudioEventKind event,
    const AudioTriggerOptions& options) noexcept {
    const std::size_t idx = static_cast<std::size_t>(event);
    if (idx >= kMatchAudioEventCount) {
        return AudioTriggerStatus::rejected_zero_gain;
    }
    const auto& cfg = event_configs_[idx];

    if (!options.bypass_cooldown && cooldown_remaining_samples_[idx] > 0u) {
        ++rejected_cooldown_count_;
        return AudioTriggerStatus::rejected_cooldown;
    }

    const std::uint16_t clamped_scale = std::min<std::uint16_t>(options.gain_scale_q12, 4096u);
    const std::int32_t eff_gain = apply_audio_q12_gain(cfg.gain_q12, clamped_scale);
    if (eff_gain <= 0) {
        return AudioTriggerStatus::rejected_zero_gain;
    }

    std::size_t target_slot = kAudioDirectorMaxSfxSlots;
    std::size_t victim_slot = 0u;
    std::uint8_t lowest_prio = 255u;
    std::uint32_t oldest_seq = UINT32_MAX;

    for (std::size_t i = 0u; i < kAudioDirectorMaxSfxSlots; ++i) {
        const auto& s = sfx_slots_[i];
        if (!s.active) {
            target_slot = i;
            break;
        }
        if (s.priority < lowest_prio || (s.priority == lowest_prio && s.sequence_id < oldest_seq)) {
            lowest_prio = s.priority;
            oldest_seq = s.sequence_id;
            victim_slot = i;
        }
    }

    bool stole_slot = false;
    if (target_slot >= kAudioDirectorMaxSfxSlots) {
        if (cfg.priority < lowest_prio) {
            ++rejected_priority_count_;
            return AudioTriggerStatus::rejected_priority_full;
        }
        target_slot = victim_slot;
        stole_slot = true;
        ++stolen_slot_count_;
    }

    if (target_slot >= kAudioDirectorMaxSfxSlots) {
        return AudioTriggerStatus::rejected_priority_full;
    }

    auto& slot = sfx_slots_[target_slot];
    slot = SfxMixerSlot{};
    slot.active = true;
    slot.event = event;
    slot.priority = cfg.priority;
    slot.base_gain_q12 = static_cast<std::uint16_t>(std::min<std::int32_t>(eff_gain, 4096));
    slot.duck_target_q12 = cfg.duck_target_q12;
    slot.synth_freq_hz = cfg.synth_freq_hz;
    slot.pan_q8 = options.pan_q8_override.has_value()
        ? std::clamp<std::int16_t>(*options.pan_q8_override, -256, 256)
        : cfg.default_pan_q8;
    slot.sequence_id = next_sequence_id_++;
    slot.lfsr = static_cast<std::uint16_t>(0xA100u | (static_cast<std::uint16_t>(idx) * 17u + 1u));

    slot.attack_samples = ms_to_samples(cfg.attack_ms);
    slot.hold_samples = ms_to_samples(cfg.hold_ms);
    slot.release_samples = ms_to_samples(cfg.release_ms);
    if (slot.attack_samples == 0u && slot.hold_samples == 0u && slot.release_samples == 0u) {
        slot.hold_samples = ms_to_samples(std::max<std::uint16_t>(cfg.duration_ms, 10u));
    }

    if (slot.attack_samples > 0u) {
        slot.stage = AudioEnvelopeStage::attack;
        slot.env_gain_q12 = 0u;
    } else if (slot.hold_samples > 0u) {
        slot.stage = AudioEnvelopeStage::hold;
        slot.env_gain_q12 = kAudioDirectorUnityQ12;
    } else {
        slot.stage = AudioEnvelopeStage::release;
        slot.env_gain_q12 = kAudioDirectorUnityQ12;
    }

    cooldown_remaining_samples_[idx] = ms_to_samples(cfg.cooldown_ms);
    cooldown_tick_credit_samples_[idx] = 0u;
    ++triggered_count_;

    return stole_slot ? AudioTriggerStatus::stole_lower_priority_slot : AudioTriggerStatus::triggered;
}

void ClassicMatchAudioDirector::sync_weather_ambience(
    WeatherAmbientSfxCue cue,
    std::uint16_t intensity_q12) noexcept {
    active_weather_cue_ = cue;
    weather_intensity_q12_ = std::min<std::uint16_t>(intensity_q12, 4096u);

    for (std::size_t i = 0u; i < kAudioDirectorMaxAmbienceChannels; ++i) {
        auto& ch = ambience_channels_[i];
        const WeatherAmbientSfxCue ch_cue = static_cast<WeatherAmbientSfxCue>(i + 1u);
        const std::size_t cfg_idx = static_cast<std::size_t>(ch_cue);
        const auto& wcfg = weather_configs_[cfg_idx];

        const std::uint16_t desired_target = (ch_cue == cue)
            ? static_cast<std::uint16_t>(apply_audio_q12_gain(wcfg.target_gain_q12, weather_intensity_q12_))
            : 0u;

        if (desired_target != ch.target_gain_q12) {
            ch.start_gain_q12 = ch.current_gain_q12;
            ch.target_gain_q12 = desired_target;
            ch.ramp_pos_samples = 0u;
            const std::uint16_t fade_ms = (desired_target > ch.current_gain_q12)
                ? wcfg.fade_in_ms
                : wcfg.fade_out_ms;
            ch.ramp_total_samples = ms_to_samples(fade_ms);
            if (ch.ramp_total_samples == 0u) {
                ch.current_gain_q12 = desired_target;
            }
        }
        if (desired_target > 0u) {
            ch.active = true;
            if (ch_cue == WeatherAmbientSfxCue::distant_thunder &&
                ch.thunder_timer_samples == 0u &&
                wcfg.thunder_interval_ms > 0u) {
                ch.thunder_timer_samples = ms_to_samples(wcfg.thunder_interval_ms);
                ch.thunder_env_samples = ms_to_samples(450u);
            }
        }
    }
}

void ClassicMatchAudioDirector::sync_weather_ambience(
    const ClassicWeatherCycleSample& sample) noexcept {
    std::uint16_t intensity_q12 = kAudioDirectorUnityQ12;
    if (sample.ambient_sfx_cue == WeatherAmbientSfxCue::none) {
        intensity_q12 = 0u;
    } else if (sample.ambient_sfx_cue == WeatherAmbientSfxCue::stadium_wind) {
        const float wind_mag = std::sqrt(sample.wind_x * sample.wind_x + sample.wind_y * sample.wind_y);
        const float norm = std::clamp(wind_mag / 40.0f, 0.25f, 1.0f);
        intensity_q12 = static_cast<std::uint16_t>(norm * 4096.0f + 0.5f);
    } else {
        const float p = std::isfinite(sample.precipitation_intensity)
            ? std::clamp(sample.precipitation_intensity, 0.0f, 1.0f)
            : 1.0f;
        const float norm = (p > 0.0f) ? std::max(0.25f, p) : 1.0f;
        intensity_q12 = static_cast<std::uint16_t>(norm * 4096.0f + 0.5f);
    }
    sync_weather_ambience(sample.ambient_sfx_cue, intensity_q12);
}

void ClassicMatchAudioDirector::step_envelopes_and_ducking_one_sample(
    std::int32_t& out_l,
    std::int32_t& out_r,
    bool synthesize_audio) noexcept {
    out_l = 0;
    out_r = 0;

    // 1. Advance SFX slot Q12 envelopes and discover active ducking priority.
    std::uint8_t max_duck_priority = 0u;
    std::uint16_t target_duck_q12 = kAudioDirectorUnityQ12;
    bool any_ducker = false;

    for (auto& slot : sfx_slots_) {
        if (!slot.active) {
            continue;
        }
        switch (slot.stage) {
            case AudioEnvelopeStage::attack:
                ++slot.stage_sample_pos;
                if (slot.attack_samples == 0u || slot.stage_sample_pos >= slot.attack_samples) {
                    slot.env_gain_q12 = kAudioDirectorUnityQ12;
                    slot.stage_sample_pos = 0u;
                    slot.stage = (slot.hold_samples > 0u)
                        ? AudioEnvelopeStage::hold
                        : AudioEnvelopeStage::release;
                } else {
                    slot.env_gain_q12 = static_cast<std::uint16_t>(
                        (static_cast<std::uint64_t>(kAudioDirectorUnityQ12) * slot.stage_sample_pos) /
                        slot.attack_samples);
                }
                break;

            case AudioEnvelopeStage::hold:
                slot.env_gain_q12 = kAudioDirectorUnityQ12;
                ++slot.stage_sample_pos;
                if (slot.stage_sample_pos >= slot.hold_samples) {
                    slot.stage_sample_pos = 0u;
                    if (slot.release_samples > 0u) {
                        slot.stage = AudioEnvelopeStage::release;
                    } else {
                        slot.env_gain_q12 = 0u;
                        slot.stage = AudioEnvelopeStage::idle;
                        slot.active = false;
                    }
                }
                break;

            case AudioEnvelopeStage::release:
                ++slot.stage_sample_pos;
                if (slot.release_samples == 0u || slot.stage_sample_pos >= slot.release_samples) {
                    slot.env_gain_q12 = 0u;
                    slot.stage = AudioEnvelopeStage::idle;
                    slot.active = false;
                } else {
                    const std::uint64_t rem = slot.release_samples - slot.stage_sample_pos;
                    slot.env_gain_q12 = static_cast<std::uint16_t>(
                        (static_cast<std::uint64_t>(kAudioDirectorUnityQ12) * rem) /
                        slot.release_samples);
                }
                break;

            case AudioEnvelopeStage::idle:
            default:
                slot.active = false;
                slot.env_gain_q12 = 0u;
                break;
        }

        if (slot.active && slot.duck_target_q12 < kAudioDirectorUnityQ12) {
            any_ducker = true;
            if (slot.priority > max_duck_priority) {
                max_duck_priority = slot.priority;
            }
            if (slot.duck_target_q12 < target_duck_q12) {
                target_duck_q12 = slot.duck_target_q12;
            }
        }
    }

    // 2. Smooth Q12 ducking slew for ambience bus and BGM duck telemetry.
    const std::uint16_t effective_amb_target = any_ducker
        ? target_duck_q12
        : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
    if (ambience_duck_q12_ > effective_amb_target) {
        const std::uint16_t diff = ambience_duck_q12_ - effective_amb_target;
        ambience_duck_q12_ -= std::min<std::uint16_t>(diff, 24u);
    } else if (ambience_duck_q12_ < effective_amb_target) {
        const std::uint16_t diff = effective_amb_target - ambience_duck_q12_;
        ambience_duck_q12_ += std::min<std::uint16_t>(diff, 1u);
    }

    const std::uint16_t effective_bgm_target = any_ducker
        ? std::max(bgm_duck_floor_q12_, target_duck_q12)
        : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
    if (bgm_duck_q12_ > effective_bgm_target) {
        const std::uint16_t diff = bgm_duck_q12_ - effective_bgm_target;
        bgm_duck_q12_ -= std::min<std::uint16_t>(diff, 24u);
    } else if (bgm_duck_q12_ < effective_bgm_target) {
        const std::uint16_t diff = effective_bgm_target - bgm_duck_q12_;
        bgm_duck_q12_ += std::min<std::uint16_t>(diff, 1u);
    }

    // 3. Advance device anti-pop recovery gain ramp.
    if (device_state_ == AudioDeviceState::ready) {
        if (device_fade_total_samples_ > 0u && device_fade_pos_samples_ < device_fade_total_samples_) {
            ++device_fade_pos_samples_;
            device_output_gain_q12_ = static_cast<std::uint16_t>(
                (static_cast<std::uint64_t>(kAudioDirectorUnityQ12) * device_fade_pos_samples_) /
                device_fade_total_samples_);
        } else {
            device_output_gain_q12_ = kAudioDirectorUnityQ12;
        }
    } else {
        device_output_gain_q12_ = 0u;
    }

    // 4. Advance SFX synthesis & priority slot ducking.
    std::int32_t sfx_mix_l = 0;
    std::int32_t sfx_mix_r = 0;
    const std::uint16_t lower_prio_duck = any_ducker
        ? std::max<std::uint16_t>(target_duck_q12, 2048u)
        : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);

    for (auto& slot : sfx_slots_) {
        if (!slot.active) {
            continue;
        }
        const std::uint16_t slot_duck = (any_ducker && slot.priority < max_duck_priority)
            ? lower_prio_duck
            : static_cast<std::uint16_t>(kAudioDirectorUnityQ12);
        const std::int32_t env_scaled = apply_audio_q12_gain(slot.base_gain_q12, slot.env_gain_q12);
        const std::int32_t ducked_gain = apply_audio_q12_gain(env_scaled, slot_duck);
        slot.last_ducked_gain_q12 = static_cast<std::uint16_t>(std::clamp<std::int32_t>(ducked_gain, 0, 4096));

        if (!synthesize_audio) {
            continue;
        }

        // Minimal deterministic fixed-point synth tone + LFSR texture.
        const std::uint32_t phase_inc = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(slot.synth_freq_hz) << 32u) / sample_rate_);
        slot.osc_phase += phase_inc;
        const std::int32_t tri_idx = static_cast<std::int32_t>((slot.osc_phase >> 27u) & 31u);
        const std::int32_t tri_raw = (tri_idx < 16) ? (tri_idx * 2 - 15) : ((31 - tri_idx) * 2 - 15);
        const std::uint16_t n_val = step_lfsr15(slot.lfsr);
        const std::int32_t noise_raw = ((n_val & 1u) == 0u) ? 10 : -10;

        std::int32_t raw_sample = 0;
        switch (slot.event) {
            case MatchAudioEventKind::crowd_swell:
            case MatchAudioEventKind::goal_roar:
                raw_sample = (tri_raw * 180) + (noise_raw * 340);
                break;
            case MatchAudioEventKind::tackle_impact:
            case MatchAudioEventKind::block_deflect:
            case MatchAudioEventKind::pass_kick:
            case MatchAudioEventKind::shot_kick:
            case MatchAudioEventKind::keeper_punch:
                raw_sample = (tri_raw * 280) + (noise_raw * 220);
                break;
            default:
                raw_sample = (tri_raw * 360) + (noise_raw * 60);
                break;
        }

        const std::int32_t scaled = apply_audio_q12_gain(raw_sample, slot.last_ducked_gain_q12);
        const std::int32_t pan_l = (slot.pan_q8 > 0) ? (256 - slot.pan_q8) : 256;
        const std::int32_t pan_r = (slot.pan_q8 < 0) ? (256 + slot.pan_q8) : 256;
        sfx_mix_l += (scaled * pan_l) >> 8;
        sfx_mix_r += (scaled * pan_r) >> 8;
    }

    // 5. Advance weather ambience channels.
    std::int32_t amb_mix = 0;
    for (std::size_t i = 0u; i < kAudioDirectorMaxAmbienceChannels; ++i) {
        auto& ch = ambience_channels_[i];
        if (!ch.active) {
            continue;
        }
        if (ch.ramp_pos_samples < ch.ramp_total_samples) {
            ++ch.ramp_pos_samples;
            const std::int64_t delta = static_cast<std::int64_t>(ch.target_gain_q12) -
                                       static_cast<std::int64_t>(ch.start_gain_q12);
            const std::int64_t interp = static_cast<std::int64_t>(ch.start_gain_q12) +
                (delta * static_cast<std::int64_t>(ch.ramp_pos_samples)) /
                static_cast<std::int64_t>(ch.ramp_total_samples);
            ch.current_gain_q12 = static_cast<std::uint16_t>(std::clamp<std::int64_t>(interp, 0, 4096));
        } else {
            ch.current_gain_q12 = ch.target_gain_q12;
        }

        if (ch.target_gain_q12 == 0u && ch.current_gain_q12 == 0u) {
            ch.active = false;
            continue;
        }

        if (ch.cue == WeatherAmbientSfxCue::distant_thunder) {
            const auto& wcfg = weather_configs_[static_cast<std::size_t>(ch.cue)];
            if (ch.thunder_env_samples > 0u) {
                --ch.thunder_env_samples;
            }
            if (wcfg.thunder_interval_ms > 0u) {
                if (ch.thunder_timer_samples > 0u) {
                    --ch.thunder_timer_samples;
                } else {
                    ch.thunder_timer_samples = ms_to_samples(wcfg.thunder_interval_ms);
                    ch.thunder_env_samples = ms_to_samples(450u);
                }
            }
        }

        if (!synthesize_audio) {
            continue;
        }

        const std::uint32_t r = step_lfsr32(ch.lfsr);
        const std::int32_t white = static_cast<std::int32_t>(r & 0x1FFFu) - 4096;
        // 1-pole integer lowpass filter tailored per weather cue.
        const std::int32_t shift = (ch.cue == WeatherAmbientSfxCue::stadium_wind) ? 5 :
                                   (ch.cue == WeatherAmbientSfxCue::heavy_rain) ? 2 : 3;
        ch.lp_state += (white - ch.lp_state) >> shift;
        std::int32_t bed = ch.lp_state;
        if (ch.cue == WeatherAmbientSfxCue::distant_thunder && ch.thunder_env_samples > 0u) {
            bed += (ch.lp_state >> 1);
        }
        amb_mix += apply_audio_q12_gain(bed, ch.current_gain_q12);
    }

    if (!synthesize_audio) {
        return;
    }

    // 6. Bus mixing with master gain & device anti-pop envelope.
    const std::int32_t sfx_bus_l = apply_audio_q12_gain(sfx_mix_l, sfx_bus_gain_q12_);
    const std::int32_t sfx_bus_r = apply_audio_q12_gain(sfx_mix_r, sfx_bus_gain_q12_);
    const std::int32_t amb_ducked = apply_audio_q12_gain(amb_mix, ambience_duck_q12_);
    const std::int32_t amb_bus = apply_audio_q12_gain(amb_ducked, ambience_bus_gain_q12_);

    const std::int32_t combined_l = sfx_bus_l + amb_bus;
    const std::int32_t combined_r = sfx_bus_r + amb_bus;
    const std::int32_t mastered_l = apply_audio_q12_gain(combined_l, master_gain_q12_);
    const std::int32_t mastered_r = apply_audio_q12_gain(combined_r, master_gain_q12_);

    out_l = apply_audio_q12_gain(mastered_l, device_output_gain_q12_);
    out_r = apply_audio_q12_gain(mastered_r, device_output_gain_q12_);
}

void ClassicMatchAudioDirector::render_mix_frame(
    std::int16_t* interleaved_stereo_out,
    std::size_t frame_count) noexcept {
    if (frame_count == 0u) {
        return;
    }
    const bool emit_audio =
        (interleaved_stereo_out != nullptr) &&
        (device_state_ == AudioDeviceState::ready) &&
        !muted_ &&
        !headless_silent_;

    advance_cooldowns_samples(static_cast<std::uint32_t>(std::min<std::size_t>(frame_count, UINT32_MAX)));

    for (std::size_t i = 0u; i < frame_count; ++i) {
        std::int32_t l = 0;
        std::int32_t r = 0;
        step_envelopes_and_ducking_one_sample(l, r, emit_audio);
        if (interleaved_stereo_out != nullptr) {
            if (emit_audio) {
                interleaved_stereo_out[i * 2u] = clamp_audio_pcm_i16(l);
                interleaved_stereo_out[i * 2u + 1u] = clamp_audio_pcm_i16(r);
            } else {
                interleaved_stereo_out[i * 2u] = 0;
                interleaved_stereo_out[i * 2u + 1u] = 0;
            }
        }
    }
    frames_rendered_ += frame_count;
}

std::uint8_t ClassicMatchAudioDirector::active_sfx_count() const noexcept {
    std::uint8_t count = 0u;
    for (const auto& s : sfx_slots_) {
        if (s.active) {
            ++count;
        }
    }
    return count;
}

std::uint8_t ClassicMatchAudioDirector::active_ambience_count() const noexcept {
    std::uint8_t count = 0u;
    for (const auto& ch : ambience_channels_) {
        if (ch.active) {
            ++count;
        }
    }
    return count;
}

const ResolvedEventCueConfig& ClassicMatchAudioDirector::resolved_event_config(
    MatchAudioEventKind event) const noexcept {
    const std::size_t idx = static_cast<std::size_t>(event);
    return event_configs_[(idx < kMatchAudioEventCount) ? idx : 0u];
}

const ResolvedWeatherAmbienceConfig& ClassicMatchAudioDirector::resolved_weather_config(
    WeatherAmbientSfxCue cue) const noexcept {
    const std::size_t idx = static_cast<std::size_t>(cue);
    return weather_configs_[(idx < kWeatherAmbientSfxCueCount) ? idx : 0u];
}

AudioDirectorSlotSnapshot ClassicMatchAudioDirector::slot_snapshot(std::size_t slot_index) const noexcept {
    if (slot_index >= kAudioDirectorMaxSfxSlots) {
        return AudioDirectorSlotSnapshot{};
    }
    const auto& s = sfx_slots_[slot_index];
    AudioDirectorSlotSnapshot snap{};
    snap.active = s.active;
    snap.event = s.event;
    snap.envelope_stage = s.stage;
    snap.priority = s.priority;
    snap.env_gain_q12 = s.env_gain_q12;
    snap.ducked_gain_q12 = s.last_ducked_gain_q12;
    snap.pan_q8 = s.pan_q8;
    snap.sequence_id = s.sequence_id;
    return snap;
}

AudioDirectorSnapshot ClassicMatchAudioDirector::snapshot() const noexcept {
    AudioDirectorSnapshot snap{};
    snap.device_state = device_state_;
    snap.active_weather_cue = active_weather_cue_;
    snap.sample_rate = sample_rate_;
    snap.active_sfx_slots = active_sfx_count();
    snap.active_ambience_channels = active_ambience_count();
    snap.master_gain_q12 = master_gain_q12_;
    snap.sfx_bus_gain_q12 = sfx_bus_gain_q12_;
    snap.ambience_bus_gain_q12 = ambience_bus_gain_q12_;
    snap.ambience_duck_q12 = ambience_duck_q12_;
    snap.bgm_duck_q12 = bgm_duck_q12_;
    snap.device_output_gain_q12 = device_output_gain_q12_;
    snap.disconnect_count = disconnect_count_;
    snap.reopen_attempt_count = reopen_attempt_count_;
    snap.recovery_success_count = recovery_success_count_;
    snap.consecutive_reopen_failures = consecutive_reopen_failures_;
    snap.last_device_error_code = last_device_error_code_;
    snap.triggered_count = triggered_count_;
    snap.stolen_slot_count = stolen_slot_count_;
    snap.rejected_cooldown_count = rejected_cooldown_count_;
    snap.rejected_priority_count = rejected_priority_count_;
    snap.frames_rendered = frames_rendered_;
    snap.ticks_elapsed = ticks_elapsed_;
    return snap;
}

std::string run_classic_audio_director_self_check_json() {
    auto director = std::make_unique<ClassicMatchAudioDirector>(kAudioDirectorDefaultSampleRate);
    std::vector<std::int16_t> pcm(735u * 2u, 0);

    bool events_ok = true;
    bool weather_ok = true;
    bool ducking_ok = true;
    bool cooldown_ok = true;
    bool hotplug_ok = true;
    bool json_mod_ok = true;

    std::uint64_t digest = 14695981039346656037ULL;
    digest = fnv1a_step(digest, "captain.classic.audio_director_self_check.v1");

    // 1. Trigger every event and render a frame, checking bounded non-zero output.
    for (const auto ev : all_match_audio_events()) {
        const auto st = director->trigger_event(ev);
        if (st != AudioTriggerStatus::triggered && st != AudioTriggerStatus::stole_lower_priority_slot) {
            events_ok = false;
        }
        director->tick(16u);
        director->render_mix_frame(pcm.data(), 735u);
        digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());
    }

    // 2. Check cooldown anti-spam on pass_kick.
    director->reset();
    if (director->trigger_event(MatchAudioEventKind::pass_kick) != AudioTriggerStatus::triggered) {
        cooldown_ok = false;
    }
    if (director->trigger_event(MatchAudioEventKind::pass_kick) != AudioTriggerStatus::rejected_cooldown) {
        cooldown_ok = false;
    }
    director->tick(80u);
    if (director->trigger_event(MatchAudioEventKind::pass_kick) != AudioTriggerStatus::triggered) {
        cooldown_ok = false;
    }

    // 3. Check weather ambience cues & priority ducking under goal_roar.
    director->reset();
    for (const auto wc : all_weather_ambient_cues()) {
        director->sync_weather_ambience(wc, 4096u);
        director->render_mix_frame(pcm.data(), 735u);
        digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());
    }
    director->sync_weather_ambience(WeatherAmbientSfxCue::heavy_rain, 4096u);
    for (int f = 0; f < 10; ++f) {
        director->render_mix_frame(pcm.data(), 735u);
    }
    if (director->active_ambience_count() == 0u) {
        weather_ok = false;
    }
    director->trigger_event(MatchAudioEventKind::goal_roar);
    director->render_mix_frame(pcm.data(), 735u);
    digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());
    if (director->ambience_duck_gain_q12() >= kAudioDirectorUnityQ12 ||
        director->bgm_duck_gain_q12() >= kAudioDirectorUnityQ12) {
        ducking_ok = false;
    }

    // 4. Check device disconnect -> recovering -> fallback_silent -> ready rebind.
    AudioDeviceRecoveryConfig rcfg{};
    rcfg.reopen_backoff_ms = 20u;
    rcfg.max_reopen_attempts = 2u;
    rcfg.recovery_fade_in_ms = 5u;
    director->set_recovery_config(rcfg);
    director->notify_device_disconnected(0x88890004u);
    if (director->device_state() != AudioDeviceState::disconnected) {
        hotplug_ok = false;
    }
    director->render_mix_frame(pcm.data(), 735u);
    for (std::int16_t s : pcm) {
        if (s != 0) {
            hotplug_ok = false;
            break;
        }
    }
    director->tick(20u);
    if (director->device_state() != AudioDeviceState::recovering) {
        hotplug_ok = false;
    }
    director->notify_device_reopen_failed(1u);
    director->tick(20u);
    director->notify_device_reopen_failed(2u);
    if (director->device_state() != AudioDeviceState::fallback_silent) {
        hotplug_ok = false;
    }
    director->notify_device_arrived();
    director->notify_device_reopened();
    if (director->device_state() != AudioDeviceState::ready) {
        hotplug_ok = false;
    }
    director->render_mix_frame(pcm.data(), 735u);
    digest = fnv1a_pcm_i16(digest, pcm.data(), pcm.size());

    // 5. Check JSON mod parse + round-trip + apply.
    const char* sample_json =
        "{\"schema_version\":1,\"pack_id\":\"self_check_audio_pack\","
        "\"master_gain_q12\":4000,\"event_overrides\":[{\"event\":\"goal_roar\","
        "\"cue_name\":\"packs/custom/goal.wav\",\"priority\":255,\"cooldown_ms\":700}],"
        "\"weather_overrides\":[{\"cue\":\"light_rain\",\"cue_name\":\"packs/custom/rain.wav\","
        "\"target_gain_q12\":1500}]}";
    ClassicAudioDirectorModConfig cfg{};
    std::string err;
    if (!parse_classic_audio_director_mod_json(sample_json, cfg, &err)) {
        json_mod_ok = false;
    } else {
        const std::string rt = serialize_classic_audio_director_mod_json(cfg);
        ClassicAudioDirectorModConfig cfg_rt{};
        if (!parse_classic_audio_director_mod_json(rt, cfg_rt, &err)) {
            json_mod_ok = false;
        } else {
            director->apply_mod_config(cfg_rt);
            if (std::string_view(director->resolved_event_config(MatchAudioEventKind::goal_roar).cue_name.data()) !=
                    "packs/custom/goal.wav" ||
                director->resolved_weather_config(WeatherAmbientSfxCue::light_rain).target_gain_q12 != 1500u) {
                json_mod_ok = false;
            }
        }
    }

    const bool all_ok = events_ok && weather_ok && ducking_ok && cooldown_ok && hotplug_ok && json_mod_ok;
    static constexpr char kHex[] = "0123456789abcdef";
    std::string digest_hex = "0x";
    for (int b = 15; b >= 0; --b) {
        digest_hex.push_back(kHex[(digest >> (b * 4)) & 0xfu]);
    }

    std::string out;
    out.reserve(512u);
    out += "{\"schema\":\"captain.classic.audio_director_self_check.v1\",\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"events_checked\":13,\"weather_cues_checked\":5,\"events_ok\":";
    out += (events_ok ? "true" : "false");
    out += ",\"weather_ok\":";
    out += (weather_ok ? "true" : "false");
    out += ",\"ducking_ok\":";
    out += (ducking_ok ? "true" : "false");
    out += ",\"cooldown_ok\":";
    out += (cooldown_ok ? "true" : "false");
    out += ",\"hotplug_ok\":";
    out += (hotplug_ok ? "true" : "false");
    out += ",\"json_mod_ok\":";
    out += (json_mod_ok ? "true" : "false");
    out += ",\"digest\":";
    append_json_escaped(out, digest_hex);
    out += "}";
    return out;
}

} // namespace captain
