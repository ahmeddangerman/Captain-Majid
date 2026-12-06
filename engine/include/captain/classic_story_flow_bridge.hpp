#pragma once

#include "captain/classic_campaign_story_catalog.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace captain {

enum class StoryFlowPhase : std::uint8_t {
    idle = 0,
    milestone_intro = 1,
    pre_match = 2,
    in_play = 3,
    halftime = 4,
    rival_showdown = 5,
    post_match = 6,
    completed = 7,
    arc_ending = 8
};

enum class CampaignStoryChoiceAction : std::uint8_t {
    none = 0,
    next_stage = 1,
    review_tactics = 2,
    view_campaign_password = 3,
    retry_match = 4
};

struct CampaignStoryChoice {
    CampaignStoryChoiceAction action = CampaignStoryChoiceAction::none;
    bool enabled = false;
    bool right_to_left = false;
    std::string_view id{};
    std::string_view label{};
    std::string_view label_en{};
    std::string_view label_ar{};
    std::string_view label_ja{};
};

struct ClassicStoryFlowSnapshot {
    std::uint32_t magic = 0x46534D43u; // 'CMSF'
    std::uint16_t version = 1u;
    std::uint16_t flags = 0u;
    std::uint8_t stage = 0u;
    std::uint8_t phase = 0u;
    std::uint8_t score_condition = 0u;
    std::uint8_t language = 0u;
    std::uint16_t page_index = 0u;
    std::uint16_t dwell_total = 0u;
    std::uint16_t dwell_remaining = 0u;
    std::uint16_t reserved = 0u;
    std::uint64_t custom_pack_hash = 0u;
    std::uint64_t checksum_fnv1a = 0u;
};

static_assert(std::is_trivially_copyable_v<ClassicStoryFlowSnapshot>,
              "ClassicStoryFlowSnapshot must be trivially copyable POD");
static_assert(sizeof(ClassicStoryFlowSnapshot) <= 40u,
              "ClassicStoryFlowSnapshot must stay compact <= 40 bytes");

struct ClassicStoryFlowView {
    bool active = false;
    bool right_to_left = false;
    bool skippable = true;
    bool skipped = false;
    bool auto_advance_enabled = true;
    bool has_milestone_pages = false;
    bool has_arc_ending = false;
    bool has_special_cue = false;
    bool has_tactical_hint = false;
    bool has_next_stage_teaser = false;
    bool password_prompt_open = false;
    std::uint8_t stage = 0u;
    std::uint8_t opponent_team_id = 0u;
    CampaignStoryArc arc = CampaignStoryArc::sao_paulo;
    StoryFlowPhase phase = StoryFlowPhase::idle;
    StoryScoreCondition score_condition = StoryScoreCondition::any;
    StoryPortraitExpression portrait_expression = StoryPortraitExpression::neutral;
    ClassicLanguage language = ClassicLanguage::english;
    CampaignStoryChoiceAction last_choice_action = CampaignStoryChoiceAction::none;
    std::size_t page_index = 0u;
    std::size_t page_count = 0u;
    std::uint16_t dwell_frames_total = 0u;
    std::uint16_t dwell_frames_remaining = 0u;
    std::string_view scene_or_beat_id{};
    std::string_view speaker_id{};
    std::string_view speaker_name{};
    std::string_view dialogue_text{};
    std::string_view arc_title{};
    std::string_view stage_title{};
    std::string_view opponent_name{};
    std::string_view bgm_theme{};
    std::string_view sfx_cue{};
    std::string_view tactical_hint{};
    std::string_view next_stage_teaser{};
    std::string_view special_cue_id{};
    std::string_view special_cue_move_key{};
    std::string_view special_cue_caption{};
    std::array<CampaignStoryChoice, 4> choices{};
    std::size_t choice_count = 0u;
};

std::string_view to_string(StoryFlowPhase phase) noexcept;
std::string_view to_string(CampaignStoryChoiceAction action) noexcept;
bool has_campaign_arc_ending(std::uint8_t stage) noexcept;
std::size_t campaign_arc_ending_page_count(std::uint8_t stage) noexcept;
const CampaignStoryChoice* find_story_choice(
    const ClassicStoryFlowView& view,
    CampaignStoryChoiceAction action) noexcept;

// Writes deterministic UTF-8 JSON for `view` into `out_buf` (`out_cap` bytes) without
// heap allocations. Atomic: on null buffer or insufficient capacity (needs written + 1 for NUL),
// returns false leaving `out_buf` untouched and sets `*bytes_written_out` to required byte length.
bool export_story_flow_state_json(
    const ClassicStoryFlowView& view,
    char* out_buf,
    std::size_t out_cap,
    std::size_t* bytes_written_out = nullptr) noexcept;

