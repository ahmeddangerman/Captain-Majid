#pragma once

#include "captain/match_runtime.hpp"
#include "captain/sim_presentation_events.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace captain {

using EntityId = std::uint32_t;

inline constexpr EntityId kInvalidEntityId = 0u;
inline constexpr EntityId kCameraEntityId = 1u;
inline constexpr EntityId kEnvironmentEntityId = 2u;
inline constexpr EntityId kBallEntityId = 100u;
inline constexpr EntityId kFieldPlayerEntityBase = 101u;
inline constexpr EntityId kDynamicFxEntityBase = 1000u;
inline constexpr EntityId kStadiumFloodlightEntityBase = 2000u;
inline constexpr EntityId kSimEventSpotLightEntityBase = 50000u;
inline constexpr EntityId kSimEventFlashPointLightEntityId = 50010u;
inline constexpr EntityId kAudioCutinPointLightEntityId = 50011u;
inline constexpr EntityId kGoalpostSweepSpotLeftId = 50020u;
inline constexpr EntityId kGoalpostSweepSpotRightId = 50021u;
inline constexpr EntityId kBossEventEmitterEntityBase = 50040u;
inline constexpr std::size_t kMaxActivePresentationParticles = 1024u;
inline constexpr std::size_t kMaxActiveShockwaveRings = 32u;
inline constexpr std::size_t kMaxActiveBossMomentAuras = 32u;
inline constexpr std::size_t kMaxPointLights = 16u;
inline constexpr std::size_t kMaxSpotLights = 8u;
inline constexpr std::size_t kMaxLightingKeyframes = 8u;
inline constexpr std::size_t kMaxParticleEmitterProfiles = 8u;
inline constexpr float kWeatherCrossFadeDurationSec = 0.5f;
inline constexpr std::uint8_t kUnboundAttachedPlayerId = 0xFFu;

struct Transform2D {
    float x = 0.0f;
    float y = 0.0f;
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    float rotation_rad = 0.0f;
    std::uint16_t z_layer = 0u;
};

struct Velocity2D {
    float vx = 0.0f;
    float vy = 0.0f;
    float damping = 1.0f;
};

struct SpriteQuad {
    std::uint32_t sprite_key_hash = 0u;
    float width = 16.0f;
    float height = 16.0f;
    float anchor_x = 8.0f;
    float anchor_y = 8.0f;
    std::uint32_t tint_rgba = 0xFFFFFFFFu;
    std::uint8_t team_id = 0u;
    bool flip_x = false;
    bool flip_y = false;
    bool visible = true;
};

struct ParticleEmitter2D {
    float spawn_rate_hz = 0.0f;
    float burst_remaining = 0.0f;
    float lifetime_sec = 0.5f;
    float speed_min = 12.0f;
    float speed_max = 48.0f;
    float spread_rad = 6.2831853f;
    float size_px = 2.0f;
    std::uint32_t color_start_rgba = 0xFFE080FFu;
    std::uint32_t color_end_rgba = 0xFF401000u;
    bool additive = true;
    bool active = false;
    float gravity = 0.0f;
};

struct PointLight2D {
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float radius = 48.0f;
    float intensity = 1.0f;
    float r = 1.0f;
    float g = 0.9f;
    float b = 0.7f;
    bool active = true;
    std::uint8_t attached_player_id = kUnboundAttachedPlayerId;
};

struct SpotLight2D {
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float direction_rad = 1.5707963f;
    float cone_half_angle_rad = 0.5235988f;
    float softness = 0.35f;
    float range = 160.0f;
    float intensity = 1.0f;
    float r = 1.0f;
    float g = 0.96f;
    float b = 0.90f;
    bool active = true;
    std::uint8_t attached_player_id = kUnboundAttachedPlayerId;
};

struct EnvironmentLightingState {
    float ambient_r = 1.0f;
    float ambient_g = 1.0f;
    float ambient_b = 1.0f;
    float ambient_intensity = 1.0f;
    float flash_alpha = 0.0f;
    float flash_r = 1.0f;
    float flash_g = 1.0f;
    float flash_b = 1.0f;
    float vignette_boost = 0.0f;
    float desaturate = 0.0f;
    float chromatic_pulse = 0.0f;
    float contrast_boost = 0.0f;
};

struct CameraImpulse {
    float shake_x = 0.0f;
    float shake_y = 0.0f;
    float trauma = 0.0f;
    float decay_per_sec = 2.5f;
    float zoom_bias = 0.0f;
};

struct CameraDirectorOverride {
    bool active = false;
    float zoom = 1.0f;
    float pan_x = 0.0f;
    float pan_y = 0.0f;
};

inline constexpr float kHd2dMinPitchTiltDeg = 0.0f;
inline constexpr float kHd2dMaxPitchTiltDeg = 45.0f;
inline constexpr float kHd2dMinFovDeg = 20.0f;
inline constexpr float kHd2dMaxFovDeg = 75.0f;
inline constexpr float kHd2dMinCameraHeight = 60.0f;
inline constexpr float kHd2dMaxCameraHeight = 400.0f;
inline constexpr float kHd2dMinDofFocalDistance = 50.0f;
inline constexpr float kHd2dMaxDofFocalDistance = 500.0f;
inline constexpr float kHd2dMinDofStrength = 0.0f;
inline constexpr float kHd2dMaxDofStrength = 1.0f;
inline constexpr float kHd2dMinHorizonFogDensity = 0.0f;
inline constexpr float kHd2dMaxHorizonFogDensity = 1.0f;
inline constexpr float kHd2dMinGroundShadowStrength = 0.0f;
inline constexpr float kHd2dMaxGroundShadowStrength = 1.0f;
inline constexpr float kHd2dMinShadowSoftness = 0.0f;
inline constexpr float kHd2dMaxShadowSoftness = 1.0f;
inline constexpr float kHd2dMinAmbientContrast = 0.5f;
inline constexpr float kHd2dMaxAmbientContrast = 1.5f;
inline constexpr float kHd2dMinFocalY = 0.15f;
inline constexpr float kHd2dMaxFocalY = 0.85f;
inline constexpr float kHd2dDefaultFocalY = 0.50f;
inline constexpr float kHd2dMinFocalBand = 0.10f;
inline constexpr float kHd2dMaxFocalBand = 1.00f;
inline constexpr float kHd2dDefaultFocalBand = 1.00f;
inline constexpr float kHd2dMinBloomThreshold = 0.35f;
inline constexpr float kHd2dMaxBloomThreshold = 1.00f;
inline constexpr float kHd2dDefaultBloomThreshold = 0.78f;
inline constexpr float kHd2dMinBloomKnee = 0.00f;
inline constexpr float kHd2dMaxBloomKnee = 0.50f;
inline constexpr float kHd2dDefaultBloomKnee = 0.15f;
inline constexpr float kHd2dMinColorGradeVignette = 0.00f;
inline constexpr float kHd2dMaxColorGradeVignette = 0.75f;
inline constexpr float kHd2dDefaultColorGradeVignette = 0.00f;
inline constexpr float kHd2dMinShadowTint = 0.00f;
inline constexpr float kHd2dMaxShadowTint = 1.00f;
inline constexpr float kHd2dDefaultShadowTint = 1.00f;
inline constexpr float kHd2dMinColorGradeSaturation = 0.00f;
inline constexpr float kHd2dMaxColorGradeSaturation = 2.00f;
inline constexpr float kHd2dDefaultColorGradeSaturation = 1.00f;
inline constexpr float kHd2dMinColorGradeContrast = 0.50f;
inline constexpr float kHd2dMaxColorGradeContrast = 1.50f;
inline constexpr float kHd2dDefaultColorGradeContrast = 1.00f;
inline constexpr float kHd2dMinSkyHorizonMix = 0.00f;
inline constexpr float kHd2dMaxSkyHorizonMix = 1.00f;
inline constexpr float kHd2dDefaultSkyHorizonMix = 0.00f;
inline constexpr float kHd2dMinSunShaftIntensity = 0.00f;
inline constexpr float kHd2dMaxSunShaftIntensity = 1.00f;
inline constexpr float kHd2dDefaultSunShaftIntensity = 0.00f;
inline constexpr float kHd2dMinSunAzimuthDeg = 0.00f;
inline constexpr float kHd2dMaxSunAzimuthDeg = 360.0f;
inline constexpr float kHd2dDefaultSunAzimuthDeg = 45.0f;
inline constexpr float kHd2dMinWeatherSheen = 0.00f;
inline constexpr float kHd2dMaxWeatherSheen = 1.00f;
inline constexpr float kHd2dDefaultWeatherSheen = 0.00f;

inline constexpr float kSpriteRimMinIntensity = 0.0f;
inline constexpr float kSpriteRimMaxIntensity = 1.0f;
inline constexpr float kSpriteRimMinThicknessPx = 0.5f;
inline constexpr float kSpriteRimMaxThicknessPx = 4.0f;
inline constexpr float kSpriteRimMinAngleDeg = 0.0f;
inline constexpr float kSpriteRimMaxAngleDeg = 360.0f;

// Zero-alloc POD directional rim-light edge tint for active pitch sprites.
// Default (intensity = 0.0f) is strictly zero-cost 2D bit-identical bypass.
struct RenderSpriteRimSpec {
    float intensity = 0.0f;     // [0..1]
    float thickness_px = 1.5f;  // [0.5..4.0]
    float r = 1.0f;             // [0..1]
    float g = 0.92f;            // [0..1]
    float b = 0.72f;            // [0..1]
    float angle_deg = 45.0f;    // [0..360]
};

inline bool is_sprite_rim_active(const RenderSpriteRimSpec& rim) noexcept {
    return rim.intensity > 0.0001f;
}

inline RenderSpriteRimSpec sanitize_render_sprite_rim(
    const RenderSpriteRimSpec& rim) noexcept {
    auto clamp_finite = [](float v, float lo, float hi, float def_v) noexcept {
        if (!std::isfinite(v)) {
            return def_v;
        }
        return (v < lo) ? lo : ((v > hi) ? hi : v);
    };
    RenderSpriteRimSpec clean{};
    clean.intensity = clamp_finite(rim.intensity, kSpriteRimMinIntensity, kSpriteRimMaxIntensity, 0.0f);
    clean.thickness_px = clamp_finite(
        rim.thickness_px, kSpriteRimMinThicknessPx, kSpriteRimMaxThicknessPx, 1.5f);
    clean.r = clamp_finite(rim.r, 0.0f, 1.0f, 1.0f);
    clean.g = clamp_finite(rim.g, 0.0f, 1.0f, 0.92f);
    clean.b = clamp_finite(rim.b, 0.0f, 1.0f, 0.72f);
    float ang = std::isfinite(rim.angle_deg) ? std::fmod(rim.angle_deg, 360.0f) : 45.0f;
    if (ang < 0.0f) {
        ang += 360.0f;
    }
    clean.angle_deg = ang;
    return clean;
}

