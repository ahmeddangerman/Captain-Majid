#include "captain/classic_sp_campaign_flow.hpp"

#include "captain/match_runtime.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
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

void check_impl(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

struct ScopedAllocGuard {
    ScopedAllocGuard() noexcept {
        g_alloc_count.store(0u, std::memory_order_relaxed);
        g_track_allocs.store(true, std::memory_order_relaxed);
    }
    ~ScopedAllocGuard() noexcept {
        g_track_allocs.store(false, std::memory_order_relaxed);
    }
    std::size_t count() const noexcept {
        return g_alloc_count.load(std::memory_order_relaxed);
    }
};

void test_player_level_side_panel_and_zero_alloc() {
    using namespace captain;

    const auto curve = make_default_classic_level_curve();
    auto panel = std::make_unique<ClassicPlayerLevelSidePanel>();
    CHECK(!panel->visible());

    // Invalid curve rejection must be atomic.
    ClassicLevelProgressionContent bad_curve = curve;
    bad_curve.thresholds[0] = 5u;
    CHECK(!panel->update_from_classic_campaign(1u, 10u, false, 0u, 0u, 150u, bad_curve));
    CHECK(!panel->visible());

    // Valid outfield update with level-up (level 0 @ 40 XP -> level 2 @ 250 XP).
    CHECK(panel->update_from_classic_campaign(1u, 10u, false, 0u, 40u, 250u, curve));
    const auto v_en = panel->current_view();
    CHECK(v_en.visible);
    CHECK(!v_en.right_to_left);
    CHECK(v_en.leveled_up);
    CHECK(v_en.level_before == 0u);
    CHECK(v_en.level_after == 2u);
    CHECK(v_en.level_delta == 2);
    CHECK(v_en.xp_before == 40u);
    CHECK(v_en.xp_total == 250u);
    CHECK(v_en.xp_gained == 210u);
    CHECK(v_en.current_level_floor_xp == curve.thresholds[2]);
    CHECK(v_en.next_level_xp == curve.thresholds[3]);
    CHECK(v_en.xp_to_next_level == curve.thresholds[3] - 250u);
    CHECK(v_en.xp_progress_permille > 0u && v_en.xp_progress_permille < 1000u);
    CHECK(v_en.stat_row_count == 8u);
    CHECK(v_en.stat_rows[0].delta == 36); // +18 guts * 2 levels
    CHECK(v_en.stat_rows[0].highlighted);
    CHECK(v_en.player_name == "Tsubasa Ozora");

    // Arabic RTL & Japanese labels.
    panel->set_language(ClassicLanguage::arabic);
    const auto v_ar = panel->current_view();
    CHECK(v_ar.right_to_left);
    CHECK(v_ar.player_name == "تسوباسا أوزورا");
    CHECK(v_ar.level_up_badge == "ارتقاء المستوى!");
    const std::string ar_bar = panel->format_xp_bar_line(12u);
    const std::string ar_stat = panel->format_stat_delta_line(0u);
    CHECK(ar_bar.find("\u2066") != std::string::npos);
    CHECK(ar_stat.find("\u2066") != std::string::npos);

    panel->set_language(ClassicLanguage::japanese);
    const auto v_ja = panel->current_view();
    CHECK(!v_ja.right_to_left);
    CHECK(v_ja.player_name == "大空翼");
    CHECK(v_ja.level_up_badge == "レベルアップ！");

    // Goalkeeper via ClassicPlayerMod.
    ClassicPlayerMod gk{};
    gk.actor_id = 33u;
    gk.player_type_flags = kClassicPlayerFlagGoalkeeper;
    gk.display_name = {"Genzo Wakabayashi", "غينزو واكاباياشي", "若林源三"};
    gk.base_guts = 520u;
    gk.guts_per_level = 24u;
    gk.punch = 40u;
    gk.catch_stat = 46u;
    gk.reaction = 42u;
    gk.speed = 30u;
    gk.punch_per_level = 4u;
    gk.catch_per_level = 5u;
    gk.reaction_per_level = 3u;
    gk.speed_per_level = 2u;
    gk.growth_step_levels = 1u;

    CHECK(panel->update_from_mod_player(gk, 1u, 100u, 220u, curve));
    panel->set_language(ClassicLanguage::english);
    const auto v_gk = panel->current_view();
    CHECK(v_gk.is_goalkeeper);
    CHECK(v_gk.stat_row_count == 5u);
    CHECK(v_gk.stat_rows[1].kind == ClassicPlayerStatKind::punch);
    CHECK(v_gk.stat_rows[2].kind == ClassicPlayerStatKind::catch_stat);
    CHECK(v_gk.stat_rows[2].delta > 0);

    // Atomic JSON export guard.
    char small_buf[16];
    std::memset(small_buf, 0x5A, sizeof(small_buf));
    std::size_t needed = 0u;
    CHECK(!panel->export_json(small_buf, sizeof(small_buf), &needed));
    CHECK(needed > sizeof(small_buf));
    for (char ch : small_buf) {
        CHECK(ch == 0x5A);
    }

    auto json_buf = std::make_unique<char[]>(needed + 1u);
    {
        ScopedAllocGuard guard;
        CHECK(panel->update_from_mod_player(gk, 1u, 100u, 220u, curve));
        (void)panel->current_view();
        CHECK(panel->export_json(json_buf.get(), needed + 1u, nullptr));
        CHECK(guard.count() == 0u);
    }
    CHECK(std::string_view(json_buf.get()).find("\"is_goalkeeper\":true") != std::string_view::npos);
}

void test_highlight_replay_tracker_and_zero_alloc() {
    using namespace captain;

    auto tracker = std::make_unique<ClassicHighlightReplayTracker>();
    tracker->reset(60u, 40u);

    // Empty playback cannot trigger.
    CHECK(!tracker->trigger_instant_playback(500u));
    CHECK(!tracker->is_playback_active());

    auto s0 = std::make_unique<MatchRuntimeState>();
    auto s1 = std::make_unique<MatchRuntimeState>();
    auto s2 = std::make_unique<MatchRuntimeState>();
    auto s3 = std::make_unique<MatchRuntimeState>();
    auto s4 = std::make_unique<MatchRuntimeState>();

    s0->last_sequence = 1u;
    s0->session.score = MatchScoreContext{0u, 0u, 0u};

    // Duel bookmark
    s1->last_sequence = 2u;
    s1->session.phase = FieldSessionPhase::field_contact_compared;
    s1->session.current.field.side = 0u;
    s1->session.current.field.ball_owner = 9u;
    s1->session.current.field.roster[9].type = 1u;
    s1->session.score = MatchScoreContext{0u, 0u, 0u};

    // Special shot bookmark
    s2->last_sequence = 3u;
    s2->session.phase = FieldSessionPhase::special_callback;
    s2->session.current.field.side = 0u;
    s2->session.current.field.ball_owner = 9u;
    s2->session.current.field.roster[9].type = 1u;
    s2->session.action = ActionContext{};
    s2->session.action->action = 0u;
    s2->session.recovery = RecoveryContext{};
    s2->session.recovery->attack_subtype = 4u;
    s2->session.score = MatchScoreContext{0u, 0u, 0u};

    // Keeper save bookmark
    s3->last_sequence = 4u;
    s3->session.phase = FieldSessionPhase::keeper_possession;
    s3->session.current.field.side = 11u;
    s3->session.current.field.ball_owner = 11u;
    s3->session.current.field.roster[11].type = 20u;
    s3->session.score = MatchScoreContext{0u, 0u, 0u};

    // Goal bookmark
    s4->last_sequence = 5u;
    s4->session.phase = FieldSessionPhase::goal_celebration_pending;
    s4->session.current.field.side = 0u;
    s4->session.current.field.ball_owner = 9u;
    s4->session.current.field.roster[9].type = 1u;
    s4->session.score = MatchScoreContext{1u, 0u, 0u};

    {
        ScopedAllocGuard guard;
        tracker->observe_tick(s0.get(), *s1, 120u);
        tracker->observe_tick(s1.get(), *s2, 240u);
        tracker->observe_tick(s2.get(), *s3, 300u);
        tracker->observe_tick(s3.get(), *s4, 480u);
        CHECK(guard.count() == 0u);
    }

    CHECK(tracker->bookmark_count() == 4u);
    CHECK(tracker->count_by_kind(ClassicHighlightKind::duel) == 1u);
    CHECK(tracker->count_by_kind(ClassicHighlightKind::special_shot) == 1u);
    CHECK(tracker->count_by_kind(ClassicHighlightKind::keeper_save) == 1u);
    CHECK(tracker->count_by_kind(ClassicHighlightKind::goal) == 1u);

    // 1-key instant post-match highlight playback + zero-alloc frame ticks.
    CHECK(tracker->trigger_instant_playback(500u, ClassicLanguage::arabic));
    CHECK(tracker->is_playback_active());
    CHECK(tracker->is_playing());
    const auto hv_ar = tracker->current_view();
    CHECK(hv_ar.right_to_left);
    CHECK(hv_ar.kind == ClassicHighlightKind::duel);
    CHECK(hv_ar.clip_start_frame == 60u);
    CHECK(hv_ar.clip_end_frame == 160u);

    CHECK(tracker->next_highlight());
    CHECK(tracker->current_bookmark_index() == 1u);
    CHECK(tracker->prev_highlight());
    CHECK(tracker->current_bookmark_index() == 0u);
    CHECK(!tracker->prev_highlight()); // Not looping yet.

    tracker->set_playback_speed(agy::ReplayPlaybackSpeed::double_2x);
    {
        ScopedAllocGuard guard;
        std::size_t safety = 0u;
        while (tracker->is_playing() && safety < 500u) {
            (void)tracker->tick_playback_frame();
            (void)tracker->current_view();
            ++safety;
        }
        CHECK(guard.count() == 0u);
    }
    CHECK(!tracker->is_playing());
    CHECK(tracker->current_bookmark_index() == 3u);
    CHECK(tracker->current_frame() == 499u); // clamped to total_match_frames - 1

    // ReplayTheater compatibility bridge.
    const auto entry = tracker->build_replay_entry(
        "hl-test-1", "Match 1 Highlights", 1u, 3u, 1u, 0u, 500u);
    CHECK(agy::validate_replay_entry(entry) == agy::ReplayTheaterError::ok);
    CHECK(entry.bookmarks.size() == 4u);

    // Zero-alloc JSON export.
    std::size_t hl_bytes = 0u;
    CHECK(!tracker->export_json(nullptr, 0u, &hl_bytes));
    auto hl_buf = std::make_unique<char[]>(hl_bytes + 1u);
    {
        ScopedAllocGuard guard;
        CHECK(tracker->export_json(hl_buf.get(), hl_bytes + 1u, nullptr));
        CHECK(guard.count() == 0u);
    }
    CHECK(std::string_view(hl_buf.get()).find("\"bookmark_count\":4") != std::string_view::npos);
}

void test_sp_campaign_hub_34_stages_slots_passwords_and_story() {
    using namespace captain;

    auto hub = std::make_unique<ClassicSpCampaignHub>();
    CHECK(hub->screen() == CampaignHubScreen::main_menu);
    CHECK(!hub->has_active_campaign());

    // Invalid stages rejected atomically.
    CHECK(!hub->start_new_campaign(0u));
    CHECK(!hub->start_new_campaign(35u));
    CHECK(!hub->has_active_campaign());

    // Start new campaign at Stage 1 with milestone intro.
    CHECK(hub->start_new_campaign(1u, true));
    CHECK(hub->has_active_campaign());
    CHECK(hub->screen() == CampaignHubScreen::pre_match_story);

    // Save to Slot 1..4 (indices 0..3); index 4 is out-of-range for 4-slot hub!
    CHECK(hub->save_active_to_slot(0u, "Slot 1 Start", 1700000100ULL));
    CHECK(hub->save_active_to_slot(3u, "Slot 4 Backup", 1700000200ULL));
    CHECK(!hub->save_active_to_slot(4u, "Out of range", 1700000300ULL));
    CHECK(!hub->continue_from_slot(2u)); // Slot 3 is empty -> atomic fail.
    CHECK(hub->screen() == CampaignHubScreen::pre_match_story);

    // Export continue password.
    const std::string pwd_stage1 = hub->export_active_password();
    CHECK(!pwd_stage1.empty());

    // Custom Asian Cup style story override attachment + atomic invalid rejection.
    std::string story_err;
    CHECK(!hub->attach_custom_story_pack_json("{not valid json", &story_err));
    CHECK(!story_err.empty());
    CHECK(hub->attach_custom_story_pack_json(R"({
      "pack_id": "asia.cup.test",
      "overrides": [
        {
          "beat_id": "stage_01_pre_match",
          "stage": 1,
          "text": {
            "en": "Asian Cup Opener: Ready on the wing!",
            "ar": "افتتاح كأس آسيا: جاهزون على الجناح!",
            "ja": "アジアカップ開幕戦：サイドの準備は万端だ！"
          }
        }
      ]
    })", &story_err));
    CHECK(story_err.empty());

    // Advance pre-match story via zero-alloc tick_frame loop until match_ready.
    {
        ScopedAllocGuard guard;
        std::size_t ticks = 0u;
        while (hub->screen() == CampaignHubScreen::pre_match_story && ticks < 2000u) {
            (void)hub->tick_frame();
            ++ticks;
        }
        CHECK(guard.count() == 0u);
    }
    CHECK(hub->screen() == CampaignHubScreen::match_ready);

    // Simulate post-match outcome (win 3-1) -> advances to stage 2, updates level panel & password.
    CHECK(hub->record_post_match_outcome(3u, 1u, false, nullptr, nullptr, 50u, 220u));
    CHECK(hub->screen() == CampaignHubScreen::post_match_summary);
    CHECK(hub->campaign_state().current_stage == 1u); // 0-based stage 1 = Stage 2
    CHECK(hub->level_panel().current_view().leveled_up);
    const std::string pwd_stage2 = hub->export_active_password();
    CHECK(pwd_stage2 != pwd_stage1);

    // Record a highlight bookmark and trigger 1-key instant highlight playback in post-match summary.
    ClassicHighlightBookmark goal_bm{};
    goal_bm.frame_index = 200u;
    goal_bm.kind = ClassicHighlightKind::goal;
    goal_bm.home_goals = 1u;
    CHECK(hub->highlight_tracker().record_bookmark(goal_bm));
    CHECK(hub->trigger_post_match_highlights(400u));
    {
        ScopedAllocGuard guard;
        CHECK(hub->tick_frame());
        CHECK(guard.count() == 0u);
    }

    // Corrupt password rejected atomically while preserving stage 2 state.
    std::string bad_pwd_err;
    CHECK(!hub->enter_and_apply_password("ZZZZ-BAD0-PWD1", false, &bad_pwd_err));
    CHECK(!bad_pwd_err.empty());
    CHECK(hub->campaign_state().current_stage == 1u);

    // Valid password restores Stage 1 cleanly.
    CHECK(hub->enter_and_apply_password(pwd_stage1, false, &bad_pwd_err));
    CHECK(bad_pwd_err.empty());
    CHECK(hub->campaign_state().current_stage == 0u);

    // Continue from Slot 4 -> restores Slot 4 cleanly.
    CHECK(hub->continue_from_slot(3u, false));
    CHECK(hub->campaign_state().current_stage == 0u);

    // Stage 34 victory completes the 34-stage campaign.
    CHECK(hub->start_new_campaign(34u, false));
    CHECK(hub->skip_pre_match_story());
    CHECK(hub->screen() == CampaignHubScreen::match_ready);
    CHECK(hub->record_post_match_outcome(2u, 1u, false, nullptr, nullptr, 100u, 350u));
    CHECK(hub->campaign_state().completed);
    CHECK(!hub->proceed_to_next_stage());

    // File persistence roundtrip in temporary path.
    const auto tmp_dir = std::filesystem::temp_directory_path();
    const auto tmp_file = tmp_dir / "captain_sp_campaign_hub_slots_test.bin";
    std::filesystem::remove(tmp_file);
    CHECK(hub->save_slots_file(tmp_file) == agy::SaveSlotsError::ok);
    auto hub2 = std::make_unique<ClassicSpCampaignHub>();
    CHECK(hub2->load_slots_file(tmp_file) == agy::SaveSlotsError::ok);
    CHECK(hub2->continue_from_slot(0u, false));
    std::filesystem::remove(tmp_file);

    // Arabic RTL view check.
    hub->set_language(ClassicLanguage::arabic);
    const auto hv_ar = hub->current_view();
    CHECK(hv_ar.right_to_left);
    CHECK(hv_ar.slots[0].occupied);
    CHECK(hv_ar.slots[0].display_slot_number == 1u);
}

void test_self_check_json_determinism() {
    using namespace captain;
    const std::string j1 = run_classic_sp_campaign_self_check_json();
    const std::string j2 = run_classic_sp_campaign_self_check_json();
    CHECK(j1 == j2);
    std::string err;
    CHECK(validate_classic_sp_campaign_self_check_json(j1, err));
    CHECK(err.empty());
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "--sp-campaign-self-check") {
        std::cout << captain::run_classic_sp_campaign_self_check_json() << '\n';
        return 0;
    }

    test_player_level_side_panel_and_zero_alloc();
    test_highlight_replay_tracker_and_zero_alloc();
    test_sp_campaign_hub_34_stages_slots_passwords_and_story();
    test_self_check_json_determinism();

    std::cout << "classic_sp_campaign_flow_tests: " << g_assertions
              << " assertions, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}
