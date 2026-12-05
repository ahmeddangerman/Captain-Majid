#include "captain/classic_agy_mod_roster.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace captain {
namespace {

constexpr std::size_t kMaxJsonNestingDepth = 64u;
constexpr std::size_t kMaxModIdentifierLength = 64u;
constexpr std::size_t kMaxAssetKeyLength = 128u;
constexpr std::size_t kMaxAssetPathLength = 512u;
constexpr std::size_t kMaxAuthorLength = 128u;
constexpr std::size_t kMaxTextLength = 2048u;
constexpr std::size_t kMaxBenchSize = 12u;
constexpr std::size_t kMaxComboPartners = 10u;

char ascii_lower(char ch) noexcept {
    return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}

bool is_ascii_whitespace(char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool has_ascii_control_or_nul(std::string_view text) noexcept {
    for (const unsigned char ch : text) {
        if (ch < 0x20u || ch == 0x7Fu) {
            return true;
        }
    }
    return false;
}

bool is_valid_utf8(std::string_view text) noexcept {
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        if (b0 <= 0x7Fu) {
            ++i;
            continue;
        }
        if (b0 >= 0xC2u && b0 <= 0xDFu) {
            if (i + 1u >= text.size()) return false;
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1u]);
            if (b1 < 0x80u || b1 > 0xBFu) return false;
            i += 2u;
            continue;
        }
        if (b0 >= 0xE0u && b0 <= 0xEFu) {
            if (i + 2u >= text.size()) return false;
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1u]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2u]);
            if (b0 == 0xE0u) {
                if (b1 < 0xA0u || b1 > 0xBFu) return false;
            } else if (b0 == 0xEDu) {
                if (b1 < 0x80u || b1 > 0x9Fu) return false; // Reject UTF-16 surrogates U+D800..U+DFFF
            } else {
                if (b1 < 0x80u || b1 > 0xBFu) return false;
            }
            if (b2 < 0x80u || b2 > 0xBFu) return false;
            i += 3u;
            continue;
        }
        if (b0 >= 0xF0u && b0 <= 0xF4u) {
            if (i + 3u >= text.size()) return false;
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1u]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2u]);
            const unsigned char b3 = static_cast<unsigned char>(text[i + 3u]);
            if (b0 == 0xF0u) {
                if (b1 < 0x90u || b1 > 0xBFu) return false;
            } else if (b0 == 0xF4u) {
                if (b1 < 0x80u || b1 > 0x8Fu) return false; // Max U+10FFFF
            } else {
                if (b1 < 0x80u || b1 > 0xBFu) return false;
            }
            if (b2 < 0x80u || b2 > 0xBFu || b3 < 0x80u || b3 > 0xBFu) return false;
            i += 4u;
            continue;
        }
        return false;
    }
    return true;
}

bool is_valid_mod_identifier(std::string_view id) noexcept {
    if (id.empty() || id.size() > kMaxModIdentifierLength) {
        return false;
    }
    if (id.front() == '.' || id.back() == '.') {
        return false;
    }
    char prev = '\0';
    for (const char ch : id) {
        const unsigned char u = static_cast<unsigned char>(ch);
        const bool ok =
            (u >= 'a' && u <= 'z') ||
            (u >= 'A' && u <= 'Z') ||
            (u >= '0' && u <= '9') ||
            u == '.' || u == '_' || u == '-';
        if (!ok) return false;
        if (prev == '.' && ch == '.') return false;
        prev = ch;
    }
    return true;
}

bool is_valid_version_string(std::string_view ver) noexcept {
    if (ver.empty() || ver.size() > kMaxModIdentifierLength) {
        return false;
    }
    for (const unsigned char u : ver) {
        if (u <= 0x20u || u >= 0x7Fu) {
            return false;
        }
    }
    return true;
}

bool is_safe_asset_key(std::string_view key) noexcept {
    if (key.empty() || key.size() > kMaxAssetKeyLength) {
        return false;
    }
    if (!is_valid_utf8(key) || has_ascii_control_or_nul(key)) {
        return false;
    }
    if (is_ascii_whitespace(key.front()) || is_ascii_whitespace(key.back())) {
        return false;
    }
    if (key.front() == '/' || key.back() == '/' || key.front() == '~') {
        return false;
    }
    for (const char ch : key) {
        if (ch == '\\' || ch == ':') {
            return false;
        }
    }
    std::size_t start = 0;
    while (start <= key.size()) {
        const std::size_t slash = key.find('/', start);
        const std::size_t end = (slash == std::string_view::npos) ? key.size() : slash;
        const std::string_view seg = key.substr(start, end - start);
        if (seg.empty() || seg == "." || seg == "..") {
            return false;
        }
        if (slash == std::string_view::npos) break;
        start = slash + 1u;
    }
    return true;
}

bool has_extension_ci(std::string_view path, std::string_view ext) noexcept {
    if (path.size() <= ext.size()) {
        return false;
    }
    const std::size_t offset = path.size() - ext.size();
    // Ensure filename before extension is not empty or a slash.
    if (path[offset - 1u] == '/') {
        return false;
    }
    for (std::size_t i = 0; i < ext.size(); ++i) {
        if (ascii_lower(path[offset + i]) != ascii_lower(ext[i])) {
            return false;
        }
    }
    return true;
}

void validate_trilingual_field(
    const ClassicModTrilingualText& text,
    std::string_view context,
    bool require_non_empty,
    std::vector<std::string>& errors) {
    const std::array<std::pair<std::string_view, std::string_view>, 3> langs{{
        {"en", text.en},
        {"ar", text.ar},
        {"ja", text.ja}
    }};
    for (const auto& [code, val] : langs) {
        if (val.size() > kMaxTextLength) {
            errors.push_back(std::string(context) + "." + std::string(code) + " exceeds maximum length");
        }
        if (!is_valid_utf8(val)) {
            errors.push_back(std::string(context) + "." + std::string(code) + " contains invalid UTF-8");
        }
        if (val.find('\0') != std::string::npos) {
            errors.push_back(std::string(context) + "." + std::string(code) + " contains embedded NUL");
        }
    }
    if (require_non_empty && !text.has_any()) {
        errors.push_back(std::string(context) + " must provide at least one non-empty language (en, ar, or ja)");
    }
}

void validate_player_entry(
    const ClassicPlayerMod& player,
    std::size_t index,
    std::vector<std::string>& errors) {
    const std::string prefix = "players[" + std::to_string(index) + "]";
    if (player.actor_id == 0u) {
        errors.push_back(prefix + ".actor_id must be in 1..255");
    }
    validate_trilingual_field(player.display_name, prefix + ".display_name", true, errors);
    if (player.base_guts == 0u || player.base_guts > kClassicModMaxBaseGuts) {
        errors.push_back(prefix + ".base_guts must be in 1..9999");
    }
    if (player.guts_per_level > kClassicModMaxGutsPerLevel) {
        errors.push_back(prefix + ".guts_per_level must be in 0..500");
    }
    if (player.growth_step_levels == 0u || player.growth_step_levels > kClassicModMaxGrowthStepLevels) {
        errors.push_back(prefix + ".growth_step_levels must be in 1..16");
    }

    const std::array<std::pair<std::string_view, std::uint16_t>, 10> base_stats{{
        {"dribble", player.dribble},
        {"pass", player.pass},
        {"shot", player.shot},
        {"tackle", player.tackle},
        {"block", player.block},
        {"intercept", player.intercept},
        {"speed", player.speed},
        {"punch", player.punch},
        {"catch", player.catch_stat},
        {"reaction", player.reaction}
    }};
    for (const auto& [name, value] : base_stats) {
        if (value > kClassicModMaxSkillStat) {
            errors.push_back(prefix + "." + std::string(name) + " must be in 0..255");
        }
    }

    const std::array<std::pair<std::string_view, std::uint16_t>, 10> growth_stats{{
        {"dribble_per_level", player.dribble_per_level},
        {"pass_per_level", player.pass_per_level},
        {"shot_per_level", player.shot_per_level},
        {"tackle_per_level", player.tackle_per_level},
        {"block_per_level", player.block_per_level},
        {"intercept_per_level", player.intercept_per_level},
        {"speed_per_level", player.speed_per_level},
        {"punch_per_level", player.punch_per_level},
        {"catch_per_level", player.catch_per_level},
        {"reaction_per_level", player.reaction_per_level}
    }};
    for (const auto& [name, value] : growth_stats) {
        if (value > kClassicModMaxSkillPerLevel) {
            errors.push_back(prefix + "." + std::string(name) + " must be in 0..64");
        }
    }

    if (!player.portrait_sprite_key.empty() && !is_safe_asset_key(player.portrait_sprite_key)) {
        errors.push_back(prefix + ".portrait_sprite_key is not a safe relative key");
    }
}

void validate_special_move_entry(
    const ClassicSpecialMoveMod& move,
    std::size_t index,
    std::vector<std::string>& errors) {
    const std::string prefix = "special_moves[" + std::to_string(index) + "]";
    if (move.move_id == 0u) {
        errors.push_back(prefix + ".move_id must be in 1..65535");
    }
    if (static_cast<std::uint8_t>(move.category) > static_cast<std::uint8_t>(ClassicMoveCategory::keeper_catch)) {
        errors.push_back(prefix + ".category is invalid");
    }
    validate_trilingual_field(move.move_name, prefix + ".move_name", true, errors);
    if (move.stamina_cost > kClassicModMaxMoveCost) {
        errors.push_back(prefix + ".stamina_cost must be in 0..9999");
    }
    if (move.base_power > kClassicModMaxMovePower) {
        errors.push_back(prefix + ".base_power must be in 0..9999");
    }
    if (move.blow_away_cap > kClassicModMaxBlowAwayCap) {
        errors.push_back(prefix + ".blow_away_cap must be in 0..11");
    }
    if ((move.ball_height_mask & kClassicBallHeightAny) == 0u ||
        (move.ball_height_mask & static_cast<std::uint8_t>(~kClassicBallHeightAny)) != 0u) {
        errors.push_back(prefix + ".ball_height_mask must be a non-empty subset of ground|low|high (1..7)");
    }
    if (move.required_actor_id.has_value() && *move.required_actor_id == 0u) {
        errors.push_back(prefix + ".required_actor_id must be in 1..255 when set");
    }
    if (move.required_partner_actor_ids.size() > kMaxComboPartners) {
        errors.push_back(prefix + ".required_partner_actor_ids exceeds 10 partners");
    }
    std::set<std::uint8_t> seen_partners;
    for (std::size_t p = 0; p < move.required_partner_actor_ids.size(); ++p) {
        const std::uint8_t pid = move.required_partner_actor_ids[p];
        if (pid == 0u) {
            errors.push_back(prefix + ".required_partner_actor_ids[" + std::to_string(p) + "] must be in 1..255");
            continue;
        }
        if (move.required_actor_id.has_value() && pid == *move.required_actor_id) {
            errors.push_back(prefix + ".required_partner_actor_ids cannot include required_actor_id");
        }
        if (!seen_partners.insert(pid).second) {
            errors.push_back(prefix + ".required_partner_actor_ids contains duplicate actor_id " + std::to_string(pid));
        }
    }
    if (!move.cutscene_id.empty() && !is_safe_asset_key(move.cutscene_id)) {
        errors.push_back(prefix + ".cutscene_id is not a safe relative key");
    }
    if (!move.sfx_id.empty() && !is_safe_asset_key(move.sfx_id)) {
        errors.push_back(prefix + ".sfx_id is not a safe relative key");
    }
}

