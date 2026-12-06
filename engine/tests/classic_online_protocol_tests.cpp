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

void test_lobby_state_machine_and_rules_negotiation() {
    auto dir = std::make_unique<OnlineRoomDirectory>(0x2468ULL, std::uint16_t{0x1A2Bu});
    OnlineRoomConfig cfg{};
    cfg.mode = OnlineMatchMode::classic_original;
    cfg.participant_cap = 2u;
    cfg.spectator_cap = 1u;
    cfg.stage_id = 1u;
    cfg.ruleset_crc32 = 0x10101010u;

    OnlineRoomState room{};
    CHECK(dir->create_invited_room_at(cfg, 100u, "Host", 500u, 10u, room) == OnlineRoomRejectReason::none);
    CHECK(room.lobby_state == OnlineLobbyState::waiting);
    CHECK(room.host_uid == 100u);
    CHECK(room.invite_expire_frame == 500u);

    // Invite expiry check.
    CHECK(dir->lookup_room_by_code(room.invite_code.text.data(), 499u) != nullptr);
    CHECK(dir->lookup_room_by_code(room.invite_code.text.data(), 500u) == nullptr);

    OnlineSeat assigned = OnlineSeat::unassigned;
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(),
              999u,
              "Late",
              OnlineSeat::guest,
              OnlineMatchMode::classic_original,
              0x10101010u,
              assigned,
              room,
              500u) == OnlineRoomRejectReason::invite_expired);

    // Repeated malformed-join rate limiting (3 bad attempts trigger cooldown, lifted after cooldown).
    for (std::uint64_t t = 10u; t < 13u; ++t) {
        CHECK(dir->join_room_by_code(
                  "BADCOD", 777u, "Spammer", OnlineSeat::guest,
                  OnlineMatchMode::classic_original, 0x10101010u, assigned, room, t) ==
              OnlineRoomRejectReason::invalid_invite_code);
    }
    // 4th attempt during cooldown is rate_limited even with valid invite code & rules.
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 777u, "Spammer", OnlineSeat::guest,
              OnlineMatchMode::classic_original, 0x10101010u, assigned, room, 15u) ==
          OnlineRoomRejectReason::rate_limited);
    // After cooldown expires (12 + 60 = 72), valid join succeeds.
    CHECK(dir->join_room_by_code(
              room.invite_code.text.data(), 777u, "Guest777", OnlineSeat::guest,
              OnlineMatchMode::classic_original, 0x10101010u, assigned, room, 75u) ==
          OnlineRoomRejectReason::none);
    CHECK(assigned == OnlineSeat::guest);
    CHECK(room.lobby_state == OnlineLobbyState::ready_check);

    // Non-host cannot negotiate/lock/start/rematch.
    CHECK(dir->negotiate_rules(
              room.session_id, 777u, 15u, OnlineMatchMode::rebirth_fx, 0x20202020u, room) ==
          OnlineRoomRejectReason::not_host);
    CHECK(dir->lock_rules(room.session_id, 777u, room) == OnlineRoomRejectReason::not_host);
    CHECK(dir->start_match(room.session_id, 777u, room) == OnlineRoomRejectReason::not_host);

    // Invalid stage rejected.
    CHECK(dir->negotiate_rules(
              room.session_id, 100u, 0u, OnlineMatchMode::rebirth_fx, 0x20202020u, room) ==
          OnlineRoomRejectReason::invalid_stage);
    CHECK(dir->negotiate_rules(
              room.session_id, 100u, 35u, OnlineMatchMode::rebirth_fx, 0x20202020u, room) ==
          OnlineRoomRejectReason::invalid_stage);

    // Ready check -> rule change clears guest ready -> re-ready -> lock -> start -> rematch.
    CHECK(dir->set_participant_ready(room.session_id, 777u, true, room) == OnlineRoomRejectReason::none);
    CHECK(dir->negotiate_rules(
              room.session_id, 100u, 34u, OnlineMatchMode::rebirth_fx, 0x20202020u, room) ==
          OnlineRoomRejectReason::none);
    CHECK(room.config.stage_id == 34u);
    CHECK(room.config.mode == OnlineMatchMode::rebirth_fx);
    CHECK(dir->lock_rules(room.session_id, 100u, room) == OnlineRoomRejectReason::not_all_ready);

    CHECK(dir->set_participant_ready(room.session_id, 777u, true, room) == OnlineRoomRejectReason::none);
    CHECK(dir->lock_rules(room.session_id, 100u, room) == OnlineRoomRejectReason::none);
    CHECK(room.lobby_state == OnlineLobbyState::rules_locked);
    CHECK(dir->negotiate_rules(
              room.session_id, 100u, 10u, OnlineMatchMode::classic_original, 0x10101010u, room) ==
          OnlineRoomRejectReason::invalid_lobby_state);

    CHECK(dir->start_match(room.session_id, 100u, room) == OnlineRoomRejectReason::none);
    CHECK(room.lobby_state == OnlineLobbyState::in_match);
    CHECK(room.started);

    CHECK(dir->finish_match_to_rematch(room.session_id, 100u, room) == OnlineRoomRejectReason::none);
    CHECK(room.lobby_state == OnlineLobbyState::post_match_rematch);
    CHECK(!room.started);
    CHECK(dir->advance_rematch_to_lobby(room.session_id, 100u, room) == OnlineRoomRejectReason::not_all_ready);

    CHECK(dir->set_participant_ready(room.session_id, 100u, true, room) == OnlineRoomRejectReason::none);
    CHECK(dir->set_participant_ready(room.session_id, 777u, true, room) == OnlineRoomRejectReason::none);
    CHECK(dir->advance_rematch_to_lobby(room.session_id, 100u, room) == OnlineRoomRejectReason::none);
    CHECK(room.lobby_state == OnlineLobbyState::ready_check);
    CHECK(room.rematch_count == 1u);
}

