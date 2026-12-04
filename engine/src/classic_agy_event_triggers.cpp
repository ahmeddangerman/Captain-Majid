#include "captain/classic_agy_event_triggers.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <sstream>
#include <unordered_set>
#include <utility>

namespace captain {
namespace {

constexpr std::size_t kMaxJsonDepth = 64u;
constexpr std::size_t kMaxConditionDepth = 32u;
constexpr std::size_t kMaxRules = 65536u;
constexpr std::size_t kMaxObjectives = 65536u;
constexpr std::size_t kMaxSerializedStateBytes = 4u * 1024u * 1024u;
constexpr char kStateMagic[8] = {'C', 'M', 'J', 'T', 'R', 'I', 'G', 'S'};
constexpr std::uint8_t kStateVersion = 1u;

std::string format_json_error(std::size_t line, std::size_t column, const std::string& detail) {
    std::ostringstream out;
    out << "line " << line << ", col " << column << ": " << detail;
    return out.str();
}

bool decode_utf8_next(std::string_view text, std::size_t& pos, std::uint32_t& codepoint) noexcept {
    if (pos >= text.size()) return false;
    const auto b0 = static_cast<unsigned char>(text[pos]);
    if (b0 <= 0x7Fu) {
        codepoint = b0;
        ++pos;
        return true;
    }
    if (b0 >= 0xC2u && b0 <= 0xDFu) {
        if (pos + 1u >= text.size()) return false;
        const auto b1 = static_cast<unsigned char>(text[pos + 1u]);
        if ((b1 & 0xC0u) != 0x80u) return false;
        codepoint = (static_cast<std::uint32_t>(b0 & 0x1Fu) << 6u) | static_cast<std::uint32_t>(b1 & 0x3Fu);
        pos += 2u;
        return true;
    }
    if (b0 >= 0xE0u && b0 <= 0xEFu) {
        if (pos + 2u >= text.size()) return false;
        const auto b1 = static_cast<unsigned char>(text[pos + 1u]);
        const auto b2 = static_cast<unsigned char>(text[pos + 2u]);
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return false;
        if (b0 == 0xE0u && b1 < 0xA0u) return false; // overlong
        if (b0 == 0xEDu && b1 >= 0xA0u) return false; // UTF-16 surrogate U+D800..U+DFFF
        codepoint = (static_cast<std::uint32_t>(b0 & 0x0Fu) << 12u) |
                    (static_cast<std::uint32_t>(b1 & 0x3Fu) << 6u) |
                    static_cast<std::uint32_t>(b2 & 0x3Fu);
        pos += 3u;
        return true;
    }
    if (b0 >= 0xF0u && b0 <= 0xF4u) {
        if (pos + 3u >= text.size()) return false;
        const auto b1 = static_cast<unsigned char>(text[pos + 1u]);
        const auto b2 = static_cast<unsigned char>(text[pos + 2u]);
        const auto b3 = static_cast<unsigned char>(text[pos + 3u]);
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return false;
        if (b0 == 0xF0u && b1 < 0x90u) return false; // overlong
        if (b0 == 0xF4u && b1 > 0x8Fu) return false; // > U+10FFFF
        codepoint = (static_cast<std::uint32_t>(b0 & 0x07u) << 18u) |
                    (static_cast<std::uint32_t>(b1 & 0x3Fu) << 12u) |
                    (static_cast<std::uint32_t>(b2 & 0x3Fu) << 6u) |
                    static_cast<std::uint32_t>(b3 & 0x3Fu);
        pos += 4u;
        return true;
    }
    return false;
}

void append_utf8_codepoint(std::string& out, std::uint32_t cp) {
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

bool is_team_stat(ClassicStatThresholdKind kind) noexcept {
    switch (kind) {
    case ClassicStatThresholdKind::goals:
    case ClassicStatThresholdKind::shots:
    case ClassicStatThresholdKind::shots_on_target:
    case ClassicStatThresholdKind::keeper_saves:
    case ClassicStatThresholdKind::possession_ticks:
    case ClassicStatThresholdKind::possession_percent:
    case ClassicStatThresholdKind::passes_attempted:
    case ClassicStatThresholdKind::passes_completed:
    case ClassicStatThresholdKind::interceptions:
    case ClassicStatThresholdKind::special_moves:
    case ClassicStatThresholdKind::fouls:
        return true;
    case ClassicStatThresholdKind::actor_stamina:
    case ClassicStatThresholdKind::actor_shot_power_bonus:
    case ClassicStatThresholdKind::actor_tackle_bonus:
    case ClassicStatThresholdKind::actor_speed_bonus:
        return false;
    }
    return false;
}

bool compare_signed(std::int64_t lhs, ClassicComparisonOp op, std::int64_t rhs) noexcept {
    switch (op) {
    case ClassicComparisonOp::eq: return lhs == rhs;
    case ClassicComparisonOp::lt: return lhs < rhs;
    case ClassicComparisonOp::le: return lhs <= rhs;
    case ClassicComparisonOp::gt: return lhs > rhs;
    case ClassicComparisonOp::ge: return lhs >= rhs;
    }
    return false;
}

std::string_view to_string(ClassicMatchEventKind kind) {
    switch (kind) {
    case ClassicMatchEventKind::none: return "none";
    case ClassicMatchEventKind::kickoff: return "kickoff";
    case ClassicMatchEventKind::halftime: return "halftime";
    case ClassicMatchEventKind::fulltime: return "fulltime";
    case ClassicMatchEventKind::extra_time_start: return "extra_time_start";
    case ClassicMatchEventKind::penalty_start: return "penalty_start";
    case ClassicMatchEventKind::encounter_start: return "encounter_start";
    case ClassicMatchEventKind::shot_fired: return "shot_fired";
    case ClassicMatchEventKind::keeper_duel: return "keeper_duel";
    case ClassicMatchEventKind::goal_scored: return "goal_scored";
    case ClassicMatchEventKind::foul_called: return "foul_called";
    case ClassicMatchEventKind::pass_completed: return "pass_completed";
    case ClassicMatchEventKind::interception: return "interception";
    }
    throw std::invalid_argument("Invalid ClassicMatchEventKind");
}

std::string_view to_string(ClassicComparisonOp op) {
    switch (op) {
    case ClassicComparisonOp::eq: return "eq";
    case ClassicComparisonOp::lt: return "lt";
    case ClassicComparisonOp::le: return "le";
    case ClassicComparisonOp::gt: return "gt";
    case ClassicComparisonOp::ge: return "ge";
    }
    throw std::invalid_argument("Invalid ClassicComparisonOp");
}

std::string_view to_string(ClassicPossessionFilter filter) {
    switch (filter) {
    case ClassicPossessionFilter::any: return "any";
    case ClassicPossessionFilter::home: return "home";
    case ClassicPossessionFilter::away: return "away";
    }
    throw std::invalid_argument("Invalid ClassicPossessionFilter");
}

std::string_view to_string(ClassicTriggerTeamSide side) {
    switch (side) {
    case ClassicTriggerTeamSide::home: return "home";
    case ClassicTriggerTeamSide::away: return "away";
    }
    throw std::invalid_argument("Invalid ClassicTriggerTeamSide");
}

std::string_view to_string(ClassicStatThresholdKind stat) {
    switch (stat) {
    case ClassicStatThresholdKind::goals: return "goals";
    case ClassicStatThresholdKind::shots: return "shots";
    case ClassicStatThresholdKind::shots_on_target: return "shots_on_target";
    case ClassicStatThresholdKind::keeper_saves: return "keeper_saves";
    case ClassicStatThresholdKind::possession_ticks: return "possession_ticks";
    case ClassicStatThresholdKind::possession_percent: return "possession_percent";
    case ClassicStatThresholdKind::passes_attempted: return "passes_attempted";
    case ClassicStatThresholdKind::passes_completed: return "passes_completed";
    case ClassicStatThresholdKind::interceptions: return "interceptions";
    case ClassicStatThresholdKind::special_moves: return "special_moves";
    case ClassicStatThresholdKind::fouls: return "fouls";
    case ClassicStatThresholdKind::actor_stamina: return "actor_stamina";
    case ClassicStatThresholdKind::actor_shot_power_bonus: return "actor_shot_power_bonus";
    case ClassicStatThresholdKind::actor_tackle_bonus: return "actor_tackle_bonus";
    case ClassicStatThresholdKind::actor_speed_bonus: return "actor_speed_bonus";
    }
    throw std::invalid_argument("Invalid ClassicStatThresholdKind");
}

std::string_view to_string(ClassicConditionKind kind) {
    switch (kind) {
    case ClassicConditionKind::all_of: return "all_of";
    case ClassicConditionKind::any_of: return "any_of";
    case ClassicConditionKind::match_event: return "match_event";
    case ClassicConditionKind::period_equals: return "period_equals";
    case ClassicConditionKind::clock_range: return "clock_range";
    case ClassicConditionKind::score_state: return "score_state";
    case ClassicConditionKind::ball_in_zone: return "ball_in_zone";
    case ClassicConditionKind::actor_check: return "actor_check";
    case ClassicConditionKind::stat_threshold: return "stat_threshold";
    }
    throw std::invalid_argument("Invalid ClassicConditionKind");
}

std::string_view to_string(ClassicActorStatKind kind) {
    switch (kind) {
    case ClassicActorStatKind::stamina: return "stamina";
    case ClassicActorStatKind::shot_power_bonus: return "shot_power_bonus";
    case ClassicActorStatKind::tackle_bonus: return "tackle_bonus";
    case ClassicActorStatKind::speed_bonus: return "speed_bonus";
    }
    throw std::invalid_argument("Invalid ClassicActorStatKind");
}

std::string_view to_string(ClassicForcedMatchResult result) {
    switch (result) {
    case ClassicForcedMatchResult::none: return "none";
    case ClassicForcedMatchResult::home_win: return "home_win";
    case ClassicForcedMatchResult::away_win: return "away_win";
    case ClassicForcedMatchResult::draw: return "draw";
    }
    throw std::invalid_argument("Invalid ClassicForcedMatchResult");
}

std::string_view to_string(ClassicTriggerActionKind kind) {
    switch (kind) {
    case ClassicTriggerActionKind::play_cutscene: return "play_cutscene";
    case ClassicTriggerActionKind::show_banner_dialogue: return "show_banner_dialogue";
    case ClassicTriggerActionKind::modify_actor_stat: return "modify_actor_stat";
    case ClassicTriggerActionKind::unlock_or_lock_special_move: return "unlock_or_lock_special_move";
    case ClassicTriggerActionKind::switch_audio_track: return "switch_audio_track";
    case ClassicTriggerActionKind::switch_shader_preset: return "switch_shader_preset";
    case ClassicTriggerActionKind::complete_objective: return "complete_objective";
    case ClassicTriggerActionKind::force_match_result: return "force_match_result";
    }
    throw std::invalid_argument("Invalid ClassicTriggerActionKind");
}

std::string_view to_string(ClassicFirePolicy policy) {
    switch (policy) {
    case ClassicFirePolicy::once_per_match: return "once_per_match";
    case ClassicFirePolicy::once_per_period: return "once_per_period";
    case ClassicFirePolicy::cooldown_ticks: return "cooldown_ticks";
    case ClassicFirePolicy::every_match: return "every_match";
    }
    throw std::invalid_argument("Invalid ClassicFirePolicy");
}

std::optional<ClassicMatchEventKind> parse_match_event_kind(std::string_view s) noexcept {
    if (s == "kickoff") return ClassicMatchEventKind::kickoff;
    if (s == "halftime") return ClassicMatchEventKind::halftime;
    if (s == "fulltime") return ClassicMatchEventKind::fulltime;
    if (s == "extra_time_start") return ClassicMatchEventKind::extra_time_start;
    if (s == "penalty_start") return ClassicMatchEventKind::penalty_start;
    if (s == "encounter_start") return ClassicMatchEventKind::encounter_start;
    if (s == "shot_fired") return ClassicMatchEventKind::shot_fired;
    if (s == "keeper_duel") return ClassicMatchEventKind::keeper_duel;
    if (s == "goal_scored") return ClassicMatchEventKind::goal_scored;
    if (s == "foul_called") return ClassicMatchEventKind::foul_called;
    if (s == "pass_completed") return ClassicMatchEventKind::pass_completed;
    if (s == "interception") return ClassicMatchEventKind::interception;
    return std::nullopt;
}

std::optional<ClassicComparisonOp> parse_comparison_op(std::string_view s) noexcept {
    if (s == "eq") return ClassicComparisonOp::eq;
    if (s == "lt") return ClassicComparisonOp::lt;
    if (s == "le") return ClassicComparisonOp::le;
    if (s == "gt") return ClassicComparisonOp::gt;
    if (s == "ge") return ClassicComparisonOp::ge;
    return std::nullopt;
}

std::optional<ClassicPossessionFilter> parse_possession_filter(std::string_view s) noexcept {
    if (s == "any") return ClassicPossessionFilter::any;
    if (s == "home") return ClassicPossessionFilter::home;
    if (s == "away") return ClassicPossessionFilter::away;
    return std::nullopt;
}

std::optional<ClassicTriggerTeamSide> parse_team_side(std::string_view s) noexcept {
    if (s == "home") return ClassicTriggerTeamSide::home;
    if (s == "away") return ClassicTriggerTeamSide::away;
    return std::nullopt;
}

std::optional<ClassicStatThresholdKind> parse_stat_threshold_kind(std::string_view s) noexcept {
    if (s == "goals") return ClassicStatThresholdKind::goals;
    if (s == "shots") return ClassicStatThresholdKind::shots;
    if (s == "shots_on_target") return ClassicStatThresholdKind::shots_on_target;
    if (s == "keeper_saves") return ClassicStatThresholdKind::keeper_saves;
    if (s == "possession_ticks") return ClassicStatThresholdKind::possession_ticks;
    if (s == "possession_percent") return ClassicStatThresholdKind::possession_percent;
    if (s == "passes_attempted") return ClassicStatThresholdKind::passes_attempted;
    if (s == "passes_completed") return ClassicStatThresholdKind::passes_completed;
    if (s == "interceptions") return ClassicStatThresholdKind::interceptions;
    if (s == "special_moves") return ClassicStatThresholdKind::special_moves;
    if (s == "fouls") return ClassicStatThresholdKind::fouls;
    if (s == "actor_stamina") return ClassicStatThresholdKind::actor_stamina;
    if (s == "actor_shot_power_bonus") return ClassicStatThresholdKind::actor_shot_power_bonus;
    if (s == "actor_tackle_bonus") return ClassicStatThresholdKind::actor_tackle_bonus;
    if (s == "actor_speed_bonus") return ClassicStatThresholdKind::actor_speed_bonus;
    return std::nullopt;
}

std::optional<ClassicConditionKind> parse_condition_kind(std::string_view s) noexcept {
    if (s == "all_of") return ClassicConditionKind::all_of;
    if (s == "any_of") return ClassicConditionKind::any_of;
    if (s == "match_event") return ClassicConditionKind::match_event;
    if (s == "period_equals") return ClassicConditionKind::period_equals;
    if (s == "clock_range") return ClassicConditionKind::clock_range;
    if (s == "score_state") return ClassicConditionKind::score_state;
    if (s == "ball_in_zone") return ClassicConditionKind::ball_in_zone;
    if (s == "actor_check") return ClassicConditionKind::actor_check;
    if (s == "stat_threshold") return ClassicConditionKind::stat_threshold;
    return std::nullopt;
}

std::optional<ClassicActorStatKind> parse_actor_stat_kind(std::string_view s) noexcept {
    if (s == "stamina") return ClassicActorStatKind::stamina;
    if (s == "shot_power_bonus") return ClassicActorStatKind::shot_power_bonus;
    if (s == "tackle_bonus") return ClassicActorStatKind::tackle_bonus;
    if (s == "speed_bonus") return ClassicActorStatKind::speed_bonus;
    return std::nullopt;
}

std::optional<ClassicForcedMatchResult> parse_forced_match_result(std::string_view s) noexcept {
    if (s == "none") return ClassicForcedMatchResult::none;
    if (s == "home_win") return ClassicForcedMatchResult::home_win;
    if (s == "away_win") return ClassicForcedMatchResult::away_win;
    if (s == "draw") return ClassicForcedMatchResult::draw;
    return std::nullopt;
}

std::optional<ClassicTriggerActionKind> parse_action_kind(std::string_view s) noexcept {
    if (s == "play_cutscene") return ClassicTriggerActionKind::play_cutscene;
    if (s == "show_banner_dialogue") return ClassicTriggerActionKind::show_banner_dialogue;
    if (s == "modify_actor_stat") return ClassicTriggerActionKind::modify_actor_stat;
    if (s == "unlock_or_lock_special_move") return ClassicTriggerActionKind::unlock_or_lock_special_move;
    if (s == "switch_audio_track") return ClassicTriggerActionKind::switch_audio_track;
    if (s == "switch_shader_preset") return ClassicTriggerActionKind::switch_shader_preset;
    if (s == "complete_objective") return ClassicTriggerActionKind::complete_objective;
    if (s == "force_match_result") return ClassicTriggerActionKind::force_match_result;
    return std::nullopt;
}

std::optional<ClassicFirePolicy> parse_fire_policy(std::string_view s) noexcept {
    if (s == "once_per_match") return ClassicFirePolicy::once_per_match;
    if (s == "once_per_period") return ClassicFirePolicy::once_per_period;
    if (s == "cooldown_ticks") return ClassicFirePolicy::cooldown_ticks;
    if (s == "every_match") return ClassicFirePolicy::every_match;
    return std::nullopt;
}

// ============================================================================
// Strict JSON DOM & RFC 8259 Parser
// ============================================================================

enum class JsonKind : std::uint8_t {
    null_value = 0,
    boolean,
    signed_int,
    unsigned_int,
    floating,
    string,
    array,
    object
};

struct JsonValue;

struct JsonMember {
    std::string key{};
    std::size_t key_line = 0;
    std::size_t key_col = 0;
    std::vector<JsonValue> value_box{}; // Single-element vector avoids incomplete type issues
    const JsonValue& value() const { return value_box[0]; }
};

struct JsonValue {
    JsonKind kind = JsonKind::null_value;
    std::size_t line = 1;
    std::size_t column = 1;
    bool bool_val = false;
    std::int64_t int_val = 0;
    std::uint64_t uint_val = 0;
    std::string str_val{};
    std::vector<JsonValue> array_val{};
    std::vector<JsonMember> object_val{};
};

std::string_view json_kind_name(JsonKind kind) noexcept {
    switch (kind) {
    case JsonKind::null_value: return "null";
    case JsonKind::boolean: return "boolean";
    case JsonKind::signed_int:
    case JsonKind::unsigned_int: return "integer";
    case JsonKind::floating: return "number";
    case JsonKind::string: return "string";
    case JsonKind::array: return "array";
    case JsonKind::object: return "object";
    }
    return "unknown";
}

class StrictJsonParser {
public:
    explicit StrictJsonParser(std::string_view input) : src_(input) {}

    JsonValue parse_root() {
        skip_whitespace();
        if (at_end()) {
            fail_here("empty JSON document");
        }
        JsonValue root = parse_value(0u);
        skip_whitespace();
        if (!at_end()) {
            fail_here("unexpected trailing content after JSON root value");
        }
        return root;
    }

private:
    std::string_view src_{};
    std::size_t pos_ = 0;
    std::size_t line_ = 1;
    std::size_t col_ = 1;

    bool at_end() const noexcept { return pos_ >= src_.size(); }

    unsigned char peek() const noexcept {
        return static_cast<unsigned char>(src_[pos_]);
    }

    void advance_ascii() noexcept {
        if (src_[pos_] == '\n') {
            ++line_;
            col_ = 1u;
        } else {
            ++col_;
        }
        ++pos_;
    }

    [[noreturn]] void fail_at(std::size_t line, std::size_t col, const std::string& msg) const {
        throw ClassicTriggerJsonError(line, col, msg);
    }

    [[noreturn]] void fail_here(const std::string& msg) const {
        fail_at(line_, col_, msg);
    }

    void skip_whitespace() noexcept {
        while (!at_end()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                advance_ascii();
            } else {
                break;
            }
        }
    }

    void expect_literal(std::string_view lit, std::size_t start_line, std::size_t start_col) {
        for (std::size_t i = 0; i < lit.size(); ++i) {
            if (at_end() || src_[pos_] != lit[i]) {
                fail_at(start_line, start_col, std::string("invalid JSON literal (expected '") + std::string(lit) + "')");
            }
            advance_ascii();
        }
    }

    std::uint16_t parse_hex4(std::size_t esc_line, std::size_t esc_col) {
        std::uint16_t val = 0;
        for (int i = 0; i < 4; ++i) {
            if (at_end()) {
                fail_at(esc_line, esc_col, "unterminated \\uXXXX escape in string");
            }
            const char c = src_[pos_];
            std::uint16_t digit = 0;
            if (c >= '0' && c <= '9') {
                digit = static_cast<std::uint16_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                digit = static_cast<std::uint16_t>(10 + (c - 'a'));
            } else if (c >= 'A' && c <= 'F') {
                digit = static_cast<std::uint16_t>(10 + (c - 'A'));
            } else {
                fail_here("invalid hexadecimal digit in \\uXXXX escape");
            }
            val = static_cast<std::uint16_t>((val << 4u) | digit);
            advance_ascii();
        }
        return val;
    }

    std::string parse_string_token() {
        const std::size_t start_line = line_;
        const std::size_t start_col = col_;
        if (at_end() || src_[pos_] != '"') {
            fail_here("expected '\"' to start JSON string");
        }
        advance_ascii();
        std::string result;
        while (!at_end()) {
            const auto b = peek();
            if (b == '"') {
                advance_ascii();
                return result;
            }
            if (b < 0x20u) {
                fail_here("unescaped control character in JSON string");
            }
            if (b == '\\') {
                const std::size_t esc_line = line_;
                const std::size_t esc_col = col_;
                advance_ascii();
                if (at_end()) {
                    fail_at(esc_line, esc_col, "unterminated escape sequence in JSON string");
                }
                const char esc = src_[pos_];
                advance_ascii();
                switch (esc) {
                case '"': result.push_back('"'); break;
                case '\\': result.push_back('\\'); break;
                case '/': result.push_back('/'); break;
                case 'b': result.push_back('\b'); break;
                case 'f': result.push_back('\f'); break;
                case 'n': result.push_back('\n'); break;
                case 'r': result.push_back('\r'); break;
                case 't': result.push_back('\t'); break;
                case 'u': {
                    const std::uint16_t code1 = parse_hex4(esc_line, esc_col);
                    if (code1 >= 0xDC00u && code1 <= 0xDFFFu) {
                        fail_at(esc_line, esc_col, "unexpected low UTF-16 surrogate in \\uXXXX escape");
                    }
                    if (code1 >= 0xD800u && code1 <= 0xDBFFu) {
                        if (pos_ + 1u >= src_.size() || src_[pos_] != '\\' || src_[pos_ + 1u] != 'u') {
                            fail_at(esc_line, esc_col, "unpaired high UTF-16 surrogate in \\uXXXX escape");
                        }
                        const std::size_t esc2_line = line_;
                        const std::size_t esc2_col = col_;
                        advance_ascii(); // '\'
                        advance_ascii(); // 'u'
                        const std::uint16_t code2 = parse_hex4(esc2_line, esc2_col);
                        if (code2 < 0xDC00u || code2 > 0xDFFFu) {
                            fail_at(esc2_line, esc2_col, "invalid low UTF-16 surrogate after high surrogate");
                        }
                        const std::uint32_t cp =
                            0x10000u + ((static_cast<std::uint32_t>(code1 - 0xD800u) << 10u) |
                                        static_cast<std::uint32_t>(code2 - 0xDC00u));
                        append_utf8_codepoint(result, cp);
                    } else {
                        append_utf8_codepoint(result, code1);
                    }
                    break;
                }
                default:
                    fail_at(esc_line, esc_col, std::string("invalid JSON escape sequence '\\") + esc + "'");
                }
                continue;
            }
            if (b <= 0x7Fu) {
                result.push_back(static_cast<char>(b));
                advance_ascii();
                continue;
            }
            const std::size_t cp_line = line_;
            const std::size_t cp_col = col_;
            std::size_t next_pos = pos_;
            std::uint32_t cp = 0;
            if (!decode_utf8_next(src_, next_pos, cp)) {
                fail_at(cp_line, cp_col, "invalid UTF-8 byte sequence in JSON string");
            }
            result.append(src_.substr(pos_, next_pos - pos_));
            pos_ = next_pos;
            ++col_;
        }
        fail_at(start_line, start_col, "unterminated JSON string");
    }

    JsonValue parse_number(std::size_t start_line, std::size_t start_col) {
        const std::size_t start_pos = pos_;
        bool negative = false;
        if (src_[pos_] == '-') {
            negative = true;
            advance_ascii();
            if (at_end()) {
                fail_at(start_line, start_col, "invalid number: lone '-'");
            }
        }
        if (src_[pos_] == '0') {
            advance_ascii();
            if (!at_end() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                fail_at(start_line, start_col, "invalid number: leading zero is not allowed in strict JSON");
            }
        } else if (src_[pos_] >= '1' && src_[pos_] <= '9') {
            while (!at_end() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                advance_ascii();
            }
        } else {
            fail_at(start_line, start_col, "invalid number syntax");
        }

        bool is_float = false;
        if (!at_end() && src_[pos_] == '.') {
            is_float = true;
            advance_ascii();
            if (at_end() || src_[pos_] < '0' || src_[pos_] > '9') {
                fail_here("invalid fraction in JSON number");
            }
            while (!at_end() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                advance_ascii();
            }
        }
        if (!at_end() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            advance_ascii();
            if (!at_end() && (src_[pos_] == '+' || src_[pos_] == '-')) {
                advance_ascii();
            }
            if (at_end() || src_[pos_] < '0' || src_[pos_] > '9') {
                fail_here("invalid exponent in JSON number");
            }
            while (!at_end() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                advance_ascii();
            }
        }

        JsonValue out;
        out.line = start_line;
        out.column = start_col;
        const std::string_view token = src_.substr(start_pos, pos_ - start_pos);
        if (is_float) {
            out.kind = JsonKind::floating;
            out.str_val = std::string(token);
            return out;
        }
        if (negative) {
            std::uint64_t mag = 0;
            constexpr std::uint64_t max_neg_mag = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1ULL;
            for (std::size_t i = 1; i < token.size(); ++i) {
                const auto digit = static_cast<std::uint64_t>(token[i] - '0');
                if (mag > (max_neg_mag - digit) / 10ULL) {
                    fail_at(start_line, start_col, "signed 64-bit integer underflow");
                }
                mag = mag * 10ULL + digit;
            }
            out.kind = JsonKind::signed_int;
            if (mag == max_neg_mag) {
                out.int_val = std::numeric_limits<std::int64_t>::min();
            } else {
                out.int_val = -static_cast<std::int64_t>(mag);
            }
            return out;
        }
        std::uint64_t val = 0;
        for (char c : token) {
            const auto digit = static_cast<std::uint64_t>(c - '0');
            if (val > (std::numeric_limits<std::uint64_t>::max() - digit) / 10ULL) {
                fail_at(start_line, start_col, "unsigned 64-bit integer overflow");
            }
            val = val * 10ULL + digit;
        }
        out.kind = JsonKind::unsigned_int;
        out.uint_val = val;
        return out;
    }

    JsonValue parse_value(std::size_t depth) {
        if (depth > kMaxJsonDepth) {
            fail_here("JSON nesting depth exceeds maximum supported limit (64)");
        }
        skip_whitespace();
        if (at_end()) {
            fail_here("unexpected end of JSON input");
        }
        const std::size_t start_line = line_;
        const std::size_t start_col = col_;
        const char c = src_[pos_];

        if (c == '{') {
            advance_ascii();
            JsonValue obj;
            obj.kind = JsonKind::object;
            obj.line = start_line;
            obj.column = start_col;
            skip_whitespace();
            if (!at_end() && src_[pos_] == '}') {
                advance_ascii();
                return obj;
            }
            std::unordered_set<std::string> seen_keys;
            while (true) {
                skip_whitespace();
                if (at_end() || src_[pos_] != '"') {
                    fail_here("expected string property key in JSON object");
                }
                const std::size_t key_line = line_;
                const std::size_t key_col = col_;
                std::string key = parse_string_token();
                if (!seen_keys.insert(key).second) {
                    fail_at(key_line, key_col, "duplicate JSON object key '" + key + "'");
                }
                skip_whitespace();
                if (at_end() || src_[pos_] != ':') {
                    fail_here("expected ':' after JSON object key '" + key + "'");
                }
                advance_ascii();
                JsonValue val = parse_value(depth + 1u);
                JsonMember member;
                member.key = std::move(key);
                member.key_line = key_line;
                member.key_col = key_col;
                member.value_box.push_back(std::move(val));
                obj.object_val.push_back(std::move(member));
                skip_whitespace();
                if (at_end()) {
                    fail_at(start_line, start_col, "unterminated JSON object");
                }
                if (src_[pos_] == '}') {
                    advance_ascii();
                    return obj;
                }
                if (src_[pos_] != ',') {
                    fail_here("expected ',' or '}' in JSON object");
                }
                advance_ascii();
                skip_whitespace();
                if (!at_end() && src_[pos_] == '}') {
                    fail_here("trailing comma is not allowed in strict JSON object");
                }
            }
        }
        if (c == '[') {
            advance_ascii();
            JsonValue arr;
            arr.kind = JsonKind::array;
            arr.line = start_line;
            arr.column = start_col;
            skip_whitespace();
            if (!at_end() && src_[pos_] == ']') {
                advance_ascii();
                return arr;
            }
            while (true) {
                arr.array_val.push_back(parse_value(depth + 1u));
                skip_whitespace();
                if (at_end()) {
                    fail_at(start_line, start_col, "unterminated JSON array");
                }
                if (src_[pos_] == ']') {
                    advance_ascii();
                    return arr;
                }
                if (src_[pos_] != ',') {
                    fail_here("expected ',' or ']' in JSON array");
                }
                advance_ascii();
                skip_whitespace();
                if (!at_end() && src_[pos_] == ']') {
                    fail_here("trailing comma is not allowed in strict JSON array");
                }
            }
        }
        if (c == '"') {
            JsonValue str;
            str.kind = JsonKind::string;
            str.line = start_line;
            str.column = start_col;
            str.str_val = parse_string_token();
            return str;
        }
        if (c == 't') {
            expect_literal("true", start_line, start_col);
            JsonValue b;
            b.kind = JsonKind::boolean;
            b.line = start_line;
            b.column = start_col;
            b.bool_val = true;
            return b;
        }
        if (c == 'f') {
            expect_literal("false", start_line, start_col);
            JsonValue b;
            b.kind = JsonKind::boolean;
            b.line = start_line;
            b.column = start_col;
            b.bool_val = false;
            return b;
        }
        if (c == 'n') {
            expect_literal("null", start_line, start_col);
            JsonValue n;
            n.kind = JsonKind::null_value;
            n.line = start_line;
            n.column = start_col;
            return n;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return parse_number(start_line, start_col);
        }
        fail_here(std::string("unexpected token starting with '") + c + "'");
    }
};

// ============================================================================
// JSON Schema Helpers
// ============================================================================

const JsonMember* find_member(const JsonValue& obj, std::string_view key) noexcept {
    for (const auto& m : obj.object_val) {
        if (m.key == key) return &m;
    }
    return nullptr;
}

void reject_unknown_keys(const JsonValue& obj, std::initializer_list<std::string_view> allowed, std::string_view context) {
    for (const auto& m : obj.object_val) {
        bool ok = false;
        for (const auto k : allowed) {
            if (m.key == k) {
                ok = true;
                break;
            }
        }
        if (!ok) {
            throw ClassicTriggerJsonError(
                m.key_line,
                m.key_col,
                "unexpected property '" + m.key + "' in " + std::string(context));
        }
    }
}

const JsonValue& require_member(const JsonValue& obj, std::string_view key, std::string_view context) {
    const JsonMember* m = find_member(obj, key);
    if (!m) {
        throw ClassicTriggerJsonError(
            obj.line,
            obj.column,
            "missing required property '" + std::string(key) + "' in " + std::string(context));
    }
    return m->value();
}

const JsonValue& require_object(const JsonValue& v, std::string_view context) {
    if (v.kind != JsonKind::object) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "expected object for " + std::string(context) + ", got " + std::string(json_kind_name(v.kind)));
    }
    return v;
}

