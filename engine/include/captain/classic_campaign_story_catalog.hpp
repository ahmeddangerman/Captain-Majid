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
    std::string speaker_id{};
    CampaignStoryText speaker_name{};
    StoryPortraitExpression portrait_expression = StoryPortraitExpression::neutral;
    CampaignStoryText text{};
};

struct CampaignStageStory {
    std::uint8_t stage = 1u; // 1..34
    CampaignStoryArc arc = CampaignStoryArc::sao_paulo;
    std::uint8_t opponent_team_id = 3u; // stage + 2 (3..36)
    CampaignStoryText arc_title{};
    CampaignStoryText stage_title{};
    CampaignStoryText opponent_name{};
    std::string rival_ace_id{};
    std::vector<CampaignStoryBeat> beats{};
};

constexpr bool is_valid_campaign_stage(std::uint8_t stage) noexcept {
    return stage >= kMinCampaignStoryStage && stage <= kMaxCampaignStoryStage;
}

constexpr bool is_story_language_rtl(ClassicLanguage language) noexcept {
    return is_classic_rtl(language);
}

// Throws std::invalid_argument if stage is outside 1..34.
CampaignStoryArc campaign_arc_for_stage(std::uint8_t stage);

std::string_view to_string(CampaignStoryArc arc) noexcept;
std::string_view to_string(StoryBeatKind kind) noexcept;
std::string_view to_string(StoryPortraitExpression expression) noexcept;

std::optional<CampaignStoryArc> parse_campaign_story_arc(std::string_view text) noexcept;
std::optional<StoryBeatKind> parse_story_beat_kind(std::string_view text) noexcept;
std::optional<StoryPortraitExpression> parse_story_portrait_expression(std::string_view text) noexcept;

std::string_view localized_story_text(const CampaignStoryText& text, ClassicLanguage language) noexcept;

// Returns the full immutable 34-stage Vanilla Classic campaign story & interlude catalog.
const std::vector<CampaignStageStory>& classic_campaign_story_catalog();

// Stage lookups (1..34). `get_*` throws std::invalid_argument on out-of-range stage;
// `find_*` returns nullptr without throwing.
const CampaignStageStory& get_campaign_stage_story(std::uint8_t stage);
const CampaignStageStory* find_campaign_stage_story(std::uint8_t stage) noexcept;

// Queries beats for a stage (1..34), optionally filtered by beat kind.
// Throws std::invalid_argument if stage is outside 1..34.
std::vector<CampaignStoryBeat> query_campaign_story_beats(
    std::uint8_t stage,
    std::optional<StoryBeatKind> kind = std::nullopt);

// Returns nullptr if stage is invalid or beat kind is absent.
const CampaignStoryBeat* find_campaign_story_beat(
    std::uint8_t stage,
    StoryBeatKind kind) noexcept;

std::vector<const CampaignStageStory*> query_campaign_stages_by_arc(CampaignStoryArc arc);
std::vector<CampaignStoryBeat> query_campaign_beats_by_speaker(std::string_view speaker_id);

// Validates stage coverage (1..34), arc assignments, beat completeness, UTF-8 validity,
// expression values, Arabic/Japanese script presence, and Arabic directional isolation.
// Throws std::invalid_argument on any violation.
void validate_campaign_story_catalog(const std::vector<CampaignStageStory>& stages);

// Deterministic canonical JSON export of the 34-stage catalog.
std::string export_campaign_story_catalog_json();
std::string export_campaign_story_catalog_json(const std::vector<CampaignStageStory>& stages);

} // namespace captain
