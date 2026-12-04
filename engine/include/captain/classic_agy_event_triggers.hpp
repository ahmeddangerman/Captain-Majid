#pragma once

#include "captain/classic_agy_match_stats.hpp"
#include "captain/classic_localization.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace captain {

class ClassicTriggerJsonError : public std::invalid_argument {
public:
    std::size_t line = 0;
    std::size_t column = 0;

    ClassicTriggerJsonError(std::size_t line_in, std::size_t column_in, const std::string& detail);
};

// Validates strict UTF-8 encoding (rejects overlong forms, UTF-16 surrogates, > U+10FFFF, and truncation).
bool is_valid_utf8(std::string_view text) noexcept;

// Returns true when UTF-8 text contains at least one Arabic script codepoint.
bool classic_text_contains_arabic(std::string_view utf8_text) noexcept;

struct ClassicLocalizedText {
    std::string en{};
    std::string ar{};
    std::string ja{};

    std::string_view for_language(ClassicLanguage language) const noexcept;
    static constexpr bool is_rtl(ClassicLanguage language) noexcept {
        return is_classic_rtl(language);
    }

    friend bool operator==(const ClassicLocalizedText& lhs, const ClassicLocalizedText& rhs) noexcept;
    friend bool operator!=(const ClassicLocalizedText& lhs, const ClassicLocalizedText& rhs) noexcept;
};

enum class ClassicTriggerPeriod : std::uint8_t {
    first_half = 1,
    second_half = 2,
    extra_first_half = 3,
    extra_second_half = 4,
    penalty_shootout = 5
};

constexpr ClassicTriggerPeriod to_trigger_period(ClassicMatchPeriod period) noexcept {
    return static_cast<ClassicTriggerPeriod>(static_cast<std::uint8_t>(period) + 1u);
}

enum class ClassicMatchEventKind : std::uint8_t {
    none = 0,
    kickoff = 1,
    halftime = 2,
    fulltime = 3,
    extra_time_start = 4,
    penalty_start = 5,
    encounter_start = 6,
    shot_fired = 7,
    keeper_duel = 8,
    goal_scored = 9,
    foul_called = 10,
    pass_completed = 11,
    interception = 12
};

enum class ClassicComparisonOp : std::uint8_t {
    eq = 0,
    lt = 1,
    le = 2,
    gt = 3,
    ge = 4
};

enum class ClassicPossessionSide : std::uint8_t {
    none = 0,
    home = 1,
    away = 2
};

enum class ClassicPossessionFilter : std::uint8_t {
    any = 0,
    home = 1,
    away = 2
};

enum class ClassicTriggerTeamSide : std::uint8_t {
    home = 0,
    away = 1
};

enum class ClassicStatThresholdKind : std::uint8_t {
    goals = 0,
    shots = 1,
    shots_on_target = 2,
    keeper_saves = 3,
    possession_ticks = 4,
    possession_percent = 5,
    passes_attempted = 6,
    passes_completed = 7,
    interceptions = 8,
    special_moves = 9,
    fouls = 10,
    actor_stamina = 11,
    actor_shot_power_bonus = 12,
    actor_tackle_bonus = 13,
    actor_speed_bonus = 14
};

enum class ClassicConditionKind : std::uint8_t {
    all_of = 0,
    any_of = 1,
    match_event = 2,
    period_equals = 3,
    clock_range = 4,
    score_state = 5,
    ball_in_zone = 6,
    actor_check = 7,
    stat_threshold = 8
};

enum class ClassicActorStatKind : std::uint8_t {
    stamina = 0,
    shot_power_bonus = 1,
    tackle_bonus = 2,
    speed_bonus = 3
};

enum class ClassicForcedMatchResult : std::uint8_t {
    none = 0,
    home_win = 1,
    away_win = 2,
    draw = 3
};

enum class ClassicTriggerActionKind : std::uint8_t {
    play_cutscene = 0,
    show_banner_dialogue = 1,
    modify_actor_stat = 2,
    unlock_or_lock_special_move = 3,
    switch_audio_track = 4,
    switch_shader_preset = 5,
    complete_objective = 6,
    force_match_result = 7
};

enum class ClassicFirePolicy : std::uint8_t {
    once_per_match = 0,
    once_per_period = 1,
    cooldown_ticks = 2,
    every_match = 3
};

struct ClassicMatchEventCondition {
    ClassicMatchEventKind event = ClassicMatchEventKind::kickoff;

