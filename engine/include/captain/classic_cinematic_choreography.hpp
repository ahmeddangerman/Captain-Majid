#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace captain {

inline constexpr std::size_t kClassicChoreoSpriteClipCount = 10u;
inline constexpr std::size_t kClassicChoreoPortraitExpressionCount = 6u;
inline constexpr std::size_t kClassicChoreoBeatKindCount = 16u;
inline constexpr std::size_t kClassicChoreoSubPhaseCount = 6u;
inline constexpr std::size_t kClassicChoreoCameraModeCount = 7u;
inline constexpr std::size_t kClassicChoreoBannerKindCount = 9u;
inline constexpr std::size_t kClassicChoreoSpeedModeCount = 3u;
inline constexpr std::size_t kClassicChoreoMatchPhaseCategoryCount = 12u;
inline constexpr std::size_t kClassicChoreoStatusCount = 8u;

inline constexpr std::size_t kClassicChoreoMaxQueuedBeats = 8u;
inline constexpr std::size_t kClassicChoreoMaxChainLength = 8u;
inline constexpr std::uint16_t kClassicChoreoMinDurationFrames = 1u;
inline constexpr std::uint16_t kClassicChoreoMaxDurationFrames = 600u;
inline constexpr std::uint8_t kClassicChoreoMaxTeamCount = 34u;
inline constexpr std::uint8_t kClassicChoreoMaxStaminaPct = 100u;

inline constexpr float kClassicChoreoPitchWidthPx = 256.0f;
inline constexpr float kClassicChoreoPitchHeightPx = 240.0f;
inline constexpr float kClassicChoreoMinZoom = 0.5f;
inline constexpr float kClassicChoreoMaxZoom = 3.0f;
inline constexpr float kClassicChoreoMaxVelocityPxPerFrame = 32.0f;
inline constexpr float kClassicChoreoMaxIntensity = 2.0f;

// Enum values match captain::agy::FieldAnimation 1:1.
enum class ClassicChoreoSpriteClip : std::uint8_t {
    idle = 0u,
    run = 1u,
    dribble = 2u,
    shoot = 3u,
    pass = 4u,
    tackle = 5u,
    block = 6u,
    intercept = 7u,
    stunned = 8u,
    celebrate = 9u
};

// Enum values match captain::agy::PortraitExpression 1:1.
enum class ClassicChoreoPortraitExpression : std::uint8_t {
    neutral = 0u,
    determined = 1u,
    shocked = 2u,
    shouting = 3u,
    smiling = 4u,
    exhausted = 5u
};

enum class ClassicChoreoBeatKind : std::uint8_t {
    none = 0u,
    dribble_stride = 1u,
    duel_clash = 2u,
    special_shot_windup = 3u,
    special_shot_launch = 4u,
    special_shot_flight = 5u,
    special_shot_impact = 6u,
    keeper_dive = 7u,
    keeper_catch = 8u,
    keeper_punch = 9u,
    keeper_blow_away = 10u,
    net_ripple = 11u,
    kickoff_beat = 12u,
    halftime_beat = 13u,
    fulltime_beat = 14u,
    pk_beat = 15u
};

enum class ClassicChoreoSubPhase : std::uint8_t {
    inactive = 0u,
    intro = 1u,
    active = 2u,
    hitstop = 3u,
    follow_through = 4u,
    complete = 5u
};

enum class ClassicChoreoCameraMode : std::uint8_t {
    fit_pitch = 0u,
    follow_ball = 1u,
    zoom_actor = 2u,
    split_duel = 3u,
    goal_mouth = 4u,
    center_circle = 5u,
    pk_spot = 6u
};

enum class ClassicChoreoBannerKind : std::uint8_t {
    none = 0u,
    kickoff = 1u,
    halftime = 2u,
    fulltime = 3u,
    penalty_shootout = 4u,
    special_shot = 5u,
    duel_clash = 6u,
    goal = 7u,
    keeper_save = 8u
};

enum class ClassicChoreoSpeedMode : std::uint8_t {
    normal_1x = 0u,
    fast_2x = 1u,
    instant = 2u
};