void test_snapshot_chunk_streaming_and_atomic_rejection() {
    auto sender = std::make_unique<OnlineLockstepSession>();
    CHECK(sender->initialize(OnlineLockstepConfig{0x8888ULL, OnlineSeat::host, 0x0Fu, 4u, 0u, 10u, 180u, true}));

    std::array<std::uint8_t, 1000> blob{};
    for (std::size_t i = 0u; i < blob.size(); ++i) {
        blob[i] = static_cast<std::uint8_t>((i * 29u + 7u) & 0xFFu);
    }
    const std::uint16_t total_chunks = OnlineLockstepSession::snapshot_chunk_count(static_cast<std::uint32_t>(blob.size()));
    CHECK(total_chunks == 4u);

    std::array<OnlineWireFrame, 4> frames{};
    std::array<OnlineSnapshotChunkPayload, 4> chunks{};
    for (std::uint16_t c = 0u; c < total_chunks; ++c) {
        CHECK(sender->build_snapshot_chunk_packet(
            OnlineSeat::spectator,
            1u,
            500u,
            blob.data(),
            static_cast<std::uint32_t>(blob.size()),
            0xF00DCAFE12345678ULL,
            c,
            frames[c]));
        OnlineDecodedPacket dec{};
        CHECK(decode_wire_packet(frames[c].bytes.data(), frames[c].size, dec) == OnlineWireStatus::ok);
        CHECK(decode_snapshot_chunk_payload(dec.payload.data(), dec.header.payload_size, chunks[c]));
    }

    // Atomic decode rejection on corrupted chunk payload.
    OnlineSnapshotChunkPayload chunk_sentinel{};
    std::memset(&chunk_sentinel, 0x5E, sizeof(chunk_sentinel));
    OnlineSnapshotChunkPayload chunk_target = chunk_sentinel;
    std::array<std::uint8_t, 320> raw_chunk{};
    std::uint16_t raw_size = 0u;
    CHECK(encode_snapshot_chunk_payload(chunks[0], raw_chunk.data(), raw_chunk.size(), raw_size));
    raw_chunk[40] ^= 0x01u; // corrupt chunk data byte -> CRC32 mismatch
    CHECK(!decode_snapshot_chunk_payload(raw_chunk.data(), raw_size, chunk_target));
    CHECK(std::memcmp(&chunk_target, &chunk_sentinel, sizeof(chunk_target)) == 0);

    // Out-of-order reassembly + atomic generation-mismatch & corrupt-chunk rejection.
    auto assembler = std::make_unique<OnlineSnapshotStreamAssembler>();
    CHECK(assembler->push_chunk(chunks[3]) == OnlineChunkStatus::accepted);
    CHECK(assembler->push_chunk(chunks[1]) == OnlineChunkStatus::accepted);
    CHECK(assembler->push_chunk(chunks[1]) == OnlineChunkStatus::duplicate_ignored);

    auto snapshot_before = std::make_unique<OnlineSnapshotStreamAssembler>(*assembler);
    // Reject mismatched generation atomically (memcmp == 0).
    OnlineSnapshotChunkPayload wrong_gen = chunks[0];
    wrong_gen.generation = 2u;
    CHECK(assembler->push_chunk(wrong_gen) == OnlineChunkStatus::generation_mismatch);
    CHECK(std::memcmp(assembler.get(), snapshot_before.get(), sizeof(*assembler)) == 0);

    // Reject corrupted chunk CRC atomically (memcmp == 0).
    OnlineSnapshotChunkPayload bad_crc = chunks[0];
    bad_crc.data[10] ^= 0x80u;
    CHECK(assembler->push_chunk(bad_crc) == OnlineChunkStatus::crc_mismatch);
    CHECK(std::memcmp(assembler.get(), snapshot_before.get(), sizeof(*assembler)) == 0);

    // Reject corrupted full_snapshot_crc32 on final chunk atomically.
    auto full_crc_test = std::make_unique<OnlineSnapshotStreamAssembler>();
    OnlineSnapshotChunkPayload bad_full_0 = chunks[0];
    OnlineSnapshotChunkPayload bad_full_1 = chunks[1];
    OnlineSnapshotChunkPayload bad_full_2 = chunks[2];
    OnlineSnapshotChunkPayload bad_full_3 = chunks[3];
    bad_full_0.full_snapshot_crc32 ^= 0x1u;
    bad_full_1.full_snapshot_crc32 ^= 0x1u;
    bad_full_2.full_snapshot_crc32 ^= 0x1u;
    bad_full_3.full_snapshot_crc32 ^= 0x1u;
    CHECK(full_crc_test->push_chunk(bad_full_0) == OnlineChunkStatus::accepted);
    CHECK(full_crc_test->push_chunk(bad_full_1) == OnlineChunkStatus::accepted);
    CHECK(full_crc_test->push_chunk(bad_full_2) == OnlineChunkStatus::accepted);
    CHECK(full_crc_test->push_chunk(bad_full_3) == OnlineChunkStatus::crc_mismatch);
    CHECK(!full_crc_test->complete());
    CHECK(full_crc_test->received_chunks_count() == 3u);

    // Complete out-of-order assembly cleanly.
    CHECK(assembler->push_chunk(chunks[0]) == OnlineChunkStatus::accepted);
    CHECK(assembler->push_chunk(chunks[2]) == OnlineChunkStatus::completed);
    CHECK(assembler->complete());
    CHECK(assembler->total_snapshot_bytes() == blob.size());
    CHECK(assembler->assembled_data() != nullptr);
    CHECK(std::memcmp(assembler->assembled_data(), blob.data(), blob.size()) == 0);
}

