#pragma once

#include "captain/classic_online_protocol.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace captain::online {

struct OnlineIpEndpoint {
    std::uint32_t ipv4_host_order = 0x7F000001u; // 127.0.0.1
    std::uint16_t port = 0u;
    std::uint16_t reserved = 0u;

    static OnlineIpEndpoint localhost(std::uint16_t port_num = 0u) noexcept {
        return OnlineIpEndpoint{0x7F000001u, port_num, 0u};
    }

    bool valid() const noexcept { return ipv4_host_order != 0u && port != 0u; }
    bool operator==(const OnlineIpEndpoint& rhs) const noexcept {
        return ipv4_host_order == rhs.ipv4_host_order && port == rhs.port;
    }
    bool operator!=(const OnlineIpEndpoint& rhs) const noexcept { return !(*this == rhs); }
};
static_assert(sizeof(OnlineIpEndpoint) == 8u);
static_assert(std::is_trivially_copyable_v<OnlineIpEndpoint>);

struct OnlineTransportStats {
    std::uint64_t packets_sent = 0u;
    std::uint64_t bytes_sent = 0u;
    std::uint64_t packets_received = 0u;
    std::uint64_t bytes_received = 0u;
    std::uint64_t packets_rejected = 0u;
    std::uint64_t send_errors = 0u;
    std::uint64_t recv_errors = 0u;
};
static_assert(std::is_trivially_copyable_v<OnlineTransportStats>);

// Cross-platform non-blocking UDP socket carrying bounded CMJNET01 wire frames.
// All OS socket headers/handles remain encapsulated inside classic_online_transport.cpp.
class OnlineUdpSocket {
public:
    OnlineUdpSocket() noexcept = default;
    ~OnlineUdpSocket() noexcept;

    OnlineUdpSocket(const OnlineUdpSocket&) = delete;
    OnlineUdpSocket& operator=(const OnlineUdpSocket&) = delete;

    OnlineUdpSocket(OnlineUdpSocket&& other) noexcept;
    OnlineUdpSocket& operator=(OnlineUdpSocket&& other) noexcept;

    bool open_localhost(std::uint16_t port = 0u) noexcept;
    void close() noexcept;

    bool is_open() const noexcept { return bound_; }
    OnlineIpEndpoint local_endpoint() const noexcept { return local_endpoint_; }
    std::uint16_t bound_port() const noexcept { return local_endpoint_.port; }
    int last_error_code() const noexcept { return last_error_code_; }
    const OnlineTransportStats& stats() const noexcept { return stats_; }

    // Sends a validated CMJNET01 OnlineWireFrame (allocs == 0).
    bool send_frame(const OnlineIpEndpoint& dst, const OnlineWireFrame& frame) noexcept;

    // Raw datagram send helper (used by tests to inject malformed/oversized datagrams).
    bool send_raw_bytes(const OnlineIpEndpoint& dst, const std::uint8_t* data, std::size_t size) noexcept;

    // Non-blocking receive. Rejects oversized/corrupt/non-CMJNET01 datagrams atomically
    // without mutating out_frame or out_sender (allocs == 0).
    bool poll_recv(
        OnlineWireFrame& out_frame,
        OnlineIpEndpoint& out_sender,
        OnlineWireStatus* out_wire_status = nullptr) noexcept;

private:
    static constexpr std::uintptr_t kInvalidHandle = static_cast<std::uintptr_t>(~0ULL);

    std::uintptr_t handle_ = kInvalidHandle;
    bool bound_ = false;
    int last_error_code_ = 0;
    OnlineIpEndpoint local_endpoint_{};
    OnlineTransportStats stats_{};
};

// Peer transport binding an OnlineUdpSocket to seat endpoints and OnlineLockstepSession.
class OnlineUdpTransportPeer {
public:
    OnlineUdpTransportPeer() noexcept = default;

    bool bind_localhost(std::uint16_t port = 0u) noexcept;
    void close() noexcept;

    bool set_peer_endpoint(OnlineSeat seat, OnlineIpEndpoint endpoint) noexcept;
    OnlineIpEndpoint peer_endpoint(OnlineSeat seat) const noexcept;
    bool has_peer(OnlineSeat seat) const noexcept;