struct PackedSpriteRimSpec {
    float intensity = 0.0f;
    float thickness_px = 1.5f;
    float angle_deg = 45.0f;
    std::uint16_t r_q16 = 65535u;
    std::uint16_t g_q16 = 60292u;
    std::uint16_t b_q16 = 47185u;
};

inline PackedSpriteRimSpec pack_sprite_rim(const RenderSpriteRimSpec& raw) noexcept {
    const RenderSpriteRimSpec clean = sanitize_render_sprite_rim(raw);
    auto to_q16 = [](float v) noexcept -> std::uint16_t {
        const float clamped = (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
        return static_cast<std::uint16_t>(clamped * 65535.0f + 0.5f);
    };
    PackedSpriteRimSpec out{};
    out.intensity = clean.intensity;
    out.thickness_px = clean.thickness_px;
    out.angle_deg = clean.angle_deg;
    out.r_q16 = to_q16(clean.r);
    out.g_q16 = to_q16(clean.g);
    out.b_q16 = to_q16(clean.b);
    return out;
}

inline RenderSpriteRimSpec unpack_sprite_rim(const PackedSpriteRimSpec& packed) noexcept {
    RenderSpriteRimSpec out{};
    out.intensity = packed.intensity;
    out.thickness_px = packed.thickness_px;
    out.r = static_cast<float>(packed.r_q16) / 65535.0f;
    out.g = static_cast<float>(packed.g_q16) / 65535.0f;
    out.b = static_cast<float>(packed.b_q16) / 65535.0f;
    out.angle_deg = packed.angle_deg;
    return sanitize_render_sprite_rim(out);
}

enum class Hd2dCameraPresetId : std::uint8_t {
    classic_flat = 0u,
    hd2d_diorama = 1u,
    hd2d_broadcast = 2u,
    hd2d_duel_closeup = 3u,
    hd2d_night_rain = 4u
};

inline constexpr std::size_t kHd2dCameraPresetCount = 5u;

// Zero-alloc POD HD-2D perspective camera & tilt-shift DOF seam.
// Default state (pitch_tilt_deg = 0.0f, dof/fog/shadow/softness = 0.0f, ambient_contrast = 1.0f) is strictly 2D identity.
struct RenderPerspectiveCameraSpec {
    float pitch_tilt_deg = 0.0f;         // [0..45]
    float fov_deg = 45.0f;               // [20..75]
    float camera_height = 180.0f;        // [60..400]
    float dof_focal_distance = 180.0f;   // [50..500]
    float dof_strength = 0.0f;           // [0..1]
    float horizon_fog_density = 0.0f;    // [0..1]
    float ground_shadow_strength = 0.0f; // [0..1]
    float shadow_softness = 0.0f;        // [0..1]
    float ambient_contrast = 1.0f;       // [0.5..1.5]
};

std::string_view hd2d_camera_preset_name(Hd2dCameraPresetId id) noexcept;
bool parse_hd2d_camera_preset(std::string_view name, Hd2dCameraPresetId& out_id) noexcept;
RenderPerspectiveCameraSpec make_hd2d_camera_preset(Hd2dCameraPresetId id) noexcept;
bool infer_hd2d_camera_preset(const RenderPerspectiveCameraSpec& spec, Hd2dCameraPresetId& out_id) noexcept;
std::string_view infer_hd2d_camera_preset_label(const RenderPerspectiveCameraSpec& spec) noexcept;

enum class Hd2dLookBundlePresetId : std::uint8_t {
    classic_flat = 0u,
    tsubasa_hd2d_noon = 1u,
    tsubasa_hd2d_night_floodlight = 2u,
    tsubasa_hd2d_rain_derby = 3u
};

inline constexpr std::size_t kHd2dLookBundlePresetCount = 4u;

enum class Hd2dCameraTrackBeatId : std::uint8_t {
    none = 0u,
    kickoff_sweep = 1u,
    shot_dramatic_push = 2u,
    goal_orbit_celebration = 3u,
    halftime_crane = 4u
};

inline constexpr std::size_t kHd2dCameraTrackBeatCount = 5u;
inline constexpr std::size_t kMaxCameraTrackKeyframes = 6u;
inline constexpr std::uint32_t kMaxCameraTrackFrame = 1800u;

inline bool is_hd2d_camera_active(const RenderPerspectiveCameraSpec& spec) noexcept {
    return spec.pitch_tilt_deg > 0.0001f ||
           spec.dof_strength > 0.0001f ||
           spec.horizon_fog_density > 0.0001f ||
           spec.ground_shadow_strength > 0.0001f ||
           spec.shadow_softness > 0.0001f ||
           std::fabs(spec.ambient_contrast - 1.0f) > 0.0001f;
}

inline RenderPerspectiveCameraSpec sanitize_render_perspective_camera(
    const RenderPerspectiveCameraSpec& spec) noexcept {
    auto clamp_finite = [](float v, float lo, float hi, float def_v) noexcept {
        if (!std::isfinite(v)) {
            return def_v;
        }
        return (v < lo) ? lo : ((v > hi) ? hi : v);
    };
    RenderPerspectiveCameraSpec clean{};
    clean.pitch_tilt_deg = clamp_finite(spec.pitch_tilt_deg, kHd2dMinPitchTiltDeg, kHd2dMaxPitchTiltDeg, 0.0f);
    clean.fov_deg = clamp_finite(spec.fov_deg, kHd2dMinFovDeg, kHd2dMaxFovDeg, 45.0f);
    clean.camera_height = clamp_finite(spec.camera_height, kHd2dMinCameraHeight, kHd2dMaxCameraHeight, 180.0f);
    clean.dof_focal_distance = clamp_finite(
        spec.dof_focal_distance, kHd2dMinDofFocalDistance, kHd2dMaxDofFocalDistance, 180.0f);
    clean.dof_strength = clamp_finite(spec.dof_strength, kHd2dMinDofStrength, kHd2dMaxDofStrength, 0.0f);
    clean.horizon_fog_density = clamp_finite(
        spec.horizon_fog_density, kHd2dMinHorizonFogDensity, kHd2dMaxHorizonFogDensity, 0.0f);
    clean.ground_shadow_strength = clamp_finite(
        spec.ground_shadow_strength, kHd2dMinGroundShadowStrength, kHd2dMaxGroundShadowStrength, 0.0f);
    clean.shadow_softness = clamp_finite(
        spec.shadow_softness, kHd2dMinShadowSoftness, kHd2dMaxShadowSoftness, 0.0f);
    clean.ambient_contrast = clamp_finite(
        spec.ambient_contrast, kHd2dMinAmbientContrast, kHd2dMaxAmbientContrast, 1.0f);
    return clean;
}

// Zero-alloc POD companion look-dev spec for tilt-shift focal-plane band and soft-threshold HDR bloom.
// Neutral defaults (focal_y=0.50f, focal_band=1.00f, bloom_threshold=0.78f, bloom_knee=0.15f)
// leave classic_flat / unflagged 2D Classic bit-identical.
struct RenderDofBloomSpec {
    float focal_y = kHd2dDefaultFocalY;                 // [0.15..0.85]
    float focal_band = kHd2dDefaultFocalBand;           // [0.10..1.00]
    float bloom_threshold = kHd2dDefaultBloomThreshold; // [0.35..1.00]
    float bloom_knee = kHd2dDefaultBloomKnee;           // [0.00..0.50]
};

inline bool is_dof_bloom_active(const RenderDofBloomSpec& spec) noexcept {
    return std::fabs(spec.focal_y - kHd2dDefaultFocalY) > 0.0001f ||
           std::fabs(spec.focal_band - kHd2dDefaultFocalBand) > 0.0001f ||
           std::fabs(spec.bloom_threshold - kHd2dDefaultBloomThreshold) > 0.0001f ||
           std::fabs(spec.bloom_knee - kHd2dDefaultBloomKnee) > 0.0001f;
}

inline RenderDofBloomSpec sanitize_render_dof_bloom(
    const RenderDofBloomSpec& spec) noexcept {
    auto clamp_finite = [](float v, float lo, float hi, float def_v) noexcept {
        if (!std::isfinite(v)) {
            return def_v;
        }
        return (v < lo) ? lo : ((v > hi) ? hi : v);
    };
    RenderDofBloomSpec clean{};
    clean.focal_y = clamp_finite(spec.focal_y, kHd2dMinFocalY, kHd2dMaxFocalY, kHd2dDefaultFocalY);
    clean.focal_band = clamp_finite(spec.focal_band, kHd2dMinFocalBand, kHd2dMaxFocalBand, kHd2dDefaultFocalBand);
    clean.bloom_threshold = clamp_finite(
        spec.bloom_threshold, kHd2dMinBloomThreshold, kHd2dMaxBloomThreshold, kHd2dDefaultBloomThreshold);
    clean.bloom_knee = clamp_finite(
        spec.bloom_knee, kHd2dMinBloomKnee, kHd2dMaxBloomKnee, kHd2dDefaultBloomKnee);
    return clean;
}

struct PackedDofBloomSpec {
    std::uint16_t focal_y_q10k = 5000u;
    std::uint16_t focal_band_q10k = 10000u;
    std::uint16_t bloom_threshold_q10k = 7800u;
    std::uint16_t bloom_knee_q10k = 1500u;
};

struct PackedHd2dCameraSpec {
    std::uint16_t pitch_tilt_cdeg = 0u;
    std::uint16_t fov_offset_mdeg = 25000u;
    std::uint16_t camera_height_q100 = 18000u;
    std::uint16_t dof_focal_distance_q100 = 18000u;
    std::uint16_t dof_strength_q10k = 0u;
    std::uint16_t horizon_fog_density_q10k = 0u;
    std::uint16_t ground_shadow_strength_q10k = 0u;
    std::uint16_t shadow_softness_q10k = 0u;
    std::uint16_t ambient_contrast_q10k = 10000u;
};

inline PackedDofBloomSpec pack_dof_bloom(const RenderDofBloomSpec& raw) noexcept {
    const RenderDofBloomSpec clean = sanitize_render_dof_bloom(raw);
    auto q10k = [](float v) noexcept -> std::uint16_t {
        const long r = std::lround(v * 10000.0f);
        return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 65535l ? 65535l : r));
    };
    PackedDofBloomSpec out{};
    out.focal_y_q10k = q10k(clean.focal_y);
    out.focal_band_q10k = q10k(clean.focal_band);
    out.bloom_threshold_q10k = q10k(clean.bloom_threshold);
    out.bloom_knee_q10k = q10k(clean.bloom_knee);
    return out;
}

inline RenderDofBloomSpec unpack_dof_bloom(const PackedDofBloomSpec& packed) noexcept {
    RenderDofBloomSpec out{};
    out.focal_y = static_cast<float>(packed.focal_y_q10k) / 10000.0f;
    out.focal_band = static_cast<float>(packed.focal_band_q10k) / 10000.0f;
    out.bloom_threshold = static_cast<float>(packed.bloom_threshold_q10k) / 10000.0f;
    out.bloom_knee = static_cast<float>(packed.bloom_knee_q10k) / 10000.0f;
    return sanitize_render_dof_bloom(out);
}

