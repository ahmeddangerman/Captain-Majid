#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>

namespace captain::online {

inline constexpr std::array<char, 8> kOnlineWireMagic{'C', 'M', 'J', 'N', 'E', 'T', '0', '1'};
inline constexpr std::array<char, 8> kOnlineTranscriptMagic{'C', 'M', 'J', 'N', 'L', 'O', 'G', '1'};
inline constexpr std::uint16_t kOnlineProtocolVersion = 1u;
inline constexpr std::uint16_t kOnlineTranscriptVersion = 1u;
inline constexpr std::size_t kOnlineWireHeaderSize = 32u;
inline constexpr std::size_t kOnlineWireTrailerSize = 8u;
inline constexpr std::size_t kOnlineMaxPayloadBytes = 512u;
inline constexpr std::size_t kOnlineMaxWirePacketBytes =
    kOnlineWireHeaderSize + kOnlineMaxPayloadBytes + kOnlineWireTrailerSize; // 552 bytes

inline constexpr std::uint8_t kOnlineMaxActiveSeats = 4u;
inline constexpr std::uint8_t kOnlineMaxSpectators = 4u;
inline constexpr std::uint8_t kOnlineMaxRoomParticipants = kOnlineMaxActiveSeats + kOnlineMaxSpectators;
inline constexpr std::uint8_t kOnlineMaxRedundantWindow = 8u;
inline constexpr std::uint8_t kOnlineMaxBundleFrames = 4u;
inline constexpr std::size_t kOnlineInputWindowCapacity = 64u;
inline constexpr std::size_t kOnlineChecksumRingCapacity = 32u;
inline constexpr std::size_t kOnlineOutgoingQueueCapacity = 8u;
inline constexpr std::size_t kOnlineMaxReconnectStateBytes = 256u;
inline constexpr std::size_t kOnlineSnapshotChunkDataBytes = 256u;
inline constexpr std::size_t kOnlineMaxSnapshotChunks = 16u;
inline constexpr std::size_t kOnlineMaxStreamingSnapshotBytes =
    kOnlineSnapshotChunkDataBytes * kOnlineMaxSnapshotChunks; // 4096 bytes
inline constexpr std::size_t kOnlineInviteCodeLength = 6u;
inline constexpr std::size_t kOnlineMaxTagBytes = 24u;
inline constexpr std::size_t kOnlineMaxRooms = 64u;
inline constexpr std::size_t kOnlineMaxRateLimitEntries = 32u;
inline constexpr std::size_t kOnlineMaxMatchmakingTickets = 64u;
inline constexpr std::size_t kOnlineMaxSimNodes = 8u;
inline constexpr std::size_t kOnlineSimLinkPoolCapacity = 512u;
inline constexpr std::size_t kOnlineMaxRollbackFrames = 16u;
inline constexpr std::size_t kOnlineMaxRollbackSnapshotBytes = 64u;
inline constexpr std::size_t kOnlineTranscriptMaxRecords = 256u;
inline constexpr std::uint8_t kOnlineMinStageId = 1u;
inline constexpr std::uint8_t kOnlineMaxStageId = 34u;

enum class OnlineMatchMode : std::uint8_t {
    classic_original = 0,
    rebirth_fx = 1
};

enum class OnlineModeFilter : std::uint8_t {
    any = 0,
    classic_original = 1,
    rebirth_fx = 2
};

enum class OnlineSeat : std::uint8_t {
    host = 0,
    guest = 1,
    coop_p3 = 2,
    coop_p4 = 3,
    spectator = 4,
    unassigned = 255
};

enum class OnlineTeamSide : std::uint8_t {
    home = 0,
    away = 1,
    spectator = 255
};

enum class OnlinePacketType : std::uint8_t {
    room_invite_query = 1,
    room_join_request = 2,
    room_join_response = 3,
    matchmaking_ticket = 4,
    redundant_input = 5,
    lockstep_bundle = 6,
    state_checksum = 7,
    desync_alert = 8,
    disconnect_notice = 9,
    reconnect_request = 10,
    reconnect_handoff = 11,
    ping = 12,
    pong = 13,
    snapshot_chunk = 14,
    host_migration = 15
};

enum class OnlineWireStatus : std::uint8_t {
    ok = 0,
    truncated = 1,
    bad_magic = 2,
    unsupported_version = 3,
    unknown_packet_type = 4,
    payload_too_large = 5,
    length_mismatch = 6,
    crc32_mismatch = 7,
    fnv64_mismatch = 8,
    malformed_payload = 9
};

enum class OnlineRoomRejectReason : std::uint8_t {
    none = 0,
    invalid_invite_code = 1,
    room_not_found = 2,
    room_full = 3,
    spectators_full = 4,
    seat_taken = 5,
    mode_mismatch = 6,
    ruleset_mismatch = 7,
    invalid_config = 8,
    duplicate_player = 9,
    match_already_started = 10,
    queue_full = 11,
    not_host = 12,
    invalid_stage = 13,
    not_all_ready = 14,
    invalid_lobby_state = 15,
    invite_expired = 16,
    rate_limited = 17
};

enum class OnlineLobbyState : std::uint8_t {
    waiting = 0,
    ready_check = 1,
    rules_locked = 2,
    in_match = 3,
    post_match_rematch = 4
};

enum class OnlineChunkStatus : std::uint8_t {
    accepted = 0,
    duplicate_ignored = 1,
    completed = 2,
    invalid_chunk = 3,
    generation_mismatch = 4,
    crc_mismatch = 5,
    length_mismatch = 6,
    already_complete = 7
};

enum class OnlineDisconnectReason : std::uint8_t {
    clean_leave = 0,
    timeout = 1,
    desync = 2,
    kicked = 3
};

enum class OnlineSessionPhase : std::uint8_t {
    waiting_for_players = 0,
    running = 1,
    paused_waiting_input = 2,
    paused_grace_reconnect = 3,
    desynced = 4,
    ended = 5
};

enum class OnlineSeatConnectionState : std::uint8_t {
    empty = 0,
    connected = 1,
    grace_window = 2,
    disconnected_final = 3
};

struct OnlineWireHeader {
    std::array<char, 8> magic{};
    std::uint16_t version = kOnlineProtocolVersion;
    OnlinePacketType type = OnlinePacketType::ping;
    std::uint8_t flags = 0;
    OnlineSeat sender_seat = OnlineSeat::unassigned;
    std::uint8_t reserved = 0;
    std::uint16_t payload_size = 0;
    std::uint64_t session_id = 0;
    std::uint32_t sequence = 0;
    std::uint32_t payload_crc32 = 0;
};
static_assert(sizeof(OnlineWireHeader) == kOnlineWireHeaderSize);
static_assert(std::is_trivially_copyable_v<OnlineWireHeader>);

struct OnlineWireFrame {
    std::array<std::uint8_t, kOnlineMaxWirePacketBytes> bytes{};
    std::uint16_t size = 0;
};
static_assert(sizeof(OnlineWireFrame) == 554u);
static_assert(std::is_trivially_copyable_v<OnlineWireFrame>);

struct OnlineDecodedPacket {
    OnlineWireHeader header{};
    std::array<std::uint8_t, kOnlineMaxPayloadBytes> payload{};
};
static_assert(sizeof(OnlineDecodedPacket) == 544u);
static_assert(std::is_trivially_copyable_v<OnlineDecodedPacket>);

struct OnlineInputButtons {
    std::uint8_t held = 0;
    std::uint8_t pressed = 0;
};
static_assert(sizeof(OnlineInputButtons) == 2u);
static_assert(std::is_trivially_copyable_v<OnlineInputButtons>);

struct OnlineRedundantInputPayload {
    std::uint32_t latest_frame = 0;
    std::uint32_t ack_confirmed_frame = 0;
    OnlineSeat sender_seat = OnlineSeat::host;
    std::uint8_t sample_count = 0;
    std::uint16_t reserved = 0;
    std::array<OnlineInputButtons, kOnlineMaxRedundantWindow> samples{}; // [0] = latest_frame, [i] = latest_frame - i
};
static_assert(sizeof(OnlineRedundantInputPayload) == 28u);
static_assert(std::is_trivially_copyable_v<OnlineRedundantInputPayload>);

struct OnlineBundleFrameRow {
    std::uint32_t frame = 0;
    std::uint8_t seat_mask = 0;
    std::uint8_t reserved[3]{};
    std::array<OnlineInputButtons, kOnlineMaxActiveSeats> seat_inputs{};
};
static_assert(sizeof(OnlineBundleFrameRow) == 16u);
static_assert(std::is_trivially_copyable_v<OnlineBundleFrameRow>);

struct OnlineLockstepBundlePayload {
    std::uint8_t frame_count = 0;
    std::uint8_t active_seat_mask = 0;
    std::uint16_t reserved = 0;
    std::array<OnlineBundleFrameRow, kOnlineMaxBundleFrames> frames{};
};
static_assert(sizeof(OnlineLockstepBundlePayload) == 68u);
static_assert(std::is_trivially_copyable_v<OnlineLockstepBundlePayload>);

struct OnlineStateChecksumPayload {
    std::uint32_t frame = 0;
    OnlineSeat sender_seat = OnlineSeat::host;
    std::uint8_t reserved[3]{};
    std::uint64_t state_checksum64 = 0;
    std::uint32_t input_digest32 = 0;
    std::uint32_t reserved2 = 0;
};
static_assert(sizeof(OnlineStateChecksumPayload) == 24u);
static_assert(std::is_trivially_copyable_v<OnlineStateChecksumPayload>);

struct DesyncReport {
    bool detected = false;
    OnlineSeat local_seat = OnlineSeat::host;
    OnlineSeat remote_seat = OnlineSeat::guest;
    std::uint8_t reserved = 0;
    std::uint32_t frame = 0;
    std::uint64_t local_checksum64 = 0;
    std::uint64_t remote_checksum64 = 0;
    std::uint32_t local_input_digest32 = 0;
    std::uint32_t remote_input_digest32 = 0;
};
static_assert(sizeof(DesyncReport) == 32u);
static_assert(std::is_trivially_copyable_v<DesyncReport>);

struct OnlineDisconnectPayload {
    OnlineSeat seat = OnlineSeat::unassigned;
    OnlineDisconnectReason reason = OnlineDisconnectReason::clean_leave;
    std::uint8_t allow_reconnect = 1;
    std::uint8_t reserved = 0;
    std::uint32_t at_frame = 0;
    std::uint32_t grace_window_frames = 0;
    std::uint32_t reconnect_token = 0;
};
static_assert(sizeof(OnlineDisconnectPayload) == 16u);
static_assert(std::is_trivially_copyable_v<OnlineDisconnectPayload>);

struct OnlineReconnectRequestPayload {
    OnlineSeat seat = OnlineSeat::unassigned;
    std::uint8_t reserved[3]{};
    std::uint32_t reconnect_token = 0;
    std::uint32_t last_confirmed_frame = 0;
    std::uint32_t client_nonce = 0;
};
static_assert(sizeof(OnlineReconnectRequestPayload) == 16u);
static_assert(std::is_trivially_copyable_v<OnlineReconnectRequestPayload>);

struct OnlineReconnectHandoffPayload {
    OnlineSeat seat = OnlineSeat::unassigned;
    std::uint8_t accepted = 0;
    std::uint8_t active_seat_mask = 0;
    std::uint8_t reserved = 0;
    std::uint32_t resume_frame = 0;
    std::uint32_t grace_deadline_frame = 0;
    std::uint32_t state_blob_size = 0;
    std::uint64_t state_checksum64 = 0;
    std::array<std::uint8_t, kOnlineMaxReconnectStateBytes> state_blob{};
};
static_assert(sizeof(OnlineReconnectHandoffPayload) == 280u);
static_assert(std::is_trivially_copyable_v<OnlineReconnectHandoffPayload>);

enum class OnlineQueueKind : std::uint8_t {
    random_matchmaking = 0,
    invited_private = 1
};

struct OnlinePingPongPayload {
    std::uint32_t nonce = 0;
    std::uint32_t reserved = 0;
    std::uint64_t timestamp_ms = 0;
};
static_assert(sizeof(OnlinePingPongPayload) == 16u);
static_assert(std::is_trivially_copyable_v<OnlinePingPongPayload>);

struct OnlineSnapshotChunkPayload {
    std::uint32_t generation = 0u;
    std::uint32_t snapshot_frame = 0u;
    std::uint32_t total_snapshot_bytes = 0u;
    std::uint32_t full_snapshot_crc32 = 0u;
    std::uint64_t full_state_checksum64 = 0u;
    std::uint32_t chunk_crc32 = 0u;
    std::uint16_t chunk_index = 0u;
    std::uint16_t total_chunks = 0u;
    std::uint16_t chunk_bytes = 0u;
    OnlineSeat target_seat = OnlineSeat::spectator;
    std::uint8_t active_seat_mask = 0u;
    std::array<std::uint8_t, kOnlineSnapshotChunkDataBytes> data{};
    std::uint32_t reserved = 0u;
};
static_assert(sizeof(OnlineSnapshotChunkPayload) == 296u);
static_assert(std::is_trivially_copyable_v<OnlineSnapshotChunkPayload>);

struct OnlineHostMigrationPayload {
    OnlineSeat old_host_seat = OnlineSeat::host;
    OnlineSeat new_host_seat = OnlineSeat::unassigned;
    std::uint8_t active_seat_mask = 0u;
    OnlineDisconnectReason reason = OnlineDisconnectReason::clean_leave;
    std::uint32_t migration_epoch = 0u;
    std::uint32_t at_frame = 0u;
    std::uint32_t reserved = 0u;
    std::uint64_t new_host_uid = 0u;
    std::uint64_t state_checksum64 = 0u;
};
static_assert(sizeof(OnlineHostMigrationPayload) == 32u);
static_assert(std::is_trivially_copyable_v<OnlineHostMigrationPayload>);

struct OnlineSessionTelemetry {
    std::uint64_t session_id = 0u;
    std::uint64_t last_local_checksum64 = 0u;
    OnlineSeat local_seat = OnlineSeat::host;
    OnlineSeat authority_seat = OnlineSeat::host;
    OnlineSessionPhase phase = OnlineSessionPhase::waiting_for_players;
    std::uint8_t recommended_input_delay_frames = 0u;
    std::uint32_t confirmed_frame = 0u;
    std::uint32_t migration_epoch = 0u;
    std::uint32_t rtt_ema_ms = 0u;
    std::uint32_t loss_bps = 0u;
    std::uint32_t packets_sent = 0u;
    std::uint32_t packets_received = 0u;
    std::uint32_t packets_lost_estimated = 0u;
    std::uint32_t desync_count = 0u;
};
static_assert(sizeof(OnlineSessionTelemetry) == 56u);
static_assert(std::is_trivially_copyable_v<OnlineSessionTelemetry>);

struct OnlineInviteCode {
    std::array<char, 7> text{}; // 6 uppercase Crockford Base32 chars + NUL
    std::uint8_t valid = 0;
};
static_assert(sizeof(OnlineInviteCode) == 8u);
static_assert(std::is_trivially_copyable_v<OnlineInviteCode>);

struct OnlineInviteValidation {
    bool valid = false;
    std::uint32_t room_token = 0;
    OnlineInviteCode canonical{};
};
static_assert(sizeof(OnlineInviteValidation) == 16u);
static_assert(std::is_trivially_copyable_v<OnlineInviteValidation>);

struct OnlineFixedTag {
    std::array<char, kOnlineMaxTagBytes> bytes{};
};
static_assert(sizeof(OnlineFixedTag) == 24u);
static_assert(std::is_trivially_copyable_v<OnlineFixedTag>);

struct OnlineRoomConfig {
    OnlineMatchMode mode = OnlineMatchMode::classic_original;
    std::uint8_t participant_cap = 2u; // 2..4 active player seats
    std::uint8_t spectator_cap = 2u;   // 0..4 spectators
    std::uint8_t redundant_window = 4u;
    std::uint8_t input_delay_frames = 0u;
    std::uint8_t checksum_interval_frames = 10u;
    std::uint16_t max_latency_ms = 150u;
    std::uint32_t ruleset_crc32 = 0u;
    std::uint32_t rng_seed = 0u;
    std::uint32_t grace_window_frames = 180u;
    std::uint8_t stage_id = 1u; // 1..34
    std::uint8_t reserved[3]{};
};
static_assert(sizeof(OnlineRoomConfig) == 24u);
static_assert(std::is_trivially_copyable_v<OnlineRoomConfig>);

struct OnlineMatchmakingTicket {
    std::uint64_t ticket_id = 0u;
    std::uint64_t player_uid = 0u;
    OnlineModeFilter mode_filter = OnlineModeFilter::any;
    OnlineMatchMode preferred_mode = OnlineMatchMode::classic_original;
    std::uint8_t participant_cap = 2u; // 2 or 4
    OnlineSeat preferred_seat = OnlineSeat::unassigned;
    std::uint16_t max_latency_ms = 120u;
    std::uint16_t reported_latency_ms = 30u;
    std::uint32_t ruleset_crc32 = 0u;
    OnlineFixedTag player_tag{};
};
static_assert(sizeof(OnlineMatchmakingTicket) == 56u);
static_assert(std::is_trivially_copyable_v<OnlineMatchmakingTicket>);

struct OnlineParticipantEntry {
    OnlineSeat seat = OnlineSeat::unassigned;
    OnlineTeamSide team = OnlineTeamSide::spectator;
    OnlineSeatConnectionState state = OnlineSeatConnectionState::empty;
    std::uint8_t ready = 0u;
    std::uint64_t player_uid = 0u;
    OnlineFixedTag player_tag{};
};
static_assert(sizeof(OnlineParticipantEntry) == 40u);
static_assert(std::is_trivially_copyable_v<OnlineParticipantEntry>);

struct OnlineRoomState {
    bool active = false;
    bool started = false;
    std::uint8_t participant_count = 0u;
    std::uint8_t active_seat_mask = 0u;
    OnlineLobbyState lobby_state = OnlineLobbyState::waiting;
    std::uint8_t reserved[3]{};
    std::uint32_t room_token = 0u;
    std::uint32_t rematch_count = 0u;
    std::uint64_t session_id = 0u;
    std::uint64_t host_uid = 0u;
    std::uint64_t invite_expire_frame = 0u; // 0 = no expiry
    OnlineInviteCode invite_code{};
    OnlineRoomConfig config{};
    std::array<OnlineParticipantEntry, kOnlineMaxRoomParticipants> participants{};
};
static_assert(std::is_trivially_copyable_v<OnlineRoomState>);

// Pure deterministic checksums (zero-alloc).
std::uint32_t compute_crc32(const std::uint8_t* data, std::size_t size) noexcept;
std::uint64_t compute_fnv1a_64(
    const std::uint8_t* data,
    std::size_t size,
    std::uint64_t seed = 0xCBF29CE484222325ULL) noexcept;

// Seat & tag helpers.
bool is_active_player_seat(OnlineSeat seat) noexcept;
std::uint8_t seat_to_index(OnlineSeat seat) noexcept; // 0..3 for active, 255 otherwise
OnlineTeamSide default_team_for_seat(OnlineSeat seat) noexcept;
OnlineFixedTag make_fixed_tag(std::string_view text) noexcept;
std::string_view fixed_tag_view(const OnlineFixedTag& tag) noexcept;
const char* wire_status_name(OnlineWireStatus status) noexcept;
const char* seat_name(OnlineSeat seat) noexcept;

// Deterministic 6-character Crockford Base32 room invite code encode/validate.
OnlineInviteCode encode_invite_code(std::uint32_t room_token, std::uint16_t salt = 0u) noexcept;
bool validate_invite_code(
    std::string_view code,
    OnlineInviteValidation& out,
    std::uint16_t salt = 0u) noexcept;

// Low-level CMJNET01 wire framing + CRC32/FNV-1a64 validation (zero-alloc, atomic on error).
bool encode_wire_packet(
    OnlinePacketType type,
    std::uint8_t flags,
    OnlineSeat sender_seat,
    std::uint64_t session_id,
    std::uint32_t sequence,
    const std::uint8_t* payload,
    std::uint16_t payload_size,
    OnlineWireFrame& out_frame) noexcept;

OnlineWireStatus decode_wire_packet(
    const std::uint8_t* data,
    std::size_t size,
    OnlineDecodedPacket& out_packet) noexcept;

// Typed payload codecs (zero-alloc, atomic on error).
bool encode_redundant_input_payload(
    const OnlineRedundantInputPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_redundant_input_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineRedundantInputPayload& out_payload) noexcept;

bool encode_lockstep_bundle_payload(
    const OnlineLockstepBundlePayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_lockstep_bundle_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineLockstepBundlePayload& out_payload) noexcept;

bool encode_state_checksum_payload(
    const OnlineStateChecksumPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_state_checksum_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineStateChecksumPayload& out_payload) noexcept;

bool encode_desync_alert_payload(
    const DesyncReport& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_desync_alert_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    DesyncReport& out_payload) noexcept;

bool encode_disconnect_payload(
    const OnlineDisconnectPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_disconnect_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineDisconnectPayload& out_payload) noexcept;

bool encode_reconnect_request_payload(
    const OnlineReconnectRequestPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_reconnect_request_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineReconnectRequestPayload& out_payload) noexcept;

bool encode_reconnect_handoff_payload(
    const OnlineReconnectHandoffPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_reconnect_handoff_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineReconnectHandoffPayload& out_payload) noexcept;

bool encode_ping_pong_payload(
    const OnlinePingPongPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_ping_pong_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlinePingPongPayload& out_payload) noexcept;

bool encode_snapshot_chunk_payload(
    const OnlineSnapshotChunkPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_snapshot_chunk_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineSnapshotChunkPayload& out_payload) noexcept;

bool encode_host_migration_payload(
    const OnlineHostMigrationPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept;
bool decode_host_migration_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineHostMigrationPayload& out_payload) noexcept;

// Zero-alloc multi-chunk snapshot reassembler handling out-of-order chunks & atomic generation/CRC validation.
class OnlineSnapshotStreamAssembler {
public:
    void reset() noexcept;
    void begin_expected_generation(std::uint32_t generation) noexcept;
    OnlineChunkStatus push_chunk(const OnlineSnapshotChunkPayload& chunk) noexcept;

