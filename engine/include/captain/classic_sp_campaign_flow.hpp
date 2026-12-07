#pragma once

#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_mod_roster.hpp"
#include "captain/classic_agy_replay_theater.hpp"
#include "captain/classic_agy_save_slots.hpp"
#include "captain/classic_campaign.hpp"
#include "captain/classic_campaign_story_catalog.hpp"
#include "captain/classic_level_progression.hpp"
#include "captain/classic_localization.hpp"
#include "captain/classic_story_flow_bridge.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace captain {

struct MatchRuntimeState;

// ---------------------------------------------------------------------------
// 1. Player Level & Stat-Growth Side Window (Single-Player HUD View-Model)
// ---------------------------------------------------------------------------

inline constexpr std::size_t kMaxPlayerStatGrowthRows = 11u;

enum class ClassicPlayerStatKind : std::uint8_t {
    stamina_guts = 0u,
    dribble = 1u,
    pass = 2u,
    shot = 3u,
    tackle = 4u,
    block = 5u,
    intercept = 6u,
    speed = 7u,
    punch = 8u,
    catch_stat = 9u,
    reaction = 10u
};

struct ClassicPlayerStatGrowthRow {
    ClassicPlayerStatKind kind = ClassicPlayerStatKind::stamina_guts;
    std::string_view label_en{};
    std::string_view label_ar{};
    std::string_view label_ja{};
    std::string_view label{};
    std::uint16_t before_value = 0u;
    std::uint16_t after_value = 0u;
    std::int32_t delta = 0;
    bool highlighted = false;
};

struct ClassicPlayerLevelSidePanelView {
    bool visible = false;
    bool right_to_left = false;
    bool is_goalkeeper = false;
    bool leveled_up = false;
    bool is_max_level = false;
    ClassicLanguage language = ClassicLanguage::english;
    std::uint8_t player_type = 0u;
    std::uint8_t jersey_number = 0u;
    std::uint8_t level_before = 0u;
    std::uint8_t level_after = 0u;
    std::int16_t level_delta = 0;
    std::uint16_t xp_before = 0u;
    std::uint16_t xp_total = 0u;
    std::uint16_t xp_gained = 0u;
    std::uint16_t current_level_floor_xp = 0u;
    std::uint16_t next_level_xp = 0u;
    std::uint16_t xp_into_level = 0u;
    std::uint16_t xp_to_next_level = 0u;
    std::uint16_t xp_progress_permille = 0u; // 0..1000
    std::string_view panel_title{};
    std::string_view level_label{};
    std::string_view xp_label{};
    std::string_view next_level_label{};
    std::string_view max_level_label{};
    std::string_view level_up_badge{};
    std::string_view stats_header{};
    std::string_view player_name{};
    std::string_view player_name_en{};
    std::string_view player_name_ar{};
    std::string_view player_name_ja{};
    std::array<ClassicPlayerStatGrowthRow, kMaxPlayerStatGrowthRows> stat_rows{};
    std::size_t stat_row_count = 0u;
};

// Returns a valid, strictly increasing 64-level threshold table suitable for
// single-player previews and zero-ROM verification.
ClassicLevelProgressionContent make_default_classic_level_curve() noexcept;

// Evaluates baseline Classic-style stats at `level` for a named player type
// when no custom mod roster override is attached.
ClassicEvaluatedPlayerStats evaluate_default_classic_player_stats(
    std::uint8_t player_type,
    std::uint8_t level,
    bool is_goalkeeper) noexcept;

// Zero-alloc steady-state view-model for the Single-Player Level & Stat-Growth Side Window.
class ClassicPlayerLevelSidePanel {
public:
    ClassicPlayerLevelSidePanel() noexcept = default;

    void reset() noexcept;
    void set_visible(bool visible) noexcept;
    void set_language(ClassicLanguage language) noexcept;
    ClassicLanguage language() const noexcept { return language_; }
    bool visible() const noexcept { return visible_; }

    void set_player_identity(
        std::uint8_t player_type,
        std::uint8_t jersey_number,
        bool is_goalkeeper) noexcept;

    void set_player_names(
        std::string_view en,
        std::string_view ar,
        std::string_view ja) noexcept;

