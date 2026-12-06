#include "captain/classic_online_protocol.hpp"

#include <algorithm>
#include <cstring>
#include <new>

namespace captain::online {
namespace {

constexpr std::array<char, 32> kCrockfordAlphabet{
    '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
    'G', 'H', 'J', 'K', 'M', 'N', 'P', 'Q',
    'R', 'S', 'T', 'V', 'W', 'X', 'Y', 'Z'
};

constexpr std::uint32_t kCrc32Poly = 0xEDB88320u;
constexpr std::uint64_t kFnv64Offset = 0xCBF29CE484222325ULL;
constexpr std::uint64_t kFnv64Prime = 0x100000001B3ULL;

void write_u16_le(std::uint8_t* dst, std::uint16_t v) noexcept {
    dst[0] = static_cast<std::uint8_t>(v & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
}

void write_u32_le(std::uint8_t* dst, std::uint32_t v) noexcept {
    dst[0] = static_cast<std::uint8_t>(v & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
    dst[2] = static_cast<std::uint8_t>((v >> 16u) & 0xFFu);
    dst[3] = static_cast<std::uint8_t>((v >> 24u) & 0xFFu);
}

void write_u64_le(std::uint8_t* dst, std::uint64_t v) noexcept {
    for (std::size_t i = 0u; i < 8u; ++i) {
        dst[i] = static_cast<std::uint8_t>((v >> (i * 8u)) & 0xFFu);
    }
}

std::uint16_t read_u16_le(const std::uint8_t* src) noexcept {
    return static_cast<std::uint16_t>(src[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(src[1]) << 8u);
}

std::uint32_t read_u32_le(const std::uint8_t* src) noexcept {
    return static_cast<std::uint32_t>(src[0]) |
           (static_cast<std::uint32_t>(src[1]) << 8u) |
           (static_cast<std::uint32_t>(src[2]) << 16u) |
           (static_cast<std::uint32_t>(src[3]) << 24u);
}

std::uint64_t read_u64_le(const std::uint8_t* src) noexcept {
    std::uint64_t v = 0u;
    for (std::size_t i = 0u; i < 8u; ++i) {
        v |= static_cast<std::uint64_t>(src[i]) << (i * 8u);
    }
    return v;
}

bool is_valid_packet_type(std::uint8_t raw) noexcept {
    return raw >= static_cast<std::uint8_t>(OnlinePacketType::room_invite_query) &&
           raw <= static_cast<std::uint8_t>(OnlinePacketType::host_migration);
}

bool is_valid_seat_or_unassigned(std::uint8_t raw) noexcept {
    return raw <= static_cast<std::uint8_t>(OnlineSeat::spectator) ||
           raw == static_cast<std::uint8_t>(OnlineSeat::unassigned);
}

bool is_valid_disconnect_reason(std::uint8_t raw) noexcept {
    return raw <= static_cast<std::uint8_t>(OnlineDisconnectReason::kicked);
}

std::uint32_t invite_mix32(std::uint32_t x, std::uint16_t salt) noexcept {
    std::uint8_t buf[6]{};
    write_u32_le(buf, x);
    write_u16_le(buf + 4u, salt);
    return compute_crc32(buf, sizeof(buf));
}

std::uint32_t invite_check10(std::uint32_t token20, std::uint16_t salt) noexcept {
    const std::uint32_t h = invite_mix32(token20 ^ 0xA5A55A5Au, salt);
    return (h ^ (h >> 10u) ^ (h >> 20u)) & 0x3FFu;
}

std::uint32_t invite_mask20(std::uint32_t check10, std::uint16_t salt) noexcept {
    const std::uint32_t h = invite_mix32(check10 ^ 0x5A5AA5A5u, static_cast<std::uint16_t>(salt ^ 0x3C91u));
    return (h ^ (h >> 12u)) & 0xFFFFFu;
}

int decode_crockford_char(char ch) noexcept {
    char up = ch;
    if (up >= 'a' && up <= 'z') {
        up = static_cast<char>(up - 'a' + 'A');
    }
    if (up == 'O') {
        up = '0';
    } else if (up == 'I' || up == 'L') {
        up = '1';
    }
    for (std::size_t i = 0u; i < kCrockfordAlphabet.size(); ++i) {
        if (kCrockfordAlphabet[i] == up) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::uint32_t fnv1a_32_fold(std::uint32_t state, std::uint32_t value) noexcept {
    std::uint8_t buf[4]{};
    write_u32_le(buf, value);
    for (std::uint8_t b : buf) {
        state ^= b;
        state *= 0x01000193u;
    }
    return state;
}

std::uint32_t splitmix32(std::uint64_t& state) noexcept {
    state += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state;
    z = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27u)) * 0x94D049BB133111EBULL;
    z ^= (z >> 31u);
    return static_cast<std::uint32_t>(z & 0xFFFFFFFFu);
}

OnlineSeat index_to_active_seat(std::uint8_t index) noexcept {
    switch (index) {
        case 0u: return OnlineSeat::host;
        case 1u: return OnlineSeat::guest;
        case 2u: return OnlineSeat::coop_p3;
        case 3u: return OnlineSeat::coop_p4;
        default: return OnlineSeat::unassigned;
    }
}

bool valid_room_config(const OnlineRoomConfig& config) noexcept {
    if (config.participant_cap < 2u || config.participant_cap > kOnlineMaxActiveSeats) {
        return false;
    }
    if (config.spectator_cap > kOnlineMaxSpectators) {
        return false;
    }
    if (config.redundant_window == 0u || config.redundant_window > kOnlineMaxRedundantWindow) {
        return false;
    }
    if (config.input_delay_frames > 8u || config.checksum_interval_frames == 0u) {
        return false;
    }
    if (config.stage_id < kOnlineMinStageId || config.stage_id > kOnlineMaxStageId) {
        return false;
    }
    return true;
}

std::uint8_t expected_seat_mask_for_cap(std::uint8_t participant_cap) noexcept {
    std::uint8_t mask = 0u;
    for (std::uint8_t i = 0u; i < participant_cap && i < kOnlineMaxActiveSeats; ++i) {
        mask = static_cast<std::uint8_t>(mask | static_cast<std::uint8_t>(1u << i));
    }
    return mask;
}

} // namespace

std::uint32_t compute_crc32(const std::uint8_t* data, std::size_t size) noexcept {
    if (data == nullptr && size > 0u) {
        return 0u;
    }
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0u; i < size; ++i) {
        crc ^= static_cast<std::uint32_t>(data[i]);
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) != 0u ? (kCrc32Poly ^ (crc >> 1u)) : (crc >> 1u);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

std::uint64_t compute_fnv1a_64(
    const std::uint8_t* data,
    std::size_t size,
    std::uint64_t seed) noexcept {
    if (data == nullptr && size > 0u) {
        return seed;
    }
    std::uint64_t h = (seed == 0u) ? kFnv64Offset : seed;
    for (std::size_t i = 0u; i < size; ++i) {
        h ^= static_cast<std::uint64_t>(data[i]);
        h *= kFnv64Prime;
    }
    return h;
}

bool is_active_player_seat(OnlineSeat seat) noexcept {
    return static_cast<std::uint8_t>(seat) < kOnlineMaxActiveSeats;
}

std::uint8_t seat_to_index(OnlineSeat seat) noexcept {
    const std::uint8_t raw = static_cast<std::uint8_t>(seat);
    return raw < kOnlineMaxActiveSeats ? raw : 255u;
}

OnlineTeamSide default_team_for_seat(OnlineSeat seat) noexcept {
    switch (seat) {
        case OnlineSeat::host:
        case OnlineSeat::coop_p3:
            return OnlineTeamSide::home;
        case OnlineSeat::guest:
        case OnlineSeat::coop_p4:
            return OnlineTeamSide::away;
        default:
            return OnlineTeamSide::spectator;
    }
}

OnlineFixedTag make_fixed_tag(std::string_view text) noexcept {
    OnlineFixedTag tag{};
    const std::size_t n = std::min<std::size_t>(text.size(), kOnlineMaxTagBytes - 1u);
    for (std::size_t i = 0u; i < n; ++i) {
        tag.bytes[i] = text[i];
    }
    tag.bytes[n] = '\0';
    return tag;
}

std::string_view fixed_tag_view(const OnlineFixedTag& tag) noexcept {
    std::size_t n = 0u;
    while (n < tag.bytes.size() && tag.bytes[n] != '\0') {
        ++n;
    }
    return std::string_view(tag.bytes.data(), n);
}

const char* wire_status_name(OnlineWireStatus status) noexcept {
    switch (status) {
        case OnlineWireStatus::ok: return "ok";
        case OnlineWireStatus::truncated: return "truncated";
        case OnlineWireStatus::bad_magic: return "bad_magic";
        case OnlineWireStatus::unsupported_version: return "unsupported_version";
        case OnlineWireStatus::unknown_packet_type: return "unknown_packet_type";
        case OnlineWireStatus::payload_too_large: return "payload_too_large";
        case OnlineWireStatus::length_mismatch: return "length_mismatch";
        case OnlineWireStatus::crc32_mismatch: return "crc32_mismatch";
        case OnlineWireStatus::fnv64_mismatch: return "fnv64_mismatch";
        case OnlineWireStatus::malformed_payload: return "malformed_payload";
        default: return "unknown";
    }
}

const char* seat_name(OnlineSeat seat) noexcept {
    switch (seat) {
        case OnlineSeat::host: return "host";
        case OnlineSeat::guest: return "guest";
        case OnlineSeat::coop_p3: return "coop_p3";
        case OnlineSeat::coop_p4: return "coop_p4";
        case OnlineSeat::spectator: return "spectator";
        default: return "unassigned";
    }
}

OnlineInviteCode encode_invite_code(std::uint32_t room_token, std::uint16_t salt) noexcept {
    OnlineInviteCode out{};
    const std::uint32_t token20 = room_token & 0xFFFFFu;
    const std::uint32_t check10 = invite_check10(token20, salt);
    const std::uint32_t mask20 = invite_mask20(check10, salt);
    const std::uint32_t packed30 = ((token20 ^ mask20) << 10u) | check10;
    for (std::size_t i = 0u; i < kOnlineInviteCodeLength; ++i) {
        const std::uint32_t shift = static_cast<std::uint32_t>((kOnlineInviteCodeLength - 1u - i) * 5u);
        const std::uint32_t sym = (packed30 >> shift) & 0x1Fu;
        out.text[i] = kCrockfordAlphabet[sym];
    }
    out.text[kOnlineInviteCodeLength] = '\0';
    out.valid = 1u;
    return out;
}

bool validate_invite_code(
    std::string_view code,
    OnlineInviteValidation& out,
    std::uint16_t salt) noexcept {
    if (code.size() != kOnlineInviteCodeLength) {
        return false;
    }

    std::uint32_t packed30 = 0u;
    OnlineInviteCode canonical{};
    for (std::size_t i = 0u; i < kOnlineInviteCodeLength; ++i) {
        const int sym = decode_crockford_char(code[i]);
        if (sym < 0) {
            return false;
        }
        packed30 = (packed30 << 5u) | static_cast<std::uint32_t>(sym);
        canonical.text[i] = kCrockfordAlphabet[static_cast<std::size_t>(sym)];
    }
    canonical.text[kOnlineInviteCodeLength] = '\0';
    canonical.valid = 1u;

    const std::uint32_t check10 = packed30 & 0x3FFu;
    const std::uint32_t scrambled20 = (packed30 >> 10u) & 0xFFFFFu;
    const std::uint32_t token20 = scrambled20 ^ invite_mask20(check10, salt);
    if (invite_check10(token20, salt) != check10) {
        return false;
    }

    out.valid = true;
    out.room_token = token20;
    out.canonical = canonical;
    return true;
}

bool encode_wire_packet(
    OnlinePacketType type,
    std::uint8_t flags,
    OnlineSeat sender_seat,
    std::uint64_t session_id,
    std::uint32_t sequence,
    const std::uint8_t* payload,
    std::uint16_t payload_size,
    OnlineWireFrame& out_frame) noexcept {
    if (payload_size > kOnlineMaxPayloadBytes) {
        return false;
    }
    if (payload_size > 0u && payload == nullptr) {
        return false;
    }
    if (!is_valid_packet_type(static_cast<std::uint8_t>(type))) {
        return false;
    }
    if (!is_valid_seat_or_unassigned(static_cast<std::uint8_t>(sender_seat))) {
        return false;
    }

    const std::uint16_t total_size = static_cast<std::uint16_t>(
        kOnlineWireHeaderSize + static_cast<std::size_t>(payload_size) + kOnlineWireTrailerSize);
    const std::uint32_t payload_crc = compute_crc32(payload, payload_size);

    std::uint8_t* dst = out_frame.bytes.data();
    std::memcpy(dst, kOnlineWireMagic.data(), kOnlineWireMagic.size());
    write_u16_le(dst + 8u, kOnlineProtocolVersion);
    dst[10] = static_cast<std::uint8_t>(type);
    dst[11] = flags;
    dst[12] = static_cast<std::uint8_t>(sender_seat);
    dst[13] = 0u;
    write_u16_le(dst + 14u, payload_size);
    write_u64_le(dst + 16u, session_id);
    write_u32_le(dst + 24u, sequence);
    write_u32_le(dst + 28u, payload_crc);

    if (payload_size > 0u) {
        std::memcpy(dst + kOnlineWireHeaderSize, payload, payload_size);
    }

    const std::uint64_t fnv64 = compute_fnv1a_64(dst, kOnlineWireHeaderSize + payload_size);
    write_u64_le(dst + kOnlineWireHeaderSize + payload_size, fnv64);
    out_frame.size = total_size;
    return true;
}

OnlineWireStatus decode_wire_packet(
    const std::uint8_t* data,
    std::size_t size,
    OnlineDecodedPacket& out_packet) noexcept {
    if (data == nullptr || size < kOnlineWireHeaderSize + kOnlineWireTrailerSize) {
        return OnlineWireStatus::truncated;
    }

    if (std::memcmp(data, kOnlineWireMagic.data(), kOnlineWireMagic.size()) != 0) {
        return OnlineWireStatus::bad_magic;
    }

    const std::uint16_t version = read_u16_le(data + 8u);
    if (version != kOnlineProtocolVersion) {
        return OnlineWireStatus::unsupported_version;
    }

    const std::uint8_t raw_type = data[10];
    if (!is_valid_packet_type(raw_type)) {
        return OnlineWireStatus::unknown_packet_type;
    }

    const std::uint8_t raw_seat = data[12];
    if (!is_valid_seat_or_unassigned(raw_seat)) {
        return OnlineWireStatus::malformed_payload;
    }

    const std::uint16_t payload_size = read_u16_le(data + 14u);
    if (payload_size > kOnlineMaxPayloadBytes) {
        return OnlineWireStatus::payload_too_large;
    }

    const std::size_t expected_total =
        kOnlineWireHeaderSize + static_cast<std::size_t>(payload_size) + kOnlineWireTrailerSize;
    if (size < expected_total) {
        return OnlineWireStatus::truncated;
    }
    if (size != expected_total) {
        return OnlineWireStatus::length_mismatch;
    }

    const std::uint32_t expected_crc32 = read_u32_le(data + 28u);
    const std::uint32_t actual_crc32 = compute_crc32(data + kOnlineWireHeaderSize, payload_size);
    if (actual_crc32 != expected_crc32) {
        return OnlineWireStatus::crc32_mismatch;
    }

    const std::uint64_t expected_fnv64 = read_u64_le(data + kOnlineWireHeaderSize + payload_size);
    const std::uint64_t actual_fnv64 = compute_fnv1a_64(data, kOnlineWireHeaderSize + payload_size);
    if (actual_fnv64 != expected_fnv64) {
        return OnlineWireStatus::fnv64_mismatch;
    }

    OnlineDecodedPacket decoded{};
    std::memcpy(decoded.header.magic.data(), data, kOnlineWireMagic.size());
    decoded.header.version = version;
    decoded.header.type = static_cast<OnlinePacketType>(raw_type);
    decoded.header.flags = data[11];
    decoded.header.sender_seat = static_cast<OnlineSeat>(raw_seat);
    decoded.header.reserved = data[13];
    decoded.header.payload_size = payload_size;
    decoded.header.session_id = read_u64_le(data + 16u);
    decoded.header.sequence = read_u32_le(data + 24u);
    decoded.header.payload_crc32 = expected_crc32;
    if (payload_size > 0u) {
        std::memcpy(decoded.payload.data(), data + kOnlineWireHeaderSize, payload_size);
    }

    out_packet = decoded;
    return OnlineWireStatus::ok;
}

bool encode_redundant_input_payload(
    const OnlineRedundantInputPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 28u) {
        return false;
    }
    if (!is_active_player_seat(payload.sender_seat)) {
        return false;
    }
    if (payload.sample_count == 0u || payload.sample_count > kOnlineMaxRedundantWindow) {
        return false;
    }
    if (payload.latest_frame + 1u < static_cast<std::uint32_t>(payload.sample_count)) {
        return false;
    }

    write_u32_le(out_bytes, payload.latest_frame);
    write_u32_le(out_bytes + 4u, payload.ack_confirmed_frame);
    out_bytes[8] = static_cast<std::uint8_t>(payload.sender_seat);
    out_bytes[9] = payload.sample_count;
    write_u16_le(out_bytes + 10u, payload.reserved);
    for (std::size_t i = 0u; i < kOnlineMaxRedundantWindow; ++i) {
        out_bytes[12u + i * 2u] = payload.samples[i].held;
        out_bytes[12u + i * 2u + 1u] = payload.samples[i].pressed;
    }
    out_size = 28u;
    return true;
}

bool decode_redundant_input_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineRedundantInputPayload& out_payload) noexcept {
    if (bytes == nullptr || size != 28u) {
        return false;
    }

    OnlineRedundantInputPayload tmp{};
    tmp.latest_frame = read_u32_le(bytes);
    tmp.ack_confirmed_frame = read_u32_le(bytes + 4u);
    const std::uint8_t raw_seat = bytes[8];
    if (!is_active_player_seat(static_cast<OnlineSeat>(raw_seat))) {
        return false;
    }
    tmp.sender_seat = static_cast<OnlineSeat>(raw_seat);
    tmp.sample_count = bytes[9];
    if (tmp.sample_count == 0u || tmp.sample_count > kOnlineMaxRedundantWindow) {
        return false;
    }
    if (tmp.latest_frame + 1u < static_cast<std::uint32_t>(tmp.sample_count)) {
        return false;
    }
    tmp.reserved = read_u16_le(bytes + 10u);
    for (std::size_t i = 0u; i < kOnlineMaxRedundantWindow; ++i) {
        tmp.samples[i].held = bytes[12u + i * 2u];
        tmp.samples[i].pressed = bytes[12u + i * 2u + 1u];
    }

    out_payload = tmp;
    return true;
}

bool encode_lockstep_bundle_payload(
    const OnlineLockstepBundlePayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 68u) {
        return false;
    }
    if (payload.frame_count == 0u || payload.frame_count > kOnlineMaxBundleFrames) {
        return false;
    }
    if ((payload.active_seat_mask & 0xF0u) != 0u) {
        return false;
    }

