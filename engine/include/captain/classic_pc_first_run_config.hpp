#pragma once

#include "captain/classic_agy_shader_presets.hpp"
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

inline constexpr std::string_view kClassicUserConfigFilename = "classic_user_config.json";
inline constexpr std::string_view kClassicUserConfigSchema = "captain.classic.user_config.v1";
inline constexpr std::uint32_t kClassicUserConfigFormatVersion = 1u;
inline constexpr int kMinClassicWindowScale = 1;
inline constexpr int kMaxClassicWindowScale = 4;
inline constexpr int kDefaultClassicWindowScale = 3;
inline constexpr std::uint8_t kMinClassicAudioVolume = 0u;
inline constexpr std::uint8_t kMaxClassicAudioVolume = 100u;
inline constexpr std::size_t kMaxClassicConfigJsonBytes = 65536u;

enum class ClassicConfigStorageMode : std::uint8_t {
    os_config_dir = 0u,
    portable_dir = 1u,
    explicit_path = 2u
};

enum class ClassicUserConfigError : std::uint8_t {
    ok = 0u,
    empty_input = 1u,
    file_not_found = 2u,
    syntax_error = 3u,
    unsupported_version = 4u,
    missing_field = 5u,
    unknown_key = 6u,
    duplicate_key = 7u,
    invalid_value = 8u,
    out_of_range = 9u,
    crc_missing = 10u,
    crc_mismatch = 11u,
    io_error = 12u
};

enum class ClassicContentSourceKind : std::uint8_t {
    none = 0u,
    captain_content_dir = 1u,
    executable_dir = 2u,
    sibling_analysis_dir = 3u,
    examples_dir = 4u,
    user_config_override = 5u
};

enum class ClassicStartupLaunchMode : std::uint8_t {
    zero_cli_double_click = 0u,
    explicit_cli_interactive = 1u,
    explicit_cli_headless_check = 2u
};

std::string_view to_string(ClassicConfigStorageMode mode) noexcept;
std::string_view to_string(ClassicUserConfigError err) noexcept;
std::string_view to_string(ClassicContentSourceKind source) noexcept;
std::string_view to_string(ClassicStartupLaunchMode mode) noexcept;

// Persistent PC single-player user settings profile (`classic_user_config.json`).
// Defaults keep Classic Original 100% authentic (`weather_physics_opt_in == false`).
struct ClassicUserConfig {
    std::uint32_t format_version = kClassicUserConfigFormatVersion;
    ClassicLanguage language = ClassicLanguage::english;
    bool fullscreen = false;
    int window_scale = kDefaultClassicWindowScale; // 1..4
    ClassicAspectMode aspect_mode = ClassicAspectMode::aspect_4_3;
    std::uint8_t master_volume = 80u; // 0..100
    std::uint8_t bgm_volume = 75u;    // 0..100
    std::uint8_t sfx_volume = 85u;    // 0..100
    bool muted = false;
    std::string shader_preset{"crisp_pixel"};
    bool weather_physics_opt_in = false;
    std::string save_dir{};
    std::string last_mod_pack{};
    bool first_run_completed = false;

    bool operator==(const ClassicUserConfig& other) const noexcept;
    bool operator!=(const ClassicUserConfig& other) const noexcept;
};

struct ClassicUserConfigLoadResult {
    ClassicUserConfig config{};
    ClassicUserConfigError status = ClassicUserConfigError::ok;
    bool loaded_from_disk = false;
    bool used_fallback_defaults = false;
    std::filesystem::path config_path{};
    std::uint32_t verified_crc32 = 0u;
    std::string diagnostic{};
};

// Injectable host environment snapshot so discovery & config storage resolution
// are deterministic in both live host executables and headless unit tests.
struct ClassicPcDiscoveryEnvironment {
    std::filesystem::path executable_dir{};
    std::filesystem::path current_working_dir{};
    std::optional<std::string> captain_content_dir_env{};
    std::optional<std::string> appdata_env{};
    std::optional<std::string> localappdata_env{};
    std::optional<std::string> xdg_config_home_env{};
    std::optional<std::string> xdg_data_home_env{};
    std::optional<std::string> home_env{};
    bool prefer_portable = false;
    bool portable_flag_override = false;
};

struct ClassicConfigStorageResolution {
    ClassicConfigStorageMode mode = ClassicConfigStorageMode::os_config_dir;
    std::filesystem::path config_dir{};
    std::filesystem::path config_file{};
    bool portable_marker_detected = false;
};

struct ClassicDiscoveredPackEntry {
    std::string pack_id{};
    ClassicContentSourceKind source = ClassicContentSourceKind::none;
    std::filesystem::path root_dir{};
    std::filesystem::path manifest_path{};
    bool has_story_pack = false;
    bool has_audio_pack = false;
    bool has_shaders = false;
    bool has_rules = false;
};

struct ClassicContentDiscoveryResult {
    std::vector<std::filesystem::path> probed_roots{};
    std::vector<ClassicContentSourceKind> probed_sources{};
    std::optional<std::filesystem::path> primary_content_root{};
    ClassicContentSourceKind primary_content_source = ClassicContentSourceKind::none;
    std::optional<std::filesystem::path> cmjpack_path{};
    std::optional<std::filesystem::path> distance_table_path{};
    std::optional<std::filesystem::path> velocity_table_path{};
    std::vector<ClassicDiscoveredPackEntry> mod_packs{};
    std::filesystem::path save_root{};
    ClassicContentSourceKind save_root_source = ClassicContentSourceKind::none;
    bool has_playable_pack = false;
    bool fallback_minimal_mode = true;
};

