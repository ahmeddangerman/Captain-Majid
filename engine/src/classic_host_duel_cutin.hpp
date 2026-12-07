#pragma once

#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_match_clock_view.hpp"
#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_mod_manifest.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_choreo_host_bridge.hpp"
#include "captain/classic_host_foundation_runtime.hpp"
#include "captain/classic_localization.hpp"
#include "captain/control_session.hpp"
#include "captain/match_runtime.hpp"
#include "captain/phase_session.hpp"
#include "classic_host_audio.hpp"
#include "classic_host_story.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace captain {

enum class ClassicDuelCutInBeatKind : std::uint8_t {
    none = 0,
    shot_windup = 1,
    ball_flight_streak = 2,
    defender_clash = 3,
    keeper_duel = 4,
    stunned_keeper = 5,
    shot_approach = 6,
    keeper_outlet = 7,
    goal_celebration = 8
};

enum class ClassicDuelCutInTacticalKind : std::uint8_t {
    none = 0,
    aerial_high = 1,
    aerial_low = 2,
    corner_kick = 3,
    free_kick = 4,
    penalty_kick = 5
};

struct ClassicCutInRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    constexpr int right() const noexcept { return x + w; }
    constexpr int bottom() const noexcept { return y + h; }
    constexpr bool valid() const noexcept { return w > 0 && h > 0; }
    constexpr bool overlaps(const ClassicCutInRect& other) const noexcept {
        if (!valid() || !other.valid()) {
            return false;
        }
        return x < other.right() && right() > other.x &&
               y < other.bottom() && bottom() > other.y;
    }
    constexpr bool contains(const ClassicCutInRect& inner) const noexcept {
        if (!valid() || !inner.valid()) {
            return false;
        }
        return inner.x >= x && inner.y >= y &&
               inner.right() <= right() && inner.bottom() <= bottom();
    }
};

struct ClassicDuelCutInLayout {
    bool compact = false;
    ClassicCutInRect card{};
    ClassicCutInRect beat_badge{};
    ClassicCutInRect script_tag{};
    ClassicCutInRect tactical_badge{};
    ClassicCutInRect special_badge{};
    ClassicCutInRect speed_badge{};
    ClassicCutInRect left_portrait{};
    ClassicCutInRect right_portrait{};
    ClassicCutInRect headline{};
    ClassicCutInRect left_actor_name{};
    ClassicCutInRect right_actor_name{};
    ClassicCutInRect left_actor_stats{};
    ClassicCutInRect right_actor_stats{};
    ClassicCutInRect primary_bar{};
    ClassicCutInRect guts_bar{};
    ClassicCutInRect power_line{};
    ClassicCutInRect progress_bar{};
    ClassicCutInRect controls_hint{};
    ClassicCutInRect telemetry_ribbon{};
    ClassicCutInRect outcome_pill{};
    ClassicCutInRect stamina_strip{};
};

inline ClassicDuelCutInLayout compute_classic_duel_cutin_layout(
    int pitch_x,
    int pitch_y,
    int pitch_w,
    int pitch_h,
    bool rtl,
    bool has_special,
    bool has_tactical) noexcept {
    ClassicDuelCutInLayout out{};

    const int pad_x = (pitch_w >= 640) ? 22 : (pitch_w >= 480 ? 10 : 6);
    const int pad_y = (pitch_h >= 360) ? 12 : 6;
    const int bx = pitch_x + pad_x;
    const int by = pitch_y + pad_y;
    const int bw = std::max(260, pitch_w - pad_x * 2);
    const int target_bh = (pitch_h >= 300) ? 198 : (pitch_h >= 240 ? 168 : 152);
    const int bh = std::min(std::max(140, pitch_h - pad_y * 2), target_bh);
    const bool compact = (pitch_w < 460 || bh < 188);
    out.compact = compact;
    out.card = ClassicCutInRect{bx, by, bw, bh};

    const int margin = compact ? 6 : 12;
    const int gap = compact ? 3 : 6;
    const int header_h = compact ? 18 : 22;
    const int header_y = by + (compact ? 5 : 8);
    const int inner_w = std::max(220, bw - margin * 2);

    const int spd_w = compact ? 32 : 50;
    const int beat_w = std::min(compact ? 82 : 160, (inner_w * 28) / 100);
    const int script_w = std::min(compact ? 56 : 98, (inner_w * 18) / 100);
    const int used_fixed = beat_w + script_w + spd_w + gap * 2;
    const int flex_avail = std::max(0, inner_w - used_fixed);

    int tact_w = 0;
    int spec_w = 0;
    if (has_tactical && has_special) {
        const int flex_pool = std::max(0, flex_avail - gap * 2);
        tact_w = std::min(compact ? 70 : 140, (flex_pool * 46) / 100);
        spec_w = std::min(compact ? 72 : 168, std::max(0, flex_pool - tact_w));
    } else if (has_tactical) {
        tact_w = std::min(compact ? 90 : 156, std::max(0, flex_avail - gap));
    } else if (has_special) {
        spec_w = std::min(compact ? 96 : 178, std::max(0, flex_avail - gap));
    }

    int cur_l = bx + margin;
    int cur_r = bx + bw - margin;
    auto push_leading = [&](int w) -> ClassicCutInRect {
        if (w <= 0) {
            return ClassicCutInRect{};
        }
        if (rtl) {
            cur_r -= w;
            const ClassicCutInRect r{cur_r, header_y, w, header_h};
            cur_r -= gap;
            return r;
        }
        const ClassicCutInRect r{cur_l, header_y, w, header_h};
        cur_l += w + gap;
        return r;
    };

    out.beat_badge = push_leading(beat_w);
    out.script_tag = push_leading(script_w);
    if (has_tactical && tact_w > 0) {
        out.tactical_badge = push_leading(tact_w);
    }
    if (has_special && spec_w > 0) {
        out.special_badge = push_leading(spec_w);
    }
    const int spd_x = rtl ? (bx + margin) : (bx + bw - margin - spd_w);
    out.speed_badge = ClassicCutInRect{spd_x, header_y, spd_w, header_h};

    const int p_size = (pitch_w >= 700) ? 76 : (pitch_w >= 480 ? 64 : 40);
    const int body_y = header_y + header_h + (compact ? 4 : 6);
    out.left_portrait = ClassicCutInRect{bx + margin, body_y + 2, p_size, p_size};
    out.right_portrait = ClassicCutInRect{bx + bw - margin - p_size, body_y + 2, p_size, p_size};

    const int mid_gap = compact ? 6 : 10;
    const int mid_x = out.left_portrait.right() + mid_gap;
    const int mid_w = std::max(120, out.right_portrait.x - mid_gap - mid_x);
    const int col_gap = compact ? 6 : 10;
    const int half_w = std::max(40, (mid_w - col_gap) / 2);

    const int hl_h = compact ? 16 : 22;
    out.headline = ClassicCutInRect{mid_x, body_y, mid_w, hl_h};

    const int name_y = out.headline.bottom() + (compact ? 1 : 3);
    const int name_h = compact ? 14 : 18;
    out.left_actor_name = ClassicCutInRect{mid_x, name_y, half_w, name_h};
    out.right_actor_name = ClassicCutInRect{mid_x + half_w + col_gap, name_y, half_w, name_h};

    const int st_y = out.left_actor_name.bottom() + 1;
    const int st_h = compact ? 13 : 16;
    out.left_actor_stats = ClassicCutInRect{mid_x, st_y, half_w, st_h};
    out.right_actor_stats = ClassicCutInRect{mid_x + half_w + col_gap, st_y, half_w, st_h};

    const int pri_y = out.left_actor_stats.bottom() + (compact ? 3 : 5);
    const int pri_h = compact ? 9 : 12;
    out.primary_bar = ClassicCutInRect{mid_x, pri_y, mid_w, pri_h};

    const int guts_y = out.primary_bar.bottom() + (compact ? 2 : 4);
    const int guts_h = compact ? 6 : 8;
    out.guts_bar = ClassicCutInRect{mid_x, guts_y, mid_w, guts_h};

    const int pl_y = out.guts_bar.bottom() + 2;
    const int pl_h = compact ? 13 : 17;
    out.power_line = ClassicCutInRect{mid_x, pl_y, mid_w, pl_h};

    const int prog_h = compact ? 4 : 6;
    const int hint_h = compact ? 13 : 16;
    const int footer_pad = compact ? 4 : 6;
    const int hint_y = by + bh - footer_pad - hint_h;
    const int prog_y = hint_y - (compact ? 3 : 5) - prog_h;
    out.progress_bar = ClassicCutInRect{bx + margin, prog_y, inner_w, prog_h};
    out.controls_hint = ClassicCutInRect{bx + margin, hint_y, inner_w, hint_h};

    const int rib_y = out.power_line.bottom() + 2;
    const int rib_max_bottom = out.progress_bar.y - (compact ? 2 : 3);
    const int rib_h = std::max(0, rib_max_bottom - rib_y);
    if (rib_h >= 12) {
        const int clamped_h = std::min(compact ? 14 : 16, rib_h);
        out.telemetry_ribbon = ClassicCutInRect{mid_x, rib_y, mid_w, clamped_h};
        const int pill_gap = compact ? 4 : 6;
        const int out_w = std::clamp((mid_w * 54) / 100, 60, std::max(60, mid_w - 60 - pill_gap));
        const int stam_w = std::max(0, mid_w - out_w - pill_gap);
        if (rtl) {
            out.stamina_strip = ClassicCutInRect{mid_x, rib_y, stam_w, clamped_h};
            out.outcome_pill = ClassicCutInRect{mid_x + stam_w + pill_gap, rib_y, out_w, clamped_h};
        } else {
            out.outcome_pill = ClassicCutInRect{mid_x, rib_y, out_w, clamped_h};
            out.stamina_strip = ClassicCutInRect{mid_x + out_w + pill_gap, rib_y, stam_w, clamped_h};
        }
    }
    return out;
}

struct ClassicDuelCutInScreenFx {
    std::uint8_t flash_alpha = 0u;
    int shake_offset_x = 0;
    int shake_offset_y = 0;

    bool flash_active() const noexcept { return flash_alpha > 0u; }
    bool shake_active() const noexcept { return shake_offset_x != 0 || shake_offset_y != 0; }
};

struct ClassicDuelCutInActorView {
    bool visible = false;
    bool is_attacker = false;
    bool is_home = true;
    bool mirror_horizontal = false;
    std::uint8_t slot_id = 0u;
    std::uint8_t player_type = 0u;
    std::uint8_t level = 0u;
    std::uint16_t stamina = 0u;
    std::uint16_t power = 0u;
    std::uint8_t stamina_pct = 50u;
    std::wstring name{};
    std::wstring role_badge{};
    std::wstring lv_label{};
    std::wstring guts_label{};
    ClassicStoryPortraitSlotView portrait{};
};

struct ClassicDuelCutInView {
    bool active = false;
    bool right_to_left = false;
    ClassicDuelCutInBeatKind beat_kind = ClassicDuelCutInBeatKind::none;
    ClassicDuelCutInTacticalKind tactical_kind = ClassicDuelCutInTacticalKind::none;
    std::uint8_t script_id = 0u;
    bool phase_derived = false;
    bool is_special_move = false;
    bool is_goal_flash = false;
    bool is_keeper_beat = false;
    bool is_ball_flight_beat = false;
    bool is_keeper_dive_freeze = false;
    bool has_net_ripple = false;
    bool hitstop_active = false;
    bool has_flame_trail = false;
    bool is_aerial_duel = false;
    bool is_set_piece_beat = false;
    bool attacker_on_display_left = true;
    std::uint16_t elapsed_frames = 0u;
    std::uint16_t total_frames = 0u;
    std::uint8_t progress_pct = 0u;
    std::uint8_t streak_phase = 0u;
    std::uint8_t net_ripple_phase = 0u;
    std::uint8_t left_power_pct = 50u;
    std::uint8_t left_guts_pct = 50u;
    std::size_t queued_remaining = 0u;
    ClassicDialogueSpeedMode speed_mode = ClassicDialogueSpeedMode::normal_1x;
    ClassicDuelCutInScreenFx screen_fx{};

    std::wstring beat_badge{};
    std::wstring script_tag{};
    std::wstring tactical_badge{};
    std::wstring special_move_badge{};
    std::wstring speed_badge{};
    std::wstring impact_callout{};
    std::wstring headline{};
    std::wstring power_line{};
    std::wstring guts_clash_line{};
    std::wstring controls_hint{};

    ClassicDuelCutInActorView display_left{};
    ClassicDuelCutInActorView display_right{};
    ClassicChoreoHostResolvedClips choreo_clips{};
    ClassicChoreoCutInFraming choreo_framing{};
};

inline ClassicChoreoSpeedMode to_classic_choreo_speed_mode(ClassicDialogueSpeedMode mode) noexcept {
    switch (mode) {
    case ClassicDialogueSpeedMode::fast_2x:
        return ClassicChoreoSpeedMode::fast_2x;
    case ClassicDialogueSpeedMode::instant:
        return ClassicChoreoSpeedMode::instant;
    case ClassicDialogueSpeedMode::normal_1x:
    default:
        return ClassicChoreoSpeedMode::normal_1x;
    }
}

inline ClassicChoreoHostSnapshot build_classic_choreo_host_snapshot(
    const MatchRuntimeState& state,
    ClassicLanguage lang = ClassicLanguage::english,
    float ball_vx = 0.0f,
    float ball_vy = 0.0f) noexcept {
    ClassicChoreoHostSnapshot snap{};
    const auto& session = state.session;
    const auto& field = session.current.field;

    const std::uint16_t raw_phase = static_cast<std::uint16_t>(session.phase);
    snap.phase = (raw_phase <= kClassicChoreoMaxKnownFieldPhase)
        ? session.phase
        : FieldSessionPhase::field;

    snap.has_special_move =
        (session.special_move_context && session.special_move_context->menu &&
         session.special_move_context->menu->stage != SpecialMoveMenuStage::choosing) ||
        (session.action && (session.action->action == 6u || session.action->move_flags != 0u)) ||
        (session.recovery && (session.recovery->attack_subtype & 64u) != 0u);

    snap.is_keeper_interaction =
        (snap.phase == FieldSessionPhase::keeper_presentation_pending ||
         snap.phase == FieldSessionPhase::direct_keeper_result_pending ||
         snap.phase == FieldSessionPhase::stunned_keeper_decided ||
         snap.phase == FieldSessionPhase::keeper_outlet_pending ||
         snap.phase == FieldSessionPhase::keeper_area_defense_poll ||
         snap.phase == FieldSessionPhase::keeper_area_special_poll ||
         snap.phase == FieldSessionPhase::direct_keeper_menu_pending);

    snap.is_goal_scored =
        (snap.phase == FieldSessionPhase::goal_celebration_pending ||
         snap.phase == FieldSessionPhase::area_action4_keeper_result0_goal ||
         snap.phase == FieldSessionPhase::player3_area_goal_scored ||
         snap.phase == FieldSessionPhase::ordinary_return_goal_area_goal_scored);

    snap.is_pk_active =
        !snap.is_goal_scored &&
        (session.original_penalty.has_value() ||
         snap.phase == FieldSessionPhase::penalty_shootout_pending);

    snap.is_ceremony_active =
        (snap.phase == FieldSessionPhase::goal_kickoff_pending ||
         snap.phase == FieldSessionPhase::kickoff_formation_placed ||
         snap.phase == FieldSessionPhase::kickoff_receiver_selected ||
         snap.phase == FieldSessionPhase::kickoff_ball_placed ||
         snap.phase == FieldSessionPhase::kickoff_control_pending ||
         snap.phase == FieldSessionPhase::observed_period_display ||
         snap.phase == FieldSessionPhase::observed_period_dispatch ||
         snap.phase == FieldSessionPhase::period_end ||
         snap.phase == FieldSessionPhase::match_result_pending);

    const std::uint8_t owner_slot = (field.ball_owner < 22u)
        ? field.ball_owner
        : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
    snap.primary_is_home = (owner_slot < 11u);
    snap.primary_facing_left = !snap.primary_is_home;
    snap.rtl_layout = is_classic_rtl(lang);

    std::uint8_t opp_slot = snap.primary_is_home ? std::uint8_t{11u} : std::uint8_t{0u};
    if (!snap.is_keeper_interaction) {
        if (session.recovery && session.recovery->opposing_player < 22u &&
            session.recovery->opposing_player != owner_slot) {
            opp_slot = session.recovery->opposing_player;
        } else if (session.shot_progress && session.shot_progress->defender_id < 22u &&
                   session.shot_progress->defender_id != owner_slot) {
            opp_slot = session.shot_progress->defender_id;
        }
    }

    const auto slot_to_actor = [](const auto& roster, std::uint8_t slot) noexcept -> std::uint8_t {
        if (slot < 22u && roster[slot].type != 0u) {
            return roster[slot].type;
        }
        if (slot == 0u || slot == 11u) {
            return 1u;
        }
        return static_cast<std::uint8_t>(slot < 11u ? slot : (slot - 10u));
    };

    snap.primary_actor_id = slot_to_actor(field.roster, owner_slot);
    snap.secondary_actor_id = slot_to_actor(field.roster, opp_slot);

    const std::uint8_t stage0 = (session.experience && session.experience->opponent_stage < 34u)
        ? session.experience->opponent_stage
        : std::uint8_t{0u};
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stage0) + 3u) % kClassicChoreoMaxTeamCount);
    snap.primary_team_id = snap.primary_is_home ? std::uint8_t{0u} : away_id;
    snap.secondary_team_id = snap.primary_is_home ? away_id : std::uint8_t{0u};

    const auto stam_to_pct = [](std::uint16_t stamina) noexcept -> std::uint8_t {
        return static_cast<std::uint8_t>(
            std::clamp<unsigned>((static_cast<unsigned>(stamina) * 100u) / 999u, 1u, 100u));
    };
    snap.primary_stamina_pct = stam_to_pct(field.roster[owner_slot < 22u ? owner_slot : 0u].stamina);
    snap.secondary_stamina_pct = stam_to_pct(field.roster[opp_slot < 22u ? opp_slot : 11u].stamina);

    const std::uint8_t ball_v = session.recovery
        ? session.recovery->ball_variant
        : (session.area_pass_contact ? session.area_pass_contact->saved_ball_variant : std::uint8_t{0u});
    if (snap.has_special_move) {
        if (snap.primary_actor_id == 9u) {
            snap.shot_archetype = ClassicChoreoShotArchetype::tiger;
        } else if (snap.primary_actor_id == 10u) {
            snap.shot_archetype = (ball_v == 2u)
                ? ClassicChoreoShotArchetype::overhead
                : ClassicChoreoShotArchetype::drive;
        } else if (snap.primary_actor_id == 11u) {
            snap.shot_archetype = ClassicChoreoShotArchetype::twin;
        } else if (snap.primary_actor_id == 14u) {
            snap.shot_archetype = ClassicChoreoShotArchetype::cyclone;
        } else if (away_id >= 20u && !snap.primary_is_home) {
            snap.shot_archetype = ClassicChoreoShotArchetype::fire;
        } else {
            snap.shot_archetype = ClassicChoreoShotArchetype::falcon;
        }
    } else if (ball_v == 2u) {
        snap.shot_archetype = ClassicChoreoShotArchetype::volley;
    } else {
        snap.shot_archetype = ClassicChoreoShotArchetype::ordinary;
    }

    if (snap.phase == FieldSessionPhase::stunned_keeper_decided) {
        snap.keeper_reaction = ClassicChoreoKeeperReaction::stunned_recovery;
    } else if (snap.is_goal_scored) {
        snap.keeper_reaction = snap.has_special_move
            ? ClassicChoreoKeeperReaction::blow_away_net
            : ClassicChoreoKeeperReaction::catch_clean;
    } else if (snap.phase == FieldSessionPhase::keeper_outlet_pending) {
        snap.keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
    } else if (snap.phase == FieldSessionPhase::direct_keeper_result_pending) {
        snap.keeper_reaction = snap.has_special_move
            ? ClassicChoreoKeeperReaction::post_ricochet
            : ClassicChoreoKeeperReaction::punch_rebound;
    } else {
        snap.keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
    }

    snap.pk_outcome = snap.is_goal_scored
        ? ClassicChoreoPkOutcome::goal_scored
        : (snap.has_special_move ? ClassicChoreoPkOutcome::post_miss : ClassicChoreoPkOutcome::keeper_save);
    if (snap.phase == FieldSessionPhase::observed_period_display ||
        snap.phase == FieldSessionPhase::observed_period_dispatch ||
        snap.phase == FieldSessionPhase::period_end) {
        snap.ceremony = ClassicChoreoCeremonyKind::halftime_whistle;
    } else if (snap.phase == FieldSessionPhase::match_result_pending) {
        snap.ceremony = ClassicChoreoCeremonyKind::trophy_lift;
    } else {
        snap.ceremony = ClassicChoreoCeremonyKind::kickoff_whistle;
    }

    snap.kick_direction = snap.primary_is_home ? std::uint8_t{2u} : std::uint8_t{0u};
    snap.keeper_direction = (snap.primary_is_home ? std::uint8_t{0u} : std::uint8_t{2u});
    snap.ball_x_px = std::clamp(static_cast<float>(field.ball_x), 0.0f, kClassicChoreoPitchWidthPx);
    snap.ball_y_px = std::clamp(static_cast<float>(field.ball_y), 0.0f, kClassicChoreoPitchHeightPx);
    snap.ball_vx = std::isfinite(ball_vx)
        ? std::clamp(ball_vx, -kClassicChoreoMaxVelocityPxPerFrame, kClassicChoreoMaxVelocityPxPerFrame)
        : 0.0f;
    snap.ball_vy = std::isfinite(ball_vy)
        ? std::clamp(ball_vy, -kClassicChoreoMaxVelocityPxPerFrame, kClassicChoreoMaxVelocityPxPerFrame)
        : 0.0f;
    snap.intensity = snap.has_special_move ? 1.5f : 1.0f;
    return snap;
}

inline std::wstring classic_cutin_rtl_num(std::uint64_t value, bool rtl);
inline std::wstring_view classic_cutin_pick(
    ClassicLanguage language,
    std::wstring_view en,
    std::wstring_view ar,
    std::wstring_view ja) noexcept;

inline std::wstring build_classic_choreo_replay_telemetry_line(
    const ClassicChoreoHostResolvedClips& clips,
    std::uint32_t tick,
    ClassicLanguage lang) {
    const bool rtl = is_classic_rtl(lang);
    const std::wstring tick_txt = classic_cutin_rtl_num(tick, rtl);
    const auto ascii_to_wide = [](std::string_view sv) {
        return std::wstring(sv.begin(), sv.end());
    };
    const std::wstring clip_w = rtl
        ? (std::wstring(1u, L'\u200e') + ascii_to_wide(clips.primary_clip_key()) + std::wstring(1u, L'\u200e'))
        : ascii_to_wide(clips.primary_clip_key());
    const std::wstring expr_w = rtl
        ? (std::wstring(1u, L'\u200e') + ascii_to_wide(clips.primary_expr_key()) + std::wstring(1u, L'\u200e'))
        : ascii_to_wide(clips.primary_expr_key());

    std::wstring line = std::wstring(classic_cutin_pick(
        lang,
        L"Choreo #",
        L"\u0627\u0644\u062A\u062D\u0631\u064A\u0643 #",
        L"\u6F14\u51FA #")) + tick_txt + L" \u00B7 " +
        std::wstring(classic_cutin_pick(lang, L"Clip ", L"\u0627\u0644\u062D\u0631\u0643\u0629 ", L"\u52D5\u4F5C ")) + clip_w + L" \u00B7 " +
        std::wstring(classic_cutin_pick(lang, L"Expr ", L"\u0627\u0644\u062A\u0639\u0628\u064A\u0631 ", L"\u8868\u60C5 ")) + expr_w;

    if (clips.net_active) {
        const unsigned pct = static_cast<unsigned>(std::clamp(clips.net_ripple_norm * 100.0f, 0.0f, 100.0f));
        line += std::wstring(classic_cutin_pick(
            lang, L" \u00B7 Net ", L" \u00B7 \u0627\u0644\u0634\u0628\u0627\u0643 ", L" \u00B7 \u30CD\u30C3\u30C8 ")) +
            classic_cutin_rtl_num(pct, rtl) + L"%";
    } else if (clips.post_clang_active) {
        line += std::wstring(classic_cutin_pick(
            lang, L" \u00B7 Post Clang", L" \u00B7 \u0627\u0631\u062A\u062F\u0627\u062F \u0627\u0644\u0642\u0627\u0626\u0645", L" \u00B7 \u30DD\u30B9\u30C8\u53CD\u5F3E"));
    } else if (clips.hitstop_active) {
        line += std::wstring(classic_cutin_pick(
            lang, L" \u00B7 Hitstop", L" \u00B7 \u062A\u062C\u0645\u064A\u062F \u0627\u0644\u0635\u062F\u0645\u0629", L" \u00B7 \u30D2\u30C3\u30C8\u30B9\u30C8\u30C3\u30D7"));
    }
    return line;
}


inline std::wstring classic_cutin_rtl_num(std::uint64_t value, bool rtl) {
    const std::wstring digits = std::to_wstring(value);
    if (!rtl) {
        return digits;
    }
    return std::wstring(1u, L'\u200e') + digits + std::wstring(1u, L'\u200e');
}

inline std::wstring_view classic_cutin_pick(
    ClassicLanguage language,
    std::wstring_view en,
    std::wstring_view ar,
    std::wstring_view ja) noexcept {
    switch (language) {
    case ClassicLanguage::arabic:
        return ar;
    case ClassicLanguage::japanese:
        return ja;
    case ClassicLanguage::english:
    default:
        return en;
    }
}

inline std::optional<ClassicDuelCutInBeatKind> parse_classic_duel_cutin_beat(std::string_view token) {
    std::string lower;
    lower.reserve(token.size());
    for (unsigned char ch : token) {
        lower.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (lower == "shot_windup" || lower == "windup" || lower == "shot") {
        return ClassicDuelCutInBeatKind::shot_windup;
    }
    if (lower == "ball_flight" || lower == "ball_flight_streak" || lower == "flight") {
        return ClassicDuelCutInBeatKind::ball_flight_streak;
    }
    if (lower == "defender_clash" || lower == "clash" || lower == "defender") {
        return ClassicDuelCutInBeatKind::defender_clash;
    }
    if (lower == "keeper_duel" || lower == "script10" || lower == "keeper") {
        return ClassicDuelCutInBeatKind::keeper_duel;
    }
    if (lower == "stunned_keeper" || lower == "script12" || lower == "stunned") {
        return ClassicDuelCutInBeatKind::stunned_keeper;
    }
    if (lower == "shot_approach" || lower == "script50" || lower == "approach") {
        return ClassicDuelCutInBeatKind::shot_approach;
    }
    if (lower == "keeper_outlet" || lower == "script58" || lower == "outlet") {
        return ClassicDuelCutInBeatKind::keeper_outlet;
    }
    if (lower == "goal" || lower == "goal_celebration" || lower == "script48") {
        return ClassicDuelCutInBeatKind::goal_celebration;
    }
    return std::nullopt;
}

inline std::optional<ClassicDuelCutInBeatKind> parse_classic_duel_cutin_beat_wide(std::wstring_view token) {
    std::string ascii;
    ascii.reserve(token.size());
    for (wchar_t ch : token) {
        if (ch < 0 || ch > 127) {
            return std::nullopt;
        }
        ascii.push_back(static_cast<char>(ch));
    }
    return parse_classic_duel_cutin_beat(ascii);
}

inline bool parse_classic_duel_cutin_beat_option(
    std::string_view token,
    ClassicDuelCutInBeatKind& out_kind,
    bool& out_force_special) {
    std::string lower;
    lower.reserve(token.size());
    for (unsigned char ch : token) {
        lower.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (lower == "special_shot" || lower == "special" || lower == "special_windup") {
        out_kind = ClassicDuelCutInBeatKind::shot_windup;
        out_force_special = true;
        return true;
    }
    const auto parsed = parse_classic_duel_cutin_beat(token);
    if (!parsed) {
        return false;
    }
    out_kind = *parsed;
    out_force_special = false;
    return true;
}

inline ClassicDuelCutInBeatKind classify_classic_duel_cutin_beat(
    std::uint8_t script_id,
    const PhaseSessionState& session) noexcept {
    switch (script_id) {
    case 48u:
        return ClassicDuelCutInBeatKind::goal_celebration;
    case 58u:
        return ClassicDuelCutInBeatKind::keeper_outlet;
    case 50u:
        return ClassicDuelCutInBeatKind::shot_approach;
    case 12u:
        return ClassicDuelCutInBeatKind::stunned_keeper;
    case 10u:
    case 13u:
        return ClassicDuelCutInBeatKind::keeper_duel;
    case 1u:
    case 8u:
    case 46u:
    case 47u:
    case 49u:
    case 63u:
    case 66u:
    case 70u:
        return ClassicDuelCutInBeatKind::shot_windup;
    case 24u:
    case 28u:
    case 29u:
    case 38u:
    case 40u:
    case 42u:
    case 44u:
    case 45u:
    case 62u:
        return ClassicDuelCutInBeatKind::ball_flight_streak;
    case 0u:
    case 2u:
    case 5u:
    case 6u:
    case 7u:
    case 11u:
    case 14u:
    case 15u:
    case 16u:
    case 17u:
    case 18u:
    case 19u:
    case 20u:
    case 30u:
    case 31u:
    case 32u:
    case 33u:
    case 43u:
    case 55u:
    case 61u:
    case 64u:
    case 65u:
        return ClassicDuelCutInBeatKind::defender_clash;
    default:
        break;
    }
    if (session.phase == FieldSessionPhase::goal_celebration_pending) {
        return ClassicDuelCutInBeatKind::goal_celebration;
    }
    if (session.phase == FieldSessionPhase::shot_flight_pending || session.shot_flight.has_value()) {
        return ClassicDuelCutInBeatKind::ball_flight_streak;
    }
    if ((session.phase == FieldSessionPhase::field_attack_presentation ||
         session.phase == FieldSessionPhase::shot_approach_ready ||
         session.phase == FieldSessionPhase::selected_attack_presentation) &&
        session.action && session.action->action == 0u) {
        return ClassicDuelCutInBeatKind::shot_windup;
    }
    return ClassicDuelCutInBeatKind::defender_clash;
}

inline constexpr ClassicAudioEventRouter::DuelBeatCueKind classic_duel_cutin_audio_kind(
    ClassicDuelCutInBeatKind kind) noexcept {
    using Cue = ClassicAudioEventRouter::DuelBeatCueKind;
    switch (kind) {
    case ClassicDuelCutInBeatKind::shot_windup:
        return Cue::shot_windup;
    case ClassicDuelCutInBeatKind::ball_flight_streak:
        return Cue::ball_flight_streak;
    case ClassicDuelCutInBeatKind::defender_clash:
        return Cue::defender_clash;
    case ClassicDuelCutInBeatKind::keeper_duel:
        return Cue::keeper_duel;
    case ClassicDuelCutInBeatKind::stunned_keeper:
        return Cue::stunned_keeper;
    case ClassicDuelCutInBeatKind::shot_approach:
        return Cue::shot_approach;
    case ClassicDuelCutInBeatKind::keeper_outlet:
        return Cue::keeper_outlet;
    case ClassicDuelCutInBeatKind::goal_celebration:
        return Cue::goal_celebration;
    case ClassicDuelCutInBeatKind::none:
    default:
        return Cue::none;
    }
}

inline constexpr std::uint16_t classic_duel_cutin_duration_frames(
    ClassicDuelCutInBeatKind kind) noexcept {
    switch (kind) {
    case ClassicDuelCutInBeatKind::shot_windup:
        return 48u;
    case ClassicDuelCutInBeatKind::ball_flight_streak:
        return 36u;
    case ClassicDuelCutInBeatKind::defender_clash:
        return 44u;
    case ClassicDuelCutInBeatKind::keeper_duel:
        return 54u;
    case ClassicDuelCutInBeatKind::stunned_keeper:
        return 56u;
    case ClassicDuelCutInBeatKind::shot_approach:
        return 46u;
    case ClassicDuelCutInBeatKind::keeper_outlet:
        return 42u;
    case ClassicDuelCutInBeatKind::goal_celebration:
        return 64u;
    case ClassicDuelCutInBeatKind::none:
    default:
        return 0u;
    }
}

inline bool classic_duel_cutin_has_interactive_menu(const PhaseSessionState& session) noexcept {
    switch (session.phase) {
    case FieldSessionPhase::action_menu_pending:
    case FieldSessionPhase::human_action_menu:
    case FieldSessionPhase::ordinary_human_pass_target:
    case FieldSessionPhase::ordinary_human_pass_confirmed:
    case FieldSessionPhase::sampled_human_pass_target:
    case FieldSessionPhase::sampled_player3_pass_target:
    case FieldSessionPhase::sampled_score23_pass_target:
    case FieldSessionPhase::sampled_score25_pass_target:
    case FieldSessionPhase::restart_options:
    case FieldSessionPhase::restart_tactics:
    case FieldSessionPhase::restart_target_poll:
    case FieldSessionPhase::restart_target_choice:
    case FieldSessionPhase::restart_taker_poll:
    case FieldSessionPhase::restart_formation_confirm:
    case FieldSessionPhase::restart_editor_options:
    case FieldSessionPhase::restart_editor_player:
    case FieldSessionPhase::restart_editor_move:
    case FieldSessionPhase::restart_action_poll:
    case FieldSessionPhase::restart_foul_style_poll:
    case FieldSessionPhase::restart_goal_foul_choice:
    case FieldSessionPhase::keeper_area_defense_poll:
    case FieldSessionPhase::keeper_area_special_poll:
    case FieldSessionPhase::direct_keeper_menu_pending:
    case FieldSessionPhase::penalty_shootout_pending:
    case FieldSessionPhase::match_result_pending:
        return true;
    case FieldSessionPhase::keeper_presentation_pending:
        return session.current.field.side != 0u;
    default:
        return false;
    }
}

class ClassicDuelCutInPresenter {
public:
    static constexpr std::size_t kMaxQueuedBeats = 8u;
    static constexpr std::uint16_t kPreviewShowcaseFrame = 10u;

    void reset() noexcept {
        active_beat_.reset();
        queue_.clear();
        preview_locked_ = false;
        choreo_bridge_.reset();
        has_prev_ball_ = false;
        prev_ball_x_ = 128u;
        prev_ball_y_ = 120u;
    }

    void set_enabled(bool enabled) noexcept {
        enabled_ = enabled;
        if (!enabled_) {
            reset();
        }
    }

    bool enabled() const noexcept { return enabled_; }

    void set_speed_mode(ClassicDialogueSpeedMode mode) noexcept {
        speed_mode_ = mode;
        (void)choreo_bridge_.set_speed_mode(to_classic_choreo_speed_mode(mode));
    }

    ClassicDialogueSpeedMode speed_mode() const noexcept {
        return speed_mode_;
    }

    void cycle_speed_mode() noexcept {
        switch (speed_mode_) {
        case ClassicDialogueSpeedMode::normal_1x:
            speed_mode_ = ClassicDialogueSpeedMode::fast_2x;
            break;
        case ClassicDialogueSpeedMode::fast_2x:
            speed_mode_ = ClassicDialogueSpeedMode::instant;
            break;
        case ClassicDialogueSpeedMode::instant:
        default:
            speed_mode_ = ClassicDialogueSpeedMode::normal_1x;
            break;
        }
        (void)choreo_bridge_.set_speed_mode(to_classic_choreo_speed_mode(speed_mode_));
        if (speed_mode_ == ClassicDialogueSpeedMode::instant && active_beat_ && !preview_locked_) {
            (void)skip_beat(nullptr);
        }
    }

    bool active() const noexcept {
        return active_beat_.has_value();
    }

    bool preview_active() const noexcept {
        return preview_locked_ && active_beat_.has_value();
    }

    std::size_t queued_count() const noexcept {
        return queue_.size();
    }

    ClassicDuelCutInBeatKind active_beat_kind() const noexcept {
        return active_beat_ ? active_beat_->kind : ClassicDuelCutInBeatKind::none;
    }

    std::uint8_t active_script_id() const noexcept {
        return active_beat_ ? active_beat_->script_id : std::uint8_t{0u};
    }

    void clear_preview() noexcept {
        if (preview_locked_) {
            reset();
        }
    }

    void set_preview_beat(ClassicDuelCutInBeatKind kind,
                          const MatchRuntimeState& state,
                          bool force_special_move = false) {
        if (kind == ClassicDuelCutInBeatKind::none) {
            clear_preview();
            return;
        }
        std::uint8_t script_id = default_script_for_beat(kind);
        if (force_special_move && kind == ClassicDuelCutInBeatKind::shot_windup) {
            script_id = 49u;
        }
        BeatRecord rec = capture_beat(kind, script_id, false, state, state);
        if (force_special_move) {
            rec.is_special_move = true;
        }
        rec.elapsed_frames = std::min<std::uint16_t>(
            kPreviewShowcaseFrame,
            rec.total_frames > 0u ? static_cast<std::uint16_t>(rec.total_frames - 1u) : std::uint16_t{0u});
        rec.sfx_played = true;
        queue_.clear();
        active_beat_ = rec;
        preview_locked_ = true;

        auto snap = build_classic_choreo_host_snapshot(state);
        if (force_special_move) {
            snap.has_special_move = true;
            if (snap.shot_archetype == ClassicChoreoShotArchetype::ordinary) {
                snap.shot_archetype = ClassicChoreoShotArchetype::drive;
            }
        }
        if (kind == ClassicDuelCutInBeatKind::goal_celebration) {
            snap.phase = FieldSessionPhase::goal_celebration_pending;
            snap.is_goal_scored = true;
            snap.keeper_reaction = ClassicChoreoKeeperReaction::blow_away_net;
        } else if (kind == ClassicDuelCutInBeatKind::keeper_duel) {
            snap.phase = FieldSessionPhase::direct_keeper_result_pending;
            snap.is_keeper_interaction = true;
        } else if (kind == ClassicDuelCutInBeatKind::stunned_keeper) {
            snap.phase = FieldSessionPhase::stunned_keeper_decided;
            snap.is_keeper_interaction = true;
            snap.keeper_reaction = ClassicChoreoKeeperReaction::stunned_recovery;
        } else if (kind == ClassicDuelCutInBeatKind::keeper_outlet) {
            snap.phase = FieldSessionPhase::keeper_outlet_pending;
            snap.is_keeper_interaction = true;
            snap.keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
        } else if (kind == ClassicDuelCutInBeatKind::shot_approach ||
                   kind == ClassicDuelCutInBeatKind::ball_flight_streak) {
            snap.phase = FieldSessionPhase::shot_flight_pending;
        }
        (void)choreo_bridge_.sync_snapshot(snap);
        (void)choreo_bridge_.step_frame(rec.elapsed_frames);
    }

    void sync_choreo_from_state(
        const MatchRuntimeState& state,
        ClassicLanguage lang = ClassicLanguage::english,
        float ball_vx = 0.0f,
        float ball_vy = 0.0f) noexcept {
        if (preview_locked_) {
            return;
        }
        const auto snap = build_classic_choreo_host_snapshot(state, lang, ball_vx, ball_vy);
        (void)choreo_bridge_.sync_snapshot(snap);
        prev_ball_x_ = state.session.current.field.ball_x;
        prev_ball_y_ = state.session.current.field.ball_y;
        has_prev_ball_ = true;
    }

    ClassicChoreoStatus seek_choreo_replay_frame(std::uint32_t target_tick) noexcept {
        return choreo_bridge_.seek_replay_frame(target_tick);
    }

    const ClassicChoreoHostBridge& choreo_bridge() const noexcept { return choreo_bridge_; }
    ClassicChoreoHostBridge& mutable_choreo_bridge() noexcept { return choreo_bridge_; }
    ClassicChoreoHostResolvedClips resolved_choreo() const noexcept {
        return choreo_bridge_.resolve_presentation();
    }
    ClassicChoreoCutInFraming resolved_choreo_framing() const noexcept {
        return choreo_bridge_.resolve_cutin_framing();
    }

    // Zero-simulation-mutation observer: reads MatchStepResult::events and immutable states only.
    void observe_step(const std::vector<MatchEvent>& events,
                      const MatchRuntimeState& previous,
                      const MatchRuntimeState& current,
                      ClassicAudioMixer* mixer = nullptr,
                      ClassicHostAudioEngine* host_audio = nullptr,
                      ClassicHostFoundationRuntime* foundation = nullptr,
                      bool render_check_active = false) {
        if (!enabled_ || preview_locked_) {
            return;
        }
        const float vx = static_cast<float>(static_cast<int>(current.session.current.field.ball_x) -
                                            static_cast<int>(previous.session.current.field.ball_x));
        const float vy = static_cast<float>(static_cast<int>(current.session.current.field.ball_y) -
                                            static_cast<int>(previous.session.current.field.ball_y));
        sync_choreo_from_state(current, ClassicLanguage::english, vx, vy);

        bool saw_goal_beat = false;
        bool saw_flight_beat = false;
        bool saw_keeper_duel = false;
        bool saw_stunned_keeper = false;
        bool saw_keeper_outlet = false;

        for (const auto& ev : events) {
            if (ev.presentation.kind != ControlPresentationKind::script) {
                continue;
            }
            const auto kind = classify_classic_duel_cutin_beat(ev.presentation.id, current.session);
            if (kind == ClassicDuelCutInBeatKind::none) {
                continue;
            }
            if (kind == ClassicDuelCutInBeatKind::goal_celebration) saw_goal_beat = true;
            if (kind == ClassicDuelCutInBeatKind::ball_flight_streak) saw_flight_beat = true;
            if (kind == ClassicDuelCutInBeatKind::keeper_duel) saw_keeper_duel = true;
            if (kind == ClassicDuelCutInBeatKind::stunned_keeper) saw_stunned_keeper = true;
            if (kind == ClassicDuelCutInBeatKind::keeper_outlet) saw_keeper_outlet = true;

            enqueue_beat(capture_beat(kind, ev.presentation.id, false, previous, current));
        }

        const auto prev_phase = previous.session.phase;
        const auto curr_phase = current.session.phase;
        if (prev_phase != curr_phase) {
            if (!saw_flight_beat && curr_phase == FieldSessionPhase::shot_flight_pending) {
                enqueue_beat(capture_beat(
                    ClassicDuelCutInBeatKind::ball_flight_streak, 0u, true, previous, current));
            }
            if (!saw_keeper_duel && curr_phase == FieldSessionPhase::direct_keeper_result_pending) {
                enqueue_beat(capture_beat(
                    ClassicDuelCutInBeatKind::keeper_duel, 10u, true, previous, current));
            }
            if (!saw_stunned_keeper && curr_phase == FieldSessionPhase::stunned_keeper_decided) {
                enqueue_beat(capture_beat(
                    ClassicDuelCutInBeatKind::stunned_keeper, 12u, true, previous, current));
            }
            if (!saw_keeper_outlet && curr_phase == FieldSessionPhase::keeper_outlet_pending) {
                enqueue_beat(capture_beat(
                    ClassicDuelCutInBeatKind::keeper_outlet, 58u, true, previous, current));
            }
            if (!saw_goal_beat && curr_phase == FieldSessionPhase::goal_celebration_pending) {
                enqueue_beat(capture_beat(
                    ClassicDuelCutInBeatKind::goal_celebration, 48u, true, previous, current));
            }
        }

        if (start_next_if_idle(mixer, host_audio, foundation, render_check_active) && host_audio) {
            host_audio->mark_cutin_sfx_sequence(current.last_sequence);
        }
    }

    bool tick(ClassicAudioMixer* mixer = nullptr,
              ClassicHostAudioEngine* host_audio = nullptr,
              ClassicHostFoundationRuntime* foundation = nullptr,
              bool render_check_active = false) {
        if (!preview_locked_ && enabled_) {
            (void)choreo_bridge_.step_frame(1u);
        }
        if (!active_beat_) {
            return start_next_if_idle(mixer, host_audio, foundation, render_check_active);
        }
        if (preview_locked_) {
            return false;
        }
        auto& beat = *active_beat_;
        if (!beat.sfx_played) {
            emit_beat_sfx(beat, mixer, host_audio);
            beat.sfx_played = true;
        }
        if (!beat.pulse_started) {
            (void)emit_beat_audio_pulse(beat, false, foundation, render_check_active);
            beat.pulse_started = true;
        }
        const std::uint16_t step = (speed_mode_ == ClassicDialogueSpeedMode::instant)
            ? beat.total_frames
            : (speed_mode_ == ClassicDialogueSpeedMode::fast_2x ? std::uint16_t{2u} : std::uint16_t{1u});
        if (beat.elapsed_frames + step < beat.total_frames) {
            beat.elapsed_frames = static_cast<std::uint16_t>(beat.elapsed_frames + step);
            const std::uint16_t impact_frame = beat_impact_frame(beat.kind);
            if (!beat.impact_pulsed && impact_frame > 0u && beat.elapsed_frames >= impact_frame) {
                (void)emit_beat_audio_pulse(beat, true, foundation, render_check_active);
                beat.impact_pulsed = true;
            }
            return true;
        }
        if (!beat.impact_pulsed && beat_impact_frame(beat.kind) > 0u) {
            (void)emit_beat_audio_pulse(beat, true, foundation, render_check_active);
            beat.impact_pulsed = true;
        }
        active_beat_.reset();
        (void)start_next_if_idle(mixer, host_audio, foundation, render_check_active);
        return true;
    }

    bool skip_beat(ClassicAudioMixer* mixer = nullptr,
                   ClassicHostAudioEngine* host_audio = nullptr,
                   ClassicHostFoundationRuntime* foundation = nullptr,
                   bool render_check_active = false) {
        if (!active_beat_ && queue_.empty()) {
            return false;
        }
        if (preview_locked_) {
            clear_preview();
            return true;
        }
        active_beat_.reset();
        (void)start_next_if_idle(mixer, host_audio, foundation, render_check_active);
        return true;
    }

    bool skip_all() noexcept {
        if (!active_beat_ && queue_.empty() && !preview_locked_) {
            return false;
        }
        reset();
        return true;
    }

    ClassicDuelCutInScreenFx current_screen_fx() const noexcept {
        ClassicDuelCutInScreenFx fx{};
        if (!active_beat_) {
            return fx;
        }
        const auto& beat = *active_beat_;
        const std::uint16_t f = beat.elapsed_frames;
        if (beat.kind == ClassicDuelCutInBeatKind::goal_celebration) {
            if (f < 16u) {
                fx.flash_alpha = static_cast<std::uint8_t>((16u - f) * 7u);
            }
            if (!preview_locked_ && f < 22u) {
                fx.shake_offset_x = (f % 4u < 2u) ? 3 : -3;
                fx.shake_offset_y = (f % 2u == 0u) ? 2 : -2;
            }
        } else if (beat.kind == ClassicDuelCutInBeatKind::stunned_keeper) {
            if (f < 12u) {
                fx.flash_alpha = static_cast<std::uint8_t>((12u - f) * 8u);
            }
            if (!preview_locked_ && f < 18u) {
                fx.shake_offset_x = (f % 2u == 0u) ? 4 : -4;
            }
        } else if ((beat.kind == ClassicDuelCutInBeatKind::defender_clash ||
                    beat.kind == ClassicDuelCutInBeatKind::shot_approach) &&
                   !preview_locked_ && f < 10u) {
            fx.shake_offset_x = (f % 2u == 0u) ? 2 : -2;
        }
        const auto c = choreo_bridge_.resolve_presentation();
        if (c.active) {
            if (c.flash_alpha > fx.flash_alpha) {
                fx.flash_alpha = c.flash_alpha;
            }
            if (!preview_locked_ && c.shake_impulse_px > 0u && fx.shake_offset_x == 0) {
                const int mag = std::clamp<int>(static_cast<int>(c.shake_impulse_px), 1, 6);
                fx.shake_offset_x = (f % 2u == 0u) ? mag : -mag;
            }
        }
        return fx;
    }

    ClassicDuelCutInView build_view(
        ClassicLanguage lang,
        const ClassicNameBankOverride* custom_names = nullptr) const {
        ClassicDuelCutInView view{};
        if (!active_beat_) {
            return view;
        }
        const auto& beat = *active_beat_;
        const bool rtl = is_classic_rtl(lang);

        view.active = true;
        view.right_to_left = rtl;
        view.beat_kind = beat.kind;
        view.tactical_kind = beat.tactical_kind;
        view.script_id = beat.script_id;
        view.phase_derived = beat.phase_derived;
        view.is_special_move = beat.is_special_move;
        view.is_goal_flash = (beat.kind == ClassicDuelCutInBeatKind::goal_celebration);
        view.is_keeper_beat = (beat.kind == ClassicDuelCutInBeatKind::keeper_duel ||
                               beat.kind == ClassicDuelCutInBeatKind::stunned_keeper ||
                               beat.kind == ClassicDuelCutInBeatKind::keeper_outlet);
        view.is_ball_flight_beat = (beat.kind == ClassicDuelCutInBeatKind::ball_flight_streak ||
                                    beat.kind == ClassicDuelCutInBeatKind::shot_approach);
        view.is_keeper_dive_freeze =
            ((beat.kind == ClassicDuelCutInBeatKind::keeper_duel ||
              beat.kind == ClassicDuelCutInBeatKind::stunned_keeper) &&
             beat.elapsed_frames < 22u);
        view.has_net_ripple =
            (beat.kind == ClassicDuelCutInBeatKind::goal_celebration ||
             (beat.kind == ClassicDuelCutInBeatKind::shot_approach && beat.elapsed_frames >= 18u));
        view.hitstop_active =
            ((beat.kind == ClassicDuelCutInBeatKind::defender_clash ||
              beat.kind == ClassicDuelCutInBeatKind::keeper_duel ||
              beat.kind == ClassicDuelCutInBeatKind::stunned_keeper ||
              beat.kind == ClassicDuelCutInBeatKind::goal_celebration) &&
             beat.elapsed_frames < 6u);
        view.has_flame_trail = beat.is_special_move &&
            (view.is_ball_flight_beat || beat.kind == ClassicDuelCutInBeatKind::shot_windup);
        view.is_aerial_duel = (beat.tactical_kind == ClassicDuelCutInTacticalKind::aerial_high ||
                               beat.tactical_kind == ClassicDuelCutInTacticalKind::aerial_low);
        view.is_set_piece_beat = (beat.tactical_kind == ClassicDuelCutInTacticalKind::corner_kick ||
                                  beat.tactical_kind == ClassicDuelCutInTacticalKind::free_kick ||
                                  beat.tactical_kind == ClassicDuelCutInTacticalKind::penalty_kick);
        view.attacker_on_display_left = !rtl;
        view.elapsed_frames = beat.elapsed_frames;
        view.total_frames = beat.total_frames;
        view.progress_pct = beat.total_frames > 0u
            ? static_cast<std::uint8_t>(std::min<unsigned>(100u, (unsigned(beat.elapsed_frames) * 100u) / beat.total_frames))
            : std::uint8_t{100u};
        view.streak_phase = static_cast<std::uint8_t>((beat.elapsed_frames / 2u) % 8u);
        view.net_ripple_phase = static_cast<std::uint8_t>((beat.elapsed_frames / 3u) % 8u);
        view.queued_remaining = queue_.size();
        view.speed_mode = speed_mode_;
        view.choreo_clips = choreo_bridge_.resolve_presentation();
        view.choreo_framing = choreo_bridge_.resolve_cutin_framing();
        view.screen_fx = current_screen_fx();

        const std::uint8_t away_team_id = static_cast<std::uint8_t>(
            (static_cast<unsigned>(beat.stage0) + 3u) % classic_team_kit_count);

        auto build_actor = [&](bool is_attacker) -> ClassicDuelCutInActorView {
            ClassicDuelCutInActorView actor{};
            actor.visible = true;
            actor.is_attacker = is_attacker;
            actor.is_home = is_attacker ? beat.attacker_is_home : !beat.attacker_is_home;
            actor.slot_id = is_attacker ? beat.attacker_slot : beat.defender_slot;
            actor.player_type = is_attacker ? beat.attacker_type : beat.defender_type;
            actor.level = is_attacker ? beat.attacker_level : beat.defender_level;
            actor.stamina = is_attacker ? beat.attacker_stamina : beat.defender_stamina;
            actor.power = is_attacker ? beat.attacker_power : beat.defender_power;
            actor.stamina_pct = static_cast<std::uint8_t>(
                std::clamp<unsigned>((static_cast<unsigned>(actor.stamina) * 100u) / 999u, 8u, 100u));
            actor.name = (actor.player_type != 0u)
                ? classic_player_type_name(actor.player_type, lang, custom_names)
                : classic_player_slot_text(actor.slot_id, lang);
            actor.role_badge = localized_actor_role_badge(beat, is_attacker, actor.slot_id, lang);
            actor.lv_label = std::wstring(classic_cutin_pick(lang, L"Lv", L"\u0645.", L"Lv")) +
                classic_cutin_rtl_num(actor.level, rtl);
            actor.guts_label = std::wstring(classic_cutin_pick(
                lang, L"Guts ", L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629 ", L"\u30AC\u30C3\u30C4 ")) +
                classic_cutin_rtl_num(actor.stamina, rtl);

            std::uint8_t aid = actor.player_type;
            if (aid == 0u) {
                if (actor.slot_id == 0u || actor.slot_id == 11u) {
                    aid = 1u;
                } else {
                    aid = static_cast<std::uint8_t>(actor.slot_id < 11u ? actor.slot_id : (actor.slot_id - 10u));
                }
            }
            actor.portrait.visible = true;
            actor.portrait.active = is_attacker || (beat.kind == ClassicDuelCutInBeatKind::keeper_outlet);
            actor.portrait.actor_id = aid;
            actor.portrait.portrait_id = "actor_" + std::to_string(static_cast<unsigned>(aid));
            if (view.choreo_clips.active) {
                actor.portrait.expression = std::string(
                    is_attacker ? view.choreo_clips.primary_expr_key() : view.choreo_clips.secondary_expr_key());
            } else if (beat.kind == ClassicDuelCutInBeatKind::goal_celebration) {
                actor.portrait.expression = is_attacker ? "smiling" : "shocked";
            } else if (beat.kind == ClassicDuelCutInBeatKind::stunned_keeper && !is_attacker) {
                actor.portrait.expression = "shocked";
            } else if (beat.kind == ClassicDuelCutInBeatKind::keeper_outlet && !is_attacker) {
                actor.portrait.expression = "determined";
            } else {
                actor.portrait.expression = is_attacker ? "determined" : "neutral";
            }
            actor.portrait.team_id = actor.is_home ? std::uint8_t{0u} : away_team_id;
            actor.portrait.away_kit = !actor.is_home;
            return actor;
        };

        auto attacker = build_actor(true);
        auto defender = build_actor(false);

        if (rtl) {
            defender.mirror_horizontal = false;
            defender.portrait.mirror_horizontal = false;
            attacker.mirror_horizontal = true;
            attacker.portrait.mirror_horizontal = true;
            view.display_left = std::move(defender);
            view.display_right = std::move(attacker);
        } else {
            attacker.mirror_horizontal = false;
            attacker.portrait.mirror_horizontal = false;
            defender.mirror_horizontal = true;
            defender.portrait.mirror_horizontal = true;
            view.display_left = std::move(attacker);
            view.display_right = std::move(defender);
        }

        const unsigned left_pw = std::max<unsigned>(1u, view.display_left.power);
        const unsigned right_pw = std::max<unsigned>(1u, view.display_right.power);
        const int pct = static_cast<int>((left_pw * 100u) / (left_pw + right_pw));
        view.left_power_pct = static_cast<std::uint8_t>(std::clamp(pct, 12, 88));

        const unsigned left_g = std::max<unsigned>(1u, view.display_left.stamina);
        const unsigned right_g = std::max<unsigned>(1u, view.display_right.stamina);
        const int g_pct = static_cast<int>((left_g * 100u) / (left_g + right_g));
        view.left_guts_pct = static_cast<std::uint8_t>(std::clamp(g_pct, 12, 88));

        view.beat_badge = localized_beat_badge(beat.kind, lang);
        view.script_tag = beat.phase_derived
            ? std::wstring(classic_cutin_pick(lang, L"LIVE BEAT", L"\u0644\u0642\u0637\u0629 \u062D\u064A\u0629", L"\u30E9\u30A4\u30D6\u6F14\u51FA"))
            : std::wstring(classic_cutin_pick(lang, L"SCRIPT #", L"\u0645\u0634\u0647\u062F #", L"\u6F14\u51FA #")) +
              classic_cutin_rtl_num(beat.script_id, rtl);
        view.tactical_badge = localized_tactical_badge(beat.tactical_kind, lang);

        if (beat.is_special_move) {
            view.special_move_badge = classic_special_move_label(beat.special_ordinal, lang);
        }

        if (view.is_goal_flash || view.has_net_ripple) {
            view.impact_callout = std::wstring(classic_cutin_pick(
                lang, L"NET RIPPLE!", L"\u0627\u0647\u062A\u0632\u0627\u0632 \u0627\u0644\u0634\u0628\u0627\u0643!", L"\u30CD\u30C3\u30C8\u63FA\u308B\uFF01"));
        } else if (view.is_keeper_dive_freeze) {
            view.impact_callout = std::wstring(classic_cutin_pick(
                lang, L"DIVE FREEZE!", L"\u062A\u062C\u0645\u064A\u062F \u0627\u0644\u062A\u0635\u062F\u064A!", L"\u30BB\u30FC\u30D6\u5207\u308A\u66FF\u3048!"));
        } else if (view.hitstop_active) {
            view.impact_callout = std::wstring(classic_cutin_pick(
                lang, L"CLASH IMPACT!", L"\u0635\u062F\u0627\u0645 \u0642\u0648\u064A!", L"\u885D\u6483\u30D2\u30C3\u30C8\uFF01"));
        }

        switch (speed_mode_) {
        case ClassicDialogueSpeedMode::fast_2x:
            view.speed_badge = L"2x";
            break;
        case ClassicDialogueSpeedMode::instant:
            view.speed_badge = std::wstring(classic_cutin_pick(
                lang, L"MAX", L"\u0633\u0631\u064A\u0639", L"\u6700\u901F"));
            break;
        case ClassicDialogueSpeedMode::normal_1x:
        default:
            view.speed_badge = L"1x";
            break;
        }

        const std::wstring& atk_name = rtl ? view.display_right.name : view.display_left.name;
        const std::wstring& def_name = rtl ? view.display_left.name : view.display_right.name;
        view.headline = localized_headline(beat, atk_name, def_name, view.special_move_badge, lang);

        const std::wstring lp = classic_cutin_rtl_num(view.display_left.power, rtl);
        const std::wstring rp = classic_cutin_rtl_num(view.display_right.power, rtl);
        const std::wstring lg = classic_cutin_rtl_num(view.display_left.stamina, rtl);
        const std::wstring rg = classic_cutin_rtl_num(view.display_right.stamina, rtl);
        view.power_line = std::wstring(classic_cutin_pick(
            lang, L"Clash Power  ", L"\u0642\u0648\u0629 \u0627\u0644\u0645\u0648\u0627\u062C\u0647\u0629  ", L"\u5BFE\u6C7A\u30D1\u30EF\u30FC  ")) +
            lp + L" / " + rp;
        view.guts_clash_line = std::wstring(classic_cutin_pick(
            lang, L"Guts Clash  ", L"\u0635\u0631\u0627\u0639 \u0627\u0644\u0644\u064A\u0627\u0642\u0629  ", L"\u30AC\u30C3\u30C4\u5BFE\u6C7A  ")) +
            lg + L" / " + rg;

        view.controls_hint = std::wstring(classic_cutin_pick(
            lang,
            L"Z/Enter: Skip Beat  \u00B7  Tab: Speed  \u00B7  X: Clear",
            L"Z/Enter: \u062A\u062E\u0637\u064A  \u00B7  Tab: \u0627\u0644\u0633\u0631\u0639\u0629  \u00B7  X: \u0625\u063A\u0644\u0627\u0642",
            L"Z/Enter: \u30B9\u30AD\u30C3\u30D7  \u00B7  Tab: \u901F\u5EA6  \u00B7  X: \u9589\u3058\u308B"));

        return view;
    }

private:
    struct BeatRecord {
        ClassicDuelCutInBeatKind kind = ClassicDuelCutInBeatKind::none;
        ClassicDuelCutInTacticalKind tactical_kind = ClassicDuelCutInTacticalKind::none;
        std::uint8_t script_id = 0u;
        bool phase_derived = false;
        bool is_special_move = false;
        bool attacker_is_home = true;
        std::uint8_t attacker_slot = 10u;
        std::uint8_t attacker_type = 10u;
        std::uint8_t attacker_level = 1u;
        std::uint16_t attacker_stamina = 500u;
        std::uint16_t attacker_power = 200u;
        std::uint8_t defender_slot = 11u;
        std::uint8_t defender_type = 1u;
        std::uint8_t defender_level = 1u;
        std::uint16_t defender_stamina = 500u;
        std::uint16_t defender_power = 180u;
        std::uint8_t stage0 = 0u;
        std::uint8_t action_code = 0u;
        std::uint8_t special_ordinal = 1u;
        std::uint16_t total_frames = 48u;
        std::uint16_t elapsed_frames = 0u;
        float pulse_x = 128.0f;
        float pulse_y = 120.0f;
        bool sfx_played = false;
        bool pulse_started = false;
        bool impact_pulsed = false;
    };

    static std::uint8_t default_script_for_beat(ClassicDuelCutInBeatKind kind) noexcept {
        switch (kind) {
        case ClassicDuelCutInBeatKind::shot_windup: return 1u;
        case ClassicDuelCutInBeatKind::ball_flight_streak: return 44u;
        case ClassicDuelCutInBeatKind::defender_clash: return 2u;
        case ClassicDuelCutInBeatKind::keeper_duel: return 10u;
        case ClassicDuelCutInBeatKind::stunned_keeper: return 12u;
        case ClassicDuelCutInBeatKind::shot_approach: return 50u;
        case ClassicDuelCutInBeatKind::keeper_outlet: return 58u;
        case ClassicDuelCutInBeatKind::goal_celebration: return 48u;
        case ClassicDuelCutInBeatKind::none:
        default:
            return 0u;
        }
    }

    static BeatRecord capture_beat(ClassicDuelCutInBeatKind kind,
                                   std::uint8_t script_id,
                                   bool phase_derived,
                                   const MatchRuntimeState& previous,
                                   const MatchRuntimeState& current) noexcept {
        BeatRecord rec{};
        rec.kind = kind;
        rec.script_id = script_id;
        rec.phase_derived = phase_derived;
        rec.total_frames = classic_duel_cutin_duration_frames(kind);

        const auto& session = current.session;
        const auto& field = session.current.field;
        const auto& prev_field = previous.session.current.field;

        rec.stage0 = (session.experience && session.experience->opponent_stage < 34u)
            ? session.experience->opponent_stage
            : std::uint8_t{0u};

        const bool is_keeper_beat = (kind == ClassicDuelCutInBeatKind::keeper_duel ||
                                     kind == ClassicDuelCutInBeatKind::stunned_keeper ||
                                     kind == ClassicDuelCutInBeatKind::shot_approach ||
                                     kind == ClassicDuelCutInBeatKind::keeper_outlet ||
                                     kind == ClassicDuelCutInBeatKind::goal_celebration);

        std::uint8_t attacker_slot = (field.ball_owner < 22u)
            ? field.ball_owner
            : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});

        if (kind == ClassicDuelCutInBeatKind::keeper_outlet && (attacker_slot == 0u || attacker_slot == 11u)) {
            // Keeper holds the ball for outlet; show the shooter/opponent on the opposite side if known.
            const bool keeper_is_home = (attacker_slot == 0u);
            std::uint8_t opp_slot = keeper_is_home ? std::uint8_t{20u} : std::uint8_t{10u};
            if (prev_field.ball_owner < 22u && (prev_field.ball_owner < 11u) != keeper_is_home) {
                opp_slot = prev_field.ball_owner;
            }
            rec.attacker_is_home = (opp_slot < 11u);
            rec.attacker_slot = opp_slot;
            rec.defender_slot = attacker_slot;
        } else {
            rec.attacker_is_home = (attacker_slot < 11u);
            rec.attacker_slot = attacker_slot;
            std::uint8_t def_slot = rec.attacker_is_home ? std::uint8_t{11u} : std::uint8_t{0u};
            if (!is_keeper_beat) {
                if (session.recovery && session.recovery->opposing_player < 22u &&
                    session.recovery->opposing_player != attacker_slot) {
                    def_slot = session.recovery->opposing_player;
                } else if (session.shot_progress && session.shot_progress->defender_id < 22u &&
                           session.shot_progress->defender_id != attacker_slot) {
                    def_slot = session.shot_progress->defender_id;
                } else if (session.scheduling && session.scheduling->selected_ids[0] >= 1u &&
                           session.scheduling->selected_ids[0] < 22u &&
                           session.scheduling->selected_ids[0] != attacker_slot) {
                    def_slot = session.scheduling->selected_ids[0];
                }
            }
            rec.defender_slot = def_slot;
        }

        const auto& atk_p = field.roster[rec.attacker_slot < 22u ? rec.attacker_slot : 0u];
        const auto& def_p = field.roster[rec.defender_slot < 22u ? rec.defender_slot : 0u];
        rec.attacker_type = atk_p.type;
        rec.attacker_level = atk_p.level;
        rec.attacker_stamina = atk_p.stamina;
        rec.defender_type = def_p.type;
        rec.defender_level = def_p.level;
        rec.defender_stamina = def_p.stamina;

        const std::uint16_t raw_atk_power = (session.action && session.action->power > 0u)
            ? session.action->power : std::uint16_t{0u};
        const std::uint16_t raw_def_power = (session.area_contact && session.area_contact->defender_power > 0u)
            ? session.area_contact->defender_power : std::uint16_t{0u};
        rec.attacker_power = raw_atk_power > 0u
            ? raw_atk_power
            : static_cast<std::uint16_t>(std::max<unsigned>(100u, unsigned(atk_p.stamina) / 2u + unsigned(atk_p.level) * 12u));
        rec.defender_power = raw_def_power > 0u
            ? raw_def_power
            : static_cast<std::uint16_t>(std::max<unsigned>(100u, unsigned(def_p.stamina) / 2u + unsigned(def_p.level) * 12u));

        rec.action_code = session.action ? session.action->action : std::uint8_t{0u};
        const bool special_from_ctx = session.special_move_context && session.special_move_context->menu &&
            session.special_move_context->menu->stage != SpecialMoveMenuStage::choosing;
        const bool special_from_action = session.action && (session.action->action == 6u || session.action->move_flags != 0u);
        const bool special_from_subtype = session.recovery && (session.recovery->attack_subtype & 64u) != 0u;
        const bool special_script = (script_id == 46u || script_id == 47u || script_id == 49u ||
                                     script_id == 63u || script_id == 66u || script_id == 70u);
        rec.is_special_move = special_from_ctx || special_from_action || special_from_subtype || special_script;

        unsigned ordinal = 1u;
        if (session.special_move_context && session.special_move_context->menu) {
            ordinal = static_cast<unsigned>(session.special_move_context->menu->chooser.cursor);
            if (ordinal == 0u) {
                ordinal = 1u;
            }
        }
        rec.special_ordinal = static_cast<std::uint8_t>(std::min<unsigned>(ordinal, 255u));
        rec.tactical_kind = detect_tactical_kind(previous.session, session);
        rec.pulse_x = (field.ball_x >= 48u && field.ball_x <= 208u)
            ? static_cast<float>(field.ball_x)
            : 128.0f;
        rec.pulse_y = (field.ball_y >= 80u && field.ball_y <= 176u)
            ? static_cast<float>(field.ball_y)
            : 120.0f;
        return rec;
    }

    static ClassicDuelCutInTacticalKind detect_tactical_kind(
        const PhaseSessionState& previous,
        const PhaseSessionState& current) noexcept {
        if (current.original_penalty.has_value() ||
            current.phase == FieldSessionPhase::penalty_shootout_pending ||
            previous.original_penalty.has_value()) {
            return ClassicDuelCutInTacticalKind::penalty_kick;
        }
        if (current.boundary_restart) {
            switch (current.boundary_restart->caller) {
            case BoundaryRestartCaller::corner:
                return ClassicDuelCutInTacticalKind::corner_kick;
            case BoundaryRestartCaller::field_foul:
                return ClassicDuelCutInTacticalKind::free_kick;
            case BoundaryRestartCaller::goal_foul:
                return ClassicDuelCutInTacticalKind::penalty_kick;
            default:
                break;
            }
        }
        if (current.phase >= FieldSessionPhase::player21_corner_setup &&
            current.phase <= FieldSessionPhase::player21_corner_clocked) {
            return ClassicDuelCutInTacticalKind::corner_kick;
        }
        if ((current.phase >= FieldSessionPhase::restart_foul_attack_pending &&
             current.phase <= FieldSessionPhase::restart_wall_capture_added_time)) {
            return ClassicDuelCutInTacticalKind::free_kick;
        }
        const std::uint8_t ball_v = current.recovery
            ? current.recovery->ball_variant
            : (current.area_pass_contact ? current.area_pass_contact->saved_ball_variant : std::uint8_t{0u});
        if (ball_v == 2u) {
            return ClassicDuelCutInTacticalKind::aerial_high;
        }
        if (ball_v == 1u) {
            return ClassicDuelCutInTacticalKind::aerial_low;
        }
        return ClassicDuelCutInTacticalKind::none;
    }

    static std::wstring localized_tactical_badge(ClassicDuelCutInTacticalKind tactical, ClassicLanguage lang) {
        switch (tactical) {
        case ClassicDuelCutInTacticalKind::aerial_high:
            return std::wstring(classic_cutin_pick(
                lang, L"HIGH BALL", L"\u0643\u0631\u0629 \u0639\u0627\u0644\u064A\u0629", L"\u30CF\u30A4\u30DC\u30FC\u30EB"));
        case ClassicDuelCutInTacticalKind::aerial_low:
            return std::wstring(classic_cutin_pick(
                lang, L"LOW VOLLEY", L"\u0643\u0631\u0629 \u0645\u0646\u062E\u0641\u0636\u0629", L"\u30ED\u30FC\u30DC\u30FC\u30EB"));
        case ClassicDuelCutInTacticalKind::corner_kick:
            return std::wstring(classic_cutin_pick(
                lang, L"CORNER KICK", L"\u0631\u0643\u0644\u0629 \u0631\u0643\u0646\u064A\u0629", L"\u30B3\u30FC\u30CA\u30FC\u30AD\u30C3\u30AF"));
        case ClassicDuelCutInTacticalKind::free_kick:
            return std::wstring(classic_cutin_pick(
                lang, L"FREE KICK", L"\u0631\u0643\u0644\u0629 \u062D\u0631\u0629", L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF"));
        case ClassicDuelCutInTacticalKind::penalty_kick:
            return std::wstring(classic_cutin_pick(
                lang, L"PENALTY KICK", L"\u0631\u0643\u0644\u0629 \u062C\u0632\u0627\u0621", L"\u30DA\u30CA\u30EB\u30C6\u30A3"));
        case ClassicDuelCutInTacticalKind::none:
        default:
            return {};
        }
    }

    static std::wstring localized_actor_role_badge(
        const BeatRecord& beat,
        bool is_attacker,
        std::uint8_t slot_id,
        ClassicLanguage lang) {
        if (!is_attacker && (slot_id == 0u || slot_id == 11u ||
                             beat.kind == ClassicDuelCutInBeatKind::keeper_duel ||
                             beat.kind == ClassicDuelCutInBeatKind::stunned_keeper ||
                             beat.kind == ClassicDuelCutInBeatKind::keeper_outlet)) {
            return std::wstring(classic_cutin_pick(
                lang, L"KEEPER", L"\u0627\u0644\u062D\u0627\u0631\u0633", L"\u30AD\u30FC\u30D1\u30FC"));
        }
        if (is_attacker) {
            if (beat.tactical_kind == ClassicDuelCutInTacticalKind::corner_kick ||
                beat.tactical_kind == ClassicDuelCutInTacticalKind::free_kick ||
                beat.tactical_kind == ClassicDuelCutInTacticalKind::penalty_kick) {
                return std::wstring(classic_cutin_pick(
                    lang, L"TAKER", L"\u0627\u0644\u0645\u0646\u0641\u0630", L"\u30AD\u30C3\u30AB\u30FC"));
            }
            if (beat.tactical_kind == ClassicDuelCutInTacticalKind::aerial_high ||
                beat.tactical_kind == ClassicDuelCutInTacticalKind::aerial_low) {
                return std::wstring(classic_cutin_pick(
                    lang, L"AERIAL", L"\u0647\u0648\u0627\u0626\u064A", L"\u7A7A\u4E2D\u6226"));
            }
            return std::wstring(classic_cutin_pick(
                lang, L"SHOOTER", L"\u0627\u0644\u0645\u0633\u062F\u062F", L"\u30B7\u30E5\u30FC\u30BF\u30FC"));
        }
        return std::wstring(classic_cutin_pick(
            lang, L"MARKER", L"\u0627\u0644\u0645\u062F\u0627\u0641\u0639", L"\u30C7\u30A3\u30D5\u30A7\u30F3\u30B9"));
    }

    void enqueue_beat(const BeatRecord& beat) {
        if (!queue_.empty()) {
            const auto& tail = queue_.back();
            if (tail.kind == beat.kind && tail.script_id == beat.script_id) {
                return;
            }
        } else if (active_beat_ && active_beat_->kind == beat.kind &&
                   active_beat_->script_id == beat.script_id &&
                   active_beat_->elapsed_frames < 4u) {
            return;
        }
        if (queue_.size() >= kMaxQueuedBeats) {
            queue_.pop_front();
        }
        queue_.push_back(beat);
    }

    bool start_next_if_idle(ClassicAudioMixer* mixer,
                              ClassicHostAudioEngine* host_audio = nullptr,
                              ClassicHostFoundationRuntime* foundation = nullptr,
                              bool render_check_active = false) {
        if (active_beat_ || queue_.empty()) {
            return false;
        }
        if (speed_mode_ == ClassicDialogueSpeedMode::instant) {
            // Instant speed clears queued intermediate beats quickly while keeping the latest beat visible if goal.
            while (queue_.size() > 1u &&
                   queue_.front().kind != ClassicDuelCutInBeatKind::goal_celebration) {
                queue_.pop_front();
            }
        }
        active_beat_ = queue_.front();
        queue_.pop_front();
        emit_beat_sfx(*active_beat_, mixer, host_audio);
        active_beat_->sfx_played = true;
        (void)emit_beat_audio_pulse(*active_beat_, false, foundation, render_check_active);
        active_beat_->pulse_started = true;
        return true;
    }

    static constexpr std::uint16_t beat_impact_frame(ClassicDuelCutInBeatKind kind) noexcept {
        switch (kind) {
        case ClassicDuelCutInBeatKind::shot_windup:
            return 16u;
        case ClassicDuelCutInBeatKind::defender_clash:
        case ClassicDuelCutInBeatKind::keeper_duel:
        case ClassicDuelCutInBeatKind::stunned_keeper:
            return 6u;
        case ClassicDuelCutInBeatKind::shot_approach:
            return 18u;
        case ClassicDuelCutInBeatKind::goal_celebration:
            return 12u;
        case ClassicDuelCutInBeatKind::ball_flight_streak:
        case ClassicDuelCutInBeatKind::keeper_outlet:
        case ClassicDuelCutInBeatKind::none:
        default:
            return 0u;
        }
    }

    static bool emit_beat_audio_pulse(
        const BeatRecord& beat,
        bool is_impact,
        ClassicHostFoundationRuntime* foundation,
        bool render_check_active) noexcept {
        if (!foundation || !foundation->is_initialized() ||
            foundation->original_rules_locked() || render_check_active) {
            return false;
        }
        float intensity = 0.0f;
        if (is_impact) {
            switch (beat.kind) {
            case ClassicDuelCutInBeatKind::goal_celebration:
                intensity = 1.0f;
                break;
            case ClassicDuelCutInBeatKind::stunned_keeper:
            case ClassicDuelCutInBeatKind::shot_approach:
                intensity = 0.88f;
                break;
            case ClassicDuelCutInBeatKind::keeper_duel:
            case ClassicDuelCutInBeatKind::defender_clash:
                intensity = 0.84f;
                break;
            case ClassicDuelCutInBeatKind::shot_windup:
                intensity = beat.is_special_move ? 0.82f : 0.62f;
                break;
            case ClassicDuelCutInBeatKind::ball_flight_streak:
            case ClassicDuelCutInBeatKind::keeper_outlet:
            case ClassicDuelCutInBeatKind::none:
            default:
                return false;
            }
        } else {
            switch (beat.kind) {
            case ClassicDuelCutInBeatKind::goal_celebration:
                intensity = 0.95f;
                break;
            case ClassicDuelCutInBeatKind::stunned_keeper:
                intensity = 0.85f;
                break;
            case ClassicDuelCutInBeatKind::keeper_duel:
                intensity = 0.78f;
                break;
            case ClassicDuelCutInBeatKind::defender_clash:
                intensity = 0.68f;
                break;
            case ClassicDuelCutInBeatKind::shot_windup:
                intensity = beat.is_special_move ? 0.72f : 0.48f;
                break;
            case ClassicDuelCutInBeatKind::shot_approach:
                intensity = 0.62f;
                break;
            case ClassicDuelCutInBeatKind::ball_flight_streak:
                intensity = beat.is_special_move ? 0.56f : 0.36f;
                break;
            case ClassicDuelCutInBeatKind::keeper_outlet:
                intensity = 0.38f;
                break;
            case ClassicDuelCutInBeatKind::none:
            default:
                return false;
            }
        }
        const SimTeamSide side = beat.attacker_is_home ? SimTeamSide::home : SimTeamSide::away;
        return foundation->trigger_audio_cutin_pulse(intensity, side, beat.pulse_x, beat.pulse_y);
    }

    static void emit_beat_sfx(const BeatRecord& beat,
                              ClassicAudioMixer* mixer,
                              ClassicHostAudioEngine* host_audio = nullptr) {
        if (!mixer) {
            return;
        }
        const float pan = beat.attacker_is_home ? -0.15f : 0.15f;
        ClassicAudioEventRouter::play_duel_cutin_cue(
            classic_duel_cutin_audio_kind(beat.kind),
            *mixer,
            beat.is_special_move,
            pan,
            host_audio);
    }

    static std::wstring localized_beat_badge(ClassicDuelCutInBeatKind kind, ClassicLanguage lang) {
        switch (kind) {
        case ClassicDuelCutInBeatKind::shot_windup:
            return std::wstring(classic_cutin_pick(
                lang, L"SHOT WIND-UP", L"\u062A\u062C\u0647\u064A\u0632 \u0627\u0644\u062A\u0633\u062F\u064A\u062F\u0629", L"\u30B7\u30E5\u30FC\u30C8\u767A\u52D5\uFF01"));
        case ClassicDuelCutInBeatKind::ball_flight_streak:
            return std::wstring(classic_cutin_pick(
                lang, L"BALL FLIGHT", L"\u0627\u0646\u0637\u0644\u0627\u0642 \u0627\u0644\u0643\u0631\u0629", L"\u30DC\u30FC\u30EB\u75BE\u8D70\uFF01"));
        case ClassicDuelCutInBeatKind::defender_clash:
            return std::wstring(classic_cutin_pick(
                lang, L"DEFENDER CLASH", L"\u0635\u0631\u0627\u0639 \u0627\u0644\u0645\u062F\u0627\u0641\u0639\u064A\u0646", L"\u30C7\u30A3\u30D5\u30A7\u30F3\u30B9\u5BFE\u6C7A"));
        case ClassicDuelCutInBeatKind::keeper_duel:
            return std::wstring(classic_cutin_pick(
                lang, L"KEEPER DUEL", L"\u0645\u0648\u0627\u062C\u0647\u0629 \u0627\u0644\u062D\u0627\u0631\u0633", L"\u30AD\u30FC\u30D1\u30FC\u5BFE\u6C7A\uFF01"));
        case ClassicDuelCutInBeatKind::stunned_keeper:
            return std::wstring(classic_cutin_pick(
                lang, L"KEEPER STUNNED!", L"\u0625\u0631\u0628\u0627\u0643 \u0627\u0644\u062D\u0627\u0631\u0633!", L"\u30AD\u30FC\u30D1\u30FC\u5439\u3063\u98DB\u3073\uFF01"));
        case ClassicDuelCutInBeatKind::shot_approach:
            return std::wstring(classic_cutin_pick(
                lang, L"SHOT APPROACH!", L"\u0627\u0642\u062A\u0631\u0627\u0628 \u0627\u0644\u062A\u0633\u062F\u064A\u062F\u0629!", L"\u30B7\u30E5\u30FC\u30C8\u8FEB\u308B\uFF01"));
        case ClassicDuelCutInBeatKind::keeper_outlet:
            return std::wstring(classic_cutin_pick(
                lang, L"KEEPER OUTLET", L"\u062A\u0645\u0631\u064A\u0631\u0629 \u0627\u0644\u062D\u0627\u0631\u0633", L"\u30AD\u30FC\u30D1\u30FC\u914D\u7403"));
        case ClassicDuelCutInBeatKind::goal_celebration:
            return std::wstring(classic_cutin_pick(
                lang, L"GOAL FLASH!!", L"\u0647\u062F\u0641!! \u0627\u062D\u062A\u0641\u0627\u0644", L"\u30B4\u30FC\u30EB\uFF01\uFF01"));
        case ClassicDuelCutInBeatKind::none:
        default:
            return {};
        }
    }

    static std::wstring localized_headline(const BeatRecord& beat,
                                           std::wstring_view atk_name,
                                           std::wstring_view def_name,
                                           std::wstring_view move_badge,
                                           ClassicLanguage lang) {
        const std::wstring atk(atk_name);
        const std::wstring def(def_name);
        const std::wstring move(move_badge);
        switch (beat.kind) {
        case ClassicDuelCutInBeatKind::shot_windup:
            if (!move.empty()) {
                return atk + std::wstring(classic_cutin_pick(
                    lang, L" charges ", L" \u064A\u0633\u062A\u0639\u062F \u0644\u062A\u0646\u0641\u064A\u0630 ", L"\u304C\u5FC5\u6BBA ")) + move + L"!";
            }
            return atk + std::wstring(classic_cutin_pick(
                lang, L" winds up a fierce shot!", L" \u064A\u0633\u062A\u0639\u062F \u0644\u062A\u0633\u062F\u064A\u062F\u0629 \u0642\u0648\u064A\u0629!", L"\u304C\u30B7\u30E5\u30FC\u30C8\u4F53\u52E2\u306B\u5165\u308B\uFF01"));
        case ClassicDuelCutInBeatKind::ball_flight_streak:
            return atk + std::wstring(classic_cutin_pick(
                lang, L" sends the ball streaking across the pitch!", L" \u064A\u0637\u0644\u0642 \u0627\u0644\u0643\u0631\u0629 \u0643\u0627\u0644\u0633\u0647\u0645 \u0639\u0628\u0631 \u0627\u0644\u0645\u0644\u0639\u0628!", L"\u306E\u30DC\u30FC\u30EB\u304C\u30D4\u30C3\u30C1\u3092\u7A81\u304D\u9032\u3080\uFF01"));
        case ClassicDuelCutInBeatKind::defender_clash:
            return atk + std::wstring(classic_cutin_pick(
                lang, L" clashes with ", L" \u0641\u064A \u0645\u0648\u0627\u062C\u0647\u0629 ", L" \u5BFE ")) + def + L"!";
        case ClassicDuelCutInBeatKind::keeper_duel: {
            const bool def_mentions_keeper =
                (def.find(L"Keeper") != std::wstring::npos) ||
                (def.find(L"keeper") != std::wstring::npos) ||
                (def.find(L"\u062D\u0627\u0631\u0633") != std::wstring::npos) ||
                (def.find(L"\u30AD\u30FC\u30D1\u30FC") != std::wstring::npos);
            if (def_mentions_keeper) {
                return atk + std::wstring(classic_cutin_pick(
                    lang, L" challenges ", L" \u0641\u064A \u0645\u0648\u0627\u062C\u0647\u0629 ", L" \u5BFE ")) + def +
                    std::wstring(classic_cutin_pick(lang, L"!", L"!", L"\uFF01"));
            }
            return atk + std::wstring(classic_cutin_pick(
                lang, L" challenges keeper ", L" \u064A\u0648\u0627\u062C\u0647 \u0627\u0644\u062D\u0627\u0631\u0633 ", L" \u5BFE \u30AD\u30FC\u30D1\u30FC ")) + def +
                std::wstring(classic_cutin_pick(lang, L"!", L"!", L"\uFF01"));
        }
        case ClassicDuelCutInBeatKind::stunned_keeper:
            return def + std::wstring(classic_cutin_pick(
                lang, L" is stunned by the blast!", L" \u064A\u0631\u062A\u0628\u0643 \u0645\u0646 \u0642\u0648\u0629 \u0627\u0644\u062A\u0633\u062F\u064A\u062F\u0629!", L"\u304C\u5F37\u70C8\u306A\u5A01\u529B\u306B\u5439\u304D\u98DB\u3070\u3055\u308C\u308B\uFF01"));
        case ClassicDuelCutInBeatKind::shot_approach:
            return std::wstring(classic_cutin_pick(
                lang, L"Shot closes in on ", L"\u0627\u0644\u062A\u0633\u062F\u064A\u062F\u0629 \u062A\u0642\u062A\u0631\u0628 \u0645\u0646 ", L"\u30B7\u30E5\u30FC\u30C8\u304C ")) + def +
                std::wstring(classic_cutin_pick(lang, L"!", L"!", L"\u306B\u8FEB\u308B\uFF01"));
        case ClassicDuelCutInBeatKind::keeper_outlet:
            return def + std::wstring(classic_cutin_pick(
                lang, L" secures the ball and outlets!", L" \u064A\u0645\u0633\u0643 \u0627\u0644\u0643\u0631\u0629 \u0648\u064A\u0645\u0631\u0631 \u0644\u0644\u0647\u062C\u0648\u0645!", L"\u304C\u30AD\u30E3\u30C3\u30C1\u304B\u3089\u524D\u7DDA\u3078\u914D\u7403\uFF01"));
        case ClassicDuelCutInBeatKind::goal_celebration:
            return std::wstring(classic_cutin_pick(
                lang, L"GOAL! ", L"\u0647\u062F\u0641! ", L"\u30B4\u30FC\u30EB\uFF01 ")) + atk +
                std::wstring(classic_cutin_pick(
                    lang, L" blasts it into the net!", L" \u064A\u0647\u0632 \u0627\u0644\u0634\u0628\u0627\u0643!", L"\u304C\u30CD\u30C3\u30C8\u3092\u63FA\u3089\u3059\uFF01"));
        case ClassicDuelCutInBeatKind::none:
        default:
            return {};
        }
    }

    bool enabled_ = true;
    bool preview_locked_ = false;
    ClassicDialogueSpeedMode speed_mode_ = ClassicDialogueSpeedMode::normal_1x;
    std::optional<BeatRecord> active_beat_{};
    std::deque<BeatRecord> queue_{};
    ClassicChoreoHostBridge choreo_bridge_{};
    std::uint16_t prev_ball_x_ = 128u;
    std::uint16_t prev_ball_y_ = 120u;
    bool has_prev_ball_ = false;
};

struct ClassicBossMomentBannerView {
    bool active = false;
    bool right_to_left = false;
    std::uint8_t tier = 1u;
    std::uint8_t actor_id = 0u;
    std::wstring badge_label{};
    std::wstring title_line{};
    std::wstring detail_line{};
};

template <typename EcsT, typename = void>
struct foundation_has_env_morph : std::false_type {};
template <typename EcsT>
struct foundation_has_env_morph<
    EcsT,
    std::void_t<decltype(std::declval<const EcsT&>().env_morph().active)>> : std::true_type {};

template <typename EcsT, typename = void>
struct foundation_has_hd2d_cam : std::false_type {};
template <typename EcsT>
struct foundation_has_hd2d_cam<
    EcsT,
    std::void_t<decltype(is_hd2d_camera_active(std::declval<const EcsT&>().hd2d_camera()))>> : std::true_type {};

template <typename EcsT, typename = void>
struct foundation_has_hd2d_cam_morph : std::false_type {};
template <typename EcsT>
struct foundation_has_hd2d_cam_morph<
    EcsT,
    std::void_t<decltype(std::declval<const EcsT&>().hd2d_camera_morph().active)>> : std::true_type {};

template <typename EcsT>
inline bool foundation_env_morph_active(const EcsT& ecs) noexcept {
    if constexpr (foundation_has_env_morph<EcsT>::value) {
        return ecs.env_morph().active;
    } else {
        (void)ecs;
        return false;
    }
}

template <typename EcsT>
inline bool foundation_hd2d_camera_morph_active(const EcsT& ecs) noexcept {
    if constexpr (foundation_has_hd2d_cam_morph<EcsT>::value) {
        return ecs.hd2d_camera_morph().active;
    } else {
        (void)ecs;
        return false;
    }
}

template <typename EcsT>
inline bool foundation_hd2d_camera_active(const EcsT& ecs) noexcept {
    if constexpr (foundation_has_hd2d_cam<EcsT>::value) {
        return is_hd2d_camera_active(ecs.hd2d_camera()) || foundation_hd2d_camera_morph_active(ecs);
    } else {
        return foundation_hd2d_camera_morph_active(ecs);
    }
}

inline std::uint16_t step_classic_follow_camera_x_8_8(
    std::uint16_t& smoothed_x_8_8,
    bool& initialized,
    const MatchRuntimeState& state,
    bool exact_snap) noexcept {
    const auto ball = match_ball_view(state);
    const std::uint16_t target =
        (ball.x >= classic_pitch_min_x && ball.x <= classic_pitch_max_x + 1u)
            ? static_cast<std::uint16_t>(static_cast<std::uint16_t>(ball.x) << 8u)
            : static_cast<std::uint16_t>(128u << 8u);
    if (!initialized || exact_snap) {
        smoothed_x_8_8 = target;
        initialized = true;
        return target;
    }
    const int cur = static_cast<int>(smoothed_x_8_8);
    const int tgt = static_cast<int>(target);
    const int diff = tgt - cur;
    if (std::abs(diff) <= 32) {
        smoothed_x_8_8 = target;
    } else {
        const int step = diff / 4;
        smoothed_x_8_8 = static_cast<std::uint16_t>(
            std::clamp(cur + (step == 0 ? (diff > 0 ? 1 : -1) : step), 0, 65535));
    }
    return smoothed_x_8_8;
}

inline bool classic_foundation_has_active_fx(const ClassicHostFoundationRuntime& foundation) noexcept {
    if (!foundation.is_initialized()) {
        return false;
    }
    const auto& ecs = foundation.ecs();
    const EnvironmentLightingState env = ecs.active_environment_lighting();
    const bool env_active =
        std::abs(env.ambient_r - 1.0f) > 0.001f ||
        std::abs(env.ambient_g - 1.0f) > 0.001f ||
        std::abs(env.ambient_b - 1.0f) > 0.001f ||
        std::abs(env.ambient_intensity - 1.0f) > 0.001f ||
        env.flash_alpha > 0.001f ||
        env.vignette_boost > 0.001f ||
        env.desaturate > 0.001f;
    return env_active ||
           ecs.weather_cross_fade().active ||
           ecs.shader_morph().active ||
           foundation_env_morph_active(ecs) ||
           foundation_hd2d_camera_active(ecs) ||
           foundation_hd2d_camera_morph_active(ecs) ||
           ecs.point_lights().size() > 0u ||
           ecs.spot_lights().size() > 0u ||
           ecs.particles().size() > 0u ||
           ecs.boss_auras().size() > 0u ||
           ecs.shockwave_rings().size() > 0u;
}

inline void trigger_classic_foundation_boss_moment_preview(
    ClassicHostFoundationRuntime& foundation,
    const MatchRuntimeState& state,
    const agy::ScriptHookRegistry* script_registry,
    bool allow_rebirth_fx,
    bool is_boss_stage = true) {
    if (!foundation.is_initialized()) {
        return;
    }
    foundation.set_original_rules_locked(!allow_rebirth_fx);

    MatchStepResult preview_step{};
    preview_step.state = state;
    MatchEvent ev{};
    ev.presentation.kind = ControlPresentationKind::script;
    ev.presentation.id = 50u;
    preview_step.events.push_back(ev);

    foundation.consume_match_step(
        state, preview_step, script_registry, allow_rebirth_fx, 0.016f, is_boss_stage);

    if (!allow_rebirth_fx || foundation.original_rules_locked()) {
        foundation.ecs().point_lights().clear();
        foundation.ecs().spot_lights().clear();
        foundation.ecs().particles().clear();
        foundation.ecs().boss_auras().clear();
        foundation.ecs().shockwave_rings().clear();
        return;
    }

    auto& ecs = foundation.ecs();
    const auto& field = state.session.current.field;
    const std::uint8_t owner = (field.ball_owner >= 1u && field.ball_owner <= 21u)
        ? field.ball_owner
        : std::uint8_t{10u};
    const EntityId target_entity = (owner >= 1u && owner <= 21u)
        ? (kFieldPlayerEntityBase + static_cast<EntityId>(owner))
        : kBallEntityId;

    float fx_x = (field.ball_x >= 48u && field.ball_x <= 208u)
        ? static_cast<float>(field.ball_x)
        : 128.0f;
    float fx_y = (field.ball_y >= 80u && field.ball_y <= 176u)
        ? static_cast<float>(field.ball_y)
        : 120.0f;
    if (const auto tx = ecs.transforms().read(target_entity);
        tx.has_value() && tx->x >= 48.0f && tx->x <= 208.0f && tx->y >= 80.0f && tx->y <= 176.0f) {
        fx_x = tx->x;
        fx_y = tx->y;
    }

    ecs.transforms().upsert(target_entity, Transform2D{fx_x, fx_y, 1.0f, 1.0f, 0.0f, 20u});
    if (ecs.particles().size() == 0u) {
        if (const ParticleEmitterProfile* spark =
                foundation.boss_event_dispatcher().emitter_profiles().find_by_id("gold_spark_burst")) {
            ecs.spawn_particle_profile_burst(fx_x, fx_y, *spark, true);
        }
    }

    (void)foundation.trigger_boss_moment_archetype(
        agy::BossMomentArchetype::overdrive_aura, target_entity);
    ecs.step_presentation(0.06f);
}

inline void soft_clamp_classic_showcase_lighting(ClassicHostFoundationRuntime& foundation) noexcept {
    if (!foundation.is_initialized() || foundation.original_rules_locked()) {
        return;
    }
    auto env = foundation.ecs().active_environment_lighting();
    env.ambient_r = std::min(env.ambient_r, 0.44f);
    env.ambient_g = std::min(env.ambient_g, 0.52f);
    env.ambient_b = std::min(env.ambient_b, 0.66f);
    env.ambient_intensity = std::min(env.ambient_intensity, 0.58f);
    env.flash_alpha = std::min(env.flash_alpha, 0.03f);
    foundation.ecs().environment_lights().upsert(kEnvironmentEntityId, env);

    auto& spots = foundation.ecs().spot_lights();
    for (std::size_t i = 0u; i < spots.size(); ++i) {
        if (spots.active[i] == 0u) {
            continue;
        }
        const EntityId eid = spots.entities[i];
        if (eid >= kStadiumFloodlightEntityBase && eid < kStadiumFloodlightEntityBase + 16u) {
            spots.intensity[i] = std::min(spots.intensity[i], 0.14f);
        } else {
            spots.intensity[i] = std::min(spots.intensity[i], 0.30f);
        }
    }
    auto& pts = foundation.ecs().point_lights();
    for (std::size_t i = 0u; i < pts.size(); ++i) {
        if (pts.active[i] != 0u) {
            pts.intensity[i] = std::min(pts.intensity[i], 0.36f);
        }
    }
}

inline void trigger_classic_foundation_goal_showcase_preview(
    ClassicHostFoundationRuntime& foundation,
    const MatchRuntimeState& state,
    const agy::ScriptHookRegistry* script_registry,
    bool allow_rebirth_fx,
    bool is_boss_stage = true) {
    if (!allow_rebirth_fx || foundation.original_rules_locked() || !foundation.is_initialized()) {
        return;
    }
    MatchRuntimeState goal_state = state;
    goal_state.session.phase = FieldSessionPhase::goal_celebration_pending;
    if (!goal_state.session.score.has_value()) {
        goal_state.session.score = MatchScoreContext{1u, 0u, 0u};
    } else if (goal_state.session.score->left_goals < 99u) {
        ++goal_state.session.score->left_goals;
    }
    MatchStepResult goal_step{};
    goal_step.state = goal_state;
    foundation.consume_match_step(
        goal_state, goal_step, script_registry, true, 0.016f, is_boss_stage);
    auto env = foundation.ecs().active_environment_lighting();
    env.chromatic_pulse = std::max(env.chromatic_pulse, 0.85f);
    env.contrast_boost = std::max(env.contrast_boost, 0.36f);
    foundation.ecs().environment_lights().upsert(kEnvironmentEntityId, env);
    foundation.ecs().trigger_goalpost_celebration(196.0f, SimTeamSide::home, 0.65f, true);
    if (const ParticleEmitterProfile* fountain =
            foundation.boss_event_dispatcher().emitter_profiles().find_by_id("goal_fountain_gold")) {
        foundation.ecs().spawn_particle_profile_burst(208.0f, 118.0f, *fountain, true);
    }
    foundation.ecs().step_presentation(0.06f);
    soft_clamp_classic_showcase_lighting(foundation);
}

struct ClassicPitchZoneWireframe {
    std::string zone_id{};
    ClassicCutInRect rect{};
    bool require_possession = false;
    bool enabled = true;
    ClassicRgbaColor color{96, 224, 248, 255};
};

inline std::vector<ClassicPitchZoneWireframe> build_classic_pitch_zone_wireframes(
    const ClassicHostFoundationRuntime& foundation,
    bool debug_overlay_active,
    bool allow_rebirth_fx,
    ClassicCutInRect pitch_box,
    const ClassicPitchViewport* sprite_vp = nullptr) {
    std::vector<ClassicPitchZoneWireframe> out;
    if (!debug_overlay_active || !allow_rebirth_fx ||
        foundation.original_rules_locked() || !foundation.is_initialized() ||
        !pitch_box.valid()) {
        return out;
    }
    const auto& table = foundation.boss_event_dispatcher().pitch_zones();
    const std::size_t n = std::min(table.count, agy::kMaxPitchTriggerZones);
    if (n == 0u) {
        return out;
    }
    auto project_xy = [&](int wx, int wy) -> std::pair<int, int> {
        const int cx = std::clamp(wx, 48, 208);
        const int cy = std::clamp(wy, 80, 176);
        if (sprite_vp != nullptr) {
            const auto pt = sprite_vp->project_8_8(
                static_cast<std::uint16_t>(cx << 8),
                static_cast<std::uint16_t>(cy << 8));
            return {
                pitch_box.x + pt.x * pitch_box.w / std::max(1, sprite_vp->canvas_width),
                pitch_box.y + pt.y * pitch_box.h / std::max(1, sprite_vp->canvas_height)};
        }
        return {
            pitch_box.x + (cx - 48) * pitch_box.w / 160,
            pitch_box.y + (cy - 80) * pitch_box.h / 96};
    };
    out.reserve(n);
    for (std::size_t i = 0u; i < n; ++i) {
        const agy::PitchTriggerZone& z = table.zones[i];
        const auto [x0, y0] = project_xy(static_cast<int>(z.min_x), static_cast<int>(z.min_y));
        const auto [x1, y1] = project_xy(static_cast<int>(z.max_x), static_cast<int>(z.max_y));
        const int rx = std::clamp(std::min(x0, x1), pitch_box.x + 2, pitch_box.right() - 18);
        const int ry = std::clamp(std::min(y0, y1), pitch_box.y + 2, pitch_box.bottom() - 18);
        const int rw = std::max(16, std::min(pitch_box.right() - 2, std::max(x0, x1)) - rx);
        const int rh = std::max(16, std::min(pitch_box.bottom() - 2, std::max(y0, y1)) - ry);
        ClassicRgbaColor col{96, 224, 248, 255};
        if (!z.enabled) {
            col = ClassicRgbaColor{148, 162, 176, 255};
        } else if (z.archetype == agy::BossMomentArchetype::overdrive_aura ||
                   z.archetype == agy::BossMomentArchetype::floodlight_surge) {
            col = ClassicRgbaColor{250, 206, 95, 255};
        }
        out.push_back(ClassicPitchZoneWireframe{
            std::string(z.id.data()),
            ClassicCutInRect{rx, ry, rw, rh},
            z.require_possession,
            z.enabled,
            col});
    }
    return out;
}

inline void clamp_classic_foundation_fx_transforms_to_pitch(
    ClassicHostFoundationRuntime& foundation,
    const MatchRuntimeState& state,
    bool allow_rebirth_fx) {
    if (!allow_rebirth_fx || foundation.original_rules_locked() || !foundation.is_initialized()) {
        return;
    }
    auto& ecs = foundation.ecs();
    const auto& field = state.session.current.field;
    const float fallback_x = (field.ball_x >= 48u && field.ball_x <= 208u)
        ? static_cast<float>(field.ball_x)
        : 128.0f;
    const float fallback_y = (field.ball_y >= 80u && field.ball_y <= 176u)
        ? static_cast<float>(field.ball_y)
        : 120.0f;
    const auto ensure_in_pitch = [&](EntityId entity) {
        const auto tx = ecs.transforms().read(entity);
        if (!tx.has_value() || tx->x < 48.0f || tx->x > 208.0f || tx->y < 80.0f || tx->y > 176.0f) {
            ecs.transforms().upsert(entity, Transform2D{fallback_x, fallback_y, 1.0f, 1.0f, 0.0f, 20u});
        }
    };
    for (const EntityId e : ecs.boss_auras().entities) {
        ensure_in_pitch(e);
    }
    for (const EntityId e : ecs.point_lights().entities) {
        ensure_in_pitch(e);
    }
    for (const EntityId e : ecs.spot_lights().entities) {
        if (e < kStadiumFloodlightEntityBase || e >= kStadiumFloodlightEntityBase + 100u) {
            ensure_in_pitch(e);
        }
    }
}

inline bool classic_foundation_schema_matches_boss_moment(
    const std::vector<agy::ScriptVariable>& vars) noexcept {
    const auto expected = agy::boss_moment_script_schema();
    if (vars.size() != expected.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < expected.size(); ++i) {
        if (vars[i].name != expected[i].name || vars[i].type != expected[i].type) {
            return false;
        }
    }
    return true;
}

inline bool apply_classic_mod_boss_moment_hook(
    ClassicHostFoundationRuntime& foundation,
    const agy::ScriptHookRegistry* script_registry,
    agy::ScriptHook hook,
    const MatchRuntimeState& state,
    const std::vector<MatchEvent>& events,
    bool allow_rebirth_fx,
    bool is_boss_stage,
    bool step_once = false) {
    if (!allow_rebirth_fx || foundation.original_rules_locked() || !foundation.is_initialized() ||
        script_registry == nullptr || !classic_foundation_schema_matches_boss_moment(script_registry->variables())) {
        return false;
    }
    agy::ScriptContext ctx{};
    agy::ScriptError err{};
    if (!agy::make_boss_moment_script_context(ctx, err)) {
        return false;
    }
    agy::populate_boss_moment_inputs(ctx, state, events, is_boss_stage);
    const agy::ScriptRunResult res = script_registry->run(hook, ctx);
    if (!res.ok) {
        return false;
    }
    const auto outputs = agy::read_boss_moment_outputs(ctx);
    if (!outputs.aura.active && !outputs.has_point_light &&
        outputs.burst_particles == 0u && outputs.environment.flash_alpha <= 0.001f) {
        return false;
    }
    const auto& field = state.session.current.field;
    const EntityId target_entity = (field.ball_owner >= 1u && field.ball_owner <= 21u)
        ? (kFieldPlayerEntityBase + static_cast<EntityId>(field.ball_owner))
        : kBallEntityId;
    const auto prev_env = foundation.ecs().active_environment_lighting();
    if (!agy::apply_boss_moment_outputs(outputs, foundation.ecs(), target_entity, true)) {
        return false;
    }
    if (prev_env.chromatic_pulse > 0.0f || prev_env.contrast_boost > 0.0f) {
        auto env = foundation.ecs().active_environment_lighting();
        env.chromatic_pulse = std::max(env.chromatic_pulse, prev_env.chromatic_pulse);
        env.contrast_boost = std::max(env.contrast_boost, prev_env.contrast_boost);
        foundation.ecs().environment_lights().upsert(kEnvironmentEntityId, env);
    }
    clamp_classic_foundation_fx_transforms_to_pitch(foundation, state, true);
    if (step_once) {
        foundation.ecs().step_presentation(0.06f);
    }
    return true;
}

inline void apply_classic_mod_boss_moment_step_hooks(
    ClassicHostFoundationRuntime& foundation,
    const agy::ScriptHookRegistry* script_registry,
    const MatchRuntimeState& previous,
    const MatchRuntimeState& state,
    const std::vector<MatchEvent>& events,
    bool allow_rebirth_fx,
    bool is_boss_stage) {
    if (!allow_rebirth_fx || foundation.original_rules_locked() || !foundation.is_initialized() ||
        script_registry == nullptr) {
        return;
    }
    const bool scored_goal =
        (state.session.phase == FieldSessionPhase::goal_celebration_pending &&
         previous.session.phase != FieldSessionPhase::goal_celebration_pending) ||
        (state.session.score && previous.session.score &&
         (state.session.score->left_goals != previous.session.score->left_goals ||
          state.session.score->right_goals != previous.session.score->right_goals));
    if (scored_goal) {
        (void)apply_classic_mod_boss_moment_hook(
            foundation, script_registry, agy::ScriptHook::on_goal,
            state, events, true, is_boss_stage, false);
    }
    bool has_keeper_duel = (state.session.phase == FieldSessionPhase::keeper_presentation_pending);
    for (const MatchEvent& ev : events) {
        if (ev.presentation.kind == ControlPresentationKind::script &&
            (ev.presentation.id == 10u || ev.presentation.id == 12u || ev.presentation.id == 58u)) {
            has_keeper_duel = true;
            break;
        }
    }
    if (has_keeper_duel) {
        (void)apply_classic_mod_boss_moment_hook(
            foundation, script_registry, agy::ScriptHook::on_keeper_duel,
            state, events, true, is_boss_stage, false);
    }
    if (state.session.phase == FieldSessionPhase::goal_kickoff_pending &&
        previous.session.phase != FieldSessionPhase::goal_kickoff_pending) {
        (void)apply_classic_mod_boss_moment_hook(
            foundation, script_registry, agy::ScriptHook::on_kickoff,
            state, events, true, is_boss_stage, false);
    }
}

inline bool is_classic_boss_overdrive_active(
    const ClassicHostFoundationRuntime& foundation,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx || foundation.original_rules_locked() || !foundation.is_initialized()) {
        return false;
    }
    if (foundation.active_boss_banner().has_value()) {
        return true;
    }
    const auto& auras = foundation.ecs().boss_auras();
    for (std::size_t i = 0u; i < auras.size(); ++i) {
        if (auras.active[i] != 0u) {
            return true;
        }
    }
    return false;
}

inline ClassicBossMomentBannerView build_classic_boss_moment_banner_view(
    const ClassicHostFoundationRuntime& foundation,
    const MatchRuntimeState& state,
    ClassicLanguage language,
    bool allow_rebirth_fx,
    const ClassicNameBankOverride* name_overrides = nullptr) {
    ClassicBossMomentBannerView out{};
    if (!allow_rebirth_fx || foundation.original_rules_locked() || !foundation.is_initialized()) {
        return out;
    }
    const auto active_banner = foundation.active_boss_banner();
    const auto& auras = foundation.ecs().boss_auras();
    std::size_t active_idx = auras.size();
    for (std::size_t i = 0u; i < auras.size(); ++i) {
        if (auras.active[i] != 0u &&
            (active_idx >= auras.size() || auras.tier[i] > auras.tier[active_idx])) {
            active_idx = i;
        }
    }
    if (!active_banner.has_value() && active_idx >= auras.size()) {
        return out;
    }

    const bool rtl = is_classic_rtl(language);
    const std::uint8_t tier = active_idx < auras.size()
        ? std::max<std::uint8_t>(1u, auras.tier[active_idx])
        : std::uint8_t{3u};
    std::uint8_t actor_id = active_idx < auras.size() ? auras.actor_id[active_idx] : std::uint8_t{255u};
    if (actor_id >= 22u) {
        actor_id = (state.session.current.field.ball_owner >= 1u &&
                    state.session.current.field.ball_owner < 22u)
            ? state.session.current.field.ball_owner
            : std::uint8_t{10u};
    }

    const auto& player = state.session.current.field.roster[actor_id];
    const std::wstring pname(classic_player_type_name(player.type, language, name_overrides));

    out.active = true;
    out.right_to_left = rtl;
    out.tier = tier;
    out.actor_id = actor_id;
    out.badge_label = std::wstring(classic_cutin_pick(
        language,
        L"BOSS MOMENT \x00B7 TIER ",
        L"\u0644\u062D\u0638\u0629 \u062D\u0627\u0633\u0645\u0629 \x00B7 \u0645\u0633\u062A\u0648\u0649 ",
        L"\u30DC\u30B9\u6F14\u51FA \x00B7 TIER ")) +
        classic_cutin_rtl_num(tier, rtl);
    if (active_banner.has_value()) {
        const std::string_view utf8_banner =
            language == ClassicLanguage::arabic ? active_banner->ar :
            (language == ClassicLanguage::japanese ? active_banner->ja : active_banner->en);
        const std::wstring wbanner = classic_story_utf8_to_wide(utf8_banner);
        out.title_line = pname + L" \x2014 " + wbanner;
    } else {
        out.title_line = pname + std::wstring(classic_cutin_pick(
            language,
            L" \x2014 Awoken Surge",
            L" \x2014 \u0627\u0646\u062F\u0641\u0627\u0639 \u0627\u0644\u0642\u0648\u0629 \u0627\u0644\u0643\u0627\u0645\u0646\u0629",
            L" \x2014 \u899A\u9192\u30AA\u30FC\u30E9\u767A\u52D5"));
    }
    out.detail_line = std::wstring(classic_cutin_pick(
        language,
        L"Rebirth Aura & Dynamic Stadium Lighting Active",
        L"\u0647\u0627\u0644\u0629 \u0627\u0644\u062A\u062D\u062F\u064A \u0648\u0625\u0636\u0627\u0621\u0629 \u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u062F\u064A\u0646\u0627\u0645\u064A\u0643\u064A\u0629 \u0646\u0634\u0637\u0629",
        L"\u30EA\u30D0\u30FC\u30B9\u30AA\u30FC\u30E9\uFF06\u30B9\u30BF\u30B8\u30A2\u30E0\u52D5\u7684\u30E9\u30A4\u30C6\u30A3\u30F3\u30B0\u6709\u52B9"));
    return out;
}

struct ClassicBossCarrierHaloView {
    bool active = false;
    bool has_player_halo = false;
    bool goal_mode = false;
    bool right_to_left = false;
    std::uint8_t player_id = 0u;
    std::uint8_t tier = 1u;
    std::uint16_t world_x_8_8 = static_cast<std::uint16_t>(128u << 8u);
    std::uint16_t world_y_8_8 = static_cast<std::uint16_t>(120u << 8u);
    ClassicRgbaColor primary_color{250, 206, 95, 255};
    ClassicRgbaColor secondary_color{96, 224, 248, 255};
    std::wstring crown_badge{};
    std::wstring ticker_text{};
};

inline ClassicRgbaColor classic_rgba_from_packed_u32(std::uint32_t rgba) noexcept {
    return ClassicRgbaColor{
        static_cast<std::uint8_t>((rgba >> 24u) & 0xFFu),
        static_cast<std::uint8_t>((rgba >> 16u) & 0xFFu),
        static_cast<std::uint8_t>((rgba >> 8u) & 0xFFu),
        static_cast<std::uint8_t>(rgba & 0xFFu)};
}

inline ClassicBossCarrierHaloView build_classic_boss_carrier_halo_view(
    const ClassicHostFoundationRuntime& foundation,
    const MatchRuntimeState& state,
    ClassicLanguage language,
    bool allow_rebirth_fx,
    bool goal_fx_active = false,
    const ClassicNameBankOverride* name_overrides = nullptr) {
    ClassicBossCarrierHaloView out{};
    if (!allow_rebirth_fx || foundation.original_rules_locked() || !foundation.is_initialized()) {
        return out;
    }

    const auto& auras = foundation.ecs().boss_auras();
    std::size_t active_idx = auras.size();
    for (std::size_t i = 0u; i < auras.size(); ++i) {
        if (auras.active[i] != 0u &&
            (active_idx >= auras.size() || auras.tier[i] > auras.tier[active_idx])) {
            active_idx = i;
        }
    }
    const bool has_aura = (active_idx < auras.size());
    const bool has_goal_phase =
        goal_fx_active || (state.session.phase == FieldSessionPhase::goal_celebration_pending);
    if (!has_aura && !has_goal_phase) {
        return out;
    }

    const bool rtl = is_classic_rtl(language);
    const auto& field = state.session.current.field;
    std::uint8_t pid = 10u;
    std::uint8_t tier = 2u;
    if (has_aura) {
        tier = std::max<std::uint8_t>(1u, auras.tier[active_idx]);
        if (auras.attached_player_id[active_idx] < 22u) {
            pid = auras.attached_player_id[active_idx];
        } else if (auras.actor_id[active_idx] < 22u) {
            pid = auras.actor_id[active_idx];
        } else if (field.ball_owner >= 1u && field.ball_owner < 22u) {
            pid = field.ball_owner;
        }
        out.primary_color = classic_rgba_from_packed_u32(auras.primary_rgba[active_idx]);
        out.secondary_color = classic_rgba_from_packed_u32(auras.secondary_rgba[active_idx]);
        if (out.primary_color.r == 0u && out.primary_color.g == 0u && out.primary_color.b == 0u) {
            out.primary_color = ClassicRgbaColor{250, 206, 95, 255};
        }
        if (out.secondary_color.r == 0u && out.secondary_color.g == 0u && out.secondary_color.b == 0u) {
            out.secondary_color = ClassicRgbaColor{96, 224, 248, 255};
        }
    } else if (field.ball_owner < 22u) {
        pid = field.ball_owner;
    }

    std::uint16_t wx = static_cast<std::uint16_t>(128u << 8u);
    std::uint16_t wy = static_cast<std::uint16_t>(120u << 8u);
    if (pid == 0u) {
        wx = static_cast<std::uint16_t>(50u << 8u);
        wy = static_cast<std::uint16_t>(state.home_keeper_y.value_or(128u) << 8u);
    } else if (pid == 11u) {
        wx = static_cast<std::uint16_t>(205u << 8u);
        wy = static_cast<std::uint16_t>(128u << 8u);
    } else {
        const auto& pm = field.motion[field_motion_index(pid)];
        const unsigned px_coarse = pm.x >> 8u;
        const unsigned py_coarse = pm.y >> 8u;
        if (px_coarse >= 48u && px_coarse <= 208u && py_coarse >= 80u && py_coarse <= 176u) {
            wx = pm.x;
            wy = pm.y;
        } else if (has_aura) {
            if (const auto tx = foundation.ecs().transforms().read(auras.entities[active_idx])) {
                const unsigned fx = static_cast<unsigned>(std::clamp(static_cast<int>(std::lround(tx->x)), 48, 208));
                const unsigned fy = static_cast<unsigned>(std::clamp(static_cast<int>(std::lround(tx->y)), 80, 176));
                wx = static_cast<std::uint16_t>(fx << 8u);
                wy = static_cast<std::uint16_t>(fy << 8u);
            }
        }
    }

    const auto& player = field.roster[pid];
    const std::wstring pname(classic_player_type_name(player.type, language, name_overrides));
    const std::wstring pid_num = classic_cutin_rtl_num(pid, rtl);
    const std::wstring tier_num = classic_cutin_rtl_num(tier, rtl);

    out.active = true;
    out.has_player_halo = has_aura;
    out.goal_mode = has_goal_phase;
    out.right_to_left = rtl;
    out.player_id = pid;
    out.tier = tier;
    out.world_x_8_8 = wx;
    out.world_y_8_8 = wy;
    out.crown_badge = L"#" + pid_num + L" \x00B7 " +
        std::wstring(classic_cutin_pick(language, L"TIER ", L"\u0645\u0633\u062A\u0648\u0649 ", L"T")) + tier_num;

    if (has_goal_phase) {
        out.ticker_text = std::wstring(classic_cutin_pick(
            language,
            L"GOAL TICKER \x00B7 #",
            L"\u0634\u0631\u064A\u0637 \u0627\u0644\u0647\u062F\u0641 \x00B7 #",
            L"\u30B4\u30FC\u30EB\u901F\u5831 \x00B7 #")) +
            pid_num + L" " + pname + L" \x2014 " +
            std::wstring(classic_cutin_pick(
                language,
                L"Rebirth Stadium Surge!",
                L"\u0627\u0646\u0641\u062C\u0627\u0631 \u062D\u0645\u0627\u0633 \u0627\u0644\u0645\u0644\u0639\u0628!",
                L"\u30EA\u30D0\u30FC\u30B9\u6B53\u58F0\u30B5\u30FC\u30B8\uFF01"));
    } else {
        out.ticker_text = std::wstring(classic_cutin_pick(
            language,
            L"CARRIER HALO \x00B7 #",
            L"\u0647\u0627\u0644\u0629 \u062D\u0627\u0645\u0644 \u0627\u0644\u0643\u0631\u0629 \x00B7 #",
            L"\u30AD\u30E3\u30EA\u30A2\u30AA\u30FC\u30E9 \x00B7 #")) +
            pid_num + L" " + pname + L" \x00B7 " +
            std::wstring(classic_cutin_pick(language, L"Tier ", L"\u0645\u0633\u062A\u0648\u0649 ", L"Tier ")) +
            tier_num;
    }
    return out;
}

inline int classic_audio_duck_pct(const ClassicHostAudioEngine& audio) noexcept {
    return static_cast<int>(
        (std::clamp<std::int32_t>(audio.current_bgm_duck_q12(), 0, 4096) * 100 + 2048) / 4096);
}

struct ClassicPerfHudView {
    bool active = false;
    bool right_to_left = false;
    bool is_gl33 = false;
    bool duck_active = false;
    bool tension_active = false;
    int bgm_duck_pct = 100;
    std::uint64_t p99_frame_us = 0u;
    double within_60hz_budget_pct = 100.0;
    float tension_scalar = 1.0f;
    std::wstring backend_badge{};
    std::wstring metrics_line{};
    std::wstring context_badge{};
};

inline ClassicCutInRect compute_classic_perf_hud_rect(
    int pitch_x,
    int pitch_y,
    int pitch_w,
    int pitch_h,
    bool rtl,
    bool avoid_bottom_modal = false) noexcept {
    const int pill_w = std::min(436, std::max(248, (pitch_w * 64) / 100));
    const int pill_h = avoid_bottom_modal ? 22 : 24;
    const int margin = 8;
    // Place opposite the minimap radar (radar sits bottom-right in LTR, bottom-left in RTL).
    // When a full-pitch modal (e.g. PK Shootout) occupies the pitch bottom, nudge just above the pitch border.
    const int x = rtl ? (pitch_x + pitch_w - margin - pill_w) : (pitch_x + margin);
    const int y = avoid_bottom_modal
        ? std::max(4, pitch_y - pill_h - 3)
        : (pitch_y + std::max(margin, pitch_h - margin - pill_h));
    return ClassicCutInRect{x, y, pill_w, pill_h};
}

inline bool should_nudge_classic_perf_hud_above_pitch(
    bool pk_modal,
    bool halftime_modal,
    bool result_modal,
    bool tactics_modal,
    bool stats_modal,
    bool goal_fx_active,
    bool debug_overlay_active) noexcept {
    return (pk_modal || halftime_modal || result_modal || tactics_modal || stats_modal) &&
        !goal_fx_active && !debug_overlay_active;
}

inline bool maybe_trigger_classic_goal_audio_pulse(
    ClassicHostFoundationRuntime& foundation,
    const MatchRuntimeState& previous,
    const MatchRuntimeState& current,
    bool render_check_active) noexcept {
    if (!foundation.is_initialized() || foundation.original_rules_locked() || render_check_active) {
        return false;
    }
    const std::uint8_t prev_hg = previous.session.score ? previous.session.score->left_goals : 0u;
    const std::uint8_t prev_ag = previous.session.score ? previous.session.score->right_goals : 0u;
    const std::uint8_t curr_hg = current.session.score ? current.session.score->left_goals : 0u;
    const std::uint8_t curr_ag = current.session.score ? current.session.score->right_goals : 0u;
    const bool entered_goal =
        (current.session.phase == FieldSessionPhase::goal_celebration_pending &&
         previous.session.phase != FieldSessionPhase::goal_celebration_pending) ||
        (curr_hg > prev_hg) || (curr_ag > prev_ag);
    if (!entered_goal) {
        return false;
    }
    const auto& field = current.session.current.field;
    const float px = (field.ball_x >= 48u && field.ball_x <= 208u)
        ? static_cast<float>(field.ball_x)
        : 128.0f;
    const float py = (field.ball_y >= 80u && field.ball_y <= 176u)
        ? static_cast<float>(field.ball_y)
        : 120.0f;
    SimTeamSide side = SimTeamSide::unknown;
    if (curr_hg > prev_hg) {
        side = SimTeamSide::home;
    } else if (curr_ag > prev_ag) {
        side = SimTeamSide::away;
    } else if (field.ball_owner < 22u) {
        side = (field.ball_owner < 11u) ? SimTeamSide::home : SimTeamSide::away;
    }
    return foundation.trigger_audio_cutin_pulse(1.0f, side, px, py);
}

inline std::wstring localized_stadium_weather_label(
    StadiumWeatherKind kind,
    ClassicLanguage language) {
    switch (kind) {
    case StadiumWeatherKind::stadium_rain:
        return std::wstring(classic_cutin_pick(
            language, L"Rain", L"\u0645\u0637\u0631", L"\u96E8"));
    case StadiumWeatherKind::dusk_floodlights:
        return std::wstring(classic_cutin_pick(
            language, L"Floodlights", L"\u0623\u0636\u0648\u0627\u0621", L"\u30CA\u30A4\u30BF\u30FC"));
    case StadiumWeatherKind::golden_overdrive:
        return std::wstring(classic_cutin_pick(
            language, L"Overdrive", L"\u0627\u0646\u062F\u0641\u0627\u0639", L"\u9EC4\u91D1"));
    case StadiumWeatherKind::stadium_snow:
        return std::wstring(classic_cutin_pick(
            language, L"Snow", L"\u062B\u0644\u062C", L"\u96EA"));
    case StadiumWeatherKind::dusk_sunset:
        return std::wstring(classic_cutin_pick(
            language, L"Sunset", L"\u063A\u0631\u0648\u0628", L"\u5915\u66AE\u308C"));
    case StadiumWeatherKind::night_championship:
        return std::wstring(classic_cutin_pick(
            language, L"Night Cup", L"\u0644\u064A\u0644\u064A", L"\u6C7A\u52DD\u30CA\u30A4\u30C8"));
    case StadiumWeatherKind::clear:
    default:
        return std::wstring(classic_cutin_pick(
            language, L"Clear", L"\u0635\u0627\u0641\u064A", L"\u5FEB\u6674"));
    }
}

inline ClassicPerfHudView build_classic_perf_hud_view(
    const ClassicHostFoundationRuntime& foundation,
    ClassicLanguage language,
    bool visible,
    std::wstring_view mod_title = {},
    int bgm_duck_pct = 100) {
    ClassicPerfHudView out{};
    if (!visible || !foundation.is_initialized()) {
        return out;
    }
    const bool rtl = is_classic_rtl(language);
    const bool is_gl33 = (foundation.active_backend_kind() == RenderBackendKind::opengl_33_core);
    const auto prof = foundation.profiler_snapshot();
    const auto tel = foundation.current_telemetry_snapshot();

    const unsigned fps_val = static_cast<unsigned>(std::clamp(tel.fps + 0.5, 1.0, 240.0));
    const std::uint64_t total_us = prof.frame_total_us > 0u ? prof.frame_total_us : std::uint64_t{16700u};
    const std::uint64_t ms_tenths = std::max<std::uint64_t>(1u, (total_us + 50u) / 100u);
    const std::wstring ms_str = std::to_wstring(ms_tenths / 10u) + L"." + std::to_wstring(ms_tenths % 10u);
    const std::wstring ms_wrapped = rtl ? (std::wstring(1u, L'\u200e') + ms_str + std::wstring(1u, L'\u200e')) : ms_str;

    out.active = true;
    out.right_to_left = rtl;
    out.is_gl33 = is_gl33;
    out.bgm_duck_pct = std::clamp(bgm_duck_pct, 0, 100);
    out.duck_active = (out.bgm_duck_pct < 98);
    out.p99_frame_us = prof.p99_frame_us;
    out.within_60hz_budget_pct = prof.within_60hz_budget_pct;
    out.tension_scalar = foundation.original_rules_locked() ? 1.0f : foundation.tension_scalar();
    out.tension_active = (!foundation.original_rules_locked() && out.tension_scalar > 1.005f);
    out.backend_badge = is_gl33
        ? std::wstring(classic_cutin_pick(language, L"GL 3.3", L"\u0645\u0633\u0631\u0651\u0639 GL 3.3", L"GL 3.3\u63CF\u753B"))
        : std::wstring(classic_cutin_pick(language, L"SW", L"\u0628\u0631\u0645\u062C\u064A SW", L"\u30BD\u30D5\u30C8SW"));
    out.metrics_line =
        classic_cutin_rtl_num(fps_val, rtl) + L" FPS \u00B7 " + ms_wrapped + L"ms";
    if (prof.sample_count > 0u && prof.p99_frame_us > 0u) {
        const std::uint64_t p99_tenths = std::max<std::uint64_t>(1u, (prof.p99_frame_us + 50u) / 100u);
        const std::wstring p99_str = std::to_wstring(p99_tenths / 10u) + L"." + std::to_wstring(p99_tenths % 10u);
        const std::wstring p99_wrapped = rtl
            ? (std::wstring(1u, L'\u200e') + p99_str + std::wstring(1u, L'\u200e'))
            : p99_str;
        out.metrics_line += L" \u00B7 P99 " + p99_wrapped + L"ms";
        if (prof.within_60hz_budget_pct < 99.5) {
            const unsigned budget_pct = static_cast<unsigned>(
                std::clamp(static_cast<int>(std::lround(prof.within_60hz_budget_pct)), 0, 100));
            out.metrics_line += L" (" + classic_cutin_rtl_num(budget_pct, rtl) + L"%)";
        }
    }
    if (out.tension_active) {
        const unsigned t_hun = static_cast<unsigned>(
            std::clamp(static_cast<int>(std::lround(out.tension_scalar * 100.0f)), 100, 999));
        const unsigned t_dec = t_hun % 100u;
        const std::wstring t_str = std::to_wstring(t_hun / 100u) + L"." +
            (t_dec < 10u ? L"0" : L"") + std::to_wstring(t_dec);
        const std::wstring t_wrapped = rtl
            ? (std::wstring(1u, L'\u200e') + t_str + L"x" + std::wstring(1u, L'\u200e'))
            : (t_str + L"x");
        out.metrics_line += L" \u00B7 " +
            std::wstring(classic_cutin_pick(language, L"Tension ", L"\u062A\u0648\u062A\u0631 ", L"\u7DCA\u5F35 ")) +
            t_wrapped;
    }
    if (out.duck_active) {
        out.metrics_line += L" \u00B7 " +
            std::wstring(classic_cutin_pick(language, L"Duck ", L"\u062E\u0641\u0636 ", L"\u30C0\u30C3\u30AF")) +
            classic_cutin_rtl_num(static_cast<unsigned>(out.bgm_duck_pct), rtl) + L"%";
    }
    (void)mod_title;
    out.context_badge = localized_stadium_weather_label(foundation.ecs().weather_state().kind, language);
    if (!foundation.original_rules_locked() && foundation.ecs().weather_cross_fade().active) {
        const unsigned blend_pct = static_cast<unsigned>(
            std::clamp(static_cast<int>(std::lround(foundation.ecs().weather_blend_pct())), 0, 100));
        if (blend_pct > 0u && blend_pct < 100u) {
            out.context_badge += L" " + classic_cutin_rtl_num(blend_pct, rtl) + L"%";
        }
    }
    return out;
}

template <typename EcsT>
inline int foundation_hd2d_tilt_deg_int(const EcsT& ecs) noexcept {
    if constexpr (foundation_has_hd2d_cam<EcsT>::value) {
        return is_hd2d_camera_active(ecs.hd2d_camera())
            ? static_cast<int>(std::lround(ecs.hd2d_camera().pitch_tilt_deg))
            : 0;
    } else {
        (void)ecs;
        return 0;
    }
}

inline std::wstring build_classic_debug_overlay_primary_line(
    const MatchRuntimeState& state,
    std::wstring_view shader_label,
    std::wstring_view difficulty_badge,
    std::wstring_view mod_pack_id = {}) {
    const auto& session = state.session;
    const auto& field = session.current.field;
    const auto b = match_ball_view(state);
    const std::uint8_t stg = session.experience ? session.experience->opponent_stage : std::uint8_t{0};
    std::wstring out = L"DBG | Ph=" + std::to_wstring(static_cast<unsigned>(session.phase)) +
        L" Seq=" + std::to_wstring(state.last_sequence) +
        L" Clk=" + std::to_wstring(session.current.clock.remaining) +
        L" Ball=(" + std::to_wstring(b.x) + L"," + std::to_wstring(b.y) +
        L") Own=" + std::to_wstring(field.ball_owner) +
        L" Stg=" + std::to_wstring(stg) +
        L" Shd=" + std::wstring(shader_label) +
        L" Diff=" + std::wstring(difficulty_badge);
    if (!mod_pack_id.empty()) {
        out += L" Mod=" + std::wstring(mod_pack_id);
    }
    return out;
}

inline ClassicPitchViewport render_classic_host_sprite_surface(
    ClassicSpritePackRenderer& renderer,
    ClassicRgbaSurface& surface,
    const MatchRuntimeState& state,
    ClassicViewportAspect aspect,
    ClassicCameraMode camera_mode,
    bool rtl_hud,
    bool exact_camera,
    std::uint8_t anim_tick,
    std::uint16_t& smoothed_follow_x_8_8,
    bool& has_smoothed_follow_x,
    ClassicPixelFormat format = ClassicPixelFormat::bgra8888) {
    const std::uint8_t stage = state.session.experience ? state.session.experience->opponent_stage : std::uint8_t{0};
    const std::uint8_t away_id = static_cast<std::uint8_t>((static_cast<unsigned>(stage) + 3u) % classic_team_kit_count);
    renderer.set_team_kits(0u, away_id, away_id == 0u);

    ClassicViewportSpec spec{};
    spec.aspect = aspect;
    spec.camera_mode = camera_mode;
    spec.render_scale = 2;
    spec.rtl_hud = rtl_hud;
    spec.show_radar = false;
    spec.show_shadows = true;

    const std::uint16_t follow_x_8_8 = step_classic_follow_camera_x_8_8(
        smoothed_follow_x_8_8, has_smoothed_follow_x, state, exact_camera);
    prepare_and_render_classic_sprite_surface(
        renderer, surface, state, spec, anim_tick, follow_x_8_8, format);
    return ClassicPitchViewport::create(spec, follow_x_8_8);
}

inline void attach_classic_mod_sprite_companion(
    const std::filesystem::path& mod_path_or_dir,
    std::optional<ClassicSpritePackRenderer>& sprite_renderer,
    std::optional<std::filesystem::path>& sprite_pack_path,
    bool overwrite_reload_path = false) {
    if (mod_path_or_dir.empty()) return;
    std::error_code ec;
    const std::filesystem::path mod_dir =
        std::filesystem::is_directory(mod_path_or_dir, ec) ? mod_path_or_dir : mod_path_or_dir.parent_path();
    const auto companion = resolve_companion_character_assets_path(mod_dir);
    const std::filesystem::path mod_sprite_json =
        mod_dir.empty() ? std::filesystem::path("sprite_pack.json") : (mod_dir / "sprite_pack.json");
    std::error_code sp_ec;
    const auto sp_st = std::filesystem::symlink_status(mod_sprite_json, sp_ec);
    const bool has_mod_sprite_json =
        !sp_ec && sp_st.type() != std::filesystem::file_type::not_found &&
        sp_st.type() != std::filesystem::file_type::symlink &&
        std::filesystem::is_regular_file(sp_st);
    if (!sprite_renderer && companion) {
        sprite_renderer.emplace();
        sprite_renderer->load_manifest_file(*companion);
        sprite_renderer->set_team_kits(0u, 3u, false);
    }
    if (!sprite_pack_path || overwrite_reload_path) {
        if (has_mod_sprite_json) {
            sprite_pack_path = mod_sprite_json;
        } else if (companion) {
            sprite_pack_path = *companion;
        }
    }
}

inline std::string build_classic_host_sprite_pack_self_check_json(
    const ClassicSpritePackRenderer* renderer,
    const MatchRuntimeState& state,
    ClassicViewportAspect aspect = ClassicViewportAspect::aspect_4_3,
    ClassicCameraMode camera_mode = ClassicCameraMode::fit_pitch,
    bool rtl_hud = false) {
    ClassicSpritePackRenderer empty_fallback;
    const ClassicSpritePackRenderer& effective = renderer != nullptr ? *renderer : empty_fallback;
    const ClassicViewportSpec spec{aspect, camera_mode, 1, rtl_hud, false, true};
    const auto report = run_classic_sprite_pack_self_check(effective, state, spec, 10u, "determined", "shot", 64u);
    const auto status = summarize_character_assets_status(renderer);
    return format_classic_sprite_pack_self_check_json(report, status);
}

struct ClassicModPackSelfCheckManifestInfo {
    bool has_mod = false;
    bool has_scripts = false;
    bool has_ruleset = false;
    agy::ModPackManifest manifest{};
    std::string active_shader_preset{"crisp_pixel"};
};

namespace detail_mod_self_check {

inline void append_json_escaped(std::string& out, std::string_view sv) {
    out.push_back('"');
    for (const unsigned char ch : sv) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (ch < 0x20u) {
                static constexpr char kHex[] = "0123456789abcdef";
                out += "\\u00";
                out.push_back(kHex[(ch >> 4u) & 0xFu]);
                out.push_back(kHex[ch & 0xFu]);
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
}

inline std::string hex_u64(std::uint64_t val) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(16u, '0');
    for (std::size_t i = 0u; i < 16u; ++i) {
        out[15u - i] = kHex[val & 0xFu];
        val >>= 4u;
    }
    return out;
}

inline std::uint64_t fnv1a_update(std::uint64_t h, std::string_view sv) noexcept {
    for (const unsigned char b : sv) {
        h ^= static_cast<std::uint64_t>(b);
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace detail_mod_self_check

inline std::string build_classic_host_mod_pack_self_check_json(
    const ClassicModPackSelfCheckManifestInfo& mod_info,
    const ClassicSpritePackRenderer* sprite_renderer,
    const ClassicAudioMixer& audio_mixer,
    const MatchRuntimeState& state,
    ClassicViewportAspect aspect = ClassicViewportAspect::aspect_4_3,
    ClassicCameraMode camera_mode = ClassicCameraMode::fit_pitch,
    bool rtl_hud = false,
    std::size_t audio_probe_frames = 512u) {
    bool manifest_valid = true;
    std::string manifest_error;
    if (mod_info.has_mod) {
        manifest_valid = agy::validate_manifest(mod_info.manifest, manifest_error);
    }

    ClassicSpritePackRenderer empty_fallback;
    const ClassicSpritePackRenderer& effective_spr = sprite_renderer != nullptr ? *sprite_renderer : empty_fallback;
    const ClassicViewportSpec spec{aspect, camera_mode, 1, rtl_hud, false, true};
    const auto sprite_report = run_classic_sprite_pack_self_check(
        effective_spr, state, spec, 10u, "determined", "shot", 64u);
    const auto char_status = summarize_character_assets_status(sprite_renderer);
    const std::string sprite_json = format_classic_sprite_pack_self_check_json(sprite_report, char_status);

    const auto audio_report = run_classic_audio_pack_self_check(audio_mixer, audio_probe_frames);
    const std::string audio_json = format_classic_audio_pack_self_check_json(audio_report);

    const auto presets = list_builtin_classic_shader_presets();
    bool all_builtin_shaders_valid = !presets.empty();
    std::uint64_t shader_digest = 14695981039346656037ULL;
    for (const auto& preset : presets) {
        try {
            validate_classic_shader_preset(preset);
            const auto serialized = serialize_classic_shader_preset_json(preset);
            shader_digest = detail_mod_self_check::fnv1a_update(shader_digest, serialized);
            shader_digest = detail_mod_self_check::fnv1a_update(shader_digest, "\n");
        } catch (...) {
            all_builtin_shaders_valid = false;
        }
    }
    const bool active_shader_known = parse_classic_shader_preset_id(mod_info.active_shader_preset).has_value() ||
        mod_info.active_shader_preset == "custom_external";

    const bool sprite_ok = sprite_report.bgra_rgba_roundtrip_exact &&
        sprite_report.frame_hashes_rgba[0] != 0u &&
        char_status.unresolved_character_asset_count == 0u;
    const bool audio_ok = audio_report.peak_limit_valid &&
        audio_report.deterministic_pcm_match &&
        audio_report.unresolved_cue_count == 0u;
    const bool all_ok = manifest_valid && sprite_ok && audio_ok && all_builtin_shaders_valid;

    std::string out;
    out.reserve(2048u);
    out += "{\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"manifest\":{\"has_mod\":";
    out += (mod_info.has_mod ? "true" : "false");
    out += ",\"valid\":";
    out += (manifest_valid ? "true" : "false");
    out += ",\"pack_id\":";
    detail_mod_self_check::append_json_escaped(out, mod_info.manifest.pack_id);
    out += ",\"version\":";
    detail_mod_self_check::append_json_escaped(
        out, mod_info.has_mod ? mod_info.manifest.version.to_string() : std::string{});
    out += ",\"target_engine_api\":";
    detail_mod_self_check::append_json_escaped(
        out, mod_info.has_mod ? mod_info.manifest.target_engine_api.to_string() : agy::kCurrentEngineApiVersion.to_string());
    out += ",\"has_scripts\":";
    out += (mod_info.has_scripts ? "true" : "false");
    out += ",\"has_ruleset\":";
    out += (mod_info.has_ruleset ? "true" : "false");
    out += ",\"declared_layer_count\":";
    out += std::to_string(mod_info.has_mod ? mod_info.manifest.layers.declared_paths().size() : 0u);
    out += ",\"error\":";
    detail_mod_self_check::append_json_escaped(out, manifest_error);
    out += "},\"sprite_pack\":";
    out += sprite_json;
    out += ",\"audio_pack\":";
    out += audio_json;
    out += ",\"shader_presets\":{\"builtin_count\":";
    out += std::to_string(presets.size());
    out += ",\"all_builtin_valid\":";
    out += (all_builtin_shaders_valid ? "true" : "false");
    out += ",\"active_preset\":";
    detail_mod_self_check::append_json_escaped(out, mod_info.active_shader_preset);
    out += ",\"active_preset_known\":";
    out += (active_shader_known ? "true" : "false");
    out += ",\"builtin_ids\":[";
    for (std::size_t i = 0u; i < presets.size(); ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        detail_mod_self_check::append_json_escaped(out, presets[i].name);
    }
    out += "],\"shader_inventory_digest\":";
    detail_mod_self_check::append_json_escaped(out, detail_mod_self_check::hex_u64(shader_digest));
    out += "}}";
    return out;
}

inline std::wstring build_classic_debug_foundation_suffix(
    const ClassicHostFoundationRuntime& foundation,
    const ClassicSpritePackRenderer* sprite_pack = nullptr,
    const ClassicAudioMixer* audio_mixer = nullptr,
    ClassicCameraMode camera_mode = ClassicCameraMode::fit_pitch,
    std::optional<std::uint16_t> focus_x_8_8 = std::nullopt) {
    std::wstring extra_part;
    if (sprite_pack != nullptr) {
        const auto stel = sprite_pack->reload_telemetry();
        const std::size_t chr_profiles = sprite_pack->character_asset_profile_count();
        const std::size_t char_miss = sprite_pack->unresolved_character_asset_count();
        if (stel.last_loaded_sprite_count > 0u || stel.active_clip_count > 0u ||
            stel.reload_ok_count > 0u || stel.reload_fail_count > 0u ||
            stel.unresolved_clip_frame_count > 0u || chr_profiles > 0u || char_miss > 0u) {
            extra_part +=
                L" Spr=" + std::to_wstring(stel.last_loaded_sprite_count) +
                L"/" + std::to_wstring(stel.active_clip_count) +
                L" Rld=" + std::to_wstring(stel.reload_ok_count) +
                L"/" + std::to_wstring(stel.reload_fail_count);
            if (chr_profiles > 0u) {
                extra_part += L" Chr=" + std::to_wstring(chr_profiles);
            }
            if (stel.unresolved_clip_frame_count > 0u) {
                extra_part += L" ClipMiss=" + std::to_wstring(stel.unresolved_clip_frame_count);
            }
            if (char_miss > 0u) {
                extra_part += L" CharMiss=" + std::to_wstring(char_miss);
            }
            if (stel.reload_fail_count > 0u && !stel.last_reload_error.empty()) {
                constexpr std::size_t kMaxHudErr = 40u;
                const std::string_view err_sv(stel.last_reload_error);
                const std::string_view clipped = err_sv.size() > kMaxHudErr ? err_sv.substr(0u, kMaxHudErr) : err_sv;
                std::wstring werr;
                werr.reserve(clipped.size());
                for (const char ch : clipped) {
                    werr.push_back(static_cast<wchar_t>(static_cast<unsigned char>(ch)));
                }
                extra_part += L" SprErr=" + werr;
            }
        }
    }
    if (audio_mixer != nullptr) {
        if (audio_mixer->is_muted()) {
            extra_part += L" Aud=Mute";
        } else {
            const int bgm_pct = static_cast<int>(std::clamp(static_cast<int>(std::lround(audio_mixer->bgm_volume() * 100.0f)), 0, 100));
            const int sfx_pct = static_cast<int>(std::clamp(static_cast<int>(std::lround(audio_mixer->sfx_volume() * 100.0f)), 0, 100));
            extra_part += L" Aud=B" + std::to_wstring(bgm_pct) + L"/S" + std::to_wstring(sfx_pct);
        }
    }
    const int tilt_deg = (foundation.is_initialized() && !foundation.original_rules_locked())
        ? foundation_hd2d_tilt_deg_int(foundation.ecs())
        : 0;
    if (focus_x_8_8 || camera_mode == ClassicCameraMode::follow_ball || tilt_deg > 0) {
        const unsigned cam_x = focus_x_8_8 ? static_cast<unsigned>(*focus_x_8_8 >> 8u) : 128u;
        extra_part += L" Cam=";
        extra_part += (camera_mode == ClassicCameraMode::follow_ball) ? L"Flw@" : L"Fit@";
        extra_part += std::to_wstring(cam_x);
        if (tilt_deg > 0) {
            extra_part += L"/T" + std::to_wstring(tilt_deg);
        }
    }
    if (!foundation.is_initialized() || foundation.original_rules_locked()) {
        return extra_part;
    }
    const unsigned blend_pct = static_cast<unsigned>(
        std::clamp(static_cast<int>(std::lround(foundation.ecs().weather_blend_pct())), 0, 100));
    const auto btel = foundation.boss_event_dispatcher().telemetry();
    const auto& raw = btel.last_triggered_pitch_zone;
    std::size_t len = 0u;
    while (len < raw.size() && raw[len] != '\0') {
        ++len;
    }
    const std::string zone_s = (len > 0u) ? std::string(raw.data(), len) : std::string("none");
    const auto& layers = foundation.ecs().render_layers();
    return L" WeatherBlend=" + std::to_wstring(blend_pct) + L"% Zone=" +
        std::wstring(zone_s.begin(), zone_s.end()) +
        L" Layers:L" + (layers.lights ? L"1" : L"0") +
        L" P" + (layers.particles ? L"1" : L"0") +
        L" S" + (layers.shockwaves ? L"1" : L"0") +
        L" W" + (layers.weather ? L"1" : L"0") +
        L" G" + (layers.custom_shader ? L"1" : L"0") +
        extra_part;
}

inline bool render_classic_fx_clipped_to_pitch(
    ClassicHostFoundationRuntime& foundation,
    ClassicRgbaSurface& target_surface,
    const ClassicPresentViewport& vp,
    const ClassicShaderPreset& preset,
    ClassicCutInRect pitch_clip) {
    if (!foundation.is_initialized() || target_surface.empty()) {
        return false;
    }
    const int x0 = std::clamp(pitch_clip.x, 0, target_surface.width);
    const int y0 = std::clamp(pitch_clip.y, 0, target_surface.height);
    const int x1 = std::clamp(pitch_clip.right(), x0, target_surface.width);
    const int y1 = std::clamp(pitch_clip.bottom(), y0, target_surface.height);
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    if (x0 == 0 && y0 == 0 && x1 == target_surface.width && y1 == target_surface.height) {
        return foundation.render_fx_and_lighting(target_surface, vp, preset);
    }
    const std::size_t row_bytes = static_cast<std::size_t>(target_surface.width) * 4u;
    const std::size_t stride = static_cast<std::size_t>(target_surface.stride);
    std::vector<std::uint8_t> saved(row_bytes * static_cast<std::size_t>(target_surface.height));
    for (int y = 0; y < target_surface.height; ++y) {
        const std::uint8_t* src_row = target_surface.data() + static_cast<std::size_t>(y) * stride;
        std::copy(src_row, src_row + row_bytes, saved.data() + static_cast<std::size_t>(y) * row_bytes);
    }
    const bool ok = foundation.render_fx_and_lighting(target_surface, vp, preset);
    if (!ok) {
        for (int y = 0; y < target_surface.height; ++y) {
            std::uint8_t* dst_row = target_surface.data() + static_cast<std::size_t>(y) * stride;
            const std::uint8_t* src_row = saved.data() + static_cast<std::size_t>(y) * row_bytes;
            std::copy(src_row, src_row + row_bytes, dst_row);
        }
        return false;
    }
    const std::size_t left_bytes = static_cast<std::size_t>(x0) * 4u;
    const std::size_t right_offset = static_cast<std::size_t>(x1) * 4u;
    const std::size_t right_bytes = static_cast<std::size_t>(target_surface.width - x1) * 4u;
    for (int y = 0; y < target_surface.height; ++y) {
        std::uint8_t* dst_row = target_surface.data() + static_cast<std::size_t>(y) * stride;
        const std::uint8_t* src_row = saved.data() + static_cast<std::size_t>(y) * row_bytes;
        if (y < y0 || y >= y1) {
            std::copy(src_row, src_row + row_bytes, dst_row);
        } else {
            if (left_bytes > 0u) {
                std::copy(src_row, src_row + left_bytes, dst_row);
            }
            if (right_bytes > 0u) {
                std::copy(src_row + right_offset, src_row + right_offset + right_bytes, dst_row + right_offset);
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Sprint 3 Wave A: Scoreboard Goal Flash, PK Tally Dots, Whistle Banner &
// Unified EN / AR(RTL) / JA Bottom Toolbar Layout
// ---------------------------------------------------------------------------

enum class ClassicPkTallyState : std::uint8_t {
    pending = 0,
    scored = 1,
    missed = 2
};

inline wchar_t classic_pk_dot_glyph(ClassicPkTallyState state) noexcept {
    switch (state) {
    case ClassicPkTallyState::scored:
        return L'\u25CF'; // ●
    case ClassicPkTallyState::missed:
        return L'\u2715'; // ✕
    case ClassicPkTallyState::pending:
    default:
        return L'\u25CB'; // ○
    }
}

inline char classic_pk_dot_ascii(ClassicPkTallyState state) noexcept {
    switch (state) {
    case ClassicPkTallyState::scored:
        return 'O';
    case ClassicPkTallyState::missed:
        return 'X';
    case ClassicPkTallyState::pending:
    default:
        return 'o';
    }
}

struct ClassicScoreboardGoalFlashView {
    bool active = false;
    bool right_to_left = false;
    std::uint8_t pulse_phase = 0u;
    bool home_scored = true;
    std::wstring flash_badge{};
    std::wstring scorer_ribbon{};
};

struct ClassicScoreboardFlashLayout {
    ClassicCutInRect badge_rect{};
    ClassicCutInRect shimmer_left{};
    ClassicCutInRect shimmer_right{};
    ClassicCutInRect ribbon_rect{};
};

inline ClassicScoreboardFlashLayout compute_classic_scoreboard_flash_layout(
    int score_x,
    int score_y,
    int score_w,
    int score_h,
    int header_bottom_y) noexcept {
    ClassicScoreboardFlashLayout out{};
    const int badge_w = std::clamp(score_w - 32, 108, 136);
    out.badge_rect = ClassicCutInRect{
        score_x + (score_w - badge_w) / 2,
        std::max(2, score_y - 21),
        badge_w,
        18};
    out.shimmer_left = ClassicCutInRect{
        score_x - 14,
        score_y + 4,
        8,
        std::max(12, score_h - 8)};
    out.shimmer_right = ClassicCutInRect{
        score_x + score_w + 6,
        score_y + 4,
        8,
        std::max(12, score_h - 8)};
    const int ribbon_w = 248;
    out.ribbon_rect = ClassicCutInRect{
        score_x + (score_w - ribbon_w) / 2,
        header_bottom_y + 4,
        ribbon_w,
        22};
    return out;
}

inline ClassicScoreboardGoalFlashView build_classic_scoreboard_goal_flash(
    const MatchRuntimeState& state,
    bool active,
    std::uint8_t pulse_phase,
    ClassicLanguage language,
    const ClassicNameBankOverride* name_overrides = nullptr) {
    ClassicScoreboardGoalFlashView out{};
    if (!active) {
        return out;
    }
    const bool rtl = is_classic_rtl(language);
    const auto& field = state.session.current.field;
    const std::uint8_t slot = (field.ball_owner < 22u && field.ball_owner != 0u && field.ball_owner != 11u)
        ? field.ball_owner
        : std::uint8_t{10u};
    const bool home_scored = (slot < 11u);
    const auto& player = field.roster[slot];
    const unsigned shirt = (slot == 0u || slot == 11u) ? 1u : (slot < 11u ? unsigned(slot) : unsigned(slot - 10u));
    const std::wstring scorer_name = (player.type != 0u)
        ? classic_player_type_name(player.type, language, name_overrides)
        : classic_player_slot_text(slot, language);

    out.active = true;
    out.right_to_left = rtl;
    out.pulse_phase = static_cast<std::uint8_t>(pulse_phase & 1u);
    out.home_scored = home_scored;
    out.flash_badge = std::wstring(classic_cutin_pick(
        language,
        L"GOAL!!",
        L"\u0647\u062F\u0641!!",
        L"\u30B4\u30FC\u30EB\uFF01\uFF01"));
    const std::wstring tag_prefix = home_scored
        ? std::wstring(classic_cutin_pick(language, L"HOME", L"\u0641\u0631\u064A\u0642\u0643", L"\u81EA"))
        : std::wstring(classic_cutin_pick(language, L"AWAY", L"\u0627\u0644\u062E\u0635\u0645", L"\u6575"));
    out.scorer_ribbon = tag_prefix + L" #" + classic_cutin_rtl_num(shirt, rtl) + L" " + scorer_name;
    return out;
}

enum class ClassicWhistleBannerKind : std::uint8_t {
    halftime = 0,
    extra_time = 1,
    full_time = 2,
    shootout = 3
};

struct ClassicWhistleBannerLayout {
    ClassicCutInRect card{};
    ClassicCutInRect accent_stripe{};
    ClassicCutInRect title_rect{};
    ClassicCutInRect whistle_pill{};
    ClassicCutInRect score_plaque{};
    ClassicCutInRect stamina_bar_rect{};
    ClassicCutInRect detail_rect{};
    ClassicCutInRect stats_strip_rect{};
    ClassicCutInRect hint_rect{};
};

inline ClassicWhistleBannerLayout compute_classic_whistle_banner_layout(
    int pitch_x,
    int pitch_y,
    int pitch_w,
    bool rtl) noexcept {
    ClassicWhistleBannerLayout out{};
    out.card = ClassicCutInRect{pitch_x + 24, pitch_y + 14, std::max(320, pitch_w - 48), 182};
    out.accent_stripe = ClassicCutInRect{out.card.x + 6, out.card.y + 6, out.card.w - 12, 4};
    constexpr int pill_w = 138;
    constexpr int pad = 12;
    const int header_y = out.card.y + 14;
    out.whistle_pill = ClassicCutInRect{
        rtl ? (out.card.x + pad) : (out.card.right() - pad - pill_w),
        header_y,
        pill_w,
        22};
    out.title_rect = ClassicCutInRect{
        rtl ? (out.whistle_pill.right() + 10) : (out.card.x + pad),
        header_y - 1,
        std::max(120, out.card.w - pad * 2 - pill_w - 10),
        24};
    const int plaque_w = std::min(184, out.card.w - 40);
    out.score_plaque = ClassicCutInRect{
        out.card.x + (out.card.w - plaque_w) / 2,
        out.card.y + 44,
        plaque_w,
        28};
    const int bar_w = std::min(280, out.card.w - 40);
    out.stamina_bar_rect = ClassicCutInRect{
        out.card.x + (out.card.w - bar_w) / 2,
        out.card.y + 77,
        bar_w,
        6};
    out.detail_rect = ClassicCutInRect{
        out.card.x + 16,
        out.card.y + 89,
        out.card.w - 32,
        20};
    out.stats_strip_rect = ClassicCutInRect{
        out.card.x + 16,
        out.card.y + 114,
        out.card.w - 32,
        28};
    out.hint_rect = ClassicCutInRect{
        out.card.x + 16,
        out.card.y + 150,
        out.card.w - 32,
        22};
    return out;
}

inline std::wstring localized_whistle_banner_badge(
    ClassicWhistleBannerKind kind,
    ClassicLanguage language) {
    switch (kind) {
    case ClassicWhistleBannerKind::shootout:
        return std::wstring(classic_cutin_pick(
            language, L"PK SHOOTOUT", L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D", L"PK\u6C7A\u7740"));
    case ClassicWhistleBannerKind::full_time:
        return std::wstring(classic_cutin_pick(
            language, L"FT WHISTLE", L"\u0635\u0627\u0641\u0631\u0629 \u0627\u0644\u0646\u0647\u0627\u064A\u0629", L"\u8A66\u5408\u7D42\u4E86\u7B1B"));
    case ClassicWhistleBannerKind::extra_time:
        return std::wstring(classic_cutin_pick(
            language, L"ET WHISTLE", L"\u0635\u0627\u0641\u0631\u0629 \u0627\u0644\u0625\u0636\u0627\u0641\u064A", L"\u5EF6\u9577\u30DB\u30A4\u30C3\u30B9\u30EB"));
    case ClassicWhistleBannerKind::halftime:
    default:
        return std::wstring(classic_cutin_pick(
            language, L"HT WHISTLE", L"\u0635\u0627\u0641\u0631\u0629 \u0627\u0644\u0634\u0648\u0637", L"\u524D\u534A\u7D42\u4E86\u7B1B"));
    }
}

struct ClassicFooterToolbarPill {
    std::wstring key_text{};
    std::wstring action_text{};
    std::wstring full_text{};
    bool highlight_muted = false;
    bool highlight_hud = false;
};

struct ClassicFooterToolbarView {
    bool right_to_left = false;
    bool audio_muted = false;
    bool perf_hud_active = false;
    std::wstring stage_badge{};
    std::array<ClassicFooterToolbarPill, 7> pills{};
};

struct ClassicFooterToolbarLayout {
    ClassicCutInRect bar_rect{};
    ClassicCutInRect stage_rect{};
    std::array<ClassicCutInRect, 7> pill_rects{};
};

inline ClassicFooterToolbarLayout compute_classic_footer_toolbar_layout(
    int bar_x,
    int bar_y,
    int bar_w,
    int bar_h,
    bool rtl) noexcept {
    ClassicFooterToolbarLayout out{};
    out.bar_rect = ClassicCutInRect{bar_x, bar_y, bar_w, bar_h};
    constexpr int pad_x = 6;
    constexpr int pad_y = 3;
    constexpr int gap = 4;
    const int stage_w = std::clamp((bar_w * 15) / 100, 120, 168);
    const int inner_h = std::max(14, bar_h - pad_y * 2);
    const int inner_y = bar_y + pad_y;
    const int pills_avail = std::max(140, bar_w - pad_x * 2 - stage_w - gap * 7);
    const int pill_w = pills_avail / 7;

    if (rtl) {
        const int pills_total_w = pill_w * 7 + gap * 6;
        const int stage_x = bar_x + bar_w - pad_x - stage_w;
        out.stage_rect = ClassicCutInRect{stage_x, inner_y, stage_w, inner_h};
        const int pills_start_x = stage_x - gap - pills_total_w;
        for (std::size_t col = 0u; col < 7u; ++col) {
            const int px = pills_start_x + static_cast<int>(col) * (pill_w + gap);
            out.pill_rects[col] = ClassicCutInRect{px, inner_y, pill_w, inner_h};
        }
    } else {
        out.stage_rect = ClassicCutInRect{bar_x + pad_x, inner_y, stage_w, inner_h};
        const int pills_start_x = out.stage_rect.right() + gap;
        for (std::size_t col = 0u; col < 7u; ++col) {
            const int px = pills_start_x + static_cast<int>(col) * (pill_w + gap);
            out.pill_rects[col] = ClassicCutInRect{px, inner_y, pill_w, inner_h};
        }
    }
    return out;
}

inline ClassicFooterToolbarView build_classic_footer_toolbar(
    ClassicLanguage language,
    std::wstring_view stage_badge,
    std::wstring_view tactics_key,
    bool muted,
    bool perf_hud_active) {
    ClassicFooterToolbarView out{};
    const bool rtl = is_classic_rtl(language);
    out.right_to_left = rtl;
    out.audio_muted = muted;
    out.perf_hud_active = perf_hud_active;
    out.stage_badge = std::wstring(stage_badge);

    const std::wstring_view mute_lbl = muted
        ? classic_cutin_pick(language, L"Unmute", L"\u0625\u0644\u063A\u0627\u0621 \u0627\u0644\u0643\u062A\u0645", L"\u97F3\u518D\u958B")
        : classic_cutin_pick(language, L"Mute", L"\u0643\u062A\u0645", L"\u6D88\u97F3");
    const std::wstring_view hud_lbl = perf_hud_active
        ? classic_cutin_pick(language, L"HUD On", L"\u0627\u0644\u0623\u062F\u0627\u0621 HUD", L"HUD\u8868\u793A")
        : classic_cutin_pick(language, L"HUD", L"\u0623\u062F\u0627\u0621 HUD", L"HUD\u8A08\u6E2C");

    const std::array<std::pair<std::wstring, std::wstring_view>, 7> items{{
        {L"F1", classic_cutin_pick(language, L"Controls", L"\u0627\u0644\u062A\u062D\u0643\u0645", L"\u64CD\u4F5C")},
        {L"F2", classic_cutin_pick(language, L"Lang", L"\u0627\u0644\u0644\u063A\u0629", L"\u8A00\u8A9E")},
        {L"F6", classic_cutin_pick(language, L"Shader", L"\u0627\u0644\u0645\u0638\u0647\u0631", L"\u63CF\u753B")},
        {std::wstring(tactics_key), classic_cutin_pick(language, L"Tactics", L"\u0627\u0644\u062E\u0637\u0637", L"\u4F5C\u6226")},
        {L"M", mute_lbl},
        {L"F11", classic_cutin_pick(language, L"Replay", L"\u0627\u0644\u0625\u0639\u0627\u062F\u0629", L"\u30EA\u30D7\u30EC\u30A4")},
        {L"Shift+F10", hud_lbl},
    }};

    for (std::size_t col = 0u; col < 7u; ++col) {
        const std::size_t src = rtl ? (6u - col) : col;
        auto& pill = out.pills[col];
        pill.key_text = items[src].first;
        pill.action_text = std::wstring(items[src].second);
        pill.highlight_muted = muted && (src == 4u);
        pill.highlight_hud = perf_hud_active && (src == 6u);
        pill.full_text = rtl
            ? (pill.action_text + L" \u202A" + pill.key_text + L"\u202C")
            : (pill.key_text + L" " + pill.action_text);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Sprint 3 Wave B: Clamped Camera Shake & Mod-Pack Showcase GLSL Auto-Attach
// ---------------------------------------------------------------------------

struct ClassicFoundationCameraShake {
    int offset_x = 0;
    int offset_y = 0;
};

struct ClassicCameraFraming {
    int offset_x = 0;
    int offset_y = 0;
    float zoom_scale = 1.0f;
    int pan_x = 0;
    int pan_y = 0;
    bool camera_override_active = false;
};

inline ClassicCameraFraming compute_classic_foundation_camera_framing(
    const ClassicHostFoundationRuntime& foundation,
    bool render_check_active) noexcept {
    if (!foundation.is_initialized() ||
        foundation.original_rules_locked() ||
        render_check_active) {
        return {};
    }
    const int sx = static_cast<int>(std::lround(foundation.camera_shake_x()));
    const int sy = static_cast<int>(std::lround(foundation.camera_shake_y()));
    const bool override_active = foundation.has_camera_override();
    const float zoom = override_active
        ? std::clamp(foundation.camera_zoom_bias(), 0.85f, 1.50f)
        : std::clamp(foundation.camera_zoom_bias(), 1.0f, 1.12f);
    const int px = override_active
        ? std::clamp(static_cast<int>(std::lround(foundation.camera_pan_x())), -64, 64)
        : 0;
    const int py = override_active
        ? std::clamp(static_cast<int>(std::lround(foundation.camera_pan_y())), -64, 64)
        : 0;
    return ClassicCameraFraming{
        std::clamp(sx, -6, 6),
        std::clamp(sy, -6, 6),
        zoom,
        px,
        py,
        override_active};
}

inline ClassicFoundationCameraShake compute_classic_foundation_camera_shake(
    const ClassicHostFoundationRuntime& foundation,
    bool render_check_active) noexcept {
    const auto f = compute_classic_foundation_camera_framing(foundation, render_check_active);
    return ClassicFoundationCameraShake{f.offset_x, f.offset_y};
}

inline ClassicCutInRect compute_classic_zoomed_pitch_rect(
    ClassicCutInRect pitch_rect,
    float zoom_scale) noexcept {
    const float clamped = std::clamp(zoom_scale, 1.0f, 1.12f);
    if (clamped <= 1.0005f) {
        return pitch_rect;
    }
    const int zoomed_w = static_cast<int>(std::lround(static_cast<float>(pitch_rect.w) * clamped));
    const int zoomed_h = static_cast<int>(std::lround(static_cast<float>(pitch_rect.h) * clamped));
    return ClassicCutInRect{
        pitch_rect.x - (zoomed_w - pitch_rect.w) / 2,
        pitch_rect.y - (zoomed_h - pitch_rect.h) / 2,
        zoomed_w,
        zoomed_h};
}

inline ClassicCutInRect compute_classic_zoomed_pitch_rect(
    ClassicCutInRect pitch_rect,
    const ClassicCameraFraming& framing) noexcept {
    const float clamped_zoom = framing.camera_override_active
        ? std::clamp(framing.zoom_scale, 0.85f, 1.50f)
        : std::clamp(framing.zoom_scale, 1.0f, 1.12f);
    const int px = framing.camera_override_active ? std::clamp(framing.pan_x, -64, 64) : 0;
    const int py = framing.camera_override_active ? std::clamp(framing.pan_y, -64, 64) : 0;
    if (std::fabs(clamped_zoom - 1.0f) <= 0.0005f && px == 0 && py == 0) {
        return pitch_rect;
    }
    const int zoomed_w = std::max(1, static_cast<int>(std::lround(static_cast<float>(pitch_rect.w) * clamped_zoom)));
    const int zoomed_h = std::max(1, static_cast<int>(std::lround(static_cast<float>(pitch_rect.h) * clamped_zoom)));
    return ClassicCutInRect{
        pitch_rect.x - (zoomed_w - pitch_rect.w) / 2 + px,
        pitch_rect.y - (zoomed_h - pitch_rect.h) / 2 + py,
        zoomed_w,
        zoomed_h};
}

enum class ClassicReplayFxPinKind : std::uint8_t {
    goal_or_boss = 0,
    weather_or_glsl = 1
};

struct ClassicReplayFxPin {
    double ratio = 0.0;
    ClassicReplayFxPinKind kind = ClassicReplayFxPinKind::goal_or_boss;
    std::uint8_t reason_mask = 0u;
};

inline std::vector<ClassicReplayFxPin> build_classic_replay_fx_pins(
    const ClassicHostFoundationRuntime& foundation,
    bool replay_theater_active) {
    std::vector<ClassicReplayFxPin> pins;
    if (!replay_theater_active || !foundation.is_initialized() || foundation.original_rules_locked()) {
        return pins;
    }
    std::array<ReplayFxKeyframe, kReplayFxKeyframeCapacity> buffer{};
    const std::size_t count = foundation.replay_fx_recorder().copy_keyframes(buffer.data(), buffer.size());
    if (count == 0u) {
        return pins;
    }
    float max_pct = 0.0f;
    std::uint64_t min_seq = buffer[0].step_sequence;
    std::uint64_t max_seq = buffer[0].step_sequence;
    for (std::size_t i = 0u; i < count; ++i) {
        max_pct = std::max(max_pct, buffer[i].period_progress_pct());
        min_seq = std::min(min_seq, buffer[i].step_sequence);
        max_seq = std::max(max_seq, buffer[i].step_sequence);
    }
    pins.reserve(count);
    for (std::size_t i = 0u; i < count; ++i) {
        const ReplayFxKeyframe& kf = buffer[i];
        const bool is_goal_or_boss =
            (kf.reason_mask & (kReplayFxReasonBossMoment | kReplayFxReasonMajorSimEvent)) != 0u;
        const bool is_weather_or_glsl =
            (kf.reason_mask & (kReplayFxReasonWeatherChange | kReplayFxReasonCustomGlslReload)) != 0u;
        if (!is_goal_or_boss && !is_weather_or_glsl) {
            continue;
        }
        double ratio = 0.0;
        if (max_pct > 0.001f) {
            ratio = std::clamp(static_cast<double>(kf.period_progress_pct()) / 100.0, 0.0, 1.0);
        } else if (max_seq > min_seq) {
            ratio = std::clamp(
                static_cast<double>(kf.step_sequence - min_seq) / static_cast<double>(max_seq - min_seq),
                0.0,
                1.0);
        } else if (count > 1u) {
            ratio = static_cast<double>(i) / static_cast<double>(count - 1u);
        }
        pins.push_back(ClassicReplayFxPin{
            ratio,
            is_goal_or_boss ? ClassicReplayFxPinKind::goal_or_boss : ClassicReplayFxPinKind::weather_or_glsl,
            kf.reason_mask});
    }
    return pins;
}

inline float compute_classic_lighting_progress_pct(const MatchRuntimeState& state) noexcept {
    const float rem = static_cast<float>(state.session.current.clock.remaining);
    const float denom = rem > 180.0f ? 210.0f : 180.0f;
    return std::clamp(((denom - rem) / denom) * 100.0f, 0.0f, 100.0f);
}

inline void sync_classic_lighting_schedule_from_state(
    ClassicHostFoundationRuntime& foundation,
    const MatchRuntimeState& state,
    bool allow_rebirth_fx) noexcept {
    if (!foundation.is_initialized() || !allow_rebirth_fx || foundation.original_rules_locked()) {
        return;
    }
    foundation.ecs().apply_lighting_schedule_progress(
        compute_classic_lighting_progress_pct(state), true);
}

struct ClassicKitShaderSwatchView {
    bool right_to_left = false;
    bool custom_glsl_active = false;
    bool has_custom_kit_override = false;
    ClassicRgbaColor home_primary{0x4C, 0x9D, 0xE3, 0xFF};
    ClassicRgbaColor home_secondary{0xF5, 0xF7, 0xEB, 0xFF};
    ClassicRgbaColor away_primary{0xE5, 0x59, 0x55, 0xFF};
    ClassicRgbaColor away_secondary{0xFA, 0xCE, 0x5F, 0xFF};
    std::wstring kit_label{};
    std::wstring shader_badge{};
};

inline ClassicKitShaderSwatchView build_classic_kit_shader_swatch_view(
    const ClassicHostFoundationRuntime& foundation,
    const ClassicSpritePackRenderer* sprites,
    std::uint8_t away_team_id,
    std::wstring_view fallback_shader_label,
    ClassicLanguage language) {
    ClassicKitShaderSwatchView out{};
    const bool rtl = is_classic_rtl(language);
    out.right_to_left = rtl;

    const std::uint8_t away_id = static_cast<std::uint8_t>(away_team_id % classic_team_kit_count);
    const bool away_alt = (away_id == 0u);
    const ClassicTeamKit def_home = default_team_kit(0u, false);
    const ClassicTeamKit def_away = default_team_kit(away_id, away_alt);
    const ClassicTeamKit hkit = sprites ? sprites->team_kit(0u, false) : def_home;
    const ClassicTeamKit akit = sprites ? sprites->team_kit(away_id, away_alt) : def_away;

    out.home_primary = hkit.jersey_primary;
    out.home_secondary = hkit.jersey_secondary;
    out.away_primary = akit.jersey_primary;
    out.away_secondary = akit.jersey_secondary;
    out.has_custom_kit_override =
        (hkit.jersey_primary.r != def_home.jersey_primary.r ||
         hkit.jersey_primary.g != def_home.jersey_primary.g ||
         hkit.jersey_primary.b != def_home.jersey_primary.b ||
         hkit.jersey_secondary.r != def_home.jersey_secondary.r ||
         hkit.jersey_secondary.g != def_home.jersey_secondary.g ||
         hkit.jersey_secondary.b != def_home.jersey_secondary.b ||
         akit.jersey_primary.r != def_away.jersey_primary.r ||
         akit.jersey_primary.g != def_away.jersey_primary.g ||
         akit.jersey_primary.b != def_away.jersey_primary.b);

    out.kit_label = out.has_custom_kit_override
        ? std::wstring(classic_cutin_pick(language, L"Custom Kit", L"\u0637\u0642\u0645 \u0645\u062E\u0635\u0635", L"\u30AB\u30B9\u30BF\u30E0"))
        : std::wstring(classic_cutin_pick(language, L"Kits", L"\u0627\u0644\u0623\u0637\u0642\u0645", L"\u30E6\u30CB"));

    std::string glsl_rel{};
    if (foundation.is_initialized() && !foundation.original_rules_locked()) {
        if (foundation.custom_shader_status().active && !foundation.custom_shader_status().path.empty()) {
            out.custom_glsl_active = true;
            glsl_rel = foundation.custom_shader_status().path;
        } else if (const auto snap = foundation.active_mod_snapshot();
                   snap && snap->custom_glsl_source.has_value() && !snap->custom_glsl_relative_path.empty()) {
            out.custom_glsl_active = true;
            glsl_rel = snap->custom_glsl_relative_path;
        }
    }
    if (out.custom_glsl_active) {
        const std::size_t slash = glsl_rel.find_last_of("/\\");
        const std::string base_name = (slash == std::string::npos) ? glsl_rel : glsl_rel.substr(slash + 1u);
        const std::wstring wname = classic_story_utf8_to_wide(base_name);
        out.shader_badge = std::wstring(classic_cutin_pick(
            language, L"GLSL \u00B7 ", L"\u0645\u0638\u0644\u0651\u0644 \u00B7 ", L"\u63CF\u753B \u00B7 ")) + wname;
    } else {
        out.shader_badge = std::wstring(fallback_shader_label);
    }
    return out;
}

inline std::optional<std::filesystem::path> classic_mod_pack_showcase_glsl_path(
    const std::filesystem::path& path_or_dir) {
    std::error_code ec;
    const std::filesystem::path pack_root = std::filesystem::is_directory(path_or_dir, ec)
        ? path_or_dir
        : path_or_dir.parent_path();
    if (pack_root.empty()) {
        return std::nullopt;
    }
    const std::filesystem::path candidate = pack_root / "shaders" / "night_stadium_bloom.glsl";
    if (!std::filesystem::is_regular_file(candidate, ec)) {
        return std::nullopt;
    }
    const std::filesystem::path canon_root = std::filesystem::weakly_canonical(pack_root, ec);
    const std::filesystem::path canon_file = std::filesystem::weakly_canonical(candidate, ec);
    if (ec) {
        return std::nullopt;
    }
    const std::string root_s = canon_root.generic_u8string();
    const std::string file_s = canon_file.generic_u8string();
    if (file_s.size() <= root_s.size() || file_s.compare(0u, root_s.size(), root_s) != 0) {
        return std::nullopt;
    }
    return canon_file;
}

inline std::string classic_json_escape_string(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8u);
    out.push_back('"');
    for (const char ch : text) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(ch) >= 0x20u) {
                out.push_back(ch);
            }
            break;
        }
    }
    out.push_back('"');
    return out;
}

inline bool attach_classic_mod_pack_with_showcase_glsl(
    ClassicHostFoundationRuntime& foundation,
    const std::filesystem::path& path_or_dir,
    std::string& out_error,
    std::uint64_t now_ms = 0u) {
    if (!foundation.attach_mod_pack(path_or_dir, out_error, now_ms)) {
        return false;
    }
    if (foundation.original_rules_locked() ||
        foundation.custom_shader_status().active ||
        foundation.supervisory_bridge() == nullptr) {
        return true;
    }
    if (const auto glsl_path = classic_mod_pack_showcase_glsl_path(path_or_dir)) {
        const std::string rpc =
            std::string("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_custom_shader\",\"params\":{\"path\":") +
            classic_json_escape_string(glsl_path->generic_u8string()) +
            "}}";
        (void)foundation.supervisory_bridge()->process_json_rpc_line(rpc);
        (void)foundation.poll_supervisory();
    }
    return true;
}

struct ClassicActiveTeamKits {
    ClassicTeamKit home{};
    ClassicTeamKit away{};
};

inline ClassicActiveTeamKits resolve_classic_active_team_kits(
    const std::optional<ClassicSpritePackRenderer>& sprite_renderer,
    const MatchRuntimeState& state) {
    const std::uint8_t stage = state.session.experience
        ? state.session.experience->opponent_stage
        : std::uint8_t{0u};
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stage) + 3u) % classic_team_kit_count);
    ClassicActiveTeamKits kits{};
    if (sprite_renderer.has_value()) {
        kits.home = sprite_renderer->team_kit(0u, false);
        kits.away = sprite_renderer->team_kit(away_id, away_id == 0u);
    } else {
        kits.home = default_team_kit(0u, false);
        kits.away = default_team_kit(away_id, away_id == 0u);
    }
    return kits;
}

inline bool classic_rgba_is_light(ClassicRgbaColor c) noexcept {
    const unsigned luma = (static_cast<unsigned>(c.r) * 299u +
                           static_cast<unsigned>(c.g) * 587u +
                           static_cast<unsigned>(c.b) * 114u) / 1000u;
    return luma >= 150u;
}

struct ClassicFormationLink {
    std::size_t from_index = 0u;
    std::size_t to_index = 0u;
    bool spine_link = false;
};

template <typename MarkerContainer>
inline std::vector<ClassicFormationLink> build_classic_tactics_formation_links(
    const MarkerContainer& markers) {
    std::vector<ClassicFormationLink> links;
    if (markers.size() < 2u) {
        return links;
    }
    std::vector<std::vector<std::size_t>> tiers;
    for (std::size_t i = 0u; i < markers.size(); ++i) {
        const float nx = markers[i].nx;
        std::size_t found = tiers.size();
        for (std::size_t t = 0u; t < tiers.size(); ++t) {
            const std::size_t rep = tiers[t].front();
            if (std::fabs(markers[rep].nx - nx) < 0.06f) {
                found = t;
                break;
            }
        }
        if (found == tiers.size()) {
            tiers.push_back({i});
        } else {
            tiers[found].push_back(i);
        }
    }
    for (auto& tier : tiers) {
        std::sort(tier.begin(), tier.end(), [&](std::size_t a, std::size_t b) {
            return markers[a].ny < markers[b].ny;
        });
        for (std::size_t k = 1u; k < tier.size(); ++k) {
            links.push_back(ClassicFormationLink{tier[k - 1u], tier[k], false});
        }
    }
    for (std::size_t t = 1u; t < tiers.size(); ++t) {
        const auto& prev_t = tiers[t - 1u];
        const auto& cur_t = tiers[t];
        links.push_back(ClassicFormationLink{
            prev_t[prev_t.size() / 2u], cur_t[cur_t.size() / 2u], true});
    }
    return links;
}

struct ClassicAudioSettingsMixerDecor {
    bool right_to_left = false;
    bool muted = false;
    bool pack_override = false;
    bool duck_active = false;
    std::uint8_t bgm_pct = 100u;
    std::uint8_t sfx_pct = 100u;
    std::uint8_t duck_level_pct = 100u;
    std::wstring engine_badge{};
    std::wstring duck_badge{};
};

inline std::wstring localized_classic_bgm_track_label(
    ClassicChiptuneBgmTrack track,
    ClassicLanguage lang) {
    switch (track) {
    case ClassicChiptuneBgmTrack::play_first_half:
        return std::wstring(classic_cutin_pick(
            lang, L"1st Half", L"\u0627\u0644\u0634\u0648\u0637 1", L"\u524D\u534A"));
    case ClassicChiptuneBgmTrack::second_half:
        return std::wstring(classic_cutin_pick(
            lang, L"2nd Half", L"\u0627\u0644\u0634\u0648\u0637 2", L"\u5F8C\u534A"));
    case ClassicChiptuneBgmTrack::halftime:
        return std::wstring(classic_cutin_pick(
            lang, L"Halftime", L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629", L"\u30CF\u30FC\u30D5"));
    case ClassicChiptuneBgmTrack::et_pk:
        return std::wstring(classic_cutin_pick(
            lang, L"ET / PK", L"\u0625\u0636\u0627\u0641\u064A/\u062C\u0632\u0627\u0621", L"\u5EF6\u9577/PK"));
    case ClassicChiptuneBgmTrack::boss_overdrive:
        return std::wstring(classic_cutin_pick(
            lang, L"Boss Overdrive", L"\u0627\u0646\u062F\u0641\u0627\u0639 \u0627\u0644\u0632\u0639\u064A\u0645", L"\u30DC\u30B9\u899A\u9192"));
    case ClassicChiptuneBgmTrack::victory:
        return std::wstring(classic_cutin_pick(
            lang, L"Victory", L"\u0641\u0648\u0632", L"\u52DD\u5229"));
    case ClassicChiptuneBgmTrack::defeat:
        return std::wstring(classic_cutin_pick(
            lang, L"Full-Time", L"\u0646\u0647\u0627\u064A\u0629", L"\u8A66\u5408\u7D42\u4E86"));
    case ClassicChiptuneBgmTrack::none:
    default:
        return std::wstring(classic_cutin_pick(
            lang, L"Standby", L"\u062C\u0627\u0647\u0632", L"\u5F85\u6A5F"));
    }
}

inline ClassicAudioSettingsMixerDecor build_classic_audio_settings_mixer_decor(
    const ClassicAudioMixer& mixer,
    const ClassicHostAudioEngine& host_audio,
    ClassicLanguage lang) {
    ClassicAudioSettingsMixerDecor out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.muted = mixer.is_muted();
    out.bgm_pct = static_cast<std::uint8_t>(std::clamp<int>(
        static_cast<int>(mixer.bgm_volume() * 100.0f + 0.5f), 0, 100));
    out.sfx_pct = static_cast<std::uint8_t>(std::clamp<int>(
        static_cast<int>(mixer.sfx_volume() * 100.0f + 0.5f), 0, 100));
    const int duck_pct = std::clamp(classic_audio_duck_pct(host_audio), 0, 100);
    out.duck_level_pct = static_cast<std::uint8_t>(duck_pct);
    out.duck_active = host_audio.is_bgm_duck_active() || (duck_pct < 99);

    const auto pack_info = mixer.loaded_pack_info();
    const auto track_lbl = localized_classic_bgm_track_label(host_audio.synth().current_bgm_track(), lang);
    if (pack_info && !pack_info->pack_name.empty()) {
        out.pack_override = true;
        std::wstring pname{};
        for (const unsigned char ch : pack_info->pack_name) {
            pname.push_back(ch >= 32u && ch < 127u ? static_cast<wchar_t>(ch) : L'?');
        }
        const std::wstring wrapped = rtl ? (L"\u202A" + pname + L"\u202C") : pname;
        out.engine_badge = std::wstring(classic_cutin_pick(
            lang, L"WAV Pack: ", L"\u062D\u0632\u0645\u0629 \u0635\u0648\u062A: ", L"WAV\u30D1\u30C3\u30AF: ")) +
            wrapped + L" \u00B7 " + track_lbl;
    } else {
        out.pack_override = false;
        out.engine_badge = std::wstring(classic_cutin_pick(
            lang,
            L"4-Ch NES Synth \u00B7 ",
            L"\u0645\u0648\u0644\u0651\u062F \u0635\u0648\u062A \u0631\u0628\u0627\u0639\u064A \u00B7 ",
            L"4ch\u30B7\u30F3\u30BB \u00B7 ")) + track_lbl;
    }

    const std::wstring duck_num = classic_cutin_rtl_num(static_cast<std::uint64_t>(duck_pct), rtl) + L"%";
    if (out.duck_active) {
        out.duck_badge = std::wstring(classic_cutin_pick(
            lang, L"Duck ", L"\u062E\u0641\u0636 ", L"\u30C0\u30C3\u30AF ")) + duck_num;
    } else {
        out.duck_badge = std::wstring(classic_cutin_pick(
            lang, L"Full ", L"\u0643\u0627\u0645\u0644 ", L"\u901A\u5E38 ")) + duck_num;
    }
    return out;
}

struct ClassicSaveBrowserHeaderStats {
    std::size_t occupied_count = 0u;
    std::size_t corrupted_count = 0u;
    std::wstring summary_pill{};
};

template <typename SlotArray>
inline ClassicSaveBrowserHeaderStats build_classic_save_browser_header_stats(
    const SlotArray& slots,
    ClassicLanguage lang) {
    ClassicSaveBrowserHeaderStats out{};
    const bool rtl = is_classic_rtl(lang);
    for (const auto& s : slots) {
        if (s.occupied) {
            ++out.occupied_count;
            if (s.has_match_file && !s.loadable) {
                ++out.corrupted_count;
            }
        }
    }
    const std::wstring ratio = rtl
        ? (L"\u202A" + std::to_wstring(out.occupied_count) + L"/" + std::to_wstring(slots.size()) + L"\u202C")
        : (std::to_wstring(out.occupied_count) + L"/" + std::to_wstring(slots.size()));
    out.summary_pill = ratio + L" " + std::wstring(classic_cutin_pick(
        lang, L"Used", L"\u0645\u062D\u0641\u0648\u0638", L"\u4F7F\u7528"));
    if (out.corrupted_count > 0u) {
        const std::wstring err_n = classic_cutin_rtl_num(static_cast<std::uint64_t>(out.corrupted_count), rtl);
        out.summary_pill += L" \u00B7 " + err_n + L" " + std::wstring(classic_cutin_pick(
            lang, L"Err", L"\u062A\u0627\u0644\u0641", L"\u7834\u640D"));
    }
    return out;
}

inline std::uint8_t classic_save_slot_campaign_progress_pct(
    bool occupied,
    bool has_error,
    std::uint8_t match_stage) noexcept {
    if (!occupied || has_error) {
        return 0u;
    }
    const unsigned stg1 = static_cast<unsigned>(std::min<std::uint8_t>(match_stage, 33u)) + 1u;
    return static_cast<std::uint8_t>(std::min<unsigned>(100u, (stg1 * 100u) / 34u));
}

inline int compute_classic_carrier_halo_ticker_y(
    int pitch_y,
    int pitch_h,
    int ticker_h,
    bool top_busy,
    bool has_boss_banner,
    int bottom_margin = 64) noexcept {
    if (top_busy) {
        return pitch_y + pitch_h - ticker_h - bottom_margin;
    }
    // BOSS MOMENT banner sits at pitch_y + 10 (height 52 -> bottom pitch_y + 62);
    // pitch_y + 82 guarantees a clean 20px vertical gap (+16px over legacy +66).
    return has_boss_banner ? (pitch_y + 82) : (pitch_y + 10);
}

struct ClassicWhistleStatsStripView {
    bool right_to_left = false;
    std::uint8_t display_left_stamina_pct = 50u;
    std::uint8_t display_left_score_pct = 50u;
    std::uint16_t home_avg_stamina = 0u;
    std::uint16_t away_avg_stamina = 0u;
    std::wstring shots_pill{};
    std::wstring passes_pill{};
    std::wstring stamina_pill{};
};

inline void compute_classic_team_avg_stamina(
    const MatchRuntimeState& state,
    std::uint16_t& out_home_avg,
    std::uint16_t& out_away_avg) noexcept {
    std::uint32_t h_sum = 0u, a_sum = 0u;
    for (std::size_t i = 0u; i < 11u; ++i) {
        h_sum += state.session.current.field.roster[i].stamina;
        a_sum += state.session.current.field.roster[11u + i].stamina;
    }
    out_home_avg = static_cast<std::uint16_t>(h_sum / 11u);
    out_away_avg = static_cast<std::uint16_t>(a_sum / 11u);
}

inline ClassicWhistleStatsStripView build_classic_whistle_stats_strip(
    const MatchRuntimeState& state,
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    std::uint16_t home_shots,
    std::uint16_t away_shots,
    std::uint16_t home_passes_ok,
    std::uint16_t away_passes_ok,
    ClassicLanguage lang) {
    ClassicWhistleStatsStripView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    compute_classic_team_avg_stamina(state, out.home_avg_stamina, out.away_avg_stamina);

    const std::uint32_t stam_total =
        static_cast<std::uint32_t>(out.home_avg_stamina) +
        static_cast<std::uint32_t>(out.away_avg_stamina);
    const std::uint8_t home_stam_pct = stam_total > 0u
        ? static_cast<std::uint8_t>(std::clamp<std::uint32_t>(
              (static_cast<std::uint32_t>(out.home_avg_stamina) * 100u + stam_total / 2u) / stam_total, 15u, 85u))
        : 50u;
    const std::uint32_t score_total =
        static_cast<std::uint32_t>(home_goals) + static_cast<std::uint32_t>(away_goals);
    const std::uint8_t home_score_pct = score_total > 0u
        ? static_cast<std::uint8_t>(std::clamp<std::uint32_t>(
              (static_cast<std::uint32_t>(home_goals) * 100u + score_total / 2u) / score_total, 15u, 85u))
        : 50u;

    out.display_left_stamina_pct = rtl ? static_cast<std::uint8_t>(100u - home_stam_pct) : home_stam_pct;
    out.display_left_score_pct = rtl ? static_cast<std::uint8_t>(100u - home_score_pct) : home_score_pct;

    const auto fmt_pair = [rtl](std::uint64_t lval, std::uint64_t rval) -> std::wstring {
        const std::wstring raw = std::to_wstring(rtl ? rval : lval) + L" : " + std::to_wstring(rtl ? lval : rval);
        return rtl ? (L"\u202A" + raw + L"\u202C") : raw;
    };
    out.shots_pill = std::wstring(classic_cutin_pick(
        lang, L"Shots ", L"\u062A\u0633\u062F\u064A\u062F ", L"\u30B7\u30E5\u30FC\u30C8 ")) +
        fmt_pair(home_shots, away_shots);
    out.passes_pill = std::wstring(classic_cutin_pick(
        lang, L"Passes ", L"\u062A\u0645\u0631\u064A\u0631 ", L"\u30D1\u30B9 ")) +
        fmt_pair(home_passes_ok, away_passes_ok);
    out.stamina_pill = std::wstring(classic_cutin_pick(
        lang, L"Stamina ", L"\u0644\u064A\u0627\u0642\u0629 ", L"\u30AC\u30C3\u30C4 ")) +
        fmt_pair(out.home_avg_stamina, out.away_avg_stamina);
    return out;
}

struct ClassicResultOutcomeView {
    bool right_to_left = false;
    bool home_win = false;
    bool away_win = false;
    bool campaign_complete = false;
    std::uint8_t display_left_score_pct = 50u;
    std::wstring outcome_badge{};
    std::wstring cta_badge{};
};

inline ClassicResultOutcomeView build_classic_result_outcome_view(
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    bool campaign_complete,
    bool decided_by_pk,
    std::uint8_t pk_home,
    std::uint8_t pk_away,
    ClassicLanguage lang) {
    ClassicResultOutcomeView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.campaign_complete = campaign_complete;

    if (decided_by_pk) {
        out.home_win = (pk_home > pk_away);
        out.away_win = (pk_away > pk_home);
    } else {
        out.home_win = (home_goals > away_goals);
        out.away_win = (away_goals > home_goals);
    }

    const std::uint32_t total = static_cast<std::uint32_t>(home_goals) + static_cast<std::uint32_t>(away_goals);
    const std::uint8_t home_pct = total > 0u
        ? static_cast<std::uint8_t>(std::clamp<std::uint32_t>(
              (static_cast<std::uint32_t>(home_goals) * 100u + total / 2u) / total, 15u, 85u))
        : 50u;
    out.display_left_score_pct = rtl ? static_cast<std::uint8_t>(100u - home_pct) : home_pct;

    if (campaign_complete && out.home_win) {
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang, L"CHAMPION TROPHY", L"\u0643\u0623\u0633 \u0627\u0644\u0628\u0637\u0648\u0644\u0629", L"\u5927\u4F1A\u512A\u52DD"));
    } else if (out.home_win) {
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang,
            decided_by_pk ? L"PK VICTORY" : L"HOME VICTORY",
            decided_by_pk ? L"\u0641\u0648\u0632 \u0628\u0627\u0644\u062A\u0631\u062C\u064A\u062D" : L"\u0641\u0648\u0632 \u0641\u0631\u064A\u0642\u0643",
            decided_by_pk ? L"PK\u52DD\u5229" : L"\u52DD\u5229"));
    } else if (out.away_win) {
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang, L"RIVAL WIN", L"\u0641\u0648\u0632 \u0627\u0644\u062E\u0635\u0645", L"\u6557\u6226"));
    } else {
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang, L"DRAW", L"\u062A\u0639\u0627\u062F\u0644", L"\u5F15\u304D\u5206\u3051"));
    }

    if (campaign_complete) {
        out.cta_badge = std::wstring(classic_cutin_pick(
            lang, L"FINALE COMPLETE", L"\u062E\u062A\u0627\u0645 \u0627\u0644\u0628\u0637\u0648\u0644\u0629", L"\u30A8\u30F3\u30C7\u30A3\u30F3\u30B0"));
    } else if (out.home_win) {
        out.cta_badge = std::wstring(classic_cutin_pick(
            lang, L"ADVANCE STAGE", L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 \u0627\u0644\u062A\u0627\u0644\u064A\u0629", L"\u6B21\u30B9\u30C6\u30FC\u30B8\u3078"));
    } else {
        out.cta_badge = std::wstring(classic_cutin_pick(
            lang, L"REMATCH READY", L"\u0625\u0639\u0627\u062F\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629", L"\u518D\u6226\u6E96\u5099"));
    }
    return out;
}

inline std::uint8_t classic_stage_competition_tier(std::uint8_t stage0) noexcept {
    if (stage0 <= 5u) return 0u;
    if (stage0 <= 12u) return 1u;
    if (stage0 <= 18u) return 2u;
    if (stage0 <= 25u) return 3u;
    return 4u;
}

inline ClassicActiveTeamKits resolve_classic_stage_team_kits(
    const std::optional<ClassicSpritePackRenderer>& sprite_renderer,
    std::uint8_t stage0) {
    const std::uint8_t clamped = std::min<std::uint8_t>(stage0, 33u);
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(clamped) + 3u) % classic_team_kit_count);
    ClassicActiveTeamKits kits{};
    if (sprite_renderer.has_value()) {
        kits.home = sprite_renderer->team_kit(0u, false);
        kits.away = sprite_renderer->team_kit(away_id, away_id == 0u);
    } else {
        kits.home = default_team_kit(0u, false);
        kits.away = default_team_kit(away_id, away_id == 0u);
    }
    return kits;
}

struct ClassicCampaignStageSelectView {
    bool right_to_left = false;
    std::uint8_t selected_stage0 = 0u;
    std::uint8_t tier_index = 0u;
    std::uint8_t progress_pct = 3u;
    bool unlocked = true;
    bool completed = false;
    ClassicTeamKit home_kit{};
    ClassicTeamKit rival_kit{};
    std::wstring tier_badge{};
    std::wstring status_badge{};
};

inline ClassicCampaignStageSelectView build_classic_campaign_stage_select_view(
    std::uint8_t selected_stage0,
    std::uint8_t highest_unlocked0,
    std::uint8_t current_campaign_stage0,
    const std::optional<ClassicSpritePackRenderer>& sprite_renderer,
    ClassicLanguage lang) {
    ClassicCampaignStageSelectView out{};
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t stg0 = std::min<std::uint8_t>(selected_stage0, 33u);
    out.right_to_left = rtl;
    out.selected_stage0 = stg0;
    out.tier_index = classic_stage_competition_tier(stg0);
    out.progress_pct = static_cast<std::uint8_t>(std::min<unsigned>(
        100u, (static_cast<unsigned>(stg0) + 1u) * 100u / 34u));
    out.completed = (stg0 < current_campaign_stage0);
    out.unlocked = (stg0 <= std::max(highest_unlocked0, current_campaign_stage0));

    const auto kits = resolve_classic_stage_team_kits(sprite_renderer, stg0);
    out.home_kit = kits.home;
    out.rival_kit = kits.away;

    switch (out.tier_index) {
    case 0u:
        out.tier_badge = std::wstring(classic_cutin_pick(
            lang, L"Rio Cup", L"\u0643\u0623\u0633 \u0631\u064A\u0648", L"\u30EA\u30AA\u30AB\u30C3\u30D7"));
        break;
    case 1u:
        out.tier_badge = std::wstring(classic_cutin_pick(
            lang, L"High School", L"\u0627\u0644\u0645\u062F\u0627\u0631\u0633", L"\u9AD8\u6821\u9078\u624B\u6A29"));
        break;
    case 2u:
        out.tier_badge = std::wstring(classic_cutin_pick(
            lang, L"Europe", L"\u062C\u0648\u0644\u0629 \u0623\u0648\u0631\u0648\u0628\u0627", L"\u30E8\u30FC\u30ED\u30C3\u30D1"));
        break;
    case 3u:
        out.tier_badge = std::wstring(classic_cutin_pick(
            lang, L"World Youth", L"\u0634\u0628\u0627\u0628 \u0627\u0644\u0639\u0627\u0644\u0645", L"\u30EF\u30FC\u30EB\u30C9"));
        break;
    case 4u:
    default:
        out.tier_badge = std::wstring(classic_cutin_pick(
            lang, L"Finals", L"\u0627\u0644\u0646\u0647\u0627\u0626\u064A\u0627\u062A", L"\u6C7A\u52DD\u30C8\u30FC\u30CA\u30E1\u30F3\u30C8"));
        break;
    }

    if (out.completed) {
        out.status_badge = std::wstring(classic_cutin_pick(
            lang, L"\u2713 CLEARED", L"\u2713 \u0645\u0643\u062A\u0645\u0644", L"\u2713 \u30AF\u30EA\u30A2"));
    } else if (out.unlocked) {
        out.status_badge = std::wstring(classic_cutin_pick(
            lang, L"OPEN", L"\u0645\u062A\u0627\u062D", L"\u958B\u653E"));
    } else {
        out.status_badge = std::wstring(classic_cutin_pick(
            lang, L"LOCKED", L"\u0645\u0642\u0641\u0644", L"\u30ED\u30C3\u30AF"));
    }
    return out;
}

struct ClassicRivalIntroDecorView {
    bool right_to_left = false;
    std::uint8_t stage0 = 0u;
    ClassicTeamKit home_kit{};
    ClassicTeamKit rival_kit{};
    std::wstring kit_vs_label{};
    std::wstring special_move_badge{};
    std::wstring tactical_hint{};
};

inline ClassicRivalIntroDecorView build_classic_rival_intro_decor_view(
    std::uint8_t stage0,
    const std::optional<ClassicSpritePackRenderer>& sprite_renderer,
    ClassicLanguage lang) {
    ClassicRivalIntroDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t clamped = std::min<std::uint8_t>(stage0, 33u);
    out.right_to_left = rtl;
    out.stage0 = clamped;
    const auto kits = resolve_classic_stage_team_kits(sprite_renderer, clamped);
    out.home_kit = kits.home;
    out.rival_kit = kits.away;

    out.kit_vs_label = std::wstring(classic_cutin_pick(
        lang,
        L"Home vs Rival Kit",
        L"\u0637\u0642\u0645 \u0641\u0631\u064A\u0642\u0643 \u0636\u062F \u0627\u0644\u062E\u0635\u0645",
        L"\u30E6\u30CB\u30D5\u30A9\u30FC\u30E0\u5BFE\u6BD4"));

    const unsigned move_ord = static_cast<unsigned>(clamped % 3u) + 1u;
    const std::wstring move_name = classic_special_move_label(move_ord, lang);
    out.special_move_badge = std::wstring(classic_cutin_pick(
        lang,
        L"Rival Ace Move: ",
        L"\u062D\u0631\u0643\u0629 \u0646\u062C\u0645 \u0627\u0644\u062E\u0635\u0645: ",
        L"\u6CE8\u76EE\u5FC5\u6BBA\u6280: ")) + move_name;

    const std::uint8_t tier = classic_stage_competition_tier(clamped);
    switch (tier) {
    case 0u:
    case 1u:
        out.tactical_hint = std::wstring(classic_cutin_pick(
            lang,
            L"Tactic: Control midfield & conserve guts for special shots",
            L"\u0627\u0644\u062E\u0637\u0629: \u0633\u064A\u0637\u0631 \u0639\u0644\u0649 \u0627\u0644\u0648\u0633\u0637 \u0648\u0627\u062D\u0641\u0638 \u0627\u0644\u0644\u064A\u0627\u0642\u0629 \u0644\u0644\u062A\u0633\u062F\u064A\u062F",
            L"\u6226\u8853: \u4E2D\u76E4\u3092\u5236\u3057\u30AC\u30C3\u30C4\u3092\u6E29\u5B58"));
        break;
    case 2u:
        out.tactical_hint = std::wstring(classic_cutin_pick(
            lang,
            L"Tactic: Guard wings against rapid 1-2 counter rushes",
            L"\u0627\u0644\u062E\u0637\u0629: \u0623\u063A\u0644\u0642 \u0627\u0644\u0623\u0637\u0631\u0627\u0641 \u0623\u0645\u0627\u0645 \u0627\u0644\u0645\u0631\u062A\u062F\u0627\u062A \u0627\u0644\u0633\u0631\u064A\u0639\u0629",
            L"\u6226\u8853: \u30B5\u30A4\u30C9\u7A81\u7834\u3068\u30EF\u30F3\u30C4\u30FC\u306B\u8B66\u6212"));
        break;
    case 3u:
    case 4u:
    default:
        out.tactical_hint = std::wstring(classic_cutin_pick(
            lang,
            L"Tactic: High keeper stats — chain specials inside the box",
            L"\u0627\u0644\u062E\u0637\u0629: \u062D\u0627\u0631\u0633 \u0642\u0648\u064A — \u0633\u062F\u0651\u062F \u0627\u0644\u0645\u0647\u0627\u0631\u0627\u062A \u062F\u0627\u062E\u0644 \u0627\u0644\u0645\u0646\u0637\u0642\u0629",
            L"\u6226\u8853: \u5F37\u6575GK\u2014\u30DA\u30CA\u30EB\u30C6\u30A3\u5185\u304B\u3089\u5FC5\u6BBA\u9023\u6483"));
        break;
    }
    return out;
}

inline std::wstring compact_classic_mod_pill_label(std::wstring_view raw_title) {
    while (!raw_title.empty() && raw_title.front() == L' ') {
        raw_title.remove_prefix(1u);
    }
    while (!raw_title.empty() && raw_title.back() == L' ') {
        raw_title.remove_suffix(1u);
    }
    constexpr std::size_t kMaxModPillChars = 12u;
    if (raw_title.size() <= kMaxModPillChars) {
        return std::wstring(raw_title);
    }
    for (std::size_t pos = kMaxModPillChars; pos >= 3u; --pos) {
        const wchar_t ch = raw_title[pos];
        if (ch == L' ' || ch == L'-' || ch == L'\u30FB' || ch == L'/') {
            std::wstring_view head = raw_title.substr(0u, pos);
            while (!head.empty() && (head.back() == L' ' || head.back() == L'-' ||
                                     head.back() == L'\u30FB' || head.back() == L'/')) {
                head.remove_suffix(1u);
            }
            if (!head.empty()) {
                return std::wstring(head);
            }
        }
    }
    return std::wstring(raw_title.substr(0u, kMaxModPillChars));
}

struct ClassicReplayTransportPill {
    std::wstring key_label{};
    std::wstring action_label{};
    bool highlighted = false;
};

struct ClassicReplayTheaterHudDecorView {
    bool right_to_left = false;
    bool playing = false;
    std::uint32_t current_step = 0u;
    std::uint32_t total_steps = 0u;
    std::uint8_t progress_pct = 0u;
    std::size_t fx_pin_count = 0u;
    std::wstring step_counter_badge{};
    std::wstring fx_pin_badge{};
    std::array<ClassicReplayTransportPill, 4> transport_pills{};
};

inline ClassicReplayTheaterHudDecorView build_classic_replay_theater_hud_decor_view(
    std::uint32_t current_frame_zero_based,
    std::uint32_t total_frames,
    std::uint8_t progress_pct,
    bool playing,
    const ClassicHostFoundationRuntime& foundation,
    bool original_locked,
    ClassicLanguage lang) {
    ClassicReplayTheaterHudDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    const auto ltr_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    out.right_to_left = rtl;
    out.playing = playing;
    out.total_steps = total_frames;
    out.current_step = total_frames > 0u
        ? std::min<std::uint32_t>(current_frame_zero_based + 1u, total_frames)
        : 0u;
    out.progress_pct = progress_pct;

    const std::wstring ratio_str =
        std::to_wstring(out.current_step) + L"/" + std::to_wstring(out.total_steps);
    const std::wstring pct_str = std::to_wstring(out.progress_pct) + L"%";
    out.step_counter_badge = std::wstring(classic_cutin_pick(
        lang,
        L"Step ",
        L"\u062E\u0637\u0648\u0629 ",
        L"\u30B9\u30C6\u30C3\u30D7 ")) +
        ltr_wrap(ratio_str) + L" \u00B7 " + ltr_wrap(pct_str);

    if (!original_locked) {
        out.fx_pin_count = build_classic_replay_fx_pins(foundation, true).size();
        if (out.fx_pin_count > 0u) {
            const std::wstring fx_num = ltr_wrap(L"F11 \u00D7" + std::to_wstring(out.fx_pin_count));
            out.fx_pin_badge = std::wstring(classic_cutin_pick(
                lang,
                L"FX ",
                L"\u0645\u0624\u062B\u0631\u0627\u062A ",
                L"\u6F14\u51FA ")) + fx_num;
        }
    }

    out.transport_pills = {{
        {ltr_wrap(L"Space"),
         std::wstring(classic_cutin_pick(
             lang,
             playing ? L"Pause" : L"Play",
             playing ? L"\u0625\u064A\u0642\u0627\u0641" : L"\u062A\u0634\u063A\u064A\u0644",
             playing ? L"\u4E00\u6642\u505C\u6B62" : L"\u518D\u751F")),
         true},
        {ltr_wrap(L"\u2190/\u2192"),
         std::wstring(classic_cutin_pick(
             lang,
             L"Step",
             L"\u062E\u0637\u0648\u0629",
             L"\u30B3\u30DE\u9001\u308A")),
         false},
        {ltr_wrap(L"Home/LB"),
         std::wstring(classic_cutin_pick(
             lang,
             L"Rewind",
             L"\u062A\u0631\u062C\u064A\u0639",
             L"\u5DFB\u623B\u3057")),
         false},
        {ltr_wrap(L"Tab/E/Esc"),
         std::wstring(classic_cutin_pick(
             lang,
             L"Speed \u00B7 Exit",
             L"\u0627\u0644\u0633\u0631\u0639\u0629 \u00B7 \u062E\u0631\u0648\u062C",
             L"\u901F\u5EA6 \u00B7 \u9589\u3058\u308B")),
         false},
    }};
    if (rtl) {
        std::reverse(out.transport_pills.begin(), out.transport_pills.end());
    }
    return out;
}

enum class ClassicPasswordModalTone : std::uint8_t {
    neutral = 0,
    valid = 1,
    invalid = 2
};

struct ClassicPasswordModalDecorView {
    bool right_to_left = false;
    std::array<std::wstring, 3> group_labels{};
    std::wstring stage_preview_badge{};
};

inline ClassicPasswordModalDecorView build_classic_password_modal_decor_view(
    ClassicPasswordModalTone tone,
    std::size_t filled_count,
    bool has_provider,
    std::optional<std::uint8_t> target_stage0,
    ClassicLanguage lang) {
    ClassicPasswordModalDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    const auto ltr_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    out.right_to_left = rtl;
    out.group_labels = {{
        ltr_wrap(L"01-06"),
        ltr_wrap(L"07-12"),
        ltr_wrap(L"13-18"),
    }};

    if (tone == ClassicPasswordModalTone::valid && target_stage0 && *target_stage0 < 34u) {
        const std::wstring stg_num =
            std::to_wstring(static_cast<unsigned>(*target_stage0) + 1u) + L"/34";
        out.stage_preview_badge = std::wstring(classic_cutin_pick(
            lang,
            L"Valid Stage ",
            L"\u0635\u0627\u0644\u062D\u0629: \u0627\u0644\u0645\u0631\u062D\u0644\u0629 ",
            L"\u6709\u52B9: \u30B9\u30C6\u30FC\u30B8 ")) + ltr_wrap(stg_num);
    } else if (tone == ClassicPasswordModalTone::invalid) {
        out.stage_preview_badge = std::wstring(classic_cutin_pick(
            lang,
            L"Check Symbols (0-63)",
            L"\u062A\u062D\u0642\u0642 \u0645\u0646 \u0627\u0644\u0631\u0645\u0648\u0632",
            L"\u8A18\u53F7\u78BA\u8A8D (0-63)"));
    } else if (filled_count < 18u) {
        out.stage_preview_badge = std::wstring(classic_cutin_pick(
            lang,
            L"Target: 18 Tokens",
            L"\u0627\u0644\u0647\u062F\u0641: \u202A18\u202C \u0631\u0645\u0632\u0627\u064B",
            L"\u30C8\u30FC\u30AF\u30F3 18\u6587\u5B57"));
    } else if (has_provider) {
        out.stage_preview_badge = std::wstring(classic_cutin_pick(
            lang,
            L"Ready to Verify",
            L"\u062C\u0627\u0647\u0632 \u0644\u0644\u062A\u062D\u0642\u0642",
            L"\u7167\u5408\u6E96\u5099\u5B8C\u4E86"));
    } else {
        out.stage_preview_badge = std::wstring(classic_cutin_pick(
            lang,
            L"CMJPWD01 Needed",
            L"\u064A\u0644\u0632\u0645 \u0645\u0644\u0641 CMJPWD01",
            L"CMJPWD01 \u672A\u8A2D\u5B9A"));
    }
    return out;
}

struct ClassicModBrowserAudioSummaryView {
    bool right_to_left = false;
    bool has_wav_pack = false;
    bool original_locked = false;
    bool custom_shader_active = false;
    std::size_t wav_cue_count = 0u;
    std::wstring audio_source_badge{};
    std::wstring active_shader_badge{};
};

inline std::wstring classic_shader_filename_stem_wide(std::string_view shader_path) {
    if (shader_path.empty()) {
        return {};
    }
    const std::filesystem::path p = std::filesystem::u8path(std::string(shader_path));
    std::string stem = p.stem().generic_u8string();
    if (stem.empty()) {
        stem = p.filename().generic_u8string();
    }
    return classic_story_utf8_to_wide(stem);
}

inline ClassicModBrowserAudioSummaryView build_classic_mod_browser_audio_summary_view(
    const ClassicAudioMixer& mixer,
    const ClassicHostFoundationRuntime& foundation,
    ClassicLanguage lang) {
    ClassicModBrowserAudioSummaryView out{};
    const bool rtl = is_classic_rtl(lang);
    const auto ltr_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    out.right_to_left = rtl;
    out.original_locked = foundation.original_rules_locked();

    const auto pack_info = mixer.loaded_pack_info();
    out.has_wav_pack = pack_info.has_value();
    if (pack_info) {
        out.wav_cue_count = pack_info->overridden_cues.size();
        const std::wstring cue_s = ltr_wrap(std::to_wstring(out.wav_cue_count));
        out.audio_source_badge = std::wstring(classic_cutin_pick(
            lang,
            L"Audio: WAV Pack (",
            L"\u0627\u0644\u0635\u0648\u062A: \u062D\u0632\u0645\u0629 WAV (",
            L"\u97F3\u58F0: WAV\u30D1\u30C3\u30AF (")) +
            cue_s +
            std::wstring(classic_cutin_pick(
                lang,
                L" cues)",
                L" \u0645\u0642\u0627\u0637\u0639)",
                L"\u66F2)"));
    } else {
        out.audio_source_badge = std::wstring(classic_cutin_pick(
            lang,
            L"Audio: 4-Ch NES Synth",
            L"\u0627\u0644\u0635\u0648\u062A: \u0645\u0648\u0644\u0651\u062F NES \u202A4\u202C \u0642\u0646\u0648\u0627\u062A",
            L"\u97F3\u58F0: 4ch NES\u30B7\u30F3\u30BB"));
    }

    const auto& sstat = foundation.custom_shader_status();
    std::string active_glsl_path{};
    if (!out.original_locked && foundation.is_initialized()) {
        if (sstat.active && !sstat.path.empty()) {
            out.custom_shader_active = true;
            active_glsl_path = sstat.path;
        } else if (const auto snap = foundation.active_mod_snapshot();
                   snap && snap->custom_glsl_source.has_value() && !snap->custom_glsl_relative_path.empty()) {
            out.custom_shader_active = true;
            active_glsl_path = snap->custom_glsl_relative_path;
        }
    }
    if (out.original_locked) {
        out.active_shader_badge = std::wstring(classic_cutin_pick(
            lang,
            L"GLSL: Locked (Original)",
            L"\u0627\u0644\u0645\u0638\u0647\u0631: \u0645\u0642\u0641\u0644 (\u0623\u0635\u0644\u064A)",
            L"\u30B7\u30A7\u30FC\u30C0\u30FC: \u539F\u4F5C\u56FA\u5B9A"));
    } else if (out.custom_shader_active) {
        const std::wstring stem = ltr_wrap(classic_shader_filename_stem_wide(active_glsl_path));
        out.active_shader_badge = std::wstring(classic_cutin_pick(
            lang,
            L"GLSL: ",
            L"\u0645\u0638\u0644\u0651\u0644: ",
            L"\u30B7\u30A7\u30FC\u30C0\u30FC: ")) + stem;
    } else {
        out.active_shader_badge = std::wstring(classic_cutin_pick(
            lang,
            L"GLSL: Built-in Preset",
            L"\u0627\u0644\u0645\u0638\u0647\u0631: \u0642\u064A\u0627\u0633\u064A",
            L"\u30B7\u30A7\u30FC\u30C0\u30FC: \u6A19\u6E96"));
    }
    return out;
}

struct ClassicModPackCardInspectDecor {
    std::size_t validated_shader_count = 0u;
    bool has_audio_pack = false;
    std::wstring shader_count_badge{};
    std::wstring audio_badge{};
};

inline ClassicModPackCardInspectDecor build_classic_mod_pack_card_inspect_decor(
    const std::filesystem::path& pack_dir,
    ClassicLanguage lang) {
    ClassicModPackCardInspectDecor out{};
    const bool rtl = is_classic_rtl(lang);
    const auto ltr_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    if (pack_dir.empty()) {
        return out;
    }
    std::error_code ec;
    out.has_audio_pack =
        std::filesystem::is_regular_file(pack_dir / "audio_pack.json", ec) ||
        std::filesystem::is_regular_file(pack_dir / "audio" / "audio_pack.json", ec);
    if (out.has_audio_pack) {
        out.audio_badge = std::wstring(classic_cutin_pick(
            lang,
            L"WAV Audio",
            L"\u0635\u0648\u062A WAV",
            L"WAV\u97F3\u58F0"));
    }
    for (const auto& sh : discover_validated_mod_shaders(pack_dir)) {
        if (sh.valid) {
            ++out.validated_shader_count;
        }
    }
    if (out.validated_shader_count > 0u) {
        const std::wstring cnt_s = ltr_wrap(std::to_wstring(out.validated_shader_count));
        switch (lang) {
        case ClassicLanguage::arabic:
            out.shader_count_badge = cnt_s + L" " +
                (out.validated_shader_count == 1u ? L"\u0645\u0638\u0644\u0651\u0644" : L"\u0645\u0638\u0644\u0651\u0644\u0627\u062A");
            break;
        case ClassicLanguage::japanese:
            out.shader_count_badge = cnt_s + L"\u30B7\u30A7\u30FC\u30C0\u30FC";
            break;
        case ClassicLanguage::english:
        default:
            out.shader_count_badge = cnt_s +
                (out.validated_shader_count == 1u ? L" Shader" : L" Shaders");
            break;
        }
    }
    return out;
}

struct ClassicModShaderCycleResult {
    bool switched = false;
    bool suppressed_original = false;
    std::string shader_name{};
    std::wstring toast_label{};
    std::vector<std::string> available_shaders{};
};

inline std::vector<std::string> collect_sorted_valid_mod_shader_names(
    const std::filesystem::path& pack_root) {
    std::vector<std::string> names;
    if (pack_root.empty()) {
        return names;
    }
    for (const auto& entry : discover_validated_mod_shaders(pack_root)) {
        if (entry.valid && !entry.name.empty()) {
            names.push_back(entry.name);
        }
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

inline std::wstring format_classic_custom_shader_toast(
    std::string_view shader_name,
    ClassicLanguage lang) {
    const bool rtl = is_classic_rtl(lang);
    const std::wstring stem = classic_shader_filename_stem_wide(shader_name);
    const std::wstring shown = rtl ? (L"\u202A" + stem + L"\u202C") : stem;
    return std::wstring(classic_cutin_pick(
        lang,
        L"Shader: ",
        L"\u0627\u0644\u0645\u0638\u0644\u0651\u0644: ",
        L"\u63CF\u753B: ")) + shown;
}

inline ClassicModShaderCycleResult apply_classic_mod_custom_shader_by_name(
    ClassicHostFoundationRuntime& foundation,
    const std::filesystem::path& pack_root,
    std::string_view shader_name,
    ClassicLanguage lang) {
    ClassicModShaderCycleResult out{};
    if (!foundation.is_initialized()) {
        return out;
    }
    if (foundation.original_rules_locked()) {
        out.suppressed_original = true;
        return out;
    }
    out.available_shaders = collect_sorted_valid_mod_shader_names(pack_root);
    if (out.available_shaders.empty() || foundation.supervisory_bridge() == nullptr) {
        return out;
    }
    std::string_view req_stem = shader_name;
    if (req_stem.size() > 5u && req_stem.compare(req_stem.size() - 5u, 5u, ".glsl") == 0) {
        req_stem.remove_suffix(5u);
    }
    const auto it = std::find_if(
        out.available_shaders.begin(),
        out.available_shaders.end(),
        [req_stem](const std::string& candidate) {
            std::string_view cs = candidate;
            if (cs.size() > 5u && cs.compare(cs.size() - 5u, 5u, ".glsl") == 0) {
                cs.remove_suffix(5u);
            }
            return cs == req_stem;
        });
    if (it == out.available_shaders.end()) {
        return out;
    }
    const std::string rpc =
        std::string("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":") +
        classic_json_escape_string(*it) +
        "}}";
    const std::string reply = foundation.supervisory_bridge()->process_json_rpc_line(rpc);
    (void)foundation.poll_supervisory();
    if (reply.find("\"error\"") != std::string::npos || !foundation.custom_shader_status().active) {
        return out;
    }
    out.switched = true;
    out.shader_name = *it;
    out.toast_label = format_classic_custom_shader_toast(out.shader_name, lang);
    return out;
}

inline ClassicModShaderCycleResult cycle_classic_mod_custom_shader(
    ClassicHostFoundationRuntime& foundation,
    const std::filesystem::path& pack_root,
    ClassicLanguage lang) {
    ClassicModShaderCycleResult out{};
    if (!foundation.is_initialized()) {
        return out;
    }
    if (foundation.original_rules_locked()) {
        out.suppressed_original = true;
        return out;
    }
    out.available_shaders = collect_sorted_valid_mod_shader_names(pack_root);
    if (out.available_shaders.empty() || foundation.supervisory_bridge() == nullptr) {
        return out;
    }
    std::string active_stem;
    if (foundation.custom_shader_status().active && !foundation.custom_shader_status().path.empty()) {
        active_stem = std::filesystem::u8path(foundation.custom_shader_status().path).stem().generic_u8string();
    }
    std::size_t next_idx = 0u;
    for (std::size_t i = 0u; i < out.available_shaders.size(); ++i) {
        std::string_view cs = out.available_shaders[i];
        if (cs.size() > 5u && cs.compare(cs.size() - 5u, 5u, ".glsl") == 0) {
            cs.remove_suffix(5u);
        }
        if (cs == active_stem) {
            next_idx = (i + 1u) % out.available_shaders.size();
            break;
        }
    }
    return apply_classic_mod_custom_shader_by_name(
        foundation, pack_root, out.available_shaders[next_idx], lang);
}

enum class ClassicF1SectionTone : std::uint8_t {
    field_menu = 0,
    match_hud = 1,
    rebirth_debug = 2
};

struct ClassicF1KeycapEntry {
    std::wstring keycap{};
    std::wstring action{};
    bool highlighted = false;
};

struct ClassicF1SectionView {
    ClassicF1SectionTone tone = ClassicF1SectionTone::match_hud;
    std::wstring title{};
    std::array<ClassicF1KeycapEntry, 5> entries{};
};

struct ClassicF1ControlsCardDecorView {
    bool right_to_left = false;
    bool original_locked = false;
    std::wstring field_section_title{};
    std::wstring rebind_badge{};
    ClassicF1SectionView match_hud_section{};
    ClassicF1SectionView rebirth_debug_section{};
};

inline ClassicF1ControlsCardDecorView build_classic_f1_controls_card_decor_view(
    bool original_locked,
    bool listening,
    ClassicLanguage lang) {
    ClassicF1ControlsCardDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    const auto ltr_wrap = [rtl](std::wstring txt) -> std::wstring {
        return rtl ? (L"\u202A" + txt + L"\u202C") : txt;
    };
    out.right_to_left = rtl;
    out.original_locked = original_locked;

    out.field_section_title = std::wstring(classic_cutin_pick(
        lang,
        L"Field & Menu",
        L"\u0627\u0644\u0645\u0644\u0639\u0628 \u0648\u0627\u0644\u0642\u0648\u0627\u0626\u0645",
        L"\u30D5\u30A3\u30FC\u30EB\u30C9\u30FB\u30E1\u30CB\u30E5\u30FC"));
    out.rebind_badge = listening
        ? std::wstring(classic_cutin_pick(
            lang,
            L"Press Any Key...",
            L"\u0627\u0636\u063A\u0637 \u0623\u064A \u0645\u0641\u062A\u0627\u062D...",
            L"\u30AD\u30FC\u5165\u529B\u5F85\u3061..."))
        : std::wstring(classic_cutin_pick(
            lang,
            L"Enter Rebind \u00B7 Del Reset",
            L"Enter \u062A\u063A\u064A\u064A\u0631 \u00B7 Del \u0627\u0633\u062A\u0639\u0627\u062F\u0629",
            L"Enter \u5909\u66F4 \u00B7 Del \u521D\u671F\u5316"));

    out.match_hud_section.tone = ClassicF1SectionTone::match_hud;
    out.match_hud_section.title = std::wstring(classic_cutin_pick(
        lang,
        L"Match HUD",
        L"\u0644\u0648\u062D\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629",
        L"\u8A66\u5408HUD"));
    out.match_hud_section.entries = {{
        {ltr_wrap(L"T"),
         std::wstring(classic_cutin_pick(
             lang, L"Tactics & Subs", L"\u0627\u0644\u062E\u0637\u0637 \u0648\u0627\u0644\u062A\u0628\u062F\u064A\u0644", L"\u4F5C\u6226\u30FB\u9078\u624B\u4EA4\u4EE3")),
         false},
        {ltr_wrap(L"F10"),
         std::wstring(classic_cutin_pick(
             lang, L"Save / Load Slots", L"\u062E\u0627\u0646\u0627\u062A \u0627\u0644\u062D\u0641\u0638", L"\u30BB\u30FC\u30D6\u30FB\u30ED\u30FC\u30C9")),
         false},
        {ltr_wrap(L"F11"),
         std::wstring(classic_cutin_pick(
             lang, L"Replay Theater", L"\u0645\u0633\u0631\u062D \u0627\u0644\u0625\u0639\u0627\u062F\u0629", L"\u30EA\u30D7\u30EC\u30A4\u5287\u5834")),
         false},
        {ltr_wrap(L"F12"),
         std::wstring(classic_cutin_pick(
             lang, L"Match Stats & XP", L"\u0627\u0644\u0625\u062D\u0635\u0627\u0626\u064A\u0627\u062A \u0648\u0627\u0644\u062E\u0628\u0631\u0629", L"\u8A66\u5408\u7D71\u8A08\u30FB\u7D4C\u9A13\u5024")),
         false},
        {ltr_wrap(L"M"),
         std::wstring(classic_cutin_pick(
             lang, L"Mute Audio", L"\u0643\u062A\u0645 \u0627\u0644\u0635\u0648\u062A", L"\u30DF\u30E5\u30FC\u30C8\u5207\u66FF")),
         false},
    }};

    out.rebirth_debug_section.tone = ClassicF1SectionTone::rebirth_debug;
    out.rebirth_debug_section.title = original_locked
        ? std::wstring(classic_cutin_pick(
            lang,
            L"Rebirth / Debug (Original)",
            L"\u0627\u0644\u0641\u062D\u0635 (\u0623\u0635\u0644\u064A)",
            L"\u30C7\u30D0\u30C3\u30B0 (\u539F\u4F5C)"))
        : std::wstring(classic_cutin_pick(
            lang,
            L"Rebirth / Debug",
            L"\u0627\u0644\u062A\u062C\u062F\u064A\u062F \u0648\u0627\u0644\u0641\u062D\u0635",
            L"\u6F14\u51FA\u30FB\u30C7\u30D0\u30C3\u30B0"));
    out.rebirth_debug_section.entries = {{
        {ltr_wrap(L"F3"),
         std::wstring(classic_cutin_pick(
             lang, L"Debug Telemetry", L"\u0628\u064A\u0627\u0646\u0627\u062A \u0627\u0644\u0641\u062D\u0635", L"\u30C7\u30D0\u30C3\u30B0\u8868\u793A")),
         false},
        {ltr_wrap(L"F6"),
         std::wstring(classic_cutin_pick(
             lang, L"Shader Preset", L"\u0645\u0638\u0647\u0631 \u0627\u0644\u0639\u0631\u0636", L"\u30B7\u30A7\u30FC\u30C0\u30FC\u5207\u66FF")),
         false},
        {ltr_wrap(L"Shift+F6"),
         std::wstring(classic_cutin_pick(
             lang, L"Mod GLSL Cycle", L"\u062A\u0628\u062F\u064A\u0644 \u0645\u0638\u0644\u0651\u0644 \u0627\u0644\u062A\u0639\u062F\u064A\u0644", L"MOD\u30B7\u30A7\u30FC\u30C0\u30FC\u5FAA\u74B0")),
         !original_locked},
        {ltr_wrap(L"Shift+F10"),
         std::wstring(classic_cutin_pick(
             lang, L"Perf HUD", L"\u0634\u0627\u0634\u0629 \u0627\u0644\u0623\u062F\u0627\u0621", L"\u6027\u80FDHUD\u8868\u793A")),
         false},
        {ltr_wrap(L"F8"),
         std::wstring(classic_cutin_pick(
             lang, L"Instant Replay", L"\u0625\u0639\u0627\u062F\u0629 \u0641\u0648\u0631\u064A\u0629", L"\u5373\u6642\u30EA\u30D7\u30EC\u30A4")),
         false},
    }};
    return out;
}

enum class ClassicDuelCutInOutcomeKind : std::uint8_t {
    none = 0u,
    special_charge = 1u,
    ball_flight = 2u,
    breakthrough = 3u,
    keeper_catch = 4u,
    keeper_punch = 5u,
    keeper_parry = 6u,
    goal = 7u,
};

struct ClassicDuelCutInTelemetryRibbonView {
    bool visible = false;
    ClassicDuelCutInOutcomeKind outcome_kind = ClassicDuelCutInOutcomeKind::none;
    bool keeper_goalpost_frame = false;
    bool keeper_on_left = false;
    std::uint8_t attacker_stamina_pct = 50u;
    std::uint8_t defender_stamina_pct = 50u;
    std::wstring outcome_badge{};
    std::wstring special_pill_label{};
    std::wstring stamina_comparison_label{};
};

inline ClassicDuelCutInTelemetryRibbonView build_classic_duel_cutin_telemetry_ribbon_view(
    const ClassicDuelCutInView& cutin,
    ClassicLanguage lang) {
    ClassicDuelCutInTelemetryRibbonView out{};
    if (!cutin.active) {
        return out;
    }

    const bool rtl = cutin.right_to_left;
    const std::uint8_t atk_pwr_pct = cutin.attacker_on_display_left
        ? cutin.left_power_pct
        : static_cast<std::uint8_t>(100u - std::min<unsigned>(100u, cutin.left_power_pct));
    const std::uint8_t atk_guts_pct = cutin.attacker_on_display_left
        ? cutin.left_guts_pct
        : static_cast<std::uint8_t>(100u - std::min<unsigned>(100u, cutin.left_guts_pct));
    const std::uint8_t def_guts_pct = static_cast<std::uint8_t>(100u - atk_guts_pct);
    const bool def_is_gk = cutin.is_keeper_beat || cutin.is_keeper_dive_freeze ||
        (cutin.beat_kind == ClassicDuelCutInBeatKind::shot_approach);

    out.visible = true;
    out.attacker_stamina_pct = atk_guts_pct;
    out.defender_stamina_pct = def_guts_pct;
    out.keeper_goalpost_frame = (cutin.is_keeper_beat || cutin.is_keeper_dive_freeze) && !cutin.has_net_ripple;
    out.keeper_on_left = cutin.display_left.visible && !cutin.display_left.is_attacker;

    if (cutin.is_special_move && !cutin.special_move_badge.empty()) {
        out.special_pill_label = L"\u2605 " + cutin.special_move_badge;
    }

    if (cutin.beat_kind == ClassicDuelCutInBeatKind::goal_celebration || cutin.is_goal_flash) {
        out.outcome_kind = ClassicDuelCutInOutcomeKind::goal;
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang,
            L"GOAL! NET BLAST",
            L"\u0647\u062F\u0641! \u0647\u0632\u0651 \u0627\u0644\u0634\u0628\u0627\u0643",
            L"\u30B4\u30FC\u30EB\uFF01\u30CD\u30C3\u30C8\u63FA\u3089\u3059"));
    } else if (cutin.beat_kind == ClassicDuelCutInBeatKind::stunned_keeper) {
        out.outcome_kind = ClassicDuelCutInOutcomeKind::keeper_parry;
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang,
            L"PARRY \u00B7 KEEPER STUN",
            L"\u062A\u0635\u062F\u0651\u064A \u0645\u0631\u062A\u062F \u00B7 \u0625\u0631\u0628\u0627\u0643",
            L"\u5F3E\u304D\u98DB\u3070\u3057\u30FB\u5439\u304D\u98DB\u3073"));
    } else if (cutin.beat_kind == ClassicDuelCutInBeatKind::keeper_outlet) {
        out.outcome_kind = ClassicDuelCutInOutcomeKind::keeper_catch;
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang,
            L"CATCH \u00B7 OUTLET READY",
            L"\u0625\u0645\u0633\u0627\u0643 \u00B7 \u062A\u0645\u0631\u064A\u0631\u0629 \u0633\u0631\u064A\u0639\u0629",
            L"\u30AD\u30E3\u30C3\u30C1\u30FB\u914D\u7403\u6E96\u5099"));
    } else if (cutin.beat_kind == ClassicDuelCutInBeatKind::keeper_duel) {
        if (atk_pwr_pct < 50u) {
            out.outcome_kind = ClassicDuelCutInOutcomeKind::keeper_catch;
            out.outcome_badge = std::wstring(classic_cutin_pick(
                lang,
                L"DIVE \u00B7 CATCH SAVE",
                L"\u0627\u0631\u062A\u0645\u0627\u0621 \u00B7 \u0625\u0645\u0633\u0627\u0643 \u0627\u0644\u0643\u0631\u0629",
                L"\u30C0\u30A4\u30D6\u30FB\u30AD\u30E3\u30C3\u30C1"));
        } else if (atk_pwr_pct < 68u) {
            out.outcome_kind = ClassicDuelCutInOutcomeKind::keeper_punch;
            out.outcome_badge = std::wstring(classic_cutin_pick(
                lang,
                L"DIVE \u00B7 PUNCH CLEAR",
                L"\u0627\u0631\u062A\u0645\u0627\u0621 \u00B7 \u0625\u0628\u0639\u0627\u062F \u0628\u0627\u0644\u0642\u0628\u0636\u0629",
                L"\u30C0\u30A4\u30D6\u30FB\u30D1\u30F3\u30C1\u30F3\u30B0"));
        } else {
            out.outcome_kind = ClassicDuelCutInOutcomeKind::keeper_parry;
            out.outcome_badge = std::wstring(classic_cutin_pick(
                lang,
                L"DIVE \u00B7 FINGERTIP PARRY",
                L"\u0627\u0631\u062A\u0645\u0627\u0621 \u00B7 \u062A\u0635\u062F\u0651\u064A \u0645\u0631\u062A\u062F",
                L"\u30C0\u30A4\u30D6\u30FB\u30D1\u30EA\u30F3\u30B0"));
        }
    } else if (cutin.beat_kind == ClassicDuelCutInBeatKind::defender_clash) {
        out.outcome_kind = ClassicDuelCutInOutcomeKind::breakthrough;
        out.outcome_badge = (atk_pwr_pct >= 55u)
            ? std::wstring(classic_cutin_pick(
                lang,
                L"BREAKTHROUGH",
                L"\u0627\u062E\u062A\u0631\u0627\u0642 \u0627\u0644\u062F\u0641\u0627\u0639",
                L"\u30C9\u30EA\u30D6\u30EB\u7A81\u7834\uFF01"))
            : std::wstring(classic_cutin_pick(
                lang,
                L"DEFENSE HOLD",
                L"\u062A\u0636\u064A\u064A\u0642 \u062F\u0641\u0627\u0639\u064A",
                L"\u30D6\u30ED\u30C3\u30AF\u653B\u9632"));
    } else if (!out.special_pill_label.empty()) {
        out.outcome_kind = ClassicDuelCutInOutcomeKind::special_charge;
        out.outcome_badge = out.special_pill_label + L" \u00B7 " + std::wstring(classic_cutin_pick(
            lang,
            L"SPECIAL SHOT",
            L"\u0636\u0631\u0628\u0629 \u062E\u0627\u0635\u0629",
            L"\u5FC5\u6BBA\u30B7\u30E5\u30FC\u30C8"));
    } else if (cutin.is_ball_flight_beat) {
        out.outcome_kind = ClassicDuelCutInOutcomeKind::ball_flight;
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang,
            L"SHOT TRAJECTORY",
            L"\u0645\u0633\u0627\u0631 \u0627\u0644\u062A\u0633\u062F\u064A\u062F\u0629",
            L"\u5F3E\u9053\u30B3\u30FC\u30B9"));
    } else {
        out.outcome_kind = ClassicDuelCutInOutcomeKind::special_charge;
        out.outcome_badge = std::wstring(classic_cutin_pick(
            lang,
            L"SHOT WIND-UP",
            L"\u062A\u062D\u0636\u064A\u0631 \u0627\u0644\u062A\u0633\u062F\u064A\u062F",
            L"\u30B7\u30E5\u30FC\u30C8\u4F53\u52E2"));
    }

    const std::wstring atk_pct_str = classic_cutin_rtl_num(atk_guts_pct, rtl) + L"%";
    const std::wstring def_pct_str = classic_cutin_rtl_num(def_guts_pct, rtl) + L"%";
    if (lang == ClassicLanguage::arabic) {
        const std::wstring def_lbl = def_is_gk ? L"\u0627\u0644\u062D\u0627\u0631\u0633 " : L"\u0627\u0644\u0645\u062F\u0627\u0641\u0639 ";
        out.stamina_comparison_label = L"\u0627\u0644\u0645\u0647\u0627\u062C\u0645 " + atk_pct_str + L" \u00B7 " + def_lbl + def_pct_str;
    } else if (lang == ClassicLanguage::japanese) {
        const std::wstring def_lbl = def_is_gk ? L"\u5B88GK " : L"\u5B88DF ";
        out.stamina_comparison_label = L"\u653B " + atk_pct_str + L" \u00B7 " + def_lbl + def_pct_str;
    } else {
        const std::wstring def_lbl = def_is_gk ? L"GK " : L"DEF ";
        out.stamina_comparison_label = L"ATK " + atk_pct_str + L" \u00B7 " + def_lbl + def_pct_str;
    }

    return out;
}

struct ClassicPkShootoutDecorView {
    bool active = false;
    bool right_to_left = false;
    bool sudden_death = false;
    std::uint8_t active_round_pip_index = 0u;
    std::wstring mode_chip{};
    std::wstring shooter_stance_badge{};
    std::wstring keeper_stance_badge{};
    std::wstring aim_zone_summary{};
    std::wstring aim_footer_hint{};
};

inline ClassicPkShootoutDecorView build_classic_pk_shootout_decor_view(
    bool active,
    bool sudden_death,
    std::uint8_t round_number,
    std::uint8_t selected_direction,
    bool home_kicking,
    ClassicLanguage lang) {
    ClassicPkShootoutDecorView out{};
    if (!active) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;
    out.sudden_death = sudden_death;

    const std::uint8_t logical_pip = static_cast<std::uint8_t>(std::min<unsigned>(
        4u, round_number > 0u ? static_cast<unsigned>(round_number - 1u) : 0u));
    out.active_round_pip_index = rtl ? static_cast<std::uint8_t>(4u - logical_pip) : logical_pip;

    const std::wstring raw_mode = sudden_death ? L"PKSD" : L"PK5";
    out.mode_chip = rtl ? (L"\u202A" + raw_mode + L"\u202C") : raw_mode;

    out.shooter_stance_badge = std::wstring(classic_cutin_pick(
        lang,
        L"READY \u00B7 AIM",
        L"\u0627\u0633\u062A\u0639\u062F\u0627\u062F \u0627\u0644\u062A\u0633\u062F\u064A\u062F",
        L"\u30B7\u30E5\u30FC\u30C8\u69CB\u3048"));
    out.keeper_stance_badge = std::wstring(classic_cutin_pick(
        lang,
        L"DIVE READY",
        L"\u0627\u0633\u062A\u0639\u062F\u0627\u062F \u0627\u0644\u062A\u0635\u062F\u064A",
        L"\u30BB\u30FC\u30D6\u69CB\u3048"));

    const std::uint8_t dir = static_cast<std::uint8_t>(selected_direction % 3u);
    std::wstring corner_lbl;
    if (dir == 0u) {
        corner_lbl = std::wstring(classic_cutin_pick(
            lang, L"LEFT CORNER", L"\u0627\u0644\u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u064A\u0633\u0631\u0649", L"\u5DE6\u30B3\u30FC\u30CA\u30FC"));
    } else if (dir == 1u) {
        corner_lbl = std::wstring(classic_cutin_pick(
            lang, L"CENTER LANE", L"\u0648\u0633\u0637 \u0627\u0644\u0645\u0631\u0645\u0649", L"\u4E2D\u592E\u30B3\u30FC\u30B9"));
    } else {
        corner_lbl = std::wstring(classic_cutin_pick(
            lang, L"RIGHT CORNER", L"\u0627\u0644\u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u064A\u0645\u0646\u0649", L"\u53F3\u30B3\u30FC\u30CA\u30FC"));
    }
    const std::wstring zone_prefix = home_kicking
        ? std::wstring(classic_cutin_pick(
            lang, L"Target Zone: ", L"\u0645\u0646\u0637\u0642\u0629 \u0627\u0644\u062A\u0635\u0648\u064A\u0628: ", L"\u72D9\u3044\u30B3\u30FC\u30B9: "))
        : std::wstring(classic_cutin_pick(
            lang, L"Dive Zone: ", L"\u062C\u0647\u0629 \u0627\u0644\u0627\u0631\u062A\u0645\u0627\u0621: ", L"\u30C0\u30A4\u30D6\u65B9\u5411: "));
    out.aim_zone_summary = zone_prefix + corner_lbl + L"  \u00B7  " + out.mode_chip;

    out.aim_footer_hint = std::wstring(classic_cutin_pick(
        lang,
        L"\u25C0 / \u25B6 Aim Zone (Left / Center / Right)  \u00B7  Z/Enter: Confirm",
        L"\u25C0 / \u25B6 \u062A\u062D\u062F\u064A\u062F \u0627\u0644\u0632\u0627\u0648\u064A\u0629 (\u064A\u0633\u0627\u0631 / \u0648\u0633\u0637 / \u064A\u0645\u064A\u0646)  \u00B7  \u202AZ/Enter\u202C \u0644\u0644\u062A\u0646\u0641\u064A\u0630",
        L"\u25C0 / \u25B6 \u30B3\u30FC\u30B9\u9078\u629E (\u5DE6 / \u4E2D\u592E / \u53F3)  \u00B7  Z/Enter: \u6C7A\u5B9A"));

    return out;
}

enum class ClassicActionSidebarMode : std::uint8_t {
    none = 0u,
    field_action = 1u,
    special_move_picker = 2u,
};

struct ClassicActionSidebarPill {
    std::wstring label{};
    std::wstring cost_tag{};
    std::uint16_t guts_cost = 0u;
    bool selected = false;
    bool affordable = true;
    bool is_special = false;
};

struct ClassicActionSidebarCardView {
    bool active = false;
    bool right_to_left = false;
    ClassicActionSidebarMode mode = ClassicActionSidebarMode::none;
    std::wstring header_title{};
    std::wstring pitch_context_pill{};
    std::wstring carrier_guts_badge{};
    std::wstring footer_hint{};
    std::vector<ClassicActionSidebarPill> pills{};
};

inline ClassicActionSidebarCardView build_classic_action_sidebar_card_view(
    const MatchRuntimeState& state,
    const MatchContent& content,
    ClassicLanguage lang,
    bool preview_action_menu = false,
    bool preview_special_picker = false) {
    ClassicActionSidebarCardView out{};
    const auto& session = state.session;
    const auto& field = session.current.field;
    const bool has_special_menu =
        session.special_move_context.has_value() && session.special_move_context->menu.has_value();
    const bool live_action_menu =
        (session.phase == FieldSessionPhase::human_action_menu && session.action.has_value());

    if (!has_special_menu && !live_action_menu && !preview_action_menu && !preview_special_picker) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;
    out.mode = (has_special_menu || preview_special_picker)
        ? ClassicActionSidebarMode::special_move_picker
        : ClassicActionSidebarMode::field_action;

    std::uint8_t carrier_slot = (field.ball_owner < 22u)
        ? field.ball_owner
        : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
    if (has_special_menu && session.special_move_context->menu->actor_slot < 22u) {
        carrier_slot = session.special_move_context->menu->actor_slot;
    } else if ((preview_action_menu || preview_special_picker) &&
               !live_action_menu && !has_special_menu &&
               carrier_slot == 0u && field.roster[10].type != 0u) {
        carrier_slot = 10u;
    }

    const auto shirt_num_of = [](std::uint8_t slot) -> unsigned {
        if (slot == 0u || slot == 11u) {
            return 1u;
        }
        return slot < 11u ? unsigned(slot) : unsigned(slot - 10u);
    };
    const unsigned carrier_num = shirt_num_of(carrier_slot);
    const auto& carrier = field.roster[carrier_slot < 22u ? carrier_slot : 10u];
    const std::uint16_t carrier_guts = carrier.stamina;

    // Field zone hint based on normalized attacking direction.
    const unsigned ball_x = static_cast<unsigned>(field.ball_x);
    const bool home_attacking = (carrier_slot < 11u);
    const unsigned attack_x = home_attacking ? ball_x : (255u - std::min(255u, ball_x));
    std::wstring zone_name;
    if (attack_x >= 164u) {
        zone_name = std::wstring(classic_cutin_pick(
            lang, L"Attack Zone", L"\u0645\u0646\u0637\u0642\u0629 \u0627\u0644\u0647\u062C\u0648\u0645", L"\u653B\u6483\u30A8\u30EA\u30A2"));
    } else if (attack_x >= 96u) {
        zone_name = std::wstring(classic_cutin_pick(
            lang, L"Midfield Zone", L"\u0645\u0646\u0637\u0642\u0629 \u0627\u0644\u0648\u0633\u0637", L"\u4E2D\u76E4\u30A8\u30EA\u30A2"));
    } else {
        zone_name = std::wstring(classic_cutin_pick(
            lang, L"Defense Zone", L"\u0645\u0646\u0637\u0642\u0629 \u0627\u0644\u062F\u0641\u0627\u0639", L"\u5B88\u5099\u30A8\u30EA\u30A2"));
    }

    const std::wstring carrier_num_tag = rtl
        ? (L"\u202A#" + std::to_wstring(carrier_num) + L"\u202C")
        : (L"#" + std::to_wstring(carrier_num));
    out.pitch_context_pill = carrier_num_tag + L" \u00B7 " + zone_name;
    out.carrier_guts_badge = std::wstring(classic_cutin_pick(
        lang, L"Guts ", L"\u0627\u0644\u0644\u064A\u0627\u0642\u0629 ", L"\u30AC\u30C3\u30C4 ")) +
        classic_cutin_rtl_num(carrier_guts, rtl);

    const auto make_cost_tag = [&](std::uint16_t cost) -> std::wstring {
        if (cost == 0u) {
            return std::wstring(classic_cutin_pick(
                lang, L"0 Guts", L"\u0645\u062C\u0627\u0646\u064A", L"0 \u30AC\u30C3\u30C4"));
        }
        return classic_cutin_rtl_num(cost, rtl) + std::wstring(classic_cutin_pick(
            lang, L" Guts", L" \u0644\u064A\u0627\u0642\u0629", L" \u30AC\u30C3\u30C4"));
    };

    const auto lookup_cost = [&](std::uint8_t act_code, std::uint8_t raw_idx) -> std::uint16_t {
        if (act_code == 6u && has_special_menu && session.special_move_context->menu->inspection &&
            session.special_move_context->menu->chooser.cursor == raw_idx) {
            return session.special_move_context->menu->inspection->raw_cost;
        }
        std::uint16_t cost = 0u;
        if (content.data) {
            const std::uint8_t table_act = (act_code == 6u) ? std::uint8_t{0u} : act_code;
            const auto& table = content.data->attack;
            if (table_act < table.moves.size() && raw_idx < table.moves[table_act].size()) {
                const auto& row = table.moves[table_act][raw_idx];
                cost = static_cast<std::uint16_t>(
                    unsigned(row.cost_low) | ((unsigned(row.cost_high_flags) & 3u) << 8u));
            }
        }
        if (cost == 0u) {
            switch (act_code) {
            case 6u:
                return static_cast<std::uint16_t>(240u + (raw_idx > 1u ? (unsigned(raw_idx) - 1u) * 60u : 0u));
            case 3u:
                return std::uint16_t{80u};
            case 0u:
                return content.data ? std::uint16_t{0u} : std::uint16_t{60u};
            default:
                return std::uint16_t{0u};
            }
        }
        return cost;
    };

    if (out.mode == ClassicActionSidebarMode::special_move_picker) {
        out.header_title = std::wstring(classic_cutin_pick(
            lang, L"Choose Special Move", L"\u0627\u062E\u062A\u0631 \u0627\u0644\u062D\u0631\u0643\u0629 \u0627\u0644\u062E\u0627\u0635\u0629", L"\u5FC5\u6BBA\u6280\u3092\u9078\u629E"));
        if (has_special_menu) {
            const auto& selected = *session.special_move_context->menu;
            if (selected.stage == SpecialMoveMenuStage::denied) {
                out.header_title = std::wstring(classic_cutin_pick(
                    lang, L"Low Guts for Special", L"\u0644\u064A\u0627\u0642\u0629 \u063A\u064A\u0631 \u0643\u0627\u0641\u064A\u0629", L"\u30AC\u30C3\u30C4\u4E0D\u8DB3"));
            }
            const unsigned first = selected.chooser.cursor > 4u ? selected.chooser.cursor - 4u : 0u;
            const unsigned total = static_cast<unsigned>(selected.chooser.special_options.size() + 1u);
            const unsigned end = std::min<unsigned>(total, first + 6u);
            for (unsigned idx = first; idx < end; ++idx) {
                ClassicActionSidebarPill pill{};
                pill.selected = (idx == selected.chooser.cursor);
                pill.is_special = (idx > 0u);
                pill.guts_cost = (idx == 0u) ? std::uint16_t{0u}
                    : lookup_cost(6u, static_cast<std::uint8_t>(std::min<unsigned>(idx, 255u)));
                pill.affordable = (carrier_guts >= pill.guts_cost) &&
                    !(selected.stage == SpecialMoveMenuStage::denied && pill.selected);
                pill.label = classic_special_move_label(idx, lang);
                pill.cost_tag = make_cost_tag(pill.guts_cost);
                out.pills.push_back(std::move(pill));
            }
        } else {
            // Showcase 5 special move choices for --preview-special-picker
            for (unsigned idx = 0u; idx < 5u; ++idx) {
                ClassicActionSidebarPill pill{};
                pill.selected = (idx == 1u);
                pill.is_special = (idx > 0u);
                pill.guts_cost = (idx == 0u) ? std::uint16_t{0u} : static_cast<std::uint16_t>(180u + idx * 60u);
                pill.affordable = (carrier_guts >= pill.guts_cost);
                pill.label = classic_special_move_label(idx, lang);
                pill.cost_tag = make_cost_tag(pill.guts_cost);
                out.pills.push_back(std::move(pill));
            }
        }
    } else {
        out.header_title = std::wstring(classic_cutin_pick(
            lang, L"Field Action Menu", L"\u0642\u0627\u0626\u0645\u0629 \u0623\u0648\u0627\u0645\u0631 \u0627\u0644\u0644\u0639\u0628", L"\u30B3\u30DE\u30F3\u30C9\u9078\u629E"));
        std::uint8_t selected_code = 6u;
        if (session.action) {
            selected_code = session.action->action;
            if (content.data && content.data->action_menu) {
                const auto& am = *content.data->action_menu;
                if (session.action->menu_route < am.directions.size()) {
                    const std::uint8_t dir_act = am.directions[session.action->menu_route][session.action->cursor & 3u];
                    if (dir_act != 255u) {
                        selected_code = dir_act;
                    }
                }
            }
        }
        const std::array<std::uint8_t, 5> kOrder{{2u, 1u, 3u, 0u, 6u}};
        bool any_sel = false;
        for (const std::uint8_t code : kOrder) {
            ClassicActionSidebarPill pill{};
            pill.is_special = (code == 6u);
            pill.selected = (code == selected_code);
            any_sel = any_sel || pill.selected;
            pill.guts_cost = lookup_cost(code, code == 6u ? std::uint8_t{1u} : std::uint8_t{0u});
            pill.affordable = (carrier_guts >= pill.guts_cost);
            pill.label = classic_action_label(ClassicActionMenuKind::attack, code, lang);
            if (pill.is_special) {
                pill.label += L" \u00B7 " + classic_special_move_label(1u, lang);
            }
            pill.cost_tag = make_cost_tag(pill.guts_cost);
            out.pills.push_back(std::move(pill));
        }
        if (!any_sel && !out.pills.empty()) {
            out.pills.back().selected = true;
        }
    }

    out.footer_hint = std::wstring(classic_cutin_pick(
        lang,
        L"\u25B2/\u25BC Choose  \u00B7  Z/Enter Confirm",
        L"\u25B2/\u25BC \u0627\u062E\u062A\u064A\u0627\u0631  \u00B7  \u202AZ/Enter\u202C \u062A\u0623\u0643\u064A\u062F",
        L"\u25B2/\u25BC \u9078\u629E  \u00B7  Z/Enter \u6C7A\u5B9A"));

    return out;
}

enum class ClassicSetPieceSelectorKind : std::uint8_t {
    none = 0u,
    kickoff = 1u,
    throw_in = 2u,
    goal_kick = 3u,
    corner_kick = 4u,
    free_kick = 5u,
    penalty_kick = 6u,
};

struct ClassicSetPieceSelectorView {
    bool active = false;
    bool right_to_left = false;
    bool home_owner = true;
    bool is_target_selection = false;
    ClassicSetPieceSelectorKind kind = ClassicSetPieceSelectorKind::none;
    std::uint8_t from_x = 128u;
    std::uint8_t from_y = 128u;
    std::uint8_t to_x = 148u;
    std::uint8_t to_y = 116u;
    std::wstring type_badge{};
    std::wstring owner_badge{};
    std::wstring taker_pill{};
    std::wstring strategy_pill{};
    std::wstring pitch_hint_label{};
    std::wstring detail_line{};
};

inline std::optional<ClassicSetPieceSelectorKind> parse_classic_set_piece_preview_option(
    std::string_view token) {
    std::string lower;
    lower.reserve(token.size());
    for (unsigned char ch : token) {
        lower.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (lower == "kickoff" || lower == "kick_off") {
        return ClassicSetPieceSelectorKind::kickoff;
    }
    if (lower == "throw_in" || lower == "throwin" || lower == "throw") {
        return ClassicSetPieceSelectorKind::throw_in;
    }
    if (lower == "goal_kick" || lower == "goalkick") {
        return ClassicSetPieceSelectorKind::goal_kick;
    }
    if (lower == "corner" || lower == "corner_kick" || lower == "cornerkick") {
        return ClassicSetPieceSelectorKind::corner_kick;
    }
    if (lower == "free_kick" || lower == "freekick" || lower == "free") {
        return ClassicSetPieceSelectorKind::free_kick;
    }
    if (lower == "penalty" || lower == "penalty_kick" || lower == "pk") {
        return ClassicSetPieceSelectorKind::penalty_kick;
    }
    return std::nullopt;
}

inline ClassicSetPieceSelectorView build_classic_set_piece_selector_view(
    const MatchRuntimeState& state,
    ClassicLanguage lang,
    ClassicSetPieceSelectorKind preview_kind = ClassicSetPieceSelectorKind::none) {
    ClassicSetPieceSelectorView out{};
    const auto& session = state.session;
    const auto phase = session.phase;
    const auto& field = session.current.field;

    ClassicSetPieceSelectorKind resolved = ClassicSetPieceSelectorKind::none;
    if (session.boundary_restart) {
        switch (session.boundary_restart->caller) {
        case BoundaryRestartCaller::scored_goal:
            resolved = ClassicSetPieceSelectorKind::kickoff;
            break;
        case BoundaryRestartCaller::corner:
            resolved = ClassicSetPieceSelectorKind::corner_kick;
            break;
        case BoundaryRestartCaller::goal_kick:
        case BoundaryRestartCaller::keeper_outlet:
            resolved = ClassicSetPieceSelectorKind::goal_kick;
            break;
        case BoundaryRestartCaller::field_foul:
            resolved = ClassicSetPieceSelectorKind::free_kick;
            break;
        case BoundaryRestartCaller::throw_in:
            resolved = ClassicSetPieceSelectorKind::throw_in;
            break;
        case BoundaryRestartCaller::goal_foul:
            resolved = ClassicSetPieceSelectorKind::penalty_kick;
            break;
        default:
            break;
        }
    } else if (phase >= FieldSessionPhase::goal_kickoff_pending &&
               phase <= FieldSessionPhase::kickoff_control_pending) {
        resolved = ClassicSetPieceSelectorKind::kickoff;
    } else if (phase >= FieldSessionPhase::player21_corner_setup &&
               phase <= FieldSessionPhase::player21_corner_clocked) {
        resolved = ClassicSetPieceSelectorKind::corner_kick;
    } else if (phase == FieldSessionPhase::selected_goal_restart) {
        resolved = ClassicSetPieceSelectorKind::goal_kick;
    } else if (phase == FieldSessionPhase::selected_boundary_restart) {
        resolved = ClassicSetPieceSelectorKind::throw_in;
    } else if (phase == FieldSessionPhase::restart_foul_style_poll ||
               phase == FieldSessionPhase::restart_taker_poll ||
               phase == FieldSessionPhase::restart_target_poll ||
               phase == FieldSessionPhase::restart_target_choice ||
               phase == FieldSessionPhase::restart_options ||
               phase == FieldSessionPhase::restart_tactics ||
               phase == FieldSessionPhase::restart_options_done) {
        resolved = ClassicSetPieceSelectorKind::free_kick;
    }

    if (resolved == ClassicSetPieceSelectorKind::none && preview_kind != ClassicSetPieceSelectorKind::none) {
        resolved = preview_kind;
    }
    if (resolved == ClassicSetPieceSelectorKind::none) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;
    out.kind = resolved;

    const std::uint8_t taker_slot = (field.ball_owner < 22u && field.ball_owner != 0u)
        ? field.ball_owner
        : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
    out.home_owner = (taker_slot < 11u);

    const bool live_target_phase =
        (phase == FieldSessionPhase::restart_target_poll ||
         phase == FieldSessionPhase::restart_target_choice ||
         phase == FieldSessionPhase::ordinary_human_pass_target ||
         state.target_chooser.has_value());
    out.is_target_selection = live_target_phase || (preview_kind != ClassicSetPieceSelectorKind::none);

    const unsigned taker_num = (taker_slot == 0u || taker_slot == 11u)
        ? 1u
        : (taker_slot < 11u ? unsigned(taker_slot) : unsigned(taker_slot - 10u));
    const std::wstring taker_num_tag = rtl
        ? (L"\u202A#" + std::to_wstring(taker_num) + L"\u202C")
        : (L"#" + std::to_wstring(taker_num));

    out.owner_badge = std::wstring(out.home_owner
        ? classic_cutin_pick(lang, L"HOME", L"\u0641\u0631\u064A\u0642\u0643", L"\u81EA\u30C1\u30FC\u30E0")
        : classic_cutin_pick(lang, L"AWAY", L"\u0627\u0644\u062E\u0635\u0645", L"\u76F8\u624B"));

    switch (resolved) {
    case ClassicSetPieceSelectorKind::kickoff:
        out.type_badge = std::wstring(classic_cutin_pick(
            lang, L"KICKOFF", L"\u0636\u0631\u0628\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629", L"\u30AD\u30C3\u30AF\u30AA\u30D5"));
        out.detail_line = std::wstring(classic_cutin_pick(
            lang,
            L"Kickoff \u2014 pick opening receiver or set tactics",
            L"\u0636\u0631\u0628\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629 \u2014 \u0627\u062E\u062A\u0631 \u0627\u0644\u0645\u0633\u062A\u0644\u0645 \u0623\u0648 \u0639\u062F\u0651\u0644 \u0627\u0644\u062E\u0637\u0629",
            L"\u30AD\u30C3\u30AF\u30AA\u30D5 \u2014 \u30D1\u30B9\u5148\u9078\u629E\u30FB\u6226\u8853\u8ABF\u6574"));
        out.from_x = 128u;
        out.from_y = 128u;
        out.to_x = out.home_owner ? std::uint8_t{106u} : std::uint8_t{150u};
        out.to_y = 116u;
        break;
    case ClassicSetPieceSelectorKind::corner_kick:
        out.type_badge = std::wstring(classic_cutin_pick(
            lang, L"CORNER KICK", L"\u0631\u0643\u0644\u0629 \u0631\u0643\u0646\u064A\u0629", L"\u30B3\u30FC\u30CA\u30FC\u30AD\u30C3\u30AF"));
        out.detail_line = std::wstring(classic_cutin_pick(
            lang,
            L"Corner set-piece \u2014 target penalty box aerial run",
            L"\u0631\u0643\u0644\u0629 \u0631\u0643\u0646\u064A\u0629 \u2014 \u0627\u062E\u062A\u0631 \u0645\u0633\u062A\u0644\u0645 \u0627\u0644\u0643\u0631\u0629 \u062F\u0627\u062E\u0644 \u0627\u0644\u0645\u0646\u0637\u0642\u0629",
            L"\u30B3\u30FC\u30CA\u30FC\u30AD\u30C3\u30AF \u2014 \u30DC\u30C3\u30AF\u30B9\u5185\u30B9\u30C8\u30E9\u30A4\u30AB\u30FC\u3092\u72D9\u3046"));
        out.from_x = out.home_owner ? std::uint8_t{202u} : std::uint8_t{54u};
        out.from_y = 166u;
        out.to_x = out.home_owner ? std::uint8_t{178u} : std::uint8_t{78u};
        out.to_y = 128u;
        break;
    case ClassicSetPieceSelectorKind::throw_in:
        out.type_badge = std::wstring(classic_cutin_pick(
            lang, L"THROW-IN", L"\u0631\u0645\u064A\u0629 \u062A\u0645\u0627\u0633", L"\u30B9\u30ED\u30FC\u30A4\u30F3"));
        out.detail_line = std::wstring(classic_cutin_pick(
            lang,
            L"Sideline throw-in \u2014 pick open flank receiver",
            L"\u0631\u0645\u064A\u0629 \u062A\u0645\u0627\u0633 \u2014 \u0627\u062E\u062A\u0631 \u0623\u0642\u0631\u0628 \u0632\u0645\u064A\u0644 \u0639\u0644\u0649 \u0627\u0644\u0637\u0631\u0641",
            L"\u30B9\u30ED\u30FC\u30A4\u30F3 \u2014 \u30B5\u30A4\u30C9\u306E\u5473\u65B9\u3092\u9078\u629E"));
        out.from_x = 132u;
        out.from_y = 170u;
        out.to_x = 152u;
        out.to_y = 136u;
        break;
    case ClassicSetPieceSelectorKind::goal_kick:
        out.type_badge = std::wstring(classic_cutin_pick(
            lang, L"GOAL KICK", L"\u0636\u0631\u0628\u0629 \u0645\u0631\u0645\u0649", L"\u30B4\u30FC\u30EB\u30AD\u30C3\u30AF"));
        out.detail_line = std::wstring(classic_cutin_pick(
            lang,
            L"Keeper goal kick \u2014 launch long outlet pass",
            L"\u0636\u0631\u0628\u0629 \u0645\u0631\u0645\u0649 \u2014 \u062A\u0645\u0631\u064A\u0631\u0629 \u0637\u0648\u064A\u0644\u0629 \u0644\u0628\u062F\u0621 \u0627\u0644\u0647\u062C\u0645\u0629",
            L"\u30B4\u30FC\u30EB\u30AD\u30C3\u30AF \u2014 \u524D\u7DDA\u3078\u30ED\u30F3\u30B0\u30D5\u30A3\u30FC\u30C9"));
        out.from_x = out.home_owner ? std::uint8_t{56u} : std::uint8_t{200u};
        out.from_y = 128u;
        out.to_x = out.home_owner ? std::uint8_t{118u} : std::uint8_t{138u};
        out.to_y = 104u;
        break;
    case ClassicSetPieceSelectorKind::free_kick:
        out.type_badge = std::wstring(classic_cutin_pick(
            lang, L"FREE KICK", L"\u0631\u0643\u0644\u0629 \u062D\u0631\u0629", L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF"));
        out.detail_line = std::wstring(classic_cutin_pick(
            lang,
            L"Free kick \u2014 aim over wall or pass wide",
            L"\u0631\u0643\u0644\u0629 \u062D\u0631\u0629 \u2014 \u0635\u0648\u0651\u0628 \u0641\u0648\u0642 \u0627\u0644\u062D\u0627\u0626\u0637 \u0623\u0648 \u0645\u0631\u0631",
            L"\u30D5\u30EA\u30FC\u30AD\u30C3\u30AF \u2014 \u58C1\u8D8A\u3048\u30B7\u30E5\u30FC\u30C8\u307E\u305F\u306F\u30D1\u30B9"));
        out.from_x = (field.ball_x >= 52u && field.ball_x <= 204u) ? field.ball_x : std::uint8_t{166u};
        out.from_y = (field.ball_y >= 84u && field.ball_y <= 172u) ? field.ball_y : std::uint8_t{112u};
        out.to_x = out.home_owner ? std::uint8_t{194u} : std::uint8_t{62u};
        out.to_y = 124u;
        break;
    case ClassicSetPieceSelectorKind::penalty_kick:
    case ClassicSetPieceSelectorKind::none:
    default:
        out.type_badge = std::wstring(classic_cutin_pick(
            lang, L"PENALTY KICK", L"\u0631\u0643\u0644\u0629 \u062C\u0632\u0627\u0621", L"PK\u30AD\u30C3\u30AF"));
        out.detail_line = std::wstring(classic_cutin_pick(
            lang,
            L"Penalty spot \u2014 aim corner against keeper",
            L"\u0631\u0643\u0644\u0629 \u062C\u0632\u0627\u0621 \u2014 \u0627\u062E\u062A\u0631 \u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u0645\u0631\u0645\u0649",
            L"PK\u30B9\u30DD\u30C3\u30C8 \u2014 \u30B3\u30FC\u30B9\u3092\u72D9\u3048"));
        out.from_x = out.home_owner ? std::uint8_t{186u} : std::uint8_t{70u};
        out.from_y = 128u;
        out.to_x = out.home_owner ? std::uint8_t{206u} : std::uint8_t{50u};
        out.to_y = 120u;
        break;
    }

    if (session.boundary_restart && session.boundary_restart->cursor624) {
        const unsigned cell = *session.boundary_restart->cursor624;
        const unsigned tx = std::clamp<unsigned>((cell / 12u) * 8u + 52u, 52u, 204u);
        const unsigned ty = std::clamp<unsigned>((cell % 12u) * 8u + 84u, 84u, 172u);
        out.to_x = static_cast<std::uint8_t>(tx);
        out.to_y = static_cast<std::uint8_t>(ty);
    } else if (state.target_chooser && state.target_chooser->index < field.motion.size()) {
        const std::uint8_t pid = state.target_chooser->index;
        const auto& m = field.motion[pid < 11u ? pid : 0u];
        const int mx = m.x >> 8;
        const int my = m.y >> 8;
        if (mx >= 52 && mx <= 204 && my >= 84 && my <= 172) {
            out.to_x = static_cast<std::uint8_t>(mx);
            out.to_y = static_cast<std::uint8_t>(my);
        }
    }

    out.taker_pill = rtl
        ? (L"\u0631\u0642\u0645 " + classic_cutin_rtl_num(taker_num, true) + L" \u00B7 \u0645\u0646\u0641\u0630 \u0627\u0644\u0631\u0643\u0644\u0629")
        : (L"#" + std::to_wstring(taker_num) + L" \u00B7 " + std::wstring(classic_cutin_pick(
            lang, L"Set-Piece Taker", L"\u0645\u0646\u0641\u0630 \u0627\u0644\u0631\u0643\u0644\u0629", L"\u30AD\u30C3\u30AB\u30FC")));
    out.strategy_pill = std::wstring(classic_cutin_pick(
        lang,
        L"Arrows Pick \u00B7 Z Restart \u00B7 T Subs",
        L"\u0627\u0644\u0623\u0633\u0647\u0645 \u0627\u062E\u062A\u064A\u0627\u0631 \u00B7 \u202AZ\u202C \u062A\u0646\u0641\u064A\u0630 \u00B7 \u202AT\u202C \u062A\u0628\u062F\u064A\u0644",
        L"\u5341\u5B57\u30AD\u30FC \u9078\u629E \u00B7 Z \u518D\u958B \u00B7 T \u4EA4\u4EE3"));
    out.pitch_hint_label = std::wstring(classic_cutin_pick(
        lang, L"Target Arc", L"\u0642\u0648\u0633 \u0627\u0644\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9\u5F3E\u9053"));

    return out;
}

enum class ClassicPauseMenuActionId : std::uint8_t {
    resume = 0u,
    tactics_subs = 1u,
    save_load = 2u,
    settings_audio = 3u,
    controls_help = 4u,
    return_title = 5u,
};

struct ClassicPauseMenuActionPill {
    ClassicPauseMenuActionId id{ClassicPauseMenuActionId::resume};
    std::wstring label{};
    std::wstring shortcut_tag{};
    bool selected{false};
};

struct ClassicPauseMenuBuildInput {
    ClassicMatchFlowStage flow_stage{ClassicMatchFlowStage::playing};
    ClassicMatchPeriod flow_period{ClassicMatchPeriod::first_half};
    std::wstring stage_badge{};
    std::wstring difficulty_label{};
    std::wstring shader_label{};
    std::wstring sound_label{};
    std::wstring focus_loss_title{};
    std::wstring focus_loss_help{};
    std::wstring custom_message{};
    bool audio_muted{false};
    bool focus_loss{false};
    bool play_stopped{false};
    std::uint8_t selected_index{0u};
    bool active{true};
};

struct ClassicPauseMenuOverlayView {
    bool active{false};
    bool right_to_left{false};
    bool focus_loss{false};
    bool play_stopped{false};
    bool audio_muted{false};
    std::uint8_t selected_index{0u};
    std::wstring title{};
    std::wstring subtitle{};
    std::wstring stage_badge{};
    std::wstring summary_score_pill{};
    std::wstring summary_period_pill{};
    std::wstring summary_clock_pill{};
    std::wstring difficulty_pill{};
    std::wstring language_pill{};
    std::wstring shader_pill{};
    std::wstring mute_pill{};
    std::array<std::wstring, 3> top_summary_display_pills{};
    std::array<std::wstring, 4> config_display_pills{};
    std::array<ClassicPauseMenuActionPill, 6> actions{};
    std::wstring footer_hint{};
};

inline std::wstring classic_pause_period_label(
    const PhaseSessionState& session,
    ClassicMatchFlowStage flow_stage,
    ClassicMatchPeriod flow_period,
    ClassicLanguage lang) {
    if (flow_stage == ClassicMatchFlowStage::penalties) {
        return std::wstring(classic_cutin_pick(
            lang, L"PK", L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D", L"PK\u6226"));
    }
    if (flow_stage == ClassicMatchFlowStage::interval) {
        return std::wstring(classic_cutin_pick(
            lang, L"Halftime", L"\u0627\u0633\u062A\u0631\u0627\u062D\u0629", L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0"));
    }
    if (flow_stage == ClassicMatchFlowStage::finished ||
        session.phase == FieldSessionPhase::match_result_pending) {
        return std::wstring(classic_cutin_pick(
            lang, L"Full Time", L"\u0646\u0647\u0627\u064A\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629", L"\u8A66\u5408\u7D42\u4E86"));
    }
    const std::uint8_t p_raw = (session.lifecycle && session.lifecycle->period27 && *session.lifecycle->period27 <= 3u)
        ? *session.lifecycle->period27
        : static_cast<std::uint8_t>(flow_period == ClassicMatchPeriod::second_half ? 1u
            : (flow_period == ClassicMatchPeriod::extra_first_half ? 2u
            : (flow_period == ClassicMatchPeriod::extra_second_half ? 3u : 0u)));
    switch (p_raw) {
    case 1u:
        return std::wstring(classic_cutin_pick(
            lang, L"2nd Half", L"\u0627\u0644\u0634\u0648\u0637 \u0662", L"\u5F8C\u534A"));
    case 2u:
        return std::wstring(classic_cutin_pick(
            lang, L"ET 1", L"\u0625\u0636\u0627\u0641\u064A \u0661", L"\u5EF6\u9577\u524D\u534A"));
    case 3u:
        return std::wstring(classic_cutin_pick(
            lang, L"ET 2", L"\u0625\u0636\u0627\u0641\u064A \u0662", L"\u5EF6\u9577\u5F8C\u534A"));
    case 0u:
    default:
        return std::wstring(classic_cutin_pick(
            lang, L"1st Half", L"\u0627\u0644\u0634\u0648\u0637 \u0661", L"\u524D\u534A"));
    }
}

inline ClassicPauseMenuOverlayView build_classic_pause_menu_overlay_view(
    const MatchRuntimeState& state,
    const ClassicPauseMenuBuildInput& input,
    ClassicLanguage lang) {
    ClassicPauseMenuOverlayView out{};
    if (!input.active) {
        return out;
    }
    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;
    out.focus_loss = input.focus_loss;
    out.play_stopped = input.play_stopped;
    out.audio_muted = input.audio_muted;
    out.selected_index = static_cast<std::uint8_t>(std::min<unsigned>(input.selected_index, 5u));
    out.stage_badge = input.stage_badge;

    if (input.play_stopped) {
        out.title = std::wstring(classic_cutin_pick(
            lang, L"Play Stopped", L"\u062A\u0648\u0642\u0641 \u0627\u0644\u0644\u0639\u0628", L"\u518D\u751F\u505C\u6B62"));
    } else if (input.focus_loss && !input.focus_loss_title.empty()) {
        out.title = input.focus_loss_title;
    } else {
        out.title = std::wstring(classic_cutin_pick(
            lang, L"PAUSED", L"\u0625\u064A\u0642\u0627\u0641 \u0645\u0624\u0642\u062A", L"\u4E00\u6642\u505C\u6B62"));
    }

    if (!input.custom_message.empty()) {
        out.subtitle = input.custom_message;
    } else if (input.focus_loss && !input.focus_loss_help.empty()) {
        out.subtitle = input.focus_loss_help;
    } else {
        out.subtitle = std::wstring(classic_cutin_pick(
            lang,
            L"Choose an option below or press Space to resume",
            L"\u0627\u062E\u062A\u0631 \u0625\u062C\u0631\u0627\u0621\u064B \u0623\u062F\u0646\u0627\u0647 \u0623\u0648 \u0627\u0636\u063A\u0637 \u202ASpace\u202C \u0644\u0644\u0645\u062A\u0627\u0628\u0639\u0629",
            L"\u9805\u76EE\u3092\u9078\u629E\u3059\u308B\u304B Space \u3067\u518D\u958B"));
    }

    const auto& session = state.session;
    const unsigned home_goals = session.score ? session.score->left_goals : 0u;
    const unsigned away_goals = session.score ? session.score->right_goals : 0u;
    if (rtl) {
        out.summary_score_pill = L"\u0627\u0644\u0646\u062A\u064A\u062C\u0629 \u202A" +
            std::to_wstring(home_goals) + L" : " + std::to_wstring(away_goals) + L"\u202C";
    } else {
        out.summary_score_pill = std::wstring(classic_cutin_pick(
            lang, L"Score ", L"", L"\u30B9\u30B3\u30A2 ")) +
            std::to_wstring(home_goals) + L" : " + std::to_wstring(away_goals);
    }

    const std::uint8_t p_raw = (session.lifecycle && session.lifecycle->period27 && *session.lifecycle->period27 <= 3u)
        ? *session.lifecycle->period27
        : static_cast<std::uint8_t>(input.flow_period == ClassicMatchPeriod::second_half ? 1u
            : (input.flow_period == ClassicMatchPeriod::extra_first_half ? 2u
            : (input.flow_period == ClassicMatchPeriod::extra_second_half ? 3u : 0u)));
    const auto period_enum = (p_raw <= 3u)
        ? static_cast<ClassicMatchPeriod>(p_raw)
        : ClassicMatchPeriod::first_half;
    const std::uint16_t min_half = (p_raw >= 2u) ? std::uint16_t{90u} : std::uint16_t{180u};
    const std::uint16_t half_clock = std::max<std::uint16_t>(min_half, session.current.clock.remaining);
    const auto minute = classic_match_minute(period_enum, half_clock, session.current.clock.remaining);
    const auto formatted_min = format_classic_match_minute(minute);
    const std::wstring wmin(formatted_min.begin(), formatted_min.end());
    out.summary_period_pill = classic_pause_period_label(session, input.flow_stage, input.flow_period, lang);
    const std::uint16_t raw_clk = session.current.clock.remaining;
    if (rtl) {
        out.summary_clock_pill = L"\u0627\u0644\u0648\u0642\u062A \u202A" +
            std::to_wstring(raw_clk) + L" (" + wmin + L")\u202C";
    } else {
        out.summary_clock_pill = std::wstring(classic_cutin_pick(
            lang, L"Clock ", L"", L"\u6642\u9593 ")) +
            std::to_wstring(raw_clk) + L" (" + wmin + L")";
    }

    out.difficulty_pill = input.difficulty_label;
    out.language_pill = std::wstring(classic_cutin_pick(
        lang, L"English", L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629", L"\u65E5\u672C\u8A9E"));
    out.shader_pill = input.shader_label;
    out.mute_pill = input.sound_label;

    const std::array<std::wstring, 3> top_logical{
        out.summary_score_pill,
        out.summary_period_pill,
        out.summary_clock_pill,
    };
    const std::array<std::wstring, 4> cfg_logical{
        out.difficulty_pill,
        out.language_pill,
        out.shader_pill,
        out.mute_pill,
    };
    for (std::size_t i = 0u; i < 3u; ++i) {
        out.top_summary_display_pills[i] = rtl ? top_logical[2u - i] : top_logical[i];
    }
    for (std::size_t i = 0u; i < 4u; ++i) {
        out.config_display_pills[i] = rtl ? cfg_logical[3u - i] : cfg_logical[i];
    }

    auto make_tag = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    struct ActionDef {
        ClassicPauseMenuActionId id;
        std::wstring_view en;
        std::wstring_view ar;
        std::wstring_view ja;
        std::wstring_view tag;
    };
    const std::array<ActionDef, 6> defs{{
        {ClassicPauseMenuActionId::resume,
         L"Resume",
         L"\u0627\u0633\u062A\u0626\u0646\u0627\u0641",
         L"\u518D\u958B",
         L"Space"},
        {ClassicPauseMenuActionId::tactics_subs,
         L"Tactics & Subs",
         L"\u0627\u0644\u062A\u0643\u062A\u064A\u0643 \u0648\u0627\u0644\u062A\u0628\u062F\u064A\u0644",
         L"\u4F5C\u6226\u30FB\u4EA4\u4EE3",
         L"T"},
        {ClassicPauseMenuActionId::save_load,
         L"Save / Load",
         L"\u062D\u0641\u0638 / \u062A\u062D\u0645\u064A\u0644",
         L"\u30BB\u30FC\u30D6\u30FB\u30ED\u30FC\u30C9",
         L"F10"},
        {ClassicPauseMenuActionId::settings_audio,
         L"Settings / Audio",
         L"\u0627\u0644\u0625\u0639\u062F\u0627\u062F\u0627\u062A / \u0627\u0644\u0635\u0648\u062A",
         L"\u8A2D\u5B9A\u30FB\u30B5\u30A6\u30F3\u30C9",
         L"M"},
        {ClassicPauseMenuActionId::controls_help,
         L"Controls",
         L"\u0627\u0644\u062A\u062D\u0643\u0645",
         L"\u64CD\u4F5C\u8AAC\u660E",
         L"F1"},
        {ClassicPauseMenuActionId::return_title,
         L"Return to Title",
         L"\u0627\u0644\u0639\u0648\u062F\u0629 \u0644\u0644\u0639\u0646\u0648\u0627\u0646",
         L"\u30BF\u30A4\u30C8\u30EB\u3078\u623B\u308B",
         L"Title"},
    }};
    for (std::size_t i = 0u; i < 6u; ++i) {
        out.actions[i].id = defs[i].id;
        out.actions[i].label = std::wstring(classic_cutin_pick(lang, defs[i].en, defs[i].ar, defs[i].ja));
        if (defs[i].id == ClassicPauseMenuActionId::return_title) {
            out.actions[i].shortcut_tag = std::wstring(classic_cutin_pick(
                lang, L"Menu", L"\u0627\u0644\u0642\u0627\u0626\u0645\u0629", L"\u30E1\u30CB\u30E5\u30FC"));
        } else {
            out.actions[i].shortcut_tag = make_tag(defs[i].tag);
        }
        out.actions[i].selected = (i == static_cast<std::size_t>(out.selected_index));
    }

    out.footer_hint = std::wstring(classic_cutin_pick(
        lang,
        L"Arrows Choose \u00B7 Enter Confirm \u00B7 Space Resume",
        L"\u0627\u0644\u0623\u0633\u0647\u0645 \u0627\u062E\u062A\u064A\u0627\u0631 \u00B7 \u202AEnter\u202C \u062A\u0623\u0643\u064A\u062F \u00B7 \u202ASpace\u202C \u0627\u0633\u062A\u0626\u0646\u0627\u0641",
        L"\u5341\u5B57\u30AD\u30FC \u9078\u629E \u00B7 Enter \u6C7A\u5B9A \u00B7 Space \u518D\u958B"));
    return out;
}

struct ClassicStoryNextActionPill {
    std::wstring label{};
    std::wstring key_tag{};
    bool primary{false};
};

struct ClassicStoryIntermissionDecorView {
    bool right_to_left{false};
    bool speaker_on_display_left{true};
    ClassicTeamKit home_kit{};
    ClassicTeamKit rival_kit{};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::wstring speaker_direction_tag{};
    std::wstring stage_code_pill{};
    std::array<ClassicStoryNextActionPill, 3> story_actions{};
    std::array<ClassicStoryNextActionPill, 4> intro_actions{};
};

inline ClassicStoryIntermissionDecorView build_classic_story_intermission_decor_view(
    std::uint8_t stage0,
    const std::optional<ClassicSpritePackRenderer>& sprite_renderer,
    bool speaker_on_display_left,
    ClassicLanguage lang) {
    ClassicStoryIntermissionDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t clamped = std::min<std::uint8_t>(stage0, 33u);
    out.right_to_left = rtl;
    out.speaker_on_display_left = speaker_on_display_left;

    const auto kits = resolve_classic_stage_team_kits(sprite_renderer, clamped);
    out.home_kit = kits.home;
    out.rival_kit = kits.away;
    out.display_left_kit = rtl ? kits.away : kits.home;
    out.display_right_kit = rtl ? kits.home : kits.away;

    const std::wstring speaking_lbl(classic_cutin_pick(
        lang,
        L"Speaking",
        L"\u0627\u0644\u0645\u062A\u062D\u062F\u062B",
        L"\u767A\u8A00\u4E2D"));
    out.speaker_direction_tag = speaker_on_display_left
        ? (L"\u25C0 " + speaking_lbl)
        : (speaking_lbl + L" \u25B6");

    const std::wstring raw_code = L"S" + std::to_wstring(static_cast<unsigned>(clamped) + 1u) + L"/34";
    out.stage_code_pill = rtl ? (L"\u202A" + raw_code + L"\u202C") : raw_code;

    auto wrap_tag = [rtl](std::wstring_view tag) -> std::wstring {
        if (!rtl) {
            return std::wstring(tag);
        }
        return L"\u202A" + std::wstring(tag) + L"\u202C";
    };

    struct PillSpec {
        std::wstring_view en;
        std::wstring_view ar;
        std::wstring_view ja;
        std::wstring_view key;
        bool primary;
    };
    const std::array<PillSpec, 3> story_specs{{
        {L"Next", L"\u0627\u0644\u062A\u0627\u0644\u064A", L"\u6B21\u3078", L"Z/Enter", true},
        {L"Auto", L"\u062A\u0644\u0642\u0627\u0626\u064A", L"\u30AA\u30FC\u30C8", L"F4", false},
        {L"Skip", L"\u062A\u062E\u0637\u064A", L"\u30B9\u30AD\u30C3\u30D7", L"X", false},
    }};
    for (std::size_t col = 0u; col < 3u; ++col) {
        const auto& sp = story_specs[rtl ? (2u - col) : col];
        out.story_actions[col].label = std::wstring(classic_cutin_pick(lang, sp.en, sp.ar, sp.ja));
        out.story_actions[col].key_tag = wrap_tag(sp.key);
        out.story_actions[col].primary = sp.primary;
    }

    const std::array<PillSpec, 4> intro_specs{{
        {L"Kick Off", L"\u0627\u0628\u062F\u0623 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629", L"\u30AD\u30C3\u30AF\u30AA\u30D5", L"Enter", true},
        {L"Difficulty", L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629", L"\u96E3\u6613\u5EA6", L"D", false},
        {L"Language", L"\u0627\u0644\u0644\u063A\u0629", L"\u8A00\u8A9E", L"F2", false},
        {L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B", L"Esc", false},
    }};
    for (std::size_t col = 0u; col < 4u; ++col) {
        const auto& sp = intro_specs[rtl ? (3u - col) : col];
        out.intro_actions[col].label = std::wstring(classic_cutin_pick(lang, sp.en, sp.ar, sp.ja));
        out.intro_actions[col].key_tag = wrap_tag(sp.key);
        out.intro_actions[col].primary = sp.primary;
    }
    return out;
}

struct ClassicTacticsActionPill {
    std::wstring label{};
    std::wstring key_tag{};
    bool primary{false};
};

struct ClassicTacticsDrawerDecorInput {
    bool has_swap_pair{false};
    bool selecting_bench{false};
    std::wstring starter_pos{};
    std::wstring starter_label{};
    std::uint8_t starter_stamina_pct{0u};
    std::wstring bench_pos{};
    std::wstring bench_label{};
    std::uint8_t bench_stamina_pct{0u};
};

struct ClassicTacticsDrawerDecorView {
    bool right_to_left{false};
    bool has_swap_preview{false};
    bool selecting_bench{false};
    std::wstring swap_center_badge{};
    std::wstring display_left_swap_badge{};
    std::wstring display_right_swap_badge{};
    std::uint8_t display_left_stamina_pct{0u};
    std::uint8_t display_right_stamina_pct{0u};
    std::array<ClassicTacticsActionPill, 4> footer_actions{};
};

inline ClassicTacticsDrawerDecorView build_classic_tactics_drawer_decor_view(
    const ClassicTacticsDrawerDecorInput& input,
    ClassicLanguage lang) {
    ClassicTacticsDrawerDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.has_swap_preview = input.has_swap_pair;
    out.selecting_bench = input.selecting_bench;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    if (input.has_swap_pair) {
        const std::wstring out_tag(classic_cutin_pick(
            lang, L"OUT", L"\u062E\u0631\u0648\u062C", L"OUT"));
        const std::wstring in_tag(classic_cutin_pick(
            lang, L"IN", L"\u062F\u062E\u0648\u0644", L"IN"));
        const std::wstring st_pct = wrap_bidi(std::to_wstring(static_cast<unsigned>(input.starter_stamina_pct)) + L"%");
        const std::wstring bn_pct = wrap_bidi(std::to_wstring(static_cast<unsigned>(input.bench_stamina_pct)) + L"%");
        const std::wstring starter_line = out_tag + L" \u00B7 " + input.starter_label + L" \u00B7 " + st_pct;
        const std::wstring bench_line = in_tag + L" \u00B7 " + input.bench_label + L" \u00B7 " + bn_pct;

        out.display_left_swap_badge = rtl ? bench_line : starter_line;
        out.display_right_swap_badge = rtl ? starter_line : bench_line;
        out.display_left_stamina_pct = rtl ? input.bench_stamina_pct : input.starter_stamina_pct;
        out.display_right_stamina_pct = rtl ? input.starter_stamina_pct : input.bench_stamina_pct;
        out.swap_center_badge = rtl
            ? L"\u25C0 \u062A\u0628\u062F\u064A\u0644"
            : std::wstring(classic_cutin_pick(lang, L"Swap \u25B6", L"", L"\u4EA4\u4EE3 \u25B6"));
    }

    struct ActionSpec {
        std::wstring_view en;
        std::wstring_view ar;
        std::wstring_view ja;
        std::wstring_view key;
        bool primary;
    };
    const std::array<ActionSpec, 4> specs{{
        {L"Apply", L"\u062A\u0637\u0628\u064A\u0642", L"\u9069\u7528", L"Enter", true},
        {L"Swap", L"\u062A\u0628\u062F\u064A\u0644", L"\u4EA4\u4EE3", L"Z", false},
        {L"Reset", L"\u0625\u0639\u0627\u062F\u0629", L"\u521D\u671F\u5316", L"R", false},
        {L"Back", L"\u0631\u062C\u0648\u0639", L"\u623B\u308B", L"X/T", false},
    }};
    for (std::size_t col = 0u; col < 4u; ++col) {
        const auto& sp = specs[rtl ? (3u - col) : col];
        out.footer_actions[col].label = std::wstring(classic_cutin_pick(lang, sp.en, sp.ar, sp.ja));
        out.footer_actions[col].key_tag = wrap_bidi(sp.key);
        out.footer_actions[col].primary = sp.primary;
    }
    return out;
}

struct ClassicResultXpActionPill {
    std::wstring label{};
    std::wstring key_tag{};
    bool primary = false;
};

struct ClassicResultXpDecorInput {
    std::uint8_t stage_zero_based = 0u;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    bool decided_by_penalties = false;
    std::uint8_t pk_home = 0u;
    std::uint8_t pk_away = 0u;
    bool campaign_complete = false;
    bool leveled_up = false;
    std::uint16_t xp_gained = 0u;
    std::uint16_t goal_bonus_xp = 0u;
    std::uint8_t level_before = 1u;
    std::uint8_t level_after = 1u;
    std::uint8_t progress_pct = 0u;
    std::wstring home_team{};
    std::wstring away_team{};
};

struct ClassicResultXpDecorView {
    bool right_to_left = false;
    bool home_win = false;
    bool away_win = false;
    bool draw = false;
    bool leveled_up = false;
    bool campaign_complete = false;
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::wstring outcome_banner{};
    std::wstring score_pill{};
    std::wstring display_left_team{};
    std::wstring display_right_team{};
    std::wstring xp_bonus_pill{};
    std::wstring level_progress_badge{};
    std::array<ClassicResultXpActionPill, 3> footer_actions{};
};

inline ClassicResultXpDecorView build_classic_result_xp_decor_view(
    const std::optional<ClassicSpritePackRenderer>& sprite_pack,
    const ClassicResultXpDecorInput& input,
    ClassicLanguage lang) {
    ClassicResultXpDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.leveled_up = input.leveled_up;
    out.campaign_complete = input.campaign_complete;

    const auto kits = resolve_classic_stage_team_kits(sprite_pack, input.stage_zero_based);
    out.display_left_kit = rtl ? kits.away : kits.home;
    out.display_right_kit = rtl ? kits.home : kits.away;

    const std::wstring default_home(classic_cutin_pick(
        lang, L"YOUR TEAM", L"\u0641\u0631\u064A\u0642\u0643", L"\u81EA\u30C1\u30FC\u30E0"));
    const std::wstring default_away(classic_cutin_pick(
        lang, L"OPPONENT", L"\u0627\u0644\u062E\u0635\u0645", L"\u76F8\u624B\u30C1\u30FC\u30E0"));
    const std::wstring home_label = input.home_team.empty() ? default_home : input.home_team;
    const std::wstring away_label = input.away_team.empty() ? default_away : input.away_team;
    out.display_left_team = rtl ? away_label : home_label;
    out.display_right_team = rtl ? home_label : away_label;

    const bool decided_pk = input.decided_by_penalties && input.home_goals == input.away_goals;
    out.home_win = input.home_goals > input.away_goals || (decided_pk && input.pk_home > input.pk_away);
    out.away_win = input.home_goals < input.away_goals || (decided_pk && input.pk_home < input.pk_away);
    out.draw = !out.home_win && !out.away_win;

    if (input.campaign_complete) {
        out.outcome_banner = std::wstring(classic_cutin_pick(
            lang, L"CAMPAIGN CHAMPION", L"\u0628\u0637\u0644 \u0627\u0644\u0628\u0637\u0648\u0644\u0629", L"\u5927\u4F1A\u512A\u52DD"));
    } else if (out.home_win) {
        out.outcome_banner = std::wstring(classic_cutin_pick(
            lang, L"VICTORY", L"\u0641\u0648\u0632 \u0645\u0633\u062A\u062D\u0642", L"\u52DD\u5229"));
    } else if (out.away_win) {
        out.outcome_banner = std::wstring(classic_cutin_pick(
            lang, L"DEFEAT", L"\u062E\u0633\u0627\u0631\u0629", L"\u6557\u6226"));
    } else {
        out.outcome_banner = std::wstring(classic_cutin_pick(
            lang, L"DRAW", L"\u062A\u0639\u0627\u062F\u0644", L"\u5F15\u304D\u5206\u3051"));
    }

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    std::wstring score_core = std::to_wstring(static_cast<unsigned>(input.home_goals)) +
                            L" : " +
                            std::to_wstring(static_cast<unsigned>(input.away_goals));
    if (decided_pk) {
        score_core += L" (PK " +
                      std::to_wstring(static_cast<unsigned>(input.pk_home)) +
                      L"-" +
                      std::to_wstring(static_cast<unsigned>(input.pk_away)) +
                      L")";
    }
    out.score_pill = std::wstring(classic_cutin_pick(
                         lang, L"SCORE ", L"\u0627\u0644\u0646\u062A\u064A\u062C\u0629 ", L"\u30B9\u30B3\u30A2 ")) +
                     wrap_bidi(score_core);

    const std::uint16_t goal_bonus = input.goal_bonus_xp > 0u
        ? input.goal_bonus_xp
        : static_cast<std::uint16_t>(std::min<unsigned>(999u, static_cast<unsigned>(input.home_goals) * 20u));
    const std::wstring gb_w = std::to_wstring(static_cast<unsigned>(goal_bonus));
    const std::wstring xp_w = std::to_wstring(static_cast<unsigned>(input.xp_gained));
    if (rtl) {
        out.xp_bonus_pill = L"\u0645\u0643\u0627\u0641\u0623\u0629 \u0627\u0644\u0623\u0647\u062F\u0627\u0641 " +
                            wrap_bidi(L"+" + gb_w) +
                            L" \u00B7 \u0627\u0644\u062E\u0628\u0631\u0629 " +
                            wrap_bidi(L"+" + xp_w);
    } else if (lang == ClassicLanguage::japanese) {
        out.xp_bonus_pill = L"\u5F97\u70B9\u30DC\u30FC\u30CA\u30B9 +" + gb_w + L" \u00B7 XP +" + xp_w;
    } else {
        out.xp_bonus_pill = L"Goal Bonus +" + gb_w + L" \u00B7 XP +" + xp_w;
    }

    const std::uint8_t pct = std::min<std::uint8_t>(input.progress_pct, 100u);
    const std::uint8_t lv_before = std::max<std::uint8_t>(input.level_before, 1u);
    const std::uint8_t lv_after = std::max<std::uint8_t>(input.level_after, 1u);
    const std::wstring lv_num = (input.leveled_up && lv_before != lv_after)
        ? (std::to_wstring(static_cast<unsigned>(lv_before)) + L"\u2192" +
           std::to_wstring(static_cast<unsigned>(lv_after)))
        : std::to_wstring(static_cast<unsigned>(lv_after));
    const std::wstring pct_str = std::to_wstring(static_cast<unsigned>(pct)) + L"%";
    if (rtl) {
        out.level_progress_badge = L"\u0645\u0633\u062A\u0648\u0649 " + wrap_bidi(lv_num) +
                                   L" \u00B7 " + wrap_bidi(pct_str);
    } else {
        out.level_progress_badge = L"Lv " + lv_num + L" (" + pct_str + L")";
    }

    struct ActionSpec {
        std::wstring_view en;
        std::wstring_view ar;
        std::wstring_view ja;
        std::wstring_view key;
        bool primary;
    };
    const std::array<ActionSpec, 3> specs{{
        input.campaign_complete
            ? ActionSpec{L"Finish", L"\u0625\u0646\u0647\u0627\u0621", L"\u7D42\u4E86", L"Enter", true}
            : ActionSpec{L"Continue", L"\u0645\u062A\u0627\u0628\u0639\u0629", L"\u6B21\u3078", L"Enter", true},
        {L"Save", L"\u062D\u0641\u0638", L"\u4FDD\u5B58", L"F10", false},
        {L"Replay", L"\u0625\u0639\u0627\u062F\u0629", L"\u30EA\u30D7\u30EC\u30A4", L"F11", false},
    }};
    for (std::size_t col = 0u; col < 3u; ++col) {
        const auto& sp = specs[rtl ? (2u - col) : col];
        out.footer_actions[col].label = std::wstring(classic_cutin_pick(lang, sp.en, sp.ar, sp.ja));
        out.footer_actions[col].key_tag = wrap_bidi(sp.key);
        out.footer_actions[col].primary = sp.primary;
    }
    return out;
}

struct ClassicTitleModeCardView {
    std::wstring title{};
    std::wstring subtitle{};
    std::wstring badge{};
    bool active = false;
    bool is_rebirth = false;
};

struct ClassicTitleActionPill {
    std::wstring label{};
    std::wstring key_tag{};
    bool primary = false;
};

struct ClassicTitleModeDecorInput {
    agy::DifficultyProfileId difficulty_id = agy::DifficultyProfileId::original;
    std::wstring difficulty_badge{};
    bool mod_active = false;
    bool has_wav_audio_pack = false;
    std::size_t shader_count = 0u;
    std::uint8_t current_stage_one_based = 1u;
    std::uint8_t unlocked_stages = 1u;
    bool has_password_slot = false;
    std::wstring mod_title{};
};

struct ClassicTitleModeDecorView {
    bool right_to_left = false;
    bool rebirth_active = false;
    std::array<ClassicTitleModeCardView, 2> mode_cards{};
    std::wstring difficulty_pill{};
    std::wstring stage_slot_pill{};
    std::wstring language_pill{};
    std::wstring audio_source_pill{};
    std::wstring shader_count_pill{};
    std::array<ClassicTitleActionPill, 5> footer_actions{};
};

inline ClassicTitleModeDecorView build_classic_title_mode_decor_view(
    const ClassicTitleModeDecorInput& input,
    ClassicLanguage lang) {
    ClassicTitleModeDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    const bool rebirth = (input.difficulty_id != agy::DifficultyProfileId::original) ||
                         input.mod_active || (input.shader_count > 0u);
    out.rebirth_active = rebirth;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    const std::wstring active_tag(classic_cutin_pick(
        lang, L"ACTIVE", L"\u0645\u0641\u0639\u0651\u0644", L"\u9078\u629E\u4E2D"));
    const std::wstring diff_name = !input.difficulty_badge.empty()
        ? input.difficulty_badge
        : (input.difficulty_id == agy::DifficultyProfileId::original
               ? std::wstring(classic_cutin_pick(
                     lang, L"Classic Original", L"\u0643\u0644\u0627\u0633\u064A\u0643\u064A \u0623\u0635\u0644\u064A", L"\u6A19\u6E96\u30AA\u30EA\u30B8\u30CA\u30EB"))
               : (input.difficulty_id == agy::DifficultyProfileId::hard
                      ? std::wstring(classic_cutin_pick(lang, L"Hard", L"\u0635\u0639\u0628", L"\u30CF\u30FC\u30C9"))
                      : std::wstring(classic_cutin_pick(lang, L"Story", L"\u0627\u0644\u0642\u0635\u0629", L"\u30B9\u30C8\u30FC\u30EA\u30FC"))));

    ClassicTitleModeCardView classic_card{};
    classic_card.title = std::wstring(classic_cutin_pick(
        lang,
        L"Classic Original",
        L"\u0627\u0644\u0637\u0648\u0631 \u0627\u0644\u0643\u0644\u0627\u0633\u064A\u0643\u064A \u0627\u0644\u0623\u0635\u0644\u064A",
        L"\u30AF\u30E9\u30B7\u30C3\u30AF\u30AA\u30EA\u30B8\u30CA\u30EB"));
    classic_card.subtitle = std::wstring(classic_cutin_pick(
        lang,
        L"6502 Faithful \u00B7 Byte Parity",
        L"\u0645\u0637\u0627\u0628\u0642\u0629 \u0627\u0644\u0646\u0633\u062E\u0629 \u0627\u0644\u0623\u0635\u0644\u064A\u0629 \u202A6502\u202C",
        L"\u5B9F\u6A5F\u5FE0\u5B9F \u00B7 \u30D0\u30A4\u30C8\u5B8C\u5168\u4E00\u81F4"));
    classic_card.active = !rebirth;
    classic_card.is_rebirth = false;
    classic_card.badge = classic_card.active
        ? (L"\u2713 " + active_tag)
        : std::wstring(classic_cutin_pick(lang, L"Original", L"\u0623\u0635\u0644\u064A", L"\u539F\u4F5C\u6A19\u6E96"));

    ClassicTitleModeCardView rebirth_card{};
    rebirth_card.title = std::wstring(classic_cutin_pick(
        lang,
        L"Rebirth Showcase",
        L"\u0646\u0633\u062E\u0629 \u0627\u0644\u062A\u0637\u0648\u064A\u0631 \u0648\u0627\u0644\u0625\u0636\u0627\u0641\u0627\u062A",
        L"\u30EA\u30D0\u30FC\u30B9\u62E1\u5F35\u30E2\u30FC\u30C9"));
    rebirth_card.subtitle = (input.mod_active && !input.mod_title.empty())
        ? input.mod_title
        : std::wstring(classic_cutin_pick(
              lang,
              L"Mods \u00B7 GLSL Shaders \u00B7 Audio",
              L"\u0625\u0636\u0627\u0641\u0627\u062A \u00B7 \u0645\u0624\u062B\u0631\u0627\u062A \u202AGLSL\u202C \u00B7 \u0635\u0648\u062A",
              L"\u30E2\u30C3\u30C9 \u00B7 GLSL \u00B7 \u97F3\u58F0\u5F37\u5316"));
    rebirth_card.active = rebirth;
    rebirth_card.is_rebirth = true;
    rebirth_card.badge = rebirth_card.active
        ? (L"\u2713 " + diff_name)
        : std::wstring(classic_cutin_pick(
              lang, L"Story / Hard", L"\u0642\u0635\u0629 / \u0635\u0639\u0628", L"\u30B9\u30C8\u30FC\u30EA\u30FC / \u9AD8\u96E3\u6613\u5EA6"));

    out.mode_cards[0] = rtl ? rebirth_card : classic_card;
    out.mode_cards[1] = rtl ? classic_card : rebirth_card;

    out.difficulty_pill = diff_name;
    const std::uint8_t cur_stg = std::clamp<std::uint8_t>(input.current_stage_one_based, 1u, 34u);
    const std::uint8_t unl_stg = std::clamp<std::uint8_t>(input.unlocked_stages, 1u, 34u);
    const std::wstring stg_ratio = wrap_bidi(
        std::to_wstring(static_cast<unsigned>(cur_stg)) + L"/34");
    const std::wstring unl_s = wrap_bidi(std::to_wstring(static_cast<unsigned>(unl_stg)));
    const std::wstring slot_state(input.has_password_slot
        ? classic_cutin_pick(lang, L"Slot Ready", L"\u062C\u0627\u0647\u0632", L"\u4FDD\u5B58\u6E08")
        : classic_cutin_pick(lang, L"Fresh", L"\u062C\u062F\u064A\u062F", L"\u65B0\u898F"));
    if (rtl) {
        out.stage_slot_pill = L"\u0645\u0631\u062D\u0644\u0629 " + stg_ratio + L" (" + unl_s + L") \u00B7 " + slot_state;
    } else if (lang == ClassicLanguage::japanese) {
        out.stage_slot_pill = L"\u30B9\u30C6\u30FC\u30B8 " + stg_ratio + L" \u00B7 " + slot_state;
    } else {
        out.stage_slot_pill = L"Stage " + stg_ratio + L" \u00B7 " + slot_state;
    }

    out.language_pill = std::wstring(classic_cutin_pick(
        lang, L"EN", L"\u0639\u0631\u0628\u064A (\u202ARTL\u202C)", L"\u65E5\u672C\u8A9E"));

    out.audio_source_pill = input.has_wav_audio_pack
        ? std::wstring(classic_cutin_pick(
              lang,
              L"WAV Pack",
              L"\u062D\u0632\u0645\u0629 \u202AWAV\u202C",
              L"WAV\u30D1\u30C3\u30AF"))
        : std::wstring(classic_cutin_pick(
              lang,
              L"NES Synth",
              L"\u0645\u0648\u0644\u0651\u062F \u202ANES\u202C",
              L"NES\u97F3\u6E90"));

    const std::wstring sh_cnt = wrap_bidi(
        std::to_wstring(input.shader_count) + (input.shader_count > 0u ? L" GLSL" : L" (NES)"));
    if (input.shader_count > 0u) {
        if (rtl) {
            out.shader_count_pill = L"\u0645\u0638\u0647\u0631 " + sh_cnt;
        } else if (lang == ClassicLanguage::japanese) {
            out.shader_count_pill = L"\u30B7\u30A7\u30FC\u30C0\u30FC " + sh_cnt;
        } else {
            out.shader_count_pill = sh_cnt;
        }
    } else {
        out.shader_count_pill = std::wstring(classic_cutin_pick(
            lang, L"0 (NES)", L"\u0623\u0635\u0644\u064A \u202A0\u202C", L"\u6A19\u6E96 0 (NES)"));
    }

    struct ActionSpec {
        std::wstring_view en;
        std::wstring_view ar;
        std::wstring_view ja;
        std::wstring_view key;
        bool primary;
    };
    const std::array<ActionSpec, 5> specs{{
        {L"Start", L"\u0627\u0628\u062F\u0623", L"\u958B\u59CB", L"Enter", true},
        {L"Load", L"\u062A\u062D\u0645\u064A\u0644", L"\u8AAD\u8FBC", L"F10", false},
        {L"Password", L"\u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631", L"\u5FA9\u6D3B\u546A\u6587", L"P", false},
        {L"Language", L"\u0627\u0644\u0644\u063A\u0629", L"\u8A00\u8A9E", L"F2", false},
        {L"Mods", L"\u0627\u0644\u0625\u0636\u0627\u0641\u0627\u062A", L"\u30E2\u30C3\u30C9", L"M", false},
    }};
    for (std::size_t col = 0u; col < 5u; ++col) {
        const auto& sp = specs[rtl ? (4u - col) : col];
        out.footer_actions[col].label = std::wstring(classic_cutin_pick(lang, sp.en, sp.ar, sp.ja));
        out.footer_actions[col].key_tag = wrap_bidi(sp.key);
        out.footer_actions[col].primary = sp.primary;
    }
    return out;
}

struct ClassicReplaySaveFooterPill {
    std::wstring label{};
    std::wstring key_tag{};
    bool primary = false;
};

struct ClassicReplayScrubberDecorView {
    bool right_to_left = false;
    bool playing = false;
    std::wstring playback_status_pill{};
    std::wstring frame_counter_pill{};
    std::array<ClassicReplaySaveFooterPill, 4> controls{};
};

inline ClassicReplayScrubberDecorView build_classic_replay_scrubber_decor_view(
    std::uint32_t current_frame_zero_based,
    std::uint32_t total_frames,
    bool playing,
    const std::wstring& speed_badge,
    ClassicLanguage lang) {
    ClassicReplayScrubberDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.playing = playing;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    const std::wstring spd = speed_badge.empty() ? std::wstring(L"1.0x") : speed_badge;
    const std::wstring state_lbl(playing
        ? classic_cutin_pick(lang, L"Playing", L"\u064A\u0639\u0645\u0644", L"\u518D\u751F\u4E2D")
        : classic_cutin_pick(lang, L"Paused", L"\u0645\u062A\u0648\u0642\u0641", L"\u4E00\u6642\u505C\u6B62"));
    out.playback_status_pill = state_lbl + L" \u00B7 " + wrap_bidi(spd);

    const std::uint32_t cur_one = total_frames > 0u
        ? std::min<std::uint32_t>(current_frame_zero_based + 1u, total_frames)
        : 0u;
    const std::wstring ratio = std::to_wstring(cur_one) + L"/" + std::to_wstring(total_frames);
    out.frame_counter_pill = std::wstring(classic_cutin_pick(
        lang, L"Frame ", L"\u0625\u0637\u0627\u0631 ", L"\u30D5\u30EC\u30FC\u30E0 ")) +
        wrap_bidi(ratio);

    struct CtrlSpec {
        std::wstring_view en;
        std::wstring_view ar;
        std::wstring_view ja;
        std::wstring_view key;
        bool primary;
    };
    const std::array<CtrlSpec, 4> specs{{
        playing
            ? CtrlSpec{L"Pause", L"\u0625\u064A\u0642\u0627\u0641", L"\u505C\u6B62", L"Space", true}
            : CtrlSpec{L"Play", L"\u062A\u0634\u063A\u064A\u0644", L"\u518D\u751F", L"Space", true},
        {L"Step", L"\u062E\u0637\u0648\u0629", L"\u30B3\u30DE\u9001\u308A", L"\u2192", false},
        {L"Speed", L"\u0627\u0644\u0633\u0631\u0639\u0629", L"\u901F\u5EA6", L"F", false},
        {L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B", L"Esc", false},
    }};
    for (std::size_t col = 0u; col < 4u; ++col) {
        const auto& sp = specs[rtl ? (3u - col) : col];
        out.controls[col].label = std::wstring(classic_cutin_pick(lang, sp.en, sp.ar, sp.ja));
        out.controls[col].key_tag = wrap_bidi(sp.key);
        out.controls[col].primary = sp.primary;
    }
    return out;
}

struct ClassicSaveBrowserDecorView {
    bool right_to_left = false;
    bool is_load_mode = true;
    std::array<ClassicReplaySaveFooterPill, 4> footer_actions{};
};

inline ClassicSaveBrowserDecorView build_classic_save_browser_decor_view(
    bool is_load_mode,
    ClassicLanguage lang) {
    ClassicSaveBrowserDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.is_load_mode = is_load_mode;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    struct SaveSpec {
        std::wstring_view en;
        std::wstring_view ar;
        std::wstring_view ja;
        std::wstring_view key;
        bool primary;
    };
    const std::array<SaveSpec, 4> specs{{
        {L"Load", L"\u062A\u062D\u0645\u064A\u0644", L"\u8AAD\u8FBC", L"Enter", is_load_mode},
        {L"Save", L"\u062D\u0641\u0638", L"\u4FDD\u5B58", L"F5", !is_load_mode},
        {L"Delete", L"\u062D\u0630\u0641", L"\u524A\u9664", L"Del", false},
        {L"Back", L"\u0631\u062C\u0648\u0639", L"\u623B\u308B", L"Esc", false},
    }};
    for (std::size_t col = 0u; col < 4u; ++col) {
        const auto& sp = specs[rtl ? (3u - col) : col];
        out.footer_actions[col].label = std::wstring(classic_cutin_pick(lang, sp.en, sp.ar, sp.ja));
        out.footer_actions[col].key_tag = wrap_bidi(sp.key);
        out.footer_actions[col].primary = sp.primary;
    }
    return out;
}

struct ClassicLiveHudCarrierInput {
    std::uint8_t stage_zero_based = 0u;
    std::uint8_t carrier_slot = 255u;
    std::uint8_t side = 0u;
    std::uint8_t player_type = 0u;
    std::uint16_t stamina = 0u;
    std::uint16_t max_stamina = 999u;
    bool low_guts_preview = false;
    std::wstring carrier_name{};
};

struct ClassicLiveHudCarrierView {
    bool active = false;
    bool right_to_left = false;
    bool home_possession = true;
    bool low_guts = false;
    std::uint8_t stamina_pct = 0u;
    ClassicTeamKit carrier_kit{};
    std::wstring role_tag{};
    std::wstring name_line{};
    std::wstring guts_badge{};
};

struct ClassicLiveHudToastView {
    bool active = false;
    bool right_to_left = false;
    bool boss_active = false;
    bool weather_active = false;
    bool shader_active = false;
    std::wstring badge_pill{};
    std::wstring primary_line{};
    std::wstring secondary_line{};
};

inline ClassicCutInRect compute_classic_live_hud_carrier_rect(
    int pitch_x,
    int pitch_y,
    int pitch_w,
    int pitch_h,
    bool rtl,
    bool avoid_perf_hud = false) noexcept {
    const int cw = std::min(220, std::max(168, (pitch_w * 34) / 100));
    const int ch = 36;
    const int margin = 8;
    const int x = rtl ? (pitch_x + pitch_w - margin - cw) : (pitch_x + margin);
    const int y = pitch_y + std::max(margin, pitch_h - margin - ch - (avoid_perf_hud ? 28 : 0));
    return ClassicCutInRect{x, y, cw, ch};
}

inline ClassicCutInRect compute_classic_live_hud_toast_rect(
    int pitch_x,
    int pitch_y,
    int pitch_w,
    bool rtl,
    bool has_etoast = false,
    bool has_boss_banner = false,
    bool has_ticker = false) noexcept {
    const int tw = std::min(248, std::max(180, (pitch_w * 36) / 100));
    const int th = 36;
    const int margin = 10;
    const int x = rtl ? (pitch_x + pitch_w - margin - tw) : (pitch_x + margin);
    int y = pitch_y + 8;
    if (has_boss_banner) {
        y = has_ticker ? (pitch_y + 108) : (pitch_y + 68);
    } else if (has_etoast) {
        y = pitch_y + 36;
    }
    return ClassicCutInRect{x, y, tw, th};
}

inline ClassicLiveHudCarrierView build_classic_live_hud_carrier_view(
    const std::optional<ClassicSpritePackRenderer>& sprite_pack,
    const ClassicLiveHudCarrierInput& input,
    ClassicLanguage lang) {
    ClassicLiveHudCarrierView out{};
    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.right_to_left = rtl;
    out.home_possession = (input.carrier_slot < 11u) || (input.carrier_slot >= 22u && input.side == 0u);
    const bool is_gk = (input.carrier_slot == 0u || input.carrier_slot == 11u);

    const auto kits = resolve_classic_stage_team_kits(sprite_pack, input.stage_zero_based);
    out.carrier_kit = out.home_possession ? kits.home : kits.away;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    if (is_gk) {
        out.role_tag = std::wstring(classic_cutin_pick(
            lang, L"GK", L"\u062D\u0627\u0631\u0633", L"GK"));
    } else if (out.home_possession) {
        out.role_tag = std::wstring(classic_cutin_pick(
            lang, L"HOME", L"\u0641\u0631\u064A\u0642\u0643", L"\u5473\u65B9"));
    } else {
        out.role_tag = std::wstring(classic_cutin_pick(
            lang, L"AWAY", L"\u0627\u0644\u062E\u0635\u0645", L"\u76F8\u624B"));
    }

    const std::uint16_t eff_stam = input.low_guts_preview
        ? std::min<std::uint16_t>(input.stamina > 0u ? input.stamina : std::uint16_t{64u}, std::uint16_t{64u})
        : input.stamina;
    const std::uint16_t cap = std::max<std::uint16_t>(input.max_stamina, 1u);
    const unsigned pct_u = std::clamp<unsigned>((static_cast<unsigned>(eff_stam) * 100u) / cap, 0u, 100u);
    out.stamina_pct = static_cast<std::uint8_t>(pct_u);
    out.low_guts = input.low_guts_preview || (out.stamina_pct <= 25u);

    if (!input.carrier_name.empty()) {
        out.name_line = input.carrier_name;
    } else {
        const std::wstring num_s = wrap_bidi(L"#" + std::to_wstring(static_cast<unsigned>(input.player_type)));
        out.name_line = std::wstring(classic_cutin_pick(
                            lang, L"Player ", L"\u0644\u0627\u0639\u0628 ", L"\u9078\u624B ")) +
                        num_s;
    }

    const std::wstring guts_s = wrap_bidi(std::to_wstring(static_cast<unsigned>(eff_stam)));
    out.guts_badge = std::wstring(classic_cutin_pick(
                         lang, L"GUTS ", L"\u0627\u0644\u0637\u0627\u0642\u0629 ", L"\u30AC\u30C3\u30C4 ")) +
                     guts_s;
    return out;
}

inline ClassicLiveHudToastView build_classic_live_hud_toast_view(
    StadiumWeatherKind weather_kind,
    bool boss_active,
    std::wstring_view boss_title,
    bool custom_shader_active,
    std::wstring_view shader_label,
    ClassicLanguage lang) {
    ClassicLiveHudToastView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.boss_active = boss_active;
    out.weather_active = (weather_kind != StadiumWeatherKind::clear);
    out.shader_active = custom_shader_active && !shader_label.empty();
    out.active = out.boss_active || out.weather_active || out.shader_active;
    if (!out.active) {
        return out;
    }

    const std::wstring wlbl = localized_stadium_weather_label(weather_kind, lang);
    if (out.boss_active) {
        out.badge_pill = std::wstring(classic_cutin_pick(
            lang, L"BOSS FX", L"\u0644\u062D\u0638\u0629 \u062D\u0627\u0633\u0645\u0629", L"\u30DC\u30B9\u6F14\u51FA"));
        out.primary_line = boss_title.empty() ? wlbl : std::wstring(boss_title);
    } else if (out.weather_active) {
        out.badge_pill = std::wstring(classic_cutin_pick(
            lang, L"WEATHER", L"\u0627\u0644\u0637\u0642\u0633", L"\u5929\u5019"));
        out.primary_line = wlbl;
    } else {
        out.badge_pill = std::wstring(classic_cutin_pick(
            lang, L"SHADER", L"\u0627\u0644\u0645\u0638\u0647\u0631", L"\u30B7\u30A7\u30FC\u30C0\u30FC"));
        out.primary_line = std::wstring(shader_label);
    }

    if (out.weather_active && out.shader_active) {
        out.secondary_line = wlbl + L" \u00B7 " + std::wstring(shader_label);
    } else if (out.weather_active) {
        out.secondary_line = std::wstring(classic_cutin_pick(
            lang, L"Stadium FX Active", L"\u0645\u0624\u062B\u0631\u0627\u062A \u0627\u0644\u0645\u0644\u0639\u0628 \u0645\u0641\u0639\u0651\u0644\u0629", L"\u30B9\u30BF\u30B8\u30A2\u30E0\u6F14\u51FA"));
    } else if (out.shader_active) {
        out.secondary_line = std::wstring(shader_label);
    } else {
        out.secondary_line = std::wstring(classic_cutin_pick(
            lang, L"Rebirth Overdrive", L"\u0646\u0638\u0627\u0645 \u0627\u0644\u062A\u0637\u0648\u064A\u0631", L"\u30EA\u30D0\u30FC\u30B9\u6F14\u51FA"));
    }
    return out;
}

enum class ClassicDuelClashOutcomeKind : std::uint8_t {
    clash = 0u,
    saved = 1u,
    deflected = 2u,
    goal = 3u,
    breakthrough = 4u,
};

struct ClassicDuelClashOutcomeInput {
    bool active{false};
    bool is_keeper_duel{false};
    bool is_special_move{false};
    bool goal_celebration{false};
    bool is_keeper_outlet{false};
    bool is_stunned_keeper{false};
    bool attacker_on_display_left{true};
    bool left_is_home{true};
    std::uint16_t attacker_power{200u};
    std::uint16_t defender_power{180u};
    std::uint8_t left_power_pct{50u};
    std::uint8_t stage_zero_based{0u};
    std::optional<ClassicDuelCutInBeatKind> beat_kind{};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    ClassicLanguage language{ClassicLanguage::english};
};

struct ClassicDuelClashOutcomeView {
    bool active{false};
    bool right_to_left{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    ClassicDuelClashOutcomeKind kind{ClassicDuelClashOutcomeKind::clash};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    ClassicTeamKit attacker_kit{};
    ClassicTeamKit defender_kit{};
    ClassicRgbaColor accent_color{242u, 202u, 82u, 255u};
    std::wstring direction_chevron{};
    std::wstring move_power_pill{};
    std::wstring outcome_pill{};
    std::wstring clash_delta_tag{};
    std::wstring left_role_badge{};
    std::wstring right_role_badge{};
};

inline ClassicDuelClashOutcomeView build_classic_duel_clash_outcome_view(
    const ClassicDuelClashOutcomeInput& input) {
    ClassicDuelClashOutcomeView out{};
    const ClassicLanguage lang = input.language;
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    if (!input.active) {
        return out;
    }

    out.active = true;
    const std::uint8_t stage0 = std::min<std::uint8_t>(input.stage_zero_based, 33u);
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stage0) + 3u) % classic_team_kit_count);
    const ClassicTeamKit home_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(0u, false)
        : default_team_kit(0u, false);
    const ClassicTeamKit away_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(away_id, away_id == 0u)
        : default_team_kit(away_id, away_id == 0u);

    out.display_left_kit = input.left_is_home ? home_kit : away_kit;
    out.display_right_kit = input.left_is_home ? away_kit : home_kit;
    out.attacker_kit = input.attacker_on_display_left ? out.display_left_kit : out.display_right_kit;
    out.defender_kit = input.attacker_on_display_left ? out.display_right_kit : out.display_left_kit;

    out.direction_chevron = input.attacker_on_display_left ? L"\u25B6" : L"\u25C0";

    const std::uint8_t atk_pwr_pct = input.attacker_on_display_left
        ? input.left_power_pct
        : static_cast<std::uint8_t>(100u - std::min<unsigned>(100u, input.left_power_pct));

    const auto beat = input.beat_kind.value_or(ClassicDuelCutInBeatKind::none);
    if (input.goal_celebration || beat == ClassicDuelCutInBeatKind::goal_celebration) {
        out.kind = ClassicDuelClashOutcomeKind::goal;
        out.accent_color = ClassicRgbaColor{242u, 202u, 82u, 255u};
        out.outcome_pill = std::wstring(classic_cutin_pick(
            lang, L"GOAL!", L"\u0647\u062F\u0641!", L"\u30B4\u30FC\u30EB\uFF01"));
    } else if (input.is_stunned_keeper || beat == ClassicDuelCutInBeatKind::stunned_keeper) {
        out.kind = ClassicDuelClashOutcomeKind::deflected;
        out.accent_color = ClassicRgbaColor{246u, 162u, 72u, 255u};
        out.outcome_pill = std::wstring(classic_cutin_pick(
            lang, L"DEFLECTED", L"\u0625\u0628\u0639\u0627\u062F \u0645\u0631\u062A\u062F", L"\u5F3E\u304D\u8FD4\u3057"));
    } else if (input.is_keeper_outlet || beat == ClassicDuelCutInBeatKind::keeper_outlet) {
        out.kind = ClassicDuelClashOutcomeKind::saved;
        out.accent_color = ClassicRgbaColor{110u, 235u, 168u, 255u};
        out.outcome_pill = std::wstring(classic_cutin_pick(
            lang, L"SAVED", L"\u062A\u0635\u062F\u0651\u064A \u062D\u0627\u0633\u0645", L"\u30BB\u30FC\u30D6\uFF01"));
    } else if (input.is_keeper_duel || beat == ClassicDuelCutInBeatKind::keeper_duel) {
        if (atk_pwr_pct < 55u) {
            out.kind = ClassicDuelClashOutcomeKind::saved;
            out.accent_color = ClassicRgbaColor{110u, 235u, 168u, 255u};
            out.outcome_pill = std::wstring(classic_cutin_pick(
                lang, L"SAVED", L"\u062A\u0635\u062F\u0651\u064A \u062D\u0627\u0633\u0645", L"\u30BB\u30FC\u30D6\uFF01"));
        } else {
            out.kind = ClassicDuelClashOutcomeKind::deflected;
            out.accent_color = ClassicRgbaColor{246u, 162u, 72u, 255u};
            out.outcome_pill = std::wstring(classic_cutin_pick(
                lang, L"DEFLECTED", L"\u0625\u0628\u0639\u0627\u062F \u0645\u0631\u062A\u062F", L"\u5F3E\u304D\u8FD4\u3057"));
        }
    } else if (beat == ClassicDuelCutInBeatKind::defender_clash ||
               (!input.is_special_move && atk_pwr_pct >= 55u)) {
        out.kind = ClassicDuelClashOutcomeKind::breakthrough;
        out.accent_color = ClassicRgbaColor{112u, 226u, 246u, 255u};
        out.outcome_pill = std::wstring(classic_cutin_pick(
            lang, L"BREAKTHROUGH", L"\u0627\u062E\u062A\u0631\u0627\u0642", L"\u7A81\u7834\uFF01"));
    } else if (input.is_special_move) {
        out.kind = ClassicDuelClashOutcomeKind::clash;
        out.accent_color = ClassicRgbaColor{236u, 88u, 88u, 255u};
        out.outcome_pill = std::wstring(classic_cutin_pick(
            lang, L"SPECIAL CLASH", L"\u0635\u062F\u0627\u0645 \u062E\u0627\u0635", L"\u5FC5\u6BBA\u5BFE\u6C7A"));
    } else {
        out.kind = ClassicDuelClashOutcomeKind::clash;
        out.accent_color = ClassicRgbaColor{242u, 202u, 82u, 255u};
        out.outcome_pill = std::wstring(classic_cutin_pick(
            lang, L"DUEL CLASH", L"\u0645\u0648\u0627\u062C\u0647\u0629", L"\u4E00\u5BFE\u4E00"));
    }

    auto wrap_num = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    const std::wstring atk_pw_str = wrap_num(std::to_wstring(input.attacker_power));
    out.move_power_pill = std::wstring(classic_cutin_pick(
        lang, L"PWR ", L"\u0627\u0644\u0642\u0648\u0629 ", L"\u5A01\u529B ")) + atk_pw_str;

    const int delta = static_cast<int>(input.attacker_power) - static_cast<int>(input.defender_power);
    const std::wstring sign = (delta >= 0) ? L"+" : L"-";
    const std::wstring abs_str = std::to_wstring(std::abs(delta));
    out.clash_delta_tag = wrap_num(sign + abs_str);

    const auto role_for = [&](bool is_atk) -> std::wstring {
        if (is_atk) {
            return std::wstring(classic_cutin_pick(
                lang, L"ATK", L"\u0645\u0647\u0627\u062C\u0645", L"\u653B\u6483"));
        }
        if (input.is_keeper_duel || input.is_keeper_outlet || input.is_stunned_keeper) {
            return std::wstring(classic_cutin_pick(
                lang, L"GK", L"\u062D\u0627\u0631\u0633", L"\u30AD\u30FC\u30D1\u30FC"));
        }
        return std::wstring(classic_cutin_pick(
            lang, L"DEF", L"\u0645\u062F\u0627\u0641\u0639", L"\u5B88\u5099"));
    };
    out.left_role_badge = role_for(input.attacker_on_display_left);
    out.right_role_badge = role_for(!input.attacker_on_display_left);

    return out;
}

struct ClassicWidescreenStageGeometry {
    bool widescreen{false};
    bool right_to_left{false};
    bool rebirth_enhanced{false};
    int margin{26};
    int gutter{25};
    int pitch_x{26};
    int pitch_y{144};
    int pitch_w{575};
    int pitch_h{345};
    int sidebar_x{626};
    int sidebar_w{308};
    int footer_y{682};
    int footer_h{26};
};

inline ClassicWidescreenStageGeometry compute_classic_widescreen_stage_geometry(
    int canvas_w,
    bool rtl,
    bool rebirth_fx) noexcept {
    ClassicWidescreenStageGeometry out{};
    out.widescreen = (canvas_w > 1000);
    out.right_to_left = rtl;
    out.rebirth_enhanced = rebirth_fx;
    out.margin = 26;
    out.gutter = 25;
    out.pitch_y = 144;
    out.footer_y = 682;
    out.footer_h = 26;

    if (!out.widescreen || !rebirth_fx) {
        out.sidebar_w = 308;
        out.pitch_w = std::min(std::max(1, canvas_w - out.margin * 2 - out.gutter - out.sidebar_w), 860);
        out.pitch_h = std::max(1, (out.pitch_w * 3) / 5);
    } else {
        out.pitch_w = std::min(std::max(1, canvas_w - out.margin * 2 - out.gutter - 360), 840);
        out.pitch_h = std::max(1, (out.pitch_w * 3) / 5);
        out.sidebar_w = std::max(308, canvas_w - out.margin * 2 - out.gutter - out.pitch_w);
    }
    out.pitch_x = rtl ? (out.margin + out.sidebar_w + out.gutter) : out.margin;
    out.sidebar_x = rtl ? out.margin : (out.pitch_x + out.pitch_w + out.gutter);
    return out;
}

struct ClassicWidescreenLegendCardView {
    bool active{false};
    bool widescreen{false};
    bool right_to_left{false};
    bool open_play{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    ClassicRgbaColor accent_color{242u, 202u, 82u, 255u};
    std::wstring header_label{};
    std::wstring aspect_chip{};
};

inline ClassicWidescreenLegendCardView build_classic_widescreen_legend_card_view(
    bool widescreen,
    bool open_play,
    ClassicLanguage lang) {
    ClassicWidescreenLegendCardView out{};
    const bool rtl = is_classic_rtl(lang);
    out.active = true;
    out.widescreen = widescreen;
    out.right_to_left = rtl;
    out.open_play = open_play;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    out.accent_color = open_play
        ? ClassicRgbaColor{96u, 214u, 255u, 255u}
        : ClassicRgbaColor{242u, 202u, 82u, 255u};
    out.header_label = open_play
        ? std::wstring(classic_cutin_pick(
            lang, L"PLAY CONTROLS", L"\u0623\u0632\u0631\u0627\u0631 \u0627\u0644\u0644\u0639\u0628", L"\u64CD\u4F5C\u30AC\u30A4\u30C9"))
        : std::wstring(classic_cutin_pick(
            lang, L"MENU CONTROLS", L"\u0623\u0632\u0631\u0627\u0631 \u0627\u0644\u0642\u0627\u0626\u0645\u0629", L"\u30E1\u30CB\u30E5\u30FC\u64CD\u4F5C"));
    out.aspect_chip = widescreen
        ? std::wstring(classic_cutin_pick(
            lang, L"16:9 WIDE", L"\u0639\u0631\u064A\u0636 \u202A16:9\u202C", L"\u30EF\u30A4\u30C9 16:9"))
        : std::wstring(classic_cutin_pick(
            lang, L"4:3 CLASSIC", L"\u0643\u0644\u0627\u0633\u064A\u0643\u064A \u202A4:3\u202C", L"4:3 \u30AF\u30E9\u30B7\u30C3\u30AF"));
    return out;
}

struct ClassicSettingsFooterActionPill {
    std::wstring label{};
    std::wstring keycap{};
    std::wstring full_text{};
    bool highlight{false};
    bool danger_or_mute{false};
};

struct ClassicSettingsControlsDecorView {
    bool right_to_left{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    bool is_wav_pack{false};
    bool muted{false};
    bool rebirth_unlocked{false};
    std::uint8_t bgm_pct{100u};
    std::uint8_t sfx_pct{100u};
    std::wstring audio_source_pill{};
    std::wstring bgm_pct_badge{};
    std::wstring sfx_pct_badge{};
    std::wstring shader_pill{};
    std::wstring language_pill{};
    std::wstring difficulty_pill{};
    std::array<ClassicSettingsFooterActionPill, 4> settings_footer_actions{};
    std::array<ClassicSettingsFooterActionPill, 4> controls_footer_actions{};
};

inline ClassicSettingsControlsDecorView build_classic_settings_controls_decor_view(
    const ClassicAudioMixer& mixer,
    std::wstring_view shader_label,
    std::wstring_view difficulty_label,
    bool rebirth_unlocked,
    ClassicLanguage lang) {
    ClassicSettingsControlsDecorView out{};
    const bool rtl = is_classic_rtl(lang);
    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    out.muted = mixer.is_muted();
    out.rebirth_unlocked = rebirth_unlocked;
    out.bgm_pct = static_cast<std::uint8_t>(std::clamp<int>(
        static_cast<int>(mixer.bgm_volume() * 100.0f + 0.5f), 0, 100));
    out.sfx_pct = static_cast<std::uint8_t>(std::clamp<int>(
        static_cast<int>(mixer.sfx_volume() * 100.0f + 0.5f), 0, 100));

    const auto pack_info = mixer.loaded_pack_info();
    out.is_wav_pack = (pack_info && !pack_info->pack_name.empty());
    out.audio_source_pill = out.is_wav_pack
        ? std::wstring(classic_cutin_pick(
            lang, L"WAV PACK", L"\u062D\u0632\u0645\u0629 \u202AWAV\u202C", L"WAV\u30D1\u30C3\u30AF"))
        : std::wstring(classic_cutin_pick(
            lang, L"NES 4-CH", L"\u0645\u0648\u0644\u0651\u062F \u202A4CH\u202C", L"NES 4ch\u97F3\u6E90"));

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    out.bgm_pct_badge = wrap_bidi(std::to_wstring(out.bgm_pct) + L"%");
    out.sfx_pct_badge = wrap_bidi(std::to_wstring(out.sfx_pct) + L"%");
    out.shader_pill = std::wstring(classic_cutin_pick(
        lang, L"FX ", L"\u0627\u0644\u0645\u0638\u0647\u0631 ", L"\u63CF\u753B ")) +
        wrap_bidi(shader_label);
    out.language_pill = std::wstring(classic_cutin_pick(
        lang, L"EN", L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629", L"\u65E5\u672C\u8A9E"));
    out.difficulty_pill = std::wstring(difficulty_label);

    auto make_pill = [&](std::wstring lbl, std::wstring key, bool hi, bool danger) {
        ClassicSettingsFooterActionPill p{};
        p.label = std::move(lbl);
        p.keycap = wrap_bidi(L"[" + key + L"]");
        p.full_text = p.label + L" " + p.keycap;
        p.highlight = hi;
        p.danger_or_mute = danger;
        return p;
    };

    const std::array<ClassicSettingsFooterActionPill, 4> s_logical{
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Apply", L"\u062A\u0637\u0628\u064A\u0642", L"\u9069\u7528")), L"Enter", true, false),
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Defaults", L"\u0627\u0641\u062A\u0631\u0627\u0636\u064A", L"\u521D\u671F\u5024")), L"R", false, false),
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Mute", L"\u0643\u062A\u0645", L"\u6D88\u97F3")), L"M", false, out.muted),
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B")), L"Esc", false, false),
    };
    const std::array<ClassicSettingsFooterActionPill, 4> c_logical{
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Rebind", L"\u062A\u0639\u064A\u064A\u0646", L"\u5272\u5F53")), L"Enter", true, false),
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Reset", L"\u0627\u0633\u062A\u0639\u0627\u062F\u0629", L"\u521D\u671F\u5316")), L"Del", false, false),
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Lang", L"\u0627\u0644\u0644\u063A\u0629", L"\u8A00\u8A9E")), L"F2", false, false),
        make_pill(std::wstring(classic_cutin_pick(
            lang, L"Close", L"\u0625\u063A\u0644\u0627\u0642", L"\u9589\u3058\u308B")), L"F1", false, false),
    };

    for (std::size_t i = 0u; i < 4u; ++i) {
        const std::size_t src = rtl ? (3u - i) : i;
        out.settings_footer_actions[i] = s_logical[src];
        out.controls_footer_actions[i] = c_logical[src];
    }
    return out;
}

struct ClassicCampaignCupNode {
    std::uint8_t cup_index{0u};
    std::uint8_t first_stage_one_based{1u};
    std::uint8_t last_stage_one_based{6u};
    bool active{false};
    bool completed{false};
    std::wstring cup_title{};
    std::wstring stage_span_tag{};
};

struct ClassicCampaignBracketStagePip {
    std::uint8_t stage_one_based{1u};
    bool selected{false};
    bool completed{false};
    bool unlocked{false};
    std::wstring num_tag{};
};

struct ClassicCampaignBracketFooterPill {
    std::wstring label{};
    std::wstring keycap{};
    std::wstring full_text{};
    bool primary{false};
};

struct ClassicCampaignBracketDecorInput {
    std::uint8_t selected_stage0{0u};
    std::uint8_t highest_unlocked0{0u};
    std::uint8_t current_campaign_stage0{0u};
    std::wstring difficulty_label{};
    bool rebirth_active{false};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    ClassicLanguage language{ClassicLanguage::english};
};

struct ClassicCampaignBracketDecorView {
    bool right_to_left{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    std::uint8_t selected_stage_one_based{1u};
    std::uint8_t active_cup_index{0u};
    std::uint8_t progress_pct{3u};
    ClassicTeamKit home_kit{};
    ClassicTeamKit rival_kit{};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::wstring header_title{};
    std::wstring stage_badge{};
    std::wstring status_pill{};
    std::wstring matchup_line{};
    std::wstring keeper_preview_tag{};
    std::wstring special_move_tag{};
    std::wstring tier_road_label{};
    std::array<ClassicCampaignCupNode, 5> cup_nodes{};
    std::vector<ClassicCampaignBracketStagePip> active_cup_pips{};
    std::array<ClassicCampaignBracketFooterPill, 4> footer_pills{};
};

inline ClassicCampaignBracketDecorView build_classic_campaign_bracket_decor_view(
    const ClassicCampaignBracketDecorInput& input) {
    ClassicCampaignBracketDecorView out{};
    const ClassicLanguage lang = input.language;
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t stg0 = std::min<std::uint8_t>(input.selected_stage0, 33u);
    const std::uint8_t unlocked_top = std::max(input.highest_unlocked0, input.current_campaign_stage0);
    const std::uint8_t cup_idx = classic_stage_competition_tier(stg0);

    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    out.selected_stage_one_based = static_cast<std::uint8_t>(stg0 + 1u);
    out.active_cup_index = cup_idx;
    out.progress_pct = static_cast<std::uint8_t>(std::min<unsigned>(
        100u, (static_cast<unsigned>(stg0) + 1u) * 100u / 34u));

    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stg0) + 3u) % classic_team_kit_count);
    out.home_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(0u, false)
        : default_team_kit(0u, false);
    out.rival_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(away_id, away_id == 0u)
        : default_team_kit(away_id, away_id == 0u);
    out.display_left_kit = rtl ? out.rival_kit : out.home_kit;
    out.display_right_kit = rtl ? out.home_kit : out.rival_kit;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    out.header_title = std::wstring(classic_cutin_pick(
        lang,
        L"CAMPAIGN ROAD TO WORLD CUP",
        L"\u0637\u0631\u064A\u0642 \u0627\u0644\u0628\u0637\u0648\u0644\u0629 \u0625\u0644\u0649 \u0643\u0623\u0633 \u0627\u0644\u0639\u0627\u0644\u0645",
        L"\u30EF\u30FC\u30EB\u30C9\u30AB\u30C3\u30D7\u3078\u306E\u9053"));

    out.stage_badge = std::wstring(classic_cutin_pick(
        lang, L"STAGE ", L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 ", L"\u7B2C")) +
        wrap_bidi(std::to_wstring(out.selected_stage_one_based) + L"/34");

    const bool sel_completed = (stg0 < input.current_campaign_stage0);
    const bool sel_unlocked = (stg0 <= unlocked_top);
    if (sel_completed) {
        out.status_pill = std::wstring(classic_cutin_pick(
            lang, L"\u2713 CLEARED", L"\u2713 \u0645\u0643\u062A\u0645\u0644", L"\u2713 \u30AF\u30EA\u30A2"));
    } else if (sel_unlocked) {
        out.status_pill = std::wstring(classic_cutin_pick(
            lang, L"OPEN", L"\u0645\u062A\u0627\u062D", L"\u958B\u653E"));
    } else {
        out.status_pill = std::wstring(classic_cutin_pick(
            lang, L"LOCKED", L"\u0645\u0642\u0641\u0644", L"\u30ED\u30C3\u30AF"));
    }

    const std::wstring home_lbl(classic_cutin_pick(
        lang, L"Nankatsu", L"\u0627\u0644\u0645\u062C\u062F", L"\u5357\u845B"));
    const std::wstring rival_lbl = std::wstring(classic_cutin_pick(
        lang, L"Rival #", L"\u0627\u0644\u062E\u0635\u0645 ", L"\u5BFE\u6226\u6821 ")) +
        wrap_bidi(std::to_wstring(out.selected_stage_one_based));
    out.matchup_line = rtl
        ? (home_lbl + L" \u25C0 " + rival_lbl)
        : (home_lbl + L" \u25B6 " + rival_lbl);

    const std::uint8_t gk_grade = static_cast<std::uint8_t>(std::min<unsigned>(99u, 64u + stg0));
    out.keeper_preview_tag = std::wstring(classic_cutin_pick(
        lang, L"GK Rating ", L"\u062A\u0642\u064A\u064A\u0645 \u0627\u0644\u062D\u0627\u0631\u0633 ", L"GK\u8A55\u4FA1 ")) +
        wrap_bidi(std::to_wstring(gk_grade));

    const unsigned move_ord = static_cast<unsigned>(stg0 % 3u) + 1u;
    out.special_move_tag = std::wstring(classic_cutin_pick(
        lang, L"Ace: ", L"\u0627\u0644\u0645\u0647\u0627\u0631\u0629: ", L"\u5FC5\u6BBA: ")) +
        classic_special_move_label(move_ord, lang);

    out.tier_road_label = std::wstring(classic_cutin_pick(
        lang, L"CUP BRACKET", L"\u0645\u0633\u0627\u0631 \u0627\u0644\u0628\u0637\u0648\u0644\u0629", L"\u30C8\u30FC\u30CA\u30E1\u30F3\u30C8"));

    struct CupBounds {
        std::uint8_t first1;
        std::uint8_t last1;
    };
    constexpr std::array<CupBounds, 5> kCups{{
        {1u, 6u},
        {7u, 13u},
        {14u, 19u},
        {20u, 26u},
        {27u, 34u},
    }};
    const std::array<std::wstring, 5> cup_titles{{
        std::wstring(classic_cutin_pick(
            lang, L"Rio Cup", L"\u0643\u0623\u0633 \u0631\u064A\u0648", L"\u30EA\u30AA\u30AB\u30C3\u30D7")),
        std::wstring(classic_cutin_pick(
            lang, L"High School", L"\u0627\u0644\u0645\u062F\u0627\u0631\u0633", L"\u9AD8\u6821\u9078\u624B\u6A29")),
        std::wstring(classic_cutin_pick(
            lang, L"National", L"\u0627\u0644\u0648\u0637\u0646\u064A\u0629", L"\u5168\u56FD\u5927\u4F1A")),
        std::wstring(classic_cutin_pick(
            lang, L"Europe Tour", L"\u062C\u0648\u0644\u0629 \u0623\u0648\u0631\u0648\u0628\u0627", L"\u6B27\u5DDE\u9060\u5F81")),
        std::wstring(classic_cutin_pick(
            lang, L"World Cup", L"\u0643\u0623\u0633 \u0627\u0644\u0639\u0627\u0644\u0645", L"\u30EF\u30FC\u30EB\u30C9\u30AB\u30C3\u30D7")),
    }};

    for (std::size_t col = 0u; col < 5u; ++col) {
        const std::size_t idx = rtl ? (4u - col) : col;
        ClassicCampaignCupNode node{};
        node.cup_index = static_cast<std::uint8_t>(idx);
        node.first_stage_one_based = kCups[idx].first1;
        node.last_stage_one_based = kCups[idx].last1;
        node.active = (idx == cup_idx);
        node.completed = (input.current_campaign_stage0 >= kCups[idx].last1);
        node.cup_title = cup_titles[idx];
        node.stage_span_tag = wrap_bidi(
            std::to_wstring(kCups[idx].first1) + L"-" + std::to_wstring(kCups[idx].last1));
        out.cup_nodes[col] = std::move(node);
    }

    const auto [cfirst1, clast1] = kCups[cup_idx];
    const std::size_t count = static_cast<std::size_t>(clast1 - cfirst1 + 1u);
    out.active_cup_pips.reserve(count);
    for (std::size_t offset = 0u; offset < count; ++offset) {
        const std::size_t logical = rtl ? (count - 1u - offset) : offset;
        const std::uint8_t s1 = static_cast<std::uint8_t>(cfirst1 + logical);
        const std::uint8_t s0 = static_cast<std::uint8_t>(s1 - 1u);
        ClassicCampaignBracketStagePip pip{};
        pip.stage_one_based = s1;
        pip.selected = (s1 == out.selected_stage_one_based);
        pip.completed = (s0 < input.current_campaign_stage0);
        pip.unlocked = (s0 <= unlocked_top);
        pip.num_tag = wrap_bidi(std::to_wstring(s1));
        out.active_cup_pips.push_back(std::move(pip));
    }

    auto make_fp = [&](std::wstring lbl, std::wstring key, bool primary) {
        ClassicCampaignBracketFooterPill p{};
        p.label = std::move(lbl);
        p.keycap = wrap_bidi(L"[" + key + L"]");
        p.full_text = p.label + L" " + p.keycap;
        p.primary = primary;
        return p;
    };
    const std::array<ClassicCampaignBracketFooterPill, 4> f_logical{
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Select Stage", L"\u0627\u062E\u062A\u064A\u0627\u0631 \u0627\u0644\u0645\u0631\u062D\u0644\u0629", L"\u30B9\u30C6\u30FC\u30B8\u9078\u629E")), L"Enter", true),
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Preview Rival", L"\u0645\u0639\u0627\u064A\u0646\u0629 \u0627\u0644\u062E\u0635\u0645", L"\u5BFE\u6226\u9810\u544A")), L"Tab", false),
        make_fp(input.difficulty_label.empty()
            ? std::wstring(classic_cutin_pick(lang, L"Difficulty", L"\u0627\u0644\u0635\u0639\u0648\u0628\u0629", L"\u96E3\u6613\u5EA6"))
            : input.difficulty_label, L"D", false),
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Back", L"\u0631\u062C\u0648\u0639", L"\u623B\u308B")), L"Esc", false),
    };
    for (std::size_t col = 0u; col < 4u; ++col) {
        out.footer_pills[col] = f_logical[rtl ? (3u - col) : col];
    }

    return out;
}

struct ClassicCodexDecorInput {
    std::uint8_t selected_stage0{0u};
    std::uint8_t highest_unlocked0{0u};
    std::uint8_t current_campaign_stage0{0u};
    agy::DifficultyProfileId difficulty_id{agy::DifficultyProfileId::original};
    std::wstring difficulty_label{};
    bool rebirth_active{false};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    ClassicLanguage language{ClassicLanguage::english};
};

struct ClassicCodexDecorView {
    bool right_to_left{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    std::uint8_t selected_stage_one_based{1u};
    std::uint8_t cup_index{0u};
    std::uint8_t keeper_rating{64u};
    std::uint8_t keeper_catch_pct{50u};
    std::uint8_t keeper_punch_pct{50u};
    std::uint8_t ace_attack_rating{70u};
    ClassicTeamKit home_kit{};
    ClassicTeamKit rival_kit{};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::wstring header_title{};
    std::wstring stage_badge{};
    std::wstring cup_and_diff_pill{};
    std::wstring rival_team_title{};
    std::wstring captain_ace_badge{};
    std::wstring special_move_badge{};
    std::wstring bio_summary{};
    std::wstring keeper_header{};
    std::wstring keeper_tier_badge{};
    std::wstring keeper_rating_text{};
    std::wstring keeper_catch_label{};
    std::wstring keeper_punch_label{};
    std::wstring diff_modifier_badge{};
    std::array<ClassicCampaignBracketFooterPill, 4> footer_pills{};
};

inline ClassicCodexDecorView build_classic_codex_decor_view(
    const ClassicCodexDecorInput& input) {
    ClassicCodexDecorView out{};
    const ClassicLanguage lang = input.language;
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t stg0 = std::min<std::uint8_t>(input.selected_stage0, 33u);
    const std::uint8_t cup_idx = classic_stage_competition_tier(stg0);

    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    out.selected_stage_one_based = static_cast<std::uint8_t>(stg0 + 1u);
    out.cup_index = cup_idx;
    out.keeper_rating = static_cast<std::uint8_t>(std::min<unsigned>(99u, 64u + stg0));
    out.keeper_catch_pct = static_cast<std::uint8_t>(std::min<unsigned>(98u, 44u + static_cast<unsigned>(stg0) * 16u / 10u));
    out.keeper_punch_pct = static_cast<std::uint8_t>(std::min<unsigned>(98u, 40u + static_cast<unsigned>(stg0) * 17u / 10u));
    out.ace_attack_rating = static_cast<std::uint8_t>(std::min<unsigned>(99u, 66u + stg0));

    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stg0) + 3u) % classic_team_kit_count);
    out.home_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(0u, false)
        : default_team_kit(0u, false);
    out.rival_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(away_id, away_id == 0u)
        : default_team_kit(away_id, away_id == 0u);
    out.display_left_kit = rtl ? out.rival_kit : out.home_kit;
    out.display_right_kit = rtl ? out.home_kit : out.rival_kit;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    out.header_title = std::wstring(classic_cutin_pick(
        lang,
        L"RIVAL & KEEPER CODEX",
        L"\u0633\u062C\u0644 \u0627\u0644\u062E\u0635\u0645 \u0648\u062D\u0627\u0631\u0633 \u0627\u0644\u0645\u0631\u0645\u0649",
        L"\u5BFE\u6226\u6821\u30FB\u9078\u624B\u540D\u9451"));

    out.stage_badge = std::wstring(classic_cutin_pick(
        lang, L"STAGE ", L"\u0627\u0644\u0645\u0631\u062D\u0644\u0629 ", L"\u7B2C")) +
        wrap_bidi(std::to_wstring(out.selected_stage_one_based) + L"/34");

    const std::array<std::wstring, 5> cup_names{{
        std::wstring(classic_cutin_pick(lang, L"Rio Cup", L"\u0643\u0623\u0633 \u0631\u064A\u0648", L"\u30EA\u30AA\u30AB\u30C3\u30D7")),
        std::wstring(classic_cutin_pick(lang, L"High School", L"\u0627\u0644\u0645\u062F\u0627\u0631\u0633", L"\u9AD8\u6821\u9078\u624B\u6A29")),
        std::wstring(classic_cutin_pick(lang, L"National", L"\u0627\u0644\u0648\u0637\u0646\u064A\u0629", L"\u5168\u56FD\u5927\u4F1A")),
        std::wstring(classic_cutin_pick(lang, L"Europe Tour", L"\u062C\u0648\u0644\u0629 \u0623\u0648\u0631\u0648\u0628\u0627", L"\u6B27\u5DDE\u9060\u5F81")),
        std::wstring(classic_cutin_pick(lang, L"World Cup", L"\u0643\u0623\u0633 \u0627\u0644\u0639\u0627\u0644\u0645", L"\u30EF\u30FC\u30EB\u30C9\u30AB\u30C3\u30D7")),
    }};

    const std::wstring diff_lbl = input.difficulty_label.empty()
        ? std::wstring(classic_cutin_pick(lang, L"Original", L"\u0627\u0644\u0623\u0635\u0644\u064A", L"\u30AA\u30EA\u30B8\u30CA\u30EB"))
        : input.difficulty_label;
    out.cup_and_diff_pill = cup_names[cup_idx] + L" \u00B7 " + diff_lbl;

    out.rival_team_title = std::wstring(classic_cutin_pick(
        lang, L"Rival Squad #", L"\u0641\u0631\u064A\u0642 \u0627\u0644\u062E\u0635\u0645 ", L"\u5BFE\u6226\u30C1\u30FC\u30E0 ")) +
        wrap_bidi(std::to_wstring(out.selected_stage_one_based));

    out.captain_ace_badge = std::wstring(classic_cutin_pick(
        lang, L"Ace #", L"\u0627\u0644\u0642\u0627\u0626\u062F ", L"\u4E3B\u5C06 ")) +
        wrap_bidi(std::to_wstring(10u) + L" \u00B7 ATK " + std::to_wstring(out.ace_attack_rating));

    const unsigned move_ord = static_cast<unsigned>(stg0 % 3u) + 1u;
    out.special_move_badge = std::wstring(classic_cutin_pick(
        lang, L"Signature: ", L"\u0627\u0644\u0645\u0647\u0627\u0631\u0629: ", L"\u5FC5\u6BBA\u6280: ")) +
        classic_special_move_label(move_ord, lang);

    const std::array<std::wstring, 5> bios{{
        std::wstring(classic_cutin_pick(
            lang,
            L"Fast counter wings probing early Sao Paulo defenses.",
            L"\u0647\u062C\u0645\u0627\u062A \u0645\u0631\u062A\u062F\u0629 \u0633\u0631\u064A\u0639\u0629 \u0639\u0628\u0631 \u0627\u0644\u0623\u062C\u0646\u062D\u0629 \u0641\u064A \u0628\u0637\u0648\u0644\u0629 \u0631\u064A\u0648.",
            L"\u901F\u653B\u30B5\u30A4\u30C9\u7A81\u7834\u3092\u5F97\u610F\u3068\u3059\u308B\u30EA\u30AA\u5F37\u8C6A\u3002")),
        std::wstring(classic_cutin_pick(
            lang,
            L"Disciplined school block guarding twin-wing counters.",
            L"\u062A\u0646\u0638\u064A\u0645 \u062F\u0641\u0627\u0639\u064A \u0645\u062D\u0643\u0645 \u0645\u0639 \u062A\u0633\u062F\u064A\u062F\u0627\u062A \u0628\u0639\u064A\u062F\u0629 \u0627\u0644\u0645\u062F\u0649.",
            L"\u7D44\u7E54\u7684\u306A\u30D6\u30ED\u30C3\u30AF\u3068\u30DF\u30C9\u30EB\u7832\u3092\u5099\u3048\u308B\u3002")),
        std::wstring(classic_cutin_pick(
            lang,
            L"Aggressive midfield press led by a relentless ace striker.",
            L"\u0636\u063A\u0637 \u0642\u0648\u064A \u0641\u064A \u0627\u0644\u0648\u0633\u0637 \u0628\u0642\u064A\u0627\u062F\u0629 \u0645\u0647\u0627\u062C\u0645 \u0644\u0627 \u064A\u0643\u0644.",
            L"\u4E2D\u76E4\u306E\u6FC0\u3057\u3044\u30D7\u30EC\u30B9\u3068\u7D76\u5BFE\u7684\u30A8\u30FC\u30B9\u304C\u8981\u3002")),
        std::wstring(classic_cutin_pick(
            lang,
            L"Tactical European unit built around power drives & sweeps.",
            L"\u062A\u0643\u062A\u064A\u0643 \u0623\u0648\u0631\u0648\u0628\u064A \u0645\u062A\u064A\u0646 \u064A\u0639\u062A\u0645\u062F \u0639\u0644\u0649 \u0627\u0644\u0642\u0648\u0629 \u0648\u0627\u0644\u062A\u0633\u062F\u064A\u062F.",
            L"\u5927\u578B\u30B7\u30E5\u30FC\u30C8\u3068\u9AD8\u5EA6\u306A\u6226\u8853\u3092\u8A87\u308B\u6B27\u5DDE\u52E2\u3002")),
        std::wstring(classic_cutin_pick(
            lang,
            L"World elite squad testing every combo shot and save.",
            L"\u0646\u062E\u0628\u0629 \u0627\u0644\u0639\u0627\u0644\u0645 \u0628\u0623\u0639\u0644\u0649 \u0627\u0644\u0642\u062F\u0631\u0627\u062A \u0641\u064A \u0627\u0644\u0647\u062C\u0648\u0645 \u0648\u0627\u0644\u062D\u0631\u0627\u0633\u0629.",
            L"\u4E16\u754C\u9802\u70B9\u306E\u653B\u9632\u3068\u9444\u58C1\u5B88\u8B77\u795E\u304C\u7ACB\u3061\u306F\u3060\u304B\u308B\u3002")),
    }};
    out.bio_summary = bios[cup_idx];

    out.keeper_header = std::wstring(classic_cutin_pick(
        lang, L"GOALKEEPER SCOUT", L"\u062A\u0642\u064A\u064A\u0645 \u062D\u0627\u0631\u0633 \u0627\u0644\u0645\u0631\u0645\u0649", L"GK\u30B9\u30AB\u30A6\u30C8"));

    const wchar_t catch_grade = (out.keeper_catch_pct >= 84u) ? L'S' : ((out.keeper_catch_pct >= 66u) ? L'A' : L'B');
    const wchar_t punch_grade = (out.keeper_punch_pct >= 82u) ? L'S' : ((out.keeper_punch_pct >= 64u) ? L'A' : L'B');
    out.keeper_tier_badge = std::wstring(classic_cutin_pick(
        lang, L"Catch ", L"\u0627\u0644\u062A\u0642\u0627\u0637 ", L"\u6355\u7403 ")) +
        wrap_bidi(std::wstring(1, catch_grade) + L" / " + std::wstring(1, punch_grade)) +
        std::wstring(classic_cutin_pick(lang, L" Punch", L" \u0625\u0628\u0639\u0627\u062F", L" \u30D1\u30F3\u30C1"));

    out.keeper_rating_text = std::wstring(classic_cutin_pick(
        lang, L"OVR ", L"\u0627\u0644\u0642\u0648\u0629 ", L"\u7DCF\u5408 ")) +
        wrap_bidi(std::to_wstring(out.keeper_rating) + L"/99");

    out.keeper_catch_label = std::wstring(classic_cutin_pick(
        lang, L"Catch Tier ", L"\u0627\u0644\u062A\u0642\u0627\u0637 ", L"\u30AD\u30E3\u30C3\u30C1 ")) +
        wrap_bidi(std::to_wstring(out.keeper_catch_pct) + L"%");
    out.keeper_punch_label = std::wstring(classic_cutin_pick(
        lang, L"Punch Tier ", L"\u0625\u0628\u0639\u0627\u062F ", L"\u30D1\u30F3\u30C1 ")) +
        wrap_bidi(std::to_wstring(out.keeper_punch_pct) + L"%");

    switch (input.difficulty_id) {
    case agy::DifficultyProfileId::story:
        out.diff_modifier_badge = std::wstring(classic_cutin_pick(
            lang, L"Mod: Story (Cinematic FX)", L"\u0627\u0644\u0642\u0635\u0629: \u0645\u0624\u062B\u0631\u0627\u062A \u0648\u062F\u0631\u0627\u0645\u0627", L"\u30B9\u30C8\u30FC\u30EA\u30FC: \u6F14\u51FA\u5F37\u5316"));
        break;
    case agy::DifficultyProfileId::hard:
        out.diff_modifier_badge = std::wstring(classic_cutin_pick(
            lang, L"Mod: Hard / Legendary (Ace Boost)", L"\u0627\u0644\u0635\u0639\u0628 / \u0627\u0644\u0623\u0633\u0637\u0648\u0631\u064A: \u062A\u0639\u0632\u064A\u0632 \u0627\u0644\u062E\u0635\u0645", L"\u9AD8\u96E3\u6613\u5EA6: \u6575\u30A8\u30FC\u30B9\u5F37\u5316"));
        break;
    case agy::DifficultyProfileId::custom:
        out.diff_modifier_badge = std::wstring(classic_cutin_pick(
            lang, L"Mod: Custom Ruleset", L"\u0645\u062E\u0635\u0635: \u0642\u0648\u0627\u0639\u062F \u0645\u0639\u062F\u0644\u0629", L"\u30AB\u30B9\u30BF\u30E0: \u72EC\u81EA\u8A2D\u5B9A"));
        break;
    case agy::DifficultyProfileId::original:
    default:
        out.diff_modifier_badge = std::wstring(classic_cutin_pick(
            lang, L"Mod: Classic NES Balance", L"\u0627\u0644\u0623\u0635\u0644\u064A: \u062A\u0648\u0627\u0632\u0646 \u0643\u0644\u0627\u0633\u064A\u0643\u064A", L"\u30AA\u30EA\u30B8\u30CA\u30EB: \u539F\u4F5C\u5747\u8861"));
        break;
    }

    auto make_fp = [&](std::wstring lbl, std::wstring key, bool primary) {
        ClassicCampaignBracketFooterPill p{};
        p.label = std::move(lbl);
        p.keycap = wrap_bidi(L"[" + key + L"]");
        p.full_text = p.label + L" " + p.keycap;
        p.primary = primary;
        return p;
    };
    const std::array<ClassicCampaignBracketFooterPill, 4> f_logical{
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Prev Rival", L"\u0627\u0644\u0633\u0627\u0628\u0642", L"\u524D\u306E\u6821")), L"<", false),
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Next Rival", L"\u0627\u0644\u062A\u0627\u0644\u064A", L"\u6B21\u306E\u6821")), L">", false),
        make_fp(diff_lbl, L"D", false),
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Close Codex", L"\u0625\u063A\u0644\u0627\u0642 \u0627\u0644\u0633\u062C\u0644", L"\u540D\u9451\u3092\u9589\u3058\u308B")), L"Tab/Esc", true),
    };
    for (std::size_t col = 0u; col < 4u; ++col) {
        out.footer_pills[col] = f_logical[rtl ? (3u - col) : col];
    }

    return out;
}

struct ClassicWidescreenControlLegendRow {
    std::wstring keycap{};
    std::wstring action{};
    bool highlight{false};
};

struct ClassicWidescreenDecorInput {
    bool widescreen{false};
    bool rebirth_enhanced{false};
    bool open_play{false};
    bool frontend_active{false};
    bool suppress_mini_panels{false};
    std::uint8_t stage0{0u};
    agy::DifficultyProfileId difficulty_id{agy::DifficultyProfileId::original};
    std::wstring difficulty_label{};
    std::wstring shader_label{};
    StadiumWeatherKind weather_kind{StadiumWeatherKind::clear};
    std::wstring context_note{};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    ClassicLanguage language{ClassicLanguage::english};
};

struct ClassicWidescreenDecorView {
    bool active{false};
    bool widescreen{false};
    bool right_to_left{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    bool open_play{false};
    bool suppress_mini_panels{false};
    std::uint8_t stage_one_based{1u};
    std::uint8_t cup_index{0u};
    std::uint8_t keeper_rating{64u};
    ClassicRgbaColor accent_color{242u, 202u, 82u, 255u};
    ClassicTeamKit home_kit{};
    ClassicTeamKit rival_kit{};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::wstring stage_scout_header{};
    std::wstring stage_pill{};
    std::wstring keeper_scout_badge{};
    std::wstring difficulty_pill{};
    std::wstring fx_env_chip{};
    std::wstring context_pill{};
    std::wstring legend_header{};
    std::wstring aspect_chip{};
    std::array<ClassicWidescreenControlLegendRow, 5> legend_rows{};
};

inline ClassicWidescreenDecorView build_classic_widescreen_decor_view(
    const ClassicWidescreenDecorInput& input) {
    ClassicWidescreenDecorView out{};
    const ClassicLanguage lang = input.language;
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t stg0 = std::min<std::uint8_t>(input.stage0, 33u);
    const std::uint8_t cup_idx = classic_stage_competition_tier(stg0);

    out.active = input.rebirth_enhanced && !input.suppress_mini_panels;
    out.widescreen = input.widescreen;
    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    out.open_play = input.open_play;
    out.suppress_mini_panels = input.suppress_mini_panels;
    out.stage_one_based = static_cast<std::uint8_t>(stg0 + 1u);
    out.cup_index = cup_idx;
    out.keeper_rating = static_cast<std::uint8_t>(std::min<unsigned>(99u, 64u + stg0));
    out.accent_color = input.open_play
        ? ClassicRgbaColor{96u, 214u, 255u, 255u}
        : ClassicRgbaColor{242u, 202u, 82u, 255u};

    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stg0) + 3u) % classic_team_kit_count);
    out.home_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(0u, false)
        : default_team_kit(0u, false);
    out.rival_kit = input.sprite_pack
        ? input.sprite_pack->team_kit(away_id, away_id == 0u)
        : default_team_kit(away_id, away_id == 0u);
    out.display_left_kit = rtl ? out.rival_kit : out.home_kit;
    out.display_right_kit = rtl ? out.home_kit : out.rival_kit;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    const std::array<std::wstring, 5> cup_names{{
        std::wstring(classic_cutin_pick(lang, L"Rio Cup", L"\u0643\u0623\u0633 \u0631\u064A\u0648", L"\u30EA\u30AA")),
        std::wstring(classic_cutin_pick(lang, L"High School", L"\u0627\u0644\u0645\u062F\u0627\u0631\u0633", L"\u9AD8\u6821")),
        std::wstring(classic_cutin_pick(lang, L"National", L"\u0627\u0644\u0648\u0637\u0646\u064A\u0629", L"\u5168\u56FD")),
        std::wstring(classic_cutin_pick(lang, L"Europe", L"\u0623\u0648\u0631\u0648\u0628\u0627", L"\u6B27\u5DDE")),
        std::wstring(classic_cutin_pick(lang, L"World Cup", L"\u0627\u0644\u0639\u0627\u0644\u0645", L"\u4E16\u754C")),
    }};

    out.stage_scout_header = std::wstring(classic_cutin_pick(
        lang, L"STAGE SCOUT", L"\u0643\u0634\u0627\u0641 \u0627\u0644\u0645\u0631\u062D\u0644\u0629", L"\u30B9\u30C6\u30FC\u30B8\u60C5\u5831"));
    out.stage_pill = wrap_bidi(L"S" + std::to_wstring(out.stage_one_based)) + L" \u00B7 " + cup_names[cup_idx];
    out.keeper_scout_badge = std::wstring(classic_cutin_pick(
        lang, L"GK ", L"\u0627\u0644\u062D\u0627\u0631\u0633 ", L"GK ")) +
        wrap_bidi(std::to_wstring(out.keeper_rating) + L"/99");

    out.difficulty_pill = input.difficulty_label.empty()
        ? std::wstring(classic_cutin_pick(lang, L"Story", L"\u0627\u0644\u0642\u0635\u0629", L"\u30B9\u30C8\u30FC\u30EA\u30FC"))
        : input.difficulty_label;

    std::wstring weather_lbl{};
    switch (input.weather_kind) {
    case StadiumWeatherKind::stadium_rain:
        weather_lbl = std::wstring(classic_cutin_pick(lang, L"Rain", L"\u0645\u0637\u0631", L"\u96E8"));
        break;
    case StadiumWeatherKind::dusk_floodlights:
    case StadiumWeatherKind::night_championship:
        weather_lbl = std::wstring(classic_cutin_pick(lang, L"Night", L"\u0644\u064A\u0644\u064A", L"\u30CA\u30A4\u30BF\u30FC"));
        break;
    case StadiumWeatherKind::dusk_sunset:
        weather_lbl = std::wstring(classic_cutin_pick(lang, L"Sunset", L"\u063A\u0631\u0648\u0628", L"\u5915\u66AE\u308C"));
        break;
    case StadiumWeatherKind::stadium_snow:
        weather_lbl = std::wstring(classic_cutin_pick(lang, L"Snow", L"\u062B\u0644\u062C", L"\u96EA"));
        break;
    case StadiumWeatherKind::golden_overdrive:
        weather_lbl = std::wstring(classic_cutin_pick(lang, L"Overdrive", L"\u0630\u0647\u0628\u064A", L"\u30AA\u30FC\u30D0\u30FC"));
        break;
    case StadiumWeatherKind::clear:
    default:
        weather_lbl = std::wstring(classic_cutin_pick(lang, L"Clear", L"\u0635\u0627\u0641\u064A", L"\u5FEB\u6674"));
        break;
    }
    const std::wstring shd = input.shader_label.empty()
        ? std::wstring(classic_cutin_pick(lang, L"Crisp", L"\u0628\u0643\u0633\u0644", L"\u30C9\u30C3\u30C8"))
        : input.shader_label;
    out.fx_env_chip = shd + L" \u00B7 " + weather_lbl;

    if (!input.context_note.empty()) {
        out.context_pill = input.context_note;
    } else if (input.frontend_active) {
        out.context_pill = std::wstring(classic_cutin_pick(
            lang, L"Tab: Rival Codex  \u00B7  [ / ]: Stage", L"\u202ATab\u202C: \u0633\u062C\u0644 \u0627\u0644\u062E\u0635\u0645 \u00B7 \u0627\u0644\u0645\u0631\u062D\u0644\u0629", L"Tab: \u540D\u9451 \u00B7 [ / ]: \u30B9\u30C6\u30FC\u30B8"));
    } else if (input.open_play) {
        out.context_pill = std::wstring(classic_cutin_pick(
            lang, L"Live Pitch  \u00B7  T: Tactics  \u00B7  F6: Shader", L"\u0645\u0628\u0627\u0631\u0627\u0629 \u062C\u0627\u0631\u064A\u0629 \u00B7 \u202AT\u202C \u0627\u0644\u062E\u0637\u0637", L"\u8A66\u5408\u4E2D \u00B7 T: \u4F5C\u6226 \u00B7 F6: \u63CF\u753B"));
    } else {
        out.context_pill = std::wstring(classic_cutin_pick(
            lang, L"Duel / Pause Ready  \u00B7  F1: Controls", L"\u062C\u0627\u0647\u0632 \u0644\u0644\u0645\u0648\u0627\u062C\u0647\u0629 \u00B7 \u202AF1\u202C \u0627\u0644\u062A\u062D\u0643\u0645", L"\u5F85\u6A5F\u4E2D \u00B7 F1: \u64CD\u4F5C\u78BA\u8A8D"));
    }

    const auto base_legend = build_classic_widescreen_legend_card_view(
        input.widescreen, input.open_play, lang);
    out.legend_header = base_legend.header_label;
    out.aspect_chip = base_legend.aspect_chip;

    auto mk_row = [&](std::wstring key, std::wstring act, bool hi) {
        ClassicWidescreenControlLegendRow r{};
        r.keycap = wrap_bidi(key);
        r.action = std::move(act);
        r.highlight = hi;
        return r;
    };

    if (input.open_play) {
        out.legend_rows = {{
            mk_row(std::wstring(classic_cutin_pick(lang, L"Arrows", L"\u0627\u0644\u0623\u0633\u0647\u0645", L"\u77E2\u5370")),
                   std::wstring(classic_cutin_pick(lang, L"Move / Aim", L"\u062A\u062D\u0631\u064A\u0643 \u0648\u062A\u0648\u062C\u064A\u0647", L"\u79FB\u52D5\u30FB\u72D9\u3044")), false),
            mk_row(L"Z",
                   std::wstring(classic_cutin_pick(lang, L"Pass / Select", L"\u062A\u0645\u0631\u064A\u0631 / \u0627\u062E\u062A\u064A\u0627\u0631", L"\u30D1\u30B9\u30FB\u6C7A\u5B9A")), true),
            mk_row(L"X",
                   std::wstring(classic_cutin_pick(lang, L"Shoot / Menu", L"\u062A\u0633\u062F\u064A\u062F / \u0642\u0627\u0626\u0645\u0629", L"\u30B7\u30E5\u30FC\u30C8\u30FB\u30E1\u30CB\u30E5\u30FC")), false),
            mk_row(L"C / A",
                   std::wstring(classic_cutin_pick(lang, L"Special Move", L"\u0636\u0631\u0628\u0629 \u062E\u0627\u0635\u0629", L"\u5FC5\u6BBA\u6280")), true),
            mk_row(L"Space / F1",
                   std::wstring(classic_cutin_pick(lang, L"Pause / Help", L"\u0625\u064A\u0642\u0627\u0641 / \u062A\u062D\u0643\u0645", L"\u4E00\u6642\u505C\u6B62\u30FB\u64CD\u4F5C")), false),
        }};
    } else {
        out.legend_rows = {{
            mk_row(std::wstring(classic_cutin_pick(lang, L"Arrows", L"\u0627\u0644\u0623\u0633\u0647\u0645", L"\u77E2\u5370")),
                   std::wstring(classic_cutin_pick(lang, L"Navigate Menu", L"\u062A\u0646\u0642\u0644 \u0628\u0627\u0644\u0642\u0627\u0626\u0645\u0629", L"\u9805\u76EE\u79FB\u52D5")), false),
            mk_row(L"Z / Enter",
                   std::wstring(classic_cutin_pick(lang, L"Confirm Choice", L"\u062A\u0623\u0643\u064A\u062F \u0627\u0644\u0627\u062E\u062A\u064A\u0627\u0631", L"\u6C7A\u5B9A\u30FB\u9032\u3080")), true),
            mk_row(L"X / Esc",
                   std::wstring(classic_cutin_pick(lang, L"Back / Cancel", L"\u0631\u062C\u0648\u0639 / \u0625\u0644\u063A\u0627\u0621", L"\u623B\u308B\u30FB\u30AD\u30E3\u30F3\u30BB\u30EB")), false),
            mk_row(L"Tab",
                   std::wstring(classic_cutin_pick(lang, L"Rival Codex", L"\u0633\u062C\u0644 \u0627\u0644\u062E\u0635\u0645", L"\u5BFE\u6226\u540D\u9451")), true),
            mk_row(L"F2 / F6",
                   std::wstring(classic_cutin_pick(lang, L"Language / Shader", L"\u0627\u0644\u0644\u063A\u0629 / \u0627\u0644\u0645\u0638\u0647\u0631", L"\u8A00\u8A9E\u30FB\u63CF\u753B\u5207\u66FF")), false),
        }};
    }

    return out;
}

enum class ClassicPeriodBannerPhaseKind : std::uint8_t {
    halftime = 0u,
    extra_time_1 = 1u,
    extra_time_2 = 2u,
    pk_shootout = 3u,
    full_time = 4u
};

struct ClassicPeriodBannerStatRow {
    std::wstring label{};
    std::wstring display_left_value{};
    std::wstring display_right_value{};
    std::uint8_t display_left_pct{50u};
};

struct ClassicPeriodBannerFooterPill {
    std::wstring label{};
    std::wstring keycap{};
    std::wstring full_text{};
    bool primary{false};
};

struct ClassicPeriodBannerDecorInput {
    ClassicPeriodBannerPhaseKind phase_kind{ClassicPeriodBannerPhaseKind::halftime};
    bool suppress_extras_on_original_render_check{false};
    bool preview_sample_stats{false};
    std::uint8_t home_goals{0u};
    std::uint8_t away_goals{0u};
    std::uint8_t stage0{0u};
    ClassicTeamStats home_stats{};
    ClassicTeamStats away_stats{};
    std::uint16_t home_avg_stamina{780u};
    std::uint16_t away_avg_stamina{740u};
    std::uint16_t home_set_pieces{0u};
    std::uint16_t away_set_pieces{0u};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    ClassicLanguage language{ClassicLanguage::english};
};

struct ClassicPeriodBannerDecorView {
    bool right_to_left{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    bool show_extras{true};
    ClassicPeriodBannerPhaseKind phase_kind{ClassicPeriodBannerPhaseKind::halftime};
    ClassicRgbaColor accent_color{96u, 214u, 152u, 255u};
    ClassicTeamKit home_kit{};
    ClassicTeamKit away_kit{};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::wstring period_badge{};
    std::wstring display_left_team{};
    std::wstring display_right_team{};
    std::wstring score_banner_text{};
    std::array<ClassicPeriodBannerStatRow, 5> stat_rows{};
    std::array<ClassicPeriodBannerFooterPill, 3> footer_pills{};
};

struct ClassicStageKitPair {
    ClassicTeamKit home_kit{};
    ClassicTeamKit away_kit{};
};

inline ClassicStageKitPair resolve_classic_stage_kits(
    std::uint8_t stage0,
    const ClassicSpritePackRenderer* sprite_pack) noexcept {
    const std::uint8_t stg0 = std::min<std::uint8_t>(stage0, 33u);
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stg0) + 3u) % classic_team_kit_count);
    ClassicStageKitPair out{};
    out.home_kit = sprite_pack ? sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    out.away_kit = sprite_pack ? sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);
    return out;
}

inline ClassicPeriodBannerDecorView build_classic_period_banner_decor_view(
    const ClassicPeriodBannerDecorInput& input) {
    ClassicPeriodBannerDecorView out{};
    const ClassicLanguage lang = input.language;
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t stg0 = std::min<std::uint8_t>(input.stage0, 33u);

    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    out.show_extras = !input.suppress_extras_on_original_render_check;
    out.phase_kind = input.phase_kind;

    switch (input.phase_kind) {
    case ClassicPeriodBannerPhaseKind::extra_time_1:
        out.accent_color = ClassicRgbaColor{250u, 206u, 95u, 255u};
        out.period_badge = std::wstring(classic_cutin_pick(
            lang, L"EXTRA TIME 1", L"\u0627\u0644\u0625\u0636\u0627\u0641\u064A 1", L"\u5EF6\u9577\u524D\u534A"));
        break;
    case ClassicPeriodBannerPhaseKind::extra_time_2:
        out.accent_color = ClassicRgbaColor{250u, 206u, 95u, 255u};
        out.period_badge = std::wstring(classic_cutin_pick(
            lang, L"EXTRA TIME 2", L"\u0627\u0644\u0625\u0636\u0627\u0641\u064A 2", L"\u5EF6\u9577\u5F8C\u534A"));
        break;
    case ClassicPeriodBannerPhaseKind::pk_shootout:
        out.accent_color = ClassicRgbaColor{242u, 102u, 96u, 255u};
        out.period_badge = std::wstring(classic_cutin_pick(
            lang, L"PK SHOOTOUT", L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D", L"PK\u6226"));
        break;
    case ClassicPeriodBannerPhaseKind::full_time:
        out.accent_color = ClassicRgbaColor{242u, 102u, 96u, 255u};
        out.period_badge = std::wstring(classic_cutin_pick(
            lang, L"FULL TIME", L"\u0646\u0647\u0627\u064A\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629", L"\u8A66\u5408\u7D42\u4E86"));
        break;
    case ClassicPeriodBannerPhaseKind::halftime:
    default:
        out.accent_color = ClassicRgbaColor{96u, 214u, 152u, 255u};
        out.period_badge = std::wstring(classic_cutin_pick(
            lang, L"HALFTIME", L"\u0646\u0647\u0627\u064A\u0629 \u0627\u0644\u0634\u0648\u0637", L"\u30CF\u30FC\u30D5\u30BF\u30A4\u30E0"));
        break;
    }

    const auto kits = resolve_classic_stage_kits(stg0, input.sprite_pack);
    out.home_kit = kits.home_kit;
    out.away_kit = kits.away_kit;
    out.display_left_kit = rtl ? out.away_kit : out.home_kit;
    out.display_right_kit = rtl ? out.home_kit : out.away_kit;

    const std::wstring home_name(classic_cutin_pick(
        lang, L"Nankatsu", L"\u0627\u0644\u0645\u062C\u062F", L"\u5357\u845B"));
    const std::wstring away_name(classic_cutin_pick(
        lang, L"Rival", L"\u0627\u0644\u062E\u0635\u0645", L"\u5BFE\u6226\u6821"));
    out.display_left_team = rtl ? away_name : home_name;
    out.display_right_team = rtl ? home_name : away_name;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    const std::wstring score_raw = rtl
        ? (std::to_wstring(input.away_goals) + L" : " + std::to_wstring(input.home_goals))
        : (std::to_wstring(input.home_goals) + L" : " + std::to_wstring(input.away_goals));
    out.score_banner_text = wrap_bidi(score_raw);

    const bool sample = input.preview_sample_stats &&
        input.home_stats.shots_on_target == 0u &&
        input.away_stats.shots_on_target == 0u &&
        input.home_stats.interceptions == 0u &&
        input.away_stats.interceptions == 0u;
    const unsigned h_sot = sample ? 5u : input.home_stats.shots_on_target;
    const unsigned a_sot = sample ? 3u : input.away_stats.shots_on_target;
    const unsigned h_duels = sample ? 7u : (input.home_stats.interceptions + input.home_stats.keeper_saves);
    const unsigned a_duels = sample ? 4u : (input.away_stats.interceptions + input.away_stats.keeper_saves);
    const unsigned h_spec = sample ? 2u : input.home_stats.special_moves;
    const unsigned a_spec = sample ? 1u : input.away_stats.special_moves;
    const unsigned h_stam = sample ? 84u : std::min<unsigned>(100u, (static_cast<unsigned>(input.home_avg_stamina) * 100u) / 999u);
    const unsigned a_stam = sample ? 79u : std::min<unsigned>(100u, (static_cast<unsigned>(input.away_avg_stamina) * 100u) / 999u);
    const unsigned h_set = sample ? 2u : input.home_set_pieces;
    const unsigned a_set = sample ? 1u : input.away_set_pieces;

    auto make_row = [&](std::wstring lbl, unsigned hv, unsigned av, bool is_pct) {
        ClassicPeriodBannerStatRow r{};
        r.label = std::move(lbl);
        const std::wstring hs = std::to_wstring(hv) + (is_pct ? L"%" : L"");
        const std::wstring as = std::to_wstring(av) + (is_pct ? L"%" : L"");
        r.display_left_value = wrap_bidi(rtl ? as : hs);
        r.display_right_value = wrap_bidi(rtl ? hs : as);
        const unsigned tot = hv + av;
        const std::uint8_t home_pct = (tot > 0u)
            ? static_cast<std::uint8_t>(std::clamp<unsigned>((hv * 100u + tot / 2u) / tot, 12u, 88u))
            : 50u;
        r.display_left_pct = rtl ? static_cast<std::uint8_t>(100u - home_pct) : home_pct;
        return r;
    };

    out.stat_rows = {{
        make_row(std::wstring(classic_cutin_pick(
                     lang, L"Shots on Target", L"\u062A\u0633\u062F\u064A\u062F\u0627\u062A \u0639\u0644\u0649 \u0627\u0644\u0645\u0631\u0645\u0649", L"\u67A0\u5185\u30B7\u30E5\u30FC\u30C8")),
                 h_sot, a_sot, false),
        make_row(std::wstring(classic_cutin_pick(
                     lang, L"Duels Won", L"\u0645\u0648\u0627\u062C\u0647\u0627\u062A \u0646\u0627\u062C\u062D\u0629", L"\u7AF6\u308A\u5408\u3044\u52DD\u5229")),
                 h_duels, a_duels, false),
        make_row(std::wstring(classic_cutin_pick(
                     lang, L"Specials Used", L"\u0645\u0647\u0627\u0631\u0627\u062A \u062E\u0627\u0635\u0629", L"\u5FC5\u6BBA\u6280\u4F7F\u7528")),
                 h_spec, a_spec, false),
        make_row(std::wstring(classic_cutin_pick(
                     lang, L"Avg Team Stamina", L"\u0645\u062A\u0648\u0633\u0637 \u0627\u0644\u0644\u064A\u0627\u0642\u0629", L"\u5E73\u5747\u30AC\u30C3\u30C4")),
                 h_stam, a_stam, true),
        make_row(std::wstring(classic_cutin_pick(
                     lang, L"Corners / Fouls", L"\u0631\u0643\u0646\u064A\u0627\u062A / \u0623\u062E\u0637\u0627\u0621", L"\u30B3\u30FC\u30CA\u30FC\u30FB\u53CD\u5247")),
                 h_set, a_set, false),
    }};

    auto make_fp = [&](std::wstring lbl, std::wstring key, bool primary) {
        ClassicPeriodBannerFooterPill p{};
        p.label = std::move(lbl);
        p.keycap = wrap_bidi(L"[" + key + L"]");
        p.full_text = p.label + L" " + p.keycap;
        p.primary = primary;
        return p;
    };
    const std::array<ClassicPeriodBannerFooterPill, 3> logical{
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Continue", L"\u0645\u062A\u0627\u0628\u0639\u0629", L"\u7D9A\u3051\u308B")), L"Enter", true),
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Tactics / Subs", L"\u0627\u0644\u062E\u0637\u0637 / \u0627\u0644\u062A\u0628\u062F\u064A\u0644", L"\u4F5C\u6226\u30FB\u4EA4\u4EE3")), L"T", false),
        make_fp(std::wstring(classic_cutin_pick(
            lang, L"Replay", L"\u0627\u0644\u0625\u0639\u0627\u062F\u0629", L"\u30EA\u30D7\u30EC\u30A4")), L"F11", false),
    };
    for (std::size_t col = 0u; col < 3u; ++col) {
        out.footer_pills[col] = logical[rtl ? (2u - col) : col];
    }
    return out;
}

struct ClassicKickoffDecorInput {
    bool active{false};
    bool suppressed_by_modal{false};
    bool suppress_on_original_render_check{false};
    std::uint8_t stage0{0u};
    std::uint8_t home_formation{0u};
    std::uint8_t away_formation{1u};
    agy::DifficultyProfileId difficulty_id{agy::DifficultyProfileId::original};
    std::wstring difficulty_label{};
    std::wstring shader_label{};
    StadiumWeatherKind weather_kind{StadiumWeatherKind::clear};
    std::string weather_preset_id{};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    ClassicLanguage language{ClassicLanguage::english};
};

struct ClassicKickoffDecorView {
    bool active{false};
    bool right_to_left{false};
    bool active_edge_on_right{false};
    std::uint8_t active_edge_thickness_px{3u};
    std::uint8_t stage_one_based{1u};
    std::uint8_t cup_index{0u};
    std::uint8_t keeper_rating{64u};
    bool is_fog_derby{false};
    ClassicRgbaColor weather_accent_color{96u, 214u, 255u, 255u};
    ClassicTeamKit home_kit{};
    ClassicTeamKit away_kit{};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::wstring stage_cup_badge{};
    std::wstring kickoff_title{};
    std::wstring formation_line{};
    std::wstring gk_badge{};
    std::wstring weather_pill{};
    std::wstring shader_chip{};
    std::wstring prompt_pill{};
    std::wstring bottom_controls_hint{};
};

inline ClassicKickoffDecorView build_classic_kickoff_decor_view(
    const ClassicKickoffDecorInput& input) {
    ClassicKickoffDecorView out{};
    const ClassicLanguage lang = input.language;
    const bool rtl = is_classic_rtl(lang);
    const std::uint8_t stg0 = std::min<std::uint8_t>(input.stage0, 33u);
    const std::uint8_t cup_idx = classic_stage_competition_tier(stg0);

    out.active = input.active && !input.suppressed_by_modal && !input.suppress_on_original_render_check;
    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.active_edge_thickness_px = 3u;
    out.stage_one_based = static_cast<std::uint8_t>(stg0 + 1u);
    out.cup_index = cup_idx;
    out.keeper_rating = static_cast<std::uint8_t>(std::min<unsigned>(99u, 64u + stg0));

    const auto kits = resolve_classic_stage_kits(stg0, input.sprite_pack);
    out.home_kit = kits.home_kit;
    out.away_kit = kits.away_kit;
    out.display_left_kit = rtl ? out.away_kit : out.home_kit;
    out.display_right_kit = rtl ? out.home_kit : out.away_kit;

    auto wrap_bidi = [rtl](std::wstring_view raw) -> std::wstring {
        if (!rtl) {
            return std::wstring(raw);
        }
        return L"\u202A" + std::wstring(raw) + L"\u202C";
    };

    const std::array<std::wstring, 5> cup_names{{
        std::wstring(classic_cutin_pick(lang, L"Rio Cup", L"\u0643\u0623\u0633 \u0631\u064A\u0648", L"\u30EA\u30AA\u30AB\u30C3\u30D7")),
        std::wstring(classic_cutin_pick(lang, L"High School", L"\u0627\u0644\u0645\u062F\u0627\u0631\u0633", L"\u9AD8\u6821\u9078\u624B\u6A29")),
        std::wstring(classic_cutin_pick(lang, L"National", L"\u0627\u0644\u0648\u0637\u0646\u064A\u0629", L"\u5168\u56FD\u5927\u4F1A")),
        std::wstring(classic_cutin_pick(lang, L"Europe", L"\u0623\u0648\u0631\u0648\u0628\u0627", L"\u6B27\u5DDE\u9060\u5F81")),
        std::wstring(classic_cutin_pick(lang, L"World Cup", L"\u0643\u0623\u0633 \u0627\u0644\u0639\u0627\u0644\u0645", L"\u30EF\u30FC\u30EB\u30C9\u30AB\u30C3\u30D7")),
    }};

    out.stage_cup_badge = std::wstring(classic_cutin_pick(
        lang, L"S", L"\u0645 ", L"S")) +
        wrap_bidi(std::to_wstring(out.stage_one_based) + L"/34") +
        L" \u00B7 " + cup_names[cup_idx];

    out.kickoff_title = std::wstring(classic_cutin_pick(
        lang, L"PRE-MATCH KICKOFF", L"\u0627\u0646\u0637\u0644\u0627\u0642\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629", L"\u30AD\u30C3\u30AF\u30AA\u30D5\u76F4\u524D"));

    auto fmt_code = [](std::uint8_t f) -> std::wstring_view {
        switch (f % 4u) {
        case 1u: return L"4-3-3";
        case 2u: return L"3-5-2";
        case 3u: return L"4-2-4";
        case 0u:
        default: return L"4-4-2";
        }
    };
    const std::wstring hf(fmt_code(input.home_formation));
    const std::wstring af(fmt_code(input.away_formation));
    out.formation_line = rtl
        ? (wrap_bidi(af) + L" \u25C0 " + wrap_bidi(hf))
        : (hf + L" \u25B6 " + af);

    out.gk_badge = std::wstring(classic_cutin_pick(
        lang, L"GK ", L"\u0627\u0644\u062D\u0627\u0631\u0633 ", L"GK ")) +
        wrap_bidi(std::to_wstring(out.keeper_rating) + L"/99");

    const std::string_view wname = input.weather_preset_id.empty()
        ? stadium_weather_kind_name(input.weather_kind)
        : std::string_view(input.weather_preset_id);
    if (wname == "fog_derby") {
        out.is_fog_derby = true;
        out.weather_accent_color = ClassicRgbaColor{186u, 206u, 224u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Fog Derby", L"\u0636\u0628\u0627\u0628 \u0627\u0644\u062F\u064A\u0631\u0628\u064A", L"\u6FC3\u9727\u30C0\u30FC\u30D3\u30FC"));
    } else if (wname == "stadium_rain" || input.weather_kind == StadiumWeatherKind::stadium_rain) {
        out.weather_accent_color = ClassicRgbaColor{96u, 214u, 255u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Stadium Rain", L"\u0645\u0637\u0631 \u0627\u0644\u0645\u0644\u0639\u0628", L"\u30B9\u30BF\u30B8\u30A2\u30E0\u96E8"));
    } else if (wname == "dusk_floodlights" || input.weather_kind == StadiumWeatherKind::dusk_floodlights) {
        out.weather_accent_color = ClassicRgbaColor{164u, 218u, 255u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Dusk Floodlights", L"\u0623\u0636\u0648\u0627\u0621 \u0627\u0644\u063A\u0633\u0642", L"\u8584\u660E\u30CA\u30A4\u30BF\u30FC"));
    } else if (wname == "golden_overdrive" || input.weather_kind == StadiumWeatherKind::golden_overdrive) {
        out.weather_accent_color = ClassicRgbaColor{250u, 206u, 95u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Golden Overdrive", L"\u062A\u0648\u0647\u062C \u0630\u0647\u0628\u064A", L"\u30B4\u30FC\u30EB\u30C7\u30F3"));
    } else if (wname == "stadium_snow" || input.weather_kind == StadiumWeatherKind::stadium_snow) {
        out.weather_accent_color = ClassicRgbaColor{214u, 240u, 255u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Stadium Snow", L"\u062B\u0644\u0648\u062C \u0627\u0644\u0645\u0644\u0639\u0628", L"\u96EA\u306E\u30B9\u30BF\u30B8\u30A2\u30E0"));
    } else if (wname == "dusk_sunset" || input.weather_kind == StadiumWeatherKind::dusk_sunset) {
        out.weather_accent_color = ClassicRgbaColor{246u, 162u, 72u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Dusk Sunset", L"\u063A\u0631\u0648\u0628 \u0627\u0644\u0634\u0645\u0633", L"\u5915\u66AE\u308C"));
    } else if (wname == "night_championship" || input.weather_kind == StadiumWeatherKind::night_championship) {
        out.weather_accent_color = ClassicRgbaColor{146u, 196u, 255u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Night Finals", L"\u0646\u0647\u0627\u0626\u064A \u0644\u064A\u0644\u064A", L"\u6C7A\u52DD\u30CA\u30A4\u30BF\u30FC"));
    } else {
        out.weather_accent_color = ClassicRgbaColor{96u, 214u, 152u, 255u};
        out.weather_pill = std::wstring(classic_cutin_pick(
            lang, L"Clear Pitch", L"\u0623\u062C\u0648\u0627\u0621 \u0635\u0627\u0641\u064A\u0629", L"\u5FEB\u6674\u30D4\u30C3\u30C1"));
    }

    const std::wstring diff_lbl = input.difficulty_label.empty()
        ? std::wstring(classic_cutin_pick(lang, L"Story", L"\u0627\u0644\u0642\u0635\u0629", L"\u30B9\u30C8\u30FC\u30EA\u30FC"))
        : input.difficulty_label;
    const std::wstring shd = input.shader_label.empty()
        ? std::wstring(classic_cutin_pick(lang, L"Crisp", L"\u0628\u0643\u0633\u0644", L"\u30C9\u30C3\u30C8"))
        : input.shader_label;
    out.shader_chip = shd + L" \u00B7 " + diff_lbl;

    out.prompt_pill = std::wstring(classic_cutin_pick(
        lang, L"Kickoff ", L"\u0627\u0646\u0637\u0644\u0627\u0642 ", L"\u8A66\u5408\u958B\u59CB ")) +
        wrap_bidi(L"[Z/Enter]");

    out.bottom_controls_hint = std::wstring(classic_cutin_pick(
        lang, L"T: Tactics  \u00B7  F6: Shader", L"\u202AT\u202C: \u0627\u0644\u062E\u0637\u0637  \u00B7  \u202AF6\u202C: \u0627\u0644\u0645\u0638\u0647\u0631", L"T: \u4F5C\u6226  \u00B7  F6: \u63CF\u753B"));

    return out;
}

struct ClassicPenaltyScoreboardDecorInput {
    bool active = false;
    bool suppressed_by_modal = false;
    bool suppress_on_original_render_check = false;
    bool sudden_death = false;
    bool home_kicking = true;
    std::uint8_t stage0 = 0u;
    std::uint8_t round_number = 1u;
    std::uint8_t home_scored = 0u;
    std::uint8_t away_scored = 0u;
    std::array<ClassicPkTallyState, 5> home_pips_logical{};
    std::array<ClassicPkTallyState, 5> away_pips_logical{};
    std::uint16_t kicker_stamina = 720u;
    std::uint8_t kicker_accuracy_pct = 74u;
    std::uint16_t keeper_stamina = 720u;
    std::uint8_t keeper_read_pct = 48u;
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    ClassicLanguage language = ClassicLanguage::english;
};

struct ClassicPenaltyScoreboardDecorView {
    bool active = false;
    bool right_to_left = false;
    bool active_edge_on_right = false;
    bool sudden_death = false;
    std::uint8_t active_pip_index = 0u;
    ClassicTeamKit home_kit{};
    ClassicTeamKit away_kit{};
    ClassicTeamKit display_left_kit{};
    ClassicTeamKit display_right_kit{};
    std::array<ClassicPkTallyState, 5> display_left_pips{};
    std::array<ClassicPkTallyState, 5> display_right_pips{};
    std::wstring header_title{};
    std::wstring running_score_badge{};
    std::wstring active_pip_glyph{};
    std::wstring kicker_stamina_tech_pill{};
    std::wstring keeper_stamina_tech_pill{};
    std::wstring quick_aim_hint_pill{};
    std::wstring set_piece_tactical_pill{};
};

inline ClassicPenaltyScoreboardDecorView build_classic_penalty_scoreboard_decor_view(
    const ClassicPenaltyScoreboardDecorInput& input) {
    ClassicPenaltyScoreboardDecorView out{};
    if (!input.active || input.suppressed_by_modal || input.suppress_on_original_render_check) {
        return out;
    }

    const ClassicLanguage lang = input.language;
    const bool rtl = is_classic_rtl(lang);
    const auto wrap_bidi = [&](const std::wstring& s) -> std::wstring {
        return rtl ? (L"\u202A" + s + L"\u202C") : s;
    };

    out.active = true;
    out.right_to_left = rtl;
    out.active_edge_on_right = rtl;
    out.sudden_death = input.sudden_death;

    const std::uint8_t logical_pip = static_cast<std::uint8_t>(std::min<unsigned>(
        4u, input.round_number > 0u ? static_cast<unsigned>(input.round_number - 1u) : 0u));
    out.active_pip_index = rtl ? static_cast<std::uint8_t>(4u - logical_pip) : logical_pip;

    const auto matchup = resolve_classic_stage_kits(input.stage0, input.sprite_pack);
    out.home_kit = matchup.home_kit;
    out.away_kit = matchup.away_kit;
    out.display_left_kit = rtl ? matchup.away_kit : matchup.home_kit;
    out.display_right_kit = rtl ? matchup.home_kit : matchup.away_kit;

    for (std::size_t i = 0u; i < 5u; ++i) {
        if (rtl) {
            out.display_left_pips[i] = input.away_pips_logical[4u - i];
            out.display_right_pips[i] = input.home_pips_logical[4u - i];
        } else {
            out.display_left_pips[i] = input.home_pips_logical[i];
            out.display_right_pips[i] = input.away_pips_logical[i];
        }
    }

    if (input.sudden_death) {
        out.header_title = std::wstring(classic_cutin_pick(
            lang, L"SUDDEN DEATH", L"\u0627\u0644\u062D\u0633\u0645 \u0627\u0644\u0645\u0628\u0627\u0634\u0631", L"\u30B5\u30C9\u30F3\u30C7\u30B9"));
    } else {
        out.header_title = std::wstring(classic_cutin_pick(
            lang, L"PENALTY SHOOTOUT", L"\u0631\u0643\u0644\u0627\u062A \u0627\u0644\u062A\u0631\u062C\u064A\u062D", L"\uFF30\uFF2B\u6226"));
    }

    const std::wstring score_pair = rtl
        ? (std::to_wstring(input.away_scored) + L" : " + std::to_wstring(input.home_scored))
        : (std::to_wstring(input.home_scored) + L" : " + std::to_wstring(input.away_scored));
    out.running_score_badge = std::wstring(classic_cutin_pick(
        lang, L"PK ", L"\u062A\u0631\u062C\u064A\u062D ", L"\uFF30\uFF2B\u6226 ")) + wrap_bidi(score_pair);

    out.active_pip_glyph = L"\u00B7";

    out.kicker_stamina_tech_pill = std::wstring(classic_cutin_pick(
        lang, L"Kicker \u00B7 Acc ", L"\u0627\u0644\u0645\u0633\u062F\u062F \u00B7 \u062F\u0642\u0629 ", L"\u30AD\u30C3\u30AB\u30FC \u00B7 \u7CBE\u5EA6 ")) +
        wrap_bidi(std::to_wstring(input.kicker_accuracy_pct) + L"%") +
        std::wstring(classic_cutin_pick(lang, L" \u00B7 Guts ", L" \u00B7 \u0637\u0627\u0642\u0629 ", L" \u00B7 \u30AC\u30C3\u30C4 ")) +
        wrap_bidi(std::to_wstring(input.kicker_stamina));

    out.keeper_stamina_tech_pill = std::wstring(classic_cutin_pick(
        lang, L"Keeper \u00B7 Dive ", L"\u0627\u0644\u062D\u0627\u0631\u0633 \u00B7 \u062A\u0648\u0642\u0639 ", L"\u30AD\u30FC\u30D1\u30FC \u00B7 \u8AAD\u307F ")) +
        wrap_bidi(std::to_wstring(input.keeper_read_pct) + L"%") +
        std::wstring(classic_cutin_pick(lang, L" \u00B7 Guts ", L" \u00B7 \u0637\u0627\u0642\u0629 ", L" \u00B7 \u30AC\u30C3\u30C4 ")) +
        wrap_bidi(std::to_wstring(input.keeper_stamina));

    out.quick_aim_hint_pill = std::wstring(classic_cutin_pick(
        lang,
        L"Select Aim [Arrows + Z/Enter]",
        L"\u0627\u062E\u062A\u0631 \u0627\u0644\u0632\u0627\u0648\u064A\u0629  \u00B7  \u0627\u0644\u0623\u0633\u0647\u0645 + \u202A[Z/Enter]\u202C",
        L"\u72D9\u3044\u3092\u6C7A\u5B9A [\u77E2\u5370 + Z/Enter]"));

    out.set_piece_tactical_pill = std::wstring(classic_cutin_pick(
        lang, L"Kick Order ", L"\u062A\u0631\u062A\u064A\u0628 \u0627\u0644\u062A\u0633\u062F\u064A\u062F ", L"\u8E74\u308B\u9806\u756A ")) +
        wrap_bidi(std::to_wstring(std::max<unsigned>(1u, input.round_number)) + (input.sudden_death ? L" SD" : L"/5"));

    return out;
}

} // namespace captain
