#include "captain/presentation_ecs.hpp"
#include "captain/boss_moment_bindings.hpp"
#include "captain/render_backend.hpp"
#include "captain/sim_presentation_events.hpp"

#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <type_traits>

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

void test_soa_pools_insert_update_swap_erase() {
    PresentationEcsWorld world;
    world.transforms().upsert(10u, Transform2D{10.0f, 20.0f, 1.0f, 1.0f, 0.0f, 1u});
    world.transforms().upsert(20u, Transform2D{30.0f, 40.0f, 1.5f, 1.5f, 0.2f, 2u});
    world.transforms().upsert(30u, Transform2D{50.0f, 60.0f, 2.0f, 2.0f, 0.5f, 3u});
    check(world.transforms().size() == 3u, "three transforms inserted");

    check(world.transforms().remove(10u), "swap-pop remove of first entity succeeds");
    check(world.transforms().size() == 2u, "two transforms remain");
    check(!world.transforms().contains(10u), "removed entity no longer present");
    const auto tx30 = world.transforms().read(30u);
    check(tx30.has_value() && tx30->x == 50.0f && tx30->y == 60.0f,
        "swapped-in entity 30 preserves fields after swap-pop");

    world.velocities().upsert(30u, Velocity2D{100.0f, -50.0f, 0.0f});
    world.point_lights().upsert(30u, PointLight2D{2.0f, -2.0f, 64.0f, 1.2f, 1.0f, 0.8f, 0.4f, true});
    world.boss_auras().upsert(30u, BossMomentAura{true, 9u, 2u, 1.0f, 3.0f, 0.0f, 40.0f, 0xFFD700FFu, 0x00C8FFFFu});
    world.step_presentation(0.5f);

    const auto tx30_after = world.transforms().read(30u);
    check(tx30_after.has_value() && tx30_after->x == 100.0f && tx30_after->y == 35.0f,
        "velocity integrates onto transform in step_presentation");
}

void test_readonly_simulation_sync_and_original_fx_lockout() {
    auto state = std::make_unique<MatchRuntimeState>();
    state->session.current.field.ball_x = 142u;
    state->session.current.field.ball_y = 96u;
    state->session.current.field.ball_owner = 9u;
    state->session.current.field.motion[8].x = static_cast<std::uint16_t>(142u << 8u);
    state->session.current.field.motion[8].y = static_cast<std::uint16_t>(96u << 8u);

    const std::uint8_t orig_ball_x = state->session.current.field.ball_x;
    const std::uint8_t orig_ball_y = state->session.current.field.ball_y;
    const std::uint32_t orig_rng = state->demo_rng;

    std::vector<MatchEvent> events;
    events.push_back(MatchEvent{ControlPresentationRequest{ControlPresentationKind::script, 12u, 0u}});

    PresentationEcsWorld classic_world;
    classic_world.sync_from_simulation(*state, events, 1.0f / 60.0f, false);
    check(classic_world.boss_auras().size() == 0u,
        "Original mode locks out boss moment auras");
    check(classic_world.particles().size() == 0u,
        "Original mode locks out Rebirth particle bursts");
    const auto ball_tx = classic_world.transforms().read(kBallEntityId);
    check(ball_tx.has_value() && ball_tx->x == 142.0f && ball_tx->y == 96.0f,
        "ball transform mirrors read-only simulation position");

    PresentationEcsWorld rebirth_world;
    rebirth_world.sync_from_simulation(*state, events, 1.0f / 60.0f, true);
    check(rebirth_world.boss_auras().size() == 1u,
        "Rebirth mode spawns boss aura on dramatic script beat");
    check(rebirth_world.particles().size() > 0u,
        "Rebirth mode spawns additive particle burst");
    check(rebirth_world.active_camera_impulse().trauma > 0.0f,
        "Rebirth mode triggers camera impulse trauma");
    check(rebirth_world.active_environment_lighting().flash_alpha > 0.0f,
        "Rebirth mode triggers flash lighting");

    check(state->session.current.field.ball_x == orig_ball_x &&
          state->session.current.field.ball_y == orig_ball_y &&
          state->demo_rng == orig_rng,
        "MatchRuntimeState remains strictly unmutated");
}

void test_spotlight_pool_ball_glow_shockwaves_and_new_weather_modes() {
    PresentationEcsWorld world;
    world.transforms().upsert(1u, Transform2D{10.0f, 10.0f, 1.0f, 1.0f, 0.0f, 5u});
    world.transforms().upsert(2u, Transform2D{240.0f, 10.0f, 1.0f, 1.0f, 0.0f, 5u});
    world.spot_lights().upsert(1u, SpotLight2D{0.0f, 0.0f, 1.2f, 0.45f, 0.3f, 160.0f, 1.4f, 1.0f, 0.95f, 0.85f, true});
    world.spot_lights().upsert(2u, SpotLight2D{0.0f, 0.0f, 2.0f, 0.55f, 0.4f, 180.0f, 1.1f, 0.9f, 0.95f, 1.0f, true});
    check(world.spot_lights().size() == 2u, "two SpotLight2D entries inserted");
    check(world.spot_lights().remove(1u), "swap-pop remove on SpotLight2DPool succeeds");
    const auto sl2 = world.spot_lights().read(2u);
    check(sl2.has_value() && sl2->range == 180.0f && world.spot_lights().size() == 1u,
        "SpotLight2D swap-pop preserves remaining entry");

    // Ball-follow glow & pass/shot/goal shockwave rings strictly gated behind allow_rebirth_fx.
    auto state = std::make_unique<MatchRuntimeState>();
    state->session.current.field.ball_x = 128u;
    state->session.current.field.ball_y = 120u;
    state->pass_stage = MatchPassStage::flight_ready;
    state->pass_trajectory.emplace();
    state->pass_trajectory->x = static_cast<std::uint16_t>(128u << 8u);
    state->pass_trajectory->y = static_cast<std::uint16_t>(120u << 8u);

    std::vector<MatchEvent> empty_events;
    world.sync_from_simulation(*state, empty_events, 1.0f / 60.0f, false);
    check(!world.point_lights().contains(kBallEntityId) &&
          world.shockwave_rings().size() == 0u &&
          world.spot_lights().size() == 0u,
        "Original mode locks out ball glow, shockwave rings, and spotlights");

    PresentationEcsWorld rebirth;
    rebirth.sync_from_simulation(*state, empty_events, 1.0f / 60.0f, true);
    check(rebirth.point_lights().contains(kBallEntityId),
        "Rebirth mode attaches dynamic ball-follow glow light");
    check(rebirth.shockwave_rings().size() == 1u,
        "pass flight_ready transition spawns kick shockwave ring");

    state->session.phase = FieldSessionPhase::shot_flight_pending;
    rebirth.sync_from_simulation(*state, empty_events, 1.0f / 60.0f, true);
    check(rebirth.shockwave_rings().size() == 2u,
        "shot_flight_pending transition spawns shot shockwave ring");

    state->session.phase = FieldSessionPhase::goal_celebration_pending;
    rebirth.sync_from_simulation(*state, empty_events, 1.0f / 60.0f, true);
    check(rebirth.shockwave_rings().size() == 3u,
        "goal_celebration_pending transition spawns goal shockwave ring");

    rebirth.step_presentation(1.0f);
    check(rebirth.shockwave_rings().size() == 0u,
        "expired shockwave rings are swap-popped cleanly");

    // Verify all 3 new weather modes + clear cleanup.
    check(rebirth.apply_weather_effect(StadiumWeatherKind::stadium_snow, 1.0f, true),
        "stadium_snow weather activates");
    check(rebirth.weather_state().kind == StadiumWeatherKind::stadium_snow &&
          rebirth.particles().size() >= 28u,
        "stadium_snow spawns snow particles");

    check(rebirth.apply_weather_effect(StadiumWeatherKind::dusk_sunset, 1.0f, true),
        "dusk_sunset weather activates");
    check(rebirth.spot_lights().size() == 2u,
        "dusk_sunset configures 2 directional stadium floodlights");

    check(rebirth.apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true),
        "night_championship weather activates");
    check(rebirth.spot_lights().size() == 4u,
        "night_championship configures 4 corner directional stadium floodlights");

    check(rebirth.apply_weather_effect(StadiumWeatherKind::clear, 1.0f, true),
        "clear weather resets stadium floodlights");
    check(rebirth.spot_lights().size() == 0u,
        "clear weather removes weather-owned SpotLight2D floodlights");
}

void test_lighting_schedule_wind_drift_and_camera_getters() {
    LightingSchedule sched{};
    sched.enabled = true;
    sched.count = 3u;
    sched.keyframes[0] = LightingKeyframe{0u, 1.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.0f};
    sched.keyframes[1] = LightingKeyframe{50u, 0.9f, 0.7f, 0.6f, 0.8f, 1.0f, 0.4f};
    sched.keyframes[2] = LightingKeyframe{100u, 0.4f, 0.5f, 0.8f, 0.6f, 1.5f, 0.8f};

    const LightingKeyframe mid = sched.sample(25.0f);
    check(std::fabs(mid.ambient_r - 0.95f) < 1e-4f &&
          std::fabs(mid.ambient_g - 0.85f) < 1e-4f &&
          std::fabs(mid.floodlight_scalar - 0.75f) < 1e-4f &&
          std::fabs(mid.weather_tint_weight - 0.2f) < 1e-4f,
        "LightingSchedule::sample interpolates keyframes accurately");

    auto world = std::make_unique<PresentationEcsWorld>();
    check(world->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true),
        "night_championship initializes 4 floodlights for schedule scaling");
    for (int f = 0; f < 30; ++f) {
        world->step_presentation(1.0f / 60.0f);
    }
    world->set_lighting_schedule(sched, true);
    world->apply_lighting_schedule_progress(100.0f, true);
    const EnvironmentLightingState env100 = world->active_environment_lighting();
    const float expected_int = 0.72f * 0.8f + 0.6f * 0.2f;
    const float expected_b = 0.76f * 0.8f + 0.8f * 0.2f;
    check(std::fabs(env100.ambient_intensity - expected_int) < 1e-3f &&
          std::fabs(env100.ambient_b - expected_b) < 1e-3f,
        "apply_lighting_schedule_progress blends environment lighting in Rebirth mode");
    const auto sl0 = world->spot_lights().read(kStadiumFloodlightEntityBase);
    check(sl0.has_value() && std::fabs(sl0->intensity - (1.35f * 1.5f)) < 1e-3f,
        "LightingSchedule scales weather floodlights relative to baseline without compounding");

    // Repeated application at 100% does NOT compound floodlight intensity.
    world->apply_lighting_schedule_progress(100.0f, true);
    const auto sl0_again = world->spot_lights().read(kStadiumFloodlightEntityBase);
    check(sl0_again.has_value() && std::fabs(sl0_again->intensity - (1.35f * 1.5f)) < 1e-3f,
        "repeated LightingSchedule application does not compound floodlight intensity");

    // Original mode clears/bypasses LightingSchedule and locks camera getters to neutral.
    world->set_lighting_schedule(sched, false);
    check(!world->lighting_schedule().enabled,
        "set_lighting_schedule with allow_rebirth_fx=false disables schedule");

    // Verify deterministic wind-field drift for stadium_snow and stadium_rain.
    auto snow_world = std::make_unique<PresentationEcsWorld>();
    check(snow_world->apply_weather_effect(StadiumWeatherKind::stadium_snow, 1.0f, true),
        "stadium_snow spawns initial particles for wind test");
    check(snow_world->particles().size() > 0u, "snow particle pool populated");
    double sum_x_before = 0.0;
    double sum_y_before = 0.0;
    const std::size_t n_snow = snow_world->particles().size();
    for (std::size_t i = 0u; i < n_snow; ++i) {
        sum_x_before += snow_world->particles().x[i];
        sum_y_before += snow_world->particles().y[i];
    }
    snow_world->step_presentation(0.10f);
    double sum_x_after = 0.0;
    double sum_y_after = 0.0;
    for (std::size_t i = 0u; i < snow_world->particles().size(); ++i) {
        sum_x_after += snow_world->particles().x[i];
        sum_y_after += snow_world->particles().y[i];
    }
    check(sum_x_after != sum_x_before && sum_y_after != sum_y_before,
        "stadium_snow wind-field drives horizontal and vertical particle drift");

    // Verify camera shake & zoom getters in Rebirth vs Original mode.
    SimPresentationEvent goal_ev{};
    goal_ev.kind = SimPresentationEventKind::goal_scored;
    goal_ev.canvas_x = 240.0f;
    goal_ev.canvas_y = 120.0f;
    goal_ev.intensity = 1.0f;
    goal_ev.step_sequence = 50u;
    auto cam_rebirth = std::make_unique<PresentationEcsWorld>();
    cam_rebirth->apply_sim_presentation_events(&goal_ev, 1u, true);
    check(cam_rebirth->camera_zoom_bias() > 1.0f,
        "goal_scored presentation event in Rebirth exposes positive camera_zoom_bias()");
    cam_rebirth->step_presentation(1.0f / 60.0f);
    check(std::fabs(cam_rebirth->camera_shake_x()) >= 0.0f &&
          std::fabs(cam_rebirth->camera_shake_y()) >= 0.0f,
        "camera_shake_x() and camera_shake_y() return finite offsets after trauma step");

    auto state = std::make_unique<MatchRuntimeState>();
    state->session.phase = FieldSessionPhase::goal_celebration_pending;
    std::vector<MatchEvent> empty_events;
    auto cam_orig = std::make_unique<PresentationEcsWorld>();
    cam_orig->sync_from_simulation(*state, empty_events, 1.0f / 60.0f, false);
    check(cam_orig->camera_shake_x() == 0.0f &&
          cam_orig->camera_shake_y() == 0.0f &&
          cam_orig->camera_zoom_bias() == 1.0f,
        "Original mode keeps camera getters strictly neutral (0, 0, 1.0)");
}

