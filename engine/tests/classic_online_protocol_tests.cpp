#include "captain/classic_online_protocol.hpp"

#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>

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

struct MockSimState {
    std::uint32_t frame = 0u;
    std::uint32_t ball_x = 12800u;
    std::uint32_t ball_y = 9600u;
    std::uint32_t home_score = 0u;
    std::uint32_t away_score = 0u;
    std::uint64_t rng_state = 0x123456789ABCDEF0ULL;
    std::array<std::uint16_t, kOnlineMaxActiveSeats> stamina{1000u, 1000u, 1000u, 1000u};

    void step(const OnlineConfirmedFrameInputs& inputs) noexcept {
        ++frame;
        for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
            if ((inputs.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                continue;
            }
            const std::uint32_t h = inputs.inputs[i].held;
            const std::uint32_t p = inputs.inputs[i].pressed;
            const std::int32_t dx = static_cast<std::int32_t>((h & 0x01u) ? 5 : 0) -
                                    static_cast<std::int32_t>((h & 0x02u) ? 5 : 0);
            const std::int32_t dy = static_cast<std::int32_t>((h & 0x04u) ? 3 : 0) -
                                    static_cast<std::int32_t>((h & 0x08u) ? 3 : 0);
            ball_x = static_cast<std::uint32_t>(static_cast<std::int32_t>(ball_x) + dx * (static_cast<std::int32_t>(i) + 1));
            ball_y = static_cast<std::uint32_t>(static_cast<std::int32_t>(ball_y) + dy * (static_cast<std::int32_t>(i) + 1));
            if ((p & 0x10u) != 0u && stamina[i] > 5u) {
                stamina[i] = static_cast<std::uint16_t>(stamina[i] - 5u);
                if (i == 0u || i == 2u) {
                    home_score += (rng_state % 37u == 0u) ? 1u : 0u;
                } else {
                    away_score += (rng_state % 41u == 0u) ? 1u : 0u;
                }
            }
            rng_state ^= (static_cast<std::uint64_t>(h) << (i * 8u)) |
                         (static_cast<std::uint64_t>(p) << (32u + i * 8u));
            rng_state = (rng_state * 6364136223846793005ULL) + 1442695040888963407ULL;
        }
    }

    std::uint64_t checksum64() const noexcept {
        std::array<std::uint8_t, 36> buf{};
        std::memcpy(buf.data(), &frame, 4u);
        std::memcpy(buf.data() + 4u, &ball_x, 4u);
        std::memcpy(buf.data() + 8u, &ball_y, 4u);
        std::memcpy(buf.data() + 12u, &home_score, 4u);
        std::memcpy(buf.data() + 16u, &away_score, 4u);
        std::memcpy(buf.data() + 20u, &rng_state, 8u);
        std::memcpy(buf.data() + 28u, stamina.data(), 8u);
        return compute_fnv1a_64(buf.data(), buf.size());
    }

    void serialize(std::array<std::uint8_t, kOnlineMaxReconnectStateBytes>& out_blob, std::uint32_t& out_size) const noexcept {
        out_blob.fill(0u);
        std::memcpy(out_blob.data(), &frame, 4u);
        std::memcpy(out_blob.data() + 4u, &ball_x, 4u);
        std::memcpy(out_blob.data() + 8u, &ball_y, 4u);
        std::memcpy(out_blob.data() + 12u, &home_score, 4u);
        std::memcpy(out_blob.data() + 16u, &away_score, 4u);
        std::memcpy(out_blob.data() + 20u, &rng_state, 8u);
        std::memcpy(out_blob.data() + 28u, stamina.data(), 8u);
        out_size = 36u;
    }

    bool deserialize(const std::uint8_t* blob, std::uint32_t size) noexcept {
        if (blob == nullptr || size != 36u) {
            return false;
        }
        std::memcpy(&frame, blob, 4u);
        std::memcpy(&ball_x, blob + 4u, 4u);
        std::memcpy(&ball_y, blob + 8u, 4u);
        std::memcpy(&home_score, blob + 12u, 4u);
        std::memcpy(&away_score, blob + 16u, 4u);
        std::memcpy(&rng_state, blob + 20u, 8u);
        std::memcpy(stamina.data(), blob + 28u, 8u);
        return true;
    }
};

OnlineInputButtons deterministic_input(std::uint8_t seat_idx, std::uint32_t frame) noexcept {
    const std::uint32_t v = (frame * 17u + static_cast<std::uint32_t>(seat_idx) * 31u) ^ (frame >> 2u);
    return OnlineInputButtons{
        static_cast<std::uint8_t>(v & 0x0Fu),
        static_cast<std::uint8_t>((frame % 5u == seat_idx) ? 0x10u : 0x00u)
    };
}

