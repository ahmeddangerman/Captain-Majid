#include "captain/action_strength.hpp"
#include "captain/ball_recovery.hpp"
#include "captain/boundary_restart_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/opponent_area_shot_session.hpp"
#include "captain/pass_distance.hpp"
#include "captain/phase_session.hpp"
#include "captain/session.hpp"

#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <class Fn>
void require_invalid_argument(Fn&& fn, const std::string& message) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    require(threw, message);
}

void init_motion(captain::FieldPhaseState& field, std::uint8_t x, std::uint8_t y) {
    for (auto& p : field.roster) {
        p = {2, 0, 400};
    }
    for (auto& m : field.motion) {
        m.x = static_cast<std::uint16_t>(unsigned(x) << 8);
        m.y = static_cast<std::uint16_t>(unsigned(y) << 8);
    }
}

captain::ClassicMatchLifecycleContext make_lifecycle() {
    captain::ClassicMatchLifecycleContext lc{};
    lc.period27 = std::uint8_t{1};
    return lc;
}

void test_pending_pass_special_cursor_residue() {
    auto s = std::make_unique<captain::PhaseSessionState>();
    s->phase = captain::FieldSessionPhase::pass_contact_added_time;
    s->lifecycle = make_lifecycle();
    auto& f = s->current.field;
    f.side = 0;
    f.ball_owner = 2;
    f.ball_x = 120;
    f.ball_y = 120;
    f.ball_cell = captain::field_cell_at(120, 120);
    f.selected_defenders = 1;
    f.elapsed = 1;
    init_motion(f, 120, 120);
    s->current.clock.remaining = 0;
    s->current.clock.extra_time = 10;
    s->current.clock.ball_mode = 0;
    s->current.clock.script_flags = 0;
    s->action = captain::ActionContext{};
    s->action->action = 1;
    s->action->menu_route = 1;
    s->recovery = captain::RecoveryContext{};
    s->recovery->opposing_player = 12;
    s->recovery->ball_variant = 1;
    s->control = captain::ControlContext{};
    s->control->controlled_player = 1;
    s->scheduling = captain::SchedulingContext{};
    s->scheduling->selected_ids = {12, 0, 0, 0, 0};
    s->experience = captain::ExperienceState{};
    s->saved_ball_flight_flag = 1;
    s->area_sequence_result = 1;
    s->area_defender_cursor = 0;
    s->area_ai_target = captain::PhaseSessionState::AreaAiTarget{3, f.ball_cell, 0};
    s->shot_flight = captain::ShotFlightContext{5, f.ball_cell, 26, false};
    s->ball_trajectory = captain::BallTrajectoryContext{
        static_cast<std::uint16_t>(unsigned(f.ball_x) << 8),
        static_cast<std::uint16_t>(unsigned(f.ball_y) << 8),
        0,
        0,
        0,
        1};
    s->area_special_cursor = 64;
    captain::validate_phase_session(*s);
    s->area_special_cursor = 65;
    captain::validate_phase_session(*s);
    s->area_special_cursor = 63;
    require_invalid_argument(
        [&] { captain::validate_phase_session(*s); },
        "pending pass must still reject invalid area_special_cursor values");
    s->area_special_cursor = 64;
    s->lifecycle.reset();
    require_invalid_argument(
        [&] { captain::validate_phase_session(*s); },
        "legacy pending pass without lifecycle must keep cursor<=8 contract");
}

void test_blocked_restart_pass_return() {
    auto s = std::make_unique<captain::PhaseSessionState>();
    s->phase = captain::FieldSessionPhase::restart_area_entry;
    s->lifecycle = make_lifecycle();
    auto& f = s->current.field;
    f.side = 11;
    f.ball_owner = 12;
    f.ball_x = 108;
    f.ball_y = 100;
    f.ball_cell = captain::field_cell_at(108, 100);
    const auto target_cell = captain::field_cell_at(100, 100);
    f.selected_defenders = 0;
    init_motion(f, 108, 100);
    s->action = captain::ActionContext{};
    s->action->action = 1;
    s->action->menu_route = 1;
    s->action->cursor = 6;
    s->recovery = captain::RecoveryContext{};
    s->recovery->opposing_player = 1;
    s->recovery->ball_variant = 1;
    s->control = captain::ControlContext{};
    s->control->controlled_player = 1;
    s->control->facing = 0;
    s->scheduling = captain::SchedulingContext{};
    s->experience = captain::ExperienceState{};
    s->saved_ball_flight_flag = 1;
    s->area_sequence_result = 2;
    s->area_defender_cursor = 0;
    s->boundary_restart = captain::BoundaryRestartContext{};
    s->boundary_restart->caller = captain::BoundaryRestartCaller::corner;
    s->boundary_restart->cursor624 = std::uint8_t{4};
    s->boundary_restart->raw626 = std::uint8_t{0};
    s->area_ai_target = captain::PhaseSessionState::AreaAiTarget{255, target_cell, 0};
    s->shot_flight = captain::ShotFlightContext{5, target_cell, 77, false};
    s->ball_trajectory = captain::BallTrajectoryContext{
        static_cast<std::uint16_t>(unsigned(f.ball_x) << 8),
        static_cast<std::uint16_t>(unsigned(f.ball_y) << 8),
        0,
        0,
        0,
        1};
    s->area_contact = captain::AreaContactContext{0, 2, 0, 0, 10, 0, 0, 0, 0, 2, false};
    captain::validate_phase_session(*s);

    s->area_sequence_result = 1;
    s->area_contact->result = 1;
    require_invalid_argument(
        [&] { captain::validate_phase_session(*s); },
        "free restart pass return without result2 block must still require race/recipient");
}

