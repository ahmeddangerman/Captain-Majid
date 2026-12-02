#include "captain/keeper_outcome_session.hpp"
#include "opponent_area_shot_session_tests.hpp"

#include <string_view>
#include <utility>

namespace {
using namespace captain;
using opponent_area_shot_tests::bytes;
using opponent_area_shot_tests::rejects_unchanged;
using opponent_area_shot_tests::require;
using opponent_area_shot_tests::roundtrip;

PhaseSessionState decision(std::uint8_t side, std::uint8_t result, std::uint8_t action, bool stunned = false) {
    PhaseSessionState state{};
    state.phase = stunned ? FieldSessionPhase::stunned_keeper_decided : FieldSessionPhase::keeper_decided;
    state.experience = ExperienceState{};
    state.recovery = RecoveryContext{};
    state.control = ControlContext{};
    state.scheduling = SchedulingContext{};
    state.action = ActionContext{};
    state.score = MatchScoreContext{255, 255, 2};
    state.keeper_decision = KeeperDecisionContext{0, result, action, 0, 0};
    auto& field = state.current.field;
    field.side = side;
    field.ball_owner = static_cast<std::uint8_t>(side + 3);
    field.ball_x = side == 0 ? 204 : 52;
    field.ball_y = 124;
    field.ball_cell = side == 0 ? 233 : 5;
    field.random_first = 2;
    field.random_second = 143;
    field.selected_defenders = stunned ? 0 : 1;
    const auto keeper = static_cast<std::uint8_t>(side ^ 11u);
    state.scheduling->selected_ids[0] = stunned ? 0 : keeper;
    state.recovery->opposing_player = keeper;
    state.recovery->x_jitter_control = 64;
    state.control->controlled_player = 1;
    state.shot_flight = ShotFlightContext{18, field.ball_cell, 255, false};
    state.ball_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(field.ball_x * 256u + 91u), 31923, 291, 657, 64, 0};
    state.current.clock.remaining = 131;
    field.keepers[0] = {250, 4, 49, static_cast<std::uint8_t>(stunned && side == 11 ? 3 : 0)};
    field.keepers[1] = {250, 204, 49, static_cast<std::uint8_t>(stunned && side == 0 ? 3 : 0)};
    for (auto& player : field.roster) player = {1, 0, 379};
    for (auto& player : field.motion) { player.x = 40011; player.y = 31771; }
    return state;
}

ShotContent outcome_content() {
    ShotContent content{};
    content.experience = ExperienceContent{};
    content.experience->reward_factors.fill(64);
    content.experience->stage_bases.fill(100);
    content.punch_intervals.fill(8);
    content.movement = FieldPhaseContent{};
    content.movement->profiles.speeds.resize(1);
    content.movement->geometry.direction_thresholds.fill(65535);
    return content;
}

void goals() {
    const auto content = outcome_content();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        for (const auto code : {std::uint8_t{0}, std::uint8_t{1}}) {
            for (const bool stunned : {false, true}) {
                auto input = decision(side, code, 0, stunned);
                input.recovery->attack_subtype = code == 0 ? 131 : 194;
                input.scheduling->special_flags = 129;
                input.current.field.teams[1].defense_tactic = 2;
                const auto before = bytes(input);
                const auto goal = resolve_session_keeper_outcome(input, *input.score, content);
                require(goal.event == ShotEvent::goal && goal.state.phase == FieldSessionPhase::goal_celebration_pending &&
                    goal.state.score->left_goals == (side == 0 ? 0 : 255) &&
                    goal.state.score->right_goals == (side == 11 ? 0 : 255) && goal.reward.award == 25,
                    "Keeper goal did not wrap the scorer's score byte and award XP once");
                require(goal.state.current.field.side == side && goal.state.scheduling->special_flags == (side == 11 ? 0 : 129) &&
                    goal.state.current.field.teams[1].defense_tactic == (side == 11 ? 0 : 2) &&
                    goal.state.current.field.roster[12].stamina == (side == 11 ? 256 : 379) &&
                    goal.state.current.field.roster[11].stamina == 379,
                    "Opposing goal special-owner cleanup wrote the wrong side, roster or tactic");
                require(bytes(input) == before, "Scoring changed the source snapshot");
                roundtrip(goal.state);
                const auto restart = acknowledge_session_keeper_goal(goal.state, {64, 0, 128});
                const auto keeper = side == 0 ? 1u : 0u;
                require(restart.phase == FieldSessionPhase::goal_kickoff_pending && restart.score->kickoff == 4 &&
                    restart.current.field.side == (side ^ 11u) && !restart.current.field.keepers[keeper].timer &&
                    !restart.current.field.keepers[keeper].penalty && !restart.current.field.keepers[keeper].stun &&
                    restart.current.field.keepers[keeper].penalty_duration == (side == 0 ? 204 : 4) &&
                    restart.ball_trajectory->y == input.ball_trajectory->y && restart.control->facing == 64 &&
                    restart.current.clock.script_flags == 128 && !restart.keeper_decision,
                    "Acknowledged goal lost the keeper record, fractions, or kickoff boundary");
                roundtrip(restart);
                rejects_unchanged(restart, [&] { acknowledge_session_keeper_goal(restart, {0, 0, 0}); });
                rejects_unchanged(goal.state, [&] { resolve_session_keeper_outcome(goal.state, *goal.state.score, content); });
            }
        }
    }
}