void validate_team_entry(
    const ClassicTeamMod& team,
    std::size_t index,
    std::vector<std::string>& errors) {
    const std::string prefix = "teams[" + std::to_string(index) + "]";
    if (team.team_id > kClassicModMaxTeamId) {
        errors.push_back(prefix + ".team_id must be in 0..63");
    }
    validate_trilingual_field(team.team_name, prefix + ".team_name", true, errors);
    if (team.formation_id > kClassicModMaxFormationId) {
        errors.push_back(prefix + ".formation_id must be in 0..15");
    }
    if (team.ai_strategy_id > kClassicModMaxAiStrategyId) {
        errors.push_back(prefix + ".ai_strategy_id must be in 0..15");
    }

    std::set<std::uint8_t> lineup_actors;
    for (std::size_t slot = 0; slot < team.starting_actor_ids.size(); ++slot) {
        const std::uint8_t actor = team.starting_actor_ids[slot];
        if (actor == 0u) {
            errors.push_back(prefix + ".starting_actor_ids[" + std::to_string(slot) + "] must be in 1..255");
            continue;
        }
        if (!lineup_actors.insert(actor).second) {
            errors.push_back(
                prefix + ".starting_actor_ids has duplicate actor_id " + std::to_string(actor));
        }
    }

    if (team.bench_actor_ids.size() > kMaxBenchSize) {
        errors.push_back(prefix + ".bench_actor_ids exceeds maximum 12 substitutes");
    }
    std::set<std::uint8_t> bench_actors;
    for (std::size_t b = 0; b < team.bench_actor_ids.size(); ++b) {
        const std::uint8_t actor = team.bench_actor_ids[b];
        if (actor == 0u) {
            errors.push_back(prefix + ".bench_actor_ids[" + std::to_string(b) + "] must be in 1..255");
            continue;
        }
        if (lineup_actors.count(actor) != 0u) {
            errors.push_back(
                prefix + ".bench_actor_ids overlaps starting lineup on actor_id " + std::to_string(actor));
        }
        if (!bench_actors.insert(actor).second) {
            errors.push_back(
                prefix + ".bench_actor_ids has duplicate actor_id " + std::to_string(actor));
        }
    }
}

void validate_stage_entry(
    const ClassicStageOverride& stage,
    std::size_t index,
    std::vector<std::string>& errors) {
    const std::string prefix = "stage_overrides[" + std::to_string(index) + "]";
    if (stage.stage_index > kClassicModMaxStageIndex) {
        errors.push_back(prefix + ".stage_index must be in 0..33");
    }
    if (stage.opponent_team_id > kClassicModMaxTeamId) {
        errors.push_back(prefix + ".opponent_team_id must be in 0..63");
    }
    if (stage.half_length_ticks == 0u || stage.half_length_ticks > kClassicModMaxHalfLengthTicks) {
        errors.push_back(prefix + ".half_length_ticks must be in 1..3600");
    }
    if (static_cast<std::uint8_t>(stage.tie_policy) > static_cast<std::uint8_t>(ClassicModTiePolicy::allow_draw)) {
        errors.push_back(prefix + ".tie_policy is invalid");
    }
    if (!stage.bgm_track_id.empty() && !is_safe_asset_key(stage.bgm_track_id)) {
        errors.push_back(prefix + ".bgm_track_id is not a safe relative key");
    }
}

std::uint16_t compute_scaled_stat(
    std::uint16_t base_val,
    std::uint16_t per_level,
    std::uint8_t level,
    std::uint8_t step_levels,
    std::uint32_t cap) noexcept {
    const std::uint32_t gain = (static_cast<std::uint32_t>(level) * static_cast<std::uint32_t>(per_level)) /
                               static_cast<std::uint32_t>(step_levels);
    const std::uint32_t total = static_cast<std::uint32_t>(base_val) + gain;
    return static_cast<std::uint16_t>(std::min<std::uint32_t>(total, cap));
}

// ============================================================================
// CRC-32 (IEEE 802.3, reflected polynomial 0xEDB88320)
// ============================================================================

constexpr std::array<std::uint32_t, 256> make_crc32_table() noexcept {
    std::array<std::uint32_t, 256> table{};
    for (std::size_t i = 0; i < table.size(); ++i) {
        std::uint32_t c = static_cast<std::uint32_t>(i);
        for (int bit = 0; bit < 8; ++bit) {
            c = ((c & 1u) != 0u) ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
        }
        if (i < table.size()) {
            table[i] = c;
        }
    }
    return table;
}

constexpr std::array<std::uint32_t, 256> kCrc32Table = make_crc32_table();

class Crc32Hasher {
public:
    void write_u8(std::uint8_t v) noexcept {
        crc_ = kCrc32Table[(crc_ ^ v) & 0xFFu] ^ (crc_ >> 8u);
    }

