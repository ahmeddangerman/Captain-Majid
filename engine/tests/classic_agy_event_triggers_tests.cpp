#include "captain/classic_agy_event_triggers.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace captain;

template <typename Fn>
void expect_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

template <typename Fn>
ClassicTriggerJsonError expect_json_error(Fn&& fn) {
    try {
        fn();
    } catch (const ClassicTriggerJsonError& err) {
        assert(err.line >= 1u);
        assert(err.column >= 1u);
        return err;
    }
    assert(false && "Expected ClassicTriggerJsonError");
    return ClassicTriggerJsonError(0, 0, "unreachable");
}

ClassicLocalizedText make_sample_text(const char* en_suffix) {
    return ClassicLocalizedText{
        std::string("Event: ") + en_suffix,
        std::string("حدث: ") + en_suffix,
        std::string("イベント: ") + en_suffix};
}

ClassicTriggerRule make_simple_rule(
    std::string id,
    ClassicTriggerCondition when,
    std::vector<ClassicTriggerAction> then,
    ClassicFirePolicy policy = ClassicFirePolicy::once_per_match,
    std::int32_t priority = 0,
    std::uint32_t cooldown_ticks = 0,
    bool enabled = true) {
    ClassicTriggerRule r;
    r.rule_id = std::move(id);
    r.priority = priority;
    r.enabled = enabled;
    r.fire_policy = policy;
    r.cooldown_ticks = cooldown_ticks;
    r.when = std::move(when);
    r.then = std::move(then);
    return r;
}

void test_rival_matchup_tsubasa_vs_hyuga_cutscene() {
    constexpr std::string_view kJson = R"JSON({
  "schema_version": 1,
  "graph_id": "toho_rival_clash",
  "rules": [
    {
      "rule_id": "tsubasa_vs_hyuga_duel_intro",
      "priority": 100,
      "enabled": true,
      "fire_policy": "once_per_match",
      "when": {
        "kind": "all_of",
        "children": [
          { "kind": "match_event", "event": "encounter_start" },
          { "kind": "actor_check", "carrier_id": 1, "defender_id": 35, "possession_side": "home" },
          { "kind": "ball_in_zone", "x_min": 96, "x_max": 224, "y_min": 32, "y_max": 192 }
        ]
      },
      "then": [
        { "kind": "play_cutscene", "scene_id": "cutscene_tsubasa_hyuga_clash", "pause_clock": true },
        {
          "kind": "show_banner_dialogue",
          "speaker_id": 35,
          "duration_frames": 180,
          "en": "I will crush your Drive Shot right here, Tsubasa!",
          "ar": "سأسحق تسديدتك اللولبية هنا يا تسوباسا!",
          "ja": "ここでそのドライブシュートを叩き潰してやるぜ、翼！"
        },
        { "kind": "switch_audio_track", "track_id": "bgm_toho_tiger_duel" },
        { "kind": "switch_shader_preset", "preset_id": "crt_rival_spotlight" }
      ]
    }
  ]
})JSON";

    const auto graph = parse_trigger_graph_json(kJson);
    auto runtime = graph.create_runtime_state();

    // Non-matching: wrong defender.
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::encounter_start;
    obs.period = 1;
    obs.clock_ticks = 120;
    obs.carrier_id = std::uint16_t{1};
    obs.defender_id = std::uint16_t{14};
    obs.possession_side = ClassicPossessionSide::home;
    obs.ball_x = 160;
    obs.ball_y = 100;
    assert(graph.evaluate_triggers(obs, runtime).empty());

    // Non-matching: outside zone.
    obs.defender_id = std::uint16_t{35};
    obs.ball_x = 40;
    assert(graph.evaluate_triggers(obs, runtime).empty());

    // Matching duel!
    obs.ball_x = 160;
    const auto effects = graph.evaluate_triggers(obs, runtime);
    assert(effects.size() == 4u);
    assert(effects[0].kind == ClassicTriggerActionKind::play_cutscene);
    assert(std::get<ClassicPlayCutsceneAction>(effects[0].action).scene_id == "cutscene_tsubasa_hyuga_clash");
    assert(std::get<ClassicPlayCutsceneAction>(effects[0].action).pause_clock);
    assert(effects[1].kind == ClassicTriggerActionKind::show_banner_dialogue);
    const auto& dlg = std::get<ClassicShowBannerDialogueAction>(effects[1].action);
    assert(dlg.speaker_id == 35u);
    assert(dlg.duration_frames == 180u);
    assert(classic_text_contains_arabic(dlg.text.ar));
    assert(runtime.active_audio_track == std::optional<std::string>{"bgm_toho_tiger_duel"});
    assert(runtime.active_shader_preset == std::optional<std::string>{"crt_rival_spotlight"});
    assert(runtime.has_rule_fired("tsubasa_vs_hyuga_duel_intro"));

    // Must not re-fire on subsequent encounter.
    assert(graph.evaluate_triggers(obs, runtime).empty());
}

