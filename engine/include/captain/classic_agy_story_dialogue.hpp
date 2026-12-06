#pragma once

#include "captain/classic_localization.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

// Provenance tag matching Classic engine rules so original-backed cutscenes and
// provisional/custom dialogue scripts remain explicitly distinguishable.
enum class ClassicStoryProvenance : std::uint8_t {
    original_backed = 0,
    provisional_demo = 1,
    custom_script = 2
};

enum class ClassicPortraitSlot : std::uint8_t {
    none = 0,
    left = 1,
    right = 2,
    center = 3
};

enum class ClassicSkipPolicy : std::uint8_t {
    never = 0,
    allow_if_scene_skippable = 1,
    always_allow = 2
};

struct ClassicTrilingualText {
    std::string en{};
    std::string ar{};
    std::string ja{};
};

struct ClassicPortraitSpec {
    std::string portrait_id{};
    std::string expression{};
    bool mirror_horizontal = false;
};

struct ClassicDialogueChoice {
    std::string choice_id{};
    ClassicTrilingualText label{};
    std::string next_scene_id{};
};

struct ClassicDialogueLine {
    std::string background_key{}; // Optional per-line background override (falls back to scene.background_key).
    ClassicPortraitSpec left_portrait{};
    ClassicPortraitSpec right_portrait{};
    ClassicPortraitSlot active_slot = ClassicPortraitSlot::none;
    std::string bgm_cue{};
    std::string sfx_cue{};
    bool screen_flash = false;
    std::uint16_t shake_frames = 0;
    ClassicTrilingualText speaker{};
    ClassicTrilingualText body{}; // Arbitrary-length UTF-8; zero NES 255-byte ceiling.
    std::vector<ClassicDialogueChoice> choices{};
};

struct ClassicStoryScene {
    std::string scene_id{};
    std::string background_key{};
    std::string default_bgm_cue{};
    ClassicStoryProvenance provenance = ClassicStoryProvenance::provisional_demo;
    bool skippable = true;
    std::vector<ClassicDialogueLine> lines{};
    std::string next_scene_id{};
};

struct ClassicStoryScript {
    std::uint32_t format_version = 1;
    std::string script_id{};
    std::string entry_scene_id{};
    std::vector<ClassicStoryScene> scenes{};
};

// ---------------------------------------------------------------------------
// UTF-8 & Arabic RTL Shaping / Bidirectional Layout Engine
// ---------------------------------------------------------------------------

// Validates and decodes UTF-8 bytes into Unicode scalar values.
// Rejects overlong sequences, truncated multibyte sequences, surrogates (U+D800..U+DFFF), and > U+10FFFF.
std::vector<char32_t> decode_utf8_scalars(std::string_view utf8);
bool is_valid_utf8(std::string_view utf8) noexcept;
std::string encode_utf8_scalars(const std::vector<char32_t>& scalars);

// Shapes Arabic letters (U+0621..U+064A + U+0671) into Arabic Presentation Forms-B
// (U+FE80..U+FEFC) including mandatory Lam-Alef ligatures (U+FEF5..U+FEFC) while preserving
// transparent Tashkeel diacritics and leaving Latin/Japanese/numeric spans untouched.
std::string shape_arabic_utf8(std::string_view logical_utf8);

// Applies contextual Arabic shaping (when rtl) and bidirectional visual run reordering
// on a single logical line so embedded ASCII numbers (e.g. "2-1", "113") and English tokens
// remain left-to-right inside right-to-left Arabic sentences.
std::string reorder_bidi_visual_line_utf8(std::string_view logical_utf8, bool base_rtl);

struct ClassicDialogueLayoutConfig {
    std::size_t max_columns = 36;
    std::size_t max_lines_per_page = 3;
    bool double_width_cjk = false;
};

struct ClassicDialogueWrappedLine {
    std::string logical_text{};        // Original logical UTF-8 slice for this line.
    std::string shaped_logical_text{}; // Contextually shaped UTF-8 in logical order.
    std::string visual_text{};         // Shaped + BiDi visual left-to-right UTF-8 for direct glyph/bitmap draw.
    std::size_t display_columns = 0;
    std::size_t glyph_count = 0;       // Logical grapheme clusters on this line (used by typewriter reveal).
    bool right_to_left = false;
};

