#include "captain/classic_campaign_story_catalog.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <new>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
std::atomic<bool> g_track_allocs{false};
std::atomic<std::size_t> g_alloc_count{0u};
} // namespace

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new(std::size_t size) {
    if (g_track_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1u, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0u ? 1u : size);
    if (!ptr) {
        throw std::bad_alloc();
    }
    return ptr;
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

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

void check_impl(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        fail_at(expr, line);
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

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

void test_stage_bounds_and_arcs() {
    using namespace captain;

    static_assert(kMinCampaignStoryStage == 1u, "min stage must be 1");
    static_assert(kMaxCampaignStoryStage == 34u, "max stage must be 34");
    static_assert(kTotalCampaignStoryStages == 34u, "total stages must be 34");
    static_assert(kBeatsPerCampaignStage == 8u, "8 beats per stage");
    static_assert(kTotalMilestoneScenes == 8u, "8 milestone scenes");
    CHECK(kMinCampaignStoryStage == 1u);
    CHECK(kMaxCampaignStoryStage == 34u);
    CHECK(kTotalCampaignStoryStages == 34u);
    CHECK(kBeatsPerCampaignStage == 8u);
    CHECK(kTotalMilestoneScenes == 8u);

    CHECK(!is_valid_campaign_stage(0u));
    CHECK(is_valid_campaign_stage(1u));
    CHECK(is_valid_campaign_stage(6u));
    CHECK(is_valid_campaign_stage(7u));
    CHECK(is_valid_campaign_stage(15u));
    CHECK(is_valid_campaign_stage(16u));
    CHECK(is_valid_campaign_stage(34u));
    CHECK(!is_valid_campaign_stage(35u));
    CHECK(!is_valid_campaign_stage(255u));

    for (std::uint8_t s = 1u; s <= 6u; ++s) {
        CHECK(campaign_arc_for_stage(s) == CampaignStoryArc::sao_paulo);
    }
    for (std::uint8_t s = 7u; s <= 15u; ++s) {
        CHECK(campaign_arc_for_stage(s) == CampaignStoryArc::japan_youth);
    }
    for (std::uint8_t s = 16u; s <= 34u; ++s) {
        CHECK(campaign_arc_for_stage(s) == CampaignStoryArc::world_youth);
    }

    CHECK_THROWS(campaign_arc_for_stage(0u));
    CHECK_THROWS(campaign_arc_for_stage(35u));
    CHECK_THROWS(campaign_arc_for_stage(200u));

    CHECK(query_campaign_stages_by_arc(CampaignStoryArc::sao_paulo).size() == 6u);
    CHECK(query_campaign_stages_by_arc(CampaignStoryArc::japan_youth).size() == 9u);
    CHECK(query_campaign_stages_by_arc(CampaignStoryArc::world_youth).size() == 19u);
}

void test_enum_roundtrips() {
    using namespace captain;

    CHECK(to_string(CampaignStoryArc::sao_paulo) == "sao_paulo");
    CHECK(to_string(CampaignStoryArc::japan_youth) == "japan_youth");
    CHECK(to_string(CampaignStoryArc::world_youth) == "world_youth");
    CHECK(parse_campaign_story_arc("sao_paulo") == CampaignStoryArc::sao_paulo);
    CHECK(parse_campaign_story_arc("japan_youth") == CampaignStoryArc::japan_youth);
    CHECK(parse_campaign_story_arc("world_youth") == CampaignStoryArc::world_youth);
    CHECK(!parse_campaign_story_arc("unknown").has_value());

    CHECK(to_string(StoryBeatKind::pre_match) == "pre_match");
    CHECK(to_string(StoryBeatKind::halftime) == "halftime");
    CHECK(to_string(StoryBeatKind::rival_showdown) == "rival_showdown");
    CHECK(to_string(StoryBeatKind::post_match) == "post_match");
    CHECK(parse_story_beat_kind("pre_match") == StoryBeatKind::pre_match);
    CHECK(parse_story_beat_kind("halftime") == StoryBeatKind::halftime);
    CHECK(parse_story_beat_kind("rival_showdown") == StoryBeatKind::rival_showdown);
    CHECK(parse_story_beat_kind("post_match") == StoryBeatKind::post_match);
    CHECK(!parse_story_beat_kind("epilogue").has_value());

    CHECK(to_string(StoryScoreCondition::any) == "any");
    CHECK(to_string(StoryScoreCondition::leading) == "leading");
    CHECK(to_string(StoryScoreCondition::tied) == "tied");
    CHECK(to_string(StoryScoreCondition::trailing) == "trailing");
    CHECK(to_string(StoryScoreCondition::victory) == "victory");
    CHECK(to_string(StoryScoreCondition::narrow_win) == "narrow_win");
    CHECK(to_string(StoryScoreCondition::defeat_retry) == "defeat_retry");
    CHECK(parse_story_score_condition("any") == StoryScoreCondition::any);
    CHECK(parse_story_score_condition("leading") == StoryScoreCondition::leading);
    CHECK(parse_story_score_condition("tied") == StoryScoreCondition::tied);
    CHECK(parse_story_score_condition("trailing") == StoryScoreCondition::trailing);
    CHECK(parse_story_score_condition("victory") == StoryScoreCondition::victory);
    CHECK(parse_story_score_condition("narrow_win") == StoryScoreCondition::narrow_win);
    CHECK(parse_story_score_condition("defeat_retry") == StoryScoreCondition::defeat_retry);
    CHECK(!parse_story_score_condition("draw").has_value());

    CHECK(to_string(StoryPortraitExpression::neutral) == "neutral");
    CHECK(to_string(StoryPortraitExpression::determined) == "determined");
    CHECK(to_string(StoryPortraitExpression::shocked) == "shocked");
    CHECK(to_string(StoryPortraitExpression::shouting) == "shouting");
    CHECK(to_string(StoryPortraitExpression::smiling) == "smiling");
    CHECK(to_string(StoryPortraitExpression::exhausted) == "exhausted");
    CHECK(parse_story_portrait_expression("neutral") == StoryPortraitExpression::neutral);
    CHECK(parse_story_portrait_expression("determined") == StoryPortraitExpression::determined);
    CHECK(parse_story_portrait_expression("shocked") == StoryPortraitExpression::shocked);
    CHECK(parse_story_portrait_expression("shouting") == StoryPortraitExpression::shouting);
    CHECK(parse_story_portrait_expression("smiling") == StoryPortraitExpression::smiling);
    CHECK(parse_story_portrait_expression("exhausted") == StoryPortraitExpression::exhausted);
    CHECK(!parse_story_portrait_expression("angry").has_value());
}

void test_conditional_resolution_and_coverage() {
    using namespace captain;

    CHECK(resolve_story_score_condition(StoryBeatKind::pre_match, 3u, 1u) == StoryScoreCondition::any);
    CHECK(resolve_story_score_condition(StoryBeatKind::rival_showdown, 0u, 2u) == StoryScoreCondition::any);
    CHECK(resolve_story_score_condition(StoryBeatKind::halftime, 2u, 0u) == StoryScoreCondition::leading);
    CHECK(resolve_story_score_condition(StoryBeatKind::halftime, 1u, 1u) == StoryScoreCondition::tied);
    CHECK(resolve_story_score_condition(StoryBeatKind::halftime, 0u, 1u) == StoryScoreCondition::trailing);
    CHECK(resolve_story_score_condition(StoryBeatKind::post_match, 3u, 1u) == StoryScoreCondition::victory);
    CHECK(resolve_story_score_condition(StoryBeatKind::post_match, 2u, 1u) == StoryScoreCondition::narrow_win);
    CHECK(resolve_story_score_condition(StoryBeatKind::post_match, 1u, 1u, true) == StoryScoreCondition::narrow_win);
    CHECK(resolve_story_score_condition(StoryBeatKind::post_match, 1u, 1u, false) == StoryScoreCondition::defeat_retry);
    CHECK(resolve_story_score_condition(StoryBeatKind::post_match, 0u, 2u) == StoryScoreCondition::defeat_retry);

    const auto& catalog = classic_campaign_story_catalog();
    CHECK(catalog.size() == 34u);

    std::set<std::string> seen_expressions;
    std::set<std::string> seen_beat_ids;
    std::set<std::string> seen_cue_ids;

    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        const auto& st = get_campaign_stage_story(s);
        const auto* ptr = find_campaign_stage_story(s);
        CHECK(ptr != nullptr);
        if (ptr != nullptr) {
            CHECK(ptr == &st);
        }
        CHECK(st.stage == s);
        CHECK(st.opponent_team_id == static_cast<std::uint8_t>(s + 2u));
        CHECK(st.arc == campaign_arc_for_stage(s));
        CHECK(!st.rival_ace_id.empty());

        const auto all_beats = query_campaign_story_beats(s);
        CHECK(all_beats.size() == 8u);
        CHECK(query_campaign_story_beats(s, StoryBeatKind::pre_match).size() == 1u);
        CHECK(query_campaign_story_beats(s, StoryBeatKind::halftime).size() == 3u);
        CHECK(query_campaign_story_beats(s, StoryBeatKind::rival_showdown).size() == 1u);
        CHECK(query_campaign_story_beats(s, StoryBeatKind::post_match).size() == 3u);

        // Verify resolve_campaign_story_beat for every score state on every stage.
        const auto& pre = resolve_campaign_story_beat(s, StoryBeatKind::pre_match, 0u, 0u);
        const auto& ht_lead = resolve_campaign_story_beat(s, StoryBeatKind::halftime, 2u, 0u);
        const auto& ht_tied = resolve_campaign_story_beat(s, StoryBeatKind::halftime, 1u, 1u);
        const auto& ht_trail = resolve_campaign_story_beat(s, StoryBeatKind::halftime, 0u, 2u);
        const auto& rival = resolve_campaign_story_beat(s, StoryBeatKind::rival_showdown, 1u, 1u);
        const auto& pm_win = resolve_campaign_story_beat(s, StoryBeatKind::post_match, 3u, 0u);
        const auto& pm_narrow = resolve_campaign_story_beat(s, StoryBeatKind::post_match, 2u, 1u);
        const auto& pm_pk_win = resolve_campaign_story_beat({s, StoryBeatKind::post_match, 1u, 1u, true});
        const auto& pm_loss = resolve_campaign_story_beat({s, StoryBeatKind::post_match, 0u, 2u, false});

        CHECK(pre.score_condition == StoryScoreCondition::any);
        CHECK(ht_lead.score_condition == StoryScoreCondition::leading);
        CHECK(ht_tied.score_condition == StoryScoreCondition::tied);
        CHECK(ht_trail.score_condition == StoryScoreCondition::trailing);
        CHECK(rival.score_condition == StoryScoreCondition::any);
        CHECK(pm_win.score_condition == StoryScoreCondition::victory);
        CHECK(pm_narrow.score_condition == StoryScoreCondition::narrow_win);
        CHECK(pm_pk_win.beat_id == pm_narrow.beat_id);
        CHECK(pm_loss.score_condition == StoryScoreCondition::defeat_retry);

        CHECK(ht_lead.text != ht_tied.text);
        CHECK(ht_tied.text != ht_trail.text);
        CHECK(ht_lead.text != ht_trail.text);
        CHECK(pm_win.text != pm_narrow.text);
        CHECK(pm_narrow.text != pm_loss.text);
        CHECK(pm_win.text != pm_loss.text);

        // Verify rival special cue per stage.
        const auto& cue = get_rival_special_cue(s);
        const auto* cue_ptr = find_rival_special_cue(s);
        CHECK(cue_ptr == &cue);
        CHECK(seen_cue_ids.insert(cue.cue_id).second);
        CHECK(!cue.trigger_move_key.empty());
        CHECK(!cue.speaker_id.empty());
        CHECK(measure_story_display_columns(cue.caption.en) <= kMaxSpecialCueDisplayColumns);
        CHECK(measure_story_display_columns(cue.caption.ar) <= kMaxSpecialCueDisplayColumns);
        CHECK(measure_story_display_columns(cue.caption.ja) <= kMaxSpecialCueDisplayColumns);
        seen_expressions.insert(std::string(to_string(cue.portrait_expression)));

        for (const auto& beat : all_beats) {
            CHECK(seen_beat_ids.insert(beat.beat_id).second);
            CHECK(!beat.bgm_theme.empty());
            CHECK(!beat.sfx_cue.empty());
            CHECK(beat.dwell_frames >= kMinStoryDwellFrames && beat.dwell_frames <= kMaxStoryDwellFrames);
            CHECK(measure_story_display_columns(beat.text.en) <= kMaxStoryBeatDisplayColumns);
            CHECK(measure_story_display_columns(beat.text.ar) <= kMaxStoryBeatDisplayColumns);
            CHECK(measure_story_display_columns(beat.text.ja) <= kMaxStoryBeatDisplayColumns);
            seen_expressions.insert(std::string(to_string(beat.portrait_expression)));
        }

        // Canonical single-beat finders remain compatible.
        CHECK(find_campaign_story_beat(s, StoryBeatKind::halftime) == &ht_tied);
        CHECK(find_campaign_story_beat(s, StoryBeatKind::post_match) == &pm_win);

        // Per-stage halftime tactical hint and next-stage teaser checks.
        const auto& hint = get_halftime_tactical_hint(s);
        const auto& teaser = get_next_stage_teaser(s);
        CHECK(hint == st.halftime_tactical_hint);
        CHECK(teaser == st.next_stage_teaser);
        CHECK(!hint.en.empty() && !hint.ar.empty() && !hint.ja.empty());
        CHECK(!teaser.en.empty() && !teaser.ar.empty() && !teaser.ja.empty());
        CHECK(measure_story_display_columns(hint.en) <= kMaxStoryBeatDisplayColumns);
        CHECK(measure_story_display_columns(hint.ar) <= kMaxStoryBeatDisplayColumns);
        CHECK(measure_story_display_columns(hint.ja) <= kMaxStoryBeatDisplayColumns);
        CHECK(measure_story_display_columns(teaser.en) <= kMaxStoryBeatDisplayColumns);
        CHECK(measure_story_display_columns(teaser.ar) <= kMaxStoryBeatDisplayColumns);
        CHECK(measure_story_display_columns(teaser.ja) <= kMaxStoryBeatDisplayColumns);
    }

    CHECK(seen_beat_ids.size() == 272u);
    CHECK(seen_cue_ids.size() == 34u);
    CHECK(seen_expressions.size() == 6u);

    // Display column measurements & RTL isolation checks.
    CHECK(measure_story_display_columns("ABC") == 3u);
    CHECK(measure_story_display_columns("\u2066" "10" "\u2069") == 2u);
    CHECK(measure_story_display_columns("大空翼") == 6u);
    CHECK_THROWS(measure_story_display_columns("\xFF"));

    CHECK(!is_story_language_rtl(ClassicLanguage::english));
    CHECK(is_story_language_rtl(ClassicLanguage::arabic));
    CHECK(!is_story_language_rtl(ClassicLanguage::japanese));

    const auto* st1_rival = find_campaign_story_beat(1u, StoryBeatKind::rival_showdown);
    CHECK(st1_rival != nullptr);
    if (st1_rival != nullptr) {
        CHECK(localized_story_text(st1_rival->text, ClassicLanguage::english) == st1_rival->text.en);
        CHECK(localized_story_text(st1_rival->text, ClassicLanguage::arabic) == st1_rival->text.ar);
        CHECK(localized_story_text(st1_rival->text, ClassicLanguage::japanese) == st1_rival->text.ja);
        CHECK(st1_rival->text.ar.find("\u2066" "10" "\u2069") != std::string::npos);
    }

    // Speaker queries & invalid stage rejections.
    CHECK(query_campaign_beats_by_speaker("tsubasa").size() >= 40u);
    CHECK(query_campaign_beats_by_speaker("").empty());
    CHECK(query_campaign_beats_by_speaker("nonexistent_player").empty());

    CHECK_THROWS(get_campaign_stage_story(0u));
    CHECK_THROWS(get_campaign_stage_story(35u));
    CHECK_THROWS(get_rival_special_cue(0u));
    CHECK_THROWS(get_rival_special_cue(35u));
    CHECK_THROWS(get_halftime_tactical_hint(0u));
    CHECK_THROWS(get_next_stage_teaser(35u));
    CHECK_THROWS(query_campaign_story_beats(0u));
    CHECK_THROWS(resolve_campaign_story_beat(0u, StoryBeatKind::halftime, 1u, 0u));
    CHECK_THROWS(resolve_campaign_story_beat(35u, StoryBeatKind::post_match, 2u, 1u));
    CHECK(find_campaign_stage_story(0u) == nullptr);
    CHECK(find_rival_special_cue(35u) == nullptr);
    CHECK(find_campaign_story_beat(0u, StoryBeatKind::pre_match) == nullptr);
    CHECK(find_campaign_story_beat(1u, StoryBeatKind::halftime, StoryScoreCondition::victory) == nullptr);
}

void test_validation_rejects_corrupt_catalogs() {
    using namespace captain;

    const auto valid = classic_campaign_story_catalog();
    validate_campaign_story_catalog(valid);

    // 1. Truncated catalog & stage/arc mismatch
    {
        auto bad = valid;
        bad.pop_back();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
        CHECK_THROWS(export_campaign_story_catalog_json(bad));
    }
    {
        auto bad = valid;
        bad[0].stage = 2u;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[6].arc = CampaignStoryArc::sao_paulo;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }

    // 2. Missing conditional beat slot & mismatched kind/score_condition
    {
        auto bad = valid;
        bad[3].beats.pop_back();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[2].beats[1].score_condition = StoryScoreCondition::victory;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[1].beats[0].beat_id = bad[0].beats[0].beat_id;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }

    // 3. Rival special cue validation & line-width budgets
    {
        auto bad = valid;
        bad[0].rival_special_cue.cue_id = bad[1].rival_special_cue.cue_id;
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].rival_special_cue.trigger_move_key.clear();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].rival_special_cue.caption.en = std::string(kMaxSpecialCueDisplayColumns + 1u, 'A');
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.en = std::string(kMaxStoryBeatDisplayColumns + 1u, 'A');
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }

    // 4. Empty or invalid trilingual content & unbalanced RTL isolates
    {
        auto bad = valid;
        bad[0].beats[0].text.en.clear();
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ar = "No Arabic script";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ar = "المرحلة 1 بدون عزل";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ar = "المرحلة \u20661 بدون إغلاق";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.ja = "English only in JA";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
    {
        auto bad = valid;
        bad[0].beats[0].text.en = "bad\xFFutf8";
        CHECK_THROWS(validate_campaign_story_catalog(bad));
    }
}

