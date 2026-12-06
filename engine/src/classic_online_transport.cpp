#include "captain/classic_online_transport.hpp"

#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace captain::online {
namespace {

#ifdef _WIN32
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidNativeSocket = INVALID_SOCKET;
constexpr DWORD kSioUdpConnReset = 0x9800000Cu;

class WinsockRuntime {
public:
    static bool ensure_started() noexcept {
        static WinsockRuntime instance;
        return instance.ok_;
    }

private:
    bool ok_ = false;
    WinsockRuntime() noexcept {
        WSADATA wsa{};
        ok_ = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    }
    ~WinsockRuntime() noexcept {
        if (ok_) {
            WSACleanup();
        }
    }
};

bool is_would_block_err(int err) noexcept {
    return err == WSAEWOULDBLOCK || err == WSAEINTR || err == WSAECONNRESET;
}

int last_sock_err() noexcept {
    return WSAGetLastError();
}

bool set_nonblocking_and_udp_options(NativeSocket s) noexcept {
    u_long mode = 1u;
    if (ioctlsocket(s, FIONBIO, &mode) != 0) {
        return false;
    }
    // Suppress spurious WSAECONNRESET (10054) ICMP port-unreachable errors on loopback UDP.
    BOOL new_behavior = FALSE;
    DWORD bytes_returned = 0u;
    (void)WSAIoctl(
        s,
        kSioUdpConnReset,
        &new_behavior,
        sizeof(new_behavior),
        nullptr,
        0u,
        &bytes_returned,
        nullptr,
        nullptr);
    return true;
}

void close_native_socket(NativeSocket s) noexcept {
    if (s != kInvalidNativeSocket) {
        // On SOCK_DGRAM, shutdown may return WSAENOTCONN/WSAEINVAL if unconnected; ignore benign codes.
        (void)shutdown(s, SD_BOTH);
        (void)closesocket(s);
    }
}
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidNativeSocket = -1;

class WinsockRuntime {
public:
    static bool ensure_started() noexcept { return true; }
};

bool is_would_block_err(int err) noexcept {
    return err == EAGAIN || err == EWOULDBLOCK || err == EINTR;
}

int last_sock_err() noexcept {
    return errno;
}

bool set_nonblocking_and_udp_options(NativeSocket s) noexcept {
    const int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}

void close_native_socket(NativeSocket s) noexcept {
    if (s != kInvalidNativeSocket) {
        (void)::shutdown(s, SHUT_RDWR);
        (void)::close(s);
    }
}
#endif

NativeSocket to_native(std::uintptr_t h) noexcept {
    return static_cast<NativeSocket>(h);
}

std::uintptr_t from_native(NativeSocket s) noexcept {
    return static_cast<std::uintptr_t>(s);
}

sockaddr_in make_sockaddr(const OnlineIpEndpoint& ep) noexcept {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(ep.port);
    addr.sin_addr.s_addr = htonl(ep.ipv4_host_order);
    return addr;
}

std::uint8_t seat_slot_index(OnlineSeat seat) noexcept {
    if (is_active_player_seat(seat)) {
        return seat_to_index(seat);
    }
    if (seat == OnlineSeat::spectator) {
        return kOnlineMaxActiveSeats;
    }
    return 255u;
}

} // namespace

OnlineUdpSocket::~OnlineUdpSocket() noexcept {
    close();
}

OnlineUdpSocket::OnlineUdpSocket(OnlineUdpSocket&& other) noexcept
    : handle_(other.handle_),
      bound_(other.bound_),
      last_error_code_(other.last_error_code_),
      local_endpoint_(other.local_endpoint_),
      stats_(other.stats_) {
    other.handle_ = kInvalidHandle;
    other.bound_ = false;
    other.last_error_code_ = 0;
    other.local_endpoint_ = OnlineIpEndpoint{};
    other.stats_ = OnlineTransportStats{};
}

OnlineUdpSocket& OnlineUdpSocket::operator=(OnlineUdpSocket&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = other.handle_;
        bound_ = other.bound_;
        last_error_code_ = other.last_error_code_;
        local_endpoint_ = other.local_endpoint_;
        stats_ = other.stats_;
        other.handle_ = kInvalidHandle;
        other.bound_ = false;
        other.last_error_code_ = 0;
        other.local_endpoint_ = OnlineIpEndpoint{};
        other.stats_ = OnlineTransportStats{};
    }
    return *this;
}

bool OnlineUdpSocket::open_localhost(std::uint16_t port) noexcept {
    close();
    if (!WinsockRuntime::ensure_started()) {
        return false;
    }

    const NativeSocket s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kInvalidNativeSocket) {
        last_error_code_ = last_sock_err();
        return false;
    }

    if (!set_nonblocking_and_udp_options(s)) {
        last_error_code_ = last_sock_err();
        close_native_socket(s);
        return false;
    }

    sockaddr_in addr = make_sockaddr(OnlineIpEndpoint::localhost(port));
    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), static_cast<int>(sizeof(addr))) != 0) {
        last_error_code_ = last_sock_err();
        close_native_socket(s);
        return false;
    }

    sockaddr_in bound_addr{};
