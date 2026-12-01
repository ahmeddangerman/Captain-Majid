#include "captain/period_session.hpp"
#include "captain/field_state_io.hpp"
#include "captain/phase_session_io.hpp"
#include "captain/shot_content.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace captain;

namespace {

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::string snapshot(const PhaseSessionState& state) {
    std::ostringstream output;
    write_phase_session(output, state);
    return output.str();
}

PhaseSessionState roundtrip(const PhaseSessionState& state) {
    const auto bytes = snapshot(state);
    std::istringstream input(bytes);
    auto restored = load_phase_session(input);
    require(snapshot(restored) == bytes, "period state changed on save/reload");
    return restored;
}

struct Fixture {
    FieldPlayerProfiles field{};
    GoalkeeperProfiles keeper{};
    WorldStepContent world{};

    Fixture() {
        field.skills.resize(1);
        keeper.skills.resize(1);
        world.stamina_curve.fill(400);
    }

    PeriodSessionResult advance(const PhaseSessionState& state, const ClassicPeriodSessionInput& context,
                                ClassicPeriodEvent event = ClassicPeriodEvent::presentation_complete) const {
        return transition_classic_period_session(state, event, context, field, keeper, &world);
    }
};

PhaseSessionState period_end() {
    PhaseSessionState state{};
    state.phase = FieldSessionPhase::period_end;
    state.current.clock = {0, 1, 128, 64, 129};
    auto& field = state.current.field;
    field.side = 11;
    field.ball_owner = 17;
    field.ball_x = 61;
    field.ball_y = 158;
    field.ball_cell = 117;
    field.elapsed = 2;
    field.movement_region = 129;
    field.keepers[0] = {23, 24, 25, 6};
    field.motion[0] = {2048, 4096, 19, 2};
    for (unsigned player = 0; player <= 10; ++player) field.roster[player] = {1, 0, 200};
    field.roster[0] = {1, 0, 170};
    field.roster[2] = {32, 0, 200};
    state.score = MatchScoreContext{2, 2, 4};
    state.action = ActionContext{5, 2, 7, 4, 3, 2, 8, 12};
    state.recovery = RecoveryContext{5, 7, 8, 1, 0, 9};
    state.control = ControlContext{4, 64, 7, 37, 0x8978, 11, 2};
    state.scheduling = SchedulingContext{4, 1, 0, {}};
    state.experience.emplace();
    state.experience->totals[10] = 0x3478;
    return state;
}

void check_interval(const Fixture& fixture, ClassicMatchPeriod finished, std::uint8_t next_period,
                    std::uint16_t clock, std::uint8_t kickoff_side, std::uint16_t stamina) {
    const auto input = period_end();
    const auto before = snapshot(input);
    ClassicPeriodSessionInput context{finished, {0, 3, 11}, std::nullopt, 0x2468};
    auto display = fixture.advance(input, {}, ClassicPeriodEvent::tick);
    require(display.state.phase == FieldSessionPhase::observed_period_display && !display.resolution &&
            display.presentation.size() == 1 && display.presentation[0].kind == ControlPresentationKind::display &&
            display.presentation[0].id == 51 && !display.state.current.clock.ball_mode &&
            !display.state.current.clock.script_flags && display.state.current.clock.extra_time == 1,
            "period end must request display51 and preserve the original unstored added-time byte");
    auto dispatch = fixture.advance(roundtrip(display.state), {});
    require(dispatch.state.phase == FieldSessionPhase::observed_period_dispatch && !dispatch.resolution &&
            dispatch.state.experience->totals[10] == 0x78 && !dispatch.state.control->facing &&
            !dispatch.state.control->motion_requested && !dispatch.state.control->display_parameter,
            "period display acknowledgement must reach dispatcher after original writes");
    auto recovered = fixture.advance(roundtrip(dispatch.state), context);
    require(recovered.state.phase == FieldSessionPhase::observed_interval_stamina && recovered.resolution &&
            recovered.state.current.field.roster[1].stamina == stamina &&
            recovered.state.current.field.motion[0].status == 2,
            "interval recovery must precede field restart and leave other field state in place");
    auto restart = fixture.advance(roundtrip(recovered.state), context);
    require(restart.state.phase == FieldSessionPhase::observed_interval_restart &&
            restart.state.current.clock.remaining == clock && !restart.state.current.clock.extra_time &&
            restart.state.score->kickoff == next_period && restart.state.score->left_goals == 2 &&
            restart.state.current.field.side == 0 && !restart.state.current.field.ball_x &&
            !restart.state.current.field.ball_y && !restart.state.current.field.ball_cell &&
            !restart.state.current.field.elapsed && !restart.state.current.field.movement_region &&
            !restart.state.current.field.selected_defenders && !restart.state.scheduling->field_cycle &&
            !restart.state.scheduling->energy_cycle && !restart.state.control->last_carrier_cell &&
            !restart.state.control->travel_accumulator && !restart.state.action->auxiliary &&
            restart.state.area_sequence_result == 0 && !restart.state.saved_ball_flight_flag &&
            restart.state.action->move_effect == 2 && restart.state.action->move_flags == 8 &&
            restart.state.experience->totals[10] == 0x100,
            "interval reset must clear the original scratch as a separate checkpoint");
    auto kickoff = fixture.advance(roundtrip(restart.state), context);
    require(kickoff.state.phase == FieldSessionPhase::goal_kickoff_pending && is_classic_interval_kickoff(kickoff.state) &&
            kickoff.state.current.field.side == kickoff_side && kickoff.state.current.field.ball_owner == 17 &&
            !kickoff.state.current.field.motion[0].status && !kickoff.state.current.field.keepers[0].penalty &&
            !kickoff.state.current.field.keepers[0].stun && kickoff.state.current.field.keepers[0].timer == 23 &&
            kickoff.state.control->travel_accumulator == 0x2468,
            "kickoff acknowledgement must apply only observed status/side/travel writes");
    roundtrip(kickoff.state);
    require(snapshot(input) == before, "successful period transition changed its source state");

    auto no_travel = context;
    no_travel.kickoff_display_travel.reset();
    const auto clean_restart = snapshot(restart.state);
    bool rejected = false;
    try { fixture.advance(restart.state, no_travel); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected && snapshot(restart.state) == clean_restart, "absent display travel observation must reject atomically");

    auto malformed = restart.state;
    malformed.current.field.ball_x = 47;
    rejected = false;
    try { validate_phase_session(malformed); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "interval restart validator accepted nonzero ball scratch");

    malformed = restart.state;
    malformed.current.clock.remaining = 179;
    rejected = false;
    try { validate_phase_session(malformed); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "interval restart validator accepted an unsupported period duration");

    for (const auto corrupt : std::array<void(*)(PhaseSessionState&), 16>{{
        [](auto& s){s.action->power=0x1234;}, [](auto& s){s.action->menu_route=1;},
        [](auto& s){s.action->cursor=1;}, [](auto& s){s.action->flash_counter=1;},
        [](auto& s){s.action->auxiliary=1;}, [](auto& s){s.scheduling->energy_cycle=9;},
        [](auto& s){s.control->decision_timer=1;}, [](auto& s){s.control->controlled_player=1;},
        [](auto& s){s.control->last_carrier_cell=1;}, [](auto& s){s.control->display_parameter=1;},
        [](auto& s){s.control->motion_requested=1;}, [](auto& s){s.control->travel_accumulator=1;},
        [](auto& s){s.saved_ball_flight_flag=1;},
        [](auto& s){s.area_sequence_result=255;}, [](auto& s){s.control->facing=64;},
        [](auto& s){s.experience->totals[10]&=255u;},
    }}) {
        auto corrupt_state = restart.state;
        corrupt(corrupt_state);
        rejected = false;
        try { roundtrip(corrupt_state); } catch(const std::invalid_argument&) { rejected = true; }
        require(rejected, "A corrupt interval reset field roundtripped");
    }
    if(next_period == 1 && clock == 180) {
        auto legacy = restart.state;
        legacy.area_sequence_result = 3;
        legacy.saved_ball_flight_flag = 1;
        const auto legacy_bytes = snapshot(legacy);
        require(snapshot(roundtrip(legacy)) == legacy_bytes, "Archived interval encoding was rewritten on reload");
        const auto continued = fixture.advance(legacy, context).state;
        require(!continued.area_sequence_result && !continued.saved_ball_flight_flag,
                "Advancing an old interval did not canonicalize the consumed original bytes");
    }

    std::istringstream truncated(clean_restart.substr(0, clean_restart.size() - 1));
    rejected = false;
    try { load_phase_session(truncated); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "truncated period restart snapshot was accepted");
}

void check_terminal(const Fixture& fixture, ClassicMatchPeriod finished, MatchScoreContext score,
                    FieldSessionPhase final_phase, std::optional<ClassicMatchOutcome> expected) {
    auto input = period_end();
    input.score.reset();
    input.control.reset();
    ClassicPeriodSessionInput context{finished, {0, 3, 0}, score};
    const auto display = fixture.advance(input, {}, ClassicPeriodEvent::tick);
    const auto dispatch = fixture.advance(roundtrip(display.state), {});
    const auto terminal = fixture.advance(roundtrip(dispatch.state), context);
    require(terminal.state.phase == final_phase && terminal.resolution && terminal.resolution->outcome == expected &&
            terminal.state.score->left_goals == score.left_goals && terminal.state.score->right_goals == score.right_goals,
            "period dispatch lost the full-time decision or explicit saved score");
    roundtrip(terminal.state);
    bool rejected = false;
    try { fixture.advance(terminal.state, context); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "a pending full-time or shootout outcome must not re-enter period dispatch");
}

void check_special_flag_provenance() {
    const Fixture fixture;
    ClassicPeriodSessionInput context{};
    context.kickoff_display_travel = 0x2468;
    auto source = period_end();
    source.scheduling.reset();
    source.current.field.teams[1].defense_tactic = 2;
    source.current.field.roster[12].stamina = 0x017b;
    auto displayed = fixture.advance(source, {}, ClassicPeriodEvent::tick);
    auto dispatch = fixture.advance(displayed.state, {});
    auto recovered = fixture.advance(dispatch.state, context);
    auto restart = fixture.advance(recovered.state, context);
    const auto original = snapshot(restart.state);
    bool rejected = false;
    try { fixture.advance(restart.state, context); } catch(const std::invalid_argument&) { rejected = true; }
    require(rejected && snapshot(restart.state) == original,
            "Missing original special flags were silently treated as zero");
    context.captured_special_flags = 0;
    const auto ordinary = fixture.advance(restart.state, context).state;
    require(ordinary.current.field.teams[1].defense_tactic == 2 &&
            ordinary.current.field.roster[12].stamina == 0x017b,
            "An explicit zero special flag changed opponent state");
    context.captured_special_flags = 128;
    const auto cleared = fixture.advance(restart.state, context).state;
    require(!cleared.current.field.teams[1].defense_tactic &&
            cleared.current.field.roster[12].stamina == 0x0100,
            "An observed negative special flag did not clear the original opponent state");
    auto conflicting = restart.state;
    conflicting.scheduling = SchedulingContext{};
    const auto conflicting_bytes = snapshot(conflicting);
    rejected = false;
    try { fixture.advance(conflicting, context); } catch(const std::invalid_argument&) { rejected = true; }
    require(rejected && snapshot(conflicting) == conflicting_bytes,
            "Captured special flags contradicted the saved scheduling byte");
}

void check_corrupt_reset_snapshot() {
    const Fixture fixture;
    ClassicPeriodSessionInput context{};
    auto state = fixture.advance(period_end(), {}, ClassicPeriodEvent::tick).state;
    state = fixture.advance(state, {}).state;
    state = fixture.advance(state, context).state;
    state = fixture.advance(state, context).state;
    require(state.experience->totals[10] == 256, "Original interval reset retained the low scratch byte at 0468");
    state.action->power = 0x1234;
    bool rejected = false;
    try { roundtrip(state); } catch(const std::invalid_argument&) { rejected = true; }
    require(rejected, "A corrupt interval reset power roundtripped");
}

void write_projection(const std::filesystem::path& filename, const PhaseSessionState& state) {
    const auto bytes = snapshot(state);
    const auto contexts = static_cast<unsigned>(state.phase) >= 256u ? 265u : 264u;
    std::ofstream output(filename, std::ios::binary);
    output << bytes.substr(11, 247) << bytes.substr(contexts, 60);
    output.put(static_cast<char>(state.area_defender_cursor));
    output.put(static_cast<char>(state.saved_ball_flight_flag));
    if(state.phase == FieldSessionPhase::observed_interval_restart || state.phase == FieldSessionPhase::goal_kickoff_pending)
        output.put(static_cast<char>(state.area_sequence_result));
    require(static_cast<bool>(output), "could not write original period comparison projection");
}

template <typename T> int encoded(std::optional<T> value) {
    return value ? static_cast<int>(*value) : -1;
}

void write_resolution(std::ostream& output, const std::string& id, const ClassicPeriodResolution& result) {
    output << id << ' ' << static_cast<unsigned>(result.action) << ' ' << encoded(result.next_period) << ' '
           << result.next_clock_remaining << ' ' << static_cast<unsigned>(result.next_kickoff_side) << ' '
           << static_cast<unsigned>(result.stamina_recovery_index) << ' ' << encoded(result.outcome) << ' '
           << encoded(result.result_route) << ' ' << encoded(result.penalty_first_kicker_side) << '\n';
}

// Private verifier driver. ROM RAM projection and expected routes come from
// tools/check_classic_period_original.py, while the default tests stay ROM-free.
void run_original_period_cases(const char* pack_name, const char* directory) {
    const std::filesystem::path root(directory);
    std::ifstream pack_file(pack_name, std::ios::binary);
    const auto pack = load_shot_content(pack_file);
    require(pack.world_step.has_value(), "period original comparison requires world-step content");
    std::ifstream cases(root / "cases.txt");
    std::ofstream outcomes(root / "native.txt");
    std::string id;
    unsigned full_trace, period, stage, team, opening, home, away, kickoff, flags;
    int penalty_random, travel;
    unsigned count = 0;
    while (cases >> id >> full_trace >> period >> stage >> team >> opening >> home >> away >> kickoff >> flags >> penalty_random >> travel) {
        MatchScoreContext score{static_cast<std::uint8_t>(home), static_cast<std::uint8_t>(away), static_cast<std::uint8_t>(kickoff)};
        ClassicPeriodSessionInput transition{};
        transition.finished_period = static_cast<ClassicMatchPeriod>(period);
        transition.original = {static_cast<std::uint8_t>(stage), static_cast<std::uint8_t>(team), static_cast<std::uint8_t>(opening)};
        if (penalty_random >= 0) transition.original.penalty_start_random = static_cast<std::uint8_t>(penalty_random);
        if (travel >= 0) transition.kickoff_display_travel = static_cast<std::uint16_t>(travel);
        const auto resolution = resolve_original_classic_period_end(transition.finished_period, score, transition.original);
        write_resolution(outcomes, id, resolution);
        ++count;
        if (!full_trace) continue;
        const auto path = root / id;
        std::ifstream original(path / "input.cmjsession", std::ios::binary);
        auto input = load_phase_session(original);
        input.score = score;
        const auto step = [&](const PhaseSessionState& state, ClassicPeriodEvent event = ClassicPeriodEvent::presentation_complete) {
            auto next = transition_classic_period_session(state, event, transition,
                pack.field_players, pack.goalkeepers, &*pack.world_step);
            next.state = roundtrip(next.state);
            return next;
        };
        try {
            auto display = step(input, ClassicPeriodEvent::tick);
            require(display.state.phase == FieldSessionPhase::observed_period_display && display.presentation.size() == 1 &&
                display.presentation[0].kind == ControlPresentationKind::display && display.presentation[0].id == 51,
                "unexpected display request");
            write_projection(path / "display.native", display.state);
            auto dispatch = step(display.state);
            require(dispatch.state.phase == FieldSessionPhase::observed_period_dispatch, "unexpected period dispatch phase");
            write_projection(path / "dispatch.native", dispatch.state);
            auto decision = step(dispatch.state);
            std::ofstream decision_out(path / "decision.native");
            write_resolution(decision_out, id, *decision.resolution);
            if (resolution.action == ClassicPeriodActionKind::start_next_period) {
                require(decision.state.phase == FieldSessionPhase::observed_interval_stamina, "unexpected interval stamina phase");
                std::ofstream stamina(path / "stamina.native", std::ios::binary);
                for (unsigned player = 0; player <= 10; ++player) {
                    const auto remaining = decision.state.current.field.roster[player].stamina;
                    stamina.put(static_cast<char>(remaining & 255u));
                    stamina.put(static_cast<char>(remaining >> 8));
                }
                auto restart = step(decision.state);
                require(restart.state.phase == FieldSessionPhase::observed_interval_restart, "unexpected interval restart phase");
                write_projection(path / "restart.native", restart.state);
                auto next = step(restart.state);
                require(next.state.phase == FieldSessionPhase::goal_kickoff_pending, "unexpected interval kickoff pending phase");
                write_projection(path / "kickoff.native", next.state);
                std::ofstream field(path / "field.native", std::ios::binary);
                write_field_state(field, prepare_classic_next_period_field(input.current.field, resolution,
                    pack.field_players, pack.goalkeepers, *pack.world_step, transition.original, static_cast<std::uint8_t>(flags)));
            } else {
                const auto expected = resolution.action == ClassicPeriodActionKind::finish_match
                    ? FieldSessionPhase::match_result_pending : FieldSessionPhase::penalty_shootout_pending;
                require(decision.state.phase == expected, "unexpected terminal phase");
            }
        } catch (const std::exception& error) {
            throw std::runtime_error(id + ": " + error.what());
        }
    }
    require(cases.eof() && count && static_cast<bool>(outcomes), "invalid original period case list");
    std::cout << "Produced native period comparisons for " << count << " inputs\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 4 && std::string(argv[1]) == "--original") {
            run_original_period_cases(argv[2], argv[3]);
            return 0;
        }
        if(argc == 2 && std::string_view(argv[1]) == "--review-flags") {
            check_special_flag_provenance();
            return 0;
        }
        if(argc == 2 && std::string_view(argv[1]) == "--review-reset") {
            check_corrupt_reset_snapshot();
            return 0;
        }
        require(argc == 1, "usage: period-session-tests [--original PACK PRIVATE_CASE_DIRECTORY]");
        const Fixture fixture;
        check_special_flag_provenance();
        check_interval(fixture, ClassicMatchPeriod::first_half, 1, 180, 0, 250);
        check_interval(fixture, ClassicMatchPeriod::second_half, 2, 90, 11, 300);
        check_interval(fixture, ClassicMatchPeriod::extra_first_half, 3, 90, 0, 200);
        check_terminal(fixture, ClassicMatchPeriod::second_half, {3, 2, 4}, FieldSessionPhase::match_result_pending,
                       ClassicMatchOutcome::home_win);
        check_terminal(fixture, ClassicMatchPeriod::extra_second_half, {3, 4, 4}, FieldSessionPhase::match_result_pending,
                       ClassicMatchOutcome::away_win);
        check_terminal(fixture, ClassicMatchPeriod::extra_second_half, {3, 3, 4}, FieldSessionPhase::penalty_shootout_pending,
                       std::nullopt);
        std::cout << "PASS period_session_tests\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