void test_player_attached_lights_auras_chromatic_decay_and_camera_override() {
    auto state = std::make_unique<MatchRuntimeState>();
    state->session.current.field.ball_x = 128u;
    state->session.current.field.ball_y = 120u;
    // Field motion index 8 corresponds to player_id 9.
    state->session.current.field.motion[8].x = static_cast<std::uint16_t>(90u * 256u);
    state->session.current.field.motion[8].y = static_cast<std::uint16_t>(100u * 256u);

    auto world = std::make_unique<PresentationEcsWorld>();
    std::vector<MatchEvent> empty_events;
    world->sync_from_simulation(*state, empty_events, 1.0f / 60.0f, true);

    PointLight2D p_light{};
    p_light.radius = 40.0f;
    p_light.intensity = 1.2f;
    p_light.attached_player_id = 9u;
    world->point_lights().upsert(kDynamicFxEntityBase + 10u, p_light);

    SpotLight2D s_light{};
    s_light.range = 100.0f;
    s_light.intensity = 1.4f;
    s_light.attached_player_id = 9u;
    world->spot_lights().upsert(kDynamicFxEntityBase + 11u, s_light);

    BossMomentAura aura{};
    aura.active = true;
    aura.actor_id = 9u;
    aura.intensity = 1.0f;
    aura.attached_player_id = 9u;
    world->boss_auras().upsert(kDynamicFxEntityBase + 12u, aura);

    world->sync_from_simulation(*state, empty_events, 1.0f / 60.0f, true);
    const auto p0 = world->transforms().read(kDynamicFxEntityBase + 10u);
    const auto s0 = world->transforms().read(kDynamicFxEntityBase + 11u);
    const auto a0 = world->transforms().read(kDynamicFxEntityBase + 12u);
    check(p0.has_value() && std::fabs(p0->x - 90.0f) < 1e-3f &&
          s0.has_value() && std::fabs(s0->x - 90.0f) < 1e-3f &&
          a0.has_value() && std::fabs(a0->x - 90.0f) < 1e-3f,
        "attached PointLight2D, SpotLight2D, and BossMomentAura initialize at player 9");

    // Advance player 9 right & down and verify followers track smoothly in pitch space.
    state->session.current.field.motion[8].x = static_cast<std::uint16_t>(150u * 256u);
    state->session.current.field.motion[8].y = static_cast<std::uint16_t>(140u * 256u);
    world->sync_from_simulation(*state, empty_events, 1.0f / 60.0f, true);
    const auto p1 = world->transforms().read(kDynamicFxEntityBase + 10u);
    const auto s1 = world->transforms().read(kDynamicFxEntityBase + 11u);
    const auto a1 = world->transforms().read(kDynamicFxEntityBase + 12u);
    check(p1.has_value() && p1->x > 90.0f && p1->x <= 150.0f && p1->y > 100.0f &&
          s1.has_value() && s1->x > 90.0f &&
          a1.has_value() && a1->x > 90.0f,
        "attached lights & aura smoothly follow player movement across sync frames");

    // Verify chromatic_pulse and contrast_boost trigger on goal_scored and decay smoothly.
    SimPresentationEvent goal_ev{};
    goal_ev.kind = SimPresentationEventKind::goal_scored;
    goal_ev.canvas_x = 230.0f;
    goal_ev.canvas_y = 120.0f;
    goal_ev.intensity = 1.0f;
    world->apply_sim_presentation_events(&goal_ev, 1u, true);
    const EnvironmentLightingState peak_env = world->active_environment_lighting();
    check(peak_env.chromatic_pulse > 0.5f && peak_env.contrast_boost > 0.3f,
        "goal_scored activates chromatic_pulse and contrast_boost");
    world->step_presentation(0.25f);
    const EnvironmentLightingState decayed_env = world->active_environment_lighting();
    check(decayed_env.chromatic_pulse < peak_env.chromatic_pulse &&
          decayed_env.contrast_boost < peak_env.contrast_boost,
        "chromatic_pulse and contrast_boost decay smoothly in step_presentation");

    // Supervisory camera override clamps safely and resets cleanly when cleared or locked.
    world->set_camera_override(1.30f, 24.0f, -18.0f, true);
    check(world->has_camera_override() &&
          std::fabs(world->camera_zoom_bias() - (1.30f + world->active_camera_impulse().zoom_bias)) < 1e-4f &&
          std::fabs(world->camera_pan_x() - 24.0f) < 1e-4f &&
          std::fabs(world->camera_pan_y() - (-18.0f)) < 1e-4f,
        "set_camera_override updates zoom and pan getters in Rebirth mode");
    world->clear_camera_override();
    check(!world->has_camera_override() && world->camera_pan_x() == 0.0f && world->camera_pan_y() == 0.0f,
        "clear_camera_override restores neutral pan and inactive flag");

    // Original mode strictly bypasses attached lights/auras, chromatic_pulse, contrast_boost, and camera override.
    world->set_camera_override(1.25f, 16.0f, 8.0f, true);
    world->sync_from_simulation(*state, empty_events, 1.0f / 60.0f, false);
    const EnvironmentLightingState orig_env = world->active_environment_lighting();
    check(!world->has_camera_override() &&
          world->spot_lights().size() == 0u &&
          world->boss_auras().size() == 0u &&
          orig_env.chromatic_pulse == 0.0f &&
          orig_env.contrast_boost == 0.0f,
        "Original mode strictly clears camera override, attached FX, chromatic_pulse, and contrast_boost");

    // Verify goalpost celebration sweep spotlights & rising team-tinted fountains on goal_scored.
    auto celeb = std::make_unique<PresentationEcsWorld>();
    SimPresentationEvent right_goal{};
    right_goal.kind = SimPresentationEventKind::goal_scored;
    right_goal.team_side = SimTeamSide::home;
    right_goal.canvas_x = 242.0f;
    right_goal.canvas_y = 120.0f;
    right_goal.intensity = 1.4f;
    celeb->apply_sim_presentation_events(&right_goal, 1u, true);

    const auto gp_left0 = celeb->spot_lights().read(kGoalpostSweepSpotLeftId);
    const auto gp_right0 = celeb->spot_lights().read(kGoalpostSweepSpotRightId);
    check(gp_left0.has_value() && gp_left0->active &&
          gp_right0.has_value() && gp_right0->active,
        "goal_scored activates dual goalpost celebration sweep SpotLight2D beams");
    bool has_rising_fountain = false;
    for (std::size_t pi = 0u; pi < celeb->particles().size(); ++pi) {
        if (celeb->particles().vy[pi] < -20.0f &&
            celeb->particles().color_start_rgba[pi] == 0x48D8FFFFu) {
            has_rising_fountain = true;
            break;
        }
    }
    check(has_rising_fountain,
        "goal_scored spawns rising home team-tinted celebration fountain particles");

    const float dir0 = gp_left0->direction_rad;
    celeb->step_presentation(0.15f);
    const auto gp_left1 = celeb->spot_lights().read(kGoalpostSweepSpotLeftId);
    check(gp_left1.has_value() && std::fabs(gp_left1->direction_rad - dir0) > 0.05f,
        "goalpost sweep SpotLight2D beams oscillate smoothly across step_presentation");

    // Verify ParticleEmitterProfile burst respects gravity acceleration & Original lock bypass.
    ParticleEmitterProfile grav_prof{};
    grav_prof.id = {'t', 'e', 's', 't', '\0'};
    grav_prof.burst_count = 8u;
    grav_prof.speed_min = 0.0f;
    grav_prof.speed_max = 0.0f;
    grav_prof.gravity = 120.0f;
    grav_prof.lifetime_frames = 30u;

    auto grav_world = std::make_unique<PresentationEcsWorld>();
    grav_world->spawn_particle_profile_burst(100.0f, 50.0f, grav_prof, true);
    check(grav_world->particles().size() == 8u,
        "spawn_particle_profile_burst emits profile burst_count particles");
    grav_world->step_presentation(0.25f);
    check(grav_world->particles().vy[0] > 20.0f && grav_world->particles().y[0] > 50.0f,
        "particle gravity accelerates vy and displaces y downward in step_presentation");

    auto grav_orig = std::make_unique<PresentationEcsWorld>();
    grav_orig->spawn_particle_profile_burst(100.0f, 50.0f, grav_prof, false);
    check(grav_orig->particles().size() == 0u,
        "Original mode bypasses spawn_particle_profile_burst cleanly");
}

void test_weather_cross_fade_interpolator() {
    auto world = std::make_unique<PresentationEcsWorld>();
    // Original mode remains strict instant-identity zero-op.
    check(!world->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, false),
        "Original mode locks out weather cross-fade transition");
    check(!world->weather_cross_fade().active &&
          world->active_environment_lighting().ambient_r == 1.0f &&
          world->active_environment_lighting().ambient_intensity == 1.0f,
        "Original mode keeps ambient at instant identity without cross-fade");

    // clear -> stadium_snow smoothly interpolates ambient, vignette_boost, and wind over ~30 frames.
    check(world->apply_weather_effect(StadiumWeatherKind::stadium_snow, 1.0f, true),
        "Rebirth stadium_snow transition starts cleanly");
    check(world->weather_cross_fade().active,
        "weather cross-fade interpolator activates on preset transition");
    const EnvironmentLightingState env0 = world->active_environment_lighting();
    check(std::fabs(env0.ambient_r - 1.0f) < 1e-4f &&
          std::fabs(world->weather_state().wind_x - 0.0f) < 1e-4f,
        "apply_weather_effect avoids harsh single-frame ambient/wind pop on frame 0");

    for (int f = 0; f < 15; ++f) {
        world->step_presentation(1.0f / 60.0f);
    }
    const EnvironmentLightingState env_mid = world->active_environment_lighting();
    check(world->weather_cross_fade().active &&
          std::fabs(env_mid.ambient_r - 0.92f) < 0.01f &&
          std::fabs(env_mid.vignette_boost - 0.075f) < 0.01f &&
          std::fabs(world->weather_state().wind_x - (-6.0f)) < 0.25f &&
          std::fabs(world->weather_state().wind_y - 3.0f) < 0.15f,
        "weather cross-fade reaches smooth midpoint around frame 15");

    for (int f = 15; f < 30; ++f) {
        world->step_presentation(1.0f / 60.0f);
    }
    const EnvironmentLightingState env_snow = world->active_environment_lighting();
    check(!world->weather_cross_fade().active &&
          std::fabs(env_snow.ambient_r - 0.84f) < 1e-3f &&
          std::fabs(env_snow.ambient_intensity - 0.88f) < 1e-3f &&
          std::fabs(env_snow.vignette_boost - 0.15f) < 1e-3f &&
          std::fabs(world->weather_state().wind_x - (-12.0f)) < 1e-3f &&
          std::fabs(world->weather_state().wind_y - 6.0f) < 1e-3f,
        "weather cross-fade converges cleanly onto stadium_snow targets at frame 30");

    // Chain stadium_snow -> dusk_sunset -> night_championship -> clear smoothly.
    check(world->apply_weather_effect(StadiumWeatherKind::dusk_sunset, 1.0f, true),
        "stadium_snow -> dusk_sunset cross-fade begins");
    for (int f = 0; f < 30; ++f) {
        world->step_presentation(1.0f / 60.0f);
    }
    check(std::fabs(world->active_environment_lighting().ambient_r - 1.18f) < 1e-3f &&
          std::fabs(world->weather_state().wind_x - 8.0f) < 1e-3f,
        "dusk_sunset cross-fade finishes accurately");

    check(world->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true),
        "dusk_sunset -> night_championship cross-fade begins");
    for (int f = 0; f < 30; ++f) {
        world->step_presentation(1.0f / 60.0f);
    }
    check(std::fabs(world->active_environment_lighting().ambient_r - 0.48f) < 1e-3f &&
          std::fabs(world->active_environment_lighting().vignette_boost - 0.34f) < 1e-3f,
        "night_championship cross-fade finishes accurately");

    check(world->apply_weather_effect(StadiumWeatherKind::clear, 1.0f, true),
        "night_championship -> clear cross-fade begins");
    for (int f = 0; f < 30; ++f) {
        world->step_presentation(1.0f / 60.0f);
    }
    check(std::fabs(world->active_environment_lighting().ambient_r - 1.0f) < 1e-3f &&
          std::fabs(world->active_environment_lighting().vignette_boost - 0.0f) < 1e-3f &&
          std::fabs(world->weather_state().wind_x - 0.0f) < 1e-3f,
        "clear cross-fade returns cleanly to neutral ambient, vignette, and zero wind");
}

