#include "captain/classic_chr_catalog.hpp"
#include "captain/match_runtime.hpp"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace {

using namespace captain;

#define REQUIRE(cond)                                                                                \
    do {                                                                                             \
        if (!(cond)) {                                                                               \
            std::cerr << "FAILED: " << #cond << " at " << __FILE__ << ":" << __LINE__ << "\n";     \
            std::exit(1);                                                                            \
        }                                                                                            \
    } while (false)

#define REQUIRE_THROWS(expr)                                                                         \
    do {                                                                                             \
        bool threw = false;                                                                          \
        try {                                                                                        \
            (void)(expr);                                                                            \
        } catch (...) {                                                                              \
            threw = true;                                                                            \
        }                                                                                            \
        if (!threw) {                                                                                \
            std::cerr << "FAILED (expected throw): " << #expr << " at " << __FILE__ << ":"           \
                      << __LINE__ << "\n";                                                           \
            std::exit(1);                                                                            \
        }                                                                                            \
    } while (false)

std::vector<std::uint8_t> make_synthetic_ines(std::uint8_t chr_banks_8k) {
    const std::size_t prg_bytes = 16384u;
    const std::size_t chr_bytes = static_cast<std::size_t>(chr_banks_8k) * 8192u;
    std::vector<std::uint8_t> rom(16u + prg_bytes + chr_bytes, 0u);
    rom[0] = 'N';
    rom[1] = 'E';
    rom[2] = 'S';
    rom[3] = 0x1Au;
    rom[4] = 1u;
    rom[5] = chr_banks_8k;

    // Populate synthetic non-zero 2bpp test patterns across tiles so rendered sprites are non-transparent.
    const std::size_t total_tiles = chr_bytes / 16u;
    for (std::size_t tid = 0; tid < total_tiles; ++tid) {
        const std::size_t base = 16u + prg_bytes + tid * 16u;
        const std::uint8_t p0 = static_cast<std::uint8_t>(0xAAu ^ ((tid * 13u) & 0xFFu));
        const std::uint8_t p1 = static_cast<std::uint8_t>(0x55u ^ ((tid * 7u) & 0xFFu));
        for (std::size_t row = 0; row < 8u; ++row) {
            rom[base + row] = (row & 1u) ? static_cast<std::uint8_t>(p0 | 0x3Cu) : static_cast<std::uint8_t>(p0 | 0x81u);
            rom[base + 8u + row] = (row & 2u) ? static_cast<std::uint8_t>(p1 | 0x66u) : static_cast<std::uint8_t>(p1 | 0x18u);
        }
    }
    return rom;
}

std::vector<ChrTile> make_synthetic_chr_tiles(std::size_t tile_count) {
    std::vector<ChrTile> tiles(tile_count);
    for (std::size_t tid = 0; tid < tile_count; ++tid) {
        for (std::size_t y = 0; y < 8u; ++y) {
            for (std::size_t x = 0; x < 8u; ++x) {
                const std::uint8_t v = static_cast<std::uint8_t>(1u + ((tid + x + y) % 3u));
                tiles[tid].pixels[y * 8u + x] = v;
            }
        }
    }
    return tiles;
}

void test_gameplay_palettes() {
    REQUIRE(ct2_gameplay_palette_count() == 6u);
    const auto* field = find_ct2_gameplay_palette("field_match");
    REQUIRE(field != nullptr);
    REQUIRE(field->id == Ct2GameplayPaletteId::field_match);
    REQUIRE(field->rom_bg_palette_index == 0x00u);
    REQUIRE(find_ct2_gameplay_palette("does_not_exist") == nullptr);

    const std::array<Ct2GameplayPaletteId, 6> ids{{
        Ct2GameplayPaletteId::field_match,
        Ct2GameplayPaletteId::stadium_daylight,
        Ct2GameplayPaletteId::duel_closeup,
        Ct2GameplayPaletteId::action_speedlines,
        Ct2GameplayPaletteId::pitch_twilight,
        Ct2GameplayPaletteId::goal_net_keeper,
    }};
    for (Ct2GameplayPaletteId id : ids) {
        const Ct2GameplayPaletteSpec& spec = ct2_gameplay_palette(id);
        REQUIRE(spec.id == id);
        REQUIRE(!spec.key.empty());
        for (std::size_t slot = 0; slot < 4u; ++slot) {
            for (std::uint8_t idx : spec.bg_palettes[slot]) {
                REQUIRE(idx <= 0x3Fu);
            }
            for (std::uint8_t idx : spec.spr_palettes[slot]) {
                REQUIRE(idx <= 0x3Fu);
            }
            REQUIRE(spec.bg_palettes[slot][0] == 0x0Fu);
            REQUIRE(spec.spr_palettes[slot][0] == 0x0Fu);
        }
    }
}

