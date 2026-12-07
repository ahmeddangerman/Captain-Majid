#pragma once

#include "captain/match_runtime.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace captain {

struct RenderDofBloomSpec;
struct RenderColorGradeSpec;
struct RenderAtmosphereSpec;

inline constexpr float kClassicPitchWidthPx = 256.0f;
inline constexpr float kClassicPitchHeightPx = 240.0f;
inline constexpr std::size_t kSimEventRingCapacity = 64u;
inline constexpr std::size_t kMaxSimEventsPerStep = 16u;
inline constexpr std::size_t kSimRecentSummaryCapacity = 8u;
inline constexpr std::size_t kSimEventKindCount = 7u;
inline constexpr std::size_t kReplayFxKeyframeCapacity = 128u;

enum class SimPresentationEventKind : std::uint8_t {
    ball_kick = 0u,
    special_shot_launch = 1u,
    goal_scored = 2u,
    keeper_save_or_deflect = 3u,
    tackle_duel_impact = 4u,
    halftime_or_fulltime_whistle = 5u,
    pk_shot_launch = 6u
};

enum class SimTeamSide : std::uint8_t {
    unknown = 0u,
    home = 1u,
    away = 2u
};

struct SimPresentationEvent {
    SimPresentationEventKind kind = SimPresentationEventKind::ball_kick;
    SimTeamSide team_side = SimTeamSide::unknown;
    std::uint8_t actor_id = 0u;
    std::uint16_t source_phase_id = 0u;
    std::uint64_t step_sequence = 0u;
    float norm_x = 0.5f;
    float norm_y = 0.5f;
    float canvas_x = 128.0f;
    float canvas_y = 120.0f;
    float vel_x = 0.0f;
    float vel_y = 0.0f;
    float intensity = 1.0f;
};

struct SimPresentationEventSummary {
    std::uint64_t total_emitted = 0u;
    std::uint64_t last_step_sequence = 0u;
    std::uint32_t last_step_count = 0u;
    std::array<std::uint64_t, kSimEventKindCount> counts_by_kind{};
    std::uint32_t recent_count = 0u;
    std::array<SimPresentationEvent, kSimRecentSummaryCapacity> recent{};
};

const char* sim_presentation_event_kind_name(SimPresentationEventKind kind) noexcept;
bool parse_sim_presentation_event_kind(
    std::string_view name,
    SimPresentationEventKind& out_kind) noexcept;
const char* sim_team_side_name(SimTeamSide side) noexcept;
std::uint16_t sim_event_intensity_x100(float intensity) noexcept;

// Strictly read-only, heap-allocation-free presentation event bus.
// Compares successive Classic simulation states and MatchStepResult outcomes
// without mutating any simulation bytes.
class SimPresentationEventBus {
public:
    SimPresentationEventBus() noexcept = default;

    void reset() noexcept;

    // Diffs `current_state` + `step_result` against the previously observed
    // snapshot. When `allow_rebirth_fx` is false (Classic Original locked),
    // emits 0 presentation events.
    std::size_t observe_step(
        const MatchRuntimeState& current_state,
        const MatchStepResult& step_result,
        bool allow_rebirth_fx) noexcept;

    // Explicit prev -> next transition overload (never stores MatchRuntimeState).
    std::size_t observe_transition(
        const MatchRuntimeState& prev_state,
        const MatchRuntimeState& current_state,
        const MatchStepResult& step_result,
        bool allow_rebirth_fx) noexcept;

    std::size_t last_step_event_count() const noexcept { return last_step_count_; }
    const SimPresentationEvent* last_step_events_data() const noexcept {
        return last_step_events_.data();
    }
    const SimPresentationEvent& last_step_event_at(std::size_t index) const noexcept {
        return last_step_events_[index];
    }

    std::size_t ring_count() const noexcept { return ring_count_; }
    std::size_t copy_recent_events(
        SimPresentationEvent* out_events,
        std::size_t max_count) const noexcept;

    SimPresentationEventSummary summary() const noexcept;

private:
    struct CompactSimSnapshot {
        bool valid = false;
        FieldSessionPhase phase = FieldSessionPhase::field;
        MatchPassStage pass_stage = MatchPassStage::none;
        std::uint8_t ball_owner = 0u;
        float canvas_x = 128.0f;
        float canvas_y = 120.0f;
        bool has_score = false;
        std::uint8_t left_goals = 0u;
        std::uint8_t right_goals = 0u;
        bool has_special_move = false;
        bool has_penalty_stage = false;
        ClassicOriginalPenaltyStage penalty_stage = ClassicOriginalPenaltyStage::order_entry;
    };

    static CompactSimSnapshot capture_snapshot(const MatchRuntimeState& state) noexcept;

