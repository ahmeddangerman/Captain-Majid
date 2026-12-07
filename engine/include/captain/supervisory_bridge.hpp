#pragma once

#include "captain/boss_moment_bindings.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/hot_reload_watcher.hpp"
#include "captain/match_runtime.hpp"
#include "captain/memory_arena.hpp"
#include "captain/presentation_ecs.hpp"
#include "captain/render_backend.hpp"
#include "captain/sim_presentation_events.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace captain {

inline constexpr std::uint32_t kSupervisoryProtocolVersion = 1u;
inline constexpr std::size_t kMaxSupervisoryLineBytes = 65536u;
inline constexpr std::size_t kMaxSupervisoryPendingSendBytes = 512u * 1024u;
inline constexpr std::size_t kMaxSupervisoryClients = 8u;
inline constexpr std::size_t kFrameProfilerHistoryCapacity = 120u;

inline constexpr int kJsonRpcParseError = -32700;
inline constexpr int kJsonRpcInvalidRequest = -32600;
inline constexpr int kJsonRpcMethodNotFound = -32601;
inline constexpr int kJsonRpcInvalidParams = -32602;
inline constexpr int kJsonRpcOriginalLockedOut = -32001;

struct FrameProfilerSnapshot {
    std::uint64_t sim_us = 0u;
    std::uint64_t ecs_us = 0u;
    std::uint64_t render_us = 0u;
    std::uint64_t audio_us = 0u;
    std::uint64_t frame_total_us = 0u;
    double avg_frame_us = 0.0;
    std::uint64_t min_frame_us = 0u;
    std::uint64_t max_frame_us = 0u;
    std::uint64_t p95_frame_us = 0u;
    std::uint64_t p99_frame_us = 0u;
    double within_60hz_budget_pct = 100.0;
    std::uint64_t frame_budget_overrun_count = 0u;
    std::size_t sample_count = 0u;
    std::array<std::uint64_t, kFrameProfilerHistoryCapacity> frame_history_us{};
};

// Per-phase microsecond frame-time profiler with a 120-frame rolling ring buffer
// computing exact rolling mean (avg_frame_us) and 95th percentile (p95_frame_us).
class FrameProfiler {
public:
    void reset() noexcept;
    void begin_frame() noexcept;
    void add_sim_us(std::uint64_t us) noexcept { cur_sim_us_ += us; }
    void add_ecs_us(std::uint64_t us) noexcept { cur_ecs_us_ += us; }
    void add_render_us(std::uint64_t us) noexcept { cur_render_us_ += us; }
    void add_audio_us(std::uint64_t us) noexcept { cur_audio_us_ += us; }
    void set_explicit_frame_phases_us(
        std::uint64_t sim_us,
        std::uint64_t ecs_us,
        std::uint64_t render_us,
        std::uint64_t audio_us,
        std::uint64_t frame_total_us_override = 0u) noexcept;
    void end_frame() noexcept;

    void push_completed_sample(
        std::uint64_t sim_us,
        std::uint64_t ecs_us,
        std::uint64_t render_us,
        std::uint64_t audio_us,
        std::uint64_t frame_total_us) noexcept;

    FrameProfilerSnapshot snapshot() const noexcept;
    std::uint64_t frame_budget_overrun_count() const noexcept { return frame_budget_overrun_count_; }

private:
    std::chrono::steady_clock::time_point frame_start_{};
    bool frame_started_ = false;
    std::uint64_t cur_sim_us_ = 0u;
    std::uint64_t cur_ecs_us_ = 0u;
    std::uint64_t cur_render_us_ = 0u;
    std::uint64_t cur_audio_us_ = 0u;
    std::uint64_t cur_explicit_total_us_ = 0u;
    bool has_explicit_total_ = false;

    std::uint64_t last_sim_us_ = 0u;
    std::uint64_t last_ecs_us_ = 0u;
    std::uint64_t last_render_us_ = 0u;
    std::uint64_t last_audio_us_ = 0u;
    std::uint64_t last_frame_total_us_ = 0u;
    double avg_frame_us_ = 0.0;
    std::uint64_t min_frame_us_ = 0u;
    std::uint64_t max_frame_us_ = 0u;
    std::uint64_t p95_frame_us_ = 0u;
    std::uint64_t p99_frame_us_ = 0u;
    double within_60hz_budget_pct_ = 100.0;
    std::uint64_t frame_budget_overrun_count_ = 0u;

