#include "classic_match_playback.hpp"
#include "classic_match_recording.hpp"
#include "captain/defender_selection.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace {
using namespace captain;
namespace fs = std::filesystem;
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
struct TemporaryDirectory {
    fs::path base = fs::weakly_canonical(fs::temp_directory_path());
    fs::path path;
    TemporaryDirectory() {
        static unsigned serial = 0;
        path = base / ("captain-recording-tests-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(serial++));
        require(fs::create_directory(path), "Could not claim a new recording test directory");
    }
    ~TemporaryDirectory() {
        std::error_code error;
        if (path.parent_path() == base && path.filename().u8string().find("captain-recording-tests-") == 0)
            fs::remove_all(path, error);
    }
};
std::string read(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(bool(input), "Current recording writer omitted rules marker");
    return {std::istreambuf_iterator<char>(input), {}};
}
MatchContentIdentity identity() {
    MatchContentIdentity result{};
    result[0] = 17;
    return result;
}
MatchRuntimeState one_two_choice() {
    MatchRuntimeState state{};
    state.mode = MatchTimingMode::provisional_demo;
    state.demo_rng = 123;
    state.retained_defense_action = std::uint8_t{6};
    state.ball_fraction = MatchBallFraction{55, 77};
    auto& s = state.session;
    s.phase = FieldSessionPhase::attack_choice_pending;
    s.action = ActionContext{};s.action->action = 3;
    s.control = ControlContext{};s.control->controlled_player = 1;s.control->facing = 64;
    s.recovery = RecoveryContext{};s.recovery->opposing_player = 12;
    s.scheduling = SchedulingContext{};s.experience = ExperienceState{};s.score = MatchScoreContext{1, 0, 0};
    s.area_defender_cursor = 4;s.area_sequence_result = 2;s.current.clock.remaining = 203;
    auto& field = s.current.field;
    field.side = 0;field.ball_owner = 5;field.ball_x = 100;field.ball_y = 120;
    field.ball_cell = field_cell_at(100, 120);
    for (auto& p : field.roster) p = {4, 0, 400};
    for (auto& p : field.motion) { p.x = (100u << 8) | 17u;p.y = (120u << 8) | 211u; }
    return state;
}
void current_writer_marks_rules() {
    TemporaryDirectory temporary;
    const auto directory = temporary.path / "current";
    ClassicMatchRecording recording(directory, one_two_choice(), identity());
    require(read(directory / "recording.rules") == "CMJREPLAY1\n2\n",
            "Current recording rules marker did not contain its exact revision");
}
std::string bytes(const MatchRuntimeState& state) {
    std::ostringstream output(std::ios::binary);
    write_match_save(output, state, identity());
    return output.str();
}
void write(const fs::path& path, const std::string& value) {
    std::ofstream output(path, std::ios::binary);
    output.write(value.data(), static_cast<std::streamsize>(value.size()));
    output.close();
    require(bool(output), "Could not write synthetic recording fixture");
}
template<class Operation> void rejects(Operation operation, const char* message) {
    bool rejected = false;
    try { operation(); } catch (const std::exception&) { rejected = true; }
    require(rejected, message);
}
MatchContent one_two_content() {
    MatchContent result{};result.data = ShotContent{};auto& content = *result.data;
    content.field_encounter_comparison = FieldEncounterComparisonContent{};
    content.field_encounter_flow = FieldEncounterFlowContent{};
    content.ai_field_choice = AiFieldChoiceContent{};
    content.field_encounter_one_two_options = std::array<std::uint8_t,118>{};
    content.field_encounter_one_two_options->fill(1);
    content.field_players.ordinary.fill(0);content.field_players.skills.resize(1);
    content.field_players.skills[0].fill(16);content.attack.strength_curve.fill(64);
    content.attack.skill_selectors[3] = {1,1,1};content.attack.moves[3] = {{0,9,5,24}};
    content.action_menu = ActionMenuContent{};content.action_menu->directions[0].fill(255);
    content.action_menu->directions[0][2] = 3;
    content.ai_pass_defense = AiPassDefenseContent{};auto& defense = *content.ai_pass_defense;
    defense.profile_rows.resize(4);defense.rows.resize(1);defense.rows[0].fill(2);
    defense.tackle_options.resize(5);defense.block_options.resize(5);
    return result;
}
struct RecordingFixture {
    MatchRuntimeState start;
    std::vector<ClientButtonSample> inputs;
    std::vector<MatchRuntimeState> states;
};
#if defined(_MSC_VER)
#define CR_NOINLINE __declspec(noinline)
#else
#define CR_NOINLINE
#endif
CR_NOINLINE void step_into(MatchStepResult& out, const MatchRuntimeState& state,
                           const MatchInput& input, const MatchContent& content) {
    out = step_match(state, input, content);
}
CR_NOINLINE void simulate_into(RecordingFixture& out, const MatchContent& content, bool historical, bool strict = false) {
    out = RecordingFixture{one_two_choice(), {{0,0},{1,1},{64,64},{4,4},{128,128},{0,0},{128,128}}, {}};
    out.start.session.action->move_flags = 173;out.start.session.action->move_effect = 7;
    out.start.session.current.field.selected_defenders = 2;
    out.start.session.scheduling->selected_ids = {12,13,0,0,0};
    out.start.session.current.field.random_first = 64;out.start.session.current.field.random_second = 64;
    if (strict) {
        out.start.mode = MatchTimingMode::original_backed;out.start.demo_rng = 0;
        out.start.random_values_known = true;
    }
    auto state = std::make_unique<MatchRuntimeState>(out.start);
    auto prior = std::make_unique<MatchRuntimeState>();
    auto result = std::make_unique<MatchStepResult>();
    for (const auto sample : out.inputs) {
        *prior = *state;
        step_into(*result, *state, client_input(*state, sample.held, sample.pressed, true), content);
        if (result->unsupported) throw std::runtime_error("Synthetic recording step failed: " + result->diagnostic);
        *state = result->state;
        if (historical && prior->session.phase == FieldSessionPhase::attack_choice_pending &&
            state->session.phase == FieldSessionPhase::field_one_two_partner) {
            state->session.action->move_flags = prior->session.action->move_flags;
            state->session.action->move_effect = prior->session.action->move_effect;
            const auto& carrier = prior->session.current.field.motion[field_motion_index(prior->session.current.field.ball_owner)];
            state->ball_fraction = MatchBallFraction{static_cast<std::uint8_t>(carrier.x),static_cast<std::uint8_t>(carrier.y)};
        }
        if (historical && prior->session.phase == FieldSessionPhase::field_one_two_partner &&
            state->session.phase == FieldSessionPhase::human_action_menu && (sample.pressed & 64u))
            state->session.current.clock.ball_mode = 0;
        if (historical && prior->session.current.field.side == 0 &&
            state->session.phase == FieldSessionPhase::field_attack_prepared)
            state->session.recovery->opposing_player = prior->session.recovery->opposing_player;
        out.states.push_back(*state);
    }
    require(out.states[0].session.phase == FieldSessionPhase::field_one_two_partner &&
            out.states[2].session.phase == FieldSessionPhase::human_action_menu &&
            out.states.back().session.phase == FieldSessionPhase::field_attack_prepared,
            "Synthetic recording did not exercise entry, cancellation and actual attack preparation");
}
void write_fixture(const fs::path& directory, const RecordingFixture& fixture) {
    require(fs::create_directory(directory), "Synthetic recording directory already exists");
    write(directory / "start.cmjmatch", bytes(fixture.start));
    std::ostringstream inputs;inputs << "sequence\theld\tpressed\tphase\tclock\towner\n";
    for (std::size_t i = 0; i < fixture.inputs.size(); ++i) {
        const auto& state = fixture.states[i];const auto sample = fixture.inputs[i];
        inputs << state.last_sequence << '\t' << unsigned(sample.held) << '\t' << unsigned(sample.pressed) << '\t'
               << unsigned(state.session.phase) << '\t' << state.session.current.clock.remaining << '\t'
               << unsigned(state.session.current.field.ball_owner) << '\n';
    }
    write(directory / "inputs.tsv", inputs.str());write(directory / "end.cmjmatch", bytes(fixture.states.back()));
}
void unversioned_current_recording_does_not_fall_back() {
    TemporaryDirectory temporary;const auto content = one_two_content();
    auto fixture = std::make_unique<RecordingFixture>();simulate_into(*fixture, content, false);
    const auto directory = temporary.path / "unversioned-current";write_fixture(directory, *fixture);
    auto playback = std::make_unique<ClassicMatchPlayback>(directory, content, identity());
    require(!playback->legacy_recorded_rules(), "A matching current recording was mislabeled as historical");
    playback->seek(playback->last_sequence());
    require(bytes(playback->state()) == bytes(fixture->states.back()), "Current recording changed its exact ending");
}
void historical_recording_requires_complete_end_match_and_seeks_exactly() {
    TemporaryDirectory temporary;const auto content = one_two_content();
    auto fixture_ptr = std::make_unique<RecordingFixture>();simulate_into(*fixture_ptr, content, true);
    const auto& fixture = *fixture_ptr;
    require(fixture.states[0].session.action->move_flags == 173 && fixture.states[0].session.action->move_effect == 7 &&
            fixture.states[0].ball_fraction->x == 17 && fixture.states[0].ball_fraction->y == 211 &&
            fixture.states[2].session.current.clock.ball_mode == 0 &&
            fixture.states.back().session.recovery->opposing_player == 12,
            "Historical fixture lost the four declared bookkeeping differences");
    auto alt_ptr = std::make_unique<RecordingFixture>();simulate_into(*alt_ptr, content, false);
    require(bytes(alt_ptr->states.back()) != bytes(fixture.states.back()),
            "Historical fixture did not differ from current execution");
    const auto directory = temporary.path / "historical";write_fixture(directory, fixture);
    const auto start = read(directory / "start.cmjmatch"), end = read(directory / "end.cmjmatch");
    const auto inputs = read(directory / "inputs.tsv");
    auto playback = std::make_unique<ClassicMatchPlayback>(directory, content, identity());
    require(playback->legacy_recorded_rules(), "An exact historical ending was not recognized");
    playback->seek(1);require(bytes(playback->state()) == bytes(fixture.states[0]), "Historical forward seek used current rules");
    playback->seek(playback->last_sequence());require(bytes(playback->state()) == end, "Historical final seek changed its ending");
    playback->control(PlaybackControl::backward_tick);
    require(bytes(playback->state()) == bytes(fixture.states[fixture.states.size()-2]), "Historical backward seek changed its state");
    playback->control(PlaybackControl::forward_tick);require(bytes(playback->state()) == end, "Historical forward retry changed its state");
    playback->seek(0);require(bytes(playback->state()) == start, "Historical rewind changed its starting state");
    require(read(directory / "start.cmjmatch") == start && read(directory / "end.cmjmatch") == end &&
            read(directory / "inputs.tsv") == inputs, "Read-only historical playback modified its recording");
    auto tampered = std::make_unique<RecordingFixture>(fixture);tampered->states.back().session.experience->totals[1] += 1;
    const auto corrupt = temporary.path / "tampered";write_fixture(corrupt, *tampered);
    rejects([&]{(void)std::make_unique<ClassicMatchPlayback>(corrupt, content, identity());}, "Historical retry accepted an unrelated end-state mutation");
    const auto marked = temporary.path / "marked-current";write_fixture(marked, fixture);
    write(marked / "recording.rules", "CMJREPLAY1\n2\n");
    rejects([&]{(void)std::make_unique<ClassicMatchPlayback>(marked, content, identity());}, "Explicit current rules silently retried historical execution");
    auto strict_ptr = std::make_unique<RecordingFixture>();simulate_into(*strict_ptr, content, true, true);
    const auto strict = temporary.path / "strict";write_fixture(strict, *strict_ptr);
    rejects([&]{(void)std::make_unique<ClassicMatchPlayback>(strict, content, identity());}, "Strict original-backed recording silently retried historical execution");
}
void malformed_rules_marker_rejects() {
    TemporaryDirectory temporary;const auto content = one_two_content();
    auto fixture = std::make_unique<RecordingFixture>();simulate_into(*fixture, content, false);
    unsigned index = 0;
    for (const auto marker : {"CMJREPLAY1\n3\n", "CMJREPLAY1\n2", "CMJREPLAY1\n2\nextra\n", "unknown\n2\n"}) {
        const auto directory = temporary.path / ("malformed-" + std::to_string(index++));write_fixture(directory, *fixture);
        write(directory / "recording.rules", marker);
        rejects([&]{(void)std::make_unique<ClassicMatchPlayback>(directory, content, identity());}, "Unknown or malformed recording rules were accepted");
    }
}
}
int main() try {
    current_writer_marks_rules();
    unversioned_current_recording_does_not_fall_back();
    historical_recording_requires_complete_end_match_and_seeks_exactly();
    malformed_rules_marker_rejects();
    std::cout << "Classic recording checks passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
