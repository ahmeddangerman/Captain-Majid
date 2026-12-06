#pragma once

#include "captain/chr_tile.hpp"
#include "captain/classic_localization.hpp"
#include "captain/match_runtime.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace captain {

constexpr int classic_base_width_4_3 = 256;
constexpr int classic_base_width_16_9 = 426;
constexpr int classic_base_height = 240;
constexpr int classic_min_sprite_scale = 1;
constexpr int classic_max_sprite_scale = 6;
constexpr std::size_t classic_team_kit_count = 34;

constexpr std::uint8_t classic_pitch_min_x = 48;
constexpr std::uint8_t classic_pitch_max_x = 207;
constexpr std::uint8_t classic_pitch_min_y = 80;
constexpr std::uint8_t classic_pitch_max_y = 175;

struct ClassicRgbaColor {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 0;

    constexpr bool operator==(const ClassicRgbaColor& other) const noexcept {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }

    constexpr bool operator!=(const ClassicRgbaColor& other) const noexcept {
        return !(*this == other);
    }

    // Packed little-endian RGBA byte order (R in LSB, A in MSB).
    constexpr std::uint32_t to_rgba32_u32() const noexcept {
        return static_cast<std::uint32_t>(r) |
               (static_cast<std::uint32_t>(g) << 8u) |
               (static_cast<std::uint32_t>(b) << 16u) |
               (static_cast<std::uint32_t>(a) << 24u);
    }

    // Matches Win32 32bpp BI_RGB DIBSection & SDL_PIXELFORMAT_ARGB8888 (0xAARRGGBB).
    constexpr std::uint32_t to_argb32_u32() const noexcept {
        return (static_cast<std::uint32_t>(a) << 24u) |
               (static_cast<std::uint32_t>(r) << 16u) |
               (static_cast<std::uint32_t>(g) << 8u) |
               static_cast<std::uint32_t>(b);
    }

    static constexpr ClassicRgbaColor from_argb32_u32(std::uint32_t argb) noexcept {
        return {
            static_cast<std::uint8_t>((argb >> 16u) & 0xFFu),
            static_cast<std::uint8_t>((argb >> 8u) & 0xFFu),
            static_cast<std::uint8_t>(argb & 0xFFu),
            static_cast<std::uint8_t>((argb >> 24u) & 0xFFu),
        };
    }

    static constexpr ClassicRgbaColor from_rgba_u32(std::uint32_t rrggbbaa) noexcept {
        return {
            static_cast<std::uint8_t>((rrggbbaa >> 24u) & 0xFFu),
            static_cast<std::uint8_t>((rrggbbaa >> 16u) & 0xFFu),
            static_cast<std::uint8_t>((rrggbbaa >> 8u) & 0xFFu),
            static_cast<std::uint8_t>(rrggbbaa & 0xFFu),
        };
    }
};

enum class ClassicPixelFormat : std::uint8_t {
    rgba8888 = 0, // Byte order [R, G, B, A] (SDL_PIXELFORMAT_RGBA32 / PNG / PAM)
    bgra8888 = 1  // Byte order [B, G, R, A] (Win32 CreateDIBSection 32bpp / SDL_PIXELFORMAT_ARGB8888)
};

// Porter-Duff straight source-over alpha blend.
ClassicRgbaColor blend_rgba_over(ClassicRgbaColor dst, ClassicRgbaColor src) noexcept;

// Parses "#RRGGBB" or "#RRGGBBAA" (case-insensitive hex).
std::optional<ClassicRgbaColor> parse_hex_color(std::string_view hex) noexcept;

struct ClassicRgbaSurface {
    int width = 0;
    int height = 0;
    int stride = 0; // Row stride in bytes (>= width * 4).
    ClassicPixelFormat format = ClassicPixelFormat::rgba8888;
    std::vector<std::uint8_t> pixels{};

    static ClassicRgbaSurface create(
        int width,
        int height,
        ClassicPixelFormat format = ClassicPixelFormat::rgba8888,
        int stride_bytes = 0);

