#include "captain/classic_agy_coop_participants.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace captain::agy {
namespace {
constexpr std::array<std::string_view, 5> role_names{
    "home_primary", "home_coop", "away_primary", "away_coop", "spectator"};
constexpr std::array<std::string_view, 3> connection_names{
    "connected", "disconnected", "reconnecting"};
constexpr std::array<std::string_view, 5> policy_names{
    "active_carrier_only", "ball_control_and_menus", "defense_only",
    "rotating_on_possession", "read_only_spectator"};

template<typename Enum, std::size_t N>
std::string_view enum_name(Enum value, const std::array<std::string_view, N>& names) noexcept {
    const auto index = static_cast<std::size_t>(value);
    return index < names.size() ? names[index] : std::string_view{};
}
template<typename Enum, std::size_t N>
bool parse_enum(std::string_view text, Enum& output, const std::array<std::string_view, N>& names) noexcept {
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (text == names[i]) { output = static_cast<Enum>(i); return true; }
    }
    return false;
}
bool report(CoopError* error, CoopErrorCode code = CoopErrorCode::None, std::string_view message = {}) {
    if (error != nullptr) { error->code = code; error->message.assign(message); }
    return code == CoopErrorCode::None;
}

// Advances by one Unicode scalar, rejecting overlongs and surrogate encodings.
bool next_scalar(std::string_view text, std::size_t& position, std::uint32_t& scalar) noexcept {
    if (position >= text.size()) { return false; }
    const auto lead = static_cast<std::uint8_t>(text[position++]);
    if (lead < 0x80u) { scalar = lead; return true; }
    unsigned continuation = 0;
    std::uint32_t minimum = 0;
    if (lead >= 0xc2u && lead <= 0xdfu) { continuation = 1; scalar = lead & 0x1fu; minimum = 0x80u; }
    else if (lead >= 0xe0u && lead <= 0xefu) { continuation = 2; scalar = lead & 0x0fu; minimum = 0x800u; }
    else if (lead >= 0xf0u && lead <= 0xf4u) { continuation = 3; scalar = lead & 0x07u; minimum = 0x10000u; }
    else { return false; }
    if (text.size() - position < continuation) { return false; }
    for (unsigned i = 0; i < continuation; ++i) {
        const auto byte = static_cast<std::uint8_t>(text[position++]);
        if ((byte & 0xc0u) != 0x80u) { return false; }
        scalar = (scalar << 6u) | (byte & 0x3fu);
    }
    return scalar >= minimum && scalar <= 0x10ffffu && !(scalar >= 0xd800u && scalar <= 0xdfffu);
}
bool unicode_whitespace(std::uint32_t scalar) noexcept {
    return scalar == 0x20u || scalar == 0xa0u || scalar == 0x1680u ||
           (scalar >= 0x2000u && scalar <= 0x200au) || scalar == 0x2028u ||
           scalar == 0x2029u || scalar == 0x202fu || scalar == 0x205fu || scalar == 0x3000u;
}
bool valid_utf8(std::string_view text) noexcept {
    std::size_t position = 0;
    std::uint32_t scalar = 0;
    while (position < text.size()) { if (!next_scalar(text, position, scalar)) { return false; } }
    return true;
}
bool same_team(ParticipantRole role, TeamSide side) noexcept {
    return (side == TeamSide::Home && is_home_role(role)) || (side == TeamSide::Away && is_away_role(role));
}
bool primary_role(ParticipantRole role) noexcept {
    return role == ParticipantRole::HomePrimary || role == ParticipantRole::AwayPrimary;
}
bool validate_entry(const ParticipantEntry& entry, CoopError* error) {
    if (entry.participant_id == 0u) { return report(error, CoopErrorCode::InvalidParticipantId, "Participant ID must be nonzero"); }
    if (!is_valid_utf8_display_name(entry.display_name)) { return report(error, CoopErrorCode::InvalidDisplayName, "Invalid UTF-8 display name"); }
    if (participant_role_to_string(entry.role).empty() || connection_state_to_string(entry.connection_state).empty() ||
        control_policy_to_string(entry.control_policy).empty()) {
        return report(error, CoopErrorCode::InvalidEnumValue, "Invalid participant enum value");
    }
    if (!is_role_policy_compatible(entry.role, entry.control_policy)) {
        return report(error, CoopErrorCode::InvalidRolePolicyCombination, "Role and control policy are incompatible");
    }
    return true;
}
bool validate_slot(const CoopSessionRoster& roster, ParticipantRole role, std::uint32_t ignore_id, CoopError* error) {
    if (is_spectator_role(role)) { return true; }
    const auto side = is_home_role(role) ? TeamSide::Home : TeamSide::Away;
    std::size_t count = 0;
    for (const auto& existing : roster.participants()) {
        if (existing.participant_id == ignore_id) { continue; }
        if (primary_role(role) && existing.role == role) {
            return report(error, CoopErrorCode::RoleSlotOccupied, "Primary slot is already occupied");
        }
        if (same_team(existing.role, side)) { ++count; }
    }
    if (count >= kMaxActivePlayersPerSide) { return report(error, CoopErrorCode::TeamSideFull, "Team has no active slot available"); }
    return true;
}
auto locate(std::vector<ParticipantEntry>& entries, std::uint32_t id) {
    return std::lower_bound(entries.begin(), entries.end(), id,
        [](const ParticipantEntry& entry, std::uint32_t value) { return entry.participant_id < value; });
}
bool missing(CoopError* error) { return report(error, CoopErrorCode::ParticipantNotFound, "Participant not found"); }
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8u; ++bit) { crc = (crc >> 1u) ^ ((crc & 1u) != 0u ? 0xedb88320u : 0u); }
    }
    return ~crc;
}
void append_u32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (unsigned i = 0; i < 4u; ++i) { bytes.push_back(static_cast<std::uint8_t>(value >> (8u * i))); }
}
std::uint32_t read_u32(const std::uint8_t* bytes) noexcept {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4u; ++i) { value |= static_cast<std::uint32_t>(bytes[i]) << (8u * i); }
    return value;
}
void append_utf8(std::string& output, std::uint32_t scalar) {
    if (scalar < 0x80u) { output.push_back(static_cast<char>(scalar)); }
    else if (scalar < 0x800u) {
        output.push_back(static_cast<char>(0xc0u | (scalar >> 6u)));
        output.push_back(static_cast<char>(0x80u | (scalar & 0x3fu)));
    } else if (scalar < 0x10000u) {
        output.push_back(static_cast<char>(0xe0u | (scalar >> 12u)));
        output.push_back(static_cast<char>(0x80u | ((scalar >> 6u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | (scalar & 0x3fu)));
    } else {
        output.push_back(static_cast<char>(0xf0u | (scalar >> 18u)));
        output.push_back(static_cast<char>(0x80u | ((scalar >> 12u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | ((scalar >> 6u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | (scalar & 0x3fu)));
    }
}
void append_json_string(std::string& output, std::string_view value) {
    output.push_back('"');
    for (const char byte : value) {
        if (byte == '"' || byte == '\\') { output.push_back('\\'); }
        output.push_back(byte);
    }
    output.push_back('"');
}

// Schema-specific, nonrecursive reader. No allocation based on untrusted counts;
// all decoded strings are bounded by the display-name byte limit.
class JsonReader {
public:
    explicit JsonReader(std::string_view text) noexcept : text_(text) {}
    bool take(char expected) noexcept {
        skip_space();
        if (position_ == text_.size() || text_[position_] != expected) { return false; }
        ++position_; return true;
    }
    bool done() noexcept { skip_space(); return position_ == text_.size(); }
    bool number(std::uint32_t& output) noexcept {
        skip_space();
        const auto start = position_;
        std::uint32_t value = 0;
        while (position_ < text_.size() && text_[position_] >= '0' && text_[position_] <= '9') {
            const auto digit = static_cast<std::uint32_t>(text_[position_] - '0');
            if (value > ((std::numeric_limits<std::uint32_t>::max)() - digit) / 10u) { return false; }
            value = value * 10u + digit; ++position_;
        }
        if (position_ == start || (position_ - start > 1u && text_[start] == '0')) { return false; }
        output = value; return true;
    }
    bool boolean(bool& output) noexcept {
        skip_space();
        if (text_.substr(position_, 4) == "true") { position_ += 4; output = true; return true; }
        if (text_.substr(position_, 5) == "false") { position_ += 5; output = false; return true; }
        return false;
    }
    bool string(std::string& output) {
        if (!take('"')) { return false; }
        output.clear();
        while (position_ < text_.size()) {
            const auto byte = static_cast<std::uint8_t>(text_[position_++]);
            if (byte == '"') { return valid_utf8(output); }
            if (byte < 0x20u) { return false; }
            if (byte != '\\') { output.push_back(static_cast<char>(byte)); }
            else {
                if (position_ == text_.size()) { return false; }
                const char escape = text_[position_++];
                switch (escape) {
                case '"': case '\\': case '/': output.push_back(escape); break;
                case 'b': output.push_back('\b'); break;
                case 'f': output.push_back('\f'); break;
                case 'n': output.push_back('\n'); break;
                case 'r': output.push_back('\r'); break;
                case 't': output.push_back('\t'); break;
                case 'u': {
                    std::uint32_t scalar = 0;
                    if (!hex4(scalar)) { return false; }
                    if (scalar >= 0xd800u && scalar <= 0xdbffu) {
                        if (text_.substr(position_, 2) != "\\u") { return false; }
                        position_ += 2;
                        std::uint32_t low = 0;
                        if (!hex4(low) || low < 0xdc00u || low > 0xdfffu) { return false; }
                        scalar = 0x10000u + ((scalar - 0xd800u) << 10u) + (low - 0xdc00u);
                    } else if (scalar >= 0xdc00u && scalar <= 0xdfffu) { return false; }
                    append_utf8(output, scalar); break;
                }
                default: return false;
                }
            }
            if (output.size() > kMaxDisplayNameBytes) { return false; }
        }
        return false;
    }
private:
    void skip_space() noexcept {
        while (position_ < text_.size()) {
            const char ch = text_[position_];
            if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') { break; }
            ++position_;
        }
    }
    bool hex4(std::uint32_t& output) noexcept {
        if (text_.size() - position_ < 4u) { return false; }
        output = 0;
        for (unsigned i = 0; i < 4u; ++i) {
            const char ch = text_[position_++];
            unsigned digit = 0;
            if (ch >= '0' && ch <= '9') { digit = static_cast<unsigned>(ch - '0'); }
            else if (ch >= 'a' && ch <= 'f') { digit = static_cast<unsigned>(ch - 'a') + 10u; }
            else if (ch >= 'A' && ch <= 'F') { digit = static_cast<unsigned>(ch - 'A') + 10u; }
            else { return false; }
            output = (output << 4u) | digit;
        }
        return true;
    }
    std::string_view text_;
    std::size_t position_ = 0;
};

bool read_json_entry(JsonReader& reader, ParticipantEntry& entry) {
    if (!reader.take('{')) { return false; }
    constexpr std::array<std::string_view, 6> keys{
        "participant_id", "display_name", "role", "connection_state", "control_policy", "ready"};
    unsigned seen = 0;
    do {
        std::string key, value;
        if (!reader.string(key) || !reader.take(':')) { return false; }
        const auto found = std::find(keys.begin(), keys.end(), key);
        if (found == keys.end()) { return false; }
        const auto index = static_cast<unsigned>(found - keys.begin());
        const unsigned bit = 1u << index;
        if ((seen & bit) != 0u) { return false; }
        seen |= bit;
        switch (index) {
        case 0: if (!reader.number(entry.participant_id)) { return false; } break;
        case 1: if (!reader.string(entry.display_name)) { return false; } break;
        case 2: if (!reader.string(value) || !parse_participant_role(value, entry.role)) { return false; } break;
        case 3: if (!reader.string(value) || !parse_connection_state(value, entry.connection_state)) { return false; } break;
        case 4: if (!reader.string(value) || !parse_control_policy(value, entry.control_policy)) { return false; } break;
        case 5: if (!reader.boolean(entry.ready)) { return false; } break;
        default: return false;
        }
        if (reader.take('}')) { return seen == 0x3fu; }
    } while (reader.take(','));
    return false;
}
bool read_json_participants(JsonReader& reader, CoopSessionRoster& roster) {
    if (!reader.take('[')) { return false; }
    if (reader.take(']')) { return true; }
    do {
        ParticipantEntry entry;
        if (roster.size() >= kMaxCoopParticipants || !read_json_entry(reader, entry) || !roster.add_participant(entry)) { return false; }
        if (reader.take(']')) { return true; }
    } while (reader.take(','));
    return false;
}
} // namespace

bool is_valid_utf8_display_name(std::string_view name) noexcept {
    if (name.empty() || name.size() > kMaxDisplayNameBytes) { return false; }
    bool visible = false;
    std::size_t position = 0;
    while (position < name.size()) {
        std::uint32_t scalar = 0;
        if (!next_scalar(name, position, scalar) || scalar < 0x20u || (scalar >= 0x7fu && scalar <= 0x9fu)) { return false; }
        visible = visible || !unicode_whitespace(scalar);
    }
    return visible;
}
bool is_role_policy_compatible(ParticipantRole role, ControlPolicy policy) noexcept {
    return !participant_role_to_string(role).empty() && !control_policy_to_string(policy).empty() &&
           (is_spectator_role(role) == (policy == ControlPolicy::ReadOnlySpectator));
}
bool is_spectator_role(ParticipantRole role) noexcept { return role == ParticipantRole::Spectator; }
bool is_home_role(ParticipantRole role) noexcept { return role == ParticipantRole::HomePrimary || role == ParticipantRole::HomeCoop; }
bool is_away_role(ParticipantRole role) noexcept { return role == ParticipantRole::AwayPrimary || role == ParticipantRole::AwayCoop; }
std::string_view participant_role_to_string(ParticipantRole role) noexcept { return enum_name(role, role_names); }
std::string_view connection_state_to_string(ConnectionState state) noexcept { return enum_name(state, connection_names); }
std::string_view control_policy_to_string(ControlPolicy policy) noexcept { return enum_name(policy, policy_names); }
bool parse_participant_role(std::string_view text, ParticipantRole& role) noexcept { return parse_enum(text, role, role_names); }
bool parse_connection_state(std::string_view text, ConnectionState& state) noexcept { return parse_enum(text, state, connection_names); }
bool parse_control_policy(std::string_view text, ControlPolicy& policy) noexcept { return parse_enum(text, policy, policy_names); }

bool CoopSessionRoster::add_participant(const ParticipantEntry& entry, CoopError* error) {
    if (!validate_entry(entry, error)) { return false; }
    const auto position = locate(participants_, entry.participant_id);
    if (position != participants_.end() && position->participant_id == entry.participant_id) {
        return report(error, CoopErrorCode::DuplicateParticipantId, "Participant ID already exists");
    }
    if (size() >= kMaxCoopParticipants) { return report(error, CoopErrorCode::RosterFull, "Roster is full"); }
    if (!validate_slot(*this, entry.role, 0, error)) { return false; }
    participants_.insert(position, entry);
    return report(error);
}
bool CoopSessionRoster::remove_participant(std::uint32_t id, CoopError* error) {
    const auto position = locate(participants_, id);
    if (position == participants_.end() || position->participant_id != id) { return missing(error); }
    participants_.erase(position); return report(error);
}
bool CoopSessionRoster::rename_participant(std::uint32_t id, std::string_view name, CoopError* error) {
    const auto position = locate(participants_, id);
    if (position == participants_.end() || position->participant_id != id) { return missing(error); }
    if (!is_valid_utf8_display_name(name)) { return report(error, CoopErrorCode::InvalidDisplayName, "Invalid UTF-8 display name"); }
    std::string replacement(name);
    position->display_name.swap(replacement);
    return report(error);
}
bool CoopSessionRoster::set_connection_state(std::uint32_t id, ConnectionState state, CoopError* error) {
    const auto position = locate(participants_, id);
    if (position == participants_.end() || position->participant_id != id) { return missing(error); }
    if (connection_state_to_string(state).empty()) { return report(error, CoopErrorCode::InvalidEnumValue, "Invalid connection state"); }
    if (position->connection_state != state) { position->connection_state = state; position->ready = false; }
    return report(error);
}
bool CoopSessionRoster::set_ready(std::uint32_t id, bool ready, CoopError* error) {
    const auto position = locate(participants_, id);
    if (position == participants_.end() || position->participant_id != id) { return missing(error); }
    position->ready = ready; return report(error);
}
bool CoopSessionRoster::set_control_policy(std::uint32_t id, ControlPolicy policy, CoopError* error) {
    const auto position = locate(participants_, id);
    if (position == participants_.end() || position->participant_id != id) { return missing(error); }
    if (control_policy_to_string(policy).empty()) { return report(error, CoopErrorCode::InvalidEnumValue, "Invalid control policy"); }
    if (!is_role_policy_compatible(position->role, policy)) {
        return report(error, CoopErrorCode::InvalidRolePolicyCombination, "Role and control policy are incompatible");
    }
    if (position->control_policy != policy) { position->control_policy = policy; position->ready = false; }
    return report(error);
}
bool CoopSessionRoster::request_role_change(std::uint32_t id, ParticipantRole role, ControlPolicy policy, CoopError* error) {
    const auto position = locate(participants_, id);
    if (position == participants_.end() || position->participant_id != id) { return missing(error); }
    if (participant_role_to_string(role).empty() || control_policy_to_string(policy).empty()) {
        return report(error, CoopErrorCode::InvalidEnumValue, "Invalid role or control policy");
    }
    if (!is_role_policy_compatible(role, policy)) {
        return report(error, CoopErrorCode::InvalidRolePolicyCombination, "Role and control policy are incompatible");
    }
    if (!validate_slot(*this, role, id, error)) { return false; }
    if (position->role != role || position->control_policy != policy) { position->ready = false; }
    position->role = role; position->control_policy = policy;
    return report(error);
}
bool CoopSessionRoster::request_role_swap(std::uint32_t a, std::uint32_t b, CoopError* error) {
    if (a == b) { return report(error, CoopErrorCode::InvalidRoleSwap, "Cannot swap a participant with itself"); }
    const auto first = locate(participants_, a);
    const auto second = locate(participants_, b);
    if (first == participants_.end() || first->participant_id != a || second == participants_.end() || second->participant_id != b) { return missing(error); }
    std::swap(first->role, second->role); std::swap(first->control_policy, second->control_policy);
    first->ready = false; second->ready = false;
    return report(error);
}
void CoopSessionRoster::clear() noexcept { participants_.clear(); }
const ParticipantEntry* CoopSessionRoster::find_participant(std::uint32_t id) const noexcept {
    const auto found = std::lower_bound(participants_.begin(), participants_.end(), id,
        [](const ParticipantEntry& entry, std::uint32_t value) { return entry.participant_id < value; });
    return found != participants_.end() && found->participant_id == id ? &*found : nullptr;
}
const ParticipantEntry* CoopSessionRoster::find_by_role(ParticipantRole role) const noexcept {
    for (const auto& entry : participants_) { if (entry.role == role) { return &entry; } }
    return nullptr;
}
std::size_t CoopSessionRoster::count_team_active(TeamSide side) const noexcept {
    std::size_t count = 0;
    for (const auto& entry : participants_) { if (same_team(entry.role, side)) { ++count; } }
    return count;
}
std::size_t CoopSessionRoster::count_connected_team_active(TeamSide side) const noexcept {
    std::size_t count = 0;
    for (const auto& entry : participants_) {
        if (same_team(entry.role, side) && entry.connection_state == ConnectionState::Connected) { ++count; }
    }
    return count;
}
std::size_t CoopSessionRoster::count_spectators() const noexcept {
    std::size_t count = 0;
    for (const auto& entry : participants_) { if (is_spectator_role(entry.role)) { ++count; } }
    return count;
}
ReadyCheckSummary CoopSessionRoster::ready_summary() const noexcept {
    ReadyCheckSummary summary;
    summary.total_participants = size();
    for (const auto& entry : participants_) {
        const bool connected = entry.connection_state == ConnectionState::Connected;
        if (is_spectator_role(entry.role)) {
            ++summary.spectators;
            if (connected) { ++summary.connected_spectators; }
        } else {
            ++summary.active_players;
            if (connected) {
                ++summary.connected_active_players;
                if (entry.ready) { ++summary.ready_connected_active_players; }
            }
        }
    }
    summary.all_ready = summary.active_players > 0u && summary.ready_connected_active_players == summary.active_players;
    return summary;
}
bool CoopSessionRoster::is_all_ready() const noexcept { return ready_summary().all_ready; }

ResolvedTeamInput resolve_team_input(const CoopSessionRoster& roster, const InputArbitrationContext& context,
                                    const std::vector<ParticipantFrameInput>& inputs) noexcept {
    ResolvedTeamInput result;
    if (context.team != TeamSide::Home && context.team != TeamSide::Away) { return result; }
    const auto primary = roster.find_by_role(context.team == TeamSide::Home ? ParticipantRole::HomePrimary : ParticipantRole::AwayPrimary);
    result.failover_active = roster.count_team_active(context.team) > 0u &&
        (primary == nullptr || primary->connection_state != ConnectionState::Connected);
    std::array<const ParticipantEntry*, kMaxActivePlayersPerSide> eligible{};
    std::size_t count = 0;
    bool rotating = false;
    for (const auto& entry : roster.participants()) {
        if (!same_team(entry.role, context.team) || entry.connection_state != ConnectionState::Connected) { continue; }
        const auto policy = entry.control_policy;
        const bool admitted = context.has_human_defense_prompt ? policy == ControlPolicy::DefenseOnly :
            (context.is_menu_open ? policy == ControlPolicy::BallControlAndMenus : policy != ControlPolicy::DefenseOnly);
        if (!admitted) { continue; }
        eligible[count++] = &entry;
        rotating = rotating || policy == ControlPolicy::RotatingOnPossession;
    }
    if (count == 0u) { return result; }
    for (std::size_t i = 0; i < count; ++i) {
        if (eligible[i] == primary) { std::rotate(eligible.begin(), eligible.begin() + i, eligible.begin() + i + 1u); break; }
    }
    const auto index = rotating && !context.is_menu_open && !context.has_human_defense_prompt ?
        static_cast<std::size_t>(context.possession_change_counter) % count : 0u;
    result.controlling_participant_id = eligible[index]->participant_id;
    result.source = InputSourceKind::Participant;
    for (const auto& input : inputs) {
        if (input.participant_id == result.controlling_participant_id) { result.buttons = input.buttons; break; }
    }
    return result;
}

std::vector<std::uint8_t> serialize_roster_binary(const CoopSessionRoster& roster) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(12u + roster.size() * (9u + kMaxDisplayNameBytes));
    for (const char byte : kCoopSnapshotBinaryMagic) { bytes.push_back(static_cast<std::uint8_t>(byte)); }
    bytes.push_back(static_cast<std::uint8_t>(kCoopSnapshotVersion));
    bytes.push_back(static_cast<std::uint8_t>(kCoopSnapshotVersion >> 8u));
    bytes.push_back(static_cast<std::uint8_t>(roster.size())); bytes.push_back(0);
    for (const auto& entry : roster.participants()) {
        append_u32(bytes, entry.participant_id);
        bytes.push_back(static_cast<std::uint8_t>(entry.role));
        bytes.push_back(static_cast<std::uint8_t>(entry.connection_state));
        bytes.push_back(static_cast<std::uint8_t>(entry.control_policy));
        bytes.push_back(entry.ready ? 1u : 0u);
        bytes.push_back(static_cast<std::uint8_t>(entry.display_name.size()));
        for (const char byte : entry.display_name) { bytes.push_back(static_cast<std::uint8_t>(byte)); }
    }
    append_u32(bytes, crc32(bytes.data(), bytes.size()));
    return bytes;
}
bool deserialize_roster_binary(const std::uint8_t* data, std::size_t size, CoopSessionRoster& output, CoopError* error) {
    const auto malformed = [error]() { return report(error, CoopErrorCode::MalformedBinarySnapshot, "Malformed binary roster snapshot"); };
    constexpr std::size_t max_size = 12u + kMaxCoopParticipants * (9u + kMaxDisplayNameBytes);
    if (data == nullptr || size < 12u || size > max_size) { return malformed(); }
    for (std::size_t i = 0; i < kCoopSnapshotBinaryMagic.size(); ++i) {
        if (data[i] != static_cast<std::uint8_t>(kCoopSnapshotBinaryMagic[i])) { return malformed(); }
    }
    const auto version = static_cast<std::uint16_t>(static_cast<unsigned>(data[4]) | (static_cast<unsigned>(data[5]) << 8u));
    if (version != kCoopSnapshotVersion) { return report(error, CoopErrorCode::SnapshotVersionMismatch, "Unsupported roster snapshot version"); }
    if (data[6] > kMaxCoopParticipants || data[7] != 0u) { return malformed(); }
    const auto end = size - 4u;
    if (crc32(data, end) != read_u32(data + end)) { return report(error, CoopErrorCode::SnapshotChecksumMismatch, "Roster checksum mismatch"); }
    CoopSessionRoster candidate;
    std::size_t position = 8;
    std::uint32_t previous_id = 0;
    for (unsigned i = 0; i < data[6]; ++i) {
        if (end - position < 9u) { return malformed(); }
        ParticipantEntry entry;
        entry.participant_id = read_u32(data + position); position += 4;
        entry.role = static_cast<ParticipantRole>(data[position++]);
        entry.connection_state = static_cast<ConnectionState>(data[position++]);
        entry.control_policy = static_cast<ControlPolicy>(data[position++]);
        const auto ready = data[position++];
        const auto length = static_cast<std::size_t>(data[position++]);
        if (ready > 1u || length == 0u || length > kMaxDisplayNameBytes || length > end - position || entry.participant_id <= previous_id) { return malformed(); }
        entry.ready = ready != 0u;
        entry.display_name.assign(reinterpret_cast<const char*>(data + position), length);
        position += length; previous_id = entry.participant_id;
        if (!candidate.add_participant(entry, error)) { return false; }
    }
    if (position != end) { return malformed(); }
    output = std::move(candidate);
    return report(error);
}
bool deserialize_roster_binary(const std::vector<std::uint8_t>& bytes, CoopSessionRoster& output, CoopError* error) {
    return deserialize_roster_binary(bytes.data(), bytes.size(), output, error);
}

std::string serialize_roster_json(const CoopSessionRoster& roster) {
    std::string json = "{\"version\":" + std::to_string(kCoopSnapshotVersion) + ",\"participants\":[";
    bool first = true;
    for (const auto& entry : roster.participants()) {
        if (!first) { json.push_back(','); }
        first = false;
        json += "{\"participant_id\":" + std::to_string(entry.participant_id) + ",\"display_name\":";
        append_json_string(json, entry.display_name);
        json += ",\"role\":"; append_json_string(json, participant_role_to_string(entry.role));
        json += ",\"connection_state\":"; append_json_string(json, connection_state_to_string(entry.connection_state));
        json += ",\"control_policy\":"; append_json_string(json, control_policy_to_string(entry.control_policy));
        json += entry.ready ? ",\"ready\":true}" : ",\"ready\":false}";
    }
    json += "]}";
    return json;
}
bool deserialize_roster_json(std::string_view json, CoopSessionRoster& output, CoopError* error) {
    const auto malformed = [error]() { return report(error, CoopErrorCode::MalformedJsonSnapshot, "Malformed JSON roster snapshot"); };
    JsonReader reader(json);
    if (!reader.take('{')) { return malformed(); }
    unsigned seen = 0;
    std::uint32_t version = 0;
    CoopSessionRoster candidate;
    do {
        std::string key;
        if (!reader.string(key) || !reader.take(':')) { return malformed(); }
        if (key == "version" && (seen & 1u) == 0u) {
            seen |= 1u;
            if (!reader.number(version)) { return malformed(); }
        } else if (key == "participants" && (seen & 2u) == 0u) {
            seen |= 2u;
            if (!read_json_participants(reader, candidate)) { return malformed(); }
        } else { return malformed(); }
        if (reader.take('}')) {
            if (seen != 3u || !reader.done()) { return malformed(); }
            if (version != kCoopSnapshotVersion) { return report(error, CoopErrorCode::SnapshotVersionMismatch, "Unsupported roster snapshot version"); }
            output = std::move(candidate); return report(error);
        }
    } while (reader.take(','));
    return malformed();
}
} // namespace captain::agy
