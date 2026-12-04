#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace captain {

// Difficulty / balance profile for data-driven Classic & Rebirth rulesets.
// `original` selects 100% NES-exact math (including 16-bit numerator wrap
// and 8-bit saturation) when all rule fields match the original baseline.
enum class ClassicDifficultyPreset : std::uint8_t {
    original = 0,
    story = 1,
    hard = 2,
    custom = 3
};

enum class ClassicFieldZone : std::uint8_t {
    defense = 0,
    midfield = 1,
    attack = 2
};

struct ClassicAiZoneWeights {
    std::uint16_t shot_weight = 0;
    std::uint16_t pass_weight = 0;
    std::uint16_t dribble_weight = 0;
    std::uint16_t one_two_weight = 0;
    std::uint16_t special_move_aggression_permille = 0;
    std::uint16_t keeper_rush_aggression_permille = 0;

    bool operator==(const ClassicAiZoneWeights& other) const noexcept;
    bool operator!=(const ClassicAiZoneWeights& other) const noexcept;
};

struct ClassicAiBehaviorWeights {
    ClassicAiZoneWeights defense{0u, 60u, 30u, 10u, 150u, 100u};
    ClassicAiZoneWeights midfield{10u, 45u, 30u, 15u, 250u, 200u};
    ClassicAiZoneWeights attack{55u, 20u, 15u, 10u, 450u, 500u};

    bool operator==(const ClassicAiBehaviorWeights& other) const noexcept;
    bool operator!=(const ClassicAiBehaviorWeights& other) const noexcept;
};

struct ClassicRulesetValidation {
    bool valid = false;
    std::string error{};
    std::string field{};
};

// Self-contained JSON value representation supporting comments (// and /* */),
// numbers, booleans, null, UTF-8 strings with escapes/surrogate pairs, arrays,
// and objects. Used by ClassicLogicRuleset serialization and editor tooling.
enum class ClassicJsonType : std::uint8_t {
    null_value = 0,
    boolean = 1,
    number = 2,
    string = 3,
    array = 4,
    object = 5
};

struct ClassicJsonValue {
    ClassicJsonType type = ClassicJsonType::null_value;
    bool bool_value = false;
    std::int64_t int_value = 0;
    std::uint64_t uint_value = 0;
    double number_value = 0.0;
    bool is_integer = false;
    bool is_unsigned_integer = false;
    std::string string_value{};
    std::vector<ClassicJsonValue> array_value{};
    std::vector<std::pair<std::string, ClassicJsonValue>> object_value{};
    std::size_t line = 0;
    std::size_t column = 0;

    const ClassicJsonValue* find(std::string_view key) const noexcept;
    std::string dump(int indent = 2) const;

    bool operator==(const ClassicJsonValue& other) const noexcept;
    bool operator!=(const ClassicJsonValue& other) const noexcept;
};

struct ClassicJsonParseResult {
    bool ok = false;
    ClassicJsonValue root{};
    std::string error{};
    std::size_t line = 0;
    std::size_t column = 0;
};

ClassicJsonParseResult parse_classic_json(std::string_view json_text);
std::string dump_classic_json(const ClassicJsonValue& value, int indent = 2);

// Data-driven gameplay, stamina, clock, speed, and AI logic ruleset for
// Classic and Rebirth matches. Defaults match original NES Captain Tsubasa II.
struct ClassicLogicRuleset {
    static constexpr std::uint32_t current_schema_version = 1u;

    std::uint32_t schema_version = current_schema_version;
    ClassicDifficultyPreset preset = ClassicDifficultyPreset::original;

    // Duel & Contact Math
    std::uint16_t field_contact_numerator = 64u;
    std::uint16_t keeper_save_numerator = 192u;
    std::uint16_t blow_away_power_threshold = 160u;
    std::uint16_t foul_base_chance_permille = 250u;
    std::uint16_t critical_save_bonus = 64u;

    // Stamina & Recovery (Misugi type 32 is the authentic fragile actor)
    std::uint16_t dribble_stamina_cost_normal = 3u;
    std::uint16_t dribble_stamina_cost_fragile = 5u;
    std::uint16_t passive_regen_normal = 2u;
    std::uint16_t passive_regen_fragile = 1u;
    std::uint16_t fragile_special_surcharge_percent = 50u;
    std::uint16_t halftime_recovery_percent = 100u;

    // Clock & Match Structure
    std::uint16_t regulation_half_ticks_normal = 180u;
    std::uint16_t regulation_half_ticks_long = 210u;
    std::uint16_t extra_time_half_ticks = 90u;
    std::uint16_t added_time_max_ticks = 12u;
    bool enable_extra_time = true;
    bool enable_penalty_shootout = true;
    std::uint8_t penalty_initial_rounds = 5u;

