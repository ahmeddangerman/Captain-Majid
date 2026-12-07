// captain-online-relay: standalone CMJNET01 UDP relay broker CLI.
//
// Wraps captain::online::OnlineUdpRelayBroker (invited rooms, random matchmaking via
// OnlineMatchmakingDirectory, anti-spoof forwarding, idle/silent-timeout cleanup).
// All OS socket handling lives inside classic_online_transport.cpp (ws2_32 on _WIN32,
// BSD sockets elsewhere); this translation unit never touches a socket header.
//
// Exit codes: 0 ok, 1 smoke self-check failed, 2 usage error, 3 bind failed.
//
// Honest limits: the current transport binds 127.0.0.1 only (OnlineUdpSocket::open_localhost),
// and the broker's room table is a fixed 16-session pool, so --max-rooms is a soft cap that is
// validated against that pool and reported as "over_cap" in status output.

#include "captain/classic_online_protocol.hpp"
#include "captain/classic_online_transport.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <thread>

// ---------------------------------------------------------------------------------------------
// Heap-allocation probe used to prove the relay loop (live and smoke) is allocation-free.
// ---------------------------------------------------------------------------------------------
namespace {
std::uint64_t g_heap_allocs = 0u;
bool g_track_heap = false;
} // namespace

#if defined(_MSC_VER)
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new(std::size_t size) {
    if (g_track_heap) {
        ++g_heap_allocs;
    }
    if (void* p = std::malloc(size == 0u ? 1u : size)) {
        return p;
    }
    throw std::bad_alloc();
}

#if defined(_MSC_VER)
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {

using namespace captain::online;

constexpr std::uint16_t kDefaultPort = 27020u;
constexpr std::uint64_t kIdleTimeoutMs = 120000u;
constexpr std::uint64_t kSilentTimeoutMs = 15000u;
constexpr std::uint64_t kMaintenanceIntervalMs = 250u;

std::atomic<bool> g_stop_requested{false};

extern "C" void relay_signal_handler(int) { g_stop_requested.store(true); }

struct Options {
    std::uint16_t port = kDefaultPort;
    std::uint32_t max_rooms = static_cast<std::uint32_t>(kOnlineMaxRelaySessions);
    std::uint64_t status_interval_ms = 0u;
    std::uint64_t stop_after_ms = 0u;
    bool json_status = false;
    bool smoke = false;
    bool help = false;
};

void print_usage() {
    std::puts(
        "captain-online-relay [options]\n"
        "  --port <N>                UDP port to bind on 127.0.0.1 (default 27020, 0 = ephemeral)\n"
        "  --max-rooms <N>           soft room cap 1..16 (broker pool is fixed at 16 sessions)\n"
        "  --status-interval-ms <N>  print a status line every N ms (0 = off)\n"
        "  --stop-after-ms <N>       exit cleanly after N ms (0 = run until Ctrl+C)\n"
        "  --json-status             emit status as one-line JSON (also for the final status)\n"
        "  --smoke-self-check        offline localhost room + 2P join + input echo + teardown\n"
        "  --help                    show this help\n"
        "Exit codes: 0 ok, 1 self-check failed, 2 usage error, 3 bind failed.");
}

bool parse_u64(const char* text, std::uint64_t max_value, std::uint64_t& out) {
    if (text == nullptr || *text == '\0') {
        return false;
    }
    std::uint64_t v = 0u;
    for (const char* p = text; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') {
            return false;
        }
        v = v * 10u + static_cast<std::uint64_t>(*p - '0');
        if (v > max_value) {
            return false;
        }
    }
    out = v;
    return true;
}

// Accepts "--flag value" and "--flag=value".
bool take_value(int argc, char** argv, int& i, const char* flag, const char*& value) {
    const std::size_t n = std::strlen(flag);
    if (std::strncmp(argv[i], flag, n) != 0) {
        return false;
    }
    if (argv[i][n] == '=') {
        value = argv[i] + n + 1u;
        return true;
    }
    if (argv[i][n] == '\0') {
        if (i + 1 >= argc) {
            value = nullptr;
            return true;
        }
        value = argv[++i];
        return true;
    }
    return false;
}

