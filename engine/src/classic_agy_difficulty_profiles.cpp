#include "captain/classic_agy_difficulty_profiles.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <system_error>
#include <utility>

namespace captain::agy {
namespace {
constexpr std::array<std::string_view, 12> keys{{
    "schema_version", "id", "home_stamina_drain_bps", "away_stamina_drain_bps",
    "home_passive_regen_bps", "away_passive_regen_bps", "ai_aggression_bias_bps",
    "ai_special_use_bias_bps", "gk_reaction_modifier_bps", "xp_gain_scale_bps",
    "halftime_recovery_bonus_bps", "ruleset_fingerprint"
}};

struct UnsignedRule {
    std::uint16_t DifficultyModifiers::* member;
    std::uint16_t min;
    std::uint16_t max;
    std::size_t key;
};
constexpr std::array<UnsignedRule, 5> unsigned_rules{{
    {&DifficultyModifiers::home_stamina_drain_bps, kMinStaminaDrainBps, kMaxStaminaDrainBps, 2},
    {&DifficultyModifiers::away_stamina_drain_bps, kMinStaminaDrainBps, kMaxStaminaDrainBps, 3},
    {&DifficultyModifiers::home_passive_regen_bps, kMinPassiveRegenBps, kMaxPassiveRegenBps, 4},
    {&DifficultyModifiers::away_passive_regen_bps, kMinPassiveRegenBps, kMaxPassiveRegenBps, 5},
    {&DifficultyModifiers::xp_gain_scale_bps, kMinXpGainScaleBps, kMaxXpGainScaleBps, 9}
}};
struct SignedRule {
    std::int16_t DifficultyModifiers::* member;
    std::int16_t min;
    std::int16_t max;
    std::size_t key;
};
constexpr std::array<SignedRule, 4> signed_rules{{
    {&DifficultyModifiers::ai_aggression_bias_bps, kMinAiAggressionBiasBps, kMaxAiAggressionBiasBps, 6},
    {&DifficultyModifiers::ai_special_use_bias_bps, kMinAiSpecialUseBiasBps, kMaxAiSpecialUseBiasBps, 7},
    {&DifficultyModifiers::gk_reaction_modifier_bps, kMinGkReactionModifierBps, kMaxGkReactionModifierBps, 8},
    {&DifficultyModifiers::halftime_recovery_bonus_bps, kMinHalftimeRecoveryBonusBps, kMaxHalftimeRecoveryBonusBps, 10}
}};

std::uint16_t saturate_u16(std::uint32_t value) noexcept {
    return static_cast<std::uint16_t>((std::min)(value, std::uint32_t{65535}));
}
std::string_view trim(std::string_view s) noexcept {
    const auto first = s.find_first_not_of(" \t\r\n");
    return first == s.npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}
DifficultyParseResult error(DifficultyError code, std::string_view key = {}) {
    std::string message(difficulty_error_name(code));
    if (!key.empty()) { message += ": "; message += key; }
    return {code, std::move(message)};
}
bool integer_syntax(std::string_view s) noexcept {
    if (s.empty()) return false;
    std::size_t pos = s.front() == '-' ? 1u : 0u;
    if (pos == s.size()) return false;
    if (s[pos] == '0' && pos + 1 != s.size()) return false;
    for (; pos < s.size(); ++pos) if (s[pos] < '0' || s[pos] > '9') return false;
    return true;
}
int hex_digit(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Only ASCII strings can name schema keys, ids and fingerprint hex. Escaped
// ASCII is accepted; non-ASCII and unpaired Unicode surrogates cannot name them.
class JsonCursor {
public:
    explicit JsonCursor(std::string_view s) : input_(s) {}
    void whitespace() noexcept {
        while (pos_ < input_.size() && (input_[pos_] == ' ' || input_[pos_] == '\t' || input_[pos_] == '\r' || input_[pos_] == '\n')) ++pos_;
    }
    bool take(char c) noexcept {
        whitespace();
        if (pos_ == input_.size() || input_[pos_] != c) return false;
        ++pos_; return true;
    }
    bool at_end() noexcept { whitespace(); return pos_ == input_.size(); }
    bool string(std::string& out) {
        if (!take('"')) return false;
        out.clear();
        while (pos_ < input_.size()) {
            char c = input_[pos_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20u || static_cast<unsigned char>(c) > 0x7fu) return false;
            if (c == '\\') {
                if (pos_ == input_.size()) return false;
                c = input_[pos_++];
                switch (c) {
                    case '"': case '\\': case '/': break;
                    case 'b': c = '\b'; break;
                    case 'f': c = '\f'; break;
                    case 'n': c = '\n'; break;
                    case 'r': c = '\r'; break;
                    case 't': c = '\t'; break;
                    case 'u': {
                        if (input_.size() - pos_ < 4) return false;
                        unsigned value = 0;
                        for (int i = 0; i < 4; ++i) {
                            const int digit = hex_digit(input_[pos_++]);
                            if (digit < 0) return false;
                            value = value * 16u + static_cast<unsigned>(digit);
                        }
                        if (value > 0x7fu) return false;
                        c = static_cast<char>(value); break;
                    }
                    default: return false;
                }
            }
            out += c;
        }
        return false;
    }
    bool scalar(std::string& out, bool& quoted) {
        whitespace();
        quoted = pos_ < input_.size() && input_[pos_] == '"';
        if (quoted) return string(out);
        const auto start = pos_;
        while (pos_ < input_.size() && input_[pos_] != ',' && input_[pos_] != '}' &&
               input_[pos_] != ' ' && input_[pos_] != '\r' && input_[pos_] != '\n' && input_[pos_] != '\t') ++pos_;
        out.assign(input_.substr(start, pos_ - start));
        return !out.empty();
    }
private:
    std::string_view input_;
    std::size_t pos_ = 0;
};

struct ProfileReader {
    DifficultyProfile candidate{};
    std::array<bool, keys.size()> seen{};
    std::uint64_t fingerprint = 0;

    DifficultyParseResult field(std::string_view key, std::string_view value, bool quoted, bool json) {
        const auto it = std::find(keys.begin(), keys.end(), key);
        if (it == keys.end()) return error(DifficultyError::unknown_field, key);
        const auto index = static_cast<std::size_t>(it - keys.begin());
        if (seen[index]) return error(DifficultyError::duplicate_field, key);
        seen[index] = true;
        const bool string_field = index == 1 || index == 11;
        if (json && quoted != string_field) return error(DifficultyError::invalid_field_type, key);
        if (index == 1) {
            return parse_difficulty_profile_id(value, candidate.id) ? DifficultyParseResult{} : error(DifficultyError::invalid_profile_id, key);
        }
        if (index == 11) {
            return parse_fingerprint_hex(value, fingerprint) ? DifficultyParseResult{} : error(DifficultyError::fingerprint_mismatch, key);
        }
        if (!integer_syntax(value)) return error(DifficultyError::invalid_field_type, key);
        std::int64_t number = 0;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
        if (index == 0) {
            if (parsed.ec != std::errc{} || number != kDifficultyProfileSchemaVersion) return error(DifficultyError::unsupported_schema_version, key);
            candidate.schema_version = static_cast<std::uint16_t>(number);
            return {};
        }
        if (parsed.ec != std::errc{}) return error(DifficultyError::modifier_out_of_range, key);
        for (const auto& rule : unsigned_rules) if (rule.key == index) {
            if (number < rule.min || number > rule.max) return error(DifficultyError::modifier_out_of_range, key);
            candidate.modifiers.*rule.member = static_cast<std::uint16_t>(number);
        }
        for (const auto& rule : signed_rules) if (rule.key == index) {
            if (number < rule.min || number > rule.max) return error(DifficultyError::modifier_out_of_range, key);
            candidate.modifiers.*rule.member = static_cast<std::int16_t>(number);
        }
        return {};
    }
    DifficultyParseResult finish(DifficultyProfile& out) const {
        for (std::size_t i = 0; i < seen.size(); ++i) if (!seen[i]) return error(DifficultyError::missing_required_field, keys[i]);
        const auto validation = validate_difficulty_profile(candidate);
        if (validation != DifficultyError::none) return error(validation);
        if (compute_ruleset_fingerprint(candidate) != fingerprint) return error(DifficultyError::fingerprint_mismatch);
        out = candidate;
        return {};
    }
};
std::array<std::string, keys.size()> field_values(const DifficultyProfile& p) {
    std::array<std::string, keys.size()> values{};
    values[0] = std::to_string(p.schema_version);
    values[1] = difficulty_profile_id_name(p.id);
    for (const auto& rule : unsigned_rules) values[rule.key] = std::to_string(p.modifiers.*rule.member);
    for (const auto& rule : signed_rules) values[rule.key] = std::to_string(p.modifiers.*rule.member);
    values[11] = format_fingerprint_hex(compute_ruleset_fingerprint(p));
    return values;
}
} // namespace

DifficultyProfile builtin_difficulty_profile(DifficultyProfileId id) noexcept {
    DifficultyProfile p{};
    p.id = id;
    if (id == DifficultyProfileId::story) {
        p.modifiers = {7500, 10000, 12500, 10000, -1500, -1000, -1000, 12500, 1000};
    } else if (id == DifficultyProfileId::hard) {
        p.modifiers = {11500, 9000, 9000, 11000, 1500, 1000, 1000, 10000, -500};
    }
    return p;
}
DifficultyModifiers clamp_difficulty_modifiers(const DifficultyModifiers& raw) noexcept {
    auto result = raw;
    for (const auto& r : unsigned_rules) result.*r.member = std::clamp(raw.*r.member, r.min, r.max);
    for (const auto& r : signed_rules) result.*r.member = std::clamp(raw.*r.member, r.min, r.max);
    return result;
}
DifficultyProfile make_custom_difficulty_profile(const DifficultyModifiers& raw) noexcept {
    return {kDifficultyProfileSchemaVersion, DifficultyProfileId::custom, clamp_difficulty_modifiers(raw)};
}
DifficultyError validate_difficulty_modifiers(const DifficultyModifiers& m) noexcept {
    return m == clamp_difficulty_modifiers(m) ? DifficultyError::none : DifficultyError::modifier_out_of_range;
}
DifficultyError validate_difficulty_profile(const DifficultyProfile& p) noexcept {
    if (static_cast<unsigned>(p.id) > static_cast<unsigned>(DifficultyProfileId::custom)) return DifficultyError::invalid_profile_id;
    if (p.schema_version != kDifficultyProfileSchemaVersion) return DifficultyError::unsupported_schema_version;
    if (validate_difficulty_modifiers(p.modifiers) != DifficultyError::none) return DifficultyError::modifier_out_of_range;
    if (p.id != DifficultyProfileId::custom && p.modifiers != builtin_difficulty_profile(p.id).modifiers) return DifficultyError::builtin_modifier_mismatch;
    return DifficultyError::none;
}
bool has_rom_faithful_modifiers(const DifficultyModifiers& m) noexcept { return m == DifficultyModifiers{}; }
bool is_rom_faithful_default(const DifficultyProfile& p) noexcept {
    return p.id == DifficultyProfileId::original && validate_difficulty_profile(p) == DifficultyError::none;
}
std::uint32_t apply_scale_bps(std::uint32_t base, std::uint16_t scale) noexcept {
    const std::uint64_t scaled = (static_cast<std::uint64_t>(base) * scale + 5000u) / 10000u;
    return static_cast<std::uint32_t>((std::min)(scaled, static_cast<std::uint64_t>((std::numeric_limits<std::uint32_t>::max)())));
}
std::uint16_t apply_chance_bias_bps(std::uint16_t base, std::int16_t bias) noexcept {
    return static_cast<std::uint16_t>(std::clamp(static_cast<std::int32_t>(base) + bias, std::int32_t{0}, std::int32_t{10000}));
}
std::uint16_t apply_stamina_drain(std::uint16_t base, const DifficultyProfile& p, bool home) noexcept {
    return saturate_u16(apply_scale_bps(base, home ? p.modifiers.home_stamina_drain_bps : p.modifiers.away_stamina_drain_bps));
}
std::uint16_t apply_passive_regen(std::uint16_t base, const DifficultyProfile& p, bool home) noexcept {
    return saturate_u16(apply_scale_bps(base, home ? p.modifiers.home_passive_regen_bps : p.modifiers.away_passive_regen_bps));
}
std::uint16_t apply_gk_reaction(std::uint16_t base, const DifficultyProfile& p) noexcept {
    const auto scale = std::clamp(10000 + static_cast<int>(p.modifiers.gk_reaction_modifier_bps), 0, 65535);
    return saturate_u16(apply_scale_bps(base, static_cast<std::uint16_t>(scale)));
}
std::uint32_t apply_xp_gain(std::uint32_t base, const DifficultyProfile& p) noexcept {
    return apply_scale_bps(base, p.modifiers.xp_gain_scale_bps);
}
std::uint16_t apply_halftime_recovery(std::uint16_t current, std::uint16_t max, std::uint16_t base, const DifficultyProfile& p) noexcept {
    const std::int64_t bonus = static_cast<std::int64_t>(max) * p.modifiers.halftime_recovery_bonus_bps / 10000;
    const std::int64_t result = current + static_cast<std::int64_t>(base) + bonus;
    return static_cast<std::uint16_t>(std::clamp(result, std::int64_t{0}, static_cast<std::int64_t>(max)));
}

std::uint64_t compute_ruleset_fingerprint(const DifficultyProfile& p) noexcept {
    std::uint64_t hash = 14695981039346656037ULL;
    const auto byte = [&hash](std::uint8_t value) { hash = (hash ^ value) * 1099511628211ULL; };
    const auto word = [&byte](std::uint16_t value) {
        byte(static_cast<std::uint8_t>(value & 255u));
        byte(static_cast<std::uint8_t>(value >> 8u));
    };
    word(p.schema_version);
    byte(static_cast<std::uint8_t>(p.id));
    const auto& m = p.modifiers;
    word(m.home_stamina_drain_bps); word(m.away_stamina_drain_bps);
    word(m.home_passive_regen_bps); word(m.away_passive_regen_bps);
    word(static_cast<std::uint16_t>(m.ai_aggression_bias_bps));
    word(static_cast<std::uint16_t>(m.ai_special_use_bias_bps));
    word(static_cast<std::uint16_t>(m.gk_reaction_modifier_bps));
    word(m.xp_gain_scale_bps);
    word(static_cast<std::uint16_t>(m.halftime_recovery_bonus_bps));
    return hash;
}
bool profiles_agree_for_online(const DifficultyProfile& local, const DifficultyProfile& remote) noexcept {
    return validate_difficulty_profile(local) == DifficultyError::none && validate_difficulty_profile(remote) == DifficultyError::none &&
           local == remote && fingerprints_agree_for_online(compute_ruleset_fingerprint(local), compute_ruleset_fingerprint(remote));
}
bool fingerprints_agree_for_online(std::uint64_t local, std::uint64_t remote) noexcept { return local != 0 && local == remote; }
std::string format_fingerprint_hex(std::uint64_t value) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result(16, '0');
    for (std::size_t i = result.size(); i > 0; --i) { result[i - 1] = digits[value & 15u]; value >>= 4u; }
    return result;
}
bool parse_fingerprint_hex(std::string_view text, std::uint64_t& out) noexcept {
    if (text.size() != 16) return false;
    std::uint64_t value = 0;
    for (const char c : text) {
        const int digit = hex_digit(c);
        if (digit < 0) return false;
        value = (value << 4u) | static_cast<std::uint64_t>(digit);
    }
    out = value;
    return true;
}
std::string_view difficulty_profile_id_name(DifficultyProfileId id) noexcept {
    constexpr std::array<std::string_view, 4> names{{"original", "story", "hard", "custom"}};
    const auto index = static_cast<std::size_t>(id);
    return index < names.size() ? names[index] : std::string_view{};
}
bool parse_difficulty_profile_id(std::string_view name, DifficultyProfileId& out) noexcept {
    for (unsigned i = 0; i <= 3; ++i) if (difficulty_profile_id_name(static_cast<DifficultyProfileId>(i)) == name) {
        out = static_cast<DifficultyProfileId>(i); return true;
    }
    return false;
}
std::string_view difficulty_error_name(DifficultyError code) noexcept {
    constexpr std::array<std::string_view, 11> names{{"none", "invalid_profile_id", "unsupported_schema_version", "modifier_out_of_range",
        "builtin_modifier_mismatch", "malformed_syntax", "missing_required_field", "unknown_field", "duplicate_field", "invalid_field_type", "fingerprint_mismatch"}};
    const auto index = static_cast<std::size_t>(code);
    return index < names.size() ? names[index] : "unknown_error";
}
LocalizedDifficultyText localized_profile_text(DifficultyProfileId id, DifficultyLocale locale) noexcept {
    constexpr LocalizedDifficultyText texts[4][3] = {
        {{"Original", "Unmodified reference rules.", false}, {u8"الأصلي", u8"القواعد المرجعية دون تعديل.", true}, {u8"オリジナル", u8"基準ルールを変更せずに遊びます。", false}},
        {{"Story", "Lower stamina drain and gentler rival pressure.", false}, {u8"القصة", u8"استهلاك طاقة أقل وضغط أخف من الخصم.", true}, {u8"ストーリー", u8"体力消費と相手の攻撃性を抑えます。", false}},
        {{"Hard", "Stronger rival pressure and greater stamina demands.", false}, {u8"الصعب", u8"ضغط أقوى من الخصم وتحد أكبر للطاقة.", true}, {u8"ハード", u8"相手の攻撃性と体力管理の難しさが上がります。", false}},
        {{"Custom", "Explicit custom rules; matching peers must agree.", false}, {u8"مخصص", u8"قواعد مخصصة يجب أن تتطابق بين اللاعبين.", true}, {u8"カスタム", u8"対戦相手と一致する独自ルールです。", false}}
    };
    const auto index = static_cast<std::size_t>(id);
    auto lang = static_cast<std::size_t>(locale);
    if (index >= 4) return {};
    if (lang >= 3) lang = 0;
    return texts[index][lang];
}

std::string serialize_difficulty_profile_json(const DifficultyProfile& p) {
    if (validate_difficulty_profile(p) != DifficultyError::none) return {};
    const auto values = field_values(p);
    std::string result = "{";
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (i != 0) result += ',';
        result += '"'; result += keys[i]; result += "\":";
        const bool quoted = i == 1 || i == 11;
        if (quoted) result += '"';
        result += values[i];
        if (quoted) result += '"';
    }
    result += '}';
    return result;
}
std::string serialize_difficulty_profile_text(const DifficultyProfile& p) {
    if (validate_difficulty_profile(p) != DifficultyError::none) return {};
    const auto values = field_values(p);
    std::string result;
    for (std::size_t i = 0; i < keys.size(); ++i) { result += keys[i]; result += '='; result += values[i]; result += '\n'; }
    return result;
}
DifficultyParseResult deserialize_difficulty_profile_json(std::string_view input, DifficultyProfile& out) {
    JsonCursor cursor(input);
    ProfileReader reader;
    if (!cursor.take('{')) return error(DifficultyError::malformed_syntax);
    if (!cursor.take('}')) {
        do {
            std::string key, value;
            bool quoted = false;
            if (!cursor.string(key) || !cursor.take(':') || !cursor.scalar(value, quoted)) return error(DifficultyError::malformed_syntax);
            const auto result = reader.field(key, value, quoted, true);
            if (!result.ok()) return result;
            if (cursor.take('}')) break;
            if (!cursor.take(',')) return error(DifficultyError::malformed_syntax);
        } while (true);
    }
    if (!cursor.at_end()) return error(DifficultyError::malformed_syntax);
    return reader.finish(out);
}
DifficultyParseResult deserialize_difficulty_profile_text(std::string_view input, DifficultyProfile& out) {
    ProfileReader reader;
    while (!input.empty()) {
        const auto newline = input.find('\n');
        const auto line = trim(input.substr(0, newline));
        input = newline == input.npos ? std::string_view{} : input.substr(newline + 1);
        if (line.empty() || line.front() == '#') continue;
        const auto equals = line.find('=');
        if (equals == line.npos || line.find('=', equals + 1) != line.npos) return error(DifficultyError::malformed_syntax);
        const auto key = trim(line.substr(0, equals));
        if (key.empty()) return error(DifficultyError::malformed_syntax);
        const auto result = reader.field(key, trim(line.substr(equals + 1)), false, false);
        if (!result.ok()) return result;
    }
    return reader.finish(out);
}
} // namespace captain::agy
