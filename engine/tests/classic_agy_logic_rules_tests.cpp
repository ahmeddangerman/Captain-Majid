#include "captain/classic_agy_logic_rules.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace {

int g_tests_run = 0;
int g_assertions_checked = 0;

void fail_check(const char* expr, int line) {
    std::cerr << "FAIL at line " << line << ": " << expr << '\n';
    std::exit(1);
}

#define CHECK(expr)                                      \
    do {                                                 \
        ++g_assertions_checked;                          \
        if (!(expr)) {                                   \
            fail_check(#expr, __LINE__);                 \
        }                                                \
    } while (false)

#define RUN_TEST(fn)                                     \
    do {                                                 \
        ++g_tests_run;                                   \
        fn();                                            \
    } while (false)

// 1. Original defaults & is_original_exact()
void test_original_defaults_and_exact_flag() {
    const captain::ClassicLogicRuleset r{};
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    CHECK(r == orig);
    CHECK(r.schema_version == 1u);
    CHECK(r.preset == captain::ClassicDifficultyPreset::original);
    CHECK(r.is_original_exact());
    CHECK(r.validate().valid);

    CHECK(r.field_contact_numerator == 64u);
    CHECK(r.keeper_save_numerator == 192u);
    CHECK(r.blow_away_power_threshold == 160u);
    CHECK(r.foul_base_chance_permille == 250u);
    CHECK(r.critical_save_bonus == 64u);

    CHECK(r.dribble_stamina_cost_normal == 3u);
    CHECK(r.dribble_stamina_cost_fragile == 5u);
    CHECK(r.passive_regen_normal == 2u);
    CHECK(r.passive_regen_fragile == 1u);
    CHECK(r.fragile_special_surcharge_percent == 50u);
    CHECK(r.halftime_recovery_percent == 100u);

    CHECK(r.regulation_half_ticks_normal == 180u);
    CHECK(r.regulation_half_ticks_long == 210u);
    CHECK(r.extra_time_half_ticks == 90u);
    CHECK(r.added_time_max_ticks == 12u);
    CHECK(r.enable_extra_time);
    CHECK(r.enable_penalty_shootout);
    CHECK(r.penalty_initial_rounds == 5u);

    CHECK(r.carrier_speed_scale_permille == 1000u);
    CHECK(r.defender_speed_scale_permille == 1000u);
    CHECK(r.pass_speed_scale_permille == 1000u);
    CHECK(r.shot_power_decay_per_step == 0u);

    auto mutated = r;
    mutated.preset = captain::ClassicDifficultyPreset::custom;
    CHECK(!mutated.is_original_exact());

    auto mutated_field = r;
    mutated_field.dribble_stamina_cost_normal = 2u;
    CHECK(!mutated_field.is_original_exact());

    auto mutated_ai = r;
    mutated_ai.ai_behavior.attack.shot_weight = 56u;
    CHECK(!mutated_ai.is_original_exact());
}

// 2. Original field contact math parity (NES 16-bit numerator wrap + 8-bit cap)
void test_field_contact_math_original_and_custom() {
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);

    // Ordinary non-wrapping cases: (incoming_power * 64) / strength
    CHECK(orig.evaluate_field_contact_ratio(100u, 80u) == 80u);
    CHECK(orig.evaluate_field_contact_ratio(0u, 50u) == 0u);
    CHECK(orig.evaluate_field_contact_ratio(500u, 10u) == 255u); // 8-bit clamp
    CHECK(orig.evaluate_field_contact_ratio(100u, 0u) == 255u);  // zero denominator clamp in original

    // Exact 16-bit numerator wrap parity with defender_contact.cpp:
    // 1200 * 64 = 76800 -> uint16_t(76800) = 11264 -> 11264 / 100 = 112.
    CHECK(orig.evaluate_field_contact_ratio(1200u, 100u) == 112u);

    // Non-exact custom preset uses clean 64-bit arithmetic without 16-bit wrap or 255 cap.
    auto custom = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::custom);
    CHECK(custom.evaluate_field_contact_ratio(1200u, 100u) == 768u);
    CHECK(custom.evaluate_field_contact_ratio(100u, 0u) == 65535u);
    custom.field_contact_numerator = 128u;
    CHECK(custom.evaluate_field_contact_ratio(100u, 80u) == 160u);
}

// 3. Original keeper save math parity (NES 16-bit numerator wrap + 8-bit cap)
void test_keeper_save_math_original_and_custom() {
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);

    CHECK(orig.evaluate_keeper_save_ratio(100u, 160u) == 120u);
    CHECK(orig.evaluate_keeper_save_ratio(200u, 10u) == 255u);
    CHECK(orig.evaluate_keeper_save_ratio(100u, 0u) == 255u);

    // Exact 16-bit numerator wrap parity with goalkeeper.cpp:
    // 400 * 192 = 76800 -> uint16_t(76800) = 11264 -> 11264 / 100 = 112.
    CHECK(orig.evaluate_keeper_save_ratio(400u, 100u) == 112u);

    // Custom non-exact skips 16-bit wrap and saturates at uint16_t max.
    auto custom = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::custom);
    CHECK(custom.evaluate_keeper_save_ratio(400u, 100u) == 768u);
    custom.keeper_save_numerator = 4000u;
    CHECK(custom.evaluate_keeper_save_ratio(50000u, 1u) == 65535u);
}

// 4. Fragile (Misugi type 32) special stamina surcharge parity & custom scaling
void test_fragile_stamina_cost_parity() {
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    CHECK(orig.apply_fragile_stamina_cost(100u, false) == 100u);
    CHECK(orig.apply_fragile_stamina_cost(100u, true) == 150u);
    CHECK(orig.apply_fragile_stamina_cost(15u, true) == 22u); // floor(15/2) == 7 -> 22
    CHECK(orig.apply_fragile_stamina_cost(1u, true) == 1u);
    CHECK(orig.apply_fragile_stamina_cost(0u, true) == 0u);
    // Original wraps uint16 on overflow (matching energy.cpp static_cast<uint16_t>).
    CHECK(orig.apply_fragile_stamina_cost(50000u, true) == static_cast<std::uint16_t>(50000u + 25000u));

    const auto story = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::story);
    CHECK(story.apply_fragile_stamina_cost(100u, false) == 100u);
    CHECK(story.apply_fragile_stamina_cost(100u, true) == 125u);
    CHECK(story.apply_fragile_stamina_cost(60000u, true) == 65535u); // custom/story saturates cleanly

    const auto hard = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::hard);
    CHECK(hard.apply_fragile_stamina_cost(100u, true) == 165u);
}