    // Non-owning wrapper around an external pixel buffer (e.g. Win32 DIBSection bits
    // or a locked SDL_Texture buffer) for zero-copy compositing.
    static ClassicRgbaSurface wrap_external(
        void* external_pixels,
        int width,
        int height,
        int stride_bytes,
        ClassicPixelFormat format);

    bool empty() const noexcept {
        return width <= 0 || height <= 0 || stride < width * 4 || data() == nullptr;
    }

    bool is_external() const noexcept { return external_data_ != nullptr; }

    int stride_pixels() const noexcept {
        return (stride > 0 && (stride % 4) == 0) ? (stride / 4) : 0;
    }

    std::uint8_t* data() noexcept {
        return external_data_ != nullptr ? external_data_ : (pixels.empty() ? nullptr : pixels.data());
    }

    const std::uint8_t* data() const noexcept {
        return external_data_ != nullptr ? external_data_ : (pixels.empty() ? nullptr : pixels.data());
    }

    std::uint8_t* row_bytes(int y);
    const std::uint8_t* row_bytes(int y) const;
    std::uint32_t* row_u32(int y);
    const std::uint32_t* row_u32(int y) const;

    ClassicRgbaColor get_pixel(int x, int y) const;
    void set_pixel(int x, int y, ClassicRgbaColor color);
    void blend_pixel(int x, int y, ClassicRgbaColor src);

    void clear(ClassicRgbaColor color);
    void fill_rect(int x, int y, int w, int h, ClassicRgbaColor color, bool alpha_blend = true);
    void stroke_rect(int x, int y, int w, int h, ClassicRgbaColor color, int thickness = 1);

    // Zero-copy view for chr_tile::blit_* when format == bgra8888 and stride % 4 == 0.
    Argb32SurfaceView as_argb32_view();

    // Explicit BGRA/RGBA conversion helpers for Win32 DIBSection (top-down or bottom-up)
    // and SDL_UpdateTexture.
    void copy_to_bgra(std::uint8_t* dst, int dst_stride_bytes, bool bottom_up = false) const;
    void copy_to_rgba(std::uint8_t* dst, int dst_stride_bytes, bool bottom_up = false) const;
    std::vector<std::uint8_t> to_bgra_bytes(bool bottom_up = false) const;
    std::vector<std::uint8_t> to_rgba_bytes(bool bottom_up = false) const;

    ClassicRgbaSurface converted(ClassicPixelFormat target_format) const;
    void convert_in_place(ClassicPixelFormat target_format);
    ClassicRgbaSurface scaled_integer(int scale) const;

private:
    std::uint8_t* external_data_ = nullptr;
};

// Standard 64-entry 2C02 NES master RGB palette (indices 0x00..0x3F).
const std::array<ClassicRgbaColor, 64>& nes_master_palette() noexcept;

using ClassicNesSubpaletteIndices = std::array<std::uint8_t, 4>;

ChrPalette make_chr_palette(
    const ClassicNesSubpaletteIndices& indices,
    bool transparent_index_zero = true) noexcept;

std::array<ClassicRgbaColor, 4> make_nes_rgba_palette(
    const ClassicNesSubpaletteIndices& indices,
    bool transparent_index_zero = true) noexcept;

struct ClassicTeamKit {
    std::uint8_t team_id = 0;
    ClassicRgbaColor jersey_primary{};
    ClassicRgbaColor jersey_secondary{};
    ClassicRgbaColor shorts{};
    ClassicRgbaColor socks{};
    ClassicRgbaColor keeper_jersey{};
    ClassicRgbaColor keeper_accent{};
    ClassicNesSubpaletteIndices nes_field_palette{};
    ClassicNesSubpaletteIndices nes_keeper_palette{};
};

struct ClassicKitColorKeys {
    ClassicRgbaColor jersey_primary{0x4C, 0x9D, 0xE3, 0xFF};
    ClassicRgbaColor jersey_secondary{0xF5, 0xF7, 0xEB, 0xFF};
    ClassicRgbaColor shorts{0x1D, 0x45, 0x82, 0xFF};
    ClassicRgbaColor socks{0xE5, 0x59, 0x55, 0xFF};
    ClassicRgbaColor keeper_jersey{0xFA, 0xCE, 0x5F, 0xFF};
    ClassicRgbaColor keeper_accent{0x21, 0x65, 0x46, 0xFF};
};

