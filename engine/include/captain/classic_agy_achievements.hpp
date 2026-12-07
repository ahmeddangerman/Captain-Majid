#pragma once

#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/classic_localization.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

struct ClassicMatchFlowState;
struct ClassicMatchStats;
struct ClassicBenchState;
struct ClassicCampaignState;
struct ClassicTutorialState;

inline constexpr std::size_t kClassicAchievementCount = 20u;

enum class ClassicAchievementId : std::uint8_t {
    first_goal = 0u,
    first_special_shot = 1u,
    hat_trick = 2u,
    clean_sheet = 3u,
    extra_time_comeback = 4u,
    pk_win = 5u,
    tutorial_graduate = 6u,
    first_sp_win = 7u,
    campaign_rio_cup = 8u,
    campaign_japan_youth = 9u,
    campaign_world_youth = 10u,
    asian_cup_challenger = 11u,
    asian_cup_champion = 12u,
    zero_sub_win = 13u,
    five_goal_storm = 14u,
    keeper_wall = 15u,
    pass_maestro = 16u,
    midfield_hawk = 17u,
    special_master = 18u,
    hard_mode_triumph = 19u
};

struct ClassicAchievementSpec {
    ClassicAchievementId id = ClassicAchievementId::first_goal;
    std::string_view slug{};
    std::uint32_t target_value = 1u;
    ClassicTrilingualText title{};
    ClassicTrilingualText description{};
};

struct ClassicAchievementProgressEntry {
    bool unlocked = false;
    std::uint32_t progress_value = 0u;
    std::uint32_t target_value = 1u;
    std::uint64_t unlocked_timestamp_utc = 0u;
    std::uint64_t unlock_order = 0u;

    bool operator==(const ClassicAchievementProgressEntry& other) const noexcept;
    bool operator!=(const ClassicAchievementProgressEntry& other) const noexcept;
};

struct ClassicAchievementMatchSnapshot {
    bool won = false;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    std::uint8_t max_single_player_goals = 0u;
    bool trailed_before_winning = false;
    bool decided_by_extra_time = false;
    bool decided_by_penalties = false;
    std::uint16_t home_saves = 0u;
    std::uint16_t home_passes_attempted = 0u;
    std::uint16_t home_passes_completed = 0u;
    std::uint16_t home_interceptions = 0u;
    std::uint16_t home_special_moves = 0u;
    std::uint16_t home_special_shots = 0u;
    std::uint8_t substitutions_used = 0u;
    std::uint8_t campaign_stage_cleared = 0u; // 0 = none, 1..34 = cleared stage (1-based)
    bool campaign_completed = false;
    bool asian_cup_match_played = false;
    bool asian_cup_final_won = false;
    bool hard_difficulty = false;
    bool tutorial_completed_all = false;
    std::uint64_t timestamp_utc = 0u;
};

struct ClassicAchievementToastView {
    bool visible = false;
    bool right_to_left = false;
    ClassicAchievementId id = ClassicAchievementId::first_goal;
    std::string slug{};
    std::string badge_label{};
    std::string title{};
    std::string description{};
};

struct ClassicAchievementGalleryItemView {
    ClassicAchievementId id = ClassicAchievementId::first_goal;
    std::string slug{};
    bool unlocked = false;
    bool right_to_left = false;
    std::uint32_t progress_value = 0u;
    std::uint32_t target_value = 1u;
    std::string title{};
    std::string description{};
    std::string status_badge{};
    std::string progress_text{};
};

struct ClassicAchievementGalleryView {
    bool right_to_left = false;
    std::size_t unlocked_count = 0u;
    std::size_t total_count = kClassicAchievementCount;
    std::uint8_t completion_percent = 0u;
    std::string header_title{};
    std::string summary_line{};
    std::string controls_hint{};
    std::vector<ClassicAchievementGalleryItemView> items{};
};

enum class ClassicAchievementsError : std::uint8_t {
    ok = 0u,
    invalid_binary = 1u,
    unsupported_version = 2u,
    checksum_mismatch = 3u,
    sidecar_missing = 4u,
    sidecar_mismatch = 5u,
    invalid_json = 6u,
    io_error = 7u
};

