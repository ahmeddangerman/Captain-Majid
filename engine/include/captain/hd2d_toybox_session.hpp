#pragma once

#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/hd2d_cube_lut.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

class Hd2dGlOffscreenContext;
class Hd2dGlPostprocessPass;

inline constexpr std::string_view kHd2dToyboxLookSchema = "captain.hd2d.toybox_look.v1";
inline constexpr std::uint32_t kHd2dToyboxLookFormatVersion = 1u;
inline constexpr std::size_t kHd2dToyboxMaxJsonBytes = 65536u;
inline constexpr std::size_t kHd2dToyboxMaxParticles = 160u;
inline constexpr std::size_t kHd2dToyboxCustomSpriteSlots = 3u;
inline constexpr std::size_t kHd2dToyboxShowcaseSceneCount = 8u;
inline constexpr std::uint8_t kHd2dToyboxMinStage = 1u;
inline constexpr std::uint8_t kHd2dToyboxMaxStage = 34u;

enum class Hd2dToyboxWeatherMood : std::uint8_t {
    clear_day = 0u,
    golden_sunset = 1u,
    night_floodlight = 2u,
    rain_derby = 3u,
    snow = 4u
};

enum class Hd2dToyboxTextureTier : std::uint8_t {
    classic_1x = 0u,
    detailed_2x = 1u,
    hybrid = 2u
};

enum class Hd2dToyboxCompareMode : std::uint8_t {
    slot_a = 0u,
    slot_b = 1u,
    classic_original = 2u,
    split_wipe = 3u,
    depth_map = 4u,
    side_by_side = 5u
};

enum class Hd2dToyboxBurstKind : std::uint8_t {
    turf_dust = 0u,
    kick_spark = 1u,
    rain_splash = 2u,
    snow_flake = 3u
};

enum class Hd2dToyboxBackend : std::uint8_t {
    auto_detect = 0u,
    cpu = 1u,
    gl33 = 2u
};

enum class Hd2dToyboxShowcaseScene : std::uint8_t {
    dribble = 0u,
    duel_clash = 1u,
    special_shot = 2u,
    keeper_save = 3u,
    goal_celebration = 4u,
    ball_flight = 5u,
    penalty_kick = 6u,
    story_cutscene = 7u
};

enum class Hd2dToyboxTextureSource : std::uint8_t {
    synthetic_fallback = 0u,
    chr_rom = 1u,
    sprite_pack = 2u,
    sprite_pack_and_chr = 3u
};

enum class Hd2dToyboxCameraView : std::uint8_t {
    ct2_eye_level = 0u,
    diorama_3d = 1u
};

std::string_view to_string(Hd2dToyboxWeatherMood mood) noexcept;
std::string_view to_weather_tod_string(Hd2dToyboxWeatherMood mood) noexcept;
std::string_view to_string(Hd2dToyboxTextureTier tier) noexcept;
std::string_view to_string(Hd2dToyboxCompareMode mode) noexcept;
std::string_view to_string(Hd2dToyboxBurstKind kind) noexcept;
std::string_view to_string(Hd2dToyboxBackend backend) noexcept;
std::string_view to_string(Hd2dToyboxShowcaseScene scene) noexcept;
std::string_view to_string(Hd2dToyboxTextureSource source) noexcept;
std::string_view to_string(Hd2dToyboxCameraView view) noexcept;

bool parse_hd2d_toybox_weather_mood(std::string_view name, Hd2dToyboxWeatherMood& out) noexcept;
bool parse_hd2d_toybox_texture_tier(std::string_view name, Hd2dToyboxTextureTier& out) noexcept;
bool parse_hd2d_toybox_compare_mode(std::string_view name, Hd2dToyboxCompareMode& out) noexcept;
bool parse_hd2d_toybox_burst_kind(std::string_view name, Hd2dToyboxBurstKind& out) noexcept;
bool parse_hd2d_toybox_backend(std::string_view name, Hd2dToyboxBackend& out) noexcept;
bool parse_hd2d_toybox_showcase_scene(std::string_view name, Hd2dToyboxShowcaseScene& out) noexcept;
bool parse_hd2d_toybox_camera_view(std::string_view name, Hd2dToyboxCameraView& out) noexcept;