struct ClassicColorReplacement {
    ClassicRgbaColor source{};
    ClassicRgbaColor target{};
};

// Returns built-in home or away team kit colors for any of the 34 Classic teams (0..33).
ClassicTeamKit default_team_kit(std::uint8_t team_id, bool away_kit = false);

// Builds an RGBA replacement table from template key colors to a target team kit.
std::vector<ClassicColorReplacement> build_kit_swap_table(
    const ClassicKitColorKeys& keys,
    const ClassicTeamKit& kit,
    bool is_keeper = false);

enum class ClassicImageFormat : std::uint8_t {
    auto_detect = 0,
    png = 1,
    bmp = 2,
    tga = 3,
    pam = 4,
    raw_rgba = 5
};

ClassicRgbaSurface decode_raw_rgba_image(
    const std::uint8_t* data,
    std::size_t size,
    int width,
    int height);

ClassicRgbaSurface decode_image_bytes(
    const std::uint8_t* data,
    std::size_t size,
    ClassicImageFormat format = ClassicImageFormat::auto_detect,
    int raw_width = 0,
    int raw_height = 0);

ClassicRgbaSurface load_image_file(
    const std::filesystem::path& path,
    ClassicImageFormat format = ClassicImageFormat::auto_detect,
    int raw_width = 0,
    int raw_height = 0);

struct ClassicOamSlice {
    std::size_t tile_index = 0;
    int offset_x = 0;
    int offset_y = 0;
    std::uint8_t palette_index = 0; // 0..3
    bool behind_background = false; // OAM bit 5 (0x20)
    bool flip_x = false;            // OAM bit 6 (0x40)
    bool flip_y = false;            // OAM bit 7 (0x80)
    bool tall_8x16 = false;         // false: 8x8 tile, true: 8x16 stacked tile pair

    static constexpr ClassicOamSlice from_oam_attributes(
        std::size_t tile_index,
        int offset_x,
        int offset_y,
        std::uint8_t oam_attributes,
        bool tall_8x16 = false) noexcept {
        return {
            tile_index,
            offset_x,
            offset_y,
            static_cast<std::uint8_t>(oam_attributes & 0x03u),
            (oam_attributes & 0x20u) != 0,
            (oam_attributes & 0x40u) != 0,
            (oam_attributes & 0x80u) != 0,
            tall_8x16,
        };
    }
};

struct ClassicChrSprite {
    std::vector<ClassicOamSlice> slices{};
    int width = 16;
    int height = 16;
    int anchor_x = 8;
    int anchor_y = 8;
};

struct ClassicAtlasSpriteDef {
    std::string key{};
    std::string sheet_id{};
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    int anchor_x = 0;
    int anchor_y = 0;
    bool flip_x = false;
    bool flip_y = false;
    bool palette_swap = false;
};

struct ClassicSpriteAnimationClip {
    std::vector<std::string> frames{};
    std::uint32_t frame_duration_ms = 120u;
    bool loop = true;
    bool ping_pong = false;
    int shadow_radius_x = 0; // 0 = automatic default ground shadow radius X
    int shadow_radius_y = 0; // 0 = automatic default ground shadow radius Y
    int ground_offset_y = 0; // vertical offset in base pixels applied on ground/sprite
};

struct ClassicSpritePackManifest {
    int format_version = 1;
    std::string pack_name{};
    std::string author{};
    int tile_size = 16;
    int default_scale = 1;
    ClassicKitColorKeys kit_keys{};
    std::unordered_map<std::string, ClassicRgbaSurface> sheets{};
    std::unordered_map<std::string, ClassicAtlasSpriteDef> sprites{};
    std::unordered_map<std::string, ClassicChrSprite> chr_metasprites{};
    std::unordered_map<std::string, ClassicSpriteAnimationClip> animations{};
    std::array<std::optional<ClassicTeamKit>, classic_team_kit_count> custom_home_kits{};
    std::array<std::optional<ClassicTeamKit>, classic_team_kit_count> custom_away_kits{};
    std::unordered_map<std::uint8_t, ClassicTeamKit> actor_kits{};
    std::size_t character_asset_profile_count = 0u;
};

