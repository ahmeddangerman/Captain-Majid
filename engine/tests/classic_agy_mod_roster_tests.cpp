#include "captain/classic_agy_mod_roster.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace captain;

template <typename Fn>
void expect_throws_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

template <typename Fn>
ClassicModParseError expect_parse_error(Fn&& fn) {
    try {
        fn();
    } catch (const ClassicModParseError& err) {
        return err;
    }
    assert(false && "Expected ClassicModParseError");
    return ClassicModParseError(0u, 0u, "unreachable");
}

ClassicModPackManifest make_sample_manifest() {
    ClassicModPackManifest m;
    m.schema_version = 1u;
    m.mod_id = "arabia-golden-generation";
    m.version = "1.2.0";
    m.title = {
        "Golden Generation Mod",
        "تعديل الجيل الذهبي",
        "黄金世代モッド"
    };
    m.description = {
        "Custom trilingual roster, combo specials, and stage overrides.\nSupports \"Classic\" & Rebirth.",
        "قائمة لاعبين ثلاثية اللغة مع ضربات ثنائية ومراحل مخصصة.",
        "三言語対応ロスターとコンビ必殺技パック。"
    };
    m.author = "Captain Studio / فريق التطوير";
    m.target_mode = ClassicModTargetMode::classic_override;

    ClassicPlayerMod tsubasa{};
    tsubasa.actor_id = 10u;
    tsubasa.display_name = {"Tsubasa", "ماجد كامل", "大空翼"};
    tsubasa.player_type_flags = kClassicPlayerFlagCaptain;
    tsubasa.base_guts = 320u;
    tsubasa.guts_per_level = 18u;
    tsubasa.dribble = 30u;
    tsubasa.pass = 28u;
    tsubasa.shot = 32u;
    tsubasa.tackle = 22u;
    tsubasa.block = 18u;
    tsubasa.intercept = 24u;
    tsubasa.speed = 29u;
    tsubasa.punch = 0u;
    tsubasa.catch_stat = 0u;
    tsubasa.reaction = 0u;
    tsubasa.dribble_per_level = 2u;
    tsubasa.pass_per_level = 2u;
    tsubasa.shot_per_level = 3u;
    tsubasa.speed_per_level = 1u;
    tsubasa.growth_step_levels = 1u;
    tsubasa.portrait_sprite_key = "portrait_tsubasa";

    ClassicPlayerMod misaki{};
    misaki.actor_id = 11u;
    misaki.display_name = {"Misaki", "ياسين", "岬太郎"};
    misaki.base_guts = 290u;
    misaki.guts_per_level = 15u;
    misaki.dribble = 29u;
    misaki.pass = 31u;
    misaki.shot = 26u;
    misaki.growth_step_levels = 2u;
    misaki.pass_per_level = 3u;
    misaki.portrait_sprite_key = "portrait_misaki";

    ClassicPlayerMod misugi{};
    misugi.actor_id = 32u;
    misugi.display_name = {"Misugi", "مازن", "三杉淳"};
    misugi.player_type_flags = kClassicPlayerFlagFragileStamina; // 32
    misugi.base_guts = 240u;
    misugi.guts_per_level = 10u;
    misugi.dribble = 33u;
    misugi.pass = 32u;
    misugi.shot = 31u;
    misugi.portrait_sprite_key = "portrait_misugi";

    ClassicPlayerMod genzo{};
    genzo.actor_id = 33u;
    genzo.display_name = {"Wakabayashi", "وليد", "若林源三"};
    genzo.player_type_flags = kClassicPlayerFlagGoalkeeper;
    genzo.base_guts = 400u;
    genzo.guts_per_level = 20u;
    genzo.punch = 40u;
    genzo.catch_stat = 45u;
    genzo.reaction = 42u;
    genzo.catch_per_level = 2u;
    genzo.portrait_sprite_key = "portrait_genzo";

    m.players = {tsubasa, misaki, misugi, genzo};

    ClassicSpecialMoveMod drive_shot{};
    drive_shot.move_id = 3u;
    drive_shot.category = ClassicMoveCategory::shot;
    drive_shot.move_name = {"Drive Shot", "الضربة اللولبية", "ドライブシュート"};
    drive_shot.stamina_cost = 200u;
    drive_shot.base_power = 260u;
    drive_shot.blow_away_cap = 2u;
    drive_shot.ball_height_mask = kClassicBallHeightGround;
    drive_shot.required_actor_id = std::uint8_t{10};
    drive_shot.cutscene_id = "scenes/drive_shot";
    drive_shot.sfx_id = "sfx/drive_shot";

    ClassicSpecialMoveMod twin_shot{};
    twin_shot.move_id = 12u;
    twin_shot.category = ClassicMoveCategory::shot;
    twin_shot.move_name = {"Twin Shot", "الضربة المزدوجة", "ツインシュート"};
    twin_shot.stamina_cost = 240u;
    twin_shot.base_power = 310u;
    twin_shot.blow_away_cap = 3u;
    twin_shot.ball_height_mask = kClassicBallHeightGround | kClassicBallHeightLow;
    twin_shot.required_actor_id = std::uint8_t{10};
    twin_shot.required_partner_actor_ids = {11u};
    twin_shot.cutscene_id = "scenes/twin_shot";
    twin_shot.sfx_id = "sfx/twin_shot";

    ClassicSpecialMoveMod golden_trio{};
    golden_trio.move_id = 25u;
    golden_trio.category = ClassicMoveCategory::one_two;
    golden_trio.move_name = {"Golden Trio", "الثلاثي الذهبي", "ゴールデントリオ"};
    golden_trio.stamina_cost = 180u;
    golden_trio.base_power = 220u;
    golden_trio.blow_away_cap = 0u;
    golden_trio.ball_height_mask = kClassicBallHeightGround;
    golden_trio.required_actor_id = std::uint8_t{10};
    golden_trio.required_partner_actor_ids = {11u, 4u};

    ClassicSpecialMoveMod overhead{};
    overhead.move_id = 30u;
    overhead.category = ClassicMoveCategory::shot;
    overhead.move_name = {"Overhead Kick", "الضربة المقصية", "オーバーヘッド"};
    overhead.stamina_cost = 220u;
    overhead.base_power = 275u;
    overhead.blow_away_cap = 1u;
    overhead.ball_height_mask = kClassicBallHeightHigh;
    overhead.required_actor_id = std::uint8_t{10};

    ClassicSpecialMoveMod low_volley{};
    low_volley.move_id = 31u;
    low_volley.category = ClassicMoveCategory::shot;
    low_volley.move_name = {"Diving Volley", "تسديدة هوائية منخفضة", "ダイビングボレー"};
    low_volley.stamina_cost = 160u;
    low_volley.base_power = 215u;
    low_volley.blow_away_cap = 1u;
    low_volley.ball_height_mask = kClassicBallHeightLow;
    low_volley.required_actor_id = std::nullopt; // Any player!

    ClassicSpecialMoveMod sggk_catch{};
    sggk_catch.move_id = 40u;
    sggk_catch.category = ClassicMoveCategory::keeper_catch;
    sggk_catch.move_name = {"SGGK Catch", "التصدي الخارق", "SGGKキャッチ"};
    sggk_catch.stamina_cost = 150u;
    sggk_catch.base_power = 300u;
    sggk_catch.blow_away_cap = 0u;
    sggk_catch.ball_height_mask = kClassicBallHeightAny;
    sggk_catch.required_actor_id = std::uint8_t{33};

    m.special_moves = {drive_shot, twin_shot, golden_trio, overhead, low_volley, sggk_catch};

    ClassicTeamMod japan{};
    japan.team_id = 0u;
    japan.team_name = {"All Japan", "المنتخب الياباني", "全日本"};
    japan.formation_id = 1u;
    japan.ai_strategy_id = 2u;
    japan.starting_actor_ids = {33u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 11u, 10u, 9u};
    japan.bench_actor_ids = {32u, 12u, 15u};
    japan.primary_rgb = {255u, 255u, 255u};
    japan.secondary_rgb = {24u, 72u, 196u};
    m.teams = {japan};

    ClassicStageOverride final_stage{};
    final_stage.stage_index = 33u;
    final_stage.opponent_team_id = 63u;
    final_stage.half_length_ticks = 210u;
    final_stage.tie_policy = ClassicModTiePolicy::extra_time_and_penalties;
    final_stage.bgm_track_id = "bgm_final";
    m.stage_overrides = {final_stage};

    m.assets.sprite_sheets = {
        {"portrait_genzo", "sprites/portraits/genzo.png"},
        {"portrait_misaki", "sprites/portraits/misaki.png"},
        {"portrait_misugi", "sprites/portraits/misugi.png"},
        {"portrait_tsubasa", "sprites/portraits/tsubasa.png"}
    };
    m.assets.audio_tracks = {
        {"bgm_final", "audio/bgm/world_final.ogg"},
        {"sfx/drive_shot", "audio/sfx/drive_shot.wav"},
        {"sfx/twin_shot", "audio/sfx/twin_shot.wav"}
    };
    m.assets.scene_files = {
        {"scenes/drive_shot", "scenes/moves/drive_shot.json"},
        {"scenes/twin_shot", "scenes/moves/twin_shot.json"}
    };

    return m;
}

