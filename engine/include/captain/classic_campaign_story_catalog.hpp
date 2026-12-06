#pragma once

#include "captain/classic_localization.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

inline constexpr std::uint8_t kMinCampaignStoryStage = 1u;
inline constexpr std::uint8_t kMaxCampaignStoryStage = 34u;
inline constexpr std::size_t kTotalCampaignStoryStages = 34u;
inline constexpr std::size_t kBeatsPerCampaignStage = 8u;
inline constexpr std::size_t kTotalMilestoneScenes = 8u;

// UI box display-column budgets (halfwidth=1, fullwidth CJK/Kana/Kanji=2, bidi Cf/combining=0).
inline constexpr std::size_t kMaxStoryBeatDisplayColumns = 132u;
inline constexpr std::size_t kMaxSpecialCueDisplayColumns = 72u;
inline constexpr std::size_t kMaxStoryTitleDisplayColumns = 64u;

inline constexpr std::uint16_t kMinStoryDwellFrames = 90u;
inline constexpr std::uint16_t kMaxStoryDwellFrames = 360u;

enum class CampaignStoryArc : std::uint8_t {
    sao_paulo = 0,   // Stages 1..6 (Rio Cup)
    japan_youth = 1, // Stages 7..15 (High School Nationals & Japan Cup)
    world_youth = 2  // Stages 16..34 (World Youth Showdown, Qualifiers & Finals)
};

enum class StoryBeatKind : std::uint8_t {
    pre_match = 0,
    halftime = 1,
    rival_showdown = 2,
    post_match = 3
};

enum class StoryScoreCondition : std::uint8_t {
    any = 0,          // pre_match / rival_showdown
    leading = 1,      // halftime: home_goals > away_goals
    tied = 2,         // halftime: home_goals == away_goals
    trailing = 3,     // halftime: home_goals < away_goals
    victory = 4,      // post_match: home_goals - away_goals >= 2
    narrow_win = 5,   // post_match: 1-goal win or shootout victory
    defeat_retry = 6  // post_match: loss or shootout defeat
};

enum class StoryPortraitExpression : std::uint8_t {
    neutral = 0,
    determined = 1,
    shocked = 2,
    shouting = 3,
    smiling = 4,
    exhausted = 5
};

struct CampaignStoryText {
    std::string en{};
    std::string ar{};
    std::string ja{};

    bool operator==(const CampaignStoryText& other) const noexcept {
        return en == other.en && ar == other.ar && ja == other.ja;
    }
    bool operator!=(const CampaignStoryText& other) const noexcept {
        return !(*this == other);
    }
};

struct CampaignStoryBeat {
    std::string beat_id{};
    StoryBeatKind kind = StoryBeatKind::pre_match;
    StoryScoreCondition score_condition = StoryScoreCondition::any;
    std::string speaker_id{};
    CampaignStoryText speaker_name{};
    StoryPortraitExpression portrait_expression = StoryPortraitExpression::neutral;
    std::string bgm_theme{};
    std::string sfx_cue{};
    std::uint16_t dwell_frames = 180u;
    CampaignStoryText text{};
};

struct CampaignRivalSpecialCue {
    std::string cue_id{};
    std::string trigger_move_key{};
    std::string speaker_id{};
    CampaignStoryText speaker_name{};
    StoryPortraitExpression portrait_expression = StoryPortraitExpression::shouting;
    CampaignStoryText caption{};
};

struct CampaignStageStory {
    std::uint8_t stage = 1u; // 1..34
    CampaignStoryArc arc = CampaignStoryArc::sao_paulo;
    std::uint8_t opponent_team_id = 3u; // stage + 2 (3..36)
    CampaignStoryText arc_title{};
    CampaignStoryText stage_title{};
    CampaignStoryText opponent_name{};
    std::string rival_ace_id{};
    CampaignRivalSpecialCue rival_special_cue{};
    CampaignStoryText halftime_tactical_hint{};
    CampaignStoryText next_stage_teaser{};
    std::vector<CampaignStoryBeat> beats{};
};

struct CampaignMilestoneScenePage {
    std::string speaker_id{};
    CampaignStoryText speaker_name{};
    StoryPortraitExpression portrait_expression = StoryPortraitExpression::neutral;
    std::string bgm_theme{};
    std::string sfx_cue{};
    std::uint16_t dwell_frames = 180u;
    CampaignStoryText text{};
};

