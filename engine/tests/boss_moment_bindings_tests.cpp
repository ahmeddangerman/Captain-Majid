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

void test_boss_event_rule_dispatcher_cooldown_half_intensity_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    BossEventRuleDispatcher dispatcher;

    BossEventRule rules[2]{};
    rules[0].event_kind = SimPresentationEventKind::special_shot_launch;
    rules[0].min_intensity_x100 = 120u;
    rules[0].cooldown_frames = 3u;
    rules[0].once_per_half = false;
    rules[0].archetype = BossMomentArchetype::overdrive_aura;
    rules[0].weather_override = StadiumWeatherKind::night_championship;
    rules[0].camera_trauma_boost = 0.25f;

    rules[1].event_kind = SimPresentationEventKind::goal_scored;
    rules[1].min_intensity_x100 = 100u;
    rules[1].cooldown_frames = 0u;
    rules[1].once_per_half = true;
    rules[1].archetype = BossMomentArchetype::floodlight_surge;

    check(dispatcher.set_rules(rules, 2u) == 2u, "dispatcher stores 2 POD BossEventRule entries");

    SimPresentationEvent low_shot{};
    low_shot.kind = SimPresentationEventKind::special_shot_launch;
    low_shot.actor_id = 10u;
    low_shot.intensity = 1.05f; // < min_intensity_x100 (120)

    SimPresentationEvent strong_shot = low_shot;
    strong_shot.intensity = 1.40f;

    SimPresentationEvent goal_ev{};
    goal_ev.kind = SimPresentationEventKind::goal_scored;
    goal_ev.actor_id = 10u;
    goal_ev.intensity = 1.80f;

    // 1. Original mode lockout -> strictly 0 triggers fired, 0 mutations.
    check(dispatcher.evaluate_events(&strong_shot, 1u, 0u, *ecs, kBallEntityId, false) == 0u &&
          dispatcher.triggers_fired() == 0u &&
          ecs->boss_auras().size() == 0u,
        "Classic Original strictly bypasses BossEventRuleDispatcher");

    // 2. Min intensity filter rejects 1.05 (< 1.20).
    check(dispatcher.evaluate_events(&low_shot, 1u, 0u, *ecs, kBallEntityId, true) == 0u,
        "min_intensity_x100 filters out sub-threshold event");

    // 3. Strong special shot triggers overdrive_aura + night_championship weather override + trauma boost.
    BossMomentBannerText banner{};
    check(dispatcher.evaluate_events(&strong_shot, 1u, 0u, *ecs, kBallEntityId, true, &banner) == 1u,
        "strong special_shot_launch fires BossEventRule");
    check(dispatcher.triggers_fired() == 1u &&
          ecs->weather_state().kind == StadiumWeatherKind::night_championship &&
          ecs->active_camera_impulse().trauma >= 0.94f &&
          banner.ar_is_rtl,
        "BossEventRule applies archetype, weather_override, camera_trauma_boost, and RTL banner");

    // 4. Cooldown blocks next 2 frames, then re-arms on frame delta == 3.
    check(dispatcher.evaluate_events(&strong_shot, 1u, 0u, *ecs, kBallEntityId, true) == 0u,
        "cooldown suppresses frame +1");
    check(dispatcher.evaluate_events(&strong_shot, 1u, 0u, *ecs, kBallEntityId, true) == 0u,
        "cooldown suppresses frame +2");
    check(dispatcher.evaluate_events(&strong_shot, 1u, 0u, *ecs, kBallEntityId, true) == 1u,
        "cooldown re-arms cleanly on frame +3");

    // 5. once_per_half fires once in period 0, ignores second goal in period 0, resets in period 1!
    check(dispatcher.evaluate_events(&goal_ev, 1u, 0u, *ecs, kBallEntityId, true) == 1u,
        "once_per_half goal rule fires once in first half");
    check(dispatcher.evaluate_events(&goal_ev, 1u, 0u, *ecs, kBallEntityId, true) == 0u,
        "once_per_half goal rule latches within same half");
    check(dispatcher.evaluate_events(&goal_ev, 1u, 1u, *ecs, kBallEntityId, true) == 1u,
        "once_per_half resets cleanly on new half period bucket");

    const BossScriptHooksTelemetry tel = dispatcher.telemetry();
    check(tel.rules_loaded == 2u &&
          tel.triggers_fired == 4u &&
          tel.has_last_trigger &&
          tel.last_triggered_archetype == BossMomentArchetype::floodlight_surge &&
          tel.last_event_kind == SimPresentationEventKind::goal_scored,
        "BossScriptHooksTelemetry reports accurate counts and last trigger metadata");
}

void test_parse_boss_event_rules_json_validation_and_bounds() {
    auto dispatcher_ptr = std::make_unique<BossEventRuleDispatcher>();
    auto& dispatcher = *dispatcher_ptr;
    dispatcher.load_default_rebirth_rules();
    const std::size_t baseline_count = dispatcher.rule_count();

    const std::string valid_json =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"rules\": [\n"
        "    {\n"
        "      \"event_kind\": \"special_shot_launch\",\n"
        "      \"min_intensity_x100\": 115,\n"
        "      \"cooldown_frames\": 20,\n"
        "      \"once_per_half\": false,\n"
        "      \"archetype\": \"night_championship\",\n"
        "      \"weather_override\": \"stadium_snow\",\n"
        "      \"camera_trauma_boost\": 0.25,\n"
        "      \"enabled\": true\n"
        "    },\n"
        "    {\n"
        "      \"event_kind\": \"goal_scored\",\n"
        "      \"archetype\": \"floodlight_surge\",\n"
        "      \"once_per_half\": true\n"
        "    }\n"
        "  ]\n"
        "}";
    std::string err;
    check(parse_boss_event_rules_json(valid_json, dispatcher, err) && err.empty(),
        "valid boss_events.json parses cleanly");
    check(dispatcher.rule_count() == 2u &&
          dispatcher.rules()[0].event_kind == SimPresentationEventKind::special_shot_launch &&
          dispatcher.rules()[0].min_intensity_x100 == 115u &&
          dispatcher.rules()[0].cooldown_frames == 20u &&
          dispatcher.rules()[0].archetype == BossMomentArchetype::night_championship &&
          dispatcher.rules()[0].weather_override == StadiumWeatherKind::stadium_snow &&
          dispatcher.rules()[1].once_per_half,
        "parsed BossEventRule fields match JSON exactly");

    // Atomic rejection on schema/bounds/unknown-field errors -> keeps 2 existing rules!
    check(!parse_boss_event_rules_json("{ malformed", dispatcher, err),
        "malformed JSON rejected cleanly");
    check(dispatcher.rule_count() == 2u, "dispatcher rules unchanged after parse failure");
    check(!parse_boss_event_rules_json(
              "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"min_intensity_x100\":999}]}",
              dispatcher, err),
        "out-of-range min_intensity_x100 (>500) rejected cleanly");
    check(!parse_boss_event_rules_json(
              "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"bogus\":1}]}",
              dispatcher, err),
        "unknown JSON key rejected cleanly");
    check(dispatcher.rule_count() == 2u && baseline_count == 4u,
        "atomic validation preserves previously active rule table");

    // Verify optional lighting_schedule parsing and atomic validation.
    const std::string schedule_json =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"rules\": [\n"
        "    {\"event_kind\": \"goal_scored\", \"archetype\": \"floodlight_surge\"}\n"
        "  ],\n"
        "  \"lighting_schedule\": [\n"
        "    {\"progress_pct\": 0, \"ambient_r\": 1.0, \"ambient_g\": 1.0, \"ambient_b\": 1.0, \"ambient_intensity\": 1.0, \"floodlight_scalar\": 0.5, \"weather_tint_weight\": 0.0},\n"
        "    {\"progress_pct\": 100, \"ambient_r\": 0.4, \"ambient_g\": 0.5, \"ambient_b\": 0.8, \"ambient_intensity\": 0.65, \"floodlight_scalar\": 1.4, \"weather_tint_weight\": 0.8}\n"
        "  ]\n"
        "}";
    LightingSchedule sched{};
    auto rules_buf_ptr = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    auto& rules_buf = *rules_buf_ptr;
    std::size_t rules_cnt = 0u;
    check(parse_boss_event_rules_json(schedule_json, rules_buf, rules_cnt, &sched, err) && err.empty(),
        "lighting_schedule parses cleanly alongside rules");
    check(sched.enabled && sched.count == 2u &&
          sched.keyframes[0].progress_pct == 0u &&
          sched.keyframes[1].progress_pct == 100u &&
          rules_cnt == 1u,
        "parsed LightingSchedule keyframes match JSON");

    // Non-monotonic progress_pct and unknown keyflare key must reject atomically without overwriting sched.
    const std::string bad_sched =
        "{\"schema_version\":1,\"rules\":[],\"lighting_schedule\":["
        "{\"progress_pct\":60},"
        "{\"progress_pct\":40}"
        "]}";
    check(!parse_boss_event_rules_json(bad_sched, rules_buf, rules_cnt, &sched, err),
        "non-monotonic lighting_schedule progress_pct rejected cleanly");
    check(sched.enabled && sched.count == 2u && sched.keyframes[1].progress_pct == 100u,
        "failed lighting_schedule parse preserves prior schedule");

    const std::string bad_kf_key =
        "{\"schema_version\":1,\"rules\":[],\"lighting_schedule\":[{\"progress_pct\":0,\"bogus_kf\":1}]}";
    check(!parse_boss_event_rules_json(bad_kf_key, rules_buf, rules_cnt, &sched, err),
        "unknown lighting_schedule keyframe field rejected cleanly");

    // Verify optional particle_emitters + emitter_id binding, bounds, and Original bypass.
    const std::string emit_json =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"particle_emitters\": [\n"
        "    {\"id\":\"gold_spark\",\"emit_rate\":12.0,\"burst_count\":16,\"speed_min\":20,\"speed_max\":80,"
        "\"spread_half_angle_rad\":1.5,\"gravity\":60.0,\"lifetime_frames\":30,\"size_px\":2.5,"
        "\"color_start_rgba\":\"#FFE860FF\",\"color_end_rgba\":\"#FF602000\",\"additive\":true}\n"
        "  ],\n"
        "  \"rules\": [\n"
        "    {\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"emitter_id\":\"gold_spark\"}\n"
        "  ]\n"
        "}";
    auto emit_disp_ptr = std::make_unique<BossEventRuleDispatcher>();
    auto& emit_disp = *emit_disp_ptr;
    check(parse_boss_event_rules_json(emit_json, emit_disp, err) && err.empty(),
        "particle_emitters + emitter_id rule parses cleanly");
    check(emit_disp.emitter_profiles().count == 1u &&
          emit_disp.emitter_profiles().find_by_id("gold_spark") != nullptr &&
          std::string_view(emit_disp.rules()[0].emitter_id.data()) == "gold_spark",
        "parsed ParticleEmitterProfile and rule emitter_id match JSON");

    // Unknown emitter_id or duplicate emitter ID or invalid bounds reject atomically.
    const std::string missing_eid =
        "{\"schema_version\":1,\"particle_emitters\":[],"
        "\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"emitter_id\":\"missing\"}]}";
    check(!parse_boss_event_rules_json(missing_eid, emit_disp, err),
        "rule referencing unknown emitter_id rejects atomically");
    check(emit_disp.emitter_profiles().count == 1u,
        "failed particle_emitters parse keeps active emitter profile table untouched");

    const std::string bad_speed =
        "{\"schema_version\":1,\"particle_emitters\":[{\"id\":\"p\",\"speed_min\":90,\"speed_max\":20}],\"rules\":[]}";
    check(!parse_boss_event_rules_json(bad_speed, emit_disp, err),
        "speed_max < speed_min rejects atomically");

    // Evaluating rule spawns showcase burst + emitter in Rebirth, zero in Original!
    PresentationEcsWorld ecs_rebirth;
    SimPresentationEvent goal_ev{};
    goal_ev.kind = SimPresentationEventKind::goal_scored;
    goal_ev.canvas_x = 220.0f;
    goal_ev.canvas_y = 120.0f;
    goal_ev.intensity = 1.0f;
    check(emit_disp.evaluate_events(&goal_ev, 1u, 0u, ecs_rebirth, kBallEntityId, true) == 1u &&
          ecs_rebirth.particles().size() >= 16u &&
          ecs_rebirth.emitters().size() >= 1u,
        "Rebirth rule evaluation triggers particle_emitters burst and continuous emitter");

    PresentationEcsWorld ecs_orig;
    check(emit_disp.evaluate_events(&goal_ev, 1u, 0u, ecs_orig, kBallEntityId, false) == 0u &&
          ecs_orig.particles().size() == 0u &&
          ecs_orig.emitters().size() == 0u,
        "Original mode strictly bypasses data-driven particle_emitters");
}

void test_pitch_trigger_zones_parsing_and_evaluation() {
    const std::string zones_json =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"particle_emitters\": [\n"
        "    {\"id\":\"gold_spark\",\"emit_rate\":0.0,\"burst_count\":12,\"speed_min\":10,\"speed_max\":40,"
        "\"gravity\":10.0,\"lifetime_frames\":20,\"size_px\":2.0,\"additive\":true}\n"
        "  ],\n"
        "  \"rules\": [],\n"
        "  \"pitch_zones\": [\n"
        "    {\"id\":\"box_surge\",\"min_x\":190,\"max_x\":245,\"min_y\":60,\"max_y\":180,"
        "\"require_possession\":true,\"cooldown_frames\":5,\"archetype\":\"floodlight_surge\","
        "\"emitter_id\":\"gold_spark\",\"enabled\":true},\n"
        "    {\"id\":\"mid_spark\",\"min_x\":110,\"max_x\":146,\"min_y\":100,\"max_y\":140,"
        "\"require_possession\":false,\"cooldown_frames\":2,\"archetype\":\"overdrive_aura\","
        "\"emitter_id\":\"gold_spark\",\"enabled\":true}\n"
        "  ]\n"
        "}";
    BossEventRuleDispatcher disp;
    std::string err;
    check(parse_boss_event_rules_json(zones_json, disp, err) && err.empty(),
        "valid pitch_zones manifest parses cleanly");
    check(disp.pitch_zones().count == 2u &&
          disp.pitch_zones().find_by_id("box_surge") != nullptr &&
          disp.pitch_zones().find_by_id("mid_spark") != nullptr,
        "parsed PitchTriggerZoneTable stores both showcase zones");

    // Bounds / duplicate / unknown emitter validation rejects atomically.
    const std::string bad_bounds =
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"inv\",\"min_x\":200,\"max_x\":100,\"min_y\":10,\"max_y\":50,\"archetype\":\"overdrive_aura\"}]}";
    check(!parse_boss_event_rules_json(bad_bounds, disp, err),
        "inverted pitch_zones min_x > max_x rejects atomically");
    const std::string bad_range =
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"oor\",\"min_x\":0,\"max_x\":300,\"min_y\":0,\"max_y\":100,\"archetype\":\"overdrive_aura\"}]}";
    check(!parse_boss_event_rules_json(bad_range, disp, err),
        "out-of-range pitch_zones > 255 rejects atomically");
    check(disp.pitch_zones().count == 2u,
        "failed pitch_zones parse leaves active PitchTriggerZoneTable untouched");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    // Outside both zones -> 0 triggers.
    check(disp.evaluate_pitch_zones(40u, 40u, 0u, *ecs, kBallEntityId, true) == 0u,
        "ball outside pitch zones emits 0 triggers");
    // Inside box_surge without possession -> require_possession blocks it.
    check(disp.evaluate_pitch_zones(210u, 120u, 0u, *ecs, kBallEntityId, true) == 0u,
        "require_possession=true blocks loose ball inside penalty box");
    // Enter box_surge with possession (player 9) -> triggers once on entry!
    BossMomentBannerText banner{};
    check(disp.evaluate_pitch_zones(210u, 120u, 9u, *ecs, kBallEntityId, true, &banner) == 1u &&
          ecs->boss_auras().contains(kFieldPlayerEntityBase + 9u) &&
          ecs->particles().size() >= 12u,
        "carrier entry into box_surge fires boss presentation and emitter burst");
    // Lingering inside does not spam-fire!
    check(disp.evaluate_pitch_zones(215u, 122u, 9u, *ecs, kBallEntityId, true) == 0u,
        "lingering inside zone does not re-trigger every frame");
    // Exit & immediate re-entry within cooldown_frames (3) stays suppressed.
    check(disp.evaluate_pitch_zones(40u, 40u, 9u, *ecs, kBallEntityId, true) == 0u &&
          disp.evaluate_pitch_zones(210u, 120u, 9u, *ecs, kBallEntityId, true) == 0u,
        "re-entry before cooldown_frames is suppressed");
    // Exit, advance past cooldown, re-enter -> triggers again!
    check(disp.evaluate_pitch_zones(40u, 40u, 9u, *ecs, kBallEntityId, true) == 0u &&
          disp.evaluate_pitch_zones(40u, 40u, 9u, *ecs, kBallEntityId, true) == 0u &&
          disp.evaluate_pitch_zones(210u, 120u, 9u, *ecs, kBallEntityId, true) == 1u,
        "re-entry after cooldown_frames fires cleanly");

    // Original mode bypasses pitch zones with 0 triggers and 0 ECS changes.
    auto orig_ecs = std::make_unique<PresentationEcsWorld>();
    check(disp.evaluate_pitch_zones(128u, 120u, 9u, *orig_ecs, kBallEntityId, false) == 0u &&
          orig_ecs->particles().size() == 0u &&
          orig_ecs->boss_auras().size() == 0u,
        "Original mode strictly bypasses PitchTriggerZone evaluation");
}