const JsonValue& require_array(const JsonValue& v, std::string_view context) {
    if (v.kind != JsonKind::array) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "expected array for " + std::string(context) + ", got " + std::string(json_kind_name(v.kind)));
    }
    return v;
}

bool require_bool(const JsonValue& v, std::string_view field_name) {
    if (v.kind != JsonKind::boolean) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "expected boolean for '" + std::string(field_name) + "', got " + std::string(json_kind_name(v.kind)));
    }
    return v.bool_val;
}

std::string require_string(const JsonValue& v, std::string_view field_name, bool require_non_empty) {
    if (v.kind != JsonKind::string) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "expected string for '" + std::string(field_name) + "', got " + std::string(json_kind_name(v.kind)));
    }
    if (!is_valid_utf8(v.str_val)) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "invalid UTF-8 sequence in '" + std::string(field_name) + "'");
    }
    if (require_non_empty && v.str_val.empty()) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "property '" + std::string(field_name) + "' must be non-empty");
    }
    return v.str_val;
}

template <typename UInt>
UInt require_uint(const JsonValue& v, std::string_view field_name) {
    if (v.kind != JsonKind::unsigned_int) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "expected non-negative integer for '" + std::string(field_name) + "', got " + std::string(json_kind_name(v.kind)));
    }
    if (v.uint_val > static_cast<std::uint64_t>(std::numeric_limits<UInt>::max())) {
        throw ClassicTriggerJsonError(
            v.line,
            v.column,
            "integer out of range for '" + std::string(field_name) + "'");
    }
    return static_cast<UInt>(v.uint_val);
}