enum class ClassicChoreoMatchPhaseCategory : std::uint8_t {
    field_dribble = 0u,
    field_pass = 1u,
    field_duel = 2u,
    shot_windup = 3u,
    shot_flight = 4u,
    shot_impact = 5u,
    keeper_save = 6u,
    goal_scored = 7u,
    kickoff = 8u,
    halftime = 9u,
    fulltime = 10u,
    penalty_kick = 11u
};

enum class ClassicChoreoStatus : std::uint8_t {
    ok = 0u,
    invalid_enum = 1u,
    out_of_bounds = 2u,
    non_finite_value = 3u,
    invalid_phase = 4u,
    invalid_sequence = 5u,
    queue_full = 6u,
    no_active_beat = 7u
};

inline constexpr std::uint8_t kClassicChoreoBeatFlagHasTrail = 0x01u;
inline constexpr std::uint8_t kClassicChoreoBeatFlagHasNetRipple = 0x02u;
inline constexpr std::uint8_t kClassicChoreoBeatFlagIsCutIn = 0x04u;
inline constexpr std::uint8_t kClassicChoreoBeatFlagLooping = 0x08u;
inline constexpr std::uint8_t kClassicChoreoBeatFlagAllowAutoChain = 0x10u;
inline constexpr std::uint8_t kClassicChoreoBeatFlagHasBanner = 0x20u;

inline constexpr std::uint8_t kClassicChoreoCmdFlagPrimaryHome = 0x01u;
inline constexpr std::uint8_t kClassicChoreoCmdFlagPrimaryFacingLeft = 0x02u;
inline constexpr std::uint8_t kClassicChoreoCmdFlagUseOverrides = 0x04u;
inline constexpr std::uint8_t kClassicChoreoCmdFlagAutoChain = 0x08u;
inline constexpr std::uint8_t kClassicChoreoCmdFlagRtlLayout = 0x10u;
inline constexpr std::uint8_t kClassicChoreoCmdFlagValidatePhaseMatch = 0x20u;
inline constexpr std::uint8_t kClassicChoreoCmdFlagLoopStride = 0x40u;

struct ClassicChoreoBeatSpec {
    ClassicChoreoBeatKind kind = ClassicChoreoBeatKind::none;
    ClassicChoreoCameraMode camera_mode = ClassicChoreoCameraMode::fit_pitch;
    ClassicChoreoBannerKind banner_kind = ClassicChoreoBannerKind::none;
    ClassicChoreoSpriteClip primary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoSpriteClip secondary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoPortraitExpression primary_expr = ClassicChoreoPortraitExpression::neutral;
    ClassicChoreoPortraitExpression secondary_expr = ClassicChoreoPortraitExpression::neutral;
    ClassicChoreoBeatKind default_next_beat = ClassicChoreoBeatKind::none;
    std::uint16_t default_duration_frames = 0u;
    std::uint16_t intro_end_frame = 0u;
    std::uint16_t hitstop_start_frame = 0u;
    std::uint16_t hitstop_end_frame = 0u;
    std::uint16_t follow_through_start_frame = 0u;
    std::uint8_t peak_flash_alpha = 0u;
    std::uint8_t peak_shake_px = 0u;
    std::uint8_t stride_cycle_frames = 0u;
    std::uint8_t net_ripple_waves = 0u;
    float camera_zoom_target = 1.0f;
    std::uint8_t flags = 0u;
    std::uint8_t reserved0 = 0u;
    std::uint8_t reserved1 = 0u;
    std::uint8_t reserved2 = 0u;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoBeatSpec>,
              "ClassicChoreoBeatSpec must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoBeatSpec) <= 48u,
              "ClassicChoreoBeatSpec must remain compact <= 48 bytes");

struct ClassicChoreoCommand {
    ClassicChoreoBeatKind beat_kind = ClassicChoreoBeatKind::none;
    ClassicChoreoMatchPhaseCategory phase_category = ClassicChoreoMatchPhaseCategory::field_dribble;
    ClassicChoreoSpriteClip override_primary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoSpriteClip override_secondary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoPortraitExpression override_primary_expr = ClassicChoreoPortraitExpression::neutral;
    ClassicChoreoPortraitExpression override_secondary_expr = ClassicChoreoPortraitExpression::neutral;
    std::uint8_t primary_actor_id = 10u;
    std::uint8_t secondary_actor_id = 0u;
    std::uint8_t primary_team_id = 0u;
    std::uint8_t secondary_team_id = 1u;
    std::uint8_t primary_stamina_pct = 100u;
    std::uint8_t secondary_stamina_pct = 100u;
    std::uint8_t special_move_id = 0u;
    std::uint8_t flags = kClassicChoreoCmdFlagPrimaryHome;
    std::uint16_t duration_override_frames = 0u;
    float target_x_px = 128.0f;
    float target_y_px = 120.0f;
    float velocity_x = 0.0f;
    float velocity_y = 0.0f;
    float intensity = 1.0f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoCommand>,
              "ClassicChoreoCommand must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoCommand) <= 48u,
              "ClassicChoreoCommand must remain compact <= 48 bytes");

