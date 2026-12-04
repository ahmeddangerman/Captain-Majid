#include "captain/classic_agy_coop_participants.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace captain::agy;

#define CHECK(condition) do { if (!(condition)) { \
    throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #condition); \
} } while (false)

ParticipantEntry member(std::uint32_t id, ParticipantRole role,
                        ControlPolicy policy = ControlPolicy::ActiveCarrierOnly) {
    return ParticipantEntry{id, "Player " + std::to_string(id), role,
                            ConnectionState::Connected,
                            role == ParticipantRole::Spectator ? ControlPolicy::ReadOnlySpectator : policy,
                            false};
}

CoopSessionRoster trio() {
    CoopSessionRoster roster;
    CHECK(roster.add_participant(member(30, ParticipantRole::HomePrimary)));
    CHECK(roster.add_participant(member(10, ParticipantRole::HomeCoop, ControlPolicy::BallControlAndMenus)));
    CHECK(roster.add_participant(member(20, ParticipantRole::HomeCoop, ControlPolicy::DefenseOnly)));
    return roster;
}

void expect_error(bool result, const CoopError& error, CoopErrorCode code) {
    CHECK(!result);
    CHECK(error.code == code);
    CHECK(!error.message.empty());
}

// Independent CRC fixture helper, also checked against the published CRC32 check value.
void fix_crc(std::vector<std::uint8_t>& bytes) {
    CHECK(bytes.size() >= 4u);
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i + 4u < bytes.size(); ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            crc = (crc >> 1u) ^ ((crc & 1u) != 0u ? 0xedb88320u : 0u);
        }
    }
    crc = ~crc;
    for (unsigned i = 0; i < 4u; ++i) {
        bytes[bytes.size() - 4u + i] = static_cast<std::uint8_t>(crc >> (8u * i));
    }
}

void shared_team_slots() {
    CoopSessionRoster roster;
    for (const auto id : {40u, 20u, 10u, 30u}) {
        CHECK(roster.add_participant(member(id, id == 40u ? ParticipantRole::HomePrimary : ParticipantRole::HomeCoop)));
    }
    CHECK(roster.count_team_active(TeamSide::Home) == 4u);
    CHECK(roster.find_by_role(ParticipantRole::HomeCoop)->participant_id == 10u);
    CHECK(roster.participants()[0].participant_id == 10u);
    CHECK(roster.participants()[3].participant_id == 40u);
    const auto before = roster;
    CoopError error;
    expect_error(roster.add_participant(member(50, ParticipantRole::HomeCoop), &error), error, CoopErrorCode::TeamSideFull);
    CHECK(roster == before);
    CHECK(roster.add_participant(member(50, ParticipantRole::AwayPrimary)));
    CHECK(roster.add_participant(member(60, ParticipantRole::AwayCoop)));
    CHECK(roster.add_participant(member(70, ParticipantRole::Spectator)));
    CHECK(roster.add_participant(member(80, ParticipantRole::Spectator)));
    CHECK(roster.size() == 8u);
    expect_error(roster.add_participant(member(90, ParticipantRole::Spectator), &error), error, CoopErrorCode::RosterFull);
    CHECK(roster.count_spectators() == 2u);
    CHECK(roster.count_team_active(static_cast<TeamSide>(2)) == 0u);
}

void display_name_validation() {
    for (const std::string name : {std::string("Majid"), std::string(u8"ماجد"),
                                   std::string(u8"翼"), std::string(u8"⚽😀"), std::string(64, 'x')}) {
        CHECK(is_valid_utf8_display_name(name));
    }
    const std::vector<std::string> invalid{
        "", " ", std::string(65, 'x'), "\tname", "name\n", std::string("a\0b", 3),
        std::string(1, '\x7f'), "\xc2\x85", "\xc0\xaf", "\xe0\x80\xaf", "\xed\xa0\x80",
        "\xf4\x90\x80\x80", "\xf5\x80\x80\x80", "\x80", "\xe2\x82", u8"　 "};
    for (const auto& name : invalid) { CHECK(!is_valid_utf8_display_name(name)); }
    auto roster = trio();
    const auto before = roster;
    CoopError error;
    expect_error(roster.rename_participant(10, invalid[4], &error), error, CoopErrorCode::InvalidDisplayName);
    CHECK(roster == before);
    CHECK(roster.rename_participant(10, u8"ماجد \"Captain\" \\"));
    CHECK(roster.find_participant(10)->display_name == u8"ماجد \"Captain\" \\");
    // A view into the existing string must remain safe during replacement.
    const auto view = std::string_view(roster.find_participant(10)->display_name).substr(0, 8);
    CHECK(roster.rename_participant(10, view));
    CHECK(roster.find_participant(10)->display_name == u8"ماجد");
}