std::string_view resolve_sprite_animation_frame(
    const ClassicSpritePackManifest* manifest,
    std::string_view clip_name,
    std::uint64_t elapsed_ms,
    std::string_view fallback_key) noexcept;

inline constexpr std::size_t classic_max_reload_error_bytes = 128u;

struct ClassicSpriteAnimationIssue {
    std::string clip_name{};
    std::string missing_frame_key{};
};

struct ClassicCharacterAssetValidationIssue {
    std::uint64_t character_id = 0;
    std::string category{};
    std::string key{};
    std::string detail{};
};

struct ClassicCharacterAssetStatusSummary {
    std::size_t companion_profile_count = 0;
    std::size_t actor_clip_count = 0;
    std::size_t portrait_clip_count = 0;
    std::size_t actor_kit_override_count = 0;
    std::size_t unresolved_character_asset_count = 0;
    std::size_t loaded_sprite_count = 0;
    std::size_t active_clip_count = 0;
    std::uint64_t reload_ok_count = 0;
    std::uint64_t reload_fail_count = 0;
};

struct ClassicSpritePackReloadTelemetry {
    std::uint64_t reload_ok_count = 0;
    std::uint64_t reload_fail_count = 0;
    std::size_t last_loaded_sprite_count = 0;
    std::size_t active_clip_count = 0;
    std::size_t unresolved_clip_frame_count = 0;
    std::string last_reload_error{};
};

std::wstring classic_sprite_pack_reload_toast_label(
    bool ok,
    ClassicLanguage language,
    const ClassicSpritePackReloadTelemetry* telemetry = nullptr);

using ClassicVirtualFileMap = std::unordered_map<std::string, std::vector<std::uint8_t>>;

ClassicSpritePackManifest parse_sprite_pack_manifest_json(
    const std::string& json_text,
    const std::filesystem::path& asset_root);

ClassicSpritePackManifest parse_sprite_pack_manifest_memory(
    const std::string& json_text,
    const ClassicVirtualFileMap& virtual_files);

std::optional<std::filesystem::path> resolve_companion_character_assets_path(
    const std::filesystem::path& manifest_or_dir_path);

enum class ClassicViewportAspect : std::uint8_t {
    aspect_4_3 = 0, // 256 x 240 base resolution
    aspect_16_9 = 1 // 426 x 240 base resolution
};

enum class ClassicCameraMode : std::uint8_t {
    fit_pitch = 0,  // Full pitch visible inside safe viewport with square pixels
    follow_ball = 1 // 2px/unit zoomed camera tracking ball X in 4:3, full pitch in 16:9
};

struct ClassicViewportSpec {
    ClassicViewportAspect aspect = ClassicViewportAspect::aspect_4_3;
    ClassicCameraMode camera_mode = ClassicCameraMode::fit_pitch;
    int render_scale = 1; // 1..6
    bool rtl_hud = false; // Arabic RTL HUD mirroring without altering pitch physics
    bool show_radar = true;
    bool show_shadows = true;
};

struct ClassicScreenPoint {
    int x = 0;
    int y = 0;
    bool visible = true;
};

struct ClassicPitchViewport {
    ClassicViewportAspect aspect = ClassicViewportAspect::aspect_4_3;
    ClassicCameraMode camera_mode = ClassicCameraMode::fit_pitch;
    int render_scale = 1;
    int canvas_width = classic_base_width_4_3;
    int canvas_height = classic_base_height;
    int pitch_x = 0;
    int pitch_y = 0;
    int pitch_w = 0;
    int pitch_h = 0;
    double world_origin_x = 0.0;
    double world_origin_y = 0.0;
    double pixels_per_world_unit = 1.5;

    static ClassicPitchViewport create(
        const ClassicViewportSpec& spec,
        std::uint16_t focus_x_8_8 = static_cast<std::uint16_t>(128u << 8u));