struct ClassicChoreographyState {
    ClassicChoreoBeatKind active_beat = ClassicChoreoBeatKind::none;
    ClassicChoreoSubPhase sub_phase = ClassicChoreoSubPhase::inactive;
    ClassicChoreoSpeedMode speed_mode = ClassicChoreoSpeedMode::normal_1x;
    ClassicChoreoMatchPhaseCategory active_phase_category = ClassicChoreoMatchPhaseCategory::field_dribble;
    std::uint8_t queue_head = 0u;
    std::uint8_t queue_count = 0u;
    std::uint16_t elapsed_frames = 0u;
    std::uint16_t total_frames = 0u;
    std::uint16_t reserved0 = 0u;
    std::uint32_t total_ticks = 0u;
    std::uint32_t completed_beats = 0u;
    ClassicChoreoCommand active_cmd{};
    std::array<ClassicChoreoCommand, kClassicChoreoMaxQueuedBeats> queue{};
    float camera_x_px = 128.0f;
    float camera_y_px = 120.0f;
    float camera_zoom = 1.0f;
    float ball_x_px = 128.0f;
    float ball_y_px = 120.0f;
    std::uint8_t dribble_stride_phase = 0u;
    std::uint8_t net_ripple_phase = 0u;
    std::uint8_t streak_phase = 0u;
    std::uint8_t reserved1 = 0u;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreographyState>,
              "ClassicChoreographyState must be trivially copyable POD");
static_assert(sizeof(ClassicChoreographyState) <= 512u,
              "ClassicChoreographyState must remain compact <= 512 bytes");

struct ClassicChoreographyFrameOutput {
    bool active = false;
    bool hitstop_active = false;
    bool trail_active = false;
    bool net_ripple_active = false;
    bool banner_visible = false;
    bool primary_flip_x = false;
    bool secondary_flip_x = false;
    bool rtl_layout = false;
    ClassicChoreoBeatKind beat_kind = ClassicChoreoBeatKind::none;
    ClassicChoreoSubPhase sub_phase = ClassicChoreoSubPhase::inactive;
    ClassicChoreoCameraMode camera_mode = ClassicChoreoCameraMode::fit_pitch;
    ClassicChoreoBannerKind banner_kind = ClassicChoreoBannerKind::none;
    ClassicChoreoSpriteClip primary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoSpriteClip secondary_clip = ClassicChoreoSpriteClip::idle;
    ClassicChoreoPortraitExpression primary_expr = ClassicChoreoPortraitExpression::neutral;
    ClassicChoreoPortraitExpression secondary_expr = ClassicChoreoPortraitExpression::neutral;
    std::uint8_t primary_actor_id = 0u;
    std::uint8_t secondary_actor_id = 0u;
    std::uint8_t flash_alpha = 0u;
    std::uint8_t progress_pct = 0u;
    std::uint8_t stride_phase = 0u;
    std::uint8_t net_ripple_phase = 0u;
    std::uint8_t streak_phase = 0u;
    std::uint8_t banner_slide_pct = 0u;
    std::int16_t shake_offset_x = 0;
    std::int16_t shake_offset_y = 0;
    std::int16_t primary_offset_x = 0;
    std::int16_t primary_offset_y = 0;
    std::int16_t secondary_offset_x = 0;
    std::int16_t secondary_offset_y = 0;
    std::uint16_t elapsed_frames = 0u;
    std::uint16_t total_frames = 0u;
    float camera_x_px = 128.0f;
    float camera_y_px = 120.0f;
    float camera_zoom = 1.0f;
    float ball_x_px = 128.0f;
    float ball_y_px = 120.0f;
    float net_ripple_amplitude = 0.0f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreographyFrameOutput>,
              "ClassicChoreographyFrameOutput must be trivially copyable POD");