    std::array<std::uint64_t, kFrameProfilerHistoryCapacity> history_{};
    std::size_t head_ = 0u;
    std::size_t count_ = 0u;
};

struct SupervisoryHotReloadStatus {
    bool attached = false;
    std::string pack_id{};
    std::uint64_t generation = 0u;
    std::uint64_t rollback_count = 0u;
    std::uint64_t dry_run_passed_count = 0u;
    std::uint64_t dry_run_rejected_count = 0u;
    std::uint64_t poll_count = 0u;
    std::uint64_t reload_count = 0u;
    std::string last_error{};
};

struct SupervisoryCustomShaderStatus {
    bool active = false;
    std::string path{};
    std::uint64_t rollback_count = 0u;
    bool validation_ok = true;
    std::string last_error{};
    std::uint64_t source_hash = 0u;
};

struct SupervisoryTelemetrySnapshot {
    std::uint64_t frame_index = 0u;
    double fps = 0.0;
    std::uint16_t match_phase_id = 0u;
    std::string match_phase_name{"field"};
    std::uint16_t match_clock = 0u;
    std::uint8_t home_goals = 0u;
    std::uint8_t away_goals = 0u;
    bool original_rules_locked = true;
    RenderBackendKind active_backend = RenderBackendKind::software_reference;
    std::string active_shader{"crisp_pixel"};
    FrameScratchTelemetry frame_scratch{};
    ArenaTelemetry match_persistent{};
    std::size_t cached_stage_slices = 0u;
    MatchStageCacheTelemetry stage_cache{};
    std::size_t ecs_transforms = 0u;
    std::size_t ecs_point_lights = 0u;
    std::size_t ecs_spot_lights = 0u;
    std::size_t ecs_emitters = 0u;
    std::size_t ecs_particles = 0u;
    std::size_t ecs_boss_auras = 0u;
    std::size_t ecs_shockwave_rings = 0u;
    FrameProfilerSnapshot profiler{};
    ArenaBudgetSnapshot arena_telemetry{};
    SupervisoryHotReloadStatus hot_reload{};
    SupervisoryCustomShaderStatus custom_shader{};
    SimPresentationEventSummary recent_sim_events{};
    agy::BossScriptHooksTelemetry script_hooks{};
    double weather_blend_pct = 0.0;
    double tension_scalar = 1.0;
    RenderLayerMask render_layers{};
    ShaderUniformTuning shader_tuning{};
    ShaderUniformMorphSummary shader_morph{};
    AmbientLightRigPreset ambient_rig{};
    RenderPerspectiveCameraSpec hd2d_camera{};
    Hd2dCameraMorphSummary hd2d_camera_morph{};
    Hd2dCameraPresetId hd2d_camera_preset = Hd2dCameraPresetId::classic_flat;
    bool hd2d_camera_preset_custom = false;
    std::uint32_t hd2d_shadow_count = 0u;
    RenderSpriteRimSpec sprite_rim{};
    RenderDofBloomSpec dof_bloom{};
    RenderColorGradeSpec color_grade{};
    RenderAtmosphereSpec atmosphere{};
    RenderCameraTrackSpec camera_track{};
    Hd2dCameraTrackPlayer camera_track_player{};
};

SupervisoryTelemetrySnapshot make_supervisory_telemetry_snapshot(
    const MatchRuntimeState& state,
    const FrameScratchArena& frame_scratch,
    const MatchPersistentArena& match_persistent,
    const PresentationEcsWorld& ecs,
    const IRenderBackend* backend,
    const ClassicShaderPreset& active_shader,
    double fps,
    bool original_rules_locked,
    const FrameProfilerSnapshot* profiler = nullptr,
    const SupervisoryHotReloadStatus* hot_reload = nullptr,
    const SupervisoryCustomShaderStatus* custom_shader = nullptr,
    const SimPresentationEventSummary* sim_events = nullptr,
    const agy::BossScriptHooksTelemetry* script_hooks = nullptr);