void test_serialize_boss_event_pack_json_roundtrip() {
    const std::string pack_json =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"lighting_schedule\": [\n"
        "    {\"progress_pct\":0,\"ambient_r\":1.0,\"ambient_g\":0.95,\"ambient_b\":0.85,\"ambient_intensity\":0.96,\"floodlight_scalar\":0.6,\"weather_tint_weight\":0.25},\n"
        "    {\"progress_pct\":100,\"ambient_r\":0.48,\"ambient_g\":0.54,\"ambient_b\":0.76,\"ambient_intensity\":0.72,\"floodlight_scalar\":1.35,\"weather_tint_weight\":0.5}\n"
        "  ],\n"
        "  \"particle_emitters\": [\n"
        "    {\"id\":\"gold_spark\",\"emit_rate\":14.0,\"burst_count\":24,\"speed_min\":30.0,\"speed_max\":95.0,"
        "\"spread_half_angle_rad\":1.25,\"gravity\":64.0,\"lifetime_frames\":36,\"size_px\":2.5,"
        "\"color_start_rgba\":\"#FFE860FF\",\"color_end_rgba\":\"#FF602030\",\"additive\":true}\n"
        "  ],\n"
        "  \"rules\": [\n"
        "    {\"event_kind\":\"special_shot_launch\",\"min_intensity_x100\":110,\"cooldown_frames\":15,"
        "\"once_per_half\":false,\"archetype\":\"overdrive_aura\",\"weather_override\":\"night_championship\","
        "\"camera_trauma_boost\":0.12,\"emitter_id\":\"gold_spark\",\"enabled\":true}\n"
        "  ],\n"
        "  \"pitch_zones\": [\n"
        "    {\"id\":\"penalty_box_surge\",\"min_x\":196,\"max_x\":248,\"min_y\":64,\"max_y\":176,"
        "\"require_possession\":true,\"cooldown_frames\":60,\"archetype\":\"floodlight_surge\","
        "\"emitter_id\":\"gold_spark\",\"enabled\":true}\n"
        "  ]\n"
        "}";

    std::array<BossEventRule, kMaxBossEventRules> rules_a{};
    std::size_t count_a = 0u;
    LightingSchedule sched_a{};
    ParticleEmitterProfileTable emit_a{};
    PitchTriggerZoneTable zones_a{};
    std::string err;
    check(parse_boss_event_rules_json(pack_json, rules_a, count_a, &sched_a, &emit_a, &zones_a, err) && err.empty(),
        "source pack parses cleanly before round-trip serialization");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    (void)disp->set_rules(rules_a.data(), count_a);
    disp->set_emitter_profiles(emit_a);
    disp->set_pitch_zones(zones_a);

    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_lighting_schedule(sched_a, true);
    ecs->set_particle_emitter_profiles(emit_a, true);
    check(ecs->apply_weather_effect(StadiumWeatherKind::stadium_snow, 0.8f, true),
        "ECS applies snow weather before round-trip export");
    for (int f = 0; f < 30; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }

    // Trigger penalty_box_surge once and verify last_triggered_pitch_zone updates cleanly.
    check(disp->evaluate_pitch_zones(210u, 120u, 9u, *ecs, kBallEntityId, true) == 1u &&
          std::string_view(disp->telemetry().last_triggered_pitch_zone.data()) == "penalty_box_surge",
        "BossScriptHooksTelemetry captures last_triggered_pitch_zone ID cleanly");

    const std::string serialized = serialize_boss_event_pack_json(*disp, *ecs);
    std::array<BossEventRule, kMaxBossEventRules> rules_b{};
    std::size_t count_b = 0u;
    LightingSchedule sched_b{};
    ParticleEmitterProfileTable emit_b{};
    PitchTriggerZoneTable zones_b{};
    check(parse_boss_event_rules_json(serialized, rules_b, count_b, &sched_b, &emit_b, &zones_b, err) && err.empty(),
        "serialize_boss_event_pack_json round-trips cleanly back through parse_boss_event_rules_json");

    check(count_a == count_b &&
          rules_a[0].event_kind == rules_b[0].event_kind &&
          rules_a[0].min_intensity_x100 == rules_b[0].min_intensity_x100 &&
          rules_a[0].cooldown_frames == rules_b[0].cooldown_frames &&
          rules_a[0].archetype == rules_b[0].archetype &&
          rules_a[0].weather_override == rules_b[0].weather_override &&
          std::string_view(rules_a[0].emitter_id.data()) == std::string_view(rules_b[0].emitter_id.data()) &&
          sched_a.count == sched_b.count &&
          sched_a.keyframes[1].progress_pct == sched_b.keyframes[1].progress_pct &&
          emit_a.count == emit_b.count &&
          emit_a.profiles[0].burst_count == emit_b.profiles[0].burst_count &&
          emit_a.profiles[0].color_start_rgba == emit_b.profiles[0].color_start_rgba &&
          zones_a.count == zones_b.count &&
          std::string_view(zones_a.zones[0].id.data()) == std::string_view(zones_b.zones[0].id.data()) &&
          zones_a.zones[0].min_x == zones_b.zones[0].min_x &&
          zones_a.zones[0].max_x == zones_b.zones[0].max_x &&
          zones_a.zones[0].require_possession == zones_b.zones[0].require_possession &&
          zones_a.zones[0].cooldown_frames == zones_b.zones[0].cooldown_frames,
        "parse(serialize(pack)) == pack across rules, lighting_schedule, particle_emitters, and pitch_zones");
}

void test_conditional_match_state_predicates_and_roundtrip() {
    auto rules_ptr = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    auto& rules = *rules_ptr;
    std::size_t rule_count = 0u;
    LightingSchedule sched{};
    ParticleEmitterProfileTable emitters{};
    PitchTriggerZoneTable zones{};
    std::string err;

    // Invalid bounds (min_clock > max_clock and min_score_diff > max_score_diff) must fail cleanly.
    check(!parse_boss_event_rules_json(
              R"({"schema_version":1,"rules":[{"event_kind":"special_shot_launch","archetype":"overdrive_aura","min_clock":60,"max_clock":20}]})",
              rules, rule_count, &sched, &emitters, &zones, err),
        "parse_boss_event_rules_json rejects min_clock > max_clock");
    check(!parse_boss_event_rules_json(
              R"({"schema_version":1,"rules":[{"event_kind":"special_shot_launch","archetype":"overdrive_aura","min_score_diff":2,"max_score_diff":-1}]})",
              rules, rule_count, &sched, &emitters, &zones, err),
        "parse_boss_event_rules_json rejects min_score_diff > max_score_diff");

    const char* kCondPack =
        R"({"schema_version":1,"rules":[{"id":"comeback_surge","event_kind":"special_shot_launch","min_intensity_x100":100,"cooldown_frames":10,"once_per_half":false,"archetype":"overdrive_aura","weather_override":"golden_overdrive","camera_trauma_boost":0.2,"min_clock":0,"max_clock":45,"min_score_diff":-10,"max_score_diff":-1,"enabled":true}]})";
    check(parse_boss_event_rules_json(kCondPack, rules, rule_count, &sched, &emitters, &zones, err) &&
          err.empty(),
        "parse_boss_event_rules_json accepts conditional clock + score_diff comeback rule");
    check(rule_count == 1u &&
          std::string_view(rules[0].id.data()) == "comeback_surge" &&
          rules[0].min_clock == 0 &&
          rules[0].max_clock == 45 &&
          rules[0].min_score_diff == -10 &&
          rules[0].max_score_diff == -1,
        "conditional BossEventRule stores id, min/max_clock, and min/max_score_diff");

    auto dispatcher_ptr = std::make_unique<BossEventRuleDispatcher>();
    auto& dispatcher = *dispatcher_ptr;
    check(dispatcher.set_rules(rules.data(), rule_count) == 1u,
        "BossEventRuleDispatcher loads conditional comeback rule");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.intensity = 1.2f;
    ev.actor_id = 10u;
    ev.canvas_x = 180.0f;
    ev.canvas_y = 110.0f;

    // Clock out of range (90 > 45) -> must not fire.
    check(dispatcher.evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 90, -1) == 0u,
        "conditional rule suppressed when match_clock_remaining > max_clock");
    // Tied game (0 > -1) -> must not fire.
    check(dispatcher.evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 30, 0) == 0u,
        "conditional rule suppressed when score_diff > max_score_diff");
    // Classic Original bypass even inside predicate window.
    check(dispatcher.evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, false, nullptr, 30, -1) == 0u,
        "conditional rule bypassed when allow_rebirth_fx == false");
    // Inside clutch window (clock=30, score_diff=-1, Rebirth allowed) -> fires!
    check(dispatcher.evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 30, -1) == 1u &&
          dispatcher.telemetry().triggers_fired == 1u,
        "conditional rule fires cleanly when clock and score_diff satisfy predicates in Rebirth");

    const std::string exported = serialize_boss_event_pack_json(dispatcher, *ecs);
    auto rt_rules_ptr = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    auto& rt_rules = *rt_rules_ptr;
    std::size_t rt_count = 0u;
    LightingSchedule roundtrip_sched{};
    ParticleEmitterProfileTable roundtrip_emit{};
    PitchTriggerZoneTable roundtrip_zones{};
    check(parse_boss_event_rules_json(
              exported, rt_rules, rt_count, &roundtrip_sched, &roundtrip_emit, &roundtrip_zones, err) &&
          err.empty() &&
          rt_count == 1u &&
          std::string_view(rt_rules[0].id.data()) == "comeback_surge" &&
          rt_rules[0].min_clock == 0 &&
          rt_rules[0].max_clock == 45 &&
          rt_rules[0].min_score_diff == -10 &&
          rt_rules[0].max_score_diff == -1,
        "serialize/parse round-trip preserves conditional rule id and predicates");
}

void test_scene_extended_lights_camera_layers_shader_validation() {
    auto rules_ptr = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    auto& rules = *rules_ptr;
    std::size_t rule_count = 0u;
    BossEventPackSceneSummary summary{};
    std::string err;

    const char* valid_scene =
        "{"
        "\"schema_version\":1,"
        "\"rules\":[],"
        "\"render_layers\":{\"preset\":\"lights_only\",\"particles\":true},"
        "\"camera_director\":{\"active\":true,\"zoom\":1.18,\"pan_x\":10.0,\"pan_y\":-6.0},"
        "\"lights\":[{\"kind\":\"spot\",\"entity_id\":1005,\"x\":128.0,\"y\":120.0,\"range\":150.0,\"intensity\":1.5}],"
        "\"custom_shader\":{\"active\":true,\"shader_name\":\"night_stadium_bloom\"}"
        "}";
    check(parse_boss_event_rules_json(
              valid_scene, rules, rule_count, nullptr, nullptr, nullptr, &summary, err) &&
          err.empty() &&
          summary.has_render_layers &&
          summary.render_layers.lights &&
          summary.render_layers.particles &&
          !summary.render_layers.weather &&
          summary.has_camera_director &&
          summary.camera_director_active &&
          summary.has_lights &&
          summary.lights.size() == 1u &&
          summary.lights[0].is_spot &&
          summary.has_custom_shader &&
          summary.custom_shader_active &&
          summary.custom_shader_name == "night_stadium_bloom",
        "parse_boss_event_rules_json validates extended render_layers, camera_director, lights, and custom_shader");

    const BossEventPackSceneSummary sentinel = summary;
    const char* bad_inputs[] = {
        "{\"schema_version\":1,\"lights\":[{\"kind\":\"spot\",\"intensity\":999.0}]}",
        "{\"schema_version\":1,\"camera_director\":{\"zoom\":4.0}}",
        "{\"schema_version\":1,\"render_layers\":\"unknown_layer_preset\"}",
        "{\"schema_version\":1,\"custom_shader\":{\"active\":true,\"path\":\"../evil.glsl\"}}"
    };
    for (const char* bad : bad_inputs) {
        std::string bad_err;
        check(!parse_boss_event_rules_json(
                  bad, rules, rule_count, nullptr, nullptr, nullptr, &summary, bad_err) &&
              !bad_err.empty() &&
              summary.camera_zoom == sentinel.camera_zoom &&
              summary.lights.size() == sentinel.lights.size() &&
              summary.custom_shader_name == sentinel.custom_shader_name,
            "invalid extended scene fields reject cleanly without mutating output summary");
    }
}

void test_cooldown_priority_tiebreak_half_expiry_and_reset_hardening() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp_ptr = std::make_unique<BossEventRuleDispatcher>();
    auto& disp = *disp_ptr;

    // 1. Zero cooldown same-frame deduplication + deterministic multi-rule declaration tie-breaking.
    BossEventRule rules[2]{};
    rules[0].event_kind = SimPresentationEventKind::ball_kick;
    rules[0].cooldown_frames = 0u;
    rules[0].once_per_half = false;
    rules[0].archetype = BossMomentArchetype::overdrive_aura;

    rules[1].event_kind = SimPresentationEventKind::ball_kick;
    rules[1].cooldown_frames = 300u; // long cooldown to verify expiry on half/extra-time transitions
    rules[1].once_per_half = false;
    rules[1].archetype = BossMomentArchetype::floodlight_surge;
    rules[1].min_clock = 0;
    rules[1].max_clock = 180;

    check(disp.set_rules(rules, 2u) == 2u, "dispatcher loads 2 tie-breaking rules");

    SimPresentationEvent kicks[2]{};
    kicks[0].kind = SimPresentationEventKind::ball_kick;
    kicks[0].actor_id = 10u;
    kicks[0].intensity = 1.0f;
    kicks[1] = kicks[0];

    // Two identical kicks on frame 1 -> each rule fires at most ONCE on the same frame (total 2, not 4!),
    // and declaration order r=0 then r=1 leaves last_triggered_archetype == floodlight_surge.
    check(disp.evaluate_events(kicks, 2u, 0u, *ecs, kBallEntityId, true, nullptr, 150, 0) == 2u &&
          disp.telemetry().last_triggered_archetype == BossMomentArchetype::floodlight_surge,
        "zero-cooldown throttles duplicate events in same frame and preserves declaration tie-break order");

    // Next frame (period 0): rule 0 (cooldown==0) fires cleanly again; rule 1 stays suppressed by cooldown 300.
    check(disp.evaluate_events(&kicks[0], 1u, 0u, *ecs, kBallEntityId, true, nullptr, 149, 0) == 1u &&
          disp.telemetry().last_triggered_archetype == BossMomentArchetype::overdrive_aura,
        "cooldown==0 re-arms on next frame while cooldown==300 stays latched");

    // 2. Period transition (halftime / extra-time) + clock reset expires long cooldowns cleanly.
    check(disp.evaluate_events(&kicks[0], 1u, 1u, *ecs, kBallEntityId, true, nullptr, 180, 0) == 2u &&
          disp.telemetry().last_triggered_archetype == BossMomentArchetype::floodlight_surge,
        "period_bucket change (halftime / extra-time + clock reset) expires active rule cooldowns");

    // 3. Halftime whistle mid-step also expires active cooldowns before subsequent rules evaluate.
    SimPresentationEvent whistle_then_kick[2]{};
    whistle_then_kick[0].kind = SimPresentationEventKind::halftime_or_fulltime_whistle;
    whistle_then_kick[1] = kicks[0];
    check(disp.evaluate_events(whistle_then_kick, 2u, 1u, *ecs, kBallEntityId, true, nullptr, 120, 0) == 2u,
        "halftime_or_fulltime_whistle expires cooldown latches cleanly within step");

    // 4. Rapid zero-cooldown soak across 200 frames stays strictly bounded by ECS pool caps.
    for (int f = 0; f < 200; ++f) {
        (void)disp.evaluate_events(&kicks[0], 1u, 2u, *ecs, kBallEntityId, true, nullptr, 60, 0);
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(ecs->particles().size() <= kMaxActivePresentationParticles &&
          ecs->shockwave_rings().size() <= kMaxActiveShockwaveRings &&
          ecs->active_camera_impulse().trauma <= 1.0001f,
        "zero-cooldown rapid evaluation obeys strict particle, shockwave, and trauma caps");

    // 5. Clean reset() on match restart + Original lockout emits 0 triggers.
    disp.reset();
    check(disp.triggers_fired() == 0u &&
          !disp.telemetry().has_last_trigger &&
          disp.rule_count() == 2u,
        "reset() zeroes trigger counts and latches while preserving loaded rule definitions");
    check(disp.evaluate_events(&kicks[0], 1u, 0u, *ecs, kBallEntityId, false, nullptr, 60, 0) == 0u &&
          disp.triggers_fired() == 0u,
        "Classic Original lockout keeps triggers_fired == 0 after reset");
}

void test_zone_scoped_boss_event_rule_and_diagnostics() {
    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":[{\"id\":\"penalty_box\",\"min_x\":180,\"max_x\":248,\"min_y\":64,\"max_y\":176,\"require_possession\":false,\"archetype\":\"floodlight_surge\"}],"
        "\"rules\":["
        "{\"id\":\"box_special\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"night_championship\",\"required_zone\":\"penalty_box\"},"
        "{\"id\":\"global_goal\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\"}"
        "]"
        "}";
    auto rules_ptr = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    auto& rules = *rules_ptr;
    std::size_t rule_count = 0u;
    PitchTriggerZoneTable zones{};
    std::string err;
    check(parse_boss_event_rules_json(pack_json, rules, rule_count, nullptr, nullptr, &zones, err) &&
          err.empty() && rule_count == 2u &&
          std::string_view(rules[0].required_zone.data()) == "penalty_box" &&
          rules[1].required_zone[0] == '\0',
        "parse_boss_event_rules_json parses bounded required_zone cleanly");

    // Reject oversized (>=32) or control-char required_zone atomically without mutating output.
    const std::string too_long(32u, 'z');
    check(!parse_boss_event_rules_json(
              "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"required_zone\":\"" + too_long + "\"}]}",
              rules, rule_count, nullptr, nullptr, &zones, err) &&
          rule_count == 2u,
        "oversized required_zone (>=32 chars) rejects atomically");
    check(!parse_boss_event_rules_json(
              "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"required_zone\":\"bad\\u0007zone\"}]}",
              rules, rule_count, nullptr, nullptr, &zones, err) &&
          rule_count == 2u,
        "unsafe control-char required_zone rejects atomically");

    auto disp_ptr = std::make_unique<BossEventRuleDispatcher>();
    auto& disp = *disp_ptr;
    check(disp.set_rules(rules.data(), rule_count) == 2u, "dispatcher loads zone-scoped + global rules");
    disp.set_pitch_zones(zones);

    auto ecs = std::make_unique<PresentationEcsWorld>();
    SimPresentationEvent shot_ev{};
    shot_ev.kind = SimPresentationEventKind::special_shot_launch;
    shot_ev.actor_id = 10u;
    shot_ev.intensity = 1.2f;

    // Outside penalty_box (x=100, y=120) -> skipped cleanly and recorded in zone_filtered_skips.
    check(disp.evaluate_events(&shot_ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 100, 0, {}, true, 100u, 120u, 10u) == 0u &&
          disp.telemetry().zone_filtered_skips == 1u &&
          disp.telemetry().total_rule_fires == 0u,
        "zone-scoped rule skips outside required_zone and increments zone_filtered_skips");

    // Classic Original lockout -> skips evaluation without changing rule fires or skips.
    check(disp.evaluate_events(&shot_ev, 1u, 0u, *ecs, kBallEntityId, false, nullptr, 100, 0, {}, true, 210u, 120u, 10u) == 0u &&
          disp.telemetry().zone_filtered_skips == 1u &&
          disp.telemetry().total_rule_fires == 0u,
        "Classic Original lockout skips zone-scoped rule without mutating counters");

    // Inside penalty_box (x=210, y=120) -> fires box_special and updates per_rule_fires + last_fired_rule_id!
    check(disp.evaluate_events(&shot_ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 100, 0, {}, true, 210u, 120u, 10u) == 1u &&
          disp.telemetry().total_rule_fires == 1u &&
          disp.telemetry().per_rule_fires[0] == 1u &&
          disp.telemetry().per_rule_fires[1] == 0u &&
          std::string_view(disp.telemetry().last_fired_rule_id.data()) == "box_special",
        "zone-scoped rule fires inside required_zone and updates rule fire telemetry");

    const std::string exported = serialize_boss_event_pack_json(disp, *ecs);
    check(exported.find("\"required_zone\":\"penalty_box\"") != std::string::npos,
        "serialize_boss_event_pack_json preserves required_zone");
    std::array<BossEventRule, kMaxBossEventRules> rt{};
    std::size_t rt_cnt = 0u;
    check(parse_boss_event_rules_json(exported, rt, rt_cnt, err) && rt_cnt == 2u &&
          std::string_view(rt[0].required_zone.data()) == "penalty_box",
        "round-trip serialize/parse preserves required_zone");

    disp.reset();
    check(disp.telemetry().total_rule_fires == 0u &&
          disp.telemetry().zone_filtered_skips == 0u &&
          disp.telemetry().per_rule_fires[0] == 0u &&
          disp.telemetry().last_fired_rule_id[0] == '\0',
        "reset() clears total_rule_fires, zone_filtered_skips, per_rule_fires, and last_fired_rule_id");
}

