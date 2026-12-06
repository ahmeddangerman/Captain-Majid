#pragma once

#include "captain/classic_agy_script_vm.hpp"
#include "captain/match_runtime.hpp"
#include "captain/presentation_ecs.hpp"

#include <algorithm>
#include <array>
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

enum class BossMomentArchetype : std::uint8_t {
    overdrive_aura = 0u,
    floodlight_surge = 1u,
    keeper_iron_wall = 2u,
    stadium_rain = 3u,
    stadium_snow = 4u,
    dusk_sunset = 5u,
    night_championship = 6u
};

struct BossMomentBannerText {
    std::string_view en{};
    std::string_view ar{};
    std::string_view ja{};
    bool ar_is_rtl = true;
};

struct BossMomentArchetypePreset {
    BossMomentArchetype archetype = BossMomentArchetype::overdrive_aura;
    std::string_view id{"overdrive_aura"};
    BossMomentBannerText banner{};
    BossMomentPresentationOutputs presentation{};
    StadiumWeatherKind weather = StadiumWeatherKind::clear;
    float weather_intensity = 0.0f;
};

inline bool parse_boss_moment_archetype(
    std::string_view name,
    BossMomentArchetype& out_archetype) noexcept {
    if (name == "overdrive_aura") {
        out_archetype = BossMomentArchetype::overdrive_aura;
        return true;
    }
    if (name == "floodlight_surge") {
        out_archetype = BossMomentArchetype::floodlight_surge;
        return true;
    }
    if (name == "keeper_iron_wall") {
        out_archetype = BossMomentArchetype::keeper_iron_wall;
        return true;
    }
    if (name == "stadium_rain") {
        out_archetype = BossMomentArchetype::stadium_rain;
        return true;
    }
    if (name == "stadium_snow") {
        out_archetype = BossMomentArchetype::stadium_snow;
        return true;
    }
    if (name == "dusk_sunset") {
        out_archetype = BossMomentArchetype::dusk_sunset;
        return true;
    }
    if (name == "night_championship") {
        out_archetype = BossMomentArchetype::night_championship;
        return true;
    }
    return false;
}

inline std::string_view boss_moment_archetype_name(BossMomentArchetype archetype) noexcept {
    switch (archetype) {
        case BossMomentArchetype::overdrive_aura: return "overdrive_aura";
        case BossMomentArchetype::floodlight_surge: return "floodlight_surge";
        case BossMomentArchetype::keeper_iron_wall: return "keeper_iron_wall";
        case BossMomentArchetype::stadium_rain: return "stadium_rain";
        case BossMomentArchetype::stadium_snow: return "stadium_snow";
        case BossMomentArchetype::dusk_sunset: return "dusk_sunset";
        case BossMomentArchetype::night_championship: return "night_championship";
    }
    return "overdrive_aura";
}