void test_wire_framing_and_atomic_fuzz_rejection() {
    OnlineRedundantInputPayload in_pl{};
    in_pl.latest_frame = 42u;
    in_pl.ack_confirmed_frame = 38u;
    in_pl.sender_seat = OnlineSeat::coop_p3;
    in_pl.sample_count = 4u;
    for (std::uint8_t i = 0u; i < 4u; ++i) {
        in_pl.samples[i] = OnlineInputButtons{static_cast<std::uint8_t>(i + 1u), static_cast<std::uint8_t>(i * 2u)};
    }

    std::array<std::uint8_t, 64> payload_buf{};
    std::uint16_t payload_size = 0u;
    CHECK(encode_redundant_input_payload(in_pl, payload_buf.data(), payload_buf.size(), payload_size));
    CHECK(payload_size == 28u);

    OnlineWireFrame wire{};
    CHECK(encode_wire_packet(
        OnlinePacketType::redundant_input,
        0x03u,
        OnlineSeat::coop_p3,
        0xCAFEBABE12345678ULL,
        77u,
        payload_buf.data(),
        payload_size,
        wire));
    CHECK(wire.size == kOnlineWireHeaderSize + 28u + kOnlineWireTrailerSize);
    CHECK(std::memcmp(wire.bytes.data(), "CMJNET01", 8u) == 0);

    OnlineDecodedPacket decoded{};
    CHECK(decode_wire_packet(wire.bytes.data(), wire.size, decoded) == OnlineWireStatus::ok);
    CHECK(decoded.header.version == kOnlineProtocolVersion);
    CHECK(decoded.header.type == OnlinePacketType::redundant_input);
    CHECK(decoded.header.flags == 0x03u);
    CHECK(decoded.header.sender_seat == OnlineSeat::coop_p3);
    CHECK(decoded.header.session_id == 0xCAFEBABE12345678ULL);
    CHECK(decoded.header.sequence == 77u);
    CHECK(decoded.header.payload_size == 28u);

    OnlineRedundantInputPayload out_pl{};
    CHECK(decode_redundant_input_payload(decoded.payload.data(), decoded.header.payload_size, out_pl));
    CHECK(out_pl.latest_frame == 42u);
    CHECK(out_pl.ack_confirmed_frame == 38u);
    CHECK(out_pl.sender_seat == OnlineSeat::coop_p3);
    CHECK(out_pl.sample_count == 4u);
    CHECK(out_pl.samples[2].held == 3u && out_pl.samples[2].pressed == 4u);

    // Sentinel pattern to prove zero partial mutation on ANY decode error.
    OnlineDecodedPacket sentinel{};
    std::memset(&sentinel, 0xA5, sizeof(sentinel));
    OnlineDecodedPacket target = sentinel;

    // Null / truncated frames.
    CHECK(decode_wire_packet(nullptr, 10u, target) == OnlineWireStatus::truncated);
    CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    for (std::size_t trunc = 0u; trunc < wire.size; ++trunc) {
        const OnlineWireStatus st = decode_wire_packet(wire.bytes.data(), trunc, target);
        CHECK(st != OnlineWireStatus::ok);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }

    // Bad magic, version, packet type, seat, payload_too_large, trailing byte, CRC32, FNV64.
    {
        OnlineWireFrame bad = wire;
        bad.bytes[0] = 'X';
        CHECK(decode_wire_packet(bad.bytes.data(), bad.size, target) == OnlineWireStatus::bad_magic);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }
    {
        OnlineWireFrame bad = wire;
        bad.bytes[8] = 99u;
        CHECK(decode_wire_packet(bad.bytes.data(), bad.size, target) == OnlineWireStatus::unsupported_version);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }
    {
        OnlineWireFrame bad = wire;
        bad.bytes[10] = 250u;
        CHECK(decode_wire_packet(bad.bytes.data(), bad.size, target) == OnlineWireStatus::unknown_packet_type);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }
    {
        OnlineWireFrame bad = wire;
        bad.bytes[12] = 99u;
        CHECK(decode_wire_packet(bad.bytes.data(), bad.size, target) == OnlineWireStatus::malformed_payload);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }
    {
        OnlineWireFrame bad = wire;
        bad.bytes[14] = 0xFFu;
        bad.bytes[15] = 0x03u;
        CHECK(decode_wire_packet(bad.bytes.data(), bad.size, target) == OnlineWireStatus::payload_too_large);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }
    {
        OnlineWireFrame bad = wire;
        bad.bytes[bad.size] = 0u;
        CHECK(decode_wire_packet(bad.bytes.data(), static_cast<std::size_t>(bad.size) + 1u, target) ==
              OnlineWireStatus::length_mismatch);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }
    {
        OnlineWireFrame bad = wire;
        bad.bytes[kOnlineWireHeaderSize + 5u] ^= 0x01u;
        CHECK(decode_wire_packet(bad.bytes.data(), bad.size, target) == OnlineWireStatus::crc32_mismatch);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }
    {
        OnlineWireFrame bad = wire;
        bad.bytes[11] ^= 0x01u; // Header mutation caught by FNV64 trailer even though payload CRC matches.
        CHECK(decode_wire_packet(bad.bytes.data(), bad.size, target) == OnlineWireStatus::fnv64_mismatch);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }

    // Deterministic 500-case fuzz over wire bytes.
    std::uint64_t rng = 0x9E3779B97F4A7C15ULL;
    for (int iter = 0; iter < 500; ++iter) {
        rng = rng * 6364136223846793005ULL + 1ULL;
        OnlineWireFrame fuzz = wire;
        const std::size_t pos = static_cast<std::size_t>((rng >> 16u) % fuzz.size);
        const std::uint8_t xor_mask = static_cast<std::uint8_t>(1u << ((rng >> 8u) % 8u));
        fuzz.bytes[pos] ^= xor_mask;
        if (pos == 13u) {
            // Reserved header byte is still covered by FNV-1a 64 trailer!
        }
        CHECK(decode_wire_packet(fuzz.bytes.data(), fuzz.size, target) != OnlineWireStatus::ok);
        CHECK(std::memcmp(&target, &sentinel, sizeof(target)) == 0);
    }

    // Typed payload atomic rejections.
    OnlineRedundantInputPayload pl_sentinel{};
    std::memset(&pl_sentinel, 0x5A, sizeof(pl_sentinel));
    OnlineRedundantInputPayload pl_target = pl_sentinel;
    std::array<std::uint8_t, 28> bad_pl = {};
    std::memcpy(bad_pl.data(), payload_buf.data(), 28u);
    bad_pl[9] = 0u; // sample_count == 0
    CHECK(!decode_redundant_input_payload(bad_pl.data(), 28u, pl_target));
    CHECK(std::memcmp(&pl_target, &pl_sentinel, sizeof(pl_target)) == 0);

    std::memcpy(bad_pl.data(), payload_buf.data(), 28u);
    bad_pl[8] = static_cast<std::uint8_t>(OnlineSeat::spectator); // spectator cannot send inputs
    CHECK(!decode_redundant_input_payload(bad_pl.data(), 28u, pl_target));
    CHECK(std::memcmp(&pl_target, &pl_sentinel, sizeof(pl_target)) == 0);
}