    friend bool operator==(const ClassicMatchEventCondition& lhs, const ClassicMatchEventCondition& rhs) noexcept;
    friend bool operator!=(const ClassicMatchEventCondition& lhs, const ClassicMatchEventCondition& rhs) noexcept;
};

struct ClassicPeriodCondition {
    std::uint8_t period = 1; // 1..5 (5 = penalty shootout)

    friend bool operator==(const ClassicPeriodCondition& lhs, const ClassicPeriodCondition& rhs) noexcept;
    friend bool operator!=(const ClassicPeriodCondition& lhs, const ClassicPeriodCondition& rhs) noexcept;
};

struct ClassicClockRangeCondition {
    std::uint32_t min_ticks = 0;
    std::uint32_t max_ticks = 0;

    friend bool operator==(const ClassicClockRangeCondition& lhs, const ClassicClockRangeCondition& rhs) noexcept;
    friend bool operator!=(const ClassicClockRangeCondition& lhs, const ClassicClockRangeCondition& rhs) noexcept;
};

// Goal difference is evaluated as (home_goals - away_goals), e.g., trailing by >= 1 goal is diff_op=le, diff_target=-1.
struct ClassicScoreStateCondition {
    std::optional<std::uint16_t> home_min{};
    std::optional<std::uint16_t> away_min{};
    std::optional<ClassicComparisonOp> diff_op{};
    std::int32_t diff_target = 0;

    friend bool operator==(const ClassicScoreStateCondition& lhs, const ClassicScoreStateCondition& rhs) noexcept;
    friend bool operator!=(const ClassicScoreStateCondition& lhs, const ClassicScoreStateCondition& rhs) noexcept;
};

struct ClassicBallZoneCondition {
    std::int32_t x_min = 0;
    std::int32_t x_max = 0;
    std::int32_t y_min = 0;
    std::int32_t y_max = 0;

    friend bool operator==(const ClassicBallZoneCondition& lhs, const ClassicBallZoneCondition& rhs) noexcept;
    friend bool operator!=(const ClassicBallZoneCondition& lhs, const ClassicBallZoneCondition& rhs) noexcept;
};

struct ClassicActorCheckCondition {
    std::optional<std::uint16_t> carrier_id{};
    std::optional<std::uint16_t> attacker_id{};
    std::optional<std::uint16_t> defender_id{};
    std::optional<std::uint16_t> keeper_id{};
    std::optional<std::uint16_t> scorer_id{};
    ClassicPossessionFilter possession_side = ClassicPossessionFilter::any;

    friend bool operator==(const ClassicActorCheckCondition& lhs, const ClassicActorCheckCondition& rhs) noexcept;
    friend bool operator!=(const ClassicActorCheckCondition& lhs, const ClassicActorCheckCondition& rhs) noexcept;
};

struct ClassicStatThresholdCondition {
    ClassicStatThresholdKind stat = ClassicStatThresholdKind::passes_completed;
    std::optional<ClassicTriggerTeamSide> side{}; // Required for team stats, omitted for actor stats
    std::optional<std::uint16_t> actor_id{};      // Required for actor stats, omitted for team stats
    ClassicComparisonOp op = ClassicComparisonOp::ge;
    std::int32_t value = 0;

    friend bool operator==(const ClassicStatThresholdCondition& lhs, const ClassicStatThresholdCondition& rhs) noexcept;
    friend bool operator!=(const ClassicStatThresholdCondition& lhs, const ClassicStatThresholdCondition& rhs) noexcept;
};

using ClassicConditionPayload = std::variant<
    std::monostate,
    ClassicMatchEventCondition,
    ClassicPeriodCondition,
    ClassicClockRangeCondition,
    ClassicScoreStateCondition,
    ClassicBallZoneCondition,
    ClassicActorCheckCondition,
    ClassicStatThresholdCondition>;

struct ClassicTriggerCondition {
    ClassicConditionKind kind = ClassicConditionKind::all_of;
    bool negate = false;
    std::vector<ClassicTriggerCondition> children{};
    ClassicConditionPayload payload{};