static_assert(sizeof(ClassicChoreographyFrameOutput) <= 96u,
              "ClassicChoreographyFrameOutput must remain compact <= 96 bytes");

// Authentic sprite clip & portrait key mapping matching classic_agy_sprite_pack.hpp.
std::string_view classic_choreo_sprite_clip_key(ClassicChoreoSpriteClip clip) noexcept;
bool parse_classic_choreo_sprite_clip_key(
    std::string_view key,
    ClassicChoreoSpriteClip& out_clip) noexcept;

std::string_view classic_choreo_portrait_expression_key(
    ClassicChoreoPortraitExpression expr) noexcept;
bool parse_classic_choreo_portrait_expression_key(
    std::string_view key,
    ClassicChoreoPortraitExpression& out_expr) noexcept;

// Human-readable diagnostic names.
const char* classic_choreo_status_name(ClassicChoreoStatus status) noexcept;
const char* classic_choreo_beat_name(ClassicChoreoBeatKind kind) noexcept;
const char* classic_choreo_sub_phase_name(ClassicChoreoSubPhase sub_phase) noexcept;
const char* classic_choreo_camera_mode_name(ClassicChoreoCameraMode mode) noexcept;
const char* classic_choreo_banner_name(ClassicChoreoBannerKind banner) noexcept;

// Constexpr Vanilla Classic beat tables.
const std::array<ClassicChoreoBeatSpec, kClassicChoreoBeatKindCount>&
classic_choreo_beat_table() noexcept;
const ClassicChoreoBeatSpec& classic_choreo_beat_spec(ClassicChoreoBeatKind kind) noexcept;

// Validation & phase mapping (pure, zero-alloc).
ClassicChoreoStatus validate_classic_choreo_command(const ClassicChoreoCommand& cmd) noexcept;
bool classic_choreo_phase_allows_beat(
    ClassicChoreoMatchPhaseCategory phase,
    ClassicChoreoBeatKind beat) noexcept;
ClassicChoreoBeatKind classic_choreo_default_beat_for_phase(
    ClassicChoreoMatchPhaseCategory phase,
    bool is_special_move = false) noexcept;

// Atomic state machine operations (failed calls leave `state` byte-for-byte unchanged).
void classic_choreo_reset(ClassicChoreographyState& state) noexcept;
ClassicChoreoStatus classic_choreo_set_speed_mode(
    ClassicChoreographyState& state,
    ClassicChoreoSpeedMode mode) noexcept;
ClassicChoreoStatus classic_choreo_trigger(
    ClassicChoreographyState& state,
    const ClassicChoreoCommand& cmd) noexcept;
ClassicChoreoStatus classic_choreo_enqueue(
    ClassicChoreographyState& state,
    const ClassicChoreoCommand& cmd) noexcept;
ClassicChoreoStatus classic_choreo_trigger_sequence(
    ClassicChoreographyState& state,
    const ClassicChoreoCommand* cmds,
    std::size_t count) noexcept;
ClassicChoreoStatus classic_choreo_advance_frame(
    ClassicChoreographyState& state,
    std::uint16_t frames = 1u) noexcept;
ClassicChoreoStatus classic_choreo_skip_active(
    ClassicChoreographyState& state) noexcept;

// Deterministic frame sampling and 64-bit FNV-1a cross-run state digests.
ClassicChoreographyFrameOutput classic_choreo_sample_frame(
    const ClassicChoreographyState& state) noexcept;
std::uint64_t classic_choreography_state_digest(
    const ClassicChoreographyState& state) noexcept;
std::uint64_t classic_choreography_frame_digest(
    const ClassicChoreographyFrameOutput& frame) noexcept;

class ClassicChoreographyEngine {
public:
    ClassicChoreographyEngine() noexcept = default;

    void reset() noexcept { classic_choreo_reset(state_); }

    ClassicChoreoStatus set_speed_mode(ClassicChoreoSpeedMode mode) noexcept {
        return classic_choreo_set_speed_mode(state_, mode);
    }

    ClassicChoreoStatus trigger(const ClassicChoreoCommand& cmd) noexcept {
        return classic_choreo_trigger(state_, cmd);
    }

