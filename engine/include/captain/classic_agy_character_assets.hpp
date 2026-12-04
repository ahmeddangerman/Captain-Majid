#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

// IDs 0..255 replace classic characters; 256..UINT32_MAX are new characters.
// This module contains references only: no ROM, filesystem, renderer, or audio IO.
using CharacterId = std::uint32_t;
using SpecialMoveId = std::uint32_t;

enum class CharacterLanguage : std::uint8_t { en, ar, ja };
enum class FieldAnimation : std::uint8_t {
    idle, run, dribble, shoot, pass, tackle, block, intercept, stunned, celebrate
};
enum class PortraitExpression : std::uint8_t {
    neutral, determined, shocked, shouting, smiling, exhausted
};

struct CharacterDisplayNames {
    // UTF-8 in logical order. Empty names inherit from the next layer.
    std::string en;
    std::string ar;
    std::string ja;
};

struct CharacterDisplayName {
    std::string text;
    // Arabic remains logical UTF-8; the consuming text renderer performs shaping.
    bool right_to_left = false;
};

struct CharacterAnimationClip {
    std::vector<std::string> frames;
    std::uint32_t frame_ticks = 1;
    bool loop = true;
};

struct SpecialMoveAssetOverrides {
    // Absent fields inherit independently. An explicitly empty path is invalid.
    std::optional<std::string> visual;
    std::optional<std::string> sfx;
    std::optional<std::string> bgm;
};

struct CharacterAssetProfile {
    CharacterId character_id = 0;
    CharacterDisplayNames names;
    // Extensible semantic slots (e.g. jersey, shorts, socks), packed RRGGBBAA.
    // A zero/transparent color is a real override, never an inheritance marker.
    std::map<std::string, std::uint32_t> kit_palette;
    std::map<FieldAnimation, CharacterAnimationClip> field_clips;
    std::map<PortraitExpression, std::string> portraits;
    // Named cinema layers (e.g. background, face, foreground); each inherits alone.
    std::map<std::string, std::string> cinema_layers;
    std::map<SpecialMoveId, SpecialMoveAssetOverrides> special_moves;

    CharacterDisplayName display_name(CharacterLanguage language) const;
};

struct CharacterAssetCatalog {
    // Input order is immaterial. Duplicate IDs are rejected, not overwritten.
    std::vector<CharacterAssetProfile> characters;
};

// Strict portable relative paths with '/' separators. Rejects traversal, device
// names, Windows aliases/ADS, encoded paths, and ROM/patch/executable extensions,
// case-insensitively, including disguised extensions in any component.
// Lexical only: a downstream file loader must separately enforce its root and
// symlink/junction policy. This module never opens the referenced asset.
bool is_safe_character_asset_path(std::string_view path) noexcept;

// Throws std::invalid_argument on invalid UTF-8, paths, enums, clips, or bounds.
void validate_character_asset_profile(const CharacterAssetProfile& profile);
void validate_character_asset_catalog(const CharacterAssetCatalog& catalog);

// Version 1 JSON: {"version":1,"characters":[{"id":0,"names":{"en":"",
// "ar":"","ja":""},"kit_palette":{},"field_clips":{},"portraits":{},
// "cinema_layers":{},"special_moves":{}}]}. All profile fields except id are
// optional on input. Clip objects require frames, frame_ticks, loop. Enum map
// keys use the enumerator spelling above; special-move keys are decimal IDs.
// Resource limits: 8 MiB JSON, depth 32, 262144 value nodes, 4096 characters,
// 4096 frames per clip/entries per extensible map, 1024-byte names, 512-byte
// ASCII portable paths, and 64-byte ASCII alphanumeric/underscore/hyphen keys.
// Canonical output must also fit the JSON limits, even for compact input.
// Unknown/duplicate members, lossy numbers, invalid UTF-8, excessive resources,
// duplicate IDs and trailing input are rejected. No third-party dependencies.
CharacterAssetCatalog parse_character_asset_catalog_json(std::string_view json);
std::string serialize_character_asset_catalog_json(const CharacterAssetCatalog& catalog);

// On any reported error the destination is unchanged; error receives a diagnostic.
// Success clears error. Keep the diagnostic string separate from the destination.
bool try_parse_character_asset_catalog_json(
    std::string_view json, CharacterAssetCatalog& destination, std::string& error);
bool try_serialize_character_asset_catalog_json(
    const CharacterAssetCatalog& catalog, std::string& destination, std::string& error);

// 64-bit FNV-1a of canonical UTF-8 JSON, including version and every semantic field.
// Character order and JSON input whitespace/member order do not affect the hash.
std::uint64_t character_asset_catalog_fingerprint(const CharacterAssetCatalog& catalog);

class CharacterAssetResolver {
public:
    // Owned, validated snapshots. classic_default is a reusable base for any ID,
    // including new characters. Its character_id does not restrict inheritance.
    CharacterAssetResolver(
        CharacterAssetProfile classic_default,
        CharacterAssetCatalog character_profiles = {},
        CharacterAssetCatalog custom_pack = {});

    // Catalog form also preserves distinct classic defaults for individual IDs.
    // The shared fallback supplies missing keys and defaults for new characters.
    CharacterAssetResolver(
        CharacterAssetCatalog classic_defaults,
        CharacterAssetCatalog character_profiles,
        CharacterAssetCatalog custom_pack,
        CharacterAssetProfile shared_fallback);

    // Per-key priority: custom_pack -> character_profile -> classic_default.
    // A present clip replaces the entire lower clip; move fields merge separately.
    // Composition retains all union keys; persistence limits apply on JSON export.
    CharacterAssetProfile resolve(CharacterId id) const;
    // Search the requested expression across all layers before falling back to
    // the resolved neutral expression. Missing assets return nullopt.
    std::optional<std::string> resolve_portrait(CharacterId id, PortraitExpression expression) const;
    std::optional<std::string> resolve_cinema_layer(CharacterId id, std::string_view layer) const;
    SpecialMoveAssetOverrides resolve_special_move(CharacterId id, SpecialMoveId move) const;

private:
    CharacterAssetProfile classic_default_;
    CharacterAssetCatalog classic_defaults_;
    CharacterAssetCatalog character_profiles_;
    CharacterAssetCatalog custom_pack_;
};

struct CharacterAnimationSample {
    std::string frame;
    std::size_t frame_index = 0;
    // Nonlooping clips hold the last frame; finished starts AFTER its full dwell.
    bool finished = false;
};

// Absolute elapsed ticks since this action began. No accumulated clocks, random
// state, or tick * duration multiplication; UINT64_MAX is supported exactly.
CharacterAnimationSample evaluate_character_animation_clip(
    const CharacterAnimationClip& clip, std::uint64_t elapsed_ticks);

class CharacterAnimationController {
public:
    explicit CharacterAnimationController(CharacterAssetResolver resolver);
    // Missing actions return nullopt; there is no implicit idle/action change.
    std::optional<CharacterAnimationSample> at_tick(
        CharacterId id, FieldAnimation action, std::uint64_t elapsed_ticks) const;

private:
    CharacterAssetResolver resolver_;
};

} // namespace captain::agy
