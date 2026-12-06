#pragma once

#include "captain/classic_cinematic_choreography.hpp"
#include "captain/phase_session.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace captain {

inline constexpr std::uint16_t kClassicChoreoMaxKnownFieldPhase =
    static_cast<std::uint16_t>(FieldSessionPhase::direct_keeper_foul_pending);

struct ClassicChoreoHostSnapshot {
    FieldSessionPhase phase = FieldSessionPhase::field;
    std::uint16_t reserved0 = 0u;
    ClassicChoreoShotArchetype shot_archetype = ClassicChoreoShotArchetype::ordinary;
    ClassicChoreoKeeperReaction keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
    ClassicChoreoPkOutcome pk_outcome = ClassicChoreoPkOutcome::goal_scored;
    ClassicChoreoCeremonyKind ceremony = ClassicChoreoCeremonyKind::kickoff_whistle;
    bool has_special_move = false;
    bool is_keeper_interaction = false;
    bool is_goal_scored = false;
    bool is_pk_active = false;
    bool is_ceremony_active = false;
    bool primary_is_home = true;
    bool primary_facing_left = false;
    bool rtl_layout = false;
    std::uint8_t primary_actor_id = 10u;
    std::uint8_t secondary_actor_id = 1u;
    std::uint8_t primary_team_id = 0u;
    std::uint8_t secondary_team_id = 1u;
    std::uint8_t primary_stamina_pct = 100u;
    std::uint8_t secondary_stamina_pct = 100u;
    std::uint8_t kick_direction = 1u;
    std::uint8_t keeper_direction = 1u;
    float ball_x_px = 128.0f;
    float ball_y_px = 120.0f;
    float ball_vx = 0.0f;
    float ball_vy = 0.0f;
    float intensity = 1.0f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoHostSnapshot>,
              "ClassicChoreoHostSnapshot must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoHostSnapshot) <= 64u,
              "ClassicChoreoHostSnapshot must remain compact <= 64 bytes");

struct ClassicChoreoHostResolvedClips {
    bool active = false;
    bool hitstop_active = false;
    bool banner_visible = false;
    bool net_active = false;
    bool post_clang_active = false;
    bool primary_flip_x = false;
    bool secondary_flip_x = false;
    bool rtl_mirrored = false;
    ClassicChoreoBeatKind beat_kind = ClassicChoreoBeatKind::none;
    ClassicChoreoSubPhase sub_phase = ClassicChoreoSubPhase::inactive;
    ClassicChoreoBannerKind banner_kind = ClassicChoreoBannerKind::none;
    ClassicChoreoCameraMode camera_mode = ClassicChoreoCameraMode::fit_pitch;
    ClassicChoreoSpriteClip primary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoSpriteClip secondary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoPortraitExpression primary_expr = ClassicChoreoPortraitExpression::neutral;
    ClassicChoreoPortraitExpression secondary_expr = ClassicChoreoPortraitExpression::neutral;
    std::uint8_t primary_actor_id = 0u;
    std::uint8_t secondary_actor_id = 0u;
    std::uint8_t flash_alpha = 0u;
    std::uint8_t progress_pct = 0u;
    std::uint8_t hitstop_ticks = 0u;
    std::uint8_t shake_impulse_px = 0u;
    std::uint8_t zone_phase = 0u;
    std::uint8_t vibration_cycle = 0u;
    float camera_x_px = 128.0f;
    float camera_y_px = 120.0f;
    float camera_zoom = 1.0f;
    float net_ripple_norm = 0.0f;
    float post_clang_disp_x = 0.0f;
    float post_clang_disp_y = 0.0f;

    std::string_view primary_clip_key() const noexcept {
        return classic_choreo_sprite_clip_key(primary_clip);
    }
    std::string_view secondary_clip_key() const noexcept {
        return classic_choreo_sprite_clip_key(secondary_clip);
    }
    std::string_view primary_expr_key() const noexcept {
        return classic_choreo_portrait_expression_key(primary_expr);
    }
    std::string_view secondary_expr_key() const noexcept {
        return classic_choreo_portrait_expression_key(secondary_expr);
    }
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoHostResolvedClips>,
              "ClassicChoreoHostResolvedClips must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoHostResolvedClips) <= 64u,
              "ClassicChoreoHostResolvedClips must remain compact <= 64 bytes");

ClassicChoreoStatus validate_classic_choreo_host_snapshot(
    const ClassicChoreoHostSnapshot& snapshot) noexcept;

ClassicChoreoMatchPhaseCategory classic_choreo_classify_field_session_phase(
    FieldSessionPhase phase) noexcept;

class ClassicChoreoHostBridge {
public:
    ClassicChoreoHostBridge() noexcept { reset(); }

    void reset() noexcept;

    ClassicChoreoStatus sync_snapshot(const ClassicChoreoHostSnapshot& snapshot) noexcept;
    ClassicChoreoStatus step_frame(std::uint16_t frames = 1u) noexcept;
    ClassicChoreoStatus set_speed_mode(ClassicChoreoSpeedMode mode) noexcept;
    ClassicChoreoStatus seek_replay_frame(std::uint32_t target_tick) noexcept;

    ClassicChoreoHostResolvedClips resolve_presentation() const noexcept;
    ClassicChoreoCutInFraming resolve_cutin_framing() const noexcept;
    std::uint64_t state_digest() const noexcept;

    const ClassicChoreographyState& choreo_state() const noexcept { return choreo_state_; }
    const ClassicChoreoHistoryRing& history_ring() const noexcept { return history_; }
    std::uint32_t current_tick() const noexcept { return choreo_state_.total_ticks; }
    std::uint32_t anchor_tick() const noexcept { return history_.anchor_tick; }
    std::uint32_t latest_tick() const noexcept { return history_.latest_tick; }

private:
    ClassicChoreographyState choreo_state_{};
    ClassicChoreoHistoryRing history_{};
    ClassicChoreoHostSnapshot last_snapshot_{};
    ClassicChoreoMatchPhaseCategory last_category_ = ClassicChoreoMatchPhaseCategory::field_dribble;
    ClassicChoreoShotArchetype active_archetype_ = ClassicChoreoShotArchetype::ordinary;
    bool has_last_snapshot_ = false;
    std::uint8_t reserved0_ = 0u;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoHostBridge>,
              "ClassicChoreoHostBridge must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoHostBridge) <= 2048u,
              "ClassicChoreoHostBridge must remain compact <= 2048 bytes");

} // namespace captain