// Zero-alloc POD HD-2D color grade: pitch-edge vignette, colored ground/shadow tint,
// and filmic saturation/contrast curve. Neutral defaults (vignette_strength=0.0f,
// shadow_tint_rgb=(1,1,1), saturation=1.0f, contrast=1.0f) leave 2D Classic bit-identical.
struct RenderColorGradeSpec {
    float vignette_strength = kHd2dDefaultColorGradeVignette; // [0.00..0.75]
    float shadow_tint_r = kHd2dDefaultShadowTint;             // [0.00..1.00]
    float shadow_tint_g = kHd2dDefaultShadowTint;             // [0.00..1.00]
    float shadow_tint_b = kHd2dDefaultShadowTint;             // [0.00..1.00]
    float saturation = kHd2dDefaultColorGradeSaturation;      // [0.00..2.00]
    float contrast = kHd2dDefaultColorGradeContrast;          // [0.50..1.50]
};

inline bool is_color_grade_active(const RenderColorGradeSpec& spec) noexcept {
    return spec.vignette_strength > 0.0001f ||
           std::fabs(spec.shadow_tint_r - kHd2dDefaultShadowTint) > 0.0001f ||
           std::fabs(spec.shadow_tint_g - kHd2dDefaultShadowTint) > 0.0001f ||
           std::fabs(spec.shadow_tint_b - kHd2dDefaultShadowTint) > 0.0001f ||
           std::fabs(spec.saturation - kHd2dDefaultColorGradeSaturation) > 0.0001f ||
           std::fabs(spec.contrast - kHd2dDefaultColorGradeContrast) > 0.0001f;
}

inline RenderColorGradeSpec sanitize_render_color_grade(
    const RenderColorGradeSpec& spec) noexcept {
    auto clamp_finite = [](float v, float lo, float hi, float def_v) noexcept {
        if (!std::isfinite(v)) {
            return def_v;
        }
        return (v < lo) ? lo : ((v > hi) ? hi : v);
    };
    RenderColorGradeSpec clean{};
    clean.vignette_strength = clamp_finite(
        spec.vignette_strength, kHd2dMinColorGradeVignette, kHd2dMaxColorGradeVignette, kHd2dDefaultColorGradeVignette);
    clean.shadow_tint_r = clamp_finite(
        spec.shadow_tint_r, kHd2dMinShadowTint, kHd2dMaxShadowTint, kHd2dDefaultShadowTint);
    clean.shadow_tint_g = clamp_finite(
        spec.shadow_tint_g, kHd2dMinShadowTint, kHd2dMaxShadowTint, kHd2dDefaultShadowTint);
    clean.shadow_tint_b = clamp_finite(
        spec.shadow_tint_b, kHd2dMinShadowTint, kHd2dMaxShadowTint, kHd2dDefaultShadowTint);
    clean.saturation = clamp_finite(
        spec.saturation, kHd2dMinColorGradeSaturation, kHd2dMaxColorGradeSaturation, kHd2dDefaultColorGradeSaturation);
    clean.contrast = clamp_finite(
        spec.contrast, kHd2dMinColorGradeContrast, kHd2dMaxColorGradeContrast, kHd2dDefaultColorGradeContrast);
    return clean;
}

struct PackedColorGradeSpec {
    std::uint16_t vignette_strength_q10k = 0u;
    std::uint16_t shadow_tint_r_q10k = 10000u;
    std::uint16_t shadow_tint_g_q10k = 10000u;
    std::uint16_t shadow_tint_b_q10k = 10000u;
    std::uint16_t saturation_q10k = 10000u;
    std::uint16_t contrast_q10k = 10000u;
};

inline PackedColorGradeSpec pack_color_grade(const RenderColorGradeSpec& raw) noexcept {
    const RenderColorGradeSpec clean = sanitize_render_color_grade(raw);
    auto q10k = [](float v) noexcept -> std::uint16_t {
        const long r = std::lround(v * 10000.0f);
        return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 65535l ? 65535l : r));
    };
    PackedColorGradeSpec out{};
    out.vignette_strength_q10k = q10k(clean.vignette_strength);
    out.shadow_tint_r_q10k = q10k(clean.shadow_tint_r);
    out.shadow_tint_g_q10k = q10k(clean.shadow_tint_g);
    out.shadow_tint_b_q10k = q10k(clean.shadow_tint_b);
    out.saturation_q10k = q10k(clean.saturation);
    out.contrast_q10k = q10k(clean.contrast);
    return out;
}

inline RenderColorGradeSpec unpack_color_grade(const PackedColorGradeSpec& packed) noexcept {
    RenderColorGradeSpec out{};
    out.vignette_strength = static_cast<float>(packed.vignette_strength_q10k) / 10000.0f;
    out.shadow_tint_r = static_cast<float>(packed.shadow_tint_r_q10k) / 10000.0f;
    out.shadow_tint_g = static_cast<float>(packed.shadow_tint_g_q10k) / 10000.0f;
    out.shadow_tint_b = static_cast<float>(packed.shadow_tint_b_q10k) / 10000.0f;
    out.saturation = static_cast<float>(packed.saturation_q10k) / 10000.0f;
    out.contrast = static_cast<float>(packed.contrast_q10k) / 10000.0f;
    return sanitize_render_color_grade(out);
}

struct PackedSpriteRimMorphSpec {
    std::uint16_t intensity_q10k = 0u;
    std::uint16_t thickness_q100 = 150u;
    std::uint16_t angle_cdeg = 4500u;
    std::uint16_t r_q16 = 65535u;
    std::uint16_t g_q16 = 60292u;
    std::uint16_t b_q16 = 47185u;
};

inline PackedSpriteRimMorphSpec pack_sprite_rim_morph(const RenderSpriteRimSpec& raw) noexcept {
    const PackedSpriteRimSpec p = pack_sprite_rim(raw);
    auto q10k = [](float v) noexcept -> std::uint16_t {
        const float clamped = (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
        const long r = std::lround(clamped * 10000.0f);
        return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 10000l ? 10000l : r));
    };
    auto q100 = [](float v, float hi) noexcept -> std::uint16_t {
        const float clamped = (v < 0.0f) ? 0.0f : ((v > hi) ? hi : v);
        const long r = std::lround(clamped * 100.0f);
        return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 65535l ? 65535l : r));
    };
    PackedSpriteRimMorphSpec out{};
    out.intensity_q10k = q10k(p.intensity);
    out.thickness_q100 = q100(p.thickness_px, 4.0f);
    out.angle_cdeg = static_cast<std::uint16_t>(q100(p.angle_deg, 360.0f) % 36000u);
    out.r_q16 = p.r_q16;
    out.g_q16 = p.g_q16;
    out.b_q16 = p.b_q16;
    return out;
}

inline RenderSpriteRimSpec unpack_sprite_rim_morph(const PackedSpriteRimMorphSpec& p) noexcept {
    RenderSpriteRimSpec out{};
    out.intensity = static_cast<float>(p.intensity_q10k) / 10000.0f;
    out.thickness_px = static_cast<float>(p.thickness_q100) / 100.0f;
    out.angle_deg = static_cast<float>(p.angle_cdeg) / 100.0f;
    out.r = static_cast<float>(p.r_q16) / 65535.0f;
    out.g = static_cast<float>(p.g_q16) / 65535.0f;
    out.b = static_cast<float>(p.b_q16) / 65535.0f;
    return sanitize_render_sprite_rim(out);
}

// Zero-alloc POD HD-2D horizon atmosphere gradient, directional stadium floodlight
// shafts, and wet-pitch weather sheen. Neutral defaults (sky_horizon_mix=0.0f,
// sun_shaft_intensity=0.0f, sun_azimuth_deg=45.0f, weather_sheen=0.0f) leave
// classic_flat / unflagged 2D Classic renders bit-identical.
struct RenderAtmosphereSpec {
    float sky_horizon_mix = kHd2dDefaultSkyHorizonMix;       // [0.00..1.00]
    float sun_shaft_intensity = kHd2dDefaultSunShaftIntensity; // [0.00..1.00]
    float sun_azimuth_deg = kHd2dDefaultSunAzimuthDeg;       // [0.00..360.0]
    float weather_sheen = kHd2dDefaultWeatherSheen;           // [0.00..1.00]
};

inline bool is_atmosphere_active(const RenderAtmosphereSpec& spec) noexcept {
    return spec.sky_horizon_mix > 0.0001f ||
           spec.sun_shaft_intensity > 0.0001f ||
           spec.weather_sheen > 0.0001f;
}

inline RenderAtmosphereSpec sanitize_render_atmosphere(
    const RenderAtmosphereSpec& spec) noexcept {
    auto clamp_finite = [](float v, float lo, float hi, float def_v) noexcept {
        if (!std::isfinite(v)) {
            return def_v;
        }
        return (v < lo) ? lo : ((v > hi) ? hi : v);
    };
    RenderAtmosphereSpec clean{};
    clean.sky_horizon_mix = clamp_finite(
        spec.sky_horizon_mix, kHd2dMinSkyHorizonMix, kHd2dMaxSkyHorizonMix, kHd2dDefaultSkyHorizonMix);
    clean.sun_shaft_intensity = clamp_finite(
        spec.sun_shaft_intensity,
        kHd2dMinSunShaftIntensity,
        kHd2dMaxSunShaftIntensity,
        kHd2dDefaultSunShaftIntensity);
    float az = std::isfinite(spec.sun_azimuth_deg)
        ? std::fmod(spec.sun_azimuth_deg, 360.0f)
        : kHd2dDefaultSunAzimuthDeg;
    if (az < 0.0f) {
        az += 360.0f;
    }
    clean.sun_azimuth_deg = az;
    clean.weather_sheen = clamp_finite(
        spec.weather_sheen, kHd2dMinWeatherSheen, kHd2dMaxWeatherSheen, kHd2dDefaultWeatherSheen);
    return clean;
}

struct PackedAtmosphereSpec {
    std::uint16_t sky_horizon_mix_q10k = 0u;
    std::uint16_t sun_shaft_intensity_q10k = 0u;
    std::uint16_t sun_azimuth_cdeg = 4500u;
    std::uint16_t weather_sheen_q10k = 0u;
};

inline PackedAtmosphereSpec pack_atmosphere(const RenderAtmosphereSpec& raw) noexcept {
    const RenderAtmosphereSpec clean = sanitize_render_atmosphere(raw);
    auto q10k = [](float v) noexcept -> std::uint16_t {
        const long r = std::lround(v * 10000.0f);
        return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 10000l ? 10000l : r));
    };
    const long az_r = std::lround(clean.sun_azimuth_deg * 100.0f);
    PackedAtmosphereSpec out{};
    out.sky_horizon_mix_q10k = q10k(clean.sky_horizon_mix);
    out.sun_shaft_intensity_q10k = q10k(clean.sun_shaft_intensity);
    out.sun_azimuth_cdeg = static_cast<std::uint16_t>(
        (az_r < 0l ? 0l : (az_r > 36000l ? 36000l : az_r)) % 36000l);
    out.weather_sheen_q10k = q10k(clean.weather_sheen);
    return out;
}