    out_bytes[0] = payload.frame_count;
    out_bytes[1] = payload.active_seat_mask;
    write_u16_le(out_bytes + 2u, payload.reserved);
    for (std::size_t r = 0u; r < kOnlineMaxBundleFrames; ++r) {
        std::uint8_t* row = out_bytes + 4u + r * 16u;
        write_u32_le(row, payload.frames[r].frame);
        row[4] = payload.frames[r].seat_mask;
        row[5] = payload.frames[r].reserved[0];
        row[6] = payload.frames[r].reserved[1];
        row[7] = payload.frames[r].reserved[2];
        for (std::size_t s = 0u; s < kOnlineMaxActiveSeats; ++s) {
            row[8u + s * 2u] = payload.frames[r].seat_inputs[s].held;
            row[8u + s * 2u + 1u] = payload.frames[r].seat_inputs[s].pressed;
        }
    }
    out_size = 68u;
    return true;
}

bool decode_lockstep_bundle_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineLockstepBundlePayload& out_payload) noexcept {
    if (bytes == nullptr || size != 68u) {
        return false;
    }

    OnlineLockstepBundlePayload tmp{};
    tmp.frame_count = bytes[0];
    tmp.active_seat_mask = bytes[1];
    tmp.reserved = read_u16_le(bytes + 2u);
    if (tmp.frame_count == 0u || tmp.frame_count > kOnlineMaxBundleFrames) {
        return false;
    }
    if ((tmp.active_seat_mask & 0xF0u) != 0u) {
        return false;
    }
    for (std::size_t r = 0u; r < kOnlineMaxBundleFrames; ++r) {
        const std::uint8_t* row = bytes + 4u + r * 16u;
        tmp.frames[r].frame = read_u32_le(row);
        tmp.frames[r].seat_mask = row[4];
        if ((tmp.frames[r].seat_mask & 0xF0u) != 0u) {
            return false;
        }
        tmp.frames[r].reserved[0] = row[5];
        tmp.frames[r].reserved[1] = row[6];
        tmp.frames[r].reserved[2] = row[7];
        for (std::size_t s = 0u; s < kOnlineMaxActiveSeats; ++s) {
            tmp.frames[r].seat_inputs[s].held = row[8u + s * 2u];
            tmp.frames[r].seat_inputs[s].pressed = row[8u + s * 2u + 1u];
        }
    }

    out_payload = tmp;
    return true;
}

bool encode_state_checksum_payload(
    const OnlineStateChecksumPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 24u) {
        return false;
    }
    if (!is_active_player_seat(payload.sender_seat)) {
        return false;
    }

    write_u32_le(out_bytes, payload.frame);
    out_bytes[4] = static_cast<std::uint8_t>(payload.sender_seat);
    out_bytes[5] = payload.reserved[0];
    out_bytes[6] = payload.reserved[1];
    out_bytes[7] = payload.reserved[2];
    write_u64_le(out_bytes + 8u, payload.state_checksum64);
    write_u32_le(out_bytes + 16u, payload.input_digest32);
    write_u32_le(out_bytes + 20u, payload.reserved2);
    out_size = 24u;
    return true;
}

bool decode_state_checksum_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineStateChecksumPayload& out_payload) noexcept {
    if (bytes == nullptr || size != 24u) {
        return false;
    }

    OnlineStateChecksumPayload tmp{};
    tmp.frame = read_u32_le(bytes);
    if (!is_active_player_seat(static_cast<OnlineSeat>(bytes[4]))) {
        return false;
    }
    tmp.sender_seat = static_cast<OnlineSeat>(bytes[4]);
    tmp.reserved[0] = bytes[5];
    tmp.reserved[1] = bytes[6];
    tmp.reserved[2] = bytes[7];
    tmp.state_checksum64 = read_u64_le(bytes + 8u);
    tmp.input_digest32 = read_u32_le(bytes + 16u);
    tmp.reserved2 = read_u32_le(bytes + 20u);

    out_payload = tmp;
    return true;
}

bool encode_desync_alert_payload(
    const DesyncReport& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 32u) {
        return false;
    }
    if (!is_active_player_seat(payload.local_seat) || !is_active_player_seat(payload.remote_seat)) {
        return false;
    }

    out_bytes[0] = payload.detected ? 1u : 0u;
    out_bytes[1] = static_cast<std::uint8_t>(payload.local_seat);
    out_bytes[2] = static_cast<std::uint8_t>(payload.remote_seat);
    out_bytes[3] = payload.reserved;
    write_u32_le(out_bytes + 4u, payload.frame);
    write_u64_le(out_bytes + 8u, payload.local_checksum64);
    write_u64_le(out_bytes + 16u, payload.remote_checksum64);
    write_u32_le(out_bytes + 24u, payload.local_input_digest32);
    write_u32_le(out_bytes + 28u, payload.remote_input_digest32);
    out_size = 32u;
    return true;
}

bool decode_desync_alert_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    DesyncReport& out_payload) noexcept {
    if (bytes == nullptr || size != 32u) {
        return false;
    }
    if (bytes[0] > 1u) {
        return false;
    }
    if (!is_active_player_seat(static_cast<OnlineSeat>(bytes[1])) ||
        !is_active_player_seat(static_cast<OnlineSeat>(bytes[2]))) {
        return false;
    }

    DesyncReport tmp{};
    tmp.detected = bytes[0] != 0u;
    tmp.local_seat = static_cast<OnlineSeat>(bytes[1]);
    tmp.remote_seat = static_cast<OnlineSeat>(bytes[2]);
    tmp.reserved = bytes[3];
    tmp.frame = read_u32_le(bytes + 4u);
    tmp.local_checksum64 = read_u64_le(bytes + 8u);
    tmp.remote_checksum64 = read_u64_le(bytes + 16u);
    tmp.local_input_digest32 = read_u32_le(bytes + 24u);
    tmp.remote_input_digest32 = read_u32_le(bytes + 28u);

    out_payload = tmp;
    return true;
}

bool encode_disconnect_payload(
    const OnlineDisconnectPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 16u) {
        return false;
    }
    if (static_cast<std::uint8_t>(payload.seat) > static_cast<std::uint8_t>(OnlineSeat::spectator)) {
        return false;
    }
    if (!is_valid_disconnect_reason(static_cast<std::uint8_t>(payload.reason))) {
        return false;
    }

    out_bytes[0] = static_cast<std::uint8_t>(payload.seat);
    out_bytes[1] = static_cast<std::uint8_t>(payload.reason);
    out_bytes[2] = payload.allow_reconnect ? 1u : 0u;
    out_bytes[3] = payload.reserved;
    write_u32_le(out_bytes + 4u, payload.at_frame);
    write_u32_le(out_bytes + 8u, payload.grace_window_frames);
    write_u32_le(out_bytes + 12u, payload.reconnect_token);
    out_size = 16u;
    return true;
}

bool decode_disconnect_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineDisconnectPayload& out_payload) noexcept {
    if (bytes == nullptr || size != 16u) {
        return false;
    }
    if (bytes[0] > static_cast<std::uint8_t>(OnlineSeat::spectator)) {
        return false;
    }
    if (!is_valid_disconnect_reason(bytes[1]) || bytes[2] > 1u) {
        return false;
    }

    OnlineDisconnectPayload tmp{};
    tmp.seat = static_cast<OnlineSeat>(bytes[0]);
    tmp.reason = static_cast<OnlineDisconnectReason>(bytes[1]);
    tmp.allow_reconnect = bytes[2];
    tmp.reserved = bytes[3];
    tmp.at_frame = read_u32_le(bytes + 4u);
    tmp.grace_window_frames = read_u32_le(bytes + 8u);
    tmp.reconnect_token = read_u32_le(bytes + 12u);

    out_payload = tmp;
    return true;
}

bool encode_reconnect_request_payload(
    const OnlineReconnectRequestPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 16u) {
        return false;
    }
    if (!is_active_player_seat(payload.seat)) {
        return false;
    }

    out_bytes[0] = static_cast<std::uint8_t>(payload.seat);
    out_bytes[1] = payload.reserved[0];
    out_bytes[2] = payload.reserved[1];
    out_bytes[3] = payload.reserved[2];
    write_u32_le(out_bytes + 4u, payload.reconnect_token);
    write_u32_le(out_bytes + 8u, payload.last_confirmed_frame);
    write_u32_le(out_bytes + 12u, payload.client_nonce);
    out_size = 16u;
    return true;
}

bool decode_reconnect_request_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineReconnectRequestPayload& out_payload) noexcept {
    if (bytes == nullptr || size != 16u) {
        return false;
    }
    if (!is_active_player_seat(static_cast<OnlineSeat>(bytes[0]))) {
        return false;
    }

    OnlineReconnectRequestPayload tmp{};
    tmp.seat = static_cast<OnlineSeat>(bytes[0]);
    tmp.reserved[0] = bytes[1];
    tmp.reserved[1] = bytes[2];
    tmp.reserved[2] = bytes[3];
    tmp.reconnect_token = read_u32_le(bytes + 4u);
    tmp.last_confirmed_frame = read_u32_le(bytes + 8u);
    tmp.client_nonce = read_u32_le(bytes + 12u);

    out_payload = tmp;
    return true;
}

bool encode_reconnect_handoff_payload(
    const OnlineReconnectHandoffPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || payload.state_blob_size > kOnlineMaxReconnectStateBytes) {
        return false;
    }
    if (!is_active_player_seat(payload.seat)) {
        return false;
    }
    const std::size_t total = 24u + static_cast<std::size_t>(payload.state_blob_size);
    if (capacity < total) {
        return false;
    }

    out_bytes[0] = static_cast<std::uint8_t>(payload.seat);
    out_bytes[1] = payload.accepted ? 1u : 0u;
    out_bytes[2] = payload.active_seat_mask;
    out_bytes[3] = payload.reserved;
    write_u32_le(out_bytes + 4u, payload.resume_frame);
    write_u32_le(out_bytes + 8u, payload.grace_deadline_frame);
    write_u32_le(out_bytes + 12u, payload.state_blob_size);
    write_u64_le(out_bytes + 16u, payload.state_checksum64);
    if (payload.state_blob_size > 0u) {
        std::memcpy(out_bytes + 24u, payload.state_blob.data(), payload.state_blob_size);
    }
    out_size = static_cast<std::uint16_t>(total);
    return true;
}

bool decode_reconnect_handoff_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineReconnectHandoffPayload& out_payload) noexcept {
    if (bytes == nullptr || size < 24u) {
        return false;
    }
    if (!is_active_player_seat(static_cast<OnlineSeat>(bytes[0]))) {
        return false;
    }
    if (bytes[1] > 1u || (bytes[2] & 0xF0u) != 0u) {
        return false;
    }

    const std::uint32_t blob_size = read_u32_le(bytes + 12u);
    if (blob_size > kOnlineMaxReconnectStateBytes || size != 24u + static_cast<std::size_t>(blob_size)) {
        return false;
    }

    OnlineReconnectHandoffPayload tmp{};
    tmp.seat = static_cast<OnlineSeat>(bytes[0]);
    tmp.accepted = bytes[1];
    tmp.active_seat_mask = bytes[2];
    tmp.reserved = bytes[3];
    tmp.resume_frame = read_u32_le(bytes + 4u);
    tmp.grace_deadline_frame = read_u32_le(bytes + 8u);
    tmp.state_blob_size = blob_size;
    tmp.state_checksum64 = read_u64_le(bytes + 16u);
    if (blob_size > 0u) {
        std::memcpy(tmp.state_blob.data(), bytes + 24u, blob_size);
    }

    out_payload = tmp;
    return true;
}

bool encode_ping_pong_payload(
    const OnlinePingPongPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 16u) {
        return false;
    }
    write_u32_le(out_bytes, payload.nonce);
    write_u32_le(out_bytes + 4u, payload.reserved);
    write_u64_le(out_bytes + 8u, payload.timestamp_ms);
    out_size = 16u;
    return true;
}

bool decode_ping_pong_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlinePingPongPayload& out_payload) noexcept {
    if (bytes == nullptr || size != 16u) {
        return false;
    }
    OnlinePingPongPayload tmp{};
    tmp.nonce = read_u32_le(bytes);
    tmp.reserved = read_u32_le(bytes + 4u);
    tmp.timestamp_ms = read_u64_le(bytes + 8u);
    out_payload = tmp;
    return true;
}

bool encode_snapshot_chunk_payload(
    const OnlineSnapshotChunkPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || payload.generation == 0u) {
        return false;
    }
    if (payload.total_chunks == 0u || payload.total_chunks > kOnlineMaxSnapshotChunks ||
        payload.chunk_index >= payload.total_chunks) {
        return false;
    }
    if (payload.total_snapshot_bytes > kOnlineMaxStreamingSnapshotBytes ||
        payload.chunk_bytes > kOnlineSnapshotChunkDataBytes) {
        return false;
    }
    const std::size_t offset = static_cast<std::size_t>(payload.chunk_index) * kOnlineSnapshotChunkDataBytes;
    if (offset + payload.chunk_bytes > payload.total_snapshot_bytes) {
        return false;
    }
    if (payload.chunk_index + 1u < payload.total_chunks && payload.chunk_bytes != kOnlineSnapshotChunkDataBytes) {
        return false;
    }
    if (payload.chunk_index + 1u == payload.total_chunks &&
        offset + payload.chunk_bytes != payload.total_snapshot_bytes) {
        return false;
    }
    if (!is_valid_seat_or_unassigned(static_cast<std::uint8_t>(payload.target_seat)) ||
        payload.target_seat == OnlineSeat::unassigned ||
        (payload.active_seat_mask & 0xF0u) != 0u) {
        return false;
    }
    const std::size_t total_wire = 36u + static_cast<std::size_t>(payload.chunk_bytes);
    if (capacity < total_wire) {
        return false;
    }

    write_u32_le(out_bytes, payload.generation);
    write_u32_le(out_bytes + 4u, payload.snapshot_frame);
    write_u32_le(out_bytes + 8u, payload.total_snapshot_bytes);
    write_u32_le(out_bytes + 12u, payload.full_snapshot_crc32);
    write_u64_le(out_bytes + 16u, payload.full_state_checksum64);
    write_u32_le(out_bytes + 24u, payload.chunk_crc32);
    write_u16_le(out_bytes + 28u, payload.chunk_index);
    write_u16_le(out_bytes + 30u, payload.total_chunks);
    write_u16_le(out_bytes + 32u, payload.chunk_bytes);
    out_bytes[34] = static_cast<std::uint8_t>(payload.target_seat);
    out_bytes[35] = payload.active_seat_mask;
    if (payload.chunk_bytes > 0u) {
        std::memcpy(out_bytes + 36u, payload.data.data(), payload.chunk_bytes);
    }
    out_size = static_cast<std::uint16_t>(total_wire);
    return true;
}

bool decode_snapshot_chunk_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineSnapshotChunkPayload& out_payload) noexcept {
    if (bytes == nullptr || size < 36u) {
        return false;
    }

    const std::uint32_t generation = read_u32_le(bytes);
    const std::uint32_t snapshot_frame = read_u32_le(bytes + 4u);
    const std::uint32_t total_snapshot_bytes = read_u32_le(bytes + 8u);
    const std::uint32_t full_snapshot_crc32 = read_u32_le(bytes + 12u);
    const std::uint64_t full_state_checksum64 = read_u64_le(bytes + 16u);
    const std::uint32_t chunk_crc32 = read_u32_le(bytes + 24u);
    const std::uint16_t chunk_index = read_u16_le(bytes + 28u);
    const std::uint16_t total_chunks = read_u16_le(bytes + 30u);
    const std::uint16_t chunk_bytes = read_u16_le(bytes + 32u);
    const std::uint8_t raw_seat = bytes[34];
    const std::uint8_t active_mask = bytes[35];

    if (generation == 0u ||
        total_chunks == 0u || total_chunks > kOnlineMaxSnapshotChunks ||
        chunk_index >= total_chunks ||
        total_snapshot_bytes > kOnlineMaxStreamingSnapshotBytes ||
        chunk_bytes > kOnlineSnapshotChunkDataBytes) {
        return false;
    }
    if (raw_seat > static_cast<std::uint8_t>(OnlineSeat::spectator) || (active_mask & 0xF0u) != 0u) {
        return false;
    }
    if (size != 36u + static_cast<std::size_t>(chunk_bytes)) {
        return false;
    }
    const std::size_t offset = static_cast<std::size_t>(chunk_index) * kOnlineSnapshotChunkDataBytes;
    if (offset + chunk_bytes > total_snapshot_bytes) {
        return false;
    }
    if (chunk_index + 1u < total_chunks && chunk_bytes != kOnlineSnapshotChunkDataBytes) {
        return false;
    }
    if (chunk_index + 1u == total_chunks && offset + chunk_bytes != total_snapshot_bytes) {
        return false;
    }
    if (compute_crc32(bytes + 36u, chunk_bytes) != chunk_crc32) {
        return false;
    }

    OnlineSnapshotChunkPayload tmp{};
    tmp.generation = generation;
    tmp.snapshot_frame = snapshot_frame;
    tmp.total_snapshot_bytes = total_snapshot_bytes;
    tmp.full_snapshot_crc32 = full_snapshot_crc32;
    tmp.full_state_checksum64 = full_state_checksum64;
    tmp.chunk_crc32 = chunk_crc32;
    tmp.chunk_index = chunk_index;
    tmp.total_chunks = total_chunks;
    tmp.chunk_bytes = chunk_bytes;
    tmp.target_seat = static_cast<OnlineSeat>(raw_seat);
    tmp.active_seat_mask = active_mask;
    if (chunk_bytes > 0u) {
        std::memcpy(tmp.data.data(), bytes + 36u, chunk_bytes);
    }

    out_payload = tmp;
    return true;
}

bool encode_host_migration_payload(
    const OnlineHostMigrationPayload& payload,
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::uint16_t& out_size) noexcept {
    if (out_bytes == nullptr || capacity < 32u) {
        return false;
    }
    if (!is_active_player_seat(payload.old_host_seat) ||
        !is_active_player_seat(payload.new_host_seat) ||
        payload.old_host_seat == payload.new_host_seat) {
        return false;
    }
    if ((payload.active_seat_mask & 0xF0u) != 0u ||
        !is_valid_disconnect_reason(static_cast<std::uint8_t>(payload.reason)) ||
        payload.migration_epoch == 0u) {
        return false;
    }

    out_bytes[0] = static_cast<std::uint8_t>(payload.old_host_seat);
    out_bytes[1] = static_cast<std::uint8_t>(payload.new_host_seat);
    out_bytes[2] = payload.active_seat_mask;
    out_bytes[3] = static_cast<std::uint8_t>(payload.reason);
    write_u32_le(out_bytes + 4u, payload.migration_epoch);
    write_u32_le(out_bytes + 8u, payload.at_frame);
    write_u32_le(out_bytes + 12u, payload.reserved);
    write_u64_le(out_bytes + 16u, payload.new_host_uid);
    write_u64_le(out_bytes + 24u, payload.state_checksum64);
    out_size = 32u;
    return true;
}

bool decode_host_migration_payload(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineHostMigrationPayload& out_payload) noexcept {
    if (bytes == nullptr || size != 32u) {
        return false;
    }
    const OnlineSeat old_seat = static_cast<OnlineSeat>(bytes[0]);
    const OnlineSeat new_seat = static_cast<OnlineSeat>(bytes[1]);
    if (!is_active_player_seat(old_seat) || !is_active_player_seat(new_seat) || old_seat == new_seat) {
        return false;
    }
    if ((bytes[2] & 0xF0u) != 0u || !is_valid_disconnect_reason(bytes[3])) {
        return false;
    }
    const std::uint32_t epoch = read_u32_le(bytes + 4u);
    if (epoch == 0u) {
        return false;
    }

    OnlineHostMigrationPayload tmp{};
    tmp.old_host_seat = old_seat;
    tmp.new_host_seat = new_seat;
    tmp.active_seat_mask = bytes[2];
    tmp.reason = static_cast<OnlineDisconnectReason>(bytes[3]);
    tmp.migration_epoch = epoch;
    tmp.at_frame = read_u32_le(bytes + 8u);
    tmp.reserved = read_u32_le(bytes + 12u);
    tmp.new_host_uid = read_u64_le(bytes + 16u);
    tmp.state_checksum64 = read_u64_le(bytes + 24u);

    out_payload = tmp;
    return true;
}

