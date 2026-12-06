#pragma once

#include "captain/chr_tile.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_localization.hpp"
#include "captain/match_runtime.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

enum class ClassicCt2SceneKind : std::uint8_t {
    none = 0u,
    dribble = 1u,
    duel = 2u,
    shot_keeper = 3u,
};

struct ClassicCt2StageInput {
    ClassicCt2SceneKind scene{ClassicCt2SceneKind::dribble};
    bool right_to_left{false};
    bool home_possession{true};
    std::uint8_t stage0{0u};
    std::uint8_t anim_tick{0u};
    bool chr_overlay_enabled{true};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    const std::vector<ChrTile>* raw_chr_tiles{nullptr};
};

struct ClassicCt2RadarMarker {
    std::uint16_t norm_x{500u};
    std::uint16_t norm_y{500u};
    bool is_home{true};
    bool is_gk{false};
    bool is_carrier{false};
};

struct ClassicCt2BottomPanelView {
    bool active{false};
    bool right_to_left{false};
    ClassicCt2SceneKind scene{ClassicCt2SceneKind::dribble};
    ClassicTeamKit home_kit{};
    ClassicTeamKit away_kit{};
    ClassicTeamKit actor_kit{};
    std::wstring mode_chip{};
    std::wstring actor_name{};
    std::wstring lv_guts_badge{};
    std::uint8_t guts_pct{75u};
    std::uint8_t selected_cmd{0u};
    std::array<std::wstring, 4> command_labels{};
    std::wstring commentary_line1{};
    std::wstring commentary_line2{};
    std::vector<ClassicCt2RadarMarker> radar_markers{};
    bool has_ball{false};
    std::uint16_t ball_x{500u};
    std::uint16_t ball_y{500u};
};

inline std::wstring_view classic_ct2_pick(
    ClassicLanguage lang,
    std::wstring_view en,
    std::wstring_view ar,
    std::wstring_view ja) noexcept {
    switch (lang) {
    case ClassicLanguage::arabic: return ar;
    case ClassicLanguage::japanese: return ja;
    case ClassicLanguage::english:
    default: return en;
    }
}

inline ClassicCt2SceneKind resolve_classic_ct2_scene(
    const MatchRuntimeState& state,
    ClassicCt2SceneKind preview_override,
    bool ct2_enabled) noexcept {
    if (preview_override != ClassicCt2SceneKind::none) {
        return preview_override;
    }
    if (!ct2_enabled) {
        return ClassicCt2SceneKind::none;
    }
    switch (state.session.phase) {
    case FieldSessionPhase::shot_flight_pending:
    case FieldSessionPhase::shot_keeper_entry:
    case FieldSessionPhase::keeper_presentation_pending:
    case FieldSessionPhase::stunned_keeper_pending:
    case FieldSessionPhase::stunned_keeper_decided:
    case FieldSessionPhase::keeper_decided:
    case FieldSessionPhase::keeper_possession:
    case FieldSessionPhase::keeper_punch_recovery:
    case FieldSessionPhase::goal_celebration_pending:
    case FieldSessionPhase::penalty_shootout_pending:
    case FieldSessionPhase::restart_goal_foul_keeper_prepared:
    case FieldSessionPhase::restart_foul_result_ready:
    case FieldSessionPhase::area_action4_keeper_entry:
    case FieldSessionPhase::area_action4_keeper_presented:
        return ClassicCt2SceneKind::shot_keeper;
    case FieldSessionPhase::human_action_menu:
    case FieldSessionPhase::goal_area_action:
    case FieldSessionPhase::field_contact_pending:
    case FieldSessionPhase::keeper_area_defense_pending:
    case FieldSessionPhase::keeper_area_defender_compared:
    case FieldSessionPhase::area_pass_defender_compared:
    case FieldSessionPhase::ordinary_pass_defender_compared:
    case FieldSessionPhase::restart_contact_prepared:
    case FieldSessionPhase::restart_contact_result:
    case FieldSessionPhase::restart_goal_foul_choice:
    case FieldSessionPhase::restart_foul_style_poll:
        return ClassicCt2SceneKind::duel;
    default:
        return ClassicCt2SceneKind::dribble;
    }
}

namespace ct2_detail {

inline constexpr int kCt2CanvasW = 320;
inline constexpr int kCt2CanvasH = 144;

inline ClassicRgbaColor rgba(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255u) noexcept {
    return ClassicRgbaColor{r, g, b, a};
}

inline ClassicRgbaColor darken(ClassicRgbaColor c, int amount) noexcept {
    return ClassicRgbaColor{
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(c.r) - amount)),
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(c.g) - amount)),
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(c.b) - amount)),
        c.a};
}

inline ClassicRgbaColor lerp_color(ClassicRgbaColor a, ClassicRgbaColor b, int num, int den) noexcept {
    if (den <= 0) {
        return a;
    }
    const int n = std::clamp(num, 0, den);
    return ClassicRgbaColor{
        static_cast<std::uint8_t>(a.r + (static_cast<int>(b.r) - static_cast<int>(a.r)) * n / den),
        static_cast<std::uint8_t>(a.g + (static_cast<int>(b.g) - static_cast<int>(a.g)) * n / den),
        static_cast<std::uint8_t>(a.b + (static_cast<int>(b.b) - static_cast<int>(a.b)) * n / den),
        255u};
}

inline void fill_grad_v(
    ClassicRgbaSurface& s, int x, int y, int w, int h, ClassicRgbaColor top, ClassicRgbaColor bot) {
    for (int row = 0; row < h; ++row) {
        s.fill_rect(x, y + row, w, 1, lerp_color(top, bot, row, std::max(1, h - 1)), false);
    }
}

inline void fill_circle(ClassicRgbaSurface& s, int cx, int cy, int r, ClassicRgbaColor c, bool blend = false) {
    const int r2 = r * r;
    for (int dy = -r; dy <= r; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= s.height) continue;
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                const int px = cx + dx;
                if (px >= 0 && px < s.width) {
                    if (blend) s.blend_pixel(px, py, c);
                    else s.set_pixel(px, py, c);
                }
            }
        }
    }
}

inline void fill_ellipse(ClassicRgbaSurface& s, int cx, int cy, int rx, int ry, ClassicRgbaColor c, bool blend = true) {
    if (rx <= 0 || ry <= 0) return;
    for (int dy = -ry; dy <= ry; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= s.height) continue;
        for (int dx = -rx; dx <= rx; ++dx) {
            const int px = cx + dx;
            if (px < 0 || px >= s.width) continue;
            const double nx = static_cast<double>(dx) / static_cast<double>(rx);
            const double ny = static_cast<double>(dy) / static_cast<double>(ry);
            if (nx * nx + ny * ny <= 1.0) {
                if (blend) s.blend_pixel(px, py, c);
                else s.set_pixel(px, py, c);
            }
        }
    }
}

