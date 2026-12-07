#include "captain/classic_host_foundation_runtime.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

thread_local bool g_track_thread_heap_allocs = false;
std::atomic<std::size_t> g_tracked_heap_allocs{0u};

} // namespace

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new(std::size_t size) {
    if (g_track_thread_heap_allocs) {
        g_tracked_heap_allocs.fetch_add(1u, std::memory_order_relaxed);
    }
    if (void* ptr = std::malloc(size == 0u ? 1u : size)) {
        return ptr;
    }
    throw std::bad_alloc();
}

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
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

void test_arena_10000_frames_and_34_stage_cache_stress() {
    FrameScratchArena scratch(65536u);
    std::size_t expected_peak = 0u;

    for (std::uint64_t frame = 1u; frame <= 10000u; ++frame) {
        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        cmds.push_clear(ClassicRgbaColor{24u, 96u, 40u, 255u});
        cmds.push_environment_lighting(EnvironmentLightingState{});
        for (int s = 0; s < 22; ++s) {
            cmds.push_sprite_quad(RenderSpriteQuadPayload{
                static_cast<float>(40 + s * 8), 100.0f, 16.0f, 16.0f, 8.0f, 8.0f,
                static_cast<std::uint32_t>(s + 1), ClassicRgbaColor{255u, 255u, 255u, 255u},
                static_cast<std::uint8_t>(s >= 11 ? 1u : 0u), false, false
            });
        }
        if ((frame % 50u) == 1u) {
            void* spike = scratch.allocate(4096u);
            check(spike != nullptr, "periodic frame spike allocation succeeds");
        }
        scratch.end_frame();
        if (frame == 1u) {
            expected_peak = scratch.telemetry().peak_frame_bytes;
        }
    }

    const FrameScratchTelemetry tel = scratch.telemetry();
    check(tel.frame_index == 10000u, "10,000 simulated 60 Hz frames completed");
    check(tel.arena.failed_allocations == 0u && tel.frame_overflow_count == 0u,
        "zero failed allocations or frame overflows over 10,000 frames");
    check(tel.arena.reset_count == 10000u, "O(1) reset invoked once per frame");
    check(tel.peak_frame_bytes == expected_peak && expected_peak > tel.last_frame_bytes,
        "high-water-mark telemetry remained bounded and deterministic without growth");

    // 34-stage MatchPersistentArena lookup stress.
    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    auto prog = std::make_shared<ClassicProgressionContent>();
    auto routes = std::make_shared<ClassicOriginalResultRoutes>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>(16u, static_cast<std::uint8_t>(s + 1u));
        prog->campaign_by_stage[s] = static_cast<std::uint8_t>(s % 6u);
        routes->win_event[s] = static_cast<std::uint8_t>(s + 20u);
    }
    content->data->classic_fixtures = catalog;
    content->data->classic_progression = prog;
    content->data->classic_result_routes = routes;

    MatchPersistentArena persistent(256u * 1024u);
    const MatchStageSliceCache* cache = persistent.build_stage_slice_cache(*content);
    check(cache != nullptr && cache->populated_stage_count == kMatchStageSliceCount,
        "all 34 stage slices cached");

    auto out_stage = std::make_unique<MatchContent>();
    for (int iter = 0; iter < 500; ++iter) {
        const std::uint8_t stage = static_cast<std::uint8_t>(iter % static_cast<int>(kMatchStageSliceCount));
        const MatchStageSliceEntry* entry = persistent.find_stage_slice(stage);
        check(entry != nullptr && entry->has_fixture_record && entry->fixture_record_size == 16u,
            "34-stage lookup returns valid cached slice");
        check(persistent.populate_stage_match_content(stage, *content, *out_stage),
            "populate_stage_match_content succeeds in stress loop");
    }
}

void test_ecs_and_software_backend_weather_aura_stress() {
    PresentationEcsWorld ecs;
    FrameScratchArena scratch(256u * 1024u);
    SoftwareRenderBackend sw;
    check(sw.initialize(256, 240, ClassicPixelFormat::rgba8888), "software backend initializes");

    check(ecs.apply_weather_effect(StadiumWeatherKind::stadium_rain, 1.0f, true),
        "stadium_rain weather enabled");
    check(agy::apply_boss_moment_archetype(
        agy::BossMomentArchetype::overdrive_aura, ecs, kBallEntityId, true, nullptr),
        "overdrive_aura archetype enabled");

    for (int frame = 0; frame < 300; ++frame) {
        scratch.begin_frame();

        if ((frame % 5) == 0) {
            const EntityId light_id = kDynamicFxEntityBase + static_cast<EntityId>(frame % 15);
            ecs.transforms().upsert(light_id, Transform2D{
                static_cast<float>(32 + (frame * 13) % 192),
                static_cast<float>(40 + (frame * 17) % 160),
                1.0f, 1.0f, 0.0f, 5u
            });
            ecs.point_lights().upsert(light_id, PointLight2D{
                0.0f, 0.0f, 48.0f, 1.25f, 1.0f, 0.85f, 0.5f, true
            });
            ParticleEmitter2D burst{};
            burst.lifetime_sec = 0.45f;
            burst.size_px = 2.0f;
            ecs.spawn_particle_burst(128.0f, 120.0f, 32u, burst);
        }

        ecs.step_presentation(1.0f / 60.0f);
        check(ecs.particles().size() <= kMaxActivePresentationParticles,
            "active particles remain strictly bounded by kMaxActivePresentationParticles");
        check(ecs.point_lights().size() <= 16u, "point light pool stays bounded");

        RenderCommandList cmds(scratch);
        populate_render_commands(ecs, cmds, 256, 240);
        check(sw.execute(cmds), "software backend renders heavy weather+aura+lights frame");
        scratch.end_frame();
    }

    const ClassicRgbaSurface* surf = sw.present_surface();
    check(surf != nullptr && !surf->empty(), "final stressed surface valid");
}

void test_supervisory_bridge_adversarial_json_and_tcp_fuzz() {
    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge binds localhost 127.0.0.1");

    // 1. Unit-level adversarial JSON-RPC inputs (must never throw or crash).
    const std::vector<std::string> adversarial_lines = {
        "",
        "   ",
        "{",
        "[]",
        "12345",
        "\"raw string\"",
        "{\"jsonrpc\":\"1.0\",\"id\":1,\"method\":\"ping\"}",
        "{\"jsonrpc\":\"2.0\",\"id\":true,\"method\":\"ping\"}",
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":99}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"does_not_exist\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"ping\",\"params\":[]}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"subscribe_telemetry\",\"params\":{\"interval_frames\":0}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"subscribe_telemetry\",\"params\":{\"interval_frames\":999999}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_r\":\"bad\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"spawn_point_light\",\"params\":{\"radius\":-10.0}}",
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"trigger_particle_burst\",\"params\":{\"count\":99999}}",
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_shader_preset\",\"params\":{\"preset\":\"custom_external\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"trigger_boss_moment\",\"params\":{\"archetype\":\"invalid_boss\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"reload_mod_pack\",\"params\":{\"path\":42}}",
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"reload_mod_pack\",\"params\":{\"unknown\":true}}"
    };

    for (const std::string& bad : adversarial_lines) {
        const std::string resp = bridge.process_json_rpc_line(bad);
        check(!resp.empty() && resp.find("\"error\"") != std::string::npos,
            "adversarial JSON-RPC input cleanly returns JSON-RPC error object");
    }

    // Verify Original lockout (-32001) holds under repeated mutation floods.
    for (int i = 0; i < 100; ++i) {
        const std::string locked = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":100,\"method\":\"trigger_boss_moment\","
            "\"params\":{\"archetype\":\"overdrive_aura\"}}");
        check(locked.find("-32001") != std::string::npos,
            "Original lockout -32001 holds under repeated RPC load");
    }
    check(bridge.drain_commands().empty(), "locked flood enqueues zero commands");

    // 2. TCP fragmented chunks + oversized >64 KiB line disconnect test.
#ifdef _WIN32
    WSADATA wsa{};
    check(WSAStartup(MAKEWORD(2, 2), &wsa) == 0, "WSAStartup ok");
    SOCKET sock1 = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock1 != INVALID_SOCKET, "sock1 created");
#else
    int sock1 = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock1 >= 0, "sock1 created");
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(bridge.bound_port());
    check(::connect(sock1, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0,
        "sock1 connected");
    bridge.poll();
    check(bridge.connected_client_count() == 1u, "bridge accepted sock1");

    // Send a valid ping split across 3 fragmented TCP chunks.
    const char* part1 = "{\"jsonrpc\":\"2.0\",";
    const char* part2 = "\"id\":42,\"method\":";
    const char* part3 = "\"ping\",\"params\":{}}\n";
    ::send(sock1, part1, static_cast<int>(std::strlen(part1)), 0);
    bridge.poll();
    ::send(sock1, part2, static_cast<int>(std::strlen(part2)), 0);
    bridge.poll();
    ::send(sock1, part3, static_cast<int>(std::strlen(part3)), 0);

    std::string recv_acc;
    char rbuf[512];
    for (int i = 0; i < 60 && recv_acc.find('\n') == std::string::npos; ++i) {
        bridge.poll();
#ifdef _WIN32
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(sock1, &rfds);
        timeval tv{0, 5000};
        if (::select(0, &rfds, nullptr, nullptr, &tv) > 0) {
            const int n = ::recv(sock1, rbuf, sizeof(rbuf), 0);
            if (n > 0) {
                recv_acc.append(rbuf, static_cast<std::size_t>(n));
            }
        }
#else
        const ssize_t n = ::recv(sock1, rbuf, sizeof(rbuf), MSG_DONTWAIT);
        if (n > 0) {
            recv_acc.append(rbuf, static_cast<std::size_t>(n));
        }
#endif
    }
    check(recv_acc.find("\"id\":42") != std::string::npos &&
          recv_acc.find("\"pong\":true") != std::string::npos,
        "fragmented TCP JSON-RPC request reassembled and answered");

    // Send an oversized (> kMaxSupervisoryLineBytes) line without newline -> bridge drops client safely.
    const std::string huge(kMaxSupervisoryLineBytes + 1024u, 'A');
    std::size_t sent_total = 0u;
    while (sent_total < huge.size()) {
        const int chunk = static_cast<int>(std::min<std::size_t>(huge.size() - sent_total, 4096u));
        const auto s = ::send(sock1, huge.data() + sent_total, chunk, 0);
        if (s <= 0) {
            break;
        }
        sent_total += static_cast<std::size_t>(s);
        bridge.poll();
    }
    for (int i = 0; i < 20 && bridge.connected_client_count() > 0u; ++i) {
        bridge.poll();
    }
    check(bridge.connected_client_count() == 0u,
        "oversized >64 KiB line triggers bounded disconnect without memory leak");

#ifdef _WIN32
    closesocket(sock1);
    WSACleanup();
#else
    ::close(sock1);
#endif
    bridge.stop();

    // 3. Rebirth-mode adversarial parameter fuzzing, rapid shader switching & rollback, and round-trip preservation.
    SupervisoryBridge reb_bridge(0u, false);
    check(reb_bridge.start(), "Rebirth bridge starts for adversarial fuzz hardening");
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    reb_bridge.set_presentation_ecs(ecs.get());
    reb_bridge.set_boss_event_dispatcher(dispatcher.get());
    reb_bridge.set_replay_fx_recorder(rec.get());

    std::filesystem::path showcase_dir;
    for (const auto& cand : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_dir = cand;
            break;
        }
    }
    check(!showcase_dir.empty(), "showcase pack located for shader catalog fuzz");
    HotReloadWatcher watcher;
    std::string watch_err;
    check(watcher.attach(showcase_dir, watch_err, 0u, false), "watcher attaches showcase for fuzz");
    reb_bridge.set_hot_reload_watcher(&watcher);

    check(reb_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"list_mod_shaders\",\"params\":{}}")
              .find("\"night_stadium_bloom\"") != std::string::npos,
        "fuzz: list_mod_shaders discovers showcase shader");

    // Apply valid baseline state, then bombard with malformed/out-of-range RPCs.
    ecs->point_lights().upsert(kBallEntityId, PointLight2D{0.0f, 0.0f, 32.0f, 1.0f, 1.0f, 1.0f, 1.0f, true});
    ecs->update_peak_counters();
    ReplayFxObserveInputs rx{};
    rx.step_sequence = 12u;
    rx.weather_kind_id = 6u;
    rx.boss_moment_triggered = true;
    rx.boss_archetype_id = 6u;
    check(rec->record_if_triggered(rx, true), "seed replay FX keyframe before fuzz");

    const std::string esc_glsl =
        "\"#version 330 core\\nin vec2 vTexCoord;\\nout vec4 FragColor;\\n"
        "uniform sampler2D uTexture;\\nvoid main() { FragColor = texture(uTexture, vTexCoord); }\\n\"";
    check(reb_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_custom_shader\",\"params\":{\"source\":" +
              esc_glsl + "}}")
              .find("\"accepted\":true") != std::string::npos,
        "fuzz: valid set_custom_shader succeeds");

    const char* bad_rebirth_rpcs[] = {
        "{bad_json",
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_render_layers\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_render_layers\",\"params\":{\"preset\":\"bad_preset\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"set_render_layers\",\"params\":{\"lights\":123}}",
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"reset_profiler_metrics\",\"params\":{\"bad\":1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"export_replay_fx_json\",\"params\":{\"bad\":1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"list_mod_shaders\",\"params\":{\"bad\":1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{\"bad\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"set_custom_shader\",\"params\":{\"source\":\"#version 330 core\\n#include <x>\\nvoid main(){}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"set_camera_override\",\"params\":{\"zoom\":9.9}}"
    };
    (void)reb_bridge.drain_commands();
    for (const char* req : bad_rebirth_rpcs) {
        const std::string err_resp = reb_bridge.process_json_rpc_line(req);
        check(err_resp.find("\"error\":") != std::string::npos,
            "adversarial Rebirth RPC returns error without crashing");
    }
    check(reb_bridge.drain_commands().empty() &&
          ecs->render_layers().all_enabled() &&
          ecs->budget_metrics().peak_lights == 1u &&
          reb_bridge.custom_shader_status().active,
        "rejected adversarial RPCs preserve active ECS, RenderLayerMask, and custom_shader state untouched");

    // Verify deterministic export_replay_fx_json + export_fx_scene_json round-trip + reset_profiler_metrics.
    const std::string rep_json = reb_bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"export_replay_fx_json\",\"params\":{}}");
    check(rep_json.find("\"keyframe_count\":1") != std::string::npos &&
          rep_json.find("night_championship") != std::string::npos,
        "fuzz: export_replay_fx_json exports deterministic keyframe JSON");
    check(reb_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":21,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "fuzz: reset_profiler_metrics accepted");
    reb_bridge.stop();
}

void test_sim_event_bus_zero_heap_allocations_10000_frames() {
    auto bus = std::make_unique<SimPresentationEventBus>();
    auto state_kick = std::make_unique<MatchRuntimeState>();
    auto state_shot = std::make_unique<MatchRuntimeState>();
    auto state_goal = std::make_unique<MatchRuntimeState>();
    MatchStepResult step{};

    state_kick->session.phase = FieldSessionPhase::field;
    state_kick->pass_stage = MatchPassStage::flight_ready;
    state_kick->pass_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(140u * 256u),
        static_cast<std::uint16_t>(120u * 256u),
        static_cast<std::uint16_t>(static_cast<std::int16_t>(2 * 256)),
        0u, 0u, 0u};

    state_shot->session.phase = FieldSessionPhase::shot_flight_pending;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(200u);
    state_shot->session.special_move_context = sm;

    state_goal->session.phase = FieldSessionPhase::goal_celebration_pending;
    state_goal->session.score = MatchScoreContext{1u, 0u, 0u};

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    std::size_t total_observed = 0u;
    for (std::uint64_t frame = 1u; frame <= 10000u; ++frame) {
        const std::uint64_t mod = frame % 3u;
        MatchRuntimeState* active =
            mod == 0u ? state_kick.get() : (mod == 1u ? state_shot.get() : state_goal.get());
        active->last_sequence = frame;
        total_observed += bus->observe_step(*active, step, true);
    }
    const SimPresentationEventSummary summary = bus->summary();

    g_track_thread_heap_allocs = false;
    const std::size_t heap_allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

    check(heap_allocs == 0u,
        "SimPresentationEventBus performs strictly 0 heap allocations over 10,000 event frames");
    check(total_observed == 10000u && summary.total_emitted == 10000u &&
          summary.recent_count == kSimRecentSummaryCapacity,
        "SimPresentationEventBus processes all 10,000 event transitions into bounded ring buffer");
}

void test_combined_10000_frame_multi_system_stress_and_gpu() {
    std::filesystem::path showcase_dir;
    const std::filesystem::path candidates[] = {
        std::filesystem::path("examples") / "rebirth_showcase_kit",
        std::filesystem::path("..") / "examples" / "rebirth_showcase_kit",
        std::filesystem::path("..") / ".." / "examples" / "rebirth_showcase_kit",
        std::filesystem::path("..") / ".." / ".." / "examples" / "rebirth_showcase_kit"
    };
    std::error_code ec;
    for (const auto& cand : candidates) {
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_dir = cand;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for combined benchmark");

    auto watcher = std::make_unique<HotReloadWatcher>();
    std::string watch_err;
    check(watcher->attach(showcase_dir, watch_err, 0u, false),
        "HotReloadWatcher attaches examples/rebirth_showcase_kit cleanly");
    const auto showcase_snap = watcher->active_snapshot();
    check(showcase_snap != nullptr && showcase_snap->custom_glsl_source.has_value() &&
          showcase_snap->custom_glsl_relative_path == "shaders/night_stadium_bloom.glsl" &&
          showcase_snap->has_boss_events && showcase_snap->boss_event_rule_count == 8u &&
          showcase_snap->lighting_schedule.enabled && showcase_snap->lighting_schedule.count == 4u &&
          showcase_snap->particle_emitters.count == 2u &&
          showcase_snap->pitch_zones.count == 2u,
        "showcase kit supplies sandboxed night_stadium_bloom.glsl, 8 boss_events.json rules, 4 lighting_schedule keyframes, 2 particle_emitters, and 2 pitch_zones");

    auto scratch = std::make_unique<FrameScratchArena>(128u * 1024u);
    auto persistent = std::make_unique<MatchPersistentArena>(256u * 1024u);
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->set_lighting_schedule(showcase_snap->lighting_schedule, true);
    ecs->set_particle_emitter_profiles(showcase_snap->particle_emitters, true);
    auto bus = std::make_unique<SimPresentationEventBus>();
    auto replay_fx = std::make_unique<MatchReplayFxRecorder>();
    auto boss_dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    check(boss_dispatcher->set_rules(
              showcase_snap->boss_event_rules.data(), showcase_snap->boss_event_rule_count) == 8u,
        "benchmark loads all 8 boss_events.json rules cleanly");
    boss_dispatcher->set_emitter_profiles(showcase_snap->particle_emitters);
    boss_dispatcher->set_pitch_zones(showcase_snap->pitch_zones);

    // Exercise live export_fx_scene_json -> import_fx_scene_json round-trip before steady loop.
    {
        SupervisoryBridge roundtrip_bridge(0u, false);
        check(roundtrip_bridge.start(), "roundtrip bridge starts for benchmark invariant");
        roundtrip_bridge.set_presentation_ecs(ecs.get());
        roundtrip_bridge.set_boss_event_dispatcher(boss_dispatcher.get());
        const std::string exp_rpc = roundtrip_bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}");
        const ClassicJsonParseResult exp_parsed = parse_classic_json(exp_rpc);
        const ClassicJsonValue* exp_res = exp_parsed.ok ? exp_parsed.root.find("result") : nullptr;
        const ClassicJsonValue* exp_json = exp_res != nullptr ? exp_res->find("json") : nullptr;
        check(exp_json != nullptr && exp_json->type == ClassicJsonType::string,
            "benchmark export_fx_scene_json extracts valid showcase pack JSON");

        std::string esc_json = "\"";
        for (const char ch : exp_json->string_value) {
            if (ch == '\"') esc_json += "\\\"";
            else if (ch == '\\') esc_json += "\\\\";
            else if (ch == '\n') esc_json += "\\n";
            else esc_json.push_back(ch);
        }
        esc_json.push_back('\"');

        const std::string imp_rpc = roundtrip_bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" + esc_json + "}}");
        check(imp_rpc.find("\"accepted\":true") != std::string::npos,
            "benchmark import_fx_scene_json accepts round-tripped showcase pack");
        SoftwareRenderBackend rt_sw;
        ClassicShaderPreset rt_shader{};
        const auto rt_cmds = roundtrip_bridge.drain_commands();
        check(rt_cmds.size() == 1u &&
              apply_supervisory_command(rt_cmds[0], *ecs, &rt_sw, rt_shader, false, boss_dispatcher.get()) &&
              boss_dispatcher->rule_count() == 8u &&
              boss_dispatcher->pitch_zones().count == 2u,
            "round-tripped import_fx_scene_json restores all 8 showcase rules and 2 pitch zones");
        roundtrip_bridge.stop();
    }

    auto state_kick = std::make_unique<MatchRuntimeState>();
    auto state_shot = std::make_unique<MatchRuntimeState>();
    auto state_goal = std::make_unique<MatchRuntimeState>();
    MatchStepResult step{};

    state_kick->session.phase = FieldSessionPhase::field;
    state_kick->pass_stage = MatchPassStage::flight_ready;
    state_kick->pass_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(140u * 256u),
        static_cast<std::uint16_t>(120u * 256u),
        static_cast<std::uint16_t>(static_cast<std::int16_t>(3 * 256)),
        0u, 0u, 0u};

    state_shot->session.phase = FieldSessionPhase::shot_flight_pending;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    state_shot->session.special_move_context = sm;

    state_goal->session.phase = FieldSessionPhase::goal_celebration_pending;
    state_goal->session.score = MatchScoreContext{1u, 0u, 0u};

    // Warm up weather + static stadium SpotLight2D slots + all 4 SimEvent spotlight slots +
    // player-attached spotlight/aura followers so ECS hash maps are completely steady-state prior to the 10k loop.
    SpotLight2D attached_spot{};
    attached_spot.range = 96.0f;
    attached_spot.intensity = 1.1f;
    attached_spot.attached_player_id = 9u;
    ecs->spot_lights().upsert(kDynamicFxEntityBase + 50u, attached_spot);

    BossMomentAura attached_aura{};
    attached_aura.active = true;
    attached_aura.actor_id = 10u;
    attached_aura.intensity = 1.0f;
    attached_aura.attached_player_id = 10u;
    ecs->boss_auras().upsert(kDynamicFxEntityBase + 51u, attached_aura);

    check(ecs->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true),
        "night_championship weather initializes cleanly");
    for (std::uint64_t warm = 1u; warm <= 6u; ++warm) {
        state_shot->last_sequence = warm;
        const std::size_t shot_ev = bus->observe_step(*state_shot, step, true);
        ecs->sync_from_simulation(*state_shot, step.events, 1.0f / 60.0f, true);
        ecs->apply_sim_presentation_events(bus->last_step_events_data(), shot_ev, true);
        (void)boss_dispatcher->evaluate_events(
            bus->last_step_events_data(), shot_ev, 0u, *ecs, kBallEntityId, true);
        state_kick->last_sequence = warm + 10u;
        const std::size_t kick_ev = bus->observe_step(*state_kick, step, true);
        ecs->sync_from_simulation(*state_kick, step.events, 1.0f / 60.0f, true);
        (void)boss_dispatcher->evaluate_events(
            bus->last_step_events_data(), kick_ev, 0u, *ecs, kBallEntityId, true);
    }

    // Also reserve transient point light / spotlight / pitch zone / cut-in entities with warmup.
    state_goal->last_sequence = 20u;
    state_goal->session.current.clock.remaining = 18u;
    state_goal->session.score = MatchScoreContext{2u, 2u, 0u};
    state_goal->session.current.field.ball_owner = 9u;
    state_goal->session.current.field.roster[9].level = 12u;
    state_goal->session.current.field.roster[9].stamina = 70u;
    const std::size_t goal_ev = bus->observe_step(*state_goal, step, true);
    ecs->sync_from_simulation(*state_goal, step.events, 1.0f / 60.0f, true);
    ecs->apply_sim_presentation_events(bus->last_step_events_data(), goal_ev, true);
    (void)boss_dispatcher->evaluate_events(
        bus->last_step_events_data(), goal_ev, 0u, *ecs, kBallEntityId, true);
    (void)boss_dispatcher->evaluate_pitch_zones(210u, 120u, 9u, *ecs, kBallEntityId, true);
    (void)boss_dispatcher->evaluate_pitch_zones(128u, 120u, 0u, *ecs, kBallEntityId, true);
    (void)boss_dispatcher->evaluate_pitch_zones(40u, 40u, 0u, *ecs, kBallEntityId, true);
    (void)ecs->trigger_audio_cutin_pulse(0.85f, SimTeamSide::home, 140.0f, 110.0f, true);
    (void)ecs->apply_weather_effect(StadiumWeatherKind::stadium_snow, 1.0f, true);
    boss_dispatcher->reset();

    // Clear active particles & rings back to 0 count (preserving pre-reserved heap buffers)
    // so steady-state frame measurements track cleanly across 10,000 frames.
    ecs->particles().clear();
    ecs->shockwave_rings().clear();

    // Run 10,000 consecutive steady-state frames: MemoryArena + SimPresentationEventBus +
    // PresentationEcsWorld + MatchTension + AudioCutinPulse + WeatherCrossFade +
    // PitchTriggerZone + SpotLight2D + ShockwaveRing + RenderCommandList + ArenaBudgetSnapshot.
    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    std::size_t total_commands = 0u;
    for (std::uint64_t frame = 1u; frame <= 10000u; ++frame) {
        scratch->begin_frame();
        if (frame % 1000u == 0u) {
            const StadiumWeatherKind next_w = ((frame / 1000u) % 2u == 0u)
                ? StadiumWeatherKind::stadium_snow
                : StadiumWeatherKind::golden_overdrive;
            (void)ecs->apply_weather_effect(next_w, 1.0f, true);
        }
        if (frame % 30u == 0u) {
            (void)ecs->trigger_audio_cutin_pulse(0.75f, SimTeamSide::home, 140.0f, 110.0f, true);
        }
        if (frame % 250u == 0u) {
            RenderLayerMask toggled{};
            const bool odd_toggle = ((frame / 250u) % 2u) != 0u;
            toggled.weather = !odd_toggle;
            toggled.custom_shader = !odd_toggle;
            ecs->set_render_layers(toggled, true);
        }

        const std::uint64_t mod = frame % 3u;
        MatchRuntimeState* active =
            mod == 0u ? state_kick.get() : (mod == 1u ? state_shot.get() : state_goal.get());
        active->last_sequence = 100u + frame;
        active->session.current.field.motion[8].x =
            static_cast<std::uint16_t>((80u + (frame % 90u)) * 256u);
        active->session.current.field.motion[9].y =
            static_cast<std::uint16_t>((60u + (frame % 80u)) * 256u);

        const std::size_t ev_cnt = bus->observe_step(*active, step, true);
        ecs->sync_from_simulation(*active, step.events, 1.0f / 60.0f, true);
        if (ev_cnt > 0u) {
            ecs->apply_sim_presentation_events(bus->last_step_events_data(), ev_cnt, true);
        }
        const std::size_t rule_hits = boss_dispatcher->evaluate_events(
            bus->last_step_events_data(), ev_cnt, 0u, *ecs, kBallEntityId, true);
        const std::size_t zone_hits = boss_dispatcher->evaluate_pitch_zones(
            static_cast<std::uint8_t>((frame % 180u) + 40u),
            120u,
            9u,
            *ecs,
            kBallEntityId,
            true);
        const std::size_t boss_hits = rule_hits + zone_hits;

        bool has_major = false;
        for (std::size_t ei = 0u; ei < ev_cnt; ++ei) {
            if (is_major_sim_presentation_event(bus->last_step_event_at(ei).kind)) {
                has_major = true;
                break;
            }
        }
        ReplayFxObserveInputs fx_in{};
        fx_in.step_sequence = active->last_sequence;
        fx_in.period_progress_pct = static_cast<float>(frame % 100u);
        fx_in.weather_kind_id = static_cast<std::uint8_t>(ecs->weather_state().kind);
        fx_in.boss_moment_triggered = (boss_hits > 0u);
        fx_in.boss_archetype_id =
            (boss_hits > 0u)
                ? static_cast<std::uint8_t>(boss_dispatcher->telemetry().last_triggered_archetype)
                : kReplayFxBossArchetypeNone;
        fx_in.custom_glsl_active = true;
        fx_in.custom_glsl_revision = 1u;
        fx_in.has_major_sim_event = has_major;
        fx_in.wind_x = ecs->weather_state().wind_x;
        fx_in.camera_trauma = ecs->active_camera_impulse().trauma;
        if (const auto btx = ecs->transforms().read(kBallEntityId)) {
            fx_in.ball_x = btx->x;
            fx_in.ball_y = btx->y;
        }
        (void)replay_fx->record_if_triggered(fx_in, true);

        RenderCommandList cmds(*scratch);
        populate_render_commands(*ecs, cmds, 256, 240);
        total_commands += cmds.command_count();

        scratch->end_frame();
        const ArenaBudgetSnapshot budget = make_arena_budget_snapshot(*scratch, *persistent, 0u);
        if (budget.overflow_count != 0u) {
            g_track_thread_heap_allocs = false;
            throw std::runtime_error("Unexpected arena overflow during 10,000-frame multi-system benchmark");
        }
    }

    g_track_thread_heap_allocs = false;
    const std::size_t steady_allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
    if (steady_allocs != 0u) {
        throw std::runtime_error(
            "10,000 steady-state multi-system + BossEventRuleDispatcher frames performed heap allocations: " +
            std::to_string(steady_allocs));
    }
    ++g_checks;
    check(boss_dispatcher->triggers_fired() >= 500u &&
          replay_fx->keyframe_count() == kReplayFxKeyframeCapacity &&
          replay_fx->total_recorded() >= 1000u,
        "BossEventRuleDispatcher and MatchReplayFxRecorder capture 10,000 combined frames deterministically");
    check(total_commands > 200000u &&
          ecs->budget_metrics().particle_capacity >= kMaxActivePresentationParticles &&
          ecs->budget_metrics().peak_lights > 0u &&
          ecs->budget_metrics().peak_particles > 0u &&
          ecs->budget_metrics().peak_shockwaves > 0u &&
          ecs->budget_metrics().peak_auras > 0u &&
          ecs->budget_metrics().total_events_dispatched > 0u,
        "10,000 multi-system frames emit full render command streams with non-zero ECS peak counters");

    // Periodic clean HotReloadWatcher poll against showcase kit + real OpenGL 3.3 Core verification.
    const HotReloadResult hr_clean = watcher->poll(500u, false, false);
    check(hr_clean.ok && !hr_clean.reloaded && !hr_clean.rolled_back,
        "HotReloadWatcher clean poll on examples/rebirth_showcase_kit stays healthy");

#ifdef _WIN32
    HMODULE user32 = LoadLibraryA("user32.dll");
    HMODULE gdi32 = LoadLibraryA("gdi32.dll");
    HMODULE ogl = LoadLibraryA("opengl32.dll");
    if (user32 != nullptr && gdi32 != nullptr && ogl != nullptr) {
        using RegisterClassExAFn = ATOM(WINAPI*)(const WNDCLASSEXA*);
        using UnregisterClassAFn = BOOL(WINAPI*)(LPCSTR, HINSTANCE);
        using CreateWindowExAFn = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
        using DestroyWindowFn = BOOL(WINAPI*)(HWND);
        using GetDCFn = HDC(WINAPI*)(HWND);
        using ReleaseDCFn = int(WINAPI*)(HWND, HDC);
        using DefWindowProcAFn = LRESULT(WINAPI*)(HWND, UINT, WPARAM, LPARAM);
        using ChoosePixelFormatFn = int(WINAPI*)(HDC, const PIXELFORMATDESCRIPTOR*);
        using SetPixelFormatFn = BOOL(WINAPI*)(HDC, int, const PIXELFORMATDESCRIPTOR*);
        using WglCreateContextFn = HGLRC(WINAPI*)(HDC);
        using WglDeleteContextFn = BOOL(WINAPI*)(HGLRC);
        using WglMakeCurrentFn = BOOL(WINAPI*)(HDC, HGLRC);
        using WglGetProcAddressFn = PROC(WINAPI*)(LPCSTR);
        using WglCreateContextAttribsArbFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

        auto p_RegisterClassExA = reinterpret_cast<RegisterClassExAFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "RegisterClassExA")));
        auto p_UnregisterClassA = reinterpret_cast<UnregisterClassAFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "UnregisterClassA")));
        auto p_CreateWindowExA = reinterpret_cast<CreateWindowExAFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "CreateWindowExA")));
        auto p_DestroyWindow = reinterpret_cast<DestroyWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "DestroyWindow")));
        auto p_GetDC = reinterpret_cast<GetDCFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetDC")));
        auto p_ReleaseDC = reinterpret_cast<ReleaseDCFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "ReleaseDC")));
        auto p_DefWindowProcA = reinterpret_cast<DefWindowProcAFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "DefWindowProcA")));
        auto p_ChoosePixelFormat = reinterpret_cast<ChoosePixelFormatFn>(
            reinterpret_cast<void*>(GetProcAddress(gdi32, "ChoosePixelFormat")));
        auto p_SetPixelFormat = reinterpret_cast<SetPixelFormatFn>(
            reinterpret_cast<void*>(GetProcAddress(gdi32, "SetPixelFormat")));
        auto p_wglCreateContext = reinterpret_cast<WglCreateContextFn>(
            reinterpret_cast<void*>(GetProcAddress(ogl, "wglCreateContext")));
        auto p_wglDeleteContext = reinterpret_cast<WglDeleteContextFn>(
            reinterpret_cast<void*>(GetProcAddress(ogl, "wglDeleteContext")));
        auto p_wglMakeCurrent = reinterpret_cast<WglMakeCurrentFn>(
            reinterpret_cast<void*>(GetProcAddress(ogl, "wglMakeCurrent")));
        auto p_wglGetProcAddress = reinterpret_cast<WglGetProcAddressFn>(
            reinterpret_cast<void*>(GetProcAddress(ogl, "wglGetProcAddress")));

        if (p_RegisterClassExA && p_UnregisterClassA && p_CreateWindowExA &&
            p_DestroyWindow && p_GetDC && p_ReleaseDC && p_DefWindowProcA &&
            p_ChoosePixelFormat && p_SetPixelFormat && p_wglCreateContext &&
            p_wglDeleteContext && p_wglMakeCurrent && p_wglGetProcAddress) {
            WNDCLASSEXA wc{};
            wc.cbSize = sizeof(wc);
            wc.style = CS_OWNDC;
            wc.lpfnWndProc = p_DefWindowProcA;
            wc.hInstance = GetModuleHandleA(nullptr);
            wc.lpszClassName = "CaptainBenchGl33Class";
            p_RegisterClassExA(&wc);
            HWND hwnd = p_CreateWindowExA(
                0, wc.lpszClassName, "BenchGL33", WS_OVERLAPPEDWINDOW,
                0, 0, 128, 128, nullptr, nullptr, wc.hInstance, nullptr);
            if (hwnd != nullptr) {
                HDC hdc = p_GetDC(hwnd);
                PIXELFORMATDESCRIPTOR pfd{};
                pfd.nSize = sizeof(pfd);
                pfd.nVersion = 1;
                pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
                pfd.iPixelType = PFD_TYPE_RGBA;
                pfd.cColorBits = 32;
                pfd.cDepthBits = 24;
                pfd.iLayerType = PFD_MAIN_PLANE;
                const int pf = p_ChoosePixelFormat(hdc, &pfd);
                HGLRC legacy = (pf != 0 && p_SetPixelFormat(hdc, pf, &pfd)) ? p_wglCreateContext(hdc) : nullptr;
                HGLRC core = nullptr;
                if (legacy != nullptr && p_wglMakeCurrent(hdc, legacy)) {
                    auto p_wglCreateContextAttribsARB = reinterpret_cast<WglCreateContextAttribsArbFn>(
                        reinterpret_cast<void*>(p_wglGetProcAddress("wglCreateContextAttribsARB")));
                    if (p_wglCreateContextAttribsARB != nullptr) {
                        const int attribs[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};
                        core = p_wglCreateContextAttribsARB(hdc, nullptr, attribs);
                    }
                }
                if (core != nullptr && p_wglMakeCurrent(hdc, core)) {
                    if (legacy != nullptr) p_wglDeleteContext(legacy);
                    auto gpu = std::make_unique<OpenGl33RenderBackend>();
                    check(!gpu->is_using_software_fallback() && gpu->capabilities().hardware_accelerated,
                        "benchmark verified real OpenGL 3.3 Core context active");
                    check(gpu->initialize(128, 128, ClassicPixelFormat::rgba8888),
                        "benchmark GL 3.3 backend initializes cleanly");
                    std::string gl_err;
                    check(gpu->set_custom_fragment_shader(*showcase_snap->custom_glsl_source, gl_err) &&
                          gpu->has_custom_fragment_shader(),
                        "benchmark GL 3.3 backend compiles night_stadium_bloom.glsl");

                    for (int gf = 0; gf < 16; ++gf) {
                        scratch->begin_frame();
                        RenderCommandList gcmds(*scratch);
                        populate_render_commands(*ecs, gcmds, 128, 128);
                        check(gpu->execute(gcmds) && gpu->last_gl_error() == 0u,
                            "benchmark GPU execute succeeds with night_stadium_bloom + SpotLight2D + glGetError() == 0");
                        scratch->end_frame();
                    }
                    std::cout << "[GPU_GL33_PASS] benchmark 10k steady + "
                              << gpu->capabilities().diagnostic << "\n";
                    p_wglMakeCurrent(nullptr, nullptr);
                    p_wglDeleteContext(core);
                } else {
                    if (core != nullptr) p_wglDeleteContext(core);
                    p_wglMakeCurrent(nullptr, nullptr);
                    if (legacy != nullptr) p_wglDeleteContext(legacy);
                }
                p_ReleaseDC(hwnd, hdc);
                p_DestroyWindow(hwnd);
            }
            p_UnregisterClassA(wc.lpszClassName, wc.hInstance);
        }
    }