void OnlineSnapshotStreamAssembler::reset() noexcept {
    active_ = false;
    complete_ = false;
    generation_locked_ = false;
    generation_ = 0u;
    snapshot_frame_ = 0u;
    total_snapshot_bytes_ = 0u;
    full_snapshot_crc32_ = 0u;
    full_state_checksum64_ = 0u;
    total_chunks_ = 0u;
    received_chunks_count_ = 0u;
    received_mask_ = 0u;
    target_seat_ = OnlineSeat::spectator;
    active_seat_mask_ = 0u;
    buffer_.fill(0u);
}

void OnlineSnapshotStreamAssembler::begin_expected_generation(std::uint32_t generation) noexcept {
    reset();
    if (generation != 0u) {
        generation_locked_ = true;
        generation_ = generation;
    }
}

OnlineChunkStatus OnlineSnapshotStreamAssembler::push_chunk(const OnlineSnapshotChunkPayload& chunk) noexcept {
    if (complete_) {
        return OnlineChunkStatus::already_complete;
    }
    if (chunk.generation == 0u ||
        chunk.total_chunks == 0u || chunk.total_chunks > kOnlineMaxSnapshotChunks ||
        chunk.chunk_index >= chunk.total_chunks ||
        chunk.total_snapshot_bytes > kOnlineMaxStreamingSnapshotBytes ||
        chunk.chunk_bytes > kOnlineSnapshotChunkDataBytes) {
        return OnlineChunkStatus::invalid_chunk;
    }
    if (static_cast<std::uint8_t>(chunk.target_seat) > static_cast<std::uint8_t>(OnlineSeat::spectator) ||
        (chunk.active_seat_mask & 0xF0u) != 0u) {
        return OnlineChunkStatus::invalid_chunk;
    }
    const std::size_t offset = static_cast<std::size_t>(chunk.chunk_index) * kOnlineSnapshotChunkDataBytes;
    if (offset + chunk.chunk_bytes > chunk.total_snapshot_bytes) {
        return OnlineChunkStatus::length_mismatch;
    }
    if (chunk.chunk_index + 1u < chunk.total_chunks && chunk.chunk_bytes != kOnlineSnapshotChunkDataBytes) {
        return OnlineChunkStatus::length_mismatch;
    }
    if (chunk.chunk_index + 1u == chunk.total_chunks && offset + chunk.chunk_bytes != chunk.total_snapshot_bytes) {
        return OnlineChunkStatus::length_mismatch;
    }
    if (compute_crc32(chunk.data.data(), chunk.chunk_bytes) != chunk.chunk_crc32) {
        return OnlineChunkStatus::crc_mismatch;
    }
    if (generation_locked_ && chunk.generation != generation_) {
        return OnlineChunkStatus::generation_mismatch;
    }

    if (active_) {
        if (chunk.generation != generation_) {
            return OnlineChunkStatus::generation_mismatch;
        }
        if (chunk.snapshot_frame != snapshot_frame_ ||
            chunk.total_snapshot_bytes != total_snapshot_bytes_ ||
            chunk.total_chunks != total_chunks_ ||
            chunk.full_snapshot_crc32 != full_snapshot_crc32_ ||
            chunk.full_state_checksum64 != full_state_checksum64_ ||
            chunk.target_seat != target_seat_ ||
            chunk.active_seat_mask != active_seat_mask_) {
            return OnlineChunkStatus::invalid_chunk;
        }
    }

    const std::uint32_t bit = 1u << chunk.chunk_index;
    if (active_ && (received_mask_ & bit) != 0u) {
        if (chunk.chunk_bytes > 0u &&
            std::memcmp(buffer_.data() + offset, chunk.data.data(), chunk.chunk_bytes) != 0) {
            return OnlineChunkStatus::crc_mismatch;
        }
        return OnlineChunkStatus::duplicate_ignored;
    }

    const bool was_active = active_;
    if (!was_active) {
        active_ = true;
        generation_ = chunk.generation;
        snapshot_frame_ = chunk.snapshot_frame;
        total_snapshot_bytes_ = chunk.total_snapshot_bytes;
        full_snapshot_crc32_ = chunk.full_snapshot_crc32;
        full_state_checksum64_ = chunk.full_state_checksum64;
        total_chunks_ = chunk.total_chunks;
        target_seat_ = chunk.target_seat;
        active_seat_mask_ = chunk.active_seat_mask;
    }

    if (chunk.chunk_bytes > 0u) {
        std::memcpy(buffer_.data() + offset, chunk.data.data(), chunk.chunk_bytes);
    }
    received_mask_ |= bit;
    ++received_chunks_count_;

    if (received_chunks_count_ == total_chunks_) {
        if (compute_crc32(buffer_.data(), total_snapshot_bytes_) != full_snapshot_crc32_) {
            // Roll back this final chunk atomically without declaring completion.
            if (chunk.chunk_bytes > 0u) {
                std::memset(buffer_.data() + offset, 0, chunk.chunk_bytes);
            }
            received_mask_ &= ~bit;
            --received_chunks_count_;
            if (!was_active) {
                active_ = false;
                if (!generation_locked_) {
                    generation_ = 0u;
                }
                snapshot_frame_ = 0u;
                total_snapshot_bytes_ = 0u;
                full_snapshot_crc32_ = 0u;
                full_state_checksum64_ = 0u;
                total_chunks_ = 0u;
                target_seat_ = OnlineSeat::spectator;
                active_seat_mask_ = 0u;
            }
            return OnlineChunkStatus::crc_mismatch;
        }
        complete_ = true;
        return OnlineChunkStatus::completed;
    }
    return OnlineChunkStatus::accepted;
}

OnlineRoomDirectory::OnlineRoomDirectory(std::uint64_t seed, std::uint16_t invite_salt) noexcept
    : prng_state_(seed == 0u ? 0x434D4A32ULL : seed), invite_salt_(invite_salt) {}

std::uint32_t OnlineRoomDirectory::next_u32() noexcept {
    return splitmix32(prng_state_);
}

OnlineRoomState* OnlineRoomDirectory::find_room_mut(std::uint64_t session_id) noexcept {
    for (auto& room : rooms_) {
        if (room.active && room.session_id == session_id) {
            return &room;
        }
    }
    return nullptr;
}

OnlineRoomRejectReason OnlineRoomDirectory::create_invited_room(
    const OnlineRoomConfig& config,
    std::uint64_t host_uid,
    std::string_view host_tag,
    OnlineRoomState& out_room) noexcept {
    return create_invited_room_at(config, host_uid, host_tag, 0u, 0u, out_room);
}

OnlineRoomRejectReason OnlineRoomDirectory::create_invited_room_at(
    const OnlineRoomConfig& config,
    std::uint64_t host_uid,
    std::string_view host_tag,
    std::uint64_t invite_expire_frame,
    std::uint64_t now_frame,
    OnlineRoomState& out_room) noexcept {
    if (!valid_room_config(config) || host_uid == 0u) {
        return OnlineRoomRejectReason::invalid_config;
    }
    if (invite_expire_frame != 0u && invite_expire_frame <= now_frame) {
        return OnlineRoomRejectReason::invalid_config;
    }

    OnlineRoomState* free_slot = nullptr;
    for (auto& room : rooms_) {
        if (!room.active) {
            free_slot = &room;
            break;
        }
    }
    if (free_slot == nullptr) {
        return OnlineRoomRejectReason::room_full;
    }

    std::uint32_t chosen_token = 0u;
    for (std::size_t attempt = 0u; attempt < kOnlineMaxRooms * 2u; ++attempt) {
        const std::uint32_t candidate = ((next_token_++) ^ (next_u32() & 0xFFFFFu)) & 0xFFFFFu;
        if (candidate == 0u) {
            continue;
        }
        bool collision = false;
        for (const auto& r : rooms_) {
            if (r.active && r.room_token == candidate) {
                collision = true;
                break;
            }
        }
        if (!collision) {
            chosen_token = candidate;
            break;
        }
    }
    if (chosen_token == 0u) {
        return OnlineRoomRejectReason::room_full;
    }

    OnlineRoomState created{};
    created.active = true;
    created.started = false;
    created.participant_count = 1u;
    created.active_seat_mask = 0x01u;
    created.lobby_state = OnlineLobbyState::waiting;
    created.room_token = chosen_token;
    created.rematch_count = 0u;
    created.session_id = (static_cast<std::uint64_t>(next_u32()) << 32u) | static_cast<std::uint64_t>(next_session_id_++);
    created.host_uid = host_uid;
    created.invite_expire_frame = invite_expire_frame;
    created.invite_code = encode_invite_code(chosen_token, invite_salt_);
    created.config = config;
    if (created.config.rng_seed == 0u) {
        created.config.rng_seed = next_u32();
    }

    created.participants[0].seat = OnlineSeat::host;
    created.participants[0].team = default_team_for_seat(OnlineSeat::host);
    created.participants[0].state = OnlineSeatConnectionState::connected;
    created.participants[0].ready = 1u;
    created.participants[0].player_uid = host_uid;
    created.participants[0].player_tag = make_fixed_tag(host_tag);

    *free_slot = created;
    out_room = created;
    return OnlineRoomRejectReason::none;
}

const OnlineRoomState* OnlineRoomDirectory::lookup_room_by_code(
    std::string_view code,
    std::uint64_t now_frame) const noexcept {
    OnlineInviteValidation val{};
    if (!validate_invite_code(code, val, invite_salt_)) {
        return nullptr;
    }
    for (const auto& room : rooms_) {
        if (room.active && room.room_token == val.room_token) {
            if (room.invite_expire_frame != 0u && now_frame >= room.invite_expire_frame) {
                return nullptr;
            }
            return &room;
        }
    }
    return nullptr;
}

const OnlineRoomState* OnlineRoomDirectory::lookup_room_by_session(std::uint64_t session_id) const noexcept {
    for (const auto& room : rooms_) {
        if (room.active && room.session_id == session_id) {
            return &room;
        }
    }
    return nullptr;
}

bool OnlineRoomDirectory::is_rate_limited(std::uint64_t source_uid, std::uint64_t now_frame) const noexcept {
    for (const auto& entry : rate_limits_) {
        if (entry.occupied && entry.source_uid == source_uid) {
            return entry.cooldown_until_frame > now_frame;
        }
    }
    return false;
}

void OnlineRoomDirectory::record_malformed_join(std::uint64_t source_uid, std::uint64_t now_frame) noexcept {
    std::size_t chosen = rate_limits_.size();
    std::size_t free_idx = rate_limits_.size();
    std::size_t oldest_idx = 0u;
    for (std::size_t i = 0u; i < rate_limits_.size(); ++i) {
        const JoinRateLimitEntry& entry = rate_limits_[i];
        if (entry.occupied && entry.source_uid == source_uid) {
            chosen = i;
            break;
        }
        if (!entry.occupied && free_idx == rate_limits_.size()) {
            free_idx = i;
        }
        if (entry.last_fail_frame < rate_limits_[oldest_idx].last_fail_frame) {
            oldest_idx = i;
        }
    }
    if (chosen == rate_limits_.size()) {
        chosen = (free_idx < rate_limits_.size()) ? free_idx : oldest_idx;
    }
    if (chosen >= rate_limits_.size()) {
        chosen = 0u;
    }
    JoinRateLimitEntry& slot = rate_limits_[chosen];
    if (!slot.occupied || slot.source_uid != source_uid || (now_frame > slot.last_fail_frame + 120u)) {
        slot.occupied = true;
        slot.source_uid = source_uid;
        slot.fail_count = 1u;
        slot.last_fail_frame = now_frame;
        slot.cooldown_until_frame = 0u;
        return;
    }
    slot.last_fail_frame = now_frame;
    ++slot.fail_count;
    if (slot.fail_count >= 3u) {
        slot.cooldown_until_frame = now_frame + 60u;
    }
}

void OnlineRoomDirectory::clear_rate_limit(std::uint64_t source_uid) noexcept {
    for (auto& entry : rate_limits_) {
        if (entry.occupied && entry.source_uid == source_uid) {
            entry = JoinRateLimitEntry{};
            return;
        }
    }
}

void OnlineRoomDirectory::refresh_lobby_ready_state(OnlineRoomState& room) noexcept {
    if (room.lobby_state != OnlineLobbyState::waiting &&
        room.lobby_state != OnlineLobbyState::ready_check) {
        return;
    }
    std::uint8_t active_players = 0u;
    for (std::size_t i = 0u; i < room.participant_count; ++i) {
        if (is_active_player_seat(room.participants[i].seat)) {
            ++active_players;
        }
    }
    room.lobby_state = (active_players >= 2u) ? OnlineLobbyState::ready_check : OnlineLobbyState::waiting;
}

OnlineRoomRejectReason OnlineRoomDirectory::join_room_by_code(
    std::string_view code,
    std::uint64_t player_uid,
    std::string_view player_tag,
    OnlineSeat requested_seat,
    OnlineMatchMode client_mode,
    std::uint32_t client_ruleset_crc32,
    OnlineSeat& out_assigned_seat,
    OnlineRoomState& out_room,
    std::uint64_t now_frame) noexcept {
    if (is_rate_limited(player_uid, now_frame)) {
        return OnlineRoomRejectReason::rate_limited;
    }
    if (player_uid == 0u) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::invalid_config;
    }

    OnlineInviteValidation val{};
    if (!validate_invite_code(code, val, invite_salt_)) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::invalid_invite_code;
    }

    OnlineRoomState* room = nullptr;
    for (auto& r : rooms_) {
        if (r.active && r.room_token == val.room_token) {
            room = &r;
            break;
        }
    }
    if (room == nullptr) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::room_not_found;
    }
    if (room->invite_expire_frame != 0u && now_frame >= room->invite_expire_frame) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::invite_expired;
    }
    if (room->started || room->lobby_state == OnlineLobbyState::in_match) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::match_already_started;
    }
    if (room->lobby_state == OnlineLobbyState::rules_locked && requested_seat != OnlineSeat::spectator) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::invalid_lobby_state;
    }
    if (client_mode != room->config.mode) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::mode_mismatch;
    }
    if (client_ruleset_crc32 != room->config.ruleset_crc32) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::ruleset_mismatch;
    }

    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        if (room->participants[i].player_uid == player_uid) {
            record_malformed_join(player_uid, now_frame);
            return OnlineRoomRejectReason::duplicate_player;
        }
    }

    if (room->participant_count >= kOnlineMaxRoomParticipants) {
        record_malformed_join(player_uid, now_frame);
        return OnlineRoomRejectReason::room_full;
    }

    OnlineSeat assigned = OnlineSeat::unassigned;
    if (requested_seat == OnlineSeat::spectator) {
        std::uint8_t spec_count = 0u;
        for (std::size_t i = 0u; i < room->participant_count; ++i) {
            if (room->participants[i].seat == OnlineSeat::spectator) {
                ++spec_count;
            }
        }
        if (spec_count >= room->config.spectator_cap) {
            record_malformed_join(player_uid, now_frame);
            return OnlineRoomRejectReason::spectators_full;
        }
        assigned = OnlineSeat::spectator;
    } else if (requested_seat == OnlineSeat::unassigned) {
        for (std::uint8_t idx = 0u; idx < room->config.participant_cap; ++idx) {
            if ((room->active_seat_mask & static_cast<std::uint8_t>(1u << idx)) == 0u) {
                assigned = index_to_active_seat(idx);
                break;
            }
        }
        if (assigned == OnlineSeat::unassigned) {
            record_malformed_join(player_uid, now_frame);
            return OnlineRoomRejectReason::room_full;
        }
    } else {
        const std::uint8_t idx = seat_to_index(requested_seat);
        if (idx >= room->config.participant_cap) {
            record_malformed_join(player_uid, now_frame);
            return OnlineRoomRejectReason::invalid_config;
        }
        if ((room->active_seat_mask & static_cast<std::uint8_t>(1u << idx)) != 0u) {
            record_malformed_join(player_uid, now_frame);
            return OnlineRoomRejectReason::seat_taken;
        }
        assigned = requested_seat;
    }

    OnlineParticipantEntry& slot = room->participants[room->participant_count];
    slot.seat = assigned;
    slot.team = default_team_for_seat(assigned);
    slot.state = OnlineSeatConnectionState::connected;
    slot.ready = (assigned == OnlineSeat::spectator) ? 1u : 0u;
    slot.player_uid = player_uid;
    slot.player_tag = make_fixed_tag(player_tag);
    ++room->participant_count;

    if (is_active_player_seat(assigned)) {
        const std::uint8_t idx = seat_to_index(assigned);
        room->active_seat_mask = static_cast<std::uint8_t>(room->active_seat_mask | static_cast<std::uint8_t>(1u << idx));
    }
    refresh_lobby_ready_state(*room);
    clear_rate_limit(player_uid);

    out_assigned_seat = assigned;
    out_room = *room;
    return OnlineRoomRejectReason::none;
}

OnlineRoomRejectReason OnlineRoomDirectory::set_participant_ready(
    std::uint64_t session_id,
    std::uint64_t player_uid,
    bool ready,
    OnlineRoomState& out_room) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return OnlineRoomRejectReason::room_not_found;
    }
    if (room->lobby_state != OnlineLobbyState::waiting &&
        room->lobby_state != OnlineLobbyState::ready_check &&
        room->lobby_state != OnlineLobbyState::post_match_rematch) {
        return OnlineRoomRejectReason::invalid_lobby_state;
    }
    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        if (room->participants[i].player_uid == player_uid) {
            room->participants[i].ready = ready ? 1u : 0u;
            refresh_lobby_ready_state(*room);
            out_room = *room;
            return OnlineRoomRejectReason::none;
        }
    }
    return OnlineRoomRejectReason::invalid_config;
}

OnlineRoomRejectReason OnlineRoomDirectory::negotiate_rules(
    std::uint64_t session_id,
    std::uint64_t caller_uid,
    std::uint8_t stage_id,
    OnlineMatchMode mode,
    std::uint32_t ruleset_crc32,
    OnlineRoomState& out_room) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return OnlineRoomRejectReason::room_not_found;
    }
    if (caller_uid != room->host_uid) {
        return OnlineRoomRejectReason::not_host;
    }
    if (room->lobby_state != OnlineLobbyState::waiting &&
        room->lobby_state != OnlineLobbyState::ready_check) {
        return OnlineRoomRejectReason::invalid_lobby_state;
    }
    if (stage_id < kOnlineMinStageId || stage_id > kOnlineMaxStageId) {
        return OnlineRoomRejectReason::invalid_stage;
    }
    room->config.stage_id = stage_id;
    room->config.mode = mode;
    room->config.ruleset_crc32 = ruleset_crc32;
    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        if (room->participants[i].player_uid != room->host_uid &&
            is_active_player_seat(room->participants[i].seat)) {
            room->participants[i].ready = 0u;
        }
    }
    refresh_lobby_ready_state(*room);
    out_room = *room;
    return OnlineRoomRejectReason::none;
}

OnlineRoomRejectReason OnlineRoomDirectory::lock_rules(
    std::uint64_t session_id,
    std::uint64_t caller_uid,
    OnlineRoomState& out_room) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return OnlineRoomRejectReason::room_not_found;
    }
    if (caller_uid != room->host_uid) {
        return OnlineRoomRejectReason::not_host;
    }
    if (room->lobby_state != OnlineLobbyState::waiting &&
        room->lobby_state != OnlineLobbyState::ready_check) {
        return OnlineRoomRejectReason::invalid_lobby_state;
    }
    std::uint8_t active_players = 0u;
    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        if (is_active_player_seat(room->participants[i].seat)) {
            ++active_players;
            if (room->participants[i].ready == 0u) {
                return OnlineRoomRejectReason::not_all_ready;
            }
        }
    }
    if (active_players < 2u) {
        return OnlineRoomRejectReason::not_all_ready;
    }
    room->lobby_state = OnlineLobbyState::rules_locked;
    out_room = *room;
    return OnlineRoomRejectReason::none;
}