    void write_u16(std::uint16_t v) noexcept {
        write_u8(static_cast<std::uint8_t>(v & 0xFFu));
        write_u8(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    }

    void write_u32(std::uint32_t v) noexcept {
        write_u8(static_cast<std::uint8_t>(v & 0xFFu));
        write_u8(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
        write_u8(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
        write_u8(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    }

    void write_bytes(std::string_view bytes) noexcept {
        write_u32(static_cast<std::uint32_t>(bytes.size()));
        for (const unsigned char b : bytes) {
            write_u8(b);
        }
    }

    void write_raw_literal(std::string_view bytes) noexcept {
        for (const unsigned char b : bytes) {
            write_u8(b);
        }
    }

    void write_trilingual(const ClassicModTrilingualText& text) noexcept {
        write_bytes(text.en);
        write_bytes(text.ar);
        write_bytes(text.ja);
    }

    std::uint32_t finish() const noexcept {
        return crc_ ^ 0xFFFFFFFFu;
    }

private:
    std::uint32_t crc_ = 0xFFFFFFFFu;
};

// ============================================================================
// Pure C++17 RFC 8259 JSON DOM Parser & Canonical Formatter
// ============================================================================

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::vector<std::pair<std::string, JsonValue>>;

struct JsonNumber {
    std::string raw{};
    bool is_negative = false;
    bool is_integer = true;
    std::uint64_t uint_val = 0;
    std::int64_t int_val = 0;
};

struct JsonValue {
    std::size_t line = 1;
    std::size_t column = 1;
    std::variant<std::nullptr_t, bool, JsonNumber, std::string, JsonArray, JsonObject> data{nullptr};
};

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : input_(input) {
        if (input_.size() >= 3u &&
            static_cast<unsigned char>(input_[0]) == 0xEFu &&
            static_cast<unsigned char>(input_[1]) == 0xBBu &&
            static_cast<unsigned char>(input_[2]) == 0xBFu) {
            pos_ = 3u;
        }
    }

    JsonValue parse_root() {
        skip_whitespace();
        if (eof()) {
            fail_here("Empty JSON document");
        }
        JsonValue root = parse_value(0u);
        skip_whitespace();
        if (!eof()) {
            fail_here("Unexpected trailing characters after root JSON value");
        }
        return root;
    }

private:
    bool eof() const noexcept {
        return pos_ >= input_.size();
    }

    char peek_byte() const noexcept {
        return input_[pos_];
    }

    [[noreturn]] void fail_at(std::size_t err_line, std::size_t err_col, const std::string& msg) const {
        throw ClassicModParseError(err_line, err_col, msg);
    }

    [[noreturn]] void fail_here(const std::string& msg) const {
        fail_at(line_, col_, msg);
    }

    void advance_ascii() noexcept {
        const char ch = input_[pos_++];
        if (ch == '\n') {
            ++line_;
            col_ = 1u;
        } else {
            ++col_;
        }
    }

    void skip_whitespace() noexcept {
        while (!eof() && is_ascii_whitespace(peek_byte())) {
            advance_ascii();
        }
    }

    std::uint16_t parse_hex4(std::size_t esc_line, std::size_t esc_col) {
        if (pos_ + 4u > input_.size()) {
            fail_at(esc_line, esc_col, "Truncated \\uXXXX escape sequence in JSON string");
        }
        std::uint16_t code = 0u;
        for (std::size_t i = 0; i < 4u; ++i) {
            const char ch = input_[pos_];
            std::uint16_t digit = 0u;
            if (ch >= '0' && ch <= '9') {
                digit = static_cast<std::uint16_t>(ch - '0');
            } else if (ch >= 'a' && ch <= 'f') {
                digit = static_cast<std::uint16_t>(10 + (ch - 'a'));
            } else if (ch >= 'A' && ch <= 'F') {
                digit = static_cast<std::uint16_t>(10 + (ch - 'A'));
            } else {
                fail_here("Invalid hex digit in \\uXXXX escape sequence");
            }
            code = static_cast<std::uint16_t>((code << 4u) | digit);
            advance_ascii();
        }
        return code;
    }

    static void append_utf8_codepoint(std::uint32_t cp, std::string& out) {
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

    void consume_utf8_char_into(std::string& out) {
        const unsigned char b0 = static_cast<unsigned char>(input_[pos_]);
        if (b0 <= 0x7Fu) {
            out.push_back(static_cast<char>(b0));
            advance_ascii();
            return;
        }
        const std::size_t char_line = line_;
        const std::size_t char_col = col_;
        std::size_t seq_len = 0u;
        if (b0 >= 0xC2u && b0 <= 0xDFu) {
            seq_len = 2u;
        } else if (b0 >= 0xE0u && b0 <= 0xEFu) {
            seq_len = 3u;
        } else if (b0 >= 0xF0u && b0 <= 0xF4u) {
            seq_len = 4u;
        } else {
            fail_at(char_line, char_col, "Invalid UTF-8 lead byte in JSON string");
        }
        if (pos_ + seq_len > input_.size()) {
            fail_at(char_line, char_col, "Truncated UTF-8 sequence in JSON string");
        }
        const std::string_view slice = input_.substr(pos_, seq_len);
        if (!is_valid_utf8(slice)) {
            fail_at(char_line, char_col, "Malformed UTF-8 sequence in JSON string");
        }
        out.append(slice);
        pos_ += seq_len;
        ++col_;
    }

    std::string parse_string() {
        const std::size_t start_line = line_;
        const std::size_t start_col = col_;
        if (eof() || peek_byte() != '"') {
            fail_here("Expected '\"'");
        }
        advance_ascii();
        std::string out;
        while (!eof()) {
            const unsigned char ch = static_cast<unsigned char>(peek_byte());
            if (ch == '"') {
                advance_ascii();
                return out;
            }
            if (ch < 0x20u) {
                fail_here("Unescaped control character in JSON string");
            }
            if (ch == '\\') {
                const std::size_t esc_line = line_;
                const std::size_t esc_col = col_;
                advance_ascii();
                if (eof()) {
                    fail_at(esc_line, esc_col, "Unterminated escape sequence in JSON string");
                }
                const char esc = peek_byte();
                advance_ascii();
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
                    const std::uint16_t unit1 = parse_hex4(esc_line, esc_col);
                    if (unit1 >= 0xDC00u && unit1 <= 0xDFFFu) {
                        fail_at(esc_line, esc_col, "Unpaired low UTF-16 surrogate in JSON string");
                    }
                    if (unit1 >= 0xD800u && unit1 <= 0xDBFFu) {
                        if (pos_ + 2u > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1u] != 'u') {
                            fail_at(esc_line, esc_col, "High UTF-16 surrogate must be followed by low surrogate");
                        }
                        advance_ascii();
                        advance_ascii();
                        const std::uint16_t unit2 = parse_hex4(esc_line, esc_col);
                        if (unit2 < 0xDC00u || unit2 > 0xDFFFu) {
                            fail_at(esc_line, esc_col, "Invalid low UTF-16 surrogate in JSON string");
                        }
                        const std::uint32_t cp =
                            0x10000u +
                            ((static_cast<std::uint32_t>(unit1 - 0xD800u) << 10u) |
                             static_cast<std::uint32_t>(unit2 - 0xDC00u));
                        append_utf8_codepoint(cp, out);
                    } else {
                        append_utf8_codepoint(unit1, out);
                    }
                    break;
                }
                default:
                    fail_at(esc_line, esc_col, std::string("Unsupported JSON escape sequence \\") + esc);
                }
                continue;
            }
            consume_utf8_char_into(out);
        }
        fail_at(start_line, start_col, "Unterminated JSON string");
    }

    JsonNumber parse_number() {
        const std::size_t start_pos = pos_;
        const std::size_t start_line = line_;
        const std::size_t start_col = col_;
        JsonNumber num{};
        if (!eof() && peek_byte() == '-') {
            num.is_negative = true;
            advance_ascii();
        }
        if (eof()) {
            fail_at(start_line, start_col, "Invalid JSON number");
        }
        if (peek_byte() == '0') {
            advance_ascii();
            if (!eof() && peek_byte() >= '0' && peek_byte() <= '9') {
                fail_here("Leading zeros are not permitted in JSON numbers");
            }
        } else if (peek_byte() >= '1' && peek_byte() <= '9') {
            while (!eof() && peek_byte() >= '0' && peek_byte() <= '9') {
                advance_ascii();
            }
        } else {
            fail_at(start_line, start_col, "Invalid JSON number");
        }

        if (!eof() && peek_byte() == '.') {
            num.is_integer = false;
            advance_ascii();
            if (eof() || peek_byte() < '0' || peek_byte() > '9') {
                fail_here("Decimal point in JSON number must be followed by digits");
            }
            while (!eof() && peek_byte() >= '0' && peek_byte() <= '9') {
                advance_ascii();
            }
        }
        if (!eof() && (peek_byte() == 'e' || peek_byte() == 'E')) {
            num.is_integer = false;
            advance_ascii();
            if (!eof() && (peek_byte() == '+' || peek_byte() == '-')) {
                advance_ascii();
            }
            if (eof() || peek_byte() < '0' || peek_byte() > '9') {
                fail_here("Exponent in JSON number must be followed by digits");
            }
            while (!eof() && peek_byte() >= '0' && peek_byte() <= '9') {
                advance_ascii();
            }
        }

        num.raw.assign(input_.substr(start_pos, pos_ - start_pos));
        if (num.is_integer) {
            if (num.is_negative) {
                std::int64_t parsed = 0;
                const auto res = std::from_chars(num.raw.data(), num.raw.data() + num.raw.size(), parsed);
                if (res.ec != std::errc{} || res.ptr != num.raw.data() + num.raw.size()) {
                    fail_at(start_line, start_col, "Signed 64-bit integer overflow in JSON number");
                }
                num.int_val = parsed;
            } else {
                std::uint64_t parsed = 0;
                const auto res = std::from_chars(num.raw.data(), num.raw.data() + num.raw.size(), parsed);
                if (res.ec != std::errc{} || res.ptr != num.raw.data() + num.raw.size()) {
                    fail_at(start_line, start_col, "Unsigned 64-bit integer overflow in JSON number");
                }
                num.uint_val = parsed;
                if (parsed <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                    num.int_val = static_cast<std::int64_t>(parsed);
                }
            }
        }
        return num;
    }

    void consume_literal(std::string_view expected) {
        const std::size_t start_line = line_;
        const std::size_t start_col = col_;
        if (pos_ + expected.size() > input_.size() || input_.substr(pos_, expected.size()) != expected) {
            fail_at(start_line, start_col, std::string("Invalid JSON token; expected ") + std::string(expected));
        }
        for (std::size_t i = 0; i < expected.size(); ++i) {
            advance_ascii();
        }
    }

    JsonValue parse_value(std::size_t depth) {
        if (depth >= kMaxJsonNestingDepth) {
            fail_here("JSON nesting depth exceeds limit (64)");
        }
        skip_whitespace();
        if (eof()) {
            fail_here("Unexpected end of JSON input while reading value");
        }

        JsonValue val{};
        val.line = line_;
        val.column = col_;
        const char ch = peek_byte();
        if (ch == '"') {
            val.data = parse_string();
            return val;
        }
        if (ch == '{') {
            advance_ascii();
            JsonObject obj;
            std::unordered_set<std::string> seen_keys;
            skip_whitespace();
            if (!eof() && peek_byte() == '}') {
                advance_ascii();
                val.data = std::move(obj);
                return val;
            }
            while (true) {
                skip_whitespace();
                if (eof() || peek_byte() != '"') {
                    fail_here("Expected quoted object key in JSON object");
                }
                const std::size_t key_line = line_;
                const std::size_t key_col = col_;
                std::string key = parse_string();
                if (!seen_keys.insert(key).second) {
                    fail_at(key_line, key_col, "Duplicate JSON object key \"" + key + "\"");
                }
                skip_whitespace();
                if (eof() || peek_byte() != ':') {
                    fail_here("Expected ':' after JSON object key");
                }
                advance_ascii();
                JsonValue elem = parse_value(depth + 1u);
                obj.emplace_back(std::move(key), std::move(elem));
                skip_whitespace();
                if (eof()) {
                    fail_here("Unterminated JSON object");
                }
                if (peek_byte() == '}') {
                    advance_ascii();
                    break;
                }
                if (peek_byte() != ',') {
                    fail_here("Expected ',' or '}' in JSON object");
                }
                advance_ascii();
                skip_whitespace();
                if (!eof() && peek_byte() == '}') {
                    fail_here("Trailing comma is not allowed in JSON object");
                }
            }
            val.data = std::move(obj);
            return val;
        }
        if (ch == '[') {
            advance_ascii();
            JsonArray arr;
            skip_whitespace();
            if (!eof() && peek_byte() == ']') {
                advance_ascii();
                val.data = std::move(arr);
                return val;
            }
            while (true) {
                arr.push_back(parse_value(depth + 1u));
                skip_whitespace();
                if (eof()) {
                    fail_here("Unterminated JSON array");
                }
                if (peek_byte() == ']') {
                    advance_ascii();
                    break;
                }
                if (peek_byte() != ',') {
                    fail_here("Expected ',' or ']' in JSON array");
                }
                advance_ascii();
                skip_whitespace();
                if (!eof() && peek_byte() == ']') {
                    fail_here("Trailing comma is not allowed in JSON array");
                }
            }
            val.data = std::move(arr);
            return val;
        }
        if (ch == 't') {
            consume_literal("true");
            val.data = true;
            return val;
        }
        if (ch == 'f') {
            consume_literal("false");
            val.data = false;
            return val;
        }
        if (ch == 'n') {
            consume_literal("null");
            val.data = nullptr;
            return val;
        }
        if (ch == '-' || (ch >= '0' && ch <= '9')) {
            val.data = parse_number();
            return val;
        }
        fail_here(std::string("Unexpected character '") + ch + "' in JSON");
    }

    std::string_view input_;
    std::size_t pos_ = 0u;
    std::size_t line_ = 1u;
    std::size_t col_ = 1u;
};

const JsonObject& as_object(const JsonValue& v, std::string_view ctx) {
    if (!std::holds_alternative<JsonObject>(v.data)) {
        throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must be a JSON object");
    }
    return std::get<JsonObject>(v.data);
}

const JsonArray& as_array(const JsonValue& v, std::string_view ctx) {
    if (!std::holds_alternative<JsonArray>(v.data)) {
        throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must be a JSON array");
    }
    return std::get<JsonArray>(v.data);
}

const std::string& as_string(const JsonValue& v, std::string_view ctx) {
    if (!std::holds_alternative<std::string>(v.data)) {
        throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must be a JSON string");
    }
    return std::get<std::string>(v.data);
}

std::uint64_t as_uint_bounded(const JsonValue& v, std::uint64_t min_v, std::uint64_t max_v, std::string_view ctx) {
    if (!std::holds_alternative<JsonNumber>(v.data)) {
        throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must be an integer");
    }
    const auto& num = std::get<JsonNumber>(v.data);
    if (!num.is_integer || num.is_negative) {
        throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must be a non-negative integer");
    }
    if (num.uint_val < min_v || num.uint_val > max_v) {
        throw ClassicModParseError(
            v.line,
            v.column,
            std::string(ctx) + " must be in " + std::to_string(min_v) + ".." + std::to_string(max_v));
    }
    return num.uint_val;
}

std::uint8_t as_u8(const JsonValue& v, std::uint64_t min_v, std::uint64_t max_v, std::string_view ctx) {
    return static_cast<std::uint8_t>(as_uint_bounded(v, min_v, max_v, ctx));
}

std::uint16_t as_u16(const JsonValue& v, std::uint64_t min_v, std::uint64_t max_v, std::string_view ctx) {
    return static_cast<std::uint16_t>(as_uint_bounded(v, min_v, max_v, ctx));
}

std::uint32_t as_u32(const JsonValue& v, std::uint64_t min_v, std::uint64_t max_v, std::string_view ctx) {
    return static_cast<std::uint32_t>(as_uint_bounded(v, min_v, max_v, ctx));
}

ClassicModTrilingualText decode_trilingual(const JsonValue& v, std::string_view ctx) {
    const auto& obj = as_object(v, ctx);
    ClassicModTrilingualText out{};
    for (const auto& [k, val] : obj) {
        if (k == "en") {
            out.en = as_string(val, std::string(ctx) + ".en");
        } else if (k == "ar") {
            out.ar = as_string(val, std::string(ctx) + ".ar");
        } else if (k == "ja") {
            out.ja = as_string(val, std::string(ctx) + ".ja");
        } else {
            throw ClassicModParseError(val.line, val.column, "Unknown trilingual key \"" + k + "\"");
        }
    }
    return out;
}

int hex_nibble(char ch) noexcept {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

ClassicModRgbColor decode_rgb(const JsonValue& v, std::string_view ctx) {
    if (std::holds_alternative<JsonObject>(v.data)) {
        const auto& obj = std::get<JsonObject>(v.data);
        bool has_r = false;
        bool has_g = false;
        bool has_b = false;
        ClassicModRgbColor color{};
        for (const auto& [k, val] : obj) {
            if (k == "r") {
                color.r = as_u8(val, 0u, 255u, std::string(ctx) + ".r");
                has_r = true;
            } else if (k == "g") {
                color.g = as_u8(val, 0u, 255u, std::string(ctx) + ".g");
                has_g = true;
            } else if (k == "b") {
                color.b = as_u8(val, 0u, 255u, std::string(ctx) + ".b");
                has_b = true;
            } else {
                throw ClassicModParseError(val.line, val.column, "Unknown RGB field \"" + k + "\"");
            }
        }
        if (!has_r || !has_g || !has_b) {
            throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must contain r, g, and b");
        }
        return color;
    }
    if (std::holds_alternative<JsonArray>(v.data)) {
        const auto& arr = std::get<JsonArray>(v.data);
        if (arr.size() != 3u) {
            throw ClassicModParseError(v.line, v.column, std::string(ctx) + " array must have 3 elements [r, g, b]");
        }
        return {
            as_u8(arr[0], 0u, 255u, std::string(ctx) + "[0]"),
            as_u8(arr[1], 0u, 255u, std::string(ctx) + "[1]"),
            as_u8(arr[2], 0u, 255u, std::string(ctx) + "[2]")
        };
    }
    if (std::holds_alternative<std::string>(v.data)) {
        const auto& hex = std::get<std::string>(v.data);
        if (hex.size() != 7u || hex[0] != '#') {
            throw ClassicModParseError(v.line, v.column, std::string(ctx) + " hex string must be #RRGGBB");
        }
        const int r1 = hex_nibble(hex[1]);
        const int r2 = hex_nibble(hex[2]);
        const int g1 = hex_nibble(hex[3]);
        const int g2 = hex_nibble(hex[4]);
        const int b1 = hex_nibble(hex[5]);
        const int b2 = hex_nibble(hex[6]);
        if (r1 < 0 || r2 < 0 || g1 < 0 || g2 < 0 || b1 < 0 || b2 < 0) {
            throw ClassicModParseError(v.line, v.column, std::string(ctx) + " contains invalid hex RGB digits");
        }
        return {
            static_cast<std::uint8_t>((r1 << 4) | r2),
            static_cast<std::uint8_t>((g1 << 4) | g2),
            static_cast<std::uint8_t>((b1 << 4) | b2)
        };
    }
    throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must be RGB object, [r,g,b], or #RRGGBB");
}

std::uint8_t decode_ball_height_token(std::string_view token, std::size_t line, std::size_t col) {
    if (token == "ground") return kClassicBallHeightGround;
    if (token == "low") return kClassicBallHeightLow;
    if (token == "high") return kClassicBallHeightHigh;
    if (token == "any" || token == "all") return kClassicBallHeightAny;
    throw ClassicModParseError(line, col, "Unknown ball_height_mask token \"" + std::string(token) + "\"");
}

std::uint8_t decode_ball_height_mask(const JsonValue& v, std::string_view ctx) {
    if (std::holds_alternative<JsonArray>(v.data)) {
        const auto& arr = std::get<JsonArray>(v.data);
        if (arr.empty()) {
            throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must not be empty");
        }
        std::uint8_t mask = 0u;
        for (std::size_t i = 0; i < arr.size(); ++i) {
            const auto& tok = as_string(arr[i], std::string(ctx) + "[" + std::to_string(i) + "]");
            const std::uint8_t bit = decode_ball_height_token(tok, arr[i].line, arr[i].column);
            if ((mask & bit) != 0u) {
                throw ClassicModParseError(arr[i].line, arr[i].column, "Duplicate ball_height_mask entry \"" + tok + "\"");
            }
            mask = static_cast<std::uint8_t>(mask | bit);
        }
        return mask;
    }
    if (std::holds_alternative<std::string>(v.data)) {
        const auto& text = std::get<std::string>(v.data);
        if (text.empty()) {
            throw ClassicModParseError(v.line, v.column, std::string(ctx) + " must not be empty");
        }
        std::uint8_t mask = 0u;
        std::size_t start = 0u;
        while (start <= text.size()) {
            const std::size_t bar = text.find('|', start);
            const std::size_t end = (bar == std::string::npos) ? text.size() : bar;
            const std::string_view part = std::string_view(text).substr(start, end - start);
            if (part.empty()) {
                throw ClassicModParseError(v.line, v.column, std::string(ctx) + " has empty mask segment");
            }
            mask = static_cast<std::uint8_t>(mask | decode_ball_height_token(part, v.line, v.column));
            if (bar == std::string::npos) break;
            start = bar + 1u;
        }
        return mask;
    }
    if (std::holds_alternative<JsonNumber>(v.data)) {
        return as_u8(v, 1u, 7u, ctx);
    }
    throw ClassicModParseError(
        v.line,
        v.column,
        std::string(ctx) + " must be array [\"ground\"|\"low\"|\"high\"], string, or mask 1..7");
}

ClassicPlayerMod decode_player(const JsonValue& v, std::size_t index) {
    const std::string ctx = "players[" + std::to_string(index) + "]";
    const auto& obj = as_object(v, ctx);
    ClassicPlayerMod p{};
    bool has_actor_id = false;
    bool has_display_name = false;
    bool has_base_guts = false;

    for (const auto& [k, val] : obj) {
        if (k == "actor_id") {
            p.actor_id = as_u8(val, 1u, 255u, ctx + ".actor_id");
            has_actor_id = true;
        } else if (k == "display_name") {
            p.display_name = decode_trilingual(val, ctx + ".display_name");
            has_display_name = true;
        } else if (k == "player_type_flags") {
            p.player_type_flags = as_u32(val, 0u, std::numeric_limits<std::uint32_t>::max(), ctx + ".player_type_flags");
        } else if (k == "base_guts") {
            p.base_guts = as_u16(val, 1u, kClassicModMaxBaseGuts, ctx + ".base_guts");
            has_base_guts = true;
        } else if (k == "guts_per_level") {
            p.guts_per_level = as_u16(val, 0u, kClassicModMaxGutsPerLevel, ctx + ".guts_per_level");
        } else if (k == "dribble") {
            p.dribble = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".dribble");
        } else if (k == "pass") {
            p.pass = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".pass");
        } else if (k == "shot") {
            p.shot = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".shot");
        } else if (k == "tackle") {
            p.tackle = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".tackle");
        } else if (k == "block") {
            p.block = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".block");
        } else if (k == "intercept") {
            p.intercept = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".intercept");
        } else if (k == "speed") {
            p.speed = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".speed");
        } else if (k == "punch") {
            p.punch = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".punch");
        } else if (k == "catch") {
            p.catch_stat = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".catch");
        } else if (k == "reaction") {
            p.reaction = as_u16(val, 0u, kClassicModMaxSkillStat, ctx + ".reaction");
        } else if (k == "dribble_per_level") {
            p.dribble_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".dribble_per_level");
        } else if (k == "pass_per_level") {
            p.pass_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".pass_per_level");
        } else if (k == "shot_per_level") {
            p.shot_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".shot_per_level");
        } else if (k == "tackle_per_level") {
            p.tackle_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".tackle_per_level");
        } else if (k == "block_per_level") {
            p.block_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".block_per_level");
        } else if (k == "intercept_per_level") {
            p.intercept_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".intercept_per_level");
        } else if (k == "speed_per_level") {
            p.speed_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".speed_per_level");
        } else if (k == "punch_per_level") {
            p.punch_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".punch_per_level");
        } else if (k == "catch_per_level") {
            p.catch_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".catch_per_level");
        } else if (k == "reaction_per_level") {
            p.reaction_per_level = as_u16(val, 0u, kClassicModMaxSkillPerLevel, ctx + ".reaction_per_level");
        } else if (k == "growth_step_levels") {
            p.growth_step_levels = as_u8(val, 1u, kClassicModMaxGrowthStepLevels, ctx + ".growth_step_levels");
        } else if (k == "portrait_sprite_key") {
            p.portrait_sprite_key = as_string(val, ctx + ".portrait_sprite_key");
        } else {
            throw ClassicModParseError(val.line, val.column, "Unknown player field \"" + k + "\"");
        }
    }

    if (!has_actor_id) {
        throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"actor_id\"");
    }
    if (!has_display_name) {
        throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"display_name\"");
    }
    if (!has_base_guts) {
        throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"base_guts\"");
    }
    return p;
}

