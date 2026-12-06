#include "captain/classic_story_flow_bridge.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
#include <string>
#include <string_view>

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

void test_full_stage_lifecycle_and_languages() {
    using namespace captain;

    CHECK(to_string(StoryFlowPhase::idle) == "idle");
    CHECK(to_string(StoryFlowPhase::milestone_intro) == "milestone_intro");
    CHECK(to_string(StoryFlowPhase::pre_match) == "pre_match");
    CHECK(to_string(StoryFlowPhase::in_play) == "in_play");
    CHECK(to_string(StoryFlowPhase::halftime) == "halftime");
    CHECK(to_string(StoryFlowPhase::rival_showdown) == "rival_showdown");
    CHECK(to_string(StoryFlowPhase::post_match) == "post_match");
    CHECK(to_string(StoryFlowPhase::completed) == "completed");
    CHECK(to_string(StoryFlowPhase::arc_ending) == "arc_ending");

    ClassicStoryFlowController ctrl;
    CHECK(ctrl.phase() == StoryFlowPhase::idle);
    CHECK(ctrl.current_stage() == 0u);
    CHECK(!ctrl.current_view().active);

    // Stage 1 has a 3-page milestone intro.
    CHECK(ctrl.begin_stage(1u, true));
    CHECK(ctrl.phase() == StoryFlowPhase::milestone_intro);

    // Invalid stage rejections must preserve current active state atomically.
    CHECK(!ctrl.begin_stage(0u, true));
    CHECK(!ctrl.begin_stage(35u, true));
    CHECK(ctrl.phase() == StoryFlowPhase::milestone_intro);
    CHECK(ctrl.current_stage() == 1u);

    auto v = ctrl.current_view();
    CHECK(v.active);
    CHECK(v.has_milestone_pages);
    CHECK(v.page_count == 3u);
    CHECK(v.page_index == 0u);
    CHECK(!v.bgm_theme.empty());
    CHECK(!v.sfx_cue.empty());
    CHECK(v.dwell_frames_total >= kMinStoryDwellFrames);

    // Language switch across EN / AR(RTL) / JA.
    ctrl.set_language(ClassicLanguage::arabic);
    const auto v_ar = ctrl.current_view();
    CHECK(v_ar.right_to_left);
    CHECK(v_ar.dialogue_text != v.dialogue_text);
    ctrl.set_language(ClassicLanguage::japanese);
    const auto v_ja = ctrl.current_view();
    CHECK(!v_ja.right_to_left);
    CHECK(v_ja.dialogue_text != v.dialogue_text);
    ctrl.set_language(ClassicLanguage::english);

    // Auto-advance dwell frames across page 0 -> page 1 -> page 2 -> pre_match.
    for (std::size_t p = 0u; p < 3u; ++p) {
        const auto cur = ctrl.current_view();
        CHECK(cur.phase == StoryFlowPhase::milestone_intro);
        CHECK(cur.page_index == p);
        for (std::uint16_t f = 1u; f < cur.dwell_frames_total; ++f) {
            CHECK(!ctrl.tick_frame());
        }
        CHECK(ctrl.tick_frame());
    }

    CHECK(ctrl.phase() == StoryFlowPhase::pre_match);
    v = ctrl.current_view();
    CHECK(v.active);
    CHECK(v.sfx_cue == "whistle_short");
    CHECK(!v.bgm_theme.empty());

    // Advance from pre_match into in_play.
    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::in_play);
    CHECK(!ctrl.current_view().active);

    // Halftime conditional branches (leading, tied, trailing) + tactical hint.
    CHECK(ctrl.trigger_halftime(2u, 0u));
    v = ctrl.current_view();
    CHECK(v.phase == StoryFlowPhase::halftime);
    CHECK(v.score_condition == StoryScoreCondition::leading);
    CHECK(v.has_tactical_hint);
    CHECK(!v.tactical_hint.empty());

    CHECK(ctrl.trigger_halftime(1u, 1u));
    CHECK(ctrl.current_view().score_condition == StoryScoreCondition::tied);

    CHECK(ctrl.trigger_halftime(0u, 2u));
    CHECK(ctrl.current_view().score_condition == StoryScoreCondition::trailing);
    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::in_play);

    // Rival showdown + rival_special_cue.
    CHECK(ctrl.trigger_rival_showdown(true));
    v = ctrl.current_view();
    CHECK(v.phase == StoryFlowPhase::rival_showdown);
    CHECK(v.has_special_cue);
    CHECK(!v.special_cue_id.empty());
    CHECK(!v.special_cue_move_key.empty());
    CHECK(!v.special_cue_caption.empty());
    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::in_play);

    // Post-match outcome branches + next_stage_teaser.
    CHECK(ctrl.trigger_post_match(3u, 0u, false));
    v = ctrl.current_view();
    CHECK(v.phase == StoryFlowPhase::post_match);
    CHECK(v.score_condition == StoryScoreCondition::victory);
    CHECK(v.has_next_stage_teaser);
    CHECK(!v.next_stage_teaser.empty());

    CHECK(ctrl.trigger_post_match(2u, 1u, false));
    CHECK(ctrl.current_view().score_condition == StoryScoreCondition::narrow_win);

    CHECK(ctrl.trigger_post_match(1u, 1u, true));
    CHECK(ctrl.current_view().score_condition == StoryScoreCondition::narrow_win);

    CHECK(ctrl.trigger_post_match(0u, 2u, false));
    CHECK(ctrl.current_view().score_condition == StoryScoreCondition::defeat_retry);

    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::completed);
}

