#include "captain/classic_sprite_animation_timeline.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <limits>
#include <utility>

namespace captain {
namespace {

constexpr std::uint64_t kFnv1aOffsetBasis = 14695981039346656037ULL;
constexpr std::uint64_t kFnv1aPrime = 1099511628211ULL;

std::uint64_t fnv1a_bytes(std::uint64_t h, const void* data, std::size_t len) noexcept {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (std::size_t i = 0u; i < len; ++i) {
        h ^= static_cast<std::uint64_t>(bytes[i]);
        h *= kFnv1aPrime;
    }
    return h;
}

std::uint64_t fnv1a_sv(std::uint64_t h, std::string_view sv) noexcept {
    h = fnv1a_bytes(h, sv.data(), sv.size());
    const unsigned char sep = 0xFFu;
    return fnv1a_bytes(h, &sep, 1u);
}

template <typename T>
std::uint64_t fnv1a_val(std::uint64_t h, const T& v) noexcept {
    return fnv1a_bytes(h, &v, sizeof(T));
}

std::uint64_t hash_id_sv(std::string_view sv) noexcept {
    return fnv1a_sv(kFnv1aOffsetBasis, sv);
}

bool is_valid_utf8(std::string_view s) noexcept {
    std::size_t i = 0u;
    while (i < s.size()) {
        const auto c0 = static_cast<unsigned char>(s[i]);
        if (c0 <= 0x7Fu) {
            ++i;
            continue;
        }
        std::size_t extra = 0u;
        std::uint32_t cp = 0u;
        std::uint32_t min_cp = 0u;
        if ((c0 & 0xE0u) == 0xC0u) {
            extra = 1u;
            cp = c0 & 0x1Fu;
            min_cp = 0x80u;
        } else if ((c0 & 0xF0u) == 0xE0u) {
            extra = 2u;
            cp = c0 & 0x0Fu;
            min_cp = 0x800u;
        } else if ((c0 & 0xF8u) == 0xF0u) {
            extra = 3u;
            cp = c0 & 0x07u;
            min_cp = 0x10000u;
        } else {
            return false;
        }
        if (i + extra >= s.size()) {
            return false;
        }
        for (std::size_t j = 1u; j <= extra; ++j) {
            const auto cj = static_cast<unsigned char>(s[i + j]);
            if ((cj & 0xC0u) != 0x80u) {
                return false;
            }
            cp = (cp << 6u) | (cj & 0x3Fu);
        }
        if (cp < min_cp || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
            return false;
        }
        i += 1u + extra;
    }
    return true;
}

bool is_valid_identifier(std::string_view id) noexcept {
    if (id.empty() || id.size() > kClassicAnimMaxIdBytes || !is_valid_utf8(id)) {
        return false;
    }
    for (unsigned char ch : id) {
        if (ch < 0x20u || ch == 0x7Fu || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            return false;
        }
    }
    return true;
}

bool is_safe_relative_path(std::string_view path) noexcept {
    if (path.size() > kClassicAnimMaxPathBytes || !is_valid_utf8(path)) {
        return false;
    }
    if (path.empty()) {
        return true;
    }
    if (path.front() == '/' || path.find('\\') != std::string_view::npos) {
        return false;
    }
    for (unsigned char ch : path) {
        if (ch < 0x20u || ch == 0x7Fu) {
            return false;
        }
    }
    if (path.size() >= 2u && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':') {
        return false;
    }
    std::size_t pos = 0u;
    while (pos <= path.size()) {
        const std::size_t next = path.find('/', pos);
        const std::string_view seg = (next == std::string_view::npos)
            ? path.substr(pos)
            : path.substr(pos, next - pos);
        if (seg.empty() || seg == "." || seg == "..") {
            return false;
        }
        if (next == std::string_view::npos) {
            break;
        }
        pos = next + 1u;
    }
    return true;
}

void set_error(std::string* error_out, std::string_view msg) {
    if (error_out != nullptr) {
        error_out->assign(msg.data(), msg.size());
    }
}

void append_json_escaped(std::string& out, std::string_view sv) {
    out.push_back('"');
    static constexpr char kHex[] = "0123456789abcdef";
    for (unsigned char c : sv) {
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
                    out.push_back(kHex[(c >> 4u) & 0x0Fu]);
                    out.push_back(kHex[c & 0x0Fu]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

void append_json_i64(std::string& out, std::int64_t val) {
    out += std::to_string(val);
}

void append_json_u64(std::string& out, std::uint64_t val) {
    out += std::to_string(val);
}

class JsonCursor {
public:
    explicit JsonCursor(std::string_view src) noexcept : src_(src) {}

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

    bool consume(char expected) noexcept {
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool peek(char& out) noexcept {
        skip_ws();
        if (pos_ < src_.size()) {
            out = src_[pos_];
            return true;
        }
        return false;
    }

    bool enter_depth(std::string& err) noexcept {
        if (depth_ >= 32u) {
            err = "JSON nesting depth limit exceeded";
            return false;
        }
        ++depth_;
        return true;
    }

    void leave_depth() noexcept {
        if (depth_ > 0u) {
            --depth_;
        }
    }

    bool parse_string(std::string& out, std::string& err) {
        skip_ws();
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            err = "expected JSON string";
            return false;
        }
        ++pos_;
        std::string tmp;
        while (pos_ < src_.size()) {
            const unsigned char c = static_cast<unsigned char>(src_[pos_++]);
            if (c == '"') {
                if (!is_valid_utf8(tmp)) {
                    err = "invalid UTF-8 in JSON string";
                    return false;
                }
                out = std::move(tmp);
                return true;
            }
            if (c < 0x20u) {
                err = "unescaped control character in JSON string";
                return false;
            }
            if (c != '\\') {
                tmp.push_back(static_cast<char>(c));
                continue;
            }
            if (pos_ >= src_.size()) {
                err = "unterminated JSON escape";
                return false;
            }
            const char esc = src_[pos_++];
            switch (esc) {
                case '"': tmp.push_back('"'); break;
                case '\\': tmp.push_back('\\'); break;
                case '/': tmp.push_back('/'); break;
                case 'b': tmp.push_back('\b'); break;
                case 'f': tmp.push_back('\f'); break;
                case 'n': tmp.push_back('\n'); break;
                case 'r': tmp.push_back('\r'); break;
                case 't': tmp.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0u;
                    if (!parse_hex4(cp)) {
                        err = "invalid \\uXXXX escape";
                        return false;
                    }
                    if (cp >= 0xD800u && cp <= 0xDBFFu) {
                        if (pos_ + 2u <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1u] == 'u') {
                            pos_ += 2u;
                            std::uint32_t low = 0u;
                            if (!parse_hex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                                err = "invalid UTF-16 surrogate pair";
                                return false;
                            }
                            cp = 0x10000u + (((cp - 0xD800u) << 10u) | (low - 0xDC00u));
                        } else {
                            err = "unpaired high surrogate";
                            return false;
                        }
                    } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                        err = "unpaired low surrogate";
                        return false;
                    }
                    append_utf8(tmp, cp);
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

    bool parse_bool(bool& out, std::string& err) noexcept {
        skip_ws();
        if (src_.substr(pos_, 4u) == "true") {
            pos_ += 4u;
            out = true;
            return true;
        }
        if (src_.substr(pos_, 5u) == "false") {
            pos_ += 5u;
            out = false;
            return true;
        }
        err = "expected boolean";
        return false;
    }

    bool parse_int64(std::int64_t& out, std::string& err) {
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
            err = "leading zeroes not allowed in JSON integer";
            return false;
        }
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == '.' || src_[pos_] == 'e' || src_[pos_] == 'E')) {
            err = "expected integer, got floating-point literal";
            return false;
        }
        const std::string token(src_.substr(start, pos_ - start));
        if (token == "-0") {
            out = 0;
            return true;
        }
        char* end_ptr = nullptr;
        errno = 0;
        const long long v = std::strtoll(token.c_str(), &end_ptr, 10);
        if (errno != 0 || end_ptr == nullptr || *end_ptr != '\0') {
            err = "integer out of int64 range";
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
    std::size_t depth_ = 0u;
};

struct DepthGuard {
    JsonCursor& cur;
    bool active = false;
    DepthGuard(JsonCursor& c, std::string& err) noexcept : cur(c) {
        active = cur.enter_depth(err);
    }
    ~DepthGuard() noexcept {
        if (active) {
            cur.leave_depth();
        }
    }
    DepthGuard(const DepthGuard&) = delete;
    DepthGuard& operator=(const DepthGuard&) = delete;
};

bool record_unique_key(std::vector<std::string>& seen, const std::string& key, std::string& err) {
    if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
        err = "duplicate JSON key: " + key;
        return false;
    }
    seen.push_back(key);
    return true;
}

bool parse_bounded_i32(
    JsonCursor& cur,
    std::int64_t min_v,
    std::int64_t max_v,
    std::string_view field_name,
    std::int32_t& out,
    std::string& err) {
    std::int64_t v = 0;
    if (!cur.parse_int64(v, err)) {
        return false;
    }
    if (v < min_v || v > max_v) {
        err = std::string(field_name) + " out of range";
        return false;
    }
    out = static_cast<std::int32_t>(v);
    return true;
}

bool parse_sheet_obj(JsonCursor& cur, ClassicAnimAtlasSheetDef& out, std::string& err) {
    DepthGuard dg(cur, err);
    if (!dg.active) return false;
    if (!cur.consume('{')) {
        err = "expected sheet object";
        return false;
    }
    ClassicAnimAtlasSheetDef tmp{};
    std::vector<std::string> seen;
    bool has_id = false;
    bool has_w = false;
    bool has_h = false;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) return false;
            if (!record_unique_key(seen, key, err)) return false;
            if (!cur.consume(':')) {
                err = "expected ':' in sheet object";
                return false;
            }
            if (key == "sheet_id") {
                if (!cur.parse_string(tmp.sheet_id, err)) return false;
                has_id = true;
            } else if (key == "sheet_width") {
                if (!parse_bounded_i32(cur, 1, kClassicAnimMaxSheetDimension, "sheet_width", tmp.sheet_width, err)) {
                    return false;
                }
                has_w = true;
            } else if (key == "sheet_height") {
                if (!parse_bounded_i32(cur, 1, kClassicAnimMaxSheetDimension, "sheet_height", tmp.sheet_height, err)) {
                    return false;
                }
                has_h = true;
            } else if (key == "image_path") {
                if (!cur.parse_string(tmp.image_path, err)) return false;
            } else {
                err = "unknown sheet field: " + key;
                return false;
            }
            if (cur.consume('}')) break;
            if (!cur.consume(',')) {
                err = "expected ',' or '}' in sheet object";
                return false;
            }
        }
    }
    if (!has_id || !has_w || !has_h) {
        err = "sheet object missing required sheet_id, sheet_width, or sheet_height";
        return false;
    }
    out = std::move(tmp);
    return true;
}

bool parse_frame_obj(JsonCursor& cur, ClassicAnimClipFrameDef& out, std::string& err) {
    DepthGuard dg(cur, err);
    if (!dg.active) return false;
    if (!cur.consume('{')) {
        err = "expected frame object";
        return false;
    }
    ClassicAnimClipFrameDef tmp{};
    std::vector<std::string> seen;
    bool has_sheet = false;
    bool has_x = false;
    bool has_y = false;
    bool has_w = false;
    bool has_h = false;
    bool has_dur = false;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) return false;
            if (!record_unique_key(seen, key, err)) return false;
            if (!cur.consume(':')) {
                err = "expected ':' in frame object";
                return false;
            }
            if (key == "sheet_id") {
                if (!cur.parse_string(tmp.sheet_id, err)) return false;
                has_sheet = true;
            } else if (key == "x") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimMaxSheetDimension, "frame.x", tmp.x, err)) return false;
                has_x = true;
            } else if (key == "y") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimMaxSheetDimension, "frame.y", tmp.y, err)) return false;
                has_y = true;
            } else if (key == "w") {
                if (!parse_bounded_i32(cur, 1, kClassicAnimMaxSheetDimension, "frame.w", tmp.w, err)) return false;
                has_w = true;
            } else if (key == "h") {
                if (!parse_bounded_i32(cur, 1, kClassicAnimMaxSheetDimension, "frame.h", tmp.h, err)) return false;
                has_h = true;
            } else if (key == "duration_ticks") {
                std::int32_t d = 0;
                if (!parse_bounded_i32(cur, 1, kClassicAnimMaxFrameDurationTicks, "frame.duration_ticks", d, err)) {
                    return false;
                }
                tmp.duration_ticks = static_cast<std::uint32_t>(d);
                has_dur = true;
            } else if (key == "anchor_x") {
                if (!parse_bounded_i32(cur, -kClassicAnimMaxSheetDimension, kClassicAnimMaxSheetDimension,
                                       "frame.anchor_x", tmp.anchor_x, err)) return false;
            } else if (key == "anchor_y") {
                if (!parse_bounded_i32(cur, -kClassicAnimMaxSheetDimension, kClassicAnimMaxSheetDimension,
                                       "frame.anchor_y", tmp.anchor_y, err)) return false;
            } else if (key == "offset_x_q12") {
                if (!parse_bounded_i32(cur, -kClassicAnimMaxOffsetQ12, kClassicAnimMaxOffsetQ12,
                                       "frame.offset_x_q12", tmp.offset_x_q12, err)) return false;
            } else if (key == "offset_y_q12") {
                if (!parse_bounded_i32(cur, -kClassicAnimMaxOffsetQ12, kClassicAnimMaxOffsetQ12,
                                       "frame.offset_y_q12", tmp.offset_y_q12, err)) return false;
            } else if (key == "scale_x_q12") {
                if (!parse_bounded_i32(cur, kClassicAnimMinScaleQ12, kClassicAnimMaxScaleQ12,
                                       "frame.scale_x_q12", tmp.scale_x_q12, err)) return false;
            } else if (key == "scale_y_q12") {
                if (!parse_bounded_i32(cur, kClassicAnimMinScaleQ12, kClassicAnimMaxScaleQ12,
                                       "frame.scale_y_q12", tmp.scale_y_q12, err)) return false;
            } else if (key == "opacity_q12") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimTimelineQ12Unity,
                                       "frame.opacity_q12", tmp.opacity_q12, err)) return false;
            } else if (key == "flip_x") {
                if (!cur.parse_bool(tmp.flip_x, err)) return false;
            } else if (key == "interpolation") {
                std::string s;
                if (!cur.parse_string(s, err)) return false;
                if (!parse_classic_anim_interp_mode(s, tmp.interpolation)) {
                    err = "invalid frame.interpolation: " + s;
                    return false;
                }
            } else {
                err = "unknown frame field: " + key;
                return false;
            }
            if (cur.consume('}')) break;
            if (!cur.consume(',')) {
                err = "expected ',' or '}' in frame object";
                return false;
            }
        }
    }
    if (!has_sheet || !has_x || !has_y || !has_w || !has_h || !has_dur) {
        err = "frame object missing required sheet_id, x, y, w, h, or duration_ticks";
        return false;
    }
    out = std::move(tmp);
    return true;
}

