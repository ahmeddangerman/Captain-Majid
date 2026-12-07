#pragma once

#include "captain/classic_agy_logic_rules.hpp"
#include "captain/classic_agy_script_vm.hpp"
#include "captain/match_runtime.hpp"
#include "captain/presentation_ecs.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>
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

    const auto attached_id = [&]() noexcept -> std::uint8_t {
        if (target_entity == kBallEntityId) {
            return 0u;
        }
        if (target_entity >= kFieldPlayerEntityBase &&
            target_entity <= (kFieldPlayerEntityBase + 21u)) {
            return static_cast<std::uint8_t>(target_entity - kFieldPlayerEntityBase);
        }
        return kUnboundAttachedPlayerId;
    }();

    if (outputs.aura.active && target_entity != kInvalidEntityId) {
        BossMomentAura aura = outputs.aura;
        if (aura.attached_player_id == kUnboundAttachedPlayerId) {
            aura.attached_player_id = attached_id;
        }
        ecs.boss_auras().upsert(target_entity, aura);
    }

    if (outputs.has_point_light && target_entity != kInvalidEntityId) {
        PointLight2D light = outputs.point_light;
        if (light.attached_player_id == kUnboundAttachedPlayerId) {
            light.attached_player_id = attached_id;
        }
        ecs.point_lights().upsert(target_entity, light);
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
    if (archetype == BossMomentArchetype::floodlight_surge) {
        const auto tx = ecs.transforms().read(target_entity);
        const float ox = tx.has_value() ? tx->x : 128.0f;
        const SimTeamSide side =
            (target_entity >= kFieldPlayerEntityBase + 12u &&
             target_entity <= kFieldPlayerEntityBase + 21u)
                ? SimTeamSide::away
                : SimTeamSide::home;
        ecs.trigger_goalpost_celebration(ox, side, 1.0f, true);
    }
    if (out_banner != nullptr) {
        *out_banner = preset.banner;
    }
    return true;
}

inline bool parse_boss_rule_event_kind(
    std::string_view name,
    SimPresentationEventKind& out_kind) noexcept {
    if (parse_sim_presentation_event_kind(name, out_kind)) {
        return true;
    }
    if (name == "special_shot") {
        out_kind = SimPresentationEventKind::special_shot_launch;
        return true;
    }
    if (name == "halftime") {
        out_kind = SimPresentationEventKind::halftime_or_fulltime_whistle;
        return true;
    }
    if (name == "kickoff") {
        out_kind = SimPresentationEventKind::ball_kick;
        return true;
    }
    if (name == "pk") {
        out_kind = SimPresentationEventKind::pk_shot_launch;
        return true;
    }
    return false;
}

inline constexpr std::size_t kMaxBossEventRules = 16u;
inline constexpr std::size_t kMaxPitchTriggerZones = 8u;

struct BossEventRule {
    SimPresentationEventKind event_kind = SimPresentationEventKind::special_shot_launch;
    std::uint16_t min_intensity_x100 = 0u;
    std::uint32_t cooldown_frames = 0u;
    bool once_per_half = false;
    BossMomentArchetype archetype = BossMomentArchetype::overdrive_aura;
    StadiumWeatherKind weather_override = StadiumWeatherKind::clear;
    float camera_trauma_boost = 0.0f;
    bool enabled = true;
    std::array<char, 48> emitter_id{};
    std::array<char, 48> id{};
    std::int16_t min_clock = -128;
    std::int16_t max_clock = 255;
    std::int8_t min_score_diff = -99;
    std::int8_t max_score_diff = 99;
    std::array<char, 32> required_zone{};
    std::int16_t priority = 0;
    std::uint16_t morph_frames = 0u;
    std::uint16_t hd2d_morph_frames = 0u;
    bool has_ambient_rig = false;
    AmbientLightRigPresetId ambient_rig_override = AmbientLightRigPresetId::daylight;
    bool has_shader_uniforms = false;
    ShaderUniformTuning shader_uniforms{};
    bool has_hd2d_camera = false;
    RenderPerspectiveCameraSpec hd2d_camera{};
    bool has_hd2d_preset = false;
    Hd2dCameraPresetId hd2d_camera_preset = Hd2dCameraPresetId::classic_flat;
    bool has_sprite_rim = false;
    PackedSpriteRimSpec sprite_rim{};
    bool has_camera_track_beat = false;
    Hd2dCameraTrackBeatId camera_track_beat = Hd2dCameraTrackBeatId::none;
    bool camera_track_loop = false;
    bool has_camera_track_priority = false;
    std::uint16_t camera_track_blend_frames = 0u;
    std::int16_t camera_track_priority = 0;
};

using BossMomentRule = BossEventRule;

struct PitchTriggerZone {
    std::array<char, 48> id{};
    std::array<char, 48> emitter_id{};
    std::uint32_t cooldown_frames = 0u;
    ShaderUniformTuning shader_uniforms{};
    RenderPerspectiveCameraSpec hd2d_camera{};
    PackedSpriteRimSpec sprite_rim{};
    std::int16_t priority = 0;
    std::uint16_t morph_frames = 0u;
    std::uint16_t hd2d_morph_frames = 0u;
    std::uint8_t min_x = 0u;
    std::uint8_t max_x = 255u;
    std::uint8_t min_y = 0u;
    std::uint8_t max_y = 255u;
    bool require_possession = false;
    BossMomentArchetype archetype = BossMomentArchetype::overdrive_aura;
    bool enabled = true;
    bool has_ambient_rig = false;
    AmbientLightRigPresetId ambient_rig_override = AmbientLightRigPresetId::daylight;
    bool has_shader_uniforms = false;
    bool has_hd2d_camera = false;
    bool has_hd2d_preset = false;
    Hd2dCameraPresetId hd2d_camera_preset = Hd2dCameraPresetId::classic_flat;
    bool has_sprite_rim = false;
};

struct PitchTriggerZoneTable {
    std::array<PitchTriggerZone, kMaxPitchTriggerZones> zones{};
    std::size_t count = 0u;

    const PitchTriggerZone* find_by_id(std::string_view target_id) const noexcept {
        if (target_id.empty()) {
            return nullptr;
        }
        const std::size_t n = (std::min)(count, kMaxPitchTriggerZones);
        for (std::size_t i = 0u; i < n; ++i) {
            if (std::string_view(zones[i].id.data()) == target_id) {
                return &zones[i];
            }
        }
        return nullptr;
    }

    std::optional<std::size_t> find_index(std::string_view target_id) const noexcept {
        if (target_id.empty()) {
            return std::nullopt;
        }
        const std::size_t n = (std::min)(count, kMaxPitchTriggerZones);
        for (std::size_t i = 0u; i < n; ++i) {
            if (std::string_view(zones[i].id.data()) == target_id) {
                return i;
            }
        }
        return std::nullopt;
    }
};

struct BossScriptHooksTelemetry {
    std::uint32_t rules_loaded = 0u;
    std::uint64_t triggers_fired = 0u;
    bool has_last_trigger = false;
    BossMomentArchetype last_triggered_archetype = BossMomentArchetype::overdrive_aura;
    SimPresentationEventKind last_event_kind = SimPresentationEventKind::ball_kick;
    std::array<char, 48> last_triggered_pitch_zone{};
    std::uint64_t total_rule_fires = 0u;
    std::uint64_t zone_filtered_skips = 0u;
    std::array<char, 48> last_fired_rule_id{};
    std::array<std::uint64_t, kMaxBossEventRules> per_rule_fires{};
    std::uint64_t suppressed_cooldown_count = 0u;
    std::uint64_t priority_preempt_count = 0u;
    std::int16_t last_fired_rule_priority = 0;
    std::int16_t last_triggered_zone_priority = 0;
    std::uint64_t ambient_rig_transitions = 0u;
    std::uint64_t shader_morph_triggers = 0u;
    std::uint64_t hd2d_camera_triggers = 0u;
    std::uint64_t camera_track_triggers = 0u;
    std::uint64_t camera_track_priority_skips = 0u;
    Hd2dCameraTrackBeatId last_camera_track_beat = Hd2dCameraTrackBeatId::none;
    bool has_camera_track_trigger = false;
    std::int16_t last_camera_track_priority = 0;
    std::uint16_t last_camera_track_blend_frames = 0u;
    std::array<char, 48> last_camera_track_rule_id{};
};

// Fixed-size POD dispatcher binding SimPresentationEvent transitions onto
// BossMomentArchetype presentations with strictly 0 heap allocations per frame.
class BossEventRuleDispatcher {
public:
    BossEventRuleDispatcher() noexcept = default;

    void reset() noexcept {
        last_fired_frame_.fill(0u);
        fired_this_half_.fill(0u);
        per_rule_fires_.fill(0u);
        zone_last_fired_frame_.fill(0u);
        zone_inside_.fill(0u);
        frame_counter_ = 0u;
        zone_frame_counter_ = 0u;
        triggers_fired_ = 0u;
        total_rule_fires_ = 0u;
        zone_filtered_skips_ = 0u;
        suppressed_cooldown_count_ = 0u;
        priority_preempt_count_ = 0u;
        last_period_bucket_ = 0u;
        has_last_trigger_ = false;
        last_archetype_ = BossMomentArchetype::overdrive_aura;
        last_event_kind_ = SimPresentationEventKind::ball_kick;
        last_fired_rule_priority_ = 0;
        last_triggered_zone_priority_ = 0;
        ambient_rig_transitions_ = 0u;
        shader_morph_triggers_ = 0u;
        hd2d_camera_triggers_ = 0u;
        camera_track_triggers_ = 0u;
        camera_track_priority_skips_ = 0u;
        last_camera_track_beat_ = Hd2dCameraTrackBeatId::none;
        has_camera_track_trigger_ = false;
        last_camera_track_priority_ = 0;
        last_camera_track_blend_frames_ = 0u;
        last_camera_track_rule_id_.fill('\0');
        last_triggered_pitch_zone_.fill('\0');
        last_fired_rule_id_.fill('\0');
    }

    void clear_rules() noexcept {
        rules_.fill(BossEventRule{});
        rule_count_ = 0u;
        emitter_profiles_ = ParticleEmitterProfileTable{};
        reset();
    }

    void clear_pitch_zones() noexcept {
        pitch_zones_ = PitchTriggerZoneTable{};
        zone_last_fired_frame_.fill(0u);
        zone_inside_.fill(0u);
        zone_frame_counter_ = 0u;
        last_triggered_zone_priority_ = 0;
        last_triggered_pitch_zone_.fill('\0');
    }

    void set_pitch_zones(const PitchTriggerZoneTable& table) noexcept {
        clear_pitch_zones();
        const std::size_t n = (std::min)(table.count, kMaxPitchTriggerZones);
        for (std::size_t i = 0u; i < n; ++i) {
            (void)upsert_pitch_zone(table.zones[i]);
        }
    }

    bool upsert_pitch_zone(const PitchTriggerZone& zone) noexcept {
        const std::string_view zid(zone.id.data());
        if (zid.empty() || zone.min_x > zone.max_x || zone.min_y > zone.max_y) {
            return false;
        }
        if (const auto existing = pitch_zones_.find_index(zid)) {
            pitch_zones_.zones[*existing] = zone;
            zone_last_fired_frame_[*existing] = 0u;
            zone_inside_[*existing] = 0u;
            return true;
        }
        if (pitch_zones_.count >= kMaxPitchTriggerZones) {
            return false;
        }
        const std::size_t idx = pitch_zones_.count;
        pitch_zones_.zones[idx] = zone;
        zone_last_fired_frame_[idx] = 0u;
        zone_inside_[idx] = 0u;
        ++pitch_zones_.count;
        return true;
    }

    const PitchTriggerZoneTable& pitch_zones() const noexcept { return pitch_zones_; }

    void set_emitter_profiles(const ParticleEmitterProfileTable& profiles) noexcept {
        emitter_profiles_ = profiles;
        if (emitter_profiles_.count > kMaxParticleEmitterProfiles) {
            emitter_profiles_.count = kMaxParticleEmitterProfiles;
        }
    }
    const ParticleEmitterProfileTable& emitter_profiles() const noexcept { return emitter_profiles_; }

    void reset_half_latches() noexcept {
        fired_this_half_.fill(0u);
        last_fired_frame_.fill(0u);
        zone_inside_.fill(0u);
        zone_last_fired_frame_.fill(0u);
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

    bool is_pitch_zone_active(
        std::string_view zone_id,
        std::uint8_t ball_x,
        std::uint8_t ball_y,
        std::uint8_t ball_owner) const noexcept {
        if (zone_id.empty()) {
            return false;
        }
        const bool has_possession = (ball_owner >= 1u && ball_owner <= 21u);
        const std::size_t zcount = (std::min)(pitch_zones_.count, kMaxPitchTriggerZones);
        for (std::size_t z = 0u; z < zcount; ++z) {
            const PitchTriggerZone& zone = pitch_zones_.zones[z];
            if (!zone.enabled || std::string_view(zone.id.data()) != zone_id) {
                continue;
            }
            if (ball_x >= zone.min_x && ball_x <= zone.max_x &&
                ball_y >= zone.min_y && ball_y <= zone.max_y &&
                (!zone.require_possession || has_possession)) {
                return true;
            }
        }
        return false;
    }

    std::size_t evaluate_events(
        const SimPresentationEvent* events,
        std::size_t event_count,
        std::uint8_t period_bucket,
        PresentationEcsWorld& ecs,
        EntityId default_target_entity,
        bool allow_rebirth_fx,
        BossMomentBannerText* out_banner = nullptr,
        std::int32_t match_clock_remaining = 0,
        std::int32_t score_diff = 0,
        std::string_view active_zone_id = {},
        bool has_pitch_pos = false,
        std::uint8_t ball_x = 0u,
        std::uint8_t ball_y = 0u,
        std::uint8_t ball_owner = 0u) noexcept {
        ++frame_counter_;
        if (period_bucket != last_period_bucket_) {
            reset_half_latches();
            last_period_bucket_ = period_bucket;
        }
        // Strictly bypassed in Classic Original mode: 0 triggers fired, 0 mutations.
        if (!allow_rebirth_fx || !events || event_count == 0u || rule_count_ == 0u) {
            return 0u;
        }

        std::array<std::size_t, kMaxBossEventRules> eval_order{};
        const std::size_t rcount = (std::min)(rule_count_, kMaxBossEventRules);
        sort_priority_indices(rules_, rcount, eval_order);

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

            std::size_t event_fires = 0u;
            for (std::size_t oi = 0u; oi < rcount; ++oi) {
                const std::size_t r = eval_order[oi];
                if (r >= kMaxBossEventRules) {
                    continue;
                }
                const BossEventRule& rule = rules_[r];
                if (!rule.enabled || rule.event_kind != ev.kind) {
                    continue;
                }
                if (intensity_x100 < rule.min_intensity_x100) {
                    continue;
                }
                if (match_clock_remaining < static_cast<std::int32_t>(rule.min_clock) ||
                    match_clock_remaining > static_cast<std::int32_t>(rule.max_clock)) {
                    continue;
                }
                if (score_diff < static_cast<std::int32_t>(rule.min_score_diff) ||
                    score_diff > static_cast<std::int32_t>(rule.max_score_diff)) {
                    continue;
                }
                if (rule.required_zone[0] != '\0') {
                    const std::string_view req_zone(rule.required_zone.data());
                    const bool zone_ok =
                        (!active_zone_id.empty() && active_zone_id == req_zone) ||
                        (has_pitch_pos && is_pitch_zone_active(req_zone, ball_x, ball_y, ball_owner));
                    if (!zone_ok) {
                        ++zone_filtered_skips_;
                        continue;
                    }
                }
                if (rule.once_per_half && fired_this_half_[r] != 0u) {
                    ++suppressed_cooldown_count_;
                    continue;
                }
                if (last_fired_frame_[r] == frame_counter_) {
                    ++suppressed_cooldown_count_;
                    continue;
                }
                if (rule.cooldown_frames > 0u &&
                    last_fired_frame_[r] != 0u &&
                    (frame_counter_ - last_fired_frame_[r]) < static_cast<std::uint64_t>(rule.cooldown_frames)) {
                    ++suppressed_cooldown_count_;
                    continue;
                }

                std::array<char, 48> rule_label_buf{};
                if (rule.id[0] != '\0') {
                    rule_label_buf = rule.id;
                } else {
                    std::snprintf(rule_label_buf.data(), rule_label_buf.size(), "rule_%zu", r);
                    rule_label_buf.back() = '\0';
                }
                const std::int16_t eff_track_prio =
                    rule.has_camera_track_priority ? rule.camera_track_priority : rule.priority;
                if (apply_triggered_boss_presentation(
                        rule.archetype,
                        rule.weather_override,
                        rule.camera_trauma_boost,
                        rule.emitter_id.data(),
                        kBossEventEmitterEntityBase + static_cast<EntityId>(r),
                        ev.canvas_x,
                        ev.canvas_y,
                        rule.has_ambient_rig,
                        rule.ambient_rig_override,
                        rule.morph_frames,
                        rule.has_shader_uniforms,
                        rule.shader_uniforms,
                        rule.has_hd2d_camera,
                        rule.hd2d_camera,
                        rule.has_hd2d_preset,
                        rule.hd2d_camera_preset,
                        rule.hd2d_morph_frames,
                        rule.has_sprite_rim,
                        rule.sprite_rim,
                        ecs,
                        target_entity,
                        out_banner,
                        rule.has_camera_track_beat,
                        rule.camera_track_beat,
                        rule.camera_track_loop,
                        rule.camera_track_blend_frames,
                        eff_track_prio,
                        std::string_view(rule_label_buf.data()))) {
                    last_fired_frame_[r] = frame_counter_;
                    if (rule.once_per_half) {
                        fired_this_half_[r] = 1u;
                    }
                    if (event_fires > 0u) {
                        ++priority_preempt_count_;
                    }
                    ++event_fires;
                    ++triggers_fired_;
                    ++total_rule_fires_;
                    ++per_rule_fires_[r];
                    ++triggered_this_step;
                    has_last_trigger_ = true;
                    last_archetype_ = rule.archetype;
                    last_event_kind_ = ev.kind;
                    last_fired_rule_priority_ = rule.priority;
                    last_fired_rule_id_ = rule_label_buf;
                }
            }
        }
        return triggered_this_step;
    }

