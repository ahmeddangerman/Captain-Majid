#include "captain/classic_cinematic_choreography.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace captain {
namespace {

constexpr std::uint64_t kFnv1aOffsetBasis = 14695981039346656037ULL;
constexpr std::uint64_t kFnv1aPrime = 1099511628211ULL;

constexpr ClassicChoreoBeatSpec make_beat_spec(
    ClassicChoreoBeatKind kind,
    ClassicChoreoCameraMode camera_mode,
    ClassicChoreoBannerKind banner_kind,
    ClassicChoreoSpriteClip primary_clip,
    ClassicChoreoSpriteClip secondary_clip,
    ClassicChoreoPortraitExpression primary_expr,
    ClassicChoreoPortraitExpression secondary_expr,
    ClassicChoreoBeatKind default_next_beat,
    std::uint16_t default_duration_frames,
    std::uint16_t intro_end_frame,
    std::uint16_t hitstop_start_frame,
    std::uint16_t hitstop_end_frame,
    std::uint16_t follow_through_start_frame,
    std::uint8_t peak_flash_alpha,
    std::uint8_t peak_shake_px,
    std::uint8_t stride_cycle_frames,
    std::uint8_t net_ripple_waves,
    float camera_zoom_target,
    std::uint8_t flags) noexcept {
    ClassicChoreoBeatSpec s{};
    s.kind = kind;
    s.camera_mode = camera_mode;
    s.banner_kind = banner_kind;
    s.primary_clip = primary_clip;
    s.secondary_clip = secondary_clip;
    s.primary_expr = primary_expr;
    s.secondary_expr = secondary_expr;
    s.default_next_beat = default_next_beat;
    s.default_duration_frames = default_duration_frames;
    s.intro_end_frame = intro_end_frame;
    s.hitstop_start_frame = hitstop_start_frame;
    s.hitstop_end_frame = hitstop_end_frame;
    s.follow_through_start_frame = follow_through_start_frame;
    s.peak_flash_alpha = peak_flash_alpha;
    s.peak_shake_px = peak_shake_px;
    s.stride_cycle_frames = stride_cycle_frames;
    s.net_ripple_waves = net_ripple_waves;
    s.camera_zoom_target = camera_zoom_target;
    s.flags = flags;
    return s;
}

constexpr std::array<ClassicChoreoBeatSpec, kClassicChoreoBeatKindCount> kBeatSpecs = {{
    make_beat_spec(
        ClassicChoreoBeatKind::none,
        ClassicChoreoCameraMode::fit_pitch,
        ClassicChoreoBannerKind::none,
        ClassicChoreoSpriteClip::idle,
        ClassicChoreoSpriteClip::idle,
        ClassicChoreoPortraitExpression::neutral,
        ClassicChoreoPortraitExpression::neutral,
        ClassicChoreoBeatKind::none,
        0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 1.0f, 0u),
    make_beat_spec(
        ClassicChoreoBeatKind::dribble_stride,
        ClassicChoreoCameraMode::follow_ball,
        ClassicChoreoBannerKind::none,
        ClassicChoreoSpriteClip::dribble,
        ClassicChoreoSpriteClip::run,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoPortraitExpression::neutral,
        ClassicChoreoBeatKind::none,
        16u, 2u, 0u, 0u, 14u, 0u, 0u, 16u, 0u, 1.25f,
        kClassicChoreoBeatFlagLooping),
    make_beat_spec(
        ClassicChoreoBeatKind::duel_clash,
        ClassicChoreoCameraMode::split_duel,
        ClassicChoreoBannerKind::duel_clash,
        ClassicChoreoSpriteClip::dribble,
        ClassicChoreoSpriteClip::tackle,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoPortraitExpression::shouting,
        ClassicChoreoBeatKind::none,
        26u, 5u, 10u, 14u, 18u, 160u, 3u, 0u, 0u, 1.45f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::special_shot_windup,
        ClassicChoreoCameraMode::zoom_actor,
        ClassicChoreoBannerKind::special_shot,
        ClassicChoreoSpriteClip::shoot,
        ClassicChoreoSpriteClip::block,
        ClassicChoreoPortraitExpression::shouting,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoBeatKind::special_shot_launch,
        34u, 8u, 24u, 28u, 29u, 180u, 2u, 0u, 0u, 1.85f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagAllowAutoChain | kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::special_shot_launch,
        ClassicChoreoCameraMode::zoom_actor,
        ClassicChoreoBannerKind::special_shot,
        ClassicChoreoSpriteClip::shoot,
        ClassicChoreoSpriteClip::block,
        ClassicChoreoPortraitExpression::shouting,
        ClassicChoreoPortraitExpression::shocked,
        ClassicChoreoBeatKind::special_shot_flight,
        18u, 2u, 3u, 8u, 12u, 220u, 5u, 0u, 0u, 1.70f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasTrail | kClassicChoreoBeatFlagAllowAutoChain),
    make_beat_spec(
        ClassicChoreoBeatKind::special_shot_flight,
        ClassicChoreoCameraMode::follow_ball,
        ClassicChoreoBannerKind::none,
        ClassicChoreoSpriteClip::shoot,
        ClassicChoreoSpriteClip::intercept,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoPortraitExpression::shocked,
        ClassicChoreoBeatKind::special_shot_impact,
        28u, 3u, 0u, 0u, 22u, 96u, 2u, 0u, 0u, 1.50f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasTrail | kClassicChoreoBeatFlagAllowAutoChain),
    make_beat_spec(
        ClassicChoreoBeatKind::special_shot_impact,
        ClassicChoreoCameraMode::split_duel,
        ClassicChoreoBannerKind::none,
        ClassicChoreoSpriteClip::shoot,
        ClassicChoreoSpriteClip::block,
        ClassicChoreoPortraitExpression::shouting,
        ClassicChoreoPortraitExpression::shocked,
        ClassicChoreoBeatKind::keeper_dive,
        18u, 2u, 3u, 9u, 12u, 240u, 6u, 0u, 0u, 1.65f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasTrail | kClassicChoreoBeatFlagAllowAutoChain),
    make_beat_spec(
        ClassicChoreoBeatKind::keeper_dive,
        ClassicChoreoCameraMode::goal_mouth,
        ClassicChoreoBannerKind::keeper_save,
        ClassicChoreoSpriteClip::block,
        ClassicChoreoSpriteClip::shoot,
        ClassicChoreoPortraitExpression::shouting,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoBeatKind::keeper_catch,
        24u, 4u, 10u, 14u, 17u, 120u, 2u, 0u, 0u, 1.60f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagAllowAutoChain),
    make_beat_spec(
        ClassicChoreoBeatKind::keeper_catch,
        ClassicChoreoCameraMode::goal_mouth,
        ClassicChoreoBannerKind::keeper_save,
        ClassicChoreoSpriteClip::intercept,
        ClassicChoreoSpriteClip::idle,
        ClassicChoreoPortraitExpression::smiling,
        ClassicChoreoPortraitExpression::shocked,
        ClassicChoreoBeatKind::none,
        22u, 3u, 4u, 8u, 15u, 140u, 2u, 0u, 0u, 1.55f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::keeper_punch,
        ClassicChoreoCameraMode::goal_mouth,
        ClassicChoreoBannerKind::keeper_save,
        ClassicChoreoSpriteClip::block,
        ClassicChoreoSpriteClip::run,
        ClassicChoreoPortraitExpression::shouting,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoBeatKind::none,
        20u, 2u, 4u, 8u, 13u, 180u, 4u, 0u, 0u, 1.55f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasTrail | kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::keeper_blow_away,
        ClassicChoreoCameraMode::goal_mouth,
        ClassicChoreoBannerKind::none,
        ClassicChoreoSpriteClip::stunned,
        ClassicChoreoSpriteClip::shoot,
        ClassicChoreoPortraitExpression::shocked,
        ClassicChoreoPortraitExpression::shouting,
        ClassicChoreoBeatKind::net_ripple,
        32u, 3u, 5u, 11u, 18u, 255u, 7u, 0u, 0u, 1.75f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasTrail | kClassicChoreoBeatFlagAllowAutoChain),
    make_beat_spec(
        ClassicChoreoBeatKind::net_ripple,
        ClassicChoreoCameraMode::goal_mouth,
        ClassicChoreoBannerKind::goal,
        ClassicChoreoSpriteClip::celebrate,
        ClassicChoreoSpriteClip::stunned,
        ClassicChoreoPortraitExpression::smiling,
        ClassicChoreoPortraitExpression::exhausted,
        ClassicChoreoBeatKind::none,
        30u, 4u, 5u, 9u, 20u, 200u, 4u, 0u, 4u, 1.65f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasNetRipple | kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::kickoff_beat,
        ClassicChoreoCameraMode::center_circle,
        ClassicChoreoBannerKind::kickoff,
        ClassicChoreoSpriteClip::idle,
        ClassicChoreoSpriteClip::idle,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoBeatKind::none,
        42u, 8u, 0u, 0u, 32u, 64u, 0u, 0u, 0u, 1.15f,
        kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::halftime_beat,
        ClassicChoreoCameraMode::fit_pitch,
        ClassicChoreoBannerKind::halftime,
        ClassicChoreoSpriteClip::idle,
        ClassicChoreoSpriteClip::idle,
        ClassicChoreoPortraitExpression::neutral,
        ClassicChoreoPortraitExpression::neutral,
        ClassicChoreoBeatKind::none,
        48u, 10u, 0u, 0u, 38u, 48u, 0u, 0u, 0u, 1.0f,
        kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::fulltime_beat,
        ClassicChoreoCameraMode::fit_pitch,
        ClassicChoreoBannerKind::fulltime,
        ClassicChoreoSpriteClip::celebrate,
        ClassicChoreoSpriteClip::stunned,
        ClassicChoreoPortraitExpression::smiling,
        ClassicChoreoPortraitExpression::exhausted,
        ClassicChoreoBeatKind::none,
        60u, 12u, 0u, 0u, 48u, 96u, 0u, 0u, 0u, 1.0f,
        kClassicChoreoBeatFlagHasBanner),
    make_beat_spec(
        ClassicChoreoBeatKind::pk_beat,
        ClassicChoreoCameraMode::pk_spot,
        ClassicChoreoBannerKind::penalty_shootout,
        ClassicChoreoSpriteClip::shoot,
        ClassicChoreoSpriteClip::block,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoPortraitExpression::determined,
        ClassicChoreoBeatKind::none,
        36u, 8u, 18u, 22u, 27u, 128u, 2u, 0u, 0u, 1.50f,
        kClassicChoreoBeatFlagIsCutIn | kClassicChoreoBeatFlagHasBanner)
}};

constexpr float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

constexpr float normalize_zero_f(float v) noexcept {
    return v == 0.0f ? 0.0f : v;
}

void fnv1a_byte(std::uint64_t& h, std::uint8_t b) noexcept {
    h ^= static_cast<std::uint64_t>(b);
    h *= kFnv1aPrime;
}

void fnv1a_u16(std::uint64_t& h, std::uint16_t v) noexcept {
    fnv1a_byte(h, static_cast<std::uint8_t>(v & 0xFFu));
    fnv1a_byte(h, static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void fnv1a_i16(std::uint64_t& h, std::int16_t v) noexcept {
    fnv1a_u16(h, static_cast<std::uint16_t>(v));
}

void fnv1a_u32(std::uint64_t& h, std::uint32_t v) noexcept {
    fnv1a_byte(h, static_cast<std::uint8_t>(v & 0xFFu));
    fnv1a_byte(h, static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    fnv1a_byte(h, static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    fnv1a_byte(h, static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
}

void fnv1a_f32(std::uint64_t& h, float v) noexcept {
    const float clean = normalize_zero_f(v);
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &clean, sizeof(bits));
    fnv1a_u32(h, bits);
}

void fnv1a_cmd(std::uint64_t& h, const ClassicChoreoCommand& cmd) noexcept {
    fnv1a_byte(h, static_cast<std::uint8_t>(cmd.beat_kind));
    fnv1a_byte(h, static_cast<std::uint8_t>(cmd.phase_category));
    fnv1a_byte(h, static_cast<std::uint8_t>(cmd.override_primary_clip));
    fnv1a_byte(h, static_cast<std::uint8_t>(cmd.override_secondary_clip));
    fnv1a_byte(h, static_cast<std::uint8_t>(cmd.override_primary_expr));
    fnv1a_byte(h, static_cast<std::uint8_t>(cmd.override_secondary_expr));
    fnv1a_byte(h, cmd.primary_actor_id);
    fnv1a_byte(h, cmd.secondary_actor_id);
    fnv1a_byte(h, cmd.primary_team_id);
    fnv1a_byte(h, cmd.secondary_team_id);
    fnv1a_byte(h, cmd.primary_stamina_pct);
    fnv1a_byte(h, cmd.secondary_stamina_pct);
    fnv1a_byte(h, cmd.special_move_id);
    fnv1a_byte(h, cmd.flags);
    fnv1a_u16(h, cmd.duration_override_frames);
    fnv1a_f32(h, cmd.target_x_px);
    fnv1a_f32(h, cmd.target_y_px);
    fnv1a_f32(h, cmd.velocity_x);
    fnv1a_f32(h, cmd.velocity_y);
    fnv1a_f32(h, cmd.intensity);
}

std::uint16_t effective_duration_for(
    const ClassicChoreoBeatSpec& spec,
    const ClassicChoreoCommand& cmd) noexcept {
    if (cmd.duration_override_frames > 0u) {
        return cmd.duration_override_frames;
    }
    return spec.default_duration_frames > 0u ? spec.default_duration_frames : std::uint16_t{1u};
}

ClassicChoreoSubPhase compute_sub_phase(
    const ClassicChoreoBeatSpec& spec,
    std::uint16_t elapsed,
    std::uint16_t total) noexcept {
    if (spec.kind == ClassicChoreoBeatKind::none || total == 0u) {
        return ClassicChoreoSubPhase::inactive;
    }
    if (elapsed >= total) {
        return ClassicChoreoSubPhase::complete;
    }
    const std::uint16_t spec_total = spec.default_duration_frames > 0u ? spec.default_duration_frames : total;
    const std::uint16_t scaled_intro = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(spec.intro_end_frame) * total) / spec_total);
    const std::uint16_t scaled_hit_start = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(spec.hitstop_start_frame) * total) / spec_total);
    const std::uint16_t scaled_hit_end = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(spec.hitstop_end_frame) * total) / spec_total);
    const std::uint16_t scaled_follow = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(spec.follow_through_start_frame) * total) / spec_total);

    if (scaled_hit_end > scaled_hit_start &&
        elapsed >= scaled_hit_start &&
        elapsed < scaled_hit_end) {
        return ClassicChoreoSubPhase::hitstop;
    }
    if (elapsed < scaled_intro) {
        return ClassicChoreoSubPhase::intro;
    }
    if (scaled_follow > 0u && elapsed >= scaled_follow) {
        return ClassicChoreoSubPhase::follow_through;
    }
    return ClassicChoreoSubPhase::active;
}

