#include "captain/presentation_ecs.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace captain {
namespace {

constexpr std::uint8_t kFieldMotionIds[20] = {
    1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u,
    12u, 13u, 14u, 15u, 16u, 17u, 18u, 19u, 20u, 21u
};

std::size_t select_bounded_pool_victim(
    const std::vector<std::uint8_t>& active,
    const std::vector<float>& intensity) noexcept {
    std::size_t victim = 0u;
    for (std::size_t i = 0u; i < active.size(); ++i) {
        if (active[i] == 0u) {
            return i;
        }
        if (intensity[i] < intensity[victim]) {
            victim = i;
        }
    }
    return victim;
}

struct SimEventFxProfile {
    std::uint32_t particle_count = 0u;
    ParticleEmitter2D emitter{};
    float ring_radius_start = 4.0f;
    float ring_radius_end = 28.0f;
    float ring_lifetime_sec = 0.35f;
    std::uint32_t ring_color_rgba = 0xFFFFFFFFu;
    float ring_thickness_px = 1.5f;
    bool spawn_double_ring = false;
    bool spawn_spotlight = false;
    float light_radius_px = 64.0f;
    float light_intensity = 1.1f;
    float light_r = 1.0f;
    float light_g = 0.9f;
    float light_b = 0.7f;
    float spotlight_half_angle_rad = 0.42f;
    float camera_trauma = 0.15f;
    float camera_zoom_bias = 0.0f;
    float env_flash_alpha = 0.0f;
    float env_vignette_boost = 0.0f;
    float env_chromatic_pulse = 0.0f;
    float env_contrast_boost = 0.0f;
};

SimEventFxProfile fx_profile_for_sim_event(const SimPresentationEvent& ev) noexcept {
    const float scale = std::max(0.5f, ev.intensity);
    SimEventFxProfile p{};
    switch (ev.kind) {
        case SimPresentationEventKind::ball_kick:
            p.particle_count = 10u;
            p.emitter = ParticleEmitter2D{0.0f, 0.0f, 0.28f, 18.0f, 48.0f, 6.2831853f, 2.0f, 0x90F0FFFFu, 0x40A0FF20u, true, true};
            p.ring_radius_start = 4.0f;
            p.ring_radius_end = 22.0f * std::min(1.4f, scale);
            p.ring_lifetime_sec = 0.26f;
            p.ring_color_rgba = 0x80E8FFFFu;
            p.ring_thickness_px = 1.4f;
            p.spawn_spotlight = false;
            p.light_radius_px = 38.0f;
            p.light_intensity = 0.85f;
            p.light_r = 0.55f;
            p.light_g = 0.92f;
            p.light_b = 1.0f;
            p.camera_trauma = 0.12f;
            break;
        case SimPresentationEventKind::special_shot_launch:
            p.particle_count = 28u;
            p.emitter = ParticleEmitter2D{0.0f, 0.0f, 0.48f, 34.0f, 96.0f, 6.2831853f, 2.8f, 0xFFE060FFu, 0xFF502020u, true, true};
            p.ring_radius_start = 6.0f;
            p.ring_radius_end = 52.0f * std::min(1.35f, scale);
            p.ring_lifetime_sec = 0.44f;
            p.ring_color_rgba = 0xFFD040FFu;
            p.ring_thickness_px = 2.2f;
            p.spawn_spotlight = true;
            p.light_radius_px = 92.0f;
            p.light_intensity = 1.45f;
            p.light_r = 1.0f;
            p.light_g = 0.82f;
            p.light_b = 0.32f;
            p.spotlight_half_angle_rad = 0.36f;
            p.camera_trauma = 0.55f;
            p.camera_zoom_bias = 0.04f;
            p.env_flash_alpha = 0.25f;
            p.env_vignette_boost = 0.22f;
            p.env_chromatic_pulse = 0.55f;
            p.env_contrast_boost = 0.35f;
            break;
        case SimPresentationEventKind::goal_scored:
            p.particle_count = 44u;
            p.emitter = ParticleEmitter2D{0.0f, 0.0f, 0.72f, 44.0f, 128.0f, 6.2831853f, 3.0f, 0xFFF480FFu, 0x60D0FF30u, true, true};
            p.ring_radius_start = 8.0f;
            p.ring_radius_end = 88.0f;
            p.ring_lifetime_sec = 0.65f;
            p.ring_color_rgba = 0xFFE860FFu;
            p.ring_thickness_px = 2.6f;
            p.spawn_double_ring = true;
            p.spawn_spotlight = true;
            p.light_radius_px = 136.0f;
            p.light_intensity = 1.85f;
            p.light_r = 1.0f;
            p.light_g = 0.94f;
            p.light_b = 0.58f;
            p.spotlight_half_angle_rad = 0.52f;
            p.camera_trauma = 0.85f;
            p.camera_zoom_bias = 0.08f;
            p.env_flash_alpha = 0.45f;
            p.env_vignette_boost = 0.35f;
            p.env_chromatic_pulse = 0.85f;
            p.env_contrast_boost = 0.55f;
            break;
        case SimPresentationEventKind::keeper_save_or_deflect:
            p.particle_count = 20u;
            p.emitter = ParticleEmitter2D{0.0f, 0.0f, 0.38f, 28.0f, 78.0f, 6.2831853f, 2.4f, 0xE0FFFFFFu, 0x48C8FF28u, true, true};
            p.ring_radius_start = 5.0f;
            p.ring_radius_end = 40.0f;
            p.ring_lifetime_sec = 0.36f;
            p.ring_color_rgba = 0xA8F0FFFFu;
            p.ring_thickness_px = 2.0f;
            p.spawn_spotlight = true;
            p.light_radius_px = 74.0f;
            p.light_intensity = 1.30f;
            p.light_r = 0.72f;
            p.light_g = 0.94f;
            p.light_b = 1.0f;
            p.spotlight_half_angle_rad = 0.45f;
            p.camera_trauma = 0.42f;
            p.env_flash_alpha = 0.18f;
            p.env_chromatic_pulse = 0.35f;
            p.env_contrast_boost = 0.20f;
            break;
        case SimPresentationEventKind::tackle_duel_impact:
            p.particle_count = 16u;
            p.emitter = ParticleEmitter2D{0.0f, 0.0f, 0.34f, 24.0f, 68.0f, 6.2831853f, 2.2f, 0xFFD888FFu, 0xC0704028u, true, true};
            p.ring_radius_start = 4.0f;
            p.ring_radius_end = 30.0f;
            p.ring_lifetime_sec = 0.30f;
            p.ring_color_rgba = 0xFFB858FFu;
            p.ring_thickness_px = 1.8f;
            p.spawn_spotlight = false;
            p.light_radius_px = 52.0f;
            p.light_intensity = 1.05f;
            p.light_r = 1.0f;
            p.light_g = 0.75f;
            p.light_b = 0.42f;
            p.camera_trauma = 0.35f;
            break;
        case SimPresentationEventKind::halftime_or_fulltime_whistle:
            p.particle_count = 14u;
            p.emitter = ParticleEmitter2D{0.0f, 0.0f, 0.60f, 16.0f, 52.0f, 6.2831853f, 2.5f, 0xFFFFFFFFu, 0x90C8FF30u, true, true};
            p.ring_radius_start = 10.0f;
            p.ring_radius_end = 72.0f;
            p.ring_lifetime_sec = 0.58f;
            p.ring_color_rgba = 0xE8F4FFFFu;
            p.ring_thickness_px = 2.0f;
            p.spawn_spotlight = true;
            p.light_radius_px = 110.0f;
            p.light_intensity = 1.25f;
            p.light_r = 0.90f;
            p.light_g = 0.96f;
            p.light_b = 1.0f;
            p.spotlight_half_angle_rad = 0.60f;
            p.camera_trauma = 0.18f;
            p.env_flash_alpha = 0.22f;
            break;
        case SimPresentationEventKind::pk_shot_launch:
            p.particle_count = 22u;
            p.emitter = ParticleEmitter2D{0.0f, 0.0f, 0.44f, 30.0f, 84.0f, 6.2831853f, 2.6f, 0xFF88A0FFu, 0xFFD04030u, true, true};
            p.ring_radius_start = 5.0f;
            p.ring_radius_end = 46.0f;
            p.ring_lifetime_sec = 0.40f;
            p.ring_color_rgba = 0xFF9860FFu;
            p.ring_thickness_px = 2.0f;
            p.spawn_spotlight = true;
            p.light_radius_px = 96.0f;
            p.light_intensity = 1.40f;
            p.light_r = 1.0f;
            p.light_g = 0.78f;
            p.light_b = 0.56f;
            p.spotlight_half_angle_rad = 0.34f;
            p.camera_trauma = 0.48f;
            p.camera_zoom_bias = 0.05f;
            p.env_vignette_boost = 0.28f;
            p.env_chromatic_pulse = 0.40f;
            p.env_contrast_boost = 0.25f;
            break;
        default:
            break;
    }
    return p;
}

template <typename Vec>
void swap_pop(Vec& vec, std::size_t index) noexcept {
    if (index + 1u < vec.size()) {
        vec[index] = std::move(vec.back());
    }
    vec.pop_back();
}

std::uint32_t fnv1a_32_str(const char* text) noexcept {
    std::uint32_t h = 2166136261u;
    for (const char* p = text; *p != '\0'; ++p) {
        h ^= static_cast<std::uint8_t>(*p);
        h *= 16777619u;
    }
    return h;
}

float clamp01(float v) noexcept {
    if (std::isnan(v) || v <= 0.0f) {
        return 0.0f;
    }
    if (v >= 1.0f) {
        return 1.0f;
    }
    return v;
}

float clamp_finite(float v, float lo, float hi, float fallback) noexcept {
    if (!std::isfinite(v)) {
        return fallback;
    }
    return std::clamp(v, lo, hi);
}

LightingKeyframe sanitize_lighting_keyframe(const LightingKeyframe& in) noexcept {
    LightingKeyframe out = in;
    if (out.progress_pct > 100u) {
        out.progress_pct = 100u;
    }
    out.ambient_r = clamp_finite(out.ambient_r, 0.0f, 4.0f, 1.0f);
    out.ambient_g = clamp_finite(out.ambient_g, 0.0f, 4.0f, 1.0f);
    out.ambient_b = clamp_finite(out.ambient_b, 0.0f, 4.0f, 1.0f);
    out.ambient_intensity = clamp_finite(out.ambient_intensity, 0.0f, 4.0f, 1.0f);
    out.floodlight_scalar = clamp_finite(out.floodlight_scalar, 0.0f, 4.0f, 1.0f);
    out.weather_tint_weight = clamp01(out.weather_tint_weight);
    return out;
}

void stable_sort_lighting_keyframes(LightingKeyframe* keyframes, std::size_t count) noexcept {
    // Insertion sort preserves relative order for duplicate progress_pct with strictly 0 heap allocations.
    for (std::size_t i = 1u; i < count; ++i) {
        const LightingKeyframe key = keyframes[i];
        std::size_t j = i;
        while (j > 0u && keyframes[j - 1u].progress_pct > key.progress_pct) {
            keyframes[j] = keyframes[j - 1u];
            --j;
        }
        keyframes[j] = key;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Transform2DPool
// ---------------------------------------------------------------------------

bool Transform2DPool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> Transform2DPool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<Transform2D> Transform2DPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return Transform2D{x[i], y[i], scale_x[i], scale_y[i], rotation_rad[i], z_layer[i]};
}

void Transform2DPool::upsert(EntityId entity, const Transform2D& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        x[i] = value.x;
        y[i] = value.y;
        scale_x[i] = value.scale_x;
        scale_y[i] = value.scale_y;
        rotation_rad[i] = value.rotation_rad;
        z_layer[i] = value.z_layer;
        return;
    }
    const std::size_t i = entities.size();
    entities.push_back(entity);
    x.push_back(value.x);
    y.push_back(value.y);
    scale_x.push_back(value.scale_x);
    scale_y.push_back(value.scale_y);
    rotation_rad.push_back(value.rotation_rad);
    z_layer.push_back(value.z_layer);
    index_by_entity.emplace(entity, i);
}

bool Transform2DPool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
    swap_pop(entities, i);
    swap_pop(x, i);
    swap_pop(y, i);
    swap_pop(scale_x, i);
    swap_pop(scale_y, i);
    swap_pop(rotation_rad, i);
    swap_pop(z_layer, i);
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
    return true;
}

void Transform2DPool::clear() noexcept {
    entities.clear();
    x.clear();
    y.clear();
    scale_x.clear();
    scale_y.clear();
    rotation_rad.clear();
    z_layer.clear();
    index_by_entity.clear();
}

// ---------------------------------------------------------------------------
// Velocity2DPool
// ---------------------------------------------------------------------------

bool Velocity2DPool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> Velocity2DPool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<Velocity2D> Velocity2DPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return Velocity2D{vx[i], vy[i], damping[i]};
}

void Velocity2DPool::upsert(EntityId entity, const Velocity2D& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        vx[i] = value.vx;
        vy[i] = value.vy;
        damping[i] = value.damping;
        return;
    }
    const std::size_t i = entities.size();
    entities.push_back(entity);
    vx.push_back(value.vx);
    vy.push_back(value.vy);
    damping.push_back(value.damping);
    index_by_entity.emplace(entity, i);
}

bool Velocity2DPool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
    swap_pop(entities, i);
    swap_pop(vx, i);
    swap_pop(vy, i);
    swap_pop(damping, i);
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
    return true;
}

void Velocity2DPool::clear() noexcept {
    entities.clear();
    vx.clear();
    vy.clear();
    damping.clear();
    index_by_entity.clear();
}

// ---------------------------------------------------------------------------
// SpriteQuadPool
// ---------------------------------------------------------------------------

bool SpriteQuadPool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> SpriteQuadPool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<SpriteQuad> SpriteQuadPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return SpriteQuad{
        sprite_key_hash[i], width[i], height[i], anchor_x[i], anchor_y[i],
        tint_rgba[i], team_id[i], flip_x[i] != 0u, flip_y[i] != 0u, visible[i] != 0u
    };
}

void SpriteQuadPool::upsert(EntityId entity, const SpriteQuad& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        sprite_key_hash[i] = value.sprite_key_hash;
        width[i] = value.width;
        height[i] = value.height;
        anchor_x[i] = value.anchor_x;
        anchor_y[i] = value.anchor_y;
        tint_rgba[i] = value.tint_rgba;
        team_id[i] = value.team_id;
        flip_x[i] = value.flip_x ? 1u : 0u;
        flip_y[i] = value.flip_y ? 1u : 0u;
        visible[i] = value.visible ? 1u : 0u;
        return;
    }
    const std::size_t i = entities.size();
    entities.push_back(entity);
    sprite_key_hash.push_back(value.sprite_key_hash);
    width.push_back(value.width);
    height.push_back(value.height);
    anchor_x.push_back(value.anchor_x);
    anchor_y.push_back(value.anchor_y);
    tint_rgba.push_back(value.tint_rgba);
    team_id.push_back(value.team_id);
    flip_x.push_back(value.flip_x ? 1u : 0u);
    flip_y.push_back(value.flip_y ? 1u : 0u);
    visible.push_back(value.visible ? 1u : 0u);
    index_by_entity.emplace(entity, i);
}

bool SpriteQuadPool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
    swap_pop(entities, i);
    swap_pop(sprite_key_hash, i);
    swap_pop(width, i);
    swap_pop(height, i);
    swap_pop(anchor_x, i);
    swap_pop(anchor_y, i);
    swap_pop(tint_rgba, i);
    swap_pop(team_id, i);
    swap_pop(flip_x, i);
    swap_pop(flip_y, i);
    swap_pop(visible, i);
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
    return true;
}

void SpriteQuadPool::clear() noexcept {
    entities.clear();
    sprite_key_hash.clear();
    width.clear();
    height.clear();
    anchor_x.clear();
    anchor_y.clear();
    tint_rgba.clear();
    team_id.clear();
    flip_x.clear();
    flip_y.clear();
    visible.clear();
    index_by_entity.clear();
}

// ---------------------------------------------------------------------------
// ParticleEmitter2DPool
// ---------------------------------------------------------------------------

void ParticleEmitter2DPool::reserve(std::size_t cap) {
    entities.reserve(cap);
    spawn_rate_hz.reserve(cap);
    burst_remaining.reserve(cap);
    lifetime_sec.reserve(cap);
    speed_min.reserve(cap);
    speed_max.reserve(cap);
    spread_rad.reserve(cap);
    size_px.reserve(cap);
    color_start_rgba.reserve(cap);
    color_end_rgba.reserve(cap);
    additive.reserve(cap);
    active.reserve(cap);
    gravity.reserve(cap);
}

bool ParticleEmitter2DPool::contains(EntityId entity) const noexcept {
    return find_index(entity).has_value();
}