    // Populates level, XP bar, next-level XP, and per-stat deltas from explicit
    // before/after stats and a validated ClassicLevelProgressionContent table.
    // Returns false atomically without mutating state if `level_curve` is invalid.
    bool update_from_stats(
        std::uint8_t player_type,
        std::uint8_t jersey_number,
        bool is_goalkeeper,
        std::uint16_t xp_before,
        std::uint16_t xp_after,
        const ClassicLevelProgressionContent& level_curve,
        const ClassicEvaluatedPlayerStats& stats_before,
        const ClassicEvaluatedPlayerStats& stats_after) noexcept;

    // Populates level, XP bar, and per-stat deltas using ClassicPlayerMod curves.
    bool update_from_mod_player(
        const ClassicPlayerMod& mod_player,
        std::uint8_t jersey_number,
        std::uint16_t xp_before,
        std::uint16_t xp_after,
        const ClassicLevelProgressionContent& level_curve) noexcept;

    // Populates using Classic campaign levels/XP and optional baseline stat override.
    bool update_from_classic_campaign(
        std::uint8_t player_type,
        std::uint8_t jersey_number,
        bool is_goalkeeper,
        std::uint8_t level_before,
        std::uint16_t xp_before,
        std::uint16_t xp_after,
        const ClassicLevelProgressionContent& level_curve,
        const ClassicEvaluatedPlayerStats* base_stats_override = nullptr) noexcept;

    ClassicPlayerLevelSidePanelView current_view() const noexcept;

    // Zero-alloc UTF-8 JSON serializer; atomic on null or insufficient capacity.
    bool export_json(
        char* out_buf,
        std::size_t out_cap,
        std::size_t* bytes_written_out = nullptr) const noexcept;
    std::string export_json() const;

    std::string format_xp_bar_line(std::size_t bar_width = 16u) const;
    std::string format_stat_delta_line(std::size_t row_index) const;

private:
    bool apply_xp_curve(
        std::uint16_t xp_before,
        std::uint16_t xp_after,
        const ClassicLevelProgressionContent& level_curve,
        std::optional<std::uint8_t> explicit_level_before) noexcept;
    void populate_stat_rows(
        bool is_goalkeeper,
        const ClassicEvaluatedPlayerStats& before_stats,
        const ClassicEvaluatedPlayerStats& after_stats) noexcept;

    ClassicLanguage language_ = ClassicLanguage::english;
    bool visible_ = false;
    bool is_goalkeeper_ = false;
    bool has_custom_names_ = false;
    std::uint8_t player_type_ = 1u;
    std::uint8_t jersey_number_ = 10u;
    std::uint8_t level_before_ = 0u;
    std::uint8_t level_after_ = 0u;
    std::uint16_t xp_before_ = 0u;
    std::uint16_t xp_total_ = 0u;
    std::uint16_t current_level_floor_xp_ = 0u;
    std::uint16_t next_level_xp_ = 0u;
    std::uint16_t xp_into_level_ = 0u;
    std::uint16_t xp_to_next_level_ = 0u;
    std::uint16_t xp_progress_permille_ = 0u;
    bool is_max_level_ = false;
    std::array<char, 96> name_en_{};
    std::array<char, 96> name_ar_{};
    std::array<char, 96> name_ja_{};
    std::size_t name_en_len_ = 0u;
    std::size_t name_ar_len_ = 0u;
    std::size_t name_ja_len_ = 0u;
    std::array<ClassicPlayerStatGrowthRow, kMaxPlayerStatGrowthRows> stat_rows_{};
    std::size_t stat_row_count_ = 0u;
};

// ---------------------------------------------------------------------------
// 2. Post-Match Instant Highlight Replay Controller
// ---------------------------------------------------------------------------

inline constexpr std::size_t kMaxHighlightBookmarks = 64u;

enum class ClassicHighlightKind : std::uint8_t {
    goal = 0u,
    special_shot = 1u,
    keeper_save = 2u,
    duel = 3u
};

struct ClassicHighlightBookmark {
    std::uint32_t frame_index = 0u;
    std::uint32_t clip_start_frame = 0u;
    std::uint32_t clip_end_frame = 0u;
    std::uint64_t sequence = 0u;
    ClassicHighlightKind kind = ClassicHighlightKind::goal;
    ClassicMatchPeriod period = ClassicMatchPeriod::first_half;
    std::uint16_t clock_remaining = 0u;
    std::uint8_t actor_slot = 0u;
    std::uint8_t actor_type = 0u;
    std::uint8_t acting_side = 0u;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    std::uint8_t special_move_id = 0u;
    std::uint8_t intensity_score = 0u;
};