bool parse_clip_obj(JsonCursor& cur, ClassicAnimClipDef& out, std::string& err) {
    DepthGuard dg(cur, err);
    if (!dg.active) return false;
    if (!cur.consume('{')) {
        err = "expected clip object";
        return false;
    }
    ClassicAnimClipDef tmp{};
    std::vector<std::string> seen;
    bool has_id = false;
    bool has_frames = false;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) return false;
            if (!record_unique_key(seen, key, err)) return false;
            if (!cur.consume(':')) {
                err = "expected ':' in clip object";
                return false;
            }
            if (key == "clip_id") {
                if (!cur.parse_string(tmp.clip_id, err)) return false;
                has_id = true;
            } else if (key == "playback_mode") {
                std::string s;
                if (!cur.parse_string(s, err)) return false;
                if (!parse_classic_anim_playback_mode(s, tmp.playback_mode)) {
                    err = "invalid clip.playback_mode: " + s;
                    return false;
                }
            } else if (key == "ball_spin_ticks_per_phase") {
                std::int32_t v = 0;
                if (!parse_bounded_i32(cur, 0, 600, "clip.ball_spin_ticks_per_phase", v, err)) return false;
                tmp.ball_spin_ticks_per_phase = static_cast<std::uint16_t>(v);
            } else if (key == "ball_spin_phase_count") {
                std::int32_t v = 0;
                if (!parse_bounded_i32(cur, 1, 16, "clip.ball_spin_phase_count", v, err)) return false;
                tmp.ball_spin_phase_count = static_cast<std::uint8_t>(v);
            } else if (key == "frames") {
                DepthGuard arr_dg(cur, err);
                if (!arr_dg.active) return false;
                if (!cur.consume('[')) {
                    err = "expected frames array";
                    return false;
                }
                if (!cur.consume(']')) {
                    while (true) {
                        if (tmp.frames.size() >= kClassicAnimMaxFramesPerClip) {
                            err = "too many frames in clip";
                            return false;
                        }
                        ClassicAnimClipFrameDef fr{};
                        if (!parse_frame_obj(cur, fr, err)) return false;
                        tmp.frames.push_back(std::move(fr));
                        if (cur.consume(']')) break;
                        if (!cur.consume(',')) {
                            err = "expected ',' or ']' in frames array";
                            return false;
                        }
                    }
                }
                has_frames = true;
            } else {
                err = "unknown clip field: " + key;
                return false;
            }
            if (cur.consume('}')) break;
            if (!cur.consume(',')) {
                err = "expected ',' or '}' in clip object";
                return false;
            }
        }
    }
    if (!has_id || !has_frames) {
        err = "clip object missing required clip_id or frames";
        return false;
    }
    out = std::move(tmp);
    return true;
}

bool parse_beat_obj(JsonCursor& cur, ClassicCutInBeatMarkerDef& out, std::string& err) {
    DepthGuard dg(cur, err);
    if (!dg.active) return false;
    if (!cur.consume('{')) {
        err = "expected beat_marker object";
        return false;
    }
    ClassicCutInBeatMarkerDef tmp{};
    std::vector<std::string> seen;
    bool has_kind = false;
    bool has_tick = false;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) return false;
            if (!record_unique_key(seen, key, err)) return false;
            if (!cur.consume(':')) {
                err = "expected ':' in beat_marker object";
                return false;
            }
            if (key == "kind") {
                std::string s;
                if (!cur.parse_string(s, err)) return false;
                if (!parse_classic_cutin_beat_marker_kind(s, tmp.kind) ||
                    tmp.kind == ClassicCutInBeatMarkerKind::none) {
                    err = "invalid beat_marker.kind: " + s;
                    return false;
                }
                has_kind = true;
            } else if (key == "trigger_tick") {
                std::int32_t v = 0;
                if (!parse_bounded_i32(cur, 0, kClassicAnimMaxTimelineDurationTicks,
                                       "beat_marker.trigger_tick", v, err)) return false;
                tmp.trigger_tick = static_cast<std::uint32_t>(v);
                has_tick = true;
            } else if (key == "hitstop_ticks") {
                std::int32_t v = 0;
                if (!parse_bounded_i32(cur, 0, kClassicAnimMaxHitstopTicks,
                                       "beat_marker.hitstop_ticks", v, err)) return false;
                tmp.hitstop_ticks = static_cast<std::uint16_t>(v);
            } else if (key == "shake_amplitude_q12") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimMaxShakeQ12,
                                       "beat_marker.shake_amplitude_q12", tmp.shake_amplitude_q12, err)) {
                    return false;
                }
            } else if (key == "flash_alpha_q12") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimTimelineQ12Unity,
                                       "beat_marker.flash_alpha_q12", tmp.flash_alpha_q12, err)) {
                    return false;
                }
            } else if (key == "split_ratio_q12") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimTimelineQ12Unity,
                                       "beat_marker.split_ratio_q12", tmp.split_ratio_q12, err)) {
                    return false;
                }
            } else {
                err = "unknown beat_marker field: " + key;
                return false;
            }
            if (cur.consume('}')) break;
            if (!cur.consume(',')) {
                err = "expected ',' or '}' in beat_marker object";
                return false;
            }
        }
    }
    if (!has_kind || !has_tick) {
        err = "beat_marker missing required kind or trigger_tick";
        return false;
    }
    out = tmp;
    return true;
}

bool parse_timeline_obj(JsonCursor& cur, ClassicCutInTimelineDef& out, std::string& err) {
    DepthGuard dg(cur, err);
    if (!dg.active) return false;
    if (!cur.consume('{')) {
        err = "expected timeline object";
        return false;
    }
    ClassicCutInTimelineDef tmp{};
    std::vector<std::string> seen;
    bool has_id = false;
    bool has_dur = false;
    bool has_primary = false;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) return false;
            if (!record_unique_key(seen, key, err)) return false;
            if (!cur.consume(':')) {
                err = "expected ':' in timeline object";
                return false;
            }
            if (key == "timeline_id") {
                if (!cur.parse_string(tmp.timeline_id, err)) return false;
                has_id = true;
            } else if (key == "lane_mode") {
                std::string s;
                if (!cur.parse_string(s, err)) return false;
                if (!parse_classic_cutin_lane_mode(s, tmp.lane_mode)) {
                    err = "invalid timeline.lane_mode: " + s;
                    return false;
                }
            } else if (key == "total_duration_ticks") {
                std::int32_t v = 0;
                if (!parse_bounded_i32(cur, 1, kClassicAnimMaxTimelineDurationTicks,
                                       "timeline.total_duration_ticks", v, err)) return false;
                tmp.total_duration_ticks = static_cast<std::uint32_t>(v);
                has_dur = true;
            } else if (key == "loop") {
                if (!cur.parse_bool(tmp.loop, err)) return false;
            } else if (key == "primary_clip_id") {
                if (!cur.parse_string(tmp.primary_clip_id, err)) return false;
                has_primary = true;
            } else if (key == "secondary_clip_id") {
                if (!cur.parse_string(tmp.secondary_clip_id, err)) return false;
            } else if (key == "primary_flip_x") {
                if (!cur.parse_bool(tmp.primary_flip_x, err)) return false;
            } else if (key == "secondary_flip_x") {
                if (!cur.parse_bool(tmp.secondary_flip_x, err)) return false;
            } else if (key == "split_divider_q12") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimTimelineQ12Unity,
                                       "timeline.split_divider_q12", tmp.split_divider_q12, err)) {
                    return false;
                }
            } else if (key == "speed_lines_intensity_q12") {
                if (!parse_bounded_i32(cur, 0, kClassicAnimTimelineQ12Unity,
                                       "timeline.speed_lines_intensity_q12", tmp.speed_lines_intensity_q12, err)) {
                    return false;
                }
            } else if (key == "beat_markers") {
                DepthGuard arr_dg(cur, err);
                if (!arr_dg.active) return false;
                if (!cur.consume('[')) {
                    err = "expected beat_markers array";
                    return false;
                }
                if (!cur.consume(']')) {
                    while (true) {
                        if (tmp.beat_markers.size() >= kClassicAnimMaxBeatsPerTimeline) {
                            err = "too many beat_markers in timeline";
                            return false;
                        }
                        ClassicCutInBeatMarkerDef bm{};
                        if (!parse_beat_obj(cur, bm, err)) return false;
                        tmp.beat_markers.push_back(bm);
                        if (cur.consume(']')) break;
                        if (!cur.consume(',')) {
                            err = "expected ',' or ']' in beat_markers array";
                            return false;
                        }
                    }
                }
            } else {
                err = "unknown timeline field: " + key;
                return false;
            }
            if (cur.consume('}')) break;
            if (!cur.consume(',')) {
                err = "expected ',' or '}' in timeline object";
                return false;
            }
        }
    }
    if (!has_id || !has_dur || !has_primary) {
        err = "timeline missing required timeline_id, total_duration_ticks, or primary_clip_id";
        return false;
    }
    out = std::move(tmp);
    return true;
}