// 1
void test_valid_manifest_passes() {
    const auto m = make_sample_manifest();
    m.validate();
    assert(m.collect_validation_errors().empty());
}

// 2
void test_metadata_validation_rejects_bad_ids_and_versions() {
    {
        auto m = make_sample_manifest();
        m.schema_version = 2u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.mod_id.clear();
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.mod_id = "bad/mod";
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.mod_id = "a..b";
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.version = "1.0 0";
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.title = {"", "", ""};
        expect_throws_invalid([&] { m.validate(); });
    }
}

// 3
void test_metadata_rejects_invalid_utf8_and_nul() {
    {
        auto m = make_sample_manifest();
        m.title.ar = std::string("\xFF\xFE", 2u);
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.author = std::string("bad\0author", 10u);
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.description.ja = "\xED\xA0\x80"; // UTF-16 surrogate encoded in UTF-8
        expect_throws_invalid([&] { m.validate(); });
    }
}

// 4
void test_player_bounds_and_duplicate_actor_id() {
    {
        auto m = make_sample_manifest();
        m.players[0].actor_id = 0u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[1].actor_id = m.players[0].actor_id;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[0].base_guts = 0u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[0].base_guts = 10000u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[0].guts_per_level = 501u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[0].shot = 256u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[0].shot_per_level = 65u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[0].growth_step_levels = 0u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.players[0].portrait_sprite_key = "../outside";
        expect_throws_invalid([&] { m.validate(); });
    }
}

