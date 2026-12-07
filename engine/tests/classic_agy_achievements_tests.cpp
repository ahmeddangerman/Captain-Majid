#include "captain/classic_agy_achievements.hpp"

#include "captain/classic_agy_match_flow.hpp"
#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_agy_tactics.hpp"
#include "captain/classic_agy_tutorial.hpp"
#include "captain/classic_campaign.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace captain;

namespace {

int checks = 0;

void check(bool condition, const char* expr, int line) {
    ++checks;
    if (!condition) {
        std::cerr << "classic_agy_achievements_tests failed at line " << line << ": " << expr << '\n';
        std::exit(1);
    }
}

#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

struct TempDirGuard {
    std::filesystem::path dir{};
    explicit TempDirGuard(const char* prefix) {
        std::error_code ec;
        dir = std::filesystem::temp_directory_path(ec) /
              (std::string(prefix) + "-" +
               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(dir, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

void test_catalog_and_match_evaluation() {
    ClassicAchievementTracker tracker;
    CHECK(tracker.unlocked_count() == 0u);
    CHECK(tracker.completion_percent() == 0u);
    CHECK(tracker.pending_toast_count() == 0u);

    // Evaluate a realistic single-player match via flow + stats + bench + campaign + tutorial.
    ClassicOriginalPeriodContext orig{};
    auto flow = begin_classic_match_flow(orig);
    flow = record_classic_flow_goal(flow, 0u);
    flow = record_classic_flow_goal(flow, 0u);
    flow = record_classic_flow_goal(flow, 0u);
    flow.stage = ClassicMatchFlowStage::finished;
    flow.summary = ClassicMatchResultSummary{
        ClassicMatchOutcome::home_win, 3u, 0u, false, false, std::nullopt, true};

    ClassicMatchStats stats{};
    for (int g = 0; g < 3; ++g) {
        stats = record_classic_stat_event(
            stats, {ClassicStatEventKind::goal, 0u, 10u, 10u, ClassicMatchPeriod::first_half, 120u});
    }
    stats = record_classic_stat_event(
        stats, {ClassicStatEventKind::special_move, 0u, 10u, 10u, ClassicMatchPeriod::first_half, 110u});

    ClassicBenchState bench{};
    bench.substitutions_used = 0u;
    ClassicCampaignState campaign{};
    campaign.current_stage = 6u;

    const auto snap = build_achievement_snapshot_from_match(
        flow, stats, &bench, &campaign, nullptr, false, false, true, false, 1000ULL);
    const auto newly = tracker.evaluate_snapshot(snap);
    CHECK(newly.size() >= 6u);
    CHECK(tracker.is_unlocked(ClassicAchievementId::first_goal));
    CHECK(tracker.is_unlocked(ClassicAchievementId::first_special_shot));
    CHECK(tracker.is_unlocked(ClassicAchievementId::hat_trick));
    CHECK(tracker.is_unlocked(ClassicAchievementId::clean_sheet));
    CHECK(tracker.is_unlocked(ClassicAchievementId::first_sp_win));
    CHECK(tracker.is_unlocked(ClassicAchievementId::campaign_rio_cup));
    CHECK(tracker.is_unlocked(ClassicAchievementId::asian_cup_challenger));
    CHECK(tracker.is_unlocked(ClassicAchievementId::zero_sub_win));
    CHECK(!tracker.is_unlocked(ClassicAchievementId::pk_win));

    // Duplicate evaluation does not re-unlock or add duplicate toasts.
    const std::size_t toasts_before = tracker.pending_toast_count();
    const auto dup = tracker.evaluate_snapshot(snap);
    CHECK(dup.empty());
    CHECK(tracker.pending_toast_count() == toasts_before);

    // Dismiss toast queue one by one.
    while (tracker.pending_toast_count() > 0u) {
        const auto toast = tracker.peek_toast(ClassicLanguage::arabic);
        CHECK(toast.visible);
        CHECK(toast.right_to_left);
        CHECK(!toast.title.empty());
        CHECK(!toast.description.empty());
        CHECK(is_valid_utf8(toast.title));
        CHECK(tracker.dismiss_toast());
    }
    CHECK(!tracker.peek_toast(ClassicLanguage::english).visible);
}

void test_trilingual_gallery_and_all_20_milestones() {
    ClassicAchievementTracker tracker;
    ClassicAchievementMatchSnapshot max_snap{};
    max_snap.won = true;
    max_snap.home_goals = 5u;
    max_snap.away_goals = 0u;
    max_snap.max_single_player_goals = 3u;
    max_snap.trailed_before_winning = true;
    max_snap.decided_by_extra_time = true;
    max_snap.decided_by_penalties = true;
    max_snap.home_saves = 5u;
    max_snap.home_passes_attempted = 16u;
    max_snap.home_passes_completed = 15u;
    max_snap.home_interceptions = 5u;
    max_snap.home_special_moves = 5u;
    max_snap.home_special_shots = 1u;
    max_snap.substitutions_used = 0u;
    max_snap.campaign_stage_cleared = 34u;
    max_snap.campaign_completed = true;
    max_snap.asian_cup_match_played = true;
    max_snap.asian_cup_final_won = true;
    max_snap.hard_difficulty = true;
    max_snap.tutorial_completed_all = true;
    max_snap.timestamp_utc = 2000ULL;

    const auto newly = tracker.evaluate_snapshot(max_snap);
    CHECK(newly.size() == 20u);
    CHECK(tracker.unlocked_count() == 20u);
    CHECK(tracker.completion_percent() == 100u);

    for (const auto lang : {ClassicLanguage::english, ClassicLanguage::arabic, ClassicLanguage::japanese}) {
        const auto gallery = tracker.build_gallery_view(lang);
        CHECK(gallery.total_count == 20u);
        CHECK(gallery.unlocked_count == 20u);
        CHECK(gallery.completion_percent == 100u);
        CHECK(gallery.right_to_left == (lang == ClassicLanguage::arabic));
        CHECK(!gallery.header_title.empty());
        CHECK(!gallery.summary_line.empty());
        CHECK(gallery.items.size() == 20u);
        for (const auto& item : gallery.items) {
            CHECK(item.unlocked);
            CHECK(!item.title.empty());
            CHECK(!item.description.empty());
            CHECK(!item.status_badge.empty());
            CHECK(is_valid_utf8(item.title));
            CHECK(is_valid_utf8(item.description));
        }
    }
}

void test_atomic_crc_sidecar_and_json_roundtrip() {
    ClassicAchievementTracker tracker;
    CHECK(tracker.record_progress(ClassicAchievementId::tutorial_graduate, 1u, 12345ULL));
    CHECK(!tracker.record_progress(ClassicAchievementId::hat_trick, 2u, 12346ULL));
    CHECK(tracker.is_unlocked(ClassicAchievementId::tutorial_graduate));
    CHECK(!tracker.is_unlocked(ClassicAchievementId::hat_trick));
    CHECK(tracker.entry(ClassicAchievementId::hat_trick).progress_value == 2u);

    // JSON roundtrip + atomic error check.
    const std::string json = tracker.serialize_json();
    ClassicAchievementTracker json_loaded;
    CHECK(ClassicAchievementTracker::parse_json(json, json_loaded) == ClassicAchievementsError::ok);
    CHECK(json_loaded == tracker);
    CHECK(ClassicAchievementTracker::parse_json("{\"schema_version\":99}", json_loaded) ==
          ClassicAchievementsError::invalid_json);
    CHECK(json_loaded == tracker);

    // Binary + CRC sidecar atomic persistence + tampering detection.
    TempDirGuard tmp("achv-sidecar-test");
    const auto data_path = tmp.dir / "achievements.bin";
    const auto sidecar_path = classic_achievement_crc_sidecar_path(data_path);
    CHECK(tracker.save_with_crc_sidecar(data_path) == ClassicAchievementsError::ok);
    CHECK(std::filesystem::exists(data_path));
    CHECK(std::filesystem::exists(sidecar_path));

    ClassicAchievementTracker loaded;
    CHECK(loaded.load_with_crc_sidecar(data_path, true) == ClassicAchievementsError::ok);
    CHECK(loaded == tracker);

    // Corrupt sidecar CRC -> fails atomically with sidecar_mismatch leaving `loaded` untouched.
    {
        std::ofstream bad_sc(sidecar_path, std::ios::binary | std::ios::trunc);
        bad_sc << "CMJCRC32 deadbeef 519\n";
    }
    const auto pre_corrupt = loaded;
    CHECK(loaded.load_with_crc_sidecar(data_path, true) == ClassicAchievementsError::sidecar_mismatch);
    CHECK(loaded == pre_corrupt);

    // Missing sidecar when required -> sidecar_missing leaving `loaded` untouched.
    std::error_code ec;
    std::filesystem::remove(sidecar_path, ec);
    CHECK(loaded.load_with_crc_sidecar(data_path, true) == ClassicAchievementsError::sidecar_missing);
    CHECK(loaded == pre_corrupt);
    // Optional sidecar mode still validates embedded binary CRC-32.
    CHECK(loaded.load_with_crc_sidecar(data_path, false) == ClassicAchievementsError::ok);
    CHECK(loaded == tracker);
}

void test_self_check_json() {
    const auto rep = run_classic_achievements_self_check();
    CHECK(rep.all_checks_passed);
    CHECK(rep.milestone_count == 20u);
    CHECK(rep.localized_en_count == 20u);
    CHECK(rep.localized_ar_count == 20u);
    CHECK(rep.localized_ja_count == 20u);
    CHECK(rep.unlocked_all_count == 20u);
    CHECK(rep.rtl_toast_and_gallery_ok);
    CHECK(rep.binary_crc_roundtrip_ok);
    CHECK(rep.corruption_rejected_atomically);
    CHECK(rep.sidecar_roundtrip_ok);
    const std::string json = run_classic_achievements_self_check_json();
    CHECK(json.find("\"schema\":\"captain.classic.achievements_self_check.v1\"") != std::string::npos);
    CHECK(json.find("\"all_checks_passed\":true") != std::string::npos);
}

} // namespace

int main() {
    test_catalog_and_match_evaluation();
    test_trilingual_gallery_and_all_20_milestones();
    test_atomic_crc_sidecar_and_json_roundtrip();
    test_self_check_json();
    std::cout << "classic_agy_achievements_tests: " << checks << " checks PASS\n";
    return 0;
}