struct ClassicHighlightReplayView {
    bool active = false;
    bool playing = false;
    bool loop_reel = false;
    bool right_to_left = false;
    ClassicLanguage language = ClassicLanguage::english;
    agy::ReplayPlaybackSpeed speed = agy::ReplayPlaybackSpeed::normal_1x;
    std::size_t bookmark_index = 0u;
    std::size_t bookmark_count = 0u;
    std::uint32_t current_frame = 0u;
    std::uint32_t total_match_frames = 0u;
    std::uint32_t clip_start_frame = 0u;
    std::uint32_t clip_end_frame = 0u;
    ClassicHighlightKind kind = ClassicHighlightKind::goal;
    ClassicMatchPeriod period = ClassicMatchPeriod::first_half;
    std::uint16_t clock_remaining = 0u;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    std::uint8_t actor_slot = 0u;
    std::uint8_t actor_type = 0u;
    std::uint8_t acting_side = 0u;
    std::string_view title{};
    std::string_view kind_label{};
    std::string_view period_label{};
    std::string_view status_label{};
    std::string_view key_hint{};
};

std::string_view to_string(ClassicHighlightKind kind) noexcept;

// Zero-alloc steady-state bookmark observer + 1-key instant highlight reel controller.
class ClassicHighlightReplayTracker {
public:
    ClassicHighlightReplayTracker() noexcept = default;

    void reset(
        std::uint32_t lead_in_frames = 90u,
        std::uint32_t follow_through_frames = 60u) noexcept;

    void set_language(ClassicLanguage language) noexcept { language_ = language; }
    ClassicLanguage language() const noexcept { return language_; }

    // Appends a deterministic bookmark into the fixed-capacity array.
    // Returns false atomically if full (kMaxHighlightBookmarks).
    bool record_bookmark(const ClassicHighlightBookmark& bookmark) noexcept;

    // Observes accepted match steps with zero heap allocations.
    void observe_tick(
        const MatchRuntimeState* prev_state,
        const MatchRuntimeState& next_state,
        std::uint32_t frame_index) noexcept;

    std::size_t bookmark_count() const noexcept { return count_; }
    const ClassicHighlightBookmark* bookmark_at(std::size_t index) const noexcept;
    std::size_t count_by_kind(ClassicHighlightKind kind) const noexcept;

    // 1-key instant post-match highlight trigger. Returns false atomically if
    // zero bookmarks were captured.
    bool trigger_instant_playback(
        std::uint32_t total_match_frames,
        ClassicLanguage language) noexcept;
    bool trigger_instant_playback(std::uint32_t total_match_frames) noexcept;

    void stop_playback() noexcept;
    bool toggle_play_pause() noexcept;
    bool next_highlight() noexcept;
    bool prev_highlight() noexcept;
    bool jump_to_highlight(std::size_t index) noexcept;
    void set_playback_speed(agy::ReplayPlaybackSpeed speed) noexcept { speed_ = speed; }
    agy::ReplayPlaybackSpeed playback_speed() const noexcept { return speed_; }
    void set_loop_reel(bool enabled) noexcept { loop_reel_ = enabled; }
    bool loop_reel() const noexcept { return loop_reel_; }

    // Advances playback by one 60Hz host tick with zero heap allocations.
    // Returns true while playback remains active on this frame.
    bool tick_playback_frame() noexcept;

    bool is_playback_active() const noexcept { return active_; }
    bool is_playing() const noexcept { return active_ && playing_; }
    std::uint32_t current_frame() const noexcept { return current_frame_; }
    std::size_t current_bookmark_index() const noexcept { return current_bookmark_index_; }

    ClassicHighlightReplayView current_view() const noexcept;

    // Exports captured bookmarks into a ReplayTheater-compatible ReplayEntry.
    agy::ReplayEntry build_replay_entry(
        std::string_view recording_id,
        std::string_view title,
        std::uint16_t home_team_id,
        std::uint16_t away_team_id,
        std::uint8_t home_score,
        std::uint8_t away_score,
        std::uint32_t total_frames,
        agy::ReplayProvenance provenance = agy::ReplayProvenance::original_backed) const;

    // Zero-alloc UTF-8 JSON serializer; atomic on null or insufficient capacity.
    bool export_json(
        char* out_buf,
        std::size_t out_cap,
        std::size_t* bytes_written_out = nullptr) const noexcept;
    std::string export_json() const;

private:
    void clamp_bookmark_window(ClassicHighlightBookmark& bm) const noexcept;