void enum_validation_and_parsers() {
    for (unsigned value = 0; value < 5u; ++value) {
        const auto role = static_cast<ParticipantRole>(value);
        const auto policy = static_cast<ControlPolicy>(value);
        ParticipantRole parsed_role = ParticipantRole::Spectator;
        ControlPolicy parsed_policy = ControlPolicy::ReadOnlySpectator;
        CHECK(parse_participant_role(participant_role_to_string(role), parsed_role));
        CHECK(parsed_role == role);
        CHECK(parse_control_policy(control_policy_to_string(policy), parsed_policy));
        CHECK(parsed_policy == policy);
        for (unsigned p = 0; p < 5u; ++p) {
            CHECK(is_role_policy_compatible(role, static_cast<ControlPolicy>(p)) == ((value == 4u) == (p == 4u)));
        }
    }
    for (unsigned value = 0; value < 3u; ++value) {
        ConnectionState parsed = ConnectionState::Connected;
        CHECK(parse_connection_state(connection_state_to_string(static_cast<ConnectionState>(value)), parsed));
        CHECK(parsed == static_cast<ConnectionState>(value));
    }
    CHECK(participant_role_to_string(ParticipantRole::HomePrimary) == "home_primary");
    CHECK(control_policy_to_string(ControlPolicy::RotatingOnPossession) == "rotating_on_possession");
    ParticipantRole role = ParticipantRole::AwayPrimary;
    ControlPolicy policy = ControlPolicy::DefenseOnly;
    ConnectionState state = ConnectionState::Reconnecting;
    CHECK(!parse_participant_role("HomePrimary", role));
    CHECK(!parse_control_policy(" defense_only", policy));
    CHECK(!parse_connection_state("connected\n", state));
    CHECK(role == ParticipantRole::AwayPrimary && policy == ControlPolicy::DefenseOnly && state == ConnectionState::Reconnecting);
    CHECK(participant_role_to_string(static_cast<ParticipantRole>(255)).empty());
    CHECK(connection_state_to_string(static_cast<ConnectionState>(255)).empty());
    CHECK(control_policy_to_string(static_cast<ControlPolicy>(255)).empty());
    CHECK(!is_role_policy_compatible(static_cast<ParticipantRole>(255), policy));
    CHECK(!is_role_policy_compatible(role, static_cast<ControlPolicy>(255)));
    CHECK(is_home_role(ParticipantRole::HomeCoop) && is_away_role(ParticipantRole::AwayPrimary));
    CHECK(is_spectator_role(ParticipantRole::Spectator));
    CHECK(!is_home_role(static_cast<ParticipantRole>(255)));
    CHECK(!is_away_role(ParticipantRole::HomeCoop));
}

void mutations_are_atomic() {
    auto roster = trio();
    const auto before = roster;
    CoopError error;
    auto bad = member(0, ParticipantRole::Spectator);
    expect_error(roster.add_participant(bad, &error), error, CoopErrorCode::InvalidParticipantId);
    expect_error(roster.add_participant(member(10, ParticipantRole::AwayCoop), &error), error, CoopErrorCode::DuplicateParticipantId);
    expect_error(roster.add_participant(member(50, ParticipantRole::HomePrimary), &error), error, CoopErrorCode::RoleSlotOccupied);
    bad = member(50, ParticipantRole::Spectator);
    bad.role = static_cast<ParticipantRole>(255);
    expect_error(roster.add_participant(bad, &error), error, CoopErrorCode::InvalidEnumValue);
    bad = member(50, ParticipantRole::Spectator);
    bad.connection_state = static_cast<ConnectionState>(255);
    expect_error(roster.add_participant(bad, &error), error, CoopErrorCode::InvalidEnumValue);
    bad = member(50, ParticipantRole::Spectator);
    bad.control_policy = ControlPolicy::ActiveCarrierOnly;
    expect_error(roster.add_participant(bad, &error), error, CoopErrorCode::InvalidRolePolicyCombination);
    expect_error(roster.set_connection_state(10, static_cast<ConnectionState>(255), &error), error, CoopErrorCode::InvalidEnumValue);
    expect_error(roster.set_control_policy(10, ControlPolicy::ReadOnlySpectator, &error), error, CoopErrorCode::InvalidRolePolicyCombination);
    expect_error(roster.set_control_policy(10, static_cast<ControlPolicy>(255), &error), error, CoopErrorCode::InvalidEnumValue);
    expect_error(roster.remove_participant(999, &error), error, CoopErrorCode::ParticipantNotFound);
    expect_error(roster.rename_participant(999, "ok", &error), error, CoopErrorCode::ParticipantNotFound);
    expect_error(roster.set_ready(999, true, &error), error, CoopErrorCode::ParticipantNotFound);
    expect_error(roster.set_connection_state(999, ConnectionState::Connected, &error), error, CoopErrorCode::ParticipantNotFound);
    expect_error(roster.set_control_policy(999, ControlPolicy::DefenseOnly, &error), error, CoopErrorCode::ParticipantNotFound);
    CHECK(roster == before);
    CHECK(roster.remove_participant(20, &error));
    CHECK(error.ok() && error.message.empty());
    CHECK(roster.find_participant(20) == nullptr);
    CHECK(roster.find_by_role(ParticipantRole::AwayPrimary) == nullptr);
    roster.clear();
    CHECK(roster.empty() && !roster.is_all_ready());
}

