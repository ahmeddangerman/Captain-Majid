#include "captain/classic_host_foundation_runtime.hpp"

#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

void test_cli_parsing_defaults_and_validation() {
    ClassicFoundationHostConfig cfg;
    check(cfg.renderer_mode == ClassicFoundationRendererMode::sw, "default renderer is sw");
    check(!cfg.supervisory_port.has_value(), "supervisory port disabled by default");

    std::string err;
    check(parse_classic_foundation_cli_tokens(
        {"--lang", "ar", "--renderer", "auto", "--supervisory-port", "47800", "--render-check"},
        cfg, err), "valid CLI flags parse cleanly alongside unrelated host flags");
    check(cfg.renderer_mode == ClassicFoundationRendererMode::auto_select, "renderer set to auto");
    check(cfg.supervisory_port == std::optional<std::uint16_t>(static_cast<std::uint16_t>(47800u)),
        "supervisory port parsed");

    const ClassicFoundationHostConfig before = cfg;
    check(!parse_classic_foundation_cli_tokens({"--renderer=vulkan"}, cfg, err),
        "unsupported renderer rejected");
    check(cfg.renderer_mode == before.renderer_mode, "failed CLI parse is atomic");
    check(!parse_classic_foundation_cli_tokens({"--supervisory-port", "70000"}, cfg, err),
        "out-of-range port rejected");
}

void test_crisp_sw_pixel_preservation_and_stage_cache() {
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = true;
    cfg.canvas_width = 128;
    cfg.canvas_height = 128;

    ClassicHostFoundationRuntime rt;
    check(rt.initialize(cfg), "runtime initializes in sw mode");

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    catalog->team_records[5] = std::vector<std::uint8_t>{0x11u, 0x22u, 0x33u};
    content->data->classic_fixtures = catalog;
    check(rt.cache_match_content(*content), "34-stage cache built via MatchPersistentArena");

    auto stage5 = std::make_unique<MatchContent>();
    check(rt.resolve_cached_stage_content(5u, *content, *stage5), "stage 5 resolved from cache");
    check(stage5->data.has_value() &&
          stage5->data->selected_classic_stage == std::optional<std::uint8_t>(static_cast<std::uint8_t>(5u)),
        "stage 5 selected_classic_stage populated");

    ClassicRgbaSurface surf = ClassicRgbaSurface::create(128, 128, ClassicPixelFormat::rgba8888);
    surf.clear(ClassicRgbaColor{25u, 90u, 35u, 255u});
    surf.fill_rect(20, 20, 16, 16, ClassicRgbaColor{240u, 240u, 240u, 255u}, false);
    const std::vector<std::uint8_t> baseline = surf.pixels;

    auto step = std::make_unique<MatchStepResult>();
    step->state.session.phase = FieldSessionPhase::player_control;
    step->state.session.current.field.ball_x = 64u;
    step->state.session.current.field.ball_y = 64u;
    step->events.push_back(MatchEvent{ControlPresentationRequest{ControlPresentationKind::script, 12u, 0u}});

    rt.begin_frame();
    rt.consume_match_step(step->state, *step, nullptr, true, 1.0f / 60.0f, true);
    const ClassicPresentViewport vp = compute_present_viewport(128, 128, ClassicAspectMode::aspect_4_3);
    const ClassicShaderPreset crisp = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    check(rt.render_fx_and_lighting(surf, vp, crisp), "render_fx_and_lighting succeeds in crisp sw mode");
    rt.end_frame(60.0);

    check(surf.pixels == baseline,
        "Original mode + crisp SW preserves surface pixels 100% byte-for-byte");
    check(rt.frame_scratch().telemetry().frame_index == 1u, "frame scratch index tracked");
}