std::optional<std::size_t> ParticleEmitter2DPool::find_index(EntityId entity) const noexcept {
    for (std::size_t i = 0u; i < entities.size(); ++i) {
        if (entities[i] == entity) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<ParticleEmitter2D> ParticleEmitter2DPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return ParticleEmitter2D{
        spawn_rate_hz[i], burst_remaining[i], lifetime_sec[i], speed_min[i],
        speed_max[i], spread_rad[i], size_px[i], color_start_rgba[i],
        color_end_rgba[i], additive[i] != 0u, active[i] != 0u, gravity[i]
    };
}

void ParticleEmitter2DPool::upsert(EntityId entity, const ParticleEmitter2D& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    if (const auto existing = find_index(entity)) {
        const std::size_t i = *existing;
        spawn_rate_hz[i] = value.spawn_rate_hz;
        burst_remaining[i] = value.burst_remaining;
        lifetime_sec[i] = value.lifetime_sec;
        speed_min[i] = value.speed_min;
        speed_max[i] = value.speed_max;
        spread_rad[i] = value.spread_rad;
        size_px[i] = value.size_px;
        color_start_rgba[i] = value.color_start_rgba;
        color_end_rgba[i] = value.color_end_rgba;
        additive[i] = value.additive ? 1u : 0u;
        active[i] = value.active ? 1u : 0u;
        gravity[i] = value.gravity;
        return;
    }
    entities.push_back(entity);
    spawn_rate_hz.push_back(value.spawn_rate_hz);
    burst_remaining.push_back(value.burst_remaining);
    lifetime_sec.push_back(value.lifetime_sec);
    speed_min.push_back(value.speed_min);
    speed_max.push_back(value.speed_max);
    spread_rad.push_back(value.spread_rad);
    size_px.push_back(value.size_px);
    color_start_rgba.push_back(value.color_start_rgba);
    color_end_rgba.push_back(value.color_end_rgba);
    additive.push_back(value.additive ? 1u : 0u);
    active.push_back(value.active ? 1u : 0u);
    gravity.push_back(value.gravity);
}

bool ParticleEmitter2DPool::remove(EntityId entity) noexcept {
    const auto found = find_index(entity);
    if (!found.has_value()) {
        return false;
    }
    const std::size_t i = *found;
    swap_pop(entities, i);
    swap_pop(spawn_rate_hz, i);
    swap_pop(burst_remaining, i);
    swap_pop(lifetime_sec, i);
    swap_pop(speed_min, i);
    swap_pop(speed_max, i);
    swap_pop(spread_rad, i);
    swap_pop(size_px, i);
    swap_pop(color_start_rgba, i);
    swap_pop(color_end_rgba, i);
    swap_pop(additive, i);
    swap_pop(active, i);
    swap_pop(gravity, i);
    return true;
}

void ParticleEmitter2DPool::clear() noexcept {
    entities.clear();
    spawn_rate_hz.clear();
    burst_remaining.clear();
    lifetime_sec.clear();
    speed_min.clear();
    speed_max.clear();
    spread_rad.clear();
    size_px.clear();
    color_start_rgba.clear();
    color_end_rgba.clear();
    additive.clear();
    active.clear();
    gravity.clear();
}

// ---------------------------------------------------------------------------
// PointLight2DPool
// ---------------------------------------------------------------------------

void PointLight2DPool::reserve(std::size_t cap) {
    entities.reserve(cap);
    offset_x.reserve(cap);
    offset_y.reserve(cap);
    radius.reserve(cap);
    intensity.reserve(cap);
    r.reserve(cap);
    g.reserve(cap);
    b.reserve(cap);
    active.reserve(cap);
    attached_player_id.reserve(cap);
}

bool PointLight2DPool::contains(EntityId entity) const noexcept {
    return find_index(entity).has_value();
}

std::optional<std::size_t> PointLight2DPool::find_index(EntityId entity) const noexcept {
    for (std::size_t i = 0u; i < entities.size(); ++i) {
        if (entities[i] == entity) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<PointLight2D> PointLight2DPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return PointLight2D{
        offset_x[i], offset_y[i], radius[i], intensity[i], r[i], g[i], b[i],
        active[i] != 0u, attached_player_id[i]
    };
}

bool PointLight2DPool::upsert(EntityId entity, const PointLight2D& value, std::size_t max_capacity) {
    if (entity == kInvalidEntityId) {
        return false;
    }
    if (const auto existing = find_index(entity)) {
        const std::size_t i = *existing;
        offset_x[i] = value.offset_x;
        offset_y[i] = value.offset_y;
        radius[i] = value.radius;
        intensity[i] = value.intensity;
        r[i] = value.r;
        g[i] = value.g;
        b[i] = value.b;
        active[i] = value.active ? 1u : 0u;
        attached_player_id[i] = value.attached_player_id;
        return false;
    }
    const std::size_t cap = std::max<std::size_t>(1u, max_capacity);
    if (entities.size() >= cap) {
        const std::size_t victim = select_bounded_pool_victim(active, intensity);
        entities[victim] = entity;
        offset_x[victim] = value.offset_x;
        offset_y[victim] = value.offset_y;
        radius[victim] = value.radius;
        intensity[victim] = value.intensity;
        r[victim] = value.r;
        g[victim] = value.g;
        b[victim] = value.b;
        active[victim] = value.active ? 1u : 0u;
        attached_player_id[victim] = value.attached_player_id;
        ++eviction_count;
        return true;
    }
    entities.push_back(entity);
    offset_x.push_back(value.offset_x);
    offset_y.push_back(value.offset_y);
    radius.push_back(value.radius);
    intensity.push_back(value.intensity);
    r.push_back(value.r);
    g.push_back(value.g);
    b.push_back(value.b);
    active.push_back(value.active ? 1u : 0u);
    attached_player_id.push_back(value.attached_player_id);
    return false;
}

bool PointLight2DPool::remove(EntityId entity) noexcept {
    const auto found = find_index(entity);
    if (!found.has_value()) {
        return false;
    }
    const std::size_t i = *found;
    swap_pop(entities, i);
    swap_pop(offset_x, i);
    swap_pop(offset_y, i);
    swap_pop(radius, i);
    swap_pop(intensity, i);
    swap_pop(r, i);
    swap_pop(g, i);
    swap_pop(b, i);
    swap_pop(active, i);
    swap_pop(attached_player_id, i);
    return true;
}

void PointLight2DPool::clear() noexcept {
    entities.clear();
    offset_x.clear();
    offset_y.clear();
    radius.clear();
    intensity.clear();
    r.clear();
    g.clear();
    b.clear();
    active.clear();
    attached_player_id.clear();
}

// ---------------------------------------------------------------------------
// SpotLight2DPool
// ---------------------------------------------------------------------------

void SpotLight2DPool::reserve(std::size_t cap) {
    entities.reserve(cap);
    offset_x.reserve(cap);
    offset_y.reserve(cap);
    direction_rad.reserve(cap);
    cone_half_angle_rad.reserve(cap);
    softness.reserve(cap);
    range.reserve(cap);
    intensity.reserve(cap);
    r.reserve(cap);
    g.reserve(cap);
    b.reserve(cap);
    active.reserve(cap);
    attached_player_id.reserve(cap);
}

bool SpotLight2DPool::contains(EntityId entity) const noexcept {
    return find_index(entity).has_value();
}

std::optional<std::size_t> SpotLight2DPool::find_index(EntityId entity) const noexcept {
    for (std::size_t i = 0u; i < entities.size(); ++i) {
        if (entities[i] == entity) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<SpotLight2D> SpotLight2DPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return SpotLight2D{
        offset_x[i], offset_y[i], direction_rad[i], cone_half_angle_rad[i],
        softness[i], range[i], intensity[i], r[i], g[i], b[i],
        active[i] != 0u, attached_player_id[i]
    };
}

bool SpotLight2DPool::upsert(EntityId entity, const SpotLight2D& value, std::size_t max_capacity) {
    if (entity == kInvalidEntityId) {
        return false;
    }
    if (const auto existing = find_index(entity)) {
        const std::size_t i = *existing;
        offset_x[i] = value.offset_x;
        offset_y[i] = value.offset_y;
        direction_rad[i] = value.direction_rad;
        cone_half_angle_rad[i] = value.cone_half_angle_rad;
        softness[i] = value.softness;
        range[i] = value.range;
        intensity[i] = value.intensity;
        r[i] = value.r;
        g[i] = value.g;
        b[i] = value.b;
        active[i] = value.active ? 1u : 0u;
        attached_player_id[i] = value.attached_player_id;
        return false;
    }
    const std::size_t cap = std::max<std::size_t>(1u, max_capacity);
    if (entities.size() >= cap) {
        const std::size_t victim = select_bounded_pool_victim(active, intensity);
        entities[victim] = entity;
        offset_x[victim] = value.offset_x;
        offset_y[victim] = value.offset_y;
        direction_rad[victim] = value.direction_rad;
        cone_half_angle_rad[victim] = value.cone_half_angle_rad;
        softness[victim] = value.softness;
        range[victim] = value.range;
        intensity[victim] = value.intensity;
        r[victim] = value.r;
        g[victim] = value.g;
        b[victim] = value.b;
        active[victim] = value.active ? 1u : 0u;
        attached_player_id[victim] = value.attached_player_id;
        ++eviction_count;
        return true;
    }
    entities.push_back(entity);
    offset_x.push_back(value.offset_x);
    offset_y.push_back(value.offset_y);
    direction_rad.push_back(value.direction_rad);
    cone_half_angle_rad.push_back(value.cone_half_angle_rad);
    softness.push_back(value.softness);
    range.push_back(value.range);
    intensity.push_back(value.intensity);
    r.push_back(value.r);
    g.push_back(value.g);
    b.push_back(value.b);
    active.push_back(value.active ? 1u : 0u);
    attached_player_id.push_back(value.attached_player_id);
    return false;
}

bool SpotLight2DPool::remove(EntityId entity) noexcept {
    const auto found = find_index(entity);
    if (!found.has_value()) {
        return false;
    }
    const std::size_t i = *found;
    swap_pop(entities, i);
    swap_pop(offset_x, i);
    swap_pop(offset_y, i);
    swap_pop(direction_rad, i);
    swap_pop(cone_half_angle_rad, i);
    swap_pop(softness, i);
    swap_pop(range, i);
    swap_pop(intensity, i);
    swap_pop(r, i);
    swap_pop(g, i);
    swap_pop(b, i);
    swap_pop(active, i);
    swap_pop(attached_player_id, i);
    return true;
}

void SpotLight2DPool::clear() noexcept {
    entities.clear();
    offset_x.clear();
    offset_y.clear();
    direction_rad.clear();
    cone_half_angle_rad.clear();
    softness.clear();
    range.clear();
    intensity.clear();
    r.clear();
    g.clear();
    b.clear();
    active.clear();
    attached_player_id.clear();
}

bool parse_stadium_weather_kind(std::string_view name, StadiumWeatherKind& out_kind) noexcept {
    if (name == "clear") {
        out_kind = StadiumWeatherKind::clear;
        return true;
    }
    if (name == "stadium_rain") {
        out_kind = StadiumWeatherKind::stadium_rain;
        return true;
    }
    if (name == "dusk_floodlights") {
        out_kind = StadiumWeatherKind::dusk_floodlights;
        return true;
    }
    if (name == "golden_overdrive") {
        out_kind = StadiumWeatherKind::golden_overdrive;
        return true;
    }
    if (name == "stadium_snow") {
        out_kind = StadiumWeatherKind::stadium_snow;
        return true;
    }
    if (name == "dusk_sunset") {
        out_kind = StadiumWeatherKind::dusk_sunset;
        return true;
    }
    if (name == "night_championship") {
        out_kind = StadiumWeatherKind::night_championship;
        return true;
    }
    if (name == "fog_derby") {
        out_kind = StadiumWeatherKind::fog_derby;
        return true;
    }
    return false;
}

std::string_view stadium_weather_kind_name(StadiumWeatherKind kind) noexcept {
    switch (kind) {
        case StadiumWeatherKind::clear: return "clear";
        case StadiumWeatherKind::stadium_rain: return "stadium_rain";
        case StadiumWeatherKind::dusk_floodlights: return "dusk_floodlights";
        case StadiumWeatherKind::golden_overdrive: return "golden_overdrive";
        case StadiumWeatherKind::stadium_snow: return "stadium_snow";
        case StadiumWeatherKind::dusk_sunset: return "dusk_sunset";
        case StadiumWeatherKind::night_championship: return "night_championship";
        case StadiumWeatherKind::fog_derby: return "fog_derby";
    }
    return "clear";
}

std::string_view ambient_light_rig_preset_name(AmbientLightRigPresetId id) noexcept {
    switch (id) {
        case AmbientLightRigPresetId::daylight: return "daylight";
        case AmbientLightRigPresetId::floodlight_night: return "floodlight_night";
        case AmbientLightRigPresetId::sunset_amber: return "sunset_amber";
        case AmbientLightRigPresetId::overcast_fog: return "overcast_fog";
    }
    return "daylight";
}

bool parse_ambient_light_rig_preset(std::string_view name, AmbientLightRigPresetId& out_id) noexcept {
    if (name == "daylight") {
        out_id = AmbientLightRigPresetId::daylight;
        return true;
    }
    if (name == "floodlight_night") {
        out_id = AmbientLightRigPresetId::floodlight_night;
        return true;
    }
    if (name == "sunset_amber") {
        out_id = AmbientLightRigPresetId::sunset_amber;
        return true;
    }
    if (name == "overcast_fog") {
        out_id = AmbientLightRigPresetId::overcast_fog;
        return true;
    }
    return false;
}

AmbientLightRigPreset make_ambient_light_rig_preset(AmbientLightRigPresetId id) noexcept {
    switch (id) {
        case AmbientLightRigPresetId::daylight:
            return AmbientLightRigPreset{
                AmbientLightRigPresetId::daylight, 0u,
                1.00f, 1.00f, 1.00f, 1.00f, 0.85f, 0.00f, 0.00f
            };
        case AmbientLightRigPresetId::floodlight_night:
            return AmbientLightRigPreset{
                AmbientLightRigPresetId::floodlight_night, 4u,
                0.48f, 0.54f, 0.76f, 0.72f, 1.35f, 0.04f, 0.34f
            };
        case AmbientLightRigPresetId::sunset_amber:
            return AmbientLightRigPreset{
                AmbientLightRigPresetId::sunset_amber, 2u,
                1.18f, 0.78f, 0.56f, 0.86f, 1.10f, 0.05f, 0.28f
            };
        case AmbientLightRigPresetId::overcast_fog:
            return AmbientLightRigPreset{
                AmbientLightRigPresetId::overcast_fog, 0u,
                0.78f, 0.84f, 0.88f, 0.75f, 0.95f, 0.22f, 0.24f
            };
    }
    return AmbientLightRigPreset{};
}

std::string_view hd2d_camera_preset_name(Hd2dCameraPresetId id) noexcept {
    switch (id) {
        case Hd2dCameraPresetId::classic_flat: return "classic_flat";
        case Hd2dCameraPresetId::hd2d_diorama: return "hd2d_diorama";
        case Hd2dCameraPresetId::hd2d_broadcast: return "hd2d_broadcast";
        case Hd2dCameraPresetId::hd2d_duel_closeup: return "hd2d_duel_closeup";
        case Hd2dCameraPresetId::hd2d_night_rain: return "hd2d_night_rain";
    }
    return "classic_flat";
}

bool parse_hd2d_camera_preset(std::string_view name, Hd2dCameraPresetId& out_id) noexcept {
    if (name == "classic_flat") {
        out_id = Hd2dCameraPresetId::classic_flat;
        return true;
    }
    if (name == "hd2d_diorama") {
        out_id = Hd2dCameraPresetId::hd2d_diorama;
        return true;
    }
    if (name == "hd2d_broadcast") {
        out_id = Hd2dCameraPresetId::hd2d_broadcast;
        return true;
    }
    if (name == "hd2d_duel_closeup") {
        out_id = Hd2dCameraPresetId::hd2d_duel_closeup;
        return true;
    }
    if (name == "hd2d_night_rain") {
        out_id = Hd2dCameraPresetId::hd2d_night_rain;
        return true;
    }
    return false;
}

RenderPerspectiveCameraSpec make_hd2d_camera_preset(Hd2dCameraPresetId id) noexcept {
    switch (id) {
        case Hd2dCameraPresetId::classic_flat:
            return RenderPerspectiveCameraSpec{};
        case Hd2dCameraPresetId::hd2d_diorama:
            return RenderPerspectiveCameraSpec{28.0f, 38.0f, 220.0f, 185.0f, 0.72f, 0.25f, 0.45f, 0.35f, 1.08f};
        case Hd2dCameraPresetId::hd2d_broadcast:
            return RenderPerspectiveCameraSpec{18.0f, 45.0f, 260.0f, 220.0f, 0.35f, 0.30f, 0.35f, 0.25f, 1.04f};
        case Hd2dCameraPresetId::hd2d_duel_closeup:
            return RenderPerspectiveCameraSpec{34.0f, 32.0f, 145.0f, 150.0f, 0.85f, 0.18f, 0.65f, 0.50f, 1.15f};
        case Hd2dCameraPresetId::hd2d_night_rain:
            return RenderPerspectiveCameraSpec{24.0f, 40.0f, 210.0f, 190.0f, 0.58f, 0.78f, 0.60f, 0.60f, 1.12f};
    }
    return RenderPerspectiveCameraSpec{};
}

bool infer_hd2d_camera_preset(
    const RenderPerspectiveCameraSpec& spec,
    Hd2dCameraPresetId& out_id) noexcept {
    const RenderPerspectiveCameraSpec clean = sanitize_render_perspective_camera(spec);
    if (!is_hd2d_camera_active(clean)) {
        out_id = Hd2dCameraPresetId::classic_flat;
        return true;
    }
    const Hd2dCameraPresetId kCandidates[] = {
        Hd2dCameraPresetId::hd2d_diorama,
        Hd2dCameraPresetId::hd2d_broadcast,
        Hd2dCameraPresetId::hd2d_duel_closeup,
        Hd2dCameraPresetId::hd2d_night_rain
    };
    auto eq_f = [](float a, float b) noexcept {
        return std::fabs(a - b) < 1e-4f;
    };
    for (const Hd2dCameraPresetId id : kCandidates) {
        const RenderPerspectiveCameraSpec p = make_hd2d_camera_preset(id);
        if (eq_f(clean.pitch_tilt_deg, p.pitch_tilt_deg) &&
            eq_f(clean.fov_deg, p.fov_deg) &&
            eq_f(clean.camera_height, p.camera_height) &&
            eq_f(clean.dof_focal_distance, p.dof_focal_distance) &&
            eq_f(clean.dof_strength, p.dof_strength) &&
            eq_f(clean.horizon_fog_density, p.horizon_fog_density) &&
            eq_f(clean.ground_shadow_strength, p.ground_shadow_strength) &&
            eq_f(clean.shadow_softness, p.shadow_softness) &&
            eq_f(clean.ambient_contrast, p.ambient_contrast)) {
            out_id = id;
            return true;
        }
    }
    return false;
}

std::string_view infer_hd2d_camera_preset_label(const RenderPerspectiveCameraSpec& spec) noexcept {
    Hd2dCameraPresetId id = Hd2dCameraPresetId::classic_flat;
    if (infer_hd2d_camera_preset(spec, id)) {
        return hd2d_camera_preset_name(id);
    }
    return "custom";
}

std::string_view hd2d_look_bundle_preset_name(Hd2dLookBundlePresetId id) noexcept {
    switch (id) {
        case Hd2dLookBundlePresetId::classic_flat: return "classic_flat";
        case Hd2dLookBundlePresetId::tsubasa_hd2d_noon: return "tsubasa_hd2d_noon";
        case Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight: return "tsubasa_hd2d_night_floodlight";
        case Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby: return "tsubasa_hd2d_rain_derby";
    }
    return "classic_flat";
}

bool parse_hd2d_look_bundle_preset(std::string_view name, Hd2dLookBundlePresetId& out_id) noexcept {
    if (name == "classic_flat") {
        out_id = Hd2dLookBundlePresetId::classic_flat;
        return true;
    }
    if (name == "tsubasa_hd2d_noon") {
        out_id = Hd2dLookBundlePresetId::tsubasa_hd2d_noon;
        return true;
    }
    if (name == "tsubasa_hd2d_night_floodlight") {
        out_id = Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight;
        return true;
    }
    if (name == "tsubasa_hd2d_rain_derby") {
        out_id = Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby;
        return true;
    }
    return false;
}

Hd2dLookDevBundlePreset make_hd2d_look_bundle_preset(Hd2dLookBundlePresetId id) noexcept {
    Hd2dLookDevBundlePreset out{};
    out.id = id;
    out.name = hd2d_look_bundle_preset_name(id);
    switch (id) {
        case Hd2dLookBundlePresetId::classic_flat:
            out.camera_preset = Hd2dCameraPresetId::classic_flat;
            return out;
        case Hd2dLookBundlePresetId::tsubasa_hd2d_noon:
            out.camera_preset = Hd2dCameraPresetId::hd2d_diorama;
            out.camera = RenderPerspectiveCameraSpec{
                28.0f, 38.0f, 220.0f, 185.0f, 0.58f, 0.22f, 0.55f, 0.42f, 1.12f};
            out.sprite_rim = RenderSpriteRimSpec{0.55f, 2.0f, 1.0f, 0.94f, 0.72f, 40.0f};
            out.dof_bloom = RenderDofBloomSpec{0.48f, 0.34f, 0.72f, 0.20f};
            out.color_grade = RenderColorGradeSpec{0.14f, 0.92f, 0.98f, 1.0f, 1.14f, 1.08f};
            out.atmosphere = RenderAtmosphereSpec{0.46f, 0.58f, 38.0f, 0.08f};
            return out;
        case Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight:
            out.camera_preset = Hd2dCameraPresetId::hd2d_diorama;
            out.camera = RenderPerspectiveCameraSpec{
                26.0f, 40.0f, 215.0f, 190.0f, 0.64f, 0.48f, 0.68f, 0.68f, 1.22f};
            out.sprite_rim = RenderSpriteRimSpec{0.82f, 2.5f, 0.80f, 0.92f, 1.0f, 125.0f};
            out.dof_bloom = RenderDofBloomSpec{0.50f, 0.26f, 0.52f, 0.34f};
            out.color_grade = RenderColorGradeSpec{0.44f, 0.70f, 0.82f, 1.0f, 1.18f, 1.18f};
            out.atmosphere = RenderAtmosphereSpec{0.32f, 0.82f, 132.0f, 0.28f};
            return out;
        case Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby:
            out.camera_preset = Hd2dCameraPresetId::hd2d_night_rain;
            out.camera = RenderPerspectiveCameraSpec{
                24.0f, 40.0f, 210.0f, 190.0f, 0.60f, 0.78f, 0.60f, 0.74f, 1.16f};
            out.sprite_rim = RenderSpriteRimSpec{0.68f, 2.25f, 0.66f, 0.84f, 1.0f, 155.0f};
            out.dof_bloom = RenderDofBloomSpec{0.46f, 0.28f, 0.58f, 0.30f};
            out.color_grade = RenderColorGradeSpec{0.38f, 0.64f, 0.78f, 0.98f, 0.88f, 1.15f};
            out.atmosphere = RenderAtmosphereSpec{0.68f, 0.36f, 158.0f, 0.82f};
            return out;
    }
    return out;
}

bool infer_hd2d_look_bundle_preset(
    const RenderPerspectiveCameraSpec& camera,
    const RenderSpriteRimSpec& sprite_rim,
    const RenderDofBloomSpec& dof_bloom,
    const RenderColorGradeSpec& color_grade,
    const RenderAtmosphereSpec& atmosphere,
    Hd2dLookBundlePresetId& out_id) noexcept {
    const RenderPerspectiveCameraSpec c_cam = sanitize_render_perspective_camera(camera);
    const RenderSpriteRimSpec c_rim = sanitize_render_sprite_rim(sprite_rim);
    const RenderDofBloomSpec c_db = sanitize_render_dof_bloom(dof_bloom);
    const RenderColorGradeSpec c_cg = sanitize_render_color_grade(color_grade);
    const RenderAtmosphereSpec c_at = sanitize_render_atmosphere(atmosphere);

    if (!is_hd2d_camera_active(c_cam) &&
        !is_sprite_rim_active(c_rim) &&
        !is_dof_bloom_active(c_db) &&
        !is_color_grade_active(c_cg) &&
        !is_atmosphere_active(c_at)) {
        out_id = Hd2dLookBundlePresetId::classic_flat;
        return true;
    }

    auto eq_f = [](float a, float b) noexcept {
        return std::fabs(a - b) < 1e-3f;
    };
    const Hd2dLookBundlePresetId kCandidates[] = {
        Hd2dLookBundlePresetId::tsubasa_hd2d_noon,
        Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight,
        Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby
    };
    for (const Hd2dLookBundlePresetId id : kCandidates) {
        const Hd2dLookDevBundlePreset p = make_hd2d_look_bundle_preset(id);
        if (eq_f(c_cam.pitch_tilt_deg, p.camera.pitch_tilt_deg) &&
            eq_f(c_cam.fov_deg, p.camera.fov_deg) &&
            eq_f(c_cam.camera_height, p.camera.camera_height) &&
            eq_f(c_cam.dof_focal_distance, p.camera.dof_focal_distance) &&
            eq_f(c_cam.dof_strength, p.camera.dof_strength) &&
            eq_f(c_cam.horizon_fog_density, p.camera.horizon_fog_density) &&
            eq_f(c_cam.ground_shadow_strength, p.camera.ground_shadow_strength) &&
            eq_f(c_cam.shadow_softness, p.camera.shadow_softness) &&
            eq_f(c_cam.ambient_contrast, p.camera.ambient_contrast) &&
            eq_f(c_rim.intensity, p.sprite_rim.intensity) &&
            eq_f(c_rim.thickness_px, p.sprite_rim.thickness_px) &&
            eq_f(c_rim.r, p.sprite_rim.r) &&
            eq_f(c_rim.g, p.sprite_rim.g) &&
            eq_f(c_rim.b, p.sprite_rim.b) &&
            eq_f(c_rim.angle_deg, p.sprite_rim.angle_deg) &&
            eq_f(c_db.focal_y, p.dof_bloom.focal_y) &&
            eq_f(c_db.focal_band, p.dof_bloom.focal_band) &&
            eq_f(c_db.bloom_threshold, p.dof_bloom.bloom_threshold) &&
            eq_f(c_db.bloom_knee, p.dof_bloom.bloom_knee) &&
            eq_f(c_cg.vignette_strength, p.color_grade.vignette_strength) &&
            eq_f(c_cg.shadow_tint_r, p.color_grade.shadow_tint_r) &&
            eq_f(c_cg.shadow_tint_g, p.color_grade.shadow_tint_g) &&
            eq_f(c_cg.shadow_tint_b, p.color_grade.shadow_tint_b) &&
            eq_f(c_cg.saturation, p.color_grade.saturation) &&
            eq_f(c_cg.contrast, p.color_grade.contrast) &&
            eq_f(c_at.sky_horizon_mix, p.atmosphere.sky_horizon_mix) &&
            eq_f(c_at.sun_shaft_intensity, p.atmosphere.sun_shaft_intensity) &&
            eq_f(c_at.sun_azimuth_deg, p.atmosphere.sun_azimuth_deg) &&
            eq_f(c_at.weather_sheen, p.atmosphere.weather_sheen)) {
            out_id = id;
            return true;
        }
    }
    return false;
}

std::string_view hd2d_camera_track_beat_name(Hd2dCameraTrackBeatId id) noexcept {
    switch (id) {
        case Hd2dCameraTrackBeatId::none: return "none";
        case Hd2dCameraTrackBeatId::kickoff_sweep: return "kickoff_sweep";
        case Hd2dCameraTrackBeatId::shot_dramatic_push: return "shot_dramatic_push";
        case Hd2dCameraTrackBeatId::goal_orbit_celebration: return "goal_orbit_celebration";
        case Hd2dCameraTrackBeatId::halftime_crane: return "halftime_crane";
    }
    return "none";
}

bool parse_hd2d_camera_track_beat(std::string_view name, Hd2dCameraTrackBeatId& out_id) noexcept {
    if (name == "none") {
        out_id = Hd2dCameraTrackBeatId::none;
        return true;
    }
    if (name == "kickoff_sweep") {
        out_id = Hd2dCameraTrackBeatId::kickoff_sweep;
        return true;
    }
    if (name == "shot_dramatic_push") {
        out_id = Hd2dCameraTrackBeatId::shot_dramatic_push;
        return true;
    }
    if (name == "goal_orbit_celebration") {
        out_id = Hd2dCameraTrackBeatId::goal_orbit_celebration;
        return true;
    }
    if (name == "halftime_crane") {
        out_id = Hd2dCameraTrackBeatId::halftime_crane;
        return true;
    }
    return false;
}

RenderCameraTrackSpec make_hd2d_camera_track_beat(Hd2dCameraTrackBeatId id, bool loop) noexcept {
    RenderCameraTrackSpec spec{};
    spec.beat_id = id;
    spec.custom = false;
    spec.loop = (id != Hd2dCameraTrackBeatId::none) ? loop : false;
    switch (id) {
        case Hd2dCameraTrackBeatId::none:
            return RenderCameraTrackSpec{};
        case Hd2dCameraTrackBeatId::kickoff_sweep:
            spec.keyframe_count = 4u;
            spec.total_frames = 90u;
            spec.keyframes[0] = make_camera_track_keyframe(
                0u, RenderPerspectiveCameraSpec{12.0f, 52.0f, 310.0f, 240.0f, 0.20f, 0.34f, 0.32f, 0.35f, 1.04f});
            spec.keyframes[1] = make_camera_track_keyframe(
                30u, RenderPerspectiveCameraSpec{24.0f, 44.0f, 250.0f, 200.0f, 0.50f, 0.28f, 0.44f, 0.35f, 1.08f});
            spec.keyframes[2] = make_camera_track_keyframe(
                65u, RenderPerspectiveCameraSpec{29.0f, 39.0f, 215.0f, 182.0f, 0.72f, 0.24f, 0.48f, 0.38f, 1.10f});
            spec.keyframes[3] = make_camera_track_keyframe(
                90u, RenderPerspectiveCameraSpec{28.0f, 38.0f, 220.0f, 185.0f, 0.65f, 0.25f, 0.45f, 0.35f, 1.08f});
            return spec;
        case Hd2dCameraTrackBeatId::shot_dramatic_push:
            spec.keyframe_count = 3u;
            spec.total_frames = 48u;
            spec.keyframes[0] = make_camera_track_keyframe(
                0u, RenderPerspectiveCameraSpec{20.0f, 44.0f, 230.0f, 200.0f, 0.38f, 0.24f, 0.45f, 0.55f, 1.08f});
            spec.keyframes[1] = make_camera_track_keyframe(
                20u, RenderPerspectiveCameraSpec{34.0f, 31.0f, 140.0f, 145.0f, 0.86f, 0.16f, 0.72f, 0.78f, 1.24f});
            spec.keyframes[2] = make_camera_track_keyframe(
                48u, RenderPerspectiveCameraSpec{36.0f, 28.0f, 125.0f, 130.0f, 0.90f, 0.15f, 0.78f, 0.82f, 1.28f});
            return spec;
        case Hd2dCameraTrackBeatId::goal_orbit_celebration:
            spec.keyframe_count = 5u;
            spec.total_frames = 120u;
            spec.keyframes[0] = make_camera_track_keyframe(
                0u, RenderPerspectiveCameraSpec{26.0f, 38.0f, 190.0f, 175.0f, 0.65f, 0.25f, 0.55f, 0.50f, 1.14f});
            spec.keyframes[1] = make_camera_track_keyframe(
                30u, RenderPerspectiveCameraSpec{38.0f, 30.0f, 130.0f, 140.0f, 0.88f, 0.42f, 0.70f, 0.65f, 1.22f});
            spec.keyframes[2] = make_camera_track_keyframe(
                60u, RenderPerspectiveCameraSpec{32.0f, 35.0f, 160.0f, 160.0f, 0.74f, 0.30f, 0.60f, 0.58f, 1.18f});
            spec.keyframes[3] = make_camera_track_keyframe(
                90u, RenderPerspectiveCameraSpec{40.0f, 29.0f, 120.0f, 135.0f, 0.92f, 0.45f, 0.75f, 0.72f, 1.26f});
            spec.keyframes[4] = make_camera_track_keyframe(
                120u, RenderPerspectiveCameraSpec{28.0f, 40.0f, 210.0f, 185.0f, 0.60f, 0.25f, 0.50f, 0.45f, 1.10f});
            return spec;
        case Hd2dCameraTrackBeatId::halftime_crane:
            spec.keyframe_count = 3u;
            spec.total_frames = 120u;
            spec.keyframes[0] = make_camera_track_keyframe(
                0u, RenderPerspectiveCameraSpec{24.0f, 42.0f, 210.0f, 185.0f, 0.55f, 0.30f, 0.42f, 0.40f, 1.06f});
            spec.keyframes[1] = make_camera_track_keyframe(
                60u, RenderPerspectiveCameraSpec{16.0f, 50.0f, 300.0f, 250.0f, 0.35f, 0.55f, 0.28f, 0.50f, 1.02f});
            spec.keyframes[2] = make_camera_track_keyframe(
                120u, RenderPerspectiveCameraSpec{10.0f, 58.0f, 375.0f, 310.0f, 0.22f, 0.68f, 0.18f, 0.60f, 0.98f});
            return spec;
    }
    return RenderCameraTrackSpec{};
}

RenderCameraTrackSpec sanitize_render_camera_track(const RenderCameraTrackSpec& raw) noexcept {
    RenderCameraTrackSpec clean{};
    const std::size_t n = std::min<std::size_t>(raw.keyframe_count, kMaxCameraTrackKeyframes);
    if (n == 0u) {
        return RenderCameraTrackSpec{};
    }
    clean.beat_id = raw.beat_id;
    clean.custom = raw.custom;
    clean.loop = raw.loop;
    clean.keyframe_count = static_cast<std::uint8_t>(n);
    std::uint32_t prev_f = 0u;
    for (std::size_t i = 0u; i < n; ++i) {
        std::uint32_t f = std::min(raw.keyframes[i].frame, kMaxCameraTrackFrame);
        if (i > 0u && f < prev_f) {
            f = prev_f;
        }
        prev_f = f;
        clean.keyframes[i] = make_camera_track_keyframe(
            f, camera_track_keyframe_spec(raw.keyframes[i]), raw.keyframes[i].hold_flags);
    }
    const std::uint32_t last_kf_frame = clean.keyframes[n - 1u].frame;
    clean.total_frames = std::clamp(
        std::max(raw.total_frames, last_kf_frame),
        last_kf_frame,
        kMaxCameraTrackFrame);
    return clean;
}

RenderPerspectiveCameraSpec evaluate_camera_track_at_frame(
    const RenderCameraTrackSpec& track,
    std::uint32_t frame) noexcept {
    const RenderCameraTrackSpec clean = sanitize_render_camera_track(track);
    if (clean.keyframe_count == 0u) {
        return RenderPerspectiveCameraSpec{};
    }
    std::size_t n = clean.keyframe_count;
    if (n > kMaxCameraTrackKeyframes) {
        n = kMaxCameraTrackKeyframes;
    }
    if (n <= 1u || frame <= clean.keyframes[0].frame) {
        return camera_track_keyframe_spec(clean.keyframes[0]);
    }
    if (frame >= clean.keyframes[n - 1u].frame) {
        return camera_track_keyframe_spec(clean.keyframes[n - 1u]);
    }
    std::size_t seg = 0u;
    while (seg + 2u < n && frame > clean.keyframes[seg + 1u].frame) {
        ++seg;
    }
    if (seg + 1u >= kMaxCameraTrackKeyframes) {
        return camera_track_keyframe_spec(clean.keyframes[kMaxCameraTrackKeyframes - 1u]);
    }
    const RenderCameraTrackKeyframe& a = clean.keyframes[seg];
    const RenderCameraTrackKeyframe& b = clean.keyframes[seg + 1u];
    const RenderPerspectiveCameraSpec ca = camera_track_keyframe_spec(a);
    const RenderPerspectiveCameraSpec cb = camera_track_keyframe_spec(b);
    if (b.frame <= a.frame) {
        return cb;
    }
    const float t = static_cast<float>(frame - a.frame) / static_cast<float>(b.frame - a.frame);
    const float s = t * t * (3.0f - 2.0f * t);
    auto lerp_f = [s](float va, float vb) noexcept {
        return va + (vb - va) * s;
    };
    RenderPerspectiveCameraSpec out{};
    out.pitch_tilt_deg = lerp_f(ca.pitch_tilt_deg, cb.pitch_tilt_deg);
    out.fov_deg = lerp_f(ca.fov_deg, cb.fov_deg);
    out.camera_height = lerp_f(ca.camera_height, cb.camera_height);
    out.dof_focal_distance = lerp_f(ca.dof_focal_distance, cb.dof_focal_distance);
    out.dof_strength = lerp_f(ca.dof_strength, cb.dof_strength);
    out.horizon_fog_density = lerp_f(ca.horizon_fog_density, cb.horizon_fog_density);
    out.ground_shadow_strength = lerp_f(ca.ground_shadow_strength, cb.ground_shadow_strength);
    out.shadow_softness = lerp_f(ca.shadow_softness, cb.shadow_softness);
    out.ambient_contrast = lerp_f(ca.ambient_contrast, cb.ambient_contrast);
    return sanitize_render_perspective_camera(out);
}

bool camera_tracks_equal(
    const RenderCameraTrackSpec& a,
    const RenderCameraTrackSpec& b) noexcept {
    if (a.keyframe_count != b.keyframe_count ||
        a.total_frames != b.total_frames ||
        a.beat_id != b.beat_id ||
        a.loop != b.loop ||
        a.custom != b.custom) {
        return false;
    }
    const std::size_t n = std::min<std::size_t>(a.keyframe_count, kMaxCameraTrackKeyframes);
    for (std::size_t i = 0u; i < n; ++i) {
        const RenderCameraTrackKeyframe& ka = a.keyframes[i];
        const RenderCameraTrackKeyframe& kb = b.keyframes[i];
        if (ka.frame != kb.frame ||
            ka.hold_flags != kb.hold_flags ||
            ka.packed_camera.pitch_tilt_cdeg != kb.packed_camera.pitch_tilt_cdeg ||
            ka.packed_camera.fov_offset_mdeg != kb.packed_camera.fov_offset_mdeg ||
            ka.packed_camera.camera_height_q100 != kb.packed_camera.camera_height_q100 ||
            ka.packed_camera.dof_focal_distance_q100 != kb.packed_camera.dof_focal_distance_q100 ||
            ka.packed_camera.dof_strength_q10k != kb.packed_camera.dof_strength_q10k ||
            ka.packed_camera.horizon_fog_density_q10k != kb.packed_camera.horizon_fog_density_q10k ||
            ka.packed_camera.ground_shadow_strength_q10k != kb.packed_camera.ground_shadow_strength_q10k ||
            ka.packed_camera.shadow_softness_q10k != kb.packed_camera.shadow_softness_q10k ||
            ka.packed_camera.ambient_contrast_q10k != kb.packed_camera.ambient_contrast_q10k) {
            return false;
        }
    }
    return true;
}

AmbientLightRigPreset interpolate_ambient_light_rig(
    const AmbientLightRigPreset& from,
    const AmbientLightRigPreset& to,
    float t) noexcept {
    const float clamped_t = std::isfinite(t) ? std::clamp(t, 0.0f, 1.0f) : 0.0f;
    if (clamped_t <= 0.0f) {
        return from;
    }
    if (clamped_t >= 1.0f) {
        return to;
    }
    auto lerp_rig = [clamped_t](float a, float b) noexcept {
        return a + (b - a) * clamped_t;
    };
    AmbientLightRigPreset out{};
    out.id = (clamped_t < 0.5f) ? from.id : to.id;
    out.floodlight_count = (clamped_t < 0.5f) ? from.floodlight_count : to.floodlight_count;
    out.ambient_r = lerp_rig(from.ambient_r, to.ambient_r);
    out.ambient_g = lerp_rig(from.ambient_g, to.ambient_g);
    out.ambient_b = lerp_rig(from.ambient_b, to.ambient_b);
    out.ambient_intensity = lerp_rig(from.ambient_intensity, to.ambient_intensity);
    out.floodlight_scalar = lerp_rig(from.floodlight_scalar, to.floodlight_scalar);
    out.desaturate = lerp_rig(from.desaturate, to.desaturate);
    out.vignette_boost = lerp_rig(from.vignette_boost, to.vignette_boost);
    return out;
}

// ---------------------------------------------------------------------------
// EnvironmentLightingPool
// ---------------------------------------------------------------------------

bool EnvironmentLightingPool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> EnvironmentLightingPool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<EnvironmentLightingState> EnvironmentLightingPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return EnvironmentLightingState{
        ambient_r[i], ambient_g[i], ambient_b[i], ambient_intensity[i],
        flash_alpha[i], flash_r[i], flash_g[i], flash_b[i],
        vignette_boost[i], desaturate[i],
        chromatic_pulse[i], contrast_boost[i]
    };
}

void EnvironmentLightingPool::upsert(EntityId entity, const EnvironmentLightingState& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        ambient_r[i] = value.ambient_r;
        ambient_g[i] = value.ambient_g;
        ambient_b[i] = value.ambient_b;
        ambient_intensity[i] = value.ambient_intensity;
        flash_alpha[i] = value.flash_alpha;
        flash_r[i] = value.flash_r;
        flash_g[i] = value.flash_g;
        flash_b[i] = value.flash_b;
        vignette_boost[i] = value.vignette_boost;
        desaturate[i] = value.desaturate;
        chromatic_pulse[i] = value.chromatic_pulse;
        contrast_boost[i] = value.contrast_boost;
        return;
    }
    const std::size_t i = entities.size();
    entities.push_back(entity);
    ambient_r.push_back(value.ambient_r);
    ambient_g.push_back(value.ambient_g);
    ambient_b.push_back(value.ambient_b);
    ambient_intensity.push_back(value.ambient_intensity);
    flash_alpha.push_back(value.flash_alpha);
    flash_r.push_back(value.flash_r);
    flash_g.push_back(value.flash_g);
    flash_b.push_back(value.flash_b);
    vignette_boost.push_back(value.vignette_boost);
    desaturate.push_back(value.desaturate);
    chromatic_pulse.push_back(value.chromatic_pulse);
    contrast_boost.push_back(value.contrast_boost);
    index_by_entity.emplace(entity, i);
}

bool EnvironmentLightingPool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
    swap_pop(entities, i);
    swap_pop(ambient_r, i);
    swap_pop(ambient_g, i);
    swap_pop(ambient_b, i);
    swap_pop(ambient_intensity, i);
    swap_pop(flash_alpha, i);
    swap_pop(flash_r, i);
    swap_pop(flash_g, i);
    swap_pop(flash_b, i);
    swap_pop(vignette_boost, i);
    swap_pop(desaturate, i);
    swap_pop(chromatic_pulse, i);
    swap_pop(contrast_boost, i);
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
    return true;
}

