#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

// Player type flags layered on top of Classic/Rebirth profiles.
// 32 (0x20) matches Jun Misugi's fragile-stamina modifier in Classic energy.cpp.
inline constexpr std::uint32_t kClassicPlayerFlagNone = 0u;
inline constexpr std::uint32_t kClassicPlayerFlagGoalkeeper = 1u << 0;
inline constexpr std::uint32_t kClassicPlayerFlagCaptain = 1u << 1;
inline constexpr std::uint32_t kClassicPlayerFlagAlternate = 1u << 2;
inline constexpr std::uint32_t kClassicPlayerFlagFragileStamina = 1u << 5; // 32

// Ball-height eligibility bitmask for special moves (matches Classic ball_variant 0/1/2).
inline constexpr std::uint8_t kClassicBallHeightGround = 1u << 0; // 1 (ball_height == 0)
inline constexpr std::uint8_t kClassicBallHeightLow = 1u << 1;    // 2 (ball_height == 1)
inline constexpr std::uint8_t kClassicBallHeightHigh = 1u << 2;   // 4 (ball_height == 2)
inline constexpr std::uint8_t kClassicBallHeightAny =
    kClassicBallHeightGround | kClassicBallHeightLow | kClassicBallHeightHigh; // 7

inline constexpr std::uint32_t kClassicModSchemaVersion = 1u;
inline constexpr std::uint8_t kClassicModMaxLevel = 127u;
inline constexpr std::uint8_t kClassicModMaxTeamId = 63u;
inline constexpr std::uint8_t kClassicModMaxStageIndex = 33u;
inline constexpr std::uint8_t kClassicModMaxFormationId = 15u;
inline constexpr std::uint8_t kClassicModMaxAiStrategyId = 15u;
inline constexpr std::uint8_t kClassicModMaxBlowAwayCap = 11u;
inline constexpr std::uint16_t kClassicModMaxBaseGuts = 9999u;
inline constexpr std::uint16_t kClassicModMaxGutsPerLevel = 500u;
inline constexpr std::uint16_t kClassicModMaxSkillStat = 255u;
inline constexpr std::uint16_t kClassicModMaxSkillPerLevel = 64u;
inline constexpr std::uint8_t kClassicModMaxGrowthStepLevels = 16u;
inline constexpr std::uint16_t kClassicModMaxMoveCost = 9999u;
inline constexpr std::uint16_t kClassicModMaxMovePower = 9999u;
inline constexpr std::uint16_t kClassicModMaxHalfLengthTicks = 3600u;

enum class ClassicModTargetMode : std::uint8_t {
    classic_override = 0,
    rebirth_mod = 1
};

enum class ClassicMoveCategory : std::uint8_t {
    shot = 0,
    pass = 1,
    dribble = 2,
    one_two = 3,
    tackle = 4,
    block = 5,
    intercept = 6,
    keeper_punch = 7,
    keeper_catch = 8
};

enum class ClassicModTiePolicy : std::uint8_t {
    extra_time_and_penalties = 0,
    penalties_immediately = 1,
    allow_draw = 2
};

// Trilingual UTF-8 text bundle ("en", "ar", "ja").
struct ClassicModTrilingualText {
    std::string en{};
    std::string ar{};
    std::string ja{};

    bool has_any() const noexcept;
    std::string_view pick(std::string_view language_code) const noexcept;
};

bool operator==(const ClassicModTrilingualText& lhs, const ClassicModTrilingualText& rhs) noexcept;
bool operator!=(const ClassicModTrilingualText& lhs, const ClassicModTrilingualText& rhs) noexcept;

