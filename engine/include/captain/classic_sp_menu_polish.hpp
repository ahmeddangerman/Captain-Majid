#pragma once

#include "captain/classic_agy_frontend_shell.hpp"
#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/classic_localization.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

inline constexpr std::uint16_t kMinSpAutoNextDelayFrames = 30u;
inline constexpr std::uint16_t kMaxSpAutoNextDelayFrames = 240u;
inline constexpr std::uint16_t kDefaultSpAutoNextDelayFrames = 90u;

enum class ClassicSpPackKind : std::uint8_t {
    mod_kit = 0u,
    showcase_kit = 1u,
    story_expansion = 2u
};

struct ClassicSpModPackItem {
    std::string pack_id{};          // Directory / catalog ID (e.g., "classic_mod_kit", "rebirth_showcase_kit", "asia-cup-story-pack")
    std::string manifest_pack_id{}; // Manifest pack_id (e.g., "example.classic.starter-kit")
    std::string relative_dir{};     // Safe forward-slash relative path
    std::string version{"1.0.0"};
    std::string author{};
    ClassicSpPackKind kind = ClassicSpPackKind::mod_kit;
    bool installed_on_disk = false;
    bool enabled = false;
    bool is_expansion = false;
    ClassicTrilingualText title{};
    ClassicTrilingualText description{};
    std::vector<std::string> layers{};
};

struct ClassicSpModCardView {
    std::string pack_id{};
    bool selected = false;
    bool enabled = false;
    bool installed_on_disk = false;
    bool is_expansion = false;
    bool right_to_left = false;
    std::string title{};
    std::string description{};
    std::string status_badge{};
    std::vector<std::string> layer_badges{};
};

struct ClassicSpModBrowserView {
    bool right_to_left = false;
    std::size_t selected_index = 0u;
    std::size_t total_count = 0u;
    std::size_t enabled_count = 0u;
    std::string title{};
    std::string subtitle{};
    std::string controls_hint{};
    std::vector<ClassicSpModCardView> cards{};
};

class ClassicSpModBrowserModel {
public:
    ClassicSpModBrowserModel();

    void load_builtin_catalog();
    void scan_workspace_packs(const std::filesystem::path& workspace_root);

    std::size_t size() const noexcept { return items_.size(); }
    std::size_t selected_index() const noexcept { return selected_index_; }
    const std::vector<ClassicSpModPackItem>& items() const noexcept { return items_; }
    const ClassicSpModPackItem* selected_item() const noexcept;
    const ClassicSpModPackItem* find_pack(std::string_view pack_id) const noexcept;

    void select_next() noexcept;
    void select_prev() noexcept;
    bool select_by_id(std::string_view pack_id) noexcept;
    bool toggle_selected_enabled() noexcept;
    bool set_pack_enabled(std::string_view pack_id, bool enabled) noexcept;
    std::size_t enabled_count() const noexcept;

    ClassicSpModBrowserView build_view(ClassicLanguage language) const;

private:
    std::vector<ClassicSpModPackItem> items_{};
    std::size_t selected_index_ = 0u;
};

// ---------------------------------------------------------------------------
// Single-Player Pause / Stats / Auto-Next Quick Toggles (Wishlist #2-#5)
// ---------------------------------------------------------------------------

struct ClassicSpQuickToggles {
    bool paused = false;
    bool stats_drawer_open = false;
    bool auto_next_text = false;
    std::uint16_t auto_next_delay_frames = kDefaultSpAutoNextDelayFrames;
    bool show_player_level_side_window = true;
};

struct ClassicSpQuickTogglePill {
    std::string key_hint{};
    std::string label{};
    std::string state_text{};
    bool active = false;
};

struct ClassicSpQuickToggleBarView {
    bool right_to_left = false;
    std::vector<ClassicSpQuickTogglePill> pills{};
    std::string summary_line{};
};

void clamp_sp_quick_toggles(ClassicSpQuickToggles& toggles) noexcept;
void toggle_sp_pause(ClassicSpQuickToggles& toggles) noexcept;
void toggle_sp_stats_drawer(ClassicSpQuickToggles& toggles) noexcept;
void toggle_sp_auto_next(ClassicSpQuickToggles& toggles) noexcept;
void step_sp_auto_next_delay(ClassicSpQuickToggles& toggles, int delta_frames) noexcept;