void test_trailing_score_comeback_buff() {
    ClassicEventTriggerGraph graph;
    graph.graph_id = "comeback_spirit";
    graph.rules.push_back(make_simple_rule(
        "second_half_comeback_buff",
        ClassicTriggerCondition::make_all_of({
            ClassicTriggerCondition::make_period_equals(2u),
            ClassicTriggerCondition::make_score_state({std::nullopt, std::nullopt, ClassicComparisonOp::le, -1}),
        }),
        {
            ClassicTriggerAction::modify_actor_stat(1u, ClassicActorStatKind::stamina, 250, 0, 999),
            ClassicTriggerAction::modify_actor_stat(1u, ClassicActorStatKind::shot_power_bonus, 20, -10, 30),
            ClassicTriggerAction::modify_actor_stat(1u, ClassicActorStatKind::speed_bonus, 10, 0, 15),
            ClassicTriggerAction::unlock_or_lock_special_move(1u, "cyclone_shot", true),
        },
        ClassicFirePolicy::once_per_match,
        50));

    auto runtime = graph.create_runtime_state();

    // Tied 1-1 in 2nd half -> must NOT fire.
    ClassicMatchObservation obs;
    obs.period = 2u;
    obs.home_goals = 1u;
    obs.away_goals = 1u;
    obs.actor_stamina[1u] = 850;
    assert(graph.evaluate_triggers(obs, runtime).empty());

    // Trailing 1-2 in 2nd half -> fires and clamps stamina 850+250 -> 999 (effective delta +149).
    obs.away_goals = 2u;
    const auto effects = graph.evaluate_triggers(obs, runtime);
    assert(effects.size() == 4u);
    assert(effects[0].applied_delta == 149);
    assert(effects[0].new_value == std::optional<std::int32_t>{999});
    assert(effects[1].applied_delta == 20);
    assert(effects[1].new_value == std::optional<std::int32_t>{20});
    assert(effects[2].applied_delta == 10);
    assert(effects[2].new_value == std::optional<std::int32_t>{10});

    const auto mod = runtime.actor_stat_modifier(1u);
    assert(mod.has_value());
    assert(mod->stamina_delta == 149);
    assert(mod->shot_power_bonus == 20);
    assert(mod->tackle_bonus == 0);
    assert(mod->speed_bonus == 10);
    assert(runtime.special_move_override(1u, "cyclone_shot") == std::optional<bool>{true});
}

void test_arabic_rtl_objective_once_only_and_save_reload_idempotence() {
    const ClassicLocalizedText obj_text{
        "Objective Complete: Comeback Victory!",
        "تم تحقيق الهدف: قلب النتيجة وتحقيق الفوز!",
        "目標達成：逆転勝利！"};
    assert(ClassicLocalizedText::is_rtl(ClassicLanguage::arabic));
    assert(!ClassicLocalizedText::is_rtl(ClassicLanguage::english));
    assert(!ClassicLocalizedText::is_rtl(ClassicLanguage::japanese));
    assert(classic_text_contains_arabic(obj_text.ar));
    assert(!classic_text_contains_arabic(obj_text.en));
    assert(obj_text.for_language(ClassicLanguage::arabic) == obj_text.ar);
    assert(obj_text.for_language(ClassicLanguage::japanese) == obj_text.ja);

    ClassicEventTriggerGraph graph;
    graph.graph_id = "rtl_objective_guard";
    // Both rules have every_match policy and grant the SAME objective_id!
    graph.rules.push_back(make_simple_rule(
        "award_rule_primary",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::goal_scored),
        {ClassicTriggerAction::complete_objective("obj_comeback_win", 500u, obj_text)},
        ClassicFirePolicy::every_match,
        20));
    graph.rules.push_back(make_simple_rule(
        "award_rule_secondary",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::goal_scored),
        {
            ClassicTriggerAction::complete_objective("obj_comeback_win", 500u, obj_text),
            ClassicTriggerAction::switch_audio_track("victory_fanfare")
        },
        ClassicFirePolicy::every_match,
        10));

    auto runtime = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::goal_scored;
    obs.period = 2u;

    // First evaluation: primary awards objective once (500 XP); secondary sees it already awarded so emits only audio switch.
    const auto first = graph.evaluate_triggers(obs, runtime);
    assert(first.size() == 2u);
    assert(first[0].rule_id == "award_rule_primary");
    assert(first[0].kind == ClassicTriggerActionKind::complete_objective);
    assert(first[1].rule_id == "award_rule_secondary");
    assert(first[1].kind == ClassicTriggerActionKind::switch_audio_track);
    assert(runtime.has_awarded_objective("obj_comeback_win"));
    assert(runtime.awarded_xp_total == 500ULL);

    // Save snapshot -> deserialize -> re-evaluate exact same observation.
    const auto saved = runtime.serialize_state();
    auto reloaded = ClassicTriggerRuntimeState::deserialize_state(saved);
    assert(reloaded == runtime);
    assert(reloaded.serialize_state() == saved);

    const auto second = graph.evaluate_triggers(obs, reloaded);
    assert(second.size() == 1u);
    assert(second[0].kind == ClassicTriggerActionKind::switch_audio_track);
    assert(reloaded.awarded_xp_total == 500ULL);
}

void test_all_match_event_kinds() {
    const std::vector<ClassicMatchEventKind> all_events = {
        ClassicMatchEventKind::kickoff,
        ClassicMatchEventKind::halftime,
        ClassicMatchEventKind::fulltime,
        ClassicMatchEventKind::extra_time_start,
        ClassicMatchEventKind::penalty_start,
        ClassicMatchEventKind::encounter_start,
        ClassicMatchEventKind::shot_fired,
        ClassicMatchEventKind::keeper_duel,
        ClassicMatchEventKind::goal_scored,
        ClassicMatchEventKind::foul_called,
        ClassicMatchEventKind::pass_completed,
        ClassicMatchEventKind::interception
    };

    ClassicEventTriggerGraph graph;
    for (std::size_t i = 0; i < all_events.size(); ++i) {
        graph.rules.push_back(make_simple_rule(
            "ev_" + std::to_string(i),
            ClassicTriggerCondition::make_match_event(all_events[i]),
            {ClassicTriggerAction::switch_audio_track("track_" + std::to_string(i))},
            ClassicFirePolicy::every_match));
    }

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::none;
    assert(graph.evaluate_triggers(obs, rt).empty());

    for (std::size_t i = 0; i < all_events.size(); ++i) {
        obs.event = all_events[i];
        const auto res = graph.evaluate_triggers(obs, rt);
        assert(res.size() == 1u);
        assert(res[0].rule_id == "ev_" + std::to_string(i));
    }
}