    bool active() const noexcept { return active_; }
    bool complete() const noexcept { return complete_; }
    std::uint32_t generation() const noexcept { return generation_; }
    std::uint32_t snapshot_frame() const noexcept { return snapshot_frame_; }
    std::uint32_t total_snapshot_bytes() const noexcept { return total_snapshot_bytes_; }
    std::uint32_t full_snapshot_crc32() const noexcept { return full_snapshot_crc32_; }
    std::uint64_t full_state_checksum64() const noexcept { return full_state_checksum64_; }
    OnlineSeat target_seat() const noexcept { return target_seat_; }
    std::uint8_t active_seat_mask() const noexcept { return active_seat_mask_; }
    std::uint16_t received_chunks_count() const noexcept { return received_chunks_count_; }
    std::uint16_t total_chunks() const noexcept { return total_chunks_; }
    const std::uint8_t* assembled_data() const noexcept { return complete_ ? buffer_.data() : nullptr; }

private:
    bool active_ = false;
    bool complete_ = false;
    bool generation_locked_ = false;
    std::uint32_t generation_ = 0u;
    std::uint32_t snapshot_frame_ = 0u;
    std::uint32_t total_snapshot_bytes_ = 0u;
    std::uint32_t full_snapshot_crc32_ = 0u;
    std::uint64_t full_state_checksum64_ = 0u;
    std::uint16_t total_chunks_ = 0u;
    std::uint16_t received_chunks_count_ = 0u;
    std::uint32_t received_mask_ = 0u;
    OnlineSeat target_seat_ = OnlineSeat::spectator;
    std::uint8_t active_seat_mask_ = 0u;
    std::array<std::uint8_t, kOnlineMaxStreamingSnapshotBytes> buffer_{};
};

// Fixed-capacity room directory supporting deterministic 6-char invite codes & multi-seat rooms.
class OnlineRoomDirectory {
public:
    explicit OnlineRoomDirectory(std::uint64_t seed = 0x434D4A32ULL, std::uint16_t invite_salt = 0x1A2Bu) noexcept;