ClassicSpQuickToggleBarView build_classic_sp_quick_toggle_bar(
    const ClassicSpQuickToggles& toggles,
    ClassicLanguage language);

std::string serialize_classic_sp_quick_toggles_json(const ClassicSpQuickToggles& toggles);
bool parse_classic_sp_quick_toggles_json(std::string_view json, ClassicSpQuickToggles& out) noexcept;

// ---------------------------------------------------------------------------
// Settings / Modifications Back-Navigation State Machine Contract (Wishlist #6)
// ---------------------------------------------------------------------------

enum class ClassicSpNavScreen : std::uint8_t {
    title = 0u,
    campaign_setup = 1u,
    match_play = 2u,
    pause_menu = 3u,
    stats_view = 4u,
    settings_menu = 5u,
    mod_browser = 6u,
    mod_apply_confirm = 7u
};

enum class ClassicSpNavCommand : std::uint8_t {
    open_campaign = 0u,
    start_match = 1u,
    open_pause = 2u,
    resume_match = 3u,
    open_stats = 4u,
    open_settings = 5u,
    open_mod_browser = 6u,
    select_mod_continue = 7u,
    apply_settings = 8u,
    apply_mods = 9u,
    cycle_language = 10u,
    back = 11u,
    cancel = 12u
};

struct ClassicSpBackNavStepResult {
    bool transition_applied = false;
    bool back_progressed = false;
    ClassicSpNavScreen screen = ClassicSpNavScreen::title;
    std::size_t back_depth = 0u;
    bool settings_applied = false;
    bool mods_applied = false;
    std::string status_banner{};
};

class ClassicSpBackNavStateMachine {
public:
    explicit ClassicSpBackNavStateMachine(ClassicSpNavScreen root = ClassicSpNavScreen::title) noexcept;

    void reset(ClassicSpNavScreen root = ClassicSpNavScreen::title) noexcept;
    ClassicSpNavScreen current_screen() const noexcept { return current_; }
    ClassicLanguage language() const noexcept { return language_; }
    bool is_rtl() const noexcept { return is_classic_rtl(language_); }
    std::size_t back_depth() const noexcept { return back_stack_.size(); }
    bool can_navigate_back() const noexcept;
    const std::vector<ClassicSpNavScreen>& back_stack() const noexcept { return back_stack_; }
    const ClassicSpQuickToggles& toggles() const noexcept { return toggles_; }
    ClassicSpQuickToggles& mutable_toggles() noexcept { return toggles_; }

    ClassicSpBackNavStepResult dispatch(ClassicSpNavCommand command);
    std::string current_screen_title() const;
    std::string back_hint_text() const;

private:
    void push_and_enter(ClassicSpNavScreen next);
    bool pop_back() noexcept;

    ClassicSpNavScreen current_ = ClassicSpNavScreen::title;
    ClassicLanguage language_ = ClassicLanguage::english;
    std::vector<ClassicSpNavScreen> back_stack_{};
    ClassicSpQuickToggles toggles_{};
    bool settings_applied_latch_ = false;
    bool mods_applied_latch_ = false;
};

struct ClassicSpBackNavContractReport {
    bool all_paths_verified = false;
    std::size_t tested_paths = 0u;
    std::size_t stuck_screen_count = 0u;
    bool title_settings_continue_back_ok = false;
    bool title_mods_continue_back_ok = false;
    bool pause_mods_continue_back_ok = false;
    bool pause_settings_apply_back_ok = false;
    bool arabic_rtl_nav_back_ok = false;
    bool frontend_shell_back_ok = false;
};

ClassicSpBackNavContractReport verify_classic_sp_back_nav_contract();

struct ClassicSpMenuPolishSelfCheckReport {
    bool all_checks_passed = false;
    std::size_t mod_catalog_count = 0u;
    bool has_classic_mod_kit = false;
    bool has_rebirth_showcase_kit = false;
    bool has_asia_cup_story_pack = false;
    bool trilingual_cards_ok = false;
    bool quick_toggles_roundtrip_ok = false;
    bool back_nav_contract_ok = false;
    std::uint64_t digest = 0u;
};

ClassicSpMenuPolishSelfCheckReport run_classic_sp_menu_polish_self_check();
std::string format_classic_sp_menu_polish_self_check_json(const ClassicSpMenuPolishSelfCheckReport& report);
std::string run_classic_sp_menu_polish_self_check_json();

} // namespace captain
