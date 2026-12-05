#include "captain/classic_agy_net_session.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace captain {
namespace {

constexpr std::array<std::uint32_t, 256> make_crc32_table() noexcept {
    std::array<std::uint32_t, 256> table{};
    for (std::size_t i = 0; i < table.size(); ++i) {
        std::uint32_t c = static_cast<std::uint32_t>(i);
        for (int bit = 0; bit < 8; ++bit) {
            if ((c & 1u) != 0u) {
                c = 0xEDB88320u ^ (c >> 1u);
            } else {
                c >>= 1u;
            }
        }
        if (i < table.size()) {
            table[i] = c;
        }
    }
    return table;
}

constexpr std::array<std::uint32_t, 256> kCrc32Table = make_crc32_table();

constexpr char kCrockfordAlphabet[33] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr std::size_t kMaxTagBytes = 64u;
constexpr std::size_t kMaxDiagnosticBytes = 512u;
constexpr std::size_t kMaxInviteCodeBytes = 64u;
constexpr std::size_t kMaxJournalFrames = 1000000u;
constexpr std::size_t kMaxSnapshotBytes = 4u * 1024u * 1024u;
constexpr std::size_t kMaxJournalBytes = kMaxSnapshotBytes + kMaxJournalFrames * 55u + 4096u;

constexpr bool is_valid_match_mode(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(ClassicMatchMode::rebirth_mod);
}

constexpr bool is_valid_difficulty(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(ClassicDifficulty::hard);
}

constexpr bool is_valid_aspect_policy(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(ClassicAspectPolicy::strict_16_9);
}

constexpr bool is_valid_team_side(std::uint8_t value) noexcept {
    return value == static_cast<std::uint8_t>(ClassicTeamSide::home) ||
           value == static_cast<std::uint8_t>(ClassicTeamSide::away) ||
           value == static_cast<std::uint8_t>(ClassicTeamSide::spectator);
}

constexpr bool is_valid_participant_role(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(ClassicParticipantRole::spectator);
}

constexpr bool is_valid_disconnect_policy(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(ClassicDisconnectPolicy::neutral_fallback);
}

constexpr bool is_valid_packet_type(std::uint8_t value) noexcept {
    return value >= static_cast<std::uint8_t>(ClassicPacketType::hello_request) &&
           value <= static_cast<std::uint8_t>(ClassicPacketType::pong);
}

constexpr bool is_valid_reject_reason(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(ClassicRejectReason::invalid_session_config);
}

constexpr bool is_valid_button_sample(ClientButtonSample buttons) noexcept {
    return (buttons.pressed & static_cast<std::uint8_t>(~buttons.held)) == 0u;
}

constexpr bool is_spectator_slot(const ClassicParticipantSlot& slot) noexcept {
    return slot.side == ClassicTeamSide::spectator || slot.role == ClassicParticipantRole::spectator;
}

bool participant_slot_valid(const ClassicParticipantSlot& slot) noexcept {
    const bool spectator_side = slot.side == ClassicTeamSide::spectator;
    const bool spectator_role = slot.role == ClassicParticipantRole::spectator;
    return slot.participant_id != 0u && !slot.participant_tag.empty() &&
           slot.participant_tag.size() <= kMaxTagBytes &&
           is_valid_team_side(static_cast<std::uint8_t>(slot.side)) &&
           is_valid_participant_role(static_cast<std::uint8_t>(slot.role)) &&
           spectator_side == spectator_role &&
           (spectator_side ? slot.assigned_slot_mask == 0u :
               slot.assigned_slot_mask != 0u && (slot.assigned_slot_mask & 0xF800u) == 0u);
}

bool participant_conflicts(const ClassicParticipantSlot& a, const ClassicParticipantSlot& b) noexcept {
    return a.participant_id == b.participant_id || a.participant_tag == b.participant_tag ||
           (a.side == b.side && a.role == ClassicParticipantRole::captain && b.role == a.role);
}

bool roster_fits_config(const std::vector<ClassicParticipantSlot>& roster, const ClassicSessionConfig& cfg) noexcept {
    std::size_t home = 0u, away = 0u, spectators = 0u;
    if (roster.size() > kClassicNetMaxParticipants) { return false; }
    for (std::size_t i = 0; i < roster.size(); ++i) {
        const auto& p = roster[i];
        if (!participant_slot_valid(p)) { return false; }
        for (std::size_t j = 0; j < i; ++j) {
            if (participant_conflicts(p, roster[j])) { return false; }
        }
        if (p.side == ClassicTeamSide::home) { ++home; }
        else if (p.side == ClassicTeamSide::away) { ++away; }
        else { ++spectators; }
    }
    return home <= cfg.max_players_per_team && away <= cfg.max_players_per_team && spectators <= cfg.max_spectators;
}

bool same_session_config(const ClassicSessionConfig& a, const ClassicSessionConfig& b) noexcept {
    return a.protocol_version == b.protocol_version && a.engine_build_id == b.engine_build_id &&
           a.mode == b.mode && a.difficulty == b.difficulty && a.ruleset_crc32 == b.ruleset_crc32 &&
           a.mod_pack_crc32 == b.mod_pack_crc32 && a.rng_seed == b.rng_seed &&
           a.aspect_policy == b.aspect_policy && a.input_delay_frames == b.input_delay_frames &&
           a.prefill_initial_delay_inputs == b.prefill_initial_delay_inputs &&
           a.rollback_enabled == b.rollback_enabled && a.max_rollback_frames == b.max_rollback_frames &&
           a.hash_interval_frames == b.hash_interval_frames && a.max_players_per_team == b.max_players_per_team &&
           a.max_spectators == b.max_spectators && a.disconnect_policy == b.disconnect_policy &&
           a.captain_controls_team_menus == b.captain_controls_team_menus;
}

class ByteWriter {
public:
    void reserve(std::size_t n) { data_.reserve(n); }

    void write_u8(std::uint8_t v) { data_.push_back(v); }

    void write_u16(std::uint16_t v) {
        data_.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        data_.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    }

    void write_u32(std::uint32_t v) {
        data_.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        data_.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
        data_.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
        data_.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    }

    void write_u64(std::uint64_t v) {
        for (unsigned shift = 0; shift < 64u; shift += 8u) {
            data_.push_back(static_cast<std::uint8_t>((v >> shift) & 0xFFu));
        }
    }

    void write_bool(bool v) { write_u8(v ? 1u : 0u); }

    void write_raw(const std::uint8_t* ptr, std::size_t len) {
        if (len > 0u && ptr != nullptr) {
            data_.insert(data_.end(), ptr, ptr + len);
        }
    }

    void write_string(std::string_view s) {
        const std::size_t clamped = std::min<std::size_t>(s.size(), 65535u);
        write_u16(static_cast<std::uint16_t>(clamped));
        for (std::size_t i = 0; i < clamped; ++i) {
            data_.push_back(static_cast<std::uint8_t>(s[i]));
        }
    }

    void write_bytes(const std::vector<std::uint8_t>& bytes) {
        write_u32(static_cast<std::uint32_t>(bytes.size()));
        write_raw(bytes.data(), bytes.size());
    }

    const std::vector<std::uint8_t>& bytes() const noexcept { return data_; }
    std::vector<std::uint8_t> take() noexcept { return std::move(data_); }

private:
    std::vector<std::uint8_t> data_{};
};

class ByteReader {
public:
    ByteReader(const std::uint8_t* data, std::size_t size) noexcept
        : data_(data), size_(size) {}

    explicit ByteReader(const std::vector<std::uint8_t>& bytes) noexcept
        : data_(bytes.data()), size_(bytes.size()) {}

    std::size_t remaining() const noexcept { return size_ - pos_; }
    bool eof() const noexcept { return pos_ == size_; }

    bool read_u8(std::uint8_t& out) noexcept {
        if (remaining() < 1u) {
            return false;
        }
        out = data_[pos_++];
        return true;
    }

    bool read_u16(std::uint16_t& out) noexcept {
        if (remaining() < 2u) {
            return false;
        }
        out = static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(data_[pos_]) |
            static_cast<std::uint16_t>(static_cast<std::uint16_t>(data_[pos_ + 1u]) << 8u));
        pos_ += 2u;
        return true;
    }

    bool read_u32(std::uint32_t& out) noexcept {
        if (remaining() < 4u) {
            return false;
        }
        out = static_cast<std::uint32_t>(data_[pos_]) |
              (static_cast<std::uint32_t>(data_[pos_ + 1u]) << 8u) |
              (static_cast<std::uint32_t>(data_[pos_ + 2u]) << 16u) |
              (static_cast<std::uint32_t>(data_[pos_ + 3u]) << 24u);
        pos_ += 4u;
        return true;
    }

    bool read_u64(std::uint64_t& out) noexcept {
        if (remaining() < 8u) {
            return false;
        }
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < 8u; ++i) {
            v |= (static_cast<std::uint64_t>(data_[pos_ + i]) << (i * 8u));
        }
        pos_ += 8u;
        out = v;
        return true;
    }

    bool read_bool(bool& out) noexcept {
        std::uint8_t raw = 0;
        if (!read_u8(raw) || raw > 1u) {
            return false;
        }
        out = (raw != 0u);
        return true;
    }

    bool read_string(std::string& out, std::size_t max_len) {
        std::uint16_t len = 0;
        if (!read_u16(len) || len > max_len || remaining() < len) {
            return false;
        }
        out.assign(reinterpret_cast<const char*>(data_ + pos_), len);
        pos_ += len;
        return true;
    }

    bool read_bytes(std::vector<std::uint8_t>& out, std::size_t max_len) {
        std::uint32_t len = 0;
        if (!read_u32(len) || len > max_len || remaining() < len) {
            return false;
        }
        out.assign(data_ + pos_, data_ + pos_ + len);
        pos_ += len;
        return true;
    }

private:
    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t pos_ = 0;
};

void write_session_config(ByteWriter& w, const ClassicSessionConfig& cfg) {
    w.write_u16(cfg.protocol_version);
    w.write_string(cfg.engine_build_id);
    w.write_u8(static_cast<std::uint8_t>(cfg.mode));
    w.write_u8(static_cast<std::uint8_t>(cfg.difficulty));
    w.write_u32(cfg.ruleset_crc32);
    w.write_u32(cfg.mod_pack_crc32);
    w.write_u32(cfg.rng_seed);
    w.write_u8(static_cast<std::uint8_t>(cfg.aspect_policy));
    w.write_u8(cfg.input_delay_frames);
    w.write_bool(cfg.prefill_initial_delay_inputs);
    w.write_bool(cfg.rollback_enabled);
    w.write_u8(cfg.max_rollback_frames);
    w.write_u16(cfg.hash_interval_frames);
    w.write_u8(cfg.max_players_per_team);
    w.write_u8(cfg.max_spectators);
    w.write_u8(static_cast<std::uint8_t>(cfg.disconnect_policy));
    w.write_bool(cfg.captain_controls_team_menus);
}

bool read_session_config(ByteReader& r, ClassicSessionConfig& out) {
    ClassicSessionConfig cfg{};
    std::uint8_t mode_raw = 0;
    std::uint8_t diff_raw = 0;
    std::uint8_t aspect_raw = 0;
    std::uint8_t disconnect_raw = 0;

    if (!r.read_u16(cfg.protocol_version) ||
        !r.read_string(cfg.engine_build_id, kMaxTagBytes) ||
        !r.read_u8(mode_raw) || !is_valid_match_mode(mode_raw) ||
        !r.read_u8(diff_raw) || !is_valid_difficulty(diff_raw) ||
        !r.read_u32(cfg.ruleset_crc32) ||
        !r.read_u32(cfg.mod_pack_crc32) ||
        !r.read_u32(cfg.rng_seed) ||
        !r.read_u8(aspect_raw) || !is_valid_aspect_policy(aspect_raw) ||
        !r.read_u8(cfg.input_delay_frames) ||
        !r.read_bool(cfg.prefill_initial_delay_inputs) ||
        !r.read_bool(cfg.rollback_enabled) ||
        !r.read_u8(cfg.max_rollback_frames) ||
        !r.read_u16(cfg.hash_interval_frames) ||
        !r.read_u8(cfg.max_players_per_team) ||
        !r.read_u8(cfg.max_spectators) ||
        !r.read_u8(disconnect_raw) || !is_valid_disconnect_policy(disconnect_raw) ||
        !r.read_bool(cfg.captain_controls_team_menus)) {
        return false;
    }

    cfg.mode = static_cast<ClassicMatchMode>(mode_raw);
    cfg.difficulty = static_cast<ClassicDifficulty>(diff_raw);
    cfg.aspect_policy = static_cast<ClassicAspectPolicy>(aspect_raw);
    cfg.disconnect_policy = static_cast<ClassicDisconnectPolicy>(disconnect_raw);
    if (validate_session_config(cfg) != ClassicRejectReason::none) { return false; }
    out = std::move(cfg);
    return true;
}

void write_participant_slot(ByteWriter& w, const ClassicParticipantSlot& slot) {
    w.write_u8(slot.participant_id);
    w.write_string(slot.participant_tag);
    w.write_u8(static_cast<std::uint8_t>(slot.side));
    w.write_u8(static_cast<std::uint8_t>(slot.role));
    w.write_u16(slot.assigned_slot_mask);
    w.write_bool(slot.connected);
    w.write_bool(slot.ready);
    w.write_u32(slot.disconnected_at_frame);
}

bool read_participant_slot(ByteReader& r, ClassicParticipantSlot& out) {
    ClassicParticipantSlot slot{};
    std::uint8_t side_raw = 0;
    std::uint8_t role_raw = 0;

    if (!r.read_u8(slot.participant_id) ||
        !r.read_string(slot.participant_tag, kMaxTagBytes) ||
        !r.read_u8(side_raw) || !is_valid_team_side(side_raw) ||
        !r.read_u8(role_raw) || !is_valid_participant_role(role_raw) ||
        !r.read_u16(slot.assigned_slot_mask) ||
        !r.read_bool(slot.connected) ||
        !r.read_bool(slot.ready) ||
        !r.read_u32(slot.disconnected_at_frame)) {
        return false;
    }

    slot.side = static_cast<ClassicTeamSide>(side_raw);
    slot.role = static_cast<ClassicParticipantRole>(role_raw);
    if (!participant_slot_valid(slot)) { return false; }
    out = std::move(slot);
    return true;
}

void write_participants(ByteWriter& w, const std::vector<ClassicParticipantSlot>& list) {
    const std::size_t count = std::min<std::size_t>(list.size(), kClassicNetMaxParticipants);
    w.write_u8(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        write_participant_slot(w, list[i]);
    }
}

bool read_participants(ByteReader& r, std::vector<ClassicParticipantSlot>& out) {
    std::uint8_t count = 0;
    if (!r.read_u8(count) || count > kClassicNetMaxParticipants) {
        return false;
    }
    std::vector<ClassicParticipantSlot> list;
    list.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        ClassicParticipantSlot slot{};
        if (!read_participant_slot(r, slot)) {
            return false;
        }
        if (std::any_of(list.begin(), list.end(), [&](const ClassicParticipantSlot& p) {
                return participant_conflicts(p, slot);
            })) { return false; }
        list.push_back(std::move(slot));
    }
    out = std::move(list);
    return true;
}

std::uint16_t compute_invite_check10(std::uint32_t token30) noexcept {
    const std::array<std::uint8_t, 11> buf{
        static_cast<std::uint8_t>('C'),
        static_cast<std::uint8_t>('M'),
        static_cast<std::uint8_t>('J'),
        static_cast<std::uint8_t>('-'),
        static_cast<std::uint8_t>('I'),
        static_cast<std::uint8_t>('N'),
        static_cast<std::uint8_t>('V'),
        static_cast<std::uint8_t>(token30 & 0xFFu),
        static_cast<std::uint8_t>((token30 >> 8u) & 0xFFu),
        static_cast<std::uint8_t>((token30 >> 16u) & 0xFFu),
        static_cast<std::uint8_t>((token30 >> 24u) & 0xFFu),
    };
    return static_cast<std::uint16_t>(classic_net_crc32(buf.data(), buf.size()) & 0x03FFu);
}