#endif
}

void test_sprint4_architecture_invariants_and_original_lockout() {
    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = true;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);
    check(rt->initialize(cfg), "runtime initializes for Sprint 4 Original lockout invariant");

    // 1. All 13 read-only introspection RPCs remain permitted when original_rules_locked == true.
    const char* readonly_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_telemetry\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_event_trace\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"get_foundation_manifest\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"inspect_ecs_entities\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"get_active_shader_uniforms\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"list_emitter_profiles\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"list_pitch_zones\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"export_fx_scene_json\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":30,\"method\":\"export_replay_fx_json\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":31,\"method\":\"list_mod_shaders\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":33,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"
    };
    for (const char* req : readonly_rpcs) {
        const std::string resp = rt->supervisory_bridge()->process_json_rpc_line(req);
        check(resp.find("\"result\":") != std::string::npos &&
              resp.find("\"error\":") == std::string::npos,
            "all 13 read-only introspection RPCs succeed in Classic Original mode");
    }

    // 2. All 20 Rebirth presentation mutation RPCs return -32001 when original_rules_locked == true.
    const char* mutation_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_environment_lighting\",\"params\":{\"flash_alpha\":0.5}}",
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"spawn_point_light\",\"params\":{\"x\":100,\"y\":100}}",
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"clear_point_lights\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"spawn_spot_light\",\"params\":{\"x\":100,\"y\":100}}",
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"clear_spot_lights\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"trigger_weather\",\"params\":{\"weather\":\"stadium_snow\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"trigger_particle_burst\",\"params\":{\"x\":100,\"y\":100,\"count\":8}}",
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"trigger_particle_emitter\",\"params\":{\"emitter_id\":\"gold_spark_burst\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":19,\"method\":\"set_shader_preset\",\"params\":{\"preset\":\"crt_scanlines\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"set_custom_shader\",\"params\":{\"source\":\"#version 330 core\\nvoid main(){}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":21,\"method\":\"clear_custom_shader\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":22,\"method\":\"trigger_boss_moment\",\"params\":{\"archetype\":\"overdrive_aura\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":23,\"method\":\"set_camera_override\",\"params\":{\"zoom\":1.2}}",
        "{\"jsonrpc\":\"2.0\",\"id\":24,\"method\":\"clear_camera_override\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":25,\"method\":\"reset_fx_scene\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":26,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"box\",\"min_x\":196,\"max_x\":248,\"min_y\":64,\"max_y\":176,\"archetype\":\"floodlight_surge\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":27,\"method\":\"clear_pitch_zones\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":28,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[]}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":29,\"method\":\"set_render_layers\",\"params\":{\"lights\":false}}",
        "{\"jsonrpc\":\"2.0\",\"id\":32,\"method\":\"reset_profiler_metrics\",\"params\":{}}"
    };
    for (const char* req : mutation_rpcs) {
        const std::string resp = rt->supervisory_bridge()->process_json_rpc_line(req);
        check(resp.find("-32001") != std::string::npos,
            "every Rebirth mutation RPC locks out cleanly with -32001 in Classic Original mode");
    }

    // 3. Stepping dramatic goal celebration + ball inside pitch center in Original emits 0 FX, 0 sim events, 0 triggers, 0 pulse.
    agy::PitchTriggerZone center_zone{};
    std::memcpy(center_zone.id.data(), "orig_center", 12u);
    center_zone.min_x = 0u;
    center_zone.max_x = 255u;
    center_zone.min_y = 0u;
    center_zone.max_y = 255u;
    center_zone.archetype = agy::BossMomentArchetype::overdrive_aura;
    check(rt->boss_event_dispatcher().upsert_pitch_zone(center_zone), "seed Original bypass zone");
    auto state = std::make_unique<MatchRuntimeState>();
    state->last_sequence = 77u;
    state->session.phase = FieldSessionPhase::goal_celebration_pending;
    state->session.current.field.ball_x = 128u;
    state->session.current.field.ball_y = 120u;
    state->session.current.field.ball_owner = 9u;
    state->session.score = MatchScoreContext{1u, 0u, 0u};
    auto step = std::make_unique<MatchStepResult>();
    rt->consume_match_step(*state, *step, nullptr, true, 1.0f / 60.0f, true);
    check(!rt->trigger_audio_cutin_pulse(1.0f, SimTeamSide::home, 128.0f, 120.0f),
        "trigger_audio_cutin_pulse is strictly bypassed in Classic Original mode");
    const EnvironmentLightingState orig_env = rt->ecs().active_environment_lighting();
    check(rt->sim_event_bus().summary().total_emitted == 0u &&
          rt->boss_event_dispatcher().telemetry().triggers_fired == 0u &&
          rt->replay_fx_recorder().total_recorded() == 0u &&
          rt->ecs().particles().size() == 0u &&
          rt->ecs().spot_lights().size() == 0u &&
          rt->ecs().point_lights().size() == 0u &&
          rt->ecs().boss_auras().size() == 0u &&
          rt->ecs().shockwave_rings().size() == 0u &&
          orig_env.chromatic_pulse == 0.0f &&
          orig_env.contrast_boost == 0.0f &&
          rt->camera_zoom_bias() == 1.0f &&
          rt->tension_scalar() == 1.0f &&
          rt->camera_shake_x() == 0.0f &&
          rt->camera_shake_y() == 0.0f,
        "Classic Original invariant emits zero FX, zero pulses, zero events, and neutral camera");
    rt->shutdown();
}

void test_20000_frame_deterministic_soak_and_capacity_bounds() {
    std::filesystem::path showcase_dir;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_dir = candidate;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for 20k soak");

    auto watcher = std::make_unique<HotReloadWatcher>();
    std::string watch_err;
    check(watcher->attach(showcase_dir, watch_err, 0u, false),
        "HotReloadWatcher attaches showcase pack for 20k soak");
    const auto showcase_snap = watcher->active_snapshot();
    check(showcase_snap != nullptr && showcase_snap->boss_event_rule_count == 8u,
        "20k soak sees all 8 conditional showcase rules");

    struct SoakDigest {
        std::uint64_t triggers_fired = 0u;
        std::size_t peak_lights = 0u;
        std::size_t peak_particles = 0u;
        std::size_t peak_shockwaves = 0u;
        std::size_t peak_auras = 0u;
        std::uint64_t total_events_dispatched = 0u;
        std::size_t total_commands = 0u;
        std::string replay_fx_json{};
        std::array<char, 17> final_fx_scene_digest{};
    };

    const auto run_20k_soak = [&]() -> SoakDigest {
        auto scratch = std::make_unique<FrameScratchArena>(128u * 1024u);
        auto persistent = std::make_unique<MatchPersistentArena>(256u * 1024u);
        auto ecs = std::make_unique<PresentationEcsWorld>();
        ecs->set_lighting_schedule(showcase_snap->lighting_schedule, true);
        ecs->set_particle_emitter_profiles(showcase_snap->particle_emitters, true);
        auto bus = std::make_unique<SimPresentationEventBus>();
        auto replay_fx = std::make_unique<MatchReplayFxRecorder>();
        auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
        (void)dispatcher->set_rules(
            showcase_snap->boss_event_rules.data(), showcase_snap->boss_event_rule_count);
        dispatcher->set_emitter_profiles(showcase_snap->particle_emitters);
        dispatcher->set_pitch_zones(showcase_snap->pitch_zones);

        auto st_shot = std::make_unique<MatchRuntimeState>();
        auto st_goal = std::make_unique<MatchRuntimeState>();
        auto st_field = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};

        st_shot->session.phase = FieldSessionPhase::shot_flight_pending;
        st_shot->session.current.clock.remaining = 25u;
        st_shot->session.score = MatchScoreContext{0u, 1u, 0u}; // score_diff == -1 triggers late_clutch_overdrive
        st_shot->session.current.field.ball_owner = 10u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st_shot->session.special_move_context = sm;

        st_goal->session.phase = FieldSessionPhase::goal_celebration_pending;
        st_goal->session.current.clock.remaining = 18u;
        st_goal->session.score = MatchScoreContext{1u, 1u, 0u};
        st_goal->session.current.field.ball_owner = 9u;

        st_field->session.phase = FieldSessionPhase::field;
        st_field->session.current.clock.remaining = 90u;
        st_field->session.score = MatchScoreContext{1u, 1u, 0u};
        st_field->session.current.field.ball_owner = 9u;

        // Warmup pre-reserves all SoA pools & entity hash slots across 120 cyclic frames.
        for (std::uint64_t w = 1u; w <= 120u; ++w) {
            const std::uint64_t slot = w % 3u;
            MatchRuntimeState* st =
                slot == 0u ? st_field.get() : (slot == 1u ? st_shot.get() : st_goal.get());
            st->last_sequence = w;
            const std::int32_t clk = static_cast<std::int32_t>(st->session.current.clock.remaining);
            const std::int32_t sdiff =
                static_cast<std::int32_t>(st->session.score->left_goals) -
                static_cast<std::int32_t>(st->session.score->right_goals);
            const std::size_t n = bus->observe_step(*st, step, true);
            ecs->sync_from_simulation(*st, step.events, 1.0f / 60.0f, true);
            if (n > 0u) {
                ecs->apply_sim_presentation_events(bus->last_step_events_data(), n, true);
            }
            (void)dispatcher->evaluate_events(
                bus->last_step_events_data(), n, 0u, *ecs, kBallEntityId, true, nullptr, clk, sdiff);
            (void)dispatcher->evaluate_pitch_zones(210u, 120u, 9u, *ecs, kBallEntityId, true);
            (void)dispatcher->evaluate_pitch_zones(128u, 120u, 0u, *ecs, kBallEntityId, true);
            (void)ecs->trigger_audio_cutin_pulse(0.8f, SimTeamSide::home, 150.0f, 110.0f, true);
            (void)ecs->apply_weather_effect(
                (w % 2u == 0u) ? StadiumWeatherKind::stadium_snow : StadiumWeatherKind::golden_overdrive,
                1.0f,
                true);
        }
        dispatcher->reset();
        replay_fx->reset();
        ecs->particles().clear();
        ecs->shockwave_rings().clear();
        ecs->reset_peak_counters();

        const char* kPresets[4] = {"full", "lights_only", "particles_only", "clean_fx"};
        SoakDigest digest{};
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t_soak_start = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 20000u; ++f) {
            scratch->begin_frame();
            if (f % 500u == 0u) {
                RenderLayerMask m{};
                (void)parse_render_layer_preset(kPresets[(f / 500u) % 4u], m);
                ecs->set_render_layers(m, true);
            }
            if (f % 1000u == 0u) {
                const StadiumWeatherKind wk = ((f / 1000u) % 2u == 0u)
                    ? StadiumWeatherKind::stadium_snow
                    : StadiumWeatherKind::golden_overdrive;
                (void)ecs->apply_weather_effect(wk, 1.0f, true);
            }
            if (f % 40u == 0u) {
                (void)ecs->trigger_audio_cutin_pulse(0.75f, SimTeamSide::home, 140.0f, 110.0f, true);
            }

            const std::uint64_t slot = f % 3u;
            MatchRuntimeState* cur =
                slot == 0u ? st_field.get() : (slot == 1u ? st_shot.get() : st_goal.get());
            cur->last_sequence = 1000u + f;
            const std::int32_t clk = static_cast<std::int32_t>(cur->session.current.clock.remaining);
            const std::int32_t sdiff =
                static_cast<std::int32_t>(cur->session.score->left_goals) -
                static_cast<std::int32_t>(cur->session.score->right_goals);

            const std::size_t ev_cnt = bus->observe_step(*cur, step, true);
            ecs->sync_from_simulation(*cur, step.events, 1.0f / 60.0f, true);
            if (ev_cnt > 0u) {
                ecs->apply_sim_presentation_events(bus->last_step_events_data(), ev_cnt, true);
            }
            const std::size_t rule_hits = dispatcher->evaluate_events(
                bus->last_step_events_data(), ev_cnt, 0u, *ecs, kBallEntityId, true, nullptr, clk, sdiff);
            const std::size_t zone_hits = dispatcher->evaluate_pitch_zones(
                static_cast<std::uint8_t>((f % 180u) + 40u), 120u, 9u, *ecs, kBallEntityId, true);
            ecs->add_dispatched_events(static_cast<std::uint64_t>(rule_hits + zone_hits));
            ecs->apply_lighting_schedule_progress(static_cast<float>(f % 101u), true);

            ReplayFxObserveInputs rx{};
            rx.step_sequence = cur->last_sequence;
            rx.period_progress_pct = static_cast<float>(f % 100u);
            rx.weather_kind_id = static_cast<std::uint8_t>(ecs->weather_state().kind);
            rx.boss_moment_triggered = (rule_hits + zone_hits) > 0u;
            rx.boss_archetype_id = rx.boss_moment_triggered
                ? static_cast<std::uint8_t>(dispatcher->telemetry().last_triggered_archetype)
                : kReplayFxBossArchetypeNone;
            rx.wind_x = ecs->weather_state().wind_x;
            rx.camera_trauma = ecs->active_camera_impulse().trauma;
            (void)replay_fx->record_if_triggered(rx, true);

            RenderCommandList cmds(*scratch);
            populate_render_commands(*ecs, cmds, 256, 240);
            digest.total_commands += cmds.command_count();

            scratch->end_frame();
            ArenaBudgetSnapshot ab = make_arena_budget_snapshot(*scratch, *persistent, 0u);
            const PresentationEcsEntitySummary esum =
                ecs->entity_summary("shaders/night_stadium_bloom.glsl", 0x9999ULL);
            format_fx_scene_digest_hex(esum.fx_scene_digest, ab.fx_scene_digest);
            digest.final_fx_scene_digest = ab.fx_scene_digest;
            if (ab.overflow_count != 0u || ab.scratch_peak_bytes > ab.scratch_capacity_bytes) {
                g_track_thread_heap_allocs = false;
                throw std::runtime_error("Arena budget violated during 20,000-frame soak");
            }
        }
        g_track_thread_heap_allocs = false;
        const auto t_soak_end = std::chrono::steady_clock::now();
        const std::size_t steady_allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        check(steady_allocs == 0u,
            "20,000-frame soak performs strictly 0 steady-state heap allocations");

        const PresentationEcsBudgetMetrics bm = ecs->budget_metrics();
        check(bm.particle_count <= bm.particle_capacity &&
              bm.shockwave_ring_count <= bm.shockwave_ring_capacity &&
              bm.peak_particles <= kMaxActivePresentationParticles &&
              bm.peak_shockwaves <= kMaxActiveShockwaveRings &&
              bm.peak_lights <= 32u &&
              bm.peak_auras <= 32u &&
              bm.peak_lights > 0u &&
              bm.peak_particles > 0u &&
              bm.peak_shockwaves > 0u &&
              bm.total_events_dispatched > 0u,
            "20,000-frame soak obeys strict POD pool capacity bounds");

        digest.triggers_fired = dispatcher->triggers_fired();
        digest.peak_lights = bm.peak_lights;
        digest.peak_particles = bm.peak_particles;
        digest.peak_shockwaves = bm.peak_shockwaves;
        digest.peak_auras = bm.peak_auras;
        digest.total_events_dispatched = bm.total_events_dispatched;
        const auto t_ser_start = std::chrono::steady_clock::now();
        digest.replay_fx_json = serialize_replay_fx_keyframes_json(*replay_fx);
        const auto t_ser_end = std::chrono::steady_clock::now();
        const std::uint64_t soak_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(t_soak_end - t_soak_start).count());
        const std::uint64_t ser_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(t_ser_end - t_ser_start).count());
#if defined(NDEBUG) && !defined(_DEBUG)
        constexpr std::uint64_t kMaxSoakUs = 10000000u;
        constexpr std::uint64_t kMaxSerUs = 2000000u;
#else
        constexpr std::uint64_t kMaxSoakUs = 60000000u;
        constexpr std::uint64_t kMaxSerUs = 10000000u;
#endif
        std::cout << "[BENCH_20K_REPLAY_FX] soak_us=" << soak_us
                  << " serialize_us=" << ser_us << "\n";
        check(soak_us < kMaxSoakUs && ser_us < kMaxSerUs,
            "20,000-frame soak + Replay-FX serialization completes within deterministic latency bounds");
        return digest;
    };

    const SoakDigest run1 = run_20k_soak();
    const SoakDigest run2 = run_20k_soak();
    check(run1.triggers_fired == run2.triggers_fired &&
          run1.peak_lights == run2.peak_lights &&
          run1.peak_particles == run2.peak_particles &&
          run1.peak_shockwaves == run2.peak_shockwaves &&
          run1.peak_auras == run2.peak_auras &&
          run1.total_events_dispatched == run2.total_events_dispatched &&
          run1.total_commands == run2.total_commands &&
          run1.replay_fx_json == run2.replay_fx_json &&
          run1.final_fx_scene_digest == run2.final_fx_scene_digest,
        "20,000-frame soak reproduces bit-identical triggers, peaks, commands, fx_scene_digest, and replay_fx JSON across two independent runs");
}

void test_50_cycle_original_rebirth_zero_alloc_mode_switch() {
    auto scratch = std::make_unique<FrameScratchArena>(128u * 1024u);
    auto persistent = std::make_unique<MatchPersistentArena>(512u * 1024u);
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto bus = std::make_unique<SimPresentationEventBus>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    auto replay_fx = std::make_unique<MatchReplayFxRecorder>();
    dispatcher->load_default_rebirth_rules();
    ecs->particles().reserve(kMaxActivePresentationParticles);
    ecs->shockwave_rings().reserve(kMaxActiveShockwaveRings);
    ecs->spot_lights().reserve(16u);
    ecs->point_lights().reserve(16u);
    ecs->emitters().reserve(32u);
    ecs->boss_auras().reserve(32u);

    auto st_shot = std::make_unique<MatchRuntimeState>();
    auto st_field = std::make_unique<MatchRuntimeState>();
    MatchStepResult step{};
    st_shot->session.phase = FieldSessionPhase::shot_flight_pending;
    st_shot->session.current.clock.remaining = 30u;
    st_shot->session.score = MatchScoreContext{0u, 1u, 0u};
    st_shot->session.current.field.ball_owner = 10u;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    st_shot->session.special_move_context = sm;
    st_field->session.phase = FieldSessionPhase::field;
    st_field->session.current.clock.remaining = 90u;
    st_field->session.score = MatchScoreContext{1u, 1u, 0u};

    auto run_one_cycle = [&](bool record_cycle,
                             std::array<char, 17>& out_reb_digest,
                             std::array<char, 17>& out_orig_digest,
                             ArenaBudgetSnapshot& out_reb_ab) {
        // Rebirth active phase
        (void)ecs->apply_weather_effect(StadiumWeatherKind::night_championship, 1.0f, true);
        ecs->set_render_layers(RenderLayerMask{true, true, false, true, true}, true);
        ecs->set_camera_override(1.18f, 8.0f, -4.0f, true);
        for (int f = 0; f < 10; ++f) {
            scratch->begin_frame();
            st_shot->last_sequence = static_cast<std::uint64_t>(f + 1);
            const std::size_t ev_cnt = bus->observe_step(*st_shot, step, true);
            ecs->sync_from_simulation(*st_shot, step.events, 1.0f / 60.0f, true);
            if (ev_cnt > 0u) {
                ecs->apply_sim_presentation_events(bus->last_step_events_data(), ev_cnt, true);
            }
            (void)dispatcher->evaluate_events(
                bus->last_step_events_data(), ev_cnt, 0u, *ecs, kBallEntityId, true);
            RenderCommandList cmds(*scratch);
            populate_render_commands(*ecs, cmds, 256, 240);
            scratch->end_frame();
        }
        const PresentationEcsEntitySummary reb_sum =
            ecs->entity_summary("shaders/night_stadium_bloom.glsl", 0xBEEFULL);
        if (record_cycle) {
            out_reb_ab = make_arena_budget_snapshot(*scratch, *persistent, 0u);
            format_fx_scene_digest_hex(reb_sum.fx_scene_digest, out_reb_digest);
        }

        // Clean mode reset back to Classic Original with flat SoA pools retaining pre-reserved capacities.
        ecs->point_lights().clear();
        ecs->emitters().clear();
        ecs->boss_auras().clear();
        ecs->spot_lights().clear();
        ecs->particles().clear();
        ecs->shockwave_rings().clear();
        (void)ecs->apply_weather_effect(StadiumWeatherKind::clear, 0.0f, false);
        ecs->cancel_weather_cross_fade();
        ecs->clear_camera_override();
        ecs->reset_render_layers();
        dispatcher->reset();
        bus->reset();
        replay_fx->reset();

        scratch->begin_frame();
        st_field->last_sequence = 100u;
        const std::size_t orig_ev = bus->observe_step(*st_field, step, false);
        ecs->sync_from_simulation(*st_field, step.events, 1.0f / 60.0f, false);
        const std::size_t orig_trig = dispatcher->evaluate_events(
            bus->last_step_events_data(), orig_ev, 0u, *ecs, kBallEntityId, false);
        RenderCommandList ocmds(*scratch);
        populate_render_commands(*ecs, ocmds, 256, 240);
        scratch->end_frame();
        check(orig_ev == 0u && orig_trig == 0u && ecs->particles().size() == 0u &&
              ecs->spot_lights().size() == 0u,
            "50-cycle Original lockout suppresses all Rebirth FX");
        if (record_cycle) {
            format_fx_scene_digest_hex(PresentationEcsWorld::baseline_fx_scene_digest(), out_orig_digest);
        }
    };

    // Warmup pass settles container capacities so all 50 cycles execute with 0 heap allocations.
    std::array<char, 17> warm_r{}, warm_o{};
    ArenaBudgetSnapshot warm_ab{};
    run_one_cycle(false, warm_r, warm_o, warm_ab);

    std::array<char, 17> c1_reb{}, c50_reb{}, c1_orig{}, c50_orig{};
    ArenaBudgetSnapshot c1_ab{}, c50_ab{};
    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;
    for (int cycle = 0; cycle < 50; ++cycle) {
        std::array<char, 17> cur_r{}, cur_o{};
        ArenaBudgetSnapshot cur_ab{};
        run_one_cycle(true, cur_r, cur_o, cur_ab);
        check(cur_ab.overflow_count == 0u &&
              cur_ab.scratch_peak_bytes <= cur_ab.scratch_capacity_bytes,
            "every cycle obeys scratch capacity and zero overflow");
        if (cycle == 0) {
            c1_reb = cur_r;
            c1_orig = cur_o;
            c1_ab = cur_ab;
        } else if (cycle == 49) {
            c50_reb = cur_r;
            c50_orig = cur_o;
            c50_ab = cur_ab;
        }
    }
    g_track_thread_heap_allocs = false;

    const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
    check(allocs == 0u,
        "50-cycle Original<->Rebirth mode-switch loop performs strictly 0 steady-state heap allocations");
    check(c1_reb == c50_reb && c1_orig == c50_orig && c1_reb != c1_orig &&
          c1_ab.scratch_peak_bytes == c50_ab.scratch_peak_bytes &&
          c1_ab.overflow_count == c50_ab.overflow_count,
        "Cycle #1 and Cycle #50 match bit-identically across fx_scene_digest and ArenaBudgetSnapshot");
}

void test_20000_frame_watch_tick_and_replay_fx_zero_alloc_benchmark() {
    std::filesystem::path showcase_dir;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_dir = candidate;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for watch-tick benchmark");

    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port.reset();
    auto runtime = std::make_unique<ClassicHostFoundationRuntime>();
    check(runtime->initialize(cfg), "ClassicHostFoundationRuntime initializes for watch-tick benchmark");

    std::string attach_err;
    check(runtime->attach_mod_pack(showcase_dir, attach_err, 1000u) && attach_err.empty(),
        "ClassicHostFoundationRuntime attaches showcase kit for watch-tick benchmark");
    check(runtime->boss_event_dispatcher().rule_count() == 8u,
        "watch-tick benchmark sees all 8 showcase rules");

    auto st = std::make_unique<MatchRuntimeState>();
    MatchStepResult step{};
    st->session.phase = FieldSessionPhase::shot_flight_pending;
    st->session.current.clock.remaining = 25u;
    st->session.score = MatchScoreContext{1u, 1u, 0u};
    st->session.current.field.ball_owner = 10u;
    st->session.current.field.ball_x = 212u; // inside penalty_box_surge
    st->session.current.field.ball_y = 120u;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    st->session.special_move_context = sm;

    // Warmup verifies zone-scoped showcase rule firing and settles Replay-FX & ECS buffers.
    for (std::uint64_t w = 1u; w <= 60u; ++w) {
        st->last_sequence = w;
        st->session.phase =
            (w % 2u == 0u) ? FieldSessionPhase::field : FieldSessionPhase::shot_flight_pending;
        runtime->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
    }
    const std::uint64_t warmup_rule_fires =
        runtime->boss_event_dispatcher().telemetry().total_rule_fires;
    check(warmup_rule_fires > 0u,
        "watch-tick benchmark warmup fires showcase zone-scoped rules cleanly");
    runtime->boss_event_dispatcher().reset();

    HotReloadWatcher& watcher = runtime->hot_reload_watcher();
    const std::uint64_t initial_gen = watcher.generation();

    // Steady field loop keeps step allocations deterministic across ECS, zones, and Replay-FX.
    st->session.phase = FieldSessionPhase::field;

    // Phase A: 20,000 steady frames within poll interval -> strictly 0 due polls & 0 heap allocations.
    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;
    const auto t_start = std::chrono::steady_clock::now();
    std::size_t unexpected_due = 0u;
    for (std::uint64_t f = 1u; f <= 20000u; ++f) {
        st->last_sequence = 100u + f;
        st->session.current.field.ball_x = static_cast<std::uint8_t>((f % 180u) + 40u);
        if (watcher.poll_if_due(1000u + (f % 400u), 500u, false, false, nullptr)) {
            ++unexpected_due;
        }
        runtime->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
    }
    const auto t_end = std::chrono::steady_clock::now();
    g_track_thread_heap_allocs = false;

    const std::size_t phase_a_allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
    const auto phase_a_us =
        std::chrono::duration_cast<std::chrono::microseconds>(t_end - t_start).count();
    check(unexpected_due == 0u && watcher.generation() == initial_gen && watcher.rollback_count() == 0u,
        "20k steady intra-interval frames perform 0 filesystem polls and 0 unexpected reloads");
    check(phase_a_allocs == 0u,
        "20k steady HotReloadWatcher::poll_if_due + consume_match_step performs strictly 0 heap allocations");

    // Phase B: 20,000 simulated 60Hz frames (+16ms/frame) with 500ms watch cadence -> ~640 actual polls.
    std::size_t due_polls = 0u;
    std::size_t non_due_allocs = 0u;
    for (std::uint64_t f = 1u; f <= 20000u; ++f) {
        const std::uint64_t now_ms = 1000u + f * 16u;
        const bool ran_poll = watcher.poll_if_due(now_ms, 500u, false, false, nullptr);
        if (ran_poll) {
            ++due_polls;
        } else {
            g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
            g_track_thread_heap_allocs = true;
        }
        st->last_sequence = 30000u + f;
        st->session.current.field.ball_x = static_cast<std::uint8_t>((f % 180u) + 40u);
        runtime->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
        if (!ran_poll) {
            g_track_thread_heap_allocs = false;
            non_due_allocs += g_tracked_heap_allocs.load(std::memory_order_relaxed);
        }
    }
    check(due_polls >= 600u && due_polls <= 650u &&
          watcher.generation() == initial_gen &&
          watcher.rollback_count() == 0u &&
          non_due_allocs == 0u,
        "20k 60Hz stepped watch-tick cadence runs ~640 polls with 0 unexpected reloads and 0 steady allocs");

    std::cout << "[BENCH_WATCH_TICK] 20k_steady_us=" << phase_a_us
              << " due_polls=" << due_polls
              << " phase_a_allocs=" << phase_a_allocs
              << " warmup_rule_fires=" << warmup_rule_fires
              << "\n";
}

void test_30000_frame_full_combined_zero_alloc_benchmark() {
    std::filesystem::path showcase_dir;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_dir = candidate;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for 30k combined benchmark");

    const std::filesystem::path temp_root =
        std::filesystem::temp_directory_path() /
        ("cmj_bench_30k_" + std::to_string(static_cast<unsigned long long>(
                                std::chrono::steady_clock::now().time_since_epoch().count())));
    struct TempDirCleanup {
        std::filesystem::path dir;
        ~TempDirCleanup() {
            std::error_code ec;
            std::filesystem::remove_all(dir, ec);
        }
    } cleanup{temp_root};
    std::filesystem::create_directories(temp_root);

    {
        std::ofstream mf(temp_root / "manifest.json", std::ios::binary | std::ios::trunc);
        mf << "{\"schema_version\":1,\"pack_id\":\"bench.combined.30k\",\"version\":\"1.0.0\","
              "\"title\":{\"en\":\"Bench 30k\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
              "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
              "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}";
        std::ofstream rf(temp_root / "rules.json", std::ios::binary | std::ios::trunc);
        rf << "{\"schema_version\":1,\"preset\":\"original\"}";
        std::ofstream sf(temp_root / "shader_preset.json", std::ios::binary | std::ios::trunc);
        sf << "{\"id\":\"crt_scanlines\",\"name\":\"bench_crt\",\"scanline_strength\":0.25}";
    }
    std::filesystem::copy_file(
        showcase_dir / "boss_events.json",
        temp_root / "boss_events.json",
        std::filesystem::copy_options::overwrite_existing);

    struct CombinedRunSnapshot {
        std::string manifest_json{};
        std::string summary_json{};
        std::string trace_json{};
        std::array<char, 17> digest_hex{};
        std::uint64_t rule_fires = 0u;
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
    };

    const auto run_30k_combined = [&]() -> CombinedRunSnapshot {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.hot_reload_poll_interval_ms = 250u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "30k runtime initializes");
        std::string aerr;
        check(rt->attach_mod_pack(temp_root, aerr, 1000u) && aerr.empty(),
            "30k runtime attaches combined showcase boss_events pack");
        check(rt->boss_event_dispatcher().rule_count() == 8u,
            "30k runtime loads all 8 showcase rules including penalty_box_special_flare");

        auto st = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};
        st->session.current.clock.remaining = 25u;
        st->session.score = MatchScoreContext{0u, 1u, 0u};
        st->session.current.field.ball_owner = 10u;
        st->session.current.field.ball_x = 212u; // inside penalty_box_surge
        st->session.current.field.ball_y = 120u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st->session.special_move_context = sm;

        const char* kLayerPresets[4] = {"full", "lights_only", "particles_only", "full"};
        const ParticleEmitterProfile* fountain =
            rt->boss_event_dispatcher().emitter_profiles().find_by_id("goal_fountain_gold");
        check(fountain != nullptr, "goal_fountain_gold emitter profile present for 30k combined test");

        // Warmup settles ECS pools, Replay-FX keyframes, and EventBus buffers before alloc tracking.
        for (std::uint64_t w = 1u; w <= 120u; ++w) {
            st->last_sequence = w;
            st->session.phase =
                (w % 30u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->begin_frame();
            rt->tick(1000u + (w % 150u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->ecs().spot_lights().upsert(
                kSimEventSpotLightEntityBase,
                SpotLight2D{0.0f, 0.0f, 0.25f, 0.35f, 0.30f, 120.0f, 1.25f, 1.0f, 0.88f, 0.55f, true, 10u});
            rt->ecs().spawn_particle_profile_burst(180.0f, 120.0f, *fountain, true);
            RenderLayerMask lm{};
            (void)parse_render_layer_preset(kLayerPresets[w % 4u], lm);
            rt->ecs().set_render_layers(lm, true);
            rt->end_frame(60.0);
        }

        rt->boss_event_dispatcher().reset();
        rt->ecs().particles().clear();
        rt->ecs().shockwave_rings().clear();
        rt->ecs().reset_peak_counters();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t_start = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            rt->begin_frame();
            rt->tick(1000u + (f % 200u));

            if (f % 500u == 0u) {
                RenderLayerMask lm{};
                (void)parse_render_layer_preset(kLayerPresets[(f / 500u) % 4u], lm);
                rt->ecs().set_render_layers(lm, true);
            }
            if (f % 120u == 0u) {
                rt->ecs().spot_lights().upsert(
                    kSimEventSpotLightEntityBase,
                    SpotLight2D{0.0f, 0.0f, 0.25f, 0.35f, 0.30f, 120.0f, 1.25f, 1.0f, 0.88f, 0.55f, true, 10u});
                rt->ecs().spawn_particle_profile_burst(180.0f, 120.0f, *fountain, true);
            }

            st->last_sequence = 200u + f;
            st->session.phase =
                (f % 60u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }

        const auto t_end = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        CombinedRunSnapshot out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us =
            std::chrono::duration_cast<std::chrono::microseconds>(t_end - t_start).count();
        out.digest_hex = rt->current_telemetry_snapshot().arena_telemetry.fx_scene_digest;
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        check(rt->hot_reload_watcher().generation() == 1u &&
              rt->hot_reload_watcher().rollback_count() == 0u &&
              rt->current_telemetry_snapshot().arena_telemetry.overflow_count == 0u,
            "30k combined pipeline maintains generation=1, zero rollbacks, and zero arena overflow");

        SupervisoryBridge bridge(0u, false);
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_sim_event_bus(&rt->sim_event_bus());
        out.manifest_json = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_foundation_manifest\",\"params\":{}}");
        out.summary_json = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
        out.trace_json = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_event_trace\",\"params\":{}}");
        rt->shutdown();
        return out;
    };

    const CombinedRunSnapshot r1 = run_30k_combined();
    const CombinedRunSnapshot r2 = run_30k_combined();

    check(r1.allocs == 0u && r2.allocs == 0u,
        "30k full combined pipeline (tick + consume_match_step + required_zone + ParticleEmitter + SpotLight2D + RenderLayerMask) performs strictly 0 heap allocations");
    check(r1.rule_fires > 0u && r1.rule_fires == r2.rule_fires,
        "30k combined pipeline fires required_zone/showcase rules deterministically");
    check(r1.digest_hex == r2.digest_hex &&
          r1.manifest_json == r2.manifest_json &&
          r1.summary_json == r2.summary_json &&
          r1.trace_json == r2.trace_json &&
          r1.manifest_json.find("\"pool_caps\":{") != std::string::npos &&
          r1.manifest_json.find("\"rule_count\":8") != std::string::npos &&
          r1.manifest_json.find("\"required_zone_rule_count\":1") != std::string::npos &&
          r1.manifest_json.find("\"dry_run_passed_count\":0") != std::string::npos &&
          r1.manifest_json.find("\"dry_run_rejected_count\":0") != std::string::npos &&
          r1.summary_json.find("\"fx_scene_digest\":\"") != std::string::npos &&
          r1.trace_json.find("\"rule_diagnostics\":{") != std::string::npos,
        "30k combined benchmark produces bit-identical manifest, entity summary, digest, and event trace across runs");

    std::cout << "[BENCH_30K_COMBINED] run1_us=" << r1.elapsed_us
              << " run2_us=" << r2.elapsed_us
              << " allocs=" << r1.allocs
              << " rule_fires=" << r1.rule_fires
              << " digest=" << r1.digest_hex.data()
              << "\n";
}

