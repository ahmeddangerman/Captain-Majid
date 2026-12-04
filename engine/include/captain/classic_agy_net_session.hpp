#pragma once

#include "captain/match_client.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace captain {

inline constexpr std::uint16_t kClassicNetProtocolVersion = 1u;
inline constexpr std::array<char, 4> kClassicNetMagic{'C', 'M', 'J', 'N'};
inline constexpr std::array<char, 4> kClassicJournalMagic{'C', 'M', 'J', 'J'};
inline constexpr std::size_t kClassicNetHeaderSize = 24u;
inline constexpr std::size_t kClassicNetTrailerSize = 4u;
inline constexpr std::size_t kClassicNetMaxPayloadBytes = 65536u;
inline constexpr std::size_t kClassicNetMaxJournalChunkBytes = 32768u;
inline constexpr std::uint8_t kClassicNetMaxInputDelayFrames = 8u;
inline constexpr std::uint8_t kClassicNetMaxRollbackFrames = 16u;
inline constexpr std::uint8_t kClassicNetMaxParticipants = 16u;
inline constexpr std::uint8_t kClassicNetMaxRedundantInputs = 8u;

enum class ClassicMatchMode : std::uint8_t {
    classic_original = 0,
    classic_story = 1,
    classic_hard = 2,
    rebirth_mod = 3
};

enum class ClassicDifficulty : std::uint8_t {
    original = 0,
    story = 1,
    hard = 2
};

enum class ClassicAspectPolicy : std::uint8_t {
    neutral = 0,
    strict_4_3 = 1,
    strict_16_9 = 2
};

enum class ClassicTeamSide : std::uint8_t {
    home = 0,
    away = 11,
    spectator = 255
};

enum class ClassicParticipantRole : std::uint8_t {
    captain = 0,
    teammate = 1,
    spectator = 2
};

enum class ClassicDisconnectPolicy : std::uint8_t {
    pause_match = 0,
    neutral_fallback = 1
};

enum class ClassicPacketType : std::uint8_t {
    hello_request = 1,
    hello_accept = 2,
    hello_reject = 3,
    lobby_state = 4,
    ready_toggle = 5,
    match_start = 6,
    frame_input = 7,
    frame_bundle = 8,
    state_hash_report = 9,
    desync_alert = 10,
    catchup_request = 11,
    catchup_snapshot = 12,
    disconnect_notice = 13,
    ping = 14,
    pong = 15
};

enum class ClassicWireStatus : std::uint8_t {
    ok = 0,
    incomplete = 1,
    bad_magic = 2,
    unsupported_version = 3,
    unknown_packet_type = 4,
    payload_too_large = 5,
    truncated = 6,
    crc_mismatch = 7,
    malformed_payload = 8
};

enum class ClassicRejectReason : std::uint8_t {
    none = 0,
    protocol_version_mismatch = 1,
    engine_build_mismatch = 2,
    ruleset_mismatch = 3,
    mod_pack_mismatch = 4,
    mode_or_difficulty_mismatch = 5,
    rng_seed_mismatch = 6,
    aspect_policy_mismatch = 7,
    invalid_input_delay = 8,
    input_delay_mismatch = 9,
    invalid_invite_code = 10,
    lobby_not_found = 11,
    lobby_full = 12,
    spectators_full = 13,
    match_already_started = 14,
    role_not_permitted = 15,
    duplicate_participant = 16,
    malformed_request = 17,
    invalid_session_config = 18
};

enum class ClassicSessionStatus : std::uint8_t {
    lobby_waiting = 0,
    ready_to_start = 1,
    running = 2,
    paused_waiting_input = 3,
    paused_disconnect = 4,
    catching_up = 5,
    desynced = 6,
    finished = 7
};

enum class ClassicMatchmakingTeamPref : std::uint8_t {
    any = 0,
    home_only = 1,
    away_only = 2
};

// Standard IEEE 802.3 CRC32 used across packet framing, ruleset fingerprints, and state hashing.
std::uint32_t classic_net_crc32(const std::uint8_t* data, std::size_t size) noexcept;
std::uint32_t classic_net_crc32(const std::vector<std::uint8_t>& bytes) noexcept;
std::uint32_t classic_net_crc32(std::string_view text) noexcept;