void test_milestone_scenes_and_player() {
    using namespace captain;

    const auto& scenes = classic_campaign_milestone_scenes();
    CHECK(scenes.size() == 8u);
    validate_campaign_milestone_scenes(scenes);

    for (std::uint8_t ms : {std::uint8_t{1u}, std::uint8_t{6u}, std::uint8_t{7u}, std::uint8_t{15u},
                            std::uint8_t{16u}, std::uint8_t{25u}, std::uint8_t{33u}, std::uint8_t{34u}}) {
        const auto* ptr = find_campaign_milestone_scene(ms);
        CHECK(ptr != nullptr);
        if (ptr != nullptr) {
            CHECK(&get_campaign_milestone_scene(ms) == ptr);
            CHECK(find_campaign_milestone_scene_by_id(ptr->scene_id) == ptr);
            CHECK(ptr->pages.size() >= 2u && ptr->pages.size() <= 4u);
            for (std::size_t i = 0u; i < ptr->pages.size(); ++i) {
                CHECK(!ptr->pages[i].bgm_theme.empty());
                CHECK(!ptr->pages[i].sfx_cue.empty());
                CHECK(ptr->pages[i].dwell_frames >= kMinStoryDwellFrames &&
                      ptr->pages[i].dwell_frames <= kMaxStoryDwellFrames);
            }
            for (std::size_t i = 1u; i < ptr->pages.size(); ++i) {
                CHECK(ptr->pages[i].text.en != ptr->pages[i - 1u].text.en);
                CHECK(ptr->pages[i].text.ar != ptr->pages[i - 1u].text.ar);
                CHECK(ptr->pages[i].text.ja != ptr->pages[i - 1u].text.ja);
            }
        }
    }

    CHECK(find_campaign_milestone_scene(2u) == nullptr);
    CHECK(find_campaign_milestone_scene(0u) == nullptr);
    CHECK(find_campaign_milestone_scene(35u) == nullptr);
    CHECK(find_campaign_milestone_scene_by_id("") == nullptr);
    CHECK_THROWS(get_campaign_milestone_scene(2u));

    ClassicCampaignScenePlayer player;
    CHECK(!player.active());
    CHECK(!player.advance_page());
    CHECK(!player.skip_scene());

    CHECK(player.start_scene(1u));
    CHECK(player.active());
    CHECK(!player.finished());
    CHECK(!player.skipped());
    CHECK(player.current_stage() == 1u);
    CHECK(player.page_count() == 3u);
    CHECK(player.current_page_index() == 0u);
    CHECK(player.current_page() != nullptr);
    CHECK(player.current_page_dwell_frames() >= kMinStoryDwellFrames);

    // Atomic rejection on missing milestone stage must preserve current player state.
    CHECK(!player.start_scene(2u));
    CHECK(player.active());
    CHECK(player.current_stage() == 1u);
    CHECK(player.current_page_index() == 0u);

    CHECK(player.advance_page());
    CHECK(player.current_page_index() == 1u);
    CHECK(player.advance_page());
    CHECK(player.current_page_index() == 2u);
    CHECK(!player.advance_page());
    CHECK(!player.active());
    CHECK(player.finished());
    CHECK(!player.skipped());
    CHECK(player.current_page() == nullptr);

    CHECK(player.start_scene_by_id("milestone_stage_34_world_champions"));
    CHECK(player.active());
    CHECK(player.current_stage() == 34u);
    CHECK(player.page_count() == 4u);
    CHECK(player.skip_scene());
    CHECK(player.finished());
    CHECK(player.skipped());
    CHECK(!player.active());

    player.reset();
    CHECK(!player.active());
    CHECK(!player.finished());
    CHECK(!player.skipped());
    CHECK(player.current_stage() == 0u);
    CHECK(player.page_count() == 0u);
    CHECK(player.current_page_dwell_frames() == 0u);
}