// 5. Dribble delta (signed negative) and passive regen (signed positive)
void test_dribble_delta_and_passive_regen() {
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    CHECK(orig.compute_dribble_stamina_delta(false) == -3);
    CHECK(orig.compute_dribble_stamina_delta(true) == -5);
    CHECK(orig.compute_passive_stamina_regen(false) == 2);
    CHECK(orig.compute_passive_stamina_regen(true) == 1);

    const auto story = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::story);
    CHECK(story.compute_dribble_stamina_delta(false) == -2);
    CHECK(story.compute_dribble_stamina_delta(true) == -3);
    CHECK(story.compute_passive_stamina_regen(false) == 3);
    CHECK(story.compute_passive_stamina_regen(true) == 2);

    const auto hard = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::hard);
    CHECK(hard.compute_dribble_stamina_delta(false) == -4);
    CHECK(hard.compute_dribble_stamina_delta(true) == -6);
    CHECK(hard.compute_passive_stamina_regen(false) == 1);
    CHECK(hard.compute_passive_stamina_regen(true) == 1);
}

// 6. Halftime & pre-ET stamina recovery helpers
void test_halftime_and_pre_et_recovery() {
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    // Period 1 (halftime): normal = max >> 3, fragile = max >> 4
    CHECK(orig.compute_halftime_recovery_amount(800u, false, 1u) == 100u);
    CHECK(orig.compute_halftime_recovery_amount(800u, true, 1u) == 50u);
    // Period 2 (pre-ET): normal = max >> 2, fragile = max >> 3
    CHECK(orig.compute_halftime_recovery_amount(800u, false, 2u) == 200u);
    CHECK(orig.compute_halftime_recovery_amount(800u, true, 2u) == 100u);
    // Other periods restore 0
    CHECK(orig.compute_halftime_recovery_amount(800u, false, 0u) == 0u);
    CHECK(orig.compute_halftime_recovery_amount(800u, false, 3u) == 0u);

    const auto story = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::story);
    CHECK(story.compute_halftime_recovery_amount(800u, false, 1u) == 150u); // 100 * 150%
    CHECK(story.compute_halftime_recovery_amount(800u, true, 1u) == 75u);   // 50 * 150%

    auto custom = orig;
    custom.preset = captain::ClassicDifficultyPreset::custom;
    custom.halftime_recovery_percent = 200u;
    CHECK(custom.compute_halftime_recovery_amount(800u, false, 1u) == 200u);
    custom.halftime_recovery_percent = 0u;
    CHECK(custom.compute_halftime_recovery_amount(800u, false, 1u) == 0u);
}

// 7. Speed scaling, shot decay, blow-away threshold, foul roll, and AI zone lookup
void test_movement_decay_foul_and_ai_zone_helpers() {
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    CHECK(orig.scale_carrier_speed(120u) == 120u);
    CHECK(orig.scale_defender_speed(95u) == 95u);
    CHECK(orig.scale_pass_speed(200u) == 200u);
    CHECK(orig.apply_shot_power_decay(200u, 10u) == 200u);
    CHECK(!orig.exceeds_blow_away_threshold(159u));
    CHECK(orig.exceeds_blow_away_threshold(160u));

    // Matches defender_outcome.cpp: random_first <= (keeper_area ? 15 : 63)
    CHECK(orig.triggers_foul_roll(0u, false));
    CHECK(orig.triggers_foul_roll(63u, false));
    CHECK(!orig.triggers_foul_roll(64u, false));
    CHECK(orig.triggers_foul_roll(15u, true));
    CHECK(!orig.triggers_foul_roll(16u, true));

    auto custom = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::custom);
    custom.carrier_speed_scale_permille = 1250u;
    custom.defender_speed_scale_permille = 500u;
    custom.pass_speed_scale_permille = 100u;
    custom.shot_power_decay_per_step = 15u;
    custom.foul_base_chance_permille = 0u;
    CHECK(custom.scale_carrier_speed(100u) == 125u);
    CHECK(custom.scale_defender_speed(100u) == 50u);
    CHECK(custom.scale_pass_speed(1u) == 1u); // Never stalls positive base speed to 0
    CHECK(custom.scale_pass_speed(0u) == 0u);
    CHECK(custom.apply_shot_power_decay(100u, 4u) == 40u);
    CHECK(custom.apply_shot_power_decay(50u, 4u) == 0u);
    CHECK(!custom.triggers_foul_roll(0u, false));

    custom.foul_base_chance_permille = 1000u;
    CHECK(custom.triggers_foul_roll(255u, false));

    CHECK(orig.ai_zone(captain::ClassicFieldZone::defense) == orig.ai_behavior.defense);
    CHECK(orig.ai_zone(captain::ClassicFieldZone::midfield) == orig.ai_behavior.midfield);
    CHECK(orig.ai_zone(captain::ClassicFieldZone::attack) == orig.ai_behavior.attack);
}