// Catalog helpers (all heavy trilingual tables live out-of-line in .cpp).
const ClassicAchievementSpec& classic_achievement_spec(ClassicAchievementId id) noexcept;
std::string_view classic_achievement_slug(ClassicAchievementId id) noexcept;
std::optional<ClassicAchievementId> parse_classic_achievement_slug(std::string_view slug) noexcept;
std::uint32_t classic_achievements_crc32(const std::vector<std::uint8_t>& bytes) noexcept;
std::filesystem::path classic_achievement_crc_sidecar_path(const std::filesystem::path& data_path);

ClassicAchievementMatchSnapshot build_achievement_snapshot_from_match(
    const ClassicMatchFlowState& flow,
    const ClassicMatchStats& stats,
    const ClassicBenchState* bench = nullptr,
    const ClassicCampaignState* campaign = nullptr,
    const ClassicTutorialState* tutorial = nullptr,
    bool trailed_before_winning = false,
    bool hard_difficulty = false,
    bool asian_cup_match_played = false,
    bool asian_cup_final_won = false,
    std::uint64_t timestamp_utc = 0u) noexcept;

class ClassicAchievementTracker {
public:
    ClassicAchievementTracker() noexcept;

    void reset() noexcept;
    bool is_unlocked(ClassicAchievementId id) const noexcept;
    const ClassicAchievementProgressEntry& entry(ClassicAchievementId id) const noexcept;
    std::size_t unlocked_count() const noexcept;
    std::uint8_t completion_percent() const noexcept;

    // Evaluates a single-player match/campaign/tutorial snapshot and unlocks any newly
    // satisfied milestones. Returns the newly unlocked IDs in deterministic enum order.
    std::vector<ClassicAchievementId> evaluate_snapshot(const ClassicAchievementMatchSnapshot& snapshot);

    // Explicitly grants or updates progress on a single milestone (e.g., tutorial completion).
    bool record_progress(ClassicAchievementId id,
                         std::uint32_t value,
                         std::uint64_t timestamp_utc = 0u);

    // Toast queue management & trilingual view-models.
    std::size_t pending_toast_count() const noexcept { return pending_toasts_.size(); }
    ClassicAchievementToastView peek_toast(ClassicLanguage language) const;
    bool dismiss_toast() noexcept;

    ClassicAchievementGalleryView build_gallery_view(ClassicLanguage language) const;

    // Binary + IEEE CRC-32 codec ("CMJACHV1", version 1). Parsing is strictly atomic.
    std::vector<std::uint8_t> serialize_binary() const;
    static ClassicAchievementsError parse_binary(const std::vector<std::uint8_t>& bytes,
                                                 ClassicAchievementTracker& out);

    // Deterministic JSON codec. Parsing is strictly atomic.
    std::string serialize_json() const;
    static ClassicAchievementsError parse_json(std::string_view json,
                                               ClassicAchievementTracker& out);

    // Atomic persistence with companion `<data_path>.crc32` sidecar file.
    // On any error, both disk state (when saving) and `this` (when loading) remain unchanged.
    ClassicAchievementsError save_with_crc_sidecar(const std::filesystem::path& data_path) const;
    ClassicAchievementsError load_with_crc_sidecar(const std::filesystem::path& data_path,
                                                   bool require_sidecar = true);

    bool operator==(const ClassicAchievementTracker& other) const noexcept;
    bool operator!=(const ClassicAchievementTracker& other) const noexcept;

private:
    bool unlock_internal(ClassicAchievementId id,
                         std::uint32_t progress,
                         std::uint64_t timestamp_utc);

    std::array<ClassicAchievementProgressEntry, kClassicAchievementCount> entries_{};
    std::uint64_t next_unlock_order_ = 1u;
    std::vector<ClassicAchievementId> pending_toasts_{};
};

struct ClassicAchievementsSelfCheckReport {
    bool all_checks_passed = false;
    std::size_t milestone_count = kClassicAchievementCount;
    std::size_t localized_en_count = 0u;
    std::size_t localized_ar_count = 0u;
    std::size_t localized_ja_count = 0u;
    std::size_t unlocked_all_count = 0u;
    bool rtl_toast_and_gallery_ok = false;
    bool binary_crc_roundtrip_ok = false;
    bool corruption_rejected_atomically = false;
    bool sidecar_roundtrip_ok = false;
    std::uint64_t digest = 0u;
};

ClassicAchievementsSelfCheckReport run_classic_achievements_self_check();
std::string format_classic_achievements_self_check_json(
    const ClassicAchievementsSelfCheckReport& report);
std::string run_classic_achievements_self_check_json();

} // namespace captain