void test_soak_10000_frames_2p_and_4p_with_late_join_spectator() {
    // Part A: 10,000-frame 2-player soak under lossy/jittered/reordered SimulatedNetLink (allocs == 0).
    {
        auto s0 = std::make_unique<OnlineLockstepSession>();
        auto s1 = std::make_unique<OnlineLockstepSession>();
        auto link = std::make_unique<SimulatedNetLink>(SimulatedLinkConfig{65u, 22u, 18u, 12u, 25u, 0x10000001ULL});
        CHECK(s0->initialize(OnlineLockstepConfig{0xA001ULL, OnlineSeat::host, 0x03u, 8u, 2u, 50u, 180u, true}));
        CHECK(s1->initialize(OnlineLockstepConfig{0xA001ULL, OnlineSeat::guest, 0x03u, 8u, 2u, 50u, 180u, true}));

        MockSimState sim0{};
        MockSimState sim1{};
        OnlineWireFrame pkt{};
        OnlineConfirmedFrameInputs stepped{};
        const std::uint32_t target_frames = 10000u;
        std::uint32_t sent_frames = 2u;

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;

        for (int tick = 0; tick < 30000 && (s0->confirmed_frame() < target_frames || s1->confirmed_frame() < target_frames); ++tick) {
            if (sent_frames < target_frames &&
                s0->next_local_input_frame() < s0->confirmed_frame() + 32u &&
                s1->next_local_input_frame() < s1->confirmed_frame() + 32u) {
                (void)s0->submit_local_input(deterministic_input(0u, sent_frames));
                (void)s1->submit_local_input(deterministic_input(1u, sent_frames));
                ++sent_frames;
            } else if ((tick % 2) == 0) {
                if (!s0->emit_recovery_for_lagging_peers()) {
                    (void)s0->emit_redundant_keepalive();
                }
                if (!s1->emit_recovery_for_lagging_peers()) {
                    (void)s1->emit_redundant_keepalive();
                }
            }

            while (s0->pop_outgoing(pkt)) { (void)link->send(0u, 1u, pkt); }
            while (s1->pop_outgoing(pkt)) { (void)link->send(1u, 0u, pkt); }

            link->advance_ms(16u);
            while (link->poll_ready(0u, pkt)) {
                (void)s0->receive_wire_bytes(pkt.bytes.data(), pkt.size);
            }
            while (link->poll_ready(1u, pkt)) {
                (void)s1->receive_wire_bytes(pkt.bytes.data(), pkt.size);
            }

            while (s0->confirmed_frame() < target_frames && s0->try_step_lockstep(stepped)) {
                sim0.step(stepped);
                if (stepped.frame % 50u == 0u) {
                    (void)s0->record_local_checksum(stepped.frame, sim0.checksum64(), true);
                }
            }
            while (s1->confirmed_frame() < target_frames && s1->try_step_lockstep(stepped)) {
                sim1.step(stepped);
                if (stepped.frame % 50u == 0u) {
                    (void)s1->record_local_checksum(stepped.frame, sim1.checksum64(), true);
                }
            }
        }

        g_track_thread_heap_allocs = false;
        const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

        CHECK(allocs == 0u);
        CHECK(s0->confirmed_frame() == target_frames);
        CHECK(s1->confirmed_frame() == target_frames);
        CHECK(sim0.checksum64() == sim1.checksum64());
        CHECK(s0->input_digest32() == s1->input_digest32());
        CHECK(!s0->desync_report().detected);
        CHECK(!s1->desync_report().detected);
        CHECK(link->stats().dropped > 0u);
        CHECK(link->stats().reordered_deliveries > 0u);
    }

    // Part B: 10,000-frame 4-player co-op + mid-match multi-chunk late-join spectator soak (allocs == 0).
    {
        std::array<std::unique_ptr<OnlineLockstepSession>, 5> nodes{};
        std::array<MockSimState, 5> sims{};
        const std::array<OnlineSeat, 5> seats{
            OnlineSeat::host, OnlineSeat::guest, OnlineSeat::coop_p3, OnlineSeat::coop_p4, OnlineSeat::spectator};
        for (std::size_t i = 0u; i < 5u; ++i) {
            nodes[i] = std::make_unique<OnlineLockstepSession>();
            CHECK(nodes[i]->initialize(OnlineLockstepConfig{
                0xB004ULL, seats[i], 0x0Fu, 8u, 2u, 50u, 180u, true}));
        }

        auto link = std::make_unique<SimulatedNetLink>(SimulatedLinkConfig{60u, 18u, 15u, 10u, 25u, 0x44440001ULL});
        auto spec_blob = std::make_unique<std::array<std::uint8_t, 1024>>();
        spec_blob->fill(0u);
        OnlineWireFrame pkt{};
        OnlineConfirmedFrameInputs stepped{};

        const std::uint32_t join_frame = 5000u;
        const std::uint32_t target_frames = 10000u;
        std::uint32_t sent_frames = 2u;
        bool spectator_joined = false;
        bool spectator_loaded = false;

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;

        // Phase 1: 4 active players advance to frame 5000.
        for (int tick = 0; tick < 20000; ++tick) {
            bool players_at_join = true;
            std::uint32_t min_confirmed = target_frames;
            for (std::uint8_t i = 0u; i < 4u; ++i) {
                if (nodes[i]->confirmed_frame() < join_frame) {
                    players_at_join = false;
                }
                if (nodes[i]->confirmed_frame() < min_confirmed) {
                    min_confirmed = nodes[i]->confirmed_frame();
                }
            }
            if (players_at_join) {
                break;
            }

            if (sent_frames < join_frame) {
                bool can_send = true;
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if (nodes[i]->next_local_input_frame() >= min_confirmed + 24u) {
                        can_send = false;
                        break;
                    }
                }
                if (can_send) {
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        (void)nodes[i]->submit_local_input(deterministic_input(i, sent_frames));
                    }
                    ++sent_frames;
                } else if ((tick % 2) == 0) {
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        if (!nodes[i]->emit_recovery_for_lagging_peers()) {
                            (void)nodes[i]->emit_redundant_keepalive();
                        }
                    }
                }
            } else if ((tick % 2) == 0) {
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if (!nodes[i]->emit_recovery_for_lagging_peers()) {
                        (void)nodes[i]->emit_redundant_keepalive();
                    }
                }
            }

            for (std::uint8_t i = 0u; i < 4u; ++i) {
                while (nodes[i]->pop_outgoing(pkt)) {
                    link->broadcast(i, 0x0Fu, pkt);
                }
            }
            link->advance_ms(16u);
            for (std::uint8_t dst = 0u; dst < 4u; ++dst) {
                while (link->poll_ready(dst, pkt)) {
                    (void)nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
                }
            }
            for (std::uint8_t i = 0u; i < 4u; ++i) {
                while (nodes[i]->confirmed_frame() < join_frame && nodes[i]->try_step_lockstep(stepped)) {
                    sims[i].step(stepped);
                    if (stepped.frame % 50u == 0u) {
                        (void)nodes[i]->record_local_checksum(stepped.frame, sims[i].checksum64(), true);
                    }
                }
            }
        }

        // Phase 2: Spectator late-joins at frame 5000 via out-of-order 4-chunk stream over lossy link.
        std::array<std::uint8_t, kOnlineMaxReconnectStateBytes> sim_snap{};
        std::uint32_t sim_snap_size = 0u;
        sims[0].serialize(sim_snap, sim_snap_size);
        std::memcpy(spec_blob->data(), sim_snap.data(), sim_snap_size);
        const std::uint64_t join_cs = sims[0].checksum64();
        const std::uint16_t chunk_total = OnlineLockstepSession::snapshot_chunk_count(static_cast<std::uint32_t>(spec_blob->size()));
        const std::array<std::uint16_t, 4> ooo_order{3u, 1u, 2u, 0u};

        for (int retry_round = 0; retry_round < 20 && !spectator_joined; ++retry_round) {
            if (retry_round == 0 || (retry_round % 3) == 0) {
                for (std::uint16_t idx = 0u; idx < chunk_total; ++idx) {
                    if (nodes[0]->build_snapshot_chunk_packet(
                            OnlineSeat::spectator,
                            1u,
                            join_frame,
                            spec_blob->data(),
                            static_cast<std::uint32_t>(spec_blob->size()),
                            join_cs,
                            ooo_order[idx],
                            pkt)) {
                        (void)link->send(0u, 4u, pkt);
                    }
                }
            }
            for (int t = 0; t < 12; ++t) {
                link->advance_ms(16u);
                while (link->poll_ready(4u, pkt)) {
                    (void)nodes[4]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
                }
                if (nodes[4]->has_completed_streamed_snapshot()) {
                    spectator_joined = true;
                    break;
                }
            }
        }

        if (spectator_joined) {
            const auto& asm_ref = nodes[4]->snapshot_assembler();
            spectator_loaded = sims[4].deserialize(asm_ref.assembled_data(), 36u) &&
                               (sims[4].checksum64() == join_cs);
        }

        // Phase 3: All 4 active players + late-join spectator converge seamlessly from 5000 to 10000
        // without resetting the active players.
        sent_frames = join_frame;

        for (int tick = 0; tick < 20000; ++tick) {
            bool all_done = true;
            std::uint32_t min_confirmed = target_frames;
            for (std::size_t i = 0u; i < 5u; ++i) {
                if (nodes[i]->confirmed_frame() < target_frames) {
                    all_done = false;
                }
                if (nodes[i]->confirmed_frame() < min_confirmed) {
                    min_confirmed = nodes[i]->confirmed_frame();
                }
            }
            if (all_done) {
                break;
            }

            if (sent_frames < target_frames) {
                bool can_send = true;
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if (nodes[i]->next_local_input_frame() >= min_confirmed + 24u) {
                        can_send = false;
                        break;
                    }
                }
                if (can_send) {
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        (void)nodes[i]->submit_local_input(deterministic_input(i, sent_frames));
                    }
                    ++sent_frames;
                } else if ((tick % 2) == 0) {
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        if (!nodes[i]->emit_recovery_for_lagging_peers()) {
                            (void)nodes[i]->emit_redundant_keepalive();
                        }
                    }
                }
            } else if ((tick % 2) == 0) {
                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if (!nodes[i]->emit_recovery_for_lagging_peers()) {
                        (void)nodes[i]->emit_redundant_keepalive();
                    }
                }
            }

            for (std::uint8_t i = 0u; i < 4u; ++i) {
                while (nodes[i]->pop_outgoing(pkt)) {
                    link->broadcast(i, 0x1Fu, pkt);
                }
            }
            link->advance_ms(16u);
            for (std::uint8_t dst = 0u; dst < 5u; ++dst) {
                while (link->poll_ready(dst, pkt)) {
                    (void)nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
                }
            }
            for (std::size_t i = 0u; i < 5u; ++i) {
                while (nodes[i]->confirmed_frame() < target_frames && nodes[i]->try_step_lockstep(stepped)) {
                    sims[i].step(stepped);
                    if (stepped.frame % 50u == 0u && i < 4u) {
                        (void)nodes[i]->record_local_checksum(stepped.frame, sims[i].checksum64(), true);
                    }
                }
            }
        }

        g_track_thread_heap_allocs = false;
        const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

        CHECK(allocs == 0u);
        CHECK(spectator_joined);
        CHECK(spectator_loaded);
        const std::uint64_t final_cs = sims[0].checksum64();
        for (std::size_t i = 0u; i < 5u; ++i) {
            CHECK(nodes[i]->confirmed_frame() == target_frames);
            CHECK(sims[i].checksum64() == final_cs);
            CHECK(!nodes[i]->desync_report().detected);
        }
    }
}