// 8. Presets validation & distinction
void test_presets_distinct_and_valid() {
    const auto orig = captain::ClassicLogicRuleset::from_preset(captain::ClassicDifficultyPreset::original);
    const auto story = captain::ClassicLogicRuleset::from_preset(captain::ClassicDifficultyPreset::story);
    const auto hard = captain::ClassicLogicRuleset::from_preset(captain::ClassicDifficultyPreset::hard);
    const auto custom = captain::ClassicLogicRuleset::from_preset(captain::ClassicDifficultyPreset::custom);

    CHECK(orig.validate().valid);
    CHECK(story.validate().valid);
    CHECK(hard.validate().valid);
    CHECK(custom.validate().valid);

    CHECK(!story.is_original_exact());
    CHECK(!hard.is_original_exact());
    CHECK(!custom.is_original_exact());

    CHECK(orig != story);
    CHECK(orig != hard);
    CHECK(story != hard);
    CHECK(orig != custom);

    CHECK(captain::classic_difficulty_preset_name(captain::ClassicDifficultyPreset::original) == "original");
    CHECK(captain::classic_difficulty_preset_name(captain::ClassicDifficultyPreset::story) == "story");
    CHECK(captain::classic_difficulty_preset_name(captain::ClassicDifficultyPreset::hard) == "hard");
    CHECK(captain::classic_difficulty_preset_name(captain::ClassicDifficultyPreset::custom) == "custom");

    CHECK(captain::parse_classic_difficulty_preset("original") == captain::ClassicDifficultyPreset::original);
    CHECK(captain::parse_classic_difficulty_preset("story") == captain::ClassicDifficultyPreset::story);
    CHECK(captain::parse_classic_difficulty_preset("hard") == captain::ClassicDifficultyPreset::hard);
    CHECK(captain::parse_classic_difficulty_preset("custom") == captain::ClassicDifficultyPreset::custom);
    CHECK(!captain::parse_classic_difficulty_preset("Original").has_value());
    CHECK(!captain::parse_classic_difficulty_preset("nightmare").has_value());
}

// 9. JSON round-trip across all presets and indent modes + exact schema keys check
void test_json_roundtrip_all_presets_and_schema_keys() {
    const captain::ClassicDifficultyPreset presets[] = {
        captain::ClassicDifficultyPreset::original,
        captain::ClassicDifficultyPreset::story,
        captain::ClassicDifficultyPreset::hard,
        captain::ClassicDifficultyPreset::custom,
    };

    for (const auto p : presets) {
        const auto expected = captain::make_classic_logic_ruleset(p);
        for (const int indent : {0, 2, 4}) {
            const std::string json = expected.to_json(indent);
            const auto parsed = captain::parse_classic_logic_ruleset_json(json);
            CHECK(parsed.ok);
            CHECK(parsed.error.empty());
            CHECK(parsed.line == 0u);
            CHECK(parsed.column == 0u);
            CHECK(parsed.ruleset == expected);
            CHECK(parsed.ruleset.deterministic_crc32() == expected.deterministic_crc32());
        }
    }

    // Verify compact JSON has no newlines while pretty JSON does, and schema keys match.
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    const std::string compact = orig.to_json(0);
    CHECK(compact.find('\n') == std::string::npos);
    const std::string pretty = orig.to_json(2);
    CHECK(pretty.find('\n') != std::string::npos);

    const auto dom = captain::parse_classic_json(pretty);
    CHECK(dom.ok);
    const std::vector<std::string> expected_keys{
        "schema_version",
        "preset",
        "field_contact_numerator",
        "keeper_save_numerator",
        "blow_away_power_threshold",
        "foul_base_chance_permille",
        "critical_save_bonus",
        "dribble_stamina_cost_normal",
        "dribble_stamina_cost_fragile",
        "passive_regen_normal",
        "passive_regen_fragile",
        "fragile_special_surcharge_percent",
        "halftime_recovery_percent",
        "regulation_half_ticks_normal",
        "regulation_half_ticks_long",
        "extra_time_half_ticks",
        "added_time_max_ticks",
        "enable_extra_time",
        "enable_penalty_shootout",
        "penalty_initial_rounds",
        "carrier_speed_scale_permille",
        "defender_speed_scale_permille",
        "pass_speed_scale_permille",
        "shot_power_decay_per_step",
        "ai_behavior",
    };
    CHECK(dom.root.object_value.size() == expected_keys.size());
    for (std::size_t i = 0u; i < expected_keys.size(); ++i) {
        CHECK(dom.root.object_value[i].first == expected_keys[i]);
    }
}

// 10. Partial override merging on top of original & named presets
void test_partial_override_merging() {
    // Empty object keeps exact original
    const auto empty_res = captain::parse_classic_logic_ruleset_json("{}");
    CHECK(empty_res.ok);
    CHECK(empty_res.ruleset == captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original));
    CHECK(empty_res.ruleset.is_original_exact());

    // Partial override without "preset" flips preset to custom and preserves unspecified original fields
    const auto partial = captain::parse_classic_logic_ruleset_json(R"({
        "field_contact_numerator": 80,
        "enable_extra_time": false
    })");
    CHECK(partial.ok);
    CHECK(partial.ruleset.preset == captain::ClassicDifficultyPreset::custom);
    CHECK(!partial.ruleset.is_original_exact());
    CHECK(partial.ruleset.field_contact_numerator == 80u);
    CHECK(!partial.ruleset.enable_extra_time);
    CHECK(partial.ruleset.keeper_save_numerator == 192u);
    CHECK(partial.ruleset.regulation_half_ticks_normal == 180u);
    CHECK(partial.ruleset.ai_behavior == captain::ClassicLogicRuleset{}.ai_behavior);

    // Specifying "preset": "story" starts from story defaults then merges overrides
    const auto story_patch = captain::parse_classic_logic_ruleset_json(R"({
        "preset": "story",
        "halftime_recovery_percent": 175
    })");
    CHECK(story_patch.ok);
    CHECK(story_patch.ruleset.preset == captain::ClassicDifficultyPreset::story);
    CHECK(story_patch.ruleset.halftime_recovery_percent == 175u);
    CHECK(story_patch.ruleset.dribble_stamina_cost_normal == 2u); // inherited from story

    // Deep nested AI zone partial override
    const auto ai_patch = captain::parse_classic_logic_ruleset_json(R"({
        "ai_behavior": {
            "attack": {
                "shot_weight": 95
            }
        }
    })");
    CHECK(ai_patch.ok);
    CHECK(ai_patch.ruleset.preset == captain::ClassicDifficultyPreset::custom);
    CHECK(ai_patch.ruleset.ai_behavior.attack.shot_weight == 95u);
    CHECK(ai_patch.ruleset.ai_behavior.attack.pass_weight == 20u); // unchanged original
    CHECK(ai_patch.ruleset.ai_behavior.defense == captain::ClassicLogicRuleset{}.ai_behavior.defense);
    CHECK(ai_patch.ruleset.ai_behavior.midfield == captain::ClassicLogicRuleset{}.ai_behavior.midfield);
}