enum class SupervisoryCommandKind : std::uint8_t {
    set_environment_lighting = 0,
    spawn_point_light = 1,
    clear_point_lights = 2,
    trigger_particle_burst = 3,
    set_shader_preset = 4,
    trigger_boss_moment = 5,
    reload_mod_pack = 6,
    spawn_spot_light = 7,
    clear_spot_lights = 8,
    trigger_weather = 9,
    set_custom_shader = 10,
    clear_custom_shader = 11,
    set_camera_override = 12,
    clear_camera_override = 13,
    reset_fx_scene = 14,
    trigger_particle_emitter = 15,
    set_pitch_zone = 16,
    clear_pitch_zones = 17,
    import_fx_scene = 18,
    set_render_layers = 19,
    reset_profiler_metrics = 20,
    set_shader_uniforms = 21,
    set_hd2d_camera = 22
};

struct SupervisorySceneImportPayload {
    std::array<agy::BossEventRule, agy::kMaxBossEventRules> rules{};
    std::size_t rule_count = 0u;
    LightingSchedule lighting_schedule{};
    ParticleEmitterProfileTable particle_emitters{};
    agy::PitchTriggerZoneTable pitch_zones{};
    agy::BossEventPackSceneSummary summary{};
};

struct SupervisoryParticleEmitterCommand {
    std::string emitter_id{};
    bool has_x = false;
    float x = 128.0f;
    bool has_y = false;
    float y = 120.0f;
    bool has_intensity = false;
    float intensity = 1.0f;
    std::uint8_t attached_player_id = kUnboundAttachedPlayerId;
};

struct SupervisoryCameraOverrideCommand {
    float zoom = 1.0f;
    float pan_x = 0.0f;
    float pan_y = 0.0f;
};

struct SupervisoryCustomShaderCommand {
    std::string source{};
    std::string path{};
    std::uint64_t source_hash = 0u;
};

struct SupervisorySpotLightCommand {
    EntityId entity_id = kDynamicFxEntityBase;
    float x = 0.0f;
    float y = 0.0f;
    SpotLight2D light{};
};

struct SupervisoryWeatherCommand {
    StadiumWeatherKind kind = StadiumWeatherKind::clear;
    float intensity = 1.0f;
};

struct SupervisoryModReloadCommand {
    std::shared_ptr<const ValidatedModPackSnapshot> snapshot{};
    std::uint64_t generation = 0u;
    bool affects_rules = false;
};

struct SupervisoryBossMomentCommand {
    agy::BossMomentArchetype archetype = agy::BossMomentArchetype::overdrive_aura;
    EntityId target_entity = kBallEntityId;
};

struct SupervisoryPointLightCommand {
    EntityId entity_id = kDynamicFxEntityBase;
    float x = 0.0f;
    float y = 0.0f;
    PointLight2D light{};
};

struct SupervisoryParticleBurstCommand {
    float origin_x = 128.0f;
    float origin_y = 120.0f;
    std::uint32_t count = 16u;
    ParticleEmitter2D spec{};
};

struct SupervisoryCommand {
    SupervisoryCommandKind kind = SupervisoryCommandKind::set_environment_lighting;
    EnvironmentLightingState lighting{};
    SupervisoryPointLightCommand point_light{};
    SupervisoryParticleBurstCommand particle_burst{};
    ClassicShaderPreset shader_preset{};
    SupervisoryBossMomentCommand boss_moment{};
    SupervisoryModReloadCommand mod_reload{};
    SupervisorySpotLightCommand spot_light{};
    SupervisoryWeatherCommand weather{};
    SupervisoryCustomShaderCommand custom_shader{};
    SupervisoryCameraOverrideCommand camera_override{};
    SupervisoryParticleEmitterCommand particle_emitter{};
    agy::PitchTriggerZone pitch_zone{};
    std::shared_ptr<const SupervisorySceneImportPayload> scene_import{};
    RenderLayerMask render_layers{};
    ShaderUniformTuning shader_tuning{};
    std::uint32_t shader_morph_frames = 0u;
    bool has_ambient_rig = false;
    AmbientLightRigPresetId ambient_rig_id = AmbientLightRigPresetId::daylight;
    std::uint32_t lighting_morph_frames = 0u;
    RenderPerspectiveCameraSpec hd2d_camera{};
    std::uint32_t hd2d_morph_frames = 0u;
    bool has_hd2d_preset = false;
    Hd2dCameraPresetId hd2d_preset = Hd2dCameraPresetId::classic_flat;
    bool has_hd2d_camera = true;
    bool has_sprite_rim = false;
    RenderSpriteRimSpec sprite_rim{};
    bool has_dof_bloom = false;
    RenderDofBloomSpec dof_bloom{};
    bool has_color_grade = false;
    RenderColorGradeSpec color_grade{};
    bool has_atmosphere = false;
    RenderAtmosphereSpec atmosphere{};
    bool has_look_bundle_name = false;
    std::array<char, 48> look_bundle_name{};
    bool has_camera_track = false;
    RenderCameraTrackSpec camera_track{};
    bool has_camera_track_seek = false;
    std::uint32_t camera_track_seek_frame = 0u;
};

