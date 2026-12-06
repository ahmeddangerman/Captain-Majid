#include "captain/classic_online_transport.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

thread_local bool g_track_thread_heap_allocs = false;
std::atomic<std::size_t> g_tracked_heap_allocs{0u};

} // namespace

#if defined(_MSC_VER)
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

#if defined(_MSC_VER)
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

namespace {

using namespace captain::online;

std::size_t g_checks = 0u;

void check_impl(bool condition, const char* expr, int line) {
    ++g_checks;
    if (!condition) {
        throw std::runtime_error(std::string("line ") + std::to_string(line) + ": " + expr);
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

struct MockMatchSim {
    std::uint32_t frame = 0u;
    std::uint32_t ball_x = 12800u;
    std::uint32_t ball_y = 9600u;
    std::uint64_t rng = 0x55AA123499887766ULL;

    void step(const OnlineConfirmedFrameInputs& in) noexcept {
        ++frame;
        for (std::uint8_t i = 0u; i < 2u; ++i) {
            const std::uint32_t h = in.inputs[i].held;
            const std::uint32_t p = in.inputs[i].pressed;
            ball_x += (h & 0x03u) * (i + 1u);
            ball_y += ((h >> 2u) & 0x03u) * (i + 1u);
            rng ^= (static_cast<std::uint64_t>(h) << (i * 8u)) |
                   (static_cast<std::uint64_t>(p) << (16u + i * 8u));
            rng = (rng * 6364136223846793005ULL) + 1442695040888963407ULL;
        }
    }

    std::uint64_t checksum64() const noexcept {
        std::array<std::uint8_t, 20> buf{};
        std::memcpy(buf.data(), &frame, 4u);
        std::memcpy(buf.data() + 4u, &ball_x, 4u);
        std::memcpy(buf.data() + 8u, &ball_y, 4u);
        std::memcpy(buf.data() + 12u, &rng, 8u);
        return compute_fnv1a_64(buf.data(), buf.size());
    }

    void serialize(std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes>& out, std::uint32_t& out_sz) const noexcept {
        out.fill(0u);
        std::memcpy(out.data(), &frame, 4u);
        std::memcpy(out.data() + 4u, &ball_x, 4u);
        std::memcpy(out.data() + 8u, &ball_y, 4u);
        std::memcpy(out.data() + 12u, &rng, 8u);
        out_sz = 20u;
    }

    bool deserialize(const std::uint8_t* ptr, std::uint32_t sz) noexcept {
        if (ptr == nullptr || sz != 20u) {
            return false;
        }
        std::memcpy(&frame, ptr, 4u);
        std::memcpy(&ball_x, ptr + 4u, 4u);
        std::memcpy(&ball_y, ptr + 8u, 4u);
        std::memcpy(&rng, ptr + 12u, 8u);
        return true;
    }
};

OnlineInputButtons sample_input(std::uint8_t seat_idx, std::uint32_t frame) noexcept {
    const std::uint32_t bucket = frame / 5u;
    return OnlineInputButtons{
        static_cast<std::uint8_t>(((bucket * 7u + seat_idx * 5u) ^ (frame & 0x01u)) & 0x0Fu),
        static_cast<std::uint8_t>((frame % 7u == seat_idx) ? 0x10u : 0x00u)
    };
}

void test_udp_socket_ephemeral_bind_rejections_and_teardown() {
    OnlineUdpSocket rx;
    OnlineUdpSocket tx;
    CHECK(rx.open_localhost(0u));
    CHECK(tx.open_localhost(0u));
    CHECK(rx.is_open() && tx.is_open());
    CHECK(rx.bound_port() != 0u && tx.bound_port() != 0u);
    CHECK(rx.bound_port() != tx.bound_port());

    // Move construction / assignment leaves moved-from socket closed cleanly.
    OnlineUdpSocket rx_moved(std::move(rx));
    CHECK(!rx.is_open());
    CHECK(rx_moved.is_open());
    const OnlineIpEndpoint rx_ep = rx_moved.local_endpoint();

    // Sentinel output buffers to verify atomic rejection on corrupt/oversized UDP packets.
    OnlineWireFrame frame_sentinel{};
    std::memset(&frame_sentinel, 0xA5, sizeof(frame_sentinel));
    OnlineIpEndpoint sender_sentinel{};
    std::memset(&sender_sentinel, 0x5A, sizeof(sender_sentinel));

    OnlineWireFrame out_frame = frame_sentinel;
    OnlineIpEndpoint out_sender = sender_sentinel;

    // 1. Non-CMJNET01 garbage datagram.
    const std::array<std::uint8_t, 12> garbage{'G', 'A', 'R', 'B', 'A', 'G', 'E', '!', 1, 2, 3, 4};
    CHECK(tx.send_raw_bytes(rx_ep, garbage.data(), garbage.size()));

    // 2. Truncated CMJNET01 datagram.
    const std::array<std::uint8_t, 16> trunc{'C', 'M', 'J', 'N', 'E', 'T', '0', '1', 1, 0, 12, 0, 0, 0, 0, 0};
    CHECK(tx.send_raw_bytes(rx_ep, trunc.data(), trunc.size()));

    // 3. Oversized datagram (> kOnlineMaxWirePacketBytes).
    std::array<std::uint8_t, 800> oversized{};
    oversized.fill(0x77u);
    CHECK(tx.send_raw_bytes(rx_ep, oversized.data(), oversized.size()));

    // 4. Valid CMJNET01 frame with 1-bit flipped in payload (CRC32 mismatch).
    OnlinePingPongPayload ping{0x1234u, 0u, 9999ULL};
    std::array<std::uint8_t, 16> ping_bytes{};
    std::uint16_t ping_sz = 0u;
    CHECK(encode_ping_pong_payload(ping, ping_bytes.data(), ping_bytes.size(), ping_sz));
    OnlineWireFrame bad_crc_frame{};
    CHECK(encode_wire_packet(
        OnlinePacketType::ping, 0u, OnlineSeat::host, 1ULL, 1u, ping_bytes.data(), ping_sz, bad_crc_frame));
    bad_crc_frame.bytes[kOnlineWireHeaderSize + 2u] ^= 0x01u;
    CHECK(tx.send_raw_bytes(rx_ep, bad_crc_frame.bytes.data(), bad_crc_frame.size));

    // Poll until OS delivers all 4 bad datagrams and verify all 4 are atomically rejected.
    for (int attempt = 0; attempt < 50 && rx_moved.stats().packets_rejected < 4u; ++attempt) {
        OnlineWireStatus st = OnlineWireStatus::ok;
        CHECK(!rx_moved.poll_recv(out_frame, out_sender, &st));
        CHECK(std::memcmp(&out_frame, &frame_sentinel, sizeof(out_frame)) == 0);
        CHECK(std::memcmp(&out_sender, &sender_sentinel, sizeof(out_sender)) == 0);
        if (rx_moved.stats().packets_rejected < 4u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    CHECK(rx_moved.stats().packets_rejected == 4u);
    CHECK(rx_moved.stats().packets_received == 0u);

    // Now send a valid CMJNET01 frame and verify delivery.
    OnlineWireFrame valid_frame{};
    CHECK(encode_wire_packet(
        OnlinePacketType::ping, 0u, OnlineSeat::guest, 0xABCDULL, 9u, ping_bytes.data(), ping_sz, valid_frame));
    CHECK(tx.send_frame(rx_ep, valid_frame));

    bool got_valid = false;
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (rx_moved.poll_recv(out_frame, out_sender)) {
            got_valid = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(got_valid);
    CHECK(out_frame.size == valid_frame.size);
    CHECK(out_sender == tx.local_endpoint());

    // Graceful teardown (including sending to a closed port must not cause fatal socket error).
    rx_moved.close();
    CHECK(!rx_moved.is_open());
    (void)tx.send_frame(rx_ep, valid_frame);
    OnlineWireFrame dummy_f{};
    OnlineIpEndpoint dummy_ep{};
    (void)tx.poll_recv(dummy_f, dummy_ep);
    tx.close();
    CHECK(!tx.is_open());
}

void test_live_udp_invite_negotiate_lockstep_rollback_and_spectator() {
    auto dir = std::make_unique<OnlineRoomDirectory>(0x2026ULL, std::uint16_t{0x1A2Bu});
    auto host_peer = std::make_unique<OnlineUdpTransportPeer>();
    auto guest_peer = std::make_unique<OnlineUdpTransportPeer>();
    auto spec_peer = std::make_unique<OnlineUdpTransportPeer>();

    CHECK(host_peer->bind_localhost(0u));
    CHECK(guest_peer->bind_localhost(0u));
    CHECK(spec_peer->bind_localhost(0u));

    const OnlineIpEndpoint host_ep = host_peer->local_endpoint();
    const OnlineIpEndpoint guest_ep = guest_peer->local_endpoint();
    const OnlineIpEndpoint spec_ep = spec_peer->local_endpoint();
    CHECK(host_peer->set_peer_endpoint(OnlineSeat::guest, guest_ep));
    CHECK(host_peer->set_peer_endpoint(OnlineSeat::spectator, spec_ep));
    CHECK(guest_peer->set_peer_endpoint(OnlineSeat::host, host_ep));
    CHECK(guest_peer->set_peer_endpoint(OnlineSeat::spectator, spec_ep));
    CHECK(spec_peer->set_peer_endpoint(OnlineSeat::host, host_ep));

    // 1. Host creates invited room with 6-char Crockford Base32 invite code.
    OnlineRoomConfig room_cfg{};
    room_cfg.mode = OnlineMatchMode::classic_original;
    room_cfg.participant_cap = 2u;
    room_cfg.spectator_cap = 1u;
    room_cfg.redundant_window = 6u;
    room_cfg.stage_id = 1u;
    room_cfg.ruleset_crc32 = 0x11223344u;

    OnlineRoomState room{};
    CHECK(dir->create_invited_room(room_cfg, 1001u, "HostTsubasa", room) == OnlineRoomRejectReason::none);
    CHECK(std::strlen(room.invite_code.text.data()) == 6u);

    // 2. Guest & Spectator send 6-char invite join requests over real localhost UDP sockets!
    auto send_join_req = [&](OnlineUdpTransportPeer& tx_peer, std::uint64_t uid, OnlineSeat req_seat) {
        std::array<std::uint8_t, 16> join_pl{};
        std::memcpy(join_pl.data(), room.invite_code.text.data(), 6u);
        join_pl[6] = static_cast<std::uint8_t>(req_seat);
        join_pl[7] = static_cast<std::uint8_t>(OnlineMatchMode::classic_original);
        join_pl[8] = static_cast<std::uint8_t>(uid & 0xFFu);
        join_pl[9] = static_cast<std::uint8_t>((uid >> 8u) & 0xFFu);
        join_pl[10] = static_cast<std::uint8_t>((uid >> 16u) & 0xFFu);
        join_pl[11] = static_cast<std::uint8_t>((uid >> 24u) & 0xFFu);
        OnlineWireFrame wf{};
        CHECK(encode_wire_packet(
            OnlinePacketType::room_join_request, 0u, req_seat, room.session_id, 1u, join_pl.data(), 12u, wf));
        CHECK(tx_peer.send_frame_to_seat(OnlineSeat::host, wf));
    };
    send_join_req(*guest_peer, 2002u, OnlineSeat::guest);
    send_join_req(*spec_peer, 3003u, OnlineSeat::spectator);

    // Host processes UDP join requests via OnlineRoomDirectory and sends room_join_response back over UDP.
    int joins_handled = 0;
    for (int attempt = 0; attempt < 200 && joins_handled < 2; ++attempt) {
        OnlineWireFrame rx_f{};
        OnlineIpEndpoint rx_ep{};
        if (host_peer->poll_raw_frame(rx_f, rx_ep)) {
            OnlineDecodedPacket dec{};
            CHECK(decode_wire_packet(rx_f.bytes.data(), rx_f.size, dec) == OnlineWireStatus::ok);
            CHECK(dec.header.type == OnlinePacketType::room_join_request);
            CHECK(dec.header.payload_size == 12u);
            std::string_view code_sv(reinterpret_cast<const char*>(dec.payload.data()), 6u);
            const OnlineSeat req_seat = static_cast<OnlineSeat>(dec.payload[6]);
            const OnlineMatchMode req_mode = static_cast<OnlineMatchMode>(dec.payload[7]);
            const std::uint64_t uid = static_cast<std::uint64_t>(dec.payload[8]) |
                                      (static_cast<std::uint64_t>(dec.payload[9]) << 8u) |
                                      (static_cast<std::uint64_t>(dec.payload[10]) << 16u) |
                                      (static_cast<std::uint64_t>(dec.payload[11]) << 24u);
            OnlineSeat assigned = OnlineSeat::unassigned;
            CHECK(dir->join_room_by_code(
                      code_sv, uid, "Peer", req_seat, req_mode, 0x11223344u, assigned, room) ==
                  OnlineRoomRejectReason::none);

            std::array<std::uint8_t, 8> resp{
                static_cast<std::uint8_t>(assigned),
                static_cast<std::uint8_t>(room.lobby_state),
                room.active_seat_mask,
                room.config.stage_id,
                0u, 0u, 0u, 0u};
            OnlineWireFrame resp_f{};
            CHECK(encode_wire_packet(
                OnlinePacketType::room_join_response, 0u, OnlineSeat::host, room.session_id,
                static_cast<std::uint32_t>(joins_handled + 1), resp.data(), 8u, resp_f));
            CHECK(host_peer->send_frame_to_endpoint(rx_ep, resp_f));
            ++joins_handled;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    CHECK(joins_handled == 2);

    auto wait_join_resp = [&](OnlineUdpTransportPeer& rx_peer, OnlineSeat expected_seat) {
        bool ok = false;
        for (int attempt = 0; attempt < 200; ++attempt) {
            OnlineWireFrame f{};
            OnlineIpEndpoint ep{};
            if (rx_peer.poll_raw_frame(f, ep)) {
                OnlineDecodedPacket dec{};
                CHECK(decode_wire_packet(f.bytes.data(), f.size, dec) == OnlineWireStatus::ok);
                CHECK(dec.header.type == OnlinePacketType::room_join_response);
                CHECK(static_cast<OnlineSeat>(dec.payload[0]) == expected_seat);
                ok = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(ok);
    };
    wait_join_resp(*guest_peer, OnlineSeat::guest);
    wait_join_resp(*spec_peer, OnlineSeat::spectator);

    // 3. Rules negotiation -> ready -> lock -> start match.
    CHECK(dir->negotiate_rules(room.session_id, 1001u, 34u, OnlineMatchMode::rebirth_fx, 0xCAFEBABEu, room) ==
          OnlineRoomRejectReason::none);
    CHECK(dir->set_participant_ready(room.session_id, 2002u, true, room) == OnlineRoomRejectReason::none);
    CHECK(dir->lock_rules(room.session_id, 1001u, room) == OnlineRoomRejectReason::none);
    CHECK(dir->start_match(room.session_id, 1001u, room) == OnlineRoomRejectReason::none);
    CHECK(room.lobby_state == OnlineLobbyState::in_match);

    // 4. 300-frame live OS-socket UDP lockstep + rollback window + spectator convergence (allocs == 0!).
    auto host_sess = std::make_unique<OnlineLockstepSession>();
    auto guest_sess = std::make_unique<OnlineLockstepSession>();
    auto spec_sess = std::make_unique<OnlineLockstepSession>();
    auto host_rb = std::make_unique<OnlineRollbackInputWindow>();

    CHECK(host_sess->initialize(OnlineLockstepConfig{room.session_id, OnlineSeat::host, 0x03u, 6u, 0u, 20u, 180u, true}));
    CHECK(guest_sess->initialize(OnlineLockstepConfig{room.session_id, OnlineSeat::guest, 0x03u, 6u, 0u, 20u, 180u, true}));
    CHECK(spec_sess->initialize(OnlineLockstepConfig{room.session_id, OnlineSeat::spectator, 0x03u, 6u, 0u, 20u, 180u, true}));
    CHECK(host_rb->initialize(0x03u, 16u));

    MockMatchSim sim_host{};
    MockMatchSim sim_guest{};
    MockMatchSim sim_spec{};
    MockMatchSim sim_rb{};
    MockMatchSim sim_ref{};

    const std::uint32_t target_frames = 300u;
    for (std::uint32_t f = 0u; f < target_frames; ++f) {
        OnlineConfirmedFrameInputs ref_in{};
        ref_in.frame = f;
        ref_in.active_seat_mask = 0x03u;
        ref_in.inputs[0] = sample_input(0u, f);
        ref_in.inputs[1] = sample_input(1u, f);
        sim_ref.step(ref_in);
    }

    std::uint32_t sent_frames = 0u;
    OnlineConfirmedFrameInputs stepped{};
    std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes> rb_snap{};
    std::uint32_t rb_snap_sz = 0u;

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    for (int iter = 0; iter < 5000; ++iter) {
        if (host_sess->confirmed_frame() >= target_frames &&
            guest_sess->confirmed_frame() >= target_frames &&
            spec_sess->confirmed_frame() >= target_frames &&
            host_rb->confirmed_frame() >= target_frames) {
            break;
        }

        const std::uint32_t min_conf = std::min(
            host_sess->confirmed_frame(),
            std::min(guest_sess->confirmed_frame(), spec_sess->confirmed_frame()));

        // Speculatively step rollback window ahead of remote guest confirm.
        if (host_rb->speculative_frame() < target_frames &&
            host_rb->speculative_frame() < host_rb->confirmed_frame() + 8u) {
            const std::uint32_t rf = host_rb->speculative_frame();
            sim_rb.serialize(rb_snap, rb_snap_sz);
            (void)host_rb->record_pre_frame_state(rf, rb_snap.data(), rb_snap_sz, sim_rb.checksum64());
            OnlineConfirmedFrameInputs spec_in{};
            std::uint8_t pred_mask = 0u;
            if (host_rb->stage_speculative_frame(rf, OnlineSeat::host, sample_input(0u, rf), spec_in, pred_mask)) {
                sim_rb.step(spec_in);
            }
        }

        if (sent_frames < target_frames && sent_frames < min_conf + 16u) {
            (void)host_sess->submit_local_input(sample_input(0u, sent_frames));
            (void)guest_sess->submit_local_input(sample_input(1u, sent_frames));
            ++sent_frames;
        } else if ((iter % 4) == 0) {
            if (!host_sess->emit_recovery_for_lagging_peers()) {
                (void)host_sess->emit_redundant_keepalive();
            }
            if (!guest_sess->emit_recovery_for_lagging_peers()) {
                (void)guest_sess->emit_redundant_keepalive();
            }
        }

        // Real OS UDP send!
        (void)host_peer->flush_session_outgoing(*host_sess, 0x12u);  // guest (bit 1) + spectator (bit 4)
        (void)guest_peer->flush_session_outgoing(*guest_sess, 0x11u); // host (bit 0) + spectator (bit 4)

        // Real OS UDP non-blocking poll!
        const std::size_t rx_h = host_peer->poll_into_session(*host_sess, 64u);
        const std::size_t rx_g = guest_peer->poll_into_session(*guest_sess, 64u);
        const std::size_t rx_s = spec_peer->poll_into_session(*spec_sess, 64u);

        while (host_sess->confirmed_frame() < target_frames && host_sess->try_step_lockstep(stepped)) {
            sim_host.step(stepped);
            (void)host_rb->confirm_authoritative_input(stepped.frame, OnlineSeat::guest, stepped.inputs[1]);
            if (stepped.frame % 20u == 0u) {
                (void)host_sess->record_local_checksum(stepped.frame, sim_host.checksum64(), true);
            }
        }
        if (host_rb->needs_rollback()) {
            const std::uint32_t spec_end = host_rb->speculative_frame();
            std::uint32_t r_frame = 0u;
            const std::uint8_t* r_ptr = nullptr;
            std::uint32_t r_sz = 0u;
            std::uint64_t r_cs = 0u;
            if (host_rb->rollback_to_confirmed_frame(r_frame, r_ptr, r_sz, r_cs)) {
                (void)sim_rb.deserialize(r_ptr, r_sz);
                for (std::uint32_t rf = r_frame; rf < spec_end; ++rf) {
                    sim_rb.serialize(rb_snap, rb_snap_sz);
                    (void)host_rb->record_pre_frame_state(rf, rb_snap.data(), rb_snap_sz, sim_rb.checksum64());
                    OnlineConfirmedFrameInputs re_in{};
                    std::uint8_t pred_mask = 0u;
                    if (host_rb->stage_speculative_frame(rf, OnlineSeat::host, sample_input(0u, rf), re_in, pred_mask)) {
                        sim_rb.step(re_in);
                    }
                }
            }
        }

        while (guest_sess->confirmed_frame() < target_frames && guest_sess->try_step_lockstep(stepped)) {
            sim_guest.step(stepped);
            if (stepped.frame % 20u == 0u) {
                (void)guest_sess->record_local_checksum(stepped.frame, sim_guest.checksum64(), true);
            }
        }
        while (spec_sess->confirmed_frame() < target_frames && spec_sess->try_step_lockstep(stepped)) {
            sim_spec.step(stepped);
        }

        if (rx_h == 0u && rx_g == 0u && rx_s == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    g_track_thread_heap_allocs = false;
    const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

    CHECK(allocs == 0u);
    CHECK(host_sess->confirmed_frame() == target_frames);
    CHECK(guest_sess->confirmed_frame() == target_frames);
    CHECK(spec_sess->confirmed_frame() == target_frames);
    CHECK(host_rb->confirmed_frame() == target_frames);
    CHECK(host_rb->mispredict_rollback_count() > 0u);
    CHECK(sim_host.checksum64() == sim_ref.checksum64());
    CHECK(sim_guest.checksum64() == sim_ref.checksum64());
    CHECK(sim_spec.checksum64() == sim_ref.checksum64());
    CHECK(sim_rb.checksum64() == sim_ref.checksum64());
    CHECK(!host_sess->desync_report().detected);
    CHECK(!guest_sess->desync_report().detected);
    CHECK(host_peer->stats().packets_sent >= 300u);
    CHECK(guest_peer->stats().packets_received >= 300u);
    CHECK(spec_peer->stats().packets_received >= 600u);

    host_peer->close();
    guest_peer->close();
    spec_peer->close();
    CHECK(!host_peer->is_bound() && !guest_peer->is_bound() && !spec_peer->is_bound());
}

struct MockMatchSim4P {
    std::uint32_t frame = 0u;
    std::uint32_t ball_x = 12800u;
    std::uint32_t ball_y = 9600u;
    std::uint64_t rng = 0x9988776655443322ULL;

    void step(const OnlineConfirmedFrameInputs& in) noexcept {
        ++frame;
        for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
            if ((in.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                continue;
            }
            const std::uint32_t h = in.inputs[i].held;
            const std::uint32_t p = in.inputs[i].pressed;
            ball_x += (h & 0x03u) * (i + 1u);
            ball_y += ((h >> 2u) & 0x03u) * (i + 1u);
            rng ^= (static_cast<std::uint64_t>(h) << (i * 8u)) |
                   (static_cast<std::uint64_t>(p) << (32u + i * 8u));
            rng = (rng * 6364136223846793005ULL) + 1442695040888963407ULL;
        }
    }

    std::uint64_t checksum64() const noexcept {
        std::array<std::uint8_t, 20> buf{};
        std::memcpy(buf.data(), &frame, 4u);
        std::memcpy(buf.data() + 4u, &ball_x, 4u);
        std::memcpy(buf.data() + 8u, &ball_y, 4u);
        std::memcpy(buf.data() + 12u, &rng, 8u);
        return compute_fnv1a_64(buf.data(), buf.size());
    }

    void serialize(std::array<std::uint8_t, 1024>& out) const noexcept {
        out.fill(0u);
        std::memcpy(out.data(), &frame, 4u);
        std::memcpy(out.data() + 4u, &ball_x, 4u);
        std::memcpy(out.data() + 8u, &ball_y, 4u);
        std::memcpy(out.data() + 12u, &rng, 8u);
    }

    bool deserialize(const std::uint8_t* ptr, std::uint32_t sz) noexcept {
        if (ptr == nullptr || sz < 20u) {
            return false;
        }
        std::memcpy(&frame, ptr, 4u);
        std::memcpy(&ball_x, ptr + 4u, 4u);
        std::memcpy(&ball_y, ptr + 8u, 4u);
        std::memcpy(&rng, ptr + 12u, 8u);
        return true;
    }
};

void test_relay_broker_matchmaking_spoof_rejection_and_idle_expiry() {
    auto broker = std::make_unique<OnlineUdpRelayBroker>(0x5555ULL, std::uint16_t{0x1A2Bu});
    CHECK(broker->bind_localhost(0u));
    const OnlineIpEndpoint relay_ep = broker->local_endpoint();

    std::array<std::unique_ptr<OnlineUdpTransportPeer>, 4> peers{};
    for (std::size_t i = 0u; i < 4u; ++i) {
        peers[i] = std::make_unique<OnlineUdpTransportPeer>();
        CHECK(peers[i]->bind_localhost(0u));
    }
    OnlineUdpSocket rogue;
    CHECK(rogue.open_localhost(0u));

    auto make_ticket = [](std::uint64_t uid, OnlineMatchMode mode) {
        OnlineMatchmakingDirTicket tk{};
        tk.player_uid = uid;
        tk.queue_kind = OnlineQueueKind::random_matchmaking;
        tk.mode = mode;
        tk.participant_cap = 2u;
        tk.stage_id = 10u;
        tk.max_latency_ms = 120u;
        tk.reported_latency_ms = 30u;
        tk.skill_rating = 1000u;
        tk.initial_skill_band = 200u;
        tk.max_skill_band = 500u;
        tk.widen_per_tick = 10u;
        tk.ruleset_crc32 = 0x7777u;
        return tk;
    };

    // Send 2 Classic Original + 2 Rebirth FX tickets via real OS UDP to the relay broker.
    OnlineWireFrame wf{};
    CHECK(build_relay_matchmaking_packet(make_ticket(101u, OnlineMatchMode::classic_original), 1u, wf));
    CHECK(peers[0]->send_frame_to_endpoint(relay_ep, wf));
    CHECK(build_relay_matchmaking_packet(make_ticket(102u, OnlineMatchMode::rebirth_fx), 1u, wf));
    CHECK(peers[1]->send_frame_to_endpoint(relay_ep, wf));
    CHECK(build_relay_matchmaking_packet(make_ticket(103u, OnlineMatchMode::classic_original), 1u, wf));
    CHECK(peers[2]->send_frame_to_endpoint(relay_ep, wf));
    CHECK(build_relay_matchmaking_packet(make_ticket(104u, OnlineMatchMode::rebirth_fx), 1u, wf));
    CHECK(peers[3]->send_frame_to_endpoint(relay_ep, wf));

    for (int attempt = 0; attempt < 100 && broker->matchmaking_directory().queue_size() < 4u; ++attempt) {
        if (broker->poll_and_relay(10u, 32u) == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    CHECK(broker->matchmaking_directory().queue_size() == 4u);
    CHECK(broker->tick_matchmaking_and_notify(10u) == 2u);
    CHECK(broker->active_session_count() == 2u);

    std::array<OnlineRelayJoinResponse, 4> resps{};
    for (std::size_t i = 0u; i < 4u; ++i) {
        bool got = false;
        for (int attempt = 0; attempt < 100; ++attempt) {
            OnlineWireFrame rx_f{};
            OnlineIpEndpoint rx_ep{};
            if (peers[i]->poll_raw_frame(rx_f, rx_ep) && decode_relay_join_response(rx_f, resps[i])) {
                got = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(got && resps[i].accepted);
    }
    CHECK(resps[0].mode == OnlineMatchMode::classic_original && resps[2].mode == OnlineMatchMode::classic_original);
    CHECK(resps[0].session_id == resps[2].session_id);
    CHECK(resps[1].mode == OnlineMatchMode::rebirth_fx && resps[3].mode == OnlineMatchMode::rebirth_fx);
    CHECK(resps[1].session_id == resps[3].session_id);
    CHECK(resps[0].session_id != resps[1].session_id);

    // Inject raw garbage & spoofed sender_seat packet from rogue UDP port -> relay rejects atomically!
    const std::array<std::uint8_t, 10> bad_bytes{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    CHECK(rogue.send_raw_bytes(relay_ep, bad_bytes.data(), bad_bytes.size()));

    OnlineRedundantInputPayload spoof_pl{};
    spoof_pl.latest_frame = 0u;
    spoof_pl.sender_seat = OnlineSeat::host;
    spoof_pl.sample_count = 1u;
    std::array<std::uint8_t, 32> spoof_raw{};
    std::uint16_t spoof_sz = 0u;
    CHECK(encode_redundant_input_payload(spoof_pl, spoof_raw.data(), spoof_raw.size(), spoof_sz));
    OnlineWireFrame spoof_wf{};
    CHECK(encode_wire_packet(
        OnlinePacketType::redundant_input, 0u, OnlineSeat::host, resps[0].session_id, 1u, spoof_raw.data(), spoof_sz, spoof_wf));
    CHECK(rogue.send_frame(relay_ep, spoof_wf));

    for (int attempt = 0; attempt < 100 &&
                          (broker->stats().corrupt_rejected < 1u || broker->stats().spoofed_rejected < 1u);
         ++attempt) {
        if (broker->poll_and_relay(20u, 32u) == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    CHECK(broker->stats().corrupt_rejected >= 1u);
    CHECK(broker->stats().spoofed_rejected >= 1u);
    CHECK(broker->stats().packets_forwarded == 0u);

    // Verify idle session expiry.
    CHECK(broker->expire_idle_sessions(500u, 300u) == 2u);
    CHECK(broker->active_session_count() == 0u);
    CHECK(broker->stats().idle_sessions_expired == 2u);

    rogue.close();
    for (auto& p : peers) {
        p->close();
    }
    broker->close();
}

void test_live_udp_relay_4p_coop_late_join_spectator_and_host_migration() {
    auto broker = std::make_unique<OnlineUdpRelayBroker>(0x4444ULL, std::uint16_t{0x1A2Bu});
    CHECK(broker->bind_localhost(0u));
    const OnlineIpEndpoint relay_ep = broker->local_endpoint();

    std::array<std::unique_ptr<OnlineUdpTransportPeer>, 5> peers{};
    for (std::size_t i = 0u; i < 5u; ++i) {
        peers[i] = std::make_unique<OnlineUdpTransportPeer>();
        CHECK(peers[i]->bind_localhost(0u));
    }

    // 1. Host creates 4-player + 1-spectator room through relay broker over real UDP.
    OnlineRoomConfig cfg{};
    cfg.mode = OnlineMatchMode::rebirth_fx;
    cfg.participant_cap = 4u;
    cfg.spectator_cap = 1u;
    cfg.redundant_window = 6u;
    cfg.stage_id = 34u;
    cfg.ruleset_crc32 = 0x4444ABCDu;

    OnlineWireFrame ctrl_wf{};
    CHECK(build_relay_create_room_packet(5001u, "HostTsubasa", cfg, 1u, ctrl_wf));
    CHECK(peers[0]->send_frame_to_endpoint(relay_ep, ctrl_wf));

    auto wait_reply = [&](std::size_t peer_idx) -> OnlineRelayJoinResponse {
        OnlineRelayJoinResponse r{};
        bool got = false;
        for (int attempt = 0; attempt < 200; ++attempt) {
            (void)broker->poll_and_relay(1u, 32u);
            OnlineWireFrame rx_f{};
            OnlineIpEndpoint rx_ep{};
            if (peers[peer_idx]->poll_raw_frame(rx_f, rx_ep) && decode_relay_join_response(rx_f, r)) {
                got = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(got && r.accepted);
        return r;
    };

    const OnlineRelayJoinResponse host_resp = wait_reply(0u);
    const std::uint64_t session_id = host_resp.session_id;
    const std::string invite_code(host_resp.invite_code.text.data());
    CHECK(invite_code.size() == 6u);

    // Guest, Co-op P3, Co-op P4 join via 6-char invite code over real UDP (NAT-safe: only know relay_ep).
    const std::array<OnlineSeat, 5> seats{
        OnlineSeat::host, OnlineSeat::guest, OnlineSeat::coop_p3, OnlineSeat::coop_p4, OnlineSeat::spectator};
    for (std::size_t i = 1u; i <= 3u; ++i) {
        CHECK(build_relay_join_room_packet(
            invite_code,
            5001u + i,
            "CoopPlayer",
            seats[i],
            OnlineMatchMode::rebirth_fx,
            0x4444ABCDu,
            1u,
            ctrl_wf));
        CHECK(peers[i]->send_frame_to_endpoint(relay_ep, ctrl_wf));
        const OnlineRelayJoinResponse jr = wait_reply(i);
        CHECK(jr.session_id == session_id && jr.assigned_seat == seats[i]);
    }

    // Initialize 4 active player sessions + 1 late-join spectator session.
    std::array<std::unique_ptr<OnlineLockstepSession>, 5> sessions{};
    std::array<MockMatchSim4P, 5> sims{};
    for (std::size_t i = 0u; i < 5u; ++i) {
        sessions[i] = std::make_unique<OnlineLockstepSession>();
        CHECK(sessions[i]->initialize(OnlineLockstepConfig{
            session_id, seats[i], 0x0Fu, 6u, 0u, 25u, 120u, true}));
    }

    // Compute ground-truth 4P reference simulation (frames 0..239 all 4 seats, 240..399 host dropped -> neutral).
    const std::uint32_t late_join_frame = 150u;
    const std::uint32_t migrate_frame = 240u;
    const std::uint32_t target_frames = 400u;
    MockMatchSim4P ref_sim{};
    for (std::uint32_t f = 0u; f < target_frames; ++f) {
        OnlineConfirmedFrameInputs ref_in{};
        ref_in.frame = f;
        ref_in.active_seat_mask = 0x0Fu;
        for (std::uint8_t s = 0u; s < 4u; ++s) {
            if (f >= migrate_frame && s == 0u) {
                ref_in.inputs[s] = OnlineInputButtons{};
            } else {
                ref_in.inputs[s] = sample_input(s, f);
            }
        }
        ref_sim.step(ref_in);
    }

    auto flush_to_relay = [&](std::size_t peer_idx) {
        OnlineWireFrame pkt{};
        while (sessions[peer_idx]->pop_outgoing(pkt)) {
            CHECK(peers[peer_idx]->send_frame_to_endpoint(relay_ep, pkt));
        }
    };

    auto pump_udp_step = [&](std::uint32_t to_frame, std::uint8_t active_node_mask, bool include_spec, std::uint32_t& sent_cursor) {
        OnlineConfirmedFrameInputs stepped{};
        for (int iter = 0; iter < 4000; ++iter) {
            bool done = true;
            std::uint32_t min_conf = to_frame;
            for (std::uint8_t i = 0u; i < 5u; ++i) {
                if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                    continue;
                }
                if (sessions[i]->confirmed_frame() < to_frame) {
                    done = false;
                }
                if (sessions[i]->confirmed_frame() < min_conf) {
                    min_conf = sessions[i]->confirmed_frame();
                }
            }
            if (done) {
                break;
            }

            if (sent_cursor < to_frame && sent_cursor < min_conf + 16u) {
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
                        (void)sessions[i]->submit_local_input(sample_input(i, sent_cursor));
                    }
                }
                ++sent_cursor;
            } else if ((iter % 4) == 0) {
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
                        if (!sessions[i]->emit_recovery_for_lagging_peers()) {
                            (void)sessions[i]->emit_redundant_keepalive();
                        }
                    }
                }
            }

            for (std::uint8_t i = 0u; i < 4u; ++i) {
                if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
                    flush_to_relay(i);
                }
            }

            const std::size_t relayed = broker->poll_and_relay(static_cast<std::uint64_t>(iter + 10), 128u);
            std::size_t rx_total = 0u;
            for (std::uint8_t dst = 0u; dst < 5u; ++dst) {
                if ((active_node_mask & static_cast<std::uint8_t>(1u << dst)) == 0u) {
                    continue;
                }
                if (dst == 4u && !include_spec) {
                    continue;
                }
                rx_total += peers[dst]->poll_into_session(*sessions[dst], 64u);
            }

            for (std::uint8_t i = 0u; i < 5u; ++i) {
                if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                    continue;
                }
                while (sessions[i]->confirmed_frame() < to_frame && sessions[i]->try_step_lockstep(stepped)) {
                    sims[i].step(stepped);
                    if (stepped.frame % 25u == 0u && i < 4u) {
                        (void)sessions[i]->record_local_checksum(stepped.frame, sims[i].checksum64(), true);
                    }
                }
            }

            if (relayed == 0u && rx_total == 0u) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    };

    // Late-join spectator joins at frame 150 (before hot allocs check for the join request helper, or keep zero-alloc).
    auto spec_blob = std::make_unique<std::array<std::uint8_t, 1024>>();
    std::uint32_t sent_cursor = 0u;

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    // Phase 1: 4 active players advance to frame 150 over real UDP relay.
    pump_udp_step(late_join_frame, 0x0Fu, false, sent_cursor);

    // Phase 2: Spectator late-joins via real UDP and receives out-of-order 4-chunk snapshot through relay!
    (void)build_relay_join_room_packet(
        invite_code, 5005u, "LateSpec", OnlineSeat::spectator, OnlineMatchMode::rebirth_fx, 0x4444ABCDu, 1u, ctrl_wf);
    (void)peers[4]->send_frame_to_endpoint(relay_ep, ctrl_wf);
    bool spec_joined_room = false;
    for (int attempt = 0; attempt < 200; ++attempt) {
        (void)broker->poll_and_relay(200u, 32u);
        OnlineWireFrame rx_f{};
        OnlineIpEndpoint rx_ep{};
        OnlineRelayJoinResponse jr{};
        if (peers[4]->poll_raw_frame(rx_f, rx_ep) && decode_relay_join_response(rx_f, jr)) {
            spec_joined_room = jr.accepted && jr.assigned_seat == OnlineSeat::spectator;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    sims[0].serialize(*spec_blob);
    const std::uint64_t join_cs = sims[0].checksum64();
    const std::uint16_t chunk_total = OnlineLockstepSession::snapshot_chunk_count(static_cast<std::uint32_t>(spec_blob->size()));
    const std::array<std::uint16_t, 4> ooo_order{3u, 1u, 2u, 0u};
    OnlineWireFrame chunk_wf{};
    for (std::uint16_t k = 0u; k < chunk_total; ++k) {
        if (sessions[0]->build_snapshot_chunk_packet(
                OnlineSeat::spectator, 1u, late_join_frame, spec_blob->data(),
                static_cast<std::uint32_t>(spec_blob->size()), join_cs, ooo_order[k], chunk_wf)) {
            (void)peers[0]->send_frame_to_endpoint(relay_ep, chunk_wf);
        }
    }
    for (int attempt = 0; attempt < 200 && !sessions[4]->has_completed_streamed_snapshot(); ++attempt) {
        const std::size_t r = broker->poll_and_relay(210u, 32u);
        const std::size_t d = peers[4]->poll_into_session(*sessions[4], 32u);
        if (r == 0u && d == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    const bool spec_loaded = sessions[4]->has_completed_streamed_snapshot() &&
                             sims[4].deserialize(sessions[4]->snapshot_assembler().assembled_data(), 20u) &&
                             (sims[4].checksum64() == join_cs);

    // Phase 3: All 4 active players + late-join spectator advance from 150 -> 240 via relay.
    pump_udp_step(migrate_frame, 0x1Fu, true, sent_cursor);

    // Phase 4: Host cleanly drops & closes its OS UDP socket -> guest promotes over real UDP via OnlineHostMigrationPayload!
    (void)sessions[0]->initiate_disconnect(OnlineSeat::host, OnlineDisconnectReason::clean_leave, false, 0u);
    flush_to_relay(0u);
    peers[0]->close(); // Real OS UDP socket closed!

    for (int attempt = 0; attempt < 200 && sessions[1]->seat_state(OnlineSeat::host) != OnlineSeatConnectionState::disconnected_final; ++attempt) {
        const std::size_t r = broker->poll_and_relay(300u, 32u);
        std::size_t d = 0u;
        for (std::uint8_t dst = 1u; dst < 5u; ++dst) {
            d += peers[dst]->poll_into_session(*sessions[dst], 32u);
        }
        if (r == 0u && d == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    const OnlineSeat elected = sessions[1]->elect_fallback_host();
    OnlineHostMigrationPayload hm{};
    const bool migrated = (elected == OnlineSeat::guest) &&
                          sessions[1]->trigger_host_migration(OnlineDisconnectReason::clean_leave, &hm);
    flush_to_relay(1u);

    for (int attempt = 0; attempt < 200 &&
                          (sessions[2]->authority_seat() != OnlineSeat::guest ||
                           sessions[3]->authority_seat() != OnlineSeat::guest ||
                           sessions[4]->authority_seat() != OnlineSeat::guest);
         ++attempt) {
        const std::size_t r = broker->poll_and_relay(310u, 32u);
        std::size_t d = 0u;
        for (std::uint8_t dst = 2u; dst < 5u; ++dst) {
            d += peers[dst]->poll_into_session(*sessions[dst], 32u);
        }
        if (r == 0u && d == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // Phase 5: Surviving players (guest, coop_p3, coop_p4) + late-join spectator converge to frame 400!
    pump_udp_step(target_frames, 0x1Eu, true, sent_cursor);

    g_track_thread_heap_allocs = false;
    const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

    CHECK(allocs == 0u);
    CHECK(spec_joined_room);
    CHECK(spec_loaded);
    CHECK(migrated);
    CHECK(broker->stats().host_migrations_relayed >= 1u);
    const std::uint64_t expected_final = ref_sim.checksum64();
    for (std::size_t i = 1u; i < 5u; ++i) {
        CHECK(sessions[i]->authority_seat() == OnlineSeat::guest);
        CHECK(sessions[i]->migration_epoch() == 1u);
        CHECK(sessions[i]->confirmed_frame() == target_frames);
        CHECK(sims[i].checksum64() == expected_final);
        CHECK(!sessions[i]->desync_report().detected);
    }

    for (std::size_t i = 0u; i < 5u; ++i) {
        peers[i]->close();
        CHECK(!peers[i]->is_bound());
    }
    broker->close();
    CHECK(!broker->is_bound());
}

void test_silent_timeout_host_migration_and_dropped_guest_reconnect_over_udp() {
    // Part A: Silent-Timeout Host Migration (NO explicit disconnect_notice from host).
    {
        auto broker = std::make_unique<OnlineUdpRelayBroker>(0x6666ULL, std::uint16_t{0x1A2Bu});
        CHECK(broker->bind_localhost(0u));
        const OnlineIpEndpoint relay_ep = broker->local_endpoint();

        std::array<std::unique_ptr<OnlineUdpTransportPeer>, 5> peers{};
        for (std::size_t i = 0u; i < 5u; ++i) {
            peers[i] = std::make_unique<OnlineUdpTransportPeer>();
            CHECK(peers[i]->bind_localhost(0u));
        }

        OnlineRoomConfig cfg{};
        cfg.mode = OnlineMatchMode::classic_original;
        cfg.participant_cap = 4u;
        cfg.spectator_cap = 1u;
        cfg.redundant_window = 6u;
        cfg.stage_id = 12u;
        cfg.ruleset_crc32 = 0x6666ABCDu;

        OnlineWireFrame ctrl_wf{};
        CHECK(build_relay_create_room_packet(6001u, "SilentHost", cfg, 1u, ctrl_wf));
        CHECK(peers[0]->send_frame_to_endpoint(relay_ep, ctrl_wf));

        auto wait_reply = [&](std::size_t idx, std::uint64_t tick) -> OnlineRelayJoinResponse {
            OnlineRelayJoinResponse r{};
            bool got = false;
            for (int attempt = 0; attempt < 200; ++attempt) {
                (void)broker->poll_and_relay(tick, 32u);
                OnlineWireFrame f{};
                OnlineIpEndpoint ep{};
                if (peers[idx]->poll_raw_frame(f, ep) && decode_relay_join_response(f, r)) {
                    got = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK(got && r.accepted);
            return r;
        };

        const OnlineRelayJoinResponse hr = wait_reply(0u, 10u);
        const std::string code(hr.invite_code.text.data());
        const std::array<OnlineSeat, 5> seats{
            OnlineSeat::host, OnlineSeat::guest, OnlineSeat::coop_p3, OnlineSeat::coop_p4, OnlineSeat::spectator};
        for (std::size_t i = 1u; i < 5u; ++i) {
            CHECK(build_relay_join_room_packet(
                code, 6001u + i, "Peer", seats[i], OnlineMatchMode::classic_original, 0x6666ABCDu, 1u, ctrl_wf));
            CHECK(peers[i]->send_frame_to_endpoint(relay_ep, ctrl_wf));
            (void)wait_reply(i, 10u);
        }

        std::array<std::unique_ptr<OnlineLockstepSession>, 5> sessions{};
        std::array<MockMatchSim4P, 5> sims{};
        for (std::size_t i = 0u; i < 5u; ++i) {
            sessions[i] = std::make_unique<OnlineLockstepSession>();
            CHECK(sessions[i]->initialize(OnlineLockstepConfig{
                hr.session_id, seats[i], 0x0Fu, 6u, 0u, 20u, 120u, true}));
        }

        const std::uint32_t drop_frame = 80u;
        const std::uint32_t target_frames = 160u;
        MockMatchSim4P ref_sim{};
        for (std::uint32_t f = 0u; f < target_frames; ++f) {
            OnlineConfirmedFrameInputs ref_in{};
            ref_in.frame = f;
            ref_in.active_seat_mask = 0x0Fu;
            for (std::uint8_t s = 0u; s < 4u; ++s) {
                ref_in.inputs[s] = (f >= drop_frame && s == 0u) ? OnlineInputButtons{} : sample_input(s, f);
            }
            ref_sim.step(ref_in);
        }

        auto pump = [&](std::uint32_t to_f, std::uint8_t mask, std::uint64_t broker_tick, std::uint32_t& cursor) {
            OnlineConfirmedFrameInputs stepped{};
            for (int iter = 0; iter < 3000; ++iter) {
                bool done = true;
                std::uint32_t min_c = to_f;
                for (std::uint8_t i = 0u; i < 5u; ++i) {
                    if ((mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                        continue;
                    }
                    if (sessions[i]->confirmed_frame() < to_f) {
                        done = false;
                    }
                    if (sessions[i]->confirmed_frame() < min_c) {
                        min_c = sessions[i]->confirmed_frame();
                    }
                }
                if (done) {
                    break;
                }
                if (cursor < to_f && cursor < min_c + 16u) {
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        if ((mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
                            (void)sessions[i]->submit_local_input(sample_input(i, cursor));
                        }
                    }
                    ++cursor;
                } else if ((iter % 4) == 0) {
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        if ((mask & static_cast<std::uint8_t>(1u << i)) != 0u &&
                            !sessions[i]->emit_recovery_for_lagging_peers()) {
                            (void)sessions[i]->emit_redundant_keepalive();
                        }
                    }
                }
                OnlineWireFrame pkt{};
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if ((mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
                        while (sessions[i]->pop_outgoing(pkt)) {
                            (void)peers[i]->send_frame_to_endpoint(relay_ep, pkt);
                        }
                    }
                }
                const std::size_t r = broker->poll_and_relay(broker_tick, 128u);
                std::size_t d = 0u;
                for (std::uint8_t dst = 0u; dst < 5u; ++dst) {
                    if ((mask & static_cast<std::uint8_t>(1u << dst)) != 0u) {
                        d += peers[dst]->poll_into_session(*sessions[dst], 64u);
                    }
                }
                for (std::uint8_t i = 0u; i < 5u; ++i) {
                    if ((mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                        continue;
                    }
                    while (sessions[i]->confirmed_frame() < to_f && sessions[i]->try_step_lockstep(stepped)) {
                        sims[i].step(stepped);
                    }
                }
                if (r == 0u && d == 0u) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        };

        std::uint32_t cursor = 0u;
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;

        pump(drop_frame, 0x1Fu, 100u, cursor);

        // Host vanishes SILENTLY (closes UDP socket without sending disconnect_notice).
        peers[0]->close();

        // Survivors keep heartbeating at broker_tick = 200 -> host last_seen_tick remains 100.
        for (std::uint8_t i = 1u; i < 4u; ++i) {
            (void)sessions[i]->emit_redundant_keepalive();
            OnlineWireFrame pkt{};
            while (sessions[i]->pop_outgoing(pkt)) {
                (void)peers[i]->send_frame_to_endpoint(relay_ep, pkt);
            }
        }
        for (int attempt = 0; attempt < 100; ++attempt) {
            if (broker->poll_and_relay(200u, 32u) == 0u) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

        // Silent timeout triggers automatic fallback host promotion & UDP host_migration broadcast!
        const std::size_t timed_out = broker->detect_silent_timeouts(200u, 80u);
        for (int attempt = 0; attempt < 100 &&
                              (sessions[1]->authority_seat() != OnlineSeat::guest ||
                               sessions[2]->authority_seat() != OnlineSeat::guest ||
                               sessions[3]->authority_seat() != OnlineSeat::guest ||
                               sessions[4]->authority_seat() != OnlineSeat::guest);
             ++attempt) {
            std::size_t d = 0u;
            for (std::uint8_t dst = 1u; dst < 5u; ++dst) {
                d += peers[dst]->poll_into_session(*sessions[dst], 32u);
            }
            if (d == 0u) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

        pump(target_frames, 0x1Eu, 210u, cursor);

        g_track_thread_heap_allocs = false;
        CHECK(g_tracked_heap_allocs.load(std::memory_order_relaxed) == 0u);
        CHECK(timed_out == 1u);
        CHECK(broker->stats().silent_timeouts_detected == 1u);
        CHECK(broker->stats().host_migrations_relayed == 1u);

        const std::uint64_t expected = ref_sim.checksum64();
        for (std::size_t i = 1u; i < 5u; ++i) {
            CHECK(sessions[i]->authority_seat() == OnlineSeat::guest);
            CHECK(sessions[i]->migration_epoch() == 1u);
            CHECK(sessions[i]->confirmed_frame() == target_frames);
            CHECK(sims[i].checksum64() == expected);
        }

        for (auto& p : peers) {
            p->close();
        }
        broker->close();
    }

    // Part B: Mid-Match Dropped Guest Reconnect + Chunked Snapshot Catchup Recovery over Real UDP.
    {
        auto broker = std::make_unique<OnlineUdpRelayBroker>(0x8888ULL, std::uint16_t{0x1A2Bu});
        CHECK(broker->bind_localhost(0u));
        const OnlineIpEndpoint relay_ep = broker->local_endpoint();

        auto host_peer = std::make_unique<OnlineUdpTransportPeer>();
        auto guest_peer = std::make_unique<OnlineUdpTransportPeer>();
        auto guest_rejoin_peer = std::make_unique<OnlineUdpTransportPeer>();
        OnlineUdpSocket rogue;
        CHECK(host_peer->bind_localhost(0u));
        CHECK(guest_peer->bind_localhost(0u));
        CHECK(guest_rejoin_peer->bind_localhost(0u));
        CHECK(rogue.open_localhost(0u));

        OnlineRoomConfig cfg{};
        cfg.mode = OnlineMatchMode::rebirth_fx;
        cfg.participant_cap = 2u;
        cfg.spectator_cap = 0u;
        cfg.redundant_window = 6u;
        cfg.stage_id = 34u;
        cfg.ruleset_crc32 = 0x88881234u;

        OnlineWireFrame ctrl_wf{};
        CHECK(build_relay_create_room_packet(7001u, "Host7", cfg, 1u, ctrl_wf));
        CHECK(host_peer->send_frame_to_endpoint(relay_ep, ctrl_wf));

        auto wait_r = [&](OnlineUdpTransportPeer& p) -> OnlineRelayJoinResponse {
            OnlineRelayJoinResponse r{};
            bool ok = false;
            for (int a = 0; a < 200; ++a) {
                (void)broker->poll_and_relay(1u, 32u);
                OnlineWireFrame f{};
                OnlineIpEndpoint ep{};
                if (p.poll_raw_frame(f, ep) && decode_relay_join_response(f, r)) {
                    ok = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            CHECK(ok && r.accepted);
            return r;
        };

        const OnlineRelayJoinResponse hr = wait_r(*host_peer);
        const std::string code(hr.invite_code.text.data());
        CHECK(build_relay_join_room_packet(
            code, 7002u, "Guest7", OnlineSeat::guest, OnlineMatchMode::rebirth_fx, 0x88881234u, 1u, ctrl_wf));
        CHECK(guest_peer->send_frame_to_endpoint(relay_ep, ctrl_wf));
        (void)wait_r(*guest_peer);

        auto host_sess = std::make_unique<OnlineLockstepSession>();
        auto guest_sess = std::make_unique<OnlineLockstepSession>();
        auto guest_rejoin_sess = std::make_unique<OnlineLockstepSession>();
        CHECK(host_sess->initialize(OnlineLockstepConfig{hr.session_id, OnlineSeat::host, 0x03u, 6u, 0u, 25u, 120u, true}));
        CHECK(guest_sess->initialize(OnlineLockstepConfig{hr.session_id, OnlineSeat::guest, 0x03u, 6u, 0u, 25u, 120u, true}));
        CHECK(guest_rejoin_sess->initialize(OnlineLockstepConfig{hr.session_id, OnlineSeat::guest, 0x03u, 6u, 0u, 25u, 120u, true}));

        const std::uint32_t drop_frame = 150u;
        const std::uint32_t target_frames = 300u;
        MockMatchSim4P sim_host{};
        MockMatchSim4P sim_guest{};
        MockMatchSim4P sim_ref{};
        for (std::uint32_t f = 0u; f < target_frames; ++f) {
            OnlineConfirmedFrameInputs ri{};
            ri.frame = f;
            ri.active_seat_mask = 0x03u;
            ri.inputs[0] = sample_input(0u, f);
            ri.inputs[1] = sample_input(1u, f);
            sim_ref.step(ri);
        }

        auto pump_2p = [&](std::uint32_t to_f, OnlineUdpTransportPeer& gp, OnlineLockstepSession& gs, std::uint32_t& cursor) {
            OnlineConfirmedFrameInputs stepped{};
            OnlineWireFrame pkt{};
            for (int iter = 0; iter < 3000 && (host_sess->confirmed_frame() < to_f || gs.confirmed_frame() < to_f); ++iter) {
                const std::uint32_t min_c = std::min(host_sess->confirmed_frame(), gs.confirmed_frame());
                if (cursor < to_f && cursor < min_c + 16u) {
                    (void)host_sess->submit_local_input(sample_input(0u, cursor));
                    (void)gs.submit_local_input(sample_input(1u, cursor));
                    ++cursor;
                } else if ((iter % 4) == 0) {
                    if (!host_sess->emit_recovery_for_lagging_peers()) { (void)host_sess->emit_redundant_keepalive(); }
                    if (!gs.emit_recovery_for_lagging_peers()) { (void)gs.emit_redundant_keepalive(); }
                }
                while (host_sess->pop_outgoing(pkt)) { (void)host_peer->send_frame_to_endpoint(relay_ep, pkt); }
                while (gs.pop_outgoing(pkt)) { (void)gp.send_frame_to_endpoint(relay_ep, pkt); }

                const std::size_t r = broker->poll_and_relay(100u, 64u);
                const std::size_t dh = host_peer->poll_into_session(*host_sess, 64u);
                const std::size_t dg = gp.poll_into_session(gs, 64u);

                while (host_sess->confirmed_frame() < to_f && host_sess->try_step_lockstep(stepped)) {
                    sim_host.step(stepped);
                    if (stepped.frame % 25u == 0u) {
                        (void)host_sess->record_local_checksum(stepped.frame, sim_host.checksum64(), true);
                    }
                }
                while (gs.confirmed_frame() < to_f && gs.try_step_lockstep(stepped)) {
                    sim_guest.step(stepped);
                    if (stepped.frame % 25u == 0u) {
                        (void)gs.record_local_checksum(stepped.frame, sim_guest.checksum64(), true);
                    }
                }
                if (r == 0u && dh == 0u && dg == 0u) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        };

        auto snap_blob = std::make_unique<std::array<std::uint8_t, 1024>>();
        std::uint32_t cursor = 0u;
        pump_2p(drop_frame, *guest_peer, *guest_sess, cursor);

        // Guest drops with grace window & reconnect token 0xCAFE5555, then closes old socket.
        const std::uint32_t token = 0xCAFE5555u;
        CHECK(guest_sess->initiate_disconnect(OnlineSeat::guest, OnlineDisconnectReason::timeout, true, token));
        OnlineWireFrame dc_pkt{};
        while (guest_sess->pop_outgoing(dc_pkt)) {
            CHECK(guest_peer->send_frame_to_endpoint(relay_ep, dc_pkt));
        }
        guest_peer->close();

        for (int a = 0; a < 100 && host_sess->phase() != OnlineSessionPhase::paused_grace_reconnect; ++a) {
            const std::size_t r = broker->poll_and_relay(150u, 32u);
            const std::size_t d = host_peer->poll_into_session(*host_sess, 32u);
            if (r == 0u && d == 0u) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        CHECK(host_sess->phase() == OnlineSessionPhase::paused_grace_reconnect);

        // Rogue wrong-token reconnect attempt is rejected atomically by relay broker!
        OnlineWireFrame bad_req{};
        CHECK(guest_rejoin_sess->build_reconnect_request(0xBAD00001u, bad_req));
        CHECK(rogue.send_frame(relay_ep, bad_req));
        for (int a = 0; a < 50 && broker->stats().spoofed_rejected < 1u; ++a) {
            if (broker->poll_and_relay(160u, 16u) == 0u) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        CHECK(broker->stats().spoofed_rejected >= 1u);

        // Valid guest reconnects from brand-new ephemeral UDP port -> chunked catchup snapshot -> resume!
        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;

        OnlineWireFrame ok_req{};
        (void)guest_rejoin_sess->build_reconnect_request(token, ok_req);
        (void)guest_rejoin_peer->send_frame_to_endpoint(relay_ep, ok_req);

        for (int a = 0; a < 100 && broker->stats().reconnects_relayed < 1u; ++a) {
            const std::size_t r = broker->poll_and_relay(170u, 32u);
            const std::size_t d = host_peer->poll_into_session(*host_sess, 32u);
            if (r == 0u && d == 0u) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

        // Host accepts reconnect (clearing grace pause) & streams 4-chunk 1024B catchup snapshot over UDP!
        sim_host.serialize(*snap_blob);
        const std::uint64_t catchup_cs = sim_host.checksum64();
        (void)host_sess->accept_reconnect_and_emit_handoff(
            OnlineSeat::guest, token, snap_blob->data(), 20u, catchup_cs);
        OnlineWireFrame discard_ho{};
        while (host_sess->pop_outgoing(discard_ho)) {} // Deliver catchup via multi-chunk stream below.

        const std::uint16_t nchunks = OnlineLockstepSession::snapshot_chunk_count(static_cast<std::uint32_t>(snap_blob->size()));
        const std::array<std::uint16_t, 4> ooo{3u, 0u, 2u, 1u};
        OnlineWireFrame cwf{};
        for (std::uint16_t k = 0u; k < nchunks; ++k) {
            if (host_sess->build_snapshot_chunk_packet(
                    OnlineSeat::guest, 1u, drop_frame, snap_blob->data(),
                    static_cast<std::uint32_t>(snap_blob->size()), catchup_cs, ooo[k], cwf)) {
                (void)host_peer->send_frame_to_endpoint(relay_ep, cwf);
            }
        }
        for (int a = 0; a < 200 && !guest_rejoin_sess->has_completed_streamed_snapshot(); ++a) {
            const std::size_t r = broker->poll_and_relay(180u, 32u);
            const std::size_t d = guest_rejoin_peer->poll_into_session(*guest_rejoin_sess, 32u);
            if (r == 0u && d == 0u) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

        sim_guest = MockMatchSim4P{}; // Reset guest sim before loading catchup snapshot!
        const bool catchup_ok = guest_rejoin_sess->has_completed_streamed_snapshot() &&
                                sim_guest.deserialize(guest_rejoin_sess->snapshot_assembler().assembled_data(), 20u) &&
                                (sim_guest.checksum64() == catchup_cs);

        // Resume lockstep to frame 300 over real UDP with zero allocations!
        pump_2p(target_frames, *guest_rejoin_peer, *guest_rejoin_sess, cursor);

        g_track_thread_heap_allocs = false;
        CHECK(g_tracked_heap_allocs.load(std::memory_order_relaxed) == 0u);
        CHECK(catchup_ok);
        CHECK(broker->stats().reconnects_relayed >= 1u);
        CHECK(host_sess->confirmed_frame() == target_frames);
        CHECK(guest_rejoin_sess->confirmed_frame() == target_frames);
        CHECK(sim_host.checksum64() == sim_ref.checksum64());
        CHECK(sim_guest.checksum64() == sim_ref.checksum64());
        CHECK(!host_sess->desync_report().detected);
        CHECK(!guest_rejoin_sess->desync_report().detected);

        rogue.close();
        host_peer->close();
        guest_rejoin_peer->close();
        broker->close();
    }
}

void test_multi_room_broker_load_random_escalation_and_json_telemetry() {
    auto broker = std::make_unique<OnlineUdpRelayBroker>(0x9090ULL, std::uint16_t{0x1A2Bu});
    CHECK(broker->bind_localhost(0u));
    const OnlineIpEndpoint relay_ep = broker->local_endpoint();

    // 3 simultaneous isolated invited rooms (2P Classic, 4P Rebirth, 2P Rebirth) = 8 peers.
    std::array<std::unique_ptr<OnlineUdpTransportPeer>, 8> inv_peers{};
    for (auto& p : inv_peers) {
        p = std::make_unique<OnlineUdpTransportPeer>();
        CHECK(p->bind_localhost(0u));
    }

    auto create_room_udp = [&](OnlineUdpTransportPeer& hp, std::uint64_t uid, const OnlineRoomConfig& cfg) {
        OnlineWireFrame wf{};
        CHECK(build_relay_create_room_packet(uid, "Host", cfg, 1u, wf));
        CHECK(hp.send_frame_to_endpoint(relay_ep, wf));
        OnlineRelayJoinResponse r{};
        bool ok = false;
        for (int a = 0; a < 200; ++a) {
            (void)broker->poll_and_relay(1u, 32u);
            OnlineWireFrame rf{};
            OnlineIpEndpoint rep{};
            if (hp.poll_raw_frame(rf, rep) && decode_relay_join_response(rf, r)) {
                ok = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(ok && r.accepted);
        return r;
    };

    auto join_room_udp = [&](OnlineUdpTransportPeer& jp, std::string_view code, std::uint64_t uid, OnlineSeat seat, OnlineMatchMode mode, std::uint32_t ruleset) {
        OnlineWireFrame wf{};
        CHECK(build_relay_join_room_packet(code, uid, "Guest", seat, mode, ruleset, 1u, wf));
        CHECK(jp.send_frame_to_endpoint(relay_ep, wf));
        OnlineRelayJoinResponse r{};
        bool ok = false;
        for (int a = 0; a < 200; ++a) {
            (void)broker->poll_and_relay(1u, 32u);
            OnlineWireFrame rf{};
            OnlineIpEndpoint rep{};
            if (jp.poll_raw_frame(rf, rep) && decode_relay_join_response(rf, r)) {
                ok = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(ok && r.accepted);
        return r;
    };

    OnlineRoomConfig c1{OnlineMatchMode::classic_original, 2u, 0u, 4u, 0u, 20u, 150u, 0x101u, 11u, 120u, 5u, {}};
    OnlineRoomConfig c2{OnlineMatchMode::rebirth_fx, 4u, 0u, 4u, 0u, 20u, 150u, 0x202u, 22u, 120u, 18u, {}};
    OnlineRoomConfig c3{OnlineMatchMode::rebirth_fx, 2u, 0u, 4u, 0u, 20u, 150u, 0x303u, 33u, 120u, 34u, {}};

    const auto r1 = create_room_udp(*inv_peers[0], 8001u, c1);
    (void)join_room_udp(*inv_peers[1], r1.invite_code.text.data(), 8002u, OnlineSeat::guest, OnlineMatchMode::classic_original, 0x101u);

    const auto r2 = create_room_udp(*inv_peers[2], 8011u, c2);
    (void)join_room_udp(*inv_peers[3], r2.invite_code.text.data(), 8012u, OnlineSeat::guest, OnlineMatchMode::rebirth_fx, 0x202u);
    (void)join_room_udp(*inv_peers[4], r2.invite_code.text.data(), 8013u, OnlineSeat::coop_p3, OnlineMatchMode::rebirth_fx, 0x202u);
    (void)join_room_udp(*inv_peers[5], r2.invite_code.text.data(), 8014u, OnlineSeat::coop_p4, OnlineMatchMode::rebirth_fx, 0x202u);

    const auto r3 = create_room_udp(*inv_peers[6], 8021u, c3);
    (void)join_room_udp(*inv_peers[7], r3.invite_code.text.data(), 8022u, OnlineSeat::guest, OnlineMatchMode::rebirth_fx, 0x303u);
    CHECK(broker->active_session_count() == 3u);

    // 12 random matchmaking queue players across Classic Original & Rebirth FX with progressive skill widening!
    std::array<std::unique_ptr<OnlineUdpTransportPeer>, 12> mm_peers{};
    for (std::size_t i = 0u; i < 12u; ++i) {
        mm_peers[i] = std::make_unique<OnlineUdpTransportPeer>();
        CHECK(mm_peers[i]->bind_localhost(0u));
        OnlineMatchmakingDirTicket tk{};
        tk.player_uid = 9001u + i;
        tk.queue_kind = OnlineQueueKind::random_matchmaking;
        tk.mode = (i < 6u) ? OnlineMatchMode::classic_original : OnlineMatchMode::rebirth_fx;
        tk.participant_cap = 2u;
        tk.stage_id = 10u;
        tk.max_latency_ms = 120u;
        tk.reported_latency_ms = 30u;
        // Skills: pairs (0,1 diff 20), (2,3 diff 120), (4,5 diff 280) -> escalate over ticks 0, 10, 25!
        static constexpr std::array<std::uint16_t, 6> kSkills{1000u, 1020u, 1400u, 1520u, 1800u, 2080u};
        tk.skill_rating = kSkills[i % 6u];
        tk.initial_skill_band = 40u;
        tk.max_skill_band = 320u;
        tk.widen_per_tick = 10u;
        tk.ruleset_crc32 = 0xABCDu;
        OnlineWireFrame wf{};
        CHECK(build_relay_matchmaking_packet(tk, 1u, wf));
        CHECK(mm_peers[i]->send_frame_to_endpoint(relay_ep, wf));
    }

    for (int a = 0; a < 100 && broker->matchmaking_directory().queue_size() < 12u; ++a) {
        if (broker->poll_and_relay(0u, 32u) == 0u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    CHECK(broker->matchmaking_directory().queue_size() == 12u);

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    // Tick 0: only tight pairs (diff=20 <= 40) match -> 2 matches (1 Classic, 1 Rebirth).
    const std::size_t m0 = broker->tick_matchmaking_and_notify(0u);
    // Tick 8: band = 40 + 8*10 = 120 -> next pairs (diff=120) match -> 2 more matches.
    const std::size_t m8 = broker->tick_matchmaking_and_notify(8u);
    // Tick 24: band = 40 + 24*10 = 280 -> wide pairs (diff=280) match -> final 2 matches.
    const std::size_t m24 = broker->tick_matchmaking_and_notify(24u);

    std::array<char, 768> json_buf{};
    std::size_t json_len = 0u;
    const bool json_ok = export_relay_broker_json(*broker, json_buf.data(), json_buf.size(), json_len);

    g_track_thread_heap_allocs = false;
    CHECK(g_tracked_heap_allocs.load(std::memory_order_relaxed) == 0u);

    CHECK(m0 == 2u && m8 == 2u && m24 == 2u);
    CHECK(broker->matchmaking_directory().queue_size() == 0u);
    CHECK(broker->active_session_count() == 9u); // 3 invited + 6 random matched!
    CHECK(broker->stats().rooms_created == 3u);
    CHECK(broker->stats().random_matches_formed == 6u);
    CHECK(json_ok && json_len > 0u);

    // Atomic small-buffer rejection check on export_relay_broker_json.
    std::array<char, 8> tiny{};
    std::size_t tiny_len = 55u;
    CHECK(!export_relay_broker_json(*broker, tiny.data(), tiny.size(), tiny_len));
    CHECK(tiny_len == 0u && tiny[0] == '\0');

    const std::string json_s = export_relay_broker_json(*broker);
    CHECK(json_s == std::string(json_buf.data(), json_len));
    CHECK(json_s.find("\"active_sessions\":9") != std::string::npos);
    CHECK(json_s.find("\"rooms_created\":3") != std::string::npos);
    CHECK(json_s.find("\"random_matches_formed\":6") != std::string::npos);

    for (auto& p : inv_peers) { p->close(); }
    for (auto& p : mm_peers) { p->close(); }
    broker->close();
}

} // namespace

int main() {
    try {
        test_udp_socket_ephemeral_bind_rejections_and_teardown();
        test_live_udp_invite_negotiate_lockstep_rollback_and_spectator();
        test_relay_broker_matchmaking_spoof_rejection_and_idle_expiry();
        test_live_udp_relay_4p_coop_late_join_spectator_and_host_migration();
        test_silent_timeout_host_migration_and_dropped_guest_reconnect_over_udp();
        test_multi_room_broker_load_random_escalation_and_json_telemetry();
        std::cout << "[PASS] classic_online_transport_tests (" << g_checks << " checks, allocs=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