void test_match_tension_presentation_modulator() {
    std::vector<MatchEvent> empty_events;

    // Original mode stays strictly 1.0f even in extreme late-game clutch state.
    auto orig_ecs = std::make_unique<PresentationEcsWorld>();
    auto clutch_state = std::make_unique<MatchRuntimeState>();
    clutch_state->session.phase = FieldSessionPhase::shot_flight_pending;
    clutch_state->session.current.clock.remaining = 10u;
    clutch_state->session.score = MatchScoreContext{1u, 1u, 0u};
    clutch_state->session.current.field.ball_owner = 9u;
    clutch_state->session.current.field.roster[9].level = 12u;
    clutch_state->session.current.field.roster[9].stamina = 60u;
    orig_ecs->sync_from_simulation(*clutch_state, empty_events, 1.0f / 60.0f, false);
    check(orig_ecs->tension_scalar() == 1.0f,
        "Original mode locks tension_scalar strictly to 1.0f");

    // Relaxed early Rebirth state keeps tension_scalar == 1.0f.
    auto reb_ecs = std::make_unique<PresentationEcsWorld>();
    auto calm_state = std::make_unique<MatchRuntimeState>();
    calm_state->session.phase = FieldSessionPhase::field;
    calm_state->session.current.clock.remaining = 200u;
    calm_state->session.score = MatchScoreContext{3u, 0u, 0u};
    calm_state->session.current.field.ball_owner = 9u;
    calm_state->session.current.field.roster[9].level = 12u;
    calm_state->session.current.field.roster[9].stamina = 900u;
    reb_ecs->sync_from_simulation(*calm_state, empty_events, 1.0f / 60.0f, true);
    check(std::fabs(reb_ecs->tension_scalar() - 1.0f) < 1e-4f,
        "calm wide-margin early match state keeps Rebirth tension_scalar at 1.0f");

    // Clutch late tied low-stamina state smoothly raises tension_scalar in (1.20f, 1.35f]
    // and scales shockwave radius_end > 44.0f without allocations.
    clutch_state->session.phase = FieldSessionPhase::field;
    for (int f = 0; f < 30; ++f) {
        reb_ecs->sync_from_simulation(*clutch_state, empty_events, 1.0f / 60.0f, true);
    }
    const float clutch_tension = reb_ecs->tension_scalar();
    check(clutch_tension > 1.20f && clutch_tension <= 1.3501f,
        "clutch clock/score/stamina state raises Rebirth tension_scalar smoothly within [1.0, 1.35]");

    clutch_state->session.phase = FieldSessionPhase::shot_flight_pending;
    reb_ecs->sync_from_simulation(*clutch_state, empty_events, 1.0f / 60.0f, true);
    check(reb_ecs->shockwave_rings().size() >= 1u &&
          reb_ecs->shockwave_rings().radius_end.back() > 44.0f,
        "match tension modulator scales shot shockwave radius_end cleanly in Rebirth mode");
}

void test_audio_cutin_pulse_hook() {
    auto orig_ecs = std::make_unique<PresentationEcsWorld>();
    check(!orig_ecs->trigger_audio_cutin_pulse(0.95f, SimTeamSide::home, 160.0f, 110.0f, false),
        "Original mode bypasses trigger_audio_cutin_pulse");
    check(orig_ecs->active_environment_lighting().flash_alpha == 0.0f &&
          orig_ecs->active_camera_impulse().trauma == 0.0f &&
          !orig_ecs->point_lights().contains(kAudioCutinPointLightEntityId),
        "Original mode leaves flash, camera trauma, and cut-in light untouched");

    auto reb_ecs = std::make_unique<PresentationEcsWorld>();
    check(reb_ecs->trigger_audio_cutin_pulse(1.0f, SimTeamSide::home, 160.0f, 110.0f, true),
        "Rebirth mode triggers trigger_audio_cutin_pulse cleanly");
    const EnvironmentLightingState env = reb_ecs->active_environment_lighting();
    const auto pt = reb_ecs->point_lights().read(kAudioCutinPointLightEntityId);
    const auto pt_tx = reb_ecs->transforms().read(kAudioCutinPointLightEntityId);
    check(env.flash_alpha > 0.0f && env.flash_alpha <= 0.0801f &&
          reb_ecs->active_camera_impulse().trauma > 0.0f &&
          pt.has_value() && pt->active && pt->intensity > 0.4f &&
          pt_tx.has_value() && std::fabs(pt_tx->x - 160.0f) < 1e-3f &&
          std::fabs(pt_tx->y - 110.0f) < 1e-3f,
        "trigger_audio_cutin_pulse sets <=0.08 rim flash, trauma, and carrier PointLight2D");

    for (int f = 0; f < 30; ++f) {
        reb_ecs->step_presentation(1.0f / 60.0f);
    }
    const auto pt_after = reb_ecs->point_lights().read(kAudioCutinPointLightEntityId);
    check(reb_ecs->active_environment_lighting().flash_alpha == 0.0f &&
          pt_after.has_value() && !pt_after->active,
        "cut-in rim flash and transient carrier PointLight2D decay automatically over step_presentation");
}

void test_render_layer_mask_isolation_and_original_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    check(ecs->render_layers().all_enabled(),
        "PresentationEcsWorld RenderLayerMask defaults to all layers enabled");

    RenderLayerMask hidden{};
    hidden.lights = false;
    hidden.particles = false;
    hidden.shockwaves = false;
    hidden.weather = false;
    hidden.custom_shader = false;
    ecs->set_render_layers(hidden, false);
    check(ecs->render_layers().all_enabled(),
        "set_render_layers keeps all layers enabled in Classic Original mode");

    ecs->set_render_layers(hidden, true);
    check(!ecs->render_layers().lights &&
          !ecs->render_layers().particles &&
          !ecs->render_layers().shockwaves &&
          !ecs->render_layers().weather &&
          !ecs->render_layers().custom_shader,
        "set_render_layers toggles individual layers cleanly in Rebirth mode");

    ecs->reset();
    check(ecs->render_layers().all_enabled(),
        "PresentationEcsWorld::reset restores RenderLayerMask to all enabled");

    RenderLayerMask preset{};
    check(parse_render_layer_preset("lights_only", preset) &&
          preset.lights && !preset.particles && !preset.shockwaves && !preset.weather && !preset.custom_shader,
        "parse_render_layer_preset('lights_only') sets lights=true and others false");
    check(parse_render_layer_preset("clean_fx", preset) &&
          !preset.lights && !preset.particles && !preset.shockwaves && !preset.weather && !preset.custom_shader,
        "parse_render_layer_preset('clean_fx') sets all layers false");
    check(parse_render_layer_preset("particles_only", preset) &&
          !preset.lights && preset.particles && !preset.shockwaves && !preset.weather && !preset.custom_shader,
        "parse_render_layer_preset('particles_only') sets particles=true and others false");
    check(parse_render_layer_preset("full", preset) && preset.all_enabled(),
        "parse_render_layer_preset('full') enables all layers");
    check(!parse_render_layer_preset("invalid_preset", preset) && preset.all_enabled(),
        "parse_render_layer_preset rejects unknown names without mutating output");
}

void test_peak_entity_counters_and_reset() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ParticleEmitter2D burst{};
    burst.additive = true;
    ecs->spawn_particle_burst(128.0f, 120.0f, 12u, burst);
    ecs->spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 30.0f, 0.25f, 0xFFFFFFFFu);
    ecs->point_lights().upsert(kBallEntityId, PointLight2D{0.0f, 0.0f, 24.0f, 1.0f, 1.0f, 1.0f, 1.0f, true});
    ecs->spot_lights().upsert(kDynamicFxEntityBase, SpotLight2D{0.0f, 0.0f, 0.0f, 0.4f, 0.5f, 64.0f, 1.0f, 1.0f, 1.0f, 1.0f, true});
    ecs->boss_auras().upsert(kFieldPlayerEntityBase + 10u, BossMomentAura{});
    ecs->add_dispatched_events(3u);
    ecs->step_presentation(0.05f);

    const PresentationEcsBudgetMetrics m1 = ecs->budget_metrics();
    check(m1.peak_lights >= 2u &&
          m1.peak_particles >= 12u &&
          m1.peak_shockwaves >= 1u &&
          m1.peak_auras >= 1u &&
          m1.total_events_dispatched == 3u,
        "PresentationEcsWorld records high-water peak entity counters and dispatched event total");

    // Step past lifetimes -> pools shrink, peaks remain high-water!
    for (int f = 0; f < 60; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const PresentationEcsBudgetMetrics m2 = ecs->budget_metrics();
    check(m2.particle_count == 0u &&
          m2.shockwave_ring_count == 0u &&
          m2.peak_particles >= 12u &&
          m2.peak_shockwaves >= 1u,
        "high-water peak counters survive pool decay");

    ecs->reset_peak_counters();
    ecs->point_lights().clear();
    ecs->spot_lights().clear();
    ecs->boss_auras().clear();
    const PresentationEcsBudgetMetrics m3 = ecs->budget_metrics();
    check(m3.peak_lights == 0u &&
          m3.peak_particles == 0u &&
          m3.peak_shockwaves == 0u &&
          m3.peak_auras == 0u &&
          m3.total_events_dispatched == 0u,
        "reset_peak_counters zeroes all ECS peak metrics and event totals cleanly");
}

void test_fx_scene_digest_determinism() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t d_base = PresentationEcsWorld::baseline_fx_scene_digest();
    const std::uint64_t d0 = ecs->compute_fx_scene_digest();
    check(d0 == d_base, "fresh PresentationEcsWorld matches baseline_fx_scene_digest()");

    std::array<char, 17> hex{};
    format_fx_scene_digest_hex(d0, hex);
    check(std::strlen(hex.data()) == 16u, "format_fx_scene_digest_hex outputs 16-char hex digest");

    check(ecs->apply_weather_effect(StadiumWeatherKind::stadium_rain, 0.75f, true),
        "weather mutation applies cleanly");
    const std::uint64_t d_weather = ecs->compute_fx_scene_digest();
    check(d_weather != d0, "fx_scene_digest changes when weather preset changes");

    ecs->set_render_layers(RenderLayerMask{true, false, true, true, true}, true);
    const std::uint64_t d_layers = ecs->compute_fx_scene_digest();
    check(d_layers != d_weather, "fx_scene_digest changes when RenderLayerMask changes");

    const std::uint64_t d_shader = ecs->compute_fx_scene_digest("shaders/night_stadium_bloom.glsl", 0x1234ULL);
    check(d_shader != d_layers, "fx_scene_digest changes when active custom shader changes");

    ecs->transforms().upsert(kDynamicFxEntityBase, Transform2D{120.0f, 90.0f, 1.0f, 1.0f, 0.0f, 5u});
    ecs->spot_lights().upsert(
        kDynamicFxEntityBase,
        SpotLight2D{0.0f, 0.0f, 0.5f, 0.4f, 0.25f, 140.0f, 1.3f, 1.0f, 0.9f, 0.6f, true});
    const std::uint64_t d_spot = ecs->compute_fx_scene_digest("shaders/night_stadium_bloom.glsl", 0x1234ULL);
    check(d_spot != d_shader, "fx_scene_digest changes when active SpotLight2D parameters change");

    ecs->set_camera_override(1.20f, 12.0f, -8.0f, true);
    const std::uint64_t d_cam = ecs->compute_fx_scene_digest("shaders/night_stadium_bloom.glsl", 0x1234ULL);
    check(d_cam != d_spot, "fx_scene_digest changes when camera director override changes");

    // Rain particle drift ticks must keep fx_scene_digest invariant.
    ecs->step_presentation(1.0f / 60.0f);
    check(ecs->compute_fx_scene_digest("shaders/night_stadium_bloom.glsl", 0x1234ULL) == d_cam,
        "steady frame stepping keeps fx_scene_digest deterministic");

    ParticleEmitter2D attached{};
    attached.active = true;
    attached.spawn_rate_hz = 10.0f;
    ecs->emitters().upsert(kFieldPlayerEntityBase + 9u, attached);
    ecs->point_lights().upsert(kBallEntityId, PointLight2D{0.0f, 0.0f, 24.0f, 1.0f, 1.0f, 1.0f, 1.0f, true});
    const PresentationEcsEntitySummary sum = ecs->entity_summary("shaders/night_stadium_bloom.glsl", 0x1234ULL);
    check(sum.active_point_lights == 1u &&
          sum.active_spot_lights >= 1u &&
          sum.player_attached_emitters == 1u &&
          (sum.active_emitter_player_mask & (1u << 9u)) != 0u &&
          sum.point_light_occupancy_pct > 0.0 &&
          sum.spot_light_occupancy_pct > 0.0 &&
          sum.custom_glsl_active &&
          sum.weather_preset_id == static_cast<std::uint8_t>(StadiumWeatherKind::stadium_rain) &&
          std::abs(sum.camera_zoom - 1.20f) < 0.01f &&
          sum.fx_scene_digest == d_cam,
        "PresentationEcsWorld::entity_summary reports active light slots, player emitter mask, occupancy %, shader/weather/zoom, and digest");

    ecs->reset();
    const PresentationEcsEntitySummary reset_sum = ecs->entity_summary();
    check(reset_sum.active_point_lights == 0u &&
          reset_sum.active_spot_lights == 0u &&
          reset_sum.player_attached_emitters == 0u &&
          reset_sum.active_emitter_player_mask == 0u &&
          !reset_sum.custom_glsl_active &&
          reset_sum.weather_preset_id == 0u &&
          std::abs(reset_sum.camera_zoom - 1.0f) < 0.001f &&
          reset_sum.fx_scene_digest == PresentationEcsWorld::baseline_fx_scene_digest(),
        "PresentationEcsWorld::reset zeroes entity_summary counters, restores neutral shader/weather/zoom, and restores baseline fx_scene_digest");
}