void begin_beat_internal(
    ClassicChoreographyState& state,
    const ClassicChoreoCommand& cmd) noexcept {
    const ClassicChoreoBeatSpec& spec = classic_choreo_beat_spec(cmd.beat_kind);
    state.active_beat = cmd.beat_kind;
    state.active_phase_category = cmd.phase_category;
    state.active_cmd = cmd;
    state.elapsed_frames = 0u;
    state.total_frames = effective_duration_for(spec, cmd);
    state.sub_phase = compute_sub_phase(spec, 0u, state.total_frames);
    state.ball_x_px = clamp_f(cmd.target_x_px, 0.0f, kClassicChoreoPitchWidthPx);
    state.ball_y_px = clamp_f(cmd.target_y_px, 0.0f, kClassicChoreoPitchHeightPx);
    if (spec.camera_mode == ClassicChoreoCameraMode::fit_pitch) {
        state.camera_x_px = 128.0f;
        state.camera_y_px = 120.0f;
    } else if (spec.camera_mode == ClassicChoreoCameraMode::center_circle) {
        state.camera_x_px = 128.0f;
        state.camera_y_px = 120.0f;
    }
    state.dribble_stride_phase = 0u;
    state.net_ripple_phase = 0u;
    state.streak_phase = 0u;
}

bool validate_state_integrity(const ClassicChoreographyState& state) noexcept {
    if (static_cast<std::size_t>(state.active_beat) >= kClassicChoreoBeatKindCount) {
        return false;
    }
    if (static_cast<std::size_t>(state.sub_phase) >= kClassicChoreoSubPhaseCount) {
        return false;
    }
    if (static_cast<std::size_t>(state.speed_mode) >= kClassicChoreoSpeedModeCount) {
        return false;
    }
    if (static_cast<std::size_t>(state.active_phase_category) >= kClassicChoreoMatchPhaseCategoryCount) {
        return false;
    }
    if (state.queue_count > kClassicChoreoMaxQueuedBeats ||
        state.queue_head >= kClassicChoreoMaxQueuedBeats) {
        return false;
    }
    if (state.active_beat != ClassicChoreoBeatKind::none &&
        (state.total_frames < kClassicChoreoMinDurationFrames ||
         state.total_frames > kClassicChoreoMaxDurationFrames)) {
        return false;
    }
    if (!std::isfinite(state.camera_x_px) || !std::isfinite(state.camera_y_px) ||
        !std::isfinite(state.camera_zoom) || !std::isfinite(state.ball_x_px) ||
        !std::isfinite(state.ball_y_px)) {
        return false;
    }
    return true;
}

ClassicChoreoStatus step_active_beat_once(ClassicChoreographyState& state) noexcept {
    if (state.active_beat == ClassicChoreoBeatKind::none) {
        if (state.queue_count > 0u) {
            const ClassicChoreoCommand next_cmd = state.queue[state.queue_head];
            state.queue_head = static_cast<std::uint8_t>((state.queue_head + 1u) % kClassicChoreoMaxQueuedBeats);
            state.queue_count = static_cast<std::uint8_t>(state.queue_count - 1u);
            begin_beat_internal(state, next_cmd);
        }
        return ClassicChoreoStatus::ok;
    }

    const ClassicChoreoBeatSpec& spec = classic_choreo_beat_spec(state.active_beat);
    std::uint16_t step_delta = 1u;
    if (state.speed_mode == ClassicChoreoSpeedMode::fast_2x) {
        step_delta = 2u;
    } else if (state.speed_mode == ClassicChoreoSpeedMode::instant) {
        step_delta = state.total_frames;
    }

    const std::uint32_t next_elapsed_u32 =
        static_cast<std::uint32_t>(state.elapsed_frames) + step_delta;
    const std::uint16_t next_elapsed = next_elapsed_u32 >= state.total_frames
        ? state.total_frames
        : static_cast<std::uint16_t>(next_elapsed_u32);
    state.elapsed_frames = next_elapsed;
    state.sub_phase = compute_sub_phase(spec, next_elapsed, state.total_frames);

    // Deterministic camera convergence toward active beat target & zoom.
    float target_cam_x = state.active_cmd.target_x_px;
    float target_cam_y = state.active_cmd.target_y_px;
    if (spec.camera_mode == ClassicChoreoCameraMode::fit_pitch ||
        spec.camera_mode == ClassicChoreoCameraMode::center_circle) {
        target_cam_x = 128.0f;
        target_cam_y = 120.0f;
    } else if (spec.camera_mode == ClassicChoreoCameraMode::pk_spot) {
        target_cam_x = 128.0f;
        target_cam_y = 96.0f;
    }
    const float cam_lerp = (state.speed_mode == ClassicChoreoSpeedMode::instant) ? 1.0f : 0.25f;
    state.camera_x_px = clamp_f(
        state.camera_x_px + (target_cam_x - state.camera_x_px) * cam_lerp,
        0.0f,
        kClassicChoreoPitchWidthPx);
    state.camera_y_px = clamp_f(
        state.camera_y_px + (target_cam_y - state.camera_y_px) * cam_lerp,
        0.0f,
        kClassicChoreoPitchHeightPx);
    state.camera_zoom = clamp_f(
        state.camera_zoom + (spec.camera_zoom_target - state.camera_zoom) * cam_lerp,
        kClassicChoreoMinZoom,
        kClassicChoreoMaxZoom);

    // Ball motion (paused during hitstop freeze frames).
    if (state.sub_phase != ClassicChoreoSubPhase::hitstop) {
        const float dt = static_cast<float>(step_delta);
        state.ball_x_px = clamp_f(
            state.ball_x_px + state.active_cmd.velocity_x * dt,
            0.0f,
            kClassicChoreoPitchWidthPx);
        state.ball_y_px = clamp_f(
            state.ball_y_px + state.active_cmd.velocity_y * dt,
            0.0f,
            kClassicChoreoPitchHeightPx);
    }

    if (spec.stride_cycle_frames > 0u) {
        const std::uint16_t quarter = std::max<std::uint16_t>(
            1u,
            static_cast<std::uint16_t>(spec.stride_cycle_frames / 4u));
        state.dribble_stride_phase = static_cast<std::uint8_t>((state.elapsed_frames / quarter) % 4u);
    }
    if ((spec.flags & kClassicChoreoBeatFlagHasNetRipple) != 0u) {
        state.net_ripple_phase = static_cast<std::uint8_t>((state.elapsed_frames / 3u) % 8u);
    }
    if ((spec.flags & kClassicChoreoBeatFlagHasTrail) != 0u) {
        state.streak_phase = static_cast<std::uint8_t>((state.elapsed_frames / 2u) % 8u);
    }

    if (state.elapsed_frames >= state.total_frames) {
        ++state.completed_beats;
        if (state.queue_count > 0u) {
            const ClassicChoreoCommand next_cmd = state.queue[state.queue_head];
            state.queue_head = static_cast<std::uint8_t>((state.queue_head + 1u) % kClassicChoreoMaxQueuedBeats);
            state.queue_count = static_cast<std::uint8_t>(state.queue_count - 1u);
            begin_beat_internal(state, next_cmd);
        } else if ((spec.flags & kClassicChoreoBeatFlagLooping) != 0u &&
                   (state.active_cmd.flags & kClassicChoreoCmdFlagLoopStride) != 0u) {
            state.elapsed_frames = 0u;
            state.sub_phase = compute_sub_phase(spec, 0u, state.total_frames);
        } else if ((spec.flags & kClassicChoreoBeatFlagAllowAutoChain) != 0u &&
                   (state.active_cmd.flags & kClassicChoreoCmdFlagAutoChain) != 0u &&
                   spec.default_next_beat != ClassicChoreoBeatKind::none) {
            ClassicChoreoCommand chained = state.active_cmd;
            chained.beat_kind = spec.default_next_beat;
            chained.duration_override_frames = 0u;
            chained.target_x_px = state.ball_x_px;
            chained.target_y_px = state.ball_y_px;
            chained.flags = static_cast<std::uint8_t>(
                chained.flags & ~kClassicChoreoCmdFlagValidatePhaseMatch);
            begin_beat_internal(state, chained);
        } else {
            state.active_beat = ClassicChoreoBeatKind::none;
            state.sub_phase = ClassicChoreoSubPhase::complete;
        }
    }

    return ClassicChoreoStatus::ok;
}

void resolve_dynamic_clips_and_expressions(
    const ClassicChoreographyState& state,
    const ClassicChoreoBeatSpec& spec,
    ClassicChoreoSpriteClip& primary_clip,
    ClassicChoreoSpriteClip& secondary_clip,
    ClassicChoreoPortraitExpression& primary_expr,
    ClassicChoreoPortraitExpression& secondary_expr) noexcept {
    primary_clip = spec.primary_clip;
    secondary_clip = spec.secondary_clip;
    primary_expr = spec.primary_expr;
    secondary_expr = spec.secondary_expr;

    switch (state.active_beat) {
    case ClassicChoreoBeatKind::dribble_stride:
        primary_clip = ClassicChoreoSpriteClip::dribble;
        secondary_clip = ClassicChoreoSpriteClip::run;
        primary_expr = (state.active_cmd.primary_stamina_pct < 25u)
            ? ClassicChoreoPortraitExpression::exhausted
            : ClassicChoreoPortraitExpression::determined;
        break;
    case ClassicChoreoBeatKind::duel_clash:
        if (state.sub_phase == ClassicChoreoSubPhase::intro) {
            primary_clip = ClassicChoreoSpriteClip::dribble;
            secondary_clip = ClassicChoreoSpriteClip::run;
            primary_expr = ClassicChoreoPortraitExpression::determined;
            secondary_expr = ClassicChoreoPortraitExpression::determined;
        } else if (state.sub_phase == ClassicChoreoSubPhase::follow_through) {
            primary_clip = (state.active_cmd.primary_stamina_pct < 20u)
                ? ClassicChoreoSpriteClip::stunned
                : ClassicChoreoSpriteClip::dribble;
            secondary_clip = ClassicChoreoSpriteClip::tackle;
            primary_expr = (state.active_cmd.primary_stamina_pct < 25u)
                ? ClassicChoreoPortraitExpression::exhausted
                : ClassicChoreoPortraitExpression::determined;
        } else {
            primary_clip = ClassicChoreoSpriteClip::dribble;
            secondary_clip = ClassicChoreoSpriteClip::tackle;
            primary_expr = ClassicChoreoPortraitExpression::shouting;
            secondary_expr = ClassicChoreoPortraitExpression::shouting;
        }
        break;
    case ClassicChoreoBeatKind::special_shot_windup:
        if (state.sub_phase == ClassicChoreoSubPhase::intro) {
            primary_clip = ClassicChoreoSpriteClip::run;
            primary_expr = ClassicChoreoPortraitExpression::determined;
        } else {
            primary_clip = ClassicChoreoSpriteClip::shoot;
            primary_expr = ClassicChoreoPortraitExpression::shouting;
        }
        break;
    case ClassicChoreoBeatKind::keeper_dive:
        if (state.sub_phase == ClassicChoreoSubPhase::intro) {
            primary_expr = ClassicChoreoPortraitExpression::determined;
        } else {
            primary_expr = ClassicChoreoPortraitExpression::shouting;
        }
        break;
    case ClassicChoreoBeatKind::keeper_catch:
        if (state.sub_phase == ClassicChoreoSubPhase::follow_through) {
            primary_clip = ClassicChoreoSpriteClip::idle;
            primary_expr = (state.active_cmd.primary_stamina_pct < 20u)
                ? ClassicChoreoPortraitExpression::exhausted
                : ClassicChoreoPortraitExpression::smiling;
        } else {
            primary_clip = ClassicChoreoSpriteClip::intercept;
            primary_expr = ClassicChoreoPortraitExpression::shouting;
        }
        break;
    case ClassicChoreoBeatKind::keeper_blow_away:
        primary_clip = ClassicChoreoSpriteClip::stunned;
        primary_expr = (state.sub_phase == ClassicChoreoSubPhase::follow_through)
            ? ClassicChoreoPortraitExpression::exhausted
            : ClassicChoreoPortraitExpression::shocked;
        secondary_clip = ClassicChoreoSpriteClip::shoot;
        secondary_expr = ClassicChoreoPortraitExpression::shouting;
        break;
    case ClassicChoreoBeatKind::net_ripple:
        primary_clip = ClassicChoreoSpriteClip::celebrate;
        secondary_clip = ClassicChoreoSpriteClip::stunned;
        primary_expr = (state.sub_phase == ClassicChoreoSubPhase::intro)
            ? ClassicChoreoPortraitExpression::shouting
            : ClassicChoreoPortraitExpression::smiling;
        secondary_expr = (state.sub_phase == ClassicChoreoSubPhase::intro)
            ? ClassicChoreoPortraitExpression::shocked
            : ClassicChoreoPortraitExpression::exhausted;
        break;
    case ClassicChoreoBeatKind::halftime_beat:
        primary_clip = ClassicChoreoSpriteClip::idle;
        secondary_clip = ClassicChoreoSpriteClip::idle;
        primary_expr = (state.active_cmd.primary_stamina_pct < 40u)
            ? ClassicChoreoPortraitExpression::exhausted
            : ClassicChoreoPortraitExpression::neutral;
        secondary_expr = (state.active_cmd.secondary_stamina_pct < 40u)
            ? ClassicChoreoPortraitExpression::exhausted
            : ClassicChoreoPortraitExpression::neutral;
        break;
    case ClassicChoreoBeatKind::pk_beat:
        primary_clip = (state.sub_phase == ClassicChoreoSubPhase::intro)
            ? ClassicChoreoSpriteClip::idle
            : ClassicChoreoSpriteClip::shoot;
        secondary_clip = ClassicChoreoSpriteClip::block;
        primary_expr = (state.sub_phase == ClassicChoreoSubPhase::hitstop ||
                        state.sub_phase == ClassicChoreoSubPhase::follow_through)
            ? ClassicChoreoPortraitExpression::shouting
            : ClassicChoreoPortraitExpression::determined;
        break;
    default:
        break;
    }

    if ((state.active_cmd.flags & kClassicChoreoCmdFlagUseOverrides) != 0u) {
        primary_clip = state.active_cmd.override_primary_clip;
        secondary_clip = state.active_cmd.override_secondary_clip;
        primary_expr = state.active_cmd.override_primary_expr;
        secondary_expr = state.active_cmd.override_secondary_expr;
    }
}

} // namespace

std::string_view classic_choreo_sprite_clip_key(ClassicChoreoSpriteClip clip) noexcept {
    switch (clip) {
    case ClassicChoreoSpriteClip::idle: return "idle";
    case ClassicChoreoSpriteClip::run: return "run";
    case ClassicChoreoSpriteClip::dribble: return "dribble";
    case ClassicChoreoSpriteClip::shoot: return "shoot";
    case ClassicChoreoSpriteClip::pass: return "pass";
    case ClassicChoreoSpriteClip::tackle: return "tackle";
    case ClassicChoreoSpriteClip::block: return "block";
    case ClassicChoreoSpriteClip::intercept: return "intercept";
    case ClassicChoreoSpriteClip::stunned: return "stunned";
    case ClassicChoreoSpriteClip::celebrate: return "celebrate";
    }
    return "idle";
}

bool parse_classic_choreo_sprite_clip_key(
    std::string_view key,
    ClassicChoreoSpriteClip& out_clip) noexcept {
    for (std::size_t i = 0u; i < kClassicChoreoSpriteClipCount; ++i) {
        const auto candidate = static_cast<ClassicChoreoSpriteClip>(i);
        if (key == classic_choreo_sprite_clip_key(candidate)) {
            out_clip = candidate;
            return true;
        }
    }
    return false;
}