inline RenderAtmosphereSpec unpack_atmosphere(const PackedAtmosphereSpec& packed) noexcept {
    RenderAtmosphereSpec out{};
    out.sky_horizon_mix = static_cast<float>(packed.sky_horizon_mix_q10k) / 10000.0f;
    out.sun_shaft_intensity = static_cast<float>(packed.sun_shaft_intensity_q10k) / 10000.0f;
    out.sun_azimuth_deg = static_cast<float>(packed.sun_azimuth_cdeg) / 100.0f;
    out.weather_sheen = static_cast<float>(packed.weather_sheen_q10k) / 10000.0f;
    return sanitize_render_atmosphere(out);
}

struct Hd2dAtmosphereMorphState {
    float tick_accum_sec = 0.0f;
    PackedAtmosphereSpec start_atmosphere{};
    PackedAtmosphereSpec target_atmosphere{};
    std::uint16_t morph_frames_total = 0u;
    std::uint16_t morph_frames_remaining = 0u;
    bool active = false;
};

// Built-in HD-2D full look-dev bundle preset combining camera (incl. shadow_softness &
// ambient_contrast), sprite_rim, dof_bloom, color_grade, and atmosphere.
// classic_flat preserves zero-override 2D Classic identity bit-for-bit.
struct Hd2dLookDevBundlePreset {
    Hd2dLookBundlePresetId id = Hd2dLookBundlePresetId::classic_flat;
    std::string_view name{};
    Hd2dCameraPresetId camera_preset = Hd2dCameraPresetId::classic_flat;
    RenderPerspectiveCameraSpec camera{};
    RenderSpriteRimSpec sprite_rim{};
    RenderDofBloomSpec dof_bloom{};
    RenderColorGradeSpec color_grade{};
    RenderAtmosphereSpec atmosphere{};
};

std::string_view hd2d_look_bundle_preset_name(Hd2dLookBundlePresetId id) noexcept;
bool parse_hd2d_look_bundle_preset(std::string_view name, Hd2dLookBundlePresetId& out_id) noexcept;
Hd2dLookDevBundlePreset make_hd2d_look_bundle_preset(Hd2dLookBundlePresetId id) noexcept;
bool infer_hd2d_look_bundle_preset(
    const RenderPerspectiveCameraSpec& camera,
    const RenderSpriteRimSpec& sprite_rim,
    const RenderDofBloomSpec& dof_bloom,
    const RenderColorGradeSpec& color_grade,
    const RenderAtmosphereSpec& atmosphere,
    Hd2dLookBundlePresetId& out_id) noexcept;

inline PackedHd2dCameraSpec pack_hd2d_camera(const RenderPerspectiveCameraSpec& raw) noexcept {
    const RenderPerspectiveCameraSpec clean = sanitize_render_perspective_camera(raw);
    auto clamp_u16 = [](float scaled) noexcept -> std::uint16_t {
        const long r = std::lround(scaled);
        return static_cast<std::uint16_t>(r < 0l ? 0l : (r > 65535l ? 65535l : r));
    };
    PackedHd2dCameraSpec out{};
    out.pitch_tilt_cdeg = clamp_u16(clean.pitch_tilt_deg * 1000.0f);
    out.fov_offset_mdeg = clamp_u16((clean.fov_deg - kHd2dMinFovDeg) * 1000.0f);
    out.camera_height_q100 = clamp_u16(clean.camera_height * 100.0f);
    out.dof_focal_distance_q100 = clamp_u16(clean.dof_focal_distance * 100.0f);
    out.dof_strength_q10k = clamp_u16(clean.dof_strength * 10000.0f);
    out.horizon_fog_density_q10k = clamp_u16(clean.horizon_fog_density * 10000.0f);
    out.ground_shadow_strength_q10k = clamp_u16(clean.ground_shadow_strength * 10000.0f);
    out.shadow_softness_q10k = clamp_u16(clean.shadow_softness * 10000.0f);
    out.ambient_contrast_q10k = clamp_u16(clean.ambient_contrast * 10000.0f);
    return out;
}

inline RenderPerspectiveCameraSpec unpack_hd2d_camera(const PackedHd2dCameraSpec& p) noexcept {
    RenderPerspectiveCameraSpec out{};
    out.pitch_tilt_deg = static_cast<float>(p.pitch_tilt_cdeg) / 1000.0f;
    out.fov_deg = kHd2dMinFovDeg + static_cast<float>(p.fov_offset_mdeg) / 1000.0f;
    out.camera_height = static_cast<float>(p.camera_height_q100) / 100.0f;
    out.dof_focal_distance = static_cast<float>(p.dof_focal_distance_q100) / 100.0f;
    out.dof_strength = static_cast<float>(p.dof_strength_q10k) / 10000.0f;
    out.horizon_fog_density = static_cast<float>(p.horizon_fog_density_q10k) / 10000.0f;
    out.ground_shadow_strength = static_cast<float>(p.ground_shadow_strength_q10k) / 10000.0f;
    out.shadow_softness = static_cast<float>(p.shadow_softness_q10k) / 10000.0f;
    out.ambient_contrast = static_cast<float>(p.ambient_contrast_q10k) / 10000.0f;
    return sanitize_render_perspective_camera(out);
}

// Compact POD HD-2D camera track keyframe (24B <= 32B) & 6-keyframe track spec (152B <= 192B).
struct RenderCameraTrackKeyframe {
    std::uint32_t frame = 0u;
    PackedHd2dCameraSpec packed_camera{};
    std::uint16_t hold_flags = 0u;
};

inline RenderCameraTrackKeyframe make_camera_track_keyframe(
    std::uint32_t frame,
    const RenderPerspectiveCameraSpec& camera,
    std::uint16_t hold_flags = 0u) noexcept {
    RenderCameraTrackKeyframe kf{};
    kf.frame = (frame > kMaxCameraTrackFrame) ? kMaxCameraTrackFrame : frame;
    kf.packed_camera = pack_hd2d_camera(camera);
    kf.hold_flags = hold_flags;
    return kf;
}

inline RenderPerspectiveCameraSpec camera_track_keyframe_spec(
    const RenderCameraTrackKeyframe& kf) noexcept {
    return unpack_hd2d_camera(kf.packed_camera);
}

struct RenderCameraTrackSpec {
    std::array<RenderCameraTrackKeyframe, kMaxCameraTrackKeyframes> keyframes{};
    std::uint32_t total_frames = 0u;
    std::uint8_t keyframe_count = 0u;
    Hd2dCameraTrackBeatId beat_id = Hd2dCameraTrackBeatId::none;
    bool loop = false;
    bool custom = false;
};

// Fixed-60Hz zero-alloc deterministic HD-2D camera track player cursor (<= 128B).
struct Hd2dCameraTrackPlayer {
    float tick_accum_sec = 0.0f;
    std::uint32_t current_frame = 0u;
    std::uint32_t total_frames = 0u;
    std::uint32_t elapsed_frames = 0u;
    PackedHd2dCameraSpec current_packed{};
    PackedHd2dCameraSpec blend_start_packed{};
    std::uint16_t blend_frames_total = 0u;
    std::uint16_t blend_frames_remaining = 0u;
    std::int16_t active_priority = 0;
    Hd2dCameraTrackBeatId beat_id = Hd2dCameraTrackBeatId::none;
    std::uint8_t keyframe_count = 0u;
    bool active = false;
    bool finished = false;
    bool loop = false;
    bool custom = false;
    bool triggered_by_boss = false;
    std::array<char, 48> triggered_rule_id{};
};

std::string_view hd2d_camera_track_beat_name(Hd2dCameraTrackBeatId id) noexcept;
bool parse_hd2d_camera_track_beat(std::string_view name, Hd2dCameraTrackBeatId& out_id) noexcept;
RenderCameraTrackSpec make_hd2d_camera_track_beat(Hd2dCameraTrackBeatId id, bool loop = false) noexcept;
RenderCameraTrackSpec sanitize_render_camera_track(const RenderCameraTrackSpec& raw) noexcept;
RenderPerspectiveCameraSpec evaluate_camera_track_at_frame(
    const RenderCameraTrackSpec& track,
    std::uint32_t frame) noexcept;
bool camera_tracks_equal(
    const RenderCameraTrackSpec& a,
    const RenderCameraTrackSpec& b) noexcept;

struct RenderLayerMask {
    bool lights = true;
    bool particles = true;
    bool shockwaves = true;
    bool weather = true;
    bool custom_shader = true;

    bool all_enabled() const noexcept {
        return lights && particles && shockwaves && weather && custom_shader;
    }
};

struct ShaderUniformTuning {
    float bloom_boost = 0.0f;       // [0.0, 2.0]
    float vignette_strength = 0.0f; // [0.0, 1.0]
    float grade_warmth = 0.0f;      // [-1.0, 1.0]
};

inline constexpr std::uint32_t kMaxShaderUniformMorphFrames = 300u;
inline constexpr std::uint32_t kMaxHd2dCameraMorphFrames = kMaxShaderUniformMorphFrames;

struct Hd2dCameraMorphState {
    float tick_accum_sec = 0.0f;
    PackedHd2dCameraSpec start_camera{};
    PackedHd2dCameraSpec target_camera{};
    PackedDofBloomSpec start_dof_bloom{};
    PackedDofBloomSpec target_dof_bloom{};
    PackedColorGradeSpec start_color_grade{};
    PackedColorGradeSpec target_color_grade{};
    PackedSpriteRimMorphSpec start_rim{};
    PackedSpriteRimMorphSpec target_rim{};
    std::uint16_t morph_frames_total = 0u;
    std::uint16_t morph_frames_remaining = 0u;
    bool active = false;
    bool morph_camera = false;
    bool morph_rim = false;
    bool morph_dof_bloom = false;
    bool morph_color_grade = false;
};

struct Hd2dCameraMorphSummary {
    bool active = false;
    std::uint16_t remaining_frames = 0u;
    std::uint16_t total_frames = 0u;
    float progress_pct = 0.0f;
};

struct ShaderUniformMorphState {
    bool active = false;
    std::uint16_t morph_frames_total = 0u;
    std::uint16_t morph_frames_remaining = 0u;
    ShaderUniformTuning start_uniforms{};
    ShaderUniformTuning target_uniforms{};
    float tick_accum_sec = 0.0f;
};

struct ShaderUniformMorphSummary {
    bool active = false;
    std::uint16_t remaining_frames = 0u;
    std::uint16_t total_frames = 0u;
    float progress_pct = 0.0f;
};

bool parse_render_layer_preset(
    std::string_view preset_name,
    RenderLayerMask& out_mask) noexcept;