struct ClassicModRgbColor {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

bool operator==(const ClassicModRgbColor& lhs, const ClassicModRgbColor& rhs) noexcept;
bool operator!=(const ClassicModRgbColor& lhs, const ClassicModRgbColor& rhs) noexcept;

struct ClassicEvaluatedPlayerStats {
    std::uint8_t actor_id = 0;
    std::uint8_t level = 0;
    std::uint32_t player_type_flags = 0;
    std::uint16_t guts = 0;
    std::uint16_t dribble = 0;
    std::uint16_t pass = 0;
    std::uint16_t shot = 0;
    std::uint16_t tackle = 0;
    std::uint16_t block = 0;
    std::uint16_t intercept = 0;
    std::uint16_t speed = 0;
    std::uint16_t punch = 0;
    std::uint16_t catch_stat = 0;
    std::uint16_t reaction = 0;
};

bool operator==(const ClassicEvaluatedPlayerStats& lhs, const ClassicEvaluatedPlayerStats& rhs) noexcept;
bool operator!=(const ClassicEvaluatedPlayerStats& lhs, const ClassicEvaluatedPlayerStats& rhs) noexcept;

struct ClassicPlayerMod {
    std::uint8_t actor_id = 0; // 1..255
    ClassicModTrilingualText display_name{};
    std::uint32_t player_type_flags = 0; // e.g., kClassicPlayerFlagFragileStamina (32)
    std::uint16_t base_guts = 0;         // 1..9999
    std::uint16_t guts_per_level = 0;    // 0..500
    std::uint16_t dribble = 0;           // 0..255
    std::uint16_t pass = 0;              // 0..255
    std::uint16_t shot = 0;              // 0..255
    std::uint16_t tackle = 0;            // 0..255
    std::uint16_t block = 0;             // 0..255
    std::uint16_t intercept = 0;         // 0..255
    std::uint16_t speed = 0;             // 0..255
    std::uint16_t punch = 0;             // 0..255 (GK)
    std::uint16_t catch_stat = 0;        // 0..255 (GK, JSON key "catch")
    std::uint16_t reaction = 0;          // 0..255 (GK)
    std::uint16_t dribble_per_level = 0;
    std::uint16_t pass_per_level = 0;
    std::uint16_t shot_per_level = 0;
    std::uint16_t tackle_per_level = 0;
    std::uint16_t block_per_level = 0;
    std::uint16_t intercept_per_level = 0;
    std::uint16_t speed_per_level = 0;
    std::uint16_t punch_per_level = 0;
    std::uint16_t catch_per_level = 0;
    std::uint16_t reaction_per_level = 0;
    std::uint8_t growth_step_levels = 1; // 1..16; gain = (level * per_level) / growth_step_levels
    std::string portrait_sprite_key{};
};

bool operator==(const ClassicPlayerMod& lhs, const ClassicPlayerMod& rhs) noexcept;
bool operator!=(const ClassicPlayerMod& lhs, const ClassicPlayerMod& rhs) noexcept;

struct ClassicSpecialMoveMod {
    std::uint16_t move_id = 0; // 1..65535
    ClassicMoveCategory category = ClassicMoveCategory::shot;
    ClassicModTrilingualText move_name{};
    std::uint16_t stamina_cost = 0;
    std::uint16_t base_power = 0;
    std::uint8_t blow_away_cap = 0;   // 0..11
    std::uint8_t ball_height_mask = kClassicBallHeightGround; // non-empty subset of ground|low|high (1..7)
    std::optional<std::uint8_t> required_actor_id{};          // nullopt = any actor; else 1..255
    std::vector<std::uint8_t> required_partner_actor_ids{};   // combo partners (Twin Shot, Golden Trio, Skylab)
    std::string cutscene_id{};
    std::string sfx_id{};
};

bool operator==(const ClassicSpecialMoveMod& lhs, const ClassicSpecialMoveMod& rhs) noexcept;
bool operator!=(const ClassicSpecialMoveMod& lhs, const ClassicSpecialMoveMod& rhs) noexcept;

struct ClassicTeamMod {
    std::uint8_t team_id = 0; // 0..63
    ClassicModTrilingualText team_name{};
    std::uint8_t formation_id = 0;
    std::uint8_t ai_strategy_id = 0;
    std::array<std::uint8_t, 11> starting_actor_ids{}; // slot 0 = GK, slots 1..10 = outfield; all 11 unique & 1..255
    std::vector<std::uint8_t> bench_actor_ids{};       // unique & disjoint from starting_actor_ids
    ClassicModRgbColor primary_rgb{};
    ClassicModRgbColor secondary_rgb{};
};

bool operator==(const ClassicTeamMod& lhs, const ClassicTeamMod& rhs) noexcept;
bool operator!=(const ClassicTeamMod& lhs, const ClassicTeamMod& rhs) noexcept;

struct ClassicStageOverride {
    std::uint8_t stage_index = 0;         // 0..33
    std::uint8_t opponent_team_id = 0;    // 0..63
    std::uint16_t half_length_ticks = 180;
    ClassicModTiePolicy tie_policy = ClassicModTiePolicy::extra_time_and_penalties;
    std::string bgm_track_id{};
};

bool operator==(const ClassicStageOverride& lhs, const ClassicStageOverride& rhs) noexcept;
bool operator!=(const ClassicStageOverride& lhs, const ClassicStageOverride& rhs) noexcept;

struct ClassicAssetPackBindings {
    std::map<std::string, std::string> sprite_sheets{}; // key -> relative .png path
    std::map<std::string, std::string> audio_tracks{};  // key -> relative .wav/.ogg path
    std::map<std::string, std::string> scene_files{};   // key -> relative .json path
};

bool operator==(const ClassicAssetPackBindings& lhs, const ClassicAssetPackBindings& rhs) noexcept;
bool operator!=(const ClassicAssetPackBindings& lhs, const ClassicAssetPackBindings& rhs) noexcept;

struct ClassicModJsonError {
    std::size_t line = 1;
    std::size_t column = 1;
    std::string message{};
};

class ClassicModParseError : public std::invalid_argument {
public:
    ClassicModParseError(std::size_t line, std::size_t column, const std::string& detail);

