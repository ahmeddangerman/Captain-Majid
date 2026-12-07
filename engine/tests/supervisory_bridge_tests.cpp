#include "captain/supervisory_bridge.hpp"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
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

class LoopbackTestClient {
public:
    explicit LoopbackTestClient(std::uint16_t port) {
#ifdef _WIN32
        WSADATA data{};
        wsa_ok_ = (WSAStartup(MAKEWORD(2, 2), &data) == 0);
        check(wsa_ok_, "WSAStartup succeeded");
#endif
        sock_ = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        check(sock_ != kInvalidSock, "test client socket created");
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(port);
        check(::connect(sock_, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0,
            "test client connected to 127.0.0.1");
    }

    ~LoopbackTestClient() {
#ifdef _WIN32
        if (sock_ != kInvalidSock) {
            closesocket(sock_);
        }
        if (wsa_ok_) {
            WSACleanup();
        }
#else
        if (sock_ != kInvalidSock) {
            ::close(sock_);
        }
#endif
    }

    void send_line(const std::string& line) {
        const std::string msg = line + "\n";
        const auto sent = ::send(sock_, msg.data(), static_cast<int>(msg.size()), 0);
        check(sent == static_cast<int>(msg.size()), "test client sent full line");
    }

    std::string recv_line_polling(SupervisoryBridge& bridge) {
        char buf[1024];
        for (int attempt = 0; attempt < 100; ++attempt) {
            bridge.poll();
            const std::size_t nl = recv_buf_.find('\n');
            if (nl != std::string::npos) {
                std::string out = recv_buf_.substr(0u, nl);
                recv_buf_.erase(0u, nl + 1u);
                return out;
            }
#ifdef _WIN32
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(sock_, &rfds);
            timeval tv{0, 5000};
            if (::select(0, &rfds, nullptr, nullptr, &tv) > 0) {
                const int n = ::recv(sock_, buf, sizeof(buf), 0);
                if (n > 0) {
                    recv_buf_.append(buf, static_cast<std::size_t>(n));
                }
            }
#else
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            const ssize_t n = ::recv(sock_, buf, sizeof(buf), MSG_DONTWAIT);
            if (n > 0) {
                recv_buf_.append(buf, static_cast<std::size_t>(n));
            }
#endif
        }
        return {};
    }

private:
#ifdef _WIN32
    using SockType = SOCKET;
    static constexpr SockType kInvalidSock = INVALID_SOCKET;
    bool wsa_ok_ = false;
#else
    using SockType = int;
    static constexpr SockType kInvalidSock = -1;
#endif
    SockType sock_ = kInvalidSock;
    std::string recv_buf_{};
};

void test_original_rules_lockout_and_rebirth_commands() {
    SupervisoryBridge bridge(0u, true);
    check(bridge.original_rules_locked(), "bridge defaults to Original rules lockout");

    const std::string ping_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\",\"params\":{}}");
    check(ping_resp.find("\"pong\":true") != std::string::npos, "ping returns pong=true");

    // In Original mode, visual mutation commands are strictly locked out.
    const std::string locked_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_environment_lighting\","
        "\"params\":{\"ambient_r\":0.4,\"ambient_intensity\":0.5}}");
    const std::string locked_boss = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"trigger_boss_moment\","
        "\"params\":{\"archetype\":\"overdrive_aura\"}}");
    check(locked_resp.find("-32001") != std::string::npos &&
          locked_boss.find("-32001") != std::string::npos,
        "Original mode returns -32001 lockout error for lighting and boss moments");
    check(bridge.drain_commands().empty(), "locked out command does not enqueue");

    // Unlock for Rebirth/Mod mode.
    bridge.set_original_rules_locked(false);
    const std::string env_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_environment_lighting\","
        "\"params\":{\"ambient_r\":0.6,\"ambient_g\":0.7,\"ambient_b\":1.0,\"ambient_intensity\":0.8}}");
    const std::string light_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"spawn_point_light\","
        "\"params\":{\"entity_id\":1005,\"x\":128.0,\"y\":110.0,\"radius\":64.0,\"intensity\":1.5}}");
    const std::string burst_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"trigger_particle_burst\","
        "\"params\":{\"x\":128.0,\"y\":110.0,\"count\":12,\"additive\":true}}");
    const std::string shader_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_shader_preset\","
        "\"params\":{\"preset\":\"crt_scanlines\"}}");
    const std::string boss_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"trigger_boss_moment\","
        "\"params\":{\"archetype\":\"keeper_iron_wall\",\"entity_id\":102}}");
    const std::string snow_boss_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":71,\"method\":\"trigger_boss_moment\","
        "\"params\":{\"archetype\":\"stadium_snow\",\"entity_id\":102}}");
    const std::string spot_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":72,\"method\":\"spawn_spot_light\","
        "\"params\":{\"entity_id\":1006,\"x\":64.0,\"y\":16.0,\"direction_rad\":1.57,\"cone_half_angle_rad\":0.45,\"range\":150.0,\"intensity\":1.6}}");
    const std::string weather_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":73,\"method\":\"trigger_weather\","
        "\"params\":{\"weather\":\"night_championship\",\"intensity\":0.9}}");
    const std::string boss_bad = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"trigger_boss_moment\","
        "\"params\":{\"archetype\":\"unknown_mode\"}}");
    check(env_ok.find("\"accepted\":true") != std::string::npos &&
          light_ok.find("\"accepted\":true") != std::string::npos &&
          burst_ok.find("\"accepted\":true") != std::string::npos &&
          shader_ok.find("\"accepted\":true") != std::string::npos &&
          boss_ok.find("\"archetype\":\"keeper_iron_wall\"") != std::string::npos &&
          snow_boss_ok.find("\"archetype\":\"stadium_snow\"") != std::string::npos &&
          spot_ok.find("\"accepted\":true") != std::string::npos &&
          weather_ok.find("\"weather\":\"night_championship\"") != std::string::npos &&
          boss_ok.find("\"ar_is_rtl\":true") != std::string::npos &&
          boss_bad.find("-32602") != std::string::npos,
        "Rebirth mode accepts lighting, point/spot light, particle burst, shader, weather, and trigger_boss_moment RPC");

    const std::vector<SupervisoryCommand> cmds = bridge.drain_commands();
    check(cmds.size() == 8u, "eight supervisory commands queued");

    PresentationEcsWorld ecs;
    ecs.transforms().upsert(102u, Transform2D{60.0f, 80.0f, 1.0f, 1.0f, 0.0f, 10u});
    SoftwareRenderBackend backend;
    backend.initialize(160, 120);
    ClassicShaderPreset shader{};

    // Verify apply_supervisory_command still enforces original_rules_locked defense-in-depth.
    check(!apply_supervisory_command(cmds[0], ecs, &backend, shader, true),
        "apply_supervisory_command refuses mutation when Original rules locked");
    for (const auto& cmd : cmds) {
        check(apply_supervisory_command(cmd, ecs, &backend, shader, false),
            "apply_supervisory_command applies in Rebirth mode");
    }
    check(ecs.boss_auras().contains(102u), "trigger_boss_moment attaches boss aura to target entity");
    check(ecs.point_lights().contains(1005u), "point light spawned in ECS");
    check(ecs.spot_lights().contains(1006u), "spot light spawned in ECS");
    check(ecs.weather_state().kind == StadiumWeatherKind::night_championship,
        "night_championship weather applied via RPC");
    check(ecs.particles().size() >= 12u, "particle bursts spawned in ECS");
    check(shader.id == ClassicShaderPresetId::crt_scanlines, "shader preset updated");
}

void test_loopback_tcp_streaming_and_telemetry() {
    auto state = std::make_unique<MatchRuntimeState>();
    state->session.phase = FieldSessionPhase::player_control;
    state->session.current.clock.remaining = 115u;

    FrameScratchArena scratch(32768u);
    scratch.begin_frame();
    (void)scratch.allocate(512u);
    scratch.end_frame();

    MatchPersistentArena persistent(65536u);
    PresentationEcsWorld ecs;
    SoftwareRenderBackend backend;
    backend.initialize(128, 128);
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, false);
    check(bridge.start(), "supervisory TCP server binds 127.0.0.1");
    check(bridge.bound_port() != 0u, "ephemeral localhost port assigned");

    SupervisoryTelemetrySnapshot snap = make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, ecs, &backend, shader, 60.1, false);
    bridge.update_telemetry(snap);

    LoopbackTestClient client(bridge.bound_port());
    bridge.poll();
    check(bridge.connected_client_count() == 1u, "client accepted on 127.0.0.1");

    client.send_line("{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"get_telemetry\",\"params\":{}}");
    const std::string tel = client.recv_line_polling(bridge);
    check(tel.find("\"match_phase\":\"player_control\"") != std::string::npos &&
          tel.find("\"peak_bytes\":512") != std::string::npos &&
          tel.find("\"match_clock\":115") != std::string::npos,
        "get_telemetry streams live phase, clock, and arena peak high-water mark");

    client.send_line("{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"subscribe_telemetry\",\"params\":{\"interval_frames\":1}}");
    const std::string sub = client.recv_line_polling(bridge);
    check(sub.find("\"subscribed\":true") != std::string::npos, "subscribe_telemetry acknowledged");

    const std::string pushed = client.recv_line_polling(bridge);
    check(pushed.find("\"method\":\"telemetry.frame\"") != std::string::npos,
        "subscribed client receives live telemetry.frame notification");

    bridge.stop();
}

void write_test_file(const std::filesystem::path& path, std::string_view content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Cannot write test file");
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
}

struct ScopedTempBridgeModDir {
    std::filesystem::path path;
    explicit ScopedTempBridgeModDir(const char* name) {
        const auto stamp = static_cast<unsigned long long>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        path = std::filesystem::temp_directory_path() /
               ("cmj_bridge_mod_" + std::string(name) + "_" + std::to_string(stamp));
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path);
    }
    ~ScopedTempBridgeModDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void test_frame_profiler_rolling_history_and_reload_mod_pack_rpc() {
    FrameProfiler profiler;
    for (std::uint64_t i = 1u; i <= 150u; ++i) {
        profiler.push_completed_sample(100u + i, 50u, 200u, 25u, i * 10u);
    }
    const FrameProfilerSnapshot prof = profiler.snapshot();
    check(prof.sample_count == kFrameProfilerHistoryCapacity,
        "profiler ring buffer caps at 120 frames");
    check(prof.sim_us == 250u && prof.ecs_us == 50u &&
          prof.render_us == 200u && prof.audio_us == 25u &&
          prof.frame_total_us == 1500u,
        "profiler records per-phase microsecond breakdown");
    // Last 120 samples are 31*10..150*10 = 310..1500. Mean = (310 + 1500)/2 = 905.0.
    check(prof.frame_history_us[0] == 310u && prof.frame_history_us[119] == 1500u,
        "profiler history orders oldest to newest across wraparound");
    check(std::abs(prof.avg_frame_us - 905.0) < 0.01, "avg_frame_us matches rolling mean");
    // 95% of 120 = index 113 (114th item) -> 310 + 113*10 = 1440.
    // 99% of 120 = index 118 (119th item) -> 310 + 118*10 = 1490.
    check(prof.p95_frame_us == 1440u, "p95_frame_us matches exact 95th percentile");
    check(prof.p99_frame_us == 1490u && std::abs(prof.within_60hz_budget_pct - 100.0) < 0.01,
        "p99_frame_us matches 99th percentile and within_60hz_budget_pct is 100.0 for fast frames");

    // Verify 60 Hz budget compliance drops and p99 rises when 2 overrun samples are pushed (rank 119 of 120).
    FrameProfiler budget_check = profiler;
    budget_check.push_completed_sample(100u, 50u, 200u, 25u, kFrameBudget60HzUs + 5000u);
    budget_check.push_completed_sample(100u, 50u, 200u, 25u, kFrameBudget60HzUs + 5000u);
    check(budget_check.snapshot().within_60hz_budget_pct < 99.0 &&
          budget_check.snapshot().p99_frame_us == kFrameBudget60HzUs + 5000u,
        "p99_frame_us and within_60hz_budget_pct track 60 Hz frame budget overruns");

    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(16384u);
    scratch.begin_frame();
    scratch.end_frame();
    MatchPersistentArena persistent(16384u);
    PresentationEcsWorld ecs;
    SoftwareRenderBackend backend;
    backend.initialize(128, 128);
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts on loopback");
    const SupervisoryTelemetrySnapshot snap = make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, ecs, &backend, shader, 60.0, true, &prof);
    bridge.update_telemetry(snap);

    // Telemetry read-only stats stay allowed and stream profiler payload in get_telemetry and telemetry.frame.
    const std::string tel_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_resp.find("\"profiler\":{\"sim_us\":250") != std::string::npos &&
          tel_resp.find("\"p95_frame_us\":1440") != std::string::npos &&
          tel_resp.find("\"p99_frame_us\":1490") != std::string::npos &&
          tel_resp.find("\"within_60hz_budget_pct\":100.0000") != std::string::npos &&
          tel_resp.find("\"frame_history_us\":[310,") != std::string::npos,
        "get_telemetry includes full profiler breakdown, p99_frame_us, within_60hz_budget_pct, and 120-frame history");

    LoopbackTestClient client(bridge.bound_port());
    bridge.poll();
    client.send_line("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"subscribe_telemetry\",\"params\":{\"interval_frames\":1}}");
    (void)client.recv_line_polling(bridge);
    const std::string frame_msg = client.recv_line_polling(bridge);
    check(frame_msg.find("\"method\":\"telemetry.frame\"") != std::string::npos &&
          frame_msg.find("\"profiler\":{\"sim_us\":250") != std::string::npos &&
          frame_msg.find("\"p95_frame_us\":1440") != std::string::npos,
        "telemetry.frame notification streams profiler breakdown");

    // Create a valid mod pack on disk and exercise reload_mod_pack RPC.
    ScopedTempBridgeModDir dir("rpc");
    write_test_file(
        dir.path / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"bridge.rpc.test\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"RPC Test\",\"ar\":\"اختبار\",\"ja\":\"テスト\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}");
    write_test_file(
        dir.path / "shader_preset.json",
        "{\"id\":\"crt_scanlines\",\"name\":\"rpc_crt\",\"scanline_strength\":0.30}");
    write_test_file(
        dir.path / "rules.json",
        "{\"schema_version\":1,\"preset\":\"original\"}");

    // Invalid params -> -32602.
    const std::string bad_param = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"reload_mod_pack\",\"params\":{\"path\":123}}");
    check(bad_param.find("-32602") != std::string::npos, "invalid reload_mod_pack params return -32602");

    // Presentation-only pack (rules preset=original) succeeds even when original_rules_locked=true!
    const std::string pack_path_json = dir.path.generic_u8string();
    const std::string ok_orig = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"reload_mod_pack\","
        "\"params\":{\"path\":\"" + pack_path_json + "\"}}");
    check(ok_orig.find("\"reloaded\":true") != std::string::npos &&
          ok_orig.find("\"rolled_back\":false") != std::string::npos &&
          ok_orig.find("\"affects_rules\":false") != std::string::npos,
        "presentation/original-rules pack reloads cleanly even when original_rules_locked=true");
    check(bridge.drain_commands().size() == 1u, "reload_mod_pack enqueues runtime apply command");

    // Edit shader_preset.json with broken JSON -> reports rolled_back=true, error!=empty, keeps last-good!
    write_test_file(dir.path / "shader_preset.json", "{ invalid");
    const std::string rolled = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"reload_mod_pack\",\"params\":{}}");
    check(rolled.find("\"reloaded\":false") != std::string::npos &&
          rolled.find("\"rolled_back\":true") != std::string::npos &&
          rolled.find("\"deltas\":[") != std::string::npos &&
          rolled.find("shader_preset.json") != std::string::npos,
        "broken shader JSON returns rolled_back=true and delta list");
    check(bridge.drain_commands().empty(), "failed reload does not enqueue apply command");

    // Fix shader, break rules to preset=story while original_rules_locked=true -> -32001!
    write_test_file(
        dir.path / "shader_preset.json",
        "{\"id\":\"crt_scanlines\",\"name\":\"rpc_crt2\",\"scanline_strength\":0.40}");
    write_test_file(
        dir.path / "rules.json",
        "{\"schema_version\":1,\"preset\":\"story\"}");
    const std::string locked_rules = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"reload_mod_pack\",\"params\":{}}");
    check(locked_rules.find("-32001") != std::string::npos,
        "rules-affecting mod reload returns -32001 when original_rules_locked=true");

    // Telemetry remains allowed after lockout.
    const std::string tel_after = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_after.find("\"result\"") != std::string::npos,
        "read-only telemetry remains allowed after -32001 mod reload lockout");

    // Unlock Rebirth mode -> rules-affecting reload now succeeds!
    bridge.set_original_rules_locked(false);
    const std::string unlocked = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"reload_mod_pack\",\"params\":{\"force\":true}}");
    check(unlocked.find("\"reloaded\":true") != std::string::npos &&
          unlocked.find("\"affects_rules\":true") != std::string::npos &&
          unlocked.find("rules.json") != std::string::npos,
        "rules-affecting mod reload succeeds when original_rules_locked=false");
    const auto drained = bridge.drain_commands();
    check(drained.size() == 1u && drained[0].kind == SupervisoryCommandKind::reload_mod_pack,
        "reload_mod_pack enqueues SupervisoryCommandKind::reload_mod_pack");
    check(apply_supervisory_command(drained[0], ecs, &backend, shader, false) &&
          shader.name == "rpc_crt2",
        "apply_supervisory_command applies hot-reloaded shader preset");

    bridge.stop();
}

void test_custom_shader_rpc_and_recent_sim_events_telemetry() {
    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(65536u);
    MatchPersistentArena persistent;
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    backend->initialize(256, 240, ClassicPixelFormat::rgba8888);
    const ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    auto bus = std::make_unique<SimPresentationEventBus>();
    MatchStepResult step{};
    state->last_sequence = 10u;
    state->session.phase = FieldSessionPhase::goal_celebration_pending;
    state->session.score = MatchScoreContext{2u, 1u, 0u};
    (void)bus->observe_step(*state, step, true);
    const SimPresentationEventSummary ev_summary = bus->summary();

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts for custom shader + sim_events test");
    auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, true, nullptr, nullptr, nullptr, &ev_summary));
    bridge.update_telemetry(*snap);

    // Classic Original locks out set_custom_shader and clear_custom_shader with -32001.
    const std::string locked_set = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_custom_shader\",\"params\":{\"source\":\"#version 330 core\\nout vec4 FragColor;\\nvoid main(){ FragColor = vec4(1.0); }\"}}");
    const std::string locked_clr = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"clear_custom_shader\",\"params\":{}}");
    check(locked_set.find("-32001") != std::string::npos &&
          locked_clr.find("-32001") != std::string::npos,
        "set_custom_shader and clear_custom_shader return -32001 when original_rules_locked=true");

    // Telemetry reports custom_shader and recent_sim_events objects.
    const std::string tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel.find("\"custom_shader\":{\"active\":false") != std::string::npos &&
          tel.find("\"recent_sim_events\":{\"total_emitted\":1") != std::string::npos &&
          tel.find("\"kind\":\"goal_scored\"") != std::string::npos,
        "get_telemetry exposes custom_shader inspection object and recent_sim_events");

    // Unlock Rebirth mode and test sandbox rejection + valid file load + clear_custom_shader.
    bridge.set_original_rules_locked(false);
    const std::string bad_sandbox = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_custom_shader\",\"params\":{\"source\":\"#version 330 core\\n#include \\\"evil.glsl\\\"\\nout vec4 FragColor;\\nvoid main(){ FragColor = vec4(1.0); }\"}}");
    check(bad_sandbox.find("-32602") != std::string::npos &&
          bridge.custom_shader_status().rollback_count == 1u &&
          !bridge.custom_shader_status().validation_ok,
        "sandbox violation increments custom_shader rollback_count cleanly");

    ScopedTempBridgeModDir dir("glsl_rpc");
    const std::filesystem::path glsl_path = dir.path / "crt_test.glsl";
    write_test_file(
        glsl_path,
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "void main() { FragColor = texture(uTexture, vTexCoord); }\n");

    const std::string ok_set = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_custom_shader\","
        "\"params\":{\"path\":\"" + glsl_path.generic_u8string() + "\"}}");
    check(ok_set.find("\"accepted\":true") != std::string::npos &&
          ok_set.find("\"validation_ok\":true") != std::string::npos &&
          bridge.custom_shader_status().active,
        "valid GLSL path activates custom_shader over JSON-RPC");
    const auto cmds = bridge.drain_commands();
    check(cmds.size() == 1u && cmds[0].kind == SupervisoryCommandKind::set_custom_shader,
        "set_custom_shader enqueues SupervisoryCommandKind::set_custom_shader");

    const std::string ok_clr = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"clear_custom_shader\",\"params\":{}}");
    check(ok_clr.find("\"cleared\":true") != std::string::npos &&
          !bridge.custom_shader_status().active,
        "clear_custom_shader clears active flag and enqueues clear command");

    // Verify ArenaBudgetSnapshot / arena_telemetry + frame_budget_overrun_count (> 16667 us).
    FrameProfiler prof;
    prof.push_completed_sample(200u, 100u, 300u, 50u, 12000u);
    prof.push_completed_sample(500u, 400u, 16000u, 100u, 17000u);
    prof.push_completed_sample(600u, 500u, 18000u, 100u, 19200u);
    const FrameProfilerSnapshot prof_snap = prof.snapshot();
    check(prof_snap.frame_budget_overrun_count == 2u,
        "FrameProfiler counts frames exceeding 16667us budget");

    scratch.begin_frame();
    (void)scratch.allocate(512u, 64u);
    scratch.end_frame();
    agy::BossScriptHooksTelemetry script_hooks{};
    script_hooks.rules_loaded = 4u;
    script_hooks.triggers_fired = 1u;
    script_hooks.has_last_trigger = true;
    script_hooks.last_triggered_archetype = agy::BossMomentArchetype::overdrive_aura;
    script_hooks.last_event_kind = SimPresentationEventKind::special_shot_launch;

    auto arena_snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, false,
        &prof_snap, nullptr, nullptr, &ev_summary, &script_hooks));
    bridge.update_telemetry(*arena_snap);
    const std::string arena_tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"get_telemetry\",\"params\":{}}");
    check(arena_tel.find("\"arena_telemetry\":{\"scratch_peak_bytes\":") != std::string::npos &&
          arena_tel.find("\"scratch_capacity_bytes\":") != std::string::npos &&
          arena_tel.find("\"match_arena_used_bytes\":") != std::string::npos &&
          arena_tel.find("\"match_arena_capacity_bytes\":") != std::string::npos &&
          arena_tel.find("\"overflow_count\":0") != std::string::npos &&
          arena_tel.find("\"frame_budget_overrun_count\":2") != std::string::npos &&
          arena_tel.find("\"script_hooks\":{\"rules_loaded\":4,\"triggers_fired\":1,"
                         "\"last_triggered_archetype\":\"overdrive_aura\","
                         "\"last_event_kind\":\"special_shot_launch\","
                         "\"last_triggered_pitch_zone\":\"none\"}") != std::string::npos,
        "get_telemetry exposes complete arena_telemetry budget and script_hooks telemetry");
    bridge.stop();
}

void test_get_event_trace_timeline_and_since_sequence() {
    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(65536u);
    MatchPersistentArena persistent;
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    backend->initialize(256, 240, ClassicPixelFormat::rgba8888);
    const ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    auto bus = std::make_unique<SimPresentationEventBus>();
    MatchStepResult step{};

    // Baseline step, then 3 distinct sequenced events (seq 10, 20, 30).
    state->last_sequence = 1u;
    (void)bus->observe_step(*state, step, true);

    state->last_sequence = 10u;
    state->pass_stage = MatchPassStage::flight_ready;
    state->pass_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(128u * 256u),
        static_cast<std::uint16_t>(120u * 256u),
        0u, 0u, 0u, 0u};
    state->session.current.field.ball_owner = 9u;
    (void)bus->observe_step(*state, step, true);

    state->last_sequence = 20u;
    state->pass_stage = MatchPassStage::none;
    state->session.phase = FieldSessionPhase::shot_flight_pending;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(210u);
    state->session.special_move_context = sm;
    (void)bus->observe_step(*state, step, true);

    state->last_sequence = 30u;
    state->session.phase = FieldSessionPhase::goal_celebration_pending;
    state->session.score = MatchScoreContext{1u, 0u, 0u};
    (void)bus->observe_step(*state, step, true);

    SupervisoryBridge bridge(0u, true); // Works even when Original locked (read-only timeline)!
    check(bridge.start(), "bridge starts for get_event_trace test");
    bridge.set_sim_event_bus(bus.get());

    agy::BossScriptHooksTelemetry sh{};
    sh.rules_loaded = 6u;
    sh.triggers_fired = 2u;
    sh.has_last_trigger = true;
    sh.last_triggered_archetype = agy::BossMomentArchetype::floodlight_surge;
    sh.last_event_kind = SimPresentationEventKind::goal_scored;
    const SimPresentationEventSummary ev_sum = bus->summary();
    auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, true,
        nullptr, nullptr, nullptr, &ev_sum, &sh));
    bridge.update_telemetry(*snap);

    const std::string full_trace = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"get_event_trace\",\"params\":{}}");
    check(full_trace.find("\"returned_count\":3") != std::string::npos &&
          full_trace.find("\"total_emitted\":3") != std::string::npos &&
          full_trace.find("\"sequence\":10") != std::string::npos &&
          full_trace.find("\"sequence\":20") != std::string::npos &&
          full_trace.find("\"sequence\":30") != std::string::npos &&
          full_trace.find("\"kind\":\"special_shot_launch\"") != std::string::npos &&
          full_trace.find("\"script_hooks\":{\"rules_loaded\":6,\"triggers_fired\":2") != std::string::npos,
        "get_event_trace returns full ring events and script_hooks summary even when Original locked");

    const std::string filtered_trace = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":102,\"method\":\"get_event_trace\",\"params\":{\"since_sequence\":15}}");
    check(filtered_trace.find("\"since_sequence\":15") != std::string::npos &&
          filtered_trace.find("\"returned_count\":2") != std::string::npos &&
          filtered_trace.find("\"sequence\":10") == std::string::npos &&
          filtered_trace.find("\"sequence\":20") != std::string::npos &&
          filtered_trace.find("\"sequence\":30") != std::string::npos,
        "get_event_trace since_sequence filters strictly > since_sequence");

    const std::string bad_param = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":103,\"method\":\"get_event_trace\",\"params\":{\"since_sequence\":\"bad\"}}");
    check(bad_param.find("-32602") != std::string::npos,
        "invalid since_sequence returns -32602");

    bridge.stop();
}

void test_get_foundation_manifest_rpc() {
    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for manifest check");

    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(96u * 1024u);
    MatchPersistentArena persistent(192u * 1024u);
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    backend->initialize(256, 240, ClassicPixelFormat::rgba8888);
    const ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    auto snap = std::make_unique<SupervisoryTelemetrySnapshot>(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, true));
    bridge.update_telemetry(*snap);

    const std::string manifest = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":104,\"method\":\"get_foundation_manifest\",\"params\":{}}");
    check(manifest.find("\"scratch_capacity_bytes\":98304") != std::string::npos &&
          manifest.find("\"match_arena_capacity_bytes\":196608") != std::string::npos &&
          manifest.find("\"max_point_lights\":16") != std::string::npos &&
          manifest.find("\"max_spot_lights\":8") != std::string::npos &&
          manifest.find("\"max_particles\":1024") != std::string::npos &&
          manifest.find("\"max_boss_event_rules\":16") != std::string::npos &&
          manifest.find("\"max_lighting_keyframes\":8") != std::string::npos &&
          manifest.find("\"replay_fx_capacity\":128") != std::string::npos &&
          manifest.find("\"rule_count\":0") != std::string::npos &&
          manifest.find("\"required_zone_rule_count\":0") != std::string::npos &&
          manifest.find("\"pool_caps\":{\"point_lights\":16,\"spot_lights\":8,\"particles\":1024,\"shockwaves\":32,\"auras\":32,\"emitters\":8,\"trigger_zones\":8,\"boss_rules\":16}") != std::string::npos &&
          manifest.find("\"supported_weather\":[\"clear\",") != std::string::npos &&
          manifest.find("\"night_championship\"") != std::string::npos &&
          manifest.find("\"supported_archetypes\":[\"overdrive_aura\",") != std::string::npos &&
          manifest.find("\"supported_shader_uniforms\":[\"u_time_sec\",\"u_ball_uv\",\"u_camera_shake\",\"u_boss_intensity\"]") != std::string::npos &&
          manifest.find("\"sandbox_shader_uniforms\":[\"u_time_sec\",\"u_ball_uv\",\"u_camera_shake\",\"u_boss_intensity\"]") != std::string::npos &&
          manifest.find("\"supported_event_kinds\":[\"ball_kick\",") != std::string::npos,
        "get_foundation_manifest exposes capacities, limits, and supported enums in Original mode");

    bridge.stop();
}

void test_get_replay_fx_keyframes_rpc() {
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs k1{};
    k1.step_sequence = 15u;
    k1.period_progress_pct = 25.0f;
    k1.weather_kind_id = static_cast<std::uint8_t>(StadiumWeatherKind::stadium_snow);
    k1.boss_moment_triggered = true;
    k1.boss_archetype_id = static_cast<std::uint8_t>(agy::BossMomentArchetype::stadium_snow);
    k1.wind_x = -12.0f;
    k1.camera_trauma = 0.70f;
    k1.ball_x = 192.0f;
    k1.ball_y = 104.0f;
    check(rec->record_if_triggered(k1, true), "replay fx k1 recorded");

    ReplayFxObserveInputs k2 = k1;
    k2.step_sequence = 42u;
    k2.period_progress_pct = 62.5f;
    k2.custom_glsl_active = true;
    k2.custom_glsl_revision = 1u;
    k2.has_major_sim_event = true;
    k2.boss_moment_triggered = false;
    check(rec->record_if_triggered(k2, true), "replay fx k2 recorded");

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts for replay fx keyframe query in Original mode");
    bridge.set_replay_fx_recorder(rec.get());

    const std::string all_kf = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":105,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}");
    check(all_kf.find("\"total_recorded\":2") != std::string::npos &&
          all_kf.find("\"returned_count\":2") != std::string::npos &&
          all_kf.find("\"step_sequence\":15") != std::string::npos &&
          all_kf.find("\"weather\":\"stadium_snow\"") != std::string::npos &&
          all_kf.find("\"boss_archetype\":\"stadium_snow\"") != std::string::npos &&
          all_kf.find("\"custom_glsl_active\":true") != std::string::npos &&
          all_kf.find("\"custom_glsl_reload\"") != std::string::npos,
        "get_replay_fx_keyframes returns deterministic scrubbing payload cleanly");

    const std::string filt_kf = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":106,\"method\":\"get_replay_fx_keyframes\",\"params\":{\"since_sequence\":20}}");
    check(filt_kf.find("\"since_sequence\":20") != std::string::npos &&
          filt_kf.find("\"returned_count\":1") != std::string::npos &&
          filt_kf.find("\"step_sequence\":15") == std::string::npos &&
          filt_kf.find("\"step_sequence\":42") != std::string::npos,
        "get_replay_fx_keyframes since_sequence filters strictly > since_sequence");

    const std::string bad_kf = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":107,\"method\":\"get_replay_fx_keyframes\",\"params\":{\"bogus\":1}}");
    check(bad_kf.find("-32602") != std::string::npos,
        "unknown get_replay_fx_keyframes parameter rejected with -32602");

    bridge.stop();
}

void test_camera_director_override_rpc() {
    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for camera director test");

    const std::string locked_set = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":108,\"method\":\"set_camera_override\",\"params\":{\"zoom\":1.2}}");
    check(locked_set.find("-32001") != std::string::npos,
        "set_camera_override locked out with -32001 in Classic Original mode");
    const std::string locked_clr = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":109,\"method\":\"clear_camera_override\",\"params\":{}}");
    check(locked_clr.find("-32001") != std::string::npos,
        "clear_camera_override locked out with -32001 in Classic Original mode");

    bridge.set_original_rules_locked(false);
    const std::string bad_zoom = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":110,\"method\":\"set_camera_override\",\"params\":{\"zoom\":2.2}}");
    check(bad_zoom.find("-32602") != std::string::npos,
        "out-of-range zoom (>1.50) rejected with -32602");

    const std::string bad_pan = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":111,\"method\":\"set_camera_override\",\"params\":{\"pan_x\":99.0}}");
    check(bad_pan.find("-32602") != std::string::npos,
        "out-of-range pan_x (>64) rejected with -32602");

    const std::string ok_set = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":112,\"method\":\"set_camera_override\",\"params\":{\"zoom\":1.20,\"pan_x\":24.0,\"pan_y\":-16.0}}");
    check(ok_set.find("\"accepted\":true") != std::string::npos &&
          ok_set.find("\"zoom\":1.2000") != std::string::npos,
        "set_camera_override accepts valid Rebirth zoom/pan parameters");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    const auto cmds = bridge.drain_commands();
    check(cmds.size() == 1u && cmds[0].kind == SupervisoryCommandKind::set_camera_override &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false),
        "apply_supervisory_command applies set_camera_override to ECS");
    check(ecs->has_camera_override() &&
          std::fabs(ecs->camera_zoom_bias() - 1.20f) < 1e-4f &&
          std::fabs(ecs->camera_pan_x() - 24.0f) < 1e-4f &&
          std::fabs(ecs->camera_pan_y() - (-16.0f)) < 1e-4f,
        "ECS camera getters expose applied camera override");

    const std::string ok_clr = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":113,\"method\":\"clear_camera_override\",\"params\":{}}");
    check(ok_clr.find("\"cleared\":true") != std::string::npos,
        "clear_camera_override succeeds in Rebirth mode");
    const auto clr_cmds = bridge.drain_commands();
    check(clr_cmds.size() == 1u && clr_cmds[0].kind == SupervisoryCommandKind::clear_camera_override &&
          apply_supervisory_command(clr_cmds[0], *ecs, backend.get(), shader, false) &&
          !ecs->has_camera_override() && ecs->camera_pan_x() == 0.0f,
        "apply_supervisory_command clears camera override back to neutral");

    bridge.stop();
}

void test_inspect_ecs_entities_and_reset_fx_scene_rpc() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->transforms().upsert(kBallEntityId, Transform2D{160.0f, 110.0f, 1.0f, 1.0f, 0.0f, 20u});
    PointLight2D pl{};
    pl.radius = 36.0f;
    pl.intensity = 1.1f;
    pl.attached_player_id = 0u;
    ecs->point_lights().upsert(kBallEntityId, pl);

    SpotLight2D sl{};
    sl.range = 120.0f;
    sl.intensity = 1.4f;
    sl.attached_player_id = 9u;
    ecs->spot_lights().upsert(kDynamicFxEntityBase + 1u, sl);

    BossMomentAura aura{};
    aura.active = true;
    aura.actor_id = 9u;
    aura.tier = 2u;
    aura.intensity = 0.95f;
    aura.attached_player_id = 9u;
    ecs->boss_auras().upsert(kFieldPlayerEntityBase + 9u, aura);

    ecs->set_camera_override(1.18f, 10.0f, -6.0f, true);
    ecs->spawn_shockwave_ring(160.0f, 110.0f, 4.0f, 32.0f, 0.4f, 0xFFE860FFu, 2.0f, true);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts for ECS inspector check in Original mode");
    bridge.set_presentation_ecs(ecs.get());

    const std::string inspected = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":114,\"method\":\"inspect_ecs_entities\",\"params\":{}}");
    check(inspected.find("\"ecs_attached\":true") != std::string::npos &&
          inspected.find("\"entity_id\":100") != std::string::npos &&
          inspected.find("\"attached_player_id\":0") != std::string::npos &&
          inspected.find("\"attached_player_id\":9") != std::string::npos &&
          inspected.find("\"shockwave_count\":1") != std::string::npos &&
          inspected.find("\"camera_override_active\":true") != std::string::npos,
        "inspect_ecs_entities returns live point_lights, spot_lights, boss_auras, and camera state even in Original mode");

    // reset_fx_scene is locked out in Classic Original (-32001), allowed in Rebirth.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":115,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("-32001") != std::string::npos,
        "reset_fx_scene locked out with -32001 in Classic Original mode");

    bridge.set_original_rules_locked(false);
    const std::string ok_reset = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":116,\"method\":\"reset_fx_scene\",\"params\":{}}");
    check(ok_reset.find("\"reset\":true") != std::string::npos,
        "reset_fx_scene succeeds in Rebirth mode");

    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crt_scanlines);
    const auto cmds = bridge.drain_commands();
    check(cmds.size() == 1u && cmds[0].kind == SupervisoryCommandKind::reset_fx_scene &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false),
        "apply_supervisory_command executes reset_fx_scene cleanly");
    check(ecs->point_lights().size() == 0u &&
          ecs->spot_lights().size() == 0u &&
          ecs->boss_auras().size() == 0u &&
          ecs->shockwave_rings().size() == 0u &&
          ecs->particles().size() == 0u &&
          !ecs->has_camera_override() &&
          shader.id == ClassicShaderPresetId::crisp_pixel,
        "reset_fx_scene clears all lights, auras, particles, shockwaves, camera override, and resets shader");

    bridge.stop();
}