void test_all_periods_including_penalty_shootout() {
    assert(to_trigger_period(ClassicMatchPeriod::first_half) == ClassicTriggerPeriod::first_half);
    assert(to_trigger_period(ClassicMatchPeriod::second_half) == ClassicTriggerPeriod::second_half);
    assert(to_trigger_period(ClassicMatchPeriod::extra_first_half) == ClassicTriggerPeriod::extra_first_half);
    assert(to_trigger_period(ClassicMatchPeriod::extra_second_half) == ClassicTriggerPeriod::extra_second_half);

    ClassicEventTriggerGraph graph;
    for (std::uint8_t p = 1; p <= 5; ++p) {
        graph.rules.push_back(make_simple_rule(
            "period_" + std::to_string(p),
            ClassicTriggerCondition::make_period_equals(p),
            {ClassicTriggerAction::switch_shader_preset("preset_p" + std::to_string(p))},
            ClassicFirePolicy::once_per_match));
    }

    auto rt = graph.create_runtime_state();
    for (std::uint8_t p = 1; p <= 5; ++p) {
        ClassicMatchObservation obs;
        obs.period = p;
        const auto res = graph.evaluate_triggers(obs, rt);
        assert(res.size() == 1u);
        assert(res[0].rule_id == "period_" + std::to_string(p));
    }
}

void test_clock_range_boundaries() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "clock_window",
        ClassicTriggerCondition::make_clock_range(30u, 60u),
        {ClassicTriggerAction::switch_audio_track("final_minute")},
        ClassicFirePolicy::every_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.clock_ticks = 29u;
    assert(graph.evaluate_triggers(obs, rt).empty());
    obs.clock_ticks = 30u;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    obs.clock_ticks = 60u;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    obs.clock_ticks = 61u;
    assert(graph.evaluate_triggers(obs, rt).empty());
}

void test_score_state_all_operators() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule("eq0", ClassicTriggerCondition::make_score_state({std::nullopt, std::nullopt, ClassicComparisonOp::eq, 0}), {ClassicTriggerAction::switch_audio_track("eq")}, ClassicFirePolicy::every_match));
    graph.rules.push_back(make_simple_rule("lt0", ClassicTriggerCondition::make_score_state({std::nullopt, std::nullopt, ClassicComparisonOp::lt, 0}), {ClassicTriggerAction::switch_audio_track("lt")}, ClassicFirePolicy::every_match));
    graph.rules.push_back(make_simple_rule("gt1", ClassicTriggerCondition::make_score_state({std::uint16_t{2}, std::nullopt, ClassicComparisonOp::gt, 1}), {ClassicTriggerAction::switch_audio_track("gt")}, ClassicFirePolicy::every_match));
    graph.rules.push_back(make_simple_rule("away2", ClassicTriggerCondition::make_score_state({std::nullopt, std::uint16_t{2}, std::nullopt, 0}), {ClassicTriggerAction::switch_audio_track("away")}, ClassicFirePolicy::every_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.home_goals = 3;
    obs.away_goals = 1; // diff = +2, home >= 2, away < 2 -> only gt1
    auto res = graph.evaluate_triggers(obs, rt);
    assert(res.size() == 1u && res[0].rule_id == "gt1");

    obs.home_goals = 1;
    obs.away_goals = 2; // diff = -1, away >= 2 -> lt0 and away2
    res = graph.evaluate_triggers(obs, rt);
    assert(res.size() == 2u && res[0].rule_id == "lt0" && res[1].rule_id == "away2");

    obs.home_goals = 2;
    obs.away_goals = 2; // diff = 0 -> eq0 and away2
    res = graph.evaluate_triggers(obs, rt);
    assert(res.size() == 2u && res[0].rule_id == "eq0" && res[1].rule_id == "away2");
}

void test_ball_in_zone_boundaries_and_negative_coords() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "box_zone",
        ClassicTriggerCondition::make_ball_in_zone({-10, 20, 5, 15}),
        {ClassicTriggerAction::switch_shader_preset("box_fx")},
        ClassicFirePolicy::every_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.ball_x = -10;
    obs.ball_y = 15;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    obs.ball_x = 20;
    obs.ball_y = 5;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    obs.ball_x = 21;
    assert(graph.evaluate_triggers(obs, rt).empty());
    obs.ball_x = 0;
    obs.ball_y = 4;
    assert(graph.evaluate_triggers(obs, rt).empty());
}