    OnlineRoomRejectReason create_invited_room(
        const OnlineRoomConfig& config,
        std::uint64_t host_uid,
        std::string_view host_tag,
        OnlineRoomState& out_room) noexcept;

    OnlineRoomRejectReason create_invited_room_at(
        const OnlineRoomConfig& config,
        std::uint64_t host_uid,
        std::string_view host_tag,
        std::uint64_t invite_expire_frame,
        std::uint64_t now_frame,
        OnlineRoomState& out_room) noexcept;

    const OnlineRoomState* lookup_room_by_code(std::string_view code, std::uint64_t now_frame = 0u) const noexcept;
    const OnlineRoomState* lookup_room_by_session(std::uint64_t session_id) const noexcept;

    OnlineRoomRejectReason join_room_by_code(
        std::string_view code,
        std::uint64_t player_uid,
        std::string_view player_tag,
        OnlineSeat requested_seat,
        OnlineMatchMode client_mode,
        std::uint32_t client_ruleset_crc32,
        OnlineSeat& out_assigned_seat,
        OnlineRoomState& out_room,
        std::uint64_t now_frame = 0u) noexcept;

    // Lobby state machine & host-authoritative rules negotiation:
    // waiting -> ready_check -> rules_locked -> in_match -> post_match_rematch.
    OnlineRoomRejectReason set_participant_ready(
        std::uint64_t session_id,
        std::uint64_t player_uid,
        bool ready,
        OnlineRoomState& out_room) noexcept;