void test_adversarial_boss_events_json_schema_fuzz() {
    // Establish baseline valid state so every malformed payload must fail atomically.
    const std::string seed_json =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":[{\"id\":\"seed_zone\",\"min_x\":40,\"max_x\":200,\"min_y\":32,\"max_y\":200,\"archetype\":\"floodlight_surge\"}],"
        "\"rules\":[{\"id\":\"seed_rule\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"required_zone\":\"seed_zone\"}]"
        "}";
    auto rules_ptr = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    auto& rules = *rules_ptr;
    std::size_t rule_count = 0u;
    PitchTriggerZoneTable zones{};
    std::string err;
    check(parse_boss_event_rules_json(seed_json, rules, rule_count, nullptr, nullptr, &zones, err) &&
          rule_count == 1u && zones.count == 1u,
        "fuzz baseline loads valid seed rule + zone");

    auto check_atomic_reject = [&](const std::string& bad_json, const char* label) {
        std::string parse_err;
        const bool ok = parse_boss_event_rules_json(
            bad_json, rules, rule_count, nullptr, nullptr, &zones, parse_err);
        check(!ok && !parse_err.empty() &&
              rule_count == 1u &&
              std::string_view(rules[0].id.data()) == "seed_rule" &&
              std::string_view(rules[0].required_zone.data()) == "seed_zone" &&
              zones.count == 1u &&
              std::string_view(zones.zones[0].id.data()) == "seed_zone",
            label);
    };

    // 1. Truncated prefixes
    check_atomic_reject("", "rejects empty input atomically");
    check_atomic_reject("{", "rejects single opening brace atomically");
    check_atomic_reject("{\"schema_version\":1,\"rules\":[{\"id\":\"cut\"", "rejects truncated rules JSON atomically");
    check_atomic_reject("{\"schema_version\":1,\"pitch_zones\":[{\"id\":\"z\",\"min_x\":10", "rejects truncated pitch_zones JSON atomically");

    // 2. Oversized arrays (> kMaxBossEventRules and > kMaxPitchTriggerZones)
    {
        std::string many_rules = "{\"schema_version\":1,\"rules\":[";
        for (std::size_t i = 0u; i <= kMaxBossEventRules; ++i) {
            if (i > 0u) {
                many_rules += ",";
            }
            many_rules += "{\"id\":\"r" + std::to_string(i) + "\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\"}";
        }
        many_rules += "]}";
        check_atomic_reject(many_rules, "rejects oversized rules array (>16) atomically");
    }
    {
        std::string many_zones = "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[";
        for (std::size_t i = 0u; i <= kMaxPitchTriggerZones; ++i) {
            if (i > 0u) {
                many_zones += ",";
            }
            many_zones += "{\"id\":\"z" + std::to_string(i) + "\",\"min_x\":10,\"max_x\":20,\"min_y\":10,\"max_y\":20,\"archetype\":\"floodlight_surge\"}";
        }
        many_zones += "]}";
        check_atomic_reject(many_zones, "rejects oversized pitch_zones array (>16) atomically");
    }

    // 3. Invalid UTF-8 & control characters
    check_atomic_reject(
        std::string("{\"schema_version\":1,\"rules\":[{\"id\":\"bad\xFF\xFE\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\"}]}"),
        "rejects invalid UTF-8 bytes in rule id atomically");
    check_atomic_reject(
        std::string("{\"schema_version\":1,\"rules\":[{\"id\":\"ok\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"required_zone\":\"ctrl\x07zone\"}]}"),
        "rejects ASCII control char in required_zone atomically");
    check_atomic_reject(
        std::string("{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"bad\x1Bz\",\"min_x\":10,\"max_x\":20,\"min_y\":10,\"max_y\":20,\"archetype\":\"floodlight_surge\"}]}"),
        "rejects ESC control char in pitch_zone id atomically");

    // 4. Negative coords / radius / reversed axis bounds / reversed clock & score bounds
    check_atomic_reject(
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"neg_x\",\"min_x\":-10,\"max_x\":50,\"min_y\":10,\"max_y\":50,\"archetype\":\"floodlight_surge\"}]}",
        "rejects negative pitch_zone coordinate atomically");
    check_atomic_reject(
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"flip_y\",\"min_x\":10,\"max_x\":50,\"min_y\":200,\"max_y\":100,\"archetype\":\"floodlight_surge\"}]}",
        "rejects inverted pitch_zone min_y > max_y atomically");
    check_atomic_reject(
        "{\"schema_version\":1,\"rules\":[],\"particle_emitters\":[{\"id\":\"neg_rad\",\"speed_min\":-5,\"speed_max\":10}]}",
        "rejects negative particle_emitters speed_min atomically");
    check_atomic_reject(
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"min_clock\":90,\"max_clock\":10}]}",
        "rejects reversed min_clock > max_clock atomically");
    check_atomic_reject(
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"min_score_diff\":2,\"max_score_diff\":-2}]}",
        "rejects reversed min_score_diff > max_score_diff atomically");

    // 5. Boundary check on required_zone (31 chars valid vs 32 chars rejected)
    const std::string zone31(31u, 'k');
    const std::string zone32(32u, 'k');
    check_atomic_reject(
        "{\"schema_version\":1,\"rules\":[{\"id\":\"z32\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"required_zone\":\"" + zone32 + "\"}]}",
        "rejects 32-char required_zone boundary atomically");

    std::array<BossEventRule, kMaxBossEventRules> ok31_rules{};
    std::size_t ok31_cnt = 0u;
    check(parse_boss_event_rules_json(
              "{\"schema_version\":1,\"rules\":[{\"id\":\"z31\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"required_zone\":\"" + zone31 + "\"}]}",
              ok31_rules, ok31_cnt, err) &&
          ok31_cnt == 1u &&
          std::string_view(ok31_rules[0].required_zone.data()) == zone31,
        "accepts exact 31-char required_zone boundary cleanly");
}

void test_overlapping_pitch_zones_and_concurrent_emitter_bounds() {
    const std::string overlap_pack =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":["
        "{\"id\":\"zone_a\",\"min_x\":160,\"max_x\":240,\"min_y\":60,\"max_y\":180,\"archetype\":\"floodlight_surge\",\"emitter_id\":\"burst_a\"},"
        "{\"id\":\"zone_b\",\"min_x\":180,\"max_x\":255,\"min_y\":80,\"max_y\":160,\"archetype\":\"overdrive_aura\",\"emitter_id\":\"burst_b\"}"
        "],"
        "\"particle_emitters\":["
        "{\"id\":\"burst_a\",\"emit_rate\":0,\"burst_count\":200,\"lifetime_frames\":30,\"size_px\":2},"
        "{\"id\":\"burst_b\",\"emit_rate\":0,\"burst_count\":200,\"lifetime_frames\":30,\"size_px\":3}"
        "],"
        "\"rules\":["
        "{\"id\":\"rule_a\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"required_zone\":\"zone_a\",\"emitter_id\":\"burst_a\"},"
        "{\"id\":\"rule_b\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"required_zone\":\"zone_b\",\"emitter_id\":\"burst_b\"}"
        "]"
        "}";
    auto disp = std::make_unique<BossEventRuleDispatcher>();
    std::string err;
    check(parse_boss_event_rules_json(overlap_pack, *disp, err) &&
          disp->rule_count() == 2u &&
          disp->pitch_zones().count == 2u,
        "parses overlapping PitchTriggerZone rectangles and multi-emitter burst definitions cleanly");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.actor_id = 10u;
    ev.intensity = 1.2f;

    // Point (170, 120) hits ONLY zone_a -> fires rule_a, skips rule_b.
    check(disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 100, 0, {}, true, 170u, 120u, 10u) == 1u &&
          disp->telemetry().per_rule_fires[0] == 1u &&
          disp->telemetry().per_rule_fires[1] == 0u &&
          disp->telemetry().zone_filtered_skips == 1u,
        "single-zone point fires only matching rule_a and skips rule_b");

    // Overlapping point (200, 120) hits BOTH zone_a and zone_b deterministically!
    check(disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 100, 0, {}, true, 200u, 120u, 10u) == 2u &&
          disp->telemetry().per_rule_fires[0] == 2u &&
          disp->telemetry().per_rule_fires[1] == 1u &&
          std::string_view(disp->telemetry().last_fired_rule_id.data()) == "rule_b",
        "overlapping PitchTriggerZone point deterministically fires both rule_a and rule_b");

    // Overlapping spatial zone entry fires both zones cleanly in insertion order and holds hysteresis.
    check(disp->evaluate_pitch_zones(200u, 120u, 10u, *ecs, kBallEntityId, true) == 2u &&
          std::string_view(disp->telemetry().last_triggered_pitch_zone.data()) == "zone_b",
        "overlapping evaluate_pitch_zones fires both zone_a and zone_b cleanly");
    check(disp->evaluate_pitch_zones(200u, 120u, 10u, *ecs, kBallEntityId, true) == 0u,
        "overlapping zone hysteresis suppresses re-fire until ball exits zones");

    // Concurrent particle emitter bursts reaching pool cap clamp gracefully at kMaxActivePresentationParticles.
    const ParticleEmitterProfile* prof_a = disp->emitter_profiles().find_by_id("burst_a");
    const ParticleEmitterProfile* prof_b = disp->emitter_profiles().find_by_id("burst_b");
    check(prof_a != nullptr && prof_b != nullptr, "concurrent emitter profiles resolved");
    if (prof_a == nullptr || prof_b == nullptr) {
        return;
    }
    for (int i = 0; i < 10; ++i) {
        ecs->spawn_particle_profile_burst(128.0f, 120.0f, *prof_a, true);
        ecs->spawn_particle_profile_burst(140.0f, 120.0f, *prof_b, true);
    }
    check(ecs->particles().size() == kMaxActivePresentationParticles,
        "concurrent ParticleEmitterProfile bursts saturate and clamp gracefully at kMaxActivePresentationParticles");
}

void test_sprint12_wave_c_priority_cooldown_period_transitions() {
    // 1. Overlapping prioritized rules & pitch zones: higher priority wins banner/telemetry/weather_override
    // even when defined earlier in the array!
    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":["
        "{\"id\":\"center_hi\",\"min_x\":100,\"max_x\":160,\"min_y\":90,\"max_y\":150,\"archetype\":\"night_championship\",\"priority\":25,\"cooldown_frames\":8},"
        "{\"id\":\"center_lo\",\"min_x\":110,\"max_x\":150,\"min_y\":100,\"max_y\":140,\"archetype\":\"overdrive_aura\",\"priority\":5,\"cooldown_frames\":8}"
        "],"
        "\"rules\":["
        "{\"id\":\"rule_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"weather_override\":\"fog_derby\",\"required_zone\":\"center_hi\",\"priority\":30,\"once_per_half\":true,\"cooldown_frames\":10},"
        "{\"id\":\"rule_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"weather_override\":\"stadium_rain\",\"required_zone\":\"center_lo\",\"priority\":10,\"once_per_half\":false,\"cooldown_frames\":5}"
        "]"
        "}";

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    std::string err;
    check(parse_boss_event_rules_json(pack_json, *disp, err) &&
          disp->rule_count() == 2u &&
          disp->rules()[0].priority == 30 &&
          disp->pitch_zones().count == 2u &&
          disp->pitch_zones().zones[0].priority == 25,
        "parses priority fields on both rules and pitch_zones");

    // Roundtrip serialize/parse preserves priority cleanly.
    const std::string exported = serialize_boss_event_pack_json(*disp, nullptr, nullptr, nullptr);
    auto disp2 = std::make_unique<BossEventRuleDispatcher>();
    check(parse_boss_event_rules_json(exported, *disp2, err) &&
          disp2->rules()[0].priority == 30 &&
          disp2->rules()[1].priority == 10 &&
          disp2->pitch_zones().zones[0].priority == 25,
        "serialize/parse roundtrip preserves priority on rules and pitch_zones");

    // Reject inverted pitch zone bounds in C++ upsert_pitch_zone.
    PitchTriggerZone bad_zone{};
    std::memcpy(bad_zone.id.data(), "bad", 4u);
    bad_zone.min_x = 180u;
    bad_zone.max_x = 100u;
    check(!disp->upsert_pitch_zone(bad_zone),
        "upsert_pitch_zone rejects inverted min_x > max_x bounds cleanly");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.actor_id = 10u;
    ev.intensity = 1.2f;

    BossMomentBannerText banner{};
    check(disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, &banner, 100, 0, {}, true, 128u, 120u, 10u) == 2u &&
          std::string_view(disp->telemetry().last_fired_rule_id.data()) == "rule_hi" &&
          ecs->weather_state().kind == StadiumWeatherKind::fog_derby,
        "higher-priority rule_hi wins last_fired_rule_id and fog_derby weather_override over lower-priority rule_lo");

    check(disp->evaluate_pitch_zones(128u, 120u, 10u, *ecs, kBallEntityId, true, &banner) == 2u &&
          std::string_view(disp->telemetry().last_triggered_pitch_zone.data()) == "center_hi" &&
          disp->telemetry().last_triggered_archetype == BossMomentArchetype::night_championship,
        "higher-priority overlapping PitchTriggerZone center_hi wins telemetry and archetype");

    // Half 1 cooldown suppresses rule_lo until frame_counter advances, and once_per_half suppresses rule_hi.
    check(disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, &banner, 95, 0, {}, true, 128u, 120u, 10u) == 0u,
        "cooldown & once_per_half suppress immediate re-fire in same half");

    // Period transition (halftime whistle / period_bucket 0 -> 1) cleanly re-arms both once_per_half AND center_hi zone_inside_.
    SimPresentationEvent whistle{};
    whistle.kind = SimPresentationEventKind::halftime_or_fulltime_whistle;
    (void)disp->evaluate_events(&whistle, 1u, 1u, *ecs, kBallEntityId, true, nullptr, 180, 0, {}, true, 128u, 120u, 10u);
    check(disp->evaluate_events(&ev, 1u, 1u, *ecs, kBallEntityId, true, &banner, 179, 0, {}, true, 128u, 120u, 10u) == 2u &&
          disp->evaluate_pitch_zones(128u, 120u, 10u, *ecs, kBallEntityId, true, &banner) == 2u &&
          std::string_view(disp->telemetry().last_fired_rule_id.data()) == "rule_hi",
        "halftime/period transition re-arms once_per_half rules, cooldowns, and center-circle zone entry");
}

void test_sprint12_wave_d_full_match_lifecycle_periods_and_priorities() {
    const std::string pack =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":["
        "{\"id\":\"box_outer\",\"min_x\":160,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"floodlight_surge\",\"priority\":-10,\"cooldown_frames\":10},"
        "{\"id\":\"box_inner\",\"min_x\":180,\"max_x\":255,\"min_y\":70,\"max_y\":170,\"archetype\":\"night_championship\",\"priority\":40,\"cooldown_frames\":10}"
        "],"
        "\"rules\":["
        "{\"id\":\"r_et_climax\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"weather_override\":\"fog_derby\",\"required_zone\":\"box_inner\",\"priority\":50,\"once_per_half\":true,\"min_clock\":0,\"max_clock\":180,\"min_score_diff\":-5,\"max_score_diff\":5},"
        "{\"id\":\"r_base_shot\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"weather_override\":\"dusk_sunset\",\"required_zone\":\"box_outer\",\"priority\":-5,\"once_per_half\":false,\"cooldown_frames\":6}"
        "]"
        "}";

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    std::string err;
    check(parse_boss_event_rules_json(pack, *disp, err) &&
          disp->rules()[0].priority == 50 &&
          disp->rules()[1].priority == -5 &&
          disp->pitch_zones().zones[0].priority == -10 &&
          disp->pitch_zones().zones[1].priority == 40,
        "Wave D parses signed positive/negative priorities on rules and pitch zones");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    SimPresentationEvent shot{};
    shot.kind = SimPresentationEventKind::special_shot_launch;
    shot.actor_id = 10u;
    shot.intensity = 1.25f;
    SimPresentationEvent whistle{};
    whistle.kind = SimPresentationEventKind::halftime_or_fulltime_whistle;

    // Classic Original lockout check: 0 fires across all periods.
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, false, nullptr, 120, 0, {}, true, 200u, 120u, 10u) == 0u &&
          disp->evaluate_pitch_zones(200u, 120u, 10u, *ecs, kBallEntityId, false) == 0u,
        "Wave D full-match dispatcher honors Classic Original lockout strictly");

    // 1st Half -> Halftime -> 2nd Half -> Extra Time 1 -> Extra Time 2.
    for (std::uint8_t period = 0u; period < 4u; ++period) {
        if (period > 0u) {
            (void)disp->evaluate_events(&whistle, 1u, period, *ecs, kBallEntityId, true, nullptr, 180, 0, {}, true, 128u, 120u, 10u);
        }
        BossMomentBannerText banner{};
        check(disp->evaluate_events(&shot, 1u, period, *ecs, kBallEntityId, true, &banner, 100, 0, {}, true, 200u, 120u, 10u) == 2u &&
              std::string_view(disp->telemetry().last_fired_rule_id.data()) == "r_et_climax" &&
              ecs->weather_state().kind == StadiumWeatherKind::fog_derby &&
              disp->evaluate_pitch_zones(200u, 120u, 10u, *ecs, kBallEntityId, true, &banner) == 2u &&
              std::string_view(disp->telemetry().last_triggered_pitch_zone.data()) == "box_inner",
            "Wave D re-arms overlapping prioritized rules/zones cleanly across all 4 match periods");
    }
    check(disp->telemetry().per_rule_fires[0] == 4u && disp->telemetry().per_rule_fires[1] == 4u,
        "Wave D records exact per-period fire counts across 1st half, 2nd half, ET1, and ET2");
}

