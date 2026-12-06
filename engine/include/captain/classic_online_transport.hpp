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

} // namespace captain::online