// 11. Two-arg merge and atomic apply_classic_logic_ruleset_json non-mutation on error
void test_atomic_apply_and_base_merge() {
    auto live = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::story);
    live.added_time_max_ticks = 9u;
    const auto before_crc = live.deterministic_crc32();

    std::string err;
    std::size_t line = 0u;
    std::size_t col = 0u;

    // Invalid JSON must leave `live` completely untouched!
    CHECK(!captain::apply_classic_logic_ruleset_json(
        live,
        "{\n  \"carrier_speed_scale_permille\": 99999\n}",
        &err,
        &line,
        &col));
    CHECK(!err.empty());
    CHECK(line == 2u);
    CHECK(col == 35u);
    CHECK(live.added_time_max_ticks == 9u);
    CHECK(live.preset == captain::ClassicDifficultyPreset::story);
    CHECK(live.deterministic_crc32() == before_crc);

    // Valid custom patch on top of `live` preserves `live`'s story fields + added_time_max_ticks == 9
    CHECK(captain::apply_classic_logic_ruleset_json(
        live,
        R"({"preset": "custom", "keeper_save_numerator": 220})",
        &err,
        &line,
        &col));
    CHECK(err.empty());
    CHECK(line == 0u);
    CHECK(col == 0u);
    CHECK(live.preset == captain::ClassicDifficultyPreset::custom);
    CHECK(live.added_time_max_ticks == 9u);
    CHECK(live.dribble_stamina_cost_normal == 2u);
    CHECK(live.keeper_save_numerator == 220u);
}

// 12. Comments, BOM, CRLF, and whitespace tolerance
void test_json_comments_bom_and_whitespace() {
    const std::string json_with_bom_and_comments =
        "\xEF\xBB\xBF"
        "// Top-level comment\r\n"
        "{\r\n"
        "  /* Multi-line block comment\r\n"
        "     with // nested slashes and * stars */\r\n"
        "  \"field_contact_numerator\": 70, // trailing inline comment\r\n"
        "  \"shot_power_decay_per_step\": /* inline */ 3\r\n"
        "} // end comment\r\n";

    const auto res = captain::parse_classic_logic_ruleset_json(json_with_bom_and_comments);
    CHECK(res.ok);
    CHECK(res.ruleset.field_contact_numerator == 70u);
    CHECK(res.ruleset.shot_power_decay_per_step == 3u);
    CHECK(res.ruleset.preset == captain::ClassicDifficultyPreset::custom);
}

// 13. Strings, escapes, UTF-8 (Arabic/Japanese), and UTF-16 surrogate pairs
void test_json_strings_escapes_utf8_and_surrogates() {
    const std::string src =
        "{\n"
        "  \"escaped\": \"a\\\"b\\\\c\\/d\\b\\f\\n\\r\\t\",\n"
        "  \"ascii_u\": \"\\u0041\\u007a\",\n"
        "  \"arabic_raw\": \"كابتن ماجد\",\n"
        "  \"arabic_u\": \"\\u0645\\u0627\\u062c\\u062f\",\n"
        "  \"japanese_raw\": \"キャプテン翼\",\n"
        "  \"emoji_surrogate\": \"\\uD83D\\uDE00\\uD83C\\uDFC6\"\n"
        "}";

    const auto parsed = captain::parse_classic_json(src);
    CHECK(parsed.ok);
    CHECK(parsed.root.type == captain::ClassicJsonType::object);

    const auto* esc = parsed.root.find("escaped");
    CHECK(esc && esc->string_value == "a\"b\\c/d\b\f\n\r\t");

    const auto* asc = parsed.root.find("ascii_u");
    CHECK(asc && asc->string_value == "Az");

    const auto* ar_raw = parsed.root.find("arabic_raw");
    CHECK(ar_raw && ar_raw->string_value == "كابتن ماجد");

    const auto* ar_u = parsed.root.find("arabic_u");
    CHECK(ar_u && ar_u->string_value == "ماجد");

    const auto* ja_raw = parsed.root.find("japanese_raw");
    CHECK(ja_raw && ja_raw->string_value == "キャプテン翼");

    const auto* emoji = parsed.root.find("emoji_surrogate");
    CHECK(emoji && emoji->string_value == "\xF0\x9F\x98\x80\xF0\x9F\x8F\x86");

    // Round-trip dump & re-parse
    const std::string dumped = parsed.root.dump(2);
    const auto reparsed = captain::parse_classic_json(dumped);
    CHECK(reparsed.ok);
    CHECK(reparsed.root == parsed.root);
}

// 14. General JSON numbers, booleans, null, and nested arrays
void test_json_dom_numbers_bools_null_arrays() {
    const std::string src = R"([
        null,
        true,
        false,
        0,
        -0,
        42,
        -999,
        18446744073709551615,
        -9223372036854775808,
        3.14159,
        -2.5e-3,
        [],
        {},
        [[1, "two"], {"nested": [true, false, null]}]
    ])";

    const auto parsed = captain::parse_classic_json(src);
    CHECK(parsed.ok);
    CHECK(parsed.root.type == captain::ClassicJsonType::array);
    CHECK(parsed.root.array_value.size() == 14u);
    CHECK(parsed.root.array_value[0].type == captain::ClassicJsonType::null_value);
    CHECK(parsed.root.array_value[1].bool_value == true);
    CHECK(parsed.root.array_value[2].bool_value == false);
    CHECK(parsed.root.array_value[3].uint_value == 0u);
    CHECK(parsed.root.array_value[5].uint_value == 42u);
    CHECK(parsed.root.array_value[6].int_value == -999);
    CHECK(parsed.root.array_value[7].is_unsigned_integer);
    CHECK(!parsed.root.array_value[7].is_integer);
    CHECK(parsed.root.array_value[7].uint_value == (std::numeric_limits<std::uint64_t>::max)());
    CHECK(parsed.root.array_value[8].is_integer);
    CHECK(parsed.root.array_value[8].int_value == (std::numeric_limits<std::int64_t>::min)());
    CHECK(!parsed.root.array_value[9].is_integer);
    CHECK(parsed.root.array_value[9].number_value > 3.14 && parsed.root.array_value[9].number_value < 3.15);
    CHECK(parsed.root.array_value[10].number_value < -0.002 && parsed.root.array_value[10].number_value > -0.003);
    CHECK(parsed.root.array_value[11].array_value.empty());
    CHECK(parsed.root.array_value[12].object_value.empty());

    const auto reparsed = captain::parse_classic_json(parsed.root.dump(2));
    CHECK(reparsed.ok);
    CHECK(reparsed.root == parsed.root);
}