// 5
void test_player_level_scaling_and_clamping() {
    const auto m = make_sample_manifest();

    // Level 0 returns base values exactly.
    const auto lvl0 = m.evaluate_player_stats_at_level(10u, 0u);
    assert(lvl0.actor_id == 10u);
    assert(lvl0.level == 0u);
    assert(lvl0.player_type_flags == kClassicPlayerFlagCaptain);
    assert(lvl0.guts == 320u);
    assert(lvl0.dribble == 30u);
    assert(lvl0.pass == 28u);
    assert(lvl0.shot == 32u);
    assert(lvl0.speed == 29u);

    // Level 15 linear scaling: guts = 320 + 15*18 = 590, shot = 32 + 15*3 = 77.
    const auto lvl15 = m.evaluate_player_stats_at_level(10u, 15u);
    assert(lvl15.guts == 590u);
    assert(lvl15.dribble == 60u);
    assert(lvl15.pass == 58u);
    assert(lvl15.shot == 77u);
    assert(lvl15.speed == 44u);

    // Sub-integer growth_step_levels = 2 for Misaki (pass=31, pass_per_level=3):
    // At level 5: 31 + (5*3)/2 = 31 + 7 = 38.
    const auto misaki5 = m.evaluate_player_stats_at_level(11u, 5u);
    assert(misaki5.guts == 290u + 5u * 15u);
    assert(misaki5.pass == 38u);

    // Clamping at level 127: shot = 32 + 127*3 = 413 -> clamped to 255.
    const auto lvl127 = m.evaluate_player_stats_at_level(10u, 127u);
    assert(lvl127.guts == 320u + 127u * 18u);
    assert(lvl127.shot == 255u);

    // GK stats scale cleanly too.
    const auto gk20 = m.evaluate_player_stats_at_level(33u, 20u);
    assert(gk20.punch == 40u);
    assert(gk20.catch_stat == 45u + 20u * 2u);
    assert(gk20.reaction == 42u);

    // Out of bounds / missing actor checks.
    expect_throws_invalid([&] { (void)m.evaluate_player_stats_at_level(0u, 1u); });
    expect_throws_invalid([&] { (void)m.evaluate_player_stats_at_level(99u, 1u); });
    expect_throws_invalid([&] { (void)m.evaluate_player_stats_at_level(10u, 128u); });
    assert(!m.try_evaluate_player_stats_at_level(10u, 128u).has_value());
    assert(!m.try_evaluate_player_stats_at_level(99u, 5u).has_value());
}

// 6
void test_fragile_stamina_flag_32_surcharge() {
    auto m = make_sample_manifest();
    ClassicSpecialMoveMod misugi_dribble{};
    misugi_dribble.move_id = 50u;
    misugi_dribble.category = ClassicMoveCategory::dribble;
    misugi_dribble.move_name = {"Elegant Dribble", "مراوغة أنيقة", "華麗なドリブル"};
    misugi_dribble.stamina_cost = 120u;
    misugi_dribble.base_power = 180u;
    misugi_dribble.ball_height_mask = kClassicBallHeightGround;
    misugi_dribble.required_actor_id = std::uint8_t{32};
    m.special_moves.push_back(misugi_dribble);

    // Misugi has flag 32 -> +50% on non-exempt moves (120 -> 180).
    assert(m.effective_move_stamina_cost(50u, 32u, true) == 180u);
    // Home special shot with move_id >= 3 is exempt (still 160).
    assert(m.effective_move_stamina_cost(31u, 32u, true) == 160u);
    // Away side shot is not exempt (160 -> 240).
    assert(m.effective_move_stamina_cost(31u, 32u, false) == 240u);
    // Normal player pays exact cost.
    assert(m.effective_move_stamina_cost(31u, 10u, false) == 160u);
}

// 7
void test_special_move_validation_rules() {
    {
        auto m = make_sample_manifest();
        m.special_moves[0].move_id = 0u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[1].move_id = m.special_moves[0].move_id;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[0].ball_height_mask = 0u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[0].ball_height_mask = 8u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[0].blow_away_cap = 12u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[0].required_actor_id = std::uint8_t{0};
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[1].required_partner_actor_ids = {10u}; // Cannot partner with self (required_actor_id == 10)
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[1].required_partner_actor_ids = {11u, 11u}; // Duplicate partner
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.special_moves[1].required_partner_actor_ids = {0u};
        expect_throws_invalid([&] { m.validate(); });
    }
}

// 8
void test_twin_shot_partner_requirement() {
    const auto m = make_sample_manifest();
    // Actor 10 on ground (height 0) with high stamina, Misaki (11) NOT on pitch -> Drive Shot + low_volley? No, low_volley is low only!
    const auto without_misaki = m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 0u, {2u, 3u, 4u}, 500u);
    assert(without_misaki.size() == 1u);
    assert(without_misaki[0].move_id == 3u); // Only Drive Shot

    // Even if caller passes actor 10 inside active_teammates_on_pitch, Twin Shot requires partner 11.
    const auto self_only = m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 0u, {10u, 9u}, 500u);
    assert(self_only.size() == 1u);

    // With partner 11 present, both Drive Shot (3) and Twin Shot (12) are eligible!
    const auto with_misaki = m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 0u, {2u, 11u, 9u}, 500u);
    assert(with_misaki.size() == 2u);
    assert(with_misaki[0].move_id == 3u);
    assert(with_misaki[1].move_id == 12u);
}

// 9
void test_golden_trio_multi_partner_requirement() {
    const auto m = make_sample_manifest();
    // Golden Trio (move 25, one_two) requires BOTH 11 and 4 on pitch.
    assert(m.find_eligible_special_moves(10u, ClassicMoveCategory::one_two, 0u, {11u}, 500u).empty());
    assert(m.find_eligible_special_moves(10u, ClassicMoveCategory::one_two, 0u, {4u}, 500u).empty());
    const auto both_present = m.find_eligible_special_moves(10u, ClassicMoveCategory::one_two, 0u, {4u, 8u, 11u}, 500u);
    assert(both_present.size() == 1u);
    assert(both_present[0].move_id == 25u);
}