// Canonical descriptor used to compute a deterministic ruleset_crc32 matching Classic/Rebirth logic rulesets.
struct ClassicRulesetSpec {
    ClassicMatchMode mode = ClassicMatchMode::classic_original;
    ClassicDifficulty difficulty = ClassicDifficulty::original;
    std::uint8_t stage_id = 0;
    std::uint8_t opponent_team = 3;
    std::uint16_t half_clock_ticks = 180;
    std::uint16_t extra_time_clock_ticks = 90;
    std::uint8_t tiebreaker_rule = 0;
    bool special_moves_enabled = true;
    std::uint16_t stamina_multiplier_bps = 10000;
    std::uint16_t ai_aggression_bps = 10000;
    std::string custom_rules_tag{};
};

// Throws std::length_error if the custom tag exceeds the 16-bit wire string length.
std::uint32_t compute_classic_ruleset_crc32(const ClassicRulesetSpec& spec);

// Deterministic Crockford Base32 invite code ("CMJ-XXXX-XXXX", excluding I/L/O/U from generation)
// embedding a 30-bit room token and a 10-bit CRC integrity check.
std::string generate_classic_invite_code(std::uint32_t token, std::uint16_t salt = 0);

struct ClassicInviteCodeResult {
    bool valid = false;
    std::uint32_t token = 0;
    std::string canonical_code{};
    ClassicRejectReason reject_reason = ClassicRejectReason::invalid_invite_code;
};

ClassicInviteCodeResult validate_classic_invite_code(
    std::string_view code,
    bool allow_crockford_aliases = true);

struct ClassicSessionConfig {
    std::uint16_t protocol_version = kClassicNetProtocolVersion;
    std::string engine_build_id = "captain-classic-v1";
    ClassicMatchMode mode = ClassicMatchMode::classic_original;
    ClassicDifficulty difficulty = ClassicDifficulty::original;
    std::uint32_t ruleset_crc32 = 0;
    std::uint32_t mod_pack_crc32 = 0;
    std::uint32_t rng_seed = 0;
    ClassicAspectPolicy aspect_policy = ClassicAspectPolicy::neutral;
    std::uint8_t input_delay_frames = 2;
    bool prefill_initial_delay_inputs = true;
    bool rollback_enabled = false;
    std::uint8_t max_rollback_frames = 8;
    std::uint16_t hash_interval_frames = 15;
    std::uint8_t max_players_per_team = 3;
    std::uint8_t max_spectators = 4;
    ClassicDisconnectPolicy disconnect_policy = ClassicDisconnectPolicy::pause_match;
    bool captain_controls_team_menus = true;
};

struct ClassicHandshakeRequest {
    std::uint16_t protocol_version = kClassicNetProtocolVersion;
    std::string engine_build_id = "captain-classic-v1";
    ClassicMatchMode mode = ClassicMatchMode::classic_original;
    ClassicDifficulty difficulty = ClassicDifficulty::original;
    std::uint32_t ruleset_crc32 = 0;
    std::uint32_t mod_pack_crc32 = 0;
    std::optional<std::uint32_t> expected_rng_seed{};
    ClassicAspectPolicy aspect_policy = ClassicAspectPolicy::neutral;
    std::uint8_t input_delay_frames = 2;
    std::string invite_code{};
    std::string participant_tag = "peer";
    ClassicTeamSide requested_side = ClassicTeamSide::away;
    ClassicParticipantRole requested_role = ClassicParticipantRole::captain;
    std::uint16_t requested_slot_mask = 0x07FFu;
};

ClassicRejectReason validate_session_config(const ClassicSessionConfig& config) noexcept;
ClassicRejectReason check_handshake_compatibility(
    const ClassicSessionConfig& host,
    const ClassicHandshakeRequest& request) noexcept;
const char* classic_reject_reason_name(ClassicRejectReason reason) noexcept;
const char* classic_wire_status_name(ClassicWireStatus status) noexcept;