void test_sprint13_wave_b_preemption_cooldown_and_pk_rearm() {
    const std::string json =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":["
        "{\"id\":\"pz_low\",\"min_x\":80,\"max_x\":180,\"min_y\":60,\"max_y\":180,\"archetype\":\"floodlight_surge\",\"priority\":5,\"cooldown_frames\":4},"
        "{\"id\":\"pz_tie_a\",\"min_x\":90,\"max_x\":170,\"min_y\":70,\"max_y\":170,\"archetype\":\"overdrive_aura\",\"priority\":20,\"cooldown_frames\":4},"
        "{\"id\":\"pz_tie_b\",\"min_x\":90,\"max_x\":170,\"min_y\":70,\"max_y\":170,\"archetype\":\"night_championship\",\"priority\":20,\"cooldown_frames\":4}"
        "],"
        "\"rules\":["
        "{\"id\":\"r_high\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"weather_override\":\"fog_derby\",\"priority\":40,\"cooldown_frames\":6,\"once_per_half\":true},"
        "{\"id\":\"r_mid\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"weather_override\":\"stadium_rain\",\"priority\":15,\"cooldown_frames\":3,\"once_per_half\":false},"
        "{\"id\":\"r_low\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"priority\":15,\"cooldown_frames\":3,\"once_per_half\":false},"
        "{\"id\":\"r_pk\",\"event_kind\":\"pk_shot_launch\",\"archetype\":\"night_championship\",\"priority\":50,\"once_per_half\":true}"
        "]"
        "}";

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    std::string err;
    check(parse_boss_event_rules_json(json, *disp, err),
        "Sprint 13 B multi-rule priority & tie-break JSON parses cleanly");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    SimPresentationEvent shot{};
    shot.kind = SimPresentationEventKind::special_shot_launch;
    shot.actor_id = 10u;
    shot.intensity = 1.2f;

    // 1. All 3 matching rules fire on period 0; equal-priority rules preserve insertion order (r_low after r_mid),
    // and highest-priority r_high preempts both -> priority_preempt_count == 2!
    BossMomentBannerText banner{};
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, true, &banner) == 3u,
        "all 3 matching special_shot_launch rules fire cleanly");
    const BossScriptHooksTelemetry t1 = disp->telemetry();
    check(t1.total_rule_fires == 3u &&
          t1.priority_preempt_count == 2u &&
          t1.suppressed_cooldown_count == 0u &&
          t1.last_fired_rule_priority == 40 &&
          std::string_view(t1.last_fired_rule_id.data()) == "r_high",
        "rule preemption increments priority_preempt_count=2 and sets last_fired_rule_priority=40");

    // 2. Overlapping zones: pz_low(5) < pz_tie_a(20) == pz_tie_b(20, later index wins) -> +2 preemptions!
    check(disp->evaluate_pitch_zones(120u, 120u, 10u, *ecs, kBallEntityId, true, &banner) == 3u,
        "all 3 overlapping zones trigger on entry");
    const BossScriptHooksTelemetry t2 = disp->telemetry();
    check(t2.priority_preempt_count == 4u &&
          t2.last_triggered_zone_priority == 20 &&
          std::string_view(t2.last_triggered_pitch_zone.data()) == "pz_tie_b",
        "equal-priority zone tie-break selects later insertion pz_tie_b and increments priority_preempt_count");

    // 3. Immediate next frame: r_high suppressed by once_per_half (+1), r_mid & r_low suppressed by cooldown_frames=3 (+2).
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, true, &banner) == 0u,
        "cooldown & once_per_half gate all 3 rules on frame 2");
    check(disp->telemetry().suppressed_cooldown_count == 3u,
        "suppressed_cooldown_count deterministically increments by 3 when all 3 qualifying rules are gated");

    // 4. Advance past cooldown_frames=3 (2 more calls): r_high still gated by once_per_half, r_mid & r_low re-fire!
    (void)disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, true, &banner); // frame 3: 3 more suppressed
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, true, &banner) == 2u &&
          std::string_view(disp->telemetry().last_fired_rule_id.data()) == "r_low" &&
          disp->telemetry().last_fired_rule_priority == 15,
        "once cooldown expires, lower-priority tie-broken r_low fires while r_high stays half-latched");

    // 5. Full period progression: 2H (1), ET1 (2), ET2 (3), PK (4) re-arm once_per_half cleanly via period transitions.
    for (std::uint8_t period = 1u; period <= 3u; ++period) {
        check(disp->evaluate_events(&shot, 1u, period, *ecs, kBallEntityId, true, &banner) == 3u &&
              std::string_view(disp->telemetry().last_fired_rule_id.data()) == "r_high" &&
              disp->telemetry().last_fired_rule_priority == 40,
            "period transition cleanly re-arms once_per_half highest-priority rule r_high");
    }
    SimPresentationEvent pk{};
    pk.kind = SimPresentationEventKind::pk_shot_launch;
    pk.actor_id = 10u;
    pk.intensity = 1.3f;
    check(disp->evaluate_events(&pk, 1u, 4u, *ecs, kBallEntityId, true, &banner) == 1u &&
          std::string_view(disp->telemetry().last_fired_rule_id.data()) == "r_pk" &&
          disp->telemetry().last_fired_rule_priority == 50,
        "PK period transition (bucket 4) arms and fires r_pk with priority 50 cleanly");
}

void test_sprint14_wave_b_ambient_rig_and_shader_morph_scene_roundtrip() {
    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();

    const std::string authored_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":[{\"id\":\"wb_shot\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":15,\"enabled\":true}],"
        "\"ambient_rig\":\"sunset_amber\","
        "\"shader_uniforms\":{\"bloom_boost\":1.35,\"vignette_strength\":0.45,\"grade_warmth\":0.30,\"morph_frames\":45}"
        "}";

    std::array<BossEventRule, kMaxBossEventRules> rules{};
    std::size_t rule_count = 0u;
    LightingSchedule sched{};
    ParticleEmitterProfileTable emitters{};
    PitchTriggerZoneTable zones{};
    BossEventPackSceneSummary summary{};
    std::string err;

    check(parse_boss_event_rules_json(
              authored_json, rules, rule_count, &sched, &emitters, &zones, &summary, err) &&
          err.empty() &&
          rule_count == 1u &&
          summary.has_ambient_rig &&
          summary.ambient_rig_id == AmbientLightRigPresetId::sunset_amber &&
          summary.has_shader_uniforms &&
          summary.shader_morph_frames == 45u &&
          std::abs(summary.shader_uniforms.bloom_boost - 1.35f) < 1e-4f,
        "Wave B parse_boss_event_rules_json accepts ambient_rig preset + shader_uniforms.morph_frames cleanly");

    disp->set_rules(rules.data(), rule_count);
    ecs->set_ambient_light_rig(summary.ambient_rig_id, true, true);
    ecs->set_shader_tuning(summary.shader_uniforms, true, summary.shader_morph_frames);
    for (int f = 0; f < 45; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }

    const std::string serialized_1 = serialize_boss_event_pack_json(*disp, *ecs);
    check(serialized_1.find("\"ambient_rig\":{\"id\":\"sunset_amber\"") != std::string::npos &&
          serialized_1.find("\"shader_morph\":{\"active\":false,\"remaining_frames\":0,\"total_frames\":45") != std::string::npos,
        "Wave B serialize_boss_event_pack_json emits ambient_rig and shader_morph telemetry deterministically");

    BossEventPackSceneSummary rt_sum{};
    std::array<BossEventRule, kMaxBossEventRules> rt_rules{};
    std::size_t rt_rcount = 0u;
    LightingSchedule rt_sched{};
    ParticleEmitterProfileTable rt_em{};
    PitchTriggerZoneTable rt_z{};
    check(parse_boss_event_rules_json(
              serialized_1, rt_rules, rt_rcount, &rt_sched, &rt_em, &rt_z, &rt_sum, err) &&
          rt_sum.has_ambient_rig &&
          rt_sum.ambient_rig_id == AmbientLightRigPresetId::sunset_amber &&
          rt_sum.has_shader_morph &&
          !rt_sum.shader_morph.active &&
          rt_sum.shader_morph.total_frames == 45u &&
          std::abs(rt_sum.shader_morph.progress_pct - 100.0f) < 0.1f,
        "Wave B round-trip re-parses exported ambient_rig and shader_morph accurately");

    auto ecs2 = std::make_unique<PresentationEcsWorld>();
    auto disp2 = std::make_unique<BossEventRuleDispatcher>();
    disp2->set_rules(rt_rules.data(), rt_rcount);
    ecs2->set_ambient_light_rig(rt_sum.ambient_rig_id, true, true);
    ecs2->set_shader_tuning(rt_sum.shader_uniforms, true, 45u);
    for (int f = 0; f < 45; ++f) {
        ecs2->step_presentation(1.0f / 60.0f);
    }
    const std::string serialized_2 = serialize_boss_event_pack_json(*disp2, *ecs2);
    check(serialized_1 == serialized_2 &&
          ecs->compute_fx_scene_digest() == ecs2->compute_fx_scene_digest(),
        "Wave B scene JSON round-trip produces byte-identical serialization and digest");

    // Atomic validation rejections for invalid ambient_rig / shader_morph / morph_frames.
    const char* bad_jsons[] = {
        "{\"schema_version\":1,\"rules\":[],\"ambient_rig\":\"neon_disco\"}",
        "{\"schema_version\":1,\"rules\":[],\"ambient_rig\":{\"id\":\"daylight\",\"bad_key\":1}}",
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":1.0,\"morph_frames\":301}}",
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":1.0,\"morph_frames\":2.5}}",
        "{\"schema_version\":1,\"rules\":[],\"shader_morph\":{\"active\":\"yes\"}}",
        "{\"schema_version\":1,\"rules\":[],\"shader_morph\":{\"total_frames\":400}}"
    };
    for (const char* bad : bad_jsons) {
        std::string bad_err;
        check(!parse_boss_event_rules_json(
                  bad, rt_rules, rt_rcount, &rt_sched, &rt_em, &rt_z, &rt_sum, bad_err) &&
              !bad_err.empty() &&
              rt_rcount == 1u &&
              rt_sum.ambient_rig_id == AmbientLightRigPresetId::sunset_amber,
            "Wave B rejects invalid ambient_rig / shader_morph / morph_frames atomically");
    }
}

void test_sprint14_wave_c_rule_zone_ambient_rig_morph_and_preemption() {
    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_low\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":10,\"ambient_rig\":\"overcast_fog\",\"morph_frames\":20,\"shader_uniforms\":{\"bloom_boost\":0.5}},"
        "  {\"id\":\"shot_high\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":50,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":12,\"shader_uniforms\":{\"bloom_boost\":1.4,\"vignette_strength\":0.6,\"grade_warmth\":-0.3}},"
        "  {\"id\":\"goal_rig\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"cooldown_frames\":0,\"priority\":40,\"ambient_rig\":\"sunset_amber\",\"morph_frames\":10},"
        "  {\"id\":\"whistle_rig\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":0,\"priority\":30,\"ambient_rig\":\"daylight\",\"morph_frames\":8}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"box_rig\",\"min_x\":180,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"cooldown_frames\":0,\"archetype\":\"overdrive_aura\",\"ambient_rig\":\"sunset_amber\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":1.1}}"
        "]"
        "}";

    std::array<BossEventRule, kMaxBossEventRules> rules{};
    std::size_t rule_count = 0u;
    LightingSchedule sched{};
    ParticleEmitterProfileTable emitters{};
    PitchTriggerZoneTable zones{};
    BossEventPackSceneSummary sum{};
    std::string err;
    check(parse_boss_event_rules_json(
              pack_json, rules, rule_count, &sched, &emitters, &zones, &sum, err) &&
          err.empty() &&
          rule_count == 4u &&
          zones.count == 1u &&
          rules[1].has_ambient_rig &&
          rules[1].ambient_rig_override == AmbientLightRigPresetId::floodlight_night &&
          rules[1].morph_frames == 12u &&
          rules[1].has_shader_uniforms &&
          zones.zones[0].has_ambient_rig &&
          zones.zones[0].ambient_rig_override == AmbientLightRigPresetId::sunset_amber &&
          zones.zones[0].morph_frames == 16u,
        "Wave C parses rule & pitch_zone ambient_rig + morph_frames + shader_uniforms cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    (void)disp->set_rules(rules.data(), rule_count);
    disp->set_pitch_zones(zones);

    SimPresentationEvent shot{};
    shot.kind = SimPresentationEventKind::special_shot_launch;
    shot.actor_id = 10u;
    shot.intensity = 1.2f;

    // 1. Original lockout skips triggers and rig/morph transitions cleanly.
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, false) == 0u &&
          disp->evaluate_pitch_zones(200u, 120u, 10u, *ecs, kBallEntityId, false) == 0u &&
          disp->telemetry().ambient_rig_transitions == 0u &&
          disp->telemetry().shader_morph_triggers == 0u &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::daylight,
        "Wave C Original lockout triggers 0 ambient_rig transitions and 0 shader_morphs");

    // 2. Rebirth priority preemption: high_rig wins floodlight_night + bloom_boost=1.4 over 12 ticks.
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, true) == 2u &&
          disp->telemetry().priority_preempt_count == 1u &&
          disp->telemetry().ambient_rig_transitions == 2u &&
          disp->telemetry().shader_morph_triggers == 2u &&
          ecs->shader_morph().active &&
          ecs->shader_morph().morph_frames_total == 12u,
        "Wave C special_shot_launch preemption starts high-priority 12-frame floodlight_night & uniform morph");

    for (int f = 0; f < 12; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->shader_morph().active &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::floodlight_night &&
          std::abs(ecs->shader_tuning().bloom_boost - 1.4f) < 1e-4f,
        "Wave C rule-triggered morph settles onto high-priority floodlight_night and bloom_boost=1.4");

    // 3. PitchTriggerZone entry triggers sunset_amber + bloom_boost=1.1 over 16 frames.
    check(disp->evaluate_pitch_zones(200u, 120u, 10u, *ecs, kBallEntityId, true) == 1u &&
          disp->telemetry().ambient_rig_transitions == 3u &&
          disp->telemetry().shader_morph_triggers == 3u,
        "Wave C pitch_zone entry triggers sunset_amber rig + 16-frame uniform morph");
    for (int f = 0; f < 16; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(ecs->ambient_light_rig().id == AmbientLightRigPresetId::sunset_amber &&
          std::abs(ecs->shader_tuning().bloom_boost - 1.1f) < 1e-4f,
        "Wave C zone-triggered morph settles onto sunset_amber and bloom_boost=1.1");

    // 4. Halftime/whistle rule resets ambient_rig back to daylight cleanly.
    SimPresentationEvent whistle{};
    whistle.kind = SimPresentationEventKind::halftime_or_fulltime_whistle;
    check(disp->evaluate_events(&whistle, 1u, 1u, *ecs, kBallEntityId, true) == 1u,
        "Wave C whistle rule triggers daylight transition");
    for (int f = 0; f < 8; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(ecs->ambient_light_rig().id == AmbientLightRigPresetId::daylight,
        "Wave C whistle rule settles back onto daylight rig");

    // 5. Serialize -> re-parse round-trip preserves rule/zone rig & morph_frames + rejects invalid overrides.
    const std::string roundtrip_json = serialize_boss_event_pack_json(*disp, *ecs);
    std::array<BossEventRule, kMaxBossEventRules> r2{};
    std::size_t rc2 = 0u;
    PitchTriggerZoneTable z2{};
    BossEventPackSceneSummary s2{};
    check(parse_boss_event_rules_json(
              roundtrip_json, r2, rc2, &sched, &emitters, &z2, &s2, err) &&
          rc2 == 4u && z2.count == 1u &&
          r2[1].has_ambient_rig && r2[1].ambient_rig_override == AmbientLightRigPresetId::floodlight_night &&
          r2[1].morph_frames == 12u &&
          z2.zones[0].has_ambient_rig && z2.zones[0].morph_frames == 16u,
        "Wave C serialize -> parse round-trip preserves rule & zone ambient_rig/morph_frames");

    const char* bad_triggers[] = {
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"ambient_rig\":\"bad_rig\"}]}",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"morph_frames\":301}]}",
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"z\",\"min_x\":0,\"max_x\":10,\"min_y\":0,\"max_y\":10,\"archetype\":\"floodlight_surge\",\"morph_frames\":-1}]}"
    };
    for (const char* bad : bad_triggers) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, r2, rc2, &sched, &emitters, &z2, &s2, berr) &&
              rc2 == 4u,
            "Wave C rejects invalid rule/zone ambient_rig or out-of-range morph_frames atomically");
    }
}