void test_emitter_intensity_scaling_and_defaults() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ParticleEmitterProfile prof{};
    std::memcpy(prof.id.data(), "intensity_test", 15u);
    prof.emit_rate = 10.0f;
    prof.burst_count = 20u;
    prof.speed_min = 20.0f;
    prof.speed_max = 40.0f;
    prof.lifetime_frames = 30u;
    prof.size_px = 2.0f;

    ecs->spawn_particle_profile_burst(128.0f, 120.0f, prof, true);
    check(ecs->particles().size() == 20u,
        "spawn_particle_profile_burst preserves exact profile burst_count at default intensity 1.0");
    ecs->particles().clear();

    ecs->spawn_particle_profile_burst(64.0f, 96.0f, prof, true, 0.5f);
    check(ecs->particles().size() == 10u,
        "spawn_particle_profile_burst scales burst_count proportionally at intensity 0.5");
    ecs->particles().clear();

    ecs->spawn_particle_profile_burst(212.0f, 120.0f, prof, true, 2.5f);
    check(ecs->particles().size() == 50u,
        "spawn_particle_profile_burst scales burst_count proportionally at intensity 2.5");

    const ParticleEmitter2D em_def = make_particle_emitter_from_profile(prof);
    const ParticleEmitter2D em_boost = make_particle_emitter_from_profile(prof, 2.5f);
    check(std::abs(em_def.spawn_rate_hz - 10.0f) < 0.001f &&
          std::abs(em_boost.spawn_rate_hz - 25.0f) < 0.001f &&
          em_boost.speed_max > em_def.speed_max,
        "make_particle_emitter_from_profile preserves defaults and scales rate/speed with intensity");

    // Bounded ShaderUniformTuning clamping, Original lockout, digest impact, and reset.
    const std::uint64_t d_before = ecs->compute_fx_scene_digest();
    ecs->set_shader_tuning(ShaderUniformTuning{1.4f, 0.6f, -0.4f}, false);
    check(ecs->compute_fx_scene_digest() == d_before &&
          ecs->shader_tuning().bloom_boost == 0.0f,
        "set_shader_tuning is strictly ignored when allow_rebirth_fx == false");
    ecs->set_shader_tuning(ShaderUniformTuning{99.0f, 5.0f, -9.0f}, true);
    check(std::abs(ecs->shader_tuning().bloom_boost - 2.0f) < 0.001f &&
          std::abs(ecs->shader_tuning().vignette_strength - 1.0f) < 0.001f &&
          std::abs(ecs->shader_tuning().grade_warmth + 1.0f) < 0.001f &&
          ecs->compute_fx_scene_digest() != d_before &&
          std::abs(ecs->entity_summary().shader_tuning.bloom_boost - 2.0f) < 0.001f,
        "set_shader_tuning clamps bounds, updates fx_scene_digest, and surfaces via entity_summary");
    ecs->reset_shader_tuning();
    check(ecs->compute_fx_scene_digest() == d_before,
        "reset_shader_tuning restores baseline fx_scene_digest");
}

void test_pool_saturation_eviction_and_camera_trauma_bounds() {
    auto ecs = std::make_unique<PresentationEcsWorld>();

    // 1. Saturate particles (> 1024): triggers deterministic oldest-remaining-life eviction with size capped at 1024!
    ParticleEmitter2D short_spec{};
    short_spec.lifetime_sec = 0.20f;
    ecs->spawn_particle_burst(10.0f, 10.0f, 1024u, short_spec);
    check(ecs->particles().size() == kMaxActivePresentationParticles &&
          ecs->particle_eviction_count() == 0u,
        "exact 1024-particle fill causes zero evictions");
    ParticleEmitter2D burst_over{};
    burst_over.lifetime_sec = 0.80f;
    ecs->spawn_particle_burst(20.0f, 20.0f, 16u, burst_over);
    check(ecs->particles().size() == kMaxActivePresentationParticles &&
          ecs->particle_eviction_count() == 16u,
        "overflow particle burst evicts 16 oldest-remaining-life slots preserving cap=1024");

    // 2. Saturate shockwave rings (> 32)
    for (int i = 0; i < 40; ++i) {
        ecs->spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 30.0f, 0.2f + 0.01f * static_cast<float>(i), 0xFFFFFFFFu);
    }
    check(ecs->shockwave_rings().size() == kMaxActiveShockwaveRings &&
          ecs->shockwave_eviction_count() == 8u,
        "shockwave pool saturation evicts 8 shortest-remaining-life rings preserving cap=32");

    // 3. Saturate point lights (> 16), spot lights (> 8), and boss auras (> 32)
    for (EntityId i = 1u; i <= 20u; ++i) {
        ecs->point_lights().upsert(kDynamicFxEntityBase + i,
            PointLight2D{0.0f, 0.0f, 24.0f, 0.1f * static_cast<float>(i), 1.0f, 1.0f, 1.0f, true});
    }
    for (EntityId i = 1u; i <= 11u; ++i) {
        ecs->spot_lights().upsert(kDynamicFxEntityBase + 100u + i,
            SpotLight2D{0.0f, 0.0f, 0.0f, 0.4f, 0.5f, 64.0f, 0.2f * static_cast<float>(i), 1.0f, 1.0f, 1.0f, true});
    }
    for (EntityId i = 1u; i <= 35u; ++i) {
        BossMomentAura aura{};
        aura.active = true;
        aura.intensity = 0.05f * static_cast<float>(i);
        ecs->boss_auras().upsert(kDynamicFxEntityBase + 200u + i, aura);
    }
    check(ecs->point_lights().size() == kMaxPointLights &&
          ecs->spot_lights().size() == kMaxSpotLights &&
          ecs->boss_auras().size() == kMaxActiveBossMomentAuras &&
          ecs->light_eviction_count() == 7u &&
          ecs->aura_eviction_count() == 3u &&
          ecs->pool_eviction_count() == 34u,
        "point_lights(16), spot_lights(8), and boss_auras(32) cap sizes and report exact eviction counts");

    // reset_peak_counters clears eviction counters alongside peaks cleanly.
    ecs->reset_peak_counters();
    check(ecs->pool_eviction_count() == 0u &&
          ecs->budget_metrics().pool_eviction_count == 0u,
        "reset_peak_counters clears monotonic pool_eviction_count");

    // 4. Camera-director & CameraImpulse NaN/Inf/bounds clamping hardening.
    const float nan_val = std::numeric_limits<float>::quiet_NaN();
    const float inf_val = std::numeric_limits<float>::infinity();
    ecs->camera_impulses().upsert(kCameraEntityId, CameraImpulse{inf_val, -inf_val, 5.0f, -2.0f, 9.0f});
    const auto cam_sanitized = ecs->camera_impulses().read(kCameraEntityId);
    check(cam_sanitized.has_value() &&
          std::isfinite(cam_sanitized->shake_x) &&
          std::abs(cam_sanitized->trauma - 1.0f) < 0.001f &&
          cam_sanitized->decay_per_sec == 0.0f &&
          std::abs(cam_sanitized->zoom_bias - 0.25f) < 0.001f,
        "CameraImpulsePool::upsert sanitizes Inf/out-of-range trauma, shake, decay, and zoom_bias");
    ecs->set_camera_override(nan_val, 500.0f, -500.0f, true);
    check(std::abs(ecs->camera_override().zoom - 1.0f) < 0.001f &&
          std::abs(ecs->camera_pan_x() - 64.0f) < 0.001f &&
          std::abs(ecs->camera_pan_y() + 64.0f) < 0.001f &&
          ecs->camera_zoom_bias() >= 0.75f && ecs->camera_zoom_bias() <= 1.75f,
        "set_camera_override & camera_zoom_bias sanitize NaN and clamp documented bounds");
    ecs->step_presentation(nan_val);
    check(std::isfinite(ecs->camera_shake_x()) && std::isfinite(ecs->camera_shake_y()),
        "step_presentation guards non-finite dt_sec cleanly");
}