struct ClassicParticipantSlot {
    std::uint8_t participant_id = 0;
    std::string participant_tag{};
    ClassicTeamSide side = ClassicTeamSide::home;
    ClassicParticipantRole role = ClassicParticipantRole::captain;
    std::uint16_t assigned_slot_mask = 0x07FFu;
    bool connected = true;
    bool ready = false;
    std::uint32_t disconnected_at_frame = 0;
};

struct ClassicWirePacket {
    std::uint16_t protocol_version = kClassicNetProtocolVersion;
    ClassicPacketType type = ClassicPacketType::ping;
    std::uint8_t flags = 0;
    std::uint64_t session_id = 0;
    std::uint32_t packet_seq = 0;
    std::vector<std::uint8_t> payload{};
};

struct ClassicWireDecodeResult {
    ClassicWireStatus status = ClassicWireStatus::malformed_payload;
    ClassicWirePacket packet{};
    std::size_t bytes_consumed = 0;
    std::string diagnostic{};

    bool ok() const noexcept { return status == ClassicWireStatus::ok; }
};

std::vector<std::uint8_t> encode_classic_wire_packet(const ClassicWirePacket& packet);
ClassicWireDecodeResult decode_classic_wire_packet(const std::uint8_t* data, std::size_t size) noexcept;
ClassicWireDecodeResult decode_classic_wire_packet(const std::vector<std::uint8_t>& bytes) noexcept;
ClassicWireDecodeResult extract_classic_wire_packet(std::vector<std::uint8_t>& rx_buffer) noexcept;

struct ClassicHelloAcceptPayload {
    std::uint64_t session_id = 0;
    std::uint8_t assigned_participant_id = 0;
    ClassicTeamSide assigned_side = ClassicTeamSide::home;
    ClassicParticipantRole assigned_role = ClassicParticipantRole::captain;
    std::uint16_t assigned_slot_mask = 0x07FFu;
    ClassicSessionConfig confirmed_config{};
    std::vector<ClassicParticipantSlot> participants{};
};

struct ClassicHelloRejectPayload {
    ClassicRejectReason reason = ClassicRejectReason::malformed_request;
    std::string diagnostic{};
};

struct ClassicLobbyStatePayload {
    bool started = false;
    std::string invite_code{};
    std::vector<ClassicParticipantSlot> participants{};
};

struct ClassicReadyTogglePayload {
    std::uint8_t participant_id = 0;
    bool ready = false;
};

struct ClassicMatchStartPayload {
    std::uint32_t rng_seed = 0;
    std::uint32_t ruleset_crc32 = 0;
    std::uint32_t mod_pack_crc32 = 0;
    std::uint32_t initial_state_hash_crc32 = 0;
    std::vector<ClassicParticipantSlot> participants{};
};

struct ClassicFrameInputSample {
    std::uint32_t frame = 0;
    ClientButtonSample buttons{};
};

struct ClassicFrameInputPayload {
    std::uint8_t participant_id = 0;
    std::uint32_t frame = 0;
    ClientButtonSample buttons{};
    std::vector<ClassicFrameInputSample> redundant_history{};
};

struct ClassicParticipantFrameInput {
    std::uint8_t participant_id = 0;
    ClientButtonSample buttons{};
};

struct ClassicFrameBundlePayload {
    std::uint32_t frame = 0;
    bool authoritative_confirm = true;
    std::vector<ClassicParticipantFrameInput> inputs{};
};

struct ClassicStateHashReportPayload {
    std::uint32_t frame = 0;
    std::uint8_t participant_id = 0;
    std::uint32_t state_hash_crc32 = 0;
};

struct ClassicDesyncAlertPayload {
    std::uint32_t frame = 0;
    std::uint8_t reporting_participant_id = 0;
    std::uint8_t offending_participant_id = 0;
    std::uint32_t expected_hash_crc32 = 0;
    std::uint32_t actual_hash_crc32 = 0;
};

struct ClassicCatchupRequestPayload {
    std::uint8_t participant_id = 0;
    std::uint32_t from_frame = 0;
};