void test_sprint15_wave_a_hd2d_camera_scene_parse_serialize_roundtrip() {
    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":[{\"id\":\"r1\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\"}],"
        "\"hd2d_camera\":{\"active\":true,\"pitch_tilt_deg\":24.0,\"fov_deg\":38.0,\"camera_height\":220.0,\"dof_focal_distance\":195.0,\"dof_strength\":0.60}"
        "}";
    std::array<BossEventRule, kMaxBossEventRules> rules{};
    std::size_t rcount = 0u;
    LightingSchedule sched{};
    ParticleEmitterProfileTable emitters{};
    PitchTriggerZoneTable zones{};
    BossEventPackSceneSummary sum{};
    std::string err;
    check(parse_boss_event_rules_json(
              pack_json, rules, rcount, &sched, &emitters, &zones, &sum, err) &&
          err.empty() &&
          sum.has_hd2d_camera &&
          is_hd2d_camera_active(sum.hd2d_camera) &&
          sum.hd2d_camera.pitch_tilt_deg == 24.0f &&
          sum.hd2d_camera.fov_deg == 38.0f &&
          sum.hd2d_camera.camera_height == 220.0f &&
          sum.hd2d_camera.dof_focal_distance == 195.0f &&
          std::abs(sum.hd2d_camera.dof_strength - 0.60f) < 1e-4f,
        "Sprint 15 A parses boss_events.json hd2d_camera cleanly");

    auto disp1 = std::make_unique<BossEventRuleDispatcher>();
    auto ecs1 = std::make_unique<PresentationEcsWorld>();
    (void)disp1->set_rules(rules.data(), rcount);
    ecs1->set_hd2d_camera(sum.hd2d_camera, true);
    const std::string ser1 = serialize_boss_event_pack_json(*disp1, *ecs1);

    std::array<BossEventRule, kMaxBossEventRules> rules2{};
    std::size_t rcount2 = 0u;
    BossEventPackSceneSummary sum2{};
    check(parse_boss_event_rules_json(
              ser1, rules2, rcount2, &sched, &emitters, &zones, &sum2, err) &&
          sum2.has_hd2d_camera &&
          sum2.hd2d_camera.pitch_tilt_deg == 24.0f &&
          std::abs(sum2.hd2d_camera.dof_strength - 0.60f) < 1e-4f,
        "Sprint 15 A serialize -> parse preserves hd2d_camera");

    auto disp2 = std::make_unique<BossEventRuleDispatcher>();
    auto ecs2 = std::make_unique<PresentationEcsWorld>();
    (void)disp2->set_rules(rules2.data(), rcount2);
    ecs2->set_hd2d_camera(sum2.hd2d_camera, true);
    const std::string ser2 = serialize_boss_event_pack_json(*disp2, *ecs2);
    check(ser1 == ser2 && ecs1->compute_fx_scene_digest() == ecs2->compute_fx_scene_digest(),
        "Sprint 15 A hd2d_camera scene round-trip yields byte-identical JSON and digest");

    const char* bad_hd2d[] = {
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{}}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"unknown_k\":1}}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"pitch_tilt_deg\":46.0}}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"fov_deg\":19.0}}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"camera_height\":405.0}}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"dof_focal_distance\":45.0}}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"dof_strength\":1.2}}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"active\":\"true\"}}"
    };
    for (const char* bad : bad_hd2d) {
        std::string berr;
        check(!parse_boss_event_rules_json(
                  bad, rules2, rcount2, &sched, &emitters, &zones, &sum2, berr) &&
              !berr.empty() &&
              rcount2 == 1u &&
              sum2.hd2d_camera.pitch_tilt_deg == 24.0f,
            "Sprint 15 A rejects invalid hd2d_camera scene payloads atomically");
    }
}

void test_sprint15_wave_b_rule_and_zone_hd2d_camera_overrides() {
    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_cam_low\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":15,\"hd2d_camera\":{\"pitch_tilt_deg\":16.0,\"horizon_fog_density\":0.25,\"ground_shadow_strength\":0.20}},"
        "  {\"id\":\"shot_cam_high\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":65,\"hd2d_camera\":{\"pitch_tilt_deg\":30.0,\"fov_deg\":38.0,\"camera_height\":230.0,\"dof_focal_distance\":190.0,\"dof_strength\":0.75,\"horizon_fog_density\":0.65,\"ground_shadow_strength\":0.55}},"
        "  {\"id\":\"goal_cam\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"cooldown_frames\":0,\"priority\":50,\"hd2d_camera\":{\"pitch_tilt_deg\":22.0,\"horizon_fog_density\":0.50,\"ground_shadow_strength\":0.40}},"
        "  {\"id\":\"whistle_cam_reset\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":0,\"priority\":40,\"hd2d_camera\":{\"active\":false}}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"penalty_cam_zone\",\"min_x\":176,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"cooldown_frames\":0,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"pitch_tilt_deg\":24.0,\"fov_deg\":42.0,\"camera_height\":200.0,\"dof_focal_distance\":175.0,\"dof_strength\":0.50,\"horizon_fog_density\":0.45,\"ground_shadow_strength\":0.80}}"
        "]"
        "}";

    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto sched = std::make_unique<LightingSchedule>();
    auto emitters = std::make_unique<ParticleEmitterProfileTable>();
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto sum = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(
              pack_json, *rules, rcount, sched.get(), emitters.get(), zones.get(), sum.get(), err) &&
          err.empty() &&
          rcount == 4u &&
          zones->count == 1u &&
          (*rules)[1].has_hd2d_camera &&
          std::abs((*rules)[1].hd2d_camera.horizon_fog_density - 0.65f) < 1e-4f &&
          std::abs((*rules)[1].hd2d_camera.ground_shadow_strength - 0.55f) < 1e-4f &&
          (*rules)[3].has_hd2d_camera &&
          !is_hd2d_camera_active((*rules)[3].hd2d_camera) &&
          zones->zones[0].has_hd2d_camera &&
          std::abs(zones->zones[0].hd2d_camera.ground_shadow_strength - 0.80f) < 1e-4f,
        "Sprint 15 B parses rule & pitch_zone hd2d_camera overrides cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    (void)disp->set_rules(rules->data(), rcount);
    disp->set_pitch_zones(*zones);

    SimPresentationEvent shot{};
    shot.kind = SimPresentationEventKind::special_shot_launch;
    shot.actor_id = 10u;
    shot.intensity = 1.1f;

    // 1. Classic Original lockout leaves hd2d_camera inactive and triggers=0.
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, false) == 0u &&
          disp->evaluate_pitch_zones(200u, 120u, 1u, *ecs, kBallEntityId, false) == 0u &&
          disp->telemetry().hd2d_camera_triggers == 0u &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Sprint 15 B Original lockout suppresses rule/zone hd2d_camera overrides");

    // 2. Rebirth special_shot_launch priority preemption picks shot_cam_high (30 deg, fog=0.65, shadow=0.55).
    check(disp->evaluate_events(&shot, 1u, 10u, *ecs, kBallEntityId, true) == 2u &&
          disp->telemetry().priority_preempt_count == 1u &&
          disp->telemetry().hd2d_camera_triggers == 2u &&
          std::abs(ecs->hd2d_camera().pitch_tilt_deg - 30.0f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().horizon_fog_density - 0.65f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().ground_shadow_strength - 0.55f) < 1e-4f,
        "Sprint 15 B special_shot_launch preemption activates high-priority hd2d_camera with fog+shadow");

    // 3. Pitch zone override updates hd2d_camera inside penalty box.
    check(disp->evaluate_pitch_zones(210u, 120u, 20u, *ecs, kBallEntityId, true) == 1u &&
          disp->telemetry().hd2d_camera_triggers == 3u &&
          std::abs(ecs->hd2d_camera().pitch_tilt_deg - 24.0f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().ground_shadow_strength - 0.80f) < 1e-4f,
        "Sprint 15 B pitch_zone entry activates penalty_cam_zone hd2d_camera override");

    // 4. Whistle rule explicitly resets hd2d_camera back to flat 2D identity.
    SimPresentationEvent whistle{};
    whistle.kind = SimPresentationEventKind::halftime_or_fulltime_whistle;
    check(disp->evaluate_events(&whistle, 1u, 30u, *ecs, kBallEntityId, true) == 1u &&
          disp->telemetry().hd2d_camera_triggers == 4u &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Sprint 15 B whistle hd2d_camera active=false resets camera back to 2D identity");

    // 5. Serialize -> parse -> re-serialize round-trip preserves rule & zone hd2d_camera overrides byte-identically.
    ecs->reset();
    const std::string ser1 = serialize_boss_event_pack_json(*disp, *ecs);
    auto rules2 = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount2 = 0u;
    auto zones2 = std::make_unique<PitchTriggerZoneTable>();
    auto sum2 = std::make_unique<BossEventPackSceneSummary>();
    std::string err2;
    check(parse_boss_event_rules_json(
              ser1, *rules2, rcount2, sched.get(), emitters.get(), zones2.get(), sum2.get(), err2) &&
          err2.empty() &&
          rcount2 == 4u &&
          (*rules2)[1].has_hd2d_camera &&
          std::abs((*rules2)[1].hd2d_camera.horizon_fog_density - 0.65f) < 1e-4f &&
          zones2->zones[0].has_hd2d_camera &&
          std::abs(zones2->zones[0].hd2d_camera.ground_shadow_strength - 0.80f) < 1e-4f,
        "Sprint 15 B serialize_boss_event_pack_json round-trips rule and zone hd2d_camera overrides");

    auto disp2 = std::make_unique<BossEventRuleDispatcher>();
    auto ecs2 = std::make_unique<PresentationEcsWorld>();
    (void)disp2->set_rules(rules2->data(), rcount2);
    disp2->set_pitch_zones(*zones2);
    check(serialize_boss_event_pack_json(*disp2, *ecs2) == ser1,
        "Sprint 15 B rule/zone hd2d_camera serialization round-trip is byte-identical");

    // 6. Atomic rejection of out-of-range rule/zone horizon_fog_density & ground_shadow_strength.
    const char* bad_overrides[] = {
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"horizon_fog_density\":1.5}}]}",
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"ground_shadow_strength\":-0.1}}]}",
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"z\",\"min_x\":0,\"max_x\":50,\"min_y\":0,\"max_y\":50,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"horizon_fog_density\":-0.2}}]}",
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"z\",\"min_x\":0,\"max_x\":50,\"min_y\":0,\"max_y\":50,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"ground_shadow_strength\":1.2}}]}"
    };
    for (const char* bad : bad_overrides) {
        std::string berr;
        check(!parse_boss_event_rules_json(
                  bad, *rules2, rcount2, sched.get(), emitters.get(), zones2.get(), sum2.get(), berr) &&
              !berr.empty() &&
              rcount2 == 4u &&
              zones2->count == 1u,
            "Sprint 15 B rejects invalid rule/zone hd2d_camera fog/shadow bounds atomically");
    }
}

void test_sprint15_wave_c_hd2d_camera_morph_rules_and_zones() {
    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_morph\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":50,\"hd2d_morph_frames\":20,\"hd2d_camera\":{\"pitch_tilt_deg\":32.0,\"fov_deg\":38.0,\"camera_height\":240.0,\"dof_focal_distance\":200.0,\"dof_strength\":0.80,\"horizon_fog_density\":0.60,\"ground_shadow_strength\":0.40}},"
        "  {\"id\":\"whistle_morph_flat\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":0,\"priority\":40,\"hd2d_camera\":{\"active\":false,\"morph_frames\":10}}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"box_morph_zone\",\"min_x\":176,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"cooldown_frames\":0,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"pitch_tilt_deg\":20.0,\"horizon_fog_density\":0.40,\"ground_shadow_strength\":0.60,\"morph_frames\":12}}"
        "],"
        "\"hd2d_camera\":{\"pitch_tilt_deg\":12.0,\"dof_strength\":0.20,\"horizon_fog_density\":0.20,\"ground_shadow_strength\":0.20,\"morph_frames\":8}"
        "}";

    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto sched = std::make_unique<LightingSchedule>();
    auto emitters = std::make_unique<ParticleEmitterProfileTable>();
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto sum = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(
              pack_json, *rules, rcount, sched.get(), emitters.get(), zones.get(), sum.get(), err) &&
          err.empty() &&
          rcount == 2u &&
          (*rules)[0].hd2d_morph_frames == 20u &&
          (*rules)[1].hd2d_morph_frames == 10u &&
          zones->zones[0].hd2d_morph_frames == 12u &&
          sum->hd2d_camera_morph_frames == 8u,
        "Sprint 15 C parses hd2d_morph_frames and nested hd2d_camera.morph_frames cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    (void)disp->set_rules(rules->data(), rcount);
    disp->set_pitch_zones(*zones);

    // 1. Original lockout skips HD-2D camera morph cleanly.
    SimPresentationEvent shot{};
    shot.kind = SimPresentationEventKind::special_shot_launch;
    shot.actor_id = 10u;
    shot.intensity = 1.1f;
    check(disp->evaluate_events(&shot, 1u, 0u, *ecs, kBallEntityId, false) == 0u &&
          disp->evaluate_pitch_zones(200u, 120u, 1u, *ecs, kBallEntityId, false) == 0u &&
          !ecs->hd2d_camera_morph().active &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Sprint 15 C Classic Original lockout prevents HD-2D camera morph");

    // 2. Smoothstep morph check over 20 frames (t=0.25 -> smoothstep=0.15625, exact settle at tick 20).
    check(disp->evaluate_events(&shot, 1u, 10u, *ecs, kBallEntityId, true) == 1u &&
          ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph_summary().total_frames == 20u &&
          ecs->hd2d_camera_morph_summary().remaining_frames == 20u,
        "Sprint 15 C rule triggers 20-frame HD-2D smoothstep morph");
    for (int f = 0; f < 5; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const float expected_pitch_t5 = 32.0f * (0.25f * 0.25f * (3.0f - 2.0f * 0.25f));
    check(ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph_summary().remaining_frames == 15u &&
          std::abs(ecs->hd2d_camera().pitch_tilt_deg - expected_pitch_t5) < 1e-4f &&
          std::abs(ecs->hd2d_camera_morph_summary().progress_pct - 25.0f) < 1e-3f,
        "Sprint 15 C quarter-way morph follows exact smoothstep envelope");
    for (int f = 0; f < 15; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph_summary().remaining_frames == 0u &&
          std::abs(ecs->hd2d_camera_morph_summary().progress_pct - 100.0f) < 1e-3f &&
          ecs->hd2d_camera().pitch_tilt_deg == 32.0f &&
          ecs->hd2d_camera().horizon_fog_density == 0.60f &&
          ecs->hd2d_camera().ground_shadow_strength == 0.40f,
        "Sprint 15 C 20-frame HD-2D morph settles bit-identically onto target rig");

    // 3. Zone nested morph_frames (12 ticks) + serialization round-trip mid-morph.
    check(disp->evaluate_pitch_zones(200u, 120u, 30u, *ecs, kBallEntityId, true) == 1u &&
          ecs->hd2d_camera_morph_summary().total_frames == 12u,
        "Sprint 15 C zone nested hd2d_camera.morph_frames triggers 12-frame morph");
    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const std::string ser1 = serialize_boss_event_pack_json(*disp, *ecs);
    auto rules2 = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount2 = 0u;
    auto zones2 = std::make_unique<PitchTriggerZoneTable>();
    auto sum2 = std::make_unique<BossEventPackSceneSummary>();
    std::string err2;
    check(parse_boss_event_rules_json(
              ser1, *rules2, rcount2, sched.get(), emitters.get(), zones2.get(), sum2.get(), err2) &&
          err2.empty() &&
          (*rules2)[0].hd2d_morph_frames == 20u &&
          zones2->zones[0].hd2d_morph_frames == 12u &&
          sum2->has_hd2d_camera_morph &&
          sum2->hd2d_camera_morph.active &&
          sum2->hd2d_camera_morph.remaining_frames == 6u &&
          sum2->hd2d_camera_morph.total_frames == 12u,
        "Sprint 15 C serialize/parse round-trips hd2d_morph_frames and mid-morph hd2d_camera_morph");

    // 4. Atomic rejection on invalid morph_frames & conflicting rule hd2d_morph_frames vs nested morph_frames.
    const char* bad_morphs[] = {
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_morph_frames\":301}]}",
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_morph_frames\":2.5}]}",
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_morph_frames\":10,\"hd2d_camera\":{\"pitch_tilt_deg\":20.0,\"morph_frames\":15}}]}",
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"z\",\"min_x\":0,\"max_x\":50,\"min_y\":0,\"max_y\":50,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"pitch_tilt_deg\":20.0,\"morph_frames\":-1}}]}",
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera_morph\":{\"total_frames\":400}}"
    };
    for (const char* bad : bad_morphs) {
        std::string berr;
        check(!parse_boss_event_rules_json(
                  bad, *rules2, rcount2, sched.get(), emitters.get(), zones2.get(), sum2.get(), berr) &&
              !berr.empty() &&
              rcount2 == 2u &&
              sum2->hd2d_camera_morph.remaining_frames == 6u,
            "Sprint 15 C rejects invalid hd2d_camera morph payloads atomically");
    }
}

void test_sprint16_wave_b_rule_and_zone_hd2d_presets() {
    const std::string pack_json = R"({
        "schema_version": 1,
        "rules": [
            {
                "id": "r_diorama",
                "event_kind": "ball_kick",
                "cooldown_frames": 0,
                "priority": 10,
                "archetype": "overdrive_aura",
                "hd2d_camera_preset": "hd2d_diorama"
            },
            {
                "id": "r_duel_ovr",
                "event_kind": "special_shot_launch",
                "cooldown_frames": 0,
                "priority": 20,
                "archetype": "floodlight_surge",
                "hd2d_camera": {
                    "preset": "hd2d_duel_closeup",
                    "ground_shadow_strength": 0.90,
                    "morph_frames": 8
                }
            }
        ],
        "pitch_zones": [
            {
                "id": "z_night_rain",
                "min_x": 150,
                "max_x": 240,
                "min_y": 30,
                "max_y": 190,
                "cooldown_frames": 0,
                "archetype": "stadium_rain",
                "hd2d_camera_preset": "hd2d_night_rain",
                "hd2d_morph_frames": 10
            }
        ]
    })";

    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    std::string err;
    check(parse_boss_event_rules_json(pack_json, *rules, rcount, nullptr, nullptr, zones.get(), nullptr, err) &&
          rcount == 2u &&
          zones->count == 1u &&
          (*rules)[0].has_hd2d_preset &&
          (*rules)[0].hd2d_camera_preset == Hd2dCameraPresetId::hd2d_diorama &&
          (*rules)[1].has_hd2d_preset &&
          (*rules)[1].hd2d_camera_preset == Hd2dCameraPresetId::hd2d_duel_closeup &&
          (*rules)[1].hd2d_morph_frames == 8u &&
          zones->zones[0].has_hd2d_preset &&
          zones->zones[0].hd2d_camera_preset == Hd2dCameraPresetId::hd2d_night_rain &&
          zones->zones[0].hd2d_morph_frames == 10u,
        "Sprint 16 B parses rule and zone hd2d_camera_preset + nested preset overrides cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    check(disp->set_rules(rules->data(), rcount), "Sprint 16 B sets rules");
    disp->set_pitch_zones(*zones);
    auto ecs = std::make_unique<PresentationEcsWorld>();

    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::ball_kick;
    ev.intensity = 1.0f;
    // Classic Original (!allow_rebirth_fx) strictly bypassed.
    check(disp->evaluate_events(&ev, 1u, 10u, *ecs, kBallEntityId, false) == 0u &&
          ecs->hd2d_camera_preset() == Hd2dCameraPresetId::classic_flat,
        "Sprint 16 B Classic Original bypasses rule preset triggers");

    // Unlocked triggers diorama preset directly.
    check(disp->evaluate_events(&ev, 1u, 10u, *ecs, kBallEntityId, true) == 1u &&
          ecs->hd2d_camera_preset() == Hd2dCameraPresetId::hd2d_diorama &&
          !ecs->hd2d_camera_preset_is_custom() &&
          ecs->hd2d_camera_preset_label() == "hd2d_diorama",
        "Sprint 16 B rule hd2d_camera_preset updates PresentationEcsWorld preset");

    // Special shot triggers nested preset + field override -> settles to custom with 0.90 shadow.
    ev.kind = SimPresentationEventKind::special_shot_launch;
    check(disp->evaluate_events(&ev, 1u, 10u, *ecs, kBallEntityId, true) == 1u &&
          ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph_summary().total_frames == 8u,
        "Sprint 16 B nested preset + override rule starts 8-frame morph");
    for (int f = 0; f < 8; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_preset_is_custom() &&
          std::abs(ecs->hd2d_camera().pitch_tilt_deg - 34.0f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().ground_shadow_strength - 0.90f) < 1e-4f,
        "Sprint 16 B overridden preset rule settles to custom with preserved overrides");

    // Pitch zone entry triggers hd2d_night_rain morph over 10 frames.
    check(disp->evaluate_pitch_zones(200u, 100u, true, *ecs, kBallEntityId, true) == 1u,
        "Sprint 16 B pitch zone triggers hd2d_night_rain preset");
    for (int f = 0; f < 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_preset() == Hd2dCameraPresetId::hd2d_night_rain &&
          !ecs->hd2d_camera_preset_is_custom(),
        "Sprint 16 B pitch zone preset morph settles cleanly on hd2d_night_rain");

    // Serialize + re-parse roundtrip & atomic invalid rejection.
    const std::string roundtrip_json = serialize_boss_event_pack_json(*disp, *ecs);
    auto rules2 = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount2 = 0u;
    auto zones2 = std::make_unique<PitchTriggerZoneTable>();
    std::string rerr;
    check(parse_boss_event_rules_json(roundtrip_json, *rules2, rcount2, nullptr, nullptr, zones2.get(), nullptr, rerr) &&
          rcount2 == 2u &&
          (*rules2)[0].has_hd2d_preset &&
          (*rules2)[0].hd2d_camera_preset == Hd2dCameraPresetId::hd2d_diorama &&
          zones2->count == 1u &&
          zones2->zones[0].has_hd2d_preset &&
          zones2->zones[0].hd2d_camera_preset == Hd2dCameraPresetId::hd2d_night_rain,
        "Sprint 16 B serialize/parse round-trips rule and zone hd2d_camera_preset cleanly");

    const char* bad_packs[] = {
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_camera_preset\":\"bad_preset\"}]}",
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_camera_preset\":\"hd2d_diorama\",\"hd2d_camera\":{\"preset\":\"hd2d_broadcast\"}}]}",
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"z\",\"min_x\":0,\"max_x\":50,\"min_y\":0,\"max_y\":50,\"archetype\":\"overdrive_aura\",\"hd2d_camera_preset\":123}]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, *rules2, rcount2, nullptr, nullptr, zones2.get(), nullptr, berr) &&
              !berr.empty() &&
              rcount2 == 2u &&
              zones2->count == 1u,
            "Sprint 16 B atomically rejects invalid/conflicting rule and zone presets");
    }
}