void test_host_migration_and_soak() {
    // 1. Room-level deterministic host migration (spectators never promoted).
    {
        auto dir = std::make_unique<OnlineRoomDirectory>(0x3333ULL, std::uint16_t{0x1A2Bu});
        OnlineRoomConfig cfg{};
        cfg.participant_cap = 4u;
        cfg.spectator_cap = 1u;
        OnlineRoomState room{};
        CHECK(dir->create_invited_room(cfg, 10u, "Host", room) == OnlineRoomRejectReason::none);

        OnlineSeat assigned = OnlineSeat::unassigned;
        CHECK(dir->join_room_by_code(
                  room.invite_code.text.data(), 40u, "Spec", OnlineSeat::spectator,
                  OnlineMatchMode::classic_original, 0u, assigned, room) == OnlineRoomRejectReason::none);
        CHECK(dir->join_room_by_code(
                  room.invite_code.text.data(), 30u, "P3", OnlineSeat::coop_p3,
                  OnlineMatchMode::classic_original, 0u, assigned, room) == OnlineRoomRejectReason::none);
        CHECK(dir->join_room_by_code(
                  room.invite_code.text.data(), 20u, "Guest", OnlineSeat::guest,
                  OnlineMatchMode::classic_original, 0u, assigned, room) == OnlineRoomRejectReason::none);

        // Host (10) leaves -> lowest active non-spectator seat (guest = 20) becomes host!
        CHECK(dir->leave_room(room.session_id, 10u));
        const OnlineRoomState* updated = dir->lookup_room_by_session(room.session_id);
        CHECK(updated != nullptr && updated->host_uid == 20u);

        // Guest (20) leaves -> coop_p3 (30) becomes host (NOT spectator 40).
        CHECK(dir->leave_room(room.session_id, 20u));
        updated = dir->lookup_room_by_session(room.session_id);
        CHECK(updated != nullptr && updated->host_uid == 30u);

        // Last active player leaves -> room closes rather than promoting spectator.
        CHECK(dir->leave_room(room.session_id, 30u));
        CHECK(dir->lookup_room_by_session(room.session_id) == nullptr);
    }

    // 2. Atomic decode rejection of malformed host migration payloads.
    {
        OnlineHostMigrationPayload hm_sentinel{};
        std::memset(&hm_sentinel, 0x3C, sizeof(hm_sentinel));
        OnlineHostMigrationPayload hm_target = hm_sentinel;
        std::array<std::uint8_t, 32> raw{};
        std::uint16_t raw_size = 0u;
        OnlineHostMigrationPayload valid_hm{};
        valid_hm.old_host_seat = OnlineSeat::host;
        valid_hm.new_host_seat = OnlineSeat::guest;
        valid_hm.active_seat_mask = 0x0Fu;
        valid_hm.reason = OnlineDisconnectReason::clean_leave;
        valid_hm.migration_epoch = 1u;
        CHECK(encode_host_migration_payload(valid_hm, raw.data(), raw.size(), raw_size));
        raw[1] = static_cast<std::uint8_t>(OnlineSeat::spectator); // invalid: spectator as host
        CHECK(!decode_host_migration_payload(raw.data(), raw_size, hm_target));
        CHECK(std::memcmp(&hm_target, &hm_sentinel, sizeof(hm_target)) == 0);
    }

    // 3. Multi-participant lockstep soak with two consecutive host migrations (clean drop + grace timeout).
    {
        std::array<std::unique_ptr<OnlineLockstepSession>, 5> nodes{};
        std::array<MockSimState, 5> sims{};
        const std::array<OnlineSeat, 5> seats{
            OnlineSeat::host, OnlineSeat::guest, OnlineSeat::coop_p3, OnlineSeat::coop_p4, OnlineSeat::spectator};
        for (std::size_t i = 0u; i < 5u; ++i) {
            nodes[i] = std::make_unique<OnlineLockstepSession>();
            CHECK(nodes[i]->initialize(OnlineLockstepConfig{
                0xD00DULL, seats[i], 0x0Fu, 6u, 1u, 20u, 30u, true}));
        }

        auto link = std::make_unique<SimulatedNetLink>(SimulatedLinkConfig{50u, 15u, 15u, 10u, 20u, 0xBEEF2026ULL});
        OnlineWireFrame pkt{};
        OnlineConfirmedFrameInputs stepped{};

        auto pump_range = [&](std::uint32_t from_frame, std::uint32_t to_frame, std::uint8_t active_node_mask) {
            std::uint32_t sent = from_frame;
            for (int tick = 0; tick < 3000; ++tick) {
                bool done = true;
                std::uint32_t min_conf = to_frame;
                for (std::uint8_t i = 0u; i < 5u; ++i) {
                    if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                        continue;
                    }
                    if (nodes[i]->confirmed_frame() < to_frame) {
                        done = false;
                    }
                    if (nodes[i]->confirmed_frame() < min_conf) {
                        min_conf = nodes[i]->confirmed_frame();
                    }
                }
                if (done) {
                    break;
                }
                if (sent < to_frame) {
                    bool can_send = true;
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) != 0u &&
                            nodes[i]->next_local_input_frame() >= min_conf + 24u) {
                            can_send = false;
                            break;
                        }
                    }
                    if (can_send) {
                        for (std::uint8_t i = 0u; i < 4u; ++i) {
                            if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
                                CHECK(nodes[i]->submit_local_input(deterministic_input(i, sent)));
                            }
                        }
                        ++sent;
                    } else if ((tick % 2) == 0) {
                        for (std::uint8_t i = 0u; i < 4u; ++i) {
                            if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) != 0u &&
                                !nodes[i]->emit_recovery_for_lagging_peers()) {
                                (void)nodes[i]->emit_redundant_keepalive();
                            }
                        }
                    }
                } else if ((tick % 2) == 0) {
                    for (std::uint8_t i = 0u; i < 4u; ++i) {
                        if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) != 0u &&
                            !nodes[i]->emit_recovery_for_lagging_peers()) {
                            (void)nodes[i]->emit_redundant_keepalive();
                        }
                    }
                }

                for (std::uint8_t i = 0u; i < 4u; ++i) {
                    if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                        continue;
                    }
                    while (nodes[i]->pop_outgoing(pkt)) {
                        link->broadcast(i, active_node_mask, pkt);
                    }
                }
                link->advance_ms(16u);
                for (std::uint8_t dst = 0u; dst < 5u; ++dst) {
                    if ((active_node_mask & static_cast<std::uint8_t>(1u << dst)) == 0u) {
                        continue;
                    }
                    while (link->poll_ready(dst, pkt)) {
                        CHECK(nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
                    }
                }
                for (std::uint8_t i = 0u; i < 5u; ++i) {
                    if ((active_node_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
                        continue;
                    }
                    while (nodes[i]->confirmed_frame() < to_frame && nodes[i]->try_step_lockstep(stepped)) {
                        sims[i].step(stepped);
                        if (stepped.frame % 20u == 0u && i < 4u) {
                            CHECK(nodes[i]->record_local_checksum(stepped.frame, sims[i].checksum64(), true));
                        }
                    }
                }
            }
        };

        g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
        g_track_thread_heap_allocs = true;

        // Run frames 0..150 with all 4 players + spectator.
        pump_range(1u, 150u, 0x1Fu);

        // Host (node 0) cleanly drops -> node 1 (guest) elected and broadcasts OnlineHostMigrationPayload.
        CHECK(nodes[0]->initiate_disconnect(OnlineSeat::host, OnlineDisconnectReason::clean_leave, false, 0u));
        while (nodes[0]->pop_outgoing(pkt)) {
            for (std::uint8_t dst = 1u; dst < 5u; ++dst) {
                (void)nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
            }
        }
        CHECK(nodes[1]->elect_fallback_host() == OnlineSeat::guest);
        OnlineHostMigrationPayload hm1{};
        CHECK(nodes[1]->trigger_host_migration(OnlineDisconnectReason::clean_leave, &hm1));
        CHECK(hm1.new_host_seat == OnlineSeat::guest);
        CHECK(hm1.migration_epoch == 1u);
        while (nodes[1]->pop_outgoing(pkt)) {
            for (std::uint8_t dst = 2u; dst < 5u; ++dst) {
                (void)nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
            }
        }
        for (std::size_t i = 1u; i < 5u; ++i) {
            CHECK(nodes[i]->authority_seat() == OnlineSeat::guest);
            CHECK(nodes[i]->migration_epoch() == 1u);
        }

        // Continue frames 150..300 under new host (guest).
        pump_range(150u, 300u, 0x1Eu);

        // Guest (node 1) disconnects with grace=30 and expires -> coop_p3 auto-promoted!
        CHECK(nodes[1]->initiate_disconnect(OnlineSeat::guest, OnlineDisconnectReason::timeout, true, 0x9999u));
        while (nodes[1]->pop_outgoing(pkt)) {
            for (std::uint8_t dst = 2u; dst < 5u; ++dst) {
                (void)nodes[dst]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
            }
        }
        for (std::size_t i = 2u; i < 5u; ++i) {
            nodes[i]->advance_grace_tick(31u);
            CHECK(nodes[i]->authority_seat() == OnlineSeat::coop_p3);
            CHECK(nodes[i]->migration_epoch() == 2u);
        }
        while (nodes[2]->pop_outgoing(pkt)) {
            (void)nodes[3]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
            (void)nodes[4]->receive_wire_bytes(pkt.bytes.data(), pkt.size);
        }

        // Continue frames 300..450 with coop_p3, coop_p4, and spectator.
        pump_range(300u, 450u, 0x1Cu);

        g_track_thread_heap_allocs = false;
        const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

        CHECK(allocs == 0u);
        const std::uint64_t final_cs = sims[2].checksum64();
        for (std::size_t i = 2u; i < 5u; ++i) {
            CHECK(nodes[i]->confirmed_frame() == 450u);
            CHECK(sims[i].checksum64() == final_cs);
            CHECK(!nodes[i]->desync_report().detected);
        }
    }
}