struct ClassicCatchupSnapshotPayload {
    std::uint32_t transfer_id = 0;
    std::uint16_t chunk_index = 0;
    std::uint16_t total_chunks = 1;
    std::uint32_t base_frame = 0;
    std::uint32_t target_frame = 0;
    std::uint32_t snapshot_hash_crc32 = 0;
    std::vector<std::uint8_t> payload_bytes{};
};

struct ClassicDisconnectNoticePayload {
    std::uint8_t participant_id = 0;
    std::uint32_t at_frame = 0;
    std::uint8_t reason_code = 0;
};

struct ClassicPingPongPayload {
    std::uint32_t nonce = 0;
    std::uint64_t timestamp_ms = 0;
};

std::vector<std::uint8_t> encode_hello_request_payload(const ClassicHandshakeRequest& payload);
bool decode_hello_request_payload(const std::vector<std::uint8_t>& bytes, ClassicHandshakeRequest& out) noexcept;

std::vector<std::uint8_t> encode_hello_accept_payload(const ClassicHelloAcceptPayload& payload);
bool decode_hello_accept_payload(const std::vector<std::uint8_t>& bytes, ClassicHelloAcceptPayload& out) noexcept;

std::vector<std::uint8_t> encode_hello_reject_payload(const ClassicHelloRejectPayload& payload);
bool decode_hello_reject_payload(const std::vector<std::uint8_t>& bytes, ClassicHelloRejectPayload& out) noexcept;

std::vector<std::uint8_t> encode_lobby_state_payload(const ClassicLobbyStatePayload& payload);
bool decode_lobby_state_payload(const std::vector<std::uint8_t>& bytes, ClassicLobbyStatePayload& out) noexcept;

std::vector<std::uint8_t> encode_ready_toggle_payload(const ClassicReadyTogglePayload& payload);
bool decode_ready_toggle_payload(const std::vector<std::uint8_t>& bytes, ClassicReadyTogglePayload& out) noexcept;

std::vector<std::uint8_t> encode_match_start_payload(const ClassicMatchStartPayload& payload);
bool decode_match_start_payload(const std::vector<std::uint8_t>& bytes, ClassicMatchStartPayload& out) noexcept;

std::vector<std::uint8_t> encode_frame_input_payload(const ClassicFrameInputPayload& payload);
bool decode_frame_input_payload(const std::vector<std::uint8_t>& bytes, ClassicFrameInputPayload& out) noexcept;

std::vector<std::uint8_t> encode_frame_bundle_payload(const ClassicFrameBundlePayload& payload);
bool decode_frame_bundle_payload(const std::vector<std::uint8_t>& bytes, ClassicFrameBundlePayload& out) noexcept;

std::vector<std::uint8_t> encode_state_hash_report_payload(const ClassicStateHashReportPayload& payload);
bool decode_state_hash_report_payload(const std::vector<std::uint8_t>& bytes, ClassicStateHashReportPayload& out) noexcept;

std::vector<std::uint8_t> encode_desync_alert_payload(const ClassicDesyncAlertPayload& payload);
bool decode_desync_alert_payload(const std::vector<std::uint8_t>& bytes, ClassicDesyncAlertPayload& out) noexcept;

std::vector<std::uint8_t> encode_catchup_request_payload(const ClassicCatchupRequestPayload& payload);
bool decode_catchup_request_payload(const std::vector<std::uint8_t>& bytes, ClassicCatchupRequestPayload& out) noexcept;

std::vector<std::uint8_t> encode_catchup_snapshot_payload(const ClassicCatchupSnapshotPayload& payload);
bool decode_catchup_snapshot_payload(const std::vector<std::uint8_t>& bytes, ClassicCatchupSnapshotPayload& out) noexcept;

std::vector<std::uint8_t> encode_disconnect_notice_payload(const ClassicDisconnectNoticePayload& payload);
bool decode_disconnect_notice_payload(const std::vector<std::uint8_t>& bytes, ClassicDisconnectNoticePayload& out) noexcept;

std::vector<std::uint8_t> encode_ping_pong_payload(const ClassicPingPongPayload& payload);
bool decode_ping_pong_payload(const std::vector<std::uint8_t>& bytes, ClassicPingPongPayload& out) noexcept;