inline void draw_line(ClassicRgbaSurface& s, int x0, int y0, int x1, int y1, ClassicRgbaColor c, int thickness = 1, bool blend = false) {
    int dx = std::abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    const int r = std::max(0, thickness / 2);
    for (;;) {
        for (int oy = -r; oy <= r; ++oy) {
            for (int ox = -r; ox <= r; ++ox) {
                const int px = x0 + ox;
                const int py = y0 + oy;
                if (px >= 0 && px < s.width && py >= 0 && py < s.height) {
                    if (blend) s.blend_pixel(px, py, c);
                    else s.set_pixel(px, py, c);
                }
            }
        }
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

struct Ct2SpritePalette {
    ClassicRgbaColor outline{16u, 20u, 36u, 255u};
    ClassicRgbaColor skin{248u, 200u, 160u, 255u};
    ClassicRgbaColor skin_shade{214u, 144u, 108u, 255u};
    ClassicRgbaColor hair{28u, 34u, 58u, 255u};
    ClassicRgbaColor hair_hi{68u, 90u, 140u, 255u};
    ClassicRgbaColor eye_white{252u, 252u, 255u, 255u};
    ClassicRgbaColor eye_iris{26u, 62u, 152u, 255u};
    ClassicRgbaColor jersey{44u, 120u, 232u, 255u};
    ClassicRgbaColor jersey_shade{24u, 76u, 168u, 255u};
    ClassicRgbaColor trim{244u, 246u, 252u, 255u};
    ClassicRgbaColor shorts{244u, 246u, 252u, 255u};
    ClassicRgbaColor shorts_shade{190u, 202u, 224u, 255u};
    ClassicRgbaColor boot{26u, 30u, 42u, 255u};
    ClassicRgbaColor boot_hi{244u, 198u, 76u, 255u};
    ClassicRgbaColor glove{248u, 250u, 255u, 255u};
    ClassicRgbaColor aura{112u, 224u, 255u, 255u};
};

inline Ct2SpritePalette make_kit_sprite_palette(const ClassicTeamKit& kit, bool rival_hair = false) noexcept {
    Ct2SpritePalette p{};
    p.jersey = kit.jersey_primary;
    p.jersey_shade = darken(kit.jersey_primary, 48);
    p.trim = kit.jersey_secondary;
    p.shorts = kit.shorts;
    p.shorts_shade = darken(kit.shorts, 42);
    if (rival_hair) {
        p.hair = rgba(52u, 32u, 24u);
        p.hair_hi = rgba(120u, 72u, 48u);
        p.eye_iris = rgba(168u, 42u, 46u);
        p.aura = rgba(255u, 118u, 96u);
    }
    return p;
}

inline ClassicRgbaColor resolve_sprite_char(char ch, const Ct2SpritePalette& p, bool& opaque) noexcept {
    opaque = true;
    switch (ch) {
    case '#': return p.outline;
    case 'S': return p.skin;
    case 's': return p.skin_shade;
    case 'H': return p.hair;
    case 'h': return p.hair_hi;
    case 'E': return p.eye_white;
    case 'e': return p.eye_iris;
    case 'J': return p.jersey;
    case 'j': return p.jersey_shade;
    case 'T': return p.trim;
    case 'W': return p.shorts;
    case 'w': return p.shorts_shade;
    case 'B': return p.boot;
    case 'b': return p.boot_hi;
    case 'G': return p.glove;
    case 'A': return p.aura;
    default:
        opaque = false;
        return ClassicRgbaColor{};
    }
}

template <std::size_t H>
inline void draw_ascii_matrix(
    ClassicRgbaSurface& dst,
    int dst_x,
    int dst_y,
    int scale,
    bool flip_x,
    const std::array<const char*, H>& rows,
    const Ct2SpritePalette& pal) {
    const int s = std::max(1, scale);
    for (std::size_t ry = 0u; ry < H; ++ry) {
        const std::string_view line(rows[ry]);
        const int w = static_cast<int>(line.size());
        for (int rx = 0; rx < w; ++rx) {
            bool opaque = false;
            const ClassicRgbaColor col = resolve_sprite_char(line[static_cast<std::size_t>(rx)], pal, opaque);
            if (!opaque) continue;
            const int px = flip_x ? (w - 1 - rx) : rx;
            dst.fill_rect(dst_x + px * s, dst_y + static_cast<int>(ry) * s, s, s, col, false);
        }
    }
}

// 24x28 hero side-view running anime footballer (2 stride frames).
inline const std::array<const char*, 28>& hero_run_frame(std::size_t frame_idx) noexcept {
    static constexpr std::array<const char*, 28> kFrame0{{
        "......####..............",
        "....##HHHH##............",
        "..##HHhHHHHH##..........",
        ".#HHhHHhHHHHHH#.........",
        ".#HHHHHHhHHHHHH#........",
        "..##HHHSSSSSSSS#........",
        "....#HHSSSS##Ee#........",
        "....#H#SSSSS#Ee#........",
        ".....##SSSSSSSS#........",
        ".......#SSSSSS#.........",
        "......#TT####TT#........",
        ".....#JJJJTTJJJJ#.......",
        "....#JJJTTJJJjJJJ#......",
        "...#SS#JJJTJJjJ#SS#.....",
        "..#SS#.#JJTTTjJ#.#SS#...",
        "..###..#JJJJJjJ#..###...",
        ".......#WWWWWWW#........",
        "......#WWWWwWWWW#.......",
        ".....#WWWW#.#WWWW#......",
        "....#SSSS#...#SSSS#.....",
        "...#SSSS#.....#SSSS#....",
        "..#TTTT#.......#TTTT#...",
        "..#WWWW#........#WWWW#..",
        ".#BBBB#..........#BBBB#.",
        ".#BbBB##..........#BbBB#",
        "..######..........######",
        "........................",
        "........................",
    }};
    static constexpr std::array<const char*, 28> kFrame1{{
        "......####..............",
        "....##HHHH##............",
        "..##HHhHHHHH##..........",
        ".#HHhHHhHHHHHH#.........",
        ".#HHHHHHhHHHHHH#........",
        "..##HHHSSSSSSSS#........",
        "....#HHSSSS##Ee#........",
        "....#H#SSSSS#Ee#........",
        ".....##SSSSSSSS#........",
        ".......#SSSSSS#.........",
        "......#TT####TT#........",
        ".....#JJJJTTJJJJ#.......",
        "....#JJJTTJJJjJJJ#......",
        "...#SS#JJJTJJjJ#SS#.....",
        "..#SS#.#JJTTTjJ#.#SS#...",
        "...##..#JJJJJjJ#..##....",
        ".......#WWWWWWW#........",
        "......#WWWWwWWWW#.......",
        ".......#WWW##WWW#.......",
        "......#SSSS##SSSS#......",
        ".....#SSSS#..#SSSS#.....",
        ".....#TTTT#...#TTTT#....",
        ".....#WWWW#...#WWWW#....",
        "....#BBBB#.....#BBBB#...",
        "....#BbBB##.....#BbBB#..",
        ".....######......######.",
        "........................",
        "........................",
    }};
    return (frame_idx & 1u) ? kFrame1 : kFrame0;
}

// 12x12 paneled soccer ball.
inline void draw_soccer_ball(ClassicRgbaSurface& dst, int cx, int cy, int r, std::uint8_t spin_phase) {
    fill_circle(dst, cx, cy, r + 1, rgba(16u, 20u, 36u), false);
    fill_circle(dst, cx, cy, r, rgba(248u, 250u, 254u), false);
    // Lower-right sphere shading crescent.
    for (int dy = 1; dy <= r; ++dy) {
        for (int dx = 0; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r * r && (dx + dy) > r) {
                dst.set_pixel(cx + dx, cy + dy, rgba(198u, 212u, 232u));
            }
        }
    }
    const int phase = static_cast<int>(spin_phase % 6u) - 3;
    const int pr = std::max(2, r / 3);
    fill_circle(dst, cx + phase / 2, cy - 1, pr, rgba(22u, 28u, 48u), false);
    if (r >= 6) {
        fill_circle(dst, cx - r / 2, cy + r / 3, std::max(1, pr - 1), rgba(22u, 28u, 48u), false);
        fill_circle(dst, cx + r / 2, cy + r / 4, std::max(1, pr - 1), rgba(22u, 28u, 48u), false);
        draw_line(dst, cx + phase / 2, cy - 1, cx - r / 2, cy + r / 3, rgba(46u, 56u, 88u), 1, false);
        draw_line(dst, cx + phase / 2, cy - 1, cx + r / 2, cy + r / 4, rgba(46u, 56u, 88u), 1, false);
        dst.set_pixel(cx - r / 3, cy - r / 2, rgba(255u, 255u, 255u));
    }
}

// 36x34 anime upper-body close-up portrait (3/4 profile facing right toward VS; flip_x mirrors inward).
inline const std::array<const char*, 34>& anime_duel_portrait(bool is_rival) noexcept {
    static constexpr std::array<const char*, 34> kHero{{
        "...........######...................",
        "........###HHHHHH###................",
        "......##HHhHHHHHHHHH##..............",
        ".....#HHhHHHHHHhHHHHHH##............",
        "....#HHHHhHHHHHHHHhHHHHH###.........",
        "...#HHHHHHhHHHHHH#hHHHHHHHH##.......",
        "..#HHHHHHHHHHHHHH##HHHHHHHHHH#......",
        ".#HHHHHHhHHHHHHH#SSSSSSSSHHHH#......",
        ".#HHHHH##SSSSSSS#SSSSSSSSS#HHH#.....",
        "..#HHHH#SSSSSSSSSSSSSSSSSS#HHH#.....",
        "...#HHH#SSSSSSSSSSS######S#HH#......",
        "....#HH#SSSSSSSSS##EEeeE#S#H#.......",
        "....#HH#SSSSSSSSS#EEee##SS#H#.......",
        ".....#H#SSSSSSSSSS####SSSSS#........",
        ".....#H#SSSSSSSSSSSSSSSSSSS#........",
        "......##SSSSSSSSSSSSSSSSSS#.........",
        ".......#SSSSSSSSSSSSSsSSS#..........",
        ".......#SSSSSSSSSS####SS#...........",
        "........#SSSSSSSSSSsSSS#............",
        "........#SSSSSSSSsSSSS#.............",
        ".........#SSSSSSSSSSS#..............",
        ".......##T##SSSSSSS##T##............",
        ".....##TTTTT#######TTTTT##..........",
        "....#JJJTTTTJJJJJJJTTTTJJJ#.........",
        "...#JJJJJTTJJJJJJJJJTTJJJJJ#........",
        "..#JJjJJJJJJJJJJJJJJJJJJjJJJ#.......",
        "..#JJjJJJJJJJTTTTTTTJJJJjJJJ#.......",
        ".#JJJjJJJJJJJTTTTTTTJJJJjJJJJ#......",
        ".#JJJjJJJJJJJJJJJJJJJJJJjJJJJ#......",
        ".#JJJjJJJJJTTJJJJJJJTTJJjJJJJ#......",
        ".#JJJjJJJJJTTJJJJJJJTTJJjJJJJ#......",
        ".#jjjjjjjjjjjjjjjjjjjjjjjjjjj#......",
        ".#############################......",
        "....................................",
    }};
    static constexpr std::array<const char*, 34> kRival{{
        "........####..######..####..........",
        "......##HHHH##HHHHHH##HHHH##........",
        "....##HHhHHHHhHHHHHHhHHHHHHH##......",
        "...#HHhHHHHHHHHHHHHHHHHHHHHHHH#.....",
        "..#HHHHHHhHHHHHHHHHhHHHHHHHHHH#.....",
        "..#HHHHHHHHHHHHHHHH##HHHHHHHHH#.....",
        ".#HHHHhHHHH#SSSSSSSS#HHHHhHHHH#.....",
        ".#HHHH#SSSS#SSSSSSSSSS#HHHHHHH#.....",
        ".#HHH#SSSSSSSSSSSS######SS#HH#......",
        "..#HH#SSSSSSSSSSS#EEeeEE#S#H#.......",
        "..#HH#SSSSSSSSSS#EEee##SSS#H#.......",
        "...#H#SSSSSSSSSSS#####SSSSS#........",
        "...#H#SSSSSSSSSSSSSSSSSSSSS#........",
        "....##SSSSSSSSSSSSSSSSSSSS#.........",
        ".....#SSSSSSSSSSSSSSsSSSS#..........",
        "......#SSSSSSSSSSS#####SS#..........",
        ".......#SSSSSSSSSSSSsSSS#...........",
        ".......#SSSSSSSSsSSSSSS#............",
        "........#SSSSSSSSSSSSS#.............",
        "......##TTT##SSSSSS##TTT##..........",
        "....##JJTTT##########TTTJJ##........",
        "...#JJJJTTTJJJJJJJJJJTTTJJJJ#.......",
        "..#JJJjJJJJJJJTTTTTJJJJJJjJJJ#......",
        ".#JJJJjJJJJJJJTTTTTJJJJJJjJJJJ#.....",
        ".#SS#JjJJJJJJJJJJJJJJJJJJjJ#SS#.....",
        ".#SS#JjJJJJJJJTTTTTJJJJJJjJ#SS#.....",
        ".#Ss#JjJJJJJJJJJJJJJJJJJJjJ#sS#.....",
        ".#Ss#jjjJJJJJJJJJJJJJJJJjjj#sS#.....",
        ".#ss#jjjjjjjjjjjjjjjjjjjjjj#ss#.....",
        ".#ss#jjjjjjjjjjjjjjjjjjjjjj#ss#.....",
        ".##############################.....",
        "....................................",
        "....................................",
        "....................................",
    }};
    return is_rival ? kRival : kHero;
}

// 44x20 outstretched horizontally diving goalkeeper sprite (diving LEFT toward ball).
inline const std::array<const char*, 20>& keeper_dive_sprite() noexcept {
    static constexpr std::array<const char*, 20> kDive{{
        "............................................",
        "..#####.....................................",
        ".#GGGGG#..........#####.....................",
        "#GGGGGGG#..#######HHHHH##...................",
        "#GGGTTTT###JJJJJ#HHhSSSSS#..................",
        ".###TTT#JJJJJJJJ#H#Ee#SSS#......######......",
        "..#GGGGG#JJJJjJJ###SSSSSS#...###WWWWWW##....",
        ".#GGGGGGG#JJjJJJJ##SSSSs#####WWWWWWwWWWW##..",
        ".#GGGTTTT#JJJjJJJJJ#SSSSJJJJJJWWWWwWWWWWWW#.",
        "..###TTTT#JJJJjJJJJJJJJJJJJJJJWWWWWWwWWW####",
        "......####JJJJJjJJJJJJTTTTJJJJWWWWW######BB#",
        "...........#####JJJJJJTTTTJJJJJ######..#BbB#",
        "................#########JJJJJ#........####.",
        ".........................######.............",
        "............................................",
        "............................................",
        "............................................",
        "............................................",
        "............................................",
        "............................................",
    }};
    return kDive;
}

inline void draw_stadium_sky_and_crowd(ClassicRgbaSurface& s, int horizon_y, std::uint8_t tick, ClassicRgbaColor accent) {
    fill_grad_v(s, 0, 0, kCt2CanvasW, horizon_y, rgba(10u, 18u, 48u), rgba(28u, 52u, 108u));
    // Translucent diagonal floodlight cones.
    for (int fy = 0; fy < horizon_y; ++fy) {
        const int half_w = 10 + fy * 3 / 4;
        s.fill_rect(std::max(0, 46 - half_w), fy, std::min(kCt2CanvasW, half_w * 2), 1, rgba(176u, 212u, 255u, 24u), true);
        s.fill_rect(std::max(0, 274 - half_w), fy, std::min(kCt2CanvasW, half_w * 2), 1, rgba(176u, 212u, 255u, 24u), true);
    }
    // Twin stadium floodlight towers.
    for (int tx : {46, 274}) {
        s.fill_rect(tx - 10, 4, 20, 8, rgba(36u, 48u, 82u));
        s.stroke_rect(tx - 10, 4, 20, 8, rgba(140u, 176u, 224u), 1);
        for (int lx = -7; lx <= 7; lx += 5) {
            s.fill_rect(tx + lx, 6, 3, 4, rgba(252u, 248u, 212u));
        }
    }
    // Tiered pixel spectators stand.
    const int crowd_y = std::max(18, horizon_y - 24);
    s.fill_rect(0, crowd_y, kCt2CanvasW, horizon_y - crowd_y, rgba(18u, 26u, 54u));
    for (int row = 0; row < 4; ++row) {
        const int sy = crowd_y + 2 + row * 5;
        if (sy >= horizon_y - 6) break;
        s.fill_rect(0, sy + 3, kCt2CanvasW, 1, rgba(38u, 52u, 90u));
        for (int sx = 2 + (row & 1) * 3; sx < kCt2CanvasW - 3; sx += 5) {
            const std::uint32_t h = static_cast<std::uint32_t>(sx * 31 + row * 17 + (tick / 12u) * 7);
            const ClassicRgbaColor shirt = (h % 5u == 0u) ? rgba(242u, 198u, 72u)
                : ((h % 3u == 0u) ? accent : ((h & 1u) ? rgba(220u, 232u, 248u) : rgba(72u, 146u, 236u)));
            s.fill_rect(sx, sy, 3, 2, shirt);
            s.fill_rect(sx + 1, sy - 1, 1, 1, rgba(242u, 196u, 162u));
        }
    }
    // Ad boards along touchline.
    const int ad_y = horizon_y - 6;
    s.fill_rect(0, ad_y, kCt2CanvasW, 5, rgba(16u, 30u, 64u));
    for (int ax = 0; ax < kCt2CanvasW; ax += 28) {
        const ClassicRgbaColor panel = ((ax / 28) & 1) ? rgba(22u, 88u, 174u) : rgba(168u, 42u, 52u);
        s.fill_rect(ax + 1, ad_y + 1, 25, 3, panel);
        s.fill_rect(ax + 4, ad_y + 2, 12, 1, rgba(248u, 248u, 255u));
    }
    s.fill_rect(0, horizon_y - 1, kCt2CanvasW, 1, rgba(244u, 248u, 255u));
}

inline void overlay_optional_chr_crest(
    ClassicRgbaSurface& surf,
    const ClassicCt2StageInput& in) {
    if (!in.chr_overlay_enabled) return;
    if (in.raw_chr_tiles && !in.raw_chr_tiles->empty()) {
        const ChrPalette pal{
            0x00000000u,
            0xFFF8F8FFu,
            (0xFFu << 24) | (static_cast<std::uint32_t>(in.sprite_pack ? in.sprite_pack->team_kit(0u, false).jersey_primary.r : 44u) << 16) |
                (static_cast<std::uint32_t>(in.sprite_pack ? in.sprite_pack->team_kit(0u, false).jersey_primary.g : 120u) << 8) |
                static_cast<std::uint32_t>(in.sprite_pack ? in.sprite_pack->team_kit(0u, false).jersey_primary.b : 232u),
            0xFFF2C44Cu};
        const Argb32SurfaceView view = surf.as_argb32_view();
        if (view.pixels) {
            const int crest_x = in.right_to_left ? 8 : (surf.width - 24);
            blit_chr_tile_argb32(view, (*in.raw_chr_tiles)[0], pal, crest_x, 6, false, false, true, 2);
            return;
        }
    }
    if (in.sprite_pack && in.sprite_pack->chr_tile_count() > 0u && in.sprite_pack->has_chr_sprite("player_dribble_0")) {
        in.sprite_pack->draw_sprite(surf, "player_dribble_0", in.right_to_left ? 16 : (surf.width - 16), 24, in.right_to_left, false, false, 1);
    }
}

inline void render_dribble_scene(ClassicRgbaSurface& s, const ClassicCt2StageInput& in) {
    const ClassicTeamKit home_k = in.sprite_pack ? in.sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    const std::uint8_t away_id = static_cast<std::uint8_t>((std::min<unsigned>(in.stage0, 33u) + 3u) % classic_team_kit_count);
    const ClassicTeamKit away_k = in.sprite_pack ? in.sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);
    const ClassicTeamKit runner_k = in.home_possession ? home_k : away_k;
    const ClassicTeamKit chaser_k = in.home_possession ? away_k : home_k;

    constexpr int horizon_y = 54;
    draw_stadium_sky_and_crowd(s, horizon_y, in.anim_tick, runner_k.jersey_primary);

    // Classic CT2 exponential perspective grass bands.
    static constexpr std::array<int, 9> kBandHeights{{4, 5, 6, 8, 10, 12, 14, 15, 16}};
    int cur_y = horizon_y;
    const int scroll_x = static_cast<int>(in.anim_tick) * 4;
    for (std::size_t bi = 0u; bi < kBandHeights.size() && cur_y < kCt2CanvasH; ++bi) {
        const int bh = std::min(kBandHeights[bi], kCt2CanvasH - cur_y);
        const ClassicRgbaColor dark_g = rgba(22u, 98u, 52u);
        const ClassicRgbaColor light_g = rgba(34u, 134u, 70u);
        s.fill_rect(0, cur_y, kCt2CanvasW, bh, (bi & 1u) ? light_g : dark_g);
        // Perspective mowing stripes scrolling smoothly.
        const int tile_w = 24 + static_cast<int>(bi) * 8;
        const int offset = ((scroll_x * (2 + static_cast<int>(bi))) / 3) % (tile_w * 2);
        for (int tx = -tile_w * 2; tx < kCt2CanvasW + tile_w; tx += tile_w * 2) {
            const int sx = in.right_to_left ? (tx + offset) : (tx - offset);
            s.fill_rect(sx, cur_y, tile_w, bh, (bi & 1u) ? rgba(28u, 118u, 60u) : rgba(28u, 114u, 58u));
        }
        cur_y += bh;
    }

    // Crisp perspective midfield & penalty lines + horizontal anime speed streaks.
    const int pitch_shift = ((scroll_x * 2) % 160);
    const int line_top_x = in.right_to_left ? (40 + pitch_shift) : (260 - pitch_shift);
    draw_line(s, line_top_x, horizon_y, line_top_x + (in.right_to_left ? 40 : -40), kCt2CanvasH - 1, rgba(232u, 244u, 236u, 170u), 2, true);
    for (int sy = 64; sy < kCt2CanvasH - 8; sy += 13) {
        const int len = 26 + ((sy * 7) % 34);
        const int sx = ((sy * 53 + scroll_x * 3) % (kCt2CanvasW - 40));
        s.fill_rect(sx, sy, len, 1, rgba(235u, 250u, 240u, 105u), true);
    }

    // Chasing defender slightly smaller in mid-ground.
    const bool flip = in.right_to_left;
    const int chaser_x = flip ? 228 : 42;
    fill_ellipse(s, chaser_x + 22, 104, 16, 4, rgba(8u, 32u, 18u, 150u), true);
    draw_ascii_matrix(s, chaser_x, 52, 2, flip, hero_run_frame((in.anim_tick / 5u) + 1u), make_kit_sprite_palette(chaser_k, true));

    // Hero side-view anime runner (24x28 @ scale 3 = 72x84 px!).
    const int hero_x = flip ? 124 : 114;
    const int hero_y = 50;
    fill_ellipse(s, hero_x + 36, hero_y + 82, 28, 6, rgba(8u, 30u, 16u, 175u), true);
    draw_ascii_matrix(s, hero_x, hero_y, 3, flip, hero_run_frame(in.anim_tick / 6u), make_kit_sprite_palette(runner_k, false));

    // Detailed rolling paneled soccer ball at leading foot + motion streaks.
    const int ball_cx = flip ? (hero_x - 18) : (hero_x + 86);
    const int ball_cy = hero_y + 72;
    fill_ellipse(s, ball_cx, ball_cy + 9, 10, 3, rgba(8u, 28u, 14u, 180u), true);
    for (int k = 0; k < 3; ++k) {
        const int tx = flip ? (ball_cx + 12 + k * 6) : (ball_cx - 28 + k * 4);
        s.fill_rect(tx, ball_cy - 3 + k * 3, 14, 2, rgba(255u, 255u, 240u, 170u), true);
    }
    draw_soccer_ball(s, ball_cx, ball_cy, 9, static_cast<std::uint8_t>(in.anim_tick / 3u));
    overlay_optional_chr_crest(s, in);
}