inline constexpr std::string_view kHd2dToyboxScenesSchema = "captain.hd2d.toybox_scenes.v1";
inline constexpr std::string_view kHd2dToyboxWeatherMoodsSchema = "captain.hd2d.toybox_weather_moods.v1";
inline constexpr std::string_view kHd2dToyboxCameraSweepSchema = "captain.hd2d.toybox_camera_sweep.v1";
inline constexpr std::string_view kHd2dToyboxMoodMatrixSchema = "captain.hd2d.toybox_mood_matrix.v1";
inline constexpr std::string_view kHd2dToyboxResolveBundleSchema = "captain.hd2d.toybox_resolve_bundle.v1";
inline constexpr std::string_view kHd2dToyboxLiveSnapshotSchema = "captain.hd2d.toybox_live_snapshot.v1";
inline constexpr std::uint32_t kHd2dToyboxMaxSweepFrames = 60u;
std::string serialize_hd2d_toybox_scenes_json();
std::string serialize_hd2d_toybox_weather_moods_json();

// Live gameplay scene snapshot captured from Classic host / recording (--dump-live-scene-json or supervisory telemetry).
struct Hd2dToyboxLiveActorSnapshot {
    bool active = false;
    bool is_ball = false;
    bool is_keeper = false;
    bool away_team = false;
    bool flip_x = false;
    std::uint8_t actor_id = 0u;
    float x = 0.5f;
    float y = 0.65f;
    float height_px = 0.0f;
    float depth = 0.5f;
    float scale = 3.0f;
};

struct Hd2dToyboxLiveSceneSnapshot {
    bool valid = false;
    Hd2dToyboxShowcaseScene scene = Hd2dToyboxShowcaseScene::dribble;
    std::uint8_t stage = 1u;
    std::uint8_t home_team_id = 0u;
    std::uint8_t away_team_id = 3u;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    std::uint32_t clock_ticks = 0u;
    std::uint32_t frame_num = 1u;
    bool has_camera = false;
    float tilt_deg = 24.0f;
    float fov_deg = 42.0f;
    float camera_height = 1.25f;
    float zoom = 1.0f;
    float focal_distance = 0.52f;
    std::array<Hd2dToyboxLiveActorSnapshot, 4> actors{};
    Hd2dToyboxLiveActorSnapshot ball{};
};

// Strictly atomic live-scene snapshot JSON parser (on error, out_snapshot stays unchanged).
bool parse_hd2d_toybox_live_scene_snapshot_json(
    std::string_view json_utf8,
    Hd2dToyboxLiveSceneSnapshot& out_snapshot,
    std::string* error_out = nullptr);

// External JSON look-development preset for the Phase 0 Toybox workbench.
struct Hd2dToyboxLookSpec {
    std::uint32_t format_version = kHd2dToyboxLookFormatVersion;
    std::string look_name{"sandbox_look"};

    // Camera
    Hd2dToyboxCameraView camera_view = Hd2dToyboxCameraView::ct2_eye_level;
    float tilt_deg = 24.0f;
    float fov_deg = 42.0f;
    float camera_height = 1.25f;
    float zoom = 1.0f;

    // Optical Depth of Field (DoF)
    bool dof_enabled = true;
    float focal_distance = 0.52f;
    float aperture_blur = 0.42f;
    float near_falloff = 0.22f;
    float far_falloff = 0.24f;

    // Grounded Directional Shadows
    bool shadows_enabled = true;
    float sun_azimuth_deg = 38.0f;
    float sun_elevation_deg = 42.0f;
    float shadow_softness = 0.35f;
    float shadow_opacity = 0.58f;

    // Lighting & Weather Mood
    Hd2dToyboxWeatherMood weather_mood = Hd2dToyboxWeatherMood::clear_day;
    float floodlight_intensity = 0.35f;
    float rim_light_strength = 0.45f;
    float ambient_r = 0.96f;
    float ambient_g = 0.98f;
    float ambient_b = 1.00f;
    float horizon_haze = 0.14f;
    float bloom_threshold = 0.72f;
    float bloom_intensity = 0.32f;