// 15. Malformed & truncated JSON syntax atomic rejection
void test_json_syntax_and_truncation_rejection() {
    const char* bad_inputs[] = {
        "",
        "   \n\t  ",
        "// only comment",
        "/* unterminated comment",
        "{",
        "{\"preset\": \"original\"",
        "{\"preset\": \"original\",}",
        "[1, 2,]",
        "[1, 2",
        "{\"a\" 1}",
        "{1: 2}",
        "\"unterminated string",
        "\"trailing\\",
        "{} trailing",
        "tru",
        "nul",
        "falsehood",
    };

    for (const char* raw : bad_inputs) {
        const auto dom_res = captain::parse_classic_json(raw);
        CHECK(!dom_res.ok);
        CHECK(!dom_res.error.empty());
        CHECK(dom_res.line >= 1u);
        CHECK(dom_res.column >= 1u);

        const auto rule_res = captain::parse_classic_logic_ruleset_json(raw);
        CHECK(!rule_res.ok);
        CHECK(!rule_res.error.empty());
        CHECK(rule_res.line >= 1u);
        CHECK(rule_res.column >= 1u);
    }

    // Excessive nesting depth guard (> 64)
    const std::string too_deep = std::string(70u, '[') + std::string(70u, ']');
    const auto deep_res = captain::parse_classic_json(too_deep);
    CHECK(!deep_res.ok);
    CHECK(deep_res.error.find("depth") != std::string::npos);
}

// 16. Invalid escapes, unpaired surrogates, control chars, and bad UTF-8 rejection
void test_json_string_escape_and_utf8_rejection() {
    const std::string bad_strings[] = {
        "\"\\q\"",
        "\"\\u12\"",
        "\"\\u12G4\"",
        "\"\\uD800\"",
        "\"\\uD800abc\"",
        "\"\\uD800\\u0041\"",
        "\"\\uDC00\"",
        "\"line\nbreak\"",
        std::string("\"\x01\"", 3),
        std::string("\"\x80\"", 3),           // orphan UTF-8 continuation
        std::string("\"\xC0\xAF\"", 4),       // overlong UTF-8
        std::string("\"\xED\xA0\x80\"", 5),   // UTF-8 encoded surrogate U+D800
    };

    for (const auto& raw : bad_strings) {
        const auto res = captain::parse_classic_json(raw);
        CHECK(!res.ok);
        CHECK(!res.error.empty());
        CHECK(res.line == 1u);
        CHECK(res.column >= 1u);
    }
}

// 17. Malformed numbers, numeric overflows, and float-for-integer rejection
void test_json_number_syntax_and_overflow_rejection() {
    const char* bad_numbers[] = {
        "-",
        "01",
        "-01",
        "+1",
        ".5",
        "1.",
        "1e",
        "1e+",
        "1e-",
        "1e9999",
        "NaN",
        "Infinity",
    };

    for (const char* raw : bad_numbers) {
        const auto res = captain::parse_classic_json(raw);
        CHECK(!res.ok);
        CHECK(!res.error.empty());
    }

    // Overflowing 64-bit integer and fractional numbers for integer fields in ruleset
    const char* bad_rule_numbers[] = {
        R"({"field_contact_numerator": 999999999999999999999999999})",
        R"({"field_contact_numerator": 64.5})",
        R"({"field_contact_numerator": 64.0})",
        R"({"field_contact_numerator": -64})",
    };
    for (const char* raw : bad_rule_numbers) {
        const auto res = captain::parse_classic_logic_ruleset_json(raw);
        CHECK(!res.ok);
        CHECK(!res.error.empty());
        CHECK(res.line == 1u);
    }
}

// 18. Duplicate keys, unknown keys, and type mismatches rejection
void test_json_duplicate_unknown_and_type_mismatch_rejection() {
    const char* invalid_rule_jsons[] = {
        R"({"preset": "original", "preset": "story"})",
        R"({"ai_behavior": {"attack": {"shot_weight": 10, "shot_weight": 20}}})",
        R"({"unknown_field": 123})",
        R"({"ai_behavior": {"goalie": {"shot_weight": 10}}})",
        R"({"ai_behavior": {"defense": {"unknown_weight": 10}}})",
        R"([1, 2, 3])",
        R"(123)",
        R"("original")",
        R"(null)",
        R"({"preset": 0})",
        R"({"preset": "invalid_mode"})",
        R"({"enable_extra_time": 1})",
        R"({"enable_penalty_shootout": "true"})",
        R"({"field_contact_numerator": "64"})",
        R"({"ai_behavior": []})",
        R"({"ai_behavior": {"defense": 5}})",
    };

    for (const char* raw : invalid_rule_jsons) {
        const auto res = captain::parse_classic_logic_ruleset_json(raw);
        CHECK(!res.ok);
        CHECK(!res.error.empty());
        CHECK(res.line >= 1u);
        CHECK(res.column >= 1u);
    }
}

