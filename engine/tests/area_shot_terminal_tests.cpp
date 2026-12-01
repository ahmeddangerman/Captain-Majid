#include "captain/area_shot_terminal.hpp"
#include "captain/clearance_handoff.hpp"
#include "captain/field_state_io.hpp"
#include "opponent_area_shot_session_tests.hpp"
#include <string_view>
#include <tuple>

namespace {
using namespace captain;
using opponent_area_shot_tests::rejects_unchanged;
using opponent_area_shot_tests::require;
using opponent_area_shot_tests::roundtrip;

PhaseSessionState load_with_field(const PhaseSessionState& state, const FieldPhaseState& field) {
    std::ostringstream edited_field(std::ios::binary);
    write_field_state(edited_field, field);
    const auto field_section = edited_field.str();
    auto raw = opponent_area_shot_tests::bytes(state);
    raw.replace(std::string_view("CMJSESSION").size() + 1, field_section.size(), field_section);
    std::istringstream input(raw, std::ios::binary);
    return load_phase_session(input);
}

void expect_rejected_field(const PhaseSessionState& state, const FieldPhaseState& field,
    const std::string& description, std::vector<std::string>& accepted_invalid) {
    try {
        load_with_field(state, field);
        accepted_invalid.push_back(description);
    } catch (const std::invalid_argument&) {}
}

void owner_snapshot_units(const PhaseSessionState& state, const std::string& phase,
    std::vector<std::string>& accepted_invalid) {
    auto field = state.current.field;
    const auto owner = field_motion_index(field.ball_owner);
    field.motion[owner].x ^= 256u;
    expect_rejected_field(state, field, phase + " owner integer X", accepted_invalid);
    field = state.current.field;
    field.motion[owner].y ^= 256u;
    expect_rejected_field(state, field, phase + " owner integer Y", accepted_invalid);
    field = state.current.field;
    field.motion[owner].x ^= 1u;
    field.motion[owner].y ^= 2u;
    const auto restored = load_with_field(state, field);
    require(restored.current.field.motion[owner].x == field.motion[owner].x &&
        restored.current.field.motion[owner].y == field.motion[owner].y &&
        restored.current.field.ball_cell == state.current.field.ball_cell,
        "The save reader changed valid owner fractions or the stored ball cell");
}

PhaseSessionState terminal(std::uint8_t result) {
    auto state = opponent_area_shot_tests::field_fixture();
    state.phase = FieldSessionPhase::keeper_area_terminal_result;
    state.area_sequence_result = result;
    state.area_contact = AreaContactContext{0, 3, 0, 0, 15, 11, 3, 0, 8, result, false};
    state.recovery->opposing_player = 1;
    state.current.field.ball_x = 118;
    state.current.field.ball_y = 92;
    state.current.field.ball_cell = field_cell_at(118, 92);
    state.current.field.roster[1].type = 23;
    return state;
}

void result2_units(std::vector<std::string>& accepted_invalid) {
    auto state = terminal(2);
    auto content = opponent_area_shot_tests::synthetic_content();
    state.current.field.random_first = 1;
    state.current.field.random_second = 1;
    state.current.field.motion[field_motion_index(2)].x = 126u << 8;
    state.current.field.motion[field_motion_index(2)].y = 100u << 8;
    state.control->last_carrier_cell = 128;
    const auto dispatched = advance_session_opponent_area_shot_terminal(state, content, 31, 88);
    const auto expected = award_player_experience(*state.experience, 23, 2, *content.experience);
    require(dispatched.state.phase == FieldSessionPhase::keeper_area_recovery_ready &&
        dispatched.state.current.field.keepers[0].stun == 6 && dispatched.reward &&
        dispatched.reward->award == expected.award && dispatched.reward->state.totals == expected.state.totals,
        "Result2 did not reward the defender and prepare stationary recovery");
    roundtrip(dispatched.state);
    const auto recovered = advance_session_opponent_area_shot_recovery(dispatched.state, content);
    const auto& recovered_state = recovered.recovery.state;
    require(recovered_state.phase == FieldSessionPhase::keeper_area_recovered_owner && !recovered.restart &&
        recovered_state.current.field.ball_owner == 2 && recovered_state.current.field.side == 0 &&
        recovered_state.current.field.ball_x == 126 && recovered_state.current.field.ball_y == 100 &&
        recovered_state.current.field.ball_cell == state.current.field.ball_cell &&
        recovered_state.current.field.selected_defenders == 1 &&
        recovered_state.ball_trajectory->x == ((126u << 8) | 31u) &&
        recovered_state.ball_trajectory->y == ((100u << 8) | 88u),
        "Result2 stationary recovery lost the original owner, stale cell, selection or fractions");
    roundtrip(recovered_state);
    owner_snapshot_units(recovered_state, "Result2 recovery", accepted_invalid);
    rejects_unchanged(dispatched.state, [&] {
        advance_session_area_result_recovery(dispatched.state, content.field_players, *content.movement);
    });
    rejects_unchanged(recovered_state, [&] { continue_session_area_ordinary_recovery(recovered_state, 0); });
    rejects_unchanged(recovered_state, [&] { continue_session_recovery(recovered_state); });
    rejects_unchanged(recovered_state, [&] { advance_session_opponent_area_shot_recovery(recovered_state, content); });

    for (const auto& [x, y, kind] : std::array<std::tuple<unsigned, unsigned, BoundaryRestartKind>, 3>{
             {{49, 100, BoundaryRestartKind::corner}, {204, 100, BoundaryRestartKind::goal_kick},
              {118, 81, BoundaryRestartKind::throw_in}}}) {
        auto outside = terminal(2);
        auto& field = outside.current.field;
        field.ball_x = static_cast<std::uint8_t>(x);
        field.ball_y = static_cast<std::uint8_t>(y);
        field.ball_cell = field_cell_at(field.ball_x, field.ball_y);
        field.random_first = kind == BoundaryRestartKind::throw_in ? 129 : 0;
        field.random_second = kind == BoundaryRestartKind::corner ? 129 : kind == BoundaryRestartKind::goal_kick ? 1 : 0;
        field.keepers[0].stun = field.keepers[1].penalty = 9;
        field.keepers[0].timer = 13;
        field.keepers[1].penalty_duration = 17;
        field.motion[field_motion_index(2)].status = 4;
        const auto ready = advance_session_opponent_area_shot_terminal(outside, content, 31, 88).state;
        const auto restart = advance_session_opponent_area_shot_recovery(ready, content);
        const auto& f = restart.recovery.state.current.field;
        require(restart.restart == kind && restart.recovery.state.phase == FieldSessionPhase::selected_boundary_restart &&
            f.side == 11 && f.ball_owner == field.ball_owner && f.selected_defenders == 1 &&
            f.ball_cell == field.ball_cell && !f.keepers[0].stun && !f.keepers[1].penalty && !f.motion[field_motion_index(2)].status,
            "Result2 boundary route or keeper reset differs");
        roundtrip(restart.recovery.state);
        require(f.keepers[0].timer == 13 && f.keepers[1].penalty_duration == 17,
            "Boundary reset cleared a timer or penalty duration");
        if (kind == BoundaryRestartKind::corner) {
            auto stale = f;
            stale.motion[field_motion_index(2)].status = 4;
            expect_rejected_field(restart.recovery.state, stale, "Boundary restart field status", accepted_invalid);
            stale = f;
            stale.keepers[0].stun = 6;
            expect_rejected_field(restart.recovery.state, stale, "Boundary restart keeper stun", accepted_invalid);
            stale = f;
            stale.keepers[1].penalty = 79;
            expect_rejected_field(restart.recovery.state, stale, "Boundary restart keeper penalty", accepted_invalid);
        }
        auto wrong_result = restart.recovery.state;
        wrong_result.area_contact->result = wrong_result.area_sequence_result = 3;
        bool rejected = false;
        try { validate_phase_session(wrong_result); } catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "A deflected result was accepted as a stationary boundary restart");
    }
}