// 10
void test_skylab_hurricane_high_aerial_and_partner() {
    auto m = make_sample_manifest();
    ClassicSpecialMoveMod skylab{};
    skylab.move_id = 60u;
    skylab.category = ClassicMoveCategory::shot;
    skylab.move_name = {"Skylab Hurricane", "إعصار سكاي لاب", "スカイラブハリケーン"};
    skylab.stamina_cost = 250u;
    skylab.base_power = 340u;
    skylab.blow_away_cap = 2u;
    skylab.ball_height_mask = kClassicBallHeightHigh; // High ball only!
    skylab.required_actor_id = std::uint8_t{41};                  // Masao
    skylab.required_partner_actor_ids = {42u};       // Kazuo
    m.special_moves.push_back(skylab);

    // Ground or low ball -> ineligible even with twin present.
    assert(m.find_eligible_special_moves(41u, ClassicMoveCategory::shot, 0u, {42u}, 500u).empty());
    const auto low_res = m.find_eligible_special_moves(41u, ClassicMoveCategory::shot, 1u, {42u}, 500u);
    assert(low_res.size() == 1u && low_res[0].move_id == 31u); // Universal low volley only

    // High ball without twin -> ineligible.
    assert(m.find_eligible_special_moves(41u, ClassicMoveCategory::shot, 2u, {10u, 11u}, 500u).empty());

    // High ball + twin present + enough stamina -> Skylab eligible!
    const auto high_res = m.find_eligible_special_moves(41u, ClassicMoveCategory::shot, 2u, {42u}, 250u);
    assert(high_res.size() == 1u);
    assert(high_res[0].move_id == 60u);
}

// 11
void test_low_and_high_aerial_volley_eligibility() {
    const auto m = make_sample_manifest();
    // Actor 10 with partner 11 and full stamina:
    // ground (0): Drive Shot (3) + Twin Shot (12)
    const auto ground = m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 0u, {11u}, 500u);
    assert(ground.size() == 2u);
    assert(ground[0].move_id == 3u && ground[1].move_id == 12u);

    // low (1): Twin Shot (12, ground|low) + Diving Volley (31, low, wildcard actor)
    const auto low = m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 1u, {11u}, 500u);
    assert(low.size() == 2u);
    assert(low[0].move_id == 12u && low[1].move_id == 31u);

    // high (2): Overhead Kick (30, high)
    const auto high = m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 2u, {11u}, 500u);
    assert(high.size() == 1u);
    assert(high[0].move_id == 30u);

    // Invalid ball_height > 2 or actor_id == 0 throws.
    expect_throws_invalid([&] { (void)m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 3u, {}, 500u); });
    expect_throws_invalid([&] { (void)m.find_eligible_special_moves(0u, ClassicMoveCategory::shot, 0u, {}, 500u); });
}

// 12
void test_special_move_stamina_gating_boundary() {
    const auto m = make_sample_manifest();
    // Drive Shot costs 200. At stamina 199 -> empty; at stamina 200 -> eligible.
    assert(m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 0u, {}, 199u).empty());
    const auto exact = m.find_eligible_special_moves(10u, ClassicMoveCategory::shot, 0u, {}, 200u);
    assert(exact.size() == 1u && exact[0].move_id == 3u);
}

// 13
void test_all_nine_move_categories_round_trip() {
    auto m = make_sample_manifest();
    m.special_moves.clear();
    const std::array<ClassicMoveCategory, 9> cats{{
        ClassicMoveCategory::shot,
        ClassicMoveCategory::pass,
        ClassicMoveCategory::dribble,
        ClassicMoveCategory::one_two,
        ClassicMoveCategory::tackle,
        ClassicMoveCategory::block,
        ClassicMoveCategory::intercept,
        ClassicMoveCategory::keeper_punch,
        ClassicMoveCategory::keeper_catch
    }};
    for (std::size_t i = 0; i < cats.size(); ++i) {
        ClassicSpecialMoveMod mv{};
        mv.move_id = static_cast<std::uint16_t>(100u + i);
        mv.category = cats[i];
        mv.move_name = {"Move " + std::to_string(i), "حركة", "技"};
        mv.stamina_cost = 50u;
        mv.base_power = 120u;
        mv.ball_height_mask = kClassicBallHeightAny;
        m.special_moves.push_back(mv);
    }
    const auto reparsed = parse_classic_mod_pack_json(m.to_json());
    assert(reparsed == m);
    for (std::size_t i = 0; i < cats.size(); ++i) {
        const auto res = reparsed.find_eligible_special_moves(9u, cats[i], 1u, {}, 100u);
        assert(res.size() == 1u && res[0].move_id == static_cast<std::uint16_t>(100u + i));
    }
}

// 14
void test_team_lineup_uniqueness_and_bounds() {
    {
        auto m = make_sample_manifest();
        m.teams[0].team_id = 64u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        auto dup_team = m.teams[0];
        m.teams.push_back(dup_team);
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.teams[0].starting_actor_ids[0] = 0u; // GK zero invalid
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.teams[0].starting_actor_ids[10] = m.teams[0].starting_actor_ids[0]; // GK duplicated on field
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.teams[0].starting_actor_ids[5] = m.teams[0].starting_actor_ids[2]; // Two outfield duplicates
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.teams[0].bench_actor_ids.push_back(10u); // Bench overlaps starter 10
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.teams[0].bench_actor_ids = {32u, 32u}; // Duplicate on bench
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.teams[0].formation_id = 16u;
        expect_throws_invalid([&] { m.validate(); });
    }
}