void role_changes_and_swaps() {
    auto roster = trio();
    CHECK(roster.add_participant(member(40, ParticipantRole::Spectator)));
    CHECK(roster.set_ready(40, true));
    CHECK(roster.request_role_change(40, ParticipantRole::HomeCoop, ControlPolicy::RotatingOnPossession));
    CHECK(!roster.find_participant(40)->ready);
    auto before = roster;
    CoopError error;
    expect_error(roster.request_role_change(10, ParticipantRole::HomePrimary, ControlPolicy::ActiveCarrierOnly, &error), error, CoopErrorCode::RoleSlotOccupied);
    expect_error(roster.request_role_change(10, ParticipantRole::Spectator, ControlPolicy::ActiveCarrierOnly, &error), error, CoopErrorCode::InvalidRolePolicyCombination);
    expect_error(roster.request_role_change(10, static_cast<ParticipantRole>(255), ControlPolicy::ActiveCarrierOnly, &error), error, CoopErrorCode::InvalidEnumValue);
    expect_error(roster.request_role_change(999, ParticipantRole::Spectator, ControlPolicy::ReadOnlySpectator, &error), error, CoopErrorCode::ParticipantNotFound);
    CHECK(roster == before);
    CHECK(roster.add_participant(member(50, ParticipantRole::Spectator)));
    before = roster;
    expect_error(roster.request_role_change(50, ParticipantRole::HomeCoop, ControlPolicy::ActiveCarrierOnly, &error), error, CoopErrorCode::TeamSideFull);
    CHECK(roster == before);
    CHECK(roster.set_ready(30, true));
    CHECK(roster.set_ready(50, true));
    CHECK(roster.set_connection_state(50, ConnectionState::Disconnected));
    CHECK(roster.request_role_swap(30, 50));
    CHECK(roster.find_participant(50)->role == ParticipantRole::HomePrimary);
    CHECK(roster.find_participant(50)->connection_state == ConnectionState::Disconnected);
    CHECK(roster.find_participant(30)->role == ParticipantRole::Spectator);
    CHECK(roster.find_participant(30)->control_policy == ControlPolicy::ReadOnlySpectator);
    CHECK(!roster.find_participant(30)->ready && !roster.find_participant(50)->ready);
    before = roster;
    expect_error(roster.request_role_swap(10, 10, &error), error, CoopErrorCode::InvalidRoleSwap);
    expect_error(roster.request_role_swap(10, 999, &error), error, CoopErrorCode::ParticipantNotFound);
    CHECK(roster == before);
    CHECK(roster.request_role_change(50, ParticipantRole::AwayPrimary, ControlPolicy::BallControlAndMenus));
    CHECK(roster.count_team_active(TeamSide::Home) == 3u && roster.count_team_active(TeamSide::Away) == 1u);
    CHECK(roster.request_role_swap(10, 20));
    CHECK(roster.find_participant(10)->control_policy == ControlPolicy::DefenseOnly);
}

void readiness_and_connection_transitions() {
    CoopSessionRoster roster;
    CHECK(!roster.ready_summary().all_ready);
    CHECK(roster.add_participant(member(90, ParticipantRole::Spectator)));
    CHECK(!roster.is_all_ready());
    CHECK(roster.add_participant(member(30, ParticipantRole::HomePrimary)));
    CHECK(roster.add_participant(member(10, ParticipantRole::HomeCoop)));
    CHECK(roster.set_ready(30, true));
    CHECK(!roster.is_all_ready());
    CHECK(roster.set_ready(10, true));
    CHECK(roster.is_all_ready());
    CHECK(roster.set_connection_state(30, ConnectionState::Connected));
    CHECK(roster.is_all_ready());
    CHECK(roster.set_connection_state(30, ConnectionState::Disconnected));
    CHECK(!roster.find_participant(30)->ready && !roster.is_all_ready());
    CHECK(roster.set_ready(30, true));
    CHECK(!roster.is_all_ready());
    CHECK(roster.set_connection_state(30, ConnectionState::Reconnecting));
    CHECK(roster.set_connection_state(30, ConnectionState::Connected));
    CHECK(!roster.find_participant(30)->ready);
    CHECK(roster.set_ready(30, true));
    CHECK(roster.set_connection_state(90, ConnectionState::Disconnected));
    const auto summary = roster.ready_summary();
    CHECK(summary.total_participants == 3u && summary.active_players == 2u);
    CHECK(summary.connected_active_players == 2u && summary.ready_connected_active_players == 2u);
    CHECK(summary.spectators == 1u && summary.connected_spectators == 0u && summary.all_ready);
    CHECK(roster.set_control_policy(10, ControlPolicy::ActiveCarrierOnly));
    CHECK(roster.find_participant(10)->ready);
    CHECK(roster.set_control_policy(10, ControlPolicy::DefenseOnly));
    CHECK(!roster.find_participant(10)->ready);
    CHECK(roster.count_connected_team_active(TeamSide::Home) == 2u);
    CHECK(roster.count_connected_team_active(static_cast<TeamSide>(255)) == 0u);
}

