#include "captain/classic_online_match_bridge.hpp"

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

struct BridgeMockSim {
    std::uint32_t frame = 0u;
    std::uint32_t ball_x = 12800u;
    std::uint32_t ball_y = 9600u;
    std::uint64_t rng = 0xCAFEBABE11223344ULL;
    std::uint32_t desync_events = 0u;
    std::uint32_t rollback_events = 0u;
    DesyncReport last_desync{};

    static bool hook_step(void* ud, std::uint32_t, const OnlineConfirmedFrameInputs& in) noexcept {
        auto* self = static_cast<BridgeMockSim*>(ud);
        ++self->frame;
        for (std::uint8_t i = 0u; i < 2u; ++i) {
            const std::uint32_t h = in.inputs[i].held;
            const std::uint32_t p = in.inputs[i].pressed;
            self->ball_x += (h & 0x07u) * (i + 1u);
            self->ball_y += ((h >> 1u) & 0x03u) * (i + 1u);
            self->rng ^= (static_cast<std::uint64_t>(h) << (i * 8u)) |
                         (static_cast<std::uint64_t>(p) << (16u + i * 8u));
            self->rng = (self->rng * 6364136223846793005ULL) + 1442695040888963407ULL;
        }
        return true;
    }

    static std::uint64_t hook_checksum(void* ud) noexcept {
        const auto* self = static_cast<const BridgeMockSim*>(ud);
        std::array<std::uint8_t, 20> buf{};
        std::memcpy(buf.data(), &self->frame, 4u);
        std::memcpy(buf.data() + 4u, &self->ball_x, 4u);
        std::memcpy(buf.data() + 8u, &self->ball_y, 4u);
        std::memcpy(buf.data() + 12u, &self->rng, 8u);
        return compute_fnv1a_64(buf.data(), buf.size());
    }

    static std::uint32_t hook_serialize(void* ud, std::uint8_t* out, std::uint32_t cap) noexcept {
        if (out == nullptr || cap < 20u) {
            return 0u;
        }
        const auto* self = static_cast<const BridgeMockSim*>(ud);
        std::memcpy(out, &self->frame, 4u);
        std::memcpy(out + 4u, &self->ball_x, 4u);
        std::memcpy(out + 8u, &self->ball_y, 4u);
        std::memcpy(out + 12u, &self->rng, 8u);
        return 20u;
    }

    static bool hook_deserialize(void* ud, const std::uint8_t* ptr, std::uint32_t sz) noexcept {
        if (ptr == nullptr || sz != 20u) {
            return false;
        }
        auto* self = static_cast<BridgeMockSim*>(ud);
        std::memcpy(&self->frame, ptr, 4u);
        std::memcpy(&self->ball_x, ptr + 4u, 4u);
        std::memcpy(&self->ball_y, ptr + 8u, 4u);
        std::memcpy(&self->rng, ptr + 12u, 8u);
        return true;
    }

    static void hook_desync(void* ud, const DesyncReport& report) noexcept {
        auto* self = static_cast<BridgeMockSim*>(ud);
        ++self->desync_events;
        self->last_desync = report;
    }

    static void hook_rollback(void* ud, std::uint32_t, std::uint32_t, std::uint32_t) noexcept {
        auto* self = static_cast<BridgeMockSim*>(ud);
        ++self->rollback_events;
    }

    ClassicOnlineSimHooks hooks() noexcept {
        ClassicOnlineSimHooks h{};
        h.user_data = this;
        h.step_frame = &BridgeMockSim::hook_step;
        h.checksum64 = &BridgeMockSim::hook_checksum;
        h.serialize_state = &BridgeMockSim::hook_serialize;
        h.deserialize_state = &BridgeMockSim::hook_deserialize;
        h.on_desync = &BridgeMockSim::hook_desync;
        h.on_rollback = &BridgeMockSim::hook_rollback;
        return h;
    }
};

OnlineInputButtons controller_pattern(std::uint8_t seat_idx, std::uint32_t frame) noexcept {
    const std::uint32_t burst = frame / 4u;
    return OnlineInputButtons{
        static_cast<std::uint8_t>(((burst * 5u + seat_idx * 3u) ^ (frame & 0x01u)) & 0x0Fu),
        static_cast<std::uint8_t>((frame % 4u == seat_idx) ? 0x10u : 0x00u)
    };
}