void test_sprint17_wave_a_shadow_softness_and_contrast_rules_zones() {
    const std::string pack = R"({
        "schema_version": 1,
        "hd2d_camera": {
            "preset": "hd2d_diorama",
            "shadow_softness": 0.72,
            "ambient_contrast": 1.24
        },
        "rules": [
            {
                "id": "s17a_rule",
                "event_kind": "goal_scored",
                "archetype": "overdrive_aura",
                "hd2d_camera": {
                    "preset": "hd2d_duel_closeup",
                    "shadow_softness": 0.85,
                    "ambient_contrast": 1.38
                }
            }
        ],
        "pitch_zones": [
            {
                "id": "s17a_zone",
                "min_x": 150,
                "max_x": 250,
                "min_y": 20,
                "max_y": 210,
                "archetype": "stadium_rain",
                "hd2d_camera": {
                    "preset": "hd2d_night_rain",
                    "shadow_softness": 0.90,
                    "ambient_contrast": 0.82
                }
            }
        ]
    })";
    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), err) &&
          rcount == 1u &&
          zones->count == 1u &&
          scene->has_hd2d_camera &&
          std::abs(scene->hd2d_camera.shadow_softness - 0.72f) < 1e-4f &&
          std::abs(scene->hd2d_camera.ambient_contrast - 1.24f) < 1e-4f &&
          std::abs((*rules)[0].hd2d_camera.shadow_softness - 0.85f) < 1e-4f &&
          std::abs((*rules)[0].hd2d_camera.ambient_contrast - 1.38f) < 1e-4f &&
          std::abs(zones->zones[0].hd2d_camera.shadow_softness - 0.90f) < 1e-4f &&
          std::abs(zones->zones[0].hd2d_camera.ambient_contrast - 0.82f) < 1e-4f,
        "Sprint 17 A parses scene/rule/zone shadow_softness and ambient_contrast cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    (void)disp->set_rules(rules->data(), rcount);
    disp->set_pitch_zones(*zones);
    ecs->set_hd2d_camera(scene->hd2d_camera, true);
    const std::string rt_json = serialize_boss_event_pack_json(*disp, *ecs);
    auto rules2 = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount2 = 0u;
    auto zones2 = std::make_unique<PitchTriggerZoneTable>();
    auto scene2 = std::make_unique<BossEventPackSceneSummary>();
    std::string rerr;
    check(parse_boss_event_rules_json(rt_json, *rules2, rcount2, nullptr, nullptr, zones2.get(), scene2.get(), rerr) &&
          std::abs(scene2->hd2d_camera.shadow_softness - 0.72f) < 1e-4f &&
          std::abs(scene2->hd2d_camera.ambient_contrast - 1.24f) < 1e-4f &&
          std::abs((*rules2)[0].hd2d_camera.shadow_softness - 0.85f) < 1e-4f &&
          std::abs(zones2->zones[0].hd2d_camera.ambient_contrast - 0.82f) < 1e-4f,
        "Sprint 17 A serialize/parse round-trips shadow_softness and ambient_contrast cleanly");

    const char* bad_packs[] = {
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"shadow_softness\":1.2}}]}",
        "{\"schema_version\":1,\"rules\":[{\"id\":\"r\",\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"ambient_contrast\":0.4}}]}",
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"z\",\"min_x\":0,\"max_x\":50,\"min_y\":0,\"max_y\":50,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"ambient_contrast\":1.6}}]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, *rules2, rcount2, nullptr, nullptr, zones2.get(), scene2.get(), berr) &&
              !berr.empty() &&
              rcount2 == 1u &&
              zones2->count == 1u,
            "Sprint 17 A atomically rejects out-of-range shadow_softness and ambient_contrast");
    }
}

void test_sprint17_wave_b_sprite_rim_scene_roundtrip() {
    static_assert(sizeof(BossEventRule) <= 320u, "BossEventRule must stay <= 320B");
    static_assert(sizeof(PitchTriggerZone) <= 192u, "PitchTriggerZone must stay <= 192B");

    const char* pack_json = R"({
        "schema_version": 1,
        "hd2d_camera": {"preset": "hd2d_diorama"},
        "sprite_rim": {
            "intensity": 0.65,
            "thickness_px": 2.5,
            "r": 1.0,
            "g": 0.85,
            "b": 0.35,
            "angle_deg": 135.0
        },
        "rules": []
    })";
    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(pack_json, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), err) &&
          scene->has_sprite_rim &&
          std::abs(scene->sprite_rim.intensity - 0.65f) < 1e-4f &&
          std::abs(scene->sprite_rim.thickness_px - 2.5f) < 1e-4f &&
          std::abs(scene->sprite_rim.angle_deg - 135.0f) < 1e-4f,
        "Sprint 17 B parses top-level sprite_rim scene block cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_hd2d_camera(scene->hd2d_camera, true);
    ecs->set_sprite_rim(scene->sprite_rim, true);
    const std::string exported = serialize_boss_event_pack_json(*disp, *ecs);

    auto scene2 = std::make_unique<BossEventPackSceneSummary>();
    std::string rerr;
    check(parse_boss_event_rules_json(exported, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), rerr) &&
          scene2->has_sprite_rim &&
          std::abs(scene2->sprite_rim.intensity - 0.65f) < 1e-4f &&
          std::abs(scene2->sprite_rim.g - 0.85f) < 1e-4f &&
          std::abs(scene2->sprite_rim.angle_deg - 135.0f) < 1e-4f,
        "Sprint 17 B serialize/parse round-trips sprite_rim cleanly");

    const char* bad_packs[] = {
        "{\"schema_version\":1,\"sprite_rim\":{\"intensity\":1.5},\"rules\":[]}",
        "{\"schema_version\":1,\"sprite_rim\":{\"thickness_px\":0.2},\"rules\":[]}",
        "{\"schema_version\":1,\"sprite_rim\":{\"angle_deg\":400.0},\"rules\":[]}",
        "{\"schema_version\":1,\"sprite_rim\":{\"r\":-0.1},\"rules\":[]}",
        "{\"schema_version\":1,\"sprite_rim\":{\"unknown_key\":1.0},\"rules\":[]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), berr) &&
              !berr.empty() &&
              scene2->has_sprite_rim &&
              std::abs(scene2->sprite_rim.intensity - 0.65f) < 1e-4f,
            "Sprint 17 B atomically rejects invalid or unknown sprite_rim fields");
    }
}

void test_sprint17_wave_c_rule_zone_sprite_rim_morph_roundtrip() {
    static_assert(sizeof(BossEventRule) <= 320u, "BossEventRule must stay <= 320B");
    static_assert(sizeof(PitchTriggerZone) <= 192u, "PitchTriggerZone must stay <= 192B");

    const char* pack_json = R"({
        "schema_version": 1,
        "rules": [
            {
                "id": "r_rim_shot",
                "event_kind": "special_shot_launch",
                "cooldown_frames": 0,
                "archetype": "overdrive_aura",
                "hd2d_camera": {
                    "preset": "hd2d_duel_closeup",
                    "shadow_softness": 0.88,
                    "ambient_contrast": 1.28,
                    "morph_frames": 10
                },
                "sprite_rim": {
                    "intensity": 0.82,
                    "thickness_px": 2.75,
                    "r": 1.0,
                    "g": 0.78,
                    "b": 0.25,
                    "angle_deg": 180.0
                }
            }
        ],
        "pitch_zones": [
            {
                "id": "z_rim_box",
                "min_x": 160,
                "max_x": 240,
                "min_y": 40,
                "max_y": 200,
                "cooldown_frames": 0,
                "archetype": "floodlight_surge",
                "sprite_rim": {
                    "intensity": 0.60,
                    "thickness_px": 2.0,
                    "r": 0.40,
                    "g": 0.85,
                    "b": 1.0,
                    "angle_deg": 45.0,
                    "morph_frames": 8
                }
            }
        ]
    })";

    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    std::string err;
    check(parse_boss_event_rules_json(pack_json, *rules, rcount, nullptr, nullptr, zones.get(), nullptr, err) &&
          rcount == 1u &&
          zones->count == 1u &&
          (*rules)[0].has_sprite_rim &&
          (*rules)[0].hd2d_morph_frames == 10u &&
          std::abs((*rules)[0].sprite_rim.intensity - 0.82f) < 1e-4f &&
          zones->zones[0].has_sprite_rim &&
          zones->zones[0].hd2d_morph_frames == 8u &&
          std::abs(zones->zones[0].sprite_rim.intensity - 0.60f) < 1e-4f,
        "Sprint 17 C parses rule and pitch_zone sprite_rim + morph_frames cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    check(disp->set_rules(rules->data(), rcount), "Sprint 17 C sets rules cleanly");
    disp->set_pitch_zones(*zones);
    auto ecs = std::make_unique<PresentationEcsWorld>();

    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.intensity = 1.0f;
    // Classic Original (!allow_rebirth_fx) strictly bypassed.
    check(disp->evaluate_events(&ev, 1u, 1u, *ecs, kBallEntityId, false) == 0u &&
          !ecs->hd2d_camera_morph().active &&
          !is_sprite_rim_active(ecs->sprite_rim()),
        "Sprint 17 C Classic Original bypasses rule sprite_rim morph");

    // Rebirth mode starts unified 10-frame morph and settles accurately.
    check(disp->evaluate_events(&ev, 1u, 2u, *ecs, kBallEntityId, true) == 1u &&
          ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph().morph_camera &&
          ecs->hd2d_camera_morph().morph_rim &&
          ecs->hd2d_camera_morph().morph_frames_total == 10u,
        "Sprint 17 C Rebirth rule trigger arms concurrent HD-2D and sprite_rim morph");
    for (int f = 0; f < 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->sprite_rim().intensity - 0.82f) < 1e-3f &&
          std::abs(ecs->sprite_rim().angle_deg - 180.0f) < 1e-2f &&
          std::abs(ecs->hd2d_camera().shadow_softness - 0.88f) < 1e-4f,
        "Sprint 17 C rule morph settles on target sprite_rim and shadow_softness");

    // Pitch zone trigger arms standalone sprite_rim morph cleanly.
    check(disp->evaluate_pitch_zones(200u, 120u, false, *ecs, kBallEntityId, true) == 1u &&
          ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph().morph_rim &&
          ecs->hd2d_camera_morph().morph_frames_total == 8u,
        "Sprint 17 C pitch_zone trigger arms 8-frame sprite_rim morph");
    for (int f = 0; f < 8; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->sprite_rim().intensity - 0.60f) < 1e-3f &&
          std::abs(ecs->sprite_rim().angle_deg - 45.0f) < 1e-2f,
        "Sprint 17 C pitch_zone morph settles accurately on target sprite_rim");

    const std::string exported = serialize_boss_event_pack_json(*disp, *ecs);
    auto rules2 = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount2 = 0u;
    auto zones2 = std::make_unique<PitchTriggerZoneTable>();
    std::string rerr;
    check(parse_boss_event_rules_json(exported, *rules2, rcount2, nullptr, nullptr, zones2.get(), nullptr, rerr) &&
          (*rules2)[0].has_sprite_rim &&
          std::abs((*rules2)[0].sprite_rim.intensity - 0.82f) < 1e-3f &&
          zones2->zones[0].has_sprite_rim &&
          std::abs(zones2->zones[0].sprite_rim.intensity - 0.60f) < 1e-3f,
        "Sprint 17 C serialize/parse round-trips rule and pitch_zone sprite_rim cleanly");

    const char* bad_conflict = R"({
        "schema_version": 1,
        "rules": [
            {
                "id": "r_bad",
                "event_kind": "goal_scored",
                "archetype": "overdrive_aura",
                "hd2d_morph_frames": 5,
                "sprite_rim": {"intensity": 0.5, "morph_frames": 9}
            }
        ]
    })";
    std::string cerr;
    check(!parse_boss_event_rules_json(bad_conflict, *rules2, rcount2, nullptr, nullptr, zones2.get(), nullptr, cerr) &&
          !cerr.empty() && rcount2 == 1u && zones2->count == 1u,
        "Sprint 17 C atomically rejects conflicting hd2d_morph_frames and sprite_rim.morph_frames");
}

void test_sprint17_wave_d_lookdev_bundle_roundtrip() {
    static_assert(sizeof(RenderPerspectiveCameraSpec) <= 48u, "RenderPerspectiveCameraSpec must stay <= 48B");
    static_assert(sizeof(Hd2dCameraMorphState) <= 128u, "Hd2dCameraMorphState must stay <= 128B");
    static_assert(sizeof(BossEventRule) <= 320u, "BossEventRule must stay <= 320B");
    static_assert(sizeof(PitchTriggerZone) <= 192u, "PitchTriggerZone must stay <= 192B");

    const char* bundle_pack = R"({
        "schema_version": 1,
        "hd2d_look_bundle": {
            "name": "golden_cup_final",
            "hd2d_camera_preset": "hd2d_duel_closeup",
            "hd2d_camera": {
                "shadow_softness": 0.78,
                "ambient_contrast": 1.26
            },
            "sprite_rim": {
                "intensity": 0.72,
                "thickness_px": 2.5,
                "r": 1.0,
                "g": 0.85,
                "b": 0.30,
                "angle_deg": 120.0
            },
            "env_lighting": {
                "ambient_rig": "sunset_amber",
                "vignette_boost": 0.25,
                "contrast_boost": 0.15
            }
        },
        "rules": []
    })";
    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(bundle_pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), err) &&
          scene->has_look_bundle &&
          scene->look_bundle_name == "golden_cup_final" &&
          scene->has_hd2d_camera &&
          std::abs(scene->hd2d_camera.shadow_softness - 0.78f) < 1e-4f &&
          std::abs(scene->hd2d_camera.ambient_contrast - 1.26f) < 1e-4f &&
          scene->has_sprite_rim &&
          std::abs(scene->sprite_rim.intensity - 0.72f) < 1e-4f &&
          scene->has_ambient_rig &&
          scene->ambient_rig_id == AmbientLightRigPresetId::sunset_amber &&
          scene->has_environment &&
          std::abs(scene->environment.vignette_boost - 0.25f) < 1e-4f,
        "Sprint 17 D parses named hd2d_look_bundle cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_hd2d_camera(scene->hd2d_camera, true);
    ecs->set_sprite_rim(scene->sprite_rim, true);
    ecs->set_ambient_light_rig(scene->ambient_rig_id, true, false);
    ecs->environment_lights().upsert(kEnvironmentEntityId, scene->environment);
    ecs->set_look_bundle_name(scene->look_bundle_name, true);
    const std::string exported = serialize_boss_event_pack_json(*disp, *ecs);

    auto scene2 = std::make_unique<BossEventPackSceneSummary>();
    std::string rerr;
    check(parse_boss_event_rules_json(exported, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), rerr) &&
          scene2->has_look_bundle &&
          scene2->look_bundle_name == "golden_cup_final" &&
          std::abs(scene2->hd2d_camera.shadow_softness - 0.78f) < 1e-4f &&
          std::abs(scene2->sprite_rim.intensity - 0.72f) < 1e-4f &&
          scene2->ambient_rig_id == AmbientLightRigPresetId::sunset_amber,
        "Sprint 17 D serialize/parse round-trips named hd2d_look_bundle losslessly");

    const char* bad_bundles[] = {
        "{\"schema_version\":1,\"hd2d_look_bundle\":{},\"rules\":[]}",
        "{\"schema_version\":1,\"hd2d_look_bundle\":{\"name\":\"\",\"hd2d_camera_preset\":\"hd2d_diorama\"},\"rules\":[]}",
        "{\"schema_version\":1,\"hd2d_look_bundle\":{\"bogus\":1},\"rules\":[]}",
        "{\"schema_version\":1,\"hd2d_camera\":{\"shadow_softness\":0.1},\"hd2d_look_bundle\":{\"hd2d_camera\":{\"shadow_softness\":0.9}},\"rules\":[]}",
        "{\"schema_version\":1,\"sprite_rim\":{\"intensity\":0.2},\"hd2d_look_bundle\":{\"sprite_rim\":{\"intensity\":0.8}},\"rules\":[]}"
    };
    for (const char* bad : bad_bundles) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), berr) &&
              !berr.empty() &&
              scene2->look_bundle_name == "golden_cup_final",
            "Sprint 17 D atomically rejects malformed or conflicting hd2d_look_bundle");
    }
}