    bool send_frame_to_seat(OnlineSeat dst_seat, const OnlineWireFrame& frame) noexcept;
    bool send_frame_to_endpoint(const OnlineIpEndpoint& dst, const OnlineWireFrame& frame) noexcept;

    // Drains session outgoing packets and transmits to active registered seats (allocs == 0).
    std::size_t flush_session_outgoing(
        OnlineLockstepSession& session,
        std::uint8_t target_seat_mask = 0x1Fu) noexcept;

    // Polls non-blocking UDP socket, validates CMJNET01 packets atomically, and feeds session (allocs == 0).
    std::size_t poll_into_session(
        OnlineLockstepSession& session,
        std::size_t max_packets = 64u) noexcept;

    bool poll_raw_frame(
        OnlineWireFrame& out_frame,
        OnlineIpEndpoint& out_sender,
        OnlineWireStatus* out_wire_status = nullptr) noexcept;

    bool is_bound() const noexcept { return socket_.is_open(); }
    std::uint16_t bound_port() const noexcept { return socket_.bound_port(); }
    OnlineIpEndpoint local_endpoint() const noexcept { return socket_.local_endpoint(); }
    const OnlineTransportStats& stats() const noexcept { return socket_.stats(); }
    const OnlineUdpSocket& socket() const noexcept { return socket_; }

private:
    OnlineUdpSocket socket_{};
    std::array<OnlineIpEndpoint, kOnlineMaxSimNodes> peer_endpoints_{};
    std::uint8_t registered_mask_ = 0u;
};

inline constexpr std::size_t kOnlineMaxRelaySessions = 16u;
inline constexpr std::size_t kOnlineMaxPendingMatchEndpoints = 64u;

struct OnlineRelayStats {
    std::uint64_t packets_forwarded = 0u;
    std::uint64_t spoofed_rejected = 0u;
    std::uint64_t corrupt_rejected = 0u;
    std::uint64_t idle_sessions_expired = 0u;
    std::uint64_t rooms_created = 0u;
    std::uint64_t random_matches_formed = 0u;
    std::uint64_t host_migrations_relayed = 0u;
    std::uint64_t silent_timeouts_detected = 0u;
    std::uint64_t reconnects_relayed = 0u;
};
static_assert(std::is_trivially_copyable_v<OnlineRelayStats>);

struct OnlineRelayJoinResponse {
    bool accepted = false;
    OnlineRoomRejectReason reject_reason = OnlineRoomRejectReason::none;
    OnlineSeat assigned_seat = OnlineSeat::unassigned;
    OnlineLobbyState lobby_state = OnlineLobbyState::waiting;
    std::uint8_t active_seat_mask = 0u;
    std::uint8_t stage_id = 1u;
    OnlineMatchMode mode = OnlineMatchMode::classic_original;
    std::uint64_t session_id = 0u;
    OnlineInviteCode invite_code{};
};
static_assert(std::is_trivially_copyable_v<OnlineRelayJoinResponse>);

// Relay control packet helpers (zero-alloc).
bool build_relay_create_room_packet(
    std::uint64_t host_uid,
    std::string_view host_tag,
    const OnlineRoomConfig& config,
    std::uint32_t sequence,
    OnlineWireFrame& out_frame) noexcept;

bool build_relay_join_room_packet(
    std::string_view invite_code,
    std::uint64_t player_uid,
    std::string_view player_tag,
    OnlineSeat requested_seat,
    OnlineMatchMode mode,
    std::uint32_t ruleset_crc32,
    std::uint32_t sequence,
    OnlineWireFrame& out_frame) noexcept;

bool build_relay_matchmaking_packet(
    const OnlineMatchmakingDirTicket& ticket,
    std::uint32_t sequence,
    OnlineWireFrame& out_frame) noexcept;

bool decode_relay_join_response(
    const OnlineWireFrame& frame,
    OnlineRelayJoinResponse& out_response) noexcept;

// Lightweight zero-alloc UDP relay broker supporting invited rooms, random matchmaking,
// NAT-safe endpoint-isolated forwarding, anti-spoof validation, and idle cleanup.
class OnlineUdpRelayBroker {
public:
    explicit OnlineUdpRelayBroker(std::uint64_t seed = 0x52454C41ULL, std::uint16_t invite_salt = 0x1A2Bu) noexcept;

    bool bind_localhost(std::uint16_t port = 0u) noexcept;
    void close() noexcept;