    // Movement & Pass Tuning
    std::uint16_t carrier_speed_scale_permille = 1000u;
    std::uint16_t defender_speed_scale_permille = 1000u;
    std::uint16_t pass_speed_scale_permille = 1000u;
    std::uint16_t shot_power_decay_per_step = 0u;

    // AI Behavior Weights (Per-Zone: Defense / Midfield / Attack)
    ClassicAiBehaviorWeights ai_behavior{};

    static ClassicLogicRuleset from_preset(ClassicDifficultyPreset preset);

    // True only when preset is `original` and every parameter matches NES defaults.
    bool is_original_exact() const noexcept;

    // Pure evaluation helpers: preserve NES 16-bit numerator wrap and 8-bit
    // saturation when is_original_exact() is true; use non-wrapping 64-bit
    // intermediate math saturated to uint16_t otherwise.
    std::uint16_t evaluate_field_contact_ratio(
        std::uint16_t incoming_power,
        std::uint16_t defender_strength) const noexcept;
    std::uint16_t evaluate_keeper_save_ratio(
        std::uint16_t incoming_power,
        std::uint16_t keeper_strength) const noexcept;
    std::uint16_t apply_fragile_stamina_cost(
        std::uint16_t base_cost,
        bool is_fragile_actor) const noexcept;

    // Signed stamina change applied per dribble tick (-cost).
    int compute_dribble_stamina_delta(bool is_fragile_actor) const noexcept;
    // Signed stamina recovered per passive regen tick (+regen).
    int compute_passive_stamina_regen(bool is_fragile_actor) const noexcept;

    // Additional deterministic tuning helpers aligned with captain_core.
    std::uint16_t compute_halftime_recovery_amount(
        std::uint16_t max_stamina,
        bool is_fragile_actor,
        std::uint8_t period = 1u) const noexcept;
    std::uint16_t scale_carrier_speed(std::uint16_t base_speed) const noexcept;
    std::uint16_t scale_defender_speed(std::uint16_t base_speed) const noexcept;
    std::uint16_t scale_pass_speed(std::uint16_t base_speed) const noexcept;
    std::uint16_t apply_shot_power_decay(
        std::uint16_t incoming_power,
        std::uint16_t flight_steps) const noexcept;
    bool exceeds_blow_away_threshold(std::uint16_t incoming_power) const noexcept;
    bool triggers_foul_roll(
        std::uint8_t random_byte,
        bool in_keeper_area = false) const noexcept;
    const ClassicAiZoneWeights& ai_zone(ClassicFieldZone zone) const noexcept;

    // Platform-independent IEEE CRC-32 over canonical little-endian fields
    // for save, replay, and online handshake ruleset verification.
    std::uint32_t deterministic_crc32() const noexcept;

    ClassicRulesetValidation validate() const;
    std::string to_json(int indent = 2) const;

    bool operator==(const ClassicLogicRuleset& other) const noexcept;
    bool operator!=(const ClassicLogicRuleset& other) const noexcept;
};

struct ClassicRulesetParseResult {
    bool ok = false;
    ClassicLogicRuleset ruleset{};
    std::string error{};
    std::size_t line = 0;
    std::size_t column = 0;
};

ClassicLogicRuleset make_classic_logic_ruleset(ClassicDifficultyPreset preset);
std::string_view classic_difficulty_preset_name(ClassicDifficultyPreset preset) noexcept;
std::optional<ClassicDifficultyPreset> parse_classic_difficulty_preset(std::string_view name) noexcept;

// Atomic JSON parser/merger on top of `original` (or preset specified in JSON).
// On syntax, type, unknown-key, duplicate-key, or range error, `ok` is false,
// `error` describes the reason, and `line`/`column` point to the source token.
ClassicRulesetParseResult parse_classic_logic_ruleset_json(std::string_view json_text);

// Atomic JSON parser/merger on top of a caller-supplied base ruleset.
ClassicRulesetParseResult parse_classic_logic_ruleset_json(
    std::string_view json_text,
    const ClassicLogicRuleset& base_ruleset);

// Atomically parses and validates `json_text` on top of `target`; `target` is
// untouched if parsing or validation fails.
bool apply_classic_logic_ruleset_json(
    ClassicLogicRuleset& target,
    std::string_view json_text,
    std::string* error_out = nullptr,
    std::size_t* line_out = nullptr,
    std::size_t* column_out = nullptr);

} // namespace captain