bool parse_options(int argc, char** argv, Options& opt) {
    for (int i = 1; i < argc; ++i) {
        const char* v = nullptr;
        std::uint64_t n = 0u;
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            opt.help = true;
        } else if (std::strcmp(argv[i], "--json-status") == 0) {
            opt.json_status = true;
        } else if (std::strcmp(argv[i], "--smoke-self-check") == 0) {
            opt.smoke = true;
        } else if (take_value(argc, argv, i, "--port", v)) {
            if (!parse_u64(v, 65535u, n)) {
                std::fprintf(stderr, "error: --port needs 0..65535\n");
                return false;
            }
            opt.port = static_cast<std::uint16_t>(n);
        } else if (take_value(argc, argv, i, "--max-rooms", v)) {
            if (!parse_u64(v, kOnlineMaxRelaySessions, n) || n == 0u) {
                std::fprintf(stderr, "error: --max-rooms needs 1..%u\n",
                             static_cast<unsigned>(kOnlineMaxRelaySessions));
                return false;
            }
            opt.max_rooms = static_cast<std::uint32_t>(n);
        } else if (take_value(argc, argv, i, "--status-interval-ms", v)) {
            if (!parse_u64(v, 86400000u, n)) {
                std::fprintf(stderr, "error: --status-interval-ms needs 0..86400000\n");
                return false;
            }
            opt.status_interval_ms = n;
        } else if (take_value(argc, argv, i, "--stop-after-ms", v)) {
            if (!parse_u64(v, 604800000u, n)) {
                std::fprintf(stderr, "error: --stop-after-ms needs 0..604800000\n");
                return false;
            }
            opt.stop_after_ms = n;
        } else {
            std::fprintf(stderr, "error: unknown argument '%s'\n", argv[i]);
            return false;
        }
    }
    return true;
}

std::uint64_t steady_ms() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

// -------------------------------------------------------------------------------------------
// Status output (fixed stack buffers only, no heap).
// -------------------------------------------------------------------------------------------
void print_status(const OnlineUdpRelayBroker& broker, const Options& opt, std::uint64_t uptime_ms,
                  std::uint64_t loop_allocs, const char* tag) {
    std::array<char, 768> broker_json{};
    std::size_t len = 0u;
    if (!export_relay_broker_json(broker, broker_json.data(), broker_json.size(), len)) {
        std::snprintf(broker_json.data(), broker_json.size(), "{}");
    }
    const unsigned active = static_cast<unsigned>(broker.active_session_count());
    const bool over_cap = active > opt.max_rooms;
    if (opt.json_status) {
        std::printf(
            "{\"tool\":\"captain-online-relay\",\"event\":\"%s\",\"uptime_ms\":%llu,"
            "\"max_rooms\":%u,\"over_cap\":%s,\"loop_heap_allocs\":%llu,\"broker\":%s}\n",
            tag, static_cast<unsigned long long>(uptime_ms), static_cast<unsigned>(opt.max_rooms),
            over_cap ? "true" : "false", static_cast<unsigned long long>(loop_allocs),
            broker_json.data());
    } else {
        std::printf("[relay] %s uptime=%llums rooms=%u/%u over_cap=%s loop_heap_allocs=%llu %s\n", tag,
                    static_cast<unsigned long long>(uptime_ms), active,
                    static_cast<unsigned>(opt.max_rooms), over_cap ? "yes" : "no",
                    static_cast<unsigned long long>(loop_allocs), broker_json.data());
    }
    std::fflush(stdout);
}