void EnvironmentLightingPool::clear() noexcept {
    entities.clear();
    ambient_r.clear();
    ambient_g.clear();
    ambient_b.clear();
    ambient_intensity.clear();
    flash_alpha.clear();
    flash_r.clear();
    flash_g.clear();
    flash_b.clear();
    vignette_boost.clear();
    desaturate.clear();
    chromatic_pulse.clear();
    contrast_boost.clear();
    index_by_entity.clear();
}

// ---------------------------------------------------------------------------
// CameraImpulsePool
// ---------------------------------------------------------------------------

bool CameraImpulsePool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> CameraImpulsePool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<CameraImpulse> CameraImpulsePool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return CameraImpulse{shake_x[i], shake_y[i], trauma[i], decay_per_sec[i], zoom_bias[i]};
}

void CameraImpulsePool::upsert(EntityId entity, const CameraImpulse& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const float safe_sx = std::clamp(std::isfinite(value.shake_x) ? value.shake_x : 0.0f, -16.0f, 16.0f);
    const float safe_sy = std::clamp(std::isfinite(value.shake_y) ? value.shake_y : 0.0f, -16.0f, 16.0f);
    const float safe_tr = clamp01(std::isfinite(value.trauma) ? value.trauma : 0.0f);
    const float safe_dc = std::clamp(std::isfinite(value.decay_per_sec) ? value.decay_per_sec : 2.2f, 0.0f, 20.0f);
    const float safe_zb = std::clamp(std::isfinite(value.zoom_bias) ? value.zoom_bias : 0.0f, -0.25f, 0.25f);
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        shake_x[i] = safe_sx;
        shake_y[i] = safe_sy;
        trauma[i] = safe_tr;
        decay_per_sec[i] = safe_dc;
        zoom_bias[i] = safe_zb;
        return;
    }
    const std::size_t i = entities.size();
    entities.push_back(entity);
    shake_x.push_back(safe_sx);
    shake_y.push_back(safe_sy);
    trauma.push_back(safe_tr);
    decay_per_sec.push_back(safe_dc);
    zoom_bias.push_back(safe_zb);
    index_by_entity.emplace(entity, i);
}

bool CameraImpulsePool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
    swap_pop(entities, i);
    swap_pop(shake_x, i);
    swap_pop(shake_y, i);
    swap_pop(trauma, i);
    swap_pop(decay_per_sec, i);
    swap_pop(zoom_bias, i);
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
    return true;
}

void CameraImpulsePool::clear() noexcept {
    entities.clear();
    shake_x.clear();
    shake_y.clear();
    trauma.clear();
    decay_per_sec.clear();
    zoom_bias.clear();
    index_by_entity.clear();
}

// ---------------------------------------------------------------------------
// BossMomentAuraPool
// ---------------------------------------------------------------------------

void BossMomentAuraPool::reserve(std::size_t cap) {
    entities.reserve(cap);
    active.reserve(cap);
    actor_id.reserve(cap);
    tier.reserve(cap);
    intensity.reserve(cap);
    pulse_hz.reserve(cap);
    phase_sec.reserve(cap);
    radius.reserve(cap);
    primary_rgba.reserve(cap);
    secondary_rgba.reserve(cap);
    attached_player_id.reserve(cap);
}

bool BossMomentAuraPool::contains(EntityId entity) const noexcept {
    return find_index(entity).has_value();
}

std::optional<std::size_t> BossMomentAuraPool::find_index(EntityId entity) const noexcept {
    for (std::size_t i = 0u; i < entities.size(); ++i) {
        if (entities[i] == entity) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<BossMomentAura> BossMomentAuraPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return BossMomentAura{
        active[i] != 0u, actor_id[i], tier[i], intensity[i],
        pulse_hz[i], phase_sec[i], radius[i], primary_rgba[i], secondary_rgba[i],
        attached_player_id[i]
    };
}

bool BossMomentAuraPool::upsert(EntityId entity, const BossMomentAura& value, std::size_t max_capacity) {
    if (entity == kInvalidEntityId) {
        return false;
    }
    if (const auto existing = find_index(entity)) {
        const std::size_t i = *existing;
        active[i] = value.active ? 1u : 0u;
        actor_id[i] = value.actor_id;
        tier[i] = value.tier;
        intensity[i] = value.intensity;
        pulse_hz[i] = value.pulse_hz;
        phase_sec[i] = value.phase_sec;
        radius[i] = value.radius;
        primary_rgba[i] = value.primary_rgba;
        secondary_rgba[i] = value.secondary_rgba;
        attached_player_id[i] = value.attached_player_id;
        return false;
    }
    const std::size_t cap = std::max<std::size_t>(1u, max_capacity);
    if (entities.size() >= cap) {
        const std::size_t victim = select_bounded_pool_victim(active, intensity);
        entities[victim] = entity;
        active[victim] = value.active ? 1u : 0u;
        actor_id[victim] = value.actor_id;
        tier[victim] = value.tier;
        intensity[victim] = value.intensity;
        pulse_hz[victim] = value.pulse_hz;
        phase_sec[victim] = value.phase_sec;
        radius[victim] = value.radius;
        primary_rgba[victim] = value.primary_rgba;
        secondary_rgba[victim] = value.secondary_rgba;
        attached_player_id[victim] = value.attached_player_id;
        ++eviction_count;
        return true;
    }
    entities.push_back(entity);
    active.push_back(value.active ? 1u : 0u);
    actor_id.push_back(value.actor_id);
    tier.push_back(value.tier);
    intensity.push_back(value.intensity);
    pulse_hz.push_back(value.pulse_hz);
    phase_sec.push_back(value.phase_sec);
    radius.push_back(value.radius);
    primary_rgba.push_back(value.primary_rgba);
    secondary_rgba.push_back(value.secondary_rgba);
    attached_player_id.push_back(value.attached_player_id);
    return false;
}

bool BossMomentAuraPool::remove(EntityId entity) noexcept {
    const auto found = find_index(entity);
    if (!found.has_value()) {
        return false;
    }
    const std::size_t i = *found;
    swap_pop(entities, i);
    swap_pop(active, i);
    swap_pop(actor_id, i);
    swap_pop(tier, i);
    swap_pop(intensity, i);
    swap_pop(pulse_hz, i);
    swap_pop(phase_sec, i);
    swap_pop(radius, i);
    swap_pop(primary_rgba, i);
    swap_pop(secondary_rgba, i);
    swap_pop(attached_player_id, i);
    return true;
}

void BossMomentAuraPool::clear() noexcept {
    entities.clear();
    active.clear();
    actor_id.clear();
    tier.clear();
    intensity.clear();
    pulse_hz.clear();
    phase_sec.clear();
    radius.clear();
    primary_rgba.clear();
    secondary_rgba.clear();
    attached_player_id.clear();
}

void ParticlePoolSoA::reserve(std::size_t cap) {
    x.reserve(cap);
    y.reserve(cap);
    vx.reserve(cap);
    vy.reserve(cap);
    age_sec.reserve(cap);
    lifetime_sec.reserve(cap);
    size_px.reserve(cap);
    color_start_rgba.reserve(cap);
    color_end_rgba.reserve(cap);
    additive.reserve(cap);
    gravity.reserve(cap);
}

void ParticlePoolSoA::clear() noexcept {
    x.clear();
    y.clear();
    vx.clear();
    vy.clear();
    age_sec.clear();
    lifetime_sec.clear();
    size_px.clear();
    color_start_rgba.clear();
    color_end_rgba.clear();
    additive.clear();
    gravity.clear();
}

void ShockwaveRingPoolSoA::reserve(std::size_t cap) {
    x.reserve(cap);
    y.reserve(cap);
    radius_start.reserve(cap);
    radius_end.reserve(cap);
    age_sec.reserve(cap);
    lifetime_sec.reserve(cap);
    thickness_px.reserve(cap);
    color_rgba.reserve(cap);
    additive.reserve(cap);
}

void ShockwaveRingPoolSoA::clear() noexcept {
    x.clear();
    y.clear();
    radius_start.clear();
    radius_end.clear();
    age_sec.clear();
    lifetime_sec.clear();
    thickness_px.clear();
    color_rgba.clear();
    additive.clear();
}

// ---------------------------------------------------------------------------
// PresentationEcsWorld
// ---------------------------------------------------------------------------

PresentationEcsWorld::PresentationEcsWorld() {
    point_lights_.reserve(kMaxPointLights);
    spot_lights_.reserve(kMaxSpotLights);
    boss_auras_.reserve(kMaxActiveBossMomentAuras);
    particles_.reserve(kMaxActivePresentationParticles);
    shockwave_rings_.reserve(kMaxActiveShockwaveRings);
    reset();
}

void PresentationEcsWorld::reset() noexcept {
    transforms_.clear();
    velocities_.clear();
    sprites_.clear();
    emitters_.clear();
    point_lights_.clear();
    spot_lights_.clear();
    environment_lights_.clear();
    camera_impulses_.clear();
    boss_auras_.clear();
    particles_.clear();
    shockwave_rings_.clear();
    weather_ = StadiumWeatherState{};
    weather_cross_fade_ = WeatherCrossFadeState{};
    lighting_schedule_ = LightingSchedule{};
    particle_emitter_profiles_ = ParticleEmitterProfileTable{};
    camera_override_ = CameraDirectorOverride{};
    hd2d_camera_ = RenderPerspectiveCameraSpec{};
    hd2d_camera_morph_ = Hd2dCameraMorphState{};
    hd2d_camera_preset_ = Hd2dCameraPresetId::classic_flat;
    hd2d_camera_preset_custom_ = false;
    sprite_rim_ = RenderSpriteRimSpec{};
    dof_bloom_ = RenderDofBloomSpec{};
    color_grade_ = RenderColorGradeSpec{};
    atmosphere_ = RenderAtmosphereSpec{};
    atmosphere_morph_ = Hd2dAtmosphereMorphState{};
    camera_track_ = RenderCameraTrackSpec{};
    camera_track_player_ = Hd2dCameraTrackPlayer{};
    custom_look_bundle_name_.fill('\0');
    render_layers_ = RenderLayerMask{};
    shader_tuning_ = ShaderUniformTuning{};
    shader_morph_ = ShaderUniformMorphState{};
    active_ambient_rig_ = make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight);
    start_ambient_rig_ = active_ambient_rig_;
    target_ambient_rig_ = active_ambient_rig_;
    env_morph_ = EnvironmentLightingMorphState{};
    last_lighting_schedule_progress_pct_ = 0.0f;
    goalpost_sweep_remaining_sec_ = 0.0f;
    goalpost_sweep_phase_sec_ = 0.0f;
    tension_scalar_ = 1.0f;
    base_floodlight_intensities_ = {0.85f, 0.85f, 1.15f, 1.15f};
    visual_rng_state_ = 0x9E3779B9u;
    sync_count_ = 0u;
    reset_peak_counters();
    prev_pass_stage_.reset();
    prev_phase_.reset();
    prev_ball_owner_ = 0u;

    environment_lights_.upsert(kEnvironmentEntityId, EnvironmentLightingState{});
    camera_impulses_.upsert(kCameraEntityId, CameraImpulse{});
}

std::uint32_t PresentationEcsWorld::next_visual_rand() noexcept {
    std::uint32_t x = visual_rng_state_;
    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    visual_rng_state_ = (x != 0u) ? x : 0x9E3779B9u;
    return visual_rng_state_;
}