inline void format_fx_scene_digest_hex(
    std::uint64_t digest,
    std::array<char, 17>& out) noexcept {
    std::snprintf(out.data(), out.size(), "%016llx", static_cast<unsigned long long>(digest));
    out.back() = '\0';
}

struct BossMomentAura {
    bool active = false;
    std::uint8_t actor_id = 0u;
    std::uint8_t tier = 0u;
    float intensity = 0.0f;
    float pulse_hz = 3.0f;
    float phase_sec = 0.0f;
    float radius = 32.0f;
    std::uint32_t primary_rgba = 0xFFD700FFu;
    std::uint32_t secondary_rgba = 0x00C8FFFFu;
    std::uint8_t attached_player_id = kUnboundAttachedPlayerId;
};

enum class StadiumWeatherKind : std::uint8_t {
    clear = 0u,
    stadium_rain = 1u,
    dusk_floodlights = 2u,
    golden_overdrive = 3u,
    stadium_snow = 4u,
    dusk_sunset = 5u,
    night_championship = 6u,
    fog_derby = 7u
};

inline constexpr std::size_t kStadiumWeatherKindCount = 8u;

bool parse_stadium_weather_kind(std::string_view name, StadiumWeatherKind& out_kind) noexcept;
std::string_view stadium_weather_kind_name(StadiumWeatherKind kind) noexcept;

enum class AmbientLightRigPresetId : std::uint8_t {
    daylight = 0u,
    floodlight_night = 1u,
    sunset_amber = 2u,
    overcast_fog = 3u
};

inline constexpr std::size_t kAmbientLightRigPresetCount = 4u;

struct AmbientLightRigPreset {
    AmbientLightRigPresetId id = AmbientLightRigPresetId::daylight;
    std::uint8_t floodlight_count = 0u;
    float ambient_r = 1.0f;
    float ambient_g = 1.0f;
    float ambient_b = 1.0f;
    float ambient_intensity = 1.0f;
    float floodlight_scalar = 0.85f;
    float desaturate = 0.0f;
    float vignette_boost = 0.0f;
};

constexpr AmbientLightRigPresetId ambient_light_rig_for_weather(StadiumWeatherKind weather) noexcept {
    switch (weather) {
        case StadiumWeatherKind::clear:
        case StadiumWeatherKind::golden_overdrive:
            return AmbientLightRigPresetId::daylight;
        case StadiumWeatherKind::dusk_floodlights:
        case StadiumWeatherKind::night_championship:
            return AmbientLightRigPresetId::floodlight_night;
        case StadiumWeatherKind::dusk_sunset:
            return AmbientLightRigPresetId::sunset_amber;
        case StadiumWeatherKind::stadium_rain:
        case StadiumWeatherKind::stadium_snow:
        case StadiumWeatherKind::fog_derby:
            return AmbientLightRigPresetId::overcast_fog;
    }
    return AmbientLightRigPresetId::daylight;
}

std::string_view ambient_light_rig_preset_name(AmbientLightRigPresetId id) noexcept;
bool parse_ambient_light_rig_preset(std::string_view name, AmbientLightRigPresetId& out_id) noexcept;
AmbientLightRigPreset make_ambient_light_rig_preset(AmbientLightRigPresetId id) noexcept;
AmbientLightRigPreset interpolate_ambient_light_rig(
    const AmbientLightRigPreset& from,
    const AmbientLightRigPreset& to,
    float t) noexcept;

struct EnvironmentLightingMorphState {
    bool active = false;
    bool has_target_rig = false;
    std::uint16_t morph_frames_total = 0u;
    std::uint16_t morph_frames_remaining = 0u;
    EnvironmentLightingState start_env{};
    EnvironmentLightingState target_env{};
    AmbientLightRigPreset start_rig{};
    AmbientLightRigPreset target_rig{};
    float tick_accum_sec = 0.0f;
};

struct StadiumWeatherState {
    StadiumWeatherKind kind = StadiumWeatherKind::clear;
    float intensity = 0.0f;
    float wind_x = -24.0f;
    float wind_y = 0.0f;
    float phase_sec = 0.0f;
};

struct WeatherCrossFadeState {
    bool active = false;
    StadiumWeatherKind from_kind = StadiumWeatherKind::clear;
    StadiumWeatherKind to_kind = StadiumWeatherKind::clear;
    float elapsed_sec = 0.0f;
    float duration_sec = kWeatherCrossFadeDurationSec;
    float start_ambient_r = 1.0f;
    float start_ambient_g = 1.0f;
    float start_ambient_b = 1.0f;
    float start_ambient_intensity = 1.0f;
    float start_desaturate = 0.0f;
    float start_vignette_boost = 0.0f;
    float start_wind_x = 0.0f;
    float start_wind_y = 0.0f;
    float target_ambient_r = 1.0f;
    float target_ambient_g = 1.0f;
    float target_ambient_b = 1.0f;
    float target_ambient_intensity = 1.0f;
    float target_desaturate = 0.0f;
    float target_vignette_boost = 0.0f;
    float target_wind_x = 0.0f;
    float target_wind_y = 0.0f;
};

struct LightingKeyframe {
    std::uint8_t progress_pct = 0u;
    float ambient_r = 1.0f;
    float ambient_g = 1.0f;
    float ambient_b = 1.0f;
    float ambient_intensity = 1.0f;
    float floodlight_scalar = 1.0f;
    float weather_tint_weight = 0.0f;
};

struct LightingSchedule {
    std::array<LightingKeyframe, kMaxLightingKeyframes> keyframes{};
    std::size_t count = 0u;
    bool enabled = false;

    LightingKeyframe sample(float progress_pct) const noexcept;
};

struct ParticleEmitterProfile {
    std::array<char, 48> id{};
    float emit_rate = 0.0f;
    std::uint32_t burst_count = 16u;
    float speed_min = 18.0f;
    float speed_max = 64.0f;
    float spread_half_angle_rad = 3.14159265f;
    float gravity = 0.0f;
    std::uint16_t lifetime_frames = 36u;
    float size_px = 2.0f;
    std::uint32_t color_start_rgba = 0xFFE860FFu;
    std::uint32_t color_end_rgba = 0xFF602000u;
    bool additive = true;
};

struct ParticleEmitterProfileTable {
    std::array<ParticleEmitterProfile, kMaxParticleEmitterProfiles> profiles{};
    std::size_t count = 0u;

    const ParticleEmitterProfile* find_by_id(std::string_view target_id) const noexcept;
};

inline ParticleEmitter2D make_particle_emitter_from_profile(
    const ParticleEmitterProfile& profile,
    float intensity = 1.0f) noexcept {
    const float clamped_intensity =
        intensity < 0.1f ? 0.1f : (intensity > 4.0f ? 4.0f : intensity);
    const float speed_scale =
        (clamped_intensity == 1.0f) ? 1.0f : (0.75f + 0.25f * clamped_intensity);
    ParticleEmitter2D em{};
    em.spawn_rate_hz =
        (clamped_intensity == 1.0f) ? profile.emit_rate : (profile.emit_rate * clamped_intensity);
    em.lifetime_sec =
        profile.lifetime_frames > 0u
            ? (static_cast<float>(profile.lifetime_frames) / 60.0f)
            : 0.05f;
    em.speed_min = profile.speed_min * speed_scale;
    const float scaled_max = profile.speed_max * speed_scale;
    em.speed_max = scaled_max > em.speed_min ? scaled_max : em.speed_min;
    const float two_spread = profile.spread_half_angle_rad * 2.0f;
    em.spread_rad = two_spread < 0.0f ? 0.0f : (two_spread > 6.2831853f ? 6.2831853f : two_spread);
    em.size_px = profile.size_px > 1.0f ? profile.size_px : 1.0f;
    em.color_start_rgba = profile.color_start_rgba;
    em.color_end_rgba = profile.color_end_rgba;
    em.additive = profile.additive;
    em.active = true;
    em.gravity = profile.gravity;
    return em;
}

struct Transform2DPool {
    std::vector<EntityId> entities{};
    std::vector<float> x{};
    std::vector<float> y{};
    std::vector<float> scale_x{};
    std::vector<float> scale_y{};
    std::vector<float> rotation_rad{};
    std::vector<std::uint16_t> z_layer{};
    std::unordered_map<EntityId, std::size_t> index_by_entity{};