OnlineRoomRejectReason OnlineRoomDirectory::start_match(
    std::uint64_t session_id,
    std::uint64_t caller_uid,
    OnlineRoomState& out_room) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return OnlineRoomRejectReason::room_not_found;
    }
    if (caller_uid != room->host_uid) {
        return OnlineRoomRejectReason::not_host;
    }
    if (room->lobby_state != OnlineLobbyState::rules_locked) {
        return OnlineRoomRejectReason::invalid_lobby_state;
    }
    room->started = true;
    room->lobby_state = OnlineLobbyState::in_match;
    out_room = *room;
    return OnlineRoomRejectReason::none;
}

OnlineRoomRejectReason OnlineRoomDirectory::finish_match_to_rematch(
    std::uint64_t session_id,
    std::uint64_t caller_uid,
    OnlineRoomState& out_room) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return OnlineRoomRejectReason::room_not_found;
    }
    if (caller_uid != room->host_uid) {
        return OnlineRoomRejectReason::not_host;
    }
    if (room->lobby_state != OnlineLobbyState::in_match) {
        return OnlineRoomRejectReason::invalid_lobby_state;
    }
    room->started = false;
    room->lobby_state = OnlineLobbyState::post_match_rematch;
    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        if (is_active_player_seat(room->participants[i].seat)) {
            room->participants[i].ready = 0u;
        }
    }
    out_room = *room;
    return OnlineRoomRejectReason::none;
}

OnlineRoomRejectReason OnlineRoomDirectory::advance_rematch_to_lobby(
    std::uint64_t session_id,
    std::uint64_t caller_uid,
    OnlineRoomState& out_room) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return OnlineRoomRejectReason::room_not_found;
    }
    if (caller_uid != room->host_uid) {
        return OnlineRoomRejectReason::not_host;
    }
    if (room->lobby_state != OnlineLobbyState::post_match_rematch) {
        return OnlineRoomRejectReason::invalid_lobby_state;
    }
    std::uint8_t active_players = 0u;
    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        if (is_active_player_seat(room->participants[i].seat)) {
            ++active_players;
            if (room->participants[i].ready == 0u) {
                return OnlineRoomRejectReason::not_all_ready;
            }
        }
    }
    if (active_players < 2u) {
        return OnlineRoomRejectReason::not_all_ready;
    }
    ++room->rematch_count;
    room->config.rng_seed = next_u32();
    room->lobby_state = OnlineLobbyState::ready_check;
    out_room = *room;
    return OnlineRoomRejectReason::none;
}

OnlineRoomRejectReason OnlineRoomDirectory::migrate_room_host(
    std::uint64_t session_id,
    OnlineSeat& out_new_host_seat,
    OnlineRoomState& out_room) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return OnlineRoomRejectReason::room_not_found;
    }

    std::size_t best_idx = room->participants.size();
    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        const OnlineParticipantEntry& p = room->participants[i];
        if (!is_active_player_seat(p.seat) ||
            p.state != OnlineSeatConnectionState::connected ||
            p.player_uid == room->host_uid) {
            continue;
        }
        if (best_idx == room->participants.size() ||
            static_cast<std::uint8_t>(p.seat) < static_cast<std::uint8_t>(room->participants[best_idx].seat)) {
            best_idx = i;
        }
    }
    if (best_idx == room->participants.size()) {
        return OnlineRoomRejectReason::room_not_found;
    }

    room->host_uid = room->participants[best_idx].player_uid;
    room->participants[best_idx].ready = 1u;
    out_new_host_seat = room->participants[best_idx].seat;
    out_room = *room;
    return OnlineRoomRejectReason::none;
}

bool OnlineRoomDirectory::leave_room(std::uint64_t session_id, std::uint64_t player_uid) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr) {
        return false;
    }

    for (std::size_t i = 0u; i < room->participant_count; ++i) {
        if (room->participants[i].player_uid == player_uid) {
            const OnlineSeat removed_seat = room->participants[i].seat;
            const bool was_host = (room->host_uid == player_uid);
            if (is_active_player_seat(removed_seat)) {
                const std::uint8_t idx = seat_to_index(removed_seat);
                room->active_seat_mask = static_cast<std::uint8_t>(
                    room->active_seat_mask & static_cast<std::uint8_t>(~(1u << idx)));
            }
            for (std::size_t j = i + 1u; j < room->participant_count; ++j) {
                room->participants[j - 1u] = room->participants[j];
            }
            --room->participant_count;
            room->participants[room->participant_count] = OnlineParticipantEntry{};
            if (room->participant_count == 0u) {
                *room = OnlineRoomState{};
                return true;
            }
            if (was_host) {
                OnlineSeat promoted_seat = OnlineSeat::unassigned;
                OnlineRoomState dummy{};
                if (migrate_room_host(session_id, promoted_seat, dummy) != OnlineRoomRejectReason::none) {
                    // Only spectators remain; close the room cleanly.
                    *room = OnlineRoomState{};
                    return true;
                }
            }
            refresh_lobby_ready_state(*room);
            return true;
        }
    }
    return false;
}

bool OnlineRoomDirectory::mark_room_started(std::uint64_t session_id) noexcept {
    OnlineRoomState* room = find_room_mut(session_id);
    if (room == nullptr || room->started) {
        return false;
    }
    room->started = true;
    return true;
}

std::size_t OnlineRoomDirectory::active_room_count() const noexcept {
    std::size_t n = 0u;
    for (const auto& r : rooms_) {
        if (r.active) {
            ++n;
        }
    }
    return n;
}

OnlineMatchmaker::OnlineMatchmaker(std::uint64_t seed) noexcept
    : prng_state_(seed == 0u ? 0x524E444DULL : seed) {}

std::uint32_t OnlineMatchmaker::next_u32() noexcept {
    return splitmix32(prng_state_);
}

OnlineRoomRejectReason OnlineMatchmaker::enqueue_ticket(
    const OnlineMatchmakingTicket& ticket,
    std::uint64_t& out_ticket_id) noexcept {
    if (ticket.player_uid == 0u) {
        return OnlineRoomRejectReason::invalid_config;
    }
    if (ticket.participant_cap != 2u && ticket.participant_cap != 4u) {
        return OnlineRoomRejectReason::invalid_config;
    }
    if (ticket.reported_latency_ms > ticket.max_latency_ms) {
        return OnlineRoomRejectReason::invalid_config;
    }
    for (const auto& slot : queue_) {
        if (slot.occupied && slot.ticket.player_uid == ticket.player_uid) {
            return OnlineRoomRejectReason::duplicate_player;
        }
    }
    for (auto& slot : queue_) {
        if (!slot.occupied) {
            slot.occupied = true;
            slot.ticket = ticket;
            slot.ticket.ticket_id = next_ticket_id_++;
            out_ticket_id = slot.ticket.ticket_id;
            return OnlineRoomRejectReason::none;
        }
    }
    return OnlineRoomRejectReason::queue_full;
}

bool OnlineMatchmaker::cancel_ticket(std::uint64_t ticket_id) noexcept {
    for (std::size_t i = 0u; i < queue_.size(); ++i) {
        if (queue_[i].occupied && queue_[i].ticket.ticket_id == ticket_id) {
            for (std::size_t j = i + 1u; j < queue_.size(); ++j) {
                queue_[j - 1u] = queue_[j];
            }
            queue_.back() = QueueSlot{};
            return true;
        }
    }
    return false;
}

std::size_t OnlineMatchmaker::queue_size() const noexcept {
    std::size_t n = 0u;
    for (const auto& slot : queue_) {
        if (slot.occupied) {
            ++n;
        }
    }
    return n;
}

bool OnlineMatchmaker::tickets_compatible(
    const OnlineMatchmakingTicket& a,
    const OnlineMatchmakingTicket& b,
    OnlineMatchMode& resolved_mode) noexcept {
    if (a.participant_cap != b.participant_cap) {
        return false;
    }
    if (a.ruleset_crc32 != b.ruleset_crc32) {
        return false;
    }
    if (a.reported_latency_ms > b.max_latency_ms || b.reported_latency_ms > a.max_latency_ms) {
        return false;
    }
    if (a.mode_filter != OnlineModeFilter::any && b.mode_filter != OnlineModeFilter::any) {
        if (a.mode_filter != b.mode_filter) {
            return false;
        }
        resolved_mode = (a.mode_filter == OnlineModeFilter::rebirth_fx)
                            ? OnlineMatchMode::rebirth_fx
                            : OnlineMatchMode::classic_original;
        return true;
    }
    if (a.mode_filter != OnlineModeFilter::any) {
        resolved_mode = (a.mode_filter == OnlineModeFilter::rebirth_fx)
                            ? OnlineMatchMode::rebirth_fx
                            : OnlineMatchMode::classic_original;
        return true;
    }
    if (b.mode_filter != OnlineModeFilter::any) {
        resolved_mode = (b.mode_filter == OnlineModeFilter::rebirth_fx)
                            ? OnlineMatchMode::rebirth_fx
                            : OnlineMatchMode::classic_original;
        return true;
    }
    resolved_mode = a.preferred_mode;
    return true;
}

bool OnlineMatchmaker::try_match_room(OnlineRoomState& out_room) noexcept {
    for (std::size_t i = 0u; i < queue_.size(); ++i) {
        if (!queue_[i].occupied) {
            continue;
        }
        const OnlineMatchmakingTicket& anchor = queue_[i].ticket;
        const std::uint8_t needed = anchor.participant_cap;
        std::array<std::size_t, kOnlineMaxActiveSeats> picked{};
        picked[0] = i;
        std::uint8_t picked_count = 1u;

        OnlineMatchMode group_mode = anchor.preferred_mode;
        if (anchor.mode_filter == OnlineModeFilter::classic_original) {
            group_mode = OnlineMatchMode::classic_original;
        } else if (anchor.mode_filter == OnlineModeFilter::rebirth_fx) {
            group_mode = OnlineMatchMode::rebirth_fx;
        }

        for (std::size_t j = i + 1u; j < queue_.size() && picked_count < needed; ++j) {
            if (!queue_[j].occupied) {
                continue;
            }
            bool all_ok = true;
            OnlineMatchMode pair_mode = group_mode;
            for (std::uint8_t p = 0u; p < picked_count; ++p) {
                if (!tickets_compatible(queue_[picked[p]].ticket, queue_[j].ticket, pair_mode)) {
                    all_ok = false;
                    break;
                }
            }
            if (!all_ok) {
                continue;
            }
            if (anchor.mode_filter == OnlineModeFilter::any &&
                queue_[j].ticket.mode_filter != OnlineModeFilter::any) {
                group_mode = pair_mode;
            }
            picked[picked_count++] = j;
        }

        if (picked_count != needed) {
            continue;
        }

        OnlineRoomState matched{};
        matched.active = true;
        matched.started = true;
        matched.participant_count = needed;
        matched.active_seat_mask = expected_seat_mask_for_cap(needed);
        matched.room_token = (next_room_token_++) & 0xFFFFFu;
        matched.session_id = (static_cast<std::uint64_t>(next_u32()) << 32u) | static_cast<std::uint64_t>(next_session_id_++);
        matched.invite_code = encode_invite_code(matched.room_token);
        matched.config.mode = group_mode;
        matched.config.participant_cap = needed;
        matched.config.spectator_cap = 0u;
        matched.config.ruleset_crc32 = anchor.ruleset_crc32;
        matched.config.rng_seed = next_u32();

        std::uint16_t min_cap_latency = anchor.max_latency_ms;
        for (std::uint8_t p = 0u; p < needed; ++p) {
            const OnlineMatchmakingTicket& t = queue_[picked[p]].ticket;
            if (t.max_latency_ms < min_cap_latency) {
                min_cap_latency = t.max_latency_ms;
            }
            const OnlineSeat seat = index_to_active_seat(p);
            matched.participants[p].seat = seat;
            matched.participants[p].team = default_team_for_seat(seat);
            matched.participants[p].state = OnlineSeatConnectionState::connected;
            matched.participants[p].ready = 1u;
            matched.participants[p].player_uid = t.player_uid;
            matched.participants[p].player_tag = t.player_tag;
        }
        matched.config.max_latency_ms = min_cap_latency;

        for (std::uint8_t p = 0u; p < needed; ++p) {
            queue_[picked[p]] = QueueSlot{};
        }

        // Compact FIFO queue without allocations.
        std::size_t write_idx = 0u;
        for (std::size_t read_idx = 0u; read_idx < queue_.size(); ++read_idx) {
            if (queue_[read_idx].occupied) {
                if (write_idx != read_idx) {
                    queue_[write_idx] = queue_[read_idx];
                    queue_[read_idx] = QueueSlot{};
                }
                ++write_idx;
            }
        }

        out_room = matched;
        return true;
    }
    return false;
}

OnlineMatchmakingDirectory::OnlineMatchmakingDirectory(std::uint64_t seed) noexcept
    : prng_state_(seed == 0u ? 0x4D4D4449ULL : seed) {}

std::uint32_t OnlineMatchmakingDirectory::next_u32() noexcept {
    return splitmix32(prng_state_);
}

std::uint16_t OnlineMatchmakingDirectory::effective_skill_band(
    const OnlineMatchmakingDirTicket& ticket,
    std::uint64_t now_tick) const noexcept {
    const std::uint64_t waited = (now_tick > ticket.enqueued_at_tick) ? (now_tick - ticket.enqueued_at_tick) : 0u;
    const std::uint64_t widened = static_cast<std::uint64_t>(ticket.initial_skill_band) +
                                  waited * static_cast<std::uint64_t>(ticket.widen_per_tick);
    if (widened >= static_cast<std::uint64_t>(ticket.max_skill_band)) {
        return ticket.max_skill_band;
    }
    return static_cast<std::uint16_t>(widened);
}

OnlineRoomRejectReason OnlineMatchmakingDirectory::enqueue_random_ticket(
    const OnlineMatchmakingDirTicket& ticket,
    std::uint64_t now_tick,
    std::uint64_t& out_ticket_id) noexcept {
    if (ticket.queue_kind != OnlineQueueKind::random_matchmaking) {
        return OnlineRoomRejectReason::invalid_config;
    }
    if (ticket.player_uid == 0u ||
        (ticket.participant_cap != 2u && ticket.participant_cap != 4u) ||
        ticket.stage_id < kOnlineMinStageId || ticket.stage_id > kOnlineMaxStageId ||
        ticket.reported_latency_ms > ticket.max_latency_ms ||
        ticket.initial_skill_band > ticket.max_skill_band) {
        return OnlineRoomRejectReason::invalid_config;
    }
    for (const auto& slot : pool_) {
        if (slot.occupied && slot.ticket.player_uid == ticket.player_uid) {
            return OnlineRoomRejectReason::duplicate_player;
        }
    }
    for (auto& slot : pool_) {
        if (!slot.occupied) {
            slot.occupied = true;
            slot.ticket = ticket;
            slot.ticket.enqueued_at_tick = now_tick;
            slot.ticket.ticket_id = next_ticket_id_++;
            out_ticket_id = slot.ticket.ticket_id;
            return OnlineRoomRejectReason::none;
        }
    }
    return OnlineRoomRejectReason::queue_full;
}

bool OnlineMatchmakingDirectory::cancel_ticket(std::uint64_t ticket_id) noexcept {
    for (std::size_t i = 0u; i < pool_.size(); ++i) {
        if (pool_[i].occupied && pool_[i].ticket.ticket_id == ticket_id) {
            for (std::size_t j = i + 1u; j < pool_.size(); ++j) {
                pool_[j - 1u] = pool_[j];
            }
            pool_.back() = DirSlot{};
            return true;
        }
    }
    return false;
}

std::size_t OnlineMatchmakingDirectory::queue_size() const noexcept {
    std::size_t n = 0u;
    for (const auto& slot : pool_) {
        if (slot.occupied) {
            ++n;
        }
    }
    return n;
}

const OnlineMatchmakingDirTicket* OnlineMatchmakingDirectory::ticket_at(std::size_t slot_index) const noexcept {
    if (slot_index >= pool_.size() || !pool_[slot_index].occupied) {
        return nullptr;
    }
    return &pool_[slot_index].ticket;
}

bool OnlineMatchmakingDirectory::dir_tickets_compatible(
    const OnlineMatchmakingDirTicket& a,
    const OnlineMatchmakingDirTicket& b,
    std::uint64_t now_tick) noexcept {
    if (a.queue_kind != OnlineQueueKind::random_matchmaking ||
        b.queue_kind != OnlineQueueKind::random_matchmaking) {
        return false;
    }
    // Strict Classic-Original vs Rebirth-FX isolation.
    if (a.mode != b.mode || a.participant_cap != b.participant_cap || a.ruleset_crc32 != b.ruleset_crc32) {
        return false;
    }
    if (a.reported_latency_ms > b.max_latency_ms || b.reported_latency_ms > a.max_latency_ms) {
        return false;
    }
    const std::uint32_t skill_diff = (a.skill_rating >= b.skill_rating)
                                         ? static_cast<std::uint32_t>(a.skill_rating - b.skill_rating)
                                         : static_cast<std::uint32_t>(b.skill_rating - a.skill_rating);

    const std::uint64_t wait_a = (now_tick > a.enqueued_at_tick) ? (now_tick - a.enqueued_at_tick) : 0u;
    const std::uint64_t band_a64 = static_cast<std::uint64_t>(a.initial_skill_band) +
                                   wait_a * static_cast<std::uint64_t>(a.widen_per_tick);
    const std::uint32_t band_a = static_cast<std::uint32_t>(
        std::min<std::uint64_t>(band_a64, a.max_skill_band));

    const std::uint64_t wait_b = (now_tick > b.enqueued_at_tick) ? (now_tick - b.enqueued_at_tick) : 0u;
    const std::uint64_t band_b64 = static_cast<std::uint64_t>(b.initial_skill_band) +
                                   wait_b * static_cast<std::uint64_t>(b.widen_per_tick);
    const std::uint32_t band_b = static_cast<std::uint32_t>(
        std::min<std::uint64_t>(band_b64, b.max_skill_band));

    return skill_diff <= band_a && skill_diff <= band_b;
}

