#include "captain/classic_agy_logic_rules.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <tuple>

namespace captain {
namespace {

constexpr int kMaxJsonDepth = 64;

ClassicAiZoneWeights make_zone(
    std::uint16_t shot,
    std::uint16_t pass,
    std::uint16_t dribble,
    std::uint16_t one_two,
    std::uint16_t special_agg,
    std::uint16_t keeper_rush) noexcept {
    return ClassicAiZoneWeights{shot, pass, dribble, one_two, special_agg, keeper_rush};
}

bool rules_fields_equal_excluding_preset(
    const ClassicLogicRuleset& a,
    const ClassicLogicRuleset& b) noexcept {
    return a.schema_version == b.schema_version &&
           a.field_contact_numerator == b.field_contact_numerator &&
           a.keeper_save_numerator == b.keeper_save_numerator &&
           a.blow_away_power_threshold == b.blow_away_power_threshold &&
           a.foul_base_chance_permille == b.foul_base_chance_permille &&
           a.critical_save_bonus == b.critical_save_bonus &&
           a.dribble_stamina_cost_normal == b.dribble_stamina_cost_normal &&
           a.dribble_stamina_cost_fragile == b.dribble_stamina_cost_fragile &&
           a.passive_regen_normal == b.passive_regen_normal &&
           a.passive_regen_fragile == b.passive_regen_fragile &&
           a.fragile_special_surcharge_percent == b.fragile_special_surcharge_percent &&
           a.halftime_recovery_percent == b.halftime_recovery_percent &&
           a.regulation_half_ticks_normal == b.regulation_half_ticks_normal &&
           a.regulation_half_ticks_long == b.regulation_half_ticks_long &&
           a.extra_time_half_ticks == b.extra_time_half_ticks &&
           a.added_time_max_ticks == b.added_time_max_ticks &&
           a.enable_extra_time == b.enable_extra_time &&
           a.enable_penalty_shootout == b.enable_penalty_shootout &&
           a.penalty_initial_rounds == b.penalty_initial_rounds &&
           a.carrier_speed_scale_permille == b.carrier_speed_scale_permille &&
           a.defender_speed_scale_permille == b.defender_speed_scale_permille &&
           a.pass_speed_scale_permille == b.pass_speed_scale_permille &&
           a.shot_power_decay_per_step == b.shot_power_decay_per_step &&
           a.ai_behavior == b.ai_behavior;
}

std::uint16_t scale_permille_value(
    std::uint16_t base_value,
    std::uint16_t scale_permille,
    bool exact_mode) noexcept {
    if (exact_mode || scale_permille == 1000u || base_value == 0u) {
        return base_value;
    }
    const std::uint64_t scaled =
        (static_cast<std::uint64_t>(base_value) * static_cast<std::uint64_t>(scale_permille) + 500ull) / 1000ull;
    if (scaled == 0ull) {
        return 1u;
    }
    return static_cast<std::uint16_t>(std::min<std::uint64_t>(scaled, 65535ull));
}

void crc32_update_byte(std::uint32_t& crc, std::uint8_t byte) noexcept {
    crc ^= byte;
    for (unsigned bit = 0u; bit < 8u; ++bit) {
        const std::uint32_t mask = static_cast<std::uint32_t>(-static_cast<std::int32_t>(crc & 1u));
        crc = (crc >> 1u) ^ (0xEDB88320u & mask);
    }
}

void crc32_update_u16_le(std::uint32_t& crc, std::uint16_t value) noexcept {
    crc32_update_byte(crc, static_cast<std::uint8_t>(value & 0xFFu));
    crc32_update_byte(crc, static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
}

void crc32_update_u32_le(std::uint32_t& crc, std::uint32_t value) noexcept {
    crc32_update_byte(crc, static_cast<std::uint8_t>(value & 0xFFu));
    crc32_update_byte(crc, static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
    crc32_update_byte(crc, static_cast<std::uint8_t>((value >> 16u) & 0xFFu));
    crc32_update_byte(crc, static_cast<std::uint8_t>((value >> 24u) & 0xFFu));
}

void crc32_update_zone(std::uint32_t& crc, const ClassicAiZoneWeights& zone) noexcept {
    crc32_update_u16_le(crc, zone.shot_weight);
    crc32_update_u16_le(crc, zone.pass_weight);
    crc32_update_u16_le(crc, zone.dribble_weight);
    crc32_update_u16_le(crc, zone.one_two_weight);
    crc32_update_u16_le(crc, zone.special_move_aggression_permille);
    crc32_update_u16_le(crc, zone.keeper_rush_aggression_permille);
}

bool validate_zone(
    const ClassicAiZoneWeights& zone,
    std::string_view prefix,
    ClassicRulesetValidation& out) {
    const auto fail = [&](std::string_view suffix, std::string msg) -> bool {
        out.valid = false;
        out.field = std::string(prefix) + "." + std::string(suffix);
        out.error = std::move(msg);
        return false;
    };

    if (zone.shot_weight > 10000u) {
        return fail("shot_weight", "AI shot_weight must be in 0..10000");
    }
    if (zone.pass_weight > 10000u) {
        return fail("pass_weight", "AI pass_weight must be in 0..10000");
    }
    if (zone.dribble_weight > 10000u) {
        return fail("dribble_weight", "AI dribble_weight must be in 0..10000");
    }
    if (zone.one_two_weight > 10000u) {
        return fail("one_two_weight", "AI one_two_weight must be in 0..10000");
    }
    const std::uint32_t total_weight =
        static_cast<std::uint32_t>(zone.shot_weight) +
        static_cast<std::uint32_t>(zone.pass_weight) +
        static_cast<std::uint32_t>(zone.dribble_weight) +
        static_cast<std::uint32_t>(zone.one_two_weight);
    if (total_weight == 0u) {
        return fail(
            "shot_weight",
            std::string("AI zone '") + std::string(prefix) + "' requires at least one positive action weight");
    }
    if (zone.special_move_aggression_permille > 1000u) {
        return fail("special_move_aggression_permille", "AI special_move_aggression_permille must be in 0..1000");
    }
    if (zone.keeper_rush_aggression_permille > 1000u) {
        return fail("keeper_rush_aggression_permille", "AI keeper_rush_aggression_permille must be in 0..1000");
    }
    return true;
}

// ============================================================================
// Self-contained JSON Parser (RFC 8259 + // and /* */ comments + UTF-8)
// ============================================================================

void append_utf8_codepoint(std::string& dst, std::uint32_t cp) {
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

int hex_digit_value(unsigned char ch) noexcept {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

class JsonParser {
public:
    explicit JsonParser(std::string_view input) noexcept : input_(input) {
        if (input_.size() >= 3u &&
            static_cast<unsigned char>(input_[0]) == 0xEFu &&
            static_cast<unsigned char>(input_[1]) == 0xBBu &&
            static_cast<unsigned char>(input_[2]) == 0xBFu) {
            pos_ = 3u;
        }
    }

    ClassicJsonParseResult parse() {
        ClassicJsonParseResult out{};
        if (!skip_ws_and_comments()) {
            return make_error();
        }
        if (at_end()) {
            set_error("Empty JSON input", line_, col_);
            return make_error();
        }
        if (!parse_value(out.root, 0)) {
            return make_error();
        }
        if (!skip_ws_and_comments()) {
            return make_error();
        }
        if (!at_end()) {
            set_error("Unexpected trailing content after JSON value", line_, col_);
            return make_error();
        }
        out.ok = true;
        return out;
    }

private:
    std::string_view input_;
    std::size_t pos_ = 0u;
    std::size_t line_ = 1u;
    std::size_t col_ = 1u;
    bool has_error_ = false;
    std::string error_{};
    std::size_t error_line_ = 0u;
    std::size_t error_col_ = 0u;

    bool at_end() const noexcept {
        return pos_ >= input_.size();
    }

    unsigned char peek(std::size_t offset = 0u) const noexcept {
        if (pos_ + offset >= input_.size()) {
            return 0u;
        }
        return static_cast<unsigned char>(input_[pos_ + offset]);
    }

    void advance_raw() noexcept {
        if (at_end()) {
            return;
        }
        const unsigned char ch = static_cast<unsigned char>(input_[pos_]);
        if (ch == '\n') {
            ++pos_;
            ++line_;
            col_ = 1u;
            return;
        }
        if (ch == '\r') {
            ++pos_;
            if (!at_end() && input_[pos_] == '\n') {
                ++pos_;
            }
            ++line_;
            col_ = 1u;
            return;
        }
        ++pos_;
        if ((ch & 0xC0u) != 0x80u) {
            ++col_;
        }
    }

    void set_error(std::string msg, std::size_t line, std::size_t col) {
        if (!has_error_) {
            has_error_ = true;
            error_ = std::move(msg);
            error_line_ = line;
            error_col_ = col;
        }
    }

    ClassicJsonParseResult make_error() const {
        ClassicJsonParseResult out{};
        out.ok = false;
        out.error = error_;
        out.line = error_line_;
        out.column = error_col_;
        return out;
    }

    bool skip_ws_and_comments() {
        while (!at_end()) {
            const unsigned char ch = peek();
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
                advance_raw();
                continue;
            }
            if (ch == '/' && peek(1u) == '/') {
                advance_raw();
                advance_raw();
                while (!at_end() && peek() != '\n' && peek() != '\r') {
                    advance_raw();
                }
                continue;
            }
            if (ch == '/' && peek(1u) == '*') {
                const std::size_t comment_line = line_;
                const std::size_t comment_col = col_;
                advance_raw();
                advance_raw();
                bool closed = false;
                while (!at_end()) {
                    if (peek() == '*' && peek(1u) == '/') {
                        advance_raw();
                        advance_raw();
                        closed = true;
                        break;
                    }
                    advance_raw();
                }
                if (!closed) {
                    set_error("Unterminated block comment in JSON input", comment_line, comment_col);
                    return false;
                }
                continue;
            }
            break;
        }
        return true;
    }

    bool parse_value(ClassicJsonValue& out, int depth) {
        if (depth > kMaxJsonDepth) {
            set_error("JSON nesting depth exceeds maximum (64)", line_, col_);
            return false;
        }
        if (at_end()) {
            set_error("Unexpected end of JSON input", line_, col_);
            return false;
        }

        const std::size_t start_line = line_;
        const std::size_t start_col = col_;
        const unsigned char ch = peek();
        if (ch == '{') {
            return parse_object(out, depth + 1, start_line, start_col);
        }
        if (ch == '[') {
            return parse_array(out, depth + 1, start_line, start_col);
        }
        if (ch == '"') {
            out = ClassicJsonValue{};
            out.type = ClassicJsonType::string;
            out.line = start_line;
            out.column = start_col;
            return parse_string_into(out.string_value);
        }
        if (ch == 't' || ch == 'f') {
            return parse_boolean(out, start_line, start_col);
        }
        if (ch == 'n') {
            return parse_null(out, start_line, start_col);
        }
        if (ch == '-' || (ch >= '0' && ch <= '9')) {
            return parse_number(out, start_line, start_col);
        }

        set_error("Unexpected character in JSON input", start_line, start_col);
        return false;
    }

    bool parse_hex4(std::uint16_t& code_unit_out, std::size_t esc_line, std::size_t esc_col) {
        std::uint32_t value = 0u;
        for (int i = 0; i < 4; ++i) {
            if (at_end()) {
                set_error("Truncated \\uXXXX escape sequence in JSON string", esc_line, esc_col);
                return false;
            }
            const int digit = hex_digit_value(peek());
            if (digit < 0) {
                set_error("Invalid hex digit in \\uXXXX escape sequence", line_, col_);
                return false;
            }
            value = (value << 4u) | static_cast<std::uint32_t>(digit);
            advance_raw();
        }
        code_unit_out = static_cast<std::uint16_t>(value);
        return true;
    }

    bool parse_utf8_raw_char(std::string& dst) {
        const std::size_t char_line = line_;
        const std::size_t char_col = col_;
        const unsigned char b0 = peek();
        std::size_t seq_len = 0u;
        std::uint32_t cp = 0u;
        std::uint32_t min_cp = 0u;
        if ((b0 & 0xE0u) == 0xC0u) {
            seq_len = 2u;
            cp = b0 & 0x1Fu;
            min_cp = 0x80u;
        } else if ((b0 & 0xF0u) == 0xE0u) {
            seq_len = 3u;
            cp = b0 & 0x0Fu;
            min_cp = 0x800u;
        } else if ((b0 & 0xF8u) == 0xF0u) {
            seq_len = 4u;
            cp = b0 & 0x07u;
            min_cp = 0x10000u;
        } else {
            set_error("Invalid UTF-8 leading byte in JSON string", char_line, char_col);
            return false;
        }

        std::array<unsigned char, 4> bytes{};
        bytes[0] = b0;
        advance_raw();
        for (std::size_t i = 1u; i < seq_len; ++i) {
            if (at_end()) {
                set_error("Truncated UTF-8 sequence in JSON string", char_line, char_col);
                return false;
            }
            const unsigned char cont = peek();
            if ((cont & 0xC0u) != 0x80u) {
                set_error("Invalid UTF-8 continuation byte in JSON string", char_line, char_col);
                return false;
            }
            bytes[i] = cont;
            cp = (cp << 6u) | static_cast<std::uint32_t>(cont & 0x3Fu);
            advance_raw();
        }

        if (cp < min_cp || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
            set_error("Invalid Unicode scalar value in UTF-8 JSON string", char_line, char_col);
            return false;
        }

        for (std::size_t i = 0u; i < seq_len; ++i) {
            dst.push_back(static_cast<char>(bytes[i]));
        }
        return true;
    }

    bool parse_string_into(std::string& dst) {
        const std::size_t str_line = line_;
        const std::size_t str_col = col_;
        dst.clear();
        advance_raw(); // opening '"'
        while (!at_end()) {
            const unsigned char ch = peek();
            if (ch == '"') {
                advance_raw();
                return true;
            }
            if (ch < 0x20u) {
                set_error("Unescaped control character in JSON string", line_, col_);
                return false;
            }
            if (ch == '\\') {
                const std::size_t esc_line = line_;
                const std::size_t esc_col = col_;
                advance_raw();
                if (at_end()) {
                    set_error("Unterminated escape sequence in JSON string", esc_line, esc_col);
                    return false;
                }
                const unsigned char esc = peek();
                advance_raw();
                switch (esc) {
                case '"': dst.push_back('"'); break;
                case '\\': dst.push_back('\\'); break;
                case '/': dst.push_back('/'); break;
                case 'b': dst.push_back('\b'); break;
                case 'f': dst.push_back('\f'); break;
                case 'n': dst.push_back('\n'); break;
                case 'r': dst.push_back('\r'); break;
                case 't': dst.push_back('\t'); break;
                case 'u': {
                    std::uint16_t hi = 0u;
                    if (!parse_hex4(hi, esc_line, esc_col)) {
                        return false;
                    }
                    if (hi >= 0xD800u && hi <= 0xDBFFu) {
                        if (peek() != '\\' || peek(1u) != 'u') {
                            set_error("Unpaired UTF-16 high surrogate in JSON string", esc_line, esc_col);
                            return false;
                        }
                        const std::size_t low_line = line_;
                        const std::size_t low_col = col_;
                        advance_raw(); // '\'
                        advance_raw(); // 'u'
                        std::uint16_t lo = 0u;
                        if (!parse_hex4(lo, low_line, low_col)) {
                            return false;
                        }
                        if (lo < 0xDC00u || lo > 0xDFFFu) {
                            set_error("Invalid UTF-16 low surrogate in JSON string", low_line, low_col);
                            return false;
                        }
                        const std::uint32_t cp =
                            0x10000u + ((static_cast<std::uint32_t>(hi - 0xD800u) << 10u) |
                                        static_cast<std::uint32_t>(lo - 0xDC00u));
                        append_utf8_codepoint(dst, cp);
                    } else if (hi >= 0xDC00u && hi <= 0xDFFFu) {
                        set_error("Unexpected UTF-16 low surrogate in JSON string", esc_line, esc_col);
                        return false;
                    } else {
                        append_utf8_codepoint(dst, hi);
                    }
                    break;
                }
                default:
                    set_error("Invalid escape sequence in JSON string", esc_line, esc_col);
                    return false;
                }
                continue;
            }
            if (ch >= 0x80u) {
                if (!parse_utf8_raw_char(dst)) {
                    return false;
                }
                continue;
            }
            dst.push_back(static_cast<char>(ch));
            advance_raw();
        }
        set_error("Unterminated JSON string literal", str_line, str_col);
        return false;
    }

    bool parse_literal(std::string_view literal, std::size_t start_line, std::size_t start_col) {
        for (const char expected : literal) {
            if (at_end() || static_cast<char>(peek()) != expected) {
                set_error(std::string("Invalid JSON literal (expected '") + std::string(literal) + "')", start_line, start_col);
                return false;
            }
            advance_raw();
        }
        return true;
    }

    bool parse_boolean(ClassicJsonValue& out, std::size_t start_line, std::size_t start_col) {
        const bool is_true = (peek() == 't');
        if (!parse_literal(is_true ? "true" : "false", start_line, start_col)) {
            return false;
        }
        out = ClassicJsonValue{};
        out.type = ClassicJsonType::boolean;
        out.bool_value = is_true;
        out.line = start_line;
        out.column = start_col;
        return true;
    }

    bool parse_null(ClassicJsonValue& out, std::size_t start_line, std::size_t start_col) {
        if (!parse_literal("null", start_line, start_col)) {
            return false;
        }
        out = ClassicJsonValue{};
        out.type = ClassicJsonType::null_value;
        out.line = start_line;
        out.column = start_col;
        return true;
    }

    bool parse_number(ClassicJsonValue& out, std::size_t start_line, std::size_t start_col) {
        const std::size_t token_start = pos_;
        bool negative = false;
        if (peek() == '-') {
            negative = true;
            advance_raw();
        }
        if (at_end()) {
            set_error("Malformed number after '-'", start_line, start_col);
            return false;
        }
        if (peek() == '0') {
            advance_raw();
            if (!at_end() && peek() >= '0' && peek() <= '9') {
                set_error("Leading zeros are not permitted in JSON numbers", line_, col_);
                return false;
            }
        } else if (peek() >= '1' && peek() <= '9') {
            while (!at_end() && peek() >= '0' && peek() <= '9') {
                advance_raw();
            }
        } else {
            set_error("Invalid JSON number syntax", line_, col_);
            return false;
        }

        bool is_float = false;
        if (!at_end() && peek() == '.') {
            is_float = true;
            advance_raw();
            if (at_end() || peek() < '0' || peek() > '9') {
                set_error("Expected digits after decimal point in JSON number", line_, col_);
                return false;
            }
            while (!at_end() && peek() >= '0' && peek() <= '9') {
                advance_raw();
            }
        }
        if (!at_end() && (peek() == 'e' || peek() == 'E')) {
            is_float = true;
            advance_raw();
            if (!at_end() && (peek() == '+' || peek() == '-')) {
                advance_raw();
            }
            if (at_end() || peek() < '0' || peek() > '9') {
                set_error("Expected digits in JSON number exponent", line_, col_);
                return false;
            }
            while (!at_end() && peek() >= '0' && peek() <= '9') {
                advance_raw();
            }
        }

        const std::string_view token = input_.substr(token_start, pos_ - token_start);
        out = ClassicJsonValue{};
        out.type = ClassicJsonType::number;
        out.line = start_line;
        out.column = start_col;

        if (!is_float) {
            if (!negative) {
                std::uint64_t uval = 0u;
                const auto res = std::from_chars(token.data(), token.data() + token.size(), uval);
                if (res.ec == std::errc{} && res.ptr == token.data() + token.size()) {
                    out.is_unsigned_integer = true;
                    out.uint_value = uval;
                    if (uval <= static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)())) {
                        out.is_integer = true;
                        out.int_value = static_cast<std::int64_t>(uval);
                    }
                    out.number_value = static_cast<double>(uval);
                    return true;
                }
            } else {
                std::int64_t ival = 0;
                const auto res = std::from_chars(token.data(), token.data() + token.size(), ival);
                if (res.ec == std::errc{} && res.ptr == token.data() + token.size()) {
                    out.is_integer = true;
                    out.int_value = ival;
                    if (ival >= 0) {
                        out.is_unsigned_integer = true;
                        out.uint_value = static_cast<std::uint64_t>(ival);
                    }
                    out.number_value = static_cast<double>(ival);
                    return true;
                }
            }
        }

        double dval = 0.0;
        const auto res = std::from_chars(token.data(), token.data() + token.size(), dval);
        if (res.ec != std::errc{} || res.ptr != token.data() + token.size() || !std::isfinite(dval)) {
            set_error("JSON number is out of representable range", start_line, start_col);
            return false;
        }
        out.number_value = dval;
        return true;
    }

    bool parse_array(ClassicJsonValue& out, int depth, std::size_t start_line, std::size_t start_col) {
        out = ClassicJsonValue{};
        out.type = ClassicJsonType::array;
        out.line = start_line;
        out.column = start_col;
        advance_raw(); // '['

        if (!skip_ws_and_comments()) {
            return false;
        }
        if (at_end()) {
            set_error("Unterminated JSON array", start_line, start_col);
            return false;
        }
        if (peek() == ']') {
            advance_raw();
            return true;
        }

        while (true) {
            if (!skip_ws_and_comments()) {
                return false;
            }
            if (at_end()) {
                set_error("Unterminated JSON array", start_line, start_col);
                return false;
            }
            if (peek() == ']') {
                set_error("Trailing comma in JSON array", line_, col_);
                return false;
            }
            ClassicJsonValue element{};
            if (!parse_value(element, depth)) {
                return false;
            }
            out.array_value.push_back(std::move(element));
            if (!skip_ws_and_comments()) {
                return false;
            }
            if (at_end()) {
                set_error("Unterminated JSON array", start_line, start_col);
                return false;
            }
            if (peek() == ',') {
                advance_raw();
                continue;
            }
            if (peek() == ']') {
                advance_raw();
                return true;
            }
            set_error("Expected ',' or ']' in JSON array", line_, col_);
            return false;
        }
    }

    bool parse_object(ClassicJsonValue& out, int depth, std::size_t start_line, std::size_t start_col) {
        out = ClassicJsonValue{};
        out.type = ClassicJsonType::object;
        out.line = start_line;
        out.column = start_col;
        advance_raw(); // '{'

        if (!skip_ws_and_comments()) {
            return false;
        }
        if (at_end()) {
            set_error("Unterminated JSON object", start_line, start_col);
            return false;
        }
        if (peek() == '}') {
            advance_raw();
            return true;
        }

        while (true) {
            if (!skip_ws_and_comments()) {
                return false;
            }
            if (at_end()) {
                set_error("Unterminated JSON object", start_line, start_col);
                return false;
            }
            if (peek() == '}') {
                set_error("Trailing comma in JSON object", line_, col_);
                return false;
            }
            if (peek() != '"') {
                set_error("Expected string key in JSON object", line_, col_);
                return false;
            }
            const std::size_t key_line = line_;
            const std::size_t key_col = col_;
            std::string key;
            if (!parse_string_into(key)) {
                return false;
            }
            for (const auto& existing : out.object_value) {
                if (existing.first == key) {
                    set_error(std::string("Duplicate key '") + key + "' in JSON object", key_line, key_col);
                    return false;
                }
            }
            if (!skip_ws_and_comments()) {
                return false;
            }
            if (at_end() || peek() != ':') {
                set_error("Expected ':' after JSON object key", line_, col_);
                return false;
            }
            advance_raw(); // ':'
            if (!skip_ws_and_comments()) {
                return false;
            }
            ClassicJsonValue val{};
            if (!parse_value(val, depth)) {
                return false;
            }
            out.object_value.emplace_back(std::move(key), std::move(val));

            if (!skip_ws_and_comments()) {
                return false;
            }
            if (at_end()) {
                set_error("Unterminated JSON object", start_line, start_col);
                return false;
            }
            if (peek() == ',') {
                advance_raw();
                continue;
            }
            if (peek() == '}') {
                advance_raw();
                return true;
            }
            set_error("Expected ',' or '}' in JSON object", line_, col_);
            return false;
        }
    }
};

// ============================================================================
// Self-contained JSON Writer
// ============================================================================

void write_escaped_json_string(std::string& out, std::string_view s) {
    out.push_back('"');
    static constexpr char kHex[] = "0123456789abcdef";
    for (const char raw : s) {
        const unsigned char ch = static_cast<unsigned char>(raw);
        switch (ch) {
        case '"': out.append("\\\""); break;
        case '\\': out.append("\\\\"); break;
        case '\b': out.append("\\b"); break;
        case '\f': out.append("\\f"); break;
        case '\n': out.append("\\n"); break;
        case '\r': out.append("\\r"); break;
        case '\t': out.append("\\t"); break;
        default:
            if (ch < 0x20u) {
                out.append("\\u00");
                out.push_back(kHex[(ch >> 4u) & 0x0Fu]);
                out.push_back(kHex[ch & 0x0Fu]);
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
}

void write_indent(std::string& out, int level, int indent_step) {
    if (indent_step <= 0) {
        return;
    }
    out.push_back('\n');
    out.append(static_cast<std::size_t>(level) * static_cast<std::size_t>(indent_step), ' ');
}

void dump_json_value_impl(std::string& out, const ClassicJsonValue& value, int level, int indent_step) {
    switch (value.type) {
    case ClassicJsonType::null_value:
        out.append("null");
        return;
    case ClassicJsonType::boolean:
        out.append(value.bool_value ? "true" : "false");
        return;
    case ClassicJsonType::number:
        if (value.is_unsigned_integer) {
            out.append(std::to_string(value.uint_value));
            return;
        }
        if (value.is_integer) {
            out.append(std::to_string(value.int_value));
            return;
        }
        if (std::isfinite(value.number_value)) {
            std::array<char, 64> buf{};
            const auto res = std::to_chars(buf.data(), buf.data() + buf.size(), value.number_value);
            if (res.ec == std::errc{}) {
                out.append(buf.data(), static_cast<std::size_t>(res.ptr - buf.data()));
                return;
            }
        }
        out.append("0");
        return;
    case ClassicJsonType::string:
        write_escaped_json_string(out, value.string_value);
        return;
    case ClassicJsonType::array:
        if (value.array_value.empty()) {
            out.append("[]");
            return;
        }
        out.push_back('[');
        for (std::size_t i = 0u; i < value.array_value.size(); ++i) {
            if (i > 0u) {
                out.push_back(',');
            }
            write_indent(out, level + 1, indent_step);
            dump_json_value_impl(out, value.array_value[i], level + 1, indent_step);
        }
        write_indent(out, level, indent_step);
        out.push_back(']');
        return;
    case ClassicJsonType::object:
        if (value.object_value.empty()) {
            out.append("{}");
            return;
        }
        out.push_back('{');
        for (std::size_t i = 0u; i < value.object_value.size(); ++i) {
            if (i > 0u) {
                out.push_back(',');
            }
            write_indent(out, level + 1, indent_step);
            write_escaped_json_string(out, value.object_value[i].first);
            out.append(indent_step > 0 ? ": " : ":");
            dump_json_value_impl(out, value.object_value[i].second, level + 1, indent_step);
        }
        write_indent(out, level, indent_step);
        out.push_back('}');
        return;
    }
}

// ============================================================================
// Ruleset JSON Deserialization Helpers
// ============================================================================

template <typename IntT>
bool read_bounded_integer(
    const ClassicJsonValue& val,
    std::string_view key,
    std::uint64_t min_val,
    std::uint64_t max_val,
    IntT& out,
    ClassicRulesetParseResult& err) {
    if (val.type != ClassicJsonType::number) {
        err.error = std::string("Expected integer for '") + std::string(key) + "'";
        err.line = val.line;
        err.column = val.column;
        return false;
    }
    if (!val.is_unsigned_integer && !val.is_integer) {
        err.error = std::string("Expected exact non-fractional integer for '") + std::string(key) + "'";
        err.line = val.line;
        err.column = val.column;
        return false;
    }
    if (val.is_integer && val.int_value < 0) {
        err.error = std::string("'") + std::string(key) + "' cannot be negative";
        err.line = val.line;
        err.column = val.column;
        return false;
    }
    const std::uint64_t raw = val.is_unsigned_integer
        ? val.uint_value
        : static_cast<std::uint64_t>(val.int_value);
    if (raw < min_val || raw > max_val) {
        err.error = std::string("'") + std::string(key) + "' out of allowed range [" +
                    std::to_string(min_val) + ".." + std::to_string(max_val) + "]";
        err.line = val.line;
        err.column = val.column;
        return false;
    }
    out = static_cast<IntT>(raw);
    return true;
}

bool read_bool_field(
    const ClassicJsonValue& val,
    std::string_view key,
    bool& out,
    ClassicRulesetParseResult& err) {
    if (val.type != ClassicJsonType::boolean) {
        err.error = std::string("Expected boolean for '") + std::string(key) + "'";
        err.line = val.line;
        err.column = val.column;
        return false;
    }
    out = val.bool_value;
    return true;
}

bool apply_zone_json(
    const ClassicJsonValue& zone_val,
    std::string_view zone_name,
    ClassicAiZoneWeights& zone,
    ClassicRulesetParseResult& err) {
    if (zone_val.type != ClassicJsonType::object) {
        err.error = std::string("Expected object for 'ai_behavior.") + std::string(zone_name) + "'";
        err.line = zone_val.line;
        err.column = zone_val.column;
        return false;
    }
    for (const auto& [k, v] : zone_val.object_value) {
        const std::string full_key = std::string("ai_behavior.") + std::string(zone_name) + "." + k;
        if (k == "shot_weight") {
            if (!read_bounded_integer(v, full_key, 0u, 10000u, zone.shot_weight, err)) return false;
        } else if (k == "pass_weight") {
            if (!read_bounded_integer(v, full_key, 0u, 10000u, zone.pass_weight, err)) return false;
        } else if (k == "dribble_weight") {
            if (!read_bounded_integer(v, full_key, 0u, 10000u, zone.dribble_weight, err)) return false;
        } else if (k == "one_two_weight") {
            if (!read_bounded_integer(v, full_key, 0u, 10000u, zone.one_two_weight, err)) return false;
        } else if (k == "special_move_aggression_permille") {
            if (!read_bounded_integer(v, full_key, 0u, 1000u, zone.special_move_aggression_permille, err)) return false;
        } else if (k == "keeper_rush_aggression_permille") {
            if (!read_bounded_integer(v, full_key, 0u, 1000u, zone.keeper_rush_aggression_permille, err)) return false;
        } else {
            err.error = std::string("Unknown AI zone key '") + full_key + "'";
            err.line = v.line;
            err.column = v.column;
            return false;
        }
    }
    return true;
}

bool apply_ai_behavior_json(
    const ClassicJsonValue& ai_val,
    ClassicAiBehaviorWeights& ai,
    ClassicRulesetParseResult& err) {
    if (ai_val.type != ClassicJsonType::object) {
        err.error = "Expected object for 'ai_behavior'";
        err.line = ai_val.line;
        err.column = ai_val.column;
        return false;
    }
    for (const auto& [k, v] : ai_val.object_value) {
        if (k == "defense") {
            if (!apply_zone_json(v, "defense", ai.defense, err)) return false;
        } else if (k == "midfield") {
            if (!apply_zone_json(v, "midfield", ai.midfield, err)) return false;
        } else if (k == "attack") {
            if (!apply_zone_json(v, "attack", ai.attack, err)) return false;
        } else {
            err.error = std::string("Unknown AI behavior zone 'ai_behavior.") + k + "'";
            err.line = v.line;
            err.column = v.column;
            return false;
        }
    }
    return true;
}

ClassicJsonValue zone_to_json(const ClassicAiZoneWeights& z) {
    ClassicJsonValue obj{};
    obj.type = ClassicJsonType::object;
    const auto add_u16 = [&](std::string key, std::uint16_t val) {
        ClassicJsonValue v{};
        v.type = ClassicJsonType::number;
        v.is_unsigned_integer = true;
        v.is_integer = true;
        v.uint_value = val;
        v.int_value = static_cast<std::int64_t>(val);
        v.number_value = static_cast<double>(val);
        obj.object_value.emplace_back(std::move(key), std::move(v));
    };
    add_u16("shot_weight", z.shot_weight);
    add_u16("pass_weight", z.pass_weight);
    add_u16("dribble_weight", z.dribble_weight);
    add_u16("one_two_weight", z.one_two_weight);
    add_u16("special_move_aggression_permille", z.special_move_aggression_permille);
    add_u16("keeper_rush_aggression_permille", z.keeper_rush_aggression_permille);
    return obj;
}

ClassicJsonValue ruleset_to_json_dom(const ClassicLogicRuleset& r) {
    ClassicJsonValue root{};
    root.type = ClassicJsonType::object;

    const auto add_uint = [&](std::string key, std::uint64_t val) {
        ClassicJsonValue v{};
        v.type = ClassicJsonType::number;
        v.is_unsigned_integer = true;
        v.is_integer = true;
        v.uint_value = val;
        v.int_value = static_cast<std::int64_t>(val);
        v.number_value = static_cast<double>(val);
        root.object_value.emplace_back(std::move(key), std::move(v));
    };
    const auto add_bool = [&](std::string key, bool val) {
        ClassicJsonValue v{};
        v.type = ClassicJsonType::boolean;
        v.bool_value = val;
        root.object_value.emplace_back(std::move(key), std::move(v));
    };
    const auto add_str = [&](std::string key, std::string_view val) {
        ClassicJsonValue v{};
        v.type = ClassicJsonType::string;
        v.string_value = std::string(val);
        root.object_value.emplace_back(std::move(key), std::move(v));
    };

    add_uint("schema_version", r.schema_version);
    add_str("preset", classic_difficulty_preset_name(r.preset));

    add_uint("field_contact_numerator", r.field_contact_numerator);
    add_uint("keeper_save_numerator", r.keeper_save_numerator);
    add_uint("blow_away_power_threshold", r.blow_away_power_threshold);
    add_uint("foul_base_chance_permille", r.foul_base_chance_permille);
    add_uint("critical_save_bonus", r.critical_save_bonus);

    add_uint("dribble_stamina_cost_normal", r.dribble_stamina_cost_normal);
    add_uint("dribble_stamina_cost_fragile", r.dribble_stamina_cost_fragile);
    add_uint("passive_regen_normal", r.passive_regen_normal);
    add_uint("passive_regen_fragile", r.passive_regen_fragile);
    add_uint("fragile_special_surcharge_percent", r.fragile_special_surcharge_percent);
    add_uint("halftime_recovery_percent", r.halftime_recovery_percent);

    add_uint("regulation_half_ticks_normal", r.regulation_half_ticks_normal);
    add_uint("regulation_half_ticks_long", r.regulation_half_ticks_long);
    add_uint("extra_time_half_ticks", r.extra_time_half_ticks);
    add_uint("added_time_max_ticks", r.added_time_max_ticks);
    add_bool("enable_extra_time", r.enable_extra_time);
    add_bool("enable_penalty_shootout", r.enable_penalty_shootout);
    add_uint("penalty_initial_rounds", r.penalty_initial_rounds);

    add_uint("carrier_speed_scale_permille", r.carrier_speed_scale_permille);
    add_uint("defender_speed_scale_permille", r.defender_speed_scale_permille);
    add_uint("pass_speed_scale_permille", r.pass_speed_scale_permille);
    add_uint("shot_power_decay_per_step", r.shot_power_decay_per_step);

    ClassicJsonValue ai{};
    ai.type = ClassicJsonType::object;
    ai.object_value.emplace_back("defense", zone_to_json(r.ai_behavior.defense));
    ai.object_value.emplace_back("midfield", zone_to_json(r.ai_behavior.midfield));
    ai.object_value.emplace_back("attack", zone_to_json(r.ai_behavior.attack));
    root.object_value.emplace_back("ai_behavior", std::move(ai));

    return root;
}

void locate_validation_field(
    const ClassicJsonValue& root,
    std::string_view field_path,
    std::size_t& out_line,
    std::size_t& out_col) noexcept {
    out_line = root.line;
    out_col = root.column;
    const ClassicJsonValue* cur = &root;
    std::size_t pos = 0u;
    while (pos < field_path.size() && cur != nullptr) {
        const std::size_t dot = field_path.find('.', pos);
        const std::string_view part = (dot == std::string_view::npos)
            ? field_path.substr(pos)
            : field_path.substr(pos, dot - pos);
        const ClassicJsonValue* next = cur->find(part);
        if (next == nullptr) {
            break;
        }
        cur = next;
        out_line = cur->line;
        out_col = cur->column;
        if (dot == std::string_view::npos) {
            break;
        }
        pos = dot + 1u;
    }
}

ClassicRulesetParseResult parse_with_base(
    std::string_view json_text,
    const ClassicLogicRuleset& caller_base,
    bool preset_selects_defaults) {
    ClassicRulesetParseResult out{};
    const ClassicJsonParseResult parsed = parse_classic_json(json_text);
    if (!parsed.ok) {
        out.error = parsed.error;
        out.line = parsed.line;
        out.column = parsed.column;
        return out;
    }
    if (parsed.root.type != ClassicJsonType::object) {
        out.error = "Top-level ruleset JSON value must be an object";
        out.line = parsed.root.line;
        out.column = parsed.root.column;
        return out;
    }

    ClassicLogicRuleset working = caller_base;
    bool has_explicit_preset = false;
    if (const ClassicJsonValue* preset_val = parsed.root.find("preset")) {
        if (preset_val->type != ClassicJsonType::string) {
            out.error = "Expected string for 'preset' (original, story, hard, custom)";
            out.line = preset_val->line;
            out.column = preset_val->column;
            return out;
        }
        const auto parsed_preset = parse_classic_difficulty_preset(preset_val->string_value);
        if (!parsed_preset) {
            out.error = std::string("Unknown difficulty preset '") + preset_val->string_value + "'";
            out.line = preset_val->line;
            out.column = preset_val->column;
            return out;
        }
        has_explicit_preset = true;
        if (preset_selects_defaults || *parsed_preset != ClassicDifficultyPreset::custom) {
            working = make_classic_logic_ruleset(*parsed_preset);
        } else {
            working.preset = *parsed_preset;
        }
    }

    const ClassicLogicRuleset baseline = working;

    for (const auto& [k, v] : parsed.root.object_value) {
        if (k == "preset") {
            continue;
        } else if (k == "schema_version") {
            if (!read_bounded_integer(v, k, 1u, 1u, working.schema_version, out)) return out;
        } else if (k == "field_contact_numerator") {
            if (!read_bounded_integer(v, k, 1u, 4096u, working.field_contact_numerator, out)) return out;
        } else if (k == "keeper_save_numerator") {
            if (!read_bounded_integer(v, k, 1u, 4096u, working.keeper_save_numerator, out)) return out;
        } else if (k == "blow_away_power_threshold") {
            if (!read_bounded_integer(v, k, 1u, 65535u, working.blow_away_power_threshold, out)) return out;
        } else if (k == "foul_base_chance_permille") {
            if (!read_bounded_integer(v, k, 0u, 1000u, working.foul_base_chance_permille, out)) return out;
        } else if (k == "critical_save_bonus") {
            if (!read_bounded_integer(v, k, 0u, 1000u, working.critical_save_bonus, out)) return out;
        } else if (k == "dribble_stamina_cost_normal") {
            if (!read_bounded_integer(v, k, 0u, 500u, working.dribble_stamina_cost_normal, out)) return out;
        } else if (k == "dribble_stamina_cost_fragile") {
            if (!read_bounded_integer(v, k, 0u, 500u, working.dribble_stamina_cost_fragile, out)) return out;
        } else if (k == "passive_regen_normal") {
            if (!read_bounded_integer(v, k, 0u, 500u, working.passive_regen_normal, out)) return out;
        } else if (k == "passive_regen_fragile") {
            if (!read_bounded_integer(v, k, 0u, 500u, working.passive_regen_fragile, out)) return out;
        } else if (k == "fragile_special_surcharge_percent") {
            if (!read_bounded_integer(v, k, 0u, 500u, working.fragile_special_surcharge_percent, out)) return out;
        } else if (k == "halftime_recovery_percent") {
            if (!read_bounded_integer(v, k, 0u, 200u, working.halftime_recovery_percent, out)) return out;
        } else if (k == "regulation_half_ticks_normal") {
            if (!read_bounded_integer(v, k, 1u, 3600u, working.regulation_half_ticks_normal, out)) return out;
        } else if (k == "regulation_half_ticks_long") {
            if (!read_bounded_integer(v, k, 1u, 3600u, working.regulation_half_ticks_long, out)) return out;
        } else if (k == "extra_time_half_ticks") {
            if (!read_bounded_integer(v, k, 1u, 3600u, working.extra_time_half_ticks, out)) return out;
        } else if (k == "added_time_max_ticks") {
            if (!read_bounded_integer(v, k, 0u, 600u, working.added_time_max_ticks, out)) return out;
        } else if (k == "enable_extra_time") {
            if (!read_bool_field(v, k, working.enable_extra_time, out)) return out;
        } else if (k == "enable_penalty_shootout") {
            if (!read_bool_field(v, k, working.enable_penalty_shootout, out)) return out;
        } else if (k == "penalty_initial_rounds") {
            if (!read_bounded_integer(v, k, 1u, 20u, working.penalty_initial_rounds, out)) return out;
        } else if (k == "carrier_speed_scale_permille") {
            if (!read_bounded_integer(v, k, 100u, 5000u, working.carrier_speed_scale_permille, out)) return out;
        } else if (k == "defender_speed_scale_permille") {
            if (!read_bounded_integer(v, k, 100u, 5000u, working.defender_speed_scale_permille, out)) return out;
        } else if (k == "pass_speed_scale_permille") {
            if (!read_bounded_integer(v, k, 100u, 5000u, working.pass_speed_scale_permille, out)) return out;
        } else if (k == "shot_power_decay_per_step") {
            if (!read_bounded_integer(v, k, 0u, 255u, working.shot_power_decay_per_step, out)) return out;
        } else if (k == "ai_behavior") {
            if (!apply_ai_behavior_json(v, working.ai_behavior, out)) return out;
        } else {
            out.error = std::string("Unknown ruleset key '") + k + "'";
            out.line = v.line;
            out.column = v.column;
            return out;
        }
    }

    if (!has_explicit_preset && !rules_fields_equal_excluding_preset(working, baseline)) {
        working.preset = ClassicDifficultyPreset::custom;
    }

    const ClassicRulesetValidation validation = working.validate();
    if (!validation.valid) {
        out.error = validation.error;
        locate_validation_field(parsed.root, validation.field, out.line, out.column);
        return out;
    }

    out.ok = true;
    out.ruleset = working;
    return out;
}

} // namespace

bool ClassicAiZoneWeights::operator==(const ClassicAiZoneWeights& other) const noexcept {
    return std::tie(
               shot_weight,
               pass_weight,
               dribble_weight,
               one_two_weight,
               special_move_aggression_permille,
               keeper_rush_aggression_permille) ==
           std::tie(
               other.shot_weight,
               other.pass_weight,
               other.dribble_weight,
               other.one_two_weight,
               other.special_move_aggression_permille,
               other.keeper_rush_aggression_permille);
}

bool ClassicAiZoneWeights::operator!=(const ClassicAiZoneWeights& other) const noexcept {
    return !(*this == other);
}

bool ClassicAiBehaviorWeights::operator==(const ClassicAiBehaviorWeights& other) const noexcept {
    return defense == other.defense && midfield == other.midfield && attack == other.attack;
}

bool ClassicAiBehaviorWeights::operator!=(const ClassicAiBehaviorWeights& other) const noexcept {
    return !(*this == other);
}

const ClassicJsonValue* ClassicJsonValue::find(std::string_view key) const noexcept {
    if (type != ClassicJsonType::object) {
        return nullptr;
    }
    for (const auto& entry : object_value) {
        if (entry.first == key) {
            return &entry.second;
        }
    }
    return nullptr;
}

std::string ClassicJsonValue::dump(int indent) const {
    return dump_classic_json(*this, indent);
}

bool ClassicJsonValue::operator==(const ClassicJsonValue& other) const noexcept {
    if (type != other.type) {
        return false;
    }
    switch (type) {
    case ClassicJsonType::null_value:
        return true;
    case ClassicJsonType::boolean:
        return bool_value == other.bool_value;
    case ClassicJsonType::number:
        if (is_unsigned_integer != other.is_unsigned_integer || is_integer != other.is_integer) {
            return false;
        }
        if (is_unsigned_integer) {
            return uint_value == other.uint_value;
        }
        if (is_integer) {
            return int_value == other.int_value;
        }
        return number_value == other.number_value;
    case ClassicJsonType::string:
        return string_value == other.string_value;
    case ClassicJsonType::array:
        return array_value == other.array_value;
    case ClassicJsonType::object:
        return object_value == other.object_value;
    }
    return false;
}

bool ClassicJsonValue::operator!=(const ClassicJsonValue& other) const noexcept {
    return !(*this == other);
}

ClassicJsonParseResult parse_classic_json(std::string_view json_text) {
    JsonParser parser(json_text);
    return parser.parse();
}

std::string dump_classic_json(const ClassicJsonValue& value, int indent) {
    const int clamped_indent = indent <= 0 ? 0 : std::min(indent, 16);
    std::string out;
    dump_json_value_impl(out, value, 0, clamped_indent);
    return out;
}

ClassicLogicRuleset ClassicLogicRuleset::from_preset(ClassicDifficultyPreset target_preset) {
    return make_classic_logic_ruleset(target_preset);
}

bool ClassicLogicRuleset::is_original_exact() const noexcept {
    if (preset != ClassicDifficultyPreset::original) {
        return false;
    }
    const ClassicLogicRuleset original = make_classic_logic_ruleset(ClassicDifficultyPreset::original);
    return rules_fields_equal_excluding_preset(*this, original);
}

std::uint16_t ClassicLogicRuleset::evaluate_field_contact_ratio(
    std::uint16_t incoming_power,
    std::uint16_t defender_strength) const noexcept {
    if (is_original_exact()) {
        const auto numerator = static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(incoming_power) * static_cast<std::uint32_t>(field_contact_numerator));
        const unsigned quotient = defender_strength != 0u
            ? static_cast<unsigned>(numerator) / static_cast<unsigned>(defender_strength)
            : 65535u;
        return static_cast<std::uint16_t>(quotient > 255u ? 255u : quotient);
    }
    if (defender_strength == 0u) {
        return 65535u;
    }
    const std::uint64_t product =
        static_cast<std::uint64_t>(incoming_power) * static_cast<std::uint64_t>(field_contact_numerator);
    const std::uint64_t quotient = product / static_cast<std::uint64_t>(defender_strength);
    return static_cast<std::uint16_t>(std::min<std::uint64_t>(quotient, 65535ull));
}

std::uint16_t ClassicLogicRuleset::evaluate_keeper_save_ratio(
    std::uint16_t incoming_power,
    std::uint16_t keeper_strength) const noexcept {
    if (is_original_exact()) {
        const auto numerator = static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(incoming_power) * static_cast<std::uint32_t>(keeper_save_numerator));
        const unsigned quotient = keeper_strength != 0u
            ? static_cast<unsigned>(numerator) / static_cast<unsigned>(keeper_strength)
            : 65535u;
        return static_cast<std::uint16_t>(quotient > 255u ? 255u : quotient);
    }
    if (keeper_strength == 0u) {
        return 65535u;
    }
    const std::uint64_t product =
        static_cast<std::uint64_t>(incoming_power) * static_cast<std::uint64_t>(keeper_save_numerator);
    const std::uint64_t quotient = product / static_cast<std::uint64_t>(keeper_strength);
    return static_cast<std::uint16_t>(std::min<std::uint64_t>(quotient, 65535ull));
}

std::uint16_t ClassicLogicRuleset::apply_fragile_stamina_cost(
    std::uint16_t base_cost,
    bool is_fragile_actor) const noexcept {
    if (!is_fragile_actor) {
        return base_cost;
    }
    if (is_original_exact()) {
        return static_cast<std::uint16_t>(unsigned(base_cost) + unsigned(base_cost) / 2u);
    }
    const std::uint64_t surcharge =
        (static_cast<std::uint64_t>(base_cost) * static_cast<std::uint64_t>(fragile_special_surcharge_percent)) / 100ull;
    const std::uint64_t total = static_cast<std::uint64_t>(base_cost) + surcharge;
    return static_cast<std::uint16_t>(std::min<std::uint64_t>(total, 65535ull));
}

int ClassicLogicRuleset::compute_dribble_stamina_delta(bool is_fragile_actor) const noexcept {
    const std::uint16_t cost = is_fragile_actor ? dribble_stamina_cost_fragile : dribble_stamina_cost_normal;
    return -static_cast<int>(cost);
}

int ClassicLogicRuleset::compute_passive_stamina_regen(bool is_fragile_actor) const noexcept {
    const std::uint16_t regen = is_fragile_actor ? passive_regen_fragile : passive_regen_normal;
    return static_cast<int>(regen);
}

std::uint16_t ClassicLogicRuleset::compute_halftime_recovery_amount(
    std::uint16_t max_stamina,
    bool is_fragile_actor,
    std::uint8_t period) const noexcept {
    if (period != 1u && period != 2u) {
        return 0u;
    }
    const unsigned shift = static_cast<unsigned>((is_fragile_actor ? 4u : 3u) - (period == 2u ? 1u : 0u));
    const std::uint16_t base_recovery = static_cast<std::uint16_t>(max_stamina >> shift);
    if (is_original_exact()) {
        return base_recovery;
    }
    const std::uint32_t scaled =
        (static_cast<std::uint32_t>(base_recovery) * static_cast<std::uint32_t>(halftime_recovery_percent)) / 100u;
    return static_cast<std::uint16_t>(std::min<std::uint32_t>(scaled, max_stamina));
}

std::uint16_t ClassicLogicRuleset::scale_carrier_speed(std::uint16_t base_speed) const noexcept {
    return scale_permille_value(base_speed, carrier_speed_scale_permille, is_original_exact());
}

std::uint16_t ClassicLogicRuleset::scale_defender_speed(std::uint16_t base_speed) const noexcept {
    return scale_permille_value(base_speed, defender_speed_scale_permille, is_original_exact());
}

std::uint16_t ClassicLogicRuleset::scale_pass_speed(std::uint16_t base_speed) const noexcept {
    return scale_permille_value(base_speed, pass_speed_scale_permille, is_original_exact());
}

std::uint16_t ClassicLogicRuleset::apply_shot_power_decay(
    std::uint16_t incoming_power,
    std::uint16_t flight_steps) const noexcept {
    if (shot_power_decay_per_step == 0u || flight_steps == 0u) {
        return incoming_power;
    }
    const std::uint32_t total_decay =
        static_cast<std::uint32_t>(shot_power_decay_per_step) * static_cast<std::uint32_t>(flight_steps);
    if (total_decay >= incoming_power) {
        return 0u;
    }
    return static_cast<std::uint16_t>(incoming_power - total_decay);
}

bool ClassicLogicRuleset::exceeds_blow_away_threshold(std::uint16_t incoming_power) const noexcept {
    return incoming_power >= blow_away_power_threshold;
}

bool ClassicLogicRuleset::triggers_foul_roll(
    std::uint8_t random_byte,
    bool in_keeper_area) const noexcept {
    if (is_original_exact()) {
        return random_byte <= (in_keeper_area ? 15u : 63u);
    }
    if (foul_base_chance_permille == 0u) {
        return false;
    }
    if (!in_keeper_area && foul_base_chance_permille >= 1000u) {
        return true;
    }
    const unsigned effective_permille = in_keeper_area
        ? static_cast<unsigned>(foul_base_chance_permille) / 4u
        : static_cast<unsigned>(foul_base_chance_permille);
    if (effective_permille >= 1000u) {
        return true;
    }
    const unsigned threshold_256 = (effective_permille * 256u + 500u) / 1000u;
    return static_cast<unsigned>(random_byte) < threshold_256;
}

const ClassicAiZoneWeights& ClassicLogicRuleset::ai_zone(ClassicFieldZone zone) const noexcept {
    switch (zone) {
    case ClassicFieldZone::defense: return ai_behavior.defense;
    case ClassicFieldZone::midfield: return ai_behavior.midfield;
    case ClassicFieldZone::attack: return ai_behavior.attack;
    }
    return ai_behavior.midfield;
}

std::uint32_t ClassicLogicRuleset::deterministic_crc32() const noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    static constexpr std::array<std::uint8_t, 8> kMagic{'C', 'M', 'J', 'L', 'R', '0', '1', '\0'};
    for (const std::uint8_t b : kMagic) {
        crc32_update_byte(crc, b);
    }

    crc32_update_u32_le(crc, schema_version);
    crc32_update_byte(crc, static_cast<std::uint8_t>(preset));

    crc32_update_u16_le(crc, field_contact_numerator);
    crc32_update_u16_le(crc, keeper_save_numerator);
    crc32_update_u16_le(crc, blow_away_power_threshold);
    crc32_update_u16_le(crc, foul_base_chance_permille);
    crc32_update_u16_le(crc, critical_save_bonus);

    crc32_update_u16_le(crc, dribble_stamina_cost_normal);
    crc32_update_u16_le(crc, dribble_stamina_cost_fragile);
    crc32_update_u16_le(crc, passive_regen_normal);
    crc32_update_u16_le(crc, passive_regen_fragile);
    crc32_update_u16_le(crc, fragile_special_surcharge_percent);
    crc32_update_u16_le(crc, halftime_recovery_percent);

    crc32_update_u16_le(crc, regulation_half_ticks_normal);
    crc32_update_u16_le(crc, regulation_half_ticks_long);
    crc32_update_u16_le(crc, extra_time_half_ticks);
    crc32_update_u16_le(crc, added_time_max_ticks);
    crc32_update_byte(crc, enable_extra_time ? 1u : 0u);
    crc32_update_byte(crc, enable_penalty_shootout ? 1u : 0u);
    crc32_update_byte(crc, penalty_initial_rounds);

    crc32_update_u16_le(crc, carrier_speed_scale_permille);
    crc32_update_u16_le(crc, defender_speed_scale_permille);
    crc32_update_u16_le(crc, pass_speed_scale_permille);
    crc32_update_u16_le(crc, shot_power_decay_per_step);

    crc32_update_zone(crc, ai_behavior.defense);
    crc32_update_zone(crc, ai_behavior.midfield);
    crc32_update_zone(crc, ai_behavior.attack);

    return ~crc;
}

ClassicRulesetValidation ClassicLogicRuleset::validate() const {
    ClassicRulesetValidation out{};
    const auto fail = [&](std::string field_name, std::string msg) -> ClassicRulesetValidation {
        out.valid = false;
        out.field = std::move(field_name);
        out.error = std::move(msg);
        return out;
    };

    if (schema_version != current_schema_version) {
        return fail("schema_version", "Unsupported ClassicLogicRuleset schema_version (expected 1)");
    }
    if (static_cast<std::uint8_t>(preset) > static_cast<std::uint8_t>(ClassicDifficultyPreset::custom)) {
        return fail("preset", "Invalid ClassicDifficultyPreset value");
    }

    if (field_contact_numerator == 0u || field_contact_numerator > 4096u) {
        return fail("field_contact_numerator", "field_contact_numerator must be in 1..4096");
    }
    if (keeper_save_numerator == 0u || keeper_save_numerator > 4096u) {
        return fail("keeper_save_numerator", "keeper_save_numerator must be in 1..4096");
    }
    if (blow_away_power_threshold == 0u) {
        return fail("blow_away_power_threshold", "blow_away_power_threshold must be in 1..65535");
    }
    if (foul_base_chance_permille > 1000u) {
        return fail("foul_base_chance_permille", "foul_base_chance_permille must be in 0..1000");
    }
    if (critical_save_bonus > 1000u) {
        return fail("critical_save_bonus", "critical_save_bonus must be in 0..1000");
    }

    if (dribble_stamina_cost_normal > 500u) {
        return fail("dribble_stamina_cost_normal", "dribble_stamina_cost_normal must be in 0..500");
    }
    if (dribble_stamina_cost_fragile > 500u) {
        return fail("dribble_stamina_cost_fragile", "dribble_stamina_cost_fragile must be in 0..500");
    }
    if (passive_regen_normal > 500u) {
        return fail("passive_regen_normal", "passive_regen_normal must be in 0..500");
    }
    if (passive_regen_fragile > 500u) {
        return fail("passive_regen_fragile", "passive_regen_fragile must be in 0..500");
    }
    if (fragile_special_surcharge_percent > 500u) {
        return fail("fragile_special_surcharge_percent", "fragile_special_surcharge_percent must be in 0..500");
    }
    if (halftime_recovery_percent > 200u) {
        return fail("halftime_recovery_percent", "halftime_recovery_percent must be in 0..200");
    }

    if (regulation_half_ticks_normal == 0u || regulation_half_ticks_normal > 3600u) {
        return fail("regulation_half_ticks_normal", "regulation_half_ticks_normal must be in 1..3600");
    }
    if (regulation_half_ticks_long == 0u || regulation_half_ticks_long > 3600u) {
        return fail("regulation_half_ticks_long", "regulation_half_ticks_long must be in 1..3600");
    }
    if (extra_time_half_ticks == 0u || extra_time_half_ticks > 3600u) {
        return fail("extra_time_half_ticks", "extra_time_half_ticks must be in 1..3600");
    }
    if (added_time_max_ticks > 600u) {
        return fail("added_time_max_ticks", "added_time_max_ticks must be in 0..600");
    }
    if (penalty_initial_rounds == 0u || penalty_initial_rounds > 20u) {
        return fail("penalty_initial_rounds", "penalty_initial_rounds must be in 1..20");
    }

    if (carrier_speed_scale_permille < 100u || carrier_speed_scale_permille > 5000u) {
        return fail("carrier_speed_scale_permille", "carrier_speed_scale_permille must be in 100..5000");
    }
    if (defender_speed_scale_permille < 100u || defender_speed_scale_permille > 5000u) {
        return fail("defender_speed_scale_permille", "defender_speed_scale_permille must be in 100..5000");
    }
    if (pass_speed_scale_permille < 100u || pass_speed_scale_permille > 5000u) {
        return fail("pass_speed_scale_permille", "pass_speed_scale_permille must be in 100..5000");
    }
    if (shot_power_decay_per_step > 255u) {
        return fail("shot_power_decay_per_step", "shot_power_decay_per_step must be in 0..255");
    }

    if (!validate_zone(ai_behavior.defense, "ai_behavior.defense", out)) return out;
    if (!validate_zone(ai_behavior.midfield, "ai_behavior.midfield", out)) return out;
    if (!validate_zone(ai_behavior.attack, "ai_behavior.attack", out)) return out;

    out.valid = true;
    return out;
}

std::string ClassicLogicRuleset::to_json(int indent) const {
    return ruleset_to_json_dom(*this).dump(indent);
}

bool ClassicLogicRuleset::operator==(const ClassicLogicRuleset& other) const noexcept {
    return preset == other.preset && rules_fields_equal_excluding_preset(*this, other);
}

bool ClassicLogicRuleset::operator!=(const ClassicLogicRuleset& other) const noexcept {
    return !(*this == other);
}

ClassicLogicRuleset make_classic_logic_ruleset(ClassicDifficultyPreset preset) {
    ClassicLogicRuleset r{};
    switch (preset) {
    case ClassicDifficultyPreset::original:
        r.preset = ClassicDifficultyPreset::original;
        return r;

    case ClassicDifficultyPreset::story:
        r.preset = ClassicDifficultyPreset::story;
        r.field_contact_numerator = 72u;
        r.keeper_save_numerator = 208u;
        r.blow_away_power_threshold = 144u;
        r.foul_base_chance_permille = 150u;
        r.critical_save_bonus = 48u;
        r.dribble_stamina_cost_normal = 2u;
        r.dribble_stamina_cost_fragile = 3u;
        r.passive_regen_normal = 3u;
        r.passive_regen_fragile = 2u;
        r.fragile_special_surcharge_percent = 25u;
        r.halftime_recovery_percent = 150u;
        r.regulation_half_ticks_normal = 180u;
        r.regulation_half_ticks_long = 210u;
        r.extra_time_half_ticks = 90u;
        r.added_time_max_ticks = 8u;
        r.enable_extra_time = true;
        r.enable_penalty_shootout = true;
        r.penalty_initial_rounds = 5u;
        r.carrier_speed_scale_permille = 1050u;
        r.defender_speed_scale_permille = 900u;
        r.pass_speed_scale_permille = 1050u;
        r.shot_power_decay_per_step = 0u;
        r.ai_behavior.defense = make_zone(0u, 55u, 40u, 5u, 75u, 50u);
        r.ai_behavior.midfield = make_zone(5u, 45u, 40u, 10u, 125u, 100u);
        r.ai_behavior.attack = make_zone(40u, 30u, 25u, 5u, 225u, 300u);
        return r;

    case ClassicDifficultyPreset::hard:
        r.preset = ClassicDifficultyPreset::hard;
        r.field_contact_numerator = 56u;
        r.keeper_save_numerator = 176u;
        r.blow_away_power_threshold = 192u;
        r.foul_base_chance_permille = 320u;
        r.critical_save_bonus = 88u;
        r.dribble_stamina_cost_normal = 4u;
        r.dribble_stamina_cost_fragile = 6u;
        r.passive_regen_normal = 1u;
        r.passive_regen_fragile = 1u;
        r.fragile_special_surcharge_percent = 65u;
        r.halftime_recovery_percent = 75u;
        r.regulation_half_ticks_normal = 210u;
        r.regulation_half_ticks_long = 240u;
        r.extra_time_half_ticks = 90u;
        r.added_time_max_ticks = 16u;
        r.enable_extra_time = true;
        r.enable_penalty_shootout = true;
        r.penalty_initial_rounds = 5u;
        r.carrier_speed_scale_permille = 950u;
        r.defender_speed_scale_permille = 1150u;
        r.pass_speed_scale_permille = 1000u;
        r.shot_power_decay_per_step = 1u;
        r.ai_behavior.defense = make_zone(0u, 65u, 15u, 20u, 300u, 200u);
        r.ai_behavior.midfield = make_zone(15u, 45u, 15u, 25u, 500u, 350u);
        r.ai_behavior.attack = make_zone(65u, 15u, 5u, 15u, 750u, 750u);
        return r;

    case ClassicDifficultyPreset::custom:
        r.preset = ClassicDifficultyPreset::custom;
        return r;
    }
    r.preset = ClassicDifficultyPreset::original;
    return r;
}

std::string_view classic_difficulty_preset_name(ClassicDifficultyPreset preset) noexcept {
    switch (preset) {
    case ClassicDifficultyPreset::original: return "original";
    case ClassicDifficultyPreset::story: return "story";
    case ClassicDifficultyPreset::hard: return "hard";
    case ClassicDifficultyPreset::custom: return "custom";
    }
    return "custom";
}

std::optional<ClassicDifficultyPreset> parse_classic_difficulty_preset(std::string_view name) noexcept {
    if (name == "original") return ClassicDifficultyPreset::original;
    if (name == "story") return ClassicDifficultyPreset::story;
    if (name == "hard") return ClassicDifficultyPreset::hard;
    if (name == "custom") return ClassicDifficultyPreset::custom;
    return std::nullopt;
}

ClassicRulesetParseResult parse_classic_logic_ruleset_json(std::string_view json_text) {
    return parse_with_base(json_text, make_classic_logic_ruleset(ClassicDifficultyPreset::original), true);
}

ClassicRulesetParseResult parse_classic_logic_ruleset_json(
    std::string_view json_text,
    const ClassicLogicRuleset& base_ruleset) {
    return parse_with_base(json_text, base_ruleset, false);
}

bool apply_classic_logic_ruleset_json(
    ClassicLogicRuleset& target,
    std::string_view json_text,
    std::string* error_out,
    std::size_t* line_out,
    std::size_t* column_out) {
    const ClassicRulesetParseResult res = parse_classic_logic_ruleset_json(json_text, target);
    if (!res.ok) {
        if (error_out) *error_out = res.error;
        if (line_out) *line_out = res.line;
        if (column_out) *column_out = res.column;
        return false;
    }
    target = res.ruleset;
    if (error_out) error_out->clear();
    if (line_out) *line_out = 0u;
    if (column_out) *column_out = 0u;
    return true;
}

} // namespace captain