    // Pure camera projection of Classic 8.8 fixed-point pitch coordinates.
    ClassicScreenPoint project_8_8(std::uint16_t world_x_8_8, std::uint16_t world_y_8_8) const noexcept;
    ClassicScreenPoint project_byte(std::uint8_t world_x, std::uint8_t world_y) const noexcept;
};

enum class ClassicSpriteSourceKind : std::uint8_t {
    external_pack = 0,
    chr_rom = 1,
    procedural_fallback = 2
};

class ClassicSpritePackRenderer {
public:
    ClassicSpritePackRenderer();

    // External replaceable pack management (atomic on parse/load failure).
    void clear_external_pack() noexcept;
    void load_manifest_json(const std::string& json_text, const std::filesystem::path& asset_root);
    void load_manifest_file(const std::filesystem::path& manifest_path);
    bool try_reload_manifest_file_atomic(
        const std::filesystem::path& manifest_path,
        std::string* out_error = nullptr) noexcept;
    void load_manifest_memory(const std::string& json_text, const ClassicVirtualFileMap& virtual_files);
    void load_character_assets_overlay_json(
        const std::string& json_text,
        const std::filesystem::path& asset_root);
    void load_character_assets_overlay_memory(
        const std::string& json_text,
        const ClassicVirtualFileMap& virtual_files);
    bool try_load_character_assets_file_atomic(
        const std::filesystem::path& character_assets_path,
        std::string* out_error = nullptr) noexcept;
    void set_manifest(ClassicSpritePackManifest manifest);

    // Runtime user-supplied CHR-ROM bank management (zero copyrighted ROM embedded).
    void clear_chr_tiles() noexcept;
    void set_chr_tiles(std::vector<ChrTile> tiles);
    void load_chr_bytes(const std::uint8_t* bytes, std::size_t size);
    void load_ines_chr_rom(const std::uint8_t* rom_bytes, std::size_t rom_size);
    void register_chr_sprite(std::string key, ClassicChrSprite sprite);
    void set_chr_palettes(const std::array<ChrPalette, 4>& palettes) noexcept;
    const std::array<ChrPalette, 4>& chr_palettes() const noexcept { return chr_palettes_; }

    // Team kit selection & custom overrides across all 34 teams (home & away).
    void set_team_kits(
        std::uint8_t home_team_id,
        std::uint8_t away_team_id,
        bool away_uses_alternate_kit = true);
    void set_custom_team_kit(std::uint8_t team_id, bool away_kit, const ClassicTeamKit& kit);
    void clear_custom_team_kits() noexcept;
    ClassicTeamKit team_kit(std::uint8_t team_id, bool away_kit) const;
    void set_custom_actor_kit(std::uint8_t actor_id, const ClassicTeamKit& kit);
    void clear_custom_actor_kits() noexcept;
    std::optional<ClassicTeamKit> actor_kit(std::uint8_t actor_id) const;
    std::size_t sync_manifest_kits_to_custom_overrides();
    std::uint8_t home_team_id() const noexcept { return home_team_id_; }
    std::uint8_t away_team_id() const noexcept { return away_team_id_; }
    bool away_uses_alternate_kit() const noexcept { return away_uses_alternate_kit_; }