// Applies validated BossEventPackSceneSummary overrides (weather, environment,
// render_layers, shader_uniforms, camera_director, lights) atomically to ECS.
void apply_boss_scene_summary_to_ecs(
    const agy::BossEventPackSceneSummary& summary,
    PresentationEcsWorld& ecs,
    bool allow_rebirth_fx);

// Applies a presentation command ONLY when original_rules_locked == false.
// Never mutates MatchRuntimeState or gameplay rules.
bool apply_supervisory_command(
    const SupervisoryCommand& cmd,
    PresentationEcsWorld& ecs,
    IRenderBackend* backend,
    ClassicShaderPreset& active_shader,
    bool original_rules_locked,
    agy::BossEventRuleDispatcher* boss_dispatcher = nullptr);

// Non-blocking 127.0.0.1 line-framed JSON-RPC 2.0 TCP supervisory bridge.
// Presentation-only telemetry & Rebirth live-editing channel; Classic Original
// gameplay rules lock out all visual mutation commands.
class SupervisoryBridge {
public:
    explicit SupervisoryBridge(std::uint16_t port = 0u, bool original_rules_locked = true);
    ~SupervisoryBridge();

    SupervisoryBridge(const SupervisoryBridge&) = delete;
    SupervisoryBridge& operator=(const SupervisoryBridge&) = delete;

    bool start();
    void stop() noexcept;
    bool is_running() const noexcept;
    std::uint16_t bound_port() const noexcept;

    void set_original_rules_locked(bool locked) noexcept;
    bool original_rules_locked() const noexcept;

    void set_hot_reload_watcher(HotReloadWatcher* watcher) noexcept;
    HotReloadWatcher* hot_reload_watcher() noexcept;
    const HotReloadWatcher* hot_reload_watcher() const noexcept;

    void set_sim_event_bus(const SimPresentationEventBus* bus) noexcept;
    const SimPresentationEventBus* sim_event_bus() const noexcept;

    void set_replay_fx_recorder(const MatchReplayFxRecorder* recorder) noexcept;
    const MatchReplayFxRecorder* replay_fx_recorder() const noexcept;

    void set_presentation_ecs(const PresentationEcsWorld* ecs) noexcept;
    const PresentationEcsWorld* presentation_ecs() const noexcept;

    void set_boss_event_dispatcher(const agy::BossEventRuleDispatcher* dispatcher) noexcept;
    const agy::BossEventRuleDispatcher* boss_event_dispatcher() const noexcept;

    void set_match_persistent_arena(const MatchPersistentArena* persistent) noexcept;
    const MatchPersistentArena* match_persistent_arena() const noexcept;

    void update_telemetry(const SupervisoryTelemetrySnapshot& snapshot);
    SupervisoryCustomShaderStatus custom_shader_status() const;
    void poll();

    std::vector<SupervisoryCommand> drain_commands();
    std::size_t connected_client_count() const noexcept;

    std::string process_json_rpc_line(std::string_view line);
    std::string serialize_telemetry_json(const SupervisoryTelemetrySnapshot& snapshot) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

static_assert(std::is_trivially_copyable<FrameProfilerSnapshot>::value && sizeof(FrameProfilerSnapshot) <= 2048u,
    "FrameProfilerSnapshot must remain trivially copyable and <= 2 KiB");
static_assert(sizeof(FrameProfiler) <= 2048u,
    "FrameProfiler stack footprint must remain <= 2 KiB");
static_assert(sizeof(SupervisoryTelemetrySnapshot) <= 8192u,
    "SupervisoryTelemetrySnapshot must remain <= 8 KiB");

} // namespace captain
