#include "captain/match_save.hpp"
#include "captain/defender_selection.hpp"
#include "captain/kickoff_session.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

const MatchContentIdentity identity{{1}};

std::string checkpoint(const MatchRuntimeState& state) {
    std::ostringstream output(std::ios::binary);
    write_match_save(output, state, identity);
    return output.str();
}

MatchRuntimeState opponent_shot(std::uint8_t owner, std::uint8_t x, std::uint8_t y,
                                std::uint16_t clock, std::uint8_t keeper_y) {
    MatchRuntimeState state{};
    state.mode = MatchTimingMode::provisional_demo;
    state.demo_rng = 1;
    state.home_keeper_y = keeper_y;
    state.home_keeper_y_tracked = true;
    auto& session = state.session;
    session.phase = FieldSessionPhase::attack_prepared;
    session.scheduling.emplace();
    session.experience.emplace();
    session.control.emplace();
    session.control->controlled_player = 6;
    session.recovery.emplace();
    session.action.emplace();
    session.action->action = 0;
    session.current.clock.remaining = clock;
    auto& field = session.current.field;
    field.side = 11;
    field.ball_owner = owner;
    field.ball_x = x;
    field.ball_y = y;
    field.ball_cell = field_cell_at(x, y);
    auto& player = field.motion[field_motion_index(owner)];
    player.x = static_cast<std::uint16_t>(x << 8);
    player.y = static_cast<std::uint16_t>(y << 8);
    return state;
}

void test_opponent_shot_preservation() {
    for (const auto& state : {opponent_shot(14, 67, 117, 44, 112),
                              opponent_shot(21, 91, 139, 71, 140)}) {
        require(supports_tracked_home_keeper_y(state), "Prepared opponent shot lost known keeper Y");
        const auto saved = checkpoint(state);
        std::istringstream input(saved, std::ios::binary);
        require(checkpoint(load_match_save(input, identity)) == saved, "Keeper Y changed on roundtrip");

        const auto result = step_match(state, {MatchInputKind::action, 1}, {});
        require(bool(result.unsupported), "Unsupported shot input unexpectedly advanced");
        require(checkpoint(result.state) == saved, "Rejected shot input changed the checkpoint");
    }
}

void test_area_defensive_menu_preservation() {
    auto state = opponent_shot(17, 57, 118, 44, 140);
    auto& session = state.session;
    session.current.field.selected_defenders = 1;
    session.scheduling->selected_ids[0] = 0;
    session.area_defense.emplace();
    for (const auto phase : {FieldSessionPhase::keeper_area_defense_ready,
                             FieldSessionPhase::keeper_area_defense_poll,
                             FieldSessionPhase::keeper_area_defense_preparation,
                             FieldSessionPhase::keeper_area_defense_complete}) {
        session.phase = phase;
        for (const auto action : {3, 4}) {
            session.area_defense->actions[0] = static_cast<std::uint8_t>(action);
            require(supports_tracked_home_keeper_y(state), "Observed keeper menu action lost keeper Y");
        }
        session.area_defense->actions[0] = 2;
        // This is still the pre-execution snapshot. A pending special chooser
        // does not retroactively write the already captured current position.
        require(supports_tracked_home_keeper_y(state), "Pending keeper choice discarded a current coordinate");
        const auto rejected=step_match(state,{MatchInputKind::tick,1},{});
        require(rejected.unsupported && rejected.state.home_keeper_y==state.home_keeper_y &&
                rejected.state.home_keeper_y_tracked && rejected.state.last_sequence==state.last_sequence,
                "An unsupported keeper operation changed current-position knowledge");
    }
}

void test_home_pass_preservation() {
    auto state = opponent_shot(17, 67, 118, 27, 140);
    auto& session = state.session;
    session.current.field.side = 0;
    session.current.field.ball_owner = 9;
    session.action->action = 1;
    for (auto phase : {FieldSessionPhase::ordinary_pass_first_contact_clock,
                       FieldSessionPhase::ordinary_pass_dispatch_clock,
                       FieldSessionPhase::ordinary_pass_field_moved,
                       FieldSessionPhase::ordinary_pass_flight_target,
                       FieldSessionPhase::ordinary_pass_flight_ready,
                       FieldSessionPhase::ordinary_pass_flight_callback,
                       FieldSessionPhase::ordinary_pass_flight_arrival,
                       FieldSessionPhase::ordinary_pass_received,
                       FieldSessionPhase::ordinary_pass_recipient_positioned}) {
        session.phase = phase;
        require(supports_tracked_home_keeper_y(state), "Ordinary home field pass lost keeper Y");
    }
}