void test_get_active_shader_uniforms_rpc() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto state = std::make_unique<MatchRuntimeState>();
    state->session.current.field.ball_x = 192u;
    state->session.current.field.ball_y = 60u;
    state->session.phase = FieldSessionPhase::goal_celebration_pending;

    LightingSchedule sched{};
    sched.enabled = true;
    sched.count = 2u;
    sched.keyframes[0] = LightingKeyframe{0u, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
    sched.keyframes[1] = LightingKeyframe{100u, 0.5f, 0.5f, 0.8f, 0.7f, 1.4f, 0.5f};
    ecs->set_lighting_schedule(sched, true);

    std::vector<MatchEvent> empty_events;
    ecs->sync_from_simulation(*state, empty_events, 1.0f / 60.0f, true);
    ecs->set_shader_tuning(ShaderUniformTuning{1.25f, 0.55f, -0.35f}, true);
    ecs->emitters().upsert(
        kBossEventEmitterEntityBase,
        ParticleEmitter2D{10.0f, 0.0f, 0.5f, 10.0f, 30.0f, 1.0f, 2.0f, 0xFFFFFFFFu, 0xFFFFFF00u, true, true, 0.0f});

    SupervisoryBridge bridge(0u, false);
    check(bridge.start(), "bridge starts for active shader uniforms RPC check");
    bridge.set_presentation_ecs(ecs.get());

    const std::string uniforms = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":117,\"method\":\"get_active_shader_uniforms\",\"params\":{}}");
    check(uniforms.find("\"ecs_attached\":true") != std::string::npos &&
          uniforms.find("\"u_time_sec\":") != std::string::npos &&
          uniforms.find("\"u_ball_uv\":[0.7500,0.7500]") != std::string::npos &&
          uniforms.find("\"u_camera_shake\":[") != std::string::npos &&
          uniforms.find("\"u_boss_intensity\":") != std::string::npos &&
          uniforms.find("\"u_bloom_boost\":1.2500") != std::string::npos &&
          uniforms.find("\"u_vignette_strength\":0.5500") != std::string::npos &&
          uniforms.find("\"u_grade_warmth\":-0.3500") != std::string::npos &&
          uniforms.find("\"chromatic_pulse\":0.8") != std::string::npos &&
          uniforms.find("\"contrast_boost\":0.5") != std::string::npos &&
          uniforms.find("\"lighting_schedule_progress_pct\":100.0000") != std::string::npos &&
          uniforms.find("\"active_emitter_count\":1") != std::string::npos,
        "get_active_shader_uniforms reports live Rebirth uniforms and emitter count");

    // In Classic Original, read-only RPC stays allowed and reports neutral FX uniforms (0).
    bridge.set_original_rules_locked(true);
    const std::string orig_uniforms = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":118,\"method\":\"get_active_shader_uniforms\",\"params\":{}}");
    check(orig_uniforms.find("\"chromatic_pulse\":0.0000") != std::string::npos &&
          orig_uniforms.find("\"u_bloom_boost\":0.0000") != std::string::npos &&
          orig_uniforms.find("\"u_vignette_strength\":0.0000") != std::string::npos &&
          orig_uniforms.find("\"u_grade_warmth\":0.0000") != std::string::npos &&
          orig_uniforms.find("\"contrast_boost\":0.0000") != std::string::npos &&
          orig_uniforms.find("\"lighting_schedule_progress_pct\":0.0000") != std::string::npos &&
          orig_uniforms.find("\"active_emitter_count\":0") != std::string::npos,
        "get_active_shader_uniforms stays allowed in Original mode with zeroed Rebirth FX uniforms");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":119,\"method\":\"get_active_shader_uniforms\",\"params\":{\"bad\":1}}")
              .find("-32602") != std::string::npos,
        "get_active_shader_uniforms rejects unexpected params with -32602");

    bridge.stop();
}

void test_list_emitter_profiles_and_trigger_particle_emitter_rpc() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->transforms().upsert(kFieldPlayerEntityBase + 9u, Transform2D{144.0f, 96.0f, 1.0f, 1.0f, 0.0f, 10u});

    ParticleEmitterProfileTable tbl{};
    tbl.count = 2u;
    std::memcpy(tbl.profiles[0].id.data(), "gold_spark_burst", 17u);
    tbl.profiles[0].emit_rate = 0.0f;
    tbl.profiles[0].burst_count = 20u;
    tbl.profiles[0].gravity = 24.0f;
    tbl.profiles[0].lifetime_frames = 30u;
    tbl.profiles[0].size_px = 2.4f;
    tbl.profiles[0].additive = true;

    std::memcpy(tbl.profiles[1].id.data(), "goal_fountain_gold", 19u);
    tbl.profiles[1].emit_rate = 16.0f;
    tbl.profiles[1].burst_count = 28u;
    tbl.profiles[1].gravity = 72.0f;
    tbl.profiles[1].lifetime_frames = 48u;
    tbl.profiles[1].size_px = 2.6f;
    tbl.profiles[1].additive = true;
    ecs->set_particle_emitter_profiles(tbl, true);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for emitter RPC checks");
    bridge.set_presentation_ecs(ecs.get());

    const std::string listed = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":120,\"method\":\"list_emitter_profiles\",\"params\":{}}");
    check(listed.find("\"ecs_attached\":true") != std::string::npos &&
          listed.find("\"count\":2") != std::string::npos &&
          listed.find("\"id\":\"gold_spark_burst\"") != std::string::npos &&
          listed.find("\"id\":\"goal_fountain_gold\"") != std::string::npos &&
          listed.find("\"gravity\":72.0000") != std::string::npos &&
          listed.find("\"lifetime_frames\":48") != std::string::npos &&
          listed.find("\"additive\":true") != std::string::npos,
        "list_emitter_profiles returns full profile metadata even when Original locked");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":121,\"method\":\"trigger_particle_emitter\",\"params\":{\"emitter_id\":\"gold_spark_burst\"}}")
              .find("-32001") != std::string::npos,
        "trigger_particle_emitter locked out with -32001 in Classic Original mode");

    bridge.set_original_rules_locked(false);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":122,\"method\":\"trigger_particle_emitter\",\"params\":{\"emitter_id\":\"unknown_id\"}}")
              .find("-32602") != std::string::npos,
        "unknown emitter_id rejected cleanly with -32602");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":123,\"method\":\"trigger_particle_emitter\",\"params\":{\"emitter_id\":\"goal_fountain_gold\",\"attached_player_id\":99}}")
              .find("-32602") != std::string::npos,
        "out-of-range attached_player_id rejected with -32602");

    const std::string ok_trig = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":124,\"method\":\"trigger_particle_emitter\",\"params\":{\"emitter_id\":\"goal_fountain_gold\",\"attached_player_id\":9}}");
    check(ok_trig.find("\"accepted\":true") != std::string::npos &&
          ok_trig.find("\"emitter_id\":\"goal_fountain_gold\"") != std::string::npos,
        "trigger_particle_emitter accepts valid profile and attached_player_id in Rebirth mode");

    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    const auto cmds = bridge.drain_commands();
    check(cmds.size() == 1u && cmds[0].kind == SupervisoryCommandKind::trigger_particle_emitter &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false),
        "apply_supervisory_command executes trigger_particle_emitter cleanly");
    check(ecs->particles().size() == 28u &&
          ecs->emitters().contains(kFieldPlayerEntityBase + 9u),
        "trigger_particle_emitter spawns burst_count particles and registers continuous emitter on target player");

    bridge.stop();
}

void test_pitch_zone_rpcs_and_original_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ParticleEmitterProfileTable tbl{};
    tbl.count = 1u;
    std::memcpy(tbl.profiles[0].id.data(), "gold_spark_burst", 17u);
    tbl.profiles[0].burst_count = 12u;
    ecs->set_particle_emitter_profiles(tbl, true);

    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    agy::PitchTriggerZone seed{};
    std::memcpy(seed.id.data(), "seed_zone", 10u);
    seed.min_x = 100u;
    seed.max_x = 140u;
    seed.min_y = 90u;
    seed.max_y = 150u;
    seed.archetype = agy::BossMomentArchetype::overdrive_aura;
    check(dispatcher->upsert_pitch_zone(seed), "seed PitchTriggerZone inserted");

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for pitch zone RPC tests");
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());

    const std::string listed = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":130,\"method\":\"list_pitch_zones\",\"params\":{}}");
    check(listed.find("\"dispatcher_attached\":true") != std::string::npos &&
          listed.find("\"count\":1") != std::string::npos &&
          listed.find("\"id\":\"seed_zone\"") != std::string::npos &&
          listed.find("\"min_x\":100") != std::string::npos,
        "list_pitch_zones remains permitted and reports active zones in Original mode");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":131,\"method\":\"set_pitch_zone\","
              "\"params\":{\"id\":\"box_zone\",\"min_x\":190,\"max_x\":245,\"min_y\":60,\"max_y\":180,\"archetype\":\"floodlight_surge\"}}")
              .find("-32001") != std::string::npos,
        "set_pitch_zone locked out with -32001 in Classic Original mode");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":132,\"method\":\"clear_pitch_zones\",\"params\":{}}")
              .find("-32001") != std::string::npos,
        "clear_pitch_zones locked out with -32001 in Classic Original mode");

    bridge.set_original_rules_locked(false);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":133,\"method\":\"set_pitch_zone\","
              "\"params\":{\"id\":\"bad_bounds\",\"min_x\":220,\"max_x\":100,\"min_y\":10,\"max_y\":50,\"archetype\":\"overdrive_aura\"}}")
              .find("-32602") != std::string::npos,
        "set_pitch_zone rejects min_x > max_x with -32602");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":134,\"method\":\"set_pitch_zone\","
              "\"params\":{\"id\":\"bad_em\",\"min_x\":10,\"max_x\":50,\"min_y\":10,\"max_y\":50,\"archetype\":\"overdrive_aura\",\"emitter_id\":\"missing_em\"}}")
              .find("-32602") != std::string::npos,
        "set_pitch_zone rejects unknown emitter_id with -32602");

    const std::string set_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":135,\"method\":\"set_pitch_zone\","
        "\"params\":{\"id\":\"box_zone\",\"min_x\":196,\"max_x\":248,\"min_y\":64,\"max_y\":176,"
        "\"require_possession\":true,\"cooldown_frames\":45,\"archetype\":\"floodlight_surge\","
        "\"emitter_id\":\"gold_spark_burst\",\"enabled\":true}}");
    check(set_ok.find("\"accepted\":true") != std::string::npos &&
          set_ok.find("\"id\":\"box_zone\"") != std::string::npos,
        "set_pitch_zone accepts valid Rebirth spatial trigger definition");

    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    auto cmds = bridge.drain_commands();
    check(cmds.size() == 1u && cmds[0].kind == SupervisoryCommandKind::set_pitch_zone &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false, dispatcher.get()) &&
          dispatcher->pitch_zones().count == 2u,
        "apply_supervisory_command upserts PitchTriggerZone into dispatcher");

    const std::string clr_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":136,\"method\":\"clear_pitch_zones\",\"params\":{}}");
    check(clr_ok.find("\"cleared\":true") != std::string::npos,
        "clear_pitch_zones succeeds in Rebirth mode");
    cmds = bridge.drain_commands();
    check(cmds.size() == 1u &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false, dispatcher.get()) &&
          dispatcher->pitch_zones().count == 0u,
        "apply_supervisory_command clears all PitchTriggerZones cleanly");

    bridge.stop();
}

void test_export_fx_scene_json_and_telemetry_fields() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    const std::string pack_json =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"particle_emitters\": [\n"
        "    {\"id\":\"gold_spark\",\"emit_rate\":0.0,\"burst_count\":16,\"speed_min\":20,\"speed_max\":60,"
        "\"gravity\":25.0,\"lifetime_frames\":30,\"size_px\":2.0,\"additive\":true}\n"
        "  ],\n"
        "  \"rules\": [\n"
        "    {\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"emitter_id\":\"gold_spark\"}\n"
        "  ],\n"
        "  \"pitch_zones\": [\n"
        "    {\"id\":\"center_zone\",\"min_x\":110,\"max_x\":146,\"min_y\":100,\"max_y\":140,"
        "\"require_possession\":false,\"cooldown_frames\":30,\"archetype\":\"overdrive_aura\",\"emitter_id\":\"gold_spark\"}\n"
        "  ]\n"
        "}";
    std::string err;
    check(agy::parse_boss_event_rules_json(pack_json, *dispatcher, err),
        "pack parses for export_fx_scene_json test");
    ecs->set_particle_emitter_profiles(dispatcher->emitter_profiles(), true);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts for export_fx_scene_json and telemetry checks");
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());

    // Original mode: export_fx_scene_json stays allowed and rejects bad params with -32602.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":140,\"method\":\"export_fx_scene_json\",\"params\":{\"bad\":1}}")
              .find("-32602") != std::string::npos,
        "export_fx_scene_json rejects unexpected parameters with -32602");

    const std::string orig_export = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":141,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const ClassicJsonParseResult parsed_rpc = parse_classic_json(orig_export);
    const ClassicJsonValue* res_obj = parsed_rpc.ok ? parsed_rpc.root.find("result") : nullptr;
    const ClassicJsonValue* sv_val = res_obj != nullptr ? res_obj->find("schema_version") : nullptr;
    const ClassicJsonValue* json_str_val = res_obj != nullptr ? res_obj->find("json") : nullptr;
    check(sv_val != nullptr && sv_val->is_integer && sv_val->int_value == 1 &&
          json_str_val != nullptr && json_str_val->type == ClassicJsonType::string,
        "export_fx_scene_json returns schema_version: 1 and valid json string in Original mode");

    std::array<agy::BossEventRule, agy::kMaxBossEventRules> rt_rules{};
    std::size_t rt_rule_cnt = 0u;
    agy::PitchTriggerZoneTable rt_zones{};
    check(agy::parse_boss_event_rules_json(
              json_str_val->string_value, rt_rules, rt_rule_cnt, nullptr, nullptr, &rt_zones, err) &&
          rt_rule_cnt == 1u && rt_zones.count == 1u &&
          std::string_view(rt_zones.zones[0].id.data()) == "center_zone",
        "exported json payload round-trips cleanly back through parse_boss_event_rules_json");

    // Telemetry check: weather_blend_pct + last_triggered_pitch_zone in Original and Rebirth!
    auto state = std::make_unique<MatchRuntimeState>();
    auto scratch = std::make_unique<FrameScratchArena>(64u * 1024u);
    auto persistent = std::make_unique<MatchPersistentArena>(64u * 1024u);
    auto sim_hooks = dispatcher->telemetry();
    bridge.update_telemetry(make_supervisory_telemetry_snapshot(
        *state, *scratch, *persistent, *ecs, nullptr, ClassicShaderPreset{}, 60.0, true,
        nullptr, nullptr, nullptr, nullptr, &sim_hooks));
    const std::string orig_tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":142,\"method\":\"get_telemetry\",\"params\":{}}");
    check(orig_tel.find("\"weather_blend_pct\":0.0000") != std::string::npos &&
          orig_tel.find("\"tension_scalar\":1.0000") != std::string::npos &&
          orig_tel.find("\"last_triggered_pitch_zone\":\"none\"") != std::string::npos,
        "Original mode get_telemetry reports weather_blend_pct=0, tension_scalar=1, and last_triggered_pitch_zone=none");

    // Rebirth: escalate clutch tension, trigger center_zone, then start snow cross-fade and step 15 frames (50%).
    bridge.set_original_rules_locked(false);
    state->session.current.clock.remaining = 10u;
    state->session.score = MatchScoreContext{1u, 1u, 0u};
    state->session.current.field.ball_owner = 9u;
    state->session.current.field.roster[9].level = 10u;
    state->session.current.field.roster[9].stamina = 60u;
    std::vector<MatchEvent> empty_ev;
    for (int f = 0; f < 10; ++f) {
        ecs->sync_from_simulation(*state, empty_ev, 1.0f / 60.0f, true);
    }
    check(dispatcher->evaluate_pitch_zones(128u, 120u, 9u, *ecs, kBallEntityId, true) == 1u,
        "center_zone triggers in Rebirth mode");
    check(ecs->apply_weather_effect(StadiumWeatherKind::stadium_snow, 1.0f, true),
        "snow cross-fade starts cleanly");
    for (int f = 0; f < 15; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    sim_hooks = dispatcher->telemetry();
    bridge.update_telemetry(make_supervisory_telemetry_snapshot(
        *state, *scratch, *persistent, *ecs, nullptr, ClassicShaderPreset{}, 60.0, false,
        nullptr, nullptr, nullptr, nullptr, &sim_hooks));
    const std::string reb_tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":143,\"method\":\"get_telemetry\",\"params\":{}}");
    const std::string reb_uniforms = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":144,\"method\":\"get_active_shader_uniforms\",\"params\":{}}");
    check(reb_tel.find("\"weather_blend_pct\":50.0000") != std::string::npos &&
          reb_tel.find("\"tension_scalar\":1.") != std::string::npos &&
          reb_tel.find("\"tension_scalar\":1.0000") == std::string::npos &&
          reb_uniforms.find("\"tension_scalar\":1.") != std::string::npos &&
          reb_uniforms.find("\"tension_scalar\":1.0000") == std::string::npos &&
          reb_tel.find("\"last_triggered_pitch_zone\":\"center_zone\"") != std::string::npos,
        "Rebirth get_telemetry and get_active_shader_uniforms report weather_blend_pct=50.0000, escalated tension_scalar, and last_triggered_pitch_zone=center_zone");

    bridge.stop();
}

std::string escape_rpc_string(std::string_view s) {
    std::string out = "\"";
    for (const char ch : s) {
        switch (ch) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(ch); break;
        }
    }
    out.push_back('\"');
    return out;
}

void test_import_fx_scene_json_atomic_and_roundtrip() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    const std::string seed_pack =
        "{\"schema_version\":1,"
        "\"particle_emitters\":[{\"id\":\"seed_spark\",\"burst_count\":12,\"gravity\":20.0}],"
        "\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\",\"emitter_id\":\"seed_spark\"}],"
        "\"pitch_zones\":[{\"id\":\"seed_box\",\"min_x\":180,\"max_x\":240,\"min_y\":60,\"max_y\":180,\"archetype\":\"overdrive_aura\"}]}";
    std::string err;
    check(agy::parse_boss_event_rules_json(seed_pack, *dispatcher, err), "seed pack parses");
    ecs->set_particle_emitter_profiles(dispatcher->emitter_profiles(), true);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts for import_fx_scene_json tests");
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());

    const std::string alt_pack =
        "{\"schema_version\":1,"
        "\"lighting_schedule\":[{\"progress_pct\":0,\"ambient_r\":0.9,\"ambient_g\":0.85,\"ambient_b\":1.0,\"ambient_intensity\":0.9,\"floodlight_scalar\":1.0,\"weather_tint_weight\":0.3}],"
        "\"particle_emitters\":[{\"id\":\"new_fountain\",\"emit_rate\":12.0,\"burst_count\":20,\"gravity\":65.0}],"
        "\"rules\":[{\"event_kind\":\"special_shot_launch\",\"archetype\":\"night_championship\",\"emitter_id\":\"new_fountain\"}],"
        "\"pitch_zones\":[{\"id\":\"new_zone_a\",\"min_x\":100,\"max_x\":150,\"min_y\":90,\"max_y\":140,\"archetype\":\"stadium_snow\",\"emitter_id\":\"new_fountain\"}]}";

    // Locked -32001 in Classic Original.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":150,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
              escape_rpc_string(alt_pack) + "}}")
              .find("-32001") != std::string::npos,
        "import_fx_scene_json locked out with -32001 in Classic Original mode");

    // Unlock Rebirth, reject malformed / out-of-range JSON with -32602 preserving prior state byte-identical.
    bridge.set_original_rules_locked(false);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":151,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{malformed\"}}")
              .find("-32602") != std::string::npos,
        "malformed import_fx_scene_json rejected with -32602");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":152,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
              escape_rpc_string("{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"bad\",\"min_x\":220,\"max_x\":100,\"min_y\":0,\"max_y\":50,\"archetype\":\"overdrive_aura\"}]}") +
              "}}")
              .find("-32602") != std::string::npos,
        "out-of-bounds pitch_zone inside import_fx_scene_json rejected atomically with -32602");
    check(bridge.drain_commands().empty() &&
          dispatcher->rule_count() == 1u &&
          dispatcher->pitch_zones().count == 1u &&
          std::string_view(dispatcher->pitch_zones().zones[0].id.data()) == "seed_box",
        "rejected import_fx_scene_json leaves dispatcher rules, emitters, schedule, and pitch zones untouched");

    // Export seed pack, import alt_pack, verify mutation, then round-trip re-import seed export!
    const std::string exported_seed_rpc = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":153,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const ClassicJsonParseResult parsed_exp = parse_classic_json(exported_seed_rpc);
    const ClassicJsonValue* res_obj = parsed_exp.ok ? parsed_exp.root.find("result") : nullptr;
    const ClassicJsonValue* exported_json_val = res_obj != nullptr ? res_obj->find("json") : nullptr;
    check(exported_json_val != nullptr && exported_json_val->type == ClassicJsonType::string,
        "export_fx_scene_json returns valid JSON string before import");

    const std::string imp_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":154,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
        escape_rpc_string(alt_pack) + "}}");
    check(imp_ok.find("\"accepted\":true") != std::string::npos &&
          imp_ok.find("\"rules_count\":1") != std::string::npos &&
          imp_ok.find("\"pitch_zones_count\":1") != std::string::npos &&
          imp_ok.find("\"emitters_count\":1") != std::string::npos &&
          imp_ok.find("\"keyframes_count\":1") != std::string::npos,
        "import_fx_scene_json accepts valid scene pack in Rebirth mode");

    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    auto cmds = bridge.drain_commands();
    check(cmds.size() == 1u &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false, dispatcher.get()) &&
          dispatcher->pitch_zones().find_by_id("new_zone_a") != nullptr &&
          ecs->lighting_schedule().enabled &&
          ecs->particle_emitter_profiles().find_by_id("new_fountain") != nullptr,
        "apply_supervisory_command atomically installs imported rules, schedule, emitters, and zones");

    const std::string reimport_seed = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":155,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
        escape_rpc_string(exported_json_val->string_value) + "}}");
    check(reimport_seed.find("\"accepted\":true") != std::string::npos,
        "exported scene JSON re-imports cleanly via import_fx_scene_json");
    cmds = bridge.drain_commands();
    check(cmds.size() == 1u &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false, dispatcher.get()) &&
          dispatcher->pitch_zones().find_by_id("seed_box") != nullptr &&
          dispatcher->pitch_zones().find_by_id("new_zone_a") == nullptr &&
          ecs->particle_emitter_profiles().find_by_id("seed_spark") != nullptr,
        "round-tripped import_fx_scene_json restores exact original exported scene");

    bridge.stop();
}

void test_set_render_layers_rpc_telemetry_and_reset_fx_scene() {
    SupervisoryBridge orig_bridge(0u, true);
    check(orig_bridge.start(), "Original bridge starts for set_render_layers lockout check");
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_render_layers\",\"params\":{\"lights\":false}}")
              .find("-32001") != std::string::npos,
        "set_render_layers locked out with -32001 in Classic Original mode");
    orig_bridge.stop();

    SupervisoryBridge bridge(0u, false);
    check(bridge.start(), "Rebirth bridge starts for set_render_layers tests");
    auto ecs = std::make_unique<PresentationEcsWorld>();
    bridge.set_presentation_ecs(ecs.get());

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_render_layers\",\"params\":{}}")
              .find("-32602") != std::string::npos,
        "set_render_layers rejects empty params with -32602");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_render_layers\",\"params\":{\"bogus\":false}}")
              .find("-32602") != std::string::npos,
        "set_render_layers rejects unknown layer key with -32602");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_render_layers\",\"params\":{\"lights\":\"nope\"}}")
              .find("-32602") != std::string::npos,
        "set_render_layers rejects non-boolean layer value with -32602");

    const std::string r1 = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_render_layers\",\"params\":{\"lights\":false,\"weather\":false}}");
    check(r1.find("\"accepted\":true") != std::string::npos &&
          r1.find("\"lights\":false") != std::string::npos &&
          r1.find("\"particles\":true") != std::string::npos &&
          r1.find("\"weather\":false") != std::string::npos,
        "set_render_layers accepts partial layer updates and preserves omitted layers");

    const std::string r2 = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_render_layers\",\"params\":{\"custom_shader\":false}}");
    check(r2.find("\"lights\":false") != std::string::npos &&
          r2.find("\"custom_shader\":false") != std::string::npos,
        "sequential set_render_layers accumulates partial toggles accurately");

    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    for (const auto& c : bridge.drain_commands()) {
        check(apply_supervisory_command(c, *ecs, backend.get(), shader, false),
            "apply_supervisory_command applies set_render_layers cleanly");
    }
    check(!ecs->render_layers().lights &&
          ecs->render_layers().particles &&
          !ecs->render_layers().weather &&
          !ecs->render_layers().custom_shader,
        "ECS render_layers reflects applied set_render_layers RPC state");

    const std::string tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel.find("\"render_layers\":{\"lights\":false,\"particles\":true,\"shockwaves\":true,\"weather\":false,\"custom_shader\":false}") != std::string::npos,
        "get_telemetry exposes live render_layers mask");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "reset_fx_scene succeeds after set_render_layers");
    for (const auto& c : bridge.drain_commands()) {
        check(apply_supervisory_command(c, *ecs, backend.get(), shader, false),
            "apply_supervisory_command applies reset_fx_scene cleanly");
    }
    check(ecs->render_layers().all_enabled(),
        "reset_fx_scene restores all RenderLayerMask flags back to true");

    // Verify set_render_layers preset support + explicit flag overrides + invalid preset rejection.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_render_layers\",\"params\":{\"preset\":\"bogus_preset\"}}")
              .find("-32602") != std::string::npos,
        "set_render_layers rejects unknown preset with -32602");
    const std::string p_lights = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_render_layers\",\"params\":{\"preset\":\"lights_only\"}}");
    check(p_lights.find("\"lights\":true") != std::string::npos &&
          p_lights.find("\"particles\":false") != std::string::npos &&
          p_lights.find("\"custom_shader\":false") != std::string::npos,
        "set_render_layers preset='lights_only' applies exact preset flags");
    const std::string p_override = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_render_layers\",\"params\":{\"preset\":\"particles_only\",\"weather\":true}}");
    check(p_override.find("\"particles\":true") != std::string::npos &&
          p_override.find("\"weather\":true") != std::string::npos &&
          p_override.find("\"lights\":false") != std::string::npos,
        "set_render_layers allows explicit boolean overrides atop preset");
    (void)bridge.drain_commands();

    bridge.stop();
}

void test_export_replay_fx_json_rpc() {
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 77u;
    in.period_progress_pct = 81.25f;
    in.weather_kind_id = 3u; // golden_overdrive
    in.boss_moment_triggered = true;
    in.boss_archetype_id = 0u; // overdrive_aura
    in.wind_x = 3.5f;
    in.camera_trauma = 0.42f;
    in.ball_x = 150.0f;
    in.ball_y = 95.0f;
    check(rec->record_if_triggered(in, true), "seed MatchReplayFxRecorder for export_replay_fx_json");

    // Must remain allowed in Classic Original mode (read-only introspection) and reject params with -32602.
    SupervisoryBridge orig_bridge(0u, true);
    check(orig_bridge.start(), "Original bridge starts for export_replay_fx_json test");
    orig_bridge.set_replay_fx_recorder(rec.get());
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_replay_fx_json\",\"params\":{\"bad\":1}}")
              .find("-32602") != std::string::npos,
        "export_replay_fx_json rejects unexpected parameters with -32602");
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"export_replay_fx_json\",\"params\":{\"since_sequence\":-1}}")
              .find("-32602") != std::string::npos,
        "export_replay_fx_json rejects negative since_sequence with -32602");
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":102,\"method\":\"export_replay_fx_json\",\"params\":{\"since_sequence\":\"bad\"}}")
              .find("-32602") != std::string::npos,
        "export_replay_fx_json rejects non-integer since_sequence with -32602");
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":103,\"method\":\"export_replay_fx_json\",\"params\":{\"limit\":0}}")
              .find("-32602") != std::string::npos,
        "export_replay_fx_json rejects limit=0 with -32602");
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":104,\"method\":\"export_replay_fx_json\",\"params\":{\"limit\":129}}")
              .find("-32602") != std::string::npos,
        "export_replay_fx_json rejects limit>128 with -32602");

    const std::string exp = orig_bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"export_replay_fx_json\",\"params\":{}}");
    const ClassicJsonParseResult outer = parse_classic_json(exp);
    const ClassicJsonValue* res = outer.ok ? outer.root.find("result") : nullptr;
    const ClassicJsonValue* kc = res != nullptr ? res->find("keyframe_count") : nullptr;
    const ClassicJsonValue* tb = res != nullptr ? res->find("total_buffered") : nullptr;
    const ClassicJsonValue* rcap = res != nullptr ? res->find("replay_fx_capacity") : nullptr;
    const ClassicJsonValue* json_str = res != nullptr ? res->find("json") : nullptr;
    check(outer.ok && res != nullptr &&
          res->find("recorder_attached") != nullptr &&
          res->find("recorder_attached")->bool_value &&
          kc != nullptr && kc->is_integer && kc->int_value == 1 &&
          tb != nullptr && tb->is_integer && tb->int_value == 1 &&
          rcap != nullptr && rcap->is_integer && rcap->int_value == 128 &&
          json_str != nullptr && json_str->type == ClassicJsonType::string,
        "export_replay_fx_json returns attached=true, keyframe_count=1, replay_fx_capacity=128, and JSON string in Original mode");

    const ClassicJsonParseResult inner = parse_classic_json(json_str->string_value);
    const ClassicJsonValue* kfs = inner.ok ? inner.root.find("keyframes") : nullptr;
    check(inner.ok && kfs != nullptr && kfs->type == ClassicJsonType::array &&
          kfs->array_value.size() == 1u &&
          kfs->array_value[0].find("sequence") != nullptr &&
          kfs->array_value[0].find("sequence")->int_value == 77 &&
          kfs->array_value[0].find("weather") != nullptr &&
          kfs->array_value[0].find("weather")->string_value == "golden_overdrive" &&
          kfs->array_value[0].find("boss_archetype") != nullptr &&
          kfs->array_value[0].find("boss_archetype")->string_value == "overdrive_aura",
        "export_replay_fx_json inner JSON exposes deterministic keyframe timeline");

    // Record 2 more keyframes and test incremental since_sequence + limit streaming.
    ReplayFxObserveInputs in2 = in;
    in2.step_sequence = 90u;
    in2.weather_kind_id = 4u;
    ReplayFxObserveInputs in3 = in;
    in3.step_sequence = 120u;
    in3.weather_kind_id = 6u;
    check(rec->record_if_triggered(in2, true) && rec->record_if_triggered(in3, true),
        "seed additional keyframes for export_replay_fx_json pagination");
    const std::string exp_page = orig_bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"export_replay_fx_json\",\"params\":{\"since_sequence\":77,\"limit\":1}}");
    const ClassicJsonParseResult p_outer = parse_classic_json(exp_page);
    const ClassicJsonValue* p_res = p_outer.ok ? p_outer.root.find("result") : nullptr;
    const ClassicJsonValue* p_json = p_res != nullptr ? p_res->find("json") : nullptr;
    const ClassicJsonParseResult p_inner =
        (p_json != nullptr && p_json->type == ClassicJsonType::string)
            ? parse_classic_json(p_json->string_value)
            : ClassicJsonParseResult{};
    const ClassicJsonValue* p_kfs = p_inner.ok ? p_inner.root.find("keyframes") : nullptr;
    check(p_outer.ok && p_res != nullptr &&
          p_res->find("keyframe_count") != nullptr &&
          p_res->find("keyframe_count")->int_value == 1 &&
          p_res->find("total_buffered") != nullptr &&
          p_res->find("total_buffered")->int_value == 3 &&
          p_kfs != nullptr && p_kfs->array_value.size() == 1u &&
          p_kfs->array_value[0].find("sequence")->int_value == 90,
        "export_replay_fx_json filters by since_sequence and caps by limit cleanly in Original mode");

    orig_bridge.stop();
}

void test_peak_telemetry_reset_profiler_metrics_and_list_mod_shaders() {
    // 1. reset_profiler_metrics locks out in Classic Original, while list_mod_shaders stays allowed.
    SupervisoryBridge orig_bridge(0u, true);
    check(orig_bridge.start(), "Original bridge starts for Sprint 6 Wave C RPC checks");
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
              .find("-32001") != std::string::npos,
        "reset_profiler_metrics returns -32001 in Classic Original mode");
    const std::string unattached_shaders = orig_bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"list_mod_shaders\",\"params\":{}}");
    check(unattached_shaders.find("\"mod_pack_active\":false") != std::string::npos &&
          unattached_shaders.find("\"shaders\":[]") != std::string::npos,
        "list_mod_shaders succeeds in Original mode with empty list when unattached");
    check(orig_bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"list_mod_shaders\",\"params\":{\"bad\":1}}")
              .find("-32602") != std::string::npos,
        "list_mod_shaders rejects parameters with -32602");

    std::filesystem::path showcase;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase = candidate;
            break;
        }
    }
    check(!showcase.empty(), "examples/rebirth_showcase_kit located for list_mod_shaders test");
    HotReloadWatcher watcher;
    std::string watch_err;
    check(watcher.attach(showcase, watch_err, 0u, false),
        "HotReloadWatcher attaches showcase pack for list_mod_shaders");
    orig_bridge.set_hot_reload_watcher(&watcher);
    const std::string attached_shaders = orig_bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"list_mod_shaders\",\"params\":{}}");
    check(attached_shaders.find("\"mod_pack_active\":true") != std::string::npos &&
          attached_shaders.find("\"name\":\"night_stadium_bloom\"") != std::string::npos &&
          attached_shaders.find("\"path\":\"shaders/night_stadium_bloom.glsl\"") != std::string::npos &&
          attached_shaders.find("\"valid\":true") != std::string::npos,
        "list_mod_shaders returns valid showcase shaders even when Original rules locked");
    orig_bridge.stop();

    // 2. Rebirth telemetry exposes peak ECS counters + profiler min/max/P99 and reset_profiler_metrics clears them.
    SupervisoryBridge bridge(0u, false);
    check(bridge.start(), "Rebirth bridge starts for profiler reset test");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"reset_profiler_metrics\",\"params\":{\"bad\":1}}")
              .find("-32602") != std::string::npos,
        "reset_profiler_metrics rejects parameters with -32602");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->point_lights().upsert(kBallEntityId, PointLight2D{0.0f, 0.0f, 32.0f, 1.0f, 1.0f, 1.0f, 1.0f, true});
    ecs->spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 24.0f, 0.4f, 0xFFFFFFFFu);
    ecs->add_dispatched_events(5u);
    ecs->update_peak_counters();

    FrameProfiler prof;
    prof.push_completed_sample(100u, 200u, 300u, 50u, 650u);
    prof.push_completed_sample(500u, 600u, 800u, 100u, 2000u);
    const FrameProfilerSnapshot ps = prof.snapshot();
    check(ps.min_frame_us == 650u && ps.max_frame_us == 2000u && ps.p99_frame_us == 2000u,
        "FrameProfilerSnapshot exposes exact rolling min_frame_us, max_frame_us, and p99_frame_us");

    auto st = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(16u * 1024u);
    MatchPersistentArena persistent(32u * 1024u);
    const SupervisoryTelemetrySnapshot snap = make_supervisory_telemetry_snapshot(
        *st, scratch, persistent, *ecs, nullptr,
        builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel),
        60.0, false, &ps);
    bridge.update_telemetry(snap);

    const std::string tel_before = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_before.find("\"min_frame_us\":650") != std::string::npos &&
          tel_before.find("\"max_frame_us\":2000") != std::string::npos &&
          tel_before.find("\"peak_lights\":1") != std::string::npos &&
          tel_before.find("\"peak_shockwaves\":1") != std::string::npos &&
          tel_before.find("\"total_events_dispatched\":5") != std::string::npos,
        "get_telemetry exposes rolling min/max_frame_us and arena_telemetry peak counters");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "reset_profiler_metrics accepted in Rebirth mode");
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    const auto cmds = bridge.drain_commands();
    check(cmds.size() == 1u &&
          apply_supervisory_command(cmds[0], *ecs, backend.get(), shader, false) &&
          ecs->budget_metrics().peak_lights == 0u &&
          ecs->budget_metrics().peak_shockwaves == 0u &&
          ecs->budget_metrics().total_events_dispatched == 0u,
        "apply_supervisory_command reset_profiler_metrics zeroes ECS high-water counters cleanly");
    const std::string tel_after = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_after.find("\"min_frame_us\":0") != std::string::npos &&
          tel_after.find("\"max_frame_us\":0") != std::string::npos &&
          tel_after.find("\"p99_frame_us\":0") != std::string::npos &&
          tel_after.find("\"peak_lights\":0") != std::string::npos &&
          tel_after.find("\"total_events_dispatched\":0") != std::string::npos,
        "get_telemetry surfaces zeroed min/max/P99 profiler and peak counters immediately after reset");

    // 3. Rapid custom shader switch + rejected sandbox shader preserves active custom_shader_status.
    const std::string ok_glsl =
        "#version 330 core\nin vec2 vTexCoord;\nout vec4 FragColor;\nuniform sampler2D uTexture;\n"
        "void main(){ FragColor = texture(uTexture, vTexCoord); }\n";
    std::string ok_esc = "\"";
    for (const char ch : ok_glsl) {
        if (ch == '\n') ok_esc += "\\n";
        else if (ch == '\"') ok_esc += "\\\"";
        else if (ch == '\\') ok_esc += "\\\\";
        else ok_esc.push_back(ch);
    }
    ok_esc.push_back('\"');
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_custom_shader\",\"params\":{\"source\":" + ok_esc + "}}")
              .find("\"accepted\":true") != std::string::npos &&
          bridge.custom_shader_status().active,
        "valid custom shader switch sets custom_shader_status().active");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_custom_shader\",\"params\":{\"source\":\"#version 330 core\\ntexture2D(uTexture, vTexCoord);\\n\"}}")
              .find("-32602") != std::string::npos &&
          bridge.custom_shader_status().validation_ok == false &&
          bridge.custom_shader_status().rollback_count >= 1u,
        "rejected custom shader during rapid switch increments rollback_count cleanly");

    // 4. Atomic mod shader swap by shader_name using showcase pack (both shaders + invalid name + Original lock).
    std::filesystem::path showcase_path;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_path = candidate;
            break;
        }
    }
    check(!showcase_path.empty(), "examples/rebirth_showcase_kit found for shader_name swap test");
    HotReloadWatcher swap_watcher;
    std::string sw_err;
    check(swap_watcher.attach(showcase_path, sw_err, 0u, false),
        "HotReloadWatcher attaches showcase pack for shader_name swap test");
    bridge.set_hot_reload_watcher(&swap_watcher);

    const std::string list_two = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"list_mod_shaders\",\"params\":{}}");
    check(list_two.find("\"name\":\"night_stadium_bloom\"") != std::string::npos &&
          list_two.find("\"name\":\"retro_scanlines_vignette\"") != std::string::npos &&
          list_two.find("\"name\":\"stadium_golden_hour\"") != std::string::npos,
        "list_mod_shaders exposes all 3 showcase shaders sorted lexicographically");

    const std::string swap1 = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"retro_scanlines_vignette\"}}");
    check(swap1.find("\"accepted\":true") != std::string::npos &&
          swap1.find("\"path\":\"shaders/retro_scanlines_vignette.glsl\"") != std::string::npos &&
          bridge.custom_shader_status().active &&
          bridge.custom_shader_status().path == "shaders/retro_scanlines_vignette.glsl",
        "set_custom_shader swaps atomically via shader_name='retro_scanlines_vignette'");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"../bad\"}}")
              .find("-32602") != std::string::npos &&
          bridge.custom_shader_status().active &&
          bridge.custom_shader_status().path == "shaders/retro_scanlines_vignette.glsl",
        "set_custom_shader path traversal shader_name rejects with -32602 preserving active shader");
    bridge.set_original_rules_locked(true);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"night_stadium_bloom\"}}")
              .find("-32001") != std::string::npos,
        "set_custom_shader shader_name locks out with -32001 in Classic Original mode");
    bridge.set_original_rules_locked(false);
    (void)bridge.drain_commands();

    bridge.stop();
}