ClassicSpecialMoveMod decode_special_move(const JsonValue& v, std::size_t index) {
    const std::string ctx = "special_moves[" + std::to_string(index) + "]";
    const auto& obj = as_object(v, ctx);
    ClassicSpecialMoveMod m{};
    bool has_move_id = false;
    bool has_category = false;
    bool has_name = false;
    bool has_cost = false;
    bool has_power = false;
    bool has_mask = false;

    for (const auto& [k, val] : obj) {
        if (k == "move_id") {
            m.move_id = as_u16(val, 1u, 65535u, ctx + ".move_id");
            has_move_id = true;
        } else if (k == "category") {
            const auto& cat_str = as_string(val, ctx + ".category");
            const auto parsed_cat = parse_classic_move_category(cat_str);
            if (!parsed_cat.has_value()) {
                throw ClassicModParseError(val.line, val.column, "Unknown move category \"" + cat_str + "\"");
            }
            m.category = *parsed_cat;
            has_category = true;
        } else if (k == "move_name") {
            m.move_name = decode_trilingual(val, ctx + ".move_name");
            has_name = true;
        } else if (k == "stamina_cost") {
            m.stamina_cost = as_u16(val, 0u, kClassicModMaxMoveCost, ctx + ".stamina_cost");
            has_cost = true;
        } else if (k == "base_power") {
            m.base_power = as_u16(val, 0u, kClassicModMaxMovePower, ctx + ".base_power");
            has_power = true;
        } else if (k == "blow_away_cap") {
            m.blow_away_cap = as_u8(val, 0u, kClassicModMaxBlowAwayCap, ctx + ".blow_away_cap");
        } else if (k == "ball_height_mask") {
            m.ball_height_mask = decode_ball_height_mask(val, ctx + ".ball_height_mask");
            has_mask = true;
        } else if (k == "required_actor_id") {
            if (std::holds_alternative<std::nullptr_t>(val.data)) {
                m.required_actor_id = std::nullopt;
            } else {
                m.required_actor_id = as_u8(val, 1u, 255u, ctx + ".required_actor_id");
            }
        } else if (k == "required_partner_actor_ids") {
            const auto& arr = as_array(val, ctx + ".required_partner_actor_ids");
            m.required_partner_actor_ids.reserve(arr.size());
            for (std::size_t i = 0; i < arr.size(); ++i) {
                m.required_partner_actor_ids.push_back(
                    as_u8(arr[i], 1u, 255u, ctx + ".required_partner_actor_ids[" + std::to_string(i) + "]"));
            }
        } else if (k == "cutscene_id") {
            m.cutscene_id = as_string(val, ctx + ".cutscene_id");
        } else if (k == "sfx_id") {
            m.sfx_id = as_string(val, ctx + ".sfx_id");
        } else {
            throw ClassicModParseError(val.line, val.column, "Unknown special move field \"" + k + "\"");
        }
    }

    if (!has_move_id) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"move_id\"");
    if (!has_category) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"category\"");
    if (!has_name) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"move_name\"");
    if (!has_cost) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"stamina_cost\"");
    if (!has_power) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"base_power\"");
    if (!has_mask) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"ball_height_mask\"");
    return m;
}

ClassicTeamMod decode_team(const JsonValue& v, std::size_t index) {
    const std::string ctx = "teams[" + std::to_string(index) + "]";
    const auto& obj = as_object(v, ctx);
    ClassicTeamMod t{};
    bool has_team_id = false;
    bool has_name = false;
    bool has_starters = false;

    for (const auto& [k, val] : obj) {
        if (k == "team_id") {
            t.team_id = as_u8(val, 0u, kClassicModMaxTeamId, ctx + ".team_id");
            has_team_id = true;
        } else if (k == "team_name") {
            t.team_name = decode_trilingual(val, ctx + ".team_name");
            has_name = true;
        } else if (k == "formation_id") {
            t.formation_id = as_u8(val, 0u, kClassicModMaxFormationId, ctx + ".formation_id");
        } else if (k == "ai_strategy_id") {
            t.ai_strategy_id = as_u8(val, 0u, kClassicModMaxAiStrategyId, ctx + ".ai_strategy_id");
        } else if (k == "starting_actor_ids") {
            const auto& arr = as_array(val, ctx + ".starting_actor_ids");
            if (arr.size() != 11u) {
                throw ClassicModParseError(
                    val.line,
                    val.column,
                    ctx + ".starting_actor_ids must contain exactly 11 actor IDs (1 GK + 10 outfield)");
            }
            for (std::size_t slot = 0; slot < 11u; ++slot) {
                t.starting_actor_ids[slot] =
                    as_u8(arr[slot], 1u, 255u, ctx + ".starting_actor_ids[" + std::to_string(slot) + "]");
            }
            has_starters = true;
        } else if (k == "bench_actor_ids") {
            const auto& arr = as_array(val, ctx + ".bench_actor_ids");
            t.bench_actor_ids.reserve(arr.size());
            for (std::size_t b = 0; b < arr.size(); ++b) {
                t.bench_actor_ids.push_back(
                    as_u8(arr[b], 1u, 255u, ctx + ".bench_actor_ids[" + std::to_string(b) + "]"));
            }
        } else if (k == "primary_rgb") {
            t.primary_rgb = decode_rgb(val, ctx + ".primary_rgb");
        } else if (k == "secondary_rgb") {
            t.secondary_rgb = decode_rgb(val, ctx + ".secondary_rgb");
        } else {
            throw ClassicModParseError(val.line, val.column, "Unknown team field \"" + k + "\"");
        }
    }

    if (!has_team_id) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"team_id\"");
    if (!has_name) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"team_name\"");
    if (!has_starters) {
        throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"starting_actor_ids\"");
    }
    return t;
}

ClassicStageOverride decode_stage(const JsonValue& v, std::size_t index) {
    const std::string ctx = "stage_overrides[" + std::to_string(index) + "]";
    const auto& obj = as_object(v, ctx);
    ClassicStageOverride s{};
    bool has_stage_idx = false;
    bool has_opp = false;
    bool has_half_ticks = false;

    for (const auto& [k, val] : obj) {
        if (k == "stage_index") {
            s.stage_index = as_u8(val, 0u, kClassicModMaxStageIndex, ctx + ".stage_index");
            has_stage_idx = true;
        } else if (k == "opponent_team_id") {
            s.opponent_team_id = as_u8(val, 0u, kClassicModMaxTeamId, ctx + ".opponent_team_id");
            has_opp = true;
        } else if (k == "half_length_ticks") {
            s.half_length_ticks = as_u16(val, 1u, kClassicModMaxHalfLengthTicks, ctx + ".half_length_ticks");
            has_half_ticks = true;
        } else if (k == "tie_policy") {
            const auto& tp = as_string(val, ctx + ".tie_policy");
            const auto parsed_tp = parse_classic_mod_tie_policy(tp);
            if (!parsed_tp.has_value()) {
                throw ClassicModParseError(val.line, val.column, "Unknown tie_policy \"" + tp + "\"");
            }
            s.tie_policy = *parsed_tp;
        } else if (k == "bgm_track_id") {
            s.bgm_track_id = as_string(val, ctx + ".bgm_track_id");
        } else {
            throw ClassicModParseError(val.line, val.column, "Unknown stage override field \"" + k + "\"");
        }
    }

    if (!has_stage_idx) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"stage_index\"");
    if (!has_opp) throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"opponent_team_id\"");
    if (!has_half_ticks) {
        throw ClassicModParseError(v.line, v.column, ctx + " is missing required \"half_length_ticks\"");
    }
    return s;
}