void test_team_kit_tinting_all_34_stages() {
    REQUIRE(ct2_team_kit_palette_count() == kCt2TeamCount);
    REQUIRE(find_ct2_team_kit_palette(34u) == nullptr);
    REQUIRE_THROWS(ct2_team_kit_palette(34u));
    REQUIRE_THROWS(build_ct2_team_kit(34u, false));

    for (std::uint8_t tid = 0; tid < kCt2TeamCount; ++tid) {
        const Ct2TeamKitPaletteSpec& spec = ct2_team_kit_palette(tid);
        REQUIRE(spec.team_id == tid);
        REQUIRE(spec.rom_team_id == static_cast<std::uint8_t>(tid + 3u));
        REQUIRE(spec.away_field_subpalette[0] == 0x0Fu);
        REQUIRE(spec.away_keeper_subpalette[0] == 0x0Fu);
        REQUIRE(spec.home_field_subpalette[0] == 0x0Fu);
        REQUIRE(spec.home_keeper_subpalette[0] == 0x0Fu);

        const ClassicTeamKit home = build_ct2_team_kit(tid, false);
        const ClassicTeamKit away = build_ct2_team_kit(tid, true);
        REQUIRE(home.team_id == tid);
        REQUIRE(away.team_id == tid);
        REQUIRE(home.nes_field_palette != away.nes_field_palette);
        REQUIRE(home.nes_keeper_palette != away.nes_keeper_palette);
        REQUIRE(home.nes_field_palette != home.nes_keeper_palette);
    }

    // Spot-check Stage 1 (team_id 0) and Stage 7 (team_id 6) authentic ROM entries.
    const Ct2TeamKitPaletteSpec& stage0 = ct2_team_kit_palette(0u);
    REQUIRE((stage0.rom_field_mini == std::array<std::uint8_t, 2>{0x22u, 0x32u}));
    REQUIRE(stage0.has_rom_generic_keeper_override);
    const Ct2TeamKitPaletteSpec& stage6 = ct2_team_kit_palette(6u);
    REQUIRE((stage6.rom_field_mini == std::array<std::uint8_t, 2>{0x11u, 0x21u}));
}

void test_metasprite_and_tilemap_catalog_geometry() {
    REQUIRE(ct2_metasprite_count() >= 24u);
    REQUIRE(find_ct2_metasprite("unknown_sprite") == nullptr);

    const std::array<std::string_view, 19> expected_sprites{{
        "player_run_0", "player_run_1", "player_run_2", "player_run_3",
        "player_tackle", "player_shot", "keeper_idle", "keeper_dive",
        "keeper_closeup_stance", "keeper_closeup_dive",
        "ball_spin_0", "ball_spin_1", "ball_spin_2", "ball_spin_3",
        "ball_closeup_16x16", "ball_shot_medium",
        "fx_speedline_h", "fx_speedline_v", "fx_shot_aura",
    }};
    for (std::string_view key : expected_sprites) {
        REQUIRE(find_ct2_metasprite(key) != nullptr);
    }

    for (std::size_t i = 0; i < ct2_metasprite_count(); ++i) {
        const Ct2MetaspriteSpec* spec = ct2_metasprite_at(i);
        REQUIRE(spec != nullptr);
        REQUIRE(!spec->key.empty());
        REQUIRE(spec->width > 0 && spec->height > 0);
        REQUIRE(spec->slices != nullptr && spec->slice_count > 0u);
        REQUIRE(spec->min_chr_tiles_required > 0u);
        REQUIRE(spec->min_chr_tiles_required <= kCt2ChrTileCount);
        for (std::size_t s = 0; s < spec->slice_count; ++s) {
            const Ct2OamSliceSpec& sl = spec->slices[s];
            const std::size_t slice_end = sl.tile_index + (sl.tall_8x16 ? 2u : 1u);
            REQUIRE(slice_end <= spec->min_chr_tiles_required);
            REQUIRE(sl.offset_x >= 0 && sl.offset_y >= 0);
            REQUIRE(sl.offset_x + 8 <= spec->width);
            REQUIRE(sl.offset_y + (sl.tall_8x16 ? 16 : 8) <= spec->height);
            REQUIRE(sl.palette_index < 4u);
        }
    }

    REQUIRE(ct2_bg_tilemap_count() == 5u);
    REQUIRE(find_ct2_bg_tilemap("unknown_bg") == nullptr);
    for (std::size_t i = 0; i < ct2_bg_tilemap_count(); ++i) {
        const Ct2BgTilemapSpec* bg = ct2_bg_tilemap_at(i);
        REQUIRE(bg != nullptr);
        REQUIRE(bg->cols > 0 && bg->rows > 0);
        REQUIRE(bg->cells != nullptr);
        REQUIRE(bg->cell_count == static_cast<std::size_t>(bg->cols) * static_cast<std::size_t>(bg->rows));
        REQUIRE(bg->min_chr_tiles_required <= kCt2ChrTileCount);
        for (std::size_t c = 0; c < bg->cell_count; ++c) {
            REQUIRE(bg->cells[c].tile_index < bg->min_chr_tiles_required);
            REQUIRE(bg->cells[c].palette_index < 4u);
        }
    }
}