void test_actor_check_roles_and_possession_side() {
    ClassicEventTriggerGraph graph;
    ClassicActorCheckCondition actors;
    actors.carrier_id = std::uint16_t{9};
    actors.attacker_id = std::uint16_t{10};
    actors.defender_id = std::uint16_t{14};
    actors.keeper_id = std::uint16_t{11};
    actors.scorer_id = std::uint16_t{9};
    actors.possession_side = ClassicPossessionFilter::away;

    graph.rules.push_back(make_simple_rule(
        "all_actor_roles",
        ClassicTriggerCondition::make_actor_check(actors),
        {ClassicTriggerAction::play_cutscene("keeper_showdown", false)},
        ClassicFirePolicy::every_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.carrier_id = std::uint16_t{9};
    obs.attacker_id = std::uint16_t{10};
    obs.defender_id = std::uint16_t{14};
    obs.keeper_id = std::uint16_t{11};
    obs.scorer_id = std::uint16_t{9};
    obs.possession_side = ClassicPossessionSide::none;
    assert(graph.evaluate_triggers(obs, rt).empty());

    obs.possession_side = ClassicPossessionSide::away;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
}

void test_stat_threshold_team_stats() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "passes_5",
        ClassicTriggerCondition::make_stat_threshold({ClassicStatThresholdKind::passes_completed, ClassicTriggerTeamSide::home, std::nullopt, ClassicComparisonOp::ge, 5}),
        {ClassicTriggerAction::switch_audio_track("tiki_taka")},
        ClassicFirePolicy::every_match));
    graph.rules.push_back(make_simple_rule(
        "fouls_3",
        ClassicTriggerCondition::make_stat_threshold({ClassicStatThresholdKind::fouls, ClassicTriggerTeamSide::away, std::nullopt, ClassicComparisonOp::ge, 3}),
        {ClassicTriggerAction::switch_shader_preset("yellow_card_alert")},
        ClassicFirePolicy::every_match));
    graph.rules.push_back(make_simple_rule(
        "poss_60",
        ClassicTriggerCondition::make_stat_threshold({ClassicStatThresholdKind::possession_percent, ClassicTriggerTeamSide::home, std::nullopt, ClassicComparisonOp::ge, 60}),
        {ClassicTriggerAction::switch_audio_track("dominating")},
        ClassicFirePolicy::every_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.stats.teams[0].passes_completed = 5;
    obs.stats.teams[0].possession_ticks = 60;
    obs.stats.teams[1].possession_ticks = 40;
    obs.team_fouls[1] = 3;

    const auto res = graph.evaluate_triggers(obs, rt);
    assert(res.size() == 3u);
}

void test_stat_threshold_actor_stamina_and_bonuses() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "boost_shot",
        ClassicTriggerCondition::make_stat_threshold({ClassicStatThresholdKind::actor_stamina, std::nullopt, std::uint16_t{1}, ClassicComparisonOp::le, 150}),
        {ClassicTriggerAction::modify_actor_stat(1u, ClassicActorStatKind::shot_power_bonus, 25, 0, 50)},
        ClassicFirePolicy::once_per_match,
        100));
    graph.rules.push_back(make_simple_rule(
        "react_to_bonus",
        ClassicTriggerCondition::make_stat_threshold({ClassicStatThresholdKind::actor_shot_power_bonus, std::nullopt, std::uint16_t{1}, ClassicComparisonOp::ge, 25}),
        {ClassicTriggerAction::switch_shader_preset("aura_max")},
        ClassicFirePolicy::once_per_match,
        10));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    // Actor 1 stamina missing -> does not fire.
    assert(graph.evaluate_triggers(obs, rt).empty());

    // Actor 1 stamina 120 <= 150 -> rule 1 boosts shot power to 25, then rule 2 sees bonus >= 25 in the SAME tick!
    obs.actor_stamina[1u] = 120;
    const auto res = graph.evaluate_triggers(obs, rt);
    assert(res.size() == 2u);
    assert(res[0].rule_id == "boost_shot");
    assert(res[1].rule_id == "react_to_bonus");
}

void test_composable_and_or_not_logic() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "complex_logic",
        ClassicTriggerCondition::make_all_of({
            ClassicTriggerCondition::make_any_of({
                ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::shot_fired),
                ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::keeper_duel)
            }),
            ClassicTriggerCondition::make_ball_in_zone({0, 50, 0, 50}, true) // NOT in [0..50, 0..50]
        }),
        {ClassicTriggerAction::play_cutscene("long_shot_drama", true)},
        ClassicFirePolicy::every_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::shot_fired;
    obs.ball_x = 25;
    obs.ball_y = 25; // Inside negated zone -> false
    assert(graph.evaluate_triggers(obs, rt).empty());

    obs.ball_x = 180; // Outside negated zone -> true
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);

    obs.event = ClassicMatchEventKind::pass_completed;
    assert(graph.evaluate_triggers(obs, rt).empty());
}

void test_priority_ordering_and_tie_breaking() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "low_a",
        ClassicTriggerCondition::make_period_equals(1u),
        {ClassicTriggerAction::switch_audio_track("low_a")},
        ClassicFirePolicy::every_match,
        10));
    graph.rules.push_back(make_simple_rule(
        "high",
        ClassicTriggerCondition::make_period_equals(1u),
        {ClassicTriggerAction::switch_audio_track("high")},
        ClassicFirePolicy::every_match,
        100));
    graph.rules.push_back(make_simple_rule(
        "low_b",
        ClassicTriggerCondition::make_period_equals(1u),
        {ClassicTriggerAction::switch_audio_track("low_b")},
        ClassicFirePolicy::every_match,
        10));

    auto rt = graph.create_runtime_state();
    const auto res = graph.evaluate_triggers(ClassicMatchObservation{}, rt);
    assert(res.size() == 3u);
    assert(res[0].rule_id == "high");
    assert(res[1].rule_id == "low_a");
    assert(res[2].rule_id == "low_b");
    assert(rt.active_audio_track == std::optional<std::string>{"low_b"});
}

void test_disabled_rules_never_fire() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "disabled_rule",
        ClassicTriggerCondition::make_period_equals(1u),
        {ClassicTriggerAction::force_match_result(ClassicForcedMatchResult::home_win)},
        ClassicFirePolicy::once_per_match,
        0,
        0,
        false));

    auto rt = graph.create_runtime_state();
    assert(graph.evaluate_triggers(ClassicMatchObservation{}, rt).empty());
    assert(!rt.has_rule_fired("disabled_rule"));
    assert(rt.forced_match_result == ClassicForcedMatchResult::none);
}