void test_live_2p_plus_spectator_invite_rollback_and_transcript() {
    auto dir = std::make_unique<OnlineRoomDirectory>(0xABC123ULL, std::uint16_t{0x1A2Bu});
    auto host_bridge = std::make_unique<ClassicOnlineMatchBridge>();
    auto guest_bridge = std::make_unique<ClassicOnlineMatchBridge>();
    auto spec_bridge = std::make_unique<ClassicOnlineMatchBridge>();

    CHECK(host_bridge->bind_localhost(0u));
    CHECK(guest_bridge->bind_localhost(0u));
    CHECK(spec_bridge->bind_localhost(0u));

    const OnlineIpEndpoint host_ep = host_bridge->local_endpoint();
    const OnlineIpEndpoint guest_ep = guest_bridge->local_endpoint();
    const OnlineIpEndpoint spec_ep = spec_bridge->local_endpoint();
    CHECK(host_bridge->set_peer_endpoint(OnlineSeat::guest, guest_ep));
    CHECK(host_bridge->set_peer_endpoint(OnlineSeat::spectator, spec_ep));
    CHECK(guest_bridge->set_peer_endpoint(OnlineSeat::host, host_ep));
    CHECK(guest_bridge->set_peer_endpoint(OnlineSeat::spectator, spec_ep));
    CHECK(spec_bridge->set_peer_endpoint(OnlineSeat::host, host_ep));

    // 1. 6-char invite handshake over real OS UDP sockets.
    OnlineRoomConfig room_cfg{};
    room_cfg.mode = OnlineMatchMode::classic_original;
    room_cfg.participant_cap = 2u;
    room_cfg.spectator_cap = 1u;
    room_cfg.redundant_window = 6u;
    room_cfg.stage_id = 34u;
    room_cfg.ruleset_crc32 = 0x55AA55AAu;
    OnlineRoomState room{};
    CHECK(dir->create_invited_room(room_cfg, 101u, "Host", room) == OnlineRoomRejectReason::none);

    OnlineWireFrame join_wf{};
    CHECK(build_relay_join_room_packet(
        room.invite_code.text.data(), 202u, "Guest", OnlineSeat::guest, OnlineMatchMode::classic_original, 0x55AA55AAu, 1u, join_wf));
    CHECK(guest_bridge->transport_mut().send_frame_to_seat(OnlineSeat::host, join_wf));
    CHECK(build_relay_join_room_packet(
        room.invite_code.text.data(), 303u, "Spec", OnlineSeat::spectator, OnlineMatchMode::classic_original, 0x55AA55AAu, 1u, join_wf));
    CHECK(spec_bridge->transport_mut().send_frame_to_seat(OnlineSeat::host, join_wf));

    int joined_cnt = 0;
    for (int a = 0; a < 200 && joined_cnt < 2; ++a) {
        OnlineWireFrame rx_f{};
        OnlineIpEndpoint rx_ep{};
        if (host_bridge->transport_mut().poll_raw_frame(rx_f, rx_ep)) {
            OnlineDecodedPacket dec{};
            CHECK(decode_wire_packet(rx_f.bytes.data(), rx_f.size, dec) == OnlineWireStatus::ok);
            CHECK(dec.header.type == OnlinePacketType::room_join_request);
            const std::string_view code_sv(reinterpret_cast<const char*>(dec.payload.data()), 6u);
            const OnlineSeat req_seat = static_cast<OnlineSeat>(dec.payload[6]);
            const OnlineMatchMode mode = static_cast<OnlineMatchMode>(dec.payload[7]);
            OnlineSeat assigned = OnlineSeat::unassigned;
            CHECK(dir->join_room_by_code(
                      code_sv, 202u + static_cast<std::uint64_t>(joined_cnt) * 101u, "Peer",
                      req_seat, mode, 0x55AA55AAu, assigned, room) == OnlineRoomRejectReason::none);
            std::array<std::uint8_t, 24> resp{};
            resp[0] = 1u;
            resp[2] = static_cast<std::uint8_t>(assigned);
            OnlineWireFrame resp_wf{};
            CHECK(encode_wire_packet(
                OnlinePacketType::room_join_response, 0u, OnlineSeat::host, room.session_id,
                static_cast<std::uint32_t>(joined_cnt + 1), resp.data(), 24u, resp_wf));
            CHECK(host_bridge->transport_mut().send_frame_to_endpoint(rx_ep, resp_wf));
            ++joined_cnt;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    CHECK(joined_cnt == 2);
    for (ClassicOnlineMatchBridge* p : {guest_bridge.get(), spec_bridge.get()}) {
        bool got = false;
        for (int a = 0; a < 200; ++a) {
            OnlineWireFrame f{};
            OnlineIpEndpoint ep{};
            if (p->transport_mut().poll_raw_frame(f, ep)) {
                got = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(got);
    }

    // 2. Initialize match bridges: Host uses rollback (speculative_lead=6), Guest & Spectator use lockstep.
    ClassicOnlineMatchBridgeConfig hcfg{};
    hcfg.lockstep = OnlineLockstepConfig{room.session_id, OnlineSeat::host, 0x03u, 6u, 0u, 15u, 120u, true};
    hcfg.max_rollback_frames = 12u;
    hcfg.speculative_lead_limit = 6u;
    hcfg.enable_rollback = true;
    hcfg.record_transcript = true;
    hcfg.broadcast_seat_mask = 0x13u;

    ClassicOnlineMatchBridgeConfig gcfg = hcfg;
    gcfg.lockstep.local_seat = OnlineSeat::guest;
    gcfg.enable_rollback = false;

    ClassicOnlineMatchBridgeConfig scfg = hcfg;
    scfg.lockstep.local_seat = OnlineSeat::spectator;
    scfg.enable_rollback = false;
    scfg.record_transcript = false;

    CHECK(host_bridge->initialize_match(hcfg));
    CHECK(guest_bridge->initialize_match(gcfg));
    CHECK(spec_bridge->initialize_match(scfg));

    const std::uint32_t target_frames = 120u;
    BridgeMockSim sim_host{};
    BridgeMockSim sim_guest{};
    BridgeMockSim sim_spec{};
    BridgeMockSim sim_ref{};
    for (std::uint32_t f = 0u; f < target_frames; ++f) {
        OnlineConfirmedFrameInputs ri{};
        ri.frame = f;
        ri.active_seat_mask = 0x03u;
        ri.inputs[0] = controller_pattern(0u, f);
        ri.inputs[1] = controller_pattern(1u, f);
        BridgeMockSim::hook_step(&sim_ref, f, ri);
    }
    const std::uint64_t expected_cs = BridgeMockSim::hook_checksum(&sim_ref);

    const ClassicOnlineSimHooks h_hooks = sim_host.hooks();
    const ClassicOnlineSimHooks g_hooks = sim_guest.hooks();
    const ClassicOnlineSimHooks s_hooks = sim_spec.hooks();

    ClassicOnlineBridgeStepResult h_res{};
    ClassicOnlineBridgeStepResult g_res{};
    ClassicOnlineBridgeStepResult s_res{};
    std::uint32_t host_cursor = 0u;
    std::uint32_t guest_cursor = 0u;

    auto tx_buf = std::make_unique<std::array<std::uint8_t, 8192>>();
    std::size_t tx_size = 0u;

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    for (int iter = 0; iter < 4000; ++iter) {
        if (host_bridge->confirmed_frame() >= target_frames &&
            guest_bridge->confirmed_frame() >= target_frames &&
            spec_bridge->confirmed_frame() >= target_frames) {
            break;
        }

        // Host speculates ahead while Guest intentionally pauses sending every 10th iter for 4 iters to force real rollbacks!
        if (host_cursor < target_frames &&
            host_bridge->speculative_frame() < host_bridge->confirmed_frame() + 6u) {
            const OnlineInputButtons hb = controller_pattern(0u, host_cursor);
            (void)host_bridge->tick_frame(hb.held, hb.pressed, h_hooks, h_res);
            if (h_res.advanced) {
                ++host_cursor;
            }
        } else {
            (void)host_bridge->pump_network();
            (void)host_bridge->resolve_pending_rollback(h_hooks, h_res);
            if ((iter % 4) == 0) {
                if (!host_bridge->session_mut().emit_recovery_for_lagging_peers()) {
                    (void)host_bridge->session_mut().emit_redundant_keepalive();
                }
                (void)host_bridge->pump_network();
            }
        }

        const bool hold_guest_tx = (iter % 12) >= 2 && (iter % 12) <= 5;
        if (!hold_guest_tx && guest_cursor < target_frames &&
            guest_bridge->session().next_local_input_frame() < guest_bridge->confirmed_frame() + 8u) {
            const OnlineInputButtons gb = controller_pattern(1u, guest_cursor);
            (void)guest_bridge->tick_frame(gb.held, gb.pressed, g_hooks, g_res);
            ++guest_cursor;
        } else {
            if ((iter % 4) == 0 && guest_cursor > 0u) {
                if (!guest_bridge->session_mut().emit_recovery_for_lagging_peers()) {
                    (void)guest_bridge->session_mut().emit_redundant_keepalive();
                }
            }
            (void)guest_bridge->pump_network();
            OnlineConfirmedFrameInputs stepped{};
            while (guest_bridge->confirmed_frame() < target_frames &&
                   guest_bridge->session_mut().try_step_lockstep(stepped)) {
                (void)BridgeMockSim::hook_step(&sim_guest, stepped.frame, stepped);
                if (stepped.frame % 15u == 0u) {
                    (void)guest_bridge->session_mut().record_local_checksum(
                        stepped.frame, BridgeMockSim::hook_checksum(&sim_guest), true);
                    (void)guest_bridge->pump_network();
                }
            }
        }

        (void)spec_bridge->tick_frame(0u, 0u, s_hooks, s_res);

        if (!h_res.advanced && !g_res.advanced && !s_res.advanced) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // Drain any final rollback/checkpoint packets cleanly.
    for (int tail = 0; tail < 50 && host_bridge->confirmed_frame() < target_frames; ++tail) {
        (void)host_bridge->pump_network();
        (void)host_bridge->resolve_pending_rollback(h_hooks, h_res);
        (void)guest_bridge->session_mut().emit_redundant_keepalive();
        (void)guest_bridge->pump_network();
        (void)spec_bridge->tick_frame(0u, 0u, s_hooks, s_res);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // Serialize CMJNLOG1 transcript & replay-verify inside zero-alloc tracked window!
    const bool tx_ok = host_bridge->serialize_transcript(tx_buf->data(), tx_buf->size(), tx_size);

    BridgeMockSim sim_replay{};
    std::uint64_t replay_final_cs = 0u;
    const bool replay_ok = host_bridge->verify_transcript_replay(sim_replay.hooks(), replay_final_cs);

    std::array<char, 768> json_buf{};
    std::size_t json_len = 0u;
    const bool json_ok = host_bridge->export_status_json(json_buf.data(), json_buf.size(), json_len);

    g_track_thread_heap_allocs = false;
    const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

    CHECK(allocs == 0u);
    CHECK(host_bridge->confirmed_frame() == target_frames);
    CHECK(guest_bridge->confirmed_frame() == target_frames);
    CHECK(spec_bridge->confirmed_frame() == target_frames);
    CHECK(sim_host.rollback_events > 0u);
    CHECK(host_bridge->rollback_window().mispredict_rollback_count() > 0u);
    CHECK(BridgeMockSim::hook_checksum(&sim_host) == expected_cs);
    CHECK(BridgeMockSim::hook_checksum(&sim_guest) == expected_cs);
    CHECK(BridgeMockSim::hook_checksum(&sim_spec) == expected_cs);
    CHECK(!host_bridge->desync_detected() && !guest_bridge->desync_detected());
    CHECK(tx_ok && tx_size > 36u && std::memcmp(tx_buf->data(), "CMJNLOG1", 8u) == 0);
    CHECK(replay_ok && replay_final_cs == expected_cs);
    CHECK(json_ok && json_len > 0u);

    // Verify CMJNLOG1 deserialization roundtrip.
    auto parsed_log = std::make_unique<OnlineNetTranscriptRecorder>();
    CHECK(OnlineNetTranscriptRecorder::deserialize(tx_buf->data(), tx_size, *parsed_log) == OnlineWireStatus::ok);
    CHECK(parsed_log->record_count() == host_bridge->transcript().record_count());

    host_bridge->close();
    guest_bridge->close();
    spec_bridge->close();
}

void test_desync_callback_over_live_udp() {
    auto b0 = std::make_unique<ClassicOnlineMatchBridge>();
    auto b1 = std::make_unique<ClassicOnlineMatchBridge>();
    CHECK(b0->bind_localhost(0u));
    CHECK(b1->bind_localhost(0u));
    CHECK(b0->set_peer_endpoint(OnlineSeat::guest, b1->local_endpoint()));
    CHECK(b1->set_peer_endpoint(OnlineSeat::host, b0->local_endpoint()));

    ClassicOnlineMatchBridgeConfig cfg0{};
    cfg0.lockstep = OnlineLockstepConfig{0x9999ULL, OnlineSeat::host, 0x03u, 4u, 0u, 10u, 120u, true};
    cfg0.enable_rollback = false;
    cfg0.broadcast_seat_mask = 0x03u;

    ClassicOnlineMatchBridgeConfig cfg1 = cfg0;
    cfg1.lockstep.local_seat = OnlineSeat::guest;

    CHECK(b0->initialize_match(cfg0));
    CHECK(b1->initialize_match(cfg1));

    BridgeMockSim sim0{};
    BridgeMockSim sim1{};
    const ClassicOnlineSimHooks h0 = sim0.hooks();
    const ClassicOnlineSimHooks h1 = sim1.hooks();
    ClassicOnlineBridgeStepResult r0{};
    ClassicOnlineBridgeStepResult r1{};

    for (std::uint32_t f = 0u; f <= 20u; ++f) {
        if (f == 10u) {
            sim1.ball_x ^= 0x01u; // Inject silent desync right before frame 10 steps!
        }
        const OnlineInputButtons b0_in = controller_pattern(0u, f);
        const OnlineInputButtons b1_in = controller_pattern(1u, f);
        CHECK(b0->tick_frame(b0_in.held, b0_in.pressed, h0, r0));
        CHECK(b1->tick_frame(b1_in.held, b1_in.pressed, h1, r1));
        for (int a = 0; a < 50 && (!r0.advanced || !r1.advanced); ++a) {
            if (!r0.advanced) {
                (void)b0->pump_network();
                OnlineConfirmedFrameInputs stepped{};
                if (b0->session_mut().try_step_lockstep(stepped)) {
                    (void)BridgeMockSim::hook_step(&sim0, stepped.frame, stepped);
                    if (stepped.frame % 10u == 0u) {
                        (void)b0->session_mut().record_local_checksum(
                            stepped.frame, BridgeMockSim::hook_checksum(&sim0), true);
                        (void)b0->pump_network();
                    }
                    r0.advanced = true;
                }
            }
            if (!r1.advanced) {
                (void)b1->pump_network();
                OnlineConfirmedFrameInputs stepped{};
                if (b1->session_mut().try_step_lockstep(stepped)) {
                    (void)BridgeMockSim::hook_step(&sim1, stepped.frame, stepped);
                    if (stepped.frame % 10u == 0u) {
                        (void)b1->session_mut().record_local_checksum(
                            stepped.frame, BridgeMockSim::hook_checksum(&sim1), true);
                        (void)b1->pump_network();
                    }
                    r1.advanced = true;
                }
            }
            if (!r0.advanced || !r1.advanced) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        if (b0->desync_detected() && b1->desync_detected()) {
            break;
        }
    }

    for (int a = 0; a < 100 && (!b0->desync_detected() || !b1->desync_detected()); ++a) {
        (void)b0->tick_frame(0u, 0u, h0, r0);
        (void)b1->tick_frame(0u, 0u, h1, r1);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    CHECK(b0->desync_detected());
    CHECK(b1->desync_detected());
    CHECK(sim0.desync_events == 1u);
    CHECK(sim1.desync_events == 1u);
    CHECK(sim0.last_desync.frame == 10u);

    const std::string status_json = b0->export_status_json();
    CHECK(status_json.find("\"phase\":\"desynced\"") != std::string::npos);
    CHECK(status_json.find("\"desync_count\":1") != std::string::npos);

    b0->close();
    b1->close();
}

} // namespace

int main() {
    try {
        test_live_2p_plus_spectator_invite_rollback_and_transcript();
        test_desync_callback_over_live_udp();
        std::cout << "[PASS] classic_online_match_bridge_tests (" << g_checks << " checks, allocs=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