std::string format_invite_code(std::uint32_t token30, std::uint16_t check10) {
    const std::uint64_t packed =
        (static_cast<std::uint64_t>(token30 & 0x3FFFFFFFu) << 10u) |
        static_cast<std::uint64_t>(check10 & 0x03FFu);

    std::string out = "CMJ-XXXX-XXXX";
    for (int i = 0; i < 8; ++i) {
        const unsigned shift = static_cast<unsigned>((7 - i) * 5);
        const std::size_t idx = static_cast<std::size_t>((packed >> shift) & 0x1Fu);
        const std::size_t pos = (i < 4) ? static_cast<std::size_t>(4 + i) : static_cast<std::size_t>(5 + i);
        out[pos] = kCrockfordAlphabet[idx];
    }
    return out;
}

int decode_crockford_symbol(char c, bool allow_aliases) noexcept {
    if (allow_aliases) {
        if (c == 'O') {
            c = '0';
        } else if (c == 'I' || c == 'L') {
            c = '1';
        }
    }
    if (c == 'I' || c == 'L' || c == 'O' || c == 'U') {
        return -1;
    }
    for (int i = 0; i < 32; ++i) {
        if (kCrockfordAlphabet[i] == c) {
            return i;
        }
    }
    return -1;
}

ClassicWirePacket make_reject_packet(
    std::uint64_t session_id,
    ClassicRejectReason reason,
    std::string diagnostic) {
    ClassicWirePacket packet{};
    packet.protocol_version = kClassicNetProtocolVersion;
    packet.type = ClassicPacketType::hello_reject;
    packet.session_id = session_id;
    packet.packet_seq = 1u;
    packet.payload = encode_hello_reject_payload(ClassicHelloRejectPayload{reason, std::move(diagnostic)});
    return packet;
}

bool tickets_compatible(const ClassicMatchmakingTicket& a, const ClassicMatchmakingTicket& b) noexcept {
    return same_session_config(a.config, b.config) &&
           a.desired_players_per_team == b.desired_players_per_team;
}

ClientButtonSample lookup_sample(
    const std::vector<ClassicParticipantFrameInput>& samples,
    std::uint8_t participant_id) noexcept {
    for (const auto& entry : samples) {
        if (entry.participant_id == participant_id) {
            return entry.buttons;
        }
    }
    return ClientButtonSample{};
}

const ClassicParticipantSlot* find_connected_captain(
    const std::vector<ClassicParticipantSlot>& participants,
    ClassicTeamSide side) noexcept {
    for (const auto& p : participants) {
        if (p.connected && !is_spectator_slot(p) && p.side == side && p.role == ClassicParticipantRole::captain) {
            return &p;
        }
    }
    return nullptr;
}

} // namespace

std::uint32_t classic_net_crc32(const std::uint8_t* data, std::size_t size) noexcept {
    if (data == nullptr || size == 0u) {
        return 0u;
    }
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc = kCrc32Table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8u);
    }
    return crc ^ 0xFFFFFFFFu;
}

std::uint32_t classic_net_crc32(const std::vector<std::uint8_t>& bytes) noexcept {
    return classic_net_crc32(bytes.data(), bytes.size());
}