float PresentationEcsWorld::next_unit_float() noexcept {
    return static_cast<float>(next_visual_rand() & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

void PresentationEcsWorld::append_particle_bounded(
    float x,
    float y,
    float vx,
    float vy,
    float lifetime_sec,
    float size_px,
    std::uint32_t color_start_rgba,
    std::uint32_t color_end_rgba,
    bool additive,
    float gravity) noexcept {
    const float safe_life = std::max(0.05f, std::isfinite(lifetime_sec) ? lifetime_sec : 0.05f);
    const float safe_size = std::max(1.0f, std::isfinite(size_px) ? size_px : 1.0f);
    const float safe_grav = std::isfinite(gravity) ? gravity : 0.0f;
    if (particles_.size() < kMaxActivePresentationParticles) {
        particles_.x.push_back(x);
        particles_.y.push_back(y);
        particles_.vx.push_back(vx);
        particles_.vy.push_back(vy);
        particles_.age_sec.push_back(0.0f);
        particles_.lifetime_sec.push_back(safe_life);
        particles_.size_px.push_back(safe_size);
        particles_.color_start_rgba.push_back(color_start_rgba);
        particles_.color_end_rgba.push_back(color_end_rgba);
        particles_.additive.push_back(additive ? 1u : 0u);
        particles_.gravity.push_back(safe_grav);
        return;
    }
    // Deterministic oldest-remaining-life eviction (ties broken by lowest slot index).
    std::size_t victim = 0u;
    float min_rem = particles_.lifetime_sec[0] - particles_.age_sec[0];
    for (std::size_t i = 1u; i < particles_.size(); ++i) {
        const float rem = particles_.lifetime_sec[i] - particles_.age_sec[i];
        if (rem < min_rem) {
            min_rem = rem;
            victim = i;
        }
    }
    particles_.x[victim] = x;
    particles_.y[victim] = y;
    particles_.vx[victim] = vx;
    particles_.vy[victim] = vy;
    particles_.age_sec[victim] = 0.0f;
    particles_.lifetime_sec[victim] = safe_life;
    particles_.size_px[victim] = safe_size;
    particles_.color_start_rgba[victim] = color_start_rgba;
    particles_.color_end_rgba[victim] = color_end_rgba;
    particles_.additive[victim] = additive ? 1u : 0u;
    particles_.gravity[victim] = safe_grav;
    ++particle_eviction_count_;
}

void PresentationEcsWorld::spawn_particle_burst(
    float origin_x,
    float origin_y,
    std::uint32_t count,
    const ParticleEmitter2D& spec) {
    if (count == 0u) {
        return;
    }
    const float lifetime = std::max(spec.lifetime_sec, 0.05f);
    const float smin = std::max(0.0f, spec.speed_min);
    const float smax = std::max(smin, spec.speed_max);
    const std::uint32_t capped_burst =
        std::min<std::uint32_t>(count, static_cast<std::uint32_t>(kMaxActivePresentationParticles));
    for (std::uint32_t n = 0u; n < capped_burst; ++n) {
        const float angle = (next_unit_float() - 0.5f) * spec.spread_rad;
        const float speed = smin + next_unit_float() * (smax - smin);
        append_particle_bounded(
            origin_x,
            origin_y,
            std::cos(angle) * speed,
            std::sin(angle) * speed,
            lifetime,
            spec.size_px,
            spec.color_start_rgba,
            spec.color_end_rgba,
            spec.additive,
            spec.gravity);
    }
}

void PresentationEcsWorld::spawn_particle_profile_burst(
    float origin_x,
    float origin_y,
    const ParticleEmitterProfile& profile,
    bool allow_rebirth_fx,
    float intensity) {
    if (!allow_rebirth_fx) {
        return;
    }
    const float clamped_intensity = std::clamp(intensity, 0.1f, 4.0f);
    const ParticleEmitter2D spec = make_particle_emitter_from_profile(profile, clamped_intensity);
    if (profile.burst_count > 0u) {
        const std::uint32_t burst_count =
            (clamped_intensity == 1.0f)
                ? profile.burst_count
                : std::clamp<std::uint32_t>(
                      static_cast<std::uint32_t>(std::lround(
                          static_cast<double>(profile.burst_count) * static_cast<double>(clamped_intensity))),
                      1u,
                      kMaxActivePresentationParticles);
        spawn_particle_burst(origin_x, origin_y, burst_count, spec);
    }
}

void PresentationEcsWorld::spawn_shockwave_ring(
    float origin_x,
    float origin_y,
    float radius_start,
    float radius_end,
    float lifetime_sec,
    std::uint32_t color_rgba,
    float thickness_px,
    bool additive) {
    const float r0 = std::max(1.0f, radius_start);
    const float r1 = std::max(r0 + 1.0f, radius_end);
    const float safe_life = std::max(0.05f, std::isfinite(lifetime_sec) ? lifetime_sec : 0.05f);
    const float safe_thick = std::max(1.0f, std::isfinite(thickness_px) ? thickness_px : 1.0f);
    if (shockwave_rings_.size() >= kMaxActiveShockwaveRings) {
        std::size_t victim = 0u;
        float min_rem = shockwave_rings_.lifetime_sec[0] - shockwave_rings_.age_sec[0];
        for (std::size_t i = 1u; i < shockwave_rings_.size(); ++i) {
            const float rem = shockwave_rings_.lifetime_sec[i] - shockwave_rings_.age_sec[i];
            if (rem < min_rem) {
                min_rem = rem;
                victim = i;
            }
        }
        shockwave_rings_.x[victim] = origin_x;
        shockwave_rings_.y[victim] = origin_y;
        shockwave_rings_.radius_start[victim] = r0;
        shockwave_rings_.radius_end[victim] = r1;
        shockwave_rings_.age_sec[victim] = 0.0f;
        shockwave_rings_.lifetime_sec[victim] = safe_life;
        shockwave_rings_.thickness_px[victim] = safe_thick;
        shockwave_rings_.color_rgba[victim] = color_rgba;
        shockwave_rings_.additive[victim] = additive ? 1u : 0u;
        ++shockwave_eviction_count_;
        return;
    }
    shockwave_rings_.x.push_back(origin_x);
    shockwave_rings_.y.push_back(origin_y);
    shockwave_rings_.radius_start.push_back(r0);
    shockwave_rings_.radius_end.push_back(r1);
    shockwave_rings_.age_sec.push_back(0.0f);
    shockwave_rings_.lifetime_sec.push_back(safe_life);
    shockwave_rings_.thickness_px.push_back(safe_thick);
    shockwave_rings_.color_rgba.push_back(color_rgba);
    shockwave_rings_.additive.push_back(additive ? 1u : 0u);
}

void PresentationEcsWorld::sync_from_simulation(
    const MatchRuntimeState& state,
    const std::vector<MatchEvent>& events,
    float dt_sec,
    bool allow_rebirth_fx) {
    ++sync_count_;

    const FieldPhaseState& field = state.session.current.field;

    float ball_x = static_cast<float>(field.ball_x);
    float ball_y = static_cast<float>(field.ball_y);
    if (state.pass_trajectory.has_value() && state.pass_stage >= MatchPassStage::flight_ready) {
        ball_x = static_cast<float>(state.pass_trajectory->x) / 256.0f;
        ball_y = static_cast<float>(state.pass_trajectory->y) / 256.0f;
    }
    transforms_.upsert(kBallEntityId, Transform2D{ball_x, ball_y, 1.0f, 1.0f, 0.0f, 20u});
    sprites_.upsert(kBallEntityId, SpriteQuad{
        fnv1a_32_str("ball"), 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true
    });

    for (std::size_t idx = 0u; idx < 20u; ++idx) {
        const std::uint8_t player_id = kFieldMotionIds[idx];
        const EntityId entity = kFieldPlayerEntityBase + static_cast<EntityId>(player_id);
        const FieldMotionState& m = field.motion[idx];
        const float px = static_cast<float>(m.x) / 256.0f;
        const float py = static_cast<float>(m.y) / 256.0f;
        const bool is_away = player_id >= 12u;
        transforms_.upsert(entity, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 10u});
        sprites_.upsert(entity, SpriteQuad{
            fnv1a_32_str(is_away ? "player_away" : "player_home"),
            16.0f, 16.0f, 8.0f, 8.0f,
            is_away ? 0xD84848FFu : 0x3888F8FFu,
            is_away ? std::uint8_t{1u} : std::uint8_t{0u},
            false, false, true
        });
    }

    if (!allow_rebirth_fx) {
        environment_lights_.upsert(kEnvironmentEntityId, EnvironmentLightingState{});
        camera_impulses_.upsert(kCameraEntityId, CameraImpulse{});
        camera_override_ = CameraDirectorOverride{};
        render_layers_ = RenderLayerMask{};
        last_lighting_schedule_progress_pct_ = 0.0f;
        goalpost_sweep_remaining_sec_ = 0.0f;
        goalpost_sweep_phase_sec_ = 0.0f;
        tension_scalar_ = 1.0f;
        point_lights_.remove(kBallEntityId);
        point_lights_.remove(kAudioCutinPointLightEntityId);
        spot_lights_.clear();
        emitters_.clear();
        boss_auras_.clear();
        shockwave_rings_.clear();
        weather_ = StadiumWeatherState{};
        weather_cross_fade_ = WeatherCrossFadeState{};
        shader_tuning_ = ShaderUniformTuning{};
        shader_morph_ = ShaderUniformMorphState{};
        hd2d_camera_ = RenderPerspectiveCameraSpec{};
        hd2d_camera_morph_ = Hd2dCameraMorphState{};
        hd2d_camera_preset_ = Hd2dCameraPresetId::classic_flat;
        hd2d_camera_preset_custom_ = false;
        sprite_rim_ = RenderSpriteRimSpec{};
        dof_bloom_ = RenderDofBloomSpec{};
        color_grade_ = RenderColorGradeSpec{};
        atmosphere_ = RenderAtmosphereSpec{};
        atmosphere_morph_ = Hd2dAtmosphereMorphState{};
        camera_track_ = RenderCameraTrackSpec{};
        camera_track_player_ = Hd2dCameraTrackPlayer{};
        custom_look_bundle_name_.fill('\0');
        active_ambient_rig_ = make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight);
        start_ambient_rig_ = active_ambient_rig_;
        target_ambient_rig_ = active_ambient_rig_;
        env_morph_ = EnvironmentLightingMorphState{};
        prev_pass_stage_ = state.pass_stage;
        prev_phase_ = state.session.phase;
        prev_ball_owner_ = field.ball_owner;
        step_presentation(dt_sec);
        return;
    }

    // Update attached PointLight2D, SpotLight2D, and BossMomentAura positions smoothly
    // against synced ball/player transforms (0 heap allocations in steady state).
    const float follow_alpha = std::clamp(dt_sec > 0.0f ? (dt_sec * 30.0f) : 1.0f, 0.25f, 1.0f);
    const auto update_attached_entity_pos = [&](EntityId follower, std::uint8_t player_id) {
        if (player_id > 21u || follower == kInvalidEntityId) {
            return;
        }
        const EntityId target_entity =
            (player_id == 0u)
                ? kBallEntityId
                : (kFieldPlayerEntityBase + static_cast<EntityId>(player_id));
        if (follower == target_entity) {
            return;
        }
        const auto target_idx = transforms_.find_index(target_entity);
        if (!target_idx.has_value()) {
            return;
        }
        const float tx_x = transforms_.x[*target_idx];
        const float tx_y = transforms_.y[*target_idx];
        if (const auto cur_idx = transforms_.find_index(follower)) {
            transforms_.x[*cur_idx] += (tx_x - transforms_.x[*cur_idx]) * follow_alpha;
            transforms_.y[*cur_idx] += (tx_y - transforms_.y[*cur_idx]) * follow_alpha;
        } else {
            transforms_.upsert(follower, Transform2D{tx_x, tx_y, 1.0f, 1.0f, 0.0f, 15u});
        }
    };
    for (std::size_t i = 0u; i < point_lights_.size(); ++i) {
        if (point_lights_.active[i] != 0u && point_lights_.attached_player_id[i] <= 21u) {
            update_attached_entity_pos(point_lights_.entities[i], point_lights_.attached_player_id[i]);
        }
    }
    for (std::size_t i = 0u; i < spot_lights_.size(); ++i) {
        if (spot_lights_.active[i] != 0u && spot_lights_.attached_player_id[i] <= 21u) {
            update_attached_entity_pos(spot_lights_.entities[i], spot_lights_.attached_player_id[i]);
        }
    }
    for (std::size_t i = 0u; i < boss_auras_.size(); ++i) {
        if (boss_auras_.active[i] != 0u && boss_auras_.attached_player_id[i] <= 21u) {
            update_attached_entity_pos(boss_auras_.entities[i], boss_auras_.attached_player_id[i]);
        }
    }

    // Compute read-only Rebirth match-tension modulator (1.0f..1.35f) from clock urgency,
    // close score, and low-stamina clutch situations (0 heap allocations).
    {
        float clock_urgency = 0.0f;
        const std::uint16_t rem_clock = state.session.current.clock.remaining;
        if (rem_clock <= 60u) {
            clock_urgency = ((60.0f - static_cast<float>(rem_clock)) / 60.0f) * 0.15f;
        }
        float score_clutch = 0.0f;
        if (state.session.score.has_value()) {
            const int diff = std::abs(
                static_cast<int>(state.session.score->left_goals) -
                static_cast<int>(state.session.score->right_goals));
            if (diff == 0) {
                score_clutch = 0.12f;
            } else if (diff == 1) {
                score_clutch = 0.07f;
            }
        }
        float stamina_clutch = 0.0f;
        if (field.ball_owner >= 1u && field.ball_owner <= 21u) {
            const FieldPlayerState& ps = field.roster[field.ball_owner];
            if ((ps.stamina > 0u || ps.level > 0u || ps.type > 0u) && ps.stamina < 250u) {
                stamina_clutch = ((250.0f - static_cast<float>(ps.stamina)) / 250.0f) * 0.08f;
            }
        }
        const float target_tension =
            std::clamp(1.0f + clock_urgency + score_clutch + stamina_clutch, 1.0f, 1.35f);
        const float tension_alpha = std::clamp(dt_sec > 0.0f ? (dt_sec * 4.0f) : 1.0f, 0.05f, 1.0f);
        tension_scalar_ = std::clamp(
            tension_scalar_ + (target_tension - tension_scalar_) * tension_alpha,
            1.0f,
            1.35f);
    }

    // Dynamic ball-follow glow (Rebirth only).
    const bool ball_in_flight =
        (state.pass_trajectory.has_value() && state.pass_stage >= MatchPassStage::flight_ready) ||
        state.session.phase == FieldSessionPhase::shot_flight_pending;
    point_lights_.upsert(kBallEntityId, PointLight2D{
        0.0f,
        0.0f,
        ball_in_flight ? 44.0f : 28.0f,
        ball_in_flight ? 1.25f : 0.65f,
        ball_in_flight ? 1.0f : 0.70f,
        ball_in_flight ? 0.88f : 0.92f,
        ball_in_flight ? 0.45f : 1.0f,
        true
    });

    // Kick / pass launch shockwave ring.
    const bool pass_launched =
        state.pass_trajectory.has_value() &&
        state.pass_stage >= MatchPassStage::flight_ready &&
        (!prev_pass_stage_.has_value() || *prev_pass_stage_ < MatchPassStage::flight_ready);
    if (pass_launched) {
        spawn_shockwave_ring(ball_x, ball_y, 4.0f, 26.0f * tension_scalar_, 0.32f, 0x80F0FFFFu, 1.5f, true);
    }

    // Shot flight launch shockwave ring.
    bool spawned_shot_ring = false;
    if (state.session.phase == FieldSessionPhase::shot_flight_pending &&
        prev_phase_ != std::optional<FieldSessionPhase>(FieldSessionPhase::shot_flight_pending)) {
        spawn_shockwave_ring(ball_x, ball_y, 6.0f, 44.0f * tension_scalar_, 0.45f, 0xFFD040FFu, 2.0f, true);
        spawned_shot_ring = true;
        EnvironmentLightingState env = active_environment_lighting();
        env.chromatic_pulse = std::max(env.chromatic_pulse, 0.48f);
        env.contrast_boost = std::max(env.contrast_boost, 0.30f);
        environment_lights_.upsert(kEnvironmentEntityId, env);
    }

    for (const MatchEvent& ev : events) {
        if (ev.presentation.kind == ControlPresentationKind::script) {
            const std::uint8_t script_id = ev.presentation.id;
            const bool is_dramatic_beat =
                script_id == 10u || script_id == 12u || script_id == 50u || script_id == 69u;
            if (is_dramatic_beat) {
                CameraImpulse cam = active_camera_impulse();
                cam.trauma = clamp01(cam.trauma + (script_id == 12u ? 0.85f : 0.55f));
                cam.zoom_bias = (script_id == 50u || script_id == 10u) ? 0.12f : 0.08f;
                camera_impulses_.upsert(kCameraEntityId, cam);

                EnvironmentLightingState env = active_environment_lighting();
                env.flash_alpha = std::max(env.flash_alpha, script_id == 12u ? 0.65f : 0.35f);
                env.vignette_boost = std::max(env.vignette_boost, 0.25f);
                environment_lights_.upsert(kEnvironmentEntityId, env);

                const EntityId owner_entity =
                    (field.ball_owner >= 1u && field.ball_owner <= 21u)
                        ? (kFieldPlayerEntityBase + static_cast<EntityId>(field.ball_owner))
                        : kBallEntityId;
                boss_auras_.upsert(owner_entity, BossMomentAura{
                    true, field.ball_owner, static_cast<std::uint8_t>(script_id == 12u ? 2u : 1u),
                    1.0f, 4.0f, 0.0f, 36.0f, 0xFFD700FFu, 0x38B0FFFFu
                });
                if (owner_entity != kBallEntityId) {
                    point_lights_.upsert(owner_entity, PointLight2D{
                        0.0f, 0.0f, 56.0f, 1.35f, 1.0f, 0.85f, 0.40f, true
                    });
                }

                if (!spawned_shot_ring && (script_id == 50u || script_id == 10u || script_id == 12u)) {
                    spawn_shockwave_ring(
                        ball_x, ball_y, 6.0f, 44.0f * tension_scalar_, 0.45f,
                        script_id == 12u ? 0xFFE860FFu : 0xFFA840FFu, 2.0f, true);
                    spawned_shot_ring = true;
                }

                ParticleEmitter2D burst{};
                burst.lifetime_sec = 0.45f;
                burst.speed_min = 18.0f;
                burst.speed_max = 64.0f;
                burst.size_px = 2.0f;
                burst.additive = true;
                spawn_particle_burst(ball_x, ball_y, 16u, burst);
            }
        }
    }

    if (state.session.phase == FieldSessionPhase::goal_celebration_pending) {
        EnvironmentLightingState env = active_environment_lighting();
        env.flash_alpha = std::max(env.flash_alpha, 0.80f);
        env.chromatic_pulse = std::max(env.chromatic_pulse, 0.85f);
        env.contrast_boost = std::max(env.contrast_boost, 0.55f);
        environment_lights_.upsert(kEnvironmentEntityId, env);

        if (prev_phase_ != std::optional<FieldSessionPhase>(FieldSessionPhase::goal_celebration_pending)) {
            spawn_shockwave_ring(ball_x, ball_y, 8.0f, 64.0f * tension_scalar_, 0.65f, 0xFFE860FFu, 2.5f, true);
        }

        ParticleEmitter2D goal_burst{};
        goal_burst.lifetime_sec = 0.75f;
        goal_burst.speed_min = 24.0f;
        goal_burst.speed_max = 96.0f;
        goal_burst.size_px = 3.0f;
        goal_burst.color_start_rgba = 0xFFE860FFu;
        goal_burst.color_end_rgba = 0xFF602000u;
        goal_burst.additive = true;
        spawn_particle_burst(ball_x, ball_y, 24u, goal_burst);
    }

    if (lighting_schedule_.enabled && lighting_schedule_.count > 0u) {
        const float rem = static_cast<float>(state.session.current.clock.remaining);
        const float denom = rem > 180.0f ? 210.0f : 180.0f;
        const float pct = std::clamp(((denom - rem) / denom) * 100.0f, 0.0f, 100.0f);
        apply_lighting_schedule_progress(pct, true);
    }

    // Gently pulse stadium floodlight SpotLight2Ds when match tension rises > 1.0 (non-compounding).
    if (tension_scalar_ > 1.001f) {
        const float pulse =
            1.0f + (tension_scalar_ - 1.0f) * (0.5f + 0.5f * std::sin(static_cast<float>(sync_count_) * 0.25f));
        const float sched_mult = lighting_schedule_.enabled ? 1.0f : 1.0f;
        (void)sched_mult;
        for (std::uint32_t slot = 0u; slot < 4u; ++slot) {
            const EntityId fid = kStadiumFloodlightEntityBase + slot;
            if (const auto idx = spot_lights_.find_index(fid)) {
                if (lighting_schedule_.enabled) {
                    spot_lights_.intensity[*idx] = std::max(0.0f, spot_lights_.intensity[*idx] * pulse);
                } else {
                    spot_lights_.intensity[*idx] = std::max(0.0f, base_floodlight_intensities_[slot] * pulse);
                }
            }
        }
    }

    prev_pass_stage_ = state.pass_stage;
    prev_phase_ = state.session.phase;
    prev_ball_owner_ = field.ball_owner;

    update_peak_counters();
    step_presentation(dt_sec);
}

void PresentationEcsWorld::sync_from_step_result(
    const MatchStepResult& result,
    float dt_sec,
    bool allow_rebirth_fx) {
    sync_from_simulation(result.state, result.events, dt_sec, allow_rebirth_fx);
}

bool PresentationEcsWorld::apply_weather_effect(
    StadiumWeatherKind kind,
    float intensity,
    bool allow_rebirth_fx) {
    if (!allow_rebirth_fx) {
        return false;
    }
    const float clamped = clamp01(intensity);
    const StadiumWeatherKind prev_kind = weather_.kind;
    const float prev_intensity = weather_.intensity;
    const EnvironmentLightingState cur_env = active_environment_lighting();
    const bool initial_clear =
        (prev_kind == StadiumWeatherKind::clear && prev_intensity <= 0.001f && !weather_cross_fade_.active);
    const float cur_wind_x = initial_clear ? 0.0f : weather_.wind_x;
    const float cur_wind_y = initial_clear ? 0.0f : weather_.wind_y;

    weather_.kind = kind;
    weather_.intensity = clamped;
    weather_.phase_sec = 0.0f;

    const std::uint32_t keep_floodlights =
        (kind == StadiumWeatherKind::night_championship)
            ? 4u
            : ((kind == StadiumWeatherKind::dusk_sunset) ? 2u : 0u);
    for (std::uint32_t fi = keep_floodlights; fi < 4u; ++fi) {
        spot_lights_.remove(kStadiumFloodlightEntityBase + fi);
    }

    const auto spawn_corner_floodlight = [&](
        std::uint32_t slot,
        float px,
        float py,
        float target_x,
        float target_y,
        float half_angle,
        float softness,
        float range,
        float strength,
        float lr,
        float lg,
        float lb) {
        const EntityId fid = kStadiumFloodlightEntityBase + slot;
        transforms_.upsert(fid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 5u});
        const float dir = std::atan2(target_y - py, target_x - px);
        const float eff_strength = strength * clamped;
        if (slot < 4u) {
            base_floodlight_intensities_[slot] = eff_strength;
        }
        spot_lights_.upsert(fid, SpotLight2D{
            0.0f, 0.0f, dir, half_angle, softness, range, eff_strength, lr, lg, lb, true
        });
    };

    EnvironmentLightingState target_env = cur_env;
    float target_wind_x = cur_wind_x;
    float target_wind_y = cur_wind_y;
    switch (kind) {
        case StadiumWeatherKind::clear:
            target_wind_x = 0.0f;
            target_wind_y = 0.0f;
            target_env.ambient_r = 1.0f;
            target_env.ambient_g = 1.0f;
            target_env.ambient_b = 1.0f;
            target_env.ambient_intensity = 1.0f;
            target_env.desaturate = 0.0f;
            target_env.vignette_boost = 0.0f;
            break;
        case StadiumWeatherKind::stadium_rain:
            target_wind_x = -36.0f * clamped;
            target_wind_y = 24.0f * clamped;
            target_env.ambient_r = 0.65f;
            target_env.ambient_g = 0.75f;
            target_env.ambient_b = 0.95f;
            target_env.ambient_intensity = 0.78f;
            target_env.desaturate = 0.18f * clamped;
            target_env.vignette_boost = 0.20f * clamped;
            for (std::uint32_t i = 0u; i < 24u; ++i) {
                append_particle_bounded(
                    next_unit_float() * 256.0f,
                    next_unit_float() * 200.0f,
                    target_wind_x,
                    180.0f + next_unit_float() * 80.0f,
                    0.65f,
                    1.5f,
                    0x90C8FFFFu,
                    0x5088D880u,
                    false,
                    0.0f);
            }
            break;
        case StadiumWeatherKind::dusk_floodlights:
            target_wind_x = 0.0f;
            target_wind_y = 0.0f;
            target_env.ambient_r = 0.58f;
            target_env.ambient_g = 0.52f;
            target_env.ambient_b = 0.72f;
            target_env.ambient_intensity = 0.70f;
            target_env.desaturate = 0.0f;
            target_env.vignette_boost = 0.30f * clamped;
            break;
        case StadiumWeatherKind::golden_overdrive:
            target_wind_x = 0.0f;
            target_wind_y = 0.0f;
            target_env.ambient_r = 1.15f;
            target_env.ambient_g = 0.96f;
            target_env.ambient_b = 0.72f;
            target_env.ambient_intensity = 1.05f;
            target_env.desaturate = 0.0f;
            target_env.vignette_boost = 0.25f * clamped;
            break;
        case StadiumWeatherKind::stadium_snow:
            target_wind_x = -12.0f * clamped;
            target_wind_y = 6.0f * clamped;
            target_env.ambient_r = 0.84f;
            target_env.ambient_g = 0.90f;
            target_env.ambient_b = 1.05f;
            target_env.ambient_intensity = 0.88f;
            target_env.desaturate = 0.10f * clamped;
            target_env.vignette_boost = 0.15f * clamped;
            for (std::uint32_t i = 0u; i < 28u; ++i) {
                append_particle_bounded(
                    next_unit_float() * 256.0f,
                    next_unit_float() * 220.0f,
                    target_wind_x + (next_unit_float() - 0.5f) * 16.0f,
                    28.0f + next_unit_float() * 26.0f,
                    2.4f,
                    2.0f + next_unit_float() * 1.5f,
                    0xF4FAFFFFu,
                    0xC8E4FF60u,
                    false,
                    0.0f);
            }
            break;
        case StadiumWeatherKind::dusk_sunset:
            target_wind_x = 8.0f * clamped;
            target_wind_y = 0.0f;
            target_env.ambient_r = 1.18f;
            target_env.ambient_g = 0.78f;
            target_env.ambient_b = 0.56f;
            target_env.ambient_intensity = 0.86f;
            target_env.desaturate = 0.05f * clamped;
            target_env.vignette_boost = 0.28f * clamped;
            spawn_corner_floodlight(
                0u, 16.0f, 16.0f, 128.0f, 120.0f, 0.58f, 0.40f, 220.0f, 0.85f, 1.0f, 0.75f, 0.50f);
            spawn_corner_floodlight(
                1u, 240.0f, 16.0f, 128.0f, 120.0f, 0.58f, 0.40f, 220.0f, 0.85f, 1.0f, 0.75f, 0.50f);
            break;
        case StadiumWeatherKind::night_championship:
            target_wind_x = 0.0f;
            target_wind_y = 0.0f;
            target_env.ambient_r = 0.48f;
            target_env.ambient_g = 0.54f;
            target_env.ambient_b = 0.76f;
            target_env.ambient_intensity = 0.72f;
            target_env.desaturate = 0.04f * clamped;
            target_env.vignette_boost = 0.34f * clamped;
            spawn_corner_floodlight(
                0u, 12.0f, 12.0f, 128.0f, 120.0f, 0.52f, 0.35f, 240.0f, 1.35f, 0.94f, 0.97f, 1.0f);
            spawn_corner_floodlight(
                1u, 244.0f, 12.0f, 128.0f, 120.0f, 0.52f, 0.35f, 240.0f, 1.35f, 0.94f, 0.97f, 1.0f);
            spawn_corner_floodlight(
                2u, 12.0f, 228.0f, 128.0f, 120.0f, 0.52f, 0.35f, 240.0f, 1.15f, 0.90f, 0.95f, 1.0f);
            spawn_corner_floodlight(
                3u, 244.0f, 228.0f, 128.0f, 120.0f, 0.52f, 0.35f, 240.0f, 1.15f, 0.90f, 0.95f, 1.0f);
            break;
        case StadiumWeatherKind::fog_derby:
            target_wind_x = 6.0f * clamped;
            target_wind_y = 2.0f * clamped;
            target_env.ambient_r = 0.78f;
            target_env.ambient_g = 0.84f;
            target_env.ambient_b = 0.88f;
            target_env.ambient_intensity = 0.75f;
            target_env.desaturate = 0.25f * clamped;
            target_env.vignette_boost = 0.28f * clamped;
            if (clamped > 0.01f) {
                for (std::uint32_t i = 0u; i < 16u; ++i) {
                    append_particle_bounded(
                        next_unit_float() * 256.0f,
                        next_unit_float() * 220.0f,
                        target_wind_x + (next_unit_float() - 0.5f) * 6.0f,
                        target_wind_y + (next_unit_float() - 0.5f) * 4.0f,
                        1.8f,
                        5.5f + next_unit_float() * 3.5f,
                        0xD8E2EC38u,
                        0xB8C6D410u,
                        false,
                        0.0f);
                }
            }
            break;
    }

    env_morph_ = EnvironmentLightingMorphState{};
    target_ambient_rig_ = make_ambient_light_rig_preset(ambient_light_rig_for_weather(kind));
    const bool changed =
        (kind != prev_kind) ||
        (std::fabs(clamped - prev_intensity) >= 1e-4f) ||
        weather_cross_fade_.active;
    if (changed) {
        start_ambient_rig_ = active_ambient_rig_;
        weather_cross_fade_.active = true;
        weather_cross_fade_.from_kind = prev_kind;
        weather_cross_fade_.to_kind = kind;
        weather_cross_fade_.elapsed_sec = 0.0f;
        weather_cross_fade_.duration_sec = kWeatherCrossFadeDurationSec;
        weather_cross_fade_.start_ambient_r = cur_env.ambient_r;
        weather_cross_fade_.start_ambient_g = cur_env.ambient_g;
        weather_cross_fade_.start_ambient_b = cur_env.ambient_b;
        weather_cross_fade_.start_ambient_intensity = cur_env.ambient_intensity;
        weather_cross_fade_.start_desaturate = cur_env.desaturate;
        weather_cross_fade_.start_vignette_boost = cur_env.vignette_boost;
        weather_cross_fade_.start_wind_x = cur_wind_x;
        weather_cross_fade_.start_wind_y = cur_wind_y;
        weather_cross_fade_.target_ambient_r = target_env.ambient_r;
        weather_cross_fade_.target_ambient_g = target_env.ambient_g;
        weather_cross_fade_.target_ambient_b = target_env.ambient_b;
        weather_cross_fade_.target_ambient_intensity = target_env.ambient_intensity;
        weather_cross_fade_.target_desaturate = target_env.desaturate;
        weather_cross_fade_.target_vignette_boost = target_env.vignette_boost;
        weather_cross_fade_.target_wind_x = target_wind_x;
        weather_cross_fade_.target_wind_y = target_wind_y;
        weather_.wind_x = cur_wind_x;
        weather_.wind_y = cur_wind_y;
        environment_lights_.upsert(kEnvironmentEntityId, cur_env);
    } else {
        weather_.wind_x = target_wind_x;
        weather_.wind_y = target_wind_y;
        start_ambient_rig_ = target_ambient_rig_;
        active_ambient_rig_ = target_ambient_rig_;
        environment_lights_.upsert(kEnvironmentEntityId, target_env);
    }
    return true;
}

