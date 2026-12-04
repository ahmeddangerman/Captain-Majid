#pragma once

#include "captain/classic_agy_save_limits.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

inline constexpr std::size_t kExhibitionTeamCount = 34;
inline constexpr std::size_t kReplaySlotCount = 4;
inline constexpr std::size_t kModEntryCount = 4;
inline constexpr std::uint8_t kMinAudioVolume = 0;
inline constexpr std::uint8_t kMaxAudioVolume = 100;
inline constexpr std::uint8_t kAudioVolumeStep = 5;
inline constexpr std::uint8_t kMinDeadzonePercent = 0;
inline constexpr std::uint8_t kMaxDeadzonePercent = 50;
inline constexpr std::uint8_t kDeadzoneStep = 5;

enum class Language : std::uint8_t {
    EN = 0,
    AR = 1,
    JA = 2
};

constexpr bool is_rtl_language(Language lang) noexcept {
    return lang == Language::AR;
}

enum class AspectRatio : std::uint8_t {
    Ratio4x3 = 0,
    Ratio16x9 = 1
};

enum class Difficulty : std::uint8_t {
    Original = 0,
    Story = 1,
    Hard = 2
};

enum class FastForwardSpeed : std::uint8_t {
    X1 = 1,
    X2 = 2,
    X4 = 4
};

enum class CutsceneSkipPolicy : std::uint8_t {
    Never = 0,
    SeenOnly = 1,
    Always = 2
};

enum class FrontEndScreen : std::uint8_t {
    TitleScreen = 0,
    CampaignMenu = 1,
    ExhibitionSetup = 2,
    OnlineLobbyMenu = 3,
    ReplayTheaterMenu = 4,
    SettingsMenu = 5,
    ModManagerMenu = 6
};

inline constexpr std::size_t kFrontEndScreenCount = 7;

enum class NavInput : std::uint8_t {
    Up = 0,
    Down = 1,
    Left = 2,
    Right = 3,
    Confirm = 4,
    Cancel = 5
};

enum class ModalKind : std::uint8_t {
    None = 0,
    ConfirmNewCampaign = 1,
    ConfirmLaunchExhibition = 2,
    ConfirmResetSettings = 3,
    ConfirmExitGame = 4
};

enum class ShellActionKind : std::uint8_t {
    None = 0,
    StartNewCampaign = 1,
    ContinueCampaignSlot = 2,
    OpenPasswordEntry = 3,
    LaunchExhibitionMatch = 4,
    OnlineHostInvite = 5,
    OnlineJoinInvite = 6,
    OnlineRandomMatch = 7,
    OnlineSpectate = 8,
    PlayReplaySlot = 9,
    ApplySettings = 10,
    ResetSettings = 11,
    ToggleModPack = 12,
    ExitApplication = 13
};

struct ShellAction {
    ShellActionKind kind = ShellActionKind::None;
    std::size_t payload_index = 0;

    bool has_action() const noexcept { return kind != ShellActionKind::None; }
};

struct TrilingualTextView {
    std::string_view en{};
    std::string_view ar{};
    std::string_view ja{};

    constexpr std::string_view for_language(Language lang) const noexcept {
        switch (lang) {
            case Language::EN: return en;
            case Language::AR: return ar;
            case Language::JA: return ja;
        }
        return en;
    }
};

struct LocalizedMenuEntry {
    TrilingualTextView label{};
    TrilingualTextView hint{};
};

// ---------------------------------------------------------------------------
// Persistent PC Quality-of-Life Settings
// ---------------------------------------------------------------------------

struct QolSettings {
    Language language = Language::EN;
    AspectRatio aspect_ratio = AspectRatio::Ratio4x3;
    bool integer_scaling = true;
    std::string shader_preset_id{"crisp_pixel"};
    std::uint8_t master_volume = 80;         // 0..100
    std::uint8_t bgm_volume = 75;            // 0..100
    std::uint8_t sfx_volume = 85;            // 0..100
    FastForwardSpeed fast_forward = FastForwardSpeed::X1;
    CutsceneSkipPolicy cutscene_skip = CutsceneSkipPolicy::Never;
    bool auto_save = true;
    std::uint8_t input_deadzone_percent = 15; // 0..50
    std::string keybind_profile{"classic_default"};

    bool is_rtl() const noexcept { return is_rtl_language(language); }
    bool operator==(const QolSettings& other) const noexcept;
    bool operator!=(const QolSettings& other) const noexcept;
};

enum class SettingsErrorCode : std::uint8_t {
    None = 0,
    EmptyInput = 1,
    SyntaxError = 2,
    UnknownKey = 3,
    InvalidValue = 4,
    OutOfRange = 5,
    DuplicateKey = 6
};

struct SettingsParseError {
    SettingsErrorCode code = SettingsErrorCode::None;
    std::size_t line = 0; // 1-based line number where applicable
    std::string key{};
    std::string message{};

    bool ok() const noexcept { return code == SettingsErrorCode::None; }
};

QolSettings make_default_qol_settings();
// Clamps numeric values and resets invalid enums. String identifiers remain
// untouched: validation requires 1..64 ASCII letters/digits/underscore/dot/dash.
void clamp_qol_settings(QolSettings& settings) noexcept;
SettingsParseError validate_qol_settings(const QolSettings& settings);

// Deterministic key=value serializer and atomic parser.
// Parsers accept partial updates, preserving absent fields in out_settings.
// Blank lines and full-line # comments are allowed in KV. Empty updates reject.
// On any error, out_settings is left completely unchanged. Invalid settings
// serialize to an empty string. Persistence is a codec; the host owns disk I/O.
std::string serialize_qol_settings_kv(const QolSettings& settings);
SettingsParseError parse_qol_settings_kv(std::string_view input, QolSettings& out_settings);