void test_invite_codes_and_rooms() {
    for (std::uint32_t token = 1u; token <= 500u; ++token) {
        const OnlineInviteCode code = encode_invite_code(token, 0x1A2Bu);
        CHECK(code.valid == 1u);
        CHECK(std::strlen(code.text.data()) == 6u);
        OnlineInviteValidation val{};
        CHECK(validate_invite_code(code.text.data(), val, 0x1A2Bu));
        CHECK(val.valid);
        CHECK(val.room_token == token);
        CHECK(std::strcmp(val.canonical.text.data(), code.text.data()) == 0);
    }

    // Case-insensitive + Crockford alias + atomic rejection of corrupted/wrong-length codes.
    const OnlineInviteCode c42 = encode_invite_code(42u, 0x1A2Bu);
    std::string lower(c42.text.data());
    for (char& ch : lower) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    OnlineInviteValidation val_ok{};
    CHECK(validate_invite_code(lower, val_ok, 0x1A2Bu));
    CHECK(val_ok.room_token == 42u);

    OnlineInviteValidation val_sentinel{};
    std::memset(&val_sentinel, 0xCC, sizeof(val_sentinel));
    OnlineInviteValidation val_err = val_sentinel;
    CHECK(!validate_invite_code("ABCDE", val_err, 0x1A2Bu));
    CHECK(std::memcmp(&val_err, &val_sentinel, sizeof(val_err)) == 0);
    CHECK(!validate_invite_code("ABCDEFG", val_err, 0x1A2Bu));
    CHECK(std::memcmp(&val_err, &val_sentinel, sizeof(val_err)) == 0);
    CHECK(!validate_invite_code("ABCDEU", val_err, 0x1A2Bu));
    CHECK(std::memcmp(&val_err, &val_sentinel, sizeof(val_err)) == 0);

    std::string mutated(c42.text.data());
    mutated[0] = (mutated[0] == 'A') ? 'B' : 'A';
    CHECK(!validate_invite_code(mutated, val_err, 0x1A2Bu));
    CHECK(std::memcmp(&val_err, &val_sentinel, sizeof(val_err)) == 0);

    auto dir = std::make_unique<OnlineRoomDirectory>(0x1111ULL, std::uint16_t{0x1A2Bu});
    OnlineRoomConfig cfg{};
    cfg.mode = OnlineMatchMode::rebirth_fx;
    cfg.participant_cap = 4u;
    cfg.spectator_cap = 1u;
    cfg.ruleset_crc32 = 0xDEAD1234u;

    OnlineRoomState room{};
    CHECK(dir->create_invited_room(cfg, 1001u, "CaptainTsubasa", room) == OnlineRoomRejectReason::none);
    CHECK(dir->active_room_count() == 1u);
    CHECK(dir->lookup_room_by_code(room.invite_code.text.data()) != nullptr);

    OnlineSeat assigned = OnlineSeat::unassigned;
    OnlineRoomState joined{};
    // Reject wrong mode.
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(),
              1002u,
              "Hyuga",
              OnlineSeat::guest,
              OnlineMatchMode::classic_original,
              0xDEAD1234u,
              assigned,
              joined) == OnlineRoomRejectReason::mode_mismatch);

    // Join guest, coop_p3, coop_p4, spectator.
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 1002u, "Hyuga", OnlineSeat::guest,
              OnlineMatchMode::rebirth_fx, 0xDEAD1234u, assigned, joined) == OnlineRoomRejectReason::none);
    CHECK(assigned == OnlineSeat::guest);
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 1003u, "Misaki", OnlineSeat::coop_p3,
              OnlineMatchMode::rebirth_fx, 0xDEAD1234u, assigned, joined) == OnlineRoomRejectReason::none);
    CHECK(assigned == OnlineSeat::coop_p3);
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 1004u, "Wakashimazu", OnlineSeat::unassigned,
              OnlineMatchMode::rebirth_fx, 0xDEAD1234u, assigned, joined) == OnlineRoomRejectReason::none);
    CHECK(assigned == OnlineSeat::coop_p4);
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 1005u, "Coach", OnlineSeat::spectator,
              OnlineMatchMode::rebirth_fx, 0xDEAD1234u, assigned, joined) == OnlineRoomRejectReason::none);
    CHECK(assigned == OnlineSeat::spectator);
    CHECK(joined.participant_count == 5u);
    CHECK(joined.active_seat_mask == 0x0Fu);

    // Extra spectator & extra player rejected.
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 1006u, "Spec2", OnlineSeat::spectator,
              OnlineMatchMode::rebirth_fx, 0xDEAD1234u, assigned, joined) == OnlineRoomRejectReason::spectators_full);
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 1007u, "Extra", OnlineSeat::unassigned,
              OnlineMatchMode::rebirth_fx, 0xDEAD1234u, assigned, joined) == OnlineRoomRejectReason::room_full);
}