// Decoupled co-op input routing context derived from match state (team possession, carrier, defender, menu state).
struct ClassicCoopRoutingContext {
    std::uint8_t active_possession_side = 0; // 0 = home, 11 = away
    std::uint8_t ball_owner_id = 3;          // 0..21 or 255 if loose/none
    std::uint8_t controlled_defender_id = 14;// 0..21 or 255 if none
    bool team_wide_menu_active = false;      // True during kickoff, tactics, and restart options
};

ClassicCoopRoutingContext make_coop_routing_context(const MatchRuntimeState& state) noexcept;

struct ClassicRoutedFrameInputs {
    std::uint32_t frame = 0;
    ClientButtonSample home{};
    ClientButtonSample away{};
    std::uint8_t home_controller_id = 0;
    std::uint8_t away_controller_id = 0;
    std::array<ClientButtonSample, 22> player_inputs{};
    std::array<std::uint8_t, 22> player_controller_ids{};
};

// Routes participant samples onto team home/away inputs and individual footballer slots 0..21.
// Spectators never receive controller priority; disconnected or unmapped slots fall back to the team captain.
ClassicRoutedFrameInputs route_classic_coop_inputs(
    std::uint32_t frame,
    const std::vector<ClassicParticipantSlot>& participants,
    const std::vector<ClassicParticipantFrameInput>& participant_samples,
    const ClassicCoopRoutingContext& context,
    bool captain_controls_team_menus = true) noexcept;

struct ClassicLobbyRoom {
    std::uint64_t session_id = 0;
    std::string invite_code{};
    ClassicSessionConfig config{};
    std::vector<ClassicParticipantSlot> participants{};
    bool started = false;
    std::uint8_t next_participant_id = 1;
};

struct ClassicLobbyCreateResult {
    bool accepted = false;
    ClassicRejectReason reject_reason = ClassicRejectReason::none;
    std::uint8_t assigned_participant_id = 0;
    ClassicLobbyRoom room{};
};

struct ClassicLobbyJoinResult {
    bool accepted = false;
    ClassicRejectReason reject_reason = ClassicRejectReason::none;
    std::uint64_t session_id = 0;
    std::uint8_t assigned_participant_id = 0;
    ClassicWirePacket response_packet{};
    std::optional<ClassicLobbyRoom> room{};
};

struct ClassicLobbyStartResult {
    bool started = false;
    ClassicRejectReason reject_reason = ClassicRejectReason::none;
    ClassicWirePacket match_start_packet{};
};

struct ClassicMatchmakingTicket {
    std::uint64_t ticket_id = 0;
    std::string peer_tag = "peer";
    ClassicSessionConfig config{};
    ClassicMatchmakingTeamPref team_preference = ClassicMatchmakingTeamPref::any;
    std::uint8_t desired_players_per_team = 1;
    std::uint16_t requested_slot_mask = 0x07FFu;
};

struct ClassicMatchmakingEnqueueResult {
    bool enqueued = false;
    ClassicRejectReason reject_reason = ClassicRejectReason::none;
    std::uint64_t ticket_id = 0;
};

// Coordinates invited lobbies (with Crockford Base32 invite codes) and strict compatibility-matched random queues.
class ClassicLobbyCoordinator {
public:
    explicit ClassicLobbyCoordinator(std::uint64_t seed = 0x434D4A31ULL) noexcept;

    ClassicLobbyCreateResult create_invited_lobby(
        const ClassicSessionConfig& host_config,
        std::string host_tag = "host",
        std::uint16_t host_slot_mask = 0x07FFu);

    ClassicLobbyJoinResult join_invited_lobby(
        std::string_view invite_code,
        const ClassicHandshakeRequest& request);

    bool leave_lobby(std::uint64_t session_id, std::uint8_t participant_id);
    bool set_participant_ready(std::uint64_t session_id, std::uint8_t participant_id, bool ready);

    ClassicLobbyStartResult start_lobby_match(
        std::uint64_t session_id,
        std::uint32_t initial_state_hash_crc32 = 0);

    ClassicMatchmakingEnqueueResult enqueue_random_match(const ClassicMatchmakingTicket& ticket);
    bool cancel_random_match(std::uint64_t ticket_id);