inline void render_duel_scene(ClassicRgbaSurface& s, const ClassicCt2StageInput& in) {
    const ClassicTeamKit home_k = in.sprite_pack ? in.sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    const std::uint8_t away_id = static_cast<std::uint8_t>((std::min<unsigned>(in.stage0, 33u) + 3u) % classic_team_kit_count);
    const ClassicTeamKit away_k = in.sprite_pack ? in.sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);

    const bool rtl = in.right_to_left;
    const ClassicTeamKit left_kit = rtl ? away_k : home_k;
    const ClassicTeamKit right_kit = rtl ? home_k : away_k;
    const ClassicRgbaColor left_top = rtl ? rgba(96u, 18u, 32u) : rgba(12u, 36u, 108u);
    const ClassicRgbaColor left_bot = rtl ? rgba(176u, 36u, 52u) : rgba(24u, 82u, 194u);
    const ClassicRgbaColor right_top = rtl ? rgba(12u, 36u, 108u) : rgba(96u, 18u, 32u);
    const ClassicRgbaColor right_bot = rtl ? rgba(24u, 82u, 194u) : rgba(176u, 36u, 52u);

    // Diagonal split backdrop.
    for (int y = 0; y < kCt2CanvasH; ++y) {
        const int split_x = kCt2CanvasW / 2 + (y - kCt2CanvasH / 2) / 5;
        s.fill_rect(0, y, split_x, 1, lerp_color(left_top, left_bot, y, kCt2CanvasH - 1));
        s.fill_rect(split_x, y, kCt2CanvasW - split_x, 1, lerp_color(right_top, right_bot, y, kCt2CanvasH - 1));
    }

    // Radiating anime speed rays on both halves.
    for (int i = 0; i < 12; ++i) {
        const int y_l = (i * 13 + static_cast<int>(in.anim_tick) * 2) % kCt2CanvasH;
        const int y_r = (i * 13 + 6 + static_cast<int>(in.anim_tick) * 2) % kCt2CanvasH;
        draw_line(s, 0, y_l, 146, kCt2CanvasH / 2 + (y_l - kCt2CanvasH / 2) / 3, rgba(164u, 224u, 255u, 75u), 1, true);
        draw_line(s, kCt2CanvasW - 1, y_r, 174, kCt2CanvasH / 2 + (y_r - kCt2CanvasH / 2) / 3, rgba(255u, 196u, 118u, 75u), 1, true);
    }

    // Kinetic aura glow behind portraits + large 36x34 @ scale 3 (108x102 px!) portraits facing inward.
    fill_ellipse(s, 70, 82, 56, 52, rtl ? rgba(255u, 96u, 86u, 70u) : rgba(86u, 192u, 255u, 70u), true);
    fill_ellipse(s, 250, 82, 56, 52, rtl ? rgba(86u, 192u, 255u, 70u) : rgba(255u, 96u, 86u, 70u), true);
    draw_ascii_matrix(s, 14, 24, 3, false, anime_duel_portrait(rtl), make_kit_sprite_palette(left_kit, rtl));
    draw_ascii_matrix(s, 198, 24, 3, true, anime_duel_portrait(!rtl), make_kit_sprite_palette(right_kit, !rtl));

    // Jagged golden anime lightning split down center seam.
    static constexpr std::array<int, 9> kBoltX{{166, 152, 168, 150, 166, 148, 164, 152, 164}};
    for (std::size_t i = 0u; i + 1u < kBoltX.size(); ++i) {
        const int y0 = static_cast<int>(i) * 18;
        const int y1 = std::min(kCt2CanvasH - 1, static_cast<int>(i + 1u) * 18);
        draw_line(s, kBoltX[i], y0, kBoltX[i + 1u], y1, rgba(255u, 220u, 82u), 5, false);
        draw_line(s, kBoltX[i], y0, kBoltX[i + 1u], y1, rgba(255u, 255u, 248u), 2, false);
    }

    // Center diamond VS crest.
    const int cx = 160, cy = 72;
    for (int dy = -16; dy <= 16; ++dy) {
        const int hw = 16 - std::abs(dy);
        s.fill_rect(cx - hw, cy + dy, hw * 2 + 1, 1, rgba(20u, 24u, 52u));
        s.set_pixel(cx - hw, cy + dy, rgba(255u, 214u, 72u));
        s.set_pixel(cx + hw, cy + dy, rgba(255u, 214u, 72u));
    }
    // Crisp pixel "VS" glyph inside diamond.
    draw_line(s, cx - 8, cy - 5, cx - 4, cy + 5, rgba(255u, 232u, 108u), 2, false);
    draw_line(s, cx - 4, cy + 5, cx, cy - 5, rgba(255u, 232u, 108u), 2, false);
    s.fill_rect(cx + 2, cy - 5, 6, 2, rgba(255u, 255u, 255u));
    s.fill_rect(cx + 2, cy - 1, 6, 2, rgba(255u, 255u, 255u));
    s.fill_rect(cx + 2, cy + 3, 6, 2, rgba(255u, 255u, 255u));
    s.fill_rect(cx + 2, cy - 4, 2, 4, rgba(255u, 255u, 255u));
    s.fill_rect(cx + 6, cy, 2, 4, rgba(255u, 255u, 255u));
    overlay_optional_chr_crest(s, in);
}