    ClassicLanguage language_ = ClassicLanguage::english;
    std::uint32_t lead_in_frames_ = 90u;
    std::uint32_t follow_through_frames_ = 60u;
    std::array<ClassicHighlightBookmark, kMaxHighlightBookmarks> bookmarks_{};
    std::size_t count_ = 0u;
    bool active_ = false;
    bool playing_ = false;
    bool loop_reel_ = false;
    agy::ReplayPlaybackSpeed speed_ = agy::ReplayPlaybackSpeed::normal_1x;
    std::size_t current_bookmark_index_ = 0u;
    std::uint32_t current_frame_ = 0u;
    std::uint32_t total_match_frames_ = 0u;
    std::uint8_t sub_frame_quarters_ = 0u;
};

// ---------------------------------------------------------------------------
// 3. 34-Stage Single-Player Campaign Hub State
// ---------------------------------------------------------------------------

inline constexpr std::size_t kSpCampaignHubSlotCount = 4u; // Continue Slot 1..4

enum class CampaignHubScreen : std::uint8_t {
    main_menu = 0u,
    continue_slots = 1u,
    password_entry = 2u,
    pre_match_story = 3u,
    match_ready = 4u,
    post_match_summary = 5u
};

enum class CampaignHubMenuAction : std::uint8_t {
    new_campaign = 0u,
    continue_slot = 1u,
    password_entry = 2u,
    back = 3u
};

struct CampaignHubSlotView {
    std::size_t slot_index = 0u;        // 0..3
    std::uint8_t display_slot_number = 1u; // 1..4
    bool occupied = false;
    bool selected = false;
    std::uint8_t stage_1based = 1u;
    bool completed = false;
    std::uint16_t total_matches_played = 0u;
    std::uint16_t retries = 0u;
    agy::DifficultyProfileId difficulty = agy::DifficultyProfileId::original;
    std::string label{};
    std::string summary{};
};

struct ClassicSpCampaignHubView {
    CampaignHubScreen screen = CampaignHubScreen::main_menu;
    ClassicLanguage language = ClassicLanguage::english;
    bool right_to_left = false;
    bool has_active_campaign = false;
    bool can_launch_match = false;
    bool password_valid = false;
    std::uint8_t current_stage_1based = 1u; // 1..34
    CampaignStoryArc current_arc = CampaignStoryArc::sao_paulo;
    std::size_t selected_menu_index = 0u;
    std::size_t selected_slot_index = 0u;
    std::string_view header_title{};
    std::string_view new_campaign_label{};
    std::string_view continue_slot_label{};
    std::string_view password_entry_label{};
    std::string_view password_export_label{};
    std::string_view pre_match_story_label{};
    std::string_view launch_match_label{};
    std::string_view back_label{};
    std::string_view arc_title{};
    std::string_view stage_title{};
    std::string_view opponent_name{};
    std::string exported_password{};
    std::string password_feedback{};
    std::array<CampaignHubSlotView, kSpCampaignHubSlotCount> slots{};
    ClassicStoryFlowView story_view{};
    ClassicPlayerLevelSidePanelView level_panel_view{};
    ClassicHighlightReplayView highlight_view{};
};

std::string_view to_string(CampaignHubScreen screen) noexcept;
std::string_view to_string(CampaignHubMenuAction action) noexcept;

class ClassicSpCampaignHub {
public:
    ClassicSpCampaignHub();

    void reset() noexcept;
    void set_language(ClassicLanguage language) noexcept;
    ClassicLanguage language() const noexcept { return language_; }
    void set_difficulty(agy::DifficultyProfileId difficulty) noexcept { difficulty_ = difficulty; }
    agy::DifficultyProfileId difficulty() const noexcept { return difficulty_; }

    CampaignHubScreen screen() const noexcept { return screen_; }
    bool has_active_campaign() const noexcept { return has_active_campaign_; }

    bool open_main_menu() noexcept;
    bool open_continue_slots() noexcept;
    bool open_password_entry() noexcept;
    bool back() noexcept;
    bool select_menu_index(std::size_t index) noexcept;
    bool select_slot_index(std::size_t slot_index) noexcept;

    // Starts a new 34-stage single-player campaign (1..34) and opens pre-match story intermission.
    bool start_new_campaign(
        std::uint8_t starting_stage_1based = 1u,
        bool play_milestone_intro = true);