    // Pairs FIFO waiting tickets with identical session configurations and desired team sizes.
    // A shared zero RNG seed is assigned by the coordinator when creating the room.
    std::vector<ClassicLobbyRoom> process_random_matchmaking();

    const ClassicLobbyRoom* find_lobby(std::uint64_t session_id) const noexcept;
    const ClassicLobbyRoom* find_lobby_by_code(std::string_view invite_code) const noexcept;
    std::size_t queue_size() const noexcept { return queue_.size(); }
    std::size_t lobby_count() const noexcept { return rooms_.size(); }

private:
    std::uint64_t prng_state_ = 0;
    std::uint64_t next_session_id_ = 1;
    std::uint64_t next_ticket_id_ = 1;
    std::uint32_t next_invite_counter_ = 1;
    std::vector<ClassicLobbyRoom> rooms_{};
    std::vector<ClassicMatchmakingTicket> queue_{};

    std::uint32_t next_random_u32() noexcept;
};

struct ClassicFrameJournalEntry {
    std::uint32_t frame = 0;
    std::vector<ClassicParticipantFrameInput> inputs{};
    // Roster-index bits capture routing at this frame; 0xFFFF means every slot was connected.
    std::uint16_t connected_participant_mask = 0xFFFFu;
};

struct ClassicInputJournal {
    std::uint64_t session_id = 0;
    ClassicSessionConfig config{};
    std::uint32_t initial_state_hash_crc32 = 0;
    std::uint32_t base_frame = 0;
    std::uint32_t base_snapshot_hash_crc32 = 0;
    std::vector<std::uint8_t> base_snapshot_bytes{};
    std::vector<ClassicParticipantSlot> participants{};
    std::vector<ClassicFrameJournalEntry> frames{};
};

std::vector<std::uint8_t> serialize_input_journal(const ClassicInputJournal& journal);
bool deserialize_input_journal(const std::vector<std::uint8_t>& bytes, ClassicInputJournal& out) noexcept;

struct ClassicSimulationAdapter {
    std::function<std::vector<std::uint8_t>()> save_state{};
    std::function<bool(const std::vector<std::uint8_t>&)> load_state{};
    std::function<std::uint32_t()> hash_state{};
    std::function<void(std::uint32_t frame, const ClassicRoutedFrameInputs& inputs)> step_frame{};
    std::function<ClassicCoopRoutingContext()> routing_context{};
};

struct ClassicRollbackStats {
    std::uint64_t prediction_hits = 0;
    std::uint64_t rollback_count = 0;
    std::uint64_t rolled_back_frames_total = 0;
    std::uint32_t max_rollback_depth = 0;
};

struct ClassicDesyncInfo {
    bool detected = false;
    std::uint32_t frame = 0;
    std::uint8_t local_participant_id = 0;
    std::uint8_t remote_participant_id = 0;
    std::uint32_t local_hash_crc32 = 0;
    std::uint32_t remote_hash_crc32 = 0;
};

struct ClassicSessionStepOutcome {
    bool advanced = false;
    bool rolled_back = false;
    bool waiting_for_input = false;
    bool paused_disconnect = false;
    bool desynced = false;
    std::uint32_t frame_executed = 0;
    ClassicRoutedFrameInputs routed_inputs{};
};

struct ClassicCatchupApplyResult {
    bool ok = false;
    std::uint32_t applied_frames = 0;
    std::uint32_t final_frame = 0;
    std::uint32_t final_hash_crc32 = 0;
    std::string diagnostic{};
};

// Pure transport-agnostic deterministic lockstep/rollback session kernel for 2..16 participants
// (1v1, shared-team co-op, and live spectators) with periodic CRC32 desync detection and reconnect catch-up.
class ClassicNetSession {
public:
    // Throws std::invalid_argument for an invalid configuration/roster or an unknown local ID.
    ClassicNetSession(
        std::uint64_t session_id,
        ClassicSessionConfig config,
        std::uint8_t local_participant_id,
        std::vector<ClassicParticipantSlot> participants);

    void initialize_match(
        std::uint32_t initial_state_hash_crc32 = 0,
        std::vector<std::uint8_t> initial_snapshot_bytes = {});