    OnlineRoomRejectReason negotiate_rules(
        std::uint64_t session_id,
        std::uint64_t caller_uid,
        std::uint8_t stage_id,
        OnlineMatchMode mode,
        std::uint32_t ruleset_crc32,
        OnlineRoomState& out_room) noexcept;

    OnlineRoomRejectReason lock_rules(
        std::uint64_t session_id,
        std::uint64_t caller_uid,
        OnlineRoomState& out_room) noexcept;

    OnlineRoomRejectReason start_match(
        std::uint64_t session_id,
        std::uint64_t caller_uid,
        OnlineRoomState& out_room) noexcept;

    OnlineRoomRejectReason finish_match_to_rematch(
        std::uint64_t session_id,
        std::uint64_t caller_uid,
        OnlineRoomState& out_room) noexcept;

    OnlineRoomRejectReason advance_rematch_to_lobby(
        std::uint64_t session_id,
        std::uint64_t caller_uid,
        OnlineRoomState& out_room) noexcept;

    OnlineRoomRejectReason migrate_room_host(
        std::uint64_t session_id,
        OnlineSeat& out_new_host_seat,
        OnlineRoomState& out_room) noexcept;

    bool leave_room(std::uint64_t session_id, std::uint64_t player_uid) noexcept;
    bool mark_room_started(std::uint64_t session_id) noexcept;
    std::size_t active_room_count() const noexcept;

private:
    struct JoinRateLimitEntry {
        bool occupied = false;
        std::uint64_t source_uid = 0u;
        std::uint32_t fail_count = 0u;
        std::uint64_t last_fail_frame = 0u;
        std::uint64_t cooldown_until_frame = 0u;
    };