void test_kickoff_rejects_previous_keeper_y() {
    auto state = opponent_shot(17, 67, 118, 45, 140);
    auto& session = state.session;
    session.phase = FieldSessionPhase::goal_kickoff_pending;
    session.score = MatchScoreContext{3, 2, 4};
    session.current.field.ball_owner = 2;
    session.recovery->opposing_player = 11;
    KickoffFormationContent formation{};
    formation.on_ball.fill(0);
    formation.off_ball.fill(13);
    session = prepare_session_kickoff_formation(session, 0, formation);
    state.home_keeper_y.reset();
    state.home_keeper_y_tracked = false;
    const auto clean = checkpoint(state);
    state.home_keeper_y = std::uint8_t{140};
    state.home_keeper_y_tracked = true;
    require(!supports_tracked_home_keeper_y(state), "Kickoff trusted a stale keeper coordinate");
    std::ostringstream output(std::ios::binary);
    output << clean;
    try {
        write_match_save(output, state, identity);
    } catch (const std::invalid_argument&) {
        require(output.str() == clean, "Rejected keeper save changed its output");
        return;
    }
    throw std::runtime_error("Unmodeled keeper position was saved");
}

void test_placed_goal_kick_requires_matching_position() {
    auto state = opponent_shot(17, 67, 118, 31, 92);
    state.home_keeper_y_tracked = false;
    auto& session = state.session;
    session.phase = FieldSessionPhase::keeper_area_prefix_clock_done;
    session.action->action = 1;
    session.action->menu_route = 1;
    session.recovery->ball_variant = 1;
    session.keeper_area.emplace();
    session.area_ai_target.emplace();
    session.area_defense.emplace();
    auto& field = session.current.field;
    field.side = 0;
    field.ball_owner = 0;
    field.ball_x = field.keepers[0].penalty_duration = 68;
    field.ball_y = 92;
    field.ball_cell = field_cell_at(field.ball_x, field.ball_y);
    const auto saved = checkpoint(state);
    std::istringstream input(saved, std::ios::binary);
    const auto read = load_match_save(input, identity);
    require(!read.home_keeper_y_tracked && read.home_keeper_y == 92,
            "Placed goal kick did not retain explicit keeper Y");
    state.home_keeper_y = std::uint8_t{93};
    try {
        (void)checkpoint(state);
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Placed goal kick accepted a mismatching keeper Y");
}

void test_scored_goal_kickoff_formation_preserves_tracked_keeper_y() {
    auto state = std::make_unique<MatchRuntimeState>(opponent_shot(17, 67, 118, 45, 140));
    auto& session = state->session;
    session.lifecycle.emplace();
    session.lifecycle->stage = ClassicMatchLifecycleStage::timed_match;
    session.lifecycle->opponent2b = std::uint8_t{3};
    session.boundary_restart.emplace();
    session.boundary_restart->caller = BoundaryRestartCaller::scored_goal;
    session.boundary_restart->scored_goal = true;
    session.phase = FieldSessionPhase::goal_kickoff_pending;
    session.score = MatchScoreContext{3, 2, 4};
    session.current.field.ball_owner = 2;
    session.recovery->opposing_player = 11;
    session.recovery->attack_subtype = 18;
    session.special_move_context.emplace();
    session.special_move_context->flags448 = std::uint8_t{1};
    KickoffFormationContent formation{};
    formation.on_ball.fill(0);
    formation.off_ball.fill(13);
    // Before DC07 runs on scored_goal, DB24/DC03 retains pre-goal tracked Y even without kickoff_formation.
    session = prepare_session_kickoff_formation(session, 0, formation, true);
    require(session.phase == FieldSessionPhase::kickoff_formation_placed && !session.kickoff_formation,
            "Scored-goal kickoff unexpectedly ran DC07 before receiver setup");
    require(supports_tracked_home_keeper_y(*state),
            "Scored-goal kickoff_formation_placed rejected valid pre-DC07 home keeper Y");
    (void)checkpoint(*state);
    state->home_keeper_y = std::uint8_t{79};
    require(!supports_tracked_home_keeper_y(*state),
            "Scored-goal kickoff accepted out-of-range keeper Y");
}
}

int main() {
    try {
        test_area_defensive_menu_preservation();
        test_opponent_shot_preservation();
        test_home_pass_preservation();
        test_kickoff_rejects_previous_keeper_y();
        test_placed_goal_kick_requires_matching_position();
        test_scored_goal_kickoff_formation_preserves_tracked_keeper_y();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