    static ClassicTriggerCondition make_all_of(std::vector<ClassicTriggerCondition> items, bool negate_result = false);
    static ClassicTriggerCondition make_any_of(std::vector<ClassicTriggerCondition> items, bool negate_result = false);
    static ClassicTriggerCondition make_match_event(ClassicMatchEventKind event, bool negate_result = false);
    static ClassicTriggerCondition make_period_equals(std::uint8_t period, bool negate_result = false);
    static ClassicTriggerCondition make_clock_range(std::uint32_t min_ticks, std::uint32_t max_ticks, bool negate_result = false);
    static ClassicTriggerCondition make_score_state(ClassicScoreStateCondition score, bool negate_result = false);
    static ClassicTriggerCondition make_ball_in_zone(ClassicBallZoneCondition zone, bool negate_result = false);
    static ClassicTriggerCondition make_actor_check(ClassicActorCheckCondition actors, bool negate_result = false);
    static ClassicTriggerCondition make_stat_threshold(ClassicStatThresholdCondition threshold, bool negate_result = false);

    friend bool operator==(const ClassicTriggerCondition& lhs, const ClassicTriggerCondition& rhs);
    friend bool operator!=(const ClassicTriggerCondition& lhs, const ClassicTriggerCondition& rhs);
};

struct ClassicPlayCutsceneAction {
    std::string scene_id{};
    bool pause_clock = true;

    friend bool operator==(const ClassicPlayCutsceneAction& lhs, const ClassicPlayCutsceneAction& rhs);
    friend bool operator!=(const ClassicPlayCutsceneAction& lhs, const ClassicPlayCutsceneAction& rhs);
};

struct ClassicShowBannerDialogueAction {
    std::uint16_t speaker_id = 0;
    std::uint32_t duration_frames = 180;
    ClassicLocalizedText text{};

    friend bool operator==(const ClassicShowBannerDialogueAction& lhs, const ClassicShowBannerDialogueAction& rhs);
    friend bool operator!=(const ClassicShowBannerDialogueAction& lhs, const ClassicShowBannerDialogueAction& rhs);
};

struct ClassicModifyActorStatAction {
    std::uint16_t actor_id = 0;
    ClassicActorStatKind stat_kind = ClassicActorStatKind::stamina;
    std::int32_t delta = 0;
    std::int32_t clamp_min = 0;
    std::int32_t clamp_max = 0;

    friend bool operator==(const ClassicModifyActorStatAction& lhs, const ClassicModifyActorStatAction& rhs) noexcept;
    friend bool operator!=(const ClassicModifyActorStatAction& lhs, const ClassicModifyActorStatAction& rhs) noexcept;
};

struct ClassicUnlockSpecialMoveAction {
    std::uint16_t actor_id = 0;
    std::string move_id{};
    bool unlocked = true;

    friend bool operator==(const ClassicUnlockSpecialMoveAction& lhs, const ClassicUnlockSpecialMoveAction& rhs);
    friend bool operator!=(const ClassicUnlockSpecialMoveAction& lhs, const ClassicUnlockSpecialMoveAction& rhs);
};

struct ClassicSwitchAudioTrackAction {
    std::string track_id{};

    friend bool operator==(const ClassicSwitchAudioTrackAction& lhs, const ClassicSwitchAudioTrackAction& rhs);
    friend bool operator!=(const ClassicSwitchAudioTrackAction& lhs, const ClassicSwitchAudioTrackAction& rhs);
};

struct ClassicSwitchShaderPresetAction {
    std::string preset_id{};

    friend bool operator==(const ClassicSwitchShaderPresetAction& lhs, const ClassicSwitchShaderPresetAction& rhs);
    friend bool operator!=(const ClassicSwitchShaderPresetAction& lhs, const ClassicSwitchShaderPresetAction& rhs);
};

struct ClassicCompleteObjectiveAction {
    std::string objective_id{};
    std::uint32_t reward_xp = 0;
    ClassicLocalizedText completion_text{};

    friend bool operator==(const ClassicCompleteObjectiveAction& lhs, const ClassicCompleteObjectiveAction& rhs);
    friend bool operator!=(const ClassicCompleteObjectiveAction& lhs, const ClassicCompleteObjectiveAction& rhs);
};

struct ClassicForceMatchResultAction {
    ClassicForcedMatchResult result = ClassicForcedMatchResult::none;

    friend bool operator==(const ClassicForceMatchResultAction& lhs, const ClassicForceMatchResultAction& rhs) noexcept;
    friend bool operator!=(const ClassicForceMatchResultAction& lhs, const ClassicForceMatchResultAction& rhs) noexcept;
};