    // Evaluates spatial NES 0..255 pitch trigger zones on ball/carrier entry.
    // Strictly bypassed with 0 triggers and 0 ECS mutations when allow_rebirth_fx == false.
    std::size_t evaluate_pitch_zones(
        std::uint8_t ball_x,
        std::uint8_t ball_y,
        std::uint8_t ball_owner,
        PresentationEcsWorld& ecs,
        EntityId default_target_entity,
        bool allow_rebirth_fx,
        BossMomentBannerText* out_banner = nullptr) noexcept {
        ++zone_frame_counter_;
        if (!allow_rebirth_fx || pitch_zones_.count == 0u) {
            return 0u;
        }
        const bool has_possession = (ball_owner >= 1u && ball_owner <= 21u);
        const EntityId target_entity = has_possession
            ? (kFieldPlayerEntityBase + static_cast<EntityId>(ball_owner))
            : (default_target_entity != kInvalidEntityId ? default_target_entity : kBallEntityId);
        const float fx_x = static_cast<float>(ball_x);
        const float fx_y = static_cast<float>(ball_y);

        std::size_t triggered_this_step = 0u;
        const std::size_t zcount = (std::min)(pitch_zones_.count, kMaxPitchTriggerZones);
        std::array<std::size_t, kMaxPitchTriggerZones> z_order{};
        sort_priority_indices(pitch_zones_.zones, zcount, z_order);

        for (std::size_t zi = 0u; zi < zcount; ++zi) {
            const std::size_t z = z_order[zi];
            if (z >= kMaxPitchTriggerZones) {
                continue;
            }
            const PitchTriggerZone& zone = pitch_zones_.zones[z];
            const bool inside_box =
                (ball_x >= zone.min_x && ball_x <= zone.max_x &&
                 ball_y >= zone.min_y && ball_y <= zone.max_y);
            const bool qualifies =
                zone.enabled && inside_box && (!zone.require_possession || has_possession);
            const bool was_inside = (zone_inside_[z] != 0u);
            zone_inside_[z] = qualifies ? 1u : 0u;
            if (!qualifies || was_inside) {
                continue;
            }
            if (zone.cooldown_frames > 0u &&
                zone_last_fired_frame_[z] != 0u &&
                (zone_frame_counter_ - zone_last_fired_frame_[z]) <
                    static_cast<std::uint64_t>(zone.cooldown_frames)) {
                ++suppressed_cooldown_count_;
                continue;
            }
            if (apply_triggered_boss_presentation(
                    zone.archetype,
                    StadiumWeatherKind::clear,
                    0.0f,
                    zone.emitter_id.data(),
                    kBossEventEmitterEntityBase + static_cast<EntityId>(kMaxBossEventRules + z),
                    fx_x,
                    fx_y,
                    zone.has_ambient_rig,
                    zone.ambient_rig_override,
                    zone.morph_frames,
                    zone.has_shader_uniforms,
                    zone.shader_uniforms,
                    zone.has_hd2d_camera,
                    zone.hd2d_camera,
                    zone.has_hd2d_preset,
                    zone.hd2d_camera_preset,
                    zone.hd2d_morph_frames,
                    zone.has_sprite_rim,
                    zone.sprite_rim,
                    ecs,
                    target_entity,
                    out_banner)) {
                zone_last_fired_frame_[z] = zone_frame_counter_;
                if (triggered_this_step > 0u) {
                    ++priority_preempt_count_;
                }
                ++triggers_fired_;
                ++triggered_this_step;
                has_last_trigger_ = true;
                last_archetype_ = zone.archetype;
                last_triggered_zone_priority_ = zone.priority;
                last_triggered_pitch_zone_ = zone.id;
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
        t.last_triggered_pitch_zone = last_triggered_pitch_zone_;
        t.total_rule_fires = total_rule_fires_;
        t.zone_filtered_skips = zone_filtered_skips_;
        t.last_fired_rule_id = last_fired_rule_id_;
        t.per_rule_fires = per_rule_fires_;
        t.suppressed_cooldown_count = suppressed_cooldown_count_;
        t.priority_preempt_count = priority_preempt_count_;
        t.last_fired_rule_priority = last_fired_rule_priority_;
        t.last_triggered_zone_priority = last_triggered_zone_priority_;
        t.ambient_rig_transitions = ambient_rig_transitions_;
        t.shader_morph_triggers = shader_morph_triggers_;
        t.hd2d_camera_triggers = hd2d_camera_triggers_;
        t.camera_track_triggers = camera_track_triggers_;
        t.camera_track_priority_skips = camera_track_priority_skips_;
        t.last_camera_track_beat = last_camera_track_beat_;
        t.has_camera_track_trigger = has_camera_track_trigger_;
        t.last_camera_track_priority = last_camera_track_priority_;
        t.last_camera_track_blend_frames = last_camera_track_blend_frames_;
        t.last_camera_track_rule_id = last_camera_track_rule_id_;
        return t;
    }

    std::size_t rule_count() const noexcept { return rule_count_; }
    std::uint64_t triggers_fired() const noexcept { return triggers_fired_; }
    const std::array<BossEventRule, kMaxBossEventRules>& rules() const noexcept { return rules_; }

private:
    template <typename Item, std::size_t Cap>
    static void sort_priority_indices(
        const std::array<Item, Cap>& items,
        std::size_t count,
        std::array<std::size_t, Cap>& out_order) noexcept {
        const std::size_t n = (std::min)(count, Cap);
        for (std::size_t i = 0u; i < n; ++i) {
            out_order[i] = i;
        }
        // Ascending (priority, index) insertion sort so equal priorities preserve insertion order
        // and higher-priority entries run last to win banner/telemetry/weather outputs.
        for (std::size_t i = 1u; i < n; ++i) {
            const std::size_t idx = out_order[i];
            if (idx >= Cap) {
                continue;
            }
            const std::int16_t prio = items[idx].priority;
            std::size_t j = i;
            while (j > 0u && j < Cap) {
                const std::size_t prev_idx = out_order[j - 1u];
                if (prev_idx >= Cap || items[prev_idx].priority <= prio) {
                    break;
                }
                out_order[j] = prev_idx;
                --j;
            }
            if (j < Cap) {
                out_order[j] = idx;
            }
        }
    }

    bool apply_triggered_boss_presentation(
        BossMomentArchetype archetype,
        StadiumWeatherKind weather_override,
        float camera_trauma_boost,
        const char* emitter_id_cstr,
        EntityId emitter_slot_entity,
        float fallback_x,
        float fallback_y,
        bool has_ambient_rig,
        AmbientLightRigPresetId ambient_rig_override,
        std::uint16_t morph_frames,
        bool has_shader_uniforms,
        const ShaderUniformTuning& shader_uniforms,
        bool has_hd2d_camera,
        const RenderPerspectiveCameraSpec& hd2d_camera,
        bool has_hd2d_preset,
        Hd2dCameraPresetId hd2d_camera_preset,
        std::uint16_t hd2d_morph_frames,
        bool has_sprite_rim,
        const PackedSpriteRimSpec& packed_sprite_rim,
        PresentationEcsWorld& ecs,
        EntityId target_entity,
        BossMomentBannerText* out_banner,
        bool has_camera_track_beat = false,
        Hd2dCameraTrackBeatId camera_track_beat = Hd2dCameraTrackBeatId::none,
        bool camera_track_loop = false,
        std::uint16_t camera_track_blend_frames = 0u,
        std::int16_t camera_track_priority = 0,
        std::string_view camera_track_rule_id = {}) noexcept {
        const BossMomentArchetypePreset preset = builtin_boss_moment_archetype(archetype);
        const StadiumWeatherKind effective_weather =
            (weather_override != StadiumWeatherKind::clear)
                ? weather_override
                : preset.weather;
        const float effective_weather_intensity =
            (weather_override != StadiumWeatherKind::clear)
                ? 1.0f
                : preset.weather_intensity;
        if (effective_weather != StadiumWeatherKind::clear) {
            (void)ecs.apply_weather_effect(effective_weather, effective_weather_intensity, true);
        }
        if (!apply_boss_moment_outputs(preset.presentation, ecs, target_entity, true)) {
            return false;
        }
        if (has_ambient_rig) {
            const AmbientLightRigPreset rp = make_ambient_light_rig_preset(ambient_rig_override);
            EnvironmentLightingState rig_env = ecs.active_environment_lighting();
            rig_env.ambient_r = rp.ambient_r;
            rig_env.ambient_g = rp.ambient_g;
            rig_env.ambient_b = rp.ambient_b;
            rig_env.ambient_intensity = rp.ambient_intensity;
            rig_env.desaturate = rp.desaturate;
            rig_env.vignette_boost = rp.vignette_boost;
            ecs.apply_environment_lighting(
                rig_env,
                true,
                ambient_rig_override,
                static_cast<std::uint32_t>(morph_frames),
                true);
            ++ambient_rig_transitions_;
        }
        if (has_shader_uniforms) {
            ecs.set_shader_tuning(
                shader_uniforms,
                true,
                static_cast<std::uint32_t>(morph_frames));
            ++shader_morph_triggers_;
        }
        if (has_hd2d_camera || has_hd2d_preset || has_sprite_rim) {
            const RenderPerspectiveCameraSpec cam_target = has_hd2d_camera
                ? hd2d_camera
                : make_hd2d_camera_preset(hd2d_camera_preset);
            const bool has_cam = has_hd2d_camera || has_hd2d_preset;
            const RenderSpriteRimSpec rim_target = unpack_sprite_rim(packed_sprite_rim);
            ecs.set_hd2d_camera_and_sprite_rim(
                has_cam ? &cam_target : nullptr,
                has_sprite_rim ? &rim_target : nullptr,
                true,
                static_cast<std::uint32_t>(hd2d_morph_frames));
            ++hd2d_camera_triggers_;
        }
        if (has_camera_track_beat && camera_track_beat != Hd2dCameraTrackBeatId::none) {
            if (ecs.trigger_boss_camera_track_beat(
                    camera_track_beat,
                    true,
                    camera_track_priority,
                    camera_track_blend_frames,
                    camera_track_loop,
                    camera_track_rule_id)) {
                ++camera_track_triggers_;
                has_camera_track_trigger_ = true;
                last_camera_track_beat_ = camera_track_beat;
                last_camera_track_priority_ = camera_track_priority;
                last_camera_track_blend_frames_ = camera_track_blend_frames;
                last_camera_track_rule_id_.fill('\0');
                const std::size_t rn = (std::min)(
                    camera_track_rule_id.size(), last_camera_track_rule_id_.size() - 1u);
                for (std::size_t ri = 0u; ri < rn; ++ri) {
                    last_camera_track_rule_id_[ri] = camera_track_rule_id[ri];
                }
            } else {
                ++camera_track_priority_skips_;
            }
        }
        if (out_banner != nullptr) {
            *out_banner = preset.banner;
        }
        if (std::isfinite(camera_trauma_boost) && camera_trauma_boost > 0.0f) {
            CameraImpulse cam = ecs.active_camera_impulse();
            cam.trauma = (std::min)(1.0f, cam.trauma + camera_trauma_boost);
            ecs.camera_impulses().upsert(kCameraEntityId, cam);
        }
        if (emitter_id_cstr != nullptr && emitter_id_cstr[0] != '\0') {
            if (const ParticleEmitterProfile* prof =
                    emitter_profiles_.find_by_id(std::string_view(emitter_id_cstr))) {
                const auto tx = ecs.transforms().read(target_entity);
                const float ox = tx.has_value() ? tx->x : fallback_x;
                const float oy = tx.has_value() ? tx->y : fallback_y;
                ecs.spawn_particle_profile_burst(ox, oy, *prof, true);
                if (prof->emit_rate > 0.0f) {
                    if (emitter_slot_entity != target_entity) {
                        ecs.transforms().upsert(
                            emitter_slot_entity, Transform2D{ox, oy, 1.0f, 1.0f, 0.0f, 15u});
                    }
                    const ParticleEmitter2D em = make_particle_emitter_from_profile(*prof);
                    ecs.emitters().upsert(emitter_slot_entity, em);
                }
            }
        }
        return true;
    }

    std::array<BossEventRule, kMaxBossEventRules> rules_{};
    std::array<std::uint64_t, kMaxBossEventRules> last_fired_frame_{};
    std::array<std::uint8_t, kMaxBossEventRules> fired_this_half_{};
    std::array<std::uint64_t, kMaxBossEventRules> per_rule_fires_{};
    std::size_t rule_count_ = 0u;
    std::uint64_t frame_counter_ = 0u;
    std::uint64_t triggers_fired_ = 0u;
    std::uint64_t total_rule_fires_ = 0u;
    std::uint64_t zone_filtered_skips_ = 0u;
    std::uint64_t suppressed_cooldown_count_ = 0u;
    std::uint64_t priority_preempt_count_ = 0u;
    std::uint8_t last_period_bucket_ = 0u;
    bool has_last_trigger_ = false;
    BossMomentArchetype last_archetype_ = BossMomentArchetype::overdrive_aura;
    SimPresentationEventKind last_event_kind_ = SimPresentationEventKind::ball_kick;
    std::int16_t last_fired_rule_priority_ = 0;
    std::int16_t last_triggered_zone_priority_ = 0;
    std::uint64_t ambient_rig_transitions_ = 0u;
    std::uint64_t shader_morph_triggers_ = 0u;
    std::uint64_t hd2d_camera_triggers_ = 0u;
    std::uint64_t camera_track_triggers_ = 0u;
    std::uint64_t camera_track_priority_skips_ = 0u;
    Hd2dCameraTrackBeatId last_camera_track_beat_ = Hd2dCameraTrackBeatId::none;
    bool has_camera_track_trigger_ = false;
    std::int16_t last_camera_track_priority_ = 0;
    std::uint16_t last_camera_track_blend_frames_ = 0u;
    std::array<char, 48> last_camera_track_rule_id_{};
    ParticleEmitterProfileTable emitter_profiles_{};
    PitchTriggerZoneTable pitch_zones_{};
    std::array<std::uint64_t, kMaxPitchTriggerZones> zone_last_fired_frame_{};
    std::array<std::uint8_t, kMaxPitchTriggerZones> zone_inside_{};
    std::uint64_t zone_frame_counter_ = 0u;
    std::array<char, 48> last_triggered_pitch_zone_{};
    std::array<char, 48> last_fired_rule_id_{};
};

static_assert(std::is_trivially_copyable<BossEventRule>::value && sizeof(BossEventRule) <= 320u,
    "BossEventRule must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<PitchTriggerZone>::value && sizeof(PitchTriggerZone) <= 192u,
    "PitchTriggerZone must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<PitchTriggerZoneTable>::value && sizeof(PitchTriggerZoneTable) <= 1536u,
    "PitchTriggerZoneTable must remain compact and trivially copyable");
static_assert(std::is_trivially_copyable<BossScriptHooksTelemetry>::value && sizeof(BossScriptHooksTelemetry) <= 512u,
    "BossScriptHooksTelemetry must remain compact and trivially copyable");
static_assert(sizeof(BossEventRuleDispatcher) <= 8192u,
    "BossEventRuleDispatcher stack footprint must remain well under Win32 stack analyzer bound");

inline bool parse_emitter_rgba_value(const ClassicJsonValue* val, std::uint32_t& out_rgba) noexcept {
    if (val == nullptr) {
        return true;
    }
    if (val->type == ClassicJsonType::number && val->is_unsigned_integer &&
        val->uint_value <= 0xFFFFFFFFull) {
        out_rgba = static_cast<std::uint32_t>(val->uint_value);
        return true;
    }
    if (val->type == ClassicJsonType::string) {
        std::string_view s = val->string_value;
        if (!s.empty() && s[0] == '#') {
            s.remove_prefix(1u);
        } else if (s.size() >= 2u && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
            s.remove_prefix(2u);
        }
        if (s.size() != 8u) {
            return false;
        }
        std::uint32_t acc = 0u;
        for (const char ch : s) {
            const unsigned char uch = static_cast<unsigned char>(ch);
            std::uint32_t nib = 0u;
            if (uch >= '0' && uch <= '9') {
                nib = static_cast<std::uint32_t>(uch - '0');
            } else if (uch >= 'a' && uch <= 'f') {
                nib = static_cast<std::uint32_t>(10u + (uch - 'a'));
            } else if (uch >= 'A' && uch <= 'F') {
                nib = static_cast<std::uint32_t>(10u + (uch - 'A'));
            } else {
                return false;
            }
            acc = (acc << 4u) | nib;
        }
        out_rgba = acc;
        return true;
    }
    return false;
}

inline constexpr std::size_t kMaxSceneImportLights = 24u;

struct BossEventPackSceneLight {
    EntityId entity_id = 0u;
    bool is_spot = false;
    float x = 0.0f;
    float y = 0.0f;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float direction_rad = 1.5707963f;
    float cone_half_angle_rad = 0.5235988f;
    float softness = 0.35f;
    float range_or_radius = 48.0f;
    float intensity = 1.0f;
    float r = 1.0f;
    float g = 0.96f;
    float b = 0.90f;
    bool active = true;
    std::uint8_t attached_player_id = kUnboundAttachedPlayerId;
};

struct BossEventPackSceneSummary {
    bool has_weather = false;
    StadiumWeatherKind weather_kind = StadiumWeatherKind::clear;
    float weather_intensity = 0.0f;
    bool has_environment = false;
    EnvironmentLightingState environment{};
    bool has_render_layers = false;
    RenderLayerMask render_layers{};
    bool has_camera_director = false;
    bool camera_director_active = false;
    float camera_zoom = 1.0f;
    float camera_pan_x = 0.0f;
    float camera_pan_y = 0.0f;
    bool has_lights = false;
    std::vector<BossEventPackSceneLight> lights{};
    bool has_custom_shader = false;
    bool custom_shader_active = false;
    std::string custom_shader_path{};
    std::string custom_shader_name{};
    std::string custom_shader_source{};
    std::uint64_t custom_shader_source_hash = 0u;
    bool has_shader_uniforms = false;
    ShaderUniformTuning shader_uniforms{};
    std::uint32_t shader_morph_frames = 0u;
    bool has_ambient_rig = false;
    AmbientLightRigPresetId ambient_rig_id = AmbientLightRigPresetId::daylight;
    bool has_shader_morph = false;
    ShaderUniformMorphSummary shader_morph{};
    bool has_hd2d_camera = false;
    RenderPerspectiveCameraSpec hd2d_camera{};
    std::uint32_t hd2d_camera_morph_frames = 0u;
    bool has_hd2d_camera_morph = false;
    Hd2dCameraMorphSummary hd2d_camera_morph{};
    bool has_hd2d_camera_preset = false;
    bool hd2d_camera_preset_custom = false;
    Hd2dCameraPresetId hd2d_camera_preset = Hd2dCameraPresetId::classic_flat;
    bool has_sprite_rim = false;
    RenderSpriteRimSpec sprite_rim{};
    bool has_dof_bloom = false;
    RenderDofBloomSpec dof_bloom{};
    bool has_color_grade = false;
    RenderColorGradeSpec color_grade{};
    bool has_atmosphere = false;
    RenderAtmosphereSpec atmosphere{};
    bool has_look_bundle = false;
    std::string look_bundle_name{};
    bool has_camera_track = false;
    RenderCameraTrackSpec camera_track{};
    bool has_camera_track_seek = false;
    std::uint32_t camera_track_seek_frame = 0u;
    bool camera_track_triggered_by_boss = false;
    std::int16_t camera_track_priority = 0;
    std::uint16_t camera_track_blend_frames = 0u;
    std::string camera_track_triggered_rule_id{};
};

namespace scene_detail {

inline bool contains_scene_control_chars(std::string_view s) noexcept {
    for (const unsigned char ch : s) {
        if (ch < 0x20u) {
            return true;
        }
    }
    return false;
}

inline bool has_scene_parent_traversal(std::string_view p) noexcept {
    std::size_t i = 0u;
    while (i < p.size()) {
        while (i < p.size() && (p[i] == '/' || p[i] == '\\')) {
            ++i;
        }
        const std::size_t start = i;
        while (i < p.size() && p[i] != '/' && p[i] != '\\') {
            ++i;
        }
        if (p.substr(start, i - start) == "..") {
            return true;
        }
    }
    return false;
}

inline bool read_scene_float_opt(
    const ClassicJsonValue& obj,
    const char* key,
    float min_v,
    float max_v,
    float& dst,
    std::string& out_error,
    const char* context) {
    const ClassicJsonValue* v = obj.find(key);
    if (v == nullptr) {
        return true;
    }
    if (v->type != ClassicJsonType::number ||
        !std::isfinite(v->number_value) ||
        v->number_value < static_cast<double>(min_v) ||
        v->number_value > static_cast<double>(max_v)) {
        out_error = std::string(context) + " invalid number for '" + key + "'";
        return false;
    }
    dst = static_cast<float>(v->number_value);
    return true;
}

inline bool parse_scene_render_layers(
    const ClassicJsonValue& val,
    BossEventPackSceneSummary& out_summary,
    std::string& out_error) {
    RenderLayerMask mask{};
    if (val.type == ClassicJsonType::string) {
        if (!parse_render_layer_preset(val.string_value, mask)) {
            out_error = "boss_events.json unknown render_layers preset: " + val.string_value;
            return false;
        }
        out_summary.has_render_layers = true;
        out_summary.render_layers = mask;
        return true;
    }
    if (val.type != ClassicJsonType::object) {
        out_error = "boss_events.json render_layers must be a preset string or object";
        return false;
    }
    for (const auto& kv : val.object_value) {
        if (kv.first != "preset" &&
            kv.first != "lights" &&
            kv.first != "particles" &&
            kv.first != "shockwaves" &&
            kv.first != "weather" &&
            kv.first != "custom_shader") {
            out_error = "Unknown field in boss_events.json render_layers: " + kv.first;
            return false;
        }
    }
    if (const ClassicJsonValue* preset_val = val.find("preset")) {
        if (preset_val->type != ClassicJsonType::string ||
            !parse_render_layer_preset(preset_val->string_value, mask)) {
            out_error = "boss_events.json render_layers invalid 'preset'";
            return false;
        }
    }
    auto read_layer_bool = [&](const char* key, bool& dst) -> bool {
        const ClassicJsonValue* bv = val.find(key);
        if (bv == nullptr) {
            return true;
        }
        if (bv->type != ClassicJsonType::boolean) {
            out_error = std::string("boss_events.json render_layers '") + key + "' must be boolean";
            return false;
        }
        dst = bv->bool_value;
        return true;
    };
    if (!read_layer_bool("lights", mask.lights) ||
        !read_layer_bool("particles", mask.particles) ||
        !read_layer_bool("shockwaves", mask.shockwaves) ||
        !read_layer_bool("weather", mask.weather) ||
        !read_layer_bool("custom_shader", mask.custom_shader)) {
        return false;
    }
    out_summary.has_render_layers = true;
    out_summary.render_layers = mask;
    return true;
}

inline bool parse_scene_camera_director(
    const ClassicJsonValue& val,
    BossEventPackSceneSummary& out_summary,
    std::string& out_error) {
    if (val.type != ClassicJsonType::object) {
        out_error = "boss_events.json camera_director must be an object";
        return false;
    }
    for (const auto& kv : val.object_value) {
        if (kv.first != "active" &&
            kv.first != "zoom" &&
            kv.first != "pan_x" &&
            kv.first != "pan_y") {
            out_error = "Unknown field in boss_events.json camera_director: " + kv.first;
            return false;
        }
    }
    bool active = true;
    if (const ClassicJsonValue* act_val = val.find("active")) {
        if (act_val->type != ClassicJsonType::boolean) {
            out_error = "boss_events.json camera_director active must be a boolean";
            return false;
        }
        active = act_val->bool_value;
    }
    float zoom = 1.0f;
    float pan_x = 0.0f;
    float pan_y = 0.0f;
    if (!read_scene_float_opt(val, "zoom", 0.85f, 1.50f, zoom, out_error, "boss_events.json camera_director") ||
        !read_scene_float_opt(val, "pan_x", -64.0f, 64.0f, pan_x, out_error, "boss_events.json camera_director") ||
        !read_scene_float_opt(val, "pan_y", -64.0f, 64.0f, pan_y, out_error, "boss_events.json camera_director")) {
        return false;
    }
    out_summary.has_camera_director = true;
    out_summary.camera_director_active = active;
    out_summary.camera_zoom = zoom;
    out_summary.camera_pan_x = pan_x;
    out_summary.camera_pan_y = pan_y;
    return true;
}

inline bool parse_morph_frames_u16(
    const ClassicJsonValue& fv,
    std::uint16_t& dst,
    std::string& out_error,
    const char* context,
    const char* field_name) {
    std::uint64_t u = 0u;
    if (fv.type != ClassicJsonType::number) {
        out_error = std::string(context) + " " + field_name + " must be integer in 0..300";
        return false;
    }
    if (fv.is_unsigned_integer) {
        u = fv.uint_value;
    } else if (fv.is_integer && fv.int_value >= 0) {
        u = static_cast<std::uint64_t>(fv.int_value);
    } else {
        out_error = std::string(context) + " " + field_name + " must be integer in 0..300";
        return false;
    }
    if (u > static_cast<std::uint64_t>(kMaxShaderUniformMorphFrames)) {
        out_error = std::string(context) + " " + field_name + " out of range (0..300)";
        return false;
    }
    dst = static_cast<std::uint16_t>(u);
    return true;
}

inline bool parse_morph_summary_fields(
    const ClassicJsonValue& val,
    bool& out_active,
    std::uint16_t& out_remaining_frames,
    std::uint16_t& out_total_frames,
    float& out_progress_pct,
    std::string& out_error,
    const char* label) {
    if (val.type != ClassicJsonType::object) {
        out_error = std::string("boss_events.json ") + label + " must be an object";
        return false;
    }
    for (const auto& kv : val.object_value) {
        if (kv.first != "active" &&
            kv.first != "remaining_frames" &&
            kv.first != "total_frames" &&
            kv.first != "progress_pct") {
            out_error = std::string("Unknown field in boss_events.json ") + label + ": " + kv.first;
            return false;
        }
    }
    if (const ClassicJsonValue* av = val.find("active")) {
        if (av->type != ClassicJsonType::boolean) {
            out_error = std::string("boss_events.json ") + label + " active must be a boolean";
            return false;
        }
        out_active = av->bool_value;
    }
    const std::string ctx = std::string("boss_events.json ") + label;
    if (const ClassicJsonValue* rf = val.find("remaining_frames")) {
        if (!parse_morph_frames_u16(*rf, out_remaining_frames, out_error, ctx.c_str(), "remaining_frames")) {
            return false;
        }
    }
    if (const ClassicJsonValue* tf = val.find("total_frames")) {
        if (!parse_morph_frames_u16(*tf, out_total_frames, out_error, ctx.c_str(), "total_frames")) {
            return false;
        }
    }
    return read_scene_float_opt(val, "progress_pct", 0.0f, 100.0f, out_progress_pct, out_error, ctx.c_str());
}

inline bool parse_hd2d_camera_object(
    const ClassicJsonValue& val,
    RenderPerspectiveCameraSpec& out_cam,
    std::string& out_error,
    const char* context,
    std::uint16_t* out_opt_morph_frames = nullptr,
    bool* out_has_nested_morph_frames = nullptr,
    Hd2dCameraPresetId* out_opt_preset = nullptr,
    bool* out_has_nested_preset = nullptr,
    const RenderPerspectiveCameraSpec* base_cam = nullptr) {
    if (val.type != ClassicJsonType::object) {
        out_error = std::string(context) + " hd2d_camera must be an object";
        return false;
    }
    bool any_field = false;
    for (const auto& kv : val.object_value) {
        if (kv.first == "morph_frames") {
            continue;
        }
        if (kv.first == "preset") {
            if (out_opt_preset == nullptr) {
                out_error = std::string("Unknown field in ") + context + " hd2d_camera: preset";
                return false;
            }
            any_field = true;
            continue;
        }
        if (kv.first != "active" &&
            kv.first != "pitch_tilt_deg" &&
            kv.first != "fov_deg" &&
            kv.first != "camera_height" &&
            kv.first != "dof_focal_distance" &&
            kv.first != "dof_strength" &&
            kv.first != "horizon_fog_density" &&
            kv.first != "ground_shadow_strength" &&
            kv.first != "shadow_softness" &&
            kv.first != "ambient_contrast") {
            out_error = std::string("Unknown field in ") + context + " hd2d_camera: " + kv.first;
            return false;
        }
        any_field = true;
    }
    if (!any_field) {
        out_error = std::string(context) + " hd2d_camera requires at least one camera field";
        return false;
    }
    if (out_has_nested_morph_frames != nullptr) {
        *out_has_nested_morph_frames = false;
    }
    if (out_has_nested_preset != nullptr) {
        *out_has_nested_preset = false;
    }
    if (const ClassicJsonValue* mf = val.find("morph_frames")) {
        if (out_opt_morph_frames == nullptr) {
            out_error = std::string("Unknown field in ") + context + " hd2d_camera: morph_frames";
            return false;
        }
        std::uint16_t parsed_mf = 0u;
        const std::string hd_ctx = std::string(context) + " hd2d_camera";
        if (!parse_morph_frames_u16(*mf, parsed_mf, out_error, hd_ctx.c_str(), "morph_frames")) {
            return false;
        }
        *out_opt_morph_frames = parsed_mf;
        if (out_has_nested_morph_frames != nullptr) {
            *out_has_nested_morph_frames = true;
        }
    }
    RenderPerspectiveCameraSpec cam =
        (base_cam != nullptr) ? *base_cam : RenderPerspectiveCameraSpec{};
    if (const ClassicJsonValue* pr = val.find("preset")) {
        if (pr->type != ClassicJsonType::string) {
            out_error = std::string(context) + " hd2d_camera preset must be a string";
            return false;
        }
        Hd2dCameraPresetId parsed_preset = Hd2dCameraPresetId::classic_flat;
        if (!parse_hd2d_camera_preset(pr->string_value, parsed_preset)) {
            out_error = std::string(context) + " unknown hd2d_camera preset: " + pr->string_value;
            return false;
        }
        cam = make_hd2d_camera_preset(parsed_preset);
        if (out_opt_preset != nullptr) {
            *out_opt_preset = parsed_preset;
        }
        if (out_has_nested_preset != nullptr) {
            *out_has_nested_preset = true;
        }
    }
    bool has_active_flag = false;
    bool active_flag = true;
    if (const ClassicJsonValue* act_val = val.find("active")) {
        if (act_val->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " hd2d_camera active must be a boolean";
            return false;
        }
        has_active_flag = true;
        active_flag = act_val->bool_value;
    }
    if (!read_scene_float_opt(val, "pitch_tilt_deg", kHd2dMinPitchTiltDeg, kHd2dMaxPitchTiltDeg, cam.pitch_tilt_deg, out_error, context) ||
        !read_scene_float_opt(val, "fov_deg", kHd2dMinFovDeg, kHd2dMaxFovDeg, cam.fov_deg, out_error, context) ||
        !read_scene_float_opt(val, "camera_height", kHd2dMinCameraHeight, kHd2dMaxCameraHeight, cam.camera_height, out_error, context) ||
        !read_scene_float_opt(val, "dof_focal_distance", kHd2dMinDofFocalDistance, kHd2dMaxDofFocalDistance, cam.dof_focal_distance, out_error, context) ||
        !read_scene_float_opt(val, "dof_strength", kHd2dMinDofStrength, kHd2dMaxDofStrength, cam.dof_strength, out_error, context) ||
        !read_scene_float_opt(val, "horizon_fog_density", kHd2dMinHorizonFogDensity, kHd2dMaxHorizonFogDensity, cam.horizon_fog_density, out_error, context) ||
        !read_scene_float_opt(val, "ground_shadow_strength", kHd2dMinGroundShadowStrength, kHd2dMaxGroundShadowStrength, cam.ground_shadow_strength, out_error, context) ||
        !read_scene_float_opt(val, "shadow_softness", kHd2dMinShadowSoftness, kHd2dMaxShadowSoftness, cam.shadow_softness, out_error, context) ||
        !read_scene_float_opt(val, "ambient_contrast", kHd2dMinAmbientContrast, kHd2dMaxAmbientContrast, cam.ambient_contrast, out_error, context)) {
        return false;
    }
    if (has_active_flag && !active_flag) {
        cam.pitch_tilt_deg = 0.0f;
        cam.dof_strength = 0.0f;
        cam.horizon_fog_density = 0.0f;
        cam.ground_shadow_strength = 0.0f;
        cam.shadow_softness = 0.0f;
        cam.ambient_contrast = 1.0f;
    }
    out_cam = cam;
    return true;
}

inline bool parse_scene_hd2d_camera(
    const ClassicJsonValue& val,
    BossEventPackSceneSummary& out_summary,
    std::string& out_error) {
    RenderPerspectiveCameraSpec cam{};
    std::uint16_t mf = 0u;
    Hd2dCameraPresetId nested_preset = Hd2dCameraPresetId::classic_flat;
    bool has_nested_preset = false;
    const RenderPerspectiveCameraSpec* base_cam =
        out_summary.has_hd2d_camera ? &out_summary.hd2d_camera : nullptr;
    if (!parse_hd2d_camera_object(
            val,
            cam,
            out_error,
            "boss_events.json",
            &mf,
            nullptr,
            &nested_preset,
            &has_nested_preset,
            base_cam)) {
        return false;
    }
    out_summary.has_hd2d_camera = true;
    out_summary.hd2d_camera = cam;
    out_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(mf);
    if (has_nested_preset) {
        out_summary.has_hd2d_camera_preset = true;
        Hd2dCameraPresetId resolved = Hd2dCameraPresetId::classic_flat;
        if (infer_hd2d_camera_preset(cam, resolved)) {
            out_summary.hd2d_camera_preset = resolved;
            out_summary.hd2d_camera_preset_custom = false;
        } else {
            out_summary.hd2d_camera_preset_custom = true;
        }
    }
    return true;
}

inline bool parse_sprite_rim_object(
    const ClassicJsonValue& val,
    RenderSpriteRimSpec& out_rim,
    std::string& out_error,
    const char* context,
    std::uint16_t* out_morph_frames = nullptr,
    bool* out_has_morph_frames = nullptr) {
    if (val.type != ClassicJsonType::object) {
        out_error = std::string(context) + " sprite_rim must be an object";
        return false;
    }
    bool any_field = false;
    for (const auto& kv : val.object_value) {
        if (kv.first != "active" &&
            kv.first != "intensity" &&
            kv.first != "thickness_px" &&
            kv.first != "r" &&
            kv.first != "g" &&
            kv.first != "b" &&
            kv.first != "angle_deg" &&
            !(out_morph_frames != nullptr && kv.first == "morph_frames")) {
            out_error = std::string("Unknown field in ") + context + " sprite_rim: " + kv.first;
            return false;
        }
        any_field = true;
    }
    if (!any_field) {
        out_error = std::string(context) + " sprite_rim requires at least one rim field";
        return false;
    }
    bool has_active_flag = false;
    bool active_flag = true;
    if (const ClassicJsonValue* act_val = val.find("active")) {
        if (act_val->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " sprite_rim active must be a boolean";
            return false;
        }
        has_active_flag = true;
        active_flag = act_val->bool_value;
    }
    if (out_morph_frames != nullptr) {
        if (const ClassicJsonValue* mf_val = val.find("morph_frames")) {
            std::uint16_t mf_u16 = 0u;
            if (!parse_morph_frames_u16(*mf_val, mf_u16, out_error, context, "sprite_rim.morph_frames")) {
                return false;
            }
            *out_morph_frames = mf_u16;
            if (out_has_morph_frames != nullptr) {
                *out_has_morph_frames = true;
            }
        }
    }
    RenderSpriteRimSpec rim{};
    if (!read_scene_float_opt(val, "intensity", kSpriteRimMinIntensity, kSpriteRimMaxIntensity, rim.intensity, out_error, context) ||
        !read_scene_float_opt(val, "thickness_px", kSpriteRimMinThicknessPx, kSpriteRimMaxThicknessPx, rim.thickness_px, out_error, context) ||
        !read_scene_float_opt(val, "r", 0.0f, 1.0f, rim.r, out_error, context) ||
        !read_scene_float_opt(val, "g", 0.0f, 1.0f, rim.g, out_error, context) ||
        !read_scene_float_opt(val, "b", 0.0f, 1.0f, rim.b, out_error, context) ||
        !read_scene_float_opt(val, "angle_deg", kSpriteRimMinAngleDeg, kSpriteRimMaxAngleDeg, rim.angle_deg, out_error, context)) {
        return false;
    }
    if (has_active_flag && !active_flag) {
        rim.intensity = 0.0f;
    }
    out_rim = sanitize_render_sprite_rim(rim);
    return true;
}

inline bool parse_dof_bloom_object(
    const ClassicJsonValue& val,
    RenderDofBloomSpec& out_db,
    std::string& out_error,
    const char* context,
    std::uint16_t* out_morph_frames = nullptr,
    bool* out_has_morph_frames = nullptr) {
    if (val.type != ClassicJsonType::object) {
        out_error = std::string(context) + " dof_bloom must be an object";
        return false;
    }
    bool any_field = false;
    for (const auto& kv : val.object_value) {
        if (kv.first != "active" &&
            kv.first != "focal_y" &&
            kv.first != "focal_band" &&
            kv.first != "bloom_threshold" &&
            kv.first != "bloom_knee" &&
            !(out_morph_frames != nullptr && kv.first == "morph_frames")) {
            out_error = std::string("Unknown field in ") + context + " dof_bloom: " + kv.first;
            return false;
        }
        any_field = true;
    }
    if (!any_field) {
        out_error = std::string(context) + " dof_bloom requires at least one dof_bloom field";
        return false;
    }
    bool has_active_flag = false;
    bool active_flag = true;
    if (const ClassicJsonValue* act_val = val.find("active")) {
        if (act_val->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " dof_bloom active must be a boolean";
            return false;
        }
        has_active_flag = true;
        active_flag = act_val->bool_value;
    }
    if (out_morph_frames != nullptr) {
        if (const ClassicJsonValue* mf_val = val.find("morph_frames")) {
            std::uint16_t mf_u16 = 0u;
            if (!parse_morph_frames_u16(*mf_val, mf_u16, out_error, context, "dof_bloom.morph_frames")) {
                return false;
            }
            *out_morph_frames = mf_u16;
            if (out_has_morph_frames != nullptr) {
                *out_has_morph_frames = true;
            }
        }
    }
    RenderDofBloomSpec db{};
    if (!read_scene_float_opt(val, "focal_y", kHd2dMinFocalY, kHd2dMaxFocalY, db.focal_y, out_error, context) ||
        !read_scene_float_opt(val, "focal_band", kHd2dMinFocalBand, kHd2dMaxFocalBand, db.focal_band, out_error, context) ||
        !read_scene_float_opt(
            val, "bloom_threshold", kHd2dMinBloomThreshold, kHd2dMaxBloomThreshold, db.bloom_threshold, out_error, context) ||
        !read_scene_float_opt(
            val, "bloom_knee", kHd2dMinBloomKnee, kHd2dMaxBloomKnee, db.bloom_knee, out_error, context)) {
        return false;
    }
    if (has_active_flag && !active_flag) {
        db = RenderDofBloomSpec{};
    }
    out_db = sanitize_render_dof_bloom(db);
    return true;
}

inline bool parse_color_grade_object(
    const ClassicJsonValue& val,
    RenderColorGradeSpec& out_cg,
    std::string& out_error,
    const char* context,
    std::uint16_t* out_morph_frames = nullptr,
    bool* out_has_morph_frames = nullptr) {
    if (val.type != ClassicJsonType::object) {
        out_error = std::string(context) + " color_grade must be an object";
        return false;
    }
    bool any_field = false;
    for (const auto& kv : val.object_value) {
        if (kv.first != "active" &&
            kv.first != "vignette_strength" &&
            kv.first != "shadow_tint_r" &&
            kv.first != "shadow_tint_g" &&
            kv.first != "shadow_tint_b" &&
            kv.first != "shadow_tint_rgb" &&
            kv.first != "saturation" &&
            kv.first != "contrast" &&
            !(out_morph_frames != nullptr && kv.first == "morph_frames")) {
            out_error = std::string("Unknown field in ") + context + " color_grade: " + kv.first;
            return false;
        }
        any_field = true;
    }
    if (!any_field) {
        out_error = std::string(context) + " color_grade requires at least one color_grade field";
        return false;
    }
    bool has_active_flag = false;
    bool active_flag = true;
    if (const ClassicJsonValue* act_val = val.find("active")) {
        if (act_val->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " color_grade active must be a boolean";
            return false;
        }
        has_active_flag = true;
        active_flag = act_val->bool_value;
    }
    if (out_morph_frames != nullptr) {
        if (const ClassicJsonValue* mf_val = val.find("morph_frames")) {
            std::uint16_t mf_u16 = 0u;
            if (!parse_morph_frames_u16(*mf_val, mf_u16, out_error, context, "color_grade.morph_frames")) {
                return false;
            }
            *out_morph_frames = mf_u16;
            if (out_has_morph_frames != nullptr) {
                *out_has_morph_frames = true;
            }
        }
    }
    RenderColorGradeSpec cg{};
    if (!read_scene_float_opt(
            val, "vignette_strength", kHd2dMinColorGradeVignette, kHd2dMaxColorGradeVignette,
            cg.vignette_strength, out_error, context) ||
        !read_scene_float_opt(
            val, "shadow_tint_r", kHd2dMinShadowTint, kHd2dMaxShadowTint,
            cg.shadow_tint_r, out_error, context) ||
        !read_scene_float_opt(
            val, "shadow_tint_g", kHd2dMinShadowTint, kHd2dMaxShadowTint,
            cg.shadow_tint_g, out_error, context) ||
        !read_scene_float_opt(
            val, "shadow_tint_b", kHd2dMinShadowTint, kHd2dMaxShadowTint,
            cg.shadow_tint_b, out_error, context) ||
        !read_scene_float_opt(
            val, "saturation", kHd2dMinColorGradeSaturation, kHd2dMaxColorGradeSaturation,
            cg.saturation, out_error, context) ||
        !read_scene_float_opt(
            val, "contrast", kHd2dMinColorGradeContrast, kHd2dMaxColorGradeContrast,
            cg.contrast, out_error, context)) {
        return false;
    }
    if (const ClassicJsonValue* rgb_val = val.find("shadow_tint_rgb")) {
        if (rgb_val->type != ClassicJsonType::array || rgb_val->array_value.size() != 3u) {
            out_error = std::string(context) + " color_grade.shadow_tint_rgb must be a 3-number array";
            return false;
        }
        float rgb_arr[3]{1.0f, 1.0f, 1.0f};
        for (std::size_t i = 0u; i < 3u; ++i) {
            const ClassicJsonValue& el = rgb_val->array_value[i];
            if (el.type != ClassicJsonType::number || !std::isfinite(el.number_value) ||
                el.number_value < static_cast<double>(kHd2dMinShadowTint) ||
                el.number_value > static_cast<double>(kHd2dMaxShadowTint)) {
                out_error = std::string(context) + " color_grade.shadow_tint_rgb values must be in 0..1";
                return false;
            }
            rgb_arr[i] = static_cast<float>(el.number_value);
        }
        if ((val.find("shadow_tint_r") != nullptr && std::fabs(cg.shadow_tint_r - rgb_arr[0]) > 0.001f) ||
            (val.find("shadow_tint_g") != nullptr && std::fabs(cg.shadow_tint_g - rgb_arr[1]) > 0.001f) ||
            (val.find("shadow_tint_b") != nullptr && std::fabs(cg.shadow_tint_b - rgb_arr[2]) > 0.001f)) {
            out_error = std::string(context) + " color_grade conflicting shadow_tint_rgb and scalar shadow_tint_*";
            return false;
        }
        cg.shadow_tint_r = rgb_arr[0];
        cg.shadow_tint_g = rgb_arr[1];
        cg.shadow_tint_b = rgb_arr[2];
    }
    if (has_active_flag && !active_flag) {
        cg = RenderColorGradeSpec{};
    }
    out_cg = sanitize_render_color_grade(cg);
    return true;
}

inline bool parse_atmosphere_object(
    const ClassicJsonValue& val,
    RenderAtmosphereSpec& out_at,
    std::string& out_error,
    const char* context,
    std::uint16_t* out_morph_frames = nullptr,
    bool* out_has_morph_frames = nullptr) {
    if (val.type != ClassicJsonType::object) {
        out_error = std::string(context) + " atmosphere must be an object";
        return false;
    }
    bool any_field = false;
    for (const auto& kv : val.object_value) {
        if (kv.first != "active" &&
            kv.first != "sky_horizon_mix" &&
            kv.first != "sun_shaft_intensity" &&
            kv.first != "sun_azimuth_deg" &&
            kv.first != "weather_sheen" &&
            !(out_morph_frames != nullptr && kv.first == "morph_frames")) {
            out_error = std::string("Unknown field in ") + context + " atmosphere: " + kv.first;
            return false;
        }
        any_field = true;
    }
    if (!any_field) {
        out_error = std::string(context) + " atmosphere requires at least one atmosphere field";
        return false;
    }
    bool has_active_flag = false;
    bool active_flag = true;
    if (const ClassicJsonValue* act_val = val.find("active")) {
        if (act_val->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " atmosphere active must be a boolean";
            return false;
        }
        has_active_flag = true;
        active_flag = act_val->bool_value;
    }
    if (out_morph_frames != nullptr) {
        if (const ClassicJsonValue* mf_val = val.find("morph_frames")) {
            std::uint16_t mf_u16 = 0u;
            if (!parse_morph_frames_u16(*mf_val, mf_u16, out_error, context, "atmosphere.morph_frames")) {
                return false;
            }
            *out_morph_frames = mf_u16;
            if (out_has_morph_frames != nullptr) {
                *out_has_morph_frames = true;
            }
        }
    }
    RenderAtmosphereSpec at{};
    if (!read_scene_float_opt(
            val, "sky_horizon_mix", kHd2dMinSkyHorizonMix, kHd2dMaxSkyHorizonMix,
            at.sky_horizon_mix, out_error, context) ||
        !read_scene_float_opt(
            val, "sun_shaft_intensity", kHd2dMinSunShaftIntensity, kHd2dMaxSunShaftIntensity,
            at.sun_shaft_intensity, out_error, context) ||
        !read_scene_float_opt(
            val, "sun_azimuth_deg", kHd2dMinSunAzimuthDeg, kHd2dMaxSunAzimuthDeg,
            at.sun_azimuth_deg, out_error, context) ||
        !read_scene_float_opt(
            val, "weather_sheen", kHd2dMinWeatherSheen, kHd2dMaxWeatherSheen,
            at.weather_sheen, out_error, context)) {
        return false;
    }
    if (has_active_flag && !active_flag) {
        at = RenderAtmosphereSpec{};
    }
    out_at = sanitize_render_atmosphere(at);
    return true;
}

inline bool parse_environment_lighting_fields(
    const ClassicJsonValue& env_val,
    EnvironmentLightingState& out_env,
    std::string& out_error,
    const char* context,
    bool allow_ambient_rig_field,
    bool* out_has_rig = nullptr,
    AmbientLightRigPresetId* out_rig = nullptr) {
    if (env_val.type != ClassicJsonType::object) {
        out_error = std::string(context) + " must be an object";
        return false;
    }
    for (const auto& kv : env_val.object_value) {
        if (kv.first != "ambient_r" &&
            kv.first != "ambient_g" &&
            kv.first != "ambient_b" &&
            kv.first != "ambient_intensity" &&
            kv.first != "flash_alpha" &&
            kv.first != "vignette_boost" &&
            kv.first != "desaturate" &&
            kv.first != "chromatic_pulse" &&
            kv.first != "contrast_boost" &&
            !(allow_ambient_rig_field && kv.first == "ambient_rig")) {
            out_error = std::string("Unknown field in ") + context + ": " + kv.first;
            return false;
        }
        if (kv.first != "ambient_rig" && kv.second.type != ClassicJsonType::number) {
            out_error = std::string(context) + " fields must be numeric";
            return false;
        }
    }
    EnvironmentLightingState env_st = out_env;
    if (allow_ambient_rig_field) {
        if (const ClassicJsonValue* rig_v = env_val.find("ambient_rig")) {
            if (rig_v->type != ClassicJsonType::null_value) {
                AmbientLightRigPresetId rid = AmbientLightRigPresetId::daylight;
                if (rig_v->type != ClassicJsonType::string ||
                    !parse_ambient_light_rig_preset(rig_v->string_value, rid)) {
                    out_error = std::string(context) + " invalid ambient_rig preset";
                    return false;
                }
                const AmbientLightRigPreset rp = make_ambient_light_rig_preset(rid);
                env_st.ambient_r = rp.ambient_r;
                env_st.ambient_g = rp.ambient_g;
                env_st.ambient_b = rp.ambient_b;
                env_st.ambient_intensity = rp.ambient_intensity;
                env_st.desaturate = rp.desaturate;
                env_st.vignette_boost = rp.vignette_boost;
                if (out_has_rig != nullptr) {
                    *out_has_rig = true;
                }
                if (out_rig != nullptr) {
                    *out_rig = rid;
                }
            }
        }
    }
    auto read_sum_env = [&](const char* key, float min_v, float max_v, float& dst) -> bool {
        const ClassicJsonValue* fv = env_val.find(key);
        if (fv == nullptr) {
            return true;
        }
        if (fv->type != ClassicJsonType::number ||
            !std::isfinite(fv->number_value) ||
            fv->number_value < static_cast<double>(min_v) ||
            fv->number_value > static_cast<double>(max_v)) {
            out_error = std::string(context) + " invalid range for " + key;
            return false;
        }
        dst = static_cast<float>(fv->number_value);
        return true;
    };
    if (!read_sum_env("ambient_r", 0.0f, 4.0f, env_st.ambient_r) ||
        !read_sum_env("ambient_g", 0.0f, 4.0f, env_st.ambient_g) ||
        !read_sum_env("ambient_b", 0.0f, 4.0f, env_st.ambient_b) ||
        !read_sum_env("ambient_intensity", 0.0f, 4.0f, env_st.ambient_intensity) ||
        !read_sum_env("flash_alpha", 0.0f, 1.0f, env_st.flash_alpha) ||
        !read_sum_env("vignette_boost", 0.0f, 1.0f, env_st.vignette_boost) ||
        !read_sum_env("desaturate", 0.0f, 1.0f, env_st.desaturate) ||
        !read_sum_env("chromatic_pulse", 0.0f, 1.0f, env_st.chromatic_pulse) ||
        !read_sum_env("contrast_boost", 0.0f, 1.0f, env_st.contrast_boost)) {
        return false;
    }
    out_env = env_st;
    return true;
}

struct BossCameraTrackParseMeta {
    bool has_triggered_by_boss = false;
    bool triggered_by_boss = false;
    bool has_priority = false;
    std::int16_t priority = 0;
    bool has_blend_frames = false;
    std::uint16_t blend_frames_total = 0u;
    std::uint16_t blend_frames_remaining = 0u;
    bool has_triggered_rule_id = false;
    std::string triggered_rule_id{};
};

inline bool parse_camera_track_json_value(
    const ClassicJsonValue& val,
    RenderCameraTrackSpec& out_track,
    bool& out_has_seek,
    std::uint32_t& out_seek_frame,
    std::string& out_error,
    std::string_view context = "boss_events.json camera_track",
    const RenderCameraTrackSpec* opt_existing = nullptr,
    BossCameraTrackParseMeta* opt_meta = nullptr) {
    out_has_seek = false;
    out_seek_frame = 0u;
    if (opt_meta != nullptr) {
        *opt_meta = BossCameraTrackParseMeta{};
    }
    if (val.type == ClassicJsonType::string) {
        Hd2dCameraTrackBeatId beat_id = Hd2dCameraTrackBeatId::none;
        if (!parse_hd2d_camera_track_beat(val.string_value, beat_id)) {
            out_error = std::string(context) + " unknown beat: " + val.string_value;
            return false;
        }
        out_track = make_hd2d_camera_track_beat(beat_id, false);
        return true;
    }
    if (val.type != ClassicJsonType::object || val.object_value.empty()) {
        out_error = std::string(context) + " must be beat string or non-empty object";
        return false;
    }
    for (const auto& kv : val.object_value) {
        if (kv.first != "beat" &&
            kv.first != "loop" &&
            kv.first != "total_frames" &&
            kv.first != "keyframes" &&
            kv.first != "seek_frame" &&
            kv.first != "current_frame" &&
            kv.first != "active" &&
            kv.first != "custom" &&
            kv.first != "keyframe_count" &&
            kv.first != "triggered_by_boss" &&
            kv.first != "triggered_rule_id" &&
            kv.first != "priority" &&
            kv.first != "blend_frames" &&
            kv.first != "blend_frames_total" &&
            kv.first != "blend_frames_remaining") {
            out_error = std::string("Unknown field in ") + std::string(context) + ": " + kv.first;
            return false;
        }
    }

    BossCameraTrackParseMeta parsed_meta{};
    if (const ClassicJsonValue* tbv = val.find("triggered_by_boss")) {
        if (tbv->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " triggered_by_boss must be boolean";
            return false;
        }
        parsed_meta.has_triggered_by_boss = true;
        parsed_meta.triggered_by_boss = tbv->bool_value;
    }
    if (const ClassicJsonValue* trv = val.find("triggered_rule_id")) {
        if (trv->type != ClassicJsonType::null_value) {
            if (trv->type != ClassicJsonType::string ||
                trv->string_value.size() >= 48u ||
                contains_scene_control_chars(trv->string_value)) {
                out_error = std::string(context) + " triggered_rule_id must be printable string (0..47 chars)";
                return false;
            }
            parsed_meta.has_triggered_rule_id = true;
            parsed_meta.triggered_rule_id = trv->string_value;
        }
    }
    if (const ClassicJsonValue* pv = val.find("priority")) {
        if (pv->type != ClassicJsonType::number || !pv->is_integer ||
            pv->int_value < -1000 || pv->int_value > 1000) {
            out_error = std::string(context) + " priority must be integer in -1000..1000";
            return false;
        }
        parsed_meta.has_priority = true;
        parsed_meta.priority = static_cast<std::int16_t>(pv->int_value);
    }
    if (const ClassicJsonValue* btv = val.find("blend_frames_total")) {
        if (btv->type != ClassicJsonType::number || !btv->is_integer ||
            btv->int_value < 0 || btv->int_value > static_cast<std::int64_t>(kMaxHd2dCameraMorphFrames)) {
            out_error = std::string(context) + " blend_frames_total must be integer in 0..300";
            return false;
        }
        parsed_meta.has_blend_frames = true;
        parsed_meta.blend_frames_total = static_cast<std::uint16_t>(btv->int_value);
    }
    if (const ClassicJsonValue* bfv = val.find("blend_frames")) {
        if (bfv->type != ClassicJsonType::number || !bfv->is_integer ||
            bfv->int_value < 0 || bfv->int_value > static_cast<std::int64_t>(kMaxHd2dCameraMorphFrames)) {
            out_error = std::string(context) + " blend_frames must be integer in 0..300";
            return false;
        }
        if (parsed_meta.has_blend_frames &&
            parsed_meta.blend_frames_total != static_cast<std::uint16_t>(bfv->int_value)) {
            out_error = std::string(context) + " conflicting blend_frames and blend_frames_total";
            return false;
        }
        parsed_meta.has_blend_frames = true;
        parsed_meta.blend_frames_total = static_cast<std::uint16_t>(bfv->int_value);
    }
    if (const ClassicJsonValue* brv = val.find("blend_frames_remaining")) {
        if (brv->type != ClassicJsonType::number || !brv->is_integer ||
            brv->int_value < 0 || brv->int_value > static_cast<std::int64_t>(kMaxHd2dCameraMorphFrames)) {
            out_error = std::string(context) + " blend_frames_remaining must be integer in 0..300";
            return false;
        }
        parsed_meta.blend_frames_remaining = static_cast<std::uint16_t>(brv->int_value);
        if (parsed_meta.has_blend_frames &&
            parsed_meta.blend_frames_remaining > parsed_meta.blend_frames_total) {
            out_error = std::string(context) + " blend_frames_remaining cannot exceed blend_frames_total";
            return false;
        }
    }
    if (opt_meta != nullptr) {
        *opt_meta = parsed_meta;
    }

    bool has_beat = false;
    Hd2dCameraTrackBeatId beat_id = Hd2dCameraTrackBeatId::none;
    if (const ClassicJsonValue* bv = val.find("beat")) {
        if (bv->type != ClassicJsonType::string ||
            !parse_hd2d_camera_track_beat(bv->string_value, beat_id)) {
            out_error = std::string(context) + " invalid beat string";
            return false;
        }
        has_beat = true;
    }

    bool has_loop = false;
    bool loop_flag = false;
    if (const ClassicJsonValue* lv = val.find("loop")) {
        if (lv->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " loop must be boolean";
            return false;
        }
        has_loop = true;
        loop_flag = lv->bool_value;
    }

    if (const ClassicJsonValue* av = val.find("active")) {
        if (av->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " active must be boolean";
            return false;
        }
    }
    bool explicit_custom_flag = false;
    bool has_custom_flag = false;
    if (const ClassicJsonValue* cv = val.find("custom")) {
        if (cv->type != ClassicJsonType::boolean) {
            out_error = std::string(context) + " custom must be boolean";
            return false;
        }
        has_custom_flag = true;
        explicit_custom_flag = cv->bool_value;
    }

    bool has_keyframes = false;
    const ClassicJsonValue* kf_arr = val.find("keyframes");
    if (kf_arr != nullptr) {
        if (kf_arr->type != ClassicJsonType::array) {
            out_error = std::string(context) + " keyframes must be an array";
            return false;
        }
        has_keyframes = true;
    }

    bool has_kf_count = false;
    std::uint32_t expected_kf_count = 0u;
    if (const ClassicJsonValue* kcv = val.find("keyframe_count")) {
        if (kcv->type != ClassicJsonType::number || !kcv->is_integer ||
            kcv->int_value < 0 ||
            kcv->int_value > static_cast<std::int64_t>(kMaxCameraTrackKeyframes)) {
            out_error = std::string(context) + " keyframe_count must be integer in 0..6";
            return false;
        }
        has_kf_count = true;
        expected_kf_count = static_cast<std::uint32_t>(kcv->int_value);
        if (has_keyframes && expected_kf_count != kf_arr->array_value.size()) {
            out_error = std::string(context) + " keyframe_count mismatches keyframes array size";
            return false;
        }
    }

    bool has_total_frames = false;
    std::uint32_t explicit_total_frames = 0u;
    if (const ClassicJsonValue* tfv = val.find("total_frames")) {
        if (tfv->type != ClassicJsonType::number || !tfv->is_integer ||
            tfv->int_value < 0 ||
            tfv->int_value > static_cast<std::int64_t>(kMaxCameraTrackFrame)) {
            out_error = std::string(context) + " total_frames must be integer in 0..1800";
            return false;
        }
        has_total_frames = true;
        explicit_total_frames = static_cast<std::uint32_t>(tfv->int_value);
    }

    bool has_seek_opt = false;
    std::uint32_t seek_opt_v = 0u;
    if (const ClassicJsonValue* sv = val.find("seek_frame")) {
        if (sv->type != ClassicJsonType::number || !sv->is_integer ||
            sv->int_value < 0 ||
            sv->int_value > static_cast<std::int64_t>(kMaxCameraTrackFrame)) {
            out_error = std::string(context) + " seek_frame must be integer in 0..1800";
            return false;
        }
        has_seek_opt = true;
        seek_opt_v = static_cast<std::uint32_t>(sv->int_value);
    }

    bool has_cur_opt = false;
    std::uint32_t cur_opt_v = 0u;
    if (const ClassicJsonValue* cfv = val.find("current_frame")) {
        if (cfv->type != ClassicJsonType::number || !cfv->is_integer ||
            cfv->int_value < 0 ||
            cfv->int_value > static_cast<std::int64_t>(kMaxCameraTrackFrame)) {
            out_error = std::string(context) + " current_frame must be integer in 0..1800";
            return false;
        }
        has_cur_opt = true;
        cur_opt_v = static_cast<std::uint32_t>(cfv->int_value);
    }
    if (has_seek_opt && has_cur_opt && seek_opt_v != cur_opt_v) {
        out_error = std::string(context) + " conflicting seek_frame and current_frame";
        return false;
    }

    const bool has_named_beat = has_beat && beat_id != Hd2dCameraTrackBeatId::none;
    RenderCameraTrackSpec track{};
    if (has_named_beat) {
        track = make_hd2d_camera_track_beat(beat_id, has_loop ? loop_flag : false);
    } else if (has_keyframes) {
        if (kf_arr->array_value.empty()) {
            out_error = std::string(context) + " keyframes must contain 1..6 entries";
            return false;
        }
        if (has_custom_flag && !explicit_custom_flag) {
            out_error = std::string(context) + " custom keyframe track cannot set custom=false";
            return false;
        }
        track.custom = true;
    } else if (has_beat) {
        if ((has_seek_opt && seek_opt_v > 0u) || (has_cur_opt && cur_opt_v > 0u)) {
            out_error = std::string(context) + " beat 'none' cannot seek past frame 0";
            return false;
        }
        out_track = RenderCameraTrackSpec{};
        return true;
    } else if (opt_existing != nullptr && opt_existing->keyframe_count > 0u) {
        track = *opt_existing;
        if (has_loop) {
            track.loop = loop_flag;
        }
    } else {
        out_error = std::string(context) + " requires beat or non-empty keyframes";
        return false;
    }

    if (has_keyframes && !kf_arr->array_value.empty()) {
        if (kf_arr->array_value.size() > kMaxCameraTrackKeyframes) {
            out_error = std::string(context) + " keyframes exceeds maximum of 6";
            return false;
        }
        RenderCameraTrackSpec parsed_track{};
        parsed_track.beat_id = has_beat ? beat_id : Hd2dCameraTrackBeatId::none;
        parsed_track.custom = has_custom_flag ? explicit_custom_flag : (!has_named_beat);
        parsed_track.loop = has_loop ? loop_flag : track.loop;
        parsed_track.keyframe_count = static_cast<std::uint8_t>(kf_arr->array_value.size());

        std::uint32_t prev_f = 0u;
        for (std::size_t i = 0u; i < kf_arr->array_value.size(); ++i) {
            const ClassicJsonValue& ko = kf_arr->array_value[i];
            if (ko.type != ClassicJsonType::object || ko.object_value.empty()) {
                out_error = std::string(context) + " keyframe entry must be non-empty object";
                return false;
            }
            for (const auto& kkv : ko.object_value) {
                if (kkv.first != "frame" &&
                    kkv.first != "pitch_tilt_deg" &&
                    kkv.first != "fov_deg" &&
                    kkv.first != "camera_height" &&
                    kkv.first != "dof_focal_distance" &&
                    kkv.first != "dof_strength" &&
                    kkv.first != "horizon_fog_density" &&
                    kkv.first != "ground_shadow_strength" &&
                    kkv.first != "shadow_softness" &&
                    kkv.first != "ambient_contrast" &&
                    kkv.first != "hold_flags") {
                    out_error = std::string(context) + " unknown keyframe field: " + kkv.first;
                    return false;
                }
            }
            const ClassicJsonValue* fv = ko.find("frame");
            if (fv == nullptr || fv->type != ClassicJsonType::number || !fv->is_integer ||
                fv->int_value < 0 ||
                fv->int_value > static_cast<std::int64_t>(kMaxCameraTrackFrame)) {
                out_error = std::string(context) + " keyframe requires integer frame in 0..1800";
                return false;
            }
            const std::uint32_t kf_frame = static_cast<std::uint32_t>(fv->int_value);
            if (i > 0u && kf_frame <= prev_f) {
                out_error = std::string(context) + " keyframe frames must be strictly increasing";
                return false;
            }
            prev_f = kf_frame;

            RenderPerspectiveCameraSpec cam{};
            const std::string ctx_str(context);
            if (!read_scene_float_opt(ko, "pitch_tilt_deg", kHd2dMinPitchTiltDeg, kHd2dMaxPitchTiltDeg, cam.pitch_tilt_deg, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "fov_deg", kHd2dMinFovDeg, kHd2dMaxFovDeg, cam.fov_deg, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "camera_height", kHd2dMinCameraHeight, kHd2dMaxCameraHeight, cam.camera_height, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "dof_focal_distance", kHd2dMinDofFocalDistance, kHd2dMaxDofFocalDistance, cam.dof_focal_distance, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "dof_strength", kHd2dMinDofStrength, kHd2dMaxDofStrength, cam.dof_strength, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "horizon_fog_density", kHd2dMinHorizonFogDensity, kHd2dMaxHorizonFogDensity, cam.horizon_fog_density, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "ground_shadow_strength", kHd2dMinGroundShadowStrength, kHd2dMaxGroundShadowStrength, cam.ground_shadow_strength, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "shadow_softness", kHd2dMinShadowSoftness, kHd2dMaxShadowSoftness, cam.shadow_softness, out_error, ctx_str.c_str()) ||
                !read_scene_float_opt(ko, "ambient_contrast", kHd2dMinAmbientContrast, kHd2dMaxAmbientContrast, cam.ambient_contrast, out_error, ctx_str.c_str())) {
                return false;
            }
            std::uint16_t hold_flags = 0u;
            if (const ClassicJsonValue* hf = ko.find("hold_flags")) {
                if (hf->type != ClassicJsonType::number || !hf->is_integer ||
                    hf->int_value < 0 || hf->int_value > 65535) {
                    out_error = std::string(context) + " keyframe hold_flags must be integer in 0..65535";
                    return false;
                }
                hold_flags = static_cast<std::uint16_t>(hf->int_value);
            }
            parsed_track.keyframes[i] = make_camera_track_keyframe(kf_frame, cam, hold_flags);
        }
        const std::uint32_t last_f = parsed_track.keyframes[parsed_track.keyframe_count - 1u].frame;
        if (has_total_frames && explicit_total_frames < last_f) {
            out_error = std::string(context) + " total_frames cannot be less than last keyframe frame";
            return false;
        }
        parsed_track.total_frames = has_total_frames ? explicit_total_frames : last_f;
        if (has_named_beat) {
            const RenderCameraTrackSpec beat_def = make_hd2d_camera_track_beat(beat_id, parsed_track.loop);
            if (!camera_tracks_equal(parsed_track, beat_def)) {
                parsed_track.custom = has_custom_flag ? explicit_custom_flag : true;
            }
        }
        track = parsed_track;
    } else {
        if (has_total_frames && track.keyframe_count > 0u) {
            const std::uint32_t last_f = track.keyframes[track.keyframe_count - 1u].frame;
            if (explicit_total_frames < last_f) {
                out_error = std::string(context) + " total_frames cannot be less than last keyframe frame";
                return false;
            }
            track.total_frames = explicit_total_frames;
        }
        if (has_custom_flag) {
            track.custom = explicit_custom_flag;
        }
        if (has_kf_count && expected_kf_count != track.keyframe_count) {
            out_error = std::string(context) + " keyframe_count mismatches beat keyframes";
            return false;
        }
    }

    if (has_seek_opt) {
        if (!track.loop && track.total_frames > 0u && seek_opt_v > track.total_frames) {
            out_error = std::string(context) + " seek_frame exceeds track total_frames";
            return false;
        }
        out_has_seek = true;
        out_seek_frame = seek_opt_v;
    } else if (has_cur_opt) {
        if (!track.loop && track.total_frames > 0u && cur_opt_v > track.total_frames) {
            out_error = std::string(context) + " current_frame exceeds track total_frames";
            return false;
        }
        out_has_seek = true;
        out_seek_frame = cur_opt_v;
    }
    out_track = sanitize_render_camera_track(track);
    return true;
}

inline bool parse_scene_hd2d_look_bundle(
    const ClassicJsonValue& val,
    BossEventPackSceneSummary& out_summary,
    std::string& out_error) {
    if (val.type != ClassicJsonType::object || val.object_value.empty()) {
        out_error = "boss_events.json hd2d_look_bundle must be a non-empty object";
        return false;
    }
    for (const auto& kv : val.object_value) {
        if (kv.first != "name" &&
            kv.first != "preset" &&
            kv.first != "morph_frames" &&
            kv.first != "hd2d_camera_preset" &&
            kv.first != "hd2d_camera" &&
            kv.first != "dof_bloom" &&
            kv.first != "color_grade" &&
            kv.first != "atmosphere" &&
            kv.first != "sprite_rim" &&
            kv.first != "camera_track" &&
            kv.first != "env_lighting" &&
            kv.first != "ambient_rig") {
            out_error = "Unknown field in boss_events.json hd2d_look_bundle: " + kv.first;
            return false;
        }
    }
    if (const ClassicJsonValue* mf_val = val.find("morph_frames")) {
        if (mf_val->type != ClassicJsonType::null_value) {
            if (mf_val->type != ClassicJsonType::number || !mf_val->is_integer ||
                mf_val->int_value < 0 ||
                mf_val->int_value > static_cast<std::int64_t>(kMaxHd2dCameraMorphFrames)) {
                out_error = "boss_events.json hd2d_look_bundle morph_frames must be integer in 0..300";
                return false;
            }
            const std::uint32_t mf = static_cast<std::uint32_t>(mf_val->int_value);
            if (mf > 0u) {
                if (out_summary.hd2d_camera_morph_frames > 0u &&
                    out_summary.hd2d_camera_morph_frames != mf) {
                    out_error = "boss_events.json conflicting morph_frames with hd2d_look_bundle";
                    return false;
                }
                out_summary.hd2d_camera_morph_frames = mf;
            }
        }
    }
    bool has_name_str = false;
    std::string bundle_name_str{};
    bool name_is_builtin_bundle = false;
    Hd2dLookBundlePresetId name_bundle_id = Hd2dLookBundlePresetId::classic_flat;
    if (const ClassicJsonValue* name_val = val.find("name")) {
        if (name_val->type != ClassicJsonType::string ||
            name_val->string_value.empty() ||
            name_val->string_value.size() >= 48u ||
            contains_scene_control_chars(name_val->string_value)) {
            out_error = "boss_events.json hd2d_look_bundle.name must be printable string (1..47 chars)";
            return false;
        }
        has_name_str = true;
        bundle_name_str = name_val->string_value;
        name_is_builtin_bundle = parse_hd2d_look_bundle_preset(bundle_name_str, name_bundle_id);
        if (out_summary.has_look_bundle && !out_summary.look_bundle_name.empty() &&
            out_summary.look_bundle_name != bundle_name_str) {
            out_error = "boss_events.json conflicting top-level look_bundle_name and hd2d_look_bundle.name";
            return false;
        }
        out_summary.look_bundle_name = bundle_name_str;
    }

    bool preset_is_bundle = false;
    bool preset_is_camera = false;
    Hd2dLookBundlePresetId preset_bundle_id = Hd2dLookBundlePresetId::classic_flat;
    Hd2dCameraPresetId preset_cam_id = Hd2dCameraPresetId::classic_flat;
    if (const ClassicJsonValue* p_val = val.find("preset")) {
        if (p_val->type != ClassicJsonType::null_value) {
            if (p_val->type != ClassicJsonType::string) {
                out_error = "boss_events.json hd2d_look_bundle.preset must be a string";
                return false;
            }
            if (parse_hd2d_look_bundle_preset(p_val->string_value, preset_bundle_id)) {
                preset_is_bundle = true;
                if (p_val->string_value == "classic_flat") {
                    preset_is_camera = true;
                    preset_cam_id = Hd2dCameraPresetId::classic_flat;
                }
            } else if (parse_hd2d_camera_preset(p_val->string_value, preset_cam_id)) {
                preset_is_camera = true;
            } else {
                out_error = "boss_events.json hd2d_look_bundle unknown preset: " + p_val->string_value;
                return false;
            }
            if (name_is_builtin_bundle && preset_is_bundle && name_bundle_id != preset_bundle_id) {
                out_error = "boss_events.json conflicting hd2d_look_bundle.name and hd2d_look_bundle.preset";
                return false;
            }
            if (name_is_builtin_bundle && !preset_is_bundle && preset_is_camera) {
                out_error = "boss_events.json conflicting hd2d_look_bundle.name and camera preset";
                return false;
            }
            if (!has_name_str) {
                if (out_summary.has_look_bundle && !out_summary.look_bundle_name.empty() &&
                    out_summary.look_bundle_name != p_val->string_value) {
                    out_error = "boss_events.json conflicting top-level look_bundle_name and hd2d_look_bundle.preset";
                    return false;
                }
                out_summary.look_bundle_name = p_val->string_value;
            }
        }
    }

    const bool use_builtin_bundle = preset_is_bundle || name_is_builtin_bundle;
    const Hd2dLookBundlePresetId builtin_bundle_id =
        preset_is_bundle ? preset_bundle_id : name_bundle_id;
    const Hd2dLookDevBundlePreset builtin_bundle = use_builtin_bundle
        ? make_hd2d_look_bundle_preset(builtin_bundle_id)
        : Hd2dLookDevBundlePreset{};

    auto diff_f = [](float a, float b) noexcept {
        return std::fabs(a - b) > 0.001f;
    };
    const bool had_top_cam = out_summary.has_hd2d_camera;
    const RenderPerspectiveCameraSpec top_cam = out_summary.hd2d_camera;
    const bool had_top_preset = out_summary.has_hd2d_camera_preset;
    const Hd2dCameraPresetId top_preset = out_summary.hd2d_camera_preset;
    const bool top_preset_custom = out_summary.hd2d_camera_preset_custom;

    RenderPerspectiveCameraSpec bundle_cam = had_top_cam
        ? top_cam
        : RenderPerspectiveCameraSpec{};
    bool bundle_has_cam = false;
    bool bundle_has_preset = false;
    bool bundle_preset_custom = false;
    Hd2dCameraPresetId bundle_preset = Hd2dCameraPresetId::classic_flat;
    if (use_builtin_bundle) {
        bundle_cam = builtin_bundle.camera;
        bundle_has_cam = true;
        bundle_has_preset = true;
        bundle_preset_custom = !infer_hd2d_camera_preset(bundle_cam, bundle_preset);
    } else if (preset_is_camera) {
        bundle_cam = make_hd2d_camera_preset(preset_cam_id);
        bundle_has_cam = true;
        bundle_has_preset = true;
        bundle_preset_custom = false;
        bundle_preset = preset_cam_id;
    }

    if (const ClassicJsonValue* bp_val = val.find("hd2d_camera_preset")) {
        if (bp_val->type != ClassicJsonType::null_value) {
            if (bp_val->type != ClassicJsonType::string) {
                out_error = "boss_events.json hd2d_look_bundle.hd2d_camera_preset must be a string";
                return false;
            }
            if (bp_val->string_value == "custom") {
                bundle_has_preset = true;
                bundle_preset_custom = true;
            } else if (parse_hd2d_camera_preset(bp_val->string_value, bundle_preset)) {
                bundle_has_preset = true;
                bundle_preset_custom = false;
                bundle_cam = make_hd2d_camera_preset(bundle_preset);
                bundle_has_cam = true;
            } else {
                out_error = "boss_events.json hd2d_look_bundle unknown hd2d_camera_preset: " + bp_val->string_value;
                return false;
            }
        }
    }
    if (const ClassicJsonValue* bc_val = val.find("hd2d_camera")) {
        if (bc_val->type != ClassicJsonType::null_value) {
            std::uint16_t mf = 0u;
            bool has_mf = false;
            Hd2dCameraPresetId np = Hd2dCameraPresetId::classic_flat;
            bool has_np = false;
            RenderPerspectiveCameraSpec next_cam = bundle_has_cam
                ? bundle_cam
                : RenderPerspectiveCameraSpec{};
            if (!parse_hd2d_camera_object(
                    *bc_val,
                    next_cam,
                    out_error,
                    "boss_events.json hd2d_look_bundle",
                    &mf,
                    &has_mf,
                    &np,
                    &has_np,
                    bundle_has_cam ? &bundle_cam : nullptr)) {
                return false;
            }
            bundle_cam = next_cam;
            bundle_has_cam = true;
            if (has_mf && mf > 0u) {
                if (out_summary.hd2d_camera_morph_frames > 0u &&
                    out_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(mf)) {
                    out_error = "boss_events.json conflicting morph_frames with hd2d_look_bundle";
                    return false;
                }
                out_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(mf);
            }
            if (has_np) {
                bundle_has_preset = true;
                bundle_preset_custom = !infer_hd2d_camera_preset(bundle_cam, bundle_preset);
            }
        }
    }
    if (bundle_has_cam) {
        if (had_top_cam &&
            (diff_f(top_cam.pitch_tilt_deg, bundle_cam.pitch_tilt_deg) ||
             diff_f(top_cam.fov_deg, bundle_cam.fov_deg) ||
             diff_f(top_cam.camera_height, bundle_cam.camera_height) ||
             diff_f(top_cam.dof_focal_distance, bundle_cam.dof_focal_distance) ||
             diff_f(top_cam.dof_strength, bundle_cam.dof_strength) ||
             diff_f(top_cam.horizon_fog_density, bundle_cam.horizon_fog_density) ||
             diff_f(top_cam.ground_shadow_strength, bundle_cam.ground_shadow_strength) ||
             diff_f(top_cam.shadow_softness, bundle_cam.shadow_softness) ||
             diff_f(top_cam.ambient_contrast, bundle_cam.ambient_contrast))) {
            out_error = "boss_events.json conflicting top-level and hd2d_look_bundle hd2d_camera values";
            return false;
        }
        out_summary.has_hd2d_camera = true;
        out_summary.hd2d_camera = bundle_cam;
        if (!had_top_preset) {
            out_summary.has_hd2d_camera_preset = true;
            if (bundle_has_preset) {
                out_summary.hd2d_camera_preset = bundle_preset;
                out_summary.hd2d_camera_preset_custom = bundle_preset_custom;
            } else {
                out_summary.hd2d_camera_preset_custom =
                    !infer_hd2d_camera_preset(bundle_cam, out_summary.hd2d_camera_preset);
            }
        }
    } else if (bundle_has_preset) {
        if (had_top_preset &&
            (top_preset_custom != bundle_preset_custom ||
             (!bundle_preset_custom && top_preset != bundle_preset))) {
            out_error = "boss_events.json conflicting top-level and hd2d_look_bundle hd2d_camera_preset";
            return false;
        }
        out_summary.has_hd2d_camera_preset = true;
        out_summary.hd2d_camera_preset = bundle_preset;
        out_summary.hd2d_camera_preset_custom = bundle_preset_custom;
    }

    bool bundle_has_rim = false;
    RenderSpriteRimSpec seeded_rim = use_builtin_bundle ? builtin_bundle.sprite_rim : RenderSpriteRimSpec{};
    if (const ClassicJsonValue* rim_val = val.find("sprite_rim")) {
        if (rim_val->type != ClassicJsonType::null_value) {
            RenderSpriteRimSpec b_rim = seeded_rim;
            std::uint16_t b_mf = 0u;
            bool has_b_mf = false;
            if (!parse_sprite_rim_object(
                    *rim_val, b_rim, out_error, "boss_events.json hd2d_look_bundle", &b_mf, &has_b_mf)) {
                return false;
            }
            if (out_summary.has_sprite_rim &&
                (diff_f(out_summary.sprite_rim.intensity, b_rim.intensity) ||
                 diff_f(out_summary.sprite_rim.thickness_px, b_rim.thickness_px) ||
                 diff_f(out_summary.sprite_rim.r, b_rim.r) ||
                 diff_f(out_summary.sprite_rim.g, b_rim.g) ||
                 diff_f(out_summary.sprite_rim.b, b_rim.b) ||
                 diff_f(out_summary.sprite_rim.angle_deg, b_rim.angle_deg))) {
                out_error = "boss_events.json conflicting top-level and hd2d_look_bundle sprite_rim values";
                return false;
            }
            if (has_b_mf && b_mf > 0u) {
                if (out_summary.hd2d_camera_morph_frames > 0u &&
                    out_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(b_mf)) {
                    out_error = "boss_events.json conflicting morph_frames in hd2d_look_bundle.sprite_rim";
                    return false;
                }
                out_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(b_mf);
            }
            out_summary.has_sprite_rim = true;
            out_summary.sprite_rim = b_rim;
            bundle_has_rim = true;
        }
    }
    if (!bundle_has_rim && use_builtin_bundle && !out_summary.has_sprite_rim) {
        out_summary.has_sprite_rim = true;
        out_summary.sprite_rim = seeded_rim;
    }

    bool bundle_has_db = false;
    RenderDofBloomSpec seeded_db = use_builtin_bundle ? builtin_bundle.dof_bloom : RenderDofBloomSpec{};
    if (const ClassicJsonValue* db_val = val.find("dof_bloom")) {
        if (db_val->type != ClassicJsonType::null_value) {
            RenderDofBloomSpec b_db = seeded_db;
            std::uint16_t b_mf = 0u;
            bool has_b_mf = false;
            if (!parse_dof_bloom_object(
                    *db_val, b_db, out_error, "boss_events.json hd2d_look_bundle", &b_mf, &has_b_mf)) {
                return false;
            }
            if (out_summary.has_dof_bloom &&
                (diff_f(out_summary.dof_bloom.focal_y, b_db.focal_y) ||
                 diff_f(out_summary.dof_bloom.focal_band, b_db.focal_band) ||
                 diff_f(out_summary.dof_bloom.bloom_threshold, b_db.bloom_threshold) ||
                 diff_f(out_summary.dof_bloom.bloom_knee, b_db.bloom_knee))) {
                out_error = "boss_events.json conflicting top-level and hd2d_look_bundle dof_bloom values";
                return false;
            }
            if (has_b_mf && b_mf > 0u) {
                if (out_summary.hd2d_camera_morph_frames > 0u &&
                    out_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(b_mf)) {
                    out_error = "boss_events.json conflicting morph_frames in hd2d_look_bundle.dof_bloom";
                    return false;
                }
                out_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(b_mf);
            }
            out_summary.has_dof_bloom = true;
            out_summary.dof_bloom = b_db;
            bundle_has_db = true;
        }
    }
    if (!bundle_has_db && use_builtin_bundle && !out_summary.has_dof_bloom) {
        out_summary.has_dof_bloom = true;
        out_summary.dof_bloom = seeded_db;
    }

    bool bundle_has_cg = false;
    RenderColorGradeSpec seeded_cg = use_builtin_bundle ? builtin_bundle.color_grade : RenderColorGradeSpec{};
    if (const ClassicJsonValue* cg_val = val.find("color_grade")) {
        if (cg_val->type != ClassicJsonType::null_value) {
            RenderColorGradeSpec b_cg = seeded_cg;
            std::uint16_t b_mf = 0u;
            bool has_b_mf = false;
            if (!parse_color_grade_object(
                    *cg_val, b_cg, out_error, "boss_events.json hd2d_look_bundle", &b_mf, &has_b_mf)) {
                return false;
            }
            if (out_summary.has_color_grade &&
                (diff_f(out_summary.color_grade.vignette_strength, b_cg.vignette_strength) ||
                 diff_f(out_summary.color_grade.shadow_tint_r, b_cg.shadow_tint_r) ||
                 diff_f(out_summary.color_grade.shadow_tint_g, b_cg.shadow_tint_g) ||
                 diff_f(out_summary.color_grade.shadow_tint_b, b_cg.shadow_tint_b) ||
                 diff_f(out_summary.color_grade.saturation, b_cg.saturation) ||
                 diff_f(out_summary.color_grade.contrast, b_cg.contrast))) {
                out_error = "boss_events.json conflicting top-level and hd2d_look_bundle color_grade values";
                return false;
            }
            if (has_b_mf && b_mf > 0u) {
                if (out_summary.hd2d_camera_morph_frames > 0u &&
                    out_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(b_mf)) {
                    out_error = "boss_events.json conflicting morph_frames in hd2d_look_bundle.color_grade";
                    return false;
                }
                out_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(b_mf);
            }
            out_summary.has_color_grade = true;
            out_summary.color_grade = b_cg;
            bundle_has_cg = true;
        }
    }
    if (!bundle_has_cg && use_builtin_bundle && !out_summary.has_color_grade) {
        out_summary.has_color_grade = true;
        out_summary.color_grade = seeded_cg;
    }

    bool bundle_has_at = false;
    RenderAtmosphereSpec seeded_at = use_builtin_bundle ? builtin_bundle.atmosphere : RenderAtmosphereSpec{};
    if (const ClassicJsonValue* at_val = val.find("atmosphere")) {
        if (at_val->type != ClassicJsonType::null_value) {
            RenderAtmosphereSpec b_at = seeded_at;
            std::uint16_t b_mf = 0u;
            bool has_b_mf = false;
            if (!parse_atmosphere_object(
                    *at_val, b_at, out_error, "boss_events.json hd2d_look_bundle", &b_mf, &has_b_mf)) {
                return false;
            }
            if (out_summary.has_atmosphere &&
                (diff_f(out_summary.atmosphere.sky_horizon_mix, b_at.sky_horizon_mix) ||
                 diff_f(out_summary.atmosphere.sun_shaft_intensity, b_at.sun_shaft_intensity) ||
                 diff_f(out_summary.atmosphere.sun_azimuth_deg, b_at.sun_azimuth_deg) ||
                 diff_f(out_summary.atmosphere.weather_sheen, b_at.weather_sheen))) {
                out_error = "boss_events.json conflicting top-level and hd2d_look_bundle atmosphere values";
                return false;
            }
            if (has_b_mf && b_mf > 0u) {
                if (out_summary.hd2d_camera_morph_frames > 0u &&
                    out_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(b_mf)) {
                    out_error = "boss_events.json conflicting morph_frames in hd2d_look_bundle.atmosphere";
                    return false;
                }
                out_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(b_mf);
            }
            out_summary.has_atmosphere = true;
            out_summary.atmosphere = b_at;
            bundle_has_at = true;
        }
    }
    if (!bundle_has_at && use_builtin_bundle && !out_summary.has_atmosphere) {
        out_summary.has_atmosphere = true;
        out_summary.atmosphere = seeded_at;
    }

    if (const ClassicJsonValue* rig_v = val.find("ambient_rig")) {
        if (rig_v->type != ClassicJsonType::null_value) {
            AmbientLightRigPresetId rid = AmbientLightRigPresetId::daylight;
            if (rig_v->type != ClassicJsonType::string ||
                !parse_ambient_light_rig_preset(rig_v->string_value, rid)) {
                out_error = "boss_events.json hd2d_look_bundle invalid ambient_rig preset";
                return false;
            }
            if (out_summary.has_ambient_rig && out_summary.ambient_rig_id != rid) {
                out_error = "boss_events.json conflicting top-level and hd2d_look_bundle ambient_rig";
                return false;
            }
            out_summary.has_ambient_rig = true;
            out_summary.ambient_rig_id = rid;
        }
    }

    if (const ClassicJsonValue* env_v = val.find("env_lighting")) {
        if (env_v->type != ClassicJsonType::null_value) {
            EnvironmentLightingState b_env{};
            bool b_has_rig = false;
            AmbientLightRigPresetId b_rig = AmbientLightRigPresetId::daylight;
            if (!parse_environment_lighting_fields(
                    *env_v,
                    b_env,
                    out_error,
                    "boss_events.json hd2d_look_bundle.env_lighting",
                    true,
                    &b_has_rig,
                    &b_rig)) {
                return false;
            }
            if (b_has_rig) {
                if (out_summary.has_ambient_rig && out_summary.ambient_rig_id != b_rig) {
                    out_error = "boss_events.json conflicting top-level and hd2d_look_bundle.env_lighting.ambient_rig";
                    return false;
                }
                out_summary.has_ambient_rig = true;
                out_summary.ambient_rig_id = b_rig;
            }
            if (out_summary.has_environment &&
                (diff_f(out_summary.environment.ambient_r, b_env.ambient_r) ||
                 diff_f(out_summary.environment.ambient_g, b_env.ambient_g) ||
                 diff_f(out_summary.environment.ambient_b, b_env.ambient_b) ||
                 diff_f(out_summary.environment.ambient_intensity, b_env.ambient_intensity) ||
                 diff_f(out_summary.environment.flash_alpha, b_env.flash_alpha) ||
                 diff_f(out_summary.environment.vignette_boost, b_env.vignette_boost) ||
                 diff_f(out_summary.environment.desaturate, b_env.desaturate) ||
                 diff_f(out_summary.environment.chromatic_pulse, b_env.chromatic_pulse) ||
                 diff_f(out_summary.environment.contrast_boost, b_env.contrast_boost))) {
                out_error = "boss_events.json conflicting top-level and hd2d_look_bundle.env_lighting values";
                return false;
            }
            out_summary.has_environment = true;
            out_summary.environment = b_env;
        }
    }
    out_summary.has_look_bundle = true;
    if (const ClassicJsonValue* ct_val = val.find("camera_track")) {
        if (ct_val->type != ClassicJsonType::null_value) {
            RenderCameraTrackSpec b_ct{};
            bool b_has_seek = false;
            std::uint32_t b_seek = 0u;
            if (!parse_camera_track_json_value(
                    *ct_val, b_ct, b_has_seek, b_seek, out_error, "boss_events.json hd2d_look_bundle.camera_track")) {
                return false;
            }
            if (out_summary.has_camera_track &&
                (!camera_tracks_equal(out_summary.camera_track, b_ct) ||
                 out_summary.has_camera_track_seek != b_has_seek ||
                 out_summary.camera_track_seek_frame != b_seek)) {
                out_error = "boss_events.json conflicting top-level and hd2d_look_bundle.camera_track";
                return false;
            }
            out_summary.has_camera_track = true;
            out_summary.camera_track = b_ct;
            out_summary.has_camera_track_seek = b_has_seek;
            out_summary.camera_track_seek_frame = b_seek;
        }
    }
    return true;
}

inline bool parse_scene_lights(
    const ClassicJsonValue& val,
    BossEventPackSceneSummary& out_summary,
    std::string& out_error) {
    if (val.type != ClassicJsonType::array) {
        out_error = "boss_events.json lights must be an array";
        return false;
    }
    if (val.array_value.size() > kMaxSceneImportLights) {
        out_error = "boss_events.json lights exceeds kMaxSceneImportLights (24) limit";
        return false;
    }
    std::vector<BossEventPackSceneLight> staged;
    staged.reserve(val.array_value.size());
    std::size_t point_count = 0u;
    std::size_t spot_count = 0u;
    for (std::size_t idx = 0u; idx < val.array_value.size(); ++idx) {
        const ClassicJsonValue& obj = val.array_value[idx];
        if (obj.type != ClassicJsonType::object) {
            out_error = "boss_events.json lights entry must be an object";
            return false;
        }
        for (const auto& kv : obj.object_value) {
            if (kv.first != "kind" &&
                kv.first != "entity_id" &&
                kv.first != "x" &&
                kv.first != "y" &&
                kv.first != "offset_x" &&
                kv.first != "offset_y" &&
                kv.first != "r" &&
                kv.first != "g" &&
                kv.first != "b" &&
                kv.first != "intensity" &&
                kv.first != "radius" &&
                kv.first != "range" &&
                kv.first != "direction_rad" &&
                kv.first != "cone_half_angle_rad" &&
                kv.first != "softness" &&
                kv.first != "active" &&
                kv.first != "attached_player_id") {
                out_error = "Unknown field in boss_events.json lights: " + kv.first;
                return false;
            }
        }
        BossEventPackSceneLight light{};
        light.entity_id = kDynamicFxEntityBase + static_cast<EntityId>(idx);
        if (const ClassicJsonValue* kv_kind = obj.find("kind")) {
            if (kv_kind->type != ClassicJsonType::string ||
                (kv_kind->string_value != "point" && kv_kind->string_value != "spot")) {
                out_error = "boss_events.json lights kind must be 'point' or 'spot'";
                return false;
            }
            light.is_spot = (kv_kind->string_value == "spot");
        }
        if (light.is_spot) {
            light.range_or_radius = 160.0f;
            ++spot_count;
            if (spot_count > 16u) {
                out_error = "boss_events.json spot lights exceed 16 limit";
                return false;
            }
        } else {
            light.range_or_radius = 48.0f;
            light.g = 0.90f;
            light.b = 0.70f;
            ++point_count;
            if (point_count > 16u) {
                out_error = "boss_events.json point lights exceed 16 limit";
                return false;
            }
        }
        if (const ClassicJsonValue* eid = obj.find("entity_id")) {
            if (eid->type != ClassicJsonType::number || !eid->is_integer ||
                eid->int_value < 1 || eid->int_value > 0x7FFFFFFFLL) {
                out_error = "boss_events.json lights entity_id must be integer 1..0x7FFFFFFF";
                return false;
            }
            light.entity_id = static_cast<EntityId>(eid->int_value);
        }
        if (!read_scene_float_opt(obj, "x", -4096.0f, 4096.0f, light.x, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "y", -4096.0f, 4096.0f, light.y, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "offset_x", -512.0f, 512.0f, light.offset_x, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "offset_y", -512.0f, 512.0f, light.offset_y, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "r", 0.0f, 4.0f, light.r, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "g", 0.0f, 4.0f, light.g, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "b", 0.0f, 4.0f, light.b, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "intensity", 0.0f, 8.0f, light.intensity, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "direction_rad", -6.2831853f, 6.2831853f, light.direction_rad, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "cone_half_angle_rad", 0.02f, 1.55f, light.cone_half_angle_rad, out_error, "boss_events.json lights") ||
            !read_scene_float_opt(obj, "softness", 0.0f, 1.0f, light.softness, out_error, "boss_events.json lights")) {
            return false;
        }
        if (obj.find("radius") != nullptr &&
            !read_scene_float_opt(obj, "radius", 1.0f, 1024.0f, light.range_or_radius, out_error, "boss_events.json lights")) {
            return false;
        }
        if (obj.find("range") != nullptr &&
            !read_scene_float_opt(obj, "range", 1.0f, 2048.0f, light.range_or_radius, out_error, "boss_events.json lights")) {
            return false;
        }
        if (const ClassicJsonValue* act_val = obj.find("active")) {
            if (act_val->type != ClassicJsonType::boolean) {
                out_error = "boss_events.json lights active must be a boolean";
                return false;
            }
            light.active = act_val->bool_value;
        }
        if (const ClassicJsonValue* pid_val = obj.find("attached_player_id")) {
            if (pid_val->type != ClassicJsonType::number || !pid_val->is_integer ||
                !((pid_val->int_value >= 0 && pid_val->int_value <= 21) ||
                  pid_val->int_value == static_cast<std::int64_t>(kUnboundAttachedPlayerId))) {
                out_error = "boss_events.json lights attached_player_id must be 0..21 or 255";
                return false;
            }
            light.attached_player_id = static_cast<std::uint8_t>(pid_val->int_value);
        }
        staged.push_back(light);
    }
    out_summary.has_lights = true;
    out_summary.lights = std::move(staged);
    return true;
}

inline bool parse_scene_custom_shader(
    const ClassicJsonValue& val,
    BossEventPackSceneSummary& out_summary,
    std::string& out_error) {
    if (val.type != ClassicJsonType::object) {
        out_error = "boss_events.json custom_shader must be an object";
        return false;
    }
    for (const auto& kv : val.object_value) {
        if (kv.first != "active" &&
            kv.first != "source" &&
            kv.first != "path" &&
            kv.first != "shader_name") {
            out_error = "Unknown field in boss_events.json custom_shader: " + kv.first;
            return false;
        }
    }
    bool active = true;
    if (const ClassicJsonValue* act = val.find("active")) {
        if (act->type != ClassicJsonType::boolean) {
            out_error = "boss_events.json custom_shader active must be a boolean";
            return false;
        }
        active = act->bool_value;
    }
    std::string path;
    if (const ClassicJsonValue* p = val.find("path")) {
        if (p->type != ClassicJsonType::string ||
            p->string_value.empty() ||
            p->string_value.size() > 512u ||
            contains_scene_control_chars(p->string_value) ||
            has_scene_parent_traversal(p->string_value)) {
            out_error = "boss_events.json custom_shader invalid path";
            return false;
        }
        path = p->string_value;
    }
    std::string shader_name;
    if (const ClassicJsonValue* nm = val.find("shader_name")) {
        if (nm->type != ClassicJsonType::string ||
            nm->string_value.empty() ||
            nm->string_value.size() > 128u ||
            contains_scene_control_chars(nm->string_value)) {
            out_error = "boss_events.json custom_shader invalid shader_name";
            return false;
        }
        shader_name = nm->string_value;
    }
    std::string source;
    if (const ClassicJsonValue* src = val.find("source")) {
        if (src->type != ClassicJsonType::string ||
            src->string_value.empty() ||
            src->string_value.size() > 65536u) {
            out_error = "boss_events.json custom_shader source must be string of 1..65536 bytes";
            return false;
        }
        source = src->string_value;
    }
    if (active && source.empty() && path.empty() && shader_name.empty()) {
        out_error = "boss_events.json active custom_shader requires source, path, or shader_name";
        return false;
    }
    out_summary.has_custom_shader = true;
    out_summary.custom_shader_active = active;
    out_summary.custom_shader_path = std::move(path);
    out_summary.custom_shader_name = std::move(shader_name);
    out_summary.custom_shader_source = std::move(source);
    return true;
}

inline bool parse_trigger_morph_and_rig_fields(
    const ClassicJsonValue& obj,
    bool& out_has_rig,
    AmbientLightRigPresetId& out_rig,
    std::uint16_t& out_morph_frames,
    std::uint16_t& out_hd2d_morph_frames,
    bool& out_has_uniforms,
    ShaderUniformTuning& out_uniforms,
    bool& out_has_hd2d_camera,
    RenderPerspectiveCameraSpec& out_hd2d_camera,
    bool& out_has_hd2d_preset,
    Hd2dCameraPresetId& out_hd2d_preset,
    bool& out_has_sprite_rim,
    PackedSpriteRimSpec& out_sprite_rim,
    std::string& out_error,
    const char* context) {
    if (const ClassicJsonValue* ar = obj.find("ambient_rig")) {
        if (ar->type != ClassicJsonType::null_value) {
            if (ar->type != ClassicJsonType::string ||
                !parse_ambient_light_rig_preset(ar->string_value, out_rig)) {
                out_error = std::string(context) + " invalid ambient_rig preset";
                return false;
            }
            out_has_rig = true;
        }
    }
    if (const ClassicJsonValue* mf = obj.find("morph_frames")) {
        if (!parse_morph_frames_u16(*mf, out_morph_frames, out_error, context, "morph_frames")) {
            return false;
        }
    }
    bool has_top_hd2d_mf = false;
    std::uint16_t top_hd2d_mf = 0u;
    if (const ClassicJsonValue* hmf = obj.find("hd2d_morph_frames")) {
        if (!parse_morph_frames_u16(*hmf, top_hd2d_mf, out_error, context, "hd2d_morph_frames")) {
            return false;
        }
        out_hd2d_morph_frames = top_hd2d_mf;
        has_top_hd2d_mf = true;
    }
    if (const ClassicJsonValue* su = obj.find("shader_uniforms")) {
        if (su->type != ClassicJsonType::null_value) {
            if (su->type != ClassicJsonType::object) {
                out_error = std::string(context) + " shader_uniforms must be an object";
                return false;
            }
            bool any_key = false;
            for (const auto& kv : su->object_value) {
                if (kv.first != "bloom_boost" &&
                    kv.first != "vignette_strength" &&
                    kv.first != "grade_warmth") {
                    out_error = std::string(context) + " unknown shader_uniforms field: " + kv.first;
                    return false;
                }
                if (kv.second.type != ClassicJsonType::number || !std::isfinite(kv.second.number_value)) {
                    out_error = std::string(context) + " shader_uniforms values must be finite numbers";
                    return false;
                }
                any_key = true;
            }
            if (!any_key) {
                out_error = std::string(context) + " shader_uniforms requires at least one uniform field";
                return false;
            }
            if (!read_scene_float_opt(*su, "bloom_boost", 0.0f, 2.0f, out_uniforms.bloom_boost, out_error, context) ||
                !read_scene_float_opt(*su, "vignette_strength", 0.0f, 1.0f, out_uniforms.vignette_strength, out_error, context) ||
                !read_scene_float_opt(*su, "grade_warmth", -1.0f, 1.0f, out_uniforms.grade_warmth, out_error, context)) {
                return false;
            }
            out_has_uniforms = true;
        }
    }
    if (const ClassicJsonValue* hp = obj.find("hd2d_camera_preset")) {
        if (hp->type != ClassicJsonType::null_value) {
            if (hp->type != ClassicJsonType::string) {
                out_error = std::string(context) + " hd2d_camera_preset must be a preset string";
                return false;
            }
            Hd2dCameraPresetId parsed_p = Hd2dCameraPresetId::classic_flat;
            if (!parse_hd2d_camera_preset(hp->string_value, parsed_p)) {
                out_error = std::string(context) + " unknown hd2d_camera_preset: " + hp->string_value;
                return false;
            }
            out_has_hd2d_preset = true;
            out_hd2d_preset = parsed_p;
            out_hd2d_camera = make_hd2d_camera_preset(parsed_p);
            out_has_hd2d_camera = true;
        }
    }
    if (const ClassicJsonValue* hd2d = obj.find("hd2d_camera")) {
        if (hd2d->type != ClassicJsonType::null_value) {
            std::uint16_t nested_mf = 0u;
            bool has_nested_mf = false;
            Hd2dCameraPresetId nested_preset = Hd2dCameraPresetId::classic_flat;
            bool has_nested_preset = false;
            if (!parse_hd2d_camera_object(
                    *hd2d,
                    out_hd2d_camera,
                    out_error,
                    context,
                    &nested_mf,
                    &has_nested_mf,
                    &nested_preset,
                    &has_nested_preset,
                    out_has_hd2d_preset ? &out_hd2d_camera : nullptr)) {
                return false;
            }
            if (has_nested_preset) {
                if (out_has_hd2d_preset && out_hd2d_preset != nested_preset) {
                    out_error = std::string(context) +
                        " conflicting hd2d_camera_preset and hd2d_camera.preset values";
                    return false;
                }
                out_has_hd2d_preset = true;
                out_hd2d_preset = nested_preset;
            }
            if (has_nested_mf) {
                if (has_top_hd2d_mf && top_hd2d_mf != nested_mf) {
                    out_error = std::string(context) +
                        " conflicting hd2d_morph_frames and hd2d_camera.morph_frames values";
                    return false;
                }
                out_hd2d_morph_frames = nested_mf;
            }
            out_has_hd2d_camera = true;
        }
    }
    if (const ClassicJsonValue* rim_val = obj.find("sprite_rim")) {
        if (rim_val->type != ClassicJsonType::null_value) {
            RenderSpriteRimSpec parsed_rim{};
            std::uint16_t rim_mf = 0u;
            bool has_rim_mf = false;
            if (!parse_sprite_rim_object(
                    *rim_val, parsed_rim, out_error, context, &rim_mf, &has_rim_mf)) {
                return false;
            }
            if (has_rim_mf) {
                if ((has_top_hd2d_mf || out_hd2d_morph_frames > 0u) &&
                    out_hd2d_morph_frames != rim_mf) {
                    out_error = std::string(context) +
                        " conflicting hd2d_morph_frames and sprite_rim.morph_frames values";
                    return false;
                }
                out_hd2d_morph_frames = rim_mf;
            }
            out_has_sprite_rim = true;
            out_sprite_rim = pack_sprite_rim(parsed_rim);
        }
    }
    return true;
}

inline bool parse_rule_camera_track_fields(
    const ClassicJsonValue& obj,
    BossEventRule& out_rule,
    std::string& out_error) {
    bool has_beat = false;
    Hd2dCameraTrackBeatId beat_id = Hd2dCameraTrackBeatId::none;
    if (const ClassicJsonValue* ctb = obj.find("camera_track_beat")) {
        if (ctb->type != ClassicJsonType::null_value) {
            if (ctb->type != ClassicJsonType::string ||
                !parse_hd2d_camera_track_beat(ctb->string_value, beat_id) ||
                beat_id == Hd2dCameraTrackBeatId::none) {
                out_error =
                    "boss_events.json rule camera_track_beat must be "
                    "kickoff_sweep|shot_dramatic_push|goal_orbit_celebration|halftime_crane";
                return false;
            }
            has_beat = true;
        }
    }

    bool has_loop = false;
    bool loop_val = false;
    if (const ClassicJsonValue* ctl = obj.find("camera_track_loop")) {
        if (ctl->type != ClassicJsonType::boolean) {
            out_error = "boss_events.json rule camera_track_loop must be boolean";
            return false;
        }
        has_loop = true;
        loop_val = ctl->bool_value;
    }

    bool has_blend = false;
    std::uint16_t blend_val = 0u;
    if (const ClassicJsonValue* ctbl = obj.find("camera_track_blend_frames")) {
        if (!parse_morph_frames_u16(*ctbl, blend_val, out_error, "boss_events.json rule", "camera_track_blend_frames")) {
            return false;
        }
        has_blend = true;
    }
    if (const ClassicJsonValue* ctmf = obj.find("camera_track_morph_frames")) {
        std::uint16_t mf_val = 0u;
        if (!parse_morph_frames_u16(*ctmf, mf_val, out_error, "boss_events.json rule", "camera_track_morph_frames")) {
            return false;
        }
        if (has_blend && blend_val != mf_val) {
            out_error = "boss_events.json rule conflicting camera_track_blend_frames and camera_track_morph_frames";
            return false;
        }
        has_blend = true;
        blend_val = mf_val;
    }

    bool has_prio = false;
    std::int16_t prio_val = 0;
    if (const ClassicJsonValue* ctp = obj.find("camera_track_priority")) {
        if (ctp->type != ClassicJsonType::number || !ctp->is_integer ||
            ctp->int_value < -1000 || ctp->int_value > 1000) {
            out_error = "boss_events.json rule camera_track_priority must be integer in -1000..1000";
            return false;
        }
        has_prio = true;
        prio_val = static_cast<std::int16_t>(ctp->int_value);
    }

    if (const ClassicJsonValue* cto = obj.find("camera_track")) {
        if (cto->type != ClassicJsonType::null_value) {
            if (cto->type == ClassicJsonType::string) {
                Hd2dCameraTrackBeatId nested_beat = Hd2dCameraTrackBeatId::none;
                if (!parse_hd2d_camera_track_beat(cto->string_value, nested_beat) ||
                    nested_beat == Hd2dCameraTrackBeatId::none) {
                    out_error =
                        "boss_events.json rule camera_track string must be "
                        "kickoff_sweep|shot_dramatic_push|goal_orbit_celebration|halftime_crane";
                    return false;
                }
                if (has_beat && beat_id != nested_beat) {
                    out_error = "boss_events.json rule conflicting camera_track_beat and camera_track";
                    return false;
                }
                has_beat = true;
                beat_id = nested_beat;
            } else if (cto->type == ClassicJsonType::object && !cto->object_value.empty()) {
                for (const auto& kv : cto->object_value) {
                    if (kv.first != "beat" &&
                        kv.first != "loop" &&
                        kv.first != "blend_frames" &&
                        kv.first != "morph_frames" &&
                        kv.first != "priority") {
                        out_error = "Unknown field in boss_events.json rule camera_track: " + kv.first;
                        return false;
                    }
                }
                const ClassicJsonValue* nbv = cto->find("beat");
                if (nbv == nullptr || nbv->type != ClassicJsonType::string) {
                    out_error = "boss_events.json rule camera_track requires 'beat' string";
                    return false;
                }
                Hd2dCameraTrackBeatId nested_beat = Hd2dCameraTrackBeatId::none;
                if (!parse_hd2d_camera_track_beat(nbv->string_value, nested_beat) ||
                    nested_beat == Hd2dCameraTrackBeatId::none) {
                    out_error =
                        "boss_events.json rule camera_track.beat must be "
                        "kickoff_sweep|shot_dramatic_push|goal_orbit_celebration|halftime_crane";
                    return false;
                }
                if (has_beat && beat_id != nested_beat) {
                    out_error = "boss_events.json rule conflicting camera_track_beat and camera_track.beat";
                    return false;
                }
                has_beat = true;
                beat_id = nested_beat;

                if (const ClassicJsonValue* nlv = cto->find("loop")) {
                    if (nlv->type != ClassicJsonType::boolean) {
                        out_error = "boss_events.json rule camera_track.loop must be boolean";
                        return false;
                    }
                    if (has_loop && loop_val != nlv->bool_value) {
                        out_error = "boss_events.json rule conflicting camera_track_loop and camera_track.loop";
                        return false;
                    }
                    has_loop = true;
                    loop_val = nlv->bool_value;
                }
                std::uint16_t n_blend = 0u;
                bool has_n_blend = false;
                if (const ClassicJsonValue* nb_val = cto->find("blend_frames")) {
                    if (!parse_morph_frames_u16(*nb_val, n_blend, out_error, "boss_events.json rule", "camera_track.blend_frames")) {
                        return false;
                    }
                    has_n_blend = true;
                }
                if (const ClassicJsonValue* nm_val = cto->find("morph_frames")) {
                    std::uint16_t m_val = 0u;
                    if (!parse_morph_frames_u16(*nm_val, m_val, out_error, "boss_events.json rule", "camera_track.morph_frames")) {
                        return false;
                    }
                    if (has_n_blend && n_blend != m_val) {
                        out_error = "boss_events.json rule conflicting camera_track.blend_frames and camera_track.morph_frames";
                        return false;
                    }
                    has_n_blend = true;
                    n_blend = m_val;
                }
                if (has_n_blend) {
                    if (has_blend && blend_val != n_blend) {
                        out_error = "boss_events.json rule conflicting camera_track_blend_frames and camera_track.blend_frames";
                        return false;
                    }
                    has_blend = true;
                    blend_val = n_blend;
                }
                if (const ClassicJsonValue* npv = cto->find("priority")) {
                    if (npv->type != ClassicJsonType::number || !npv->is_integer ||
                        npv->int_value < -1000 || npv->int_value > 1000) {
                        out_error = "boss_events.json rule camera_track.priority must be integer in -1000..1000";
                        return false;
                    }
                    const std::int16_t np = static_cast<std::int16_t>(npv->int_value);
                    if (has_prio && prio_val != np) {
                        out_error = "boss_events.json rule conflicting camera_track_priority and camera_track.priority";
                        return false;
                    }
                    has_prio = true;
                    prio_val = np;
                }
            } else {
                out_error = "boss_events.json rule camera_track must be beat string or non-empty object";
                return false;
            }
        }
    }

    if (!has_beat && (has_loop || has_blend || has_prio)) {
        out_error =
            "boss_events.json rule camera_track_loop/blend_frames/priority require camera_track_beat";
        return false;
    }

    out_rule.has_camera_track_beat = has_beat;
    out_rule.camera_track_beat = beat_id;
    out_rule.camera_track_loop = loop_val;
    out_rule.camera_track_blend_frames = blend_val;
    out_rule.has_camera_track_priority = has_prio;
    out_rule.camera_track_priority = prio_val;
    return true;
}

} // namespace scene_detail

// Atomically parses and validates a boss_events.json manifest into a fixed-capacity
// array/dispatcher (max kMaxBossEventRules = 16), optional lighting_schedule (<= 8),
// optional particle_emitters (<= 8), optional pitch_zones (<= 8), and optional
// weather/environment summary. Leaves outputs unmodified on error.
inline bool parse_boss_event_rules_json(
    std::string_view json_text,
    std::array<BossEventRule, kMaxBossEventRules>& out_rules,
    std::size_t& out_count,
    LightingSchedule* out_schedule,
    ParticleEmitterProfileTable* out_emitters,
    PitchTriggerZoneTable* out_zones,
    BossEventPackSceneSummary* out_summary,
    std::string& out_error) {
    const ClassicJsonParseResult parsed = parse_classic_json(json_text);
    if (!parsed.ok || parsed.root.type != ClassicJsonType::object) {
        out_error = parsed.error.empty()
            ? "boss_events.json root must be a JSON object"
            : ("boss_events.json parse error: " + parsed.error);
        return false;
    }

    const ClassicJsonValue* ver_val = parsed.root.find("schema_version");
    if (ver_val == nullptr || ver_val->type != ClassicJsonType::number ||
        !ver_val->is_integer || ver_val->int_value != 1) {
        out_error = "boss_events.json schema_version must be integer 1";
        return false;
    }

    for (const auto& kv : parsed.root.object_value) {
        if (kv.first != "schema_version" &&
            kv.first != "rules" &&
            kv.first != "lighting_schedule" &&
            kv.first != "particle_emitters" &&
            kv.first != "pitch_zones" &&
            kv.first != "weather" &&
            kv.first != "environment" &&
            kv.first != "render_layers" &&
            kv.first != "camera_director" &&
            kv.first != "lights" &&
            kv.first != "custom_shader" &&
            kv.first != "shader_uniforms" &&
            kv.first != "ambient_rig" &&
            kv.first != "shader_morph" &&
            kv.first != "hd2d_camera" &&
            kv.first != "hd2d_camera_morph" &&
            kv.first != "hd2d_camera_preset" &&
            kv.first != "preset" &&
            kv.first != "look_bundle_name" &&
            kv.first != "dof_bloom" &&
            kv.first != "color_grade" &&
            kv.first != "atmosphere" &&
            kv.first != "sprite_rim" &&
            kv.first != "camera_track" &&
            kv.first != "hd2d_look_bundle") {
            out_error = "Unknown top-level key in boss_events.json: " + kv.first;
            return false;
        }
    }

    BossEventPackSceneSummary staged_summary{};
    if (const ClassicJsonValue* rl_val = parsed.root.find("render_layers")) {
        if (rl_val->type != ClassicJsonType::null_value &&
            !scene_detail::parse_scene_render_layers(*rl_val, staged_summary, out_error)) {
            return false;
        }
    }
    if (const ClassicJsonValue* cd_val = parsed.root.find("camera_director")) {
        if (cd_val->type != ClassicJsonType::null_value &&
            !scene_detail::parse_scene_camera_director(*cd_val, staged_summary, out_error)) {
            return false;
        }
    }
    if (const ClassicJsonValue* bn_val = parsed.root.find("look_bundle_name")) {
        if (bn_val->type != ClassicJsonType::null_value) {
            if (bn_val->type != ClassicJsonType::string ||
                bn_val->string_value.empty() ||
                bn_val->string_value.size() >= 48u ||
                scene_detail::contains_scene_control_chars(bn_val->string_value)) {
                out_error = "boss_events.json look_bundle_name must be printable string (1..47 chars)";
                return false;
            }
            staged_summary.has_look_bundle = true;
            staged_summary.look_bundle_name = bn_val->string_value;
            Hd2dLookBundlePresetId bn_id = Hd2dLookBundlePresetId::classic_flat;
            if (parse_hd2d_look_bundle_preset(bn_val->string_value, bn_id)) {
                const Hd2dLookDevBundlePreset b = make_hd2d_look_bundle_preset(bn_id);
                staged_summary.has_hd2d_camera = true;
                staged_summary.hd2d_camera = b.camera;
                staged_summary.has_hd2d_camera_preset = true;
                staged_summary.hd2d_camera_preset_custom =
                    !infer_hd2d_camera_preset(b.camera, staged_summary.hd2d_camera_preset);
                staged_summary.has_sprite_rim = true;
                staged_summary.sprite_rim = b.sprite_rim;
                staged_summary.has_dof_bloom = true;
                staged_summary.dof_bloom = b.dof_bloom;
                staged_summary.has_color_grade = true;
                staged_summary.color_grade = b.color_grade;
                staged_summary.has_atmosphere = true;
                staged_summary.atmosphere = b.atmosphere;
            }
        }
    }
    if (const ClassicJsonValue* pr_val = parsed.root.find("preset")) {
        if (pr_val->type != ClassicJsonType::null_value) {
            if (pr_val->type != ClassicJsonType::string) {
                out_error = "boss_events.json preset must be a preset string";
                return false;
            }
            Hd2dLookBundlePresetId bp_id = Hd2dLookBundlePresetId::classic_flat;
            Hd2dCameraPresetId cp_id = Hd2dCameraPresetId::classic_flat;
            if (parse_hd2d_look_bundle_preset(pr_val->string_value, bp_id)) {
                if (staged_summary.has_look_bundle &&
                    staged_summary.look_bundle_name != pr_val->string_value) {
                    out_error = "boss_events.json conflicting look_bundle_name and preset values";
                    return false;
                }
                const Hd2dLookDevBundlePreset b = make_hd2d_look_bundle_preset(bp_id);
                staged_summary.has_look_bundle = true;
                staged_summary.look_bundle_name = pr_val->string_value;
                staged_summary.has_hd2d_camera = true;
                staged_summary.hd2d_camera = b.camera;
                staged_summary.has_hd2d_camera_preset = true;
                staged_summary.hd2d_camera_preset_custom =
                    !infer_hd2d_camera_preset(b.camera, staged_summary.hd2d_camera_preset);
                staged_summary.has_sprite_rim = true;
                staged_summary.sprite_rim = b.sprite_rim;
                staged_summary.has_dof_bloom = true;
                staged_summary.dof_bloom = b.dof_bloom;
                staged_summary.has_color_grade = true;
                staged_summary.color_grade = b.color_grade;
                staged_summary.has_atmosphere = true;
                staged_summary.atmosphere = b.atmosphere;
            } else if (parse_hd2d_camera_preset(pr_val->string_value, cp_id)) {
                Hd2dLookBundlePresetId existing_bn = Hd2dLookBundlePresetId::classic_flat;
                if (staged_summary.has_look_bundle &&
                    parse_hd2d_look_bundle_preset(staged_summary.look_bundle_name, existing_bn) &&
                    existing_bn != Hd2dLookBundlePresetId::classic_flat) {
                    out_error = "boss_events.json conflicting look_bundle_name and camera preset";
                    return false;
                }
                staged_summary.has_hd2d_camera_preset = true;
                staged_summary.hd2d_camera_preset_custom = false;
                staged_summary.hd2d_camera_preset = cp_id;
                staged_summary.has_hd2d_camera = true;
                staged_summary.hd2d_camera = make_hd2d_camera_preset(cp_id);
            } else {
                out_error = "boss_events.json unknown preset: " + pr_val->string_value;
                return false;
            }
        }
    }
    if (const ClassicJsonValue* hp_val = parsed.root.find("hd2d_camera_preset")) {
        if (hp_val->type != ClassicJsonType::null_value) {
            if (hp_val->type != ClassicJsonType::string) {
                out_error = "boss_events.json hd2d_camera_preset must be a preset string";
                return false;
            }
            if (hp_val->string_value == "custom") {
                staged_summary.has_hd2d_camera_preset = true;
                staged_summary.hd2d_camera_preset_custom = true;
            } else {
                Hd2dCameraPresetId preset_id = Hd2dCameraPresetId::classic_flat;
                Hd2dLookBundlePresetId bundle_id = Hd2dLookBundlePresetId::classic_flat;
                if (parse_hd2d_camera_preset(hp_val->string_value, preset_id)) {
                    if (staged_summary.has_hd2d_camera_preset &&
                        !staged_summary.hd2d_camera_preset_custom &&
                        staged_summary.hd2d_camera_preset != preset_id) {
                        out_error = "boss_events.json conflicting preset and hd2d_camera_preset values";
                        return false;
                    }
                    staged_summary.has_hd2d_camera_preset = true;
                    staged_summary.hd2d_camera_preset_custom = false;
                    staged_summary.hd2d_camera_preset = preset_id;
                    staged_summary.has_hd2d_camera = true;
                    staged_summary.hd2d_camera = make_hd2d_camera_preset(preset_id);
                } else if (parse_hd2d_look_bundle_preset(hp_val->string_value, bundle_id)) {
                    if (staged_summary.has_look_bundle &&
                        staged_summary.look_bundle_name != hp_val->string_value) {
                        out_error = "boss_events.json conflicting look_bundle_name and hd2d_camera_preset";
                        return false;
                    }
                    const Hd2dLookDevBundlePreset b = make_hd2d_look_bundle_preset(bundle_id);
                    staged_summary.has_look_bundle = true;
                    staged_summary.look_bundle_name = hp_val->string_value;
                    staged_summary.has_hd2d_camera = true;
                    staged_summary.hd2d_camera = b.camera;
                    staged_summary.has_hd2d_camera_preset = true;
                    staged_summary.hd2d_camera_preset_custom =
                        !infer_hd2d_camera_preset(b.camera, staged_summary.hd2d_camera_preset);
                    staged_summary.has_sprite_rim = true;
                    staged_summary.sprite_rim = b.sprite_rim;
                    staged_summary.has_dof_bloom = true;
                    staged_summary.dof_bloom = b.dof_bloom;
                    staged_summary.has_color_grade = true;
                    staged_summary.color_grade = b.color_grade;
                    staged_summary.has_atmosphere = true;
                    staged_summary.atmosphere = b.atmosphere;
                } else {
                    out_error =
                        "boss_events.json unknown hd2d_camera_preset: " + hp_val->string_value;
                    return false;
                }
            }
        }
    }
    if (const ClassicJsonValue* hd2d_val = parsed.root.find("hd2d_camera")) {
        if (hd2d_val->type != ClassicJsonType::null_value &&
            !scene_detail::parse_scene_hd2d_camera(*hd2d_val, staged_summary, out_error)) {
            return false;
        }
    }
    if (const ClassicJsonValue* rim_val = parsed.root.find("sprite_rim")) {
        if (rim_val->type != ClassicJsonType::null_value) {
            RenderSpriteRimSpec rim = staged_summary.has_sprite_rim
                ? staged_summary.sprite_rim
                : RenderSpriteRimSpec{};
            std::uint16_t rim_mf = 0u;
            bool has_rim_mf = false;
            if (!scene_detail::parse_sprite_rim_object(
                    *rim_val, rim, out_error, "boss_events.json", &rim_mf, &has_rim_mf)) {
                return false;
            }
            if (has_rim_mf) {
                if (staged_summary.hd2d_camera_morph_frames > 0u &&
                    staged_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(rim_mf)) {
                    out_error = "boss_events.json conflicting hd2d_camera.morph_frames and sprite_rim.morph_frames values";
                    return false;
                }
                staged_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(rim_mf);
            }
            staged_summary.has_sprite_rim = true;
            staged_summary.sprite_rim = rim;
        }
    }
    if (const ClassicJsonValue* db_val = parsed.root.find("dof_bloom")) {
        if (db_val->type != ClassicJsonType::null_value) {
            RenderDofBloomSpec db = staged_summary.has_dof_bloom
                ? staged_summary.dof_bloom
                : RenderDofBloomSpec{};
            std::uint16_t db_mf = 0u;
            bool has_db_mf = false;
            if (!scene_detail::parse_dof_bloom_object(
                    *db_val, db, out_error, "boss_events.json", &db_mf, &has_db_mf)) {
                return false;
            }
            if (has_db_mf) {
                if (staged_summary.hd2d_camera_morph_frames > 0u &&
                    staged_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(db_mf)) {
                    out_error = "boss_events.json conflicting hd2d_camera.morph_frames and dof_bloom.morph_frames values";
                    return false;
                }
                staged_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(db_mf);
            }
            staged_summary.has_dof_bloom = true;
            staged_summary.dof_bloom = db;
        }
    }
    if (const ClassicJsonValue* cg_val = parsed.root.find("color_grade")) {
        if (cg_val->type != ClassicJsonType::null_value) {
            RenderColorGradeSpec cg = staged_summary.has_color_grade
                ? staged_summary.color_grade
                : RenderColorGradeSpec{};
            std::uint16_t cg_mf = 0u;
            bool has_cg_mf = false;
            if (!scene_detail::parse_color_grade_object(
                    *cg_val, cg, out_error, "boss_events.json", &cg_mf, &has_cg_mf)) {
                return false;
            }
            if (has_cg_mf) {
                if (staged_summary.hd2d_camera_morph_frames > 0u &&
                    staged_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(cg_mf)) {
                    out_error = "boss_events.json conflicting hd2d_camera.morph_frames and color_grade.morph_frames values";
                    return false;
                }
                staged_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(cg_mf);
            }
            staged_summary.has_color_grade = true;
            staged_summary.color_grade = cg;
        }
    }
    if (const ClassicJsonValue* at_val = parsed.root.find("atmosphere")) {
        if (at_val->type != ClassicJsonType::null_value) {
            RenderAtmosphereSpec at = staged_summary.has_atmosphere
                ? staged_summary.atmosphere
                : RenderAtmosphereSpec{};
            std::uint16_t at_mf = 0u;
            bool has_at_mf = false;
            if (!scene_detail::parse_atmosphere_object(
                    *at_val, at, out_error, "boss_events.json", &at_mf, &has_at_mf)) {
                return false;
            }
            if (has_at_mf) {
                if (staged_summary.hd2d_camera_morph_frames > 0u &&
                    staged_summary.hd2d_camera_morph_frames != static_cast<std::uint32_t>(at_mf)) {
                    out_error = "boss_events.json conflicting hd2d_camera.morph_frames and atmosphere.morph_frames values";
                    return false;
                }
                staged_summary.hd2d_camera_morph_frames = static_cast<std::uint32_t>(at_mf);
            }
            staged_summary.has_atmosphere = true;
            staged_summary.atmosphere = at;
        }
    }
    if (const ClassicJsonValue* ct_val = parsed.root.find("camera_track")) {
        if (ct_val->type != ClassicJsonType::null_value) {
            scene_detail::BossCameraTrackParseMeta ct_meta{};
            if (!scene_detail::parse_camera_track_json_value(
                    *ct_val,
                    staged_summary.camera_track,
                    staged_summary.has_camera_track_seek,
                    staged_summary.camera_track_seek_frame,
                    out_error,
                    "boss_events.json camera_track",
                    nullptr,
                    &ct_meta)) {
                return false;
            }
            staged_summary.has_camera_track = true;
            staged_summary.camera_track_triggered_by_boss = ct_meta.triggered_by_boss;
            staged_summary.camera_track_priority = ct_meta.priority;
            staged_summary.camera_track_blend_frames = ct_meta.blend_frames_total;
            staged_summary.camera_track_triggered_rule_id = ct_meta.triggered_rule_id;
        }
    }
    if (const ClassicJsonValue* l_val = parsed.root.find("lights")) {
        if (l_val->type != ClassicJsonType::null_value &&
            !scene_detail::parse_scene_lights(*l_val, staged_summary, out_error)) {
            return false;
        }
    }
    if (const ClassicJsonValue* cs_val = parsed.root.find("custom_shader")) {
        if (cs_val->type != ClassicJsonType::null_value &&
            !scene_detail::parse_scene_custom_shader(*cs_val, staged_summary, out_error)) {
            return false;
        }
    }
    if (const ClassicJsonValue* su_val = parsed.root.find("shader_uniforms")) {
        if (su_val->type != ClassicJsonType::null_value) {
            if (su_val->type != ClassicJsonType::object) {
                out_error = "boss_events.json shader_uniforms must be an object";
                return false;
            }
            for (const auto& kv : su_val->object_value) {
                if (kv.first != "bloom_boost" &&
                    kv.first != "vignette_strength" &&
                    kv.first != "grade_warmth" &&
                    kv.first != "morph_frames") {
                    out_error = "Unknown field in boss_events.json shader_uniforms: " + kv.first;
                    return false;
                }
                if (kv.second.type != ClassicJsonType::number || !std::isfinite(kv.second.number_value)) {
                    out_error = "boss_events.json shader_uniforms fields must be finite numbers";
                    return false;
                }
            }
            if (const ClassicJsonValue* mf = su_val->find("morph_frames")) {
                std::uint64_t mf_u64 = 0u;
                if (mf->is_unsigned_integer) {
                    mf_u64 = mf->uint_value;
                } else if (mf->is_integer && mf->int_value >= 0) {
                    mf_u64 = static_cast<std::uint64_t>(mf->int_value);
                } else {
                    out_error = "boss_events.json shader_uniforms morph_frames must be integer in 0..300";
                    return false;
                }
                if (mf_u64 > static_cast<std::uint64_t>(kMaxShaderUniformMorphFrames)) {
                    out_error = "boss_events.json shader_uniforms morph_frames out of range (0..300)";
                    return false;
                }
                staged_summary.shader_morph_frames = static_cast<std::uint32_t>(mf_u64);
            }
            auto read_su = [&](const char* key, float min_v, float max_v, float& dst) -> bool {
                const ClassicJsonValue* fv = su_val->find(key);
                if (fv == nullptr) {
                    return true;
                }
                if (fv->number_value < static_cast<double>(min_v) ||
                    fv->number_value > static_cast<double>(max_v)) {
                    out_error = std::string("boss_events.json shader_uniforms ") + key + " out of range";
                    return false;
                }
                dst = static_cast<float>(fv->number_value);
                return true;
            };
            if (!read_su("bloom_boost", 0.0f, 2.0f, staged_summary.shader_uniforms.bloom_boost) ||
                !read_su("vignette_strength", 0.0f, 1.0f, staged_summary.shader_uniforms.vignette_strength) ||
                !read_su("grade_warmth", -1.0f, 1.0f, staged_summary.shader_uniforms.grade_warmth)) {
                return false;
            }
            staged_summary.has_shader_uniforms = true;
        }
    }
    if (const ClassicJsonValue* ar_val = parsed.root.find("ambient_rig")) {
        if (ar_val->type != ClassicJsonType::null_value) {
            if (ar_val->type == ClassicJsonType::string) {
                if (!parse_ambient_light_rig_preset(ar_val->string_value, staged_summary.ambient_rig_id)) {
                    out_error = "boss_events.json unknown ambient_rig preset: " + ar_val->string_value;
                    return false;
                }
                staged_summary.has_ambient_rig = true;
            } else if (ar_val->type == ClassicJsonType::object) {
                for (const auto& kv : ar_val->object_value) {
                    if (kv.first != "id" &&
                        kv.first != "floodlight_count" &&
                        kv.first != "ambient_r" &&
                        kv.first != "ambient_g" &&
                        kv.first != "ambient_b" &&
                        kv.first != "ambient_intensity" &&
                        kv.first != "floodlight_scalar" &&
                        kv.first != "desaturate" &&
                        kv.first != "vignette_boost") {
                        out_error = "Unknown field in boss_events.json ambient_rig: " + kv.first;
                        return false;
                    }
                }
                const ClassicJsonValue* id_v = ar_val->find("id");
                if (id_v == nullptr || id_v->type != ClassicJsonType::string ||
                    !parse_ambient_light_rig_preset(id_v->string_value, staged_summary.ambient_rig_id)) {
                    out_error = "boss_events.json ambient_rig requires valid id preset string";
                    return false;
                }
                if (const ClassicJsonValue* fc = ar_val->find("floodlight_count")) {
                    if (fc->type != ClassicJsonType::number || !fc->is_integer ||
                        fc->int_value < 0 || fc->int_value > 4) {
                        out_error = "boss_events.json ambient_rig floodlight_count must be integer in 0..4";
                        return false;
                    }
                }
                float dummy_f = 0.0f;
                if (!scene_detail::read_scene_float_opt(*ar_val, "ambient_r", 0.0f, 4.0f, dummy_f, out_error, "boss_events.json ambient_rig") ||
                    !scene_detail::read_scene_float_opt(*ar_val, "ambient_g", 0.0f, 4.0f, dummy_f, out_error, "boss_events.json ambient_rig") ||
                    !scene_detail::read_scene_float_opt(*ar_val, "ambient_b", 0.0f, 4.0f, dummy_f, out_error, "boss_events.json ambient_rig") ||
                    !scene_detail::read_scene_float_opt(*ar_val, "ambient_intensity", 0.0f, 4.0f, dummy_f, out_error, "boss_events.json ambient_rig") ||
                    !scene_detail::read_scene_float_opt(*ar_val, "floodlight_scalar", 0.0f, 4.0f, dummy_f, out_error, "boss_events.json ambient_rig") ||
                    !scene_detail::read_scene_float_opt(*ar_val, "desaturate", 0.0f, 1.0f, dummy_f, out_error, "boss_events.json ambient_rig") ||
                    !scene_detail::read_scene_float_opt(*ar_val, "vignette_boost", 0.0f, 1.0f, dummy_f, out_error, "boss_events.json ambient_rig")) {
                    return false;
                }
                staged_summary.has_ambient_rig = true;
            } else {
                out_error = "boss_events.json ambient_rig must be preset string or object";
                return false;
            }
        }
    }
    if (const ClassicJsonValue* sm_val = parsed.root.find("shader_morph")) {
        if (sm_val->type != ClassicJsonType::null_value) {
            if (!scene_detail::parse_morph_summary_fields(
                    *sm_val,
                    staged_summary.shader_morph.active,
                    staged_summary.shader_morph.remaining_frames,
                    staged_summary.shader_morph.total_frames,
                    staged_summary.shader_morph.progress_pct,
                    out_error,
                    "shader_morph")) {
                return false;
            }
            staged_summary.has_shader_morph = true;
        }
    }
    if (const ClassicJsonValue* hm_val = parsed.root.find("hd2d_camera_morph")) {
        if (hm_val->type != ClassicJsonType::null_value) {
            if (!scene_detail::parse_morph_summary_fields(
                    *hm_val,
                    staged_summary.hd2d_camera_morph.active,
                    staged_summary.hd2d_camera_morph.remaining_frames,
                    staged_summary.hd2d_camera_morph.total_frames,
                    staged_summary.hd2d_camera_morph.progress_pct,
                    out_error,
                    "hd2d_camera_morph")) {
                return false;
            }
            staged_summary.has_hd2d_camera_morph = true;
        }
    }
    if (const ClassicJsonValue* w_val = parsed.root.find("weather")) {
        if (w_val->type != ClassicJsonType::null_value) {
            if (w_val->type != ClassicJsonType::object) {
                out_error = "boss_events.json weather must be an object";
                return false;
            }
            for (const auto& kv : w_val->object_value) {
                if (kv.first != "kind" && kv.first != "intensity") {
                    out_error = "Unknown field in boss_events.json weather: " + kv.first;
                    return false;
                }
            }
            const ClassicJsonValue* wk = w_val->find("kind");
            if (wk == nullptr || wk->type != ClassicJsonType::string ||
                !parse_stadium_weather_kind(wk->string_value, staged_summary.weather_kind)) {
                out_error = "boss_events.json weather requires valid kind string";
                return false;
            }
            staged_summary.weather_intensity = 1.0f;
            if (const ClassicJsonValue* wi = w_val->find("intensity")) {
                if (wi->type != ClassicJsonType::number ||
                    !std::isfinite(wi->number_value) ||
                    wi->number_value < 0.0 || wi->number_value > 1.0) {
                    out_error = "boss_events.json weather intensity must be number in 0.0..1.0";
                    return false;
                }
                staged_summary.weather_intensity = static_cast<float>(wi->number_value);
            }
            staged_summary.has_weather = true;
        }
    }

    if (const ClassicJsonValue* env_val = parsed.root.find("environment")) {
        if (env_val->type != ClassicJsonType::null_value) {
            EnvironmentLightingState env_st{};
            if (!scene_detail::parse_environment_lighting_fields(
                    *env_val, env_st, out_error, "boss_events.json environment", false)) {
                return false;
            }
            staged_summary.environment = env_st;
            staged_summary.has_environment = true;
        }
    }
    if (const ClassicJsonValue* bundle_val = parsed.root.find("hd2d_look_bundle")) {
        if (bundle_val->type != ClassicJsonType::null_value &&
            !scene_detail::parse_scene_hd2d_look_bundle(*bundle_val, staged_summary, out_error)) {
            return false;
        }
    }

    ParticleEmitterProfileTable staged_emitters{};
    if (const ClassicJsonValue* em_val = parsed.root.find("particle_emitters")) {
        if (em_val->type != ClassicJsonType::array) {
            out_error = "boss_events.json particle_emitters must be an array";
            return false;
        }
        if (em_val->array_value.size() > kMaxParticleEmitterProfiles) {
            out_error = "boss_events.json particle_emitters exceeds kMaxParticleEmitterProfiles (8) limit";
            return false;
        }
        for (std::size_t i = 0u; i < em_val->array_value.size(); ++i) {
            const ClassicJsonValue& obj = em_val->array_value[i];
            if (obj.type != ClassicJsonType::object) {
                out_error = "particle_emitters entry must be an object";
                return false;
            }
            for (const auto& kv : obj.object_value) {
                if (kv.first != "id" &&
                    kv.first != "emit_rate" &&
                    kv.first != "burst_count" &&
                    kv.first != "speed_min" &&
                    kv.first != "speed_max" &&
                    kv.first != "spread_half_angle_rad" &&
                    kv.first != "gravity" &&
                    kv.first != "lifetime_frames" &&
                    kv.first != "size_px" &&
                    kv.first != "color_start_rgba" &&
                    kv.first != "color_end_rgba" &&
                    kv.first != "additive") {
                    out_error = "Unknown field in particle_emitters entry: " + kv.first;
                    return false;
                }
            }

            ParticleEmitterProfile prof{};
            const ClassicJsonValue* id_val = obj.find("id");
            if (id_val == nullptr || id_val->type != ClassicJsonType::string ||
                id_val->string_value.empty() ||
                id_val->string_value.size() >= prof.id.size()) {
                out_error = "particle_emitters entry requires string id of 1..47 chars";
                return false;
            }
            if (staged_emitters.find_by_id(id_val->string_value) != nullptr) {
                out_error = "Duplicate particle_emitters id: " + id_val->string_value;
                return false;
            }
            std::memcpy(prof.id.data(), id_val->string_value.data(), id_val->string_value.size());
            prof.id[id_val->string_value.size()] = '\0';

            auto read_em_float = [&](const char* key, float min_v, float max_v, float& dst) -> bool {
                const ClassicJsonValue* fv = obj.find(key);
                if (fv == nullptr) {
                    return true;
                }
                if (fv->type != ClassicJsonType::number ||
                    !std::isfinite(fv->number_value) ||
                    fv->number_value < static_cast<double>(min_v) ||
                    fv->number_value > static_cast<double>(max_v)) {
                    out_error = std::string("particle_emitters invalid range for ") + key;
                    return false;
                }
                dst = static_cast<float>(fv->number_value);
                return true;
            };
            if (!read_em_float("emit_rate", 0.0f, 240.0f, prof.emit_rate) ||
                !read_em_float("speed_min", 0.0f, 400.0f, prof.speed_min) ||
                !read_em_float("speed_max", 0.0f, 500.0f, prof.speed_max) ||
                !read_em_float("spread_half_angle_rad", 0.0f, 3.14165f, prof.spread_half_angle_rad) ||
                !read_em_float("gravity", -400.0f, 400.0f, prof.gravity) ||
                !read_em_float("size_px", 1.0f, 16.0f, prof.size_px)) {
                return false;
            }
            if (prof.speed_max < prof.speed_min) {
                out_error = "particle_emitters speed_max must be >= speed_min";
                return false;
            }
            if (const ClassicJsonValue* bc_val = obj.find("burst_count")) {
                if (bc_val->type != ClassicJsonType::number || !bc_val->is_integer ||
                    bc_val->int_value < 0 || bc_val->int_value > 256) {
                    out_error = "particle_emitters burst_count must be integer in 0..256";
                    return false;
                }
                prof.burst_count = static_cast<std::uint32_t>(bc_val->int_value);
            }
            if (const ClassicJsonValue* lf_val = obj.find("lifetime_frames")) {
                if (lf_val->type != ClassicJsonType::number || !lf_val->is_integer ||
                    lf_val->int_value < 1 || lf_val->int_value > 600) {
                    out_error = "particle_emitters lifetime_frames must be integer in 1..600";
                    return false;
                }
                prof.lifetime_frames = static_cast<std::uint16_t>(lf_val->int_value);
            }
            if (!parse_emitter_rgba_value(obj.find("color_start_rgba"), prof.color_start_rgba) ||
                !parse_emitter_rgba_value(obj.find("color_end_rgba"), prof.color_end_rgba)) {
                out_error = "particle_emitters color_start_rgba/color_end_rgba must be #RRGGBBAA hex or u32";
                return false;
            }
            if (const ClassicJsonValue* add_val = obj.find("additive")) {
                if (add_val->type != ClassicJsonType::boolean) {
                    out_error = "particle_emitters additive must be a boolean";
                    return false;
                }
                prof.additive = add_val->bool_value;
            }
            staged_emitters.profiles[staged_emitters.count] = prof;
            ++staged_emitters.count;
        }
    }

    const ClassicJsonValue* rules_val = parsed.root.find("rules");
    if (rules_val == nullptr || rules_val->type != ClassicJsonType::array) {
        out_error = "boss_events.json missing 'rules' array";
        return false;
    }
    if (rules_val->array_value.size() > kMaxBossEventRules) {
        out_error = "boss_events.json exceeds kMaxBossEventRules (16) limit";
        return false;
    }

    std::array<BossEventRule, kMaxBossEventRules> staged{};
    std::size_t staged_count = 0u;
    for (std::size_t i = 0u; i < rules_val->array_value.size(); ++i) {
        const ClassicJsonValue& obj = rules_val->array_value[i];
        if (obj.type != ClassicJsonType::object) {
            out_error = "boss_events.json rule entry must be an object";
            return false;
        }
        for (const auto& kv : obj.object_value) {
            if (kv.first != "id" &&
                kv.first != "event_kind" &&
                kv.first != "min_intensity_x100" &&
                kv.first != "cooldown_frames" &&
                kv.first != "once_per_half" &&
                kv.first != "archetype" &&
                kv.first != "weather_override" &&
                kv.first != "camera_trauma_boost" &&
                kv.first != "min_clock" &&
                kv.first != "max_clock" &&
                kv.first != "min_score_diff" &&
                kv.first != "max_score_diff" &&
                kv.first != "required_zone" &&
                kv.first != "enabled" &&
                kv.first != "emitter_id" &&
                kv.first != "priority" &&
                kv.first != "ambient_rig" &&
                kv.first != "morph_frames" &&
                kv.first != "hd2d_morph_frames" &&
                kv.first != "shader_uniforms" &&
                kv.first != "hd2d_camera" &&
                kv.first != "hd2d_camera_preset" &&
                kv.first != "sprite_rim" &&
                kv.first != "camera_track_beat" &&
                kv.first != "camera_track_loop" &&
                kv.first != "camera_track_blend_frames" &&
                kv.first != "camera_track_morph_frames" &&
                kv.first != "camera_track_priority" &&
                kv.first != "camera_track") {
                out_error = "Unknown field in boss_events.json rule: " + kv.first;
                return false;
            }
        }

        BossEventRule r{};
        const ClassicJsonValue* ev_val = obj.find("event_kind");
        if (ev_val == nullptr || ev_val->type != ClassicJsonType::string ||
            !parse_boss_rule_event_kind(ev_val->string_value, r.event_kind)) {
            out_error = "boss_events.json rule missing or invalid 'event_kind'";
            return false;
        }

        const ClassicJsonValue* arch_val = obj.find("archetype");
        if (arch_val == nullptr || arch_val->type != ClassicJsonType::string ||
            !parse_boss_moment_archetype(arch_val->string_value, r.archetype)) {
            out_error = "boss_events.json rule missing or invalid 'archetype'";
            return false;
        }

        if (const ClassicJsonValue* mi_val = obj.find("min_intensity_x100")) {
            if (mi_val->type != ClassicJsonType::number || !mi_val->is_integer ||
                mi_val->int_value < 0 || mi_val->int_value > 500) {
                out_error = "boss_events.json min_intensity_x100 must be integer in 0..500";
                return false;
            }
            r.min_intensity_x100 = static_cast<std::uint16_t>(mi_val->int_value);
        }

        if (const ClassicJsonValue* cd_val = obj.find("cooldown_frames")) {
            if (cd_val->type != ClassicJsonType::number || !cd_val->is_integer ||
                cd_val->int_value < 0 || cd_val->int_value > 6000) {
                out_error = "boss_events.json cooldown_frames must be integer in 0..6000";
                return false;
            }
            r.cooldown_frames = static_cast<std::uint32_t>(cd_val->int_value);
        }

        if (const ClassicJsonValue* oph_val = obj.find("once_per_half")) {
            if (oph_val->type != ClassicJsonType::boolean) {
                out_error = "boss_events.json once_per_half must be a boolean";
                return false;
            }
            r.once_per_half = oph_val->bool_value;
        }

        if (const ClassicJsonValue* wo_val = obj.find("weather_override")) {
            if (wo_val->type != ClassicJsonType::string ||
                !parse_stadium_weather_kind(wo_val->string_value, r.weather_override)) {
                out_error = "boss_events.json invalid weather_override string";
                return false;
            }
        }

        if (const ClassicJsonValue* ctb_val = obj.find("camera_trauma_boost")) {
            if (ctb_val->type != ClassicJsonType::number ||
                ctb_val->number_value < 0.0 || ctb_val->number_value > 1.0) {
                out_error = "boss_events.json camera_trauma_boost must be number in 0.0..1.0";
                return false;
            }
            r.camera_trauma_boost = static_cast<float>(ctb_val->number_value);
        }

        if (const ClassicJsonValue* en_val = obj.find("enabled")) {
            if (en_val->type != ClassicJsonType::boolean) {
                out_error = "boss_events.json enabled must be a boolean";
                return false;
            }
            r.enabled = en_val->bool_value;
        }

        if (const ClassicJsonValue* id_val = obj.find("id")) {
            if (id_val->type != ClassicJsonType::string ||
                id_val->string_value.empty() ||
                id_val->string_value.size() >= r.id.size()) {
                out_error = "boss_events.json rule id must be a string of 1..47 chars";
                return false;
            }
            std::memcpy(r.id.data(), id_val->string_value.data(), id_val->string_value.size());
            r.id[id_val->string_value.size()] = '\0';
        }

        if (const ClassicJsonValue* min_clk_val = obj.find("min_clock")) {
            if (min_clk_val->type != ClassicJsonType::number || !min_clk_val->is_integer ||
                min_clk_val->int_value < -128 || min_clk_val->int_value > 255) {
                out_error = "boss_events.json rule min_clock must be integer in -128..255";
                return false;
            }
            r.min_clock = static_cast<std::int16_t>(min_clk_val->int_value);
        }

        if (const ClassicJsonValue* max_clk_val = obj.find("max_clock")) {
            if (max_clk_val->type != ClassicJsonType::number || !max_clk_val->is_integer ||
                max_clk_val->int_value < -128 || max_clk_val->int_value > 255) {
                out_error = "boss_events.json rule max_clock must be integer in -128..255";
                return false;
            }
            r.max_clock = static_cast<std::int16_t>(max_clk_val->int_value);
        }

        if (r.min_clock > r.max_clock) {
            out_error = "boss_events.json rule min_clock cannot exceed max_clock";
            return false;
        }

        if (const ClassicJsonValue* min_sd_val = obj.find("min_score_diff")) {
            if (min_sd_val->type != ClassicJsonType::number || !min_sd_val->is_integer ||
                min_sd_val->int_value < -99 || min_sd_val->int_value > 99) {
                out_error = "boss_events.json rule min_score_diff must be integer in -99..99";
                return false;
            }
            r.min_score_diff = static_cast<std::int8_t>(min_sd_val->int_value);
        }

        if (const ClassicJsonValue* max_sd_val = obj.find("max_score_diff")) {
            if (max_sd_val->type != ClassicJsonType::number || !max_sd_val->is_integer ||
                max_sd_val->int_value < -99 || max_sd_val->int_value > 99) {
                out_error = "boss_events.json rule max_score_diff must be integer in -99..99";
                return false;
            }
            r.max_score_diff = static_cast<std::int8_t>(max_sd_val->int_value);
        }

        if (r.min_score_diff > r.max_score_diff) {
            out_error = "boss_events.json rule min_score_diff cannot exceed max_score_diff";
            return false;
        }

        if (const ClassicJsonValue* rz_val = obj.find("required_zone")) {
            if (rz_val->type != ClassicJsonType::null_value) {
                if (rz_val->type != ClassicJsonType::string ||
                    rz_val->string_value.size() >= r.required_zone.size() ||
                    scene_detail::contains_scene_control_chars(rz_val->string_value)) {
                    out_error = "boss_events.json rule required_zone must be string of 0..31 printable chars";
                    return false;
                }
                if (!rz_val->string_value.empty()) {
                    std::memcpy(r.required_zone.data(), rz_val->string_value.data(), rz_val->string_value.size());
                    r.required_zone[rz_val->string_value.size()] = '\0';
                }
            }
        }

        if (const ClassicJsonValue* eid_val = obj.find("emitter_id")) {
            if (eid_val->type != ClassicJsonType::string ||
                eid_val->string_value.empty() ||
                eid_val->string_value.size() >= r.emitter_id.size()) {
                out_error = "boss_events.json rule emitter_id must be a string of 1..47 chars";
                return false;
            }
            if (staged_emitters.find_by_id(eid_val->string_value) == nullptr) {
                out_error = "boss_events.json rule references unknown emitter_id: " + eid_val->string_value;
                return false;
            }
            std::memcpy(r.emitter_id.data(), eid_val->string_value.data(), eid_val->string_value.size());
            r.emitter_id[eid_val->string_value.size()] = '\0';
        }

        if (const ClassicJsonValue* prio_val = obj.find("priority")) {
            if (prio_val->type != ClassicJsonType::number || !prio_val->is_integer ||
                prio_val->int_value < -1000 || prio_val->int_value > 1000) {
                out_error = "boss_events.json rule priority must be integer in -1000..1000";
                return false;
            }
            r.priority = static_cast<std::int16_t>(prio_val->int_value);
        }

        if (!scene_detail::parse_trigger_morph_and_rig_fields(
                obj,
                r.has_ambient_rig,
                r.ambient_rig_override,
                r.morph_frames,
                r.hd2d_morph_frames,
                r.has_shader_uniforms,
                r.shader_uniforms,
                r.has_hd2d_camera,
                r.hd2d_camera,
                r.has_hd2d_preset,
                r.hd2d_camera_preset,
                r.has_sprite_rim,
                r.sprite_rim,
                out_error,
                "boss_events.json rule")) {
            return false;
        }
        if (!scene_detail::parse_rule_camera_track_fields(obj, r, out_error)) {
            return false;
        }

        staged[staged_count] = r;
        ++staged_count;
    }

    LightingSchedule staged_schedule{};
    if (const ClassicJsonValue* sched_val = parsed.root.find("lighting_schedule")) {
        if (sched_val->type != ClassicJsonType::array) {
            out_error = "boss_events.json lighting_schedule must be an array";
            return false;
        }
        if (sched_val->array_value.size() > kMaxLightingKeyframes) {
            out_error = "boss_events.json lighting_schedule exceeds kMaxLightingKeyframes (8) limit";
            return false;
        }
        int prev_pct = -1;
        for (std::size_t k = 0u; k < sched_val->array_value.size(); ++k) {
            const ClassicJsonValue& obj = sched_val->array_value[k];
            if (obj.type != ClassicJsonType::object) {
                out_error = "boss_events.json lighting_schedule entry must be an object";
                return false;
            }
            for (const auto& kv : obj.object_value) {
                if (kv.first != "progress_pct" &&
                    kv.first != "ambient_r" &&
                    kv.first != "ambient_g" &&
                    kv.first != "ambient_b" &&
                    kv.first != "ambient_intensity" &&
                    kv.first != "floodlight_scalar" &&
                    kv.first != "weather_tint_weight") {
                    out_error = "Unknown field in boss_events.json lighting_schedule: " + kv.first;
                    return false;
                }
            }
            LightingKeyframe kf{};
            const ClassicJsonValue* pct_val = obj.find("progress_pct");
            if (pct_val == nullptr || pct_val->type != ClassicJsonType::number ||
                !pct_val->is_integer || pct_val->int_value < 0 || pct_val->int_value > 100) {
                out_error = "lighting_schedule progress_pct must be integer in 0..100";
                return false;
            }
            if (pct_val->int_value < prev_pct) {
                out_error = "lighting_schedule progress_pct values must be non-decreasing";
                return false;
            }
            prev_pct = static_cast<int>(pct_val->int_value);
            kf.progress_pct = static_cast<std::uint8_t>(pct_val->int_value);

            auto read_kf_float = [&](const char* key, float min_v, float max_v, float& dst) -> bool {
                const ClassicJsonValue* fv = obj.find(key);
                if (fv == nullptr) {
                    return true;
                }
                if (fv->type != ClassicJsonType::number ||
                    !std::isfinite(fv->number_value) ||
                    fv->number_value < static_cast<double>(min_v) ||
                    fv->number_value > static_cast<double>(max_v)) {
                    out_error = std::string("lighting_schedule invalid field range: ") + key;
                    return false;
                }
                dst = static_cast<float>(fv->number_value);
                return true;
            };
            if (!read_kf_float("ambient_r", 0.0f, 4.0f, kf.ambient_r) ||
                !read_kf_float("ambient_g", 0.0f, 4.0f, kf.ambient_g) ||
                !read_kf_float("ambient_b", 0.0f, 4.0f, kf.ambient_b) ||
                !read_kf_float("ambient_intensity", 0.0f, 4.0f, kf.ambient_intensity) ||
                !read_kf_float("floodlight_scalar", 0.0f, 4.0f, kf.floodlight_scalar) ||
                !read_kf_float("weather_tint_weight", 0.0f, 1.0f, kf.weather_tint_weight)) {
                return false;
            }
            staged_schedule.keyframes[staged_schedule.count] = kf;
            ++staged_schedule.count;
        }
        staged_schedule.enabled = staged_schedule.count > 0u;
    }

    PitchTriggerZoneTable staged_zones{};
    if (const ClassicJsonValue* pz_val = parsed.root.find("pitch_zones")) {
        if (pz_val->type != ClassicJsonType::array) {
            out_error = "boss_events.json pitch_zones must be an array";
            return false;
        }
        if (pz_val->array_value.size() > kMaxPitchTriggerZones) {
            out_error = "boss_events.json pitch_zones exceeds kMaxPitchTriggerZones (8) limit";
            return false;
        }
        for (std::size_t zi = 0u; zi < pz_val->array_value.size(); ++zi) {
            const ClassicJsonValue& obj = pz_val->array_value[zi];
            if (obj.type != ClassicJsonType::object) {
                out_error = "boss_events.json pitch_zones entry must be an object";
                return false;
            }
            for (const auto& kv : obj.object_value) {
                if (kv.first != "id" &&
                    kv.first != "min_x" &&
                    kv.first != "max_x" &&
                    kv.first != "min_y" &&
                    kv.first != "max_y" &&
                    kv.first != "require_possession" &&
                    kv.first != "cooldown_frames" &&
                    kv.first != "archetype" &&
                    kv.first != "emitter_id" &&
                    kv.first != "enabled" &&
                    kv.first != "priority" &&
                    kv.first != "ambient_rig" &&
                    kv.first != "morph_frames" &&
                    kv.first != "hd2d_morph_frames" &&
                    kv.first != "shader_uniforms" &&
                    kv.first != "hd2d_camera" &&
                    kv.first != "hd2d_camera_preset" &&
                    kv.first != "sprite_rim") {
                    out_error = "Unknown field in boss_events.json pitch_zones: " + kv.first;
                    return false;
                }
            }

            PitchTriggerZone z{};
            const ClassicJsonValue* id_val = obj.find("id");
            if (id_val == nullptr || id_val->type != ClassicJsonType::string ||
                id_val->string_value.empty() ||
                id_val->string_value.size() >= z.id.size()) {
                out_error = "pitch_zones entry requires string id of 1..47 chars";
                return false;
            }
            for (const unsigned char ch : id_val->string_value) {
                if (ch < 0x20u) {
                    out_error = "pitch_zones id contains control characters";
                    return false;
                }
            }
            if (staged_zones.find_by_id(id_val->string_value) != nullptr) {
                out_error = "Duplicate pitch_zones id: " + id_val->string_value;
                return false;
            }
            std::memcpy(z.id.data(), id_val->string_value.data(), id_val->string_value.size());
            z.id[id_val->string_value.size()] = '\0';

            auto read_coord = [&](const char* key, std::uint8_t& dst) -> bool {
                const ClassicJsonValue* cv = obj.find(key);
                if (cv == nullptr || cv->type != ClassicJsonType::number ||
                    !cv->is_integer || cv->int_value < 0 || cv->int_value > 255) {
                    out_error = std::string("pitch_zones requires integer 0..255 for ") + key;
                    return false;
                }
                dst = static_cast<std::uint8_t>(cv->int_value);
                return true;
            };
            if (!read_coord("min_x", z.min_x) ||
                !read_coord("max_x", z.max_x) ||
                !read_coord("min_y", z.min_y) ||
                !read_coord("max_y", z.max_y)) {
                return false;
            }
            if (z.min_x > z.max_x || z.min_y > z.max_y) {
                out_error = "pitch_zones requires min_x <= max_x and min_y <= max_y";
                return false;
            }

            const ClassicJsonValue* arch_val = obj.find("archetype");
            if (arch_val == nullptr || arch_val->type != ClassicJsonType::string ||
                !parse_boss_moment_archetype(arch_val->string_value, z.archetype)) {
                out_error = "pitch_zones entry missing or invalid 'archetype'";
                return false;
            }

            if (const ClassicJsonValue* rp_val = obj.find("require_possession")) {
                if (rp_val->type != ClassicJsonType::boolean) {
                    out_error = "pitch_zones require_possession must be a boolean";
                    return false;
                }
                z.require_possession = rp_val->bool_value;
            }

            if (const ClassicJsonValue* cd_val = obj.find("cooldown_frames")) {
                if (cd_val->type != ClassicJsonType::number || !cd_val->is_integer ||
                    cd_val->int_value < 0 || cd_val->int_value > 6000) {
                    out_error = "pitch_zones cooldown_frames must be integer in 0..6000";
                    return false;
                }
                z.cooldown_frames = static_cast<std::uint32_t>(cd_val->int_value);
            }

            if (const ClassicJsonValue* en_val = obj.find("enabled")) {
                if (en_val->type != ClassicJsonType::boolean) {
                    out_error = "pitch_zones enabled must be a boolean";
                    return false;
                }
                z.enabled = en_val->bool_value;
            }

            if (const ClassicJsonValue* prio_val = obj.find("priority")) {
                if (prio_val->type != ClassicJsonType::number || !prio_val->is_integer ||
                    prio_val->int_value < -1000 || prio_val->int_value > 1000) {
                    out_error = "pitch_zones priority must be integer in -1000..1000";
                    return false;
                }
                z.priority = static_cast<std::int16_t>(prio_val->int_value);
            }

            if (const ClassicJsonValue* eid_val = obj.find("emitter_id")) {
                if (eid_val->type != ClassicJsonType::null_value) {
                    if (eid_val->type != ClassicJsonType::string ||
                        eid_val->string_value.empty() ||
                        eid_val->string_value.size() >= z.emitter_id.size()) {
                        out_error = "pitch_zones emitter_id must be a string of 1..47 chars";
                        return false;
                    }
                    if (staged_emitters.find_by_id(eid_val->string_value) == nullptr) {
                        out_error = "pitch_zones references unknown emitter_id: " + eid_val->string_value;
                        return false;
                    }
                    std::memcpy(z.emitter_id.data(), eid_val->string_value.data(), eid_val->string_value.size());
                    z.emitter_id[eid_val->string_value.size()] = '\0';
                }
            }

            if (!scene_detail::parse_trigger_morph_and_rig_fields(
                    obj,
                    z.has_ambient_rig,
                    z.ambient_rig_override,
                    z.morph_frames,
                    z.hd2d_morph_frames,
                    z.has_shader_uniforms,
                    z.shader_uniforms,
                    z.has_hd2d_camera,
                    z.hd2d_camera,
                    z.has_hd2d_preset,
                    z.hd2d_camera_preset,
                    z.has_sprite_rim,
                    z.sprite_rim,
                    out_error,
                    "boss_events.json pitch_zones")) {
                return false;
            }

            staged_zones.zones[staged_zones.count] = z;
            ++staged_zones.count;
        }
    }

    out_rules = staged;
    out_count = staged_count;
    if (out_schedule != nullptr) {
        *out_schedule = staged_schedule;
    }
    if (out_emitters != nullptr) {
        *out_emitters = staged_emitters;
    }
    if (out_zones != nullptr) {
        *out_zones = staged_zones;
    }
    if (out_summary != nullptr) {
        *out_summary = staged_summary;
    }
    out_error.clear();
    return true;
}

inline bool parse_boss_event_rules_json(
    std::string_view json_text,
    std::array<BossEventRule, kMaxBossEventRules>& out_rules,
    std::size_t& out_count,
    LightingSchedule* out_schedule,
    ParticleEmitterProfileTable* out_emitters,
    PitchTriggerZoneTable* out_zones,
    std::string& out_error) {
    return parse_boss_event_rules_json(
        json_text, out_rules, out_count, out_schedule, out_emitters, out_zones, nullptr, out_error);
}

inline bool parse_boss_event_rules_json(
    std::string_view json_text,
    std::array<BossEventRule, kMaxBossEventRules>& out_rules,
    std::size_t& out_count,
    LightingSchedule* out_schedule,
    ParticleEmitterProfileTable* out_emitters,
    std::string& out_error) {
    return parse_boss_event_rules_json(
        json_text, out_rules, out_count, out_schedule, out_emitters, nullptr, out_error);
}

inline bool parse_boss_event_rules_json(
    std::string_view json_text,
    std::array<BossEventRule, kMaxBossEventRules>& out_rules,
    std::size_t& out_count,
    LightingSchedule* out_schedule,
    std::string& out_error) {
    return parse_boss_event_rules_json(
        json_text, out_rules, out_count, out_schedule, nullptr, nullptr, out_error);
}

inline bool parse_boss_event_rules_json(
    std::string_view json_text,
    std::array<BossEventRule, kMaxBossEventRules>& out_rules,
    std::size_t& out_count,
    std::string& out_error) {
    return parse_boss_event_rules_json(
        json_text, out_rules, out_count, nullptr, nullptr, nullptr, out_error);
}

inline bool parse_boss_event_rules_json(
    std::string_view json_text,
    BossEventRuleDispatcher& out_dispatcher,
    std::string& out_error) {
    std::array<BossEventRule, kMaxBossEventRules> staged{};
    std::size_t staged_count = 0u;
    ParticleEmitterProfileTable staged_emitters{};
    PitchTriggerZoneTable staged_zones{};
    if (!parse_boss_event_rules_json(
            json_text, staged, staged_count, nullptr, &staged_emitters, &staged_zones, out_error)) {
        return false;
    }
    (void)out_dispatcher.set_rules(staged.data(), staged_count);
    out_dispatcher.set_emitter_profiles(staged_emitters);
    out_dispatcher.set_pitch_zones(staged_zones);
    return true;
}

namespace detail {

inline std::string escape_boss_pack_json_string(std::string_view s) {
    std::string out = "\"";
    for (const char ch : s) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        switch (ch) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (uch < 0x20u) {
                    char buf[8]{};
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(uch));
                    out += buf;
                } else {
                    out.push_back(ch);
                }
                break;
        }
    }
    out.push_back('\"');
    return out;
}