void test_fx_scene_digest_atomic_import_rollback_and_manifest_presets() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset active_shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for Sprint 7 Wave B checks");
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());

    // 1. Manifest exposes available_weather_presets & available_render_layer_presets in Original mode.
    const std::string manifest = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":200,\"method\":\"get_foundation_manifest\",\"params\":{}}");
    check(manifest.find("\"available_weather_presets\":[\"clear\"") != std::string::npos &&
          manifest.find("\"night_championship\"") != std::string::npos &&
          manifest.find("\"available_render_layer_presets\":[\"full\",\"lights_only\",\"clean_fx\",\"particles_only\"]") != std::string::npos,
        "get_foundation_manifest exposes available_weather_presets and available_render_layer_presets read-only");

    // 2. Classic Original keeps fx_scene_digest locked at neutral baseline even if Rebirth fields vary.
    const std::string orig_telem = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":201,\"method\":\"get_telemetry\",\"params\":{}}");
    const std::string orig_exp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":202,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const std::size_t dig_pos = orig_exp.find("\"fx_scene_digest\":\"");
    check(dig_pos != std::string::npos, "export_fx_scene_json includes fx_scene_digest string");
    const std::string base_digest = orig_exp.substr(dig_pos + 19u, 16u);
    check(orig_telem.find("\"fx_scene_digest\":\"" + base_digest + "\"") != std::string::npos,
        "get_telemetry arena_telemetry.fx_scene_digest matches export_fx_scene_json baseline");

    // 3. Rebirth atomic import_fx_scene_json + rollback preservation across invalid fields.
    bridge.set_original_rules_locked(false);
    const std::string valid_scene =
        std::string("{\"jsonrpc\":\"2.0\",\"id\":203,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":") +
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"weather\\\":{\\\"kind\\\":\\\"stadium_rain\\\",\\\"intensity\\\":0.8},"
        "\\\"render_layers\\\":{\\\"lights\\\":true,\\\"particles\\\":true,\\\"shockwaves\\\":false,\\\"weather\\\":true,\\\"custom_shader\\\":true},"
        "\\\"camera_director\\\":{\\\"active\\\":true,\\\"zoom\\\":1.22,\\\"pan_x\\\":8.0,\\\"pan_y\\\":-4.0},"
        "\\\"lights\\\":[{\\\"kind\\\":\\\"spot\\\",\\\"entity_id\\\":1011,\\\"x\\\":96.0,\\\"y\\\":110.0,\\\"intensity\\\":1.4}],"
        "\\\"custom_shader\\\":{\\\"active\\\":true,\\\"source\\\":\\\"" +
        std::string("#version 330 core\\\\nin vec2 vTexCoord; out vec4 FragColor;\\\\nuniform sampler2D uTexture;\\\\nvoid main() { FragColor = texture(uTexture, vTexCoord); }") +
        "\\\"}}\"}}";
    const std::string ok_imp = bridge.process_json_rpc_line(valid_scene);
    check(ok_imp.find("\"accepted\":true") != std::string::npos &&
          ok_imp.find("\"lights_count\":1") != std::string::npos,
        "import_fx_scene_json accepts complete Rebirth scene payload");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), active_shader, false, dispatcher.get()),
            "apply_supervisory_command applies atomic import_fx_scene");
    }

    check(ecs->weather_state().kind == StadiumWeatherKind::stadium_rain &&
          !ecs->render_layers().shockwaves &&
          ecs->has_camera_override() &&
          ecs->spot_lights().size() == 1u &&
          bridge.custom_shader_status().active,
        "import_fx_scene installs weather, render_layers, camera_director, lights, and custom_shader atomically");

    const std::string exp_active = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":204,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const std::size_t act_pos = exp_active.find("\"fx_scene_digest\":\"");
    check(act_pos != std::string::npos, "active export_fx_scene_json exposes fx_scene_digest");
    const std::string active_digest = exp_active.substr(act_pos + 19u, 16u);
    check(active_digest != base_digest,
        "fx_scene_digest reflects active weather, lights, camera, layers, and custom shader");

    // Malformed payloads for each section must return -32602 and preserve every prior FX state atomically!
    const char* bad_import_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":210,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{\\\"schema_version\\\":1,\\\"weather\\\":{\\\"kind\\\":\\\"storm_bad\\\",\\\"intensity\\\":0.5}}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":211,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{\\\"schema_version\\\":1,\\\"lights\\\":[{\\\"kind\\\":\\\"spot\\\",\\\"intensity\\\":99.0}]}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":212,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{\\\"schema_version\\\":1,\\\"camera_director\\\":{\\\"zoom\\\":5.0}}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":213,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{\\\"schema_version\\\":1,\\\"render_layers\\\":\\\"bad_preset\\\"}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":214,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{\\\"schema_version\\\":1,\\\"custom_shader\\\":{\\\"active\\\":true,\\\"source\\\":\\\"#version 330 core\\\\ntexture2D(uTexture, vTexCoord);\\\"}}\"}}"
    };
    for (const char* bad_rpc : bad_import_rpcs) {
        const std::string r = bridge.process_json_rpc_line(bad_rpc);
        check(r.find("-32602") != std::string::npos,
            "malformed import_fx_scene_json field rejects atomically with -32602");
    }
    check(bridge.drain_commands().empty(),
        "rejected import_fx_scene_json enqueues zero supervisory commands");
    check(ecs->weather_state().kind == StadiumWeatherKind::stadium_rain &&
          !ecs->render_layers().shockwaves &&
          ecs->has_camera_override() &&
          ecs->spot_lights().size() == 1u &&
          bridge.custom_shader_status().active &&
          bridge.process_json_rpc_line("{\"jsonrpc\":\"2.0\",\"id\":215,\"method\":\"export_fx_scene_json\",\"params\":{}}")
              .find("\"fx_scene_digest\":\"" + active_digest + "\"") != std::string::npos,
        "rejected import_fx_scene_json leaves weather, layers, camera, lights, shader, and fx_scene_digest byte-identical");

    bridge.stop();
}

void test_get_ecs_entity_summary_rpc_diagnostics() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->transforms().upsert(kFieldPlayerEntityBase + 10u, Transform2D{150.0f, 110.0f, 1.0f, 1.0f, 0.0f, 5u});
    ecs->point_lights().upsert(
        kFieldPlayerEntityBase + 10u,
        PointLight2D{0.0f, 0.0f, 48.0f, 1.5f, 1.0f, 0.9f, 0.6f, true, 10u});
    ecs->spot_lights().upsert(
        kDynamicFxEntityBase,
        SpotLight2D{0.0f, 0.0f, 0.4f, 0.35f, 0.2f, 160.0f, 1.25f, 1.0f, 0.95f, 0.9f, true, 10u});
    ParticleEmitter2D pe{};
    pe.active = true;
    pe.spawn_rate_hz = 12.0f;
    ecs->emitters().upsert(kFieldPlayerEntityBase + 10u, pe);
    ecs->spawn_particle_burst(150.0f, 110.0f, 16u, pe);
    ecs->spawn_shockwave_ring(150.0f, 110.0f, 4.0f, 24.0f, 0.3f, 0xFFFFFFFFu);
    ecs->set_render_layers(RenderLayerMask{true, false, true, true, true}, true);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for get_ecs_entity_summary checks");
    bridge.set_presentation_ecs(ecs.get());

    const std::string orig = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":301,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    check(orig.find("\"ecs_attached\":true") != std::string::npos &&
          orig.find("\"original_rules_locked\":true") != std::string::npos &&
          orig.find("\"active_point_lights\":0") != std::string::npos &&
          orig.find("\"active_spot_lights\":0") != std::string::npos &&
          orig.find("\"particles\":0.0000") != std::string::npos &&
          orig.find("\"particles\":true") != std::string::npos,
        "get_ecs_entity_summary permitted read-only in Original mode with zeroed Rebirth slots and default layers");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":302,\"method\":\"get_ecs_entity_summary\",\"params\":{\"bad\":1}}")
              .find("-32602") != std::string::npos,
        "get_ecs_entity_summary rejects unexpected params with -32602");

    bridge.set_original_rules_locked(false);
    const std::string reb = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":303,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    check(reb.find("\"original_rules_locked\":false") != std::string::npos &&
          reb.find("\"active_point_lights\":1") != std::string::npos &&
          reb.find("\"active_spot_lights\":1") != std::string::npos &&
          reb.find("\"attached_player_ids\":[10]") != std::string::npos &&
          reb.find("\"player_attached_count\":1") != std::string::npos &&
          reb.find("\"particles\":false") != std::string::npos &&
          reb.find("\"replay_fx_capacity\":128") != std::string::npos &&
          reb.find("\"fx_scene_digest\":\"") != std::string::npos,
        "get_ecs_entity_summary exposes light slots, attached emitter player IDs, occupancy %, render_layers, and digest in Rebirth");

    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    agy::BossEventRule r{};
    std::memcpy(r.id.data(), "zone_shot_rule", 15u);
    std::memcpy(r.required_zone.data(), "box_zone", 9u);
    r.event_kind = SimPresentationEventKind::special_shot_launch;
    r.archetype = agy::BossMomentArchetype::night_championship;
    agy::PitchTriggerZone pz{};
    std::memcpy(pz.id.data(), "box_zone", 9u);
    pz.min_x = 180u; pz.max_x = 248u; pz.min_y = 60u; pz.max_y = 180u;
    (void)disp->set_rules(&r, 1u);
    (void)disp->upsert_pitch_zone(pz);
    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.intensity = 1.2f;
    (void)disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 100, 0, {}, true, 100u, 120u, 10u);
    (void)disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true, nullptr, 100, 0, {}, true, 210u, 120u, 10u);
    bridge.set_boss_event_dispatcher(disp.get());
    const std::string reb_trace = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":304,\"method\":\"get_event_trace\",\"params\":{}}");
    check(reb_trace.find("\"total_rule_fires\":1") != std::string::npos &&
          reb_trace.find("\"zone_filtered_skips\":1") != std::string::npos &&
          reb_trace.find("\"last_fired_rule_id\":\"zone_shot_rule\"") != std::string::npos &&
          reb_trace.find("\"per_rule_fires\":[1]") != std::string::npos,
        "get_event_trace exposes rule_diagnostics (total_rule_fires, zone_filtered_skips, last_fired_rule_id, per_rule_fires) in Rebirth");

    bridge.set_original_rules_locked(true);
    const std::string orig_manifest = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":306,\"method\":\"get_foundation_manifest\",\"params\":{}}");
    check(orig_manifest.find("\"rule_count\":1") != std::string::npos &&
          orig_manifest.find("\"required_zone_rule_count\":1") != std::string::npos,
        "get_foundation_manifest reports active rule_count and required_zone_rule_count read-only in Classic Original mode");
    const std::string orig_trace = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":305,\"method\":\"get_event_trace\",\"params\":{}}");
    check(orig_trace.find("\"total_rule_fires\":0") != std::string::npos &&
          orig_trace.find("\"zone_filtered_skips\":0") != std::string::npos &&
          orig_trace.find("\"last_fired_rule_id\":\"none\"") != std::string::npos,
        "get_event_trace zeroes rule diagnostics in Classic Original mode");

    // Verify required_zone preserves across export_fx_scene_json -> reset_fx_scene -> import_fx_scene_json.
    bridge.set_original_rules_locked(false);
    const std::string exported = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":307,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const ClassicJsonParseResult parsed_exp = parse_classic_json(exported);
    const ClassicJsonValue* res_obj = parsed_exp.ok ? parsed_exp.root.find("result") : nullptr;
    const ClassicJsonValue* json_val = res_obj != nullptr ? res_obj->find("json") : nullptr;
    const ClassicJsonValue* digest_val = res_obj != nullptr ? res_obj->find("fx_scene_digest") : nullptr;
    check(json_val != nullptr && json_val->type == ClassicJsonType::string &&
              digest_val != nullptr && digest_val->type == ClassicJsonType::string &&
              json_val->string_value.find("\"required_zone\":\"box_zone\"") != std::string::npos,
        "export_fx_scene_json serializes required_zone cleanly");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":308,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"accepted\":true") != std::string::npos,
        "reset_fx_scene accepted before re-import");
    (void)bridge.drain_commands();

    const std::string reimport_req =
        "{\"jsonrpc\":\"2.0\",\"id\":309,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
        escape_rpc_string(json_val->string_value) + "}}";
    check(bridge.process_json_rpc_line(reimport_req).find("\"accepted\":true") != std::string::npos,
        "re-importing exported boss_events JSON accepted cleanly");
    ClassicShaderPreset rt_shader{};
    for (const SupervisoryCommand& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, nullptr, rt_shader, false, disp.get()),
            "re-imported scene command applies cleanly");
    }
    check(disp->rule_count() == 1u &&
          std::string_view(disp->rules()[0].required_zone.data()) == "box_zone" &&
          !digest_val->string_value.empty(),
        "round-tripped import -> export -> import preserves required_zone on BossEventRule");

    bridge.stop();
}

void test_dry_run_scene_shader_and_reload_validation() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    const std::string seed_pack =
        "{\"schema_version\":1,\"rules\":[{\"id\":\"seed_r\",\"event_kind\":\"goal_scored\",\"archetype\":\"floodlight_surge\"}]}";
    std::string err;
    check(agy::parse_boss_event_rules_json(seed_pack, *disp, err), "seed pack parses for dry_run check");

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for dry_run checks");
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());

    const std::string scene_candidate =
        "{\"schema_version\":1,"
        "\"lights\":[{\"entity_id\":1000,\"x\":120,\"y\":90,\"radius\":48,\"intensity\":1.5,\"r\":1.0,\"g\":0.8,\"b\":0.3,\"active\":true}],"
        "\"rules\":[{\"id\":\"r1\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\"}],"
        "\"custom_shader\":{\"active\":true,\"source\":\"#version 330 core\\nuniform float u_time_sec;\\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\"}}";

    // Classic Original locks out import_fx_scene_json even when dry_run=true.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":401,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":" +
              escape_rpc_string(scene_candidate) + "}}")
              .find("-32001") != std::string::npos,
        "import_fx_scene_json dry_run locks out with -32001 in Classic Original mode");

    bridge.set_original_rules_locked(false);
    const std::string before_summary = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":402,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");

    const std::string dry_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":403,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":" +
        escape_rpc_string(scene_candidate) + "}}");
    check(dry_ok.find("\"ok\":true") != std::string::npos &&
          dry_ok.find("\"accepted\":false") != std::string::npos &&
          dry_ok.find("\"dry_run\":true") != std::string::npos &&
          dry_ok.find("\"would_apply_lights\":1") != std::string::npos &&
          dry_ok.find("\"shader_valid\":true") != std::string::npos &&
          bridge.drain_commands().empty() &&
          bridge.custom_shader_status().active == false &&
          disp->rule_count() == 1u &&
          std::string_view(disp->rules()[0].id.data()) == "seed_r",
        "import_fx_scene_json dry_run validates scene + GLSL cleanly without mutating live state or queueing commands");

    const std::string after_summary = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":404,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const ClassicJsonParseResult bs = parse_classic_json(before_summary);
    const ClassicJsonParseResult as = parse_classic_json(after_summary);
    check(bs.ok && as.ok &&
          bs.root.find("result")->find("fx_scene_digest")->string_value ==
              as.root.find("result")->find("fx_scene_digest")->string_value,
        "import_fx_scene_json dry_run keeps fx_scene_digest byte-identical");

    // Malformed dry_run returns -32602 without mutating live state.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":405,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":\"{bad\"}}")
              .find("-32602") != std::string::npos &&
          bridge.drain_commands().empty(),
        "malformed import_fx_scene_json dry_run rejects with -32602");

    // set_custom_shader dry_run validates without mutating active shader or incrementing rollback_count on error.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":406,\"method\":\"set_custom_shader\",\"params\":{\"dry_run\":true,\"source\":\"#version 330 core\\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(0.5); }\"}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.drain_commands().empty() &&
          bridge.custom_shader_status().active == false,
        "set_custom_shader dry_run validates GLSL without activating or queueing command");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":407,\"method\":\"set_custom_shader\",\"params\":{\"dry_run\":true,\"source\":\"#version 330 core\\n#include \\\"bad.glsl\\\"\"}}")
              .find("-32602") != std::string::npos &&
          bridge.custom_shader_status().rollback_count == 0u,
        "rejected set_custom_shader dry_run returns -32602 without incrementing rollback_count");

    // reload_mod_pack dry_run against temp valid & broken packs without mutating generation/rollback_count.
    const std::filesystem::path tmp_pack =
        std::filesystem::temp_directory_path() /
        ("cmj_sb_dry_" + std::to_string(static_cast<unsigned long long>(
                             std::chrono::steady_clock::now().time_since_epoch().count())));
    struct PackCleanup {
        std::filesystem::path dir;
        ~PackCleanup() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
    } pack_cleanup{tmp_pack};
    std::filesystem::create_directories(tmp_pack);
    {
        std::ofstream mf(tmp_pack / "manifest.json", std::ios::binary | std::ios::trunc);
        mf << "{\"schema_version\":1,\"pack_id\":\"sb.dry.pack\",\"version\":\"1.0.0\","
              "\"title\":{\"en\":\"Dry\",\"ar\":\"تجربة\",\"ja\":\"テスト\"},"
              "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
              "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}";
        std::ofstream sf(tmp_pack / "shader_preset.json", std::ios::binary | std::ios::trunc);
        sf << "{\"id\":\"crt_scanlines\",\"name\":\"dry_crt\",\"scanline_strength\":0.25}";
        std::ofstream rf(tmp_pack / "rules.json", std::ios::binary | std::ios::trunc);
        rf << "{\"schema_version\":1,\"preset\":\"original\"}";
    }

    const std::string dry_reload = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":408,\"method\":\"reload_mod_pack\",\"params\":{\"dry_run\":true,\"path\":" +
        escape_rpc_string(tmp_pack.u8string()) + "}}");
    check(dry_reload.find("\"ok\":true") != std::string::npos &&
          dry_reload.find("\"dry_run\":true") != std::string::npos &&
          dry_reload.find("\"reloaded\":false") != std::string::npos &&
          bridge.drain_commands().empty(),
        "reload_mod_pack dry_run validates target pack cleanly without queueing command or attaching");

    // Verify invalid dry_run weather / camera_director / render_layers reject cleanly & track counters.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":409,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":" +
              escape_rpc_string("{\"schema_version\":1,\"weather\":{\"weather\":\"storm_bogus\"}}") + "}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":410,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":" +
              escape_rpc_string("{\"schema_version\":1,\"camera_director\":{\"zoom\":99.0}}") + "}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":411,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":" +
              escape_rpc_string("{\"schema_version\":1,\"render_layers\":\"bogus_layer\"}") + "}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":412,\"method\":\"reload_mod_pack\",\"params\":{\"dry_run\":true,\"path\":" +
              escape_rpc_string((tmp_pack / "missing_pack_dir").u8string()) + "}}")
              .find("-32602") != std::string::npos,
        "dry_run rejects invalid weather, out-of-range camera_director zoom, unknown render_layers, and missing pack with -32602");

    // Expected counters from above: passed=3 (id 403, 406, 408), rejected=7 (401, 405, 407, 409, 410, 411, 412).
    const std::string tel_dry = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":413,\"method\":\"get_telemetry\",\"params\":{}}");
    const std::string man_dry = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":414,\"method\":\"get_foundation_manifest\",\"params\":{}}");
    check(tel_dry.find("\"dry_run_passed_count\":3") != std::string::npos &&
          tel_dry.find("\"dry_run_rejected_count\":7") != std::string::npos &&
          man_dry.find("\"dry_run_passed_count\":3") != std::string::npos &&
          man_dry.find("\"dry_run_rejected_count\":7") != std::string::npos,
        "get_telemetry and get_foundation_manifest report dry_run_passed_count and dry_run_rejected_count accurately");

    bridge.stop();
}

void test_end_to_end_sprint9_showcase_workflow() {
    std::filesystem::path showcase_path;
    for (const auto& candidate : {
             std::filesystem::path("examples/rebirth_showcase_kit"),
             std::filesystem::path("../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../examples/rebirth_showcase_kit"),
             std::filesystem::path("../../../examples/rebirth_showcase_kit")}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            showcase_path = candidate;
            break;
        }
    }
    check(!showcase_path.empty(), "examples/rebirth_showcase_kit located for Sprint 9 end-to-end showcase workflow");

    auto watcher = std::make_unique<HotReloadWatcher>();
    std::string attach_err;
    check(watcher->attach(showcase_path, attach_err, 0u, false) && attach_err.empty(),
        "HotReloadWatcher attaches examples/rebirth_showcase_kit cleanly for Sprint 9 showcase workflow");
    const std::shared_ptr<const ValidatedModPackSnapshot> snap = watcher->active_snapshot();
    check(snap != nullptr && snap->has_boss_events && snap->boss_event_rule_count == 8u,
        "showcase snapshot loads all 8 boss_events rules including penalty_box_special_flare");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset active_shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    check(disp->set_rules(snap->boss_event_rules.data(), snap->boss_event_rule_count),
        "dispatcher installs all 8 showcase rules");
    disp->set_emitter_profiles(snap->particle_emitters);
    ecs->set_particle_emitter_profiles(snap->particle_emitters, true);
    for (std::size_t i = 0u; i < snap->pitch_zones.count; ++i) {
        check(disp->upsert_pitch_zone(snap->pitch_zones.zones[i]),
            "dispatcher upserts showcase PitchTriggerZone");
    }

    SupervisoryBridge bridge(0u, false);
    bridge.set_hot_reload_watcher(watcher.get());
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_replay_fx_recorder(rec.get());
    check(bridge.start(), "SupervisoryBridge starts in Rebirth mode for Sprint 9 showcase workflow");

    // 1. Enumerate mod shaders + verify baseline digest before dry_run validations.
    const std::string list_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":501,\"method\":\"list_mod_shaders\",\"params\":{}}");
    const std::size_t p_bloom = list_resp.find("\"name\":\"night_stadium_bloom\"");
    const std::size_t p_scan = list_resp.find("\"name\":\"retro_scanlines_vignette\"");
    const std::size_t p_gold = list_resp.find("\"name\":\"stadium_golden_hour\"");
    check(p_bloom != std::string::npos &&
          p_scan != std::string::npos &&
          p_gold != std::string::npos &&
          p_bloom < p_scan &&
          p_scan < p_gold,
        "list_mod_shaders returns all 3 showcase shaders in lexicographical order");

    const std::string base_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":502,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const ClassicJsonParseResult base_parsed = parse_classic_json(base_sum);
    const std::string base_digest =
        (base_parsed.ok && base_parsed.root.find("result") != nullptr &&
         base_parsed.root.find("result")->find("fx_scene_digest") != nullptr)
            ? base_parsed.root.find("result")->find("fx_scene_digest")->string_value
            : std::string{};
    check(base_digest.size() == 16u, "baseline fx_scene_digest is 16 hex chars");

    // 2. Dry-run checks (1 rejected shader path + 1 accepted scene payload) preserve digest & bump exact counters.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":503,\"method\":\"set_custom_shader\",\"params\":{\"dry_run\":true,\"shader_name\":\"../escape\"}}")
              .find("-32602") != std::string::npos,
        "dry_run invalid shader_name rejects with -32602");
    const std::string dry_scene = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":504,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":" +
        escape_rpc_string("{\"schema_version\":1,\"rules\":[],\"weather\":{\"kind\":\"stadium_snow\",\"intensity\":0.4},\"render_layers\":\"lights_only\"}") +
        "}}");
    check(dry_scene.find("\"ok\":true") != std::string::npos &&
          dry_scene.find("\"dry_run\":true") != std::string::npos &&
          dry_scene.find("\"accepted\":false") != std::string::npos &&
          bridge.drain_commands().empty() &&
          ecs->weather_state().kind == StadiumWeatherKind::clear,
        "dry_run scene import succeeds without mutating ECS weather or queueing commands");

    const std::string post_dry_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":505,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    check(post_dry_sum.find("\"fx_scene_digest\":\"" + base_digest + "\"") != std::string::npos,
        "dry_run checks keep fx_scene_digest byte-identical");
    const std::string dry_tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":506,\"method\":\"get_telemetry\",\"params\":{}}");
    check(dry_tel.find("\"dry_run_passed_count\":1") != std::string::npos &&
          dry_tel.find("\"dry_run_rejected_count\":1") != std::string::npos,
        "dry_run counters track exact passed=1 and rejected=1 counts");

    // 3. Multi-shader swap: night_stadium_bloom -> stadium_golden_hour -> retro_scanlines_vignette.
    for (const char* shader_name : {"night_stadium_bloom", "stadium_golden_hour", "retro_scanlines_vignette"}) {
        const std::string sw_resp = bridge.process_json_rpc_line(
            std::string("{\"jsonrpc\":\"2.0\",\"id\":507,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"") +
            shader_name + "\"}}");
        check(sw_resp.find("\"accepted\":true") != std::string::npos,
            "multi-shader swap accepts showcase shader_name");
        for (const auto& cmd : bridge.drain_commands()) {
            // Pass nullptr for backend when applying GLSL 330 custom shader in headless Software mode.
            check(apply_supervisory_command(cmd, *ecs, nullptr, active_shader, false, disp.get()),
                "apply_supervisory_command activates showcase custom shader");
        }
    }
    check(bridge.custom_shader_status().active &&
          bridge.custom_shader_status().path == "shaders/retro_scanlines_vignette.glsl",
        "retro_scanlines_vignette is active after multi-shader swap");

    // 4. Multi-zone rule evaluation + penalty_box_special_flare fire + incremental Replay-FX streaming.
    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.intensity = 1.4f;
    // Outside penalty_box_surge -> skipped by penalty_box_special_flare's required_zone.
    (void)disp->evaluate_events(&ev, 1u, 100u, *ecs, kBallEntityId, true, nullptr, 25, -1, {}, true, 100u, 120u, 10u);
    // Inside penalty_box_surge -> penalty_box_special_flare fires.
    (void)disp->evaluate_events(&ev, 1u, 220u, *ecs, kBallEntityId, true, nullptr, 25, -1, {}, true, 212u, 120u, 10u);
    const agy::BossScriptHooksTelemetry hooks = disp->telemetry();
    check(hooks.total_rule_fires >= 1u &&
          hooks.zone_filtered_skips >= 1u &&
          std::string_view(hooks.last_fired_rule_id.data()) == "penalty_box_special_flare",
        "multi-zone evaluation filters outside box and fires penalty_box_special_flare inside penalty_box_surge");

    ReplayFxObserveInputs kf1{};
    kf1.step_sequence = 110u;
    kf1.period_progress_pct = 75.0f;
    kf1.weather_kind_id = 3u;
    kf1.boss_moment_triggered = true;
    kf1.boss_archetype_id = 1u;
    kf1.ball_x = 100.0f;
    kf1.ball_y = 120.0f;
    ReplayFxObserveInputs kf2 = kf1;
    kf2.step_sequence = 125u;
    kf2.ball_x = 212.0f;
    check(rec->record_if_triggered(kf1, true) && rec->record_if_triggered(kf2, true),
        "record incremental Replay-FX keyframes for Sprint 9 streaming check");

    const std::string stream_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":508,\"method\":\"export_replay_fx_json\",\"params\":{\"since_sequence\":110,\"limit\":8}}");
    const ClassicJsonParseResult st_outer = parse_classic_json(stream_resp);
    const ClassicJsonValue* st_res = st_outer.ok ? st_outer.root.find("result") : nullptr;
    check(st_outer.ok && st_res != nullptr &&
          st_res->find("keyframe_count") != nullptr &&
          st_res->find("keyframe_count")->int_value == 1 &&
          st_res->find("total_buffered") != nullptr &&
          st_res->find("total_buffered")->int_value == 2 &&
          st_res->find("replay_fx_capacity") != nullptr &&
          st_res->find("replay_fx_capacity")->int_value == 128,
        "export_replay_fx_json streams only incremental keyframe since_sequence=110");

    // 5. Reset profiler metrics, test Classic Original lockout + read-only safety, then return to Rebirth & reset scene.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":509,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "reset_profiler_metrics succeeds in Rebirth mode");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), active_shader, false, disp.get()),
            "apply_supervisory_command executes reset_profiler_metrics cleanly");
    }
    check(ecs->budget_metrics().peak_particles == 0u &&
          ecs->budget_metrics().peak_lights == 0u &&
          ecs->budget_metrics().total_events_dispatched == 0u,
        "reset_profiler_metrics clears ECS peak budget counters");

    bridge.set_original_rules_locked(true);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":510,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"night_stadium_bloom\"}}")
              .find("-32001") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":511,\"method\":\"list_mod_shaders\",\"params\":{}}")
              .find("\"name\":\"retro_scanlines_vignette\"") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":512,\"method\":\"get_event_trace\",\"params\":{}}")
              .find("\"total_rule_fires\":0") != std::string::npos,
        "Classic Original locks out shader mutation (-32001), allows list_mod_shaders, and zeroes rule diagnostics");

    bridge.set_original_rules_locked(false);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":513,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "reset_fx_scene succeeds after returning to Rebirth mode");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), active_shader, false, disp.get()),
            "apply_supervisory_command executes reset_fx_scene after Rebirth return");
    }
    check(!bridge.custom_shader_status().active &&
          ecs->spot_lights().size() == 0u &&
          ecs->point_lights().size() == 0u &&
          ecs->particles().size() == 0u,
        "reset_fx_scene restores clean shader & ECS scene state after Rebirth return");

    bridge.stop();
}

void test_trigger_emitter_overrides_and_enriched_entity_summary() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ParticleEmitterProfileTable tbl{};
    tbl.count = 2u;
    std::memcpy(tbl.profiles[0].id.data(), "gold_spark_burst", 17u);
    tbl.profiles[0].emit_rate = 0.0f;
    tbl.profiles[0].burst_count = 20u;
    tbl.profiles[0].speed_min = 24.0f;
    tbl.profiles[0].speed_max = 48.0f;
    tbl.profiles[0].lifetime_frames = 30u;
    tbl.profiles[0].size_px = 2.0f;
    tbl.profiles[0].additive = true;

    std::memcpy(tbl.profiles[1].id.data(), "goal_fountain_gold", 19u);
    tbl.profiles[1].emit_rate = 16.0f;
    tbl.profiles[1].burst_count = 28u;
    tbl.profiles[1].speed_min = 30.0f;
    tbl.profiles[1].speed_max = 70.0f;
    tbl.profiles[1].lifetime_frames = 48u;
    tbl.profiles[1].size_px = 2.5f;
    tbl.profiles[1].additive = true;
    ecs->set_particle_emitter_profiles(tbl, true);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for trigger_emitter Sprint 10 Wave A test");
    bridge.set_presentation_ecs(ecs.get());

    // 1. Classic Original locks out trigger_emitter with -32001 and zero spawned particles.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":601,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"x\":128,\"y\":120,\"intensity\":1.5}}")
              .find("-32001") != std::string::npos &&
          bridge.drain_commands().empty() &&
          ecs->particles().size() == 0u,
        "trigger_emitter locks out cleanly with -32001 in Classic Original mode");

    // 2. Invalid params/ranges on trigger_emitter reject atomically with -32602 without spawning particles.
    bridge.set_original_rules_locked(false);
    const char* bad_emitter_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":602,\"method\":\"trigger_emitter\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":603,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"missing_profile\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":604,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"x\":-1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":605,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"x\":256}}",
        "{\"jsonrpc\":\"2.0\",\"id\":606,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"y\":\"bad\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":607,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"y\":256}}",
        "{\"jsonrpc\":\"2.0\",\"id\":608,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"intensity\":0.05}}",
        "{\"jsonrpc\":\"2.0\",\"id\":609,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"intensity\":4.1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":610,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"intensity\":\"loud\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":611,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\",\"extra\":1}}"
    };
    for (const char* bad : bad_emitter_rpcs) {
        check(bridge.process_json_rpc_line(bad).find("-32602") != std::string::npos,
            "invalid trigger_emitter params reject atomically with -32602");
    }
    check(bridge.drain_commands().empty() && ecs->particles().size() == 0u,
        "rejected trigger_emitter calls enqueue 0 commands and spawn 0 particles");

    // 3. Omitting optional overrides preserves exact profile defaults cleanly.
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    const std::string def_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":612,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"gold_spark_burst\"}}");
    check(def_resp.find("\"accepted\":true") != std::string::npos &&
          def_resp.find("\"id\":\"gold_spark_burst\"") != std::string::npos &&
          def_resp.find("\"intensity\":1.0000") != std::string::npos,
        "trigger_emitter accepts profile-default invocation cleanly");
    const auto def_cmds = bridge.drain_commands();
    check(def_cmds.size() == 1u &&
          apply_supervisory_command(def_cmds[0], *ecs, backend.get(), shader, false) &&
          ecs->particles().size() == 20u,
        "trigger_emitter default intensity 1.0 preserves exact profile burst_count (20)");
    ecs->particles().clear();

    // 4. Bounded x, y (0..255) & intensity (0.1..4.0) overrides spawn scaled burst + emitter rate at target coords.
    const std::string ovr_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":613,\"method\":\"trigger_emitter\",\"params\":{\"id\":\"goal_fountain_gold\",\"x\":212,\"y\":120,\"intensity\":2.5}}");
    check(ovr_resp.find("\"accepted\":true") != std::string::npos &&
          ovr_resp.find("\"x\":212.0000") != std::string::npos &&
          ovr_resp.find("\"y\":120.0000") != std::string::npos &&
          ovr_resp.find("\"intensity\":2.5000") != std::string::npos,
        "trigger_emitter accepts bounded x, y, intensity overrides cleanly");
    const auto ovr_cmds = bridge.drain_commands();
    check(ovr_cmds.size() == 1u &&
          apply_supervisory_command(ovr_cmds[0], *ecs, backend.get(), shader, false) &&
          ecs->particles().size() == 70u,
        "trigger_emitter intensity=2.5 scales 28-particle profile burst cleanly to 70 particles");
    check(std::abs(ecs->particles().x[0] - 212.0f) < 0.01f &&
          std::abs(ecs->particles().y[0] - 120.0f) < 0.01f,
        "trigger_emitter spawns particles at overridden (x=212, y=120) coordinates");

    // trigger_particle_emitter also supports optional intensity override while staying backward compatible.
    ecs->particles().clear();
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":614,\"method\":\"trigger_particle_emitter\",\"params\":{\"emitter_id\":\"gold_spark_burst\",\"intensity\":0.5}}")
              .find("\"intensity\":0.5000") != std::string::npos,
        "trigger_particle_emitter supports optional intensity override");
    const auto legacy_cmds = bridge.drain_commands();
    check(legacy_cmds.size() == 1u &&
          apply_supervisory_command(legacy_cmds[0], *ecs, backend.get(), shader, false) &&
          ecs->particles().size() == 10u,
        "trigger_particle_emitter intensity=0.5 scales burst cleanly to 10 particles");

    // 5. Enriched POD get_ecs_entity_summary fields: custom_glsl_active, weather_preset_id, camera_zoom.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":615,\"method\":\"trigger_weather\",\"params\":{\"weather\":\"stadium_snow\",\"intensity\":0.8}}")
              .find("\"accepted\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":616,\"method\":\"set_camera_override\",\"params\":{\"zoom\":1.25}}")
              .find("\"accepted\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":617,\"method\":\"set_custom_shader\",\"params\":{\"source\":\"#version 330 core\\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\"}}")
              .find("\"accepted\":true") != std::string::npos,
        "seed weather, camera_zoom, and custom shader for enriched get_ecs_entity_summary");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, nullptr, shader, false),
            "apply weather, camera override, and custom shader cleanly");
    }

    const std::string reb_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":618,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    check(reb_sum.find("\"custom_glsl_active\":true") != std::string::npos &&
          reb_sum.find("\"weather_preset_id\":4") != std::string::npos &&
          reb_sum.find("\"camera_zoom\":1.2500") != std::string::npos,
        "get_ecs_entity_summary exposes custom_glsl_active, weather_preset_id, and camera_zoom in Rebirth");

    bridge.set_original_rules_locked(true);
    const std::string orig_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":619,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    check(orig_sum.find("\"custom_glsl_active\":false") != std::string::npos &&
          orig_sum.find("\"weather_preset_id\":0") != std::string::npos &&
          orig_sum.find("\"camera_zoom\":1.0000") != std::string::npos,
        "get_ecs_entity_summary resets custom_glsl_active, weather_preset_id, and camera_zoom cleanly in Classic Original");

    bridge.stop();
}