std::map<std::string, std::string> decode_asset_map(const JsonValue& v, std::string_view ctx) {
    const auto& obj = as_object(v, ctx);
    std::map<std::string, std::string> result;
    for (const auto& [k, val] : obj) {
        const auto& path_str = as_string(val, std::string(ctx) + "." + k);
        result.emplace(k, path_str);
    }
    return result;
}

ClassicAssetPackBindings decode_assets(const JsonValue& v) {
    const auto& obj = as_object(v, "assets");
    ClassicAssetPackBindings assets{};
    for (const auto& [k, val] : obj) {
        if (k == "sprite_sheets") {
            assets.sprite_sheets = decode_asset_map(val, "assets.sprite_sheets");
        } else if (k == "audio_tracks") {
            assets.audio_tracks = decode_asset_map(val, "assets.audio_tracks");
        } else if (k == "scene_files") {
            assets.scene_files = decode_asset_map(val, "assets.scene_files");
        } else {
            throw ClassicModParseError(val.line, val.column, "Unknown assets section \"" + k + "\"");
        }
    }
    return assets;
}

class JsonWriter {
public:
    explicit JsonWriter(int indent)
        : indent_size_(indent <= 0 ? 0 : std::min(indent, 16)) {}

    void append_escaped_string(std::string_view s) {
        out_.push_back('"');
        for (const unsigned char ch : s) {
            switch (ch) {
            case '"': out_.append("\\\""); break;
            case '\\': out_.append("\\\\"); break;
            case '\b': out_.append("\\b"); break;
            case '\f': out_.append("\\f"); break;
            case '\n': out_.append("\\n"); break;
            case '\r': out_.append("\\r"); break;
            case '\t': out_.append("\\t"); break;
            default:
                if (ch < 0x20u) {
                    static constexpr char kHex[] = "0123456789abcdef";
                    out_.append("\\u00");
                    out_.push_back(kHex[(ch >> 4u) & 0x0Fu]);
                    out_.push_back(kHex[ch & 0x0Fu]);
                } else {
                    out_.push_back(static_cast<char>(ch));
                }
                break;
            }
        }
        out_.push_back('"');
    }

    void begin_object() {
        out_.push_back('{');
        ++depth_;
    }

    void end_object(bool has_entries) {
        --depth_;
        if (has_entries && indent_size_ > 0) {
            out_.push_back('\n');
            append_indent();
        }
        out_.push_back('}');
    }

    void begin_array() {
        out_.push_back('[');
        ++depth_;
    }

    void end_array(bool has_entries) {
        --depth_;
        if (has_entries && indent_size_ > 0) {
            out_.push_back('\n');
            append_indent();
        }
        out_.push_back(']');
    }

    void begin_key(std::string_view key, bool first) {
        if (!first) {
            out_.push_back(',');
        }
        if (indent_size_ > 0) {
            out_.push_back('\n');
            append_indent();
        }
        append_escaped_string(key);
        out_.push_back(':');
        if (indent_size_ > 0) {
            out_.push_back(' ');
        }
    }

    void begin_elem(bool first) {
        if (!first) {
            out_.push_back(',');
        }
        if (indent_size_ > 0) {
            out_.push_back('\n');
            append_indent();
        }
    }

    void write_uint(std::uint64_t val) {
        out_.append(std::to_string(val));
    }

    void write_null() {
        out_.append("null");
    }

    void write_trilingual_inline(const ClassicModTrilingualText& text) {
        begin_object();
        begin_key("en", true);
        append_escaped_string(text.en);
        begin_key("ar", false);
        append_escaped_string(text.ar);
        begin_key("ja", false);
        append_escaped_string(text.ja);
        end_object(true);
    }

    void write_rgb(const ClassicModRgbColor& c) {
        begin_object();
        begin_key("r", true);
        write_uint(c.r);
        begin_key("g", false);
        write_uint(c.g);
        begin_key("b", false);
        write_uint(c.b);
        end_object(true);
    }

    void write_asset_map(const std::map<std::string, std::string>& entries) {
        begin_object();
        bool first = true;
        for (const auto& [k, v] : entries) {
            begin_key(k, first);
            first = false;
            append_escaped_string(v);
        }
        end_object(!entries.empty());
    }

    std::string take() {
        return std::move(out_);
    }

private:
    void append_indent() {
        out_.append(static_cast<std::size_t>(depth_) * static_cast<std::size_t>(indent_size_), ' ');
    }

    int indent_size_ = 2;
    int depth_ = 0;
    std::string out_{};
};

} // namespace

// ============================================================================
// Enum Conversions & Value Types
// ============================================================================

std::string_view to_string(ClassicModTargetMode mode) noexcept {
    switch (mode) {
    case ClassicModTargetMode::classic_override: return "classic_override";
    case ClassicModTargetMode::rebirth_mod: return "rebirth_mod";
    }
    return "classic_override";
}

std::optional<ClassicModTargetMode> parse_classic_mod_target_mode(std::string_view text) noexcept {
    if (text == "classic_override") return ClassicModTargetMode::classic_override;
    if (text == "rebirth_mod") return ClassicModTargetMode::rebirth_mod;
    return std::nullopt;
}

std::string_view to_string(ClassicMoveCategory category) noexcept {
    switch (category) {
    case ClassicMoveCategory::shot: return "shot";
    case ClassicMoveCategory::pass: return "pass";
    case ClassicMoveCategory::dribble: return "dribble";
    case ClassicMoveCategory::one_two: return "one_two";
    case ClassicMoveCategory::tackle: return "tackle";
    case ClassicMoveCategory::block: return "block";
    case ClassicMoveCategory::intercept: return "intercept";
    case ClassicMoveCategory::keeper_punch: return "keeper_punch";
    case ClassicMoveCategory::keeper_catch: return "keeper_catch";
    }
    return "shot";
}

std::optional<ClassicMoveCategory> parse_classic_move_category(std::string_view text) noexcept {
    if (text == "shot") return ClassicMoveCategory::shot;
    if (text == "pass") return ClassicMoveCategory::pass;
    if (text == "dribble") return ClassicMoveCategory::dribble;
    if (text == "one_two") return ClassicMoveCategory::one_two;
    if (text == "tackle") return ClassicMoveCategory::tackle;
    if (text == "block") return ClassicMoveCategory::block;
    if (text == "intercept") return ClassicMoveCategory::intercept;
    if (text == "keeper_punch") return ClassicMoveCategory::keeper_punch;
    if (text == "keeper_catch") return ClassicMoveCategory::keeper_catch;
    return std::nullopt;
}

std::string_view to_string(ClassicModTiePolicy policy) noexcept {
    switch (policy) {
    case ClassicModTiePolicy::extra_time_and_penalties: return "extra_time_and_penalties";
    case ClassicModTiePolicy::penalties_immediately: return "penalties_immediately";
    case ClassicModTiePolicy::allow_draw: return "allow_draw";
    }
    return "extra_time_and_penalties";
}

std::optional<ClassicModTiePolicy> parse_classic_mod_tie_policy(std::string_view text) noexcept {
    if (text == "extra_time_and_penalties") return ClassicModTiePolicy::extra_time_and_penalties;
    if (text == "penalties_immediately") return ClassicModTiePolicy::penalties_immediately;
    if (text == "allow_draw") return ClassicModTiePolicy::allow_draw;
    return std::nullopt;
}

bool ClassicModTrilingualText::has_any() const noexcept {
    return !en.empty() || !ar.empty() || !ja.empty();
}

std::string_view ClassicModTrilingualText::pick(std::string_view language_code) const noexcept {
    std::string norm;
    norm.reserve(language_code.size());
    for (const char ch : language_code) {
        norm.push_back(ascii_lower(ch));
    }
    if (norm == "ar" || norm == "arabic") {
        if (!ar.empty()) return ar;
    } else if (norm == "ja" || norm == "jp" || norm == "japanese") {
        if (!ja.empty()) return ja;
    }
    if (!en.empty()) return en;
    if (!ar.empty()) return ar;
    return ja;
}

bool operator==(const ClassicModTrilingualText& lhs, const ClassicModTrilingualText& rhs) noexcept {
    return lhs.en == rhs.en && lhs.ar == rhs.ar && lhs.ja == rhs.ja;
}

bool operator!=(const ClassicModTrilingualText& lhs, const ClassicModTrilingualText& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicModRgbColor& lhs, const ClassicModRgbColor& rhs) noexcept {
    return lhs.r == rhs.r && lhs.g == rhs.g && lhs.b == rhs.b;
}

bool operator!=(const ClassicModRgbColor& lhs, const ClassicModRgbColor& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicEvaluatedPlayerStats& lhs, const ClassicEvaluatedPlayerStats& rhs) noexcept {
    return lhs.actor_id == rhs.actor_id &&
           lhs.level == rhs.level &&
           lhs.player_type_flags == rhs.player_type_flags &&
           lhs.guts == rhs.guts &&
           lhs.dribble == rhs.dribble &&
           lhs.pass == rhs.pass &&
           lhs.shot == rhs.shot &&
           lhs.tackle == rhs.tackle &&
           lhs.block == rhs.block &&
           lhs.intercept == rhs.intercept &&
           lhs.speed == rhs.speed &&
           lhs.punch == rhs.punch &&
           lhs.catch_stat == rhs.catch_stat &&
           lhs.reaction == rhs.reaction;
}

bool operator!=(const ClassicEvaluatedPlayerStats& lhs, const ClassicEvaluatedPlayerStats& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicPlayerMod& lhs, const ClassicPlayerMod& rhs) noexcept {
    return lhs.actor_id == rhs.actor_id &&
           lhs.display_name == rhs.display_name &&
           lhs.player_type_flags == rhs.player_type_flags &&
           lhs.base_guts == rhs.base_guts &&
           lhs.guts_per_level == rhs.guts_per_level &&
           lhs.dribble == rhs.dribble &&
           lhs.pass == rhs.pass &&
           lhs.shot == rhs.shot &&
           lhs.tackle == rhs.tackle &&
           lhs.block == rhs.block &&
           lhs.intercept == rhs.intercept &&
           lhs.speed == rhs.speed &&
           lhs.punch == rhs.punch &&
           lhs.catch_stat == rhs.catch_stat &&
           lhs.reaction == rhs.reaction &&
           lhs.dribble_per_level == rhs.dribble_per_level &&
           lhs.pass_per_level == rhs.pass_per_level &&
           lhs.shot_per_level == rhs.shot_per_level &&
           lhs.tackle_per_level == rhs.tackle_per_level &&
           lhs.block_per_level == rhs.block_per_level &&
           lhs.intercept_per_level == rhs.intercept_per_level &&
           lhs.speed_per_level == rhs.speed_per_level &&
           lhs.punch_per_level == rhs.punch_per_level &&
           lhs.catch_per_level == rhs.catch_per_level &&
           lhs.reaction_per_level == rhs.reaction_per_level &&
           lhs.growth_step_levels == rhs.growth_step_levels &&
           lhs.portrait_sprite_key == rhs.portrait_sprite_key;
}

bool operator!=(const ClassicPlayerMod& lhs, const ClassicPlayerMod& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicSpecialMoveMod& lhs, const ClassicSpecialMoveMod& rhs) noexcept {
    return lhs.move_id == rhs.move_id &&
           lhs.category == rhs.category &&
           lhs.move_name == rhs.move_name &&
           lhs.stamina_cost == rhs.stamina_cost &&
           lhs.base_power == rhs.base_power &&
           lhs.blow_away_cap == rhs.blow_away_cap &&
           lhs.ball_height_mask == rhs.ball_height_mask &&
           lhs.required_actor_id == rhs.required_actor_id &&
           lhs.required_partner_actor_ids == rhs.required_partner_actor_ids &&
           lhs.cutscene_id == rhs.cutscene_id &&
           lhs.sfx_id == rhs.sfx_id;
}

bool operator!=(const ClassicSpecialMoveMod& lhs, const ClassicSpecialMoveMod& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicTeamMod& lhs, const ClassicTeamMod& rhs) noexcept {
    return lhs.team_id == rhs.team_id &&
           lhs.team_name == rhs.team_name &&
           lhs.formation_id == rhs.formation_id &&
           lhs.ai_strategy_id == rhs.ai_strategy_id &&
           lhs.starting_actor_ids == rhs.starting_actor_ids &&
           lhs.bench_actor_ids == rhs.bench_actor_ids &&
           lhs.primary_rgb == rhs.primary_rgb &&
           lhs.secondary_rgb == rhs.secondary_rgb;
}

