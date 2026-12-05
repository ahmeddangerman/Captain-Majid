#pragma once

#include "captain/classic_agy_script_vm.hpp"
#include "captain/match_runtime.hpp"
#include "captain/presentation_ecs.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace captain::agy {

// Fixed-schema presentation output registers compatible with ScriptContext /
// ScriptHookRegistry for Rebirth Boss-Like Moments. Ordered lexicographically
// by variable name to match ScriptHookRegistry::load() canonical schema order.
// Read-only `sim_*` inputs mirror simulation state without mutating gameplay.
enum class BossMomentRegister : std::size_t {
    boss_ambient_intensity_bp = 0u,
    boss_ambient_tint_b_bp = 1u,
    boss_ambient_tint_g_bp = 2u,
    boss_ambient_tint_r_bp = 3u,
    boss_aura_active = 4u,
    boss_aura_intensity_bp = 5u,
    boss_aura_radius_px = 6u,
    boss_aura_tier = 7u,
    boss_burst_particles = 8u,
    boss_camera_trauma_bp = 9u,
    boss_camera_zoom_bias_bp = 10u,
    boss_flash_alpha_bp = 11u,
    boss_point_light_intensity_bp = 12u,
    boss_point_light_radius_px = 13u,
    boss_vignette_boost_bp = 14u,

    sim_actor_id = 15u,
    sim_ball_x = 16u,
    sim_ball_y = 17u,
    sim_clock = 18u,
    sim_is_boss_stage = 19u,
    sim_is_duel = 20u,
    sim_is_special_shot = 21u,
    sim_score_diff = 22u,

    count = 23u
};

struct BossMomentPresentationOutputs {
    BossMomentAura aura{};
    EnvironmentLightingState environment{};
    CameraImpulse camera{};
    PointLight2D point_light{};
    std::uint32_t burst_particles = 0u;
    bool has_point_light = false;
};

inline std::vector<ScriptVariable> boss_moment_script_schema() {
    return {
        {"boss_ambient_intensity_bp", ScriptType::basis_points, 1000, 20000, 10000, true},
        {"boss_ambient_tint_b_bp", ScriptType::basis_points, 0, 20000, 10000, true},
        {"boss_ambient_tint_g_bp", ScriptType::basis_points, 0, 20000, 10000, true},
        {"boss_ambient_tint_r_bp", ScriptType::basis_points, 0, 20000, 10000, true},
        {"boss_aura_active", ScriptType::boolean, 0, 1, 0, true},
        {"boss_aura_intensity_bp", ScriptType::basis_points, 0, 30000, 0, true},
        {"boss_aura_radius_px", ScriptType::integer, 8, 256, 32, true},
        {"boss_aura_tier", ScriptType::integer, 0, 5, 0, true},
        {"boss_burst_particles", ScriptType::integer, 0, 256, 0, true},
        {"boss_camera_trauma_bp", ScriptType::basis_points, 0, 10000, 0, true},
        {"boss_camera_zoom_bias_bp", ScriptType::basis_points, -5000, 5000, 0, true},
        {"boss_flash_alpha_bp", ScriptType::basis_points, 0, 10000, 0, true},
        {"boss_point_light_intensity_bp", ScriptType::basis_points, 0, 30000, 0, true},
        {"boss_point_light_radius_px", ScriptType::integer, 8, 256, 48, true},
        {"boss_vignette_boost_bp", ScriptType::basis_points, 0, 10000, 0, true},

        {"sim_actor_id", ScriptType::integer, 0, 255, 0, false},
        {"sim_ball_x", ScriptType::integer, 0, 255, 128, false},
        {"sim_ball_y", ScriptType::integer, 0, 255, 128, false},
        {"sim_clock", ScriptType::integer, 0, 9999, 0, false},
        {"sim_is_boss_stage", ScriptType::boolean, 0, 1, 0, false},
        {"sim_is_duel", ScriptType::boolean, 0, 1, 0, false},
        {"sim_is_special_shot", ScriptType::boolean, 0, 1, 0, false},
        {"sim_score_diff", ScriptType::integer, -99, 99, 0, false}
    };
}