void test_random_matchmaking_filters() {
    auto mm = std::make_unique<OnlineMatchmaker>(0x55AAULL);
    std::uint64_t tid = 0u;

    OnlineMatchmakingTicket t_classic_hi{};
    t_classic_hi.player_uid = 1u;
    t_classic_hi.mode_filter = OnlineModeFilter::classic_original;
    t_classic_hi.participant_cap = 2u;
    t_classic_hi.max_latency_ms = 60u;
    t_classic_hi.reported_latency_ms = 40u;
    t_classic_hi.ruleset_crc32 = 0x1111u;
    t_classic_hi.player_tag = make_fixed_tag("P1");
    CHECK(mm->enqueue_ticket(t_classic_hi, tid) == OnlineRoomRejectReason::none);

    OnlineMatchmakingTicket t_rebirth{};
    t_rebirth.player_uid = 2u;
    t_rebirth.mode_filter = OnlineModeFilter::rebirth_fx;
    t_rebirth.participant_cap = 2u;
    t_rebirth.max_latency_ms = 100u;
    t_rebirth.reported_latency_ms = 30u;
    t_rebirth.ruleset_crc32 = 0x1111u;
    t_rebirth.player_tag = make_fixed_tag("P2");
    CHECK(mm->enqueue_ticket(t_rebirth, tid) == OnlineRoomRejectReason::none);

    OnlineMatchmakingTicket t_high_rtt{};
    t_high_rtt.player_uid = 3u;
    t_high_rtt.mode_filter = OnlineModeFilter::classic_original;
    t_high_rtt.participant_cap = 2u;
    t_high_rtt.max_latency_ms = 200u;
    t_high_rtt.reported_latency_ms = 120u; // exceeds t_classic_hi.max_latency_ms (60)
    t_high_rtt.ruleset_crc32 = 0x1111u;
    CHECK(mm->enqueue_ticket(t_high_rtt, tid) == OnlineRoomRejectReason::none);

    OnlineRoomState room{};
    CHECK(!mm->try_match_room(room)); // None compatible yet!
    CHECK(mm->queue_size() == 3u);

    // Compatible ticket (any mode, 25ms RTT, max 100ms) matches P1 (classic_original)!
    OnlineMatchmakingTicket t_match{};
    t_match.player_uid = 4u;
    t_match.mode_filter = OnlineModeFilter::any;
    t_match.participant_cap = 2u;
    t_match.max_latency_ms = 100u;
    t_match.reported_latency_ms = 25u;
    t_match.ruleset_crc32 = 0x1111u;
    t_match.player_tag = make_fixed_tag("P4");
    CHECK(mm->enqueue_ticket(t_match, tid) == OnlineRoomRejectReason::none);

    CHECK(mm->try_match_room(room));
    CHECK(room.participant_count == 2u);
    CHECK(room.config.mode == OnlineMatchMode::classic_original);
    CHECK(room.participants[0].player_uid == 1u);
    CHECK(room.participants[1].player_uid == 4u);
    CHECK(mm->queue_size() == 2u);

    // 4-participant co-op matchmaking.
    for (std::uint64_t uid = 10u; uid < 14u; ++uid) {
        OnlineMatchmakingTicket c{};
        c.player_uid = uid;
        c.mode_filter = OnlineModeFilter::rebirth_fx;
        c.participant_cap = 4u;
        c.max_latency_ms = 150u;
        c.reported_latency_ms = 45u;
        c.ruleset_crc32 = 0x2222u;
        CHECK(mm->enqueue_ticket(c, tid) == OnlineRoomRejectReason::none);
    }
    CHECK(mm->try_match_room(room));
    CHECK(room.participant_count == 4u);
    CHECK(room.active_seat_mask == 0x0Fu);
    CHECK(room.config.mode == OnlineMatchMode::rebirth_fx);
}