std::int32_t require_int32(const JsonValue& v, std::string_view field_name) {
    if (v.kind == JsonKind::unsigned_int) {
        if (v.uint_val > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
            throw ClassicTriggerJsonError(v.line, v.column, "signed 32-bit integer overflow for '" + std::string(field_name) + "'");
        }
        return static_cast<std::int32_t>(v.uint_val);
    }
    if (v.kind == JsonKind::signed_int) {
        if (v.int_val < std::numeric_limits<std::int32_t>::min() ||
            v.int_val > std::numeric_limits<std::int32_t>::max()) {
            throw ClassicTriggerJsonError(v.line, v.column, "signed 32-bit integer out of range for '" + std::string(field_name) + "'");
        }
        return static_cast<std::int32_t>(v.int_val);
    }
    throw ClassicTriggerJsonError(
        v.line,
        v.column,
        "expected signed 32-bit integer for '" + std::string(field_name) + "', got " + std::string(json_kind_name(v.kind)));
}

ClassicLocalizedText parse_localized_text(const JsonValue& obj, std::string_view context) {
    ClassicLocalizedText text;
    text.en = require_string(require_member(obj, "en", context), "en", true);
    text.ar = require_string(require_member(obj, "ar", context), "ar", true);
    text.ja = require_string(require_member(obj, "ja", context), "ja", true);
    return text;
}

ClassicTriggerCondition parse_condition_node(const JsonValue& node, std::size_t depth) {
    if (depth > kMaxConditionDepth) {
        throw ClassicTriggerJsonError(node.line, node.column, "condition nesting depth exceeds maximum supported limit (32)");
    }
    require_object(node, "condition");
    const JsonValue& kind_val = require_member(node, "kind", "condition");
    const std::string kind_str = require_string(kind_val, "kind", true);
    const auto kind_opt = parse_condition_kind(kind_str);
    if (!kind_opt) {
        throw ClassicTriggerJsonError(kind_val.line, kind_val.column, "invalid condition kind '" + kind_str + "'");
    }
    bool negate = false;
    if (const auto* neg_member = find_member(node, "negate")) {
        negate = require_bool(neg_member->value(), "negate");
    }

    switch (*kind_opt) {
    case ClassicConditionKind::all_of:
    case ClassicConditionKind::any_of: {
        reject_unknown_keys(node, {"kind", "negate", "children"}, "composite condition");
        const JsonValue& arr = require_array(require_member(node, "children", "composite condition"), "children");
        if (arr.array_val.empty()) {
            throw ClassicTriggerJsonError(arr.line, arr.column, "composite condition 'children' must be non-empty");
        }
        std::vector<ClassicTriggerCondition> children;
        children.reserve(arr.array_val.size());
        for (const auto& child : arr.array_val) {
            children.push_back(parse_condition_node(child, depth + 1u));
        }
        return *kind_opt == ClassicConditionKind::all_of
            ? ClassicTriggerCondition::make_all_of(std::move(children), negate)
            : ClassicTriggerCondition::make_any_of(std::move(children), negate);
    }
    case ClassicConditionKind::match_event: {
        reject_unknown_keys(node, {"kind", "negate", "event"}, "match_event condition");
        const JsonValue& ev_val = require_member(node, "event", "match_event condition");
        const std::string ev_str = require_string(ev_val, "event", true);
        const auto ev_opt = parse_match_event_kind(ev_str);
        if (!ev_opt) {
            throw ClassicTriggerJsonError(ev_val.line, ev_val.column, "invalid match_event '" + ev_str + "'");
        }
        return ClassicTriggerCondition::make_match_event(*ev_opt, negate);
    }
    case ClassicConditionKind::period_equals: {
        reject_unknown_keys(node, {"kind", "negate", "period"}, "period_equals condition");
        const JsonValue& p_val = require_member(node, "period", "period_equals condition");
        const auto period = require_uint<std::uint8_t>(p_val, "period");
        if (period < 1u || period > 5u) {
            throw ClassicTriggerJsonError(p_val.line, p_val.column, "period must be in range 1..5 (5 = PK)");
        }
        return ClassicTriggerCondition::make_period_equals(period, negate);
    }
    case ClassicConditionKind::clock_range: {
        reject_unknown_keys(node, {"kind", "negate", "min_ticks", "max_ticks"}, "clock_range condition");
        const auto min_ticks = require_uint<std::uint32_t>(require_member(node, "min_ticks", "clock_range condition"), "min_ticks");
        const JsonValue& max_val = require_member(node, "max_ticks", "clock_range condition");
        const auto max_ticks = require_uint<std::uint32_t>(max_val, "max_ticks");
        if (min_ticks > max_ticks) {
            throw ClassicTriggerJsonError(max_val.line, max_val.column, "clock_range requires min_ticks <= max_ticks");
        }
        return ClassicTriggerCondition::make_clock_range(min_ticks, max_ticks, negate);
    }
    case ClassicConditionKind::score_state: {
        reject_unknown_keys(node, {"kind", "negate", "home_min", "away_min", "diff_op", "diff_target"}, "score_state condition");
        ClassicScoreStateCondition score;
        if (const auto* m = find_member(node, "home_min")) {
            score.home_min = require_uint<std::uint16_t>(m->value(), "home_min");
        }
        if (const auto* m = find_member(node, "away_min")) {
            score.away_min = require_uint<std::uint16_t>(m->value(), "away_min");
        }
        const auto* op_member = find_member(node, "diff_op");
        const auto* target_member = find_member(node, "diff_target");
        if ((op_member != nullptr) != (target_member != nullptr)) {
            throw ClassicTriggerJsonError(
                node.line,
                node.column,
                "score_state requires 'diff_op' and 'diff_target' together");
        }
        if (op_member != nullptr) {
            const std::string op_str = require_string(op_member->value(), "diff_op", true);
            const auto op_opt = parse_comparison_op(op_str);
            if (!op_opt) {
                throw ClassicTriggerJsonError(op_member->value().line, op_member->value().column, "invalid diff_op '" + op_str + "'");
            }
            score.diff_op = *op_opt;
            score.diff_target = require_int32(target_member->value(), "diff_target");
        }
        if (!score.home_min && !score.away_min && !score.diff_op) {
            throw ClassicTriggerJsonError(
                node.line,
                node.column,
                "score_state must specify at least one of 'home_min', 'away_min', or 'diff_op'/'diff_target'");
        }
        return ClassicTriggerCondition::make_score_state(score, negate);
    }
    case ClassicConditionKind::ball_in_zone: {
        reject_unknown_keys(node, {"kind", "negate", "x_min", "x_max", "y_min", "y_max"}, "ball_in_zone condition");
        ClassicBallZoneCondition zone;
        zone.x_min = require_int32(require_member(node, "x_min", "ball_in_zone condition"), "x_min");
        const JsonValue& x_max_val = require_member(node, "x_max", "ball_in_zone condition");
        zone.x_max = require_int32(x_max_val, "x_max");
        zone.y_min = require_int32(require_member(node, "y_min", "ball_in_zone condition"), "y_min");
        const JsonValue& y_max_val = require_member(node, "y_max", "ball_in_zone condition");
        zone.y_max = require_int32(y_max_val, "y_max");
        if (zone.x_min > zone.x_max) {
            throw ClassicTriggerJsonError(x_max_val.line, x_max_val.column, "ball_in_zone requires x_min <= x_max");
        }
        if (zone.y_min > zone.y_max) {
            throw ClassicTriggerJsonError(y_max_val.line, y_max_val.column, "ball_in_zone requires y_min <= y_max");
        }
        return ClassicTriggerCondition::make_ball_in_zone(zone, negate);
    }
    case ClassicConditionKind::actor_check: {
        reject_unknown_keys(
            node,
            {"kind", "negate", "carrier_id", "attacker_id", "defender_id", "keeper_id", "scorer_id", "possession_side"},
            "actor_check condition");
        ClassicActorCheckCondition actors;
        if (const auto* m = find_member(node, "carrier_id")) actors.carrier_id = require_uint<std::uint16_t>(m->value(), "carrier_id");
        if (const auto* m = find_member(node, "attacker_id")) actors.attacker_id = require_uint<std::uint16_t>(m->value(), "attacker_id");
        if (const auto* m = find_member(node, "defender_id")) actors.defender_id = require_uint<std::uint16_t>(m->value(), "defender_id");
        if (const auto* m = find_member(node, "keeper_id")) actors.keeper_id = require_uint<std::uint16_t>(m->value(), "keeper_id");
        if (const auto* m = find_member(node, "scorer_id")) actors.scorer_id = require_uint<std::uint16_t>(m->value(), "scorer_id");
        if (const auto* m = find_member(node, "possession_side")) {
            const std::string side_str = require_string(m->value(), "possession_side", true);
            const auto side_opt = parse_possession_filter(side_str);
            if (!side_opt) {
                throw ClassicTriggerJsonError(m->value().line, m->value().column, "invalid possession_side '" + side_str + "'");
            }
            actors.possession_side = *side_opt;
        }
        if (!actors.carrier_id && !actors.attacker_id && !actors.defender_id &&
            !actors.keeper_id && !actors.scorer_id &&
            actors.possession_side == ClassicPossessionFilter::any) {
            throw ClassicTriggerJsonError(
                node.line,
                node.column,
                "actor_check must constrain at least one actor ID or non-'any' possession_side");
        }
        return ClassicTriggerCondition::make_actor_check(actors, negate);
    }
    case ClassicConditionKind::stat_threshold: {
        reject_unknown_keys(node, {"kind", "negate", "stat", "side", "actor_id", "op", "value"}, "stat_threshold condition");
        ClassicStatThresholdCondition threshold;
        const JsonValue& stat_val = require_member(node, "stat", "stat_threshold condition");
        const std::string stat_str = require_string(stat_val, "stat", true);
        const auto stat_opt = parse_stat_threshold_kind(stat_str);
        if (!stat_opt) {
            throw ClassicTriggerJsonError(stat_val.line, stat_val.column, "invalid stat_threshold stat '" + stat_str + "'");
        }
        threshold.stat = *stat_opt;
        const auto* side_member = find_member(node, "side");
        const auto* actor_member = find_member(node, "actor_id");
        if (is_team_stat(threshold.stat)) {
            if (!side_member) {
                throw ClassicTriggerJsonError(node.line, node.column, "team stat_threshold requires 'side' ('home' or 'away')");
            }
            if (actor_member) {
                throw ClassicTriggerJsonError(actor_member->key_line, actor_member->key_col, "team stat_threshold must not specify 'actor_id'");
            }
            const std::string side_str = require_string(side_member->value(), "side", true);
            const auto side_opt = parse_team_side(side_str);
            if (!side_opt) {
                throw ClassicTriggerJsonError(side_member->value().line, side_member->value().column, "invalid team side '" + side_str + "'");
            }
            threshold.side = *side_opt;
        } else {
            if (!actor_member) {
                throw ClassicTriggerJsonError(node.line, node.column, "actor stat_threshold requires 'actor_id'");
            }
            if (side_member) {
                throw ClassicTriggerJsonError(side_member->key_line, side_member->key_col, "actor stat_threshold must not specify 'side'");
            }
            threshold.actor_id = require_uint<std::uint16_t>(actor_member->value(), "actor_id");
        }
        const JsonValue& op_val = require_member(node, "op", "stat_threshold condition");
        const std::string op_str = require_string(op_val, "op", true);
        const auto op_opt = parse_comparison_op(op_str);
        if (!op_opt) {
            throw ClassicTriggerJsonError(op_val.line, op_val.column, "invalid comparison op '" + op_str + "'");
        }
        threshold.op = *op_opt;
        threshold.value = require_int32(require_member(node, "value", "stat_threshold condition"), "value");
        return ClassicTriggerCondition::make_stat_threshold(threshold, negate);
    }
    }
    throw ClassicTriggerJsonError(node.line, node.column, "unsupported condition kind");
}

ClassicTriggerAction parse_action_node(const JsonValue& node) {
    require_object(node, "action");
    const JsonValue& kind_val = require_member(node, "kind", "action");
    const std::string kind_str = require_string(kind_val, "kind", true);
    const auto kind_opt = parse_action_kind(kind_str);
    if (!kind_opt) {
        throw ClassicTriggerJsonError(kind_val.line, kind_val.column, "invalid action kind '" + kind_str + "'");
    }

    switch (*kind_opt) {
    case ClassicTriggerActionKind::play_cutscene: {
        reject_unknown_keys(node, {"kind", "scene_id", "pause_clock"}, "play_cutscene action");
        std::string scene_id = require_string(require_member(node, "scene_id", "play_cutscene action"), "scene_id", true);
        const bool pause_clock = require_bool(require_member(node, "pause_clock", "play_cutscene action"), "pause_clock");
        return ClassicTriggerAction::play_cutscene(std::move(scene_id), pause_clock);
    }
    case ClassicTriggerActionKind::show_banner_dialogue: {
        reject_unknown_keys(node, {"kind", "speaker_id", "duration_frames", "en", "ar", "ja"}, "show_banner_dialogue action");
        const auto speaker_id = require_uint<std::uint16_t>(require_member(node, "speaker_id", "show_banner_dialogue action"), "speaker_id");
        const JsonValue& dur_val = require_member(node, "duration_frames", "show_banner_dialogue action");
        const auto duration_frames = require_uint<std::uint32_t>(dur_val, "duration_frames");
        if (duration_frames == 0u) {
            throw ClassicTriggerJsonError(dur_val.line, dur_val.column, "duration_frames must be > 0");
        }
        ClassicLocalizedText text = parse_localized_text(node, "show_banner_dialogue action");
        return ClassicTriggerAction::show_banner_dialogue(speaker_id, duration_frames, std::move(text));
    }
    case ClassicTriggerActionKind::modify_actor_stat: {
        reject_unknown_keys(node, {"kind", "actor_id", "stat_kind", "delta", "clamp_min", "clamp_max"}, "modify_actor_stat action");
        const auto actor_id = require_uint<std::uint16_t>(require_member(node, "actor_id", "modify_actor_stat action"), "actor_id");
        const JsonValue& stat_val = require_member(node, "stat_kind", "modify_actor_stat action");
        const std::string stat_str = require_string(stat_val, "stat_kind", true);
        const auto stat_opt = parse_actor_stat_kind(stat_str);
        if (!stat_opt) {
            throw ClassicTriggerJsonError(stat_val.line, stat_val.column, "invalid stat_kind '" + stat_str + "'");
        }
        const auto delta = require_int32(require_member(node, "delta", "modify_actor_stat action"), "delta");
        const auto clamp_min = require_int32(require_member(node, "clamp_min", "modify_actor_stat action"), "clamp_min");
        const JsonValue& max_val = require_member(node, "clamp_max", "modify_actor_stat action");
        const auto clamp_max = require_int32(max_val, "clamp_max");
        if (clamp_min > clamp_max) {
            throw ClassicTriggerJsonError(max_val.line, max_val.column, "modify_actor_stat requires clamp_min <= clamp_max");
        }
        return ClassicTriggerAction::modify_actor_stat(actor_id, *stat_opt, delta, clamp_min, clamp_max);
    }
    case ClassicTriggerActionKind::unlock_or_lock_special_move: {
        reject_unknown_keys(node, {"kind", "actor_id", "move_id", "unlocked"}, "unlock_or_lock_special_move action");
        const auto actor_id = require_uint<std::uint16_t>(require_member(node, "actor_id", "unlock_or_lock_special_move action"), "actor_id");
        std::string move_id = require_string(require_member(node, "move_id", "unlock_or_lock_special_move action"), "move_id", true);
        const bool unlocked = require_bool(require_member(node, "unlocked", "unlock_or_lock_special_move action"), "unlocked");
        return ClassicTriggerAction::unlock_or_lock_special_move(actor_id, std::move(move_id), unlocked);
    }
    case ClassicTriggerActionKind::switch_audio_track: {
        reject_unknown_keys(node, {"kind", "track_id"}, "switch_audio_track action");
        return ClassicTriggerAction::switch_audio_track(
            require_string(require_member(node, "track_id", "switch_audio_track action"), "track_id", true));
    }
    case ClassicTriggerActionKind::switch_shader_preset: {
        reject_unknown_keys(node, {"kind", "preset_id"}, "switch_shader_preset action");
        return ClassicTriggerAction::switch_shader_preset(
            require_string(require_member(node, "preset_id", "switch_shader_preset action"), "preset_id", true));
    }
    case ClassicTriggerActionKind::complete_objective: {
        reject_unknown_keys(node, {"kind", "objective_id", "reward_xp", "en", "ar", "ja"}, "complete_objective action");
        std::string objective_id = require_string(require_member(node, "objective_id", "complete_objective action"), "objective_id", true);
        const auto reward_xp = require_uint<std::uint32_t>(require_member(node, "reward_xp", "complete_objective action"), "reward_xp");
        ClassicLocalizedText text = parse_localized_text(node, "complete_objective action");
        return ClassicTriggerAction::complete_objective(std::move(objective_id), reward_xp, std::move(text));
    }
    case ClassicTriggerActionKind::force_match_result: {
        reject_unknown_keys(node, {"kind", "result"}, "force_match_result action");
        const JsonValue& res_val = require_member(node, "result", "force_match_result action");
        const std::string res_str = require_string(res_val, "result", true);
        const auto res_opt = parse_forced_match_result(res_str);
        if (!res_opt) {
            throw ClassicTriggerJsonError(res_val.line, res_val.column, "invalid forced match result '" + res_str + "'");
        }
        return ClassicTriggerAction::force_match_result(*res_opt);
    }
    }
    throw ClassicTriggerJsonError(node.line, node.column, "unsupported action kind");
}