void test_gl_fallback_boss_moments_and_supervisory_roundtrip() {
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::gl; // graceful fallback to SW without GL context
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);
    cfg.original_rules_locked = false;
    cfg.canvas_width = 160;
    cfg.canvas_height = 120;

    ClassicHostFoundationRuntime rt;
    check(rt.initialize(cfg), "runtime initializes in gl mode with graceful fallback");
    check(rt.backend_capabilities().fell_back_to_software, "graceful SW fallback active");
    check(rt.is_supervisory_running() && rt.supervisory_bound_port() != 0u,
        "supervisory TCP bridge running on 127.0.0.1");

    const agy::ScriptPack pack = agy::make_boss_moment_script_pack({
        agy::ScriptEntry{
            "boss_flare",
            agy::ScriptHook::on_shot_compare,
            true,
            "if (sim_is_boss_stage && sim_is_special_shot) { "
            "boss_aura_active = true; boss_aura_tier = 2; "
            "boss_aura_intensity_bp = 1.5000; boss_aura_radius_px = 40; "
            "boss_ambient_intensity_bp = 0.6000; boss_burst_particles = 12; "
            "boss_point_light_intensity_bp = 1.4000; boss_point_light_radius_px = 48; }"
        }
    });
    agy::ScriptHookRegistry registry;
    agy::ScriptError err;
    check(registry.load(pack, err), "boss moment script pack loaded");

    auto step = std::make_unique<MatchStepResult>();
    step->state.session.phase = FieldSessionPhase::shot_flight_pending;
    step->state.session.current.clock.remaining = 88u;
    step->state.session.current.field.ball_x = 80u;
    step->state.session.current.field.ball_y = 60u;
    step->state.session.current.field.ball_owner = 9u;
    step->events.push_back(MatchEvent{ControlPresentationRequest{ControlPresentationKind::script, 50u, 0u}});

    ClassicRgbaSurface surf = ClassicRgbaSurface::create(160, 120, ClassicPixelFormat::rgba8888);
    surf.clear(ClassicRgbaColor{40u, 100u, 50u, 255u});
    const std::vector<std::uint8_t> before = surf.pixels;

    rt.begin_frame();
    rt.consume_match_step(step->state, *step, &registry, true, 1.0f / 60.0f, true);
    check(rt.ecs().boss_auras().size() == 1u && rt.ecs().particles().size() > 0u,
        "boss moment script spawned aura and particles in ECS");

    ClassicPresentViewport vp{};
    vp.content_x = 0;
    vp.content_y = 0;
    vp.content_width = 160;
    vp.content_height = 120;
    vp.logical_width = 160;
    vp.logical_height = 120;
    const ClassicShaderPreset crisp = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    check(rt.render_fx_and_lighting(surf, vp, crisp), "FX and lighting composited onto surface");
    check(surf.pixels != before, "Rebirth FX/lighting modifies surface pixels");
    rt.end_frame(60.0);

    // Connect via localhost TCP socket and trigger a live point light via JSON-RPC.
#ifdef _WIN32
    WSADATA wsa{};
    const bool wsa_ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    check(wsa_ok, "WSAStartup ok");
    SOCKET sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock != INVALID_SOCKET, "client socket created");
#else
    int sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock >= 0, "client socket created");
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(rt.supervisory_bound_port());
    check(::connect(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0,
        "connected to supervisory port");
    const std::string cmd =
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"spawn_point_light\","
        "\"params\":{\"entity_id\":1050,\"x\":40.0,\"y\":40.0,\"radius\":32.0,\"intensity\":1.5}}\n";
    check(::send(sock, cmd.data(), static_cast<int>(cmd.size()), 0) == static_cast<int>(cmd.size()),
        "JSON-RPC command sent");

    std::size_t applied = 0u;
    for (int i = 0; i < 40 && applied == 0u; ++i) {
        applied += rt.poll_supervisory();
    }
    check(applied == 1u && rt.ecs().point_lights().contains(1050u),
        "supervisory command polled and applied to ECS");

    check(rt.trigger_boss_moment_archetype(agy::BossMomentArchetype::overdrive_aura),
        "trigger_boss_moment_archetype succeeds in Rebirth mode");
    check(rt.active_boss_banner().has_value() &&
          rt.active_boss_banner()->en == "OVERDRIVE STRIKE AURA",
        "active_boss_banner exposes trilingual banner metadata");
    check(rt.trigger_weather_effect(StadiumWeatherKind::stadium_rain, 0.9f),
        "trigger_weather_effect succeeds in Rebirth mode");

    rt.set_original_rules_locked(true);
    check(!rt.trigger_boss_moment_archetype(agy::BossMomentArchetype::floodlight_surge),
        "Original mode locks out trigger_boss_moment_archetype");
    check(!rt.trigger_weather_effect(StadiumWeatherKind::dusk_floodlights, 1.0f),
        "Original mode locks out trigger_weather_effect");

#ifdef _WIN32
    closesocket(sock);
    WSACleanup();
#else
    ::close(sock);
#endif
    rt.shutdown();
}

} // namespace

int main() {
    try {
        test_cli_parsing_defaults_and_validation();
        test_crisp_sw_pixel_preservation_and_stage_cache();
        test_gl_fallback_boss_moments_and_supervisory_roundtrip();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