void test_sprint18_wave_a_dof_bloom_look_bundle_roundtrip() {
    static_assert(sizeof(RenderDofBloomSpec) <= 24u, "RenderDofBloomSpec must stay <= 24B");
    static_assert(sizeof(RenderPerspectiveCameraSpec) <= 48u, "RenderPerspectiveCameraSpec must stay <= 48B");
    static_assert(sizeof(Hd2dCameraMorphState) <= 128u, "Hd2dCameraMorphState must stay <= 128B");
    static_assert(sizeof(BossEventRule) <= 320u, "BossEventRule must stay <= 320B");
    static_assert(sizeof(PitchTriggerZone) <= 192u, "PitchTriggerZone must stay <= 192B");

    const char* pack = R"({
        "schema_version": 1,
        "hd2d_look_bundle": {
            "name": "tilt_bloom_match_look",
            "hd2d_camera_preset": "hd2d_diorama",
            "hd2d_camera": {
                "dof_strength": 0.80,
                "shadow_softness": 0.72,
                "ambient_contrast": 1.24
            },
            "dof_bloom": {
                "focal_y": 0.28,
                "focal_band": 0.22,
                "bloom_threshold": 0.45,
                "bloom_knee": 0.34,
                "morph_frames": 10
            },
            "sprite_rim": {
                "intensity": 0.68,
                "angle_deg": 75.0
            }
        },
        "rules": []
    })";

    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), err) &&
          scene->has_look_bundle &&
          scene->look_bundle_name == "tilt_bloom_match_look" &&
          scene->has_dof_bloom &&
          scene->hd2d_camera_morph_frames == 10u &&
          std::abs(scene->dof_bloom.focal_y - 0.28f) < 1e-4f &&
          std::abs(scene->dof_bloom.focal_band - 0.22f) < 1e-4f &&
          std::abs(scene->dof_bloom.bloom_threshold - 0.45f) < 1e-4f &&
          std::abs(scene->dof_bloom.bloom_knee - 0.34f) < 1e-4f,
        "Sprint 18 A parses hd2d_look_bundle with dof_bloom cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_hd2d_camera_and_sprite_rim(
        &scene->hd2d_camera, &scene->sprite_rim, true, 0u, &scene->dof_bloom);
    ecs->set_look_bundle_name(scene->look_bundle_name, true);
    const std::string exported = serialize_boss_event_pack_json(*disp, *ecs);

    auto scene2 = std::make_unique<BossEventPackSceneSummary>();
    std::string rerr;
    check(parse_boss_event_rules_json(exported, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), rerr) &&
          scene2->has_dof_bloom &&
          std::abs(scene2->dof_bloom.focal_y - 0.28f) < 1e-4f &&
          std::abs(scene2->dof_bloom.focal_band - 0.22f) < 1e-4f &&
          std::abs(scene2->dof_bloom.bloom_threshold - 0.45f) < 1e-4f &&
          std::abs(scene2->dof_bloom.bloom_knee - 0.34f) < 1e-4f,
        "Sprint 18 A serialize/parse round-trips dof_bloom inside hd2d_look_bundle losslessly");

    const char* bad_packs[] = {
        "{\"schema_version\":1,\"dof_bloom\":{},\"rules\":[]}",
        "{\"schema_version\":1,\"dof_bloom\":{\"focal_y\":0.95},\"rules\":[]}",
        "{\"schema_version\":1,\"dof_bloom\":{\"focal_band\":0.05},\"rules\":[]}",
        "{\"schema_version\":1,\"dof_bloom\":{\"bloom_threshold\":0.20},\"rules\":[]}",
        "{\"schema_version\":1,\"dof_bloom\":{\"bloom_knee\":0.60},\"rules\":[]}",
        "{\"schema_version\":1,\"dof_bloom\":{\"bogus\":1},\"rules\":[]}",
        "{\"schema_version\":1,\"dof_bloom\":{\"focal_y\":0.20},\"hd2d_look_bundle\":{\"dof_bloom\":{\"focal_y\":0.80}},\"rules\":[]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), berr) &&
              !berr.empty() &&
              std::abs(scene2->dof_bloom.focal_y - 0.28f) < 1e-4f,
            "Sprint 18 A atomically rejects out-of-range or conflicting dof_bloom bundles");
    }
}

void test_sprint18_wave_b_color_grade_look_bundle_roundtrip() {
    static_assert(sizeof(RenderColorGradeSpec) <= 24u, "RenderColorGradeSpec must stay <= 24B");
    static_assert(sizeof(Hd2dCameraMorphState) <= 128u, "Hd2dCameraMorphState must stay <= 128B");

    const char* pack = R"({
        "schema_version": 1,
        "hd2d_look_bundle": {
            "name": "cinematic_grade_match",
            "hd2d_camera_preset": "hd2d_diorama",
            "hd2d_camera": {
                "dof_strength": 0.65,
                "shadow_softness": 0.70,
                "ambient_contrast": 1.16
            },
            "color_grade": {
                "vignette_strength": 0.45,
                "shadow_tint_rgb": [0.40, 0.62, 0.95],
                "saturation": 1.38,
                "contrast": 1.24,
                "morph_frames": 10
            },
            "sprite_rim": {
                "intensity": 0.62,
                "angle_deg": 60.0
            }
        },
        "rules": []
    })";

    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), err) &&
          scene->has_look_bundle &&
          scene->look_bundle_name == "cinematic_grade_match" &&
          scene->has_color_grade &&
          scene->hd2d_camera_morph_frames == 10u &&
          std::abs(scene->color_grade.vignette_strength - 0.45f) < 1e-4f &&
          std::abs(scene->color_grade.shadow_tint_r - 0.40f) < 1e-4f &&
          std::abs(scene->color_grade.shadow_tint_g - 0.62f) < 1e-4f &&
          std::abs(scene->color_grade.shadow_tint_b - 0.95f) < 1e-4f &&
          std::abs(scene->color_grade.saturation - 1.38f) < 1e-4f &&
          std::abs(scene->color_grade.contrast - 1.24f) < 1e-4f,
        "Sprint 18 B parses hd2d_look_bundle with color_grade cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_hd2d_camera_and_sprite_rim(
        &scene->hd2d_camera, &scene->sprite_rim, true, 0u, nullptr, &scene->color_grade);
    ecs->set_look_bundle_name(scene->look_bundle_name, true);
    const std::string exported = serialize_boss_event_pack_json(*disp, *ecs);

    auto scene2 = std::make_unique<BossEventPackSceneSummary>();
    std::string rerr;
    check(parse_boss_event_rules_json(exported, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), rerr) &&
          scene2->has_color_grade &&
          std::abs(scene2->color_grade.vignette_strength - 0.45f) < 1e-4f &&
          std::abs(scene2->color_grade.shadow_tint_r - 0.40f) < 1e-4f &&
          std::abs(scene2->color_grade.shadow_tint_g - 0.62f) < 1e-4f &&
          std::abs(scene2->color_grade.shadow_tint_b - 0.95f) < 1e-4f &&
          std::abs(scene2->color_grade.saturation - 1.38f) < 1e-4f &&
          std::abs(scene2->color_grade.contrast - 1.24f) < 1e-4f,
        "Sprint 18 B serialize/parse round-trips color_grade inside hd2d_look_bundle losslessly");

    const char* bad_packs[] = {
        "{\"schema_version\":1,\"color_grade\":{},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"vignette_strength\":0.90},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"shadow_tint_r\":1.5},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"shadow_tint_rgb\":[0.5,0.5]},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"shadow_tint_rgb\":[0.2,0.5,0.8],\"shadow_tint_r\":0.9},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"saturation\":2.5},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"contrast\":0.2},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"bogus\":1},\"rules\":[]}",
        "{\"schema_version\":1,\"color_grade\":{\"vignette_strength\":0.2},\"hd2d_look_bundle\":{\"color_grade\":{\"vignette_strength\":0.6}},\"rules\":[]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), berr) &&
              !berr.empty() &&
              std::abs(scene2->color_grade.vignette_strength - 0.45f) < 1e-4f,
            "Sprint 18 B atomically rejects out-of-range or conflicting color_grade bundles");
    }
}

void test_sprint18_wave_c_atmosphere_look_bundle_roundtrip() {
    static_assert(sizeof(RenderAtmosphereSpec) <= 24u, "RenderAtmosphereSpec must stay <= 24B");
    static_assert(sizeof(Hd2dAtmosphereMorphState) <= 48u, "Hd2dAtmosphereMorphState must stay <= 48B");

    const char* pack = R"({
        "schema_version": 1,
        "hd2d_look_bundle": {
            "name": "floodlight_atmosphere_match",
            "hd2d_camera_preset": "hd2d_diorama",
            "hd2d_camera": {
                "dof_strength": 0.60,
                "shadow_softness": 0.65,
                "ambient_contrast": 1.12
            },
            "atmosphere": {
                "sky_horizon_mix": 0.62,
                "sun_shaft_intensity": 0.74,
                "sun_azimuth_deg": 135.0,
                "weather_sheen": 0.55,
                "morph_frames": 10
            },
            "sprite_rim": {
                "intensity": 0.58,
                "angle_deg": 135.0
            }
        },
        "rules": []
    })";

    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;
    check(parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), err) &&
          scene->has_look_bundle &&
          scene->look_bundle_name == "floodlight_atmosphere_match" &&
          scene->has_atmosphere &&
          scene->hd2d_camera_morph_frames == 10u &&
          std::abs(scene->atmosphere.sky_horizon_mix - 0.62f) < 1e-4f &&
          std::abs(scene->atmosphere.sun_shaft_intensity - 0.74f) < 1e-4f &&
          std::abs(scene->atmosphere.sun_azimuth_deg - 135.0f) < 1e-2f &&
          std::abs(scene->atmosphere.weather_sheen - 0.55f) < 1e-4f,
        "Sprint 18 C parses hd2d_look_bundle with atmosphere cleanly");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_hd2d_camera_and_sprite_rim(
        &scene->hd2d_camera, &scene->sprite_rim, true, 0u, nullptr, nullptr, &scene->atmosphere);
    ecs->set_look_bundle_name(scene->look_bundle_name, true);
    const std::string exported = serialize_boss_event_pack_json(*disp, *ecs);

    auto scene2 = std::make_unique<BossEventPackSceneSummary>();
    std::string rerr;
    check(parse_boss_event_rules_json(exported, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), rerr) &&
          scene2->has_atmosphere &&
          std::abs(scene2->atmosphere.sky_horizon_mix - 0.62f) < 1e-4f &&
          std::abs(scene2->atmosphere.sun_shaft_intensity - 0.74f) < 1e-4f &&
          std::abs(scene2->atmosphere.sun_azimuth_deg - 135.0f) < 1e-2f &&
          std::abs(scene2->atmosphere.weather_sheen - 0.55f) < 1e-4f,
        "Sprint 18 C serialize/parse round-trips atmosphere inside hd2d_look_bundle losslessly");

    const char* bad_packs[] = {
        "{\"schema_version\":1,\"atmosphere\":{},\"rules\":[]}",
        "{\"schema_version\":1,\"atmosphere\":{\"sky_horizon_mix\":1.25},\"rules\":[]}",
        "{\"schema_version\":1,\"atmosphere\":{\"sun_shaft_intensity\":-0.1},\"rules\":[]}",
        "{\"schema_version\":1,\"atmosphere\":{\"sun_azimuth_deg\":400.0},\"rules\":[]}",
        "{\"schema_version\":1,\"atmosphere\":{\"weather_sheen\":1.4},\"rules\":[]}",
        "{\"schema_version\":1,\"atmosphere\":{\"bogus\":1},\"rules\":[]}",
        "{\"schema_version\":1,\"atmosphere\":{\"sky_horizon_mix\":0.2},\"hd2d_look_bundle\":{\"atmosphere\":{\"sky_horizon_mix\":0.8}},\"rules\":[]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, *rules, rcount, nullptr, nullptr, zones.get(), scene2.get(), berr) &&
              !berr.empty() &&
              std::abs(scene2->atmosphere.sky_horizon_mix - 0.62f) < 1e-4f,
            "Sprint 18 C atomically rejects out-of-range or conflicting atmosphere bundles");
    }
}

void test_sprint18_wave_d_named_look_bundle_pack_parsing_and_roundtrip() {
    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto sched = std::make_unique<LightingSchedule>();
    auto emitters = std::make_unique<ParticleEmitterProfileTable>();
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;

    const Hd2dLookDevBundlePreset noon_b = make_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::tsubasa_hd2d_noon);
    const Hd2dLookDevBundlePreset night_b = make_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight);

    struct CaseSpec {
        const char* json;
        float expected_sheen;
    };
    const CaseSpec cases[] = {
        {
            "{\"schema_version\":1,\"rules\":[],\"hd2d_look_bundle\":{\"name\":\"tsubasa_hd2d_noon\"}}",
            noon_b.atmosphere.weather_sheen
        },
        {
            "{\"schema_version\":1,\"rules\":[],\"hd2d_look_bundle\":{\"preset\":\"tsubasa_hd2d_night_floodlight\"}}",
            night_b.atmosphere.weather_sheen
        },
        {
            "{\"schema_version\":1,\"rules\":[],\"look_bundle_name\":\"tsubasa_hd2d_rain_derby\",\"atmosphere\":{\"weather_sheen\":0.91}}",
            0.91f
        },
        {
            "{\"schema_version\":1,\"rules\":[],\"preset\":\"tsubasa_hd2d_noon\"}",
            noon_b.atmosphere.weather_sheen
        }
    };
    for (const CaseSpec& cs : cases) {
        *scene = BossEventPackSceneSummary{};
        err.clear();
        check(parse_boss_event_rules_json(
                  cs.json, *rules, rcount, sched.get(), emitters.get(), zones.get(), scene.get(), err) &&
              err.empty() &&
              scene->has_hd2d_camera &&
              scene->has_sprite_rim &&
              scene->has_dof_bloom &&
              scene->has_color_grade &&
              scene->has_atmosphere &&
              scene->has_look_bundle &&
              std::abs(scene->atmosphere.weather_sheen - cs.expected_sheen) < 1e-4f,
            "Sprint 18 D boss_events.json selects named Look-Dev bundle preset cleanly");
    }
    check(std::abs(scene->hd2d_camera.shadow_softness - noon_b.camera.shadow_softness) < 1e-4f &&
          std::abs(scene->sprite_rim.intensity - noon_b.sprite_rim.intensity) < 1e-4f &&
          std::abs(scene->dof_bloom.bloom_threshold - noon_b.dof_bloom.bloom_threshold) < 1e-4f &&
          std::abs(scene->color_grade.contrast - noon_b.color_grade.contrast) < 1e-4f &&
          std::abs(scene->atmosphere.sun_shaft_intensity - noon_b.atmosphere.sun_shaft_intensity) < 1e-4f,
        "Sprint 18 D Look-Dev bundle preset populates all 5 components accurately");

    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight, true);
    const std::string ser = serialize_boss_event_pack_json(*disp, *ecs);
    auto scene_rt = std::make_unique<BossEventPackSceneSummary>();
    check(parse_boss_event_rules_json(
              ser, *rules, rcount, sched.get(), emitters.get(), zones.get(), scene_rt.get(), err) &&
          scene_rt->has_look_bundle &&
          scene_rt->look_bundle_name == "tsubasa_hd2d_night_floodlight" &&
          std::abs(scene_rt->hd2d_camera.shadow_softness - night_b.camera.shadow_softness) < 1e-3f &&
          std::abs(scene_rt->sprite_rim.intensity - night_b.sprite_rim.intensity) < 1e-3f &&
          std::abs(scene_rt->dof_bloom.bloom_knee - night_b.dof_bloom.bloom_knee) < 1e-3f &&
          std::abs(scene_rt->color_grade.vignette_strength - night_b.color_grade.vignette_strength) < 1e-3f &&
          std::abs(scene_rt->atmosphere.sun_azimuth_deg - night_b.atmosphere.sun_azimuth_deg) < 0.2f,
        "Sprint 18 D serialize -> parse round-trips built-in Look-Dev bundle losslessly");

    const char* bad_packs[] = {
        "{\"schema_version\":1,\"preset\":\"nonexistent_hd2d_bundle\",\"rules\":[]}",
        "{\"schema_version\":1,\"look_bundle_name\":\"\",\"rules\":[]}",
        "{\"schema_version\":1,\"look_bundle_name\":\"tsubasa_hd2d_noon\",\"preset\":\"tsubasa_hd2d_rain_derby\",\"rules\":[]}",
        "{\"schema_version\":1,\"hd2d_look_bundle\":{\"name\":\"tsubasa_hd2d_noon\",\"preset\":\"tsubasa_hd2d_rain_derby\"},\"rules\":[]}",
        "{\"schema_version\":1,\"hd2d_look_bundle\":{\"preset\":\"unknown_bundle\"},\"rules\":[]}",
        "{\"schema_version\":1,\"hd2d_look_bundle\":{\"preset\":\"tsubasa_hd2d_noon\",\"atmosphere\":{\"weather_sheen\":1.4}},\"rules\":[]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(
                  bad, *rules, rcount, sched.get(), emitters.get(), zones.get(), scene_rt.get(), berr) &&
              !berr.empty() &&
              scene_rt->look_bundle_name == "tsubasa_hd2d_night_floodlight",
            "Sprint 18 D rejects bad/conflicting Look-Dev bundle payloads atomically");
    }
}