// 19. Validation rejects zero denominators, out-of-range scales, and zero AI weights
void test_validation_bounds_exhaustive() {
    const auto expect_invalid = [](auto mutator, const char* expected_field) {
        auto r = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::custom);
        mutator(r);
        const auto v = r.validate();
        CHECK(!v.valid);
        CHECK(!v.error.empty());
        CHECK(v.field == expected_field);
    };

    expect_invalid([](auto& r) { r.schema_version = 0u; }, "schema_version");
    expect_invalid([](auto& r) { r.schema_version = 2u; }, "schema_version");
    expect_invalid([](auto& r) { r.preset = static_cast<captain::ClassicDifficultyPreset>(99u); }, "preset");

    expect_invalid([](auto& r) { r.field_contact_numerator = 0u; }, "field_contact_numerator");
    expect_invalid([](auto& r) { r.field_contact_numerator = 4097u; }, "field_contact_numerator");
    expect_invalid([](auto& r) { r.keeper_save_numerator = 0u; }, "keeper_save_numerator");
    expect_invalid([](auto& r) { r.keeper_save_numerator = 4097u; }, "keeper_save_numerator");
    expect_invalid([](auto& r) { r.blow_away_power_threshold = 0u; }, "blow_away_power_threshold");
    expect_invalid([](auto& r) { r.foul_base_chance_permille = 1001u; }, "foul_base_chance_permille");
    expect_invalid([](auto& r) { r.critical_save_bonus = 1001u; }, "critical_save_bonus");

    expect_invalid([](auto& r) { r.dribble_stamina_cost_normal = 501u; }, "dribble_stamina_cost_normal");
    expect_invalid([](auto& r) { r.dribble_stamina_cost_fragile = 501u; }, "dribble_stamina_cost_fragile");
    expect_invalid([](auto& r) { r.passive_regen_normal = 501u; }, "passive_regen_normal");
    expect_invalid([](auto& r) { r.passive_regen_fragile = 501u; }, "passive_regen_fragile");
    expect_invalid([](auto& r) { r.fragile_special_surcharge_percent = 501u; }, "fragile_special_surcharge_percent");
    expect_invalid([](auto& r) { r.halftime_recovery_percent = 201u; }, "halftime_recovery_percent");

    expect_invalid([](auto& r) { r.regulation_half_ticks_normal = 0u; }, "regulation_half_ticks_normal");
    expect_invalid([](auto& r) { r.regulation_half_ticks_normal = 3601u; }, "regulation_half_ticks_normal");
    expect_invalid([](auto& r) { r.regulation_half_ticks_long = 0u; }, "regulation_half_ticks_long");
    expect_invalid([](auto& r) { r.regulation_half_ticks_long = 3601u; }, "regulation_half_ticks_long");
    expect_invalid([](auto& r) { r.extra_time_half_ticks = 0u; }, "extra_time_half_ticks");
    expect_invalid([](auto& r) { r.extra_time_half_ticks = 3601u; }, "extra_time_half_ticks");
    expect_invalid([](auto& r) { r.added_time_max_ticks = 601u; }, "added_time_max_ticks");
    expect_invalid([](auto& r) { r.penalty_initial_rounds = 0u; }, "penalty_initial_rounds");
    expect_invalid([](auto& r) { r.penalty_initial_rounds = 21u; }, "penalty_initial_rounds");

    expect_invalid([](auto& r) { r.carrier_speed_scale_permille = 99u; }, "carrier_speed_scale_permille");
    expect_invalid([](auto& r) { r.carrier_speed_scale_permille = 5001u; }, "carrier_speed_scale_permille");
    expect_invalid([](auto& r) { r.defender_speed_scale_permille = 0u; }, "defender_speed_scale_permille");
    expect_invalid([](auto& r) { r.defender_speed_scale_permille = 5001u; }, "defender_speed_scale_permille");
    expect_invalid([](auto& r) { r.pass_speed_scale_permille = 50u; }, "pass_speed_scale_permille");
    expect_invalid([](auto& r) { r.pass_speed_scale_permille = 5001u; }, "pass_speed_scale_permille");
    expect_invalid([](auto& r) { r.shot_power_decay_per_step = 256u; }, "shot_power_decay_per_step");

    expect_invalid([](auto& r) {
        r.ai_behavior.defense.shot_weight = 0u;
        r.ai_behavior.defense.pass_weight = 0u;
        r.ai_behavior.defense.dribble_weight = 0u;
        r.ai_behavior.defense.one_two_weight = 0u;
    }, "ai_behavior.defense.shot_weight");
    expect_invalid([](auto& r) { r.ai_behavior.midfield.pass_weight = 10001u; }, "ai_behavior.midfield.pass_weight");
    expect_invalid([](auto& r) { r.ai_behavior.attack.special_move_aggression_permille = 1001u; },
        "ai_behavior.attack.special_move_aggression_permille");
    expect_invalid([](auto& r) { r.ai_behavior.attack.keeper_rush_aggression_permille = 1001u; },
        "ai_behavior.attack.keeper_rush_aggression_permille");

    // Valid edge boundaries succeed
    auto edge = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::custom);
    edge.halftime_recovery_percent = 0u;
    edge.added_time_max_ticks = 0u;
    edge.carrier_speed_scale_permille = 100u;
    edge.defender_speed_scale_permille = 5000u;
    edge.penalty_initial_rounds = 20u;
    CHECK(edge.validate().valid);
    edge.halftime_recovery_percent = 200u;
    CHECK(edge.validate().valid);
}

// 20. Negative ticks & out-of-range JSON rejection
void test_json_rejects_negative_ticks_and_bad_scales() {
    const char* bad_configs[] = {
        R"({"regulation_half_ticks_normal": -180})",
        R"({"regulation_half_ticks_normal": 0})",
        R"({"extra_time_half_ticks": 0})",
        R"({"added_time_max_ticks": -5})",
        R"({"halftime_recovery_percent": 201})",
        R"({"carrier_speed_scale_permille": 0})",
        R"({"defender_speed_scale_permille": 6000})",
        R"({"penalty_initial_rounds": 0})",
        R"({"ai_behavior": {"midfield": {"shot_weight": 0, "pass_weight": 0, "dribble_weight": 0, "one_two_weight": 0}}})",
    };

    for (const char* raw : bad_configs) {
        const auto res = captain::parse_classic_logic_ruleset_json(raw);
        CHECK(!res.ok);
        CHECK(!res.error.empty());
        CHECK(res.line == 1u);
        CHECK(res.column >= 1u);
    }
}

