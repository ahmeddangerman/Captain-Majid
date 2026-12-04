#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace captain::agy {

inline constexpr std::uint16_t kDifficultyProfileSchemaVersion = 1u;
inline constexpr std::uint16_t kDifficultyScaleIdentityBps = 10000u;

// Inclusive deterministic bounds for all fixed-point basis-point (bps) modifiers.
// 10000 bps == 100.00%, 100 bps == 1.00%, 1 bps == 0.01%.
inline constexpr std::uint16_t kMinStaminaDrainBps = 2500u;
inline constexpr std::uint16_t kMaxStaminaDrainBps = 25000u;
inline constexpr std::uint16_t kMinPassiveRegenBps = 0u;
inline constexpr std::uint16_t kMaxPassiveRegenBps = 30000u;
inline constexpr std::int16_t kMinAiAggressionBiasBps = -5000;
inline constexpr std::int16_t kMaxAiAggressionBiasBps = 5000;
inline constexpr std::int16_t kMinAiSpecialUseBiasBps = -5000;
inline constexpr std::int16_t kMaxAiSpecialUseBiasBps = 5000;
inline constexpr std::int16_t kMinGkReactionModifierBps = -5000;
inline constexpr std::int16_t kMaxGkReactionModifierBps = 5000;
inline constexpr std::uint16_t kMinXpGainScaleBps = 2500u;
inline constexpr std::uint16_t kMaxXpGainScaleBps = 30000u;
inline constexpr std::int16_t kMinHalftimeRecoveryBonusBps = -2500;
inline constexpr std::int16_t kMaxHalftimeRecoveryBonusBps = 5000;

enum class DifficultyProfileId : std::uint8_t {
    original = 0u,
    story = 1u,
    hard = 2u,
    custom = 3u
};

enum class DifficultyLocale : std::uint8_t {
    en = 0u,
    ar = 1u,
    ja = 2u
};

enum class DifficultyError : std::uint8_t {
    none = 0u,
    invalid_profile_id = 1u,
    unsupported_schema_version = 2u,
    modifier_out_of_range = 3u,
    builtin_modifier_mismatch = 4u,
    malformed_syntax = 5u,
    missing_required_field = 6u,
    unknown_field = 7u,
    duplicate_field = 8u,
    invalid_field_type = 9u,
    fingerprint_mismatch = 10u
};

// Pure integer fixed-point modifiers (basis points, zero floating-point drift).
// Original reference default has 10000 bps for all multiplicative scales and 0 bps
// for all additive biases/bonuses.
struct DifficultyModifiers {
    std::uint16_t home_stamina_drain_bps = kDifficultyScaleIdentityBps;
    std::uint16_t away_stamina_drain_bps = kDifficultyScaleIdentityBps;
    std::uint16_t home_passive_regen_bps = kDifficultyScaleIdentityBps;
    std::uint16_t away_passive_regen_bps = kDifficultyScaleIdentityBps;
    std::int16_t ai_aggression_bias_bps = 0;
    std::int16_t ai_special_use_bias_bps = 0;
    std::int16_t gk_reaction_modifier_bps = 0;
    std::uint16_t xp_gain_scale_bps = kDifficultyScaleIdentityBps;
    std::int16_t halftime_recovery_bonus_bps = 0;

    constexpr bool operator==(const DifficultyModifiers& other) const noexcept {
        return home_stamina_drain_bps == other.home_stamina_drain_bps &&
               away_stamina_drain_bps == other.away_stamina_drain_bps &&
               home_passive_regen_bps == other.home_passive_regen_bps &&
               away_passive_regen_bps == other.away_passive_regen_bps &&
               ai_aggression_bias_bps == other.ai_aggression_bias_bps &&
               ai_special_use_bias_bps == other.ai_special_use_bias_bps &&
               gk_reaction_modifier_bps == other.gk_reaction_modifier_bps &&
               xp_gain_scale_bps == other.xp_gain_scale_bps &&
               halftime_recovery_bonus_bps == other.halftime_recovery_bonus_bps;
    }

    constexpr bool operator!=(const DifficultyModifiers& other) const noexcept {
        return !(*this == other);
    }
};

struct DifficultyProfile {
    std::uint16_t schema_version = kDifficultyProfileSchemaVersion;
    DifficultyProfileId id = DifficultyProfileId::original;
    DifficultyModifiers modifiers{};

    constexpr bool operator==(const DifficultyProfile& other) const noexcept {
        return schema_version == other.schema_version &&
               id == other.id &&
               modifiers == other.modifiers;
    }

    constexpr bool operator!=(const DifficultyProfile& other) const noexcept {
        return !(*this == other);
    }
};

struct LocalizedDifficultyText {
    std::string_view name{};
    std::string_view description{};
    bool is_rtl = false;
};

struct DifficultyParseResult {
    DifficultyError error = DifficultyError::none;
    std::string message{};

    constexpr bool ok() const noexcept {
        return error == DifficultyError::none;
    }
};

// ---------------------------------------------------------------------------
// Built-in Profiles, Clamping & Validation
// ---------------------------------------------------------------------------

// Story: drain 7500/10000, regen 12500/10000, AI -1500/-1000,
// rival GK -1000, XP 12500, halftime +1000. Hard: drain 11500/9000,
// regen 9000/11000, AI +1500/+1000, rival GK +1000, XP 10000,
// halftime -500. These are optional authored curves, not ROM observations.
// custom yields identity modifiers; unknown ids remain invalid (never Original).
DifficultyProfile builtin_difficulty_profile(DifficultyProfileId id) noexcept;
DifficultyProfile make_custom_difficulty_profile(const DifficultyModifiers& raw_modifiers) noexcept;
DifficultyModifiers clamp_difficulty_modifiers(const DifficultyModifiers& raw) noexcept;