void test_sprint19_wave_a_camera_track_pack_parsing_and_roundtrip() {
    auto rules = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    auto sched = std::make_unique<LightingSchedule>();
    auto emitters = std::make_unique<ParticleEmitterProfileTable>();
    auto zones = std::make_unique<PitchTriggerZoneTable>();
    auto scene = std::make_unique<BossEventPackSceneSummary>();
    std::string err;

    // 1. Shorthand beat string & custom 3-keyframe camera_track with seek_frame + loop.
    check(parse_boss_event_rules_json(
              "{\"schema_version\":1,\"rules\":[],\"camera_track\":\"shot_dramatic_push\"}",
              *rules, rcount, sched.get(), emitters.get(), zones.get(), scene.get(), err) &&
          err.empty() &&
          scene->has_camera_track &&
          scene->camera_track.beat_id == Hd2dCameraTrackBeatId::shot_dramatic_push &&
          scene->camera_track.keyframe_count == 3u &&
          scene->camera_track.total_frames == 48u &&
          !scene->has_camera_track_seek,
        "Sprint 19 A parses shorthand camera_track beat string cleanly");

    const std::string custom_pack = R"({
        "schema_version": 1,
        "rules": [],
        "camera_track": {
            "loop": true,
            "seek_frame": 25,
            "keyframes": [
                {"frame": 0, "pitch_tilt_deg": 18.0, "fov_deg": 48.0, "camera_height": 260.0, "dof_strength": 0.35},
                {"frame": 20, "pitch_tilt_deg": 32.0, "fov_deg": 34.0, "camera_height": 150.0, "dof_strength": 0.80, "shadow_softness": 0.72, "ambient_contrast": 1.22},
                {"frame": 50, "pitch_tilt_deg": 24.0, "fov_deg": 40.0, "camera_height": 210.0, "dof_strength": 0.55}
            ]
        }
    })";
    *scene = BossEventPackSceneSummary{};
    check(parse_boss_event_rules_json(
              custom_pack, *rules, rcount, sched.get(), emitters.get(), zones.get(), scene.get(), err) &&
          err.empty() &&
          scene->has_camera_track &&
          scene->camera_track.custom &&
          scene->camera_track.loop &&
          scene->camera_track.keyframe_count == 3u &&
          scene->camera_track.total_frames == 50u &&
          scene->has_camera_track_seek &&
          scene->camera_track_seek_frame == 25u,
        "Sprint 19 A parses custom camera_track keyframes with loop and seek_frame cleanly");

    // 2. Serialize -> re-parse round-trip preserves active camera track & seek position.
    auto disp = std::make_unique<BossEventRuleDispatcher>();
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_camera_track(scene->camera_track, true, scene->camera_track_seek_frame);
    const std::string ser = serialize_boss_event_pack_json(*disp, *ecs);
    auto scene_rt = std::make_unique<BossEventPackSceneSummary>();
    check(parse_boss_event_rules_json(
              ser, *rules, rcount, sched.get(), emitters.get(), zones.get(), scene_rt.get(), err) &&
          scene_rt->has_camera_track &&
          camera_tracks_equal(scene_rt->camera_track, ecs->camera_track()) &&
          scene_rt->has_camera_track_seek &&
          scene_rt->camera_track_seek_frame == 25u,
        "Sprint 19 A serialize -> parse round-trips custom camera_track losslessly");

    // 3. Invalid camera_track payloads fail atomically without corrupting scene_rt.
    const char* bad_packs[] = {
        "{\"schema_version\":1,\"camera_track\":\"unknown_beat\",\"rules\":[]}",
        "{\"schema_version\":1,\"camera_track\":{},\"rules\":[]}",
        "{\"schema_version\":1,\"camera_track\":{\"beat\":\"kickoff_sweep\",\"seek_frame\":95},\"rules\":[]}",
        "{\"schema_version\":1,\"camera_track\":{\"keyframes\":[{\"frame\":10,\"pitch_tilt_deg\":20.0},{\"frame\":10,\"pitch_tilt_deg\":25.0}]},\"rules\":[]}",
        "{\"schema_version\":1,\"camera_track\":{\"keyframes\":[{\"frame\":0,\"pitch_tilt_deg\":65.0}]},\"rules\":[]}",
        "{\"schema_version\":1,\"camera_track\":{\"keyframes\":[{\"frame\":0},{\"frame\":1},{\"frame\":2},{\"frame\":3},{\"frame\":4},{\"frame\":5},{\"frame\":6}]},\"rules\":[]}",
        "{\"schema_version\":1,\"camera_track\":\"kickoff_sweep\",\"hd2d_look_bundle\":{\"camera_track\":\"halftime_crane\"},\"rules\":[]}"
    };
    for (const char* bad : bad_packs) {
        std::string berr;
        check(!parse_boss_event_rules_json(
                  bad, *rules, rcount, sched.get(), emitters.get(), zones.get(), scene_rt.get(), berr) &&
              !berr.empty() &&
              camera_tracks_equal(scene_rt->camera_track, ecs->camera_track()),
            "Sprint 19 A rejects invalid/conflicting camera_track JSON atomically");
    }
}

void test_sprint19_wave_b_boss_rule_camera_track_dispatch_and_priority() {
    const std::string pack_json = R"({
        "schema_version": 1,
        "rules": [
            {
                "id": "r_kickoff",
                "event_kind": "kickoff",
                "archetype": "overdrive_aura",
                "priority": 10,
                "cooldown_frames": 0,
                "camera_track_beat": "kickoff_sweep",
                "camera_track_blend_frames": 6
            },
            {
                "id": "r_shot_hi",
                "event_kind": "special_shot",
                "archetype": "floodlight_surge",
                "priority": 30,
                "cooldown_frames": 0,
                "camera_track": {
                    "beat": "shot_dramatic_push",
                    "blend_frames": 8,
                    "priority": 35,
                    "loop": false
                }
            },
            {
                "id": "r_goal_hi",
                "event_kind": "goal_scored",
                "archetype": "night_championship",
                "priority": 50,
                "cooldown_frames": 0,
                "camera_track_beat": "goal_orbit_celebration",
                "camera_track_blend_frames": 10,
                "camera_track_priority": 55
            },
            {
                "id": "r_half",
                "event_kind": "halftime",
                "archetype": "dusk_sunset",
                "priority": 5,
                "cooldown_frames": 0,
                "camera_track_beat": "halftime_crane"
            },
            {
                "id": "r_pk",
                "event_kind": "pk",
                "archetype": "keeper_iron_wall",
                "priority": 40,
                "cooldown_frames": 0,
                "camera_track_beat": "shot_dramatic_push"
            }
        ]
    })";

    BossEventRuleDispatcher disp;
    std::string err;
    check(parse_boss_event_rules_json(pack_json, disp, err) &&
          err.empty() &&
          disp.rule_count() == 5u &&
          disp.rules()[0].event_kind == SimPresentationEventKind::ball_kick &&
          disp.rules()[0].has_camera_track_beat &&
          disp.rules()[0].camera_track_beat == Hd2dCameraTrackBeatId::kickoff_sweep &&
          disp.rules()[0].camera_track_blend_frames == 6u &&
          disp.rules()[1].event_kind == SimPresentationEventKind::special_shot_launch &&
          disp.rules()[1].camera_track_beat == Hd2dCameraTrackBeatId::shot_dramatic_push &&
          disp.rules()[1].camera_track_blend_frames == 8u &&
          disp.rules()[1].has_camera_track_priority &&
          disp.rules()[1].camera_track_priority == 35 &&
          disp.rules()[2].event_kind == SimPresentationEventKind::goal_scored &&
          disp.rules()[2].camera_track_beat == Hd2dCameraTrackBeatId::goal_orbit_celebration &&
          disp.rules()[3].event_kind == SimPresentationEventKind::halftime_or_fulltime_whistle &&
          disp.rules()[4].event_kind == SimPresentationEventKind::pk_shot_launch,
        "Sprint 19 B parses rule camera_track_beat + blend/priority + event aliases cleanly");

    // 1. Atomic rejection on invalid/conflicting rule camera_track fields preserves existing 5 rules.
    const char* bad_rules[] = {
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"camera_track_beat\":\"none\"}]}",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"camera_track_beat\":\"bogus\"}]}",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"camera_track_blend_frames\":10}]}",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"camera_track_beat\":\"kickoff_sweep\",\"camera_track_blend_frames\":301}]}",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"camera_track_beat\":\"kickoff_sweep\",\"camera_track_priority\":1500}]}",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"camera_track_beat\":\"kickoff_sweep\",\"camera_track\":\"halftime_crane\"}]}",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"camera_track_beat\":\"kickoff_sweep\",\"camera_track_blend_frames\":6,\"camera_track\":{\"beat\":\"kickoff_sweep\",\"blend_frames\":12}}]}"
    };
    for (const char* bad : bad_rules) {
        std::string berr;
        check(!parse_boss_event_rules_json(bad, disp, berr) &&
              !berr.empty() &&
              disp.rule_count() == 5u,
            "Sprint 19 B rejects invalid/conflicting rule camera_track JSON atomically");
    }

    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto ecs_locked = std::make_unique<PresentationEcsWorld>();
    const RenderPerspectiveCameraSpec flat_cam{};

    // 2. Classic Original (allow_rebirth_fx=false) blocks boss camera track triggers completely.
    SimPresentationEvent ev_kick{};
    ev_kick.kind = SimPresentationEventKind::ball_kick;
    ev_kick.intensity = 1.5f;
    BossMomentBannerText banner{};
    check(disp.evaluate_events(&ev_kick, 1u, 1u, *ecs_locked, kBallEntityId, false, &banner) == 0u &&
          !ecs_locked->camera_track_player().active &&
          !is_hd2d_camera_active(ecs_locked->hd2d_camera()) &&
          disp.telemetry().camera_track_triggers == 0u,
        "Sprint 19 B Classic Original gate blocks boss camera_track triggers cleanly");

    // 3. Rebirth triggers kickoff_sweep (prio 10, blend 6), blocks lower prio halftime (5), preempts on goal (55).
    check(disp.evaluate_events(&ev_kick, 1u, 1u, *ecs, kBallEntityId, true, &banner) == 1u &&
          ecs->camera_track_player().active &&
          ecs->camera_track_player().triggered_by_boss &&
          std::string_view(ecs->camera_track_player().triggered_rule_id.data()) == "r_kickoff" &&
          ecs->camera_track_player().beat_id == Hd2dCameraTrackBeatId::kickoff_sweep &&
          ecs->camera_track_player().blend_frames_total == 6u &&
          ecs->camera_track_player().blend_frames_remaining == 6u &&
          std::abs(ecs->hd2d_camera().pitch_tilt_deg - flat_cam.pitch_tilt_deg) < 0.001f &&
          disp.telemetry().camera_track_triggers == 1u,
        "Sprint 19 B triggers blended boss camera track without initial jump at frame 0");

    for (int f = 0; f < 3; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const RenderPerspectiveCameraSpec mid_cam = ecs->hd2d_camera();
    check(ecs->camera_track_player().current_frame == 3u &&
          ecs->camera_track_player().blend_frames_remaining == 3u &&
          is_hd2d_camera_active(mid_cam),
        "Sprint 19 B advances smoothstep blend deterministically across 60Hz ticks");

    // Lower-priority rule (r_half prio 5 < active 10) is skipped cleanly!
    SimPresentationEvent ev_half{};
    ev_half.kind = SimPresentationEventKind::halftime_or_fulltime_whistle;
    ev_half.intensity = 1.5f;
    check(disp.evaluate_events(&ev_half, 1u, 2u, *ecs, kBallEntityId, true, &banner) == 1u &&
          ecs->camera_track_player().beat_id == Hd2dCameraTrackBeatId::kickoff_sweep &&
          disp.telemetry().camera_track_triggers == 1u &&
          disp.telemetry().camera_track_priority_skips == 1u,
        "Sprint 19 B lower-priority camera_track rule skips cleanly while higher-priority beat runs");

    // Higher-priority rule (r_goal_hi prio 55 >= 10) preempts and blends from live mid_cam!
    SimPresentationEvent ev_goal{};
    ev_goal.kind = SimPresentationEventKind::goal_scored;
    ev_goal.intensity = 1.8f;
    check(disp.evaluate_events(&ev_goal, 1u, 2u, *ecs, kBallEntityId, true, &banner) == 1u &&
          ecs->camera_track_player().beat_id == Hd2dCameraTrackBeatId::goal_orbit_celebration &&
          ecs->camera_track_player().active_priority == 55 &&
          std::string_view(ecs->camera_track_player().triggered_rule_id.data()) == "r_goal_hi" &&
          ecs->camera_track_player().blend_frames_total == 10u &&
          std::abs(ecs->hd2d_camera().pitch_tilt_deg - mid_cam.pitch_tilt_deg) < 0.01f &&
          disp.telemetry().camera_track_triggers == 2u &&
          disp.telemetry().last_camera_track_beat == Hd2dCameraTrackBeatId::goal_orbit_celebration &&
          std::string_view(disp.telemetry().last_camera_track_rule_id.data()) == "r_goal_hi",
        "Sprint 19 B higher-priority rule preempts active camera track smoothly from live pose");

    // Verify step vs seek bit-parity on active blended boss track (with weather crossfade settled).
    ecs->cancel_weather_cross_fade();
    auto ecs_seek = std::make_unique<PresentationEcsWorld>();
    *ecs_seek = *ecs;
    for (int f = 0; f < 15; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    ecs_seek->seek_camera_track_frame(15u, true);
    check(ecs->hd2d_camera().pitch_tilt_deg == ecs_seek->hd2d_camera().pitch_tilt_deg &&
          ecs->hd2d_camera().fov_deg == ecs_seek->hd2d_camera().fov_deg &&
          ecs->hd2d_camera().camera_height == ecs_seek->hd2d_camera().camera_height &&
          ecs->camera_track_player().blend_frames_remaining == 0u &&
          ecs->compute_fx_scene_digest() == ecs_seek->compute_fx_scene_digest(),
        "Sprint 19 B boss-triggered blended track step vs seek produces bit-identical camera and digest");

    // Serialize -> parse round-trip preserves rule camera_track_beat + triggered player metadata!
    const std::string exported = serialize_boss_event_pack_json(disp, *ecs);
    BossEventRuleDispatcher disp_rt;
    BossEventPackSceneSummary sum_rt{};
    auto rules_rt = std::make_unique<std::array<BossEventRule, kMaxBossEventRules>>();
    std::size_t rcount_rt = 0u;
    auto zones_rt = std::make_unique<PitchTriggerZoneTable>();
    LightingSchedule sched_rt{};
    auto emit_rt = std::make_unique<ParticleEmitterProfileTable>();
    check(parse_boss_event_rules_json(
              exported, *rules_rt, rcount_rt, &sched_rt, emit_rt.get(), zones_rt.get(), &sum_rt, err) &&
          err.empty() &&
          rcount_rt == 5u &&
          (*rules_rt)[0].has_camera_track_beat &&
          (*rules_rt)[0].camera_track_beat == Hd2dCameraTrackBeatId::kickoff_sweep &&
          (*rules_rt)[0].camera_track_blend_frames == 6u &&
          (*rules_rt)[2].camera_track_priority == 55 &&
          sum_rt.has_camera_track &&
          sum_rt.camera_track_triggered_by_boss &&
          sum_rt.camera_track_triggered_rule_id == "r_goal_hi" &&
          sum_rt.camera_track_priority == 55 &&
          sum_rt.camera_track_blend_frames == 10u,
        "Sprint 19 B serialize -> parse round-trips rule camera_track_beat and active boss metadata losslessly");
}

} // namespace

int main() {
    try {
        test_boss_moment_script_vm_pack_and_ecs_binding();
        test_archetypes_weather_and_trilingual_banners();
        test_boss_event_rule_dispatcher_cooldown_half_intensity_and_lockout();
        test_parse_boss_event_rules_json_validation_and_bounds();
        test_pitch_trigger_zones_parsing_and_evaluation();
        test_serialize_boss_event_pack_json_roundtrip();
        test_conditional_match_state_predicates_and_roundtrip();
        test_scene_extended_lights_camera_layers_shader_validation();
        test_cooldown_priority_tiebreak_half_expiry_and_reset_hardening();
        test_zone_scoped_boss_event_rule_and_diagnostics();
        test_adversarial_boss_events_json_schema_fuzz();
        test_overlapping_pitch_zones_and_concurrent_emitter_bounds();
        test_sprint12_wave_c_priority_cooldown_period_transitions();
        test_sprint12_wave_d_full_match_lifecycle_periods_and_priorities();
        test_sprint13_wave_b_preemption_cooldown_and_pk_rearm();
        test_sprint14_wave_b_ambient_rig_and_shader_morph_scene_roundtrip();
        test_sprint14_wave_c_rule_zone_ambient_rig_morph_and_preemption();
        test_sprint15_wave_a_hd2d_camera_scene_parse_serialize_roundtrip();
        test_sprint15_wave_b_rule_and_zone_hd2d_camera_overrides();
        test_sprint15_wave_c_hd2d_camera_morph_rules_and_zones();
        test_sprint16_wave_b_rule_and_zone_hd2d_presets();
        test_sprint17_wave_a_shadow_softness_and_contrast_rules_zones();
        test_sprint17_wave_b_sprite_rim_scene_roundtrip();
        test_sprint17_wave_c_rule_zone_sprite_rim_morph_roundtrip();
        test_sprint17_wave_d_lookdev_bundle_roundtrip();
        test_sprint18_wave_a_dof_bloom_look_bundle_roundtrip();
        test_sprint18_wave_b_color_grade_look_bundle_roundtrip();
        test_sprint18_wave_c_atmosphere_look_bundle_roundtrip();
        test_sprint18_wave_d_named_look_bundle_pack_parsing_and_roundtrip();
        test_sprint19_wave_a_camera_track_pack_parsing_and_roundtrip();
        test_sprint19_wave_b_boss_rule_camera_track_dispatch_and_priority();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