void test_sprint9_multi_shader_zone_switch_zero_alloc() {
    std::filesystem::path showcase_dir;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_dir = candidate;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for Sprint 9 end-to-end runtime benchmark");

    const std::filesystem::path temp_root =
        std::filesystem::temp_directory_path() /
        ("cmj_bench_s9e2e_" + std::to_string(static_cast<unsigned long long>(
                                  std::chrono::steady_clock::now().time_since_epoch().count())));
    struct Sprint9TempCleanup {
        std::filesystem::path dir;
        ~Sprint9TempCleanup() {
            std::error_code ec;
            std::filesystem::remove_all(dir, ec);
        }
    } cleanup{temp_root};
    std::filesystem::create_directories(temp_root / "shaders");
    {
        std::ofstream mf(temp_root / "manifest.json", std::ios::binary | std::ios::trunc);
        mf << "{\"schema_version\":1,\"pack_id\":\"bench.sprint9.e2e\",\"version\":\"1.0.0\","
              "\"title\":{\"en\":\"Sprint 9 E2E\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
              "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
              "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}";
        std::ofstream rf(temp_root / "rules.json", std::ios::binary | std::ios::trunc);
        rf << "{\"schema_version\":1,\"preset\":\"original\"}";
        std::ofstream sf(temp_root / "shader_preset.json", std::ios::binary | std::ios::trunc);
        sf << "{\"id\":\"crt_scanlines\",\"name\":\"s9_crt\",\"scanline_strength\":0.25}";
    }
    std::filesystem::copy_file(
        showcase_dir / "boss_events.json",
        temp_root / "boss_events.json",
        std::filesystem::copy_options::overwrite_existing);
    std::filesystem::copy_file(
        showcase_dir / "shaders" / "night_stadium_bloom.glsl",
        temp_root / "shaders" / "night_stadium_bloom.glsl",
        std::filesystem::copy_options::overwrite_existing);
    std::filesystem::copy_file(
        showcase_dir / "shaders" / "retro_scanlines_vignette.glsl",
        temp_root / "shaders" / "retro_scanlines_vignette.glsl",
        std::filesystem::copy_options::overwrite_existing);
    std::filesystem::copy_file(
        showcase_dir / "shaders" / "stadium_golden_hour.glsl",
        temp_root / "shaders" / "stadium_golden_hour.glsl",
        std::filesystem::copy_options::overwrite_existing);

    struct Sprint9BenchOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        bool dry_counts_ok = false;
        std::array<char, 17> digest_hex{};
    };

    const auto run_sprint9_runtime = [&]() -> Sprint9BenchOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.hot_reload_poll_interval_ms = 250u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 9 runtime initializes cleanly");
        std::string attach_err;
        check(rt->attach_mod_pack(temp_root, attach_err, 1000u) && attach_err.empty(),
            "Sprint 9 runtime attaches showcase boss_events and shaders cleanly");
        check(rt->boss_event_dispatcher().rule_count() == 8u,
            "Sprint 9 showcase attaches all 8 rules including penalty_box_special_flare");

        SupervisoryBridge bridge(0u, false);
        bridge.set_hot_reload_watcher(&rt->hot_reload_watcher());
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_sim_event_bus(&rt->sim_event_bus());
        bridge.set_replay_fx_recorder(&rt->replay_fx_recorder());
        check(bridge.start(), "Sprint 9 SupervisoryBridge starts for pre-loop RPC workflow");

        auto sw_backend = std::make_unique<SoftwareRenderBackend>();
        ClassicShaderPreset active_shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

        // Dry-run checks + multi-shader swap + profiler reset + Original/Rebirth mode switch.
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"list_mod_shaders\",\"params\":{}}")
                  .find("\"name\":\"retro_scanlines_vignette\"") != std::string::npos,
            "Sprint 9 runtime list_mod_shaders exposes retro_scanlines_vignette");
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_custom_shader\",\"params\":{\"dry_run\":true,\"shader_name\":\"../bad\"}}")
                  .find("-32602") != std::string::npos,
            "Sprint 9 runtime dry_run invalid shader rejects cleanly");
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"render_layers\\\":\\\"lights_only\\\"}\"}}")
                  .find("\"dry_run\":true") != std::string::npos &&
              bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":31,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":true,\"x\":210,\"y\":115,\"intensity\":1.4}}")
                  .find("\"dry_run\":true") != std::string::npos &&
              bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":32,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"night_championship\",\"intensity\":0.9}}")
                  .find("\"dry_run\":true") != std::string::npos &&
              bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":33,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"goal_fountain_gold\",\"x\":212,\"y\":120,\"intensity\":2.0}}")
                  .find("\"dry_run\":true") != std::string::npos,
            "Sprint 9/10 runtime dry_run scene, spot_light, weather, and trigger_emitter validate cleanly");

        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"night_stadium_bloom\"}}")
                  .find("\"accepted\":true") != std::string::npos &&
              bridge.custom_shader_status().path == "shaders/night_stadium_bloom.glsl",
            "Sprint 9 runtime swaps to night_stadium_bloom");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 9 applies night_stadium_bloom");
        }
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":45,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"stadium_golden_hour\"}}")
                  .find("\"accepted\":true") != std::string::npos &&
              bridge.custom_shader_status().path == "shaders/stadium_golden_hour.glsl",
            "Sprint 10 runtime swaps to stadium_golden_hour");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 10 applies stadium_golden_hour");
        }
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"retro_scanlines_vignette\"}}")
                  .find("\"accepted\":true") != std::string::npos &&
              bridge.custom_shader_status().active &&
              bridge.custom_shader_status().path == "shaders/retro_scanlines_vignette.glsl",
            "Sprint 9 runtime swaps to retro_scanlines_vignette.glsl");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 9 applies retro_scanlines_vignette.glsl");
        }
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"set_shader_preset\",\"params\":{\"preset\":\"crt_scanlines\"}}")
                  .find("\"accepted\":true") != std::string::npos,
            "Sprint 9 runtime applies software shader preset alongside showcase swaps");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), sw_backend.get(), active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 9 applies crt_scanlines preset on SoftwareRenderBackend");
        }

        bridge.set_original_rules_locked(true);
        rt->set_original_rules_locked(true);
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"night_stadium_bloom\"}}")
                  .find("-32001") != std::string::npos,
            "Sprint 9 runtime locks out shader mutation in Classic Original mode");
        rt->set_original_rules_locked(false);
        bridge.set_original_rules_locked(false);
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
                  .find("\"reset\":true") != std::string::npos,
            "Sprint 9 runtime reset_profiler_metrics applies cleanly after Rebirth return");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), sw_backend.get(), active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 9 executes reset_profiler_metrics command cleanly");
        }

        auto st = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};
        st->session.current.clock.remaining = 25u;
        st->session.score = MatchScoreContext{0u, 1u, 0u};
        st->session.current.field.ball_owner = 10u;
        st->session.current.field.ball_x = 212u;
        st->session.current.field.ball_y = 120u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st->session.special_move_context = sm;

        // Warmup stabilizes ECS/ReplayFX pools across both midfield and penalty_box_surge before measurement.
        for (std::uint64_t w = 1u; w <= 120u; ++w) {
            st->last_sequence = w;
            st->session.phase =
                (w % 40u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            st->session.current.field.ball_x = (w % 3u == 0u) ? 212u : 100u;
            rt->begin_frame();
            rt->tick(1000u + (w % 150u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t_start = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 10000u; ++f) {
            st->last_sequence = 100u + f;
            st->session.phase =
                (f % 40u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            st->session.current.field.ball_x = (f % 3u == 0u) ? 212u : 100u;
            rt->begin_frame();
            rt->tick(1000u + (f % 200u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            const PresentationEcsEntitySummary pod_sum = rt->ecs().entity_summary(
                "shaders/retro_scanlines_vignette.glsl", 0xABCDEFULL);
            check(pod_sum.custom_glsl_active && pod_sum.camera_zoom >= 1.0f,
                "POD entity_summary remains strictly zero-alloc inside steady frame loop");
            rt->end_frame(60.0);
        }

        const auto t_end = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const std::string ecs_sum_json = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
        check(ecs_sum_json.find("\"custom_glsl_active\":true") != std::string::npos &&
              ecs_sum_json.find("\"weather_preset_id\":") != std::string::npos &&
              ecs_sum_json.find("\"camera_zoom\":") != std::string::npos,
            "Sprint 9/10 runtime get_ecs_entity_summary reports custom_glsl_active, weather_preset_id, and camera_zoom");

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        bridge.update_telemetry(snap);
        const std::string tel_json = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"get_telemetry\",\"params\":{}}");
        const std::string replay_stream = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"export_replay_fx_json\",\"params\":{\"since_sequence\":120,\"limit\":8}}");
        check(replay_stream.find("\"replay_fx_capacity\":128") != std::string::npos &&
              replay_stream.find("\"keyframe_count\":8") != std::string::npos,
            "Sprint 9 runtime export_replay_fx_json streams filtered incremental keyframes cleanly");

        Sprint9BenchOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us =
            std::chrono::duration_cast<std::chrono::microseconds>(t_end - t_start).count();
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.dry_counts_ok =
            tel_json.find("\"dry_run_passed_count\":4") != std::string::npos &&
            tel_json.find("\"dry_run_rejected_count\":1") != std::string::npos;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        check(rt->replay_fx_recorder().total_recorded() > 0u &&
              snap.arena_telemetry.overflow_count == 0u,
            "Sprint 9 runtime records Replay-FX keyframes without arena overflow");
        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint9BenchOutcome s1 = run_sprint9_runtime();
    const Sprint9BenchOutcome s2 = run_sprint9_runtime();
    check(s1.allocs == 0u && s2.allocs == 0u,
        "Sprint 9 multi-shader + multi-zone steady 10k loop performs strictly 0 heap allocations");
    check(s1.rule_fires > 0u && s1.rule_fires == s2.rule_fires &&
          s1.dry_counts_ok && s2.dry_counts_ok &&
          s1.digest_hex == s2.digest_hex,
        "Sprint 9 multi-shader + multi-zone benchmark produces deterministic rule fires, dry-run counters, and digest");

    std::cout << "[BENCH_SPRINT9_E2E] run1_us=" << s1.elapsed_us
              << " run2_us=" << s2.elapsed_us
              << " allocs=" << s1.allocs
              << " rule_fires=" << s1.rule_fires
              << " digest=" << s1.digest_hex.data()
              << "\n";
}

void test_sprint10_wave_d_30k_stress_benchmark() {
    std::filesystem::path showcase_dir;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_dir = candidate;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for Sprint 10 Wave D 30k stress benchmark");

    const std::filesystem::path temp_root =
        std::filesystem::temp_directory_path() /
        ("cmj_bench_s10d_" + std::to_string(static_cast<unsigned long long>(
                                  std::chrono::steady_clock::now().time_since_epoch().count())));
    struct Sprint10TempCleanup {
        std::filesystem::path dir;
        ~Sprint10TempCleanup() {
            std::error_code ec;
            std::filesystem::remove_all(dir, ec);
        }
    } cleanup{temp_root};
    std::filesystem::create_directories(temp_root / "shaders");
    {
        std::ofstream mf(temp_root / "manifest.json", std::ios::binary | std::ios::trunc);
        mf << "{\"schema_version\":1,\"pack_id\":\"bench.sprint10.d\",\"version\":\"1.0.0\","
              "\"title\":{\"en\":\"Sprint 10 D\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
              "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
              "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}";
        std::ofstream rf(temp_root / "rules.json", std::ios::binary | std::ios::trunc);
        rf << "{\"schema_version\":1,\"preset\":\"original\"}";
        std::ofstream sf(temp_root / "shader_preset.json", std::ios::binary | std::ios::trunc);
        sf << "{\"id\":\"crt_scanlines\",\"name\":\"s10_crt\",\"scanline_strength\":0.25}";
    }
    std::filesystem::copy_file(
        showcase_dir / "boss_events.json",
        temp_root / "boss_events.json",
        std::filesystem::copy_options::overwrite_existing);
    for (const char* sh : {
             "night_stadium_bloom.glsl",
             "retro_scanlines_vignette.glsl",
             "stadium_golden_hour.glsl"}) {
        std::filesystem::copy_file(
            showcase_dir / "shaders" / sh,
            temp_root / "shaders" / sh,
            std::filesystem::copy_options::overwrite_existing);
    }

    struct Sprint10StressOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        bool dry_counts_ok = false;
        std::array<char, 17> digest_hex{};
    };

    const auto run_30k_stress = [&]() -> Sprint10StressOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.hot_reload_poll_interval_ms = 250u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 10 Wave D runtime initializes");
        std::string attach_err;
        check(rt->attach_mod_pack(temp_root, attach_err, 1000u) && attach_err.empty(),
            "Sprint 10 Wave D attaches 8 boss_events rules + 3 showcase shaders");
        check(rt->boss_event_dispatcher().rule_count() == 8u,
            "Sprint 10 Wave D loads all 8 showcase rules");

        SupervisoryBridge bridge(0u, false);
        bridge.set_hot_reload_watcher(&rt->hot_reload_watcher());
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_sim_event_bus(&rt->sim_event_bus());
        bridge.set_replay_fx_recorder(&rt->replay_fx_recorder());
        check(bridge.start(), "Sprint 10 Wave D SupervisoryBridge starts");

        auto sw_backend = std::make_unique<SoftwareRenderBackend>();
        ClassicShaderPreset active_shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

        // 1. Verify all 3 showcase shaders + baseline digest before dry_run probes.
        const std::string list_resp = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"list_mod_shaders\",\"params\":{}}");
        check(list_resp.find("\"name\":\"night_stadium_bloom\"") != std::string::npos &&
              list_resp.find("\"name\":\"retro_scanlines_vignette\"") != std::string::npos &&
              list_resp.find("\"name\":\"stadium_golden_hour\"") != std::string::npos,
            "Sprint 10 Wave D enumerates all 3 showcase shaders");

        const std::array<char, 17> pre_dry_digest =
            rt->current_telemetry_snapshot().arena_telemetry.fx_scene_digest;

        // 2. Mixed dry_run probes: 5 valid passes + 5 invalid (-32602) rejections with zero leakage.
        const char* dry_pass_rpcs[] = {
            "{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"render_layers\\\":\\\"lights_only\\\"}\"}}",
            "{\"jsonrpc\":\"2.0\",\"id\":102,\"method\":\"set_custom_shader\",\"params\":{\"dry_run\":true,\"shader_name\":\"stadium_golden_hour\"}}",
            "{\"jsonrpc\":\"2.0\",\"id\":103,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":true,\"x\":210,\"y\":115,\"intensity\":1.4}}",
            "{\"jsonrpc\":\"2.0\",\"id\":104,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"stadium_rain\",\"intensity\":0.8}}",
            "{\"jsonrpc\":\"2.0\",\"id\":105,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"goal_fountain_gold\",\"x\":212,\"y\":120,\"intensity\":2.0}}"
        };
        for (const char* req : dry_pass_rpcs) {
            check(bridge.process_json_rpc_line(req).find("\"dry_run\":true") != std::string::npos,
                "Sprint 10 Wave D valid dry_run probe passes cleanly");
        }
        const char* dry_fail_rpcs[] = {
            "{\"jsonrpc\":\"2.0\",\"id\":106,\"method\":\"set_custom_shader\",\"params\":{\"dry_run\":true,\"shader_name\":\"../bad\"}}",
            "{\"jsonrpc\":\"2.0\",\"id\":107,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":true,\"intensity\":99.0}}",
            "{\"jsonrpc\":\"2.0\",\"id\":108,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"bogus\"}}",
            "{\"jsonrpc\":\"2.0\",\"id\":109,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"goal_fountain_gold\",\"x\":256}}",
            "{\"jsonrpc\":\"2.0\",\"id\":110,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"goal_fountain_gold\",\"intensity\":5.0}}"
        };
        for (const char* req : dry_fail_rpcs) {
            check(bridge.process_json_rpc_line(req).find("-32602") != std::string::npos,
                "Sprint 10 Wave D invalid dry_run probe rejects with -32602");
        }
        check(bridge.drain_commands().empty() &&
              rt->ecs().spot_lights().size() == 0u &&
              rt->ecs().particles().size() == 0u &&
              rt->ecs().weather_state().kind == StadiumWeatherKind::clear &&
              rt->current_telemetry_snapshot().arena_telemetry.fx_scene_digest == pre_dry_digest,
            "Sprint 10 Wave D dry_run probes leave live ECS, queue, weather, and fx_scene_digest untouched");

        // 3. Cycle all 3 curated showcase shaders + parameterized trigger_emitter + 2 weather crossfades.
        for (const char* sh : {"night_stadium_bloom", "stadium_golden_hour", "retro_scanlines_vignette"}) {
            check(bridge.process_json_rpc_line(
                      std::string("{\"jsonrpc\":\"2.0\",\"id\":201,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"") +
                      sh + "\"}}")
                      .find("\"accepted\":true") != std::string::npos,
                "Sprint 10 Wave D swaps through all 3 showcase shaders");
            for (const auto& cmd : bridge.drain_commands()) {
                check(apply_supervisory_command(cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                    "Sprint 10 Wave D applies showcase shader command");
            }
        }
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":202,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"goal_fountain_gold\",\"x\":212,\"y\":120,\"intensity\":2.0}}")
                  .find("\"intensity\":2.0000") != std::string::npos,
            "Sprint 10 Wave D parameterized trigger_emitter (x=212, y=120, intensity=2.0) accepted");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), sw_backend.get(), active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 10 Wave D executes parameterized trigger_emitter override");
        }
        check(rt->ecs().particles().size() == 64u,
            "Sprint 10 Wave D trigger_emitter intensity=2.0 scales 32-particle showcase burst to 64 particles");

        // Weather crossfade 1: clear -> stadium_rain; Weather crossfade 2: stadium_rain -> night_championship.
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":203,\"method\":\"set_weather\",\"params\":{\"weather\":\"stadium_rain\",\"intensity\":0.8}}")
                  .find("\"accepted\":true") != std::string::npos,
            "Sprint 10 Wave D triggers first weather crossfade (stadium_rain)");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), sw_backend.get(), active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 10 Wave D applies stadium_rain");
        }
        for (int f = 0; f < 10; ++f) {
            rt->ecs().step_presentation(1.0f / 60.0f);
        }
        check(rt->ecs().weather_cross_fade().active,
            "Sprint 10 Wave D enters weather crossfade #1 envelope cleanly");

        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":204,\"method\":\"set_weather\",\"params\":{\"weather\":\"night_championship\",\"intensity\":0.95}}")
                  .find("\"accepted\":true") != std::string::npos,
            "Sprint 10 Wave D triggers second weather crossfade (night_championship)");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), sw_backend.get(), active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 10 Wave D applies night_championship");
        }
        for (int f = 0; f < 35; ++f) {
            rt->ecs().step_presentation(1.0f / 60.0f);
        }
        check(rt->ecs().weather_state().kind == StadiumWeatherKind::night_championship,
            "Sprint 10 Wave D completes weather crossfade #2 to night_championship");

        // 3b. Bounded live shader uniform tuning + Replay FX window query before 30k zero-alloc loop.
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":205,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":0.9,\"vignette_strength\":0.4,\"grade_warmth\":0.2}}")
                  .find("\"accepted\":true") != std::string::npos,
            "Sprint 10/11 benchmark applies live bounded shader_uniforms");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 10/11 benchmark executes set_shader_uniforms cleanly");
        }

        // 4. Warmup + 30,000-frame zero-alloc stress loop across Release & Debug.
        auto st = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};
        st->session.current.clock.remaining = 25u;
        st->session.score = MatchScoreContext{0u, 1u, 0u};
        st->session.current.field.ball_owner = 10u;
        st->session.current.field.ball_x = 212u;
        st->session.current.field.ball_y = 120u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st->session.special_move_context = sm;

        for (std::uint64_t w = 1u; w <= 120u; ++w) {
            st->last_sequence = w;
            st->session.phase =
                (w % 40u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            st->session.current.field.ball_x = (w % 3u == 0u) ? 212u : 100u;
            rt->begin_frame();
            rt->tick(1000u + (w % 150u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t_start = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 200u + f;
            st->session.phase =
                (f % 40u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            st->session.current.field.ball_x = (f % 3u == 0u) ? 212u : 100u;
            rt->begin_frame();
            rt->tick(1000u + (f % 200u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            const PresentationEcsEntitySummary pod_sum = rt->ecs().entity_summary(
                "shaders/retro_scanlines_vignette.glsl", 0xABCDEFULL);
            check(pod_sum.custom_glsl_active &&
                  pod_sum.weather_preset_id <= static_cast<std::uint8_t>(StadiumWeatherKind::fog_derby),
                "Sprint 10 Wave D POD entity_summary stays zero-alloc during 30k loop");
            rt->end_frame(60.0);
        }

        const auto t_end = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const std::string tel_json = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":301,\"method\":\"get_telemetry\",\"params\":{}}");
        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        check(snap.arena_telemetry.overflow_count == 0u,
            "Sprint 10 Wave D maintains zero arena overflows across 30k stress loop");

        Sprint10StressOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us =
            std::chrono::duration_cast<std::chrono::microseconds>(t_end - t_start).count();
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.dry_counts_ok =
            tel_json.find("\"dry_run_passed_count\":5") != std::string::npos &&
            tel_json.find("\"dry_run_rejected_count\":5") != std::string::npos;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint10StressOutcome o1 = run_30k_stress();
    const Sprint10StressOutcome o2 = run_30k_stress();
    check(o1.allocs == 0u && o2.allocs == 0u,
        "Sprint 10 Wave D 30k stress loop performs strictly 0 heap allocations");
    check(o1.rule_fires > 0u && o1.rule_fires == o2.rule_fires &&
          o1.dry_counts_ok && o2.dry_counts_ok &&
          o1.digest_hex == o2.digest_hex,
        "Sprint 10 Wave D 30k stress loop reproduces exact rule fires, dry_run counts, and digest across runs");

    std::cout << "[BENCH_SPRINT10_D_30K] run1_us=" << o1.elapsed_us
              << " run2_us=" << o2.elapsed_us
              << " allocs=" << o1.allocs
              << " rule_fires=" << o1.rule_fires
              << " digest=" << o1.digest_hex.data()
              << "\n";
}

void test_sprint11_wave_b_30k_zero_alloc_benchmark() {
    std::filesystem::path showcase_dir;
    for (const auto& cand : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_dir = cand;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for Sprint 11 B benchmark");

    const std::filesystem::path temp_root =
        std::filesystem::temp_directory_path() /
        ("cmj_bench_s11b_" + std::to_string(static_cast<unsigned long long>(
                                 std::chrono::steady_clock::now().time_since_epoch().count())));
    struct TempCleanup {
        std::filesystem::path p;
        ~TempCleanup() {
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    } cleanup{temp_root};
    std::filesystem::create_directories(temp_root / "shaders");
    {
        std::ofstream mf(temp_root / "manifest.json", std::ios::binary | std::ios::trunc);
        mf << "{\"schema_version\":1,\"pack_id\":\"bench.sprint11.b\",\"version\":\"1.0.0\","
              "\"title\":{\"en\":\"Sprint 11 B\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
              "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
              "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}";
        std::ofstream rf(temp_root / "rules.json", std::ios::binary | std::ios::trunc);
        rf << "{\"schema_version\":1,\"preset\":\"original\"}";
        std::ofstream sf(temp_root / "shader_preset.json", std::ios::binary | std::ios::trunc);
        sf << "{\"id\":\"custom_external\",\"name\":\"night_stadium_bloom\","
              "\"shader_language\":\"glsl_330\",\"external_shader_path\":\"shaders/night_stadium_bloom.glsl\","
              "\"scanline_strength\":0.14,\"bloom_strength\":0.42}";
    }
    std::filesystem::copy_file(
        showcase_dir / "boss_events.json",
        temp_root / "boss_events.json",
        std::filesystem::copy_options::overwrite_existing);
    for (const char* sh : {
             "night_stadium_bloom.glsl",
             "retro_scanlines_vignette.glsl",
             "stadium_golden_hour.glsl"}) {
        std::filesystem::copy_file(
            showcase_dir / "shaders" / sh,
            temp_root / "shaders" / sh,
            std::filesystem::copy_options::overwrite_existing);
    }

    struct Sprint11Outcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        std::array<char, 17> digest_hex{};
        bool rpc_ok = false;
    };

    auto run_sprint11_30k = [&]() -> Sprint11Outcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.hot_reload_poll_interval_ms = 250u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 11 B runtime initializes");
        std::string attach_err;
        check(rt->attach_mod_pack(temp_root, attach_err, 1000u) && attach_err.empty(),
            "Sprint 11 B attaches 3-shader showcase kit cleanly");

        SupervisoryBridge bridge(0u, false);
        bridge.set_original_rules_locked(false);
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_sim_event_bus(&rt->sim_event_bus());
        bridge.set_replay_fx_recorder(&rt->replay_fx_recorder());
        bridge.set_hot_reload_watcher(&rt->hot_reload_watcher());
        check(bridge.start(), "Sprint 11 B bridge starts");

        // Multi-reload showcase shader switches + bounded uniform tuning pre-loop.
        ClassicShaderPreset active_shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
        for (const char* name : {"night_stadium_bloom", "retro_scanlines_vignette", "stadium_golden_hour"}) {
            const std::string shader_cmd =
                std::string("{\"jsonrpc\":\"2.0\",\"id\":400,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"") +
                name + "\"}}";
            check(bridge.process_json_rpc_line(shader_cmd).find("\"accepted\":true") != std::string::npos,
                "Sprint 11 B switches showcase GLSL preset via set_custom_shader");
            for (const auto& cmd : bridge.drain_commands()) {
                check(apply_supervisory_command(
                          cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                    "Sprint 11 B applies showcase shader command cleanly");
            }
        }
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":401,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.4,\"vignette_strength\":0.7,\"grade_warmth\":0.5}}")
                  .find("\"accepted\":true") != std::string::npos,
            "Sprint 11 B applies bounded shader uniforms");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(
                      cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 11 B executes set_shader_uniforms");
        }
        const std::string reload_resp = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":405,\"method\":\"reload_mod_pack\",\"params\":{\"force\":true}}");
        check(reload_resp.find("\"reloaded\":true") != std::string::npos &&
              reload_resp.find("\"rolled_back\":false") != std::string::npos,
            "Sprint 11 B force reload_mod_pack succeeds across 3-shader showcase pack");

        auto st = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};
        st->session.current.clock.remaining = 30u;
        st->session.score = MatchScoreContext{1u, 2u, 0u};
        st->session.current.field.ball_owner = 10u;
        st->session.current.field.ball_x = 205u;
        st->session.current.field.ball_y = 112u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st->session.special_move_context = sm;

        const std::uint64_t t_base = HotReloadWatcher::steady_clock_ms() + 1000u;
        rt->poll_hot_reload(t_base, false);
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            st->session.phase =
                (w % 45u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->begin_frame();
            rt->tick(t_base + 1u + (w % 199u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 300u + f;
            st->session.phase =
                (f % 45u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            const ShaderUniformTuning step_tuning{
                0.5f + 0.5f * static_cast<float>(f % 3u),
                0.25f * static_cast<float>(f % 4u),
                (f % 2u == 0u) ? 0.35f : -0.25f};
            rt->set_shader_tuning(step_tuning);
            rt->begin_frame();
            rt->tick(t_base + 1u + (f % 199u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            const PresentationEcsEntitySummary pod_sum =
                rt->ecs().entity_summary("shaders/stadium_golden_hour.glsl", 0xCAFEBABEULL);
            check(pod_sum.custom_glsl_active &&
                  pod_sum.shader_tuning.bloom_boost >= 0.5f,
                "Sprint 11 B POD entity_summary includes shader_tuning with zero heap allocs");
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const std::string exp_win = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":402,\"method\":\"export_replay_fx\",\"params\":{\"min_frame\":145,\"max_frame\":30100,\"kind\":\"major_sim_event\",\"limit\":8}}");
        const std::string active_uni = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":403,\"method\":\"get_active_shader_uniforms\",\"params\":{}}");
        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();

        Sprint11Outcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;
        out.rpc_ok =
            exp_win.find("\"schema_version\":1") != std::string::npos &&
            exp_win.find("\"keyframe_count\":") != std::string::npos &&
            active_uni.find("\"u_bloom_boost\":") != std::string::npos &&
            active_uni.find("\"u_vignette_strength\":") != std::string::npos &&
            active_uni.find("\"u_grade_warmth\":") != std::string::npos;

        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint11Outcome r1 = run_sprint11_30k();
    const Sprint11Outcome r2 = run_sprint11_30k();
    check(r1.allocs == 0u && r2.allocs == 0u,
        "Sprint 11 Wave B 30k loop performs strictly 0 heap allocations");
    check(r1.rpc_ok && r2.rpc_ok && r1.rule_fires == r2.rule_fires &&
          r1.digest_hex == r2.digest_hex,
        "Sprint 11 Wave B 30k loop is deterministic across runs with working export_replay_fx range filter");

    std::cout << "[BENCH_SPRINT11_B_30K] run1_us=" << r1.elapsed_us
              << " run2_us=" << r2.elapsed_us
              << " allocs=" << r1.allocs
              << " rule_fires=" << r1.rule_fires
              << " digest=" << r1.digest_hex.data()
              << "\n";
}

void test_sprint11_wave_c_multi_pack_rollback_30k_benchmark() {
    std::filesystem::path showcase_dir;
    for (const auto& cand : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_dir = cand;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for Sprint 11 C benchmark");

    const std::filesystem::path temp_root =
        std::filesystem::temp_directory_path() /
        ("cmj_bench_s11c_" + std::to_string(static_cast<unsigned long long>(
                                 std::chrono::steady_clock::now().time_since_epoch().count())));
    struct TempCleanup {
        std::filesystem::path p;
        ~TempCleanup() {
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    } cleanup{temp_root};
    const std::filesystem::path pack_a = temp_root / "pack_a";
    const std::filesystem::path pack_b = temp_root / "pack_b";
    std::filesystem::create_directories(pack_a / "shaders");
    std::filesystem::create_directories(pack_b / "shaders");

    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << s;
    };
    auto make_pack = [&](const std::filesystem::path& dir, const char* id, const char* sh_file, const char* boss_json) {
        write_text(dir / "manifest.json",
            std::string("{\"schema_version\":1,\"pack_id\":\"") + id + "\",\"version\":\"1.0.0\","
            "\"title\":{\"en\":\"S11C\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
            "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
            "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
        write_text(dir / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
        write_text(dir / "shader_preset.json",
            std::string("{\"id\":\"custom_external\",\"name\":\"s11c_fx\",\"shader_language\":\"glsl_330\","
                        "\"external_shader_path\":\"shaders/") + sh_file + "\",\"bloom_strength\":0.38}");
        std::filesystem::copy_file(
            showcase_dir / "shaders" / sh_file,
            dir / "shaders" / sh_file,
            std::filesystem::copy_options::overwrite_existing);
        write_text(dir / "boss_events.json", boss_json);
    };

    const char* valid_boss_a =
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":20,\"enabled\":true}],"
        "\"shader_uniforms\":{\"bloom_boost\":1.1,\"vignette_strength\":0.4,\"grade_warmth\":0.2}}";
    const char* valid_boss_b =
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"cooldown_frames\":15,\"enabled\":true},"
        "{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":30,\"enabled\":true}],"
        "\"shader_uniforms\":{\"bloom_boost\":1.45,\"vignette_strength\":0.65,\"grade_warmth\":-0.25}}";

    struct Sprint11COutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        std::array<char, 17> digest_hex{};
    };

    auto run_sprint11c = [&]() -> Sprint11COutcome {
        make_pack(pack_a, "bench.s11c.a", "night_stadium_bloom.glsl", valid_boss_a);
        make_pack(pack_b, "bench.s11c.b", "stadium_golden_hour.glsl", valid_boss_b);

        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.hot_reload_poll_interval_ms = 250u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 11 C runtime initializes");
        std::string err;
        check(rt->attach_mod_pack(pack_a, err, 1000u) && err.empty(),
            "Sprint 11 C attaches pack_a");

        SupervisoryBridge bridge(0u, false);
        bridge.set_original_rules_locked(false);
        bridge.set_hot_reload_watcher(&rt->hot_reload_watcher());
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_sim_event_bus(&rt->sim_event_bus());
        bridge.set_replay_fx_recorder(&rt->replay_fx_recorder());
        check(bridge.start(), "Sprint 11 C bridge starts");
        ClassicShaderPreset active_shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

        const std::uint64_t digest_a = rt->ecs().compute_fx_scene_digest();

        // Malformed reload cycle 1: broken boss_events.json -> digest_a invariant!
        write_text(pack_b / "boss_events.json", "{ broken");
        const std::string esc_b = pack_b.generic_string();
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"reload_mod_pack\",\"params\":{\"path\":\"" + esc_b + "\"}}")
                  .find("\"rolled_back\":true") != std::string::npos,
            "Sprint 11 C rolls back malformed boss_events.json");
        check(bridge.drain_commands().empty() && rt->ecs().compute_fx_scene_digest() == digest_a,
            "Sprint 11 C preserves fx_scene_digest across malformed boss_events.json rollback");

        // Malformed reload cycle 2: while-loop GLSL -> digest_a invariant!
        write_text(pack_b / "boss_events.json", valid_boss_b);
        write_text(pack_b / "shaders" / "stadium_golden_hour.glsl",
            "#version 330 core\nout vec4 FragColor; void main(){ while(true){} FragColor=vec4(1.0); }\n");
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"reload_mod_pack\",\"params\":{\"path\":\"" + esc_b + "\"}}")
                  .find("\"rolled_back\":true") != std::string::npos,
            "Sprint 11 C rolls back while-loop GLSL");
        check(bridge.drain_commands().empty() && rt->ecs().compute_fx_scene_digest() == digest_a,
            "Sprint 11 C preserves fx_scene_digest across GLSL rollback");

        // Recovery to valid pack_b -> switches cleanly and clears error!
        make_pack(pack_b, "bench.s11c.b", "stadium_golden_hour.glsl", valid_boss_b);
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"reload_mod_pack\",\"params\":{\"path\":\"" + esc_b + "\"}}")
                  .find("\"reloaded\":true") != std::string::npos,
            "Sprint 11 C recovers cleanly onto valid pack_b");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(
                      cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 11 C applies valid pack_b recovery cleanly");
        }
        check(rt->boss_event_dispatcher().rule_count() == 2u &&
              rt->ecs().compute_fx_scene_digest() != digest_a,
            "Sprint 11 C updates dispatcher and digest cleanly after recovery");

        auto st = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};
        st->session.current.clock.remaining = 30u;
        st->session.score = MatchScoreContext{1u, 2u, 0u};
        st->session.current.field.ball_owner = 10u;
        st->session.current.field.ball_x = 205u;
        st->session.current.field.ball_y = 112u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st->session.special_move_context = sm;

        const std::uint64_t t_base = HotReloadWatcher::steady_clock_ms() + 1000u;
        rt->poll_hot_reload(t_base, false);
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            st->session.phase =
                (w % 45u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->begin_frame();
            rt->tick(t_base + 1u + (w % 199u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 300u + f;
            st->session.phase =
                (f % 45u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->begin_frame();
            rt->tick(t_base + 1u + (f % 199u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint11COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint11COutcome c1 = run_sprint11c();
    const Sprint11COutcome c2 = run_sprint11c();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 11 Wave C 30k steady loop after multi-pack rollback/recovery performs 0 heap allocations");
    check(c1.rule_fires > 0u && c1.rule_fires == c2.rule_fires && c1.digest_hex == c2.digest_hex,
        "Sprint 11 Wave C 30k steady loop reproduces exact rule fires and fx_scene_digest");

    std::cout << "[BENCH_SPRINT11_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " rule_fires=" << c1.rule_fires
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint11_wave_d_30k_incremental_export_benchmark() {
    std::filesystem::path showcase_dir;
    for (const auto& cand : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_dir = cand;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for Sprint 11 D benchmark");

    const std::filesystem::path temp_root =
        std::filesystem::temp_directory_path() /
        ("cmj_bench_s11d_" + std::to_string(static_cast<unsigned long long>(
                                 std::chrono::steady_clock::now().time_since_epoch().count())));
    struct TempCleanup {
        std::filesystem::path p;
        ~TempCleanup() {
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    } cleanup{temp_root};
    const std::filesystem::path good_pack = temp_root / "good";
    const std::filesystem::path bad_pack = temp_root / "bad";
    std::filesystem::create_directories(good_pack / "shaders");
    std::filesystem::create_directories(bad_pack / "shaders");

    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << s;
    };
    write_text(good_pack / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"bench.s11d\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"S11D\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
    write_text(good_pack / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
    write_text(good_pack / "shader_preset.json",
        "{\"id\":\"custom_external\",\"name\":\"s11d_fx\",\"shader_language\":\"glsl_330\","
        "\"external_shader_path\":\"shaders/night_stadium_bloom.glsl\",\"bloom_strength\":0.42}");
    for (const char* sh : {"night_stadium_bloom.glsl", "retro_scanlines_vignette.glsl", "stadium_golden_hour.glsl"}) {
        std::filesystem::copy_file(
            showcase_dir / "shaders" / sh,
            good_pack / "shaders" / sh,
            std::filesystem::copy_options::overwrite_existing);
    }
    std::filesystem::copy_file(
        showcase_dir / "boss_events.json",
        good_pack / "boss_events.json",
        std::filesystem::copy_options::overwrite_existing);

    write_text(bad_pack / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"bench.s11d.bad\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"Bad\",\"ar\":\"خطأ\",\"ja\":\"エラー\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
    write_text(bad_pack / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
    write_text(bad_pack / "shader_preset.json",
        "{\"id\":\"custom_external\",\"name\":\"bad_sh\",\"shader_language\":\"glsl_330\","
        "\"external_shader_path\":\"shaders/bad.glsl\",\"bloom_strength\":0.42}");
    write_text(bad_pack / "shaders" / "bad.glsl",
        "#version 330 core\nout vec4 FragColor; void main(){ while(true){} FragColor=vec4(1.0); }\n");

    struct Sprint11DOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        std::array<char, 17> digest_hex{};
        bool cursor_parity_ok = false;
    };

    auto run_sprint11d = [&]() -> Sprint11DOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.hot_reload_poll_interval_ms = 250u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 11 D runtime initializes");
        std::string err;
        check(rt->attach_mod_pack(good_pack, err, 1000u) && err.empty(),
            "Sprint 11 D attaches showcase pack");

        SupervisoryBridge bridge(0u, false);
        bridge.set_original_rules_locked(false);
        bridge.set_hot_reload_watcher(&rt->hot_reload_watcher());
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_sim_event_bus(&rt->sim_event_bus());
        bridge.set_replay_fx_recorder(&rt->replay_fx_recorder());
        check(bridge.start(), "Sprint 11 D bridge starts");
        ClassicShaderPreset active_shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

        // Exercise shader swap + uniform tuning + rejected reload rollback before steady 30k loop.
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"stadium_golden_hour\"}}")
                  .find("\"accepted\":true") != std::string::npos,
            "Sprint 11 D switches to stadium_golden_hour");
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.2,\"vignette_strength\":0.5,\"grade_warmth\":0.3}}")
                  .find("\"accepted\":true") != std::string::npos,
            "Sprint 11 D applies live shader uniforms");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(
                      cmd, rt->ecs(), nullptr, active_shader, false, &rt->boss_event_dispatcher()),
                "Sprint 11 D applies pre-loop commands");
        }
        const std::uint64_t digest_before_rb = rt->ecs().compute_fx_scene_digest();
        check(bridge.process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"reload_mod_pack\",\"params\":{\"path\":\"" +
                  bad_pack.generic_string() + "\"}}")
                  .find("\"rolled_back\":true") != std::string::npos &&
              bridge.drain_commands().empty() &&
              rt->ecs().compute_fx_scene_digest() == digest_before_rb,
            "Sprint 11 D rejected reload_mod_pack preserves digest cleanly");

        auto st = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};
        st->session.current.clock.remaining = 28u;
        st->session.score = MatchScoreContext{1u, 2u, 0u};
        st->session.current.field.ball_owner = 10u;
        st->session.current.field.ball_x = 208u;
        st->session.current.field.ball_y = 114u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st->session.special_move_context = sm;

        const std::uint64_t t_base = HotReloadWatcher::steady_clock_ms() + 1000u;
        rt->poll_hot_reload(t_base, false);
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            st->session.phase =
                (w % 45u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->begin_frame();
            rt->tick(t_base + 1u + (w % 199u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 300u + f;
            st->session.phase =
                (f % 45u == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            const ShaderUniformTuning step_tuning{
                0.6f + 0.4f * static_cast<float>(f % 3u),
                0.2f * static_cast<float>(f % 4u),
                (f % 2u == 0u) ? 0.25f : -0.15f};
            rt->set_shader_tuning(step_tuning);
            rt->begin_frame();
            rt->tick(t_base + 1u + (f % 199u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            const PresentationEcsEntitySummary pod_sum =
                rt->ecs().entity_summary("shaders/stadium_golden_hour.glsl", 0x11223344ULL);
            check(pod_sum.custom_glsl_active && pod_sum.shader_tuning.bloom_boost >= 0.6f,
                "Sprint 11 D POD entity_summary zero-alloc check");
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;
        const std::size_t loop_allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

        // Verify incremental export_replay_fx cursor streaming parity vs unfiltered export post-loop.
        auto fetch_seqs = [&](std::size_t page_limit) {
            std::vector<std::uint64_t> seqs;
            std::optional<std::uint64_t> cursor;
            for (int guard = 0; guard < 64; ++guard) {
                std::string req = "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"export_replay_fx\",\"params\":{\"limit\":" +
                    std::to_string(page_limit);
                if (cursor.has_value()) {
                    req += ",\"since_sequence\":" + std::to_string(*cursor);
                }
                req += "}}";
                const std::string resp = bridge.process_json_rpc_line(req);
                const ClassicJsonParseResult outer = parse_classic_json(resp);
                const ClassicJsonValue* res = outer.ok ? outer.root.find("result") : nullptr;
                const ClassicJsonValue* inner_j = (res != nullptr) ? res->find("json") : nullptr;
                const ClassicJsonValue* kc = (res != nullptr) ? res->find("keyframe_count") : nullptr;
                if (!outer.ok || res == nullptr || inner_j == nullptr || kc == nullptr) {
                    return std::vector<std::uint64_t>{};
                }
                const std::size_t cnt = static_cast<std::size_t>(kc->int_value);
                if (cnt == 0u) {
                    break;
                }
                const ClassicJsonParseResult inner = parse_classic_json(inner_j->string_value);
                const ClassicJsonValue* arr = inner.ok ? inner.root.find("keyframes") : nullptr;
                if (!inner.ok || arr == nullptr || arr->array_value.size() != cnt) {
                    return std::vector<std::uint64_t>{};
                }
                for (const ClassicJsonValue& it : arr->array_value) {
                    const std::uint64_t s = static_cast<std::uint64_t>(it.find("sequence")->int_value);
                    seqs.push_back(s);
                    cursor = s;
                }
                if (cnt < page_limit) {
                    break;
                }
            }
            return seqs;
        };
        const std::vector<std::uint64_t> unfilt = fetch_seqs(kReplayFxKeyframeCapacity);
        const std::vector<std::uint64_t> paged = fetch_seqs(5u);

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint11DOutcome out{};
        out.allocs = loop_allocs;
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;
        out.cursor_parity_ok = !unfilt.empty() && unfilt == paged;

        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint11DOutcome d1 = run_sprint11d();
    const Sprint11DOutcome d2 = run_sprint11d();
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 11 Wave D 30k steady loop performs strictly 0 heap allocations");
    check(d1.cursor_parity_ok && d2.cursor_parity_ok &&
          d1.rule_fires > 0u && d1.rule_fires == d2.rule_fires &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 11 Wave D confirms lossless cursor export parity and bit-identical digests across runs");

    std::cout << "[BENCH_SPRINT11_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " rule_fires=" << d1.rule_fires
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint12_wave_a_30k_saturation_benchmark() {
    struct Sprint12AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t evictions = 0u;
        std::array<char, 17> digest_hex{};
    };

    auto run_saturation_30k = []() -> Sprint12AOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 12 A runtime initializes");
        rt->ecs().set_camera_override(1.22f, 14.0f, -8.0f, true);

        // Pre-saturate particle & shockwave pools so every frame triggers deterministic oldest-life eviction.
        ParticleEmitter2D burst{};
        burst.lifetime_sec = 1.00f;
        burst.size_px = 2.0f;
        burst.additive = true;
        rt->ecs().spawn_particle_burst(128.0f, 120.0f, 1024u, burst);
        for (int i = 0; i < 32; ++i) {
            rt->ecs().spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 32.0f, 1.00f, 0xFFFFFFFFu);
        }

        auto st = std::make_unique<MatchRuntimeState>();
        MatchStepResult step{};
        st->session.current.field.ball_owner = 10u;
        st->session.current.field.ball_x = 180u;
        st->session.current.field.ball_y = 110u;
        for (std::uint64_t w = 1u; w <= 60u; ++w) {
            st->last_sequence = w;
            rt->begin_frame();
            rt->ecs().spawn_particle_burst(128.0f, 120.0f, 24u, burst);
            rt->ecs().spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 28.0f, 1.00f, 0x90E0FFFFu);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        rt->ecs().reset_peak_counters();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 100u + f;
            rt->begin_frame();
            rt->ecs().spawn_particle_burst(128.0f, 120.0f, 24u, burst);
            rt->ecs().spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 28.0f, 1.00f, 0x90E0FFFFu);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            check(rt->ecs().particles().size() <= kMaxActivePresentationParticles &&
                  rt->ecs().shockwave_rings().size() <= kMaxActiveShockwaveRings,
                "Sprint 12 A keeps particle & shockwave pools strictly within caps");
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint12AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.evictions = snap.arena_telemetry.pool_eviction_count;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        rt->shutdown();
        return out;
    };

    const Sprint12AOutcome s1 = run_saturation_30k();
    const Sprint12AOutcome s2 = run_saturation_30k();
    check(s1.allocs == 0u && s2.allocs == 0u,
        "Sprint 12 Wave A 30k pool saturation loop performs strictly 0 heap allocations");
    check(s1.evictions > 0u && s1.evictions == s2.evictions && s1.digest_hex == s2.digest_hex,
        "Sprint 12 Wave A 30k pool saturation yields deterministic eviction counts and bit-identical digests");

    std::cout << "[BENCH_SPRINT12_A_30K] run1_us=" << s1.elapsed_us
              << " run2_us=" << s2.elapsed_us
              << " allocs=" << s1.allocs
              << " evictions=" << s1.evictions
              << " digest=" << s1.digest_hex.data()
              << "\n";
}

void test_sprint12_wave_b_30k_weather_lighting_shader_matrix_benchmark() {
    struct Sprint12BOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t crossfades = 0u;
        std::array<char, 17> digest_hex{};
    };

    const char* kShowcaseShaders[3] = {
        "shaders/night_stadium_bloom.glsl",
        "shaders/stadium_golden_hour.glsl",
        "shaders/retro_scanlines_vignette.glsl"
    };
    const StadiumWeatherKind kWeatherCycle[5] = {
        StadiumWeatherKind::clear,
        StadiumWeatherKind::stadium_rain,
        StadiumWeatherKind::dusk_sunset,
        StadiumWeatherKind::night_championship,
        StadiumWeatherKind::fog_derby
    };

    LightingSchedule sched{};
    sched.enabled = true;
    sched.count = 8u;
    sched.keyframes[0] = LightingKeyframe{0u, 1.00f, 1.00f, 1.00f, 1.00f, 0.40f, 0.00f};
    sched.keyframes[1] = LightingKeyframe{15u, 0.94f, 0.92f, 0.96f, 0.95f, 0.55f, 0.15f};
    sched.keyframes[2] = LightingKeyframe{30u, 1.10f, 0.88f, 0.72f, 0.92f, 0.75f, 0.25f};
    sched.keyframes[3] = LightingKeyframe{45u, 1.15f, 0.82f, 0.64f, 0.88f, 0.90f, 0.35f};
    sched.keyframes[4] = LightingKeyframe{60u, 0.86f, 0.82f, 0.88f, 0.84f, 1.05f, 0.45f};
    sched.keyframes[5] = LightingKeyframe{75u, 0.68f, 0.74f, 0.92f, 0.78f, 1.20f, 0.60f};
    sched.keyframes[6] = LightingKeyframe{90u, 0.54f, 0.62f, 0.84f, 0.74f, 1.35f, 0.72f};
    sched.keyframes[7] = LightingKeyframe{100u, 0.48f, 0.54f, 0.76f, 0.72f, 1.45f, 0.80f};

    auto run_matrix_30k = [&]() -> Sprint12BOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg),
            "ClassicHostFoundationRuntime initializes for Sprint 12 Wave B 30k stress");

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::player_control;
        st->session.current.field.ball_x = 128u;
        st->session.current.field.ball_y = 120u;
        st->session.current.field.ball_owner = 10u;
        st->session.current.clock.remaining = 180u;
        MatchStepResult step{};

        rt->ecs().set_lighting_schedule(sched, true);
        (void)rt->ecs().apply_weather_effect(StadiumWeatherKind::night_championship, 0.90f, true);
        for (int w = 0; w < 60; ++w) {
            rt->begin_frame();
            if (w == 30) {
                (void)rt->ecs().apply_weather_effect(StadiumWeatherKind::clear, 0.90f, true);
            }
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        std::uint64_t crossfades = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 300u + f;
            st->session.current.clock.remaining =
                static_cast<std::uint16_t>(180u - static_cast<std::uint16_t>(f % 181u));
            rt->begin_frame();
            if ((f % 12u) == 1u) {
                const StadiumWeatherKind next_wk = kWeatherCycle[(f / 12u) % 5u];
                (void)rt->ecs().apply_weather_effect(next_wk, 0.90f, true);
                ++crossfades;
            }
            if ((f % 20u) == 1u) {
                const float phase = static_cast<float>(f % 100u) / 100.0f;
                rt->ecs().set_shader_tuning(
                    ShaderUniformTuning{0.4f + phase * 1.2f, 0.1f + phase * 0.6f, -0.4f + phase * 0.8f},
                    true);
                rt->ecs().set_camera_override(
                    1.0f + phase * 0.25f, -12.0f + phase * 24.0f, 8.0f - phase * 16.0f, true);
            }
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            const PresentationEcsEntitySummary pod_sum = rt->ecs().entity_summary(
                kShowcaseShaders[f % 3u],
                0xC0DE0000ULL + (f % 3u));
            check(pod_sum.custom_glsl_active &&
                  pod_sum.weather_preset_id <= static_cast<std::uint8_t>(StadiumWeatherKind::fog_derby),
                "Sprint 12 Wave B 30k POD summary remains valid with zero allocs");
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint12BOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.crossfades = crossfades;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        rt->shutdown();
        return out;
    };

    const Sprint12BOutcome r1 = run_matrix_30k();
    const Sprint12BOutcome r2 = run_matrix_30k();
    check(r1.allocs == 0u && r2.allocs == 0u,
        "Sprint 12 Wave B 30k weather/lighting/shader matrix performs strictly 0 heap allocations");
    check(r1.crossfades == 2500u && r1.crossfades == r2.crossfades && r1.digest_hex == r2.digest_hex,
        "Sprint 12 Wave B 30k weather/lighting/shader matrix reproduces bit-identical digests");

    std::cout << "[BENCH_SPRINT12_B_30K] run1_us=" << r1.elapsed_us
              << " run2_us=" << r2.elapsed_us
              << " allocs=" << r1.allocs
              << " crossfades=" << r1.crossfades
              << " digest=" << r1.digest_hex.data()
              << "\n";
}

void test_sprint12_wave_c_30k_zones_priority_fog_derby_benchmark() {
    struct Sprint12COutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        std::array<char, 17> digest_hex{};
    };

    const char* kOverlapPackJson =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":["
        "{\"id\":\"zone_hi\",\"min_x\":160,\"max_x\":240,\"min_y\":60,\"max_y\":180,\"archetype\":\"night_championship\",\"priority\":20,\"cooldown_frames\":30},"
        "{\"id\":\"zone_lo\",\"min_x\":170,\"max_x\":230,\"min_y\":70,\"max_y\":170,\"archetype\":\"overdrive_aura\",\"priority\":5,\"cooldown_frames\":20}"
        "],"
        "\"rules\":["
        "{\"id\":\"rule_fog_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"weather_override\":\"fog_derby\",\"required_zone\":\"zone_hi\",\"priority\":25,\"cooldown_frames\":40},"
        "{\"id\":\"rule_rain_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"weather_override\":\"stadium_rain\",\"required_zone\":\"zone_lo\",\"priority\":5,\"cooldown_frames\":40}"
        "]"
        "}";

    auto run_c_30k = [&]() -> Sprint12COutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg),
            "ClassicHostFoundationRuntime initializes for Sprint 12 Wave C 30k stress");

        std::string parse_err;
        check(agy::parse_boss_event_rules_json(kOverlapPackJson, rt->boss_event_dispatcher(), parse_err),
            "Sprint 12 Wave C overlapping priority pack parses cleanly");

        auto prev_st = std::make_unique<MatchRuntimeState>();
        auto cur_st = std::make_unique<MatchRuntimeState>();
        cur_st->session.current.clock.remaining = 120u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        cur_st->session.special_move_context = sm;
        MatchStepResult step{};

        // Pre-warm floodlights, fog_derby, all 4 sim spotlight slots, and period transition before zero-alloc tracking.
        (void)rt->ecs().apply_weather_effect(StadiumWeatherKind::night_championship, 0.9f, true);
        for (int w = 0; w < 60; ++w) {
            rt->begin_frame();
            if (w == 30) {
                (void)rt->ecs().apply_weather_effect(StadiumWeatherKind::fog_derby, 0.9f, true);
            }
            cur_st->last_sequence = static_cast<std::uint64_t>(w + 1);
            cur_st->session.phase =
                (w >= 2 && w <= 12 && (w % 2 == 0 || w % 3 == 0))
                    ? FieldSessionPhase::shot_flight_pending
                    : ((w % 10 == 1) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field);
            if (w == 45) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->next_period = ClassicMatchPeriod::second_half;
            } else {
                step.period_resolution.reset();
            }
            cur_st->session.current.field.ball_x = (w % 2 == 0) ? 200u : 100u;
            cur_st->session.current.field.ball_y = 120u;
            cur_st->session.current.field.ball_owner = 10u;
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            cur_st->last_sequence = 100u + f;
            const bool inside = ((f % 30u) < 15u);
            cur_st->session.current.field.ball_x = inside ? 200u : 100u;
            cur_st->session.current.field.ball_y = 120u;
            cur_st->session.current.field.ball_owner = 10u;
            cur_st->session.phase =
                ((f % 60u) == 5u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            if ((f % 1500u) == 0u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->next_period = static_cast<ClassicMatchPeriod>((f / 1500u) % 4u);
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint12COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        rt->shutdown();
        return out;
    };

    const Sprint12COutcome c1 = run_c_30k();
    const Sprint12COutcome c2 = run_c_30k();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 12 Wave C 30k overlapping zone/priority/fog_derby loop performs strictly 0 heap allocations");
    check(c1.rule_fires > 0u && c1.rule_fires == c2.rule_fires && c1.digest_hex == c2.digest_hex,
        "Sprint 12 Wave C 30k overlapping zone/priority/fog_derby loop yields bit-identical rule fires and digests");

    std::cout << "[BENCH_SPRINT12_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " rule_fires=" << c1.rule_fires
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint12_wave_d_full_match_30k_end_to_end_signoff_benchmark() {
    std::filesystem::path showcase_dir;
    for (const auto& cand : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_dir = cand;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit located for Sprint 12 D full-match benchmark");

    const std::filesystem::path temp_root =
        std::filesystem::temp_directory_path() /
        ("cmj_bench_s12d_" + std::to_string(static_cast<unsigned long long>(
                                 std::chrono::steady_clock::now().time_since_epoch().count())));
    struct TempCleanup {
        std::filesystem::path p;
        ~TempCleanup() {
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    } cleanup{temp_root};
    const std::filesystem::path good_pack = temp_root / "good";
    const std::filesystem::path bad_pack = temp_root / "bad";
    std::filesystem::create_directories(good_pack / "shaders");
    std::filesystem::create_directories(bad_pack / "shaders");

    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << s;
    };
    write_text(good_pack / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"bench.s12d\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"S12D\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
    write_text(good_pack / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
    write_text(good_pack / "shader_preset.json",
        "{\"id\":\"custom_external\",\"name\":\"s12d_fx\",\"shader_language\":\"glsl_330\","
        "\"external_shader_path\":\"shaders/night_stadium_bloom.glsl\",\"bloom_strength\":0.45}");
    for (const char* sh : {"night_stadium_bloom.glsl", "retro_scanlines_vignette.glsl", "stadium_golden_hour.glsl"}) {
        std::filesystem::copy_file(
            showcase_dir / "shaders" / sh,
            good_pack / "shaders" / sh,
            std::filesystem::copy_options::overwrite_existing);
    }
    write_text(good_pack / "boss_events.json",
        "{"
        "\"schema_version\":1,"
        "\"lighting_schedule\":["
        "{\"progress_pct\":0,\"ambient_r\":1.0,\"ambient_g\":1.0,\"ambient_b\":1.0,\"ambient_intensity\":1.0,\"floodlight_scalar\":0.6,\"weather_tint_weight\":0.0},"
        "{\"progress_pct\":50,\"ambient_r\":1.05,\"ambient_g\":0.88,\"ambient_b\":0.74,\"ambient_intensity\":0.92,\"floodlight_scalar\":1.0,\"weather_tint_weight\":0.35},"
        "{\"progress_pct\":100,\"ambient_r\":0.54,\"ambient_g\":0.62,\"ambient_b\":0.84,\"ambient_intensity\":0.74,\"floodlight_scalar\":1.4,\"weather_tint_weight\":0.7}"
        "],"
        "\"pitch_zones\":["
        "{\"id\":\"s12d_hi\",\"min_x\":160,\"max_x\":240,\"min_y\":60,\"max_y\":180,\"archetype\":\"night_championship\",\"priority\":30,\"cooldown_frames\":25},"
        "{\"id\":\"s12d_lo\",\"min_x\":170,\"max_x\":230,\"min_y\":70,\"max_y\":170,\"archetype\":\"overdrive_aura\",\"priority\":5,\"cooldown_frames\":25}"
        "],"
        "\"rules\":["
        "{\"id\":\"s12d_rule_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"weather_override\":\"fog_derby\",\"required_zone\":\"s12d_hi\",\"priority\":40,\"once_per_half\":true,\"cooldown_frames\":20},"
        "{\"id\":\"s12d_rule_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"weather_override\":\"stadium_rain\",\"required_zone\":\"s12d_lo\",\"priority\":10,\"once_per_half\":false,\"cooldown_frames\":20}"
        "]"
        "}");

    write_text(bad_pack / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"bench.s12d.bad\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"Bad\",\"ar\":\"خطأ\",\"ja\":\"エラー\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
    write_text(bad_pack / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
    write_text(bad_pack / "shader_preset.json",
        "{\"id\":\"custom_external\",\"name\":\"bad_sh\",\"shader_language\":\"glsl_330\","
        "\"external_shader_path\":\"shaders/bad.glsl\",\"bloom_strength\":0.45}");
    write_text(bad_pack / "shaders" / "bad.glsl",
        "#version 330 core\nout vec4 FragColor; void main(){ while(true){} FragColor=vec4(1.0); }\n");

    struct Sprint12DOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        std::uint64_t evictions = 0u;
        std::size_t replay_kfs = 0u;
        std::array<char, 17> digest_hex{};
        bool cursor_parity_ok = false;
    };

    const char* kShowcaseShaders[3] = {
        "shaders/night_stadium_bloom.glsl",
        "shaders/stadium_golden_hour.glsl",
        "shaders/retro_scanlines_vignette.glsl"
    };

    auto run_full_match = [&]() -> Sprint12DOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.hot_reload_poll_interval_ms = 250u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 12 Wave D runtime initializes");
        std::string err;
        check(rt->attach_mod_pack(good_pack, err, 1000u) && err.empty(),
            "Sprint 12 Wave D attaches showcase pack");

        SupervisoryBridge bridge(0u, false);
        bridge.set_original_rules_locked(false);
        bridge.set_hot_reload_watcher(&rt->hot_reload_watcher());
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_sim_event_bus(&rt->sim_event_bus());
        bridge.set_replay_fx_recorder(&rt->replay_fx_recorder());
        check(bridge.start(), "Sprint 12 Wave D bridge starts");

        // Verify atomic malformed-pack rollback + dry_run invariance before 30,600-frame match lifecycle.
        const std::uint64_t pre_digest = rt->ecs().compute_fx_scene_digest();
        std::string bad_cmd = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"reload_mod_pack\",\"params\":{\"path\":";
        bad_cmd += "\"" + bad_pack.generic_string() + "\"}}";
        const std::string bad_rep = bridge.process_json_rpc_line(bad_cmd);
        const std::string dry_rep = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"fog_derby\",\"intensity\":0.9}}");
        check(bad_rep.find("\"rolled_back\":true") != std::string::npos &&
              dry_rep.find("\"dry_run\":true") != std::string::npos &&
              rt->ecs().compute_fx_scene_digest() == pre_digest,
            "Wave D malformed reload_mod_pack rollback and dry_run preserve digest identically");

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.current.clock.remaining = 180u;
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        st->session.special_move_context = sm;
        MatchStepResult step{};

        ParticleEmitter2D burst{};
        burst.lifetime_sec = 1.0f;
        burst.size_px = 2.0f;
        burst.additive = true;
        rt->ecs().spawn_particle_burst(128.0f, 120.0f, 1024u, burst);
        for (int i = 0; i < 32; ++i) {
            rt->ecs().spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 32.0f, 1.0f, 0xFFFFFFFFu);
        }

        // Pre-warm all 8 weather presets, all 4 sim spotlight slots, and period whistle before 0-alloc measurement.
        for (std::size_t w = 0u; w < 60u; ++w) {
            rt->begin_frame();
            if (w < kStadiumWeatherKindCount) {
                (void)rt->ecs().apply_weather_effect(static_cast<StadiumWeatherKind>(w), 0.9f, true);
            }
            st->last_sequence = static_cast<std::uint64_t>(w + 1u);
            st->session.phase =
                (w >= 3u && w <= 15u && (w % 3u) == 0u)
                    ? FieldSessionPhase::shot_flight_pending
                    : FieldSessionPhase::field;
            if (w == 45u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->next_period = ClassicMatchPeriod::second_half;
            } else {
                step.period_resolution.reset();
            }
            st->session.current.field.ball_x = (w % 2u == 0u) ? 200u : 100u;
            st->session.current.field.ball_y = 120u;
            st->session.current.field.ball_owner = 10u;
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        rt->ecs().reset_peak_counters();
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        // 30,600 frames: 1st half (0..10199) -> 2nd half (10200..20399) -> ET1 (20400..25499) -> ET2 (25500..30599).
        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 1000u + f;
            st->session.current.clock.remaining =
                static_cast<std::uint16_t>(180u - static_cast<std::uint16_t>(f % 181u));
            st->session.current.field.ball_x = ((f % 40u) < 20u) ? 200u : 100u;
            st->session.current.field.ball_y = 120u;
            st->session.current.field.ball_owner = 10u;
            st->session.phase =
                ((f % 75u) == 5u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;

            if (f == 10200u || f == 20400u || f == 25500u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->next_period =
                    (f == 10200u) ? ClassicMatchPeriod::second_half
                                  : ((f == 20400u) ? ClassicMatchPeriod::extra_first_half
                                                   : ClassicMatchPeriod::extra_second_half);
            } else {
                step.period_resolution.reset();
            }

            rt->begin_frame();
            if ((f % 48u) == 1u) {
                const StadiumWeatherKind wk =
                    static_cast<StadiumWeatherKind>((f / 48u) % kStadiumWeatherKindCount);
                (void)rt->ecs().apply_weather_effect(wk, 0.90f, true);
            }
            if ((f % 32u) == 1u) {
                const float phase = static_cast<float>(f % 100u) / 100.0f;
                rt->ecs().set_shader_tuning(
                    ShaderUniformTuning{0.4f + phase, 0.2f + phase * 0.5f, -0.3f + phase * 0.6f}, true);
                rt->ecs().set_camera_override(1.0f + phase * 0.2f, -10.0f + phase * 20.0f, 6.0f, true);
            }
            rt->ecs().spawn_particle_burst(128.0f, 120.0f, 16u, burst);
            rt->ecs().spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 28.0f, 1.0f, 0x90E0FFFFu);
            rt->tick(1000u + (f % 200u));
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, true);
            (void)rt->ecs().entity_summary(kShowcaseShaders[f % 3u], 0xD00D0000ULL + (f % 3u));
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Verify incremental export_replay_fx cursor streaming matches full export cleanly.
        auto fetch_seqs = [&](std::size_t page_limit) {
            std::vector<std::uint64_t> seqs;
            std::optional<std::uint64_t> cursor;
            for (int guard = 0; guard < 64; ++guard) {
                std::string req = "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"export_replay_fx\",\"params\":{\"limit\":" +
                    std::to_string(page_limit);
                if (cursor.has_value()) {
                    req += ",\"since_sequence\":" + std::to_string(*cursor);
                }
                req += "}}";
                const std::string resp = bridge.process_json_rpc_line(req);
                const ClassicJsonParseResult outer = parse_classic_json(resp);
                const ClassicJsonValue* res = outer.ok ? outer.root.find("result") : nullptr;
                const ClassicJsonValue* inner_j = (res != nullptr) ? res->find("json") : nullptr;
                const ClassicJsonValue* kc = (res != nullptr) ? res->find("keyframe_count") : nullptr;
                if (!outer.ok || res == nullptr || inner_j == nullptr || kc == nullptr) {
                    return std::vector<std::uint64_t>{};
                }
                const std::size_t cnt = static_cast<std::size_t>(kc->int_value);
                if (cnt == 0u) {
                    break;
                }
                const ClassicJsonParseResult inner = parse_classic_json(inner_j->string_value);
                const ClassicJsonValue* arr = inner.ok ? inner.root.find("keyframes") : nullptr;
                if (!inner.ok || arr == nullptr || arr->array_value.size() != cnt) {
                    return std::vector<std::uint64_t>{};
                }
                for (const ClassicJsonValue& it : arr->array_value) {
                    const ClassicJsonValue* seq_v = it.find("sequence");
                    if (seq_v == nullptr) {
                        return std::vector<std::uint64_t>{};
                    }
                    const std::uint64_t s = static_cast<std::uint64_t>(seq_v->int_value);
                    seqs.push_back(s);
                    cursor = s;
                }
                if (cnt < page_limit) {
                    break;
                }
            }
            return seqs;
        };
        const std::vector<std::uint64_t> full_seqs = fetch_seqs(kReplayFxKeyframeCapacity);
        const std::vector<std::uint64_t> paged_seqs = fetch_seqs(8u);

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint12DOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.evictions = snap.arena_telemetry.pool_eviction_count;
        out.replay_kfs = rt->replay_fx_recorder().keyframe_count();
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;
        out.cursor_parity_ok =
            !full_seqs.empty() && full_seqs == paged_seqs && out.replay_kfs > 0u;

        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint12DOutcome d1 = run_full_match();
    const Sprint12DOutcome d2 = run_full_match();
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 12 Wave D 30,600-frame full-match matrix performs strictly 0 heap allocations");
    check(d1.cursor_parity_ok && d2.cursor_parity_ok &&
          d1.evictions > 0u && d1.evictions == d2.evictions &&
          d1.rule_fires > 0u && d1.rule_fires == d2.rule_fires &&
          d1.replay_kfs == d2.replay_kfs &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 12 Wave D 30,600-frame full-match matrix produces bit-identical evictions, rule_fires, replay_fx, and digest");

    std::cout << "[BENCH_SPRINT12_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " evictions=" << d1.evictions
              << " rule_fires=" << d1.rule_fires
              << " replay_kfs=" << d1.replay_kfs
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint13_wave_a_30k_arena_high_water_and_scene_diff_benchmark() {
    struct Sprint13AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::size_t scratch_peak = 0u;
        float scratch_pct = 0.0f;
        std::size_t match_peak = 0u;
        std::uint64_t rule_fires = 0u;
        std::array<char, 17> digest_hex{};
        bool diff_match_ok = false;
        bool reset_cleared_ok = false;
    };

    auto run_s13a_30k = []() -> Sprint13AOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 13 A runtime initializes");

        SupervisoryBridge bridge(0u, false);
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());

        const std::string init_scene =
            "{\"schema_version\":1,"
            "\"rules\":[{\"id\":\"s13_shot\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":25,\"enabled\":true}],"
            "\"weather\":{\"kind\":\"night_championship\",\"intensity\":0.8},"
            "\"shader_uniforms\":{\"bloom_boost\":0.85,\"vignette_strength\":0.35,\"grade_warmth\":-0.1}}";
        const std::string imp_req =
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"" +
            [&]() {
                std::string s;
                for (char c : init_scene) {
                    if (c == '"') {
                        s += "\\\"";
                    } else {
                        s.push_back(c);
                    }
                }
                return s;
            }() + "\"}}";
        check(bridge.process_json_rpc_line(imp_req).find("\"accepted\":true") != std::string::npos,
            "Sprint 13 A scene import accepted");
        ClassicShaderPreset shader = rt->active_shader();
        for (const auto& cmd : bridge.drain_commands()) {
            (void)apply_supervisory_command(
                cmd, rt->ecs(), nullptr, shader, false, &rt->boss_event_dispatcher());
        }

        auto cur_st = std::make_unique<MatchRuntimeState>();
        cur_st->session.phase = FieldSessionPhase::field;
        cur_st->session.current.clock.remaining = 60u;
        cur_st->session.score = MatchScoreContext{1u, 1u, 0u};
        MatchStepResult step{};

        // Warmup 60 frames including shot_flight_pending so all ECS/replay pools are pre-allocated cleanly.
        for (std::uint64_t w = 1u; w <= 60u; ++w) {
            cur_st->last_sequence = w;
            cur_st->session.phase =
                ((w % 2u) == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->begin_frame();
            (void)rt->frame_scratch().allocate(1024u, 64u);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            cur_st->last_sequence = 100u + f;
            cur_st->session.current.field.ball_x = static_cast<std::uint8_t>((f % 180u) + 32u);
            cur_st->session.current.field.ball_y = 120u;
            cur_st->session.current.field.ball_owner = 10u;
            cur_st->session.phase =
                ((f % 90u) == 5u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            rt->begin_frame();
            (void)rt->frame_scratch().allocate(1024u, 64u);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        bridge.update_telemetry(snap);
        const std::string exp_rep = bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"export_fx_scene_json\",\"params\":{}}");
        const ClassicJsonParseResult exp_parsed = parse_classic_json(exp_rep);
        const ClassicJsonValue* exp_json =
            (exp_parsed.ok && exp_parsed.root.find("result") != nullptr)
                ? exp_parsed.root.find("result")->find("json")
                : nullptr;
        bool diff_ok = false;
        if (exp_json != nullptr) {
            std::string esc = "\"";
            for (const char c : exp_json->string_value) {
                if (c == '"') {
                    esc += "\\\"";
                } else if (c == '\\') {
                    esc += "\\\\";
                } else {
                    esc.push_back(c);
                }
            }
            esc.push_back('"');
            const std::string diff_rep = bridge.process_json_rpc_line(
                "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
                esc + "}}");
            diff_ok = (diff_rep.find("\"digest_match\":true") != std::string::npos) &&
                      (rt->current_telemetry_snapshot().arena_telemetry.fx_scene_digest ==
                       snap.arena_telemetry.fx_scene_digest);
        }

        rt->frame_scratch().reset();
        rt->frame_scratch().reset_peak_telemetry();
        rt->persistent_arena().reset_peak_telemetry();
        const SupervisoryTelemetrySnapshot after_reset = rt->current_telemetry_snapshot();

        Sprint13AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.scratch_peak = snap.arena_telemetry.scratch_peak_bytes;
        out.scratch_pct = snap.arena_telemetry.scratch_high_water_pct;
        out.match_peak = snap.arena_telemetry.match_arena_peak_bytes;
        out.rule_fires = rt->boss_event_dispatcher().telemetry().total_rule_fires;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;
        out.diff_match_ok = diff_ok;
        out.reset_cleared_ok =
            after_reset.arena_telemetry.scratch_peak_bytes == 0u &&
            after_reset.arena_telemetry.scratch_high_water_pct == 0.0f &&
            after_reset.arena_telemetry.match_arena_peak_bytes ==
                after_reset.arena_telemetry.match_arena_used_bytes;

        rt->shutdown();
        return out;
    };

    const Sprint13AOutcome s1 = run_s13a_30k();
    const Sprint13AOutcome s2 = run_s13a_30k();
    check(s1.allocs == 0u && s2.allocs == 0u,
        "Sprint 13 Wave A 30k arena high-water + FX scene loop performs strictly 0 heap allocations");
    check(s1.scratch_peak >= 1024u && s1.scratch_pct > 0.0f &&
          s1.scratch_peak == s2.scratch_peak &&
          s1.scratch_pct == s2.scratch_pct &&
          s1.match_peak == s2.match_peak,
        "Sprint 13 Wave A 30k loop produces bit-identical arena high-water marks");
    check(s1.rule_fires == s2.rule_fires && s1.digest_hex == s2.digest_hex,
        "Sprint 13 Wave A 30k loop produces bit-identical rule fires and fx_scene_digest");
    check(s1.diff_match_ok && s2.diff_match_ok,
        "Sprint 13 Wave A 30k loop diff_fx_scene matches live exported scene digest cleanly");
    check(s1.reset_cleared_ok && s2.reset_cleared_ok,
        "Sprint 13 Wave A 30k loop reset_peak_telemetry clears scratch peak and high_water_pct cleanly");

    std::cout << "[BENCH_SPRINT13_A_30K] run1_us=" << s1.elapsed_us
              << " run2_us=" << s2.elapsed_us
              << " allocs=" << s1.allocs
              << " scratch_peak=" << s1.scratch_peak
              << " scratch_pct=" << s1.scratch_pct
              << " match_peak=" << s1.match_peak
              << " rule_fires=" << s1.rule_fires
              << " digest=" << s1.digest_hex.data()
              << "\n";
}

void test_sprint13_wave_b_30k_preemption_and_arena_snapshot_reset_benchmark() {
    struct Sprint13BOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rule_fires = 0u;
        std::uint64_t suppressed = 0u;
        std::uint64_t preempts = 0u;
        std::size_t match_peak = 0u;
        std::array<char, 17> digest_hex{};
    };

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    content->data->source_payload_sha256[0] = 0x42u;
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    auto prog = std::make_shared<ClassicProgressionContent>();
    auto routes = std::make_shared<ClassicOriginalResultRoutes>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{
            static_cast<std::uint8_t>(s + 1u),
            static_cast<std::uint8_t>(s * 2u),
            0x7Fu
        };
        prog->campaign_by_stage[s] = static_cast<std::uint8_t>(s / 6u);
        routes->loss_destination[s] = static_cast<std::uint8_t>(s);
        routes->win_event[s] = static_cast<std::uint8_t>(s + 10u);
    }
    content->data->classic_fixtures = catalog;
    content->data->classic_progression = prog;
    content->data->classic_result_routes = routes;

    auto run_s13b_30k = [&]() -> Sprint13BOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 13 B runtime initializes");
        check(rt->cache_match_content(*content), "Sprint 13 B initial 34-stage MatchArena build succeeds");

        const std::string pack_json =
            "{"
            "\"schema_version\":1,"
            "\"pitch_zones\":["
            "{\"id\":\"pz_lo\",\"min_x\":80,\"max_x\":240,\"min_y\":60,\"max_y\":180,\"archetype\":\"floodlight_surge\",\"priority\":5,\"cooldown_frames\":8},"
            "{\"id\":\"pz_hi\",\"min_x\":120,\"max_x\":230,\"min_y\":80,\"max_y\":160,\"archetype\":\"night_championship\",\"priority\":40,\"cooldown_frames\":8}"
            "],"
            "\"rules\":["
            "{\"id\":\"r_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"priority\":5,\"cooldown_frames\":6},"
            "{\"id\":\"r_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"weather_override\":\"fog_derby\",\"priority\":35,\"cooldown_frames\":10,\"once_per_half\":true}"
            "]"
            "}";
        std::string err;
        check(agy::parse_boss_event_rules_json(pack_json, rt->boss_event_dispatcher(), err),
            "Sprint 13 B multi-rule priority & zone pack loads cleanly");

        auto cur_st = std::make_unique<MatchRuntimeState>();
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        cur_st->session.special_move_context = sm;
        cur_st->session.current.clock.remaining = 120u;
        cur_st->session.current.field.ball_owner = 10u;
        MatchStepResult step{};

        // Warmup 120 frames + ECS burst capacity pre-saturation covering multi-rule priority dispatch,
        // period re-arm, reset_fx_scene, and MatchArena reset/snapshot before measuring 0-alloc 30k loop.
        ParticleEmitter2D pre_burst{};
        pre_burst.lifetime_sec = 1.0f;
        pre_burst.size_px = 2.0f;
        pre_burst.additive = true;
        rt->ecs().spawn_particle_burst(128.0f, 120.0f, 1024u, pre_burst);
        for (int s = 0; s < 32; ++s) {
            rt->ecs().spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 32.0f, 1.0f, 0xFFFFFFFFu);
        }
        ClassicShaderPreset dummy_shader = rt->active_shader();
        SupervisoryCommand reset_cmd{};
        reset_cmd.kind = SupervisoryCommandKind::reset_fx_scene;
        for (std::uint64_t w = 1u; w <= 120u; ++w) {
            cur_st->last_sequence = w;
            cur_st->session.phase =
                ((w % 2u) == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            cur_st->session.current.field.ball_x =
                static_cast<std::uint8_t>((w % 4u == 0u) ? 160u : 40u);
            cur_st->session.current.field.ball_y = 120u;
            if ((w % 30u) == 0u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    static_cast<ClassicMatchPeriod>((w / 30u) % 4u);
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            (void)rt->frame_scratch().allocate(512u, 64u);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        (void)apply_supervisory_command(reset_cmd, rt->ecs(), nullptr, dummy_shader, false);
        rt->frame_scratch().reset();
        rt->frame_scratch().reset_peak_telemetry();
        rt->persistent_arena().reset_match();
        check(rt->persistent_arena().build_stage_slice_cache(*content) != nullptr,
            "Sprint 13 B warmup rebuilds persistent stage slice cache");

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            cur_st->last_sequence = 100u + f;
            cur_st->session.phase =
                ((f % 3u) == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            cur_st->session.current.field.ball_x =
                static_cast<std::uint8_t>(((f % 40u) < 20u) ? 160u : 40u);
            cur_st->session.current.field.ball_y = 120u;
            if ((f % 3000u) == 0u) {
                const std::uint8_t idx = static_cast<std::uint8_t>((f / 3000u) % 5u);
                step.period_resolution = ClassicPeriodResolution{};
                if (idx == 4u) {
                    step.period_resolution->action = ClassicPeriodActionKind::start_penalty_shootout;
                } else {
                    step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                    step.period_resolution->next_period = static_cast<ClassicMatchPeriod>(idx);
                }
            } else {
                step.period_resolution.reset();
            }

            rt->begin_frame();
            (void)rt->frame_scratch().allocate(1024u, 64u);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);

            if ((f % 1000u) == 0u) {
                (void)apply_supervisory_command(reset_cmd, rt->ecs(), nullptr, dummy_shader, false);
                rt->frame_scratch().reset();
                rt->frame_scratch().reset_peak_telemetry();
                rt->persistent_arena().reset_match();
                (void)rt->persistent_arena().build_stage_slice_cache(*content);
                (void)make_arena_budget_snapshot(rt->frame_scratch(), rt->persistent_arena(), 0u);
            }
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint13BOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rule_fires = snap.script_hooks.total_rule_fires;
        out.suppressed = snap.script_hooks.suppressed_cooldown_count;
        out.preempts = snap.script_hooks.priority_preempt_count;
        out.match_peak = snap.arena_telemetry.match_arena_peak_bytes;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        rt->shutdown();
        return out;
    };

    const Sprint13BOutcome b1 = run_s13b_30k();
    const Sprint13BOutcome b2 = run_s13b_30k();
    check(b1.allocs == 0u && b2.allocs == 0u,
        "Sprint 13 Wave B 30k preemption + reset_fx_scene + MatchArena snapshot/reset loop performs 0 heap allocations");
    check(b1.rule_fires > 0u && b1.suppressed > 0u && b1.preempts > 0u && b1.match_peak > 0u,
        "Sprint 13 Wave B 30k loop actively exercises multi-rule fires, cooldown suppression, preemption, and MatchArena peak tracking");
    check(b1.rule_fires == b2.rule_fires &&
          b1.suppressed == b2.suppressed &&
          b1.preempts == b2.preempts &&
          b1.match_peak == b2.match_peak &&
          b1.digest_hex == b2.digest_hex,
        "Sprint 13 Wave B 30k loop yields bit-identical rule, suppression, preemption, MatchArena peak, and digest outcomes");

    std::cout << "[BENCH_SPRINT13_B_30K] run1_us=" << b1.elapsed_us
              << " run2_us=" << b2.elapsed_us
              << " allocs=" << b1.allocs
              << " rule_fires=" << b1.rule_fires
              << " suppressed=" << b1.suppressed
              << " preempts=" << b1.preempts
              << " match_peak=" << b1.match_peak
              << " digest=" << b1.digest_hex.data()
              << "\n";
}

void test_sprint13_wave_c_30k_stage_cache_lighting_uniforms_fog_derby_benchmark() {
    struct Sprint13COutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t cache_hits = 0u;
        std::uint64_t stage_switches = 0u;
        std::uint64_t poll_count = 0u;
        std::array<char, 17> digest_hex{};
    };

    std::filesystem::path showcase_path;
    for (const auto& cand : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_path = cand;
            break;
        }
    }
    check(!showcase_path.empty(), "examples/rebirth_showcase_kit found for Sprint 13 C benchmark");

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{
            static_cast<std::uint8_t>(s + 1u),
            static_cast<std::uint8_t>(s * 3u)
        };
    }
    content->data->classic_fixtures = catalog;

    auto run_s13c_30k = [&]() -> Sprint13COutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.hot_reload_poll_interval_ms = 1000000u;
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 13 C runtime initializes");
        check(rt->cache_match_content(*content), "Sprint 13 C 34-stage MatchStageSliceCache builds cleanly");
        std::string attach_err;
        check(rt->attach_mod_pack(showcase_path, attach_err, 1000u) && attach_err.empty(),
            "Sprint 13 C attaches showcase kit at t=1000ms");

        LightingSchedule sched{};
        sched.enabled = true;
        sched.count = 3u;
        sched.keyframes[0] = LightingKeyframe{0u, 1.0f, 0.95f, 0.88f, 1.0f, 0.8f, 0.0f};
        sched.keyframes[1] = LightingKeyframe{50u, 0.85f, 0.72f, 0.62f, 0.90f, 1.1f, 0.4f};
        sched.keyframes[2] = LightingKeyframe{100u, 0.55f, 0.60f, 0.78f, 0.75f, 1.4f, 0.7f};
        rt->ecs().set_lighting_schedule(sched, true);

        // Pre-construct POD supervisory command outside 0-alloc measurement window (avoids Debug STL container proxy allocs).
        SupervisoryCommand su_cmd{};
        su_cmd.kind = SupervisoryCommandKind::set_shader_uniforms;
        ClassicShaderPreset dummy_shader = rt->active_shader();

        auto cur_st = std::make_unique<MatchRuntimeState>();
        cur_st->session.phase = FieldSessionPhase::field;
        cur_st->session.current.clock.remaining = 120u;
        MatchStepResult step{};

        // Warmup 60 frames covering stage cache lookups, fog_derby + night_championship floodlights/particles,
        // LightingSchedule, set_shader_uniforms, and watcher skip.
        ParticleEmitter2D pre_p{};
        pre_p.lifetime_sec = 1.0f;
        pre_p.size_px = 2.0f;
        pre_p.additive = true;
        rt->ecs().spawn_particle_burst(128.0f, 120.0f, 1024u, pre_p);
        for (std::uint64_t w = 1u; w <= 60u; ++w) {
            cur_st->last_sequence = w;
            (void)rt->persistent_arena().find_stage_slice(static_cast<std::uint8_t>(w % kMatchStageSliceCount));
            const StadiumWeatherKind wk =
                ((w % 2u) == 0u) ? StadiumWeatherKind::fog_derby : StadiumWeatherKind::night_championship;
            (void)rt->ecs().apply_weather_effect(wk, 0.85f, true);
            rt->ecs().apply_lighting_schedule_progress(static_cast<float>(w % 101u), true);
            su_cmd.shader_tuning.bloom_boost = 0.5f + 0.01f * static_cast<float>(w % 50u);
            su_cmd.shader_tuning.vignette_strength = 0.25f;
            su_cmd.shader_tuning.grade_warmth = -0.10f;
            (void)apply_supervisory_command(su_cmd, rt->ecs(), nullptr, dummy_shader, false);
            rt->begin_frame();
            rt->tick(1100u + (w % 100u));
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        rt->persistent_arena().reset_stage_cache_telemetry();
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            cur_st->last_sequence = 100u + f;
            (void)rt->persistent_arena().find_stage_slice(
                static_cast<std::uint8_t>(f % kMatchStageSliceCount));
            if ((f % 300u) == 0u) {
                const StadiumWeatherKind wk =
                    ((f / 300u) % 2u == 0u)
                        ? StadiumWeatherKind::fog_derby
                        : StadiumWeatherKind::night_championship;
                (void)rt->ecs().apply_weather_effect(wk, 0.85f, true);
            }
            rt->ecs().apply_lighting_schedule_progress(static_cast<float>(f % 101u), true);
            su_cmd.shader_tuning.bloom_boost = 0.4f + 0.01f * static_cast<float>(f % 100u);
            su_cmd.shader_tuning.vignette_strength = 0.35f;
            su_cmd.shader_tuning.grade_warmth = 0.05f;
            (void)apply_supervisory_command(su_cmd, rt->ecs(), nullptr, dummy_shader, false);

            rt->begin_frame();
            rt->tick(1200u + (f % 1000u));
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint13COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.cache_hits = snap.stage_cache.cache_hits;
        out.stage_switches = snap.stage_cache.stage_switches;
        out.poll_count = snap.hot_reload.poll_count;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        rt->shutdown();
        return out;
    };

    const Sprint13COutcome c1 = run_s13c_30k();
    const Sprint13COutcome c2 = run_s13c_30k();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 13 Wave C 30k StageCache + LightingSchedule + set_shader_uniforms + fog_derby loop performs strictly 0 heap allocations");
    check(c1.cache_hits == 30000u && c1.stage_switches == 30000u &&
          c1.cache_hits == c2.cache_hits &&
          c1.stage_switches == c2.stage_switches &&
          c1.poll_count == c2.poll_count &&
          c1.digest_hex == c2.digest_hex,
        "Sprint 13 Wave C 30k loop produces bit-identical stage cache telemetry, poll_count, and fx_scene_digest");

    std::cout << "[BENCH_SPRINT13_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " cache_hits=" << c1.cache_hits
              << " stage_switches=" << c1.stage_switches
              << " poll_count=" << c1.poll_count
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint13_wave_d_full_stack_30k_soak() {
    struct Sprint13DOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t cache_hits = 0u;
        std::uint64_t stage_switches = 0u;
        std::uint64_t rule_fires = 0u;
        std::uint64_t suppressed = 0u;
        std::uint64_t preempts = 0u;
        std::size_t match_peak = 0u;
        std::array<char, 17> digest_hex{};
        bool bridge_sync_ok = false;
    };

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{
            static_cast<std::uint8_t>(s + 1u),
            static_cast<std::uint8_t>(s * 5u),
            0x9Du
        };
    }
    content->data->classic_fixtures = catalog;

    auto run_s13d_30k = [&]() -> Sprint13DOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 13 D runtime initializes");
        check(rt->cache_match_content(*content), "Sprint 13 D caches all 34 stage slices");

        LightingSchedule sched{};
        sched.enabled = true;
        sched.count = 3u;
        sched.keyframes[0] = LightingKeyframe{0u, 1.0f, 0.96f, 0.90f, 1.0f, 0.8f, 0.0f};
        sched.keyframes[1] = LightingKeyframe{50u, 0.90f, 0.72f, 0.56f, 0.88f, 1.15f, 0.35f};
        sched.keyframes[2] = LightingKeyframe{100u, 0.52f, 0.60f, 0.84f, 0.72f, 1.45f, 0.70f};
        rt->ecs().set_lighting_schedule(sched, true);

        const std::string pack_json =
            "{"
            "\"schema_version\":1,"
            "\"pitch_zones\":["
            "{\"id\":\"wd_z_lo\",\"min_x\":90,\"max_x\":230,\"min_y\":60,\"max_y\":180,\"archetype\":\"floodlight_surge\",\"priority\":5,\"cooldown_frames\":10},"
            "{\"id\":\"wd_z_hi\",\"min_x\":120,\"max_x\":220,\"min_y\":80,\"max_y\":160,\"archetype\":\"night_championship\",\"priority\":40,\"cooldown_frames\":10}"
            "],"
            "\"rules\":["
            "{\"id\":\"wd_r_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"priority\":10,\"cooldown_frames\":6},"
            "{\"id\":\"wd_r_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"weather_override\":\"fog_derby\",\"priority\":45,\"cooldown_frames\":8,\"once_per_half\":true}"
            "]"
            "}";
        std::string err;
        check(agy::parse_boss_event_rules_json(pack_json, rt->boss_event_dispatcher(), err),
            "Sprint 13 D full-stack rule & zone pack parsed");

        // Pre-construct POD supervisory commands & saturate ECS pools cleanly before 0-alloc window.
        SupervisoryCommand su_cmd{};
        su_cmd.kind = SupervisoryCommandKind::set_shader_uniforms;
        SupervisoryCommand reset_cmd{};
        reset_cmd.kind = SupervisoryCommandKind::reset_fx_scene;
        ClassicShaderPreset dummy_shader = rt->active_shader();

        ParticleEmitter2D pre_burst{};
        pre_burst.lifetime_sec = 1.0f;
        pre_burst.size_px = 2.0f;
        pre_burst.additive = true;
        rt->ecs().spawn_particle_burst(128.0f, 120.0f, 1024u, pre_burst);
        for (int s = 0; s < 32; ++s) {
            rt->ecs().spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 32.0f, 1.0f, 0xFFFFFFFFu);
        }

        auto cur_st = std::make_unique<MatchRuntimeState>();
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);
        cur_st->session.special_move_context = sm;
        cur_st->session.current.clock.remaining = 120u;
        cur_st->session.current.field.ball_owner = 10u;
        MatchStepResult step{};

        // Warmup covering all 8 weathers, 34 stage slice lookups, priority dispatch, period transitions, and reset_fx_scene.
        for (std::uint64_t w = 1u; w <= 80u; ++w) {
            cur_st->last_sequence = w;
            (void)rt->persistent_arena().find_stage_slice(static_cast<std::uint8_t>(w % kMatchStageSliceCount));
            const StadiumWeatherKind wk = static_cast<StadiumWeatherKind>(w % kStadiumWeatherKindCount);
            (void)rt->ecs().apply_weather_effect(wk, 0.9f, true);
            rt->ecs().apply_lighting_schedule_progress(static_cast<float>(w % 101u), true);
            cur_st->session.phase =
                ((w % 2u) == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            cur_st->session.current.field.ball_x =
                static_cast<std::uint8_t>((w % 4u == 0u) ? 160u : 40u);
            cur_st->session.current.field.ball_y = 120u;
            if ((w % 20u) == 0u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    static_cast<ClassicMatchPeriod>((w / 20u) % 4u);
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            (void)rt->frame_scratch().allocate(1024u, 64u);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        (void)apply_supervisory_command(reset_cmd, rt->ecs(), nullptr, dummy_shader, false);
        rt->frame_scratch().reset();
        rt->frame_scratch().reset_peak_telemetry();
        rt->persistent_arena().reset_stage_cache_telemetry();
        rt->persistent_arena().reset_match();
        check(rt->persistent_arena().build_stage_slice_cache(*content) != nullptr,
            "Sprint 13 D warmup rebuilds 34-stage slice cache cleanly");

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            cur_st->last_sequence = 200u + f;
            (void)rt->persistent_arena().find_stage_slice(
                static_cast<std::uint8_t>(f % kMatchStageSliceCount));
            if ((f % 360u) == 0u) {
                const StadiumWeatherKind wk =
                    static_cast<StadiumWeatherKind>((f / 360u) % kStadiumWeatherKindCount);
                (void)rt->ecs().apply_weather_effect(wk, 0.85f, true);
            }
            rt->ecs().apply_lighting_schedule_progress(static_cast<float>(f % 101u), true);
            su_cmd.shader_tuning.bloom_boost = 0.35f + 0.01f * static_cast<float>(f % 100u);
            su_cmd.shader_tuning.vignette_strength = 0.30f;
            su_cmd.shader_tuning.grade_warmth = -0.10f;
            (void)apply_supervisory_command(su_cmd, rt->ecs(), nullptr, dummy_shader, false);

            cur_st->session.phase =
                ((f % 4u) == 1u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            cur_st->session.current.field.ball_x =
                static_cast<std::uint8_t>(((f % 40u) < 20u) ? 160u : 40u);
            cur_st->session.current.field.ball_y = 120u;
            if ((f % 6120u) == 0u) {
                const std::uint8_t p_idx = static_cast<std::uint8_t>((f / 6120u) % 5u);
                step.period_resolution = ClassicPeriodResolution{};
                if (p_idx == 4u) {
                    step.period_resolution->action = ClassicPeriodActionKind::start_penalty_shootout;
                } else {
                    step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                    step.period_resolution->next_period = static_cast<ClassicMatchPeriod>(p_idx);
                }
            } else {
                step.period_resolution.reset();
            }

            rt->begin_frame();
            (void)rt->frame_scratch().allocate(1024u, 64u);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);

            if ((f % 1500u) == 0u) {
                (void)apply_supervisory_command(reset_cmd, rt->ecs(), nullptr, dummy_shader, false);
                rt->frame_scratch().reset();
                rt->frame_scratch().reset_peak_telemetry();
                rt->persistent_arena().reset_match();
                (void)rt->persistent_arena().build_stage_slice_cache(*content);
                (void)make_arena_budget_snapshot(rt->frame_scratch(), rt->persistent_arena(), 0u);
            }
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        SupervisoryBridge bridge(0u, false);
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge.set_match_persistent_arena(&rt->persistent_arena());
        bridge.update_telemetry(snap);

        const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}"));
        const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
        const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        bool sync_ok = false;
        if (p_tel.ok && p_sum.ok && p_exp.ok) {
            const ClassicJsonValue* rt_res = p_tel.root.find("result");
            const ClassicJsonValue* rs_res = p_sum.root.find("result");
            const ClassicJsonValue* re_res = p_exp.root.find("result");
            const ClassicJsonValue* exp_j = re_res != nullptr ? re_res->find("json") : nullptr;
            if (rt_res != nullptr && rs_res != nullptr && exp_j != nullptr) {
                std::string esc = "\"";
                for (const char c : exp_j->string_value) {
                    if (c == '"') {
                        esc += "\\\"";
                    } else if (c == '\\') {
                        esc += "\\\\";
                    } else {
                        esc.push_back(c);
                    }
                }
                esc.push_back('"');
                const ClassicJsonParseResult p_diff = parse_classic_json(bridge.process_json_rpc_line(
                    "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
                    esc + "}}"));
                sync_ok = p_diff.ok &&
                          p_diff.root.find("result") != nullptr &&
                          p_diff.root.find("result")->find("digest_match")->bool_value == true &&
                          rt_res->find("stage_cache")->find("cache_hits")->int_value == 30600 &&
                          rs_res->find("stage_cache")->find("cache_hits")->int_value == 30600;
            }
        }

        Sprint13DOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.cache_hits = snap.stage_cache.cache_hits;
        out.stage_switches = snap.stage_cache.stage_switches;
        out.rule_fires = snap.script_hooks.total_rule_fires;
        out.suppressed = snap.script_hooks.suppressed_cooldown_count;
        out.preempts = snap.script_hooks.priority_preempt_count;
        out.match_peak = snap.arena_telemetry.match_arena_peak_bytes;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;
        out.bridge_sync_ok = sync_ok;

        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint13DOutcome d1 = run_s13d_30k();
    const Sprint13DOutcome d2 = run_s13d_30k();
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 13 Wave D full-stack 30,600-frame soak executes strictly 0 heap allocations");
    check(d1.cache_hits == 30600u && d1.stage_switches == 30600u &&
          d1.rule_fires > 0u && d1.suppressed > 0u && d1.preempts > 0u &&
          d1.match_peak > 0u &&
          d1.bridge_sync_ok && d2.bridge_sync_ok &&
          d1.cache_hits == d2.cache_hits &&
          d1.stage_switches == d2.stage_switches &&
          d1.rule_fires == d2.rule_fires &&
          d1.suppressed == d2.suppressed &&
          d1.preempts == d2.preempts &&
          d1.match_peak == d2.match_peak &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 13 Wave D full-stack 30,600-frame soak yields bit-identical stage_cache, rule_diagnostics, arena peak, diff parity, and digest");

    std::cout << "[BENCH_SPRINT13_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " cache_hits=" << d1.cache_hits
              << " rule_fires=" << d1.rule_fires
              << " suppressed=" << d1.suppressed
              << " preempts=" << d1.preempts
              << " match_peak=" << d1.match_peak
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint14_wave_a_shader_morph_ambient_rig_30k() {
    struct Sprint14AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t morph_cycles = 0u;
        std::uint64_t settled_checks = 0u;
        std::uint64_t rig_transitions = 0u;
        std::array<char, 17> digest_hex{};
    };

    auto run_s14a_30k = []() -> Sprint14AOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 14 A runtime initializes cleanly");

        auto cur_st = std::make_unique<MatchRuntimeState>();
        cur_st->session.phase = FieldSessionPhase::field;
        cur_st->session.current.clock.remaining = 60u;
        MatchStepResult step{};

        // Warmup all 8 weather presets (including 4 floodlight slots), particles, and morph pools.
        for (std::uint64_t w = 1u; w <= 60u; ++w) {
            cur_st->last_sequence = w;
            if (w <= kStadiumWeatherKindCount) {
                check(rt->trigger_weather_effect(
                          static_cast<StadiumWeatherKind>(w - 1u), 0.90f),
                    "Sprint 14 A warmup weather preset activates");
            }
            if (w == 1u) {
                check(rt->set_shader_tuning(ShaderUniformTuning{1.0f, 0.5f, 0.25f}, 30u),
                    "Sprint 14 A warmup morph activates");
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        std::uint64_t morph_cycles = 0u;
        std::uint64_t settled_checks = 0u;
        std::uint64_t rig_transitions = 0u;
        ShaderUniformTuning active_target{};

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            cur_st->last_sequence = 100u + f;
            const std::uint64_t slot = (f - 1u) % 100u;
            if (slot == 0u) {
                const std::uint64_t cyc = (f - 1u) / 100u;
                const float frac = static_cast<float>(cyc % 5u) * 0.25f;
                active_target = ShaderUniformTuning{
                    0.40f + frac * 1.40f,
                    0.15f + frac * 0.70f,
                    -0.60f + frac * 1.20f
                };
                const std::uint32_t dur = (cyc % 3u == 0u) ? 60u : 80u;
                (void)rt->set_shader_tuning(active_target, dur);
                ++morph_cycles;

                const StadiumWeatherKind wk =
                    static_cast<StadiumWeatherKind>(cyc % kStadiumWeatherKindCount);
                (void)rt->trigger_weather_effect(wk, 0.90f);
                ++rig_transitions;
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);

            if (slot == 90u) {
                const ShaderUniformTuning live_u = rt->shader_tuning();
                check(!rt->shader_morph_summary().active &&
                      live_u.bloom_boost == active_target.bloom_boost &&
                      live_u.vignette_strength == active_target.vignette_strength &&
                      live_u.grade_warmth == active_target.grade_warmth,
                    "Sprint 14 A 30k morph settles bit-identically with zero float drift");
                ++settled_checks;
            }
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint14AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.morph_cycles = morph_cycles;
        out.settled_checks = settled_checks;
        out.rig_transitions = rig_transitions;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        rt->shutdown();
        return out;
    };

    const Sprint14AOutcome o1 = run_s14a_30k();
    const Sprint14AOutcome o2 = run_s14a_30k();
    check(o1.allocs == 0u && o2.allocs == 0u,
        "Sprint 14 Wave A 30k shader morph + ambient rig soak executes strictly 0 heap allocations");
    check(o1.morph_cycles == 300u &&
          o1.settled_checks == 300u &&
          o1.rig_transitions == 300u &&
          o1.morph_cycles == o2.morph_cycles &&
          o1.settled_checks == o2.settled_checks &&
          o1.rig_transitions == o2.rig_transitions &&
          o1.digest_hex == o2.digest_hex,
        "Sprint 14 Wave A 30k soak produces bit-identical deterministic settle counts and fx_scene_digest");

    std::cout << "[BENCH_SPRINT14_A_30K] run1_us=" << o1.elapsed_us
              << " run2_us=" << o2.elapsed_us
              << " allocs=" << o1.allocs
              << " settled_checks=" << o1.settled_checks
              << " rig_transitions=" << o1.rig_transitions
              << " digest=" << o1.digest_hex.data()
              << "\n";
}

void test_sprint14_wave_b_ambient_rig_morph_scene_roundtrip_30k() {
    struct Sprint14BOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rig_settles = 0u;
        std::array<char, 17> digest_hex{};
        std::uint64_t exported_json_hash = 0u;
        bool roundtrip_ok = false;
    };

    auto fnv1a_text = [](std::string_view sv) noexcept {
        std::uint64_t h = 14695981039346656037ULL;
        for (const unsigned char ch : sv) {
            h ^= ch;
            h *= 1099511628211ULL;
        }
        return h;
    };

    auto run_s14b_30k = [&]() -> Sprint14BOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 14 B runtime initializes cleanly");

        SupervisoryBridge bridge(0u, false);
        bridge.set_presentation_ecs(&rt->ecs());
        bridge.set_boss_event_dispatcher(&rt->boss_event_dispatcher());

        auto cur_st = std::make_unique<MatchRuntimeState>();
        cur_st->session.phase = FieldSessionPhase::field;
        cur_st->session.current.clock.remaining = 60u;
        MatchStepResult step{};

        // Warmup all 8 weather presets, 4 ambient rigs, and morph slots before 0-alloc measurement.
        for (std::uint64_t w = 1u; w <= 60u; ++w) {
            cur_st->last_sequence = w;
            if (w <= kStadiumWeatherKindCount) {
                (void)rt->trigger_weather_effect(static_cast<StadiumWeatherKind>(w - 1u), 0.90f);
            }
            if (w <= kAmbientLightRigPresetCount) {
                const AmbientLightRigPresetId rid = static_cast<AmbientLightRigPresetId>(w - 1u);
                const AmbientLightRigPreset rp = make_ambient_light_rig_preset(rid);
                EnvironmentLightingState ev{};
                ev.ambient_r = rp.ambient_r;
                ev.ambient_g = rp.ambient_g;
                ev.ambient_b = rp.ambient_b;
                ev.ambient_intensity = rp.ambient_intensity;
                ev.desaturate = rp.desaturate;
                ev.vignette_boost = rp.vignette_boost;
                rt->ecs().apply_environment_lighting(ev, true, rid, 10u, true);
                (void)rt->set_shader_tuning(ShaderUniformTuning{1.0f, 0.4f, 0.1f}, 10u);
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        std::uint64_t rig_settles = 0u;
        AmbientLightRigPresetId active_rig_id = AmbientLightRigPresetId::daylight;
        ShaderUniformTuning active_target{};

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            cur_st->last_sequence = 100u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                const std::uint64_t cyc = (f - 1u) / 60u;
                active_rig_id = static_cast<AmbientLightRigPresetId>(cyc % kAmbientLightRigPresetCount);
                const AmbientLightRigPreset rp = make_ambient_light_rig_preset(active_rig_id);
                EnvironmentLightingState ev{};
                ev.ambient_r = rp.ambient_r;
                ev.ambient_g = rp.ambient_g;
                ev.ambient_b = rp.ambient_b;
                ev.ambient_intensity = rp.ambient_intensity;
                ev.desaturate = rp.desaturate;
                ev.vignette_boost = rp.vignette_boost;
                rt->ecs().apply_environment_lighting(ev, true, active_rig_id, 40u, true);

                const float frac = static_cast<float>(cyc % 5u) * 0.25f;
                active_target = ShaderUniformTuning{
                    0.30f + frac * 1.30f,
                    0.10f + frac * 0.70f,
                    -0.50f + frac * 1.00f
                };
                (void)rt->set_shader_tuning(active_target, 40u);
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*cur_st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);

            if (slot == 45u) {
                const AmbientLightRigPreset settled_rig = rt->ambient_light_rig();
                const AmbientLightRigPreset exp_rp = make_ambient_light_rig_preset(active_rig_id);
                const ShaderUniformTuning live_u = rt->shader_tuning();
                check(settled_rig.id == active_rig_id &&
                      settled_rig.ambient_r == exp_rp.ambient_r &&
                      !rt->shader_morph_summary().active &&
                      live_u.bloom_boost == active_target.bloom_boost &&
                      live_u.vignette_strength == active_target.vignette_strength &&
                      live_u.grade_warmth == active_target.grade_warmth,
                    "Sprint 14 B 30k morphs settle bit-identically onto target ambient rig and uniforms");
                ++rig_settles;
            }
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        bridge.update_telemetry(snap);
        const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* r_exp = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const ClassicJsonValue* j_exp = (r_exp != nullptr) ? r_exp->find("json") : nullptr;
        bool rt_ok = false;
        std::uint64_t j_hash = 0u;
        if (j_exp != nullptr && j_exp->type == ClassicJsonType::string) {
            j_hash = fnv1a_text(j_exp->string_value);
            std::string esc = "\"";
            for (const char c : j_exp->string_value) {
                if (c == '"') {
                    esc += "\\\"";
                } else if (c == '\\') {
                    esc += "\\\\";
                } else {
                    esc.push_back(c);
                }
            }
            esc.push_back('"');
            const ClassicJsonParseResult p_diff = parse_classic_json(bridge.process_json_rpc_line(
                "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
                esc + "}}"));
            const ClassicJsonValue* rd = p_diff.ok ? p_diff.root.find("result") : nullptr;
            const ClassicJsonValue* dm = (rd != nullptr) ? rd->find("digest_match") : nullptr;
            const ClassicJsonValue* arc = (rd != nullptr) ? rd->find("ambient_rig_changed") : nullptr;
            const ClassicJsonValue* smc = (rd != nullptr) ? rd->find("shader_morph_changed") : nullptr;
            rt_ok = (dm != nullptr && dm->bool_value &&
                     arc != nullptr && !arc->bool_value &&
                     smc != nullptr && !smc->bool_value);
        }

        Sprint14BOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rig_settles = rig_settles;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;
        out.exported_json_hash = j_hash;
        out.roundtrip_ok = rt_ok;

        bridge.stop();
        rt->shutdown();
        return out;
    };

    const Sprint14BOutcome b1 = run_s14b_30k();
    const Sprint14BOutcome b2 = run_s14b_30k();
    check(b1.allocs == 0u && b2.allocs == 0u,
        "Sprint 14 Wave B 30k ambient_rig + shader_morph soak executes strictly 0 heap allocations");
    check(b1.rig_settles == 500u &&
          b1.roundtrip_ok && b2.roundtrip_ok &&
          b1.rig_settles == b2.rig_settles &&
          b1.digest_hex == b2.digest_hex &&
          b1.exported_json_hash != 0u &&
          b1.exported_json_hash == b2.exported_json_hash,
        "Sprint 14 Wave B 30k soak yields bit-identical export hash, diff round-trip parity, and digest");

    std::cout << "[BENCH_SPRINT14_B_30K] run1_us=" << b1.elapsed_us
              << " run2_us=" << b2.elapsed_us
              << " allocs=" << b1.allocs
              << " rig_settles=" << b1.rig_settles
              << " digest=" << b1.digest_hex.data()
              << " exp_hash=" << std::hex << b1.exported_json_hash << std::dec
              << "\n";
}

void test_sprint14_wave_c_event_triggered_rig_morph_30k() {
    struct Sprint14COutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rig_transitions = 0u;
        std::uint64_t morph_triggers = 0u;
        std::uint64_t preempts = 0u;
        std::array<char, 17> digest_hex{};
    };

    auto run_s14c_30k = []() -> Sprint14COutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 14 C runtime initializes cleanly");

        const std::string pack_json =
            "{"
            "\"schema_version\":1,"
            "\"rules\":["
            "  {\"id\":\"c_shot_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":10,\"priority\":10,\"ambient_rig\":\"overcast_fog\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":0.5}},"
            "  {\"id\":\"c_shot_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":10,\"priority\":40,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":20,\"shader_uniforms\":{\"bloom_boost\":1.4,\"vignette_strength\":0.6,\"grade_warmth\":-0.3}},"
            "  {\"id\":\"c_whistle\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":0,\"priority\":30,\"ambient_rig\":\"daylight\",\"morph_frames\":12,\"shader_uniforms\":{\"bloom_boost\":0.2,\"vignette_strength\":0.1,\"grade_warmth\":0.0}}"
            "],"
            "\"pitch_zones\":["
            "  {\"id\":\"c_box\",\"min_x\":185,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"cooldown_frames\":10,\"archetype\":\"floodlight_surge\",\"ambient_rig\":\"sunset_amber\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":1.1,\"vignette_strength\":0.4,\"grade_warmth\":0.25}}"
            "]"
            "}";
        std::array<agy::BossEventRule, agy::kMaxBossEventRules> rules{};
        std::size_t rcount = 0u;
        LightingSchedule sched{};
        ParticleEmitterProfileTable emitters{};
        agy::PitchTriggerZoneTable zones{};
        agy::BossEventPackSceneSummary sum{};
        std::string err;
        check(agy::parse_boss_event_rules_json(
                  pack_json, rules, rcount, &sched, &emitters, &zones, &sum, err),
            "Sprint 14 C benchmark parses rule/zone pack cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules.data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};

        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        // Warmup 360 frames (4 full 90-frame cycles covering all step_sequence % 4 spotlight slots)
        // plus all weathers and ambient rigs before checking strictly 0 heap allocations.
        for (std::uint64_t w = 1u; w <= 360u; ++w) {
            st->last_sequence = w;
            if (w <= kStadiumWeatherKindCount) {
                (void)rt->trigger_weather_effect(static_cast<StadiumWeatherKind>(w - 1u), 0.90f);
            }
            if (w <= kAmbientLightRigPresetCount) {
                const AmbientLightRigPresetId rid = static_cast<AmbientLightRigPresetId>(w - 1u);
                const AmbientLightRigPreset rp = make_ambient_light_rig_preset(rid);
                EnvironmentLightingState ev{};
                ev.ambient_r = rp.ambient_r;
                ev.ambient_g = rp.ambient_g;
                ev.ambient_b = rp.ambient_b;
                ev.ambient_intensity = rp.ambient_intensity;
                rt->ecs().apply_environment_lighting(ev, true, rid, 6u, true);
            }
            const std::uint64_t wslot = (w - 1u) % 90u;
            st->session.phase = (wslot == 0u || (w >= 1u && w <= 8u))
                ? (((w % 2u) == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field)
                : FieldSessionPhase::field;
            if (st->session.phase == FieldSessionPhase::shot_flight_pending) {
                st->session.special_move_context = sm;
            } else {
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (wslot == 30u) ? 210u : 120u;
            st->session.current.field.ball_y = 120u;
            if (wslot == 60u || (w >= 9u && w <= 16u)) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 100u + f;
            const std::uint64_t slot = (f - 1u) % 90u;
            st->session.phase = (slot == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            if (slot == 0u) {
                st->session.special_move_context = sm;
            } else {
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 30u) ? 210u : 120u;
            st->session.current.field.ball_y = 120u;
            if (slot == 60u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const SupervisoryTelemetrySnapshot snap = rt->current_telemetry_snapshot();
        Sprint14COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rig_transitions = snap.script_hooks.ambient_rig_transitions;
        out.morph_triggers = snap.script_hooks.shader_morph_triggers;
        out.preempts = snap.script_hooks.priority_preempt_count;
        out.digest_hex = snap.arena_telemetry.fx_scene_digest;

        rt->shutdown();
        return out;
    };

    const Sprint14COutcome c1 = run_s14c_30k();
    const Sprint14COutcome c2 = run_s14c_30k();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 14 Wave C 30k event-triggered rig + morph soak executes strictly 0 heap allocations");
    check(c1.rig_transitions > 0u &&
          c1.morph_triggers > 0u &&
          c1.preempts > 0u &&
          c1.rig_transitions == c2.rig_transitions &&
          c1.morph_triggers == c2.morph_triggers &&
          c1.preempts == c2.preempts &&
          c1.digest_hex == c2.digest_hex,
        "Sprint 14 Wave C 30k soak yields bit-identical trigger telemetry and digest across runs");

    std::cout << "[BENCH_SPRINT14_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " rig_transitions=" << c1.rig_transitions
              << " morph_triggers=" << c1.morph_triggers
              << " preempts=" << c1.preempts
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint14_wave_d_full_stack_30k_soak() {
    struct Sprint14DOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t rig_transitions = 0u;
        std::uint64_t morph_triggers = 0u;
        std::uint64_t preempts = 0u;
        std::uint64_t hd2d_toggles = 0u;
        std::uint64_t gl_digest = 0u;
        std::array<char, 17> digest_hex{};
        bool diff_roundtrip_ok = false;
    };

    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"lighting_schedule\":["
        "  {\"progress_pct\":0,\"ambient_r\":1.0,\"ambient_g\":1.0,\"ambient_b\":1.0,\"ambient_intensity\":1.0,\"floodlight_scalar\":1.0,\"weather_tint_weight\":0.0},"
        "  {\"progress_pct\":100,\"ambient_r\":0.75,\"ambient_g\":0.82,\"ambient_b\":1.0,\"ambient_intensity\":0.90,\"floodlight_scalar\":1.25,\"weather_tint_weight\":0.40}"
        "],"
        "\"rules\":["
        "  {\"id\":\"d_shot_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":10,\"priority\":10,\"ambient_rig\":\"overcast_fog\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":0.5}},"
        "  {\"id\":\"d_shot_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":10,\"priority\":40,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":20,\"shader_uniforms\":{\"bloom_boost\":1.4,\"vignette_strength\":0.6,\"grade_warmth\":-0.3}},"
        "  {\"id\":\"d_whistle\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":0,\"priority\":30,\"ambient_rig\":\"daylight\",\"morph_frames\":12,\"shader_uniforms\":{\"bloom_boost\":0.2,\"vignette_strength\":0.1,\"grade_warmth\":0.0}}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"d_box_lo\",\"min_x\":185,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"cooldown_frames\":10,\"priority\":5,\"archetype\":\"floodlight_surge\",\"ambient_rig\":\"sunset_amber\",\"morph_frames\":14,\"shader_uniforms\":{\"bloom_boost\":1.1}},"
        "  {\"id\":\"d_box_hi\",\"min_x\":185,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"cooldown_frames\":10,\"priority\":25,\"archetype\":\"dusk_sunset\",\"ambient_rig\":\"sunset_amber\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":1.2,\"vignette_strength\":0.4,\"grade_warmth\":0.25}}"
        "]"
        "}";

    auto run_s14d_30k = [&](bool check_gl_parity) -> Sprint14DOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 14 D runtime initializes cleanly");

        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto sched = std::make_unique<LightingSchedule>();
        auto emitters = std::make_unique<ParticleEmitterProfileTable>();
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto sum = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string err;
        check(agy::parse_boss_event_rules_json(
                  pack_json, *rules, rcount, sched.get(), emitters.get(), zones.get(), sum.get(), err),
            "Sprint 14 D benchmark parses rule/zone/schedule pack cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);
        rt->ecs().set_lighting_schedule(*sched, true);

        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());

        ClassicShaderPreset dummy_shader =
            builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
        SupervisoryCommand cam_active_cmd{};
        cam_active_cmd.kind = SupervisoryCommandKind::set_hd2d_camera;
        cam_active_cmd.hd2d_camera = RenderPerspectiveCameraSpec{22.0f, 38.0f, 220.0f, 190.0f, 0.45f};
        SupervisoryCommand cam_ident_cmd{};
        cam_ident_cmd.kind = SupervisoryCommandKind::set_hd2d_camera;
        cam_ident_cmd.hd2d_camera = RenderPerspectiveCameraSpec{};
        SupervisoryCommand reset_fx_cmd{};
        reset_fx_cmd.kind = SupervisoryCommandKind::reset_fx_scene;
        SupervisoryCommand reset_prof_cmd{};
        reset_prof_cmd.kind = SupervisoryCommandKind::reset_profiler_metrics;

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        // Warmup 360 frames covering all 4 spotlight modulo slots, rules, zones, schedule, and HD-2D camera toggles.
        for (std::uint64_t w = 1u; w <= 360u; ++w) {
            st->last_sequence = w;
            if (w <= kStadiumWeatherKindCount) {
                (void)rt->trigger_weather_effect(static_cast<StadiumWeatherKind>(w - 1u), 0.90f);
            }
            if (w <= kAmbientLightRigPresetCount) {
                const AmbientLightRigPresetId rid = static_cast<AmbientLightRigPresetId>(w - 1u);
                const AmbientLightRigPreset rp = make_ambient_light_rig_preset(rid);
                EnvironmentLightingState ev{};
                ev.ambient_r = rp.ambient_r;
                ev.ambient_g = rp.ambient_g;
                ev.ambient_b = rp.ambient_b;
                ev.ambient_intensity = rp.ambient_intensity;
                rt->ecs().apply_environment_lighting(ev, true, rid, 6u, true);
            }
            rt->ecs().apply_lighting_schedule_progress(static_cast<float>(w % 101u), true);
            (void)apply_supervisory_command(
                ((w % 2u) == 0u) ? cam_active_cmd : cam_ident_cmd,
                rt->ecs(), nullptr, dummy_shader, false);

            const std::uint64_t wslot = (w - 1u) % 90u;
            st->session.phase = (wslot == 0u || (w >= 1u && w <= 8u))
                ? (((w % 2u) == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field)
                : FieldSessionPhase::field;
            if (st->session.phase == FieldSessionPhase::shot_flight_pending) {
                st->session.special_move_context = sm;
            } else {
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (wslot == 30u) ? 210u : 120u;
            st->session.current.field.ball_y = 120u;
            if (wslot == 60u || (w >= 9u && w <= 16u)) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.special_move_context.reset();
        (void)apply_supervisory_command(reset_fx_cmd, rt->ecs(), nullptr, dummy_shader, false);
        (void)apply_supervisory_command(reset_prof_cmd, rt->ecs(), nullptr, dummy_shader, false);
        rt->boss_event_dispatcher().reset();
        rt->ecs().set_lighting_schedule(*sched, true);

        std::uint64_t hd2d_toggles = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 100u + f;
            const std::uint64_t slot = (f - 1u) % 90u;
            rt->ecs().apply_lighting_schedule_progress(static_cast<float>(f % 101u), true);
            if (slot == 15u || slot == 75u) {
                (void)apply_supervisory_command(
                    (slot == 15u) ? cam_active_cmd : cam_ident_cmd,
                    rt->ecs(), nullptr, dummy_shader, false);
                ++hd2d_toggles;
            }
            if ((f % 10200u) == 0u) {
                (void)apply_supervisory_command(reset_fx_cmd, rt->ecs(), nullptr, dummy_shader, false);
                (void)apply_supervisory_command(reset_prof_cmd, rt->ecs(), nullptr, dummy_shader, false);
                rt->ecs().set_lighting_schedule(*sched, true);
            }
            st->session.phase = (slot == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            if (slot == 0u) {
                st->session.special_move_context = sm;
            } else {
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 30u) ? 210u : 120u;
            st->session.current.field.ball_y = 120u;
            if (slot == 60u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Verify export_fx_scene_json / diff_fx_scene symmetry & SW vs GL 3.3 Core parity.
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(rt->current_telemetry_snapshot());
        bridge->update_telemetry(*snap);
        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* r_exp = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const ClassicJsonValue* j_exp = (r_exp != nullptr) ? r_exp->find("json") : nullptr;
        bool diff_ok = false;
        if (j_exp != nullptr && j_exp->type == ClassicJsonType::string) {
            std::string esc = "\"";
            for (const char c : j_exp->string_value) {
                if (c == '"') {
                    esc += "\\\"";
                } else if (c == '\\') {
                    esc += "\\\\";
                } else {
                    esc.push_back(c);
                }
            }
            esc.push_back('"');
            const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
                "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
                esc + "}}"));
            const ClassicJsonValue* rd = p_diff.ok ? p_diff.root.find("result") : nullptr;
            const ClassicJsonValue* dm = (rd != nullptr) ? rd->find("digest_match") : nullptr;
            diff_ok = (dm != nullptr && dm->bool_value);
        }

        std::uint64_t gl_digest = rt->ecs().compute_fx_scene_digest();
        if (check_gl_parity) {
            auto sw_be = std::make_unique<SoftwareRenderBackend>();
            auto gl_be = std::make_unique<OpenGl33RenderBackend>();
            check(sw_be->initialize(256, 240, ClassicPixelFormat::rgba8888) &&
                  gl_be->initialize(256, 240, ClassicPixelFormat::rgba8888),
                "Sprint 14 D SW & GL33 parity backends initialize cleanly");
            rt->ecs().set_hd2d_camera(cam_active_cmd.hd2d_camera, true);
            rt->begin_frame();
            RenderCommandList parity_cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), parity_cmds, 256, 240);
            check(sw_be->execute(parity_cmds) && gl_be->execute(parity_cmds) &&
                  sw_be->last_perspective_camera().pitch_tilt_deg == 22.0f &&
                  gl_be->last_perspective_camera().pitch_tilt_deg == 22.0f,
                "Sprint 14 D SW & GL33 execute identical HD-2D perspective camera command");
            rt->end_frame(60.0);
            gl_digest = rt->ecs().compute_fx_scene_digest();
        }

        Sprint14DOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.rig_transitions = snap->script_hooks.ambient_rig_transitions;
        out.morph_triggers = snap->script_hooks.shader_morph_triggers;
        out.preempts = snap->script_hooks.priority_preempt_count;
        out.hd2d_toggles = hd2d_toggles;
        out.gl_digest = gl_digest;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.diff_roundtrip_ok = diff_ok;

        bridge->stop();
        rt->shutdown();
        return out;
    };

    const Sprint14DOutcome d1 = run_s14d_30k(true);
    const Sprint14DOutcome d2 = run_s14d_30k(true);
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 14 Wave D 30,600-frame full-stack soak executes strictly 0 heap allocations");
    check(d1.rig_transitions > 0u &&
          d1.morph_triggers > 0u &&
          d1.preempts > 0u &&
          d1.hd2d_toggles > 0u &&
          d1.diff_roundtrip_ok && d2.diff_roundtrip_ok &&
          d1.rig_transitions == d2.rig_transitions &&
          d1.morph_triggers == d2.morph_triggers &&
          d1.preempts == d2.preempts &&
          d1.hd2d_toggles == d2.hd2d_toggles &&
          d1.gl_digest == d2.gl_digest &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 14 Wave D 30,600-frame full-stack soak yields bit-identical telemetry, diff parity, and digest across runs");

    std::cout << "[BENCH_SPRINT14_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " rig_transitions=" << d1.rig_transitions
              << " morph_triggers=" << d1.morph_triggers
              << " preempts=" << d1.preempts
              << " hd2d_toggles=" << d1.hd2d_toggles
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint15_wave_a_hd2d_dof_pipeline_30k() {
    struct Sprint15AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t hd2d_frames = 0u;
        std::uint64_t rig_transitions = 0u;
        std::array<char, 17> digest_hex{};
        bool gl_verified = false;
    };

    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"s15_shot\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":10,\"priority\":30,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":1.3}}"
        "],"
        "\"hd2d_camera\":{\"active\":true,\"pitch_tilt_deg\":24.0,\"fov_deg\":40.0,\"camera_height\":210.0,\"dof_focal_distance\":185.0,\"dof_strength\":0.65}"
        "}";

    auto run_s15a_30k = [&]() -> Sprint15AOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 15 A runtime initializes cleanly");

        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto sched = std::make_unique<LightingSchedule>();
        auto emitters = std::make_unique<ParticleEmitterProfileTable>();
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto sum = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string err;
        check(agy::parse_boss_event_rules_json(
                  pack_json, *rules, rcount, sched.get(), emitters.get(), zones.get(), sum.get(), err),
            "Sprint 15 A parses rule + hd2d_camera pack cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        apply_boss_scene_summary_to_ecs(*sum, rt->ecs(), true);

        const RenderPerspectiveCameraSpec active_cam = sum->hd2d_camera;
        const RenderPerspectiveCameraSpec ident_cam{};
        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        // Warmup 120 frames covering all 4 (last_sequence % 4) spotlight slots and HD-2D toggles.
        for (std::uint64_t w = 1u; w <= 120u; ++w) {
            st->last_sequence = w;
            const bool fire_shot = (w <= 60u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            st->session.phase = fire_shot ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            if (st->session.phase == FieldSessionPhase::shot_flight_pending) {
                st->session.special_move_context = sm;
            } else {
                st->session.special_move_context.reset();
            }
            rt->ecs().set_hd2d_camera(((w % 3u) == 0u) ? active_cam : ident_cam, true);
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t hd2d_frames = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 200u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            const bool want_hd2d = (slot < 30u);
            if (slot == 0u || slot == 30u) {
                rt->ecs().set_hd2d_camera(want_hd2d ? active_cam : ident_cam, true);
            }
            if (want_hd2d) {
                ++hd2d_frames;
            }
            st->session.phase = (slot == 0u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            if (slot == 0u) {
                st->session.special_move_context = sm;
            } else {
                st->session.special_move_context.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        auto gl_be = std::make_unique<OpenGl33RenderBackend>();
        check(gl_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 15 A GL33 backend initializes cleanly");
        rt->ecs().set_hd2d_camera(active_cam, true);
        rt->begin_frame();
        RenderCommandList gl_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), gl_cmds, 128, 128);
        check(gl_be->execute(gl_cmds) &&
              gl_be->last_perspective_camera().pitch_tilt_deg == 24.0f &&
              gl_be->last_perspective_camera().dof_strength == 0.65f,
            "Sprint 15 A GL33 backend renders active HD-2D camera cleanly");
        rt->end_frame(60.0);

        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(rt->current_telemetry_snapshot());
        Sprint15AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.hd2d_frames = hd2d_frames;
        out.rig_transitions = snap->script_hooks.ambient_rig_transitions;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.gl_verified = (gl_be->last_perspective_camera().pitch_tilt_deg == 24.0f);

        rt->shutdown();
        return out;
    };

    const Sprint15AOutcome a1 = run_s15a_30k();
    const Sprint15AOutcome a2 = run_s15a_30k();
    check(a1.allocs == 0u && a2.allocs == 0u,
        "Sprint 15 Wave A 30k HD-2D + DoF pipeline soak executes strictly 0 heap allocations");
    check(a1.gl_verified && a2.gl_verified &&
          a1.hd2d_frames == 15000u &&
          a1.rig_transitions > 0u &&
          a1.rig_transitions == a2.rig_transitions &&
          a1.digest_hex == a2.digest_hex,
        "Sprint 15 Wave A 30k soak yields bit-identical telemetry and digest across runs");

    std::cout << "[BENCH_SPRINT15_A_30K] run1_us=" << a1.elapsed_us
              << " run2_us=" << a2.elapsed_us
              << " allocs=" << a1.allocs
              << " hd2d_frames=" << a1.hd2d_frames
              << " rig_transitions=" << a1.rig_transitions
              << " digest=" << a1.digest_hex.data()
              << "\n";
}

void test_sprint15_wave_b_hd2d_shadow_fog_rules_30k() {
    struct Sprint15BOutcome {
        std::uint64_t allocs{0u};
        long long elapsed_us{0};
        std::uint64_t hd2d_triggers{0u};
        std::uint64_t rig_transitions{0u};
        std::array<char, 17> digest_hex{};
        bool gl_verified{false};
    };

    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_fog_low\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":10,\"hd2d_camera\":{\"pitch_tilt_deg\":14.0,\"horizon_fog_density\":0.25,\"ground_shadow_strength\":0.20}},"
        "  {\"id\":\"shot_fog_high\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":8,\"priority\":60,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":16,\"hd2d_camera\":{\"pitch_tilt_deg\":28.0,\"fov_deg\":40.0,\"camera_height\":220.0,\"dof_focal_distance\":185.0,\"dof_strength\":0.7,\"horizon_fog_density\":0.65,\"ground_shadow_strength\":0.55}},"
        "  {\"id\":\"whistle_flat\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":8,\"priority\":40,\"ambient_rig\":\"daylight\",\"morph_frames\":8,\"hd2d_camera\":{\"active\":false}}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"box_fog_zone\",\"min_x\":160,\"max_x\":255,\"min_y\":32,\"max_y\":200,\"cooldown_frames\":8,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"pitch_tilt_deg\":22.0,\"fov_deg\":42.0,\"camera_height\":210.0,\"dof_focal_distance\":180.0,\"dof_strength\":0.5,\"horizon_fog_density\":0.45,\"ground_shadow_strength\":0.75}}"
        "]"
        "}";

    auto run_s15b_30k = [&]() -> Sprint15BOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 15 B runtime initializes cleanly");

        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto sched = std::make_unique<LightingSchedule>();
        auto emitters = std::make_unique<ParticleEmitterProfileTable>();
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto sum = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string err;
        check(agy::parse_boss_event_rules_json(
                  pack_json, *rules, rcount, sched.get(), emitters.get(), zones.get(), sum.get(), err),
            "Sprint 15 B parses rule + zone hd2d_camera pack cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        // Warmup 360 frames hitting all 4 (last_sequence % 4) spotlight slots, zone triggers, and whistle reset.
        for (std::uint64_t w = 1u; w <= 360u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 90u;
            const bool fire_shot = (w <= 180u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            if (fire_shot && slot < 30u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 30u && slot < 60u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 60u || (w >= 9u && w <= 16u)) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 400u + f;
            const std::uint64_t slot = (f - 1u) % 90u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 30u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 60u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Verify SoftwareRenderBackend vs OpenGl33RenderBackend parity with fog + ground shadow active via rule.
        step.period_resolution.reset();
        st->last_sequence = 40000u;
        st->session.phase = FieldSessionPhase::shot_flight_pending;
        st->session.special_move_context = sm;
        rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        auto gl_be = std::make_unique<OpenGl33RenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
              gl_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 15 B SW & GL33 backends initialize cleanly");
        rt->begin_frame();
        RenderCommandList parity_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), parity_cmds, 128, 128);
        check(sw_be->execute(parity_cmds) &&
              gl_be->execute(parity_cmds) &&
              gl_be->last_gl_error() == 0u &&
              std::abs(sw_be->last_perspective_camera().horizon_fog_density - 0.65f) < 1e-4f &&
              std::abs(gl_be->last_perspective_camera().horizon_fog_density - 0.65f) < 1e-4f &&
              std::abs(sw_be->last_perspective_camera().ground_shadow_strength - 0.55f) < 1e-4f &&
              std::abs(gl_be->last_perspective_camera().ground_shadow_strength - 0.55f) < 1e-4f,
            "Sprint 15 B SW & GL33 backends capture rule-triggered horizon_fog_density and ground_shadow_strength cleanly");
        rt->end_frame(60.0);

        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(rt->current_telemetry_snapshot());
        Sprint15BOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.hd2d_triggers = snap->script_hooks.hd2d_camera_triggers;
        out.rig_transitions = snap->script_hooks.ambient_rig_transitions;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.gl_verified = (std::abs(gl_be->last_perspective_camera().horizon_fog_density - 0.65f) < 1e-4f);

        rt->shutdown();
        return out;
    };

    const Sprint15BOutcome b1 = run_s15b_30k();
    const Sprint15BOutcome b2 = run_s15b_30k();
    check(b1.allocs == 0u && b2.allocs == 0u,
        "Sprint 15 Wave B 30k rule/zone HD-2D + fog/shadow soak executes strictly 0 heap allocations");
    check(b1.gl_verified && b2.gl_verified &&
          b1.hd2d_triggers > 0u &&
          b1.hd2d_triggers == b2.hd2d_triggers &&
          b1.rig_transitions > 0u &&
          b1.rig_transitions == b2.rig_transitions &&
          b1.digest_hex == b2.digest_hex,
        "Sprint 15 Wave B 30k soak yields bit-identical telemetry and digest across runs");

    std::cout << "[BENCH_SPRINT15_B_30K] run1_us=" << b1.elapsed_us
              << " run2_us=" << b2.elapsed_us
              << " allocs=" << b1.allocs
              << " hd2d_triggers=" << b1.hd2d_triggers
              << " rig_transitions=" << b1.rig_transitions
              << " digest=" << b1.digest_hex.data()
              << "\n";
}

void test_sprint15_wave_c_hd2d_camera_morph_30k() {
    struct Sprint15COutcome {
        std::uint64_t allocs{0u};
        long long elapsed_us{0};
        std::uint64_t hd2d_triggers{0u};
        std::uint64_t active_morph_frames{0u};
        std::array<char, 17> digest_hex{};
        bool gl_verified{false};
    };

    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_morph\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":8,\"priority\":60,\"hd2d_morph_frames\":20,\"hd2d_camera\":{\"pitch_tilt_deg\":28.0,\"fov_deg\":40.0,\"camera_height\":220.0,\"dof_focal_distance\":185.0,\"dof_strength\":0.7,\"horizon_fog_density\":0.65,\"ground_shadow_strength\":0.55}},"
        "  {\"id\":\"whistle_morph\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":8,\"priority\":40,\"hd2d_camera\":{\"active\":false,\"morph_frames\":8}}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"box_morph_zone\",\"min_x\":160,\"max_x\":255,\"min_y\":32,\"max_y\":200,\"cooldown_frames\":8,\"archetype\":\"overdrive_aura\",\"hd2d_camera\":{\"pitch_tilt_deg\":20.0,\"fov_deg\":42.0,\"camera_height\":210.0,\"dof_focal_distance\":180.0,\"dof_strength\":0.5,\"horizon_fog_density\":0.45,\"ground_shadow_strength\":0.75,\"morph_frames\":12}}"
        "]"
        "}";

    auto run_s15c_30k = [&]() -> Sprint15COutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 15 C runtime initializes cleanly");

        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto sched = std::make_unique<LightingSchedule>();
        auto emitters = std::make_unique<ParticleEmitterProfileTable>();
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto sum = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string err;
        check(agy::parse_boss_event_rules_json(
                  pack_json, *rules, rcount, sched.get(), emitters.get(), zones.get(), sum.get(), err),
            "Sprint 15 C parses morph rule + zone pack cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        // Warmup 360 frames covering all 4 (last_sequence % 4) spotlight slots, zone triggers, and camera morphs.
        for (std::uint64_t w = 1u; w <= 360u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 90u;
            const bool fire_shot = (w <= 180u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            if (fire_shot && slot < 30u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 30u && slot < 60u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 60u || (w >= 9u && w <= 16u)) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t active_morph_frames = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30000u; ++f) {
            st->last_sequence = 400u + f;
            const std::uint64_t slot = (f - 1u) % 90u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 30u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 60u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            if (rt->ecs().hd2d_camera_morph().active) {
                ++active_morph_frames;
            }
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Verify exact settle & GL 3.3 Core parity after firing and settling shot_morph (20 frames).
        step.period_resolution.reset();
        st->last_sequence = 40000u;
        st->session.phase = FieldSessionPhase::shot_flight_pending;
        st->session.special_move_context = sm;
        rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        for (int s = 0; s < 20; ++s) {
            rt->ecs().step_presentation(1.0f / 60.0f);
        }

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        auto gl_be = std::make_unique<OpenGl33RenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
              gl_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 15 C SW & GL33 backends initialize cleanly");
        rt->begin_frame();
        RenderCommandList parity_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), parity_cmds, 128, 128);
        check(!rt->ecs().hd2d_camera_morph().active &&
              sw_be->execute(parity_cmds) &&
              gl_be->execute(parity_cmds) &&
              gl_be->last_gl_error() == 0u &&
              std::abs(sw_be->last_perspective_camera().pitch_tilt_deg - 28.0f) < 1e-4f &&
              std::abs(gl_be->last_perspective_camera().pitch_tilt_deg - 28.0f) < 1e-4f &&
              std::abs(gl_be->last_perspective_camera().horizon_fog_density - 0.65f) < 1e-4f,
            "Sprint 15 C settled 20-frame morph delivers bit-exact SW & GL33 HD-2D camera parity");
        rt->end_frame(60.0);

        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(rt->current_telemetry_snapshot());
        Sprint15COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.hd2d_triggers = snap->script_hooks.hd2d_camera_triggers;
        out.active_morph_frames = active_morph_frames;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.gl_verified = (std::abs(gl_be->last_perspective_camera().pitch_tilt_deg - 28.0f) < 1e-4f);

        rt->shutdown();
        return out;
    };

    const Sprint15COutcome c1 = run_s15c_30k();
    const Sprint15COutcome c2 = run_s15c_30k();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 15 Wave C 30k HD-2D camera morph soak executes strictly 0 heap allocations");
    check(c1.gl_verified && c2.gl_verified &&
          c1.hd2d_triggers > 0u &&
          c1.hd2d_triggers == c2.hd2d_triggers &&
          c1.active_morph_frames > 0u &&
          c1.active_morph_frames == c2.active_morph_frames &&
          c1.digest_hex == c2.digest_hex,
        "Sprint 15 Wave C 30k soak yields bit-identical telemetry and digest across runs");

    std::cout << "[BENCH_SPRINT15_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " hd2d_triggers=" << c1.hd2d_triggers
              << " morph_frames=" << c1.active_morph_frames
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint15_wave_d_full_stack_30k() {
    struct Sprint15DOutcome {
        std::uint64_t allocs{0u};
        long long elapsed_us{0};
        std::uint64_t hd2d_triggers{0u};
        std::uint64_t morph_frames{0u};
        std::uint64_t rig_transitions{0u};
        std::array<char, 17> digest_hex{};
        bool gl_and_trace_verified{false};
    };

    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_diorama\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":8,\"priority\":60,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":1.35,\"vignette_strength\":0.45},\"hd2d_morph_frames\":18,\"hd2d_camera\":{\"pitch_tilt_deg\":28.0,\"fov_deg\":38.0,\"camera_height\":220.0,\"dof_focal_distance\":185.0,\"dof_strength\":0.72,\"horizon_fog_density\":0.25,\"ground_shadow_strength\":0.45}},"
        "  {\"id\":\"whistle_flat\",\"event_kind\":\"halftime_or_fulltime_whistle\",\"archetype\":\"night_championship\",\"cooldown_frames\":8,\"priority\":40,\"ambient_rig\":\"daylight\",\"morph_frames\":10,\"hd2d_camera\":{\"active\":false,\"morph_frames\":8}}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"box_rain_zone\",\"min_x\":160,\"max_x\":255,\"min_y\":32,\"max_y\":200,\"cooldown_frames\":8,\"archetype\":\"overdrive_aura\",\"ambient_rig\":\"overcast_fog\",\"morph_frames\":12,\"shader_uniforms\":{\"bloom_boost\":0.9,\"grade_warmth\":-0.25},\"hd2d_camera\":{\"pitch_tilt_deg\":24.0,\"fov_deg\":40.0,\"camera_height\":210.0,\"dof_focal_distance\":190.0,\"dof_strength\":0.58,\"horizon_fog_density\":0.78,\"ground_shadow_strength\":0.60,\"morph_frames\":12}}"
        "]"
        "}";

    const Hd2dCameraPresetId preset_cycle[] = {
        Hd2dCameraPresetId::hd2d_diorama,
        Hd2dCameraPresetId::hd2d_broadcast,
        Hd2dCameraPresetId::hd2d_duel_closeup,
        Hd2dCameraPresetId::hd2d_night_rain,
        Hd2dCameraPresetId::classic_flat
    };

    auto run_s15d_30k = [&]() -> Sprint15DOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 15 D runtime initializes cleanly");

        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto sched = std::make_unique<LightingSchedule>();
        auto emitters = std::make_unique<ParticleEmitterProfileTable>();
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto sum = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string err;
        check(agy::parse_boss_event_rules_json(
                  pack_json, *rules, rcount, sched.get(), emitters.get(), zones.get(), sum.get(), err),
            "Sprint 15 D parses full-stack pack cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        // Warmup 360 frames across all 4 (last_sequence % 4) spotlight slots, presets, zones, and morphs.
        for (std::uint64_t w = 1u; w <= 360u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 90u;
            const bool fire_shot = (w <= 180u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            if (fire_shot && slot < 30u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            if (slot == 15u || slot == 45u) {
                rt->ecs().set_hd2d_camera(make_hd2d_camera_preset(preset_cycle[(w / 15u) % 5u]), true, 12u);
            }
            st->session.current.field.ball_x = (slot >= 30u && slot < 60u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 60u || (w >= 9u && w <= 16u)) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t morph_frames = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 400u + f;
            const std::uint64_t slot = (f - 1u) % 90u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            if (slot == 15u || slot == 45u) {
                rt->ecs().set_hd2d_camera(make_hd2d_camera_preset(preset_cycle[(f / 15u) % 5u]), true, 12u);
            }
            st->session.current.field.ball_x = (slot == 30u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 60u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 90u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 256, 240);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            if (rt->ecs().hd2d_camera_morph().active) {
                ++morph_frames;
            }
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Post-soak checks (outside allocation tracking): GL33 parity + export/diff + get_event_trace parity.
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(rt->current_telemetry_snapshot());
        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        auto gl_be = std::make_unique<OpenGl33RenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
              gl_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 15 D SW & GL33 backends initialize cleanly");
        rt->begin_frame();
        RenderCommandList parity_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), parity_cmds, 128, 128);
        check(sw_be->execute(parity_cmds) &&
              gl_be->execute(parity_cmds) &&
              gl_be->last_gl_error() == 0u,
            "Sprint 15 D SW & GL33 parity execute cleanly");
        rt->end_frame(60.0);

        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* r_exp = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const std::string exp_json =
            (r_exp != nullptr && r_exp->find("json") != nullptr) ? r_exp->find("json")->string_value : std::string{};
        const std::string esc_exp = agy::detail::escape_boss_pack_json_string(exp_json);
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
            esc_exp + "}}"));
        const ClassicJsonParseResult p_tr = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_event_trace\",\"params\":{}}"));
        const ClassicJsonValue* d_tr =
            (p_tr.ok && p_tr.root.find("result") != nullptr)
                ? p_tr.root.find("result")->find("rule_diagnostics")
                : nullptr;
        const bool rpc_ok =
            p_diff.ok &&
            p_diff.root.find("result") != nullptr &&
            p_diff.root.find("result")->find("digest_match")->bool_value == true &&
            p_diff.root.find("result")->find("hd2d_camera_morph_changed")->bool_value == false &&
            d_tr != nullptr &&
            d_tr->find("ambient_rig_transitions")->int_value ==
                static_cast<std::int64_t>(snap->script_hooks.ambient_rig_transitions) &&
            d_tr->find("shader_morph_triggers")->int_value ==
                static_cast<std::int64_t>(snap->script_hooks.shader_morph_triggers) &&
            d_tr->find("hd2d_camera_triggers")->int_value ==
                static_cast<std::int64_t>(snap->script_hooks.hd2d_camera_triggers);
        check(rpc_ok, "Sprint 15 D post-soak diff_fx_scene and get_event_trace rule_diagnostics parity");

        Sprint15DOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.hd2d_triggers = snap->script_hooks.hd2d_camera_triggers;
        out.morph_frames = morph_frames;
        out.rig_transitions = snap->script_hooks.ambient_rig_transitions;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.gl_and_trace_verified = rpc_ok && (gl_be->last_gl_error() == 0u);

        rt->shutdown();
        return out;
    };

    const Sprint15DOutcome d1 = run_s15d_30k();
    const Sprint15DOutcome d2 = run_s15d_30k();
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 15 Wave D 30.6k full-stack soak executes strictly 0 heap allocations");
    check(d1.gl_and_trace_verified && d2.gl_and_trace_verified &&
          d1.hd2d_triggers > 0u &&
          d1.hd2d_triggers == d2.hd2d_triggers &&
          d1.morph_frames > 0u &&
          d1.morph_frames == d2.morph_frames &&
          d1.rig_transitions > 0u &&
          d1.rig_transitions == d2.rig_transitions &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 15 Wave D 30.6k full-stack soak yields bit-identical telemetry and digest across runs");

    std::cout << "[BENCH_SPRINT15_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " hd2d_triggers=" << d1.hd2d_triggers
              << " morph_frames=" << d1.morph_frames
              << " rig_transitions=" << d1.rig_transitions
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint16_wave_a_preset_and_shadow_30k() {
    struct Sprint16AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t hd2d_triggers = 0u;
        std::array<char, 17> digest_hex{};
        bool parity_ok = false;
    };

    const Hd2dCameraPresetId preset_cycle[5] = {
        Hd2dCameraPresetId::classic_flat,
        Hd2dCameraPresetId::hd2d_diorama,
        Hd2dCameraPresetId::hd2d_broadcast,
        Hd2dCameraPresetId::hd2d_duel_closeup,
        Hd2dCameraPresetId::hd2d_night_rain,
    };

    auto run_s16a_30k = [&]() -> Sprint16AOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 16 A runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 16 A SW backend initializes cleanly");

        // Register 12 player sprites + ball so Y-sort and billboard ground shadows run every frame.
        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 24.0f + static_cast<float>((pid * 17u) % 200u);
            const float py = 40.0f + static_cast<float>((pid * 29u) % 160u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFE0A040u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_camera_preset": "hd2d_diorama",
            "rules": [{
                "id": "s16a_shot",
                "event_kind": "special_shot_launch",
                "min_intensity_x100": 100,
                "cooldown_frames": 20,
                "priority": 35,
                "archetype": "overdrive_aura",
                "hd2d_morph_frames": 10,
                "hd2d_camera": {
                    "pitch_tilt_deg": 34.0,
                    "fov_deg": 34.0,
                    "camera_height": 150.0,
                    "dof_focal_distance": 165.0,
                    "dof_strength": 0.85,
                    "horizon_fog_density": 0.35,
                    "ground_shadow_strength": 0.65
                }
            }]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        std::string parse_err;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, nullptr, nullptr, parse_err),
            "Sprint 16 A rule pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup all 5 presets and all 4 (last_sequence % 4) spotlight/aura slots before strict 0-alloc tracking.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            const bool fire_shot = (w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            rt->ecs().set_hd2d_camera_preset(preset_cycle[w % 5u], true, 6u);
            if (fire_shot && slot < 30u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 100u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            if (slot == 25u || slot == 45u) {
                rt->ecs().set_hd2d_camera_preset(preset_cycle[(f / 20u) % 5u], true, 8u);
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            shadow_total += shadow_cnt;
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(rt->current_telemetry_snapshot());
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_tel = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}"));
        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const bool parity_ok =
            p_tel.ok && p_tel.root.find("result")->find("hd2d_camera_preset") != nullptr &&
            p_exp.ok && p_exp.root.find("result")->find("hd2d_camera_preset") != nullptr &&
            p_tel.root.find("result")->find("hd2d_camera_preset")->string_value ==
                p_exp.root.find("result")->find("hd2d_camera_preset")->string_value;

        Sprint16AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.hd2d_triggers = snap->script_hooks.hd2d_camera_triggers;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.parity_ok = parity_ok;

        rt->shutdown();
        return out;
    };

    const Sprint16AOutcome r1 = run_s16a_30k();
    const Sprint16AOutcome r2 = run_s16a_30k();
    check(r1.allocs == 0u && r2.allocs == 0u,
        "Sprint 16 Wave A 30.6k soak executes strictly 0 heap allocations");
    check(r1.parity_ok && r2.parity_ok &&
          r1.shadow_total > 0u &&
          r1.shadow_total == r2.shadow_total &&
          r1.hd2d_triggers > 0u &&
          r1.hd2d_triggers == r2.hd2d_triggers &&
          r1.digest_hex == r2.digest_hex,
        "Sprint 16 Wave A 30.6k soak yields bit-identical shadows, telemetry, and digest across runs");

    std::cout << "[BENCH_SPRINT16_A_30K] run1_us=" << r1.elapsed_us
              << " run2_us=" << r2.elapsed_us
              << " allocs=" << r1.allocs
              << " shadows=" << r1.shadow_total
              << " hd2d_triggers=" << r1.hd2d_triggers
              << " digest=" << r1.digest_hex.data()
              << "\n";
}

void test_sprint16_wave_b_presets_shadows_bloom_30k() {
    struct Sprint16BOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t hd2d_triggers = 0u;
        std::uint64_t shadow_diag = 0u;
        std::array<char, 17> digest_hex{};
        bool rpc_parity_ok = false;
    };

    auto run_s16b_30k = [&]() -> Sprint16BOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 16 B runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        ClassicShaderPreset bloom_crt = builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille);
        bloom_crt.bloom_strength = 0.65f;
        bloom_crt.vignette_strength = 0.35f;
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
              sw_be->set_shader_preset(bloom_crt),
            "Sprint 16 B SW backend initializes with bloom/vignette crt_aperture_grille");

        for (EntityId pid = 1u; pid <= 14u; ++pid) {
            const float px = 20.0f + static_cast<float>((pid * 19u) % 210u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFE0A040u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_camera_preset": "hd2d_diorama",
            "rules": [
                {
                    "id": "s16b_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 15,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera_preset": "hd2d_duel_closeup",
                    "hd2d_morph_frames": 10
                },
                {
                    "id": "s16b_whistle_flat",
                    "event_kind": "halftime_or_fulltime_whistle",
                    "cooldown_frames": 15,
                    "priority": 20,
                    "archetype": "floodlight_surge",
                    "hd2d_camera_preset": "classic_flat",
                    "hd2d_morph_frames": 8
                }
            ],
            "pitch_zones": [
                {
                    "id": "s16b_rain_zone",
                    "min_x": 160,
                    "max_x": 255,
                    "min_y": 24,
                    "max_y": 216,
                    "cooldown_frames": 10,
                    "archetype": "stadium_rain",
                    "hd2d_camera_preset": "hd2d_night_rain",
                    "hd2d_morph_frames": 12
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), nullptr, perr),
            "Sprint 16 B rule/zone preset pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup all 4 (last_sequence % 4) spotlight/aura slots, rules, and zones.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            const bool fire_shot = (w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            if (fire_shot && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 20u && slot < 40u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 400u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 25u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            shadow_total += shadow_cnt;
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Post-soak diagnostic & diff parity checks (leaving ECS with hd2d_night_rain active).
        rt->ecs().set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_night_rain, true);
        rt->begin_frame();
        RenderCommandList diag_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), diag_cmds, 128, 128);
        check(sw_be->execute(diag_cmds) && sw_be->last_hd2d_shadow_count() > 0u,
            "Sprint 16 B post-soak bloom_glow + hd2d_night_rain renders non-zero shadow diagnostic");
        rt->end_frame(60.0);

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            bloom_crt, 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_tel = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}"));
        const ClassicJsonParseResult p_sum = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const std::string esc_exp = p_exp.ok
            ? agy::detail::escape_boss_pack_json_string(p_exp.root.find("result")->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_exp + "}}"));

        const bool parity_ok =
            p_tel.ok && p_sum.ok && p_diff.ok &&
            p_tel.root.find("result")->find("hd2d_shadow_count")->int_value ==
                static_cast<std::int64_t>(sw_be->last_hd2d_shadow_count()) &&
            p_sum.root.find("result")->find("hd2d_shadow_count")->int_value ==
                static_cast<std::int64_t>(sw_be->last_hd2d_shadow_count()) &&
            p_diff.root.find("result")->find("digest_match")->bool_value == true &&
            p_diff.root.find("result")->find("rules_changed")->bool_value == false &&
            p_diff.root.find("result")->find("zones_changed")->bool_value == false;

        Sprint16BOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.hd2d_triggers = snap->script_hooks.hd2d_camera_triggers;
        out.shadow_diag = static_cast<std::uint64_t>(snap->hd2d_shadow_count);
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.rpc_parity_ok = parity_ok;

        rt->shutdown();
        return out;
    };

    const Sprint16BOutcome b1 = run_s16b_30k();
    const Sprint16BOutcome b2 = run_s16b_30k();
    check(b1.allocs == 0u && b2.allocs == 0u,
        "Sprint 16 Wave B 30.6k soak executes strictly 0 heap allocations");
    check(b1.rpc_parity_ok && b2.rpc_parity_ok &&
          b1.shadow_total > 0u &&
          b1.shadow_total == b2.shadow_total &&
          b1.hd2d_triggers > 0u &&
          b1.hd2d_triggers == b2.hd2d_triggers &&
          b1.shadow_diag > 0u &&
          b1.shadow_diag == b2.shadow_diag &&
          b1.digest_hex == b2.digest_hex,
        "Sprint 16 Wave B 30.6k soak yields bit-identical shadows, triggers, diagnostics, and digest");

    std::cout << "[BENCH_SPRINT16_B_30K] run1_us=" << b1.elapsed_us
              << " run2_us=" << b2.elapsed_us
              << " allocs=" << b1.allocs
              << " shadows=" << b1.shadow_total
              << " hd2d_triggers=" << b1.hd2d_triggers
              << " shadow_diag=" << b1.shadow_diag
              << " digest=" << b1.digest_hex.data()
              << "\n";
}

