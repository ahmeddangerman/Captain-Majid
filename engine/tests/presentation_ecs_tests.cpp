#include "captain/presentation_ecs.hpp"

#include <memory>
#include <stdexcept>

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

} // namespace

int main() {
    test_soa_pools_insert_update_swap_erase();
    test_readonly_simulation_sync_and_original_fx_lockout();
    test_spotlight_pool_ball_glow_shockwaves_and_new_weather_modes();
    return g_checks > 0u ? 0 : 1;
}