    std::uint64_t prng_state_ = 0u;
    std::uint64_t next_session_id_ = 1u;
    std::uint32_t next_token_ = 1u;
    std::uint16_t invite_salt_ = 0u;
    std::array<OnlineRoomState, kOnlineMaxRooms> rooms_{};
    std::array<JoinRateLimitEntry, kOnlineMaxRateLimitEntries> rate_limits_{};

    OnlineRoomState* find_room_mut(std::uint64_t session_id) noexcept;
    bool is_rate_limited(std::uint64_t source_uid, std::uint64_t now_frame) const noexcept;
    void record_malformed_join(std::uint64_t source_uid, std::uint64_t now_frame) noexcept;
    void clear_rate_limit(std::uint64_t source_uid) noexcept;
    static void refresh_lobby_ready_state(OnlineRoomState& room) noexcept;
    std::uint32_t next_u32() noexcept;
};

// Fixed-capacity random matchmaking queue filtering by mode, max latency ms, and participant cap.
class OnlineMatchmaker {
public:
    explicit OnlineMatchmaker(std::uint64_t seed = 0x524E444DULL) noexcept;

    OnlineRoomRejectReason enqueue_ticket(
        const OnlineMatchmakingTicket& ticket,
        std::uint64_t& out_ticket_id) noexcept;

    bool cancel_ticket(std::uint64_t ticket_id) noexcept;
    std::size_t queue_size() const noexcept;

    // Attempts to form one compatible room (2 or 4 active players) from waiting FIFO tickets.
    bool try_match_room(OnlineRoomState& out_room) noexcept;

private:
    struct QueueSlot {
        bool occupied = false;
        OnlineMatchmakingTicket ticket{};
    };

    std::uint64_t prng_state_ = 0u;
    std::uint64_t next_ticket_id_ = 1u;
    std::uint64_t next_session_id_ = 1000u;
    std::uint32_t next_room_token_ = 1000u;
    std::array<QueueSlot, kOnlineMaxMatchmakingTickets> queue_{};

    static bool tickets_compatible(
        const OnlineMatchmakingTicket& a,
        const OnlineMatchmakingTicket& b,
        OnlineMatchMode& resolved_mode) noexcept;
    std::uint32_t next_u32() noexcept;
};

struct OnlineMatchmakingDirTicket {
    std::uint64_t ticket_id = 0u;
    std::uint64_t player_uid = 0u;
    std::uint64_t enqueued_at_tick = 0u;
    OnlineQueueKind queue_kind = OnlineQueueKind::random_matchmaking;
    OnlineMatchMode mode = OnlineMatchMode::classic_original; // Strict isolation: classic_original vs rebirth_fx
    std::uint8_t participant_cap = 2u;                        // 2 or 4
    std::uint8_t stage_id = 1u;                               // 1..34
    std::uint16_t max_latency_ms = 120u;
    std::uint16_t reported_latency_ms = 30u;
    std::uint16_t skill_rating = 1000u;
    std::uint16_t initial_skill_band = 100u;
    std::uint16_t max_skill_band = 600u;
    std::uint16_t widen_per_tick = 10u;
    std::uint32_t ruleset_crc32 = 0u;
    OnlineFixedTag player_tag{};
};
static_assert(sizeof(OnlineMatchmakingDirTicket) == 72u);
static_assert(std::is_trivially_copyable_v<OnlineMatchmakingDirTicket>);

// Fixed-pool matchmaking directory enforcing strict Classic-Original vs Rebirth-FX isolation,
// max_latency_ms filtering, wait-time progressive skill widening, invite/random separation,
// and atomic full/duplicate/malformed rejection with zero hot-path allocations.
class OnlineMatchmakingDirectory {
public:
    explicit OnlineMatchmakingDirectory(std::uint64_t seed = 0x4D4D4449ULL) noexcept;

    OnlineRoomRejectReason enqueue_random_ticket(
        const OnlineMatchmakingDirTicket& ticket,
        std::uint64_t now_tick,
        std::uint64_t& out_ticket_id) noexcept;

    bool cancel_ticket(std::uint64_t ticket_id) noexcept;
    std::size_t queue_size() const noexcept;
    const OnlineMatchmakingDirTicket* ticket_at(std::size_t slot_index) const noexcept;
    std::uint16_t effective_skill_band(const OnlineMatchmakingDirTicket& ticket, std::uint64_t now_tick) const noexcept;

    bool tick_matchmaker(std::uint64_t now_tick, OnlineRoomState& out_room) noexcept;

private:
    struct DirSlot {
        bool occupied = false;
        OnlineMatchmakingDirTicket ticket{};
    };

    std::uint64_t prng_state_ = 0u;
    std::uint64_t next_ticket_id_ = 1u;
    std::uint64_t next_session_id_ = 5000u;
    std::uint32_t next_room_token_ = 5000u;
    std::array<DirSlot, kOnlineMaxMatchmakingTickets> pool_{};

