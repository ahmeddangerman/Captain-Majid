#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

// Semantic version (major.minor.patch).
struct SemanticVersion {
    std::uint32_t major = 0;
    std::uint32_t minor = 0;
    std::uint32_t patch = 0;

    std::string to_string() const;
};

bool operator==(const SemanticVersion& lhs, const SemanticVersion& rhs) noexcept;
bool operator!=(const SemanticVersion& lhs, const SemanticVersion& rhs) noexcept;
bool operator<(const SemanticVersion& lhs, const SemanticVersion& rhs) noexcept;
bool operator<=(const SemanticVersion& lhs, const SemanticVersion& rhs) noexcept;
bool operator>(const SemanticVersion& lhs, const SemanticVersion& rhs) noexcept;
bool operator>=(const SemanticVersion& lhs, const SemanticVersion& rhs) noexcept;

inline constexpr SemanticVersion kCurrentEngineApiVersion{1u, 0u, 0u};
inline constexpr std::uint32_t kModManifestSchemaVersion = 1u;

// Parse strict "major.minor.patch" semantic version. Atomic on failure.
bool parse_semantic_version(std::string_view text, SemanticVersion& out, std::string& error);

// Trilingual UTF-8 text bundle supporting English, Arabic (RTL), and Japanese.
struct TrilingualText {
    std::string en{};
    std::string ar{};
    std::string ja{};

    bool has_any() const noexcept;
    std::string_view pick(std::string_view language_code) const noexcept;
    static bool is_rtl_language(std::string_view language_code) noexcept;
};

bool operator==(const TrilingualText& lhs, const TrilingualText& rhs) noexcept;
bool operator!=(const TrilingualText& lhs, const TrilingualText& rhs) noexcept;

// Optional asset layers that a mod pack may override on top of pure Classic defaults.
enum class AssetLayerKind : std::uint8_t {
    rules = 0,
    roster = 1,
    events = 2,
    dialogue = 3,
    sprites = 4,
    audio = 5,
    shader = 6
};

inline constexpr std::size_t kAssetLayerCount = 7u;

std::string_view asset_layer_name(AssetLayerKind layer) noexcept;

struct ModAssetLayers {
    std::string rules_path{};
    std::string roster_path{};
    std::string events_path{};
    std::string dialogue_path{};
    std::string sprites_path{};
    std::string audio_path{};
    std::string shader_path{};

    std::string_view path_for(AssetLayerKind layer) const noexcept;
    void set_path(AssetLayerKind layer, std::string path);
    std::vector<std::string> declared_paths() const;
};

bool operator==(const ModAssetLayers& lhs, const ModAssetLayers& rhs) noexcept;
bool operator!=(const ModAssetLayers& lhs, const ModAssetLayers& rhs) noexcept;

// Self-contained mod/art/audio/shader pack manifest.
struct ModPackManifest {
    std::string pack_id{};
    SemanticVersion version{};
    TrilingualText title{};
    TrilingualText description{};
    std::string author{};
    std::string license{};
    SemanticVersion target_engine_api{kCurrentEngineApiVersion};
    ModAssetLayers layers{};
};

bool operator==(const ModPackManifest& lhs, const ModPackManifest& rhs) noexcept;
bool operator!=(const ModPackManifest& lhs, const ModPackManifest& rhs) noexcept;

// Pack IDs: 1..64 lowercase ASCII letters/digits, internal '-'/'_'/'.', no '..'.
// Paths: UTF-8, <=260 bytes; no dot/empty components, encoded paths, Windows
// device names, trailing dots/spaces, absolute paths or traversal. Lexical only:
// filesystem loaders must reject symlinks/reparse points and enforce containment.
bool validate_pack_id(std::string_view pack_id, std::string& error);
bool validate_relative_mod_path(std::string_view path,
                                bool allow_backslash_separator,
                                std::string& error);
bool is_forbidden_pack_extension(std::string_view path) noexcept;
bool validate_manifest(const ModPackManifest& manifest, std::string& error);