#ifdef _WIN32
    int bound_len = static_cast<int>(sizeof(bound_addr));
#else
    socklen_t bound_len = static_cast<socklen_t>(sizeof(bound_addr));
#endif
    if (::getsockname(s, reinterpret_cast<sockaddr*>(&bound_addr), &bound_len) != 0) {
        last_error_code_ = last_sock_err();
        close_native_socket(s);
        return false;
    }

    handle_ = from_native(s);
    bound_ = true;
    last_error_code_ = 0;
    local_endpoint_.ipv4_host_order = ntohl(bound_addr.sin_addr.s_addr);
    local_endpoint_.port = ntohs(bound_addr.sin_port);
    stats_ = OnlineTransportStats{};
    return true;
}

void OnlineUdpSocket::close() noexcept {
    if (handle_ != kInvalidHandle) {
        close_native_socket(to_native(handle_));
        handle_ = kInvalidHandle;
    }
    bound_ = false;
    local_endpoint_ = OnlineIpEndpoint{};
}

bool OnlineUdpSocket::send_raw_bytes(
    const OnlineIpEndpoint& dst,
    const std::uint8_t* data,
    std::size_t size) noexcept {
    if (!bound_ || handle_ == kInvalidHandle || !dst.valid() || data == nullptr || size == 0u || size > 4096u) {
        return false;
    }

    const sockaddr_in dst_addr = make_sockaddr(dst);
#ifdef _WIN32
    const int sent = ::sendto(
        to_native(handle_),
        reinterpret_cast<const char*>(data),
        static_cast<int>(size),
        0,
        reinterpret_cast<const sockaddr*>(&dst_addr),
        static_cast<int>(sizeof(dst_addr)));
#else
    const ssize_t sent = ::sendto(
        to_native(handle_),
        data,
        size,
        0,
        reinterpret_cast<const sockaddr*>(&dst_addr),
        static_cast<socklen_t>(sizeof(dst_addr)));
#endif
    if (sent < 0 || static_cast<std::size_t>(sent) != size) {
        last_error_code_ = last_sock_err();
        ++stats_.send_errors;
        return false;
    }

    ++stats_.packets_sent;
    stats_.bytes_sent += size;
    return true;
}

bool OnlineUdpSocket::send_frame(const OnlineIpEndpoint& dst, const OnlineWireFrame& frame) noexcept {
    if (frame.size < kOnlineWireHeaderSize + kOnlineWireTrailerSize ||
        frame.size > kOnlineMaxWirePacketBytes) {
        return false;
    }
    return send_raw_bytes(dst, frame.bytes.data(), frame.size);
}

bool OnlineUdpSocket::poll_recv(
    OnlineWireFrame& out_frame,
    OnlineIpEndpoint& out_sender,
    OnlineWireStatus* out_wire_status) noexcept {
    if (!bound_ || handle_ == kInvalidHandle) {
        return false;
    }

    std::array<std::uint8_t, kOnlineMaxWirePacketBytes + 64u> rx_buf{};
    sockaddr_in src_addr{};
#ifdef _WIN32
    int src_len = static_cast<int>(sizeof(src_addr));
    const int received = ::recvfrom(
        to_native(handle_),
        reinterpret_cast<char*>(rx_buf.data()),
        static_cast<int>(rx_buf.size()),
        0,
        reinterpret_cast<sockaddr*>(&src_addr),
        &src_len);
    if (received == SOCKET_ERROR) {
        const int err = last_sock_err();
        if (err == WSAEMSGSIZE) {
            ++stats_.packets_rejected;
            if (out_wire_status != nullptr) {
                *out_wire_status = OnlineWireStatus::payload_too_large;
            }
            return false;
        }
        if (!is_would_block_err(err)) {
            last_error_code_ = err;
            ++stats_.recv_errors;
        }
        return false;
    }
    const std::size_t n = static_cast<std::size_t>(received);
#else
    socklen_t src_len = static_cast<socklen_t>(sizeof(src_addr));
    const ssize_t received = ::recvfrom(
        to_native(handle_),
        rx_buf.data(),
        rx_buf.size(),
        MSG_TRUNC,
        reinterpret_cast<sockaddr*>(&src_addr),
        &src_len);
    if (received < 0) {
        const int err = last_sock_err();
        if (!is_would_block_err(err)) {
            last_error_code_ = err;
            ++stats_.recv_errors;
        }
        return false;
    }
    const std::size_t n = static_cast<std::size_t>(received);
#endif

    if (n > kOnlineMaxWirePacketBytes) {
        ++stats_.packets_rejected;
        if (out_wire_status != nullptr) {
            *out_wire_status = OnlineWireStatus::payload_too_large;
        }
        return false;
    }

    // Validate full CMJNET01 header + CRC32 + FNV64 into stack local BEFORE mutating outputs.
    OnlineDecodedPacket decoded{};
    const OnlineWireStatus status = decode_wire_packet(rx_buf.data(), n, decoded);
    if (status != OnlineWireStatus::ok) {
        ++stats_.packets_rejected;
        if (out_wire_status != nullptr) {
            *out_wire_status = status;
        }
        return false;
    }

    std::memcpy(out_frame.bytes.data(), rx_buf.data(), n);
    out_frame.size = static_cast<std::uint16_t>(n);
    out_sender.ipv4_host_order = ntohl(src_addr.sin_addr.s_addr);
    out_sender.port = ntohs(src_addr.sin_port);
    out_sender.reserved = 0u;

    ++stats_.packets_received;
    stats_.bytes_received += n;
    if (out_wire_status != nullptr) {
        *out_wire_status = OnlineWireStatus::ok;
    }
    return true;
}