void test_sprint16_wave_c_replay_keyframes_and_fog_tint_30k() {
    struct Sprint16COutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t hd2d_kf_total = 0u;
        std::uint64_t fog_checksum = 0u;
        std::uint64_t shadow_total = 0u;
        std::array<char, 17> digest_hex{};
        bool rpc_and_fog_ok = false;
    };

    auto run_s16c_30k = [&]() -> Sprint16COutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 16 C runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 16 C SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 24.0f + static_cast<float>((pid * 17u) % 200u);
            const float py = 36.0f + static_cast<float>((pid * 29u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFE0A040u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_camera_preset": "hd2d_diorama",
            "ambient_rig": "daylight",
            "rules": [
                {
                    "id": "s16c_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "ambient_rig": "sunset_amber",
                    "morph_frames": 8,
                    "hd2d_camera_preset": "hd2d_duel_closeup",
                    "hd2d_morph_frames": 8
                },
                {
                    "id": "s16c_whistle",
                    "event_kind": "halftime_or_fulltime_whistle",
                    "cooldown_frames": 18,
                    "priority": 20,
                    "archetype": "floodlight_surge",
                    "ambient_rig": "floodlight_night",
                    "morph_frames": 8,
                    "hd2d_camera_preset": "hd2d_diorama",
                    "hd2d_morph_frames": 8
                }
            ],
            "pitch_zones": [
                {
                    "id": "s16c_overcast_zone",
                    "min_x": 160,
                    "max_x": 255,
                    "min_y": 24,
                    "max_y": 216,
                    "cooldown_frames": 12,
                    "archetype": "stadium_rain",
                    "ambient_rig": "overcast_fog",
                    "morph_frames": 6,
                    "hd2d_camera_preset": "hd2d_night_rain",
                    "hd2d_morph_frames": 6
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), nullptr, perr),
            "Sprint 16 C rule/zone rig+HD2D pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup all 4 (last_sequence % 4) spotlight/aura slots, rules, and zones.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            const bool fire_shot = (w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            if (fire_shot && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 20u && slot < 40u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u || slot == 46u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t fog_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 400u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 25u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            shadow_total += shadow_cnt;
            const RenderHorizonFogColor fog = compute_hd2d_horizon_fog_color(rt->ecs().active_environment_lighting());
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(fog.r * 1000.0f)) << 32u) ^
                (static_cast<std::uint64_t>(std::lround(fog.g * 1000.0f)) << 16u) ^
                static_cast<std::uint64_t>(std::lround(fog.b * 1000.0f));
            fog_checksum = (fog_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Post-soak: verify export_replay_fx_json HD-2D keyframe filtering, rendered SW fog tint,
        // and SupervisoryCommand set_hd2d_camera -> poll_supervisory_commands -> replay_fx_recorder integration.
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->set_replay_fx_recorder(&rt->replay_fx_recorder());

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_replay_fx_json\","
            "\"params\":{\"kind\":\"hd2d_camera_change\",\"limit\":16}}"));
        const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const ClassicJsonParseResult p_inner =
            (exp_res != nullptr && exp_res->find("json") != nullptr)
                ? parse_classic_json(exp_res->find("json")->string_value)
                : ClassicJsonParseResult{};
        const ClassicJsonValue* kf_arr = p_inner.ok ? p_inner.root.find("keyframes") : nullptr;

        auto render_sw_rig_top = [&](AmbientLightRigPresetId rig_id) {
            const AmbientLightRigPreset rig = make_ambient_light_rig_preset(rig_id);
            EnvironmentLightingState env{};
            env.ambient_r = rig.ambient_r;
            env.ambient_g = rig.ambient_g;
            env.ambient_b = rig.ambient_b;
            env.ambient_intensity = rig.ambient_intensity;
            env.desaturate = rig.desaturate;
            RenderPerspectiveCameraSpec cam = make_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama);
            cam.dof_strength = 0.0f;
            cam.ground_shadow_strength = 0.0f;
            cam.horizon_fog_density = 0.55f;
            rt->begin_frame();
            RenderCommandList c(rt->frame_scratch());
            c.push_clear(ClassicRgbaColor{60u, 110u, 60u, 255u});
            c.push_environment_lighting(env);
            c.push_perspective_camera(cam);
            check(sw_be->execute(c) && sw_be->present_surface() != nullptr,
                "Sprint 16 C post-soak SW rig fog renders");
            const ClassicRgbaColor top_px = sw_be->present_surface()->get_pixel(64, 4);
            rt->end_frame(60.0);
            return top_px;
        };
        const ClassicRgbaColor px_sunset = render_sw_rig_top(AmbientLightRigPresetId::sunset_amber);
        const ClassicRgbaColor px_night = render_sw_rig_top(AmbientLightRigPresetId::floodlight_night);

        bool rpc_cmd_recorded = false;
        {
            auto rt_rpc = std::make_unique<ClassicHostFoundationRuntime>();
            ClassicFoundationHostConfig cfg_rpc{};
            cfg_rpc.renderer_mode = ClassicFoundationRendererMode::sw;
            cfg_rpc.original_rules_locked = false;
            cfg_rpc.supervisory_port = static_cast<std::uint16_t>(0u);
            check(rt_rpc->initialize(cfg_rpc) && rt_rpc->supervisory_bridge() != nullptr,
                "Sprint 16 C runtime with supervisory bridge initializes");
            const std::string rpc_rsp = rt_rpc->supervisory_bridge()->process_json_rpc_line(
                "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\","
                "\"params\":{\"preset\":\"hd2d_broadcast\"}}");
            check(rpc_rsp.find("\"accepted\":true") != std::string::npos,
                "Sprint 16 C set_hd2d_camera command queued");
            auto st_rpc = std::make_unique<MatchRuntimeState>();
            st_rpc->last_sequence = 7u;
            st_rpc->session.phase = FieldSessionPhase::field;
            MatchStepResult step_rpc{};
            rt_rpc->begin_frame();
            (void)rt_rpc->poll_supervisory();
            rt_rpc->consume_match_step(*st_rpc, step_rpc, nullptr, true, 1.0f / 60.0f, false);
            rt_rpc->end_frame(60.0);
            rpc_cmd_recorded = rt_rpc->replay_fx_recorder().keyframe_count() >= 1u &&
                rt_rpc->ecs().hd2d_camera_preset() == Hd2dCameraPresetId::hd2d_broadcast;
            rt_rpc->shutdown();
        }

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));

        Sprint16COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.hd2d_kf_total = rt->replay_fx_recorder().total_recorded();
        out.fog_checksum = fog_checksum;
        out.shadow_total = shadow_total;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.rpc_and_fog_ok =
            kf_arr != nullptr && !kf_arr->array_value.empty() &&
            kf_arr->array_value[0].find("hd2d_camera_preset") != nullptr &&
            px_sunset.r > px_sunset.b &&
            px_night.b > px_night.r &&
            rpc_cmd_recorded;

        rt->shutdown();
        return out;
    };

    const Sprint16COutcome c1 = run_s16c_30k();
    const Sprint16COutcome c2 = run_s16c_30k();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 16 Wave C 30.6k soak executes strictly 0 heap allocations");
    check(c1.rpc_and_fog_ok && c2.rpc_and_fog_ok &&
          c1.hd2d_kf_total > 0u &&
          c1.hd2d_kf_total == c2.hd2d_kf_total &&
          c1.fog_checksum == c2.fog_checksum &&
          c1.shadow_total > 0u &&
          c1.shadow_total == c2.shadow_total &&
          c1.digest_hex == c2.digest_hex,
        "Sprint 16 Wave C 30.6k soak yields bit-identical HD-2D keyframes, fog checksum, shadows, and digest");

    std::cout << "[BENCH_SPRINT16_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " hd2d_kf=" << c1.hd2d_kf_total
              << " fog_hash=" << std::hex << c1.fog_checksum << std::dec
              << " shadows=" << c1.shadow_total
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint16_wave_d_full_stack_30k() {
    struct Sprint16DOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t hd2d_kf_total = 0u;
        std::uint64_t fog_checksum = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t shadow_total = 0u;
        std::uint64_t hd2d_triggers = 0u;
        std::uint64_t rig_transitions = 0u;
        std::array<char, 17> digest_hex{};
        bool full_checks_ok = false;
    };

    auto run_s16d_30k = [&]() -> Sprint16DOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 16 D runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        ClassicShaderPreset bloom_crt = builtin_classic_shader_preset(ClassicShaderPresetId::crt_aperture_grille);
        bloom_crt.bloom_strength = 0.60f;
        bloom_crt.vignette_strength = 0.30f;
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
              sw_be->set_shader_preset(bloom_crt),
            "Sprint 16 D SW backend initializes with bloom/vignette crt_aperture_grille");

        for (EntityId pid = 1u; pid <= 14u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFE0A040u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_camera_preset": "hd2d_diorama",
            "ambient_rig": "daylight",
            "rules": [
                {
                    "id": "s16d_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "ambient_rig": "sunset_amber",
                    "morph_frames": 10,
                    "hd2d_camera_preset": "hd2d_duel_closeup",
                    "hd2d_morph_frames": 10
                },
                {
                    "id": "s16d_whistle",
                    "event_kind": "halftime_or_fulltime_whistle",
                    "cooldown_frames": 18,
                    "priority": 20,
                    "archetype": "floodlight_surge",
                    "ambient_rig": "floodlight_night",
                    "morph_frames": 8,
                    "hd2d_camera_preset": "hd2d_diorama",
                    "hd2d_morph_frames": 8
                }
            ],
            "pitch_zones": [
                {
                    "id": "s16d_rain_zone",
                    "min_x": 160,
                    "max_x": 255,
                    "min_y": 24,
                    "max_y": 216,
                    "cooldown_frames": 12,
                    "archetype": "stadium_rain",
                    "ambient_rig": "overcast_fog",
                    "morph_frames": 12,
                    "hd2d_camera_preset": "hd2d_night_rain",
                    "hd2d_morph_frames": 12
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), nullptr, perr),
            "Sprint 16 D full-stack pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup all 4 (last_sequence % 4) spotlight/aura slots, rules, zones, and replay slots.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            const bool fire_shot = (w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            if (fire_shot && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 20u && slot < 40u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u || slot == 46u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t fog_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 400u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 25u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            shadow_total += shadow_cnt;
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }
            const RenderHorizonFogColor fog = compute_hd2d_horizon_fog_color(rt->ecs().active_environment_lighting());
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(fog.r * 1000.0f)) << 32u) ^
                (static_cast<std::uint64_t>(std::lround(fog.g * 1000.0f)) << 16u) ^
                static_cast<std::uint64_t>(std::lround(fog.b * 1000.0f));
            fog_checksum = (fog_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Post-soak full-stack SW Bloom/CRT + shadow + horizon fog render + unified RPC audit.
        rt->ecs().set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_night_rain, true);
        rt->begin_frame();
        RenderCommandList diag_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), diag_cmds, 128, 128);
        check(sw_be->execute(diag_cmds) && sw_be->last_hd2d_shadow_count() > 0u,
            "Sprint 16 D post-soak renders bloom_crt + hd2d_night_rain shadows and fog cleanly");
        rt->end_frame(60.0);

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            bloom_crt, 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->set_replay_fx_recorder(&rt->replay_fx_recorder());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_trace = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_event_trace\",\"params\":{}}"));
        const ClassicJsonParseResult p_rep = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"export_replay_fx_json\","
            "\"params\":{\"kind\":\"hd2d_camera_change\",\"limit\":16}}"));
        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const std::string esc_exp = (p_exp.ok && p_exp.root.find("result") != nullptr)
            ? agy::detail::escape_boss_pack_json_string(p_exp.root.find("result")->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_exp + "}}"));
        const ClassicJsonParseResult p_tel = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"get_telemetry\",\"params\":{}}"));

        const ClassicJsonValue* rdiag = (p_trace.ok && p_trace.root.find("result") != nullptr)
            ? p_trace.root.find("result")->find("rule_diagnostics")
            : nullptr;
        const ClassicJsonValue* diff_res = (p_diff.ok && p_diff.root.find("result") != nullptr)
            ? p_diff.root.find("result")
            : nullptr;
        const ClassicJsonValue* rep_res = (p_rep.ok && p_rep.root.find("result") != nullptr)
            ? p_rep.root.find("result")
            : nullptr;
        const ClassicJsonValue* tel_res = (p_tel.ok && p_tel.root.find("result") != nullptr)
            ? p_tel.root.find("result")
            : nullptr;

        const bool full_checks_ok =
            rdiag != nullptr &&
            rdiag->find("hd2d_camera_triggers")->int_value > 0 &&
            rdiag->find("ambient_rig_transitions")->int_value > 0 &&
            rep_res != nullptr &&
            rep_res->find("keyframe_count")->int_value > 0 &&
            diff_res != nullptr &&
            diff_res->find("digest_match")->bool_value == true &&
            diff_res->find("hd2d_camera_changed")->bool_value == false &&
            diff_res->find("hd2d_camera_preset_changed")->bool_value == false &&
            diff_res->find("hd2d_camera_morph_changed")->bool_value == false &&
            diff_res->find("ambient_rig_changed")->bool_value == false &&
            diff_res->find("rules_changed")->bool_value == false &&
            diff_res->find("zones_changed")->bool_value == false &&
            tel_res != nullptr &&
            tel_res->find("hd2d_shadow_count")->int_value ==
                static_cast<std::int64_t>(sw_be->last_hd2d_shadow_count());

        Sprint16DOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.hd2d_kf_total = rt->replay_fx_recorder().total_recorded();
        out.fog_checksum = fog_checksum;
        out.morph_frames = morph_frames;
        out.shadow_total = shadow_total;
        out.hd2d_triggers = hook_tel.hd2d_camera_triggers;
        out.rig_transitions = hook_tel.ambient_rig_transitions;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.full_checks_ok = full_checks_ok;

        rt->shutdown();
        return out;
    };

    const Sprint16DOutcome d1 = run_s16d_30k();
    const Sprint16DOutcome d2 = run_s16d_30k();
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 16 Wave D 30.6k full-stack soak executes strictly 0 heap allocations");
    check(d1.full_checks_ok && d2.full_checks_ok &&
          d1.hd2d_kf_total > 0u &&
          d1.hd2d_kf_total == d2.hd2d_kf_total &&
          d1.fog_checksum == d2.fog_checksum &&
          d1.morph_frames > 0u &&
          d1.morph_frames == d2.morph_frames &&
          d1.shadow_total > 0u &&
          d1.shadow_total == d2.shadow_total &&
          d1.hd2d_triggers > 0u &&
          d1.hd2d_triggers == d2.hd2d_triggers &&
          d1.rig_transitions > 0u &&
          d1.rig_transitions == d2.rig_transitions &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 16 Wave D 30.6k full-stack soak produces bit-identical keyframes, fog, morphs, shadows, triggers, and digest");

    std::cout << "[BENCH_SPRINT16_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " hd2d_kf=" << d1.hd2d_kf_total
              << " fog_hash=" << std::hex << d1.fog_checksum << std::dec
              << " morph_frames=" << d1.morph_frames
              << " shadows=" << d1.shadow_total
              << " hd2d_triggers=" << d1.hd2d_triggers
              << " rig_transitions=" << d1.rig_transitions
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint17_wave_a_shadow_softness_contrast_30k() {
    struct Sprint17AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t lookdev_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool rpc_and_render_ok = false;
    };

    auto run_s17a_30k = [&]() -> Sprint17AOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 17 A runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 17 A SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFE0A040u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_camera": {
                "preset": "hd2d_diorama",
                "shadow_softness": 0.45,
                "ambient_contrast": 1.12
            },
            "rules": [
                {
                    "id": "s17a_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera": {
                        "preset": "hd2d_duel_closeup",
                        "shadow_softness": 0.85,
                        "ambient_contrast": 1.32,
                        "morph_frames": 10
                    }
                },
                {
                    "id": "s17a_whistle",
                    "event_kind": "halftime_or_fulltime_whistle",
                    "cooldown_frames": 18,
                    "priority": 20,
                    "archetype": "floodlight_surge",
                    "hd2d_camera": {
                        "preset": "hd2d_broadcast",
                        "shadow_softness": 0.15,
                        "ambient_contrast": 0.88,
                        "morph_frames": 8
                    }
                }
            ],
            "pitch_zones": [
                {
                    "id": "s17a_rain_zone",
                    "min_x": 160,
                    "max_x": 255,
                    "min_y": 24,
                    "max_y": 216,
                    "cooldown_frames": 12,
                    "archetype": "stadium_rain",
                    "hd2d_camera": {
                        "preset": "hd2d_night_rain",
                        "shadow_softness": 0.95,
                        "ambient_contrast": 1.20,
                        "morph_frames": 10
                    }
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), nullptr, perr),
            "Sprint 17 A look-dev pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup all 4 (last_sequence % 4) spotlight/aura slots, rules, zones, and replay slots.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            const bool fire_shot = (w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u);
            if (fire_shot && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 20u && slot < 40u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u || slot == 46u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((w / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        step.period_resolution.reset();
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t lookdev_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 400u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 25u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            if (slot == 45u) {
                step.period_resolution = ClassicPeriodResolution{};
                step.period_resolution->action = ClassicPeriodActionKind::start_next_period;
                step.period_resolution->next_period =
                    (((f / 60u) % 2u) == 0u) ? ClassicMatchPeriod::second_half : ClassicMatchPeriod::first_half;
            } else {
                step.period_resolution.reset();
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true);
            shadow_total += shadow_cnt;
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }
            const RenderPerspectiveCameraSpec& hd = rt->ecs().hd2d_camera();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(hd.shadow_softness * 1000.0f)) << 32u) ^
                static_cast<std::uint64_t>(std::lround(hd.ambient_contrast * 1000.0f));
            lookdev_checksum = (lookdev_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Post-soak contrast & penumbra verification + export/diff parity.
        rt->begin_frame();
        RenderCommandList diag_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), diag_cmds, 128, 128);
        check(sw_be->execute(diag_cmds) && sw_be->last_hd2d_shadow_count() > 0u,
            "Sprint 17 A post-soak SW pass renders shadows and contrast cleanly");
        rt->end_frame(60.0);

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = (p_exp.ok && p_exp.root.find("result") != nullptr)
            ? p_exp.root.find("result")
            : nullptr;
        const ClassicJsonParseResult p_inner = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? parse_classic_json(exp_res->find("json")->string_value)
            : ClassicJsonParseResult{};
        const ClassicJsonValue* exp_cam = p_inner.ok ? p_inner.root.find("hd2d_camera") : nullptr;

        Sprint17AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.morph_frames = morph_frames;
        out.lookdev_checksum = lookdev_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.rpc_and_render_ok =
            exp_cam != nullptr &&
            exp_cam->find("shadow_softness") != nullptr &&
            exp_cam->find("ambient_contrast") != nullptr;

        rt->shutdown();
        return out;
    };

    const Sprint17AOutcome a1 = run_s17a_30k();
    const Sprint17AOutcome a2 = run_s17a_30k();
    check(a1.allocs == 0u && a2.allocs == 0u,
        "Sprint 17 Wave A 30.6k soak executes strictly 0 heap allocations");
    check(a1.rpc_and_render_ok && a2.rpc_and_render_ok &&
          a1.shadow_total > 0u &&
          a1.shadow_total == a2.shadow_total &&
          a1.morph_frames > 0u &&
          a1.morph_frames == a2.morph_frames &&
          a1.lookdev_checksum == a2.lookdev_checksum &&
          a1.digest_hex == a2.digest_hex,
        "Sprint 17 Wave A 30.6k soak yields bit-identical shadows, morphs, look-dev checksum, and digest");

    std::cout << "[BENCH_SPRINT17_A_30K] run1_us=" << a1.elapsed_us
              << " run2_us=" << a2.elapsed_us
              << " allocs=" << a1.allocs
              << " morph_frames=" << a1.morph_frames
              << " shadows=" << a1.shadow_total
              << " lookdev_hash=" << std::hex << a1.lookdev_checksum << std::dec
              << " digest=" << a1.digest_hex.data()
              << "\n";
}