void test_keeper_outlet_entry_pre_step_cell_cache() {
    auto s = std::make_unique<captain::PhaseSessionState>();
    s->phase = captain::FieldSessionPhase::keeper_outlet_entry;
    s->lifecycle = make_lifecycle();
    auto& f = s->current.field;
    f.side = 0;
    f.ball_owner = 12;
    f.ball_x = 60;
    f.ball_y = 124;
    f.ball_cell = 1; // pre-step $05FE cache before $DE15:$E6EC refresh
    f.selected_defenders = 0;
    f.keepers[0].stun = 1;
    init_motion(f, 60, 124);
    s->action = captain::ActionContext{};
    s->action->action = 0;
    s->action->menu_route = 1;
    s->recovery = captain::RecoveryContext{};
    s->recovery->opposing_player = 0;
    s->recovery->attack_subtype = 3;
    s->recovery->ball_variant = 1;
    s->control = captain::ControlContext{};
    s->control->controlled_player = 1;
    s->control->last_carrier_cell = 5;
    s->scheduling = captain::SchedulingContext{};
    s->experience = captain::ExperienceState{};
    s->keeper_area = captain::KeeperAreaContext{};
    s->area_defense = captain::KeeperAreaDefenseContext{};
    s->special_move_context = captain::SpecialMoveSessionContext{};
    s->area_sequence_result = 1;
    s->area_defender_cursor = 0;
    captain::validate_opponent_area_shot_session_continuation(*s);

    s->lifecycle.reset();
    require_invalid_argument(
        [&] { captain::validate_opponent_area_shot_session_continuation(*s); },
        "non-lifecycle keeper_outlet_entry must still require synced ball_cell");
}

void test_keeper_outlet_pending_clamped_distance() {
    auto s = std::make_unique<captain::PhaseSessionState>();
    s->phase = captain::FieldSessionPhase::keeper_outlet_pending;
    s->lifecycle = make_lifecycle();
    auto& f = s->current.field;
    f.side = 11;
    f.ball_owner = 11;
    f.ball_x = 208;
    f.ball_y = 112;
    f.ball_cell = 255;
    f.selected_defenders = 1;
    f.keepers[1].penalty_duration = 208;
    init_motion(f, 52, 164); // recipient 14 target cell 10 (dx=156 => band=19); band>=20 tested at ball_x=216
    s->action = captain::ActionContext{};
    s->action->action = 1;
    s->action->menu_route = 1;
    s->recovery = captain::RecoveryContext{};
    s->recovery->opposing_player = 11;
    s->recovery->ball_variant = 1;
    s->control = captain::ControlContext{};
    s->control->controlled_player = 1;
    s->scheduling = captain::SchedulingContext{};
    s->scheduling->selected_ids[0] = 11;
    s->experience = captain::ExperienceState{};
    s->area_sequence_result = 1;
    s->ball_trajectory = captain::BallTrajectoryContext{
        static_cast<std::uint16_t>(unsigned(f.ball_x) << 8),
        static_cast<std::uint16_t>(unsigned(f.ball_y) << 8),
        0,
        0,
        0,
        0};
    s->boundary_restart = captain::BoundaryRestartContext{};
    s->boundary_restart->caller = captain::BoundaryRestartCaller::keeper_outlet;
    s->boundary_restart->recipient5fc = std::uint8_t{14};

    auto shot = std::make_unique<captain::ShotContent>();
    auto dist = std::make_unique<captain::PassDistanceContent>();
    for (std::size_t i = 0; i < dist->values.size(); ++i) {
        dist->values[i] = static_cast<std::uint8_t>(i + 1u);
    }
    captain::BoundaryRestartObservation obs{};
    obs.presentation = captain::BoundaryRestartPresentation{0, 0, std::nullopt, std::nullopt, std::nullopt};

    const auto ok_edge = captain::advance_boundary_restart(*s, obs, *shot, dist.get());
    require(ok_edge.state.phase == captain::FieldSessionPhase::restart_flight_setup,
            "keeper outlet at ball_x==208 must advance cleanly");
    require(ok_edge.state.shot_flight && ok_edge.state.shot_flight->distance == 20,
            "keeper outlet at ball_x==208 band 19 must read DFBD[19]");

    f.ball_x = 216;
    s->ball_trajectory->x = static_cast<std::uint16_t>(216u << 8);
    f.keepers[1].penalty_duration = 216;
    const auto ok_clamp = captain::advance_boundary_restart(*s, obs, *shot, dist.get());
    require(ok_clamp.state.shot_flight && ok_clamp.state.shot_flight->distance == 20,
            "keeper outlet band >=20 must clamp to DFBD[19]");

    require_invalid_argument(
        [&] { (void)captain::calculate_keeper_outlet_distance(208, 112, 0, *dist); },
        "standalone calculate_keeper_outlet_distance must preserve strict band<20 contract");
}