void test_sprint12_wave_b_lighting_schedule_and_overlapping_crossfades() {
    // 1. LightingSchedule::sample with 0, 1, duplicate, unsorted 8-keyframe, and NaN/Inf inputs.
    const LightingSchedule empty_sched{};
    const LightingKeyframe def_kf = empty_sched.sample(50.0f);
    check(def_kf.ambient_r == 1.0f && def_kf.ambient_intensity == 1.0f && def_kf.weather_tint_weight == 0.0f,
        "empty LightingSchedule::sample returns neutral defaults");

    LightingSchedule single_sched{};
    single_sched.enabled = true;
    single_sched.count = 1u;
    single_sched.keyframes[0] = LightingKeyframe{50u, 0.8f, 0.9f, 1.1f, 0.95f, 1.25f, 0.5f};
    const float nan_val = std::numeric_limits<float>::quiet_NaN();
    const float inf_val = std::numeric_limits<float>::infinity();
    check(std::abs(single_sched.sample(-20.0f).ambient_r - 0.8f) < 1e-4f &&
          std::abs(single_sched.sample(150.0f).floodlight_scalar - 1.25f) < 1e-4f &&
          std::abs(single_sched.sample(nan_val).ambient_b - 1.1f) < 1e-4f,
        "single-keyframe LightingSchedule clamps out-of-range and NaN progress cleanly");

    LightingSchedule unsorted{};
    unsorted.enabled = true;
    unsorted.count = 8u;
    unsorted.keyframes[0] = LightingKeyframe{100u, 0.40f, 0.50f, 0.80f, 0.65f, 1.60f, 0.80f};
    unsorted.keyframes[1] = LightingKeyframe{0u, 1.00f, 1.00f, 1.00f, 1.00f, 0.40f, 0.00f};
    unsorted.keyframes[2] = LightingKeyframe{50u, 0.80f, 0.80f, 0.90f, 0.90f, 1.00f, 0.40f};
    unsorted.keyframes[3] = LightingKeyframe{50u, 0.70f, 0.75f, 0.95f, 0.85f, 1.10f, 0.50f};
    unsorted.keyframes[4] = LightingKeyframe{25u, 0.90f, 0.90f, 0.95f, 0.95f, 0.70f, 0.20f};
    unsorted.keyframes[5] = LightingKeyframe{75u, 0.60f, 0.65f, 0.85f, 0.78f, 1.30f, 0.60f};
    unsorted.keyframes[6] = LightingKeyframe{10u, 0.96f, 0.96f, 0.98f, 0.98f, 0.52f, 0.08f};
    unsorted.keyframes[7] = LightingKeyframe{90u, 0.48f, 0.56f, 0.82f, 0.70f, 1.48f, 0.72f};

    const LightingKeyframe mid25 = unsorted.sample(25.0f);
    const LightingKeyframe mid50 = unsorted.sample(50.0f);
    const LightingKeyframe mid_nan = unsorted.sample(nan_val);
    const LightingKeyframe mid_inf = unsorted.sample(inf_val);
    check(std::abs(mid25.ambient_r - 0.90f) < 1e-4f &&
          std::abs(mid50.ambient_r - 0.80f) < 1e-4f &&
          std::abs(mid_nan.ambient_r - 1.00f) < 1e-4f &&
          std::abs(mid_inf.ambient_r - 0.40f) < 1e-4f,
        "unsorted 8-keyframe LightingSchedule stably sorts, handles duplicates without div-by-zero, and clamps NaN/Inf");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_lighting_schedule(unsorted, true);
    check(ecs->lighting_schedule().keyframes[0].progress_pct == 0u &&
          ecs->lighting_schedule().keyframes[7].progress_pct == 100u,
        "PresentationEcsWorld::set_lighting_schedule stores normalized sorted keyframes");
    ecs->apply_lighting_schedule_progress(nan_val, true);
    check(std::isfinite(ecs->last_lighting_schedule_progress_pct()) &&
          ecs->last_lighting_schedule_progress_pct() == 0.0f,
        "apply_lighting_schedule_progress sanitizes NaN progress_pct cleanly");

    // 2. Overlapping rapid weather cross-fades + fog_derby + desaturate clear transitions.
    const StadiumWeatherKind seq[7] = {
        StadiumWeatherKind::stadium_rain,
        StadiumWeatherKind::dusk_sunset,
        StadiumWeatherKind::night_championship,
        StadiumWeatherKind::fog_derby,
        StadiumWeatherKind::dusk_floodlights,
        StadiumWeatherKind::golden_overdrive,
        StadiumWeatherKind::clear
    };
    for (StadiumWeatherKind wk : seq) {
        check(ecs->apply_weather_effect(wk, 1.0f, true),
            "overlapping set_weather transition accepted");
        check(ecs->weather_cross_fade().active,
            "overlapping transition starts/retargets smoothstep cross-fade");
        for (int f = 0; f < 8; ++f) {
            ecs->step_presentation(1.0f / 60.0f);
        }
        const EnvironmentLightingState env = ecs->active_environment_lighting();
        check(std::isfinite(env.ambient_r) && std::isfinite(env.ambient_g) &&
              std::isfinite(env.ambient_b) && std::isfinite(env.desaturate) &&
              std::isfinite(ecs->weather_state().wind_x),
            "overlapping weather cross-fade maintains finite lighting and wind state");
    }
    for (int f = 0; f < 30; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const EnvironmentLightingState final_clear = ecs->active_environment_lighting();
    check(!ecs->weather_cross_fade().active &&
          std::abs(final_clear.ambient_r - 1.0f) < 1e-3f &&
          std::abs(final_clear.desaturate) < 1e-3f &&
          std::abs(ecs->weather_state().wind_x) < 1e-3f,
        "rapid overlapping weather transitions converge cleanly back to clear defaults");

    // Verify fog_derby converges cleanly and dusk_floodlights clears fog_derby desaturate.
    check(ecs->apply_weather_effect(StadiumWeatherKind::fog_derby, 1.0f, true),
        "fog_derby weather activates cleanly");
    for (int f = 0; f < 30; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(std::abs(ecs->active_environment_lighting().desaturate - 0.25f) < 1e-3f &&
          std::abs(ecs->weather_state().wind_x - 6.0f) < 1e-3f,
        "fog_derby reaches target mist desaturation and wind drift");
    check(ecs->apply_weather_effect(StadiumWeatherKind::dusk_floodlights, 1.0f, true),
        "fog_derby -> dusk_floodlights cross-fade begins");
    for (int f = 0; f < 30; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(std::abs(ecs->active_environment_lighting().desaturate) < 1e-3f,
        "dusk_floodlights resets leaked desaturate to 0 cleanly");
}

void test_sprint14_wave_a_shader_morph_and_ambient_light_rig() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t base_digest = ecs->compute_fx_scene_digest();

    // 1. Original lockout on morphing & ambient rig.
    const ShaderUniformTuning target_a{1.20f, 0.60f, -0.40f};
    ecs->set_shader_tuning(target_a, false, 60u);
    check(!ecs->shader_morph().active &&
          ecs->shader_tuning().bloom_boost == 0.0f &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::daylight &&
          ecs->compute_fx_scene_digest() == base_digest,
        "Wave A shader morph & ambient rig stay neutral when allow_rebirth_fx == false");

    // 2. Clamping > 300 frames, deterministic 60Hz ticks, exact zero-drift settle.
    ecs->set_shader_tuning(target_a, true, 999u);
    check(ecs->shader_morph().active &&
          ecs->shader_morph().morph_frames_total == 300u &&
          ecs->shader_morph().morph_frames_remaining == 300u,
        "set_shader_tuning clamps morph_frames > 300 to 300 cleanly");

    const ShaderUniformTuning target_b{1.60f, 0.80f, 0.50f};
    ecs->set_shader_tuning(target_b, true, 60u);
    check(ecs->shader_morph().active &&
          ecs->shader_morph().morph_frames_total == 60u &&
          ecs->shader_morph().morph_frames_remaining == 60u &&
          std::abs(ecs->shader_morph_summary().progress_pct) < 1e-4f,
        "set_shader_tuning initiates 60-frame morph cleanly");

    for (int f = 0; f < 30; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const ShaderUniformMorphSummary mid = ecs->shader_morph_summary();
    check(mid.active &&
          mid.remaining_frames == 30u &&
          mid.total_frames == 60u &&
          std::abs(mid.progress_pct - 50.0f) < 1e-3f &&
          std::abs(ecs->shader_tuning().bloom_boost - 0.80f) < 1e-4f &&
          std::abs(ecs->shader_tuning().vignette_strength - 0.40f) < 1e-4f &&
          std::abs(ecs->shader_tuning().grade_warmth - 0.25f) < 1e-4f,
        "60Hz shader uniform morph reaches exact 50% midpoint at 30 ticks");

    for (int f = 0; f < 30; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const ShaderUniformMorphSummary settled = ecs->shader_morph_summary();
    check(!settled.active &&
          settled.remaining_frames == 0u &&
          settled.total_frames == 60u &&
          std::abs(settled.progress_pct - 100.0f) < 1e-4f &&
          ecs->shader_tuning().bloom_boost == target_b.bloom_boost &&
          ecs->shader_tuning().vignette_strength == target_b.vignette_strength &&
          ecs->shader_tuning().grade_warmth == target_b.grade_warmth,
        "60Hz shader uniform morph settles bit-identically to target_uniforms");

    for (int f = 0; f < 600; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(ecs->shader_tuning().bloom_boost == target_b.bloom_boost &&
          ecs->shader_tuning().vignette_strength == target_b.vignette_strength &&
          ecs->shader_tuning().grade_warmth == target_b.grade_warmth,
        "settled shader uniforms exhibit zero floating-point drift over 600 extra ticks");

    // 3. AmbientLightRigPreset mapping & weather crossfade interpolation.
    check(ambient_light_rig_for_weather(StadiumWeatherKind::clear) == AmbientLightRigPresetId::daylight &&
          ambient_light_rig_for_weather(StadiumWeatherKind::night_championship) == AmbientLightRigPresetId::floodlight_night &&
          ambient_light_rig_for_weather(StadiumWeatherKind::dusk_sunset) == AmbientLightRigPresetId::sunset_amber &&
          ambient_light_rig_for_weather(StadiumWeatherKind::fog_derby) == AmbientLightRigPresetId::overcast_fog,
        "ambient_light_rig_for_weather maps 8 weather kinds to 4 deterministic rigs");

    AmbientLightRigPresetId parsed_id = AmbientLightRigPresetId::daylight;
    check(parse_ambient_light_rig_preset("floodlight_night", parsed_id) &&
          parsed_id == AmbientLightRigPresetId::floodlight_night &&
          !parse_ambient_light_rig_preset("unknown_rig", parsed_id),
        "parse_ambient_light_rig_preset validates preset names strictly");

    check(ecs->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true),
        "night_championship triggers ambient rig crossfade");
    for (int f = 0; f < 15; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const float mid_r = ecs->ambient_light_rig().ambient_r;
    check(mid_r > 0.48f && mid_r < 1.0f,
        "ambient_light_rig interpolates smoothly mid-crossfade");
    for (int f = 0; f < 20; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(ecs->ambient_light_rig().id == AmbientLightRigPresetId::floodlight_night &&
          ecs->ambient_light_rig().floodlight_count == 4u &&
          ecs->ambient_light_rig().ambient_r == make_ambient_light_rig_preset(AmbientLightRigPresetId::floodlight_night).ambient_r,
        "ambient_light_rig settles deterministically on target rig");

    ecs->reset_shader_tuning();
    ecs->reset_ambient_light_rig();
    check(!ecs->shader_morph().active &&
          ecs->shader_morph_summary().total_frames == 0u &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::daylight,
        "reset clears shader morph and ambient light rig cleanly");
}

void test_sprint14_wave_d_hd2d_camera_pod_seam_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t base_digest = PresentationEcsWorld::baseline_fx_scene_digest();
    check(!is_hd2d_camera_active(ecs->hd2d_camera()) &&
          ecs->hd2d_camera().pitch_tilt_deg == 0.0f &&
          ecs->hd2d_camera().dof_strength == 0.0f &&
          ecs->compute_fx_scene_digest() == base_digest,
        "HD-2D camera defaults to 2D identity without altering baseline digest");

    const RenderPerspectiveCameraSpec tilted{24.0f, 38.0f, 220.0f, 190.0f, 0.55f};
    ecs->set_hd2d_camera(tilted, false);
    check(!is_hd2d_camera_active(ecs->hd2d_camera()) &&
          ecs->compute_fx_scene_digest() == base_digest,
        "Original rules lockout ignores set_hd2d_camera cleanly");

    const RenderPerspectiveCameraSpec raw_oob{
        99.0f, 120.0f, 10.0f, 999.0f, -2.0f};
    ecs->set_hd2d_camera(raw_oob, true);
    check(ecs->hd2d_camera().pitch_tilt_deg == kHd2dMaxPitchTiltDeg &&
          ecs->hd2d_camera().fov_deg == kHd2dMaxFovDeg &&
          ecs->hd2d_camera().camera_height == kHd2dMinCameraHeight &&
          ecs->hd2d_camera().dof_focal_distance == kHd2dMaxDofFocalDistance &&
          ecs->hd2d_camera().dof_strength == kHd2dMinDofStrength,
        "set_hd2d_camera sanitizes out-of-range values deterministically");

    ecs->set_hd2d_camera(tilted, true);
    const PresentationEcsEntitySummary sum = ecs->entity_summary();
    check(is_hd2d_camera_active(ecs->hd2d_camera()) &&
          sum.hd2d_camera.pitch_tilt_deg == 24.0f &&
          sum.hd2d_camera.dof_strength == 0.55f &&
          ecs->compute_fx_scene_digest() != base_digest,
        "Rebirth set_hd2d_camera activates POD seam, entity_summary, and fx_scene_digest");

    ecs->reset_hd2d_camera();
    check(!is_hd2d_camera_active(ecs->hd2d_camera()) &&
          ecs->compute_fx_scene_digest() == base_digest,
        "reset_hd2d_camera restores exact 2D identity and baseline digest");
}

void test_sprint15_wave_d_hd2d_presets_and_morph_pod_abi() {
    const std::pair<const char*, Hd2dCameraPresetId> kCases[] = {
        {"classic_flat", Hd2dCameraPresetId::classic_flat},
        {"hd2d_diorama", Hd2dCameraPresetId::hd2d_diorama},
        {"hd2d_broadcast", Hd2dCameraPresetId::hd2d_broadcast},
        {"hd2d_duel_closeup", Hd2dCameraPresetId::hd2d_duel_closeup},
        {"hd2d_night_rain", Hd2dCameraPresetId::hd2d_night_rain}
    };
    Hd2dCameraPresetId bad_id = Hd2dCameraPresetId::classic_flat;
    check(!parse_hd2d_camera_preset("invalid_preset", bad_id),
        "parse_hd2d_camera_preset rejects unknown names");

    for (const auto& c : kCases) {
        Hd2dCameraPresetId parsed = Hd2dCameraPresetId::classic_flat;
        check(parse_hd2d_camera_preset(c.first, parsed) &&
              parsed == c.second &&
              hd2d_camera_preset_name(c.second) == c.first,
            "HD-2D preset name/enum round-trip matches");
        const RenderPerspectiveCameraSpec spec = make_hd2d_camera_preset(c.second);
        if (c.second == Hd2dCameraPresetId::classic_flat) {
            check(!is_hd2d_camera_active(spec) &&
                  spec.pitch_tilt_deg == 0.0f &&
                  spec.dof_strength == 0.0f &&
                  spec.horizon_fog_density == 0.0f &&
                  spec.ground_shadow_strength == 0.0f,
                "classic_flat preset is strictly 2D identity");
        } else {
            check(is_hd2d_camera_active(spec),
                "non-flat HD-2D camera preset is active and bounded");
        }
    }

    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_hd2d_camera(make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_night_rain), true, 16u);
    check(ecs->hd2d_camera_morph().active &&
          ecs->entity_summary().hd2d_camera_morph.total_frames == 16u,
        "Hd2dCameraMorphSummary exposed on entity_summary");
    for (int i = 0; i < 16; ++i) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera().horizon_fog_density == 0.78f &&
          ecs->hd2d_camera().ground_shadow_strength == 0.60f,
        "hd2d_night_rain preset morph settles bit-identically");
}

void test_sprint16_wave_a_hd2d_preset_persistence_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    check(ecs->hd2d_camera_preset() == Hd2dCameraPresetId::classic_flat &&
          !ecs->hd2d_camera_preset_is_custom() &&
          ecs->hd2d_camera_preset_label() == "classic_flat" &&
          ecs->entity_summary().hd2d_camera_preset == Hd2dCameraPresetId::classic_flat &&
          !ecs->entity_summary().hd2d_camera_preset_custom,
        "default PresentationEcsWorld HD-2D preset is classic_flat");

    ecs->set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama, true);
    check(ecs->hd2d_camera_preset() == Hd2dCameraPresetId::hd2d_diorama &&
          !ecs->hd2d_camera_preset_is_custom() &&
          ecs->hd2d_camera_preset_label() == "hd2d_diorama" &&
          ecs->entity_summary().hd2d_camera_preset == Hd2dCameraPresetId::hd2d_diorama,
        "set_hd2d_camera_preset sets named preset deterministically");

    RenderPerspectiveCameraSpec custom_cam = ecs->hd2d_camera();
    custom_cam.pitch_tilt_deg = 21.0f;
    ecs->set_hd2d_camera(custom_cam, true);
    check(ecs->hd2d_camera_preset_is_custom() &&
          ecs->hd2d_camera_preset_label() == "custom" &&
          ecs->entity_summary().hd2d_camera_preset_custom,
        "modifying HD-2D camera fields off preset switches preset label to custom");

    ecs->set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_broadcast, true, 10u);
    for (int i = 0; i < 10; ++i) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_preset() == Hd2dCameraPresetId::hd2d_broadcast &&
          !ecs->hd2d_camera_preset_is_custom() &&
          ecs->hd2d_camera_preset_label() == "hd2d_broadcast",
        "morphed set_hd2d_camera_preset settles onto target preset");

    ecs->reset_hd2d_camera();
    check(ecs->hd2d_camera_preset() == Hd2dCameraPresetId::classic_flat &&
          !ecs->hd2d_camera_preset_is_custom() &&
          ecs->hd2d_camera_preset_label() == "classic_flat",
        "reset_hd2d_camera restores classic_flat");

    ecs->set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_duel_closeup, true);
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(ecs->hd2d_camera_preset() == Hd2dCameraPresetId::classic_flat &&
          !ecs->hd2d_camera_preset_is_custom() &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Classic Original (!allow_rebirth_fx) restores classic_flat and zeroes HD-2D camera");
}