inline std::string format_boss_pack_float(float v) {
    char buf[48]{};
    const float safe = std::isfinite(v) ? v : 0.0f;
    std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(safe));
    return std::string(buf);
}

inline std::string format_boss_pack_rgba_hex(std::uint32_t rgba) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "\"#%08X\"", static_cast<unsigned int>(rgba));
    return std::string(buf);
}

inline void append_hd2d_camera_json(
    std::string& out,
    const RenderPerspectiveCameraSpec& hd2d) {
    const RenderPerspectiveCameraSpec hc = sanitize_render_perspective_camera(hd2d);
    out += ",\"hd2d_camera\":{\"active\":" +
        std::string(is_hd2d_camera_active(hc) ? "true" : "false") +
        ",\"pitch_tilt_deg\":" + format_boss_pack_float(hc.pitch_tilt_deg) +
        ",\"fov_deg\":" + format_boss_pack_float(hc.fov_deg) +
        ",\"camera_height\":" + format_boss_pack_float(hc.camera_height) +
        ",\"dof_focal_distance\":" + format_boss_pack_float(hc.dof_focal_distance) +
        ",\"dof_strength\":" + format_boss_pack_float(hc.dof_strength) +
        ",\"horizon_fog_density\":" + format_boss_pack_float(hc.horizon_fog_density) +
        ",\"ground_shadow_strength\":" + format_boss_pack_float(hc.ground_shadow_strength) +
        ",\"shadow_softness\":" + format_boss_pack_float(hc.shadow_softness) +
        ",\"ambient_contrast\":" + format_boss_pack_float(hc.ambient_contrast) + "}";
}