    ClassicChoreoStatus enqueue(const ClassicChoreoCommand& cmd) noexcept {
        return classic_choreo_enqueue(state_, cmd);
    }

    ClassicChoreoStatus trigger_sequence(
        const ClassicChoreoCommand* cmds,
        std::size_t count) noexcept {
        return classic_choreo_trigger_sequence(state_, cmds, count);
    }

    ClassicChoreoStatus advance_frame(std::uint16_t frames = 1u) noexcept {
        return classic_choreo_advance_frame(state_, frames);
    }

    ClassicChoreoStatus skip_active() noexcept {
        return classic_choreo_skip_active(state_);
    }

    ClassicChoreographyFrameOutput sample_frame() const noexcept {
        return classic_choreo_sample_frame(state_);
    }

    std::uint64_t state_digest() const noexcept {
        return classic_choreography_state_digest(state_);
    }

    const ClassicChoreographyState& state() const noexcept { return state_; }

private:
    ClassicChoreographyState state_{};
};

// ---------------------------------------------------------------------------
// Wave 2: Signature Special-Shot & Keeper-Reaction Choreography Director
// ---------------------------------------------------------------------------

inline constexpr std::size_t kClassicChoreoShotArchetypeCount = 10u;
inline constexpr std::size_t kClassicChoreoKeeperReactionCount = 5u;
inline constexpr float kClassicChoreoMaxParallaxSpeed = 8.0f;

enum class ClassicChoreoShotArchetype : std::uint8_t {
    ordinary = 0u,
    drive = 1u,
    tiger = 2u,
    falcon = 3u,
    fire = 4u,
    twin = 5u,
    skylab = 6u,
    cyclone = 7u,
    overhead = 8u,
    volley = 9u
};

enum class ClassicChoreoKeeperReaction : std::uint8_t {
    catch_clean = 0u,
    punch_rebound = 1u,
    blow_away_net = 2u,
    post_ricochet = 3u,
    stunned_recovery = 4u
};

inline constexpr std::uint8_t kClassicChoreoShotFlagAerial = 0x01u;
inline constexpr std::uint8_t kClassicChoreoShotFlagTwinActor = 0x02u;
inline constexpr std::uint8_t kClassicChoreoShotFlagFlameTrail = 0x04u;
inline constexpr std::uint8_t kClassicChoreoShotFlagDipCurve = 0x08u;

inline constexpr std::uint8_t kClassicChoreoDirectorFlagIncludeKeeperChain = 0x40u;
inline constexpr std::uint8_t kClassicChoreoDirectorFlagSkipWindup = 0x80u;

struct ClassicChoreoShotArchetypeSpec {
    ClassicChoreoShotArchetype archetype = ClassicChoreoShotArchetype::ordinary;
    ClassicChoreoSpriteClip windup_clip = ClassicChoreoSpriteClip::shoot;
    ClassicChoreoSpriteClip launch_clip = ClassicChoreoSpriteClip::shoot;
    ClassicChoreoPortraitExpression windup_expr = ClassicChoreoPortraitExpression::determined;
    ClassicChoreoPortraitExpression launch_expr = ClassicChoreoPortraitExpression::shouting;
    std::uint8_t hitstop_ticks = 0u;
    std::uint8_t shake_impulse_px = 0u;
    std::uint8_t flash_peak_alpha = 0u;
    std::uint16_t windup_frames = 0u;
    std::uint16_t launch_frames = 0u;
    std::uint16_t flight_frames = 0u;
    std::uint8_t trail_density = 1u;
    std::uint8_t flags = 0u;
    float parallax_scroll_speed = 1.0f;
    float camera_zoom = 1.5f;
    float intensity_scale = 1.0f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoShotArchetypeSpec>,
              "ClassicChoreoShotArchetypeSpec must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoShotArchetypeSpec) <= 48u,
              "ClassicChoreoShotArchetypeSpec must remain compact <= 48 bytes");

