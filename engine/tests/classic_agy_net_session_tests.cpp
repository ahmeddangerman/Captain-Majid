#include "captain/classic_agy_net_session.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace captain;
using Bytes = std::vector<std::uint8_t>;
std::size_t checks = 0;

void check(bool condition, const char* expression, int line) {
    ++checks;
    if (!condition) {
        throw std::runtime_error(std::string("line ") + std::to_string(line) + ": " + expression);
    }
}
#define CHECK(expression) check(static_cast<bool>(expression), #expression, __LINE__)

ClassicSessionConfig config() {
    ClassicSessionConfig c{};
    c.input_delay_frames = 0;
    c.hash_interval_frames = 0;
    c.ruleset_crc32 = 0x12345678u;
    c.mod_pack_crc32 = 0x87654321u;
    c.rng_seed = 42;
    return c;
}

std::vector<ClassicParticipantSlot> players() {
    return {{1, "home", ClassicTeamSide::home, ClassicParticipantRole::captain, 0x07FFu, true, true, 0},
            {2, "away", ClassicTeamSide::away, ClassicParticipantRole::captain, 0x07FFu, true, true, 0}};
}

ClassicHandshakeRequest request_for(const ClassicSessionConfig& c, std::string tag = "away") {
    ClassicHandshakeRequest r{};
    r.protocol_version = c.protocol_version;
    r.engine_build_id = c.engine_build_id;
    r.mode = c.mode;
    r.difficulty = c.difficulty;
    r.ruleset_crc32 = c.ruleset_crc32;
    r.mod_pack_crc32 = c.mod_pack_crc32;
    r.expected_rng_seed = c.rng_seed;
    r.aspect_policy = c.aspect_policy;
    r.input_delay_frames = c.input_delay_frames;
    r.participant_tag = std::move(tag);
    return r;
}

ClassicWirePacket packet(ClassicPacketType type, Bytes payload, std::uint64_t session_id = 7) {
    ClassicWirePacket p{};
    p.type = type;
    p.session_id = session_id;
    p.packet_seq = 23;
    p.payload = std::move(payload);
    return p;
}

struct Simulation {
    std::uint32_t value = 0;
    std::uint32_t steps = 0;
    bool allow_load = true;
    static Bytes bytes(std::uint32_t v) {
        return {static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 8u),
                static_cast<std::uint8_t>(v >> 16u), static_cast<std::uint8_t>(v >> 24u)};
    }
    ClassicSimulationAdapter adapter() {
        ClassicSimulationAdapter a{};
        a.save_state = [this] { return bytes(value); };
        a.load_state = [this](const Bytes& b) {
            if (!allow_load || b.size() != 4u) { return false; }
            value = static_cast<std::uint32_t>(b[0]) | (static_cast<std::uint32_t>(b[1]) << 8u) |
                    (static_cast<std::uint32_t>(b[2]) << 16u) | (static_cast<std::uint32_t>(b[3]) << 24u);
            return true;
        };
        a.hash_state = [this] { return value; };
        a.step_frame = [this](std::uint32_t f, const ClassicRoutedFrameInputs& r) {
            // An order-sensitive deterministic simulation, independent of the session implementation.
            value = value * 33u + f + r.home.held + 3u * r.away.held +
                    5u * r.home.pressed + 7u * r.away.pressed;
            ++steps;
        };
        return a;
    }
};

template<class T, class Encode, class Decode>
void codec(const T& fixture, Encode encode, Decode decode) {
    const Bytes bytes = encode(fixture);
    T result{};
    CHECK(decode(bytes, result));
    CHECK(encode(result) == bytes);
    for (std::size_t size = 0; size < bytes.size(); ++size) {
        const Bytes prefix(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size));
        CHECK(!decode(prefix, result));
        CHECK(encode(result) == bytes); // Failure must not partially overwrite the destination.
    }
    Bytes extra = bytes;
    extra.push_back(0);
    CHECK(!decode(extra, result));
    CHECK(encode(result) == bytes);
}

void crc_and_rulesets() {
    CHECK(classic_net_crc32("123456789") == 0xCBF43926u);
    CHECK(classic_net_crc32(Bytes{0, 1, 2, 3}) == 0x8BB98613u);
    CHECK(classic_net_crc32(nullptr, 0) == 0u);
    CHECK(classic_net_crc32("") == 0u);
    ClassicRulesetSpec base{};
    const auto original = compute_classic_ruleset_crc32(base);
    for (int field = 0; field < 13; ++field) {
        auto changed = base;
        switch (field) {
            case 0: changed.mode = ClassicMatchMode::rebirth_mod; break;
            case 1: changed.difficulty = ClassicDifficulty::hard; break;
            case 2: ++changed.stage_id; break;
            case 3: ++changed.opponent_team; break;
            case 4: ++changed.half_clock_ticks; break;
            case 5: ++changed.extra_time_clock_ticks; break;
            case 6: ++changed.tiebreaker_rule; break;
            case 7: changed.special_moves_enabled = false; break;
            case 8: ++changed.stamina_multiplier_bps; break;
            case 9: ++changed.ai_aggression_bps; break;
            case 10: changed.custom_rules_tag = "rules-v2"; break;
            case 11: changed.custom_rules_tag = std::string("a\0b", 3); break;
            default: changed.custom_rules_tag = u8"قواعد"; break;
        }
        CHECK(compute_classic_ruleset_crc32(changed) != original);
    }
    CHECK(compute_classic_ruleset_crc32(base) == original);
}