    // Drains incoming UDP datagrams, handles room/matchmaking control requests,
    // validates sender endpoints against registered seats, and forwards gameplay frames (allocs == 0).
    std::size_t poll_and_relay(std::uint64_t now_tick, std::size_t max_packets = 128u) noexcept;

    // Runs matchmaking tick and notifies newly paired peers via UDP (allocs == 0).
    std::size_t tick_matchmaking_and_notify(std::uint64_t now_tick) noexcept;

    // Expires idle sessions and rooms whose last activity exceeds idle_timeout_ticks (allocs == 0).
    std::size_t expire_idle_sessions(std::uint64_t now_tick, std::uint64_t idle_timeout_ticks) noexcept;

    // Detects silent seat timeouts (without explicit disconnect_notice), promotes fallback host if
    // the authority vanished, and broadcasts host_migration / disconnect_notice over UDP (allocs == 0).
    std::size_t detect_silent_timeouts(std::uint64_t now_tick, std::uint64_t silent_timeout_ticks) noexcept;

    bool is_bound() const noexcept { return socket_.is_open(); }
    std::uint16_t bound_port() const noexcept { return socket_.bound_port(); }
    OnlineIpEndpoint local_endpoint() const noexcept { return socket_.local_endpoint(); }
    std::size_t active_session_count() const noexcept;
    const OnlineRelayStats& stats() const noexcept { return stats_; }
    const OnlineTransportStats& transport_stats() const noexcept { return socket_.stats(); }
    const OnlineRoomDirectory& room_directory() const noexcept { return room_dir_; }
    const OnlineMatchmakingDirectory& matchmaking_directory() const noexcept { return matchmaker_; }

private:
    struct RelaySeatSlot {
        bool connected = false;
        bool allow_reconnect = false;
        OnlineSeat seat = OnlineSeat::unassigned;
        std::uint32_t reconnect_token = 0u;
        std::uint64_t player_uid = 0u;
        std::uint64_t last_seen_tick = 0u;
        OnlineIpEndpoint endpoint{};
    };

    struct RelaySession {
        bool active = false;
        OnlineSeat authority_seat = OnlineSeat::host;
        std::uint8_t active_seat_mask = 0u;
        std::uint32_t migration_epoch = 0u;
        std::uint64_t session_id = 0u;
        std::uint64_t last_activity_tick = 0u;
        std::array<RelaySeatSlot, kOnlineMaxRoomParticipants> seats{};
    };

    struct PendingMatchEndpoint {
        bool occupied = false;
        std::uint64_t player_uid = 0u;
        OnlineIpEndpoint endpoint{};
    };

    OnlineUdpSocket socket_{};
    OnlineRoomDirectory room_dir_;
    OnlineMatchmakingDirectory matchmaker_;
    OnlineRelayStats stats_{};
    std::uint32_t next_tx_seq_ = 1u;
    std::array<RelaySession, kOnlineMaxRelaySessions> sessions_{};
    std::array<PendingMatchEndpoint, kOnlineMaxPendingMatchEndpoints> pending_match_eps_{};

    RelaySession* find_session_mut(std::uint64_t session_id) noexcept;
    RelaySession* alloc_session() noexcept;
    void register_pending_endpoint(std::uint64_t player_uid, OnlineIpEndpoint ep) noexcept;
    OnlineIpEndpoint consume_pending_endpoint(std::uint64_t player_uid) noexcept;
    bool send_join_reply(
        OnlineIpEndpoint dst,
        const OnlineRelayJoinResponse& resp) noexcept;
    void handle_control_packet(
        const OnlineDecodedPacket& dec,
        OnlineIpEndpoint sender,
        std::uint64_t now_tick) noexcept;
    void handle_relay_packet(
        const OnlineWireFrame& raw_frame,
        const OnlineDecodedPacket& dec,
        OnlineIpEndpoint sender,
        std::uint64_t now_tick) noexcept;
};

// Zero-alloc relay broker JSON telemetry snapshot + std::string convenience wrapper.
bool export_relay_broker_json(
    const OnlineUdpRelayBroker& broker,
    char* out_buf,
    std::size_t capacity,
    std::size_t& out_len) noexcept;
std::string export_relay_broker_json(const OnlineUdpRelayBroker& broker);

} // namespace captain::online