inline BossMomentArchetypePreset builtin_boss_moment_archetype(BossMomentArchetype archetype) noexcept {
    BossMomentArchetypePreset preset{};
    preset.archetype = archetype;
    preset.id = boss_moment_archetype_name(archetype);

    switch (archetype) {
        case BossMomentArchetype::overdrive_aura:
            preset.banner = BossMomentBannerText{
                "OVERDRIVE STRIKE AURA",
                "\u0647\u0627\u0644\u0629 \u0627\u0644\u062a\u0633\u062f\u064a\u062f \u0627\u0644\u062e\u0627\u0631\u0642\u0629",
                "\u30aa\u30fc\u30d0\u30fc\u30c9\u30e9\u30a4\u30d6\u5fc5\u6bba\u30aa\u30fc\u30e9",
                true
            };
            preset.presentation.aura = BossMomentAura{
                true, 10u, 3u, 1.85f, 4.0f, 0.0f, 48.0f, 0xFFD700FFu, 0xFF4010FFu
            };
            preset.presentation.environment = EnvironmentLightingState{
                1.08f, 0.90f, 0.72f, 0.78f, 0.35f, 1.0f, 0.92f, 0.75f, 0.30f, 0.0f
            };
            preset.presentation.camera = CameraImpulse{0.0f, 0.0f, 0.70f, 2.5f, 0.12f};
            preset.presentation.point_light = PointLight2D{0.0f, 0.0f, 72.0f, 1.8f, 1.0f, 0.80f, 0.35f, true};
            preset.presentation.has_point_light = true;
            preset.presentation.burst_particles = 28u;
            preset.weather = StadiumWeatherKind::golden_overdrive;
            preset.weather_intensity = 0.85f;
            break;

        case BossMomentArchetype::floodlight_surge:
            preset.banner = BossMomentBannerText{
                "STADIUM FLOODLIGHT SURGE",
                "\u062a\u0648\u0647\u062c \u0623\u0636\u0648\u0627\u0621 \u0627\u0644\u0645\u0644\u0639\u0628",
                "\u30b9\u30bf\u30b8\u30a2\u30e0\u7167\u660e\u30b5\u30fc\u30b8",
                true
            };
            preset.presentation.aura = BossMomentAura{
                true, 0u, 2u, 1.35f, 3.0f, 0.0f, 40.0f, 0xE8F6FFFFu, 0x70C8FFFFu
            };
            preset.presentation.environment = EnvironmentLightingState{
                0.70f, 0.75f, 0.95f, 0.72f, 0.55f, 0.95f, 0.98f, 1.0f, 0.25f, 0.0f
            };
            preset.presentation.camera = CameraImpulse{0.0f, 0.0f, 0.40f, 2.5f, 0.06f};
            preset.presentation.point_light = PointLight2D{0.0f, 0.0f, 96.0f, 2.0f, 0.90f, 0.95f, 1.0f, true};
            preset.presentation.has_point_light = true;
            preset.presentation.burst_particles = 18u;
            preset.weather = StadiumWeatherKind::dusk_floodlights;
            preset.weather_intensity = 0.90f;
            break;

        case BossMomentArchetype::keeper_iron_wall:
            preset.banner = BossMomentBannerText{
                "KEEPER IRON WALL",
                "\u0627\u0644\u062d\u0627\u0631\u0633 \u0627\u0644\u062c\u062f\u0627\u0631 \u0627\u0644\u062d\u062f\u064a\u062f\u064a",
                "\u9244\u58c1\u30ad\u30fc\u30d1\u30fc\u9632\u885b",
                true
            };
            preset.presentation.aura = BossMomentAura{
                true, 1u, 3u, 1.75f, 5.0f, 0.0f, 44.0f, 0x40C8FFFFu, 0xFFFFFFFFu
            };
            preset.presentation.environment = EnvironmentLightingState{
                0.68f, 0.80f, 1.10f, 0.82f, 0.40f, 0.75f, 0.92f, 1.0f, 0.35f, 0.10f
            };
            preset.presentation.camera = CameraImpulse{0.0f, 0.0f, 0.80f, 2.8f, 0.10f};
            preset.presentation.point_light = PointLight2D{0.0f, 0.0f, 68.0f, 1.65f, 0.45f, 0.85f, 1.0f, true};
            preset.presentation.has_point_light = true;
            preset.presentation.burst_particles = 24u;
            preset.weather = StadiumWeatherKind::clear;
            preset.weather_intensity = 0.0f;
            break;

        case BossMomentArchetype::stadium_rain:
            preset.banner = BossMomentBannerText{
                "STADIUM NIGHT RAIN",
                "\u0623\u0645\u0637\u0627\u0631 \u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u0644\u064a\u0644\u064a\u0629",
                "\u30ca\u30a4\u30bf\u30fc\u30ec\u30a4\u30f3",
                true
            };
            preset.presentation.aura = BossMomentAura{
                false, 0u, 0u, 0.0f, 2.0f, 0.0f, 24.0f, 0x70B0FFFFu, 0xA0D8FFFFu
            };
            preset.presentation.environment = EnvironmentLightingState{
                0.65f, 0.75f, 0.95f, 0.78f, 0.0f, 1.0f, 1.0f, 1.0f, 0.20f, 0.18f
            };
            preset.presentation.camera = CameraImpulse{0.0f, 0.0f, 0.15f, 2.0f, 0.0f};
            preset.presentation.point_light = PointLight2D{0.0f, 0.0f, 80.0f, 1.15f, 0.75f, 0.88f, 1.0f, true};
            preset.presentation.has_point_light = true;
            preset.presentation.burst_particles = 16u;
            preset.weather = StadiumWeatherKind::stadium_rain;
            preset.weather_intensity = 1.0f;
            break;

        case BossMomentArchetype::stadium_snow:
            preset.banner = BossMomentBannerText{
                "WINTER STADIUM SNOW",
                "\u062B\u0644\u0648\u062C \u0627\u0644\u0645\u0644\u0639\u0628 \u0627\u0644\u0634\u062A\u0648\u064A\u0629",
                "\u30A6\u30A4\u30F3\u30BF\u30FC\u30B9\u30CE\u30FC",
                true
            };
            preset.presentation.aura = BossMomentAura{
                false, 0u, 0u, 0.0f, 2.0f, 0.0f, 24.0f, 0xE8F6FFFFu, 0xA0D8FFFFu
            };
            preset.presentation.environment = EnvironmentLightingState{
                0.84f, 0.90f, 1.05f, 0.88f, 0.0f, 1.0f, 1.0f, 1.0f, 0.15f, 0.10f
            };
            preset.presentation.camera = CameraImpulse{0.0f, 0.0f, 0.05f, 2.0f, 0.0f};
            preset.presentation.point_light = PointLight2D{0.0f, 0.0f, 72.0f, 0.90f, 0.90f, 0.96f, 1.0f, true};
            preset.presentation.has_point_light = true;
            preset.presentation.burst_particles = 20u;
            preset.weather = StadiumWeatherKind::stadium_snow;
            preset.weather_intensity = 1.0f;
            break;

        case BossMomentArchetype::dusk_sunset:
            preset.banner = BossMomentBannerText{
                "GOLDEN DUSK SUNSET",
                "\u063A\u0631\u0648\u0628 \u0627\u0644\u0634\u0645\u0633 \u0627\u0644\u0630\u0647\u0628\u064A",
                "\u30B5\u30F3\u30BB\u30C3\u30C8\u30C0\u30B9\u30AF",
                true
            };
            preset.presentation.aura = BossMomentAura{
                true, 0u, 1u, 1.15f, 2.5f, 0.0f, 36.0f, 0xFFB860FFu, 0xFF7040FFu
            };
            preset.presentation.environment = EnvironmentLightingState{
                1.18f, 0.78f, 0.56f, 0.86f, 0.20f, 1.0f, 0.82f, 0.55f, 0.28f, 0.05f
            };
            preset.presentation.camera = CameraImpulse{0.0f, 0.0f, 0.15f, 2.2f, 0.02f};
            preset.presentation.point_light = PointLight2D{0.0f, 0.0f, 84.0f, 1.10f, 1.0f, 0.78f, 0.45f, true};
            preset.presentation.has_point_light = true;
            preset.presentation.burst_particles = 14u;
            preset.weather = StadiumWeatherKind::dusk_sunset;
            preset.weather_intensity = 1.0f;
            break;

        case BossMomentArchetype::night_championship:
            preset.banner = BossMomentBannerText{
                "CHAMPIONSHIP NIGHT LIGHTS",
                "\u0623\u0636\u0648\u0627\u0621 \u0627\u0644\u0628\u0637\u0648\u0644\u0629 \u0627\u0644\u0644\u064A\u0644\u064A\u0629",
                "\u30CA\u30A4\u30C8\u30C1\u30E3\u30F3\u30D4\u30AA\u30F3\u30B7\u30C3\u30D7",
                true
            };
            preset.presentation.aura = BossMomentAura{
                true, 0u, 2u, 1.45f, 3.2f, 0.0f, 42.0f, 0xFFFFFFFFu, 0x80C8FFFFu
            };
            preset.presentation.environment = EnvironmentLightingState{
                0.48f, 0.54f, 0.76f, 0.72f, 0.30f, 0.90f, 0.96f, 1.0f, 0.34f, 0.04f
            };
            preset.presentation.camera = CameraImpulse{0.0f, 0.0f, 0.25f, 2.5f, 0.04f};
            preset.presentation.point_light = PointLight2D{0.0f, 0.0f, 88.0f, 1.40f, 0.95f, 0.98f, 1.0f, true};
            preset.presentation.has_point_light = true;
            preset.presentation.burst_particles = 20u;
            preset.weather = StadiumWeatherKind::night_championship;
            preset.weather_intensity = 1.0f;
            break;
    }
    return preset;
}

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