inline void append_sprite_rim_json(
    std::string& out,
    const RenderSpriteRimSpec& rim) {
    const RenderSpriteRimSpec rc = sanitize_render_sprite_rim(rim);
    out += ",\"sprite_rim\":{\"active\":" +
        std::string(is_sprite_rim_active(rc) ? "true" : "false") +
        ",\"intensity\":" + format_boss_pack_float(rc.intensity) +
        ",\"thickness_px\":" + format_boss_pack_float(rc.thickness_px) +
        ",\"r\":" + format_boss_pack_float(rc.r) +
        ",\"g\":" + format_boss_pack_float(rc.g) +
        ",\"b\":" + format_boss_pack_float(rc.b) +
        ",\"angle_deg\":" + format_boss_pack_float(rc.angle_deg) + "}";
}

inline void append_dof_bloom_json(
    std::string& out,
    const RenderDofBloomSpec& dof_bloom) {
    const RenderDofBloomSpec db = sanitize_render_dof_bloom(dof_bloom);
    out += ",\"dof_bloom\":{\"active\":" +
        std::string(is_dof_bloom_active(db) ? "true" : "false") +
        ",\"focal_y\":" + format_boss_pack_float(db.focal_y) +
        ",\"focal_band\":" + format_boss_pack_float(db.focal_band) +
        ",\"bloom_threshold\":" + format_boss_pack_float(db.bloom_threshold) +
        ",\"bloom_knee\":" + format_boss_pack_float(db.bloom_knee) + "}";
}