struct ClassicChoreoCutInFraming {
    bool active = false;
    bool rtl_mirrored = false;
    ClassicChoreoSpriteClip attacker_clip = ClassicChoreoSpriteClip::shoot;
    ClassicChoreoSpriteClip defender_clip = ClassicChoreoSpriteClip::block;
    ClassicChoreoPortraitExpression attacker_expr = ClassicChoreoPortraitExpression::shouting;
    ClassicChoreoPortraitExpression defender_expr = ClassicChoreoPortraitExpression::determined;
    std::uint8_t attacker_actor_id = 10u;
    std::uint8_t defender_actor_id = 1u;
    std::uint8_t hitstop_ticks = 0u;
    std::uint8_t shake_impulse_px = 0u;
    std::uint8_t flash_alpha = 0u;
    std::uint8_t split_ratio_pct = 50u;
    float attacker_anchor_x = 0.25f;
    float attacker_anchor_y = 0.55f;
    float defender_anchor_x = 0.75f;
    float defender_anchor_y = 0.45f;
    float parallax_scroll_speed = 1.0f;
    float camera_zoom = 1.5f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoCutInFraming>,
              "ClassicChoreoCutInFraming must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoCutInFraming) <= 48u,
              "ClassicChoreoCutInFraming must remain compact <= 48 bytes");

struct ClassicChoreoDirectorInput {
    ClassicChoreoShotArchetype shot_archetype = ClassicChoreoShotArchetype::ordinary;
    ClassicChoreoKeeperReaction keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
    ClassicChoreoMatchPhaseCategory phase_category = ClassicChoreoMatchPhaseCategory::shot_windup;
    std::uint8_t attacker_actor_id = 10u;
    std::uint8_t defender_actor_id = 1u;
    std::uint8_t attacker_team_id = 0u;
    std::uint8_t defender_team_id = 1u;
    std::uint8_t attacker_stamina_pct = 100u;
    std::uint8_t defender_stamina_pct = 100u;
    std::uint8_t flags = kClassicChoreoCmdFlagPrimaryHome |
                         kClassicChoreoDirectorFlagIncludeKeeperChain;
    std::uint16_t reserved0 = 0u;
    float origin_x_px = 140.0f;
    float origin_y_px = 112.0f;
    float velocity_x = 2.0f;
    float velocity_y = -0.25f;
    float intensity = 1.0f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoDirectorInput>,
              "ClassicChoreoDirectorInput must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoDirectorInput) <= 48u,
              "ClassicChoreoDirectorInput must remain compact <= 48 bytes");

struct ClassicChoreoDirectorPlan {
    ClassicChoreoShotArchetype shot_archetype = ClassicChoreoShotArchetype::ordinary;
    ClassicChoreoKeeperReaction keeper_reaction = ClassicChoreoKeeperReaction::catch_clean;
    std::uint8_t command_count = 0u;
    std::uint8_t reserved0 = 0u;
    ClassicChoreoCutInFraming initial_framing{};
    std::array<ClassicChoreoCommand, kClassicChoreoMaxChainLength> commands{};
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoDirectorPlan>,
              "ClassicChoreoDirectorPlan must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoDirectorPlan) <= 384u,
              "ClassicChoreoDirectorPlan must remain compact <= 384 bytes");

const std::array<ClassicChoreoShotArchetypeSpec, kClassicChoreoShotArchetypeCount>&
classic_choreo_shot_archetype_table() noexcept;
const ClassicChoreoShotArchetypeSpec& classic_choreo_shot_archetype_spec(
    ClassicChoreoShotArchetype archetype) noexcept;

const char* classic_choreo_shot_archetype_name(ClassicChoreoShotArchetype archetype) noexcept;
const char* classic_choreo_keeper_reaction_name(ClassicChoreoKeeperReaction reaction) noexcept;
bool parse_classic_choreo_shot_archetype(
    std::string_view name,
    ClassicChoreoShotArchetype& out_archetype) noexcept;
bool parse_classic_choreo_keeper_reaction(
    std::string_view name,
    ClassicChoreoKeeperReaction& out_reaction) noexcept;

ClassicChoreoStatus validate_classic_choreo_director_input(
    const ClassicChoreoDirectorInput& input) noexcept;
ClassicChoreoStatus classic_choreo_build_director_plan(
    const ClassicChoreoDirectorInput& input,
    ClassicChoreoDirectorPlan& out_plan) noexcept;
ClassicChoreoStatus classic_choreo_apply_director_plan(
    ClassicChoreographyState& state,
    const ClassicChoreoDirectorPlan& plan) noexcept;
ClassicChoreoStatus classic_choreo_trigger_director(
    ClassicChoreographyState& state,
    const ClassicChoreoDirectorInput& input) noexcept;