    // Color Grade & DaVinci Resolve .cube LUT
    float contrast = 1.05f;
    float saturation = 1.08f;
    float warmth = 0.02f;
    std::string lut_cube_path{};
    std::string lut_mood_preset{};
    float lut_intensity = 0.85f;
    std::string custom_glsl_path{};

    // Sprites, Particles & Cut-In Preview
    Hd2dToyboxTextureTier texture_tier = Hd2dToyboxTextureTier::classic_1x;
    std::string sprite_folder_override{};
    float turf_dust_rate = 0.55f;
    float kick_spark_intensity = 0.65f;
    float rain_density = 0.0f;
    float snow_density = 0.0f;
    bool show_cutin_overlay = false;
    bool show_pixel_grid = false;
};

Hd2dToyboxLookSpec make_default_hd2d_toybox_look();
Hd2dToyboxLookSpec make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood mood);
Hd2dCubeLutSynthParams make_weather_mood_lut_synth_params(
    Hd2dToyboxWeatherMood mood,
    std::uint32_t size = 17u);
void clamp_hd2d_toybox_look(Hd2dToyboxLookSpec& spec) noexcept;

struct Hd2dToyboxAscCdl {
    std::string id{"sandbox_look"};
    std::array<float, 3> slope{{1.0f, 1.0f, 1.0f}};
    std::array<float, 3> offset{{0.0f, 0.0f, 0.0f}};
    std::array<float, 3> power{{1.0f, 1.0f, 1.0f}};
    float saturation = 1.0f;
};

struct Hd2dToyboxLookPackResult {
    std::string pack_dir{};
    std::string look_preset_path{};
    std::string cube_path{};
    std::string cdl_path{};
    Hd2dToyboxLookSpec look{};
    Hd2dCubeLut3D lut{};
    Hd2dToyboxAscCdl cdl{};
};

// Phase 1.9 Camera-Sweep Turntable Keyframe (zero-alloc POD floats).
struct Hd2dToyboxCameraKeyframe {
    float tilt_deg = 24.0f;
    float fov_deg = 42.0f;
    float camera_height = 1.25f;
    float zoom = 1.0f;
    float focal_distance = 0.52f;
    float aperture_blur = 0.42f;
    float bloom_intensity = 0.32f;
};
using CameraKeyframe = Hd2dToyboxCameraKeyframe;

struct Hd2dToyboxCameraSweepSpec {
    CameraKeyframe start{};
    CameraKeyframe end{};
    std::uint32_t frame_count = 24u;
    std::uint32_t start_frame_num = 1u;
    float fps = 24.0f;
};

struct Hd2dToyboxCameraSweepFrameInfo {
    std::uint32_t index = 0u;
    std::uint32_t frame_num = 1u;
    float t = 0.0f;
    float smooth_t = 0.0f;
    CameraKeyframe keyframe{};
    std::uint64_t frame_hash_fnv1a = 0u;
    std::string file{};
};

struct Hd2dToyboxCameraSweepResult {
    std::string output_dir{};
    std::string manifest_path{};
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t frame_count = 0u;
    Hd2dToyboxShowcaseScene showcase_scene = Hd2dToyboxShowcaseScene::dribble;
    Hd2dToyboxWeatherMood weather_mood = Hd2dToyboxWeatherMood::clear_day;
    Hd2dToyboxBackend active_backend = Hd2dToyboxBackend::cpu;
    Hd2dToyboxCameraSweepSpec spec{};
    std::vector<Hd2dToyboxCameraSweepFrameInfo> frames{};
};

struct Hd2dToyboxMoodMatrixEntry {
    Hd2dToyboxWeatherMood weather_mood = Hd2dToyboxWeatherMood::clear_day;
    std::string weather_tod{};
    std::string label{};
    std::string bmp_path{};
    std::string pack_dir{};
    std::string look_preset_path{};
    std::string cube_path{};
    std::string cdl_path{};
    std::uint32_t lut_size = 0u;
    std::uint64_t lut_digest_fnv1a = 0u;
    std::uint64_t frame_hash_fnv1a = 0u;
};

struct Hd2dToyboxMoodMatrixResult {
    std::string output_dir{};
    std::string manifest_path{};
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t frame_num = 1u;
    Hd2dToyboxShowcaseScene showcase_scene = Hd2dToyboxShowcaseScene::dribble;
    Hd2dToyboxBackend active_backend = Hd2dToyboxBackend::cpu;
    std::vector<Hd2dToyboxMoodMatrixEntry> entries{};
};