void test_fire_policy_once_per_period() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "half_kickoff_theme",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::kickoff),
        {ClassicTriggerAction::switch_audio_track("kickoff_theme")},
        ClassicFirePolicy::once_per_period));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::kickoff;
    obs.period = 1u;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    assert(rt.has_rule_fired_in_period("half_kickoff_theme", 1u));
    assert(!rt.has_rule_fired_in_period("half_kickoff_theme", 2u));
    assert(graph.evaluate_triggers(obs, rt).empty());

    // Save/reload during period 1 -> period 1 stays blocked, period 2 fires!
    rt = ClassicTriggerRuntimeState::deserialize_state(rt.serialize_state());
    assert(graph.evaluate_triggers(obs, rt).empty());
    obs.period = 2u;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    assert(rt.has_rule_fired_in_period("half_kickoff_theme", 2u));
}

void test_fire_policy_cooldown_ticks() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "periodic_taunt",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::encounter_start),
        {ClassicTriggerAction::show_banner_dialogue(35u, 60u, make_sample_text("Tiger!"))},
        ClassicFirePolicy::cooldown_ticks,
        0,
        3u));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::encounter_start;
    obs.tick_advance = 1u;

    // Tick 0: fires, cooldown becomes 3.
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    assert(rt.rule_cooldown_remaining("periodic_taunt") == 3u);

    // Same tick (tick_advance = 0): still 3 -> blocked.
    obs.tick_advance = 0u;
    assert(graph.evaluate_triggers(obs, rt).empty());
    assert(rt.rule_cooldown_remaining("periodic_taunt") == 3u);

    // Tick +1 -> rem=2 (blocked); Tick +1 -> rem=1 (blocked); Tick +1 -> rem=0 (fires!).
    obs.tick_advance = 1u;
    assert(graph.evaluate_triggers(obs, rt).empty());
    assert(rt.rule_cooldown_remaining("periodic_taunt") == 2u);
    assert(graph.evaluate_triggers(obs, rt).empty());
    assert(rt.rule_cooldown_remaining("periodic_taunt") == 1u);
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    assert(rt.rule_cooldown_remaining("periodic_taunt") == 3u);

    // Jump 5 ticks -> expires cooldown and fires!
    obs.tick_advance = 5u;
    assert(graph.evaluate_triggers(obs, rt).size() == 1u);
}

void test_fire_policy_every_match() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "always_on_shot",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::shot_fired),
        {ClassicTriggerAction::switch_shader_preset("shot_flash")},
        ClassicFirePolicy::every_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::shot_fired;
    for (int i = 0; i < 5; ++i) {
        assert(graph.evaluate_triggers(obs, rt).size() == 1u);
    }
}

void test_modify_actor_stat_clamping_and_saturation() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "heavy_drain_and_bonus",
        ClassicTriggerCondition::make_period_equals(1u),
        {
            ClassicTriggerAction::modify_actor_stat(9u, ClassicActorStatKind::stamina, -500, 10, 999),
            ClassicTriggerAction::modify_actor_stat(9u, ClassicActorStatKind::tackle_bonus, -30, -15, 25),
            ClassicTriggerAction::modify_actor_stat(9u, ClassicActorStatKind::speed_bonus, std::numeric_limits<std::int32_t>::max(), -20, 40)
        },
        ClassicFirePolicy::once_per_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.actor_stamina[9u] = 100; // 100 - 500 clamped to 10 => applied delta = -90

    const auto res = graph.evaluate_triggers(obs, rt);
    assert(res.size() == 3u);
    assert(res[0].applied_delta == -90 && res[0].new_value == std::optional<std::int32_t>{10});
    assert(res[1].applied_delta == -15 && res[1].new_value == std::optional<std::int32_t>{-15});
    assert(res[2].applied_delta == 40 && res[2].new_value == std::optional<std::int32_t>{40});
}

void test_special_move_unlock_and_lock_toggle() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "unlock_move",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::kickoff),
        {ClassicTriggerAction::unlock_or_lock_special_move(1u, "twin_shot", true)},
        ClassicFirePolicy::once_per_match));
    graph.rules.push_back(make_simple_rule(
        "lock_move_on_foul",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::foul_called),
        {ClassicTriggerAction::unlock_or_lock_special_move(1u, "twin_shot", false)},
        ClassicFirePolicy::once_per_match));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::kickoff;
    graph.evaluate_triggers(obs, rt);
    assert(rt.special_move_override(1u, "twin_shot") == std::optional<bool>{true});

    obs.event = ClassicMatchEventKind::foul_called;
    graph.evaluate_triggers(obs, rt);
    assert(rt.special_move_override(1u, "twin_shot") == std::optional<bool>{false});

    const auto reloaded = ClassicTriggerRuntimeState::deserialize_state(rt.serialize_state());
    assert(reloaded.special_move_override(1u, "twin_shot") == std::optional<bool>{false});
}

void test_force_match_result_and_persistent_track_shader() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "forfeit_rule",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::fulltime),
        {
            ClassicTriggerAction::switch_audio_track("ending_theme"),
            ClassicTriggerAction::switch_shader_preset("sepia_flashback"),
            ClassicTriggerAction::force_match_result(ClassicForcedMatchResult::draw)
        }));

    auto rt = graph.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::fulltime;
    graph.evaluate_triggers(obs, rt);

    const auto reloaded = deserialize_state(serialize_state(rt));
    assert(reloaded.active_audio_track == std::optional<std::string>{"ending_theme"});
    assert(reloaded.active_shader_preset == std::optional<std::string>{"sepia_flashback"});
    assert(reloaded.forced_match_result == ClassicForcedMatchResult::draw);
}

