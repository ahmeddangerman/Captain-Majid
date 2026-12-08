#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "captain/chr_tile.hpp"
#include "captain/classic_agy_sprite_pack.hpp"

namespace captain {

inline constexpr std::size_t kCt2ChrRomBytes = 131072u;
inline constexpr std::size_t kCt2ChrTileCount = 8192u;
inline constexpr std::size_t kCt2Chr1kBankCount = 128u;
inline constexpr std::size_t kCt2ChrTilesPer1kBank = 64u;
inline constexpr std::size_t kCt2TeamCount = 34u;

enum class Ct2GameplayPaletteId : std::uint8_t {
    field_match = 0,
    stadium_daylight = 1,
    duel_closeup = 2,
    action_speedlines = 3,
    pitch_twilight = 4,
    goal_net_keeper = 5,
};

enum class Ct2SpriteCategory : std::uint8_t {
    player = 0,
    keeper = 1,
    ball = 2,
    fx = 3,
    pitch_tile = 4,
};

enum class Ct2BgTilemapId : std::uint8_t {
    stadium_crowd_strip = 0,
    turf_field_lines = 1,
    goal_net_frame = 2,
    duel_closeup_backdrop = 3,
    shot_speedlines_backdrop = 4,
};

struct Ct2GameplayPaletteSpec {
    Ct2GameplayPaletteId id = Ct2GameplayPaletteId::field_match;
    std::string_view key{};
    std::uint8_t rom_bg_palette_index = 0u;
    std::array<ClassicNesSubpaletteIndices, 4> bg_palettes{};
    std::array<ClassicNesSubpaletteIndices, 4> spr_palettes{};
};

struct Ct2TeamKitPaletteSpec {
    std::uint8_t team_id = 0u;      // Engine stage/team index 0..33 (Stages 1..34)
    std::uint8_t rom_team_id = 3u;  // ROM $BA87 index (stage + 3)
    bool has_rom_generic_keeper_override = false;
    std::array<std::uint8_t, 5> rom_outfielder_raw{}; // ROM Bank 21 $B6C7[team_id]
    std::array<std::uint8_t, 5> rom_keeper_raw{};     // ROM Bank 21 $B767[team_id]
    std::array<std::uint8_t, 2> rom_field_mini{};     // ROM Bank 21 $BA87[(team_id+3)*2]
    ClassicNesSubpaletteIndices away_field_subpalette{};
    ClassicNesSubpaletteIndices away_keeper_subpalette{};
    ClassicNesSubpaletteIndices home_field_subpalette{};
    ClassicNesSubpaletteIndices home_keeper_subpalette{};
};

struct Ct2OamSliceSpec {
    std::size_t tile_index = 0u;
    int offset_x = 0;
    int offset_y = 0;
    std::uint8_t palette_index = 0u;
    bool behind_background = false;
    bool flip_x = false;
    bool flip_y = false;
    bool tall_8x16 = false;
};

struct Ct2MetaspriteSpec {
    std::string_view key{};
    Ct2SpriteCategory category = Ct2SpriteCategory::player;
    int width = 16;
    int height = 16;
    int anchor_x = 8;
    int anchor_y = 8;
    bool is_keeper = false;
    std::size_t min_chr_tiles_required = 0u;
    const Ct2OamSliceSpec* slices = nullptr;
    std::size_t slice_count = 0u;
};

struct Ct2BgTilemapCell {
    std::size_t tile_index = 0u;
    std::uint8_t palette_index = 0u;
    bool flip_x = false;
    bool flip_y = false;
};

struct Ct2BgTilemapSpec {
    Ct2BgTilemapId id = Ct2BgTilemapId::stadium_crowd_strip;
    std::string_view key{};
    Ct2GameplayPaletteId default_palette = Ct2GameplayPaletteId::field_match;
    int cols = 0;
    int rows = 0;
    std::size_t min_chr_tiles_required = 0u;
    const Ct2BgTilemapCell* cells = nullptr;
    std::size_t cell_count = 0u;
};

// Zero-allocation read-only catalog views.
std::size_t ct2_gameplay_palette_count() noexcept;
const Ct2GameplayPaletteSpec& ct2_gameplay_palette(Ct2GameplayPaletteId id) noexcept;
const Ct2GameplayPaletteSpec* find_ct2_gameplay_palette(std::string_view key) noexcept;

std::size_t ct2_team_kit_palette_count() noexcept;
const Ct2TeamKitPaletteSpec* find_ct2_team_kit_palette(std::uint8_t team_id) noexcept;
const Ct2TeamKitPaletteSpec& ct2_team_kit_palette(std::uint8_t team_id);
ClassicTeamKit build_ct2_team_kit(std::uint8_t team_id, bool away_team);

std::size_t ct2_metasprite_count() noexcept;
const Ct2MetaspriteSpec* ct2_metasprite_at(std::size_t index) noexcept;
const Ct2MetaspriteSpec* find_ct2_metasprite(std::string_view key) noexcept;

std::size_t ct2_bg_tilemap_count() noexcept;
const Ct2BgTilemapSpec& ct2_bg_tilemap(Ct2BgTilemapId id) noexcept;
const Ct2BgTilemapSpec* ct2_bg_tilemap_at(std::size_t index) noexcept;
const Ct2BgTilemapSpec* find_ct2_bg_tilemap(std::string_view key) noexcept;

// Resolves a 4-slot ChrPalette array for a gameplay preset, optionally applying team-kit tinting to SPR slot 0.
std::array<ChrPalette, 4> build_ct2_bg_chr_palettes(Ct2GameplayPaletteId palette_id) noexcept;
std::array<ChrPalette, 4> build_ct2_spr_chr_palettes(
    Ct2GameplayPaletteId palette_id,
    std::uint8_t team_id = 0u,
    bool away_team = true,
    bool keeper = false);

// Zero-allocation atomic validation & rendering helpers. Throw cleanly before mutating output if no ROM / insufficient CHR tiles.
void validate_ct2_chr_tiles_for_metasprite(const Ct2MetaspriteSpec& spec, std::size_t loaded_tile_count);
void validate_ct2_chr_tiles_for_bg_tilemap(const Ct2BgTilemapSpec& spec, std::size_t loaded_tile_count);

void blit_ct2_metasprite_argb32(
    Argb32SurfaceView surface,
    const ChrTile* chr_tiles,
    std::size_t chr_tile_count,
    const Ct2MetaspriteSpec& spec,
    int dst_x,
    int dst_y,
    const std::array<ChrPalette, 4>& palettes,
    bool flip_x = false,
    bool flip_y = false,
    int scale = 1);

void blit_ct2_bg_tilemap_argb32(
    Argb32SurfaceView surface,
    const ChrTile* chr_tiles,
    std::size_t chr_tile_count,
    const Ct2BgTilemapSpec& spec,
    int dst_x,
    int dst_y,
    const std::array<ChrPalette, 4>& palettes,
    int scale = 1);

// Registers default CT2 CHR/OAM metasprite & background tilemap entries onto a ClassicSpritePackRenderer.
// When require_full_rom is true, throws atomically unless all 8192 CT2 CHR tiles are loaded.
// When require_full_rom is false, throws atomically if no CHR tiles are loaded, otherwise registers all entries covered by loaded tiles.
// Returns total number of CHR sprite entries registered.
std::size_t register_default_ct2_chr_catalog(
    ClassicSpritePackRenderer& renderer,
    bool require_full_rom = true);

} // namespace captain