bool OnlineMatchmakingDirectory::tick_matchmaker(std::uint64_t now_tick, OnlineRoomState& out_room) noexcept {
    for (std::size_t i = 0u; i < pool_.size(); ++i) {
        if (!pool_[i].occupied) {
            continue;
        }
        const OnlineMatchmakingDirTicket& anchor = pool_[i].ticket;
        const std::uint8_t needed = anchor.participant_cap;
        std::array<std::size_t, kOnlineMaxActiveSeats> picked{};
        picked[0] = i;
        std::uint8_t picked_count = 1u;

        for (std::size_t j = i + 1u; j < pool_.size() && picked_count < needed; ++j) {
            if (!pool_[j].occupied) {
                continue;
            }
            bool all_ok = true;
            for (std::uint8_t p = 0u; p < picked_count; ++p) {
                if (!dir_tickets_compatible(pool_[picked[p]].ticket, pool_[j].ticket, now_tick)) {
                    all_ok = false;
                    break;
                }
            }
            if (all_ok) {
                picked[picked_count++] = j;
            }
        }
        if (picked_count != needed) {
            continue;
        }

        OnlineRoomState matched{};
        matched.active = true;
        matched.started = true;
        matched.participant_count = needed;
        matched.active_seat_mask = expected_seat_mask_for_cap(needed);
        matched.lobby_state = OnlineLobbyState::in_match;
        matched.room_token = (next_room_token_++) & 0xFFFFFu;
        matched.session_id = (static_cast<std::uint64_t>(next_u32()) << 32u) | static_cast<std::uint64_t>(next_session_id_++);
        matched.host_uid = anchor.player_uid;
        matched.invite_code = encode_invite_code(matched.room_token);
        matched.config.mode = anchor.mode;
        matched.config.participant_cap = needed;
        matched.config.spectator_cap = 0u;
        matched.config.stage_id = anchor.stage_id;
        matched.config.ruleset_crc32 = anchor.ruleset_crc32;
        matched.config.rng_seed = next_u32();

        std::uint16_t min_cap_latency = anchor.max_latency_ms;
        for (std::uint8_t p = 0u; p < needed; ++p) {
            const OnlineMatchmakingDirTicket& t = pool_[picked[p]].ticket;
            if (t.max_latency_ms < min_cap_latency) {
                min_cap_latency = t.max_latency_ms;
            }
            const OnlineSeat seat = index_to_active_seat(p);
            matched.participants[p].seat = seat;
            matched.participants[p].team = default_team_for_seat(seat);
            matched.participants[p].state = OnlineSeatConnectionState::connected;
            matched.participants[p].ready = 1u;
            matched.participants[p].player_uid = t.player_uid;
            matched.participants[p].player_tag = t.player_tag;
        }
        matched.config.max_latency_ms = min_cap_latency;

        for (std::uint8_t p = 0u; p < needed; ++p) {
            pool_[picked[p]] = DirSlot{};
        }
        std::size_t write_idx = 0u;
        for (std::size_t read_idx = 0u; read_idx < pool_.size(); ++read_idx) {
            if (pool_[read_idx].occupied) {
                if (write_idx != read_idx) {
                    pool_[write_idx] = pool_[read_idx];
                    pool_[read_idx] = DirSlot{};
                }
                ++write_idx;
            }
        }
        out_room = matched;
        return true;
    }
    return false;
}

bool OnlineLockstepSession::initialize(const OnlineLockstepConfig& config) noexcept {
    if (config.session_id == 0u) {
        return false;
    }
    if ((config.active_seat_mask & 0xF0u) != 0u) {
        return false;
    }
    std::uint8_t active_count = 0u;
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((config.active_seat_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
            ++active_count;
        }
    }
    if (active_count < 2u) {
        return false;
    }
    if (config.local_seat != OnlineSeat::spectator) {
        const std::uint8_t local_idx = seat_to_index(config.local_seat);
        if (local_idx >= kOnlineMaxActiveSeats ||
            (config.active_seat_mask & static_cast<std::uint8_t>(1u << local_idx)) == 0u) {
            return false;
        }
    }
    if (config.redundant_window == 0u || config.redundant_window > kOnlineMaxRedundantWindow) {
        return false;
    }
    if (config.input_delay_frames > 8u || config.checksum_interval_frames == 0u) {
        return false;
    }

    config_ = config;
    initialized_ = true;
    phase_ = OnlineSessionPhase::running;
    confirmed_frame_ = 0u;
    next_local_input_frame_ = config_.input_delay_frames;
    next_sequence_ = 1u;
    input_digest32_ = 0x811C9DC5u;
    grace_elapsed_frames_ = 0u;
    authority_seat_ = OnlineSeat::host;
    migration_epoch_ = 0u;
    rtt_ema_ms_ = 0u;
    has_rtt_sample_ = false;
    packets_sent_ = 0u;
    packets_received_ = 0u;
    packets_lost_estimated_ = 0u;
    desync_count_ = 0u;
    last_local_checksum64_ = 0u;
    last_rx_sequence_.fill(0u);
    desync_report_ = DesyncReport{};
    has_pending_handoff_ = false;
    pending_handoff_ = OnlineReconnectHandoffPayload{};
    snapshot_assembler_.reset();
    outgoing_head_ = 0u;
    outgoing_count_ = 0u;

    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        seats_[i] = SeatRuntime{};
        if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
            seats_[i].state = OnlineSeatConnectionState::connected;
        }
    }

    reset_input_window_from(0u);
    checksum_ring_.fill(ChecksumRecord{});
    return true;
}

void OnlineLockstepSession::reset_input_window_from(std::uint32_t resume_frame) noexcept {
    input_ring_.fill(FrameInputSlot{});
    local_history_.fill(LocalInputHistorySlot{});
    for (std::uint32_t d = 0u; d < config_.input_delay_frames; ++d) {
        const std::uint32_t f = resume_frame + d;
        local_history_[f % local_history_.size()] = LocalInputHistorySlot{f, true, OnlineInputButtons{}};
        FrameInputSlot* slot = find_or_alloc_frame_slot(f);
        if (slot != nullptr) {
            for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
                if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
                    slot->received[i] = true;
                    slot->buttons[i] = OnlineInputButtons{};
                }
            }
        }
    }
}

OnlineLockstepSession::FrameInputSlot* OnlineLockstepSession::find_or_alloc_frame_slot(std::uint32_t frame) noexcept {
    if (frame < confirmed_frame_ || frame >= confirmed_frame_ + kOnlineInputWindowCapacity) {
        return nullptr;
    }
    const std::size_t idx = frame % kOnlineInputWindowCapacity;
    FrameInputSlot& slot = input_ring_[idx];
    if (!slot.valid || slot.frame != frame) {
        slot = FrameInputSlot{};
        slot.frame = frame;
        slot.valid = true;
    }
    return &slot;
}

const OnlineLockstepSession::FrameInputSlot* OnlineLockstepSession::find_frame_slot(std::uint32_t frame) const noexcept {
    const std::size_t idx = frame % kOnlineInputWindowCapacity;
    const FrameInputSlot& slot = input_ring_[idx];
    if (slot.valid && slot.frame == frame) {
        return &slot;
    }
    return nullptr;
}

OnlineLockstepSession::ChecksumRecord* OnlineLockstepSession::find_or_alloc_checksum_slot(std::uint32_t frame) noexcept {
    const std::size_t idx = frame % kOnlineChecksumRingCapacity;
    ChecksumRecord& rec = checksum_ring_[idx];
    if (!rec.valid || rec.frame != frame) {
        rec = ChecksumRecord{};
        rec.frame = frame;
        rec.valid = true;
    }
    return &rec;
}

bool OnlineLockstepSession::queue_packet(
    OnlinePacketType type,
    std::uint8_t flags,
    const std::uint8_t* payload,
    std::uint16_t payload_size) noexcept {
    if (outgoing_count_ >= kOnlineOutgoingQueueCapacity) {
        return false;
    }
    const std::size_t tail = (outgoing_head_ + outgoing_count_) % kOnlineOutgoingQueueCapacity;
    if (!encode_wire_packet(
            type,
            flags,
            config_.local_seat,
            config_.session_id,
            next_sequence_++,
            payload,
            payload_size,
            outgoing_queue_[tail])) {
        return false;
    }
    ++outgoing_count_;
    ++packets_sent_;
    return true;
}

bool OnlineLockstepSession::pop_outgoing(OnlineWireFrame& out_frame) noexcept {
    if (outgoing_count_ == 0u) {
        return false;
    }
    out_frame = outgoing_queue_[outgoing_head_];
    outgoing_head_ = (outgoing_head_ + 1u) % kOnlineOutgoingQueueCapacity;
    --outgoing_count_;
    return true;
}

bool OnlineLockstepSession::submit_local_input(OnlineInputButtons buttons) noexcept {
    if (!initialized_ || config_.local_seat == OnlineSeat::spectator) {
        return false;
    }
    if (phase_ == OnlineSessionPhase::desynced || phase_ == OnlineSessionPhase::ended) {
        return false;
    }
    const std::uint8_t local_idx = seat_to_index(config_.local_seat);
    if (local_idx >= kOnlineMaxActiveSeats ||
        seats_[local_idx].state != OnlineSeatConnectionState::connected) {
        return false;
    }

    const std::uint32_t target_frame = next_local_input_frame_;
    if (target_frame >= confirmed_frame_ + kOnlineInputWindowCapacity) {
        return false;
    }

    FrameInputSlot* slot = find_or_alloc_frame_slot(target_frame);
    if (slot == nullptr) {
        return false;
    }
    slot->received[local_idx] = true;
    slot->buttons[local_idx] = buttons;
    local_history_[target_frame % local_history_.size()] = LocalInputHistorySlot{target_frame, true, buttons};
    ++next_local_input_frame_;

    OnlineRedundantInputPayload redundant{};
    redundant.latest_frame = target_frame;
    redundant.ack_confirmed_frame = confirmed_frame_;
    redundant.sender_seat = config_.local_seat;

    const std::uint32_t max_available = target_frame + 1u;
    const std::uint8_t desired = static_cast<std::uint8_t>(
        std::min<std::uint32_t>(config_.redundant_window, max_available));
    std::uint8_t actual_count = 0u;
    for (std::uint8_t i = 0u; i < desired; ++i) {
        const std::uint32_t f = target_frame - i;
        const LocalInputHistorySlot& hslot = local_history_[f % local_history_.size()];
        if (hslot.valid && hslot.frame == f) {
            redundant.samples[i] = hslot.buttons;
            actual_count = static_cast<std::uint8_t>(i + 1u);
        } else {
            break;
        }
    }
    if (actual_count == 0u) {
        redundant.samples[0] = buttons;
        actual_count = 1u;
    }
    redundant.sample_count = actual_count;

    std::uint8_t encoded[32]{};
    std::uint16_t encoded_size = 0u;
    if (!encode_redundant_input_payload(redundant, encoded, sizeof(encoded), encoded_size)) {
        return false;
    }
    return queue_packet(OnlinePacketType::redundant_input, 0u, encoded, encoded_size);
}

bool OnlineLockstepSession::emit_redundant_keepalive() noexcept {
    if (!initialized_ || config_.local_seat == OnlineSeat::spectator || next_local_input_frame_ == 0u) {
        return false;
    }
    if (phase_ == OnlineSessionPhase::desynced || phase_ == OnlineSessionPhase::ended) {
        return false;
    }
    const std::uint8_t local_idx = seat_to_index(config_.local_seat);
    if (local_idx >= kOnlineMaxActiveSeats ||
        seats_[local_idx].state != OnlineSeatConnectionState::connected) {
        return false;
    }

    const std::uint32_t latest = next_local_input_frame_ - 1u;
    OnlineRedundantInputPayload redundant{};
    redundant.latest_frame = latest;
    redundant.ack_confirmed_frame = confirmed_frame_;
    redundant.sender_seat = config_.local_seat;

    const std::uint32_t max_available = latest + 1u;
    const std::uint8_t desired = static_cast<std::uint8_t>(
        std::min<std::uint32_t>(config_.redundant_window, max_available));
    std::uint8_t actual_count = 0u;
    for (std::uint8_t i = 0u; i < desired; ++i) {
        const std::uint32_t f = latest - i;
        const LocalInputHistorySlot& hslot = local_history_[f % local_history_.size()];
        if (hslot.valid && hslot.frame == f) {
            redundant.samples[i] = hslot.buttons;
            actual_count = static_cast<std::uint8_t>(i + 1u);
        } else {
            break;
        }
    }
    if (actual_count == 0u) {
        return false;
    }
    redundant.sample_count = actual_count;

    std::uint8_t encoded[32]{};
    std::uint16_t encoded_size = 0u;
    if (!encode_redundant_input_payload(redundant, encoded, sizeof(encoded), encoded_size)) {
        return false;
    }
    return queue_packet(OnlinePacketType::redundant_input, 0u, encoded, encoded_size);
}

bool OnlineLockstepSession::emit_recovery_for_lagging_peers() noexcept {
    if (!initialized_ || config_.local_seat == OnlineSeat::spectator || next_local_input_frame_ == 0u) {
        return false;
    }
    if (phase_ == OnlineSessionPhase::desynced || phase_ == OnlineSessionPhase::ended) {
        return false;
    }
    const std::uint8_t local_idx = seat_to_index(config_.local_seat);
    if (local_idx >= kOnlineMaxActiveSeats ||
        seats_[local_idx].state != OnlineSeatConnectionState::connected) {
        return false;
    }

    std::uint32_t min_peer_ack = next_local_input_frame_;
    bool found_peer = false;
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if (i == local_idx || (config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
            continue;
        }
        if (seats_[i].state == OnlineSeatConnectionState::connected) {
            if (!found_peer || seats_[i].last_ack_frame < min_peer_ack) {
                min_peer_ack = seats_[i].last_ack_frame;
                found_peer = true;
            }
        }
    }
    if (!found_peer || min_peer_ack + config_.redundant_window >= next_local_input_frame_) {
        return false;
    }

    const std::uint32_t max_sent = next_local_input_frame_ - 1u;
    const std::uint32_t window_top = std::min<std::uint32_t>(
        max_sent,
        min_peer_ack + static_cast<std::uint32_t>(config_.redundant_window) - 1u);

    OnlineRedundantInputPayload redundant{};
    redundant.latest_frame = window_top;
    redundant.ack_confirmed_frame = confirmed_frame_;
    redundant.sender_seat = config_.local_seat;

    const std::uint8_t desired = static_cast<std::uint8_t>(
        std::min<std::uint32_t>(config_.redundant_window, window_top + 1u));
    std::uint8_t actual_count = 0u;
    for (std::uint8_t i = 0u; i < desired; ++i) {
        const std::uint32_t f = window_top - i;
        const LocalInputHistorySlot& hslot = local_history_[f % local_history_.size()];
        if (hslot.valid && hslot.frame == f) {
            redundant.samples[i] = hslot.buttons;
            actual_count = static_cast<std::uint8_t>(i + 1u);
        } else {
            break;
        }
    }
    if (actual_count == 0u) {
        return false;
    }
    redundant.sample_count = actual_count;

    std::uint8_t encoded[32]{};
    std::uint16_t encoded_size = 0u;
    if (!encode_redundant_input_payload(redundant, encoded, sizeof(encoded), encoded_size)) {
        return false;
    }
    return queue_packet(OnlinePacketType::redundant_input, 0u, encoded, encoded_size);
}

bool OnlineLockstepSession::submit_seat_input_for_frame(
    std::uint32_t frame,
    OnlineSeat seat,
    OnlineInputButtons buttons) noexcept {
    if (!initialized_) {
        return false;
    }
    const std::uint8_t idx = seat_to_index(seat);
    if (idx >= kOnlineMaxActiveSeats ||
        (config_.active_seat_mask & static_cast<std::uint8_t>(1u << idx)) == 0u) {
        return false;
    }
    FrameInputSlot* slot = find_or_alloc_frame_slot(frame);
    if (slot == nullptr) {
        return false;
    }
    if (slot->received[idx] &&
        (slot->buttons[idx].held != buttons.held || slot->buttons[idx].pressed != buttons.pressed)) {
        return false;
    }
    slot->received[idx] = true;
    slot->buttons[idx] = buttons;
    return true;
}