void saves_and_outlets() {
    const auto content = outcome_content();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        auto input = decision(side, 3, 0);
        input.keeper_decision->defense_subtype = 128;
        const auto caught = resolve_session_keeper_outcome(input, *input.score, content);
        require(caught.event == ShotEvent::keeper_catch && caught.request_possession_sound && caught.reward.award == 25 &&
            caught.state.current.field.ball_owner == (side ^ 11u) && caught.state.ball_trajectory->y == 31923 &&
            caught.state.current.field.ball_cell == input.current.field.ball_cell,
            "Catch lost the original position or credited the wrong keeper");
        roundtrip(caught.state);
        rejects_unchanged(caught.state, [&] { prepare_session_keeper_outlet(caught.state); });
        auto known = caught.state;
        known.kickoff_formation = KickoffFormationContext{{133, 107}};
        // Formation coordinates are historical; the keeper can have moved.
        const auto expected_y = std::uint8_t{139};
        const auto outlet = prepare_session_keeper_outlet(known, expected_y);
        require(outlet.recipient == (side == 0 ? 18 : 7) && outlet.state.action->action == 1 &&
            outlet.state.current.field.ball_y == expected_y &&
            outlet.state.current.field.ball_x == (side == 0 ? 204 : 4) &&
            (outlet.state.ball_trajectory->y & 255u) == 179 && outlet.state.recovery->ball_variant == 1,
            "Outlet did not use the recorded keeper coordinates and original receiver rule");
        roundtrip(outlet.state);
        rejects_unchanged(known, [&] { prepare_session_keeper_outlet(known); });
        const auto untracked = prepare_session_keeper_outlet(caught.state, std::uint8_t{107});
        require(untracked.state.current.field.ball_y == 107,
            "Current keeper observation requires no historical formation");
        rejects_unchanged(outlet.state, [&] { prepare_session_keeper_outlet(outlet.state); });

        input.keeper_decision->defense_action = 1;
        const auto punched = resolve_session_keeper_outcome(input, *input.score, content);
        require(punched.event == ShotEvent::keeper_punch && punched.state.phase == FieldSessionPhase::keeper_punch_recovery &&
            punched.state.current.field.ball_cell == input.current.field.ball_cell &&
            (punched.state.ball_trajectory->x & 255u) == 91 && (punched.state.ball_trajectory->y & 255u) == 179 &&
            punched.state.current.field.elapsed == 1 && !punched.state.current.field.selected_defenders,
            "Punch lost the stale cell or original fractions before the recovery scheduler");
        roundtrip(punched.state);
    }
}

void rejected_decisions() {
    const auto content = outcome_content();
    auto unsupported = decision(0, 3, 2);
    rejects_unchanged(unsupported, [&] { resolve_session_keeper_outcome(unsupported, *unsupported.score, content); });
    unsupported.keeper_decision->defense_action = 0;
    unsupported.keeper_decision->defense_subtype = 64;
    rejects_unchanged(unsupported, [&] { resolve_session_keeper_outcome(unsupported, *unsupported.score, content); });
    unsupported.keeper_decision->defense_subtype = 0;
    rejects_unchanged(unsupported, [&] { resolve_session_keeper_outcome(unsupported, {0, 0, 2}, content); });
    unsupported.keeper_decision->result_code = 1;
    unsupported.recovery->attack_subtype = 131;
    const auto turnover=resolve_session_keeper_outcome(unsupported,*unsupported.score,content);
    require(turnover.event==ShotEvent::special_turnover && turnover.state.phase==FieldSessionPhase::keeper_outlet_entry &&
        turnover.state.current.field.side==11 && turnover.state.current.field.ball_owner==unsupported.current.field.ball_owner &&
        turnover.state.current.field.keepers[1].timer==250 && turnover.state.experience->totals==unsupported.experience->totals,
        "Special shot result1 lost the distinct direct-outlet continuation");
    roundtrip(turnover.state);
}