// Deterministic flat JSON serializer and atomic parser.
// On any error, out_settings is left completely unchanged.
std::string serialize_qol_settings_json(const QolSettings& settings);
SettingsParseError parse_qol_settings_json(std::string_view input, QolSettings& out_settings);

// Preset / profile catalogs used by SettingsMenu cycling.
std::size_t shader_preset_catalog_size() noexcept;
std::string_view shader_preset_catalog_id(std::size_t index) noexcept;
std::size_t keybind_profile_catalog_size() noexcept;
std::string_view keybind_profile_catalog_name(std::size_t index) noexcept;

// ---------------------------------------------------------------------------
// Trilingual Localization Catalog (EN / AR UTF-8 RTL / JA)
// ---------------------------------------------------------------------------

TrilingualTextView screen_title(FrontEndScreen screen) noexcept;
TrilingualTextView screen_hint(FrontEndScreen screen) noexcept;
std::size_t screen_option_count(FrontEndScreen screen) noexcept;
LocalizedMenuEntry screen_option_entry(FrontEndScreen screen, std::size_t index) noexcept;

TrilingualTextView modal_title(ModalKind kind) noexcept;
TrilingualTextView modal_hint(ModalKind kind) noexcept;
TrilingualTextView modal_confirm_label() noexcept;
TrilingualTextView modal_cancel_label() noexcept;

TrilingualTextView language_label(Language lang) noexcept;
TrilingualTextView aspect_ratio_label(AspectRatio ratio) noexcept;
TrilingualTextView difficulty_label(Difficulty diff) noexcept;
TrilingualTextView fast_forward_label(FastForwardSpeed speed) noexcept;
TrilingualTextView cutscene_skip_label(CutsceneSkipPolicy policy) noexcept;
TrilingualTextView exhibition_team_name(std::size_t team_index) noexcept;
// Team names are stable numbered slot labels, pending host roster integration.

// ---------------------------------------------------------------------------
// Front-End Screen State Machine
// ---------------------------------------------------------------------------

struct ExhibitionConfig {
    std::size_t home_team_index = 0; // 0..33
    std::size_t away_team_index = 1; // 0..33
    Difficulty difficulty = Difficulty::Original;
    AspectRatio aspect_ratio = AspectRatio::Ratio4x3;
};

struct ModalDialogState {
    ModalKind kind = ModalKind::None;
    bool confirm_selected = false; // Safe default: Cancel highlighted

    bool is_open() const noexcept { return kind != ModalKind::None; }
};

class FrontEndShell {
public:
    FrontEndShell();
    explicit FrontEndShell(const QolSettings& initial_settings);

    // Core navigation & interaction. Up/down wrap; Arabic mirrors left/right
    // adjustments and modal choices. Invalid inputs/screens are ignored.
    // Title: campaign, exhibition, online, replay, settings, mods, exit.
    // Campaign: new, continue (left/right selects slot), password, back.
    // Exhibition: home, away, difficulty, aspect, launch, back.
    // Online: host, join, random, spectate, back. Replay: four slots, back.
    // Settings: language, aspect, integer scale, shader, master/BGM/SFX,
    // speed, skip, autosave, deadzone, keybind, apply, reset, back.
    // Mods: four toggles, back. Actions are host requests, not gameplay/network.
    ShellAction handle_input(NavInput input);
    void navigate_to(FrontEndScreen screen);
    bool navigate_back();
    void reset_to_title();

    // Screen / focus inspection
    FrontEndScreen current_screen() const noexcept { return current_screen_; }
    std::size_t focused_index() const noexcept;
    std::size_t current_option_count() const noexcept;
    std::size_t back_stack_depth() const noexcept { return back_stack_.size(); }
    const std::vector<FrontEndScreen>& back_stack() const noexcept { return back_stack_; }
    const ModalDialogState& modal() const noexcept { return modal_; }

    // Domain state accessors
    const QolSettings& settings() const noexcept { return settings_; }
    QolSettings& mutable_settings() noexcept { return settings_; }
    bool apply_settings(const QolSettings& candidate, SettingsParseError* out_error = nullptr);

    const ExhibitionConfig& exhibition() const noexcept { return exhibition_; }
    std::size_t selected_save_slot() const noexcept { return selected_save_slot_; }
    bool is_mod_enabled(std::size_t mod_index) const noexcept;

    // Localized UI convenience helpers (using active settings().language)
    bool is_rtl() const noexcept { return settings_.is_rtl(); }
    std::string_view current_title() const noexcept;
    std::string_view current_hint() const noexcept;
    std::string_view option_label(std::size_t index) const noexcept;
    std::string_view option_hint(std::size_t index) const noexcept;

private:
    std::size_t& active_focus_ref() noexcept;
    void clamp_focus(FrontEndScreen screen) noexcept;
    ShellAction handle_modal_input(NavInput input);
    ShellAction handle_horizontal_adjust(int delta);
    ShellAction handle_confirm();
    void adjust_settings_row(std::size_t row, int delta);

    FrontEndScreen current_screen_ = FrontEndScreen::TitleScreen;
    std::vector<FrontEndScreen> back_stack_{};
    std::array<std::size_t, kFrontEndScreenCount> screen_focus_{};
    ModalDialogState modal_{};
    QolSettings settings_{};
    ExhibitionConfig exhibition_{};
    std::size_t selected_save_slot_ = 0;
    std::array<bool, kModEntryCount> mod_enabled_{true, true, false, false};
};

} // namespace captain::agy