// ============================================================================
// Validation Helpers (shared by C++ constructors, JSON serializer, evaluator)
// ============================================================================

void validate_localized_text(const ClassicLocalizedText& text, std::string_view context) {
    if (!is_valid_utf8(text.en) || !is_valid_utf8(text.ar) || !is_valid_utf8(text.ja)) {
        throw std::invalid_argument(std::string(context) + " contains invalid UTF-8");
    }
    if (text.en.empty() || text.ar.empty() || text.ja.empty()) {
        throw std::invalid_argument(std::string(context) + " requires non-empty en/ar/ja text");
    }
}

void validate_condition_impl(const ClassicTriggerCondition& cond, std::size_t depth) {
    if (depth > kMaxConditionDepth) {
        throw std::invalid_argument("Condition nesting depth exceeds maximum supported limit (32)");
    }
    switch (cond.kind) {
    case ClassicConditionKind::all_of:
    case ClassicConditionKind::any_of:
        if (!std::holds_alternative<std::monostate>(cond.payload)) {
            throw std::invalid_argument("Composite condition must have empty leaf payload");
        }
        if (cond.children.empty()) {
            throw std::invalid_argument("Composite condition children must be non-empty");
        }
        for (const auto& child : cond.children) {
            validate_condition_impl(child, depth + 1u);
        }
        return;
    case ClassicConditionKind::match_event: {
        if (!cond.children.empty() || !std::holds_alternative<ClassicMatchEventCondition>(cond.payload)) {
            throw std::invalid_argument("match_event condition payload mismatch");
        }
        const auto& p = std::get<ClassicMatchEventCondition>(cond.payload);
        if (p.event == ClassicMatchEventKind::none ||
            static_cast<std::uint8_t>(p.event) > static_cast<std::uint8_t>(ClassicMatchEventKind::interception)) {
            throw std::invalid_argument("match_event condition requires a valid non-none ClassicMatchEventKind");
        }
        return;
    }
    case ClassicConditionKind::period_equals: {
        if (!cond.children.empty() || !std::holds_alternative<ClassicPeriodCondition>(cond.payload)) {
            throw std::invalid_argument("period_equals condition payload mismatch");
        }
        const auto& p = std::get<ClassicPeriodCondition>(cond.payload);
        if (p.period < 1u || p.period > 5u) {
            throw std::invalid_argument("period_equals period must be in 1..5");
        }
        return;
    }
    case ClassicConditionKind::clock_range: {
        if (!cond.children.empty() || !std::holds_alternative<ClassicClockRangeCondition>(cond.payload)) {
            throw std::invalid_argument("clock_range condition payload mismatch");
        }
        const auto& p = std::get<ClassicClockRangeCondition>(cond.payload);
        if (p.min_ticks > p.max_ticks) {
            throw std::invalid_argument("clock_range requires min_ticks <= max_ticks");
        }
        return;
    }
    case ClassicConditionKind::score_state: {
        if (!cond.children.empty() || !std::holds_alternative<ClassicScoreStateCondition>(cond.payload)) {
            throw std::invalid_argument("score_state condition payload mismatch");
        }
        const auto& p = std::get<ClassicScoreStateCondition>(cond.payload);
        if (!p.home_min && !p.away_min && !p.diff_op) {
            throw std::invalid_argument("score_state must constrain home_min, away_min, or diff_op");
        }
        if (p.diff_op && static_cast<std::uint8_t>(*p.diff_op) > static_cast<std::uint8_t>(ClassicComparisonOp::ge)) {
            throw std::invalid_argument("Invalid score_state diff_op");
        }
        return;
    }
    case ClassicConditionKind::ball_in_zone: {
        if (!cond.children.empty() || !std::holds_alternative<ClassicBallZoneCondition>(cond.payload)) {
            throw std::invalid_argument("ball_in_zone condition payload mismatch");
        }
        const auto& p = std::get<ClassicBallZoneCondition>(cond.payload);
        if (p.x_min > p.x_max || p.y_min > p.y_max) {
            throw std::invalid_argument("ball_in_zone requires x_min <= x_max and y_min <= y_max");
        }
        return;
    }
    case ClassicConditionKind::actor_check: {
        if (!cond.children.empty() || !std::holds_alternative<ClassicActorCheckCondition>(cond.payload)) {
            throw std::invalid_argument("actor_check condition payload mismatch");
        }
        const auto& p = std::get<ClassicActorCheckCondition>(cond.payload);
        if (static_cast<std::uint8_t>(p.possession_side) > static_cast<std::uint8_t>(ClassicPossessionFilter::away)) {
            throw std::invalid_argument("Invalid actor_check possession_side");
        }
        if (!p.carrier_id && !p.attacker_id && !p.defender_id && !p.keeper_id && !p.scorer_id &&
            p.possession_side == ClassicPossessionFilter::any) {
            throw std::invalid_argument("actor_check must constrain at least one actor ID or possession_side");
        }
        return;
    }
    case ClassicConditionKind::stat_threshold: {
        if (!cond.children.empty() || !std::holds_alternative<ClassicStatThresholdCondition>(cond.payload)) {
            throw std::invalid_argument("stat_threshold condition payload mismatch");
        }
        const auto& p = std::get<ClassicStatThresholdCondition>(cond.payload);
        if (static_cast<std::uint8_t>(p.stat) > static_cast<std::uint8_t>(ClassicStatThresholdKind::actor_speed_bonus)) {
            throw std::invalid_argument("Invalid stat_threshold stat");
        }
        if (static_cast<std::uint8_t>(p.op) > static_cast<std::uint8_t>(ClassicComparisonOp::ge)) {
            throw std::invalid_argument("Invalid stat_threshold op");
        }
        if (is_team_stat(p.stat)) {
            if (!p.side || p.actor_id || static_cast<std::uint8_t>(*p.side) > static_cast<std::uint8_t>(ClassicTriggerTeamSide::away)) {
                throw std::invalid_argument("Team stat_threshold requires valid side and no actor_id");
            }
        } else {
            if (!p.actor_id || p.side) {
                throw std::invalid_argument("Actor stat_threshold requires actor_id and no side");
            }
        }
        return;
    }
    }
    throw std::invalid_argument("Invalid ClassicConditionKind");
}

void validate_action_impl(const ClassicTriggerAction& action) {
    switch (action.kind) {
    case ClassicTriggerActionKind::play_cutscene: {
        if (!std::holds_alternative<ClassicPlayCutsceneAction>(action.payload)) {
            throw std::invalid_argument("play_cutscene action payload mismatch");
        }
        const auto& p = std::get<ClassicPlayCutsceneAction>(action.payload);
        if (p.scene_id.empty() || !is_valid_utf8(p.scene_id)) {
            throw std::invalid_argument("play_cutscene requires non-empty valid UTF-8 scene_id");
        }
        return;
    }
    case ClassicTriggerActionKind::show_banner_dialogue: {
        if (!std::holds_alternative<ClassicShowBannerDialogueAction>(action.payload)) {
            throw std::invalid_argument("show_banner_dialogue action payload mismatch");
        }
        const auto& p = std::get<ClassicShowBannerDialogueAction>(action.payload);
        if (p.duration_frames == 0u) {
            throw std::invalid_argument("show_banner_dialogue duration_frames must be > 0");
        }
        validate_localized_text(p.text, "show_banner_dialogue");
        return;
    }
    case ClassicTriggerActionKind::modify_actor_stat: {
        if (!std::holds_alternative<ClassicModifyActorStatAction>(action.payload)) {
            throw std::invalid_argument("modify_actor_stat action payload mismatch");
        }
        const auto& p = std::get<ClassicModifyActorStatAction>(action.payload);
        if (static_cast<std::uint8_t>(p.stat_kind) > static_cast<std::uint8_t>(ClassicActorStatKind::speed_bonus)) {
            throw std::invalid_argument("Invalid modify_actor_stat stat_kind");
        }
        if (p.clamp_min > p.clamp_max) {
            throw std::invalid_argument("modify_actor_stat requires clamp_min <= clamp_max");
        }
        return;
    }
    case ClassicTriggerActionKind::unlock_or_lock_special_move: {
        if (!std::holds_alternative<ClassicUnlockSpecialMoveAction>(action.payload)) {
            throw std::invalid_argument("unlock_or_lock_special_move action payload mismatch");
        }
        const auto& p = std::get<ClassicUnlockSpecialMoveAction>(action.payload);
        if (p.move_id.empty() || !is_valid_utf8(p.move_id)) {
            throw std::invalid_argument("unlock_or_lock_special_move requires non-empty valid UTF-8 move_id");
        }
        return;
    }
    case ClassicTriggerActionKind::switch_audio_track: {
        if (!std::holds_alternative<ClassicSwitchAudioTrackAction>(action.payload)) {
            throw std::invalid_argument("switch_audio_track action payload mismatch");
        }
        const auto& p = std::get<ClassicSwitchAudioTrackAction>(action.payload);
        if (p.track_id.empty() || !is_valid_utf8(p.track_id)) {
            throw std::invalid_argument("switch_audio_track requires non-empty valid UTF-8 track_id");
        }
        return;
    }
    case ClassicTriggerActionKind::switch_shader_preset: {
        if (!std::holds_alternative<ClassicSwitchShaderPresetAction>(action.payload)) {
            throw std::invalid_argument("switch_shader_preset action payload mismatch");
        }
        const auto& p = std::get<ClassicSwitchShaderPresetAction>(action.payload);
        if (p.preset_id.empty() || !is_valid_utf8(p.preset_id)) {
            throw std::invalid_argument("switch_shader_preset requires non-empty valid UTF-8 preset_id");
        }
        return;
    }
    case ClassicTriggerActionKind::complete_objective: {
        if (!std::holds_alternative<ClassicCompleteObjectiveAction>(action.payload)) {
            throw std::invalid_argument("complete_objective action payload mismatch");
        }
        const auto& p = std::get<ClassicCompleteObjectiveAction>(action.payload);
        if (p.objective_id.empty() || !is_valid_utf8(p.objective_id)) {
            throw std::invalid_argument("complete_objective requires non-empty valid UTF-8 objective_id");
        }
        validate_localized_text(p.completion_text, "complete_objective");
        return;
    }
    case ClassicTriggerActionKind::force_match_result: {
        if (!std::holds_alternative<ClassicForceMatchResultAction>(action.payload)) {
            throw std::invalid_argument("force_match_result action payload mismatch");
        }
        const auto& p = std::get<ClassicForceMatchResultAction>(action.payload);
        if (static_cast<std::uint8_t>(p.result) > static_cast<std::uint8_t>(ClassicForcedMatchResult::draw)) {
            throw std::invalid_argument("Invalid force_match_result value");
        }
        return;
    }
    }
    throw std::invalid_argument("Invalid ClassicTriggerActionKind");
}

void validate_graph_impl(const ClassicEventTriggerGraph& graph) {
    if (graph.schema_version != ClassicEventTriggerGraph::current_schema_version) {
        throw std::invalid_argument("Unsupported trigger graph schema_version");
    }
    if (!is_valid_utf8(graph.graph_id)) {
        throw std::invalid_argument("Invalid UTF-8 in graph_id");
    }
    if (graph.rules.size() > kMaxRules) {
        throw std::invalid_argument("Trigger graph exceeds maximum supported rule count");
    }
    std::unordered_set<std::string> seen_rule_ids;
    seen_rule_ids.reserve(graph.rules.size());
    for (const auto& rule : graph.rules) {
        if (rule.rule_id.empty() || !is_valid_utf8(rule.rule_id)) {
            throw std::invalid_argument("Trigger rule requires a non-empty valid UTF-8 rule_id");
        }
        if (!seen_rule_ids.insert(rule.rule_id).second) {
            throw std::invalid_argument("Duplicate rule_id '" + rule.rule_id + "'");
        }
        if (static_cast<std::uint8_t>(rule.fire_policy) > static_cast<std::uint8_t>(ClassicFirePolicy::every_match)) {
            throw std::invalid_argument("Invalid rule fire_policy");
        }
        if (rule.fire_policy == ClassicFirePolicy::cooldown_ticks) {
            if (rule.cooldown_ticks == 0u) {
                throw std::invalid_argument("Rule with fire_policy 'cooldown_ticks' requires cooldown_ticks > 0");
            }
        } else if (rule.cooldown_ticks != 0u) {
            throw std::invalid_argument("Only rules with fire_policy 'cooldown_ticks' may specify nonzero cooldown_ticks");
        }
        validate_condition_impl(rule.when, 0u);
        if (rule.then.empty()) {
            throw std::invalid_argument("Trigger rule '" + rule.rule_id + "' must have at least one action");
        }
        for (const auto& action : rule.then) {
            validate_action_impl(action);
        }
    }
}

void validate_observation_impl(const ClassicMatchObservation& obs) {
    if (static_cast<std::uint8_t>(obs.event) > static_cast<std::uint8_t>(ClassicMatchEventKind::interception)) {
        throw std::invalid_argument("Invalid ClassicMatchEventKind in observation");
    }
    if (obs.period < 1u || obs.period > 5u) {
        throw std::invalid_argument("Observation period must be in 1..5 (5 = PK)");
    }
    if (static_cast<std::uint8_t>(obs.possession_side) > static_cast<std::uint8_t>(ClassicPossessionSide::away)) {
        throw std::invalid_argument("Invalid possession_side in observation");
    }
}

std::size_t bitset_word_count(std::size_t bit_count) noexcept {
    return (bit_count + 63u) / 64u;
}

std::uint64_t trailing_bit_mask(std::size_t bit_count) noexcept {
    const std::size_t rem = bit_count % 64u;
    if (rem == 0u) return 0ULL;
    return ~((1ULL << rem) - 1ULL);
}

void validate_bitset_vector(const std::vector<std::uint64_t>& bits, std::size_t count, std::string_view name) {
    const std::size_t expected = bitset_word_count(count);
    if (bits.size() != expected) {
        throw std::invalid_argument(std::string(name) + " bitset word count does not match ID count");
    }
    if (expected > 0u) {
        const std::uint64_t mask = trailing_bit_mask(count);
        if ((bits.back() & mask) != 0ULL) {
            throw std::invalid_argument(std::string(name) + " bitset has non-zero unused padding bits");
        }
    }
}