void recovery_and_boundary() {
    const auto content = outcome_content();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        auto input = decision(side, 2, 1);
        input.current.field.random_first = 0;
        input.current.field.random_second = side == 0 ? 3 : 131;
        input.current.field.motion[0].status = 8;
        input.kickoff_formation = KickoffFormationContext{{133, 107}};
        const auto rebound = resolve_session_keeper_outcome(input, *input.score, content).state;
        const auto corner = advance_session_keeper_recovery(rebound, content, 3);
        const auto& restart = corner.recovery.state;
        require(corner.restart == BoundaryRestartKind::corner && restart.phase == FieldSessionPhase::boundary_restart &&
            restart.current.field.ball_x == (side == 0 ? 228 : 28) && restart.current.field.ball_cell == input.current.field.ball_cell &&
            restart.current.field.side == side && !restart.current.field.motion[0].status &&
            !restart.current.field.keepers[0].penalty && !restart.current.field.keepers[1].penalty &&
            (restart.ball_trajectory->x & 255u) == 91 && restart.kickoff_formation->keeper_y[0] == 133,
            "Rebound boundary lost the original side, stale cell, fractions or keeper position");
        roundtrip(restart);
        rejects_unchanged(restart, [&] { advance_session_keeper_recovery(restart, content, 0); });

        auto malformed = bytes(restart);
        const auto field_start = malformed.find("CMJFIELD1");
        require(field_start != std::string::npos, "Rebound snapshot lost its field payload");
        malformed[field_start + 11] = 100; // ball X, leaving cached trajectory X unchanged
        bool rejected = false;
        try { std::istringstream stream(malformed); static_cast<void>(load_phase_session(stream)); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Rebound snapshot accepted ball position inconsistent with its trajectory");

        auto interior = rebound;
        interior.current.field.random_second = side == 0 ? 129 : 1;
        const auto recovered = advance_session_keeper_recovery(interior, content, 1);
        require(!recovered.restart && recovered.recovery.recipient &&
            recovered.recovery.state.phase == FieldSessionPhase::recovered_owner &&
            recovered.recovery.state.control->motion_requested == 1,
            "Interior rebound failed to reach the recorded recovered-owner boundary");
        roundtrip(recovered.recovery.state);
    }
}

void restart_recovery_retains_inactive_caller() {
    const auto content = outcome_content();
    for (const auto side : {std::uint8_t{0}, std::uint8_t{11}}) {
        for (const auto code : {std::uint8_t{2}, std::uint8_t{3}}) {
            auto input = decision(side, code, 1);
            input.current.field.ball_cell = field_cell_at(input.current.field.ball_x, input.current.field.ball_y);
            input.shot_flight->destination = input.current.field.ball_cell;
            input.shot_flight->counter = 102;
            input.action->menu_route = 4;
            input.boundary_restart = BoundaryRestartContext{};
            auto& caller = *input.boundary_restart;
            caller.caller = BoundaryRestartCaller::corner;
            caller.cursor624 = 64;
            caller.raw626 = 19;
            caller.depth627 = 203;
            caller.recipient5fc = 19;
            input.kickoff_formation = KickoffFormationContext{{133, 107}};
            input.current.field.random_first = 0;
            input.current.field.random_second = side == 0 ? 129 : 1;
            const auto handoff = resolve_session_keeper_outcome(input, *input.score, content).state;
            roundtrip(handoff);
            const auto before = bytes(handoff);
            auto ordinary = handoff;
            ordinary.boundary_restart.reset();
            const auto expected = advance_session_keeper_recovery(ordinary, content, 3);
            const auto recovered = advance_session_keeper_recovery(handoff, content, 3);
            const auto& state = recovered.recovery.state;
            require(state.boundary_restart && state.boundary_restart->caller == BoundaryRestartCaller::corner &&
                state.boundary_restart->cursor624 == 64 && state.boundary_restart->raw626 == 19 &&
                state.boundary_restart->depth627 == 203 && state.boundary_restart->recipient5fc == 19 &&
                state.area_sequence_result == code && state.experience->totals == handoff.experience->totals,
                "Keeper recovery discarded inactive restart bytes, actual0612 or repeated XP");
            require(!recovered.restart && recovered.recovery.recipient &&
                state.phase == FieldSessionPhase::recovered_owner && state.control->motion_requested == 3 &&
                (state.ball_trajectory->x & 255u) == 91 && (state.ball_trajectory->y & 255u) == 179 &&
                state.ball_trajectory->vx == handoff.ball_trajectory->vx &&
                state.ball_trajectory->vy == handoff.ball_trajectory->vy &&
                state.kickoff_formation->keeper_y == handoff.kickoff_formation->keeper_y,
                "Restart keeper recovery lost its numeric8C31 result or physical cache");
            auto active = state;
            active.boundary_restart.reset();
            require(bytes(active) == bytes(expected.recovery.state),
                "Inactive restart caller changed the existing keeper recovery arithmetic");
            require(bytes(handoff) == before, "Restart keeper recovery mutated its source");
            roundtrip(state);

            if (code == 2) {
                auto outside = handoff;
                outside.current.field.random_second = side == 0 ? 3 : 131;
                outside.current.field.motion[0].status = 8;
                const auto restarted = advance_session_keeper_recovery(outside, content, 3);
                const auto& boundary = restarted.recovery.state;
                require(restarted.restart == BoundaryRestartKind::corner &&
                    boundary.phase == FieldSessionPhase::boundary_restart && boundary.boundary_restart &&
                    boundary.boundary_restart->caller == BoundaryRestartCaller::corner &&
                    boundary.boundary_restart->raw626 == 19 && boundary.area_sequence_result == 2 &&
                    boundary.current.field.ball_cell == handoff.current.field.ball_cell &&
                    boundary.current.field.ball_x == (side == 0 ? 228 : 28) &&
                    !boundary.current.field.motion[0].status &&
                    (boundary.ball_trajectory->x & 255u) == 91,
                    "Outside keeper rebound discarded its saved caller before actual8CA4 reentry");
                roundtrip(boundary);
            }
        }
    }
}