std::int32_t find_sheet_index(const std::vector<ClassicAnimAtlasSheetDef>& sheets, std::string_view id) noexcept {
    for (std::size_t i = 0u; i < sheets.size(); ++i) {
        if (sheets[i].sheet_id == id) {
            return static_cast<std::int32_t>(i);
        }
    }
    return -1;
}

std::int32_t find_clip_index(const std::vector<ClassicAnimClipDef>& clips, std::string_view id) noexcept {
    for (std::size_t i = 0u; i < clips.size(); ++i) {
        if (clips[i].clip_id == id) {
            return static_cast<std::int32_t>(i);
        }
    }
    return -1;
}

std::uint64_t compute_pose_digest(const ClassicSpriteAnimTimelinePoseSample& s) noexcept {
    std::uint64_t h = kFnv1aOffsetBasis;
    h = fnv1a_val(h, s.active);
    h = fnv1a_val(h, s.timeline_mode);
    h = fnv1a_val(h, s.completed);
    h = fnv1a_val(h, s.hitstop_active);
    h = fnv1a_val(h, s.lane_mode);
    h = fnv1a_val(h, s.active_beat);
    h = fnv1a_val(h, s.ball_spin_phase);
    h = fnv1a_val(h, s.ball_spin_phase_count);
    h = fnv1a_val(h, s.hitstop_remaining_ticks);
    h = fnv1a_val(h, s.timeline_index);
    h = fnv1a_val(h, s.timeline_tick);
    h = fnv1a_val(h, s.timeline_duration_ticks);
    h = fnv1a_val(h, s.active_beat_age_ticks);
    h = fnv1a_val(h, s.beat_trigger_count);
    h = fnv1a_val(h, s.ball_spin_subphase_q12);
    h = fnv1a_val(h, s.split_divider_q12);
    h = fnv1a_val(h, s.speed_lines_intensity_q12);
    h = fnv1a_val(h, s.shake_amplitude_q12);
    h = fnv1a_val(h, s.flash_alpha_q12);
    h = fnv1a_val(h, s.timeline_progress_q12);
    auto hash_lane = [&](const ClassicAnimSpritePose& p) noexcept {
        h = fnv1a_val(h, p.valid);
        h = fnv1a_val(h, p.flip_x);
        h = fnv1a_val(h, p.sheet_index);
        h = fnv1a_val(h, p.clip_index);
        h = fnv1a_val(h, p.frame_index);
        h = fnv1a_val(h, p.next_frame_index);
        h = fnv1a_val(h, p.x);
        h = fnv1a_val(h, p.y);
        h = fnv1a_val(h, p.w);
        h = fnv1a_val(h, p.h);
        h = fnv1a_val(h, p.anchor_x);
        h = fnv1a_val(h, p.anchor_y);
        h = fnv1a_val(h, p.offset_x_q12);
        h = fnv1a_val(h, p.offset_y_q12);
        h = fnv1a_val(h, p.scale_x_q12);
        h = fnv1a_val(h, p.scale_y_q12);
        h = fnv1a_val(h, p.opacity_q12);
        h = fnv1a_val(h, p.frame_progress_q12);
        h = fnv1a_val(h, p.clip_progress_q12);
        h = fnv1a_val(h, p.sheet_id_hash);
        h = fnv1a_val(h, p.clip_id_hash);
    };
    hash_lane(s.primary);
    hash_lane(s.secondary);
    return h;
}

} // namespace

std::string_view to_string(ClassicAnimInterpMode mode) noexcept {
    switch (mode) {
        case ClassicAnimInterpMode::step: return "step";
        case ClassicAnimInterpMode::linear: return "linear";
    }
    return "linear";
}

std::string_view to_string(ClassicAnimPlaybackMode mode) noexcept {
    switch (mode) {
        case ClassicAnimPlaybackMode::once: return "once";
        case ClassicAnimPlaybackMode::loop: return "loop";
        case ClassicAnimPlaybackMode::ping_pong: return "ping_pong";
    }
    return "loop";
}

std::string_view to_string(ClassicCutInBeatMarkerKind kind) noexcept {
    switch (kind) {
        case ClassicCutInBeatMarkerKind::none: return "none";
        case ClassicCutInBeatMarkerKind::duel_clash: return "duel_clash";
        case ClassicCutInBeatMarkerKind::charge_peak: return "charge_peak";
        case ClassicCutInBeatMarkerKind::release_impact: return "release_impact";
        case ClassicCutInBeatMarkerKind::keeper_dive_stretch: return "keeper_dive_stretch";
    }
    return "none";
}

std::string_view to_string(ClassicCutInLaneMode mode) noexcept {
    switch (mode) {
        case ClassicCutInLaneMode::single: return "single";
        case ClassicCutInLaneMode::split_screen_duel: return "split_screen_duel";
        case ClassicCutInLaneMode::special_shot_sequence: return "special_shot_sequence";
    }
    return "single";
}

bool parse_classic_anim_interp_mode(std::string_view name, ClassicAnimInterpMode& out_mode) noexcept {
    if (name == "step") {
        out_mode = ClassicAnimInterpMode::step;
        return true;
    }
    if (name == "linear") {
        out_mode = ClassicAnimInterpMode::linear;
        return true;
    }
    return false;
}

bool parse_classic_anim_playback_mode(std::string_view name, ClassicAnimPlaybackMode& out_mode) noexcept {
    if (name == "once") {
        out_mode = ClassicAnimPlaybackMode::once;
        return true;
    }
    if (name == "loop") {
        out_mode = ClassicAnimPlaybackMode::loop;
        return true;
    }
    if (name == "ping_pong") {
        out_mode = ClassicAnimPlaybackMode::ping_pong;
        return true;
    }
    return false;
}

bool parse_classic_cutin_beat_marker_kind(std::string_view name, ClassicCutInBeatMarkerKind& out_kind) noexcept {
    if (name == "none") {
        out_kind = ClassicCutInBeatMarkerKind::none;
        return true;
    }
    if (name == "duel_clash") {
        out_kind = ClassicCutInBeatMarkerKind::duel_clash;
        return true;
    }
    if (name == "charge_peak") {
        out_kind = ClassicCutInBeatMarkerKind::charge_peak;
        return true;
    }
    if (name == "release_impact") {
        out_kind = ClassicCutInBeatMarkerKind::release_impact;
        return true;
    }
    if (name == "keeper_dive_stretch") {
        out_kind = ClassicCutInBeatMarkerKind::keeper_dive_stretch;
        return true;
    }
    return false;
}

bool parse_classic_cutin_lane_mode(std::string_view name, ClassicCutInLaneMode& out_mode) noexcept {
    if (name == "single") {
        out_mode = ClassicCutInLaneMode::single;
        return true;
    }
    if (name == "split_screen_duel") {
        out_mode = ClassicCutInLaneMode::split_screen_duel;
        return true;
    }
    if (name == "special_shot_sequence") {
        out_mode = ClassicCutInLaneMode::special_shot_sequence;
        return true;
    }
    return false;
}

std::int32_t classic_anim_lerp_q12(std::int32_t a, std::int32_t b, std::int32_t t_q12) noexcept {
    if (t_q12 <= 0) {
        return a;
    }
    if (t_q12 >= kClassicAnimTimelineQ12Unity) {
        return b;
    }
    const std::int64_t diff = static_cast<std::int64_t>(b) - static_cast<std::int64_t>(a);
    const std::int64_t delta = (diff * static_cast<std::int64_t>(t_q12)) /
                               static_cast<std::int64_t>(kClassicAnimTimelineQ12Unity);
    return static_cast<std::int32_t>(static_cast<std::int64_t>(a) + delta);
}