void validate_runtime_impl(const ClassicTriggerRuntimeState& state) {
    if (state.rule_ids.size() > kMaxRules) {
        throw std::invalid_argument("Runtime rule_ids exceeds maximum supported count");
    }
    if (state.objective_ids.size() > kMaxObjectives) {
        throw std::invalid_argument("Runtime objective_ids exceeds maximum supported count");
    }
    {
        std::unordered_set<std::string_view> seen;
        seen.reserve(state.rule_ids.size());
        for (const auto& id : state.rule_ids) {
            if (id.empty() || !is_valid_utf8(id)) {
                throw std::invalid_argument("Runtime rule_id must be non-empty valid UTF-8");
            }
            if (!seen.insert(id).second) {
                throw std::invalid_argument("Duplicate rule_id in ClassicTriggerRuntimeState");
            }
        }
    }
    {
        std::unordered_set<std::string_view> seen;
        seen.reserve(state.objective_ids.size());
        for (const auto& id : state.objective_ids) {
            if (id.empty() || !is_valid_utf8(id)) {
                throw std::invalid_argument("Runtime objective_id must be non-empty valid UTF-8");
            }
            if (!seen.insert(id).second) {
                throw std::invalid_argument("Duplicate objective_id in ClassicTriggerRuntimeState");
            }
        }
    }

    validate_bitset_vector(state.fired_rule_bits, state.rule_ids.size(), "fired_rule_bits");
    for (std::size_t p = 0; p < state.period_fired_bits.size(); ++p) {
        validate_bitset_vector(state.period_fired_bits[p], state.rule_ids.size(), "period_fired_bits");
    }
    validate_bitset_vector(state.awarded_objective_bits, state.objective_ids.size(), "awarded_objective_bits");

    for (std::size_t i = 0; i < state.cooldowns.size(); ++i) {
        const auto& cd = state.cooldowns[i];
        if (cd.rule_index >= state.rule_ids.size()) {
            throw std::invalid_argument("Cooldown rule_index out of bounds");
        }
        if (cd.remaining_ticks == 0u) {
            throw std::invalid_argument("Stored cooldown remaining_ticks must be > 0");
        }
        if (i > 0u && cd.rule_index <= state.cooldowns[i - 1u].rule_index) {
            throw std::invalid_argument("Runtime cooldowns must be strictly sorted by rule_index");
        }
    }

    for (std::size_t i = 0; i < state.stat_modifiers.size(); ++i) {
        if (i > 0u && state.stat_modifiers[i].actor_id <= state.stat_modifiers[i - 1u].actor_id) {
            throw std::invalid_argument("Runtime stat_modifiers must be strictly sorted by actor_id");
        }
    }

    for (std::size_t i = 0; i < state.special_move_overrides.size(); ++i) {
        const auto& ov = state.special_move_overrides[i];
        if (ov.move_id.empty() || !is_valid_utf8(ov.move_id)) {
            throw std::invalid_argument("Special move override move_id must be non-empty valid UTF-8");
        }
        if (i > 0u) {
            const auto& prev = state.special_move_overrides[i - 1u];
            if (ov.actor_id < prev.actor_id ||
                (ov.actor_id == prev.actor_id && ov.move_id <= prev.move_id)) {
                throw std::invalid_argument("Runtime special_move_overrides must be strictly sorted by (actor_id, move_id)");
            }
        }
    }

    if (state.active_audio_track && (state.active_audio_track->empty() || !is_valid_utf8(*state.active_audio_track))) {
        throw std::invalid_argument("active_audio_track must be non-empty valid UTF-8");
    }
    if (state.active_shader_preset && (state.active_shader_preset->empty() || !is_valid_utf8(*state.active_shader_preset))) {
        throw std::invalid_argument("active_shader_preset must be non-empty valid UTF-8");
    }
    if (static_cast<std::uint8_t>(state.forced_match_result) > static_cast<std::uint8_t>(ClassicForcedMatchResult::draw)) {
        throw std::invalid_argument("Invalid forced_match_result in ClassicTriggerRuntimeState");
    }
}

// ============================================================================
// JSON Writer Helpers
// ============================================================================

class JsonWriter {
public:
    explicit JsonWriter(int indent) : indent_(indent) {}

    void write_string(std::string_view s) {
        out_.push_back('"');
        for (const unsigned char c : s) {
            switch (c) {
            case '"': out_ += "\\\""; break;
            case '\\': out_ += "\\\\"; break;
            case '\b': out_ += "\\b"; break;
            case '\f': out_ += "\\f"; break;
            case '\n': out_ += "\\n"; break;
            case '\r': out_ += "\\r"; break;
            case '\t': out_ += "\\t"; break;
            default:
                if (c < 0x20u) {
                    static constexpr char hex[] = "0123456789abcdef";
                    out_ += "\\u00";
                    out_.push_back(hex[(c >> 4u) & 0x0Fu]);
                    out_.push_back(hex[c & 0x0Fu]);
                } else {
                    out_.push_back(static_cast<char>(c));
                }
                break;
            }
        }
        out_.push_back('"');
    }

    void begin_object() {
        out_.push_back('{');
        ++depth_;
        first_in_container_.push_back(true);
    }

    void end_object() {
        const bool was_empty = first_in_container_.back();
        first_in_container_.pop_back();
        --depth_;
        if (!was_empty && indent_ > 0) {
            out_.push_back('\n');
            append_indent(depth_);
        }
        out_.push_back('}');
    }

    void begin_array() {
        out_.push_back('[');
        ++depth_;
        first_in_container_.push_back(true);
    }

    void end_array() {
        const bool was_empty = first_in_container_.back();
        first_in_container_.pop_back();
        --depth_;
        if (!was_empty && indent_ > 0) {
            out_.push_back('\n');
            append_indent(depth_);
        }
        out_.push_back(']');
    }

    void key(std::string_view k) {
        prepare_element();
        write_string(k);
        out_.push_back(':');
        if (indent_ > 0) out_.push_back(' ');
    }

    void begin_array_element() {
        prepare_element();
    }

    void value_bool(bool b) { out_ += (b ? "true" : "false"); }
    void value_uint(std::uint64_t v) { out_ += std::to_string(v); }
    void value_int(std::int64_t v) { out_ += std::to_string(v); }
    void value_string(std::string_view s) { write_string(s); }

    std::string take() { return std::move(out_); }

private:
    int indent_ = 2;
    std::size_t depth_ = 0;
    std::vector<bool> first_in_container_{};
    std::string out_{};

    void append_indent(std::size_t level) {
        out_.append(level * static_cast<std::size_t>(indent_), ' ');
    }

    void prepare_element() {
        if (!first_in_container_.back()) {
            out_.push_back(',');
        }
        first_in_container_.back() = false;
        if (indent_ > 0) {
            out_.push_back('\n');
            append_indent(depth_);
        }
    }
};

void write_condition_json(JsonWriter& w, const ClassicTriggerCondition& cond) {
    w.begin_object();
    w.key("kind");
    w.value_string(to_string(cond.kind));
    if (cond.negate) {
        w.key("negate");
        w.value_bool(true);
    }
    switch (cond.kind) {
    case ClassicConditionKind::all_of:
    case ClassicConditionKind::any_of:
        w.key("children");
        w.begin_array();
        for (const auto& child : cond.children) {
            w.begin_array_element();
            write_condition_json(w, child);
        }
        w.end_array();
        break;
    case ClassicConditionKind::match_event: {
        const auto& p = std::get<ClassicMatchEventCondition>(cond.payload);
        w.key("event");
        w.value_string(to_string(p.event));
        break;
    }
    case ClassicConditionKind::period_equals: {
        const auto& p = std::get<ClassicPeriodCondition>(cond.payload);
        w.key("period");
        w.value_uint(p.period);
        break;
    }
    case ClassicConditionKind::clock_range: {
        const auto& p = std::get<ClassicClockRangeCondition>(cond.payload);
        w.key("min_ticks");
        w.value_uint(p.min_ticks);
        w.key("max_ticks");
        w.value_uint(p.max_ticks);
        break;
    }
    case ClassicConditionKind::score_state: {
        const auto& p = std::get<ClassicScoreStateCondition>(cond.payload);
        if (p.home_min) {
            w.key("home_min");
            w.value_uint(*p.home_min);
        }
        if (p.away_min) {
            w.key("away_min");
            w.value_uint(*p.away_min);
        }
        if (p.diff_op) {
            w.key("diff_op");
            w.value_string(to_string(*p.diff_op));
            w.key("diff_target");
            w.value_int(p.diff_target);
        }
        break;
    }
    case ClassicConditionKind::ball_in_zone: {
        const auto& p = std::get<ClassicBallZoneCondition>(cond.payload);
        w.key("x_min");
        w.value_int(p.x_min);
        w.key("x_max");
        w.value_int(p.x_max);
        w.key("y_min");
        w.value_int(p.y_min);
        w.key("y_max");
        w.value_int(p.y_max);
        break;
    }
    case ClassicConditionKind::actor_check: {
        const auto& p = std::get<ClassicActorCheckCondition>(cond.payload);
        if (p.carrier_id) {
            w.key("carrier_id");
            w.value_uint(*p.carrier_id);
        }
        if (p.attacker_id) {
            w.key("attacker_id");
            w.value_uint(*p.attacker_id);
        }
        if (p.defender_id) {
            w.key("defender_id");
            w.value_uint(*p.defender_id);
        }
        if (p.keeper_id) {
            w.key("keeper_id");
            w.value_uint(*p.keeper_id);
        }
        if (p.scorer_id) {
            w.key("scorer_id");
            w.value_uint(*p.scorer_id);
        }
        if (p.possession_side != ClassicPossessionFilter::any) {
            w.key("possession_side");
            w.value_string(to_string(p.possession_side));
        }
        break;
    }
    case ClassicConditionKind::stat_threshold: {
        const auto& p = std::get<ClassicStatThresholdCondition>(cond.payload);
        w.key("stat");
        w.value_string(to_string(p.stat));
        if (p.side) {
            w.key("side");
            w.value_string(to_string(*p.side));
        }
        if (p.actor_id) {
            w.key("actor_id");
            w.value_uint(*p.actor_id);
        }
        w.key("op");
        w.value_string(to_string(p.op));
        w.key("value");
        w.value_int(p.value);
        break;
    }
    }
    w.end_object();
}

void write_action_json(JsonWriter& w, const ClassicTriggerAction& action) {
    w.begin_object();
    w.key("kind");
    w.value_string(to_string(action.kind));
    switch (action.kind) {
    case ClassicTriggerActionKind::play_cutscene: {
        const auto& p = std::get<ClassicPlayCutsceneAction>(action.payload);
        w.key("scene_id");
        w.value_string(p.scene_id);
        w.key("pause_clock");
        w.value_bool(p.pause_clock);
        break;
    }
    case ClassicTriggerActionKind::show_banner_dialogue: {
        const auto& p = std::get<ClassicShowBannerDialogueAction>(action.payload);
        w.key("speaker_id");
        w.value_uint(p.speaker_id);
        w.key("duration_frames");
        w.value_uint(p.duration_frames);
        w.key("en");
        w.value_string(p.text.en);
        w.key("ar");
        w.value_string(p.text.ar);
        w.key("ja");
        w.value_string(p.text.ja);
        break;
    }
    case ClassicTriggerActionKind::modify_actor_stat: {
        const auto& p = std::get<ClassicModifyActorStatAction>(action.payload);
        w.key("actor_id");
        w.value_uint(p.actor_id);
        w.key("stat_kind");
        w.value_string(to_string(p.stat_kind));
        w.key("delta");
        w.value_int(p.delta);
        w.key("clamp_min");
        w.value_int(p.clamp_min);
        w.key("clamp_max");
        w.value_int(p.clamp_max);
        break;
    }
    case ClassicTriggerActionKind::unlock_or_lock_special_move: {
        const auto& p = std::get<ClassicUnlockSpecialMoveAction>(action.payload);
        w.key("actor_id");
        w.value_uint(p.actor_id);
        w.key("move_id");
        w.value_string(p.move_id);
        w.key("unlocked");
        w.value_bool(p.unlocked);
        break;
    }
    case ClassicTriggerActionKind::switch_audio_track: {
        const auto& p = std::get<ClassicSwitchAudioTrackAction>(action.payload);
        w.key("track_id");
        w.value_string(p.track_id);
        break;
    }
    case ClassicTriggerActionKind::switch_shader_preset: {
        const auto& p = std::get<ClassicSwitchShaderPresetAction>(action.payload);
        w.key("preset_id");
        w.value_string(p.preset_id);
        break;
    }
    case ClassicTriggerActionKind::complete_objective: {
        const auto& p = std::get<ClassicCompleteObjectiveAction>(action.payload);
        w.key("objective_id");
        w.value_string(p.objective_id);
        w.key("reward_xp");
        w.value_uint(p.reward_xp);
        w.key("en");
        w.value_string(p.completion_text.en);
        w.key("ar");
        w.value_string(p.completion_text.ar);
        w.key("ja");
        w.value_string(p.completion_text.ja);
        break;
    }
    case ClassicTriggerActionKind::force_match_result: {
        const auto& p = std::get<ClassicForceMatchResultAction>(action.payload);
        w.key("result");
        w.value_string(to_string(p.result));
        break;
    }
    }
    w.end_object();
}

// ============================================================================
// Runtime Bitset & Binding Helpers
// ============================================================================

std::optional<std::uint32_t> find_id_index(const std::vector<std::string>& ids, std::string_view target) noexcept {
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] == target) {
            return static_cast<std::uint32_t>(i);
        }
    }
    return std::nullopt;
}

bool get_bit(const std::vector<std::uint64_t>& bits, std::uint32_t idx) noexcept {
    const std::size_t word = static_cast<std::size_t>(idx / 64u);
    if (word >= bits.size()) return false;
    return ((bits[word] >> (idx % 64u)) & 1ULL) != 0ULL;
}

void set_bit(std::vector<std::uint64_t>& bits, std::uint32_t idx) {
    const std::size_t word = static_cast<std::size_t>(idx / 64u);
    if (word >= bits.size()) {
        bits.resize(word + 1u, 0ULL);
    }
    bits[word] |= (1ULL << (idx % 64u));
}

void resize_rule_bitsets(ClassicTriggerRuntimeState& state, std::size_t rule_count) {
    const std::size_t words = bitset_word_count(rule_count);
    state.fired_rule_bits.resize(words, 0ULL);
    for (auto& pb : state.period_fired_bits) {
        pb.resize(words, 0ULL);
    }
}

void resize_objective_bitset(ClassicTriggerRuntimeState& state, std::size_t objective_count) {
    state.awarded_objective_bits.resize(bitset_word_count(objective_count), 0ULL);
}

std::uint32_t ensure_rule_index(ClassicTriggerRuntimeState& state, const std::string& rule_id) {
    if (const auto existing = find_id_index(state.rule_ids, rule_id)) {
        return *existing;
    }
    if (state.rule_ids.size() >= kMaxRules) {
        throw std::invalid_argument("Runtime rule registry exceeds maximum rule limit");
    }
    const auto idx = static_cast<std::uint32_t>(state.rule_ids.size());
    state.rule_ids.push_back(rule_id);
    resize_rule_bitsets(state, state.rule_ids.size());
    return idx;
}

std::uint32_t ensure_objective_index(ClassicTriggerRuntimeState& state, const std::string& objective_id) {
    if (const auto existing = find_id_index(state.objective_ids, objective_id)) {
        return *existing;
    }
    if (state.objective_ids.size() >= kMaxObjectives) {
        throw std::invalid_argument("Runtime objective registry exceeds maximum objective limit");
    }
    const auto idx = static_cast<std::uint32_t>(state.objective_ids.size());
    state.objective_ids.push_back(objective_id);
    resize_objective_bitset(state, state.objective_ids.size());
    return idx;
}

std::uint32_t get_cooldown(const ClassicTriggerRuntimeState& state, std::uint32_t rule_index) noexcept {
    for (const auto& cd : state.cooldowns) {
        if (cd.rule_index == rule_index) return cd.remaining_ticks;
        if (cd.rule_index > rule_index) break;
    }
    return 0u;
}

void set_cooldown(ClassicTriggerRuntimeState& state, std::uint32_t rule_index, std::uint32_t ticks) {
    if (ticks == 0u) return;
    auto it = std::lower_bound(
        state.cooldowns.begin(),
        state.cooldowns.end(),
        rule_index,
        [](const ClassicRuleCooldown& cd, std::uint32_t idx) { return cd.rule_index < idx; });
    if (it != state.cooldowns.end() && it->rule_index == rule_index) {
        it->remaining_ticks = ticks;
    } else {
        state.cooldowns.insert(it, ClassicRuleCooldown{rule_index, ticks});
    }
}

void decrement_cooldowns(ClassicTriggerRuntimeState& state, std::uint32_t tick_advance) {
    if (tick_advance == 0u || state.cooldowns.empty()) return;
    std::vector<ClassicRuleCooldown> next;
    next.reserve(state.cooldowns.size());
    for (auto cd : state.cooldowns) {
        if (cd.remaining_ticks > tick_advance) {
            cd.remaining_ticks -= tick_advance;
            next.push_back(cd);
        }
    }
    state.cooldowns = std::move(next);
}

ClassicActorStatModifier& upsert_actor_modifier(ClassicTriggerRuntimeState& state, std::uint16_t actor_id) {
    auto it = std::lower_bound(
        state.stat_modifiers.begin(),
        state.stat_modifiers.end(),
        actor_id,
        [](const ClassicActorStatModifier& mod, std::uint16_t id) { return mod.actor_id < id; });
    if (it != state.stat_modifiers.end() && it->actor_id == actor_id) {
        return *it;
    }
    return *state.stat_modifiers.insert(it, ClassicActorStatModifier{actor_id, 0, 0, 0, 0});
}

void upsert_special_move_override(
    ClassicTriggerRuntimeState& state,
    std::uint16_t actor_id,
    const std::string& move_id,
    bool unlocked) {
    auto it = std::lower_bound(
        state.special_move_overrides.begin(),
        state.special_move_overrides.end(),
        std::pair<std::uint16_t, std::string_view>{actor_id, move_id},
        [](const ClassicSpecialMoveOverride& ov, const std::pair<std::uint16_t, std::string_view>& key) {
            if (ov.actor_id != key.first) return ov.actor_id < key.first;
            return std::string_view(ov.move_id) < key.second;
        });
    if (it != state.special_move_overrides.end() && it->actor_id == actor_id && it->move_id == move_id) {
        it->unlocked = unlocked;
    } else {
        state.special_move_overrides.insert(it, ClassicSpecialMoveOverride{actor_id, move_id, unlocked});
    }
}

// ============================================================================
// Condition Evaluation Helpers
// ============================================================================