void test_zero_alloc_hot_paths() {
    using namespace captain;

    // Warm up immutable catalogs prior to zero-alloc check.
    CHECK(classic_campaign_story_catalog().size() == 34u);
    CHECK(classic_campaign_milestone_scenes().size() == 8u);

    ClassicCampaignScenePlayer player;
    g_alloc_count.store(0u, std::memory_order_relaxed);
    g_track_allocs.store(true, std::memory_order_relaxed);

    for (std::uint8_t ms : {std::uint8_t{1u}, std::uint8_t{6u}, std::uint8_t{16u}, std::uint8_t{34u}}) {
        const bool started = player.start_scene(ms);
        const std::uint16_t dw = player.current_page_dwell_frames();
        const bool adv1 = player.advance_page();
        const bool skipped = player.skip_scene();
        if (!started || dw < kMinStoryDwellFrames || !adv1 || !skipped) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }
    }

    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        const auto& pre = resolve_campaign_story_beat(s, StoryBeatKind::pre_match, 0u, 0u);
        const auto& ht_l = resolve_campaign_story_beat(s, StoryBeatKind::halftime, 2u, 0u);
        const auto& ht_t = resolve_campaign_story_beat(s, StoryBeatKind::halftime, 1u, 1u);
        const auto& ht_b = resolve_campaign_story_beat(s, StoryBeatKind::halftime, 0u, 2u);
        const auto& riv = resolve_campaign_story_beat(s, StoryBeatKind::rival_showdown, 0u, 0u);
        const auto& pm_v = resolve_campaign_story_beat(s, StoryBeatKind::post_match, 3u, 0u);
        const auto& pm_n = resolve_campaign_story_beat(s, StoryBeatKind::post_match, 2u, 1u);
        const auto& pm_d = resolve_campaign_story_beat(s, StoryBeatKind::post_match, 0u, 2u);
        if (pre.beat_id.empty() || ht_l.beat_id.empty() || ht_t.beat_id.empty() ||
            ht_b.beat_id.empty() || riv.beat_id.empty() || pm_v.beat_id.empty() ||
            pm_n.beat_id.empty() || pm_d.beat_id.empty()) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }
    }

    g_track_allocs.store(false, std::memory_order_relaxed);
    CHECK(g_alloc_count.load(std::memory_order_relaxed) == 0u);
}

