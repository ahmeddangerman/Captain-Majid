#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

inline constexpr std::size_t kMaxCoopParticipants = 8u;
// Up to four active teammates, with at most one primary (a primary is optional).
// Spectators share the eight-participant capacity. Disconnected slots stay reserved.
inline constexpr std::size_t kMaxActivePlayersPerSide = 4u;
inline constexpr std::size_t kMaxDisplayNameBytes = 64u;
inline constexpr std::uint16_t kCoopSnapshotVersion = 1u;
inline constexpr std::array<char, 4> kCoopSnapshotBinaryMagic{'C', 'M', 'J', 'C'};

enum class TeamSide : std::uint8_t {
    Home = 0,
    Away = 1
};

enum class ParticipantRole : std::uint8_t {
    HomePrimary = 0,
    HomeCoop = 1,
    AwayPrimary = 2,
    AwayCoop = 3,
    Spectator = 4
};

enum class ConnectionState : std::uint8_t {
    Connected = 0,
    Disconnected = 1,
    Reconnecting = 2
};

enum class ControlPolicy : std::uint8_t {
    // Field input, excluding explicit human-defense prompts and menus.
    ActiveCarrierOnly = 0,
    // Field and menu input, excluding explicit human-defense prompts.
    BallControlAndMenus = 1,
    // Explicit human-defense prompts only (takes precedence over an open menu).
    DefenseOnly = 2,
    // Field input; enables possession rotation over all eligible teammates.
    RotatingOnPossession = 3,
    ReadOnlySpectator = 4
};

enum class CoopErrorCode : std::uint8_t {
    None = 0,
    InvalidParticipantId = 1,
    DuplicateParticipantId = 2,
    ParticipantNotFound = 3,
    InvalidDisplayName = 4,
    RosterFull = 5,
    TeamSideFull = 6,
    RoleSlotOccupied = 7,
    InvalidRolePolicyCombination = 8,
    InvalidRoleSwap = 9,
    InvalidEnumValue = 10,
    MalformedBinarySnapshot = 11,
    SnapshotVersionMismatch = 12,
    SnapshotChecksumMismatch = 13,
    MalformedJsonSnapshot = 14
};

struct CoopError {
    CoopErrorCode code = CoopErrorCode::None;
    std::string message;

    [[nodiscard]] bool ok() const noexcept {
        return code == CoopErrorCode::None;
    }
};

struct ParticipantEntry {
    std::uint32_t participant_id = 0;
    std::string display_name;
    ParticipantRole role = ParticipantRole::Spectator;
    ConnectionState connection_state = ConnectionState::Connected;
    ControlPolicy control_policy = ControlPolicy::ReadOnlySpectator;
    bool ready = false;

    [[nodiscard]] bool operator==(const ParticipantEntry& other) const noexcept {
        return participant_id == other.participant_id &&
               display_name == other.display_name &&
               role == other.role &&
               connection_state == other.connection_state &&
               control_policy == other.control_policy &&
               ready == other.ready;
    }

    [[nodiscard]] bool operator!=(const ParticipantEntry& other) const noexcept {
        return !(*this == other);
    }
};

struct ReadyCheckSummary {
    std::size_t total_participants = 0;
    std::size_t active_players = 0;
    std::size_t connected_active_players = 0;
    std::size_t ready_connected_active_players = 0;
    std::size_t spectators = 0;
    std::size_t connected_spectators = 0;
    bool all_ready = false;
};

struct ParticipantFrameInput {
    std::uint32_t participant_id = 0;
    std::uint8_t buttons = 0;
};

struct InputArbitrationContext {
    TeamSide team = TeamSide::Home;
    bool is_menu_open = false;
    std::uint32_t possession_change_counter = 0;
    bool has_human_defense_prompt = false;
};

enum class InputSourceKind : std::uint8_t {
    Participant = 0,
    AiFallback = 1
};