std::uint8_t compute_possession_percent(const ClassicMatchStats& stats, ClassicTriggerTeamSide side) noexcept {
    const std::size_t idx = (side == ClassicTriggerTeamSide::home) ? 0u : 1u;
    const std::uint64_t mine = stats.teams[idx].possession_ticks;
    const std::uint64_t total = mine + stats.teams[1u - idx].possession_ticks;
    if (total == 0u) return 50u;
    return static_cast<std::uint8_t>((mine * 200u + total) / (total * 2u));
}

bool evaluate_stat_threshold(
    const ClassicStatThresholdCondition& cond,
    const ClassicMatchObservation& obs,
    const ClassicTriggerRuntimeState& runtime,
    const std::map<std::uint16_t, std::int32_t>& working_stamina) noexcept {
    if (is_team_stat(cond.stat)) {
        const std::size_t idx = (*cond.side == ClassicTriggerTeamSide::home) ? 0u : 1u;
        const auto& team = obs.stats.teams[idx];
        std::int64_t actual = 0;
        switch (cond.stat) {
        case ClassicStatThresholdKind::goals: actual = team.goals; break;
        case ClassicStatThresholdKind::shots: actual = team.shots; break;
        case ClassicStatThresholdKind::shots_on_target: actual = team.shots_on_target; break;
        case ClassicStatThresholdKind::keeper_saves: actual = team.keeper_saves; break;
        case ClassicStatThresholdKind::possession_ticks: actual = team.possession_ticks; break;
        case ClassicStatThresholdKind::possession_percent:
            actual = compute_possession_percent(obs.stats, *cond.side);
            break;
        case ClassicStatThresholdKind::passes_attempted: actual = team.passes_attempted; break;
        case ClassicStatThresholdKind::passes_completed: actual = team.passes_completed; break;
        case ClassicStatThresholdKind::interceptions: actual = team.interceptions; break;
        case ClassicStatThresholdKind::special_moves: actual = team.special_moves; break;
        case ClassicStatThresholdKind::fouls: actual = obs.team_fouls[idx]; break;
        default: return false;
        }
        return compare_signed(actual, cond.op, cond.value);
    }

    const std::uint16_t actor = *cond.actor_id;
    if (cond.stat == ClassicStatThresholdKind::actor_stamina) {
        const auto it = working_stamina.find(actor);
        if (it == working_stamina.end()) return false;
        return compare_signed(it->second, cond.op, cond.value);
    }
    const auto mod = runtime.actor_stat_modifier(actor);
    std::int64_t bonus = 0;
    if (mod) {
        switch (cond.stat) {
        case ClassicStatThresholdKind::actor_shot_power_bonus: bonus = mod->shot_power_bonus; break;
        case ClassicStatThresholdKind::actor_tackle_bonus: bonus = mod->tackle_bonus; break;
        case ClassicStatThresholdKind::actor_speed_bonus: bonus = mod->speed_bonus; break;
        default: break;
        }
    }
    return compare_signed(bonus, cond.op, cond.value);
}

bool evaluate_condition_impl(
    const ClassicTriggerCondition& cond,
    const ClassicMatchObservation& obs,
    const ClassicTriggerRuntimeState& runtime,
    const std::map<std::uint16_t, std::int32_t>& working_stamina) noexcept {
    bool raw = false;
    switch (cond.kind) {
    case ClassicConditionKind::all_of:
        raw = true;
        for (const auto& child : cond.children) {
            if (!evaluate_condition_impl(child, obs, runtime, working_stamina)) {
                raw = false;
                break;
            }
        }
        break;
    case ClassicConditionKind::any_of:
        raw = false;
        for (const auto& child : cond.children) {
            if (evaluate_condition_impl(child, obs, runtime, working_stamina)) {
                raw = true;
                break;
            }
        }
        break;
    case ClassicConditionKind::match_event:
        raw = (obs.event == std::get<ClassicMatchEventCondition>(cond.payload).event);
        break;
    case ClassicConditionKind::period_equals:
        raw = (obs.period == std::get<ClassicPeriodCondition>(cond.payload).period);
        break;
    case ClassicConditionKind::clock_range: {
        const auto& p = std::get<ClassicClockRangeCondition>(cond.payload);
        raw = (obs.clock_ticks >= p.min_ticks && obs.clock_ticks <= p.max_ticks);
        break;
    }
    case ClassicConditionKind::score_state: {
        const auto& p = std::get<ClassicScoreStateCondition>(cond.payload);
        raw = true;
        if (p.home_min && obs.home_goals < *p.home_min) raw = false;
        if (raw && p.away_min && obs.away_goals < *p.away_min) raw = false;
        if (raw && p.diff_op) {
            const std::int64_t diff = static_cast<std::int64_t>(obs.home_goals) - static_cast<std::int64_t>(obs.away_goals);
            if (!compare_signed(diff, *p.diff_op, p.diff_target)) raw = false;
        }
        break;
    }
    case ClassicConditionKind::ball_in_zone: {
        const auto& p = std::get<ClassicBallZoneCondition>(cond.payload);
        raw = (obs.ball_x >= p.x_min && obs.ball_x <= p.x_max &&
               obs.ball_y >= p.y_min && obs.ball_y <= p.y_max);
        break;
    }
    case ClassicConditionKind::actor_check: {
        const auto& p = std::get<ClassicActorCheckCondition>(cond.payload);
        raw = true;
        if (p.carrier_id && obs.carrier_id != p.carrier_id) raw = false;
        if (raw && p.attacker_id && obs.attacker_id != p.attacker_id) raw = false;
        if (raw && p.defender_id && obs.defender_id != p.defender_id) raw = false;
        if (raw && p.keeper_id && obs.keeper_id != p.keeper_id) raw = false;
        if (raw && p.scorer_id && obs.scorer_id != p.scorer_id) raw = false;
        if (raw && p.possession_side != ClassicPossessionFilter::any) {
            if (p.possession_side == ClassicPossessionFilter::home &&
                obs.possession_side != ClassicPossessionSide::home) {
                raw = false;
            } else if (p.possession_side == ClassicPossessionFilter::away &&
                       obs.possession_side != ClassicPossessionSide::away) {
                raw = false;
            }
        }
        break;
    }
    case ClassicConditionKind::stat_threshold:
        raw = evaluate_stat_threshold(
            std::get<ClassicStatThresholdCondition>(cond.payload),
            obs,
            runtime,
            working_stamina);
        break;
    }
    return cond.negate ? !raw : raw;
}

// ============================================================================
// Binary Serialization Helpers
// ============================================================================

void put_u8(std::vector<std::uint8_t>& out, std::uint8_t v) {
    out.push_back(v);
}

void put_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (unsigned i = 0; i < 4u; ++i) {
        out.push_back(static_cast<std::uint8_t>((v >> (8u * i)) & 0xFFu));
    }
}

void put_i32(std::vector<std::uint8_t>& out, std::int32_t v) {
    put_u32(out, static_cast<std::uint32_t>(v));
}

void put_u64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    for (unsigned i = 0; i < 8u; ++i) {
        out.push_back(static_cast<std::uint8_t>((v >> (8u * i)) & 0xFFu));
    }
}

void put_string(std::vector<std::uint8_t>& out, const std::string& s) {
    if (s.size() > std::numeric_limits<std::uint16_t>::max()) {
        throw std::invalid_argument("Serialized trigger identifier exceeds 65535 bytes");
    }
    put_u16(out, static_cast<std::uint16_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}

class BinaryReader {
public:
    explicit BinaryReader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}

    std::size_t remaining() const noexcept { return size_ - pos_; }

    std::uint8_t get_u8() {
        require(1u);
        return data_[pos_++];
    }

    std::uint16_t get_u16() {
        require(2u);
        const std::uint16_t v = static_cast<std::uint16_t>(data_[pos_]) |
                                static_cast<std::uint16_t>(static_cast<std::uint16_t>(data_[pos_ + 1u]) << 8u);
        pos_ += 2u;
        return v;
    }

    std::uint32_t get_u32() {
        require(4u);
        std::uint32_t v = 0;
        for (unsigned i = 0; i < 4u; ++i) {
            v |= static_cast<std::uint32_t>(data_[pos_ + i]) << (8u * i);
        }
        pos_ += 4u;
        return v;
    }

    std::int32_t get_i32() {
        return static_cast<std::int32_t>(get_u32());
    }

    std::uint64_t get_u64() {
        require(8u);
        std::uint64_t v = 0;
        for (unsigned i = 0; i < 8u; ++i) {
            v |= static_cast<std::uint64_t>(data_[pos_ + i]) << (8u * i);
        }
        pos_ += 8u;
        return v;
    }

    std::string get_non_empty_utf8_string() {
        const std::uint16_t len = get_u16();
        if (len == 0u) {
            throw std::invalid_argument("Serialized trigger string must be non-empty");
        }
        require(len);
        std::string s(reinterpret_cast<const char*>(data_ + pos_), len);
        pos_ += len;
        if (!is_valid_utf8(s)) {
            throw std::invalid_argument("Serialized trigger string contains invalid UTF-8");
        }
        return s;
    }

    void read_bytes(std::uint8_t* dst, std::size_t count) {
        require(count);
        std::memcpy(dst, data_ + pos_, count);
        pos_ += count;
    }

private:
    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t pos_ = 0;

    void require(std::size_t n) const {
        if (n > remaining()) {
            throw std::invalid_argument("Truncated ClassicTriggerRuntimeState snapshot");
        }
    }
};

} // namespace

// ============================================================================
// Public Definitions
// ============================================================================

ClassicTriggerJsonError::ClassicTriggerJsonError(
    std::size_t line_in,
    std::size_t column_in,
    const std::string& detail)
    : std::invalid_argument(format_json_error(line_in, column_in, detail))
    , line(line_in)
    , column(column_in) {}

// The shared public UTF-8 validator is defined by classic_agy_story_dialogue.

bool classic_text_contains_arabic(std::string_view utf8_text) noexcept {
    std::size_t pos = 0;
    std::uint32_t cp = 0;
    bool found = false;
    while (pos < utf8_text.size()) {
        if (!decode_utf8_next(utf8_text, pos, cp)) {
            return false;
        }
        if ((cp >= 0x0600u && cp <= 0x06FFu) ||
            (cp >= 0x0750u && cp <= 0x077Fu) ||
            (cp >= 0x0870u && cp <= 0x08FFu) ||
            (cp >= 0xFB50u && cp <= 0xFDFFu) ||
            (cp >= 0xFE70u && cp <= 0xFEFFu)) {
            found = true;
        }
    }
    return found;
}

std::string_view ClassicLocalizedText::for_language(ClassicLanguage language) const noexcept {
    switch (language) {
    case ClassicLanguage::english: return en;
    case ClassicLanguage::arabic: return ar;
    case ClassicLanguage::japanese: return ja;
    }
    return en;
}

bool operator==(const ClassicLocalizedText& lhs, const ClassicLocalizedText& rhs) noexcept {
    return lhs.en == rhs.en && lhs.ar == rhs.ar && lhs.ja == rhs.ja;
}
bool operator!=(const ClassicLocalizedText& lhs, const ClassicLocalizedText& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicMatchEventCondition& lhs, const ClassicMatchEventCondition& rhs) noexcept { return lhs.event == rhs.event; }
bool operator!=(const ClassicMatchEventCondition& lhs, const ClassicMatchEventCondition& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicPeriodCondition& lhs, const ClassicPeriodCondition& rhs) noexcept { return lhs.period == rhs.period; }
bool operator!=(const ClassicPeriodCondition& lhs, const ClassicPeriodCondition& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicClockRangeCondition& lhs, const ClassicClockRangeCondition& rhs) noexcept {
    return lhs.min_ticks == rhs.min_ticks && lhs.max_ticks == rhs.max_ticks;
}
bool operator!=(const ClassicClockRangeCondition& lhs, const ClassicClockRangeCondition& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicScoreStateCondition& lhs, const ClassicScoreStateCondition& rhs) noexcept {
    return lhs.home_min == rhs.home_min && lhs.away_min == rhs.away_min &&
           lhs.diff_op == rhs.diff_op && lhs.diff_target == rhs.diff_target;
}
bool operator!=(const ClassicScoreStateCondition& lhs, const ClassicScoreStateCondition& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicBallZoneCondition& lhs, const ClassicBallZoneCondition& rhs) noexcept {
    return lhs.x_min == rhs.x_min && lhs.x_max == rhs.x_max && lhs.y_min == rhs.y_min && lhs.y_max == rhs.y_max;
}
bool operator!=(const ClassicBallZoneCondition& lhs, const ClassicBallZoneCondition& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicActorCheckCondition& lhs, const ClassicActorCheckCondition& rhs) noexcept {
    return lhs.carrier_id == rhs.carrier_id && lhs.attacker_id == rhs.attacker_id &&
           lhs.defender_id == rhs.defender_id && lhs.keeper_id == rhs.keeper_id &&
           lhs.scorer_id == rhs.scorer_id && lhs.possession_side == rhs.possession_side;
}
bool operator!=(const ClassicActorCheckCondition& lhs, const ClassicActorCheckCondition& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicStatThresholdCondition& lhs, const ClassicStatThresholdCondition& rhs) noexcept {
    return lhs.stat == rhs.stat && lhs.side == rhs.side && lhs.actor_id == rhs.actor_id &&
           lhs.op == rhs.op && lhs.value == rhs.value;
}
bool operator!=(const ClassicStatThresholdCondition& lhs, const ClassicStatThresholdCondition& rhs) noexcept { return !(lhs == rhs); }

ClassicTriggerCondition ClassicTriggerCondition::make_all_of(std::vector<ClassicTriggerCondition> items, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::all_of;
    c.negate = negate_result;
    c.children = std::move(items);
    c.payload = std::monostate{};
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_any_of(std::vector<ClassicTriggerCondition> items, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::any_of;
    c.negate = negate_result;
    c.children = std::move(items);
    c.payload = std::monostate{};
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_match_event(ClassicMatchEventKind event, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::match_event;
    c.negate = negate_result;
    c.payload = ClassicMatchEventCondition{event};
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_period_equals(std::uint8_t period, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::period_equals;
    c.negate = negate_result;
    c.payload = ClassicPeriodCondition{period};
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_clock_range(std::uint32_t min_ticks, std::uint32_t max_ticks, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::clock_range;
    c.negate = negate_result;
    c.payload = ClassicClockRangeCondition{min_ticks, max_ticks};
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_score_state(ClassicScoreStateCondition score, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::score_state;
    c.negate = negate_result;
    c.payload = score;
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_ball_in_zone(ClassicBallZoneCondition zone, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::ball_in_zone;
    c.negate = negate_result;
    c.payload = zone;
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_actor_check(ClassicActorCheckCondition actors, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::actor_check;
    c.negate = negate_result;
    c.payload = actors;
    return c;
}

ClassicTriggerCondition ClassicTriggerCondition::make_stat_threshold(ClassicStatThresholdCondition threshold, bool negate_result) {
    ClassicTriggerCondition c;
    c.kind = ClassicConditionKind::stat_threshold;
    c.negate = negate_result;
    c.payload = threshold;
    return c;
}

bool operator==(const ClassicTriggerCondition& lhs, const ClassicTriggerCondition& rhs) {
    return lhs.kind == rhs.kind && lhs.negate == rhs.negate &&
           lhs.children == rhs.children && lhs.payload == rhs.payload;
}
bool operator!=(const ClassicTriggerCondition& lhs, const ClassicTriggerCondition& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicPlayCutsceneAction& lhs, const ClassicPlayCutsceneAction& rhs) {
    return lhs.scene_id == rhs.scene_id && lhs.pause_clock == rhs.pause_clock;
}
bool operator!=(const ClassicPlayCutsceneAction& lhs, const ClassicPlayCutsceneAction& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicShowBannerDialogueAction& lhs, const ClassicShowBannerDialogueAction& rhs) {
    return lhs.speaker_id == rhs.speaker_id && lhs.duration_frames == rhs.duration_frames && lhs.text == rhs.text;
}
bool operator!=(const ClassicShowBannerDialogueAction& lhs, const ClassicShowBannerDialogueAction& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicModifyActorStatAction& lhs, const ClassicModifyActorStatAction& rhs) noexcept {
    return lhs.actor_id == rhs.actor_id && lhs.stat_kind == rhs.stat_kind &&
           lhs.delta == rhs.delta && lhs.clamp_min == rhs.clamp_min && lhs.clamp_max == rhs.clamp_max;
}
bool operator!=(const ClassicModifyActorStatAction& lhs, const ClassicModifyActorStatAction& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicUnlockSpecialMoveAction& lhs, const ClassicUnlockSpecialMoveAction& rhs) {
    return lhs.actor_id == rhs.actor_id && lhs.move_id == rhs.move_id && lhs.unlocked == rhs.unlocked;
}
bool operator!=(const ClassicUnlockSpecialMoveAction& lhs, const ClassicUnlockSpecialMoveAction& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicSwitchAudioTrackAction& lhs, const ClassicSwitchAudioTrackAction& rhs) {
    return lhs.track_id == rhs.track_id;
}
bool operator!=(const ClassicSwitchAudioTrackAction& lhs, const ClassicSwitchAudioTrackAction& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicSwitchShaderPresetAction& lhs, const ClassicSwitchShaderPresetAction& rhs) {
    return lhs.preset_id == rhs.preset_id;
}
bool operator!=(const ClassicSwitchShaderPresetAction& lhs, const ClassicSwitchShaderPresetAction& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicCompleteObjectiveAction& lhs, const ClassicCompleteObjectiveAction& rhs) {
    return lhs.objective_id == rhs.objective_id && lhs.reward_xp == rhs.reward_xp && lhs.completion_text == rhs.completion_text;
}
bool operator!=(const ClassicCompleteObjectiveAction& lhs, const ClassicCompleteObjectiveAction& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicForceMatchResultAction& lhs, const ClassicForceMatchResultAction& rhs) noexcept {
    return lhs.result == rhs.result;
}
bool operator!=(const ClassicForceMatchResultAction& lhs, const ClassicForceMatchResultAction& rhs) noexcept { return !(lhs == rhs); }

ClassicTriggerAction ClassicTriggerAction::play_cutscene(std::string scene_id, bool pause_clock) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::play_cutscene,
        ClassicPlayCutsceneAction{std::move(scene_id), pause_clock}};
}

ClassicTriggerAction ClassicTriggerAction::show_banner_dialogue(
    std::uint16_t speaker_id,
    std::uint32_t duration_frames,
    ClassicLocalizedText text) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::show_banner_dialogue,
        ClassicShowBannerDialogueAction{speaker_id, duration_frames, std::move(text)}};
}

ClassicTriggerAction ClassicTriggerAction::modify_actor_stat(
    std::uint16_t actor_id,
    ClassicActorStatKind stat_kind,
    std::int32_t delta,
    std::int32_t clamp_min,
    std::int32_t clamp_max) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::modify_actor_stat,
        ClassicModifyActorStatAction{actor_id, stat_kind, delta, clamp_min, clamp_max}};
}

ClassicTriggerAction ClassicTriggerAction::unlock_or_lock_special_move(
    std::uint16_t actor_id,
    std::string move_id,
    bool unlocked) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::unlock_or_lock_special_move,
        ClassicUnlockSpecialMoveAction{actor_id, std::move(move_id), unlocked}};
}