void test_universal_dry_run_spot_light_weather_and_emitter_parity() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ParticleEmitterProfileTable tbl{};
    tbl.count = 1u;
    std::memcpy(tbl.profiles[0].id.data(), "gold_spark_burst", 17u);
    tbl.profiles[0].burst_count = 20u;
    ecs->set_particle_emitter_profiles(tbl, true);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts for universal dry_run parity test");
    bridge.set_presentation_ecs(ecs.get());

    // 1. Classic Original locks out dry_run across set_spot_light, set_weather, and trigger_emitter with -32001.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":701,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":true,\"x\":120,\"y\":90,\"intensity\":1.5}}")
              .find("-32001") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":702,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"stadium_rain\",\"intensity\":0.8}}")
              .find("-32001") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":703,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"gold_spark_burst\",\"x\":212,\"y\":120,\"intensity\":1.5}}")
              .find("-32001") != std::string::npos &&
          bridge.drain_commands().empty(),
        "dry_run locks out cleanly with -32001 across set_spot_light, set_weather, and trigger_emitter in Classic Original");

    // 2. Capture baseline digest before Rebirth dry_run passes & rejections.
    bridge.set_original_rules_locked(false);
    const std::string base_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":704,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const ClassicJsonParseResult base_parsed = parse_classic_json(base_sum);
    const std::string base_digest =
        (base_parsed.ok && base_parsed.root.find("result") != nullptr &&
         base_parsed.root.find("result")->find("fx_scene_digest") != nullptr)
            ? base_parsed.root.find("result")->find("fx_scene_digest")->string_value
            : std::string{};
    check(base_digest.size() == 16u, "baseline fx_scene_digest captured before universal dry_run parity");

    // Valid dry_run invocations across set_spot_light / spawn_spot_light, set_weather / trigger_weather, trigger_emitter / trigger_particle_emitter.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":705,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":true,\"entity_id\":9001,\"x\":210,\"y\":115,\"intensity\":1.6}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":706,\"method\":\"spawn_spot_light\",\"params\":{\"dry_run\":true,\"x\":100,\"y\":100}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":707,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"night_championship\",\"intensity\":0.9}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":708,\"method\":\"trigger_weather\",\"params\":{\"dry_run\":true,\"weather\":\"stadium_snow\",\"intensity\":0.5}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":709,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"gold_spark_burst\",\"x\":212,\"y\":120,\"intensity\":2.0}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":710,\"method\":\"trigger_particle_emitter\",\"params\":{\"dry_run\":true,\"emitter_id\":\"gold_spark_burst\",\"intensity\":0.5}}")
              .find("\"dry_run\":true") != std::string::npos,
        "valid dry_run invocations succeed cleanly across spot light, weather, and emitter RPCs");

    // Malformed dry_run invocations reject atomically with -32602 without mutating ECS or queueing commands.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":711,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":true,\"intensity\":99.0}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":712,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"bogus_storm\"}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":713,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"gold_spark_burst\",\"x\":256}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":714,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"gold_spark_burst\",\"intensity\":5.0}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":715,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":\"yes\"}}")
              .find("-32602") != std::string::npos,
        "invalid dry_run spot light, weather, and emitter invocations reject atomically with -32602");

    check(bridge.drain_commands().empty() &&
          ecs->spot_lights().size() == 0u &&
          ecs->weather_state().kind == StadiumWeatherKind::clear &&
          ecs->particles().size() == 0u &&
          bridge.process_json_rpc_line("{\"jsonrpc\":\"2.0\",\"id\":716,\"method\":\"get_ecs_entity_summary\",\"params\":{}}")
              .find("\"fx_scene_digest\":\"" + base_digest + "\"") != std::string::npos,
        "universal dry_run passes & rejections leave spot lights, weather, particles, command queue, and fx_scene_digest untouched");

    // Passed=6 (705..710), Rejected=8 (701, 702, 703, 711, 712, 713, 714, 715).
    const std::string tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":717,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel.find("\"dry_run_passed_count\":6") != std::string::npos &&
          tel.find("\"dry_run_rejected_count\":8") != std::string::npos,
        "universal dry_run counters match exact passed=6 and rejected=8 across all Sprint 10 Wave B RPCs");

    bridge.stop();
}

void test_replay_fx_window_filtering_and_set_shader_uniforms() {
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs k1{};
    k1.step_sequence = 40u;
    k1.period_progress_pct = 25.0f;
    k1.weather_kind_id = 1u; // stadium_rain
    k1.ball_x = 90.0f;
    ReplayFxObserveInputs k2 = k1;
    k2.step_sequence = 75u;
    k2.weather_kind_id = 1u;
    k2.boss_moment_triggered = true;
    k2.boss_archetype_id = 0u; // overdrive_aura
    k2.ball_x = 180.0f;
    ReplayFxObserveInputs k3 = k1;
    k3.step_sequence = 110u;
    k3.weather_kind_id = 4u; // stadium_snow
    k3.custom_glsl_active = true;
    k3.custom_glsl_revision = 1u;
    k3.ball_x = 212.0f;
    check(rec->record_if_triggered(k1, true) &&
          rec->record_if_triggered(k2, true) &&
          rec->record_if_triggered(k3, true),
        "seed 3 keyframes for Replay FX window filtering");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, true);
    check(bridge.start(), "bridge starts in Original mode for Sprint 11 Wave A checks");
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_replay_fx_recorder(rec.get());

    // 1. export_replay_fx range & kind filtering allowed read-only in Original mode; invalid ranges reject -32602.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":801,\"method\":\"export_replay_fx\",\"params\":{\"min_frame\":100,\"max_frame\":50}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":802,\"method\":\"export_replay_fx\",\"params\":{\"min_frame\":-5}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":803,\"method\":\"export_replay_fx\",\"params\":{\"kind\":\"bogus\"}}")
              .find("-32602") != std::string::npos,
        "export_replay_fx rejects inverted/negative ranges and invalid kind with -32602");

    const std::string win_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":804,\"method\":\"export_replay_fx\",\"params\":{\"min_frame\":50,\"max_frame\":110,\"kind\":\"boss_moment\"}}");
    const ClassicJsonParseResult w_outer = parse_classic_json(win_resp);
    const ClassicJsonValue* w_res = w_outer.ok ? w_outer.root.find("result") : nullptr;
    const ClassicJsonValue* w_json = w_res != nullptr ? w_res->find("json") : nullptr;
    const ClassicJsonParseResult w_inner =
        (w_json != nullptr && w_json->type == ClassicJsonType::string)
            ? parse_classic_json(w_json->string_value)
            : ClassicJsonParseResult{};
    const ClassicJsonValue* w_kfs = w_inner.ok ? w_inner.root.find("keyframes") : nullptr;
    check(w_outer.ok && w_res != nullptr &&
          w_res->find("keyframe_count") != nullptr &&
          w_res->find("keyframe_count")->int_value == 1 &&
          w_kfs != nullptr && w_kfs->array_value.size() == 1u &&
          w_kfs->array_value[0].find("sequence") != nullptr &&
          w_kfs->array_value[0].find("sequence")->int_value == 75,
        "export_replay_fx filters cleanly by min_frame/max_frame/kind read-only in Original mode");

    // 2. set_shader_uniforms locks out with -32001 in Classic Original (including dry_run).
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":805,\"method\":\"set_shader_uniforms\",\"params\":{\"dry_run\":true,\"bloom_boost\":1.2}}")
              .find("-32001") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":806,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.2}}")
              .find("-32001") != std::string::npos,
        "set_shader_uniforms locks out cleanly with -32001 in Classic Original mode");

    // 3. Rebirth mode: dry_run atomic preview & validation, digest invariance, live apply & round-trip export/import.
    bridge.set_original_rules_locked(false);
    const std::string pre_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":807,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const std::string base_dig =
        parse_classic_json(pre_sum).root.find("result")->find("fx_scene_digest")->string_value;

    const std::string su_dry = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":808,\"method\":\"set_shader_uniforms\",\"params\":{\"dry_run\":true,\"bloom_boost\":1.25,\"vignette_strength\":0.55,\"grade_warmth\":-0.35}}");
    check(su_dry.find("\"ok\":true") != std::string::npos &&
          su_dry.find("\"dry_run\":true") != std::string::npos &&
          bridge.drain_commands().empty() &&
          ecs->shader_tuning().bloom_boost == 0.0f &&
          bridge.process_json_rpc_line("{\"jsonrpc\":\"2.0\",\"id\":809,\"method\":\"get_ecs_entity_summary\",\"params\":{}}")
              .find("\"fx_scene_digest\":\"" + base_dig + "\"") != std::string::npos,
        "set_shader_uniforms dry_run validates bounds cleanly without mutating tuning or fx_scene_digest");

    // Reject out-of-range / NaN / empty / unknown keys cleanly.
    const char* bad_su[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":810,\"method\":\"set_shader_uniforms\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":811,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":2.5}}",
        "{\"jsonrpc\":\"2.0\",\"id\":812,\"method\":\"set_shader_uniforms\",\"params\":{\"vignette_strength\":-0.1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":813,\"method\":\"set_shader_uniforms\",\"params\":{\"grade_warmth\":1.5}}",
        "{\"jsonrpc\":\"2.0\",\"id\":814,\"method\":\"set_shader_uniforms\",\"params\":{\"dry_run\":true,\"unknown\":1}}"
    };
    for (const char* bad : bad_su) {
        check(bridge.process_json_rpc_line(bad).find("-32602") != std::string::npos,
            "invalid set_shader_uniforms rejects atomically with -32602");
    }

    // Apply bounded tuning + verify telemetry, entity summary, digest shift, and export/import round-trip!
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":815,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.25,\"vignette_strength\":0.55,\"grade_warmth\":-0.35}}")
              .find("\"accepted\":true") != std::string::npos,
        "set_shader_uniforms accepts valid bounded parameters");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "apply_supervisory_command applies set_shader_uniforms cleanly");
    }

    const std::string live_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":816,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const std::string live_dig =
        parse_classic_json(live_sum).root.find("result")->find("fx_scene_digest")->string_value;
    check(live_dig != base_dig &&
          live_sum.find("\"bloom_boost\":1.2500") != std::string::npos &&
          live_sum.find("\"vignette_strength\":0.5500") != std::string::npos &&
          live_sum.find("\"grade_warmth\":-0.3500") != std::string::npos,
        "get_ecs_entity_summary exposes live shader_uniforms and updated fx_scene_digest");

    const std::string exp_scene = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":817,\"method\":\"export_fx_scene\",\"params\":{}}");
    const ClassicJsonParseResult exp_parsed = parse_classic_json(exp_scene);
    const std::string scene_json_payload =
        exp_parsed.root.find("result")->find("json")->string_value;
    check(scene_json_payload.find("\"shader_uniforms\":") != std::string::npos,
        "export_fx_scene serializes active shader_uniforms cleanly");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":818,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "reset_fx_scene succeeds before import_fx_scene round-trip");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "reset_fx_scene zeroes shader_tuning cleanly");
    }
    check(ecs->shader_tuning().bloom_boost == 0.0f &&
          bridge.process_json_rpc_line("{\"jsonrpc\":\"2.0\",\"id\":819,\"method\":\"get_ecs_entity_summary\",\"params\":{}}")
              .find("\"fx_scene_digest\":\"" + base_dig + "\"") != std::string::npos,
        "reset_fx_scene restores baseline shader_tuning and fx_scene_digest");

    const std::string imp_resp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":820,\"method\":\"import_fx_scene\",\"params\":{\"json\":" +
        escape_rpc_string(scene_json_payload) + "}}");
    check(imp_resp.find("\"accepted\":true") != std::string::npos,
        "import_fx_scene accepts exported scene containing shader_uniforms");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "apply_supervisory_command restores shader_uniforms from imported scene");
    }
    check(std::abs(ecs->shader_tuning().bloom_boost - 1.25f) < 0.001f &&
          std::abs(ecs->shader_tuning().vignette_strength - 0.55f) < 0.001f &&
          std::abs(ecs->shader_tuning().grade_warmth + 0.35f) < 0.001f,
        "export_fx_scene <-> import_fx_scene round-trips bounded shader_uniforms accurately");

    bridge.stop();
}

void test_multi_pack_reload_mod_pack_atomic_rollback_and_digest_invariance() {
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("cmj_sb_multipack_" + std::to_string(static_cast<unsigned long long>(
                                   std::chrono::steady_clock::now().time_since_epoch().count())));
    struct Cleanup {
        std::filesystem::path p;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    } cleanup{root};
    const std::filesystem::path pack_a = root / "pack_a";
    const std::filesystem::path pack_b = root / "pack_b";
    std::filesystem::create_directories(pack_a / "shaders");
    std::filesystem::create_directories(pack_b / "shaders");

    auto write_pack = [](const std::filesystem::path& dir, const char* id, const char* glsl, const char* boss_json) {
        std::ofstream mf(dir / "manifest.json", std::ios::binary | std::ios::trunc);
        mf << "{\"schema_version\":1,\"pack_id\":\"" << id << "\",\"version\":\"1.0.0\","
              "\"title\":{\"en\":\"P\",\"ar\":\"ح\",\"ja\":\"パ\"},"
              "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
              "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}";
        std::ofstream rf(dir / "rules.json", std::ios::binary | std::ios::trunc);
        rf << "{\"schema_version\":1,\"preset\":\"original\"}";
        std::ofstream sf(dir / "shader_preset.json", std::ios::binary | std::ios::trunc);
        sf << "{\"id\":\"custom_external\",\"name\":\"p_sh\",\"shader_language\":\"glsl_330\",\"external_shader_path\":\"shaders/fx.glsl\",\"bloom_strength\":0.3}";
        std::ofstream gf(dir / "shaders" / "fx.glsl", std::ios::binary | std::ios::trunc);
        gf << glsl;
        std::ofstream bf(dir / "boss_events.json", std::ios::binary | std::ios::trunc);
        bf << boss_json;
    };

    const char* valid_glsl_a =
        "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor;\nuniform sampler2D uTexture;\n"
        "uniform float u_bloom_boost;\nvoid main(){ FragColor = texture(uTexture, vTexCoord); }\n";
    const char* valid_glsl_b =
        "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor;\nuniform sampler2D uTexture;\n"
        "uniform float u_grade_warmth;\nvoid main(){ FragColor = texture(uTexture, vTexCoord); }\n";

    write_pack(
        pack_a, "sb.pack.a", valid_glsl_a,
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":30,\"enabled\":true}],"
        "\"shader_uniforms\":{\"bloom_boost\":1.1,\"vignette_strength\":0.4,\"grade_warmth\":0.2}}");
    write_pack(
        pack_b, "sb.pack.b", valid_glsl_b,
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"cooldown_frames\":40,\"enabled\":true},"
        "{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":30,\"enabled\":true}],"
        "\"shader_uniforms\":{\"bloom_boost\":0.6,\"vignette_strength\":0.7,\"grade_warmth\":-0.5}}");

    HotReloadWatcher watcher;
    std::string err;
    check(watcher.attach(pack_a, err, 0u, false), "attach pack_a cleanly");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, false);
    bridge.set_original_rules_locked(false);
    bridge.set_hot_reload_watcher(&watcher);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    check(bridge.start(), "bridge starts for multi-pack rollback test");

    // Apply initial pack_a state via force reload_mod_pack.
    const std::string init_a = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":901,\"method\":\"reload_mod_pack\",\"params\":{\"force\":true}}");
    check(init_a.find("\"reloaded\":true") != std::string::npos, "pack_a force reload succeeds");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "pack_a applies rules and shader_uniforms to ECS");
    }
    const std::uint64_t base_digest = ecs->compute_fx_scene_digest();
    check(disp->rule_count() == 1u &&
          std::abs(ecs->shader_tuning().bloom_boost - 1.1f) < 0.001f,
        "pack_a active rule_count=1 and bloom_boost=1.1");

    // Malformed boss_events.json in pack_b -> reload_mod_pack rolls back atomically, digest & tuning invariant!
    write_pack(pack_b, "sb.pack.b", valid_glsl_b, "{ broken json");
    const std::string bad_b = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":902,\"method\":\"reload_mod_pack\",\"params\":{\"path\":" +
        escape_rpc_string(pack_b.u8string()) + "}}");
    check(bad_b.find("\"reloaded\":false") != std::string::npos &&
          bad_b.find("\"rolled_back\":true") != std::string::npos &&
          bridge.drain_commands().empty() &&
          ecs->compute_fx_scene_digest() == base_digest &&
          disp->rule_count() == 1u &&
          std::abs(ecs->shader_tuning().bloom_boost - 1.1f) < 0.001f,
        "malformed pack_b rolls back leaving digest, rule_count, and shader_uniforms byte-for-byte invariant");

    // Forbidden while loop GLSL in pack_b -> rolls back atomically!
    write_pack(
        pack_b, "sb.pack.b",
        "#version 330 core\nout vec4 FragColor;\nvoid main(){ while(true){} FragColor=vec4(1.0); }\n",
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":0.2,\"vignette_strength\":0.1,\"grade_warmth\":0.0}}");
    const std::string bad_glsl = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":903,\"method\":\"reload_mod_pack\",\"params\":{\"path\":" +
        escape_rpc_string(pack_b.u8string()) + "}}");
    check(bad_glsl.find("\"rolled_back\":true") != std::string::npos &&
          ecs->compute_fx_scene_digest() == base_digest &&
          disp->rule_count() == 1u,
        "forbidden while loop GLSL in pack_b rolls back leaving digest and rule_count invariant");

    // Out-of-range shader_uniforms in pack_b -> rolls back atomically!
    write_pack(
        pack_b, "sb.pack.b", valid_glsl_b,
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":5.5}}");
    const std::string bad_uni = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":904,\"method\":\"reload_mod_pack\",\"params\":{\"path\":" +
        escape_rpc_string(pack_b.u8string()) + "}}");
    check(bad_uni.find("\"rolled_back\":true") != std::string::npos &&
          ecs->compute_fx_scene_digest() == base_digest &&
          std::abs(ecs->shader_tuning().bloom_boost - 1.1f) < 0.001f,
        "out-of-range shader_uniforms in pack_b rolls back preserving shader_tuning and digest");

    // Restore valid pack_b -> switches cleanly and updates rule_count, shader_tuning, and digest!
    write_pack(
        pack_b, "sb.pack.b", valid_glsl_b,
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"cooldown_frames\":40,\"enabled\":true},"
        "{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":30,\"enabled\":true}],"
        "\"shader_uniforms\":{\"bloom_boost\":0.6,\"vignette_strength\":0.7,\"grade_warmth\":-0.5}}");
    const std::string ok_b = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":905,\"method\":\"reload_mod_pack\",\"params\":{\"path\":" +
        escape_rpc_string(pack_b.u8string()) + "}}");
    check(ok_b.find("\"reloaded\":true") != std::string::npos &&
          ok_b.find("\"rolled_back\":false") != std::string::npos &&
          ok_b.find("sb.pack.b") != std::string::npos,
        "valid pack_b hot-swaps cleanly after rollbacks");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "pack_b applies updated rules and shader_uniforms cleanly");
    }
    check(disp->rule_count() == 2u &&
          std::abs(ecs->shader_tuning().bloom_boost - 0.6f) < 0.001f &&
          std::abs(ecs->shader_tuning().grade_warmth + 0.5f) < 0.001f &&
          ecs->compute_fx_scene_digest() != base_digest,
        "valid pack_b recovery updates rules, shader_uniforms, and digest cleanly");

    bridge.stop();
}

void test_incremental_export_replay_fx_cursor_parity_across_shader_and_rollback() {
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("cmj_sb_cursor_" + std::to_string(static_cast<unsigned long long>(
                                 std::chrono::steady_clock::now().time_since_epoch().count())));
    struct Cleanup {
        std::filesystem::path p;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    } cleanup{root};
    const std::filesystem::path good_pack = root / "good";
    const std::filesystem::path bad_pack = root / "bad";
    std::filesystem::create_directories(good_pack / "shaders");
    std::filesystem::create_directories(bad_pack / "shaders");

    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << s;
    };
    const char* valid_glsl =
        "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor;\nuniform sampler2D uTexture;\n"
        "uniform float u_bloom_boost;\nvoid main(){ FragColor = texture(uTexture, vTexCoord); }\n";
    write_text(good_pack / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"cursor.good\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"G\",\"ar\":\"ج\",\"ja\":\"G\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
    write_text(good_pack / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
    write_text(good_pack / "shader_preset.json",
        "{\"id\":\"custom_external\",\"name\":\"good_sh\",\"shader_language\":\"glsl_330\","
        "\"external_shader_path\":\"shaders/fx.glsl\",\"bloom_strength\":0.3}");
    write_text(good_pack / "shaders" / "fx.glsl", valid_glsl);
    write_text(good_pack / "boss_events.json", "{\"schema_version\":1,\"rules\":[]}");

    write_text(bad_pack / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"cursor.bad\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"B\",\"ar\":\"ب\",\"ja\":\"B\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
    write_text(bad_pack / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
    write_text(bad_pack / "shader_preset.json",
        "{\"id\":\"custom_external\",\"name\":\"bad_sh\",\"shader_language\":\"glsl_330\","
        "\"external_shader_path\":\"shaders/fx.glsl\",\"bloom_strength\":0.3}");
    write_text(bad_pack / "shaders" / "fx.glsl",
        "#version 330 core\nout vec4 FragColor; void main(){ while(true){} FragColor=vec4(1.0); }\n");

    HotReloadWatcher watcher;
    std::string err;
    check(watcher.attach(good_pack, err, 0u, false), "attach good_pack for cursor parity test");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, false);
    bridge.set_original_rules_locked(false);
    bridge.set_hot_reload_watcher(&watcher);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_replay_fx_recorder(rec.get());
    check(bridge.start(), "bridge starts for incremental cursor parity test");

    // Record 5 replay FX keyframes interleaved with live shader/uniform tuning and rejected reload_mod_pack.
    auto record_step = [&](std::uint64_t seq, std::uint8_t weather, bool boss, bool glsl_active, std::uint32_t glsl_rev, bool major) {
        ReplayFxObserveInputs in{};
        in.step_sequence = seq;
        in.weather_kind_id = weather;
        in.boss_moment_triggered = boss;
        in.boss_archetype_id = boss ? 1u : kReplayFxBossArchetypeNone;
        in.custom_glsl_active = glsl_active;
        in.custom_glsl_revision = glsl_rev;
        in.has_major_sim_event = major;
        check(rec->record_if_triggered(in, true), "cursor parity recorded keyframe");
    };
    record_step(12u, 1u, false, false, 0u, false);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":950,\"method\":\"set_custom_shader\",\"params\":{\"shader_name\":\"fx\"}}")
              .find("\"accepted\":true") != std::string::npos,
        "cursor parity live set_custom_shader accepted");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":951,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.3,\"grade_warmth\":0.4}}")
              .find("\"accepted\":true") != std::string::npos,
        "cursor parity live set_shader_uniforms accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, nullptr, shader, false, disp.get()),
            "cursor parity applies shader & uniform commands");
    }
    record_step(24u, 1u, false, true, 1u, false);
    record_step(36u, 1u, true, true, 1u, false);

    // Rejected reload_mod_pack (while loop) must NOT alter buffered keyframes or digest!
    const std::uint64_t pre_rb_digest = ecs->compute_fx_scene_digest();
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":952,\"method\":\"reload_mod_pack\",\"params\":{\"path\":" +
              escape_rpc_string(bad_pack.u8string()) + "}}")
              .find("\"rolled_back\":true") != std::string::npos &&
          rec->keyframe_count() == 3u &&
          ecs->compute_fx_scene_digest() == pre_rb_digest,
        "rejected reload_mod_pack leaves replay FX buffer and digest untouched");

    record_step(48u, 2u, false, true, 1u, true);
    record_step(60u, 2u, true, true, 2u, true);

    auto collect_rpc_cursor = [&](std::optional<std::uint64_t> min_f,
                                  std::optional<std::uint64_t> max_f,
                                  const char* kind_str,
                                  std::size_t limit) {
        std::vector<std::uint64_t> seqs;
        std::optional<std::uint64_t> cursor;
        for (int guard = 0; guard < 16; ++guard) {
            std::string p = "{\"limit\":" + std::to_string(limit);
            if (cursor.has_value()) {
                p += ",\"since_sequence\":" + std::to_string(*cursor);
            }
            if (min_f.has_value()) {
                p += ",\"min_frame\":" + std::to_string(*min_f);
            }
            if (max_f.has_value()) {
                p += ",\"max_frame\":" + std::to_string(*max_f);
            }
            if (kind_str != nullptr) {
                p += ",\"kind\":\"" + std::string(kind_str) + "\"";
            }
            p += "}";
            const std::string rpc = bridge.process_json_rpc_line(
                "{\"jsonrpc\":\"2.0\",\"id\":960,\"method\":\"export_replay_fx\",\"params\":" + p + "}");
            const ClassicJsonParseResult outer = parse_classic_json(rpc);
            const ClassicJsonValue* res = outer.ok ? outer.root.find("result") : nullptr;
            const ClassicJsonValue* inner_str = (res != nullptr) ? res->find("json") : nullptr;
            const ClassicJsonValue* kcount = (res != nullptr) ? res->find("keyframe_count") : nullptr;
            check(outer.ok && res != nullptr && inner_str != nullptr && kcount != nullptr,
                "export_replay_fx cursor page returned valid JSON result");
            const std::size_t cnt = static_cast<std::size_t>(kcount->int_value);
            if (cnt == 0u) {
                break;
            }
            const ClassicJsonParseResult inner = parse_classic_json(inner_str->string_value);
            const ClassicJsonValue* arr = inner.ok ? inner.root.find("keyframes") : nullptr;
            check(inner.ok && arr != nullptr && arr->array_value.size() == cnt,
                "inner replay FX JSON keyframes array matches keyframe_count");
            for (const ClassicJsonValue& item : arr->array_value) {
                const std::uint64_t s = static_cast<std::uint64_t>(item.find("sequence")->int_value);
                seqs.push_back(s);
                cursor = s;
            }
            if (cnt < limit) {
                break;
            }
        }
        return seqs;
    };

    const std::vector<std::uint64_t> full_all = collect_rpc_cursor(std::nullopt, std::nullopt, "all", 128u);
    const std::vector<std::uint64_t> paged_all = collect_rpc_cursor(std::nullopt, std::nullopt, "all", 2u);
    check(full_all == std::vector<std::uint64_t>({12u, 24u, 36u, 48u, 60u}) &&
          paged_all == full_all,
        "export_replay_fx limit=2 cursor streaming matches unfiltered export losslessly");

    const std::vector<std::uint64_t> paged_win = collect_rpc_cursor(24ull, 55ull, nullptr, 1u);
    const std::vector<std::uint64_t> paged_boss = collect_rpc_cursor(std::nullopt, std::nullopt, "boss_moment", 1u);
    check(paged_win == std::vector<std::uint64_t>({24u, 36u, 48u}) &&
          paged_boss == std::vector<std::uint64_t>({36u, 60u}),
        "windowed & boss_moment cursor streaming isolate exact subsequences");

    // Read-only cursor streaming stays allowed in Classic Original mode.
    bridge.set_original_rules_locked(true);
    const std::vector<std::uint64_t> orig_paged = collect_rpc_cursor(24ull, 55ull, "all", 2u);
    check(orig_paged == std::vector<std::uint64_t>({24u, 36u, 48u}),
        "incremental export_replay_fx cursor streaming remains allowed read-only in Original mode");

    bridge.stop();
}

void test_pool_eviction_telemetry_and_camera_director_dry_run_parity() {
    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch;
    MatchPersistentArena persistent;
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    // Saturate particles (+12) and shockwaves (+4) to trigger deterministic pool evictions.
    ParticleEmitter2D spec{};
    spec.lifetime_sec = 0.4f;
    ecs->spawn_particle_burst(100.0f, 100.0f, 1024u, spec);
    ecs->spawn_particle_burst(110.0f, 110.0f, 12u, spec);
    for (int i = 0; i < 36; ++i) {
        ecs->spawn_shockwave_ring(128.0f, 120.0f, 4.0f, 24.0f, 0.3f, 0xFFFFFFFFu);
    }
    check(ecs->pool_eviction_count() == 16u, "pool saturation produced 16 deterministic evictions");

    SupervisoryBridge bridge(0u, false);
    bridge.set_original_rules_locked(false);
    bridge.set_presentation_ecs(ecs.get());
    check(bridge.start(), "bridge starts for pool_eviction_count + set_camera_director dry_run checks");

    auto push_tel = [&](bool orig_lock) {
        bridge.update_telemetry(make_supervisory_telemetry_snapshot(
            *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, orig_lock));
    };
    push_tel(false);
    const std::string tel_rebirth = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_rebirth.find("\"pool_eviction_count\":16") != std::string::npos,
        "get_telemetry exposes arena_telemetry.pool_eviction_count in Rebirth mode");

    // Original rules mode zeroes Rebirth pool_eviction_count in telemetry & locks out set_camera_director dry_run.
    bridge.set_original_rules_locked(true);
    push_tel(true);
    const std::string tel_orig = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_orig.find("\"pool_eviction_count\":0") != std::string::npos,
        "get_telemetry reports pool_eviction_count=0 in Classic Original mode");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_camera_director\",\"params\":{\"dry_run\":true,\"camera_zoom\":1.2}}")
              .find("-32001") != std::string::npos,
        "set_camera_director dry_run returns -32001 in Classic Original mode");

    // Rebirth set_camera_director dry_run non-mutation + -32602 validation parity + reset_profiler_metrics clears evictions.
    bridge.set_original_rules_locked(false);
    const std::uint64_t digest_before = ecs->compute_fx_scene_digest();
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_camera_director\",\"params\":{\"dry_run\":true,\"camera_zoom\":1.3,\"pan_x\":18.0,\"pan_y\":-12.0}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.drain_commands().empty() &&
          !ecs->has_camera_override() &&
          ecs->compute_fx_scene_digest() == digest_before,
        "set_camera_director dry_run:true succeeds without mutating ECS or digest");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_camera_director\",\"params\":{\"dry_run\":true,\"camera_zoom\":2.5}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_camera_director\",\"params\":{\"zoom\":1.2,\"camera_zoom\":1.2}}")
              .find("-32602") != std::string::npos,
        "set_camera_director rejects out-of-range and conflicting zoom keys with -32602");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_camera_director\",\"params\":{\"camera_zoom\":1.3,\"pan_x\":18.0,\"pan_y\":-12.0}}")
              .find("\"accepted\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
              .find("\"accepted\":true") != std::string::npos,
        "set_camera_director and reset_profiler_metrics accepted in Rebirth mode");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, nullptr, shader, false),
            "apply_supervisory_command executes set_camera_director and reset_profiler_metrics");
    }
    push_tel(false);
    const std::string tel_reset = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"get_telemetry\",\"params\":{}}");
    check(ecs->has_camera_override() &&
          std::abs(ecs->camera_override().zoom - 1.3f) < 0.001f &&
          ecs->pool_eviction_count() == 0u &&
          tel_reset.find("\"pool_eviction_count\":0") != std::string::npos,
        "reset_profiler_metrics zeroes pool_eviction_count cleanly in ECS and telemetry");

    bridge.stop();
}

void test_sprint12_wave_b_weather_crossfade_and_lighting_dry_run_parity() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    SupervisoryBridge bridge(0u, false);
    bridge.set_original_rules_locked(false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());
    check(bridge.start(), "SupervisoryBridge starts for Sprint 12 Wave B parity test");

    const std::string manifest = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_foundation_manifest\",\"params\":{}}");
    check(manifest.find("\"fog_derby\"") != std::string::npos,
        "get_foundation_manifest exposes fog_derby in weather preset lists");

    // 1. Original mode lockout for set_environment_lighting & set_weather with dry_run:true.
    bridge.set_original_rules_locked(true);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_environment_lighting\",\"params\":{\"dry_run\":true,\"ambient_r\":0.6}}")
              .find("-32001") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"fog_derby\",\"intensity\":0.9}}")
              .find("-32001") != std::string::npos,
        "Classic Original locks out set_environment_lighting and set_weather dry_run with -32001");
    bridge.set_original_rules_locked(false);

    // 2. Capture baseline digest and test dry_run:true non-mutation parity across lighting_schedule, env, and fog_derby.
    const std::string base_exp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const std::string sched_dry = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,"
        "\"json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[],"
        "\\\"lighting_schedule\\\":[{\\\"progress_pct\\\":0,\\\"ambient_r\\\":0.9},{\\\"progress_pct\\\":100,\\\"ambient_r\\\":0.5}]}\"}}");
    const std::string env_dry = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_environment_lighting\",\"params\":{\"dry_run\":true,\"ambient_r\":0.4,\"desaturate\":0.2}}");
    const std::string weather_dry = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"fog_derby\",\"intensity\":0.85}}");
    check(sched_dry.find("\"dry_run\":true") != std::string::npos &&
          sched_dry.find("\"keyframes_count\":2") != std::string::npos &&
          env_dry.find("\"dry_run\":true") != std::string::npos &&
          weather_dry.find("\"dry_run\":true") != std::string::npos &&
          weather_dry.find("\"weather\":\"fog_derby\"") != std::string::npos &&
          bridge.drain_commands().empty(),
        "dry_run:true validates 8-keyframe lighting_schedule, environment lighting, and fog_derby without queuing commands");
    const std::string after_dry_exp = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    check(after_dry_exp.substr(after_dry_exp.find("\"fx_scene_digest\"")) ==
              base_exp.substr(base_exp.find("\"fx_scene_digest\"")) &&
          ecs->weather_state().kind == StadiumWeatherKind::clear &&
          ecs->lighting_schedule().count == 0u,
        "dry_run:true preserves ECS weather, lighting_schedule, and fx_scene_digest bit-for-bit");

    // 3. Apply live fog_derby via set_weather RPC.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_weather\",\"params\":{\"weather\":\"fog_derby\",\"intensity\":0.9}}")
              .find("\"weather\":\"fog_derby\"") != std::string::npos,
        "set_weather accepts fog_derby live in Rebirth mode");
    ClassicShaderPreset shader{};
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, nullptr, shader, false),
            "apply_supervisory_command applies fog_derby weather cleanly");
    }
    check(ecs->weather_state().kind == StadiumWeatherKind::fog_derby,
        "ECS enters fog_derby weather state");

    bridge.stop();
}

void test_sprint12_wave_c_universal_dry_run_and_add_pitch_zone_parity() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    SupervisoryBridge bridge(0u, false);
    bridge.set_original_rules_locked(false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());
    check(bridge.start(), "SupervisoryBridge starts for Sprint 12 Wave C universal dry_run checks");

    const std::uint64_t digest_before = ecs->compute_fx_scene_digest();
    const char* dry_calls[14] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_render_layers\",\"params\":{\"dry_run\":true,\"lights\":false,\"custom_shader\":false}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"clear_pitch_zones\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"add_pitch_zone\",\"params\":{\"dry_run\":true,\"id\":\"dz1\",\"min_x\":90,\"max_x\":160,\"min_y\":80,\"max_y\":160,\"archetype\":\"overdrive_aura\",\"priority\":25}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_pitch_zone\",\"params\":{\"dry_run\":true,\"id\":\"dz2\",\"min_x\":100,\"max_x\":150,\"min_y\":90,\"max_y\":150,\"archetype\":\"night_championship\",\"priority\":10}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"clear_point_lights\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"clear_spot_lights\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"spawn_point_light\",\"params\":{\"dry_run\":true,\"x\":128,\"y\":120,\"radius\":60,\"intensity\":1.5}}",
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"trigger_particle_burst\",\"params\":{\"dry_run\":true,\"x\":128,\"y\":120,\"count\":12}}",
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_shader_preset\",\"params\":{\"dry_run\":true,\"preset\":\"crt_scanlines\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"clear_custom_shader\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"trigger_boss_moment\",\"params\":{\"dry_run\":true,\"archetype\":\"overdrive_aura\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"clear_camera_override\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"reset_fx_scene\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"reset_profiler_metrics\",\"params\":{\"dry_run\":true}}"
    };
    for (const char* call : dry_calls) {
        const std::string reply = bridge.process_json_rpc_line(call);
        check(reply.find("\"dry_run\":true") != std::string::npos &&
              reply.find("\"accepted\":false") != std::string::npos,
            "all remaining mutation RPCs accept dry_run:true cleanly");
    }
    check(bridge.drain_commands().empty() &&
          ecs->compute_fx_scene_digest() == digest_before &&
          ecs->render_layers().lights &&
          dispatcher->pitch_zones().count == 0u,
        "universal dry_run:true leaves pending_commands, ECS, pitch_zones, and fx_scene_digest completely unmutated");

    // Invalid dry_run params return -32602; Classic Original returns -32001.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"clear_pitch_zones\",\"params\":{\"dry_run\":true,\"extra\":1}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"set_render_layers\",\"params\":{\"dry_run\":true}}")
              .find("-32602") != std::string::npos,
        "invalid dry_run calls on clear_pitch_zones and set_render_layers reject with -32602");

    bridge.set_original_rules_locked(true);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"add_pitch_zone\",\"params\":{\"dry_run\":true,\"id\":\"dz1\",\"min_x\":90,\"max_x\":160,\"min_y\":80,\"max_y\":160,\"archetype\":\"overdrive_aura\"}}")
              .find("-32001") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"set_render_layers\",\"params\":{\"dry_run\":true,\"lights\":false}}")
              .find("-32001") != std::string::npos,
        "Classic Original locks out add_pitch_zone and set_render_layers dry_run with -32001");

    // Live add_pitch_zone with priority applies into dispatcher in Rebirth mode.
    bridge.set_original_rules_locked(false);
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":19,\"method\":\"add_pitch_zone\",\"params\":{\"id\":\"center_prio\",\"min_x\":100,\"max_x\":150,\"min_y\":90,\"max_y\":150,\"archetype\":\"night_championship\",\"priority\":25}}")
              .find("\"accepted\":true") != std::string::npos,
        "add_pitch_zone live call with priority accepted in Rebirth mode");
    ClassicShaderPreset shader{};
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, nullptr, shader, false, dispatcher.get()),
            "apply_supervisory_command applies add_pitch_zone cleanly");
    }
    check(dispatcher->pitch_zones().count == 1u &&
          dispatcher->pitch_zones().zones[0].priority == 25,
        "dispatcher stores add_pitch_zone entry with priority 25");

    bridge.stop();
}