void PresentationEcsWorld::step_presentation(float dt_sec) {
    if (!std::isfinite(dt_sec) || dt_sec <= 0.0f) {
        return;
    }

    if (weather_.kind == StadiumWeatherKind::stadium_rain && weather_.intensity > 0.01f) {
        weather_.phase_sec += dt_sec;
        const std::uint32_t drops = static_cast<std::uint32_t>(std::max(1.0f, std::round(4.0f * weather_.intensity)));
        for (std::uint32_t i = 0u; i < drops; ++i) {
            append_particle_bounded(
                next_unit_float() * 256.0f,
                next_unit_float() * 24.0f,
                weather_.wind_x,
                180.0f + next_unit_float() * 80.0f,
                0.65f,
                1.5f,
                0x90C8FFFFu,
                0x5088D880u,
                false,
                0.0f);
        }
    } else if (weather_.kind == StadiumWeatherKind::stadium_snow && weather_.intensity > 0.01f) {
        weather_.phase_sec += dt_sec;
        const std::uint32_t flakes = static_cast<std::uint32_t>(std::max(1.0f, std::round(3.0f * weather_.intensity)));
        for (std::uint32_t i = 0u; i < flakes; ++i) {
            const float sway = std::sin(weather_.phase_sec * 2.2f + next_unit_float() * 6.28f) * 14.0f;
            append_particle_bounded(
                next_unit_float() * 256.0f,
                next_unit_float() * 16.0f,
                weather_.wind_x + sway,
                28.0f + next_unit_float() * 26.0f,
                2.4f,
                2.0f + next_unit_float() * 1.5f,
                0xF4FAFFFFu,
                0xC8E4FF60u,
                false,
                0.0f);
        }
    } else if (weather_.kind == StadiumWeatherKind::fog_derby && weather_.intensity > 0.01f) {
        weather_.phase_sec += dt_sec;
        const std::uint32_t wisps = static_cast<std::uint32_t>(std::max(1.0f, std::round(2.0f * weather_.intensity)));
        for (std::uint32_t i = 0u; i < wisps; ++i) {
            append_particle_bounded(
                next_unit_float() * 256.0f,
                next_unit_float() * 220.0f,
                weather_.wind_x + (next_unit_float() - 0.5f) * 6.0f,
                weather_.wind_y + (next_unit_float() - 0.5f) * 4.0f,
                1.8f,
                5.5f + next_unit_float() * 3.5f,
                0xD8E2EC38u,
                0xB8C6D410u,
                false,
                0.0f);
        }
    }

    // 1. Integrate Velocity2D onto matching Transform2D entities.
    for (std::size_t i = 0u; i < velocities_.size(); ++i) {
        const EntityId entity = velocities_.entities[i];
        const auto tx_idx = transforms_.find_index(entity);
        if (tx_idx.has_value()) {
            const std::size_t ti = *tx_idx;
            transforms_.x[ti] += velocities_.vx[i] * dt_sec;
            transforms_.y[ti] += velocities_.vy[i] * dt_sec;
        }
        const float damp = std::max(0.0f, 1.0f - velocities_.damping[i] * dt_sec);
        velocities_.vx[i] *= damp;
        velocities_.vy[i] *= damp;
    }

    // 2. Step emitters -> particles.
    for (std::size_t i = 0u; i < emitters_.size(); ++i) {
        if (emitters_.active[i] == 0u) {
            continue;
        }
        const EntityId entity = emitters_.entities[i];
        const auto tx = transforms_.read(entity);
        const float ox = tx.has_value() ? tx->x : 0.0f;
        const float oy = tx.has_value() ? tx->y : 0.0f;
        emitters_.burst_remaining[i] += emitters_.spawn_rate_hz[i] * dt_sec;
        const std::uint32_t emit_count = static_cast<std::uint32_t>(
            std::max(0.0f, std::floor(emitters_.burst_remaining[i])));
        if (emit_count > 0u) {
            emitters_.burst_remaining[i] -= static_cast<float>(emit_count);
            const ParticleEmitter2D spec{
                emitters_.spawn_rate_hz[i], emitters_.burst_remaining[i],
                emitters_.lifetime_sec[i], emitters_.speed_min[i], emitters_.speed_max[i],
                emitters_.spread_rad[i], emitters_.size_px[i], emitters_.color_start_rgba[i],
                emitters_.color_end_rgba[i], emitters_.additive[i] != 0u, true,
                emitters_.gravity[i]
            };
            spawn_particle_burst(ox, oy, emit_count, spec);
        }
    }

    // 3. Step active particles in cache-contiguous SoA loops and swap-pop expired ones.
    std::size_t p = 0u;
    while (p < particles_.size()) {
        particles_.age_sec[p] += dt_sec;
        if (particles_.age_sec[p] >= particles_.lifetime_sec[p]) {
            swap_pop(particles_.x, p);
            swap_pop(particles_.y, p);
            swap_pop(particles_.vx, p);
            swap_pop(particles_.vy, p);
            swap_pop(particles_.age_sec, p);
            swap_pop(particles_.lifetime_sec, p);
            swap_pop(particles_.size_px, p);
            swap_pop(particles_.color_start_rgba, p);
            swap_pop(particles_.color_end_rgba, p);
            swap_pop(particles_.additive, p);
            swap_pop(particles_.gravity, p);
            continue;
        }
        particles_.vy[p] += particles_.gravity[p] * dt_sec;
        if ((weather_.kind == StadiumWeatherKind::stadium_snow ||
             weather_.kind == StadiumWeatherKind::stadium_rain ||
             weather_.kind == StadiumWeatherKind::fog_derby) &&
            particles_.additive[p] == 0u) {
            const float flutter = (weather_.kind == StadiumWeatherKind::stadium_snow)
                ? (std::sin(weather_.phase_sec * 2.5f + particles_.age_sec[p] * 4.0f) * 8.0f)
                : 0.0f;
            particles_.x[p] += (particles_.vx[p] + weather_.wind_x * 0.25f + flutter) * dt_sec;
            particles_.y[p] += (particles_.vy[p] + weather_.wind_y * 0.25f) * dt_sec;
        } else {
            particles_.x[p] += particles_.vx[p] * dt_sec;
            particles_.y[p] += particles_.vy[p] * dt_sec;
        }
        ++p;
    }

    // 4. Decay camera trauma and compute deterministic jitter offsets.
    for (std::size_t i = 0u; i < camera_impulses_.size(); ++i) {
        const float next_trauma = clamp01(camera_impulses_.trauma[i] - camera_impulses_.decay_per_sec[i] * dt_sec);
        camera_impulses_.trauma[i] = next_trauma;
        const float mag = next_trauma * next_trauma * 6.0f;
        camera_impulses_.shake_x[i] = (next_unit_float() * 2.0f - 1.0f) * mag;
        camera_impulses_.shake_y[i] = (next_unit_float() * 2.0f - 1.0f) * mag;
        camera_impulses_.zoom_bias[i] *= std::max(0.0f, 1.0f - 3.0f * dt_sec);
    }

    // 5. Decay environment flash, vignette boost, chromatic pulse, and contrast boost.
    for (std::size_t i = 0u; i < environment_lights_.size(); ++i) {
        environment_lights_.flash_alpha[i] = clamp01(environment_lights_.flash_alpha[i] - 2.5f * dt_sec);
        environment_lights_.vignette_boost[i] = clamp01(environment_lights_.vignette_boost[i] - 0.8f * dt_sec);
        environment_lights_.chromatic_pulse[i] = clamp01(environment_lights_.chromatic_pulse[i] - 2.8f * dt_sec);
        environment_lights_.contrast_boost[i] = clamp01(environment_lights_.contrast_boost[i] - 1.6f * dt_sec);
    }

    // 5b. Advance deterministic ~30-frame weather cross-fade envelope (0 heap allocs).
    if (weather_cross_fade_.active) {
        weather_cross_fade_.elapsed_sec += dt_sec;
        const float dur = std::max(0.001f, weather_cross_fade_.duration_sec);
        const bool finished = weather_cross_fade_.elapsed_sec >= (dur - 1e-4f);
        const float raw_t = finished ? 1.0f : clamp01(weather_cross_fade_.elapsed_sec / dur);
        const float s = raw_t * raw_t * (3.0f - 2.0f * raw_t);
        auto lerp_cf = [s](float a, float b) noexcept { return a + (b - a) * s; };

        weather_.wind_x = lerp_cf(weather_cross_fade_.start_wind_x, weather_cross_fade_.target_wind_x);
        weather_.wind_y = lerp_cf(weather_cross_fade_.start_wind_y, weather_cross_fade_.target_wind_y);

        if (const auto env_idx = environment_lights_.find_index(kEnvironmentEntityId)) {
            const std::size_t ei = *env_idx;
            environment_lights_.ambient_r[ei] = lerp_cf(
                weather_cross_fade_.start_ambient_r, weather_cross_fade_.target_ambient_r);
            environment_lights_.ambient_g[ei] = lerp_cf(
                weather_cross_fade_.start_ambient_g, weather_cross_fade_.target_ambient_g);
            environment_lights_.ambient_b[ei] = lerp_cf(
                weather_cross_fade_.start_ambient_b, weather_cross_fade_.target_ambient_b);
            environment_lights_.ambient_intensity[ei] = lerp_cf(
                weather_cross_fade_.start_ambient_intensity, weather_cross_fade_.target_ambient_intensity);
            environment_lights_.desaturate[ei] = lerp_cf(
                weather_cross_fade_.start_desaturate, weather_cross_fade_.target_desaturate);
            environment_lights_.vignette_boost[ei] = std::max(
                environment_lights_.vignette_boost[ei],
                lerp_cf(weather_cross_fade_.start_vignette_boost, weather_cross_fade_.target_vignette_boost));
        }
        if (finished) {
            active_ambient_rig_ = target_ambient_rig_;
            weather_cross_fade_.active = false;
        } else {
            active_ambient_rig_ = interpolate_ambient_light_rig(
                start_ambient_rig_, target_ambient_rig_, s);
        }
    }

    // 5c. Advance fixed-step 60Hz shader uniform morph interpolation (0 heap allocs).
    if (shader_morph_.active) {
        constexpr float kFixedStep60HzSec = 1.0f / 60.0f;
        constexpr float kTickEps = 1e-5f;
        shader_morph_.tick_accum_sec += dt_sec;
        while (shader_morph_.active &&
               (shader_morph_.tick_accum_sec + kTickEps) >= kFixedStep60HzSec) {
            shader_morph_.tick_accum_sec =
                std::max(0.0f, shader_morph_.tick_accum_sec - kFixedStep60HzSec);
            if (shader_morph_.tick_accum_sec < 1e-6f) {
                shader_morph_.tick_accum_sec = 0.0f;
            }
            if (shader_morph_.morph_frames_remaining <= 1u ||
                shader_morph_.morph_frames_total == 0u) {
                shader_morph_.morph_frames_remaining = 0u;
                shader_tuning_ = shader_morph_.target_uniforms;
                shader_morph_.active = false;
                shader_morph_.tick_accum_sec = 0.0f;
                break;
            }
            --shader_morph_.morph_frames_remaining;
            const std::uint32_t completed =
                static_cast<std::uint32_t>(shader_morph_.morph_frames_total) -
                static_cast<std::uint32_t>(shader_morph_.morph_frames_remaining);
            const float t = static_cast<float>(completed) /
                            static_cast<float>(shader_morph_.morph_frames_total);
            shader_tuning_.bloom_boost = std::clamp(
                shader_morph_.start_uniforms.bloom_boost +
                    (shader_morph_.target_uniforms.bloom_boost -
                     shader_morph_.start_uniforms.bloom_boost) * t,
                0.0f, 2.0f);
            shader_tuning_.vignette_strength = std::clamp(
                shader_morph_.start_uniforms.vignette_strength +
                    (shader_morph_.target_uniforms.vignette_strength -
                     shader_morph_.start_uniforms.vignette_strength) * t,
                0.0f, 1.0f);
            shader_tuning_.grade_warmth = std::clamp(
                shader_morph_.start_uniforms.grade_warmth +
                    (shader_morph_.target_uniforms.grade_warmth -
                     shader_morph_.start_uniforms.grade_warmth) * t,
                -1.0f, 1.0f);
        }
    }

    // 5d. Advance fixed-step 60Hz environment lighting / ambient light-rig morph (0 heap allocs).
    if (env_morph_.active) {
        constexpr float kFixedStep60HzSec = 1.0f / 60.0f;
        constexpr float kTickEps = 1e-5f;
        env_morph_.tick_accum_sec += dt_sec;
        while (env_morph_.active &&
               (env_morph_.tick_accum_sec + kTickEps) >= kFixedStep60HzSec) {
            env_morph_.tick_accum_sec =
                std::max(0.0f, env_morph_.tick_accum_sec - kFixedStep60HzSec);
            if (env_morph_.tick_accum_sec < 1e-6f) {
                env_morph_.tick_accum_sec = 0.0f;
            }
            if (env_morph_.morph_frames_remaining <= 1u ||
                env_morph_.morph_frames_total == 0u) {
                env_morph_.morph_frames_remaining = 0u;
                environment_lights_.upsert(kEnvironmentEntityId, env_morph_.target_env);
                if (env_morph_.has_target_rig) {
                    active_ambient_rig_ = env_morph_.target_rig;
                    start_ambient_rig_ = env_morph_.target_rig;
                    target_ambient_rig_ = env_morph_.target_rig;
                }
                env_morph_.active = false;
                env_morph_.tick_accum_sec = 0.0f;
                break;
            }
            --env_morph_.morph_frames_remaining;
            const std::uint32_t completed =
                static_cast<std::uint32_t>(env_morph_.morph_frames_total) -
                static_cast<std::uint32_t>(env_morph_.morph_frames_remaining);
            const float t = static_cast<float>(completed) /
                            static_cast<float>(env_morph_.morph_frames_total);
            auto lerp_env = [t](float a, float b) noexcept {
                return a + (b - a) * t;
            };
            EnvironmentLightingState cur{};
            cur.ambient_r = lerp_env(env_morph_.start_env.ambient_r, env_morph_.target_env.ambient_r);
            cur.ambient_g = lerp_env(env_morph_.start_env.ambient_g, env_morph_.target_env.ambient_g);
            cur.ambient_b = lerp_env(env_morph_.start_env.ambient_b, env_morph_.target_env.ambient_b);
            cur.ambient_intensity = lerp_env(
                env_morph_.start_env.ambient_intensity, env_morph_.target_env.ambient_intensity);
            cur.flash_alpha = lerp_env(env_morph_.start_env.flash_alpha, env_morph_.target_env.flash_alpha);
            cur.flash_r = lerp_env(env_morph_.start_env.flash_r, env_morph_.target_env.flash_r);
            cur.flash_g = lerp_env(env_morph_.start_env.flash_g, env_morph_.target_env.flash_g);
            cur.flash_b = lerp_env(env_morph_.start_env.flash_b, env_morph_.target_env.flash_b);
            cur.vignette_boost = lerp_env(
                env_morph_.start_env.vignette_boost, env_morph_.target_env.vignette_boost);
            cur.desaturate = lerp_env(env_morph_.start_env.desaturate, env_morph_.target_env.desaturate);
            cur.chromatic_pulse = lerp_env(
                env_morph_.start_env.chromatic_pulse, env_morph_.target_env.chromatic_pulse);
            cur.contrast_boost = lerp_env(
                env_morph_.start_env.contrast_boost, env_morph_.target_env.contrast_boost);
            environment_lights_.upsert(kEnvironmentEntityId, cur);
            if (env_morph_.has_target_rig) {
                active_ambient_rig_ = interpolate_ambient_light_rig(
                    env_morph_.start_rig, env_morph_.target_rig, t);
            }
        }
    }

    // 5e. Advance fixed-step 60Hz HD-2D camera smoothstep morph interpolation (0 heap allocs).
    if (hd2d_camera_morph_.active) {
        constexpr float kFixedStep60HzSec = 1.0f / 60.0f;
        constexpr float kTickEps = 1e-5f;
        hd2d_camera_morph_.tick_accum_sec += dt_sec;
        while (hd2d_camera_morph_.active &&
               (hd2d_camera_morph_.tick_accum_sec + kTickEps) >= kFixedStep60HzSec) {
            hd2d_camera_morph_.tick_accum_sec =
                std::max(0.0f, hd2d_camera_morph_.tick_accum_sec - kFixedStep60HzSec);
            if (hd2d_camera_morph_.tick_accum_sec < 1e-6f) {
                hd2d_camera_morph_.tick_accum_sec = 0.0f;
            }
            if (hd2d_camera_morph_.morph_frames_remaining <= 1u ||
                hd2d_camera_morph_.morph_frames_total == 0u) {
                hd2d_camera_morph_.morph_frames_remaining = 0u;
                if (hd2d_camera_morph_.morph_camera) {
                    hd2d_camera_ = unpack_hd2d_camera(hd2d_camera_morph_.target_camera);
                }
                if (hd2d_camera_morph_.morph_rim) {
                    sprite_rim_ = unpack_sprite_rim_morph(hd2d_camera_morph_.target_rim);
                }
                if (hd2d_camera_morph_.morph_dof_bloom) {
                    dof_bloom_ = unpack_dof_bloom(hd2d_camera_morph_.target_dof_bloom);
                }
                if (hd2d_camera_morph_.morph_color_grade) {
                    color_grade_ = unpack_color_grade(hd2d_camera_morph_.target_color_grade);
                }
                hd2d_camera_morph_.active = false;
                hd2d_camera_morph_.morph_camera = false;
                hd2d_camera_morph_.morph_rim = false;
                hd2d_camera_morph_.morph_dof_bloom = false;
                hd2d_camera_morph_.morph_color_grade = false;
                hd2d_camera_morph_.tick_accum_sec = 0.0f;
                break;
            }
            --hd2d_camera_morph_.morph_frames_remaining;
            const std::uint32_t completed =
                static_cast<std::uint32_t>(hd2d_camera_morph_.morph_frames_total) -
                static_cast<std::uint32_t>(hd2d_camera_morph_.morph_frames_remaining);
            const float t = static_cast<float>(completed) /
                            static_cast<float>(hd2d_camera_morph_.morph_frames_total);
            const float s = t * t * (3.0f - 2.0f * t);
            auto lerp_f = [s](float a, float b) noexcept {
                return a + (b - a) * s;
            };
            if (hd2d_camera_morph_.morph_camera) {
                const RenderPerspectiveCameraSpec start_cam =
                    unpack_hd2d_camera(hd2d_camera_morph_.start_camera);
                const RenderPerspectiveCameraSpec target_cam =
                    unpack_hd2d_camera(hd2d_camera_morph_.target_camera);
                RenderPerspectiveCameraSpec cur{};
                cur.pitch_tilt_deg = lerp_f(
                    start_cam.pitch_tilt_deg,
                    target_cam.pitch_tilt_deg);
                cur.fov_deg = lerp_f(
                    start_cam.fov_deg,
                    target_cam.fov_deg);
                cur.camera_height = lerp_f(
                    start_cam.camera_height,
                    target_cam.camera_height);
                cur.dof_focal_distance = lerp_f(
                    start_cam.dof_focal_distance,
                    target_cam.dof_focal_distance);
                cur.dof_strength = lerp_f(
                    start_cam.dof_strength,
                    target_cam.dof_strength);
                cur.horizon_fog_density = lerp_f(
                    start_cam.horizon_fog_density,
                    target_cam.horizon_fog_density);
                cur.ground_shadow_strength = lerp_f(
                    start_cam.ground_shadow_strength,
                    target_cam.ground_shadow_strength);
                cur.shadow_softness = lerp_f(
                    start_cam.shadow_softness,
                    target_cam.shadow_softness);
                cur.ambient_contrast = lerp_f(
                    start_cam.ambient_contrast,
                    target_cam.ambient_contrast);
                hd2d_camera_ = sanitize_render_perspective_camera(cur);
            }
            if (hd2d_camera_morph_.morph_rim) {
                const RenderSpriteRimSpec start_rim =
                    unpack_sprite_rim_morph(hd2d_camera_morph_.start_rim);
                const RenderSpriteRimSpec target_rim =
                    unpack_sprite_rim_morph(hd2d_camera_morph_.target_rim);
                RenderSpriteRimSpec cur_rim{};
                cur_rim.intensity = lerp_f(start_rim.intensity, target_rim.intensity);
                cur_rim.thickness_px = lerp_f(start_rim.thickness_px, target_rim.thickness_px);
                cur_rim.r = lerp_f(start_rim.r, target_rim.r);
                cur_rim.g = lerp_f(start_rim.g, target_rim.g);
                cur_rim.b = lerp_f(start_rim.b, target_rim.b);
                const float delta_deg = std::fmod(
                    (target_rim.angle_deg - start_rim.angle_deg) + 540.0f,
                    360.0f) - 180.0f;
                cur_rim.angle_deg = start_rim.angle_deg + delta_deg * s;
                sprite_rim_ = sanitize_render_sprite_rim(cur_rim);
            }
            if (hd2d_camera_morph_.morph_dof_bloom) {
                const RenderDofBloomSpec start_db =
                    unpack_dof_bloom(hd2d_camera_morph_.start_dof_bloom);
                const RenderDofBloomSpec target_db =
                    unpack_dof_bloom(hd2d_camera_morph_.target_dof_bloom);
                RenderDofBloomSpec cur_db{};
                cur_db.focal_y = lerp_f(start_db.focal_y, target_db.focal_y);
                cur_db.focal_band = lerp_f(start_db.focal_band, target_db.focal_band);
                cur_db.bloom_threshold = lerp_f(start_db.bloom_threshold, target_db.bloom_threshold);
                cur_db.bloom_knee = lerp_f(start_db.bloom_knee, target_db.bloom_knee);
                dof_bloom_ = sanitize_render_dof_bloom(cur_db);
            }
            if (hd2d_camera_morph_.morph_color_grade) {
                const RenderColorGradeSpec start_cg =
                    unpack_color_grade(hd2d_camera_morph_.start_color_grade);
                const RenderColorGradeSpec target_cg =
                    unpack_color_grade(hd2d_camera_morph_.target_color_grade);
                RenderColorGradeSpec cur_cg{};
                cur_cg.vignette_strength = lerp_f(start_cg.vignette_strength, target_cg.vignette_strength);
                cur_cg.shadow_tint_r = lerp_f(start_cg.shadow_tint_r, target_cg.shadow_tint_r);
                cur_cg.shadow_tint_g = lerp_f(start_cg.shadow_tint_g, target_cg.shadow_tint_g);
                cur_cg.shadow_tint_b = lerp_f(start_cg.shadow_tint_b, target_cg.shadow_tint_b);
                cur_cg.saturation = lerp_f(start_cg.saturation, target_cg.saturation);
                cur_cg.contrast = lerp_f(start_cg.contrast, target_cg.contrast);
                color_grade_ = sanitize_render_color_grade(cur_cg);
            }
        }
    }
    if (atmosphere_morph_.active) {
        constexpr float kFixedStep60HzSec = 1.0f / 60.0f;
        constexpr float kTickEps = 1e-5f;
        atmosphere_morph_.tick_accum_sec += dt_sec;
        while (atmosphere_morph_.active &&
               (atmosphere_morph_.tick_accum_sec + kTickEps) >= kFixedStep60HzSec) {
            atmosphere_morph_.tick_accum_sec =
                std::max(0.0f, atmosphere_morph_.tick_accum_sec - kFixedStep60HzSec);
            if (atmosphere_morph_.tick_accum_sec < 1e-6f) {
                atmosphere_morph_.tick_accum_sec = 0.0f;
            }
            if (atmosphere_morph_.morph_frames_remaining <= 1u ||
                atmosphere_morph_.morph_frames_total == 0u) {
                atmosphere_morph_.morph_frames_remaining = 0u;
                atmosphere_ = unpack_atmosphere(atmosphere_morph_.target_atmosphere);
                atmosphere_morph_.active = false;
                atmosphere_morph_.tick_accum_sec = 0.0f;
                break;
            }
            --atmosphere_morph_.morph_frames_remaining;
            const std::uint32_t completed =
                static_cast<std::uint32_t>(atmosphere_morph_.morph_frames_total) -
                static_cast<std::uint32_t>(atmosphere_morph_.morph_frames_remaining);
            const float t = static_cast<float>(completed) /
                            static_cast<float>(atmosphere_morph_.morph_frames_total);
            const float s = t * t * (3.0f - 2.0f * t);
            auto lerp_f = [s](float a, float b) noexcept {
                return a + (b - a) * s;
            };
            const RenderAtmosphereSpec start_at =
                unpack_atmosphere(atmosphere_morph_.start_atmosphere);
            const RenderAtmosphereSpec target_at =
                unpack_atmosphere(atmosphere_morph_.target_atmosphere);
            RenderAtmosphereSpec cur_at{};
            cur_at.sky_horizon_mix = lerp_f(start_at.sky_horizon_mix, target_at.sky_horizon_mix);
            cur_at.sun_shaft_intensity = lerp_f(
                start_at.sun_shaft_intensity, target_at.sun_shaft_intensity);
            const float delta_deg = std::fmod(
                (target_at.sun_azimuth_deg - start_at.sun_azimuth_deg) + 540.0f,
                360.0f) - 180.0f;
            cur_at.sun_azimuth_deg = start_at.sun_azimuth_deg + delta_deg * s;
            cur_at.weather_sheen = lerp_f(start_at.weather_sheen, target_at.weather_sheen);
            atmosphere_ = sanitize_render_atmosphere(cur_at);
        }
    }
    if (camera_track_player_.active && camera_track_.keyframe_count > 0u) {
        constexpr float kFixedStep60HzSec = 1.0f / 60.0f;
        constexpr float kTickEps = 1e-5f;
        camera_track_player_.tick_accum_sec += dt_sec;
        while (camera_track_player_.active &&
               (camera_track_player_.tick_accum_sec + kTickEps) >= kFixedStep60HzSec) {
            camera_track_player_.tick_accum_sec =
                std::max(0.0f, camera_track_player_.tick_accum_sec - kFixedStep60HzSec);
            if (camera_track_player_.tick_accum_sec < 1e-6f) {
                camera_track_player_.tick_accum_sec = 0.0f;
            }
            apply_camera_track_at_frame(
                camera_track_player_.current_frame + 1u,
                camera_track_player_.elapsed_frames + 1u);
        }
    }

    // 6. Advance BossMomentAura phase and decay intensity.
    for (std::size_t i = 0u; i < boss_auras_.size(); ++i) {
        if (boss_auras_.active[i] == 0u) {
            continue;
        }
        boss_auras_.phase_sec[i] += dt_sec;
        boss_auras_.intensity[i] = std::max(0.0f, boss_auras_.intensity[i] - 0.5f * dt_sec);
        if (boss_auras_.intensity[i] <= 0.001f) {
            boss_auras_.active[i] = 0u;
        }
    }

    // 7. Advance active ShockwaveRings and swap-pop expired rings.
    std::size_t sr = 0u;
    while (sr < shockwave_rings_.size()) {
        shockwave_rings_.age_sec[sr] += dt_sec;
        if (shockwave_rings_.age_sec[sr] >= shockwave_rings_.lifetime_sec[sr]) {
            swap_pop(shockwave_rings_.x, sr);
            swap_pop(shockwave_rings_.y, sr);
            swap_pop(shockwave_rings_.radius_start, sr);
            swap_pop(shockwave_rings_.radius_end, sr);
            swap_pop(shockwave_rings_.age_sec, sr);
            swap_pop(shockwave_rings_.lifetime_sec, sr);
            swap_pop(shockwave_rings_.thickness_px, sr);
            swap_pop(shockwave_rings_.color_rgba, sr);
            swap_pop(shockwave_rings_.additive, sr);
            continue;
        }
        ++sr;
    }

    // 8. Decay transient simulation event & cut-in focus flash / spotlight without touching static beams.
    for (const EntityId transient_pt_id :
         {kSimEventFlashPointLightEntityId, kAudioCutinPointLightEntityId}) {
        if (const auto flash_idx = point_lights_.find_index(transient_pt_id)) {
            const std::size_t fi = *flash_idx;
            point_lights_.intensity[fi] = std::max(0.0f, point_lights_.intensity[fi] - 2.4f * dt_sec);
            if (point_lights_.intensity[fi] <= 0.02f) {
                point_lights_.active[fi] = 0u;
            }
        }
    }
    for (std::size_t slot = 0u; slot < 4u; ++slot) {
        const EntityId spot_id = kSimEventSpotLightEntityBase + static_cast<EntityId>(slot);
        if (const auto sp_idx = spot_lights_.find_index(spot_id)) {
            const std::size_t si = *sp_idx;
            spot_lights_.intensity[si] = std::max(0.0f, spot_lights_.intensity[si] - 1.8f * dt_sec);
            if (spot_lights_.intensity[si] <= 0.02f) {
                spot_lights_.active[si] = 0u;
            }
        }
    }

    // 9. Animate & fade swept dual goalpost celebration SpotLight2D beams.
    if (goalpost_sweep_remaining_sec_ > 0.0f) {
        goalpost_sweep_phase_sec_ += dt_sec;
        goalpost_sweep_remaining_sec_ = std::max(0.0f, goalpost_sweep_remaining_sec_ - dt_sec);
        const float osc = std::sin(goalpost_sweep_phase_sec_ * 5.2f) * 0.42f;
        const bool keep_active = goalpost_sweep_remaining_sec_ > 0.01f;
        const float fade_rate = keep_active ? 0.35f : 2.5f;
        if (const auto lidx = spot_lights_.find_index(kGoalpostSweepSpotLeftId)) {
            const std::size_t li = *lidx;
            spot_lights_.direction_rad[li] = goalpost_sweep_base_dir_left_ + osc;
            spot_lights_.intensity[li] = std::max(0.0f, spot_lights_.intensity[li] - fade_rate * dt_sec);
            if (!keep_active && spot_lights_.intensity[li] <= 0.02f) {
                spot_lights_.active[li] = 0u;
            }
        }
        if (const auto ridx = spot_lights_.find_index(kGoalpostSweepSpotRightId)) {
            const std::size_t ri = *ridx;
            spot_lights_.direction_rad[ri] = goalpost_sweep_base_dir_right_ - osc;
            spot_lights_.intensity[ri] = std::max(0.0f, spot_lights_.intensity[ri] - fade_rate * dt_sec);
            if (!keep_active && spot_lights_.intensity[ri] <= 0.02f) {
                spot_lights_.active[ri] = 0u;
            }
        }
    } else {
        for (const EntityId gid : {kGoalpostSweepSpotLeftId, kGoalpostSweepSpotRightId}) {
            if (const auto gidx = spot_lights_.find_index(gid)) {
                const std::size_t gi = *gidx;
                if (spot_lights_.active[gi] != 0u) {
                    spot_lights_.intensity[gi] = std::max(0.0f, spot_lights_.intensity[gi] - 2.5f * dt_sec);
                    if (spot_lights_.intensity[gi] <= 0.02f) {
                        spot_lights_.active[gi] = 0u;
                    }
                }
            }
        }
    }
    update_peak_counters();
}