inline void append_color_grade_json(
    std::string& out,
    const RenderColorGradeSpec& color_grade) {
    const RenderColorGradeSpec cg = sanitize_render_color_grade(color_grade);
    out += ",\"color_grade\":{\"active\":" +
        std::string(is_color_grade_active(cg) ? "true" : "false") +
        ",\"vignette_strength\":" + format_boss_pack_float(cg.vignette_strength) +
        ",\"shadow_tint_r\":" + format_boss_pack_float(cg.shadow_tint_r) +
        ",\"shadow_tint_g\":" + format_boss_pack_float(cg.shadow_tint_g) +
        ",\"shadow_tint_b\":" + format_boss_pack_float(cg.shadow_tint_b) +
        ",\"saturation\":" + format_boss_pack_float(cg.saturation) +
        ",\"contrast\":" + format_boss_pack_float(cg.contrast) + "}";
}

inline void append_atmosphere_json(
    std::string& out,
    const RenderAtmosphereSpec& atmosphere) {
    const RenderAtmosphereSpec at = sanitize_render_atmosphere(atmosphere);
    out += ",\"atmosphere\":{\"active\":" +
        std::string(is_atmosphere_active(at) ? "true" : "false") +
        ",\"sky_horizon_mix\":" + format_boss_pack_float(at.sky_horizon_mix) +
        ",\"sun_shaft_intensity\":" + format_boss_pack_float(at.sun_shaft_intensity) +
        ",\"sun_azimuth_deg\":" + format_boss_pack_float(at.sun_azimuth_deg) +
        ",\"weather_sheen\":" + format_boss_pack_float(at.weather_sheen) + "}";
}