ClassicChoreoCutInFraming classic_choreo_resolve_cutin_framing(
    const ClassicChoreographyState& state,
    ClassicChoreoShotArchetype archetype = ClassicChoreoShotArchetype::ordinary) noexcept;

std::uint64_t classic_choreography_director_plan_digest(
    const ClassicChoreoDirectorPlan& plan) noexcept;
std::uint64_t classic_choreography_framing_digest(
    const ClassicChoreoCutInFraming& framing) noexcept;

// Zero-alloc deterministic JSON script serializer into caller-supplied buffer.
bool try_export_choreography_script_json(
    const ClassicChoreoDirectorPlan& plan,
    char* out_buf,
    std::size_t out_capacity,
    std::size_t& out_length) noexcept;

// Convenience std::string JSON serializer (calls try_export_choreography_script_json).
std::string export_choreography_script_json(const ClassicChoreoDirectorPlan& plan);

// ---------------------------------------------------------------------------
// Wave 3: Penalty Shootout, Match Ceremony, Net/Post Curves & Replay Seek Ring
// ---------------------------------------------------------------------------

inline constexpr std::size_t kClassicChoreoPkStepCount = 5u;
inline constexpr std::size_t kClassicChoreoPkOutcomeCount = 3u;
inline constexpr std::size_t kClassicChoreoCeremonyKindCount = 4u;
inline constexpr std::size_t kClassicChoreoHistoryCapacity = 16u;

enum class ClassicChoreoPkStep : std::uint8_t {
    pk_runup = 0u,
    pk_kick = 1u,
    pk_keeper_dive = 2u,
    pk_goal_celebration = 3u,
    pk_save_relief = 4u
};

enum class ClassicChoreoPkOutcome : std::uint8_t {
    goal_scored = 0u,
    keeper_save = 1u,
    post_miss = 2u
};

enum class ClassicChoreoCeremonyKind : std::uint8_t {
    kickoff_whistle = 0u,
    halftime_whistle = 1u,
    extra_time_banner = 2u,
    trophy_lift = 3u
};

struct ClassicChoreoPkInput {
    ClassicChoreoPkOutcome outcome = ClassicChoreoPkOutcome::goal_scored;
    ClassicChoreoShotArchetype shot_archetype = ClassicChoreoShotArchetype::ordinary;
    std::uint8_t kicker_actor_id = 10u;
    std::uint8_t keeper_actor_id = 1u;
    std::uint8_t kicker_team_id = 0u;
    std::uint8_t keeper_team_id = 1u;
    std::uint8_t kicker_stamina_pct = 100u;
    std::uint8_t keeper_stamina_pct = 100u;
    std::uint8_t flags = kClassicChoreoCmdFlagPrimaryHome;
    std::uint8_t kick_direction = 1u; // 0=left, 1=center, 2=right
    std::uint8_t keeper_direction = 1u; // 0=left, 1=center, 2=right
    std::uint8_t reserved0 = 0u;
    float intensity = 1.0f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoPkInput>,
              "ClassicChoreoPkInput must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoPkInput) <= 24u,
              "ClassicChoreoPkInput must remain compact <= 24 bytes");

struct ClassicChoreoCeremonyInput {
    ClassicChoreoCeremonyKind ceremony = ClassicChoreoCeremonyKind::kickoff_whistle;
    std::uint8_t captain_actor_id = 10u;
    std::uint8_t rival_captain_actor_id = 10u;
    std::uint8_t home_team_id = 0u;
    std::uint8_t away_team_id = 3u;
    std::uint8_t home_stamina_pct = 100u;
    std::uint8_t away_stamina_pct = 100u;
    std::uint8_t flags = kClassicChoreoCmdFlagPrimaryHome;
    float intensity = 1.0f;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoCeremonyInput>,
              "ClassicChoreoCeremonyInput must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoCeremonyInput) <= 16u,
              "ClassicChoreoCeremonyInput must remain compact <= 16 bytes");