    // Submits local player input for the next input frame (live_frame/cursor + input_delay_frames).
    // After catchup, fills missing local delayed inputs before allowing simulation to resume.
    // Returns std::nullopt when the local participant is a spectator.
    std::optional<ClassicWirePacket> submit_local_input(ClientButtonSample buttons);

    // Explicit frame submission (used locally or by tests). Rejects spectators, unknown IDs, or invalid pressed masks.
    bool submit_input_for_frame(std::uint32_t frame, std::uint8_t participant_id, ClientButtonSample buttons);

    // Processes an already-decoded wire packet atomically.
    bool receive_packet(const ClassicWirePacket& packet);

    // Decodes raw wire bytes with CRC32 verification and processes them atomically.
    ClassicWireDecodeResult receive_wire_bytes(const std::uint8_t* data, std::size_t size);
    ClassicWireDecodeResult receive_wire_bytes(const std::vector<std::uint8_t>& bytes);

    std::vector<ClassicWirePacket> drain_outgoing_packets();

    bool can_advance_confirmed_frame() const noexcept;
    ClassicSessionStepOutcome try_advance_lockstep(const ClassicSimulationAdapter& sim);
    ClassicSessionStepOutcome step_rollback_frame(const ClassicSimulationAdapter& sim);

    bool mark_participant_disconnected(std::uint8_t participant_id, std::uint8_t reason_code = 0);
    bool mark_participant_reconnected(std::uint8_t participant_id);

    ClassicWirePacket make_catchup_request(std::uint32_t from_frame = 0);

    ClassicInputJournal export_input_journal(
        std::uint32_t from_frame = 0,
        std::vector<std::uint8_t> base_snapshot_bytes = {},
        std::uint32_t base_snapshot_hash_crc32 = 0) const;

    // Throws std::length_error if the requested chunk size needs more than 65535 chunks.
    std::vector<ClassicWirePacket> build_catchup_packets(
        std::uint32_t from_frame = 0,
        std::size_t max_chunk_bytes = kClassicNetMaxJournalChunkBytes,
        std::vector<std::uint8_t> base_snapshot_bytes = {},
        std::uint32_t base_snapshot_hash_crc32 = 0);

    bool has_complete_catchup() const noexcept;

    ClassicCatchupApplyResult apply_catchup_and_fast_forward(
        const ClassicSimulationAdapter& sim,
        std::uint32_t expected_final_hash_crc32 = 0);

    // Explicitly records/verifies a checkpoint hash for frame (used when driving simulation manually).
    bool record_local_state_hash(std::uint32_t checkpoint_frame, std::uint32_t state_hash_crc32, bool emit_packet = true);

    std::uint64_t session_id() const noexcept { return session_id_; }
    std::uint8_t local_participant_id() const noexcept { return local_participant_id_; }
    ClassicSessionStatus status() const noexcept { return status_; }
    const ClassicSessionConfig& config() const noexcept { return config_; }
    const std::vector<ClassicParticipantSlot>& participants() const noexcept { return participants_; }
    std::uint32_t confirmed_frame() const noexcept { return confirmed_frame_; }
    std::uint32_t live_frame() const noexcept { return live_frame_; }
    std::uint32_t next_local_input_frame() const noexcept { return next_local_input_frame_; }
    std::uint32_t last_verified_hash_frame() const noexcept { return last_verified_hash_frame_; }
    std::optional<std::uint32_t> local_state_hash(std::uint32_t checkpoint_frame) const noexcept;
    const ClassicDesyncInfo& desync_info() const noexcept { return desync_info_; }
    const ClassicRollbackStats& rollback_stats() const noexcept { return rollback_stats_; }
    const ClassicInputJournal& journal() const noexcept { return journal_; }
    std::uint64_t last_ping_rtt_ms() const noexcept { return last_ping_rtt_ms_; }

private:
    struct ParticipantInputSlot {
        std::uint8_t participant_id = 0;
        bool confirmed = false;
        bool predicted = false;
        ClientButtonSample confirmed_buttons{};
        ClientButtonSample predicted_buttons{};
    };