void test_sprint17_wave_b_sprite_rim_30k() {
    struct Sprint17BOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t rim_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool rpc_and_render_ok = false;
    };

    auto run_s17b_30k = [&]() -> Sprint17BOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 17 B runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 17 B SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFB0B0B0u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        rt->ecs().set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama, true);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup all ECS/render/replay slots before entering tracked zero-alloc loop.
        for (std::uint64_t w = 1u; w <= 60u; ++w) {
            st->last_sequence = w;
            RenderSpriteRimSpec rim{};
            rim.intensity = 0.70f;
            rim.thickness_px = 2.0f;
            rim.r = 1.0f;
            rim.g = 0.85f;
            rim.b = 0.30f;
            rim.angle_deg = static_cast<float>((w * 15u) % 360u);
            rt->ecs().set_sprite_rim(rim, true);
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        std::uint64_t shadow_total = 0u;
        std::uint64_t rim_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 200u + f;
            RenderSpriteRimSpec rim{};
            rim.intensity = 0.35f + 0.50f * static_cast<float>(f % 4u) / 3.0f;
            rim.thickness_px = 1.5f + 0.5f * static_cast<float>(f % 3u);
            rim.r = 1.0f;
            rim.g = 0.82f;
            rim.b = 0.28f;
            rim.angle_deg = static_cast<float>((f * 6u) % 360u);
            rt->ecs().set_sprite_rim(rim, true);

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            shadow_total += shadow_cnt;

            const RenderSpriteRimSpec& active_rim = rt->ecs().sprite_rim();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(active_rim.intensity * 1000.0f)) << 32u) ^
                static_cast<std::uint64_t>(std::lround(active_rim.angle_deg * 100.0f));
            rim_checksum = (rim_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        rt->begin_frame();
        RenderCommandList diag_cmds(rt->frame_scratch());
        populate_render_commands(rt->ecs(), diag_cmds, 128, 128);
        check(sw_be->execute(diag_cmds) && is_sprite_rim_active(sw_be->last_sprite_rim()),
            "Sprint 17 B post-soak SW pass renders active sprite rim cleanly");
        rt->end_frame(60.0);

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = (p_exp.ok && p_exp.root.find("result") != nullptr)
            ? p_exp.root.find("result")
            : nullptr;
        const ClassicJsonParseResult p_inner = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? parse_classic_json(exp_res->find("json")->string_value)
            : ClassicJsonParseResult{};

        Sprint17BOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.rim_checksum = rim_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.rpc_and_render_ok =
            exp_res != nullptr &&
            exp_res->find("sprite_rim") != nullptr &&
            p_inner.ok &&
            p_inner.root.find("sprite_rim") != nullptr;

        rt->shutdown();
        return out;
    };

    const Sprint17BOutcome b1 = run_s17b_30k();
    const Sprint17BOutcome b2 = run_s17b_30k();
    check(b1.allocs == 0u && b2.allocs == 0u,
        "Sprint 17 Wave B 30.6k soak executes strictly 0 heap allocations");
    check(b1.rpc_and_render_ok && b2.rpc_and_render_ok &&
          b1.shadow_total > 0u &&
          b1.shadow_total == b2.shadow_total &&
          b1.rim_checksum == b2.rim_checksum &&
          b1.digest_hex == b2.digest_hex,
        "Sprint 17 Wave B 30.6k soak yields bit-identical rim checksum, shadows, and digest");

    std::cout << "[BENCH_SPRINT17_B_30K] run1_us=" << b1.elapsed_us
              << " run2_us=" << b2.elapsed_us
              << " allocs=" << b1.allocs
              << " shadows=" << b1.shadow_total
              << " rim_hash=" << std::hex << b1.rim_checksum << std::dec
              << " digest=" << b1.digest_hex.data()
              << "\n";
}