void policy_arbitration() {
    auto roster = trio();
    const std::vector<ParticipantFrameInput> inputs{{20, 0x40}, {10, 0x80}, {30, 0x08}, {999, 0xff}};
    InputArbitrationContext context;
    CHECK(resolve_team_input(roster, context, inputs) == (ResolvedTeamInput{0x08, 30, InputSourceKind::Participant, false}));
    context.is_menu_open = true;
    CHECK(resolve_team_input(roster, context, inputs).controlling_participant_id == 10u);
    context.has_human_defense_prompt = true;
    CHECK(resolve_team_input(roster, context, inputs).controlling_participant_id == 20u);
    CHECK(roster.set_connection_state(20, ConnectionState::Disconnected));
    CHECK(resolve_team_input(roster, context, inputs).source == InputSourceKind::AiFallback);
    context.has_human_defense_prompt = false;
    CHECK(roster.set_connection_state(10, ConnectionState::Disconnected));
    CHECK(resolve_team_input(roster, context, inputs).source == InputSourceKind::AiFallback);
    context.is_menu_open = false;
    CHECK(resolve_team_input(roster, context, inputs).controlling_participant_id == 30u);
    CHECK(resolve_team_input(roster, context, {}).source == InputSourceKind::Participant);
    CHECK(resolve_team_input(roster, context, {}).buttons == 0u);
}

void possession_rotation() {
    auto roster = trio();
    CHECK(roster.set_control_policy(20, ControlPolicy::RotatingOnPossession));
    CHECK(roster.add_participant(member(5, ParticipantRole::HomeCoop)));
    InputArbitrationContext context;
    const std::array<std::uint32_t, 8> expected{30, 5, 10, 20, 30, 5, 10, 20};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        context.possession_change_counter = static_cast<std::uint32_t>(i);
        CHECK(resolve_team_input(roster, context, {}).controlling_participant_id == expected[i]);
    }
    context.possession_change_counter = (std::numeric_limits<std::uint32_t>::max)();
    CHECK(resolve_team_input(roster, context, {}).controlling_participant_id == 20u);
    CHECK(roster.set_connection_state(30, ConnectionState::Reconnecting));
    context.possession_change_counter = 1;
    CHECK(resolve_team_input(roster, context, {}).controlling_participant_id == 10u);
    CHECK(resolve_team_input(roster, context, {}).failover_active);
    CHECK(roster.set_connection_state(30, ConnectionState::Connected));
    CHECK(resolve_team_input(roster, context, {}).controlling_participant_id == 5u);
    CHECK(!resolve_team_input(roster, context, {}).failover_active);
}

void disconnect_reconnect_and_input_isolation() {
    auto roster = trio();
    CHECK(roster.add_participant(member(1, ParticipantRole::Spectator)));
    CHECK(roster.add_participant(member(2, ParticipantRole::AwayPrimary)));
    InputArbitrationContext context;
    const std::vector<ParticipantFrameInput> inputs{{1, 0xff}, {2, 0xff}, {10, 0x40}, {10, 0xff}, {30, 0x80}};
    CHECK(roster.set_connection_state(30, ConnectionState::Disconnected));
    CHECK(resolve_team_input(roster, context, inputs) == (ResolvedTeamInput{0x40, 10, InputSourceKind::Participant, true}));
    CHECK(roster.set_connection_state(30, ConnectionState::Reconnecting));
    CHECK(resolve_team_input(roster, context, inputs).controlling_participant_id == 10u);
    CHECK(roster.set_connection_state(10, ConnectionState::Disconnected));
    CHECK(resolve_team_input(roster, context, inputs) == (ResolvedTeamInput{0, 0, InputSourceKind::AiFallback, true}));
    CHECK(roster.set_connection_state(30, ConnectionState::Connected));
    CHECK(resolve_team_input(roster, context, inputs) == (ResolvedTeamInput{0x80, 30, InputSourceKind::Participant, false}));
    context.team = TeamSide::Away;
    CHECK(resolve_team_input(roster, context, inputs).controlling_participant_id == 2u);
    context.team = static_cast<TeamSide>(255);
    CHECK(resolve_team_input(roster, context, inputs) == ResolvedTeamInput{});
    CHECK(resolve_team_input(CoopSessionRoster{}, InputArbitrationContext{}, inputs) == ResolvedTeamInput{});
    CHECK(roster.remove_participant(30));
    CHECK(roster.set_connection_state(10, ConnectionState::Connected));
    CHECK(resolve_team_input(roster, InputArbitrationContext{}, inputs).failover_active);
}

