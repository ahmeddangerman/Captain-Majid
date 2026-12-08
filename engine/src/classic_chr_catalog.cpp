#include "captain/classic_chr_catalog.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace captain {
namespace {

// Authentic CT2 gameplay palettes extracted from ROM Bank 31 ($FBCC) & Bank 20 ($83A6).
// Zero ROM pixel bytes; only 2C02 NES master palette index tuples (0x00..0x3F).
constexpr std::array<Ct2GameplayPaletteSpec, 6> kGameplayPalettes{{
    {
        Ct2GameplayPaletteId::field_match,
        "field_match",
        0x00u,
        {{
            {0x0Fu, 0x00u, 0x00u, 0x30u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x2Au, 0x1Au, 0x30u},
            {0x0Fu, 0x1Au, 0x18u, 0x30u},
        }},
        {{
            {0x0Fu, 0x30u, 0x11u, 0x36u}, // Slot 0: team-tinted players/keepers
            {0x0Fu, 0x36u, 0x25u, 0x30u}, // Slot 1: crowd/stands
            {0x0Fu, 0x2Au, 0x1Au, 0x30u}, // Slot 2: turf/grass + white chalk lines
            {0x0Fu, 0x30u, 0x00u, 0x20u}, // Slot 3: soccer ball / goal net / speedlines FX
        }},
    },
    {
        Ct2GameplayPaletteId::stadium_daylight,
        "stadium_daylight",
        0x01u,
        {{
            {0x0Fu, 0x21u, 0x10u, 0x30u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x19u, 0x00u, 0x2Au},
            {0x0Fu, 0x21u, 0x3Au, 0x1Au},
        }},
        {{
            {0x0Fu, 0x30u, 0x11u, 0x36u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x2Au, 0x19u, 0x30u},
            {0x0Fu, 0x30u, 0x10u, 0x20u},
        }},
    },
    {
        Ct2GameplayPaletteId::duel_closeup,
        "duel_closeup",
        0x02u,
        {{
            {0x0Fu, 0x1Au, 0x10u, 0x30u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x21u, 0x31u, 0x30u},
            {0x0Fu, 0x21u, 0x10u, 0x30u},
        }},
        {{
            {0x0Fu, 0x30u, 0x11u, 0x36u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x2Au, 0x1Au, 0x30u},
            {0x0Fu, 0x30u, 0x21u, 0x20u},
        }},
    },
    {
        Ct2GameplayPaletteId::action_speedlines,
        "action_speedlines",
        0x03u,
        {{
            {0x0Fu, 0x0Fu, 0x0Fu, 0x30u},
            {0x0Fu, 0x21u, 0x30u, 0x31u},
            {0x0Fu, 0x21u, 0x30u, 0x37u},
            {0x0Fu, 0x21u, 0x30u, 0x37u},
        }},
        {{
            {0x0Fu, 0x30u, 0x11u, 0x36u},
            {0x0Fu, 0x21u, 0x30u, 0x31u},
            {0x0Fu, 0x21u, 0x30u, 0x37u},
            {0x0Fu, 0x30u, 0x21u, 0x37u},
        }},
    },
    {
        Ct2GameplayPaletteId::pitch_twilight,
        "pitch_twilight",
        0x06u,
        {{
            {0x0Fu, 0x1Au, 0x18u, 0x30u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x21u, 0x31u, 0x30u},
            {0x0Fu, 0x3Au, 0x1Au, 0x1Au},
        }},
        {{
            {0x0Fu, 0x30u, 0x11u, 0x36u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x1Au, 0x18u, 0x30u},
            {0x0Fu, 0x30u, 0x10u, 0x20u},
        }},
    },
    {
        Ct2GameplayPaletteId::goal_net_keeper,
        "goal_net_keeper",
        0x07u,
        {{
            {0x0Fu, 0x1Au, 0x10u, 0x30u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x0Fu, 0x21u, 0x07u},
            {0x0Fu, 0x21u, 0x36u, 0x30u},
        }},
        {{
            {0x0Fu, 0x28u, 0x1Au, 0x36u},
            {0x0Fu, 0x36u, 0x25u, 0x30u},
            {0x0Fu, 0x1Au, 0x10u, 0x30u},
            {0x0Fu, 0x30u, 0x10u, 0x20u},
        }},
    },
}};

struct RawTeamPaletteEntry {
    std::array<std::uint8_t, 5> outfielder;
    std::array<std::uint8_t, 5> keeper;
    std::array<std::uint8_t, 2> field_mini;
};

// ROM Bank 21 $B6C7 (outfielder), $B767 (keeper), $BA87[3..36] (field mini) for Stages 1..34 (team_id 0..33).
constexpr std::array<RawTeamPaletteEntry, kCt2TeamCount> kRawTeamPalettes{{
    {{{0x15, 0x0F, 0x32, 0x30, 0x30}}, {{0x15, 0x31, 0x28, 0x1B, 0x30}}, {{0x22, 0x32}}}, // Stage  1 (id 0)
    {{{0x36, 0x0F, 0x14, 0x30, 0x30}}, {{0x36, 0x0F, 0x22, 0x25, 0x30}}, {{0x14, 0x24}}}, // Stage  2 (id 1)
    {{{0x26, 0x00, 0x2C, 0x16, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x1C, 0x2C}}}, // Stage  3 (id 2)
    {{{0x15, 0x0F, 0x29, 0x30, 0x30}}, {{0x36, 0x09, 0x26, 0x33, 0x30}}, {{0x19, 0x3A}}}, // Stage  4 (id 3)
    {{{0x26, 0x0F, 0x00, 0x30, 0x30}}, {{0x36, 0x25, 0x31, 0x27, 0x30}}, {{0x00, 0x10}}}, // Stage  5 (id 4)
    {{{0x15, 0x0F, 0x16, 0x00, 0x30}}, {{0x15, 0x0F, 0x37, 0x22, 0x30}}, {{0x06, 0x15}}}, // Stage  6 (id 5)
    {{{0x36, 0x0F, 0x11, 0x37, 0x30}}, {{0x36, 0x11, 0x19, 0x29, 0x30}}, {{0x11, 0x21}}}, // Stage  7 (id 6)
    {{{0x36, 0x0F, 0x19, 0x30, 0x30}}, {{0x36, 0x05, 0x19, 0x27, 0x30}}, {{0x09, 0x19}}}, // Stage  8 (id 7)
    {{{0x36, 0x0F, 0x12, 0x31, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x12, 0x22}}}, // Stage  9 (id 8)
    {{{0x36, 0x0F, 0x30, 0x24, 0x30}}, {{0x36, 0x00, 0x16, 0x2C, 0x30}}, {{0x31, 0x30}}}, // Stage 10 (id 9)
    {{{0x36, 0x0F, 0x37, 0x30, 0x30}}, {{0x36, 0x01, 0x16, 0x16, 0x30}}, {{0x27, 0x37}}}, // Stage 11 (id 10)
    {{{0x36, 0x0F, 0x00, 0x0F, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x00, 0x10}}}, // Stage 12 (id 11)
    {{{0x35, 0x27, 0x16, 0x16, 0x30}}, {{0x36, 0x26, 0x10, 0x27, 0x30}}, {{0x06, 0x15}}}, // Stage 13 (id 12)
    {{{0x36, 0x0F, 0x31, 0x30, 0x30}}, {{0x26, 0x0F, 0x0F, 0x00, 0x30}}, {{0x32, 0x31}}}, // Stage 14 (id 13)
    {{{0x35, 0x27, 0x30, 0x29, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x31, 0x30}}}, // Stage 15 (id 14)
    {{{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x06, 0x15}}}, // Stage 16 (id 15)
    {{{0x27, 0x00, 0x23, 0x30, 0x30}}, {{0x35, 0x27, 0x2B, 0x28, 0x30}}, {{0x23, 0x33}}}, // Stage 17 (id 16)
    {{{0x36, 0x00, 0x37, 0x16, 0x30}}, {{0x36, 0x0F, 0x25, 0x0B, 0x30}}, {{0x27, 0x37}}}, // Stage 18 (id 17)
    {{{0x27, 0x0F, 0x29, 0x19, 0x30}}, {{0x27, 0x0F, 0x23, 0x26, 0x30}}, {{0x19, 0x3A}}}, // Stage 19 (id 18)
    {{{0x36, 0x0F, 0x27, 0x16, 0x30}}, {{0x36, 0x0C, 0x3C, 0x15, 0x30}}, {{0x26, 0x27}}}, // Stage 20 (id 19)
    {{{0x27, 0x0F, 0x11, 0x11, 0x30}}, {{0x27, 0x01, 0x30, 0x10, 0x30}}, {{0x11, 0x21}}}, // Stage 21 (id 20)
    {{{0x36, 0x0F, 0x11, 0x16, 0x30}}, {{0x36, 0x11, 0x30, 0x2B, 0x30}}, {{0x11, 0x21}}}, // Stage 22 (id 21)
    {{{0x15, 0x0F, 0x30, 0x29, 0x30}}, {{0x15, 0x0F, 0x30, 0x25, 0x30}}, {{0x31, 0x30}}}, // Stage 23 (id 22)
    {{{0x35, 0x37, 0x30, 0x16, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x31, 0x30}}}, // Stage 24 (id 23)
    {{{0x35, 0x27, 0x37, 0x37, 0x30}}, {{0x36, 0x26, 0x37, 0x00, 0x30}}, {{0x27, 0x37}}}, // Stage 25 (id 24)
    {{{0x35, 0x0F, 0x30, 0x26, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x31, 0x30}}}, // Stage 26 (id 25)
    {{{0x35, 0x37, 0x11, 0x30, 0x30}}, {{0x35, 0x37, 0x16, 0x29, 0x30}}, {{0x11, 0x21}}}, // Stage 27 (id 26)
    {{{0x36, 0x0F, 0x29, 0x16, 0x30}}, {{0x36, 0x24, 0x30, 0x15, 0x30}}, {{0x19, 0x3A}}}, // Stage 28 (id 27)
    {{{0x36, 0x37, 0x30, 0x11, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x31, 0x30}}}, // Stage 29 (id 28)
    {{{0x35, 0x37, 0x26, 0x30, 0x30}}, {{0x36, 0x25, 0x30, 0x38, 0x30}}, {{0x16, 0x26}}}, // Stage 30 (id 29)
    {{{0x35, 0x0F, 0x31, 0x0F, 0x30}}, {{0x36, 0x16, 0x00, 0x10, 0x30}}, {{0x32, 0x31}}}, // Stage 31 (id 30)
    {{{0x35, 0x27, 0x30, 0x0F, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x31, 0x30}}}, // Stage 32 (id 31)
    {{{0x15, 0x31, 0x28, 0x1B, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x27, 0x37}}}, // Stage 33 (id 32)
    {{{0x36, 0x0F, 0x22, 0x25, 0x30}}, {{0x00, 0x00, 0x00, 0x00, 0x00}}, {{0x36, 0x27}}}, // Stage 34 (id 33)
}};

constexpr bool is_zero_palette(const std::array<std::uint8_t, 5>& p) noexcept {
    return p[0] == 0u && p[1] == 0u && p[2] == 0u && p[3] == 0u && p[4] == 0u;
}

constexpr Ct2TeamKitPaletteSpec make_team_kit_spec(std::size_t idx) noexcept {
    const RawTeamPaletteEntry& raw = kRawTeamPalettes[idx];
    const bool has_gk = !is_zero_palette(raw.keeper);
    const std::uint8_t skin = raw.outfielder[0] != 0u ? raw.outfielder[0] : std::uint8_t{0x36u};
    const std::uint8_t away_primary = raw.field_mini[1];
    const std::uint8_t away_secondary = raw.field_mini[0];
    const ClassicNesSubpaletteIndices away_field{
        0x0Fu,
        away_primary,
        away_secondary,
        skin,
    };

    const ClassicNesSubpaletteIndices away_keeper = has_gk
        ? ClassicNesSubpaletteIndices{
              0x0Fu,
              raw.keeper[2],
              raw.keeper[3],
              raw.keeper[0] != 0u ? raw.keeper[0] : std::uint8_t{0x36u},
          }
        : ClassicNesSubpaletteIndices{0x0Fu, 0x28u, 0x19u, 0x36u};

    // Home team (Nankatsu/Sao Paulo/Japan): crisp white/blue, switching to crimson/white if away shares blue+white.
    const bool away_clashes_blue =
        (away_field[1] == 0x30u && away_field[2] == 0x11u) ||
        (away_field[1] == 0x21u && away_field[2] == 0x11u) ||
        (away_field[1] == 0x31u && away_field[2] == 0x12u) ||
        (away_field[1] == 0x32u && away_field[2] == 0x22u);
    const ClassicNesSubpaletteIndices home_field = away_clashes_blue
        ? ClassicNesSubpaletteIndices{0x0Fu, 0x30u, 0x16u, 0x36u}
        : ClassicNesSubpaletteIndices{0x0Fu, 0x30u, 0x11u, 0x36u};

    const ClassicNesSubpaletteIndices home_keeper =
        (away_keeper[1] == 0x27u && away_keeper[2] == 0x0Fu)
            ? ClassicNesSubpaletteIndices{0x0Fu, 0x2Au, 0x1Bu, 0x36u}
            : ClassicNesSubpaletteIndices{0x0Fu, 0x27u, 0x0Fu, 0x36u};

    return Ct2TeamKitPaletteSpec{
        static_cast<std::uint8_t>(idx),
        static_cast<std::uint8_t>(idx + 3u),
        has_gk,
        raw.outfielder,
        raw.keeper,
        raw.field_mini,
        away_field,
        away_keeper,
        home_field,
        home_keeper,
    };
}

template <std::size_t... Is>
constexpr std::array<Ct2TeamKitPaletteSpec, kCt2TeamCount> build_all_team_kits(std::index_sequence<Is...>) noexcept {
    return {{make_team_kit_spec(Is)...}};
}

constexpr std::array<Ct2TeamKitPaletteSpec, kCt2TeamCount> kTeamKitPalettes =
    build_all_team_kits(std::make_index_sequence<kCt2TeamCount>{});

// Authentic CT2 CHR OAM slice layouts (tiles verified against Japanese-base-md5-77012436.nes).
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPlayerRun0{{
    {212u, 0, 0, 0u, false, false, false, false},
    {216u, 8, 0, 0u, false, false, false, false},
    {211u, 0, 8, 0u, false, false, false, false},
    {213u, 8, 8, 0u, false, false, false, false},
}};

constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPlayerRun1{{
    {176u, 0, 0, 0u, false, false, false, false},
    {177u, 8, 0, 0u, false, false, false, false},
    {172u, 0, 8, 0u, false, false, false, false},
    {173u, 8, 8, 0u, false, false, false, false},
}};

constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPlayerRun2{{
    {181u, 0, 0, 0u, false, false, false, false},
    {183u, 8, 0, 0u, false, false, false, false},
    {174u, 0, 8, 0u, false, false, false, false},
    {175u, 8, 8, 0u, false, false, false, false},
}};

constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPlayerRun3{{
    {228u, 0, 0, 0u, false, false, false, false},
    {230u, 8, 0, 0u, false, false, false, false},
    {224u, 0, 8, 0u, false, false, false, false},
    {225u, 8, 8, 0u, false, false, false, false},
}};

constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPlayerTackle{{
    {189u, 0, 0, 0u, false, false, false, false},
    {183u, 8, 0, 0u, false, false, false, false},
    {186u, 0, 8, 0u, false, false, false, false},
    {187u, 8, 8, 0u, false, false, false, false},
}};

constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPlayerShot{{
    {240u, 0, 0, 0u, false, false, false, false},
    {241u, 8, 0, 0u, false, false, false, false},
    {234u, 0, 8, 0u, false, false, false, false},
    {235u, 8, 8, 0u, false, false, false, false},
}};

constexpr std::array<Ct2OamSliceSpec, 4> kSlicesKeeperIdle{{
    {242u, 0, 0, 0u, false, false, false, false},
    {243u, 8, 0, 0u, false, false, false, false},
    {226u, 0, 8, 0u, false, false, false, false},
    {227u, 8, 8, 0u, false, false, false, false},
}};

constexpr std::array<Ct2OamSliceSpec, 4> kSlicesKeeperDive{{
    {232u, 0, 0, 0u, false, false, false, false},
    {233u, 8, 0, 0u, false, false, false, false},
    {244u, 0, 8, 0u, false, false, false, false},
    {245u, 8, 8, 0u, false, false, false, false},
}};

// Authentic closeup goalkeeper dive from CHR 1K bank 34 (2184..2215).
constexpr std::array<Ct2OamSliceSpec, 10> kSlicesKeeperCloseupDive{{
    {2200u, 0, 0, 0u, false, true, false, false},
    {2202u, 0, 8, 0u, false, true, false, false},
    {2189u, 0, 16, 0u, false, true, false, false},
    {2184u, 16, 16, 0u, false, true, false, false},
    {2212u, 16, 24, 0u, false, true, false, false},
    {2195u, 8, 32, 0u, false, true, false, false},
    {2214u, 16, 32, 0u, false, true, false, false},
    {2201u, 8, 40, 0u, false, true, false, false},
    {2211u, 16, 40, 0u, false, true, false, false},
    {2210u, 24, 40, 0u, false, true, false, false},
}};

// Authentic closeup goalkeeper stance head/torso core from CHR 1K banks 24..25 (1539..1606).
constexpr std::array<Ct2OamSliceSpec, 16> kSlicesKeeperCloseupStance{{
    {1540u, 24, 0, 0u, false, false, false, false},
    {1541u, 32, 0, 0u, false, false, false, false},
    {1552u, 40, 0, 0u, false, false, false, false},
    {1539u, 16, 8, 0u, false, false, false, false},
    {1542u, 24, 8, 0u, false, false, false, false},
    {1543u, 32, 8, 0u, false, false, false, false},
    {1553u, 8, 16, 0u, false, false, false, false},
    {1548u, 24, 16, 0u, false, false, false, false},
    {1557u, 0, 24, 0u, false, false, false, false},
    {1577u, 8, 24, 0u, false, false, false, false},
    {1605u, 16, 24, 0u, false, false, false, false},
    {1550u, 24, 24, 0u, false, false, false, false},
    {1551u, 32, 24, 0u, false, false, false, false},
    {1606u, 8, 32, 0u, false, false, false, false},
    {1598u, 16, 32, 0u, false, false, false, false},
    {1572u, 24, 32, 0u, false, false, false, false},
}};

// Authentic 8x8 field ball spin frames from CHR 1K banks 5 & 6 (359, 365, 367, 404).
constexpr std::array<Ct2OamSliceSpec, 1> kSlicesBallSpin0{{
    {359u, 0, 0, 3u, false, true, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 1> kSlicesBallSpin1{{
    {365u, 0, 0, 3u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 1> kSlicesBallSpin2{{
    {367u, 0, 0, 3u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 1> kSlicesBallSpin3{{
    {404u, 0, 0, 3u, false, true, true, false},
}};

// Authentic 16x16 closeup soccer ball from CHR 1K bank 17 (1148..1151).
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesBallCloseup16x16{{
    {1148u, 0, 0, 3u, false, false, false, false},
    {1149u, 8, 0, 3u, false, false, false, false},
    {1150u, 0, 8, 3u, false, false, false, false},
    {1151u, 8, 8, 3u, false, false, false, false},
}};

// Authentic 16x16 special-shot ball from CHR 1K bank 4 (296..299, horizontally mirrored layout).
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesBallShotMedium{{
    {297u, 0, 0, 3u, false, true, false, false},
    {296u, 8, 0, 3u, false, true, false, false},
    {299u, 0, 8, 3u, false, true, false, false},
    {298u, 8, 8, 3u, false, true, false, false},
}};

// Authentic FX OAM slices (speedlines & shot aura/sparks from CHR 1K banks 4 & 6).
constexpr std::array<Ct2OamSliceSpec, 2> kSlicesFxSpeedlineH{{
    {412u, 0, 0, 3u, false, false, false, false},
    {436u, 8, 0, 3u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 2> kSlicesFxSpeedlineV{{
    {405u, 0, 0, 3u, false, false, false, false},
    {413u, 0, 8, 3u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesFxShotAura{{
    {400u, 0, 0, 3u, false, false, false, false},
    {401u, 8, 0, 3u, false, false, false, false},
    {429u, 0, 8, 3u, false, false, false, false},
    {403u, 8, 8, 3u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesFxShotSpark{{
    {283u, 0, 0, 3u, false, false, false, false},
    {283u, 8, 0, 3u, false, true, false, false},
    {283u, 0, 8, 3u, false, false, true, false},
    {283u, 8, 8, 3u, false, true, true, false},
}};

// Authentic 16x16 BG pitch tile assemblies registered for ClassicSpritePackRenderer::render_pitch.
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPitchCrowd{{
    {3920u, 0, 0, 1u, false, false, false, false},
    {3921u, 8, 0, 1u, false, false, false, false},
    {3922u, 0, 8, 1u, false, false, false, false},
    {3923u, 8, 8, 1u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPitchGrassLight{{
    {6398u, 0, 0, 2u, false, false, false, false},
    {6398u, 8, 0, 2u, false, false, false, false},
    {6396u, 0, 8, 2u, false, false, false, false},
    {6398u, 8, 8, 2u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPitchGrassDark{{
    {3018u, 0, 0, 2u, false, false, false, false},
    {3019u, 8, 0, 2u, false, false, false, false},
    {3018u, 0, 8, 2u, false, false, false, false},
    {3019u, 8, 8, 2u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPitchGoalNet{{
    {5492u, 0, 0, 3u, false, false, false, false},
    {5493u, 8, 0, 3u, false, false, false, false},
    {5500u, 0, 8, 3u, false, false, false, false},
    {5501u, 8, 8, 3u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPitchLine{{
    {2988u, 0, 0, 2u, false, false, false, false},
    {2988u, 8, 0, 2u, false, false, false, false},
    {2988u, 0, 8, 2u, false, false, false, false},
    {2988u, 8, 8, 2u, false, false, false, false},
}};
constexpr std::array<Ct2OamSliceSpec, 4> kSlicesPitchGoalPost{{
    {5490u, 0, 0, 3u, false, false, false, false},
    {5491u, 8, 0, 3u, false, false, false, false},
    {5492u, 0, 8, 3u, false, false, false, false},
    {5493u, 8, 8, 3u, false, false, false, false},
}};

constexpr std::size_t max_required_tiles(const Ct2OamSliceSpec* slices, std::size_t count) noexcept {
    std::size_t req = 0u;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t end = slices[i].tile_index + (slices[i].tall_8x16 ? 2u : 1u);
        if (end > req) req = end;
    }
    return req;
}

template <std::size_t N>
constexpr Ct2MetaspriteSpec make_ms(
    std::string_view key,
    Ct2SpriteCategory cat,
    int w,
    int h,
    int ax,
    int ay,
    bool is_keeper,
    const std::array<Ct2OamSliceSpec, N>& slices) noexcept {
    return Ct2MetaspriteSpec{
        key,
        cat,
        w,
        h,
        ax,
        ay,
        is_keeper,
        max_required_tiles(slices.data(), N),
        slices.data(),
        N,
    };
}

constexpr std::array<Ct2MetaspriteSpec, 24> kMetasprites{{
    make_ms("player_run_0", Ct2SpriteCategory::player, 16, 16, 8, 14, false, kSlicesPlayerRun0),
    make_ms("player_run_1", Ct2SpriteCategory::player, 16, 16, 8, 14, false, kSlicesPlayerRun1),
    make_ms("player_run_2", Ct2SpriteCategory::player, 16, 16, 8, 14, false, kSlicesPlayerRun2),
    make_ms("player_run_3", Ct2SpriteCategory::player, 16, 16, 8, 14, false, kSlicesPlayerRun3),
    make_ms("player_tackle", Ct2SpriteCategory::player, 16, 16, 8, 14, false, kSlicesPlayerTackle),
    make_ms("player_shot", Ct2SpriteCategory::player, 16, 16, 8, 14, false, kSlicesPlayerShot),
    make_ms("keeper_idle", Ct2SpriteCategory::keeper, 16, 16, 8, 14, true, kSlicesKeeperIdle),
    make_ms("keeper_dive", Ct2SpriteCategory::keeper, 16, 16, 8, 14, true, kSlicesKeeperDive),
    make_ms("keeper_closeup_stance", Ct2SpriteCategory::keeper, 48, 40, 24, 20, true, kSlicesKeeperCloseupStance),
    make_ms("keeper_closeup_dive", Ct2SpriteCategory::keeper, 32, 48, 16, 24, true, kSlicesKeeperCloseupDive),
    make_ms("ball_spin_0", Ct2SpriteCategory::ball, 8, 8, 4, 4, false, kSlicesBallSpin0),
    make_ms("ball_spin_1", Ct2SpriteCategory::ball, 8, 8, 4, 4, false, kSlicesBallSpin1),
    make_ms("ball_spin_2", Ct2SpriteCategory::ball, 8, 8, 4, 4, false, kSlicesBallSpin2),
    make_ms("ball_spin_3", Ct2SpriteCategory::ball, 8, 8, 4, 4, false, kSlicesBallSpin3),
    make_ms("ball_closeup_16x16", Ct2SpriteCategory::ball, 16, 16, 8, 8, false, kSlicesBallCloseup16x16),
    make_ms("ball_shot_medium", Ct2SpriteCategory::ball, 16, 16, 8, 8, false, kSlicesBallShotMedium),
    make_ms("fx_speedline_h", Ct2SpriteCategory::fx, 16, 8, 8, 4, false, kSlicesFxSpeedlineH),
    make_ms("fx_speedline_v", Ct2SpriteCategory::fx, 8, 16, 4, 8, false, kSlicesFxSpeedlineV),
    make_ms("fx_shot_aura", Ct2SpriteCategory::fx, 16, 16, 8, 8, false, kSlicesFxShotAura),
    make_ms("fx_shot_spark", Ct2SpriteCategory::fx, 16, 16, 8, 8, false, kSlicesFxShotSpark),
    make_ms("pitch_tile_crowd", Ct2SpriteCategory::pitch_tile, 16, 16, 0, 0, false, kSlicesPitchCrowd),
    make_ms("pitch_tile_grass_light", Ct2SpriteCategory::pitch_tile, 16, 16, 0, 0, false, kSlicesPitchGrassLight),
    make_ms("pitch_tile_grass_dark", Ct2SpriteCategory::pitch_tile, 16, 16, 0, 0, false, kSlicesPitchGrassDark),
    make_ms("pitch_tile_goal_net", Ct2SpriteCategory::pitch_tile, 16, 16, 0, 0, false, kSlicesPitchGoalNet),
}};

// Separate pitch helpers exposed in catalog as well (included in kAllMetasprites if needed).
constexpr std::array<Ct2MetaspriteSpec, 2> kExtraPitchMetasprites{{
    make_ms("pitch_tile_line", Ct2SpriteCategory::pitch_tile, 16, 16, 0, 0, false, kSlicesPitchLine),
    make_ms("pitch_tile_goal_post", Ct2SpriteCategory::pitch_tile, 16, 16, 0, 0, false, kSlicesPitchGoalPost),
}};

// Authentic CT2 background tilemaps (stadium crowd, turf/lines, goal net, duel & shot backdrops).
constexpr std::array<Ct2BgTilemapCell, 16> kBgCrowdStripCells{{
    {3920u, 1u, false, false}, {3921u, 1u, false, false}, {3924u, 1u, false, false}, {3925u, 1u, false, false},
    {3928u, 1u, false, false}, {3929u, 1u, false, false}, {3932u, 1u, false, false}, {3933u, 1u, false, false},
    {3922u, 1u, false, false}, {3923u, 1u, false, false}, {3926u, 1u, false, false}, {3927u, 1u, false, false},
    {3930u, 1u, false, false}, {3931u, 1u, false, false}, {3934u, 1u, false, false}, {3935u, 1u, false, false},
}};

constexpr std::array<Ct2BgTilemapCell, 16> kBgTurfLinesCells{{
    {2976u, 2u, false, false}, {2988u, 2u, false, false}, {2988u, 2u, false, false}, {2976u, 2u, false, false},
    {2990u, 2u, false, false}, {2980u, 2u, false, false}, {2981u, 2u, false, false}, {2991u, 2u, false, false},
    {2990u, 2u, false, false}, {2982u, 2u, false, false}, {2983u, 2u, false, false}, {2991u, 2u, false, false},
    {2976u, 2u, false, false}, {2989u, 2u, false, false}, {2989u, 2u, false, false}, {2976u, 2u, false, false},
}};

constexpr std::array<Ct2BgTilemapCell, 24> kBgGoalNetCells{{
    {5490u, 3u, false, false}, {5491u, 3u, false, false}, {5490u, 3u, false, false},
    {5491u, 3u, false, false}, {5490u, 3u, false, false}, {5491u, 3u, false, false},
    {5492u, 3u, false, false}, {5500u, 3u, false, false}, {5501u, 3u, false, false},
    {5500u, 3u, false, false}, {5501u, 3u, false, false}, {5493u, 3u, false, false},
    {5492u, 3u, false, false}, {5500u, 3u, false, false}, {5501u, 3u, false, false},
    {5500u, 3u, false, false}, {5501u, 3u, false, false}, {5493u, 3u, false, false},
    {5498u, 3u, false, false}, {5499u, 3u, false, false}, {5499u, 3u, false, false},
    {5499u, 3u, false, false}, {5499u, 3u, false, false}, {5498u, 3u, true, false},
}};

constexpr std::array<Ct2BgTilemapCell, 48> kBgDuelBackdropCells{{
    {3920u, 1u, false, false}, {3921u, 1u, false, false}, {3924u, 1u, false, false}, {3925u, 1u, false, false},
    {3928u, 1u, false, false}, {3929u, 1u, false, false}, {3932u, 1u, false, false}, {3933u, 1u, false, false},
    {3922u, 1u, false, false}, {3923u, 1u, false, false}, {3926u, 1u, false, false}, {3927u, 1u, false, false},
    {3930u, 1u, false, false}, {3931u, 1u, false, false}, {3934u, 1u, false, false}, {3935u, 1u, false, false},
    {3914u, 1u, false, false}, {3915u, 1u, false, false}, {3914u, 1u, false, false}, {3915u, 1u, false, false},
    {3914u, 1u, false, false}, {3915u, 1u, false, false}, {3914u, 1u, false, false}, {3915u, 1u, false, false},
    {3016u, 2u, false, false}, {3017u, 2u, false, false}, {3009u, 2u, false, false}, {3015u, 2u, false, false},
    {3016u, 2u, false, false}, {3017u, 2u, false, false}, {3009u, 2u, false, false}, {3015u, 2u, false, false},
    {3018u, 2u, false, false}, {3019u, 2u, false, false}, {3018u, 2u, false, false}, {3019u, 2u, false, false},
    {3018u, 2u, false, false}, {3019u, 2u, false, false}, {3018u, 2u, false, false}, {3019u, 2u, false, false},
    {6398u, 2u, false, false}, {6396u, 2u, false, false}, {6398u, 2u, false, false}, {6396u, 2u, false, false},
    {6398u, 2u, false, false}, {6396u, 2u, false, false}, {6398u, 2u, false, false}, {6396u, 2u, false, false},
}};

constexpr std::array<Ct2BgTilemapCell, 32> kBgShotSpeedlinesCells{{
    {412u, 3u, false, false}, {414u, 3u, false, false}, {436u, 3u, false, false}, {438u, 3u, false, false},
    {446u, 3u, false, false}, {412u, 3u, false, false}, {414u, 3u, false, false}, {436u, 3u, false, false},
    {438u, 3u, false, false}, {446u, 3u, false, false}, {412u, 3u, false, false}, {414u, 3u, false, false},
    {436u, 3u, false, false}, {438u, 3u, false, false}, {446u, 3u, false, false}, {412u, 3u, false, false},
    {414u, 3u, false, false}, {436u, 3u, false, false}, {438u, 3u, false, false}, {446u, 3u, false, false},
    {412u, 3u, false, false}, {414u, 3u, false, false}, {436u, 3u, false, false}, {438u, 3u, false, false},
    {446u, 3u, false, false}, {412u, 3u, false, false}, {414u, 3u, false, false}, {436u, 3u, false, false},
    {438u, 3u, false, false}, {446u, 3u, false, false}, {412u, 3u, false, false}, {414u, 3u, false, false},
}};

constexpr std::size_t max_required_bg_tiles(const Ct2BgTilemapCell* cells, std::size_t count) noexcept {
    std::size_t req = 0u;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t end = cells[i].tile_index + 1u;
        if (end > req) req = end;
    }
    return req;
}

template <std::size_t N>
constexpr Ct2BgTilemapSpec make_bg(
    Ct2BgTilemapId id,
    std::string_view key,
    Ct2GameplayPaletteId pal,
    int cols,
    int rows,
    const std::array<Ct2BgTilemapCell, N>& cells) noexcept {
    return Ct2BgTilemapSpec{
        id,
        key,
        pal,
        cols,
        rows,
        max_required_bg_tiles(cells.data(), N),
        cells.data(),
        N,
    };
}

constexpr std::array<Ct2BgTilemapSpec, 5> kBgTilemaps{{
    make_bg(Ct2BgTilemapId::stadium_crowd_strip, "bg_stadium_crowd_strip", Ct2GameplayPaletteId::field_match, 8, 2, kBgCrowdStripCells),
    make_bg(Ct2BgTilemapId::turf_field_lines, "bg_turf_field_lines", Ct2GameplayPaletteId::field_match, 4, 4, kBgTurfLinesCells),
    make_bg(Ct2BgTilemapId::goal_net_frame, "bg_goal_net_frame", Ct2GameplayPaletteId::goal_net_keeper, 6, 4, kBgGoalNetCells),
    make_bg(Ct2BgTilemapId::duel_closeup_backdrop, "bg_duel_closeup_backdrop", Ct2GameplayPaletteId::duel_closeup, 8, 6, kBgDuelBackdropCells),
    make_bg(Ct2BgTilemapId::shot_speedlines_backdrop, "bg_shot_speedlines_backdrop", Ct2GameplayPaletteId::action_speedlines, 8, 4, kBgShotSpeedlinesCells),
}};

ClassicChrSprite to_classic_chr_sprite(const Ct2MetaspriteSpec& spec) {
    ClassicChrSprite out;
    out.width = spec.width;
    out.height = spec.height;
    out.anchor_x = spec.anchor_x;
    out.anchor_y = spec.anchor_y;
    out.slices.reserve(spec.slice_count);
    for (std::size_t i = 0; i < spec.slice_count; ++i) {
        const Ct2OamSliceSpec& s = spec.slices[i];
        ClassicOamSlice slice;
        slice.tile_index = s.tile_index;
        slice.offset_x = s.offset_x;
        slice.offset_y = s.offset_y;
        slice.palette_index = s.palette_index;
        slice.behind_background = s.behind_background;
        slice.flip_x = s.flip_x;
        slice.flip_y = s.flip_y;
        slice.tall_8x16 = s.tall_8x16;
        out.slices.push_back(slice);
    }
    return out;
}

ClassicChrSprite to_classic_bg_chr_sprite(const Ct2BgTilemapSpec& spec) {
    ClassicChrSprite out;
    out.width = spec.cols * 8;
    out.height = spec.rows * 8;
    out.anchor_x = 0;
    out.anchor_y = 0;
    out.slices.reserve(spec.cell_count);
    for (int r = 0; r < spec.rows; ++r) {
        for (int c = 0; c < spec.cols; ++c) {
            const std::size_t idx = static_cast<std::size_t>(r) * static_cast<std::size_t>(spec.cols) +
                                    static_cast<std::size_t>(c);
            const Ct2BgTilemapCell& cell = spec.cells[idx];
            ClassicOamSlice slice;
            slice.tile_index = cell.tile_index;
            slice.offset_x = c * 8;
            slice.offset_y = r * 8;
            slice.palette_index = cell.palette_index;
            slice.behind_background = false;
            slice.flip_x = cell.flip_x;
            slice.flip_y = cell.flip_y;
            slice.tall_8x16 = false;
            out.slices.push_back(slice);
        }
    }
    return out;
}

std::array<ChrPalette, 4> make_palettes_from_indices(const std::array<ClassicNesSubpaletteIndices, 4>& indices) noexcept {
    std::array<ChrPalette, 4> pals{};
    for (std::size_t i = 0; i < 4u; ++i) {
        pals[i] = make_chr_palette(indices[i], true);
    }
    return pals;
}

ClassicRgbaColor nes_to_rgba(std::uint8_t idx) noexcept {
    return nes_master_palette()[static_cast<std::size_t>(idx & 0x3Fu)];
}

} // namespace

std::size_t ct2_gameplay_palette_count() noexcept {
    return kGameplayPalettes.size();
}

const Ct2GameplayPaletteSpec& ct2_gameplay_palette(Ct2GameplayPaletteId id) noexcept {
    const std::size_t idx = static_cast<std::size_t>(id);
    if (idx < kGameplayPalettes.size()) {
        return kGameplayPalettes[idx];
    }
    return kGameplayPalettes[0];
}

const Ct2GameplayPaletteSpec* find_ct2_gameplay_palette(std::string_view key) noexcept {
    for (const Ct2GameplayPaletteSpec& spec : kGameplayPalettes) {
        if (spec.key == key) {
            return &spec;
        }
    }
    return nullptr;
}

std::size_t ct2_team_kit_palette_count() noexcept {
    return kTeamKitPalettes.size();
}

const Ct2TeamKitPaletteSpec* find_ct2_team_kit_palette(std::uint8_t team_id) noexcept {
    if (team_id >= kTeamKitPalettes.size()) {
        return nullptr;
    }
    return &kTeamKitPalettes[team_id];
}

const Ct2TeamKitPaletteSpec& ct2_team_kit_palette(std::uint8_t team_id) {
    const Ct2TeamKitPaletteSpec* spec = find_ct2_team_kit_palette(team_id);
    if (!spec) {
        throw std::out_of_range("CT2 team_id out of range (expected 0..33)");
    }
    return *spec;
}

ClassicTeamKit build_ct2_team_kit(std::uint8_t team_id, bool away_team) {
    const Ct2TeamKitPaletteSpec& spec = ct2_team_kit_palette(team_id);
    ClassicTeamKit kit{};
    kit.team_id = spec.team_id;
    kit.nes_field_palette = away_team ? spec.away_field_subpalette : spec.home_field_subpalette;
    kit.nes_keeper_palette = away_team ? spec.away_keeper_subpalette : spec.home_keeper_subpalette;
    kit.jersey_primary = nes_to_rgba(kit.nes_field_palette[1]);
    kit.jersey_secondary = nes_to_rgba(kit.nes_field_palette[2]);
    kit.shorts = nes_to_rgba(kit.nes_field_palette[2]);
    kit.socks = nes_to_rgba(kit.nes_field_palette[3]);
    kit.keeper_jersey = nes_to_rgba(kit.nes_keeper_palette[1]);
    kit.keeper_accent = nes_to_rgba(kit.nes_keeper_palette[2]);
    return kit;
}

std::size_t ct2_metasprite_count() noexcept {
    return kMetasprites.size() + kExtraPitchMetasprites.size();
}

const Ct2MetaspriteSpec* ct2_metasprite_at(std::size_t index) noexcept {
    if (index < kMetasprites.size()) {
        return &kMetasprites[index];
    }
    const std::size_t extra_idx = index - kMetasprites.size();
    if (extra_idx < kExtraPitchMetasprites.size()) {
        return &kExtraPitchMetasprites[extra_idx];
    }
    return nullptr;
}

const Ct2MetaspriteSpec* find_ct2_metasprite(std::string_view key) noexcept {
    for (const Ct2MetaspriteSpec& spec : kMetasprites) {
        if (spec.key == key) {
            return &spec;
        }
    }
    for (const Ct2MetaspriteSpec& spec : kExtraPitchMetasprites) {
        if (spec.key == key) {
            return &spec;
        }
    }
    return nullptr;
}

std::size_t ct2_bg_tilemap_count() noexcept {
    return kBgTilemaps.size();
}

const Ct2BgTilemapSpec& ct2_bg_tilemap(Ct2BgTilemapId id) noexcept {
    const std::size_t idx = static_cast<std::size_t>(id);
    if (idx < kBgTilemaps.size()) {
        return kBgTilemaps[idx];
    }
    return kBgTilemaps[0];
}

const Ct2BgTilemapSpec* ct2_bg_tilemap_at(std::size_t index) noexcept {
    if (index < kBgTilemaps.size()) {
        return &kBgTilemaps[index];
    }
    return nullptr;
}

const Ct2BgTilemapSpec* find_ct2_bg_tilemap(std::string_view key) noexcept {
    for (const Ct2BgTilemapSpec& spec : kBgTilemaps) {
        if (spec.key == key) {
            return &spec;
        }
    }
    return nullptr;
}

std::array<ChrPalette, 4> build_ct2_bg_chr_palettes(Ct2GameplayPaletteId palette_id) noexcept {
    return make_palettes_from_indices(ct2_gameplay_palette(palette_id).bg_palettes);
}

std::array<ChrPalette, 4> build_ct2_spr_chr_palettes(
    Ct2GameplayPaletteId palette_id,
    std::uint8_t team_id,
    bool away_team,
    bool keeper) {
    const Ct2TeamKitPaletteSpec& team = ct2_team_kit_palette(team_id);
    std::array<ChrPalette, 4> pals = make_palettes_from_indices(ct2_gameplay_palette(palette_id).spr_palettes);
    const ClassicNesSubpaletteIndices& slot0 =
        away_team ? (keeper ? team.away_keeper_subpalette : team.away_field_subpalette)
                  : (keeper ? team.home_keeper_subpalette : team.home_field_subpalette);
    pals[0] = make_chr_palette(slot0, true);
    return pals;
}

void validate_ct2_chr_tiles_for_metasprite(const Ct2MetaspriteSpec& spec, std::size_t loaded_tile_count) {
    if (loaded_tile_count == 0u) {
        throw std::invalid_argument("No CHR ROM tiles loaded for CT2 metasprite lookup");
    }
    if (spec.slices == nullptr && spec.slice_count > 0u) {
        throw std::invalid_argument("Invalid null CT2 metasprite slice pointer");
    }
    for (std::size_t i = 0; i < spec.slice_count; ++i) {
        const Ct2OamSliceSpec& s = spec.slices[i];
        const std::size_t needed = s.tile_index + (s.tall_8x16 ? 2u : 1u);
        if (needed > loaded_tile_count) {
            throw std::out_of_range("Loaded CHR ROM lacks required tile for CT2 metasprite");
        }
    }
}

void validate_ct2_chr_tiles_for_bg_tilemap(const Ct2BgTilemapSpec& spec, std::size_t loaded_tile_count) {
    if (loaded_tile_count == 0u) {
        throw std::invalid_argument("No CHR ROM tiles loaded for CT2 background tilemap");
    }
    if (spec.cols <= 0 || spec.rows <= 0 || spec.cells == nullptr ||
        spec.cell_count < static_cast<std::size_t>(spec.cols) * static_cast<std::size_t>(spec.rows)) {
        throw std::invalid_argument("Invalid CT2 background tilemap geometry");
    }
    for (std::size_t i = 0; i < spec.cell_count; ++i) {
        if (spec.cells[i].tile_index >= loaded_tile_count) {
            throw std::out_of_range("Loaded CHR ROM lacks required tile for CT2 background tilemap");
        }
    }
}

void blit_ct2_metasprite_argb32(
    Argb32SurfaceView surface,
    const ChrTile* chr_tiles,
    std::size_t chr_tile_count,
    const Ct2MetaspriteSpec& spec,
    int dst_x,
    int dst_y,
    const std::array<ChrPalette, 4>& palettes,
    bool flip_x,
    bool flip_y,
    int scale) {
    if (surface.pixels == nullptr || surface.width <= 0 || surface.height <= 0 || surface.stride_pixels < 0) {
        throw std::invalid_argument("Target ARGB32 surface view is invalid");
    }
    if (scale <= 0) {
        throw std::invalid_argument("CHR metasprite scale must be positive");
    }
    if (chr_tiles == nullptr || chr_tile_count == 0u) {
        throw std::invalid_argument("No CHR ROM tiles loaded");
    }
    validate_ct2_chr_tiles_for_metasprite(spec, chr_tile_count);

    for (std::size_t i = 0; i < spec.slice_count; ++i) {
        const Ct2OamSliceSpec& s = spec.slices[i];
        const int slice_w = 8;
        const int slice_h = s.tall_8x16 ? 16 : 8;
        const int lx = flip_x ? (spec.width - s.offset_x - slice_w) : s.offset_x;
        const int ly = flip_y ? (spec.height - s.offset_y - slice_h) : s.offset_y;
        const int px = dst_x + lx * scale;
        const int py = dst_y + ly * scale;
        const bool eff_fx = (s.flip_x != flip_x);
        const bool eff_fy = (s.flip_y != flip_y);
        const ChrPalette& pal = palettes[s.palette_index & 0x03u];

        if (s.tall_8x16) {
            const std::size_t top_idx = eff_fy ? (s.tile_index + 1u) : s.tile_index;
            const std::size_t bot_idx = eff_fy ? s.tile_index : (s.tile_index + 1u);
            blit_chr_tile_argb32(surface, chr_tiles[top_idx], pal, px, py, eff_fx, eff_fy, true, scale);
            blit_chr_tile_argb32(surface, chr_tiles[bot_idx], pal, px, py + 8 * scale, eff_fx, eff_fy, true, scale);
        } else {
            blit_chr_tile_argb32(surface, chr_tiles[s.tile_index], pal, px, py, eff_fx, eff_fy, true, scale);
        }
    }
}

void blit_ct2_bg_tilemap_argb32(
    Argb32SurfaceView surface,
    const ChrTile* chr_tiles,
    std::size_t chr_tile_count,
    const Ct2BgTilemapSpec& spec,
    int dst_x,
    int dst_y,
    const std::array<ChrPalette, 4>& palettes,
    int scale) {
    if (surface.pixels == nullptr || surface.width <= 0 || surface.height <= 0 || surface.stride_pixels < 0) {
        throw std::invalid_argument("Target ARGB32 surface view is invalid");
    }
    if (scale <= 0) {
        throw std::invalid_argument("CHR tilemap scale must be positive");
    }
    if (chr_tiles == nullptr || chr_tile_count == 0u) {
        throw std::invalid_argument("No CHR ROM tiles loaded");
    }
    validate_ct2_chr_tiles_for_bg_tilemap(spec, chr_tile_count);

    const int step = 8 * scale;
    for (int r = 0; r < spec.rows; ++r) {
        for (int c = 0; c < spec.cols; ++c) {
            const std::size_t idx = static_cast<std::size_t>(r) * static_cast<std::size_t>(spec.cols) +
                                    static_cast<std::size_t>(c);
            const Ct2BgTilemapCell& cell = spec.cells[idx];
            const ChrPalette& pal = palettes[cell.palette_index & 0x03u];
            blit_chr_tile_argb32(
                surface,
                chr_tiles[cell.tile_index],
                pal,
                dst_x + c * step,
                dst_y + r * step,
                cell.flip_x,
                cell.flip_y,
                true,
                scale);
        }
    }
}

std::size_t register_default_ct2_chr_catalog(
    ClassicSpritePackRenderer& renderer,
    bool require_full_rom) {
    const std::size_t loaded_tiles = renderer.chr_tile_count();
    if (loaded_tiles == 0u) {
        throw std::invalid_argument("Cannot register CT2 CHR catalog: no CHR ROM tiles loaded");
    }
    if (require_full_rom && loaded_tiles < kCt2ChrTileCount) {
        throw std::out_of_range("Cannot register full CT2 CHR catalog: fewer than 8192 CHR tiles loaded");
    }

    // Stage all sprite definitions before mutating renderer so errors remain atomic.
    std::vector<std::pair<std::string, ClassicChrSprite>> staged;
    const std::size_t ms_count = ct2_metasprite_count();
    const std::size_t bg_count = ct2_bg_tilemap_count();
    staged.reserve(ms_count + bg_count);

    for (std::size_t i = 0; i < ms_count; ++i) {
        const Ct2MetaspriteSpec* spec = ct2_metasprite_at(i);
        if (!spec) continue;
        if (spec->min_chr_tiles_required <= loaded_tiles) {
            validate_ct2_chr_tiles_for_metasprite(*spec, loaded_tiles);
            staged.emplace_back(std::string(spec->key), to_classic_chr_sprite(*spec));
        }
    }

    for (std::size_t i = 0; i < bg_count; ++i) {
        const Ct2BgTilemapSpec* spec = ct2_bg_tilemap_at(i);
        if (!spec) continue;
        if (spec->min_chr_tiles_required <= loaded_tiles) {
            validate_ct2_chr_tiles_for_bg_tilemap(*spec, loaded_tiles);
            staged.emplace_back(std::string(spec->key), to_classic_bg_chr_sprite(*spec));
        }
    }

    if (require_full_rom && staged.size() != (ms_count + bg_count)) {
        throw std::out_of_range("CT2 CHR catalog registration incomplete");
    }

    renderer.set_chr_palettes(build_ct2_spr_chr_palettes(Ct2GameplayPaletteId::field_match, 0u, false, false));
    for (auto& entry : staged) {
        renderer.register_chr_sprite(std::move(entry.first), std::move(entry.second));
    }
    return staged.size();
}

} // namespace captain