    std::size_t size() const noexcept { return entities.size(); }
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<Transform2D> read(EntityId entity) const noexcept;
    void upsert(EntityId entity, const Transform2D& value);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct Velocity2DPool {
    std::vector<EntityId> entities{};
    std::vector<float> vx{};
    std::vector<float> vy{};
    std::vector<float> damping{};
    std::unordered_map<EntityId, std::size_t> index_by_entity{};

    std::size_t size() const noexcept { return entities.size(); }
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<Velocity2D> read(EntityId entity) const noexcept;
    void upsert(EntityId entity, const Velocity2D& value);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct SpriteQuadPool {
    std::vector<EntityId> entities{};
    std::vector<std::uint32_t> sprite_key_hash{};
    std::vector<float> width{};
    std::vector<float> height{};
    std::vector<float> anchor_x{};
    std::vector<float> anchor_y{};
    std::vector<std::uint32_t> tint_rgba{};
    std::vector<std::uint8_t> team_id{};
    std::vector<std::uint8_t> flip_x{};
    std::vector<std::uint8_t> flip_y{};
    std::vector<std::uint8_t> visible{};
    std::unordered_map<EntityId, std::size_t> index_by_entity{};

    std::size_t size() const noexcept { return entities.size(); }
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<SpriteQuad> read(EntityId entity) const noexcept;
    void upsert(EntityId entity, const SpriteQuad& value);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct ParticleEmitter2DPool {
    std::vector<EntityId> entities{};
    std::vector<float> spawn_rate_hz{};
    std::vector<float> burst_remaining{};
    std::vector<float> lifetime_sec{};
    std::vector<float> speed_min{};
    std::vector<float> speed_max{};
    std::vector<float> spread_rad{};
    std::vector<float> size_px{};
    std::vector<std::uint32_t> color_start_rgba{};
    std::vector<std::uint32_t> color_end_rgba{};
    std::vector<std::uint8_t> additive{};
    std::vector<std::uint8_t> active{};
    std::vector<float> gravity{};

    std::size_t size() const noexcept { return entities.size(); }
    void reserve(std::size_t cap);
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<ParticleEmitter2D> read(EntityId entity) const noexcept;
    void upsert(EntityId entity, const ParticleEmitter2D& value);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct PointLight2DPool {
    std::vector<EntityId> entities{};
    std::vector<float> offset_x{};
    std::vector<float> offset_y{};
    std::vector<float> radius{};
    std::vector<float> intensity{};
    std::vector<float> r{};
    std::vector<float> g{};
    std::vector<float> b{};
    std::vector<std::uint8_t> active{};
    std::vector<std::uint8_t> attached_player_id{};
    std::uint64_t eviction_count = 0u;

    std::size_t size() const noexcept { return entities.size(); }
    void reserve(std::size_t cap);
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<PointLight2D> read(EntityId entity) const noexcept;
    bool upsert(EntityId entity, const PointLight2D& value, std::size_t max_capacity = kMaxPointLights);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct SpotLight2DPool {
    std::vector<EntityId> entities{};
    std::vector<float> offset_x{};
    std::vector<float> offset_y{};
    std::vector<float> direction_rad{};
    std::vector<float> cone_half_angle_rad{};
    std::vector<float> softness{};
    std::vector<float> range{};
    std::vector<float> intensity{};
    std::vector<float> r{};
    std::vector<float> g{};
    std::vector<float> b{};
    std::vector<std::uint8_t> active{};
    std::vector<std::uint8_t> attached_player_id{};
    std::uint64_t eviction_count = 0u;

    std::size_t size() const noexcept { return entities.size(); }
    void reserve(std::size_t cap);
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<SpotLight2D> read(EntityId entity) const noexcept;
    bool upsert(EntityId entity, const SpotLight2D& value, std::size_t max_capacity = kMaxSpotLights);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct EnvironmentLightingPool {
    std::vector<EntityId> entities{};
    std::vector<float> ambient_r{};
    std::vector<float> ambient_g{};
    std::vector<float> ambient_b{};
    std::vector<float> ambient_intensity{};
    std::vector<float> flash_alpha{};
    std::vector<float> flash_r{};
    std::vector<float> flash_g{};
    std::vector<float> flash_b{};
    std::vector<float> vignette_boost{};
    std::vector<float> desaturate{};
    std::vector<float> chromatic_pulse{};
    std::vector<float> contrast_boost{};
    std::unordered_map<EntityId, std::size_t> index_by_entity{};

    std::size_t size() const noexcept { return entities.size(); }
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<EnvironmentLightingState> read(EntityId entity) const noexcept;
    void upsert(EntityId entity, const EnvironmentLightingState& value);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct CameraImpulsePool {
    std::vector<EntityId> entities{};
    std::vector<float> shake_x{};
    std::vector<float> shake_y{};
    std::vector<float> trauma{};
    std::vector<float> decay_per_sec{};
    std::vector<float> zoom_bias{};
    std::unordered_map<EntityId, std::size_t> index_by_entity{};

    std::size_t size() const noexcept { return entities.size(); }
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<CameraImpulse> read(EntityId entity) const noexcept;
    void upsert(EntityId entity, const CameraImpulse& value);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct BossMomentAuraPool {
    std::vector<EntityId> entities{};
    std::vector<std::uint8_t> active{};
    std::vector<std::uint8_t> actor_id{};
    std::vector<std::uint8_t> tier{};
    std::vector<float> intensity{};
    std::vector<float> pulse_hz{};
    std::vector<float> phase_sec{};
    std::vector<float> radius{};
    std::vector<std::uint32_t> primary_rgba{};
    std::vector<std::uint32_t> secondary_rgba{};
    std::vector<std::uint8_t> attached_player_id{};
    std::uint64_t eviction_count = 0u;

    std::size_t size() const noexcept { return entities.size(); }
    void reserve(std::size_t cap);
    bool contains(EntityId entity) const noexcept;
    std::optional<std::size_t> find_index(EntityId entity) const noexcept;
    std::optional<BossMomentAura> read(EntityId entity) const noexcept;
    bool upsert(EntityId entity, const BossMomentAura& value, std::size_t max_capacity = kMaxActiveBossMomentAuras);
    bool remove(EntityId entity) noexcept;
    void clear() noexcept;
};

struct ParticlePoolSoA {
    std::vector<float> x{};
    std::vector<float> y{};
    std::vector<float> vx{};
    std::vector<float> vy{};
    std::vector<float> age_sec{};
    std::vector<float> lifetime_sec{};
    std::vector<float> size_px{};
    std::vector<std::uint32_t> color_start_rgba{};
    std::vector<std::uint32_t> color_end_rgba{};
    std::vector<std::uint8_t> additive{};
    std::vector<float> gravity{};

    std::size_t size() const noexcept { return x.size(); }
    std::size_t capacity() const noexcept { return x.capacity(); }
    void reserve(std::size_t cap);
    void clear() noexcept;
};

struct ShockwaveRingPoolSoA {
    std::vector<float> x{};
    std::vector<float> y{};
    std::vector<float> radius_start{};
    std::vector<float> radius_end{};
    std::vector<float> age_sec{};
    std::vector<float> lifetime_sec{};
    std::vector<float> thickness_px{};
    std::vector<std::uint32_t> color_rgba{};
    std::vector<std::uint8_t> additive{};

    std::size_t size() const noexcept { return x.size(); }
    std::size_t capacity() const noexcept { return x.capacity(); }
    void reserve(std::size_t cap);
    void clear() noexcept;
};

struct PresentationEcsBudgetMetrics {
    std::size_t particle_count = 0u;
    std::size_t particle_capacity = 0u;
    std::size_t shockwave_ring_count = 0u;
    std::size_t shockwave_ring_capacity = 0u;
    std::size_t spot_light_count = 0u;
    std::size_t point_light_count = 0u;
    std::size_t peak_lights = 0u;
    std::size_t peak_particles = 0u;
    std::size_t peak_shockwaves = 0u;
    std::size_t peak_auras = 0u;
    std::uint64_t total_events_dispatched = 0u;
    std::uint64_t pool_eviction_count = 0u;
};

struct PresentationEcsEntitySummary {
    std::size_t transform_count = 0u;
    std::size_t particle_count = 0u;
    std::size_t shockwave_ring_count = 0u;
    std::size_t total_auras = 0u;
    std::size_t active_auras = 0u;
    std::size_t total_emitters = 0u;
    std::size_t active_emitters = 0u;
    std::size_t player_attached_emitters = 0u;
    std::size_t unbound_emitters = 0u;
    std::uint32_t active_emitter_player_mask = 0u;
    std::size_t active_point_lights = 0u;
    std::size_t active_spot_lights = 0u;
    float particle_occupancy_pct = 0.0f;
    float shockwave_occupancy_pct = 0.0f;
    float aura_occupancy_pct = 0.0f;
    float point_light_occupancy_pct = 0.0f;
    float spot_light_occupancy_pct = 0.0f;
    RenderLayerMask render_layers{};
    ShaderUniformTuning shader_tuning{};
    ShaderUniformMorphSummary shader_morph{};
    AmbientLightRigPreset ambient_rig{};
    RenderPerspectiveCameraSpec hd2d_camera{};
    Hd2dCameraMorphSummary hd2d_camera_morph{};
    std::uint64_t fx_scene_digest = 0u;
    float camera_zoom = 1.0f;
    Hd2dCameraPresetId hd2d_camera_preset = Hd2dCameraPresetId::classic_flat;
    std::uint8_t weather_preset_id = 0u;
    bool custom_glsl_active = false;
    bool hd2d_camera_preset_custom = false;
    float sprite_rim_intensity = 0.0f;
};

struct PresentationPoolCaps {
    std::size_t point_lights = kMaxPointLights;
    std::size_t spot_lights = kMaxSpotLights;
    std::size_t particles = kMaxActivePresentationParticles;
    std::size_t shockwaves = kMaxActiveShockwaveRings;
    std::size_t auras = kMaxActiveBossMomentAuras;
    std::size_t emitters = kMaxParticleEmitterProfiles;
    std::size_t lighting_keyframes = kMaxLightingKeyframes;
};

// Strictly read-only consumer of Classic simulation states/events.
// Never mutates MatchRuntimeState or gameplay rules.
class PresentationEcsWorld {
public:
    PresentationEcsWorld();

    void reset() noexcept;

    void sync_from_simulation(
        const MatchRuntimeState& state,
        const std::vector<MatchEvent>& events,
        float dt_sec,
        bool allow_rebirth_fx);

    void sync_from_step_result(
        const MatchStepResult& result,
        float dt_sec,
        bool allow_rebirth_fx);

    void apply_sim_presentation_events(
        const SimPresentationEvent* events,
        std::size_t count,
        bool allow_rebirth_fx);

    void step_presentation(float dt_sec);

    void spawn_particle_burst(
        float origin_x,
        float origin_y,
        std::uint32_t count,
        const ParticleEmitter2D& spec);

    void spawn_particle_profile_burst(
        float origin_x,
        float origin_y,
        const ParticleEmitterProfile& profile,
        bool allow_rebirth_fx,
        float intensity = 1.0f);

    void spawn_shockwave_ring(
        float origin_x,
        float origin_y,
        float radius_start,
        float radius_end,
        float lifetime_sec,
        std::uint32_t color_rgba,
        float thickness_px = 1.5f,
        bool additive = true);

    bool apply_weather_effect(
        StadiumWeatherKind kind,
        float intensity,
        bool allow_rebirth_fx);

    const StadiumWeatherState& weather_state() const noexcept { return weather_; }
    const WeatherCrossFadeState& weather_cross_fade() const noexcept { return weather_cross_fade_; }
    float weather_blend_pct() const noexcept;
    void cancel_weather_cross_fade() noexcept { weather_cross_fade_.active = false; }
    const AmbientLightRigPreset& ambient_light_rig() const noexcept { return active_ambient_rig_; }
    void set_ambient_light_rig(
        AmbientLightRigPresetId id,
        bool allow_rebirth_fx,
        bool apply_environment = true) noexcept;
    void apply_environment_lighting(
        const EnvironmentLightingState& env,
        bool has_ambient_rig,
        AmbientLightRigPresetId rig_id,
        std::uint32_t morph_frames,
        bool allow_rebirth_fx) noexcept;
    void reset_ambient_light_rig() noexcept {
        active_ambient_rig_ = make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight);
        start_ambient_rig_ = active_ambient_rig_;
        target_ambient_rig_ = active_ambient_rig_;
        env_morph_ = EnvironmentLightingMorphState{};
    }

    void set_lighting_schedule(const LightingSchedule& schedule, bool allow_rebirth_fx) noexcept;
    const LightingSchedule& lighting_schedule() const noexcept { return lighting_schedule_; }
    void apply_lighting_schedule_progress(float progress_pct, bool allow_rebirth_fx) noexcept;
    float last_lighting_schedule_progress_pct() const noexcept { return last_lighting_schedule_progress_pct_; }

    void set_particle_emitter_profiles(
        const ParticleEmitterProfileTable& table,
        bool allow_rebirth_fx) noexcept;
    const ParticleEmitterProfileTable& particle_emitter_profiles() const noexcept {
        return particle_emitter_profiles_;
    }

    void set_camera_override(float zoom, float pan_x, float pan_y, bool allow_rebirth_fx) noexcept;
    void clear_camera_override() noexcept;
    const CameraDirectorOverride& camera_override() const noexcept { return camera_override_; }
    void set_hd2d_camera(const RenderPerspectiveCameraSpec& spec, bool allow_rebirth_fx) noexcept;
    void set_hd2d_camera(
        const RenderPerspectiveCameraSpec& spec,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames) noexcept;
    void set_hd2d_camera_preset(
        Hd2dCameraPresetId preset_id,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames = 0u) noexcept;
    void set_hd2d_look_bundle_preset(
        Hd2dLookBundlePresetId preset_id,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames = 0u) noexcept;
    std::size_t active_hd2d_shadow_count() const noexcept;
    void reset_hd2d_camera() noexcept {
        hd2d_camera_ = RenderPerspectiveCameraSpec{};
        hd2d_camera_preset_ = Hd2dCameraPresetId::classic_flat;
        hd2d_camera_preset_custom_ = false;
        reset_camera_track();
        hd2d_camera_morph_.morph_camera = false;
        hd2d_camera_morph_.start_camera = PackedHd2dCameraSpec{};
        hd2d_camera_morph_.target_camera = PackedHd2dCameraSpec{};
        if (!hd2d_camera_morph_.morph_rim &&
            !hd2d_camera_morph_.morph_dof_bloom &&
            !hd2d_camera_morph_.morph_color_grade) {
            hd2d_camera_morph_ = Hd2dCameraMorphState{};
        }
    }
    void set_sprite_rim(const RenderSpriteRimSpec& spec, bool allow_rebirth_fx) noexcept;
    void set_sprite_rim(
        const RenderSpriteRimSpec& spec,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames) noexcept;
    void set_dof_bloom(const RenderDofBloomSpec& spec, bool allow_rebirth_fx) noexcept;
    void set_dof_bloom(
        const RenderDofBloomSpec& spec,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames) noexcept;
    void set_color_grade(const RenderColorGradeSpec& spec, bool allow_rebirth_fx) noexcept;
    void set_color_grade(
        const RenderColorGradeSpec& spec,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames) noexcept;
    void set_atmosphere(const RenderAtmosphereSpec& spec, bool allow_rebirth_fx) noexcept;
    void set_atmosphere(
        const RenderAtmosphereSpec& spec,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames) noexcept;
    void set_hd2d_camera_and_sprite_rim(
        const RenderPerspectiveCameraSpec* opt_camera,
        const RenderSpriteRimSpec* opt_rim,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames = 0u,
        const RenderDofBloomSpec* opt_dof_bloom = nullptr,
        const RenderColorGradeSpec* opt_color_grade = nullptr,
        const RenderAtmosphereSpec* opt_atmosphere = nullptr) noexcept;
    void reset_sprite_rim() noexcept {
        sprite_rim_ = RenderSpriteRimSpec{};
        hd2d_camera_morph_.morph_rim = false;
        hd2d_camera_morph_.start_rim = PackedSpriteRimMorphSpec{};
        hd2d_camera_morph_.target_rim = PackedSpriteRimMorphSpec{};
        if (!hd2d_camera_morph_.morph_camera &&
            !hd2d_camera_morph_.morph_dof_bloom &&
            !hd2d_camera_morph_.morph_color_grade) {
            hd2d_camera_morph_ = Hd2dCameraMorphState{};
        }
    }
    void reset_dof_bloom() noexcept {
        dof_bloom_ = RenderDofBloomSpec{};
        hd2d_camera_morph_.morph_dof_bloom = false;
        hd2d_camera_morph_.start_dof_bloom = PackedDofBloomSpec{};
        hd2d_camera_morph_.target_dof_bloom = PackedDofBloomSpec{};
        if (!hd2d_camera_morph_.morph_camera &&
            !hd2d_camera_morph_.morph_rim &&
            !hd2d_camera_morph_.morph_color_grade) {
            hd2d_camera_morph_ = Hd2dCameraMorphState{};
        }
    }
    void reset_color_grade() noexcept {
        color_grade_ = RenderColorGradeSpec{};
        hd2d_camera_morph_.morph_color_grade = false;
        hd2d_camera_morph_.start_color_grade = PackedColorGradeSpec{};
        hd2d_camera_morph_.target_color_grade = PackedColorGradeSpec{};
        if (!hd2d_camera_morph_.morph_camera &&
            !hd2d_camera_morph_.morph_rim &&
            !hd2d_camera_morph_.morph_dof_bloom) {
            hd2d_camera_morph_ = Hd2dCameraMorphState{};
        }
    }
    void reset_atmosphere() noexcept {
        atmosphere_ = RenderAtmosphereSpec{};
        atmosphere_morph_ = Hd2dAtmosphereMorphState{};
    }
    void set_camera_track(
        const RenderCameraTrackSpec& spec,
        bool allow_rebirth_fx,
        std::uint32_t initial_frame = 0u) noexcept;
    void set_camera_track_beat(
        Hd2dCameraTrackBeatId beat_id,
        bool allow_rebirth_fx,
        bool loop = false,
        std::uint32_t initial_frame = 0u) noexcept;
    bool trigger_boss_camera_track_beat(
        Hd2dCameraTrackBeatId beat_id,
        bool allow_rebirth_fx,
        std::int16_t priority = 0,
        std::uint16_t blend_frames = 0u,
        bool loop = false,
        std::string_view rule_id = {}) noexcept;
    void seek_camera_track_frame(
        std::uint32_t frame,
        bool allow_rebirth_fx = true) noexcept;
    void restore_camera_track_state(
        const RenderCameraTrackSpec& spec,
        const Hd2dCameraTrackPlayer& player,
        bool allow_rebirth_fx = true) noexcept {
        if (!allow_rebirth_fx) {
            return;
        }
        camera_track_ = sanitize_render_camera_track(spec);
        camera_track_player_ = player;
    }
    void reset_camera_track() noexcept {
        camera_track_ = RenderCameraTrackSpec{};
        camera_track_player_ = Hd2dCameraTrackPlayer{};
    }
    const RenderCameraTrackSpec& camera_track() const noexcept { return camera_track_; }
    const Hd2dCameraTrackPlayer& camera_track_player() const noexcept { return camera_track_player_; }
    const RenderSpriteRimSpec& sprite_rim() const noexcept { return sprite_rim_; }
    const RenderDofBloomSpec& dof_bloom() const noexcept { return dof_bloom_; }
    const RenderColorGradeSpec& color_grade() const noexcept { return color_grade_; }
    const RenderAtmosphereSpec& atmosphere() const noexcept { return atmosphere_; }
    const Hd2dAtmosphereMorphState& atmosphere_morph() const noexcept { return atmosphere_morph_; }
    const RenderPerspectiveCameraSpec& hd2d_camera() const noexcept { return hd2d_camera_; }
    const Hd2dCameraMorphState& hd2d_camera_morph() const noexcept { return hd2d_camera_morph_; }
    Hd2dCameraMorphSummary hd2d_camera_morph_summary() const noexcept;
    Hd2dCameraPresetId hd2d_camera_preset() const noexcept { return hd2d_camera_preset_; }
    bool hd2d_camera_preset_is_custom() const noexcept { return hd2d_camera_preset_custom_; }
    std::string_view hd2d_camera_preset_label() const noexcept {
        return hd2d_camera_preset_custom_
            ? std::string_view("custom")
            : hd2d_camera_preset_name(hd2d_camera_preset_);
    }
    void set_look_bundle_name(std::string_view name, bool allow_rebirth_fx) noexcept {
        if (!allow_rebirth_fx) {
            return;
        }
        custom_look_bundle_name_.fill('\0');
        if (!name.empty()) {
            const std::size_t n = (name.size() < custom_look_bundle_name_.size())
                ? name.size()
                : (custom_look_bundle_name_.size() - 1u);
            for (std::size_t i = 0u; i < n; ++i) {
                custom_look_bundle_name_[i] = name[i];
            }
        }
    }
    std::string_view effective_look_bundle_name() const noexcept {
        return custom_look_bundle_name_[0] != '\0'
            ? std::string_view(custom_look_bundle_name_.data())
            : hd2d_camera_preset_label();
    }
    void set_render_layers(const RenderLayerMask& mask, bool allow_rebirth_fx) noexcept;
    void reset_render_layers() noexcept { render_layers_ = RenderLayerMask{}; }
    void reset_goalpost_sweep() noexcept {
        goalpost_sweep_remaining_sec_ = 0.0f;
        goalpost_sweep_phase_sec_ = 0.0f;
    }
    const RenderLayerMask& render_layers() const noexcept { return render_layers_; }
    float tension_scalar() const noexcept { return tension_scalar_; }

    void trigger_goalpost_celebration(
        float canvas_x,
        SimTeamSide team_side,
        float intensity,
        bool allow_rebirth_fx);

    bool trigger_audio_cutin_pulse(
        float intensity,
        SimTeamSide team_side,
        float player_x,
        float player_y,
        bool allow_rebirth_fx = true) noexcept;

    EnvironmentLightingState active_environment_lighting() const noexcept;
    CameraImpulse active_camera_impulse() const noexcept;
    float camera_shake_x() const noexcept;
    float camera_shake_y() const noexcept;
    float camera_zoom_bias() const noexcept;
    float camera_pan_x() const noexcept;
    float camera_pan_y() const noexcept;
    bool has_camera_override() const noexcept { return camera_override_.active; }

    const Transform2DPool& transforms() const noexcept { return transforms_; }
    Transform2DPool& transforms() noexcept { return transforms_; }

    const Velocity2DPool& velocities() const noexcept { return velocities_; }
    Velocity2DPool& velocities() noexcept { return velocities_; }

    const SpriteQuadPool& sprites() const noexcept { return sprites_; }
    SpriteQuadPool& sprites() noexcept { return sprites_; }

    const ParticleEmitter2DPool& emitters() const noexcept { return emitters_; }
    ParticleEmitter2DPool& emitters() noexcept { return emitters_; }

    const PointLight2DPool& point_lights() const noexcept { return point_lights_; }
    PointLight2DPool& point_lights() noexcept { return point_lights_; }

    const SpotLight2DPool& spot_lights() const noexcept { return spot_lights_; }
    SpotLight2DPool& spot_lights() noexcept { return spot_lights_; }

    const EnvironmentLightingPool& environment_lights() const noexcept { return environment_lights_; }
    EnvironmentLightingPool& environment_lights() noexcept { return environment_lights_; }

    const CameraImpulsePool& camera_impulses() const noexcept { return camera_impulses_; }
    CameraImpulsePool& camera_impulses() noexcept { return camera_impulses_; }

    const BossMomentAuraPool& boss_auras() const noexcept { return boss_auras_; }
    BossMomentAuraPool& boss_auras() noexcept { return boss_auras_; }

    const ParticlePoolSoA& particles() const noexcept { return particles_; }
    ParticlePoolSoA& particles() noexcept { return particles_; }

    const ShockwaveRingPoolSoA& shockwave_rings() const noexcept { return shockwave_rings_; }
    ShockwaveRingPoolSoA& shockwave_rings() noexcept { return shockwave_rings_; }

    std::uint64_t sync_count() const noexcept { return sync_count_; }
    PresentationEcsBudgetMetrics budget_metrics() const noexcept;
    PresentationEcsEntitySummary entity_summary(
        std::string_view custom_shader_id = {},
        std::uint64_t custom_shader_hash = 0u) const noexcept;
    static PresentationPoolCaps pool_caps() noexcept;
    void update_peak_counters() noexcept;
    void add_dispatched_events(std::uint64_t count) noexcept { total_events_dispatched_ += count; }
    void reset_peak_counters() noexcept;
    std::uint64_t particle_eviction_count() const noexcept { return particle_eviction_count_; }
    std::uint64_t shockwave_eviction_count() const noexcept { return shockwave_eviction_count_; }
    std::uint64_t light_eviction_count() const noexcept {
        return point_lights_.eviction_count + spot_lights_.eviction_count;
    }
    std::uint64_t aura_eviction_count() const noexcept { return boss_auras_.eviction_count; }
    std::uint64_t pool_eviction_count() const noexcept { return budget_metrics().pool_eviction_count; }
    void set_shader_tuning(const ShaderUniformTuning& tuning, bool allow_rebirth_fx) noexcept;
    void set_shader_tuning(
        const ShaderUniformTuning& tuning,
        bool allow_rebirth_fx,
        std::uint32_t morph_frames) noexcept;
    void reset_shader_tuning() noexcept {
        shader_tuning_ = ShaderUniformTuning{};
        shader_morph_ = ShaderUniformMorphState{};
    }
    const ShaderUniformTuning& shader_tuning() const noexcept { return shader_tuning_; }
    const ShaderUniformMorphState& shader_morph() const noexcept { return shader_morph_; }
    ShaderUniformMorphSummary shader_morph_summary() const noexcept;
    static std::uint64_t baseline_fx_scene_digest() noexcept;
    std::uint64_t compute_fx_scene_digest(
        std::string_view custom_shader_id = {},
        std::uint64_t custom_shader_hash = 0u) const noexcept;

private:
    void apply_camera_track_at_frame(
        std::uint32_t raw_frame,
        std::uint32_t next_elapsed) noexcept;
    void append_particle_bounded(
        float x,
        float y,
        float vx,
        float vy,
        float lifetime_sec,
        float size_px,
        std::uint32_t color_start_rgba,
        std::uint32_t color_end_rgba,
        bool additive,
        float gravity) noexcept;

    std::uint32_t next_visual_rand() noexcept;
    float next_unit_float() noexcept;

    Transform2DPool transforms_{};
    Velocity2DPool velocities_{};
    SpriteQuadPool sprites_{};
    ParticleEmitter2DPool emitters_{};
    PointLight2DPool point_lights_{};
    SpotLight2DPool spot_lights_{};
    EnvironmentLightingPool environment_lights_{};
    CameraImpulsePool camera_impulses_{};
    BossMomentAuraPool boss_auras_{};
    ParticlePoolSoA particles_{};
    ShockwaveRingPoolSoA shockwave_rings_{};
    StadiumWeatherState weather_{};
    WeatherCrossFadeState weather_cross_fade_{};
    LightingSchedule lighting_schedule_{};
    ParticleEmitterProfileTable particle_emitter_profiles_{};
    CameraDirectorOverride camera_override_{};
    RenderPerspectiveCameraSpec hd2d_camera_{};
    Hd2dCameraMorphState hd2d_camera_morph_{};
    Hd2dCameraPresetId hd2d_camera_preset_ = Hd2dCameraPresetId::classic_flat;
    bool hd2d_camera_preset_custom_ = false;
    RenderSpriteRimSpec sprite_rim_{};
    RenderDofBloomSpec dof_bloom_{};
    RenderColorGradeSpec color_grade_{};
    RenderAtmosphereSpec atmosphere_{};
    Hd2dAtmosphereMorphState atmosphere_morph_{};
    RenderCameraTrackSpec camera_track_{};
    Hd2dCameraTrackPlayer camera_track_player_{};
    std::array<char, 48> custom_look_bundle_name_{};
    RenderLayerMask render_layers_{};
    ShaderUniformTuning shader_tuning_{};
    ShaderUniformMorphState shader_morph_{};
    AmbientLightRigPreset active_ambient_rig_{};
    AmbientLightRigPreset start_ambient_rig_{};
    AmbientLightRigPreset target_ambient_rig_{};
    EnvironmentLightingMorphState env_morph_{};
    float last_lighting_schedule_progress_pct_ = 0.0f;
    float goalpost_sweep_remaining_sec_ = 0.0f;
    float goalpost_sweep_phase_sec_ = 0.0f;
    float goalpost_sweep_base_dir_left_ = 1.5707963f;
    float goalpost_sweep_base_dir_right_ = -1.5707963f;
    float tension_scalar_ = 1.0f;
    std::array<float, 4u> base_floodlight_intensities_{0.85f, 0.85f, 1.15f, 1.15f};
    std::uint32_t visual_rng_state_ = 0x9E3779B9u;
    std::uint64_t sync_count_ = 0u;
    std::size_t peak_lights_ = 0u;
    std::size_t peak_particles_ = 0u;
    std::size_t peak_shockwaves_ = 0u;
    std::size_t peak_auras_ = 0u;
    std::uint64_t total_events_dispatched_ = 0u;
    std::uint64_t particle_eviction_count_ = 0u;
    std::uint64_t shockwave_eviction_count_ = 0u;
    std::optional<MatchPassStage> prev_pass_stage_{};
    std::optional<FieldSessionPhase> prev_phase_{};
    std::uint8_t prev_ball_owner_ = 0u;
};

static_assert(std::is_trivially_copyable<Transform2D>::value && sizeof(Transform2D) <= 32u,
    "Transform2D must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<PointLight2D>::value && sizeof(PointLight2D) <= 48u,
    "PointLight2D must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<SpotLight2D>::value && sizeof(SpotLight2D) <= 64u,
    "SpotLight2D must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<RenderLayerMask>::value && sizeof(RenderLayerMask) <= 8u,
    "RenderLayerMask must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<ShaderUniformTuning>::value && sizeof(ShaderUniformTuning) <= 16u,
    "ShaderUniformTuning must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<ShaderUniformMorphState>::value && sizeof(ShaderUniformMorphState) <= 48u,
    "ShaderUniformMorphState must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<ShaderUniformMorphSummary>::value && sizeof(ShaderUniformMorphSummary) <= 16u,
    "ShaderUniformMorphSummary must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<AmbientLightRigPreset>::value && sizeof(AmbientLightRigPreset) <= 48u,
    "AmbientLightRigPreset must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<EnvironmentLightingMorphState>::value && sizeof(EnvironmentLightingMorphState) <= 192u,
    "EnvironmentLightingMorphState must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<PresentationPoolCaps>::value && sizeof(PresentationPoolCaps) <= 64u,
    "PresentationPoolCaps must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<PresentationEcsBudgetMetrics>::value && sizeof(PresentationEcsBudgetMetrics) <= 96u,
    "PresentationEcsBudgetMetrics must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<PresentationEcsEntitySummary>::value && sizeof(PresentationEcsEntitySummary) <= 256u,
    "PresentationEcsEntitySummary must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<CameraImpulse>::value && sizeof(CameraImpulse) <= 32u,
    "CameraImpulse must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<WeatherCrossFadeState>::value && sizeof(WeatherCrossFadeState) <= 128u,
    "WeatherCrossFadeState must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<LightingSchedule>::value && sizeof(LightingSchedule) <= 256u,
    "LightingSchedule must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<RenderPerspectiveCameraSpec>::value &&
                  sizeof(RenderPerspectiveCameraSpec) <= 48u,
    "RenderPerspectiveCameraSpec must remain trivially copyable and <= 48B");
static_assert(std::is_trivially_copyable<Hd2dCameraMorphState>::value &&
                  sizeof(Hd2dCameraMorphState) <= 128u,
    "Hd2dCameraMorphState must remain trivially copyable and <= 128B");
static_assert(std::is_trivially_copyable<Hd2dCameraMorphSummary>::value &&
                  sizeof(Hd2dCameraMorphSummary) <= 16u,
    "Hd2dCameraMorphSummary must remain trivially copyable and <= 16B");
static_assert(std::is_trivially_copyable<Hd2dCameraPresetId>::value &&
                  sizeof(Hd2dCameraPresetId) <= 1u,
    "Hd2dCameraPresetId must remain a 1-byte trivially copyable enum");
static_assert(std::is_trivially_copyable<RenderSpriteRimSpec>::value &&
                  sizeof(RenderSpriteRimSpec) <= 24u,
    "RenderSpriteRimSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<PackedSpriteRimSpec>::value &&
                  sizeof(PackedSpriteRimSpec) <= 20u,
    "PackedSpriteRimSpec must remain trivially copyable and <= 20B");
static_assert(std::is_trivially_copyable<RenderDofBloomSpec>::value &&
                  sizeof(RenderDofBloomSpec) <= 24u,
    "RenderDofBloomSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<PackedDofBloomSpec>::value &&
                  sizeof(PackedDofBloomSpec) <= 8u,
    "PackedDofBloomSpec must remain trivially copyable and <= 8B");
static_assert(std::is_trivially_copyable<RenderColorGradeSpec>::value &&
                  sizeof(RenderColorGradeSpec) <= 24u,
    "RenderColorGradeSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<PackedColorGradeSpec>::value &&
                  sizeof(PackedColorGradeSpec) <= 12u,
    "PackedColorGradeSpec must remain trivially copyable and <= 12B");
static_assert(std::is_trivially_copyable<RenderAtmosphereSpec>::value &&
                  sizeof(RenderAtmosphereSpec) <= 24u,
    "RenderAtmosphereSpec must remain trivially copyable and <= 24B");
static_assert(std::is_trivially_copyable<PackedAtmosphereSpec>::value &&
                  sizeof(PackedAtmosphereSpec) <= 8u,
    "PackedAtmosphereSpec must remain trivially copyable and <= 8B");
static_assert(std::is_trivially_copyable<Hd2dAtmosphereMorphState>::value &&
                  sizeof(Hd2dAtmosphereMorphState) <= 48u,
    "Hd2dAtmosphereMorphState must remain trivially copyable and <= 48B");
static_assert(std::is_trivially_copyable<RenderCameraTrackKeyframe>::value &&
                  sizeof(RenderCameraTrackKeyframe) <= 32u,
    "RenderCameraTrackKeyframe must remain trivially copyable and <= 32B");
static_assert(std::is_trivially_copyable<RenderCameraTrackSpec>::value &&
                  sizeof(RenderCameraTrackSpec) <= 192u,
    "RenderCameraTrackSpec must remain trivially copyable and <= 192B");
static_assert(std::is_trivially_copyable<Hd2dCameraTrackPlayer>::value &&
                  sizeof(Hd2dCameraTrackPlayer) <= 128u,
    "Hd2dCameraTrackPlayer must remain trivially copyable and <= 128B");

} // namespace captain