void test_all_field_players_stunned_nearest_player_preserved() {
    auto input = std::make_unique<captain::NearestFieldPlayerInput>();
    input->side = 11;
    input->ball_x = 120;
    input->ball_y = 120;
    for (std::size_t i = 0; i < 10; ++i) {
        input->players[i] = {100, 100, false};
        input->players[10u + i] = {100, 100, true};
    }
    require_invalid_argument(
        [&] { (void)captain::find_nearest_field_player(*input); },
        "all-10-stunned 30:$CE99..$CED0 loop must remain explicit UnsupportedCapability");
}
}

int main() try {
    using captain::reduce_action_strength;
    require(reduce_action_strength(300, 37) == 263, "ordinary contact loss");
    require(reduce_action_strength(256, 1) == 255, "borrow across low byte");
    require(reduce_action_strength(20, 37) == 0, "underflow clamps to zero");
    require(reduce_action_strength(37, 37) == 0, "exact depletion");
    require(reduce_action_strength(0, 0) == 0, "empty power");
    require(reduce_action_strength(32768, 1) == 32767, "boundary crosses sign bit");
    require(reduce_action_strength(32768, 0) == 0, "sign-bit clamp");
    require(reduce_action_strength(65535, 0) == 0, "original high-bit behavior");

    captain::Session session;
    const auto initial = session.snapshot();
    require(initial == "CM1|rules=contact-loss-v1|power=300|loss=37|next=0|owner=0|participants=7:0,42:1",
            "snapshot encodes all fixture state");
    using Reply = captain::ContactReply;
    require(session.apply_contact(999, 0) == Reply::unknown_participant, "unknown participant rejected");
    require(session.apply_contact(42, 0) == Reply::unauthorized, "opposite team rejected");
    require(session.apply_contact(7, 1) == Reply::out_of_order, "future command rejected");
    require(session.snapshot() == initial, "rejected commands preserve all state");
    require(session.apply_contact(7, 0) == Reply::accepted, "authorized contact accepted");
    const auto first = session.snapshot();
    require(first.find("power=263|loss=37|next=1|") != std::string::npos, "one contact advances fixture");
    require(session.apply_contact(7, 0) == Reply::out_of_order, "duplicate rejected");
    require(session.snapshot() == first, "duplicate leaves state unchanged");
    captain::Session replay;
    require(replay.apply_contact(7, 0) == Reply::accepted, "replay first command");
    for (std::uint32_t i = 1; i < 10; ++i) {
        require(session.apply_contact(7, i) == Reply::accepted, "next command accepted");
        require(replay.apply_contact(7, i) == Reply::accepted, "replay command accepted");
        require(session.snapshot() == replay.snapshot(), "full replay state identical");
    }
    require(session.snapshot().find("power=0|loss=37|next=10|") != std::string::npos,
            "power cannot wrap after depletion");
    captain::Session reordered(300, 37, {{42, 1}, {7, 0}});
    require(reordered.snapshot() == initial, "participant input order does not affect serialization");
    require(captain::Session(300, 38).snapshot() != initial, "different rules data changes snapshot");
    captain::Session additional(300, 37, {{7, 0}, {42, 1}, {99, 1}});
    require(additional.apply_contact(99, 0) == Reply::unauthorized,
            "additional participant represented without hardcoded two-client identities");
    bool invalid = false;
    try { captain::Session bad(300, 37, {{7, 0}, {7, 1}}); }
    catch (const std::invalid_argument&) { invalid = true; }
    require(invalid, "duplicate identities rejected");
    invalid = false;
    try { captain::Session bad(300, 37, {{7, 2}}); }
    catch (const std::invalid_argument&) { invalid = true; }
    require(invalid, "invalid team rejected");
    invalid = false;
    try { captain::Session bad(300, 37, {}); }
    catch (const std::invalid_argument&) { invalid = true; }
    require(invalid, "empty participant list rejected");
    invalid = false;
    try { captain::Session bad(300, 37, {{7, 1}}, 0); }
    catch (const std::invalid_argument&) { invalid = true; }
    require(invalid, "controlling team must have a participant");
    test_pending_pass_special_cursor_residue();
    test_blocked_restart_pass_return();
    test_keeper_outlet_entry_pre_step_cell_cache();
    test_keeper_outlet_pending_clamped_distance();
    test_all_field_players_stunned_nearest_player_preserved();
    std::cout << "Core checks passed\n";
} catch (const std::exception& e) {
    std::cerr << "UNCAUGHT EXCEPTION: " << e.what() << '\n';
    return 1;
}