void test_json_round_trip_pretty_and_compact() {
    ClassicEventTriggerGraph graph;
    graph.graph_id = "full_schema_roundtrip";
    graph.rules.push_back(make_simple_rule(
        "all_features_rule",
        ClassicTriggerCondition::make_all_of({
            ClassicTriggerCondition::make_any_of({
                ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::keeper_duel),
                ClassicTriggerCondition::make_period_equals(5u)
            }),
            ClassicTriggerCondition::make_clock_range(0u, 180u),
            ClassicTriggerCondition::make_score_state({std::uint16_t{1}, std::uint16_t{0}, ClassicComparisonOp::ge, 0}),
            ClassicTriggerCondition::make_ball_in_zone({10, 200, -5, 180}, true),
            ClassicTriggerCondition::make_actor_check({std::uint16_t{1}, std::uint16_t{2}, std::uint16_t{15}, std::uint16_t{11}, std::uint16_t{9}, ClassicPossessionFilter::home}),
            ClassicTriggerCondition::make_stat_threshold({ClassicStatThresholdKind::shots_on_target, ClassicTriggerTeamSide::home, std::nullopt, ClassicComparisonOp::gt, 2}),
            ClassicTriggerCondition::make_stat_threshold({ClassicStatThresholdKind::actor_stamina, std::nullopt, std::uint16_t{1}, ClassicComparisonOp::lt, 500})
        }),
        {
            ClassicTriggerAction::play_cutscene("scene_\"quoted\"\\line1\nline2", false),
            ClassicTriggerAction::show_banner_dialogue(1u, 120u, ClassicLocalizedText{"Go!", "انطلق!", "行け！"}),
            ClassicTriggerAction::modify_actor_stat(1u, ClassicActorStatKind::tackle_bonus, -5, -20, 20),
            ClassicTriggerAction::unlock_or_lock_special_move(1u, "drive_pass", true),
            ClassicTriggerAction::switch_audio_track("bgm_main"),
            ClassicTriggerAction::switch_shader_preset("nes_crisp"),
            ClassicTriggerAction::complete_objective("obj_clean_sheet", 300u, ClassicLocalizedText{"Clean sheet", "شباك نظيفة", "完封勝利"}),
            ClassicTriggerAction::force_match_result(ClassicForcedMatchResult::home_win)
        },
        ClassicFirePolicy::cooldown_ticks,
        42,
        15u,
        true));

    const std::string pretty = graph.to_json(2);
    const std::string compact = graph.to_json(0);
    assert(compact.find('\n') == std::string::npos);

    const auto parsed_pretty = parse_trigger_graph_json(pretty);
    const auto parsed_compact = ClassicEventTriggerGraph::from_json(compact);
    assert(parsed_pretty == graph);
    assert(parsed_compact == graph);
    assert(parsed_pretty.to_json(2) == pretty);
}

void test_json_unicode_surrogate_pair_and_escapes() {
    constexpr std::string_view kJson = R"JSON({
  "schema_version": 1,
  "rules": [
    {
      "rule_id": "unicode_escape_rule",
      "fire_policy": "once_per_match",
      "when": { "kind": "match_event", "event": "kickoff" },
      "then": [
        {
          "kind": "show_banner_dialogue",
          "speaker_id": 1,
          "duration_frames": 90,
          "en": "Rocket \uD83D\uDE80 Kickoff\tOK",
          "ar": "\u062A\u0633\u0648\u0628\u0627\u0633\u0627",
          "ja": "\u7FFC"
        }
      ]
    }
  ]
})JSON";

    const auto graph = parse_trigger_graph_json(kJson);
    const auto& dlg = std::get<ClassicShowBannerDialogueAction>(graph.rules[0].then[0].payload);
    assert(dlg.text.en == "Rocket \xF0\x9F\x9A\x80 Kickoff\tOK");
    assert(dlg.text.ar == "تسوباسا");
    assert(dlg.text.ja == "翼");
    assert(classic_text_contains_arabic(dlg.text.ar));
}

void test_malformed_json_syntax_errors_with_line_col() {
    // Empty input
    expect_json_error([&] { parse_trigger_graph_json("   \n "); });

    // Trailing comma
    const auto e1 = expect_json_error([&] {
        parse_trigger_graph_json("{\n  \"schema_version\": 1,\n  \"rules\": [],\n}");
    });
    assert(e1.line == 4u);

    // Duplicate key
    const auto e2 = expect_json_error([&] {
        parse_trigger_graph_json("{\n  \"schema_version\": 1,\n  \"schema_version\": 1,\n  \"rules\": []\n}");
    });
    assert(e2.line == 3u && e2.column == 3u);

    // Comment, unquoted key, lone surrogate, leading zero, bad escape, trailing content
    expect_json_error([&] { parse_trigger_graph_json("{ /* comment */ \"schema_version\": 1, \"rules\": [] }"); });
    expect_json_error([&] { parse_trigger_graph_json("{ schema_version: 1, \"rules\": [] }"); });
    expect_json_error([&] { parse_trigger_graph_json("{\"schema_version\": 1, \"graph_id\": \"\\uD800\", \"rules\": []}"); });
    expect_json_error([&] { parse_trigger_graph_json("{\"schema_version\": 01, \"rules\": []}"); });
    expect_json_error([&] { parse_trigger_graph_json("{\"schema_version\": 1, \"graph_id\": \"\\x20\", \"rules\": []}"); });
    expect_json_error([&] { parse_trigger_graph_json("{\"schema_version\": 1, \"rules\": []} extra"); });

    // Deep nesting > 64
    std::string deep(70u, '[');
    deep.append(70u, ']');
    expect_json_error([&] { parse_trigger_graph_json(deep); });
}