// Zero-alloc steady-state campaign-to-match story flow bridge consuming the
// 34-stage catalog + optional pre-cached custom story_pack.json overrides +
// multi-page arc ending epilogues (Stages 6, 15, 34) + atomic POD snapshots.
class ClassicStoryFlowController {
public:
    void set_language(ClassicLanguage language) noexcept { language_ = language; }
    ClassicLanguage language() const noexcept { return language_; }

    void set_auto_advance(bool enabled) noexcept { auto_advance_enabled_ = enabled; }
    bool auto_advance() const noexcept { return auto_advance_enabled_; }

    // Atomic custom story_pack.json / override JSON attachment.
    // On invalid JSON or UTF-8 errors, existing overrides remain unchanged and false is returned.
    bool attach_custom_story_pack_json(std::string_view json_utf8, std::string* error_out = nullptr);
    void clear_custom_story_pack() noexcept;
    bool has_custom_story_pack() const noexcept { return has_custom_pack_; }
    std::string_view custom_pack_id() const noexcept { return custom_pack_id_; }
    std::size_t cached_override_count() const noexcept { return overridden_beats_.size(); }

    // Stage lifecycle drivers (zero heap allocations in steady loop).
    // Invalid stages (<1 or >34) return false atomically without mutating controller state.
    bool begin_stage(std::uint8_t stage, bool play_milestone_intro = true) noexcept;
    bool trigger_halftime(std::uint8_t home_goals, std::uint8_t away_goals) noexcept;
    bool trigger_rival_showdown(bool include_special_cue = true) noexcept;
    bool trigger_post_match(
        std::uint8_t home_goals,
        std::uint8_t away_goals,
        bool home_won_shootout = false) noexcept;

    // Advances page/phase. Returns true if an overlay transition occurred.
    bool advance() noexcept;

    // Advances auto-dwell timer by one 60Hz frame and auto-advances when dwell hits 0.
    // Returns true if an auto-advance transition occurred on this tick.
    bool tick_frame() noexcept;

    // Applies an enabled trilingual action choice prompt (Next Stage / Review Tactics /
    // View Campaign Password / Retry Match) cleanly with zero heap allocations.
    // Returns false atomically if the choice is unavailable or invalid for the active state.
    bool select_choice(CampaignStoryChoiceAction action) noexcept;

    // Skips the current overlay phase cleanly.
    bool skip() noexcept;

    void reset() noexcept;

    // Zero-alloc POD save/restore snapshot with FNV-1a checksum and atomic rollback.
    ClassicStoryFlowSnapshot export_snapshot() const noexcept;
    bool restore_snapshot(const ClassicStoryFlowSnapshot& snapshot) noexcept;

    StoryFlowPhase phase() const noexcept { return phase_; }
    std::uint8_t current_stage() const noexcept { return stage_ ? stage_->stage : 0u; }
    CampaignStoryChoiceAction last_choice_action() const noexcept { return last_choice_action_; }
    bool password_prompt_open() const noexcept { return password_prompt_open_; }
    bool tactical_hint_pinned() const noexcept { return tactical_hint_pinned_; }
    ClassicStoryFlowView current_view() const noexcept;

private:
    const CampaignStoryBeat* resolve_beat_ptr(
        StoryBeatKind kind,
        StoryScoreCondition cond) const noexcept;
    void enter_beat_phase(
        StoryFlowPhase next_phase,
        StoryBeatKind kind,
        StoryScoreCondition cond,
        bool show_special_cue) noexcept;
    bool enter_pre_match_phase() noexcept;
    bool enter_arc_ending_phase() noexcept;
    std::uint64_t compute_custom_pack_hash() const noexcept;

    ClassicLanguage language_ = ClassicLanguage::english;
    bool auto_advance_enabled_ = true;

    bool has_custom_pack_ = false;
    std::string custom_pack_id_{};
    std::vector<CampaignStoryBeat> overridden_beats_{};

    const CampaignStageStory* stage_ = nullptr;
    const CampaignStoryBeat* active_beat_ = nullptr;
    ClassicCampaignScenePlayer scene_player_{};
    std::size_t arc_ending_page_index_ = 0u;
    StoryFlowPhase phase_ = StoryFlowPhase::idle;
    StoryScoreCondition score_condition_ = StoryScoreCondition::any;
    CampaignStoryChoiceAction last_choice_action_ = CampaignStoryChoiceAction::none;
    std::uint16_t dwell_total_ = 0u;
    std::uint16_t dwell_remaining_ = 0u;
    bool special_cue_active_ = false;
    bool skipped_ = false;
    bool tactical_hint_pinned_ = false;
    bool password_prompt_open_ = false;
};

bool export_story_flow_state_json(
    const ClassicStoryFlowController& controller,
    char* out_buf,
    std::size_t out_cap,
    std::size_t* bytes_written_out = nullptr) noexcept;

} // namespace captain