bool operator!=(const ClassicTeamMod& lhs, const ClassicTeamMod& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicStageOverride& lhs, const ClassicStageOverride& rhs) noexcept {
    return lhs.stage_index == rhs.stage_index &&
           lhs.opponent_team_id == rhs.opponent_team_id &&
           lhs.half_length_ticks == rhs.half_length_ticks &&
           lhs.tie_policy == rhs.tie_policy &&
           lhs.bgm_track_id == rhs.bgm_track_id;
}

bool operator!=(const ClassicStageOverride& lhs, const ClassicStageOverride& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicAssetPackBindings& lhs, const ClassicAssetPackBindings& rhs) noexcept {
    return lhs.sprite_sheets == rhs.sprite_sheets &&
           lhs.audio_tracks == rhs.audio_tracks &&
           lhs.scene_files == rhs.scene_files;
}

bool operator!=(const ClassicAssetPackBindings& lhs, const ClassicAssetPackBindings& rhs) noexcept {
    return !(lhs == rhs);
}

bool operator==(const ClassicModPackManifest& lhs, const ClassicModPackManifest& rhs) noexcept {
    return lhs.schema_version == rhs.schema_version &&
           lhs.mod_id == rhs.mod_id &&
           lhs.version == rhs.version &&
           lhs.title == rhs.title &&
           lhs.description == rhs.description &&
           lhs.author == rhs.author &&
           lhs.target_mode == rhs.target_mode &&
           lhs.players == rhs.players &&
           lhs.special_moves == rhs.special_moves &&
           lhs.teams == rhs.teams &&
           lhs.stage_overrides == rhs.stage_overrides &&
           lhs.assets == rhs.assets;
}

bool operator!=(const ClassicModPackManifest& lhs, const ClassicModPackManifest& rhs) noexcept {
    return !(lhs == rhs);
}

ClassicModParseError::ClassicModParseError(
    std::size_t line,
    std::size_t column,
    const std::string& detail)
    : std::invalid_argument(
          "Mod JSON error at line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + detail),
      line_(line),
      column_(column),
      detail_(detail) {}

// ============================================================================
// Safe Asset Path & Symlink Traversal Prevention
// ============================================================================

bool is_safe_classic_mod_relative_path(std::string_view path) noexcept {
    if (path.empty() || path.size() > kMaxAssetPathLength) {
        return false;
    }
    if (!is_valid_utf8(path) || has_ascii_control_or_nul(path)) {
        return false;
    }
    if (is_ascii_whitespace(path.front()) || is_ascii_whitespace(path.back())) {
        return false;
    }
    if (path.front() == '/' || path.back() == '/' || path.front() == '~') {
        return false;
    }
    for (const char ch : path) {
        if (ch == '\\' || ch == ':') {
            return false;
        }
    }

    std::size_t start = 0u;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::size_t end = (slash == std::string_view::npos) ? path.size() : slash;
        const std::string_view seg = path.substr(start, end - start);
        if (seg.empty() || seg == "." || seg == "..") {
            return false;
        }
        if (slash == std::string_view::npos) break;
        start = slash + 1u;
    }
    return true;
}

std::filesystem::path resolve_safe_classic_mod_asset_path(
    const std::filesystem::path& mod_root,
    std::string_view relative_path,
    bool require_existing_regular_file) {
    if (!is_safe_classic_mod_relative_path(relative_path)) {
        throw std::invalid_argument("Unsafe mod asset relative path: " + std::string(relative_path));
    }
    std::error_code ec;
    if (!std::filesystem::exists(mod_root, ec) || !std::filesystem::is_directory(mod_root, ec)) {
        throw std::invalid_argument("Mod asset root directory does not exist");
    }
    const std::filesystem::path canonical_root = std::filesystem::canonical(mod_root, ec);
    if (ec) {
        throw std::invalid_argument("Unable to canonicalize mod asset root directory");
    }

    std::filesystem::path current = canonical_root;
    std::size_t start = 0u;
    while (start <= relative_path.size()) {
        const std::size_t slash = relative_path.find('/', start);
        const std::size_t end = (slash == std::string_view::npos) ? relative_path.size() : slash;
        const std::string segment(relative_path.substr(start, end - start));
        current /= std::filesystem::u8path(segment);

        const std::filesystem::file_status link_status = std::filesystem::symlink_status(current, ec);
        if (!ec) {
            if (std::filesystem::is_symlink(link_status)) {
                throw std::invalid_argument(
                    "Symlink or reparse point rejected in mod asset path: " + std::string(relative_path));
            }
            if (slash != std::string_view::npos &&
                std::filesystem::exists(link_status) &&
                link_status.type() != std::filesystem::file_type::directory) {
                throw std::invalid_argument(
                    "Non-directory or reparse component rejected in mod asset path: " + std::string(relative_path));
            }
        }
        if (slash == std::string_view::npos) break;
        start = slash + 1u;
    }

    const std::filesystem::file_status final_status = std::filesystem::symlink_status(current, ec);
    if (require_existing_regular_file) {
        if (ec || !std::filesystem::exists(final_status)) {
            throw std::invalid_argument("Mod asset file does not exist: " + std::string(relative_path));
        }
        if (std::filesystem::is_symlink(final_status) || !std::filesystem::is_regular_file(final_status)) {
            throw std::invalid_argument("Mod asset path must resolve to a non-symlink regular file");
        }
        const std::filesystem::path canonical_target = std::filesystem::canonical(current, ec);
        if (ec) {
            throw std::invalid_argument("Unable to canonicalize mod asset target");
        }
        const std::filesystem::path rel = canonical_target.lexically_relative(canonical_root);
        if (rel.empty() || rel.is_absolute() || *rel.begin() == "..") {
            throw std::invalid_argument("Mod asset target escapes mod root directory");
        }
        return canonical_target;
    }

    const std::filesystem::path weak_target = std::filesystem::weakly_canonical(current, ec);
    if (ec) {
        throw std::invalid_argument("Unable to resolve mod asset path");
    }
    const std::filesystem::path rel = weak_target.lexically_relative(canonical_root);
    if (rel.empty() || rel.is_absolute() || *rel.begin() == "..") {
        throw std::invalid_argument("Mod asset path escapes mod root directory");
    }
    return weak_target;
}

void validate_classic_mod_assets_on_disk(
    const ClassicModPackManifest& manifest,
    const std::filesystem::path& mod_root,
    bool require_all_present) {
    manifest.validate();
    for (const auto& [key, rel_path] : manifest.assets.sprite_sheets) {
        (void)key;
        (void)resolve_safe_classic_mod_asset_path(mod_root, rel_path, require_all_present);
    }
    for (const auto& [key, rel_path] : manifest.assets.audio_tracks) {
        (void)key;
        (void)resolve_safe_classic_mod_asset_path(mod_root, rel_path, require_all_present);
    }
    for (const auto& [key, rel_path] : manifest.assets.scene_files) {
        (void)key;
        (void)resolve_safe_classic_mod_asset_path(mod_root, rel_path, require_all_present);
    }
}

// ============================================================================
// Manifest Validation, Queries, Serialization & CRC-32
// ============================================================================

std::vector<std::string> ClassicModPackManifest::collect_validation_errors() const {
    std::vector<std::string> errors;
    if (schema_version != kClassicModSchemaVersion) {
        errors.push_back("schema_version must equal 1");
    }
    if (!is_valid_mod_identifier(mod_id)) {
        errors.push_back("mod_id must be 1..64 safe ASCII identifier characters [A-Za-z0-9._-] without '..'");
    }
    if (!is_valid_version_string(version)) {
        errors.push_back("version must be 1..64 printable non-whitespace ASCII characters");
    }
    validate_trilingual_field(title, "title", true, errors);
    validate_trilingual_field(description, "description", false, errors);
    if (author.size() > kMaxAuthorLength || !is_valid_utf8(author) || author.find('\0') != std::string::npos) {
        errors.push_back("author must be valid UTF-8 within 128 bytes");
    }
    if (target_mode != ClassicModTargetMode::classic_override &&
        target_mode != ClassicModTargetMode::rebirth_mod) {
        errors.push_back("target_mode must be classic_override or rebirth_mod");
    }

    std::set<std::uint8_t> player_ids;
    for (std::size_t i = 0; i < players.size(); ++i) {
        validate_player_entry(players[i], i, errors);
        if (players[i].actor_id != 0u && !player_ids.insert(players[i].actor_id).second) {
            errors.push_back("Duplicate player actor_id " + std::to_string(players[i].actor_id));
        }
    }

    std::set<std::uint16_t> move_ids;
    for (std::size_t i = 0; i < special_moves.size(); ++i) {
        validate_special_move_entry(special_moves[i], i, errors);
        if (special_moves[i].move_id != 0u && !move_ids.insert(special_moves[i].move_id).second) {
            errors.push_back("Duplicate special move_id " + std::to_string(special_moves[i].move_id));
        }
    }

    std::set<std::uint8_t> team_ids;
    for (std::size_t i = 0; i < teams.size(); ++i) {
        validate_team_entry(teams[i], i, errors);
        if (!team_ids.insert(teams[i].team_id).second) {
            errors.push_back("Duplicate team_id " + std::to_string(teams[i].team_id));
        }
    }

    std::set<std::uint8_t> stage_indices;
    for (std::size_t i = 0; i < stage_overrides.size(); ++i) {
        validate_stage_entry(stage_overrides[i], i, errors);
        if (!stage_indices.insert(stage_overrides[i].stage_index).second) {
            errors.push_back("Duplicate stage_index " + std::to_string(stage_overrides[i].stage_index));
        }
    }

    for (const auto& [key, path] : assets.sprite_sheets) {
        if (!is_safe_asset_key(key)) {
            errors.push_back("assets.sprite_sheets key is invalid: \"" + key + "\"");
        }
        if (!is_safe_classic_mod_relative_path(path) || !has_extension_ci(path, ".png")) {
            errors.push_back("assets.sprite_sheets[\"" + key + "\"] must be a safe relative .png path");
        }
    }
    for (const auto& [key, path] : assets.audio_tracks) {
        if (!is_safe_asset_key(key)) {
            errors.push_back("assets.audio_tracks key is invalid: \"" + key + "\"");
        }
        const bool valid_audio_ext = has_extension_ci(path, ".wav") || has_extension_ci(path, ".ogg");
        if (!is_safe_classic_mod_relative_path(path) || !valid_audio_ext) {
            errors.push_back("assets.audio_tracks[\"" + key + "\"] must be a safe relative .wav or .ogg path");
        }
    }
    for (const auto& [key, path] : assets.scene_files) {
        if (!is_safe_asset_key(key)) {
            errors.push_back("assets.scene_files key is invalid: \"" + key + "\"");
        }
        if (!is_safe_classic_mod_relative_path(path) || !has_extension_ci(path, ".json")) {
            errors.push_back("assets.scene_files[\"" + key + "\"] must be a safe relative .json path");
        }
    }

    return errors;
}

void ClassicModPackManifest::validate() const {
    const auto errors = collect_validation_errors();
    if (!errors.empty()) {
        throw std::invalid_argument(errors.front());
    }
}

const ClassicPlayerMod* ClassicModPackManifest::find_player(std::uint8_t actor_id) const noexcept {
    if (actor_id == 0u) return nullptr;
    for (const auto& player : players) {
        if (player.actor_id == actor_id) return &player;
    }
    return nullptr;
}

const ClassicSpecialMoveMod* ClassicModPackManifest::find_special_move(std::uint16_t move_id) const noexcept {
    if (move_id == 0u) return nullptr;
    for (const auto& move : special_moves) {
        if (move.move_id == move_id) return &move;
    }
    return nullptr;
}

const ClassicTeamMod* ClassicModPackManifest::find_team(std::uint8_t team_id) const noexcept {
    for (const auto& team : teams) {
        if (team.team_id == team_id) return &team;
    }
    return nullptr;
}

const ClassicStageOverride* ClassicModPackManifest::find_stage_override(std::uint8_t stage_index) const noexcept {
    for (const auto& stage : stage_overrides) {
        if (stage.stage_index == stage_index) return &stage;
    }
    return nullptr;
}