struct ResolvedTeamInput {
    std::uint8_t buttons = 0;
    std::uint32_t controlling_participant_id = 0;
    InputSourceKind source = InputSourceKind::AiFallback;
    bool failover_active = false;

    [[nodiscard]] bool operator==(const ResolvedTeamInput& other) const noexcept {
        return buttons == other.buttons &&
               controlling_participant_id == other.controlling_participant_id &&
               source == other.source &&
               failover_active == other.failover_active;
    }

    [[nodiscard]] bool operator!=(const ResolvedTeamInput& other) const noexcept {
        return !(*this == other);
    }
};

// 1..64 UTF-8 bytes, no C0/C1 controls or invalid Unicode scalars, and at least
// one non-whitespace scalar. Names are preserved without trimming/normalizing.
[[nodiscard]] bool is_valid_utf8_display_name(std::string_view name) noexcept;
[[nodiscard]] bool is_role_policy_compatible(ParticipantRole role, ControlPolicy policy) noexcept;
[[nodiscard]] bool is_spectator_role(ParticipantRole role) noexcept;
[[nodiscard]] bool is_home_role(ParticipantRole role) noexcept;
[[nodiscard]] bool is_away_role(ParticipantRole role) noexcept;

[[nodiscard]] std::string_view participant_role_to_string(ParticipantRole role) noexcept;
[[nodiscard]] std::string_view connection_state_to_string(ConnectionState state) noexcept;
[[nodiscard]] std::string_view control_policy_to_string(ControlPolicy policy) noexcept;

[[nodiscard]] bool parse_participant_role(std::string_view text, ParticipantRole& out_role) noexcept;
[[nodiscard]] bool parse_connection_state(std::string_view text, ConnectionState& out_state) noexcept;
[[nodiscard]] bool parse_control_policy(std::string_view text, ControlPolicy& out_policy) noexcept;

class CoopSessionRoster {
public:
    CoopSessionRoster() = default;

    // All mutating methods are atomic on a false return; success clears out_error.
    // Only primary roles are exclusive; co-op and spectator roles may repeat.
    // Connection transitions and policy changes reset ready; no-op setters do not.
    bool add_participant(const ParticipantEntry& entry, CoopError* out_error = nullptr);
    bool remove_participant(std::uint32_t participant_id, CoopError* out_error = nullptr);
    bool rename_participant(std::uint32_t participant_id,
                            std::string_view new_display_name,
                            CoopError* out_error = nullptr);
    bool set_connection_state(std::uint32_t participant_id,
                              ConnectionState state,
                              CoopError* out_error = nullptr);
    bool set_ready(std::uint32_t participant_id,
                   bool ready,
                   CoopError* out_error = nullptr);
    bool set_control_policy(std::uint32_t participant_id,
                            ControlPolicy policy,
                            CoopError* out_error = nullptr);

    // Moves a single participant into a new role and control policy (e.g. Spectator -> HomeCoop).
    // Fails atomically if the target primary slot is occupied, team capacity would be exceeded,
    // or the role/policy combination is invalid. Resets ready=false on role change.
    bool request_role_change(std::uint32_t participant_id,
                             ParticipantRole new_role,
                             ControlPolicy new_policy,
                             CoopError* out_error = nullptr);

    // Atomically swaps the roles and control policies of two existing participants.
    // Resets ready=false for both participants on success.
    bool request_role_swap(std::uint32_t participant_a,
                           std::uint32_t participant_b,
                           CoopError* out_error = nullptr);

    void clear() noexcept;

    // Stored in deterministic ascending participant_id order.
    [[nodiscard]] const std::vector<ParticipantEntry>& participants() const noexcept {
        return participants_;
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return participants_.size();
    }

    [[nodiscard]] bool empty() const noexcept {
        return participants_.empty();
    }

    [[nodiscard]] const ParticipantEntry* find_participant(std::uint32_t participant_id) const noexcept;
    // For repeated roles, returns the lowest participant_id (regardless of connection).
    [[nodiscard]] const ParticipantEntry* find_by_role(ParticipantRole role) const noexcept;