void binary_golden_and_roundtrip() {
    const std::vector<std::uint8_t> empty_golden{0x43, 0x4d, 0x4a, 0x43, 1, 0, 0, 0, 0x28, 0x62, 0xc0, 0xee};
    CHECK(serialize_roster_binary(CoopSessionRoster{}) == empty_golden);
    // Hand-checked LE field order and UTF-8 fixture, CRC independently calculated.
    const std::vector<std::uint8_t> entry_golden{
        0x43,0x4d,0x4a,0x43,1,0,1,0,0x78,0x56,0x34,0x12,3,2,1,1,3,0xe7,0xbf,0xbc,0x22,0x91,0xc9,0xdb};
    CoopSessionRoster golden_roster;
    CHECK(golden_roster.add_participant(ParticipantEntry{0x12345678u, u8"翼", ParticipantRole::AwayCoop,
        ConnectionState::Reconnecting, ControlPolicy::BallControlAndMenus, true}));
    CHECK(serialize_roster_binary(golden_roster) == entry_golden);
    CoopSessionRoster golden_decoded;
    CHECK(deserialize_roster_binary(entry_golden, golden_decoded) && golden_decoded == golden_roster);
    auto roster = trio();
    CHECK(roster.rename_participant(10, u8"ماجد"));
    CHECK(roster.set_connection_state(30, ConnectionState::Reconnecting));
    CHECK(roster.set_ready(20, true));
    CHECK(roster.add_participant(member((std::numeric_limits<std::uint32_t>::max)(), ParticipantRole::Spectator)));
    auto bytes = serialize_roster_binary(roster);
    CoopSessionRoster parsed;
    CoopError error{CoopErrorCode::ParticipantNotFound, "stale"};
    CHECK(deserialize_roster_binary(bytes, parsed, &error));
    CHECK(parsed == roster && error.ok() && error.message.empty());
    CHECK(serialize_roster_binary(parsed) == bytes);
    CHECK(deserialize_roster_binary(empty_golden, parsed));
    CHECK(parsed.empty());
    std::vector<std::uint8_t> check{'1','2','3','4','5','6','7','8','9',0,0,0,0};
    fix_crc(check);
    CHECK(check[9] == 0x26 && check[10] == 0x39 && check[11] == 0xf4 && check[12] == 0xcb);
}

void binary_rejects_corruption_atomically() {
    const auto source = trio();
    const auto bytes = serialize_roster_binary(source);
    auto output = source;
    CoopError error;
    for (std::size_t n = 0; n < bytes.size(); ++n) {
        CHECK(!deserialize_roster_binary(bytes.data(), n, output, &error));
        CHECK(output == source && !error.ok());
    }
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        auto bad = bytes;
        bad[i] ^= 0x80u;
        CHECK(!deserialize_roster_binary(bad, output, &error));
        CHECK(output == source);
    }
    CHECK(!deserialize_roster_binary(nullptr, bytes.size(), output, &error));
    auto bad = bytes;
    bad[4] = 2;
    fix_crc(bad);
    expect_error(deserialize_roster_binary(bad, output, &error), error, CoopErrorCode::SnapshotVersionMismatch);
    bad = bytes;
    bad.back() ^= 1u;
    expect_error(deserialize_roster_binary(bad, output, &error), error, CoopErrorCode::SnapshotChecksumMismatch);
    // Reserved byte, count, invalid role/state/policy/ready/name length, and zero ID.
    for (const auto offset : {7u, 6u, 12u, 13u, 14u, 15u, 16u, 8u}) {
        bad = bytes;
        bad[offset] = offset == 8u ? 0u : 255u;
        fix_crc(bad);
        CHECK(!deserialize_roster_binary(bad, output, &error));
        CHECK(output == source);
    }
    bad = bytes;
    bad.insert(bad.end() - 4, 0);
    fix_crc(bad);
    CHECK(!deserialize_roster_binary(bad, output));
    CHECK(output == source);
}

const std::string one_json = "{\"version\":1,\"participants\":[{\"participant_id\":1,\"display_name\":\"M\",\"role\":\"home_primary\",\"connection_state\":\"connected\",\"control_policy\":\"active_carrier_only\",\"ready\":false}]}";