int run_relay(const Options& opt) {
    auto broker = std::make_unique<OnlineUdpRelayBroker>();
    if (!broker->bind_localhost(opt.port)) {
        std::fprintf(stderr, "error: could not bind UDP 127.0.0.1:%u\n", static_cast<unsigned>(opt.port));
        return 3;
    }
    std::signal(SIGINT, relay_signal_handler);
    std::signal(SIGTERM, relay_signal_handler);

    if (opt.json_status) {
        std::printf("{\"tool\":\"captain-online-relay\",\"event\":\"listening\",\"port\":%u,"
                    "\"max_rooms\":%u}\n",
                    static_cast<unsigned>(broker->bound_port()), static_cast<unsigned>(opt.max_rooms));
    } else {
        std::printf("[relay] listening udp=127.0.0.1:%u max_rooms=%u\n",
                    static_cast<unsigned>(broker->bound_port()), static_cast<unsigned>(opt.max_rooms));
    }
    std::fflush(stdout);

    const std::uint64_t start_ms = steady_ms();
    std::uint64_t next_maintenance = 0u;
    std::uint64_t next_status = opt.status_interval_ms;
    std::uint64_t loop_allocs = 0u;

    g_heap_allocs = 0u;
    g_track_heap = true;
    while (!g_stop_requested.load()) {
        const std::uint64_t now = steady_ms() - start_ms;
        const std::size_t handled = broker->poll_and_relay(now);
        const std::size_t formed = broker->tick_matchmaking_and_notify(now);
        if (now >= next_maintenance) {
            (void)broker->expire_idle_sessions(now, kIdleTimeoutMs);
            (void)broker->detect_silent_timeouts(now, kSilentTimeoutMs);
            next_maintenance = now + kMaintenanceIntervalMs;
        }
        if (opt.status_interval_ms != 0u && now >= next_status) {
            loop_allocs = g_heap_allocs;
            g_track_heap = false;
            print_status(*broker, opt, now, loop_allocs, "status");
            g_track_heap = true;
            next_status = now + opt.status_interval_ms;
        }
        if (opt.stop_after_ms != 0u && now >= opt.stop_after_ms) {
            break;
        }
        if (handled == 0u && formed == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    g_track_heap = false;
    loop_allocs = g_heap_allocs;
    print_status(*broker, opt, steady_ms() - start_ms, loop_allocs, "final");
    broker->close();
    return 0;
}


// -------------------------------------------------------------------------------------------
// --smoke-self-check: offline localhost room creation + 2P join + input echo + clean teardown.
// Deterministic: fixed uids/seeds/sequence numbers, tick counter instead of wall clock.
// Everything between g_track_heap on/off must stay allocation-free.
// -------------------------------------------------------------------------------------------
constexpr unsigned kSmokeEchoFrames = 32u;
constexpr unsigned kSmokePumpLimit = 3000u;

struct SmokeReport {
    bool ok = false;
    const char* failure = "none";
    unsigned echoes = 0u;
    unsigned seats_joined = 0u;
    unsigned sessions_after_teardown = 99u;
    std::uint64_t rooms_created = 0u;
    std::uint64_t packets_forwarded = 0u;
    std::uint64_t spoofed_rejected = 0u;
    std::uint64_t corrupt_rejected = 0u;
    std::uint64_t loop_heap_allocs = 0u;
};

bool smoke_pump_until(OnlineUdpRelayBroker& broker, OnlineUdpSocket& rx, std::uint64_t& tick,
                      OnlineWireFrame& out, OnlineIpEndpoint& from) {
    for (unsigned i = 0u; i < kSmokePumpLimit; ++i) {
        (void)broker.poll_and_relay(++tick);
        if (rx.poll_recv(out, from)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

bool smoke_send_input(OnlineUdpSocket& tx, const OnlineIpEndpoint& relay, OnlineSeat seat,
                      std::uint64_t session_id, std::uint32_t frame, std::uint32_t sequence) {
    OnlineRedundantInputPayload p{};
    p.latest_frame = frame;
    p.ack_confirmed_frame = 0u;
    p.sender_seat = seat;
    p.sample_count = 1u;
    p.samples[0] = OnlineInputButtons{static_cast<std::uint8_t>((frame * 7u) & 0xFFu),
                                      static_cast<std::uint8_t>((frame & 1u) << 4u)};
    std::array<std::uint8_t, 32> enc{};
    std::uint16_t enc_size = 0u;
    if (!encode_redundant_input_payload(p, enc.data(), enc.size(), enc_size)) {
        return false;
    }
    OnlineWireFrame wf{};
    if (!encode_wire_packet(OnlinePacketType::redundant_input, 0u, seat, session_id, sequence,
                            enc.data(), enc_size, wf)) {
        return false;
    }
    return tx.send_frame(relay, wf);
}

bool smoke_check_input(const OnlineWireFrame& rx, OnlineSeat seat, std::uint64_t session_id,
                       std::uint32_t frame) {
    OnlineDecodedPacket dec{};
    if (decode_wire_packet(rx.bytes.data(), rx.size, dec) != OnlineWireStatus::ok) {
        return false;
    }
    if (dec.header.type != OnlinePacketType::redundant_input || dec.header.sender_seat != seat ||
        dec.header.session_id != session_id) {
        return false;
    }
    OnlineRedundantInputPayload p{};
    if (!decode_redundant_input_payload(dec.payload.data(), dec.header.payload_size, p)) {
        return false;
    }
    return p.latest_frame == frame && p.sample_count == 1u && p.sender_seat == seat &&
           p.samples[0].held == static_cast<std::uint8_t>((frame * 7u) & 0xFFu) &&
           p.samples[0].pressed == static_cast<std::uint8_t>((frame & 1u) << 4u);
}

const char* smoke_body(OnlineUdpRelayBroker& broker, OnlineUdpSocket& host, OnlineUdpSocket& guest,
                       SmokeReport& rep) {
    const OnlineIpEndpoint relay = broker.local_endpoint();
    std::uint64_t tick = 0u;
    OnlineWireFrame wf{};
    OnlineWireFrame rx{};
    OnlineIpEndpoint from{};
    OnlineRelayJoinResponse resp{};

    OnlineRoomConfig cfg{};
    cfg.mode = OnlineMatchMode::classic_original;
    cfg.participant_cap = 2u;
    cfg.spectator_cap = 0u;
    cfg.redundant_window = 4u;
    cfg.checksum_interval_frames = 10u;
    cfg.stage_id = 1u;
    cfg.ruleset_crc32 = 0xC1A55100u;
    cfg.rng_seed = 0x534D4F4Bu;

    // 1. Host creates an invited room through the relay.
    if (!build_relay_create_room_packet(0xA1u, "smoke-host", cfg, 1u, wf) || !host.send_frame(relay, wf)) {
        return "create_packet";
    }
    if (!smoke_pump_until(broker, host, tick, rx, from) || !decode_relay_join_response(rx, resp) ||
        !resp.accepted || resp.assigned_seat != OnlineSeat::host || resp.invite_code.text[0] == '\0') {
        return "create_reply";
    }
    ++rep.seats_joined;
    const std::uint64_t session_id = resp.session_id;

    // 2. Guest joins with the 6-character invite code.
    if (!build_relay_join_room_packet(std::string_view(resp.invite_code.text.data(), kOnlineInviteCodeLength),
                                      0xB2u, "smoke-guest", OnlineSeat::guest,
                                      OnlineMatchMode::classic_original, cfg.ruleset_crc32, 1u, wf) ||
        !guest.send_frame(relay, wf)) {
        return "join_packet";
    }
    OnlineRelayJoinResponse join_resp{};
    if (!smoke_pump_until(broker, guest, tick, rx, from) || !decode_relay_join_response(rx, join_resp) ||
        !join_resp.accepted || join_resp.assigned_seat != OnlineSeat::guest ||
        join_resp.session_id != session_id) {
        return "join_reply";
    }
    ++rep.seats_joined;

    // 3. Input echo both directions through the relay (forwarded byte-exact).
    for (unsigned f = 0u; f < kSmokeEchoFrames; ++f) {
        if (!smoke_send_input(host, relay, OnlineSeat::host, session_id, f, 2u + f * 2u)) {
            return "echo_send_host";
        }
        if (!smoke_pump_until(broker, guest, tick, rx, from) ||
            !smoke_check_input(rx, OnlineSeat::host, session_id, f)) {
            return "echo_recv_guest";
        }
        ++rep.echoes;
        if (!smoke_send_input(guest, relay, OnlineSeat::guest, session_id, f, 3u + f * 2u)) {
            return "echo_send_guest";
        }
        if (!smoke_pump_until(broker, host, tick, rx, from) ||
            !smoke_check_input(rx, OnlineSeat::guest, session_id, f)) {
            return "echo_recv_host";
        }
        ++rep.echoes;
    }

    // 4. Clean teardown: guest leaves, host sees the disconnect, idle room expires.
    OnlineDisconnectPayload dc{};
    dc.seat = OnlineSeat::guest;
    dc.reason = OnlineDisconnectReason::clean_leave;
    dc.allow_reconnect = 0u;
    dc.at_frame = kSmokeEchoFrames;
    std::array<std::uint8_t, 32> enc{};
    std::uint16_t enc_size = 0u;
    if (!encode_disconnect_payload(dc, enc.data(), enc.size(), enc_size) ||
        !encode_wire_packet(OnlinePacketType::disconnect_notice, 0u, OnlineSeat::guest, session_id,
                            1000u, enc.data(), enc_size, wf) ||
        !guest.send_frame(relay, wf)) {
        return "disconnect_packet";
    }
    if (!smoke_pump_until(broker, host, tick, rx, from)) {
        return "disconnect_forward";
    }
    OnlineDecodedPacket dec{};
    if (decode_wire_packet(rx.bytes.data(), rx.size, dec) != OnlineWireStatus::ok ||
        dec.header.type != OnlinePacketType::disconnect_notice) {
        return "disconnect_decode";
    }
    (void)broker.expire_idle_sessions(tick + kIdleTimeoutMs * 2u, kIdleTimeoutMs);
    rep.sessions_after_teardown = static_cast<unsigned>(broker.active_session_count());
    if (rep.sessions_after_teardown != 0u) {
        return "teardown_sessions";
    }
    return nullptr;
}

SmokeReport run_smoke() {
    SmokeReport rep{};
    auto broker = std::make_unique<OnlineUdpRelayBroker>(0x534D4F4BULL, std::uint16_t{0x1A2Bu});
    auto host = std::make_unique<OnlineUdpSocket>();
    auto guest = std::make_unique<OnlineUdpSocket>();
    if (!broker->bind_localhost(0u) || !host->open_localhost(0u) || !guest->open_localhost(0u)) {
        rep.failure = "bind";
        return rep;
    }

    g_heap_allocs = 0u;
    g_track_heap = true;
    const char* failure = smoke_body(*broker, *host, *guest, rep);
    g_track_heap = false;
    rep.loop_heap_allocs = g_heap_allocs;

    rep.rooms_created = broker->stats().rooms_created;
    rep.packets_forwarded = broker->stats().packets_forwarded;
    rep.spoofed_rejected = broker->stats().spoofed_rejected;
    rep.corrupt_rejected = broker->stats().corrupt_rejected;

    if (failure == nullptr) {
        if (rep.rooms_created != 1u) {
            failure = "rooms_created";
        } else if (rep.packets_forwarded != kSmokeEchoFrames * 2u + 1u) {
            failure = "packets_forwarded";
        } else if (rep.spoofed_rejected != 0u || rep.corrupt_rejected != 0u) {
            failure = "rejected_packets";
        } else if (rep.loop_heap_allocs != 0u) {
            failure = "heap_allocs_in_relay_loop";
        }
    }
    rep.ok = failure == nullptr;
    rep.failure = failure == nullptr ? "none" : failure;

    host->close();
    guest->close();
    broker->close();
    return rep;
}

int run_smoke_command() {
    const SmokeReport r = run_smoke();
    std::printf(
        "{\"tool\":\"captain-online-relay\",\"mode\":\"smoke-self-check\",\"ok\":%s,\"failure\":\"%s\","
        "\"rooms_created\":%llu,\"seats_joined\":%u,\"echoes\":%u,\"packets_forwarded\":%llu,"
        "\"spoofed_rejected\":%llu,\"corrupt_rejected\":%llu,\"sessions_after_teardown\":%u,"
        "\"loop_heap_allocs\":%llu}\n",
        r.ok ? "true" : "false", r.failure, static_cast<unsigned long long>(r.rooms_created),
        r.seats_joined, r.echoes, static_cast<unsigned long long>(r.packets_forwarded),
        static_cast<unsigned long long>(r.spoofed_rejected),
        static_cast<unsigned long long>(r.corrupt_rejected), r.sessions_after_teardown,
        static_cast<unsigned long long>(r.loop_heap_allocs));
    std::fflush(stdout);
    return r.ok ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    Options opt{};
    if (!parse_options(argc, argv, opt)) {
        print_usage();
        return 2;
    }
    if (opt.help) {
        print_usage();
        return 0;
    }
    if (opt.smoke) {
        return run_smoke_command();
    }
    return run_relay(opt);
}