struct CampaignMilestoneScene {
    std::string scene_id{};
    std::uint8_t stage = 1u;
    CampaignStoryArc arc = CampaignStoryArc::sao_paulo;
    bool skippable = true;
    CampaignStoryText scene_title{};
    std::vector<CampaignMilestoneScenePage> pages{};
};

struct CampaignStoryMatchContext {
    std::uint8_t stage = 1u;
    StoryBeatKind kind = StoryBeatKind::pre_match;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    bool home_won_shootout = false;
};

struct CampaignStoryBeatOverride {
    std::string beat_id{};
    std::uint8_t stage = 0u; // 0 = match by beat_id only; 1..34 = stage filter
    std::optional<StoryBeatKind> kind{};
    std::optional<StoryScoreCondition> score_condition{};
    std::optional<std::string> speaker_id{};
    std::optional<CampaignStoryText> speaker_name{};
    std::optional<StoryPortraitExpression> portrait_expression{};
    std::optional<std::string> bgm_theme{};
    std::optional<std::string> sfx_cue{};
    std::optional<std::uint16_t> dwell_frames{};
    std::optional<CampaignStoryText> text{};
};

struct CampaignStoryOverridePack {
    std::string pack_id{};
    std::vector<CampaignStoryBeatOverride> overrides{};
};

// Deterministic multi-page player for key milestone scenes (Stages 1, 6, 7, 15, 16, 25, 33, 34).
class ClassicCampaignScenePlayer {
public:
    bool start_scene(std::uint8_t stage) noexcept;
    bool start_scene_by_id(std::string_view scene_id) noexcept;
    bool advance_page() noexcept;
    bool skip_scene() noexcept;
    void reset() noexcept;

    bool active() const noexcept { return scene_ != nullptr && !finished_; }
    bool finished() const noexcept { return finished_; }
    bool skipped() const noexcept { return skipped_; }
    std::uint8_t current_stage() const noexcept { return scene_ ? scene_->stage : 0u; }
    std::string_view current_scene_id() const noexcept {
        return scene_ ? std::string_view(scene_->scene_id) : std::string_view{};
    }
    std::size_t current_page_index() const noexcept { return page_index_; }
    std::size_t page_count() const noexcept { return scene_ ? scene_->pages.size() : 0u; }
    const CampaignMilestoneScene* current_scene() const noexcept { return scene_; }
    const CampaignMilestoneScenePage* current_page() const noexcept;
    std::uint16_t current_page_dwell_frames() const noexcept;

private:
    const CampaignMilestoneScene* scene_ = nullptr;
    std::size_t page_index_ = 0u;
    bool finished_ = false;
    bool skipped_ = false;
};

constexpr bool is_valid_campaign_stage(std::uint8_t stage) noexcept {
    return stage >= kMinCampaignStoryStage && stage <= kMaxCampaignStoryStage;
}

constexpr bool is_story_language_rtl(ClassicLanguage language) noexcept {
    return is_classic_rtl(language);
}

// Throws std::invalid_argument if stage is outside 1..34.
CampaignStoryArc campaign_arc_for_stage(std::uint8_t stage);

// Deterministic condition resolution for halftime and post-match score states.
StoryScoreCondition resolve_story_score_condition(
    StoryBeatKind kind,
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    bool home_won_shootout = false) noexcept;

std::string_view to_string(CampaignStoryArc arc) noexcept;
std::string_view to_string(StoryBeatKind kind) noexcept;
std::string_view to_string(StoryScoreCondition condition) noexcept;
std::string_view to_string(StoryPortraitExpression expression) noexcept;

std::optional<CampaignStoryArc> parse_campaign_story_arc(std::string_view text) noexcept;
std::optional<StoryBeatKind> parse_story_beat_kind(std::string_view text) noexcept;
std::optional<StoryScoreCondition> parse_story_score_condition(std::string_view text) noexcept;
std::optional<StoryPortraitExpression> parse_story_portrait_expression(std::string_view text) noexcept;

std::string_view localized_story_text(const CampaignStoryText& text, ClassicLanguage language) noexcept;

// Computes display columns (CJK/Kana/Kanji=2, bidi Cf/combining=0, other=1).
// Throws std::invalid_argument on invalid UTF-8.
std::size_t measure_story_display_columns(std::string_view utf8);

// Returns the full immutable 34-stage Vanilla Classic campaign story & interlude catalog.
const std::vector<CampaignStageStory>& classic_campaign_story_catalog();