// 15
void test_stage_override_bounds_and_duplicates() {
    {
        auto m = make_sample_manifest();
        m.stage_overrides[0].stage_index = 34u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        auto dup = m.stage_overrides[0];
        m.stage_overrides.push_back(dup);
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.stage_overrides[0].opponent_team_id = 64u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.stage_overrides[0].half_length_ticks = 0u;
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.stage_overrides[0].bgm_track_id = "../bad_bgm";
        expect_throws_invalid([&] { m.validate(); });
    }
}

// 16
void test_path_traversal_security_lexical_rejections() {
    const std::vector<std::string_view> bad_paths{
        "",
        "../secret.png",
        "sprites/../secret.png",
        "sprites/..",
        "./sprites/hero.png",
        "sprites/./hero.png",
        "/etc/passwd.png",
        "\\Windows\\System32\\a.png",
        "\\\\server\\share\\a.png",
        "C:\\sprites\\hero.png",
        "C:/sprites/hero.png",
        "C:hero.png",
        "sprites/hero.png:ads",
        "~/sprites/hero.png",
        "sprites//hero.png",
        "sprites\\hero.png",
        "sprites/hero.png/",
        " sprites/hero.png",
        "sprites/hero.png ",
        std::string_view("sprites/\0hero.png", 17u)
    };
    for (const auto bad : bad_paths) {
        assert(!is_safe_classic_mod_relative_path(bad));
        auto m = make_sample_manifest();
        m.assets.sprite_sheets["evil"] = std::string(bad);
        expect_throws_invalid([&] { m.validate(); });
    }

    assert(is_safe_classic_mod_relative_path("sprites/teams/japan_home.png"));
    assert(is_safe_classic_mod_relative_path("audio/bgm/track_01.ogg"));
}

// 17
void test_asset_extension_enforcement() {
    {
        auto m = make_sample_manifest();
        m.assets.sprite_sheets["bad"] = "sprites/hero.jpg";
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.assets.audio_tracks["bad"] = "audio/bgm/theme.mp3";
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.assets.scene_files["bad"] = "scenes/intro.txt";
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.assets.sprite_sheets["no_name"] = ".png";
        expect_throws_invalid([&] { m.validate(); });
    }
    {
        auto m = make_sample_manifest();
        m.assets.audio_tracks["upper"] = "audio/SFX.WAV";
        m.validate();
    }
}

// 18
void test_filesystem_asset_resolution_and_traversal_defense() {
    const std::filesystem::path temp_base =
        std::filesystem::temp_directory_path() / "captain_agy_mod_roster_fs_tests";
    const std::filesystem::path mod_root = temp_base / "mod_pack";
    const std::filesystem::path outside_dir = temp_base / "outside_secret";
    std::error_code ec;
    std::filesystem::remove_all(temp_base, ec);

    std::filesystem::create_directories(mod_root / "sprites" / "portraits", ec);
    std::filesystem::create_directories(mod_root / "audio" / "bgm", ec);
    std::filesystem::create_directories(mod_root / "audio" / "sfx", ec);
    std::filesystem::create_directories(mod_root / "scenes" / "moves", ec);
    std::filesystem::create_directories(outside_dir, ec);
    assert(!ec);

    const auto touch_file = [](const std::filesystem::path& p) {
        std::ofstream f(p, std::ios::binary);
        f << "dummy";
        assert(f.good());
    };

    const auto m = make_sample_manifest();
    for (const auto& [k, rel] : m.assets.sprite_sheets) {
        (void)k;
        touch_file(mod_root / std::filesystem::u8path(rel));
    }
    for (const auto& [k, rel] : m.assets.audio_tracks) {
        (void)k;
        touch_file(mod_root / std::filesystem::u8path(rel));
    }
    for (const auto& [k, rel] : m.assets.scene_files) {
        (void)k;
        touch_file(mod_root / std::filesystem::u8path(rel));
    }
    touch_file(outside_dir / "leak.png");

    validate_classic_mod_assets_on_disk(m, mod_root, true);

    // Reject directory posing as regular file.
    std::filesystem::create_directories(mod_root / "sprites" / "as_dir.png", ec);
    expect_throws_invalid([&] {
        (void)resolve_safe_classic_mod_asset_path(mod_root, "sprites/as_dir.png", true);
    });

    // Reject missing regular file when required.
    expect_throws_invalid([&] {
        (void)resolve_safe_classic_mod_asset_path(mod_root, "sprites/missing.png", true);
    });

    // Reject symlink traversal if host OS allows creating symlinks; otherwise test NTFS junction on Windows.
    const std::filesystem::path link_dir = mod_root / "sprites" / "linked_out";
    std::filesystem::create_directory_symlink(outside_dir, link_dir, ec);
    if (!ec) {
        expect_throws_invalid([&] {
            (void)resolve_safe_classic_mod_asset_path(mod_root, "sprites/linked_out/leak.png", true);
        });
        expect_throws_invalid([&] {
            (void)resolve_safe_classic_mod_asset_path(mod_root, "sprites/linked_out/leak.png", false);
        });
    } else {
        // Windows fallback without symlink privilege: NTFS directory junction via mklink /J.
        const std::string cmd =
            "cmd /c mklink /J \"" + link_dir.string() + "\" \"" + outside_dir.string() + "\" >nul 2>nul";
        if (std::system(cmd.c_str()) == 0) {
            expect_throws_invalid([&] {
                (void)resolve_safe_classic_mod_asset_path(mod_root, "sprites/linked_out/leak.png", true);
            });
            expect_throws_invalid([&] {
                (void)resolve_safe_classic_mod_asset_path(mod_root, "sprites/linked_out/leak.png", false);
            });
        }
    }

    std::filesystem::remove_all(temp_base, ec);
}