bool validate_classic_anim_timeline_mod_pack(
    const ClassicAnimTimelineModPack& pack,
    std::string* error_out) {
    if (pack.format_version != kClassicAnimTimelineFormatVersion) {
        set_error(error_out, "unsupported format_version");
        return false;
    }
    if (!is_valid_identifier(pack.pack_id)) {
        set_error(error_out, "invalid pack_id");
        return false;
    }
    if (pack.target_fps != kClassicAnimTimelineFps) {
        set_error(error_out, "target_fps must be 60");
        return false;
    }
    if (pack.sheets.empty() || pack.sheets.size() > kClassicAnimMaxSheets) {
        set_error(error_out, "sheets count out of bounds 1..128");
        return false;
    }
    if (pack.clips.empty() || pack.clips.size() > kClassicAnimMaxClips) {
        set_error(error_out, "clips count out of bounds 1..512");
        return false;
    }
    if (pack.timelines.size() > kClassicAnimMaxTimelines) {
        set_error(error_out, "timelines count exceeds maximum 256");
        return false;
    }

    for (std::size_t i = 0u; i < pack.sheets.size(); ++i) {
        const auto& s = pack.sheets[i];
        if (!is_valid_identifier(s.sheet_id)) {
            set_error(error_out, "invalid sheet_id");
            return false;
        }
        if (find_sheet_index(pack.sheets, s.sheet_id) != static_cast<std::int32_t>(i)) {
            set_error(error_out, "duplicate sheet_id: " + s.sheet_id);
            return false;
        }
        if (s.sheet_width <= 0 || s.sheet_width > kClassicAnimMaxSheetDimension ||
            s.sheet_height <= 0 || s.sheet_height > kClassicAnimMaxSheetDimension) {
            set_error(error_out, "sheet dimensions out of range for sheet: " + s.sheet_id);
            return false;
        }
        if (!is_safe_relative_path(s.image_path)) {
            set_error(error_out, "unsafe image_path for sheet: " + s.sheet_id);
            return false;
        }
    }

    for (std::size_t i = 0u; i < pack.clips.size(); ++i) {
        const auto& c = pack.clips[i];
        if (!is_valid_identifier(c.clip_id)) {
            set_error(error_out, "invalid clip_id");
            return false;
        }
        if (find_clip_index(pack.clips, c.clip_id) != static_cast<std::int32_t>(i)) {
            set_error(error_out, "duplicate clip_id: " + c.clip_id);
            return false;
        }
        if (c.ball_spin_ticks_per_phase > 600u) {
            set_error(error_out, "ball_spin_ticks_per_phase out of range for clip: " + c.clip_id);
            return false;
        }
        if (c.ball_spin_phase_count == 0u || c.ball_spin_phase_count > 16u) {
            set_error(error_out, "ball_spin_phase_count out of range 1..16 for clip: " + c.clip_id);
            return false;
        }
        if (c.frames.empty() || c.frames.size() > kClassicAnimMaxFramesPerClip) {
            set_error(error_out, "clip frames count out of bounds 1..256 for clip: " + c.clip_id);
            return false;
        }

        std::uint64_t total_ticks = 0u;
        for (const auto& f : c.frames) {
            const std::int32_t sheet_idx = find_sheet_index(pack.sheets, f.sheet_id);
            if (sheet_idx < 0) {
                set_error(error_out, "unknown sheet_id in clip " + c.clip_id + ": " + f.sheet_id);
                return false;
            }
            const auto& sh = pack.sheets[static_cast<std::size_t>(sheet_idx)];
            if (f.x < 0 || f.y < 0 || f.w <= 0 || f.h <= 0) {
                set_error(error_out, "negative origin or non-positive frame dimensions in clip: " + c.clip_id);
                return false;
            }
            const std::int64_t x_end = static_cast<std::int64_t>(f.x) + static_cast<std::int64_t>(f.w);
            const std::int64_t y_end = static_cast<std::int64_t>(f.y) + static_cast<std::int64_t>(f.h);
            if (x_end > static_cast<std::int64_t>(sh.sheet_width) ||
                y_end > static_cast<std::int64_t>(sh.sheet_height)) {
                set_error(error_out, "frame rectangle exceeds sheet bounds in clip: " + c.clip_id);
                return false;
            }
            if (f.duration_ticks == 0u || f.duration_ticks > kClassicAnimMaxFrameDurationTicks) {
                set_error(error_out, "frame duration_ticks must be 1..60000 in clip: " + c.clip_id);
                return false;
            }
            if (f.anchor_x < -kClassicAnimMaxSheetDimension || f.anchor_x > kClassicAnimMaxSheetDimension ||
                f.anchor_y < -kClassicAnimMaxSheetDimension || f.anchor_y > kClassicAnimMaxSheetDimension) {
                set_error(error_out, "frame anchor out of range in clip: " + c.clip_id);
                return false;
            }
            if (f.offset_x_q12 < -kClassicAnimMaxOffsetQ12 || f.offset_x_q12 > kClassicAnimMaxOffsetQ12 ||
                f.offset_y_q12 < -kClassicAnimMaxOffsetQ12 || f.offset_y_q12 > kClassicAnimMaxOffsetQ12) {
                set_error(error_out, "frame offset_q12 out of range in clip: " + c.clip_id);
                return false;
            }
            if (f.scale_x_q12 < kClassicAnimMinScaleQ12 || f.scale_x_q12 > kClassicAnimMaxScaleQ12 ||
                f.scale_y_q12 < kClassicAnimMinScaleQ12 || f.scale_y_q12 > kClassicAnimMaxScaleQ12) {
                set_error(error_out, "frame scale_q12 out of range in clip: " + c.clip_id);
                return false;
            }
            if (f.opacity_q12 < 0 || f.opacity_q12 > kClassicAnimTimelineQ12Unity) {
                set_error(error_out, "frame opacity_q12 out of range 0..4096 in clip: " + c.clip_id);
                return false;
            }
            if (total_ticks > kClassicAnimMaxClipTotalTicks - static_cast<std::uint64_t>(f.duration_ticks)) {
                set_error(error_out, "clip total duration exceeds safe tick ceiling: " + c.clip_id);
                return false;
            }
            total_ticks += static_cast<std::uint64_t>(f.duration_ticks);
        }
        if (c.playback_mode == ClassicAnimPlaybackMode::ping_pong && c.frames.size() >= 3u) {
            std::uint64_t back_ticks = 0u;
            for (std::size_t k = 1u; k + 1u < c.frames.size(); ++k) {
                back_ticks += static_cast<std::uint64_t>(c.frames[k].duration_ticks);
            }
            if (total_ticks > kClassicAnimMaxClipTotalTicks * 2ULL - back_ticks) {
                set_error(error_out, "ping_pong clip cycle exceeds safe tick ceiling: " + c.clip_id);
                return false;
            }
        }
    }

    for (std::size_t i = 0u; i < pack.timelines.size(); ++i) {
        const auto& t = pack.timelines[i];
        if (!is_valid_identifier(t.timeline_id)) {
            set_error(error_out, "invalid timeline_id");
            return false;
        }
        for (std::size_t j = 0u; j < i; ++j) {
            if (pack.timelines[j].timeline_id == t.timeline_id) {
                set_error(error_out, "duplicate timeline_id: " + t.timeline_id);
                return false;
            }
        }
        if (t.total_duration_ticks == 0u || t.total_duration_ticks > kClassicAnimMaxTimelineDurationTicks) {
            set_error(error_out, "timeline total_duration_ticks out of bounds: " + t.timeline_id);
            return false;
        }
        if (find_clip_index(pack.clips, t.primary_clip_id) < 0) {
            set_error(error_out, "unknown primary_clip_id in timeline: " + t.timeline_id);
            return false;
        }
        if (t.lane_mode == ClassicCutInLaneMode::split_screen_duel && t.secondary_clip_id.empty()) {
            set_error(error_out, "split_screen_duel timeline requires secondary_clip_id: " + t.timeline_id);
            return false;
        }
        if (!t.secondary_clip_id.empty() && find_clip_index(pack.clips, t.secondary_clip_id) < 0) {
            set_error(error_out, "unknown secondary_clip_id in timeline: " + t.timeline_id);
            return false;
        }
        if (t.split_divider_q12 < 0 || t.split_divider_q12 > kClassicAnimTimelineQ12Unity ||
            t.speed_lines_intensity_q12 < 0 || t.speed_lines_intensity_q12 > kClassicAnimTimelineQ12Unity) {
            set_error(error_out, "timeline Q12 parameters out of range 0..4096: " + t.timeline_id);
            return false;
        }
        if (t.beat_markers.size() > kClassicAnimMaxBeatsPerTimeline) {
            set_error(error_out, "beat_markers count exceeds 64 in timeline: " + t.timeline_id);
            return false;
        }
        std::uint32_t prev_tick = 0u;
        for (std::size_t b = 0u; b < t.beat_markers.size(); ++b) {
            const auto& bm = t.beat_markers[b];
            if (bm.kind == ClassicCutInBeatMarkerKind::none) {
                set_error(error_out, "beat_marker kind cannot be none in timeline: " + t.timeline_id);
                return false;
            }
            if (bm.trigger_tick >= t.total_duration_ticks) {
                set_error(error_out, "beat_marker trigger_tick >= total_duration_ticks in timeline: " + t.timeline_id);
                return false;
            }
            if (b > 0u && bm.trigger_tick < prev_tick) {
                set_error(error_out, "beat_markers must be non-decreasing in trigger_tick: " + t.timeline_id);
                return false;
            }
            if (bm.hitstop_ticks > kClassicAnimMaxHitstopTicks ||
                bm.shake_amplitude_q12 < 0 || bm.shake_amplitude_q12 > kClassicAnimMaxShakeQ12 ||
                bm.flash_alpha_q12 < 0 || bm.flash_alpha_q12 > kClassicAnimTimelineQ12Unity ||
                bm.split_ratio_q12 < 0 || bm.split_ratio_q12 > kClassicAnimTimelineQ12Unity) {
                set_error(error_out, "beat_marker parameters out of range in timeline: " + t.timeline_id);
                return false;
            }
            prev_tick = bm.trigger_tick;
        }
    }

    set_error(error_out, {});
    return true;
}

bool parse_classic_anim_timeline_mod_json(
    std::string_view json_utf8,
    ClassicAnimTimelineModPack& out_pack,
    std::string* error_out) {
    if (json_utf8.empty() || json_utf8.size() > kClassicAnimMaxModJsonBytes) {
        set_error(error_out, "JSON input empty or exceeds 2 MiB limit");
        return false;
    }

    JsonCursor cur(json_utf8);
    std::string err;
    if (!cur.consume('{')) {
        set_error(error_out, "expected top-level JSON object");
        return false;
    }

    ClassicAnimTimelineModPack tmp{};
    std::vector<std::string> seen;
    bool has_pack_id = false;
    bool has_sheets = false;
    bool has_clips = false;

    if (!cur.consume('}')) {
        while (true) {
            std::string key;
            if (!cur.parse_string(key, err)) {
                set_error(error_out, err);
                return false;
            }
            if (!record_unique_key(seen, key, err)) {
                set_error(error_out, err);
                return false;
            }
            if (!cur.consume(':')) {
                set_error(error_out, "expected ':' at top level");
                return false;
            }
            if (key == "format_version") {
                std::int32_t v = 0;
                if (!parse_bounded_i32(cur, 1, 1000, "format_version", v, err)) {
                    set_error(error_out, err);
                    return false;
                }
                tmp.format_version = static_cast<std::uint32_t>(v);
            } else if (key == "pack_id") {
                if (!cur.parse_string(tmp.pack_id, err)) {
                    set_error(error_out, err);
                    return false;
                }
                has_pack_id = true;
            } else if (key == "target_fps") {
                std::int32_t v = 0;
                if (!parse_bounded_i32(cur, 1, 240, "target_fps", v, err)) {
                    set_error(error_out, err);
                    return false;
                }
                tmp.target_fps = static_cast<std::uint16_t>(v);
            } else if (key == "sheets") {
                DepthGuard dg(cur, err);
                if (!dg.active || !cur.consume('[')) {
                    set_error(error_out, err.empty() ? "expected sheets array" : err);
                    return false;
                }
                if (!cur.consume(']')) {
                    while (true) {
                        if (tmp.sheets.size() >= kClassicAnimMaxSheets) {
                            set_error(error_out, "too many sheets");
                            return false;
                        }
                        ClassicAnimAtlasSheetDef sh{};
                        if (!parse_sheet_obj(cur, sh, err)) {
                            set_error(error_out, err);
                            return false;
                        }
                        tmp.sheets.push_back(std::move(sh));
                        if (cur.consume(']')) break;
                        if (!cur.consume(',')) {
                            set_error(error_out, "expected ',' or ']' in sheets array");
                            return false;
                        }
                    }
                }
                has_sheets = true;
            } else if (key == "clips") {
                DepthGuard dg(cur, err);
                if (!dg.active || !cur.consume('[')) {
                    set_error(error_out, err.empty() ? "expected clips array" : err);
                    return false;
                }
                if (!cur.consume(']')) {
                    while (true) {
                        if (tmp.clips.size() >= kClassicAnimMaxClips) {
                            set_error(error_out, "too many clips");
                            return false;
                        }
                        ClassicAnimClipDef cl{};
                        if (!parse_clip_obj(cur, cl, err)) {
                            set_error(error_out, err);
                            return false;
                        }
                        tmp.clips.push_back(std::move(cl));
                        if (cur.consume(']')) break;
                        if (!cur.consume(',')) {
                            set_error(error_out, "expected ',' or ']' in clips array");
                            return false;
                        }
                    }
                }
                has_clips = true;
            } else if (key == "timelines") {
                DepthGuard dg(cur, err);
                if (!dg.active || !cur.consume('[')) {
                    set_error(error_out, err.empty() ? "expected timelines array" : err);
                    return false;
                }
                if (!cur.consume(']')) {
                    while (true) {
                        if (tmp.timelines.size() >= kClassicAnimMaxTimelines) {
                            set_error(error_out, "too many timelines");
                            return false;
                        }
                        ClassicCutInTimelineDef tl{};
                        if (!parse_timeline_obj(cur, tl, err)) {
                            set_error(error_out, err);
                            return false;
                        }
                        tmp.timelines.push_back(std::move(tl));
                        if (cur.consume(']')) break;
                        if (!cur.consume(',')) {
                            set_error(error_out, "expected ',' or ']' in timelines array");
                            return false;
                        }
                    }
                }
            } else {
                set_error(error_out, "unknown top-level field: " + key);
                return false;
            }

            if (cur.consume('}')) break;
            if (!cur.consume(',')) {
                set_error(error_out, "expected ',' or '}' at top level");
                return false;
            }
        }
    }

    if (!cur.at_end()) {
        set_error(error_out, "unexpected trailing content after JSON root");
        return false;
    }
    if (!has_pack_id || !has_sheets || !has_clips) {
        set_error(error_out, "top-level JSON missing required pack_id, sheets, or clips");
        return false;
    }

    if (!validate_classic_anim_timeline_mod_pack(tmp, &err)) {
        set_error(error_out, err);
        return false;
    }

    out_pack = std::move(tmp);
    set_error(error_out, {});
    return true;
}