void test_sprint12_wave_d_all_22_mutation_rpcs_dry_run_matrix() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    ParticleEmitterProfile prof{};
    std::memcpy(prof.id.data(), "wd_emit", 8u);
    ParticleEmitterProfileTable pt{};
    pt.profiles[0] = prof;
    pt.count = 1u;
    ecs->set_particle_emitter_profiles(pt, true);

    SupervisoryBridge bridge(0u, false);
    bridge.set_original_rules_locked(false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());
    check(bridge.start(), "SupervisoryBridge starts for Wave D all-22-RPC dry_run matrix");

    const std::uint64_t digest_before = ecs->compute_fx_scene_digest();
    const char* kAllDryRunMatrix[27] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_environment_lighting\",\"params\":{\"dry_run\":true,\"ambient_r\":0.6}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"spawn_point_light\",\"params\":{\"dry_run\":true,\"x\":128,\"y\":120,\"radius\":48,\"intensity\":1.2}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"clear_point_lights\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"spawn_spot_light\",\"params\":{\"dry_run\":true,\"entity_id\":2001,\"x\":64,\"y\":32,\"direction_rad\":1.2,\"cone_half_angle_rad\":0.4,\"range\":140,\"intensity\":1.3}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_spot_light\",\"params\":{\"dry_run\":true,\"entity_id\":2002,\"x\":192,\"y\":32,\"direction_rad\":2.0,\"cone_half_angle_rad\":0.4,\"range\":140,\"intensity\":1.3}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"clear_spot_lights\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"trigger_weather\",\"params\":{\"dry_run\":true,\"weather\":\"fog_derby\",\"intensity\":0.8}}",
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"set_weather\",\"params\":{\"dry_run\":true,\"weather\":\"night_championship\",\"intensity\":0.9}}",
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"trigger_particle_burst\",\"params\":{\"dry_run\":true,\"x\":128,\"y\":120,\"count\":16}}",
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_shader_preset\",\"params\":{\"dry_run\":true,\"preset\":\"crt_scanlines\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_custom_shader\",\"params\":{\"dry_run\":true,\"source\":\"#version 330 core\\nin vec2 vTexCoord; out vec4 FragColor; uniform sampler2D uTexture; void main(){ FragColor = texture(uTexture, vTexCoord); }\\n\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"clear_custom_shader\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"trigger_boss_moment\",\"params\":{\"dry_run\":true,\"archetype\":\"overdrive_aura\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"set_camera_override\",\"params\":{\"dry_run\":true,\"zoom\":1.2,\"pan_x\":8,\"pan_y\":-8}}",
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"set_camera_director\",\"params\":{\"dry_run\":true,\"camera_zoom\":1.15,\"pan_x\":4,\"pan_y\":4}}",
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"clear_camera_override\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"reset_fx_scene\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"set_render_layers\",\"params\":{\"dry_run\":true,\"preset\":\"lights_only\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":19,\"method\":\"set_shader_uniforms\",\"params\":{\"dry_run\":true,\"bloom_boost\":1.1,\"vignette_strength\":0.4,\"grade_warmth\":0.2}}",
        "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"trigger_emitter\",\"params\":{\"dry_run\":true,\"id\":\"wd_emit\",\"x\":128,\"y\":120}}",
        "{\"jsonrpc\":\"2.0\",\"id\":21,\"method\":\"trigger_particle_emitter\",\"params\":{\"dry_run\":true,\"emitter_id\":\"wd_emit\",\"x\":128,\"y\":120}}",
        "{\"jsonrpc\":\"2.0\",\"id\":22,\"method\":\"set_pitch_zone\",\"params\":{\"dry_run\":true,\"id\":\"z1\",\"min_x\":80,\"max_x\":180,\"min_y\":60,\"max_y\":180,\"archetype\":\"overdrive_aura\",\"priority\":15}}",
        "{\"jsonrpc\":\"2.0\",\"id\":23,\"method\":\"add_pitch_zone\",\"params\":{\"dry_run\":true,\"id\":\"z2\",\"min_x\":90,\"max_x\":170,\"min_y\":70,\"max_y\":170,\"archetype\":\"night_championship\",\"priority\":30}}",
        "{\"jsonrpc\":\"2.0\",\"id\":24,\"method\":\"clear_pitch_zones\",\"params\":{\"dry_run\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":25,\"method\":\"import_fx_scene_json\",\"params\":{\"dry_run\":true,\"json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[]}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":26,\"method\":\"import_fx_scene\",\"params\":{\"dry_run\":true,\"json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[]}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":27,\"method\":\"reset_profiler_metrics\",\"params\":{\"dry_run\":true}}"
    };

    for (const char* req : kAllDryRunMatrix) {
        const std::string rep = bridge.process_json_rpc_line(req);
        check(rep.find("\"dry_run\":true") != std::string::npos &&
              rep.find("\"accepted\":false") != std::string::npos,
            "all 27 mutation RPC method/alias entries support dry_run:true cleanly");
    }
    check(bridge.drain_commands().empty() &&
          ecs->compute_fx_scene_digest() == digest_before &&
          dispatcher->pitch_zones().count == 0u,
        "all 27 dry_run:true calls leave commands, ECS, pitch_zones, and digest unmutated");

    bridge.set_original_rules_locked(true);
    for (const char* req : kAllDryRunMatrix) {
        check(bridge.process_json_rpc_line(req).find("-32001") != std::string::npos,
            "Classic Original locks out every dry_run:true mutation RPC with -32001");
    }

    bridge.stop();
}

void test_sprint13_wave_a_arena_high_water_and_diff_fx_scene_rpc() {
    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(4096u);
    MatchPersistentArena persistent(8192u);
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto dispatcher = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    (void)ecs->apply_weather_effect(StadiumWeatherKind::night_championship, 0.85f, true);
    ShaderUniformTuning tu{};
    tu.bloom_boost = 0.65f;
    tu.vignette_strength = 0.40f;
    tu.grade_warmth = -0.10f;
    ecs->set_shader_tuning(tu, true);

    agy::BossEventRule rule{};
    std::snprintf(rule.id.data(), rule.id.size(), "s13_rule");
    rule.event_kind = SimPresentationEventKind::special_shot_launch;
    rule.archetype = agy::BossMomentArchetype::overdrive_aura;
    rule.cooldown_frames = 30u;
    check(dispatcher->add_rule(rule), "dispatcher adds initial rule");

    ParticleEmitterProfile pf{};
    std::snprintf(pf.id.data(), pf.id.size(), "s13_em");
    pf.emit_rate = 18.0f;
    ParticleEmitterProfileTable ptable{};
    ptable.profiles[0] = pf;
    ptable.count = 1u;
    ecs->set_particle_emitter_profiles(ptable, true);
    dispatcher->set_emitter_profiles(ptable);

    agy::PitchTriggerZone pz{};
    std::snprintf(pz.id.data(), pz.id.size(), "s13_zone");
    pz.min_x = 180u;
    pz.max_x = 240u;
    pz.min_y = 60u;
    pz.max_y = 180u;
    pz.archetype = agy::BossMomentArchetype::floodlight_surge;
    check(dispatcher->upsert_pitch_zone(pz), "dispatcher adds initial pitch zone");

    scratch.begin_frame();
    check(scratch.allocate(1024u, 64u) != nullptr, "scratch allocates 1024 bytes");
    scratch.end_frame();
    check(persistent.allocate(256u, 64u) != nullptr, "persistent allocates 256 bytes");

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(dispatcher.get());

    bridge.update_telemetry(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, false));

    const std::string tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel.find("\"scratch_high_water_pct\":25.0") != std::string::npos &&
          tel.find("\"match_arena_peak_bytes\":") != std::string::npos,
        "get_telemetry exposes deterministic scratch_high_water_pct and match_arena_peak_bytes");

    const std::string exp_rep = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const ClassicJsonParseResult exp_parsed = parse_classic_json(exp_rep);
    const ClassicJsonValue* exp_res = exp_parsed.ok ? exp_parsed.root.find("result") : nullptr;
    const ClassicJsonValue* exp_json = (exp_res != nullptr) ? exp_res->find("json") : nullptr;
    const ClassicJsonValue* exp_dig = (exp_res != nullptr) ? exp_res->find("fx_scene_digest") : nullptr;
    check(exp_parsed.ok && exp_json != nullptr && exp_dig != nullptr,
        "export_fx_scene_json returns valid JSON + digest");

    const std::string live_digest_before = exp_dig->string_value;
    const std::size_t pre_point_lights = ecs->point_lights().size();
    const std::size_t pre_spot_lights = ecs->spot_lights().size();

    // Escape exported json via a compact helper string construction:
    auto make_diff_req = [](int id, const std::string& raw_scene_json) -> std::string {
        std::string esc = "\"";
        for (const char c : raw_scene_json) {
            if (c == '"') {
                esc += "\\\"";
            } else if (c == '\\') {
                esc += "\\\\";
            } else if (c == '\n') {
                esc += "\\n";
            } else {
                esc.push_back(c);
            }
        }
        esc.push_back('"');
        return "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(id) +
            ",\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc + "}}";
    };

    const std::string same_rep = bridge.process_json_rpc_line(
        make_diff_req(3, exp_json->string_value));
    const ClassicJsonParseResult same_parsed = parse_classic_json(same_rep);
    const ClassicJsonValue* same_res = same_parsed.ok ? same_parsed.root.find("result") : nullptr;
    check(same_parsed.ok && same_res != nullptr &&
          same_res->find("digest_match")->bool_value == true &&
          same_res->find("live_digest")->string_value == live_digest_before &&
          same_res->find("candidate_digest")->string_value == live_digest_before &&
          !same_res->find("rules_changed")->bool_value &&
          !same_res->find("emitters_changed")->bool_value &&
          !same_res->find("zones_changed")->bool_value &&
          !same_res->find("weather_changed")->bool_value &&
          !same_res->find("shader_changed")->bool_value &&
          !same_res->find("uniforms_changed")->bool_value &&
          !same_res->find("lights_changed")->bool_value &&
          !same_res->find("camera_changed")->bool_value &&
          !same_res->find("render_layers_changed")->bool_value,
        "diff_fx_scene reports exact match when candidate equals exported live scene");

    // Candidate changing all tracked scene dimensions reports every delta without mutating live ECS/dispatcher!
    const std::string cand_scene =
        "{\"schema_version\":1,"
        "\"rules\":[{\"id\":\"r_alt\",\"event_kind\":\"goal_scored\",\"archetype\":\"keeper_iron_wall\",\"cooldown_frames\":10,\"enabled\":true}],"
        "\"particle_emitters\":[{\"id\":\"em_alt\",\"emit_rate\":40.0,\"burst_count\":12,\"speed_min\":10.0,\"speed_max\":30.0,\"gravity\":0.0,\"lifetime_frames\":30,\"size_px\":2.0,\"additive\":true}],"
        "\"pitch_zones\":[{\"id\":\"z_alt\",\"min_x\":10,\"max_x\":50,\"min_y\":10,\"max_y\":50,\"archetype\":\"stadium_snow\",\"enabled\":true}],"
        "\"weather\":{\"kind\":\"fog_derby\",\"intensity\":0.9},"
        "\"shader_uniforms\":{\"bloom_boost\":1.4,\"vignette_strength\":0.2,\"grade_warmth\":0.3},"
        "\"render_layers\":{\"preset\":\"lights_only\"},"
        "\"camera_director\":{\"active\":true,\"zoom\":1.2,\"pan_x\":6.0,\"pan_y\":-3.0},"
        "\"lights\":[{\"entity_id\":9001,\"kind\":\"spot\",\"x\":120.0,\"y\":110.0,\"intensity\":1.5,\"range\":72.0,\"active\":true}],"
        "\"custom_shader\":{\"active\":true,\"source\":\"#version 330 core\\nin vec2 vTexCoord; out vec4 FragColor;\\nuniform sampler2D uTexture;\\nvoid main() { FragColor = texture(uTexture, vTexCoord); }\"}}";
    const std::string delta_rep = bridge.process_json_rpc_line(make_diff_req(4, cand_scene));
    const ClassicJsonParseResult delta_parsed = parse_classic_json(delta_rep);
    const ClassicJsonValue* dr = delta_parsed.ok ? delta_parsed.root.find("result") : nullptr;
    check(delta_parsed.ok && dr != nullptr &&
          !dr->find("digest_match")->bool_value &&
          dr->find("live_digest")->string_value == live_digest_before &&
          dr->find("candidate_digest")->string_value != live_digest_before &&
          dr->find("rules_changed")->bool_value &&
          dr->find("emitters_changed")->bool_value &&
          dr->find("zones_changed")->bool_value &&
          dr->find("weather_changed")->bool_value &&
          dr->find("shader_changed")->bool_value &&
          dr->find("uniforms_changed")->bool_value &&
          dr->find("lights_changed")->bool_value &&
          dr->find("camera_changed")->bool_value &&
          dr->find("render_layers_changed")->bool_value,
        "diff_fx_scene accurately flags all changed subsystems and computes candidate_digest");

    // Verify 0 mutations occurred on live ECS/dispatcher/commands.
    check(bridge.drain_commands().empty() &&
          ecs->weather_state().kind == StadiumWeatherKind::night_championship &&
          ecs->point_lights().size() == pre_point_lights &&
          ecs->spot_lights().size() == pre_spot_lights &&
          !ecs->has_camera_override() &&
          dispatcher->rule_count() == 1u &&
          dispatcher->pitch_zones().count == 1u,
        "diff_fx_scene performs strictly zero mutations on live ECS, dispatcher, or pending commands");

    // Validation failures (-32602): malformed JSON, bad GLSL sandbox, unknown params, conflicting keys.
    check(bridge.process_json_rpc_line(make_diff_req(5, "{bad")).find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(make_diff_req(6,
              "{\"schema_version\":1,\"rules\":[],\"custom_shader\":{\"active\":true,\"source\":\"#version 330 core\\nvoid main() { while (true) {} }\"}}"))
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":\"{}\",\"extra\":1}}")
              .find("-32602") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":\"{}\",\"json\":\"{}\"}}")
              .find("-32602") != std::string::npos,
        "diff_fx_scene rejects malformed JSON, unsafe shaders, unknown params, and dual keys with -32602");

    // Classic Original mode keeps diff_fx_scene allowed read-only vs Classic baseline.
    bridge.set_original_rules_locked(true);
    const std::string orig_base = bridge.process_json_rpc_line(
        make_diff_req(9, "{\"schema_version\":1,\"rules\":[]}"));
    const ClassicJsonParseResult ob_parsed = parse_classic_json(orig_base);
    const ClassicJsonValue* ob_res = ob_parsed.ok ? ob_parsed.root.find("result") : nullptr;
    check(ob_parsed.ok && ob_res != nullptr &&
          ob_res->find("original_rules_locked")->bool_value == true &&
          ob_res->find("digest_match")->bool_value == true &&
          !ob_res->find("rules_changed")->bool_value,
        "diff_fx_scene stays allowed read-only in Classic Original mode and matches Classic baseline");

    const std::string orig_cand = bridge.process_json_rpc_line(make_diff_req(10, cand_scene));
    const ClassicJsonParseResult oc_parsed = parse_classic_json(orig_cand);
    const ClassicJsonValue* oc_res = oc_parsed.ok ? oc_parsed.root.find("result") : nullptr;
    check(oc_parsed.ok && oc_res != nullptr &&
          oc_res->find("original_rules_locked")->bool_value == true &&
          !oc_res->find("digest_match")->bool_value &&
          oc_res->find("rules_changed")->bool_value &&
          oc_res->find("weather_changed")->bool_value &&
          oc_res->find("shader_changed")->bool_value,
        "diff_fx_scene diffs Rebirth candidate cleanly against Classic Original baseline");

    bridge.stop();
}

void test_sprint13_wave_b_rule_preemption_telemetry_exposure() {
    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch;
    MatchPersistentArena persistent;
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    const std::string pack =
        "{"
        "\"schema_version\":1,"
        "\"pitch_zones\":["
        "{\"id\":\"pz_lo\",\"min_x\":100,\"max_x\":200,\"min_y\":80,\"max_y\":160,\"archetype\":\"floodlight_surge\",\"priority\":5,\"cooldown_frames\":5},"
        "{\"id\":\"pz_hi\",\"min_x\":110,\"max_x\":190,\"min_y\":90,\"max_y\":150,\"archetype\":\"overdrive_aura\",\"priority\":35,\"cooldown_frames\":5}"
        "],"
        "\"rules\":["
        "{\"id\":\"r_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"priority\":10,\"cooldown_frames\":4},"
        "{\"id\":\"r_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"priority\":45,\"cooldown_frames\":4,\"once_per_half\":true}"
        "]"
        "}";
    std::string err;
    check(agy::parse_boss_event_rules_json(pack, *disp, err), "Sprint 13 B bridge test pack parsed");

    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.actor_id = 10u;
    ev.intensity = 1.2f;
    check(disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true) == 2u &&
          disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true) == 0u &&
          disp->evaluate_pitch_zones(140u, 120u, 10u, *ecs, kBallEntityId, true) == 2u,
        "dispatcher executes preemptions and cooldown suppression prior to telemetry read");

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    const agy::BossScriptHooksTelemetry sh_snap = disp->telemetry();
    bridge.update_telemetry(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, false,
        nullptr, nullptr, nullptr, nullptr, &sh_snap));

    auto verify_hooks = [](const ClassicJsonValue* sh) -> bool {
        if (sh == nullptr) {
            return false;
        }
        const ClassicJsonValue* rfc = sh->find("rule_fire_count");
        const ClassicJsonValue* scc = sh->find("suppressed_cooldown_count");
        const ClassicJsonValue* ppc = sh->find("priority_preempt_count");
        const ClassicJsonValue* lrid = sh->find("last_fired_rule_id");
        const ClassicJsonValue* lrp = sh->find("last_fired_rule_priority");
        const ClassicJsonValue* lzp = sh->find("last_triggered_zone_priority");
        return rfc != nullptr && rfc->int_value == 2 &&
               scc != nullptr && scc->int_value == 2 &&
               ppc != nullptr && ppc->int_value == 2 &&
               lrid != nullptr && lrid->string_value == "r_hi" &&
               lrp != nullptr && lrp->int_value == 45 &&
               lzp != nullptr && lzp->int_value == 35;
    };

    const std::string tel = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}");
    const ClassicJsonParseResult p_tel = parse_classic_json(tel);
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    check(verify_hooks(r_tel != nullptr ? r_tel->find("rule_diagnostics") : nullptr),
        "get_telemetry rule_diagnostics reports rule_fire_count=2, suppressed_cooldown_count=2, priority_preempt_count=2, and priorities");

    const std::string ecs_sum = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const ClassicJsonParseResult p_ecs = parse_classic_json(ecs_sum);
    const ClassicJsonValue* r_ecs = p_ecs.ok ? p_ecs.root.find("result") : nullptr;
    check(verify_hooks(r_ecs != nullptr ? r_ecs->find("rule_diagnostics") : nullptr),
        "get_ecs_entity_summary exposes deterministic rule_diagnostics rule execution and preemption counters");

    const std::string tr = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_event_trace\",\"params\":{}}");
    const ClassicJsonParseResult p_tr = parse_classic_json(tr);
    const ClassicJsonValue* r_tr = p_tr.ok ? p_tr.root.find("result") : nullptr;
    const ClassicJsonValue* diag = r_tr != nullptr ? r_tr->find("rule_diagnostics") : nullptr;
    check(diag != nullptr &&
          diag->find("suppressed_cooldown_count")->int_value == 2 &&
          diag->find("priority_preempt_count")->int_value == 2 &&
          diag->find("last_fired_rule_priority")->int_value == 45,
        "get_event_trace rule_diagnostics exposes cooldown suppression and preemption counters cleanly");

    // Classic Original mode zeroes Rebirth rule_diagnostics counters strictly in both endpoints.
    bridge.set_original_rules_locked(true);
    const std::string ecs_orig = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const ClassicJsonParseResult p_eo = parse_classic_json(ecs_orig);
    const ClassicJsonValue* sh_eo =
        (p_eo.ok && p_eo.root.find("result") != nullptr)
            ? p_eo.root.find("result")->find("rule_diagnostics")
            : nullptr;
    check(sh_eo != nullptr &&
          sh_eo->find("rule_fire_count")->int_value == 0 &&
          sh_eo->find("suppressed_cooldown_count")->int_value == 0 &&
          sh_eo->find("priority_preempt_count")->int_value == 0 &&
          sh_eo->find("last_fired_rule_id")->string_value == "none",
        "Classic Original zeroes get_ecs_entity_summary rule_diagnostics counters strictly");

    bridge.stop();
}

void test_sprint13_wave_c_stage_cache_and_hot_reload_telemetry_exposure() {
    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch;
    MatchPersistentArena persistent(256u * 1024u);
    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{static_cast<std::uint8_t>(s + 1u)};
    }
    content->data->classic_fixtures = catalog;
    check(persistent.build_stage_slice_cache(*content) != nullptr &&
          persistent.find_stage_slice(4u) != nullptr &&
          persistent.find_stage_slice(12u) != nullptr &&
          persistent.find_stage_slice(99u) == nullptr,
        "persistent arena records 2 hits, 1 miss, and 2 stage switches");

    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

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
    check(!showcase_path.empty(), "examples/rebirth_showcase_kit found for Wave C bridge test");
    HotReloadWatcher watcher;
    std::string err;
    check(watcher.attach(showcase_path, err, 0u, false) && err.empty(),
        "HotReloadWatcher attaches showcase kit");
    (void)watcher.poll(500u, true, false); // 1 poll + 1 forced reload

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_hot_reload_watcher(&watcher);
    bridge.set_match_persistent_arena(&persistent);

    const HotReloadStatus hst = watcher.status();
    SupervisoryHotReloadStatus sh_hr{};
    sh_hr.attached = hst.attached;
    sh_hr.pack_id = hst.pack_id;
    sh_hr.generation = hst.generation;
    sh_hr.rollback_count = hst.rollback_count;
    sh_hr.dry_run_passed_count = hst.dry_run_passed_count;
    sh_hr.dry_run_rejected_count = hst.dry_run_rejected_count;
    sh_hr.poll_count = hst.poll_count;
    sh_hr.reload_count = hst.reload_count;
    sh_hr.last_error = hst.last_error;
    bridge.update_telemetry(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, false,
        nullptr, &sh_hr));

    auto verify_wavec = [](const ClassicJsonValue* res) -> bool {
        if (res == nullptr) {
            return false;
        }
        const ClassicJsonValue* sc = res->find("stage_cache");
        const ClassicJsonValue* hr = res->find("hot_reload");
        if (sc == nullptr || hr == nullptr) {
            return false;
        }
        return sc->find("populated_stage_count")->int_value == static_cast<int>(kMatchStageSliceCount) &&
               sc->find("cache_hits")->int_value == 2 &&
               sc->find("cache_misses")->int_value == 1 &&
               sc->find("stage_switches")->int_value == 2 &&
               sc->find("has_active_stage")->bool_value == true &&
               sc->find("active_stage_id")->int_value == 12 &&
               hr->find("attached")->bool_value == true &&
               hr->find("poll_count")->int_value == 1 &&
               hr->find("reload_count")->int_value == 1;
    };

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}"));
    check(verify_wavec(p_tel.ok ? p_tel.root.find("result") : nullptr),
        "get_telemetry exposes stage_cache and hot_reload poll/reload diagnostics accurately");

    const ClassicJsonParseResult p_ecs = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(verify_wavec(p_ecs.ok ? p_ecs.root.find("result") : nullptr),
        "get_ecs_entity_summary exposes stage_cache and hot_reload poll/reload diagnostics accurately");

    // Classic Original mode keeps read-only stage_cache and hot_reload introspection safe and non-mutating.
    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_orig = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(verify_wavec(p_orig.ok ? p_orig.root.find("result") : nullptr) &&
          p_orig.root.find("result")->find("original_rules_locked")->bool_value == true,
        "get_ecs_entity_summary preserves safe read-only stage_cache and hot_reload diagnostics in Classic Original mode");

    bridge.stop();
}

void test_sprint13_wave_d_combined_telemetry_and_diff_symmetry() {
    auto state = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(4096u);
    MatchPersistentArena persistent(256u * 1024u);
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{static_cast<std::uint8_t>(s + 1u)};
    }
    content->data->classic_fixtures = catalog;
    check(persistent.build_stage_slice_cache(*content) != nullptr &&
          persistent.find_stage_slice(20u) != nullptr &&
          persistent.find_stage_slice(99u) == nullptr,
        "Wave D bridge test records stage_cache hits/misses cleanly");

    scratch.begin_frame();
    check(scratch.allocate(2048u, 64u) != nullptr, "Wave D scratch allocates 2048 bytes (50%)");
    scratch.end_frame();

    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"weather\":{\"kind\":\"fog_derby\",\"intensity\":0.9},"
        "\"shader_uniforms\":{\"bloom_boost\":1.1,\"vignette_strength\":0.45,\"grade_warmth\":-0.15},"
        "\"rules\":["
        "{\"id\":\"wd_lo\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"priority\":5,\"cooldown_frames\":4},"
        "{\"id\":\"wd_hi\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"keeper_iron_wall\",\"priority\":45,\"once_per_half\":true}"
        "]"
        "}";
    std::string err;
    check(agy::parse_boss_event_rules_json(pack_json, *disp, err),
        "Wave D parses combined fog_derby + prioritized rule pack cleanly");
    (void)ecs->apply_weather_effect(StadiumWeatherKind::fog_derby, 0.9f, true);
    ecs->set_shader_tuning(ShaderUniformTuning{1.1f, 0.45f, -0.15f}, true);

    SimPresentationEvent ev{};
    ev.kind = SimPresentationEventKind::special_shot_launch;
    ev.actor_id = 10u;
    ev.intensity = 1.25f;
    check(disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true) == 2u &&
          disp->evaluate_events(&ev, 1u, 0u, *ecs, kBallEntityId, true) == 0u,
        "Wave D exercises preemption and cooldown suppression before telemetry snapshot");

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_match_persistent_arena(&persistent);
    const agy::BossScriptHooksTelemetry sh_snap = disp->telemetry();
    bridge.update_telemetry(make_supervisory_telemetry_snapshot(
        *state, scratch, persistent, *ecs, backend.get(), shader, 60.0, false,
        nullptr, nullptr, nullptr, nullptr, &sh_snap));

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    const ClassicJsonValue* r_sum = p_sum.ok ? p_sum.root.find("result") : nullptr;
    check(r_tel != nullptr && r_sum != nullptr &&
          r_tel->find("arena_telemetry")->find("scratch_high_water_pct")->number_value >= 49.9 &&
          r_tel->find("arena_telemetry")->find("match_arena_peak_bytes")->int_value > 0 &&
          r_tel->find("rule_diagnostics")->find("priority_preempt_count")->int_value == 1 &&
          r_tel->find("rule_diagnostics")->find("suppressed_cooldown_count")->int_value == 2 &&
          r_sum->find("rule_diagnostics")->find("priority_preempt_count")->int_value == 1 &&
          r_tel->find("stage_cache")->find("active_stage_id")->int_value == 20 &&
          r_sum->find("stage_cache")->find("active_stage_id")->int_value == 20,
        "Wave D get_telemetry and get_ecs_entity_summary report identical high-water, rule_diagnostics, and stage_cache state");

    const std::string exp_rep = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const ClassicJsonParseResult p_exp = parse_classic_json(exp_rep);
    const ClassicJsonValue* exp_json =
        (p_exp.ok && p_exp.root.find("result") != nullptr)
            ? p_exp.root.find("result")->find("json")
            : nullptr;
    check(exp_json != nullptr, "Wave D export_fx_scene_json valid");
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
        const ClassicJsonParseResult p_diff = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
            esc + "}}"));
        check(p_diff.ok &&
              p_diff.root.find("result") != nullptr &&
              p_diff.root.find("result")->find("digest_match")->bool_value == true,
            "Wave D diff_fx_scene verifies zero-delta match against live fog_derby + rule pack scene");
    }

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "Wave D reset_profiler_metrics succeeds");
    const ClassicJsonParseResult p_post = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"get_telemetry\",\"params\":{}}"));
    check(p_post.ok &&
          p_post.root.find("result")->find("arena_telemetry")->find("scratch_high_water_pct")->number_value == 0.0,
        "Wave D reset_profiler_metrics zeroes scratch_high_water_pct cleanly");

    bridge.stop();
}

void test_sprint14_wave_a_shader_morph_rpc_bounds_and_telemetry() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(256, 240, ClassicPixelFormat::rgba8888),
        "Wave A bridge test software backend initializes");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(0u, true);
    bridge.set_presentation_ecs(ecs.get());

    // 1. Original lockout (-32001) for morphing + neutral shader_morph/ambient_rig telemetry.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.2,\"morph_frames\":30}}")
              .find("-32001") != std::string::npos,
        "Wave A set_shader_uniforms with morph_frames locks out cleanly with -32001 in Original mode");
    {
        const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_telemetry\",\"params\":{}}"));
        const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
        const ClassicJsonValue* rt = p_tel.ok ? p_tel.root.find("result") : nullptr;
        const ClassicJsonValue* rs = p_sum.ok ? p_sum.root.find("result") : nullptr;
        const ClassicJsonValue* tm = (rt != nullptr) ? rt->find("shader_morph") : nullptr;
        const ClassicJsonValue* sm = (rs != nullptr) ? rs->find("shader_morph") : nullptr;
        const ClassicJsonValue* ar = (rs != nullptr) ? rs->find("ambient_rig") : nullptr;
        check(tm != nullptr && tm->find("active") != nullptr && !tm->find("active")->bool_value &&
              tm->find("total_frames") != nullptr && tm->find("total_frames")->int_value == 0 &&
              sm != nullptr && sm->find("remaining_frames") != nullptr && sm->find("remaining_frames")->int_value == 0 &&
              ar != nullptr && ar->find("id") != nullptr && ar->find("id")->string_value == "daylight",
            "Wave A Original mode exposes neutral shader_morph and daylight ambient_rig read-only");
    }

    // 2. Rebirth validation: bad morph_frames, bad dry_run, morph_frames-only -> -32602, dry_run non-mutating.
    bridge.set_original_rules_locked(false);
    const char* bad_morph[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.0,\"morph_frames\":-1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.0,\"morph_frames\":301}}",
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.0,\"morph_frames\":12.5}}",
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.0,\"morph_frames\":\"12\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.0,\"morph_frames\":true}}",
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"set_shader_uniforms\",\"params\":{\"morph_frames\":30}}",
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"set_shader_uniforms\",\"params\":{\"dry_run\":\"yes\",\"bloom_boost\":1.0,\"morph_frames\":30}}"
    };
    for (const char* req : bad_morph) {
        check(bridge.process_json_rpc_line(req).find("-32602") != std::string::npos,
            "Wave A invalid set_shader_uniforms morph_frames/dry_run rejects atomically with -32602");
    }
    check(bridge.drain_commands().empty() && !ecs->shader_morph().active,
        "rejected morph_frames requests enqueue no commands");

    const std::string dry_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"set_shader_uniforms\",\"params\":{\"dry_run\":true,\"bloom_boost\":1.5,\"vignette_strength\":0.6,\"grade_warmth\":-0.2,\"morph_frames\":20}}");
    check(dry_ok.find("\"dry_run\":true") != std::string::npos &&
          dry_ok.find("\"morph_frames\":20") != std::string::npos &&
          bridge.drain_commands().empty() &&
          !ecs->shader_morph().active,
        "Wave A set_shader_uniforms dry_run validates morph_frames without mutating ECS");

    // 3. Live 20-frame morph + weather crossfade ambient_rig + telemetry mid-morph & settle + reset.
    const std::string live_ok = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.5,\"vignette_strength\":0.6,\"grade_warmth\":-0.2,\"morph_frames\":20}}");
    check(live_ok.find("\"accepted\":true") != std::string::npos &&
          live_ok.find("\"morph_frames\":20") != std::string::npos,
        "Wave A live set_shader_uniforms accepts morph_frames=20");
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":19,\"method\":\"trigger_weather\",\"params\":{\"weather\":\"dusk_sunset\",\"intensity\":1.0}}")
              .find("\"accepted\":true") != std::string::npos,
        "Wave A trigger_weather dusk_sunset accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false),
            "apply_supervisory_command executes morph + weather");
    }

    for (int f = 0; f < 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    {
        const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"get_telemetry\",\"params\":{}}"));
        const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":21,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
        const ClassicJsonValue* rt = p_tel.ok ? p_tel.root.find("result") : nullptr;
        const ClassicJsonValue* rs = p_sum.ok ? p_sum.root.find("result") : nullptr;
        const ClassicJsonValue* tm = (rt != nullptr) ? rt->find("shader_morph") : nullptr;
        const ClassicJsonValue* sm = (rs != nullptr) ? rs->find("shader_morph") : nullptr;
        check(tm != nullptr && sm != nullptr &&
              tm->find("active") != nullptr && tm->find("active")->bool_value &&
              tm->find("remaining_frames") != nullptr && tm->find("remaining_frames")->int_value == 10 &&
              tm->find("total_frames") != nullptr && tm->find("total_frames")->int_value == 20 &&
              tm->find("progress_pct") != nullptr && std::abs(tm->find("progress_pct")->number_value - 50.0) < 0.1 &&
              sm->find("remaining_frames") != nullptr && sm->find("remaining_frames")->int_value == 10,
            "Wave A get_telemetry and get_ecs_entity_summary report live 50% shader_morph progress");
    }

    for (int f = 0; f < 25; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    {
        const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":22,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
        const ClassicJsonValue* rs = p_sum.ok ? p_sum.root.find("result") : nullptr;
        const ClassicJsonValue* sm = (rs != nullptr) ? rs->find("shader_morph") : nullptr;
        const ClassicJsonValue* ar = (rs != nullptr) ? rs->find("ambient_rig") : nullptr;
        check(sm != nullptr && ar != nullptr &&
              sm->find("active") != nullptr && !sm->find("active")->bool_value &&
              sm->find("remaining_frames") != nullptr && sm->find("remaining_frames")->int_value == 0 &&
              sm->find("progress_pct") != nullptr && std::abs(sm->find("progress_pct")->number_value - 100.0) < 0.1 &&
              ar->find("id") != nullptr && ar->find("id")->string_value == "sunset_amber",
            "Wave A post-settle summary exposes 100% completed shader_morph and sunset_amber ambient_rig");
    }

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":23,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "Wave A reset_fx_scene succeeds");
    for (const auto& cmd : bridge.drain_commands()) {
        (void)apply_supervisory_command(cmd, *ecs, backend.get(), shader, false);
    }
    check(!ecs->shader_morph().active &&
          ecs->shader_morph_summary().total_frames == 0u &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::daylight,
        "Wave A reset_fx_scene restores neutral shader_morph and daylight ambient_rig");

    bridge.stop();
}

void test_sprint14_wave_b_env_rig_rpc_diff_and_roundtrip() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(256, 240, ClassicPixelFormat::rgba8888),
        "Wave B bridge test software backend initializes");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(0u, true);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());

    // 1. Original lockout (-32001) on set_environment_lighting with ambient_rig + morph_frames.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_rig\":\"floodlight_night\",\"morph_frames\":20}}")
              .find("-32001") != std::string::npos,
        "Wave B set_environment_lighting locks out with -32001 in Original mode");

    // 2. Rebirth -32602 validation + dry_run atomic invariance.
    bridge.set_original_rules_locked(false);
    const std::uint64_t base_dig = ecs->compute_fx_scene_digest();
    const char* bad_env[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_rig\":\"bad_rig\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_rig\":\"daylight\",\"morph_frames\":-1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_rig\":\"daylight\",\"morph_frames\":301}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_rig\":\"daylight\",\"morph_frames\":1.5}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_environment_lighting\",\"params\":{\"dry_run\":\"yes\",\"ambient_rig\":\"daylight\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_rig\":\"daylight\",\"unknown_param\":1}}"
    };
    for (const char* req : bad_env) {
        check(bridge.process_json_rpc_line(req).find("-32602") != std::string::npos,
            "Wave B invalid set_environment_lighting rejects atomically with -32602");
    }
    const std::string dry_rep = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"set_environment_lighting\",\"params\":{\"dry_run\":true,\"ambient_rig\":\"sunset_amber\",\"morph_frames\":20}}");
    check(dry_rep.find("\"dry_run\":true") != std::string::npos &&
          dry_rep.find("\"ambient_rig\":\"sunset_amber\"") != std::string::npos &&
          dry_rep.find("\"morph_frames\":20") != std::string::npos &&
          bridge.drain_commands().empty() &&
          ecs->compute_fx_scene_digest() == base_dig,
        "Wave B set_environment_lighting dry_run leaves ECS and digest unchanged");

    // 3. Apply ambient_rig + shader_uniforms 20-frame morphs -> mid-morph diff -> settle -> export -> diff -> reset -> import round-trip.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_environment_lighting\",\"params\":{\"ambient_rig\":\"floodlight_night\",\"morph_frames\":20}}")
              .find("\"accepted\":true") != std::string::npos &&
          bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_shader_uniforms\",\"params\":{\"bloom_boost\":1.25,\"vignette_strength\":0.55,\"grade_warmth\":-0.25,\"morph_frames\":20}}")
              .find("\"accepted\":true") != std::string::npos,
        "Wave B live ambient_rig and shader_uniforms morphs accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "apply_supervisory_command applies Wave B lighting + shader morph");
    }
    for (int f = 0; f < 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }

    // Mid-morph diff against settled candidate scene detects shader_morph_changed & ambient_rig_changed!
    {
        const std::string cand_scene =
            "{\"schema_version\":1,\"rules\":[],\"ambient_rig\":\"floodlight_night\",\"shader_uniforms\":{\"bloom_boost\":1.25,\"vignette_strength\":0.55,\"grade_warmth\":-0.25}}";
        const ClassicJsonParseResult p_mid = parse_classic_json(bridge.process_json_rpc_line(
            "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
            escape_rpc_string(cand_scene) + "}}"));
        const ClassicJsonValue* rm = p_mid.ok ? p_mid.root.find("result") : nullptr;
        const ClassicJsonValue* smc = (rm != nullptr) ? rm->find("shader_morph_changed") : nullptr;
        const ClassicJsonValue* arc = (rm != nullptr) ? rm->find("ambient_rig_changed") : nullptr;
        check(smc != nullptr && smc->bool_value &&
              arc != nullptr && arc->bool_value,
            "Wave B diff_fx_scene detects active shader_morph_changed and mid-morph ambient_rig_changed");
    }

    for (int f = 0; f < 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->shader_morph().active &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::floodlight_night,
        "Wave B 20-frame morphs settle deterministically onto floodlight_night and target uniforms");

    const std::string exp_rep = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    const ClassicJsonParseResult p_exp = parse_classic_json(exp_rep);
    const ClassicJsonValue* re = p_exp.ok ? p_exp.root.find("result") : nullptr;
    const ClassicJsonValue* exp_rig = (re != nullptr) ? re->find("ambient_rig") : nullptr;
    const ClassicJsonValue* exp_rig_id = (exp_rig != nullptr) ? exp_rig->find("id") : nullptr;
    const ClassicJsonValue* exp_morph = (re != nullptr) ? re->find("shader_morph") : nullptr;
    const ClassicJsonValue* exp_morph_prog = (exp_morph != nullptr) ? exp_morph->find("progress_pct") : nullptr;
    const ClassicJsonValue* exp_json = (re != nullptr) ? re->find("json") : nullptr;
    check(exp_rig_id != nullptr && exp_rig_id->string_value == "floodlight_night" &&
          exp_morph_prog != nullptr && std::abs(exp_morph_prog->number_value - 100.0) < 0.1 &&
          exp_json != nullptr && exp_json->type == ClassicJsonType::string,
        "Wave B export_fx_scene_json exposes top-level ambient_rig and shader_morph alongside serialized json");

    const std::string exp_json_str = (exp_json != nullptr) ? exp_json->string_value : std::string{};
    const ClassicJsonParseResult p_diff_eq = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(exp_json_str) + "}}"));
    const ClassicJsonValue* rd = p_diff_eq.ok ? p_diff_eq.root.find("result") : nullptr;
    const ClassicJsonValue* dm = (rd != nullptr) ? rd->find("digest_match") : nullptr;
    const ClassicJsonValue* arc_eq = (rd != nullptr) ? rd->find("ambient_rig_changed") : nullptr;
    const ClassicJsonValue* smc_eq = (rd != nullptr) ? rd->find("shader_morph_changed") : nullptr;
    check(dm != nullptr && dm->bool_value &&
          arc_eq != nullptr && !arc_eq->bool_value &&
          smc_eq != nullptr && !smc_eq->bool_value,
        "Wave B export -> diff_fx_scene round-trip reports digest_match=true and zero ambient_rig/shader_morph diffs");

    const std::uint64_t settled_dig = ecs->compute_fx_scene_digest();
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "Wave B reset_fx_scene succeeds");
    for (const auto& cmd : bridge.drain_commands()) {
        (void)apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get());
    }
    check(ecs->compute_fx_scene_digest() == base_dig &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::daylight,
        "Wave B reset_fx_scene restores daylight baseline digest");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
              escape_rpc_string(exp_json_str) + "}}")
              .find("\"accepted\":true") != std::string::npos,
        "Wave B import_fx_scene_json accepts exported scene cleanly");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "apply_supervisory_command restores exported ambient_rig and shader_uniforms");
    }
    check(ecs->compute_fx_scene_digest() == settled_dig &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::floodlight_night &&
          std::abs(ecs->shader_tuning().bloom_boost - 1.25f) < 1e-4f,
        "Wave B import_fx_scene_json restores exact digest, ambient_rig, and shader_uniforms");

    bridge.stop();
}