void invite_codes() {
    for (const std::uint32_t token : {0u, 1u, 31u, 32u, 0x12345678u, 0x3FFFFFFFu, 0xFFFFFFFFu}) {
        const auto code = generate_classic_invite_code(token);
        const auto result = validate_classic_invite_code(code);
        CHECK(result.valid);
        CHECK(result.token == (token & 0x3FFFFFFFu));
        CHECK(result.canonical_code == code);
        CHECK(result.reject_reason == ClassicRejectReason::none);
        std::string lower = code;
        for (auto& c : lower) { c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
        CHECK(validate_classic_invite_code(" \t" + lower + "\n").canonical_code == code);
        CHECK(validate_classic_invite_code(code.substr(4)).valid);
        auto corrupt = code;
        corrupt.back() = (corrupt.back() == '0') ? '1' : '0';
        CHECK(!validate_classic_invite_code(corrupt).valid);
    }
    const auto salted = validate_classic_invite_code(generate_classic_invite_code(123, 9));
    CHECK(salted.valid);
    CHECK(salted.token == ((123u ^ (9u * 0x9E3779B1u)) & 0x3FFFFFFFu));
    auto aliases = generate_classic_invite_code(0);
    std::replace(aliases.begin() + 4, aliases.end(), '0', 'O');
    CHECK(validate_classic_invite_code(aliases).valid);
    CHECK(!validate_classic_invite_code(aliases, false).valid);
    for (const std::string bad : {"", "CMJ-XXXX-XXXX", "!!!", "CMJ-000U-0000", "CMJ-0000-00000"}) {
        CHECK(!validate_classic_invite_code(bad).valid);
    }
    CHECK(!validate_classic_invite_code(std::string(65, '0')).valid);
}

void handshake_agreement() {
    const auto c = config();
    const auto base = request_for(c);
    CHECK(check_handshake_compatibility(c, base) == ClassicRejectReason::none);
    for (int field = 0; field < 14; ++field) {
        auto r = base;
        ClassicRejectReason reason = ClassicRejectReason::malformed_request;
        switch (field) {
            case 0: ++r.protocol_version; reason = ClassicRejectReason::protocol_version_mismatch; break;
            case 1: r.engine_build_id += "x"; reason = ClassicRejectReason::engine_build_mismatch; break;
            case 2: r.mode = ClassicMatchMode::rebirth_mod; reason = ClassicRejectReason::mode_or_difficulty_mismatch; break;
            case 3: r.difficulty = ClassicDifficulty::hard; reason = ClassicRejectReason::mode_or_difficulty_mismatch; break;
            case 4: ++r.ruleset_crc32; reason = ClassicRejectReason::ruleset_mismatch; break;
            case 5: ++r.mod_pack_crc32; reason = ClassicRejectReason::mod_pack_mismatch; break;
            case 6: r.expected_rng_seed = 43; reason = ClassicRejectReason::rng_seed_mismatch; break;
            case 7: r.aspect_policy = ClassicAspectPolicy::strict_16_9; reason = ClassicRejectReason::aspect_policy_mismatch; break;
            case 8: r.input_delay_frames = 9; reason = ClassicRejectReason::invalid_input_delay; break;
            case 9: r.input_delay_frames = 1; reason = ClassicRejectReason::input_delay_mismatch; break;
            case 10: r.participant_tag.clear(); break;
            case 11: r.requested_side = static_cast<ClassicTeamSide>(3); break;
            case 12: r.requested_slot_mask = 0; break;
            default: r.requested_role = ClassicParticipantRole::spectator; reason = ClassicRejectReason::role_not_permitted; break;
        }
        CHECK(check_handshake_compatibility(c, r) == reason);
    }
    auto r = base;
    r.expected_rng_seed.reset();
    CHECK(check_handshake_compatibility(c, r) == ClassicRejectReason::none);
    r.requested_side = ClassicTeamSide::spectator;
    r.requested_role = ClassicParticipantRole::spectator;
    r.requested_slot_mask = 0;
    CHECK(check_handshake_compatibility(c, r) == ClassicRejectReason::none);
}

void config_validation() {
    CHECK(validate_session_config(config()) == ClassicRejectReason::none);
    for (int field = 0; field < 10; ++field) {
        auto c = config();
        switch (field) {
            case 0: c.engine_build_id.clear(); break;
            case 1: c.engine_build_id.assign(65, 'x'); break;
            case 2: c.mode = static_cast<ClassicMatchMode>(255); break;
            case 3: c.difficulty = static_cast<ClassicDifficulty>(255); break;
            case 4: c.aspect_policy = static_cast<ClassicAspectPolicy>(255); break;
            case 5: c.disconnect_policy = static_cast<ClassicDisconnectPolicy>(255); break;
            case 6: c.max_rollback_frames = 17; break;
            case 7: c.max_players_per_team = 0; break;
            case 8: c.max_players_per_team = 12; break;
            default: c.max_spectators = 16; break;
        }
        CHECK(validate_session_config(c) == ClassicRejectReason::invalid_session_config);
    }
    auto c = config();
    c.input_delay_frames = 8;
    c.max_rollback_frames = 16;
    c.max_players_per_team = 6;
    CHECK(validate_session_config(c) == ClassicRejectReason::none);
    c.input_delay_frames = 9;
    CHECK(validate_session_config(c) == ClassicRejectReason::invalid_input_delay);
    c = config(); c.protocol_version = 2;
    CHECK(validate_session_config(c) == ClassicRejectReason::protocol_version_mismatch);
}

void all_payload_codecs() {
    auto req = request_for(config(), u8"لاعب");
    req.invite_code = generate_classic_invite_code(42);
    codec(req, encode_hello_request_payload, decode_hello_request_payload);
    req.expected_rng_seed.reset();
    codec(req, encode_hello_request_payload, decode_hello_request_payload);
    ClassicHelloAcceptPayload accept{7, 2, ClassicTeamSide::away, ClassicParticipantRole::captain,
                                    0x07FFu, config(), players()};
    codec(accept, encode_hello_accept_payload, decode_hello_accept_payload);
    codec(ClassicHelloRejectPayload{ClassicRejectReason::ruleset_mismatch, "bad rules"},
          encode_hello_reject_payload, decode_hello_reject_payload);
    codec(ClassicLobbyStatePayload{true, req.invite_code, players()}, encode_lobby_state_payload, decode_lobby_state_payload);
    codec(ClassicReadyTogglePayload{2, true}, encode_ready_toggle_payload, decode_ready_toggle_payload);
    codec(ClassicMatchStartPayload{42, 123, 456, 789, players()}, encode_match_start_payload, decode_match_start_payload);
    codec(ClassicFrameInputPayload{2, 10, {0x81u, 0x80u}, {{9, {1, 0}}, {8, {2, 2}}}},
          encode_frame_input_payload, decode_frame_input_payload);
    codec(ClassicFrameBundlePayload{10, true, {{1, {1, 1}}, {2, {2, 0}}}},
          encode_frame_bundle_payload, decode_frame_bundle_payload);
    codec(ClassicStateHashReportPayload{123, 2, 0x87654321u}, encode_state_hash_report_payload, decode_state_hash_report_payload);
    codec(ClassicDesyncAlertPayload{123, 1, 2, 11, 22}, encode_desync_alert_payload, decode_desync_alert_payload);
    codec(ClassicCatchupRequestPayload{2, 30}, encode_catchup_request_payload, decode_catchup_request_payload);
    codec(ClassicCatchupSnapshotPayload{4, 0, 2, 3, 9, 0xDEADBEEFu, {1, 2, 0, 255}},
          encode_catchup_snapshot_payload, decode_catchup_snapshot_payload);
    codec(ClassicDisconnectNoticePayload{2, 17, 3}, encode_disconnect_notice_payload, decode_disconnect_notice_payload);
    codec(ClassicPingPongPayload{0x12345678u, 0x0123456789ABCDEFULL}, encode_ping_pong_payload, decode_ping_pong_payload);
    CHECK(encode_ready_toggle_payload({2, true}) == (Bytes{2, 1}));
    CHECK(encode_ping_pong_payload({0x12345678u, 0x0123456789ABCDEFULL}) ==
          (Bytes{0x78, 0x56, 0x34, 0x12, 0xEF, 0xCD, 0xAB, 0x89, 0x67, 0x45, 0x23, 0x01}));
    CHECK(encode_frame_input_payload({2, 0x12345678u, {0x81u, 0x80u}, {}}) ==
          (Bytes{2, 0x78, 0x56, 0x34, 0x12, 0x81, 0x80, 0}));
}

void malformed_payloads() {
    ClassicReadyTogglePayload ready{9, true};
    CHECK(!decode_ready_toggle_payload({2, 2}, ready));
    CHECK(ready.participant_id == 9 && ready.ready);
    ClassicFrameInputPayload input{};
    CHECK(!decode_frame_input_payload(encode_frame_input_payload({2, 0, {0, 1}, {}}), input));
    CHECK(!decode_frame_input_payload(encode_frame_input_payload({2, 1, {}, {{0, {0, 1}}}}), input));
    Bytes excess = encode_frame_input_payload({2, 0, {}, {}}); excess[7] = 9;
    CHECK(!decode_frame_input_payload(excess, input));
    ClassicFrameBundlePayload bundle{};
    CHECK(!decode_frame_bundle_payload(encode_frame_bundle_payload({0, true, {{2, {0, 1}}}}), bundle));
    ClassicCatchupSnapshotPayload chunk{};
    CHECK(!decode_catchup_snapshot_payload(encode_catchup_snapshot_payload({1, 0, 0, 0, 0, 0, {}}), chunk));
    CHECK(!decode_catchup_snapshot_payload(encode_catchup_snapshot_payload({1, 2, 2, 0, 0, 0, {}}), chunk));
    ClassicHelloRejectPayload reject{};
    CHECK(!decode_hello_reject_payload({255, 0, 0}, reject));
    ClassicHandshakeRequest req{};
    auto invalid = request_for(config()); invalid.mode = static_cast<ClassicMatchMode>(255);
    CHECK(!decode_hello_request_payload(encode_hello_request_payload(invalid), req));
    invalid = request_for(config()); invalid.participant_tag.assign(65, 'x');
    CHECK(!decode_hello_request_payload(encode_hello_request_payload(invalid), req));
}

void wire_framing() {
    auto p = packet(ClassicPacketType::ping, encode_ping_pong_payload({123, 456}), 0x0102030405060708ULL);
    p.flags = 3;
    const Bytes bytes = encode_classic_wire_packet(p);
    CHECK(Bytes(bytes.begin(), bytes.begin() + 24) ==
          (Bytes{'C', 'M', 'J', 'N', 1, 0, 14, 3, 8, 7, 6, 5, 4, 3, 2, 1, 23, 0, 0, 0, 12, 0, 0, 0}));
    const auto decoded = decode_classic_wire_packet(bytes);
    CHECK(decoded.ok()); CHECK(decoded.bytes_consumed == 40u);
    CHECK(encode_classic_wire_packet(decoded.packet) == bytes);
    for (std::size_t n = 0; n < bytes.size(); ++n) {
        CHECK(decode_classic_wire_packet(bytes.data(), n).status == ClassicWireStatus::incomplete);
    }
    CHECK(decode_classic_wire_packet(nullptr, 1).status == ClassicWireStatus::malformed_payload);
    for (const std::size_t offset : {0u, 4u, 6u, 20u, 24u, 39u}) {
        auto bad = bytes;
        bad[offset] = (offset == 20u) ? 0xFFu : static_cast<std::uint8_t>(bad[offset] ^ 0x80u);
        if (offset == 20u) { bad[21] = 255; bad[22] = 255; bad[23] = 255; }
        const auto status = decode_classic_wire_packet(bad).status;
        const auto want = offset == 0u ? ClassicWireStatus::bad_magic :
                          offset == 4u ? ClassicWireStatus::unsupported_version :
                          offset == 6u ? ClassicWireStatus::unknown_packet_type :
                          offset == 20u ? ClassicWireStatus::payload_too_large : ClassicWireStatus::crc_mismatch;
        CHECK(status == want);
        const auto before = bad;
        CHECK(!extract_classic_wire_packet(bad).ok()); CHECK(bad == before);
    }
    Bytes stream = bytes;
    stream.insert(stream.end(), bytes.begin(), bytes.end());
    CHECK(extract_classic_wire_packet(stream).ok()); CHECK(stream == bytes);
    CHECK(extract_classic_wire_packet(stream).ok()); CHECK(stream.empty());
    for (std::uint8_t t = 1; t <= 15; ++t) {
        p.type = static_cast<ClassicPacketType>(t);
        CHECK(decode_classic_wire_packet(encode_classic_wire_packet(p)).ok());
    }
    p.payload.assign(kClassicNetMaxPayloadBytes, 0xAAu);
    CHECK(decode_classic_wire_packet(encode_classic_wire_packet(p)).ok());
    p.payload.push_back(0);
    CHECK(decode_classic_wire_packet(encode_classic_wire_packet(p)).status == ClassicWireStatus::payload_too_large);
}

void lobby_lifecycle_and_spectators() {
    ClassicLobbyCoordinator l(123);
    auto c = config(); c.max_players_per_team = 2; c.max_spectators = 1;
    const auto created = l.create_invited_lobby(c, "host"); CHECK(created.accepted);
    const auto id = created.room.session_id;
    const auto code = created.room.invite_code;
    CHECK(l.find_lobby_by_code(code)->session_id == id);
    CHECK(!l.start_lobby_match(id).started);
    auto req = request_for(c);
    auto away = l.join_invited_lobby(code, req); CHECK(away.accepted);
    ClassicHelloAcceptPayload accept{};
    CHECK(decode_hello_accept_payload(away.response_packet.payload, accept));
    CHECK(accept.assigned_participant_id == away.assigned_participant_id);
    CHECK(accept.confirmed_config.rng_seed == 42u && accept.participants.size() == 2u);
    CHECK(l.join_invited_lobby(code, req).reject_reason == ClassicRejectReason::duplicate_participant);
    req.participant_tag = "other-captain";
    CHECK(l.join_invited_lobby(code, req).reject_reason == ClassicRejectReason::role_not_permitted);
    req.requested_role = ClassicParticipantRole::teammate; req.requested_slot_mask = 8;
    CHECK(l.join_invited_lobby(code, req).accepted);
    req.participant_tag = "overflow";
    CHECK(l.join_invited_lobby(code, req).reject_reason == ClassicRejectReason::lobby_full);
    CHECK(l.set_participant_ready(id, 1, true));
    CHECK(!l.set_participant_ready(id, 99, true));
    const auto start = l.start_lobby_match(id, 999); CHECK(start.started);
    ClassicMatchStartPayload start_payload{};
    CHECK(decode_match_start_payload(start.match_start_packet.payload, start_payload));
    CHECK(start_payload.initial_state_hash_crc32 == 999u);
    CHECK(!l.start_lobby_match(id).started);
    CHECK(l.join_invited_lobby(code, req).reject_reason == ClassicRejectReason::match_already_started);
    req = request_for(c, "spectator"); req.requested_side = ClassicTeamSide::spectator;
    req.requested_role = ClassicParticipantRole::spectator;
    const auto spec = l.join_invited_lobby(code, req); CHECK(spec.accepted);
    CHECK(spec.room->participants.back().assigned_slot_mask == 0u);
    req.participant_tag = "spec-overflow";
    CHECK(l.join_invited_lobby(code, req).reject_reason == ClassicRejectReason::spectators_full);
    CHECK(l.leave_lobby(id, spec.assigned_participant_id));
    CHECK(!l.leave_lobby(id, spec.assigned_participant_id));
    CHECK(l.join_invited_lobby(code, req).accepted);
    CHECK(l.join_invited_lobby("garbage", req).reject_reason == ClassicRejectReason::invalid_invite_code);
    CHECK(l.join_invited_lobby(generate_classic_invite_code(0), req).reject_reason == ClassicRejectReason::lobby_not_found);
}

void matchmaking_fifo_and_compatibility() {
    ClassicLobbyCoordinator l(44);
    ClassicMatchmakingTicket ticket{}; ticket.config = config();
    ticket.peer_tag = "first";
    const auto first = l.enqueue_random_match(ticket); CHECK(first.enqueued);
    ticket.peer_tag = "different-rules"; ++ticket.config.ruleset_crc32;
    const auto incompatible = l.enqueue_random_match(ticket); CHECK(incompatible.enqueued);
    ticket.config = config(); ticket.peer_tag = "second";
    CHECK(l.enqueue_random_match(ticket).enqueued);
    auto rooms = l.process_random_matchmaking(); CHECK(rooms.size() == 1u);
    CHECK(rooms[0].participants[0].participant_tag == "first");
    CHECK(rooms[0].participants[1].participant_tag == "second");
    CHECK(l.queue_size() == 1u);
    CHECK(l.cancel_random_match(incompatible.ticket_id)); CHECK(!l.cancel_random_match(first.ticket_id));
    CHECK(l.queue_size() == 0u);
    ticket.desired_players_per_team = 2;
    for (int i = 0; i < 4; ++i) {
        ticket.peer_tag = "coop-" + std::to_string(i);
        ticket.team_preference = i < 2 ? ClassicMatchmakingTeamPref::away_only : ClassicMatchmakingTeamPref::home_only;
        CHECK(l.enqueue_random_match(ticket).enqueued);
        if (i < 3) { CHECK(l.process_random_matchmaking().empty()); }
    }
    rooms = l.process_random_matchmaking(); CHECK(rooms.size() == 1u);
    CHECK(rooms[0].participants.size() == 4u && l.queue_size() == 0u);
    CHECK(rooms[0].participants[0].participant_tag == "coop-2");
    CHECK(rooms[0].participants[1].role == ClassicParticipantRole::teammate);
    CHECK(rooms[0].participants[2].participant_tag == "coop-0");
    CHECK(rooms[0].participants[3].role == ClassicParticipantRole::teammate);
    CHECK(rooms[0].config.rng_seed == 42u);
    ticket.team_preference = static_cast<ClassicMatchmakingTeamPref>(255);
    CHECK(!l.enqueue_random_match(ticket).enqueued);
}

void coop_routing() {
    auto roster = players();
    roster.push_back({3, "mate", ClassicTeamSide::home, ClassicParticipantRole::teammate, 8, true, true, 0});
    roster.push_back({4, "mate-away", ClassicTeamSide::away, ClassicParticipantRole::teammate, 8, true, true, 0});
    roster.push_back({5, "spec", ClassicTeamSide::spectator, ClassicParticipantRole::spectator, 0x07FFu, true, true, 0});
    const std::vector<ClassicParticipantFrameInput> inputs{{1, {1, 1}}, {2, {2, 2}}, {3, {4, 4}}, {4, {8, 8}}, {5, {255, 255}}};
    ClassicCoopRoutingContext ctx{0, 3, 14, false};
    auto r = route_classic_coop_inputs(12, roster, inputs, ctx);
    CHECK(r.frame == 12u); CHECK(r.home_controller_id == 3u && r.away_controller_id == 4u);
    CHECK(r.home.held == 4u && r.away.held == 8u);
    CHECK(r.player_controller_ids[0] == 1u && r.player_controller_ids[11] == 2u);
    ctx.team_wide_menu_active = true;
    r = route_classic_coop_inputs(12, roster, inputs, ctx);
    CHECK(r.home_controller_id == 1u && r.away_controller_id == 2u);
    r = route_classic_coop_inputs(12, roster, inputs, ctx, false);
    CHECK(r.home_controller_id == 3u && r.away_controller_id == 4u);
    roster[2].connected = false;
    ctx.team_wide_menu_active = false;
    r = route_classic_coop_inputs(12, roster, inputs, ctx);
    CHECK(r.home_controller_id == 1u && r.home.held == 1u);
    ctx = {11, 14, 3, false};
    r = route_classic_coop_inputs(12, roster, inputs, ctx);
    CHECK(r.home_controller_id == 1u && r.away_controller_id == 4u);
}

void lockstep_delay_and_redundancy() {
    auto c = config(); c.input_delay_frames = 2;
    ClassicNetSession s(7, c, 1, players()); Simulation sim;
    s.initialize_match(0, Simulation::bytes(0));
    CHECK(s.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(s.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(s.try_advance_lockstep(sim.adapter()).waiting_for_input);
    const auto local = s.submit_local_input({1, 1}); CHECK(local.has_value());
    ClassicFrameInputPayload input{};
    CHECK(decode_frame_input_payload(local->payload, input));
    CHECK(input.frame == 4u); // Local sampling must track the live clock after missed samples.
    CHECK(s.submit_input_for_frame(2, 1, {1, 1}));
    CHECK(!s.can_advance_confirmed_frame());
    CHECK(s.submit_input_for_frame(2, 2, {2, 2}));
    CHECK(s.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(s.confirmed_frame() == 3u && s.journal().frames.size() == 3u);
    CHECK(!s.submit_input_for_frame(3, 99, {}));
    CHECK(!s.submit_input_for_frame(3, 1, {0, 1}));
    auto roster = players(); roster.push_back({3, "spec", ClassicTeamSide::spectator, ClassicParticipantRole::spectator, 0, true, false, 0});
    ClassicNetSession spectator(7, config(), 3, roster); spectator.initialize_match();
    CHECK(!spectator.submit_local_input({1, 1}).has_value());
    CHECK(!spectator.submit_input_for_frame(0, 3, {}));
    CHECK(spectator.receive_packet(packet(ClassicPacketType::frame_bundle,
          encode_frame_bundle_payload({0, true, {{1, {}}, {2, {}}}}))));
    CHECK(spectator.try_advance_lockstep(sim.adapter()).advanced);
}

void atomic_frame_input_rejection() {
    ClassicNetSession s(7, config(), 1, players()); s.initialize_match();
    CHECK(s.submit_input_for_frame(1, 2, {2, 2}));
    const auto bad = packet(ClassicPacketType::frame_input,
        encode_frame_input_payload({2, 1, {4, 4}, {{0, {8, 8}}}}));
    CHECK(!s.receive_packet(bad));
    CHECK(s.submit_input_for_frame(0, 1, {}));
    CHECK(!s.can_advance_confirmed_frame()); // The rejected history must not leak into frame zero.
    CHECK(s.submit_input_for_frame(0, 2, {1, 1}));
}

void atomic_bundle_rejection() {
    ClassicNetSession predicted(7, config(), 1, players()); predicted.initialize_match();
    CHECK(!predicted.receive_packet(packet(ClassicPacketType::frame_bundle,
        encode_frame_bundle_payload({0, false, {{1, {1, 1}}, {2, {2, 2}}}}))));
    CHECK(!predicted.can_advance_confirmed_frame());
    CHECK(predicted.receive_packet(packet(ClassicPacketType::frame_bundle,
        encode_frame_bundle_payload({0, true, {{1, {4, 4}}, {2, {8, 8}}}}))));
    CHECK(predicted.can_advance_confirmed_frame());
    ClassicNetSession s(7, config(), 1, players()); s.initialize_match();
    CHECK(s.submit_input_for_frame(0, 2, {2, 2}));
    CHECK(!s.receive_packet(packet(ClassicPacketType::frame_bundle,
        encode_frame_bundle_payload({0, true, {{1, {1, 1}}, {2, {4, 4}}}}))));
    CHECK(!s.can_advance_confirmed_frame());
    CHECK(!s.receive_packet(packet(ClassicPacketType::frame_bundle,
        encode_frame_bundle_payload({0, true, {{1, {1, 1}}, {1, {2, 2}}}}))));
    CHECK(!s.can_advance_confirmed_frame());
}

void rollback_correction_and_window() {
    auto c = config(); c.rollback_enabled = true; c.max_rollback_frames = 2;
    ClassicNetSession s(7, c, 1, players()); Simulation sim;
    s.initialize_match(0, Simulation::bytes(0));
    CHECK(s.submit_input_for_frame(0, 1, {1, 1}));
    CHECK(s.submit_input_for_frame(1, 1, {1, 0}));
    CHECK(s.step_rollback_frame(sim.adapter()).advanced);
    CHECK(s.step_rollback_frame(sim.adapter()).advanced);
    CHECK(s.live_frame() == 2u && s.confirmed_frame() == 0u);
    CHECK(s.step_rollback_frame(sim.adapter()).waiting_for_input);
    CHECK(s.submit_input_for_frame(0, 2, {2, 2}));
    CHECK(s.submit_input_for_frame(1, 2, {2, 0}));
    const auto corrected = s.step_rollback_frame(sim.adapter());
    CHECK(corrected.rolled_back && corrected.advanced);
    CHECK(s.confirmed_frame() == 2u && s.rollback_stats().rollback_count == 1u);
    CHECK(s.rollback_stats().max_rollback_depth == 2u && s.rollback_stats().rolled_back_frames_total == 2u);
    CHECK(s.journal().frames.size() == 2u);
    // Frames 0,1 recompute to 26,866; the newly predicted frame 2 holds both inputs.
    CHECK(sim.value == 28587u);
}

void rollback_prediction_uses_prior_frame() {
    auto c = config(); c.rollback_enabled = true;
    ClassicNetSession s(7, c, 1, players()); Simulation sim;
    s.initialize_match(0, Simulation::bytes(0));
    CHECK(s.submit_input_for_frame(10, 2, {128, 128}));
    CHECK(s.submit_input_for_frame(0, 1, {}));
    auto out = s.step_rollback_frame(sim.adapter());
    CHECK(out.advanced && out.routed_inputs.away.held == 0u);
    CHECK(s.submit_input_for_frame(1, 2, {2, 2}));
    CHECK(s.submit_input_for_frame(0, 2, {1, 1})); // Older arrival must not overwrite frame one's prediction source.
    out = s.step_rollback_frame(sim.adapter()); CHECK(out.rolled_back);
    out = s.step_rollback_frame(sim.adapter());
    CHECK(out.routed_inputs.away.held == 2u && out.routed_inputs.away.pressed == 0u);
}

void rollback_load_failure_keeps_correction() {
    auto c = config(); c.rollback_enabled = true;
    ClassicNetSession s(7, c, 1, players()); Simulation sim;
    s.initialize_match(0, Simulation::bytes(0));
    CHECK(s.submit_input_for_frame(0, 1, {}));
    CHECK(s.step_rollback_frame(sim.adapter()).advanced);
    CHECK(s.submit_input_for_frame(0, 2, {2, 2}));
    sim.allow_load = false;
    const auto failed = s.step_rollback_frame(sim.adapter());
    CHECK(!failed.advanced && s.confirmed_frame() == 0u && sim.value == 0u);
    sim.allow_load = true;
    const auto recovered = s.step_rollback_frame(sim.adapter());
    CHECK(recovered.rolled_back && s.confirmed_frame() == 1u);
    CHECK(s.journal().frames.size() == 1u);
}

void rollback_prediction_hit_and_zero_window() {
    auto c = config(); c.rollback_enabled = true;
    ClassicNetSession s(7, c, 1, players()); Simulation sim;
    s.initialize_match(0, Simulation::bytes(0));
    CHECK(s.submit_input_for_frame(0, 1, {})); CHECK(s.step_rollback_frame(sim.adapter()).advanced);
    CHECK(s.submit_input_for_frame(0, 2, {}));
    CHECK(s.step_rollback_frame(sim.adapter()).advanced);
    CHECK(s.confirmed_frame() == 1u && s.rollback_stats().prediction_hits == 1u);
    CHECK(s.rollback_stats().rollback_count == 0u);
    c.max_rollback_frames = 0;
    ClassicNetSession strict(7, c, 1, players()); strict.initialize_match();
    CHECK(strict.submit_input_for_frame(0, 1, {})); CHECK(strict.submit_input_for_frame(0, 2, {}));
    CHECK(strict.step_rollback_frame(sim.adapter()).advanced);
}

void disconnect_and_hashes() {
    auto c = config(); c.hash_interval_frames = 1;
    ClassicNetSession s(7, c, 1, players()); Simulation sim; s.initialize_match();
    CHECK(s.mark_participant_disconnected(2));
    CHECK(s.try_advance_lockstep(sim.adapter()).paused_disconnect);
    CHECK(s.mark_participant_reconnected(2));
    CHECK(s.submit_input_for_frame(0, 1, {})); CHECK(s.submit_input_for_frame(0, 2, {}));
    CHECK(s.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(s.local_state_hash(1).has_value() && *s.local_state_hash(1) == 0u);
    CHECK(s.receive_packet(packet(ClassicPacketType::state_hash_report, encode_state_hash_report_payload({1, 2, 0}))));
    CHECK(s.last_verified_hash_frame() == 1u);
    CHECK(s.receive_packet(packet(ClassicPacketType::state_hash_report, encode_state_hash_report_payload({1, 2, 99}))));
    CHECK(s.status() == ClassicSessionStatus::desynced && s.desync_info().remote_hash_crc32 == 99u);
    CHECK(s.try_advance_lockstep(sim.adapter()).desynced);
    c.disconnect_policy = ClassicDisconnectPolicy::neutral_fallback;
    ClassicNetSession fallback(7, c, 1, players()); fallback.initialize_match();
    CHECK(fallback.mark_participant_disconnected(2)); CHECK(fallback.submit_input_for_frame(0, 1, {1, 1}));
    const auto step = fallback.try_advance_lockstep(sim.adapter());
    CHECK(step.advanced && step.routed_inputs.away.held == 0u);
}

void journal_and_catchup() {
    ClassicNetSession host(7, config(), 1, players()); Simulation source;
    host.initialize_match(0, Simulation::bytes(0));
    for (std::uint32_t f = 0; f < 12; ++f) {
        CHECK(host.submit_input_for_frame(f, 1, {1, 0}));
        CHECK(host.submit_input_for_frame(f, 2, {2, 0}));
        CHECK(host.try_advance_lockstep(source.adapter()).advanced);
    }
    const auto journal = host.export_input_journal();
    codec(journal, serialize_input_journal, deserialize_input_journal);
    auto broken = serialize_input_journal(journal); broken[10] ^= 1;
    ClassicInputJournal unused{}; CHECK(!deserialize_input_journal(broken, unused));
    ClassicNetSession peer(7, config(), 2, players()); Simulation target;
    target.value = 999; peer.initialize_match(999, Simulation::bytes(999));
    auto chunks = host.build_catchup_packets(0, 31); CHECK(chunks.size() > 1u);
    std::reverse(chunks.begin(), chunks.end());
    for (const auto& chunk : chunks) { CHECK(peer.receive_packet(chunk)); }
    CHECK(peer.has_complete_catchup());
    CHECK(peer.receive_packet(chunks.front())); // Identical retransmission is harmless.
    const auto result = peer.apply_catchup_and_fast_forward(target.adapter(), source.value);
    CHECK(result.ok && result.applied_frames == 12u && result.final_frame == 12u);
    CHECK(target.value == source.value && peer.confirmed_frame() == host.confirmed_frame());
    CHECK(!peer.has_complete_catchup());
    const auto suffix = host.export_input_journal(8);
    CHECK(suffix.base_frame == 8u && suffix.frames.size() == 4u);
    CHECK(suffix.base_snapshot_bytes.size() == 4u);
}

void malformed_session_packets() {
    ClassicNetSession s(7, config(), 1, players()); s.initialize_match();
    auto p = packet(ClassicPacketType::ping, encode_ping_pong_payload({4, 123}));
    CHECK(s.receive_wire_bytes(encode_classic_wire_packet(p)).ok());
    auto outgoing = s.drain_outgoing_packets(); CHECK(outgoing.size() == 1u);
    CHECK(outgoing[0].type == ClassicPacketType::pong && outgoing[0].payload == p.payload);
    p.session_id = 8; CHECK(!s.receive_packet(p)); p.session_id = 7;
    p.protocol_version = 2; CHECK(!s.receive_packet(p)); p.protocol_version = 1;
    p.type = static_cast<ClassicPacketType>(255); CHECK(!s.receive_packet(p));
    for (std::uint8_t type = 1; type <= 15; ++type) {
        p.type = static_cast<ClassicPacketType>(type); p.payload = {255};
        CHECK(!s.receive_packet(p));
    }
    CHECK(s.status() == ClassicSessionStatus::running && s.confirmed_frame() == 0u);
    CHECK(s.drain_outgoing_packets().empty());
    CHECK(!s.receive_packet(packet(ClassicPacketType::catchup_request, encode_catchup_request_payload({99, 0}))));
    CHECK(!s.receive_packet(packet(ClassicPacketType::desync_alert, encode_desync_alert_payload({0, 99, 1, 1, 2}))));
    CHECK(s.status() == ClassicSessionStatus::running);
}

void malformed_rosters_and_journals() {
    ClassicHelloAcceptPayload accept{7, 2, ClassicTeamSide::away, ClassicParticipantRole::captain,
                                    0x07FFu, config(), players()};
    ClassicHelloAcceptPayload output{};
    for (int flaw = 0; flaw < 7; ++flaw) {
        auto bad = accept;
        switch (flaw) {
            case 0: bad.participants[1].participant_id = 1; break;
            case 1: bad.participants[1].participant_id = 0; break;
            case 2: bad.participants[1].role = ClassicParticipantRole::spectator; break;
            case 3: bad.participants[1].assigned_slot_mask = 0x8000u; break;
            case 4: bad.assigned_participant_id = 99; break;
            case 5: bad.confirmed_config.input_delay_frames = 9; break;
            default: bad.participants[1].participant_tag.clear(); break;
        }
        CHECK(!decode_hello_accept_payload(encode_hello_accept_payload(bad), output));
    }
    ClassicInputJournal journal{};
    journal.session_id = 7; journal.config = config(); journal.participants = players();
    journal.base_snapshot_bytes = Simulation::bytes(0);
    journal.frames = {{0, {{1, {}}, {2, {}}}}, {1, {{1, {}}, {2, {}}}}};
    ClassicInputJournal parsed{};
    CHECK(deserialize_input_journal(serialize_input_journal(journal), parsed));
    for (int flaw = 0; flaw < 8; ++flaw) {
        auto bad = journal;
        switch (flaw) {
            case 0: bad.frames[1].frame = 0; break;
            case 1: bad.frames[1].frame = 2; break;
            case 2: bad.frames[0].inputs[1].participant_id = 1; break;
            case 3: bad.frames[0].inputs[1].participant_id = 99; break;
            case 4: bad.frames[0].inputs.pop_back(); break;
            case 5: bad.config.max_players_per_team = 0; break;
            case 6: bad.base_frame = 1; break;
            default: bad.frames[0].connected_participant_mask = 0x8000u; break;
        }
        CHECK(!deserialize_input_journal(serialize_input_journal(bad), parsed));
    }
}

void input_history_validation() {
    ClassicFrameInputPayload out{};
    CHECK(!decode_frame_input_payload(encode_frame_input_payload({2, 5, {}, {{5, {}}}}), out));
    CHECK(!decode_frame_input_payload(encode_frame_input_payload({2, 5, {}, {{6, {}}}}), out));
    CHECK(!decode_frame_input_payload(encode_frame_input_payload({2, 5, {}, {{4, {}}, {4, {}}}}), out));
    ClassicNetSession s(7, config(), 1, players()); s.initialize_match();
    CHECK(s.submit_input_for_frame(0, 1, {}));
    CHECK(s.submit_input_for_frame(0, 2, {1, 1}));
    Simulation sim; CHECK(s.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(s.submit_input_for_frame(0, 2, {1, 1}));
    CHECK(!s.submit_input_for_frame(0, 2, {2, 2}));
    CHECK(!s.submit_input_for_frame(std::numeric_limits<std::uint32_t>::max(), 1, {}));
}

void participant_id_churn() {
    ClassicLobbyCoordinator l;
    auto c = config(); c.max_spectators = 1;
    const auto created = l.create_invited_lobby(c); CHECK(created.accepted);
    auto req = request_for(c, "temporary"); req.requested_side = ClassicTeamSide::spectator;
    req.requested_role = ClassicParticipantRole::spectator;
    for (int i = 0; i < 300; ++i) {
        const auto joined = l.join_invited_lobby(created.room.invite_code, req);
        CHECK(joined.accepted && joined.assigned_participant_id != 0u && joined.assigned_participant_id != 1u);
        CHECK(l.leave_lobby(created.room.session_id, joined.assigned_participant_id));
    }
    CHECK(l.leave_lobby(created.room.session_id, 1)); CHECK(l.lobby_count() == 0u);
}

void matchmaking_simulation_settings() {
    for (int mismatch = 0; mismatch < 8; ++mismatch) {
        ClassicLobbyCoordinator l;
        ClassicMatchmakingTicket a{}; a.config = config(); a.peer_tag = "a";
        CHECK(l.enqueue_random_match(a).enqueued);
        auto b = a; b.peer_tag = "b";
        switch (mismatch) {
            case 0: ++b.config.rng_seed; break;
            case 1: b.config.rollback_enabled = true; break;
            case 2: --b.config.max_rollback_frames; break;
            case 3: b.config.prefill_initial_delay_inputs = false; break;
            case 4: b.config.hash_interval_frames = 5; break;
            case 5: b.config.disconnect_policy = ClassicDisconnectPolicy::neutral_fallback; break;
            case 6: b.config.captain_controls_team_menus = false; break;
            default: b.config.aspect_policy = ClassicAspectPolicy::strict_4_3; break;
        }
        CHECK(l.enqueue_random_match(b).enqueued);
        CHECK(l.process_random_matchmaking().empty()); CHECK(l.queue_size() == 2u);
    }
    ClassicLobbyCoordinator l;
    ClassicMatchmakingTicket a{}; a.config = config();
    CHECK(l.enqueue_random_match(a).enqueued);
    CHECK(l.enqueue_random_match(a).reject_reason == ClassicRejectReason::duplicate_participant);
}

void inactive_sessions_and_missing_adapters() {
    ClassicNetSession s(7, config(), 1, players()); Simulation sim;
    CHECK(!s.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(s.status() == ClassicSessionStatus::lobby_waiting);
    s.initialize_match();
    CHECK(s.submit_input_for_frame(0, 1, {})); CHECK(s.submit_input_for_frame(0, 2, {}));
    CHECK(!s.try_advance_lockstep({}).advanced); CHECK(s.confirmed_frame() == 0u);
    auto c = config(); c.rollback_enabled = true;
    ClassicNetSession rb(7, c, 1, players()); rb.initialize_match();
    auto incomplete = sim.adapter(); incomplete.load_state = {};
    CHECK(!rb.step_rollback_frame(incomplete).advanced); CHECK(rb.live_frame() == 0u);
    CHECK(rb.mark_participant_disconnected(1));
    CHECK(!rb.submit_local_input({1, 1}).has_value());
}

void catchup_retransmission_is_atomic() {
    ClassicNetSession host(7, config(), 1, players());
    host.initialize_match(0, Simulation::bytes(0));
    const auto chunks = host.build_catchup_packets(0, 32); CHECK(chunks.size() > 1u);
    ClassicNetSession peer(7, config(), 2, players()); peer.initialize_match();
    for (const auto& p : chunks) { CHECK(peer.receive_packet(p)); }
    CHECK(peer.has_complete_catchup());
    auto corrupt = chunks.front();
    ClassicCatchupSnapshotPayload payload{};
    CHECK(decode_catchup_snapshot_payload(corrupt.payload, payload));
    payload.payload_bytes[0] ^= 1;
    corrupt.payload = encode_catchup_snapshot_payload(payload);
    CHECK(!peer.receive_packet(corrupt));
    CHECK(peer.has_complete_catchup()); // A bad retransmission must not erase a valid completed transfer.
    Simulation sim; CHECK(peer.apply_catchup_and_fast_forward(sim.adapter()).ok);
    ClassicNetSession partial(7, config(), 2, players()); partial.initialize_match();
    CHECK(partial.receive_packet(chunks.front()));
    CHECK(decode_catchup_snapshot_payload(chunks.front().payload, payload));
    ++payload.total_chunks;
    CHECK(!partial.receive_packet(packet(ClassicPacketType::catchup_snapshot, encode_catchup_snapshot_payload(payload))));
    for (std::size_t i = 1; i < chunks.size(); ++i) { CHECK(partial.receive_packet(chunks[i])); }
    CHECK(partial.has_complete_catchup());
}

void catchup_agreement_and_failure_restoration() {
    ClassicNetSession host(7, config(), 1, players()); Simulation source;
    host.initialize_match(0, Simulation::bytes(0));
    CHECK(host.submit_input_for_frame(0, 1, {1, 1})); CHECK(host.submit_input_for_frame(0, 2, {2, 2}));
    CHECK(host.try_advance_lockstep(source.adapter()).advanced);
    ClassicNetSession peer(7, config(), 2, players()); Simulation target; target.value = 77;
    peer.initialize_match(77, Simulation::bytes(77));
    for (const auto& chunk : host.build_catchup_packets()) { CHECK(peer.receive_packet(chunk)); }
    const auto failed = peer.apply_catchup_and_fast_forward(target.adapter(), source.value + 1u);
    CHECK(!failed.ok && target.value == 77u && peer.confirmed_frame() == 0u);
    CHECK(peer.has_complete_catchup());
    CHECK(peer.apply_catchup_and_fast_forward(target.adapter(), source.value).ok);
    CHECK(target.value == 26u);
    auto incompatible = config(); ++incompatible.mod_pack_crc32;
    ClassicNetSession wrong(7, incompatible, 2, players()); wrong.initialize_match();
    for (const auto& chunk : host.build_catchup_packets()) { CHECK(wrong.receive_packet(chunk)); }
    const auto before = target.value;
    CHECK(!wrong.apply_catchup_and_fast_forward(target.adapter()).ok); CHECK(target.value == before);
}

void catchup_metadata_and_chunk_count() {
    ClassicNetSession host(7, config(), 1, players()); host.initialize_match(0, Simulation::bytes(0));
    auto chunks = host.build_catchup_packets(); CHECK(chunks.size() == 1u);
    ClassicCatchupSnapshotPayload payload{}; CHECK(decode_catchup_snapshot_payload(chunks[0].payload, payload));
    payload.target_frame = 1;
    ClassicNetSession peer(7, config(), 2, players()); peer.initialize_match();
    CHECK(peer.receive_packet(packet(ClassicPacketType::catchup_snapshot, encode_catchup_snapshot_payload(payload))));
    Simulation sim; CHECK(!peer.apply_catchup_and_fast_forward(sim.adapter()).ok);
    bool rejected = false;
    try { static_cast<void>(host.build_catchup_packets(0, 1, Bytes(70000, 1))); }
    catch (const std::length_error&) { rejected = true; }
    CHECK(rejected);
    CHECK(host.build_catchup_packets(0, 0).size() > 1u);
}

void long_running_lockstep_and_rollback_agree() {
    auto c = config(); c.rollback_enabled = true; c.max_rollback_frames = 8;
    ClassicNetSession rollback(7, c, 1, players()); Simulation predicted;
    rollback.initialize_match(0, Simulation::bytes(0));
    c.rollback_enabled = false;
    ClassicNetSession lockstep(7, c, 1, players()); Simulation reference;
    lockstep.initialize_match(0, Simulation::bytes(0));
    for (std::uint32_t batch = 0; batch < 40; ++batch) {
        const std::uint32_t base = batch * 4u;
        for (std::uint32_t f = base; f < base + 4u; ++f) {
            const auto home = static_cast<std::uint8_t>(1u << (f % 4u));
            const auto away = static_cast<std::uint8_t>(16u << (f % 4u));
            CHECK(rollback.submit_input_for_frame(f, 1, {home, home}));
            if (rollback.live_frame() == f) {
                CHECK(rollback.step_rollback_frame(predicted.adapter()).advanced);
            }
            CHECK(lockstep.submit_input_for_frame(f, 1, {home, home}));
            CHECK(lockstep.submit_input_for_frame(f, 2, {away, away}));
            CHECK(lockstep.try_advance_lockstep(reference.adapter()).advanced);
        }
        // Deliver a burst backwards, so prediction cannot depend on network arrival order.
        for (std::uint32_t back = 0; back < 4; ++back) {
            const auto f = base + 3u - back;
            const auto away = static_cast<std::uint8_t>(16u << (f % 4u));
            CHECK(rollback.submit_input_for_frame(f, 2, {away, away}));
        }
        // Correct the burst, then stop before predicting one extra frame for the next batch.
        const auto out = rollback.step_rollback_frame(predicted.adapter());
        CHECK(out.rolled_back && rollback.confirmed_frame() == base + 4u);
        // The call also predicts the next live frame: compare its saved confirmed checkpoint.
        const auto checkpoint = rollback.export_input_journal(base + 4u);
        CHECK(checkpoint.base_snapshot_bytes == Simulation::bytes(reference.value));
    }
}

void redundant_packets_recover_loss() {
    ClassicNetSession sender(7, config(), 1, players()); sender.initialize_match();
    ClassicNetSession receiver(7, config(), 2, players()); receiver.initialize_match();
    std::optional<ClassicWirePacket> latest;
    for (std::uint32_t f = 0; f <= 8u; ++f) {
        const auto held = static_cast<std::uint8_t>(f + 1u);
        latest = sender.submit_local_input({held, held}); CHECK(latest.has_value());
        CHECK(receiver.submit_input_for_frame(f, 2, {}));
    }
    ClassicFrameInputPayload payload{}; CHECK(decode_frame_input_payload(latest->payload, payload));
    CHECK(payload.frame == 8u && payload.redundant_history.size() == 8u);
    CHECK(payload.redundant_history.front().frame == 7u && payload.redundant_history.back().frame == 0u);
    CHECK(receiver.receive_wire_bytes(encode_classic_wire_packet(*latest)).ok());
    CHECK(receiver.receive_packet(*latest));
    Simulation sim;
    for (std::uint32_t f = 0; f <= 8u; ++f) {
        const auto out = receiver.try_advance_lockstep(sim.adapter());
        CHECK(out.advanced && out.frame_executed == f && out.routed_inputs.home.held == f + 1u);
    }
    CHECK(receiver.confirmed_frame() == 9u);
    latest = sender.submit_local_input({10, 10}); CHECK(latest.has_value());
    CHECK(decode_frame_input_payload(latest->payload, payload));
    CHECK(payload.redundant_history.size() == 8u && payload.redundant_history.back().frame == 1u);
}

void sixteen_participant_lockstep() {
    auto c = config(); c.max_players_per_team = 6; c.max_spectators = 4;
    std::vector<ClassicParticipantSlot> roster;
    for (std::uint8_t i = 0; i < 16u; ++i) {
        ClassicParticipantSlot p{};
        p.participant_id = static_cast<std::uint8_t>(i + 1u); p.participant_tag = "player-" + std::to_string(i);
        p.side = i < 6u ? ClassicTeamSide::home : i < 12u ? ClassicTeamSide::away : ClassicTeamSide::spectator;
        p.role = i >= 12u ? ClassicParticipantRole::spectator :
                 i == 0u || i == 6u ? ClassicParticipantRole::captain : ClassicParticipantRole::teammate;
        p.assigned_slot_mask = i >= 12u ? std::uint16_t{0} : static_cast<std::uint16_t>(1u << (i % 6u));
        roster.push_back(p);
    }
    ClassicNetSession s(7, c, 16, roster); s.initialize_match();
    for (std::uint8_t id = 1; id <= 11; ++id) { CHECK(s.submit_input_for_frame(0, id, {id, id})); }
    CHECK(!s.can_advance_confirmed_frame());
    CHECK(s.submit_input_for_frame(0, 12, {12, 12}));
    CHECK(s.can_advance_confirmed_frame());
    CHECK(!s.submit_local_input({1, 1}).has_value());
    CHECK(s.mark_participant_disconnected(13)); // A disconnected spectator cannot pause the match.
    Simulation sim; CHECK(s.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(s.journal().frames[0].inputs.size() == 12u);
    ClassicHelloAcceptPayload accept{7, 16, ClassicTeamSide::spectator, ClassicParticipantRole::spectator, 0, c, roster};
    codec(accept, encode_hello_accept_payload, decode_hello_accept_payload);
}

void direct_constructor_validation() {
    for (int flaw = 0; flaw < 4; ++flaw) {
        auto c = config(); auto roster = players(); std::uint8_t local = 1;
        switch (flaw) {
            case 0: c.input_delay_frames = 9; break;
            case 1: roster[1].participant_id = 1; break;
            case 2: local = 99; break;
            default: roster.clear(); break;
        }
        bool rejected = false;
        try { ClassicNetSession invalid(7, c, local, roster); }
        catch (const std::invalid_argument&) { rejected = true; }
        CHECK(rejected);
    }
}

void ruleset_tags_cannot_silently_truncate() {
    ClassicRulesetSpec spec{}; spec.custom_rules_tag.assign(65535, 'a');
    const auto first = compute_classic_ruleset_crc32(spec);
    spec.custom_rules_tag.back() = 'b'; CHECK(compute_classic_ruleset_crc32(spec) != first);
    spec.custom_rules_tag.push_back('c');
    bool rejected = false;
    try { static_cast<void>(compute_classic_ruleset_crc32(spec)); }
    catch (const std::length_error&) { rejected = true; }
    CHECK(rejected);
}

void catchup_missing_callbacks_and_snapshot_hash() {
    ClassicNetSession host(7, config(), 1, players()); host.initialize_match(123, Simulation::bytes(123));
    const auto chunks = host.build_catchup_packets();
    ClassicNetSession peer(7, config(), 2, players()); peer.initialize_match();
    for (const auto& chunk : chunks) { CHECK(peer.receive_packet(chunk)); }
    Simulation target; target.value = 77;
    for (int missing = 0; missing < 4; ++missing) {
        auto a = target.adapter();
        switch (missing) {
            case 0: a.save_state = {}; break;
            case 1: a.load_state = {}; break;
            case 2: a.hash_state = {}; break;
            default: a.step_frame = {}; break;
        }
        CHECK(!peer.apply_catchup_and_fast_forward(a).ok);
        CHECK(target.value == 77u && peer.confirmed_frame() == 0u && peer.has_complete_catchup());
    }
    CHECK(peer.apply_catchup_and_fast_forward(target.adapter(), 123).ok && target.value == 123u);
    host.initialize_match(124, Simulation::bytes(123));
    for (const auto& chunk : host.build_catchup_packets()) { CHECK(peer.receive_packet(chunk)); }
    target.value = 77;
    CHECK(!peer.apply_catchup_and_fast_forward(target.adapter()).ok); CHECK(target.value == 77u);
    CHECK(!peer.try_advance_lockstep(target.adapter()).advanced);
}

void catchup_remains_paused_across_disconnects() {
    ClassicNetSession host(7, config(), 1, players()); host.initialize_match(0, Simulation::bytes(0));
    ClassicNetSession peer(7, config(), 2, players()); peer.initialize_match();
    for (const auto& chunk : host.build_catchup_packets()) { CHECK(peer.receive_packet(chunk)); }
    CHECK(peer.status() == ClassicSessionStatus::catching_up);
    CHECK(peer.mark_participant_disconnected(1)); CHECK(peer.mark_participant_reconnected(1));
    CHECK(peer.status() == ClassicSessionStatus::catching_up);
    CHECK(peer.submit_input_for_frame(0, 1, {})); CHECK(peer.submit_input_for_frame(0, 2, {}));
    Simulation sim; CHECK(!peer.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(peer.apply_catchup_and_fast_forward(sim.adapter()).ok);
    CHECK(peer.status() == ClassicSessionStatus::running);
}

void runtime_routing_context() {
    MatchRuntimeState state{};
    state.session.current.field.side = 11;
    state.session.current.field.ball_owner = 14;
    auto ctx = make_coop_routing_context(state);
    CHECK(ctx.active_possession_side == 11u && ctx.ball_owner_id == 14u && ctx.controlled_defender_id == 255u);
    state.flight_defenders = {3};
    ctx = make_coop_routing_context(state); CHECK(ctx.controlled_defender_id == 3u);
    state.session.phase = FieldSessionPhase::restart_options;
    CHECK(make_coop_routing_context(state).team_wide_menu_active);
    state.session.phase = FieldSessionPhase::kickoff_control_pending;
    CHECK(make_coop_routing_context(state).team_wide_menu_active);
}

void catchup_preserves_input_delay_buffers() {
    auto c = config(); c.input_delay_frames = 2;
    ClassicNetSession host(7, c, 1, players()); host.initialize_match(0, Simulation::bytes(0));
    ClassicNetSession peer(7, c, 2, players()); peer.initialize_match(0, Simulation::bytes(0));
    for (const auto& p : host.build_catchup_packets()) { CHECK(peer.receive_packet(p)); }
    Simulation sim; CHECK(peer.apply_catchup_and_fast_forward(sim.adapter()).ok);
    CHECK(peer.try_advance_lockstep(sim.adapter()).advanced);
    CHECK(peer.try_advance_lockstep(sim.adapter()).advanced);

    // A later reconnect needs already submitted future inputs and a way to fill local delay holes.
    ClassicNetSession later(7, c, 1, players()); Simulation source;
    later.initialize_match(0, Simulation::bytes(0));
    for (std::uint32_t f = 0; f < 6; ++f) {
        CHECK(later.submit_input_for_frame(f + 2u, 1, {1, 0}));
        if (f < 4) { CHECK(later.submit_input_for_frame(f + 2u, 2, {2, 0})); }
        CHECK(later.try_advance_lockstep(source.adapter()).advanced);
    }
    ClassicNetSession reconnected(7, c, 2, players()); reconnected.initialize_match();
    Simulation target;
    for (const auto& p : later.build_catchup_packets()) { CHECK(reconnected.receive_packet(p)); }
    CHECK(reconnected.apply_catchup_and_fast_forward(target.adapter(), source.value).ok);
    auto local = reconnected.submit_local_input({2, 0}); CHECK(local.has_value());
    ClassicFrameInputPayload input{}; CHECK(decode_frame_input_payload(local->payload, input));
    CHECK(input.frame == 6u);
    CHECK(reconnected.try_advance_lockstep(target.adapter()).waiting_for_input);
    local = reconnected.submit_local_input({2, 0}); CHECK(local.has_value());
    CHECK(decode_frame_input_payload(local->payload, input)); CHECK(input.frame == 7u);
    CHECK(reconnected.try_advance_lockstep(target.adapter()).waiting_for_input);
    local = reconnected.submit_local_input({2, 0}); CHECK(local.has_value());
    CHECK(decode_frame_input_payload(local->payload, input)); CHECK(input.frame == 8u);
    CHECK(reconnected.try_advance_lockstep(target.adapter()).advanced);
    local = reconnected.submit_local_input({2, 0}); CHECK(local.has_value());
    CHECK(decode_frame_input_payload(local->payload, input)); CHECK(input.frame == 9u);
    CHECK(reconnected.try_advance_lockstep(target.adapter()).advanced);
}

void catchup_retains_connection_history() {
    auto c = config(); c.disconnect_policy = ClassicDisconnectPolicy::neutral_fallback;
    auto roster = players();
    roster.push_back({3, "mate", ClassicTeamSide::home, ClassicParticipantRole::teammate, 8, true, true, 0});
    ClassicNetSession host(7, c, 1, roster); Simulation source; host.initialize_match(0, Simulation::bytes(0));
    CHECK(host.submit_input_for_frame(0, 1, {1, 1})); CHECK(host.submit_input_for_frame(0, 2, {2, 2}));
    CHECK(host.submit_input_for_frame(0, 3, {4, 4})); CHECK(host.try_advance_lockstep(source.adapter()).advanced);
    CHECK(source.value == 44u);
    CHECK(host.mark_participant_disconnected(3));
    CHECK(host.submit_input_for_frame(1, 1, {1, 0})); CHECK(host.submit_input_for_frame(1, 2, {2, 0}));
    CHECK(host.try_advance_lockstep(source.adapter()).advanced);
    CHECK(source.value == 1460u); // Captain takes over the disconnected teammate's footballer.
    CHECK(host.mark_participant_reconnected(3));
    CHECK(host.submit_input_for_frame(2, 1, {1, 0})); CHECK(host.submit_input_for_frame(2, 2, {2, 0}));
    CHECK(host.submit_input_for_frame(2, 3, {4, 0})); CHECK(host.try_advance_lockstep(source.adapter()).advanced);
    CHECK(host.mark_participant_disconnected(2));
    codec(host.export_input_journal(), serialize_input_journal, deserialize_input_journal);
    ClassicNetSession peer(7, c, 1, roster); peer.initialize_match(); Simulation target;
    for (const auto& p : host.build_catchup_packets()) { CHECK(peer.receive_packet(p)); }
    CHECK(peer.apply_catchup_and_fast_forward(target.adapter(), source.value).ok);
    CHECK(target.value == source.value);
}

void neutral_disconnect_replays_speculative_frames() {
    auto c = config(); c.rollback_enabled = true; c.disconnect_policy = ClassicDisconnectPolicy::neutral_fallback;
    ClassicNetSession s(7, c, 1, players()); s.initialize_match(0, Simulation::bytes(0)); Simulation sim;
    CHECK(s.submit_input_for_frame(0, 2, {2, 2})); CHECK(s.step_rollback_frame(sim.adapter()).advanced);
    CHECK(sim.value == 20u);
    CHECK(s.mark_participant_disconnected(2)); CHECK(s.submit_input_for_frame(0, 1, {}));
    CHECK(s.step_rollback_frame(sim.adapter()).rolled_back);
    CHECK(s.journal().frames[0].inputs[1].buttons.held == 0u);
    CHECK(s.export_input_journal(1).base_snapshot_bytes == Simulation::bytes(0));
}

void catchup_accepts_late_future_bundles() {
    for (const bool rollback : {false, true}) {
        auto c = config(); c.input_delay_frames = 2; c.rollback_enabled = rollback;
        ClassicNetSession host(7, c, 1, players()); Simulation source;
        host.initialize_match(0, Simulation::bytes(0));
        for (std::uint32_t f = 0; f < 6; ++f) {
            CHECK(host.submit_input_for_frame(f + 2u, 1, {1, 0}));
            if (f < 4) { CHECK(host.submit_input_for_frame(f + 2u, 2, {2, 0})); }
            CHECK(host.try_advance_lockstep(source.adapter()).advanced);
        }
        const auto transfer = host.build_catchup_packets();
        ClassicNetSession peer(7, c, 2, players()); peer.initialize_match(); Simulation target;
        for (const auto& p : transfer) {
            if (p.type == ClassicPacketType::catchup_snapshot) { CHECK(peer.receive_packet(p)); }
        }
        CHECK(peer.apply_catchup_and_fast_forward(target.adapter(), source.value).ok);
        for (const auto& p : transfer) {
            if (p.type == ClassicPacketType::frame_bundle) { CHECK(peer.receive_packet(p)); }
        }
        CHECK(peer.submit_input_for_frame(6, 2, {2, 0}));
        CHECK(peer.submit_input_for_frame(7, 2, {2, 0}));
        CHECK(peer.submit_input_for_frame(8, 2, {2, 0}));
        CHECK(peer.can_advance_confirmed_frame());
        CHECK(peer.step_rollback_frame(target.adapter()).advanced);
    }
}

} // namespace

int main() {
    struct Test { const char* name; void (*run)(); };
    const Test tests[]{
        {"CRC and ruleset fingerprints", crc_and_rulesets},
        {"invite codes and corruption", invite_codes},
        {"handshake agreement", handshake_agreement},
        {"configuration boundaries", config_validation},
        {"all payload codecs and atomic decode", all_payload_codecs},
        {"malformed payload rejection", malformed_payloads},
        {"wire framing, streaming and CRC", wire_framing},
        {"lobby lifecycle and spectators", lobby_lifecycle_and_spectators},
        {"matchmaking FIFO and compatibility", matchmaking_fifo_and_compatibility},
        {"co-op controller routing", coop_routing},
        {"lockstep delay and spectators", lockstep_delay_and_redundancy},
        {"atomic frame input rejection", atomic_frame_input_rejection},
        {"atomic frame bundle rejection", atomic_bundle_rejection},
        {"rollback correction and bounded window", rollback_correction_and_window},
        {"prediction uses only preceding inputs", rollback_prediction_uses_prior_frame},
        {"failed rollback preserves correction", rollback_load_failure_keeps_correction},
        {"prediction hits and zero rollback window", rollback_prediction_hit_and_zero_window},
        {"disconnect policies and desync hashes", disconnect_and_hashes},
        {"journal serialization and catchup", journal_and_catchup},
        {"malformed session packets", malformed_session_packets},
        {"malformed rosters and journal structure", malformed_rosters_and_journals},
        {"input history validation", input_history_validation},
        {"participant ID reuse after churn", participant_id_churn},
        {"matchmaking simulation agreement", matchmaking_simulation_settings},
        {"inactive sessions and missing adapters", inactive_sessions_and_missing_adapters},
        {"atomic catchup retransmission", catchup_retransmission_is_atomic},
        {"catchup agreement and failure restoration", catchup_agreement_and_failure_restoration},
        {"catchup metadata and chunk limits", catchup_metadata_and_chunk_count},
        {"long lockstep and rollback comparison", long_running_lockstep_and_rollback_agree},
        {"redundant packets recover dropped inputs", redundant_packets_recover_loss},
        {"sixteen participant lockstep", sixteen_participant_lockstep},
        {"constructor configuration and roster validation", direct_constructor_validation},
        {"ruleset tags reject silent truncation", ruleset_tags_cannot_silently_truncate},
        {"catchup callbacks and snapshot integrity", catchup_missing_callbacks_and_snapshot_hash},
        {"catchup stays paused across disconnects", catchup_remains_paused_across_disconnects},
        {"runtime state routing context", runtime_routing_context},
        {"catchup preserves delayed input buffers", catchup_preserves_input_delay_buffers},
        {"catchup retains connection history", catchup_retains_connection_history},
        {"neutral disconnect replays speculative frames", neutral_disconnect_replays_speculative_frames},
        {"catchup accepts late future inputs", catchup_accepts_late_future_bundles}
    };
    std::size_t failed = 0;
    for (const auto& test : tests) {
        try { test.run(); std::cout << "PASS " << test.name << '\n'; }
        catch (const std::exception& e) { ++failed; std::cerr << "FAIL " << test.name << ": " << e.what() << '\n'; }
    }
    std::cout << (std::size(tests) - failed) << '/' << std::size(tests)
              << " tests passed; " << checks << " checks; " << failed << " failures\n";
    return failed == 0u ? 0 : 1;
}