void test_mod_kit_story_template_roundtrip() {
    using namespace captain;

    CHECK_THROWS(export_mod_kit_story_template_json(0u, 1u));
    CHECK_THROWS(export_mod_kit_story_template_json(1u, 35u));
    CHECK_THROWS(export_mod_kit_story_template_json(10u, 5u));

    const std::string tpl_act1 = export_mod_kit_story_template_json(1u, 6u);
    const std::string tpl_act1_b = export_mod_kit_story_template_json(1u, 6u);
    CHECK(tpl_act1 == tpl_act1_b);
    const auto parsed_act1 = parse_campaign_story_override_json(tpl_act1);
    CHECK(parsed_act1.pack_id == "mod_kit_story_template_01_06");
    CHECK(parsed_act1.overrides.size() == 6u * 8u);

    const std::string tpl_all = export_mod_kit_story_template_json(1u, 34u);
    const auto parsed_all = parse_campaign_story_override_json(tpl_all);
    CHECK(parsed_all.pack_id == "mod_kit_story_template_01_34");
    CHECK(parsed_all.overrides.size() == 34u * 8u);

    // Round-trip resolution preserves audio/dwell & trilingual fields identically.
    const auto& orig = resolve_campaign_story_beat(34u, StoryBeatKind::post_match, 3u, 0u);
    const auto roundtrip = resolve_campaign_beat_with_override(
        {34u, StoryBeatKind::post_match, 3u, 0u, false}, &parsed_all);
    CHECK(roundtrip.beat_id == orig.beat_id);
    CHECK(roundtrip.bgm_theme == orig.bgm_theme);
    CHECK(roundtrip.sfx_cue == orig.sfx_cue);
    CHECK(roundtrip.dwell_frames == orig.dwell_frames);
    CHECK(roundtrip.text == orig.text);
}

