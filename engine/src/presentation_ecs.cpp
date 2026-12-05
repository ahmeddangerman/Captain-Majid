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
    if (v < 0.0f) {
        return 0.0f;
    }
    if (v > 1.0f) {
        return 1.0f;
    }
    return v;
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

bool ParticleEmitter2DPool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> ParticleEmitter2DPool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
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
        color_end_rgba[i], additive[i] != 0u, active[i] != 0u
    };
}

void ParticleEmitter2DPool::upsert(EntityId entity, const ParticleEmitter2D& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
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
        return;
    }
    const std::size_t i = entities.size();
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
    index_by_entity.emplace(entity, i);
}

bool ParticleEmitter2DPool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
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
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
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
    index_by_entity.clear();
}

// ---------------------------------------------------------------------------
// PointLight2DPool
// ---------------------------------------------------------------------------

bool PointLight2DPool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> PointLight2DPool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<PointLight2D> PointLight2DPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return PointLight2D{offset_x[i], offset_y[i], radius[i], intensity[i], r[i], g[i], b[i], active[i] != 0u};
}

void PointLight2DPool::upsert(EntityId entity, const PointLight2D& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        offset_x[i] = value.offset_x;
        offset_y[i] = value.offset_y;
        radius[i] = value.radius;
        intensity[i] = value.intensity;
        r[i] = value.r;
        g[i] = value.g;
        b[i] = value.b;
        active[i] = value.active ? 1u : 0u;
        return;
    }
    const std::size_t i = entities.size();
    entities.push_back(entity);
    offset_x.push_back(value.offset_x);
    offset_y.push_back(value.offset_y);
    radius.push_back(value.radius);
    intensity.push_back(value.intensity);
    r.push_back(value.r);
    g.push_back(value.g);
    b.push_back(value.b);
    active.push_back(value.active ? 1u : 0u);
    index_by_entity.emplace(entity, i);
}

bool PointLight2DPool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
    swap_pop(entities, i);
    swap_pop(offset_x, i);
    swap_pop(offset_y, i);
    swap_pop(radius, i);
    swap_pop(intensity, i);
    swap_pop(r, i);
    swap_pop(g, i);
    swap_pop(b, i);
    swap_pop(active, i);
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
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
    index_by_entity.clear();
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
        vignette_boost[i], desaturate[i]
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
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        shake_x[i] = value.shake_x;
        shake_y[i] = value.shake_y;
        trauma[i] = value.trauma;
        decay_per_sec[i] = value.decay_per_sec;
        zoom_bias[i] = value.zoom_bias;
        return;
    }
    const std::size_t i = entities.size();
    entities.push_back(entity);
    shake_x.push_back(value.shake_x);
    shake_y.push_back(value.shake_y);
    trauma.push_back(value.trauma);
    decay_per_sec.push_back(value.decay_per_sec);
    zoom_bias.push_back(value.zoom_bias);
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

bool BossMomentAuraPool::contains(EntityId entity) const noexcept {
    return index_by_entity.find(entity) != index_by_entity.end();
}

std::optional<std::size_t> BossMomentAuraPool::find_index(EntityId entity) const noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<BossMomentAura> BossMomentAuraPool::read(EntityId entity) const noexcept {
    const auto idx = find_index(entity);
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const std::size_t i = *idx;
    return BossMomentAura{
        active[i] != 0u, actor_id[i], tier[i], intensity[i],
        pulse_hz[i], phase_sec[i], radius[i], primary_rgba[i], secondary_rgba[i]
    };
}

void BossMomentAuraPool::upsert(EntityId entity, const BossMomentAura& value) {
    if (entity == kInvalidEntityId) {
        return;
    }
    const auto it = index_by_entity.find(entity);
    if (it != index_by_entity.end()) {
        const std::size_t i = it->second;
        active[i] = value.active ? 1u : 0u;
        actor_id[i] = value.actor_id;
        tier[i] = value.tier;
        intensity[i] = value.intensity;
        pulse_hz[i] = value.pulse_hz;
        phase_sec[i] = value.phase_sec;
        radius[i] = value.radius;
        primary_rgba[i] = value.primary_rgba;
        secondary_rgba[i] = value.secondary_rgba;
        return;
    }
    const std::size_t i = entities.size();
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
    index_by_entity.emplace(entity, i);
}

bool BossMomentAuraPool::remove(EntityId entity) noexcept {
    const auto it = index_by_entity.find(entity);
    if (it == index_by_entity.end()) {
        return false;
    }
    const std::size_t i = it->second;
    const EntityId last_entity = entities.back();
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
    if (i < entities.size()) {
        index_by_entity[last_entity] = i;
    }
    index_by_entity.erase(it);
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
    index_by_entity.clear();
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
}

// ---------------------------------------------------------------------------
// PresentationEcsWorld
// ---------------------------------------------------------------------------

PresentationEcsWorld::PresentationEcsWorld() {
    reset();
}