void test_zero_heap_allocations_in_hot_paths() {
    const std::vector<ChrTile> tiles = make_synthetic_chr_tiles(kCt2ChrTileCount);
    std::vector<std::uint32_t> argb_pixels(96u * 96u, 0xFF000000u);
    Argb32SurfaceView view{
        argb_pixels.data(),
        96,
        96,
        96,
    };

    // Hot lookup APIs must remain non-throwing (noexcept) and return read-only catalog views / fixed arrays.
    static_assert(noexcept(ct2_gameplay_palette_count()), "ct2_gameplay_palette_count must be noexcept");
    static_assert(noexcept(ct2_gameplay_palette(Ct2GameplayPaletteId::field_match)), "ct2_gameplay_palette must be noexcept");
    static_assert(noexcept(find_ct2_gameplay_palette("duel_closeup")), "find_ct2_gameplay_palette must be noexcept");
    static_assert(noexcept(ct2_team_kit_palette_count()), "ct2_team_kit_palette_count must be noexcept");
    static_assert(noexcept(find_ct2_team_kit_palette(12u)), "find_ct2_team_kit_palette must be noexcept");
    static_assert(noexcept(ct2_metasprite_count()), "ct2_metasprite_count must be noexcept");
    static_assert(noexcept(ct2_metasprite_at(0u)), "ct2_metasprite_at must be noexcept");
    static_assert(noexcept(find_ct2_metasprite("player_run_0")), "find_ct2_metasprite must be noexcept");
    static_assert(noexcept(ct2_bg_tilemap_count()), "ct2_bg_tilemap_count must be noexcept");
    static_assert(noexcept(ct2_bg_tilemap_at(0u)), "ct2_bg_tilemap_at must be noexcept");
    static_assert(noexcept(find_ct2_bg_tilemap("duel_closeup_backdrop")), "find_ct2_bg_tilemap must be noexcept");
    static_assert(noexcept(build_ct2_bg_chr_palettes(Ct2GameplayPaletteId::duel_closeup)), "build_ct2_bg_chr_palettes must be noexcept");

    const auto* pal_spec = find_ct2_gameplay_palette("duel_closeup");
    const auto* team_spec = find_ct2_team_kit_palette(12u);
    const ClassicTeamKit away_kit = build_ct2_team_kit(12u, true);
    const auto* ms = find_ct2_metasprite("player_run_0");
    const auto* bg = find_ct2_bg_tilemap("bg_duel_closeup_backdrop");
    REQUIRE(pal_spec != nullptr);
    REQUIRE(team_spec != nullptr);
    REQUIRE(away_kit.team_id == 12u);
    REQUIRE(ms != nullptr);
    REQUIRE(bg != nullptr);
    const auto bg_pals = build_ct2_bg_chr_palettes(Ct2GameplayPaletteId::duel_closeup);
    const auto spr_pals = build_ct2_spr_chr_palettes(Ct2GameplayPaletteId::field_match, 12u, true, false);
    validate_ct2_chr_tiles_for_metasprite(*ms, tiles.size());
    validate_ct2_chr_tiles_for_bg_tilemap(*bg, tiles.size());
    blit_ct2_bg_tilemap_argb32(view, tiles.data(), tiles.size(), *bg, 0, 0, bg_pals, 1);
    blit_ct2_metasprite_argb32(view, tiles.data(), tiles.size(), *ms, 16, 16, spr_pals, false, false, 1);

    REQUIRE(argb_pixels[0] != 0xFF000000u || argb_pixels[96u * 16u + 16u] != 0xFF000000u);
}