void test_arc_ending_sequences_and_skip() {
    using namespace captain;

    CHECK(has_campaign_arc_ending(6u));
    CHECK(has_campaign_arc_ending(15u));
    CHECK(has_campaign_arc_ending(34u));
    CHECK(!has_campaign_arc_ending(1u));
    CHECK(!has_campaign_arc_ending(0u));
    CHECK(!has_campaign_arc_ending(35u));

    CHECK(campaign_arc_ending_page_count(6u) == 3u);
    CHECK(campaign_arc_ending_page_count(15u) == 3u);
    CHECK(campaign_arc_ending_page_count(34u) == 4u);

    ClassicStoryFlowController ctrl;

    // Winning Stage 6 enters 3-page Rio Cup Arc Ending epilogue after post_match.
    CHECK(ctrl.begin_stage(6u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.trigger_post_match(2u, 1u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::arc_ending);
    for (std::size_t p = 0u; p < 3u; ++p) {
        ctrl.set_language(ClassicLanguage::english);
        const auto ven = ctrl.current_view();
        CHECK(ven.has_arc_ending);
        CHECK(ven.page_index == p);
        CHECK(ven.page_count == 3u);
        CHECK(!ven.dialogue_text.empty());
        ctrl.set_language(ClassicLanguage::arabic);
        const auto var = ctrl.current_view();
        CHECK(var.right_to_left && !var.dialogue_text.empty());
        ctrl.set_language(ClassicLanguage::japanese);
        const auto vja = ctrl.current_view();
        CHECK(!vja.dialogue_text.empty());
        CHECK(ctrl.advance());
    }
    CHECK(ctrl.phase() == StoryFlowPhase::completed);

    // Losing Stage 6 skips arc_ending and goes straight to completed.
    CHECK(ctrl.begin_stage(6u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.trigger_post_match(0u, 2u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::completed);

    // Stage 15 narrow_win enters arc_ending and supports skip().
    CHECK(ctrl.begin_stage(15u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.trigger_post_match(1u, 1u, true));
    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::arc_ending);
    CHECK(ctrl.skip());
    CHECK(ctrl.phase() == StoryFlowPhase::completed);

    // Stage 34 victory enters 4-page World Youth Finale Epilogue.
    ctrl.set_auto_advance(false);
    CHECK(ctrl.begin_stage(34u, true));
    CHECK(ctrl.phase() == StoryFlowPhase::milestone_intro);
    CHECK(!ctrl.tick_frame());
    CHECK(ctrl.skip()); // milestone -> pre_match
    CHECK(ctrl.skip()); // pre_match -> in_play
    CHECK(ctrl.trigger_post_match(4u, 2u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.phase() == StoryFlowPhase::arc_ending);
    CHECK(ctrl.current_view().page_count == 4u);
    for (int i = 0; i < 4; ++i) {
        CHECK(ctrl.advance());
    }
    CHECK(ctrl.phase() == StoryFlowPhase::completed);
}

void test_pod_snapshot_save_restore_and_atomic_rollback() {
    using namespace captain;

    static_assert(std::is_trivially_copyable_v<ClassicStoryFlowSnapshot>, "Snapshot must be POD");
    static_assert(sizeof(ClassicStoryFlowSnapshot) <= 40u, "Snapshot <= 40 bytes");

    ClassicStoryFlowController src;
    ClassicStoryFlowController dst;

    // 1. Idle snapshot roundtrip.
    const auto idle_snap = src.export_snapshot();
    CHECK(dst.restore_snapshot(idle_snap));
    CHECK(dst.phase() == StoryFlowPhase::idle);

    // 2. Milestone intro mid-page snapshot in Japanese.
    src.set_language(ClassicLanguage::japanese);
    src.set_auto_advance(false);
    CHECK(src.begin_stage(16u, true));
    CHECK(src.advance()); // page 1
    const auto ms_snap = src.export_snapshot();
    CHECK(dst.restore_snapshot(ms_snap));
    CHECK(dst.phase() == StoryFlowPhase::milestone_intro);
    CHECK(dst.current_stage() == 16u);
    CHECK(dst.language() == ClassicLanguage::japanese);
    CHECK(!dst.auto_advance());
    CHECK(dst.current_view().page_index == 1u);
    CHECK(dst.current_view().dialogue_text == src.current_view().dialogue_text);

    // 3. Atomic invalid-snapshot rejection checks (`memcmp == 0` on snapshot before vs after).
    const auto before_fail = dst.export_snapshot();
    {
        auto bad_magic = ms_snap;
        bad_magic.magic ^= 1u;
        CHECK(!dst.restore_snapshot(bad_magic));
    }
    {
        auto bad_crc = ms_snap;
        bad_crc.checksum_fnv1a ^= 0xFFULL;
        CHECK(!dst.restore_snapshot(bad_crc));
    }
    {
        auto bad_stage = ms_snap;
        bad_stage.stage = 35u;
        CHECK(!dst.restore_snapshot(bad_stage));
    }
    {
        auto bad_dwell = ms_snap;
        bad_dwell.dwell_remaining = static_cast<std::uint16_t>(bad_dwell.dwell_total + 1u);
        CHECK(!dst.restore_snapshot(bad_dwell));
    }
    {
        auto bad_custom = ms_snap;
        bad_custom.flags |= (1u << 3u);
        CHECK(!dst.restore_snapshot(bad_custom));
    }
    const auto after_fail = dst.export_snapshot();
    CHECK(std::memcmp(&before_fail, &after_fail, sizeof(ClassicStoryFlowSnapshot)) == 0);

    // 4. Snapshot with active custom override pack + Stage 34 arc ending page 2 in Arabic RTL.
    const std::string valid_override =
        R"({"pack_id":"snap_mod","overrides":[{"beat_id":"stage_34_post_match_victory","text":{"en":"Custom World Champ!","ar":"","ja":""}}]})";
    CHECK(src.attach_custom_story_pack_json(valid_override));
    src.set_language(ClassicLanguage::arabic);
    CHECK(src.begin_stage(34u, false));
    CHECK(src.advance());
    CHECK(src.trigger_post_match(3u, 1u, false));
    CHECK(src.advance()); // enters arc_ending page 0
    CHECK(src.advance()); // page 1
    CHECK(src.advance()); // page 2
    const auto arc_snap = src.export_snapshot();

    // Must fail atomically when dst lacks the custom override pack.
    CHECK(!dst.restore_snapshot(arc_snap));
    const auto after_custom_fail = dst.export_snapshot();
    CHECK(std::memcmp(&before_fail, &after_custom_fail, sizeof(ClassicStoryFlowSnapshot)) == 0);

    // Succeeds identically once dst loads the same override pack.
    CHECK(dst.attach_custom_story_pack_json(valid_override));
    CHECK(dst.restore_snapshot(arc_snap));
    CHECK(dst.phase() == StoryFlowPhase::arc_ending);
    CHECK(dst.current_stage() == 34u);
    CHECK(dst.language() == ClassicLanguage::arabic);
    CHECK(dst.current_view().page_index == 2u);
    CHECK(dst.current_view().dialogue_text == src.current_view().dialogue_text);
}

void test_custom_override_attachment_and_atomic_rollback() {
    using namespace captain;

    ClassicStoryFlowController ctrl;
    std::string err;

    CHECK(!ctrl.attach_custom_story_pack_json("{broken", &err));
    CHECK(!err.empty());
    CHECK(!ctrl.has_custom_story_pack());

    const std::string valid_override =
        R"({"pack_id":"bridge_mod_test","overrides":[{"beat_id":"stage_06_post_match_victory","portrait_expression":"smiling","bgm_theme":"victory_fanfare","sfx_cue":"trophy_fanfare","dwell_frames":240,"text":{"en":"Bridge Mod Victory!","ar":"","ja":""}}]})";
    CHECK(ctrl.attach_custom_story_pack_json(valid_override, &err));
    CHECK(err.empty());
    CHECK(ctrl.has_custom_story_pack());
    CHECK(ctrl.custom_pack_id() == "bridge_mod_test");
    CHECK(ctrl.cached_override_count() == 1u);

    CHECK(!ctrl.attach_custom_story_pack_json(R"({"overrides":[{"stage":99}]})", &err));
    CHECK(!err.empty());
    CHECK(ctrl.has_custom_story_pack());
    CHECK(ctrl.custom_pack_id() == "bridge_mod_test");

    const auto& builtin_s6 = resolve_campaign_story_beat(6u, StoryBeatKind::post_match, 3u, 0u);
    CHECK(ctrl.begin_stage(6u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.trigger_post_match(3u, 0u, false));

    ctrl.set_language(ClassicLanguage::english);
    CHECK(ctrl.current_view().dialogue_text == "Bridge Mod Victory!");
    ctrl.set_language(ClassicLanguage::arabic);
    CHECK(ctrl.current_view().dialogue_text == builtin_s6.text.ar);
    ctrl.set_language(ClassicLanguage::japanese);
    CHECK(ctrl.current_view().dialogue_text == builtin_s6.text.ja);

    ctrl.clear_custom_story_pack();
    CHECK(!ctrl.has_custom_story_pack());
    ctrl.set_language(ClassicLanguage::english);
    CHECK(ctrl.current_view().dialogue_text == builtin_s6.text.en);
}

void test_zero_alloc_34_stage_marathon_with_snapshots() {
    using namespace captain;

    CHECK(classic_campaign_story_catalog().size() == 34u);
    CHECK(classic_campaign_milestone_scenes().size() == 8u);

    ClassicStoryFlowController ctrl;
    ClassicStoryFlowController resume_ctrl;
    const std::string tpl_1_6 = export_mod_kit_story_template_json(1u, 6u);
    CHECK(ctrl.attach_custom_story_pack_json(tpl_1_6));
    CHECK(resume_ctrl.attach_custom_story_pack_json(tpl_1_6));

    g_alloc_count.store(0u, std::memory_order_relaxed);
    g_track_allocs.store(true, std::memory_order_relaxed);

    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        if (!ctrl.begin_stage(s, true)) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }
        // Snapshot & restore mid-intro or pre_match cleanly with zero allocs.
        const auto mid_intro_snap = ctrl.export_snapshot();
        if (!resume_ctrl.restore_snapshot(mid_intro_snap)) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }

        for (int guard = 0; guard < 16 && ctrl.phase() != StoryFlowPhase::in_play; ++guard) {
            const auto v = ctrl.current_view();
            if (!v.active || v.dialogue_text.empty()) {
                g_track_allocs.store(false, std::memory_order_relaxed);
                CHECK(false);
            }
            for (std::uint16_t f = 0u; f < 365u; ++f) {
                if (ctrl.tick_frame()) {
                    break;
                }
            }
        }

        (void)ctrl.trigger_halftime(2u, 0u);
        (void)ctrl.current_view();
        (void)ctrl.trigger_halftime(1u, 1u);
        (void)ctrl.current_view();
        (void)ctrl.trigger_halftime(0u, 2u);
        const auto ht_snap = ctrl.export_snapshot();
        if (!resume_ctrl.restore_snapshot(ht_snap)) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }
        ctrl.set_language(ClassicLanguage::arabic);
        (void)ctrl.current_view();
        ctrl.set_language(ClassicLanguage::japanese);
        (void)ctrl.current_view();
        ctrl.set_language(ClassicLanguage::english);
        (void)ctrl.advance();

        (void)ctrl.trigger_rival_showdown(true);
        (void)ctrl.current_view();
        (void)ctrl.skip();

        (void)ctrl.trigger_post_match(3u, 0u, false);
        (void)ctrl.current_view();
        for (int guard = 0; guard < 8 && ctrl.phase() != StoryFlowPhase::completed; ++guard) {
            (void)ctrl.current_view();
            (void)ctrl.advance();
        }
        if (ctrl.phase() != StoryFlowPhase::completed) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }
    }

    g_track_allocs.store(false, std::memory_order_relaxed);
    CHECK(g_alloc_count.load(std::memory_order_relaxed) == 0u);
}

} // namespace

int main() {
    test_full_stage_lifecycle_and_languages();
    test_arc_ending_sequences_and_skip();
    test_pod_snapshot_save_restore_and_atomic_rollback();
    test_custom_override_attachment_and_atomic_rollback();
    test_zero_alloc_34_stage_marathon_with_snapshots();

    if (g_failures != 0) {
        std::cerr << "FAILED: " << g_failures << " / " << g_assertions << " assertions\n";
        return 1;
    }
    std::cout << "PASS: classic_story_flow_bridge_tests (" << g_assertions << " assertions, 34 stages, allocs=0)\n";
    return 0;
}