void PresentationEcsWorld::trigger_goalpost_celebration(
    float canvas_x,
    SimTeamSide team_side,
    float intensity,
    bool allow_rebirth_fx) {
    if (!allow_rebirth_fx) {
        return;
    }
    const float clamped = std::clamp(std::isfinite(intensity) ? intensity : 1.0f, 0.25f, 2.0f);
    const bool right_goal = canvas_x >= 128.0f;
    const float goal_x = right_goal ? 244.0f : 12.0f;
    const float inward_x = right_goal ? -1.0f : 1.0f;

    float r = 1.0f;
    float g = 0.88f;
    float b = 0.36f;
    std::uint32_t col_start = 0xFFE860FFu;
    std::uint32_t col_end = 0xFF882020u;
    if (team_side == SimTeamSide::home) {
        r = 0.32f;
        g = 0.84f;
        b = 1.0f;
        col_start = 0x48D8FFFFu;
        col_end = 0xFFE86030u;
    } else if (team_side == SimTeamSide::away) {
        r = 1.0f;
        g = 0.42f;
        b = 0.36f;
        col_start = 0xFF6050FFu;
        col_end = 0xFFC04030u;
    }

    goalpost_sweep_base_dir_left_ = std::atan2(0.75f, inward_x);
    goalpost_sweep_base_dir_right_ = std::atan2(-0.75f, inward_x);
    goalpost_sweep_remaining_sec_ = std::max(goalpost_sweep_remaining_sec_, 1.25f * clamped);
    goalpost_sweep_phase_sec_ = 0.0f;

    transforms_.upsert(kGoalpostSweepSpotLeftId, Transform2D{goal_x, 82.0f, 1.0f, 1.0f, 0.0f, 27u});
    spot_lights_.upsert(kGoalpostSweepSpotLeftId, SpotLight2D{
        0.0f, 0.0f, goalpost_sweep_base_dir_left_, 0.32f, 0.38f, 170.0f, 1.65f * clamped, r, g, b, true});
    transforms_.upsert(kGoalpostSweepSpotRightId, Transform2D{goal_x, 158.0f, 1.0f, 1.0f, 0.0f, 27u});
    spot_lights_.upsert(kGoalpostSweepSpotRightId, SpotLight2D{
        0.0f, 0.0f, goalpost_sweep_base_dir_right_, 0.32f, 0.38f, 170.0f, 1.65f * clamped, r, g, b, true});

    // Spawn rising team-tinted celebration fountain particles at both goalposts inside fixed capacity.
    const std::uint32_t fountain_each = clamped >= 1.2f ? 12u : 8u;
    for (const float post_y : {84.0f, 156.0f}) {
        for (std::uint32_t n = 0u; n < fountain_each; ++n) {
            if (particles_.size() >= kMaxActivePresentationParticles) {
                break;
            }
            const float angle = -1.5707963f + (next_unit_float() - 0.5f) * 0.72f + inward_x * 0.18f;
            const float speed = 42.0f + next_unit_float() * 72.0f * clamped;
            particles_.x.push_back(goal_x);
            particles_.y.push_back(post_y);
            particles_.vx.push_back(std::cos(angle) * speed);
            particles_.vy.push_back(std::sin(angle) * speed);
            particles_.age_sec.push_back(0.0f);
            particles_.lifetime_sec.push_back(0.65f + next_unit_float() * 0.35f);
            particles_.size_px.push_back(2.2f + next_unit_float() * 1.4f);
            particles_.color_start_rgba.push_back(col_start);
            particles_.color_end_rgba.push_back(col_end);
            particles_.additive.push_back(1u);
            particles_.gravity.push_back(0.0f);
        }
    }
}

bool PresentationEcsWorld::trigger_audio_cutin_pulse(
    float intensity,
    SimTeamSide team_side,
    float player_x,
    float player_y,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx) {
        return false;
    }
    const float clamped = std::clamp(std::isfinite(intensity) ? intensity : 0.0f, 0.0f, 1.0f);
    if (clamped <= 0.001f) {
        return true;
    }
    const float safe_x = std::clamp(std::isfinite(player_x) ? player_x : 128.0f, -256.0f, 512.0f);
    const float safe_y = std::clamp(std::isfinite(player_y) ? player_y : 120.0f, -256.0f, 512.0f);

    float r = 1.0f;
    float g = 0.94f;
    float b = 0.78f;
    if (team_side == SimTeamSide::home) {
        r = 0.78f;
        g = 0.92f;
        b = 1.0f;
    } else if (team_side == SimTeamSide::away) {
        r = 1.0f;
        g = 0.78f;
        b = 0.72f;
    }

    const float rim_flash = std::min(0.08f, 0.08f * clamped);
    if (const auto env_idx = environment_lights_.find_index(kEnvironmentEntityId)) {
        const std::size_t ei = *env_idx;
        environment_lights_.flash_alpha[ei] = std::max(environment_lights_.flash_alpha[ei], rim_flash);
        environment_lights_.flash_r[ei] = r;
        environment_lights_.flash_g[ei] = g;
        environment_lights_.flash_b[ei] = b;
        environment_lights_.chromatic_pulse[ei] =
            std::max(environment_lights_.chromatic_pulse[ei], 0.14f * clamped);
        environment_lights_.contrast_boost[ei] =
            std::max(environment_lights_.contrast_boost[ei], 0.10f * clamped);
    } else {
        EnvironmentLightingState env = active_environment_lighting();
        env.flash_alpha = std::max(env.flash_alpha, rim_flash);
        env.flash_r = r;
        env.flash_g = g;
        env.flash_b = b;
        env.chromatic_pulse = std::max(env.chromatic_pulse, 0.14f * clamped);
        env.contrast_boost = std::max(env.contrast_boost, 0.10f * clamped);
        environment_lights_.upsert(kEnvironmentEntityId, env);
    }

    transforms_.upsert(
        kAudioCutinPointLightEntityId,
        Transform2D{safe_x, safe_y, 1.0f, 1.0f, 0.0f, 15u});
    point_lights_.upsert(
        kAudioCutinPointLightEntityId,
        PointLight2D{0.0f, 0.0f, 44.0f + 16.0f * clamped, 0.55f * clamped, r, g, b, true});

    if (const auto cam_idx = camera_impulses_.find_index(kCameraEntityId)) {
        const std::size_t ci = *cam_idx;
        camera_impulses_.trauma[ci] = clamp01(std::max(camera_impulses_.trauma[ci], 0.16f * clamped));
    } else {
        CameraImpulse cam = active_camera_impulse();
        cam.trauma = clamp01(std::max(cam.trauma, 0.16f * clamped));
        camera_impulses_.upsert(kCameraEntityId, cam);
    }
    return true;
}

void PresentationEcsWorld::apply_sim_presentation_events(
    const SimPresentationEvent* events,
    std::size_t count,
    bool allow_rebirth_fx) {
    if (!allow_rebirth_fx || !events || count == 0u) {
        return;
    }

    for (std::size_t i = 0u; i < count; ++i) {
        const SimPresentationEvent& ev = events[i];
        const SimEventFxProfile profile = fx_profile_for_sim_event(ev);

        if (profile.particle_count > 0u) {
            spawn_particle_burst(ev.canvas_x, ev.canvas_y, profile.particle_count, profile.emitter);
        }
        spawn_shockwave_ring(
            ev.canvas_x,
            ev.canvas_y,
            profile.ring_radius_start,
            profile.ring_radius_end,
            profile.ring_lifetime_sec,
            profile.ring_color_rgba,
            profile.ring_thickness_px,
            true);
        if (profile.spawn_double_ring) {
            spawn_shockwave_ring(
                ev.canvas_x,
                ev.canvas_y,
                4.0f,
                64.0f,
                0.50f,
                0xFFFFFFFFu,
                1.8f,
                true);
        }

        // Transient impact / focus PointLight2D at event coordinates.
        transforms_.upsert(kSimEventFlashPointLightEntityId, Transform2D{ev.canvas_x, ev.canvas_y, 1.0f, 1.0f, 0.0f, 25u});
        point_lights_.upsert(kSimEventFlashPointLightEntityId, PointLight2D{
            0.0f,
            0.0f,
            profile.light_radius_px,
            profile.light_intensity,
            profile.light_r,
            profile.light_g,
            profile.light_b,
            true
        });

        // Directional SpotLight2D sweep / focus flash for major gameplay moments.
        if (profile.spawn_spotlight) {
            const EntityId spot_id = kSimEventSpotLightEntityBase +
                static_cast<EntityId>((ev.step_sequence + i) % 4u);
            float dir_x = ev.vel_x;
            float dir_y = ev.vel_y;
            const float mag_sq = dir_x * dir_x + dir_y * dir_y;
            if (mag_sq > 0.0004f) {
                const float inv_mag = 1.0f / std::sqrt(mag_sq);
                dir_x *= inv_mag;
                dir_y *= inv_mag;
            } else {
                // Aim from pitch center toward the event spot.
                const float to_x = ev.canvas_x - 128.0f;
                const float to_y = ev.canvas_y - 40.0f;
                const float to_mag = std::sqrt(to_x * to_x + to_y * to_y);
                if (to_mag > 1.0f) {
                    dir_x = to_x / to_mag;
                    dir_y = to_y / to_mag;
                } else {
                    dir_x = 0.0f;
                    dir_y = 1.0f;
                }
            }
            const float origin_x = std::clamp(ev.canvas_x - dir_x * 48.0f, 0.0f, kClassicPitchWidthPx);
            const float origin_y = std::clamp(ev.canvas_y - dir_y * 48.0f, 0.0f, kClassicPitchHeightPx);
            const float direction_rad = std::atan2(dir_y, dir_x);
            transforms_.upsert(spot_id, Transform2D{origin_x, origin_y, 1.0f, 1.0f, 0.0f, 26u});
            spot_lights_.upsert(spot_id, SpotLight2D{
                0.0f,
                0.0f,
                direction_rad,
                profile.spotlight_half_angle_rad,
                0.35f,
                profile.light_radius_px * 1.4f,
                profile.light_intensity,
                profile.light_r,
                profile.light_g,
                profile.light_b,
                true
            });
        }

        // Additive trauma impulse on the main camera entity (decayed automatically in step_presentation).
        CameraImpulse cam = active_camera_impulse();
        cam.trauma = clamp01(std::max(cam.trauma, profile.camera_trauma));
        cam.decay_per_sec = std::max(cam.decay_per_sec, 1.75f);
        cam.zoom_bias = std::max(cam.zoom_bias, profile.camera_zoom_bias);
        camera_impulses_.upsert(kCameraEntityId, cam);

        if (profile.env_flash_alpha > 0.0f ||
            profile.env_vignette_boost > 0.0f ||
            profile.env_chromatic_pulse > 0.0f ||
            profile.env_contrast_boost > 0.0f) {
            EnvironmentLightingState env = active_environment_lighting();
            env.flash_alpha = clamp01(std::max(env.flash_alpha, profile.env_flash_alpha));
            env.vignette_boost = clamp01(std::max(env.vignette_boost, profile.env_vignette_boost));
            env.chromatic_pulse = clamp01(std::max(env.chromatic_pulse, profile.env_chromatic_pulse));
            env.contrast_boost = clamp01(std::max(env.contrast_boost, profile.env_contrast_boost));
            environment_lights_.upsert(kEnvironmentEntityId, env);
        }

        if (ev.kind == SimPresentationEventKind::goal_scored ||
            ev.kind == SimPresentationEventKind::pk_shot_launch) {
            trigger_goalpost_celebration(ev.canvas_x, ev.team_side, ev.intensity, true);
        }
    }
    total_events_dispatched_ += static_cast<std::uint64_t>(count);
    update_peak_counters();
}

EnvironmentLightingState PresentationEcsWorld::active_environment_lighting() const noexcept {
    const auto env = environment_lights_.read(kEnvironmentEntityId);
    if (env.has_value()) {
        return *env;
    }
    return EnvironmentLightingState{};
}

float PresentationEcsWorld::weather_blend_pct() const noexcept {
    if (weather_cross_fade_.active) {
        const float dur = std::max(0.001f, weather_cross_fade_.duration_sec);
        return clamp01(weather_cross_fade_.elapsed_sec / dur) * 100.0f;
    }
    if (weather_.kind != StadiumWeatherKind::clear && weather_.intensity > 0.001f) {
        return 100.0f;
    }
    return 0.0f;
}

CameraImpulse PresentationEcsWorld::active_camera_impulse() const noexcept {
    const auto cam = camera_impulses_.read(kCameraEntityId);
    if (cam.has_value()) {
        return *cam;
    }
    return CameraImpulse{};
}

bool parse_render_layer_preset(
    std::string_view preset_name,
    RenderLayerMask& out_mask) noexcept {
    if (preset_name == "full") {
        out_mask = RenderLayerMask{true, true, true, true, true};
        return true;
    }
    if (preset_name == "lights_only") {
        out_mask = RenderLayerMask{true, false, false, false, false};
        return true;
    }
    if (preset_name == "clean_fx") {
        out_mask = RenderLayerMask{false, false, false, false, false};
        return true;
    }
    if (preset_name == "particles_only") {
        out_mask = RenderLayerMask{false, true, false, false, false};
        return true;
    }
    return false;
}

void PresentationEcsWorld::set_render_layers(
    const RenderLayerMask& mask,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx) {
        render_layers_ = RenderLayerMask{};
        return;
    }
    render_layers_ = mask;
}

void PresentationEcsWorld::set_camera_override(
    float zoom,
    float pan_x,
    float pan_y,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx) {
        camera_override_ = CameraDirectorOverride{};
        return;
    }
    camera_override_.active = true;
    camera_override_.zoom = std::clamp(std::isfinite(zoom) ? zoom : 1.0f, 0.85f, 1.50f);
    camera_override_.pan_x = std::clamp(std::isfinite(pan_x) ? pan_x : 0.0f, -64.0f, 64.0f);
    camera_override_.pan_y = std::clamp(std::isfinite(pan_y) ? pan_y : 0.0f, -64.0f, 64.0f);
}

void PresentationEcsWorld::clear_camera_override() noexcept {
    camera_override_ = CameraDirectorOverride{};
}