std::uint32_t classic_net_crc32(std::string_view text) noexcept {
    return classic_net_crc32(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
}

std::uint32_t compute_classic_ruleset_crc32(const ClassicRulesetSpec& spec) {
    if (spec.custom_rules_tag.size() > std::numeric_limits<std::uint16_t>::max()) {
        throw std::length_error("ruleset tag exceeds the 16-bit string length");
    }
    ByteWriter w;
    w.reserve(64u + spec.custom_rules_tag.size());
    constexpr std::array<std::uint8_t, 9> kPrefix{
        'C', 'M', 'J', 'R', 'U', 'L', 'E', 'S', 1u
    };
    w.write_raw(kPrefix.data(), kPrefix.size());
    w.write_u8(static_cast<std::uint8_t>(spec.mode));
    w.write_u8(static_cast<std::uint8_t>(spec.difficulty));
    w.write_u8(spec.stage_id);
    w.write_u8(spec.opponent_team);
    w.write_u16(spec.half_clock_ticks);
    w.write_u16(spec.extra_time_clock_ticks);
    w.write_u8(spec.tiebreaker_rule);
    w.write_bool(spec.special_moves_enabled);
    w.write_u16(spec.stamina_multiplier_bps);
    w.write_u16(spec.ai_aggression_bps);
    w.write_string(spec.custom_rules_tag);
    return classic_net_crc32(w.bytes());
}

std::string generate_classic_invite_code(std::uint32_t token, std::uint16_t salt) {
    std::uint32_t mixed = token;
    if (salt != 0u) {
        mixed ^= static_cast<std::uint32_t>(salt) * 0x9E3779B1u;
    }
    const std::uint32_t token30 = mixed & 0x3FFFFFFFu;
    const std::uint16_t check10 = compute_invite_check10(token30);
    return format_invite_code(token30, check10);
}

ClassicInviteCodeResult validate_classic_invite_code(
    std::string_view code,
    bool allow_crockford_aliases) {
    ClassicInviteCodeResult result{};
    if (code.empty() || code.size() > kMaxInviteCodeBytes) {
        return result;
    }

    std::string cleaned;
    cleaned.reserve(code.size());
    for (const char raw : code) {
        const unsigned char uch = static_cast<unsigned char>(raw);
        if (raw == '-' || std::isspace(uch) != 0) {
            continue;
        }
        if (std::isalnum(uch) == 0) {
            return result;
        }
        cleaned.push_back(static_cast<char>(std::toupper(uch)));
    }

    if (cleaned.size() == 11u && cleaned.compare(0u, 3u, "CMJ") == 0) {
        cleaned.erase(0u, 3u);
    } else if (cleaned.size() != 8u) {
        return result;
    }

    std::uint64_t packed = 0u;
    for (const char ch : cleaned) {
        const int val = decode_crockford_symbol(ch, allow_crockford_aliases);
        if (val < 0) {
            return result;
        }
        packed = (packed << 5u) | static_cast<std::uint64_t>(val);
    }

    const std::uint32_t token30 = static_cast<std::uint32_t>((packed >> 10u) & 0x3FFFFFFFu);
    const std::uint16_t check10 = static_cast<std::uint16_t>(packed & 0x03FFu);
    if (check10 != compute_invite_check10(token30)) {
        return result;
    }

    result.valid = true;
    result.token = token30;
    result.canonical_code = format_invite_code(token30, check10);
    result.reject_reason = ClassicRejectReason::none;
    return result;
}

ClassicRejectReason validate_session_config(const ClassicSessionConfig& config) noexcept {
    if (config.protocol_version != kClassicNetProtocolVersion) {
        return ClassicRejectReason::protocol_version_mismatch;
    }
    if (config.engine_build_id.empty() || config.engine_build_id.size() > kMaxTagBytes) {
        return ClassicRejectReason::invalid_session_config;
    }
    if (!is_valid_match_mode(static_cast<std::uint8_t>(config.mode)) ||
        !is_valid_difficulty(static_cast<std::uint8_t>(config.difficulty)) ||
        !is_valid_aspect_policy(static_cast<std::uint8_t>(config.aspect_policy)) ||
        !is_valid_disconnect_policy(static_cast<std::uint8_t>(config.disconnect_policy))) {
        return ClassicRejectReason::invalid_session_config;
    }
    if (config.input_delay_frames > kClassicNetMaxInputDelayFrames) {
        return ClassicRejectReason::invalid_input_delay;
    }
    if (config.max_rollback_frames > kClassicNetMaxRollbackFrames) {
        return ClassicRejectReason::invalid_session_config;
    }
    if (config.max_players_per_team == 0u || config.max_players_per_team > 11u) {
        return ClassicRejectReason::invalid_session_config;
    }
    const std::size_t max_total =
        static_cast<std::size_t>(config.max_players_per_team) * 2u +
        static_cast<std::size_t>(config.max_spectators);
    if (max_total > kClassicNetMaxParticipants) {
        return ClassicRejectReason::invalid_session_config;
    }
    return ClassicRejectReason::none;
}

ClassicRejectReason check_handshake_compatibility(
    const ClassicSessionConfig& host,
    const ClassicHandshakeRequest& request) noexcept {
    if (validate_session_config(host) != ClassicRejectReason::none) {
        return ClassicRejectReason::invalid_session_config;
    }
    if (request.protocol_version != host.protocol_version) {
        return ClassicRejectReason::protocol_version_mismatch;
    }
    if (request.engine_build_id != host.engine_build_id) {
        return ClassicRejectReason::engine_build_mismatch;
    }
    if (request.mode != host.mode || request.difficulty != host.difficulty) {
        return ClassicRejectReason::mode_or_difficulty_mismatch;
    }
    if (request.ruleset_crc32 != host.ruleset_crc32) {
        return ClassicRejectReason::ruleset_mismatch;
    }
    if (request.mod_pack_crc32 != host.mod_pack_crc32) {
        return ClassicRejectReason::mod_pack_mismatch;
    }
    if (request.expected_rng_seed.has_value() && *request.expected_rng_seed != host.rng_seed) {
        return ClassicRejectReason::rng_seed_mismatch;
    }
    if (request.aspect_policy != host.aspect_policy) {
        return ClassicRejectReason::aspect_policy_mismatch;
    }
    if (request.input_delay_frames > kClassicNetMaxInputDelayFrames) {
        return ClassicRejectReason::invalid_input_delay;
    }
    if (request.input_delay_frames != host.input_delay_frames) {
        return ClassicRejectReason::input_delay_mismatch;
    }
    if (request.participant_tag.empty() || request.participant_tag.size() > kMaxTagBytes) {
        return ClassicRejectReason::malformed_request;
    }
    if (!is_valid_team_side(static_cast<std::uint8_t>(request.requested_side)) ||
        !is_valid_participant_role(static_cast<std::uint8_t>(request.requested_role))) {
        return ClassicRejectReason::malformed_request;
    }
    const bool side_is_spec = (request.requested_side == ClassicTeamSide::spectator);
    const bool role_is_spec = (request.requested_role == ClassicParticipantRole::spectator);
    if (side_is_spec != role_is_spec) {
        return ClassicRejectReason::role_not_permitted;
    }
    if (!side_is_spec && (request.requested_slot_mask & 0x07FFu) == 0u) {
        return ClassicRejectReason::malformed_request;
    }
    return ClassicRejectReason::none;
}

const char* classic_reject_reason_name(ClassicRejectReason reason) noexcept {
    switch (reason) {
        case ClassicRejectReason::none: return "none";
        case ClassicRejectReason::protocol_version_mismatch: return "protocol_version_mismatch";
        case ClassicRejectReason::engine_build_mismatch: return "engine_build_mismatch";
        case ClassicRejectReason::ruleset_mismatch: return "ruleset_mismatch";
        case ClassicRejectReason::mod_pack_mismatch: return "mod_pack_mismatch";
        case ClassicRejectReason::mode_or_difficulty_mismatch: return "mode_or_difficulty_mismatch";
        case ClassicRejectReason::rng_seed_mismatch: return "rng_seed_mismatch";
        case ClassicRejectReason::aspect_policy_mismatch: return "aspect_policy_mismatch";
        case ClassicRejectReason::invalid_input_delay: return "invalid_input_delay";
        case ClassicRejectReason::input_delay_mismatch: return "input_delay_mismatch";
        case ClassicRejectReason::invalid_invite_code: return "invalid_invite_code";
        case ClassicRejectReason::lobby_not_found: return "lobby_not_found";
        case ClassicRejectReason::lobby_full: return "lobby_full";
        case ClassicRejectReason::spectators_full: return "spectators_full";
        case ClassicRejectReason::match_already_started: return "match_already_started";
        case ClassicRejectReason::role_not_permitted: return "role_not_permitted";
        case ClassicRejectReason::duplicate_participant: return "duplicate_participant";
        case ClassicRejectReason::malformed_request: return "malformed_request";
        case ClassicRejectReason::invalid_session_config: return "invalid_session_config";
    }
    return "unknown";
}

const char* classic_wire_status_name(ClassicWireStatus status) noexcept {
    switch (status) {
        case ClassicWireStatus::ok: return "ok";
        case ClassicWireStatus::incomplete: return "incomplete";
        case ClassicWireStatus::bad_magic: return "bad_magic";
        case ClassicWireStatus::unsupported_version: return "unsupported_version";
        case ClassicWireStatus::unknown_packet_type: return "unknown_packet_type";
        case ClassicWireStatus::payload_too_large: return "payload_too_large";
        case ClassicWireStatus::truncated: return "truncated";
        case ClassicWireStatus::crc_mismatch: return "crc_mismatch";
        case ClassicWireStatus::malformed_payload: return "malformed_payload";
    }
    return "unknown";
}

std::vector<std::uint8_t> encode_classic_wire_packet(const ClassicWirePacket& packet) {
    ByteWriter w;
    w.reserve(kClassicNetHeaderSize + packet.payload.size() + kClassicNetTrailerSize);
    for (const char c : kClassicNetMagic) {
        w.write_u8(static_cast<std::uint8_t>(c));
    }
    w.write_u16(packet.protocol_version);
    w.write_u8(static_cast<std::uint8_t>(packet.type));
    w.write_u8(packet.flags);
    w.write_u64(packet.session_id);
    w.write_u32(packet.packet_seq);
    w.write_u32(static_cast<std::uint32_t>(packet.payload.size()));
    w.write_raw(packet.payload.data(), packet.payload.size());
    const std::uint32_t crc = classic_net_crc32(w.bytes());
    w.write_u32(crc);
    return w.take();
}

ClassicWireDecodeResult decode_classic_wire_packet(const std::uint8_t* data, std::size_t size) noexcept {
    ClassicWireDecodeResult result{};
    try {
        if (data == nullptr && size > 0u) {
            result.status = ClassicWireStatus::malformed_payload;
            result.diagnostic = "null wire buffer";
            return result;
        }
        if (size >= 4u) {
            for (std::size_t i = 0; i < 4u; ++i) {
                if (data[i] != static_cast<std::uint8_t>(kClassicNetMagic[i])) {
                    result.status = ClassicWireStatus::bad_magic;
                    result.diagnostic = "wire magic mismatch";
                    return result;
                }
            }
        }
        if (size < kClassicNetHeaderSize) {
            result.status = ClassicWireStatus::incomplete;
            result.diagnostic = "incomplete wire header";
            return result;
        }

        ByteReader r(data + 4u, size - 4u);
        std::uint16_t version = 0;
        std::uint8_t type_raw = 0;
        std::uint8_t flags = 0;
        std::uint64_t session_id = 0;
        std::uint32_t packet_seq = 0;
        std::uint32_t payload_size = 0;

        if (!r.read_u16(version) ||
            !r.read_u8(type_raw) ||
            !r.read_u8(flags) ||
            !r.read_u64(session_id) ||
            !r.read_u32(packet_seq) ||
            !r.read_u32(payload_size)) {
            result.status = ClassicWireStatus::incomplete;
            result.diagnostic = "incomplete header fields";
            return result;
        }

        if (version != kClassicNetProtocolVersion) {
            result.status = ClassicWireStatus::unsupported_version;
            result.diagnostic = "unsupported protocol version";
            return result;
        }
        if (!is_valid_packet_type(type_raw)) {
            result.status = ClassicWireStatus::unknown_packet_type;
            result.diagnostic = "unknown packet type";
            return result;
        }
        if (payload_size > kClassicNetMaxPayloadBytes) {
            result.status = ClassicWireStatus::payload_too_large;
            result.diagnostic = "payload exceeds kClassicNetMaxPayloadBytes";
            return result;
        }

        const std::size_t total_size =
            kClassicNetHeaderSize + static_cast<std::size_t>(payload_size) + kClassicNetTrailerSize;
        if (size < total_size) {
            result.status = ClassicWireStatus::incomplete;
            result.diagnostic = "incomplete wire frame";
            return result;
        }

        const std::size_t body_len = kClassicNetHeaderSize + static_cast<std::size_t>(payload_size);
        const std::uint32_t expected_crc = classic_net_crc32(data, body_len);
        ByteReader crc_reader(data + body_len, kClassicNetTrailerSize);
        std::uint32_t wire_crc = 0;
        if (!crc_reader.read_u32(wire_crc) || wire_crc != expected_crc) {
            result.status = ClassicWireStatus::crc_mismatch;
            result.diagnostic = "wire crc32 mismatch";
            return result;
        }

        result.packet.protocol_version = version;
        result.packet.type = static_cast<ClassicPacketType>(type_raw);
        result.packet.flags = flags;
        result.packet.session_id = session_id;
        result.packet.packet_seq = packet_seq;
        result.packet.payload.assign(data + kClassicNetHeaderSize, data + body_len);
        result.bytes_consumed = total_size;
        result.status = ClassicWireStatus::ok;
        return result;
    } catch (...) {
        result.status = ClassicWireStatus::malformed_payload;
        result.diagnostic = "allocation failure during decode";
        return result;
    }
}

ClassicWireDecodeResult decode_classic_wire_packet(const std::vector<std::uint8_t>& bytes) noexcept {
    return decode_classic_wire_packet(bytes.data(), bytes.size());
}

ClassicWireDecodeResult extract_classic_wire_packet(std::vector<std::uint8_t>& rx_buffer) noexcept {
    ClassicWireDecodeResult result = decode_classic_wire_packet(rx_buffer);
    if (result.status == ClassicWireStatus::ok && result.bytes_consumed > 0u) {
        rx_buffer.erase(
            rx_buffer.begin(),
            rx_buffer.begin() + static_cast<std::ptrdiff_t>(result.bytes_consumed));
    }
    return result;
}

std::vector<std::uint8_t> encode_hello_request_payload(const ClassicHandshakeRequest& payload) {
    ByteWriter w;
    w.write_u16(payload.protocol_version);
    w.write_string(payload.engine_build_id);
    w.write_u8(static_cast<std::uint8_t>(payload.mode));
    w.write_u8(static_cast<std::uint8_t>(payload.difficulty));
    w.write_u32(payload.ruleset_crc32);
    w.write_u32(payload.mod_pack_crc32);
    w.write_bool(payload.expected_rng_seed.has_value());
    if (payload.expected_rng_seed.has_value()) {
        w.write_u32(*payload.expected_rng_seed);
    }
    w.write_u8(static_cast<std::uint8_t>(payload.aspect_policy));
    w.write_u8(payload.input_delay_frames);
    w.write_string(payload.invite_code);
    w.write_string(payload.participant_tag);
    w.write_u8(static_cast<std::uint8_t>(payload.requested_side));
    w.write_u8(static_cast<std::uint8_t>(payload.requested_role));
    w.write_u16(payload.requested_slot_mask);
    return w.take();
}

bool decode_hello_request_payload(const std::vector<std::uint8_t>& bytes, ClassicHandshakeRequest& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicHandshakeRequest tmp{};
        std::uint8_t mode_raw = 0;
        std::uint8_t diff_raw = 0;
        bool has_seed = false;
        std::uint8_t aspect_raw = 0;
        std::uint8_t side_raw = 0;
        std::uint8_t role_raw = 0;

        if (!r.read_u16(tmp.protocol_version) ||
            !r.read_string(tmp.engine_build_id, kMaxTagBytes) ||
            !r.read_u8(mode_raw) || !is_valid_match_mode(mode_raw) ||
            !r.read_u8(diff_raw) || !is_valid_difficulty(diff_raw) ||
            !r.read_u32(tmp.ruleset_crc32) ||
            !r.read_u32(tmp.mod_pack_crc32) ||
            !r.read_bool(has_seed)) {
            return false;
        }
        if (has_seed) {
            std::uint32_t seed = 0;
            if (!r.read_u32(seed)) {
                return false;
            }
            tmp.expected_rng_seed = seed;
        }
        if (!r.read_u8(aspect_raw) || !is_valid_aspect_policy(aspect_raw) ||
            !r.read_u8(tmp.input_delay_frames) ||
            !r.read_string(tmp.invite_code, kMaxInviteCodeBytes) ||
            !r.read_string(tmp.participant_tag, kMaxTagBytes) ||
            !r.read_u8(side_raw) || !is_valid_team_side(side_raw) ||
            !r.read_u8(role_raw) || !is_valid_participant_role(role_raw) ||
            !r.read_u16(tmp.requested_slot_mask) ||
            !r.eof()) {
            return false;
        }

        tmp.mode = static_cast<ClassicMatchMode>(mode_raw);
        tmp.difficulty = static_cast<ClassicDifficulty>(diff_raw);
        tmp.aspect_policy = static_cast<ClassicAspectPolicy>(aspect_raw);
        tmp.requested_side = static_cast<ClassicTeamSide>(side_raw);
        tmp.requested_role = static_cast<ClassicParticipantRole>(role_raw);
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_hello_accept_payload(const ClassicHelloAcceptPayload& payload) {
    ByteWriter w;
    w.write_u64(payload.session_id);
    w.write_u8(payload.assigned_participant_id);
    w.write_u8(static_cast<std::uint8_t>(payload.assigned_side));
    w.write_u8(static_cast<std::uint8_t>(payload.assigned_role));
    w.write_u16(payload.assigned_slot_mask);
    write_session_config(w, payload.confirmed_config);
    write_participants(w, payload.participants);
    return w.take();
}

bool decode_hello_accept_payload(const std::vector<std::uint8_t>& bytes, ClassicHelloAcceptPayload& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicHelloAcceptPayload tmp{};
        std::uint8_t side_raw = 0;
        std::uint8_t role_raw = 0;

        if (!r.read_u64(tmp.session_id) ||
            !r.read_u8(tmp.assigned_participant_id) ||
            !r.read_u8(side_raw) || !is_valid_team_side(side_raw) ||
            !r.read_u8(role_raw) || !is_valid_participant_role(role_raw) ||
            !r.read_u16(tmp.assigned_slot_mask) ||
            !read_session_config(r, tmp.confirmed_config) ||
            !read_participants(r, tmp.participants) ||
            !r.eof()) {
            return false;
        }

        tmp.assigned_side = static_cast<ClassicTeamSide>(side_raw);
        tmp.assigned_role = static_cast<ClassicParticipantRole>(role_raw);
        if (!roster_fits_config(tmp.participants, tmp.confirmed_config) ||
            std::none_of(tmp.participants.begin(), tmp.participants.end(), [&](const ClassicParticipantSlot& p) {
                return p.participant_id == tmp.assigned_participant_id && p.side == tmp.assigned_side &&
                       p.role == tmp.assigned_role && p.assigned_slot_mask == tmp.assigned_slot_mask;
            })) { return false; }
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_hello_reject_payload(const ClassicHelloRejectPayload& payload) {
    ByteWriter w;
    w.write_u8(static_cast<std::uint8_t>(payload.reason));
    w.write_string(payload.diagnostic);
    return w.take();
}

bool decode_hello_reject_payload(const std::vector<std::uint8_t>& bytes, ClassicHelloRejectPayload& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicHelloRejectPayload tmp{};
        std::uint8_t reason_raw = 0;
        if (!r.read_u8(reason_raw) || !is_valid_reject_reason(reason_raw) ||
            !r.read_string(tmp.diagnostic, kMaxDiagnosticBytes) ||
            !r.eof()) {
            return false;
        }
        tmp.reason = static_cast<ClassicRejectReason>(reason_raw);
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_lobby_state_payload(const ClassicLobbyStatePayload& payload) {
    ByteWriter w;
    w.write_bool(payload.started);
    w.write_string(payload.invite_code);
    write_participants(w, payload.participants);
    return w.take();
}

bool decode_lobby_state_payload(const std::vector<std::uint8_t>& bytes, ClassicLobbyStatePayload& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicLobbyStatePayload tmp{};
        if (!r.read_bool(tmp.started) ||
            !r.read_string(tmp.invite_code, kMaxInviteCodeBytes) ||
            !read_participants(r, tmp.participants) ||
            !r.eof()) {
            return false;
        }
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_ready_toggle_payload(const ClassicReadyTogglePayload& payload) {
    ByteWriter w;
    w.write_u8(payload.participant_id);
    w.write_bool(payload.ready);
    return w.take();
}

bool decode_ready_toggle_payload(const std::vector<std::uint8_t>& bytes, ClassicReadyTogglePayload& out) noexcept {
    ByteReader r(bytes);
    ClassicReadyTogglePayload tmp{};
    if (!r.read_u8(tmp.participant_id) || !r.read_bool(tmp.ready) || !r.eof()) {
        return false;
    }
    out = tmp;
    return true;
}

std::vector<std::uint8_t> encode_match_start_payload(const ClassicMatchStartPayload& payload) {
    ByteWriter w;
    w.write_u32(payload.rng_seed);
    w.write_u32(payload.ruleset_crc32);
    w.write_u32(payload.mod_pack_crc32);
    w.write_u32(payload.initial_state_hash_crc32);
    write_participants(w, payload.participants);
    return w.take();
}

bool decode_match_start_payload(const std::vector<std::uint8_t>& bytes, ClassicMatchStartPayload& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicMatchStartPayload tmp{};
        if (!r.read_u32(tmp.rng_seed) ||
            !r.read_u32(tmp.ruleset_crc32) ||
            !r.read_u32(tmp.mod_pack_crc32) ||
            !r.read_u32(tmp.initial_state_hash_crc32) ||
            !read_participants(r, tmp.participants) ||
            !r.eof()) {
            return false;
        }
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_frame_input_payload(const ClassicFrameInputPayload& payload) {
    ByteWriter w;
    w.write_u8(payload.participant_id);
    w.write_u32(payload.frame);
    w.write_u8(payload.buttons.held);
    w.write_u8(payload.buttons.pressed);
    const std::size_t count = std::min<std::size_t>(payload.redundant_history.size(), kClassicNetMaxRedundantInputs);
    w.write_u8(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        w.write_u32(payload.redundant_history[i].frame);
        w.write_u8(payload.redundant_history[i].buttons.held);
        w.write_u8(payload.redundant_history[i].buttons.pressed);
    }
    return w.take();
}

bool decode_frame_input_payload(const std::vector<std::uint8_t>& bytes, ClassicFrameInputPayload& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicFrameInputPayload tmp{};
        std::uint8_t history_count = 0;
        if (!r.read_u8(tmp.participant_id) ||
            !r.read_u32(tmp.frame) ||
            !r.read_u8(tmp.buttons.held) ||
            !r.read_u8(tmp.buttons.pressed) ||
            !is_valid_button_sample(tmp.buttons) ||
            !r.read_u8(history_count) ||
            history_count > kClassicNetMaxRedundantInputs) {
            return false;
        }
        tmp.redundant_history.reserve(history_count);
        for (std::uint8_t i = 0; i < history_count; ++i) {
            ClassicFrameInputSample sample{};
            if (!r.read_u32(sample.frame) ||
                !r.read_u8(sample.buttons.held) ||
                !r.read_u8(sample.buttons.pressed) ||
                !is_valid_button_sample(sample.buttons) || sample.frame >= tmp.frame ||
                std::any_of(tmp.redundant_history.begin(), tmp.redundant_history.end(),
                            [&](const ClassicFrameInputSample& previous) { return previous.frame == sample.frame; })) {
                return false;
            }
            tmp.redundant_history.push_back(sample);
        }
        if (!r.eof()) {
            return false;
        }
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_frame_bundle_payload(const ClassicFrameBundlePayload& payload) {
    ByteWriter w;
    w.write_u32(payload.frame);
    w.write_bool(payload.authoritative_confirm);
    const std::size_t count = std::min<std::size_t>(payload.inputs.size(), kClassicNetMaxParticipants);
    w.write_u8(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        w.write_u8(payload.inputs[i].participant_id);
        w.write_u8(payload.inputs[i].buttons.held);
        w.write_u8(payload.inputs[i].buttons.pressed);
    }
    return w.take();
}

bool decode_frame_bundle_payload(const std::vector<std::uint8_t>& bytes, ClassicFrameBundlePayload& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicFrameBundlePayload tmp{};
        std::uint8_t count = 0;
        if (!r.read_u32(tmp.frame) ||
            !r.read_bool(tmp.authoritative_confirm) ||
            !r.read_u8(count) ||
            count > kClassicNetMaxParticipants) {
            return false;
        }
        tmp.inputs.reserve(count);
        for (std::uint8_t i = 0; i < count; ++i) {
            ClassicParticipantFrameInput entry{};
            if (!r.read_u8(entry.participant_id) ||
                !r.read_u8(entry.buttons.held) ||
                !r.read_u8(entry.buttons.pressed) ||
                !is_valid_button_sample(entry.buttons) ||
                std::any_of(tmp.inputs.begin(), tmp.inputs.end(),
                            [&](const ClassicParticipantFrameInput& previous) {
                                return previous.participant_id == entry.participant_id;
                            })) {
                return false;
            }
            tmp.inputs.push_back(entry);
        }
        if (!r.eof()) {
            return false;
        }
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_state_hash_report_payload(const ClassicStateHashReportPayload& payload) {
    ByteWriter w;
    w.write_u32(payload.frame);
    w.write_u8(payload.participant_id);
    w.write_u32(payload.state_hash_crc32);
    return w.take();
}

bool decode_state_hash_report_payload(
    const std::vector<std::uint8_t>& bytes,
    ClassicStateHashReportPayload& out) noexcept {
    ByteReader r(bytes);
    ClassicStateHashReportPayload tmp{};
    if (!r.read_u32(tmp.frame) ||
        !r.read_u8(tmp.participant_id) ||
        !r.read_u32(tmp.state_hash_crc32) ||
        !r.eof()) {
        return false;
    }
    out = tmp;
    return true;
}

std::vector<std::uint8_t> encode_desync_alert_payload(const ClassicDesyncAlertPayload& payload) {
    ByteWriter w;
    w.write_u32(payload.frame);
    w.write_u8(payload.reporting_participant_id);
    w.write_u8(payload.offending_participant_id);
    w.write_u32(payload.expected_hash_crc32);
    w.write_u32(payload.actual_hash_crc32);
    return w.take();
}

bool decode_desync_alert_payload(const std::vector<std::uint8_t>& bytes, ClassicDesyncAlertPayload& out) noexcept {
    ByteReader r(bytes);
    ClassicDesyncAlertPayload tmp{};
    if (!r.read_u32(tmp.frame) ||
        !r.read_u8(tmp.reporting_participant_id) ||
        !r.read_u8(tmp.offending_participant_id) ||
        !r.read_u32(tmp.expected_hash_crc32) ||
        !r.read_u32(tmp.actual_hash_crc32) ||
        !r.eof()) {
        return false;
    }
    out = tmp;
    return true;
}

std::vector<std::uint8_t> encode_catchup_request_payload(const ClassicCatchupRequestPayload& payload) {
    ByteWriter w;
    w.write_u8(payload.participant_id);
    w.write_u32(payload.from_frame);
    return w.take();
}

bool decode_catchup_request_payload(
    const std::vector<std::uint8_t>& bytes,
    ClassicCatchupRequestPayload& out) noexcept {
    ByteReader r(bytes);
    ClassicCatchupRequestPayload tmp{};
    if (!r.read_u8(tmp.participant_id) || !r.read_u32(tmp.from_frame) || !r.eof()) {
        return false;
    }
    out = tmp;
    return true;
}

std::vector<std::uint8_t> encode_catchup_snapshot_payload(const ClassicCatchupSnapshotPayload& payload) {
    ByteWriter w;
    w.write_u32(payload.transfer_id);
    w.write_u16(payload.chunk_index);
    w.write_u16(payload.total_chunks);
    w.write_u32(payload.base_frame);
    w.write_u32(payload.target_frame);
    w.write_u32(payload.snapshot_hash_crc32);
    w.write_bytes(payload.payload_bytes);
    return w.take();
}

bool decode_catchup_snapshot_payload(
    const std::vector<std::uint8_t>& bytes,
    ClassicCatchupSnapshotPayload& out) noexcept {
    try {
        ByteReader r(bytes);
        ClassicCatchupSnapshotPayload tmp{};
        if (!r.read_u32(tmp.transfer_id) ||
            !r.read_u16(tmp.chunk_index) ||
            !r.read_u16(tmp.total_chunks) ||
            tmp.total_chunks == 0u ||
            tmp.chunk_index >= tmp.total_chunks ||
            !r.read_u32(tmp.base_frame) ||
            !r.read_u32(tmp.target_frame) ||
            tmp.base_frame > tmp.target_frame ||
            !r.read_u32(tmp.snapshot_hash_crc32) ||
            !r.read_bytes(tmp.payload_bytes, kClassicNetMaxJournalChunkBytes) ||
            !r.eof()) {
            return false;
        }
        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::uint8_t> encode_disconnect_notice_payload(const ClassicDisconnectNoticePayload& payload) {
    ByteWriter w;
    w.write_u8(payload.participant_id);
    w.write_u32(payload.at_frame);
    w.write_u8(payload.reason_code);
    return w.take();
}

bool decode_disconnect_notice_payload(
    const std::vector<std::uint8_t>& bytes,
    ClassicDisconnectNoticePayload& out) noexcept {
    ByteReader r(bytes);
    ClassicDisconnectNoticePayload tmp{};
    if (!r.read_u8(tmp.participant_id) ||
        !r.read_u32(tmp.at_frame) ||
        !r.read_u8(tmp.reason_code) ||
        !r.eof()) {
        return false;
    }
    out = tmp;
    return true;
}

std::vector<std::uint8_t> encode_ping_pong_payload(const ClassicPingPongPayload& payload) {
    ByteWriter w;
    w.write_u32(payload.nonce);
    w.write_u64(payload.timestamp_ms);
    return w.take();
}

bool decode_ping_pong_payload(const std::vector<std::uint8_t>& bytes, ClassicPingPongPayload& out) noexcept {
    ByteReader r(bytes);
    ClassicPingPongPayload tmp{};
    if (!r.read_u32(tmp.nonce) || !r.read_u64(tmp.timestamp_ms) || !r.eof()) {
        return false;
    }
    out = tmp;
    return true;
}

ClassicCoopRoutingContext make_coop_routing_context(const MatchRuntimeState& state) noexcept {
    ClassicCoopRoutingContext ctx{};
    ctx.active_possession_side = state.session.current.field.side;
    ctx.ball_owner_id = state.session.current.field.ball_owner;
    ctx.controlled_defender_id = 255u;

    if (state.session.control.has_value() && state.session.control->controlled_player < 22u) {
        const std::uint8_t controlled = state.session.control->controlled_player;
        const bool is_defending_home = (ctx.active_possession_side != 0u && controlled < 11u);
        const bool is_defending_away = (ctx.active_possession_side == 0u && controlled >= 11u);
        if (is_defending_home || is_defending_away) {
            ctx.controlled_defender_id = controlled;
        }
    }
    if (ctx.controlled_defender_id == 255u &&
        state.session.shot_progress.has_value() &&
        state.session.shot_progress->defender_id < 22u) {
        ctx.controlled_defender_id = state.session.shot_progress->defender_id;
    }
    if (ctx.controlled_defender_id == 255u &&
        !state.flight_defenders.empty() &&
        state.flight_defenders.front() < 22u) {
        ctx.controlled_defender_id = state.flight_defenders.front();
    }

    switch (state.session.phase) {
        case FieldSessionPhase::restart_options:
        case FieldSessionPhase::restart_tactics:
        case FieldSessionPhase::restart_options_done:
        case FieldSessionPhase::goal_kickoff_pending:
        case FieldSessionPhase::kickoff_formation_placed:
        case FieldSessionPhase::kickoff_receiver_selected:
        case FieldSessionPhase::kickoff_ball_placed:
        case FieldSessionPhase::kickoff_control_pending:
        case FieldSessionPhase::period_end:
        case FieldSessionPhase::story_transition:
            ctx.team_wide_menu_active = true;
            break;
        default:
            ctx.team_wide_menu_active = false;
            break;
    }

    return ctx;
}

ClassicRoutedFrameInputs route_classic_coop_inputs(
    std::uint32_t frame,
    const std::vector<ClassicParticipantSlot>& participants,
    const std::vector<ClassicParticipantFrameInput>& participant_samples,
    const ClassicCoopRoutingContext& context,
    bool captain_controls_team_menus) noexcept {
    ClassicRoutedFrameInputs routed{};
    routed.frame = frame;

    const ClassicParticipantSlot* home_captain = find_connected_captain(participants, ClassicTeamSide::home);
    const ClassicParticipantSlot* away_captain = find_connected_captain(participants, ClassicTeamSide::away);

    for (std::size_t i = 0; i < 22u; ++i) {
        const ClassicTeamSide side = (i < 11u) ? ClassicTeamSide::home : ClassicTeamSide::away;
        const std::size_t local_idx = (i < 11u) ? i : (i - 11u);
        const std::uint16_t bit = static_cast<std::uint16_t>(1u << local_idx);

        const ClassicParticipantSlot* chosen = nullptr;
        for (const auto& p : participants) {
            if (!p.connected || is_spectator_slot(p) || p.side != side) {
                continue;
            }
            if ((p.assigned_slot_mask & bit) == 0u) {
                continue;
            }
            if (p.role == ClassicParticipantRole::teammate) {
                if (chosen == nullptr || p.participant_id < chosen->participant_id) {
                    chosen = &p;
                }
            }
        }
        if (chosen == nullptr) {
            const ClassicParticipantSlot* cap = (side == ClassicTeamSide::home) ? home_captain : away_captain;
            if (cap != nullptr) {
                chosen = cap;
            }
        }
        if (chosen != nullptr) {
            routed.player_controller_ids[i] = chosen->participant_id;
            routed.player_inputs[i] = lookup_sample(participant_samples, chosen->participant_id);
        }
    }

    auto assign_team_input = [&](ClassicTeamSide side, std::uint8_t active_player_id,
                                 ClientButtonSample& team_buttons, std::uint8_t& controller_id) {
        const ClassicParticipantSlot* cap = (side == ClassicTeamSide::home) ? home_captain : away_captain;
        if (captain_controls_team_menus && context.team_wide_menu_active) {
            if (cap != nullptr) {
                controller_id = cap->participant_id;
                team_buttons = lookup_sample(participant_samples, cap->participant_id);
            }
            return;
        }
        const bool valid_for_side =
            (side == ClassicTeamSide::home && active_player_id < 11u) ||
            (side == ClassicTeamSide::away && active_player_id >= 11u && active_player_id < 22u);
        if (valid_for_side && routed.player_controller_ids[active_player_id] != 0u) {
            controller_id = routed.player_controller_ids[active_player_id];
            team_buttons = routed.player_inputs[active_player_id];
            return;
        }
        if (cap != nullptr) {
            controller_id = cap->participant_id;
            team_buttons = lookup_sample(participant_samples, cap->participant_id);
        }
    };

    const std::uint8_t home_active =
        (context.active_possession_side == 0u) ? context.ball_owner_id : context.controlled_defender_id;
    const std::uint8_t away_active =
        (context.active_possession_side == 0u) ? context.controlled_defender_id : context.ball_owner_id;

    assign_team_input(ClassicTeamSide::home, home_active, routed.home, routed.home_controller_id);
    assign_team_input(ClassicTeamSide::away, away_active, routed.away, routed.away_controller_id);

    return routed;
}

ClassicLobbyCoordinator::ClassicLobbyCoordinator(std::uint64_t seed) noexcept
    : prng_state_(seed != 0u ? seed : 0x434D4A31ULL) {}

std::uint32_t ClassicLobbyCoordinator::next_random_u32() noexcept {
    std::uint64_t x = prng_state_;
    x ^= x >> 12u;
    x ^= x << 25u;
    x ^= x >> 27u;
    prng_state_ = x;
    return static_cast<std::uint32_t>((x * 2685821657736338717ULL) >> 32u);
}

ClassicLobbyCreateResult ClassicLobbyCoordinator::create_invited_lobby(
    const ClassicSessionConfig& host_config,
    std::string host_tag,
    std::uint16_t host_slot_mask) {
    ClassicLobbyCreateResult result{};
    const ClassicRejectReason cfg_reason = validate_session_config(host_config);
    if (cfg_reason != ClassicRejectReason::none) {
        result.reject_reason = cfg_reason;
        return result;
    }
    if (host_tag.empty() || host_tag.size() > kMaxTagBytes || (host_slot_mask & 0x07FFu) == 0u) {
        result.reject_reason = ClassicRejectReason::malformed_request;
        return result;
    }

    ClassicLobbyRoom room{};
    room.session_id = next_session_id_++;
    room.config = host_config;

    std::string code;
    for (int attempt = 0; attempt < 32; ++attempt) {
        const std::uint32_t token = (next_random_u32() ^ (next_invite_counter_++ * 0x9E3779B1u)) & 0x3FFFFFFFu;
        code = generate_classic_invite_code(token, 0u);
        if (find_lobby_by_code(code) == nullptr) {
            break;
        }
    }
    room.invite_code = std::move(code);

    ClassicParticipantSlot host{};
    host.participant_id = 1u;
    host.participant_tag = std::move(host_tag);
    host.side = ClassicTeamSide::home;
    host.role = ClassicParticipantRole::captain;
    host.assigned_slot_mask = static_cast<std::uint16_t>(host_slot_mask & 0x07FFu);
    host.connected = true;
    host.ready = false;
    room.participants.push_back(std::move(host));
    room.next_participant_id = 2u;

    rooms_.push_back(room);
    result.accepted = true;
    result.reject_reason = ClassicRejectReason::none;
    result.assigned_participant_id = 1u;
    result.room = std::move(room);
    return result;
}

ClassicLobbyJoinResult ClassicLobbyCoordinator::join_invited_lobby(
    std::string_view invite_code,
    const ClassicHandshakeRequest& request) {
    ClassicLobbyJoinResult result{};
    const ClassicInviteCodeResult validated = validate_classic_invite_code(invite_code, true);
    if (!validated.valid) {
        result.reject_reason = ClassicRejectReason::invalid_invite_code;
        result.response_packet = make_reject_packet(0u, result.reject_reason, "invalid invite code");
        return result;
    }

    auto it = std::find_if(rooms_.begin(), rooms_.end(), [&](const ClassicLobbyRoom& room) {
        return room.invite_code == validated.canonical_code;
    });
    if (it == rooms_.end()) {
        result.reject_reason = ClassicRejectReason::lobby_not_found;
        result.response_packet = make_reject_packet(0u, result.reject_reason, "lobby not found");
        return result;
    }

    ClassicLobbyRoom& room = *it;
    if (room.started && request.requested_side != ClassicTeamSide::spectator) {
        result.reject_reason = ClassicRejectReason::match_already_started;
        result.response_packet = make_reject_packet(room.session_id, result.reject_reason, "match already started");
        return result;
    }

    const ClassicRejectReason compat = check_handshake_compatibility(room.config, request);
    if (compat != ClassicRejectReason::none) {
        result.reject_reason = compat;
        result.response_packet = make_reject_packet(room.session_id, compat, classic_reject_reason_name(compat));
        return result;
    }

    for (const auto& existing : room.participants) {
        if (existing.participant_tag == request.participant_tag) {
            result.reject_reason = ClassicRejectReason::duplicate_participant;
            result.response_packet = make_reject_packet(room.session_id, result.reject_reason, "duplicate participant tag");
            return result;
        }
    }

    if (room.participants.size() >= kClassicNetMaxParticipants) {
        result.reject_reason = ClassicRejectReason::lobby_full;
        result.response_packet = make_reject_packet(room.session_id, result.reject_reason, "lobby full");
        return result;
    }

    if (request.requested_side == ClassicTeamSide::spectator) {
        std::size_t spec_count = 0u;
        for (const auto& p : room.participants) {
            if (is_spectator_slot(p)) {
                ++spec_count;
            }
        }
        if (spec_count >= room.config.max_spectators) {
            result.reject_reason = ClassicRejectReason::spectators_full;
            result.response_packet = make_reject_packet(room.session_id, result.reject_reason, "spectator slots full");
            return result;
        }
    } else {
        std::size_t team_count = 0u;
        bool has_captain = false;
        for (const auto& p : room.participants) {
            if (!is_spectator_slot(p) && p.side == request.requested_side) {
                ++team_count;
                if (p.role == ClassicParticipantRole::captain) {
                    has_captain = true;
                }
            }
        }
        if (team_count >= room.config.max_players_per_team) {
            result.reject_reason = ClassicRejectReason::lobby_full;
            result.response_packet = make_reject_packet(room.session_id, result.reject_reason, "team slots full");
            return result;
        }
        if (request.requested_role == ClassicParticipantRole::captain && has_captain) {
            result.reject_reason = ClassicRejectReason::role_not_permitted;
            result.response_packet = make_reject_packet(room.session_id, result.reject_reason, "team already has a captain");
            return result;
        }
    }

    ClassicParticipantSlot slot{};
    // IDs are nonzero routing keys. Reuse a free ID after churn without colliding with a live slot.
    for (;;) {
        const std::uint8_t candidate = room.next_participant_id++;
        if (candidate != 0u && std::none_of(room.participants.begin(), room.participants.end(),
                [candidate](const ClassicParticipantSlot& p) { return p.participant_id == candidate; })) {
            slot.participant_id = candidate;
            break;
        }
    }
    slot.participant_tag = request.participant_tag;
    slot.side = request.requested_side;
    slot.role = request.requested_role;
    slot.assigned_slot_mask = (request.requested_side == ClassicTeamSide::spectator)
                                  ? 0u
                                  : static_cast<std::uint16_t>(request.requested_slot_mask & 0x07FFu);
    slot.connected = true;
    slot.ready = false;
    room.participants.push_back(slot);

    ClassicHelloAcceptPayload accept{};
    accept.session_id = room.session_id;
    accept.assigned_participant_id = slot.participant_id;
    accept.assigned_side = slot.side;
    accept.assigned_role = slot.role;
    accept.assigned_slot_mask = slot.assigned_slot_mask;
    accept.confirmed_config = room.config;
    accept.participants = room.participants;

    result.accepted = true;
    result.reject_reason = ClassicRejectReason::none;
    result.session_id = room.session_id;
    result.assigned_participant_id = slot.participant_id;
    result.response_packet.protocol_version = kClassicNetProtocolVersion;
    result.response_packet.type = ClassicPacketType::hello_accept;
    result.response_packet.session_id = room.session_id;
    result.response_packet.packet_seq = 1u;
    result.response_packet.payload = encode_hello_accept_payload(accept);
    result.room = room;
    return result;
}

bool ClassicLobbyCoordinator::leave_lobby(std::uint64_t session_id, std::uint8_t participant_id) {
    auto it = std::find_if(rooms_.begin(), rooms_.end(), [&](const ClassicLobbyRoom& room) {
        return room.session_id == session_id;
    });
    if (it == rooms_.end()) {
        return false;
    }
    auto& parts = it->participants;
    auto pit = std::find_if(parts.begin(), parts.end(), [&](const ClassicParticipantSlot& slot) {
        return slot.participant_id == participant_id;
    });
    if (pit == parts.end()) {
        return false;
    }
    parts.erase(pit);
    if (parts.empty()) {
        rooms_.erase(it);
    }
    return true;
}

bool ClassicLobbyCoordinator::set_participant_ready(
    std::uint64_t session_id,
    std::uint8_t participant_id,
    bool ready) {
    auto it = std::find_if(rooms_.begin(), rooms_.end(), [&](const ClassicLobbyRoom& room) {
        return room.session_id == session_id;
    });
    if (it == rooms_.end()) {
        return false;
    }
    for (auto& slot : it->participants) {
        if (slot.participant_id == participant_id) {
            slot.ready = ready;
            return true;
        }
    }
    return false;
}

ClassicLobbyStartResult ClassicLobbyCoordinator::start_lobby_match(
    std::uint64_t session_id,
    std::uint32_t initial_state_hash_crc32) {
    ClassicLobbyStartResult result{};
    auto it = std::find_if(rooms_.begin(), rooms_.end(), [&](const ClassicLobbyRoom& room) {
        return room.session_id == session_id;
    });
    if (it == rooms_.end()) {
        result.reject_reason = ClassicRejectReason::lobby_not_found;
        return result;
    }
    if (it->started) {
        result.reject_reason = ClassicRejectReason::match_already_started;
        return result;
    }

    bool has_home = false;
    bool has_away = false;
    for (const auto& p : it->participants) {
        if (!is_spectator_slot(p) && p.connected) {
            if (p.side == ClassicTeamSide::home) {
                has_home = true;
            } else if (p.side == ClassicTeamSide::away) {
                has_away = true;
            }
        }
    }
    if (!has_home || !has_away) {
        result.reject_reason = ClassicRejectReason::malformed_request;
        return result;
    }

    it->started = true;
    ClassicMatchStartPayload start{};
    start.rng_seed = it->config.rng_seed;
    start.ruleset_crc32 = it->config.ruleset_crc32;
    start.mod_pack_crc32 = it->config.mod_pack_crc32;
    start.initial_state_hash_crc32 = initial_state_hash_crc32;
    start.participants = it->participants;

    result.started = true;
    result.reject_reason = ClassicRejectReason::none;
    result.match_start_packet.protocol_version = kClassicNetProtocolVersion;
    result.match_start_packet.type = ClassicPacketType::match_start;
    result.match_start_packet.session_id = it->session_id;
    result.match_start_packet.packet_seq = 1u;
    result.match_start_packet.payload = encode_match_start_payload(start);
    return result;
}

ClassicMatchmakingEnqueueResult ClassicLobbyCoordinator::enqueue_random_match(
    const ClassicMatchmakingTicket& ticket) {
    ClassicMatchmakingEnqueueResult result{};
    const ClassicRejectReason cfg_reason = validate_session_config(ticket.config);
    if (cfg_reason != ClassicRejectReason::none) {
        result.reject_reason = cfg_reason;
        return result;
    }
    if (ticket.peer_tag.empty() || ticket.peer_tag.size() > kMaxTagBytes ||
        static_cast<std::uint8_t>(ticket.team_preference) >
            static_cast<std::uint8_t>(ClassicMatchmakingTeamPref::away_only) ||
        ticket.desired_players_per_team == 0u ||
        ticket.desired_players_per_team > ticket.config.max_players_per_team ||
        (ticket.requested_slot_mask & 0x07FFu) == 0u) {
        result.reject_reason = ClassicRejectReason::malformed_request;
        return result;
    }

    ClassicMatchmakingTicket stored = ticket;
    if (std::any_of(queue_.begin(), queue_.end(), [&](const ClassicMatchmakingTicket& queued) {
            return queued.peer_tag == ticket.peer_tag;
        })) {
        result.reject_reason = ClassicRejectReason::duplicate_participant;
        return result;
    }
    stored.ticket_id = next_ticket_id_++;
    stored.requested_slot_mask = static_cast<std::uint16_t>(stored.requested_slot_mask & 0x07FFu);
    queue_.push_back(std::move(stored));

    result.enqueued = true;
    result.reject_reason = ClassicRejectReason::none;
    result.ticket_id = queue_.back().ticket_id;
    return result;
}

bool ClassicLobbyCoordinator::cancel_random_match(std::uint64_t ticket_id) {
    auto it = std::find_if(queue_.begin(), queue_.end(), [&](const ClassicMatchmakingTicket& t) {
        return t.ticket_id == ticket_id;
    });
    if (it == queue_.end()) {
        return false;
    }
    queue_.erase(it);
    return true;
}

std::vector<ClassicLobbyRoom> ClassicLobbyCoordinator::process_random_matchmaking() {
    std::vector<ClassicLobbyRoom> created;
    std::vector<bool> consumed(queue_.size(), false);

    for (std::size_t i = 0; i < queue_.size(); ++i) {
        if (consumed[i]) {
            continue;
        }
        const ClassicMatchmakingTicket& anchor = queue_[i];
        const std::size_t needed = anchor.desired_players_per_team;

        std::vector<std::size_t> home_indices;
        std::vector<std::size_t> away_indices;
        std::vector<std::size_t> flex_indices;

        for (std::size_t j = i; j < queue_.size(); ++j) {
            if (consumed[j] || !tickets_compatible(anchor, queue_[j])) {
                continue;
            }
            const auto pref = queue_[j].team_preference;
            if (pref == ClassicMatchmakingTeamPref::home_only) {
                if (home_indices.size() < needed) {
                    home_indices.push_back(j);
                }
            } else if (pref == ClassicMatchmakingTeamPref::away_only) {
                if (away_indices.size() < needed) {
                    away_indices.push_back(j);
                }
            } else {
                flex_indices.push_back(j);
            }

            const std::size_t missing_home = needed - home_indices.size();
            const std::size_t missing_away = needed - away_indices.size();
            if (flex_indices.size() >= missing_home + missing_away) {
                std::size_t flex_pos = 0u;
                while (home_indices.size() < needed) {
                    home_indices.push_back(flex_indices[flex_pos++]);
                }
                while (away_indices.size() < needed) {
                    away_indices.push_back(flex_indices[flex_pos++]);
                }
                break;
            }
        }

        if (home_indices.size() != needed || away_indices.size() != needed) {
            continue;
        }

        ClassicLobbyRoom room{};
        room.session_id = next_session_id_++;
        room.config = anchor.config;
        if (room.config.rng_seed == 0u) {
            room.config.rng_seed = next_random_u32();
        }
        const std::uint32_t token = (next_random_u32() ^ (next_invite_counter_++ * 0x9E3779B1u)) & 0x3FFFFFFFu;
        room.invite_code = generate_classic_invite_code(token, 0u);

        std::uint8_t pid = 1u;
        for (std::size_t k = 0; k < home_indices.size(); ++k) {
            const auto& t = queue_[home_indices[k]];
            consumed[home_indices[k]] = true;
            ClassicParticipantSlot slot{};
            slot.participant_id = pid++;
            slot.participant_tag = t.peer_tag;
            slot.side = ClassicTeamSide::home;
            slot.role = (k == 0u) ? ClassicParticipantRole::captain : ClassicParticipantRole::teammate;
            slot.assigned_slot_mask = t.requested_slot_mask;
            slot.connected = true;
            slot.ready = true;
            room.participants.push_back(std::move(slot));
        }
        for (std::size_t k = 0; k < away_indices.size(); ++k) {
            const auto& t = queue_[away_indices[k]];
            consumed[away_indices[k]] = true;
            ClassicParticipantSlot slot{};
            slot.participant_id = pid++;
            slot.participant_tag = t.peer_tag;
            slot.side = ClassicTeamSide::away;
            slot.role = (k == 0u) ? ClassicParticipantRole::captain : ClassicParticipantRole::teammate;
            slot.assigned_slot_mask = t.requested_slot_mask;
            slot.connected = true;
            slot.ready = true;
            room.participants.push_back(std::move(slot));
        }
        room.next_participant_id = pid;
        rooms_.push_back(room);
        created.push_back(std::move(room));
    }

    if (!created.empty()) {
        std::vector<ClassicMatchmakingTicket> remaining;
        remaining.reserve(queue_.size());
        for (std::size_t i = 0; i < queue_.size(); ++i) {
            if (!consumed[i]) {
                remaining.push_back(std::move(queue_[i]));
            }
        }
        queue_ = std::move(remaining);
    }

    return created;
}

const ClassicLobbyRoom* ClassicLobbyCoordinator::find_lobby(std::uint64_t session_id) const noexcept {
    for (const auto& room : rooms_) {
        if (room.session_id == session_id) {
            return &room;
        }
    }
    return nullptr;
}

const ClassicLobbyRoom* ClassicLobbyCoordinator::find_lobby_by_code(std::string_view invite_code) const noexcept {
    const ClassicInviteCodeResult validated = validate_classic_invite_code(invite_code, true);
    if (!validated.valid) {
        return nullptr;
    }
    for (const auto& room : rooms_) {
        if (room.invite_code == validated.canonical_code) {
            return &room;
        }
    }
    return nullptr;
}

std::vector<std::uint8_t> serialize_input_journal(const ClassicInputJournal& journal) {
    ByteWriter w;
    for (const char c : kClassicJournalMagic) {
        w.write_u8(static_cast<std::uint8_t>(c));
    }
    w.write_u16(kClassicNetProtocolVersion);
    w.write_u64(journal.session_id);
    write_session_config(w, journal.config);
    w.write_u32(journal.initial_state_hash_crc32);
    w.write_u32(journal.base_frame);
    w.write_u32(journal.base_snapshot_hash_crc32);
    w.write_bytes(journal.base_snapshot_bytes);
    write_participants(w, journal.participants);
    w.write_u32(static_cast<std::uint32_t>(journal.frames.size()));
    for (const auto& entry : journal.frames) {
        w.write_u32(entry.frame);
        const std::size_t count = std::min<std::size_t>(entry.inputs.size(), kClassicNetMaxParticipants);
        // The high bit adds optional connection history while retaining the old all-connected layout.
        const bool has_connection_mask = entry.connected_participant_mask != 0xFFFFu;
        w.write_u8(static_cast<std::uint8_t>(count | (has_connection_mask ? 0x80u : 0u)));
        if (has_connection_mask) { w.write_u16(entry.connected_participant_mask); }
        for (std::size_t i = 0; i < count; ++i) {
            w.write_u8(entry.inputs[i].participant_id);
            w.write_u8(entry.inputs[i].buttons.held);
            w.write_u8(entry.inputs[i].buttons.pressed);
        }
    }
    const std::uint32_t crc = classic_net_crc32(w.bytes());
    w.write_u32(crc);
    return w.take();
}

bool deserialize_input_journal(const std::vector<std::uint8_t>& bytes, ClassicInputJournal& out) noexcept {
    try {
        if (bytes.size() < 10u || bytes.size() > kMaxJournalBytes) {
            return false;
        }
        for (std::size_t i = 0; i < 4u; ++i) {
            if (bytes[i] != static_cast<std::uint8_t>(kClassicJournalMagic[i])) {
                return false;
            }
        }
        const std::size_t body_len = bytes.size() - 4u;
        const std::uint32_t expected_crc = classic_net_crc32(bytes.data(), body_len);
        ByteReader crc_reader(bytes.data() + body_len, 4u);
        std::uint32_t stored_crc = 0;
        if (!crc_reader.read_u32(stored_crc) || stored_crc != expected_crc) {
            return false;
        }

        ByteReader r(bytes.data() + 4u, body_len - 4u);
        std::uint16_t version = 0;
        ClassicInputJournal tmp{};
        std::uint32_t frame_count = 0;

        if (!r.read_u16(version) || version != kClassicNetProtocolVersion ||
            !r.read_u64(tmp.session_id) ||
            !read_session_config(r, tmp.config) ||
            !r.read_u32(tmp.initial_state_hash_crc32) ||
            !r.read_u32(tmp.base_frame) ||
            !r.read_u32(tmp.base_snapshot_hash_crc32) ||
            !r.read_bytes(tmp.base_snapshot_bytes, kMaxSnapshotBytes) ||
            !read_participants(r, tmp.participants) ||
            !r.read_u32(frame_count) ||
            frame_count > kMaxJournalFrames || frame_count > r.remaining() / 5u ||
            frame_count > std::numeric_limits<std::uint32_t>::max() - tmp.base_frame ||
            !roster_fits_config(tmp.participants, tmp.config)) {
            return false;
        }

        tmp.frames.reserve(frame_count);
        for (std::uint32_t f = 0; f < frame_count; ++f) {
            ClassicFrameJournalEntry entry{};
            std::uint8_t input_count = 0;
            if (!r.read_u32(entry.frame) ||
                !r.read_u8(input_count)) { return false; }
            if ((input_count & 0x80u) != 0u) {
                if (!r.read_u16(entry.connected_participant_mask)) { return false; }
                input_count = static_cast<std::uint8_t>(input_count & 0x7Fu);
                const std::uint32_t roster_mask = (1u << tmp.participants.size()) - 1u;
                if ((entry.connected_participant_mask & ~roster_mask) != 0u) { return false; }
            }
            if (input_count > kClassicNetMaxParticipants || entry.frame != tmp.base_frame + f) {
                return false;
            }
            entry.inputs.reserve(input_count);
            for (std::uint8_t i = 0; i < input_count; ++i) {
                ClassicParticipantFrameInput inp{};
                if (!r.read_u8(inp.participant_id) ||
                    !r.read_u8(inp.buttons.held) ||
                    !r.read_u8(inp.buttons.pressed) ||
                    !is_valid_button_sample(inp.buttons)) {
                    return false;
                }
                entry.inputs.push_back(inp);
            }
            for (const auto& participant : tmp.participants) {
                if (is_spectator_slot(participant)) { continue; }
                if (std::count_if(entry.inputs.begin(), entry.inputs.end(), [&](const ClassicParticipantFrameInput& input) {
                        return input.participant_id == participant.participant_id;
                    }) != 1) { return false; }
            }
            for (const auto& input : entry.inputs) {
                if (std::none_of(tmp.participants.begin(), tmp.participants.end(), [&](const ClassicParticipantSlot& p) {
                        return p.participant_id == input.participant_id && !is_spectator_slot(p);
                    })) { return false; }
            }
            tmp.frames.push_back(std::move(entry));
        }

        if (!r.eof()) {
            return false;
        }

        out = std::move(tmp);
        return true;
    } catch (...) {
        return false;
    }
}

ClassicNetSession::ClassicNetSession(
    std::uint64_t session_id,
    ClassicSessionConfig config,
    std::uint8_t local_participant_id,
    std::vector<ClassicParticipantSlot> participants)
    : session_id_(session_id),
      config_(std::move(config)),
      local_participant_id_(local_participant_id),
      participants_(std::move(participants)) {
    if (validate_session_config(config_) != ClassicRejectReason::none ||
        !roster_fits_config(participants_, config_) || find_participant(local_participant_id_) == nullptr) {
        throw std::invalid_argument("invalid session configuration, roster or local participant");
    }
    journal_.session_id = session_id_;
    journal_.config = config_;
    journal_.participants = participants_;
}

void ClassicNetSession::initialize_match(
    std::uint32_t initial_state_hash_crc32,
    std::vector<std::uint8_t> initial_snapshot_bytes) {
    confirmed_frame_ = 0u;
    live_frame_ = 0u;
    next_local_input_frame_ = config_.input_delay_frames;
    local_catchup_input_end_.reset();
    initial_state_hash_crc32_ = initial_state_hash_crc32;
    last_verified_hash_frame_ = 0u;
    frame_queue_.clear();
    snapshot_ring_.clear();
    hash_records_.clear();
    pending_rollback_frame_.reset();
    outgoing_.clear();
    desync_info_ = ClassicDesyncInfo{};
    rollback_stats_ = ClassicRollbackStats{};
    catchup_assembly_.reset();

    journal_ = ClassicInputJournal{};
    journal_.session_id = session_id_;
    journal_.config = config_;
    journal_.initial_state_hash_crc32 = initial_state_hash_crc32;
    journal_.base_frame = 0u;
    journal_.base_snapshot_hash_crc32 = initial_state_hash_crc32;
    journal_.base_snapshot_bytes = initial_snapshot_bytes;
    journal_.participants = participants_;

    save_snapshot(0u, initial_state_hash_crc32, std::move(initial_snapshot_bytes));

    if (config_.prefill_initial_delay_inputs && config_.input_delay_frames > 0u) {
        for (std::uint32_t f = 0; f < config_.input_delay_frames; ++f) {
            for (const auto& p : participants_) {
                if (!is_spectator_slot(p)) {
                    apply_confirmed_input(f, p.participant_id, ClientButtonSample{});
                }
            }
        }
    }

    status_ = ClassicSessionStatus::running;
    apply_disconnect_policy_status();
}

std::optional<ClassicWirePacket> ClassicNetSession::submit_local_input(ClientButtonSample buttons) {
    const ClassicParticipantSlot* local = find_participant(local_participant_id_);
    if (local == nullptr || !local->connected || is_spectator_slot(*local) || !is_valid_button_sample(buttons)) {
        return std::nullopt;
    }

    advance_local_catchup_cursor();
    const std::uint32_t frame = local_catchup_input_end_.has_value() ? next_local_input_frame_ :
        std::max(next_local_input_frame_, live_frame_ + config_.input_delay_frames);
    if (!apply_confirmed_input(frame, local_participant_id_, buttons)) {
        return std::nullopt;
    }
    next_local_input_frame_ = std::max(next_local_input_frame_, frame + 1u);
    advance_local_catchup_cursor();

    ClassicFrameInputPayload payload{};
    payload.participant_id = local_participant_id_;
    payload.frame = frame;
    payload.buttons = buttons;

    for (std::uint32_t back = 1u; back <= kClassicNetMaxRedundantInputs && frame >= back; ++back) {
        const std::uint32_t prev_frame = frame - back;
        bool found = false;
        if (const FrameSlot* slot = find_frame_slot(prev_frame)) {
            for (const auto& ps : slot->slots) {
                if (ps.participant_id == local_participant_id_ && ps.confirmed) {
                    payload.redundant_history.push_back(ClassicFrameInputSample{prev_frame, ps.confirmed_buttons});
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            for (auto it = journal_.frames.rbegin(); it != journal_.frames.rend(); ++it) {
                if (it->frame == prev_frame) {
                    for (const auto& inp : it->inputs) {
                        if (inp.participant_id == local_participant_id_) {
                            payload.redundant_history.push_back(ClassicFrameInputSample{prev_frame, inp.buttons});
                            found = true;
                            break;
                        }
                    }
                    break;
                }
                if (it->frame < prev_frame) {
                    break;
                }
            }
        }
    }

    ClassicWirePacket packet{};
    packet.protocol_version = config_.protocol_version;
    packet.type = ClassicPacketType::frame_input;
    packet.session_id = session_id_;
    packet.packet_seq = next_packet_seq_++;
    packet.payload = encode_frame_input_payload(payload);
    return packet;
}

bool ClassicNetSession::submit_input_for_frame(
    std::uint32_t frame,
    std::uint8_t participant_id,
    ClientButtonSample buttons) {
    const ClassicParticipantSlot* participant = find_participant(participant_id);
    if (participant == nullptr || is_spectator_slot(*participant) || !is_valid_button_sample(buttons)) {
        return false;
    }
    return apply_confirmed_input(frame, participant_id, buttons);
}

bool ClassicNetSession::receive_packet(const ClassicWirePacket& packet) {
    if (packet.protocol_version != config_.protocol_version || packet.session_id != session_id_) {
        return false;
    }

    switch (packet.type) {
        case ClassicPacketType::frame_input: {
            ClassicFrameInputPayload payload{};
            if (!decode_frame_input_payload(packet.payload, payload)) {
                return false;
            }
            const ClassicParticipantSlot* participant = find_participant(payload.participant_id);
            if (participant == nullptr || is_spectator_slot(*participant)) {
                return false;
            }
            for (const auto& hist : payload.redundant_history) {
                if (!can_apply_confirmed_input(hist.frame, payload.participant_id, hist.buttons)) {
                    return false;
                }
            }
            if (!can_apply_confirmed_input(payload.frame, payload.participant_id, payload.buttons)) {
                return false;
            }
            for (const auto& hist : payload.redundant_history) {
                apply_confirmed_input(hist.frame, payload.participant_id, hist.buttons);
            }
            return apply_confirmed_input(payload.frame, payload.participant_id, payload.buttons);
        }

        case ClassicPacketType::frame_bundle: {
            ClassicFrameBundlePayload payload{};
            if (!decode_frame_bundle_payload(packet.payload, payload) || !payload.authoritative_confirm) {
                return false;
            }
            for (const auto& entry : payload.inputs) {
                const ClassicParticipantSlot* p = find_participant(entry.participant_id);
                if (p == nullptr || is_spectator_slot(*p) || !is_valid_button_sample(entry.buttons)) {
                    return false;
                }
                if (!can_apply_confirmed_input(payload.frame, entry.participant_id, entry.buttons)) {
                    return false;
                }
            }
            for (const auto& entry : payload.inputs) {
                apply_confirmed_input(payload.frame, entry.participant_id, entry.buttons);
            }
            return true;
        }

        case ClassicPacketType::state_hash_report: {
            ClassicStateHashReportPayload payload{};
            if (!decode_state_hash_report_payload(packet.payload, payload)) {
                return false;
            }
            if (find_participant(payload.participant_id) == nullptr) {
                return false;
            }
            check_and_record_remote_hash(payload.frame, payload.participant_id, payload.state_hash_crc32);
            return true;
        }

        case ClassicPacketType::desync_alert: {
            ClassicDesyncAlertPayload payload{};
            if (!decode_desync_alert_payload(packet.payload, payload)) {
                return false;
            }
            if (find_participant(payload.reporting_participant_id) == nullptr ||
                find_participant(payload.offending_participant_id) == nullptr) {
                return false;
            }
            desync_info_.detected = true;
            desync_info_.frame = payload.frame;
            desync_info_.local_participant_id = local_participant_id_;
            desync_info_.remote_participant_id = payload.reporting_participant_id;
            desync_info_.local_hash_crc32 = payload.expected_hash_crc32;
            desync_info_.remote_hash_crc32 = payload.actual_hash_crc32;
            status_ = ClassicSessionStatus::desynced;
            return true;
        }

        case ClassicPacketType::disconnect_notice: {
            ClassicDisconnectNoticePayload payload{};
            if (!decode_disconnect_notice_payload(packet.payload, payload)) {
                return false;
            }
            ClassicParticipantSlot* participant = find_participant_mut(payload.participant_id);
            if (participant == nullptr) {
                return false;
            }
            participant->connected = false;
            participant->disconnected_at_frame = payload.at_frame;
            apply_disconnect_policy_status();
            return true;
        }

        case ClassicPacketType::catchup_request: {
            ClassicCatchupRequestPayload payload{};
            return decode_catchup_request_payload(packet.payload, payload) &&
                   find_participant(payload.participant_id) != nullptr;
        }

        case ClassicPacketType::catchup_snapshot: {
            ClassicCatchupSnapshotPayload payload{};
            if (!decode_catchup_snapshot_payload(packet.payload, payload)) {
                return false;
            }
            CatchupAssembly fresh{};
            const bool new_transfer = !catchup_assembly_.has_value() ||
                                      catchup_assembly_->transfer_id != payload.transfer_id;
            if (new_transfer) {
                fresh.transfer_id = payload.transfer_id;
                fresh.total_chunks = payload.total_chunks;
                fresh.base_frame = payload.base_frame;
                fresh.target_frame = payload.target_frame;
                fresh.snapshot_hash_crc32 = payload.snapshot_hash_crc32;
                fresh.chunks.resize(payload.total_chunks);
            }
            CatchupAssembly& assembly = new_transfer ? fresh : *catchup_assembly_;
            if (assembly.total_chunks != payload.total_chunks ||
                assembly.snapshot_hash_crc32 != payload.snapshot_hash_crc32 ||
                assembly.base_frame != payload.base_frame || assembly.target_frame != payload.target_frame) {
                return false;
            }
            const auto& previous = assembly.chunks[payload.chunk_index];
            if (previous.has_value()) {
                return *previous == payload.payload_bytes;
            }

            bool all_present = true;
            std::size_t total_bytes = 0u;
            for (std::size_t i = 0; i < assembly.chunks.size(); ++i) {
                if (i == payload.chunk_index) {
                    total_bytes += payload.payload_bytes.size();
                } else if (!assembly.chunks[i].has_value()) {
                    all_present = false;
                } else {
                    total_bytes += assembly.chunks[i]->size();
                }
            }
            if (total_bytes > kMaxJournalBytes) { return false; }

            if (all_present) {
                std::vector<std::uint8_t> combined;
                combined.reserve(total_bytes);
                for (std::size_t i = 0; i < assembly.chunks.size(); ++i) {
                    const auto& chunk = i == payload.chunk_index ? payload.payload_bytes : *assembly.chunks[i];
                    combined.insert(combined.end(), chunk.begin(), chunk.end());
                }
                const std::uint32_t actual_crc = classic_net_crc32(combined);
                if (actual_crc != assembly.snapshot_hash_crc32) { return false; }
                assembly.assembled_bytes = std::move(combined);
                assembly.complete = true;
                if (status_ != ClassicSessionStatus::desynced) {
                    status_ = ClassicSessionStatus::catching_up;
                }
            }
            assembly.chunks[payload.chunk_index] = std::move(payload.payload_bytes);
            if (new_transfer) { catchup_assembly_ = std::move(fresh); }
            return true;
        }

        case ClassicPacketType::ping: {
            ClassicPingPongPayload payload{};
            if (!decode_ping_pong_payload(packet.payload, payload)) {
                return false;
            }
            emit_packet(ClassicPacketType::pong, encode_ping_pong_payload(payload));
            return true;
        }

        case ClassicPacketType::pong: {
            ClassicPingPongPayload payload{};
            if (!decode_ping_pong_payload(packet.payload, payload)) {
                return false;
            }
            last_ping_rtt_ms_ = payload.timestamp_ms;
            return true;
        }

        case ClassicPacketType::hello_request: {
            ClassicHandshakeRequest tmp{};
            return decode_hello_request_payload(packet.payload, tmp);
        }
        case ClassicPacketType::hello_accept: {
            ClassicHelloAcceptPayload tmp{};
            return decode_hello_accept_payload(packet.payload, tmp);
        }
        case ClassicPacketType::hello_reject: {
            ClassicHelloRejectPayload tmp{};
            return decode_hello_reject_payload(packet.payload, tmp);
        }
        case ClassicPacketType::lobby_state: {
            ClassicLobbyStatePayload tmp{};
            return decode_lobby_state_payload(packet.payload, tmp);
        }
        case ClassicPacketType::ready_toggle: {
            ClassicReadyTogglePayload tmp{};
            return decode_ready_toggle_payload(packet.payload, tmp);
        }
        case ClassicPacketType::match_start: {
            ClassicMatchStartPayload tmp{};
            return decode_match_start_payload(packet.payload, tmp);
        }
    }
    return false;
}

ClassicWireDecodeResult ClassicNetSession::receive_wire_bytes(const std::uint8_t* data, std::size_t size) {
    ClassicWireDecodeResult result = decode_classic_wire_packet(data, size);
    if (!result.ok()) {
        return result;
    }
    if (!receive_packet(result.packet)) {
        result.status = ClassicWireStatus::malformed_payload;
        result.diagnostic = "packet rejected by session";
    }
    return result;
}

ClassicWireDecodeResult ClassicNetSession::receive_wire_bytes(const std::vector<std::uint8_t>& bytes) {
    return receive_wire_bytes(bytes.data(), bytes.size());
}

std::vector<ClassicWirePacket> ClassicNetSession::drain_outgoing_packets() {
    std::vector<ClassicWirePacket> drained;
    drained.swap(outgoing_);
    return drained;
}

bool ClassicNetSession::can_advance_confirmed_frame() const noexcept {
    if (local_catchup_input_end_.has_value()) { return false; }
    if (status_ == ClassicSessionStatus::desynced ||
        status_ == ClassicSessionStatus::finished ||
        status_ == ClassicSessionStatus::lobby_waiting || status_ == ClassicSessionStatus::catching_up) {
        return false;
    }
    if (any_active_player_disconnected() && config_.disconnect_policy == ClassicDisconnectPolicy::pause_match) {
        return false;
    }
    const FrameSlot* slot = find_frame_slot(confirmed_frame_);
    if (slot == nullptr) {
        return false;
    }
    return all_active_players_confirmed(*slot);
}

ClassicSessionStepOutcome ClassicNetSession::try_advance_lockstep(const ClassicSimulationAdapter& sim) {
    ClassicSessionStepOutcome out{};
    if (status_ == ClassicSessionStatus::lobby_waiting || status_ == ClassicSessionStatus::finished ||
        status_ == ClassicSessionStatus::catching_up || !sim.step_frame) {
        return out;
    }
    if (status_ == ClassicSessionStatus::desynced) {
        out.desynced = true;
        return out;
    }
    if (any_active_player_disconnected() && config_.disconnect_policy == ClassicDisconnectPolicy::pause_match) {
        status_ = ClassicSessionStatus::paused_disconnect;
        out.paused_disconnect = true;
        return out;
    }
    if (!can_advance_confirmed_frame()) {
        status_ = ClassicSessionStatus::paused_waiting_input;
        out.waiting_for_input = true;
        return out;
    }

    const std::uint32_t frame = confirmed_frame_;
    const FrameSlot* slot = find_frame_slot(frame);
    const std::vector<ClassicParticipantFrameInput> inputs = gather_confirmed_inputs(*slot);
    const ClassicCoopRoutingContext ctx = sim.routing_context ? sim.routing_context() : ClassicCoopRoutingContext{};
    const ClassicRoutedFrameInputs routed =
        route_classic_coop_inputs(frame, participants_, inputs, ctx, config_.captain_controls_team_menus);

    if (sim.step_frame) {
        sim.step_frame(frame, routed);
    }
    const std::uint32_t post_hash = sim.hash_state ? sim.hash_state() : 0u;
    confirmed_frame_ = frame + 1u;
    if (live_frame_ < confirmed_frame_) {
        live_frame_ = confirmed_frame_;
    }

    if (sim.save_state) {
        save_snapshot(confirmed_frame_, post_hash, sim.save_state());
    }
    commit_confirmed_frame_metadata(frame, inputs, post_hash);
    prune_confirmed_state(confirmed_frame_);

    status_ = desync_info_.detected ? ClassicSessionStatus::desynced : ClassicSessionStatus::running;
    out.advanced = true;
    out.frame_executed = frame;
    out.routed_inputs = routed;
    out.desynced = desync_info_.detected;
    return out;
}

ClassicSessionStepOutcome ClassicNetSession::step_rollback_frame(const ClassicSimulationAdapter& sim) {
    if (!config_.rollback_enabled || config_.max_rollback_frames == 0u) {
        return try_advance_lockstep(sim);
    }

    ClassicSessionStepOutcome out{};
    if (local_catchup_input_end_.has_value()) {
        out.waiting_for_input = true;
        return out;
    }
    if (status_ == ClassicSessionStatus::lobby_waiting || status_ == ClassicSessionStatus::finished ||
        status_ == ClassicSessionStatus::catching_up || !sim.step_frame || !sim.save_state || !sim.load_state) {
        return out;
    }
    if (status_ == ClassicSessionStatus::desynced) {
        out.desynced = true;
        return out;
    }
    if (any_active_player_disconnected() && config_.disconnect_policy == ClassicDisconnectPolicy::pause_match) {
        status_ = ClassicSessionStatus::paused_disconnect;
        out.paused_disconnect = true;
        return out;
    }

    // 1. Roll back and re-simulate if a remote confirmed input invalidated a prediction.
    if (pending_rollback_frame_.has_value()) {
        const std::uint32_t rb_frame = *pending_rollback_frame_;

        const SnapshotSlot* snap = find_snapshot(rb_frame);
        if (snap == nullptr) {
            for (auto it = snapshot_ring_.rbegin(); it != snapshot_ring_.rend(); ++it) {
                if (it->frame <= rb_frame) {
                    snap = &(*it);
                    break;
                }
            }
        }

        if (snap == nullptr || !sim.load_state(snap->state_bytes)) {
            status_ = ClassicSessionStatus::paused_waiting_input;
            out.waiting_for_input = true;
            return out;
        }
        pending_rollback_frame_.reset();
        {
            const std::uint32_t old_live = live_frame_;
            const std::uint32_t depth = (old_live > snap->frame) ? (old_live - snap->frame) : 0u;
            ++rollback_stats_.rollback_count;
            rollback_stats_.rolled_back_frames_total += depth;
            if (depth > rollback_stats_.max_rollback_depth) {
                rollback_stats_.max_rollback_depth = depth;
            }
            out.rolled_back = true;

            for (std::uint32_t f = snap->frame; f < old_live; ++f) {
                if (sim.save_state) {
                    const std::uint32_t pre_hash = sim.hash_state ? sim.hash_state() : 0u;
                    save_snapshot(f, pre_hash, sim.save_state());
                }
                FrameSlot& slot = ensure_frame_slot(f);
                std::vector<ClassicParticipantFrameInput> frame_inputs;
                for (const auto& p : participants_) {
                    if (is_spectator_slot(p)) {
                        continue;
                    }
                    ParticipantInputSlot* ps = nullptr;
                    for (auto& existing : slot.slots) {
                        if (existing.participant_id == p.participant_id) {
                            ps = &existing;
                            break;
                        }
                    }
                    if (ps == nullptr) {
                        slot.slots.push_back(ParticipantInputSlot{p.participant_id, false, false, {}, {}});
                        ps = &slot.slots.back();
                    }

                    ClientButtonSample buttons{};
                    if (ps->confirmed) {
                        buttons = ps->confirmed_buttons;
                    } else if (!p.connected && config_.disconnect_policy == ClassicDisconnectPolicy::neutral_fallback) {
                        buttons = ClientButtonSample{};
                    } else {
                        buttons = predict_input_for(p.participant_id, f);
                        ps->predicted = true;
                        ps->predicted_buttons = buttons;
                    }
                    frame_inputs.push_back(ClassicParticipantFrameInput{p.participant_id, buttons});
                }

                const ClassicCoopRoutingContext ctx =
                    sim.routing_context ? sim.routing_context() : ClassicCoopRoutingContext{};
                const ClassicRoutedFrameInputs routed = route_classic_coop_inputs(
                    f, participants_, frame_inputs, ctx, config_.captain_controls_team_menus);
                if (sim.step_frame) {
                    sim.step_frame(f, routed);
                }
                const std::uint32_t post_hash = sim.hash_state ? sim.hash_state() : 0u;
                if (sim.save_state) {
                    save_snapshot(f + 1u, post_hash, sim.save_state());
                }
                if (f == confirmed_frame_ && all_active_players_confirmed(slot)) {
                    confirmed_frame_ = f + 1u;
                    commit_confirmed_frame_metadata(f, gather_confirmed_inputs(slot), post_hash);
                }
            }
        }
    }

    // 2. Commit any previously predicted frames that have now become confirmed (prediction hits).
    while (confirmed_frame_ < live_frame_) {
        const FrameSlot* slot = find_frame_slot(confirmed_frame_);
        if (slot == nullptr || !all_active_players_confirmed(*slot)) {
            break;
        }
        const std::uint32_t next_frame = confirmed_frame_ + 1u;
        const SnapshotSlot* post_snap = find_snapshot(next_frame);
        const std::uint32_t post_hash = (post_snap != nullptr) ? post_snap->state_hash_crc32 : 0u;
        const std::vector<ClassicParticipantFrameInput> confirmed_inputs = gather_confirmed_inputs(*slot);
        const std::uint32_t committed_frame = confirmed_frame_;
        confirmed_frame_ = next_frame;
        commit_confirmed_frame_metadata(committed_frame, confirmed_inputs, post_hash);
    }

    if (desync_info_.detected) {
        status_ = ClassicSessionStatus::desynced;
        out.desynced = true;
        return out;
    }

    // 3. Enforce max rollback window before advancing live_frame_.
    if (live_frame_ - confirmed_frame_ >= config_.max_rollback_frames) {
        status_ = ClassicSessionStatus::paused_waiting_input;
        out.waiting_for_input = true;
        return out;
    }

    const std::uint32_t frame = live_frame_;
    if (sim.save_state) {
        const std::uint32_t pre_hash = sim.hash_state ? sim.hash_state() : 0u;
        save_snapshot(frame, pre_hash, sim.save_state());
    }

    FrameSlot& slot = ensure_frame_slot(frame);
    std::vector<ClassicParticipantFrameInput> frame_inputs;
    for (const auto& p : participants_) {
        if (is_spectator_slot(p)) {
            continue;
        }
        ParticipantInputSlot* ps = nullptr;
        for (auto& existing : slot.slots) {
            if (existing.participant_id == p.participant_id) {
                ps = &existing;
                break;
            }
        }
        if (ps == nullptr) {
            slot.slots.push_back(ParticipantInputSlot{p.participant_id, false, false, {}, {}});
            ps = &slot.slots.back();
        }

        ClientButtonSample buttons{};
        if (ps->confirmed) {
            buttons = ps->confirmed_buttons;
        } else if (!p.connected && config_.disconnect_policy == ClassicDisconnectPolicy::neutral_fallback) {
            buttons = ClientButtonSample{};
        } else {
            buttons = predict_input_for(p.participant_id, frame);
            ps->predicted = true;
            ps->predicted_buttons = buttons;
        }
        frame_inputs.push_back(ClassicParticipantFrameInput{p.participant_id, buttons});
    }

    const ClassicCoopRoutingContext ctx = sim.routing_context ? sim.routing_context() : ClassicCoopRoutingContext{};
    const ClassicRoutedFrameInputs routed =
        route_classic_coop_inputs(frame, participants_, frame_inputs, ctx, config_.captain_controls_team_menus);

    if (sim.step_frame) {
        sim.step_frame(frame, routed);
    }
    const std::uint32_t post_hash = sim.hash_state ? sim.hash_state() : 0u;
    live_frame_ = frame + 1u;

    if (sim.save_state) {
        save_snapshot(live_frame_, post_hash, sim.save_state());
    }
    if (frame == confirmed_frame_ && all_active_players_confirmed(slot)) {
        confirmed_frame_ = frame + 1u;
        commit_confirmed_frame_metadata(frame, gather_confirmed_inputs(slot), post_hash);
    }
    prune_confirmed_state(confirmed_frame_);

    status_ = desync_info_.detected ? ClassicSessionStatus::desynced : ClassicSessionStatus::running;
    out.advanced = true;
    out.frame_executed = frame;
    out.routed_inputs = routed;
    out.desynced = desync_info_.detected;
    return out;
}

bool ClassicNetSession::mark_participant_disconnected(std::uint8_t participant_id, std::uint8_t reason_code) {
    ClassicParticipantSlot* participant = find_participant_mut(participant_id);
    if (participant == nullptr) {
        return false;
    }
    participant->connected = false;
    participant->disconnected_at_frame = confirmed_frame_;
    emit_packet(
        ClassicPacketType::disconnect_notice,
        encode_disconnect_notice_payload(ClassicDisconnectNoticePayload{participant_id, confirmed_frame_, reason_code}));
    apply_disconnect_policy_status();
    return true;
}

bool ClassicNetSession::mark_participant_reconnected(std::uint8_t participant_id) {
    ClassicParticipantSlot* participant = find_participant_mut(participant_id);
    if (participant == nullptr) {
        return false;
    }
    participant->connected = true;
    apply_disconnect_policy_status();
    return true;
}

ClassicWirePacket ClassicNetSession::make_catchup_request(std::uint32_t from_frame) {
    ClassicWirePacket packet{};
    packet.protocol_version = config_.protocol_version;
    packet.type = ClassicPacketType::catchup_request;
    packet.session_id = session_id_;
    packet.packet_seq = next_packet_seq_++;
    packet.payload = encode_catchup_request_payload(ClassicCatchupRequestPayload{local_participant_id_, from_frame});
    return packet;
}

ClassicInputJournal ClassicNetSession::export_input_journal(
    std::uint32_t from_frame,
    std::vector<std::uint8_t> base_snapshot_bytes,
    std::uint32_t base_snapshot_hash_crc32) const {
    ClassicInputJournal exported{};
    exported.session_id = session_id_;
    exported.config = config_;
    exported.initial_state_hash_crc32 = initial_state_hash_crc32_;
    exported.base_frame = from_frame;
    exported.participants = participants_;

    if (!base_snapshot_bytes.empty()) {
        exported.base_snapshot_bytes = std::move(base_snapshot_bytes);
        exported.base_snapshot_hash_crc32 = base_snapshot_hash_crc32;
    } else if (from_frame == journal_.base_frame && !journal_.base_snapshot_bytes.empty()) {
        exported.base_snapshot_bytes = journal_.base_snapshot_bytes;
        exported.base_snapshot_hash_crc32 = journal_.base_snapshot_hash_crc32;
    } else if (const SnapshotSlot* snap = find_snapshot(from_frame)) {
        exported.base_snapshot_bytes = snap->state_bytes;
        exported.base_snapshot_hash_crc32 = snap->state_hash_crc32;
    } else {
        exported.base_snapshot_hash_crc32 = base_snapshot_hash_crc32;
    }

    for (const auto& entry : journal_.frames) {
        if (entry.frame >= from_frame) {
            exported.frames.push_back(entry);
        }
    }
    return exported;
}

std::vector<ClassicWirePacket> ClassicNetSession::build_catchup_packets(
    std::uint32_t from_frame,
    std::size_t max_chunk_bytes,
    std::vector<std::uint8_t> base_snapshot_bytes,
    std::uint32_t base_snapshot_hash_crc32) {
    const ClassicInputJournal exported =
        export_input_journal(from_frame, std::move(base_snapshot_bytes), base_snapshot_hash_crc32);
    const std::vector<std::uint8_t> serialized = serialize_input_journal(exported);
    const std::uint32_t transfer_hash = classic_net_crc32(serialized);

    const std::size_t chunk_limit = std::max<std::size_t>(
        1u, std::min<std::size_t>(max_chunk_bytes, kClassicNetMaxJournalChunkBytes));
    const std::size_t total_chunks_sz = std::max<std::size_t>(1u, (serialized.size() + chunk_limit - 1u) / chunk_limit);
    if (total_chunks_sz > std::numeric_limits<std::uint16_t>::max()) {
        throw std::length_error("catchup transfer exceeds the 16-bit chunk count");
    }
    const std::uint16_t total_chunks = static_cast<std::uint16_t>(total_chunks_sz);
    const std::uint32_t transfer_id = next_transfer_id_++;

    std::vector<ClassicWirePacket> packets;
    packets.reserve(total_chunks);

    for (std::uint16_t idx = 0; idx < total_chunks; ++idx) {
        const std::size_t offset = static_cast<std::size_t>(idx) * chunk_limit;
        const std::size_t len = (offset < serialized.size())
                                    ? std::min<std::size_t>(chunk_limit, serialized.size() - offset)
                                    : 0u;
        ClassicCatchupSnapshotPayload chunk{};
        chunk.transfer_id = transfer_id;
        chunk.chunk_index = idx;
        chunk.total_chunks = total_chunks;
        chunk.base_frame = from_frame;
        chunk.target_frame = confirmed_frame_;
        chunk.snapshot_hash_crc32 = transfer_hash;
        if (len > 0u) {
            chunk.payload_bytes.assign(serialized.begin() + static_cast<std::ptrdiff_t>(offset),
                                       serialized.begin() + static_cast<std::ptrdiff_t>(offset + len));
        }

        ClassicWirePacket packet{};
        packet.protocol_version = config_.protocol_version;
        packet.type = ClassicPacketType::catchup_snapshot;
        packet.session_id = session_id_;
        packet.packet_seq = next_packet_seq_++;
        packet.payload = encode_catchup_snapshot_payload(chunk);
        packets.push_back(std::move(packet));
    }

    // Inputs already queued beyond the confirmed snapshot are part of the delayed-input pipeline.
    // Send them with the transfer so a reconnect does not discard the host's outstanding samples.
    for (const auto& slot : frame_queue_) {
        if (slot.frame < confirmed_frame_) { continue; }
        ClassicFrameBundlePayload bundle{};
        bundle.frame = slot.frame;
        for (const auto& input : slot.slots) {
            if (input.confirmed) { bundle.inputs.push_back({input.participant_id, input.confirmed_buttons}); }
        }
        if (bundle.inputs.empty()) { continue; }
        ClassicWirePacket packet{};
        packet.protocol_version = config_.protocol_version;
        packet.type = ClassicPacketType::frame_bundle;
        packet.session_id = session_id_;
        packet.packet_seq = next_packet_seq_++;
        packet.payload = encode_frame_bundle_payload(bundle);
        packets.push_back(std::move(packet));
    }

    return packets;
}

bool ClassicNetSession::has_complete_catchup() const noexcept {
    return catchup_assembly_.has_value() && catchup_assembly_->complete;
}

ClassicCatchupApplyResult ClassicNetSession::apply_catchup_and_fast_forward(
    const ClassicSimulationAdapter& sim,
    std::uint32_t expected_final_hash_crc32) {
    ClassicCatchupApplyResult result{};
    if (!has_complete_catchup()) {
        result.diagnostic = "no complete catchup snapshot";
        return result;
    }

    ClassicInputJournal imported{};
    if (!deserialize_input_journal(catchup_assembly_->assembled_bytes, imported)) {
        result.diagnostic = "corrupt catchup journal";
        return result;
    }
    if (imported.session_id != session_id_ || !same_session_config(imported.config, config_) ||
        imported.base_frame != catchup_assembly_->base_frame ||
        imported.base_frame + imported.frames.size() != catchup_assembly_->target_frame ||
        std::none_of(imported.participants.begin(), imported.participants.end(), [&](const ClassicParticipantSlot& p) {
            return p.participant_id == local_participant_id_;
        })) {
        result.diagnostic = "catchup session, configuration, roster or frame mismatch";
        return result;
    }

    if (!sim.save_state || !sim.load_state || !sim.hash_state || !sim.step_frame) {
        result.diagnostic = "catchup requires save, load, hash and step callbacks";
        return result;
    }
    const auto previous_state = sim.save_state();
    if (!sim.load_state(imported.base_snapshot_bytes)) {
        sim.load_state(previous_state);
        result.diagnostic = "failed to load base snapshot";
        return result;
    }
    if (imported.base_snapshot_hash_crc32 != 0u && sim.hash_state() != imported.base_snapshot_hash_crc32) {
        sim.load_state(previous_state);
        result.diagnostic = "base snapshot state hash mismatch";
        return result;
    }

    std::uint32_t current_frame = imported.base_frame;
    std::uint32_t applied = 0u;
    for (const auto& entry : imported.frames) {
        auto frame_participants = imported.participants;
        for (std::size_t i = 0; i < frame_participants.size(); ++i) {
            frame_participants[i].connected = (entry.connected_participant_mask & (1u << i)) != 0u;
        }
        const ClassicCoopRoutingContext ctx =
            sim.routing_context ? sim.routing_context() : ClassicCoopRoutingContext{};
        const ClassicRoutedFrameInputs routed = route_classic_coop_inputs(
            entry.frame, frame_participants, entry.inputs, ctx, config_.captain_controls_team_menus);
        if (sim.step_frame) {
            sim.step_frame(entry.frame, routed);
        }
        ++applied;
        current_frame = entry.frame + 1u;
    }

    const std::uint32_t final_hash = sim.hash_state ? sim.hash_state() : 0u;
    if (expected_final_hash_crc32 != 0u && final_hash != expected_final_hash_crc32) {
        const bool restored = sim.load_state(previous_state);
        result.applied_frames = applied;
        result.final_frame = current_frame;
        result.final_hash_crc32 = final_hash;
        result.diagnostic = restored ? "final state hash mismatch after catchup" :
                                       "final state hash mismatch; previous simulation state could not be restored";
        return result;
    }

    participants_ = imported.participants;
    initial_state_hash_crc32_ = imported.initial_state_hash_crc32;
    journal_ = std::move(imported);
    confirmed_frame_ = current_frame;
    live_frame_ = current_frame;
    next_local_input_frame_ = current_frame;
    local_catchup_input_end_ = current_frame + config_.input_delay_frames;
    frame_queue_.erase(std::remove_if(frame_queue_.begin(), frame_queue_.end(),
        [current_frame](const FrameSlot& slot) { return slot.frame < current_frame; }), frame_queue_.end());
    advance_local_catchup_cursor();
    if (is_spectator_slot(*find_participant(local_participant_id_))) {
        local_catchup_input_end_.reset();
    } else if (local_catchup_input_end_.has_value()) {
        // Also queue the ordinary F+delay sample before unpausing, so normal sampling can
        // resume on the following frame without opening another hole in the pipeline.
        ++*local_catchup_input_end_;
    }
    snapshot_ring_.clear();
    hash_records_.clear();
    last_verified_hash_frame_ = 0u;
    desync_info_ = ClassicDesyncInfo{};
    pending_rollback_frame_.reset();
    catchup_assembly_.reset();
    if (sim.save_state) {
        save_snapshot(confirmed_frame_, final_hash, sim.save_state());
    }
    status_ = ClassicSessionStatus::running;
    apply_disconnect_policy_status();

    result.ok = true;
    result.applied_frames = applied;
    result.final_frame = current_frame;
    result.final_hash_crc32 = final_hash;
    return result;
}

bool ClassicNetSession::record_local_state_hash(
    std::uint32_t checkpoint_frame,
    std::uint32_t state_hash_crc32,
    bool emit_packet_flag) {
    FrameHashRecord* record = nullptr;
    for (auto& existing : hash_records_) {
        if (existing.frame == checkpoint_frame) {
            record = &existing;
            break;
        }
    }
    if (record == nullptr) {
        hash_records_.push_back(FrameHashRecord{checkpoint_frame, std::nullopt, {}});
        record = &hash_records_.back();
    }
    record->local_hash = state_hash_crc32;

    if (emit_packet_flag) {
        emit_packet(
            ClassicPacketType::state_hash_report,
            encode_state_hash_report_payload(
                ClassicStateHashReportPayload{checkpoint_frame, local_participant_id_, state_hash_crc32}));
    }

    for (const auto& [remote_id, remote_hash] : record->remote_hashes) {
        if (remote_hash != state_hash_crc32) {
            desync_info_.detected = true;
            desync_info_.frame = checkpoint_frame;
            desync_info_.local_participant_id = local_participant_id_;
            desync_info_.remote_participant_id = remote_id;
            desync_info_.local_hash_crc32 = state_hash_crc32;
            desync_info_.remote_hash_crc32 = remote_hash;
            status_ = ClassicSessionStatus::desynced;
            emit_packet(
                ClassicPacketType::desync_alert,
                encode_desync_alert_payload(ClassicDesyncAlertPayload{
                    checkpoint_frame,
                    local_participant_id_,
                    remote_id,
                    state_hash_crc32,
                    remote_hash}));
            return false;
        }
        if (checkpoint_frame > last_verified_hash_frame_) {
            last_verified_hash_frame_ = checkpoint_frame;
        }
    }
    return true;
}

std::optional<std::uint32_t> ClassicNetSession::local_state_hash(std::uint32_t checkpoint_frame) const noexcept {
    for (const auto& rec : hash_records_) {
        if (rec.frame == checkpoint_frame) {
            return rec.local_hash;
        }
    }
    return std::nullopt;
}

const ClassicParticipantSlot* ClassicNetSession::find_participant(std::uint8_t participant_id) const noexcept {
    for (const auto& p : participants_) {
        if (p.participant_id == participant_id) {
            return &p;
        }
    }
    return nullptr;
}

ClassicParticipantSlot* ClassicNetSession::find_participant_mut(std::uint8_t participant_id) noexcept {
    for (auto& p : participants_) {
        if (p.participant_id == participant_id) {
            return &p;
        }
    }
    return nullptr;
}

ClassicNetSession::FrameSlot& ClassicNetSession::ensure_frame_slot(std::uint32_t frame) {
    for (auto& slot : frame_queue_) {
        if (slot.frame == frame) {
            return slot;
        }
    }
    auto pos = std::lower_bound(
        frame_queue_.begin(), frame_queue_.end(), frame,
        [](const FrameSlot& slot, std::uint32_t target) { return slot.frame < target; });
    return *frame_queue_.emplace(pos, FrameSlot{frame, {}});
}

const ClassicNetSession::FrameSlot* ClassicNetSession::find_frame_slot(std::uint32_t frame) const noexcept {
    for (const auto& slot : frame_queue_) {
        if (slot.frame == frame) {
            return &slot;
        }
    }
    return nullptr;
}

bool ClassicNetSession::all_active_players_confirmed(const FrameSlot& slot) const noexcept {
    for (const auto& p : participants_) {
        if (is_spectator_slot(p)) {
            continue;
        }
        if (!p.connected && config_.disconnect_policy == ClassicDisconnectPolicy::neutral_fallback) {
            continue;
        }
        bool found_confirmed = false;
        for (const auto& ps : slot.slots) {
            if (ps.participant_id == p.participant_id && ps.confirmed) {
                found_confirmed = true;
                break;
            }
        }
        if (!found_confirmed) {
            return false;
        }
    }
    return true;
}

bool ClassicNetSession::any_active_player_disconnected() const noexcept {
    for (const auto& p : participants_) {
        if (!is_spectator_slot(p) && !p.connected) {
            return true;
        }
    }
    return false;
}

void ClassicNetSession::advance_local_catchup_cursor() noexcept {
    while (local_catchup_input_end_.has_value() && next_local_input_frame_ < *local_catchup_input_end_) {
        bool already_confirmed = next_local_input_frame_ < confirmed_frame_;
        if (const FrameSlot* slot = find_frame_slot(next_local_input_frame_)) {
            for (const auto& entry : slot->slots) {
                if (entry.participant_id == local_participant_id_ && entry.confirmed) { already_confirmed = true; }
            }
        }
        if (!already_confirmed) { break; }
        ++next_local_input_frame_;
    }
    if (local_catchup_input_end_.has_value() && next_local_input_frame_ >= *local_catchup_input_end_) {
        local_catchup_input_end_.reset();
    }
}

ClientButtonSample ClassicNetSession::predict_input_for(
    std::uint8_t participant_id,
    std::uint32_t frame) const noexcept {
    // Packet arrival order is unrelated to simulation time. Never predict from a future input.
    for (auto it = frame_queue_.rbegin(); it != frame_queue_.rend(); ++it) {
        if (it->frame >= frame) { continue; }
        for (const auto& input : it->slots) {
            if (input.participant_id == participant_id && input.confirmed) {
                return ClientButtonSample{input.confirmed_buttons.held, 0u};
            }
        }
    }
    for (auto it = journal_.frames.rbegin(); it != journal_.frames.rend(); ++it) {
        if (it->frame >= frame) { continue; }
        for (const auto& input : it->inputs) {
            if (input.participant_id == participant_id) {
                return ClientButtonSample{input.buttons.held, 0u};
            }
        }
    }
    return ClientButtonSample{};
}

bool ClassicNetSession::can_apply_confirmed_input(
    std::uint32_t frame, std::uint8_t participant_id, ClientButtonSample buttons) const noexcept {
    if (!is_valid_button_sample(buttons) || frame == std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    if (frame < confirmed_frame_) {
        for (const auto& entry : journal_.frames) {
            if (entry.frame != frame) { continue; }
            for (const auto& input : entry.inputs) {
                if (input.participant_id == participant_id) {
                    return input.buttons.held == buttons.held && input.buttons.pressed == buttons.pressed;
                }
            }
        }
        return true; // Older than the imported journal; no retained input can be changed.
    }
    if (const FrameSlot* slot = find_frame_slot(frame)) {
        for (const auto& entry : slot->slots) {
            if (entry.participant_id == participant_id && entry.confirmed) {
                return entry.confirmed_buttons.held == buttons.held && entry.confirmed_buttons.pressed == buttons.pressed;
            }
        }
    }
    return true;
}

bool ClassicNetSession::apply_confirmed_input(
    std::uint32_t frame,
    std::uint8_t participant_id,
    ClientButtonSample buttons) {
    if (!can_apply_confirmed_input(frame, participant_id, buttons)) {
        return false;
    }
    if (frame < confirmed_frame_) {
        return true;
    }

    FrameSlot& slot = ensure_frame_slot(frame);
    ParticipantInputSlot* entry = nullptr;
    for (auto& ps : slot.slots) {
        if (ps.participant_id == participant_id) {
            entry = &ps;
            break;
        }
    }
    if (entry == nullptr) {
        slot.slots.push_back(ParticipantInputSlot{participant_id, false, false, {}, {}});
        entry = &slot.slots.back();
    }

    if (entry->confirmed) {
        return entry->confirmed_buttons.held == buttons.held &&
               entry->confirmed_buttons.pressed == buttons.pressed;
    }

    entry->confirmed = true;
    entry->confirmed_buttons = buttons;

    if (config_.rollback_enabled && frame < live_frame_) {
        if (entry->predicted &&
            entry->predicted_buttons.held == buttons.held &&
            entry->predicted_buttons.pressed == buttons.pressed) {
            ++rollback_stats_.prediction_hits;
        } else {
            if (!pending_rollback_frame_.has_value() || frame < *pending_rollback_frame_) {
                pending_rollback_frame_ = frame;
            }
        }
    }

    advance_local_catchup_cursor();
    return true;
}

void ClassicNetSession::save_snapshot(std::uint32_t frame, std::uint32_t hash, std::vector<std::uint8_t> bytes) {
    for (auto& snap : snapshot_ring_) {
        if (snap.frame == frame) {
            snap.state_hash_crc32 = hash;
            snap.state_bytes = std::move(bytes);
            return;
        }
    }
    auto pos = std::lower_bound(
        snapshot_ring_.begin(), snapshot_ring_.end(), frame,
        [](const SnapshotSlot& snap, std::uint32_t target) { return snap.frame < target; });
    snapshot_ring_.emplace(pos, SnapshotSlot{frame, hash, std::move(bytes)});
}

const ClassicNetSession::SnapshotSlot* ClassicNetSession::find_snapshot(std::uint32_t frame) const noexcept {
    for (const auto& snap : snapshot_ring_) {
        if (snap.frame == frame) {
            return &snap;
        }
    }
    return nullptr;
}

void ClassicNetSession::prune_confirmed_state(std::uint32_t up_to_frame) {
    const std::uint32_t keep_from = (up_to_frame > kClassicNetMaxRedundantInputs)
                                        ? (up_to_frame - kClassicNetMaxRedundantInputs)
                                        : 0u;
    frame_queue_.erase(
        std::remove_if(frame_queue_.begin(), frame_queue_.end(),
                       [keep_from](const FrameSlot& slot) { return slot.frame < keep_from; }),
        frame_queue_.end());

    const std::uint32_t snap_keep_from =
        (up_to_frame > config_.max_rollback_frames + 1u)
            ? (up_to_frame - config_.max_rollback_frames - 1u)
            : 0u;
    snapshot_ring_.erase(
        std::remove_if(snapshot_ring_.begin(), snapshot_ring_.end(),
                       [snap_keep_from](const SnapshotSlot& snap) { return snap.frame < snap_keep_from; }),
        snapshot_ring_.end());
}

void ClassicNetSession::commit_confirmed_frame_metadata(
    std::uint32_t frame,
    const std::vector<ClassicParticipantFrameInput>& inputs,
    std::uint32_t post_frame_hash) {
    std::uint16_t connection_mask = 0u;
    bool all_connected = true;
    for (std::size_t i = 0; i < participants_.size(); ++i) {
        if (participants_[i].connected) { connection_mask = static_cast<std::uint16_t>(connection_mask | (1u << i)); }
        else { all_connected = false; }
    }
    journal_.frames.push_back(ClassicFrameJournalEntry{frame, inputs,
        all_connected ? std::uint16_t{0xFFFFu} : connection_mask});
    const std::uint32_t completed_frame = frame + 1u;
    if (config_.hash_interval_frames > 0u && (completed_frame % config_.hash_interval_frames) == 0u) {
        record_local_state_hash(completed_frame, post_frame_hash, true);
    }
}

bool ClassicNetSession::check_and_record_remote_hash(
    std::uint32_t frame,
    std::uint8_t participant_id,
    std::uint32_t hash) {
    FrameHashRecord* record = nullptr;
    for (auto& existing : hash_records_) {
        if (existing.frame == frame) {
            record = &existing;
            break;
        }
    }
    if (record == nullptr) {
        hash_records_.push_back(FrameHashRecord{frame, std::nullopt, {}});
        record = &hash_records_.back();
    }

    bool updated = false;
    for (auto& [pid, existing_hash] : record->remote_hashes) {
        if (pid == participant_id) {
            existing_hash = hash;
            updated = true;
            break;
        }
    }
    if (!updated) {
        record->remote_hashes.emplace_back(participant_id, hash);
    }

    if (record->local_hash.has_value()) {
        if (*record->local_hash != hash) {
            desync_info_.detected = true;
            desync_info_.frame = frame;
            desync_info_.local_participant_id = local_participant_id_;
            desync_info_.remote_participant_id = participant_id;
            desync_info_.local_hash_crc32 = *record->local_hash;
            desync_info_.remote_hash_crc32 = hash;
            status_ = ClassicSessionStatus::desynced;
            emit_packet(
                ClassicPacketType::desync_alert,
                encode_desync_alert_payload(ClassicDesyncAlertPayload{
                    frame,
                    local_participant_id_,
                    participant_id,
                    *record->local_hash,
                    hash}));
            return false;
        }
        if (frame > last_verified_hash_frame_) {
            last_verified_hash_frame_ = frame;
        }
    }
    return true;
}

void ClassicNetSession::emit_packet(
    ClassicPacketType type,
    std::vector<std::uint8_t> payload,
    std::uint8_t flags) {
    ClassicWirePacket packet{};
    packet.protocol_version = config_.protocol_version;
    packet.type = type;
    packet.flags = flags;
    packet.session_id = session_id_;
    packet.packet_seq = next_packet_seq_++;
    packet.payload = std::move(payload);
    outgoing_.push_back(std::move(packet));
}

std::vector<ClassicParticipantFrameInput> ClassicNetSession::gather_confirmed_inputs(
    const FrameSlot& slot) const {
    std::vector<ClassicParticipantFrameInput> inputs;
    for (const auto& p : participants_) {
        if (is_spectator_slot(p)) {
            continue;
        }
        ClientButtonSample sample{};
        if (p.connected || config_.disconnect_policy != ClassicDisconnectPolicy::neutral_fallback) {
            for (const auto& ps : slot.slots) {
                if (ps.participant_id == p.participant_id && ps.confirmed) {
                    sample = ps.confirmed_buttons;
                    break;
                }
            }
        }
        inputs.push_back(ClassicParticipantFrameInput{p.participant_id, sample});
    }
    return inputs;
}

void ClassicNetSession::apply_disconnect_policy_status() noexcept {
    // Connection changes alter routing and neutral fallback for every speculative frame.
    // Recompute those states before they can be promoted to confirmed history.
    if (config_.rollback_enabled && config_.disconnect_policy == ClassicDisconnectPolicy::neutral_fallback &&
        confirmed_frame_ < live_frame_) {
        if (!pending_rollback_frame_.has_value() || confirmed_frame_ < *pending_rollback_frame_) {
            pending_rollback_frame_ = confirmed_frame_;
        }
    }
    if (status_ == ClassicSessionStatus::desynced ||
        status_ == ClassicSessionStatus::finished ||
        status_ == ClassicSessionStatus::catching_up ||
        status_ == ClassicSessionStatus::lobby_waiting) {
        return;
    }
    if (any_active_player_disconnected() && config_.disconnect_policy == ClassicDisconnectPolicy::pause_match) {
        status_ = ClassicSessionStatus::paused_disconnect;
    } else if (status_ == ClassicSessionStatus::paused_disconnect) {
        status_ = ClassicSessionStatus::running;
    }
}

} // namespace captain
