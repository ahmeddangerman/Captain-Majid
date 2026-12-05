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

} // namespace

int main() {
    test_soa_pools_insert_update_swap_erase();
    test_readonly_simulation_sync_and_original_fx_lockout();
    return g_checks > 0u ? 0 : 1;
}