    static bool dir_tickets_compatible(
        const OnlineMatchmakingDirTicket& a,
        const OnlineMatchmakingDirTicket& b,
        std::uint64_t now_tick) noexcept;
    std::uint32_t next_u32() noexcept;
};

struct OnlineLockstepConfig {
    std::uint64_t session_id = 1u;
    OnlineSeat local_seat = OnlineSeat::host;
    std::uint8_t active_seat_mask = 0x03u; // bits 0..3 -> host, guest, coop_p3, coop_p4
    std::uint8_t redundant_window = 4u;    // 1..kOnlineMaxRedundantWindow
    std::uint8_t input_delay_frames = 0u;  // 0..8
    std::uint8_t checksum_interval_frames = 10u;
    std::uint32_t grace_window_frames = 180u;
    bool pause_on_grace_disconnect = true;
};
static_assert(sizeof(OnlineLockstepConfig) == 24u);
static_assert(std::is_trivially_copyable_v<OnlineLockstepConfig>);

struct OnlineConfirmedFrameInputs {
    std::uint32_t frame = 0u;
    std::uint8_t active_seat_mask = 0u;
    std::array<OnlineInputButtons, kOnlineMaxActiveSeats> inputs{};
};
static_assert(sizeof(OnlineConfirmedFrameInputs) == 16u);
static_assert(std::is_trivially_copyable_v<OnlineConfirmedFrameInputs>);

// Zero-alloc deterministic lockstep session with N-frame redundant inputs,
// periodic 64-bit checksum desync detection, and grace-window reconnect state handoff.
class OnlineLockstepSession {
public:
    OnlineLockstepSession() noexcept = default;

    bool initialize(const OnlineLockstepConfig& config) noexcept;

    bool submit_local_input(OnlineInputButtons buttons) noexcept;
    bool emit_redundant_keepalive() noexcept;
    bool emit_recovery_for_lagging_peers() noexcept;
    bool submit_seat_input_for_frame(
        std::uint32_t frame,
        OnlineSeat seat,
        OnlineInputButtons buttons) noexcept;

    OnlineWireStatus receive_wire_bytes(const std::uint8_t* data, std::size_t size) noexcept;
    bool pop_outgoing(OnlineWireFrame& out_frame) noexcept;

    bool can_step_lockstep() const noexcept;
    bool try_step_lockstep(OnlineConfirmedFrameInputs& out_inputs) noexcept;

    // Records local 64-bit state checksum at frame (typically every checksum_interval_frames).
    // Emits state_checksum packet and checks against any peer checksum already received for frame.
    bool record_local_checksum(
        std::uint32_t frame,
        std::uint64_t state_checksum64,
        bool emit_packet = true) noexcept;

    // Clean disconnect / grace-window reconnect handoff.
    bool initiate_disconnect(
        OnlineSeat seat,
        OnlineDisconnectReason reason,
        bool allow_reconnect,
        std::uint32_t reconnect_token) noexcept;

    // Host/peer checks grace deadline as frames/ticks elapse; expires grace window cleanly.
    void advance_grace_tick(std::uint32_t elapsed_frames = 1u) noexcept;

    // Disconnected client builds a reconnect request packet.
    bool build_reconnect_request(
        std::uint32_t reconnect_token,
        OnlineWireFrame& out_frame) noexcept;

    // Host handles incoming reconnect request and queues OnlineReconnectHandoffPayload using snapshot_bytes.
    bool accept_reconnect_and_emit_handoff(
        OnlineSeat seat,
        std::uint32_t reconnect_token,
        const std::uint8_t* snapshot_bytes,
        std::uint32_t snapshot_size,
        std::uint64_t snapshot_checksum64) noexcept;

    // Returns true if a valid accepted handoff snapshot was applied by receive_wire_bytes and awaits sim load.
    bool consume_pending_handoff(OnlineReconnectHandoffPayload& out_handoff) noexcept;

    // Multi-chunk snapshot streaming for spectator late-join & large reconnect state handoff.
    static std::uint16_t snapshot_chunk_count(std::uint32_t snapshot_size) noexcept;
    bool build_snapshot_chunk_packet(
        OnlineSeat target_seat,
        std::uint32_t generation,
        std::uint32_t snapshot_frame,
        const std::uint8_t* snapshot_bytes,
        std::uint32_t snapshot_size,
        std::uint64_t state_checksum64,
        std::uint16_t chunk_index,
        OnlineWireFrame& out_frame) noexcept;
    bool has_completed_streamed_snapshot() const noexcept { return snapshot_assembler_.complete(); }
    const OnlineSnapshotStreamAssembler& snapshot_assembler() const noexcept { return snapshot_assembler_; }
    void reset_snapshot_assembler(std::uint32_t expected_generation = 0u) noexcept;

    // Deterministic host migration: promotes lowest active connected non-spectator seat.
    OnlineSeat elect_fallback_host() const noexcept;
    bool trigger_host_migration(
        OnlineDisconnectReason reason,
        OnlineHostMigrationPayload* out_payload = nullptr) noexcept;
    OnlineSeat authority_seat() const noexcept { return authority_seat_; }
    std::uint32_t migration_epoch() const noexcept { return migration_epoch_; }

    // Telemetry & deterministic JSON diagnostics (zero-alloc buffer + string wrapper).
    void record_rtt_sample_ms(std::uint32_t rtt_ms) noexcept;
    OnlineSessionTelemetry telemetry() const noexcept;

    OnlineSessionPhase phase() const noexcept { return phase_; }
    OnlineSeat local_seat() const noexcept { return config_.local_seat; }
    std::uint8_t active_seat_mask() const noexcept { return config_.active_seat_mask; }
    std::uint32_t confirmed_frame() const noexcept { return confirmed_frame_; }
    std::uint32_t next_local_input_frame() const noexcept { return next_local_input_frame_; }
    std::uint32_t input_digest32() const noexcept { return input_digest32_; }
    OnlineSeatConnectionState seat_state(OnlineSeat seat) const noexcept;
    const DesyncReport& desync_report() const noexcept { return desync_report_; }
    std::size_t outgoing_count() const noexcept { return outgoing_count_; }

private:
    struct FrameInputSlot {
        std::uint32_t frame = 0u;
        bool valid = false;
        std::array<bool, kOnlineMaxActiveSeats> received{};
        std::array<OnlineInputButtons, kOnlineMaxActiveSeats> buttons{};
    };

