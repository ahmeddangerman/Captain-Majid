#pragma once

#include "captain/boss_moment_bindings.hpp"
#include "captain/classic_agy_audio_mixer.hpp"
#include "captain/classic_agy_event_triggers.hpp"
#include "captain/classic_agy_logic_rules.hpp"
#include "captain/classic_agy_mod_manifest.hpp"
#include "captain/classic_agy_mod_roster.hpp"
#include "captain/classic_agy_script_vm.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_agy_story_dialogue.hpp"
#include "captain/render_backend.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

inline constexpr std::uint64_t kFnv1aOffsetBasis64 = 14695981039346656037ULL;
inline constexpr std::uint64_t kFnv1aPrime64 = 1099511628211ULL;

std::uint64_t fnv1a_64_bytes(const void* data, std::size_t size,
                             std::uint64_t seed = kFnv1aOffsetBasis64) noexcept;
std::string format_fnv1a_hex(std::uint64_t hash);

enum class ModAssetKind : std::uint8_t {
    manifest = 0,
    scripts = 1,
    triggers = 2,
    story_pack = 3,
    shader_preset = 4,
    roster_override = 5,
    rules = 6,
    audio_manifest = 7,
    sprite_manifest = 8,
    audio_asset = 9,
    sprite_asset = 10,
    glsl_shader = 11,
    boss_events = 12
};

std::string_view mod_asset_kind_name(ModAssetKind kind) noexcept;

enum class ModFileDeltaKind : std::uint8_t {
    added = 0,
    modified = 1,
    removed = 2
};

std::string_view mod_file_delta_kind_name(ModFileDeltaKind kind) noexcept;

struct ModFileFingerprint {
    std::string relative_path{};
    ModAssetKind kind = ModAssetKind::manifest;
    bool exists = false;
    std::uint64_t mtime_ns = 0u;
    std::uint64_t file_size = 0u;
    std::uint64_t fnv1a_hash = 0u;
    bool affects_rules = false;
};

struct ModFileDelta {
    std::string relative_path{};
    ModAssetKind kind = ModAssetKind::manifest;
    ModFileDeltaKind change = ModFileDeltaKind::modified;
    std::uint64_t old_size = 0u;
    std::uint64_t new_size = 0u;
    std::uint64_t old_hash = 0u;
    std::uint64_t new_hash = 0u;
    bool affects_rules = false;
};

struct ValidatedModPackSnapshot {
    std::filesystem::path pack_root{};
    std::filesystem::path manifest_path{};
    agy::ModPackManifest manifest{};
    std::optional<ClassicLogicRuleset> ruleset{};
    bool has_scripts = false;
    agy::ScriptPack script_pack{};
    agy::ScriptHookRegistry script_registry{};
    std::uint64_t script_fingerprint = 0u;
    bool has_boss_events = false;
    std::array<agy::BossEventRule, agy::kMaxBossEventRules> boss_event_rules{};
    std::size_t boss_event_rule_count = 0u;
    LightingSchedule lighting_schedule{};
    ParticleEmitterProfileTable particle_emitters{};
    agy::PitchTriggerZoneTable pitch_zones{};
    agy::BossEventPackSceneSummary boss_scene_summary{};
    std::optional<ClassicStoryScript> story_script{};
    std::optional<ClassicEventTriggerGraph> trigger_graph{};
    std::optional<ClassicShaderPreset> shader_preset{};
    std::optional<std::string> custom_glsl_source{};
    std::string custom_glsl_relative_path{};
    std::optional<ClassicModPackManifest> roster_override{};
    std::optional<ClassicAudioPackManifest> audio_manifest{};
    std::optional<ClassicSpritePackManifest> sprite_manifest{};
    bool affects_rules = false;
    std::uint64_t batch_hash = 0u;
    std::vector<ModFileFingerprint> tracked_files{};
};

struct HotReloadWatcherConfig {
    std::uint64_t debounce_ms = 150u;
    std::size_t max_tracked_file_bytes = 16u * 1024u * 1024u;
};

struct HotReloadResult {
    bool ok = true;
    bool reloaded = false;
    bool rolled_back = false;
    bool debouncing = false;
    bool locked_out = false;
    bool affects_rules = false;
    std::uint64_t generation = 0u;
    std::string pack_id{};
    std::string pack_root{};
    std::string error{};
    std::vector<ModFileDelta> deltas{};
};

struct HotReloadStatus {
    bool attached = false;
    std::string pack_root{};
    std::string pack_id{};
    std::uint64_t generation = 0u;
    std::uint64_t rollback_count = 0u;
    std::uint64_t dry_run_passed_count = 0u;
    std::uint64_t dry_run_rejected_count = 0u;
    std::uint64_t poll_count = 0u;
    std::uint64_t reload_count = 0u;
    std::uint64_t last_batch_hash = 0u;
    std::string last_error{};
    std::size_t tracked_file_count = 0u;
};