void test_sprint17_wave_c_morph_rim_replay_fx_30k() {
    struct Sprint17COutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t kf_total = 0u;
        std::uint64_t morph_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool rpc_and_export_ok = false;
    };

    auto run_s17c_30k = [&]() -> Sprint17COutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 17 C runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 17 C SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFB0B0B0u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_camera": {"preset": "hd2d_diorama", "shadow_softness": 0.40, "ambient_contrast": 1.10},
            "sprite_rim": {"intensity": 0.45, "thickness_px": 1.75, "angle_deg": 45.0},
            "rules": [
                {
                    "id": "s17c_duel_rim",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera": {"preset": "hd2d_duel_closeup", "shadow_softness": 0.90, "ambient_contrast": 1.32, "morph_frames": 10},
                    "sprite_rim": {"intensity": 0.90, "thickness_px": 3.0, "r": 1.0, "g": 0.80, "b": 0.25, "angle_deg": 20.0}
                }
            ],
            "pitch_zones": [
                {
                    "id": "s17c_night_rim",
                    "min_x": 160,
                    "max_x": 255,
                    "min_y": 24,
                    "max_y": 216,
                    "cooldown_frames": 12,
                    "archetype": "stadium_rain",
                    "hd2d_camera": {"preset": "hd2d_night_rain", "shadow_softness": 0.95, "ambient_contrast": 1.22, "morph_frames": 8},
                    "sprite_rim": {"intensity": 0.30, "thickness_px": 1.25, "r": 0.35, "g": 0.78, "b": 1.0, "angle_deg": 330.0}
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), nullptr, perr),
            "Sprint 17 C timed rim/lookdev pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup all ECS/ReplayFX/dispatcher slots before tracking 0 heap allocs.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            if (((w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u)) && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 20u && slot < 40u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t morph_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 500u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 25u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            if ((slot % 30u) == 5u) {
                (void)sw_be->execute_base_geometry_sorted_hd2d(
                    cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
                shadow_total += shadow_cnt;
            }
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }
            const RenderPerspectiveCameraSpec& hd = rt->ecs().hd2d_camera();
            const RenderSpriteRimSpec& rim = rt->ecs().sprite_rim();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(hd.shadow_softness * 1000.0f)) << 44u) ^
                (static_cast<std::uint64_t>(std::lround(hd.ambient_contrast * 1000.0f)) << 28u) ^
                (static_cast<std::uint64_t>(std::lround(rim.intensity * 1000.0f)) << 14u) ^
                static_cast<std::uint64_t>(std::lround(rim.angle_deg * 10.0f));
            morph_checksum = (morph_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const std::string rf_json = serialize_replay_fx_keyframes_json_filtered(
            rt->replay_fx_recorder(), std::nullopt, 4u, nullptr,
            std::nullopt, std::nullopt, kReplayFxReasonHd2dCameraChange);
        const ClassicJsonParseResult p_rf = parse_classic_json(rf_json);
        const ClassicJsonValue* rf_arr = p_rf.ok ? p_rf.root.find("keyframes") : nullptr;

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        const std::string exp_pack = agy::serialize_boss_event_pack_json(
            rt->boss_event_dispatcher(), rt->ecs());
        auto exp_rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t exp_rc = 0u;
        auto exp_zones = std::make_unique<agy::PitchTriggerZoneTable>();
        std::string rerr;

        Sprint17COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.morph_frames = morph_frames;
        out.kf_total = rt->replay_fx_recorder().total_recorded();
        out.morph_checksum = morph_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.rpc_and_export_ok =
            rf_arr != nullptr && !rf_arr->array_value.empty() &&
            rf_arr->array_value[0].find("sprite_rim_intensity") != nullptr &&
            rf_arr->array_value[0].find("hd2d_shadow_softness") != nullptr &&
            agy::parse_boss_event_rules_json(
                exp_pack, *exp_rules, exp_rc, nullptr, nullptr, exp_zones.get(), nullptr, rerr) &&
            exp_rc == 1u &&
            (*exp_rules)[0].has_sprite_rim;

        rt->shutdown();
        return out;
    };

    const Sprint17COutcome c1 = run_s17c_30k();
    const Sprint17COutcome c2 = run_s17c_30k();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 17 Wave C 30.6k soak executes strictly 0 heap allocations");
    check(c1.rpc_and_export_ok && c2.rpc_and_export_ok &&
          c1.shadow_total > 0u &&
          c1.shadow_total == c2.shadow_total &&
          c1.morph_frames > 0u &&
          c1.morph_frames == c2.morph_frames &&
          c1.kf_total > 0u &&
          c1.kf_total == c2.kf_total &&
          c1.morph_checksum == c2.morph_checksum &&
          c1.digest_hex == c2.digest_hex,
        "Sprint 17 Wave C 30.6k soak yields bit-identical morphs, keyframes, shadows, and digest");

    std::cout << "[BENCH_SPRINT17_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " morph_frames=" << c1.morph_frames
              << " shadows=" << c1.shadow_total
              << " kf_total=" << c1.kf_total
              << " morph_hash=" << std::hex << c1.morph_checksum << std::dec
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint17_wave_d_lookdev_bundle_signoff_30k() {
    struct Sprint17DOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t kf_total = 0u;
        std::uint64_t bundle_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool bundle_roundtrip_ok = false;
    };

    auto run_s17d_30k = [&]() -> Sprint17DOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 17 D runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 17 D SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFB0B0B0u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_look_bundle": {
                "name": "s17d_championship_bundle",
                "hd2d_camera_preset": "hd2d_diorama",
                "hd2d_camera": {"shadow_softness": 0.68, "ambient_contrast": 1.18},
                "sprite_rim": {"intensity": 0.65, "thickness_px": 2.25, "r": 1.0, "g": 0.88, "b": 0.32, "angle_deg": 45.0},
                "env_lighting": {"ambient_rig": "sunset_amber", "contrast_boost": 0.14}
            },
            "rules": [
                {
                    "id": "s17d_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera": {"preset": "hd2d_duel_closeup", "shadow_softness": 0.90, "ambient_contrast": 1.32, "morph_frames": 10},
                    "sprite_rim": {"intensity": 0.92, "thickness_px": 3.0, "r": 1.0, "g": 0.80, "b": 0.25, "angle_deg": 20.0}
                }
            ],
            "pitch_zones": [
                {
                    "id": "s17d_rain",
                    "min_x": 160,
                    "max_x": 255,
                    "min_y": 24,
                    "max_y": 216,
                    "cooldown_frames": 12,
                    "archetype": "stadium_rain",
                    "hd2d_camera": {"preset": "hd2d_night_rain", "shadow_softness": 0.95, "ambient_contrast": 1.22, "morph_frames": 8},
                    "sprite_rim": {"intensity": 0.35, "thickness_px": 1.5, "r": 0.35, "g": 0.78, "b": 1.0, "angle_deg": 330.0}
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto scene = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), perr),
            "Sprint 17 D look-dev bundle pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        rt->boss_event_dispatcher().set_pitch_zones(*zones);
        apply_boss_scene_summary_to_ecs(*scene, rt->ecs(), true);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup before tracking strict 0-alloc steady state.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            if (((w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u)) && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot >= 20u && slot < 40u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t bundle_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 600u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            st->session.current.field.ball_x = (slot == 25u) ? 200u : 80u;
            st->session.current.field.ball_y = 110u;

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            if ((slot % 30u) == 5u) {
                (void)sw_be->execute_base_geometry_sorted_hd2d(
                    cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
                shadow_total += shadow_cnt;
            }
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }
            const RenderPerspectiveCameraSpec& hd = rt->ecs().hd2d_camera();
            const RenderSpriteRimSpec& rim = rt->ecs().sprite_rim();
            const EnvironmentLightingState env = rt->ecs().active_environment_lighting();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(hd.shadow_softness * 1000.0f)) << 44u) ^
                (static_cast<std::uint64_t>(std::lround(hd.ambient_contrast * 1000.0f)) << 30u) ^
                (static_cast<std::uint64_t>(std::lround(rim.intensity * 1000.0f)) << 16u) ^
                static_cast<std::uint64_t>(std::lround(env.contrast_boost * 1000.0f));
            bundle_checksum = (bundle_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const std::string esc_same = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? agy::detail::escape_boss_pack_json_string(exp_res->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));

        Sprint17DOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.morph_frames = morph_frames;
        out.kf_total = rt->replay_fx_recorder().total_recorded();
        out.bundle_checksum = bundle_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.bundle_roundtrip_ok =
            exp_res != nullptr &&
            exp_res->find("hd2d_look_bundle") != nullptr &&
            exp_res->find("hd2d_look_bundle")->find("name")->string_value == "s17d_championship_bundle" &&
            p_diff.ok &&
            p_diff.root.find("result") != nullptr &&
            p_diff.root.find("result")->find("look_bundle_changed")->bool_value == false;

        rt->shutdown();
        return out;
    };

    const Sprint17DOutcome d1 = run_s17d_30k();
    const Sprint17DOutcome d2 = run_s17d_30k();
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 17 Wave D 30.6k soak executes strictly 0 heap allocations");
    check(d1.bundle_roundtrip_ok && d2.bundle_roundtrip_ok &&
          d1.shadow_total > 0u &&
          d1.shadow_total == d2.shadow_total &&
          d1.morph_frames > 0u &&
          d1.morph_frames == d2.morph_frames &&
          d1.kf_total > 0u &&
          d1.kf_total == d2.kf_total &&
          d1.bundle_checksum == d2.bundle_checksum &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 17 Wave D 30.6k soak yields bit-identical bundle checksums, shadows, keyframes, and digest");

    std::cout << "[BENCH_SPRINT17_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " morph_frames=" << d1.morph_frames
              << " shadows=" << d1.shadow_total
              << " kf_total=" << d1.kf_total
              << " bundle_hash=" << std::hex << d1.bundle_checksum << std::dec
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint18_wave_a_dof_bloom_signoff_30k() {
    struct Sprint18AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t kf_total = 0u;
        std::uint64_t dof_bloom_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool bundle_roundtrip_ok = false;
    };

    auto run_s18a_30k = [&]() -> Sprint18AOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 18 A runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 18 A SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFB0B0B0u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_look_bundle": {
                "name": "s18a_tilt_bloom_bundle",
                "hd2d_camera_preset": "hd2d_diorama",
                "hd2d_camera": {"dof_strength": 0.78, "shadow_softness": 0.68, "ambient_contrast": 1.18},
                "dof_bloom": {"focal_y": 0.28, "focal_band": 0.22, "bloom_threshold": 0.48, "bloom_knee": 0.30, "morph_frames": 8},
                "sprite_rim": {"intensity": 0.65, "thickness_px": 2.25, "r": 1.0, "g": 0.88, "b": 0.32, "angle_deg": 45.0},
                "env_lighting": {"ambient_rig": "sunset_amber", "contrast_boost": 0.14}
            },
            "rules": [
                {
                    "id": "s18a_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera": {"preset": "hd2d_duel_closeup", "shadow_softness": 0.90, "ambient_contrast": 1.32, "morph_frames": 10},
                    "sprite_rim": {"intensity": 0.92, "thickness_px": 3.0, "r": 1.0, "g": 0.80, "b": 0.25, "angle_deg": 20.0}
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto scene = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), perr),
            "Sprint 18 A look-dev bundle pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        apply_boss_scene_summary_to_ecs(*scene, rt->ecs(), true);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup before tracking strict 0-alloc steady state.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            if (((w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u)) && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t dof_bloom_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 600u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
                RenderDofBloomSpec target_db{};
                target_db.focal_y = ((f / 60u) % 2u == 0u) ? 0.25f : 0.72f;
                target_db.focal_band = ((f / 60u) % 2u == 0u) ? 0.18f : 0.42f;
                target_db.bloom_threshold = ((f / 60u) % 2u == 0u) ? 0.44f : 0.66f;
                target_db.bloom_knee = ((f / 60u) % 2u == 0u) ? 0.36f : 0.20f;
                rt->ecs().set_dof_bloom(target_db, true, 10u);
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            if ((slot % 30u) == 5u) {
                (void)sw_be->execute_base_geometry_sorted_hd2d(
                    cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
                shadow_total += shadow_cnt;
            }
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }
            const RenderDofBloomSpec& db = rt->ecs().dof_bloom();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(db.focal_y * 1000.0f)) << 44u) ^
                (static_cast<std::uint64_t>(std::lround(db.focal_band * 1000.0f)) << 30u) ^
                (static_cast<std::uint64_t>(std::lround(db.bloom_threshold * 1000.0f)) << 16u) ^
                static_cast<std::uint64_t>(std::lround(db.bloom_knee * 1000.0f));
            dof_bloom_checksum = (dof_bloom_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const std::string esc_same = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? agy::detail::escape_boss_pack_json_string(exp_res->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));

        Sprint18AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.morph_frames = morph_frames;
        out.kf_total = rt->replay_fx_recorder().total_recorded();
        out.dof_bloom_checksum = dof_bloom_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.bundle_roundtrip_ok =
            exp_res != nullptr &&
            exp_res->find("hd2d_look_bundle") != nullptr &&
            exp_res->find("hd2d_look_bundle")->find("dof_bloom") != nullptr &&
            p_diff.ok &&
            p_diff.root.find("result") != nullptr &&
            p_diff.root.find("result")->find("dof_bloom_changed")->bool_value == false;

        rt->shutdown();
        return out;
    };

    const Sprint18AOutcome a1 = run_s18a_30k();
    const Sprint18AOutcome a2 = run_s18a_30k();
    check(a1.allocs == 0u && a2.allocs == 0u,
        "Sprint 18 Wave A 30.6k soak executes strictly 0 heap allocations");
    check(a1.bundle_roundtrip_ok && a2.bundle_roundtrip_ok &&
          a1.shadow_total > 0u &&
          a1.shadow_total == a2.shadow_total &&
          a1.morph_frames > 0u &&
          a1.morph_frames == a2.morph_frames &&
          a1.kf_total > 0u &&
          a1.kf_total == a2.kf_total &&
          a1.dof_bloom_checksum == a2.dof_bloom_checksum &&
          a1.digest_hex == a2.digest_hex,
        "Sprint 18 Wave A 30.6k soak yields bit-identical dof_bloom checksums, shadows, keyframes, and digest");

    std::cout << "[BENCH_SPRINT18_A_30K] run1_us=" << a1.elapsed_us
              << " run2_us=" << a2.elapsed_us
              << " allocs=" << a1.allocs
              << " morph_frames=" << a1.morph_frames
              << " shadows=" << a1.shadow_total
              << " kf_total=" << a1.kf_total
              << " dof_bloom_hash=" << std::hex << a1.dof_bloom_checksum << std::dec
              << " digest=" << a1.digest_hex.data()
              << "\n";
}