void PresentationEcsWorld::set_hd2d_camera_and_sprite_rim(
    const RenderPerspectiveCameraSpec* opt_camera,
    const RenderSpriteRimSpec* opt_rim,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames,
    const RenderDofBloomSpec* opt_dof_bloom,
    const RenderColorGradeSpec* opt_color_grade,
    const RenderAtmosphereSpec* opt_atmosphere) noexcept {
    if (!allow_rebirth_fx ||
        (opt_camera == nullptr &&
         opt_rim == nullptr &&
         opt_dof_bloom == nullptr &&
         opt_color_grade == nullptr &&
         opt_atmosphere == nullptr)) {
        return;
    }
    RenderPerspectiveCameraSpec clean_cam{};
    if (opt_camera != nullptr) {
        clean_cam = sanitize_render_perspective_camera(*opt_camera);
        camera_track_ = RenderCameraTrackSpec{};
        camera_track_player_ = Hd2dCameraTrackPlayer{};
        Hd2dCameraPresetId inferred = Hd2dCameraPresetId::classic_flat;
        if (infer_hd2d_camera_preset(clean_cam, inferred)) {
            hd2d_camera_preset_ = inferred;
            hd2d_camera_preset_custom_ = false;
        } else {
            hd2d_camera_preset_ = Hd2dCameraPresetId::classic_flat;
            hd2d_camera_preset_custom_ = true;
        }
    }
    RenderSpriteRimSpec clean_rim{};
    if (opt_rim != nullptr) {
        clean_rim = sanitize_render_sprite_rim(*opt_rim);
    }
    RenderDofBloomSpec clean_db{};
    if (opt_dof_bloom != nullptr) {
        clean_db = sanitize_render_dof_bloom(*opt_dof_bloom);
    }
    RenderColorGradeSpec clean_cg{};
    if (opt_color_grade != nullptr) {
        clean_cg = sanitize_render_color_grade(*opt_color_grade);
    }
    RenderAtmosphereSpec clean_at{};
    if (opt_atmosphere != nullptr) {
        clean_at = sanitize_render_atmosphere(*opt_atmosphere);
    }

    const std::uint32_t clamped_frames = std::min(morph_frames, kMaxHd2dCameraMorphFrames);
    if (clamped_frames == 0u) {
        if (opt_camera != nullptr) {
            hd2d_camera_ = clean_cam;
            hd2d_camera_morph_.morph_camera = false;
            hd2d_camera_morph_.start_camera = PackedHd2dCameraSpec{};
            hd2d_camera_morph_.target_camera = PackedHd2dCameraSpec{};
        }
        if (opt_rim != nullptr) {
            sprite_rim_ = clean_rim;
            hd2d_camera_morph_.morph_rim = false;
            hd2d_camera_morph_.start_rim = PackedSpriteRimMorphSpec{};
            hd2d_camera_morph_.target_rim = PackedSpriteRimMorphSpec{};
        }
        if (opt_dof_bloom != nullptr) {
            dof_bloom_ = clean_db;
            hd2d_camera_morph_.morph_dof_bloom = false;
            hd2d_camera_morph_.start_dof_bloom = PackedDofBloomSpec{};
            hd2d_camera_morph_.target_dof_bloom = PackedDofBloomSpec{};
        }
        if (opt_color_grade != nullptr) {
            color_grade_ = clean_cg;
            hd2d_camera_morph_.morph_color_grade = false;
            hd2d_camera_morph_.start_color_grade = PackedColorGradeSpec{};
            hd2d_camera_morph_.target_color_grade = PackedColorGradeSpec{};
        }
        if (!hd2d_camera_morph_.morph_camera &&
            !hd2d_camera_morph_.morph_rim &&
            !hd2d_camera_morph_.morph_dof_bloom &&
            !hd2d_camera_morph_.morph_color_grade) {
            hd2d_camera_morph_ = Hd2dCameraMorphState{};
        }
        if (opt_atmosphere != nullptr) {
            atmosphere_ = clean_at;
            atmosphere_morph_ = Hd2dAtmosphereMorphState{};
        }
        return;
    }

    const bool has_core_morph =
        (opt_camera != nullptr || opt_rim != nullptr ||
         opt_dof_bloom != nullptr || opt_color_grade != nullptr ||
         hd2d_camera_morph_.active);
    if (has_core_morph) {
        hd2d_camera_morph_.active = true;
        hd2d_camera_morph_.morph_frames_total = static_cast<std::uint16_t>(clamped_frames);
        hd2d_camera_morph_.morph_frames_remaining = static_cast<std::uint16_t>(clamped_frames);
        hd2d_camera_morph_.tick_accum_sec = 0.0f;
        if (opt_camera != nullptr) {
            hd2d_camera_morph_.morph_camera = true;
            hd2d_camera_morph_.start_camera = pack_hd2d_camera(hd2d_camera_);
            hd2d_camera_morph_.target_camera = pack_hd2d_camera(clean_cam);
        } else if (hd2d_camera_morph_.morph_camera) {
            hd2d_camera_morph_.start_camera = pack_hd2d_camera(hd2d_camera_);
        }
        if (opt_rim != nullptr) {
            hd2d_camera_morph_.morph_rim = true;
            hd2d_camera_morph_.start_rim = pack_sprite_rim_morph(sprite_rim_);
            hd2d_camera_morph_.target_rim = pack_sprite_rim_morph(clean_rim);
        } else if (hd2d_camera_morph_.morph_rim) {
            hd2d_camera_morph_.start_rim = pack_sprite_rim_morph(sprite_rim_);
        }
        if (opt_dof_bloom != nullptr) {
            hd2d_camera_morph_.morph_dof_bloom = true;
            hd2d_camera_morph_.start_dof_bloom = pack_dof_bloom(dof_bloom_);
            hd2d_camera_morph_.target_dof_bloom = pack_dof_bloom(clean_db);
        } else if (hd2d_camera_morph_.morph_dof_bloom) {
            hd2d_camera_morph_.start_dof_bloom = pack_dof_bloom(dof_bloom_);
        }
        if (opt_color_grade != nullptr) {
            hd2d_camera_morph_.morph_color_grade = true;
            hd2d_camera_morph_.start_color_grade = pack_color_grade(color_grade_);
            hd2d_camera_morph_.target_color_grade = pack_color_grade(clean_cg);
        } else if (hd2d_camera_morph_.morph_color_grade) {
            hd2d_camera_morph_.start_color_grade = pack_color_grade(color_grade_);
        }
    }
    if (opt_atmosphere != nullptr || atmosphere_morph_.active) {
        atmosphere_morph_.active = true;
        atmosphere_morph_.morph_frames_total = static_cast<std::uint16_t>(clamped_frames);
        atmosphere_morph_.morph_frames_remaining = static_cast<std::uint16_t>(clamped_frames);
        atmosphere_morph_.tick_accum_sec = 0.0f;
        atmosphere_morph_.start_atmosphere = pack_atmosphere(atmosphere_);
        if (opt_atmosphere != nullptr) {
            atmosphere_morph_.target_atmosphere = pack_atmosphere(clean_at);
        }
    }
}

void PresentationEcsWorld::set_hd2d_camera(
    const RenderPerspectiveCameraSpec& spec,
    bool allow_rebirth_fx) noexcept {
    set_hd2d_camera_and_sprite_rim(&spec, nullptr, allow_rebirth_fx, 0u);
}

void PresentationEcsWorld::set_hd2d_camera(
    const RenderPerspectiveCameraSpec& spec,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    set_hd2d_camera_and_sprite_rim(&spec, nullptr, allow_rebirth_fx, morph_frames);
}

void PresentationEcsWorld::set_hd2d_camera_preset(
    Hd2dCameraPresetId preset_id,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    if (!allow_rebirth_fx) {
        return;
    }
    set_hd2d_camera(make_hd2d_camera_preset(preset_id), true, morph_frames);
}

void PresentationEcsWorld::set_hd2d_look_bundle_preset(
    Hd2dLookBundlePresetId preset_id,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    if (!allow_rebirth_fx) {
        return;
    }
    if (preset_id == Hd2dLookBundlePresetId::classic_flat && morph_frames == 0u) {
        reset_camera_track();
    }
    const Hd2dLookDevBundlePreset bundle = make_hd2d_look_bundle_preset(preset_id);
    set_hd2d_camera_and_sprite_rim(
        &bundle.camera,
        &bundle.sprite_rim,
        true,
        morph_frames,
        &bundle.dof_bloom,
        &bundle.color_grade,
        &bundle.atmosphere);
    set_look_bundle_name(
        (preset_id == Hd2dLookBundlePresetId::classic_flat) ? std::string_view{} : bundle.name,
        true);
}

void PresentationEcsWorld::set_sprite_rim(
    const RenderSpriteRimSpec& spec,
    bool allow_rebirth_fx) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, &spec, allow_rebirth_fx, 0u);
}

void PresentationEcsWorld::set_sprite_rim(
    const RenderSpriteRimSpec& spec,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, &spec, allow_rebirth_fx, morph_frames);
}

void PresentationEcsWorld::set_dof_bloom(
    const RenderDofBloomSpec& spec,
    bool allow_rebirth_fx) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, nullptr, allow_rebirth_fx, 0u, &spec);
}

void PresentationEcsWorld::set_dof_bloom(
    const RenderDofBloomSpec& spec,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, nullptr, allow_rebirth_fx, morph_frames, &spec);
}

void PresentationEcsWorld::set_color_grade(
    const RenderColorGradeSpec& spec,
    bool allow_rebirth_fx) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, nullptr, allow_rebirth_fx, 0u, nullptr, &spec);
}

void PresentationEcsWorld::set_color_grade(
    const RenderColorGradeSpec& spec,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, nullptr, allow_rebirth_fx, morph_frames, nullptr, &spec);
}

void PresentationEcsWorld::set_atmosphere(
    const RenderAtmosphereSpec& spec,
    bool allow_rebirth_fx) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, nullptr, allow_rebirth_fx, 0u, nullptr, nullptr, &spec);
}

void PresentationEcsWorld::set_atmosphere(
    const RenderAtmosphereSpec& spec,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    set_hd2d_camera_and_sprite_rim(nullptr, nullptr, allow_rebirth_fx, morph_frames, nullptr, nullptr, &spec);
}

void PresentationEcsWorld::apply_camera_track_at_frame(
    std::uint32_t raw_frame,
    std::uint32_t next_elapsed) noexcept {
    if (camera_track_.keyframe_count == 0u ||
        (camera_track_.beat_id == Hd2dCameraTrackBeatId::none && !camera_track_.custom)) {
        camera_track_ = RenderCameraTrackSpec{};
        camera_track_player_ = Hd2dCameraTrackPlayer{};
        return;
    }
    const std::uint32_t max_f = camera_track_.total_frames;
    std::uint32_t norm_frame = 0u;
    bool next_active = false;
    bool next_finished = false;
    if (camera_track_.loop && max_f > 0u) {
        norm_frame = raw_frame % max_f;
        next_active = true;
        next_finished = false;
    } else {
        norm_frame = (raw_frame >= max_f) ? max_f : raw_frame;
        next_finished = (raw_frame >= max_f);
        next_active = !next_finished;
    }
    const RenderPerspectiveCameraSpec eval_cam =
        evaluate_camera_track_at_frame(camera_track_, norm_frame);
    RenderPerspectiveCameraSpec out_cam = eval_cam;
    if (camera_track_player_.blend_frames_total > 0u) {
        const std::uint32_t total_b = static_cast<std::uint32_t>(camera_track_player_.blend_frames_total);
        if (next_elapsed >= total_b) {
            camera_track_player_.blend_frames_remaining = 0u;
        } else {
            camera_track_player_.blend_frames_remaining =
                static_cast<std::uint16_t>(total_b - next_elapsed);
            const float t = static_cast<float>(next_elapsed) / static_cast<float>(total_b);
            const float s = t * t * (3.0f - 2.0f * t);
            auto lerp_f = [s](float va, float vb) noexcept {
                return va + (vb - va) * s;
            };
            const RenderPerspectiveCameraSpec start_cam =
                unpack_hd2d_camera(camera_track_player_.blend_start_packed);
            RenderPerspectiveCameraSpec blended{};
            blended.pitch_tilt_deg = lerp_f(start_cam.pitch_tilt_deg, eval_cam.pitch_tilt_deg);
            blended.fov_deg = lerp_f(start_cam.fov_deg, eval_cam.fov_deg);
            blended.camera_height = lerp_f(start_cam.camera_height, eval_cam.camera_height);
            blended.dof_focal_distance =
                lerp_f(start_cam.dof_focal_distance, eval_cam.dof_focal_distance);
            blended.dof_strength = lerp_f(start_cam.dof_strength, eval_cam.dof_strength);
            blended.horizon_fog_density =
                lerp_f(start_cam.horizon_fog_density, eval_cam.horizon_fog_density);
            blended.ground_shadow_strength =
                lerp_f(start_cam.ground_shadow_strength, eval_cam.ground_shadow_strength);
            blended.shadow_softness = lerp_f(start_cam.shadow_softness, eval_cam.shadow_softness);
            blended.ambient_contrast = lerp_f(start_cam.ambient_contrast, eval_cam.ambient_contrast);
            out_cam = sanitize_render_perspective_camera(blended);
        }
    }
    hd2d_camera_ = out_cam;
    hd2d_camera_morph_.morph_camera = false;
    hd2d_camera_morph_.start_camera = PackedHd2dCameraSpec{};
    hd2d_camera_morph_.target_camera = PackedHd2dCameraSpec{};
    if (!hd2d_camera_morph_.morph_rim &&
        !hd2d_camera_morph_.morph_dof_bloom &&
        !hd2d_camera_morph_.morph_color_grade) {
        hd2d_camera_morph_ = Hd2dCameraMorphState{};
    }
    Hd2dCameraPresetId inferred = Hd2dCameraPresetId::classic_flat;
    if (infer_hd2d_camera_preset(hd2d_camera_, inferred)) {
        hd2d_camera_preset_ = inferred;
        hd2d_camera_preset_custom_ = false;
    } else {
        hd2d_camera_preset_ = Hd2dCameraPresetId::classic_flat;
        hd2d_camera_preset_custom_ = true;
    }
    camera_track_player_.current_frame = norm_frame;
    camera_track_player_.total_frames = max_f;
    camera_track_player_.elapsed_frames = next_elapsed;
    camera_track_player_.keyframe_count = camera_track_.keyframe_count;
    camera_track_player_.beat_id = camera_track_.beat_id;
    camera_track_player_.loop = camera_track_.loop;
    camera_track_player_.custom = camera_track_.custom;
    camera_track_player_.current_packed = pack_hd2d_camera(out_cam);
    camera_track_player_.active = next_active;
    camera_track_player_.finished = next_finished;
}

void PresentationEcsWorld::set_camera_track(
    const RenderCameraTrackSpec& spec,
    bool allow_rebirth_fx,
    std::uint32_t initial_frame) noexcept {
    if (!allow_rebirth_fx) {
        return;
    }
    if (spec.beat_id == Hd2dCameraTrackBeatId::none && !spec.custom) {
        reset_camera_track();
        return;
    }
    const RenderCameraTrackSpec clean = sanitize_render_camera_track(spec);
    if (clean.keyframe_count == 0u) {
        reset_camera_track();
        return;
    }
    camera_track_ = clean;
    camera_track_player_ = Hd2dCameraTrackPlayer{};
    apply_camera_track_at_frame(initial_frame, initial_frame);
}

void PresentationEcsWorld::set_camera_track_beat(
    Hd2dCameraTrackBeatId beat_id,
    bool allow_rebirth_fx,
    bool loop,
    std::uint32_t initial_frame) noexcept {
    if (!allow_rebirth_fx) {
        return;
    }
    if (beat_id == Hd2dCameraTrackBeatId::none) {
        reset_camera_track();
        return;
    }
    set_camera_track(make_hd2d_camera_track_beat(beat_id, loop), true, initial_frame);
}

bool PresentationEcsWorld::trigger_boss_camera_track_beat(
    Hd2dCameraTrackBeatId beat_id,
    bool allow_rebirth_fx,
    std::int16_t priority,
    std::uint16_t blend_frames,
    bool loop,
    std::string_view rule_id) noexcept {
    if (!allow_rebirth_fx || beat_id == Hd2dCameraTrackBeatId::none) {
        return false;
    }
    if (camera_track_player_.active &&
        !camera_track_player_.finished &&
        priority < camera_track_player_.active_priority) {
        return false;
    }
    const RenderPerspectiveCameraSpec start_cam = hd2d_camera_;
    const std::uint16_t clamped_blend = static_cast<std::uint16_t>(
        std::min<std::uint32_t>(blend_frames, kMaxHd2dCameraMorphFrames));
    camera_track_ = make_hd2d_camera_track_beat(beat_id, loop);
    camera_track_player_ = Hd2dCameraTrackPlayer{};
    camera_track_player_.blend_start_packed = pack_hd2d_camera(start_cam);
    camera_track_player_.blend_frames_total = clamped_blend;
    camera_track_player_.blend_frames_remaining = clamped_blend;
    camera_track_player_.active_priority = priority;
    camera_track_player_.triggered_by_boss = true;
    if (!rule_id.empty()) {
        const std::size_t n =
            std::min<std::size_t>(rule_id.size(), camera_track_player_.triggered_rule_id.size() - 1u);
        for (std::size_t i = 0u; i < n; ++i) {
            camera_track_player_.triggered_rule_id[i] = rule_id[i];
        }
        camera_track_player_.triggered_rule_id[n] = '\0';
    }
    apply_camera_track_at_frame(0u, 0u);
    return true;
}

void PresentationEcsWorld::seek_camera_track_frame(
    std::uint32_t frame,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx || camera_track_.keyframe_count == 0u) {
        return;
    }
    camera_track_player_.tick_accum_sec = 0.0f;
    apply_camera_track_at_frame(frame, frame);
}

std::size_t PresentationEcsWorld::active_hd2d_shadow_count() const noexcept {
    if (hd2d_camera_.ground_shadow_strength <= 0.0001f) {
        return 0u;
    }
    std::size_t count = 0u;
    for (std::size_t i = 0u; i < sprites_.size(); ++i) {
        if (sprites_.visible[i] != 0u &&
            transforms_.read(sprites_.entities[i]).has_value()) {
            ++count;
            if (count >= 24u) {
                break;
            }
        }
    }
    return count;
}

Hd2dCameraMorphSummary PresentationEcsWorld::hd2d_camera_morph_summary() const noexcept {
    Hd2dCameraMorphSummary out{};
    const bool cam_active = hd2d_camera_morph_.active;
    const bool at_active = atmosphere_morph_.active;
    out.active = cam_active || at_active;
    if (cam_active && (!at_active || hd2d_camera_morph_.morph_frames_remaining >= atmosphere_morph_.morph_frames_remaining)) {
        out.remaining_frames = hd2d_camera_morph_.morph_frames_remaining;
        out.total_frames = hd2d_camera_morph_.morph_frames_total;
    } else if (at_active) {
        out.remaining_frames = atmosphere_morph_.morph_frames_remaining;
        out.total_frames = atmosphere_morph_.morph_frames_total;
    } else {
        out.remaining_frames = 0u;
        out.total_frames = std::max(hd2d_camera_morph_.morph_frames_total, atmosphere_morph_.morph_frames_total);
    }
    if (out.total_frames == 0u) {
        out.progress_pct = 0.0f;
    } else if (!out.active) {
        out.progress_pct = 100.0f;
    } else {
        const std::uint32_t done =
            static_cast<std::uint32_t>(out.total_frames) -
            static_cast<std::uint32_t>(
                std::min(out.remaining_frames, out.total_frames));
        out.progress_pct = std::clamp(
            (static_cast<float>(done) * 100.0f) /
                static_cast<float>(out.total_frames),
            0.0f,
            100.0f);
    }
    return out;
}

float PresentationEcsWorld::camera_shake_x() const noexcept {
    return active_camera_impulse().shake_x;
}

float PresentationEcsWorld::camera_shake_y() const noexcept {
    return active_camera_impulse().shake_y;
}

float PresentationEcsWorld::camera_zoom_bias() const noexcept {
    const float base = camera_override_.active ? camera_override_.zoom : 1.0f;
    const float zb = active_camera_impulse().zoom_bias;
    return std::clamp(
        (std::isfinite(base) ? base : 1.0f) + (std::isfinite(zb) ? zb : 0.0f),
        0.75f,
        1.75f);
}

float PresentationEcsWorld::camera_pan_x() const noexcept {
    return camera_override_.active ? camera_override_.pan_x : 0.0f;
}

float PresentationEcsWorld::camera_pan_y() const noexcept {
    return camera_override_.active ? camera_override_.pan_y : 0.0f;
}

LightingKeyframe LightingSchedule::sample(float progress_pct) const noexcept {
    const std::size_t n = std::min<std::size_t>(count, kMaxLightingKeyframes);
    if (n == 0u) {
        return LightingKeyframe{};
    }
    std::array<LightingKeyframe, kMaxLightingKeyframes> ordered{};
    for (std::size_t i = 0u; i < n; ++i) {
        ordered[i] = sanitize_lighting_keyframe(keyframes[i]);
    }
    stable_sort_lighting_keyframes(ordered.data(), n);

    const float clamped = std::isnan(progress_pct) ? 0.0f : std::clamp(progress_pct, 0.0f, 100.0f);
    if (n == 1u || clamped <= static_cast<float>(ordered[0].progress_pct)) {
        return ordered[0];
    }
    if (clamped >= static_cast<float>(ordered[n - 1u].progress_pct)) {
        return ordered[n - 1u];
    }
    for (std::size_t i = 0u; i + 1u < n; ++i) {
        const LightingKeyframe& a = ordered[i];
        const LightingKeyframe& b = ordered[i + 1u];
        const float pa = static_cast<float>(a.progress_pct);
        const float pb = static_cast<float>(b.progress_pct);
        if (clamped <= pb) {
            if (pb <= pa) {
                return a;
            }
            const float t = clamp01((clamped - pa) / (pb - pa));
            auto lerpf = [t](float u, float v) noexcept { return u + (v - u) * t; };
            LightingKeyframe out{};
            out.progress_pct = static_cast<std::uint8_t>(std::round(clamped));
            out.ambient_r = lerpf(a.ambient_r, b.ambient_r);
            out.ambient_g = lerpf(a.ambient_g, b.ambient_g);
            out.ambient_b = lerpf(a.ambient_b, b.ambient_b);
            out.ambient_intensity = lerpf(a.ambient_intensity, b.ambient_intensity);
            out.floodlight_scalar = lerpf(a.floodlight_scalar, b.floodlight_scalar);
            out.weather_tint_weight = lerpf(a.weather_tint_weight, b.weather_tint_weight);
            return out;
        }
    }
    return ordered[n - 1u];
}

const ParticleEmitterProfile* ParticleEmitterProfileTable::find_by_id(
    std::string_view target_id) const noexcept {
    if (target_id.empty()) {
        return nullptr;
    }
    const std::size_t n = std::min<std::size_t>(count, kMaxParticleEmitterProfiles);
    for (std::size_t i = 0u; i < n; ++i) {
        const std::string_view candidate(profiles[i].id.data());
        if (candidate == target_id) {
            return &profiles[i];
        }
    }
    return nullptr;
}

void PresentationEcsWorld::set_lighting_schedule(
    const LightingSchedule& schedule,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx) {
        lighting_schedule_.enabled = false;
        last_lighting_schedule_progress_pct_ = 0.0f;
        return;
    }
    const std::size_t n = std::min<std::size_t>(schedule.count, kMaxLightingKeyframes);
    lighting_schedule_ = LightingSchedule{};
    lighting_schedule_.count = n;
    for (std::size_t i = 0u; i < n; ++i) {
        lighting_schedule_.keyframes[i] = sanitize_lighting_keyframe(schedule.keyframes[i]);
    }
    stable_sort_lighting_keyframes(lighting_schedule_.keyframes.data(), n);
    lighting_schedule_.enabled = schedule.enabled && (n > 0u);
    if (!lighting_schedule_.enabled) {
        last_lighting_schedule_progress_pct_ = 0.0f;
    }
}

void PresentationEcsWorld::set_particle_emitter_profiles(
    const ParticleEmitterProfileTable& table,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx) {
        particle_emitter_profiles_ = ParticleEmitterProfileTable{};
        return;
    }
    particle_emitter_profiles_ = table;
    if (particle_emitter_profiles_.count > kMaxParticleEmitterProfiles) {
        particle_emitter_profiles_.count = kMaxParticleEmitterProfiles;
    }
}

void PresentationEcsWorld::apply_lighting_schedule_progress(
    float progress_pct,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx || !lighting_schedule_.enabled || lighting_schedule_.count == 0u) {
        return;
    }
    const float safe_pct = std::isnan(progress_pct) ? 0.0f : std::clamp(progress_pct, 0.0f, 100.0f);
    last_lighting_schedule_progress_pct_ = safe_pct;
    const LightingKeyframe kf = lighting_schedule_.sample(safe_pct);
    EnvironmentLightingState env = active_environment_lighting();
    const float w = clamp01(kf.weather_tint_weight);
    const float inv_w = 1.0f - w;
    env.ambient_r = env.ambient_r * w + kf.ambient_r * inv_w;
    env.ambient_g = env.ambient_g * w + kf.ambient_g * inv_w;
    env.ambient_b = env.ambient_b * w + kf.ambient_b * inv_w;
    env.ambient_intensity = env.ambient_intensity * w + kf.ambient_intensity * inv_w;
    environment_lights_.upsert(kEnvironmentEntityId, env);

    for (std::uint32_t slot = 0u; slot < 4u; ++slot) {
        const EntityId fid = kStadiumFloodlightEntityBase + slot;
        if (const auto idx = spot_lights_.find_index(fid)) {
            spot_lights_.intensity[*idx] =
                std::max(0.0f, base_floodlight_intensities_[slot] * kf.floodlight_scalar);
        }
    }
}