struct ClassicFirstRunPromptView {
    ClassicLanguage language = ClassicLanguage::english;
    bool right_to_left = false;
    bool visible = false;
    std::size_t selected_language_index = 0u; // 0=EN, 1=AR, 2=JA
    std::string title{};
    std::string subtitle{};
    std::array<std::string, 3> language_options{};
    std::string aspect_label{};
    std::string weather_physics_note{};
    std::string content_status_line{};
    std::string save_dir_line{};
    std::string confirm_hint{};
};

struct ClassicPcFirstRunStartupPlan {
    ClassicStartupLaunchMode launch_mode = ClassicStartupLaunchMode::zero_cli_double_click;
    bool zero_cli_launch = false;
    bool explicit_cli_args = false;
    bool has_headless_flag = false;
    bool has_legacy_positional_pack_cli = false;
    bool show_first_run_welcome = false;
    bool enter_frontend_menu = false;
    ClassicConfigStorageResolution storage{};
    ClassicUserConfigLoadResult config_load{};
    ClassicUserConfig effective_config{};
    ClassicContentDiscoveryResult discovery{};
    ClassicFirstRunPromptView first_run_prompt{};
    std::vector<std::string> warnings{};
};

// Defaults, clamping & validation.
ClassicUserConfig make_default_classic_user_config();
void clamp_classic_user_config(ClassicUserConfig& config) noexcept;
ClassicUserConfigError validate_classic_user_config(
    const ClassicUserConfig& config,
    std::string* error_out = nullptr);

// IEEE 802.3 CRC-32 (0xEDB88320) over canonical payload UTF-8 JSON.
std::uint32_t classic_user_config_crc32(std::string_view bytes) noexcept;
std::string serialize_classic_user_config_payload_json(const ClassicUserConfig& config);
std::string serialize_classic_user_config_json(const ClassicUserConfig& config);

// Strictly atomic JSON + CRC32 parser: on any error, `out_config` is untouched.
ClassicUserConfigError parse_classic_user_config_json(
    std::string_view json_utf8,
    ClassicUserConfig& out_config,
    bool require_crc32 = true,
    std::string* error_out = nullptr);

// Atomic temp-file-then-rename persistence & strict/fallback loaders.
ClassicUserConfigError save_classic_user_config_atomic(
    const std::filesystem::path& path,
    const ClassicUserConfig& config,
    std::string* error_out = nullptr);

ClassicUserConfigError load_classic_user_config_strict(
    const std::filesystem::path& path,
    ClassicUserConfig& out_config,
    std::uint32_t* out_crc32 = nullptr,
    std::string* error_out = nullptr);

// Safe clean fallback when missing, truncated, corrupted, or CRC-mismatched.
ClassicUserConfigLoadResult load_classic_user_config_with_fallback(
    const std::filesystem::path& path);

// Host environment capture, storage-dir resolution, and deterministic content/save discovery.
ClassicPcDiscoveryEnvironment capture_host_pc_discovery_environment(const char* argv0 = nullptr);

ClassicConfigStorageResolution resolve_classic_config_storage_path(
    const ClassicPcDiscoveryEnvironment& env,
    const std::optional<std::filesystem::path>& explicit_config_path = std::nullopt);

ClassicContentDiscoveryResult discover_classic_content_and_save_roots(
    const ClassicPcDiscoveryEnvironment& env,
    const ClassicConfigStorageResolution& storage,
    const ClassicUserConfig* active_config = nullptr);

// Trilingual First-Run UI state helpers (minimal foundation labels, AR RTL isolated).
ClassicFirstRunPromptView build_classic_first_run_prompt_view(
    const ClassicUserConfig& config,
    const ClassicContentDiscoveryResult& discovery,
    bool visible);

void apply_classic_first_run_selection(
    ClassicUserConfig& config,
    ClassicLanguage language,
    ClassicAspectMode aspect_mode,
    bool fullscreen,
    bool weather_physics_opt_in = false) noexcept;

// Zero-CLI boot helper distinguishing double-click launch vs explicit CLI flags.
ClassicPcFirstRunStartupPlan resolve_classic_first_run_startup(
    const std::vector<std::string>& args,
    const ClassicPcDiscoveryEnvironment& env,
    const std::optional<std::filesystem::path>& explicit_config_path = std::nullopt);

ClassicPcFirstRunStartupPlan resolve_classic_first_run_startup(
    int argc,
    const char* const* argv,
    const std::optional<std::filesystem::path>& explicit_config_path = std::nullopt);

// Deterministic self-check report & JSON export.
struct ClassicPcFirstRunSelfCheckReport {
    bool all_checks_passed = false;
    bool defaults_authentic_ok = false;
    bool json_crc_roundtrip_ok = false;
    bool atomic_save_load_ok = false;
    bool corruption_and_crc_fallback_ok = false;
    bool discovery_order_ok = false;
    bool discovery_absent_fallback_ok = false;
    bool zero_cli_vs_cli_ok = false;
    bool trilingual_rtl_prompt_ok = false;
    std::uint64_t digest = 0u;
};

ClassicPcFirstRunSelfCheckReport run_classic_pc_first_run_self_check();
std::string format_classic_pc_first_run_self_check_json(
    const ClassicPcFirstRunSelfCheckReport& report);
std::string run_classic_pc_first_run_self_check_json();

} // namespace captain