    std::size_t detect_from_snapshots(
        const CompactSimSnapshot& prev,
        const MatchRuntimeState& current_state,
        const MatchStepResult& step_result,
        bool allow_rebirth_fx) noexcept;

    void push_event(const SimPresentationEvent& ev) noexcept;

    CompactSimSnapshot prev_{};
    std::array<SimPresentationEvent, kMaxSimEventsPerStep> last_step_events_{};
    std::size_t last_step_count_ = 0u;
    std::array<SimPresentationEvent, kSimEventRingCapacity> ring_{};
    std::size_t ring_head_ = 0u;
    std::size_t ring_count_ = 0u;
    std::uint64_t total_emitted_ = 0u;
    std::uint64_t last_step_sequence_ = 0u;
    std::array<std::uint64_t, kSimEventKindCount> counts_by_kind_{};
};

inline constexpr std::uint8_t kReplayFxReasonWeatherChange = 1u << 0u;
inline constexpr std::uint8_t kReplayFxReasonBossMoment = 1u << 1u;
inline constexpr std::uint8_t kReplayFxReasonCustomGlslReload = 1u << 2u;
inline constexpr std::uint8_t kReplayFxReasonMajorSimEvent = 1u << 3u;
inline constexpr std::uint8_t kReplayFxReasonHd2dCameraChange = 1u << 4u;

inline constexpr std::uint8_t kReplayFxBossArchetypeNone = 0xFFu;

bool is_major_sim_presentation_event(SimPresentationEventKind kind) noexcept;

inline constexpr std::uint64_t kDefaultReplayFxPackLo =
    (500ULL << 20) | (500ULL << 40) | (1000ULL << 50);
inline constexpr std::uint64_t kDefaultReplayFxPackHi =
    780ULL | (150ULL << 10) | (1000ULL << 30) | (1000ULL << 40) | (1000ULL << 50);
inline constexpr std::uint32_t kDefaultReplayFxPackExt =
    500u | (500u << 10u) | (150u << 20u);

struct ReplayFxKeyframe {
    std::uint64_t step_sequence = 0u;
    std::uint64_t fx_pack_0 =
        (255ULL << 18) | (100ULL << 36) | (255ULL << 45) | (510ULL << 54);
    std::uint64_t fx_pack_1 =
        77ULL | (338ULL << 8) | (510ULL << 26) | (510ULL << 35) | (510ULL << 44) | (510ULL << 53);
    std::uint64_t fx_pack_2 =
        255ULL | (450ULL << 27) | (450ULL << 39) | (1280ULL << 51);
    float hd2d_pitch_tilt_deg = 0.0f;
    float hd2d_dof_strength = 0.0f;
    float hd2d_ground_shadow_strength = 0.0f;
    std::uint32_t fx_pack_3 = 3200u;
    std::uint16_t fx_pack_4 = 1200u;
    std::uint8_t weather_kind_id = 0u;
    std::uint8_t boss_archetype_id = kReplayFxBossArchetypeNone;
    std::uint8_t reason_mask = 0u;
    bool custom_glsl_active = false;
    std::uint8_t hd2d_preset_id = 0u;
    bool hd2d_preset_custom = false;