void test_sprint18_wave_b_color_grade_signoff_30k() {
    struct Sprint18BOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t kf_total = 0u;
        std::uint64_t color_grade_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool bundle_roundtrip_ok = false;
    };

    auto run_s18b_30k = [&]() -> Sprint18BOutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 18 B runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 18 B SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFB0B0B0u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_look_bundle": {
                "name": "s18b_color_grade_bundle",
                "hd2d_camera_preset": "hd2d_diorama",
                "hd2d_camera": {"dof_strength": 0.65, "shadow_softness": 0.68, "ambient_contrast": 1.15},
                "color_grade": {"vignette_strength": 0.42, "shadow_tint_rgb": [0.40, 0.60, 0.96], "saturation": 1.32, "contrast": 1.18, "morph_frames": 8},
                "sprite_rim": {"intensity": 0.60, "thickness_px": 2.0, "r": 1.0, "g": 0.88, "b": 0.32, "angle_deg": 45.0},
                "env_lighting": {"ambient_rig": "sunset_amber", "contrast_boost": 0.14}
            },
            "rules": [
                {
                    "id": "s18b_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera": {"preset": "hd2d_duel_closeup", "shadow_softness": 0.88, "ambient_contrast": 1.28, "morph_frames": 10},
                    "sprite_rim": {"intensity": 0.90, "thickness_px": 3.0, "r": 1.0, "g": 0.80, "b": 0.25, "angle_deg": 20.0}
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto scene = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), perr),
            "Sprint 18 B color_grade bundle pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        apply_boss_scene_summary_to_ecs(*scene, rt->ecs(), true);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        // Warmup before tracking strict 0-alloc steady state.
        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            if (((w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u)) && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t color_grade_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 600u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
                RenderColorGradeSpec target_cg{};
                const bool even = ((f / 60u) % 2u == 0u);
                target_cg.vignette_strength = even ? 0.45f : 0.18f;
                target_cg.shadow_tint_r = even ? 0.36f : 0.92f;
                target_cg.shadow_tint_g = even ? 0.58f : 0.78f;
                target_cg.shadow_tint_b = even ? 0.96f : 0.54f;
                target_cg.saturation = even ? 1.38f : 0.82f;
                target_cg.contrast = even ? 1.24f : 0.92f;
                rt->ecs().set_color_grade(target_cg, true, 10u);
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            if ((slot % 30u) == 5u) {
                (void)sw_be->execute_base_geometry_sorted_hd2d(
                    cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
                shadow_total += shadow_cnt;
            }
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }
            const RenderColorGradeSpec& cg = rt->ecs().color_grade();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(cg.vignette_strength * 1000.0f)) << 50u) ^
                (static_cast<std::uint64_t>(std::lround(cg.shadow_tint_r * 1000.0f)) << 38u) ^
                (static_cast<std::uint64_t>(std::lround(cg.shadow_tint_g * 1000.0f)) << 26u) ^
                (static_cast<std::uint64_t>(std::lround(cg.shadow_tint_b * 1000.0f)) << 14u) ^
                (static_cast<std::uint64_t>(std::lround(cg.saturation * 1000.0f)) << 4u) ^
                static_cast<std::uint64_t>(std::lround(cg.contrast * 1000.0f));
            color_grade_checksum = (color_grade_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const std::string esc_same = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? agy::detail::escape_boss_pack_json_string(exp_res->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));

        Sprint18BOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.morph_frames = morph_frames;
        out.kf_total = rt->replay_fx_recorder().total_recorded();
        out.color_grade_checksum = color_grade_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.bundle_roundtrip_ok =
            exp_res != nullptr &&
            exp_res->find("hd2d_look_bundle") != nullptr &&
            exp_res->find("hd2d_look_bundle")->find("color_grade") != nullptr &&
            p_diff.ok &&
            p_diff.root.find("result") != nullptr &&
            p_diff.root.find("result")->find("color_grade_changed")->bool_value == false;

        rt->shutdown();
        return out;
    };

    const Sprint18BOutcome b1 = run_s18b_30k();
    const Sprint18BOutcome b2 = run_s18b_30k();
    check(b1.allocs == 0u && b2.allocs == 0u,
        "Sprint 18 Wave B 30.6k soak executes strictly 0 heap allocations");
    check(b1.bundle_roundtrip_ok && b2.bundle_roundtrip_ok &&
          b1.shadow_total > 0u &&
          b1.shadow_total == b2.shadow_total &&
          b1.morph_frames > 0u &&
          b1.morph_frames == b2.morph_frames &&
          b1.kf_total > 0u &&
          b1.kf_total == b2.kf_total &&
          b1.color_grade_checksum == b2.color_grade_checksum &&
          b1.digest_hex == b2.digest_hex,
        "Sprint 18 Wave B 30.6k soak yields bit-identical color_grade checksums, shadows, keyframes, and digest");

    std::cout << "[BENCH_SPRINT18_B_30K] run1_us=" << b1.elapsed_us
              << " run2_us=" << b2.elapsed_us
              << " allocs=" << b1.allocs
              << " morph_frames=" << b1.morph_frames
              << " shadows=" << b1.shadow_total
              << " kf_total=" << b1.kf_total
              << " color_grade_hash=" << std::hex << b1.color_grade_checksum << std::dec
              << " digest=" << b1.digest_hex.data()
              << "\n";
}