inline void render_shot_keeper_scene(ClassicRgbaSurface& s, const ClassicCt2StageInput& in) {
    const ClassicTeamKit home_k = in.sprite_pack ? in.sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    const std::uint8_t away_id = static_cast<std::uint8_t>((std::min<unsigned>(in.stage0, 33u) + 3u) % classic_team_kit_count);
    const ClassicTeamKit away_k = in.sprite_pack ? in.sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);
    const ClassicTeamKit keeper_k = in.home_possession ? away_k : home_k;

    constexpr int goalline_y = 110;
    draw_stadium_sky_and_crowd(s, 46, in.anim_tick, keeper_k.jersey_primary);

    // Penalty-box striped turf beneath goal.
    s.fill_rect(0, 46, kCt2CanvasW, kCt2CanvasH - 46, rgba(22u, 102u, 54u));
    for (int y = 46; y < kCt2CanvasH; y += 10) {
        s.fill_rect(0, y, kCt2CanvasW, 5, rgba(30u, 126u, 66u));
    }
    // Crisp white goal-line & 6-yard perspective lines.
    s.fill_rect(0, goalline_y, kCt2CanvasW, 2, rgba(244u, 248u, 255u));
    draw_line(s, 28, goalline_y, 0, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);
    draw_line(s, kCt2CanvasW - 29, goalline_y, kCt2CanvasW - 1, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);

    // 3D-perspective goalpost frame & diamond white net mesh.
    constexpr int gx0 = 36, gx1 = 284, gy0 = 26;
    constexpr int bx0 = 56, bx1 = 264, by0 = 40, by1 = 104;
    s.fill_rect(bx0, by0, bx1 - bx0, by1 - by0, rgba(12u, 30u, 48u, 110u), true);
    for (int d = -120; d < 280; d += 14) {
        draw_line(s, std::clamp(bx0 + d, bx0, bx1), std::clamp(by0 - std::min(0, d), by0, by1),
                  std::clamp(bx0 + d + (by1 - by0), bx0, bx1), std::clamp(by0 + (bx1 - (bx0 + d)), by0, by1),
                  rgba(218u, 232u, 246u, 145u), 1, true);
        draw_line(s, std::clamp(bx0 + d, bx0, bx1), std::clamp(by1 + std::min(0, d), by0, by1),
                  std::clamp(bx0 + d + (by1 - by0), bx0, bx1), std::clamp(by1 - (bx1 - (bx0 + d)), by0, by1),
                  rgba(218u, 232u, 246u, 145u), 1, true);
    }
    // Side net panels.
    draw_line(s, gx0, gy0, bx0, by0, rgba(212u, 224u, 240u), 2, false);
    draw_line(s, gx1, gy0, bx1, by0, rgba(212u, 224u, 240u), 2, false);
    draw_line(s, gx0, goalline_y, bx0, by1, rgba(212u, 224u, 240u), 2, false);
    draw_line(s, gx1, goalline_y, bx1, by1, rgba(212u, 224u, 240u), 2, false);
    // Thick shaded outer goalposts & crossbar.
    s.fill_rect(gx0 - 3, gy0, 6, goalline_y - gy0 + 2, rgba(246u, 250u, 255u));
    s.fill_rect(gx0 + 1, gy0 + 3, 2, goalline_y - gy0 - 1, rgba(164u, 180u, 206u));
    s.fill_rect(gx1 - 3, gy0, 6, goalline_y - gy0 + 2, rgba(246u, 250u, 255u));
    s.fill_rect(gx1 - 3, gy0 + 3, 2, goalline_y - gy0 - 1, rgba(164u, 180u, 206u));
    s.fill_rect(gx0 - 3, gy0 - 3, gx1 - gx0 + 7, 6, rgba(246u, 250u, 255u));
    s.fill_rect(gx0, gy0 + 1, gx1 - gx0, 2, rgba(164u, 180u, 206u));

    // Outstretched diving goalkeeper sprite (44x20 @ scale 3 = 132x60 px!).
    const bool flip = in.right_to_left;
    const int gk_x = flip ? 66 : 124;
    const int gk_y = 56;
    fill_ellipse(s, gk_x + 66, 114, 48, 5, rgba(8u, 28u, 16u, 165u), true);
    // Dive speed afterimage streaks trailing behind his feet.
    for (int k = 0; k < 4; ++k) {
        const int sx = flip ? (gk_x - 24 + k * 5) : (gk_x + 114 + k * 6);
        s.fill_rect(sx, gk_y + 14 + k * 7, 28, 2, rgba(188u, 240u, 255u, 175u), true);
    }
    Ct2SpritePalette gk_pal = make_kit_sprite_palette(keeper_k, false);
    gk_pal.jersey = rgba(36u, 164u, 118u);
    gk_pal.jersey_shade = rgba(20u, 110u, 78u);
    gk_pal.trim = rgba(244u, 204u, 76u);
    gk_pal.shorts = rgba(24u, 32u, 48u);
    draw_ascii_matrix(s, gk_x, gk_y, 3, flip, keeper_dive_sprite(), gk_pal);

    // Blazing Special Shot comet tail + shockwave rings + paneled ball screaming toward top corner!
    const int bx = flip ? 236 : 80;
    const int by = 64;
    const int tail_x = flip ? (bx - 70) : (bx - 64);
    const int tail_y = by + 44;
    draw_line(s, flip ? (bx + 62) : tail_x, tail_y, bx, by, rgba(255u, 142u, 38u, 140u), 16, true);
    draw_line(s, flip ? (bx + 54) : (tail_x + 8), tail_y - 5, bx, by, rgba(255u, 214u, 72u, 210u), 9, true);
    draw_line(s, flip ? (bx + 42) : (tail_x + 18), tail_y - 10, bx, by, rgba(255u, 252u, 224u, 230u), 4, true);
    fill_circle(s, bx, by, 18, rgba(255u, 198u, 64u, 85u), true);
    fill_circle(s, bx, by, 14, rgba(255u, 244u, 180u, 140u), true);
    draw_soccer_ball(s, bx, by, 11, static_cast<std::uint8_t>(in.anim_tick / 2u));
    // Shockwave ring pixels.
    for (int a = 0; a < 24; ++a) {
        const double ang = static_cast<double>(a) * 6.2831853 / 24.0;
        const int px = bx + static_cast<int>(std::lround(std::cos(ang) * 20.0));
        const int py = by + static_cast<int>(std::lround(std::sin(ang) * 20.0));
        if (px >= 0 && px < kCt2CanvasW && py >= 0 && py < kCt2CanvasH) {
            s.blend_pixel(px, py, rgba(255u, 236u, 138u, 220u));
        }
    }
    overlay_optional_chr_crest(s, in);
}

} // namespace ct2_detail