std::string_view classic_choreo_portrait_expression_key(
    ClassicChoreoPortraitExpression expr) noexcept {
    switch (expr) {
    case ClassicChoreoPortraitExpression::neutral: return "neutral";
    case ClassicChoreoPortraitExpression::determined: return "determined";
    case ClassicChoreoPortraitExpression::shocked: return "shocked";
    case ClassicChoreoPortraitExpression::shouting: return "shouting";
    case ClassicChoreoPortraitExpression::smiling: return "smiling";
    case ClassicChoreoPortraitExpression::exhausted: return "exhausted";
    }
    return "neutral";
}

bool parse_classic_choreo_portrait_expression_key(
    std::string_view key,
    ClassicChoreoPortraitExpression& out_expr) noexcept {
    for (std::size_t i = 0u; i < kClassicChoreoPortraitExpressionCount; ++i) {
        const auto candidate = static_cast<ClassicChoreoPortraitExpression>(i);
        if (key == classic_choreo_portrait_expression_key(candidate)) {
            out_expr = candidate;
            return true;
        }
    }
    return false;
}

const char* classic_choreo_status_name(ClassicChoreoStatus status) noexcept {
    switch (status) {
    case ClassicChoreoStatus::ok: return "ok";
    case ClassicChoreoStatus::invalid_enum: return "invalid_enum";
    case ClassicChoreoStatus::out_of_bounds: return "out_of_bounds";
    case ClassicChoreoStatus::non_finite_value: return "non_finite_value";
    case ClassicChoreoStatus::invalid_phase: return "invalid_phase";
    case ClassicChoreoStatus::invalid_sequence: return "invalid_sequence";
    case ClassicChoreoStatus::queue_full: return "queue_full";
    case ClassicChoreoStatus::no_active_beat: return "no_active_beat";
    }
    return "unknown";
}

const char* classic_choreo_beat_name(ClassicChoreoBeatKind kind) noexcept {
    switch (kind) {
    case ClassicChoreoBeatKind::none: return "none";
    case ClassicChoreoBeatKind::dribble_stride: return "dribble_stride";
    case ClassicChoreoBeatKind::duel_clash: return "duel_clash";
    case ClassicChoreoBeatKind::special_shot_windup: return "special_shot_windup";
    case ClassicChoreoBeatKind::special_shot_launch: return "special_shot_launch";
    case ClassicChoreoBeatKind::special_shot_flight: return "special_shot_flight";
    case ClassicChoreoBeatKind::special_shot_impact: return "special_shot_impact";
    case ClassicChoreoBeatKind::keeper_dive: return "keeper_dive";
    case ClassicChoreoBeatKind::keeper_catch: return "keeper_catch";
    case ClassicChoreoBeatKind::keeper_punch: return "keeper_punch";
    case ClassicChoreoBeatKind::keeper_blow_away: return "keeper_blow_away";
    case ClassicChoreoBeatKind::net_ripple: return "net_ripple";
    case ClassicChoreoBeatKind::kickoff_beat: return "kickoff_beat";
    case ClassicChoreoBeatKind::halftime_beat: return "halftime_beat";
    case ClassicChoreoBeatKind::fulltime_beat: return "fulltime_beat";
    case ClassicChoreoBeatKind::pk_beat: return "pk_beat";
    }
    return "unknown";
}

const char* classic_choreo_sub_phase_name(ClassicChoreoSubPhase sub_phase) noexcept {
    switch (sub_phase) {
    case ClassicChoreoSubPhase::inactive: return "inactive";
    case ClassicChoreoSubPhase::intro: return "intro";
    case ClassicChoreoSubPhase::active: return "active";
    case ClassicChoreoSubPhase::hitstop: return "hitstop";
    case ClassicChoreoSubPhase::follow_through: return "follow_through";
    case ClassicChoreoSubPhase::complete: return "complete";
    }
    return "unknown";
}

const char* classic_choreo_camera_mode_name(ClassicChoreoCameraMode mode) noexcept {
    switch (mode) {
    case ClassicChoreoCameraMode::fit_pitch: return "fit_pitch";
    case ClassicChoreoCameraMode::follow_ball: return "follow_ball";
    case ClassicChoreoCameraMode::zoom_actor: return "zoom_actor";
    case ClassicChoreoCameraMode::split_duel: return "split_duel";
    case ClassicChoreoCameraMode::goal_mouth: return "goal_mouth";
    case ClassicChoreoCameraMode::center_circle: return "center_circle";
    case ClassicChoreoCameraMode::pk_spot: return "pk_spot";
    }
    return "unknown";
}

const char* classic_choreo_banner_name(ClassicChoreoBannerKind banner) noexcept {
    switch (banner) {
    case ClassicChoreoBannerKind::none: return "none";
    case ClassicChoreoBannerKind::kickoff: return "kickoff";
    case ClassicChoreoBannerKind::halftime: return "halftime";
    case ClassicChoreoBannerKind::fulltime: return "fulltime";
    case ClassicChoreoBannerKind::penalty_shootout: return "penalty_shootout";
    case ClassicChoreoBannerKind::special_shot: return "special_shot";
    case ClassicChoreoBannerKind::duel_clash: return "duel_clash";
    case ClassicChoreoBannerKind::goal: return "goal";
    case ClassicChoreoBannerKind::keeper_save: return "keeper_save";
    }
    return "unknown";
}

const std::array<ClassicChoreoBeatSpec, kClassicChoreoBeatKindCount>&
classic_choreo_beat_table() noexcept {
    return kBeatSpecs;
}

const ClassicChoreoBeatSpec& classic_choreo_beat_spec(ClassicChoreoBeatKind kind) noexcept {
    const auto idx = static_cast<std::size_t>(kind);
    if (idx < kBeatSpecs.size()) {
        return kBeatSpecs[idx];
    }
    return kBeatSpecs[0u];
}

bool classic_choreo_phase_allows_beat(
    ClassicChoreoMatchPhaseCategory phase,
    ClassicChoreoBeatKind beat) noexcept {
    switch (phase) {
    case ClassicChoreoMatchPhaseCategory::field_dribble:
        return beat == ClassicChoreoBeatKind::dribble_stride;
    case ClassicChoreoMatchPhaseCategory::field_pass:
        return beat == ClassicChoreoBeatKind::dribble_stride ||
               beat == ClassicChoreoBeatKind::duel_clash ||
               beat == ClassicChoreoBeatKind::special_shot_flight;
    case ClassicChoreoMatchPhaseCategory::field_duel:
        return beat == ClassicChoreoBeatKind::duel_clash;
    case ClassicChoreoMatchPhaseCategory::shot_windup:
        return beat == ClassicChoreoBeatKind::special_shot_windup ||
               beat == ClassicChoreoBeatKind::special_shot_launch;
    case ClassicChoreoMatchPhaseCategory::shot_flight:
        return beat == ClassicChoreoBeatKind::special_shot_flight;
    case ClassicChoreoMatchPhaseCategory::shot_impact:
        return beat == ClassicChoreoBeatKind::special_shot_impact ||
               beat == ClassicChoreoBeatKind::duel_clash;
    case ClassicChoreoMatchPhaseCategory::keeper_save:
        return beat == ClassicChoreoBeatKind::keeper_dive ||
               beat == ClassicChoreoBeatKind::keeper_catch ||
               beat == ClassicChoreoBeatKind::keeper_punch ||
               beat == ClassicChoreoBeatKind::keeper_blow_away;
    case ClassicChoreoMatchPhaseCategory::goal_scored:
        return beat == ClassicChoreoBeatKind::net_ripple ||
               beat == ClassicChoreoBeatKind::keeper_blow_away;
    case ClassicChoreoMatchPhaseCategory::kickoff:
        return beat == ClassicChoreoBeatKind::kickoff_beat;
    case ClassicChoreoMatchPhaseCategory::halftime:
        return beat == ClassicChoreoBeatKind::halftime_beat;
    case ClassicChoreoMatchPhaseCategory::fulltime:
        return beat == ClassicChoreoBeatKind::fulltime_beat;
    case ClassicChoreoMatchPhaseCategory::penalty_kick:
        return beat == ClassicChoreoBeatKind::pk_beat ||
               beat == ClassicChoreoBeatKind::keeper_dive ||
               beat == ClassicChoreoBeatKind::keeper_catch ||
               beat == ClassicChoreoBeatKind::keeper_punch ||
               beat == ClassicChoreoBeatKind::net_ripple;
    }
    return false;
}

ClassicChoreoBeatKind classic_choreo_default_beat_for_phase(
    ClassicChoreoMatchPhaseCategory phase,
    bool is_special_move) noexcept {
    switch (phase) {
    case ClassicChoreoMatchPhaseCategory::field_dribble:
        return ClassicChoreoBeatKind::dribble_stride;
    case ClassicChoreoMatchPhaseCategory::field_pass:
        return is_special_move
            ? ClassicChoreoBeatKind::special_shot_flight
            : ClassicChoreoBeatKind::dribble_stride;
    case ClassicChoreoMatchPhaseCategory::field_duel:
        return ClassicChoreoBeatKind::duel_clash;
    case ClassicChoreoMatchPhaseCategory::shot_windup:
        return is_special_move
            ? ClassicChoreoBeatKind::special_shot_windup
            : ClassicChoreoBeatKind::special_shot_launch;
    case ClassicChoreoMatchPhaseCategory::shot_flight:
        return ClassicChoreoBeatKind::special_shot_flight;
    case ClassicChoreoMatchPhaseCategory::shot_impact:
        return ClassicChoreoBeatKind::special_shot_impact;
    case ClassicChoreoMatchPhaseCategory::keeper_save:
        return ClassicChoreoBeatKind::keeper_dive;
    case ClassicChoreoMatchPhaseCategory::goal_scored:
        return ClassicChoreoBeatKind::net_ripple;
    case ClassicChoreoMatchPhaseCategory::kickoff:
        return ClassicChoreoBeatKind::kickoff_beat;
    case ClassicChoreoMatchPhaseCategory::halftime:
        return ClassicChoreoBeatKind::halftime_beat;
    case ClassicChoreoMatchPhaseCategory::fulltime:
        return ClassicChoreoBeatKind::fulltime_beat;
    case ClassicChoreoMatchPhaseCategory::penalty_kick:
        return ClassicChoreoBeatKind::pk_beat;
    }
    return ClassicChoreoBeatKind::none;
}