OnlineWireStatus OnlineLockstepSession::receive_wire_bytes(
    const std::uint8_t* data,
    std::size_t size) noexcept {
    if (!initialized_) {
        return OnlineWireStatus::malformed_payload;
    }

    OnlineDecodedPacket pkt{};
    const OnlineWireStatus status = decode_wire_packet(data, size, pkt);
    if (status != OnlineWireStatus::ok) {
        return status;
    }
    if (pkt.header.session_id != config_.session_id) {
        return OnlineWireStatus::malformed_payload;
    }

    ++packets_received_;
    const std::uint8_t rx_seat_idx = seat_to_index(pkt.header.sender_seat);
    if (rx_seat_idx < kOnlineMaxActiveSeats) {
        const std::uint32_t prev_seq = last_rx_sequence_[rx_seat_idx];
        if (prev_seq != 0u && pkt.header.sequence > prev_seq + 1u) {
            packets_lost_estimated_ += (pkt.header.sequence - prev_seq - 1u);
        } else if (prev_seq != 0u && pkt.header.sequence < prev_seq && packets_lost_estimated_ > 0u) {
            --packets_lost_estimated_;
        }
        if (pkt.header.sequence > prev_seq) {
            last_rx_sequence_[rx_seat_idx] = pkt.header.sequence;
        }
    }

    switch (pkt.header.type) {
        case OnlinePacketType::redundant_input: {
            OnlineRedundantInputPayload pl{};
            if (!decode_redundant_input_payload(pkt.payload.data(), pkt.header.payload_size, pl)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (pl.sender_seat != pkt.header.sender_seat) {
                return OnlineWireStatus::malformed_payload;
            }
            const std::uint8_t seat_idx = seat_to_index(pl.sender_seat);
            if (seat_idx >= kOnlineMaxActiveSeats ||
                (config_.active_seat_mask & static_cast<std::uint8_t>(1u << seat_idx)) == 0u) {
                return OnlineWireStatus::malformed_payload;
            }

            // First pass: validate consistency atomically before mutating state.
            for (std::uint8_t i = 0u; i < pl.sample_count; ++i) {
                const std::uint32_t frame = pl.latest_frame - i;
                if (frame < confirmed_frame_ || frame >= confirmed_frame_ + kOnlineInputWindowCapacity) {
                    continue;
                }
                const FrameInputSlot* existing = find_frame_slot(frame);
                if (existing != nullptr && existing->received[seat_idx]) {
                    if (existing->buttons[seat_idx].held != pl.samples[i].held ||
                        existing->buttons[seat_idx].pressed != pl.samples[i].pressed) {
                        return OnlineWireStatus::malformed_payload;
                    }
                }
            }

            if (pl.ack_confirmed_frame > seats_[seat_idx].last_ack_frame) {
                seats_[seat_idx].last_ack_frame = pl.ack_confirmed_frame;
            }
            for (std::uint8_t i = 0u; i < pl.sample_count; ++i) {
                const std::uint32_t frame = pl.latest_frame - i;
                if (frame < confirmed_frame_ || frame >= confirmed_frame_ + kOnlineInputWindowCapacity) {
                    continue;
                }
                FrameInputSlot* slot = find_or_alloc_frame_slot(frame);
                if (slot != nullptr) {
                    slot->received[seat_idx] = true;
                    slot->buttons[seat_idx] = pl.samples[i];
                }
            }
            refresh_phase();
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::lockstep_bundle: {
            OnlineLockstepBundlePayload pl{};
            if (!decode_lockstep_bundle_payload(pkt.payload.data(), pkt.header.payload_size, pl)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (pl.active_seat_mask != config_.active_seat_mask) {
                return OnlineWireStatus::malformed_payload;
            }
            for (std::uint8_t r = 0u; r < pl.frame_count; ++r) {
                const OnlineBundleFrameRow& row = pl.frames[r];
                if (row.frame < confirmed_frame_ || row.frame >= confirmed_frame_ + kOnlineInputWindowCapacity) {
                    continue;
                }
                const FrameInputSlot* existing = find_frame_slot(row.frame);
                if (existing != nullptr) {
                    for (std::uint8_t s = 0u; s < kOnlineMaxActiveSeats; ++s) {
                        if ((row.seat_mask & static_cast<std::uint8_t>(1u << s)) != 0u && existing->received[s]) {
                            if (existing->buttons[s].held != row.seat_inputs[s].held ||
                                existing->buttons[s].pressed != row.seat_inputs[s].pressed) {
                                return OnlineWireStatus::malformed_payload;
                            }
                        }
                    }
                }
            }
            for (std::uint8_t r = 0u; r < pl.frame_count; ++r) {
                const OnlineBundleFrameRow& row = pl.frames[r];
                if (row.frame < confirmed_frame_ || row.frame >= confirmed_frame_ + kOnlineInputWindowCapacity) {
                    continue;
                }
                FrameInputSlot* slot = find_or_alloc_frame_slot(row.frame);
                if (slot != nullptr) {
                    for (std::uint8_t s = 0u; s < kOnlineMaxActiveSeats; ++s) {
                        if ((row.seat_mask & static_cast<std::uint8_t>(1u << s)) != 0u) {
                            slot->received[s] = true;
                            slot->buttons[s] = row.seat_inputs[s];
                        }
                    }
                }
            }
            refresh_phase();
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::state_checksum: {
            OnlineStateChecksumPayload cs{};
            if (!decode_state_checksum_payload(pkt.payload.data(), pkt.header.payload_size, cs)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (cs.sender_seat != pkt.header.sender_seat) {
                return OnlineWireStatus::malformed_payload;
            }
            const std::uint8_t seat_idx = seat_to_index(cs.sender_seat);
            if (seat_idx >= kOnlineMaxActiveSeats ||
                (config_.active_seat_mask & static_cast<std::uint8_t>(1u << seat_idx)) == 0u) {
                return OnlineWireStatus::malformed_payload;
            }
            ChecksumRecord* rec = find_or_alloc_checksum_slot(cs.frame);
            if (rec != nullptr) {
                rec->has_remote[seat_idx] = true;
                rec->remote_checksum64[seat_idx] = cs.state_checksum64;
                rec->remote_input_digest32[seat_idx] = cs.input_digest32;
                evaluate_checksum_desync(*rec);
            }
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::desync_alert: {
            DesyncReport report{};
            if (!decode_desync_alert_payload(pkt.payload.data(), pkt.header.payload_size, report)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (report.detected) {
                if (!desync_report_.detected) {
                    if (report.remote_seat == config_.local_seat) {
                        desync_report_.detected = true;
                        desync_report_.local_seat = report.remote_seat;
                        desync_report_.remote_seat = report.local_seat;
                        desync_report_.frame = report.frame;
                        desync_report_.local_checksum64 = report.remote_checksum64;
                        desync_report_.remote_checksum64 = report.local_checksum64;
                        desync_report_.local_input_digest32 = report.remote_input_digest32;
                        desync_report_.remote_input_digest32 = report.local_input_digest32;
                    } else {
                        desync_report_ = report;
                    }
                }
                phase_ = OnlineSessionPhase::desynced;
            }
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::disconnect_notice: {
            OnlineDisconnectPayload dc{};
            if (!decode_disconnect_payload(pkt.payload.data(), pkt.header.payload_size, dc)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (!is_active_player_seat(dc.seat)) {
                return OnlineWireStatus::ok;
            }
            const std::uint8_t seat_idx = seat_to_index(dc.seat);
            if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << seat_idx)) == 0u) {
                return OnlineWireStatus::malformed_payload;
            }
            if (dc.allow_reconnect != 0u && dc.grace_window_frames > 0u) {
                seats_[seat_idx].state = OnlineSeatConnectionState::grace_window;
                seats_[seat_idx].disconnected_at_frame = dc.at_frame;
                seats_[seat_idx].grace_deadline_frame = dc.at_frame + dc.grace_window_frames;
                seats_[seat_idx].reconnect_token = dc.reconnect_token;
                grace_elapsed_frames_ = 0u;
            } else {
                seats_[seat_idx].state = OnlineSeatConnectionState::disconnected_final;
                seats_[seat_idx].disconnected_at_frame = dc.at_frame;
                seats_[seat_idx].grace_deadline_frame = dc.at_frame;
            }
            refresh_phase();
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::reconnect_request: {
            OnlineReconnectRequestPayload req{};
            if (!decode_reconnect_request_payload(pkt.payload.data(), pkt.header.payload_size, req)) {
                return OnlineWireStatus::malformed_payload;
            }
            const std::uint8_t seat_idx = seat_to_index(req.seat);
            if (seat_idx >= kOnlineMaxActiveSeats ||
                (config_.active_seat_mask & static_cast<std::uint8_t>(1u << seat_idx)) == 0u) {
                return OnlineWireStatus::malformed_payload;
            }
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::reconnect_handoff: {
            OnlineReconnectHandoffPayload ho{};
            if (!decode_reconnect_handoff_payload(pkt.payload.data(), pkt.header.payload_size, ho)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (ho.accepted == 0u) {
                if (ho.seat == config_.local_seat) {
                    const std::uint8_t seat_idx = seat_to_index(ho.seat);
                    if (seat_idx < kOnlineMaxActiveSeats) {
                        seats_[seat_idx].state = OnlineSeatConnectionState::disconnected_final;
                    }
                    phase_ = OnlineSessionPhase::ended;
                }
                return OnlineWireStatus::ok;
            }
            if (ho.active_seat_mask != config_.active_seat_mask) {
                return OnlineWireStatus::malformed_payload;
            }
            const std::uint8_t seat_idx = seat_to_index(ho.seat);
            if (seat_idx >= kOnlineMaxActiveSeats) {
                return OnlineWireStatus::malformed_payload;
            }

            seats_[seat_idx].state = OnlineSeatConnectionState::connected;
            seats_[seat_idx].reconnect_token = 0u;
            grace_elapsed_frames_ = 0u;

            if (ho.seat == config_.local_seat || ho.resume_frame != confirmed_frame_) {
                pending_handoff_ = ho;
                has_pending_handoff_ = true;
            }

            confirmed_frame_ = ho.resume_frame;
            next_local_input_frame_ = ho.resume_frame + config_.input_delay_frames;
            reset_input_window_from(ho.resume_frame);
            refresh_phase();
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::snapshot_chunk: {
            OnlineSnapshotChunkPayload chunk{};
            if (!decode_snapshot_chunk_payload(pkt.payload.data(), pkt.header.payload_size, chunk)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (chunk.active_seat_mask != config_.active_seat_mask) {
                return OnlineWireStatus::malformed_payload;
            }
            if (chunk.target_seat != config_.local_seat) {
                return OnlineWireStatus::ok;
            }
            const OnlineChunkStatus st = snapshot_assembler_.push_chunk(chunk);
            if (st == OnlineChunkStatus::crc_mismatch) {
                return OnlineWireStatus::crc32_mismatch;
            }
            if (st == OnlineChunkStatus::invalid_chunk ||
                st == OnlineChunkStatus::generation_mismatch ||
                st == OnlineChunkStatus::length_mismatch) {
                return OnlineWireStatus::malformed_payload;
            }
            if (st == OnlineChunkStatus::completed) {
                const std::uint8_t seat_idx = seat_to_index(chunk.target_seat);
                if (seat_idx < kOnlineMaxActiveSeats) {
                    seats_[seat_idx].state = OnlineSeatConnectionState::connected;
                    seats_[seat_idx].reconnect_token = 0u;
                }
                confirmed_frame_ = chunk.snapshot_frame;
                if (chunk.target_seat == OnlineSeat::spectator) {
                    input_ring_.fill(FrameInputSlot{});
                } else {
                    next_local_input_frame_ = chunk.snapshot_frame + config_.input_delay_frames;
                    reset_input_window_from(chunk.snapshot_frame);
                }
                refresh_phase();
            }
            return OnlineWireStatus::ok;
        }

        case OnlinePacketType::host_migration: {
            OnlineHostMigrationPayload hm{};
            if (!decode_host_migration_payload(pkt.payload.data(), pkt.header.payload_size, hm)) {
                return OnlineWireStatus::malformed_payload;
            }
            if (hm.active_seat_mask != config_.active_seat_mask) {
                return OnlineWireStatus::malformed_payload;
            }
            if (hm.old_host_seat == authority_seat_) {
                if (hm.migration_epoch <= migration_epoch_) {
                    return OnlineWireStatus::malformed_payload;
                }
                const std::uint8_t new_idx = seat_to_index(hm.new_host_seat);
                if (new_idx >= kOnlineMaxActiveSeats ||
                    (config_.active_seat_mask & static_cast<std::uint8_t>(1u << new_idx)) == 0u ||
                    seats_[new_idx].state != OnlineSeatConnectionState::connected) {
                    return OnlineWireStatus::malformed_payload;
                }
                const std::uint8_t old_idx = seat_to_index(hm.old_host_seat);
                if (old_idx < kOnlineMaxActiveSeats) {
                    seats_[old_idx].state = OnlineSeatConnectionState::disconnected_final;
                    seats_[old_idx].reconnect_token = 0u;
                }
                if (hm.new_host_seat != elect_fallback_host()) {
                    return OnlineWireStatus::malformed_payload;
                }
                authority_seat_ = hm.new_host_seat;
                migration_epoch_ = hm.migration_epoch;
                refresh_phase();
                return OnlineWireStatus::ok;
            }
            if (hm.new_host_seat == authority_seat_ && hm.migration_epoch == migration_epoch_) {
                return OnlineWireStatus::ok;
            }
            return OnlineWireStatus::malformed_payload;
        }

        case OnlinePacketType::ping:
        case OnlinePacketType::pong:
        case OnlinePacketType::room_invite_query:
        case OnlinePacketType::room_join_request:
        case OnlinePacketType::room_join_response:
        case OnlinePacketType::matchmaking_ticket:
            return OnlineWireStatus::ok;
        default:
            return OnlineWireStatus::unknown_packet_type;
    }
}

bool OnlineLockstepSession::any_seat_in_grace_pause() const noexcept {
    if (!config_.pause_on_grace_disconnect) {
        return false;
    }
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) != 0u &&
            seats_[i].state == OnlineSeatConnectionState::grace_window) {
            return true;
        }
    }
    return false;
}

bool OnlineLockstepSession::all_connected_seats_ready(const FrameInputSlot& slot) const noexcept {
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
            continue;
        }
        if (seats_[i].state == OnlineSeatConnectionState::connected && !slot.received[i]) {
            return false;
        }
    }
    return true;
}

void OnlineLockstepSession::refresh_phase() noexcept {
    if (phase_ == OnlineSessionPhase::desynced || phase_ == OnlineSessionPhase::ended) {
        return;
    }
    if (any_seat_in_grace_pause()) {
        phase_ = OnlineSessionPhase::paused_grace_reconnect;
        return;
    }
    const FrameInputSlot* slot = find_frame_slot(confirmed_frame_);
    if (slot != nullptr && all_connected_seats_ready(*slot)) {
        phase_ = OnlineSessionPhase::running;
    } else {
        phase_ = OnlineSessionPhase::paused_waiting_input;
    }
}

bool OnlineLockstepSession::can_step_lockstep() const noexcept {
    if (!initialized_) {
        return false;
    }
    if (phase_ == OnlineSessionPhase::desynced ||
        phase_ == OnlineSessionPhase::ended ||
        any_seat_in_grace_pause()) {
        return false;
    }
    const FrameInputSlot* slot = find_frame_slot(confirmed_frame_);
    return slot != nullptr && all_connected_seats_ready(*slot);
}

bool OnlineLockstepSession::try_step_lockstep(OnlineConfirmedFrameInputs& out_inputs) noexcept {
    if (!initialized_) {
        return false;
    }
    if (phase_ == OnlineSessionPhase::desynced || phase_ == OnlineSessionPhase::ended) {
        return false;
    }
    if (any_seat_in_grace_pause()) {
        phase_ = OnlineSessionPhase::paused_grace_reconnect;
        return false;
    }

    const FrameInputSlot* slot = find_frame_slot(confirmed_frame_);
    if (slot == nullptr || !all_connected_seats_ready(*slot)) {
        phase_ = OnlineSessionPhase::paused_waiting_input;
        return false;
    }

    OnlineConfirmedFrameInputs confirmed{};
    confirmed.frame = confirmed_frame_;
    confirmed.active_seat_mask = config_.active_seat_mask;
    input_digest32_ = fnv1a_32_fold(input_digest32_, confirmed_frame_);
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) != 0u &&
            seats_[i].state == OnlineSeatConnectionState::connected) {
            confirmed.inputs[i] = slot->buttons[i];
        } else {
            confirmed.inputs[i] = OnlineInputButtons{};
        }
        const std::uint32_t packed_btn = static_cast<std::uint32_t>(confirmed.inputs[i].held) |
                                         (static_cast<std::uint32_t>(confirmed.inputs[i].pressed) << 8u);
        input_digest32_ = fnv1a_32_fold(input_digest32_, packed_btn);
    }

    const std::size_t clear_idx = confirmed_frame_ % kOnlineInputWindowCapacity;
    input_ring_[clear_idx] = FrameInputSlot{};
    ++confirmed_frame_;
    phase_ = OnlineSessionPhase::running;
    out_inputs = confirmed;
    return true;
}

void OnlineLockstepSession::evaluate_checksum_desync(ChecksumRecord& rec) noexcept {
    if (!rec.valid || !rec.has_local) {
        return;
    }
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if (rec.has_remote[i] && rec.remote_checksum64[i] != rec.local_checksum64) {
            if (!desync_report_.detected) {
                ++desync_count_;
            }
            desync_report_.detected = true;
            desync_report_.local_seat = config_.local_seat;
            desync_report_.remote_seat = index_to_active_seat(i);
            desync_report_.frame = rec.frame;
            desync_report_.local_checksum64 = rec.local_checksum64;
            desync_report_.remote_checksum64 = rec.remote_checksum64[i];
            desync_report_.local_input_digest32 = rec.local_input_digest32;
            desync_report_.remote_input_digest32 = rec.remote_input_digest32[i];
            phase_ = OnlineSessionPhase::desynced;

            if (is_active_player_seat(config_.local_seat)) {
                std::uint8_t alert_bytes[32]{};
                std::uint16_t alert_size = 0u;
                if (encode_desync_alert_payload(desync_report_, alert_bytes, sizeof(alert_bytes), alert_size)) {
                    (void)queue_packet(OnlinePacketType::desync_alert, 0u, alert_bytes, alert_size);
                }
            }
            return;
        }
    }
}

bool OnlineLockstepSession::record_local_checksum(
    std::uint32_t frame,
    std::uint64_t state_checksum64,
    bool emit_packet) noexcept {
    if (!initialized_) {
        return false;
    }
    ChecksumRecord* rec = find_or_alloc_checksum_slot(frame);
    if (rec == nullptr) {
        return false;
    }
    rec->has_local = true;
    rec->local_checksum64 = state_checksum64;
    rec->local_input_digest32 = input_digest32_;
    last_local_checksum64_ = state_checksum64;
    evaluate_checksum_desync(*rec);

    if (emit_packet && is_active_player_seat(config_.local_seat)) {
        OnlineStateChecksumPayload payload{};
        payload.frame = frame;
        payload.sender_seat = config_.local_seat;
        payload.state_checksum64 = state_checksum64;
        payload.input_digest32 = input_digest32_;

        std::uint8_t encoded[24]{};
        std::uint16_t encoded_size = 0u;
        if (!encode_state_checksum_payload(payload, encoded, sizeof(encoded), encoded_size)) {
            return false;
        }
        return queue_packet(OnlinePacketType::state_checksum, 0u, encoded, encoded_size);
    }
    return true;
}

bool OnlineLockstepSession::initiate_disconnect(
    OnlineSeat seat,
    OnlineDisconnectReason reason,
    bool allow_reconnect,
    std::uint32_t reconnect_token) noexcept {
    if (!initialized_ || !is_active_player_seat(seat)) {
        return false;
    }
    const std::uint8_t idx = seat_to_index(seat);
    if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << idx)) == 0u) {
        return false;
    }

    const std::uint32_t grace_frames = allow_reconnect ? config_.grace_window_frames : 0u;
    if (allow_reconnect && grace_frames > 0u) {
        seats_[idx].state = OnlineSeatConnectionState::grace_window;
        seats_[idx].disconnected_at_frame = confirmed_frame_;
        seats_[idx].grace_deadline_frame = confirmed_frame_ + grace_frames;
        seats_[idx].reconnect_token = reconnect_token;
        grace_elapsed_frames_ = 0u;
    } else {
        seats_[idx].state = OnlineSeatConnectionState::disconnected_final;
        seats_[idx].disconnected_at_frame = confirmed_frame_;
        seats_[idx].grace_deadline_frame = confirmed_frame_;
        seats_[idx].reconnect_token = 0u;
    }

    OnlineDisconnectPayload dc{};
    dc.seat = seat;
    dc.reason = reason;
    dc.allow_reconnect = (allow_reconnect && grace_frames > 0u) ? 1u : 0u;
    dc.at_frame = confirmed_frame_;
    dc.grace_window_frames = grace_frames;
    dc.reconnect_token = reconnect_token;

    std::uint8_t encoded[16]{};
    std::uint16_t encoded_size = 0u;
    if (!encode_disconnect_payload(dc, encoded, sizeof(encoded), encoded_size)) {
        return false;
    }
    const bool queued = queue_packet(OnlinePacketType::disconnect_notice, 0u, encoded, encoded_size);
    refresh_phase();
    return queued;
}

void OnlineLockstepSession::advance_grace_tick(std::uint32_t elapsed_frames) noexcept {
    if (!initialized_ || phase_ != OnlineSessionPhase::paused_grace_reconnect) {
        return;
    }
    grace_elapsed_frames_ += elapsed_frames;
    bool expired_any = false;
    bool authority_expired = false;
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
            continue;
        }
        if (seats_[i].state == OnlineSeatConnectionState::grace_window) {
            if (confirmed_frame_ + grace_elapsed_frames_ > seats_[i].grace_deadline_frame) {
                seats_[i].state = OnlineSeatConnectionState::disconnected_final;
                seats_[i].reconnect_token = 0u;
                expired_any = true;
                if (index_to_active_seat(i) == authority_seat_) {
                    authority_expired = true;
                }
            }
        }
    }
    if (authority_expired) {
        (void)trigger_host_migration(OnlineDisconnectReason::timeout);
    } else if (expired_any) {
        refresh_phase();
    }
}

bool OnlineLockstepSession::build_reconnect_request(
    std::uint32_t reconnect_token,
    OnlineWireFrame& out_frame) noexcept {
    if (!initialized_ || !is_active_player_seat(config_.local_seat)) {
        return false;
    }
    OnlineReconnectRequestPayload req{};
    req.seat = config_.local_seat;
    req.reconnect_token = reconnect_token;
    req.last_confirmed_frame = confirmed_frame_;
    req.client_nonce = next_sequence_;

    std::uint8_t encoded[16]{};
    std::uint16_t encoded_size = 0u;
    if (!encode_reconnect_request_payload(req, encoded, sizeof(encoded), encoded_size)) {
        return false;
    }
    return encode_wire_packet(
        OnlinePacketType::reconnect_request,
        0u,
        config_.local_seat,
        config_.session_id,
        next_sequence_++,
        encoded,
        encoded_size,
        out_frame);
}

bool OnlineLockstepSession::accept_reconnect_and_emit_handoff(
    OnlineSeat seat,
    std::uint32_t reconnect_token,
    const std::uint8_t* snapshot_bytes,
    std::uint32_t snapshot_size,
    std::uint64_t snapshot_checksum64) noexcept {
    if (!initialized_ || !is_active_player_seat(seat)) {
        return false;
    }
    if (snapshot_size > kOnlineMaxReconnectStateBytes || (snapshot_size > 0u && snapshot_bytes == nullptr)) {
        return false;
    }
    const std::uint8_t idx = seat_to_index(seat);
    if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << idx)) == 0u) {
        return false;
    }

    OnlineReconnectHandoffPayload ho{};
    ho.seat = seat;
    ho.active_seat_mask = config_.active_seat_mask;
    ho.resume_frame = confirmed_frame_;
    ho.grace_deadline_frame = seats_[idx].grace_deadline_frame;

    const bool token_ok = seats_[idx].state == OnlineSeatConnectionState::grace_window &&
                          seats_[idx].reconnect_token == reconnect_token &&
                          (confirmed_frame_ + grace_elapsed_frames_ <= seats_[idx].grace_deadline_frame);

    if (!token_ok) {
        ho.accepted = 0u;
        ho.state_blob_size = 0u;
        ho.state_checksum64 = 0u;
        std::uint8_t encoded[280]{};
        std::uint16_t encoded_size = 0u;
        if (!encode_reconnect_handoff_payload(ho, encoded, sizeof(encoded), encoded_size)) {
            return false;
        }
        return queue_packet(OnlinePacketType::reconnect_handoff, 0u, encoded, encoded_size);
    }

    seats_[idx].state = OnlineSeatConnectionState::connected;
    seats_[idx].reconnect_token = 0u;
    grace_elapsed_frames_ = 0u;
    next_local_input_frame_ = confirmed_frame_ + config_.input_delay_frames;
    reset_input_window_from(confirmed_frame_);

    ho.accepted = 1u;
    ho.state_blob_size = snapshot_size;
    ho.state_checksum64 = snapshot_checksum64;
    if (snapshot_size > 0u) {
        std::memcpy(ho.state_blob.data(), snapshot_bytes, snapshot_size);
    }

    std::uint8_t encoded[280]{};
    std::uint16_t encoded_size = 0u;
    if (!encode_reconnect_handoff_payload(ho, encoded, sizeof(encoded), encoded_size)) {
        return false;
    }
    const bool queued = queue_packet(OnlinePacketType::reconnect_handoff, 0u, encoded, encoded_size);
    refresh_phase();
    return queued;
}