struct Hd2dToyboxResolveBundleResult {
    std::string output_dir{};
    std::string manifest_path{};
    std::string classic_ref_path{};
    std::string hd2d_ref_path{};
    std::string depth_ref_path{};
    std::string cube_path{};
    std::string cdl_path{};
    std::string camera_sweep_path{};
    std::string import_guide_path{};
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t frame_num = 1u;
    std::uint32_t lut_size = 0u;
    std::uint64_t lut_digest_fnv1a = 0u;
    std::uint64_t classic_frame_hash_fnv1a = 0u;
    std::uint64_t hd2d_frame_hash_fnv1a = 0u;
    std::uint64_t depth_frame_hash_fnv1a = 0u;
    Hd2dToyboxShowcaseScene showcase_scene = Hd2dToyboxShowcaseScene::dribble;
    Hd2dToyboxWeatherMood weather_mood = Hd2dToyboxWeatherMood::clear_day;
    Hd2dToyboxBackend active_backend = Hd2dToyboxBackend::cpu;
};

float hd2d_toybox_smoothstep(float t) noexcept;
CameraKeyframe make_hd2d_toybox_camera_keyframe(const Hd2dToyboxLookSpec& spec) noexcept;
void clamp_hd2d_toybox_camera_keyframe(CameraKeyframe& kf) noexcept;
CameraKeyframe interpolate_hd2d_toybox_camera_keyframe(
    const CameraKeyframe& start_kf,
    const CameraKeyframe& end_kf,
    float t) noexcept;
void apply_hd2d_toybox_camera_keyframe_in_place(
    const CameraKeyframe& kf,
    Hd2dToyboxLookSpec& spec) noexcept;
Hd2dToyboxCameraSweepSpec make_default_hd2d_toybox_camera_sweep(
    const Hd2dToyboxLookSpec& base_spec) noexcept;
void clamp_hd2d_toybox_camera_sweep_spec(Hd2dToyboxCameraSweepSpec& spec) noexcept;

Hd2dToyboxAscCdl make_hd2d_toybox_asc_cdl(const Hd2dToyboxLookSpec& spec) noexcept;
std::string serialize_hd2d_toybox_cdl_xml(const Hd2dToyboxLookSpec& spec);
bool parse_hd2d_toybox_cdl_xml(
    std::string_view xml_utf8,
    Hd2dToyboxAscCdl& out_cdl,
    std::string* error_out = nullptr);

bool validate_hd2d_toybox_pack_dir_outside_repo(
    const std::string& dir_utf8,
    std::string* error_out = nullptr,
    const std::string& repo_root_utf8 = {});

bool export_hd2d_toybox_look_pack(
    const std::string& dir_utf8,
    const Hd2dToyboxLookSpec& spec,
    const Hd2dCubeLut3D* lut,
    Hd2dToyboxLookPackResult* result_out = nullptr,
    std::string* error_out = nullptr,
    const std::string& repo_root_utf8 = {});

bool import_hd2d_toybox_look_pack(
    const std::string& dir_utf8,
    Hd2dToyboxLookPackResult& out_pack,
    std::string* error_out = nullptr);

// Strictly atomic JSON parser/serializer (on error, out_spec stays unchanged).
bool parse_hd2d_toybox_look_json(
    std::string_view json_utf8,
    Hd2dToyboxLookSpec& out_spec,
    std::string* error_out = nullptr);
std::string serialize_hd2d_toybox_look_json(const Hd2dToyboxLookSpec& spec);

struct Hd2dToyboxRenderStats {
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t active_particles = 0u;
    bool lut_applied = false;
    bool shadows_drawn = false;
    bool dof_applied = false;
    bool custom_sprite_active = false;
    bool custom_shader_active = false;
    Hd2dToyboxBackend active_backend = Hd2dToyboxBackend::cpu;
    Hd2dToyboxShowcaseScene showcase_scene = Hd2dToyboxShowcaseScene::dribble;
    Hd2dToyboxWeatherMood weather_mood = Hd2dToyboxWeatherMood::clear_day;
    Hd2dToyboxCameraView camera_view = Hd2dToyboxCameraView::ct2_eye_level;
    std::uint64_t frame_hash_fnv1a = 0u;
    std::uint32_t lut_size = 0u;
    bool lut_synthesized = false;
    std::uint8_t stage = 1u;
    Hd2dToyboxTextureSource texture_source = Hd2dToyboxTextureSource::synthetic_fallback;
    bool live_snapshot_active = false;
    std::uint32_t chr_tile_count = 0u;
    std::uint32_t pack_sprite_count = 0u;
};