std::string serialize_classic_anim_timeline_mod_json(const ClassicAnimTimelineModPack& pack) {
    std::string out;
    out.reserve(1024u);
    out += "{\"format_version\":";
    append_json_u64(out, pack.format_version);
    out += ",\"pack_id\":";
    append_json_escaped(out, pack.pack_id);
    out += ",\"target_fps\":";
    append_json_u64(out, pack.target_fps);

    out += ",\"sheets\":[";
    for (std::size_t i = 0u; i < pack.sheets.size(); ++i) {
        if (i > 0u) out.push_back(',');
        const auto& s = pack.sheets[i];
        out += "{\"sheet_id\":";
        append_json_escaped(out, s.sheet_id);
        out += ",\"sheet_width\":";
        append_json_i64(out, s.sheet_width);
        out += ",\"sheet_height\":";
        append_json_i64(out, s.sheet_height);
        if (!s.image_path.empty()) {
            out += ",\"image_path\":";
            append_json_escaped(out, s.image_path);
        }
        out.push_back('}');
    }

    out += "],\"clips\":[";
    for (std::size_t i = 0u; i < pack.clips.size(); ++i) {
        if (i > 0u) out.push_back(',');
        const auto& c = pack.clips[i];
        out += "{\"clip_id\":";
        append_json_escaped(out, c.clip_id);
        out += ",\"playback_mode\":";
        append_json_escaped(out, to_string(c.playback_mode));
        out += ",\"ball_spin_ticks_per_phase\":";
        append_json_u64(out, c.ball_spin_ticks_per_phase);
        out += ",\"ball_spin_phase_count\":";
        append_json_u64(out, c.ball_spin_phase_count);
        out += ",\"frames\":[";
        for (std::size_t f_idx = 0u; f_idx < c.frames.size(); ++f_idx) {
            if (f_idx > 0u) out.push_back(',');
            const auto& f = c.frames[f_idx];
            out += "{\"sheet_id\":";
            append_json_escaped(out, f.sheet_id);
            out += ",\"x\":";
            append_json_i64(out, f.x);
            out += ",\"y\":";
            append_json_i64(out, f.y);
            out += ",\"w\":";
            append_json_i64(out, f.w);
            out += ",\"h\":";
            append_json_i64(out, f.h);
            out += ",\"duration_ticks\":";
            append_json_u64(out, f.duration_ticks);
            out += ",\"anchor_x\":";
            append_json_i64(out, f.anchor_x);
            out += ",\"anchor_y\":";
            append_json_i64(out, f.anchor_y);
            out += ",\"offset_x_q12\":";
            append_json_i64(out, f.offset_x_q12);
            out += ",\"offset_y_q12\":";
            append_json_i64(out, f.offset_y_q12);
            out += ",\"scale_x_q12\":";
            append_json_i64(out, f.scale_x_q12);
            out += ",\"scale_y_q12\":";
            append_json_i64(out, f.scale_y_q12);
            out += ",\"opacity_q12\":";
            append_json_i64(out, f.opacity_q12);
            out += ",\"flip_x\":";
            out += (f.flip_x ? "true" : "false");
            out += ",\"interpolation\":";
            append_json_escaped(out, to_string(f.interpolation));
            out.push_back('}');
        }
        out += "]}";
    }

    out += "],\"timelines\":[";
    for (std::size_t i = 0u; i < pack.timelines.size(); ++i) {
        if (i > 0u) out.push_back(',');
        const auto& t = pack.timelines[i];
        out += "{\"timeline_id\":";
        append_json_escaped(out, t.timeline_id);
        out += ",\"lane_mode\":";
        append_json_escaped(out, to_string(t.lane_mode));
        out += ",\"total_duration_ticks\":";
        append_json_u64(out, t.total_duration_ticks);
        out += ",\"loop\":";
        out += (t.loop ? "true" : "false");
        out += ",\"primary_clip_id\":";
        append_json_escaped(out, t.primary_clip_id);
        if (!t.secondary_clip_id.empty()) {
            out += ",\"secondary_clip_id\":";
            append_json_escaped(out, t.secondary_clip_id);
        }
        out += ",\"primary_flip_x\":";
        out += (t.primary_flip_x ? "true" : "false");
        out += ",\"secondary_flip_x\":";
        out += (t.secondary_flip_x ? "true" : "false");
        out += ",\"split_divider_q12\":";
        append_json_i64(out, t.split_divider_q12);
        out += ",\"speed_lines_intensity_q12\":";
        append_json_i64(out, t.speed_lines_intensity_q12);
        out += ",\"beat_markers\":[";
        for (std::size_t b_idx = 0u; b_idx < t.beat_markers.size(); ++b_idx) {
            if (b_idx > 0u) out.push_back(',');
            const auto& bm = t.beat_markers[b_idx];
            out += "{\"kind\":";
            append_json_escaped(out, to_string(bm.kind));
            out += ",\"trigger_tick\":";
            append_json_u64(out, bm.trigger_tick);
            out += ",\"hitstop_ticks\":";
            append_json_u64(out, bm.hitstop_ticks);
            out += ",\"shake_amplitude_q12\":";
            append_json_i64(out, bm.shake_amplitude_q12);
            out += ",\"flash_alpha_q12\":";
            append_json_i64(out, bm.flash_alpha_q12);
            out += ",\"split_ratio_q12\":";
            append_json_i64(out, bm.split_ratio_q12);
            out.push_back('}');
        }
        out += "]}";
    }
    out += "]}";
    return out;
}

ClassicAnimTimelineModPack build_minimal_synthetic_anim_timeline_pack() {
    ClassicAnimTimelineModPack pack{};
    pack.format_version = kClassicAnimTimelineFormatVersion;
    pack.pack_id = "synthetic.foundation.anim_timeline";
    pack.target_fps = kClassicAnimTimelineFps;

    pack.sheets.push_back({"synthetic_sheet", 128, 64, "assets/synthetic/sheet.png"});

    ClassicAnimClipDef stride{};
    stride.clip_id = "synthetic_stride";
    stride.playback_mode = ClassicAnimPlaybackMode::loop;
    stride.ball_spin_ticks_per_phase = 4u;
    stride.ball_spin_phase_count = 4u;
    stride.frames.push_back({"synthetic_sheet", 0, 0, 16, 16, 6u, 8, 16, 0, 0, 4096, 4096, 4096, false,
                             ClassicAnimInterpMode::linear});
    stride.frames.push_back({"synthetic_sheet", 16, 0, 16, 16, 6u, 8, 16, 4096, -2048, 4608, 3840, 4096, false,
                             ClassicAnimInterpMode::linear});
    stride.frames.push_back({"synthetic_sheet", 32, 0, 16, 16, 6u, 8, 16, 8192, 0, 4096, 4096, 4096, false,
                             ClassicAnimInterpMode::linear});
    pack.clips.push_back(std::move(stride));

    ClassicAnimClipDef pingpong_clip{};
    pingpong_clip.clip_id = "synthetic_guard";
    pingpong_clip.playback_mode = ClassicAnimPlaybackMode::ping_pong;
    pingpong_clip.ball_spin_ticks_per_phase = 4u;
    pingpong_clip.ball_spin_phase_count = 4u;
    pingpong_clip.frames.push_back({"synthetic_sheet", 0, 16, 16, 16, 4u, 8, 16, 0, 0, 4096, 4096, 4096, false,
                                    ClassicAnimInterpMode::linear});
    pingpong_clip.frames.push_back({"synthetic_sheet", 16, 16, 16, 16, 4u, 8, 16, 0, -4096, 4096, 4096, 4096, false,
                                    ClassicAnimInterpMode::linear});
    pingpong_clip.frames.push_back({"synthetic_sheet", 32, 16, 16, 16, 4u, 8, 16, 0, -8192, 4096, 4096, 4096, false,
                                    ClassicAnimInterpMode::step});
    pack.clips.push_back(std::move(pingpong_clip));

    ClassicCutInTimelineDef duel_tl{};
    duel_tl.timeline_id = "synthetic_duel_cutin";
    duel_tl.lane_mode = ClassicCutInLaneMode::split_screen_duel;
    duel_tl.total_duration_ticks = 48u;
    duel_tl.loop = false;
    duel_tl.primary_clip_id = "synthetic_stride";
    duel_tl.secondary_clip_id = "synthetic_guard";
    duel_tl.primary_flip_x = false;
    duel_tl.secondary_flip_x = true;
    duel_tl.split_divider_q12 = 2048;
    duel_tl.speed_lines_intensity_q12 = 3072;
    duel_tl.beat_markers.push_back({ClassicCutInBeatMarkerKind::duel_clash, 0u, 2u, 8192, 2048, 2048});
    duel_tl.beat_markers.push_back({ClassicCutInBeatMarkerKind::charge_peak, 12u, 0u, 12288, 3072, 2560});
    duel_tl.beat_markers.push_back({ClassicCutInBeatMarkerKind::release_impact, 24u, 4u, 16384, 4096, 2048});
    duel_tl.beat_markers.push_back({ClassicCutInBeatMarkerKind::keeper_dive_stretch, 36u, 0u, 8192, 1024, 1536});
    pack.timelines.push_back(std::move(duel_tl));

    return pack;
}