inline bool make_boss_moment_script_context(ScriptContext& output, ScriptError& error) {
    return make_script_context(boss_moment_script_schema(), output, error);
}

inline ScriptPack make_boss_moment_script_pack(std::vector<ScriptEntry> scripts) {
    ScriptPack pack;
    pack.version = 1u;
    pack.variables = boss_moment_script_schema();
    pack.scripts = std::move(scripts);
    return pack;
}

inline void reset_boss_moment_output_registers(ScriptContext& ctx) noexcept {
    const auto schema = boss_moment_script_schema();
    if (ctx.values.size() < schema.size()) {
        return;
    }
    for (std::size_t i = 0u; i <= static_cast<std::size_t>(BossMomentRegister::boss_vignette_boost_bp); ++i) {
        ctx.values[i] = schema[i].initial;
    }
}

inline std::int64_t clamp_register_value(
    const ScriptVariable& var,
    std::int64_t value) noexcept {
    return std::max(var.minimum, std::min(var.maximum, value));
}

inline void populate_boss_moment_inputs(
    ScriptContext& ctx,
    const MatchRuntimeState& state,
    const std::vector<MatchEvent>& events,
    bool is_boss_stage = false) noexcept {
    if (ctx.variables.size() < static_cast<std::size_t>(BossMomentRegister::count) ||
        ctx.values.size() < static_cast<std::size_t>(BossMomentRegister::count)) {
        return;
    }

    const FieldPhaseState& field = state.session.current.field;
    const std::int64_t clock_val = static_cast<std::int64_t>(state.session.current.clock.remaining);
    std::int64_t score_diff = 0;
    if (state.session.score.has_value()) {
        score_diff = static_cast<std::int64_t>(state.session.score->left_goals) -
                     static_cast<std::int64_t>(state.session.score->right_goals);
    }

    bool is_duel = false;
    bool is_special_shot = false;
    for (const MatchEvent& ev : events) {
        if (ev.presentation.kind == ControlPresentationKind::script) {
            if (ev.presentation.id == 10u || ev.presentation.id == 12u || ev.presentation.id == 69u) {
                is_duel = true;
            }
            if (ev.presentation.id == 50u) {
                is_special_shot = true;
            }
        }
    }

    const auto set_reg = [&](BossMomentRegister reg, std::int64_t raw) noexcept {
        const std::size_t idx = static_cast<std::size_t>(reg);
        ctx.values[idx] = clamp_register_value(ctx.variables[idx], raw);
    };

    set_reg(BossMomentRegister::sim_clock, clock_val);
    set_reg(BossMomentRegister::sim_score_diff, score_diff);
    set_reg(BossMomentRegister::sim_ball_x, static_cast<std::int64_t>(field.ball_x));
    set_reg(BossMomentRegister::sim_ball_y, static_cast<std::int64_t>(field.ball_y));
    set_reg(BossMomentRegister::sim_actor_id, static_cast<std::int64_t>(field.ball_owner));
    set_reg(BossMomentRegister::sim_is_duel, is_duel ? 1 : 0);
    set_reg(BossMomentRegister::sim_is_special_shot, is_special_shot ? 1 : 0);
    set_reg(BossMomentRegister::sim_is_boss_stage, is_boss_stage ? 1 : 0);
}

inline float bp_to_float(std::int64_t bp) noexcept {
    return static_cast<float>(bp) / static_cast<float>(script_basis_point_unit);
}