bool OnlineUdpTransportPeer::bind_localhost(std::uint16_t port) noexcept {
    peer_endpoints_.fill(OnlineIpEndpoint{});
    registered_mask_ = 0u;
    return socket_.open_localhost(port);
}

void OnlineUdpTransportPeer::close() noexcept {
    socket_.close();
    peer_endpoints_.fill(OnlineIpEndpoint{});
    registered_mask_ = 0u;
}

bool OnlineUdpTransportPeer::set_peer_endpoint(OnlineSeat seat, OnlineIpEndpoint endpoint) noexcept {
    const std::uint8_t idx = seat_slot_index(seat);
    if (idx >= kOnlineMaxSimNodes || !endpoint.valid()) {
        return false;
    }
    peer_endpoints_[idx] = endpoint;
    registered_mask_ = static_cast<std::uint8_t>(registered_mask_ | static_cast<std::uint8_t>(1u << idx));
    return true;
}

OnlineIpEndpoint OnlineUdpTransportPeer::peer_endpoint(OnlineSeat seat) const noexcept {
    const std::uint8_t idx = seat_slot_index(seat);
    if (idx >= kOnlineMaxSimNodes ||
        (registered_mask_ & static_cast<std::uint8_t>(1u << idx)) == 0u) {
        return OnlineIpEndpoint{};
    }
    return peer_endpoints_[idx];
}

bool OnlineUdpTransportPeer::has_peer(OnlineSeat seat) const noexcept {
    const std::uint8_t idx = seat_slot_index(seat);
    return idx < kOnlineMaxSimNodes &&
           (registered_mask_ & static_cast<std::uint8_t>(1u << idx)) != 0u;
}

bool OnlineUdpTransportPeer::send_frame_to_seat(OnlineSeat dst_seat, const OnlineWireFrame& frame) noexcept {
    const std::uint8_t idx = seat_slot_index(dst_seat);
    if (idx >= kOnlineMaxSimNodes ||
        (registered_mask_ & static_cast<std::uint8_t>(1u << idx)) == 0u) {
        return false;
    }
    return socket_.send_frame(peer_endpoints_[idx], frame);
}

bool OnlineUdpTransportPeer::send_frame_to_endpoint(const OnlineIpEndpoint& dst, const OnlineWireFrame& frame) noexcept {
    return socket_.send_frame(dst, frame);
}

std::size_t OnlineUdpTransportPeer::flush_session_outgoing(
    OnlineLockstepSession& session,
    std::uint8_t target_seat_mask) noexcept {
    std::size_t sent_count = 0u;
    OnlineWireFrame frame{};
    const std::uint8_t self_idx = seat_slot_index(session.local_seat());
    while (session.pop_outgoing(frame)) {
        for (std::uint8_t idx = 0u; idx < kOnlineMaxSimNodes; ++idx) {
            if (idx == self_idx) {
                continue;
            }
            const std::uint8_t bit = static_cast<std::uint8_t>(1u << idx);
            if ((target_seat_mask & bit) != 0u && (registered_mask_ & bit) != 0u) {
                if (socket_.send_frame(peer_endpoints_[idx], frame)) {
                    ++sent_count;
                }
            }
        }
    }
    return sent_count;
}

std::size_t OnlineUdpTransportPeer::poll_into_session(
    OnlineLockstepSession& session,
    std::size_t max_packets) noexcept {
    std::size_t delivered = 0u;
    OnlineWireFrame frame{};
    OnlineIpEndpoint sender{};
    while (delivered < max_packets && socket_.poll_recv(frame, sender)) {
        if (session.receive_wire_bytes(frame.bytes.data(), frame.size) == OnlineWireStatus::ok) {
            ++delivered;
        }
    }
    return delivered;
}

bool OnlineUdpTransportPeer::poll_raw_frame(
    OnlineWireFrame& out_frame,
    OnlineIpEndpoint& out_sender,
    OnlineWireStatus* out_wire_status) noexcept {
    return socket_.poll_recv(out_frame, out_sender, out_wire_status);
}

} // namespace captain::online