void test_sprint16_wave_b_shadow_count_diagnostic_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    for (EntityId id = 1u; id <= 4u; ++id) {
        ecs->transforms().upsert(id, Transform2D{32.0f * static_cast<float>(id), 100.0f, 1.0f, 1.0f, 0.0f, 2u});
        ecs->sprites().upsert(id, SpriteQuad{id, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFFFFFFFu, 0u, false, false, true});
    }
    ecs->transforms().upsert(5u, Transform2D{200.0f, 100.0f, 1.0f, 1.0f, 0.0f, 2u});
    ecs->sprites().upsert(5u, SpriteQuad{5u, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFFFFFFFu, 0u, false, false, false});

    check(ecs->active_hd2d_shadow_count() == 0u,
        "classic_flat reports 0 active HD-2D billboard shadows");

    ecs->set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama, true);
    check(ecs->active_hd2d_shadow_count() == 4u,
        "active hd2d_diorama counts only visible transformed sprites (4)");

    for (EntityId id = 6u; id <= 32u; ++id) {
        ecs->transforms().upsert(id, Transform2D{64.0f, 120.0f, 1.0f, 1.0f, 0.0f, 2u});
        ecs->sprites().upsert(id, SpriteQuad{id, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFFFFFFFu, 0u, false, false, true});
    }
    check(ecs->active_hd2d_shadow_count() == 24u,
        "active_hd2d_shadow_count caps cleanly at kMaxGpuBillboardShadows (24)");

    ecs->reset_hd2d_camera();
    check(ecs->active_hd2d_shadow_count() == 0u,
        "reset_hd2d_camera restores active_hd2d_shadow_count to 0");

    ecs->set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_night_rain, true);
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(ecs->active_hd2d_shadow_count() == 0u,
        "Classic Original (!allow_rebirth_fx) zeroes active_hd2d_shadow_count");
}

void test_sprint16_wave_d_sprint14_to_16_pod_abi_and_morph_lockout() {
    static_assert(std::is_trivially_copyable<RenderPerspectiveCameraSpec>::value &&
                      sizeof(RenderPerspectiveCameraSpec) <= 48u,
        "RenderPerspectiveCameraSpec POD/ABI <= 48B");
    static_assert(std::is_trivially_copyable<RenderBillboardShadowSpec>::value &&
                      sizeof(RenderBillboardShadowSpec) <= 32u,
        "RenderBillboardShadowSpec POD/ABI <= 32B");
    static_assert(std::is_trivially_copyable<RenderHorizonFogColor>::value &&
                      sizeof(RenderHorizonFogColor) <= 16u,
        "RenderHorizonFogColor POD/ABI <= 16B");
    static_assert(std::is_trivially_copyable<Hd2dCameraMorphState>::value &&
                      sizeof(Hd2dCameraMorphState) <= 128u,
        "Hd2dCameraMorphState POD/ABI <= 128B");
    static_assert(std::is_trivially_copyable<Hd2dCameraMorphSummary>::value &&
                      sizeof(Hd2dCameraMorphSummary) <= 16u,
        "Hd2dCameraMorphSummary POD/ABI <= 16B");
    static_assert(std::is_trivially_copyable<Hd2dCameraPresetId>::value &&
                      sizeof(Hd2dCameraPresetId) <= 1u,
        "Hd2dCameraPresetId POD/ABI <= 1B");
    static_assert(std::is_trivially_copyable<ReplayFxKeyframe>::value &&
                      sizeof(ReplayFxKeyframe) <= 64u,
        "ReplayFxKeyframe POD/ABI <= 64B");
    static_assert(std::is_trivially_copyable<PresentationEcsEntitySummary>::value &&
                      sizeof(PresentationEcsEntitySummary) <= 256u,
        "PresentationEcsEntitySummary POD/ABI <= 256B");
    static_assert(std::is_trivially_copyable<agy::BossEventRule>::value &&
                      sizeof(agy::BossEventRule) <= 320u,
        "BossEventRule POD/ABI <= 320B");
    static_assert(std::is_trivially_copyable<agy::PitchTriggerZone>::value &&
                      sizeof(agy::PitchTriggerZone) <= 192u,
        "PitchTriggerZone POD/ABI <= 192B");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    for (EntityId id = 1u; id <= 3u; ++id) {
        ecs->transforms().upsert(id, Transform2D{40.0f * static_cast<float>(id), 110.0f, 1.0f, 1.0f, 0.0f, 2u});
        ecs->sprites().upsert(id, SpriteQuad{id, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFFFFFFFu, 0u, false, false, true});
    }

    ecs->set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama, true, 12u);
    ecs->set_ambient_light_rig(AmbientLightRigPresetId::sunset_amber, true);
    check(ecs->hd2d_camera_morph_summary().active &&
          ecs->hd2d_camera_morph_summary().total_frames == 12u &&
          ecs->hd2d_camera_preset() == Hd2dCameraPresetId::hd2d_diorama,
        "Sprint 16 D starts 12-frame diorama morph alongside sunset_amber rig");

    for (int f = 0; f < 12; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph_summary().active &&
          ecs->active_hd2d_shadow_count() == 3u &&
          ecs->hd2d_camera_preset() == Hd2dCameraPresetId::hd2d_diorama,
        "Sprint 16 D settles hd2d_diorama morph and reports 3 active shadows");

    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(ecs->hd2d_camera_preset() == Hd2dCameraPresetId::classic_flat &&
          !ecs->hd2d_camera_morph_summary().active &&
          ecs->active_hd2d_shadow_count() == 0u,
        "Sprint 16 D Classic Original (!allow_rebirth_fx) locks out HD-2D preset, morph, and shadows");
}

void test_sprint17_wave_a_shadow_softness_and_ambient_contrast() {
    static_assert(std::is_trivially_copyable<RenderPerspectiveCameraSpec>::value &&
                      sizeof(RenderPerspectiveCameraSpec) <= 48u,
        "RenderPerspectiveCameraSpec remains <= 48B POD with shadow_softness & ambient_contrast");

    const RenderPerspectiveCameraSpec flat = make_hd2d_camera_preset(Hd2dCameraPresetId::classic_flat);
    const RenderPerspectiveCameraSpec diorama = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
    check(!is_hd2d_camera_active(flat) &&
          flat.shadow_softness == 0.0f &&
          flat.ambient_contrast == 1.0f &&
          is_hd2d_camera_active(diorama) &&
          std::abs(diorama.shadow_softness - 0.35f) < 1e-4f &&
          std::abs(diorama.ambient_contrast - 1.08f) < 1e-4f,
        "Sprint 17 A presets preserve 2D identity on classic_flat and set look-dev defaults on HD-2D presets");

    RenderPerspectiveCameraSpec contrast_only{};
    contrast_only.ambient_contrast = 1.25f;
    RenderPerspectiveCameraSpec soft_only{};
    soft_only.shadow_softness = 0.60f;
    check(is_hd2d_camera_active(contrast_only) && is_hd2d_camera_active(soft_only),
        "Sprint 17 A non-neutral shadow_softness or ambient_contrast activates HD-2D spec");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    RenderPerspectiveCameraSpec target = diorama;
    target.shadow_softness = 0.90f;
    target.ambient_contrast = 1.32f;
    ecs->set_hd2d_camera(target, true, 12u);
    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(ecs->hd2d_camera_morph_summary().active &&
          ecs->hd2d_camera().shadow_softness > 0.1f &&
          ecs->hd2d_camera().shadow_softness < 0.85f &&
          ecs->hd2d_camera().ambient_contrast > 1.05f &&
          ecs->hd2d_camera().ambient_contrast < 1.28f,
        "Sprint 17 A Hd2dCameraMorphState smoothstep-interpolates shadow_softness and ambient_contrast");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph_summary().active &&
          std::abs(ecs->hd2d_camera().shadow_softness - 0.90f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().ambient_contrast - 1.32f) < 1e-4f &&
          ecs->hd2d_camera_preset_is_custom(),
        "Sprint 17 A settles target shadow_softness/ambient_contrast and marks custom preset");

    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(ecs->hd2d_camera().shadow_softness == 0.0f &&
          ecs->hd2d_camera().ambient_contrast == 1.0f &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Sprint 17 A Classic Original lockout resets shadow_softness=0 and ambient_contrast=1");
}

void test_sprint17_wave_b_sprite_rim_pod_and_lockout() {
    static_assert(std::is_trivially_copyable<RenderSpriteRimSpec>::value,
        "RenderSpriteRimSpec must remain trivially copyable");
    static_assert(sizeof(RenderSpriteRimSpec) <= 24u,
        "RenderSpriteRimSpec must stay <= 24B");
    static_assert(sizeof(PresentationEcsEntitySummary) <= 256u,
        "PresentationEcsEntitySummary must stay <= 256B");
    static_assert(sizeof(RenderPerspectiveCameraSpec) <= 48u,
        "RenderPerspectiveCameraSpec must stay <= 48B");
    static_assert(sizeof(Hd2dCameraMorphState) <= 128u,
        "Hd2dCameraMorphState must stay <= 128B");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t baseline = PresentationEcsWorld::baseline_fx_scene_digest();
    check(!is_sprite_rim_active(ecs->sprite_rim()) &&
          ecs->entity_summary().sprite_rim_intensity == 0.0f &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 17 B default neutral RenderSpriteRimSpec matches baseline FX digest");

    RenderSpriteRimSpec rim{};
    rim.intensity = 0.75f;
    rim.thickness_px = 2.5f;
    rim.r = 1.0f;
    rim.g = 0.85f;
    rim.b = 0.30f;
    rim.angle_deg = 90.0f;
    ecs->set_sprite_rim(rim, true);
    check(is_sprite_rim_active(ecs->sprite_rim()) &&
          std::abs(ecs->sprite_rim().intensity - 0.75f) < 1e-4f &&
          std::abs(ecs->entity_summary().sprite_rim_intensity - 0.75f) < 1e-4f &&
          ecs->compute_fx_scene_digest() != baseline,
        "Sprint 17 B active RenderSpriteRimSpec updates ECS summary and digest");

    ecs->reset_sprite_rim();
    check(!is_sprite_rim_active(ecs->sprite_rim()) &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 17 B reset_sprite_rim restores neutral state and baseline digest");

    ecs->set_sprite_rim(rim, true);
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(!is_sprite_rim_active(ecs->sprite_rim()) &&
          ecs->entity_summary().sprite_rim_intensity == 0.0f,
        "Sprint 17 B Classic Original lockout zeroes active sprite rim");
}

void test_sprint17_wave_c_timed_rim_softness_morph_and_lockout() {
    static_assert(std::is_trivially_copyable<Hd2dCameraMorphState>::value &&
                      sizeof(Hd2dCameraMorphState) <= 128u,
        "Hd2dCameraMorphState must remain trivially copyable and <= 128B");
    static_assert(std::is_trivially_copyable<PackedSpriteRimSpec>::value &&
                      sizeof(PackedSpriteRimSpec) <= 20u,
        "PackedSpriteRimSpec must remain trivially copyable and <= 20B");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t baseline = PresentationEcsWorld::baseline_fx_scene_digest();

    RenderSpriteRimSpec r_start{};
    r_start.intensity = 0.20f;
    r_start.thickness_px = 1.0f;
    r_start.r = 0.40f;
    r_start.g = 0.60f;
    r_start.b = 0.90f;
    r_start.angle_deg = 350.0f;
    ecs->set_sprite_rim(r_start, true, 0u);

    RenderPerspectiveCameraSpec c_end = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_duel_closeup);
    c_end.shadow_softness = 0.90f;
    c_end.ambient_contrast = 1.32f;

    RenderSpriteRimSpec r_end{};
    r_end.intensity = 0.85f;
    r_end.thickness_px = 3.0f;
    r_end.r = 1.00f;
    r_end.g = 0.85f;
    r_end.b = 0.30f;
    r_end.angle_deg = 10.0f;

    ecs->set_hd2d_camera_and_sprite_rim(&c_end, &r_end, true, 12u);
    check(ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph().morph_camera &&
          ecs->hd2d_camera_morph().morph_rim &&
          ecs->hd2d_camera_morph().morph_frames_total == 12u &&
          ecs->hd2d_camera_morph().morph_frames_remaining == 12u,
        "Sprint 17 C timed morph arms camera and sprite rim concurrently");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const std::uint64_t mid_digest = ecs->compute_fx_scene_digest();
    check(ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph().morph_frames_remaining == 6u &&
          ecs->sprite_rim().intensity > 0.45f && ecs->sprite_rim().intensity < 0.60f &&
          (ecs->sprite_rim().angle_deg >= 359.0f || ecs->sprite_rim().angle_deg <= 1.0f) &&
          ecs->hd2d_camera().shadow_softness > 0.30f && ecs->hd2d_camera().shadow_softness < 0.70f &&
          mid_digest != baseline,
        "Sprint 17 C midpoint smoothstep interpolates shortest-arc angle, rim, and shadow_softness");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->sprite_rim().intensity - 0.85f) < 1e-4f &&
          std::abs(ecs->sprite_rim().thickness_px - 3.0f) < 1e-4f &&
          std::abs(ecs->sprite_rim().angle_deg - 10.0f) < 1e-3f &&
          std::abs(ecs->hd2d_camera().shadow_softness - 0.90f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().ambient_contrast - 1.32f) < 1e-4f &&
          ecs->compute_fx_scene_digest() != mid_digest,
        "Sprint 17 C morph settles bit-identically on target rim and look-dev values");

    // Classic Original (!allow_rebirth_fx) ignores set_sprite_rim and cancels active morphs.
    ecs->set_sprite_rim(r_start, true, 10u);
    check(ecs->hd2d_camera_morph().active, "Sprint 17 C standalone set_sprite_rim morph armed");
    ecs->set_sprite_rim(r_end, false, 5u);
    check(ecs->hd2d_camera_morph().morph_frames_total == 10u,
        "Sprint 17 C set_sprite_rim(!allow_rebirth_fx) is strict no-op");
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(!ecs->hd2d_camera_morph().active &&
          !is_sprite_rim_active(ecs->sprite_rim()) &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 17 C Classic Original cancels active rim morph and restores baseline digest");
}

