#include "captain/supervisory_bridge.hpp"

#include <chrono>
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
    const std::string boss_bad = bridge.process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"trigger_boss_moment\","
        "\"params\":{\"archetype\":\"unknown_mode\"}}");
    check(env_ok.find("\"accepted\":true") != std::string::npos &&
          light_ok.find("\"accepted\":true") != std::string::npos &&
          burst_ok.find("\"accepted\":true") != std::string::npos &&
          shader_ok.find("\"accepted\":true") != std::string::npos &&
          boss_ok.find("\"archetype\":\"keeper_iron_wall\"") != std::string::npos &&
          boss_ok.find("\"ar_is_rtl\":true") != std::string::npos &&
          boss_bad.find("-32602") != std::string::npos,
        "Rebirth mode accepts lighting, point light, particle burst, shader, and trigger_boss_moment RPC");

    const std::vector<SupervisoryCommand> cmds = bridge.drain_commands();
    check(cmds.size() == 5u, "five supervisory commands queued");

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

} // namespace

int main() {
    try {
        test_original_rules_lockout_and_rebirth_commands();
        test_loopback_tcp_streaming_and_telemetry();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