    // Source resolution priority: external_pack -> chr_rom -> procedural_fallback.
    ClassicSpriteSourceKind resolve_sprite_source(std::string_view key) const noexcept;
    bool has_external_sprite(std::string_view key) const noexcept;
    bool has_chr_sprite(std::string_view key) const noexcept;
    bool has_animation_clip(std::string_view clip_name) const noexcept;
    const ClassicSpriteAnimationClip* find_animation_clip(std::string_view clip_name) const noexcept;
    std::string_view resolve_animation_frame(
        std::string_view clip_name,
        std::uint64_t elapsed_ms,
        std::string_view fallback_key) const noexcept;
    bool has_actor_animation_override(
        std::uint8_t actor_id,
        std::string_view clip_name,
        std::string_view fallback_key = {}) const;
    std::string resolve_actor_animation_frame(
        std::uint8_t actor_id,
        std::string_view clip_name,
        std::uint64_t elapsed_ms,
        std::string_view fallback_key) const;
    std::optional<std::string> pack_name() const;
    std::size_t external_sprite_count() const noexcept;
    std::size_t active_clip_count() const noexcept;
    std::size_t character_asset_profile_count() const noexcept;
    std::size_t unresolved_character_asset_count() const noexcept { return unresolved_character_asset_count_; }
    std::vector<ClassicSpriteAnimationIssue> validate_animation_clip_references() const;
    std::vector<ClassicCharacterAssetValidationIssue> validate_character_assets_overlay() const;
    std::vector<ClassicCharacterAssetValidationIssue> validate_character_assets_overlay(
        const std::string& json_text,
        const std::filesystem::path& asset_root) const;
    std::vector<ClassicCharacterAssetValidationIssue> validate_character_assets_overlay_memory(
        const std::string& json_text,
        const ClassicVirtualFileMap& virtual_files) const;
    ClassicSpritePackReloadTelemetry reload_telemetry() const noexcept;
    ClassicCharacterAssetStatusSummary summarize_character_assets_status() const noexcept;
    std::size_t chr_tile_count() const noexcept { return chr_tiles_.size(); }

    std::string resolve_portrait_frame(
        std::uint8_t actor_id,
        std::string_view expression = {},
        std::uint64_t elapsed_ms = 0u) const;

    std::string resolve_action_card_frame(
        std::string_view action_key,
        std::uint64_t elapsed_ms = 0u) const;

    // Low-level & mid-level blitting APIs.
    void blit_rgba_sprite(
        ClassicRgbaSurface& surface,
        const ClassicRgbaSurface& sprite,
        int src_x,
        int src_y,
        int src_w,
        int src_h,
        int dst_x,
        int dst_y,
        bool flip_x = false,
        bool flip_y = false,
        int scale = 1,
        const std::vector<ClassicColorReplacement>* palette_swap = nullptr,
        const std::vector<std::uint8_t>* bg_opaque_mask = nullptr) const;

    void blit_rgba_sprite(
        ClassicRgbaSurface& surface,
        const ClassicRgbaSurface& sprite,
        int dst_x,
        int dst_y,
        bool flip_x = false,
        bool flip_y = false,
        int scale = 1,
        const std::vector<ClassicColorReplacement>* palette_swap = nullptr,
        const std::vector<std::uint8_t>* bg_opaque_mask = nullptr) const;

    void blit_chr_metasprite(
        ClassicRgbaSurface& surface,
        const std::vector<ClassicOamSlice>& slices,
        int origin_x,
        int origin_y,
        int sprite_width,
        bool flip_x = false,
        bool flip_y = false,
        int scale = 1,
        const std::array<ChrPalette, 4>* override_palettes = nullptr,
        const std::vector<std::uint8_t>* bg_opaque_mask = nullptr) const;

    void draw_sprite(
        ClassicRgbaSurface& surface,
        std::string_view key,
        int anchor_screen_x,
        int anchor_screen_y,
        bool flip_x = false,
        bool flip_y = false,
        int scale = 1,
        std::uint8_t team_id = 0,
        bool away_kit = false,
        bool is_keeper = false,
        const std::vector<std::uint8_t>* bg_opaque_mask = nullptr) const;

    void draw_sprite_with_kit(
        ClassicRgbaSurface& surface,
        std::string_view key,
        int anchor_screen_x,
        int anchor_screen_y,
        bool flip_x,
        bool flip_y,
        int scale,
        const ClassicTeamKit& kit,
        bool is_keeper = false,
        const std::vector<std::uint8_t>* bg_opaque_mask = nullptr) const;

    // Scene compositors for Classic pitch, HUD, radar, portraits, action cards & live match state.
    ClassicRgbaSurface create_surface_for_viewport(
        const ClassicViewportSpec& spec,
        ClassicPixelFormat format = ClassicPixelFormat::rgba8888) const;

    void render_pitch(
        ClassicRgbaSurface& surface,
        const ClassicPitchViewport& viewport,
        std::vector<std::uint8_t>* out_bg_opaque_mask = nullptr) const;