struct ClassicDialoguePage {
    std::vector<ClassicDialogueWrappedLine> lines{};
    std::size_t total_glyphs = 0;
};

// Wraps and paginates arbitrary-length UTF-8 dialogue text into fixed-capacity pages.
// Explicit '\f' forces a page break; '\n' preserves paragraph breaks.
std::vector<ClassicDialoguePage> paginate_dialogue_text(
    std::string_view utf8_text,
    ClassicLanguage language,
    const ClassicDialogueLayoutConfig& layout = {});

// Returns visual lines for the current page revealing up to `revealed_glyphs` logical clusters
// without breaking Arabic contextual shapes across partially revealed words.
std::vector<std::string> revealed_page_visual_lines(
    const ClassicDialoguePage& page,
    std::size_t revealed_glyphs);

std::string revealed_page_logical_text(
    const ClassicDialoguePage& page,
    std::size_t revealed_glyphs);

// ---------------------------------------------------------------------------
// Story Script Validation & JSON Serialization
// ---------------------------------------------------------------------------

std::string_view text_for_language(
    const ClassicTrilingualText& text,
    ClassicLanguage language,
    bool fallback_to_english = true) noexcept;

void validate_classic_story_script(const ClassicStoryScript& script);
const ClassicStoryScene* find_story_scene(const ClassicStoryScript& script, std::string_view scene_id) noexcept;

ClassicStoryScript parse_classic_story_script_json(std::string_view json_utf8);
std::string serialize_classic_story_script_json(const ClassicStoryScript& script);

// ---------------------------------------------------------------------------
// Deterministic Cutscene Playback Cursor & Binary Save/Restore
// ---------------------------------------------------------------------------

struct ClassicTypewriterConfig {
    std::uint16_t chars_per_tick = 1; // 0 = reveal full page immediately.
    std::uint16_t fast_forward_multiplier = 4;
    ClassicSkipPolicy skip_policy = ClassicSkipPolicy::allow_if_scene_skippable;
};

struct ClassicCutsceneState {
    std::string current_scene_id{};
    std::size_t line_index = 0;
    std::size_t page_index = 0;
    std::size_t revealed_glyphs = 0;
    std::size_t selected_choice_index = 0;
    std::uint32_t elapsed_ticks = 0;
    bool fast_forward = false;
    bool finished = false;
    bool skipped = false;
    ClassicStoryProvenance provenance = ClassicStoryProvenance::provisional_demo;
};

struct ClassicCutsceneView {
    std::string scene_id{};
    std::string background_key{};
    ClassicPortraitSpec left_portrait{};
    ClassicPortraitSpec right_portrait{};
    ClassicPortraitSlot active_slot = ClassicPortraitSlot::none;
    std::string bgm_cue{};
    std::string sfx_cue{};
    bool screen_flash = false;
    std::uint16_t shake_frames = 0;
    bool right_to_left = false;
    std::string speaker_logical{};
    std::string speaker_visual{};
    std::vector<std::string> body_visual_lines{};
    std::string body_logical_revealed{};
    std::size_t page_index = 0;
    std::size_t page_count = 0;
    bool page_fully_revealed = false;
    bool waiting_for_choice = false;
    std::vector<std::string> choice_visual_labels{};
    std::vector<std::string> choice_logical_labels{};
    std::size_t selected_choice_index = 0;
    bool finished = false;
    bool skipped = false;
    ClassicStoryProvenance provenance = ClassicStoryProvenance::provisional_demo;
};

class ClassicCutsceneRunner {
public:
    ClassicCutsceneRunner(
        ClassicStoryScript script,
        ClassicLanguage language = ClassicLanguage::english,
        ClassicDialogueLayoutConfig layout = {},
        ClassicTypewriterConfig typewriter = {});

    void reset(std::optional<std::string_view> scene_id = std::nullopt);
    void set_language(ClassicLanguage language);
    void set_fast_forward(bool enabled) noexcept;

    // Advances typewriter reveal deterministically by one frame/tick.
    void tick(bool fast_forward_held = false);