bool ClassicSpriteAnimTimelinePlayer::load_mod_pack(
    const ClassicAnimTimelineModPack& pack,
    std::string* error_out) {
    std::string err;
    if (!validate_classic_anim_timeline_mod_pack(pack, &err)) {
        set_error(error_out, err);
        return false;
    }

    std::vector<CompiledSheet> new_sheets;
    new_sheets.reserve(pack.sheets.size());
    for (const auto& s : pack.sheets) {
        CompiledSheet cs{};
        cs.id = s.sheet_id;
        cs.id_hash = hash_id_sv(s.sheet_id);
        cs.width = s.sheet_width;
        cs.height = s.sheet_height;
        new_sheets.push_back(std::move(cs));
    }

    std::size_t total_frames = 0u;
    for (const auto& c : pack.clips) {
        total_frames += c.frames.size();
    }
    std::vector<CompiledFrame> new_frames;
    new_frames.reserve(total_frames);

    std::vector<CompiledClip> new_clips;
    new_clips.reserve(pack.clips.size());
    for (const auto& c : pack.clips) {
        CompiledClip cc{};
        cc.id = c.clip_id;
        cc.id_hash = hash_id_sv(c.clip_id);
        cc.frame_offset = new_frames.size();
        cc.frame_count = c.frames.size();
        cc.playback_mode = c.playback_mode;
        cc.ball_spin_ticks_per_phase = c.ball_spin_ticks_per_phase;
        cc.ball_spin_phase_count = c.ball_spin_phase_count;

        std::uint64_t running = 0u;
        for (const auto& f : c.frames) {
            const std::int32_t s_idx = find_sheet_index(pack.sheets, f.sheet_id);
            CompiledFrame cf{};
            cf.sheet_index = static_cast<std::uint16_t>(s_idx);
            cf.x = f.x;
            cf.y = f.y;
            cf.w = f.w;
            cf.h = f.h;
            cf.duration_ticks = f.duration_ticks;
            cf.start_tick = running;
            running += static_cast<std::uint64_t>(f.duration_ticks);
            cf.end_tick = running;
            cf.anchor_x = f.anchor_x;
            cf.anchor_y = f.anchor_y;
            cf.offset_x_q12 = f.offset_x_q12;
            cf.offset_y_q12 = f.offset_y_q12;
            cf.scale_x_q12 = f.scale_x_q12;
            cf.scale_y_q12 = f.scale_y_q12;
            cf.opacity_q12 = f.opacity_q12;
            cf.flip_x = f.flip_x;
            cf.interpolation = f.interpolation;
            new_frames.push_back(cf);
        }
        cc.total_duration_ticks = running;
        cc.cycle_ticks = running;
        if (c.playback_mode == ClassicAnimPlaybackMode::ping_pong && c.frames.size() >= 3u) {
            std::uint64_t back_ticks = 0u;
            for (std::size_t k = 1u; k + 1u < c.frames.size(); ++k) {
                back_ticks += static_cast<std::uint64_t>(c.frames[k].duration_ticks);
            }
            cc.cycle_ticks += back_ticks;
        }
        new_clips.push_back(std::move(cc));
    }

    std::size_t total_beats = 0u;
    for (const auto& t : pack.timelines) {
        total_beats += t.beat_markers.size();
    }
    std::vector<CompiledBeatMarker> new_beats;
    new_beats.reserve(total_beats);

    std::vector<CompiledTimeline> new_timelines;
    new_timelines.reserve(pack.timelines.size());
    for (const auto& t : pack.timelines) {
        CompiledTimeline ct{};
        ct.id = t.timeline_id;
        ct.id_hash = hash_id_sv(t.timeline_id);
        ct.lane_mode = t.lane_mode;
        ct.total_duration_ticks = t.total_duration_ticks;
        ct.loop = t.loop;
        ct.primary_clip_index = static_cast<std::uint16_t>(find_clip_index(pack.clips, t.primary_clip_id));
        if (!t.secondary_clip_id.empty()) {
            ct.has_secondary_clip = true;
            ct.secondary_clip_index = static_cast<std::uint16_t>(find_clip_index(pack.clips, t.secondary_clip_id));
        }
        ct.primary_flip_x = t.primary_flip_x;
        ct.secondary_flip_x = t.secondary_flip_x;
        ct.split_divider_q12 = t.split_divider_q12;
        ct.speed_lines_intensity_q12 = t.speed_lines_intensity_q12;
        ct.beat_offset = new_beats.size();
        ct.beat_count = t.beat_markers.size();

        std::uint64_t cycle_hitstop = 0u;
        std::size_t idx_b = 0u;
        while (idx_b < t.beat_markers.size()) {
            const std::uint32_t tick_group = t.beat_markers[idx_b].trigger_tick;
            std::uint16_t max_hs = 0u;
            while (idx_b < t.beat_markers.size() && t.beat_markers[idx_b].trigger_tick == tick_group) {
                const auto& bm = t.beat_markers[idx_b];
                CompiledBeatMarker cbm{};
                cbm.kind = bm.kind;
                cbm.trigger_tick = bm.trigger_tick;
                cbm.hitstop_ticks = bm.hitstop_ticks;
                cbm.shake_amplitude_q12 = bm.shake_amplitude_q12;
                cbm.flash_alpha_q12 = bm.flash_alpha_q12;
                cbm.split_ratio_q12 = bm.split_ratio_q12;
                new_beats.push_back(cbm);
                if (bm.hitstop_ticks > max_hs) {
                    max_hs = bm.hitstop_ticks;
                }
                ++idx_b;
            }
            cycle_hitstop += static_cast<std::uint64_t>(max_hs);
        }
        ct.hitstop_ticks_per_cycle = cycle_hitstop;
        new_timelines.push_back(std::move(ct));
    }

    sheets_ = std::move(new_sheets);
    frames_ = std::move(new_frames);
    clips_ = std::move(new_clips);
    beats_ = std::move(new_beats);
    timelines_ = std::move(new_timelines);
    loaded_ = true;

    reset_playback();
    if (!clips_.empty()) {
        play_clip_by_index(0u);
    }
    set_error(error_out, {});
    return true;
}

bool ClassicSpriteAnimTimelinePlayer::load_minimal_synthetic_pack() {
    const auto pack = build_minimal_synthetic_anim_timeline_pack();
    return load_mod_pack(pack, nullptr);
}

void ClassicSpriteAnimTimelinePlayer::clear() noexcept {
    loaded_ = false;
    sheets_.clear();
    frames_.clear();
    clips_.clear();
    beats_.clear();
    timelines_.clear();
    reset_playback();
}

std::string_view ClassicSpriteAnimTimelinePlayer::sheet_id(std::size_t index) const noexcept {
    if (index >= sheets_.size()) {
        return {};
    }
    return sheets_[index].id;
}

std::string_view ClassicSpriteAnimTimelinePlayer::clip_id(std::size_t index) const noexcept {
    if (index >= clips_.size()) {
        return {};
    }
    return clips_[index].id;
}

std::string_view ClassicSpriteAnimTimelinePlayer::timeline_id(std::size_t index) const noexcept {
    if (index >= timelines_.size()) {
        return {};
    }
    return timelines_[index].id;
}

void ClassicSpriteAnimTimelinePlayer::reset_playback() noexcept {
    active_ = false;
    timeline_mode_ = false;
    active_clip_index_ = 0u;
    active_timeline_index_ = 0u;
    primary_clip_tick_ = 0u;
    secondary_clip_tick_ = 0u;
    timeline_tick_ = 0u;
    timeline_completed_ = false;
    timeline_at_cycle_start_ = false;
    hitstop_remaining_ticks_ = 0u;
    primary_actor_flip_x_ = false;
    secondary_actor_flip_x_ = false;
    ball_spin_speed_q12_ = kClassicAnimTimelineQ12Unity;
    ball_spin_accum_q12_ = 0u;
    fired_beats_mask_ = 0u;
    active_beat_ = ClassicCutInBeatMarkerKind::none;
    last_triggered_beat_ = ClassicCutInBeatMarkerKind::none;
    triggered_beat_mask_ = 0u;
    active_beat_trigger_tick_ = 0u;
    beat_trigger_count_ = 0u;
    active_beat_shake_q12_ = 0;
    active_beat_flash_q12_ = 0;
    active_beat_split_q12_ = 2048;
}

bool ClassicSpriteAnimTimelinePlayer::play_clip(std::string_view clip_id_sv) noexcept {
    for (std::size_t i = 0u; i < clips_.size(); ++i) {
        if (std::string_view(clips_[i].id) == clip_id_sv) {
            return play_clip_by_index(i);
        }
    }
    return false;
}

bool ClassicSpriteAnimTimelinePlayer::play_clip_by_index(std::size_t clip_idx) noexcept {
    if (!loaded_ || clip_idx >= clips_.size()) {
        return false;
    }
    reset_playback();
    active_ = true;
    timeline_mode_ = false;
    active_clip_index_ = static_cast<std::uint16_t>(clip_idx);
    return true;
}

bool ClassicSpriteAnimTimelinePlayer::play_timeline(std::string_view timeline_id_sv) noexcept {
    for (std::size_t i = 0u; i < timelines_.size(); ++i) {
        if (std::string_view(timelines_[i].id) == timeline_id_sv) {
            return play_timeline_by_index(i);
        }
    }
    return false;
}

bool ClassicSpriteAnimTimelinePlayer::play_timeline_by_index(std::size_t timeline_idx) noexcept {
    if (!loaded_ || timeline_idx >= timelines_.size()) {
        return false;
    }
    reset_playback();
    const auto& tl = timelines_[timeline_idx];
    active_ = true;
    timeline_mode_ = true;
    active_timeline_index_ = static_cast<std::uint16_t>(timeline_idx);
    active_clip_index_ = tl.primary_clip_index;
    primary_actor_flip_x_ = tl.primary_flip_x;
    secondary_actor_flip_x_ = tl.secondary_flip_x;
    active_beat_split_q12_ = tl.split_divider_q12;
    fire_beats_at_tick(timeline_idx, 0u);
    return true;
}

void ClassicSpriteAnimTimelinePlayer::set_primary_facing_flip_x(bool flip_x) noexcept {
    primary_actor_flip_x_ = flip_x;
}

void ClassicSpriteAnimTimelinePlayer::set_secondary_facing_flip_x(bool flip_x) noexcept {
    secondary_actor_flip_x_ = flip_x;
}

void ClassicSpriteAnimTimelinePlayer::set_ball_spin_speed_q12(std::int32_t speed_q12) noexcept {
    if (speed_q12 < 0) {
        ball_spin_speed_q12_ = 0;
    } else if (speed_q12 > kClassicAnimMaxSpinSpeedQ12) {
        ball_spin_speed_q12_ = kClassicAnimMaxSpinSpeedQ12;
    } else {
        ball_spin_speed_q12_ = speed_q12;
    }
}

void ClassicSpriteAnimTimelinePlayer::trigger_hitstop(std::uint16_t freeze_ticks) noexcept {
    const std::uint16_t clamped = std::min<std::uint16_t>(freeze_ticks, kClassicAnimMaxHitstopTicks);
    if (clamped > hitstop_remaining_ticks_) {
        hitstop_remaining_ticks_ = clamped;
    }
}

void ClassicSpriteAnimTimelinePlayer::clear_hitstop() noexcept {
    hitstop_remaining_ticks_ = 0u;
}

void ClassicSpriteAnimTimelinePlayer::advance_non_hitstop_clip(
    std::size_t clip_idx,
    std::uint64_t& tick_state,
    std::uint64_t delta) const noexcept {
    if (clip_idx >= clips_.size() || delta == 0u) {
        return;
    }
    const auto& clip = clips_[clip_idx];
    if (clip.playback_mode == ClassicAnimPlaybackMode::once) {
        if (tick_state < clip.total_duration_ticks) {
            const std::uint64_t rem = clip.total_duration_ticks - tick_state;
            tick_state += (delta < rem) ? delta : rem;
        }
    } else {
        const std::uint64_t cyc = (clip.cycle_ticks > 0u) ? clip.cycle_ticks : 1u;
        tick_state = (tick_state + (delta % cyc)) % cyc;
    }
}