    void render_radar_minimap(
        ClassicRgbaSurface& surface,
        const MatchRuntimeState& state,
        const ClassicViewportSpec& spec,
        int x,
        int y,
        int width,
        int height) const;

    void render_hud_overlay(
        ClassicRgbaSurface& surface,
        const MatchRuntimeState& state,
        const ClassicViewportSpec& spec) const;

    void draw_portrait(
        ClassicRgbaSurface& surface,
        std::uint8_t actor_id,
        int dst_x,
        int dst_y,
        int scale = 1,
        std::uint8_t team_id = 0,
        bool away_kit = false,
        bool flip_x = false,
        std::string_view expression = {},
        std::uint64_t elapsed_ms = 0u) const;

    void draw_action_card(
        ClassicRgbaSurface& surface,
        std::string_view action_key,
        int dst_x,
        int dst_y,
        int scale = 1,
        bool flip_x = false,
        std::uint64_t elapsed_ms = 0u) const;

    // Renders a full Classic match frame without modifying MatchRuntimeState.
    void render_match_frame(
        ClassicRgbaSurface& surface,
        const MatchRuntimeState& state,
        const ClassicViewportSpec& spec = {},
        std::uint8_t anim_tick = 0,
        std::optional<std::uint16_t> focus_x_override = std::nullopt) const;

    void refresh_manifest_cache_flags() noexcept;

private:
    std::optional<ClassicSpritePackManifest> manifest_{};
    std::vector<ChrTile> chr_tiles_{};
    std::unordered_map<std::string, ClassicChrSprite> chr_sprites_{};
    std::array<ChrPalette, 4> chr_palettes_{};
    std::array<std::optional<ClassicTeamKit>, classic_team_kit_count> custom_home_kits_{};
    std::array<std::optional<ClassicTeamKit>, classic_team_kit_count> custom_away_kits_{};
    std::unordered_map<std::uint8_t, ClassicTeamKit> custom_actor_kits_{};
    std::uint8_t home_team_id_ = 0;
    std::uint8_t away_team_id_ = 3;
    bool away_uses_alternate_kit_ = false;
    bool has_any_actor_overrides_ = false;
    std::uint64_t reload_ok_count_ = 0;
    std::uint64_t reload_fail_count_ = 0;
    std::size_t unresolved_clip_frame_count_ = 0;
    std::size_t unresolved_character_asset_count_ = 0;
    std::string last_reload_error_{};
};

struct ClassicSpritePackParitySelfCheckReport {
    std::array<std::uint64_t, 4> frame_hashes_rgba{};
    std::array<std::uint64_t, 4> frame_hashes_bgra{};
    std::uint64_t portrait_t0_hash = 0;
    std::uint64_t portrait_t1_hash = 0;
    std::uint64_t action_t0_hash = 0;
    std::uint64_t action_t1_hash = 0;
    bool frames_progressed = false;
    bool bgra_rgba_roundtrip_exact = false;
    bool portrait_progressed = false;
    bool action_card_progressed = false;
};

void prepare_and_render_classic_sprite_surface(
    const ClassicSpritePackRenderer& renderer,
    ClassicRgbaSurface& surface,
    const MatchRuntimeState& state,
    const ClassicViewportSpec& spec,
    std::uint8_t anim_tick,
    std::optional<std::uint16_t> focus_x_override = std::nullopt,
    ClassicPixelFormat format = ClassicPixelFormat::bgra8888);

ClassicSpritePackParitySelfCheckReport run_classic_sprite_pack_self_check(
    const ClassicSpritePackRenderer& renderer,
    const MatchRuntimeState& state,
    const ClassicViewportSpec& spec,
    std::uint8_t portrait_actor_id = 10u,
    std::string_view portrait_expr = {},
    std::string_view action_key = "shot",
    std::uint64_t clip_step_ms = 64u);

ClassicCharacterAssetStatusSummary summarize_character_assets_status(
    const ClassicSpritePackRenderer* renderer) noexcept;

std::string format_classic_sprite_pack_self_check_json(
    const ClassicSpritePackParitySelfCheckReport& report,
    const ClassicCharacterAssetStatusSummary& status);

} // namespace captain