inline void append_morph_summary_json(
    std::string& out,
    const char* key,
    bool active,
    std::uint16_t remaining_frames,
    std::uint16_t total_frames,
    float progress_pct) {
    out += ",\"";
    out += key;
    out += "\":{\"active\":";
    out += (active ? "true" : "false");
    out += ",\"remaining_frames\":" + std::to_string(remaining_frames);
    out += ",\"total_frames\":" + std::to_string(total_frames);
    out += ",\"progress_pct\":" + format_boss_pack_float(progress_pct) + "}";
}

inline void append_hd2d_look_bundle_json(
    std::string& out,
    std::string_view bundle_name,
    std::string_view preset_label,
    const RenderPerspectiveCameraSpec& hd2d,
    const RenderSpriteRimSpec& rim,
    const EnvironmentLightingState* environment,
    const AmbientLightRigPreset* ambient_rig,
    const RenderDofBloomSpec* dof_bloom = nullptr,
    const RenderColorGradeSpec* color_grade = nullptr,
    const RenderAtmosphereSpec* atmosphere = nullptr) {
    const std::string_view eff_name = bundle_name.empty() ? preset_label : bundle_name;
    out += ",\"hd2d_look_bundle\":{\"name\":";
    out += escape_boss_pack_json_string(eff_name);
    out += ",\"hd2d_camera_preset\":";
    out += escape_boss_pack_json_string(preset_label);
    append_hd2d_camera_json(out, hd2d);
    if (dof_bloom != nullptr) {
        append_dof_bloom_json(out, *dof_bloom);
    }
    if (color_grade != nullptr) {
        append_color_grade_json(out, *color_grade);
    }
    if (atmosphere != nullptr) {
        append_atmosphere_json(out, *atmosphere);
    }
    append_sprite_rim_json(out, rim);
    if (environment != nullptr || ambient_rig != nullptr) {
        const EnvironmentLightingState env = environment != nullptr
            ? *environment
            : EnvironmentLightingState{};
        out += ",\"env_lighting\":{";
        bool has_field = false;
        if (ambient_rig != nullptr) {
            out += "\"ambient_rig\":" +
                escape_boss_pack_json_string(ambient_light_rig_preset_name(ambient_rig->id));
            has_field = true;
        }
        if (environment != nullptr) {
            out += std::string(has_field ? "," : "") +
                "\"ambient_r\":" + format_boss_pack_float(env.ambient_r) +
                ",\"ambient_g\":" + format_boss_pack_float(env.ambient_g) +
                ",\"ambient_b\":" + format_boss_pack_float(env.ambient_b) +
                ",\"ambient_intensity\":" + format_boss_pack_float(env.ambient_intensity) +
                ",\"vignette_boost\":" + format_boss_pack_float(env.vignette_boost) +
                ",\"desaturate\":" + format_boss_pack_float(env.desaturate) +
                ",\"chromatic_pulse\":" + format_boss_pack_float(env.chromatic_pulse) +
                ",\"contrast_boost\":" + format_boss_pack_float(env.contrast_boost);
        }
        out += "}";
    }
    out += "}";
}