// 19
void test_arabic_japanese_english_utf8_json_round_trip() {
    const auto original = make_sample_manifest();
    const std::string pretty_json = original.to_json(2);
    const std::string compact_json = original.to_json(0);

    assert(pretty_json.find("تعديل الجيل الذهبي") != std::string::npos);
    assert(pretty_json.find("الضربة اللولبية") != std::string::npos);
    assert(pretty_json.find("黄金世代モッド") != std::string::npos);

    const auto parsed_pretty = parse_classic_mod_pack_json(pretty_json);
    const auto parsed_compact = parse_classic_mod_pack_json(compact_json);

    assert(parsed_pretty == original);
    assert(parsed_compact == original);
    assert(parsed_pretty.content_hash_crc32() == original.content_hash_crc32());
    assert(parsed_compact.content_hash_crc32() == original.content_hash_crc32());
}

// 20
void test_json_unicode_escapes_and_surrogate_pairs() {
    const std::string json = R"({
        "mod_id": "unicode-escape-test",
        "version": "1.0",
        "title": {
            "en": "Escape Test \u26BD",
            "ar": "\u0645\u0627\u062C\u062F",
            "ja": "\u5927\u7A7A\u7FFC"
        },
        "description": {
            "en": "Surrogate \uD83C\uDFC6 trophy",
            "ar": "كأس",
            "ja": "優勝"
        },
        "target_mode": "rebirth_mod"
    })";
    const auto parsed = parse_classic_mod_pack_json(json);
    assert(parsed.target_mode == ClassicModTargetMode::rebirth_mod);
    assert(parsed.title.ar == "ماجد");
    assert(parsed.title.ja == "大空翼");
    assert(parsed.title.en == "Escape Test ⚽");
    assert(parsed.description.en == "Surrogate 🏆 trophy");

    // Round-trip preserves decoded UTF-8 cleanly.
    const auto round_tripped = parse_classic_mod_pack_json(parsed.to_json(2));
    assert(round_tripped == parsed);
}

// 21
void test_json_utf8_bom_and_alternative_rgb_and_height_formats() {
    const std::string json =
        "\xEF\xBB\xBF"
        R"({
            "mod_id": "alt-formats",
            "version": "2.0.1",
            "title": { "ar": "نسخة بديلة" },
            "target_mode": "classic_override",
            "special_moves": [
                {
                    "move_id": 7,
                    "category": "shot",
                    "move_name": { "en": "Volley" },
                    "stamina_cost": 90,
                    "base_power": 180,
                    "ball_height_mask": "low|high"
                }
            ],
            "teams": [
                {
                    "team_id": 5,
                    "team_name": { "en": "Blue Falcons" },
                    "starting_actor_ids": [1,2,3,4,5,6,7,8,9,10,11],
                    "primary_rgb": "#1E90FF",
                    "secondary_rgb": [255, 215, 0]
                }
            ]
        })";

    const auto m = parse_classic_mod_pack_json(json);
    assert(m.special_moves[0].ball_height_mask == (kClassicBallHeightLow | kClassicBallHeightHigh));
    assert(m.teams[0].primary_rgb == (ClassicModRgbColor{0x1Eu, 0x90u, 0xFFu}));
    assert(m.teams[0].secondary_rgb == (ClassicModRgbColor{255u, 215u, 0u}));
    assert(m.title.pick("ar") == "نسخة بديلة");
    assert(m.title.pick("en") == "نسخة بديلة"); // Fallback when en empty
}

// 22
void test_malformed_json_line_col_reporting() {
    {
        const std::string bad = "{\n  \"mod_id\": \"ok\",\n  \"version\": 123\n}";
        const auto err = expect_parse_error([&] { (void)parse_classic_mod_pack_json(bad); });
        assert(err.line() == 3u);
        assert(err.column() == 14u);
    }
    {
        // Trailing comma on line 3.
        const std::string bad = "{\n  \"mod_id\": \"ok\",\n}";
        const auto err = expect_parse_error([&] { (void)parse_classic_mod_pack_json(bad); });
        assert(err.line() == 3u);
        assert(err.column() == 1u);
    }
    {
        // Duplicate object key on line 3.
        const std::string bad = "{\n  \"mod_id\": \"a\",\n  \"mod_id\": \"b\"\n}";
        const auto err = expect_parse_error([&] { (void)parse_classic_mod_pack_json(bad); });
        assert(err.line() == 3u);
        assert(err.column() == 3u);
    }
    {
        // Unknown key on line 2.
        const std::string bad = "{\n  \"unknown_field\": 1\n}";
        const auto err = expect_parse_error([&] { (void)parse_classic_mod_pack_json(bad); });
        assert(err.line() == 2u);
        assert(err.column() == 20u);
    }
}