// Lightweight 2.5D Look-Dev Sandbox Renderer (zero steady heap allocations).
class Hd2dToyboxRenderer {
public:
    Hd2dToyboxRenderer();
    ~Hd2dToyboxRenderer();

    Hd2dToyboxRenderer(const Hd2dToyboxRenderer&) = delete;
    Hd2dToyboxRenderer& operator=(const Hd2dToyboxRenderer&) = delete;

    // Atomic backend selection (auto | cpu | gl33).
    // Returns false and preserves prior backend/state if gl33 is explicitly requested without an active GL 3.3 Core context.
    bool set_backend(Hd2dToyboxBackend backend, std::string* error_out = nullptr);
    Hd2dToyboxBackend requested_backend() const noexcept { return requested_backend_; }
    Hd2dToyboxBackend active_backend() const noexcept { return active_backend_; }
    const std::string& backend_diagnostic() const noexcept { return backend_diagnostic_; }
    const std::string& last_error() const noexcept { return last_error_; }

    bool resize(std::uint32_t width, std::uint32_t height);
    std::uint32_t width() const noexcept { return width_; }
    std::uint32_t height() const noexcept { return height_; }

    void set_look_a(const Hd2dToyboxLookSpec& spec);
    void set_look_b(const Hd2dToyboxLookSpec& spec);
    void apply_camera_keyframe_a(const CameraKeyframe& kf) noexcept;
    void apply_camera_keyframe_b(const CameraKeyframe& kf) noexcept;
    const Hd2dToyboxLookSpec& look_a() const noexcept { return look_a_; }
    const Hd2dToyboxLookSpec& look_b() const noexcept { return look_b_; }

    bool export_camera_sweep(
        const std::string& dir_utf8,
        const Hd2dToyboxCameraSweepSpec& sweep_spec,
        Hd2dToyboxCameraSweepResult* result_out = nullptr,
        std::string* error_out = nullptr,
        const std::string& repo_root_utf8 = {});

    bool export_mood_matrix(
        const std::string& dir_utf8,
        std::uint32_t frame_num = 1u,
        Hd2dToyboxMoodMatrixResult* result_out = nullptr,
        std::string* error_out = nullptr,
        const std::string& repo_root_utf8 = {});

    bool export_resolve_reference_bundle(
        const std::string& dir_utf8,
        std::uint32_t frame_num = 0u,
        Hd2dToyboxResolveBundleResult* result_out = nullptr,
        std::string* error_out = nullptr,
        const std::string& repo_root_utf8 = {});

    bool set_weather_mood_preset(
        Hd2dToyboxWeatherMood mood,
        bool apply_lut = true,
        std::string* error_out = nullptr);
    bool set_weather_mood_by_name(
        std::string_view name,
        bool apply_lut = true,
        std::string* error_out = nullptr);

    bool export_look_pack(
        std::size_t slot_index,
        const std::string& dir_utf8,
        std::string* error_out = nullptr,
        const std::string& repo_root_utf8 = {},
        Hd2dToyboxLookPackResult* result_out = nullptr) const;
    bool import_look_pack(
        std::size_t slot_index,
        const std::string& dir_utf8,
        std::string* error_out = nullptr,
        Hd2dToyboxLookPackResult* result_out = nullptr);