    // Saves/loads single-player slots 1..4 (0-based indices 0..3) backed by CampaignSaveSlots.
    bool save_active_to_slot(
        std::size_t slot_index,
        std::string_view label,
        std::uint64_t timestamp_utc = 0u);
    bool continue_from_slot(
        std::size_t slot_index,
        bool play_milestone_intro = true);
    bool erase_slot(std::size_t slot_index) noexcept;

    // Password export and atomic password import using Crockford Base32 + CRC-CCITT.
    std::string export_active_password() const;
    bool enter_and_apply_password(
        std::string_view password,
        bool enter_story_immediately = true,
        std::string* error_out = nullptr);

    // Attaches optional custom story_pack.json overrides (e.g., Asian Cup expansion).
    bool attach_custom_story_pack_json(
        std::string_view json_utf8,
        std::string* error_out = nullptr);
    void clear_custom_story_pack() noexcept;

    // Pre-match story intermission controls (tick_frame does zero heap allocations).
    bool enter_pre_match_story(bool play_milestone_intro = true) noexcept;
    bool advance_pre_match_story() noexcept;
    bool skip_pre_match_story() noexcept;
    bool tick_frame() noexcept;

    // Post-match transition updating campaign progression, XP/stat growth panel,
    // post-match story beat, and exported password.
    bool record_post_match_outcome(
        std::uint8_t home_goals,
        std::uint8_t away_goals,
        bool home_won_shootout,
        const ClassicEvaluatedPlayerStats* hero_stats_before = nullptr,
        const ClassicEvaluatedPlayerStats* hero_stats_after = nullptr,
        std::uint16_t hero_xp_before = 0u,
        std::uint16_t hero_xp_after = 0u);

    bool proceed_to_next_stage(bool play_milestone_intro = true);
    bool retry_current_stage(bool play_milestone_intro = false) noexcept;
    bool trigger_post_match_highlights(std::uint32_t total_match_frames) noexcept;

    const ClassicCampaignState& campaign_state() const noexcept { return campaign_state_; }
    const ClassicStoryFlowController& story_controller() const noexcept { return story_; }
    ClassicPlayerLevelSidePanel& level_panel() noexcept { return level_panel_; }
    const ClassicPlayerLevelSidePanel& level_panel() const noexcept { return level_panel_; }
    ClassicHighlightReplayTracker& highlight_tracker() noexcept { return highlights_; }
    const ClassicHighlightReplayTracker& highlight_tracker() const noexcept { return highlights_; }
    const agy::CampaignSaveSlots& save_slots() const noexcept { return save_slots_; }

    agy::SaveSlotsError save_slots_file(const std::filesystem::path& path) const;
    agy::SaveSlotsError load_slots_file(const std::filesystem::path& path);

    ClassicSpCampaignHubView current_view() const;

private:
    void refresh_exported_password();

    CampaignHubScreen screen_ = CampaignHubScreen::main_menu;
    ClassicLanguage language_ = ClassicLanguage::english;
    agy::DifficultyProfileId difficulty_ = agy::DifficultyProfileId::original;
    bool has_active_campaign_ = false;
    bool password_valid_ = false;
    std::size_t selected_menu_index_ = 0u;
    std::size_t selected_slot_index_ = 0u;
    ClassicCampaignState campaign_state_{};
    agy::CampaignSaveSlots save_slots_{};
    ClassicStoryFlowController story_{};
    ClassicPlayerLevelSidePanel level_panel_{};
    ClassicHighlightReplayTracker highlights_{};
    std::string exported_password_{};
    std::string password_feedback_{};
};

// ---------------------------------------------------------------------------
// 4. --sp-campaign-self-check Deterministic JSON Report
// ---------------------------------------------------------------------------

struct ClassicSpCampaignSelfCheckReport {
    bool all_checks_passed = false;
    bool level_panel_ok = false;
    bool highlight_replay_ok = false;
    bool campaign_hub_ok = false;
    bool trilingual_rtl_ok = false;
    bool zero_alloc_tick_ok = false;
    std::uint64_t unified_digest = 0u;
    std::string json{};
};

ClassicSpCampaignSelfCheckReport build_classic_sp_campaign_self_check_report();
std::string run_classic_sp_campaign_self_check_json();
bool validate_classic_sp_campaign_self_check_json(std::string_view json, std::string& error);

} // namespace captain