inline void append_camera_track_json(
    std::string& out,
    const RenderCameraTrackSpec& track,
    const Hd2dCameraTrackPlayer* opt_player = nullptr) {
    const bool is_active = opt_player != nullptr ? opt_player->active : (track.keyframe_count > 0u);
    const std::uint32_t cur_frame = opt_player != nullptr ? opt_player->current_frame : 0u;
    out += ",\"camera_track\":{\"active\":";
    out += (is_active ? "true" : "false");
    out += ",\"beat\":";
    out += escape_boss_pack_json_string(hd2d_camera_track_beat_name(track.beat_id));
    out += ",\"custom\":";
    out += (track.custom ? "true" : "false");
    out += ",\"loop\":";
    out += (track.loop ? "true" : "false");
    out += ",\"current_frame\":" + std::to_string(cur_frame);
    out += ",\"total_frames\":" + std::to_string(track.total_frames);
    out += ",\"keyframe_count\":" + std::to_string(static_cast<unsigned>(track.keyframe_count));
    out += ",\"keyframes\":[";
    const std::size_t n = std::min<std::size_t>(track.keyframe_count, kMaxCameraTrackKeyframes);
    for (std::size_t i = 0u; i < n; ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const RenderCameraTrackKeyframe& kf = track.keyframes[i];
        const RenderPerspectiveCameraSpec cam = camera_track_keyframe_spec(kf);
        out += "{\"frame\":" + std::to_string(kf.frame);
        out += ",\"pitch_tilt_deg\":" + format_boss_pack_float(cam.pitch_tilt_deg);
        out += ",\"fov_deg\":" + format_boss_pack_float(cam.fov_deg);
        out += ",\"camera_height\":" + format_boss_pack_float(cam.camera_height);
        out += ",\"dof_focal_distance\":" + format_boss_pack_float(cam.dof_focal_distance);
        out += ",\"dof_strength\":" + format_boss_pack_float(cam.dof_strength);
        out += ",\"horizon_fog_density\":" + format_boss_pack_float(cam.horizon_fog_density);
        out += ",\"ground_shadow_strength\":" + format_boss_pack_float(cam.ground_shadow_strength);
        out += ",\"shadow_softness\":" + format_boss_pack_float(cam.shadow_softness);
        out += ",\"ambient_contrast\":" + format_boss_pack_float(cam.ambient_contrast);
        out += "}";
    }
    const bool triggered_by_boss = opt_player != nullptr && opt_player->triggered_by_boss;
    const std::string_view rule_id =
        (opt_player != nullptr && opt_player->triggered_rule_id[0] != '\0')
            ? std::string_view(opt_player->triggered_rule_id.data())
            : std::string_view("");
    const int prio = opt_player != nullptr ? static_cast<int>(opt_player->active_priority) : 0;
    const unsigned b_tot = opt_player != nullptr ? static_cast<unsigned>(opt_player->blend_frames_total) : 0u;
    const unsigned b_rem = opt_player != nullptr ? static_cast<unsigned>(opt_player->blend_frames_remaining) : 0u;
    out += "],\"triggered_by_boss\":";
    out += (triggered_by_boss ? "true" : "false");
    out += ",\"triggered_rule_id\":";
    out += escape_boss_pack_json_string(rule_id);
    out += ",\"priority\":" + std::to_string(prio);
    out += ",\"blend_frames_total\":" + std::to_string(b_tot);
    out += ",\"blend_frames_remaining\":" + std::to_string(b_rem);
    out += "}";
}

} // namespace detail