void test_sprint18_wave_a_dof_bloom_pod_morph_and_lockout() {
    static_assert(std::is_trivially_copyable<RenderDofBloomSpec>::value &&
                      sizeof(RenderDofBloomSpec) <= 24u,
        "RenderDofBloomSpec must remain trivially copyable and <= 24B");
    static_assert(std::is_trivially_copyable<PackedDofBloomSpec>::value &&
                      sizeof(PackedDofBloomSpec) <= 8u,
        "PackedDofBloomSpec must remain trivially copyable and <= 8B");
    static_assert(std::is_trivially_copyable<RenderPerspectiveCameraSpec>::value &&
                      sizeof(RenderPerspectiveCameraSpec) <= 48u,
        "RenderPerspectiveCameraSpec must remain trivially copyable and <= 48B");
    static_assert(std::is_trivially_copyable<Hd2dCameraMorphState>::value &&
                      sizeof(Hd2dCameraMorphState) <= 128u,
        "Hd2dCameraMorphState must remain trivially copyable and <= 128B");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t baseline = PresentationEcsWorld::baseline_fx_scene_digest();
    check(!is_dof_bloom_active(ecs->dof_bloom()) &&
          std::abs(ecs->dof_bloom().focal_y - 0.50f) < 1e-5f &&
          std::abs(ecs->dof_bloom().focal_band - 1.00f) < 1e-5f &&
          std::abs(ecs->dof_bloom().bloom_threshold - 0.78f) < 1e-5f &&
          std::abs(ecs->dof_bloom().bloom_knee - 0.15f) < 1e-5f &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 A neutral RenderDofBloomSpec matches baseline FX digest");

    RenderDofBloomSpec db{};
    db.focal_y = 0.25f;
    db.focal_band = 0.18f;
    db.bloom_threshold = 0.42f;
    db.bloom_knee = 0.36f;
    ecs->set_dof_bloom(db, true, 12u);
    check(ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph().morph_dof_bloom &&
          ecs->hd2d_camera_morph().morph_frames_total == 12u,
        "Sprint 18 A timed set_dof_bloom arms smoothstep morph cleanly");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const std::uint64_t mid_digest = ecs->compute_fx_scene_digest();
    check(ecs->hd2d_camera_morph().active &&
          ecs->dof_bloom().focal_y > 0.26f && ecs->dof_bloom().focal_y < 0.49f &&
          ecs->dof_bloom().focal_band > 0.20f && ecs->dof_bloom().focal_band < 0.95f &&
          ecs->dof_bloom().bloom_threshold > 0.43f && ecs->dof_bloom().bloom_threshold < 0.77f &&
          ecs->dof_bloom().bloom_knee > 0.16f && ecs->dof_bloom().bloom_knee < 0.35f &&
          mid_digest != baseline,
        "Sprint 18 A mid-morph smoothstep interpolates focal_y, focal_band, bloom_threshold, bloom_knee");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->dof_bloom().focal_y - 0.25f) < 1e-4f &&
          std::abs(ecs->dof_bloom().focal_band - 0.18f) < 1e-4f &&
          std::abs(ecs->dof_bloom().bloom_threshold - 0.42f) < 1e-4f &&
          std::abs(ecs->dof_bloom().bloom_knee - 0.36f) < 1e-4f &&
          ecs->compute_fx_scene_digest() != mid_digest,
        "Sprint 18 A morph settles accurately onto target RenderDofBloomSpec");

    ecs->reset_dof_bloom();
    check(!is_dof_bloom_active(ecs->dof_bloom()) &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 A reset_dof_bloom restores neutral defaults and baseline digest");

    ecs->set_dof_bloom(db, true);
    ecs->set_dof_bloom(RenderDofBloomSpec{}, false);
    check(is_dof_bloom_active(ecs->dof_bloom()),
        "Sprint 18 A set_dof_bloom(!allow_rebirth_fx) is strict no-op");
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(!is_dof_bloom_active(ecs->dof_bloom()) &&
          !ecs->hd2d_camera_morph().active &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 A Classic Original lockout resets RenderDofBloomSpec to neutral defaults");
}

void test_sprint18_wave_b_color_grade_pod_morph_and_lockout() {
    static_assert(std::is_trivially_copyable<RenderColorGradeSpec>::value &&
                      sizeof(RenderColorGradeSpec) <= 24u,
        "RenderColorGradeSpec must remain trivially copyable and <= 24B");
    static_assert(std::is_trivially_copyable<PackedColorGradeSpec>::value &&
                      sizeof(PackedColorGradeSpec) <= 12u,
        "PackedColorGradeSpec must remain trivially copyable and <= 12B");
    static_assert(std::is_trivially_copyable<Hd2dCameraMorphState>::value &&
                      sizeof(Hd2dCameraMorphState) <= 128u,
        "Hd2dCameraMorphState must remain trivially copyable and <= 128B");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t baseline = PresentationEcsWorld::baseline_fx_scene_digest();
    check(!is_color_grade_active(ecs->color_grade()) &&
          std::abs(ecs->color_grade().vignette_strength - 0.0f) < 1e-5f &&
          std::abs(ecs->color_grade().shadow_tint_r - 1.0f) < 1e-5f &&
          std::abs(ecs->color_grade().shadow_tint_g - 1.0f) < 1e-5f &&
          std::abs(ecs->color_grade().shadow_tint_b - 1.0f) < 1e-5f &&
          std::abs(ecs->color_grade().saturation - 1.0f) < 1e-5f &&
          std::abs(ecs->color_grade().contrast - 1.0f) < 1e-5f &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 B neutral RenderColorGradeSpec matches baseline FX digest");

    RenderColorGradeSpec cg{};
    cg.vignette_strength = 0.42f;
    cg.shadow_tint_r = 0.45f;
    cg.shadow_tint_g = 0.65f;
    cg.shadow_tint_b = 0.95f;
    cg.saturation = 1.40f;
    cg.contrast = 1.24f;
    ecs->set_color_grade(cg, true, 12u);
    check(ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph().morph_color_grade &&
          ecs->hd2d_camera_morph().morph_frames_total == 12u,
        "Sprint 18 B timed set_color_grade arms smoothstep morph cleanly");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const std::uint64_t mid_digest = ecs->compute_fx_scene_digest();
    check(ecs->hd2d_camera_morph().active &&
          ecs->color_grade().vignette_strength > 0.15f && ecs->color_grade().vignette_strength < 0.30f &&
          ecs->color_grade().shadow_tint_r > 0.60f && ecs->color_grade().shadow_tint_r < 0.85f &&
          ecs->color_grade().saturation > 1.10f && ecs->color_grade().saturation < 1.30f &&
          ecs->color_grade().contrast > 1.05f && ecs->color_grade().contrast < 1.20f &&
          mid_digest != baseline,
        "Sprint 18 B mid-morph smoothstep interpolates vignette, shadow tint, saturation, contrast");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->color_grade().vignette_strength - 0.42f) < 1e-4f &&
          std::abs(ecs->color_grade().shadow_tint_r - 0.45f) < 1e-4f &&
          std::abs(ecs->color_grade().shadow_tint_g - 0.65f) < 1e-4f &&
          std::abs(ecs->color_grade().shadow_tint_b - 0.95f) < 1e-4f &&
          std::abs(ecs->color_grade().saturation - 1.40f) < 1e-4f &&
          std::abs(ecs->color_grade().contrast - 1.24f) < 1e-4f &&
          ecs->compute_fx_scene_digest() != mid_digest,
        "Sprint 18 B morph settles accurately onto target RenderColorGradeSpec");

    ecs->reset_color_grade();
    check(!is_color_grade_active(ecs->color_grade()) &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 B reset_color_grade restores neutral defaults and baseline digest");

    ecs->set_color_grade(cg, true);
    ecs->set_color_grade(RenderColorGradeSpec{}, false);
    check(is_color_grade_active(ecs->color_grade()),
        "Sprint 18 B set_color_grade(!allow_rebirth_fx) is strict no-op");
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(!is_color_grade_active(ecs->color_grade()) &&
          !ecs->hd2d_camera_morph().active &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 B Classic Original lockout resets RenderColorGradeSpec to neutral defaults");
}

void test_sprint18_wave_c_atmosphere_pod_morph_and_lockout() {
    static_assert(std::is_trivially_copyable<RenderAtmosphereSpec>::value &&
                      sizeof(RenderAtmosphereSpec) <= 24u,
        "RenderAtmosphereSpec must remain trivially copyable and <= 24B");
    static_assert(std::is_trivially_copyable<PackedAtmosphereSpec>::value &&
                      sizeof(PackedAtmosphereSpec) <= 8u,
        "PackedAtmosphereSpec must remain trivially copyable and <= 8B");
    static_assert(std::is_trivially_copyable<Hd2dAtmosphereMorphState>::value &&
                      sizeof(Hd2dAtmosphereMorphState) <= 48u,
        "Hd2dAtmosphereMorphState must remain trivially copyable and <= 48B");
    static_assert(std::is_trivially_copyable<Hd2dCameraMorphState>::value &&
                      sizeof(Hd2dCameraMorphState) <= 128u,
        "Hd2dCameraMorphState must remain trivially copyable and <= 128B");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t baseline = PresentationEcsWorld::baseline_fx_scene_digest();
    check(!is_atmosphere_active(ecs->atmosphere()) &&
          std::abs(ecs->atmosphere().sky_horizon_mix - 0.0f) < 1e-5f &&
          std::abs(ecs->atmosphere().sun_shaft_intensity - 0.0f) < 1e-5f &&
          std::abs(ecs->atmosphere().sun_azimuth_deg - 45.0f) < 1e-5f &&
          std::abs(ecs->atmosphere().weather_sheen - 0.0f) < 1e-5f &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 C neutral RenderAtmosphereSpec matches baseline FX digest");

    RenderAtmosphereSpec at_start{};
    at_start.sky_horizon_mix = 0.20f;
    at_start.sun_shaft_intensity = 0.20f;
    at_start.sun_azimuth_deg = 350.0f;
    at_start.weather_sheen = 0.15f;
    ecs->set_atmosphere(at_start, true, 0u);

    RenderAtmosphereSpec at_end{};
    at_end.sky_horizon_mix = 0.68f;
    at_end.sun_shaft_intensity = 0.78f;
    at_end.sun_azimuth_deg = 10.0f;
    at_end.weather_sheen = 0.65f;
    ecs->set_atmosphere(at_end, true, 12u);
    check(ecs->atmosphere_morph().active &&
          ecs->hd2d_camera_morph_summary().active &&
          ecs->atmosphere_morph().morph_frames_total == 12u,
        "Sprint 18 C timed set_atmosphere arms smoothstep morph cleanly");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    const std::uint64_t mid_digest = ecs->compute_fx_scene_digest();
    check(ecs->atmosphere_morph().active &&
          ecs->atmosphere().sky_horizon_mix > 0.35f && ecs->atmosphere().sky_horizon_mix < 0.55f &&
          ecs->atmosphere().sun_shaft_intensity > 0.35f && ecs->atmosphere().sun_shaft_intensity < 0.65f &&
          (ecs->atmosphere().sun_azimuth_deg >= 359.0f || ecs->atmosphere().sun_azimuth_deg <= 1.0f) &&
          ecs->atmosphere().weather_sheen > 0.28f && ecs->atmosphere().weather_sheen < 0.52f &&
          mid_digest != baseline,
        "Sprint 18 C mid-morph smoothstep interpolates sky mix, shafts, sheen, and shortest-arc sun_azimuth_deg");

    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->atmosphere_morph().active &&
          !ecs->hd2d_camera_morph_summary().active &&
          std::abs(ecs->atmosphere().sky_horizon_mix - 0.68f) < 1e-4f &&
          std::abs(ecs->atmosphere().sun_shaft_intensity - 0.78f) < 1e-4f &&
          std::abs(ecs->atmosphere().sun_azimuth_deg - 10.0f) < 1e-2f &&
          std::abs(ecs->atmosphere().weather_sheen - 0.65f) < 1e-4f &&
          ecs->compute_fx_scene_digest() != mid_digest,
        "Sprint 18 C morph settles accurately onto target RenderAtmosphereSpec");

    ecs->reset_atmosphere();
    check(!is_atmosphere_active(ecs->atmosphere()) &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 C reset_atmosphere restores neutral defaults and baseline digest");

    ecs->set_atmosphere(at_end, true, 8u);
    ecs->set_atmosphere(RenderAtmosphereSpec{}, false, 4u);
    check(ecs->atmosphere_morph().active &&
          ecs->atmosphere_morph().morph_frames_total == 8u,
        "Sprint 18 C set_atmosphere(!allow_rebirth_fx) is strict no-op");
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(!is_atmosphere_active(ecs->atmosphere()) &&
          !ecs->atmosphere_morph().active &&
          ecs->compute_fx_scene_digest() == baseline,
        "Sprint 18 C Classic Original lockout resets RenderAtmosphereSpec to neutral defaults");
}

void test_sprint18_wave_d_named_look_bundle_presets_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t baseline_digest = ecs->compute_fx_scene_digest();

    Hd2dLookBundlePresetId bad_id = Hd2dLookBundlePresetId::classic_flat;
    check(!parse_hd2d_look_bundle_preset("unknown_bundle", bad_id) &&
          !parse_hd2d_look_bundle_preset("", bad_id),
        "Sprint 18 D rejects unknown Look-Dev bundle preset names");

    // 1. classic_flat preserves zero-override 2D Classic identity bit-for-bit.
    const Hd2dLookDevBundlePreset flat_b =
        make_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::classic_flat);
    check(flat_b.name == "classic_flat" &&
          !is_hd2d_camera_active(flat_b.camera) &&
          !is_sprite_rim_active(flat_b.sprite_rim) &&
          !is_dof_bloom_active(flat_b.dof_bloom) &&
          !is_color_grade_active(flat_b.color_grade) &&
          !is_atmosphere_active(flat_b.atmosphere),
        "Sprint 18 D classic_flat Look-Dev bundle preset is zero-override 2D Classic identity");

    ecs->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::classic_flat, true);
    check(ecs->effective_look_bundle_name() == "classic_flat" &&
          ecs->compute_fx_scene_digest() == baseline_digest,
        "Sprint 18 D applying classic_flat bundle keeps baseline FX digest bit-identical");

    // 2. Each of the 3 named HD-2D bundles activates all 5 Look-Dev subsystems & distinct digests.
    const Hd2dLookBundlePresetId active_ids[] = {
        Hd2dLookBundlePresetId::tsubasa_hd2d_noon,
        Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight,
        Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby
    };
    std::uint64_t digests[3]{};
    for (std::size_t i = 0u; i < 3u; ++i) {
        const Hd2dLookBundlePresetId id = active_ids[i];
        Hd2dLookBundlePresetId parsed = Hd2dLookBundlePresetId::classic_flat;
        check(parse_hd2d_look_bundle_preset(hd2d_look_bundle_preset_name(id), parsed) && parsed == id,
            "Sprint 18 D look-dev bundle name round-trips through parse_hd2d_look_bundle_preset");
        ecs->set_hd2d_look_bundle_preset(id, true);
        Hd2dLookBundlePresetId inferred = Hd2dLookBundlePresetId::classic_flat;
        check(is_hd2d_camera_active(ecs->hd2d_camera()) &&
              is_sprite_rim_active(ecs->sprite_rim()) &&
              is_dof_bloom_active(ecs->dof_bloom()) &&
              is_color_grade_active(ecs->color_grade()) &&
              is_atmosphere_active(ecs->atmosphere()) &&
              ecs->effective_look_bundle_name() == hd2d_look_bundle_preset_name(id) &&
              infer_hd2d_look_bundle_preset(
                  ecs->hd2d_camera(),
                  ecs->sprite_rim(),
                  ecs->dof_bloom(),
                  ecs->color_grade(),
                  ecs->atmosphere(),
                  inferred) &&
              inferred == id,
            "Sprint 18 D named Look-Dev bundle activates all 5 subsystems and infers back accurately");
        digests[i] = ecs->compute_fx_scene_digest();
        check(digests[i] != baseline_digest,
            "Sprint 18 D active Look-Dev bundle yields distinct FX digest vs classic_flat");
    }
    check(digests[0] != digests[1] && digests[0] != digests[2] && digests[1] != digests[2],
        "Sprint 18 D all 3 named HD-2D Look-Dev bundles produce distinct FX digests");

    // 3. Timed smoothstep morph between tsubasa_hd2d_noon -> tsubasa_hd2d_rain_derby settles cleanly.
    ecs->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::tsubasa_hd2d_noon, true);
    ecs->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby, true, 12u);
    check(ecs->hd2d_camera_morph_summary().active &&
          ecs->atmosphere_morph().active,
        "Sprint 18 D timed bundle preset switch arms both core and atmosphere smoothstep morphs");
    for (int f = 0; f < 12; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    Hd2dLookBundlePresetId settled = Hd2dLookBundlePresetId::classic_flat;
    check(!ecs->hd2d_camera_morph_summary().active &&
          !ecs->atmosphere_morph().active &&
          ecs->effective_look_bundle_name() == "tsubasa_hd2d_rain_derby" &&
          infer_hd2d_look_bundle_preset(
              ecs->hd2d_camera(),
              ecs->sprite_rim(),
              ecs->dof_bloom(),
              ecs->color_grade(),
              ecs->atmosphere(),
              settled) &&
          settled == Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby,
        "Sprint 18 D timed Look-Dev bundle morph settles onto exact target preset");

    // 4. !allow_rebirth_fx is strict no-op, and Classic sync resets to classic_flat identity.
    ecs->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::classic_flat, false);
    check(ecs->effective_look_bundle_name() == "tsubasa_hd2d_rain_derby" &&
          ecs->compute_fx_scene_digest() == digests[2],
        "Sprint 18 D set_hd2d_look_bundle_preset(!allow_rebirth_fx) is strict no-op");
    MatchRuntimeState st{};
    ecs->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(ecs->effective_look_bundle_name() == "classic_flat" &&
          ecs->compute_fx_scene_digest() == baseline_digest &&
          !is_hd2d_camera_active(ecs->hd2d_camera()) &&
          !is_atmosphere_active(ecs->atmosphere()),
        "Sprint 18 D Classic Original sync restores bit-identical classic_flat identity");
}