    struct FrameSlot {
        std::uint32_t frame = 0;
        std::vector<ParticipantInputSlot> slots{};
    };

    struct SnapshotSlot {
        std::uint32_t frame = 0;
        std::uint32_t state_hash_crc32 = 0;
        std::vector<std::uint8_t> state_bytes{};
    };

    struct FrameHashRecord {
        std::uint32_t frame = 0;
        std::optional<std::uint32_t> local_hash{};
        std::vector<std::pair<std::uint8_t, std::uint32_t>> remote_hashes{};
    };

    struct CatchupAssembly {
        std::uint32_t transfer_id = 0;
        std::uint16_t total_chunks = 0;
        std::uint32_t base_frame = 0;
        std::uint32_t target_frame = 0;
        std::uint32_t snapshot_hash_crc32 = 0;
        std::vector<std::optional<std::vector<std::uint8_t>>> chunks{};
        bool complete = false;
        std::vector<std::uint8_t> assembled_bytes{};
    };

    std::uint64_t session_id_ = 0;
    ClassicSessionConfig config_{};
    std::uint8_t local_participant_id_ = 0;
    std::vector<ClassicParticipantSlot> participants_{};
    ClassicSessionStatus status_ = ClassicSessionStatus::lobby_waiting;

    std::uint32_t confirmed_frame_ = 0;
    std::uint32_t live_frame_ = 0;
    std::uint32_t next_local_input_frame_ = 0;
    std::optional<std::uint32_t> local_catchup_input_end_{};
    std::uint32_t next_packet_seq_ = 1;
    std::uint32_t next_transfer_id_ = 1;
    std::uint32_t initial_state_hash_crc32_ = 0;
    std::uint32_t last_verified_hash_frame_ = 0;
    std::uint64_t last_ping_rtt_ms_ = 0;

    std::vector<FrameSlot> frame_queue_{};
    std::vector<SnapshotSlot> snapshot_ring_{};
    std::vector<FrameHashRecord> hash_records_{};
    std::optional<std::uint32_t> pending_rollback_frame_{};
    std::vector<ClassicWirePacket> outgoing_{};
    ClassicDesyncInfo desync_info_{};
    ClassicRollbackStats rollback_stats_{};
    ClassicInputJournal journal_{};
    std::optional<CatchupAssembly> catchup_assembly_{};

    const ClassicParticipantSlot* find_participant(std::uint8_t participant_id) const noexcept;
    ClassicParticipantSlot* find_participant_mut(std::uint8_t participant_id) noexcept;
    FrameSlot& ensure_frame_slot(std::uint32_t frame);
    const FrameSlot* find_frame_slot(std::uint32_t frame) const noexcept;
    bool all_active_players_confirmed(const FrameSlot& slot) const noexcept;
    bool any_active_player_disconnected() const noexcept;
    void advance_local_catchup_cursor() noexcept;
    ClientButtonSample predict_input_for(std::uint8_t participant_id, std::uint32_t frame) const noexcept;
    bool can_apply_confirmed_input(
        std::uint32_t frame, std::uint8_t participant_id, ClientButtonSample buttons) const noexcept;
    bool apply_confirmed_input(std::uint32_t frame, std::uint8_t participant_id, ClientButtonSample buttons);
    void save_snapshot(std::uint32_t frame, std::uint32_t hash, std::vector<std::uint8_t> bytes);
    const SnapshotSlot* find_snapshot(std::uint32_t frame) const noexcept;
    void prune_confirmed_state(std::uint32_t up_to_frame);
    void commit_confirmed_frame_metadata(
        std::uint32_t frame,
        const std::vector<ClassicParticipantFrameInput>& inputs,
        std::uint32_t post_frame_hash);
    bool check_and_record_remote_hash(std::uint32_t frame, std::uint8_t participant_id, std::uint32_t hash);
    void emit_packet(ClassicPacketType type, std::vector<std::uint8_t> payload, std::uint8_t flags = 0);
    std::vector<ClassicParticipantFrameInput> gather_confirmed_inputs(const FrameSlot& slot) const;
    void apply_disconnect_policy_status() noexcept;
};

} // namespace captain