PresentationEcsBudgetMetrics PresentationEcsWorld::budget_metrics() const noexcept {
    PresentationEcsBudgetMetrics m{};
    m.particle_count = particles_.size();
    m.particle_capacity = particles_.capacity();
    m.shockwave_ring_count = shockwave_rings_.size();
    m.shockwave_ring_capacity = shockwave_rings_.capacity();
    m.spot_light_count = spot_lights_.size();
    m.point_light_count = point_lights_.size();
    m.peak_lights = peak_lights_;
    m.peak_particles = peak_particles_;
    m.peak_shockwaves = peak_shockwaves_;
    m.peak_auras = peak_auras_;
    m.total_events_dispatched = total_events_dispatched_;
    m.pool_eviction_count =
        particle_eviction_count_ +
        shockwave_eviction_count_ +
        point_lights_.eviction_count +
        spot_lights_.eviction_count +
        boss_auras_.eviction_count;
    return m;
}

void PresentationEcsWorld::update_peak_counters() noexcept {
    peak_lights_ = (std::max)(peak_lights_, point_lights_.size() + spot_lights_.size());
    peak_particles_ = (std::max)(peak_particles_, particles_.size());
    peak_shockwaves_ = (std::max)(peak_shockwaves_, shockwave_rings_.size());
    peak_auras_ = (std::max)(peak_auras_, boss_auras_.size());
}

void PresentationEcsWorld::reset_peak_counters() noexcept {
    peak_lights_ = 0u;
    peak_particles_ = 0u;
    peak_shockwaves_ = 0u;
    peak_auras_ = 0u;
    total_events_dispatched_ = 0u;
    particle_eviction_count_ = 0u;
    shockwave_eviction_count_ = 0u;
    point_lights_.eviction_count = 0u;
    spot_lights_.eviction_count = 0u;
    boss_auras_.eviction_count = 0u;
}

namespace {

inline constexpr std::uint64_t kFnv1a64Offset = 14695981039346656037ULL;
inline constexpr std::uint64_t kFnv1a64Prime = 1099511628211ULL;

void fnv1a_byte(std::uint64_t& h, std::uint8_t b) noexcept {
    h ^= static_cast<std::uint64_t>(b);
    h *= kFnv1a64Prime;
}

void fnv1a_u32(std::uint64_t& h, std::uint32_t v) noexcept {
    for (int shift = 0; shift < 32; shift += 8) {
        fnv1a_byte(h, static_cast<std::uint8_t>((v >> shift) & 0xFFu));
    }
}

void fnv1a_u64(std::uint64_t& h, std::uint64_t v) noexcept {
    for (int shift = 0; shift < 64; shift += 8) {
        fnv1a_byte(h, static_cast<std::uint8_t>((v >> shift) & 0xFFu));
    }
}

void fnv1a_q1000(std::uint64_t& h, float v) noexcept {
    const double clamped = std::isfinite(v)
        ? std::clamp(static_cast<double>(v), -100000.0, 100000.0)
        : 0.0;
    const std::int64_t q = static_cast<std::int64_t>(std::llround(clamped * 1000.0));
    fnv1a_u64(h, static_cast<std::uint64_t>(q));
}

std::uint64_t splitmix64_mix(std::uint64_t x) noexcept {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

std::uint64_t compute_fx_scene_digest_from_fields(
    const StadiumWeatherState& weather,
    const RenderLayerMask& render_layers,
    const ShaderUniformTuning& shader_tuning,
    std::string_view custom_shader_id,
    std::uint64_t custom_shader_hash,
    const CameraDirectorOverride& camera_override,
    AmbientLightRigPresetId ambient_rig_id,
    std::uint32_t active_spot_count,
    std::uint64_t spot_xor_mix,
    std::uint64_t spot_sum_mix,
    const RenderPerspectiveCameraSpec& hd2d_camera = RenderPerspectiveCameraSpec{},
    const RenderSpriteRimSpec& sprite_rim = RenderSpriteRimSpec{},
    const RenderDofBloomSpec& dof_bloom = RenderDofBloomSpec{},
    const RenderColorGradeSpec& color_grade = RenderColorGradeSpec{},
    const RenderAtmosphereSpec& atmosphere = RenderAtmosphereSpec{},
    const RenderCameraTrackSpec* opt_track = nullptr,
    const Hd2dCameraTrackPlayer* opt_player = nullptr) noexcept {
    std::uint64_t h = kFnv1a64Offset;
    fnv1a_byte(h, 1u); // digest schema version

    // Weather preset + intensity
    fnv1a_byte(h, static_cast<std::uint8_t>(weather.kind));
    fnv1a_q1000(h, weather.intensity);

    // Render layer mask
    const std::uint8_t layer_bits =
        (render_layers.lights ? 1u : 0u) |
        (render_layers.particles ? 2u : 0u) |
        (render_layers.shockwaves ? 4u : 0u) |
        (render_layers.weather ? 8u : 0u) |
        (render_layers.custom_shader ? 16u : 0u);
    fnv1a_byte(h, layer_bits);

    // Bounded live shader uniform tuning
    fnv1a_q1000(h, shader_tuning.bloom_boost);
    fnv1a_q1000(h, shader_tuning.vignette_strength);
    fnv1a_q1000(h, shader_tuning.grade_warmth);

    // Custom shader identifier & hash (zero-alloc)
    fnv1a_u32(h, static_cast<std::uint32_t>(custom_shader_id.size()));
    for (const unsigned char ch : custom_shader_id) {
        fnv1a_byte(h, ch);
    }
    fnv1a_u64(h, custom_shader_hash);

    // Camera director override
    fnv1a_byte(h, camera_override.active ? 1u : 0u);
    fnv1a_q1000(h, camera_override.active ? camera_override.zoom : 1.0f);
    fnv1a_q1000(h, camera_override.active ? camera_override.pan_x : 0.0f);
    fnv1a_q1000(h, camera_override.active ? camera_override.pan_y : 0.0f);

    // Order-independent active SpotLight2D digest
    fnv1a_byte(h, static_cast<std::uint8_t>(ambient_rig_id));
    fnv1a_u32(h, active_spot_count);
    fnv1a_u64(h, spot_xor_mix);
    fnv1a_u64(h, spot_sum_mix);
    if (is_hd2d_camera_active(hd2d_camera)) {
        fnv1a_byte(h, 0x48u);
        fnv1a_q1000(h, hd2d_camera.pitch_tilt_deg);
        fnv1a_q1000(h, hd2d_camera.fov_deg);
        fnv1a_q1000(h, hd2d_camera.camera_height);
        fnv1a_q1000(h, hd2d_camera.dof_focal_distance);
        fnv1a_q1000(h, hd2d_camera.dof_strength);
        fnv1a_q1000(h, hd2d_camera.horizon_fog_density);
        fnv1a_q1000(h, hd2d_camera.ground_shadow_strength);
        fnv1a_q1000(h, hd2d_camera.shadow_softness);
        fnv1a_q1000(h, hd2d_camera.ambient_contrast);
    }
    if (is_sprite_rim_active(sprite_rim)) {
        fnv1a_byte(h, 0x52u);
        fnv1a_q1000(h, sprite_rim.intensity);
        fnv1a_q1000(h, sprite_rim.thickness_px);
        fnv1a_q1000(h, sprite_rim.r);
        fnv1a_q1000(h, sprite_rim.g);
        fnv1a_q1000(h, sprite_rim.b);
        fnv1a_q1000(h, sprite_rim.angle_deg);
    }
    if (is_dof_bloom_active(dof_bloom)) {
        fnv1a_byte(h, 0x44u);
        fnv1a_q1000(h, dof_bloom.focal_y);
        fnv1a_q1000(h, dof_bloom.focal_band);
        fnv1a_q1000(h, dof_bloom.bloom_threshold);
        fnv1a_q1000(h, dof_bloom.bloom_knee);
    }
    if (is_color_grade_active(color_grade)) {
        fnv1a_byte(h, 0x47u);
        fnv1a_q1000(h, color_grade.vignette_strength);
        fnv1a_q1000(h, color_grade.shadow_tint_r);
        fnv1a_q1000(h, color_grade.shadow_tint_g);
        fnv1a_q1000(h, color_grade.shadow_tint_b);
        fnv1a_q1000(h, color_grade.saturation);
        fnv1a_q1000(h, color_grade.contrast);
    }
    if (is_atmosphere_active(atmosphere)) {
        fnv1a_byte(h, 0x41u);
        fnv1a_q1000(h, atmosphere.sky_horizon_mix);
        fnv1a_q1000(h, atmosphere.sun_shaft_intensity);
        fnv1a_q1000(h, atmosphere.sun_azimuth_deg);
        fnv1a_q1000(h, atmosphere.weather_sheen);
    }
    if (opt_track != nullptr &&
        (opt_track->keyframe_count > 0u || (opt_player != nullptr && opt_player->active))) {
        fnv1a_byte(h, 0x54u);
        fnv1a_byte(h, static_cast<std::uint8_t>(opt_track->beat_id));
        fnv1a_byte(h, opt_track->loop ? 1u : 0u);
        fnv1a_byte(h, opt_track->custom ? 1u : 0u);
        fnv1a_u32(h, opt_track->total_frames);
        fnv1a_byte(h, opt_track->keyframe_count);
        const std::size_t n = std::min<std::size_t>(opt_track->keyframe_count, kMaxCameraTrackKeyframes);
        for (std::size_t i = 0u; i < n; ++i) {
            const RenderCameraTrackKeyframe& kf = opt_track->keyframes[i];
            fnv1a_u32(h, kf.frame);
            fnv1a_u32(h, (static_cast<std::uint32_t>(kf.packed_camera.pitch_tilt_cdeg) << 16u) |
                             static_cast<std::uint32_t>(kf.packed_camera.fov_offset_mdeg));
            fnv1a_u32(h, (static_cast<std::uint32_t>(kf.packed_camera.camera_height_q100) << 16u) |
                             static_cast<std::uint32_t>(kf.packed_camera.dof_focal_distance_q100));
            fnv1a_u32(h, (static_cast<std::uint32_t>(kf.packed_camera.dof_strength_q10k) << 16u) |
                             static_cast<std::uint32_t>(kf.packed_camera.horizon_fog_density_q10k));
            fnv1a_u32(h, (static_cast<std::uint32_t>(kf.packed_camera.ground_shadow_strength_q10k) << 16u) |
                             static_cast<std::uint32_t>(kf.packed_camera.shadow_softness_q10k));
            fnv1a_u32(h, (static_cast<std::uint32_t>(kf.packed_camera.ambient_contrast_q10k) << 16u) |
                             static_cast<std::uint32_t>(kf.hold_flags));
        }
        if (opt_player != nullptr) {
            fnv1a_u32(h, opt_player->current_frame);
            fnv1a_byte(h, opt_player->active ? 1u : 0u);
            fnv1a_byte(h, opt_player->finished ? 1u : 0u);
            if (opt_player->triggered_by_boss || opt_player->blend_frames_total > 0u) {
                fnv1a_byte(h, 0x55u);
                fnv1a_byte(h, opt_player->triggered_by_boss ? 1u : 0u);
                fnv1a_u32(h, static_cast<std::uint32_t>(static_cast<std::int32_t>(opt_player->active_priority)));
                fnv1a_u32(h, opt_player->blend_frames_total);
                fnv1a_u32(h, opt_player->blend_frames_remaining);
                for (const char ch : opt_player->triggered_rule_id) {
                    if (ch == '\0') {
                        break;
                    }
                    fnv1a_byte(h, static_cast<std::uint8_t>(ch));
                }
            }
        }
    }
    return h;
}

} // namespace

void PresentationEcsWorld::set_shader_tuning(
    const ShaderUniformTuning& tuning,
    bool allow_rebirth_fx) noexcept {
    set_shader_tuning(tuning, allow_rebirth_fx, 0u);
}

void PresentationEcsWorld::set_shader_tuning(
    const ShaderUniformTuning& tuning,
    bool allow_rebirth_fx,
    std::uint32_t morph_frames) noexcept {
    if (!allow_rebirth_fx) {
        return;
    }
    ShaderUniformTuning sanitized{};
    sanitized.bloom_boost = std::isfinite(tuning.bloom_boost)
        ? std::clamp(tuning.bloom_boost, 0.0f, 2.0f)
        : 0.0f;
    sanitized.vignette_strength = std::isfinite(tuning.vignette_strength)
        ? std::clamp(tuning.vignette_strength, 0.0f, 1.0f)
        : 0.0f;
    sanitized.grade_warmth = std::isfinite(tuning.grade_warmth)
        ? std::clamp(tuning.grade_warmth, -1.0f, 1.0f)
        : 0.0f;

    const std::uint32_t clamped_frames = std::min(morph_frames, kMaxShaderUniformMorphFrames);
    if (clamped_frames == 0u) {
        shader_tuning_ = sanitized;
        shader_morph_ = ShaderUniformMorphState{};
        return;
    }

    shader_morph_.active = true;
    shader_morph_.morph_frames_total = static_cast<std::uint16_t>(clamped_frames);
    shader_morph_.morph_frames_remaining = static_cast<std::uint16_t>(clamped_frames);
    shader_morph_.start_uniforms = shader_tuning_;
    shader_morph_.target_uniforms = sanitized;
    shader_morph_.tick_accum_sec = 0.0f;
}

ShaderUniformMorphSummary PresentationEcsWorld::shader_morph_summary() const noexcept {
    ShaderUniformMorphSummary out{};
    out.active = shader_morph_.active;
    out.remaining_frames = shader_morph_.morph_frames_remaining;
    out.total_frames = shader_morph_.morph_frames_total;
    if (shader_morph_.morph_frames_total == 0u) {
        out.progress_pct = 0.0f;
    } else if (!shader_morph_.active) {
        out.progress_pct = 100.0f;
    } else {
        const std::uint32_t done =
            static_cast<std::uint32_t>(shader_morph_.morph_frames_total) -
            static_cast<std::uint32_t>(
                std::min(shader_morph_.morph_frames_remaining, shader_morph_.morph_frames_total));
        out.progress_pct = std::clamp(
            (static_cast<float>(done) * 100.0f) /
                static_cast<float>(shader_morph_.morph_frames_total),
            0.0f,
            100.0f);
    }
    return out;
}

std::uint64_t PresentationEcsWorld::baseline_fx_scene_digest() noexcept {
    return compute_fx_scene_digest_from_fields(
        StadiumWeatherState{},
        RenderLayerMask{},
        ShaderUniformTuning{},
        {},
        0u,
        CameraDirectorOverride{},
        AmbientLightRigPresetId::daylight,
        0u,
        0u,
        0u);
}

void PresentationEcsWorld::set_ambient_light_rig(
    AmbientLightRigPresetId id,
    bool allow_rebirth_fx,
    bool apply_environment) noexcept {
    if (!allow_rebirth_fx) {
        return;
    }
    weather_cross_fade_.active = false;
    env_morph_ = EnvironmentLightingMorphState{};
    active_ambient_rig_ = make_ambient_light_rig_preset(id);
    start_ambient_rig_ = active_ambient_rig_;
    target_ambient_rig_ = active_ambient_rig_;
    if (apply_environment) {
        EnvironmentLightingState env = active_environment_lighting();
        env.ambient_r = active_ambient_rig_.ambient_r;
        env.ambient_g = active_ambient_rig_.ambient_g;
        env.ambient_b = active_ambient_rig_.ambient_b;
        env.ambient_intensity = active_ambient_rig_.ambient_intensity;
        env.desaturate = active_ambient_rig_.desaturate;
        env.vignette_boost = active_ambient_rig_.vignette_boost;
        environment_lights_.upsert(kEnvironmentEntityId, env);
    }
}

void PresentationEcsWorld::apply_environment_lighting(
    const EnvironmentLightingState& env,
    bool has_ambient_rig,
    AmbientLightRigPresetId rig_id,
    std::uint32_t morph_frames,
    bool allow_rebirth_fx) noexcept {
    if (!allow_rebirth_fx) {
        return;
    }
    auto sanitize = [](float v, float lo, float hi, float def_v) noexcept {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : def_v;
    };
    EnvironmentLightingState clean{};
    clean.ambient_r = sanitize(env.ambient_r, 0.0f, 4.0f, 1.0f);
    clean.ambient_g = sanitize(env.ambient_g, 0.0f, 4.0f, 1.0f);
    clean.ambient_b = sanitize(env.ambient_b, 0.0f, 4.0f, 1.0f);
    clean.ambient_intensity = sanitize(env.ambient_intensity, 0.0f, 4.0f, 1.0f);
    clean.flash_alpha = sanitize(env.flash_alpha, 0.0f, 1.0f, 0.0f);
    clean.flash_r = sanitize(env.flash_r, 0.0f, 1.0f, 1.0f);
    clean.flash_g = sanitize(env.flash_g, 0.0f, 1.0f, 1.0f);
    clean.flash_b = sanitize(env.flash_b, 0.0f, 1.0f, 1.0f);
    clean.vignette_boost = sanitize(env.vignette_boost, 0.0f, 1.0f, 0.0f);
    clean.desaturate = sanitize(env.desaturate, 0.0f, 1.0f, 0.0f);
    clean.chromatic_pulse = sanitize(env.chromatic_pulse, 0.0f, 1.0f, 0.0f);
    clean.contrast_boost = sanitize(env.contrast_boost, 0.0f, 1.0f, 0.0f);

    weather_cross_fade_.active = false;
    const std::uint32_t clamped_frames = std::min(morph_frames, kMaxShaderUniformMorphFrames);
    if (clamped_frames == 0u) {
        env_morph_ = EnvironmentLightingMorphState{};
        environment_lights_.upsert(kEnvironmentEntityId, clean);
        if (has_ambient_rig) {
            active_ambient_rig_ = make_ambient_light_rig_preset(rig_id);
            start_ambient_rig_ = active_ambient_rig_;
            target_ambient_rig_ = active_ambient_rig_;
        }
        return;
    }

    env_morph_.active = true;
    env_morph_.has_target_rig = has_ambient_rig;
    env_morph_.morph_frames_total = static_cast<std::uint16_t>(clamped_frames);
    env_morph_.morph_frames_remaining = static_cast<std::uint16_t>(clamped_frames);
    env_morph_.start_env = active_environment_lighting();
    env_morph_.target_env = clean;
    env_morph_.start_rig = active_ambient_rig_;
    env_morph_.target_rig = has_ambient_rig
        ? make_ambient_light_rig_preset(rig_id)
        : active_ambient_rig_;
    env_morph_.tick_accum_sec = 0.0f;
}

std::uint64_t PresentationEcsWorld::compute_fx_scene_digest(
    std::string_view custom_shader_id,
    std::uint64_t custom_shader_hash) const noexcept {
    std::uint32_t active_spot_count = 0u;
    std::uint64_t spot_xor_mix = 0u;
    std::uint64_t spot_sum_mix = 0u;

    const std::size_t n = spot_lights_.entities.size();
    for (std::size_t i = 0u; i < n; ++i) {
        if (spot_lights_.active[i] == 0u) {
            continue;
        }
        ++active_spot_count;
        const EntityId entity = spot_lights_.entities[i];
        float tx = 0.0f;
        float ty = 0.0f;
        if (const auto t_idx = transforms_.find_index(entity)) {
            tx = transforms_.x[*t_idx];
            ty = transforms_.y[*t_idx];
        }
        std::uint64_t lh = kFnv1a64Offset;
        fnv1a_u32(lh, entity);
        fnv1a_q1000(lh, tx);
        fnv1a_q1000(lh, ty);
        fnv1a_q1000(lh, spot_lights_.offset_x[i]);
        fnv1a_q1000(lh, spot_lights_.offset_y[i]);
        fnv1a_q1000(lh, spot_lights_.direction_rad[i]);
        fnv1a_q1000(lh, spot_lights_.cone_half_angle_rad[i]);
        fnv1a_q1000(lh, spot_lights_.softness[i]);
        fnv1a_q1000(lh, spot_lights_.range[i]);
        fnv1a_q1000(lh, spot_lights_.intensity[i]);
        fnv1a_q1000(lh, spot_lights_.r[i]);
        fnv1a_q1000(lh, spot_lights_.g[i]);
        fnv1a_q1000(lh, spot_lights_.b[i]);
        fnv1a_byte(lh, spot_lights_.attached_player_id[i]);
        const std::uint64_t mixed = splitmix64_mix(lh);
        spot_xor_mix ^= mixed;
        spot_sum_mix += mixed;
    }

    return compute_fx_scene_digest_from_fields(
        weather_,
        render_layers_,
        shader_tuning_,
        custom_shader_id,
        custom_shader_hash,
        camera_override_,
        active_ambient_rig_.id,
        active_spot_count,
        spot_xor_mix,
        spot_sum_mix,
        hd2d_camera_,
        sprite_rim_,
        dof_bloom_,
        color_grade_,
        atmosphere_,
        &camera_track_,
        &camera_track_player_);
}

PresentationEcsEntitySummary PresentationEcsWorld::entity_summary(
    std::string_view custom_shader_id,
    std::uint64_t custom_shader_hash) const noexcept {
    PresentationEcsEntitySummary s{};
    s.transform_count = transforms_.size();
    s.particle_count = particles_.size();
    s.shockwave_ring_count = shockwave_rings_.size();
    s.total_auras = boss_auras_.size();
    for (std::size_t i = 0u; i < boss_auras_.active.size(); ++i) {
        if (boss_auras_.active[i] != 0u) {
            ++s.active_auras;
        }
    }
    s.total_emitters = emitters_.size();
    for (std::size_t i = 0u; i < emitters_.active.size(); ++i) {
        if (emitters_.active[i] != 0u) {
            ++s.active_emitters;
            const EntityId eid = emitters_.entities[i];
            if (eid >= kFieldPlayerEntityBase && eid < kFieldPlayerEntityBase + 22u) {
                ++s.player_attached_emitters;
                s.active_emitter_player_mask |= (1u << static_cast<unsigned>(eid - kFieldPlayerEntityBase));
            } else {
                ++s.unbound_emitters;
            }
        }
    }
    for (std::size_t i = 0u; i < point_lights_.active.size(); ++i) {
        if (point_lights_.active[i] != 0u) {
            ++s.active_point_lights;
        }
    }
    for (std::size_t i = 0u; i < spot_lights_.active.size(); ++i) {
        if (spot_lights_.active[i] != 0u) {
            ++s.active_spot_lights;
        }
    }
    s.particle_occupancy_pct = std::clamp(
        (static_cast<float>(s.particle_count) * 100.0f) / static_cast<float>(kMaxActivePresentationParticles),
        0.0f,
        100.0f);
    s.shockwave_occupancy_pct = std::clamp(
        (static_cast<float>(s.shockwave_ring_count) * 100.0f) / static_cast<float>(kMaxActiveShockwaveRings),
        0.0f,
        100.0f);
    s.aura_occupancy_pct = std::clamp(
        (static_cast<float>(s.active_auras) * 100.0f) / static_cast<float>(kMaxActiveBossMomentAuras),
        0.0f,
        100.0f);
    s.point_light_occupancy_pct = std::clamp(
        (static_cast<float>(s.active_point_lights) * 100.0f) / 16.0f,
        0.0f,
        100.0f);
    s.spot_light_occupancy_pct = std::clamp(
        (static_cast<float>(s.active_spot_lights) * 100.0f) / 8.0f,
        0.0f,
        100.0f);
    s.render_layers = render_layers_;
    s.shader_tuning = shader_tuning_;
    s.shader_morph = shader_morph_summary();
    s.ambient_rig = active_ambient_rig_;
    s.hd2d_camera = hd2d_camera_;
    s.hd2d_camera_morph = hd2d_camera_morph_summary();
    s.hd2d_camera_preset = hd2d_camera_preset_;
    s.hd2d_camera_preset_custom = hd2d_camera_preset_custom_;
    s.sprite_rim_intensity = sprite_rim_.intensity;
    s.fx_scene_digest = compute_fx_scene_digest(custom_shader_id, custom_shader_hash);
    s.camera_zoom = camera_zoom_bias();
    s.weather_preset_id = static_cast<std::uint8_t>(weather_.kind);
    s.custom_glsl_active = !custom_shader_id.empty();
    return s;
}

PresentationPoolCaps PresentationEcsWorld::pool_caps() noexcept {
    PresentationPoolCaps caps{};
    caps.point_lights = 16u;
    caps.spot_lights = 8u;
    caps.particles = kMaxActivePresentationParticles;
    caps.shockwaves = kMaxActiveShockwaveRings;
    caps.auras = kMaxActiveBossMomentAuras;
    caps.emitters = kMaxParticleEmitterProfiles;
    caps.lighting_keyframes = kMaxLightingKeyframes;
    return caps;
}

} // namespace captain