void test_online_matchmaking_directory_and_zero_alloc_tick() {
    auto dir = std::make_unique<OnlineMatchmakingDirectory>(0x7788ULL);
    std::uint64_t tid = 0u;

    // Reject invited ticket in random queue (invite vs random separation) + malformed tickets atomically.
    OnlineMatchmakingDirTicket bad{};
    bad.player_uid = 1u;
    bad.queue_kind = OnlineQueueKind::invited_private;
    CHECK(dir->enqueue_random_ticket(bad, 0u, tid) == OnlineRoomRejectReason::invalid_config);
    CHECK(dir->queue_size() == 0u);

    bad.queue_kind = OnlineQueueKind::random_matchmaking;
    bad.stage_id = 35u;
    CHECK(dir->enqueue_random_ticket(bad, 0u, tid) == OnlineRoomRejectReason::invalid_config);
    bad.stage_id = 1u;
    bad.reported_latency_ms = 200u;
    bad.max_latency_ms = 100u;
    CHECK(dir->enqueue_random_ticket(bad, 0u, tid) == OnlineRoomRejectReason::invalid_config);
    CHECK(dir->queue_size() == 0u);

    // Classic Original vs Rebirth FX strict isolation + progressive skill widening.
    OnlineMatchmakingDirTicket t_classic_a{};
    t_classic_a.player_uid = 101u;
    t_classic_a.mode = OnlineMatchMode::classic_original;
    t_classic_a.participant_cap = 2u;
    t_classic_a.stage_id = 12u;
    t_classic_a.max_latency_ms = 120u;
    t_classic_a.reported_latency_ms = 35u;
    t_classic_a.skill_rating = 1000u;
    t_classic_a.initial_skill_band = 100u;
    t_classic_a.max_skill_band = 500u;
    t_classic_a.widen_per_tick = 10u;
    t_classic_a.ruleset_crc32 = 0x5555u;

    OnlineMatchmakingDirTicket t_rebirth_same_skill = t_classic_a;
    t_rebirth_same_skill.player_uid = 102u;
    t_rebirth_same_skill.mode = OnlineMatchMode::rebirth_fx;

    OnlineMatchmakingDirTicket t_classic_b = t_classic_a;
    t_classic_b.player_uid = 103u;
    t_classic_b.skill_rating = 1350u; // diff = 350 > initial_band (100), widens after 25 ticks!

    CHECK(dir->enqueue_random_ticket(t_classic_a, 0u, tid) == OnlineRoomRejectReason::none);
    CHECK(dir->enqueue_random_ticket(t_classic_a, 0u, tid) == OnlineRoomRejectReason::duplicate_player);
    CHECK(dir->enqueue_random_ticket(t_rebirth_same_skill, 0u, tid) == OnlineRoomRejectReason::none);
    CHECK(dir->enqueue_random_ticket(t_classic_b, 0u, tid) == OnlineRoomRejectReason::none);

    OnlineRoomState matched{};
    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    // At tick 0..24: classic_a & rebirth NEVER cross-match, and skill diff 350 > band (100..340).
    for (std::uint64_t tick = 0u; tick < 25u; ++tick) {
        CHECK(!dir->tick_matchmaker(tick, matched));
    }
    // At tick 25: band = 100 + 25*10 = 350 -> classic_a matches classic_b!
    CHECK(dir->tick_matchmaker(25u, matched));
    CHECK(matched.config.mode == OnlineMatchMode::classic_original);
    CHECK(matched.participant_count == 2u);
    CHECK(matched.participants[0].player_uid == 101u);
    CHECK(matched.participants[1].player_uid == 103u);
    CHECK(dir->queue_size() == 1u); // t_rebirth_same_skill remains isolated in queue!

    // Fill remaining 63 slots -> 64th succeeds, 65th atomically returns queue_full with 0 allocs.
    for (std::uint64_t u = 200u; u < 263u; ++u) {
        OnlineMatchmakingDirTicket fill = t_rebirth_same_skill;
        fill.player_uid = u;
        fill.mode = OnlineMatchMode::rebirth_fx;
        fill.participant_cap = 4u;
        fill.ruleset_crc32 = static_cast<std::uint32_t>(u); // prevent matching
        CHECK(dir->enqueue_random_ticket(fill, 30u, tid) == OnlineRoomRejectReason::none);
    }
    CHECK(dir->queue_size() == kOnlineMaxMatchmakingTickets);
    OnlineMatchmakingDirTicket overflow = t_rebirth_same_skill;
    overflow.player_uid = 9999u;
    CHECK(dir->enqueue_random_ticket(overflow, 30u, tid) == OnlineRoomRejectReason::queue_full);

    g_track_thread_heap_allocs = false;
    CHECK(g_tracked_heap_allocs.load(std::memory_order_relaxed) == 0u);
}