bool OnlineLockstepSession::consume_pending_handoff(OnlineReconnectHandoffPayload& out_handoff) noexcept {
    if (!has_pending_handoff_) {
        return false;
    }
    out_handoff = pending_handoff_;
    has_pending_handoff_ = false;
    return true;
}

std::uint16_t OnlineLockstepSession::snapshot_chunk_count(std::uint32_t snapshot_size) noexcept {
    if (snapshot_size == 0u) {
        return 1u;
    }
    if (snapshot_size > kOnlineMaxStreamingSnapshotBytes) {
        return 0u;
    }
    return static_cast<std::uint16_t>(
        (snapshot_size + static_cast<std::uint32_t>(kOnlineSnapshotChunkDataBytes) - 1u) /
        static_cast<std::uint32_t>(kOnlineSnapshotChunkDataBytes));
}

bool OnlineLockstepSession::build_snapshot_chunk_packet(
    OnlineSeat target_seat,
    std::uint32_t generation,
    std::uint32_t snapshot_frame,
    const std::uint8_t* snapshot_bytes,
    std::uint32_t snapshot_size,
    std::uint64_t state_checksum64,
    std::uint16_t chunk_index,
    OnlineWireFrame& out_frame) noexcept {
    if (!initialized_ || generation == 0u || snapshot_size > kOnlineMaxStreamingSnapshotBytes) {
        return false;
    }
    if (snapshot_size > 0u && snapshot_bytes == nullptr) {
        return false;
    }
    if (static_cast<std::uint8_t>(target_seat) > static_cast<std::uint8_t>(OnlineSeat::spectator)) {
        return false;
    }
    const std::uint16_t total_chunks = snapshot_chunk_count(snapshot_size);
    if (total_chunks == 0u || chunk_index >= total_chunks) {
        return false;
    }

    const std::size_t offset = static_cast<std::size_t>(chunk_index) * kOnlineSnapshotChunkDataBytes;
    const std::uint16_t chunk_bytes = (snapshot_size == 0u)
                                          ? 0u
                                          : static_cast<std::uint16_t>(std::min<std::size_t>(
                                                kOnlineSnapshotChunkDataBytes,
                                                static_cast<std::size_t>(snapshot_size) - offset));

    OnlineSnapshotChunkPayload chunk{};
    chunk.generation = generation;
    chunk.snapshot_frame = snapshot_frame;
    chunk.total_snapshot_bytes = snapshot_size;
    chunk.full_snapshot_crc32 = compute_crc32(snapshot_bytes, snapshot_size);
    chunk.full_state_checksum64 = state_checksum64;
    chunk.chunk_index = chunk_index;
    chunk.total_chunks = total_chunks;
    chunk.chunk_bytes = chunk_bytes;
    chunk.target_seat = target_seat;
    chunk.active_seat_mask = config_.active_seat_mask;
    if (chunk_bytes > 0u) {
        std::memcpy(chunk.data.data(), snapshot_bytes + offset, chunk_bytes);
    }
    chunk.chunk_crc32 = compute_crc32(chunk.data.data(), chunk_bytes);

    std::array<std::uint8_t, 320> encoded{};
    std::uint16_t encoded_size = 0u;
    if (!encode_snapshot_chunk_payload(chunk, encoded.data(), encoded.size(), encoded_size)) {
        return false;
    }
    return encode_wire_packet(
        OnlinePacketType::snapshot_chunk,
        0u,
        config_.local_seat,
        config_.session_id,
        next_sequence_++,
        encoded.data(),
        encoded_size,
        out_frame);
}

void OnlineLockstepSession::reset_snapshot_assembler(std::uint32_t expected_generation) noexcept {
    if (expected_generation == 0u) {
        snapshot_assembler_.reset();
    } else {
        snapshot_assembler_.begin_expected_generation(expected_generation);
    }
}

OnlineSeat OnlineLockstepSession::elect_fallback_host() const noexcept {
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((config_.active_seat_mask & static_cast<std::uint8_t>(1u << i)) == 0u) {
            continue;
        }
        const OnlineSeat candidate = index_to_active_seat(i);
        if (candidate != authority_seat_ &&
            seats_[i].state == OnlineSeatConnectionState::connected) {
            return candidate;
        }
    }
    return OnlineSeat::unassigned;
}

bool OnlineLockstepSession::trigger_host_migration(
    OnlineDisconnectReason reason,
    OnlineHostMigrationPayload* out_payload) noexcept {
    if (!initialized_) {
        return false;
    }
    const OnlineSeat new_host = elect_fallback_host();
    if (new_host == OnlineSeat::unassigned) {
        phase_ = OnlineSessionPhase::ended;
        return false;
    }

    const OnlineSeat old_host = authority_seat_;
    const std::uint8_t old_idx = seat_to_index(old_host);
    if (old_idx < kOnlineMaxActiveSeats) {
        seats_[old_idx].state = OnlineSeatConnectionState::disconnected_final;
        seats_[old_idx].reconnect_token = 0u;
    }

    authority_seat_ = new_host;
    ++migration_epoch_;

    OnlineHostMigrationPayload payload{};
    payload.old_host_seat = old_host;
    payload.new_host_seat = new_host;
    payload.active_seat_mask = config_.active_seat_mask;
    payload.reason = reason;
    payload.migration_epoch = migration_epoch_;
    payload.at_frame = confirmed_frame_;
    payload.state_checksum64 = last_local_checksum64_;

    if (out_payload != nullptr) {
        *out_payload = payload;
    }

    if (config_.local_seat == new_host) {
        std::uint8_t encoded[32]{};
        std::uint16_t encoded_size = 0u;
        if (encode_host_migration_payload(payload, encoded, sizeof(encoded), encoded_size)) {
            (void)queue_packet(OnlinePacketType::host_migration, 0u, encoded, encoded_size);
        }
    }
    refresh_phase();
    return true;
}

void OnlineLockstepSession::record_rtt_sample_ms(std::uint32_t rtt_ms) noexcept {
    if (!has_rtt_sample_) {
        rtt_ema_ms_ = rtt_ms;
        has_rtt_sample_ = true;
    } else {
        rtt_ema_ms_ = (rtt_ema_ms_ * 7u + rtt_ms + 4u) / 8u;
    }
}

OnlineSessionTelemetry OnlineLockstepSession::telemetry() const noexcept {
    OnlineSessionTelemetry t{};
    t.session_id = config_.session_id;
    t.last_local_checksum64 = last_local_checksum64_;
    t.local_seat = config_.local_seat;
    t.authority_seat = authority_seat_;
    t.phase = phase_;

    const std::uint32_t one_way_ms = rtt_ema_ms_ / 2u;
    const std::uint32_t adaptive_delay = has_rtt_sample_
                                             ? std::min<std::uint32_t>(8u, (one_way_ms + 15u) / 16u)
                                             : config_.input_delay_frames;
    t.recommended_input_delay_frames = static_cast<std::uint8_t>(adaptive_delay);
    t.confirmed_frame = confirmed_frame_;
    t.migration_epoch = migration_epoch_;
    t.rtt_ema_ms = rtt_ema_ms_;

    const std::uint64_t total_expected =
        static_cast<std::uint64_t>(packets_received_) + static_cast<std::uint64_t>(packets_lost_estimated_);
    t.loss_bps = (total_expected > 0u)
                     ? static_cast<std::uint32_t>((static_cast<std::uint64_t>(packets_lost_estimated_) * 10000ULL) / total_expected)
                     : 0u;
    t.packets_sent = packets_sent_;
    t.packets_received = packets_received_;
    t.packets_lost_estimated = packets_lost_estimated_;
    t.desync_count = desync_count_;
    return t;
}

OnlineSeatConnectionState OnlineLockstepSession::seat_state(OnlineSeat seat) const noexcept {
    const std::uint8_t idx = seat_to_index(seat);
    if (idx >= kOnlineMaxActiveSeats) {
        return OnlineSeatConnectionState::empty;
    }
    return seats_[idx].state;
}

SimulatedNetLink::SimulatedNetLink(const SimulatedLinkConfig& config)
    : config_(config),
      prng_state_(config.seed == 0u ? 0x434D4A4E45543031ULL : config.seed),
      pool_(std::make_unique<PacketPool>()) {}

void SimulatedNetLink::reset(const SimulatedLinkConfig& config) noexcept {
    config_ = config;
    prng_state_ = (config.seed == 0u) ? 0x434D4A4E45543031ULL : config.seed;
    now_ms_ = 0u;
    next_enqueue_seq_ = 1u;
    stats_ = SimulatedNetStats{};
    if (pool_ != nullptr) {
        pool_->slots.fill(ScheduledPacket{});
        for (auto& row : pool_->last_delivered_seq) {
            row.fill(0u);
        }
    }
}

std::uint64_t SimulatedNetLink::next_u64() noexcept {
    prng_state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = prng_state_;
    z = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27u)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31u);
}

bool SimulatedNetLink::enqueue_copy(
    std::uint8_t src_node,
    std::uint8_t dst_node,
    std::uint64_t deliver_at_ms,
    std::uint64_t seq,
    const OnlineWireFrame& frame) noexcept {
    if (pool_ == nullptr) {
        ++stats_.pool_overflows;
        return false;
    }
    for (auto& slot : pool_->slots) {
        if (!slot.occupied) {
            slot.occupied = true;
            slot.src_node = src_node;
            slot.dst_node = dst_node;
            slot.deliver_at_ms = deliver_at_ms;
            slot.enqueue_seq = seq;
            slot.frame = frame;
            return true;
        }
    }
    ++stats_.pool_overflows;
    return false;
}

bool SimulatedNetLink::send(
    std::uint8_t src_node,
    std::uint8_t dst_node,
    const OnlineWireFrame& frame) noexcept {
    if (src_node >= kOnlineMaxSimNodes || dst_node >= kOnlineMaxSimNodes) {
        return false;
    }
    ++stats_.sent;

    if (config_.drop_percent > 0u && (next_u64() % 100u) < config_.drop_percent) {
        ++stats_.dropped;
        return true;
    }

    const std::uint64_t base_one_way = static_cast<std::uint64_t>(config_.rtt_ms / 2u);
    const std::uint64_t jitter = (config_.jitter_ms > 0u)
                                     ? (next_u64() % (static_cast<std::uint64_t>(config_.jitter_ms) + 1u))
                                     : 0u;
    std::uint64_t reorder_extra = 0u;
    if (config_.reorder_percent > 0u && (next_u64() % 100u) < config_.reorder_percent) {
        reorder_extra = 12u + (next_u64() % (static_cast<std::uint64_t>(config_.jitter_ms) + 30u));
    }

    const std::uint64_t seq = next_enqueue_seq_++;
    const std::uint64_t deliver_at = now_ms_ + base_one_way + jitter + reorder_extra;
    if (!enqueue_copy(src_node, dst_node, deliver_at, seq, frame)) {
        return false;
    }

    if (config_.duplicate_percent > 0u && (next_u64() % 100u) < config_.duplicate_percent) {
        const std::uint64_t dup_extra = 1u + (next_u64() % 12u);
        if (enqueue_copy(src_node, dst_node, deliver_at + dup_extra, next_enqueue_seq_++, frame)) {
            ++stats_.duplicated;
        }
    }
    return true;
}

void SimulatedNetLink::broadcast(
    std::uint8_t src_node,
    std::uint8_t active_mask,
    const OnlineWireFrame& frame) noexcept {
    for (std::uint8_t dst = 0u; dst < kOnlineMaxSimNodes; ++dst) {
        if (dst == src_node) {
            continue;
        }
        if ((active_mask & static_cast<std::uint8_t>(1u << dst)) != 0u) {
            (void)send(src_node, dst, frame);
        }
    }
}

void SimulatedNetLink::advance_ms(std::uint32_t dt_ms) noexcept {
    now_ms_ += dt_ms;
}

bool SimulatedNetLink::poll_ready(std::uint8_t dst_node, OnlineWireFrame& out_frame) noexcept {
    if (pool_ == nullptr || dst_node >= kOnlineMaxSimNodes) {
        return false;
    }

    std::size_t best_idx = pool_->slots.size();
    for (std::size_t i = 0u; i < pool_->slots.size(); ++i) {
        const ScheduledPacket& slot = pool_->slots[i];
        if (!slot.occupied || slot.dst_node != dst_node || slot.deliver_at_ms > now_ms_) {
            continue;
        }
        if (best_idx == pool_->slots.size() ||
            slot.deliver_at_ms < pool_->slots[best_idx].deliver_at_ms ||
            (slot.deliver_at_ms == pool_->slots[best_idx].deliver_at_ms &&
             slot.enqueue_seq < pool_->slots[best_idx].enqueue_seq)) {
            best_idx = i;
        }
    }

    if (best_idx == pool_->slots.size()) {
        return false;
    }

    ScheduledPacket& chosen = pool_->slots[best_idx];
    std::uint64_t& last_seq = pool_->last_delivered_seq[chosen.src_node][chosen.dst_node];
    if (last_seq != 0u && chosen.enqueue_seq < last_seq) {
        ++stats_.reordered_deliveries;
    }
    if (chosen.enqueue_seq > last_seq) {
        last_seq = chosen.enqueue_seq;
    }

    out_frame = chosen.frame;
    chosen = ScheduledPacket{};
    ++stats_.delivered;
    return true;
}

std::size_t SimulatedNetLink::pending_count() const noexcept {
    if (pool_ == nullptr) {
        return 0u;
    }
    std::size_t count = 0u;
    for (const auto& slot : pool_->slots) {
        if (slot.occupied) {
            ++count;
        }
    }
    return count;
}

namespace {

bool append_str(char* buf, std::size_t cap, std::size_t& pos, const char* s) noexcept {
    while (*s != '\0') {
        if (pos + 1u >= cap) {
            return false;
        }
        buf[pos++] = *s++;
    }
    return true;
}

bool append_u64(char* buf, std::size_t cap, std::size_t& pos, std::uint64_t v) noexcept {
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

bool append_hex64(char* buf, std::size_t cap, std::size_t& pos, std::uint64_t v) noexcept {
    static constexpr char kHex[] = "0123456789abcdef";
    if (!append_str(buf, cap, pos, "\"0x")) {
        return false;
    }
    if (pos + 18u >= cap) {
        return false;
    }
    for (int shift = 60; shift >= 0; shift -= 4) {
        buf[pos++] = kHex[(v >> static_cast<unsigned>(shift)) & 0xFu];
    }
    buf[pos++] = '"';
    return true;
}

const char* phase_name(OnlineSessionPhase phase) noexcept {
    switch (phase) {
        case OnlineSessionPhase::waiting_for_players: return "waiting_for_players";
        case OnlineSessionPhase::running: return "running";
        case OnlineSessionPhase::paused_waiting_input: return "paused_waiting_input";
        case OnlineSessionPhase::paused_grace_reconnect: return "paused_grace_reconnect";
        case OnlineSessionPhase::desynced: return "desynced";
        case OnlineSessionPhase::ended: return "ended";
        default: return "unknown";
    }
}

} // namespace

bool export_online_session_json(
    const OnlineLockstepSession& session,
    char* out_buf,
    std::size_t capacity,
    std::size_t& out_len) noexcept {
    if (out_buf == nullptr || capacity == 0u) {
        return false;
    }
    const OnlineSessionTelemetry t = session.telemetry();
    std::size_t pos = 0u;
    const bool ok =
        append_str(out_buf, capacity, pos, "{\"session_id\":") &&
        append_u64(out_buf, capacity, pos, t.session_id) &&
        append_str(out_buf, capacity, pos, ",\"local_seat\":\"") &&
        append_str(out_buf, capacity, pos, seat_name(t.local_seat)) &&
        append_str(out_buf, capacity, pos, "\",\"authority_seat\":\"") &&
        append_str(out_buf, capacity, pos, seat_name(t.authority_seat)) &&
        append_str(out_buf, capacity, pos, "\",\"phase\":\"") &&
        append_str(out_buf, capacity, pos, phase_name(t.phase)) &&
        append_str(out_buf, capacity, pos, "\",\"confirmed_frame\":") &&
        append_u64(out_buf, capacity, pos, t.confirmed_frame) &&
        append_str(out_buf, capacity, pos, ",\"migration_epoch\":") &&
        append_u64(out_buf, capacity, pos, t.migration_epoch) &&
        append_str(out_buf, capacity, pos, ",\"rtt_ema_ms\":") &&
        append_u64(out_buf, capacity, pos, t.rtt_ema_ms) &&
        append_str(out_buf, capacity, pos, ",\"loss_bps\":") &&
        append_u64(out_buf, capacity, pos, t.loss_bps) &&
        append_str(out_buf, capacity, pos, ",\"recommended_input_delay_frames\":") &&
        append_u64(out_buf, capacity, pos, t.recommended_input_delay_frames) &&
        append_str(out_buf, capacity, pos, ",\"packets_sent\":") &&
        append_u64(out_buf, capacity, pos, t.packets_sent) &&
        append_str(out_buf, capacity, pos, ",\"packets_received\":") &&
        append_u64(out_buf, capacity, pos, t.packets_received) &&
        append_str(out_buf, capacity, pos, ",\"packets_lost_estimated\":") &&
        append_u64(out_buf, capacity, pos, t.packets_lost_estimated) &&
        append_str(out_buf, capacity, pos, ",\"desync_count\":") &&
        append_u64(out_buf, capacity, pos, t.desync_count) &&
        append_str(out_buf, capacity, pos, ",\"last_local_checksum64\":") &&
        append_hex64(out_buf, capacity, pos, t.last_local_checksum64) &&
        append_str(out_buf, capacity, pos, "}");
    if (!ok) {
        return false;
    }
    out_buf[pos] = '\0';
    out_len = pos;
    return true;
}

std::string export_online_session_json(const OnlineLockstepSession& session) {
    char buf[768]{};
    std::size_t len = 0u;
    if (!export_online_session_json(session, buf, sizeof(buf), len)) {
        return {};
    }
    return std::string(buf, len);
}

namespace {

bool append_json_escaped(char* buf, std::size_t cap, std::size_t& pos, std::string_view sv) noexcept {
    for (char ch : sv) {
        if (ch == '"' || ch == '\\') {
            if (pos + 2u >= cap) {
                return false;
            }
            buf[pos++] = '\\';
            buf[pos++] = ch;
        } else if (static_cast<unsigned char>(ch) < 0x20u) {
            continue;
        } else {
            if (pos + 1u >= cap) {
                return false;
            }
            buf[pos++] = ch;
        }
    }
    return true;
}

} // namespace

bool export_matchmaking_directory_json(
    const OnlineMatchmakingDirectory& directory,
    std::uint64_t now_tick,
    char* out_buf,
    std::size_t capacity,
    std::size_t& out_len) noexcept {
    if (out_buf == nullptr || capacity == 0u) {
        return false;
    }
    std::size_t pos = 0u;
    bool ok = append_str(out_buf, capacity, pos, "{\"now_tick\":") &&
              append_u64(out_buf, capacity, pos, now_tick) &&
              append_str(out_buf, capacity, pos, ",\"queue_size\":") &&
              append_u64(out_buf, capacity, pos, directory.queue_size()) &&
              append_str(out_buf, capacity, pos, ",\"tickets\":[");
    if (!ok) {
        out_buf[0] = '\0';
        out_len = 0u;
        return false;
    }

    bool first = true;
    for (std::size_t i = 0u; i < kOnlineMaxMatchmakingTickets; ++i) {
        const OnlineMatchmakingDirTicket* t = directory.ticket_at(i);
        if (t == nullptr) {
            continue;
        }
        const std::uint16_t eff_band = directory.effective_skill_band(*t, now_tick);
        const char* mode_str = (t->mode == OnlineMatchMode::rebirth_fx) ? "rebirth_fx" : "classic_original";
        ok = (first ? true : append_str(out_buf, capacity, pos, ",")) &&
             append_str(out_buf, capacity, pos, "{\"ticket_id\":") &&
             append_u64(out_buf, capacity, pos, t->ticket_id) &&
             append_str(out_buf, capacity, pos, ",\"player_uid\":") &&
             append_u64(out_buf, capacity, pos, t->player_uid) &&
             append_str(out_buf, capacity, pos, ",\"mode\":\"") &&
             append_str(out_buf, capacity, pos, mode_str) &&
             append_str(out_buf, capacity, pos, "\",\"participant_cap\":") &&
             append_u64(out_buf, capacity, pos, t->participant_cap) &&
             append_str(out_buf, capacity, pos, ",\"stage_id\":") &&
             append_u64(out_buf, capacity, pos, t->stage_id) &&
             append_str(out_buf, capacity, pos, ",\"max_latency_ms\":") &&
             append_u64(out_buf, capacity, pos, t->max_latency_ms) &&
             append_str(out_buf, capacity, pos, ",\"reported_latency_ms\":") &&
             append_u64(out_buf, capacity, pos, t->reported_latency_ms) &&
             append_str(out_buf, capacity, pos, ",\"skill_rating\":") &&
             append_u64(out_buf, capacity, pos, t->skill_rating) &&
             append_str(out_buf, capacity, pos, ",\"effective_skill_band\":") &&
             append_u64(out_buf, capacity, pos, eff_band) &&
             append_str(out_buf, capacity, pos, ",\"ruleset_crc32\":") &&
             append_u64(out_buf, capacity, pos, t->ruleset_crc32) &&
             append_str(out_buf, capacity, pos, ",\"player_tag\":\"") &&
             append_json_escaped(out_buf, capacity, pos, fixed_tag_view(t->player_tag)) &&
             append_str(out_buf, capacity, pos, "\"}");
        if (!ok) {
            out_buf[0] = '\0';
            out_len = 0u;
            return false;
        }
        first = false;
    }

    if (!append_str(out_buf, capacity, pos, "]}")) {
        out_buf[0] = '\0';
        out_len = 0u;
        return false;
    }
    out_buf[pos] = '\0';
    out_len = pos;
    return true;
}

std::string export_matchmaking_directory_json(
    const OnlineMatchmakingDirectory& directory,
    std::uint64_t now_tick) {
    char buf[4096]{};
    std::size_t len = 0u;
    if (!export_matchmaking_directory_json(directory, now_tick, buf, sizeof(buf), len)) {
        return {};
    }
    return std::string(buf, len);
}

bool OnlineRollbackInputWindow::initialize(
    std::uint8_t active_seat_mask,
    std::uint8_t max_rollback_frames) noexcept {
    if ((active_seat_mask & 0xF0u) != 0u) {
        return false;
    }
    std::uint8_t count = 0u;
    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        if ((active_seat_mask & static_cast<std::uint8_t>(1u << i)) != 0u) {
            ++count;
        }
    }
    if (count < 2u || max_rollback_frames == 0u || max_rollback_frames > kOnlineMaxRollbackFrames) {
        return false;
    }