void PresentationEcsWorld::reset() noexcept {
    transforms_.clear();
    velocities_.clear();
    sprites_.clear();
    emitters_.clear();
    point_lights_.clear();
    environment_lights_.clear();
    camera_impulses_.clear();
    boss_auras_.clear();
    particles_.clear();
    weather_ = StadiumWeatherState{};
    visual_rng_state_ = 0x9E3779B9u;
    sync_count_ = 0u;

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
    for (std::uint32_t n = 0u; n < count; ++n) {
        if (particles_.size() >= kMaxActivePresentationParticles) {
            break;
        }
        const float angle = (next_unit_float() - 0.5f) * spec.spread_rad;
        const float speed = smin + next_unit_float() * (smax - smin);
        particles_.x.push_back(origin_x);
        particles_.y.push_back(origin_y);
        particles_.vx.push_back(std::cos(angle) * speed);
        particles_.vy.push_back(std::sin(angle) * speed);
        particles_.age_sec.push_back(0.0f);
        particles_.lifetime_sec.push_back(lifetime);
        particles_.size_px.push_back(std::max(1.0f, spec.size_px));
        particles_.color_start_rgba.push_back(spec.color_start_rgba);
        particles_.color_end_rgba.push_back(spec.color_end_rgba);
        particles_.additive.push_back(spec.additive ? 1u : 0u);
    }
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
        boss_auras_.clear();
        weather_ = StadiumWeatherState{};
        step_presentation(dt_sec);
        return;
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
                point_lights_.upsert(owner_entity, PointLight2D{
                    0.0f, 0.0f, 56.0f, 1.35f, 1.0f, 0.85f, 0.40f, true
                });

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
        environment_lights_.upsert(kEnvironmentEntityId, env);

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
    weather_.kind = kind;
    weather_.intensity = clamped;
    weather_.phase_sec = 0.0f;

    EnvironmentLightingState env = active_environment_lighting();
    switch (kind) {
        case StadiumWeatherKind::clear:
            env.ambient_r = 1.0f;
            env.ambient_g = 1.0f;
            env.ambient_b = 1.0f;
            env.ambient_intensity = 1.0f;
            env.desaturate = 0.0f;
            env.vignette_boost = 0.0f;
            break;
        case StadiumWeatherKind::stadium_rain:
            weather_.wind_x = -36.0f * clamped;
            env.ambient_r = 0.65f;
            env.ambient_g = 0.75f;
            env.ambient_b = 0.95f;
            env.ambient_intensity = 0.78f;
            env.desaturate = 0.18f * clamped;
            env.vignette_boost = 0.20f * clamped;
            for (std::uint32_t i = 0u; i < 24u; ++i) {
                if (particles_.size() >= kMaxActivePresentationParticles) {
                    break;
                }
                particles_.x.push_back(next_unit_float() * 256.0f);
                particles_.y.push_back(next_unit_float() * 200.0f);
                particles_.vx.push_back(weather_.wind_x);
                particles_.vy.push_back(180.0f + next_unit_float() * 80.0f);
                particles_.age_sec.push_back(0.0f);
                particles_.lifetime_sec.push_back(0.65f);
                particles_.size_px.push_back(1.5f);
                particles_.color_start_rgba.push_back(0x90C8FFFFu);
                particles_.color_end_rgba.push_back(0x5088D880u);
                particles_.additive.push_back(0u);
            }
            break;
        case StadiumWeatherKind::dusk_floodlights:
            env.ambient_r = 0.58f;
            env.ambient_g = 0.52f;
            env.ambient_b = 0.72f;
            env.ambient_intensity = 0.70f;
            env.vignette_boost = 0.30f * clamped;
            break;
        case StadiumWeatherKind::golden_overdrive:
            env.ambient_r = 1.15f;
            env.ambient_g = 0.96f;
            env.ambient_b = 0.72f;
            env.ambient_intensity = 1.05f;
            env.vignette_boost = 0.25f * clamped;
            break;
    }
    environment_lights_.upsert(kEnvironmentEntityId, env);
    return true;
}

void PresentationEcsWorld::step_presentation(float dt_sec) {
    if (dt_sec <= 0.0f) {
        return;
    }

    if (weather_.kind == StadiumWeatherKind::stadium_rain && weather_.intensity > 0.01f) {
        weather_.phase_sec += dt_sec;
        const std::uint32_t drops = static_cast<std::uint32_t>(std::max(1.0f, std::round(4.0f * weather_.intensity)));
        for (std::uint32_t i = 0u; i < drops; ++i) {
            if (particles_.size() >= kMaxActivePresentationParticles) {
                break;
            }
            particles_.x.push_back(next_unit_float() * 256.0f);
            particles_.y.push_back(next_unit_float() * 24.0f);
            particles_.vx.push_back(weather_.wind_x);
            particles_.vy.push_back(180.0f + next_unit_float() * 80.0f);
            particles_.age_sec.push_back(0.0f);
            particles_.lifetime_sec.push_back(0.65f);
            particles_.size_px.push_back(1.5f);
            particles_.color_start_rgba.push_back(0x90C8FFFFu);
            particles_.color_end_rgba.push_back(0x5088D880u);
            particles_.additive.push_back(0u);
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
                emitters_.color_end_rgba[i], emitters_.additive[i] != 0u, true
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
            continue;
        }
        particles_.x[p] += particles_.vx[p] * dt_sec;
        particles_.y[p] += particles_.vy[p] * dt_sec;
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

    // 5. Decay environment flash and vignette boost.
    for (std::size_t i = 0u; i < environment_lights_.size(); ++i) {
        environment_lights_.flash_alpha[i] = clamp01(environment_lights_.flash_alpha[i] - 2.5f * dt_sec);
        environment_lights_.vignette_boost[i] = clamp01(environment_lights_.vignette_boost[i] - 0.8f * dt_sec);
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
}

EnvironmentLightingState PresentationEcsWorld::active_environment_lighting() const noexcept {
    const auto env = environment_lights_.read(kEnvironmentEntityId);
    if (env.has_value()) {
        return *env;
    }
    return EnvironmentLightingState{};
}

CameraImpulse PresentationEcsWorld::active_camera_impulse() const noexcept {
    const auto cam = camera_impulses_.read(kCameraEntityId);
    if (cam.has_value()) {
        return *cam;
    }
    return CameraImpulse{};
}

} // namespace captain
