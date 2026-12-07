#pragma once

#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/classic_localization.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace captain {

struct MatchRuntimeState;
struct ClassicMatchStats;
struct ClassicMatchFlowState;
struct ClassicBenchState;

inline constexpr std::size_t kClassicTutorialLessonCount = 8u;

enum class ClassicTutorialLessonId : std::uint8_t {
    movement = 0u,
    pass = 1u,
    dribble = 2u,
    tackle_block = 3u,
    shoot = 4u,
    special_move = 5u,
    halftime_tactics_subs = 6u,
    penalty_shootout = 7u
};

struct ClassicTutorialLessonSpec {
    ClassicTutorialLessonId id = ClassicTutorialLessonId::movement;
    std::string_view slug{};
    ClassicTrilingualText title{};
    ClassicTrilingualText objective{};
    ClassicTrilingualText controls_hint{};
    ClassicTrilingualText success_toast{};
};

// Strictly optional single-player tutorial state. Disabled by default so Classic Mode
// never forces tutorial overlays or intercepts gameplay inputs unless the player opts in.
struct ClassicTutorialState {
    bool enabled = false;
    bool paused = false;
    bool dismissed_permanently = false;
    ClassicTutorialLessonId active_lesson = ClassicTutorialLessonId::movement;
    std::uint8_t completed_mask = 0u; // bit i = lesson i completed
    std::uint8_t skipped_mask = 0u;   // bit i = lesson i skipped
    std::optional<ClassicTutorialLessonId> last_completed_toast{};

    bool is_lesson_completed(ClassicTutorialLessonId lesson) const noexcept;
    bool is_lesson_skipped(ClassicTutorialLessonId lesson) const noexcept;
    std::size_t completed_count() const noexcept;
    std::size_t skipped_count() const noexcept;
    bool all_completed() const noexcept;
    bool all_resolved() const noexcept;
    std::uint8_t completion_percent() const noexcept;
};

struct ClassicTutorialObservation {
    bool carrier_moved = false;
    bool pass_initiated = false;
    bool dribble_executed = false;
    bool tackle_or_block_executed = false;
    bool shot_attempted = false;
    bool special_move_triggered = false;
    bool tactics_or_sub_applied = false;
    bool penalty_kick_taken = false;
};

struct ClassicTutorialView {
    bool visible = false;
    bool right_to_left = false;
    bool paused = false;
    bool completed_all = false;
    bool current_completed = false;
    bool current_skipped = false;
    std::size_t lesson_index = 0u; // 0..7
    std::size_t total_lessons = kClassicTutorialLessonCount;
    std::size_t completed_count = 0u;
    std::size_t skipped_count = 0u;
    std::uint8_t completion_percent = 0u;
    ClassicTutorialLessonId lesson_id = ClassicTutorialLessonId::movement;
    std::string optional_badge{};
    std::string progress_label{};
    std::string title{};
    std::string objective{};
    std::string controls_hint{};
    std::string action_hints{};
    std::string status_toast{};
};

enum class ClassicTutorialError : std::uint8_t {
    ok = 0u,
    invalid_json = 1u,
    invalid_lesson = 2u
};

// Catalog & lesson metadata (all heavy strings/tables live out-of-line in .cpp).
const ClassicTutorialLessonSpec& classic_tutorial_lesson_spec(ClassicTutorialLessonId lesson) noexcept;
std::string_view classic_tutorial_lesson_slug(ClassicTutorialLessonId lesson) noexcept;
std::optional<ClassicTutorialLessonId> parse_classic_tutorial_lesson_slug(std::string_view slug) noexcept;

// Lifecycle & skip/resume controls.
ClassicTutorialState make_optional_classic_tutorial_state() noexcept;
void start_classic_tutorial(ClassicTutorialState& state,
                            ClassicTutorialLessonId start_at = ClassicTutorialLessonId::movement) noexcept;
void pause_classic_tutorial(ClassicTutorialState& state) noexcept;
bool resume_classic_tutorial(ClassicTutorialState& state) noexcept;
bool jump_classic_tutorial_lesson(ClassicTutorialState& state, ClassicTutorialLessonId lesson) noexcept;
bool skip_current_classic_tutorial_lesson(ClassicTutorialState& state) noexcept;
void skip_all_classic_tutorial_lessons(ClassicTutorialState& state) noexcept;
void reset_classic_tutorial(ClassicTutorialState& state) noexcept;
void clear_classic_tutorial_toast(ClassicTutorialState& state) noexcept;

// Extracts tutorial-relevant single-player observations from real Classic match state transitions.
ClassicTutorialObservation extract_tutorial_observation(
    const MatchRuntimeState& before,
    const MatchRuntimeState& after,
    const ClassicMatchStats* stats_before = nullptr,
    const ClassicMatchStats* stats_after = nullptr,
    const ClassicMatchFlowState* flow_before = nullptr,
    const ClassicMatchFlowState* flow_after = nullptr,
    const ClassicBenchState* bench_before = nullptr,
    const ClassicBenchState* bench_after = nullptr) noexcept;

// Checks whether a specific lesson's completion condition was satisfied by `obs`.
bool check_tutorial_lesson_condition(ClassicTutorialLessonId lesson,
                                     const ClassicTutorialObservation& obs) noexcept;

// Evaluates `obs` against the active tutorial lesson (when enabled && !paused).
// Returns true if a new lesson was completed on this step and advances `active_lesson`.
bool apply_tutorial_observation(ClassicTutorialState& state,
                                const ClassicTutorialObservation& obs) noexcept;

// Convenience one-shot match-step observer combining extraction and state progression.
bool observe_classic_tutorial_match_step(
    ClassicTutorialState& state,
    const MatchRuntimeState& before,
    const MatchRuntimeState& after,
    const ClassicMatchStats* stats_before = nullptr,
    const ClassicMatchStats* stats_after = nullptr,
    const ClassicMatchFlowState* flow_before = nullptr,
    const ClassicMatchFlowState* flow_after = nullptr,
    const ClassicBenchState* bench_before = nullptr,
    const ClassicBenchState* bench_after = nullptr) noexcept;

// Builds a trilingual EN / AR(RTL) / JA view-model with BiDi-safe visual ordering.
ClassicTutorialView build_classic_tutorial_view(const ClassicTutorialState& state,
                                                ClassicLanguage language);

// Deterministic JSON persistence (atomic on failure: `out` is left unchanged).
std::string serialize_classic_tutorial_state_json(const ClassicTutorialState& state);
ClassicTutorialError parse_classic_tutorial_state_json(std::string_view json,
                                                       ClassicTutorialState& out) noexcept;

struct ClassicTutorialSelfCheckReport {
    bool all_checks_passed = false;
    std::size_t lesson_count = kClassicTutorialLessonCount;
    std::size_t localized_en_count = 0u;
    std::size_t localized_ar_count = 0u;
    std::size_t localized_ja_count = 0u;
    std::size_t rtl_valid_count = 0u;
    std::size_t match_check_passed_count = 0u;
    bool optional_default_off = false;
    bool skip_resume_verified = false;
    bool json_roundtrip_verified = false;
    std::uint64_t digest = 0u;
};

ClassicTutorialSelfCheckReport run_classic_tutorial_self_check();
std::string format_classic_tutorial_self_check_json(const ClassicTutorialSelfCheckReport& report);
std::string run_classic_tutorial_self_check_json();

} // namespace captain
