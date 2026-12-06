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

void tr_write_u16_le(std::uint8_t* dst, std::uint16_t v) noexcept {
    dst[0] = static_cast<std::uint8_t>(v & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
}

void tr_write_u32_le(std::uint8_t* dst, std::uint32_t v) noexcept {
    dst[0] = static_cast<std::uint8_t>(v & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
    dst[2] = static_cast<std::uint8_t>((v >> 16u) & 0xFFu);
    dst[3] = static_cast<std::uint8_t>((v >> 24u) & 0xFFu);
}

void tr_write_u64_le(std::uint8_t* dst, std::uint64_t v) noexcept {
    for (std::size_t i = 0u; i < 8u; ++i) {
        dst[i] = static_cast<std::uint8_t>((v >> (i * 8u)) & 0xFFu);
    }
}

std::uint16_t tr_read_u16_le(const std::uint8_t* src) noexcept {
    return static_cast<std::uint16_t>(src[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(src[1]) << 8u);
}

std::uint32_t tr_read_u32_le(const std::uint8_t* src) noexcept {
    return static_cast<std::uint32_t>(src[0]) |
           (static_cast<std::uint32_t>(src[1]) << 8u) |
           (static_cast<std::uint32_t>(src[2]) << 16u) |
           (static_cast<std::uint32_t>(src[3]) << 24u);
}

std::uint64_t tr_read_u64_le(const std::uint8_t* src) noexcept {
    std::uint64_t v = 0u;
    for (std::size_t i = 0u; i < 8u; ++i) {
        v |= static_cast<std::uint64_t>(src[i]) << (i * 8u);
    }
    return v;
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

bool build_relay_create_room_packet(
    std::uint64_t host_uid,
    std::string_view host_tag,
    const OnlineRoomConfig& config,
    std::uint32_t sequence,
    OnlineWireFrame& out_frame) noexcept {
    if (host_uid == 0u) {
        return false;
    }
    std::array<std::uint8_t, 54> pl{};
    tr_write_u64_le(pl.data(), host_uid);
    pl[8] = static_cast<std::uint8_t>(config.mode);
    pl[9] = config.participant_cap;
    pl[10] = config.spectator_cap;
    pl[11] = config.redundant_window;
    pl[12] = config.input_delay_frames;
    pl[13] = config.checksum_interval_frames;
    pl[14] = config.stage_id;
    pl[15] = 0u;
    tr_write_u16_le(pl.data() + 16u, config.max_latency_ms);
    tr_write_u32_le(pl.data() + 18u, config.ruleset_crc32);
    tr_write_u32_le(pl.data() + 22u, config.rng_seed);
    tr_write_u32_le(pl.data() + 26u, config.grace_window_frames);
    const OnlineFixedTag tag = make_fixed_tag(host_tag);
    std::memcpy(pl.data() + 30u, tag.bytes.data(), kOnlineMaxTagBytes);
    return encode_wire_packet(
        OnlinePacketType::room_invite_query,
        0u,
        OnlineSeat::host,
        0u,
        sequence,
        pl.data(),
        static_cast<std::uint16_t>(pl.size()),
        out_frame);
}

bool build_relay_join_room_packet(
    std::string_view invite_code,
    std::uint64_t player_uid,
    std::string_view player_tag,
    OnlineSeat requested_seat,
    OnlineMatchMode mode,
    std::uint32_t ruleset_crc32,
    std::uint32_t sequence,
    OnlineWireFrame& out_frame) noexcept {
    if (invite_code.size() != kOnlineInviteCodeLength || player_uid == 0u) {
        return false;
    }
    std::array<std::uint8_t, 44> pl{};
    std::memcpy(pl.data(), invite_code.data(), kOnlineInviteCodeLength);
    pl[6] = static_cast<std::uint8_t>(requested_seat);
    pl[7] = static_cast<std::uint8_t>(mode);
    tr_write_u32_le(pl.data() + 8u, ruleset_crc32);
    tr_write_u64_le(pl.data() + 12u, player_uid);
    const OnlineFixedTag tag = make_fixed_tag(player_tag);
    std::memcpy(pl.data() + 20u, tag.bytes.data(), kOnlineMaxTagBytes);
    return encode_wire_packet(
        OnlinePacketType::room_join_request,
        0u,
        requested_seat,
        0u,
        sequence,
        pl.data(),
        static_cast<std::uint16_t>(pl.size()),
        out_frame);
}

bool build_relay_matchmaking_packet(
    const OnlineMatchmakingDirTicket& ticket,
    std::uint32_t sequence,
    OnlineWireFrame& out_frame) noexcept {
    if (ticket.player_uid == 0u) {
        return false;
    }
    std::array<std::uint8_t, 52> pl{};
    tr_write_u64_le(pl.data(), ticket.player_uid);
    pl[8] = static_cast<std::uint8_t>(ticket.queue_kind);
    pl[9] = static_cast<std::uint8_t>(ticket.mode);
    pl[10] = ticket.participant_cap;
    pl[11] = ticket.stage_id;
    tr_write_u16_le(pl.data() + 12u, ticket.max_latency_ms);
    tr_write_u16_le(pl.data() + 14u, ticket.reported_latency_ms);
    tr_write_u16_le(pl.data() + 16u, ticket.skill_rating);
    tr_write_u16_le(pl.data() + 18u, ticket.initial_skill_band);
    tr_write_u16_le(pl.data() + 20u, ticket.max_skill_band);
    tr_write_u16_le(pl.data() + 22u, ticket.widen_per_tick);
    tr_write_u32_le(pl.data() + 24u, ticket.ruleset_crc32);
    std::memcpy(pl.data() + 28u, ticket.player_tag.bytes.data(), kOnlineMaxTagBytes);
    return encode_wire_packet(
        OnlinePacketType::matchmaking_ticket,
        0u,
        OnlineSeat::unassigned,
        0u,
        sequence,
        pl.data(),
        static_cast<std::uint16_t>(pl.size()),
        out_frame);
}

bool decode_relay_join_response(
    const OnlineWireFrame& frame,
    OnlineRelayJoinResponse& out_response) noexcept {
    OnlineDecodedPacket dec{};
    if (decode_wire_packet(frame.bytes.data(), frame.size, dec) != OnlineWireStatus::ok) {
        return false;
    }
    if (dec.header.type != OnlinePacketType::room_join_response || dec.header.payload_size != 24u) {
        return false;
    }
    if (dec.payload[0] > 1u || dec.payload[6] > 1u) {
        return false;
    }

    OnlineRelayJoinResponse tmp{};
    tmp.accepted = dec.payload[0] != 0u;
    tmp.reject_reason = static_cast<OnlineRoomRejectReason>(dec.payload[1]);
    tmp.assigned_seat = static_cast<OnlineSeat>(dec.payload[2]);
    tmp.lobby_state = static_cast<OnlineLobbyState>(dec.payload[3]);
    tmp.active_seat_mask = dec.payload[4];
    tmp.stage_id = dec.payload[5];
    tmp.mode = static_cast<OnlineMatchMode>(dec.payload[6]);
    tmp.session_id = tr_read_u64_le(dec.payload.data() + 8u);
    std::memcpy(tmp.invite_code.text.data(), dec.payload.data() + 16u, kOnlineInviteCodeLength);
    tmp.invite_code.text[kOnlineInviteCodeLength] = '\0';
    tmp.invite_code.valid = tmp.accepted ? 1u : 0u;

    out_response = tmp;
    return true;
}

OnlineUdpRelayBroker::OnlineUdpRelayBroker(std::uint64_t seed, std::uint16_t invite_salt) noexcept
    : room_dir_(seed, invite_salt),
      matchmaker_(seed ^ 0x13579BDFULL) {}

bool OnlineUdpRelayBroker::bind_localhost(std::uint16_t port) noexcept {
    sessions_.fill(RelaySession{});
    pending_match_eps_.fill(PendingMatchEndpoint{});
    stats_ = OnlineRelayStats{};
    next_tx_seq_ = 1u;
    return socket_.open_localhost(port);
}

void OnlineUdpRelayBroker::close() noexcept {
    socket_.close();
    sessions_.fill(RelaySession{});
    pending_match_eps_.fill(PendingMatchEndpoint{});
}

OnlineUdpRelayBroker::RelaySession* OnlineUdpRelayBroker::find_session_mut(std::uint64_t session_id) noexcept {
    for (auto& s : sessions_) {
        if (s.active && s.session_id == session_id) {
            return &s;
        }
    }
    return nullptr;
}

OnlineUdpRelayBroker::RelaySession* OnlineUdpRelayBroker::alloc_session() noexcept {
    for (auto& s : sessions_) {
        if (!s.active) {
            return &s;
        }
    }
    return nullptr;
}

void OnlineUdpRelayBroker::register_pending_endpoint(std::uint64_t player_uid, OnlineIpEndpoint ep) noexcept {
    for (auto& p : pending_match_eps_) {
        if (p.occupied && p.player_uid == player_uid) {
            p.endpoint = ep;
            return;
        }
    }
    for (auto& p : pending_match_eps_) {
        if (!p.occupied) {
            p.occupied = true;
            p.player_uid = player_uid;
            p.endpoint = ep;
            return;
        }
    }
}

OnlineIpEndpoint OnlineUdpRelayBroker::consume_pending_endpoint(std::uint64_t player_uid) noexcept {
    for (auto& p : pending_match_eps_) {
        if (p.occupied && p.player_uid == player_uid) {
            const OnlineIpEndpoint ep = p.endpoint;
            p = PendingMatchEndpoint{};
            return ep;
        }
    }
    return OnlineIpEndpoint{};
}

bool OnlineUdpRelayBroker::send_join_reply(
    OnlineIpEndpoint dst,
    const OnlineRelayJoinResponse& resp) noexcept {
    std::array<std::uint8_t, 24> pl{};
    pl[0] = resp.accepted ? 1u : 0u;
    pl[1] = static_cast<std::uint8_t>(resp.reject_reason);
    pl[2] = static_cast<std::uint8_t>(resp.assigned_seat);
    pl[3] = static_cast<std::uint8_t>(resp.lobby_state);
    pl[4] = resp.active_seat_mask;
    pl[5] = resp.stage_id;
    pl[6] = static_cast<std::uint8_t>(resp.mode);
    pl[7] = 0u;
    tr_write_u64_le(pl.data() + 8u, resp.session_id);
    std::memcpy(pl.data() + 16u, resp.invite_code.text.data(), kOnlineInviteCodeLength);
    pl[22] = 0u;
    pl[23] = 0u;

    OnlineWireFrame wf{};
    if (!encode_wire_packet(
            OnlinePacketType::room_join_response,
            0u,
            OnlineSeat::host,
            resp.session_id,
            next_tx_seq_++,
            pl.data(),
            static_cast<std::uint16_t>(pl.size()),
            wf)) {
        return false;
    }
    return socket_.send_frame(dst, wf);
}

void OnlineUdpRelayBroker::handle_control_packet(
    const OnlineDecodedPacket& dec,
    OnlineIpEndpoint sender,
    std::uint64_t now_tick) noexcept {
    if (dec.header.type == OnlinePacketType::room_invite_query) {
        if (dec.header.payload_size != 54u || dec.payload[8] > 1u) {
            ++stats_.corrupt_rejected;
            return;
        }
        const std::uint64_t host_uid = tr_read_u64_le(dec.payload.data());
        OnlineRoomConfig cfg{};
        cfg.mode = static_cast<OnlineMatchMode>(dec.payload[8]);
        cfg.participant_cap = dec.payload[9];
        cfg.spectator_cap = dec.payload[10];
        cfg.redundant_window = dec.payload[11];
        cfg.input_delay_frames = dec.payload[12];
        cfg.checksum_interval_frames = dec.payload[13];
        cfg.stage_id = dec.payload[14];
        cfg.max_latency_ms = tr_read_u16_le(dec.payload.data() + 16u);
        cfg.ruleset_crc32 = tr_read_u32_le(dec.payload.data() + 18u);
        cfg.rng_seed = tr_read_u32_le(dec.payload.data() + 22u);
        cfg.grace_window_frames = tr_read_u32_le(dec.payload.data() + 26u);

        std::array<char, kOnlineMaxTagBytes> tag_buf{};
        std::memcpy(tag_buf.data(), dec.payload.data() + 30u, kOnlineMaxTagBytes);
        tag_buf[kOnlineMaxTagBytes - 1u] = '\0';
        const std::string_view tag_sv(tag_buf.data());

        OnlineRoomState created{};
        OnlineRoomRejectReason rr = room_dir_.create_invited_room_at(cfg, host_uid, tag_sv, 0u, now_tick, created);
        RelaySession* sess = (rr == OnlineRoomRejectReason::none) ? alloc_session() : nullptr;
        if (rr == OnlineRoomRejectReason::none && sess == nullptr) {
            (void)room_dir_.leave_room(created.session_id, host_uid);
            rr = OnlineRoomRejectReason::room_full;
        }

        OnlineRelayJoinResponse resp{};
        if (rr == OnlineRoomRejectReason::none && sess != nullptr) {
            *sess = RelaySession{};
            sess->active = true;
            sess->authority_seat = OnlineSeat::host;
            sess->active_seat_mask = created.active_seat_mask;
            sess->migration_epoch = 0u;
            sess->session_id = created.session_id;
            sess->last_activity_tick = now_tick;
            sess->seats[0].connected = true;
            sess->seats[0].seat = OnlineSeat::host;
            sess->seats[0].player_uid = host_uid;
            sess->seats[0].last_seen_tick = now_tick;
            sess->seats[0].endpoint = sender;
            ++stats_.rooms_created;

            resp.accepted = true;
            resp.reject_reason = OnlineRoomRejectReason::none;
            resp.assigned_seat = OnlineSeat::host;
            resp.lobby_state = created.lobby_state;
            resp.active_seat_mask = created.active_seat_mask;
            resp.stage_id = created.config.stage_id;
            resp.mode = created.config.mode;
            resp.session_id = created.session_id;
            resp.invite_code = created.invite_code;
        } else {
            resp.accepted = false;
            resp.reject_reason = rr;
        }
        (void)send_join_reply(sender, resp);
        return;
    }

    if (dec.header.type == OnlinePacketType::room_join_request) {
        if (dec.header.payload_size != 44u || dec.payload[7] > 1u) {
            ++stats_.corrupt_rejected;
            return;
        }
        const std::string_view code_sv(reinterpret_cast<const char*>(dec.payload.data()), kOnlineInviteCodeLength);
        const OnlineSeat req_seat = static_cast<OnlineSeat>(dec.payload[6]);
        const OnlineMatchMode mode = static_cast<OnlineMatchMode>(dec.payload[7]);
        const std::uint32_t ruleset = tr_read_u32_le(dec.payload.data() + 8u);
        const std::uint64_t uid = tr_read_u64_le(dec.payload.data() + 12u);

        std::array<char, kOnlineMaxTagBytes> tag_buf{};
        std::memcpy(tag_buf.data(), dec.payload.data() + 20u, kOnlineMaxTagBytes);
        tag_buf[kOnlineMaxTagBytes - 1u] = '\0';
        const std::string_view tag_sv(tag_buf.data());

        OnlineSeat assigned = OnlineSeat::unassigned;
        OnlineRoomState joined{};
        OnlineRoomRejectReason rr = room_dir_.join_room_by_code(
            code_sv, uid, tag_sv, req_seat, mode, ruleset, assigned, joined, now_tick);

        OnlineRelayJoinResponse resp{};
        if (rr == OnlineRoomRejectReason::none) {
            RelaySession* sess = find_session_mut(joined.session_id);
            bool placed = false;
            if (sess != nullptr) {
                for (auto& slot : sess->seats) {
                    if (!slot.connected && !slot.allow_reconnect && slot.seat == OnlineSeat::unassigned) {
                        slot.connected = true;
                        slot.allow_reconnect = false;
                        slot.seat = assigned;
                        slot.reconnect_token = 0u;
                        slot.player_uid = uid;
                        slot.last_seen_tick = now_tick;
                        slot.endpoint = sender;
                        sess->active_seat_mask = joined.active_seat_mask;
                        sess->last_activity_tick = now_tick;
                        placed = true;
                        break;
                    }
                }
            }
            if (!placed) {
                (void)room_dir_.leave_room(joined.session_id, uid);
                rr = OnlineRoomRejectReason::room_full;
            } else {
                resp.accepted = true;
                resp.reject_reason = OnlineRoomRejectReason::none;
                resp.assigned_seat = assigned;
                resp.lobby_state = joined.lobby_state;
                resp.active_seat_mask = joined.active_seat_mask;
                resp.stage_id = joined.config.stage_id;
                resp.mode = joined.config.mode;
                resp.session_id = joined.session_id;
                resp.invite_code = joined.invite_code;
            }
        }
        if (rr != OnlineRoomRejectReason::none) {
            resp.accepted = false;
            resp.reject_reason = rr;
        }
        (void)send_join_reply(sender, resp);
        return;
    }

    if (dec.header.type == OnlinePacketType::matchmaking_ticket) {
        if (dec.header.payload_size != 52u || dec.payload[8] > 1u || dec.payload[9] > 1u) {
            ++stats_.corrupt_rejected;
            return;
        }
        OnlineMatchmakingDirTicket tk{};
        tk.player_uid = tr_read_u64_le(dec.payload.data());
        tk.queue_kind = static_cast<OnlineQueueKind>(dec.payload[8]);
        tk.mode = static_cast<OnlineMatchMode>(dec.payload[9]);
        tk.participant_cap = dec.payload[10];
        tk.stage_id = dec.payload[11];
        tk.max_latency_ms = tr_read_u16_le(dec.payload.data() + 12u);
        tk.reported_latency_ms = tr_read_u16_le(dec.payload.data() + 14u);
        tk.skill_rating = tr_read_u16_le(dec.payload.data() + 16u);
        tk.initial_skill_band = tr_read_u16_le(dec.payload.data() + 18u);
        tk.max_skill_band = tr_read_u16_le(dec.payload.data() + 20u);
        tk.widen_per_tick = tr_read_u16_le(dec.payload.data() + 22u);
        tk.ruleset_crc32 = tr_read_u32_le(dec.payload.data() + 24u);
        std::memcpy(tk.player_tag.bytes.data(), dec.payload.data() + 28u, kOnlineMaxTagBytes);

        std::uint64_t tid = 0u;
        const OnlineRoomRejectReason rr = matchmaker_.enqueue_random_ticket(tk, now_tick, tid);
        if (rr == OnlineRoomRejectReason::none) {
            register_pending_endpoint(tk.player_uid, sender);
        } else {
            OnlineRelayJoinResponse resp{};
            resp.accepted = false;
            resp.reject_reason = rr;
            (void)send_join_reply(sender, resp);
        }
        return;
    }
}

void OnlineUdpRelayBroker::handle_relay_packet(
    const OnlineWireFrame& raw_frame,
    const OnlineDecodedPacket& dec,
    OnlineIpEndpoint sender,
    std::uint64_t now_tick) noexcept {
    RelaySession* sess = find_session_mut(dec.header.session_id);
    if (sess == nullptr) {
        ++stats_.spoofed_rejected;
        return;
    }

    // Handle reconnect_request authentication: allows a dropped seat with allow_reconnect + matching
    // reconnect_token to re-bind from a new ephemeral UDP endpoint cleanly.
    if (dec.header.type == OnlinePacketType::reconnect_request) {
        OnlineReconnectRequestPayload req{};
        if (!decode_reconnect_request_payload(dec.payload.data(), dec.header.payload_size, req) ||
            req.seat != dec.header.sender_seat) {
            ++stats_.corrupt_rejected;
            return;
        }
        RelaySeatSlot* matched_slot = nullptr;
        for (auto& slot : sess->seats) {
            if (slot.seat == req.seat && slot.allow_reconnect &&
                slot.reconnect_token != 0u && slot.reconnect_token == req.reconnect_token) {
                matched_slot = &slot;
                break;
            }
        }
        if (matched_slot == nullptr) {
            ++stats_.spoofed_rejected;
            return;
        }
        matched_slot->connected = true;
        matched_slot->allow_reconnect = false;
        matched_slot->reconnect_token = 0u;
        matched_slot->endpoint = sender;
        matched_slot->last_seen_tick = now_tick;
        sess->last_activity_tick = now_tick;
        ++stats_.reconnects_relayed;

        for (const auto& dst : sess->seats) {
            if (dst.connected && dst.endpoint != sender) {
                if (socket_.send_frame(dst.endpoint, raw_frame)) {
                    ++stats_.packets_forwarded;
                }
            }
        }
        return;
    }

    // Strict anti-spoof verification: sender_seat must match registered UDP endpoint in this session.
    RelaySeatSlot* sender_slot = nullptr;
    for (auto& slot : sess->seats) {
        if (slot.connected && slot.seat == dec.header.sender_seat && slot.endpoint == sender) {
            sender_slot = &slot;
            break;
        }
    }
    if (sender_slot == nullptr) {
        ++stats_.spoofed_rejected;
        return;
    }

    // Spectators cannot inject gameplay inputs through the relay.
    if (dec.header.sender_seat == OnlineSeat::spectator &&
        (dec.header.type == OnlinePacketType::redundant_input ||
         dec.header.type == OnlinePacketType::lockstep_bundle ||
         dec.header.type == OnlinePacketType::host_migration)) {
        ++stats_.spoofed_rejected;
        return;
    }

    sender_slot->last_seen_tick = now_tick;
    sess->last_activity_tick = now_tick;

    // Targeted snapshot chunk delivery to target_seat.
    if (dec.header.type == OnlinePacketType::snapshot_chunk) {
        OnlineSnapshotChunkPayload chunk{};
        if (!decode_snapshot_chunk_payload(dec.payload.data(), dec.header.payload_size, chunk)) {
            ++stats_.corrupt_rejected;
            return;
        }
        for (const auto& dst : sess->seats) {
            if (dst.connected && dst.seat == chunk.target_seat && dst.endpoint != sender) {
                if (socket_.send_frame(dst.endpoint, raw_frame)) {
                    ++stats_.packets_forwarded;
                }
            }
        }
        return;
    }

    // Handle host migration verification & tracking.
    if (dec.header.type == OnlinePacketType::host_migration) {
        OnlineHostMigrationPayload hm{};
        if (!decode_host_migration_payload(dec.payload.data(), dec.header.payload_size, hm)) {
            ++stats_.corrupt_rejected;
            return;
        }
        if (hm.new_host_seat != dec.header.sender_seat) {
            ++stats_.spoofed_rejected;
            return;
        }
        for (auto& slot : sess->seats) {
            if (slot.connected && slot.seat == hm.old_host_seat) {
                slot.connected = false;
                slot.allow_reconnect = false;
            }
        }
        sess->authority_seat = hm.new_host_seat;
        if (hm.migration_epoch > sess->migration_epoch) {
            sess->migration_epoch = hm.migration_epoch;
        }
        ++stats_.host_migrations_relayed;
    }

    // Forward validated packet to all other connected peers in the session (NAT-safe isolation).
    for (const auto& dst : sess->seats) {
        if (dst.connected && dst.endpoint != sender) {
            if (socket_.send_frame(dst.endpoint, raw_frame)) {
                ++stats_.packets_forwarded;
            }
        }
    }

    if (dec.header.type == OnlinePacketType::disconnect_notice) {
        OnlineDisconnectPayload dc{};
        if (decode_disconnect_payload(dec.payload.data(), dec.header.payload_size, dc)) {
            for (auto& slot : sess->seats) {
                if (slot.seat == dc.seat && slot.connected) {
                    slot.connected = false;
                    if (dc.allow_reconnect != 0u && dc.reconnect_token != 0u) {
                        slot.allow_reconnect = true;
                        slot.reconnect_token = dc.reconnect_token;
                    } else {
                        slot.allow_reconnect = false;
                        slot.reconnect_token = 0u;
                        (void)room_dir_.leave_room(sess->session_id, slot.player_uid);
                    }
                }
            }
        }
    }
}

std::size_t OnlineUdpRelayBroker::poll_and_relay(std::uint64_t now_tick, std::size_t max_packets) noexcept {
    std::size_t processed = 0u;
    OnlineWireFrame frame{};
    OnlineIpEndpoint sender{};
    while (processed < max_packets) {
        const std::uint64_t rej_before = socket_.stats().packets_rejected;
        if (!socket_.poll_recv(frame, sender)) {
            const std::uint64_t rej_after = socket_.stats().packets_rejected;
            if (rej_after > rej_before) {
                stats_.corrupt_rejected += (rej_after - rej_before);
                ++processed;
                continue;
            }
            break;
        }

        OnlineDecodedPacket dec{};
        if (decode_wire_packet(frame.bytes.data(), frame.size, dec) != OnlineWireStatus::ok) {
            ++stats_.corrupt_rejected;
            ++processed;
            continue;
        }

        if (dec.header.type == OnlinePacketType::room_invite_query ||
            dec.header.type == OnlinePacketType::room_join_request ||
            dec.header.type == OnlinePacketType::matchmaking_ticket) {
            handle_control_packet(dec, sender, now_tick);
        } else {
            handle_relay_packet(frame, dec, sender, now_tick);
        }
        ++processed;
    }
    return processed;
}

std::size_t OnlineUdpRelayBroker::tick_matchmaking_and_notify(std::uint64_t now_tick) noexcept {
    std::size_t formed = 0u;
    OnlineRoomState room{};
    while (matchmaker_.tick_matchmaker(now_tick, room)) {
        RelaySession* sess = alloc_session();
        if (sess == nullptr) {
            break;
        }
        *sess = RelaySession{};
        sess->active = true;
        sess->authority_seat = OnlineSeat::host;
        sess->active_seat_mask = room.active_seat_mask;
        sess->migration_epoch = 0u;
        sess->session_id = room.session_id;
        sess->last_activity_tick = now_tick;

        for (std::size_t i = 0u; i < room.participant_count; ++i) {
            const OnlineParticipantEntry& p = room.participants[i];
            const OnlineIpEndpoint ep = consume_pending_endpoint(p.player_uid);
            sess->seats[i].connected = ep.valid();
            sess->seats[i].seat = p.seat;
            sess->seats[i].player_uid = p.player_uid;
            sess->seats[i].last_seen_tick = now_tick;
            sess->seats[i].endpoint = ep;

            if (ep.valid()) {
                OnlineRelayJoinResponse resp{};
                resp.accepted = true;
                resp.reject_reason = OnlineRoomRejectReason::none;
                resp.assigned_seat = p.seat;
                resp.lobby_state = room.lobby_state;
                resp.active_seat_mask = room.active_seat_mask;
                resp.stage_id = room.config.stage_id;
                resp.mode = room.config.mode;
                resp.session_id = room.session_id;
                resp.invite_code = room.invite_code;
                (void)send_join_reply(ep, resp);
            }
        }
        ++stats_.random_matches_formed;
        ++formed;
    }
    return formed;
}

std::size_t OnlineUdpRelayBroker::expire_idle_sessions(
    std::uint64_t now_tick,
    std::uint64_t idle_timeout_ticks) noexcept {
    std::size_t expired = 0u;
    for (auto& sess : sessions_) {
        if (sess.active && now_tick >= sess.last_activity_tick + idle_timeout_ticks) {
            for (const auto& slot : sess.seats) {
                if (slot.player_uid != 0u) {
                    (void)room_dir_.leave_room(sess.session_id, slot.player_uid);
                }
            }
            sess = RelaySession{};
            ++stats_.idle_sessions_expired;
            ++expired;
        }
    }
    return expired;
}

std::size_t OnlineUdpRelayBroker::detect_silent_timeouts(
    std::uint64_t now_tick,
    std::uint64_t silent_timeout_ticks) noexcept {
    std::size_t timed_out_count = 0u;
    for (auto& sess : sessions_) {
        if (!sess.active) {
            continue;
        }
        for (auto& slot : sess.seats) {
            if (!slot.connected || !is_active_player_seat(slot.seat)) {
                continue;
            }
            if (now_tick < slot.last_seen_tick + silent_timeout_ticks) {
                continue;
            }

            const OnlineSeat timed_out_seat = slot.seat;
            slot.connected = false;
            slot.allow_reconnect = false;
            slot.reconnect_token = 0u;
            (void)room_dir_.leave_room(sess.session_id, slot.player_uid);
            ++stats_.silent_timeouts_detected;
            ++timed_out_count;

            if (timed_out_seat == sess.authority_seat) {
                // Elect lowest remaining connected non-spectator seat and broadcast host_migration.
                std::size_t best_idx = sess.seats.size();
                for (std::size_t k = 0u; k < sess.seats.size(); ++k) {
                    const auto& cand = sess.seats[k];
                    if (cand.connected && is_active_player_seat(cand.seat)) {
                        if (best_idx == sess.seats.size() ||
                            static_cast<std::uint8_t>(cand.seat) < static_cast<std::uint8_t>(sess.seats[best_idx].seat)) {
                            best_idx = k;
                        }
                    }
                }
                if (best_idx < sess.seats.size()) {
                    const OnlineSeat new_host = sess.seats[best_idx].seat;
                    const std::uint64_t new_uid = sess.seats[best_idx].player_uid;
                    ++sess.migration_epoch;
                    sess.authority_seat = new_host;
                    ++stats_.host_migrations_relayed;

                    OnlineHostMigrationPayload hm{};
                    hm.old_host_seat = timed_out_seat;
                    hm.new_host_seat = new_host;
                    hm.active_seat_mask = sess.active_seat_mask;
                    hm.reason = OnlineDisconnectReason::timeout;
                    hm.migration_epoch = sess.migration_epoch;
                    hm.at_frame = 0u;
                    hm.new_host_uid = new_uid;

                    std::array<std::uint8_t, 32> raw_hm{};
                    std::uint16_t raw_hm_sz = 0u;
                    OnlineWireFrame hm_wf{};
                    if (encode_host_migration_payload(hm, raw_hm.data(), raw_hm.size(), raw_hm_sz) &&
                        encode_wire_packet(
                            OnlinePacketType::host_migration,
                            0u,
                            new_host,
                            sess.session_id,
                            next_tx_seq_++,
                            raw_hm.data(),
                            raw_hm_sz,
                            hm_wf)) {
                        for (const auto& dst : sess.seats) {
                            if (dst.connected) {
                                if (socket_.send_frame(dst.endpoint, hm_wf)) {
                                    ++stats_.packets_forwarded;
                                }
                            }
                        }
                    }
                }
            } else {
                OnlineDisconnectPayload dc{};
                dc.seat = timed_out_seat;
                dc.reason = OnlineDisconnectReason::timeout;
                dc.allow_reconnect = 0u;
                std::array<std::uint8_t, 16> raw_dc{};
                std::uint16_t raw_dc_sz = 0u;
                OnlineWireFrame dc_wf{};
                if (encode_disconnect_payload(dc, raw_dc.data(), raw_dc.size(), raw_dc_sz) &&
                    encode_wire_packet(
                        OnlinePacketType::disconnect_notice,
                        0u,
                        timed_out_seat,
                        sess.session_id,
                        next_tx_seq_++,
                        raw_dc.data(),
                        raw_dc_sz,
                        dc_wf)) {
                    for (const auto& dst : sess.seats) {
                        if (dst.connected) {
                            if (socket_.send_frame(dst.endpoint, dc_wf)) {
                                ++stats_.packets_forwarded;
                            }
                        }
                    }
                }
            }
        }
    }
    return timed_out_count;
}

std::size_t OnlineUdpRelayBroker::active_session_count() const noexcept {
    std::size_t n = 0u;
    for (const auto& s : sessions_) {
        if (s.active) {
            ++n;
        }
    }
    return n;
}

namespace {

bool append_relay_str(char* buf, std::size_t cap, std::size_t& pos, const char* s) noexcept {
    while (*s != '\0') {
        if (pos + 1u >= cap) {
            return false;
        }
        buf[pos++] = *s++;
    }
    return true;
}

bool append_relay_u64(char* buf, std::size_t cap, std::size_t& pos, std::uint64_t v) noexcept {
    char tmp[24]{};
    std::size_t len = 0u;
    do {
        tmp[len++] = static_cast<char>('0' + (v % 10u));
        v /= 10u;
    } while (v != 0u);
    if (pos + len + 1u >= cap) {
        return false;
    }
    for (std::size_t i = 0u; i < len; ++i) {
        buf[pos++] = tmp[len - 1u - i];
    }
    return true;
}

} // namespace

bool export_relay_broker_json(
    const OnlineUdpRelayBroker& broker,
    char* out_buf,
    std::size_t capacity,
    std::size_t& out_len) noexcept {
    if (out_buf == nullptr || capacity == 0u) {
        return false;
    }
    const OnlineRelayStats& st = broker.stats();
    std::size_t pos = 0u;
    const bool ok =
        append_relay_str(out_buf, capacity, pos, "{\"bound_port\":") &&
        append_relay_u64(out_buf, capacity, pos, broker.bound_port()) &&
        append_relay_str(out_buf, capacity, pos, ",\"active_sessions\":") &&
        append_relay_u64(out_buf, capacity, pos, broker.active_session_count()) &&
        append_relay_str(out_buf, capacity, pos, ",\"queue_size\":") &&
        append_relay_u64(out_buf, capacity, pos, broker.matchmaking_directory().queue_size()) &&
        append_relay_str(out_buf, capacity, pos, ",\"packets_forwarded\":") &&
        append_relay_u64(out_buf, capacity, pos, st.packets_forwarded) &&
        append_relay_str(out_buf, capacity, pos, ",\"spoofed_rejected\":") &&
        append_relay_u64(out_buf, capacity, pos, st.spoofed_rejected) &&
        append_relay_str(out_buf, capacity, pos, ",\"corrupt_rejected\":") &&
        append_relay_u64(out_buf, capacity, pos, st.corrupt_rejected) &&
        append_relay_str(out_buf, capacity, pos, ",\"idle_sessions_expired\":") &&
        append_relay_u64(out_buf, capacity, pos, st.idle_sessions_expired) &&
        append_relay_str(out_buf, capacity, pos, ",\"rooms_created\":") &&
        append_relay_u64(out_buf, capacity, pos, st.rooms_created) &&
        append_relay_str(out_buf, capacity, pos, ",\"random_matches_formed\":") &&
        append_relay_u64(out_buf, capacity, pos, st.random_matches_formed) &&
        append_relay_str(out_buf, capacity, pos, ",\"host_migrations_relayed\":") &&
        append_relay_u64(out_buf, capacity, pos, st.host_migrations_relayed) &&
        append_relay_str(out_buf, capacity, pos, ",\"silent_timeouts_detected\":") &&
        append_relay_u64(out_buf, capacity, pos, st.silent_timeouts_detected) &&
        append_relay_str(out_buf, capacity, pos, ",\"reconnects_relayed\":") &&
        append_relay_u64(out_buf, capacity, pos, st.reconnects_relayed) &&
        append_relay_str(out_buf, capacity, pos, "}");
    if (!ok) {
        out_buf[0] = '\0';
        out_len = 0u;
        return false;
    }
    out_buf[pos] = '\0';
    out_len = pos;
    return true;
}

std::string export_relay_broker_json(const OnlineUdpRelayBroker& broker) {
    char buf[768]{};
    std::size_t len = 0u;
    if (!export_relay_broker_json(broker, buf, sizeof(buf), len)) {
        return {};
    }
    return std::string(buf, len);
}

} // namespace captain::online