    float period_progress_pct() const noexcept {
        return static_cast<float>((fx_pack_3 >> 13u) & 0x3FFu) / 10.0f;
    }
    float wind_x() const noexcept {
        return (static_cast<float>(fx_pack_3 & 0x1FFFu) / 10.0f) - 320.0f;
    }
    float camera_trauma() const noexcept {
        return static_cast<float>(fx_pack_0 & 0x1FFULL) / 510.0f;
    }
    float ball_x() const noexcept {
        return static_cast<float>((fx_pack_2 >> 51) & 0x1FFFULL) / 10.0f;
    }
    float ball_y() const noexcept {
        return static_cast<float>(fx_pack_4 & 0x1FFFu) / 10.0f;
    }
    float shadow_softness() const noexcept {
        return static_cast<float>((fx_pack_0 >> 9) & 0x1FFULL) / 510.0f;
    }
    float ambient_contrast() const noexcept {
        return 0.5f + static_cast<float>((fx_pack_0 >> 18) & 0x1FFULL) / 510.0f;
    }
    float sprite_rim_intensity() const noexcept {
        return static_cast<float>((fx_pack_0 >> 27) & 0x1FFULL) / 510.0f;
    }
    float sprite_rim_thickness_px() const noexcept {
        return 0.5f + static_cast<float>((fx_pack_0 >> 36) & 0x1FFULL) / 100.0f;
    }
    float sprite_rim_angle_deg() const noexcept {
        return static_cast<float>((fx_pack_2 >> 39) & 0xFFFULL) / 10.0f;
    }
    float focal_y() const noexcept {
        return 0.15f + (static_cast<float>((fx_pack_0 >> 45) & 0x1FFULL) / 510.0f) * 0.70f;
    }
    float focal_band() const noexcept {
        return 0.10f + (static_cast<float>((fx_pack_0 >> 54) & 0x1FFULL) / 510.0f) * 0.90f;
    }
    float bloom_threshold() const noexcept {
        return 0.35f + (static_cast<float>((fx_pack_1 >> 8) & 0x1FFULL) / 511.0f) * 0.65f;
    }
    float bloom_knee() const noexcept {
        return (static_cast<float>(fx_pack_1 & 0xFFULL) / 255.0f) * 0.50f;
    }
    float vignette_strength() const noexcept {
        return (static_cast<float>((fx_pack_1 >> 17) & 0x1FFULL) / 511.0f) * 0.75f;
    }
    float shadow_tint_r() const noexcept {
        return static_cast<float>((fx_pack_1 >> 26) & 0x1FFULL) / 510.0f;
    }
    float shadow_tint_g() const noexcept {
        return static_cast<float>((fx_pack_1 >> 35) & 0x1FFULL) / 510.0f;
    }
    float shadow_tint_b() const noexcept {
        return static_cast<float>((fx_pack_1 >> 44) & 0x1FFULL) / 510.0f;
    }
    float saturation() const noexcept {
        return (static_cast<float>((fx_pack_1 >> 53) & 0x3FFULL) / 1020.0f) * 2.0f;
    }
    float contrast() const noexcept {
        return 0.5f + static_cast<float>(fx_pack_2 & 0x1FFULL) / 510.0f;
    }
    float sky_horizon_mix() const noexcept {
        return static_cast<float>((fx_pack_3 >> 23u) & 0x1FFu) / 510.0f;
    }
    float sun_shaft_intensity() const noexcept {
        return static_cast<float>((fx_pack_2 >> 9) & 0x1FFULL) / 510.0f;
    }
    float weather_sheen() const noexcept {
        return static_cast<float>((fx_pack_2 >> 18) & 0x1FFULL) / 510.0f;
    }
    float sun_azimuth_deg() const noexcept {
        return static_cast<float>((fx_pack_2 >> 27) & 0xFFFULL) / 10.0f;
    }
};

struct ReplayFxObserveInputs {
    std::uint64_t step_sequence = 0u;
    float period_progress_pct = 0.0f;
    float wind_x = 0.0f;
    float camera_trauma = 0.0f;
    float ball_x = 128.0f;
    float ball_y = 120.0f;
    float hd2d_pitch_tilt_deg = 0.0f;
    float hd2d_dof_strength = 0.0f;
    float hd2d_ground_shadow_strength = 0.0f;
    std::uint32_t custom_glsl_revision = 0u;
    std::uint16_t hd2d_shadow_softness_q10k = 0u;
    std::uint16_t hd2d_ambient_contrast_q10k = 10000u;
    std::uint16_t sprite_rim_intensity_q10k = 0u;
    std::uint16_t sprite_rim_thickness_q100 = 150u;
    std::uint16_t sprite_rim_angle_cdeg = 4500u;
    std::uint8_t weather_kind_id = 0u;
    std::uint8_t boss_archetype_id = kReplayFxBossArchetypeNone;
    std::uint8_t hd2d_preset_id = 0u;
    bool boss_moment_triggered = false;
    bool custom_glsl_active = false;
    bool has_major_sim_event = false;
    bool hd2d_preset_custom = false;
};

inline std::uint16_t encode_replay_fx_q10k(float v, float lo, float hi) noexcept {
    if (!std::isfinite(v)) {
        v = lo;
    }
    const float c = (v < lo) ? lo : ((v > hi) ? hi : v);
    const long r = std::lround(c * 10000.0f);
    return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 65535l ? 65535l : r));
}

inline std::uint16_t encode_replay_fx_q100(float v, float lo, float hi) noexcept {
    if (!std::isfinite(v)) {
        v = lo;
    }
    const float c = (v < lo) ? lo : ((v > hi) ? hi : v);
    const long r = std::lround(c * 100.0f);
    return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 65535l ? 65535l : r));
}

// Fixed-capacity (128-slot), heap-allocation-free presentation keyframe recorder
// for Replay Theater / Creator Studio deterministic scrubbing. Strictly no-op
// when `allow_rebirth_fx == false` (Classic Original).
class MatchReplayFxRecorder {
public:
    MatchReplayFxRecorder() noexcept = default;

    void reset() noexcept;