// 21. Deterministic CRC-32 stability & full field sensitivity
void test_deterministic_crc32_stability_and_field_sensitivity() {
    const auto base = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    const std::uint32_t crc1 = base.deterministic_crc32();
    const std::uint32_t crc2 = base.deterministic_crc32();
    CHECK(crc1 == crc2);
    CHECK(crc1 != 0u);

    // Round-trip via JSON preserves exact CRC-32
    const auto rt = captain::parse_classic_logic_ruleset_json(base.to_json());
    CHECK(rt.ok);
    CHECK(rt.ruleset.deterministic_crc32() == crc1);

    // Mutating ANY single field must produce a distinct CRC-32
    std::vector<std::uint32_t> seen_crcs;
    seen_crcs.push_back(crc1);

    const auto check_mut = [&](auto fn) {
        auto m = base;
        fn(m);
        const std::uint32_t c = m.deterministic_crc32();
        CHECK(c != crc1);
        seen_crcs.push_back(c);
    };

    check_mut([](auto& r) { r.schema_version = 2u; });
    check_mut([](auto& r) { r.preset = captain::ClassicDifficultyPreset::custom; });
    check_mut([](auto& r) { r.field_contact_numerator = 65u; });
    check_mut([](auto& r) { r.keeper_save_numerator = 193u; });
    check_mut([](auto& r) { r.blow_away_power_threshold = 161u; });
    check_mut([](auto& r) { r.foul_base_chance_permille = 251u; });
    check_mut([](auto& r) { r.critical_save_bonus = 65u; });
    check_mut([](auto& r) { r.dribble_stamina_cost_normal = 4u; });
    check_mut([](auto& r) { r.dribble_stamina_cost_fragile = 6u; });
    check_mut([](auto& r) { r.passive_regen_normal = 3u; });
    check_mut([](auto& r) { r.passive_regen_fragile = 2u; });
    check_mut([](auto& r) { r.fragile_special_surcharge_percent = 51u; });
    check_mut([](auto& r) { r.halftime_recovery_percent = 101u; });
    check_mut([](auto& r) { r.regulation_half_ticks_normal = 181u; });
    check_mut([](auto& r) { r.regulation_half_ticks_long = 211u; });
    check_mut([](auto& r) { r.extra_time_half_ticks = 91u; });
    check_mut([](auto& r) { r.added_time_max_ticks = 13u; });
    check_mut([](auto& r) { r.enable_extra_time = false; });
    check_mut([](auto& r) { r.enable_penalty_shootout = false; });
    check_mut([](auto& r) { r.penalty_initial_rounds = 6u; });
    check_mut([](auto& r) { r.carrier_speed_scale_permille = 1001u; });
    check_mut([](auto& r) { r.defender_speed_scale_permille = 1001u; });
    check_mut([](auto& r) { r.pass_speed_scale_permille = 1001u; });
    check_mut([](auto& r) { r.shot_power_decay_per_step = 1u; });

    const auto check_zone_mut = [&](auto zone_getter) {
        check_mut([&](auto& r) { ++zone_getter(r).shot_weight; });
        check_mut([&](auto& r) { ++zone_getter(r).pass_weight; });
        check_mut([&](auto& r) { ++zone_getter(r).dribble_weight; });
        check_mut([&](auto& r) { ++zone_getter(r).one_two_weight; });
        check_mut([&](auto& r) { ++zone_getter(r).special_move_aggression_permille; });
        check_mut([&](auto& r) { ++zone_getter(r).keeper_rush_aggression_permille; });
    };
    check_zone_mut([](auto& r) -> auto& { return r.ai_behavior.defense; });
    check_zone_mut([](auto& r) -> auto& { return r.ai_behavior.midfield; });
    check_zone_mut([](auto& r) -> auto& { return r.ai_behavior.attack; });

    // Confirm all 43 single-field mutations produce pairwise-unique CRC-32 values!
    const std::set<std::uint32_t> unique_crcs(seen_crcs.begin(), seen_crcs.end());
    CHECK(unique_crcs.size() == seen_crcs.size());
}

// 22. Exact line & column diagnostics across multi-line JSONC
void test_exact_line_and_column_diagnostics() {
    const std::string doc =
        "{\n"
        "  // Comment on line 2\n"
        "  \"field_contact_numerator\": 72,\n"
        "  /* multi-line comment\n"
        "     ending here */ \"keeper_save_numerator\": 0\n"
        "}\n";
    // Line 5: "     ending here */ \"keeper_save_numerator\": 0"
    //                                                   ^ col 46
    const auto res = captain::parse_classic_logic_ruleset_json(doc);
    CHECK(!res.ok);
    CHECK(res.line == 5u);
    CHECK(res.column == 46u);
}

// 23. UTF-8 column tracking on multi-byte line before error
void test_utf8_column_tracking() {
    // Line 1: "{\"a\":\"ماجد\",\"b\":}" -> '\"' is col 1, 'a' col 2..
    // "ماجد" is 4 UTF-8 codepoints (columns 7..10), closing '"' is 11, ',' is 12,
    // '"' is 13, 'b' is 14, '"' is 15, ':' is 16, '}' is 17 (unexpected char)
    const std::string doc = "{\"a\":\"ماجد\",\"b\":}";
    const auto res = captain::parse_classic_json(doc);
    CHECK(!res.ok);
    CHECK(res.line == 1u);
    CHECK(res.column == 17u);
}

// 24. Story and Hard gameplay presets produce expected mathematical shifts
void test_preset_gameplay_behavior_ordering() {
    const auto story = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::story);
    const auto orig = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::original);
    const auto hard = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::hard);

    // Attack break-through ratio: story > original > hard
    CHECK(story.evaluate_field_contact_ratio(100u, 100u) > orig.evaluate_field_contact_ratio(100u, 100u));
    CHECK(orig.evaluate_field_contact_ratio(100u, 100u) > hard.evaluate_field_contact_ratio(100u, 100u));

    // Keeper save ratio (attacker perspective): story > original > hard
    CHECK(story.evaluate_keeper_save_ratio(100u, 160u) > orig.evaluate_keeper_save_ratio(100u, 160u));
    CHECK(orig.evaluate_keeper_save_ratio(100u, 160u) > hard.evaluate_keeper_save_ratio(100u, 160u));

    // Fragile surcharge: story < original < hard
    CHECK(story.apply_fragile_stamina_cost(100u, true) < orig.apply_fragile_stamina_cost(100u, true));
    CHECK(orig.apply_fragile_stamina_cost(100u, true) < hard.apply_fragile_stamina_cost(100u, true));

    // Halftime recovery: story > original > hard
    CHECK(story.compute_halftime_recovery_amount(800u, false, 1u) > orig.compute_halftime_recovery_amount(800u, false, 1u));
    CHECK(orig.compute_halftime_recovery_amount(800u, false, 1u) > hard.compute_halftime_recovery_amount(800u, false, 1u));
}