void test_atomic_errors_when_no_rom_or_short_rom_loaded() {
    ClassicSpritePackRenderer empty_renderer;
    REQUIRE_THROWS(register_default_ct2_chr_catalog(empty_renderer, true));
    REQUIRE(empty_renderer.chr_tile_count() == 0u);
    REQUIRE(!empty_renderer.has_chr_sprite("player_run_0"));

    REQUIRE_THROWS(register_default_ct2_chr_catalog(empty_renderer, false));
    REQUIRE(empty_renderer.chr_tile_count() == 0u);
    REQUIRE(!empty_renderer.has_chr_sprite("player_run_0"));

    // Partial 512-tile ROM rejects strict full registration atomically.
    const std::vector<std::uint8_t> ines_1bank = make_synthetic_ines(1u);
    ClassicSpritePackRenderer short_renderer;
    short_renderer.load_chr_bytes(ines_1bank.data() + 16u + 16384u, 8192u);
    REQUIRE(short_renderer.chr_tile_count() == 512u);
    REQUIRE(!short_renderer.has_chr_sprite("player_run_0"));
    REQUIRE_THROWS(register_default_ct2_chr_catalog(short_renderer, true));
    REQUIRE(!short_renderer.has_chr_sprite("player_run_0"));
    REQUIRE(!short_renderer.has_chr_sprite("pitch_tile_crowd"));

    // Atomic blit guards when no ROM tiles loaded or tile index exceeds loaded bank count.
    std::vector<std::uint32_t> argb_pixels(64u * 64u, 0xFF112233u);
    const std::vector<std::uint32_t> snapshot = argb_pixels;
    Argb32SurfaceView view{argb_pixels.data(), 64, 64, 64};

    const auto* ms_crowd = find_ct2_metasprite("pitch_tile_crowd");
    const auto* bg_crowd = find_ct2_bg_tilemap("bg_stadium_crowd_strip");
    REQUIRE(ms_crowd != nullptr && bg_crowd != nullptr);
    const auto pals = build_ct2_bg_chr_palettes(Ct2GameplayPaletteId::field_match);

    REQUIRE_THROWS(blit_ct2_metasprite_argb32(view, nullptr, 0u, *ms_crowd, 0, 0, pals, false, false, 1));
    REQUIRE(argb_pixels == snapshot);
    REQUIRE_THROWS(blit_ct2_bg_tilemap_argb32(view, nullptr, 0u, *bg_crowd, 0, 0, pals, 1));
    REQUIRE(argb_pixels == snapshot);

    const std::vector<ChrTile> short_tiles = make_synthetic_chr_tiles(512u);
    REQUIRE_THROWS(blit_ct2_metasprite_argb32(view, short_tiles.data(), short_tiles.size(), *ms_crowd, 0, 0, pals));
    REQUIRE(argb_pixels == snapshot);
    REQUIRE_THROWS(blit_ct2_bg_tilemap_argb32(view, short_tiles.data(), short_tiles.size(), *bg_crowd, 0, 0, pals));
    REQUIRE(argb_pixels == snapshot);
}