    void set_compare_mode(Hd2dToyboxCompareMode mode) noexcept {
        compare_mode_ = mode;
        depth_dirty_ = true;
    }
    Hd2dToyboxCompareMode compare_mode() const noexcept { return compare_mode_; }
    void set_showcase_scene(Hd2dToyboxShowcaseScene scene) noexcept {
        showcase_scene_ = scene;
        depth_dirty_ = true;
    }
    bool set_showcase_scene_by_name(std::string_view name, std::string* error_out = nullptr);
    Hd2dToyboxShowcaseScene showcase_scene() const noexcept { return showcase_scene_; }
    void set_camera_view(Hd2dToyboxCameraView view) noexcept {
        look_a_.camera_view = view;
        look_b_.camera_view = view;
        depth_dirty_ = true;
    }
    bool set_camera_view_by_name(std::string_view name, std::string* error_out = nullptr);
    Hd2dToyboxCameraView camera_view() const noexcept {
        return (compare_mode_ == Hd2dToyboxCompareMode::slot_b) ? look_b_.camera_view : look_a_.camera_view;
    }
    void set_split_ratio(float ratio) noexcept;
    float split_ratio() const noexcept { return split_ratio_; }

    // Deterministic normalized [0.0, 1.0] scene depth sampler at UV coordinates (u, v).
    float sample_scene_depth_at_uv(float u, float v) const noexcept;

    // Set external LUT for slot A or B (empty/invalid clears LUT cleanly).
    void set_lut_a(const Hd2dCubeLut3D* lut);
    void set_lut_b(const Hd2dCubeLut3D* lut);

    // Synthesize procedural 3D .cube LUT directly into runtime slot A or B (atomic on error).
    bool set_synthesized_lut_a(const Hd2dCubeLutSynthParams& params, std::string* error_out = nullptr);
    bool set_synthesized_lut_b(const Hd2dCubeLutSynthParams& params, std::string* error_out = nullptr);
    const Hd2dCubeLut3D* lut_a() const noexcept { return has_lut_a_ ? &lut_a_ : nullptr; }
    const Hd2dCubeLut3D* lut_b() const noexcept { return has_lut_b_ ? &lut_b_ : nullptr; }
    bool lut_a_synthesized() const noexcept { return has_lut_a_ && lut_a_synthesized_; }
    bool lut_b_synthesized() const noexcept { return has_lut_b_ && lut_b_synthesized_; }
    bool export_active_lut_cube(
        std::size_t slot_index,
        const std::string& path_utf8,
        std::string* error_out = nullptr,
        const std::string& repo_root_utf8 = {}) const;

    // Atomic custom GLSL 3.30 fragment shader hot-swap (GL33 backend).
    // Validation/compile failure or unavailable GL33 context preserves prior shader and returns false.
    bool set_custom_fragment_shader_source(std::string_view fs_source, std::string* error_out = nullptr);
    void clear_custom_fragment_shader() noexcept;
    bool using_custom_shader() const noexcept;

    // Hot-reload custom pixel sprite sheet override (slot 0=striker, 1=defender, 2=ball).
    // Empty rgba clears custom override back to built-in minimal test pixels or loaded pack/CHR.
    bool set_custom_sprite_rgba(
        std::size_t slot_index,
        std::uint32_t w,
        std::uint32_t h,
        const std::uint8_t* rgba,
        std::size_t rgba_size);
    void clear_custom_sprites() noexcept;

    // Classic authentic graphics integration (ClassicSpritePackRenderer + classic_chr_catalog + local discovery).
    // Note: Loading/rebaking allocates during configuration; render_sandbox_frame() remains strictly zero-alloc.
    bool set_stage(std::uint8_t stage_1_to_34, std::string* error_out = nullptr);
    std::uint8_t stage() const noexcept { return stage_; }
    bool load_chr_rom_file(const std::string& path_utf8, std::string* error_out = nullptr);
    bool load_sprite_pack_path(const std::string& dir_or_manifest_utf8, std::string* error_out = nullptr);
    bool discover_and_load_local_graphics(
        const std::string& chr_rom_override_utf8 = {},
        const std::string& sprite_pack_override_utf8 = {},
        std::string* error_out = nullptr);
    void clear_classic_graphics();
    Hd2dToyboxTextureSource texture_source() const noexcept { return texture_source_; }
    std::uint32_t loaded_chr_tile_count() const noexcept;
    std::uint32_t loaded_pack_sprite_count() const noexcept;
    const std::string& loaded_chr_rom_path() const noexcept { return loaded_chr_rom_path_; }
    const std::string& loaded_sprite_pack_path() const noexcept { return loaded_sprite_pack_path_; }