// 25. Enable flags and penalty rounds round-trip and override
void test_clock_and_tiebreaker_flags_override() {
    const auto res = captain::parse_classic_logic_ruleset_json(R"({
        "regulation_half_ticks_normal": 240,
        "regulation_half_ticks_long": 300,
        "extra_time_half_ticks": 120,
        "added_time_max_ticks": 0,
        "enable_extra_time": false,
        "enable_penalty_shootout": false,
        "penalty_initial_rounds": 3
    })");
    CHECK(res.ok);
    CHECK(res.ruleset.regulation_half_ticks_normal == 240u);
    CHECK(res.ruleset.regulation_half_ticks_long == 300u);
    CHECK(res.ruleset.extra_time_half_ticks == 120u);
    CHECK(res.ruleset.added_time_max_ticks == 0u);
    CHECK(!res.ruleset.enable_extra_time);
    CHECK(!res.ruleset.enable_penalty_shootout);
    CHECK(res.ruleset.penalty_initial_rounds == 3u);

    const auto rt = captain::parse_classic_logic_ruleset_json(res.ruleset.to_json(0));
    CHECK(rt.ok);
    CHECK(rt.ruleset == res.ruleset);
}

// 26. All 3 AI zone fields round-trip independently
void test_all_ai_zone_fields_roundtrip() {
    const auto res = captain::parse_classic_logic_ruleset_json(R"({
        "preset": "custom",
        "ai_behavior": {
            "defense": {
                "shot_weight": 1,
                "pass_weight": 70,
                "dribble_weight": 20,
                "one_two_weight": 9,
                "special_move_aggression_permille": 111,
                "keeper_rush_aggression_permille": 222
            },
            "midfield": {
                "shot_weight": 12,
                "pass_weight": 48,
                "dribble_weight": 25,
                "one_two_weight": 15,
                "special_move_aggression_permille": 333,
                "keeper_rush_aggression_permille": 444
            },
            "attack": {
                "shot_weight": 60,
                "pass_weight": 15,
                "dribble_weight": 10,
                "one_two_weight": 15,
                "special_move_aggression_permille": 555,
                "keeper_rush_aggression_permille": 666
            }
        }
    })");
    CHECK(res.ok);
    CHECK(res.ruleset.ai_behavior.defense == (captain::ClassicAiZoneWeights{1u, 70u, 20u, 9u, 111u, 222u}));
    CHECK(res.ruleset.ai_behavior.midfield == (captain::ClassicAiZoneWeights{12u, 48u, 25u, 15u, 333u, 444u}));
    CHECK(res.ruleset.ai_behavior.attack == (captain::ClassicAiZoneWeights{60u, 15u, 10u, 15u, 555u, 666u}));

    const auto rt = captain::parse_classic_logic_ruleset_json(res.ruleset.to_json());
    CHECK(rt.ok);
    CHECK(rt.ruleset == res.ruleset);
}

// 27. Preserving custom CRC-32 across compact vs pretty serialization
void test_compact_vs_pretty_json_equivalence() {
    auto r = captain::make_classic_logic_ruleset(captain::ClassicDifficultyPreset::hard);
    r.blow_away_power_threshold = 215u;
    r.critical_save_bonus = 95u;
    r.foul_base_chance_permille = 400u;

    const auto p1 = captain::parse_classic_logic_ruleset_json(r.to_json(0));
    const auto p2 = captain::parse_classic_logic_ruleset_json(r.to_json(4));
    CHECK(p1.ok && p2.ok);
    CHECK(p1.ruleset == p2.ruleset);
    CHECK(p1.ruleset.deterministic_crc32() == r.deterministic_crc32());
    CHECK(p2.ruleset.deterministic_crc32() == r.deterministic_crc32());
}

// 28. Setting a field to its already-matching original value keeps original exact
void test_noop_override_keeps_original_exact() {
    const auto res = captain::parse_classic_logic_ruleset_json(R"({
        "field_contact_numerator": 64,
        "keeper_save_numerator": 192
    })");
    CHECK(res.ok);
    CHECK(res.ruleset.preset == captain::ClassicDifficultyPreset::original);
    CHECK(res.ruleset.is_original_exact());
}

} // namespace

int main() {
    RUN_TEST(test_original_defaults_and_exact_flag);
    RUN_TEST(test_field_contact_math_original_and_custom);
    RUN_TEST(test_keeper_save_math_original_and_custom);
    RUN_TEST(test_fragile_stamina_cost_parity);
    RUN_TEST(test_dribble_delta_and_passive_regen);
    RUN_TEST(test_halftime_and_pre_et_recovery);
    RUN_TEST(test_movement_decay_foul_and_ai_zone_helpers);
    RUN_TEST(test_presets_distinct_and_valid);
    RUN_TEST(test_json_roundtrip_all_presets_and_schema_keys);
    RUN_TEST(test_partial_override_merging);
    RUN_TEST(test_atomic_apply_and_base_merge);
    RUN_TEST(test_json_comments_bom_and_whitespace);
    RUN_TEST(test_json_strings_escapes_utf8_and_surrogates);
    RUN_TEST(test_json_dom_numbers_bools_null_arrays);
    RUN_TEST(test_json_syntax_and_truncation_rejection);
    RUN_TEST(test_json_string_escape_and_utf8_rejection);
    RUN_TEST(test_json_number_syntax_and_overflow_rejection);
    RUN_TEST(test_json_duplicate_unknown_and_type_mismatch_rejection);
    RUN_TEST(test_validation_bounds_exhaustive);
    RUN_TEST(test_json_rejects_negative_ticks_and_bad_scales);
    RUN_TEST(test_deterministic_crc32_stability_and_field_sensitivity);
    RUN_TEST(test_exact_line_and_column_diagnostics);
    RUN_TEST(test_utf8_column_tracking);
    RUN_TEST(test_preset_gameplay_behavior_ordering);
    RUN_TEST(test_clock_and_tiebreaker_flags_override);
    RUN_TEST(test_all_ai_zone_fields_roundtrip);
    RUN_TEST(test_compact_vs_pretty_json_equivalence);
    RUN_TEST(test_noop_override_keeps_original_exact);

    std::cout << "PASS classic_agy_logic_rules_tests (" << g_tests_run << " test cases, "
              << g_assertions_checked << " checks)\n";
    return 0;
}
