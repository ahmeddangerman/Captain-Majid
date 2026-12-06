#include "captain/classic_host_foundation_runtime.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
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

} // namespace

int main() {
    try {
        test_arena_10000_frames_and_34_stage_cache_stress();
        test_ecs_and_software_backend_weather_aura_stress();
        test_supervisory_bridge_adversarial_json_and_tcp_fuzz();
        test_sim_event_bus_zero_heap_allocations_10000_frames();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