    // Live scene snapshot state (captured from game/recording; zero-alloc during render).
    bool set_live_scene_snapshot(const Hd2dToyboxLiveSceneSnapshot& snapshot, std::string* error_out = nullptr);
    bool load_live_scene_snapshot_json(std::string_view json_utf8, std::string* error_out = nullptr);
    bool load_live_scene_snapshot_file(const std::string& path_utf8, std::string* error_out = nullptr);
    void clear_live_scene_snapshot() noexcept;
    bool has_live_scene_snapshot() const noexcept { return live_snapshot_.valid; }
    const Hd2dToyboxLiveSceneSnapshot& live_scene_snapshot() const noexcept { return live_snapshot_; }

    // Zero-alloc particle simulation & rendering hot path.
    void reset_particles() noexcept;
    void trigger_particle_burst(Hd2dToyboxBurstKind kind, float intensity = 1.0f) noexcept;
    void step_frame(std::uint32_t frame_index = 1u) noexcept;
    bool render_sandbox_frame() noexcept;

    const std::uint8_t* rgba_data() const noexcept {
        return rgba_out_.empty() ? nullptr : rgba_out_.data();
    }
    std::size_t rgba_size_bytes() const noexcept { return rgba_out_.size(); }
    Hd2dToyboxRenderStats last_stats() const noexcept { return last_stats_; }

private:
    struct Particle {
        bool active = false;
        Hd2dToyboxBurstKind kind = Hd2dToyboxBurstKind::turf_dust;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.5f;
        float vx = 0.0f;
        float vy = 0.0f;
        std::uint16_t life = 0u;
        std::uint16_t max_life = 1u;
    };

    struct CustomSpriteBuffer {
        std::uint32_t w = 0u;
        std::uint32_t h = 0u;
        std::vector<std::uint8_t> rgba{};
    };

    struct BakedSpriteBuffer {
        std::uint32_t w = 0u;
        std::uint32_t h = 0u;
        float target_world_h = 16.0f;
        std::vector<std::uint8_t> rgba{};
    };

    struct BakedSceneBuffers {
        std::array<BakedSpriteBuffer, 2> striker_1x{};
        std::array<BakedSpriteBuffer, 2> striker_2x{};
        std::array<BakedSpriteBuffer, 2> defender_1x{};
        std::array<BakedSpriteBuffer, 2> defender_2x{};
        std::array<BakedSpriteBuffer, 2> keeper_1x{};
        std::array<BakedSpriteBuffer, 2> keeper_2x{};
        std::array<BakedSpriteBuffer, 2> ball{};
        std::array<BakedSpriteBuffer, 2> eye_ball{};
        std::array<BakedSpriteBuffer, 2> fx{};
        BakedSpriteBuffer backdrop{};
        BakedSpriteBuffer portrait_hero{};
        BakedSpriteBuffer portrait_rival{};
    };

    void rebake_sprite_cache();
    void update_texture_source_flags() noexcept;

    void render_view_into(
        const Hd2dToyboxLookSpec& spec,
        const Hd2dCubeLut3D* lut,
        bool classic_flat,
        bool skip_postprocess,
        std::vector<std::uint8_t>& target_rgba,
        std::size_t vp_x0 = 0u,
        std::size_t vp_w = 0u) noexcept;

    bool ensure_gl_pass_ready(std::string* error_out);
    bool ensure_cpu_pass_ready(std::string* error_out);
    bool export_resolve_reference_bundle_impl(
        const std::string* dir_utf8_or_null,
        std::uint32_t frame_num,
        Hd2dToyboxResolveBundleResult* result_out,
        std::string* error_out,
        const std::string& repo_root_utf8);
    friend std::string run_hd2d_toybox_self_check_json();
    bool sync_pass_lut(
        Hd2dGlPostprocessPass& pass,
        std::uint8_t needed_slot,
        const Hd2dCubeLut3D* active_lut,
        std::uint8_t& uploaded_slot,
        bool& dirty_a,
        bool& dirty_b) noexcept;

    std::uint32_t width_ = 0u;
    std::uint32_t height_ = 0u;
    std::uint32_t frame_counter_ = 0u;
    std::uint32_t rng_state_ = 0x2468ACE1u;