ClassicTriggerAction ClassicTriggerAction::switch_audio_track(std::string track_id) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::switch_audio_track,
        ClassicSwitchAudioTrackAction{std::move(track_id)}};
}

ClassicTriggerAction ClassicTriggerAction::switch_shader_preset(std::string preset_id) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::switch_shader_preset,
        ClassicSwitchShaderPresetAction{std::move(preset_id)}};
}

ClassicTriggerAction ClassicTriggerAction::complete_objective(
    std::string objective_id,
    std::uint32_t reward_xp,
    ClassicLocalizedText completion_text) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::complete_objective,
        ClassicCompleteObjectiveAction{std::move(objective_id), reward_xp, std::move(completion_text)}};
}

ClassicTriggerAction ClassicTriggerAction::force_match_result(ClassicForcedMatchResult result) {
    return ClassicTriggerAction{
        ClassicTriggerActionKind::force_match_result,
        ClassicForceMatchResultAction{result}};
}

bool operator==(const ClassicTriggerAction& lhs, const ClassicTriggerAction& rhs) {
    return lhs.kind == rhs.kind && lhs.payload == rhs.payload;
}
bool operator!=(const ClassicTriggerAction& lhs, const ClassicTriggerAction& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicTriggerRule& lhs, const ClassicTriggerRule& rhs) {
    return lhs.rule_id == rhs.rule_id && lhs.priority == rhs.priority && lhs.enabled == rhs.enabled &&
           lhs.fire_policy == rhs.fire_policy && lhs.cooldown_ticks == rhs.cooldown_ticks &&
           lhs.when == rhs.when && lhs.then == rhs.then;
}
bool operator!=(const ClassicTriggerRule& lhs, const ClassicTriggerRule& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicActorStatModifier& lhs, const ClassicActorStatModifier& rhs) noexcept {
    return lhs.actor_id == rhs.actor_id && lhs.stamina_delta == rhs.stamina_delta &&
           lhs.shot_power_bonus == rhs.shot_power_bonus && lhs.tackle_bonus == rhs.tackle_bonus &&
           lhs.speed_bonus == rhs.speed_bonus;
}
bool operator!=(const ClassicActorStatModifier& lhs, const ClassicActorStatModifier& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicSpecialMoveOverride& lhs, const ClassicSpecialMoveOverride& rhs) {
    return lhs.actor_id == rhs.actor_id && lhs.move_id == rhs.move_id && lhs.unlocked == rhs.unlocked;
}
bool operator!=(const ClassicSpecialMoveOverride& lhs, const ClassicSpecialMoveOverride& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicRuleCooldown& lhs, const ClassicRuleCooldown& rhs) noexcept {
    return lhs.rule_index == rhs.rule_index && lhs.remaining_ticks == rhs.remaining_ticks;
}
bool operator!=(const ClassicRuleCooldown& lhs, const ClassicRuleCooldown& rhs) noexcept { return !(lhs == rhs); }

bool operator==(const ClassicFiredTriggerEffect& lhs, const ClassicFiredTriggerEffect& rhs) {
    return lhs.rule_id == rhs.rule_id && lhs.action_index == rhs.action_index &&
           lhs.kind == rhs.kind && lhs.action == rhs.action &&
           lhs.applied_delta == rhs.applied_delta && lhs.new_value == rhs.new_value;
}
bool operator!=(const ClassicFiredTriggerEffect& lhs, const ClassicFiredTriggerEffect& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicTriggerRuntimeState& lhs, const ClassicTriggerRuntimeState& rhs) {
    return lhs.rule_ids == rhs.rule_ids &&
           lhs.fired_rule_bits == rhs.fired_rule_bits &&
           lhs.period_fired_bits == rhs.period_fired_bits &&
           lhs.objective_ids == rhs.objective_ids &&
           lhs.awarded_objective_bits == rhs.awarded_objective_bits &&
           lhs.cooldowns == rhs.cooldowns &&
           lhs.stat_modifiers == rhs.stat_modifiers &&
           lhs.special_move_overrides == rhs.special_move_overrides &&
           lhs.active_audio_track == rhs.active_audio_track &&
           lhs.active_shader_preset == rhs.active_shader_preset &&
           lhs.forced_match_result == rhs.forced_match_result &&
           lhs.awarded_xp_total == rhs.awarded_xp_total;
}
bool operator!=(const ClassicTriggerRuntimeState& lhs, const ClassicTriggerRuntimeState& rhs) { return !(lhs == rhs); }

bool operator==(const ClassicEventTriggerGraph& lhs, const ClassicEventTriggerGraph& rhs) {
    return lhs.schema_version == rhs.schema_version && lhs.graph_id == rhs.graph_id && lhs.rules == rhs.rules;
}
bool operator!=(const ClassicEventTriggerGraph& lhs, const ClassicEventTriggerGraph& rhs) { return !(lhs == rhs); }

// ============================================================================
// Runtime Queries & Serialization
// ============================================================================

bool ClassicTriggerRuntimeState::has_rule_fired(std::string_view rule_id) const noexcept {
    const auto idx = find_id_index(rule_ids, rule_id);
    if (!idx) return false;
    return get_bit(fired_rule_bits, *idx);
}

bool ClassicTriggerRuntimeState::has_rule_fired_in_period(std::string_view rule_id, std::uint8_t period) const noexcept {
    if (period < 1u || period > 5u) return false;
    const auto idx = find_id_index(rule_ids, rule_id);
    if (!idx) return false;
    return get_bit(period_fired_bits[period - 1u], *idx);
}

std::uint32_t ClassicTriggerRuntimeState::rule_cooldown_remaining(std::string_view rule_id) const noexcept {
    const auto idx = find_id_index(rule_ids, rule_id);
    if (!idx) return 0u;
    return get_cooldown(*this, *idx);
}

bool ClassicTriggerRuntimeState::has_awarded_objective(std::string_view objective_id) const noexcept {
    const auto idx = find_id_index(objective_ids, objective_id);
    if (!idx) return false;
    return get_bit(awarded_objective_bits, *idx);
}

std::optional<ClassicActorStatModifier> ClassicTriggerRuntimeState::actor_stat_modifier(std::uint16_t actor_id) const noexcept {
    for (const auto& mod : stat_modifiers) {
        if (mod.actor_id == actor_id) return mod;
        if (mod.actor_id > actor_id) break;
    }
    return std::nullopt;
}

std::optional<bool> ClassicTriggerRuntimeState::special_move_override(
    std::uint16_t actor_id,
    std::string_view move_id) const noexcept {
    for (const auto& ov : special_move_overrides) {
        if (ov.actor_id == actor_id && ov.move_id == move_id) return ov.unlocked;
        if (ov.actor_id > actor_id) break;
    }
    return std::nullopt;
}

std::uint32_t classic_trigger_crc32(const std::uint8_t* data, std::size_t size) noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= static_cast<std::uint32_t>(data[i]);
        for (unsigned bit = 0; bit < 8u; ++bit) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1u) ^ 0xEDB88320u;
            } else {
                crc >>= 1u;
            }
        }
    }
    return ~crc;
}

std::vector<std::uint8_t> ClassicTriggerRuntimeState::serialize_state() const {
    return captain::serialize_state(*this);
}

ClassicTriggerRuntimeState ClassicTriggerRuntimeState::deserialize_state(const std::vector<std::uint8_t>& bytes) {
    return captain::deserialize_state(bytes);
}

std::vector<std::uint8_t> serialize_state(const ClassicTriggerRuntimeState& state) {
    validate_runtime_impl(state);

    std::vector<std::uint8_t> out;
    out.reserve(128u + state.rule_ids.size() * 24u);
    for (char ch : kStateMagic) {
        put_u8(out, static_cast<std::uint8_t>(ch));
    }
    put_u8(out, kStateVersion);

    put_u32(out, static_cast<std::uint32_t>(state.rule_ids.size()));
    for (const auto& id : state.rule_ids) {
        put_string(out, id);
    }
    for (std::uint64_t w : state.fired_rule_bits) {
        put_u64(out, w);
    }
    for (const auto& period_bits : state.period_fired_bits) {
        for (std::uint64_t w : period_bits) {
            put_u64(out, w);
        }
    }

    put_u32(out, static_cast<std::uint32_t>(state.objective_ids.size()));
    for (const auto& id : state.objective_ids) {
        put_string(out, id);
    }
    for (std::uint64_t w : state.awarded_objective_bits) {
        put_u64(out, w);
    }

    put_u32(out, static_cast<std::uint32_t>(state.cooldowns.size()));
    for (const auto& cd : state.cooldowns) {
        put_u32(out, cd.rule_index);
        put_u32(out, cd.remaining_ticks);
    }

    put_u32(out, static_cast<std::uint32_t>(state.stat_modifiers.size()));
    for (const auto& mod : state.stat_modifiers) {
        put_u16(out, mod.actor_id);
        put_i32(out, mod.stamina_delta);
        put_i32(out, mod.shot_power_bonus);
        put_i32(out, mod.tackle_bonus);
        put_i32(out, mod.speed_bonus);
    }

    put_u32(out, static_cast<std::uint32_t>(state.special_move_overrides.size()));
    for (const auto& ov : state.special_move_overrides) {
        put_u16(out, ov.actor_id);
        put_string(out, ov.move_id);
        put_u8(out, ov.unlocked ? 1u : 0u);
    }

    if (state.active_audio_track) {
        put_u8(out, 1u);
        put_string(out, *state.active_audio_track);
    } else {
        put_u8(out, 0u);
    }

    if (state.active_shader_preset) {
        put_u8(out, 1u);
        put_string(out, *state.active_shader_preset);
    } else {
        put_u8(out, 0u);
    }

    put_u8(out, static_cast<std::uint8_t>(state.forced_match_result));
    put_u64(out, state.awarded_xp_total);

    const std::uint32_t crc = classic_trigger_crc32(out.data(), out.size());
    put_u32(out, crc);
    if (out.size() > kMaxSerializedStateBytes) {
        throw std::invalid_argument("Serialized ClassicTriggerRuntimeState exceeds maximum size limit");
    }
    return out;
}

ClassicTriggerRuntimeState deserialize_state(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < sizeof(kStateMagic) + 1u + 4u) {
        throw std::invalid_argument("Truncated ClassicTriggerRuntimeState snapshot");
    }
    if (bytes.size() > kMaxSerializedStateBytes) {
        throw std::invalid_argument("ClassicTriggerRuntimeState snapshot exceeds maximum size limit");
    }

    std::uint8_t magic_buf[sizeof(kStateMagic)]{};
    std::memcpy(magic_buf, bytes.data(), sizeof(kStateMagic));
    if (std::memcmp(magic_buf, kStateMagic, sizeof(kStateMagic)) != 0) {
        throw std::invalid_argument("Invalid ClassicTriggerRuntimeState magic header");
    }

    const std::size_t payload_end = bytes.size() - 4u;
    const std::uint32_t expected_crc =
        static_cast<std::uint32_t>(bytes[payload_end]) |
        (static_cast<std::uint32_t>(bytes[payload_end + 1u]) << 8u) |
        (static_cast<std::uint32_t>(bytes[payload_end + 2u]) << 16u) |
        (static_cast<std::uint32_t>(bytes[payload_end + 3u]) << 24u);
    const std::uint32_t actual_crc = classic_trigger_crc32(bytes.data(), payload_end);
    if (actual_crc != expected_crc) {
        throw std::invalid_argument("ClassicTriggerRuntimeState CRC32 checksum mismatch");
    }

    BinaryReader reader(bytes.data(), payload_end);
    reader.read_bytes(magic_buf, sizeof(kStateMagic));
    const std::uint8_t version = reader.get_u8();
    if (version != kStateVersion) {
        throw std::invalid_argument("Unsupported ClassicTriggerRuntimeState version");
    }

    ClassicTriggerRuntimeState state;
    const std::uint32_t rule_count = reader.get_u32();
    if (rule_count > kMaxRules) {
        throw std::invalid_argument("Snapshot rule count exceeds limit");
    }
    state.rule_ids.reserve(rule_count);
    for (std::uint32_t i = 0; i < rule_count; ++i) {
        state.rule_ids.push_back(reader.get_non_empty_utf8_string());
    }
    const std::size_t rule_words = bitset_word_count(rule_count);
    state.fired_rule_bits.resize(rule_words);
    for (std::size_t w = 0; w < rule_words; ++w) {
        state.fired_rule_bits[w] = reader.get_u64();
    }
    for (auto& pb : state.period_fired_bits) {
        pb.resize(rule_words);
        for (std::size_t w = 0; w < rule_words; ++w) {
            pb[w] = reader.get_u64();
        }
    }

    const std::uint32_t objective_count = reader.get_u32();
    if (objective_count > kMaxObjectives) {
        throw std::invalid_argument("Snapshot objective count exceeds limit");
    }
    state.objective_ids.reserve(objective_count);
    for (std::uint32_t i = 0; i < objective_count; ++i) {
        state.objective_ids.push_back(reader.get_non_empty_utf8_string());
    }
    const std::size_t obj_words = bitset_word_count(objective_count);
    state.awarded_objective_bits.resize(obj_words);
    for (std::size_t w = 0; w < obj_words; ++w) {
        state.awarded_objective_bits[w] = reader.get_u64();
    }

    const std::uint32_t cooldown_count = reader.get_u32();
    if (cooldown_count > rule_count) {
        throw std::invalid_argument("Snapshot cooldown count exceeds rule count");
    }
    state.cooldowns.reserve(cooldown_count);
    for (std::uint32_t i = 0; i < cooldown_count; ++i) {
        ClassicRuleCooldown cd;
        cd.rule_index = reader.get_u32();
        cd.remaining_ticks = reader.get_u32();
        state.cooldowns.push_back(cd);
    }

    const std::uint32_t mod_count = reader.get_u32();
    if (mod_count > 65536u) {
        throw std::invalid_argument("Snapshot stat modifier count exceeds limit");
    }
    state.stat_modifiers.reserve(mod_count);
    for (std::uint32_t i = 0; i < mod_count; ++i) {
        ClassicActorStatModifier mod;
        mod.actor_id = reader.get_u16();
        mod.stamina_delta = reader.get_i32();
        mod.shot_power_bonus = reader.get_i32();
        mod.tackle_bonus = reader.get_i32();
        mod.speed_bonus = reader.get_i32();
        state.stat_modifiers.push_back(mod);
    }

    const std::uint32_t ov_count = reader.get_u32();
    if (ov_count > 65536u) {
        throw std::invalid_argument("Snapshot special move override count exceeds limit");
    }
    state.special_move_overrides.reserve(ov_count);
    for (std::uint32_t i = 0; i < ov_count; ++i) {
        ClassicSpecialMoveOverride ov;
        ov.actor_id = reader.get_u16();
        ov.move_id = reader.get_non_empty_utf8_string();
        const std::uint8_t unlocked_byte = reader.get_u8();
        if (unlocked_byte > 1u) {
            throw std::invalid_argument("Invalid boolean byte in snapshot special move override");
        }
        ov.unlocked = (unlocked_byte != 0u);
        state.special_move_overrides.push_back(std::move(ov));
    }

    const std::uint8_t has_audio = reader.get_u8();
    if (has_audio > 1u) {
        throw std::invalid_argument("Invalid audio track flag in snapshot");
    }
    if (has_audio == 1u) {
        state.active_audio_track = reader.get_non_empty_utf8_string();
    }

    const std::uint8_t has_shader = reader.get_u8();
    if (has_shader > 1u) {
        throw std::invalid_argument("Invalid shader preset flag in snapshot");
    }
    if (has_shader == 1u) {
        state.active_shader_preset = reader.get_non_empty_utf8_string();
    }

    const std::uint8_t forced = reader.get_u8();
    if (forced > static_cast<std::uint8_t>(ClassicForcedMatchResult::draw)) {
        throw std::invalid_argument("Invalid forced_match_result byte in snapshot");
    }
    state.forced_match_result = static_cast<ClassicForcedMatchResult>(forced);
    state.awarded_xp_total = reader.get_u64();

    if (reader.remaining() != 0u) {
        throw std::invalid_argument("Unexpected trailing bytes in ClassicTriggerRuntimeState snapshot");
    }

    validate_runtime_impl(state);
    return state;
}