void ClassicSpriteAnimTimelinePlayer::advance_ball_spin(std::uint64_t delta) noexcept {
    if (delta == 0u || ball_spin_speed_q12_ <= 0 || active_clip_index_ >= clips_.size()) {
        return;
    }
    const auto& clip = clips_[active_clip_index_];
    if (clip.ball_spin_ticks_per_phase == 0u || clip.ball_spin_phase_count == 0u) {
        return;
    }
    const std::uint64_t phase_period_q12 =
        static_cast<std::uint64_t>(clip.ball_spin_ticks_per_phase) *
        static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity);
    const std::uint64_t full_period_q12 =
        static_cast<std::uint64_t>(clip.ball_spin_phase_count) * phase_period_q12;
    const std::uint64_t speed = static_cast<std::uint64_t>(ball_spin_speed_q12_);
    const std::uint64_t delta_mod = delta % full_period_q12;
    const std::uint64_t add_q12 = (delta_mod * speed) % full_period_q12;
    ball_spin_accum_q12_ = (ball_spin_accum_q12_ + add_q12) % full_period_q12;
}

void ClassicSpriteAnimTimelinePlayer::fire_beats_at_tick(std::size_t timeline_idx, std::uint32_t tick) noexcept {
    if (timeline_idx >= timelines_.size()) {
        return;
    }
    const auto& tl = timelines_[timeline_idx];
    for (std::size_t i = 0u; i < tl.beat_count; ++i) {
        const std::uint64_t bit = (1ULL << i);
        if ((fired_beats_mask_ & bit) != 0u) {
            continue;
        }
        const auto& bm = beats_[tl.beat_offset + i];
        if (bm.trigger_tick == tick) {
            fired_beats_mask_ |= bit;
            active_beat_ = bm.kind;
            last_triggered_beat_ = bm.kind;
            triggered_beat_mask_ |= classic_cutin_beat_bit(bm.kind);
            active_beat_trigger_tick_ = bm.trigger_tick;
            if (beat_trigger_count_ < std::numeric_limits<std::uint32_t>::max()) {
                ++beat_trigger_count_;
            }
            active_beat_shake_q12_ = bm.shake_amplitude_q12;
            active_beat_flash_q12_ = bm.flash_alpha_q12;
            active_beat_split_q12_ = bm.split_ratio_q12;
            if (bm.hitstop_ticks > hitstop_remaining_ticks_) {
                hitstop_remaining_ticks_ = bm.hitstop_ticks;
            }
        }
    }
}

void ClassicSpriteAnimTimelinePlayer::advance(std::uint32_t delta_ticks) noexcept {
    if (!loaded_ || !active_ || delta_ticks == 0u) {
        return;
    }
    last_triggered_beat_ = ClassicCutInBeatMarkerKind::none;
    triggered_beat_mask_ = 0u;

    std::uint64_t remaining = static_cast<std::uint64_t>(delta_ticks);
    while (remaining > 0u) {
        if (hitstop_remaining_ticks_ > 0u) {
            const std::uint64_t hs = static_cast<std::uint64_t>(hitstop_remaining_ticks_);
            const std::uint64_t consume = (remaining < hs) ? remaining : hs;
            hitstop_remaining_ticks_ = static_cast<std::uint16_t>(hs - consume);
            remaining -= consume;
            continue;
        }

        if (!timeline_mode_) {
            advance_non_hitstop_clip(active_clip_index_, primary_clip_tick_, remaining);
            advance_ball_spin(remaining);
            remaining = 0u;
            break;
        }

        const auto& tl = timelines_[active_timeline_index_];
        if (!tl.loop && timeline_completed_) {
            remaining = 0u;
            break;
        }

        if (tl.loop && timeline_at_cycle_start_) {
            const std::uint64_t full_cycle =
                static_cast<std::uint64_t>(tl.total_duration_ticks) + tl.hitstop_ticks_per_cycle;
            if (full_cycle > 0u && remaining >= full_cycle) {
                const std::uint64_t k = remaining / full_cycle;
                const std::uint64_t non_hs_advance = k * static_cast<std::uint64_t>(tl.total_duration_ticks);
                advance_non_hitstop_clip(tl.primary_clip_index, primary_clip_tick_, non_hs_advance);
                if (tl.has_secondary_clip) {
                    advance_non_hitstop_clip(tl.secondary_clip_index, secondary_clip_tick_, non_hs_advance);
                }
                advance_ball_spin(non_hs_advance);

                if (tl.beat_count > 0u) {
                    const std::uint64_t add_triggers = k * static_cast<std::uint64_t>(tl.beat_count);
                    const std::uint64_t max_u32 = std::numeric_limits<std::uint32_t>::max();
                    const std::uint64_t sum = static_cast<std::uint64_t>(beat_trigger_count_) + add_triggers;
                    beat_trigger_count_ = static_cast<std::uint32_t>((sum < max_u32) ? sum : max_u32);
                    for (std::size_t i = 0u; i < tl.beat_count; ++i) {
                        const auto& bm = beats_[tl.beat_offset + i];
                        triggered_beat_mask_ |= classic_cutin_beat_bit(bm.kind);
                    }
                    const auto& last_bm = beats_[tl.beat_offset + tl.beat_count - 1u];
                    active_beat_ = last_bm.kind;
                    last_triggered_beat_ = last_bm.kind;
                    active_beat_trigger_tick_ = last_bm.trigger_tick;
                    active_beat_shake_q12_ = last_bm.shake_amplitude_q12;
                    active_beat_flash_q12_ = last_bm.flash_alpha_q12;
                    active_beat_split_q12_ = last_bm.split_ratio_q12;
                }
                remaining %= full_cycle;
            }
            timeline_at_cycle_start_ = false;
            fire_beats_at_tick(active_timeline_index_, 0u);
            if (remaining == 0u) {
                break;
            }
            continue;
        }

        std::uint32_t next_boundary = tl.total_duration_ticks;
        for (std::size_t i = 0u; i < tl.beat_count; ++i) {
            const std::uint64_t bit = (1ULL << i);
            if ((fired_beats_mask_ & bit) == 0u) {
                const std::uint32_t bt = beats_[tl.beat_offset + i].trigger_tick;
                if (bt > timeline_tick_ && bt < next_boundary) {
                    next_boundary = bt;
                    break;
                }
            }
        }

        const std::uint64_t dist = static_cast<std::uint64_t>(next_boundary - timeline_tick_);
        const std::uint64_t step = (remaining < dist) ? remaining : dist;
        timeline_tick_ = static_cast<std::uint32_t>(static_cast<std::uint64_t>(timeline_tick_) + step);
        remaining -= step;

        advance_non_hitstop_clip(tl.primary_clip_index, primary_clip_tick_, step);
        if (tl.has_secondary_clip) {
            advance_non_hitstop_clip(tl.secondary_clip_index, secondary_clip_tick_, step);
        }
        advance_ball_spin(step);

        if (timeline_tick_ >= tl.total_duration_ticks) {
            if (tl.loop) {
                timeline_tick_ = 0u;
                fired_beats_mask_ = 0u;
                if (remaining == 0u) {
                    timeline_at_cycle_start_ = false;
                    fire_beats_at_tick(active_timeline_index_, 0u);
                } else {
                    timeline_at_cycle_start_ = true;
                }
            } else {
                timeline_tick_ = tl.total_duration_ticks;
                timeline_completed_ = true;
            }
        } else {
            fire_beats_at_tick(active_timeline_index_, timeline_tick_);
        }
    }
}

ClassicAnimSpritePose ClassicSpriteAnimTimelinePlayer::sample_clip_pose(
    std::size_t clip_idx,
    std::uint64_t clip_tick,
    bool actor_flip_x) const noexcept {
    ClassicAnimSpritePose out{};
    if (!loaded_ || clip_idx >= clips_.size()) {
        return out;
    }
    const auto& clip = clips_[clip_idx];
    if (clip.frame_count == 0u) {
        return out;
    }

    const std::size_t n = clip.frame_count;
    std::size_t cur_rel = 0u;
    std::size_t next_rel = 0u;
    std::int32_t frame_prog_q12 = 0;
    std::int32_t clip_prog_q12 = 0;

    if (clip.playback_mode == ClassicAnimPlaybackMode::once && clip_tick >= clip.total_duration_ticks) {
        cur_rel = n - 1u;
        next_rel = n - 1u;
        frame_prog_q12 = kClassicAnimTimelineQ12Unity;
        clip_prog_q12 = kClassicAnimTimelineQ12Unity;
    } else if (clip.playback_mode == ClassicAnimPlaybackMode::ping_pong && n >= 3u) {
        const std::uint64_t cyc = (clip.cycle_ticks > 0u) ? clip.cycle_ticks : 1u;
        const std::uint64_t t = clip_tick % cyc;
        clip_prog_q12 = static_cast<std::int32_t>(
            (t * static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity)) / cyc);
        if (t < clip.total_duration_ticks) {
            std::size_t lo = 0u;
            std::size_t hi = n;
            while (lo + 1u < hi) {
                const std::size_t mid = lo + ((hi - lo) >> 1u);
                if (frames_[clip.frame_offset + mid].start_tick <= t) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            cur_rel = lo;
            next_rel = (lo + 1u < n) ? (lo + 1u) : (n - 2u);
            const auto& cf = frames_[clip.frame_offset + cur_rel];
            const std::uint64_t local_t = t - cf.start_tick;
            frame_prog_q12 = static_cast<std::int32_t>(
                (local_t * static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity)) /
                static_cast<std::uint64_t>(cf.duration_ticks));
        } else {
            std::uint64_t back_t = t - clip.total_duration_ticks;
            for (std::size_t k = n - 2u; k >= 1u; --k) {
                const auto& cf = frames_[clip.frame_offset + k];
                if (back_t < static_cast<std::uint64_t>(cf.duration_ticks)) {
                    cur_rel = k;
                    next_rel = k - 1u;
                    frame_prog_q12 = static_cast<std::int32_t>(
                        (back_t * static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity)) /
                        static_cast<std::uint64_t>(cf.duration_ticks));
                    break;
                }
                back_t -= static_cast<std::uint64_t>(cf.duration_ticks);
            }
        }
    } else {
        const std::uint64_t dur = (clip.total_duration_ticks > 0u) ? clip.total_duration_ticks : 1u;
        const std::uint64_t t = (clip.playback_mode == ClassicAnimPlaybackMode::loop) ? (clip_tick % dur) : clip_tick;
        clip_prog_q12 = static_cast<std::int32_t>(
            (t * static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity)) / dur);
        std::size_t lo = 0u;
        std::size_t hi = n;
        while (lo + 1u < hi) {
            const std::size_t mid = lo + ((hi - lo) >> 1u);
            if (frames_[clip.frame_offset + mid].start_tick <= t) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        cur_rel = lo;
        if (clip.playback_mode == ClassicAnimPlaybackMode::once) {
            next_rel = (lo + 1u < n) ? (lo + 1u) : (n - 1u);
        } else {
            next_rel = (lo + 1u) % n;
        }
        const auto& cf = frames_[clip.frame_offset + cur_rel];
        const std::uint64_t local_t = t - cf.start_tick;
        frame_prog_q12 = static_cast<std::int32_t>(
            (local_t * static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity)) /
            static_cast<std::uint64_t>(cf.duration_ticks));
    }

    const auto& cur_f = frames_[clip.frame_offset + cur_rel];
    const auto& nxt_f = frames_[clip.frame_offset + next_rel];
    const std::int32_t interp_t =
        (cur_f.interpolation == ClassicAnimInterpMode::linear) ? frame_prog_q12 : 0;

    const bool eff_flip_x = (actor_flip_x != cur_f.flip_x);
    const std::int32_t raw_off_x = classic_anim_lerp_q12(cur_f.offset_x_q12, nxt_f.offset_x_q12, interp_t);

    out.valid = true;
    out.flip_x = eff_flip_x;
    out.sheet_index = cur_f.sheet_index;
    out.clip_index = static_cast<std::uint16_t>(clip_idx);
    out.frame_index = static_cast<std::uint16_t>(cur_rel);
    out.next_frame_index = static_cast<std::uint16_t>(next_rel);
    out.x = cur_f.x;
    out.y = cur_f.y;
    out.w = cur_f.w;
    out.h = cur_f.h;
    out.anchor_x = eff_flip_x ? (cur_f.w - cur_f.anchor_x) : cur_f.anchor_x;
    out.anchor_y = cur_f.anchor_y;
    out.offset_x_q12 = actor_flip_x ? -raw_off_x : raw_off_x;
    out.offset_y_q12 = classic_anim_lerp_q12(cur_f.offset_y_q12, nxt_f.offset_y_q12, interp_t);
    out.scale_x_q12 = classic_anim_lerp_q12(cur_f.scale_x_q12, nxt_f.scale_x_q12, interp_t);
    out.scale_y_q12 = classic_anim_lerp_q12(cur_f.scale_y_q12, nxt_f.scale_y_q12, interp_t);
    out.opacity_q12 = classic_anim_lerp_q12(cur_f.opacity_q12, nxt_f.opacity_q12, interp_t);
    out.frame_progress_q12 = frame_prog_q12;
    out.clip_progress_q12 = clip_prog_q12;
    out.sheet_id_hash = sheets_[cur_f.sheet_index].id_hash;
    out.clip_id_hash = clip.id_hash;
    return out;
}