using ClassicActionPayload = std::variant<
    ClassicPlayCutsceneAction,
    ClassicShowBannerDialogueAction,
    ClassicModifyActorStatAction,
    ClassicUnlockSpecialMoveAction,
    ClassicSwitchAudioTrackAction,
    ClassicSwitchShaderPresetAction,
    ClassicCompleteObjectiveAction,
    ClassicForceMatchResultAction>;

struct ClassicTriggerAction {
    ClassicTriggerActionKind kind = ClassicTriggerActionKind::play_cutscene;
    ClassicActionPayload payload{};

    static ClassicTriggerAction play_cutscene(std::string scene_id, bool pause_clock = true);
    static ClassicTriggerAction show_banner_dialogue(std::uint16_t speaker_id, std::uint32_t duration_frames, ClassicLocalizedText text);
    static ClassicTriggerAction modify_actor_stat(
        std::uint16_t actor_id,
        ClassicActorStatKind stat_kind,
        std::int32_t delta,
        std::int32_t clamp_min,
        std::int32_t clamp_max);
    static ClassicTriggerAction unlock_or_lock_special_move(std::uint16_t actor_id, std::string move_id, bool unlocked);
    static ClassicTriggerAction switch_audio_track(std::string track_id);
    static ClassicTriggerAction switch_shader_preset(std::string preset_id);
    static ClassicTriggerAction complete_objective(std::string objective_id, std::uint32_t reward_xp, ClassicLocalizedText completion_text);
    static ClassicTriggerAction force_match_result(ClassicForcedMatchResult result);

    friend bool operator==(const ClassicTriggerAction& lhs, const ClassicTriggerAction& rhs);
    friend bool operator!=(const ClassicTriggerAction& lhs, const ClassicTriggerAction& rhs);
};

struct ClassicTriggerRule {
    std::string rule_id{};
    std::int32_t priority = 0;
    bool enabled = true;
    ClassicFirePolicy fire_policy = ClassicFirePolicy::once_per_match;
    std::uint32_t cooldown_ticks = 0;
    ClassicTriggerCondition when{};
    std::vector<ClassicTriggerAction> then{};

    friend bool operator==(const ClassicTriggerRule& lhs, const ClassicTriggerRule& rhs);
    friend bool operator!=(const ClassicTriggerRule& lhs, const ClassicTriggerRule& rhs);
};

struct ClassicMatchObservation {
    ClassicMatchEventKind event = ClassicMatchEventKind::none;
    std::uint8_t period = 1; // 1..5 (5 = penalty shootout)
    std::uint32_t clock_ticks = 0;
    std::uint32_t tick_advance = 1; // Elapsed simulation ticks since previous evaluation (for cooldowns)
    std::uint16_t home_goals = 0;
    std::uint16_t away_goals = 0;
    std::int32_t ball_x = 0;
    std::int32_t ball_y = 0;
    std::optional<std::uint16_t> carrier_id{};
    std::optional<std::uint16_t> attacker_id{};
    std::optional<std::uint16_t> defender_id{};
    std::optional<std::uint16_t> keeper_id{};
    std::optional<std::uint16_t> scorer_id{};
    ClassicPossessionSide possession_side = ClassicPossessionSide::none;
    ClassicMatchStats stats{};
    std::array<std::uint16_t, 2> team_fouls{}; // [0] home, [1] away
    std::map<std::uint16_t, std::int32_t> actor_stamina{};
};

struct ClassicActorStatModifier {
    std::uint16_t actor_id = 0;
    std::int32_t stamina_delta = 0;
    std::int32_t shot_power_bonus = 0;
    std::int32_t tackle_bonus = 0;
    std::int32_t speed_bonus = 0;

    friend bool operator==(const ClassicActorStatModifier& lhs, const ClassicActorStatModifier& rhs) noexcept;
    friend bool operator!=(const ClassicActorStatModifier& lhs, const ClassicActorStatModifier& rhs) noexcept;
};

struct ClassicSpecialMoveOverride {
    std::uint16_t actor_id = 0;
    std::string move_id{};
    bool unlocked = true;

    friend bool operator==(const ClassicSpecialMoveOverride& lhs, const ClassicSpecialMoveOverride& rhs);
    friend bool operator!=(const ClassicSpecialMoveOverride& lhs, const ClassicSpecialMoveOverride& rhs);
};

struct ClassicRuleCooldown {
    std::uint32_t rule_index = 0;
    std::uint32_t remaining_ticks = 0;