    struct ChecksumRecord {
        std::uint32_t frame = 0u;
        bool valid = false;
        bool has_local = false;
        std::uint64_t local_checksum64 = 0u;
        std::uint32_t local_input_digest32 = 0u;
        std::array<bool, kOnlineMaxActiveSeats> has_remote{};
        std::array<std::uint64_t, kOnlineMaxActiveSeats> remote_checksum64{};
        std::array<std::uint32_t, kOnlineMaxActiveSeats> remote_input_digest32{};
    };

    struct SeatRuntime {
        OnlineSeatConnectionState state = OnlineSeatConnectionState::empty;
        std::uint32_t disconnected_at_frame = 0u;
        std::uint32_t grace_deadline_frame = 0u;
        std::uint32_t reconnect_token = 0u;
        std::uint32_t last_ack_frame = 0u;
    };

    struct LocalInputHistorySlot {
        std::uint32_t frame = 0u;
        bool valid = false;
        OnlineInputButtons buttons{};
    };

    OnlineLockstepConfig config_{};
    bool initialized_ = false;
    OnlineSessionPhase phase_ = OnlineSessionPhase::waiting_for_players;
    std::uint32_t confirmed_frame_ = 0u;
    std::uint32_t next_local_input_frame_ = 0u;
    std::uint32_t next_sequence_ = 1u;
    std::uint32_t input_digest32_ = 0x811C9DC5u;
    std::uint32_t grace_elapsed_frames_ = 0u;
    OnlineSeat authority_seat_ = OnlineSeat::host;
    std::uint32_t migration_epoch_ = 0u;
    std::uint32_t rtt_ema_ms_ = 0u;
    bool has_rtt_sample_ = false;
    std::uint32_t packets_sent_ = 0u;
    std::uint32_t packets_received_ = 0u;
    std::uint32_t packets_lost_estimated_ = 0u;
    std::uint32_t desync_count_ = 0u;
    std::uint64_t last_local_checksum64_ = 0u;
    std::array<std::uint32_t, kOnlineMaxActiveSeats> last_rx_sequence_{};

    std::array<SeatRuntime, kOnlineMaxActiveSeats> seats_{};
    std::array<LocalInputHistorySlot, kOnlineInputWindowCapacity> local_history_{};
    std::array<FrameInputSlot, kOnlineInputWindowCapacity> input_ring_{};
    std::array<ChecksumRecord, kOnlineChecksumRingCapacity> checksum_ring_{};

    std::array<OnlineWireFrame, kOnlineOutgoingQueueCapacity> outgoing_queue_{};
    std::size_t outgoing_head_ = 0u;
    std::size_t outgoing_count_ = 0u;

    DesyncReport desync_report_{};
    bool has_pending_handoff_ = false;
    OnlineReconnectHandoffPayload pending_handoff_{};
    OnlineSnapshotStreamAssembler snapshot_assembler_{};

    bool queue_packet(
        OnlinePacketType type,
        std::uint8_t flags,
        const std::uint8_t* payload,
        std::uint16_t payload_size) noexcept;

    FrameInputSlot* find_or_alloc_frame_slot(std::uint32_t frame) noexcept;
    const FrameInputSlot* find_frame_slot(std::uint32_t frame) const noexcept;
    ChecksumRecord* find_or_alloc_checksum_slot(std::uint32_t frame) noexcept;
    void evaluate_checksum_desync(ChecksumRecord& rec) noexcept;
    bool all_connected_seats_ready(const FrameInputSlot& slot) const noexcept;
    bool any_seat_in_grace_pause() const noexcept;
    void reset_input_window_from(std::uint32_t resume_frame) noexcept;
    void refresh_phase() noexcept;
};

// In-memory simulated network link modeling RTT latency, jitter, packet drop %,
// duplication, and out-of-order delivery with zero hot-path allocations.
struct SimulatedLinkConfig {
    std::uint32_t rtt_ms = 60u;
    std::uint32_t jitter_ms = 20u;
    std::uint8_t drop_percent = 0u;
    std::uint8_t duplicate_percent = 0u;
    std::uint8_t reorder_percent = 0u;
    std::uint64_t seed = 0x434D4A4E45543031ULL;
};
static_assert(std::is_trivially_copyable_v<SimulatedLinkConfig>);

struct SimulatedNetStats {
    std::uint64_t sent = 0u;
    std::uint64_t delivered = 0u;
    std::uint64_t dropped = 0u;
    std::uint64_t duplicated = 0u;
    std::uint64_t reordered_deliveries = 0u;
    std::uint64_t pool_overflows = 0u;
};
static_assert(std::is_trivially_copyable_v<SimulatedNetStats>);

class SimulatedNetLink {
public:
    explicit SimulatedNetLink(const SimulatedLinkConfig& config = {});

    void reset(const SimulatedLinkConfig& config) noexcept;

    // Sends a frame from src_node to dst_node (0..kOnlineMaxSimNodes-1). Zero heap allocs.
    bool send(std::uint8_t src_node, std::uint8_t dst_node, const OnlineWireFrame& frame) noexcept;

    // Broadcasts a frame from src_node to all nodes in active_mask except src_node. Zero heap allocs.
    void broadcast(
        std::uint8_t src_node,
        std::uint8_t active_mask,
        const OnlineWireFrame& frame) noexcept;

    void advance_ms(std::uint32_t dt_ms) noexcept;
    bool poll_ready(std::uint8_t dst_node, OnlineWireFrame& out_frame) noexcept;
    std::size_t pending_count() const noexcept;

    std::uint64_t now_ms() const noexcept { return now_ms_; }
    const SimulatedNetStats& stats() const noexcept { return stats_; }

private:
    struct ScheduledPacket {
        bool occupied = false;
        std::uint8_t src_node = 0u;
        std::uint8_t dst_node = 0u;
        std::uint64_t deliver_at_ms = 0u;
        std::uint64_t enqueue_seq = 0u;
        OnlineWireFrame frame{};
    };

    struct PacketPool {
        std::array<ScheduledPacket, kOnlineSimLinkPoolCapacity> slots{};
        std::array<std::array<std::uint64_t, kOnlineMaxSimNodes>, kOnlineMaxSimNodes> last_delivered_seq{};
    };

    SimulatedLinkConfig config_{};
    std::uint64_t prng_state_ = 0u;
    std::uint64_t now_ms_ = 0u;
    std::uint64_t next_enqueue_seq_ = 1u;
    SimulatedNetStats stats_{};
    std::unique_ptr<PacketPool> pool_{};