std::optional<ClassicEvaluatedPlayerStats> ClassicModPackManifest::try_evaluate_player_stats_at_level(
    std::uint8_t actor_id,
    std::uint8_t level) const noexcept {
    if (actor_id == 0u || level > kClassicModMaxLevel) {
        return std::nullopt;
    }
    const ClassicPlayerMod* player = find_player(actor_id);
    if (player == nullptr) {
        return std::nullopt;
    }
    if (player->growth_step_levels == 0u ||
        player->growth_step_levels > kClassicModMaxGrowthStepLevels ||
        player->base_guts == 0u ||
        player->base_guts > kClassicModMaxBaseGuts ||
        player->guts_per_level > kClassicModMaxGutsPerLevel) {
        return std::nullopt;
    }

    ClassicEvaluatedPlayerStats out{};
    out.actor_id = player->actor_id;
    out.level = level;
    out.player_type_flags = player->player_type_flags;
    out.guts = compute_scaled_stat(player->base_guts, player->guts_per_level, level, 1u, kClassicModMaxBaseGuts);
    const std::uint8_t step = player->growth_step_levels;
    out.dribble = compute_scaled_stat(player->dribble, player->dribble_per_level, level, step, kClassicModMaxSkillStat);
    out.pass = compute_scaled_stat(player->pass, player->pass_per_level, level, step, kClassicModMaxSkillStat);
    out.shot = compute_scaled_stat(player->shot, player->shot_per_level, level, step, kClassicModMaxSkillStat);
    out.tackle = compute_scaled_stat(player->tackle, player->tackle_per_level, level, step, kClassicModMaxSkillStat);
    out.block = compute_scaled_stat(player->block, player->block_per_level, level, step, kClassicModMaxSkillStat);
    out.intercept = compute_scaled_stat(player->intercept, player->intercept_per_level, level, step, kClassicModMaxSkillStat);
    out.speed = compute_scaled_stat(player->speed, player->speed_per_level, level, step, kClassicModMaxSkillStat);
    out.punch = compute_scaled_stat(player->punch, player->punch_per_level, level, step, kClassicModMaxSkillStat);
    out.catch_stat = compute_scaled_stat(player->catch_stat, player->catch_per_level, level, step, kClassicModMaxSkillStat);
    out.reaction = compute_scaled_stat(player->reaction, player->reaction_per_level, level, step, kClassicModMaxSkillStat);
    return out;
}

ClassicEvaluatedPlayerStats ClassicModPackManifest::evaluate_player_stats_at_level(
    std::uint8_t actor_id,
    std::uint8_t level) const {
    if (actor_id == 0u) {
        throw std::invalid_argument("actor_id must be in 1..255");
    }
    if (level > kClassicModMaxLevel) {
        throw std::invalid_argument("Player level exceeds Classic 7-bit range (0..127)");
    }
    const ClassicPlayerMod* player = find_player(actor_id);
    if (player == nullptr) {
        throw std::invalid_argument("Unknown player actor_id " + std::to_string(actor_id));
    }
    std::vector<std::string> errors;
    validate_player_entry(*player, 0u, errors);
    if (!errors.empty()) {
        throw std::invalid_argument(errors.front());
    }
    return *try_evaluate_player_stats_at_level(actor_id, level);
}

std::uint16_t ClassicModPackManifest::effective_move_stamina_cost(
    std::uint16_t move_id,
    std::uint8_t actor_id,
    bool is_home_side) const {
    if (actor_id == 0u) {
        throw std::invalid_argument("actor_id must be in 1..255");
    }
    const ClassicSpecialMoveMod* move = find_special_move(move_id);
    if (move == nullptr) {
        throw std::invalid_argument("Unknown special move_id " + std::to_string(move_id));
    }
    const ClassicPlayerMod* player = find_player(actor_id);
    const bool fragile = (player != nullptr) && ((player->player_type_flags & kClassicPlayerFlagFragileStamina) != 0u);
    if (!fragile) {
        return move->stamina_cost;
    }
    // Mirrors Classic energy.cpp: fragile stamina (32) adds +50% cost except home special shots (move_id >= 3).
    const bool exempt_home_shot =
        is_home_side && move->category == ClassicMoveCategory::shot && move->move_id >= 3u;
    if (exempt_home_shot) {
        return move->stamina_cost;
    }
    const std::uint32_t scaled = static_cast<std::uint32_t>(move->stamina_cost) +
                                 (static_cast<std::uint32_t>(move->stamina_cost) >> 1u);
    return static_cast<std::uint16_t>(std::min<std::uint32_t>(scaled, std::numeric_limits<std::uint16_t>::max()));
}

std::vector<ClassicSpecialMoveMod> ClassicModPackManifest::find_eligible_special_moves(
    std::uint8_t actor_id,
    ClassicMoveCategory cat,
    std::uint8_t ball_height,
    const std::vector<std::uint8_t>& active_teammates_on_pitch,
    std::uint16_t current_stamina) const {
    if (actor_id == 0u) {
        throw std::invalid_argument("actor_id must be in 1..255");
    }
    if (ball_height > 2u) {
        throw std::invalid_argument("ball_height must be 0 (ground), 1 (low), or 2 (high)");
    }

    const std::uint8_t height_bit = static_cast<std::uint8_t>(1u << ball_height);
    std::vector<ClassicSpecialMoveMod> eligible;
    for (const auto& move : special_moves) {
        if (move.category != cat) {
            continue;
        }
        if (move.required_actor_id.has_value() && *move.required_actor_id != actor_id) {
            continue;
        }
        if ((move.ball_height_mask & height_bit) == 0u) {
            continue;
        }
        if (current_stamina < move.stamina_cost) {
            continue;
        }

        bool partners_present = true;
        for (const std::uint8_t partner_id : move.required_partner_actor_ids) {
            if (partner_id == 0u || partner_id == actor_id) {
                partners_present = false;
                break;
            }
            if (std::find(active_teammates_on_pitch.begin(), active_teammates_on_pitch.end(), partner_id) ==
                active_teammates_on_pitch.end()) {
                partners_present = false;
                break;
            }
        }
        if (!partners_present) {
            continue;
        }

        eligible.push_back(move);
    }
    return eligible;
}

ClassicModPackManifest ClassicModPackManifest::layered_over(const ClassicModPackManifest& base) const {
    base.validate();
    this->validate();

    ClassicModPackManifest merged = base;
    merged.schema_version = schema_version;
    merged.mod_id = mod_id;
    merged.version = version;
    merged.title = title;
    merged.description = description;
    merged.author = author;
    merged.target_mode = target_mode;

    for (const auto& p : players) {
        auto it = std::find_if(merged.players.begin(), merged.players.end(), [&](const ClassicPlayerMod& existing) {
            return existing.actor_id == p.actor_id;
        });
        if (it != merged.players.end()) {
            *it = p;
        } else {
            merged.players.push_back(p);
        }
    }
    for (const auto& m : special_moves) {
        auto it = std::find_if(
            merged.special_moves.begin(),
            merged.special_moves.end(),
            [&](const ClassicSpecialMoveMod& existing) { return existing.move_id == m.move_id; });
        if (it != merged.special_moves.end()) {
            *it = m;
        } else {
            merged.special_moves.push_back(m);
        }
    }
    for (const auto& t : teams) {
        auto it = std::find_if(merged.teams.begin(), merged.teams.end(), [&](const ClassicTeamMod& existing) {
            return existing.team_id == t.team_id;
        });
        if (it != merged.teams.end()) {
            *it = t;
        } else {
            merged.teams.push_back(t);
        }
    }
    for (const auto& s : stage_overrides) {
        auto it = std::find_if(
            merged.stage_overrides.begin(),
            merged.stage_overrides.end(),
            [&](const ClassicStageOverride& existing) { return existing.stage_index == s.stage_index; });
        if (it != merged.stage_overrides.end()) {
            *it = s;
        } else {
            merged.stage_overrides.push_back(s);
        }
    }
    for (const auto& [k, v] : assets.sprite_sheets) {
        merged.assets.sprite_sheets[k] = v;
    }
    for (const auto& [k, v] : assets.audio_tracks) {
        merged.assets.audio_tracks[k] = v;
    }
    for (const auto& [k, v] : assets.scene_files) {
        merged.assets.scene_files[k] = v;
    }

    merged.validate();
    return merged;
}

std::string ClassicModPackManifest::to_json(int indent) const {
    JsonWriter w(indent);
    w.begin_object();

    w.begin_key("schema_version", true);
    w.write_uint(schema_version);

    w.begin_key("mod_id", false);
    w.append_escaped_string(mod_id);

    w.begin_key("version", false);
    w.append_escaped_string(version);

    w.begin_key("title", false);
    w.write_trilingual_inline(title);

    w.begin_key("description", false);
    w.write_trilingual_inline(description);

    w.begin_key("author", false);
    w.append_escaped_string(author);

    w.begin_key("target_mode", false);
    w.append_escaped_string(to_string(target_mode));

    w.begin_key("players", false);
    w.begin_array();
    for (std::size_t i = 0; i < players.size(); ++i) {
        const auto& p = players[i];
        w.begin_elem(i == 0u);
        w.begin_object();
        w.begin_key("actor_id", true);
        w.write_uint(p.actor_id);
        w.begin_key("display_name", false);
        w.write_trilingual_inline(p.display_name);
        w.begin_key("player_type_flags", false);
        w.write_uint(p.player_type_flags);
        w.begin_key("base_guts", false);
        w.write_uint(p.base_guts);
        w.begin_key("guts_per_level", false);
        w.write_uint(p.guts_per_level);
        w.begin_key("dribble", false);
        w.write_uint(p.dribble);
        w.begin_key("pass", false);
        w.write_uint(p.pass);
        w.begin_key("shot", false);
        w.write_uint(p.shot);
        w.begin_key("tackle", false);
        w.write_uint(p.tackle);
        w.begin_key("block", false);
        w.write_uint(p.block);
        w.begin_key("intercept", false);
        w.write_uint(p.intercept);
        w.begin_key("speed", false);
        w.write_uint(p.speed);
        w.begin_key("punch", false);
        w.write_uint(p.punch);
        w.begin_key("catch", false);
        w.write_uint(p.catch_stat);
        w.begin_key("reaction", false);
        w.write_uint(p.reaction);
        w.begin_key("dribble_per_level", false);
        w.write_uint(p.dribble_per_level);
        w.begin_key("pass_per_level", false);
        w.write_uint(p.pass_per_level);
        w.begin_key("shot_per_level", false);
        w.write_uint(p.shot_per_level);
        w.begin_key("tackle_per_level", false);
        w.write_uint(p.tackle_per_level);
        w.begin_key("block_per_level", false);
        w.write_uint(p.block_per_level);
        w.begin_key("intercept_per_level", false);
        w.write_uint(p.intercept_per_level);
        w.begin_key("speed_per_level", false);
        w.write_uint(p.speed_per_level);
        w.begin_key("punch_per_level", false);
        w.write_uint(p.punch_per_level);
        w.begin_key("catch_per_level", false);
        w.write_uint(p.catch_per_level);
        w.begin_key("reaction_per_level", false);
        w.write_uint(p.reaction_per_level);
        w.begin_key("growth_step_levels", false);
        w.write_uint(p.growth_step_levels);
        w.begin_key("portrait_sprite_key", false);
        w.append_escaped_string(p.portrait_sprite_key);
        w.end_object(true);
    }
    w.end_array(!players.empty());

    w.begin_key("special_moves", false);
    w.begin_array();
    for (std::size_t i = 0; i < special_moves.size(); ++i) {
        const auto& m = special_moves[i];
        w.begin_elem(i == 0u);
        w.begin_object();
        w.begin_key("move_id", true);
        w.write_uint(m.move_id);
        w.begin_key("category", false);
        w.append_escaped_string(to_string(m.category));
        w.begin_key("move_name", false);
        w.write_trilingual_inline(m.move_name);
        w.begin_key("stamina_cost", false);
        w.write_uint(m.stamina_cost);
        w.begin_key("base_power", false);
        w.write_uint(m.base_power);
        w.begin_key("blow_away_cap", false);
        w.write_uint(m.blow_away_cap);

        w.begin_key("ball_height_mask", false);
        w.begin_array();
        bool first_mask = true;
        if ((m.ball_height_mask & kClassicBallHeightGround) != 0u) {
            w.begin_elem(first_mask);
            first_mask = false;
            w.append_escaped_string("ground");
        }
        if ((m.ball_height_mask & kClassicBallHeightLow) != 0u) {
            w.begin_elem(first_mask);
            first_mask = false;
            w.append_escaped_string("low");
        }
        if ((m.ball_height_mask & kClassicBallHeightHigh) != 0u) {
            w.begin_elem(first_mask);
            first_mask = false;
            w.append_escaped_string("high");
        }
        w.end_array(!first_mask);

        w.begin_key("required_actor_id", false);
        if (m.required_actor_id.has_value()) {
            w.write_uint(*m.required_actor_id);
        } else {
            w.write_null();
        }

        w.begin_key("required_partner_actor_ids", false);
        w.begin_array();
        for (std::size_t p = 0; p < m.required_partner_actor_ids.size(); ++p) {
            w.begin_elem(p == 0u);
            w.write_uint(m.required_partner_actor_ids[p]);
        }
        w.end_array(!m.required_partner_actor_ids.empty());

        w.begin_key("cutscene_id", false);
        w.append_escaped_string(m.cutscene_id);
        w.begin_key("sfx_id", false);
        w.append_escaped_string(m.sfx_id);
        w.end_object(true);
    }
    w.end_array(!special_moves.empty());

    w.begin_key("teams", false);
    w.begin_array();
    for (std::size_t i = 0; i < teams.size(); ++i) {
        const auto& t = teams[i];
        w.begin_elem(i == 0u);
        w.begin_object();
        w.begin_key("team_id", true);
        w.write_uint(t.team_id);
        w.begin_key("team_name", false);
        w.write_trilingual_inline(t.team_name);
        w.begin_key("formation_id", false);
        w.write_uint(t.formation_id);
        w.begin_key("ai_strategy_id", false);
        w.write_uint(t.ai_strategy_id);

        w.begin_key("starting_actor_ids", false);
        w.begin_array();
        for (std::size_t slot = 0; slot < t.starting_actor_ids.size(); ++slot) {
            w.begin_elem(slot == 0u);
            w.write_uint(t.starting_actor_ids[slot]);
        }
        w.end_array(true);

        w.begin_key("bench_actor_ids", false);
        w.begin_array();
        for (std::size_t b = 0; b < t.bench_actor_ids.size(); ++b) {
            w.begin_elem(b == 0u);
            w.write_uint(t.bench_actor_ids[b]);
        }
        w.end_array(!t.bench_actor_ids.empty());

        w.begin_key("primary_rgb", false);
        w.write_rgb(t.primary_rgb);
        w.begin_key("secondary_rgb", false);
        w.write_rgb(t.secondary_rgb);
        w.end_object(true);
    }
    w.end_array(!teams.empty());

    w.begin_key("stage_overrides", false);
    w.begin_array();
    for (std::size_t i = 0; i < stage_overrides.size(); ++i) {
        const auto& s = stage_overrides[i];
        w.begin_elem(i == 0u);
        w.begin_object();
        w.begin_key("stage_index", true);
        w.write_uint(s.stage_index);
        w.begin_key("opponent_team_id", false);
        w.write_uint(s.opponent_team_id);
        w.begin_key("half_length_ticks", false);
        w.write_uint(s.half_length_ticks);
        w.begin_key("tie_policy", false);
        w.append_escaped_string(to_string(s.tie_policy));
        w.begin_key("bgm_track_id", false);
        w.append_escaped_string(s.bgm_track_id);
        w.end_object(true);
    }
    w.end_array(!stage_overrides.empty());

    w.begin_key("assets", false);
    w.begin_object();
    w.begin_key("sprite_sheets", true);
    w.write_asset_map(assets.sprite_sheets);
    w.begin_key("audio_tracks", false);
    w.write_asset_map(assets.audio_tracks);
    w.begin_key("scene_files", false);
    w.write_asset_map(assets.scene_files);
    w.end_object(true);

    w.end_object(true);
    return w.take();
}