inline ScriptPack boss_moment_archetype_pack() {
    return make_boss_moment_script_pack({
        ScriptEntry{
            "archetype_overdrive_aura",
            ScriptHook::on_shot_compare,
            true,
            "if (sim_is_boss_stage && sim_is_special_shot) { "
            "boss_aura_active = true; boss_aura_tier = 3; "
            "boss_aura_intensity_bp = 1.8500; boss_aura_radius_px = 48; "
            "boss_ambient_intensity_bp = 0.7800; boss_ambient_tint_r_bp = 1.0800; "
            "boss_ambient_tint_g_bp = 0.9000; boss_ambient_tint_b_bp = 0.7200; "
            "boss_flash_alpha_bp = 0.3500; boss_vignette_boost_bp = 0.3000; "
            "boss_camera_trauma_bp = 0.7000; boss_camera_zoom_bias_bp = 0.1200; "
            "boss_burst_particles = 28; boss_point_light_intensity_bp = 1.8000; "
            "boss_point_light_radius_px = 72; }"
        },
        ScriptEntry{
            "archetype_keeper_iron_wall",
            ScriptHook::on_keeper_duel,
            true,
            "if (sim_is_duel) { "
            "boss_aura_active = true; boss_aura_tier = 3; "
            "boss_aura_intensity_bp = 1.7500; boss_aura_radius_px = 44; "
            "boss_ambient_intensity_bp = 0.8200; boss_ambient_tint_r_bp = 0.6800; "
            "boss_ambient_tint_g_bp = 0.8000; boss_ambient_tint_b_bp = 1.1000; "
            "boss_flash_alpha_bp = 0.4000; boss_vignette_boost_bp = 0.3500; "
            "boss_camera_trauma_bp = 0.8000; boss_camera_zoom_bias_bp = 0.1000; "
            "boss_burst_particles = 24; boss_point_light_intensity_bp = 1.6500; "
            "boss_point_light_radius_px = 68; }"
        },
        ScriptEntry{
            "archetype_floodlight_surge",
            ScriptHook::on_goal,
            true,
            "boss_aura_active = true; boss_aura_tier = 2; "
            "boss_aura_intensity_bp = 1.3500; boss_aura_radius_px = 40; "
            "boss_ambient_intensity_bp = 0.7200; boss_ambient_tint_r_bp = 0.7000; "
            "boss_ambient_tint_g_bp = 0.7500; boss_ambient_tint_b_bp = 0.9500; "
            "boss_flash_alpha_bp = 0.5500; boss_vignette_boost_bp = 0.2500; "
            "boss_camera_trauma_bp = 0.4000; boss_burst_particles = 18; "
            "boss_point_light_intensity_bp = 2.0000; boss_point_light_radius_px = 96;"
        }
    });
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

inline bool apply_boss_moment_archetype(
    BossMomentArchetype archetype,
    PresentationEcsWorld& ecs,
    EntityId target_entity,
    bool allow_rebirth_fx,
    BossMomentBannerText* out_banner = nullptr) {
    if (!allow_rebirth_fx) {
        return false;
    }
    const BossMomentArchetypePreset preset = builtin_boss_moment_archetype(archetype);
    if (preset.weather != StadiumWeatherKind::clear) {
        ecs.apply_weather_effect(preset.weather, preset.weather_intensity, true);
    }
    if (!apply_boss_moment_outputs(preset.presentation, ecs, target_entity, true)) {
        return false;
    }
    if (out_banner != nullptr) {
        *out_banner = preset.banner;
    }
    return true;
}

inline constexpr std::size_t kMaxBossEventRules = 16u;

struct BossEventRule {
    SimPresentationEventKind event_kind = SimPresentationEventKind::special_shot_launch;
    std::uint16_t min_intensity_x100 = 0u;
    std::uint32_t cooldown_frames = 0u;
    bool once_per_half = false;
    BossMomentArchetype archetype = BossMomentArchetype::overdrive_aura;
    StadiumWeatherKind weather_override = StadiumWeatherKind::clear;
    float camera_trauma_boost = 0.0f;
    bool enabled = true;
};

struct BossScriptHooksTelemetry {
    std::uint32_t rules_loaded = 0u;
    std::uint64_t triggers_fired = 0u;
    bool has_last_trigger = false;
    BossMomentArchetype last_triggered_archetype = BossMomentArchetype::overdrive_aura;
    SimPresentationEventKind last_event_kind = SimPresentationEventKind::ball_kick;
};

// Fixed-size POD dispatcher binding SimPresentationEvent transitions onto
// BossMomentArchetype presentations with strictly 0 heap allocations per frame.
class BossEventRuleDispatcher {
public:
    BossEventRuleDispatcher() noexcept = default;

    void reset() noexcept {
        last_fired_frame_.fill(0u);
        fired_this_half_.fill(0u);
        frame_counter_ = 0u;
        triggers_fired_ = 0u;
        last_period_bucket_ = 0u;
        has_last_trigger_ = false;
        last_archetype_ = BossMomentArchetype::overdrive_aura;
        last_event_kind_ = SimPresentationEventKind::ball_kick;
    }

    void clear_rules() noexcept {
        rules_.fill(BossEventRule{});
        rule_count_ = 0u;
        reset();
    }

    void reset_half_latches() noexcept {
        fired_this_half_.fill(0u);
    }

    bool add_rule(const BossEventRule& rule) noexcept {
        if (rule_count_ >= kMaxBossEventRules) {
            return false;
        }
        rules_[rule_count_] = rule;
        last_fired_frame_[rule_count_] = 0u;
        fired_this_half_[rule_count_] = 0u;
        ++rule_count_;
        return true;
    }

    std::size_t set_rules(const BossEventRule* rules, std::size_t count) noexcept {
        clear_rules();
        if (!rules || count == 0u) {
            return 0u;
        }
        const std::size_t limit = (std::min)(count, kMaxBossEventRules);
        for (std::size_t i = 0u; i < limit; ++i) {
            (void)add_rule(rules[i]);
        }
        return rule_count_;
    }

    void load_default_rebirth_rules() noexcept {
        clear_rules();
        (void)add_rule(BossEventRule{
            SimPresentationEventKind::special_shot_launch, 100u, 12u, false,
            BossMomentArchetype::overdrive_aura, StadiumWeatherKind::clear, 0.10f, true
        });
        (void)add_rule(BossEventRule{
            SimPresentationEventKind::goal_scored, 100u, 0u, false,
            BossMomentArchetype::floodlight_surge, StadiumWeatherKind::clear, 0.15f, true
        });
        (void)add_rule(BossEventRule{
            SimPresentationEventKind::keeper_save_or_deflect, 100u, 12u, false,
            BossMomentArchetype::keeper_iron_wall, StadiumWeatherKind::clear, 0.08f, true
        });
        (void)add_rule(BossEventRule{
            SimPresentationEventKind::pk_shot_launch, 100u, 0u, false,
            BossMomentArchetype::night_championship, StadiumWeatherKind::clear, 0.10f, true
        });
    }

    std::size_t evaluate_events(
        const SimPresentationEvent* events,
        std::size_t event_count,
        std::uint8_t period_bucket,
        PresentationEcsWorld& ecs,
        EntityId default_target_entity,
        bool allow_rebirth_fx,
        BossMomentBannerText* out_banner = nullptr) noexcept {
        ++frame_counter_;
        if (period_bucket != last_period_bucket_) {
            reset_half_latches();
            last_period_bucket_ = period_bucket;
        }
        // Strictly bypassed in Classic Original mode: 0 triggers fired, 0 mutations.
        if (!allow_rebirth_fx || !events || event_count == 0u || rule_count_ == 0u) {
            return 0u;
        }

        std::size_t triggered_this_step = 0u;
        for (std::size_t e = 0u; e < event_count; ++e) {
            const SimPresentationEvent& ev = events[e];
            if (ev.kind == SimPresentationEventKind::halftime_or_fulltime_whistle) {
                reset_half_latches();
            }
            const std::uint16_t intensity_x100 = sim_event_intensity_x100(ev.intensity);
            const EntityId target_entity =
                (ev.actor_id >= 1u && ev.actor_id <= 21u)
                    ? (kFieldPlayerEntityBase + static_cast<EntityId>(ev.actor_id))
                    : (default_target_entity != kInvalidEntityId ? default_target_entity : kBallEntityId);

            for (std::size_t r = 0u; r < rule_count_; ++r) {
                const BossEventRule& rule = rules_[r];
                if (!rule.enabled || rule.event_kind != ev.kind) {
                    continue;
                }
                if (intensity_x100 < rule.min_intensity_x100) {
                    continue;
                }
                if (rule.once_per_half && fired_this_half_[r] != 0u) {
                    continue;
                }
                if (rule.cooldown_frames > 0u &&
                    last_fired_frame_[r] != 0u &&
                    (frame_counter_ - last_fired_frame_[r]) < static_cast<std::uint64_t>(rule.cooldown_frames)) {
                    continue;
                }

                if (apply_boss_moment_archetype(rule.archetype, ecs, target_entity, true, out_banner)) {
                    if (rule.weather_override != StadiumWeatherKind::clear) {
                        (void)ecs.apply_weather_effect(rule.weather_override, 1.0f, true);
                    }
                    if (rule.camera_trauma_boost > 0.0f) {
                        CameraImpulse cam = ecs.active_camera_impulse();
                        cam.trauma = (std::min)(1.0f, cam.trauma + rule.camera_trauma_boost);
                        ecs.camera_impulses().upsert(kCameraEntityId, cam);
                    }
                    last_fired_frame_[r] = frame_counter_;
                    if (rule.once_per_half) {
                        fired_this_half_[r] = 1u;
                    }
                    ++triggers_fired_;
                    ++triggered_this_step;
                    has_last_trigger_ = true;
                    last_archetype_ = rule.archetype;
                    last_event_kind_ = ev.kind;
                }
            }
        }
        return triggered_this_step;
    }

    BossScriptHooksTelemetry telemetry() const noexcept {
        BossScriptHooksTelemetry t{};
        t.rules_loaded = static_cast<std::uint32_t>(rule_count_);
        t.triggers_fired = triggers_fired_;
        t.has_last_trigger = has_last_trigger_;
        t.last_triggered_archetype = last_archetype_;
        t.last_event_kind = last_event_kind_;
        return t;
    }

    std::size_t rule_count() const noexcept { return rule_count_; }
    std::uint64_t triggers_fired() const noexcept { return triggers_fired_; }

private:
    std::array<BossEventRule, kMaxBossEventRules> rules_{};
    std::array<std::uint64_t, kMaxBossEventRules> last_fired_frame_{};
    std::array<std::uint8_t, kMaxBossEventRules> fired_this_half_{};
    std::size_t rule_count_ = 0u;
    std::uint64_t frame_counter_ = 0u;
    std::uint64_t triggers_fired_ = 0u;
    std::uint8_t last_period_bucket_ = 0u;
    bool has_last_trigger_ = false;
    BossMomentArchetype last_archetype_ = BossMomentArchetype::overdrive_aura;
    SimPresentationEventKind last_event_kind_ = SimPresentationEventKind::ball_kick;
};

} // namespace captain::agy
