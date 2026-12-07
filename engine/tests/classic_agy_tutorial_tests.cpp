#include "captain/classic_agy_tutorial.hpp"

#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/match_runtime.hpp"

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

using namespace captain;

namespace {

int checks = 0;

void check(bool condition, const char* expr, int line) {
    ++checks;
    if (!condition) {
        std::cerr << "classic_agy_tutorial_tests failed at line " << line << ": " << expr << '\n';
        std::exit(1);
    }
}

#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

void test_optional_default_and_skip_resume() {
    ClassicTutorialState state = make_optional_classic_tutorial_state();
    CHECK(!state.enabled);
    CHECK(!state.paused);
    CHECK(state.completed_count() == 0u);
    CHECK(!state.all_completed());

    // While disabled, observations do not hijack gameplay or mutate tutorial progress.
    ClassicTutorialObservation move_obs{};
    move_obs.carrier_moved = true;
    CHECK(!apply_tutorial_observation(state, move_obs));
    CHECK(state.completed_count() == 0u);

    // Opt in -> lesson 1 active.
    start_classic_tutorial(state);
    CHECK(state.enabled);
    CHECK(state.active_lesson == ClassicTutorialLessonId::movement);

    // Skip lesson 1 -> moves to lesson 2 (pass).
    CHECK(skip_current_classic_tutorial_lesson(state));
    CHECK(state.is_lesson_skipped(ClassicTutorialLessonId::movement));
    CHECK(state.active_lesson == ClassicTutorialLessonId::pass);

    // Pause -> observations ignored while paused.
    pause_classic_tutorial(state);
    CHECK(state.paused);
    ClassicTutorialObservation pass_obs{};
    pass_obs.pass_initiated = true;
    CHECK(!apply_tutorial_observation(state, pass_obs));
    CHECK(!state.is_lesson_completed(ClassicTutorialLessonId::pass));

    // Resume -> continues at pass lesson and accepts completion.
    CHECK(resume_classic_tutorial(state));
    CHECK(!state.paused);
    CHECK(apply_tutorial_observation(state, pass_obs));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::pass));
    CHECK(state.last_completed_toast == ClassicTutorialLessonId::pass);
    CHECK(state.active_lesson == ClassicTutorialLessonId::dribble);

    // Skip all dismisses cleanly while keeping completed progress; resume can still reopen.
    skip_all_classic_tutorial_lessons(state);
    CHECK(!state.enabled);
    CHECK(state.dismissed_permanently);
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::pass));
    CHECK(resume_classic_tutorial(state));
    CHECK(state.enabled);
    CHECK(!state.dismissed_permanently);
}

void test_match_state_completion_all_8_lessons() {
    ClassicTutorialState state = make_optional_classic_tutorial_state();
    start_classic_tutorial(state);

    // Heap-allocate MatchRuntimeState pairs (~5 KB each) to respect strict stack bounds.
    auto before = std::make_unique<MatchRuntimeState>();
    auto after = std::make_unique<MatchRuntimeState>();
    before->session.current.field.side = 0u;
    before->session.current.field.ball_owner = 9u;
    after->session.current.field = before->session.current.field;

    // 1. Movement: carrier moves.
    after->session.current.field.motion[8].x = 120u;
    CHECK(observe_classic_tutorial_match_step(state, *before, *after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::movement));
    CHECK(state.active_lesson == ClassicTutorialLessonId::pass);

    // 2. Pass: stats or pass_stage transitions.
    ClassicMatchStats stats_before{};
    ClassicMatchStats stats_after = record_classic_stat_event(
        stats_before,
        {ClassicStatEventKind::pass_attempt, 0u, 9u, 9u, ClassicMatchPeriod::first_half, 170u});
    *before = *after;
    CHECK(observe_classic_tutorial_match_step(state, *before, *after, &stats_before, &stats_after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::pass));
    CHECK(state.active_lesson == ClassicTutorialLessonId::dribble);

    // 3. Dribble: action 2 / player_control transition.
    *before = *after;
    after->session.phase = FieldSessionPhase::player_control;
    CHECK(observe_classic_tutorial_match_step(state, *before, *after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::dribble));
    CHECK(state.active_lesson == ClassicTutorialLessonId::tackle_block);

    // 4. Tackle / Block: interception stat or defense choice confirmed.
    *before = *after;
    stats_before = stats_after;
    stats_after = record_classic_stat_event(
        stats_before,
        {ClassicStatEventKind::interception, 0u, 4u, 4u, ClassicMatchPeriod::first_half, 160u});
    CHECK(observe_classic_tutorial_match_step(state, *before, *after, &stats_before, &stats_after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::tackle_block));
    CHECK(state.active_lesson == ClassicTutorialLessonId::shoot);

    // 5. Shoot: home shot stat.
    *before = *after;
    stats_before = stats_after;
    stats_after = record_classic_stat_event(
        stats_before,
        {ClassicStatEventKind::shot, 0u, 10u, 10u, ClassicMatchPeriod::first_half, 150u});
    CHECK(observe_classic_tutorial_match_step(state, *before, *after, &stats_before, &stats_after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::shoot));
    CHECK(state.active_lesson == ClassicTutorialLessonId::special_move);

    // 6. Special Move: home special move stat.
    *before = *after;
    stats_before = stats_after;
    stats_after = record_classic_stat_event(
        stats_before,
        {ClassicStatEventKind::special_move, 0u, 10u, 10u, ClassicMatchPeriod::first_half, 140u});
    CHECK(observe_classic_tutorial_match_step(state, *before, *after, &stats_before, &stats_after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::special_move));
    CHECK(state.active_lesson == ClassicTutorialLessonId::halftime_tactics_subs);

    // 7. Halftime Tactics & Subs: bench sub count increases or formation changes.
    *before = *after;
    ClassicBenchState bench_before{};
    ClassicBenchState bench_after{};
    bench_after.substitutions_used = 1u;
    CHECK(observe_classic_tutorial_match_step(
        state, *before, *after, nullptr, nullptr, nullptr, nullptr, &bench_before, &bench_after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::halftime_tactics_subs));
    CHECK(state.active_lesson == ClassicTutorialLessonId::penalty_shootout);

    // 8. Penalty Shootout: home penalty kick taken in flow.
    *before = *after;
    ClassicOriginalPeriodContext orig{};
    auto flow_before = begin_classic_match_flow(orig);
    flow_before.stage = ClassicMatchFlowStage::penalties;
    flow_before.penalties = start_classic_penalty_session(ClassicPenaltyOrder{}, 0u);
    auto flow_after = flow_before;
    flow_after.penalties = apply_classic_penalty_kick_outcome(
        *flow_before.penalties, ClassicPenaltyDirection::left, ClassicPenaltyDirection::right, true);
    CHECK(observe_classic_tutorial_match_step(
        state, *before, *after, nullptr, nullptr, &flow_before, &flow_after));
    CHECK(state.is_lesson_completed(ClassicTutorialLessonId::penalty_shootout));
    CHECK(state.all_completed());
    CHECK(state.completion_percent() == 100u);
    CHECK(!state.enabled); // Auto-closes once all 8 lessons are finished.
}

