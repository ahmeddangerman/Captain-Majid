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

} // namespace

int main() {
    try {
        test_udp_socket_ephemeral_bind_rejections_and_teardown();
        test_live_udp_invite_negotiate_lockstep_rollback_and_spectator();
        std::cout << "[PASS] classic_online_transport_tests (" << g_checks << " checks, allocs=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