// ============================================================================
// Graph Methods & Free Functions
// ============================================================================

ClassicTriggerRuntimeState ClassicEventTriggerGraph::create_runtime_state() const {
    validate();
    ClassicTriggerRuntimeState state;
    for (const auto& rule : rules) {
        ensure_rule_index(state, rule.rule_id);
        for (const auto& action : rule.then) {
            if (action.kind == ClassicTriggerActionKind::complete_objective) {
                const auto& p = std::get<ClassicCompleteObjectiveAction>(action.payload);
                ensure_objective_index(state, p.objective_id);
            }
        }
    }
    return state;
}

void ClassicEventTriggerGraph::validate() const {
    validate_graph_impl(*this);
}

std::vector<ClassicFiredTriggerEffect> ClassicEventTriggerGraph::evaluate_triggers(
    const ClassicMatchObservation& observation,
    ClassicTriggerRuntimeState& runtime) const {
    return captain::evaluate_triggers(*this, observation, runtime);
}

std::string ClassicEventTriggerGraph::to_json(int indent) const {
    return captain::to_json(*this, indent);
}

ClassicEventTriggerGraph ClassicEventTriggerGraph::from_json(std::string_view json) {
    return parse_trigger_graph_json(json);
}

void validate_trigger_graph(const ClassicEventTriggerGraph& graph) {
    validate_graph_impl(graph);
}

ClassicEventTriggerGraph parse_trigger_graph_json(std::string_view json) {
    StrictJsonParser parser(json);
    const JsonValue root = parser.parse_root();
    require_object(root, "trigger graph root");
    reject_unknown_keys(root, {"schema_version", "graph_id", "rules"}, "trigger graph root");

    ClassicEventTriggerGraph graph;
    const JsonValue& ver_val = require_member(root, "schema_version", "trigger graph root");
    graph.schema_version = require_uint<std::uint32_t>(ver_val, "schema_version");
    if (graph.schema_version != ClassicEventTriggerGraph::current_schema_version) {
        throw ClassicTriggerJsonError(
            ver_val.line,
            ver_val.column,
            "unsupported schema_version " + std::to_string(graph.schema_version) + " (expected 1)");
    }

    if (const auto* id_member = find_member(root, "graph_id")) {
        graph.graph_id = require_string(id_member->value(), "graph_id", false);
    }

    const JsonValue& rules_val = require_array(require_member(root, "rules", "trigger graph root"), "rules");
    if (rules_val.array_val.size() > kMaxRules) {
        throw ClassicTriggerJsonError(rules_val.line, rules_val.column, "rules array exceeds maximum supported count");
    }
    graph.rules.reserve(rules_val.array_val.size());

    std::unordered_set<std::string> seen_rule_ids;
    seen_rule_ids.reserve(rules_val.array_val.size());
    for (const auto& rule_node : rules_val.array_val) {
        require_object(rule_node, "rule");
        reject_unknown_keys(
            rule_node,
            {"rule_id", "priority", "enabled", "fire_policy", "cooldown_ticks", "when", "then"},
            "rule");

        ClassicTriggerRule rule;
        const JsonValue& id_val = require_member(rule_node, "rule_id", "rule");
        rule.rule_id = require_string(id_val, "rule_id", true);
        if (!seen_rule_ids.insert(rule.rule_id).second) {
            throw ClassicTriggerJsonError(id_val.line, id_val.column, "duplicate rule_id '" + rule.rule_id + "'");
        }

        if (const auto* prio_m = find_member(rule_node, "priority")) {
            rule.priority = require_int32(prio_m->value(), "priority");
        }
        if (const auto* en_m = find_member(rule_node, "enabled")) {
            rule.enabled = require_bool(en_m->value(), "enabled");
        }

        const JsonValue& fp_val = require_member(rule_node, "fire_policy", "rule");
        const std::string fp_str = require_string(fp_val, "fire_policy", true);
        const auto fp_opt = parse_fire_policy(fp_str);
        if (!fp_opt) {
            throw ClassicTriggerJsonError(fp_val.line, fp_val.column, "invalid fire_policy '" + fp_str + "'");
        }
        rule.fire_policy = *fp_opt;

        const auto* cd_m = find_member(rule_node, "cooldown_ticks");
        if (rule.fire_policy == ClassicFirePolicy::cooldown_ticks) {
            if (!cd_m) {
                throw ClassicTriggerJsonError(
                    rule_node.line,
                    rule_node.column,
                    "rule with fire_policy 'cooldown_ticks' requires 'cooldown_ticks' > 0");
            }
            rule.cooldown_ticks = require_uint<std::uint32_t>(cd_m->value(), "cooldown_ticks");
            if (rule.cooldown_ticks == 0u) {
                throw ClassicTriggerJsonError(cd_m->value().line, cd_m->value().column, "cooldown_ticks must be > 0");
            }
        } else if (cd_m) {
            const auto cd_val = require_uint<std::uint32_t>(cd_m->value(), "cooldown_ticks");
            if (cd_val != 0u) {
                throw ClassicTriggerJsonError(
                    cd_m->value().line,
                    cd_m->value().column,
                    "nonzero cooldown_ticks is only valid when fire_policy is 'cooldown_ticks'");
            }
            rule.cooldown_ticks = 0u;
        }

        rule.when = parse_condition_node(require_member(rule_node, "when", "rule"), 0u);

        const JsonValue& then_arr = require_array(require_member(rule_node, "then", "rule"), "then");
        if (then_arr.array_val.empty()) {
            throw ClassicTriggerJsonError(then_arr.line, then_arr.column, "rule 'then' action list must be non-empty");
        }
        rule.then.reserve(then_arr.array_val.size());
        for (const auto& action_node : then_arr.array_val) {
            rule.then.push_back(parse_action_node(action_node));
        }
        graph.rules.push_back(std::move(rule));
    }

    graph.validate();
    return graph;
}

std::string to_json(const ClassicEventTriggerGraph& graph, int indent) {
    if (indent < 0) {
        throw std::invalid_argument("JSON indent must be >= 0");
    }
    graph.validate();

    JsonWriter w(indent);
    w.begin_object();
    w.key("schema_version");
    w.value_uint(graph.schema_version);
    w.key("graph_id");
    w.value_string(graph.graph_id);
    w.key("rules");
    w.begin_array();
    for (const auto& rule : graph.rules) {
        w.begin_array_element();
        w.begin_object();
        w.key("rule_id");
        w.value_string(rule.rule_id);
        w.key("priority");
        w.value_int(rule.priority);
        w.key("enabled");
        w.value_bool(rule.enabled);
        w.key("fire_policy");
        w.value_string(to_string(rule.fire_policy));
        if (rule.fire_policy == ClassicFirePolicy::cooldown_ticks) {
            w.key("cooldown_ticks");
            w.value_uint(rule.cooldown_ticks);
        }
        w.key("when");
        write_condition_json(w, rule.when);
        w.key("then");
        w.begin_array();
        for (const auto& action : rule.then) {
            w.begin_array_element();
            write_action_json(w, action);
        }
        w.end_array();
        w.end_object();
    }
    w.end_array();
    w.end_object();
    return w.take();
}

std::vector<ClassicFiredTriggerEffect> evaluate_triggers(
    const ClassicEventTriggerGraph& graph,
    const ClassicMatchObservation& observation,
    ClassicTriggerRuntimeState& runtime) {
    validate_graph_impl(graph);
    validate_observation_impl(observation);
    validate_runtime_impl(runtime);

    // Work on a copy so any unexpected failure leaves caller's runtime state unchanged.
    ClassicTriggerRuntimeState next = runtime;

    std::vector<std::uint32_t> rule_bit_indices;
    rule_bit_indices.reserve(graph.rules.size());
    for (const auto& rule : graph.rules) {
        rule_bit_indices.push_back(ensure_rule_index(next, rule.rule_id));
        for (const auto& action : rule.then) {
            if (action.kind == ClassicTriggerActionKind::complete_objective) {
                const auto& obj = std::get<ClassicCompleteObjectiveAction>(action.payload);
                ensure_objective_index(next, obj.objective_id);
            }
        }
    }

    decrement_cooldowns(next, observation.tick_advance);

    std::vector<std::size_t> order(graph.rules.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return graph.rules[a].priority > graph.rules[b].priority;
    });

    std::map<std::uint16_t, std::int32_t> working_stamina = observation.actor_stamina;
    std::vector<ClassicFiredTriggerEffect> effects;

    for (const std::size_t pos : order) {
        const auto& rule = graph.rules[pos];
        if (!rule.enabled) continue;

        const std::uint32_t r_idx = rule_bit_indices[pos];
        bool allowed = true;
        switch (rule.fire_policy) {
        case ClassicFirePolicy::once_per_match:
            allowed = !get_bit(next.fired_rule_bits, r_idx);
            break;
        case ClassicFirePolicy::once_per_period:
            allowed = !get_bit(next.period_fired_bits[observation.period - 1u], r_idx);
            break;
        case ClassicFirePolicy::cooldown_ticks:
            allowed = (get_cooldown(next, r_idx) == 0u);
            break;
        case ClassicFirePolicy::every_match:
            allowed = true;
            break;
        }
        if (!allowed) continue;

        if (!evaluate_condition_impl(rule.when, observation, next, working_stamina)) {
            continue;
        }

        set_bit(next.fired_rule_bits, r_idx);
        set_bit(next.period_fired_bits[observation.period - 1u], r_idx);
        if (rule.fire_policy == ClassicFirePolicy::cooldown_ticks) {
            set_cooldown(next, r_idx, rule.cooldown_ticks);
        }

        for (std::size_t act_idx = 0; act_idx < rule.then.size(); ++act_idx) {
            const auto& action = rule.then[act_idx];
            switch (action.kind) {
            case ClassicTriggerActionKind::play_cutscene:
            case ClassicTriggerActionKind::show_banner_dialogue:
                effects.push_back(ClassicFiredTriggerEffect{
                    rule.rule_id,
                    static_cast<std::uint32_t>(act_idx),
                    action.kind,
                    action.payload,
                    0,
                    std::nullopt});
                break;

            case ClassicTriggerActionKind::modify_actor_stat: {
                const auto& p = std::get<ClassicModifyActorStatAction>(action.payload);
                auto& mod = upsert_actor_modifier(next, p.actor_id);
                std::int32_t applied = p.delta;
                std::optional<std::int32_t> updated_val{};

                if (p.stat_kind == ClassicActorStatKind::stamina) {
                    const auto stam_it = working_stamina.find(p.actor_id);
                    if (stam_it != working_stamina.end()) {
                        const std::int64_t raw_next =
                            static_cast<std::int64_t>(stam_it->second) + static_cast<std::int64_t>(p.delta);
                        const std::int64_t clamped = std::clamp<std::int64_t>(raw_next, p.clamp_min, p.clamp_max);
                        const std::int64_t diff = clamped - static_cast<std::int64_t>(stam_it->second);
                        applied = static_cast<std::int32_t>(std::clamp<std::int64_t>(
                            diff,
                            std::numeric_limits<std::int32_t>::min(),
                            std::numeric_limits<std::int32_t>::max()));
                        stam_it->second = static_cast<std::int32_t>(clamped);
                        updated_val = stam_it->second;
                    }
                    const std::int64_t acc = static_cast<std::int64_t>(mod.stamina_delta) + static_cast<std::int64_t>(applied);
                    mod.stamina_delta = static_cast<std::int32_t>(std::clamp<std::int64_t>(
                        acc,
                        std::numeric_limits<std::int32_t>::min(),
                        std::numeric_limits<std::int32_t>::max()));
                } else {
                    std::int32_t* field_ptr = nullptr;
                    if (p.stat_kind == ClassicActorStatKind::shot_power_bonus) {
                        field_ptr = &mod.shot_power_bonus;
                    } else if (p.stat_kind == ClassicActorStatKind::tackle_bonus) {
                        field_ptr = &mod.tackle_bonus;
                    } else {
                        field_ptr = &mod.speed_bonus;
                    }
                    const std::int64_t cur = *field_ptr;
                    const std::int64_t clamped = std::clamp<std::int64_t>(
                        cur + static_cast<std::int64_t>(p.delta),
                        p.clamp_min,
                        p.clamp_max);
                    applied = static_cast<std::int32_t>(std::clamp<std::int64_t>(
                        clamped - cur,
                        std::numeric_limits<std::int32_t>::min(),
                        std::numeric_limits<std::int32_t>::max()));
                    *field_ptr = static_cast<std::int32_t>(clamped);
                    updated_val = *field_ptr;
                }

                effects.push_back(ClassicFiredTriggerEffect{
                    rule.rule_id,
                    static_cast<std::uint32_t>(act_idx),
                    action.kind,
                    action.payload,
                    applied,
                    updated_val});
                break;
            }

            case ClassicTriggerActionKind::unlock_or_lock_special_move: {
                const auto& p = std::get<ClassicUnlockSpecialMoveAction>(action.payload);
                upsert_special_move_override(next, p.actor_id, p.move_id, p.unlocked);
                effects.push_back(ClassicFiredTriggerEffect{
                    rule.rule_id,
                    static_cast<std::uint32_t>(act_idx),
                    action.kind,
                    action.payload,
                    0,
                    std::nullopt});
                break;
            }

            case ClassicTriggerActionKind::switch_audio_track: {
                const auto& p = std::get<ClassicSwitchAudioTrackAction>(action.payload);
                next.active_audio_track = p.track_id;
                effects.push_back(ClassicFiredTriggerEffect{
                    rule.rule_id,
                    static_cast<std::uint32_t>(act_idx),
                    action.kind,
                    action.payload,
                    0,
                    std::nullopt});
                break;
            }

            case ClassicTriggerActionKind::switch_shader_preset: {
                const auto& p = std::get<ClassicSwitchShaderPresetAction>(action.payload);
                next.active_shader_preset = p.preset_id;
                effects.push_back(ClassicFiredTriggerEffect{
                    rule.rule_id,
                    static_cast<std::uint32_t>(act_idx),
                    action.kind,
                    action.payload,
                    0,
                    std::nullopt});
                break;
            }

            case ClassicTriggerActionKind::complete_objective: {
                const auto& p = std::get<ClassicCompleteObjectiveAction>(action.payload);
                const std::uint32_t obj_idx = ensure_objective_index(next, p.objective_id);
                // Strictly once-only award protection across rules, periods, and save/reload.
                if (!get_bit(next.awarded_objective_bits, obj_idx)) {
                    set_bit(next.awarded_objective_bits, obj_idx);
                    if (std::numeric_limits<std::uint64_t>::max() - next.awarded_xp_total < p.reward_xp) {
                        next.awarded_xp_total = std::numeric_limits<std::uint64_t>::max();
                    } else {
                        next.awarded_xp_total += p.reward_xp;
                    }
                    effects.push_back(ClassicFiredTriggerEffect{
                        rule.rule_id,
                        static_cast<std::uint32_t>(act_idx),
                        action.kind,
                        action.payload,
                        0,
                        std::nullopt});
                }
                break;
            }

            case ClassicTriggerActionKind::force_match_result: {
                const auto& p = std::get<ClassicForceMatchResultAction>(action.payload);
                next.forced_match_result = p.result;
                effects.push_back(ClassicFiredTriggerEffect{
                    rule.rule_id,
                    static_cast<std::uint32_t>(act_idx),
                    action.kind,
                    action.payload,
                    0,
                    std::nullopt});
                break;
            }
            }
        }
    }

    runtime = std::move(next);
    return effects;
}

} // namespace captain
