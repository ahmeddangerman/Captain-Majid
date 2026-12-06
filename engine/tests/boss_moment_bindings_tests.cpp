#include "captain/boss_moment_bindings.hpp"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {

using namespace captain;
using namespace captain::agy;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

void test_boss_moment_script_vm_pack_and_ecs_binding() {
    const ScriptPack base_pack = make_boss_moment_script_pack({
        ScriptEntry{
            "boss_shot_dramatic_aura",
            ScriptHook::on_shot_compare,
            true,
            "if (sim_is_boss_stage && sim_is_special_shot) { "
            "boss_aura_active = true; boss_aura_tier = 3; "
            "boss_aura_intensity_bp = 1.7500; boss_aura_radius_px = 64; "
            "boss_ambient_intensity_bp = 0.5500; boss_ambient_tint_r_bp = 0.7000; "
            "boss_ambient_tint_g_bp = 0.7500; boss_ambient_tint_b_bp = 1.2000; "
            "boss_flash_alpha_bp = 0.4500; boss_vignette_boost_bp = 0.3500; "
            "boss_camera_trauma_bp = 0.6500; boss_camera_zoom_bias_bp = 0.1200; "
            "boss_burst_particles = 28; boss_point_light_intensity_bp = 1.8000; "
            "boss_point_light_radius_px = 72; }"
        }
    });

    std::string pack_json;
    ScriptError err;
    check(script_pack_to_json(base_pack, pack_json, err), "script_pack_to_json serializes boss moment pack");

    ScriptPack pack;
    check(script_pack_from_json(pack_json, pack, err), "script_pack_from_json compiles boss moment script");

    ScriptHookRegistry registry;
    check(registry.load(pack, err), "ScriptHookRegistry loads boss moment script");

    ScriptContext ctx;
    check(make_boss_moment_script_context(ctx, err), "make_boss_moment_script_context succeeds");

    auto state = std::make_unique<MatchRuntimeState>();
    state->session.current.clock.remaining = 95u;
    state->session.current.field.ball_x = 180u;
    state->session.current.field.ball_y = 112u;
    state->session.current.field.ball_owner = 10u;
    state->session.score = MatchScoreContext{1u, 2u, 0u};

    std::vector<MatchEvent> events;
    events.push_back(MatchEvent{ControlPresentationRequest{ControlPresentationKind::script, 50u, 0u}});

    populate_boss_moment_inputs(ctx, *state, events, true);
    const ScriptRunResult run_res = registry.run(ScriptHook::on_shot_compare, ctx);
    check(run_res.ok, "boss moment script executes cleanly within budget");

    const BossMomentPresentationOutputs outputs = read_boss_moment_outputs(ctx);
    check(outputs.aura.active && outputs.aura.tier == 3u && outputs.aura.actor_id == 10u,
        "boss aura output populated");
    check(outputs.aura.intensity == 1.75f && outputs.aura.radius == 64.0f,
        "boss aura basis-point intensity and radius decoded");
    check(outputs.environment.ambient_intensity == 0.55f && outputs.environment.flash_alpha == 0.45f,
        "environment lighting registers decoded");
    check(outputs.camera.trauma == 0.65f && outputs.camera.zoom_bias == 0.12f,
        "camera impulse registers decoded");
    check(outputs.burst_particles == 28u && outputs.has_point_light && outputs.point_light.radius == 72.0f,
        "particle burst and point light decoded");

    PresentationEcsWorld ecs;
    const EntityId actor_entity = kFieldPlayerEntityBase + 10u;
    ecs.transforms().upsert(actor_entity, Transform2D{180.0f, 112.0f, 1.0f, 1.0f, 0.0f, 10u});

    // Classic Original mode locks out boss moment FX.
    check(!apply_boss_moment_outputs(outputs, ecs, actor_entity, false),
        "Classic Original mode rejects boss moment presentation FX");
    check(ecs.boss_auras().size() == 0u && ecs.particles().size() == 0u,
        "ECS remains clean when Original rules lock out FX");

    // Rebirth mode applies boss moment FX to ECS cleanly.
    check(apply_boss_moment_outputs(outputs, ecs, actor_entity, true),
        "Rebirth mode applies boss moment presentation FX");
    check(ecs.boss_auras().contains(actor_entity), "boss aura attached to actor entity");
    check(ecs.point_lights().contains(actor_entity), "point light attached to actor entity");
    check(ecs.particles().size() == 28u, "28 additive particles spawned");
    check(ecs.active_environment_lighting().ambient_intensity == 0.55f,
        "environment lighting applied to ECS");
}

void test_archetypes_weather_and_trilingual_banners() {
    ScriptHookRegistry arch_reg;
    ScriptError err;
    check(arch_reg.load(boss_moment_archetype_pack(), err),
        "boss_moment_archetype_pack compiles cleanly in ScriptHookRegistry");

    const BossMomentArchetype all_arch[7] = {
        BossMomentArchetype::overdrive_aura,
        BossMomentArchetype::floodlight_surge,
        BossMomentArchetype::keeper_iron_wall,
        BossMomentArchetype::stadium_rain,
        BossMomentArchetype::stadium_snow,
        BossMomentArchetype::dusk_sunset,
        BossMomentArchetype::night_championship
    };

    for (BossMomentArchetype a : all_arch) {
        const auto preset = builtin_boss_moment_archetype(a);
        BossMomentArchetype parsed = BossMomentArchetype::overdrive_aura;
        check(parse_boss_moment_archetype(preset.id, parsed) && parsed == a,
            "archetype name round-trips");
        check(!preset.banner.en.empty() && !preset.banner.ar.empty() &&
              !preset.banner.ja.empty() && preset.banner.ar_is_rtl,
            "trilingual EN/AR(RTL)/JA banner metadata populated");

        PresentationEcsWorld ecs;
        ecs.transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 10u});
        BossMomentBannerText banner{};
        check(!apply_boss_moment_archetype(a, ecs, kBallEntityId, false, &banner),
            "Original mode locks out archetype FX");
        check(apply_boss_moment_archetype(a, ecs, kBallEntityId, true, &banner),
            "Rebirth mode applies archetype FX");
        check(banner.en == preset.banner.en, "banner returned on apply");
    }

    PresentationEcsWorld rain_ecs;
    check(!rain_ecs.apply_weather_effect(StadiumWeatherKind::stadium_rain, 1.0f, false),
        "Original mode locks out stadium rain weather");
    check(rain_ecs.apply_weather_effect(StadiumWeatherKind::stadium_rain, 1.0f, true),
        "Rebirth mode enables stadium rain weather");
    check(rain_ecs.weather_state().kind == StadiumWeatherKind::stadium_rain &&
          rain_ecs.particles().size() >= 24u,
        "stadium rain spawns rain streak particles");
    rain_ecs.step_presentation(0.05f);
    check(rain_ecs.particles().size() >= 24u, "rain weather sustains drops across presentation step");

    check(rain_ecs.apply_weather_effect(StadiumWeatherKind::stadium_snow, 1.0f, true) &&
          rain_ecs.weather_state().kind == StadiumWeatherKind::stadium_snow &&
          rain_ecs.particles().size() >= 28u,
        "stadium_snow weather spawns snow flurries");
    check(rain_ecs.apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true) &&
          rain_ecs.spot_lights().size() == 4u,
        "night_championship spawns 4 directional stadium floodlights");
}

} // namespace

int main() {
    try {
        test_boss_moment_script_vm_pack_and_ecs_binding();
        test_archetypes_weather_and_trilingual_banners();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