void test_custom_story_pack_override_fallback() {
    using namespace captain;

    const auto& base_ht = resolve_campaign_story_beat(6u, StoryBeatKind::halftime, 2u, 0u);

    // Empty / nullptr pack returns exact built-in beat.
    const auto passthrough1 = resolve_campaign_beat_with_override(
        {6u, StoryBeatKind::halftime, 2u, 0u, false}, nullptr);
    const auto passthrough2 = resolve_campaign_beat_with_override(
        6u, StoryBeatKind::halftime, 2u, 0u, false, "");
    CHECK(passthrough1.beat_id == base_ht.beat_id);
    CHECK(passthrough1.text == base_ht.text);
    CHECK(passthrough2.text == base_ht.text);

    // Partial EN-only override preserves built-in AR & JA text cleanly.
    const std::string partial_json =
        R"({"pack_id":"custom_en_only","overrides":[{"beat_id":"stage_06_halftime_leading","portrait_expression":"smiling","text":{"en":"Custom Rio Final lead speech!","ar":"","ja":""}}]})";
    const auto merged = resolve_campaign_beat_with_override(
        6u, StoryBeatKind::halftime, 2u, 0u, false, partial_json);
    CHECK(merged.beat_id == base_ht.beat_id);
    CHECK(merged.portrait_expression == StoryPortraitExpression::smiling);
    CHECK(merged.text.en == "Custom Rio Final lead speech!");
    CHECK(merged.text.ar == base_ht.text.ar);
    CHECK(merged.text.ja == base_ht.text.ja);

    // Unsafe AR (un-isolated digit) & non-JA overrides safely fall back to built-in AR/JA!
    const std::string bad_lang_json =
        R"({"overrides":[{"stage":1,"kind":"pre_match","score_condition":"any","text":{"en":"Stage 1 custom EN","ar":"المرحلة 1 بدون عزل","ja":"Not Japanese"}}]})";
    const auto& base_s1 = resolve_campaign_story_beat(1u, StoryBeatKind::pre_match, 0u, 0u);
    const auto safe_fallback = resolve_campaign_beat_with_override(
        1u, StoryBeatKind::pre_match, 0u, 0u, false, bad_lang_json);
    CHECK(safe_fallback.text.en == "Stage 1 custom EN");
    CHECK(safe_fallback.text.ar == base_s1.text.ar);
    CHECK(safe_fallback.text.ja == base_s1.text.ja);

    // story_pack.json scenes[] schema compatibility check.
    const std::string story_pack_json =
        R"({"format_version":1,"script_id":"mod_story","scenes":[{"scene_id":"stage_34_post_match_victory","lines":[{"left_portrait":{"portrait_id":"tsubasa","expression":"smiling"},"speaker":{"en":"Tsubasa","ar":"تسوباسا","ja":"翼"},"body":{"en":"Champions via mod pack!","ar":"أبطال العالم عبر الحزمة!","ja":"モッド版で世界一だ！"}}]}]})";
    const auto mod_final = resolve_campaign_beat_with_override(
        34u, StoryBeatKind::post_match, 3u, 1u, false, story_pack_json);
    CHECK(mod_final.text.en == "Champions via mod pack!");
    CHECK(mod_final.text.ar == "أبطال العالم عبر الحزمة!");
    CHECK(mod_final.text.ja == "モッド版で世界一だ！");

    // Malformed JSON falls back to built-in cleanly on resolve, while parser rejects strictly.
    const auto corrupt_fallback = resolve_campaign_beat_with_override(
        34u, StoryBeatKind::post_match, 3u, 1u, false, "{bad_json");
    CHECK(corrupt_fallback.text == resolve_campaign_story_beat(34u, StoryBeatKind::post_match, 3u, 1u).text);
    CHECK_THROWS(parse_campaign_story_override_json("{bad_json"));
    CHECK_THROWS(parse_campaign_story_override_json(R"({"overrides":[{"stage":99}]})"));
    CHECK_THROWS(resolve_campaign_beat_with_override(0u, StoryBeatKind::pre_match, 0u, 0u, false, ""));
}