    Hd2dToyboxBackend requested_backend_ = Hd2dToyboxBackend::auto_detect;
    Hd2dToyboxBackend active_backend_ = Hd2dToyboxBackend::cpu;
    std::string backend_diagnostic_{};
    std::string last_error_{};

    Hd2dToyboxLookSpec look_a_ = make_default_hd2d_toybox_look();
    Hd2dToyboxLookSpec look_b_ = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::golden_sunset);
    Hd2dToyboxCompareMode compare_mode_ = Hd2dToyboxCompareMode::slot_a;
    Hd2dToyboxShowcaseScene showcase_scene_ = Hd2dToyboxShowcaseScene::dribble;
    float split_ratio_ = 0.5f;

    bool has_lut_a_ = false;
    bool has_lut_b_ = false;
    bool lut_a_synthesized_ = false;
    bool lut_b_synthesized_ = false;
    bool depth_dirty_ = true;
    bool gl_lut_dirty_a_ = false;
    bool gl_lut_dirty_b_ = false;
    bool cpu_lut_dirty_a_ = false;
    bool cpu_lut_dirty_b_ = false;
    std::uint8_t uploaded_gl_lut_slot_ = 0u;
    std::uint8_t uploaded_cpu_lut_slot_ = 0u;
    Hd2dCubeLut3D lut_a_{};
    Hd2dCubeLut3D lut_b_{};

    std::array<CustomSpriteBuffer, kHd2dToyboxCustomSpriteSlots> custom_sprites_{};
    std::array<Particle, kHd2dToyboxMaxParticles> particles_{};

    std::unique_ptr<ClassicSpritePackRenderer> sprite_pack_{};
    std::uint8_t stage_ = 1u;
    Hd2dToyboxTextureSource texture_source_ = Hd2dToyboxTextureSource::synthetic_fallback;
    std::string loaded_chr_rom_path_{};
    std::string loaded_sprite_pack_path_{};
    Hd2dToyboxLiveSceneSnapshot live_snapshot_{};
    std::array<BakedSceneBuffers, kHd2dToyboxShowcaseSceneCount> scene_baked_{};
    BakedSpriteBuffer env_crowd_strip_{};
    BakedSpriteBuffer env_sky_clouds_{};
    BakedSpriteBuffer env_stadium_stands_{};
    BakedSpriteBuffer env_defenders_sil_{};
    BakedSpriteBuffer env_goal_net_left_{};
    BakedSpriteBuffer env_goal_net_right_{};
    BakedSpriteBuffer env_turf_light_{};
    BakedSpriteBuffer env_turf_dark_{};
    BakedSpriteBuffer env_turf_line_{};
    BakedSpriteBuffer env_goal_net_{};
    BakedSpriteBuffer env_goal_post_{};

    std::vector<std::uint8_t> rgba_out_{};
    std::vector<std::uint8_t> rgba_left_tmp_{};
    std::vector<std::uint8_t> rgba_scene_tmp_{};
    std::vector<float> depth_buf_{};
    std::vector<std::uint8_t> blur_tmp_{};
    Hd2dToyboxRenderStats last_stats_{};

    std::unique_ptr<Hd2dGlOffscreenContext> gl_ctx_{};
    std::unique_ptr<Hd2dGlPostprocessPass> gl_pass_{};
    std::unique_ptr<Hd2dGlPostprocessPass> cpu_pass_{};
};

// Analytic deterministic normalized [0.0, 1.0] scene depth evaluator for a look preset & showcase scene.
float sample_hd2d_toybox_scene_depth_at_uv(
    const Hd2dToyboxLookSpec& spec,
    float u,
    float v,
    std::uint32_t frame_index = 1u,
    bool classic_flat = false,
    Hd2dToyboxShowcaseScene scene = Hd2dToyboxShowcaseScene::dribble) noexcept;

// Writes RGBA8 top-down framebuffer as standard 24-bit uncompressed BMP outside Git.
bool write_hd2d_toybox_bmp_file(
    const std::string& path_utf8,
    std::uint32_t width,
    std::uint32_t height,
    const std::uint8_t* rgba,
    std::string* error_out = nullptr);

std::string run_hd2d_toybox_self_check_json();

} // namespace captain