void test_sprint14_wave_c_zone_rig_morph_rpc_and_diff() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(256, 240, ClassicPixelFormat::rgba8888),
        "Wave C bridge backend initializes");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(0u, true);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());

    // 1. Original lockout & -32602 validation on set_pitch_zone with ambient_rig/morph_frames/shader_uniforms.
    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"pz1\",\"min_x\":150,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"overdrive_aura\",\"ambient_rig\":\"floodlight_night\",\"morph_frames\":16}}")
              .find("-32001") != std::string::npos,
        "Wave C set_pitch_zone with ambient_rig locks out with -32001 in Original mode");

    bridge.set_original_rules_locked(false);
    const char* bad_pz[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"pz1\",\"min_x\":150,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"overdrive_aura\",\"ambient_rig\":\"bad_rig\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"pz1\",\"min_x\":150,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"overdrive_aura\",\"morph_frames\":301}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"pz1\",\"min_x\":150,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"overdrive_aura\",\"shader_uniforms\":{\"bloom_boost\":9.0}}}"
    };
    for (const char* bad : bad_pz) {
        check(bridge.process_json_rpc_line(bad).find("-32602") != std::string::npos,
            "Wave C invalid set_pitch_zone ambient_rig/morph_frames/shader_uniforms rejects with -32602");
    }

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_pitch_zone\",\"params\":{\"dry_run\":true,\"id\":\"pz1\",\"min_x\":150,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"overdrive_aura\",\"ambient_rig\":\"sunset_amber\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":1.2}}}")
              .find("\"dry_run\":true") != std::string::npos &&
          bridge.drain_commands().empty() &&
          disp->pitch_zones().count == 0u,
        "Wave C set_pitch_zone dry_run leaves pitch_zones unmutated");

    check(bridge.process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"pz1\",\"min_x\":150,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"overdrive_aura\",\"ambient_rig\":\"sunset_amber\",\"morph_frames\":16,\"shader_uniforms\":{\"bloom_boost\":1.2}}}")
              .find("\"accepted\":true") != std::string::npos,
        "Wave C live set_pitch_zone accepts ambient_rig/morph_frames/shader_uniforms");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "apply_supervisory_command registers Wave C zone");
    }

    // Fire zone -> settle -> inspect rule_diagnostics -> export/diff round-trip parity!
    check(disp->evaluate_pitch_zones(200u, 120u, 10u, *ecs, kBallEntityId, true) == 1u,
        "Wave C bridge zone triggers on ball entry");
    for (int f = 0; f < 16; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    bridge.set_boss_event_dispatcher(disp.get());
    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* rs = p_sum.ok ? p_sum.root.find("result") : nullptr;
    const ClassicJsonValue* rd = (rs != nullptr) ? rs->find("rule_diagnostics") : nullptr;
    const ClassicJsonValue* art = (rd != nullptr) ? rd->find("ambient_rig_transitions") : nullptr;
    const ClassicJsonValue* smt = (rd != nullptr) ? rd->find("shader_morph_triggers") : nullptr;
    check(art != nullptr && art->int_value == 1 &&
          smt != nullptr && smt->int_value == 1,
        "Wave C get_ecs_entity_summary exposes rule_diagnostics ambient_rig_transitions & shader_morph_triggers");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* re = p_exp.ok ? p_exp.root.find("result") : nullptr;
    const ClassicJsonValue* exp_json = (re != nullptr) ? re->find("json") : nullptr;
    check(exp_json != nullptr && exp_json->type == ClassicJsonType::string,
        "Wave C export_fx_scene_json valid");
    const std::string exp_str = (exp_json != nullptr) ? exp_json->string_value : std::string{};
    const ClassicJsonParseResult p_diff_eq = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(exp_str) + "}}"));
    const ClassicJsonValue* r_eq = p_diff_eq.ok ? p_diff_eq.root.find("result") : nullptr;
    const ClassicJsonValue* dm_eq = (r_eq != nullptr) ? r_eq->find("digest_match") : nullptr;
    const ClassicJsonValue* zc_eq = (r_eq != nullptr) ? r_eq->find("zones_changed") : nullptr;
    check(dm_eq != nullptr && dm_eq->bool_value && zc_eq != nullptr && !zc_eq->bool_value,
        "Wave C diff_fx_scene matches exported zone ambient_rig/morph_frames round-trip");

    const std::string mod_zone_scene =
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"pz1\",\"min_x\":150,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"archetype\":\"overdrive_aura\",\"ambient_rig\":\"floodlight_night\",\"morph_frames\":8}]}";
    const ClassicJsonParseResult p_diff_mod = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(mod_zone_scene) + "}}"));
    const ClassicJsonValue* r_mod = p_diff_mod.ok ? p_diff_mod.root.find("result") : nullptr;
    const ClassicJsonValue* zc_mod = (r_mod != nullptr) ? r_mod->find("zones_changed") : nullptr;
    check(zc_mod != nullptr && zc_mod->bool_value,
        "Wave C diff_fx_scene detects zone ambient_rig/morph_frames override change cleanly");

    bridge.stop();
}

void test_sprint14_wave_d_hd2d_camera_rpc_and_telemetry() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Wave D backend initializes");
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, true);
    bridge.set_presentation_ecs(ecs.get());
    check(bridge.start(), "Wave D bridge starts in Original lockout mode");

    // 1. Original lockout rejects set_hd2d_camera with -32001 and masks telemetry to 2D identity.
    const ClassicJsonParseResult p_locked = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":20.0}}"));
    const ClassicJsonValue* locked_err = p_locked.ok ? p_locked.root.find("error") : nullptr;
    check(locked_err != nullptr && locked_err->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Wave D set_hd2d_camera locked out with -32001 in Classic Original mode");

    bridge.set_original_rules_locked(false);

    // 2. -32602 validation rejections (empty, unknown key, out-of-range fields, bad dry_run).
    const char* bad_calls[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":10.0,\"unknown_x\":1}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":46.0}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\",\"params\":{\"fov_deg\":19.5}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_height\":405.0}}",
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_hd2d_camera\",\"params\":{\"dof_focal_distance\":49.0}}",
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"set_hd2d_camera\",\"params\":{\"dof_strength\":1.25}}",
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":15.0,\"dry_run\":\"yes\"}}"
    };
    for (const char* call : bad_calls) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(call));
        const ClassicJsonValue* berr = p_bad.ok ? p_bad.root.find("error") : nullptr;
        check(berr != nullptr && berr->find("code")->int_value == kJsonRpcInvalidParams,
            "Wave D set_hd2d_camera rejects invalid params with -32602");
    }
    check(bridge.drain_commands().empty() && !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Wave D invalid set_hd2d_camera calls do not enqueue or mutate ECS");

    // 3. dry_run=true validates cleanly without mutating telemetry or ECS.
    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":24.0,\"fov_deg\":38.0,\"camera_height\":240.0,\"dof_focal_distance\":210.0,\"dof_strength\":0.55,\"dry_run\":true}}"));
    const ClassicJsonValue* r_dry = p_dry.ok ? p_dry.root.find("result") : nullptr;
    check(r_dry != nullptr &&
          r_dry->find("ok")->bool_value == true &&
          r_dry->find("accepted")->bool_value == false &&
          r_dry->find("dry_run")->bool_value == true &&
          r_dry->find("hd2d_camera")->find("active")->bool_value == true &&
          bridge.drain_commands().empty() &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Wave D set_hd2d_camera dry_run=true passes without mutating state");

    // 4. Live set_hd2d_camera mutates ECS and exposes hd2d_camera in get_telemetry & get_ecs_entity_summary.
    const ClassicJsonParseResult p_live = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":24.0,\"fov_deg\":38.0,\"camera_height\":240.0,\"dof_focal_distance\":210.0,\"dof_strength\":0.55}}"));
    const ClassicJsonValue* r_live = p_live.ok ? p_live.root.find("result") : nullptr;
    check(r_live != nullptr && r_live->find("accepted")->bool_value == true,
        "Wave D live set_hd2d_camera accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false),
            "Wave D apply_supervisory_command applies set_hd2d_camera");
    }

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* tel_cam =
        (p_tel.ok && p_tel.root.find("result") != nullptr)
            ? p_tel.root.find("result")->find("hd2d_camera")
            : nullptr;
    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* sum_cam =
        (p_sum.ok && p_sum.root.find("result") != nullptr)
            ? p_sum.root.find("result")->find("hd2d_camera")
            : nullptr;
    check(tel_cam != nullptr && tel_cam->find("active")->bool_value == true &&
          std::abs(tel_cam->find("pitch_tilt_deg")->number_value - 24.0) < 1e-4 &&
          std::abs(tel_cam->find("dof_strength")->number_value - 0.55) < 1e-4 &&
          sum_cam != nullptr && sum_cam->find("active")->bool_value == true &&
          std::abs(sum_cam->find("camera_height")->number_value - 240.0) < 1e-4,
        "Wave D get_telemetry and get_ecs_entity_summary expose hd2d_camera state cleanly");

    // 5. reset_fx_scene restores hd2d_camera to 2D identity.
    (void)bridge.process_json_rpc_line("{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"reset_fx_scene\",\"params\":{}}");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false),
            "Wave D reset_fx_scene applies cleanly");
    }
    check(!is_hd2d_camera_active(ecs->hd2d_camera()),
        "Wave D reset_fx_scene clears hd2d_camera back to 2D identity");

    bridge.stop();
}

void test_sprint15_wave_a_hd2d_camera_scene_export_import_diff_roundtrip() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 15 A backend initializes");
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    check(bridge.start(), "Sprint 15 A bridge starts");

    // 1. Set HD-2D camera -> export_fx_scene_json -> diff_fx_scene matches!
    (void)bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":26.0,\"fov_deg\":40.0,\"camera_height\":230.0,\"dof_focal_distance\":200.0,\"dof_strength\":0.65}}");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 A set_hd2d_camera applied");
    }

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* r_exp = p_exp.ok ? p_exp.root.find("result") : nullptr;
    const ClassicJsonValue* exp_hd2d = (r_exp != nullptr) ? r_exp->find("hd2d_camera") : nullptr;
    const ClassicJsonValue* exp_json = (r_exp != nullptr) ? r_exp->find("json") : nullptr;
    check(exp_hd2d != nullptr &&
          exp_hd2d->find("active")->bool_value == true &&
          std::abs(exp_hd2d->find("pitch_tilt_deg")->number_value - 26.0) < 1e-4 &&
          exp_json != nullptr && exp_json->type == ClassicJsonType::string,
        "Sprint 15 A export_fx_scene_json includes hd2d_camera");

    const std::string exp_str = (exp_json != nullptr) ? exp_json->string_value : std::string{};
    const ClassicJsonParseResult p_diff_eq = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(exp_str) + "}}"));
    const ClassicJsonValue* r_eq = p_diff_eq.ok ? p_diff_eq.root.find("result") : nullptr;
    check(r_eq != nullptr &&
          r_eq->find("digest_match")->bool_value == true &&
          r_eq->find("hd2d_camera_changed")->bool_value == false,
        "Sprint 15 A diff_fx_scene round-trips exported hd2d_camera with hd2d_camera_changed=false");

    const std::string alt_scene =
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"pitch_tilt_deg\":12.0,\"dof_strength\":0.2}}";
    const ClassicJsonParseResult p_diff_alt = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(alt_scene) + "}}"));
    const ClassicJsonValue* r_alt = p_diff_alt.ok ? p_diff_alt.root.find("result") : nullptr;
    check(r_alt != nullptr &&
          r_alt->find("digest_match")->bool_value == false &&
          r_alt->find("hd2d_camera_changed")->bool_value == true,
        "Sprint 15 A diff_fx_scene flags hd2d_camera_changed=true on modified hd2d_camera");

    // 2. Atomic invalid import_fx_scene_json leaves live hd2d_camera intact; valid import updates it cleanly.
    const std::string bad_imp =
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"pitch_tilt_deg\":88.0}}";
    const ClassicJsonParseResult p_bad_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
        escape_rpc_string(bad_imp) + "}}"));
    check(p_bad_imp.ok &&
          p_bad_imp.root.find("error") != nullptr &&
          p_bad_imp.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
          ecs->hd2d_camera().pitch_tilt_deg == 26.0f,
        "Sprint 15 A invalid hd2d_camera in import_fx_scene_json rolls back atomically");

    const ClassicJsonParseResult p_good_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
        escape_rpc_string(alt_scene) + "}}"));
    check(p_good_imp.ok &&
          p_good_imp.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 15 A valid hd2d_camera import_fx_scene_json accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 A import_fx_scene_json applies hd2d_camera cleanly");
    }
    check(ecs->hd2d_camera().pitch_tilt_deg == 12.0f &&
          std::abs(ecs->hd2d_camera().dof_strength - 0.2f) < 1e-4f,
        "Sprint 15 A live ECS hd2d_camera updated after import_fx_scene_json");

    bridge.stop();
}

void test_sprint15_wave_b_hd2d_fog_shadow_and_zone_camera_rpc() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->reset();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 15 B backend initializes");
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    check(bridge.start(), "Sprint 15 B bridge starts");

    // 1. Out-of-range horizon_fog_density / ground_shadow_strength rejected with -32602.
    for (const char* bad_rpc : {
             "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"horizon_fog_density\":1.2}}",
             "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"ground_shadow_strength\":-0.1}}",
             "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"box_fog\",\"x_min\":0,\"x_max\":100,\"y_min\":0,\"y_max\":100,\"hd2d_camera\":{\"horizon_fog_density\":2.0}}}"
         }) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(bad_rpc));
        check(p_bad.ok &&
              p_bad.root.find("error") != nullptr &&
              p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 15 B invalid hd2d fog/shadow bounds return -32602");
    }

    // 2. Classic Original lockout returns -32001.
    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"horizon_fog_density\":0.55,\"ground_shadow_strength\":0.70}}"));
    check(p_lock.ok &&
          p_lock.root.find("error") != nullptr &&
          p_lock.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 15 B Classic Original lockout rejects set_hd2d_camera with -32001");
    bridge.set_original_rules_locked(false);

    // 3. dry_run leaves live ECS untouched; live set_hd2d_camera updates fog + ground shadow.
    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"pitch_tilt_deg\":20.0,\"horizon_fog_density\":0.55,\"ground_shadow_strength\":0.70}}"));
    check(p_dry.ok &&
          p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          ecs->hd2d_camera().horizon_fog_density == 0.0f &&
          ecs->hd2d_camera().ground_shadow_strength == 0.0f,
        "Sprint 15 B dry_run set_hd2d_camera validates fog/shadow without mutating ECS");

    (void)bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":20.0,\"fov_deg\":40.0,\"camera_height\":220.0,"
        "\"dof_focal_distance\":190.0,\"dof_strength\":0.5,\"horizon_fog_density\":0.55,\"ground_shadow_strength\":0.70}}");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 B set_hd2d_camera applied");
    }
    check(std::abs(ecs->hd2d_camera().horizon_fog_density - 0.55f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().ground_shadow_strength - 0.70f) < 1e-4f,
        "Sprint 15 B ECS stores horizon_fog_density and ground_shadow_strength");

    // 4. set_pitch_zone with hd2d_camera override triggers on zone entry and updates rule_diagnostics.hd2d_camera_triggers.
    const ClassicJsonParseResult p_zone = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_pitch_zone\","
        "\"params\":{\"id\":\"box_hd2d\",\"min_x\":160,\"max_x\":255,\"min_y\":32,\"max_y\":192,\"archetype\":\"overdrive_aura\","
        "\"hd2d_camera\":{\"pitch_tilt_deg\":32.0,\"dof_strength\":0.8,\"horizon_fog_density\":0.60,\"ground_shadow_strength\":0.50}}}"));
    check(p_zone.ok && p_zone.root.find("result") != nullptr &&
          p_zone.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 15 B set_pitch_zone RPC accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 B set_pitch_zone with hd2d_camera applied");
    }

    check(disp->evaluate_pitch_zones(200u, 110u, 12u, *ecs, kBallEntityId, true) == 1u,
        "Sprint 15 B pitch_zone trigger applies hd2d_camera");

    SupervisoryTelemetrySnapshot snap{};
    snap.original_rules_locked = false;
    snap.hd2d_camera = ecs->hd2d_camera();
    snap.script_hooks = disp->telemetry();
    bridge.update_telemetry(snap);

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    const ClassicJsonValue* t_cam = (r_tel != nullptr) ? r_tel->find("hd2d_camera") : nullptr;
    const ClassicJsonValue* t_diag = (r_tel != nullptr) ? r_tel->find("rule_diagnostics") : nullptr;
    check(t_cam != nullptr &&
          std::abs(t_cam->find("horizon_fog_density")->number_value - 0.60) < 1e-4 &&
          std::abs(t_cam->find("ground_shadow_strength")->number_value - 0.50) < 1e-4 &&
          t_diag != nullptr &&
          t_diag->find("hd2d_camera_triggers")->int_value == 1,
        "Sprint 15 B zone hd2d_camera override reflected in get_telemetry and hd2d_camera_triggers=1");

    // 5. export_fx_scene_json <-> diff_fx_scene symmetry with fog/shadow + zone hd2d_camera, then reset_fx_scene.
    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const std::string exp_json = p_exp.root.find("result")->find("json")->string_value;
    const ClassicJsonParseResult p_diff_eq = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(exp_json) + "}}"));
    const ClassicJsonValue* r_eq = p_diff_eq.root.find("result");
    check(r_eq->find("digest_match")->bool_value == true &&
          r_eq->find("hd2d_camera_changed")->bool_value == false &&
          r_eq->find("zones_changed")->bool_value == false,
        "Sprint 15 B export_fx_scene_json <-> diff_fx_scene matches zone & fog/shadow scene symmetrically");

    (void)bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"reset_fx_scene\",\"params\":{}}");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 B reset_fx_scene applied");
    }
    check(!is_hd2d_camera_active(ecs->hd2d_camera()) &&
          ecs->hd2d_camera().horizon_fog_density == 0.0f &&
          ecs->hd2d_camera().ground_shadow_strength == 0.0f,
        "Sprint 15 B reset_fx_scene restores flat 2D camera with 0 fog and 0 shadow");

    bridge.stop();
}

void test_sprint15_wave_c_hd2d_camera_morph_rpc_and_diff() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->reset();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 15 C backend initializes");
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    check(bridge.start(), "Sprint 15 C bridge starts");

    // 1. Validation & Classic Original lockout for morph_frames.
    for (const char* bad_req : {
             "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":20.0,\"morph_frames\":-1}}",
             "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":20.0,\"morph_frames\":301}}",
             "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":20.0,\"morph_frames\":2.5}}",
             "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":20.0,\"morph_frames\":\"fast\"}}",
             "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_pitch_zone\",\"params\":{\"id\":\"z\",\"min_x\":0,\"max_x\":50,\"min_y\":0,\"max_y\":50,\"archetype\":\"overdrive_aura\",\"hd2d_morph_frames\":305}}"
         }) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(bad_req));
        check(p_bad.ok &&
              p_bad.root.find("error") != nullptr &&
              p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 15 C invalid morph_frames bounds/type return -32602");
    }

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":24.0,\"morph_frames\":20}}"));
    check(p_lock.ok &&
          p_lock.root.find("error") != nullptr &&
          p_lock.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 15 C Classic Original lockout rejects set_hd2d_camera morph with -32001");
    bridge.set_original_rules_locked(false);

    // 2. dry_run=true returns morph_frames without mutating ECS or starting morph.
    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"pitch_tilt_deg\":24.0,\"horizon_fog_density\":0.5,\"morph_frames\":20}}"));
    check(p_dry.ok &&
          p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          p_dry.root.find("result")->find("morph_frames")->int_value == 20 &&
          !ecs->hd2d_camera_morph().active &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Sprint 15 C dry_run validates set_hd2d_camera morph_frames atomically");

    // 3. Live 20-frame morph via RPC -> step 10 frames -> telemetry, entity summary, export, diff parity.
    const ClassicJsonParseResult p_live = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":24.0,\"fov_deg\":40.0,\"camera_height\":220.0,"
        "\"dof_focal_distance\":190.0,\"dof_strength\":0.6,\"horizon_fog_density\":0.5,\"ground_shadow_strength\":0.4,\"morph_frames\":20}}"));
    check(p_live.ok &&
          p_live.root.find("result")->find("accepted")->bool_value == true &&
          p_live.root.find("result")->find("morph_frames")->int_value == 20,
        "Sprint 15 C live set_hd2d_camera with morph_frames=20 accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 C apply_supervisory_command starts hd2d_camera morph");
    }
    for (int f = 0; f < 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }

    SupervisoryTelemetrySnapshot snap{};
    snap.original_rules_locked = false;
    snap.hd2d_camera = ecs->hd2d_camera();
    snap.hd2d_camera_morph = ecs->hd2d_camera_morph_summary();
    bridge.update_telemetry(snap);

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* tel_morph =
        (p_tel.ok && p_tel.root.find("result") != nullptr)
            ? p_tel.root.find("result")->find("hd2d_camera_morph")
            : nullptr;
    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* sum_morph =
        (p_sum.ok && p_sum.root.find("result") != nullptr)
            ? p_sum.root.find("result")->find("hd2d_camera_morph")
            : nullptr;
    check(tel_morph != nullptr &&
          tel_morph->find("active")->bool_value == true &&
          tel_morph->find("remaining_frames")->int_value == 10 &&
          tel_morph->find("total_frames")->int_value == 20 &&
          std::abs(tel_morph->find("progress_pct")->number_value - 50.0) < 1e-2 &&
          sum_morph != nullptr &&
          sum_morph->find("active")->bool_value == true &&
          sum_morph->find("remaining_frames")->int_value == 10,
        "Sprint 15 C get_telemetry and get_ecs_entity_summary expose mid-morph hd2d_camera_morph state");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* r_exp = p_exp.ok ? p_exp.root.find("result") : nullptr;
    check(r_exp != nullptr &&
          r_exp->find("hd2d_camera_morph")->find("active")->bool_value == true &&
          r_exp->find("hd2d_camera_morph")->find("remaining_frames")->int_value == 10,
        "Sprint 15 C export_fx_scene_json exposes hd2d_camera_morph");

    const std::string exp_json =
        (r_exp != nullptr && r_exp->find("json") != nullptr)
            ? r_exp->find("json")->string_value
            : std::string{};
    const ClassicJsonParseResult p_diff_eq = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(exp_json) + "}}"));
    check(p_diff_eq.ok &&
          p_diff_eq.root.find("result")->find("hd2d_camera_morph_changed")->bool_value == false,
        "Sprint 15 C diff_fx_scene matches exported mid-morph scene with hd2d_camera_morph_changed=false");

    const std::string settled_cand =
        "{\"schema_version\":1,\"rules\":[],\"hd2d_camera\":{\"pitch_tilt_deg\":24.0,\"fov_deg\":40.0,"
        "\"camera_height\":220.0,\"dof_focal_distance\":190.0,\"dof_strength\":0.6,\"horizon_fog_density\":0.5,\"ground_shadow_strength\":0.4}}";
    const ClassicJsonParseResult p_diff_ch = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(settled_cand) + "}}"));
    check(p_diff_ch.ok &&
          p_diff_ch.root.find("result")->find("hd2d_camera_morph_changed")->bool_value == true,
        "Sprint 15 C diff_fx_scene flags hd2d_camera_morph_changed=true against non-morphing candidate");

    // 4. Finish morph -> exact target settle, then reset_fx_scene clears morph state cleanly.
    for (int f = 0; f < 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera().pitch_tilt_deg == 24.0f &&
          std::abs(ecs->hd2d_camera().horizon_fog_density - 0.5f) < 1e-4f,
        "Sprint 15 C remaining 10 ticks settle HD-2D camera bit-identically");

    (void)bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"reset_fx_scene\",\"params\":{}}");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 C reset_fx_scene applied");
    }
    check(!ecs->hd2d_camera_morph().active &&
          ecs->hd2d_camera_morph().morph_frames_total == 0u &&
          !is_hd2d_camera_active(ecs->hd2d_camera()),
        "Sprint 15 C reset_fx_scene clears hd2d_camera and hd2d_camera_morph");

    bridge.stop();
}

void test_sprint15_wave_d_presets_and_event_trace_parity() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    ecs->reset();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 15 D backend initializes");
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    const std::string pack_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_diag\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":50,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":10,\"shader_uniforms\":{\"bloom_boost\":1.2},\"hd2d_morph_frames\":8,\"hd2d_camera\":{\"pitch_tilt_deg\":28.0,\"horizon_fog_density\":0.45,\"ground_shadow_strength\":0.40}}"
        "]"
        "}";
    auto rules = std::make_unique<std::array<agy::BossEventRule, agy::kMaxBossEventRules>>();
    std::size_t rcount = 0u;
    std::string perr;
    check(agy::parse_boss_event_rules_json(pack_json, *rules, rcount, nullptr, nullptr, nullptr, nullptr, perr) &&
          disp->set_rules(rules->data(), rcount),
        "Sprint 15 D rule pack loaded");

    SimPresentationEvent shot{};
    shot.kind = SimPresentationEventKind::special_shot_launch;
    shot.actor_id = 10u;
    shot.intensity = 1.1f;
    check(disp->evaluate_events(&shot, 1u, 10u, *ecs, kBallEntityId, true) == 1u,
        "Sprint 15 D rule triggers ambient_rig, shader_morph, and hd2d_camera");

    SupervisoryBridge bridge(0u, false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    check(bridge.start(), "Sprint 15 D bridge starts");

    SupervisoryTelemetrySnapshot snap{};
    snap.original_rules_locked = false;
    snap.script_hooks = disp->telemetry();
    snap.hd2d_camera = ecs->hd2d_camera();
    snap.hd2d_camera_morph = ecs->hd2d_camera_morph_summary();
    bridge.update_telemetry(snap);

    // 1. get_event_trace rule_diagnostics parity with get_telemetry and get_ecs_entity_summary.
    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonParseResult p_tr = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_event_trace\",\"params\":{}}"));
    const ClassicJsonValue* d_tel = p_tel.ok && p_tel.root.find("result") ? p_tel.root.find("result")->find("rule_diagnostics") : nullptr;
    const ClassicJsonValue* d_sum = p_sum.ok && p_sum.root.find("result") ? p_sum.root.find("result")->find("rule_diagnostics") : nullptr;
    const ClassicJsonValue* d_tr = p_tr.ok && p_tr.root.find("result") ? p_tr.root.find("result")->find("rule_diagnostics") : nullptr;
    check(d_tel != nullptr && d_sum != nullptr && d_tr != nullptr &&
          d_tr->find("ambient_rig_transitions")->int_value == 1 &&
          d_tr->find("shader_morph_triggers")->int_value == 1 &&
          d_tr->find("hd2d_camera_triggers")->int_value == 1 &&
          d_tr->find("ambient_rig_transitions")->int_value == d_tel->find("ambient_rig_transitions")->int_value &&
          d_tr->find("shader_morph_triggers")->int_value == d_sum->find("shader_morph_triggers")->int_value &&
          d_tr->find("hd2d_camera_triggers")->int_value == d_tel->find("hd2d_camera_triggers")->int_value &&
          d_tr->find("per_rule_fires") != nullptr,
        "Sprint 15 D get_event_trace rule_diagnostics matches get_telemetry and get_ecs_entity_summary");

    // 2. Classic Original lockout zeroes all three diagnostics counters in get_event_trace too + locks preset RPC.
    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_tr_orig = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"get_event_trace\",\"params\":{}}"));
    const ClassicJsonValue* d_orig = p_tr_orig.ok && p_tr_orig.root.find("result") ? p_tr_orig.root.find("result")->find("rule_diagnostics") : nullptr;
    check(d_orig != nullptr &&
          d_orig->find("ambient_rig_transitions")->int_value == 0 &&
          d_orig->find("shader_morph_triggers")->int_value == 0 &&
          d_orig->find("hd2d_camera_triggers")->int_value == 0,
        "Sprint 15 D Classic Original zeroes get_event_trace rule_diagnostics counters strictly");

    const ClassicJsonParseResult p_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"hd2d_diorama\"}}"));
    check(p_lock.ok && p_lock.root.find("error") != nullptr &&
          p_lock.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 15 D Classic Original rejects set_hd2d_camera preset with -32001");
    bridge.set_original_rules_locked(false);

    // 3. Invalid preset names/types return -32602 atomically.
    for (const char* bad_preset : {
             "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"fisheye_3d\"}}",
             "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":42}}",
             "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"set_hd2d_camera\",\"params\":{\"dry_run\":true,\"preset\":\"bad\"}}"
         }) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(bad_preset));
        check(p_bad.ok && p_bad.root.find("error") != nullptr &&
              p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 15 D unknown/non-string set_hd2d_camera preset returns -32602");
    }

    // 4. dry_run + live preset application (combined with explicit override + morph_frames).
    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"preset\":\"hd2d_night_rain\",\"horizon_fog_density\":0.90,\"morph_frames\":15}}"));
    const ClassicJsonValue* r_dry = p_dry.ok ? p_dry.root.find("result") : nullptr;
    check(r_dry != nullptr &&
          r_dry->find("dry_run")->bool_value == true &&
          r_dry->find("preset")->string_value == "hd2d_night_rain" &&
          r_dry->find("morph_frames")->int_value == 15 &&
          std::abs(r_dry->find("hd2d_camera")->find("pitch_tilt_deg")->number_value - 24.0) < 1e-4 &&
          std::abs(r_dry->find("hd2d_camera")->find("horizon_fog_density")->number_value - 0.90) < 1e-4 &&
          bridge.drain_commands().empty(),
        "Sprint 15 D dry_run preset + override validates without queueing commands");

    const ClassicJsonParseResult p_live = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"preset\":\"hd2d_duel_closeup\",\"ground_shadow_strength\":0.80,\"morph_frames\":12}}"));
    check(p_live.ok && p_live.root.find("result")->find("accepted")->bool_value == true &&
          p_live.root.find("result")->find("preset")->string_value == "hd2d_duel_closeup",
        "Sprint 15 D live set_hd2d_camera preset accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 D preset command applied cleanly");
    }
    for (int f = 0; f < 12; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->hd2d_camera().pitch_tilt_deg - 34.0f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().dof_strength - 0.85f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().ground_shadow_strength - 0.80f) < 1e-4f,
        "Sprint 15 D preset morph settles bit-identically with explicit override");

    const ClassicJsonParseResult p_flat = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"classic_flat\"}}"));
    check(p_flat.ok && p_flat.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 15 D classic_flat preset accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 15 D classic_flat applied");
    }
    check(!is_hd2d_camera_active(ecs->hd2d_camera()),
        "Sprint 15 D classic_flat preset restores strictly 2D identity");

    bridge.stop();
}

void test_sprint16_wave_a_preset_persistence_and_atomic_rollback() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 16 A backend initialized");
    ClassicShaderPreset shader{};

    auto st = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(64u * 1024u);
    MatchPersistentArena persistent(64u * 1024u);

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.update_telemetry(make_supervisory_telemetry_snapshot(
        *st, scratch, persistent, *ecs, backend.get(), shader, 60.0, false));

    auto drain_apply = [&]() {
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
                "Sprint 16 A bridge command applies cleanly");
        }
        bridge.update_telemetry(make_supervisory_telemetry_snapshot(
            *st, scratch, persistent, *ecs, backend.get(), shader, 60.0, false));
    };

    const ClassicJsonParseResult p_diorama = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"hd2d_diorama\"}}"));
    check(p_diorama.ok && p_diorama.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 16 A set_hd2d_camera hd2d_diorama accepted");
    drain_apply();

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    check(p_tel.ok && p_tel.root.find("result")->find("hd2d_camera_preset")->string_value == "hd2d_diorama" &&
          p_sum.ok && p_sum.root.find("result")->find("hd2d_camera_preset")->string_value == "hd2d_diorama" &&
          p_exp.ok && p_exp.root.find("result")->find("hd2d_camera_preset")->string_value == "hd2d_diorama",
        "Sprint 16 A telemetry, entity_summary, and export report hd2d_diorama preset");

    const std::string diorama_scene = p_exp.root.find("result")->find("json")->string_value;
    const ClassicJsonParseResult p_diorama_raw = parse_classic_json(diorama_scene);
    check(p_diorama_raw.ok &&
          p_diorama_raw.root.find("hd2d_camera_preset") != nullptr &&
          p_diorama_raw.root.find("hd2d_camera_preset")->string_value == "hd2d_diorama",
        "Sprint 16 A exported boss_events scene JSON contains hd2d_camera_preset");

    // Tweaking a single float puts preset into "custom" and diff_fx_scene flags hd2d_camera_preset_changed.
    const ClassicJsonParseResult p_custom = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":21.0}}"));
    check(p_custom.ok && p_custom.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 16 A pitch_tilt_deg override accepted");
    drain_apply();

    const ClassicJsonParseResult p_tel_custom = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"get_telemetry\",\"params\":{}}"));
    const std::string esc_diorama = agy::detail::escape_boss_pack_json_string(diorama_scene);
    const ClassicJsonParseResult p_diff_custom = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        esc_diorama + "}}"));
    check(p_tel_custom.ok &&
          p_tel_custom.root.find("result")->find("hd2d_camera_preset")->string_value == "custom" &&
          p_diff_custom.ok &&
          p_diff_custom.root.find("result")->find("hd2d_camera_preset_changed")->bool_value == true,
        "Sprint 16 A field override switches preset to custom and triggers diff hd2d_camera_preset_changed");

    // Reset -> classic_flat, test invalid hd2d_camera_preset atomic rollback (-32602), then restore hd2d_diorama.
    const ClassicJsonParseResult p_rst = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"reset_fx_scene\",\"params\":{}}"));
    check(p_rst.ok && p_rst.root.find("result")->find("reset")->bool_value == true,
        "Sprint 16 A reset_fx_scene accepted");
    drain_apply();
    const ClassicJsonParseResult p_sum_flat = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_sum_flat.ok &&
          p_sum_flat.root.find("result")->find("hd2d_camera_preset")->string_value == "classic_flat",
        "Sprint 16 A reset_fx_scene restores classic_flat");

    const std::string bad_scene = agy::detail::escape_boss_pack_json_string(
        "{\"schema_version\":1,\"hd2d_camera_preset\":\"ultrawide_fake\",\"rules\":[]}");
    const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
        bad_scene + "}}"));
    const ClassicJsonParseResult p_sum_after_bad = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_bad.ok && p_bad.root.find("error") != nullptr &&
          p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
          p_sum_after_bad.ok &&
          p_sum_after_bad.root.find("result")->find("hd2d_camera_preset")->string_value == "classic_flat",
        "Sprint 16 A invalid hd2d_camera_preset returns -32602 with atomic state preservation");

    const ClassicJsonParseResult p_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" +
        esc_diorama + "}}"));
    check(p_imp.ok && p_imp.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 16 A exported diorama scene re-imports cleanly");
    drain_apply();
    const ClassicJsonParseResult p_diff_eq = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        esc_diorama + "}}"));
    check(p_diff_eq.ok &&
          p_diff_eq.root.find("result")->find("digest_match")->bool_value == true &&
          p_diff_eq.root.find("result")->find("hd2d_camera_preset_changed")->bool_value == false,
        "Sprint 16 A diff_fx_scene confirms round-trip preset parity");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_locked = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"get_telemetry\",\"params\":{}}"));
    check(p_locked.ok &&
          p_locked.root.find("result")->find("hd2d_camera_preset")->string_value == "classic_flat",
        "Sprint 16 A Classic Original lockout forces telemetry hd2d_camera_preset to classic_flat");

    bridge.stop();
}