void json_canonical_and_unicode() {
    CHECK(serialize_roster_json(CoopSessionRoster{}) == "{\"version\":1,\"participants\":[]}");
    CoopSessionRoster roster;
    auto entry = member(1, ParticipantRole::HomePrimary);
    entry.display_name = "M";
    CHECK(roster.add_participant(entry));
    CHECK(serialize_roster_json(roster) == one_json);
    CoopSessionRoster parsed;
    CHECK(deserialize_roster_json(one_json, parsed));
    CHECK(parsed == roster);
    const std::string reordered = R"( { "participants" : [{"ready":true,"control_policy":"ball_control_and_menus","connection_state":"reconnecting","role":"home_coop","display_name":"\u0645\u0627\u062c\u062f\ud83d\ude00\"\\","participant_id":4294967295}],"version":1} )";
    CoopError error{CoopErrorCode::ParticipantNotFound, "stale"};
    CHECK(deserialize_roster_json(reordered, parsed, &error));
    CHECK(error.ok() && error.message.empty());
    CHECK(parsed.participants()[0].display_name == u8"ماجد😀\"\\");
    CHECK(parsed.participants()[0].ready);
    const auto canonical = serialize_roster_json(parsed);
    CHECK(canonical.find(u8"ماجد😀\\\"\\\\") != std::string::npos);
    CHECK(deserialize_roster_json(canonical, roster));
    CHECK(roster == parsed);
    CHECK(serialize_roster_json(roster) == canonical);
}

void json_rejects_malformed_atomically() {
    auto output = trio();
    const auto before = output;
    const std::vector<std::string> invalid{
        "", "[]", "null", "{}", "{\"version\":1}", "{\"participants\":[]}",
        "{\"version\":1,\"version\":1,\"participants\":[]}",
        "{\"version\":1,\"participants\":[],\"extra\":0}",
        "{\"version\":01,\"participants\":[]}", "{\"version\":1.0,\"participants\":[]}",
        "{\"version\":1e0,\"participants\":[]}", "{\"version\":-1,\"participants\":[]}",
        "{\"version\":4294967296,\"participants\":[]}", "{\"version\":1,\"participants\":[{}]}",
        "{\"version\":1,\"participants\":[],}", "{\"version\":1,\"participants\":[]}x",
        "{\"version\":1,\"participants\":[null]}", "{\"version\":1,\"participants\":false}"};
    for (const auto& text : invalid) {
        CoopError error;
        CHECK(!deserialize_roster_json(text, output, &error));
        CHECK(error.code == CoopErrorCode::MalformedJsonSnapshot && output == before);
    }
    const std::vector<std::pair<std::string, std::string>> mutations{
        {"\"M\"", "\"\xed\xa0\x80\""}, {"\"M\"", "\"\\ud800\""},
        {"\"M\"", "\"\\udc00\""}, {"\"M\"", "\"\\ud800\\u0041\""},
        {"\"M\"", "\"\\u0000\""}, {"\"M\"", "\"\\x41\""},
        {"\"M\"", "\"\\uZZZZ\""}, {"\"M\"", "\"\xc0\xaf\""},
        {"\"M\"", "\"line\nline\""}, {"\"participant_id\":1", "\"participant_id\":0"},
        {"\"participant_id\":1", "\"participant_id\":1,\"participant_id\":2"},
        {"\"participant_id\":1", "\"participant_id\":1,\"\\u0072eady\":false"},
        {"\"role\":\"home_primary\"", "\"role\":\"spectator\""},
        {"\"connected\"", "\"offline\""}, {"\"ready\":false", "\"ready\":0"},
        {"\"ready\":false", "\"extra\":false"}};
    for (const auto& mutation : mutations) {
        auto text = one_json;
        const auto position = text.find(mutation.first);
        CHECK(position != std::string::npos);
        text.replace(position, mutation.first.size(), mutation.second);
        CHECK(!deserialize_roster_json(text, output));
        CHECK(output == before);
    }
    for (std::size_t n = 0; n < one_json.size(); ++n) {
        CHECK(!deserialize_roster_json(std::string_view(one_json).substr(0, n), output));
        CHECK(output == before);
    }
    CoopError error;
    expect_error(deserialize_roster_json("{\"version\":2,\"participants\":[]}", output, &error), error, CoopErrorCode::SnapshotVersionMismatch);
}