void test_sprint19_wave_a_camera_track_player_seek_beats_and_lockout() {
    static_assert(std::is_trivially_copyable<RenderCameraTrackKeyframe>::value &&
                      sizeof(RenderCameraTrackKeyframe) <= 32u,
        "RenderCameraTrackKeyframe must be <= 32B");
    static_assert(std::is_trivially_copyable<RenderCameraTrackSpec>::value &&
                      sizeof(RenderCameraTrackSpec) <= 192u,
        "RenderCameraTrackSpec must be <= 192B");
    static_assert(std::is_trivially_copyable<Hd2dCameraTrackPlayer>::value &&
                      sizeof(Hd2dCameraTrackPlayer) <= 128u,
        "Hd2dCameraTrackPlayer must be <= 128B");

    auto ecs_step = std::make_unique<PresentationEcsWorld>();
    auto ecs_seek = std::make_unique<PresentationEcsWorld>();
    const std::uint64_t baseline_digest = ecs_step->compute_fx_scene_digest();

    // 1. All 4 beats parse, evaluate deterministically forward vs instant seek, and settle cleanly.
    const Hd2dCameraTrackBeatId beats[4] = {
        Hd2dCameraTrackBeatId::kickoff_sweep,
        Hd2dCameraTrackBeatId::shot_dramatic_push,
        Hd2dCameraTrackBeatId::goal_orbit_celebration,
        Hd2dCameraTrackBeatId::halftime_crane
    };
    for (const Hd2dCameraTrackBeatId beat_id : beats) {
        Hd2dCameraTrackBeatId parsed = Hd2dCameraTrackBeatId::none;
        check(parse_hd2d_camera_track_beat(hd2d_camera_track_beat_name(beat_id), parsed) &&
              parsed == beat_id,
            "Sprint 19 A beat name round-trips cleanly");
        ecs_step->set_camera_track_beat(beat_id, true, false);
        ecs_seek->set_camera_track_beat(beat_id, true, false);
        check(ecs_step->camera_track_player().active &&
              ecs_step->camera_track_player().current_frame == 0u &&
              ecs_step->compute_fx_scene_digest() == ecs_seek->compute_fx_scene_digest() &&
              ecs_step->compute_fx_scene_digest() != baseline_digest,
            "Sprint 19 A beat starts active at frame 0 with non-baseline FX digest");

        const std::uint32_t total = ecs_step->camera_track().total_frames;
        const std::uint32_t sample_frames[] = {1u, total / 3u, total / 2u, total - 1u, total};
        std::size_t si = 0u;
        for (std::uint32_t f = 1u; f <= total; ++f) {
            ecs_step->step_presentation(1.0f / 60.0f);
            if (si < 5u && f == sample_frames[si]) {
                ecs_seek->seek_camera_track_frame(f, true);
                const RenderPerspectiveCameraSpec& cs = ecs_step->hd2d_camera();
                const RenderPerspectiveCameraSpec& ck = ecs_seek->hd2d_camera();
                check(ecs_step->camera_track_player().current_frame == ecs_seek->camera_track_player().current_frame &&
                      ecs_step->camera_track_player().active == ecs_seek->camera_track_player().active &&
                      ecs_step->camera_track_player().finished == ecs_seek->camera_track_player().finished &&
                      ecs_step->compute_fx_scene_digest() == ecs_seek->compute_fx_scene_digest() &&
                      std::abs(cs.pitch_tilt_deg - ck.pitch_tilt_deg) < 1e-5f &&
                      std::abs(cs.fov_deg - ck.fov_deg) < 1e-5f &&
                      std::abs(cs.camera_height - ck.camera_height) < 1e-5f &&
                      std::abs(cs.dof_strength - ck.dof_strength) < 1e-5f,
                    "Sprint 19 A forward 60Hz step matches instant seek bit-for-bit across all beat frames");
                ++si;
            }
        }
        check(!ecs_step->camera_track_player().active &&
              ecs_step->camera_track_player().finished &&
              ecs_step->camera_track_player().current_frame == total,
            "Sprint 19 A non-looping beat settles cleanly at total_frames");
    }

    // 2. Looping track + custom 6-keyframe track wraps modulo total_frames deterministically.
    RenderCameraTrackSpec custom_track{};
    custom_track.beat_id = Hd2dCameraTrackBeatId::none;
    custom_track.custom = true;
    custom_track.loop = true;
    custom_track.keyframe_count = 6u;
    custom_track.total_frames = 60u;
    for (std::size_t i = 0u; i < 6u; ++i) {
        const std::uint32_t f = static_cast<std::uint32_t>(i * 12u);
        custom_track.keyframes[i] = make_camera_track_keyframe(
            f,
            RenderPerspectiveCameraSpec{
                14.0f + static_cast<float>(i) * 4.0f,
                50.0f - static_cast<float>(i) * 3.0f,
                280.0f - static_cast<float>(i) * 20.0f,
                190.0f,
                0.30f + static_cast<float>(i) * 0.10f,
                0.20f + static_cast<float>(i) * 0.05f,
                0.40f,
                0.50f,
                1.10f});
    }
    ecs_step->set_camera_track(custom_track, true);
    ecs_seek->set_camera_track(custom_track, true);
    for (std::uint32_t f = 1u; f <= 135u; ++f) {
        ecs_step->step_presentation(1.0f / 60.0f);
    }
    ecs_seek->seek_camera_track_frame(135u, true);
    check(ecs_step->camera_track_player().active &&
          ecs_step->camera_track_player().current_frame == 15u &&
          ecs_seek->camera_track_player().current_frame == 15u &&
          ecs_step->compute_fx_scene_digest() == ecs_seek->compute_fx_scene_digest(),
        "Sprint 19 A looping 6-keyframe custom camera track maintains exact modulo step/seek parity");

    // 3. !allow_rebirth_fx no-op, classic_flat reset, and Classic Original sync restore baseline identity.
    const std::uint64_t loop_dig = ecs_step->compute_fx_scene_digest();
    ecs_step->set_camera_track_beat(Hd2dCameraTrackBeatId::halftime_crane, false);
    ecs_step->seek_camera_track_frame(5u, false);
    check(ecs_step->compute_fx_scene_digest() == loop_dig,
        "Sprint 19 A !allow_rebirth_fx camera track calls are strict no-ops");

    ecs_step->set_hd2d_look_bundle_preset(Hd2dLookBundlePresetId::classic_flat, true);
    check(!ecs_step->camera_track_player().active &&
          ecs_step->camera_track().keyframe_count == 0u &&
          !is_hd2d_camera_active(ecs_step->hd2d_camera()) &&
          ecs_step->compute_fx_scene_digest() == baseline_digest,
        "Sprint 19 A classic_flat resets camera track and restores baseline FX digest");

    MatchRuntimeState st{};
    ecs_seek->sync_from_simulation(st, {}, 1.0f / 60.0f, false);
    check(!ecs_seek->camera_track_player().active &&
          ecs_seek->camera_track().keyframe_count == 0u &&
          !is_hd2d_camera_active(ecs_seek->hd2d_camera()) &&
          ecs_seek->compute_fx_scene_digest() == baseline_digest,
        "Sprint 19 A Classic Original sync resets camera track cleanly");
}

} // namespace

int main() {
    try {
        test_soa_pools_insert_update_swap_erase();
        test_readonly_simulation_sync_and_original_fx_lockout();
        test_spotlight_pool_ball_glow_shockwaves_and_new_weather_modes();
        test_lighting_schedule_wind_drift_and_camera_getters();
        test_player_attached_lights_auras_chromatic_decay_and_camera_override();
        test_weather_cross_fade_interpolator();
        test_match_tension_presentation_modulator();
        test_audio_cutin_pulse_hook();
        test_render_layer_mask_isolation_and_original_lockout();
        test_peak_entity_counters_and_reset();
        test_fx_scene_digest_determinism();
        test_emitter_intensity_scaling_and_defaults();
        test_pool_saturation_eviction_and_camera_trauma_bounds();
        test_sprint12_wave_b_lighting_schedule_and_overlapping_crossfades();
        test_sprint14_wave_a_shader_morph_and_ambient_light_rig();
        test_sprint14_wave_d_hd2d_camera_pod_seam_and_lockout();
        test_sprint15_wave_d_hd2d_presets_and_morph_pod_abi();
        test_sprint16_wave_a_hd2d_preset_persistence_and_lockout();
        test_sprint16_wave_b_shadow_count_diagnostic_and_lockout();
        test_sprint16_wave_d_sprint14_to_16_pod_abi_and_morph_lockout();
        test_sprint17_wave_a_shadow_softness_and_ambient_contrast();
        test_sprint17_wave_b_sprite_rim_pod_and_lockout();
        test_sprint17_wave_c_timed_rim_softness_morph_and_lockout();
        test_sprint18_wave_a_dof_bloom_pod_morph_and_lockout();
        test_sprint18_wave_b_color_grade_pod_morph_and_lockout();
        test_sprint18_wave_c_atmosphere_pod_morph_and_lockout();
        test_sprint18_wave_d_named_look_bundle_presets_and_lockout();
        test_sprint19_wave_a_camera_track_player_seek_beats_and_lockout();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