void test_sprint16_wave_b_zone_presets_shadow_count_and_diff() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 16 B backend initialized");
    ClassicShaderPreset shader{};
    auto st = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(64u * 1024u);
    MatchPersistentArena persistent(64u * 1024u);

    for (EntityId id = 1u; id <= 3u; ++id) {
        ecs->transforms().upsert(id, Transform2D{30.0f * static_cast<float>(id), 100.0f, 1.0f, 1.0f, 0.0f, 2u});
        ecs->sprites().upsert(id, SpriteQuad{id, 12.0f, 14.0f, 6.0f, 7.0f, 0xFFFFFFFFu, 0u, false, false, true});
    }

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    auto sync_tel = [&](bool locked) {
        bridge.update_telemetry(make_supervisory_telemetry_snapshot(
            *st, scratch, persistent, *ecs, backend.get(), shader, 60.0, locked));
    };
    sync_tel(false);

    // 1. Invalid & conflicting set_pitch_zone presets return -32602 atomically.
    const ClassicJsonParseResult p_bad_zone = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_pitch_zone\","
        "\"params\":{\"id\":\"badz\",\"min_x\":10,\"max_x\":50,\"min_y\":10,\"max_y\":50,"
        "\"archetype\":\"overdrive_aura\",\"hd2d_camera_preset\":\"bad_preset\",\"dry_run\":true}}"));
    const ClassicJsonParseResult p_conf_zone = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_pitch_zone\","
        "\"params\":{\"id\":\"confz\",\"min_x\":10,\"max_x\":50,\"min_y\":10,\"max_y\":50,"
        "\"archetype\":\"overdrive_aura\",\"hd2d_camera_preset\":\"hd2d_diorama\","
        "\"hd2d_camera\":{\"preset\":\"hd2d_broadcast\"}}}"));
    check(p_bad_zone.ok && p_bad_zone.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
          p_conf_zone.ok && p_conf_zone.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
          bridge.drain_commands().empty(),
        "Sprint 16 B set_pitch_zone rejects invalid and conflicting presets with -32602");

    // 2. Valid set_pitch_zone with hd2d_camera_preset + hd2d_morph_frames -> list_pitch_zones + export/diff roundtrip.
    const ClassicJsonParseResult p_ok_zone = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_pitch_zone\","
        "\"params\":{\"id\":\"z_broadcast\",\"min_x\":120,\"max_x\":240,\"min_y\":20,\"max_y\":200,"
        "\"archetype\":\"overdrive_aura\",\"hd2d_camera_preset\":\"hd2d_broadcast\",\"hd2d_morph_frames\":12}}"));
    check(p_ok_zone.ok && p_ok_zone.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 16 B valid set_pitch_zone with hd2d_camera_preset accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 16 B set_pitch_zone command applies");
    }

    const ClassicJsonParseResult p_list = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"list_pitch_zones\",\"params\":{}}"));
    const ClassicJsonValue* z0 = (p_list.ok && p_list.root.find("result")->find("zones")->array_value.size() == 1u)
        ? &p_list.root.find("result")->find("zones")->array_value[0]
        : nullptr;
    check(z0 != nullptr &&
          z0->find("hd2d_camera_preset")->string_value == "hd2d_broadcast" &&
          z0->find("hd2d_morph_frames")->int_value == 12,
        "Sprint 16 B list_pitch_zones exposes hd2d_camera_preset and hd2d_morph_frames");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const std::string esc_exp = agy::detail::escape_boss_pack_json_string(
        p_exp.root.find("result")->find("json")->string_value);
    const ClassicJsonParseResult p_diff = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_exp + "}}"));
    check(p_diff.ok &&
          p_diff.root.find("result")->find("digest_match")->bool_value == true &&
          p_diff.root.find("result")->find("zones_changed")->bool_value == false,
        "Sprint 16 B export + diff round-trips zone hd2d_camera_preset cleanly");

    // 3. hd2d_shadow_count diagnostic: 0 in classic_flat -> 3 when hd2d_diorama executed -> 0 on reset / lockout.
    const ClassicJsonParseResult p_tel0 = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_sum0 = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_tel0.root.find("result")->find("hd2d_shadow_count")->int_value == 0 &&
          p_sum0.root.find("result")->find("hd2d_shadow_count")->int_value == 0,
        "Sprint 16 B hd2d_shadow_count is 0 in classic_flat");

    ecs->set_hd2d_camera_preset(Hd2dCameraPresetId::hd2d_diorama, true);
    scratch.begin_frame();
    RenderCommandList cmds(scratch);
    populate_render_commands(*ecs, cmds, 128, 128);
    check(backend->execute(cmds) && backend->last_hd2d_shadow_count() == 3u,
        "Sprint 16 B backend renders 3 billboard shadows under hd2d_diorama");
    scratch.end_frame();
    sync_tel(false);

    const ClassicJsonParseResult p_tel3 = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_sum3 = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_tel3.root.find("result")->find("hd2d_shadow_count")->int_value == 3 &&
          p_sum3.root.find("result")->find("hd2d_shadow_count")->int_value == 3,
        "Sprint 16 B get_telemetry and get_ecs_entity_summary expose hd2d_shadow_count == 3");

    // Classic Original lockout forces hd2d_shadow_count to 0 strictly.
    bridge.set_original_rules_locked(true);
    sync_tel(true);
    const ClassicJsonParseResult p_tel_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_sum_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_tel_lock.root.find("result")->find("hd2d_shadow_count")->int_value == 0 &&
          p_sum_lock.root.find("result")->find("hd2d_shadow_count")->int_value == 0,
        "Sprint 16 B Classic Original forces hd2d_shadow_count == 0");

    bridge.set_original_rules_locked(false);
    sync_tel(false);
    (void)bridge.process_json_rpc_line("{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"reset_fx_scene\",\"params\":{}}");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 16 B reset applies");
    }
    sync_tel(false);
    const ClassicJsonParseResult p_sum_rst = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_sum_rst.root.find("result")->find("hd2d_shadow_count")->int_value == 0,
        "Sprint 16 B reset_fx_scene restores hd2d_shadow_count == 0");

    bridge.stop();
}

void test_sprint16_wave_c_hd2d_replay_keyframes_rpc_and_lockout() {
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    auto ecs = std::make_unique<PresentationEcsWorld>();

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_replay_fx_recorder(rec.get());

    // Record classic_flat quiet baseline (0 keyframes) -> hd2d_diorama -> custom HD-2D tweak.
    ReplayFxObserveInputs in{};
    in.step_sequence = 10u;
    check(!rec->record_if_triggered(in, true),
        "Sprint 16 C quiet baseline emits 0 keyframes");

    in.step_sequence = 25u;
    in.hd2d_preset_id = static_cast<std::uint8_t>(Hd2dCameraPresetId::hd2d_diorama);
    in.hd2d_preset_custom = false;
    in.hd2d_pitch_tilt_deg = 22.0f;
    in.hd2d_dof_strength = 0.45f;
    in.hd2d_ground_shadow_strength = 0.72f;
    check(rec->record_if_triggered(in, true),
        "Sprint 16 C hd2d_diorama transition records keyframe");

    in.step_sequence = 40u;
    in.weather_kind_id = 4u; // weather change without HD-2D change
    check(rec->record_if_triggered(in, true),
        "Sprint 16 C weather-only transition records non-HD2D keyframe");

    in.step_sequence = 55u;
    in.hd2d_preset_custom = true;
    in.hd2d_pitch_tilt_deg = 30.0f;
    in.hd2d_dof_strength = 0.70f;
    in.hd2d_ground_shadow_strength = 0.90f;
    check(rec->record_if_triggered(in, true),
        "Sprint 16 C custom HD-2D camera transition records second HD-2D keyframe");

    // 1. export_replay_fx_json with kind="hd2d_camera_change" isolates HD-2D transitions cleanly.
    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"export_replay_fx_json\","
        "\"params\":{\"kind\":\"hd2d_camera_change\"}}"));
    const ClassicJsonValue* res_exp = p_exp.ok ? p_exp.root.find("result") : nullptr;
    check(res_exp != nullptr &&
          res_exp->find("keyframe_count")->int_value == 2 &&
          res_exp->find("total_buffered")->int_value == 3,
        "Sprint 16 C export_replay_fx_json filters kind=hd2d_camera_change to 2 of 3 keyframes");

    const ClassicJsonParseResult p_inner = parse_classic_json(res_exp->find("json")->string_value);
    const ClassicJsonValue* arr_exp = p_inner.ok ? p_inner.root.find("keyframes") : nullptr;
    check(arr_exp != nullptr && arr_exp->array_value.size() == 2u &&
          arr_exp->array_value[0].find("sequence")->int_value == 25 &&
          arr_exp->array_value[0].find("hd2d_camera_preset")->string_value == "hd2d_diorama" &&
          arr_exp->array_value[1].find("sequence")->int_value == 55 &&
          arr_exp->array_value[1].find("hd2d_camera_preset")->string_value == "custom" &&
          std::abs(arr_exp->array_value[1].find("hd2d_pitch_tilt_deg")->number_value - 30.0) < 0.01 &&
          std::abs(arr_exp->array_value[1].find("hd2d_dof_strength")->number_value - 0.70) < 0.01 &&
          std::abs(arr_exp->array_value[1].find("hd2d_ground_shadow_strength")->number_value - 0.90) < 0.01,
        "Sprint 16 C export_replay_fx_json serializes HD-2D preset, tilt, DoF, and shadow strength");

    // 2. get_replay_fx_keyframes exposes identical HD-2D metadata + hd2d_camera_change reason.
    const ClassicJsonParseResult p_get = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}"));
    const ClassicJsonValue* res_get = p_get.ok ? p_get.root.find("result") : nullptr;
    const ClassicJsonValue* arr_get = res_get != nullptr ? res_get->find("keyframes") : nullptr;
    bool saw_hd2d_reason = false;
    if (arr_get != nullptr && arr_get->array_value.size() == 3u) {
        const ClassicJsonValue* reasons = arr_get->array_value[0].find("reasons");
        if (reasons != nullptr) {
            for (const auto& r : reasons->array_value) {
                if (r.string_value == "hd2d_camera_change") {
                    saw_hd2d_reason = true;
                }
            }
        }
    }
    check(saw_hd2d_reason &&
          arr_get != nullptr &&
          arr_get->array_value[2].find("hd2d_camera_preset")->string_value == "custom",
        "Sprint 16 C get_replay_fx_keyframes exposes hd2d_camera_change reason and preset fields");

    // 3. Invalid filter kind returns -32602; Classic Original locks out set_hd2d_camera with -32001 & skips recording.
    const ClassicJsonParseResult p_bad_kind = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"export_replay_fx_json\","
        "\"params\":{\"kind\":\"nonexistent_kind\"}}"));
    check(p_bad_kind.ok && p_bad_kind.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
        "Sprint 16 C export_replay_fx_json rejects invalid kind with -32602");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_cam = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"hd2d_diorama\"}}"));
    ReplayFxObserveInputs locked_in{};
    locked_in.step_sequence = 99u;
    locked_in.hd2d_preset_id = static_cast<std::uint8_t>(Hd2dCameraPresetId::hd2d_night_rain);
    locked_in.hd2d_pitch_tilt_deg = 25.0f;
    check(p_lock_cam.ok &&
          p_lock_cam.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut &&
          !rec->record_if_triggered(locked_in, false) &&
          rec->keyframe_count() == 3u,
        "Sprint 16 C Classic Original locks set_hd2d_camera (-32001) and prevents HD-2D replay recording");

    bridge.stop();
}

void test_sprint17_wave_a_shadow_softness_and_contrast_rpc() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 17 A SW backend initializes cleanly");
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto st = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(64u * 1024u);
    MatchPersistentArena persistent(64u * 1024u);

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    auto sync_tel = [&](bool locked) {
        bridge.update_telemetry(make_supervisory_telemetry_snapshot(
            *st, scratch, persistent, *ecs, backend.get(), shader, 60.0, locked));
    };
    sync_tel(false);

    // 1. Out-of-range shadow_softness / ambient_contrast rejected with -32602 atomically.
    for (const char* bad_rpc : {
             "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"shadow_softness\":1.25}}",
             "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"ambient_contrast\":0.45}}",
             "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"ambient_contrast\":1.60}}"}) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(bad_rpc));
        check(p_bad.ok &&
              p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
              bridge.drain_commands().empty(),
            "Sprint 17 A set_hd2d_camera rejects out-of-range shadow_softness/ambient_contrast with -32602");
    }

    // 2. dry_run: true returns parsed look-dev payload without mutating ECS.
    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"preset\":\"hd2d_diorama\",\"shadow_softness\":0.85,\"ambient_contrast\":1.30,\"dry_run\":true}}"));
    const ClassicJsonValue* dry_cam = (p_dry.ok && p_dry.root.find("result") != nullptr)
        ? p_dry.root.find("result")->find("hd2d_camera")
        : nullptr;
    check(dry_cam != nullptr &&
          p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          std::abs(dry_cam->find("shadow_softness")->number_value - 0.85) < 0.01 &&
          std::abs(dry_cam->find("ambient_contrast")->number_value - 1.30) < 0.01 &&
          bridge.drain_commands().empty() &&
          ecs->hd2d_camera_preset() == Hd2dCameraPresetId::classic_flat,
        "Sprint 17 A set_hd2d_camera dry_run validates shadow_softness/ambient_contrast without mutation");

    // 3. Apply live set_hd2d_camera -> verify export/diff roundtrip -> import_fx_scene_json.
    const ClassicJsonParseResult p_ok = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"preset\":\"hd2d_diorama\",\"shadow_softness\":0.85,\"ambient_contrast\":1.30,\"morph_frames\":6}}"));
    check(p_ok.ok && p_ok.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 17 A valid set_hd2d_camera queued");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 A command applies cleanly");
    }
    for (int f = 0; f < 6; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    sync_tel(false);

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* exp_res = (p_exp.ok && p_exp.root.find("result") != nullptr)
        ? p_exp.root.find("result")
        : nullptr;
    const ClassicJsonParseResult p_scene = (exp_res != nullptr && exp_res->find("json") != nullptr)
        ? parse_classic_json(exp_res->find("json")->string_value)
        : ClassicJsonParseResult{};
    const ClassicJsonValue* sc_cam = (p_scene.ok) ? p_scene.root.find("hd2d_camera") : nullptr;
    check(sc_cam != nullptr &&
          std::abs(sc_cam->find("shadow_softness")->number_value - 0.85) < 0.01 &&
          std::abs(sc_cam->find("ambient_contrast")->number_value - 1.30) < 0.01,
        "Sprint 17 A export_fx_scene_json persists shadow_softness and ambient_contrast");

    const std::string esc_scene = (exp_res != nullptr && exp_res->find("json") != nullptr)
        ? agy::detail::escape_boss_pack_json_string(exp_res->find("json")->string_value)
        : std::string{};
    const ClassicJsonParseResult p_diff = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_scene + "}}"));
    check(p_diff.ok &&
          p_diff.root.find("result") != nullptr &&
          p_diff.root.find("result")->find("digest_match")->bool_value == true &&
          p_diff.root.find("result")->find("hd2d_camera_changed")->bool_value == false,
        "Sprint 17 A diff_fx_scene matches exported shadow_softness and ambient_contrast");

    // 4. import_fx_scene_json with tweaked ambient_contrast -> updates ECS, then Classic lockout (-32001).
    const ClassicJsonParseResult p_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"hd2d_camera\\\":{\\\"preset\\\":\\\"hd2d_night_rain\\\",\\\"shadow_softness\\\":0.92,\\\"ambient_contrast\\\":0.78}}\"}}"));
    check(p_imp.ok &&
          p_imp.root.find("result") != nullptr &&
          p_imp.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 17 A import_fx_scene_json accepts nested shadow_softness/ambient_contrast");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 A import command applies");
    }
    check(std::abs(ecs->hd2d_camera().shadow_softness - 0.92f) < 1e-3f &&
          std::abs(ecs->hd2d_camera().ambient_contrast - 0.78f) < 1e-3f,
        "Sprint 17 A import updates ECS shadow_softness and ambient_contrast accurately");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"set_hd2d_camera\",\"params\":{\"shadow_softness\":0.5,\"ambient_contrast\":1.2}}"));
    check(p_lock.ok && p_lock.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 17 A Classic Original locks out set_hd2d_camera with -32001");

    bridge.stop();
}

void test_sprint17_wave_b_sprite_rim_rpc_and_diff() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 17 B backend initialized");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());

    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"sprite_rim\":{\"intensity\":0.70,\"thickness_px\":2.0,\"angle_deg\":120}}}"));
    check(p_dry.ok && p_dry.root.find("result") != nullptr &&
          p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          std::abs(p_dry.root.find("result")->find("sprite_rim")->find("intensity")->number_value - 0.70) < 1e-4 &&
          bridge.drain_commands().empty(),
        "Sprint 17 B dry_run set_hd2d_camera sprite_rim validates without queueing");

    const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"sprite_rim\":{\"intensity\":1.4}}}"));
    const ClassicJsonParseResult p_bad_key = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"sprite_rim\":{\"bogus\":1.0}}}"));
    check(p_bad.ok && p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
          p_bad_key.ok && p_bad_key.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
        "Sprint 17 B rejects out-of-range and unknown sprite_rim fields with -32602");

    const ClassicJsonParseResult p_live = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"preset\":\"hd2d_diorama\",\"sprite_rim\":{\"intensity\":0.80,\"thickness_px\":3.0,\"r\":1.0,\"g\":0.82,\"b\":0.30,\"angle_deg\":60.0}}}"));
    check(p_live.ok && p_live.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 17 B live set_hd2d_camera sprite_rim accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 B set_hd2d_camera sprite_rim applies");
    }
    check(std::abs(ecs->sprite_rim().intensity - 0.80f) < 1e-4f &&
          std::abs(ecs->sprite_rim().angle_deg - 60.0f) < 1e-4f,
        "Sprint 17 B ECS receives updated sprite_rim spec");

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_tel.ok && p_sum.ok &&
          std::abs(p_tel.root.find("result")->find("sprite_rim")->find("intensity")->number_value - 0.80) < 1e-4 &&
          std::abs(p_sum.root.find("result")->find("sprite_rim")->find("angle_deg")->number_value - 60.0) < 1e-4,
        "Sprint 17 B get_telemetry and get_ecs_entity_summary expose sprite_rim");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    check(p_exp.ok && p_exp.root.find("result")->find("json") != nullptr,
        "Sprint 17 B export_fx_scene_json succeeds");
    const std::string esc_same = agy::detail::escape_boss_pack_json_string(
        p_exp.root.find("result")->find("json")->string_value);
    const ClassicJsonParseResult p_diff_same = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));
    const ClassicJsonParseResult p_diff_changed = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"hd2d_camera\\\":{\\\"preset\\\":\\\"hd2d_diorama\\\"},\\\"sprite_rim\\\":{\\\"intensity\\\":0.25},\\\"rules\\\":[]}\"}}"));
    check(p_diff_same.ok &&
          p_diff_same.root.find("result")->find("sprite_rim_changed")->bool_value == false &&
          p_diff_changed.ok &&
          p_diff_changed.root.find("result")->find("sprite_rim_changed")->bool_value == true,
        "Sprint 17 B diff_fx_scene reports accurate sprite_rim_changed");

    const ClassicJsonParseResult p_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"sprite_rim\\\":{\\\"intensity\\\":0.55,\\\"angle_deg\\\":210.0}}\"}}"));
    check(p_imp.ok && p_imp.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 17 B import_fx_scene_json accepts sprite_rim");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 B import applies");
    }
    check(std::abs(ecs->sprite_rim().intensity - 0.55f) < 1e-4f &&
          std::abs(ecs->sprite_rim().angle_deg - 210.0f) < 1e-4f,
        "Sprint 17 B import updates ECS sprite_rim accurately");

    const ClassicJsonParseResult p_rst = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"reset_fx_scene\",\"params\":{}}"));
    check(p_rst.ok && p_rst.root.find("result")->find("reset")->bool_value == true,
        "Sprint 17 B reset_fx_scene accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 B reset applies");
    }
    check(!is_sprite_rim_active(ecs->sprite_rim()),
        "Sprint 17 B reset_fx_scene zeroes sprite_rim");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"set_hd2d_camera\",\"params\":{\"sprite_rim\":{\"intensity\":0.5}}}"));
    check(p_lock.ok && p_lock.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 17 B Classic Original locks out set_hd2d_camera sprite_rim with -32001");

    bridge.stop();
}

void test_sprint17_wave_c_timed_rim_morph_replay_fx_rpc() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 17 C backend initializes cleanly");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_replay_fx_recorder(rec.get());

    // 1. Timed sprite_rim + shadow_softness morph via set_hd2d_camera RPC.
    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"morph_frames\":10,\"shadow_softness\":0.85,\"ambient_contrast\":1.26,"
        "\"sprite_rim\":{\"intensity\":0.80,\"thickness_px\":2.75,\"angle_deg\":120}}}"));
    check(p_dry.ok && p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          p_dry.root.find("result")->find("morph_frames")->int_value == 10 &&
          bridge.drain_commands().empty(),
        "Sprint 17 C dry_run timed sprite_rim morph validates without mutating state");

    const ClassicJsonParseResult p_morph = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"morph_frames\":10,\"shadow_softness\":0.85,\"ambient_contrast\":1.26,"
        "\"sprite_rim\":{\"intensity\":0.80,\"thickness_px\":2.75,\"angle_deg\":120}}}"));
    check(p_morph.ok && p_morph.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 17 C live timed sprite_rim morph accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 C morph command applies cleanly");
    }

    auto observe_step = [&](std::uint64_t seq) {
        ReplayFxObserveInputs in{};
        in.step_sequence = seq;
        in.hd2d_preset_id = static_cast<std::uint8_t>(ecs->hd2d_camera_preset());
        in.hd2d_preset_custom = ecs->hd2d_camera_preset_is_custom();
        in.hd2d_pitch_tilt_deg = ecs->hd2d_camera().pitch_tilt_deg;
        in.hd2d_dof_strength = ecs->hd2d_camera().dof_strength;
        in.hd2d_ground_shadow_strength = ecs->hd2d_camera().ground_shadow_strength;
        in.hd2d_shadow_softness_q10k = encode_replay_fx_q10k(
            ecs->hd2d_camera().shadow_softness, kHd2dMinShadowSoftness, kHd2dMaxShadowSoftness);
        in.hd2d_ambient_contrast_q10k = encode_replay_fx_q10k(
            ecs->hd2d_camera().ambient_contrast, kHd2dMinAmbientContrast, kHd2dMaxAmbientContrast);
        in.sprite_rim_intensity_q10k = encode_replay_fx_q10k(
            ecs->sprite_rim().intensity, kSpriteRimMinIntensity, kSpriteRimMaxIntensity);
        in.sprite_rim_thickness_q100 = encode_replay_fx_q100(
            ecs->sprite_rim().thickness_px, kSpriteRimMinThicknessPx, kSpriteRimMaxThicknessPx);
        in.sprite_rim_angle_cdeg = encode_replay_fx_q100(
            ecs->sprite_rim().angle_deg, kSpriteRimMinAngleDeg, kSpriteRimMaxAngleDeg) % 36000u;
        (void)rec->record_if_triggered(in, true);
    };

    for (int f = 1; f <= 5; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
        observe_step(static_cast<std::uint64_t>(f));
    }
    const ClassicJsonParseResult p_mid = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    check(p_mid.ok &&
          p_mid.root.find("result")->find("hd2d_camera_morph")->find("active")->bool_value == true &&
          p_mid.root.find("result")->find("hd2d_camera_morph")->find("remaining_frames")->int_value == 5 &&
          p_mid.root.find("result")->find("sprite_rim")->find("intensity")->number_value > 0.25 &&
          p_mid.root.find("result")->find("sprite_rim")->find("intensity")->number_value < 0.65,
        "Sprint 17 C mid-morph get_ecs_entity_summary reflects interpolated rim & active morph");

    for (int f = 6; f <= 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
        observe_step(static_cast<std::uint64_t>(f));
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->sprite_rim().intensity - 0.80f) < 1e-4f &&
          std::abs(ecs->hd2d_camera().shadow_softness - 0.85f) < 1e-4f,
        "Sprint 17 C timed morph settles accurately on target rim and shadow_softness");

    // 2. get_replay_fx_keyframes and export_replay_fx_json expose look-dev + sprite_rim telemetry fields.
    const ClassicJsonParseResult p_kf = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}"));
    const ClassicJsonValue* kf_arr = p_kf.ok && p_kf.root.find("result") != nullptr
        ? p_kf.root.find("result")->find("keyframes")
        : nullptr;
    check(kf_arr != nullptr && !kf_arr->array_value.empty(),
        "Sprint 17 C get_replay_fx_keyframes records timed rim/softness keyframes");
    const ClassicJsonValue& last_kf = kf_arr->array_value.back();
    check(last_kf.find("hd2d_shadow_softness") != nullptr &&
          last_kf.find("hd2d_ambient_contrast") != nullptr &&
          last_kf.find("sprite_rim_intensity") != nullptr &&
          last_kf.find("sprite_rim_thickness_px") != nullptr &&
          last_kf.find("sprite_rim_angle_deg") != nullptr,
        "Sprint 17 C Replay FX JSON exposes softness, contrast, and sprite_rim fields");

    const ClassicJsonParseResult p_exp_rf = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":40,\"method\":\"export_replay_fx_json\",\"params\":{\"limit\":8,\"kind\":\"hd2d_camera_change\"}}"));
    check(p_exp_rf.ok && p_exp_rf.root.find("result") != nullptr &&
          p_exp_rf.root.find("result")->find("json") != nullptr,
        "Sprint 17 C export_replay_fx_json hd2d_camera_change filter succeeds");
    const ClassicJsonParseResult p_exp_inner = parse_classic_json(
        p_exp_rf.root.find("result")->find("json")->string_value);
    const ClassicJsonValue* exp_kf_arr = p_exp_inner.ok ? p_exp_inner.root.find("keyframes") : nullptr;
    check(exp_kf_arr != nullptr && !exp_kf_arr->array_value.empty() &&
          exp_kf_arr->array_value.back().find("sprite_rim_intensity") != nullptr &&
          exp_kf_arr->array_value.back().find("hd2d_shadow_softness") != nullptr,
        "Sprint 17 C export_replay_fx_json includes lookdev and sprite_rim fields");

    // 3. set_pitch_zone + list_pitch_zones + diff_fx_scene with sprite_rim.
    const ClassicJsonParseResult p_zone = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_pitch_zone\","
        "\"params\":{\"id\":\"z_rim_test\",\"min_x\":120,\"max_x\":200,\"min_y\":40,\"max_y\":180,"
        "\"archetype\":\"overdrive_aura\",\"sprite_rim\":{\"intensity\":0.55,\"angle_deg\":240,\"morph_frames\":6}}}"));
    check(p_zone.ok && p_zone.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 17 C set_pitch_zone with sprite_rim accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 C set_pitch_zone command applies");
    }
    const ClassicJsonParseResult p_list = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"list_pitch_zones\",\"params\":{}}"));
    const ClassicJsonValue* z_arr = p_list.ok && p_list.root.find("result") != nullptr
        ? p_list.root.find("result")->find("zones")
        : nullptr;
    check(z_arr != nullptr && z_arr->array_value.size() == 1u &&
          z_arr->array_value[0].find("sprite_rim") != nullptr &&
          z_arr->array_value[0].find("hd2d_morph_frames")->int_value == 6,
        "Sprint 17 C list_pitch_zones exposes sprite_rim and morph_frames");

    const ClassicJsonParseResult p_diff = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"pitch_zones\\\":[{\\\"id\\\":\\\"z_rim_test\\\",\\\"min_x\\\":120,\\\"max_x\\\":200,\\\"min_y\\\":40,\\\"max_y\\\":180,\\\"archetype\\\":\\\"overdrive_aura\\\",\\\"sprite_rim\\\":{\\\"intensity\\\":0.15}}]}\"}}"));
    check(p_diff.ok &&
          p_diff.root.find("result")->find("zones_changed")->bool_value == true,
        "Sprint 17 C diff_fx_scene detects pitch_zone sprite_rim deltas");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"set_pitch_zone\","
        "\"params\":{\"id\":\"z_lock\",\"min_x\":0,\"max_x\":10,\"min_y\":0,\"max_y\":10,\"archetype\":\"overdrive_aura\",\"sprite_rim\":{\"intensity\":0.5}}}"));
    check(p_lock.ok && p_lock.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 17 C Classic Original locks out set_pitch_zone sprite_rim with -32001");

    bridge.stop();
}

void test_sprint17_wave_d_lookdev_bundle_rpc_and_diff() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 17 D backend initializes cleanly");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());

    const ClassicJsonParseResult p_bad_name = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"look_bundle_name\":\"\"}}"));
    check(p_bad_name.ok && p_bad_name.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
        "Sprint 17 D empty look_bundle_name rejected with -32602");

    const ClassicJsonParseResult p_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"hd2d_look_bundle\\\":{\\\"name\\\":\\\"sunset_derby_look\\\",\\\"hd2d_camera_preset\\\":\\\"hd2d_diorama\\\",\\\"hd2d_camera\\\":{\\\"shadow_softness\\\":0.74,\\\"ambient_contrast\\\":1.22},\\\"sprite_rim\\\":{\\\"intensity\\\":0.70,\\\"angle_deg\\\":60.0},\\\"env_lighting\\\":{\\\"ambient_rig\\\":\\\"sunset_amber\\\",\\\"contrast_boost\\\":0.12}}}\"}}"));
    check(p_imp.ok && p_imp.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 17 D import_fx_scene_json accepts named hd2d_look_bundle");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 17 D bundle import applies cleanly");
    }
    check(ecs->effective_look_bundle_name() == "sunset_derby_look" &&
          std::abs(ecs->hd2d_camera().shadow_softness - 0.74f) < 1e-4f &&
          std::abs(ecs->sprite_rim().intensity - 0.70f) < 1e-4f &&
          ecs->ambient_light_rig().id == AmbientLightRigPresetId::sunset_amber,
        "Sprint 17 D ECS applies named bundle camera, rim, and env_lighting");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
    check(exp_res != nullptr &&
          exp_res->find("hd2d_look_bundle") != nullptr &&
          exp_res->find("hd2d_look_bundle")->find("name")->string_value == "sunset_derby_look" &&
          exp_res->find("hd2d_look_bundle")->find("env_lighting")->find("ambient_rig")->string_value == "sunset_amber",
        "Sprint 17 D export_fx_scene_json emits named hd2d_look_bundle");

    const std::string esc_same = agy::detail::escape_boss_pack_json_string(
        exp_res->find("json")->string_value);
    const ClassicJsonParseResult p_diff_same = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));
    const ClassicJsonParseResult p_diff_rename = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"hd2d_look_bundle\\\":{\\\"name\\\":\\\"night_cup_look\\\",\\\"hd2d_camera_preset\\\":\\\"hd2d_diorama\\\"}}\"}}"));
    check(p_diff_same.ok &&
          p_diff_same.root.find("result")->find("look_bundle_changed")->bool_value == false &&
          p_diff_same.root.find("result")->find("look_bundle_name_changed")->bool_value == false &&
          p_diff_rename.ok &&
          p_diff_rename.root.find("result")->find("look_bundle_changed")->bool_value == true &&
          p_diff_rename.root.find("result")->find("look_bundle_name_changed")->bool_value == true,
        "Sprint 17 D diff_fx_scene detects look_bundle_changed and look_bundle_name_changed accurately");

    // Atomic bad import rollback leaves active bundle intact.
    const ClassicJsonParseResult p_bad_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"hd2d_look_bundle\\\":{\\\"name\\\":\\\"bad\\\",\\\"unknown\\\":1}}\"}}"));
    check(p_bad_imp.ok && p_bad_imp.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
          ecs->effective_look_bundle_name() == "sunset_derby_look",
        "Sprint 17 D invalid hd2d_look_bundle fails atomically with -32602");

    // Classic Original lockout forces classic_flat export and returns -32001 on bundle import.
    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonParseResult p_lock_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" + esc_same + "}}"));
    check(p_lock_exp.ok &&
          p_lock_exp.root.find("result")->find("hd2d_look_bundle")->find("name")->string_value == "classic_flat" &&
          p_lock_imp.ok &&
          p_lock_imp.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 17 D Classic Original exports classic_flat bundle and locks out import with -32001");

    bridge.stop();
}

void test_sprint18_wave_a_dof_bloom_rpc_morph_diff_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 A backend initializes cleanly");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_replay_fx_recorder(rec.get());

    const char* bad_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"focal_y\":0.95}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"focal_band\":0.05}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"bloom_threshold\":0.20}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"bloom_knee\":0.60}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\",\"params\":{\"dof_bloom\":{}}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\",\"params\":{\"dof_bloom\":{\"focal_y\":0.25},\"focal_y\":0.75}}"
    };
    for (const char* req : bad_rpcs) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(req));
        check(p_bad.ok && p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 18 A rejects out-of-range or conflicting dof_bloom RPC with -32602");
    }

    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"morph_frames\":10,\"dof_strength\":0.82,"
        "\"dof_bloom\":{\"focal_y\":0.24,\"focal_band\":0.18,\"bloom_threshold\":0.42,\"bloom_knee\":0.36}}}"));
    check(p_dry.ok && p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          !is_dof_bloom_active(ecs->dof_bloom()) &&
          bridge.drain_commands().empty(),
        "Sprint 18 A dry_run validates dof_bloom morph without mutating ECS");

    const ClassicJsonParseResult p_morph = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"morph_frames\":10,\"dof_strength\":0.82,"
        "\"dof_bloom\":{\"focal_y\":0.24,\"focal_band\":0.18,\"bloom_threshold\":0.42,\"bloom_knee\":0.36}}}"));
    check(p_morph.ok && p_morph.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 18 A live timed dof_bloom morph accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 18 A dof_bloom morph command applies cleanly");
    }

    for (int f = 1; f <= 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
        ReplayFxObserveInputs in{};
        in.step_sequence = static_cast<std::uint64_t>(f);
        in.hd2d_preset_id = static_cast<std::uint8_t>(ecs->hd2d_camera_preset());
        in.hd2d_preset_custom = ecs->hd2d_camera_preset_is_custom();
        in.hd2d_dof_strength = ecs->hd2d_camera().dof_strength;
        const RenderDofBloomSpec& db = ecs->dof_bloom();
        (void)rec->record_if_triggered(in, true, &db);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->dof_bloom().focal_y - 0.24f) < 1e-4f &&
          std::abs(ecs->dof_bloom().focal_band - 0.18f) < 1e-4f &&
          std::abs(ecs->dof_bloom().bloom_threshold - 0.42f) < 1e-4f &&
          std::abs(ecs->dof_bloom().bloom_knee - 0.36f) < 1e-4f,
        "Sprint 18 A timed dof_bloom morph settles onto exact target");

    const ClassicJsonParseResult p_kf = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}"));
    const ClassicJsonValue* kf_arr = p_kf.ok && p_kf.root.find("result") != nullptr
        ? p_kf.root.find("result")->find("keyframes")
        : nullptr;
    check(kf_arr != nullptr && !kf_arr->array_value.empty() &&
          std::abs(kf_arr->array_value.back().find("hd2d_focal_y")->number_value - 0.24) < 0.01 &&
          std::abs(kf_arr->array_value.back().find("bloom_knee")->number_value - 0.36) < 0.01,
        "Sprint 18 A get_replay_fx_keyframes exposes hd2d_focal_y and bloom_knee");

    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* sum_db = p_sum.ok && p_sum.root.find("result") != nullptr
        ? p_sum.root.find("result")->find("dof_bloom")
        : nullptr;
    check(sum_db != nullptr &&
          sum_db->find("active")->bool_value == true &&
          std::abs(sum_db->find("focal_band")->number_value - 0.18) < 0.01 &&
          std::abs(sum_db->find("bloom_threshold")->number_value - 0.42) < 0.01,
        "Sprint 18 A get_ecs_entity_summary reports active dof_bloom metrics");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
    check(exp_res != nullptr &&
          exp_res->find("dof_bloom") != nullptr &&
          exp_res->find("hd2d_look_bundle")->find("dof_bloom") != nullptr &&
          std::abs(exp_res->find("hd2d_look_bundle")->find("dof_bloom")->find("focal_y")->number_value - 0.24) < 0.01,
        "Sprint 18 A export_fx_scene_json serializes dof_bloom top-level and inside hd2d_look_bundle");

    const std::string esc_same = agy::detail::escape_boss_pack_json_string(
        exp_res->find("json")->string_value);
    const ClassicJsonParseResult p_diff_same = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));
    const ClassicJsonParseResult p_diff_chg = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"dof_bloom\\\":{\\\"focal_y\\\":0.75,\\\"bloom_knee\\\":0.05}}\"}}"));
    check(p_diff_same.ok &&
          p_diff_same.root.find("result")->find("dof_bloom_changed")->bool_value == false &&
          p_diff_chg.ok &&
          p_diff_chg.root.find("result")->find("dof_bloom_changed")->bool_value == true &&
          p_diff_chg.root.find("result")->find("look_bundle_changed")->bool_value == true,
        "Sprint 18 A diff_fx_scene detects dof_bloom_changed accurately");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_rpc = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"set_hd2d_camera\",\"params\":{\"focal_y\":0.30}}"));
    const ClassicJsonParseResult p_lock_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    check(p_lock_rpc.ok && p_lock_rpc.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut &&
          p_lock_exp.ok &&
          p_lock_exp.root.find("result")->find("dof_bloom")->find("active")->bool_value == false &&
          std::abs(p_lock_exp.root.find("result")->find("dof_bloom")->find("focal_y")->number_value - 0.50) < 1e-4,
        "Sprint 18 A Classic Original locks out dof_bloom RPC (-32001) and exports neutral defaults");

    bridge.stop();
}