// 23
void test_malformed_json_edge_cases() {
    const std::vector<std::string> invalid_inputs{
        "",
        "   \n  ",
        "[]",
        "{\"mod_id\":\"a\",\"version\":\"1\",\"title\":{\"en\":\"x\"},\"target_mode\":\"classic_override\"} extra",
        "{\"mod_id\":\"a\", version:\"1\"}",
        "{'mod_id':'a'}",
        "{\"mod_id\":\"line\nbreak\"}",
        "{\"mod_id\":\"bad\\xescape\"}",
        "{\"mod_id\":\"\\uD800\"}",         // Lone high surrogate
        "{\"mod_id\":\"\\uDC00\"}",         // Lone low surrogate
        "{\"mod_id\":\"\\uD800\\u0041\"}",  // High surrogate + non-low surrogate
        "{\"mod_id\":\"\xFF\"}",            // Invalid UTF-8
        "{\"schema_version\":01}",          // Leading zero
        "{\"schema_version\":1.5}",         // Float for integer
        "{\"schema_version\":-1}",          // Negative for unsigned
        "{\"mod_id\":\"a\",\"version\":\"1\",\"title\":{\"en\":\"x\"},\"target_mode\":\"unknown_mode\"}"
    };
    for (const auto& bad : invalid_inputs) {
        (void)expect_parse_error([&] { (void)parse_classic_mod_pack_json(bad); });
    }

    // Deep nesting guard (must reject safely without stack overflow).
    std::string deep(100u, '[');
    deep.append(100u, ']');
    (void)expect_parse_error([&] { (void)parse_classic_mod_pack_json(deep); });
}

// 24
void test_atomic_error_preserves_existing_manifest() {
    const ClassicModPackManifest original = make_sample_manifest();
    ClassicModPackManifest target = original;
    ClassicModJsonError err{};

    // Case A: syntax error leaves target byte-for-byte identical.
    const bool ok_syntax = try_parse_classic_mod_pack_json("{ \"mod_id\": [ }", target, err);
    assert(!ok_syntax);
    assert(err.line == 1u);
    assert(!err.message.empty());
    assert(target == original);

    // Case B: semantic validation failure (path traversal) after valid JSON syntax leaves target untouched.
    const std::string traversal_json = R"({
        "mod_id": "new-mod",
        "version": "9.9.9",
        "title": { "en": "Evil Mod" },
        "target_mode": "classic_override",
        "assets": { "sprite_sheets": { "bad": "../secret.png" } }
    })";
    const bool ok_semantic = try_parse_classic_mod_pack_json(traversal_json, target, err);
    assert(!ok_semantic);
    assert(!err.message.empty());
    assert(target == original);
}

// 25
void test_crc32_determinism_and_mutation_sensitivity() {
    const auto base = make_sample_manifest();
    const std::uint32_t base_crc = base.content_hash_crc32();
    assert(base_crc != 0u);
    assert(base.content_hash_crc32() == base_crc);

    {
        auto m = base;
        m.players[0].display_name.ar = "ماجد المطور";
        assert(m.content_hash_crc32() != base_crc);
    }
    {
        auto m = base;
        m.players[0].shot_per_level += 1u;
        assert(m.content_hash_crc32() != base_crc);
    }
    {
        auto m = base;
        m.special_moves[1].blow_away_cap += 1u;
        assert(m.content_hash_crc32() != base_crc);
    }
    {
        auto m = base;
        m.teams[0].primary_rgb.r = 254u;
        assert(m.content_hash_crc32() != base_crc);
    }
    {
        auto m = base;
        m.stage_overrides[0].tie_policy = ClassicModTiePolicy::allow_draw;
        assert(m.content_hash_crc32() != base_crc);
    }
    {
        auto m = base;
        m.assets.audio_tracks["bgm_final"] = "audio/bgm/other.wav";
        assert(m.content_hash_crc32() != base_crc);
    }
}

// 26
void test_layered_over_classic_and_rebirth_merging() {
    const auto base = make_sample_manifest();

    ClassicModPackManifest patch{};
    patch.mod_id = "rebirth-super-league";
    patch.version = "2.0.0";
    patch.title = {"Rebirth Super League", "دوري النهضة", "リバースリーグ"};
    patch.target_mode = ClassicModTargetMode::rebirth_mod;

    // Override Tsubasa (actor 10) + add brand new custom actor 99.
    ClassicPlayerMod tsubasa_v2 = base.players[0];
    tsubasa_v2.base_guts = 450u;
    tsubasa_v2.shot = 45u;

    ClassicPlayerMod custom_ace{};
    custom_ace.actor_id = 99u;
    custom_ace.display_name = {"Tariq", "طارق", "タリク"};
    custom_ace.base_guts = 360u;
    custom_ace.guts_per_level = 16u;
    custom_ace.shot = 38u;
    custom_ace.speed = 36u;

    patch.players = {tsubasa_v2, custom_ace};

    // Override stage 33 clock and add stage 12.
    ClassicStageOverride stage33{};
    stage33.stage_index = 33u;
    stage33.opponent_team_id = 63u;
    stage33.half_length_ticks = 240u;
    stage33.tie_policy = ClassicModTiePolicy::penalties_immediately;

    ClassicStageOverride stage12{};
    stage12.stage_index = 12u;
    stage12.opponent_team_id = 14u;
    stage12.half_length_ticks = 210u;

    patch.stage_overrides = {stage33, stage12};
    patch.assets.sprite_sheets["portrait_tariq"] = "sprites/portraits/tariq.png";

    const auto merged = patch.layered_over(base);
    assert(merged.target_mode == ClassicModTargetMode::rebirth_mod);
    assert(merged.players.size() == 5u);
    assert(merged.find_player(10u)->base_guts == 450u);
    assert(merged.find_player(11u)->base_guts == 290u); // Unchanged base entry kept
    assert(merged.find_player(99u)->display_name.ar == "طارق");
    assert(merged.stage_overrides.size() == 2u);
    assert(merged.find_stage_override(33u)->half_length_ticks == 240u);
    assert(merged.find_stage_override(12u)->opponent_team_id == 14u);
    assert(merged.assets.sprite_sheets.at("portrait_tsubasa") == "sprites/portraits/tsubasa.png");
    assert(merged.assets.sprite_sheets.at("portrait_tariq") == "sprites/portraits/tariq.png");
}