std::uint32_t ClassicModPackManifest::content_hash_crc32() const {
    Crc32Hasher h;
    h.write_raw_literal(std::string_view("CMJMOD1\0", 8u));
    h.write_u32(schema_version);
    h.write_bytes(mod_id);
    h.write_bytes(version);
    h.write_trilingual(title);
    h.write_trilingual(description);
    h.write_bytes(author);
    h.write_u8(static_cast<std::uint8_t>(target_mode));

    h.write_u32(static_cast<std::uint32_t>(players.size()));
    for (const auto& p : players) {
        h.write_u8(p.actor_id);
        h.write_trilingual(p.display_name);
        h.write_u32(p.player_type_flags);
        h.write_u16(p.base_guts);
        h.write_u16(p.guts_per_level);
        h.write_u16(p.dribble);
        h.write_u16(p.pass);
        h.write_u16(p.shot);
        h.write_u16(p.tackle);
        h.write_u16(p.block);
        h.write_u16(p.intercept);
        h.write_u16(p.speed);
        h.write_u16(p.punch);
        h.write_u16(p.catch_stat);
        h.write_u16(p.reaction);
        h.write_u16(p.dribble_per_level);
        h.write_u16(p.pass_per_level);
        h.write_u16(p.shot_per_level);
        h.write_u16(p.tackle_per_level);
        h.write_u16(p.block_per_level);
        h.write_u16(p.intercept_per_level);
        h.write_u16(p.speed_per_level);
        h.write_u16(p.punch_per_level);
        h.write_u16(p.catch_per_level);
        h.write_u16(p.reaction_per_level);
        h.write_u8(p.growth_step_levels);
        h.write_bytes(p.portrait_sprite_key);
    }

    h.write_u32(static_cast<std::uint32_t>(special_moves.size()));
    for (const auto& m : special_moves) {
        h.write_u16(m.move_id);
        h.write_u8(static_cast<std::uint8_t>(m.category));
        h.write_trilingual(m.move_name);
        h.write_u16(m.stamina_cost);
        h.write_u16(m.base_power);
        h.write_u8(m.blow_away_cap);
        h.write_u8(m.ball_height_mask);
        h.write_u8(m.required_actor_id.has_value() ? 1u : 0u);
        h.write_u8(m.required_actor_id.value_or(0u));
        h.write_u32(static_cast<std::uint32_t>(m.required_partner_actor_ids.size()));
        for (const std::uint8_t partner : m.required_partner_actor_ids) {
            h.write_u8(partner);
        }
        h.write_bytes(m.cutscene_id);
        h.write_bytes(m.sfx_id);
    }

    h.write_u32(static_cast<std::uint32_t>(teams.size()));
    for (const auto& t : teams) {
        h.write_u8(t.team_id);
        h.write_trilingual(t.team_name);
        h.write_u8(t.formation_id);
        h.write_u8(t.ai_strategy_id);
        for (const std::uint8_t actor : t.starting_actor_ids) {
            h.write_u8(actor);
        }
        h.write_u32(static_cast<std::uint32_t>(t.bench_actor_ids.size()));
        for (const std::uint8_t actor : t.bench_actor_ids) {
            h.write_u8(actor);
        }
        h.write_u8(t.primary_rgb.r);
        h.write_u8(t.primary_rgb.g);
        h.write_u8(t.primary_rgb.b);
        h.write_u8(t.secondary_rgb.r);
        h.write_u8(t.secondary_rgb.g);
        h.write_u8(t.secondary_rgb.b);
    }

    h.write_u32(static_cast<std::uint32_t>(stage_overrides.size()));
    for (const auto& s : stage_overrides) {
        h.write_u8(s.stage_index);
        h.write_u8(s.opponent_team_id);
        h.write_u16(s.half_length_ticks);
        h.write_u8(static_cast<std::uint8_t>(s.tie_policy));
        h.write_bytes(s.bgm_track_id);
    }

    const auto write_map = [&](const std::map<std::string, std::string>& m) {
        h.write_u32(static_cast<std::uint32_t>(m.size()));
        for (const auto& [k, v] : m) {
            h.write_bytes(k);
            h.write_bytes(v);
        }
    };
    write_map(assets.sprite_sheets);
    write_map(assets.audio_tracks);
    write_map(assets.scene_files);

    return h.finish();
}

// ============================================================================
// Public JSON Parse API
// ============================================================================

ClassicModPackManifest parse_classic_mod_pack_json(std::string_view json_text) {
    JsonParser parser(json_text);
    const JsonValue root = parser.parse_root();
    const auto& obj = as_object(root, "manifest");

    ClassicModPackManifest manifest{};
    bool has_mod_id = false;
    bool has_version = false;
    bool has_title = false;
    bool has_target_mode = false;

    for (const auto& [k, val] : obj) {
        if (k == "schema_version") {
            manifest.schema_version = as_u32(val, 1u, 1u, "schema_version");
        } else if (k == "mod_id") {
            manifest.mod_id = as_string(val, "mod_id");
            has_mod_id = true;
        } else if (k == "version") {
            manifest.version = as_string(val, "version");
            has_version = true;
        } else if (k == "title") {
            manifest.title = decode_trilingual(val, "title");
            has_title = true;
        } else if (k == "description") {
            manifest.description = decode_trilingual(val, "description");
        } else if (k == "author") {
            manifest.author = as_string(val, "author");
        } else if (k == "target_mode") {
            const auto& mode_str = as_string(val, "target_mode");
            const auto parsed_mode = parse_classic_mod_target_mode(mode_str);
            if (!parsed_mode.has_value()) {
                throw ClassicModParseError(val.line, val.column, "Unknown target_mode \"" + mode_str + "\"");
            }
            manifest.target_mode = *parsed_mode;
            has_target_mode = true;
        } else if (k == "players") {
            const auto& arr = as_array(val, "players");
            manifest.players.reserve(arr.size());
            for (std::size_t i = 0; i < arr.size(); ++i) {
                manifest.players.push_back(decode_player(arr[i], i));
            }
        } else if (k == "special_moves") {
            const auto& arr = as_array(val, "special_moves");
            manifest.special_moves.reserve(arr.size());
            for (std::size_t i = 0; i < arr.size(); ++i) {
                manifest.special_moves.push_back(decode_special_move(arr[i], i));
            }
        } else if (k == "teams") {
            const auto& arr = as_array(val, "teams");
            manifest.teams.reserve(arr.size());
            for (std::size_t i = 0; i < arr.size(); ++i) {
                manifest.teams.push_back(decode_team(arr[i], i));
            }
        } else if (k == "stage_overrides") {
            const auto& arr = as_array(val, "stage_overrides");
            manifest.stage_overrides.reserve(arr.size());
            for (std::size_t i = 0; i < arr.size(); ++i) {
                manifest.stage_overrides.push_back(decode_stage(arr[i], i));
            }
        } else if (k == "assets") {
            manifest.assets = decode_assets(val);
        } else {
            throw ClassicModParseError(val.line, val.column, "Unknown manifest field \"" + k + "\"");
        }
    }

    if (!has_mod_id) {
        throw ClassicModParseError(root.line, root.column, "Manifest is missing required \"mod_id\"");
    }
    if (!has_version) {
        throw ClassicModParseError(root.line, root.column, "Manifest is missing required \"version\"");
    }
    if (!has_title) {
        throw ClassicModParseError(root.line, root.column, "Manifest is missing required \"title\"");
    }
    if (!has_target_mode) {
        throw ClassicModParseError(root.line, root.column, "Manifest is missing required \"target_mode\"");
    }

    try {
        manifest.validate();
    } catch (const std::invalid_argument& ex) {
        throw ClassicModParseError(root.line, root.column, ex.what());
    }
    return manifest;
}

bool try_parse_classic_mod_pack_json(
    std::string_view json_text,
    ClassicModPackManifest& out_manifest,
    ClassicModJsonError& out_error) {
    try {
        ClassicModPackManifest parsed = parse_classic_mod_pack_json(json_text);
        out_manifest = std::move(parsed);
        out_error = ClassicModJsonError{};
        return true;
    } catch (const ClassicModParseError& ex) {
        out_error = ClassicModJsonError{ex.line(), ex.column(), ex.detail()};
        return false;
    } catch (const std::exception& ex) {
        out_error = ClassicModJsonError{1u, 1u, ex.what()};
        return false;
    }
}

} // namespace captain