    std::uint64_t next_u64() noexcept;
    bool enqueue_copy(
        std::uint8_t src_node,
        std::uint8_t dst_node,
        std::uint64_t deliver_at_ms,
        std::uint64_t seq,
        const OnlineWireFrame& frame) noexcept;
};

// Deterministic JSON diagnostics export (zero-alloc buffer overload + std::string wrapper).
bool export_online_session_json(
    const OnlineLockstepSession& session,
    char* out_buf,
    std::size_t capacity,
    std::size_t& out_len) noexcept;
std::string export_online_session_json(const OnlineLockstepSession& session);

bool export_matchmaking_directory_json(
    const OnlineMatchmakingDirectory& directory,
    std::uint64_t now_tick,
    char* out_buf,
    std::size_t capacity,
    std::size_t& out_len) noexcept;
std::string export_matchmaking_directory_json(
    const OnlineMatchmakingDirectory& directory,
    std::uint64_t now_tick);

struct OnlineRollbackFrameEntry {
    std::uint32_t frame = 0u;
    bool valid = false;
    std::uint8_t confirmed_mask = 0u;
    std::uint8_t predicted_mask = 0u;
    std::uint8_t snapshot_size = 0u;
    std::array<OnlineInputButtons, kOnlineMaxActiveSeats> inputs{};
    std::uint64_t pre_frame_checksum64 = 0u;
    std::array<std::uint8_t, kOnlineMaxRollbackSnapshotBytes> pre_frame_snapshot{};
};
static_assert(sizeof(OnlineRollbackFrameEntry) == 88u);
static_assert(std::is_trivially_copyable_v<OnlineRollbackFrameEntry>);

// Deterministic input-prediction & rollback window (bounded <= 16-frame POD ring, allocs == 0).
class OnlineRollbackInputWindow {
public:
    bool initialize(std::uint8_t active_seat_mask, std::uint8_t max_rollback_frames = 16u) noexcept;

    OnlineInputButtons predict_remote_input(OnlineSeat seat, std::uint32_t frame) const noexcept;

    bool record_pre_frame_state(
        std::uint32_t frame,
        const std::uint8_t* state_bytes,
        std::uint32_t state_size,
        std::uint64_t state_checksum64) noexcept;

    bool stage_speculative_frame(
        std::uint32_t frame,
        OnlineSeat local_seat,
        OnlineInputButtons local_input,
        OnlineConfirmedFrameInputs& out_inputs,
        std::uint8_t& out_predicted_mask) noexcept;

    bool confirm_authoritative_input(
        std::uint32_t frame,
        OnlineSeat seat,
        OnlineInputButtons authoritative_buttons) noexcept;

    bool needs_rollback() const noexcept { return has_pending_rollback_; }
    std::uint32_t pending_rollback_frame() const noexcept { return pending_rollback_frame_; }

    bool rollback_to_confirmed_frame(
        std::uint32_t& out_restore_frame,
        const std::uint8_t*& out_state_bytes,
        std::uint32_t& out_state_size,
        std::uint64_t& out_state_checksum64) noexcept;

    std::uint32_t confirmed_frame() const noexcept { return confirmed_frame_; }
    std::uint32_t speculative_frame() const noexcept { return speculative_frame_; }
    std::uint64_t mispredict_rollback_count() const noexcept { return mispredict_rollback_count_; }
    std::uint64_t prediction_hit_count() const noexcept { return prediction_hit_count_; }
    std::uint64_t rolled_back_frames_total() const noexcept { return rolled_back_frames_total_; }
    std::uint32_t max_rollback_depth() const noexcept { return max_rollback_depth_; }

private:
    std::uint8_t active_seat_mask_ = 0x03u;
    std::uint8_t max_rollback_frames_ = 16u;
    bool initialized_ = false;
    bool has_pending_rollback_ = false;
    std::uint32_t confirmed_frame_ = 0u;
    std::uint32_t speculative_frame_ = 0u;
    std::uint32_t pending_rollback_frame_ = 0u;
    std::uint32_t max_rollback_depth_ = 0u;
    std::uint64_t mispredict_rollback_count_ = 0u;
    std::uint64_t prediction_hit_count_ = 0u;
    std::uint64_t rolled_back_frames_total_ = 0u;
    std::array<OnlineInputButtons, kOnlineMaxActiveSeats> last_confirmed_inputs_{};
    std::array<OnlineRollbackFrameEntry, kOnlineMaxRollbackFrames> ring_{};

    void advance_confirmed_cursor() noexcept;
};
static_assert(sizeof(OnlineRollbackInputWindow) <= 1600u);
static_assert(std::is_trivially_copyable_v<OnlineRollbackInputWindow>);

struct OnlineTranscriptFrameRecord {
    std::uint32_t frame = 0u;
    std::uint8_t active_seat_mask = 0u;
    std::uint8_t predicted_mask = 0u;
    std::uint8_t rollback_triggered = 0u;
    std::uint8_t reserved = 0u;
    std::array<OnlineInputButtons, kOnlineMaxActiveSeats> inputs{};
    std::uint64_t state_checksum64 = 0u;
};
static_assert(sizeof(OnlineTranscriptFrameRecord) == 24u);
static_assert(std::is_trivially_copyable_v<OnlineTranscriptFrameRecord>);

// Compact binary net-transcript recorder & verifier (CMJNLOG1 header + entries CRC32 + total CRC32 trailer).
class OnlineNetTranscriptRecorder {
public:
    void reset(std::uint64_t session_id, std::uint8_t active_seat_mask, std::uint32_t start_frame = 0u) noexcept;
    bool record_frame(const OnlineTranscriptFrameRecord& rec) noexcept;

    std::uint64_t session_id() const noexcept { return session_id_; }
    std::uint8_t active_seat_mask() const noexcept { return active_seat_mask_; }
    std::uint32_t start_frame() const noexcept { return start_frame_; }
    std::uint32_t record_count() const noexcept { return record_count_; }
    const OnlineTranscriptFrameRecord* record_at(std::size_t idx) const noexcept;

    std::size_t serialized_byte_size() const noexcept;
    bool serialize(std::uint8_t* out_bytes, std::size_t capacity, std::size_t& out_size) const noexcept;
    static OnlineWireStatus deserialize(
        const std::uint8_t* bytes,
        std::size_t size,
        OnlineNetTranscriptRecorder& out_recorder) noexcept;

private:
    std::uint64_t session_id_ = 0u;
    std::uint32_t start_frame_ = 0u;
    std::uint32_t record_count_ = 0u;
    std::uint8_t active_seat_mask_ = 0u;
    std::uint8_t reserved_[7]{};
    std::array<OnlineTranscriptFrameRecord, kOnlineTranscriptMaxRecords> records_{};
};

} // namespace captain::online