    // Z / Confirm: completes current page reveal if still typing, else advances page/choice/line/scene.
    void confirm();

    // Choice cursor control (valid when current line is a choice prompt; throws on invalid index).
    void select_choice(std::size_t index);
    void move_choice(int delta);

    // Skip current scene to next_scene_id (or end cutscene). Returns false and leaves state unchanged if disallowed.
    bool skip_scene();
    // Skip entire cutscene immediately if allowed by skip_policy. Returns false and leaves state unchanged if disallowed.
    bool skip_all();

    const ClassicCutsceneState& state() const noexcept { return state_; }
    const ClassicStoryScript& script() const noexcept { return script_; }
    ClassicLanguage language() const noexcept { return language_; }
    ClassicCutsceneView current_view() const;

    // Binary replay-safe checkpoint save/restore; restore validates atomically against the loaded script.
    std::vector<std::uint8_t> save_binary_state() const;
    void restore_binary_state(const std::vector<std::uint8_t>& bytes);

private:
    const ClassicStoryScene* active_scene() const noexcept;
    const ClassicDialogueLine* active_line() const noexcept;
    std::vector<ClassicDialoguePage> current_line_pages() const;
    void enter_scene(std::string_view scene_id);
    void enter_line(std::size_t line_idx);

    ClassicStoryScript script_{};
    ClassicLanguage language_ = ClassicLanguage::english;
    ClassicDialogueLayoutConfig layout_{};
    ClassicTypewriterConfig typewriter_{};
    ClassicCutsceneState state_{};
};

// Standalone compact binary serialization with CRC-32 integrity check and atomic error handling.
std::vector<std::uint8_t> serialize_classic_cutscene_state(const ClassicCutsceneState& state);
ClassicCutsceneState deserialize_classic_cutscene_state(const std::vector<std::uint8_t>& bytes);

// ---------------------------------------------------------------------------
// Canonical Story Expressions, 34-Stage Interludes & Story Self-Check
// ---------------------------------------------------------------------------

inline constexpr std::array<std::string_view, 6> kCanonicalStoryExpressions = {
    "neutral",
    "determined",
    "shocked",
    "shouting",
    "smiling",
    "exhausted"
};

bool is_canonical_story_expression(std::string_view expr) noexcept;
bool is_valid_story_expression(std::string_view expr, bool allow_legacy_aliases = true) noexcept;
std::string_view canonicalize_story_expression(std::string_view expr) noexcept;

struct ClassicStageStorySummary {
    std::uint8_t stage_one_based = 1u;
    std::uint8_t act_index = 0u;
    std::string_view default_scene_id{};
    std::string_view speaker_portrait_id{};
    std::string_view speaker_expression{};
    std::string_view rival_portrait_id{};
    std::string_view rival_expression{};
    ClassicTrilingualText interlude_title{};
    ClassicTrilingualText interlude_line{};
    std::optional<std::uint8_t> halftime_cutscene_id{};
};

ClassicStageStorySummary classic_stage_story_summary(std::uint8_t stage0);
ClassicStoryScene build_classic_stage_interlude_scene(std::uint8_t stage0);

struct ClassicStorySelfCheckReport {
    bool all_checks_passed = false;
    bool script_valid = false;
    std::size_t stage_count = 34u;
    std::size_t covered_stage_count = 0u;
    std::size_t halftime_cutscene_stage_count = 0u;
    std::size_t scene_count = 0u;
    std::size_t total_line_count = 0u;
    std::size_t choice_count = 0u;
    std::size_t branch_target_count = 0u;
    std::size_t canonical_expression_count = kCanonicalStoryExpressions.size();
    std::size_t invalid_expression_count = 0u;
    std::size_t missing_en_count = 0u;
    std::size_t missing_ar_count = 0u;
    std::size_t missing_ja_count = 0u;
    std::string script_id{};
    std::string entry_scene_id{};
    std::uint64_t digest = 0u;
};

ClassicStorySelfCheckReport run_classic_story_self_check(const ClassicStoryScript& script);
std::string format_classic_story_self_check_json(const ClassicStorySelfCheckReport& report);

} // namespace captain