void test_schema_validation_errors_with_line_col() {
    // Unsupported schema_version
    expect_json_error([&] { parse_trigger_graph_json("{\"schema_version\": 2, \"rules\": []}"); });

    // Invalid fire_policy enum with line/col
    const auto e_fp = expect_json_error([&] {
        parse_trigger_graph_json(
            "{\n  \"schema_version\": 1,\n  \"rules\": [{\n    \"rule_id\": \"r1\",\n    \"fire_policy\": \"forever\",\n"
            "    \"when\": {\"kind\": \"period_equals\", \"period\": 1},\n"
            "    \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"x\"}]\n  }]\n}");
    });
    assert(e_fp.line == 5u);

    // Duplicate rule_id
    const auto e_dup = expect_json_error([&] {
        parse_trigger_graph_json(
            "{\n  \"schema_version\": 1,\n  \"rules\": [\n"
            "    {\"rule_id\": \"dup\", \"fire_policy\": \"once_per_match\", \"when\": {\"kind\": \"period_equals\", \"period\": 1}, \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"a\"}]},\n"
            "    {\"rule_id\": \"dup\", \"fire_policy\": \"once_per_match\", \"when\": {\"kind\": \"period_equals\", \"period\": 2}, \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"b\"}]}\n"
            "  ]\n}");
    });
    assert(e_dup.line == 5u);

    // Wrong types & invalid ranges & unknown property
    expect_json_error([&] {
        parse_trigger_graph_json(
            "{\"schema_version\": 1, \"rules\": [{\"rule_id\": \"r\", \"enabled\": \"true\", \"fire_policy\": \"once_per_match\","
            "\"when\": {\"kind\": \"period_equals\", \"period\": 1}, \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"a\"}]}]}");
    });
    expect_json_error([&] {
        parse_trigger_graph_json(
            "{\"schema_version\": 1, \"rules\": [{\"rule_id\": \"r\", \"fire_policy\": \"once_per_match\","
            "\"when\": {\"kind\": \"period_equals\", \"period\": 6}, \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"a\"}]}]}");
    });
    expect_json_error([&] {
        parse_trigger_graph_json(
            "{\"schema_version\": 1, \"rules\": [{\"rule_id\": \"r\", \"fire_policy\": \"once_per_match\","
            "\"when\": {\"kind\": \"clock_range\", \"min_ticks\": 50, \"max_ticks\": 10}, \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"a\"}]}]}");
    });
    expect_json_error([&] {
        parse_trigger_graph_json(
            "{\"schema_version\": 1, \"rules\": [{\"rule_id\": \"r\", \"fire_policy\": \"once_per_match\","
            "\"when\": {\"kind\": \"all_of\", \"children\": []}, \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"a\"}]}]}");
    });
    expect_json_error([&] {
        parse_trigger_graph_json(
            "{\"schema_version\": 1, \"rules\": [{\"rule_id\": \"r\", \"fire_policy\": \"once_per_match\","
            "\"when\": {\"kind\": \"period_equals\", \"period\": 1}, \"then\": []}]}");
    });
    expect_json_error([&] {
        parse_trigger_graph_json(
            "{\"schema_version\": 1, \"unknown_field\": 1, \"rules\": []}");
    });
    expect_json_error([&] {
        parse_trigger_graph_json(
            "{\"schema_version\": 1, \"rules\": [{\"rule_id\": \"r\", \"fire_policy\": \"cooldown_ticks\","
            "\"when\": {\"kind\": \"period_equals\", \"period\": 1}, \"then\": [{\"kind\": \"switch_audio_track\", \"track_id\": \"a\"}]}]}");
    });
}

void test_binary_snapshot_crc32_and_corruption_rejection() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "snap_rule",
        ClassicTriggerCondition::make_period_equals(1u),
        {
            ClassicTriggerAction::modify_actor_stat(1u, ClassicActorStatKind::shot_power_bonus, 15, 0, 50),
            ClassicTriggerAction::unlock_or_lock_special_move(1u, "drive_shot", true),
            ClassicTriggerAction::complete_objective("obj_snap", 100u, make_sample_text("Snap"))
        },
        ClassicFirePolicy::cooldown_ticks,
        0,
        5u));

    auto rt = graph.create_runtime_state();
    graph.evaluate_triggers(ClassicMatchObservation{}, rt);
    const auto bytes = rt.serialize_state();
    assert(!bytes.empty());

    // Flipping ANY single byte in the serialized snapshot must fail atomically!
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        auto mutated = bytes;
        mutated[i] ^= 0x01u;
        expect_invalid([&] { deserialize_state(mutated); });
    }

    // Truncated or extra trailing byte must fail.
    for (std::size_t cut = 0; cut < bytes.size(); ++cut) {
        std::vector<std::uint8_t> truncated(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        expect_invalid([&] { deserialize_state(truncated); });
    }
    auto extended = bytes;
    extended.push_back(0u);
    expect_invalid([&] { deserialize_state(extended); });

    // Non-zero trailing bitset padding in runtime state must fail serialize_state!
    auto bad_rt = rt;
    bad_rt.fired_rule_bits[0] |= (1ULL << 63u);
    expect_invalid([&] { bad_rt.serialize_state(); });
}