void test_sprint18_wave_b_color_grade_rpc_morph_diff_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 B backend initializes cleanly");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_replay_fx_recorder(rec.get());

    const char* bad_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"vignette_strength\":0.90}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"shadow_tint_r\":1.50}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"saturation\":2.50}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"contrast\":0.20}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\",\"params\":{\"color_grade\":{}}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\",\"params\":{\"color_grade\":{\"shadow_tint_rgb\":[0.2,0.4,0.8],\"shadow_tint_r\":0.9}}}",
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"set_hd2d_camera\",\"params\":{\"color_grade\":{\"vignette_strength\":0.25},\"vignette_strength\":0.60}}"
    };
    for (const char* req : bad_rpcs) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(req));
        check(p_bad.ok && p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 18 B rejects out-of-range or conflicting color_grade RPC with -32602");
    }

    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"morph_frames\":10,"
        "\"color_grade\":{\"vignette_strength\":0.48,\"shadow_tint_rgb\":[0.38,0.58,0.96],\"saturation\":1.38,\"contrast\":1.22}}}"));
    check(p_dry.ok && p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          !is_color_grade_active(ecs->color_grade()) &&
          bridge.drain_commands().empty(),
        "Sprint 18 B dry_run validates color_grade morph without mutating ECS");

    const ClassicJsonParseResult p_morph = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"morph_frames\":10,"
        "\"color_grade\":{\"vignette_strength\":0.48,\"shadow_tint_rgb\":[0.38,0.58,0.96],\"saturation\":1.38,\"contrast\":1.22}}}"));
    check(p_morph.ok && p_morph.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 18 B live timed color_grade morph accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 18 B color_grade morph command applies cleanly");
    }

    for (int f = 1; f <= 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
        ReplayFxObserveInputs in{};
        in.step_sequence = static_cast<std::uint64_t>(f);
        in.hd2d_preset_id = static_cast<std::uint8_t>(ecs->hd2d_camera_preset());
        in.hd2d_preset_custom = ecs->hd2d_camera_preset_is_custom();
        const RenderColorGradeSpec& cg = ecs->color_grade();
        (void)rec->record_if_triggered(in, true, nullptr, &cg);
    }
    check(!ecs->hd2d_camera_morph().active &&
          std::abs(ecs->color_grade().vignette_strength - 0.48f) < 1e-4f &&
          std::abs(ecs->color_grade().shadow_tint_r - 0.38f) < 1e-4f &&
          std::abs(ecs->color_grade().shadow_tint_g - 0.58f) < 1e-4f &&
          std::abs(ecs->color_grade().shadow_tint_b - 0.96f) < 1e-4f &&
          std::abs(ecs->color_grade().saturation - 1.38f) < 1e-4f &&
          std::abs(ecs->color_grade().contrast - 1.22f) < 1e-4f,
        "Sprint 18 B timed color_grade morph settles onto exact target");

    const ClassicJsonParseResult p_kf = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}"));
    const ClassicJsonValue* kf_arr = p_kf.ok && p_kf.root.find("result") != nullptr
        ? p_kf.root.find("result")->find("keyframes")
        : nullptr;
    check(kf_arr != nullptr && !kf_arr->array_value.empty() &&
          std::abs(kf_arr->array_value.back().find("hd2d_vignette_strength")->number_value - 0.48) < 0.01 &&
          std::abs(kf_arr->array_value.back().find("hd2d_color_saturation")->number_value - 1.38) < 0.01 &&
          std::abs(kf_arr->array_value.back().find("hd2d_color_contrast")->number_value - 1.22) < 0.01,
        "Sprint 18 B get_replay_fx_keyframes exposes color_grade metrics");

    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* sum_cg = p_sum.ok && p_sum.root.find("result") != nullptr
        ? p_sum.root.find("result")->find("color_grade")
        : nullptr;
    check(sum_cg != nullptr &&
          sum_cg->find("active")->bool_value == true &&
          std::abs(sum_cg->find("vignette_strength")->number_value - 0.48) < 0.01 &&
          std::abs(sum_cg->find("shadow_tint_b")->number_value - 0.96) < 0.01,
        "Sprint 18 B get_ecs_entity_summary reports active color_grade metrics");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
    check(exp_res != nullptr &&
          exp_res->find("color_grade") != nullptr &&
          exp_res->find("hd2d_look_bundle")->find("color_grade") != nullptr &&
          std::abs(exp_res->find("hd2d_look_bundle")->find("color_grade")->find("contrast")->number_value - 1.22) < 0.01,
        "Sprint 18 B export_fx_scene_json serializes color_grade top-level and inside hd2d_look_bundle");

    const std::string esc_same = agy::detail::escape_boss_pack_json_string(
        exp_res->find("json")->string_value);
    const ClassicJsonParseResult p_diff_same = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));
    const ClassicJsonParseResult p_diff_chg = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"color_grade\\\":{\\\"vignette_strength\\\":0.15,\\\"saturation\\\":0.70}}\"}}"));
    check(p_diff_same.ok &&
          p_diff_same.root.find("result")->find("color_grade_changed")->bool_value == false &&
          p_diff_chg.ok &&
          p_diff_chg.root.find("result")->find("color_grade_changed")->bool_value == true &&
          p_diff_chg.root.find("result")->find("look_bundle_changed")->bool_value == true,
        "Sprint 18 B diff_fx_scene detects color_grade_changed accurately");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_rpc = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"set_hd2d_camera\",\"params\":{\"vignette_strength\":0.30}}"));
    const ClassicJsonParseResult p_lock_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    check(p_lock_rpc.ok && p_lock_rpc.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut &&
          p_lock_exp.ok &&
          p_lock_exp.root.find("result")->find("color_grade")->find("active")->bool_value == false &&
          std::abs(p_lock_exp.root.find("result")->find("color_grade")->find("saturation")->number_value - 1.00) < 1e-4,
        "Sprint 18 B Classic Original locks out color_grade RPC (-32001) and exports neutral defaults");

    bridge.stop();
}

void test_sprint18_wave_c_atmosphere_rpc_morph_diff_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 C backend initializes cleanly");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    bridge.set_replay_fx_recorder(rec.get());

    const char* bad_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"sky_horizon_mix\":1.25}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"sun_shaft_intensity\":-0.05}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"sun_azimuth_deg\":400.0}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"weather_sheen\":1.35}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\",\"params\":{\"atmosphere\":{}}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\",\"params\":{\"atmosphere\":{\"sky_horizon_mix\":0.2},\"sky_horizon_mix\":0.7}}"
    };
    for (const char* req : bad_rpcs) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(req));
        check(p_bad.ok && p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 18 C rejects out-of-range or conflicting atmosphere RPC with -32602");
    }

    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"morph_frames\":10,"
        "\"atmosphere\":{\"sky_horizon_mix\":0.62,\"sun_shaft_intensity\":0.76,\"sun_azimuth_deg\":135.0,\"weather_sheen\":0.54}}}"));
    check(p_dry.ok && p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          !is_atmosphere_active(ecs->atmosphere()) &&
          bridge.drain_commands().empty(),
        "Sprint 18 C dry_run validates atmosphere morph without mutating ECS");

    const ClassicJsonParseResult p_morph = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"morph_frames\":10,"
        "\"atmosphere\":{\"sky_horizon_mix\":0.62,\"sun_shaft_intensity\":0.76,\"sun_azimuth_deg\":135.0,\"weather_sheen\":0.54}}}"));
    check(p_morph.ok && p_morph.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 18 C live timed atmosphere morph accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 18 C atmosphere morph command applies cleanly");
    }

    for (int f = 1; f <= 10; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
        ReplayFxObserveInputs in{};
        in.step_sequence = static_cast<std::uint64_t>(f);
        in.hd2d_preset_id = static_cast<std::uint8_t>(ecs->hd2d_camera_preset());
        in.hd2d_preset_custom = ecs->hd2d_camera_preset_is_custom();
        const RenderAtmosphereSpec& at = ecs->atmosphere();
        (void)rec->record_if_triggered(in, true, nullptr, nullptr, &at);
    }
    check(!ecs->hd2d_camera_morph_summary().active &&
          std::abs(ecs->atmosphere().sky_horizon_mix - 0.62f) < 1e-4f &&
          std::abs(ecs->atmosphere().sun_shaft_intensity - 0.76f) < 1e-4f &&
          std::abs(ecs->atmosphere().sun_azimuth_deg - 135.0f) < 1e-2f &&
          std::abs(ecs->atmosphere().weather_sheen - 0.54f) < 1e-4f,
        "Sprint 18 C timed atmosphere morph settles onto exact target");

    const ClassicJsonParseResult p_kf = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}"));
    const ClassicJsonValue* kf_arr = p_kf.ok && p_kf.root.find("result") != nullptr
        ? p_kf.root.find("result")->find("keyframes")
        : nullptr;
    check(kf_arr != nullptr && !kf_arr->array_value.empty() &&
          std::abs(kf_arr->array_value.back().find("hd2d_sky_horizon_mix")->number_value - 0.62) < 0.01 &&
          std::abs(kf_arr->array_value.back().find("hd2d_sun_shaft_intensity")->number_value - 0.76) < 0.01 &&
          std::abs(kf_arr->array_value.back().find("hd2d_sun_azimuth_deg")->number_value - 135.0) < 0.5 &&
          std::abs(kf_arr->array_value.back().find("hd2d_weather_sheen")->number_value - 0.54) < 0.01,
        "Sprint 18 C get_replay_fx_keyframes exposes atmosphere metrics");

    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* sum_at = p_sum.ok && p_sum.root.find("result") != nullptr
        ? p_sum.root.find("result")->find("atmosphere")
        : nullptr;
    check(sum_at != nullptr &&
          sum_at->find("active")->bool_value == true &&
          std::abs(sum_at->find("sky_horizon_mix")->number_value - 0.62) < 0.01 &&
          std::abs(sum_at->find("sun_azimuth_deg")->number_value - 135.0) < 0.5,
        "Sprint 18 C get_ecs_entity_summary reports active atmosphere metrics");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
    check(exp_res != nullptr &&
          exp_res->find("atmosphere") != nullptr &&
          exp_res->find("hd2d_look_bundle")->find("atmosphere") != nullptr &&
          std::abs(exp_res->find("hd2d_look_bundle")->find("atmosphere")->find("weather_sheen")->number_value - 0.54) < 0.01,
        "Sprint 18 C export_fx_scene_json serializes atmosphere top-level and inside hd2d_look_bundle");

    const std::string esc_same = agy::detail::escape_boss_pack_json_string(
        exp_res->find("json")->string_value);
    const ClassicJsonParseResult p_diff_same = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));
    const ClassicJsonParseResult p_diff_chg = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"atmosphere\\\":{\\\"sky_horizon_mix\\\":0.25,\\\"sun_azimuth_deg\\\":220.0}}\"}}"));
    check(p_diff_same.ok &&
          p_diff_same.root.find("result")->find("atmosphere_changed")->bool_value == false &&
          p_diff_chg.ok &&
          p_diff_chg.root.find("result")->find("atmosphere_changed")->bool_value == true &&
          p_diff_chg.root.find("result")->find("look_bundle_changed")->bool_value == true,
        "Sprint 18 C diff_fx_scene detects atmosphere_changed accurately");

    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_rpc = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"set_hd2d_camera\",\"params\":{\"sky_horizon_mix\":0.50}}"));
    const ClassicJsonParseResult p_lock_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    check(p_lock_rpc.ok && p_lock_rpc.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut &&
          p_lock_exp.ok &&
          p_lock_exp.root.find("result")->find("atmosphere")->find("active")->bool_value == false &&
          std::abs(p_lock_exp.root.find("result")->find("atmosphere")->find("sky_horizon_mix")->number_value - 0.00) < 1e-4,
        "Sprint 18 C Classic Original locks out atmosphere RPC (-32001) and exports neutral defaults");

    bridge.stop();
}

void test_sprint18_wave_d_look_bundle_presets_rpc_dual_backend_diff_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto sw = std::make_unique<SoftwareRenderBackend>();
    auto gl_fallback = std::make_unique<OpenGl33RenderBackend>();
    check(sw->initialize(128, 128, ClassicPixelFormat::rgba8888) &&
          gl_fallback->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 18 D dual backends initialize cleanly");
    (void)ecs->sprites().upsert(
        kBallEntityId, SpriteQuad{1u, 18.0f, 18.0f, 9.0f, 9.0f, 0xFFFFFFFFu, 0u, false, false, true});
    (void)ecs->transforms().upsert(kBallEntityId, Transform2D{64.0f, 64.0f, 1.0f, 1.0f, 0.0f, 0u});
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());

    // 1. -32602 validation for bad preset names, conflicts, control chars, and out-of-range overrides.
    const char* bad_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"tsubasa_hd2d_unknown\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"tsubasa_hd2d_noon\",\"look_bundle_name\":\"tsubasa_hd2d_rain_derby\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"hd2d_broadcast\",\"look_bundle_name\":\"tsubasa_hd2d_noon\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"look_bundle_name\":\"tsubasa_hd2d_noon\",\"weather_sheen\":1.8}}"
    };
    for (const char* req : bad_rpcs) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(req));
        check(p_bad.ok && p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 18 D rejects invalid/conflicting Look-Dev bundle preset RPC with -32602");
    }

    const ClassicJsonParseResult p_bad_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"hd2d_look_bundle\\\":{\\\"preset\\\":\\\"bad_bundle\\\"}}\"}}"));
    check(p_bad_imp.ok && p_bad_imp.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
        "Sprint 18 D rejects unknown bundle preset inside import_fx_scene_json with -32602");

    // 2. Snapshot pure 2D Classic baseline on both backends, then cycle named bundles via RPC & import.
    FrameScratchArena scratch(64u * 1024u);
    auto render_current_ecs = [&](IRenderBackend& be) -> std::vector<std::uint8_t> {
        scratch.begin_frame();
        RenderCommandList cmds(scratch);
        populate_render_commands(*ecs, cmds, 128, 128);
        check(be.execute(cmds) && be.present_surface() != nullptr,
            "Sprint 18 D executes populate_render_commands from RPC state");
        std::vector<std::uint8_t> px = be.present_surface()->pixels;
        scratch.end_frame();
        return px;
    };

    const std::vector<std::uint8_t> sw_pure = render_current_ecs(*sw);
    const std::vector<std::uint8_t> gl_pure = render_current_ecs(*gl_fallback);
    check(sw_pure == gl_pure, "Sprint 18 D SW and GL33 fallback match on pure 2D Classic baseline");

    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"preset\":\"tsubasa_hd2d_noon\"}}"));
    check(p_dry.ok && p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          p_dry.root.find("result")->find("look_bundle_name")->string_value == "tsubasa_hd2d_noon" &&
          !is_hd2d_camera_active(ecs->hd2d_camera()) &&
          bridge.drain_commands().empty(),
        "Sprint 18 D dry_run validates built-in Look-Dev bundle preset without mutating ECS");

    auto apply_and_capture = [&](const char* req_json, std::string_view expected_name) {
        const ClassicJsonParseResult p = parse_classic_json(bridge.process_json_rpc_line(req_json));
        check(p.ok && p.root.find("result") != nullptr &&
              p.root.find("result")->find("accepted")->bool_value == true,
            "Sprint 18 D applies named Look-Dev bundle RPC cleanly");
        for (const auto& cmd : bridge.drain_commands()) {
            check(apply_supervisory_command(cmd, *ecs, sw.get(), shader, false, disp.get()),
                "Sprint 18 D supervisory command applies onto ECS");
        }
        check(ecs->effective_look_bundle_name() == expected_name,
            "Sprint 18 D ECS effective_look_bundle_name matches selected preset");
        const std::vector<std::uint8_t> sw_px = render_current_ecs(*sw);
        const std::vector<std::uint8_t> gl_px = render_current_ecs(*gl_fallback);
        check(sw_px == gl_px, "Sprint 18 D SW and GL33 fallback produce identical snapshot for named preset");
        return sw_px;
    };

    const std::vector<std::uint8_t> px_noon = apply_and_capture(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"tsubasa_hd2d_noon\"}}",
        "tsubasa_hd2d_noon");
    const std::vector<std::uint8_t> px_night = apply_and_capture(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"set_hd2d_camera\",\"params\":{\"look_bundle_name\":\"tsubasa_hd2d_night_floodlight\"}}",
        "tsubasa_hd2d_night_floodlight");
    const std::vector<std::uint8_t> px_rain = apply_and_capture(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"hd2d_look_bundle\\\":{\\\"name\\\":\\\"tsubasa_hd2d_rain_derby\\\"}}\"}}",
        "tsubasa_hd2d_rain_derby");

    check(px_noon != sw_pure &&
          px_night != sw_pure &&
          px_rain != sw_pure &&
          px_noon != px_night &&
          px_noon != px_rain &&
          px_night != px_rain,
        "Sprint 18 D all 3 named Look-Dev bundle presets yield deterministic non-zero distinct visual deltas");

    // 3. export_fx_scene_json + diff_fx_scene round-trip, then restore classic_flat bit-for-bit.
    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const std::string esc_rain = agy::detail::escape_boss_pack_json_string(
        p_exp.root.find("result")->find("json")->string_value);
    const ClassicJsonParseResult p_diff_same = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_rain + "}}"));
    const ClassicJsonParseResult p_diff_noon = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"hd2d_look_bundle\\\":{\\\"name\\\":\\\"tsubasa_hd2d_noon\\\"}}\"}}"));
    check(p_diff_same.ok &&
          p_diff_same.root.find("result")->find("look_bundle_changed")->bool_value == false &&
          p_diff_noon.ok &&
          p_diff_noon.root.find("result")->find("look_bundle_changed")->bool_value == true &&
          p_diff_noon.root.find("result")->find("atmosphere_changed")->bool_value == true &&
          p_diff_noon.root.find("result")->find("color_grade_changed")->bool_value == true,
        "Sprint 18 D diff_fx_scene compares full Look-Dev bundle presets accurately");

    const std::vector<std::uint8_t> px_restore = apply_and_capture(
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"set_hd2d_camera\",\"params\":{\"look_bundle_name\":\"classic_flat\"}}",
        "classic_flat");
    check(px_restore == sw_pure,
        "Sprint 18 D look_bundle_name=classic_flat restores bit-exact 2D Classic output");

    // 4. Classic Original -32001 lockout blocks both set_hd2d_camera & import_fx_scene_json for bundles.
    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_set = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"set_hd2d_camera\",\"params\":{\"preset\":\"tsubasa_hd2d_noon\"}}"));
    const ClassicJsonParseResult p_lock_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":19,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":" + esc_rain + "}}"));
    check(p_lock_set.ok && p_lock_set.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut &&
          p_lock_imp.ok && p_lock_imp.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Sprint 18 D Classic Original locks out Look-Dev bundle preset RPCs and scene imports with -32001");

    bridge.stop();
}

void test_sprint19_wave_a_camera_track_rpc_diff_telemetry_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    check(backend->initialize(128, 128, ClassicPixelFormat::rgba8888),
        "Sprint 19 A backend initializes cleanly");
    ClassicShaderPreset shader{};

    SupervisoryBridge bridge(static_cast<std::uint16_t>(0u), false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());

    // 1. Atomic -32602 validation for malformed/conflicting camera_track & seek requests.
    const char* bad_rpcs[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track\":\"bad_beat\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track\":{}}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track_seek_frame\":10}}",
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track\":\"shot_dramatic_push\",\"camera_track_seek_frame\":60}}",
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track\":{\"beat\":\"kickoff_sweep\",\"seek_frame\":12},\"camera_track_seek_frame\":24}}",
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track\":{\"keyframes\":[{\"frame\":10,\"pitch_tilt_deg\":20.0},{\"frame\":5,\"pitch_tilt_deg\":25.0}]}}}"
    };
    for (const char* req : bad_rpcs) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(req));
        check(p_bad.ok && p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams,
            "Sprint 19 A rejects malformed/out-of-range/conflicting camera_track RPC with -32602");
    }

    // 2. dry_run validates camera_track without mutating ECS.
    const ClassicJsonParseResult p_dry = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"dry_run\":true,\"camera_track\":{\"beat\":\"kickoff_sweep\",\"seek_frame\":30}}}"));
    check(p_dry.ok && p_dry.root.find("result")->find("dry_run")->bool_value == true &&
          p_dry.root.find("result")->find("camera_track")->find("beat")->string_value == "kickoff_sweep" &&
          p_dry.root.find("result")->find("camera_track")->find("current_frame")->int_value == 30 &&
          ecs->camera_track().keyframe_count == 0u &&
          bridge.drain_commands().empty(),
        "Sprint 19 A dry_run validates camera_track without mutating ECS");

    // 3. Start kickoff_sweep beat via set_hd2d_camera, step 30 frames, verify get_telemetry & get_ecs_entity_summary & diff_fx_scene.
    const ClassicJsonParseResult p_start = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track\":\"kickoff_sweep\"}}"));
    check(p_start.ok && p_start.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 19 A accepts set_hd2d_camera camera_track beat");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 19 A camera_track command applies cleanly");
    }
    for (int f = 0; f < 30; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }
    check(ecs->camera_track_player().active &&
          ecs->camera_track_player().current_frame == 30u,
        "Sprint 19 A ECS advances camera_track accurately to frame 30");

    auto st = std::make_unique<MatchRuntimeState>();
    FrameScratchArena scratch(64u * 1024u);
    auto persistent = std::make_unique<MatchPersistentArena>(128u * 1024u);
    const SupervisoryTelemetrySnapshot snap = make_supervisory_telemetry_snapshot(
        *st, scratch, *persistent, *ecs, backend.get(), shader, 60.0, false);
    bridge.update_telemetry(snap);

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* tel_ct = p_tel.ok && p_tel.root.find("result") != nullptr
        ? p_tel.root.find("result")->find("camera_track")
        : nullptr;
    check(tel_ct != nullptr &&
          tel_ct->find("active")->bool_value == true &&
          tel_ct->find("beat")->string_value == "kickoff_sweep" &&
          tel_ct->find("current_frame")->int_value == 30,
        "Sprint 19 A get_telemetry exposes live camera_track player telemetry");

    const ClassicJsonParseResult p_sum = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"get_ecs_entity_summary\",\"params\":{}}"));
    const ClassicJsonValue* sum_ct = p_sum.ok && p_sum.root.find("result") != nullptr
        ? p_sum.root.find("result")->find("camera_track")
        : nullptr;
    check(sum_ct != nullptr &&
          sum_ct->find("active")->bool_value == true &&
          sum_ct->find("beat")->string_value == "kickoff_sweep" &&
          sum_ct->find("current_frame")->int_value == 30,
        "Sprint 19 A get_ecs_entity_summary reports active camera_track state");

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* exp_res = p_exp.ok ? p_exp.root.find("result") : nullptr;
    check(exp_res != nullptr && exp_res->find("camera_track") != nullptr &&
          exp_res->find("camera_track")->find("current_frame")->int_value == 30,
        "Sprint 19 A export_fx_scene_json exports active camera_track state");

    const std::string esc_same = agy::detail::escape_boss_pack_json_string(
        exp_res->find("json")->string_value);
    const ClassicJsonParseResult p_diff_same = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" + esc_same + "}}"));
    const ClassicJsonParseResult p_diff_chg = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"camera_track\\\":{\\\"beat\\\":\\\"goal_orbit_celebration\\\",\\\"seek_frame\\\":45}}\"}}"));
    check(p_diff_same.ok &&
          p_diff_same.root.find("result")->find("camera_track_changed")->bool_value == false &&
          p_diff_chg.ok &&
          p_diff_chg.root.find("result")->find("camera_track_changed")->bool_value == true &&
          p_diff_chg.root.find("result")->find("look_bundle_changed")->bool_value == true,
        "Sprint 19 A diff_fx_scene detects camera_track_changed accurately");

    // 4. Instant seek RPC & import_fx_scene_json & reset_fx_scene.
    const ClassicJsonParseResult p_seek = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track_seek_frame\":65}}"));
    check(p_seek.ok && p_seek.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 19 A camera_track_seek_frame RPC accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 19 A seek command applies cleanly");
    }
    check(ecs->camera_track_player().current_frame == 65u,
        "Sprint 19 A seek moves track cursor cleanly to frame 65");

    const ClassicJsonParseResult p_reset = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"reset_fx_scene\",\"params\":{}}"));
    check(p_reset.ok, "Sprint 19 A reset_fx_scene accepted");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 19 A reset_fx_scene applies cleanly");
    }
    check(!ecs->camera_track_player().active && ecs->camera_track().keyframe_count == 0u,
        "Sprint 19 A reset_fx_scene clears active camera_track cleanly");

    const ClassicJsonParseResult p_imp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":19,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"camera_track\\\":{\\\"beat\\\":\\\"halftime_crane\\\",\\\"seek_frame\\\":60}}\"}}"));
    check(p_imp.ok && p_imp.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 19 A import_fx_scene_json accepts camera_track cleanly");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 19 A imported camera_track applies cleanly");
    }
    check(ecs->camera_track_player().beat_id == Hd2dCameraTrackBeatId::halftime_crane &&
          ecs->camera_track_player().current_frame == 60u,
        "Sprint 19 A imported camera_track initializes at requested seek_frame");

    // 5. Classic Original lockout returns -32001 and masks telemetry/export camera_track cleanly.
    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_rpc = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"set_hd2d_camera\",\"params\":{\"camera_track\":\"shot_dramatic_push\"}}"));
    const ClassicJsonParseResult p_lock_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":21,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonParseResult p_lock_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":22,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    check(p_lock_rpc.ok && p_lock_rpc.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut &&
          p_lock_tel.ok &&
          p_lock_tel.root.find("result")->find("camera_track")->find("active")->bool_value == false &&
          p_lock_tel.root.find("result")->find("camera_track")->find("beat")->string_value == "none" &&
          p_lock_exp.ok &&
          p_lock_exp.root.find("result")->find("camera_track")->find("active")->bool_value == false &&
          p_lock_exp.root.find("result")->find("camera_track")->find("beat")->string_value == "none",
        "Sprint 19 A Classic Original locks out camera_track (-32001) and masks telemetry/export cleanly");

    bridge.stop();
}

void test_sprint19_wave_b_boss_camera_track_rpc_export_diff_and_lockout() {
    auto ecs = std::make_unique<PresentationEcsWorld>();
    auto disp = std::make_unique<agy::BossEventRuleDispatcher>();
    auto backend = std::make_unique<SoftwareRenderBackend>();
    ClassicShaderPreset shader = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    SupervisoryBridge bridge(0u, false);
    bridge.set_original_rules_locked(false);
    bridge.set_presentation_ecs(ecs.get());
    bridge.set_boss_event_dispatcher(disp.get());
    check(bridge.start(), "Sprint 19 B bridge starts cleanly");

    // 1. Invalid rule camera_track_beat / conflicts fail atomically with -32602.
    const char* bad_imports[] = {
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[{\\\"event_kind\\\":\\\"goal_scored\\\",\\\"archetype\\\":\\\"overdrive_aura\\\",\\\"camera_track_beat\\\":\\\"bad_beat\\\"}]}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[{\\\"event_kind\\\":\\\"goal_scored\\\",\\\"archetype\\\":\\\"overdrive_aura\\\",\\\"camera_track_blend_frames\\\":500,\\\"camera_track_beat\\\":\\\"kickoff_sweep\\\"}]}\"}}",
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[{\\\"event_kind\\\":\\\"goal_scored\\\",\\\"archetype\\\":\\\"overdrive_aura\\\",\\\"camera_track_beat\\\":\\\"kickoff_sweep\\\",\\\"camera_track\\\":\\\"halftime_crane\\\"}]}\"}}"
    };
    for (const char* bad : bad_imports) {
        const ClassicJsonParseResult p_bad = parse_classic_json(bridge.process_json_rpc_line(bad));
        check(p_bad.ok &&
              p_bad.root.find("error") != nullptr &&
              p_bad.root.find("error")->find("code")->int_value == kJsonRpcInvalidParams &&
              disp->rule_count() == 0u,
            "Sprint 19 B invalid rule camera_track_beat rejects atomically with -32602");
    }

    // 2. Import valid boss camera_track rules via import_fx_scene_json.
    const std::string imp_req =
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":["
        "{\\\"id\\\":\\\"b_goal\\\",\\\"event_kind\\\":\\\"goal_scored\\\",\\\"archetype\\\":\\\"night_championship\\\",\\\"priority\\\":45,\\\"cooldown_frames\\\":0,\\\"camera_track_beat\\\":\\\"goal_orbit_celebration\\\",\\\"camera_track_blend_frames\\\":8},"
        "{\\\"id\\\":\\\"b_shot\\\",\\\"event_kind\\\":\\\"special_shot\\\",\\\"archetype\\\":\\\"floodlight_surge\\\",\\\"priority\\\":10,\\\"cooldown_frames\\\":0,\\\"camera_track_beat\\\":\\\"shot_dramatic_push\\\"}"
        "]}\"}}";
    const ClassicJsonParseResult p_imp = parse_classic_json(bridge.process_json_rpc_line(imp_req));
    check(p_imp.ok && p_imp.root.find("result")->find("accepted")->bool_value == true,
        "Sprint 19 B import_fx_scene_json accepts rules with camera_track_beat cleanly");
    for (const auto& cmd : bridge.drain_commands()) {
        check(apply_supervisory_command(cmd, *ecs, backend.get(), shader, false, disp.get()),
            "Sprint 19 B applies imported boss camera track rules cleanly");
    }
    check(disp->rule_count() == 2u &&
          disp->rules()[0].has_camera_track_beat &&
          disp->rules()[0].camera_track_beat == Hd2dCameraTrackBeatId::goal_orbit_celebration &&
          disp->rules()[0].camera_track_blend_frames == 8u,
        "Sprint 19 B imported dispatcher preserves rule camera_track_beat and blend frames");

    // 3. Fire goal_scored event -> auto triggers camera_track_beat & exposes in telemetry + export + diff.
    SimPresentationEvent ev_goal{};
    ev_goal.kind = SimPresentationEventKind::goal_scored;
    ev_goal.intensity = 1.8f;
    agy::BossMomentBannerText banner{};
    check(disp->evaluate_events(&ev_goal, 1u, 1u, *ecs, kBallEntityId, true, &banner) == 1u,
        "Sprint 19 B evaluates goal_scored rule cleanly");
    for (int f = 0; f < 4; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }

    const ClassicJsonParseResult p_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    const ClassicJsonValue* tel_ct = r_tel != nullptr ? r_tel->find("camera_track") : nullptr;
    const ClassicJsonValue* tel_rd = r_tel != nullptr ? r_tel->find("rule_diagnostics") : nullptr;
    check(tel_ct != nullptr &&
          tel_ct->find("active")->bool_value == true &&
          tel_ct->find("beat")->string_value == "goal_orbit_celebration" &&
          tel_ct->find("current_frame")->int_value == 4 &&
          tel_ct->find("triggered_by_boss")->bool_value == true &&
          tel_ct->find("triggered_rule_id")->string_value == "b_goal" &&
          tel_ct->find("priority")->int_value == 45 &&
          tel_ct->find("blend_frames_total")->int_value == 8 &&
          tel_ct->find("blend_frames_remaining")->int_value == 4 &&
          tel_rd != nullptr &&
          tel_rd->find("camera_track_triggers")->int_value == 1 &&
          tel_rd->find("last_camera_track_beat")->string_value == "goal_orbit_celebration" &&
          tel_rd->find("last_camera_track_rule_id")->string_value == "b_goal" &&
          tel_rd->find("last_camera_track_priority")->int_value == 45 &&
          tel_rd->find("last_camera_track_blend_frames")->int_value == 8,
        "Sprint 19 B get_telemetry surfaces live boss camera_track metadata and rule_diagnostics");

    // Step past 30-frame weather crossfade while goal_orbit_celebration (120 frames) stays active for lossless export/diff parity.
    for (int f = 4; f < 40; ++f) {
        ecs->step_presentation(1.0f / 60.0f);
    }

    const ClassicJsonParseResult p_exp = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"export_fx_scene_json\",\"params\":{}}"));
    const ClassicJsonValue* r_exp = p_exp.ok ? p_exp.root.find("result") : nullptr;
    const std::string exported_json = r_exp != nullptr ? r_exp->find("json")->string_value : std::string{};
    check(r_exp != nullptr &&
          r_exp->find("camera_track")->find("triggered_by_boss")->bool_value == true &&
          r_exp->find("camera_track")->find("triggered_rule_id")->string_value == "b_goal" &&
          exported_json.find("\"camera_track_beat\":\"goal_orbit_celebration\"") != std::string::npos,
        "Sprint 19 B export_fx_scene_json exposes rule camera_track_beat and active boss track metadata");

    // Self-diff of exported JSON must produce digest_match:true, rules_changed:false, camera_track_changed:false!
    const std::string self_diff_raw = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(exported_json) + "}}");
    const ClassicJsonParseResult p_self_diff = parse_classic_json(self_diff_raw);
    const ClassicJsonValue* r_sd = p_self_diff.ok ? p_self_diff.root.find("result") : nullptr;
    if (r_sd == nullptr ||
        !r_sd->find("digest_match")->bool_value ||
        r_sd->find("rules_changed")->bool_value ||
        r_sd->find("camera_track_changed")->bool_value) {
        std::cerr << "[SELF_DIFF_DIAG] " << self_diff_raw << "\n";
    }
    check(r_sd != nullptr &&
          r_sd->find("digest_match")->bool_value == true &&
          r_sd->find("rules_changed")->bool_value == false &&
          r_sd->find("camera_track_changed")->bool_value == false,
        "Sprint 19 B diff_fx_scene confirms lossless round-trip parity with live ECS and rules");

    // Candidate differing in rule camera_track_beat reports rules_changed:true!
    const std::string alt_json =
        "{\"schema_version\":1,\"rules\":["
        "{\"id\":\"b_goal\",\"event_kind\":\"goal_scored\",\"archetype\":\"night_championship\",\"priority\":45,\"cooldown_frames\":0,\"camera_track_beat\":\"halftime_crane\",\"camera_track_blend_frames\":8},"
        "{\"id\":\"b_shot\",\"event_kind\":\"special_shot\",\"archetype\":\"floodlight_surge\",\"priority\":10,\"cooldown_frames\":0,\"camera_track_beat\":\"shot_dramatic_push\"}"
        "]}";
    const ClassicJsonParseResult p_alt_diff = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":" +
        escape_rpc_string(alt_json) + "}}"));
    const ClassicJsonValue* r_ad = p_alt_diff.ok ? p_alt_diff.root.find("result") : nullptr;
    check(r_ad != nullptr && r_ad->find("rules_changed")->bool_value == true,
        "Sprint 19 B diff_fx_scene detects rule camera_track_beat changes cleanly");

    // 4. Classic Original masks telemetry & locks out mutations with -32001.
    bridge.set_original_rules_locked(true);
    const ClassicJsonParseResult p_lock_imp = parse_classic_json(bridge.process_json_rpc_line(imp_req));
    const ClassicJsonParseResult p_lock_tel = parse_classic_json(bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* r_lt = p_lock_tel.ok ? p_lock_tel.root.find("result") : nullptr;
    check(p_lock_imp.ok &&
          p_lock_imp.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut &&
          r_lt != nullptr &&
          r_lt->find("camera_track")->find("triggered_by_boss")->bool_value == false &&
          r_lt->find("camera_track")->find("beat")->string_value == "none" &&
          r_lt->find("rule_diagnostics")->find("camera_track_triggers")->int_value == 0 &&
          r_lt->find("rule_diagnostics")->find("last_camera_track_beat")->string_value == "none" &&
          r_lt->find("rule_diagnostics")->find("last_camera_track_rule_id")->string_value == "none",
        "Sprint 19 B Classic Original returns -32001 and masks boss camera_track telemetry cleanly");

    bridge.stop();
}

} // namespace

int main() {
    try {
        test_original_rules_lockout_and_rebirth_commands();
        test_loopback_tcp_streaming_and_telemetry();
        test_frame_profiler_rolling_history_and_reload_mod_pack_rpc();
        test_custom_shader_rpc_and_recent_sim_events_telemetry();
        test_get_event_trace_timeline_and_since_sequence();
        test_get_foundation_manifest_rpc();
        test_get_replay_fx_keyframes_rpc();
        test_camera_director_override_rpc();
        test_inspect_ecs_entities_and_reset_fx_scene_rpc();
        test_get_active_shader_uniforms_rpc();
        test_list_emitter_profiles_and_trigger_particle_emitter_rpc();
        test_pitch_zone_rpcs_and_original_lockout();
        test_export_fx_scene_json_and_telemetry_fields();
        test_import_fx_scene_json_atomic_and_roundtrip();
        test_set_render_layers_rpc_telemetry_and_reset_fx_scene();
        test_export_replay_fx_json_rpc();
        test_peak_telemetry_reset_profiler_metrics_and_list_mod_shaders();
        test_fx_scene_digest_atomic_import_rollback_and_manifest_presets();
        test_get_ecs_entity_summary_rpc_diagnostics();
        test_dry_run_scene_shader_and_reload_validation();
        test_end_to_end_sprint9_showcase_workflow();
        test_trigger_emitter_overrides_and_enriched_entity_summary();
        test_universal_dry_run_spot_light_weather_and_emitter_parity();
        test_replay_fx_window_filtering_and_set_shader_uniforms();
        test_multi_pack_reload_mod_pack_atomic_rollback_and_digest_invariance();
        test_incremental_export_replay_fx_cursor_parity_across_shader_and_rollback();
        test_pool_eviction_telemetry_and_camera_director_dry_run_parity();
        test_sprint12_wave_b_weather_crossfade_and_lighting_dry_run_parity();
        test_sprint12_wave_c_universal_dry_run_and_add_pitch_zone_parity();
        test_sprint12_wave_d_all_22_mutation_rpcs_dry_run_matrix();
        test_sprint13_wave_a_arena_high_water_and_diff_fx_scene_rpc();
        test_sprint13_wave_b_rule_preemption_telemetry_exposure();
        test_sprint13_wave_c_stage_cache_and_hot_reload_telemetry_exposure();
        test_sprint13_wave_d_combined_telemetry_and_diff_symmetry();
        test_sprint14_wave_a_shader_morph_rpc_bounds_and_telemetry();
        test_sprint14_wave_b_env_rig_rpc_diff_and_roundtrip();
        test_sprint14_wave_c_zone_rig_morph_rpc_and_diff();
        test_sprint14_wave_d_hd2d_camera_rpc_and_telemetry();
        test_sprint15_wave_a_hd2d_camera_scene_export_import_diff_roundtrip();
        test_sprint15_wave_b_hd2d_fog_shadow_and_zone_camera_rpc();
        test_sprint15_wave_c_hd2d_camera_morph_rpc_and_diff();
        test_sprint15_wave_d_presets_and_event_trace_parity();
        test_sprint16_wave_a_preset_persistence_and_atomic_rollback();
        test_sprint16_wave_b_zone_presets_shadow_count_and_diff();
        test_sprint16_wave_c_hd2d_replay_keyframes_rpc_and_lockout();
        test_sprint17_wave_a_shadow_softness_and_contrast_rpc();
        test_sprint17_wave_b_sprite_rim_rpc_and_diff();
        test_sprint17_wave_c_timed_rim_morph_replay_fx_rpc();
        test_sprint17_wave_d_lookdev_bundle_rpc_and_diff();
        test_sprint18_wave_a_dof_bloom_rpc_morph_diff_and_lockout();
        test_sprint18_wave_b_color_grade_rpc_morph_diff_and_lockout();
        test_sprint18_wave_c_atmosphere_rpc_morph_diff_and_lockout();
        test_sprint18_wave_d_look_bundle_presets_rpc_dual_backend_diff_and_lockout();
        test_sprint19_wave_a_camera_track_rpc_diff_telemetry_and_lockout();
        test_sprint19_wave_b_boss_camera_track_rpc_export_diff_and_lockout();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