// 27
void test_trilingual_pick_and_lookup_helpers() {
    const auto m = make_sample_manifest();
    assert(m.title.pick("en") == "Golden Generation Mod");
    assert(m.title.pick("AR") == "تعديل الجيل الذهبي");
    assert(m.title.pick("jp") == "黄金世代モッド");
    assert(m.title.pick("japanese") == "黄金世代モッド");
    assert(m.find_player(0u) == nullptr);
    assert(m.find_special_move(0u) == nullptr);
    assert(m.find_team(60u) == nullptr);
    assert(m.find_stage_override(0u) == nullptr);
}

// 28
void test_json_rejects_wrong_team_lineup_length_and_out_of_range_rgb() {
    {
        const std::string bad_lineup = R"({
            "mod_id": "short-team",
            "version": "1.0",
            "title": { "en": "Short" },
            "target_mode": "classic_override",
            "teams": [
                {
                    "team_id": 1,
                    "team_name": { "en": "Ten" },
                    "starting_actor_ids": [1,2,3,4,5,6,7,8,9,10]
                }
            ]
        })";
        const auto err = expect_parse_error([&] { (void)parse_classic_mod_pack_json(bad_lineup); });
        assert(err.line() == 10u);
    }
    {
        const std::string bad_rgb = R"({
            "mod_id": "bad-rgb",
            "version": "1.0",
            "title": { "en": "RGB" },
            "target_mode": "classic_override",
            "teams": [
                {
                    "team_id": 1,
                    "team_name": { "en": "Team" },
                    "starting_actor_ids": [1,2,3,4,5,6,7,8,9,10,11],
                    "primary_rgb": [256, 0, 0]
                }
            ]
        })";
        const auto err = expect_parse_error([&] { (void)parse_classic_mod_pack_json(bad_rgb); });
        assert(err.line() == 11u);
    }
}

// 29
void test_json_rejects_duplicate_team_and_move_ids_atomically() {
    const std::string dup_moves = R"({
        "mod_id": "dup-moves",
        "version": "1.0",
        "title": { "en": "Dup" },
        "target_mode": "classic_override",
        "special_moves": [
            {
                "move_id": 5,
                "category": "shot",
                "move_name": { "en": "Shot A" },
                "stamina_cost": 100,
                "base_power": 150,
                "ball_height_mask": ["ground"]
            },
            {
                "move_id": 5,
                "category": "pass",
                "move_name": { "en": "Pass B" },
                "stamina_cost": 80,
                "base_power": 130,
                "ball_height_mask": ["ground"]
            }
        ]
    })";
    (void)expect_parse_error([&] { (void)parse_classic_mod_pack_json(dup_moves); });
}

// 30
void test_json_rejects_missing_required_fields() {
    const std::vector<std::string> missing_cases{
        R"({"version":"1","title":{"en":"x"},"target_mode":"classic_override"})",
        R"({"mod_id":"a","title":{"en":"x"},"target_mode":"classic_override"})",
        R"({"mod_id":"a","version":"1","target_mode":"classic_override"})",
        R"({"mod_id":"a","version":"1","title":{"en":"x"}})",
        R"({"mod_id":"a","version":"1","title":{"en":"x"},"target_mode":"classic_override","players":[{"actor_id":1,"display_name":{"en":"p"}}]})"
    };
    for (const auto& json : missing_cases) {
        (void)expect_parse_error([&] { (void)parse_classic_mod_pack_json(json); });
    }
}

} // namespace

int main() {
    test_valid_manifest_passes();
    test_metadata_validation_rejects_bad_ids_and_versions();
    test_metadata_rejects_invalid_utf8_and_nul();
    test_player_bounds_and_duplicate_actor_id();
    test_player_level_scaling_and_clamping();
    test_fragile_stamina_flag_32_surcharge();
    test_special_move_validation_rules();
    test_twin_shot_partner_requirement();
    test_golden_trio_multi_partner_requirement();
    test_skylab_hurricane_high_aerial_and_partner();
    test_low_and_high_aerial_volley_eligibility();
    test_special_move_stamina_gating_boundary();
    test_all_nine_move_categories_round_trip();
    test_team_lineup_uniqueness_and_bounds();
    test_stage_override_bounds_and_duplicates();
    test_path_traversal_security_lexical_rejections();
    test_asset_extension_enforcement();
    test_filesystem_asset_resolution_and_traversal_defense();
    test_arabic_japanese_english_utf8_json_round_trip();
    test_json_unicode_escapes_and_surrogate_pairs();
    test_json_utf8_bom_and_alternative_rgb_and_height_formats();
    test_malformed_json_line_col_reporting();
    test_malformed_json_edge_cases();
    test_atomic_error_preserves_existing_manifest();
    test_crc32_determinism_and_mutation_sensitivity();
    test_layered_over_classic_and_rebirth_merging();
    test_trilingual_pick_and_lookup_helpers();
    test_json_rejects_wrong_team_lineup_length_and_out_of_range_rgb();
    test_json_rejects_duplicate_team_and_move_ids_atomically();
    test_json_rejects_missing_required_fields();

    std::cout << "PASS classic_agy_mod_roster_tests (30/30 tests)\n";
    return 0;
}