void test_atomic_error_preserves_runtime_state() {
    ClassicEventTriggerGraph graph;
    graph.rules.push_back(make_simple_rule(
        "valid_rule",
        ClassicTriggerCondition::make_period_equals(1u),
        {ClassicTriggerAction::switch_audio_track("ok_bgm")},
        ClassicFirePolicy::once_per_match));

    auto rt = graph.create_runtime_state();
    graph.evaluate_triggers(ClassicMatchObservation{}, rt);
    const auto baseline = rt;

    ClassicMatchObservation bad_obs;
    bad_obs.period = 9u; // Invalid period
    expect_invalid([&] { graph.evaluate_triggers(bad_obs, rt); });
    assert(rt == baseline);

    // Duplicate rule_id in manually constructed graph
    graph.rules.push_back(graph.rules[0]);
    expect_invalid([&] { graph.evaluate_triggers(ClassicMatchObservation{}, rt); });
    assert(rt == baseline);
}

void test_large_bitset_more_than_64_rules_and_objectives() {
    ClassicEventTriggerGraph graph;
    for (std::uint32_t i = 0; i < 130u; ++i) {
        graph.rules.push_back(make_simple_rule(
            "rule_" + std::to_string(i),
            ClassicTriggerCondition::make_clock_range(i, i),
            {ClassicTriggerAction::complete_objective("obj_" + std::to_string(i), 10u, make_sample_text("Milestone"))},
            ClassicFirePolicy::once_per_match));
    }

    auto rt = graph.create_runtime_state();
    assert(rt.fired_rule_bits.size() == 3u); // ceil(130 / 64) == 3

    for (std::uint32_t tick : {0u, 63u, 64u, 65u, 129u}) {
        ClassicMatchObservation obs;
        obs.clock_ticks = tick;
        const auto res = graph.evaluate_triggers(obs, rt);
        assert(res.size() == 1u);
    }

    const auto reloaded = ClassicTriggerRuntimeState::deserialize_state(rt.serialize_state());
    assert(reloaded == rt);
    assert(reloaded.awarded_xp_total == 50ULL);
    for (std::uint32_t i = 0; i < 130u; ++i) {
        const bool expected = (i == 0u || i == 63u || i == 64u || i == 65u || i == 129u);
        assert(reloaded.has_rule_fired("rule_" + std::to_string(i)) == expected);
        assert(reloaded.has_awarded_objective("obj_" + std::to_string(i)) == expected);
    }
}

void test_rule_reordering_preserves_runtime_fired_bits() {
    ClassicEventTriggerGraph graph_a;
    graph_a.rules.push_back(make_simple_rule(
        "rule_alpha",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::kickoff),
        {ClassicTriggerAction::play_cutscene("intro_a", true)},
        ClassicFirePolicy::once_per_match));
    graph_a.rules.push_back(make_simple_rule(
        "rule_beta",
        ClassicTriggerCondition::make_match_event(ClassicMatchEventKind::goal_scored),
        {ClassicTriggerAction::play_cutscene("goal_b", true)},
        ClassicFirePolicy::once_per_match));

    auto rt = graph_a.create_runtime_state();
    ClassicMatchObservation obs;
    obs.event = ClassicMatchEventKind::kickoff;
    assert(graph_a.evaluate_triggers(obs, rt).size() == 1u);

    auto reloaded = ClassicTriggerRuntimeState::deserialize_state(rt.serialize_state());

    // Reorder rules in Graph B: beta first, alpha second!
    ClassicEventTriggerGraph graph_b;
    graph_b.rules.push_back(graph_a.rules[1]);
    graph_b.rules.push_back(graph_a.rules[0]);

    // rule_alpha MUST remain fired and NOT re-fire!
    assert(graph_b.evaluate_triggers(obs, reloaded).empty());
    assert(reloaded.has_rule_fired("rule_alpha"));
    assert(!reloaded.has_rule_fired("rule_beta"));

    obs.event = ClassicMatchEventKind::goal_scored;
    const auto res = graph_b.evaluate_triggers(obs, reloaded);
    assert(res.size() == 1u && res[0].rule_id == "rule_beta");
}

} // namespace

int main() {
    test_rival_matchup_tsubasa_vs_hyuga_cutscene();
    test_trailing_score_comeback_buff();
    test_arabic_rtl_objective_once_only_and_save_reload_idempotence();
    test_all_match_event_kinds();
    test_all_periods_including_penalty_shootout();
    test_clock_range_boundaries();
    test_score_state_all_operators();
    test_ball_in_zone_boundaries_and_negative_coords();
    test_actor_check_roles_and_possession_side();
    test_stat_threshold_team_stats();
    test_stat_threshold_actor_stamina_and_bonuses();
    test_composable_and_or_not_logic();
    test_priority_ordering_and_tie_breaking();
    test_disabled_rules_never_fire();
    test_fire_policy_once_per_period();
    test_fire_policy_cooldown_ticks();
    test_fire_policy_every_match();
    test_modify_actor_stat_clamping_and_saturation();
    test_special_move_unlock_and_lock_toggle();
    test_force_match_result_and_persistent_track_shader();
    test_json_round_trip_pretty_and_compact();
    test_json_unicode_surrogate_pair_and_escapes();
    test_malformed_json_syntax_errors_with_line_col();
    test_schema_validation_errors_with_line_col();
    test_binary_snapshot_crc32_and_corruption_rejection();
    test_atomic_error_preserves_runtime_state();
    test_large_bitset_more_than_64_rules_and_objectives();
    test_rule_reordering_preserves_runtime_fired_bits();
    std::cout << "PASS classic_agy_event_triggers_tests (28 tests)\n";
    return 0;
}