// Deterministic polling file-watcher for Classic & Rebirth mod pack assets.
// Tracks mtime + byte size + 64-bit FNV-1a content hash, batches changes with
// a configurable millisecond debounce window, and performs atomic validation
// with automatic rollback to the last-good ValidatedModPackSnapshot on error.
class HotReloadWatcher {
public:
    explicit HotReloadWatcher(const HotReloadWatcherConfig& config = {});

    bool attach(
        const std::filesystem::path& path_or_dir,
        std::string& out_error,
        std::uint64_t now_ms = 0u,
        bool enforce_original_rules_lock = false);

    void detach() noexcept;

    HotReloadResult poll(
        std::uint64_t now_ms,
        bool force = false,
        bool original_rules_locked = false);

    HotReloadResult poll_steady(
        bool force = false,
        bool original_rules_locked = false);

    // Polls only when poll_interval_ms has elapsed since the previous poll (or when
    // force is true or a debounced change batch is actively pending). Returns true
    // if a filesystem poll ran, or false with zero heap allocations when skipped.
    bool poll_if_due(
        std::uint64_t now_ms,
        std::uint64_t poll_interval_ms,
        bool force = false,
        bool original_rules_locked = false,
        HotReloadResult* out_result = nullptr);

    HotReloadResult reload_now(
        const std::optional<std::filesystem::path>& path_override,
        bool force,
        bool original_rules_locked,
        std::uint64_t now_ms = 0u);

    // Atomically validates an active or target mod pack without mutating
    // last_good_, generation_, rollback_count_, last_error_, or pending debounce state.
    HotReloadResult validate_pack_dry_run(
        const std::optional<std::filesystem::path>& path_override,
        bool original_rules_locked) const;

    bool is_attached() const noexcept { return static_cast<bool>(last_good_); }
    std::uint64_t generation() const noexcept { return generation_; }
    std::uint64_t rollback_count() const noexcept { return rollback_count_; }
    std::uint64_t dry_run_passed_count() const noexcept { return dry_run_passed_count_; }
    std::uint64_t dry_run_rejected_count() const noexcept { return dry_run_rejected_count_; }
    std::uint64_t poll_count() const noexcept { return poll_count_; }
    std::uint64_t reload_count() const noexcept { return reload_count_; }
    const std::filesystem::path& pack_root() const noexcept { return pack_root_; }
    const std::string& last_error() const noexcept { return last_error_; }
    std::shared_ptr<const ValidatedModPackSnapshot> active_snapshot() const noexcept {
        return last_good_;
    }

    HotReloadStatus status() const;

    void set_config(const HotReloadWatcherConfig& config) noexcept { config_ = config; }
    const HotReloadWatcherConfig& config() const noexcept { return config_; }

    static std::uint64_t steady_clock_ms() noexcept;

private:
    HotReloadResult poll_internal(
        std::uint64_t now_ms,
        bool force,
        bool bypass_debounce,
        bool original_rules_locked);

    HotReloadWatcherConfig config_{};
    std::filesystem::path pack_root_{};
    std::filesystem::path attached_target_{};
    std::shared_ptr<const ValidatedModPackSnapshot> last_good_{};
    std::uint64_t generation_ = 0u;
    std::uint64_t rollback_count_ = 0u;
    mutable std::uint64_t dry_run_passed_count_ = 0u;
    mutable std::uint64_t dry_run_rejected_count_ = 0u;
    std::uint64_t poll_count_ = 0u;
    std::uint64_t reload_count_ = 0u;
    std::string last_error_{};

    bool pending_dirty_ = false;
    std::uint64_t pending_batch_hash_ = 0u;
    std::uint64_t pending_last_change_ms_ = 0u;
    std::uint64_t last_failed_batch_hash_ = 0u;
    bool has_failed_batch_ = false;
    std::uint64_t last_poll_ms_ = 0u;
    bool has_last_poll_ms_ = false;
};

struct DiscoveredModShaderEntry {
    std::string name{};
    std::string path{};
    bool valid = false;
    std::string error{};
};

std::vector<DiscoveredModShaderEntry> discover_validated_mod_shaders(
    const std::filesystem::path& pack_root,
    std::size_t max_bytes = 64u * 1024u);

bool load_validated_mod_shader_by_name(
    const std::filesystem::path& pack_root,
    std::string_view shader_name,
    std::string& out_relative_path,
    std::string& out_source,
    std::string& out_error,
    std::size_t max_bytes = 64u * 1024u);

} // namespace captain
