#include "captain/field_encounter_session.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <array>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace captain;
using Ram = std::array<std::uint8_t, 2048>;
void require(bool condition, const char* message) { if (!condition) throw std::invalid_argument(message); }
unsigned word(const Ram& r, unsigned a) { return unsigned(r[a]) | (unsigned(r[a + 1]) << 8); }
Ram decode(const std::string& text) {
    require(text.size() == 4096, "Expected private 2048-byte RAM capture");
    const auto nibble = [](char c) -> unsigned {
        if (c >= '0' && c <= '9') return unsigned(c - '0');
        if (c >= 'a' && c <= 'f') return unsigned(c - 'a' + 10);
        throw std::invalid_argument("Malformed private RAM hex");
    };
    Ram r{};
    for (unsigned i = 0; i != r.size(); ++i) r[i] = static_cast<std::uint8_t>(nibble(text[2 * i]) * 16 + nibble(text[2 * i + 1]));
    return r;
}
PhaseSessionState captured(const Ram& r) {
    PhaseSessionState s{};
    auto& f = s.current.field;
    f.side = r[0x5fb]; f.ball_owner = r[0x441]; f.ball_x = r[0x635]; f.ball_y = r[0x637]; f.ball_cell = r[0x5fe];
    f.elapsed = r[0x5ff]; f.random_first = r[0xe2]; f.random_second = r[0xe3];
    f.selected_defenders = r[0x600]; f.movement_region = r[0x62a];
    f.teams = {{{r[0x2c], r[0x2d]}, {r[0x2e], r[0x2f]}}};
    for (unsigned id = 0; id != 22; ++id) {
        const auto b = 0x300u + id * 12u;
        f.roster[id] = {r[b], r[b + 3], static_cast<std::uint16_t>(word(r, b + 1))};
        if (id == 0 || id == 11) f.keepers[id == 0 ? 0 : 1] = {r[b + 5], r[b + 6], r[b + 7], r[b + 10]};
        else f.motion[field_motion_index(static_cast<std::uint8_t>(id))] = {
            static_cast<std::uint16_t>(word(r, b + 5)), static_cast<std::uint16_t>(word(r, b + 7)), r[b + 9], r[b + 10]};
    }
    s.current.clock = {static_cast<std::uint16_t>(word(r, 0x5f7)), r[0x5f9], r[0x63e], r[0x615], r[0x62d]};
    s.score = MatchScoreContext{r[0x28], r[0x29], r[0x629]};
    s.current.shared_recovery_flags = r[0x449]; s.current.shared_recovery_timer = r[0x44a];
    s.experience = ExperienceState{}; s.experience->campaign = r[0x2a]; s.experience->opponent_stage = r[0x26];
    for (unsigned i = 0; i != 11; ++i) s.experience->totals[i] = static_cast<std::uint16_t>(word(r, 0x454 + i * 2));
    s.recovery = RecoveryContext{r[0x442], r[0x43c], r[0x44c], r[0x44e], r[0x446], r[0x62c]};
    s.control = ControlContext{r[0x614], r[0x517], r[0x5fd], r[0x617], static_cast<std::uint16_t>(word(r, 0x642)), r[0x8e], r[0x532]};
    s.scheduling = SchedulingContext{r[0x613], r[0x618], r[0x44b], {}};
    for (unsigned i = 0; i != 5; ++i) s.scheduling->selected_ids[i] = r[0x601 + i];
    s.action = ActionContext{r[0x43b], r[0x621], r[0x61e], r[0x61f], r[0x628], r[0x444], r[0x443], static_cast<std::uint16_t>(word(r, 0x61c))};
    s.area_defender_cursor = r[0x616]; s.area_sequence_result = r[0x612]; s.saved_ball_flight_flag = r[0x61b];
    return s;
}
BallTrajectoryContext trajectory(const Ram& r) {
    return {static_cast<std::uint16_t>(word(r, 0x634)), static_cast<std::uint16_t>(word(r, 0x636)),
            static_cast<std::uint16_t>(word(r, 0x639)), static_cast<std::uint16_t>(word(r, 0x63b)), r[0x62c], r[0x61b]};
}
void project(const PhaseSessionState& s, const BallTrajectoryContext& t, unsigned retained) {
    const auto emit = [](auto value) { std::cout << +value << ' '; };
    const auto& f = s.current.field;
    for (auto v : {f.side, f.ball_owner, f.ball_x, f.ball_y, f.ball_cell, f.elapsed,
                   f.random_first, f.random_second, f.selected_defenders, f.movement_region}) emit(v);
    for (const auto& team : f.teams) { emit(team.formation); emit(team.defense_tactic); }
    for (const auto& p : f.roster) { emit(p.type); emit(p.level); emit(p.stamina); }
    for (const auto& p : f.motion) { emit(p.x); emit(p.y); emit(p.target_cell); emit(p.status); }
    for (const auto& p : f.keepers) { emit(p.timer); emit(p.penalty_duration); emit(p.penalty); emit(p.stun); }
    emit(s.current.clock.remaining); emit(s.current.clock.extra_time); emit(s.current.clock.flags);
    emit(s.current.clock.script_flags); emit(s.current.clock.ball_mode);
    emit(s.current.shared_recovery_flags); emit(s.current.shared_recovery_timer);
    emit(s.experience->campaign); emit(s.experience->opponent_stage);
    for (auto total : s.experience->totals) emit(total);
    const auto& r = *s.recovery;
    for (auto v : {r.opposing_player, r.attack_subtype, r.special_owner_flags, r.ball_variant, r.game_mode, r.x_jitter_control}) emit(v);
    const auto& c = *s.control;
    for (auto v : {c.decision_timer, c.facing, c.controlled_player, c.last_carrier_cell}) emit(v);
    emit(c.travel_accumulator); emit(c.display_parameter); emit(c.motion_requested);
    emit(s.scheduling->field_cycle); emit(s.scheduling->energy_cycle); emit(s.scheduling->special_flags);
    for (auto id : s.scheduling->selected_ids) emit(id);
    const auto& a = *s.action;
    for (auto v : {a.action, a.menu_route, a.cursor, a.flash_counter, a.auxiliary, a.move_effect, a.move_flags}) emit(v);
    emit(a.power); emit(s.area_defender_cursor); emit(s.area_sequence_result); emit(s.saved_ball_flight_flag); emit(retained);
    emit(t.x); emit(t.y); emit(t.vx); emit(t.vy); emit(t.direction); emit(t.flags);
    emit(bool(s.human_defense_choices));
    for (unsigned i = 0; i < 5; ++i) emit(s.human_defense_choices ? s.human_defense_choices->actions[i] : 0);
    for (unsigned i = 0; i < 5; ++i) emit(s.human_defense_choices ? s.human_defense_choices->subtypes[i] : 0);
    emit(bool(s.area_contact));
    if (s.area_contact) {
        const auto& c = *s.area_contact;
        emit(c.cursor); emit(c.defense_action); emit(c.defense_subtype); emit(c.effect);
        emit(c.defender_power); emit(c.cost); emit(c.strength); emit(c.loss); emit(c.score); emit(c.result); emit(c.weakened);
    } else for (unsigned i = 0; i < 11; ++i) emit(0);
    std::cout << '\n';
}
void project_tail(const PhaseSessionState& s, const BallTrajectoryContext& retained_ball, unsigned retained) {
    require(bool(s.area_ai_target), "Field tail lost its actual target");
    std::cout << static_cast<unsigned>(s.phase) << ' ' << +s.area_ai_target->recipient << ' '
              << +s.area_ai_target->cell << ' ' << s.area_ai_target->cost << ' ' << bool(s.shot_flight) << ' ';
    if (s.shot_flight) std::cout << +s.shot_flight->distance << ' ' << +s.shot_flight->destination << ' '
                              << +s.shot_flight->counter << ' ' << s.shot_flight->loose_ball << ' ';
    else std::cout << "0 0 0 0 ";
    std::cout << bool(s.ball_trajectory) << ' ';
    project(s,s.ball_trajectory.value_or(retained_ball),retained);
}
void project_shot(const PhaseSessionState& s, const BallTrajectoryContext& retained_ball, unsigned retained) {
    std::cout << static_cast<unsigned>(s.phase) << ' ' << bool(s.shot_flight) << ' ';
    if(s.shot_flight)std::cout << +s.shot_flight->distance << ' ' << +s.shot_flight->destination << ' '
                             << +s.shot_flight->counter << ' ' << s.shot_flight->loose_ball << ' ';
    else std::cout << "0 0 0 0 ";
    std::cout << bool(s.ball_trajectory) << ' ';
    project(s,s.ball_trajectory.value_or(retained_ball),retained);
}
void roundtrip(const PhaseSessionState& state) {
    std::ostringstream first(std::ios::binary); write_phase_session(first, state);
    std::istringstream input(first.str(), std::ios::binary);
    const auto loaded = load_phase_session(input);
    std::ostringstream second(std::ios::binary); write_phase_session(second, loaded);
    require(first.str() == second.str(), "General pass snapshot failed byte-identical roundtrip");
}
void roundtrip_match(const MatchRuntimeState& state, const MatchContentIdentity& identity) try {
    std::ostringstream first(std::ios::binary); write_match_save(first, state, identity);
    std::istringstream input(first.str(), std::ios::binary);
    const auto loaded = load_match_save(input, identity);
    std::ostringstream second(std::ios::binary); write_match_save(second, loaded, identity);
    require(first.str() == second.str(), "General pass match save failed byte-identical roundtrip");
} catch (const std::exception& error) {
    std::ostringstream detail;
    detail << error.what() << "; phase=" << static_cast<unsigned>(state.session.phase)
           << " flag=" << +state.session.saved_ball_flight_flag << " result=" << +state.session.area_sequence_result
           << " cursor=" << +state.session.area_defender_cursor << " elapsed=" << +state.session.current.field.elapsed
           << " count=" << +state.session.current.field.selected_defenders
           << " action=" << (state.session.action ? int(state.session.action->action) : -1)
           << " retained=" << (state.retained_defense_action ? int(*state.retained_defense_action) : -1);
    throw std::invalid_argument(detail.str());
}
void require_atomic_failure(const MatchRuntimeState& before, const MatchStepResult& failed,
                            const MatchContentIdentity& identity, const char* message) {
    require(bool(failed.unsupported), message);
    std::ostringstream a(std::ios::binary), b(std::ios::binary);
    write_match_save(a, before, identity); write_match_save(b, failed.state, identity);
    require(a.str() == b.str(), "Rejected field operation changed its saved state");
}
} // namespace