    [[nodiscard]] std::size_t count_team_active(TeamSide side) const noexcept;
    [[nodiscard]] std::size_t count_connected_team_active(TeamSide side) const noexcept;
    [[nodiscard]] std::size_t count_spectators() const noexcept;

    // All active players must be connected and ready; spectators never gate readiness.
    // Empty and spectator-only rosters are not ready.
    [[nodiscard]] ReadyCheckSummary ready_summary() const noexcept;
    [[nodiscard]] bool is_all_ready() const noexcept;

    [[nodiscard]] bool operator==(const CoopSessionRoster& other) const noexcept {
        return participants_ == other.participants_;
    }

    [[nodiscard]] bool operator!=(const CoopSessionRoster& other) const noexcept {
        return !(*this == other);
    }

private:
    std::vector<ParticipantEntry> participants_;
};

// Pure, deterministic team input arbitration decoupled from footballer simulation state.
// - Spectators and opposing-team participants never affect the resolved input.
// - Disconnected/Reconnecting Primary hands off under the same eligibility/rotation
//   rules (failover_active=true), or falls back to AI (buttons=0) when no eligible
//   teammate is connected. Co-op-only teams use the same deterministic fallback.
// - Reconnecting the Primary cleanly restores its original slot and arbitration rules.
// - Duplicate participant_id entries in frame_inputs resolve deterministically via first match.
// - Policies gate eligibility as documented above; readiness is a lobby concern only.
// - Without rotation, an eligible primary wins, then the lowest eligible co-op ID.
// - A field-eligible RotatingOnPossession member enables counter % eligible_count
//   selection over primary-first, then ascending-ID connected eligible members.
// - Missing input for the selected participant is neutral, not a request to hand off.
// - failover_active means a nonempty team has no connected primary, even for AI.
// - Invalid teams resolve to the default AI/neutral value; masks are not combined.
[[nodiscard]] ResolvedTeamInput resolve_team_input(
    const CoopSessionRoster& roster,
    const InputArbitrationContext& context,
    const std::vector<ParticipantFrameInput>& frame_inputs) noexcept;

// Binary v1: CMJC, u16 LE version, u8 count, zero reserved byte; each entry is
// u32 LE ID, u8 role/connection/policy/ready, u8 UTF-8 byte length, name bytes;
// then CRC32/IEEE (LE) over all preceding bytes. IDs must be ascending on input.
// Readers are bounded, reject trailing bytes, and retain out_roster on failure.
[[nodiscard]] std::vector<std::uint8_t> serialize_roster_binary(const CoopSessionRoster& roster);
[[nodiscard]] bool deserialize_roster_binary(const std::uint8_t* data,
                                             std::size_t size,
                                             CoopSessionRoster& out_roster,
                                             CoopError* out_error = nullptr);
[[nodiscard]] bool deserialize_roster_binary(const std::vector<std::uint8_t>& bytes,
                                             CoopSessionRoster& out_roster,
                                             CoopError* out_error = nullptr);

// Canonical JSON: {"version":1,"participants":[{"participant_id":1,
// "display_name":"...","role":"home_primary","connection_state":"connected",
// "control_policy":"active_carrier_only","ready":false}]}. No whitespace emitted.
// String enum spellings are lowercase snake_case. Readers accept reordered keys
// and participants, JSON whitespace and Unicode escapes, but require every field
// exactly once and reject unknown fields, bad Unicode, numbers and trailing data.
// JSON parsing and enum parsers are atomic on failure.
[[nodiscard]] std::string serialize_roster_json(const CoopSessionRoster& roster);
[[nodiscard]] bool deserialize_roster_json(std::string_view json_text,
                                           CoopSessionRoster& out_roster,
                                           CoopError* out_error = nullptr);

}  // namespace captain::agy
