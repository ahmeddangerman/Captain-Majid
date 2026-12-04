#include "captain/period_session.hpp"
#include "captain/defender_selection.hpp"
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

void check_submodule_period_ends(const Fixture& fixture) {
    constexpr FieldSessionPhase period_ends[] = {
        FieldSessionPhase::period_end,
        FieldSessionPhase::keeper_area_contact_period_end,
        FieldSessionPhase::keeper_area_prefix_period_end,
        FieldSessionPhase::area_pass_nonterminal_period_end,
        FieldSessionPhase::area_pass_terminal_period_end,
        FieldSessionPhase::area_pass_capture_period_end,
        FieldSessionPhase::area_pass_blocked_period_end,
        FieldSessionPhase::shot_pass_period_end,
        FieldSessionPhase::area_action4_period_end,
        FieldSessionPhase::area_action4_restart_period_end
    };
    for (const auto p : period_ends) {
        require(is_classic_period_end_phase(p), "is_classic_period_end_phase missed a period-end phase");
        require(!is_classic_period_session_phase(p),
                "Sub-module or generic period_end must remain separate from stopped post-display phases");
    }
    for (const auto p : {FieldSessionPhase::observed_period_display, FieldSessionPhase::control_ready,
                         FieldSessionPhase::keeper_area_contact_added_time, FieldSessionPhase::shot_pass_added_time}) {
        require(!is_classic_period_end_phase(p), "Non-period-end phase falsely classified as period_end");
    }

    auto make_lifecycle_base = [](std::uint8_t side, std::uint8_t owner) {
        PhaseSessionState s{};
        s.lifecycle = ClassicMatchLifecycleContext{ClassicMatchLifecycleStage::timed_match, std::uint8_t{0}, std::uint8_t{11}, std::uint8_t{3}, std::nullopt};
        s.current.clock = {0, 0, 0, 128, 129};
        auto& f = s.current.field;
        f.side = side; f.ball_owner = owner;
        f.ball_x = side ? std::uint8_t{60} : std::uint8_t{180}; f.ball_y = 124;
        f.ball_cell = field_cell_at(f.ball_x, f.ball_y);
        f.elapsed = 1;
        for (auto& player : f.roster) player = {2, 0, 400};
        for (auto& m : f.motion) {
            m.x = static_cast<std::uint16_t>((unsigned(f.ball_x) << 8) | 17u);
            m.y = static_cast<std::uint16_t>((124u << 8) | 211u);
        }
        s.score = MatchScoreContext{1, 1, 0};
        s.experience = ExperienceState{};
        s.experience->totals[10] = 0x0100;
        s.action = ActionContext{1, 1, 0, 0, 0, 0, 0, 5};
        s.recovery = RecoveryContext{1, 0, 0, 1, 0, 3};
        s.control = ControlContext{1, 64, 0, 0, 0, 0, 0};
        s.scheduling = SchedulingContext{};
        return s;
    };

    auto verify_retired = [&](const PhaseSessionState& s, const char* label,
                              std::optional<std::uint8_t> expected_61a = std::nullopt) {
        validate_phase_session(s);
        const auto display = fixture.advance(roundtrip(s), {}, ClassicPeriodEvent::tick);
        const auto& out = display.state;
        require(out.phase == FieldSessionPhase::observed_period_display &&
                !out.current.clock.ball_mode && !out.current.clock.script_flags &&
                !out.pending && !out.shot_progress && !out.clearance_flight && !out.clearance_race &&
                !out.restart_options && !out.boundary_restart && !out.shot_flight && !out.sampled_field_pass &&
                !out.ball_trajectory && !out.keeper_decision && !out.kickoff_formation &&
                !out.kickoff_receiver && !out.keeper_area && !out.area_defense && !out.area_ai_target &&
                !out.area_contact && !out.area_action4_restart && !out.area_action4_restart_power &&
                !out.area_action4_restart_pass_counter && !out.area_pass_contact &&
                (!out.special_move_context || !out.special_move_context->menu),
                label);
        if (expected_61a) {
            require(out.special_move_context && out.special_move_context->retained_area_counter61a == expected_61a,
                    "keeper_area counter $061A was not transferred before retiring keeper_area");
        }
        (void)roundtrip(out);
        const auto dispatch = fixture.advance(out, {});
        require(dispatch.state.phase == FieldSessionPhase::observed_period_dispatch, label);
        (void)roundtrip(dispatch.state);
    };

    // Generic period_end with kickoff_formation.
    {
        auto s = make_lifecycle_base(0, 6);
        s.phase = FieldSessionPhase::period_end;
        s.kickoff_formation = KickoffFormationContext{{124, 132}};
        verify_retired(s, "Generic period_end with kickoff_formation did not retire cleanly");
    }

    // 1-2. keeper_area_contact_period_end (85) & keeper_area_prefix_period_end (92)
    {
        auto base85 = make_lifecycle_base(11, 17);
        base85.phase = FieldSessionPhase::keeper_area_contact_period_end;
        base85.action->action = 0; base85.action->menu_route = 1; base85.action->cursor = 1;
        base85.current.field.selected_defenders = 1;
        base85.scheduling->selected_ids = {1, 0, 0, 0, 0};
        base85.recovery->opposing_player = 1;
        base85.control->facing = 0; base85.control->motion_requested = 16;
        base85.keeper_area = KeeperAreaContext{255};
        base85.area_defense = KeeperAreaDefenseContext{{3, 255, 255, 255}, {0, 0, 0, 0}, 0, 0};
        base85.area_ai_target = PhaseSessionState::AreaAiTarget{0, 0, 20};
        base85.area_sequence_result = 1;
        base85.area_contact = AreaContactContext{0, 3, 0, 0, 15, 20, 4, 1, 80, 1, false};
        base85.special_move_context = SpecialMoveSessionContext{};
        base85.special_move_context->prepared_strength32 = std::uint16_t{15};
        base85.special_move_context->move_cost43f = std::uint16_t{20};
        base85.special_move_context->defense_effect445 = std::uint8_t{0};
        base85.special_move_context->defense_subtype43e = std::uint8_t{0};
        base85.keeper_menu_action = std::uint8_t{3};
        verify_retired(base85, "keeper_area_contact_period_end (85) failed retirement", std::uint8_t{255});

        auto base92 = base85;
        base92.phase = FieldSessionPhase::keeper_area_prefix_period_end;
        base92.area_contact.reset();
        base92.area_defender_cursor = 1;
        base92.special_move_context->prepared_strength32.reset();
        verify_retired(base92, "keeper_area_prefix_period_end (92) failed retirement", std::uint8_t{255});
    }

    // 3-6. area_pass_nonterminal_period_end (122), area_pass_terminal_period_end (127),
    //      area_pass_capture_period_end (145), area_pass_blocked_period_end (149)
    {
        auto pass_base = make_lifecycle_base(11, 17);
        pass_base.action->action = 1; pass_base.action->menu_route = 1;
        pass_base.saved_ball_flight_flag = 1;
        pass_base.area_ai_target = PhaseSessionState::AreaAiTarget{18, pass_base.current.field.ball_cell, 20};
        pass_base.shot_flight = ShotFlightContext{4, pass_base.current.field.ball_cell, 255, false};
        pass_base.ball_trajectory = BallTrajectoryContext{
            static_cast<std::uint16_t>((unsigned(pass_base.current.field.ball_x) << 8) | 17u),
            static_cast<std::uint16_t>((124u << 8) | 211u), 0, 0, 3, 1};
        pass_base.current.field.selected_defenders = 1;
        pass_base.scheduling->selected_ids = {1, 0, 0, 0, 0};
        pass_base.recovery->opposing_player = 1;
        pass_base.area_pass_contact = AreaPassContactContext{1, 30};

        auto p122 = pass_base;
        p122.phase = FieldSessionPhase::area_pass_nonterminal_period_end;
        p122.area_sequence_result = 1;
        p122.area_contact = AreaContactContext{0, 2, 0, 0, 12, 30, 3, 0, 80, 1, false};
        verify_retired(p122, "area_pass_nonterminal_period_end (122) failed retirement");

        auto p127 = pass_base;
        p127.phase = FieldSessionPhase::area_pass_terminal_period_end;
        p127.area_sequence_result = 2;
        p127.area_contact = AreaContactContext{0, 2, 0, 0, 12, 30, 8, 2, 70, 2, false};
        verify_retired(p127, "area_pass_terminal_period_end (127) failed retirement");

        auto p145 = pass_base;
        p145.phase = FieldSessionPhase::area_pass_capture_period_end;
        p145.current.field.side = 0; p145.current.field.ball_owner = 1;
        p145.current.field.selected_defenders = 0; p145.scheduling->selected_ids.fill(0);
        p145.recovery->ball_variant = 0; p145.area_sequence_result = 3;
        p145.area_contact = AreaContactContext{0, 2, 0, 0, 12, 30, 8, 2, 70, 3, false};
        verify_retired(p145, "area_pass_capture_period_end (145) failed retirement");

        auto p149 = p145;
        p149.phase = FieldSessionPhase::area_pass_blocked_period_end;
        p149.area_sequence_result = 2;
        p149.area_contact->result = 2;
        verify_retired(p149, "area_pass_blocked_period_end (149) failed retirement");
    }

    // 7. shot_pass_period_end (159)
    {
        auto p159 = make_lifecycle_base(0, 7);
        p159.phase = FieldSessionPhase::shot_pass_period_end;
        p159.action->action = 0; p159.action->menu_route = 0;
        p159.saved_ball_flight_flag = 1;
        p159.recovery->ball_variant = 0; p159.recovery->opposing_player = 12;
        p159.current.field.selected_defenders = 1;
        p159.scheduling->selected_ids = {12, 0, 0, 0, 0};
        p159.human_defense_choices = HumanDefenseChoices{};
        p159.human_defense_choices->actions = {2, 255, 255, 255, 255};
        p159.shot_flight = ShotFlightContext{10, p159.current.field.ball_cell, 255, true};
        p159.ball_trajectory = BallTrajectoryContext{
            static_cast<std::uint16_t>((unsigned(p159.current.field.ball_x) << 8) | 17u),
            static_cast<std::uint16_t>((124u << 8) | 211u), 0, 0, 3, 1};
        p159.area_pass_contact = AreaPassContactContext{0, 32};
        p159.area_sequence_result = 0;
        p159.area_contact = AreaContactContext{0, 2, 0, 0, 16, 32, 0, 0, 255, 0, false};
        verify_retired(p159, "shot_pass_period_end (159) failed retirement");
    }

    // 8-9. area_action4_period_end (168) & area_action4_restart_period_end (184)
    {
        auto p168 = make_lifecycle_base(11, 17);
        p168.phase = FieldSessionPhase::area_action4_period_end;
        p168.action->action = 4; p168.action->menu_route = 1;
        p168.recovery->ball_variant = 0;
        p168.area_defense = KeeperAreaDefenseContext{};
        p168.area_ai_target = PhaseSessionState::AreaAiTarget{};
        p168.area_sequence_result = 0;
        p168.special_move_context = SpecialMoveSessionContext{};
        p168.special_move_context->story_stage2b = std::uint8_t{3};
        verify_retired(p168, "area_action4_period_end (168) failed retirement");

        auto p184 = make_lifecycle_base(11, 14);
        p184.phase = FieldSessionPhase::area_action4_restart_period_end;
        p184.action->action = 4; p184.action->menu_route = 3;
        p184.recovery->ball_variant = 0; p184.recovery->opposing_player = 0;
        p184.current.field.elapsed = 19;
        p184.current.field.selected_defenders = 1; p184.scheduling->selected_ids = {0, 0, 0, 0, 0};
        p184.area_defense = KeeperAreaDefenseContext{};
        p184.area_ai_target = PhaseSessionState::AreaAiTarget{};
        p184.area_sequence_result = 1;
        p184.area_contact = AreaContactContext{0, 6, 0, 0, 15, 20, 4, 1, 90, 1, false};
        p184.area_action4_restart = AreaAction4RestartContext{1, 0, 6};
        p184.area_action4_restart_power = AreaAction4RestartPowerContext{20, 21};
        p184.special_move_context = SpecialMoveSessionContext{};
        p184.special_move_context->story_stage2b = std::uint8_t{3};
        verify_retired(p184, "area_action4_restart_period_end (184) failed retirement");
    }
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
        check_submodule_period_ends(fixture);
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