void test_lossy_reordered_convergence_2p_and_4p() {
    // 1. 2-player convergence over lossy/duplicated/reordered link + zero-loss reference comparison.
    {
        auto s0 = std::make_unique<OnlineLockstepSession>();
        auto s1 = std::make_unique<OnlineLockstepSession>();
        auto link = std::make_unique<SimulatedNetLink>(SimulatedLinkConfig{80u, 28u, 25u, 20u, 35u, 0xABCDEF01ULL});

        OnlineLockstepConfig c0{0x1001ULL, OnlineSeat::host, 0x03u, 6u, 2u, 10u, 180u, true};
        OnlineLockstepConfig c1{0x1001ULL, OnlineSeat::guest, 0x03u, 6u, 2u, 10u, 180u, true};
        CHECK(s0->initialize(c0));
        CHECK(s1->initialize(c1));

        MockSimState sim0{};
        MockSimState sim1{};
        MockSimState ref_sim{};

        const std::uint32_t target_frames = 150u;
        std::uint32_t sent_frames = 2u; // input_delay_frames == 2 already prefilled 0..1

        for (int tick = 0; tick < 800 && (s0->confirmed_frame() < target_frames || s1->confirmed_frame() < target_frames); ++tick) {
            if (sent_frames < target_frames) {
                CHECK(s0->submit_local_input(deterministic_input(0u, sent_frames)));
                CHECK(s1->submit_local_input(deterministic_input(1u, sent_frames)));
                ++sent_frames;
            } else if ((tick % 2) == 0) {
                CHECK(s0->emit_redundant_keepalive());
                CHECK(s1->emit_redundant_keepalive());
            }

            OnlineWireFrame pkt{};
            while (s0->pop_outgoing(pkt)) {
                CHECK(link->send(0u, 1u, pkt));
            }
            while (s1->pop_outgoing(pkt)) {
                CHECK(link->send(1u, 0u, pkt));
            }

            link->advance_ms(16u);
            while (link->poll_ready(0u, pkt)) {
                CHECK(s0->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
            }
            while (link->poll_ready(1u, pkt)) {
                CHECK(s1->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
            }

            OnlineConfirmedFrameInputs stepped{};
            while (s0->confirmed_frame() < target_frames && s0->try_step_lockstep(stepped)) {
                sim0.step(stepped);
                if (stepped.frame % 10u == 0u) {
                    CHECK(s0->record_local_checksum(stepped.frame, sim0.checksum64(), true));
                }
            }
            while (s1->confirmed_frame() < target_frames && s1->try_step_lockstep(stepped)) {
                sim1.step(stepped);
                if (stepped.frame % 10u == 0u) {
                    CHECK(s1->record_local_checksum(stepped.frame, sim1.checksum64(), true));
                }
            }
        }

        // Reference zero-loss run for exact bit-identity verification.
        for (std::uint32_t f = 0u; f < target_frames; ++f) {
            OnlineConfirmedFrameInputs ref_in{};
            ref_in.frame = f;
            ref_in.active_seat_mask = 0x03u;
            if (f >= 2u) {
                ref_in.inputs[0] = deterministic_input(0u, f);
                ref_in.inputs[1] = deterministic_input(1u, f);
            }
            ref_sim.step(ref_in);
        }

        CHECK(s0->confirmed_frame() == target_frames);
        CHECK(s1->confirmed_frame() == target_frames);
        CHECK(sim0.checksum64() == ref_sim.checksum64());
        CHECK(sim1.checksum64() == ref_sim.checksum64());
        CHECK(s0->input_digest32() == s1->input_digest32());
        CHECK(!s0->desync_report().detected);
        CHECK(!s1->desync_report().detected);
        CHECK(link->stats().dropped > 0u);
        CHECK(link->stats().duplicated > 0u);
        CHECK(link->stats().reordered_deliveries > 0u);
    }

    // 2. 4-participant co-op + spectator convergence over lossy/reordered mesh.
    {
        std::array<std::unique_ptr<OnlineLockstepSession>, 5> nodes{};
        std::array<MockSimState, 5> sims{};
        const std::array<OnlineSeat, 5> seats{
            OnlineSeat::host, OnlineSeat::guest, OnlineSeat::coop_p3, OnlineSeat::coop_p4, OnlineSeat::spectator};
        for (std::size_t i = 0u; i < 5u; ++i) {
            nodes[i] = std::make_unique<OnlineLockstepSession>();
            CHECK(nodes[i]->initialize(OnlineLockstepConfig{
                0x4004ULL, seats[i], 0x0Fu, 6u, 1u, 12u, 180u, true}));
        }

        // Spectator must not inject local gameplay input.
        CHECK(!nodes[4]->submit_local_input(OnlineInputButtons{1u, 1u}));

        auto link = std::make_unique<SimulatedNetLink>(SimulatedLinkConfig{70u, 20u, 20u, 15u, 30u, 0xCAFE4444ULL});
        const std::uint32_t target_frames = 120u;
        std::uint32_t sent_frames = 1u;

        for (int tick = 0; tick < 800; ++tick) {
            bool all_done = true;
            for (std::size_t i = 0u; i < 5u; ++i) {
                if (nodes[i]->confirmed_frame() < target_frames) {
                    all_done = false;
                    break;
                }
            }
            if (all_done) {
                break;
            }

            if (sent_frames < target_frames) {
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    CHECK(nodes[i]->submit_local_input(deterministic_input(i, sent_frames)));
                }
                ++sent_frames;
            } else if ((tick % 2) == 0) {
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    CHECK(nodes[i]->emit_redundant_keepalive());
                }
            }

            OnlineWireFrame pkt{};
            for (std::uint8_t i = 0u; i < 4u; ++i) {
                while (nodes[i]->pop_outgoing(pkt)) {
                    link->broadcast(i, 0x1Fu, pkt); // broadcast to 4 active players + spectator (bit 4)
                }
            }

            link->advance_ms(16u);
            for (std::uint8_t dst = 0u; dst < 5u; ++dst) {
                while (link->poll_ready(dst, pkt)) {
                    CHECK(nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
                }
            }

            OnlineConfirmedFrameInputs stepped{};
            for (std::size_t i = 0u; i < 5u; ++i) {
                while (nodes[i]->confirmed_frame() < target_frames && nodes[i]->try_step_lockstep(stepped)) {
                    sims[i].step(stepped);
                    if (stepped.frame % 12u == 0u && i < 4u) {
                        CHECK(nodes[i]->record_local_checksum(stepped.frame, sims[i].checksum64(), true));
                    }
                }
            }
        }

        const std::uint64_t expected_checksum = sims[0].checksum64();
        for (std::size_t i = 0u; i < 5u; ++i) {
            CHECK(nodes[i]->confirmed_frame() == target_frames);
            CHECK(sims[i].checksum64() == expected_checksum);
            CHECK(!nodes[i]->desync_report().detected);
        }
    }
}

void test_desync_detection_and_report() {
    auto host = std::make_unique<OnlineLockstepSession>();
    auto guest = std::make_unique<OnlineLockstepSession>();
    CHECK(host->initialize(OnlineLockstepConfig{0x9001ULL, OnlineSeat::host, 0x03u, 4u, 0u, 10u, 180u, true}));
    CHECK(guest->initialize(OnlineLockstepConfig{0x9001ULL, OnlineSeat::guest, 0x03u, 4u, 0u, 10u, 180u, true}));

    MockSimState host_sim{};
    MockSimState guest_sim{};

    for (std::uint32_t f = 0u; f <= 40u; ++f) {
        CHECK(host->submit_local_input(deterministic_input(0u, f)));
        CHECK(guest->submit_local_input(deterministic_input(1u, f)));

        OnlineWireFrame pkt{};
        while (host->pop_outgoing(pkt)) {
            CHECK(guest->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
        }
        while (guest->pop_outgoing(pkt)) {
            CHECK(host->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
        }

        OnlineConfirmedFrameInputs in_h{};
        OnlineConfirmedFrameInputs in_g{};
        CHECK(host->try_step_lockstep(in_h));
        CHECK(guest->try_step_lockstep(in_g));
        host_sim.step(in_h);
        guest_sim.step(in_g);

        if (f == 40u) {
            guest_sim.ball_x ^= 0x01u; // Inject 1-bit silent simulation desync.
        }
        if (f % 10u == 0u) {
            CHECK(host->record_local_checksum(f, host_sim.checksum64(), true));
            CHECK(guest->record_local_checksum(f, guest_sim.checksum64(), true));
            while (host->pop_outgoing(pkt)) {
                CHECK(guest->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
            }
            while (guest->pop_outgoing(pkt)) {
                CHECK(host->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
            }
        }
    }

    CHECK(host->phase() == OnlineSessionPhase::desynced);
    CHECK(guest->phase() == OnlineSessionPhase::desynced);
    CHECK(host->desync_report().detected);
    CHECK(host->desync_report().frame == 40u);
    CHECK(host->desync_report().local_checksum64 == host_sim.checksum64());
    CHECK(host->desync_report().remote_checksum64 == guest_sim.checksum64());
    CHECK(guest->desync_report().detected);
    CHECK(guest->desync_report().frame == 40u);
    CHECK(!host->can_step_lockstep());
}

void test_disconnect_grace_reconnect_handoff() {
    std::array<std::unique_ptr<OnlineLockstepSession>, 4> nodes{};
    std::array<MockSimState, 4> sims{};
    const std::array<OnlineSeat, 4> seats{
        OnlineSeat::host, OnlineSeat::guest, OnlineSeat::coop_p3, OnlineSeat::coop_p4};
    for (std::size_t i = 0u; i < 4u; ++i) {
        nodes[i] = std::make_unique<OnlineLockstepSession>();
        CHECK(nodes[i]->initialize(OnlineLockstepConfig{0x7777ULL, seats[i], 0x0Fu, 4u, 0u, 10u, 120u, true}));
    }

    auto deliver_all = [&](std::uint8_t skip_mask) {
        OnlineWireFrame pkt{};
        for (std::uint8_t src = 0u; src < 4u; ++src) {
            while (nodes[src]->pop_outgoing(pkt)) {
                for (std::uint8_t dst = 0u; dst < 4u; ++dst) {
                    if (dst == src || (skip_mask & static_cast<std::uint8_t>(1u << dst)) != 0u) {
                        continue;
                    }
                    CHECK(nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
                }
            }
        }
    };

    // Run cleanly to frame 50.
    for (std::uint32_t f = 0u; f < 50u; ++f) {
        for (std::uint8_t i = 0u; i < 4u; ++i) {
            CHECK(nodes[i]->submit_local_input(deterministic_input(i, f)));
        }
        deliver_all(0u);
        OnlineConfirmedFrameInputs stepped{};
        for (std::uint8_t i = 0u; i < 4u; ++i) {
            CHECK(nodes[i]->try_step_lockstep(stepped));
            sims[i].step(stepped);
        }
    }

    // coop_p3 disconnects with grace window and reconnect token 0xCAFE1234.
    const std::uint32_t token = 0xCAFE1234u;
    CHECK(nodes[0]->initiate_disconnect(OnlineSeat::coop_p3, OnlineDisconnectReason::timeout, true, token));
    deliver_all(0x04u); // skip disconnected coop_p3

    CHECK(nodes[0]->phase() == OnlineSessionPhase::paused_grace_reconnect);
    CHECK(nodes[1]->phase() == OnlineSessionPhase::paused_grace_reconnect);
    CHECK(nodes[3]->phase() == OnlineSessionPhase::paused_grace_reconnect);
    CHECK(nodes[0]->seat_state(OnlineSeat::coop_p3) == OnlineSeatConnectionState::grace_window);
    CHECK(!nodes[0]->can_step_lockstep());

    // Advance 40 frames inside grace window (still < 120).
    nodes[0]->advance_grace_tick(40u);
    CHECK(nodes[0]->seat_state(OnlineSeat::coop_p3) == OnlineSeatConnectionState::grace_window);

    // Wrong reconnect token is rejected without changing seat state.
    std::array<std::uint8_t, kOnlineMaxReconnectStateBytes> snap_blob{};
    std::uint32_t snap_size = 0u;
    sims[0].serialize(snap_blob, snap_size);
    CHECK(nodes[0]->accept_reconnect_and_emit_handoff(
        OnlineSeat::coop_p3, 0xBAD00001u, snap_blob.data(), snap_size, sims[0].checksum64()));
    OnlineWireFrame reject_pkt{};
    CHECK(nodes[0]->pop_outgoing(reject_pkt));
    OnlineDecodedPacket decoded_rej{};
    CHECK(decode_wire_packet(reject_pkt.bytes.data(), reject_pkt.size, decoded_rej) == OnlineWireStatus::ok);
    OnlineReconnectHandoffPayload rej_ho{};
    CHECK(decode_reconnect_handoff_payload(decoded_rej.payload.data(), decoded_rej.header.payload_size, rej_ho));
    CHECK(rej_ho.accepted == 0u);
    CHECK(nodes[0]->seat_state(OnlineSeat::coop_p3) == OnlineSeatConnectionState::grace_window);

    // Valid reconnect request from coop_p3 (simulate fresh client session state).
    nodes[2] = std::make_unique<OnlineLockstepSession>();
    CHECK(nodes[2]->initialize(OnlineLockstepConfig{0x7777ULL, OnlineSeat::coop_p3, 0x0Fu, 4u, 0u, 10u, 120u, true}));
    sims[2] = MockSimState{}; // Wipe local sim to prove full state handoff recovery!
    OnlineWireFrame req_pkt{};
    CHECK(nodes[2]->build_reconnect_request(token, req_pkt));
    CHECK(nodes[0]->receive_wire_bytes(req_pkt.bytes.data(), req_pkt.size) == OnlineWireStatus::ok);

    CHECK(nodes[0]->accept_reconnect_and_emit_handoff(
        OnlineSeat::coop_p3, token, snap_blob.data(), snap_size, sims[0].checksum64()));
    deliver_all(0u); // Broadcast handoff to guest, coop_p3, coop_p4!

    OnlineReconnectHandoffPayload received_ho{};
    CHECK(nodes[2]->consume_pending_handoff(received_ho));
    CHECK(received_ho.accepted == 1u);
    CHECK(received_ho.resume_frame == 50u);
    CHECK(sims[2].deserialize(received_ho.state_blob.data(), received_ho.state_blob_size));
    CHECK(sims[2].checksum64() == received_ho.state_checksum64);

    // Continue all 4 participants from frame 50 to 110 and verify bit-identical convergence.
    for (std::uint32_t f = 50u; f < 110u; ++f) {
        for (std::uint8_t i = 0u; i < 4u; ++i) {
            CHECK(nodes[i]->submit_local_input(deterministic_input(i, f)));
        }
        deliver_all(0u);
        OnlineConfirmedFrameInputs stepped{};
        for (std::uint8_t i = 0u; i < 4u; ++i) {
            CHECK(nodes[i]->try_step_lockstep(stepped));
            sims[i].step(stepped);
        }
    }
    const std::uint64_t final_cs = sims[0].checksum64();
    for (std::size_t i = 0u; i < 4u; ++i) {
        CHECK(nodes[i]->confirmed_frame() == 110u);
        CHECK(sims[i].checksum64() == final_cs);
    }

    // Verify grace window expiration transitions seat to disconnected_final.
    CHECK(nodes[0]->initiate_disconnect(OnlineSeat::guest, OnlineDisconnectReason::timeout, true, 0x1234u));
    nodes[0]->advance_grace_tick(121u);
    CHECK(nodes[0]->seat_state(OnlineSeat::guest) == OnlineSeatConnectionState::disconnected_final);
}

void test_zero_heap_allocations_hot_path() {
    auto s0 = std::make_unique<OnlineLockstepSession>();
    auto s1 = std::make_unique<OnlineLockstepSession>();
    auto link = std::make_unique<SimulatedNetLink>(SimulatedLinkConfig{40u, 10u, 15u, 10u, 20u, 0x55556666ULL});
    auto dir = std::make_unique<OnlineRoomDirectory>();
    auto mm = std::make_unique<OnlineMatchmaker>();

    CHECK(s0->initialize(OnlineLockstepConfig{0xA1B2ULL, OnlineSeat::host, 0x03u, 6u, 0u, 10u, 180u, true}));
    CHECK(s1->initialize(OnlineLockstepConfig{0xA1B2ULL, OnlineSeat::guest, 0x03u, 6u, 0u, 10u, 180u, true}));

    OnlineRoomConfig rcfg{};
    OnlineRoomState room{};
    CHECK(dir->create_invited_room(rcfg, 501u, "Host", room) == OnlineRoomRejectReason::none);

    OnlineMatchmakingTicket tk{};
    tk.player_uid = 601u;
    tk.participant_cap = 2u;
    std::uint64_t tid = 0u;
    CHECK(mm->enqueue_ticket(tk, tid) == OnlineRoomRejectReason::none);
    CHECK(mm->cancel_ticket(tid));

    MockSimState sim0{};
    MockSimState sim1{};
    OnlineWireFrame pkt{};
    OnlineDecodedPacket decoded{};
    OnlineConfirmedFrameInputs stepped{};
    OnlineInviteValidation inv{};

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    for (std::uint32_t f = 0u; f < 100u; ++f) {
        const OnlineInviteCode code = encode_invite_code(f + 1u);
        (void)validate_invite_code(code.text.data(), inv);

        (void)s0->submit_local_input(deterministic_input(0u, f));
        (void)s1->submit_local_input(deterministic_input(1u, f));

        while (s0->pop_outgoing(pkt)) {
            (void)decode_wire_packet(pkt.bytes.data(), pkt.size, decoded);
            (void)link->send(0u, 1u, pkt);
        }
        while (s1->pop_outgoing(pkt)) {
            (void)decode_wire_packet(pkt.bytes.data(), pkt.size, decoded);
            (void)link->send(1u, 0u, pkt);
        }

        link->advance_ms(16u);
        while (link->poll_ready(0u, pkt)) {
            (void)s0->receive_wire_bytes(pkt.bytes.data(), pkt.size);
        }
        while (link->poll_ready(1u, pkt)) {
            (void)s1->receive_wire_bytes(pkt.bytes.data(), pkt.size);
        }

        while (s0->try_step_lockstep(stepped)) {
            sim0.step(stepped);
            if (stepped.frame % 10u == 0u) {
                (void)s0->record_local_checksum(stepped.frame, sim0.checksum64(), true);
            }
        }
        while (s1->try_step_lockstep(stepped)) {
            sim1.step(stepped);
            if (stepped.frame % 10u == 0u) {
                (void)s1->record_local_checksum(stepped.frame, sim1.checksum64(), true);
            }
        }
    }

    // Drain tail packets so both finish cleanly inside tracked window.
    for (int tail = 0; tail < 40; ++tail) {
        while (s0->pop_outgoing(pkt)) { (void)link->send(0u, 1u, pkt); }
        while (s1->pop_outgoing(pkt)) { (void)link->send(1u, 0u, pkt); }
        link->advance_ms(16u);
        while (link->poll_ready(0u, pkt)) { (void)s0->receive_wire_bytes(pkt.bytes.data(), pkt.size); }
        while (link->poll_ready(1u, pkt)) { (void)s1->receive_wire_bytes(pkt.bytes.data(), pkt.size); }
        while (s0->try_step_lockstep(stepped)) { sim0.step(stepped); }
        while (s1->try_step_lockstep(stepped)) { sim1.step(stepped); }
    }

    g_track_thread_heap_allocs = false;
    const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

    CHECK(allocs == 0u);
    CHECK(s0->confirmed_frame() == 100u);
    CHECK(s1->confirmed_frame() == 100u);
    CHECK(sim0.checksum64() == sim1.checksum64());
}

} // namespace

int main() {
    try {
        test_wire_framing_and_atomic_fuzz_rejection();
        test_invite_codes_and_rooms();
        test_random_matchmaking_filters();
        test_lossy_reordered_convergence_2p_and_4p();
        test_desync_detection_and_report();
        test_disconnect_grace_reconnect_handoff();
        test_zero_heap_allocations_hot_path();
        std::cout << "[PASS] classic_online_protocol_tests (" << g_checks << " checks, allocs=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