void test_json_export_determinism() {
    using namespace captain;

    const std::string json1 = export_campaign_story_catalog_json();
    const std::string json2 = export_campaign_story_catalog_json();

    CHECK(!json1.empty());
    CHECK(json1 == json2);
    CHECK(json1.rfind("{\"schema_version\":4,\"catalog_id\":\"classic_campaign_story_34_stages\",\"total_stages\":34,\"stages\":[", 0) == 0);
    CHECK(json1.size() > 70000u);
    CHECK(json1.substr(json1.size() - 2u) == "]}");

    for (unsigned s = 1u; s <= 34u; ++s) {
        const std::string marker = "\"stage\":" + std::to_string(s) + ",";
        CHECK(json1.find(marker) != std::string::npos);
    }
    for (const char* cond : {"any", "leading", "tied", "trailing", "victory", "narrow_win", "defeat_retry"}) {
        const std::string marker = std::string("\"score_condition\":\"") + cond + "\"";
        CHECK(json1.find(marker) != std::string::npos);
    }
    for (const char* expr : {"neutral", "determined", "shocked", "shouting", "smiling", "exhausted"}) {
        const std::string marker = std::string("\"portrait_expression\":\"") + expr + "\"";
        CHECK(json1.find(marker) != std::string::npos);
    }
    CHECK(json1.find("\"rival_special_cue\":{") != std::string::npos);
    CHECK(json1.find("\"halftime_tactical_hint\":{") != std::string::npos);
    CHECK(json1.find("\"next_stage_teaser\":{") != std::string::npos);
    CHECK(json1.find("\"milestone_scenes\":[") != std::string::npos);
    CHECK(json1.find("\"bgm_theme\":") != std::string::npos);
    CHECK(json1.find("\"sfx_cue\":") != std::string::npos);
    CHECK(json1.find("\"dwell_frames\":") != std::string::npos);
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--export-json") {
        std::cout << captain::export_campaign_story_catalog_json() << '\n';
        return 0;
    }
    if (argc >= 4 && std::string_view(argv[1]) == "--export-template") {
        const unsigned start_s = static_cast<unsigned>(std::strtoul(argv[2], nullptr, 10));
        const unsigned end_s = static_cast<unsigned>(std::strtoul(argv[3], nullptr, 10));
        std::cout << captain::export_mod_kit_story_template_json(
                         static_cast<std::uint8_t>(start_s),
                         static_cast<std::uint8_t>(end_s))
                  << '\n';
        return 0;
    }

    test_stage_bounds_and_arcs();
    test_enum_roundtrips();
    test_conditional_resolution_and_coverage();
    test_milestone_scenes_and_player();
    test_zero_alloc_hot_paths();
    test_mod_kit_story_template_roundtrip();
    test_custom_story_pack_override_fallback();
    test_validation_rejects_corrupt_catalogs();
    test_json_export_determinism();

    if (g_failures != 0) {
        std::cerr << "FAILED: " << g_failures << " / " << g_assertions << " assertions\n";
        return 1;
    }
    std::cout << "PASS: classic_campaign_story_catalog_tests (" << g_assertions << " assertions, 34 stages)\n";
    return 0;
}