struct ClassicChoreoNetAndPostCurve {
    bool net_active = false;
    bool post_clang_active = false;
    std::uint8_t zone_phase = 0u;      // 0..7
    std::uint8_t vibration_cycle = 0u; // 0..7
    float net_ripple_norm = 0.0f;      // [0.0f, 1.0f]
    float net_wave_signed = 0.0f;      // [-1.0f, 1.0f]
    float post_clang_disp_x = 0.0f;    // [-1.0f, 1.0f]
    float post_clang_disp_y = 0.0f;    // [-1.0f, 1.0f]
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoNetAndPostCurve>,
              "ClassicChoreoNetAndPostCurve must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoNetAndPostCurve) <= 24u,
              "ClassicChoreoNetAndPostCurve must remain compact <= 24 bytes");

enum class ClassicChoreoHistoryEventKind : std::uint8_t {
    trigger = 0u,
    enqueue = 1u,
    speed_mode = 2u,
    skip_active = 3u
};

struct ClassicChoreoHistoryEvent {
    std::uint32_t tick = 0u;
    ClassicChoreoHistoryEventKind kind = ClassicChoreoHistoryEventKind::trigger;
    ClassicChoreoSpeedMode speed_mode = ClassicChoreoSpeedMode::normal_1x;
    std::uint16_t reserved0 = 0u;
    ClassicChoreoCommand cmd{};
    std::uint64_t expected_digest = 0u;
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoHistoryEvent>,
              "ClassicChoreoHistoryEvent must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoHistoryEvent) <= 64u,
              "ClassicChoreoHistoryEvent must remain compact <= 64 bytes");

struct ClassicChoreoHistoryRing {
    ClassicChoreographyState anchor_state{};
    std::uint32_t anchor_tick = 0u;
    std::uint32_t latest_tick = 0u;
    std::uint8_t head = 0u;
    std::uint8_t count = 0u;
    std::uint16_t reserved0 = 0u;
    std::array<ClassicChoreoHistoryEvent, kClassicChoreoHistoryCapacity> events{};
};

static_assert(std::is_trivially_copyable_v<ClassicChoreoHistoryRing>,
              "ClassicChoreoHistoryRing must be trivially copyable POD");
static_assert(sizeof(ClassicChoreoHistoryRing) <= 1536u,
              "ClassicChoreoHistoryRing must remain compact <= 1536 bytes");

const char* classic_choreo_pk_step_name(ClassicChoreoPkStep step) noexcept;
const char* classic_choreo_pk_outcome_name(ClassicChoreoPkOutcome outcome) noexcept;
const char* classic_choreo_ceremony_kind_name(ClassicChoreoCeremonyKind kind) noexcept;

ClassicChoreoStatus validate_classic_choreo_pk_input(
    const ClassicChoreoPkInput& input) noexcept;
ClassicChoreoStatus validate_classic_choreo_ceremony_input(
    const ClassicChoreoCeremonyInput& input) noexcept;

ClassicChoreoStatus classic_choreo_build_pk_plan(
    const ClassicChoreoPkInput& input,
    ClassicChoreoDirectorPlan& out_plan) noexcept;
ClassicChoreoStatus classic_choreo_build_ceremony_plan(
    const ClassicChoreoCeremonyInput& input,
    ClassicChoreoDirectorPlan& out_plan) noexcept;

ClassicChoreoNetAndPostCurve classic_choreo_evaluate_net_and_post_curve(
    const ClassicChoreographyState& state) noexcept;

// Keyframed Beat History Ring & bit-identical Replay Theater seek (allocs == 0).
void classic_choreo_history_init(
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreographyState& initial_state) noexcept;
ClassicChoreoStatus classic_choreo_history_trigger(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreoCommand& cmd) noexcept;
ClassicChoreoStatus classic_choreo_history_enqueue(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreoCommand& cmd) noexcept;
ClassicChoreoStatus classic_choreo_history_trigger_plan(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    const ClassicChoreoDirectorPlan& plan) noexcept;
ClassicChoreoStatus classic_choreo_history_set_speed_mode(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    ClassicChoreoSpeedMode mode) noexcept;
ClassicChoreoStatus classic_choreo_history_skip_active(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring) noexcept;
ClassicChoreoStatus classic_choreo_history_advance(
    ClassicChoreographyState& state,
    ClassicChoreoHistoryRing& ring,
    std::uint16_t frames = 1u) noexcept;
ClassicChoreoStatus classic_choreo_seek_frame(
    ClassicChoreographyState& state,
    const ClassicChoreoHistoryRing& ring,
    std::uint32_t target_tick) noexcept;

} // namespace captain