void test_sprint18_wave_c_atmosphere_signoff_30k() {
    struct Sprint18COutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t kf_total = 0u;
        std::uint64_t atmosphere_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool bundle_roundtrip_ok = false;
    };

    auto run_s18c_30k = [&]() -> Sprint18COutcome {
        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        check(rt->initialize(cfg), "Sprint 18 C runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 18 C SW backend initializes cleanly");

        for (EntityId pid = 1u; pid <= 12u; ++pid) {
            const float px = 22.0f + static_cast<float>((pid * 19u) % 208u);
            const float py = 36.0f + static_cast<float>((pid * 31u) % 168u);
            rt->ecs().transforms().upsert(pid, Transform2D{px, py, 1.0f, 1.0f, 0.0f, 2u});
            rt->ecs().sprites().upsert(pid, SpriteQuad{
                pid, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFB0B0B0u, static_cast<std::uint8_t>(pid & 1u), false, false, true});
        }
        rt->ecs().transforms().upsert(kBallEntityId, Transform2D{128.0f, 120.0f, 1.0f, 1.0f, 0.0f, 3u});
        rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_look_bundle": {
                "name": "s18c_atmosphere_bundle",
                "hd2d_camera_preset": "hd2d_diorama",
                "hd2d_camera": {"dof_strength": 0.62, "shadow_softness": 0.66, "ambient_contrast": 1.14},
                "atmosphere": {"sky_horizon_mix": 0.58, "sun_shaft_intensity": 0.74, "sun_azimuth_deg": 120.0, "weather_sheen": 0.48, "morph_frames": 8},
                "sprite_rim": {"intensity": 0.60, "thickness_px": 2.0, "r": 1.0, "g": 0.88, "b": 0.32, "angle_deg": 45.0},
                "env_lighting": {"ambient_rig": "sunset_amber", "contrast_boost": 0.14}
            },
            "rules": [
                {
                    "id": "s18c_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera": {"preset": "hd2d_duel_closeup", "shadow_softness": 0.86, "ambient_contrast": 1.26, "morph_frames": 10},
                    "sprite_rim": {"intensity": 0.88, "thickness_px": 3.0, "r": 1.0, "g": 0.80, "b": 0.25, "angle_deg": 20.0}
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto scene = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), perr),
            "Sprint 18 C atmosphere bundle pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        apply_boss_scene_summary_to_ecs(*scene, rt->ecs(), true);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            if (((w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u)) && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t atmosphere_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 600u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
                RenderAtmosphereSpec target_at{};
                const bool even = ((f / 60u) % 2u == 0u);
                target_at.sky_horizon_mix = even ? 0.64f : 0.24f;
                target_at.sun_shaft_intensity = even ? 0.78f : 0.30f;
                target_at.sun_azimuth_deg = even ? 25.0f : 155.0f;
                target_at.weather_sheen = even ? 0.62f : 0.16f;
                rt->ecs().set_atmosphere(target_at, true, 10u);
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            if ((slot % 30u) == 5u) {
                (void)sw_be->execute_base_geometry_sorted_hd2d(
                    cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
                shadow_total += shadow_cnt;
            }
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }
            const RenderAtmosphereSpec& at = rt->ecs().atmosphere();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(std::lround(at.sky_horizon_mix * 1000.0f)) << 44u) ^
                (static_cast<std::uint64_t>(std::lround(at.sun_shaft_intensity * 1000.0f)) << 30u) ^
                (static_cast<std::uint64_t>(std::lround(at.sun_azimuth_deg * 100.0f)) << 14u) ^
                static_cast<std::uint64_t>(std::lround(at.weather_sheen * 1000.0f));
            atmosphere_checksum = (atmosphere_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const std::string esc_same = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? agy::detail::escape_boss_pack_json_string(exp_res->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));

        Sprint18COutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.morph_frames = morph_frames;
        out.kf_total = rt->replay_fx_recorder().total_recorded();
        out.atmosphere_checksum = atmosphere_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.bundle_roundtrip_ok =
            exp_res != nullptr &&
            exp_res->find("hd2d_look_bundle") != nullptr &&
            exp_res->find("hd2d_look_bundle")->find("atmosphere") != nullptr &&
            p_diff.ok &&
            p_diff.root.find("result") != nullptr &&
            p_diff.root.find("result")->find("atmosphere_changed")->bool_value == false;

        rt->shutdown();
        return out;
    };

    const Sprint18COutcome c1 = run_s18c_30k();
    const Sprint18COutcome c2 = run_s18c_30k();
    check(c1.allocs == 0u && c2.allocs == 0u,
        "Sprint 18 Wave C 30.6k soak executes strictly 0 heap allocations");
    check(c1.bundle_roundtrip_ok && c2.bundle_roundtrip_ok &&
          c1.shadow_total > 0u &&
          c1.shadow_total == c2.shadow_total &&
          c1.morph_frames > 0u &&
          c1.morph_frames == c2.morph_frames &&
          c1.kf_total > 0u &&
          c1.kf_total == c2.kf_total &&
          c1.atmosphere_checksum == c2.atmosphere_checksum &&
          c1.digest_hex == c2.digest_hex,
        "Sprint 18 Wave C 30.6k soak yields bit-identical atmosphere checksums, shadows, keyframes, and digest");

    std::cout << "[BENCH_SPRINT18_C_30K] run1_us=" << c1.elapsed_us
              << " run2_us=" << c2.elapsed_us
              << " allocs=" << c1.allocs
              << " morph_frames=" << c1.morph_frames
              << " shadows=" << c1.shadow_total
              << " kf_total=" << c1.kf_total
              << " atmosphere_hash=" << std::hex << c1.atmosphere_checksum << std::dec
              << " digest=" << c1.digest_hex.data()
              << "\n";
}

void test_sprint18_wave_d_combined_30k_signoff() {
    struct Sprint18DOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t kf_total = 0u;
        std::uint64_t bundle_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool bundle_roundtrip_ok = false;
    };

    auto run_s18d_30k = [&]() -> Sprint18DOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 18 D combined 30k runtime initializes");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        auto gl_fb = std::make_unique<OpenGl33RenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
              gl_fb->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 18 D combined dual backends initialize cleanly");

        for (std::uint32_t s = 0u; s < 24u; ++s) {
            const EntityId eid = 3600u + s;
            (void)rt->ecs().transforms().upsert(eid, Transform2D{
                18.0f + static_cast<float>(s % 6u) * 18.0f,
                22.0f + static_cast<float>(s / 6u) * 24.0f,
                1.0f, 1.0f, 0.0f, 0u});
            (void)rt->ecs().sprites().upsert(eid, SpriteQuad{
                100u + s, 10.0f, 12.0f, 5.0f, 6.0f, 0xFFFFFFFFu, 0u, false, false, true});
        }
        (void)rt->ecs().transforms().upsert(kBallEntityId, Transform2D{64.0f, 64.0f, 1.0f, 1.0f, 0.0f, 0u});
        (void)rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_look_bundle": {
                "preset": "tsubasa_hd2d_noon",
                "morph_frames": 8
            },
            "rules": [
                {
                    "id": "s18d_duel",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 18,
                    "priority": 40,
                    "archetype": "overdrive_aura",
                    "hd2d_camera": {"preset": "hd2d_duel_closeup", "shadow_softness": 0.86, "ambient_contrast": 1.26, "morph_frames": 10},
                    "sprite_rim": {"intensity": 0.88, "thickness_px": 3.0, "r": 1.0, "g": 0.80, "b": 0.25, "angle_deg": 20.0}
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto scene = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), perr),
            "Sprint 18 D combined Look-Dev bundle pack parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        apply_boss_scene_summary_to_ecs(*scene, rt->ecs(), true);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;

        const Hd2dLookBundlePresetId cycle[4] = {
            Hd2dLookBundlePresetId::tsubasa_hd2d_noon,
            Hd2dLookBundlePresetId::tsubasa_hd2d_night_floodlight,
            Hd2dLookBundlePresetId::tsubasa_hd2d_rain_derby,
            Hd2dLookBundlePresetId::classic_flat
        };

        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            if (slot == 0u) {
                rt->ecs().set_hd2d_look_bundle_preset(cycle[(w / 60u) % 4u], true, 10u);
            }
            if (((w <= 120u) ? ((w % 2u) == 0u) : ((w % 2u) == 1u)) && slot < 20u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t shadow_total = 0u;
        std::uint64_t morph_frames = 0u;
        std::uint64_t bundle_checksum = 14695981039346656037ull;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 600u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
                // Cycle through all 3 HD-2D Look-Dev bundles + classic_flat cleanly (ending on rain_derby).
                const Hd2dLookBundlePresetId target_b = cycle[(f / 60u) % 4u];
                rt->ecs().set_hd2d_look_bundle_preset(target_b, true, 10u);
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            if ((slot % 30u) == 5u) {
                (void)sw_be->execute_base_geometry_sorted_hd2d(
                    cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
                shadow_total += shadow_cnt;
            }
            if (rt->ecs().hd2d_camera_morph_summary().active) {
                ++morph_frames;
            }

            const RenderPerspectiveCameraSpec& cam = rt->ecs().hd2d_camera();
            const RenderSpriteRimSpec& rim = rt->ecs().sprite_rim();
            const RenderDofBloomSpec& db = rt->ecs().dof_bloom();
            const RenderColorGradeSpec& cg = rt->ecs().color_grade();
            const RenderAtmosphereSpec& at = rt->ecs().atmosphere();
            const std::uint64_t q0 =
                (static_cast<std::uint64_t>(std::lround(cam.shadow_softness * 1000.0f)) << 48u) ^
                (static_cast<std::uint64_t>(std::lround(cam.ambient_contrast * 1000.0f)) << 32u) ^
                (static_cast<std::uint64_t>(std::lround(rim.intensity * 1000.0f)) << 16u) ^
                static_cast<std::uint64_t>(std::lround(db.bloom_threshold * 1000.0f));
            const std::uint64_t q1 =
                (static_cast<std::uint64_t>(std::lround(cg.vignette_strength * 1000.0f)) << 48u) ^
                (static_cast<std::uint64_t>(std::lround(cg.contrast * 1000.0f)) << 32u) ^
                (static_cast<std::uint64_t>(std::lround(at.sky_horizon_mix * 1000.0f)) << 16u) ^
                static_cast<std::uint64_t>(std::lround(at.weather_sheen * 1000.0f));
            bundle_checksum = ((bundle_checksum ^ q0) * 1099511628211ull ^ q1) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        // Post-loop dual-backend command verification & supervisory scene round-trip check.
        rt->begin_frame();
        RenderCommandList c_sw(rt->frame_scratch());
        RenderCommandList c_gl(rt->frame_scratch());
        populate_render_commands(rt->ecs(), c_sw, 128, 128);
        populate_render_commands(rt->ecs(), c_gl, 128, 128);
        const bool dual_ok = sw_be->execute(c_sw) && gl_fb->execute(c_gl) &&
                             sw_be->present_surface()->pixels == gl_fb->present_surface()->pixels;
        rt->end_frame(60.0);

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);

        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const std::string esc_same = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? agy::detail::escape_boss_pack_json_string(exp_res->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));

        Sprint18DOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.shadow_total = shadow_total;
        out.morph_frames = morph_frames;
        out.kf_total = rt->replay_fx_recorder().total_recorded();
        out.bundle_checksum = bundle_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.bundle_roundtrip_ok =
            dual_ok &&
            exp_res != nullptr &&
            exp_res->find("hd2d_look_bundle") != nullptr &&
            exp_res->find("hd2d_look_bundle")->find("atmosphere") != nullptr &&
            p_diff.ok &&
            p_diff.root.find("result") != nullptr &&
            p_diff.root.find("result")->find("look_bundle_changed")->bool_value == false;

        rt->shutdown();
        return out;
    };

    const Sprint18DOutcome d1 = run_s18d_30k();
    const Sprint18DOutcome d2 = run_s18d_30k();
    check(d1.allocs == 0u && d2.allocs == 0u,
        "Sprint 18 Wave D combined 30.6k signoff soak executes strictly 0 heap allocations");
    check(d1.bundle_roundtrip_ok && d2.bundle_roundtrip_ok &&
          d1.shadow_total > 0u &&
          d1.shadow_total == d2.shadow_total &&
          d1.morph_frames > 0u &&
          d1.morph_frames == d2.morph_frames &&
          d1.kf_total > 0u &&
          d1.kf_total == d2.kf_total &&
          d1.bundle_checksum == d2.bundle_checksum &&
          d1.digest_hex == d2.digest_hex,
        "Sprint 18 Wave D combined 30.6k signoff soak yields bit-identical bundle checksums, shadows, keyframes, and digest");

    std::cout << "[BENCH_SPRINT18_D_30K] run1_us=" << d1.elapsed_us
              << " run2_us=" << d2.elapsed_us
              << " allocs=" << d1.allocs
              << " morph_frames=" << d1.morph_frames
              << " shadows=" << d1.shadow_total
              << " kf_total=" << d1.kf_total
              << " bundle_hash=" << std::hex << d1.bundle_checksum << std::dec
              << " digest=" << d1.digest_hex.data()
              << "\n";
}

void test_sprint19_wave_a_camera_track_30k_benchmark() {
    struct Sprint19AOutcome {
        std::size_t allocs = 0u;
        long long elapsed_us = 0;
        std::uint64_t track_steps = 0u;
        std::uint64_t seeks = 0u;
        std::uint64_t shadow_total = 0u;
        std::uint64_t kf_total = 0u;
        std::uint64_t track_checksum = 0u;
        std::array<char, 17> digest_hex{};
        bool seek_step_parity_ok = false;
        bool dual_roundtrip_ok = false;
    };

    auto run_s19a_30k = [&]() -> Sprint19AOutcome {
        ClassicFoundationHostConfig cfg{};
        cfg.renderer_mode = ClassicFoundationRendererMode::sw;
        cfg.original_rules_locked = false;
        cfg.supervisory_port.reset();
        cfg.auto_poll_hot_reload_on_end_frame = false;

        auto rt = std::make_unique<ClassicHostFoundationRuntime>();
        check(rt->initialize(cfg), "Sprint 19 A runtime initializes cleanly");

        auto sw_be = std::make_unique<SoftwareRenderBackend>();
        auto gl_fb = std::make_unique<OpenGl33RenderBackend>();
        check(sw_be->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
              gl_fb->initialize(128, 128, ClassicPixelFormat::rgba8888),
            "Sprint 19 A dual backends initialize cleanly");

        for (std::uint32_t s = 0u; s < 24u; ++s) {
            const EntityId eid = 3700u + s;
            (void)rt->ecs().transforms().upsert(eid, Transform2D{
                18.0f + static_cast<float>(s % 6u) * 18.0f,
                22.0f + static_cast<float>(s / 6u) * 24.0f,
                1.0f, 1.0f, 0.0f, 0u});
            (void)rt->ecs().sprites().upsert(eid, SpriteQuad{
                100u + s, 10.0f, 12.0f, 5.0f, 6.0f, 0xFFFFFFFFu, 0u, false, false, true});
        }
        (void)rt->ecs().transforms().upsert(kBallEntityId, Transform2D{64.0f, 64.0f, 1.0f, 1.0f, 0.0f, 0u});
        (void)rt->ecs().sprites().upsert(kBallEntityId, SpriteQuad{
            99u, 8.0f, 8.0f, 4.0f, 4.0f, 0xFFFFFFFFu, 0u, false, false, true});

        const std::string pack = R"({
            "schema_version": 1,
            "hd2d_look_bundle": {"preset": "tsubasa_hd2d_night_floodlight"},
            "camera_track": "kickoff_sweep",
            "rules": [
                {
                    "id": "s19a_shot",
                    "event_kind": "special_shot_launch",
                    "cooldown_frames": 24,
                    "priority": 40,
                    "archetype": "overdrive_aura"
                }
            ]
        })";
        auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
        std::size_t rcount = 0u;
        auto zones = std::make_unique<agy::PitchTriggerZoneTable>();
        auto scene = std::make_unique<agy::BossEventPackSceneSummary>();
        std::string perr;
        check(agy::parse_boss_event_rules_json(pack, *rules, rcount, nullptr, nullptr, zones.get(), scene.get(), perr),
            "Sprint 19 A pack with camera_track parses cleanly");
        (void)rt->boss_event_dispatcher().set_rules(rules->data(), rcount);
        apply_boss_scene_summary_to_ecs(*scene, rt->ecs(), true);

        auto st = std::make_unique<MatchRuntimeState>();
        st->session.phase = FieldSessionPhase::field;
        st->session.current.clock.remaining = 60u;
        MatchStepResult step{};
        SpecialMoveSessionContext sm{};
        sm.move_cost43f = static_cast<std::uint16_t>(220u);

        std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> shadows{};
        std::size_t shadow_cnt = 0u;
        const Hd2dCameraTrackBeatId beats[4] = {
            Hd2dCameraTrackBeatId::kickoff_sweep,
            Hd2dCameraTrackBeatId::shot_dramatic_push,
            Hd2dCameraTrackBeatId::goal_orbit_celebration,
            Hd2dCameraTrackBeatId::halftime_crane
        };

        for (std::uint64_t w = 1u; w <= 240u; ++w) {
            st->last_sequence = w;
            const std::uint64_t slot = (w - 1u) % 60u;
            if (slot == 0u) {
                rt->ecs().set_camera_track_beat(beats[(w / 60u) % 4u], true, true);
            }
            if (slot == 35u) {
                rt->ecs().seek_camera_track_frame(12u, true);
            }
            st->session.phase =
                (slot < 10u) ? FieldSessionPhase::shot_flight_pending : FieldSessionPhase::field;
            if (slot < 10u) {
                st->session.special_move_context = sm;
            } else {
                st->session.special_move_context.reset();
            }
            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            (void)sw_be->execute_base_geometry_sorted_hd2d(
                cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }
        st->session.phase = FieldSessionPhase::field;
        st->session.special_move_context.reset();
        rt->boss_event_dispatcher().reset();

        std::uint64_t track_steps = 0u;
        std::uint64_t seeks = 0u;
        std::uint64_t shadow_total = 0u;
        std::uint64_t track_checksum = 14695981039346656037ull;
        bool seek_step_ok = true;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;
        const auto t0 = std::chrono::steady_clock::now();

        for (std::uint64_t f = 1u; f <= 30600u; ++f) {
            st->last_sequence = 600u + f;
            const std::uint64_t slot = (f - 1u) % 60u;
            if (slot == 0u) {
                st->session.phase = FieldSessionPhase::shot_flight_pending;
                st->session.special_move_context = sm;
                rt->ecs().set_camera_track_beat(beats[(f / 60u) % 4u], true, true);
            } else {
                st->session.phase = FieldSessionPhase::field;
                st->session.special_move_context.reset();
            }
            if (slot == 35u) {
                const std::uint32_t seek_f = static_cast<std::uint32_t>((f / 60u) % 40u);
                const std::uint64_t expected_dig = [&]() noexcept {
                    const RenderPerspectiveCameraSpec ev =
                        evaluate_camera_track_at_frame(rt->ecs().camera_track(), seek_f);
                    return static_cast<std::uint64_t>(std::lround(ev.pitch_tilt_deg * 100.0f)) ^
                           static_cast<std::uint64_t>(std::lround(ev.fov_deg * 100.0f));
                }();
                rt->ecs().seek_camera_track_frame(seek_f, true);
                const RenderPerspectiveCameraSpec& post_cam = rt->ecs().hd2d_camera();
                const std::uint64_t got_dig =
                    static_cast<std::uint64_t>(std::lround(post_cam.pitch_tilt_deg * 100.0f)) ^
                    static_cast<std::uint64_t>(std::lround(post_cam.fov_deg * 100.0f));
                if (got_dig != expected_dig) {
                    seek_step_ok = false;
                }
                ++seeks;
            }

            rt->begin_frame();
            RenderCommandList cmds(rt->frame_scratch());
            populate_render_commands(rt->ecs(), cmds, 128, 128);
            if ((slot % 30u) == 5u) {
                (void)sw_be->execute_base_geometry_sorted_hd2d(
                    cmds, rt->ecs().hd2d_camera(), shadows.data(), shadows.size(), shadow_cnt, true, true);
                shadow_total += shadow_cnt;
            }
            if (rt->ecs().camera_track_player().active) {
                ++track_steps;
            }
            const RenderPerspectiveCameraSpec& cam = rt->ecs().hd2d_camera();
            const std::uint64_t q =
                (static_cast<std::uint64_t>(rt->ecs().camera_track_player().current_frame) << 48u) ^
                (static_cast<std::uint64_t>(std::lround(cam.pitch_tilt_deg * 100.0f)) << 32u) ^
                (static_cast<std::uint64_t>(std::lround(cam.fov_deg * 100.0f)) << 16u) ^
                static_cast<std::uint64_t>(std::lround(cam.camera_height * 10.0f));
            track_checksum = (track_checksum ^ q) * 1099511628211ull;

            rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
            rt->end_frame(60.0);
        }

        const auto t1 = std::chrono::steady_clock::now();
        g_track_thread_heap_allocs = false;

        rt->begin_frame();
        RenderCommandList c_sw(rt->frame_scratch());
        RenderCommandList c_gl(rt->frame_scratch());
        populate_render_commands(rt->ecs(), c_sw, 128, 128);
        populate_render_commands(rt->ecs(), c_gl, 128, 128);
        const bool dual_ok = sw_be->execute(c_sw) && gl_fb->execute(c_gl) &&
                             sw_be->present_surface()->pixels == gl_fb->present_surface()->pixels;
        rt->end_frame(60.0);

        const agy::BossScriptHooksTelemetry hook_tel = rt->boss_event_dispatcher().telemetry();
        auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
            *st, rt->frame_scratch(), rt->persistent_arena(), rt->ecs(), sw_be.get(),
            rt->active_shader(), 60.0, false,
            nullptr, nullptr, nullptr, nullptr, &hook_tel));
        auto bridge = std::make_unique<SupervisoryBridge>(static_cast<std::uint16_t>(0u), false);
        bridge->set_presentation_ecs(&rt->ecs());
        bridge->set_boss_event_dispatcher(&rt->boss_event_dispatcher());
        bridge->update_telemetry(*snap);
        const ClassicJsonParseResult p_exp = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
        const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
        const std::string esc_same = (exp_res != nullptr && exp_res->find("json") != nullptr)
            ? agy::detail::escape_boss_pack_json_string(exp_res->find("json")->string_value)
            : std::string{};
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge->process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));

        Sprint19AOutcome out{};
        out.allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
        out.elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        out.track_steps = track_steps;
        out.seeks = seeks;
        out.shadow_total = shadow_total;
        out.kf_total = rt->replay_fx_recorder().total_recorded();
        out.track_checksum = track_checksum;
        out.digest_hex = snap->arena_telemetry.fx_scene_digest;
        out.seek_step_parity_ok = seek_step_ok;
        out.dual_roundtrip_ok =
            dual_ok &&
            exp_res != nullptr &&
            exp_res->find("camera_track") != nullptr &&
            exp_res->find("camera_track")->find("active")->bool_value == true &&
            p_diff.ok &&
            p_diff.root.find("result") != nullptr &&
            p_diff.root.find("result")->find("camera_track_changed")->bool_value == false;

        rt->shutdown();
        return out;
    };

    const Sprint19AOutcome a1 = run_s19a_30k();
    const Sprint19AOutcome a2 = run_s19a_30k();
    check(a1.allocs == 0u && a2.allocs == 0u,
        "Sprint 19 Wave A 30.6k camera track soak executes strictly 0 heap allocations");
    check(a1.seek_step_parity_ok && a2.seek_step_parity_ok &&
          a1.dual_roundtrip_ok && a2.dual_roundtrip_ok &&
          a1.track_steps > 0u && a1.track_steps == a2.track_steps &&
          a1.seeks > 0u && a1.seeks == a2.seeks &&
          a1.shadow_total > 0u && a1.shadow_total == a2.shadow_total &&
          a1.kf_total > 0u && a1.kf_total == a2.kf_total &&
          a1.track_checksum == a2.track_checksum &&
          a1.digest_hex == a2.digest_hex,
        "Sprint 19 Wave A 30.6k camera track soak produces bit-identical checksums, seeks, shadows, keyframes, and digest");

    std::cout << "[BENCH_SPRINT19_A_30K] run1_us=" << a1.elapsed_us
              << " run2_us=" << a2.elapsed_us
              << " allocs=" << a1.allocs
              << " track_steps=" << a1.track_steps
              << " seeks=" << a1.seeks
              << " shadows=" << a1.shadow_total
              << " kf_total=" << a1.kf_total
              << " track_hash=" << std::hex << a1.track_checksum << std::dec
              << " digest=" << a1.digest_hex.data()
              << "\n";
}

} // namespace

int main() {
    try {
        test_arena_10000_frames_and_34_stage_cache_stress();
        test_ecs_and_software_backend_weather_aura_stress();
        test_supervisory_bridge_adversarial_json_and_tcp_fuzz();
        test_sim_event_bus_zero_heap_allocations_10000_frames();
        test_combined_10000_frame_multi_system_stress_and_gpu();
        test_sprint4_architecture_invariants_and_original_lockout();
        test_20000_frame_deterministic_soak_and_capacity_bounds();
        test_50_cycle_original_rebirth_zero_alloc_mode_switch();
        test_20000_frame_watch_tick_and_replay_fx_zero_alloc_benchmark();
        test_30000_frame_full_combined_zero_alloc_benchmark();
        test_sprint9_multi_shader_zone_switch_zero_alloc();
        test_sprint10_wave_d_30k_stress_benchmark();
        test_sprint11_wave_b_30k_zero_alloc_benchmark();
        test_sprint11_wave_c_multi_pack_rollback_30k_benchmark();
        test_sprint11_wave_d_30k_incremental_export_benchmark();
        test_sprint12_wave_a_30k_saturation_benchmark();
        test_sprint12_wave_b_30k_weather_lighting_shader_matrix_benchmark();
        test_sprint12_wave_c_30k_zones_priority_fog_derby_benchmark();
        test_sprint12_wave_d_full_match_30k_end_to_end_signoff_benchmark();
        test_sprint13_wave_a_30k_arena_high_water_and_scene_diff_benchmark();
        test_sprint13_wave_b_30k_preemption_and_arena_snapshot_reset_benchmark();
        test_sprint13_wave_c_30k_stage_cache_lighting_uniforms_fog_derby_benchmark();
        test_sprint13_wave_d_full_stack_30k_soak();
        test_sprint14_wave_a_shader_morph_ambient_rig_30k();
        test_sprint14_wave_b_ambient_rig_morph_scene_roundtrip_30k();
        test_sprint14_wave_c_event_triggered_rig_morph_30k();
        test_sprint14_wave_d_full_stack_30k_soak();
        test_sprint15_wave_a_hd2d_dof_pipeline_30k();
        test_sprint15_wave_b_hd2d_shadow_fog_rules_30k();
        test_sprint15_wave_c_hd2d_camera_morph_30k();
        test_sprint15_wave_d_full_stack_30k();
        test_sprint16_wave_a_preset_and_shadow_30k();
        test_sprint16_wave_b_presets_shadows_bloom_30k();
        test_sprint16_wave_c_replay_keyframes_and_fog_tint_30k();
        test_sprint16_wave_d_full_stack_30k();
        test_sprint17_wave_a_shadow_softness_contrast_30k();
        test_sprint17_wave_b_sprite_rim_30k();
        test_sprint17_wave_c_morph_rim_replay_fx_30k();
        test_sprint17_wave_d_lookdev_bundle_signoff_30k();
        test_sprint18_wave_a_dof_bloom_signoff_30k();
        test_sprint18_wave_b_color_grade_signoff_30k();
        test_sprint18_wave_c_atmosphere_signoff_30k();
        test_sprint18_wave_d_combined_30k_signoff();
        test_sprint19_wave_a_camera_track_30k_benchmark();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