void test_trilingual_views_and_json_atomicity() {
    ClassicTutorialState state = make_optional_classic_tutorial_state();
    start_classic_tutorial(state, ClassicTutorialLessonId::special_move);

    for (const auto lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
        const auto view = build_classic_tutorial_view(state, lang);
        CHECK(view.visible);
        CHECK(view.total_lessons == 8u);
        CHECK(view.lesson_index == 5u);
        CHECK(view.right_to_left == (lang == ClassicLanguage::arabic));
        CHECK(!view.title.empty());
        CHECK(!view.objective.empty());
        CHECK(!view.controls_hint.empty());
        CHECK(!view.progress_label.empty());
        CHECK(is_valid_utf8(view.title));
        CHECK(is_valid_utf8(view.objective));
        CHECK(is_valid_utf8(view.progress_label));
    }

    const std::string json = serialize_classic_tutorial_state_json(state);
    ClassicTutorialState parsed{};
    CHECK(parse_classic_tutorial_state_json(json, parsed) == ClassicTutorialError::ok);
    CHECK(parsed.enabled == state.enabled);
    CHECK(parsed.active_lesson == ClassicTutorialLessonId::special_move);

    // Atomic error preservation: invalid JSON leaves `parsed` untouched.
    const auto snapshot = parsed;
    CHECK(parse_classic_tutorial_state_json("{\"schema_version\":1,\"active_lesson\":\"bad\"}", parsed) !=
          ClassicTutorialError::ok);
    CHECK(parsed.active_lesson == snapshot.active_lesson);
    CHECK(parsed.enabled == snapshot.enabled);
}

void test_self_check_json() {
    const auto report = run_classic_tutorial_self_check();
    CHECK(report.all_checks_passed);
    CHECK(report.lesson_count == 8u);
    CHECK(report.localized_en_count == 8u);
    CHECK(report.localized_ar_count == 8u);
    CHECK(report.localized_ja_count == 8u);
    CHECK(report.rtl_valid_count == 8u);
    CHECK(report.match_check_passed_count == 8u);
    CHECK(report.optional_default_off);
    CHECK(report.skip_resume_verified);
    CHECK(report.json_roundtrip_verified);
    const std::string json = run_classic_tutorial_self_check_json();
    CHECK(json.find("\"schema\":\"captain.classic.tutorial_self_check.v1\"") != std::string::npos);
    CHECK(json.find("\"all_checks_passed\":true") != std::string::npos);
}

} // namespace

int main() {
    test_optional_default_and_skip_resume();
    test_match_state_completion_all_8_lessons();
    test_trilingual_views_and_json_atomicity();
    test_self_check_json();
    std::cout << "classic_agy_tutorial_tests: " << checks << " checks PASS\n";
    return 0;
}