    std::size_t line() const noexcept { return line_; }
    std::size_t column() const noexcept { return column_; }
    const std::string& detail() const noexcept { return detail_; }

private:
    std::size_t line_ = 1;
    std::size_t column_ = 1;
    std::string detail_{};
};

// Pure C++17 data-driven mod pack manifest for Classic overrides and Rebirth mods.
struct ClassicModPackManifest {
    std::uint32_t schema_version = kClassicModSchemaVersion;
    std::string mod_id{};
    std::string version{};
    ClassicModTrilingualText title{};
    ClassicModTrilingualText description{};
    std::string author{};
    ClassicModTargetMode target_mode = ClassicModTargetMode::classic_override;

    std::vector<ClassicPlayerMod> players{};
    std::vector<ClassicSpecialMoveMod> special_moves{};
    std::vector<ClassicTeamMod> teams{};
    std::vector<ClassicStageOverride> stage_overrides{};
    ClassicAssetPackBindings assets{};

    // Validates path safety, duplicate IDs, 11-player lineup uniqueness, and stat bounds.
    // Throws std::invalid_argument on the first error.
    void validate() const;

    // Non-throwing diagnostic collection of all validation issues.
    std::vector<std::string> collect_validation_errors() const;

    const ClassicPlayerMod* find_player(std::uint8_t actor_id) const noexcept;
    const ClassicSpecialMoveMod* find_special_move(std::uint16_t move_id) const noexcept;
    const ClassicTeamMod* find_team(std::uint8_t team_id) const noexcept;
    const ClassicStageOverride* find_stage_override(std::uint8_t stage_index) const noexcept;

    // Evaluates deterministic integer stats for actor_id at level (0..127).
    ClassicEvaluatedPlayerStats evaluate_player_stats_at_level(std::uint8_t actor_id, std::uint8_t level) const;
    std::optional<ClassicEvaluatedPlayerStats> try_evaluate_player_stats_at_level(
        std::uint8_t actor_id,
        std::uint8_t level) const noexcept;

    // Computes effective move stamina cost, applying the +50% fragile-stamina surcharge when
    // actor_id carries kClassicPlayerFlagFragileStamina (32), mirroring Classic Misugi rules.
    std::uint16_t effective_move_stamina_cost(
        std::uint16_t move_id,
        std::uint8_t actor_id,
        bool is_home_side = true) const;

    // Returns all special moves matching actor_id, category, ball_height (0=ground, 1=low, 2=high),
    // active teammate combo partners on pitch, and current stamina.
    std::vector<ClassicSpecialMoveMod> find_eligible_special_moves(
        std::uint8_t actor_id,
        ClassicMoveCategory cat,
        std::uint8_t ball_height,
        const std::vector<std::uint8_t>& active_teammates_on_pitch,
        std::uint16_t current_stamina) const;

    // Layers this manifest's overrides on top of a validated base manifest.
    ClassicModPackManifest layered_over(const ClassicModPackManifest& base) const;

    // Deterministic canonical JSON serialization.
    std::string to_json(int indent = 2) const;

    // Deterministic IEEE 802.3 CRC-32 across all semantic manifest fields for replay/online sync.
    std::uint32_t content_hash_crc32() const;
};

bool operator==(const ClassicModPackManifest& lhs, const ClassicModPackManifest& rhs) noexcept;
bool operator!=(const ClassicModPackManifest& lhs, const ClassicModPackManifest& rhs) noexcept;

// Parses and validates a ClassicModPackManifest from UTF-8 JSON.
// Throws ClassicModParseError (with 1-based line/column) on syntax, UTF-8, schema, or validation errors.
ClassicModPackManifest parse_classic_mod_pack_json(std::string_view json_text);

// Atomic parse + validate: out_manifest is untouched if parsing or validation fails.
bool try_parse_classic_mod_pack_json(
    std::string_view json_text,
    ClassicModPackManifest& out_manifest,
    ClassicModJsonError& out_error);

// Strictly checks that path is a safe portable relative path (rejects empty, '..', '.', '\\',
// drive letters, ':', leading '/', '//', '~', and control chars).
bool is_safe_classic_mod_relative_path(std::string_view path) noexcept;

// Resolves relative_path inside mod_root while rejecting symlink/junction traversal and directory escape.
std::filesystem::path resolve_safe_classic_mod_asset_path(
    const std::filesystem::path& mod_root,
    std::string_view relative_path,
    bool require_existing_regular_file = true);

// Validates manifest lexically and checks every declared asset binding on disk against mod_root.
void validate_classic_mod_assets_on_disk(
    const ClassicModPackManifest& manifest,
    const std::filesystem::path& mod_root,
    bool require_all_present = true);

std::string_view to_string(ClassicModTargetMode mode) noexcept;
std::optional<ClassicModTargetMode> parse_classic_mod_target_mode(std::string_view text) noexcept;

std::string_view to_string(ClassicMoveCategory category) noexcept;
std::optional<ClassicMoveCategory> parse_classic_move_category(std::string_view text) noexcept;

std::string_view to_string(ClassicModTiePolicy policy) noexcept;
std::optional<ClassicModTiePolicy> parse_classic_mod_tie_policy(std::string_view text) noexcept;

} // namespace captain