struct PackSafetyViolation {
    std::string path{};
    std::string reason{};
};

struct PackSafetyReport {
    bool passed = true;
    std::vector<PackSafetyViolation> violations{};
};

// Scans declared or discovered relative file paths in a mod folder and rejects
// path traversal, absolute/UNC/drive paths, control characters, and forbidden
// ROM, patch, save, private pack, and executable extensions.
PackSafetyReport validate_pack_file_list(const std::vector<std::string>& relative_paths);

// Schema v1: required schema_version (1), pack_id, version, title, author,
// license, target_engine_api, layers; description optional. Versions are strict
// major.minor.patch strings; text objects accept only en/ar/ja strings; layers
// accept only the seven asset_layer_name keys and nonempty safe forward paths.
// Unknown/duplicate keys and invalid UTF-8 reject. API major must match current,
// with full version <= current. JSON <=4 MiB, each metadata string <=64 KiB.
// Serialization throws std::invalid_argument if invalid. Parsing is atomic.
// All successful bool operations clear error.
std::string serialize_manifest_json(const ModPackManifest& manifest);
bool parse_manifest_json(std::string_view json_text, ModPackManifest& out, std::string& error);

// Mounted pack entry in the runtime overlay stack.
struct MountedModPack {
    ModPackManifest manifest{};
    std::int32_t priority = 0;
    bool enabled = true;
    std::uint64_t mount_sequence = 0;
};

// Resolution result for a single asset layer.
struct ResolvedAssetLayer {
    AssetLayerKind layer = AssetLayerKind::rules;
    bool overridden = false;
    std::string pack_id{};
    std::string relative_path{};
    std::int32_t priority = 0;
};

// Deterministic 64-bit FNV-1a fingerprint of an empty (pure Classic) active stack.
std::uint64_t pure_classic_stack_fingerprint() noexcept;

// Runtime mount/unmount overlay stack with priority resolution and deterministic
// 64-bit FNV-1a active-stack fingerprinting for online handshake agreement.
class ModOverlayManager {
public:
    ModOverlayManager() = default;

    // Mounts a validated pack at the given priority. Higher priority wins; ties
    // are broken in favor of the more recently mounted pack. Atomic on error.
    bool mount_pack(const ModPackManifest& manifest,
                    std::int32_t priority,
                    bool enabled,
                    std::string& error);

    bool unmount_pack(std::string_view pack_id, std::string& error);
    void unmount_all() noexcept;

    bool set_pack_enabled(std::string_view pack_id, bool enabled, std::string& error);
    bool set_pack_priority(std::string_view pack_id, std::int32_t priority, std::string& error);

    bool has_pack(std::string_view pack_id) const noexcept;
    std::size_t mounted_count() const noexcept;
    std::size_t active_count() const noexcept;
    bool is_pure_classic() const noexcept;

    // Returns all mounted packs ordered from highest effective priority to lowest.
    std::vector<MountedModPack> list_mounted() const;

    // Resolves the highest-priority enabled override for the requested layer.
    // Returns overridden == false when pure Classic defaults apply.
    ResolvedAssetLayer resolve_layer(AssetLayerKind layer) const;

    // FNV-1a (offset 14695981039346656037, prime 1099511628211), effective
    // order, enabled only. Record: byte 1, priority LE u32, pack_id, version
    // (3 LE u32), title en/ar/ja, description en/ar/ja, author, license,
    // target API (3 LE u32), seven layer paths in enum order. Strings are
    // LE u64 byte length then UTF-8 bytes. Sequence orders ties, never hashed.
    // Empty = offset. Identifies manifests, not asset bytes; noncryptographic.
    std::uint64_t compute_stack_fingerprint() const noexcept;

private:
    std::vector<MountedModPack> packs_{};
    std::uint64_t next_mount_sequence_ = 1u;

    static bool higher_effective_priority(const MountedModPack& lhs,
                                          const MountedModPack& rhs) noexcept;
    void sort_packs();
};

} // namespace captain::agy