void snapshots_reject_semantic_conflicts() {
    auto output = trio();
    const auto before = output;
    const auto start = one_json.find('[') + 1u;
    const auto finish = one_json.rfind(']');
    const auto entry = one_json.substr(start, finish - start);
    CHECK(!deserialize_roster_json("{\"version\":1,\"participants\":[" + entry + "," + entry + "]}", output));
    auto second = entry;
    second.replace(second.find("\"participant_id\":1"), 18u, "\"participant_id\":2");
    CHECK(!deserialize_roster_json("{\"version\":1,\"participants\":[" + entry + "," + second + "]}", output));
    CHECK(output == before);
    // Canonical binary requires ascending IDs even when CRC and individual entries are valid.
    CoopSessionRoster pair;
    auto a = member(1, ParticipantRole::HomeCoop); a.display_name = "a";
    auto b = member(2, ParticipantRole::HomeCoop); b.display_name = "b";
    CHECK(pair.add_participant(a) && pair.add_participant(b));
    auto bytes = serialize_roster_binary(pair);
    bytes[8] = 2; bytes[18] = 1;
    fix_crc(bytes);
    CHECK(!deserialize_roster_binary(bytes, output));
    CHECK(output == before);
}

void deterministic_order_and_codec_matrix() {
    std::array<std::uint32_t, 4> order{1, 2, 3, 4};
    std::string canonical;
    std::vector<std::uint8_t> canonical_binary;
    do {
        CoopSessionRoster roster;
        std::vector<ParticipantFrameInput> inputs;
        for (const auto id : order) {
            CHECK(roster.add_participant(member(id, id == 4u ? ParticipantRole::HomePrimary : ParticipantRole::HomeCoop,
                                                ControlPolicy::RotatingOnPossession)));
            inputs.push_back(ParticipantFrameInput{id, static_cast<std::uint8_t>(id * 16u)});
        }
        if (canonical.empty()) { canonical = serialize_roster_json(roster); canonical_binary = serialize_roster_binary(roster); }
        CHECK(serialize_roster_json(roster) == canonical && serialize_roster_binary(roster) == canonical_binary);
        for (std::uint32_t turn = 0; turn < 4u; ++turn) {
            const auto result = resolve_team_input(roster, InputArbitrationContext{TeamSide::Home, false, turn, false}, inputs);
            const std::array<std::uint32_t, 4> expected{4, 1, 2, 3};
            CHECK(result.controlling_participant_id == expected[turn]);
            CHECK(result.buttons == expected[turn] * 16u);
        }
    } while (std::next_permutation(order.begin(), order.end()));
    for (unsigned role = 0; role < 5u; ++role) {
        for (unsigned policy = 0; policy < 5u; ++policy) {
            if ((role == 4u) != (policy == 4u)) { continue; }
            for (unsigned state = 0; state < 3u; ++state) {
                for (const bool ready : {false, true}) {
                    CoopSessionRoster roster;
                    auto entry = member(1, static_cast<ParticipantRole>(role), static_cast<ControlPolicy>(policy));
                    entry.connection_state = static_cast<ConnectionState>(state); entry.ready = ready;
                    CHECK(roster.add_participant(entry));
                    CoopSessionRoster binary, json;
                    CHECK(deserialize_roster_binary(serialize_roster_binary(roster), binary));
                    CHECK(deserialize_roster_json(serialize_roster_json(roster), json));
                    CHECK(binary == roster && json == roster);
                }
            }
        }
    }
}

void full_roster_and_optional_primary_boundaries() {
    CoopSessionRoster roster;
    for (std::uint32_t id = 1; id <= 8u; ++id) {
        auto entry = member(id, id <= 4u ? ParticipantRole::HomeCoop : ParticipantRole::AwayCoop);
        entry.display_name = std::string(64, static_cast<char>('a' + id));
        CHECK(roster.add_participant(entry));
    }
    CHECK(roster.count_team_active(TeamSide::Home) == 4u && roster.count_team_active(TeamSide::Away) == 4u);
    CHECK(roster.find_by_role(ParticipantRole::HomePrimary) == nullptr);
    CHECK(resolve_team_input(roster, InputArbitrationContext{}, {}).controlling_participant_id == 1u);
    CHECK(resolve_team_input(roster, InputArbitrationContext{}, {}).failover_active);
    CHECK(roster.request_role_change(4, ParticipantRole::HomePrimary, ControlPolicy::ActiveCarrierOnly));
    CHECK(roster.request_role_change(8, ParticipantRole::AwayPrimary, ControlPolicy::BallControlAndMenus));
    CHECK(resolve_team_input(roster, InputArbitrationContext{}, {}).controlling_participant_id == 4u);
    const auto bytes = serialize_roster_binary(roster);
    CHECK(bytes.size() == 596u);
    CoopSessionRoster binary, json;
    CHECK(deserialize_roster_binary(bytes, binary) && binary == roster);
    CHECK(deserialize_roster_json(serialize_roster_json(roster), json) && json == roster);
    const auto original = roster;
    auto corrupt = bytes;
    corrupt[8u + 4u * 73u + 4u] = static_cast<std::uint8_t>(ParticipantRole::HomeCoop);
    fix_crc(corrupt);
    CHECK(!deserialize_roster_binary(corrupt, roster) && roster == original);
    corrupt = bytes;
    corrupt[8u + 73u + 4u] = static_cast<std::uint8_t>(ParticipantRole::HomePrimary);
    fix_crc(corrupt);
    CHECK(!deserialize_roster_binary(corrupt, roster) && roster == original);
    CHECK(roster.set_connection_state(1, ConnectionState::Disconnected));
    CHECK(roster.request_role_change(5, ParticipantRole::Spectator, ControlPolicy::ReadOnlySpectator));
    const auto before = roster;
    CHECK(!roster.request_role_change(5, ParticipantRole::HomeCoop, ControlPolicy::ActiveCarrierOnly));
    CHECK(roster == before); // A disconnected co-op still reserves its team slot.
    CHECK(roster.set_ready(4, true));
    CHECK(roster.request_role_change(4, ParticipantRole::HomePrimary, ControlPolicy::ActiveCarrierOnly));
    CHECK(roster.find_participant(4)->ready); // An unchanged request is a no-op.
    roster.clear();
    for (std::uint32_t id = 1; id <= 8u; ++id) { CHECK(roster.add_participant(member(id, ParticipantRole::Spectator))); }
    CHECK(roster.ready_summary().spectators == 8u && !roster.is_all_ready());
    CHECK(deserialize_roster_json(serialize_roster_json(roster), json) && json == roster);
}