inline ClassicRgbaSurface render_classic_ct2_cinematic_stage(const ClassicCt2StageInput& in) {
    ClassicRgbaSurface surf = ClassicRgbaSurface::create(
        ct2_detail::kCt2CanvasW, ct2_detail::kCt2CanvasH, ClassicPixelFormat::bgra8888);
    if (surf.empty()) {
        return surf;
    }
    switch (in.scene) {
    case ClassicCt2SceneKind::duel:
        ct2_detail::render_duel_scene(surf, in);
        break;
    case ClassicCt2SceneKind::shot_keeper:
        ct2_detail::render_shot_keeper_scene(surf, in);
        break;
    case ClassicCt2SceneKind::dribble:
    case ClassicCt2SceneKind::none:
    default:
        ct2_detail::render_dribble_scene(surf, in);
        break;
    }
    return surf;
}

inline ClassicCt2BottomPanelView build_classic_ct2_bottom_panel_view(
    const MatchRuntimeState& state,
    ClassicCt2SceneKind scene,
    ClassicLanguage lang,
    const ClassicSpritePackRenderer* sprite_pack,
    const ClassicNameBankOverride* name_overrides = nullptr) {
    ClassicCt2BottomPanelView out{};
    if (scene == ClassicCt2SceneKind::none) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);
    const auto wrap_bidi = [rtl](const std::wstring& s) -> std::wstring {
        return rtl ? (L"\u202A" + s + L"\u202C") : s;
    };

    out.active = true;
    out.right_to_left = rtl;
    out.scene = scene;

    const auto& field = state.session.current.field;
    const std::uint8_t stg0 = state.session.experience
        ? std::min<std::uint8_t>(state.session.experience->opponent_stage, 33u)
        : std::uint8_t{0u};
    const std::uint8_t away_id = static_cast<std::uint8_t>((static_cast<unsigned>(stg0) + 3u) % classic_team_kit_count);
    out.home_kit = sprite_pack ? sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    out.away_kit = sprite_pack ? sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);

    const std::uint8_t owner = field.ball_owner < 22u
        ? field.ball_owner
        : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
    const auto& carrier = field.roster[owner];
    const bool home_own = owner < 11u;
    out.actor_kit = home_own ? out.home_kit : out.away_kit;

    if (carrier.type > 0u) {
        out.actor_name = classic_player_type_name(carrier.type, lang, name_overrides);
    } else {
        out.actor_name = std::wstring(classic_ct2_pick(
            lang, L"Tsubasa #10", L"\u0645\u0627\u062C\u062F", L"\u7FFC #10"));
    }
    const unsigned lv = carrier.level > 0u ? unsigned(carrier.level) : 5u;
    const unsigned guts = carrier.stamina > 0u ? unsigned(carrier.stamina) : 720u;
    out.guts_pct = static_cast<std::uint8_t>(std::clamp<unsigned>((guts * 100u) / 999u, 15u, 100u));

    out.lv_guts_badge = std::wstring(classic_ct2_pick(lang, L"LV ", L"\u0645.", L"LV ")) +
        wrap_bidi(std::to_wstring(lv)) +
        std::wstring(classic_ct2_pick(lang, L" \u00B7 GUTS ", L" \u00B7 \u0637\u0627\u0642\u0629 ", L" \u00B7 \u30AC\u30C3\u30C4 ")) +
        wrap_bidi(std::to_wstring(guts));

    out.mode_chip = std::wstring(classic_ct2_pick(
        lang, L"CT2 CINEMATIC \u00B7 F7", L"\u0645\u0634\u0647\u062F \u0645\u0627\u062C\u062F \u00B7 \u202AF7\u202C", L"CT2\u6F14\u51FA \u00B7 F7"));

    if (scene == ClassicCt2SceneKind::duel) {
        out.command_labels = {
            std::wstring(classic_ct2_pick(lang, L"DRIBBLE", L"\u0645\u0631\u0627\u0648\u063A\u0629", L"\u30C9\u30EA\u30D6\u30EB")),
            std::wstring(classic_ct2_pick(lang, L"ONE-TWO", L"\u062B\u0646\u0627\u0626\u064A\u0629", L"\u30EF\u30F3\u30C4\u30FC")),
            std::wstring(classic_ct2_pick(lang, L"PASS", L"\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9")),
            std::wstring(classic_ct2_pick(lang, L"SHOOT", L"\u062A\u0633\u062F\u064A\u062F", L"\u30B7\u30E5\u30FC\u30C8"))};
        out.commentary_line1 = std::wstring(classic_ct2_pick(
            lang,
            L"Rival defender closes the lane \u2014 clash imminent!",
            L"\u0627\u0644\u0645\u062F\u0627\u0641\u0639 \u064A\u063A\u0644\u0642 \u0627\u0644\u0637\u0631\u064A\u0642 \u2014 \u0645\u0648\u0627\u062C\u0647\u0629 \u0645\u0628\u0627\u0634\u0631\u0629!",
            L"\u30C7\u30A3\u30D5\u30A7\u30F3\u30C0\u30FC\u304C\u8FEB\u308B\uFF01\u4E00\u5BFE\u4E00\u306E\u653B\u9632\uFF01"));
        out.commentary_line2 = std::wstring(classic_ct2_pick(
            lang,
            L"Select technique to break past the block.",
            L"\u0627\u062E\u062A\u0631 \u0627\u0644\u0623\u0645\u0631 \u0644\u062A\u062C\u0627\u0648\u0632 \u0627\u0644\u0631\u0642\u0627\u0628\u0629.",
            L"\u30B3\u30DE\u30F3\u30C9\u3092\u9078\u3093\u3067\u7A81\u7834\u305B\u3088\uFF01"));
    } else if (scene == ClassicCt2SceneKind::shot_keeper) {
        out.selected_cmd = 3u;
        out.command_labels = {
            std::wstring(classic_ct2_pick(lang, L"PASS", L"\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9")),
            std::wstring(classic_ct2_pick(lang, L"VOLLEY", L"\u0639\u0644\u0649 \u0627\u0644\u0637\u0627\u0626\u0631", L"\u30DC\u30EC\u30FC")),
            std::wstring(classic_ct2_pick(lang, L"SHOOT", L"\u062A\u0633\u062F\u064A\u062F", L"\u30B7\u30E5\u30FC\u30C8")),
            std::wstring(classic_ct2_pick(lang, L"DRIVE SHOT", L"\u0627\u0644\u0631\u0645\u064A\u0629 \u0627\u0644\u0633\u0627\u062D\u0642\u0629", L"\u30C9\u30E9\u30A4\u30D6\u30B7\u30E5\u30FC\u30C8"))};
        out.commentary_line1 = std::wstring(classic_ct2_pick(
            lang,
            L"Blazing Drive Shot rockets toward the top corner!",
            L"\u062A\u0633\u062F\u064A\u062F\u0629 \u0635\u0627\u0631\u0648\u062E\u064A\u0629 \u0646\u062D\u0648 \u0627\u0644\u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u0639\u0644\u064A\u0627!",
            L"\u70C8\u706B\u306E\u30C9\u30E9\u30A4\u30D6\u30B7\u30E5\u30FC\u30C8\u304C\u30B4\u30FC\u30EB\u3078\u98DB\u3076\uFF01"));
        out.commentary_line2 = std::wstring(classic_ct2_pick(
            lang,
            L"Goalkeeper launches at full stretch across the net!",
            L"\u0627\u0644\u062D\u0627\u0631\u0633 \u064A\u0631\u062A\u0645\u064A \u0628\u0643\u0627\u0645\u0644 \u0642\u0648\u062A\u0647 \u0644\u0625\u0646\u0642\u0627\u0630 \u0627\u0644\u0645\u0631\u0645\u0649!",
            L"\u30AD\u30FC\u30D1\u30FC\u304C\u5168\u8EAB\u3092\u4F38\u3070\u3057\u3066\u98DB\u3073\u3064\u304F\uFF01"));
    } else {
        out.command_labels = {
            std::wstring(classic_ct2_pick(lang, L"DRIBBLE", L"\u0645\u0631\u0627\u0648\u063A\u0629", L"\u30C9\u30EA\u30D6\u30EB")),
            std::wstring(classic_ct2_pick(lang, L"PASS", L"\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9")),
            std::wstring(classic_ct2_pick(lang, L"SHOOT", L"\u062A\u0633\u062F\u064A\u062F", L"\u30B7\u30E5\u30FC\u30C8")),
            std::wstring(classic_ct2_pick(lang, L"SPECIAL", L"\u0645\u0647\u0627\u0631\u0629", L"\u5FC5\u6BBA\u6280"))};
        out.commentary_line1 = std::wstring(classic_ct2_pick(
            lang,
            L"Majid bursts past midfield \u2014 defenders closing in!",
            L"\u0645\u0627\u062C\u062F \u064A\u0646\u0637\u0644\u0642 \u0628\u0627\u0644\u0643\u0631\u0629 \u0639\u0628\u0631 \u0648\u0633\u0637 \u0627\u0644\u0645\u0644\u0639\u0628!",
            L"\u7FFC\u304C\u4E2D\u76E4\u3092\u30C9\u30EA\u30D6\u30EB\u3067\u99C6\u3051\u4E0A\u304C\u308B\uFF01"));
        out.commentary_line2 = std::wstring(classic_ct2_pick(
            lang,
            L"Press [Z/Enter] for tactical menu or keep driving forward.",
            L"\u0627\u0636\u063A\u0637 \u202A[Z/Enter]\u202C \u0644\u0641\u062A\u062D \u0627\u0644\u0623\u0648\u0627\u0645\u0631 \u0623\u0648 \u0648\u0627\u0635\u0644 \u0627\u0644\u062A\u0642\u062F\u0645.",
            L"[Z/Enter]\u3067\u30B3\u30DE\u30F3\u30C9\u3092\u958B\u304F\u304B\u3001\u305D\u306E\u307E\u307E\u7A81\u9032\u305B\u3088\uFF01"));
    }

    auto norm_pt = [](int wx, int wy) -> std::pair<std::uint16_t, std::uint16_t> {
        const std::uint16_t nx = static_cast<std::uint16_t>(std::clamp((wx - 48) * 1000 / 160, 20, 980));
        const std::uint16_t ny = static_cast<std::uint16_t>(std::clamp((wy - 80) * 1000 / 96, 40, 960));
        return {nx, ny};
    };

    out.radar_markers.reserve(22u);
    {
        const auto [hx, hy] = norm_pt(50, static_cast<int>(state.home_keeper_y.value_or(128u)));
        out.radar_markers.push_back({hx, hy, true, true, owner == 0u});
        const auto [ax, ay] = norm_pt(205, 128);
        out.radar_markers.push_back({ax, ay, false, true, owner == 11u});
    }
    for (std::uint8_t id = 1u; id <= 21u; ++id) {
        if (id == 11u) continue;
        const auto& mp = field.motion[field_motion_index(id)];
        const auto [mx, my] = norm_pt(mp.x >> 8, mp.y >> 8);
        out.radar_markers.push_back({mx, my, id < 11u, false, owner == id});
    }
    const auto ball = match_ball_view(state);
    if (ball.x >= 48 && ball.x <= 208 && ball.y >= 80 && ball.y <= 176) {
        const auto [bx, by] = norm_pt(ball.x, ball.y);
        out.has_ball = true;
        out.ball_x = bx;
        out.ball_y = by;
    }

    return out;
}

} // namespace captain