DifficultyError validate_difficulty_modifiers(const DifficultyModifiers& modifiers) noexcept;
DifficultyError validate_difficulty_profile(const DifficultyProfile& profile) noexcept;

bool has_rom_faithful_modifiers(const DifficultyModifiers& modifiers) noexcept;
bool is_rom_faithful_default(const DifficultyProfile& profile) noexcept;

// ---------------------------------------------------------------------------
// Deterministic Integer Scaling & Gameplay Modifier Application
// ---------------------------------------------------------------------------

// Scales base_value by scale_bps / 10000 using 64-bit integer arithmetic with
// half-up rounding and saturation to UINT32_MAX. Exact identity at 10000 bps.
std::uint32_t apply_scale_bps(std::uint32_t base_value, std::uint16_t scale_bps) noexcept;

// Applies signed basis-point bias (in [-10000, +10000]) to a base chance in [0, 10000],
// clamping the resulting chance to [0, 10000]. Exact identity at 0 bps.
std::uint16_t apply_chance_bias_bps(std::uint16_t base_chance_bps, std::int16_t bias_bps) noexcept;

// Applies stamina drain scale for home (is_home=true) or away (is_home=false).
std::uint16_t apply_stamina_drain(
    std::uint16_t base_drain,
    const DifficultyProfile& profile,
    bool is_home) noexcept;

// Applies passive stamina regeneration scale for home or away.
std::uint16_t apply_passive_regen(
    std::uint16_t base_regen,
    const DifficultyProfile& profile,
    bool is_home) noexcept;

// Applies rival/AI goalkeeper reaction modifier: scales base_stat by
// (10000 + gk_reaction_modifier_bps) / 10000, clamped to UINT16_MAX.
std::uint16_t apply_gk_reaction(
    std::uint16_t base_stat,
    const DifficultyProfile& profile) noexcept;

// Applies XP gain scale (clamped to UINT32_MAX).
std::uint32_t apply_xp_gain(
    std::uint32_t base_xp,
    const DifficultyProfile& profile) noexcept;

// Returns current_stamina + base_recovery + signed bonus
// (max_stamina * halftime_recovery_bonus_bps / 10000), clamped to [0, max_stamina].
// Signed bonus division truncates toward zero. Application helpers assume a
// validated profile; they saturate even if passed an unvalidated modifier.
std::uint16_t apply_halftime_recovery(
    std::uint16_t current_stamina,
    std::uint16_t max_stamina,
    std::uint16_t base_recovery,
    const DifficultyProfile& profile) noexcept;

// ---------------------------------------------------------------------------
// Save-Header / Online-Handshake Ruleset Fingerprint (64-bit FNV-1a)
// ---------------------------------------------------------------------------

// Computes a deterministic, endian-independent 64-bit FNV-1a fingerprint over
// schema version (u16), profile id (u8), then modifier fields in declaration
// order (each u16, signed values encoded modulo 65536), all little-endian.
// No padding, text or locale is hashed. This is an identity check, not security.
std::uint64_t compute_ruleset_fingerprint(const DifficultyProfile& profile) noexcept;

// Strict online/replay ruleset agreement: both profiles must be valid, have
// identical id and modifiers, and produce identical non-zero fingerprints.
bool profiles_agree_for_online(
    const DifficultyProfile& local_profile,
    const DifficultyProfile& remote_profile) noexcept;

bool fingerprints_agree_for_online(
    std::uint64_t local_fingerprint,
    std::uint64_t remote_fingerprint) noexcept;

std::string format_fingerprint_hex(std::uint64_t fingerprint);

// Atomic hex parser: requires exactly 16 hex digits; leaves out_fingerprint
// untouched on failure.
bool parse_fingerprint_hex(std::string_view hex, std::uint64_t& out_fingerprint) noexcept;

// ---------------------------------------------------------------------------
// Names, Error Strings & Trilingual Localization (EN / AR RTL / JA)
// ---------------------------------------------------------------------------

std::string_view difficulty_profile_id_name(DifficultyProfileId id) noexcept;
bool parse_difficulty_profile_id(std::string_view name, DifficultyProfileId& out_id) noexcept;
std::string_view difficulty_error_name(DifficultyError error) noexcept;

LocalizedDifficultyText localized_profile_text(
    DifficultyProfileId id,
    DifficultyLocale locale) noexcept;

// ---------------------------------------------------------------------------
// Atomic Text & JSON Serialization / Deserialization
// ---------------------------------------------------------------------------

// Serializes a DifficultyProfile to deterministic UTF-8 JSON including its
// canonical lowercase hex ruleset_fingerprint. Invalid profiles serialize to
// an empty string. JSON is flat: schema_version, id, the nine modifier keys,
// ruleset_fingerprint. Every field is required by both parsers.
std::string serialize_difficulty_profile_json(const DifficultyProfile& profile);

// Strictly parses UTF-8 JSON into out_profile. On any malformed input,
// unknown/duplicate/missing field, out-of-range value, builtin mismatch, or
// fingerprint mismatch, returns an error and leaves out_profile unchanged.
DifficultyParseResult deserialize_difficulty_profile_json(
    std::string_view json_utf8,
    DifficultyProfile& out_profile);

// Serializes a DifficultyProfile to compact line-oriented key=value text.
std::string serialize_difficulty_profile_text(const DifficultyProfile& profile);

// Strictly parses key=value text into out_profile with atomic error semantics.
DifficultyParseResult deserialize_difficulty_profile_text(
    std::string_view text,
    DifficultyProfile& out_profile);

} // namespace captain::agy