void result3_units(std::vector<std::string>& accepted_invalid) {
    auto state = terminal(3);
    auto content = opponent_area_shot_tests::synthetic_content();
    auto& f = state.current.field;
    for (auto& player : f.roster) player.type = 4;
    f.roster[1].type = 23;
    content.movement->profiles.speeds.resize(1);
    content.movement->geometry.direction_thresholds.fill(65535u);
    f.ball_x = 182;
    f.ball_y = 147;
    f.ball_cell = field_cell_at(f.ball_x, f.ball_y);
    f.random_first = 7;
    const auto dispatched = advance_session_opponent_area_shot_terminal(state, content, 31, 88);
    require(dispatched.state.phase == FieldSessionPhase::selected_defense_animation &&
        dispatched.state.current.field.side == 11 && dispatched.state.current.field.ball_owner == f.ball_owner &&
        dispatched.reward && dispatched.reward->state.totals ==
            award_player_experience(*state.experience, 23, 2, *content.experience).state.totals,
        "Result3 did not preserve the attacker at C630");
    roundtrip(dispatched.state);
    CaptureClearanceContent clearance{};
    clearance.destinations[7] = {116, 108};
    clearance.distance_adjustment = 4;
    const auto deflected = prepare_session_opponent_area_shot_deflection(dispatched.state, clearance);
    const auto& next = deflected.state;
    require(deflected.request_side_music && deflected.requested_task == 2 && next.clearance_flight->distance_adjustment == 4 &&
        next.phase == FieldSessionPhase::capture_clearance_flight && next.current.field.side == 0 &&
        next.current.field.ball_owner == f.ball_owner && next.current.field.ball_cell == field_cell_at(139, 147) &&
        next.current.field.selected_defenders == 1 && next.ball_trajectory->x == ((139u << 8) | 31u) &&
        next.ball_trajectory->y == ((147u << 8) | 88u),
        "Result3 did not reflect the selected destination or preserve deflected owner and fractions");
    roundtrip(next);
    auto race_entry = next;
    auto& active = race_entry.current.field.motion[field_motion_index(2)];
    active.x = (139u << 8) | 17u;
    active.y = (147u << 8) | 28u;
    const auto race = resolve_session_clearance_race(race_entry, content.field_players, *content.movement,
        ClearanceRaceContent{});
    require(race.winner == 2, "Result3 fixture missed its home-side race winner");
    owner_snapshot_units(race.state, "Result3 race winner", accepted_invalid);
    rejects_unchanged(next, [&] { prepare_session_opponent_area_shot_deflection(next, clearance); });
    auto missing_clearance = next;
    missing_clearance.clearance_flight.reset();
    bool rejected = false;
    try { validate_phase_session(missing_clearance); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Deflected phase accepted a missing clearance context");
    rejects_unchanged(dispatched.state, [&] { prepare_session_capture_clearance(dispatched.state, clearance); });
    auto pending_timeout = next;
    pending_timeout.current.field.elapsed = 1;
    pending_timeout.phase = FieldSessionPhase::clearance_race_timeout;
    pending_timeout.clearance_race = ClearanceRaceContext{0, 2, 13};
    rejects_unchanged(pending_timeout, [&] { continue_session_clearance(pending_timeout); });
    rejects_unchanged(pending_timeout, [&] { acknowledge_session_opponent_area_shot_timeout(pending_timeout, 1, 0); });
    const auto acknowledged = acknowledge_session_opponent_area_shot_timeout(pending_timeout, 0, 0);
    roundtrip(acknowledged);
    rejects_unchanged(acknowledged, [&] {
        advance_session_clearance_recovery(acknowledged, {{1, 3}}, content.field_players, *content.movement);
    });
    auto wrong_owner = acknowledged;
    wrong_owner.current.field.ball_owner = 1;
    rejected = false;
    try { validate_phase_session(wrong_owner); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Deflected timeout accepted possession already transferred to a defender");
    auto wrong_fraction = acknowledged;
    wrong_fraction.ball_trajectory->x ^= 256u;
    rejected = false;
    try { validate_phase_session(wrong_fraction); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Deflected timeout accepted inconsistent ball position");
    const auto recovered = advance_session_opponent_area_shot_recovery(acknowledged, content);
    require(recovered.recovery.state.phase == FieldSessionPhase::clearance_recovered_owner,
        "Result3 timeout fixture missed its stationary recovery");
    owner_snapshot_units(recovered.recovery.state, "Result3 timeout recovery", accepted_invalid);
    auto unsupported = terminal(4);
    rejects_unchanged(unsupported, [&] { advance_session_opponent_area_shot_terminal(unsupported, content, 0, 0); });
}

void project(const PhaseSessionState& state, int outcome, bool music = false, unsigned pending_script = 0) {
    roundtrip(state);
    const auto emit = [](auto value) { std::cout << +value << ' '; };
    const auto& field = state.current.field;
    const auto& control = *state.control;
    const auto& schedule = *state.scheduling;
    const auto& recovery = *state.recovery;
    const auto& action = *state.action;
    const auto race = state.clearance_race.value_or(ClearanceRaceContext{});
    emit(static_cast<unsigned>(state.phase)); emit(outcome); emit(music); emit(pending_script);
    emit(state.clearance_flight ? state.clearance_flight->distance_adjustment : 0);
    emit(race.remaining); emit(race.active_candidate); emit(race.opposing_candidate);
    for (auto value : std::array{field.side, field.ball_owner, field.ball_x, field.ball_y, field.ball_cell,
             field.elapsed, field.random_first, field.random_second, field.selected_defenders, field.movement_region}) emit(value);
    emit(state.ball_trajectory->x & 255u); emit(state.ball_trajectory->y & 255u);
    emit(state.saved_ball_flight_flag);
    for (const auto& team : field.teams) { emit(team.formation); emit(team.defense_tactic); }
    for (const auto& player : field.roster) { emit(player.type); emit(player.level); emit(player.stamina); }
    for (const auto& player : field.motion) { emit(player.x); emit(player.y); emit(player.target_cell); emit(player.status); }
    for (const auto& keeper : field.keepers) { emit(keeper.timer); emit(keeper.penalty_duration); emit(keeper.penalty); emit(keeper.stun); }
    const auto& clock = state.current.clock;
    emit(clock.remaining); emit(clock.extra_time); emit(clock.flags); emit(clock.script_flags); emit(clock.ball_mode);
    emit(state.current.shared_recovery_flags); emit(state.current.shared_recovery_timer);
    emit(state.experience->campaign); emit(state.experience->opponent_stage);
    for (auto total : state.experience->totals) emit(total);
    for (auto value : std::array{recovery.opposing_player, recovery.attack_subtype, recovery.special_owner_flags,
             recovery.ball_variant, recovery.game_mode, recovery.x_jitter_control}) emit(value);
    for (auto value : std::array{control.decision_timer, control.facing, control.controlled_player, control.last_carrier_cell,
             control.display_parameter, control.motion_requested}) emit(value);
    emit(control.travel_accumulator);
    emit(schedule.field_cycle); emit(schedule.energy_cycle); emit(schedule.special_flags);
    for (auto id : schedule.selected_ids) emit(id);
    for (auto value : std::array{action.action, action.menu_route, action.cursor, action.flash_counter,
             action.auxiliary, action.move_effect, action.move_flags}) emit(value);
    emit(action.power); emit(state.area_defender_cursor); emit(state.area_sequence_result);
    std::cout << '\n';
}

int differential(const char* pack_path, const char* clearance_path, const char* race_path) {
    std::ifstream pack(pack_path, std::ios::binary);
    const auto content = load_shot_content(pack);
    require(bool(content.movement), "Original terminal verifier requires movement content");
    std::ifstream clearance_file(clearance_path);
    CaptureClearanceContent clearance{};
    const auto read_byte = [&] {
        unsigned value;
        if (!(clearance_file >> value) || value > 255) throw std::invalid_argument("Invalid clearance content");
        return static_cast<std::uint8_t>(value);
    };
    for (auto& destination : clearance.destinations) destination = {read_byte(), read_byte()};
    clearance.distance_adjustment = read_byte();
    std::ifstream race_file(race_path);
    ClearanceRaceContent race_content{};
    for (auto& speeds : race_content.speeds) {
        if (!(race_file >> speeds[0] >> speeds[1])) throw std::invalid_argument("Invalid clearance-race content");
    }
    std::string hex;
    unsigned score, facing, motion;
    while (std::cin >> score >> facing >> motion >> hex) {
        require(hex.size() == 4096 && score <= 255 && facing <= 255 && motion <= 255, "Invalid captured terminal input");
        std::array<std::uint8_t, 2048> raw{};
        const auto nibble = [](char ch) {
            if (ch >= '0' && ch <= '9') return unsigned(ch - '0');
            if (ch >= 'a' && ch <= 'f') return unsigned(ch - 'a' + 10);
            throw std::invalid_argument("Invalid captured terminal RAM hex");
        };
        for (unsigned i = 0; i < raw.size(); ++i)
            raw[i] = static_cast<std::uint8_t>(nibble(hex[2 * i]) * 16 + nibble(hex[2 * i + 1]));
        auto state = opponent_area_shot_tests::captured(raw);
        const auto word = [&](unsigned address) { return static_cast<std::uint16_t>(opponent_area_shot_tests::word(raw, address)); };
        state.current.field.teams = {{{raw[0x2c], raw[0x2d]}, {raw[0x2e], raw[0x2f]}}};
        state.control = ControlContext{raw[0x614], raw[0x517], raw[0x5fd], raw[0x617], word(0x642), raw[0x8e], raw[0x532]};
        state.scheduling->field_cycle = raw[0x613];
        state.scheduling->energy_cycle = raw[0x618];
        state.scheduling->special_flags = raw[0x44b];
        state.action->flash_counter = raw[0x61f];
        state.action->auxiliary = raw[0x628];
        state.area_contact = AreaContactContext{state.area_defender_cursor, raw[0x43d], raw[0x43e], raw[0x445],
            word(0x32), word(0x43f), raw[0x71], raw[0x619], static_cast<std::uint8_t>(score),
            raw[0x612], bool(raw[0x3a] & 128u)};
        state.saved_ball_flight_flag = raw[0x61b];
        state.phase = FieldSessionPhase::keeper_area_terminal_result;
        const auto dispatched = advance_session_opponent_area_shot_terminal(state, content, raw[0x634], raw[0x636]);
        project(dispatched.state, dispatched.route);
        state = dispatched.state;
        if (dispatched.route == 3) {
            const auto deflected = prepare_session_opponent_area_shot_deflection(state, clearance);
            project(deflected.state, -1, deflected.request_side_music, deflected.requested_task);
            const auto race = resolve_session_clearance_race(deflected.state, content.field_players, *content.movement, race_content);
            project(race.state, -1, race.request_side_music, race.pending_script);
            if (race.winner) continue;
            state = acknowledge_session_opponent_area_shot_timeout(race.state, static_cast<std::uint8_t>(facing),
                static_cast<std::uint8_t>(motion));
            project(state, -1);
        }
        const auto result = advance_session_opponent_area_shot_recovery(state, content);
        const auto outcome = result.restart ? static_cast<int>(*result.restart) :
            result.recovery.recipient->direct_defender_capture ? 3 : -1;
        project(result.recovery.state, outcome, result.recovery.request_possession_sound);
    }
    return std::cin.eof() ? 0 : 2;
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 4) return differential(argv[1], argv[2], argv[3]);
        require(argc == 1, "Expected no arguments or private shot, clearance and race content files");
        std::vector<std::string> accepted_invalid;
        result2_units(accepted_invalid);
        result3_units(accepted_invalid);
        if (!accepted_invalid.empty()) {
            std::string message = "Malformed terminal snapshots accepted";
            for (const auto& entry : accepted_invalid) message += "\n" + entry;
            throw std::runtime_error(message);
        }
        std::cout << "Opponent area-shot terminal tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