    friend bool operator==(const ClassicRuleCooldown& lhs, const ClassicRuleCooldown& rhs) noexcept;
    friend bool operator!=(const ClassicRuleCooldown& lhs, const ClassicRuleCooldown& rhs) noexcept;
};

struct ClassicFiredTriggerEffect {
    std::string rule_id{};
    std::uint32_t action_index = 0;
    ClassicTriggerActionKind kind = ClassicTriggerActionKind::play_cutscene;
    ClassicActionPayload action{};
    std::int32_t applied_delta = 0;
    std::optional<std::int32_t> new_value{};

    friend bool operator==(const ClassicFiredTriggerEffect& lhs, const ClassicFiredTriggerEffect& rhs);
    friend bool operator!=(const ClassicFiredTriggerEffect& lhs, const ClassicFiredTriggerEffect& rhs);
};

struct ClassicTriggerRuntimeState {
    std::vector<std::string> rule_ids{};
    std::vector<std::uint64_t> fired_rule_bits{};
    std::array<std::vector<std::uint64_t>, 5> period_fired_bits{};
    std::vector<std::string> objective_ids{};
    std::vector<std::uint64_t> awarded_objective_bits{};
    std::vector<ClassicRuleCooldown> cooldowns{};
    std::vector<ClassicActorStatModifier> stat_modifiers{};
    std::vector<ClassicSpecialMoveOverride> special_move_overrides{};
    std::optional<std::string> active_audio_track{};
    std::optional<std::string> active_shader_preset{};
    ClassicForcedMatchResult forced_match_result = ClassicForcedMatchResult::none;
    std::uint64_t awarded_xp_total = 0;

    bool has_rule_fired(std::string_view rule_id) const noexcept;
    bool has_rule_fired_in_period(std::string_view rule_id, std::uint8_t period) const noexcept;
    std::uint32_t rule_cooldown_remaining(std::string_view rule_id) const noexcept;
    bool has_awarded_objective(std::string_view objective_id) const noexcept;
    std::optional<ClassicActorStatModifier> actor_stat_modifier(std::uint16_t actor_id) const noexcept;
    std::optional<bool> special_move_override(std::uint16_t actor_id, std::string_view move_id) const noexcept;

    std::vector<std::uint8_t> serialize_state() const;
    static ClassicTriggerRuntimeState deserialize_state(const std::vector<std::uint8_t>& bytes);

    friend bool operator==(const ClassicTriggerRuntimeState& lhs, const ClassicTriggerRuntimeState& rhs);
    friend bool operator!=(const ClassicTriggerRuntimeState& lhs, const ClassicTriggerRuntimeState& rhs);
};

struct ClassicEventTriggerGraph {
    static constexpr std::uint32_t current_schema_version = 1u;

    std::uint32_t schema_version = current_schema_version;
    std::string graph_id{};
    std::vector<ClassicTriggerRule> rules{};

    ClassicTriggerRuntimeState create_runtime_state() const;
    void validate() const;

    // Rules execute in descending priority order (ties keep declaration order). Atomic on failure.
    std::vector<ClassicFiredTriggerEffect> evaluate_triggers(
        const ClassicMatchObservation& observation,
        ClassicTriggerRuntimeState& runtime) const;

    std::string to_json(int indent = 2) const;
    static ClassicEventTriggerGraph from_json(std::string_view json);

    friend bool operator==(const ClassicEventTriggerGraph& lhs, const ClassicEventTriggerGraph& rhs);
    friend bool operator!=(const ClassicEventTriggerGraph& lhs, const ClassicEventTriggerGraph& rhs);
};

ClassicEventTriggerGraph parse_trigger_graph_json(std::string_view json);
std::string to_json(const ClassicEventTriggerGraph& graph, int indent = 2);
void validate_trigger_graph(const ClassicEventTriggerGraph& graph);

std::vector<ClassicFiredTriggerEffect> evaluate_triggers(
    const ClassicEventTriggerGraph& graph,
    const ClassicMatchObservation& observation,
    ClassicTriggerRuntimeState& runtime);

std::vector<std::uint8_t> serialize_state(const ClassicTriggerRuntimeState& state);
ClassicTriggerRuntimeState deserialize_state(const std::vector<std::uint8_t>& bytes);
std::uint32_t classic_trigger_crc32(const std::uint8_t* data, std::size_t size) noexcept;

} // namespace captain