void test_net_telemetry_and_deterministic_json() {
    auto s0 = std::make_unique<OnlineLockstepSession>();
    auto s1 = std::make_unique<OnlineLockstepSession>();
    CHECK(s0->initialize(OnlineLockstepConfig{0x5150ULL, OnlineSeat::host, 0x03u, 4u, 1u, 10u, 180u, true}));
    CHECK(s1->initialize(OnlineLockstepConfig{0x5150ULL, OnlineSeat::guest, 0x03u, 4u, 1u, 10u, 180u, true}));

    // RTT EMA & adaptive input-delay recommendations.
    s0->record_rtt_sample_ms(64u);
    CHECK(s0->telemetry().rtt_ema_ms == 64u);
    CHECK(s0->telemetry().recommended_input_delay_frames == 2u);
    s0->record_rtt_sample_ms(128u);
    CHECK(s0->telemetry().rtt_ema_ms == 72u); // (64*7 + 128 + 4) / 8 = 72
    CHECK(s0->telemetry().recommended_input_delay_frames == 3u);

    // Simulate 1 dropped packet out of 4 sent from s1 -> s0.
    OnlineWireFrame pkt{};
    for (std::uint32_t f = 1u; f <= 4u; ++f) {
        CHECK(s1->submit_local_input(deterministic_input(1u, f)));
        CHECK(s1->pop_outgoing(pkt));
        if (f != 2u) { // drop seq 2
            CHECK(s0->receive_wire_bytes(pkt.bytes.data(), pkt.size) == OnlineWireStatus::ok);
        }
    }
    const OnlineSessionTelemetry tel = s0->telemetry();
    CHECK(tel.packets_received == 3u);
    CHECK(tel.packets_lost_estimated == 1u);
    CHECK(tel.loss_bps == 2500u); // 1 / 4 = 25.00%

    std::array<char, 768> json_buf{};
    std::size_t json_len = 0u;
    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;
    CHECK(export_online_session_json(*s0, json_buf.data(), json_buf.size(), json_len));
    g_track_thread_heap_allocs = false;
    CHECK(g_tracked_heap_allocs.load(std::memory_order_relaxed) == 0u);
    CHECK(json_len > 0u);

    const std::string json_str = export_online_session_json(*s0);
    CHECK(json_str == std::string(json_buf.data(), json_len));
    CHECK(json_str.find("\"session_id\":20816") != std::string::npos);
    CHECK(json_str.find("\"authority_seat\":\"host\"") != std::string::npos);
    CHECK(json_str.find("\"rtt_ema_ms\":72") != std::string::npos);
    CHECK(json_str.find("\"loss_bps\":2500") != std::string::npos);
    CHECK(json_str.find("\"recommended_input_delay_frames\":3") != std::string::npos);
}

