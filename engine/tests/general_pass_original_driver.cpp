#include "captain/general_pass_session.hpp"
#include "captain/match_runtime.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <array>
#include <fstream>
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
    std::cout << '\n';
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
} // namespace

int main(int argc, char** argv) try {
    require(argc == 2, "Usage: general-pass-original-driver PACK < private-command-stream");
    std::ifstream file(argv[1], std::ios::binary);
    require(bool(file), "Missing private content pack");
    const std::string pack_bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::istringstream pack_stream(pack_bytes, std::ios::binary);
    const auto content = load_shot_content(pack_stream);
    const auto identity = match_content_identity(pack_bytes, std::nullopt, std::nullopt);
    PhaseSessionState state{}; BallTrajectoryContext ball{}; unsigned retained = 0;
    MatchRuntimeState runtime{}; BallTrajectoryContext runtime_ball{};
    std::optional<GeneralPassComparison> comparison;
    bool initialized = false, runtime_initialized = false; std::string command, hex;
    while (std::cin >> command) {
        if (command == "runtime-start") {
            require(bool(std::cin >> hex), "Missing strict runtime start RAM"); const auto r = decode(hex);
            runtime = MatchRuntimeState{}; runtime.mode = MatchTimingMode::original_backed;
            runtime.session = captured(r); runtime_ball = trajectory(r);
            auto& s = runtime.session; s.phase = FieldSessionPhase::ordinary_pass_flight_arrival;
            s.area_ai_target = PhaseSessionState::AreaAiTarget{r[0x5fc], r[0x5fe], 0};
            s.shot_flight = ShotFlightContext{r[0x62b], r[0x5fe], 255, false};
            s.ball_trajectory = runtime_ball;
            runtime.retained_defense_action = r[0x43d];
            roundtrip(s); roundtrip_match(runtime, identity); runtime_initialized = true; continue;
        }
        if (command == "runtime-random-reject") {
            require(runtime_initialized, "Missing strict runtime start");
            MatchContent match{}; match.data = content; match.general_pass_observation = GeneralPassObservation{};
            const auto before = runtime.session;
            const auto rejected = step_match(runtime, {MatchInputKind::presentation_complete, runtime.last_sequence + 1}, match);
            require(rejected.unsupported == UnsupportedCapability::random_state, "Strict pass accepted missing original E2/E3 provenance");
            std::ostringstream a(std::ios::binary), b(std::ios::binary);
            write_phase_session(a, before); write_phase_session(b, rejected.state.session);
            require(a.str() == b.str() && rejected.state.last_sequence == runtime.last_sequence &&
                    rejected.state.random_memory.bytes == runtime.random_memory.bytes &&
                    rejected.state.random_memory.known == runtime.random_memory.known,
                    "Strict pass random rejection changed state");
            std::cout << "1\n"; continue;
        }
        if (command == "runtime-step") {
            require(runtime_initialized, "Missing strict runtime start");
            unsigned tick, facing, motion, display, first, second;
            require(bool(std::cin >> tick >> facing >> motion >> display >> first >> second) && tick <= 1 &&
                    (facing == 0 || facing == 64) && motion < 256 && display < 256 && first < 256 && second < 256,
                    "Malformed strict runtime original observation");
            MatchContent match{}; match.data = content;
            match.general_pass_observation = GeneralPassObservation{
                std::array<std::uint8_t, 2>{static_cast<std::uint8_t>(first), static_cast<std::uint8_t>(second)},
                GeneralPassPresentation{static_cast<std::uint8_t>(facing), static_cast<std::uint8_t>(motion), static_cast<std::uint8_t>(display)}};
            const auto result = step_match(runtime, {tick ? MatchInputKind::tick : MatchInputKind::presentation_complete,
                                                    runtime.last_sequence + 1}, match);
            if (result.unsupported) throw std::invalid_argument("Strict general pass runtime rejected: " + result.diagnostic);
            runtime = result.state; roundtrip(runtime.session); roundtrip_match(runtime, identity);
            if (runtime.session.ball_trajectory) runtime_ball = *runtime.session.ball_trajectory;
            else if (runtime.ball_fraction) {
                runtime_ball.x = static_cast<std::uint16_t>((unsigned(runtime.session.current.field.ball_x) << 8) | runtime.ball_fraction->x);
                runtime_ball.y = static_cast<std::uint16_t>((unsigned(runtime.session.current.field.ball_y) << 8) | runtime.ball_fraction->y);
                runtime_ball.direction = runtime.session.recovery->x_jitter_control;
            }
            project(runtime.session, runtime_ball, runtime.retained_defense_action.value_or(255)); continue;
        }
        if (command == "start") {
            require(bool(std::cin >> hex), "Missing start RAM"); const auto r = decode(hex);
            state = captured(r); ball = trajectory(r); retained = r[0x43d]; comparison.reset(); initialized = true; continue;
        }
        require(initialized, "Comparison command requires an initial state");
        unsigned value = 0;
        if (command == "compare") {
            require(bool(std::cin >> value) && value <= 21, "Invalid defender ID");
            comparison = compare_general_pass_defender(state, static_cast<std::uint8_t>(value), ball.flags, content);
            const auto& p = comparison->preparation; const auto& c = comparison->contact;
            std::cout << +p.base_strength << ' ' << p.stamina_cost << ' ' << +p.move_effect << ' '
                      << c.defender_power << ' ' << +c.strength << ' ' << +c.loss << ' ' << +c.score << ' '
                      << +c.result_code << ' ' << +c.subtype << ' ' << c.special << '\n';
        } else if (command == "ack") {
            unsigned motion = 0, display = 0;
            require(bool(std::cin >> value >> motion >> display) && (value == 0 || value == 64) && motion <= 255 && display <= 255,
                    "Malformed explicit presentation observation");
            state.control->facing = static_cast<std::uint8_t>(value);
            state.control->motion_requested = static_cast<std::uint8_t>(motion);
            // Original $0469 display flags alias the high byte of XP slot10.
            // This byte comes from the actual presentation capture, never RNG.
            state.experience->totals[10] = static_cast<std::uint16_t>((state.experience->totals[10] & 255u) | (display << 8));
        } else if (command == "finish") {
            require(bool(comparison), "Contact finish requires its retained comparison");
            const auto advanced = finish_general_pass_contact(state, *comparison, content);
            state = advanced.state; retained = comparison->defense_action;
            if (comparison->contact.result_code == 2) {
                ball.x = static_cast<std::uint16_t>((unsigned(state.current.field.ball_x) << 8) | (ball.x & 255));
                ball.y = static_cast<std::uint16_t>((unsigned(state.current.field.ball_y) << 8) | (ball.y & 255));
            }
            std::cout << static_cast<unsigned>(advanced.clock) << ' ' << static_cast<unsigned>(advanced.route) << ' ';
            project(state, ball, retained);
        } else if (command == "recover") {
            const auto recovered = recover_general_blocked_pass(state, ball, content);
            state = recovered.state; ball = recovered.trajectory;
            std::cout << (recovered.restart ? int(*recovered.restart) : -1) << ' ';
            project(state, ball, retained);
        } else if (command == "resume") {
            const auto resumed = resume_general_pass_contact_after_clock(state, content);
            state = resumed.state;
            std::cout << static_cast<unsigned>(resumed.clock) << ' ' << static_cast<unsigned>(resumed.route) << ' ';
            project(state, ball, retained);
        } else if (command == "resume-reject") {
            bool rejected = false;
            try { (void)resume_general_pass_contact_after_clock(state, content); }
            catch (const std::invalid_argument&) { rejected = true; }
            require(rejected, "Completed pass clock resumed twice");
            std::cout << "1\n";
        } else if (command == "receive") {
            require(bool(std::cin >> value) && value <= 255, "Invalid recipient ID");
            const auto received = receive_general_pass(state, ball, static_cast<std::uint8_t>(value));
            state = received.state; ball = received.trajectory; project(state, ball, retained);
        } else if (command == "one-two-return") {
            require(bool(std::cin >> value) && value <= 21, "Invalid one-two partner");
            const auto returned = prepare_general_one_two_return(state, static_cast<std::uint8_t>(value));
            state = returned.state;
            std::cout << +returned.recipient << ' ' << +returned.destination << ' ';
            project(state, ball, retained);
        } else if (command == "accumulate") {
            require(bool(std::cin >> value) && value < 240, "Invalid supplied flight destination");
            state.phase = FieldSessionPhase::ordinary_pass_flight_callback;
            state.area_ai_target = PhaseSessionState::AreaAiTarget{255, static_cast<std::uint8_t>(value), 0};
            state.shot_flight = ShotFlightContext{5, static_cast<std::uint8_t>(value), 255, false};
            state.ball_trajectory = ball;
            roundtrip(state);
            state = resolve_ordinary_pass_ball_cell(state);
            roundtrip(state); project(state, ball, retained);
        } else if (command == "race") {
            require(bool(std::cin >> value) && value <= 255, "Invalid race distance");
            const auto raced = race_general_free_pass(state, ball, static_cast<std::uint8_t>(value), content);
            state = raced.state; ball = raced.trajectory;
            std::cout << raced.race.rounds << ' ' << +raced.race.remaining << ' ' << +raced.race.active_candidate << ' '
                      << +raced.race.opposing_candidate << ' ' << (raced.race.winner ? int(*raced.race.winner) : -1) << ' ';
            project(state, ball, retained);
        } else throw std::invalid_argument("Unknown private general-pass command");
    }
    require(std::cin.eof(), "Malformed private comparison command stream");
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