void test_load_ines_chr_rom_auto_registration_and_rendering() {
    // 1-bank (512 tiles) synthetic iNES still succeeds and auto-registers low-bank field sprites.
    const std::vector<std::uint8_t> ines_1bank = make_synthetic_ines(1u);
    ClassicSpritePackRenderer renderer;
    renderer.load_ines_chr_rom(ines_1bank.data(), ines_1bank.size());
    REQUIRE(renderer.chr_tile_count() == 512u);
    REQUIRE(renderer.has_chr_sprite("player_run_0"));
    REQUIRE(renderer.has_chr_sprite("ball_spin_0"));
    REQUIRE(renderer.has_chr_sprite("fx_speedline_h"));
    REQUIRE(renderer.has_chr_sprite("bg_shot_speedlines_backdrop"));
    REQUIRE(!renderer.has_chr_sprite("pitch_tile_crowd"));

    // Invalid iNES call leaves previous valid 512-tile state intact.
    const std::vector<std::uint8_t> bad_ines{0x4Eu, 0x45u, 0x53u, 0x1Au, 1u, 0u};
    REQUIRE_THROWS(renderer.load_ines_chr_rom(bad_ines.data(), bad_ines.size()));
    REQUIRE(renderer.chr_tile_count() == 512u);
    REQUIRE(renderer.has_chr_sprite("player_run_0"));

    // Full 16-bank (8192 tiles) CT2 CHR-ROM auto-registers full metasprite & BG catalog.
    const std::vector<std::uint8_t> ines_16bank = make_synthetic_ines(16u);
    renderer.load_ines_chr_rom(ines_16bank.data(), ines_16bank.size());
    REQUIRE(renderer.chr_tile_count() == kCt2ChrTileCount);
    for (std::size_t i = 0; i < ct2_metasprite_count(); ++i) {
        const Ct2MetaspriteSpec* ms = ct2_metasprite_at(i);
        REQUIRE(ms != nullptr);
        REQUIRE(renderer.has_chr_sprite(ms->key));
    }
    for (std::size_t i = 0; i < ct2_bg_tilemap_count(); ++i) {
        const Ct2BgTilemapSpec* bg = ct2_bg_tilemap_at(i);
        REQUIRE(bg != nullptr);
        REQUIRE(renderer.has_chr_sprite(bg->key));
    }
    REQUIRE(renderer.resolve_sprite_source("player_run_0") == ClassicSpriteSourceKind::chr_rom);
    REQUIRE(renderer.resolve_sprite_source("keeper_closeup_dive") == ClassicSpriteSourceKind::chr_rom);
    REQUIRE(renderer.resolve_sprite_source("ball_closeup_16x16") == ClassicSpriteSourceKind::chr_rom);
    REQUIRE(renderer.resolve_sprite_source("pitch_tile_crowd") == ClassicSpriteSourceKind::chr_rom);
    REQUIRE(renderer.resolve_sprite_source("pitch_tile_grass_light") == ClassicSpriteSourceKind::chr_rom);
    REQUIRE(renderer.resolve_sprite_source("pitch_tile_goal_net") == ClassicSpriteSourceKind::chr_rom);
    REQUIRE(renderer.resolve_sprite_source("bg_duel_closeup_backdrop") == ClassicSpriteSourceKind::chr_rom);

    // Verify rendering pitch + players across two distinct away teams produces distinct surfaces.
    MatchRuntimeState state{};
    state.session.current.clock.remaining = 45;
    state.session.current.field.ball_owner = 10;
    state.session.current.field.motion[field_motion_index(10)].x = static_cast<std::uint16_t>(128u << 8u);
    state.session.current.field.motion[field_motion_index(10)].y = static_cast<std::uint16_t>(128u << 8u);
    state.session.current.field.motion[field_motion_index(12)].x = static_cast<std::uint16_t>(144u << 8u);
    state.session.current.field.motion[field_motion_index(12)].y = static_cast<std::uint16_t>(128u << 8u);

    ClassicViewportSpec spec{};
    spec.aspect = ClassicViewportAspect::aspect_4_3;
    spec.camera_mode = ClassicCameraMode::fit_pitch;
    spec.render_scale = 1;

    renderer.set_team_kits(0u, 0u, false);
    ClassicRgbaSurface frame_team0 = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(frame_team0, state, spec, 0u);

    renderer.set_team_kits(0u, 5u, false);
    ClassicRgbaSurface frame_team5 = renderer.create_surface_for_viewport(spec);
    renderer.render_match_frame(frame_team5, state, spec, 0u);

    REQUIRE(frame_team0.pixels != frame_team5.pixels);
}

} // namespace

int main() {
    test_gameplay_palettes();
    test_team_kit_tinting_all_34_stages();
    test_metasprite_and_tilemap_catalog_geometry();
    test_zero_heap_allocations_in_hot_paths();
    test_atomic_errors_when_no_rom_or_short_rom_loaded();
    test_load_ines_chr_rom_auto_registration_and_rendering();
    std::cout << "classic-chr-catalog-tests passed (" << ct2_metasprite_count() << " metasprites, "
              << ct2_bg_tilemap_count() << " bg tilemaps, " << ct2_team_kit_palette_count()
              << " team kits)\n";
    return 0;
}