// Stable test protocol numbers are independent of additions to the public enum.
unsigned boundary_code(captain::FieldEncounterBoundary value) {
    using captain::FieldEncounterBoundary;
    switch(value) {
    case FieldEncounterBoundary::attack_prepared: return 0;
    case FieldEncounterBoundary::contact_ready: return 1;
    case FieldEncounterBoundary::attack_presentation: return 2;
    case FieldEncounterBoundary::contact_prepared: return 3;
    case FieldEncounterBoundary::contact_compared: return 4;
    case FieldEncounterBoundary::contact_result: return 5;
    case FieldEncounterBoundary::next_defender: return 6;
    case FieldEncounterBoundary::prefix_done: return 7;
    case FieldEncounterBoundary::added_time: return 8;
    case FieldEncounterBoundary::dispatch_ready: return 9;
    case FieldEncounterBoundary::ball_recovery: return 10;
    case FieldEncounterBoundary::control: return 11;
    case FieldEncounterBoundary::restart: return 12;
    case FieldEncounterBoundary::period_end: return 13;
    case FieldEncounterBoundary::attack_chosen: return 14;
    }
    throw std::invalid_argument("Unknown field encounter boundary");
}


int main(int argc, char** argv) try {
    require(argc == 2 || argc == 4, "Usage: field-encounter-original-driver PACK [DISTANCE VELOCITY] < private-command-stream");
    std::ifstream file(argv[1], std::ios::binary);
    require(bool(file), "Missing private content pack");
    const std::string bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::istringstream stream(bytes, std::ios::binary);
    const auto content = load_shot_content(stream);
    require(content.field_encounter_comparison && content.field_encounter_flow, "Missing raw ordinary field encounter content");
    std::optional<std::string> distance_bytes, velocity_bytes;
    if (argc == 4) {
        const auto read = [](const char* path) {
            std::ifstream input(path, std::ios::binary);
            require(bool(input), "Missing auxiliary private content");
            return std::string{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        };
        distance_bytes = read(argv[2]); velocity_bytes = read(argv[3]);
    }
    const auto identity = match_content_identity(bytes, distance_bytes, velocity_bytes);
    MatchContent runtime_content{}; runtime_content.data = content;
    if (distance_bytes) {
        std::istringstream input(*distance_bytes, std::ios::binary);
        runtime_content.pass_distance = read_pass_distance_content(input);
    }
    if (velocity_bytes) {
        std::istringstream input(*velocity_bytes, std::ios::binary);
        runtime_content.ball_velocity = read_ball_velocity_content(input);
    }
    MatchRuntimeState live{};
    PhaseSessionState state{};
    BallTrajectoryContext ball{};
    unsigned retained = 0;
    bool initialized = false;
    std::optional<std::uint8_t> observed_home_keeper_y;
    std::string command;
    while (std::cin >> command) {
        if (command == "raw") {
            unsigned attack, defense, defender, base, incoming, first, second, weak, context, subtype;
            require(bool(std::cin >> attack >> defense >> defender >> base >> incoming >> first >> second >> weak >> context >> subtype) &&
                    attack < 256 && defense < 256 && defender < 256 && base < 65536 && incoming < 65536 && first < 256 && second < 256 &&
                    weak <= 1 && context < 256 && subtype < 256, "Malformed raw field comparison input");
            const auto selected = select_field_encounter_comparison(static_cast<std::uint8_t>(attack), static_cast<std::uint8_t>(defense), *content.field_encounter_comparison);
            const auto compared = compare_defender_contact(configure_field_encounter_comparison(
                {static_cast<std::uint16_t>(incoming), static_cast<std::uint16_t>(base), static_cast<std::uint8_t>(first), static_cast<std::uint8_t>(second),
                 0, 0, bool(weak), false, static_cast<std::uint8_t>(context), static_cast<std::uint8_t>(defender), static_cast<std::uint8_t>(subtype), {}},
                static_cast<std::uint8_t>(attack), static_cast<std::uint8_t>(defense), static_cast<std::uint8_t>(defender), *content.field_encounter_comparison));
            std::cout << +selected.table_index << ' ' << +selected.range << ' ' << +selected.offset << ' ' << selected.eligible << ' ';
            for (auto value : selected.thresholds) std::cout << +value << ' ';
            std::cout << compared.defender_power << ' ' << +compared.strength << ' ' << +compared.loss << ' ' << +compared.score << ' '
                      << +compared.result_code << ' ' << compared.incoming_power << ' ' << +compared.subtype << ' ' << compared.special << '\n';
            continue;
        }
        if (command == "ai-defense") {
            std::string hex; require(bool(std::cin >> hex), "Missing AI defense capture");
            const auto ram = decode(hex); const auto selected = captured(ram);
            const auto count = selected.current.field.selected_defenders;
            require(count <= 5, "Malformed AI defender prefix");
            std::array<std::uint8_t,5> actions{}, subtypes{};
            for (unsigned i=0;i<5;++i) {actions[i]=ram[0x60b+i];subtypes[i]=ram[0x606+i];}
            for (unsigned i=0;i<count;++i) {
                actions[i]=choose_field_encounter_defense(selected,selected.scheduling->selected_ids[i],content);
                subtypes[i]=0;
            }
            for (auto value:actions) std::cout << +value << ' ';
            for (auto value:subtypes) std::cout << +value << ' ';
            std::cout << '\n';continue;
        }
        if (command == "start" || command == "start-menu" || command == "runtime-start" || command == "runtime-start-tracked" || command == "runtime-shot-start" || command == "tail-start") {
            unsigned phase; std::string hex;
            require(bool(std::cin >> phase >> hex) && phase < 65536, "Malformed field start capture");
            const auto ram = decode(hex); state = captured(ram); ball = trajectory(ram); retained = ram[0x43d];
            observed_home_keeper_y = ram[0x308];
            state.phase = static_cast<FieldSessionPhase>(phase);
            if (command == "tail-start") state.area_ai_target = PhaseSessionState::AreaAiTarget{ram[0x5fc],ram[0x638],0};
            if (command != "start-menu") {
                state.human_defense_choices.emplace();
                require(state.current.field.selected_defenders <= 5, "Malformed field prefix count");
                for (unsigned i = 0; i < 5; ++i) {
                    state.human_defense_choices->actions[i] = ram[0x60b + i];
                    state.human_defense_choices->subtypes[i] = ram[0x606 + i];
                }
            }
            roundtrip(state);
            if (command == "runtime-start" || command == "runtime-start-tracked" || command == "runtime-shot-start" || command == "tail-start") {
                live = {}; live.session = state; live.mode = MatchTimingMode::original_backed;
                live.retained_defense_action = static_cast<std::uint8_t>(retained);
                live.ball_fraction = MatchBallFraction{static_cast<std::uint8_t>(ball.x), static_cast<std::uint8_t>(ball.y)};
                if (command == "runtime-start-tracked") {
                    live.home_keeper_y = ram[0x308]; live.home_keeper_y_tracked = true;
                }
                roundtrip_match(live, identity);
                auto omitted = runtime_content; omitted.field_encounter_observation.reset();
                if (command != "tail-start" && command != "runtime-shot-start") {
                require_atomic_failure(live, step_match(live, {MatchInputKind::tick, 1}, omitted), identity,
                                       "Strict field preparation accepted missing RNG");
                require_atomic_failure(live, step_match(live, {MatchInputKind::tick, 0}, omitted), identity,
                                       "Field operation accepted duplicate input sequence");
                auto missing = runtime_content; missing.data->field_encounter_comparison.reset();
                require_atomic_failure(live, step_match(live, {MatchInputKind::tick, 1}, missing), identity,
                                       "Field operation accepted missing raw selector content");
                }
            }
            initialized = true; continue;
        }
        require(initialized, "Field operation requires an initial state");
        if (command == "tail-target") {
            require(bool(content.ai_pass_defense),"Missing field pass classification content");
            state=prepare_field_encounter_pass_target(state,*content.ai_pass_defense);
            roundtrip(state); project_tail(state,ball,retained);continue;
        }
        if (command == "tail-flight" || command == "runtime-tail-flight" || command == "runtime-shot-flight") {
            unsigned x,y,vx,vy,distance;
            require(bool(std::cin>>x>>y>>vx>>vy>>distance) && x<256 && y<256 && vx<65536 && vy<65536 && distance<256,
                    "Malformed actual flight-position observation");
            const AreaShotFlightPosition position{static_cast<std::uint8_t>(x),static_cast<std::uint8_t>(y),
                static_cast<std::uint16_t>(vx),static_cast<std::uint16_t>(vy)};
            require(content.movement && runtime_content.ball_velocity && runtime_content.pass_distance,"Missing numeric field flight content");
            if (command == "tail-flight") {
                if (state.action->action==1) distance=calculate_pass_distance(state.current.field.ball_x,state.current.field.ball_y,
                    state.area_ai_target->cell,*runtime_content.pass_distance);
                state=begin_field_encounter_pass_flight(state,position,static_cast<std::uint8_t>(distance),content.movement->geometry,*runtime_content.ball_velocity);
                roundtrip(state);MatchRuntimeState saved{};saved.session=state;saved.mode=MatchTimingMode::original_backed;
                saved.retained_defense_action=static_cast<std::uint8_t>(retained);roundtrip_match(saved,identity);
                project_tail(state,ball,retained);
            } else {
                FieldEncounterObservation capture{};capture.position=position;capture.retained_flight_distance=static_cast<std::uint8_t>(distance);
                runtime_content.field_encounter_observation=capture;
                const auto next=step_match(live,{MatchInputKind::tick,live.last_sequence+1},runtime_content);
                if(next.unsupported)throw std::invalid_argument("Strict field flight: "+next.diagnostic);
                live=next.state;roundtrip(live.session);roundtrip_match(live,identity);
                if(command=="runtime-shot-flight") {
                    project_shot(live.session,ball,live.retained_defense_action.value_or(255));
                } else project_tail(live.session,ball,live.retained_defense_action.value_or(255));
            }
            continue;
        }
        if (command == "runtime-step" || command == "runtime-shot-step") {
            unsigned kind, first, second, presentation, facing, motion, flags;
            require(bool(std::cin >> kind >> first >> second >> presentation >> facing >> motion >> flags) &&
                    kind <= 1 && first < 256 && second < 256 && presentation <= 1 &&
                    (facing == 0 || facing == 64) && motion < 256 && flags < 256,
                    "Malformed strict field operation observation");
            FieldEncounterObservation capture{};
            capture.random_values = std::array<std::uint8_t,2>{static_cast<std::uint8_t>(first), static_cast<std::uint8_t>(second)};
            if (presentation) capture.presentation = FieldEncounterPresentation{
                static_cast<std::uint8_t>(facing), static_cast<std::uint8_t>(motion), static_cast<std::uint8_t>(flags)};
            runtime_content.field_encounter_observation = capture;
            if (presentation) {
                auto omitted = runtime_content; omitted.field_encounter_observation->presentation.reset();
                require_atomic_failure(live, step_match(live, {MatchInputKind::presentation_complete, live.last_sequence + 1}, omitted),
                                       identity, "Strict field script accepted a missing presentation observation");
            }
            const auto result = step_match(live, {kind ? MatchInputKind::presentation_complete : MatchInputKind::tick, live.last_sequence + 1}, runtime_content);
            if (result.unsupported) throw std::invalid_argument("Strict field runtime: " + result.diagnostic);
            require(static_cast<unsigned>(live.session.phase)<524 || static_cast<unsigned>(live.session.phase)>537 ||
                    (result.state.home_keeper_y == live.home_keeper_y &&
                     result.state.home_keeper_y_tracked == live.home_keeper_y_tracked),
                    "Bounded numeric field operation changed keeper-Y value or knownness");
            live = result.state;
            roundtrip(live.session); roundtrip_match(live, identity);
            ball.x = static_cast<std::uint16_t>((unsigned(live.session.current.field.ball_x) << 8) | (ball.x & 255));
            ball.y = static_cast<std::uint16_t>((unsigned(live.session.current.field.ball_y) << 8) | (ball.y & 255));
            ball.direction=live.session.recovery->x_jitter_control;ball.flags=live.session.saved_ball_flight_flag;
            if(command=="runtime-shot-step")project_shot(live.session,ball,live.retained_defense_action.value_or(255));
            else {
                std::cout << static_cast<unsigned>(live.session.phase) << ' ';
                project(live.session, live.session.ball_trajectory.value_or(ball), live.retained_defense_action.value_or(255));
            }
            continue;
        }
        if (command == "random") {
            unsigned first, second;
            require(bool(std::cin >> first >> second) && first < 256 && second < 256, "Malformed original random observation");
            state.current.field.random_first = static_cast<std::uint8_t>(first);
            state.current.field.random_second = static_cast<std::uint8_t>(second); continue;
        }
        if (command == "export-provisional") {
            std::string path; std::uint64_t seed;
            require(bool(std::cin >> path >> seed) && seed && seed <= 0xffffffffu, "Malformed declared provisional seed/output");
            MatchRuntimeState exported{}; exported.session = state; exported.mode = MatchTimingMode::provisional_demo;
            exported.demo_rng = static_cast<std::uint32_t>(seed);
            exported.retained_defense_action = static_cast<std::uint8_t>(retained);
            exported.ball_fraction = MatchBallFraction{static_cast<std::uint8_t>(ball.x), static_cast<std::uint8_t>(ball.y)};
            // Menu fixtures make no assertion about live keeper-Y tracking.
            namespace fs = std::filesystem;
            const auto source = fs::absolute(fs::path(__FILE__));
            const auto private_root = fs::weakly_canonical(source.parent_path().parent_path().parent_path().parent_path() / "Captain-Majid-analysis");
            const auto target = fs::weakly_canonical(fs::path(path));
            const auto relative = target.lexically_relative(private_root);
            require(!relative.empty() && *relative.begin() != ".." && target != private_root,
                    "Provisional fixtures must stay inside private Captain-Majid-analysis");
            roundtrip_match(exported, identity);
            std::ostringstream encoded(std::ios::binary); write_match_save(encoded, exported, identity);
            std::ifstream existing(path, std::ios::binary);
            require(!existing, "Refusing to overwrite an existing private fixture");
            std::ofstream output(path, std::ios::binary);
            require(bool(output), "Cannot create private provisional fixture");
            const auto result = encoded.str();
            output.write(result.data(), static_cast<std::streamsize>(result.size()));
            require(bool(output), "Failed to write private provisional fixture"); continue;
        }
        FieldEncounterAdvance next{};
        if (command == "prepare") next = prepare_field_encounter_attack(state, content);
        else if (command == "initialize") next = initialize_field_encounter_prefix(state);
        else if (command == "contact") next = prepare_field_encounter_contact(state, content);
        else if (command == "compare") next = compare_field_encounter_contact(state, content);
        else if (command == "postcheck") next = postcheck_field_encounter_contact(state);
        else if (command == "finish") next = finish_field_encounter_contact(state, content);
        else if (command == "resume") next = resume_field_encounter_contact_after_clock(state, content);
        else if (command == "prefix") next = advance_field_encounter_prefix_clock(state, content);
        else if (command == "prefix-resume") next = resume_field_encounter_prefix_after_clock(state, content);
        else if (command == "dispatch") next = dispatch_field_encounter(state, content);
        else if (command == "recover") next = recover_field_encounter_ball(state, content);
        else if (command == "ack" || command == "attack-ack") {
            unsigned facing, motion, flags;
            require(bool(std::cin >> facing >> motion >> flags) && (facing == 0 || facing == 64) && motion < 256 && flags < 256,
                    "Malformed field presentation observation");
            const FieldEncounterPresentation observed{static_cast<std::uint8_t>(facing), static_cast<std::uint8_t>(motion), static_cast<std::uint8_t>(flags)};
            if (command == "attack-ack") next = acknowledge_field_encounter_attack(state, observed);
            else { state = apply_field_encounter_presentation(state, observed); continue; }
        } else throw std::invalid_argument("Unknown field encounter command");
        state = next.state;
        if (state.area_contact) retained = state.area_contact->defense_action;
        ball.x = static_cast<std::uint16_t>((unsigned(state.current.field.ball_x) << 8) | (ball.x & 255));
        ball.y = static_cast<std::uint16_t>((unsigned(state.current.field.ball_y) << 8) | (ball.y & 255));
        ball.direction=state.recovery->x_jitter_control;ball.flags=state.saved_ball_flight_flag;
        roundtrip(state);
        MatchRuntimeState runtime{}; runtime.mode = MatchTimingMode::original_backed; runtime.session = state;
        runtime.retained_defense_action = static_cast<std::uint8_t>(retained);
        roundtrip_match(runtime, identity);
        std::cout << static_cast<unsigned>(state.phase) << ' ' << boundary_code(next.boundary) << ' ' << static_cast<unsigned>(next.clock) << ' ';
        project(state, ball, retained);
    }
    require(std::cin.eof(), "Malformed field command stream");
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