void test_rollback_prediction_and_simulated_link_convergence() {
    auto rb = std::make_unique<OnlineRollbackInputWindow>();
    auto link = std::make_unique<SimulatedNetLink>(SimulatedLinkConfig{100u, 30u, 15u, 10u, 25u, 0x20261206ULL});
    auto transcript = std::make_unique<OnlineNetTranscriptRecorder>();

    CHECK(rb->initialize(0x03u, 16u));
    transcript->reset(0x4242ULL, 0x03u, 0u);

    auto guest_pattern = [](std::uint32_t f) noexcept -> OnlineInputButtons {
        // Hold steady inputs in 4-frame bursts, then change -> triggers both prediction hits AND mispredictions!
        const std::uint32_t bucket = f / 4u;
        return OnlineInputButtons{
            static_cast<std::uint8_t>((bucket * 3u + 1u) & 0x0Fu),
            static_cast<std::uint8_t>((f % 4u == 0u) ? 0x10u : 0x00u)
        };
    };

    const std::uint32_t target_frames = 120u;
    MockSimState sim_host{};
    MockSimState ref_sim{};
    for (std::uint32_t f = 0u; f < target_frames; ++f) {
        OnlineConfirmedFrameInputs ref_in{};
        ref_in.frame = f;
        ref_in.active_seat_mask = 0x03u;
        ref_in.inputs[0] = deterministic_input(0u, f);
        ref_in.inputs[1] = guest_pattern(f);
        ref_sim.step(ref_in);
    }

    std::uint32_t guest_sent = 0u;
    std::uint32_t guest_seq = 1u;
    OnlineWireFrame pkt{};
    OnlineDecodedPacket dec{};
    OnlineRedundantInputPayload rpl{};
    std::array<std::uint8_t, 32> rpl_buf{};
    std::uint16_t rpl_size = 0u;
    std::array<std::uint8_t, kOnlineMaxReconnectStateBytes> snap_buf{};
    std::uint32_t snap_size = 0u;

    auto send_guest_window = [&](std::uint32_t latest) {
        OnlineRedundantInputPayload tx{};
        tx.latest_frame = latest;
        tx.ack_confirmed_frame = rb->confirmed_frame();
        tx.sender_seat = OnlineSeat::guest;
        const std::uint8_t cnt = static_cast<std::uint8_t>(std::min<std::uint32_t>(kOnlineMaxRedundantWindow, latest + 1u));
        tx.sample_count = cnt;
        for (std::uint8_t i = 0u; i < cnt; ++i) {
            tx.samples[i] = guest_pattern(latest - i);
        }
        if (encode_redundant_input_payload(tx, rpl_buf.data(), rpl_buf.size(), rpl_size) &&
            encode_wire_packet(
                OnlinePacketType::redundant_input, 0u, OnlineSeat::guest, 0x4242ULL, guest_seq++,
                rpl_buf.data(), rpl_size, pkt)) {
            (void)link->send(1u, 0u, pkt);
        }
    };

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;

    for (int tick = 0; tick < 2000 && rb->confirmed_frame() < target_frames; ++tick) {
        // Speculatively execute local host up to 12 frames ahead of confirmed_frame.
        if (rb->speculative_frame() < target_frames &&
            rb->speculative_frame() < rb->confirmed_frame() + 12u) {
            const std::uint32_t f = rb->speculative_frame();
            sim_host.serialize(snap_buf, snap_size);
            (void)rb->record_pre_frame_state(f, snap_buf.data(), static_cast<std::uint32_t>(snap_size), sim_host.checksum64());

            OnlineConfirmedFrameInputs spec_in{};
            std::uint8_t pred_mask = 0u;
            if (rb->stage_speculative_frame(f, OnlineSeat::host, deterministic_input(0u, f), spec_in, pred_mask)) {
                sim_host.step(spec_in);
                (void)transcript->record_frame(OnlineTranscriptFrameRecord{
                    f, 0x03u, pred_mask, 0u, 0u, spec_in.inputs, sim_host.checksum64()});
            }
        }

        // Guest sends redundant inputs over lossy/reordered SimulatedNetLink.
        if (guest_sent < target_frames && guest_sent < rb->confirmed_frame() + 14u) {
            send_guest_window(guest_sent);
            ++guest_sent;
        } else if ((tick % 2) == 0 && guest_sent > 0u) {
            const std::uint32_t recover_top = std::min<std::uint32_t>(
                guest_sent - 1u,
                rb->confirmed_frame() + kOnlineMaxRedundantWindow - 1u);
            send_guest_window(recover_top);
        }

        link->advance_ms(16u);
        while (link->poll_ready(0u, pkt)) {
            if (decode_wire_packet(pkt.bytes.data(), pkt.size, dec) == OnlineWireStatus::ok &&
                dec.header.type == OnlinePacketType::redundant_input &&
                decode_redundant_input_payload(dec.payload.data(), dec.header.payload_size, rpl)) {
                for (std::uint8_t i = 0u; i < rpl.sample_count; ++i) {
                    const std::uint32_t rf = rpl.latest_frame - i;
                    (void)rb->confirm_authoritative_input(rf, OnlineSeat::guest, rpl.samples[i]);
                }
            }
        }

        // If any remote packet contradicted prediction, roll back & re-simulate spec_target!
        if (rb->needs_rollback()) {
            const std::uint32_t target_spec = rb->speculative_frame();
            std::uint32_t restore_frame = 0u;
            const std::uint8_t* restore_ptr = nullptr;
            std::uint32_t restore_size = 0u;
            std::uint64_t restore_cs = 0u;
            if (rb->rollback_to_confirmed_frame(restore_frame, restore_ptr, restore_size, restore_cs)) {
                (void)sim_host.deserialize(restore_ptr, restore_size);
                for (std::uint32_t rf = restore_frame; rf < target_spec; ++rf) {
                    sim_host.serialize(snap_buf, snap_size);
                    (void)rb->record_pre_frame_state(rf, snap_buf.data(), static_cast<std::uint32_t>(snap_size), sim_host.checksum64());

                    OnlineConfirmedFrameInputs re_in{};
                    std::uint8_t pred_mask = 0u;
                    if (rb->stage_speculative_frame(rf, OnlineSeat::host, deterministic_input(0u, rf), re_in, pred_mask)) {
                        sim_host.step(re_in);
                        (void)transcript->record_frame(OnlineTranscriptFrameRecord{
                            rf, 0x03u, pred_mask, (rf == restore_frame) ? 1u : 0u, 0u, re_in.inputs, sim_host.checksum64()});
                    }
                }
            }
        }
    }

    g_track_thread_heap_allocs = false;
    const std::size_t allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);

    CHECK(allocs == 0u);
    CHECK(rb->confirmed_frame() == target_frames);
    CHECK(rb->mispredict_rollback_count() > 0u);
    CHECK(rb->prediction_hit_count() > 0u);
    CHECK(rb->max_rollback_depth() >= 1u && rb->max_rollback_depth() <= 16u);
    CHECK(sim_host.checksum64() == ref_sim.checksum64());
    CHECK(transcript->record_count() > 0u);
}