    active_seat_mask_ = active_seat_mask;
    max_rollback_frames_ = max_rollback_frames;
    initialized_ = true;
    has_pending_rollback_ = false;
    confirmed_frame_ = 0u;
    speculative_frame_ = 0u;
    pending_rollback_frame_ = 0u;
    max_rollback_depth_ = 0u;
    mispredict_rollback_count_ = 0u;
    prediction_hit_count_ = 0u;
    rolled_back_frames_total_ = 0u;
    last_confirmed_inputs_.fill(OnlineInputButtons{});
    ring_.fill(OnlineRollbackFrameEntry{});
    return true;
}

OnlineInputButtons OnlineRollbackInputWindow::predict_remote_input(
    OnlineSeat seat,
    std::uint32_t frame) const noexcept {
    const std::uint8_t seat_idx = seat_to_index(seat);
    if (!initialized_ || seat_idx >= kOnlineMaxActiveSeats) {
        return OnlineInputButtons{};
    }
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << seat_idx);
    if ((active_seat_mask_ & bit) == 0u) {
        return OnlineInputButtons{};
    }

    // Repeat-last-input prediction: walk back through active window slots, then fall back to last_confirmed_inputs_.
    for (std::uint32_t back = 1u; back <= max_rollback_frames_ && frame >= back; ++back) {
        const std::uint32_t f = frame - back;
        if (f < confirmed_frame_) {
            break;
        }
        const OnlineRollbackFrameEntry& e = ring_[f % kOnlineMaxRollbackFrames];
        if (e.valid && e.frame == f && ((e.confirmed_mask | e.predicted_mask) & bit) != 0u) {
            return e.inputs[seat_idx];
        }
    }
    return last_confirmed_inputs_[seat_idx];
}

bool OnlineRollbackInputWindow::record_pre_frame_state(
    std::uint32_t frame,
    const std::uint8_t* state_bytes,
    std::uint32_t state_size,
    std::uint64_t state_checksum64) noexcept {
    if (!initialized_ || state_size > kOnlineMaxRollbackSnapshotBytes) {
        return false;
    }
    if (state_size > 0u && state_bytes == nullptr) {
        return false;
    }
    if (frame < confirmed_frame_ || frame >= confirmed_frame_ + max_rollback_frames_) {
        return false;
    }

    OnlineRollbackFrameEntry& entry = ring_[frame % kOnlineMaxRollbackFrames];
    if (!entry.valid || entry.frame != frame) {
        entry = OnlineRollbackFrameEntry{};
        entry.frame = frame;
        entry.valid = true;
    }
    entry.snapshot_size = static_cast<std::uint8_t>(state_size);
    entry.pre_frame_checksum64 = state_checksum64;
    if (state_size > 0u) {
        std::memcpy(entry.pre_frame_snapshot.data(), state_bytes, state_size);
    }
    return true;
}

bool OnlineRollbackInputWindow::stage_speculative_frame(
    std::uint32_t frame,
    OnlineSeat local_seat,
    OnlineInputButtons local_input,
    OnlineConfirmedFrameInputs& out_inputs,
    std::uint8_t& out_predicted_mask) noexcept {
    if (!initialized_ || frame != speculative_frame_) {
        return false;
    }
    if (frame < confirmed_frame_ || frame >= confirmed_frame_ + max_rollback_frames_) {
        return false;
    }

    OnlineRollbackFrameEntry& entry = ring_[frame % kOnlineMaxRollbackFrames];
    if (!entry.valid || entry.frame != frame) {
        entry = OnlineRollbackFrameEntry{};
        entry.frame = frame;
        entry.valid = true;
    }

    const std::uint8_t local_idx = seat_to_index(local_seat);
    if (local_idx < kOnlineMaxActiveSeats &&
        (active_seat_mask_ & static_cast<std::uint8_t>(1u << local_idx)) != 0u) {
        const std::uint8_t local_bit = static_cast<std::uint8_t>(1u << local_idx);
        entry.inputs[local_idx] = local_input;
        entry.confirmed_mask = static_cast<std::uint8_t>(entry.confirmed_mask | local_bit);
        entry.predicted_mask = static_cast<std::uint8_t>(entry.predicted_mask & static_cast<std::uint8_t>(~local_bit));
    }

    for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << i);
        if ((active_seat_mask_ & bit) == 0u) {
            entry.inputs[i] = OnlineInputButtons{};
            continue;
        }
        if ((entry.confirmed_mask & bit) == 0u) {
            entry.inputs[i] = predict_remote_input(index_to_active_seat(i), frame);
            entry.predicted_mask = static_cast<std::uint8_t>(entry.predicted_mask | bit);
        }
    }

    out_inputs.frame = frame;
    out_inputs.active_seat_mask = active_seat_mask_;
    out_inputs.inputs = entry.inputs;
    out_predicted_mask = entry.predicted_mask;
    speculative_frame_ = frame + 1u;
    advance_confirmed_cursor();
    return true;
}

void OnlineRollbackInputWindow::advance_confirmed_cursor() noexcept {
    while (confirmed_frame_ < speculative_frame_) {
        OnlineRollbackFrameEntry& entry = ring_[confirmed_frame_ % kOnlineMaxRollbackFrames];
        if (!entry.valid || entry.frame != confirmed_frame_) {
            break;
        }
        if ((entry.confirmed_mask & active_seat_mask_) != active_seat_mask_) {
            break;
        }
        for (std::uint8_t i = 0u; i < kOnlineMaxActiveSeats; ++i) {
            if ((active_seat_mask_ & static_cast<std::uint8_t>(1u << i)) != 0u) {
                last_confirmed_inputs_[i] = entry.inputs[i];
            }
        }
        entry = OnlineRollbackFrameEntry{};
        ++confirmed_frame_;
    }
}

bool OnlineRollbackInputWindow::confirm_authoritative_input(
    std::uint32_t frame,
    OnlineSeat seat,
    OnlineInputButtons authoritative_buttons) noexcept {
    if (!initialized_) {
        return false;
    }
    const std::uint8_t seat_idx = seat_to_index(seat);
    if (seat_idx >= kOnlineMaxActiveSeats) {
        return false;
    }
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << seat_idx);
    if ((active_seat_mask_ & bit) == 0u) {
        return false;
    }
    if (frame < confirmed_frame_) {
        return true;
    }
    if (frame >= confirmed_frame_ + max_rollback_frames_) {
        return false;
    }

    OnlineRollbackFrameEntry& entry = ring_[frame % kOnlineMaxRollbackFrames];
    if (!entry.valid || entry.frame != frame) {
        entry = OnlineRollbackFrameEntry{};
        entry.frame = frame;
        entry.valid = true;
    }

    if (frame < speculative_frame_) {
        if ((entry.predicted_mask & bit) != 0u) {
            const bool matched = (entry.inputs[seat_idx].held == authoritative_buttons.held &&
                                  entry.inputs[seat_idx].pressed == authoritative_buttons.pressed);
            entry.predicted_mask = static_cast<std::uint8_t>(entry.predicted_mask & static_cast<std::uint8_t>(~bit));
            entry.confirmed_mask = static_cast<std::uint8_t>(entry.confirmed_mask | bit);
            if (matched) {
                ++prediction_hit_count_;
            } else {
                entry.inputs[seat_idx] = authoritative_buttons;
                if (!has_pending_rollback_ || frame < pending_rollback_frame_) {
                    has_pending_rollback_ = true;
                    pending_rollback_frame_ = frame;
                }
            }
        } else if ((entry.confirmed_mask & bit) != 0u) {
            if (entry.inputs[seat_idx].held != authoritative_buttons.held ||
                entry.inputs[seat_idx].pressed != authoritative_buttons.pressed) {
                return false;
            }
        } else {
            entry.inputs[seat_idx] = authoritative_buttons;
            entry.confirmed_mask = static_cast<std::uint8_t>(entry.confirmed_mask | bit);
        }
    } else {
        entry.inputs[seat_idx] = authoritative_buttons;
        entry.confirmed_mask = static_cast<std::uint8_t>(entry.confirmed_mask | bit);
        entry.predicted_mask = static_cast<std::uint8_t>(entry.predicted_mask & static_cast<std::uint8_t>(~bit));
    }

    if (!has_pending_rollback_) {
        advance_confirmed_cursor();
    }
    return true;
}

bool OnlineRollbackInputWindow::rollback_to_confirmed_frame(
    std::uint32_t& out_restore_frame,
    const std::uint8_t*& out_state_bytes,
    std::uint32_t& out_state_size,
    std::uint64_t& out_state_checksum64) noexcept {
    if (!initialized_ || !has_pending_rollback_) {
        return false;
    }
    const std::uint32_t restore_frame = pending_rollback_frame_;
    if (restore_frame < confirmed_frame_ || restore_frame >= speculative_frame_) {
        return false;
    }
    const OnlineRollbackFrameEntry& entry = ring_[restore_frame % kOnlineMaxRollbackFrames];
    if (!entry.valid || entry.frame != restore_frame) {
        return false;
    }

    const std::uint32_t depth = speculative_frame_ - restore_frame;
    ++mispredict_rollback_count_;
    rolled_back_frames_total_ += depth;
    if (depth > max_rollback_depth_) {
        max_rollback_depth_ = depth;
    }

    speculative_frame_ = restore_frame;
    has_pending_rollback_ = false;
    pending_rollback_frame_ = 0u;

    out_restore_frame = restore_frame;
    out_state_bytes = entry.pre_frame_snapshot.data();
    out_state_size = entry.snapshot_size;
    out_state_checksum64 = entry.pre_frame_checksum64;
    return true;
}

void OnlineNetTranscriptRecorder::reset(
    std::uint64_t session_id,
    std::uint8_t active_seat_mask,
    std::uint32_t start_frame) noexcept {
    session_id_ = session_id;
    active_seat_mask_ = static_cast<std::uint8_t>(active_seat_mask & 0x0Fu);
    start_frame_ = start_frame;
    record_count_ = 0u;
    records_.fill(OnlineTranscriptFrameRecord{});
}

bool OnlineNetTranscriptRecorder::record_frame(const OnlineTranscriptFrameRecord& rec) noexcept {
    if (record_count_ >= kOnlineTranscriptMaxRecords || (rec.active_seat_mask & 0xF0u) != 0u) {
        return false;
    }
    records_[record_count_++] = rec;
    return true;
}

const OnlineTranscriptFrameRecord* OnlineNetTranscriptRecorder::record_at(std::size_t idx) const noexcept {
    if (idx >= record_count_) {
        return nullptr;
    }
    return &records_[idx];
}

std::size_t OnlineNetTranscriptRecorder::serialized_byte_size() const noexcept {
    return 32u + static_cast<std::size_t>(record_count_) * 24u + 4u;
}

bool OnlineNetTranscriptRecorder::serialize(
    std::uint8_t* out_bytes,
    std::size_t capacity,
    std::size_t& out_size) const noexcept {
    const std::size_t total = serialized_byte_size();
    if (out_bytes == nullptr || capacity < total || record_count_ > kOnlineTranscriptMaxRecords) {
        return false;
    }

    std::memcpy(out_bytes, kOnlineTranscriptMagic.data(), kOnlineTranscriptMagic.size());
    write_u16_le(out_bytes + 8u, kOnlineTranscriptVersion);
    out_bytes[10] = active_seat_mask_;
    out_bytes[11] = 0u;
    write_u32_le(out_bytes + 12u, record_count_);
    write_u64_le(out_bytes + 16u, session_id_);
    write_u32_le(out_bytes + 24u, start_frame_);

    for (std::uint32_t i = 0u; i < record_count_; ++i) {
        std::uint8_t* dst = out_bytes + 32u + static_cast<std::size_t>(i) * 24u;
        const OnlineTranscriptFrameRecord& r = records_[i];
        write_u32_le(dst, r.frame);
        dst[4] = r.active_seat_mask;
        dst[5] = r.predicted_mask;
        dst[6] = r.rollback_triggered;
        dst[7] = r.reserved;
        for (std::size_t s = 0u; s < kOnlineMaxActiveSeats; ++s) {
            dst[8u + s * 2u] = r.inputs[s].held;
            dst[8u + s * 2u + 1u] = r.inputs[s].pressed;
        }
        write_u64_le(dst + 16u, r.state_checksum64);
    }

    const std::size_t entries_bytes = static_cast<std::size_t>(record_count_) * 24u;
    const std::uint32_t entries_crc = compute_crc32(out_bytes + 32u, entries_bytes);
    write_u32_le(out_bytes + 28u, entries_crc);

    const std::uint32_t total_crc = compute_crc32(out_bytes, 32u + entries_bytes);
    write_u32_le(out_bytes + 32u + entries_bytes, total_crc);
    out_size = total;
    return true;
}

OnlineWireStatus OnlineNetTranscriptRecorder::deserialize(
    const std::uint8_t* bytes,
    std::size_t size,
    OnlineNetTranscriptRecorder& out_recorder) noexcept {
    if (bytes == nullptr || size < 36u) {
        return OnlineWireStatus::truncated;
    }
    if (std::memcmp(bytes, kOnlineTranscriptMagic.data(), kOnlineTranscriptMagic.size()) != 0) {
        return OnlineWireStatus::bad_magic;
    }
    const std::uint16_t version = read_u16_le(bytes + 8u);
    if (version != kOnlineTranscriptVersion) {
        return OnlineWireStatus::unsupported_version;
    }
    const std::uint8_t seat_mask = bytes[10];
    if ((seat_mask & 0xF0u) != 0u) {
        return OnlineWireStatus::malformed_payload;
    }
    const std::uint32_t count = read_u32_le(bytes + 12u);
    if (count > kOnlineTranscriptMaxRecords) {
        return OnlineWireStatus::payload_too_large;
    }

    const std::size_t entries_bytes = static_cast<std::size_t>(count) * 24u;
    const std::size_t expected_total = 32u + entries_bytes + 4u;
    if (size < expected_total) {
        return OnlineWireStatus::truncated;
    }
    if (size != expected_total) {
        return OnlineWireStatus::length_mismatch;
    }

    const std::uint32_t expected_entries_crc = read_u32_le(bytes + 28u);
    if (compute_crc32(bytes + 32u, entries_bytes) != expected_entries_crc) {
        return OnlineWireStatus::crc32_mismatch;
    }
    const std::uint32_t expected_total_crc = read_u32_le(bytes + 32u + entries_bytes);
    if (compute_crc32(bytes, 32u + entries_bytes) != expected_total_crc) {
        return OnlineWireStatus::crc32_mismatch;
    }

    for (std::uint32_t i = 0u; i < count; ++i) {
        const std::uint8_t* src = bytes + 32u + static_cast<std::size_t>(i) * 24u;
        if ((src[4] & 0xF0u) != 0u || (src[5] & 0xF0u) != 0u || src[6] > 1u) {
            return OnlineWireStatus::malformed_payload;
        }
    }

    // All validation passed; commit atomically to out_recorder.
    out_recorder.reset(read_u64_le(bytes + 16u), seat_mask, read_u32_le(bytes + 24u));
    out_recorder.record_count_ = count;
    for (std::uint32_t i = 0u; i < count; ++i) {
        const std::uint8_t* src = bytes + 32u + static_cast<std::size_t>(i) * 24u;
        OnlineTranscriptFrameRecord& r = out_recorder.records_[i];
        r.frame = read_u32_le(src);
        r.active_seat_mask = src[4];
        r.predicted_mask = src[5];
        r.rollback_triggered = src[6];
        r.reserved = src[7];
        for (std::size_t s = 0u; s < kOnlineMaxActiveSeats; ++s) {
            r.inputs[s].held = src[8u + s * 2u];
            r.inputs[s].pressed = src[8u + s * 2u + 1u];
        }
        r.state_checksum64 = read_u64_le(src + 16u);
    }
    return OnlineWireStatus::ok;
}

} // namespace captain::online
