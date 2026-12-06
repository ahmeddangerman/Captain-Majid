#include "captain/classic_story_flow_bridge.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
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

void test_skip_and_auto_advance_toggle() {
    using namespace captain;

    ClassicStoryFlowController ctrl;
    ctrl.set_auto_advance(false);
    CHECK(!ctrl.auto_advance());

    CHECK(ctrl.begin_stage(34u, true));
    CHECK(ctrl.phase() == StoryFlowPhase::milestone_intro);
    // With auto-advance disabled, tick_frame never consumes or transitions.
    CHECK(!ctrl.tick_frame());
    CHECK(ctrl.current_view().page_index == 0u);

    // Skip milestone -> pre_match, then skip pre_match -> in_play.
    CHECK(ctrl.skip());
    CHECK(ctrl.phase() == StoryFlowPhase::pre_match);
    CHECK(ctrl.current_view().skipped);
    CHECK(ctrl.skip());
    CHECK(ctrl.phase() == StoryFlowPhase::in_play);

    // Skip post_match -> completed.
    CHECK(ctrl.trigger_post_match(3u, 2u, false));
    CHECK(ctrl.skip());
    CHECK(ctrl.phase() == StoryFlowPhase::completed);

    ctrl.reset();
    CHECK(ctrl.phase() == StoryFlowPhase::idle);
    CHECK(ctrl.current_stage() == 0u);
}

void test_custom_override_attachment_and_atomic_rollback() {
    using namespace captain;

    ClassicStoryFlowController ctrl;
    std::string err;

    // Invalid attachment leaves controller clean.
    CHECK(!ctrl.attach_custom_story_pack_json("{broken", &err));
    CHECK(!err.empty());
    CHECK(!ctrl.has_custom_story_pack());

    // Valid partial EN-only override attaches cleanly.
    const std::string valid_override =
        R"({"pack_id":"bridge_mod_test","overrides":[{"beat_id":"stage_06_post_match_victory","portrait_expression":"smiling","bgm_theme":"victory_fanfare","sfx_cue":"trophy_fanfare","dwell_frames":240,"text":{"en":"Bridge Mod Victory!","ar":"","ja":""}}]})";
    CHECK(ctrl.attach_custom_story_pack_json(valid_override, &err));
    CHECK(err.empty());
    CHECK(ctrl.has_custom_story_pack());
    CHECK(ctrl.custom_pack_id() == "bridge_mod_test");
    CHECK(ctrl.cached_override_count() == 1u);

    // Subsequent corrupt override must roll back atomically without clearing valid_override!
    CHECK(!ctrl.attach_custom_story_pack_json(R"({"overrides":[{"stage":99}]})", &err));
    CHECK(!err.empty());
    CHECK(ctrl.has_custom_story_pack());
    CHECK(ctrl.custom_pack_id() == "bridge_mod_test");
    CHECK(ctrl.cached_override_count() == 1u);

    // Verify overridden EN text + preserved built-in AR/JA fallback on stage 6 post_match victory.
    const auto& builtin_s6 = resolve_campaign_story_beat(6u, StoryBeatKind::post_match, 3u, 0u);
    CHECK(ctrl.begin_stage(6u, false));
    CHECK(ctrl.advance());
    CHECK(ctrl.trigger_post_match(3u, 0u, false));

    ctrl.set_language(ClassicLanguage::english);
    CHECK(ctrl.current_view().dialogue_text == "Bridge Mod Victory!");
    CHECK(ctrl.current_view().dwell_frames_total == 240u);
    ctrl.set_language(ClassicLanguage::arabic);
    CHECK(ctrl.current_view().dialogue_text == builtin_s6.text.ar);
    ctrl.set_language(ClassicLanguage::japanese);
    CHECK(ctrl.current_view().dialogue_text == builtin_s6.text.ja);

    // Clearing custom pack restores built-in EN text immediately.
    ctrl.clear_custom_story_pack();
    CHECK(!ctrl.has_custom_story_pack());
    ctrl.set_language(ClassicLanguage::english);
    CHECK(ctrl.current_view().dialogue_text == builtin_s6.text.en);
}

void test_zero_alloc_34_stage_steady_loop() {
    using namespace captain;

    // Warm up immutable catalogs + attach override outside hot loop.
    CHECK(classic_campaign_story_catalog().size() == 34u);
    CHECK(classic_campaign_milestone_scenes().size() == 8u);

    ClassicStoryFlowController ctrl;
    const std::string tpl_1_6 = export_mod_kit_story_template_json(1u, 6u);
    CHECK(ctrl.attach_custom_story_pack_json(tpl_1_6));

    g_alloc_count.store(0u, std::memory_order_relaxed);
    g_track_allocs.store(true, std::memory_order_relaxed);

    for (std::uint8_t s = 1u; s <= 34u; ++s) {
        if (!ctrl.begin_stage(s, true)) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }
        // Step through milestone pages / pre_match via tick_frame & view inspection.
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
        if (ctrl.phase() != StoryFlowPhase::in_play) {
            g_track_allocs.store(false, std::memory_order_relaxed);
            CHECK(false);
        }

        // Halftime leading / tied / trailing
        (void)ctrl.trigger_halftime(2u, 0u);
        (void)ctrl.current_view();
        (void)ctrl.trigger_halftime(1u, 1u);
        (void)ctrl.current_view();
        (void)ctrl.trigger_halftime(0u, 2u);
        ctrl.set_language(ClassicLanguage::arabic);
        (void)ctrl.current_view();
        ctrl.set_language(ClassicLanguage::japanese);
        (void)ctrl.current_view();
        ctrl.set_language(ClassicLanguage::english);
        (void)ctrl.advance();

        // Rival showdown
        (void)ctrl.trigger_rival_showdown(true);
        (void)ctrl.current_view();
        (void)ctrl.skip();

        // Post-match victory / narrow / defeat
        (void)ctrl.trigger_post_match(3u, 0u, false);
        (void)ctrl.current_view();
        (void)ctrl.trigger_post_match(2u, 1u, false);
        (void)ctrl.current_view();
        (void)ctrl.trigger_post_match(0u, 2u, false);
        (void)ctrl.current_view();
        (void)ctrl.advance();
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
    test_skip_and_auto_advance_toggle();
    test_custom_override_attachment_and_atomic_rollback();
    test_zero_alloc_34_stage_steady_loop();

    if (g_failures != 0) {
        std::cerr << "FAILED: " << g_failures << " / " << g_assertions << " assertions\n";
        return 1;
    }
    std::cout << "PASS: classic_story_flow_bridge_tests (" << g_assertions << " assertions, 34 stages, allocs=0)\n";
    return 0;
}