void test_matchmaking_directory_json_and_cmjnlog1_transcript() {
    // 1. Matchmaking directory fixed-buffer JSON export (allocs == 0, escaping, skill widening).
    auto mm = std::make_unique<OnlineMatchmakingDirectory>(0x9988ULL);
    OnlineMatchmakingDirTicket t{};
    t.player_uid = 401u;
    t.mode = OnlineMatchMode::classic_original;
    t.participant_cap = 2u;
    t.stage_id = 7u;
    t.max_latency_ms = 110u;
    t.reported_latency_ms = 28u;
    t.skill_rating = 1420u;
    t.initial_skill_band = 100u;
    t.max_skill_band = 500u;
    t.widen_per_tick = 15u;
    t.ruleset_crc32 = 0xCAFEu;
    t.player_tag = make_fixed_tag("Tsubasa\"10\\");
    std::uint64_t tid = 0u;
    CHECK(mm->enqueue_random_ticket(t, 10u, tid) == OnlineRoomRejectReason::none);

    std::array<char, 2048> json_buf{};
    std::size_t json_len = 0u;
    std::array<char, 16> tiny_buf{};
    std::size_t tiny_len = 99u;
    CHECK(!export_matchmaking_directory_json(*mm, 20u, tiny_buf.data(), tiny_buf.size(), tiny_len));
    CHECK(tiny_len == 0u && tiny_buf[0] == '\0');

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;
    CHECK(export_matchmaking_directory_json(*mm, 20u, json_buf.data(), json_buf.size(), json_len));
    g_track_thread_heap_allocs = false;
    CHECK(g_tracked_heap_allocs.load(std::memory_order_relaxed) == 0u);

    const std::string mm_json = export_matchmaking_directory_json(*mm, 20u);
    CHECK(mm_json == std::string(json_buf.data(), json_len));
    CHECK(mm_json.find("\"now_tick\":20") != std::string::npos);
    CHECK(mm_json.find("\"queue_size\":1") != std::string::npos);
    CHECK(mm_json.find("\"effective_skill_band\":250") != std::string::npos); // 100 + (20-10)*15 = 250
    CHECK(mm_json.find("Tsubasa\\\"10\\\\") != std::string::npos);

    // 2. Compact binary CMJNLOG1 transcript serialize/deserialize + atomic corruption rejection.
    auto rec = std::make_unique<OnlineNetTranscriptRecorder>();
    rec->reset(0x123456789ABCDEF0ULL, 0x0Fu, 100u);

    auto log_buf = std::make_unique<std::array<std::uint8_t, 8192>>();
    std::size_t log_size = 0u;

    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;
    for (std::uint32_t i = 0u; i < 64u; ++i) {
        OnlineTranscriptFrameRecord r{};
        r.frame = 100u + i;
        r.active_seat_mask = 0x0Fu;
        r.predicted_mask = static_cast<std::uint8_t>(i & 0x03u);
        r.rollback_triggered = (i % 10u == 0u) ? 1u : 0u;
        for (std::uint8_t s = 0u; s < 4u; ++s) {
            r.inputs[s] = deterministic_input(s, r.frame);
        }
        r.state_checksum64 = 0xABCDEF0000000000ULL ^ (static_cast<std::uint64_t>(i) * 0x9E3779B97F4A7C15ULL);
        CHECK(rec->record_frame(r));
    }
    CHECK(rec->serialize(log_buf->data(), log_buf->size(), log_size));
    g_track_thread_heap_allocs = false;
    CHECK(g_tracked_heap_allocs.load(std::memory_order_relaxed) == 0u);
    CHECK(log_size == 32u + 64u * 24u + 4u);
    CHECK(std::memcmp(log_buf->data(), "CMJNLOG1", 8u) == 0);

    auto decoded = std::make_unique<OnlineNetTranscriptRecorder>();
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), log_size, *decoded) == OnlineWireStatus::ok);
    CHECK(decoded->session_id() == 0x123456789ABCDEF0ULL);
    CHECK(decoded->active_seat_mask() == 0x0Fu);
    CHECK(decoded->start_frame() == 100u);
    CHECK(decoded->record_count() == 64u);
    CHECK(std::memcmp(rec.get(), decoded.get(), sizeof(*rec)) == 0);

    // Atomic rejection checks against pre-filled sentinel recorder.
    auto sentinel = std::make_unique<OnlineNetTranscriptRecorder>();
    std::memset(sentinel.get(), 0x6B, sizeof(*sentinel));
    auto target = std::make_unique<OnlineNetTranscriptRecorder>(*sentinel);

    // Truncated header & truncated body.
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), 10u, *target) == OnlineWireStatus::truncated);
    CHECK(std::memcmp(target.get(), sentinel.get(), sizeof(*target)) == 0);
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), log_size - 1u, *target) == OnlineWireStatus::truncated);
    CHECK(std::memcmp(target.get(), sentinel.get(), sizeof(*target)) == 0);

    // Extra trailing byte -> length_mismatch.
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), log_size + 1u, *target) == OnlineWireStatus::length_mismatch);
    CHECK(std::memcmp(target.get(), sentinel.get(), sizeof(*target)) == 0);

    // Bad magic, unsupported version, corrupt header CRC, corrupt entry CRC.
    (*log_buf)[7] = '2';
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), log_size, *target) == OnlineWireStatus::bad_magic);
    CHECK(std::memcmp(target.get(), sentinel.get(), sizeof(*target)) == 0);
    (*log_buf)[7] = '1';

    (*log_buf)[8] = 99u;
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), log_size, *target) == OnlineWireStatus::unsupported_version);
    CHECK(std::memcmp(target.get(), sentinel.get(), sizeof(*target)) == 0);
    (*log_buf)[8] = 1u;

    (*log_buf)[16] ^= 0x01u; // Flip bit in session_id -> trailer CRC catches header corruption.
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), log_size, *target) == OnlineWireStatus::crc32_mismatch);
    CHECK(std::memcmp(target.get(), sentinel.get(), sizeof(*target)) == 0);
    (*log_buf)[16] ^= 0x01u;

    (*log_buf)[40] ^= 0x80u; // Flip bit in entry payload -> entries CRC catches corruption.
    CHECK(OnlineNetTranscriptRecorder::deserialize(log_buf->data(), log_size, *target) == OnlineWireStatus::crc32_mismatch);
    CHECK(std::memcmp(target.get(), sentinel.get(), sizeof(*target)) == 0);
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
        test_lobby_state_machine_and_rules_negotiation();
        test_snapshot_chunk_streaming_and_atomic_rejection();
        test_soak_10000_frames_2p_and_4p_with_late_join_spectator();
        test_host_migration_and_soak();
        test_online_matchmaking_directory_and_zero_alloc_tick();
        test_net_telemetry_and_deterministic_json();
        test_rollback_prediction_and_simulated_link_convergence();
        test_matchmaking_directory_json_and_cmjnlog1_transcript();
        std::cout << "[PASS] classic_online_protocol_tests (" << g_checks << " checks, allocs=0)\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