void json_capacity_and_reordered_participants() {
    auto output = trio();
    const auto original = output;
    std::string text = "{\"version\":1,\"participants\":[";
    for (std::uint32_t id = 9; id >= 1u; --id) {
        if (id != 9u) { text += ','; }
        text += "{\"participant_id\":" + std::to_string(id) + ",\"display_name\":\"S\",\"role\":\"spectator\","
                "\"connection_state\":\"connected\",\"control_policy\":\"read_only_spectator\",\"ready\":false}";
    }
    text += "]}";
    CHECK(!deserialize_roster_json(text, output) && output == original);
    const auto first_comma = text.find("},{");
    CHECK(first_comma != std::string::npos);
    text.erase(text.find('[') + 1u, first_comma + 2u - (text.find('[') + 1u));
    CHECK(deserialize_roster_json(text, output));
    CHECK(output.size() == 8u && output.participants().front().participant_id == 1u && output.participants().back().participant_id == 8u);
    // Five valid same-team entries must be rejected even though total capacity remains.
    text = "{\"version\":1,\"participants\":[";
    for (std::uint32_t id = 1; id <= 5u; ++id) {
        if (id != 1u) { text += ','; }
        text += "{\"participant_id\":" + std::to_string(id) + ",\"display_name\":\"C\",\"role\":\"home_coop\","
                "\"connection_state\":\"connected\",\"control_policy\":\"active_carrier_only\",\"ready\":false}";
    }
    text += "]}";
    const auto before = output;
    CHECK(!deserialize_roster_json(text, output) && output == before);
}

} // namespace

int main() {
    const std::array<std::pair<const char*, void(*)()>, 17> tests{{
        {"3+ shared-team slots and spectators", shared_team_slots},
        {"display-name Unicode validation", display_name_validation},
        {"enum compatibility and atomic parsers", enum_validation_and_parsers},
        {"roster mutation atomicity", mutations_are_atomic},
        {"role changes and swaps", role_changes_and_swaps},
        {"ready checks and connection transitions", readiness_and_connection_transitions},
        {"context policy arbitration", policy_arbitration},
        {"possession rotation and reconnect", possession_rotation},
        {"disconnect handoff and input isolation", disconnect_reconnect_and_input_isolation},
        {"binary golden and roundtrip", binary_golden_and_roundtrip},
        {"binary corruption and atomicity", binary_rejects_corruption_atomically},
        {"JSON canonical and Unicode", json_canonical_and_unicode},
        {"JSON malformed and atomicity", json_rejects_malformed_atomically},
        {"snapshot semantic conflicts", snapshots_reject_semantic_conflicts},
        {"order determinism and codec matrix", deterministic_order_and_codec_matrix},
        {"full roster and optional primary boundaries", full_roster_and_optional_primary_boundaries},
        {"JSON capacity and reordered participants", json_capacity_and_reordered_participants}
    }};
    std::size_t failures = 0;
    for (const auto& test : tests) {
        try { test.second(); std::cout << "PASS " << test.first << '\n'; }
        catch (const std::exception& error) { ++failures; std::cerr << "FAIL " << test.first << ": " << error.what() << '\n'; }
    }
    std::cout << (tests.size() - failures) << '/' << tests.size() << " co-op test groups passed\n";
    return failures == 0u ? 0 : 1;
}
