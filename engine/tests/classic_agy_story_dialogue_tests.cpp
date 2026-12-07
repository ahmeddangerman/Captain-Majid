#include "captain/classic_agy_story_dialogue.hpp"
#include "../src/classic_host_story.hpp"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_assertions = 0;
int g_failures = 0;

void fail_at(const char* expr, int line, const std::string& detail = {}) {
    ++g_failures;
    std::cerr << "FAIL [line " << line << "]: " << expr;
    if (!detail.empty()) {
        std::cerr << " (" << detail << ")";
    }
    std::cerr << '\n';
}

#define CHECK(expr)                                                     \
    do {                                                                \
        ++g_assertions;                                                 \
        if (!(expr)) {                                                  \
            fail_at(#expr, __LINE__);                                   \
        }                                                               \
    } while (false)

#define CHECK_THROWS(expr)                                              \
    do {                                                                \
        ++g_assertions;                                                 \
        bool threw = false;                                             \
        try {                                                           \
            (void)(expr);                                               \
        } catch (const std::invalid_argument&) {                        \
            threw = true;                                               \
        } catch (const std::exception& ex) {                            \
            fail_at(#expr, __LINE__, std::string("wrong exception: ") + ex.what()); \
            threw = true;                                               \
        }                                                               \
        if (!threw) {                                                   \
            fail_at(#expr, __LINE__, "expected std::invalid_argument"); \
        }                                                               \
    } while (false)

captain::ClassicStoryScript make_sample_script() {
    captain::ClassicStoryScript script{};
    script.format_version = 1;
    script.script_id = "demo_story_01";
    script.entry_scene_id = "intro";

    captain::ClassicStoryScene intro{};
    intro.scene_id = "intro";
    intro.background_key = "stadium_tunnel";
    intro.default_bgm_cue = "bgm_prematch";
    intro.provenance = captain::ClassicStoryProvenance::original_backed;
    intro.skippable = true;
    intro.next_scene_id = "branch_a";

    captain::ClassicDialogueLine line0{};
    line0.left_portrait = {"tsubasa", "determined", false};
    line0.right_portrait = {"roberto", "smile", true};
    line0.active_slot = captain::ClassicPortraitSlot::left;
    line0.sfx_cue = "sfx_whistle";
    line0.screen_flash = true;
    line0.shake_frames = 12;
    line0.speaker = {"Tsubasa", "\xD9\x85\xD8\xA7\xD8\xAC\xD8\xAF", "\xE7\xBF\xBC"};
    line0.body = {
        "Kickoff is almost here! Let us win 2-1.\fSecond page ready.",
        "\xD8\xA7\xD9\x84\xD9\x85\xD8\xA8\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xA9 \xD8\xAA\xD8\xA8\xD8\xAF\xD8\xA3 2-1.\f\xD8\xA7\xD9\x84\xD8\xB5\xD9\x81\xD8\xAD\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xAB\xD8\xA7\xD9\x86\xD9\x8A\xD8\xA9.",
        "\xE3\x82\xAD\xE3\x83\x83\xE3\x82\xAF\xE3\x82\xAA\xE3\x83\x95\xE3\x81\xBE\xE3\x81\xA7\xE3\x82\x82\xE3\x81\x86\xE3\x81\x99\xE3\x81\x90\xE3\x81\xA0\xE3\x80\x82\f\xE6\xAC\xA1\xE3\x81\xAE\xE3\x83\x9A\xE3\x83\xBC\xE3\x82\xB8\xE3\x80\x82"
    };
    intro.lines.push_back(std::move(line0));

    captain::ClassicDialogueLine line1{};
    line1.background_key = "pitch_center";
    line1.bgm_cue = "bgm_decision";
    line1.active_slot = captain::ClassicPortraitSlot::right;
    line1.speaker = {"Roberto", "", ""}; // Tests EN fallback when AR/JA are empty.
    line1.body = {
        "Choose your tactic.",
        "\xD8\xA7\xD8\xAE\xD8\xAA\xD8\xB1 \xD8\xAE\xD8\xB7\xD8\xAA\xD9\x83.",
        "\xE4\xBD\x9C\xE6\x88\xA6\xE3\x82\x92\xE9\x81\xB8\xE3\x81\xB9\xE3\x80\x82"
    };
    line1.choices = {
        {
            "attack",
            {"Attack!", "\xD9\x87\xD8\xAC\xD9\x88\xD9\x85!", "\xE6\x94\xBB\xE6\x92\x83\xEF\xBC\x81"},
            "branch_a"
        },
        {
            "defend",
            {"Defend!", "\xD8\xAF\xD9\x81\xD8\xA7\xD8\xB9!", "\xE5\xAE\x88\xE5\x82\x99\xEF\xBC\x81"},
            "branch_b"
        }
    };
    intro.lines.push_back(std::move(line1));
    script.scenes.push_back(std::move(intro));

    captain::ClassicStoryScene branch_a{};
    branch_a.scene_id = "branch_a";
    branch_a.background_key = "pitch_attack";
    branch_a.default_bgm_cue = "bgm_attack";
    branch_a.provenance = captain::ClassicStoryProvenance::provisional_demo;
    branch_a.skippable = false;
    branch_a.next_scene_id = "finale";
    captain::ClassicDialogueLine ba_line{};
    ba_line.speaker = {"Misaki", "\xD9\x8A\xD8\xA7\xD8\xB3\xD9\x8A\xD9\x86", "\xE5\xB2\xAC"};
    ba_line.body = {"Drive forward!", "\xD8\xAA\xD9\x82\xD8\xAF\xD9\x85 \xD9\x84\xD9\x84\xD8\xA3\xD9\x85\xD8\xA7\xD9\x85!", "\xE5\x89\x8D\xE3\x81\xB8\xE9\x80\xB2\xE3\x82\x82\xE3\x81\x86\xEF\xBC\x81"};
    branch_a.lines.push_back(std::move(ba_line));
    script.scenes.push_back(std::move(branch_a));

    captain::ClassicStoryScene branch_b{};
    branch_b.scene_id = "branch_b";
    branch_b.background_key = "pitch_defense";
    branch_b.default_bgm_cue = "bgm_defense";
    branch_b.provenance = captain::ClassicStoryProvenance::custom_script;
    branch_b.skippable = true;
    branch_b.next_scene_id = "";
    captain::ClassicDialogueLine bb_line{};
    bb_line.speaker = {"Wakabayashi", "\xD9\x88\xD9\x84\xD9\x8A\xD8\xAF", "\xE8\x8B\xA5\xE6\x9E\x97"};
    bb_line.body = {"Hold the line!", "\xD8\xAD\xD8\xA7\xD9\x81\xD8\xB8 \xD8\xB9\xD9\x84\xD9\x89 \xD8\xA7\xD9\x84\xD8\xAF\xD9\x81\xD8\xA7\xD8\xB9!", "\xE5\xAE\x88\xE3\x82\x8A\xE3\x82\x92\xE5\x9B\xBA\xE3\x82\x81\xE3\x82\x8D\xEF\xBC\x81"};
    branch_b.lines.push_back(std::move(bb_line));
    script.scenes.push_back(std::move(branch_b));

    captain::ClassicStoryScene finale{};
    finale.scene_id = "finale";
    finale.background_key = "scoreboard";
    finale.default_bgm_cue = "bgm_victory";
    finale.provenance = captain::ClassicStoryProvenance::original_backed;
    finale.skippable = true;
    finale.next_scene_id = "";
    captain::ClassicDialogueLine fin_line{};
    fin_line.speaker = {"Narrator", "\xD8\xA7\xD9\x84\xD8\xB1\xD8\xA7\xD9\x88\xD9\x8A", "\xE3\x83\x8A\xE3\x83\xAC\xE3\x83\xBC\xE3\x82\xBF\xE3\x83\xBC"};
    fin_line.body = {"Match begins!", "\xD8\xA8\xD8\xAF\xD8\xA3\xD8\xAA \xD8\xA7\xD9\x84\xD9\x85\xD8\xA8\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xA9!", "\xE8\xA9\xA6\xE5\x90\x88\xE9\x96\x8B\xE5\xA7\x8B\xEF\xBC\x81"};
    finale.lines.push_back(std::move(fin_line));
    script.scenes.push_back(std::move(finale));

    return script;
}

void test_utf8_helpers() {
    CHECK(captain::is_valid_utf8(""));
    CHECK(captain::is_valid_utf8("Hello 123"));
    // Arabic 2-byte + Japanese 3-byte + Emoji 4-byte (U+1F600 = F0 9F 98 80)
    const std::string mixed = "A\xD9\x85\xE7\xBF\xBC\xF0\x9F\x98\x80";
    CHECK(captain::is_valid_utf8(mixed));
    const auto scalars = captain::decode_utf8_scalars(mixed);
    CHECK(scalars.size() == 4u);
    CHECK(scalars[0] == U'A');
    CHECK(scalars[1] == 0x0645u);
    CHECK(scalars[2] == 0x7FFCu);
    CHECK(scalars[3] == 0x1F600u);
    CHECK(captain::encode_utf8_scalars(scalars) == mixed);

    // Malformed UTF-8 sequences
    const std::string overlong_2 = "\xC0\xAF";
    const std::string overlong_3 = "\xE0\x80\xAF";
    const std::string overlong_4 = "\xF0\x80\x80\xAF";
    const std::string truncated = "\xE3\x82";
    const std::string bad_cont = "\xC2\x20";
    const std::string stray_cont = "\x80";
    const std::string surrogate = "\xED\xA0\x80";
    const std::string above_max = "\xF4\x90\x80\x80";

    CHECK(!captain::is_valid_utf8(overlong_2));
    CHECK(!captain::is_valid_utf8(overlong_3));
    CHECK(!captain::is_valid_utf8(overlong_4));
    CHECK(!captain::is_valid_utf8(truncated));
    CHECK(!captain::is_valid_utf8(bad_cont));
    CHECK(!captain::is_valid_utf8(stray_cont));
    CHECK(!captain::is_valid_utf8(surrogate));
    CHECK(!captain::is_valid_utf8(above_max));

    CHECK_THROWS(captain::decode_utf8_scalars(overlong_2));
    CHECK_THROWS(captain::decode_utf8_scalars(truncated));
    CHECK_THROWS(captain::decode_utf8_scalars(surrogate));
    CHECK_THROWS(captain::decode_utf8_scalars(above_max));

    CHECK_THROWS(captain::encode_utf8_scalars({0xD800u}));
    CHECK_THROWS(captain::encode_utf8_scalars({0xDFFFu}));
    CHECK_THROWS(captain::encode_utf8_scalars({0x110000u}));
}

void test_arabic_shaping_and_ligatures() {
    // Dual-joining word: "كتب" (U+0643, U+062A, U+0628) -> initial, medial, final
    const std::string ktb = captain::encode_utf8_scalars({0x0643u, 0x062Au, 0x0628u});
    const auto ktb_shaped = captain::decode_utf8_scalars(captain::shape_arabic_utf8(ktb));
    CHECK(ktb_shaped.size() == 3u);
    CHECK(ktb_shaped[0] == 0xFEDBu); // ك initial
    CHECK(ktb_shaped[1] == 0xFE98u); // ت medial
    CHECK(ktb_shaped[2] == 0xFE90u); // ب final

    // Right-joining break: "ماجد" (م ا ج د) -> م initial, ا final, ج initial, د final
    const std::string majid = captain::encode_utf8_scalars({0x0645u, 0x0627u, 0x062Cu, 0x062Fu});
    const auto majid_shaped = captain::decode_utf8_scalars(captain::shape_arabic_utf8(majid));
    CHECK(majid_shaped.size() == 4u);
    CHECK(majid_shaped[0] == 0xFEE3u); // م initial
    CHECK(majid_shaped[1] == 0xFE8Eu); // ا final
    CHECK(majid_shaped[2] == 0xFE9Fu); // ج initial
    CHECK(majid_shaped[3] == 0xFEAAu); // د final

    // Tatweel join-causing: ب + ـ + ت
    const std::string tatweel = captain::encode_utf8_scalars({0x0628u, 0x0640u, 0x062Au});
    const auto tatweel_shaped = captain::decode_utf8_scalars(captain::shape_arabic_utf8(tatweel));
    CHECK(tatweel_shaped.size() == 3u);
    CHECK(tatweel_shaped[0] == 0xFE91u); // ب initial
    CHECK(tatweel_shaped[1] == 0x0640u); // tatweel preserved
    CHECK(tatweel_shaped[2] == 0xFE96u); // ت final

    // Mandatory Lam-Alef ligatures (isolated & final)
    const auto la_iso = captain::decode_utf8_scalars(
        captain::shape_arabic_utf8(captain::encode_utf8_scalars({0x0644u, 0x0627u})));
    CHECK(la_iso.size() == 1u);
    CHECK(la_iso[0] == 0xFEFBu);

    const auto bla_fin = captain::decode_utf8_scalars(
        captain::shape_arabic_utf8(captain::encode_utf8_scalars({0x0628u, 0x0644u, 0x0627u})));
    CHECK(bla_fin.size() == 2u);
    CHECK(bla_fin[0] == 0xFE91u);
    CHECK(bla_fin[1] == 0xFEFCu);

    const auto la_madda = captain::decode_utf8_scalars(
        captain::shape_arabic_utf8(captain::encode_utf8_scalars({0x0644u, 0x0622u})));
    CHECK(la_madda.size() == 1u && la_madda[0] == 0xFEF5u);

    const auto la_hamza_above = captain::decode_utf8_scalars(
        captain::shape_arabic_utf8(captain::encode_utf8_scalars({0x0628u, 0x0644u, 0x0623u})));
    CHECK(la_hamza_above.size() == 2u && la_hamza_above[1] == 0xFEF8u);

    const auto la_hamza_below = captain::decode_utf8_scalars(
        captain::shape_arabic_utf8(captain::encode_utf8_scalars({0x0644u, 0x0625u})));
    CHECK(la_hamza_below.size() == 1u && la_hamza_below[0] == 0xFEF9u);

    // Transparent diacritic (fatha U+064E) between Lam and Alef still forms ligature & preserves mark
    const auto la_diac = captain::decode_utf8_scalars(
        captain::shape_arabic_utf8(captain::encode_utf8_scalars({0x0644u, 0x064Eu, 0x0627u})));
    CHECK(la_diac.size() == 2u);
    CHECK(la_diac[0] == 0xFEFBu);
    CHECK(la_diac[1] == 0x064Eu);

    // Latin, Japanese, and ASCII digits untouched
    const std::string non_ar = "Tsubasa 10 \xE7\xBF\xBC";
    CHECK(captain::shape_arabic_utf8(non_ar) == non_ar);

    // Malformed UTF-8 rejected
    CHECK_THROWS(captain::shape_arabic_utf8("\xFF\xFE"));
}

void test_bidi_visual_reordering() {
    // LTR lines unchanged
    CHECK(captain::reorder_bidi_visual_line_utf8("Tsubasa 2-1", false) == "Tsubasa 2-1");
    CHECK(captain::reorder_bidi_visual_line_utf8("\xE7\xBF\xBC 10", false) == "\xE7\xBF\xBC 10");

    // Pure Arabic RTL reverses shaped scalars visually
    const std::string majid = captain::encode_utf8_scalars({0x0645u, 0x0627u, 0x062Cu, 0x062Fu});
    const auto vis_majid = captain::decode_utf8_scalars(captain::reorder_bidi_visual_line_utf8(majid, true));
    CHECK(vis_majid.size() == 4u);
    CHECK(vis_majid[0] == 0xFEAAu); // د final (leftmost visually)
    CHECK(vis_majid[1] == 0xFE9Fu); // ج initial
    CHECK(vis_majid[2] == 0xFE8Eu); // ا final
    CHECK(vis_majid[3] == 0xFEE3u); // م initial (rightmost visually)

    // Mixed Arabic + embedded score "2-1": "2-1" stays LTR visually on the left of Arabic text
    const std::string ar_score = majid + " 2-1";
    const std::string vis_score = captain::reorder_bidi_visual_line_utf8(ar_score, true);
    CHECK(vis_score.rfind("2-1 ", 0) == 0u);

    // Mixed Arabic + English + number: "Tsubasa 113" stays contiguous LTR inside RTL line
    const std::string ar_mixed = majid + " Tsubasa 113 " + majid;
    const std::string vis_mixed = captain::reorder_bidi_visual_line_utf8(ar_mixed, true);
    CHECK(vis_mixed.find("Tsubasa 113") != std::string::npos);

    // Paired brackets in RTL mirror properly
    const std::string ar_parens = "(" + majid + ")";
    const auto vis_parens = captain::decode_utf8_scalars(captain::reorder_bidi_visual_line_utf8(ar_parens, true));
    CHECK(vis_parens.size() == 6u);
    CHECK(vis_parens.front() == U'(');
    CHECK(vis_parens.back() == U')');

    // Invisible BiDi controls (U+200F RLM, U+200E LRM) stripped from visual output
    const std::string with_rlm = captain::encode_utf8_scalars({0x200Fu, 0x0645u, 0x200Eu});
    const auto vis_stripped = captain::decode_utf8_scalars(captain::reorder_bidi_visual_line_utf8(with_rlm, true));
    CHECK(vis_stripped.size() == 1u);
    CHECK(vis_stripped[0] == 0xFEE1u);

    CHECK_THROWS(captain::reorder_bidi_visual_line_utf8("\xC0\xAF", true));
}

void test_trilingual_lookup() {
    captain::ClassicTrilingualText full{"Hello", "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7", "\xE3\x81\x93\xE3\x82\x93\xE3\x81\xAB\xE3\x81\xA1\xE3\x81\xAF"};
    CHECK(captain::text_for_language(full, captain::ClassicLanguage::english) == "Hello");
    CHECK(captain::text_for_language(full, captain::ClassicLanguage::arabic) == full.ar);
    CHECK(captain::text_for_language(full, captain::ClassicLanguage::japanese) == full.ja);

    captain::ClassicTrilingualText en_only{"Only English", "", ""};
    CHECK(captain::text_for_language(en_only, captain::ClassicLanguage::arabic, true) == "Only English");
    CHECK(captain::text_for_language(en_only, captain::ClassicLanguage::japanese, true) == "Only English");
    CHECK(captain::text_for_language(en_only, captain::ClassicLanguage::arabic, false).empty());
    CHECK(captain::text_for_language(en_only, captain::ClassicLanguage::japanese, false).empty());
}

void test_pagination_and_typewriter_reveal() {
    // Arbitrary-length text > 255 bytes paginates cleanly
    std::string long_en;
    for (int i = 0; i < 15; ++i) {
        if (i > 0) long_en += ' ';
        long_en += "CaptainTsubasaSuperStriker";
    }
    CHECK(long_en.size() > 255u);
    captain::ClassicDialogueLayoutConfig cfg{};
    cfg.max_columns = 28;
    cfg.max_lines_per_page = 2;
    const auto pages = captain::paginate_dialogue_text(long_en, captain::ClassicLanguage::english, cfg);
    CHECK(pages.size() > 1u);
    for (const auto& p : pages) {
        CHECK(p.lines.size() <= cfg.max_lines_per_page);
        for (const auto& l : p.lines) {
            CHECK(l.display_columns <= cfg.max_columns);
            CHECK(!l.right_to_left);
        }
    }

    // Explicit form-feed '\f' forces page break; '\r\n' preserves paragraph break
    const auto ff_pages = captain::paginate_dialogue_text(
        "Line 1\r\nLine 2\fPage 2",
        captain::ClassicLanguage::english,
        {36, 3, false});
    CHECK(ff_pages.size() == 2u);
    CHECK(ff_pages[0].lines.size() == 2u);
    CHECK(ff_pages[0].lines[0].logical_text == "Line 1");
    CHECK(ff_pages[0].lines[1].logical_text == "Line 2");
    CHECK(ff_pages[1].lines.size() == 1u);
    CHECK(ff_pages[1].lines[0].logical_text == "Page 2");

    // Overlong single word hard-splits cleanly to uphold max_columns
    const auto split_pages = captain::paginate_dialogue_text(
        "ABCDEFGHIJ",
        captain::ClassicLanguage::english,
        {4, 3, false});
    CHECK(split_pages.size() == 1u);
    CHECK(split_pages[0].lines.size() == 3u);
    CHECK(split_pages[0].lines[0].logical_text == "ABCD");
    CHECK(split_pages[0].lines[1].logical_text == "EFGH");
    CHECK(split_pages[0].lines[2].logical_text == "IJ");

    // Japanese double-width CJK measurement
    const std::string jp_text = "\xE7\xBF\xBC\xE3\x81\xA8\xE5\xB2\xAC\xE3\x80\x82"; // 翼と岬。 (4 CJK chars)
    const auto jp_double = captain::paginate_dialogue_text(jp_text, captain::ClassicLanguage::japanese, {6, 3, true});
    CHECK(jp_double.size() == 1u);
    CHECK(jp_double[0].lines.size() == 2u);
    for (const auto& l : jp_double[0].lines) {
        CHECK(l.display_columns <= 6u);
    }

    // Arabic RTL pagination & partial reveal preserving shaped forms + Lam-Alef
    const std::string ar_word = captain::encode_utf8_scalars({0x0628u, 0x0644u, 0x0627u}); // بلا -> 2 shaped glyphs (ب initial + لا final)
    const auto ar_pages = captain::paginate_dialogue_text(ar_word, captain::ClassicLanguage::arabic, {20, 2, false});
    CHECK(ar_pages.size() == 1u);
    CHECK(ar_pages[0].lines.size() == 1u);
    CHECK(ar_pages[0].lines[0].right_to_left);
    CHECK(ar_pages[0].total_glyphs == 2u);

    CHECK(captain::revealed_page_visual_lines(ar_pages[0], 0).empty());
    CHECK(captain::revealed_page_logical_text(ar_pages[0], 0).empty());

    // Reveal 1 glyph: visual should be initial ب (U+FE91), preserving contextual shape!
    const auto rev1_vis = captain::revealed_page_visual_lines(ar_pages[0], 1);
    CHECK(rev1_vis.size() == 1u);
    const auto rev1_scalars = captain::decode_utf8_scalars(rev1_vis[0]);
    CHECK(rev1_scalars.size() == 1u && rev1_scalars[0] == 0xFE91u);

    // Reveal full 2 glyphs: logical text matches original full word including Lam-Alef
    CHECK(captain::revealed_page_logical_text(ar_pages[0], 2) == ar_word);
    const auto rev2_vis = captain::revealed_page_visual_lines(ar_pages[0], 2);
    CHECK(rev2_vis.size() == 1u && rev2_vis[0] == ar_pages[0].lines[0].visual_text);

    // Invalid layout configs rejected
    CHECK_THROWS(captain::paginate_dialogue_text("Hello", captain::ClassicLanguage::english, {0, 3, false}));
    CHECK_THROWS(captain::paginate_dialogue_text("Hello", captain::ClassicLanguage::english, {36, 0, false}));
}

void test_script_validation_and_json_roundtrip() {
    const auto script = make_sample_script();
    captain::validate_classic_story_script(script);
    CHECK(captain::find_story_scene(script, "intro") != nullptr);
    CHECK(captain::find_story_scene(script, "branch_b") != nullptr);
    CHECK(captain::find_story_scene(script, "missing") == nullptr);

    const std::string json = captain::serialize_classic_story_script_json(script);
    const auto parsed = captain::parse_classic_story_script_json(json);

    CHECK(parsed.format_version == script.format_version);
    CHECK(parsed.script_id == script.script_id);
    CHECK(parsed.entry_scene_id == script.entry_scene_id);
    CHECK(parsed.scenes.size() == script.scenes.size());
    CHECK(parsed.scenes[0].provenance == captain::ClassicStoryProvenance::original_backed);
    CHECK(parsed.scenes[0].lines[0].screen_flash == true);
    CHECK(parsed.scenes[0].lines[0].shake_frames == 12u);
    CHECK(parsed.scenes[0].lines[0].left_portrait.portrait_id == "tsubasa");
    CHECK(parsed.scenes[0].lines[0].right_portrait.mirror_horizontal == true);
    CHECK(parsed.scenes[0].lines[0].active_slot == captain::ClassicPortraitSlot::left);
    CHECK(parsed.scenes[0].lines[0].body.en == script.scenes[0].lines[0].body.en);
    CHECK(parsed.scenes[0].lines[0].body.ar == script.scenes[0].lines[0].body.ar);
    CHECK(parsed.scenes[0].lines[0].body.ja == script.scenes[0].lines[0].body.ja);
    CHECK(parsed.scenes[0].lines[1].choices.size() == 2u);
    CHECK(parsed.scenes[1].skippable == false);
    CHECK(parsed.scenes[2].provenance == captain::ClassicStoryProvenance::custom_script);

    // JSON unicode escape including UTF-16 surrogate pair (\uD83D\uDE00 -> U+1F600)
    const std::string esc_json =
        "{\"entry_scene_id\":\"s1\",\"scenes\":[{\"scene_id\":\"s1\",\"lines\":[{\"body\":{\"en\":\"Hi \\uD83D\\uDE00 \\u0645\"}}]}]}";
    const auto esc_parsed = captain::parse_classic_story_script_json(esc_json);
    CHECK(esc_parsed.scenes[0].lines[0].body.en == "Hi \xF0\x9F\x98\x80 \xD9\x85");

    // Validation rejections
    {
        auto bad = script;
        bad.format_version = 0;
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.entry_scene_id.clear();
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.entry_scene_id = "nonexistent";
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.scenes.clear();
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.scenes[0].scene_id.clear();
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.scenes[1].scene_id = bad.scenes[0].scene_id;
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.scenes[0].lines.clear();
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.scenes[0].next_scene_id = "ghost_scene";
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.scenes[0].lines[1].choices[0].next_scene_id = "ghost_choice";
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }
    {
        auto bad = script;
        bad.scenes[0].lines[0].body.ar = "\xFF\xFE";
        CHECK_THROWS(captain::validate_classic_story_script(bad));
    }

    // Malformed JSON rejections
    CHECK_THROWS(captain::parse_classic_story_script_json(""));
    CHECK_THROWS(captain::parse_classic_story_script_json("[]"));
    CHECK_THROWS(captain::parse_classic_story_script_json("{} extra"));
    CHECK_THROWS(captain::parse_classic_story_script_json("{\"a\":1,\"a\":2}"));
    CHECK_THROWS(captain::parse_classic_story_script_json("{\"entry_scene_id\":\"s1\n\"}"));
    CHECK_THROWS(captain::parse_classic_story_script_json("{\"entry_scene_id\":\"\\uD800\"}"));
    CHECK_THROWS(captain::parse_classic_story_script_json("{\"format_version\":1.5,\"entry_scene_id\":\"s1\",\"scenes\":[]}"));
    CHECK_THROWS(captain::parse_classic_story_script_json(
        "{\"entry_scene_id\":\"s1\",\"scenes\":[{\"scene_id\":\"s1\",\"provenance\":\"bogus\",\"lines\":[{\"body\":{\"en\":\"x\"}}]}]}"));
    CHECK_THROWS(captain::parse_classic_story_script_json(
        "{\"entry_scene_id\":\"s1\",\"scenes\":[{\"scene_id\":\"s1\",\"lines\":[{\"active_slot\":\"top\",\"body\":{\"en\":\"x\"}}]}]}"));
    CHECK_THROWS(captain::parse_classic_story_script_json(
        "{\"entry_scene_id\":\"s1\",\"scenes\":[{\"scene_id\":\"s1\",\"lines\":[{\"shake_frames\":70000,\"body\":{\"en\":\"x\"}}]}]}"));

    // Deep nesting rejection (> 32)
    std::string deep;
    for (int i = 0; i < 40; ++i) deep += "[";
    for (int i = 0; i < 40; ++i) deep += "]";
    CHECK_THROWS(captain::parse_classic_story_script_json(deep));
}

void test_cutscene_runner_playback_and_choices() {
    const auto script = make_sample_script();
    captain::ClassicDialogueLayoutConfig layout{36, 3, false};
    captain::ClassicTypewriterConfig tw{};
    tw.chars_per_tick = 2;
    tw.fast_forward_multiplier = 4;
    tw.skip_policy = captain::ClassicSkipPolicy::allow_if_scene_skippable;

    captain::ClassicCutsceneRunner runner(script, captain::ClassicLanguage::english, layout, tw);
    auto view = runner.current_view();
    CHECK(!view.finished);
    CHECK(!view.skipped);
    CHECK(!view.right_to_left);
    CHECK(view.scene_id == "intro");
    CHECK(view.background_key == "stadium_tunnel");
    CHECK(view.bgm_cue == "bgm_prematch");
    CHECK(view.sfx_cue == "sfx_whistle");
    CHECK(view.screen_flash == true);
    CHECK(view.shake_frames == 12u);
    CHECK(view.speaker_logical == "Tsubasa");
    CHECK(view.page_count == 2u);
    CHECK(view.page_index == 0u);
    CHECK(!view.page_fully_revealed);
    CHECK(!view.waiting_for_choice);

    // Selecting/moving choice on non-choice line throws
    CHECK_THROWS(runner.select_choice(0));
    CHECK_THROWS(runner.move_choice(1));

    // Normal tick advances by 2 glyphs
    runner.tick(false);
    CHECK(runner.state().revealed_glyphs == 2u);
    CHECK(runner.state().elapsed_ticks == 1u);

    // Fast-forward held advances by 2 * 4 = 8 glyphs
    runner.tick(true);
    CHECK(runner.state().revealed_glyphs == 10u);

    // Persistent fast_forward flag also multiplies step
    runner.set_fast_forward(true);
    runner.tick(false);
    CHECK(runner.state().revealed_glyphs == 18u);
    runner.set_fast_forward(false);

    // Confirm mid-page completes page 0 reveal without changing page
    runner.confirm();
    view = runner.current_view();
    CHECK(view.page_index == 0u);
    CHECK(view.page_fully_revealed);

    // Confirm on fully revealed page 0 advances to page 1 with 0 revealed glyphs
    runner.confirm();
    view = runner.current_view();
    CHECK(view.page_index == 1u);
    CHECK(runner.state().revealed_glyphs == 0u);

    // Live language switch to Arabic while on page 1
    runner.set_language(captain::ClassicLanguage::arabic);
    view = runner.current_view();
    CHECK(view.right_to_left);
    CHECK(view.speaker_logical == "\xD9\x85\xD8\xA7\xD8\xAC\xD8\xAF");
    CHECK(!view.speaker_visual.empty());

    // Confirm reveals page 1, then next confirm moves to line 1 (choice prompt)
    runner.confirm();
    runner.confirm();
    view = runner.current_view();
    CHECK(runner.state().line_index == 1u);
    CHECK(view.background_key == "pitch_center"); // Per-line override
    CHECK(view.bgm_cue == "bgm_decision");        // Per-line override
    CHECK(view.speaker_logical == "Roberto");     // Fallback to English when AR is empty
    CHECK(!view.waiting_for_choice);              // Not yet fully revealed

    // Complete reveal -> waiting_for_choice becomes true
    runner.confirm();
    view = runner.current_view();
    CHECK(view.waiting_for_choice);
    CHECK(view.choice_logical_labels.size() == 2u);
    CHECK(view.choice_visual_labels.size() == 2u);
    CHECK(view.selected_choice_index == 0u);

    // Choice navigation and bounds checks
    CHECK_THROWS(runner.select_choice(2));
    runner.move_choice(-1); // wraps 0 -> 1
    CHECK(runner.state().selected_choice_index == 1u);
    runner.move_choice(1); // wraps 1 -> 0
    CHECK(runner.state().selected_choice_index == 0u);
    runner.select_choice(1); // choose "branch_b"
    CHECK(runner.state().selected_choice_index == 1u);

    // Confirm jumps to branch_b
    runner.confirm();
    view = runner.current_view();
    CHECK(view.scene_id == "branch_b");
    CHECK(view.provenance == captain::ClassicStoryProvenance::custom_script);

    // Finish branch_b (no next_scene_id -> finished)
    runner.confirm(); // reveal
    runner.confirm(); // advance -> finished
    CHECK(runner.state().finished);
    CHECK(runner.current_view().finished);

    // Safe no-ops after finished
    const auto ticks_before = runner.state().elapsed_ticks;
    runner.tick();
    runner.confirm();
    CHECK(runner.state().elapsed_ticks == ticks_before);
    CHECK(runner.state().finished);

    // Reset to specific scene and invalid scene rejection
    CHECK_THROWS(runner.reset("does_not_exist"));
    CHECK(runner.state().finished); // State preserved on failed reset
    runner.reset("branch_a");
    CHECK(!runner.state().finished);
    CHECK(runner.state().current_scene_id == "branch_a");

    // Instant reveal mode (chars_per_tick == 0)
    captain::ClassicTypewriterConfig instant_tw{};
    instant_tw.chars_per_tick = 0;
    captain::ClassicCutsceneRunner instant_runner(script, captain::ClassicLanguage::japanese, layout, instant_tw);
    CHECK(instant_runner.current_view().page_fully_revealed);
}

void test_skip_policies() {
    const auto script = make_sample_script();
    captain::ClassicDialogueLayoutConfig layout{36, 3, false};

    // Policy: never
    {
        captain::ClassicTypewriterConfig tw{1, 4, captain::ClassicSkipPolicy::never};
        captain::ClassicCutsceneRunner runner(script, captain::ClassicLanguage::english, layout, tw);
        const auto before = runner.state();
        CHECK(!runner.skip_scene());
        CHECK(!runner.skip_all());
        CHECK(runner.state().current_scene_id == before.current_scene_id);
        CHECK(!runner.state().skipped);
        CHECK(!runner.state().finished);
    }

    // Policy: allow_if_scene_skippable
    {
        captain::ClassicTypewriterConfig tw{1, 4, captain::ClassicSkipPolicy::allow_if_scene_skippable};
        captain::ClassicCutsceneRunner runner(script, captain::ClassicLanguage::english, layout, tw);
        // intro is skippable -> advances to branch_a
        CHECK(runner.skip_scene());
        CHECK(runner.state().skipped);
        CHECK(!runner.state().finished);
        CHECK(runner.state().current_scene_id == "branch_a");

        // branch_a has skippable == false -> both skip_scene and skip_all return false & keep state unchanged
        CHECK(!runner.skip_scene());
        CHECK(!runner.skip_all());
        CHECK(runner.state().current_scene_id == "branch_a");
        CHECK(!runner.state().finished);
    }

    // Policy: always_allow
    {
        captain::ClassicTypewriterConfig tw{1, 4, captain::ClassicSkipPolicy::always_allow};
        captain::ClassicCutsceneRunner runner(script, captain::ClassicLanguage::english, layout, tw);
        runner.reset("branch_a"); // skippable == false, but policy is always_allow
        CHECK(runner.skip_scene());
        CHECK(runner.state().current_scene_id == "finale");
        CHECK(runner.skip_all());
        CHECK(runner.state().finished);
        CHECK(runner.state().skipped);
        // Already finished -> returns false
        CHECK(!runner.skip_scene());
        CHECK(!runner.skip_all());
    }
}

void test_binary_save_restore_and_atomic_errors() {
    // Standalone roundtrip
    captain::ClassicCutsceneState st{};
    st.current_scene_id = "intro";
    st.line_index = 1;
    st.page_index = 0;
    st.revealed_glyphs = 5;
    st.selected_choice_index = 1;
    st.elapsed_ticks = 42;
    st.fast_forward = true;
    st.finished = false;
    st.skipped = true;
    st.provenance = captain::ClassicStoryProvenance::custom_script;

    const auto bytes = captain::serialize_classic_cutscene_state(st);
    const auto decoded = captain::deserialize_classic_cutscene_state(bytes);
    CHECK(decoded.current_scene_id == st.current_scene_id);
    CHECK(decoded.line_index == st.line_index);
    CHECK(decoded.page_index == st.page_index);
    CHECK(decoded.revealed_glyphs == st.revealed_glyphs);
    CHECK(decoded.selected_choice_index == st.selected_choice_index);
    CHECK(decoded.elapsed_ticks == st.elapsed_ticks);
    CHECK(decoded.fast_forward == st.fast_forward);
    CHECK(decoded.finished == st.finished);
    CHECK(decoded.skipped == st.skipped);
    CHECK(decoded.provenance == st.provenance);

    // Corruption rejections
    CHECK_THROWS(captain::deserialize_classic_cutscene_state({}));
    {
        auto bad_magic = bytes;
        bad_magic[0] = 'X';
        CHECK_THROWS(captain::deserialize_classic_cutscene_state(bad_magic));
    }
    {
        auto bad_ver = bytes;
        bad_ver[8] = 99;
        CHECK_THROWS(captain::deserialize_classic_cutscene_state(bad_ver));
    }
    {
        auto bad_len = bytes;
        bad_len.push_back(0);
        CHECK_THROWS(captain::deserialize_classic_cutscene_state(bad_len));
    }
    {
        auto bad_crc = bytes;
        bad_crc[bad_crc.size() - 1] ^= 0xFFu;
        CHECK_THROWS(captain::deserialize_classic_cutscene_state(bad_crc));
    }

    // Runner checkpoint save/restore + atomic failure preservation
    const auto script = make_sample_script();
    captain::ClassicCutsceneRunner runner(script, captain::ClassicLanguage::english);
    runner.tick();
    runner.tick();
    const auto checkpoint = runner.save_binary_state();
    const auto saved_state = runner.state();

    runner.confirm();
    runner.confirm();
    CHECK(runner.state().page_index == 1u);

    runner.restore_binary_state(checkpoint);
    CHECK(runner.state().current_scene_id == saved_state.current_scene_id);
    CHECK(runner.state().line_index == saved_state.line_index);
    CHECK(runner.state().page_index == saved_state.page_index);
    CHECK(runner.state().revealed_glyphs == saved_state.revealed_glyphs);
    CHECK(runner.state().elapsed_ticks == saved_state.elapsed_ticks);

    // Attempt invalid restores -> must throw and leave runner state unchanged
    auto try_bad_restore = [&](captain::ClassicCutsceneState bad_st) {
        const auto bad_bytes = captain::serialize_classic_cutscene_state(bad_st);
        CHECK_THROWS(runner.restore_binary_state(bad_bytes));
        CHECK(runner.state().current_scene_id == saved_state.current_scene_id);
        CHECK(runner.state().line_index == saved_state.line_index);
        CHECK(runner.state().page_index == saved_state.page_index);
        CHECK(runner.state().revealed_glyphs == saved_state.revealed_glyphs);
    };

    {
        auto s = saved_state;
        s.current_scene_id = "missing_scene";
        try_bad_restore(s);
    }
    {
        auto s = saved_state;
        s.line_index = 99;
        try_bad_restore(s);
    }
    {
        auto s = saved_state;
        s.page_index = 99;
        try_bad_restore(s);
    }
    {
        auto s = saved_state;
        s.revealed_glyphs = 9999;
        try_bad_restore(s);
    }
    {
        auto s = saved_state;
        s.selected_choice_index = 1; // line 0 has no choices
        try_bad_restore(s);
    }
    {
        auto s = saved_state;
        s.line_index = 1;
        s.page_index = 0;
        s.revealed_glyphs = 0;
        s.selected_choice_index = 5; // line 1 has only 2 choices
        try_bad_restore(s);
    }
}

void test_host_story_controller_rtl_and_triggers() {
    captain::ClassicHostStoryController story{};
    CHECK(!story.active());
    CHECK(!story.auto_next());
    CHECK(story.speed_mode() == captain::ClassicDialogueSpeedMode::normal_1x);

    // Toggle speed and auto-next cleanly.
    story.toggle_auto_next();
    CHECK(story.auto_next());
    story.cycle_speed_mode();
    CHECK(story.speed_mode() == captain::ClassicDialogueSpeedMode::fast_2x);
    story.cycle_speed_mode();
    CHECK(story.speed_mode() == captain::ClassicDialogueSpeedMode::instant);

    // Trigger kickoff story beat automatically when story triggers are enabled.
    story.set_story_enabled(true);
    captain::PhaseSessionState session{};
    session.phase = captain::FieldSessionPhase::goal_kickoff_pending;
    captain::ClassicMatchStats stats{};
    story.observe_match_state(session, stats);
    CHECK(story.active());

    story.tick();
    const auto ar_box = story.current_box_view(captain::ClassicLanguage::arabic);
    CHECK(ar_box.active);
    CHECK(ar_box.right_to_left);
    CHECK(ar_box.page_fully_revealed);
    // Arabic speaker uses transliterated Japanese name (تسوباسا) and logical-end advance indicator.
    CHECK(ar_box.speaker.find(L"\u062A\u0633\u0648\u0628\u0627\u0633\u0627") != std::wstring::npos);
    CHECK(!ar_box.body_with_indicator.empty());
    CHECK(ar_box.body_with_indicator.back() == L'\u25cf');

    // Auto-next advances once the hold counter expires.
    for (unsigned i = 0; i < captain::ClassicHostStoryController::kAutoNextHoldTicks; ++i) {
        story.tick();
    }
    const auto line1_box = story.current_box_view(captain::ClassicLanguage::japanese);
    CHECK(line1_box.active);
    CHECK(!line1_box.right_to_left);
    CHECK(story.skip_all());
    CHECK(!story.active());
}

void test_story_portraits_rtl_mirror_and_screen_fx() {
    // 1. Portrait actor resolution across EN/AR/numeric/hash fallbacks.
    CHECK(captain::resolve_classic_story_portrait_actor_id("") == 0u);
    CHECK(captain::resolve_classic_story_portrait_actor_id("tsubasa") == 10u);
    CHECK(captain::resolve_classic_story_portrait_actor_id("Majid") == 10u);
    CHECK(captain::resolve_classic_story_portrait_actor_id("misaki") == 11u);
    CHECK(captain::resolve_classic_story_portrait_actor_id("Walid") == 1u);
    CHECK(captain::resolve_classic_story_portrait_actor_id("actor_7") == 7u);
    const auto custom_id = captain::resolve_classic_story_portrait_actor_id("custom_striker");
    CHECK(custom_id >= 1u && custom_id <= 21u);

    // 2. Speaker side mirroring under Arabic RTL vs EN/JA LTR.
    captain::ClassicHostStoryController story{};
    story.preview_entry_scene();
    CHECK(story.active());

    const auto en_box = story.current_box_view(captain::ClassicLanguage::english);
    CHECK(!en_box.right_to_left);
    CHECK(en_box.display_active_slot == captain::ClassicPortraitSlot::left);
    CHECK(en_box.display_left_portrait.visible && en_box.display_left_portrait.active);
    CHECK(en_box.display_left_portrait.portrait_id == "tsubasa");
    CHECK(!en_box.display_left_portrait.mirror_horizontal);
    CHECK(en_box.display_right_portrait.visible && !en_box.display_right_portrait.active);
    CHECK(en_box.display_right_portrait.portrait_id == "misaki");
    CHECK(en_box.display_right_portrait.mirror_horizontal);

    const auto ar_box = story.current_box_view(captain::ClassicLanguage::arabic);
    CHECK(ar_box.right_to_left);
    CHECK(ar_box.display_active_slot == captain::ClassicPortraitSlot::right);
    CHECK(ar_box.display_right_portrait.visible && ar_box.display_right_portrait.active);
    CHECK(ar_box.display_right_portrait.portrait_id == "tsubasa");
    CHECK(ar_box.display_right_portrait.mirror_horizontal);
    CHECK(ar_box.display_left_portrait.visible && !ar_box.display_left_portrait.active);
    CHECK(ar_box.display_left_portrait.portrait_id == "misaki");
    CHECK(!ar_box.display_left_portrait.mirror_horizontal);

    // Single-portrait scene (halftime_talk) flips left->right under Arabic RTL.
    CHECK(story.start_scene("halftime_talk"));
    const auto ht_en = story.current_box_view(captain::ClassicLanguage::english);
    CHECK(ht_en.display_left_portrait.visible && !ht_en.display_right_portrait.visible);
    const auto ht_ar = story.current_box_view(captain::ClassicLanguage::arabic);
    CHECK(!ht_ar.display_left_portrait.visible && ht_ar.display_right_portrait.visible);
    CHECK(ht_ar.display_right_portrait.portrait_id == "misugi");
    CHECK(ht_ar.display_right_portrait.mirror_horizontal);

    // 3. Decoded portrait surface hooks (RGBA8888 / BGRA8888, external override, mirror_horizontal).
    captain::ClassicStoryPortraitSlotView hidden{};
    CHECK(story.render_portrait_surface(hidden).empty());

    const auto rgba_surf = story.render_portrait_surface(
        ar_box.display_right_portrait, captain::ClassicPixelFormat::rgba8888, 2);
    CHECK(!rgba_surf.empty());
    CHECK(rgba_surf.width == 48 && rgba_surf.height == 48);
    CHECK(rgba_surf.format == captain::ClassicPixelFormat::rgba8888);
    CHECK(rgba_surf.to_rgba_bytes().size() == 48u * 48u * 4u);
    const auto border_px = rgba_surf.get_pixel(0, 0);
    CHECK(border_px.r == 250u && border_px.g == 206u && border_px.b == 95u); // active gold border

    const auto bgra_inactive = story.render_portrait_surface(
        ar_box.display_left_portrait, captain::ClassicPixelFormat::bgra8888, 1);
    CHECK(!bgra_inactive.empty());
    CHECK(bgra_inactive.width == 24 && bgra_inactive.height == 24);
    CHECK(bgra_inactive.format == captain::ClassicPixelFormat::bgra8888);
    CHECK(bgra_inactive.to_bgra_bytes().size() == 24u * 24u * 4u);
    const auto inactive_border = bgra_inactive.get_pixel(0, 0);
    CHECK(inactive_border.r == 95u && inactive_border.g == 118u && inactive_border.b == 128u);

    // Custom sprite pack portrait key override & horizontal flip verification.
    captain::ClassicSpritePackManifest manifest{};
    auto sheet = captain::ClassicRgbaSurface::create(24, 24, captain::ClassicPixelFormat::rgba8888);
    sheet.clear({10, 20, 30, 255});
    sheet.fill_rect(2, 4, 6, 6, {240, 40, 40, 255}, false); // asymmetric left marker
    manifest.sheets.emplace("portraits", std::move(sheet));
    manifest.sprites.emplace("portrait_tsubasa_determined",
                             captain::ClassicAtlasSpriteDef{"portrait_tsubasa_determined", "portraits", 0, 0, 24, 24, 0, 0, false, false, false});
    captain::ClassicSpritePackRenderer custom_spr{};
    custom_spr.set_manifest(std::move(manifest));

    auto unflipped_slot = en_box.display_left_portrait;
    unflipped_slot.mirror_horizontal = false;
    auto flipped_slot = unflipped_slot;
    flipped_slot.mirror_horizontal = true;
    const auto custom_unflipped = story.render_portrait_surface(unflipped_slot, captain::ClassicPixelFormat::rgba8888, 1, &custom_spr);
    const auto custom_flipped = story.render_portrait_surface(flipped_slot, captain::ClassicPixelFormat::rgba8888, 1, &custom_spr);
    CHECK(custom_unflipped.get_pixel(4, 6).r == 240u);
    CHECK(custom_flipped.get_pixel(4, 6).r != 240u);
    CHECK(custom_flipped.get_pixel(19, 6).r == 240u);

    // 4. Screen flash frames & shake offsets driven by story triggers/lines.
    story.clear_screen_fx();
    story.set_story_enabled(true);
    captain::PhaseSessionState session{};
    session.phase = captain::FieldSessionPhase::goal_kickoff_pending;
    captain::ClassicMatchStats stats{};
    story.observe_match_state(session, stats);
    CHECK(story.active());
    CHECK(!story.current_screen_fx().flash_active());
    CHECK(!story.current_screen_fx().shake_active());

    session.phase = captain::FieldSessionPhase::goal_celebration_pending;
    story.observe_match_state(session, stats);
    const auto fx0 = story.current_screen_fx();
    CHECK(fx0.flash_active());
    CHECK(fx0.flash_frames_remaining == captain::ClassicHostStoryController::kDefaultFlashFrames);
    CHECK(fx0.flash_alpha > 0u);
    CHECK(fx0.shake_active());
    CHECK(fx0.shake_frames_remaining == 8u);
    CHECK(fx0.shake_offset_x != 0 || fx0.shake_offset_y != 0);

    story.tick();
    story.tick();
    story.tick();
    const auto fx3 = story.current_screen_fx();
    CHECK(fx3.flash_frames_remaining == 3u);
    CHECK(fx3.flash_alpha < fx0.flash_alpha);
    CHECK(fx3.shake_frames_remaining == 5u);
    CHECK(fx3.shake_offset_x != fx0.shake_offset_x || fx3.shake_offset_y != fx0.shake_offset_y);

    // Skipping cutscene still allows residual flash/shake FX to decay smoothly to zero.
    CHECK(story.skip_all());
    CHECK(!story.active());
    for (int i = 0; i < 5; ++i) {
        story.tick();
    }
    const auto fx_done = story.current_screen_fx();
    CHECK(!fx_done.flash_active());
    CHECK(!fx_done.shake_active());
    CHECK(fx_done.flash_alpha == 0u);
    CHECK(fx_done.shake_offset_x == 0 && fx_done.shake_offset_y == 0);

    // 5. BGRA flash overlay helper brightens non-destructively when alpha > 0.
    std::vector<std::uint8_t> bgra(4u * 4u * 4u, 40u);
    captain::apply_story_flash_to_bgra32(bgra.data(), 4, 4, 0u);
    CHECK(bgra[0] == 40u && bgra[1] == 40u && bgra[2] == 40u);
    captain::apply_story_flash_to_bgra32(bgra.data(), 4, 4, 128u);
    CHECK(bgra[0] > 120u && bgra[1] > 120u && bgra[2] > 120u);
}

void test_sprint15_wave_b_long_ar_ja_en_wrap_shaping_and_pagination() {
    captain::ClassicDialogueLayoutConfig cfg{};
    cfg.max_columns = 18u;
    cfg.max_lines_per_page = 2u;
    cfg.double_width_cjk = true;

    // 1. Arabic long line with Lam-Alef ligatures + LTR embedded score must stay <= max_columns & shape cleanly
    const captain::ClassicTrilingualText long_text{
        "SuperLongUnbrokenIdentifierToken followed by classic match scoreboard 12-3 victory!",
        "\xD8\xA7\xD9\x84\xD9\x84\xD8\xA7\xD8\xB9\xD8\xA8 " // اللاعب
        "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xA7\xD9\x84\xD9\x85\xD9\x8A " // العالمي
        "\xD9\x8A\xD8\xB3\xD8\xAC\xD9\x84 12-3 \xD9\x81\xD9\x8A " // يسجل 12-3 في
        "\xD8\xA7\xD9\x84\xD9\x85\xD8\xA8\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xA9 " // المباراة
        "\xD8\xA7\xD9\x84\xD9\x86\xD9\x87\xD8\xA7\xD8\xA6\xD9\x8A\xD8\xA9 " // النهائية
        "\xD8\xA7\xD9\x84\xD9\x83\xD8\xA8\xD8\xB1\xD9\x89!", // الكبرى!
        "\xE3\x82\xB9\xE3\x83\xBC\xE3\x83\x91\xE3\x83\xBC\xE3\x82\xB9\xE3\x83\x88\xE3\x83\xA9\xE3\x82\xA4\xE3\x82\xAB\xE3\x83\xBC"
        "\xE3\x81\xAE\xE3\x83\x89\xE3\x83\xA9\xE3\x82\xA4\xE3\x83\x96\xE3\x82\xB7\xE3\x83\xA5\xE3\x83\xBC\xE3\x83\x88\xE3\x81\x8C\xE6\xB1\xBA\xE3\x81\xBE\xE3\x81\xA3\xE3\x81\x9F\xE3\x80\x82"
    };

    for (const auto lang : {captain::ClassicLanguage::english, captain::ClassicLanguage::arabic, captain::ClassicLanguage::japanese}) {
        const auto chosen = captain::text_for_language(long_text, lang);
        const auto pages = captain::paginate_dialogue_text(chosen, lang, cfg);
        CHECK(pages.size() >= 2u);
        for (const auto& p : pages) {
            CHECK(p.lines.size() <= cfg.max_lines_per_page);
            for (const auto& ln : p.lines) {
                CHECK(ln.display_columns <= cfg.max_columns);
                CHECK(ln.right_to_left == (lang == captain::ClassicLanguage::arabic));
                CHECK(!ln.visual_text.empty());
            }
        }
    }

    // 2. Arabic Lam-Alef shaping collapses U+0644+U+0627 into presentation form without losing bidi digits
    const std::string ar_lam_alef = "\xD9\x84\xD8\xA7\xD8\xB9\xD8\xA8 10";
    const std::string shaped = captain::shape_arabic_utf8(ar_lam_alef);
    CHECK(!shaped.empty());
    const std::string visual = captain::reorder_bidi_visual_line_utf8(ar_lam_alef, true);
    CHECK(visual.find("10") != std::string::npos);
}

void test_sprint15_wave_d_34_stages_expressions_and_story_self_check() {
    // 1. Canonical expression validation & legacy alias normalization
    for (const auto expr : captain::kCanonicalStoryExpressions) {
        CHECK(captain::is_canonical_story_expression(expr));
        CHECK(captain::is_valid_story_expression(expr, false));
        CHECK(captain::canonicalize_story_expression(expr) == expr);
    }
    CHECK(!captain::is_canonical_story_expression("focused"));
    CHECK(captain::is_valid_story_expression("focused", true));
    CHECK(captain::canonicalize_story_expression("focused") == "neutral");
    CHECK(captain::canonicalize_story_expression("calm") == "neutral");
    CHECK(captain::canonicalize_story_expression("smile") == "smiling");
    CHECK(captain::canonicalize_story_expression("joy") == "smiling");
    CHECK(captain::canonicalize_story_expression("shock") == "shocked");
    CHECK(captain::canonicalize_story_expression("angry") == "shouting");
    CHECK(captain::canonicalize_story_expression("intense") == "determined");
    CHECK(captain::canonicalize_story_expression("tired") == "exhausted");
    CHECK(!captain::is_valid_story_expression("bogus_expr", true));

    // 2. All 34 stages (0..33 -> 1..34): trilingual non-empty, canonical expressions, distinct titles
    std::array<bool, 6> expr_seen{};
    int ht_count = 0;
    for (std::uint8_t s0 = 0u; s0 < 34u; ++s0) {
        const auto sum = captain::classic_stage_story_summary(s0);
        CHECK(sum.stage_one_based == static_cast<std::uint8_t>(s0 + 1u));
        CHECK(!sum.default_scene_id.empty());
        CHECK(!sum.interlude_title.en.empty() && !sum.interlude_title.ar.empty() && !sum.interlude_title.ja.empty());
        CHECK(!sum.interlude_line.en.empty() && !sum.interlude_line.ar.empty() && !sum.interlude_line.ja.empty());
        CHECK(captain::is_canonical_story_expression(sum.speaker_expression));
        CHECK(captain::is_canonical_story_expression(sum.rival_expression));
        for (std::size_t idx = 0u; idx < captain::kCanonicalStoryExpressions.size(); ++idx) {
            if (sum.speaker_expression == captain::kCanonicalStoryExpressions[idx] ||
                sum.rival_expression == captain::kCanonicalStoryExpressions[idx]) {
                expr_seen[idx] = true;
            }
        }
        if (s0 == 9u) {
            CHECK(sum.halftime_cutscene_id == 10u);
            ++ht_count;
        } else if (s0 == 32u) {
            CHECK(sum.halftime_cutscene_id == 33u);
            ++ht_count;
        } else {
            CHECK(!sum.halftime_cutscene_id.has_value());
        }
    }
    CHECK(ht_count == 2);
    for (bool seen : expr_seen) {
        CHECK(seen);
    }
    CHECK_THROWS(captain::classic_stage_story_summary(34u));

    // 3. Stage interlude runner + portrait expression accent coverage across all 6 canonical keys
    captain::ClassicHostStoryController story{};
    for (const std::uint8_t s0 : {std::uint8_t{0u}, std::uint8_t{9u}, std::uint8_t{21u}, std::uint8_t{32u}, std::uint8_t{33u}}) {
        CHECK(story.start_stage_interlude(s0));
        CHECK(story.active());
        story.set_speed_mode(captain::ClassicDialogueSpeedMode::instant);
        story.tick();
        const auto ar_box = story.current_box_view(captain::ClassicLanguage::arabic);
        CHECK(ar_box.active && ar_box.right_to_left);
        CHECK(!ar_box.speaker.empty() && !ar_box.body_with_indicator.empty());
        story.confirm();
        CHECK(story.active());
        story.tick();
        story.confirm();
        CHECK(!story.active());
    }
    CHECK(!story.start_stage_interlude(34u));

    for (const auto expr : captain::kCanonicalStoryExpressions) {
        captain::ClassicStoryPortraitSlotView slot{};
        slot.visible = true;
        slot.active = true;
        slot.actor_id = 10u;
        slot.portrait_id = "tsubasa";
        slot.expression = std::string(expr);
        const auto surf = story.render_portrait_surface(slot, captain::ClassicPixelFormat::rgba8888, 1);
        CHECK(surf.width == 24 && surf.height == 24);
    }

    // 4. Story self-check JSON determinism + negative validation checks
    const auto rep1 = captain::run_classic_story_self_check(story.script());
    const auto rep2 = captain::run_classic_story_self_check(story.script());
    CHECK(rep1.all_checks_passed && rep1.script_valid);
    CHECK(rep1.stage_count == 34u && rep1.covered_stage_count == 34u);
    CHECK(rep1.halftime_cutscene_stage_count == 2u);
    CHECK(rep1.scene_count == 3u && rep1.total_line_count == 4u);
    CHECK(rep1.invalid_expression_count == 0u);
    CHECK(rep1.missing_en_count == 0u && rep1.missing_ar_count == 0u && rep1.missing_ja_count == 0u);
    CHECK(rep1.digest == rep2.digest);
    const std::string j1 = captain::format_classic_story_self_check_json(rep1);
    const std::string j2 = captain::format_classic_story_self_check_json(rep2);
    CHECK(j1 == j2);
    CHECK(j1.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(j1.find("\"covered_stage_count\":34") != std::string::npos);
    CHECK(j1.find("\"canonical_expressions\":[\"neutral\",\"determined\",\"shocked\",\"shouting\",\"smiling\",\"exhausted\"]") != std::string::npos);

    auto sample = make_sample_script();
    const auto sample_rep = captain::run_classic_story_self_check(sample);
    CHECK(sample_rep.choice_count == 2u && sample_rep.branch_target_count == 3u);
    CHECK(sample_rep.missing_ar_count == 1u); // line1 intentionally has empty AR speaker in make_sample_script()

    sample.scenes[0].lines[0].left_portrait.expression = "bogus_expr";
    const auto bad_expr_rep = captain::run_classic_story_self_check(sample);
    CHECK(!bad_expr_rep.all_checks_passed && bad_expr_rep.invalid_expression_count == 1u);
}

void test_host_story_controller_live_34_stage_story_flow_and_cmsf_snapshot() {
    captain::ClassicHostStoryController story{};
    CHECK(!story.begin_campaign_stage(0u, true));
    CHECK(!story.begin_campaign_stage(35u, true));
    CHECK(!story.begin_campaign_stage0(34u, true));

    // Verify all 34 stages initialize and expose trilingual views cleanly.
    story.set_speed_mode(captain::ClassicDialogueSpeedMode::instant);
    for (std::uint8_t stg = 1u; stg <= 34u; ++stg) {
        CHECK(story.begin_campaign_stage(stg, true));
        CHECK(story.active() && story.story_flow_active());
        story.tick();
        const auto en_v = story.current_box_view(captain::ClassicLanguage::english);
        const auto ar_v = story.current_box_view(captain::ClassicLanguage::arabic);
        const auto ja_v = story.current_box_view(captain::ClassicLanguage::japanese);
        CHECK(en_v.story_flow_active && en_v.story_flow_stage == stg);
        CHECK(ar_v.right_to_left && !ar_v.speaker.empty() && !ar_v.body_with_indicator.empty());
        CHECK(!ja_v.right_to_left && !ja_v.speaker.empty() && !ja_v.body_with_indicator.empty());
    }

    // Drive Stage 1 through milestone -> pre_match -> in_play -> halftime -> rival -> post_match choices -> arc_ending -> next stage.
    CHECK(story.begin_campaign_stage(6u, true));
    story.set_speed_mode(captain::ClassicDialogueSpeedMode::instant);
    while (story.story_flow().phase() == captain::StoryFlowPhase::milestone_intro ||
           story.story_flow().phase() == captain::StoryFlowPhase::pre_match) {
        story.confirm();
    }
    CHECK(!story.active());
    CHECK(story.story_flow().phase() == captain::StoryFlowPhase::in_play);

    captain::PhaseSessionState ht_sess{};
    ht_sess.phase = captain::FieldSessionPhase::observed_period_display;
    ht_sess.score.emplace();
    ht_sess.score->left_goals = 2u;
    ht_sess.score->right_goals = 1u;
    captain::ClassicMatchStats stats{};
    story.observe_match_state(ht_sess, stats);
    CHECK(story.active() && story.story_flow().phase() == captain::StoryFlowPhase::halftime);
    const auto ht_ar = story.current_box_view(captain::ClassicLanguage::arabic);
    CHECK(ht_ar.right_to_left && ht_ar.waiting_for_choice && ht_ar.choice_labels.size() == 2u);
    story.skip_scene(); // Resume 2nd half cleanly
    CHECK(!story.active() && story.story_flow().phase() == captain::StoryFlowPhase::in_play);

    // Rival showdown on keeper presentation
    ht_sess.phase = captain::FieldSessionPhase::keeper_presentation_pending;
    story.observe_match_state(ht_sess, stats);
    CHECK(story.active() && story.story_flow().phase() == captain::StoryFlowPhase::rival_showdown);
    story.confirm();
    CHECK(!story.active() && story.story_flow().phase() == captain::StoryFlowPhase::in_play);

    // Post-match interactive choices (Won Stage 6 -> 4 choices -> Review Tactics / View Password / Next Stage -> 3-page arc_ending -> Stage 7)
    ht_sess.phase = captain::FieldSessionPhase::match_result_pending;
    story.observe_match_state(ht_sess, stats);
    CHECK(story.active() && story.story_flow().phase() == captain::StoryFlowPhase::post_match);
    const auto pm_en = story.current_box_view(captain::ClassicLanguage::english);
    CHECK(pm_en.waiting_for_choice && pm_en.choice_labels.size() == 4u);
    CHECK(pm_en.choice_actions[0] == captain::CampaignStoryChoiceAction::next_stage);
    CHECK(pm_en.choice_actions[1] == captain::CampaignStoryChoiceAction::review_tactics);
    CHECK(pm_en.choice_actions[2] == captain::CampaignStoryChoiceAction::view_campaign_password);
    CHECK(pm_en.choice_actions[3] == captain::CampaignStoryChoiceAction::retry_match);

    // Review Tactics via move_choice + confirm
    story.move_choice(1);
    story.confirm();
    CHECK(story.consume_last_dispatched_choice() == captain::CampaignStoryChoiceAction::review_tactics);
    CHECK(!story.current_box_view(captain::ClassicLanguage::english).extra_info_line.empty());

    // View Password via move_choice + confirm
    story.move_choice(1);
    story.confirm();
    CHECK(story.consume_last_dispatched_choice() == captain::CampaignStoryChoiceAction::view_campaign_password);
    CHECK(story.current_box_view(captain::ClassicLanguage::english).password_prompt_open);

    // Save CMSF snapshot <= 40B, corrupt a copy and verify atomic rollback (memcmp == 0), then restore valid snapshot
    const auto snap = story.export_story_flow_snapshot();
    static_assert(sizeof(snap) <= 40u, "CMSF snapshot must stay <= 40 bytes");
    auto bad = snap;
    bad.checksum_fnv1a ^= 0x12345678u;
    const auto before_bad = story.export_story_flow_snapshot();
    CHECK(!story.restore_story_flow_snapshot(bad));
    const auto after_bad = story.export_story_flow_snapshot();
    CHECK(std::memcmp(&before_bad, &after_bad, sizeof(snap)) == 0);

    // Next Stage on Stage 6 enters 3-page arc_ending then advances to Stage 7
    CHECK(story.select_story_flow_choice(captain::CampaignStoryChoiceAction::next_stage));
    CHECK(story.story_flow().phase() == captain::StoryFlowPhase::arc_ending);
    CHECK(story.current_box_view(captain::ClassicLanguage::english).page_count == 3u);
    story.confirm();
    CHECK(story.current_box_view(captain::ClassicLanguage::english).page_index == 1u);
    story.confirm();
    CHECK(story.current_box_view(captain::ClassicLanguage::english).page_index == 2u);
    story.confirm(); // Last page selects default Next Stage choice -> Stage 7!
    CHECK(story.story_flow().current_stage() == 7u);
    CHECK(story.restore_story_flow_snapshot(snap));
    CHECK(story.story_flow().current_stage() == 6u);
    CHECK(story.story_flow().phase() == captain::StoryFlowPhase::post_match);

    // Defeat retry flow (3 choices -> retry_match -> pre_match)
    CHECK(story.begin_campaign_stage(34u, false));
    CHECK(story.trigger_story_flow_post_match(0u, 2u, false));
    const auto loss_v = story.current_box_view(captain::ClassicLanguage::japanese);
    CHECK(loss_v.choice_labels.size() == 3u && loss_v.choice_actions[0] == captain::CampaignStoryChoiceAction::retry_match);
    story.confirm();
    CHECK(story.consume_last_dispatched_choice() == captain::CampaignStoryChoiceAction::retry_match);
    CHECK(story.story_flow().phase() == captain::StoryFlowPhase::pre_match && story.story_flow().current_stage() == 34u);
}

} // namespace

int main() {
    test_utf8_helpers();
    test_arabic_shaping_and_ligatures();
    test_bidi_visual_reordering();
    test_trilingual_lookup();
    test_pagination_and_typewriter_reveal();
    test_script_validation_and_json_roundtrip();
    test_cutscene_runner_playback_and_choices();
    test_skip_policies();
    test_binary_save_restore_and_atomic_errors();
    test_host_story_controller_rtl_and_triggers();
    test_story_portraits_rtl_mirror_and_screen_fx();
    test_sprint15_wave_b_long_ar_ja_en_wrap_shaping_and_pagination();
    test_sprint15_wave_d_34_stages_expressions_and_story_self_check();
    test_host_story_controller_live_34_stage_story_flow_and_cmsf_snapshot();

    if (g_failures > 0) {
        std::cerr << "classic_agy_story_dialogue_tests: " << g_failures
                  << " failure(s) out of " << g_assertions << " assertions.\n";
        return 1;
    }
    std::cout << "classic_agy_story_dialogue_tests: all " << g_assertions
              << " assertions passed across 14 test groups.\n";
    return 0;
}