ClassicSpriteAnimTimelinePoseSample ClassicSpriteAnimTimelinePlayer::sample_pose() const noexcept {
    ClassicSpriteAnimTimelinePoseSample s{};
    if (!loaded_ || !active_) {
        s.digest = compute_pose_digest(s);
        return s;
    }

    s.active = true;
    s.timeline_mode = timeline_mode_;
    s.hitstop_active = (hitstop_remaining_ticks_ > 0u);
    s.hitstop_remaining_ticks = hitstop_remaining_ticks_;
    s.active_beat = active_beat_;
    s.last_triggered_beat = last_triggered_beat_;
    s.triggered_beat_mask = triggered_beat_mask_;
    s.beat_trigger_count = beat_trigger_count_;

    if (active_clip_index_ < clips_.size()) {
        const auto& clip = clips_[active_clip_index_];
        s.ball_spin_phase_count = clip.ball_spin_phase_count;
        if (clip.ball_spin_ticks_per_phase > 0u && clip.ball_spin_phase_count > 0u) {
            const std::uint64_t phase_period_q12 =
                static_cast<std::uint64_t>(clip.ball_spin_ticks_per_phase) *
                static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity);
            s.ball_spin_phase = static_cast<std::uint8_t>(
                (ball_spin_accum_q12_ / phase_period_q12) %
                static_cast<std::uint64_t>(clip.ball_spin_phase_count));
            const std::uint64_t rem = ball_spin_accum_q12_ % phase_period_q12;
            s.ball_spin_subphase_q12 = static_cast<std::int32_t>(
                (rem * static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity)) / phase_period_q12);
        }
    }

    if (!timeline_mode_) {
        s.lane_mode = ClassicCutInLaneMode::single;
        s.primary = sample_clip_pose(active_clip_index_, primary_clip_tick_, primary_actor_flip_x_);
        if (active_clip_index_ < clips_.size()) {
            const auto& clip = clips_[active_clip_index_];
            s.completed = (clip.playback_mode == ClassicAnimPlaybackMode::once &&
                           primary_clip_tick_ >= clip.total_duration_ticks);
        }
    } else if (active_timeline_index_ < timelines_.size()) {
        const auto& tl = timelines_[active_timeline_index_];
        s.lane_mode = tl.lane_mode;
        s.timeline_index = active_timeline_index_;
        s.timeline_tick = timeline_tick_;
        s.timeline_duration_ticks = tl.total_duration_ticks;
        s.completed = (!tl.loop && timeline_completed_);
        s.split_divider_q12 = (active_beat_ != ClassicCutInBeatMarkerKind::none)
            ? active_beat_split_q12_
            : tl.split_divider_q12;
        s.speed_lines_intensity_q12 = tl.speed_lines_intensity_q12;
        s.shake_amplitude_q12 = active_beat_shake_q12_;
        s.flash_alpha_q12 = active_beat_flash_q12_;
        if (active_beat_ != ClassicCutInBeatMarkerKind::none && timeline_tick_ >= active_beat_trigger_tick_) {
            s.active_beat_age_ticks = timeline_tick_ - active_beat_trigger_tick_;
        }
        s.timeline_progress_q12 = static_cast<std::int32_t>(
            (static_cast<std::uint64_t>(timeline_tick_) *
             static_cast<std::uint64_t>(kClassicAnimTimelineQ12Unity)) /
            static_cast<std::uint64_t>(tl.total_duration_ticks));
        s.primary = sample_clip_pose(tl.primary_clip_index, primary_clip_tick_, primary_actor_flip_x_);
        if (tl.has_secondary_clip) {
            s.secondary = sample_clip_pose(tl.secondary_clip_index, secondary_clip_tick_, secondary_actor_flip_x_);
        }
    }

    s.digest = compute_pose_digest(s);
    return s;
}

std::string run_classic_anim_timeline_self_check_json() {
    bool roundtrip_ok = true;
    bool bounds_reject_ok = true;
    bool interp_ok = true;
    bool hitstop_flip_spin_ok = true;
    bool cutin_beats_ok = true;

    const auto pack = build_minimal_synthetic_anim_timeline_pack();
    std::string err;
    if (!validate_classic_anim_timeline_mod_pack(pack, &err)) {
        roundtrip_ok = false;
    }

    const std::string json = serialize_classic_anim_timeline_mod_json(pack);
    ClassicAnimTimelineModPack reparsed{};
    if (!parse_classic_anim_timeline_mod_json(json, reparsed, &err)) {
        roundtrip_ok = false;
    } else if (serialize_classic_anim_timeline_mod_json(reparsed) != json) {
        roundtrip_ok = false;
    }

    // Verify strict atlas bounds, overflow protection, and atomic error preservation.
    {
        ClassicAnimTimelineModPack sentinel = pack;
        const char* bad_bounds =
            "{\"pack_id\":\"bad.bounds\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":32,\"sheet_height\":32}],"
            "\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":24,\"y\":0,\"w\":16,\"h\":16,"
            "\"duration_ticks\":4}]}]}";
        if (parse_classic_anim_timeline_mod_json(bad_bounds, sentinel, &err) ||
            sentinel.pack_id != pack.pack_id) {
            bounds_reject_ok = false;
        }
        const char* zero_dur =
            "{\"pack_id\":\"bad.dur\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":32,\"sheet_height\":32}],"
            "\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":0,\"y\":0,\"w\":16,\"h\":16,"
            "\"duration_ticks\":0}]}]}";
        if (parse_classic_anim_timeline_mod_json(zero_dur, sentinel, &err) ||
            sentinel.pack_id != pack.pack_id) {
            bounds_reject_ok = false;
        }
    }

    // Verify 60fps Q12 linear interpolation, flip_x, ball_spin, and hitstop hold.
    ClassicSpriteAnimTimelinePlayer player;
    if (!player.load_mod_pack(pack, &err) || !player.play_clip("synthetic_stride")) {
        interp_ok = false;
    } else {
        player.advance(3u); // Halfway through 6-tick frame 0 -> Q12 t = 2048
        const auto mid_pose = player.sample_pose();
        if (mid_pose.primary.frame_index != 0u ||
            mid_pose.primary.frame_progress_q12 != 2048 ||
            mid_pose.primary.offset_x_q12 != 2048 ||
            mid_pose.primary.offset_y_q12 != -1024 ||
            mid_pose.ball_spin_phase != 0u) {
            interp_ok = false;
        }
        player.set_primary_facing_flip_x(true);
        player.trigger_hitstop(5u);
        player.advance(3u);
        const auto hold_pose = player.sample_pose();
        if (!hold_pose.hitstop_active ||
            hold_pose.hitstop_remaining_ticks != 2u ||
            !hold_pose.primary.flip_x ||
            hold_pose.primary.offset_x_q12 != -2048 ||
            hold_pose.primary.frame_index != 0u ||
            hold_pose.primary.frame_progress_q12 != 2048) {
            hitstop_flip_spin_ok = false;
        }
        player.advance(3u); // 2 ticks consume remaining hitstop, 1 tick advances to tick 4 -> ball_spin_phase == 1
        const auto after_hs = player.sample_pose();
        if (after_hs.hitstop_active || after_hs.ball_spin_phase != 1u) {
            hitstop_flip_spin_ok = false;
        }
    }

    // Verify split-screen duel timeline and all 4 beat markers.
    std::uint64_t digest = kFnv1aOffsetBasis;
    digest = fnv1a_sv(digest, "captain.classic.anim_timeline_self_check.v1");
    if (!player.play_timeline("synthetic_duel_cutin")) {
        cutin_beats_ok = false;
    } else {
        std::uint8_t seen_mask = 0u;
        for (int tick = 0; tick < 60; ++tick) {
            const auto pose = player.sample_pose();
            seen_mask |= classic_cutin_beat_bit(pose.active_beat);
            digest = fnv1a_val(digest, pose.digest);
            player.advance(1u);
        }
        const std::uint8_t expected_mask =
            classic_cutin_beat_bit(ClassicCutInBeatMarkerKind::duel_clash) |
            classic_cutin_beat_bit(ClassicCutInBeatMarkerKind::charge_peak) |
            classic_cutin_beat_bit(ClassicCutInBeatMarkerKind::release_impact) |
            classic_cutin_beat_bit(ClassicCutInBeatMarkerKind::keeper_dive_stretch);
        const auto end_pose = player.sample_pose();
        if ((seen_mask & expected_mask) != expected_mask ||
            !end_pose.primary.valid ||
            !end_pose.secondary.valid ||
            !end_pose.completed) {
            cutin_beats_ok = false;
        }
    }

    const bool all_ok = roundtrip_ok && bounds_reject_ok && interp_ok && hitstop_flip_spin_ok && cutin_beats_ok;
    static constexpr char kHex[] = "0123456789abcdef";
    std::string digest_hex = "0x";
    for (int b = 15; b >= 0; --b) {
        digest_hex.push_back(kHex[(digest >> (b * 4)) & 0xFu]);
    }

    std::string out;
    out.reserve(512u);
    out += "{\"schema\":\"captain.classic.anim_timeline_self_check.v1\",\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"roundtrip_ok\":";
    out += (roundtrip_ok ? "true" : "false");
    out += ",\"bounds_reject_ok\":";
    out += (bounds_reject_ok ? "true" : "false");
    out += ",\"interp_q12_ok\":";
    out += (interp_ok ? "true" : "false");
    out += ",\"hitstop_flip_spin_ok\":";
    out += (hitstop_flip_spin_ok ? "true" : "false");
    out += ",\"cutin_beats_ok\":";
    out += (cutin_beats_ok ? "true" : "false");
    out += ",\"sheets\":";
    append_json_u64(out, pack.sheets.size());
    out += ",\"clips\":";
    append_json_u64(out, pack.clips.size());
    out += ",\"timelines\":";
    append_json_u64(out, pack.timelines.size());
    out += ",\"digest\":";
    append_json_escaped(out, digest_hex);
    out.push_back('}');
    return out;
}

} // namespace captain