ClassicChoreoStatus validate_classic_choreo_command(const ClassicChoreoCommand& cmd) noexcept {
    const auto beat_idx = static_cast<std::size_t>(cmd.beat_kind);
    if (beat_idx == 0u || beat_idx >= kClassicChoreoBeatKindCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (static_cast<std::size_t>(cmd.phase_category) >= kClassicChoreoMatchPhaseCategoryCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (static_cast<std::size_t>(cmd.override_primary_clip) >= kClassicChoreoSpriteClipCount ||
        static_cast<std::size_t>(cmd.override_secondary_clip) >= kClassicChoreoSpriteClipCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (static_cast<std::size_t>(cmd.override_primary_expr) >= kClassicChoreoPortraitExpressionCount ||
        static_cast<std::size_t>(cmd.override_secondary_expr) >= kClassicChoreoPortraitExpressionCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (cmd.primary_team_id >= kClassicChoreoMaxTeamCount ||
        cmd.secondary_team_id >= kClassicChoreoMaxTeamCount) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (cmd.primary_stamina_pct > kClassicChoreoMaxStaminaPct ||
        cmd.secondary_stamina_pct > kClassicChoreoMaxStaminaPct) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (cmd.duration_override_frames > kClassicChoreoMaxDurationFrames) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (!std::isfinite(cmd.target_x_px) || !std::isfinite(cmd.target_y_px) ||
        !std::isfinite(cmd.velocity_x) || !std::isfinite(cmd.velocity_y) ||
        !std::isfinite(cmd.intensity)) {
        return ClassicChoreoStatus::non_finite_value;
    }
    if (cmd.target_x_px < 0.0f || cmd.target_x_px > kClassicChoreoPitchWidthPx ||
        cmd.target_y_px < 0.0f || cmd.target_y_px > kClassicChoreoPitchHeightPx) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (cmd.velocity_x < -kClassicChoreoMaxVelocityPxPerFrame ||
        cmd.velocity_x > kClassicChoreoMaxVelocityPxPerFrame ||
        cmd.velocity_y < -kClassicChoreoMaxVelocityPxPerFrame ||
        cmd.velocity_y > kClassicChoreoMaxVelocityPxPerFrame) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (cmd.intensity < 0.0f || cmd.intensity > kClassicChoreoMaxIntensity) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if ((cmd.flags & kClassicChoreoCmdFlagValidatePhaseMatch) != 0u &&
        !classic_choreo_phase_allows_beat(cmd.phase_category, cmd.beat_kind)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    return ClassicChoreoStatus::ok;
}

void classic_choreo_reset(ClassicChoreographyState& state) noexcept {
    state = ClassicChoreographyState{};
}

ClassicChoreoStatus classic_choreo_set_speed_mode(
    ClassicChoreographyState& state,
    ClassicChoreoSpeedMode mode) noexcept {
    if (static_cast<std::size_t>(mode) >= kClassicChoreoSpeedModeCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    state.speed_mode = mode;
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_trigger(
    ClassicChoreographyState& state,
    const ClassicChoreoCommand& cmd) noexcept {
    if (!validate_state_integrity(state)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus validation = validate_classic_choreo_command(cmd);
    if (validation != ClassicChoreoStatus::ok) {
        return validation;
    }
    state.queue_head = 0u;
    state.queue_count = 0u;
    state.queue = {};
    begin_beat_internal(state, cmd);
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_enqueue(
    ClassicChoreographyState& state,
    const ClassicChoreoCommand& cmd) noexcept {
    if (!validate_state_integrity(state)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus validation = validate_classic_choreo_command(cmd);
    if (validation != ClassicChoreoStatus::ok) {
        return validation;
    }
    if (state.active_beat == ClassicChoreoBeatKind::none) {
        begin_beat_internal(state, cmd);
        return ClassicChoreoStatus::ok;
    }
    if (state.queue_count >= kClassicChoreoMaxQueuedBeats) {
        return ClassicChoreoStatus::queue_full;
    }
    const std::size_t tail = (static_cast<std::size_t>(state.queue_head) + state.queue_count) %
                             kClassicChoreoMaxQueuedBeats;
    state.queue[tail] = cmd;
    state.queue_count = static_cast<std::uint8_t>(state.queue_count + 1u);
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_trigger_sequence(
    ClassicChoreographyState& state,
    const ClassicChoreoCommand* cmds,
    std::size_t count) noexcept {
    if (!validate_state_integrity(state)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (cmds == nullptr || count == 0u) {
        return ClassicChoreoStatus::invalid_sequence;
    }
    if (count > kClassicChoreoMaxChainLength) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    for (std::size_t i = 0u; i < count; ++i) {
        const ClassicChoreoStatus st = validate_classic_choreo_command(cmds[i]);
        if (st != ClassicChoreoStatus::ok) {
            return st;
        }
    }
    state.queue_head = 0u;
    state.queue_count = 0u;
    state.queue = {};
    begin_beat_internal(state, cmds[0u]);
    for (std::size_t i = 1u; i < count; ++i) {
        state.queue[i - 1u] = cmds[i];
        state.queue_count = static_cast<std::uint8_t>(state.queue_count + 1u);
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_advance_frame(
    ClassicChoreographyState& state,
    std::uint16_t frames) noexcept {
    if (!validate_state_integrity(state)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (frames < kClassicChoreoMinDurationFrames || frames > kClassicChoreoMaxDurationFrames) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    for (std::uint16_t f = 0u; f < frames; ++f) {
        ++state.total_ticks;
        const ClassicChoreoStatus st = step_active_beat_once(state);
        if (st != ClassicChoreoStatus::ok) {
            return st;
        }
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_skip_active(ClassicChoreographyState& state) noexcept {
    if (!validate_state_integrity(state)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (state.active_beat == ClassicChoreoBeatKind::none) {
        return ClassicChoreoStatus::no_active_beat;
    }
    ++state.completed_beats;
    if (state.queue_count > 0u) {
        const ClassicChoreoCommand next_cmd = state.queue[state.queue_head];
        state.queue_head = static_cast<std::uint8_t>((state.queue_head + 1u) % kClassicChoreoMaxQueuedBeats);
        state.queue_count = static_cast<std::uint8_t>(state.queue_count - 1u);
        begin_beat_internal(state, next_cmd);
    } else {
        state.active_beat = ClassicChoreoBeatKind::none;
        state.sub_phase = ClassicChoreoSubPhase::complete;
        state.elapsed_frames = state.total_frames;
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreographyFrameOutput classic_choreo_sample_frame(
    const ClassicChoreographyState& state) noexcept {
    ClassicChoreographyFrameOutput out{};
    out.camera_x_px = state.camera_x_px;
    out.camera_y_px = state.camera_y_px;
    out.camera_zoom = state.camera_zoom;
    out.ball_x_px = state.ball_x_px;
    out.ball_y_px = state.ball_y_px;
    out.rtl_layout = (state.active_cmd.flags & kClassicChoreoCmdFlagRtlLayout) != 0u;

    if (state.active_beat == ClassicChoreoBeatKind::none ||
        static_cast<std::size_t>(state.active_beat) >= kClassicChoreoBeatKindCount ||
        state.total_frames == 0u) {
        out.active = false;
        out.sub_phase = state.sub_phase;
        return out;
    }

    const ClassicChoreoBeatSpec& spec = classic_choreo_beat_spec(state.active_beat);
    out.active = true;
    out.beat_kind = state.active_beat;
    out.sub_phase = state.sub_phase;
    out.hitstop_active = (state.sub_phase == ClassicChoreoSubPhase::hitstop);
    out.trail_active = (spec.flags & kClassicChoreoBeatFlagHasTrail) != 0u;
    out.net_ripple_active = (spec.flags & kClassicChoreoBeatFlagHasNetRipple) != 0u;
    out.banner_visible = (spec.flags & kClassicChoreoBeatFlagHasBanner) != 0u &&
                         spec.banner_kind != ClassicChoreoBannerKind::none;
    out.camera_mode = spec.camera_mode;
    out.banner_kind = spec.banner_kind;
    out.primary_actor_id = state.active_cmd.primary_actor_id;
    out.secondary_actor_id = state.active_cmd.secondary_actor_id;
    out.primary_flip_x = (state.active_cmd.flags & kClassicChoreoCmdFlagPrimaryFacingLeft) != 0u;
    out.secondary_flip_x = !out.primary_flip_x;
    out.elapsed_frames = state.elapsed_frames;
    out.total_frames = state.total_frames;
    out.progress_pct = static_cast<std::uint8_t>(std::min<std::uint32_t>(
        100u,
        (static_cast<std::uint32_t>(state.elapsed_frames) * 100u) / state.total_frames));
    out.stride_phase = state.dribble_stride_phase;
    out.net_ripple_phase = state.net_ripple_phase;
    out.streak_phase = state.streak_phase;

    resolve_dynamic_clips_and_expressions(
        state,
        spec,
        out.primary_clip,
        out.secondary_clip,
        out.primary_expr,
        out.secondary_expr);

    // Flash & shake envelope (deterministic scaled by intensity).
    const float intensity = clamp_f(state.active_cmd.intensity, 0.0f, kClassicChoreoMaxIntensity);
    if (spec.peak_flash_alpha > 0u) {
        float flash_factor = 0.0f;
        if (out.hitstop_active) {
            flash_factor = 1.0f;
        } else if (state.sub_phase == ClassicChoreoSubPhase::active) {
            flash_factor = 0.45f;
        } else if (state.sub_phase == ClassicChoreoSubPhase::intro) {
            flash_factor = 0.25f;
        }
        const float scaled_alpha = static_cast<float>(spec.peak_flash_alpha) * flash_factor * intensity;
        out.flash_alpha = static_cast<std::uint8_t>(std::min<int>(255, static_cast<int>(scaled_alpha)));
    }

    if (spec.peak_shake_px > 0u &&
        (out.hitstop_active || state.sub_phase == ClassicChoreoSubPhase::active)) {
        const int mag = std::max(
            0,
            static_cast<int>(static_cast<float>(spec.peak_shake_px) * intensity));
        const int sign_x = ((state.elapsed_frames % 2u) == 0u) ? 1 : -1;
        const int sign_y = (((state.elapsed_frames / 2u) % 2u) == 0u) ? 1 : -1;
        out.shake_offset_x = static_cast<std::int16_t>(sign_x * mag);
        out.shake_offset_y = static_cast<std::int16_t>(sign_y * (mag / 2));
    }

    // Banner slide envelope (0 -> 100 during intro, 100 during active, 100 -> 0 during follow_through).
    if (out.banner_visible) {
        if (state.sub_phase == ClassicChoreoSubPhase::intro && out.progress_pct < 25u) {
            out.banner_slide_pct = static_cast<std::uint8_t>(std::min<int>(100, out.progress_pct * 4));
        } else if (state.sub_phase == ClassicChoreoSubPhase::follow_through && out.progress_pct > 75u) {
            out.banner_slide_pct = static_cast<std::uint8_t>(std::max<int>(0, (100 - out.progress_pct) * 4));
        } else {
            out.banner_slide_pct = 100u;
        }
    }

    // Per-beat actor displacement & net ripple amplitude.
    if (state.active_beat == ClassicChoreoBeatKind::dribble_stride) {
        out.primary_offset_y = static_cast<std::int16_t>((out.stride_phase == 1u || out.stride_phase == 3u) ? -1 : 0);
    } else if (state.active_beat == ClassicChoreoBeatKind::keeper_dive) {
        const int dir = out.primary_flip_x ? -1 : 1;
        out.primary_offset_x = static_cast<std::int16_t>(dir * static_cast<int>((out.progress_pct * 12u) / 100u));
        out.primary_offset_y = static_cast<std::int16_t>(out.hitstop_active ? -2 : -1);
    } else if (state.active_beat == ClassicChoreoBeatKind::keeper_blow_away) {
        const int dir = out.primary_flip_x ? 1 : -1;
        out.primary_offset_x = static_cast<std::int16_t>(dir * static_cast<int>((out.progress_pct * 18u) / 100u));
        out.primary_offset_y = static_cast<std::int16_t>(-3);
    }

    if (out.net_ripple_active) {
        const float progress_norm = static_cast<float>(state.elapsed_frames) /
                                    static_cast<float>(state.total_frames);
        const float decay = 1.0f - progress_norm;
        const float angle = progress_norm *
            static_cast<float>(spec.net_ripple_waves) * 6.2831853f;
        out.net_ripple_amplitude = clamp_f(std::sin(angle) * decay * intensity, -2.0f, 2.0f);
    }

    return out;
}

std::uint64_t classic_choreography_state_digest(
    const ClassicChoreographyState& state) noexcept {
    std::uint64_t h = kFnv1aOffsetBasis;
    fnv1a_byte(h, static_cast<std::uint8_t>(state.active_beat));
    fnv1a_byte(h, static_cast<std::uint8_t>(state.sub_phase));
    fnv1a_byte(h, static_cast<std::uint8_t>(state.speed_mode));
    fnv1a_byte(h, static_cast<std::uint8_t>(state.active_phase_category));
    fnv1a_byte(h, state.queue_head);
    fnv1a_byte(h, state.queue_count);
    fnv1a_u16(h, state.elapsed_frames);
    fnv1a_u16(h, state.total_frames);
    fnv1a_u32(h, state.total_ticks);
    fnv1a_u32(h, state.completed_beats);
    fnv1a_cmd(h, state.active_cmd);
    const std::size_t q_count = std::min<std::size_t>(state.queue_count, kClassicChoreoMaxQueuedBeats);
    for (std::size_t i = 0u; i < q_count; ++i) {
        const std::size_t idx = (static_cast<std::size_t>(state.queue_head) + i) % kClassicChoreoMaxQueuedBeats;
        fnv1a_cmd(h, state.queue[idx]);
    }
    fnv1a_f32(h, state.camera_x_px);
    fnv1a_f32(h, state.camera_y_px);
    fnv1a_f32(h, state.camera_zoom);
    fnv1a_f32(h, state.ball_x_px);
    fnv1a_f32(h, state.ball_y_px);
    fnv1a_byte(h, state.dribble_stride_phase);
    fnv1a_byte(h, state.net_ripple_phase);
    fnv1a_byte(h, state.streak_phase);
    return h;
}

std::uint64_t classic_choreography_frame_digest(
    const ClassicChoreographyFrameOutput& frame) noexcept {
    std::uint64_t h = kFnv1aOffsetBasis;
    fnv1a_byte(h, frame.active ? 1u : 0u);
    fnv1a_byte(h, frame.hitstop_active ? 1u : 0u);
    fnv1a_byte(h, frame.trail_active ? 1u : 0u);
    fnv1a_byte(h, frame.net_ripple_active ? 1u : 0u);
    fnv1a_byte(h, frame.banner_visible ? 1u : 0u);
    fnv1a_byte(h, frame.primary_flip_x ? 1u : 0u);
    fnv1a_byte(h, frame.secondary_flip_x ? 1u : 0u);
    fnv1a_byte(h, frame.rtl_layout ? 1u : 0u);
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.beat_kind));
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.sub_phase));
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.camera_mode));
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.banner_kind));
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.primary_clip));
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.secondary_clip));
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.primary_expr));
    fnv1a_byte(h, static_cast<std::uint8_t>(frame.secondary_expr));
    fnv1a_byte(h, frame.primary_actor_id);
    fnv1a_byte(h, frame.secondary_actor_id);
    fnv1a_byte(h, frame.flash_alpha);
    fnv1a_byte(h, frame.progress_pct);
    fnv1a_byte(h, frame.stride_phase);
    fnv1a_byte(h, frame.net_ripple_phase);
    fnv1a_byte(h, frame.streak_phase);
    fnv1a_byte(h, frame.banner_slide_pct);
    fnv1a_i16(h, frame.shake_offset_x);
    fnv1a_i16(h, frame.shake_offset_y);
    fnv1a_i16(h, frame.primary_offset_x);
    fnv1a_i16(h, frame.primary_offset_y);
    fnv1a_i16(h, frame.secondary_offset_x);
    fnv1a_i16(h, frame.secondary_offset_y);
    fnv1a_u16(h, frame.elapsed_frames);
    fnv1a_u16(h, frame.total_frames);
    fnv1a_f32(h, frame.camera_x_px);
    fnv1a_f32(h, frame.camera_y_px);
    fnv1a_f32(h, frame.camera_zoom);
    fnv1a_f32(h, frame.ball_x_px);
    fnv1a_f32(h, frame.ball_y_px);
    fnv1a_f32(h, frame.net_ripple_amplitude);
    return h;
}

// ---------------------------------------------------------------------------
// Wave 2: Signature Special-Shot & Keeper-Reaction Choreography Director
// ---------------------------------------------------------------------------

namespace {

constexpr ClassicChoreoShotArchetypeSpec make_shot_spec(
    ClassicChoreoShotArchetype archetype,
    ClassicChoreoSpriteClip windup_clip,
    ClassicChoreoSpriteClip launch_clip,
    ClassicChoreoPortraitExpression windup_expr,
    ClassicChoreoPortraitExpression launch_expr,
    std::uint8_t hitstop_ticks,
    std::uint8_t shake_impulse_px,
    std::uint8_t flash_peak_alpha,
    std::uint16_t windup_frames,
    std::uint16_t launch_frames,
    std::uint16_t flight_frames,
    std::uint8_t trail_density,
    std::uint8_t flags,
    float parallax_scroll_speed,
    float camera_zoom,
    float intensity_scale) noexcept {
    ClassicChoreoShotArchetypeSpec s{};
    s.archetype = archetype;
    s.windup_clip = windup_clip;
    s.launch_clip = launch_clip;
    s.windup_expr = windup_expr;
    s.launch_expr = launch_expr;
    s.hitstop_ticks = hitstop_ticks;
    s.shake_impulse_px = shake_impulse_px;
    s.flash_peak_alpha = flash_peak_alpha;
    s.windup_frames = windup_frames;
    s.launch_frames = launch_frames;
    s.flight_frames = flight_frames;
    s.trail_density = trail_density;
    s.flags = flags;
    s.parallax_scroll_speed = parallax_scroll_speed;
    s.camera_zoom = camera_zoom;
    s.intensity_scale = intensity_scale;
    return s;
}

constexpr std::array<ClassicChoreoShotArchetypeSpec, kClassicChoreoShotArchetypeCount>
    kShotArchetypeSpecs = {{
        make_shot_spec(
            ClassicChoreoShotArchetype::ordinary,
            ClassicChoreoSpriteClip::run,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::determined,
            ClassicChoreoPortraitExpression::determined,
            3u, 2u, 110u, 14u, 12u, 22u, 1u, 0u, 1.25f, 1.35f, 0.90f),
        make_shot_spec(
            ClassicChoreoShotArchetype::drive,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::determined,
            ClassicChoreoPortraitExpression::shouting,
            5u, 4u, 190u, 32u, 16u, 30u, 4u,
            kClassicChoreoShotFlagDipCurve,
            2.40f, 1.75f, 1.35f),
        make_shot_spec(
            ClassicChoreoShotArchetype::tiger,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::shouting,
            ClassicChoreoPortraitExpression::shouting,
            7u, 7u, 240u, 36u, 20u, 24u, 6u,
            kClassicChoreoShotFlagFlameTrail,
            3.20f, 1.95f, 1.75f),
        make_shot_spec(
            ClassicChoreoShotArchetype::falcon,
            ClassicChoreoSpriteClip::run,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::determined,
            ClassicChoreoPortraitExpression::shouting,
            4u, 4u, 180u, 20u, 14u, 18u, 5u,
            0u,
            3.80f, 1.65f, 1.30f),
        make_shot_spec(
            ClassicChoreoShotArchetype::fire,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::shouting,
            ClassicChoreoPortraitExpression::shouting,
            8u, 7u, 255u, 38u, 20u, 26u, 8u,
            kClassicChoreoShotFlagFlameTrail,
            3.50f, 2.00f, 1.85f),
        make_shot_spec(
            ClassicChoreoShotArchetype::twin,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::determined,
            ClassicChoreoPortraitExpression::smiling,
            6u, 5u, 210u, 30u, 18u, 28u, 5u,
            kClassicChoreoShotFlagTwinActor | kClassicChoreoShotFlagDipCurve,
            2.60f, 1.80f, 1.50f),
        make_shot_spec(
            ClassicChoreoShotArchetype::skylab,
            ClassicChoreoSpriteClip::run,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::shouting,
            ClassicChoreoPortraitExpression::shouting,
            6u, 6u, 220u, 34u, 18u, 30u, 6u,
            kClassicChoreoShotFlagAerial | kClassicChoreoShotFlagTwinActor,
            3.00f, 1.90f, 1.60f),
        make_shot_spec(
            ClassicChoreoShotArchetype::cyclone,
            ClassicChoreoSpriteClip::dribble,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::determined,
            ClassicChoreoPortraitExpression::shouting,
            7u, 6u, 235u, 36u, 18u, 26u, 7u,
            kClassicChoreoShotFlagFlameTrail | kClassicChoreoShotFlagDipCurve,
            3.60f, 1.95f, 1.70f),
        make_shot_spec(
            ClassicChoreoShotArchetype::overhead,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::determined,
            ClassicChoreoPortraitExpression::shouting,
            5u, 5u, 200u, 26u, 16u, 24u, 4u,
            kClassicChoreoShotFlagAerial,
            2.20f, 1.85f, 1.45f),
        make_shot_spec(
            ClassicChoreoShotArchetype::volley,
            ClassicChoreoSpriteClip::run,
            ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::determined,
            ClassicChoreoPortraitExpression::shouting,
            4u, 3u, 175u, 16u, 14u, 22u, 3u,
            kClassicChoreoShotFlagAerial,
            2.50f, 1.70f, 1.25f)
    }};

struct JsonBufWriter {
    char* buf = nullptr;
    std::size_t cap = 0u;
    std::size_t len = 0u;
    bool overflow = false;

    void put_char(char c) noexcept {
        if (len < cap && buf != nullptr) {
            buf[len] = c;
        } else {
            overflow = true;
        }
        ++len;
    }

    void put_str(const char* s) noexcept {
        if (s == nullptr) {
            return;
        }
        while (*s != '\0') {
            put_char(*s++);
        }
    }

    void put_sv(std::string_view sv) noexcept {
        for (const char c : sv) {
            put_char(c);
        }
    }

    void put_u32(std::uint32_t v) noexcept {
        std::array<char, 12> digits{};
        std::size_t count = 0u;
        do {
            digits[count] = static_cast<char>('0' + (v % 10u));
            ++count;
            v /= 10u;
        } while (v > 0u && count < digits.size());
        for (std::size_t i = count; i > 0u; --i) {
            put_char(digits[i - 1u]);
        }
    }

    void put_bool(bool b) noexcept {
        put_str(b ? "true" : "false");
    }

    void put_f32_fixed3(float v) noexcept {
        if (!std::isfinite(v)) {
            put_str("0.000");
            return;
        }
        const float clean = (v == 0.0f) ? 0.0f : v;
        if (clean < 0.0f) {
            put_char('-');
        }
        const float abs_v = clean < 0.0f ? -clean : clean;
        const double scaled_d = static_cast<double>(abs_v) * 1000.0 + 0.5;
        const std::uint32_t scaled = static_cast<std::uint32_t>(
            scaled_d > 4294967000.0 ? 4294967000.0 : scaled_d);
        const std::uint32_t whole = scaled / 1000u;
        const std::uint32_t frac = scaled % 1000u;
        put_u32(whole);
        put_char('.');
        put_char(static_cast<char>('0' + ((frac / 100u) % 10u)));
        put_char(static_cast<char>('0' + ((frac / 10u) % 10u)));
        put_char(static_cast<char>('0' + (frac % 10u)));
    }
};

ClassicChoreoCommand make_director_beat_cmd(
    const ClassicChoreoDirectorInput& input,
    const ClassicChoreoShotArchetypeSpec& shot_spec,
    ClassicChoreoBeatKind beat_kind,
    ClassicChoreoMatchPhaseCategory phase_cat,
    std::uint16_t duration_override,
    float pos_x,
    float pos_y,
    float vel_x,
    float vel_y,
    float intensity,
    bool use_overrides,
    ClassicChoreoSpriteClip primary_clip,
    ClassicChoreoSpriteClip secondary_clip,
    ClassicChoreoPortraitExpression primary_expr,
    ClassicChoreoPortraitExpression secondary_expr) noexcept {
    ClassicChoreoCommand cmd{};
    cmd.beat_kind = beat_kind;
    cmd.phase_category = phase_cat;
    cmd.override_primary_clip = primary_clip;
    cmd.override_secondary_clip = secondary_clip;
    cmd.override_primary_expr = primary_expr;
    cmd.override_secondary_expr = secondary_expr;
    cmd.primary_actor_id = input.attacker_actor_id;
    cmd.secondary_actor_id = input.defender_actor_id;
    cmd.primary_team_id = input.attacker_team_id;
    cmd.secondary_team_id = input.defender_team_id;
    cmd.primary_stamina_pct = input.attacker_stamina_pct;
    cmd.secondary_stamina_pct = input.defender_stamina_pct;
    cmd.special_move_id = static_cast<std::uint8_t>(shot_spec.archetype);
    std::uint8_t cmd_flags = static_cast<std::uint8_t>(
        (input.flags & (kClassicChoreoCmdFlagPrimaryHome |
                        kClassicChoreoCmdFlagPrimaryFacingLeft |
                        kClassicChoreoCmdFlagRtlLayout)) |
        kClassicChoreoCmdFlagValidatePhaseMatch);
    if (use_overrides) {
        cmd_flags |= kClassicChoreoCmdFlagUseOverrides;
    }
    cmd.flags = cmd_flags;
    cmd.duration_override_frames = duration_override;
    cmd.target_x_px = clamp_f(pos_x, 0.0f, kClassicChoreoPitchWidthPx);
    cmd.target_y_px = clamp_f(pos_y, 0.0f, kClassicChoreoPitchHeightPx);
    cmd.velocity_x = clamp_f(vel_x, -kClassicChoreoMaxVelocityPxPerFrame, kClassicChoreoMaxVelocityPxPerFrame);
    cmd.velocity_y = clamp_f(vel_y, -kClassicChoreoMaxVelocityPxPerFrame, kClassicChoreoMaxVelocityPxPerFrame);
    cmd.intensity = clamp_f(intensity, 0.0f, kClassicChoreoMaxIntensity);
    return cmd;
}

ClassicChoreoCutInFraming build_framing_for_input(
    const ClassicChoreoDirectorInput& input,
    const ClassicChoreoShotArchetypeSpec& shot_spec) noexcept {
    ClassicChoreoCutInFraming f{};
    f.active = true;
    f.rtl_mirrored = (input.flags & kClassicChoreoCmdFlagRtlLayout) != 0u;
    f.attacker_clip = shot_spec.windup_clip;
    f.defender_clip = (input.keeper_reaction == ClassicChoreoKeeperReaction::catch_clean)
        ? ClassicChoreoSpriteClip::intercept
        : ClassicChoreoSpriteClip::block;
    f.attacker_expr = shot_spec.windup_expr;
    f.defender_expr = (input.keeper_reaction == ClassicChoreoKeeperReaction::blow_away_net)
        ? ClassicChoreoPortraitExpression::shocked
        : ClassicChoreoPortraitExpression::determined;
    f.attacker_actor_id = input.attacker_actor_id;
    f.defender_actor_id = input.defender_actor_id;
    f.hitstop_ticks = shot_spec.hitstop_ticks;
    f.shake_impulse_px = shot_spec.shake_impulse_px;
    f.flash_alpha = shot_spec.flash_peak_alpha;
    f.split_ratio_pct = ((shot_spec.flags & kClassicChoreoShotFlagTwinActor) != 0u) ? 50u : 55u;

    float att_x = 0.24f;
    float att_y = ((shot_spec.flags & kClassicChoreoShotFlagAerial) != 0u) ? 0.36f : 0.56f;
    float def_x = 0.76f;
    float def_y = 0.46f;
    if (f.rtl_mirrored) {
        att_x = 1.0f - att_x;
        def_x = 1.0f - def_x;
    }
    f.attacker_anchor_x = att_x;
    f.attacker_anchor_y = att_y;
    f.defender_anchor_x = def_x;
    f.defender_anchor_y = def_y;
    const float dir_sign = ((input.flags & kClassicChoreoCmdFlagPrimaryFacingLeft) != 0u) ? -1.0f : 1.0f;
    f.parallax_scroll_speed = clamp_f(
        shot_spec.parallax_scroll_speed * dir_sign,
        -kClassicChoreoMaxParallaxSpeed,
        kClassicChoreoMaxParallaxSpeed);
    f.camera_zoom = clamp_f(shot_spec.camera_zoom, kClassicChoreoMinZoom, kClassicChoreoMaxZoom);
    return f;
}

} // namespace

const std::array<ClassicChoreoShotArchetypeSpec, kClassicChoreoShotArchetypeCount>&
classic_choreo_shot_archetype_table() noexcept {
    return kShotArchetypeSpecs;
}

const ClassicChoreoShotArchetypeSpec& classic_choreo_shot_archetype_spec(
    ClassicChoreoShotArchetype archetype) noexcept {
    const auto idx = static_cast<std::size_t>(archetype);
    if (idx < kShotArchetypeSpecs.size()) {
        return kShotArchetypeSpecs[idx];
    }
    return kShotArchetypeSpecs[0u];
}

const char* classic_choreo_shot_archetype_name(ClassicChoreoShotArchetype archetype) noexcept {
    switch (archetype) {
    case ClassicChoreoShotArchetype::ordinary: return "ordinary";
    case ClassicChoreoShotArchetype::drive: return "drive";
    case ClassicChoreoShotArchetype::tiger: return "tiger";
    case ClassicChoreoShotArchetype::falcon: return "falcon";
    case ClassicChoreoShotArchetype::fire: return "fire";
    case ClassicChoreoShotArchetype::twin: return "twin";
    case ClassicChoreoShotArchetype::skylab: return "skylab";
    case ClassicChoreoShotArchetype::cyclone: return "cyclone";
    case ClassicChoreoShotArchetype::overhead: return "overhead";
    case ClassicChoreoShotArchetype::volley: return "volley";
    }
    return "unknown";
}

const char* classic_choreo_keeper_reaction_name(ClassicChoreoKeeperReaction reaction) noexcept {
    switch (reaction) {
    case ClassicChoreoKeeperReaction::catch_clean: return "catch";
    case ClassicChoreoKeeperReaction::punch_rebound: return "punch_rebound";
    case ClassicChoreoKeeperReaction::blow_away_net: return "blow_away_net";
    case ClassicChoreoKeeperReaction::post_ricochet: return "post_ricochet";
    case ClassicChoreoKeeperReaction::stunned_recovery: return "stunned_recovery";
    }
    return "unknown";
}

bool parse_classic_choreo_shot_archetype(
    std::string_view name,
    ClassicChoreoShotArchetype& out_archetype) noexcept {
    for (std::size_t i = 0u; i < kClassicChoreoShotArchetypeCount; ++i) {
        const auto candidate = static_cast<ClassicChoreoShotArchetype>(i);
        if (name == classic_choreo_shot_archetype_name(candidate)) {
            out_archetype = candidate;
            return true;
        }
    }
    return false;
}

bool parse_classic_choreo_keeper_reaction(
    std::string_view name,
    ClassicChoreoKeeperReaction& out_reaction) noexcept {
    if (name == "catch_clean") {
        out_reaction = ClassicChoreoKeeperReaction::catch_clean;
        return true;
    }
    for (std::size_t i = 0u; i < kClassicChoreoKeeperReactionCount; ++i) {
        const auto candidate = static_cast<ClassicChoreoKeeperReaction>(i);
        if (name == classic_choreo_keeper_reaction_name(candidate)) {
            out_reaction = candidate;
            return true;
        }
    }
    return false;
}

ClassicChoreoStatus validate_classic_choreo_director_input(
    const ClassicChoreoDirectorInput& input) noexcept {
    if (static_cast<std::size_t>(input.shot_archetype) >= kClassicChoreoShotArchetypeCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (static_cast<std::size_t>(input.keeper_reaction) >= kClassicChoreoKeeperReactionCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (static_cast<std::size_t>(input.phase_category) >= kClassicChoreoMatchPhaseCategoryCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (input.attacker_team_id >= kClassicChoreoMaxTeamCount ||
        input.defender_team_id >= kClassicChoreoMaxTeamCount) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (input.attacker_stamina_pct > kClassicChoreoMaxStaminaPct ||
        input.defender_stamina_pct > kClassicChoreoMaxStaminaPct) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (!std::isfinite(input.origin_x_px) || !std::isfinite(input.origin_y_px) ||
        !std::isfinite(input.velocity_x) || !std::isfinite(input.velocity_y) ||
        !std::isfinite(input.intensity)) {
        return ClassicChoreoStatus::non_finite_value;
    }
    if (input.origin_x_px < 0.0f || input.origin_x_px > kClassicChoreoPitchWidthPx ||
        input.origin_y_px < 0.0f || input.origin_y_px > kClassicChoreoPitchHeightPx) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (input.velocity_x < -kClassicChoreoMaxVelocityPxPerFrame ||
        input.velocity_x > kClassicChoreoMaxVelocityPxPerFrame ||
        input.velocity_y < -kClassicChoreoMaxVelocityPxPerFrame ||
        input.velocity_y > kClassicChoreoMaxVelocityPxPerFrame) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (input.intensity < 0.0f || input.intensity > kClassicChoreoMaxIntensity) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_build_director_plan(
    const ClassicChoreoDirectorInput& input,
    ClassicChoreoDirectorPlan& out_plan) noexcept {
    const ClassicChoreoStatus st = validate_classic_choreo_director_input(input);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }

    const ClassicChoreoShotArchetypeSpec& spec =
        classic_choreo_shot_archetype_spec(input.shot_archetype);
    const float effective_intensity = clamp_f(
        input.intensity * spec.intensity_scale,
        0.0f,
        kClassicChoreoMaxIntensity);

    ClassicChoreoDirectorPlan built{};
    built.shot_archetype = input.shot_archetype;
    built.keeper_reaction = input.keeper_reaction;
    built.initial_framing = build_framing_for_input(input, spec);

    std::size_t idx = 0u;
    auto push_cmd = [&](const ClassicChoreoCommand& cmd) noexcept {
        if (idx < built.commands.size()) {
            built.commands[idx++] = cmd;
        }
    };
    const bool skip_windup = (input.flags & kClassicChoreoDirectorFlagSkipWindup) != 0u;
    if (!skip_windup) {
        push_cmd(make_director_beat_cmd(
            input,
            spec,
            ClassicChoreoBeatKind::special_shot_windup,
            ClassicChoreoMatchPhaseCategory::shot_windup,
            spec.windup_frames,
            input.origin_x_px,
            input.origin_y_px,
            0.0f,
            0.0f,
            effective_intensity,
            true,
            spec.windup_clip,
            ClassicChoreoSpriteClip::block,
            spec.windup_expr,
            ClassicChoreoPortraitExpression::determined));
    }

    push_cmd(make_director_beat_cmd(
        input,
        spec,
        ClassicChoreoBeatKind::special_shot_launch,
        ClassicChoreoMatchPhaseCategory::shot_windup,
        spec.launch_frames,
        input.origin_x_px,
        input.origin_y_px,
        input.velocity_x * 0.5f,
        input.velocity_y * 0.5f,
        effective_intensity,
        true,
        spec.launch_clip,
        ClassicChoreoSpriteClip::block,
        spec.launch_expr,
        ClassicChoreoPortraitExpression::shocked));

    const float flight_x = clamp_f(
        input.origin_x_px + input.velocity_x * static_cast<float>(spec.launch_frames) * 0.5f,
        0.0f,
        kClassicChoreoPitchWidthPx);
    const float flight_y = clamp_f(
        input.origin_y_px + input.velocity_y * static_cast<float>(spec.launch_frames) * 0.5f,
        0.0f,
        kClassicChoreoPitchHeightPx);

    push_cmd(make_director_beat_cmd(
        input,
        spec,
        ClassicChoreoBeatKind::special_shot_flight,
        ClassicChoreoMatchPhaseCategory::shot_flight,
        spec.flight_frames,
        flight_x,
        flight_y,
        input.velocity_x,
        input.velocity_y,
        effective_intensity,
        false,
        spec.launch_clip,
        ClassicChoreoSpriteClip::intercept,
        spec.launch_expr,
        ClassicChoreoPortraitExpression::shocked));

    const float impact_x = clamp_f(
        flight_x + input.velocity_x * static_cast<float>(spec.flight_frames),
        0.0f,
        kClassicChoreoPitchWidthPx);
    const float impact_y = clamp_f(
        flight_y + input.velocity_y * static_cast<float>(spec.flight_frames),
        0.0f,
        kClassicChoreoPitchHeightPx);

    const bool include_keeper =
        (input.flags & kClassicChoreoDirectorFlagIncludeKeeperChain) != 0u;
    if (!include_keeper) {
        push_cmd(make_director_beat_cmd(
            input,
            spec,
            ClassicChoreoBeatKind::special_shot_impact,
            ClassicChoreoMatchPhaseCategory::shot_impact,
            0u,
            impact_x,
            impact_y,
            0.0f,
            0.0f,
            effective_intensity,
            false,
            spec.launch_clip,
            ClassicChoreoSpriteClip::block,
            spec.launch_expr,
            ClassicChoreoPortraitExpression::shocked));
    } else {
        switch (input.keeper_reaction) {
        case ClassicChoreoKeeperReaction::catch_clean:
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_dive,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, 0.0f, 0.0f, effective_intensity,
                false, ClassicChoreoSpriteClip::block, spec.launch_clip,
                ClassicChoreoPortraitExpression::shouting, spec.launch_expr));
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_catch,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, 0.0f, 0.0f, effective_intensity,
                false, ClassicChoreoSpriteClip::intercept, ClassicChoreoSpriteClip::idle,
                ClassicChoreoPortraitExpression::smiling, ClassicChoreoPortraitExpression::shocked));
            break;
        case ClassicChoreoKeeperReaction::punch_rebound:
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_dive,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, 0.0f, 0.0f, effective_intensity,
                false, ClassicChoreoSpriteClip::block, spec.launch_clip,
                ClassicChoreoPortraitExpression::shouting, spec.launch_expr));
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_punch,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, -input.velocity_x * 0.6f, -input.velocity_y * 0.6f,
                effective_intensity, false,
                ClassicChoreoSpriteClip::block, ClassicChoreoSpriteClip::run,
                ClassicChoreoPortraitExpression::shouting, ClassicChoreoPortraitExpression::determined));
            break;
        case ClassicChoreoKeeperReaction::blow_away_net:
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_blow_away,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, input.velocity_x * 0.5f, 0.0f, effective_intensity,
                false, ClassicChoreoSpriteClip::stunned, spec.launch_clip,
                ClassicChoreoPortraitExpression::shocked, spec.launch_expr));
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::net_ripple,
                ClassicChoreoMatchPhaseCategory::goal_scored, 0u,
                impact_x, impact_y, 0.0f, 0.0f, effective_intensity,
                false, ClassicChoreoSpriteClip::celebrate, ClassicChoreoSpriteClip::stunned,
                ClassicChoreoPortraitExpression::smiling, ClassicChoreoPortraitExpression::exhausted));
            break;
        case ClassicChoreoKeeperReaction::post_ricochet:
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::special_shot_impact,
                ClassicChoreoMatchPhaseCategory::shot_impact, 0u,
                impact_x, impact_y, -input.velocity_x * 0.4f, input.velocity_y * 0.4f,
                effective_intensity, true,
                spec.launch_clip, ClassicChoreoSpriteClip::block,
                ClassicChoreoPortraitExpression::shocked, ClassicChoreoPortraitExpression::shocked));
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_dive,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, 0.0f, 0.0f, effective_intensity,
                false, ClassicChoreoSpriteClip::block, ClassicChoreoSpriteClip::run,
                ClassicChoreoPortraitExpression::determined, ClassicChoreoPortraitExpression::shocked));
            break;
        case ClassicChoreoKeeperReaction::stunned_recovery:
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_blow_away,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, 0.0f, 0.0f, effective_intensity,
                true, ClassicChoreoSpriteClip::stunned, spec.launch_clip,
                ClassicChoreoPortraitExpression::shocked, spec.launch_expr));
            push_cmd(make_director_beat_cmd(
                input, spec, ClassicChoreoBeatKind::keeper_catch,
                ClassicChoreoMatchPhaseCategory::keeper_save, 0u,
                impact_x, impact_y, 0.0f, 0.0f, effective_intensity,
                true, ClassicChoreoSpriteClip::idle, ClassicChoreoSpriteClip::idle,
                ClassicChoreoPortraitExpression::exhausted, ClassicChoreoPortraitExpression::determined));
            break;
        }
    }

    built.command_count = static_cast<std::uint8_t>(idx);
    out_plan = built;
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_apply_director_plan(
    ClassicChoreographyState& state,
    const ClassicChoreoDirectorPlan& plan) noexcept {
    if (static_cast<std::size_t>(plan.shot_archetype) >= kClassicChoreoShotArchetypeCount ||
        static_cast<std::size_t>(plan.keeper_reaction) >= kClassicChoreoKeeperReactionCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (plan.command_count == 0u) {
        return ClassicChoreoStatus::invalid_sequence;
    }
    if (plan.command_count > kClassicChoreoMaxChainLength) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    return classic_choreo_trigger_sequence(
        state,
        plan.commands.data(),
        static_cast<std::size_t>(plan.command_count));
}

ClassicChoreoStatus classic_choreo_trigger_director(
    ClassicChoreographyState& state,
    const ClassicChoreoDirectorInput& input) noexcept {
    ClassicChoreoDirectorPlan plan{};
    const ClassicChoreoStatus build_st = classic_choreo_build_director_plan(input, plan);
    if (build_st != ClassicChoreoStatus::ok) {
        return build_st;
    }
    return classic_choreo_apply_director_plan(state, plan);
}

ClassicChoreoCutInFraming classic_choreo_resolve_cutin_framing(
    const ClassicChoreographyState& state,
    ClassicChoreoShotArchetype archetype) noexcept {
    const ClassicChoreographyFrameOutput frame = classic_choreo_sample_frame(state);
    const ClassicChoreoShotArchetype resolved_arch =
        (static_cast<std::size_t>(archetype) < kClassicChoreoShotArchetypeCount &&
         archetype != ClassicChoreoShotArchetype::ordinary)
            ? archetype
            : (state.active_cmd.special_move_id < kClassicChoreoShotArchetypeCount
                   ? static_cast<ClassicChoreoShotArchetype>(state.active_cmd.special_move_id)
                   : ClassicChoreoShotArchetype::ordinary);
    const ClassicChoreoShotArchetypeSpec& shot_spec =
        classic_choreo_shot_archetype_spec(resolved_arch);

    ClassicChoreoCutInFraming out{};
    out.active = frame.active;
    out.rtl_mirrored = frame.rtl_layout;
    out.attacker_clip = frame.primary_clip;
    out.defender_clip = frame.secondary_clip;
    out.attacker_expr = frame.primary_expr;
    out.defender_expr = frame.secondary_expr;
    out.attacker_actor_id = frame.primary_actor_id;
    out.defender_actor_id = frame.secondary_actor_id;
    out.hitstop_ticks = frame.hitstop_active ? shot_spec.hitstop_ticks : 0u;
    const int abs_shake = frame.shake_offset_x < 0 ? -frame.shake_offset_x : frame.shake_offset_x;
    out.shake_impulse_px = static_cast<std::uint8_t>(std::min(255, abs_shake));
    out.flash_alpha = frame.flash_alpha;

    float att_x = 0.24f;
    float att_y = ((shot_spec.flags & kClassicChoreoShotFlagAerial) != 0u) ? 0.36f : 0.56f;
    float def_x = 0.76f;
    float def_y = 0.46f;
    if (frame.beat_kind == ClassicChoreoBeatKind::duel_clash) {
        att_x = 0.28f;
        att_y = 0.52f;
        def_x = 0.72f;
        def_y = 0.52f;
        out.split_ratio_pct = 50u;
    } else if (frame.beat_kind == ClassicChoreoBeatKind::keeper_dive ||
               frame.beat_kind == ClassicChoreoBeatKind::keeper_catch ||
               frame.beat_kind == ClassicChoreoBeatKind::keeper_punch ||
               frame.beat_kind == ClassicChoreoBeatKind::keeper_blow_away) {
        att_x = 0.22f;
        att_y = 0.50f;
        def_x = 0.78f;
        def_y = 0.48f;
        out.split_ratio_pct = 45u;
    } else {
        out.split_ratio_pct = ((shot_spec.flags & kClassicChoreoShotFlagTwinActor) != 0u) ? 50u : 55u;
    }
    if (out.rtl_mirrored) {
        att_x = 1.0f - att_x;
        def_x = 1.0f - def_x;
    }
    out.attacker_anchor_x = att_x;
    out.attacker_anchor_y = att_y;
    out.defender_anchor_x = def_x;
    out.defender_anchor_y = def_y;

    const float dir_sign = frame.primary_flip_x ? -1.0f : 1.0f;
    const float base_parallax =
        (frame.beat_kind == ClassicChoreoBeatKind::none) ? 0.0f : shot_spec.parallax_scroll_speed;
    out.parallax_scroll_speed = clamp_f(
        base_parallax * dir_sign,
        -kClassicChoreoMaxParallaxSpeed,
        kClassicChoreoMaxParallaxSpeed);
    out.camera_zoom = clamp_f(frame.camera_zoom, kClassicChoreoMinZoom, kClassicChoreoMaxZoom);
    return out;
}

std::uint64_t classic_choreography_framing_digest(
    const ClassicChoreoCutInFraming& framing) noexcept {
    std::uint64_t h = kFnv1aOffsetBasis;
    fnv1a_byte(h, framing.active ? 1u : 0u);
    fnv1a_byte(h, framing.rtl_mirrored ? 1u : 0u);
    fnv1a_byte(h, static_cast<std::uint8_t>(framing.attacker_clip));
    fnv1a_byte(h, static_cast<std::uint8_t>(framing.defender_clip));
    fnv1a_byte(h, static_cast<std::uint8_t>(framing.attacker_expr));
    fnv1a_byte(h, static_cast<std::uint8_t>(framing.defender_expr));
    fnv1a_byte(h, framing.attacker_actor_id);
    fnv1a_byte(h, framing.defender_actor_id);
    fnv1a_byte(h, framing.hitstop_ticks);
    fnv1a_byte(h, framing.shake_impulse_px);
    fnv1a_byte(h, framing.flash_alpha);
    fnv1a_byte(h, framing.split_ratio_pct);
    fnv1a_f32(h, framing.attacker_anchor_x);
    fnv1a_f32(h, framing.attacker_anchor_y);
    fnv1a_f32(h, framing.defender_anchor_x);
    fnv1a_f32(h, framing.defender_anchor_y);
    fnv1a_f32(h, framing.parallax_scroll_speed);
    fnv1a_f32(h, framing.camera_zoom);
    return h;
}

std::uint64_t classic_choreography_director_plan_digest(
    const ClassicChoreoDirectorPlan& plan) noexcept {
    std::uint64_t h = kFnv1aOffsetBasis;
    fnv1a_byte(h, static_cast<std::uint8_t>(plan.shot_archetype));
    fnv1a_byte(h, static_cast<std::uint8_t>(plan.keeper_reaction));
    fnv1a_byte(h, plan.command_count);
    const std::uint64_t fd = classic_choreography_framing_digest(plan.initial_framing);
    fnv1a_u32(h, static_cast<std::uint32_t>(fd & 0xFFFFFFFFULL));
    fnv1a_u32(h, static_cast<std::uint32_t>((fd >> 32u) & 0xFFFFFFFFULL));
    const std::size_t n = std::min<std::size_t>(plan.command_count, kClassicChoreoMaxChainLength);
    for (std::size_t i = 0u; i < n; ++i) {
        fnv1a_cmd(h, plan.commands[i]);
    }
    return h;
}

bool try_export_choreography_script_json(
    const ClassicChoreoDirectorPlan& plan,
    char* out_buf,
    std::size_t out_capacity,
    std::size_t& out_length) noexcept {
    out_length = 0u;
    if (static_cast<std::size_t>(plan.shot_archetype) >= kClassicChoreoShotArchetypeCount ||
        static_cast<std::size_t>(plan.keeper_reaction) >= kClassicChoreoKeeperReactionCount ||
        plan.command_count > kClassicChoreoMaxChainLength) {
        return false;
    }

    JsonBufWriter w{out_buf, out_capacity, 0u, false};
    w.put_str("{\"schema_version\":1,\"shot_archetype\":\"");
    w.put_str(classic_choreo_shot_archetype_name(plan.shot_archetype));
    w.put_str("\",\"keeper_reaction\":\"");
    w.put_str(classic_choreo_keeper_reaction_name(plan.keeper_reaction));
    w.put_str("\",\"framing\":{\"rtl_mirrored\":");
    w.put_bool(plan.initial_framing.rtl_mirrored);
    w.put_str(",\"attacker_actor_id\":");
    w.put_u32(plan.initial_framing.attacker_actor_id);
    w.put_str(",\"defender_actor_id\":");
    w.put_u32(plan.initial_framing.defender_actor_id);
    w.put_str(",\"attacker_clip\":\"");
    w.put_sv(classic_choreo_sprite_clip_key(plan.initial_framing.attacker_clip));
    w.put_str("\",\"defender_clip\":\"");
    w.put_sv(classic_choreo_sprite_clip_key(plan.initial_framing.defender_clip));
    w.put_str("\",\"attacker_expr\":\"");
    w.put_sv(classic_choreo_portrait_expression_key(plan.initial_framing.attacker_expr));
    w.put_str("\",\"defender_expr\":\"");
    w.put_sv(classic_choreo_portrait_expression_key(plan.initial_framing.defender_expr));
    w.put_str("\",\"attacker_anchor\":[");
    w.put_f32_fixed3(plan.initial_framing.attacker_anchor_x);
    w.put_char(',');
    w.put_f32_fixed3(plan.initial_framing.attacker_anchor_y);
    w.put_str("],\"defender_anchor\":[");
    w.put_f32_fixed3(plan.initial_framing.defender_anchor_x);
    w.put_char(',');
    w.put_f32_fixed3(plan.initial_framing.defender_anchor_y);
    w.put_str("],\"parallax_scroll_speed\":");
    w.put_f32_fixed3(plan.initial_framing.parallax_scroll_speed);
    w.put_str(",\"hitstop_ticks\":");
    w.put_u32(plan.initial_framing.hitstop_ticks);
    w.put_str(",\"shake_impulse_px\":");
    w.put_u32(plan.initial_framing.shake_impulse_px);
    w.put_str(",\"camera_zoom\":");
    w.put_f32_fixed3(plan.initial_framing.camera_zoom);
    w.put_str("},\"beats\":[");

    for (std::size_t i = 0u; i < plan.command_count; ++i) {
        const ClassicChoreoCommand& cmd = plan.commands[i];
        const ClassicChoreoBeatSpec& spec = classic_choreo_beat_spec(cmd.beat_kind);
        const bool use_ovr = (cmd.flags & kClassicChoreoCmdFlagUseOverrides) != 0u;
        const auto pclip = use_ovr ? cmd.override_primary_clip : spec.primary_clip;
        const auto sclip = use_ovr ? cmd.override_secondary_clip : spec.secondary_clip;
        const auto pexpr = use_ovr ? cmd.override_primary_expr : spec.primary_expr;
        const auto sexpr = use_ovr ? cmd.override_secondary_expr : spec.secondary_expr;
        const std::uint16_t dur = effective_duration_for(spec, cmd);

        if (i > 0u) {
            w.put_char(',');
        }
        w.put_str("{\"beat\":\"");
        w.put_str(classic_choreo_beat_name(cmd.beat_kind));
        w.put_str("\",\"duration_frames\":");
        w.put_u32(dur);
        w.put_str(",\"primary_clip\":\"");
        w.put_sv(classic_choreo_sprite_clip_key(pclip));
        w.put_str("\",\"secondary_clip\":\"");
        w.put_sv(classic_choreo_sprite_clip_key(sclip));
        w.put_str("\",\"primary_expr\":\"");
        w.put_sv(classic_choreo_portrait_expression_key(pexpr));
        w.put_str("\",\"secondary_expr\":\"");
        w.put_sv(classic_choreo_portrait_expression_key(sexpr));
        w.put_str("\",\"target_x_px\":");
        w.put_f32_fixed3(cmd.target_x_px);
        w.put_str(",\"target_y_px\":");
        w.put_f32_fixed3(cmd.target_y_px);
        w.put_str(",\"intensity\":");
        w.put_f32_fixed3(cmd.intensity);
        w.put_char('}');
    }

    w.put_str("]}");
    out_length = w.len;
    if (w.overflow || out_buf == nullptr || w.len >= out_capacity) {
        if (out_buf != nullptr && out_capacity > 0u) {
            out_buf[out_capacity - 1u] = '\0';
        }
        return false;
    }
    out_buf[w.len] = '\0';
    return true;
}

std::string export_choreography_script_json(const ClassicChoreoDirectorPlan& plan) {
    std::array<char, 4096> stack_buf{};
    std::size_t len = 0u;
    if (try_export_choreography_script_json(plan, stack_buf.data(), stack_buf.size(), len)) {
        return std::string(stack_buf.data(), len);
    }
    if (len > 0u && len < 65536u) {
        std::string out(len + 1u, '\0');
        std::size_t final_len = 0u;
        if (try_export_choreography_script_json(plan, &out[0], out.size(), final_len)) {
            out.resize(final_len);
            return out;
        }
    }
    return {};
}

// ---------------------------------------------------------------------------
// Wave 3: Penalty Shootout, Match Ceremony, Net/Post Curves & Replay Seek Ring
// ---------------------------------------------------------------------------

namespace {

bool validate_history_ring(const ClassicChoreoHistoryRing& ring) noexcept {
    if (!validate_state_integrity(ring.anchor_state)) {
        return false;
    }
    if (ring.head >= kClassicChoreoHistoryCapacity ||
        ring.count > kClassicChoreoHistoryCapacity) {
        return false;
    }
    if (ring.anchor_tick != ring.anchor_state.total_ticks ||
        ring.latest_tick < ring.anchor_tick) {
        return false;
    }
    std::uint32_t prev_tick = ring.anchor_tick;
    for (std::size_t i = 0u; i < ring.count; ++i) {
        const std::size_t idx = (static_cast<std::size_t>(ring.head) + i) % kClassicChoreoHistoryCapacity;
        const ClassicChoreoHistoryEvent& ev = ring.events[idx];
        if (ev.tick < prev_tick || ev.tick > ring.latest_tick) {
            return false;
        }
        if (static_cast<std::size_t>(ev.kind) > static_cast<std::size_t>(ClassicChoreoHistoryEventKind::skip_active)) {
            return false;
        }
        prev_tick = ev.tick;
    }
    return true;
}

ClassicChoreoStatus advance_state_by_u32(
    ClassicChoreographyState& state,
    std::uint32_t delta) noexcept {
    while (delta > 0u) {
        const std::uint16_t chunk = static_cast<std::uint16_t>(
            std::min<std::uint32_t>(delta, kClassicChoreoMaxDurationFrames));
        const ClassicChoreoStatus st = classic_choreo_advance_frame(state, chunk);
        if (st != ClassicChoreoStatus::ok) {
            return st;
        }
        delta -= chunk;
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus apply_history_event(
    ClassicChoreographyState& state,
    const ClassicChoreoHistoryEvent& ev) noexcept {
    switch (ev.kind) {
    case ClassicChoreoHistoryEventKind::trigger:
        return classic_choreo_trigger(state, ev.cmd);
    case ClassicChoreoHistoryEventKind::enqueue:
        return classic_choreo_enqueue(state, ev.cmd);
    case ClassicChoreoHistoryEventKind::speed_mode:
        return classic_choreo_set_speed_mode(state, ev.speed_mode);
    case ClassicChoreoHistoryEventKind::skip_active:
        return classic_choreo_skip_active(state);
    }
    return ClassicChoreoStatus::invalid_enum;
}

void push_history_event_internal(
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreoHistoryEvent& ev) noexcept {
    if (ring.count >= kClassicChoreoHistoryCapacity) {
        const ClassicChoreoHistoryEvent oldest = ring.events[ring.head];
        if (oldest.tick > ring.anchor_tick) {
            (void)advance_state_by_u32(ring.anchor_state, oldest.tick - ring.anchor_tick);
        }
        (void)apply_history_event(ring.anchor_state, oldest);
        ring.anchor_tick = ring.anchor_state.total_ticks;
        ring.head = static_cast<std::uint8_t>((ring.head + 1u) % kClassicChoreoHistoryCapacity);
        ring.count = static_cast<std::uint8_t>(ring.count - 1u);
    }
    const std::size_t tail =
        (static_cast<std::size_t>(ring.head) + ring.count) % kClassicChoreoHistoryCapacity;
    ring.events[tail] = ev;
    ring.count = static_cast<std::uint8_t>(ring.count + 1u);
    if (ev.tick > ring.latest_tick) {
        ring.latest_tick = ev.tick;
    }
}

} // namespace

const char* classic_choreo_pk_step_name(ClassicChoreoPkStep step) noexcept {
    switch (step) {
    case ClassicChoreoPkStep::pk_runup: return "pk_runup";
    case ClassicChoreoPkStep::pk_kick: return "pk_kick";
    case ClassicChoreoPkStep::pk_keeper_dive: return "pk_keeper_dive";
    case ClassicChoreoPkStep::pk_goal_celebration: return "pk_goal_celebration";
    case ClassicChoreoPkStep::pk_save_relief: return "pk_save_relief";
    }
    return "unknown";
}

const char* classic_choreo_pk_outcome_name(ClassicChoreoPkOutcome outcome) noexcept {
    switch (outcome) {
    case ClassicChoreoPkOutcome::goal_scored: return "goal_scored";
    case ClassicChoreoPkOutcome::keeper_save: return "keeper_save";
    case ClassicChoreoPkOutcome::post_miss: return "post_miss";
    }
    return "unknown";
}

const char* classic_choreo_ceremony_kind_name(ClassicChoreoCeremonyKind kind) noexcept {
    switch (kind) {
    case ClassicChoreoCeremonyKind::kickoff_whistle: return "kickoff_whistle";
    case ClassicChoreoCeremonyKind::halftime_whistle: return "halftime_whistle";
    case ClassicChoreoCeremonyKind::extra_time_banner: return "extra_time_banner";
    case ClassicChoreoCeremonyKind::trophy_lift: return "trophy_lift";
    }
    return "unknown";
}

ClassicChoreoStatus validate_classic_choreo_pk_input(
    const ClassicChoreoPkInput& input) noexcept {
    if (static_cast<std::size_t>(input.outcome) >= kClassicChoreoPkOutcomeCount ||
        static_cast<std::size_t>(input.shot_archetype) >= kClassicChoreoShotArchetypeCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (input.kicker_team_id >= kClassicChoreoMaxTeamCount ||
        input.keeper_team_id >= kClassicChoreoMaxTeamCount ||
        input.kicker_stamina_pct > kClassicChoreoMaxStaminaPct ||
        input.keeper_stamina_pct > kClassicChoreoMaxStaminaPct ||
        input.kick_direction > 2u ||
        input.keeper_direction > 2u) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (!std::isfinite(input.intensity)) {
        return ClassicChoreoStatus::non_finite_value;
    }
    if (input.intensity < 0.0f || input.intensity > kClassicChoreoMaxIntensity) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus validate_classic_choreo_ceremony_input(
    const ClassicChoreoCeremonyInput& input) noexcept {
    if (static_cast<std::size_t>(input.ceremony) >= kClassicChoreoCeremonyKindCount) {
        return ClassicChoreoStatus::invalid_enum;
    }
    if (input.home_team_id >= kClassicChoreoMaxTeamCount ||
        input.away_team_id >= kClassicChoreoMaxTeamCount ||
        input.home_stamina_pct > kClassicChoreoMaxStaminaPct ||
        input.away_stamina_pct > kClassicChoreoMaxStaminaPct) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    if (!std::isfinite(input.intensity)) {
        return ClassicChoreoStatus::non_finite_value;
    }
    if (input.intensity < 0.0f || input.intensity > kClassicChoreoMaxIntensity) {
        return ClassicChoreoStatus::out_of_bounds;
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_build_pk_plan(
    const ClassicChoreoPkInput& input,
    ClassicChoreoDirectorPlan& out_plan) noexcept {
    const ClassicChoreoStatus st = validate_classic_choreo_pk_input(input);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }

    const ClassicChoreoShotArchetypeSpec& shot_spec =
        classic_choreo_shot_archetype_spec(input.shot_archetype);
    const float effective_intensity = clamp_f(
        input.intensity * shot_spec.intensity_scale,
        0.0f,
        kClassicChoreoMaxIntensity);

    ClassicChoreoDirectorInput base_in{};
    base_in.shot_archetype = input.shot_archetype;
    base_in.keeper_reaction = (input.outcome == ClassicChoreoPkOutcome::goal_scored)
        ? ClassicChoreoKeeperReaction::blow_away_net
        : (input.outcome == ClassicChoreoPkOutcome::post_miss
               ? ClassicChoreoKeeperReaction::post_ricochet
               : ClassicChoreoKeeperReaction::catch_clean);
    base_in.phase_category = ClassicChoreoMatchPhaseCategory::penalty_kick;
    base_in.attacker_actor_id = input.kicker_actor_id;
    base_in.defender_actor_id = input.keeper_actor_id;
    base_in.attacker_team_id = input.kicker_team_id;
    base_in.defender_team_id = input.keeper_team_id;
    base_in.attacker_stamina_pct = input.kicker_stamina_pct;
    base_in.defender_stamina_pct = input.keeper_stamina_pct;
    base_in.flags = static_cast<std::uint8_t>(
        input.flags & (kClassicChoreoCmdFlagPrimaryHome |
                       kClassicChoreoCmdFlagPrimaryFacingLeft |
                       kClassicChoreoCmdFlagRtlLayout));
    base_in.origin_x_px = 128.0f;
    base_in.origin_y_px = 104.0f;
    const float kick_dx = (input.kick_direction == 0u) ? -1.2f : (input.kick_direction == 2u ? 1.2f : 0.0f);
    base_in.velocity_x = kick_dx;
    base_in.velocity_y = -1.6f;
    base_in.intensity = effective_intensity;

    ClassicChoreoDirectorPlan built{};
    built.shot_archetype = input.shot_archetype;
    built.keeper_reaction = base_in.keeper_reaction;
    built.initial_framing = build_framing_for_input(base_in, shot_spec);

    std::size_t idx = 0u;
    auto push_cmd = [&](const ClassicChoreoCommand& cmd) noexcept {
        if (idx < built.commands.size()) {
            built.commands[idx++] = cmd;
        }
    };

    // 1. pk_runup
    push_cmd(make_director_beat_cmd(
        base_in, shot_spec, ClassicChoreoBeatKind::pk_beat,
        ClassicChoreoMatchPhaseCategory::penalty_kick, 22u,
        128.0f, 108.0f, 0.0f, -0.35f, effective_intensity, true,
        ClassicChoreoSpriteClip::run, ClassicChoreoSpriteClip::idle,
        ClassicChoreoPortraitExpression::determined, ClassicChoreoPortraitExpression::determined));

    // 2. pk_kick
    push_cmd(make_director_beat_cmd(
        base_in, shot_spec, ClassicChoreoBeatKind::special_shot_launch,
        ClassicChoreoMatchPhaseCategory::shot_windup, shot_spec.launch_frames,
        128.0f, 100.0f, kick_dx, -1.6f, effective_intensity, true,
        ClassicChoreoSpriteClip::shoot, ClassicChoreoSpriteClip::block,
        ClassicChoreoPortraitExpression::shouting, ClassicChoreoPortraitExpression::shocked));

    // 3. pk_keeper_dive (or post_clang for post_miss)
    const float goal_x = clamp_f(128.0f + kick_dx * 16.0f, 0.0f, kClassicChoreoPitchWidthPx);
    if (input.outcome == ClassicChoreoPkOutcome::post_miss) {
        push_cmd(make_director_beat_cmd(
            base_in, shot_spec, ClassicChoreoBeatKind::special_shot_impact,
            ClassicChoreoMatchPhaseCategory::shot_impact, 20u,
            goal_x, 82.0f, -kick_dx * 0.5f, 0.6f, effective_intensity, true,
            ClassicChoreoSpriteClip::shoot, ClassicChoreoSpriteClip::block,
            ClassicChoreoPortraitExpression::shocked, ClassicChoreoPortraitExpression::determined));
        // 4. pk_save_relief (keeper relief after post clang)
        push_cmd(make_director_beat_cmd(
            base_in, shot_spec, ClassicChoreoBeatKind::keeper_catch,
            ClassicChoreoMatchPhaseCategory::penalty_kick, 22u,
            goal_x, 82.0f, 0.0f, 0.0f, effective_intensity, true,
            ClassicChoreoSpriteClip::stunned, ClassicChoreoSpriteClip::celebrate,
            ClassicChoreoPortraitExpression::exhausted, ClassicChoreoPortraitExpression::smiling));
    } else if (input.outcome == ClassicChoreoPkOutcome::goal_scored) {
        push_cmd(make_director_beat_cmd(
            base_in, shot_spec, ClassicChoreoBeatKind::keeper_dive,
            ClassicChoreoMatchPhaseCategory::penalty_kick, 20u,
            goal_x, 82.0f, 0.0f, 0.0f, effective_intensity, true,
            ClassicChoreoSpriteClip::block, ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::shocked, ClassicChoreoPortraitExpression::shouting));
        // 4. pk_goal_celebration (net_ripple)
        push_cmd(make_director_beat_cmd(
            base_in, shot_spec, ClassicChoreoBeatKind::net_ripple,
            ClassicChoreoMatchPhaseCategory::penalty_kick, 30u,
            goal_x, 80.0f, 0.0f, 0.0f, effective_intensity, true,
            ClassicChoreoSpriteClip::celebrate, ClassicChoreoSpriteClip::stunned,
            ClassicChoreoPortraitExpression::smiling, ClassicChoreoPortraitExpression::exhausted));
    } else {
        push_cmd(make_director_beat_cmd(
            base_in, shot_spec, ClassicChoreoBeatKind::keeper_dive,
            ClassicChoreoMatchPhaseCategory::penalty_kick, 20u,
            goal_x, 82.0f, 0.0f, 0.0f, effective_intensity, true,
            ClassicChoreoSpriteClip::block, ClassicChoreoSpriteClip::shoot,
            ClassicChoreoPortraitExpression::shouting, ClassicChoreoPortraitExpression::determined));
        // 4. pk_save_relief
        push_cmd(make_director_beat_cmd(
            base_in, shot_spec, ClassicChoreoBeatKind::keeper_catch,
            ClassicChoreoMatchPhaseCategory::penalty_kick, 24u,
            goal_x, 82.0f, 0.0f, 0.0f, effective_intensity, true,
            ClassicChoreoSpriteClip::intercept, ClassicChoreoSpriteClip::stunned,
            ClassicChoreoPortraitExpression::smiling, ClassicChoreoPortraitExpression::exhausted));
    }

    built.command_count = static_cast<std::uint8_t>(idx);
    out_plan = built;
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_build_ceremony_plan(
    const ClassicChoreoCeremonyInput& input,
    ClassicChoreoDirectorPlan& out_plan) noexcept {
    const ClassicChoreoStatus st = validate_classic_choreo_ceremony_input(input);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }

    const ClassicChoreoShotArchetypeSpec& base_spec =
        classic_choreo_shot_archetype_spec(ClassicChoreoShotArchetype::ordinary);

    ClassicChoreoDirectorInput base_in{};
    base_in.shot_archetype = ClassicChoreoShotArchetype::ordinary;
    base_in.keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
    base_in.attacker_actor_id = input.captain_actor_id;
    base_in.defender_actor_id = input.rival_captain_actor_id;
    base_in.attacker_team_id = input.home_team_id;
    base_in.defender_team_id = input.away_team_id;
    base_in.attacker_stamina_pct = input.home_stamina_pct;
    base_in.defender_stamina_pct = input.away_stamina_pct;
    base_in.flags = static_cast<std::uint8_t>(
        input.flags & (kClassicChoreoCmdFlagPrimaryHome |
                       kClassicChoreoCmdFlagPrimaryFacingLeft |
                       kClassicChoreoCmdFlagRtlLayout));
    base_in.origin_x_px = 128.0f;
    base_in.origin_y_px = 120.0f;
    base_in.velocity_x = 0.0f;
    base_in.velocity_y = 0.0f;
    base_in.intensity = input.intensity;

    ClassicChoreoDirectorPlan built{};
    built.shot_archetype = ClassicChoreoShotArchetype::ordinary;
    built.keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
    built.initial_framing = build_framing_for_input(base_in, base_spec);

    std::size_t idx = 0u;
    auto push_cmd = [&](const ClassicChoreoCommand& cmd) noexcept {
        if (idx < built.commands.size()) {
            built.commands[idx++] = cmd;
        }
    };

    switch (input.ceremony) {
    case ClassicChoreoCeremonyKind::kickoff_whistle:
        push_cmd(make_director_beat_cmd(
            base_in, base_spec, ClassicChoreoBeatKind::kickoff_beat,
            ClassicChoreoMatchPhaseCategory::kickoff, 40u,
            128.0f, 120.0f, 0.0f, 0.0f, input.intensity, true,
            ClassicChoreoSpriteClip::idle, ClassicChoreoSpriteClip::idle,
            ClassicChoreoPortraitExpression::determined, ClassicChoreoPortraitExpression::determined));
        push_cmd(make_director_beat_cmd(
            base_in, base_spec, ClassicChoreoBeatKind::dribble_stride,
            ClassicChoreoMatchPhaseCategory::field_dribble, 16u,
            128.0f, 120.0f, 1.0f, 0.0f, input.intensity, true,
            ClassicChoreoSpriteClip::dribble, ClassicChoreoSpriteClip::run,
            ClassicChoreoPortraitExpression::determined, ClassicChoreoPortraitExpression::neutral));
        break;
    case ClassicChoreoCeremonyKind::halftime_whistle:
        push_cmd(make_director_beat_cmd(
            base_in, base_spec, ClassicChoreoBeatKind::halftime_beat,
            ClassicChoreoMatchPhaseCategory::halftime, 48u,
            128.0f, 120.0f, 0.0f, 0.0f, input.intensity, true,
            ClassicChoreoSpriteClip::idle, ClassicChoreoSpriteClip::idle,
            (input.home_stamina_pct < 40u ? ClassicChoreoPortraitExpression::exhausted : ClassicChoreoPortraitExpression::neutral),
            (input.away_stamina_pct < 40u ? ClassicChoreoPortraitExpression::exhausted : ClassicChoreoPortraitExpression::neutral)));
        break;
    case ClassicChoreoCeremonyKind::extra_time_banner:
        push_cmd(make_director_beat_cmd(
            base_in, base_spec, ClassicChoreoBeatKind::halftime_beat,
            ClassicChoreoMatchPhaseCategory::halftime, 30u,
            128.0f, 120.0f, 0.0f, 0.0f, input.intensity, true,
            ClassicChoreoSpriteClip::idle, ClassicChoreoSpriteClip::idle,
            ClassicChoreoPortraitExpression::determined, ClassicChoreoPortraitExpression::determined));
        push_cmd(make_director_beat_cmd(
            base_in, base_spec, ClassicChoreoBeatKind::kickoff_beat,
            ClassicChoreoMatchPhaseCategory::kickoff, 32u,
            128.0f, 120.0f, 0.0f, 0.0f, input.intensity, true,
            ClassicChoreoSpriteClip::run, ClassicChoreoSpriteClip::run,
            ClassicChoreoPortraitExpression::shouting, ClassicChoreoPortraitExpression::shouting));
        break;
    case ClassicChoreoCeremonyKind::trophy_lift:
        push_cmd(make_director_beat_cmd(
            base_in, base_spec, ClassicChoreoBeatKind::fulltime_beat,
            ClassicChoreoMatchPhaseCategory::fulltime, 48u,
            128.0f, 120.0f, 0.0f, 0.0f, input.intensity, true,
            ClassicChoreoSpriteClip::celebrate, ClassicChoreoSpriteClip::stunned,
            ClassicChoreoPortraitExpression::smiling, ClassicChoreoPortraitExpression::exhausted));
        push_cmd(make_director_beat_cmd(
            base_in, base_spec, ClassicChoreoBeatKind::fulltime_beat,
            ClassicChoreoMatchPhaseCategory::fulltime, 54u,
            128.0f, 120.0f, 0.0f, 0.0f, input.intensity, true,
            ClassicChoreoSpriteClip::celebrate, ClassicChoreoSpriteClip::idle,
            ClassicChoreoPortraitExpression::shouting, ClassicChoreoPortraitExpression::neutral));
        break;
    }

    built.command_count = static_cast<std::uint8_t>(idx);
    out_plan = built;
    return ClassicChoreoStatus::ok;
}

ClassicChoreoNetAndPostCurve classic_choreo_evaluate_net_and_post_curve(
    const ClassicChoreographyState& state) noexcept {
    ClassicChoreoNetAndPostCurve out{};
    if (state.active_beat == ClassicChoreoBeatKind::none || state.total_frames == 0u) {
        return out;
    }
    const ClassicChoreoBeatSpec& spec = classic_choreo_beat_spec(state.active_beat);
    const float progress = clamp_f(
        static_cast<float>(state.elapsed_frames) / static_cast<float>(state.total_frames),
        0.0f,
        1.0f);
    const float decay = 1.0f - progress;
    const float intensity = clamp_f(state.active_cmd.intensity, 0.0f, kClassicChoreoMaxIntensity);
    const float env_scale = clamp_f(intensity * 0.5f + 0.5f, 0.0f, 1.0f);

    if (state.active_beat == ClassicChoreoBeatKind::net_ripple) {
        out.net_active = true;
        out.zone_phase = static_cast<std::uint8_t>(state.net_ripple_phase % 8u);
        const float waves = static_cast<float>(std::max<std::uint8_t>(1u, spec.net_ripple_waves));
        const float wave = std::sin(progress * waves * 6.2831853f);
        out.net_wave_signed = clamp_f(wave * decay * env_scale, -1.0f, 1.0f);
        out.net_ripple_norm = clamp_f(std::fabs(out.net_wave_signed), 0.0f, 1.0f);
    } else if (state.active_beat == ClassicChoreoBeatKind::special_shot_impact) {
        out.post_clang_active = true;
        out.vibration_cycle = static_cast<std::uint8_t>(state.elapsed_frames % 8u);
        const float freq = 6.0f * 6.2831853f;
        out.post_clang_disp_x = clamp_f(std::sin(progress * freq) * decay * env_scale, -1.0f, 1.0f);
        out.post_clang_disp_y = clamp_f(std::cos(progress * freq * 1.25f) * decay * 0.6f * env_scale, -1.0f, 1.0f);
    }
    return out;
}

void classic_choreo_history_init(
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreographyState& initial_state) noexcept {
    ring = ClassicChoreoHistoryRing{};
    ring.anchor_state = initial_state;
    ring.anchor_tick = initial_state.total_ticks;
    ring.latest_tick = initial_state.total_ticks;
}

ClassicChoreoStatus classic_choreo_history_trigger(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreoCommand& cmd) noexcept {
    if (!validate_history_ring(ring)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const std::uint32_t tick_before = state.total_ticks;
    if (tick_before < ring.anchor_tick) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus st = classic_choreo_trigger(state, cmd);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }
    ClassicChoreoHistoryEvent ev{};
    ev.tick = tick_before;
    ev.kind = ClassicChoreoHistoryEventKind::trigger;
    ev.cmd = cmd;
    ev.expected_digest = classic_choreography_state_digest(state);
    push_history_event_internal(ring, ev);
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_history_enqueue(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreoCommand& cmd) noexcept {
    if (!validate_history_ring(ring)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const std::uint32_t tick_before = state.total_ticks;
    if (tick_before < ring.anchor_tick) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus st = classic_choreo_enqueue(state, cmd);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }
    ClassicChoreoHistoryEvent ev{};
    ev.tick = tick_before;
    ev.kind = ClassicChoreoHistoryEventKind::enqueue;
    ev.cmd = cmd;
    ev.expected_digest = classic_choreography_state_digest(state);
    push_history_event_internal(ring, ev);
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_history_trigger_plan(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreoDirectorPlan& plan) noexcept {
    if (!validate_history_ring(ring)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (state.total_ticks < ring.anchor_tick) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus st = classic_choreo_apply_director_plan(state, plan);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }
    const std::uint32_t tick_now = state.total_ticks;
    for (std::size_t i = 0u; i < plan.command_count; ++i) {
        ClassicChoreoHistoryEvent ev{};
        ev.tick = tick_now;
        ev.kind = (i == 0u) ? ClassicChoreoHistoryEventKind::trigger : ClassicChoreoHistoryEventKind::enqueue;
        ev.cmd = plan.commands[i];
        ev.expected_digest = (i + 1u == plan.command_count) ? classic_choreography_state_digest(state) : 0ULL;
        push_history_event_internal(ring, ev);
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_history_set_speed_mode(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    ClassicChoreoSpeedMode mode) noexcept {
    if (!validate_history_ring(ring)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (state.total_ticks < ring.anchor_tick) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus st = classic_choreo_set_speed_mode(state, mode);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }
    ClassicChoreoHistoryEvent ev{};
    ev.tick = state.total_ticks;
    ev.kind = ClassicChoreoHistoryEventKind::speed_mode;
    ev.speed_mode = mode;
    ev.expected_digest = classic_choreography_state_digest(state);
    push_history_event_internal(ring, ev);
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_history_skip_active(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring) noexcept {
    if (!validate_history_ring(ring)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (state.total_ticks < ring.anchor_tick) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus st = classic_choreo_skip_active(state);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }
    ClassicChoreoHistoryEvent ev{};
    ev.tick = state.total_ticks;
    ev.kind = ClassicChoreoHistoryEventKind::skip_active;
    ev.expected_digest = classic_choreography_state_digest(state);
    push_history_event_internal(ring, ev);
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_history_advance(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    std::uint16_t frames) noexcept {
    if (!validate_history_ring(ring)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (state.total_ticks < ring.anchor_tick) {
        return ClassicChoreoStatus::invalid_phase;
    }
    const ClassicChoreoStatus st = classic_choreo_advance_frame(state, frames);
    if (st != ClassicChoreoStatus::ok) {
        return st;
    }
    if (state.total_ticks > ring.latest_tick) {
        ring.latest_tick = state.total_ticks;
    }
    return ClassicChoreoStatus::ok;
}

ClassicChoreoStatus classic_choreo_seek_frame(
    ClassicChoreographyState& state,
    const ClassicChoreoHistoryRing& ring,
    std::uint32_t target_tick) noexcept {
    if (!validate_history_ring(ring)) {
        return ClassicChoreoStatus::invalid_phase;
    }
    if (target_tick < ring.anchor_tick || target_tick > ring.latest_tick) {
        return ClassicChoreoStatus::out_of_bounds;
    }

    ClassicChoreographyState replay = ring.anchor_state;
    for (std::size_t i = 0u; i < ring.count; ++i) {
        const std::size_t idx = (static_cast<std::size_t>(ring.head) + i) % kClassicChoreoHistoryCapacity;
        const ClassicChoreoHistoryEvent& ev = ring.events[idx];
        if (ev.tick > target_tick) {
            break;
        }
        if (ev.tick > replay.total_ticks) {
            const ClassicChoreoStatus adv_st =
                advance_state_by_u32(replay, ev.tick - replay.total_ticks);
            if (adv_st != ClassicChoreoStatus::ok) {
                return adv_st;
            }
        }
        const ClassicChoreoStatus ev_st = apply_history_event(replay, ev);
        if (ev_st != ClassicChoreoStatus::ok) {
            return ev_st;
        }
    }

    if (target_tick > replay.total_ticks) {
        const ClassicChoreoStatus tail_st =
            advance_state_by_u32(replay, target_tick - replay.total_ticks);
        if (tail_st != ClassicChoreoStatus::ok) {
            return tail_st;
        }
    }

    state = replay;
    return ClassicChoreoStatus::ok;
}

} // namespace captain