    // Evaluates current presentation state against previous recorded baselines;
    // appends a ReplayFxKeyframe iff allow_rebirth_fx is true and at least one
    // trigger condition holds (weather change, Boss-Moment trigger, custom GLSL
    // reload, or major SimPresentationEvent).
    bool record_if_triggered(
        const ReplayFxObserveInputs& inputs,
        bool allow_rebirth_fx,
        const RenderDofBloomSpec* opt_dof_bloom = nullptr,
        const RenderColorGradeSpec* opt_color_grade = nullptr,
        const RenderAtmosphereSpec* opt_atmosphere = nullptr) noexcept;

    std::size_t keyframe_count() const noexcept { return ring_count_; }
    std::uint64_t total_recorded() const noexcept { return total_recorded_; }
    std::size_t copy_keyframes(
        ReplayFxKeyframe* out_keyframes,
        std::size_t max_count) const noexcept;

private:
    std::array<ReplayFxKeyframe, kReplayFxKeyframeCapacity> ring_{};
    std::size_t ring_head_ = 0u;
    std::size_t ring_count_ = 0u;
    std::uint64_t total_recorded_ = 0u;
    bool initialized_ = false;
    std::uint8_t prev_weather_kind_id_ = 0u;
    bool prev_custom_glsl_active_ = false;
    std::uint32_t prev_custom_glsl_revision_ = 0u;
    std::uint8_t prev_hd2d_preset_id_ = 0u;
    bool prev_hd2d_preset_custom_ = false;
    float prev_hd2d_pitch_tilt_deg_ = 0.0f;
    float prev_hd2d_dof_strength_ = 0.0f;
    float prev_hd2d_ground_shadow_strength_ = 0.0f;
    std::uint16_t prev_hd2d_shadow_softness_q10k_ = 0u;
    std::uint16_t prev_hd2d_ambient_contrast_q10k_ = 10000u;
    std::uint16_t prev_sprite_rim_intensity_q10k_ = 0u;
    std::uint16_t prev_sprite_rim_thickness_q100_ = 150u;
    std::uint16_t prev_sprite_rim_angle_cdeg_ = 4500u;
    std::uint16_t prev_hd2d_focal_y_q10k_ = 5000u;
    std::uint16_t prev_hd2d_focal_band_q10k_ = 10000u;
    std::uint16_t prev_bloom_threshold_q10k_ = 7800u;
    std::uint16_t prev_bloom_knee_q10k_ = 1500u;
    std::uint16_t prev_vignette_strength_q10k_ = 0u;
    std::uint16_t prev_shadow_tint_r_q10k_ = 10000u;
    std::uint16_t prev_shadow_tint_g_q10k_ = 10000u;
    std::uint16_t prev_shadow_tint_b_q10k_ = 10000u;
    std::uint16_t prev_color_saturation_q10k_ = 10000u;
    std::uint16_t prev_color_contrast_q10k_ = 10000u;
    std::uint16_t prev_sky_horizon_mix_q10k_ = 0u;
    std::uint16_t prev_sun_shaft_intensity_q10k_ = 0u;
    std::uint16_t prev_sun_azimuth_cdeg_ = 4500u;
    std::uint16_t prev_weather_sheen_q10k_ = 0u;
};

std::string serialize_replay_fx_keyframes_json(
    const MatchReplayFxRecorder& recorder);

std::string serialize_replay_fx_keyframes_json_filtered(
    const MatchReplayFxRecorder& recorder,
    std::optional<std::uint64_t> since_sequence,
    std::size_t limit = kReplayFxKeyframeCapacity,
    std::size_t* out_returned_count = nullptr,
    std::optional<std::uint64_t> min_frame = std::nullopt,
    std::optional<std::uint64_t> max_frame = std::nullopt,
    std::optional<std::uint8_t> kind_reason_mask = std::nullopt);

static_assert(std::is_trivially_copyable<SimPresentationEvent>::value && sizeof(SimPresentationEvent) <= 64u,
    "SimPresentationEvent must remain trivially copyable and <= 64B");
static_assert(std::is_trivially_copyable<SimPresentationEventSummary>::value && sizeof(SimPresentationEventSummary) <= 512u,
    "SimPresentationEventSummary must remain trivially copyable and <= 512B");
static_assert(sizeof(SimPresentationEventBus) <= 8192u,
    "SimPresentationEventBus stack footprint must remain <= 8 KiB");
static_assert(std::is_trivially_copyable<ReplayFxKeyframe>::value && sizeof(ReplayFxKeyframe) <= 64u,
    "ReplayFxKeyframe must remain trivially copyable and <= 64B");
static_assert(std::is_trivially_copyable<ReplayFxObserveInputs>::value && sizeof(ReplayFxObserveInputs) <= 64u,
    "ReplayFxObserveInputs must remain trivially copyable and <= 64B");
static_assert(sizeof(MatchReplayFxRecorder) <= 8192u,
    "MatchReplayFxRecorder stack footprint must remain <= 8 KiB");

} // namespace captain