inline BossMomentPresentationOutputs read_boss_moment_outputs(const ScriptContext& ctx) noexcept {
    BossMomentPresentationOutputs out{};
    if (ctx.values.size() < static_cast<std::size_t>(BossMomentRegister::count)) {
        return out;
    }

    const auto reg = [&](BossMomentRegister r) noexcept -> std::int64_t {
        return ctx.values[static_cast<std::size_t>(r)];
    };

    out.aura.active = reg(BossMomentRegister::boss_aura_active) != 0;
    out.aura.actor_id = static_cast<std::uint8_t>(
        std::max<std::int64_t>(0, std::min<std::int64_t>(255, reg(BossMomentRegister::sim_actor_id))));
    out.aura.tier = static_cast<std::uint8_t>(
        std::max<std::int64_t>(0, std::min<std::int64_t>(5, reg(BossMomentRegister::boss_aura_tier))));
    out.aura.intensity = bp_to_float(reg(BossMomentRegister::boss_aura_intensity_bp));
    out.aura.radius = static_cast<float>(reg(BossMomentRegister::boss_aura_radius_px));

    out.environment.ambient_intensity = bp_to_float(reg(BossMomentRegister::boss_ambient_intensity_bp));
    out.environment.ambient_r = bp_to_float(reg(BossMomentRegister::boss_ambient_tint_r_bp));
    out.environment.ambient_g = bp_to_float(reg(BossMomentRegister::boss_ambient_tint_g_bp));
    out.environment.ambient_b = bp_to_float(reg(BossMomentRegister::boss_ambient_tint_b_bp));
    out.environment.flash_alpha = bp_to_float(reg(BossMomentRegister::boss_flash_alpha_bp));
    out.environment.vignette_boost = bp_to_float(reg(BossMomentRegister::boss_vignette_boost_bp));

    out.camera.trauma = bp_to_float(reg(BossMomentRegister::boss_camera_trauma_bp));
    out.camera.zoom_bias = bp_to_float(reg(BossMomentRegister::boss_camera_zoom_bias_bp));

    const std::int64_t burst = reg(BossMomentRegister::boss_burst_particles);
    out.burst_particles = static_cast<std::uint32_t>(std::max<std::int64_t>(0, std::min<std::int64_t>(256, burst)));

    const std::int64_t light_bp = reg(BossMomentRegister::boss_point_light_intensity_bp);
    if (light_bp > 0) {
        out.has_point_light = true;
        out.point_light.intensity = bp_to_float(light_bp);
        out.point_light.radius = static_cast<float>(reg(BossMomentRegister::boss_point_light_radius_px));
        out.point_light.active = true;
    }

    return out;
}

inline bool apply_boss_moment_outputs(
    const BossMomentPresentationOutputs& outputs,
    PresentationEcsWorld& ecs,
    EntityId target_entity,
    bool allow_rebirth_fx) {
    if (!allow_rebirth_fx) {
        return false;
    }

    ecs.environment_lights().upsert(kEnvironmentEntityId, outputs.environment);

    CameraImpulse cam = ecs.active_camera_impulse();
    cam.trauma = std::max(cam.trauma, outputs.camera.trauma);
    cam.zoom_bias = outputs.camera.zoom_bias;
    ecs.camera_impulses().upsert(kCameraEntityId, cam);

    if (outputs.aura.active && target_entity != kInvalidEntityId) {
        ecs.boss_auras().upsert(target_entity, outputs.aura);
    }

    if (outputs.has_point_light && target_entity != kInvalidEntityId) {
        ecs.point_lights().upsert(target_entity, outputs.point_light);
    }

    if (outputs.burst_particles > 0u) {
        const auto tx = ecs.transforms().read(target_entity);
        const float ox = tx.has_value() ? tx->x : 128.0f;
        const float oy = tx.has_value() ? tx->y : 120.0f;
        ParticleEmitter2D spec{};
        spec.lifetime_sec = 0.55f;
        spec.speed_min = 20.0f;
        spec.speed_max = 75.0f;
        spec.size_px = 2.5f;
        spec.additive = true;
        ecs.spawn_particle_burst(ox, oy, outputs.burst_particles, spec);
    }

    return true;
}

} // namespace captain::agy