// Returns the immutable multi-page milestone scenes (Stages 1, 6, 7, 15, 16, 25, 33, 34).
const std::vector<CampaignMilestoneScene>& classic_campaign_milestone_scenes();
const CampaignMilestoneScene* find_campaign_milestone_scene(std::uint8_t stage) noexcept;
const CampaignMilestoneScene* find_campaign_milestone_scene_by_id(std::string_view scene_id) noexcept;
const CampaignMilestoneScene& get_campaign_milestone_scene(std::uint8_t stage);

// Stage lookups (1..34). `get_*` throws std::invalid_argument on out-of-range stage;
// `find_*` returns nullptr without throwing.
const CampaignStageStory& get_campaign_stage_story(std::uint8_t stage);
const CampaignStageStory* find_campaign_stage_story(std::uint8_t stage) noexcept;

const CampaignRivalSpecialCue& get_rival_special_cue(std::uint8_t stage);
const CampaignRivalSpecialCue* find_rival_special_cue(std::uint8_t stage) noexcept;

const CampaignStoryText& get_halftime_tactical_hint(std::uint8_t stage);
const CampaignStoryText& get_next_stage_teaser(std::uint8_t stage);

// Queries beats for a stage (1..34), optionally filtered by beat kind and/or score condition.
// Throws std::invalid_argument if stage is outside 1..34.
std::vector<CampaignStoryBeat> query_campaign_story_beats(
    std::uint8_t stage,
    std::optional<StoryBeatKind> kind = std::nullopt,
    std::optional<StoryScoreCondition> condition = std::nullopt);

// Returns nullptr if stage is invalid or beat kind/condition is absent.
const CampaignStoryBeat* find_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind) noexcept;

const CampaignStoryBeat* find_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind,
    StoryScoreCondition condition) noexcept;

// Deterministic halftime/post-match/pre-match/rival beat resolver for any match state.
// Throws std::invalid_argument if stage is outside 1..34.
const CampaignStoryBeat& resolve_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind,
    std::uint8_t home_goals = 0u,
    std::uint8_t away_goals = 0u,
    bool home_won_shootout = false);

const CampaignStoryBeat& resolve_campaign_story_beat(const CampaignStoryMatchContext& context);

// Parses a custom `story_pack.json` / override pack JSON string.
// Supports both {"overrides":[...]} and {"scenes":[{"scene_id":...,"lines":[...]}]} schemas.
// Throws std::invalid_argument on invalid JSON syntax or invalid UTF-8.
CampaignStoryOverridePack parse_campaign_story_override_json(std::string_view json_utf8);

// Resolves a conditional beat with optional custom override pack, preserving built-in
// 34-stage AR/EN/JA fallback for any omitted, empty, or invalid override field.
// Throws std::invalid_argument only if context.stage is outside 1..34.
CampaignStoryBeat resolve_campaign_beat_with_override(
    const CampaignStoryMatchContext& context,
    const CampaignStoryOverridePack* override_pack);

CampaignStoryBeat resolve_campaign_beat_with_override(
    std::uint8_t stage,
    StoryBeatKind kind,
    std::uint8_t home_goals,
    std::uint8_t away_goals,
    bool home_won_shootout,
    std::string_view custom_story_pack_json);

std::vector<const CampaignStageStory*> query_campaign_stages_by_arc(CampaignStoryArc arc);
std::vector<CampaignStoryBeat> query_campaign_beats_by_speaker(std::string_view speaker_id);

// Validates stage coverage (1..34), arc assignments, all 8 conditional beats & rival special cues,
// tactical hints, next-stage teasers, milestone scenes, UTF-8 validity, expression values,
// Arabic/Japanese script presence, balanced Arabic directional isolates, and UI display-column budgets.
// Throws std::invalid_argument on any violation.
void validate_campaign_story_catalog(const std::vector<CampaignStageStory>& stages);
void validate_campaign_milestone_scenes(const std::vector<CampaignMilestoneScene>& scenes);

// Deterministic canonical JSON export of the 34-stage catalog + milestone scenes.
std::string export_campaign_story_catalog_json();
std::string export_campaign_story_catalog_json(const std::vector<CampaignStageStory>& stages);

// Exports a creator starter template JSON slice for stages [stage_start..stage_end] (1..34)
// compatible with parse_campaign_story_override_json(...) round-trip.
// Throws std::invalid_argument if stage_start < 1, stage_end > 34, or stage_start > stage_end.
std::string export_mod_kit_story_template_json(std::uint8_t stage_start, std::uint8_t stage_end);

} // namespace captain