inline bool parse_camera_track_json_value(
    const ClassicJsonValue& val,
    RenderCameraTrackSpec& out_track,
    bool& out_has_seek,
    std::uint32_t& out_seek_frame,
    std::string& out_error,
    std::string_view context = "camera_track",
    const RenderCameraTrackSpec* opt_existing = nullptr) {
    return scene_detail::parse_camera_track_json_value(
        val, out_track, out_has_seek, out_seek_frame, out_error, context, opt_existing);
}

// Serializes the live BossEventRuleDispatcher + optional LightingSchedule,
// ParticleEmitterProfileTable, PitchTriggerZoneTable, and active weather /
// environment summary into deterministic schema_version: 1 JSON that round-trips
// cleanly back through parse_boss_event_rules_json(...).
inline std::string serialize_boss_event_pack_json(
    const BossEventRuleDispatcher& dispatcher,
    const LightingSchedule* schedule = nullptr,
    const ParticleEmitterProfileTable* emitter_profiles_override = nullptr,
    const StadiumWeatherState* weather = nullptr,
    const EnvironmentLightingState* environment = nullptr,
    const ShaderUniformTuning* shader_uniforms = nullptr,
    const AmbientLightRigPreset* ambient_rig = nullptr,
    const ShaderUniformMorphSummary* shader_morph = nullptr,
    const RenderPerspectiveCameraSpec* hd2d_camera = nullptr,
    const Hd2dCameraMorphSummary* hd2d_camera_morph = nullptr,
    std::string_view hd2d_camera_preset_label = {},
    const RenderSpriteRimSpec* sprite_rim = nullptr,
    std::string_view look_bundle_name = {},
    const RenderDofBloomSpec* dof_bloom = nullptr,
    const RenderColorGradeSpec* color_grade = nullptr,
    const RenderAtmosphereSpec* atmosphere = nullptr,
    const RenderCameraTrackSpec* camera_track = nullptr,
    const Hd2dCameraTrackPlayer* camera_track_player = nullptr) {
    const ParticleEmitterProfileTable& emitters =
        (emitter_profiles_override != nullptr && emitter_profiles_override->count > 0u)
            ? *emitter_profiles_override
            : dispatcher.emitter_profiles();

    std::string out = "{";
    out += "\"schema_version\":1";

    out += ",\"rules\":[";
    const std::size_t rcount = (std::min)(dispatcher.rule_count(), kMaxBossEventRules);
    const auto& rlist = dispatcher.rules();
    for (std::size_t i = 0u; i < rcount; ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const BossEventRule& r = rlist[i];
        out += "{";
        if (r.id[0] != '\0') {
            out += "\"id\":" +
                detail::escape_boss_pack_json_string(std::string_view(r.id.data())) + ",";
        }
        out += "\"event_kind\":" +
            detail::escape_boss_pack_json_string(sim_presentation_event_kind_name(r.event_kind));
        out += ",\"min_intensity_x100\":" + std::to_string(r.min_intensity_x100);
        out += ",\"cooldown_frames\":" + std::to_string(r.cooldown_frames);
        out += ",\"once_per_half\":" + std::string(r.once_per_half ? "true" : "false");
        out += ",\"archetype\":" +
            detail::escape_boss_pack_json_string(boss_moment_archetype_name(r.archetype));
        out += ",\"weather_override\":" +
            detail::escape_boss_pack_json_string(stadium_weather_kind_name(r.weather_override));
        out += ",\"camera_trauma_boost\":" + detail::format_boss_pack_float(r.camera_trauma_boost);
        if (r.min_clock != -128 || r.max_clock != 255) {
            out += ",\"min_clock\":" + std::to_string(static_cast<int>(r.min_clock));
            out += ",\"max_clock\":" + std::to_string(static_cast<int>(r.max_clock));
        }
        if (r.min_score_diff != -99 || r.max_score_diff != 99) {
            out += ",\"min_score_diff\":" + std::to_string(static_cast<int>(r.min_score_diff));
            out += ",\"max_score_diff\":" + std::to_string(static_cast<int>(r.max_score_diff));
        }
        if (r.required_zone[0] != '\0') {
            out += ",\"required_zone\":" +
                detail::escape_boss_pack_json_string(std::string_view(r.required_zone.data()));
        }
        if (r.emitter_id[0] != '\0') {
            out += ",\"emitter_id\":" +
                detail::escape_boss_pack_json_string(std::string_view(r.emitter_id.data()));
        }
        if (r.priority != 0) {
            out += ",\"priority\":" + std::to_string(static_cast<int>(r.priority));
        }
        if (r.has_ambient_rig) {
            out += ",\"ambient_rig\":" +
                detail::escape_boss_pack_json_string(ambient_light_rig_preset_name(r.ambient_rig_override));
        }
        if (r.morph_frames > 0u) {
            out += ",\"morph_frames\":" + std::to_string(r.morph_frames);
        }
        if (r.has_shader_uniforms) {
            out += ",\"shader_uniforms\":{\"bloom_boost\":" +
                detail::format_boss_pack_float(r.shader_uniforms.bloom_boost) +
                ",\"vignette_strength\":" +
                detail::format_boss_pack_float(r.shader_uniforms.vignette_strength) +
                ",\"grade_warmth\":" +
                detail::format_boss_pack_float(r.shader_uniforms.grade_warmth) + "}";
        }
        if (r.has_hd2d_preset) {
            out += ",\"hd2d_camera_preset\":" +
                detail::escape_boss_pack_json_string(hd2d_camera_preset_name(r.hd2d_camera_preset));
        }
        if (r.has_hd2d_camera) {
            detail::append_hd2d_camera_json(out, r.hd2d_camera);
        }
        if (r.has_sprite_rim) {
            detail::append_sprite_rim_json(out, unpack_sprite_rim(r.sprite_rim));
        }
        if (r.hd2d_morph_frames > 0u) {
            out += ",\"hd2d_morph_frames\":" + std::to_string(r.hd2d_morph_frames);
        }
        if (r.has_camera_track_beat && r.camera_track_beat != Hd2dCameraTrackBeatId::none) {
            out += ",\"camera_track_beat\":" +
                detail::escape_boss_pack_json_string(hd2d_camera_track_beat_name(r.camera_track_beat));
            if (r.camera_track_loop) {
                out += ",\"camera_track_loop\":true";
            }
            if (r.camera_track_blend_frames > 0u) {
                out += ",\"camera_track_blend_frames\":" +
                    std::to_string(static_cast<unsigned>(r.camera_track_blend_frames));
            }
            if (r.has_camera_track_priority) {
                out += ",\"camera_track_priority\":" +
                    std::to_string(static_cast<int>(r.camera_track_priority));
            }
        }
        out += ",\"enabled\":" + std::string(r.enabled ? "true" : "false");
        out += "}";
    }
    out.push_back(']');

    out += ",\"lighting_schedule\":[";
    if (schedule != nullptr && schedule->count > 0u) {
        const std::size_t kcount = (std::min)(schedule->count, kMaxLightingKeyframes);
        for (std::size_t i = 0u; i < kcount; ++i) {
            if (i > 0u) {
                out.push_back(',');
            }
            const LightingKeyframe& kf = schedule->keyframes[i];
            out += "{";
            out += "\"progress_pct\":" + std::to_string(kf.progress_pct);
            out += ",\"ambient_r\":" + detail::format_boss_pack_float(kf.ambient_r);
            out += ",\"ambient_g\":" + detail::format_boss_pack_float(kf.ambient_g);
            out += ",\"ambient_b\":" + detail::format_boss_pack_float(kf.ambient_b);
            out += ",\"ambient_intensity\":" + detail::format_boss_pack_float(kf.ambient_intensity);
            out += ",\"floodlight_scalar\":" + detail::format_boss_pack_float(kf.floodlight_scalar);
            out += ",\"weather_tint_weight\":" + detail::format_boss_pack_float(kf.weather_tint_weight);
            out += "}";
        }
    }
    out.push_back(']');

    out += ",\"particle_emitters\":[";
    const std::size_t ecount = (std::min)(emitters.count, kMaxParticleEmitterProfiles);
    for (std::size_t i = 0u; i < ecount; ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const ParticleEmitterProfile& pf = emitters.profiles[i];
        out += "{";
        out += "\"id\":" + detail::escape_boss_pack_json_string(std::string_view(pf.id.data()));
        out += ",\"emit_rate\":" + detail::format_boss_pack_float(pf.emit_rate);
        out += ",\"burst_count\":" + std::to_string(pf.burst_count);
        out += ",\"speed_min\":" + detail::format_boss_pack_float(pf.speed_min);
        out += ",\"speed_max\":" + detail::format_boss_pack_float(pf.speed_max);
        out += ",\"spread_half_angle_rad\":" + detail::format_boss_pack_float(pf.spread_half_angle_rad);
        out += ",\"gravity\":" + detail::format_boss_pack_float(pf.gravity);
        out += ",\"lifetime_frames\":" + std::to_string(pf.lifetime_frames);
        out += ",\"size_px\":" + detail::format_boss_pack_float(pf.size_px);
        out += ",\"color_start_rgba\":" + detail::format_boss_pack_rgba_hex(pf.color_start_rgba);
        out += ",\"color_end_rgba\":" + detail::format_boss_pack_rgba_hex(pf.color_end_rgba);
        out += ",\"additive\":" + std::string(pf.additive ? "true" : "false");
        out += "}";
    }
    out.push_back(']');

    out += ",\"pitch_zones\":[";
    const PitchTriggerZoneTable& zones = dispatcher.pitch_zones();
    const std::size_t zcount = (std::min)(zones.count, kMaxPitchTriggerZones);
    for (std::size_t i = 0u; i < zcount; ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const PitchTriggerZone& z = zones.zones[i];
        out += "{";
        out += "\"id\":" + detail::escape_boss_pack_json_string(std::string_view(z.id.data()));
        out += ",\"min_x\":" + std::to_string(z.min_x);
        out += ",\"max_x\":" + std::to_string(z.max_x);
        out += ",\"min_y\":" + std::to_string(z.min_y);
        out += ",\"max_y\":" + std::to_string(z.max_y);
        out += ",\"require_possession\":" + std::string(z.require_possession ? "true" : "false");
        out += ",\"cooldown_frames\":" + std::to_string(z.cooldown_frames);
        out += ",\"archetype\":" +
            detail::escape_boss_pack_json_string(boss_moment_archetype_name(z.archetype));
        if (z.emitter_id[0] != '\0') {
            out += ",\"emitter_id\":" +
                detail::escape_boss_pack_json_string(std::string_view(z.emitter_id.data()));
        }
        if (z.priority != 0) {
            out += ",\"priority\":" + std::to_string(static_cast<int>(z.priority));
        }
        if (z.has_ambient_rig) {
            out += ",\"ambient_rig\":" +
                detail::escape_boss_pack_json_string(ambient_light_rig_preset_name(z.ambient_rig_override));
        }
        if (z.morph_frames > 0u) {
            out += ",\"morph_frames\":" + std::to_string(z.morph_frames);
        }
        if (z.has_shader_uniforms) {
            out += ",\"shader_uniforms\":{\"bloom_boost\":" +
                detail::format_boss_pack_float(z.shader_uniforms.bloom_boost) +
                ",\"vignette_strength\":" +
                detail::format_boss_pack_float(z.shader_uniforms.vignette_strength) +
                ",\"grade_warmth\":" +
                detail::format_boss_pack_float(z.shader_uniforms.grade_warmth) + "}";
        }
        if (z.has_hd2d_preset) {
            out += ",\"hd2d_camera_preset\":" +
                detail::escape_boss_pack_json_string(hd2d_camera_preset_name(z.hd2d_camera_preset));
        }
        if (z.has_hd2d_camera) {
            detail::append_hd2d_camera_json(out, z.hd2d_camera);
        }
        if (z.has_sprite_rim) {
            detail::append_sprite_rim_json(out, unpack_sprite_rim(z.sprite_rim));
        }
        if (z.hd2d_morph_frames > 0u) {
            out += ",\"hd2d_morph_frames\":" + std::to_string(z.hd2d_morph_frames);
        }
        out += ",\"enabled\":" + std::string(z.enabled ? "true" : "false");
        out += "}";
    }
    out.push_back(']');

    if (weather != nullptr) {
        const float w_int = std::clamp(std::isfinite(weather->intensity) ? weather->intensity : 0.0f, 0.0f, 1.0f);
        out += ",\"weather\":{\"kind\":" +
            detail::escape_boss_pack_json_string(stadium_weather_kind_name(weather->kind)) +
            ",\"intensity\":" + detail::format_boss_pack_float(w_int) + "}";
    }
    if (environment != nullptr) {
        out += ",\"environment\":{\"ambient_r\":" + detail::format_boss_pack_float(environment->ambient_r) +
            ",\"ambient_g\":" + detail::format_boss_pack_float(environment->ambient_g) +
            ",\"ambient_b\":" + detail::format_boss_pack_float(environment->ambient_b) +
            ",\"ambient_intensity\":" + detail::format_boss_pack_float(environment->ambient_intensity) +
            ",\"vignette_boost\":" + detail::format_boss_pack_float(environment->vignette_boost) +
            ",\"desaturate\":" + detail::format_boss_pack_float(environment->desaturate) +
            ",\"chromatic_pulse\":" + detail::format_boss_pack_float(environment->chromatic_pulse) +
            ",\"contrast_boost\":" + detail::format_boss_pack_float(environment->contrast_boost) + "}";
    }
    if (shader_uniforms != nullptr) {
        out += ",\"shader_uniforms\":{\"bloom_boost\":" +
            detail::format_boss_pack_float(shader_uniforms->bloom_boost) +
            ",\"vignette_strength\":" +
            detail::format_boss_pack_float(shader_uniforms->vignette_strength) +
            ",\"grade_warmth\":" +
            detail::format_boss_pack_float(shader_uniforms->grade_warmth) + "}";
    }
    if (ambient_rig != nullptr) {
        out += ",\"ambient_rig\":{\"id\":" +
            detail::escape_boss_pack_json_string(ambient_light_rig_preset_name(ambient_rig->id)) +
            ",\"floodlight_count\":" + std::to_string(static_cast<unsigned>(ambient_rig->floodlight_count)) +
            ",\"ambient_r\":" + detail::format_boss_pack_float(ambient_rig->ambient_r) +
            ",\"ambient_g\":" + detail::format_boss_pack_float(ambient_rig->ambient_g) +
            ",\"ambient_b\":" + detail::format_boss_pack_float(ambient_rig->ambient_b) +
            ",\"ambient_intensity\":" + detail::format_boss_pack_float(ambient_rig->ambient_intensity) +
            ",\"floodlight_scalar\":" + detail::format_boss_pack_float(ambient_rig->floodlight_scalar) +
            ",\"desaturate\":" + detail::format_boss_pack_float(ambient_rig->desaturate) +
            ",\"vignette_boost\":" + detail::format_boss_pack_float(ambient_rig->vignette_boost) + "}";
    }
    if (shader_morph != nullptr) {
        detail::append_morph_summary_json(
            out,
            "shader_morph",
            shader_morph->active,
            shader_morph->remaining_frames,
            shader_morph->total_frames,
            shader_morph->progress_pct);
    }
    if (hd2d_camera != nullptr) {
        detail::append_hd2d_camera_json(out, *hd2d_camera);
        const std::string_view preset_lbl = hd2d_camera_preset_label.empty()
            ? infer_hd2d_camera_preset_label(*hd2d_camera)
            : hd2d_camera_preset_label;
        out += ",\"hd2d_camera_preset\":";
        out += detail::escape_boss_pack_json_string(preset_lbl);
    }
    if (hd2d_camera_morph != nullptr) {
        detail::append_morph_summary_json(
            out,
            "hd2d_camera_morph",
            hd2d_camera_morph->active,
            hd2d_camera_morph->remaining_frames,
            hd2d_camera_morph->total_frames,
            hd2d_camera_morph->progress_pct);
    }
    if (sprite_rim != nullptr) {
        detail::append_sprite_rim_json(out, *sprite_rim);
    }
    if (dof_bloom != nullptr) {
        detail::append_dof_bloom_json(out, *dof_bloom);
    }
    if (color_grade != nullptr) {
        detail::append_color_grade_json(out, *color_grade);
    }
    if (atmosphere != nullptr) {
        detail::append_atmosphere_json(out, *atmosphere);
    }
    if (camera_track != nullptr && camera_track->keyframe_count > 0u) {
        detail::append_camera_track_json(out, *camera_track, camera_track_player);
    }
    if (hd2d_camera != nullptr || sprite_rim != nullptr || dof_bloom != nullptr || color_grade != nullptr || atmosphere != nullptr) {
        const RenderPerspectiveCameraSpec b_cam =
            hd2d_camera != nullptr ? *hd2d_camera : RenderPerspectiveCameraSpec{};
        const RenderSpriteRimSpec b_rim =
            sprite_rim != nullptr ? *sprite_rim : RenderSpriteRimSpec{};
        const RenderDofBloomSpec b_db =
            dof_bloom != nullptr ? *dof_bloom : RenderDofBloomSpec{};
        const RenderColorGradeSpec b_cg =
            color_grade != nullptr ? *color_grade : RenderColorGradeSpec{};
        const RenderAtmosphereSpec b_at =
            atmosphere != nullptr ? *atmosphere : RenderAtmosphereSpec{};
        const std::string_view b_preset = hd2d_camera_preset_label.empty()
            ? infer_hd2d_camera_preset_label(b_cam)
            : hd2d_camera_preset_label;
        detail::append_hd2d_look_bundle_json(
            out,
            look_bundle_name,
            b_preset,
            b_cam,
            b_rim,
            environment,
            ambient_rig,
            dof_bloom != nullptr ? &b_db : nullptr,
            color_grade != nullptr ? &b_cg : nullptr,
            atmosphere != nullptr ? &b_at : nullptr);
    }

    out.push_back('}');
    return out;
}

inline std::string serialize_boss_event_pack_json(
    const BossEventRuleDispatcher& dispatcher,
    const PresentationEcsWorld& ecs) {
    const LightingSchedule& sched = ecs.lighting_schedule();
    const ParticleEmitterProfileTable& ecs_emitters = ecs.particle_emitter_profiles();
    const StadiumWeatherState& weather = ecs.weather_state();
    const EnvironmentLightingState env = ecs.active_environment_lighting();
    const ShaderUniformTuning& tuning = ecs.shader_tuning();
    const AmbientLightRigPreset& rig = ecs.ambient_light_rig();
    const ShaderUniformMorphSummary morph = ecs.shader_morph_summary();
    const RenderPerspectiveCameraSpec& hd2d = ecs.hd2d_camera();
    const Hd2dCameraMorphSummary hd2d_morph = ecs.hd2d_camera_morph_summary();
    const RenderSpriteRimSpec& sprite_rim = ecs.sprite_rim();
    const RenderDofBloomSpec& dof_bloom = ecs.dof_bloom();
    const RenderColorGradeSpec& color_grade = ecs.color_grade();
    const RenderAtmosphereSpec& atmosphere = ecs.atmosphere();
    const RenderCameraTrackSpec& camera_track = ecs.camera_track();
    const Hd2dCameraTrackPlayer& camera_track_player = ecs.camera_track_player();
    return serialize_boss_event_pack_json(
        dispatcher,
        sched.enabled ? &sched : nullptr,
        &ecs_emitters,
        &weather,
        &env,
        &tuning,
        &rig,
        &morph,
        &hd2d,
        &hd2d_morph,
        ecs.hd2d_camera_preset_label(),
        &sprite_rim,
        ecs.effective_look_bundle_name(),
        &dof_bloom,
        &color_grade,
        &atmosphere,
        &camera_track,
        &camera_track_player);
}

} // namespace captain::agy