void original_driver(const char* pack_path) {
    std::ifstream pack(pack_path, std::ios::binary);
    const auto content = load_shot_content(pack);
    constexpr char digits[] = "0123456789abcdef";
    std::string mode, hex;
    unsigned first, second, third, fourth;
    while (std::cin >> mode >> first >> second >> third >> fourth >> hex) {
        if (first > 256 || second > 255 || third > 255 || fourth > 255 || hex.size() % 2 != 0)
            throw std::invalid_argument("Invalid original keeper checkpoint input");
        std::string encoded;
        encoded.reserve(hex.size() / 2);
        const auto nibble = [&](char c) {
            const auto found = std::string_view(digits).find(c);
            if (found == std::string_view::npos) throw std::invalid_argument("Invalid keeper checkpoint digit");
            return found;
        };
        for (std::size_t i = 0; i < hex.size(); i += 2)
            encoded.push_back(static_cast<char>(16 * nibble(hex[i]) + nibble(hex[i + 1])));
        std::istringstream source(encoded, std::ios::binary);
        const auto input = load_phase_session(source);
        auto state = input;
        int event = -1;
        if (mode == "outcome") {
            auto result = resolve_session_keeper_outcome(input, *input.score, content);
            event = static_cast<int>(result.event);
            state = std::move(result.state);
        } else if (mode == "goal") {
            state = acknowledge_session_keeper_goal(input, {static_cast<std::uint8_t>(first),
                static_cast<std::uint8_t>(second), static_cast<std::uint8_t>(third), static_cast<std::uint8_t>(fourth)});
        } else if (mode == "recovery") {
            auto result = advance_session_keeper_recovery(input, content, static_cast<std::uint8_t>(first));
            if (result.restart) event = static_cast<int>(*result.restart);
            state = std::move(result.recovery.state);
        } else if (mode == "outlet") {
            auto result = prepare_session_keeper_outlet(input,
                first == 256 ? std::nullopt : std::optional{static_cast<std::uint8_t>(first)});
            event = result.recipient;
            state = std::move(result.state);
        } else {
            throw std::invalid_argument("Unknown original keeper checkpoint mode");
        }
        roundtrip(state);
        std::cout << event << ' ';
        for (const auto value : bytes(state)) {
            const auto byte = static_cast<unsigned char>(value);
            std::cout << digits[byte >> 4] << digits[byte & 15u];
        }
        std::cout << '\n';
    }
    if (!std::cin.eof()) throw std::invalid_argument("Malformed original keeper checkpoint input");
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--original") {
            original_driver(argv[2]);
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("Usage: keeper-outcome-session-tests [--original PACK]");
        restart_recovery_retains_inactive_caller();
        goals();
        saves_and_outlets();
        rejected_decisions();
        recovery_and_boundary();
        std::cout << "General keeper outcome checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
