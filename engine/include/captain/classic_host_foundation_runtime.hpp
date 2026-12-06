#pragma once

#include "captain/boss_moment_bindings.hpp"
#include "captain/classic_agy_script_vm.hpp"
#include "captain/classic_agy_shader_presets.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/hot_reload_watcher.hpp"
#include "captain/match_runtime.hpp"
#include "captain/memory_arena.hpp"
#include "captain/presentation_ecs.hpp"
#include "captain/render_backend.hpp"
#include "captain/sim_presentation_events.hpp"
#include "captain/supervisory_bridge.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

enum class ClassicFoundationRendererMode : std::uint8_t {
    sw = 0,
    gl = 1,
    auto_select = 2
};

bool parse_classic_foundation_renderer_mode(
    std::string_view text,
    ClassicFoundationRendererMode& out_mode) noexcept;

std::string_view classic_foundation_renderer_mode_name(
    ClassicFoundationRendererMode mode) noexcept;

struct ClassicFoundationHostConfig {
    ClassicFoundationRendererMode renderer_mode = ClassicFoundationRendererMode::sw;
    std::optional<std::uint16_t> supervisory_port{};
    bool original_rules_locked = true;
    int canvas_width = classic_base_width_4_3;
    int canvas_height = classic_base_height;
    ClassicPixelFormat pixel_format = ClassicPixelFormat::rgba8888;
    std::size_t frame_scratch_bytes = kDefaultFrameScratchBytes;
    std::size_t match_persistent_bytes = kDefaultMatchPersistentBytes;
    std::uint64_t hot_reload_poll_interval_ms = 250u;
    bool auto_poll_hot_reload_on_end_frame = true;
};

// Parses `--supervisory-port <0..65535>` and `--renderer sw|gl|auto` while leaving
// unrelated host CLI flags untouched. Atomic on validation error.
bool parse_classic_foundation_cli_tokens(
    const std::vector<std::string>& args,
    ClassicFoundationHostConfig& inout_config,
    std::string& out_error);

bool parse_classic_foundation_cli_args(
    int argc,
    const char* const* argv,
    ClassicFoundationHostConfig& inout_config,
    std::string& out_error);

// Unified additive host adapter connecting Wave 1 Arenas, SoA Presentation ECS,
// Software/GL33 Render Backends, Supervisory JSON-RPC Bridge, and Rebirth
// Boss-Moment Script VM bindings without mutating Classic simulation state.
class ClassicHostFoundationRuntime {
public:
    ClassicHostFoundationRuntime();
    ~ClassicHostFoundationRuntime();

    ClassicHostFoundationRuntime(const ClassicHostFoundationRuntime&) = delete;
    ClassicHostFoundationRuntime& operator=(const ClassicHostFoundationRuntime&) = delete;

    bool initialize(const ClassicFoundationHostConfig& config);
    void shutdown() noexcept;

    void begin_frame() noexcept;
    void end_frame(double measured_fps = 60.0);

    bool cache_match_content(const MatchContent& content) noexcept;
    bool resolve_cached_stage_content(
        std::uint8_t stage,
        const MatchContent& template_content,
        MatchContent& out_content) const;

    // Strictly read-only consumer of MatchRuntimeState and MatchStepResult.
    void consume_match_step(
        const MatchRuntimeState& state,
        const MatchStepResult& step_result,
        const agy::ScriptHookRegistry* script_registry,
        bool allow_rebirth_fx,
        float dt_sec,
        bool is_boss_stage = false);

    // Polls localhost JSON-RPC supervisory bridge and applies allowed presentation
    // commands (locked out when original_rules_locked is true). Returns drained count.
    std::size_t poll_supervisory();

    // Applies active presentation FX/lighting/particles/shader onto target_surface.
    // Preserves target_surface byte-for-byte when in crisp Software mode with no active FX.
    bool render_fx_and_lighting(
        ClassicRgbaSurface& target_surface,
        const ClassicPresentViewport& viewport,
        const ClassicShaderPreset& preset);

    bool trigger_boss_moment_archetype(
        agy::BossMomentArchetype archetype,
        EntityId target_entity = kBallEntityId);
    bool trigger_weather_effect(
        StadiumWeatherKind kind,
        float intensity = 1.0f);
    bool set_shader_tuning(
        const ShaderUniformTuning& tuning,
        std::uint32_t morph_frames = 0u) noexcept {
        if (!initialized_ || config_.original_rules_locked) {
            return false;
        }
        ecs_.set_shader_tuning(tuning, true, morph_frames);
        return true;
    }
    ShaderUniformTuning shader_tuning() const noexcept {
        return config_.original_rules_locked ? ShaderUniformTuning{} : ecs_.shader_tuning();
    }
    ShaderUniformMorphSummary shader_morph_summary() const noexcept {
        return (!initialized_ || config_.original_rules_locked)
            ? ShaderUniformMorphSummary{}
            : ecs_.shader_morph_summary();
    }
    AmbientLightRigPreset ambient_light_rig() const noexcept {
        return (!initialized_ || config_.original_rules_locked)
            ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
            : ecs_.ambient_light_rig();
    }
    bool set_hd2d_camera(const RenderPerspectiveCameraSpec& spec) noexcept {
        if (!initialized_ || config_.original_rules_locked) {
            return false;
        }
        ecs_.set_hd2d_camera(spec, true);
        return true;
    }
    RenderPerspectiveCameraSpec hd2d_camera() const noexcept {
        return (!initialized_ || config_.original_rules_locked)
            ? RenderPerspectiveCameraSpec{}
            : ecs_.hd2d_camera();
    }
    bool trigger_audio_cutin_pulse(
        float intensity,
        SimTeamSide team_side = SimTeamSide::unknown,
        float player_x = 128.0f,
        float player_y = 120.0f) noexcept;
    std::optional<agy::BossMomentBannerText> active_boss_banner() const noexcept {
        return active_boss_banner_;
    }

    void set_original_rules_locked(bool locked) noexcept;
    bool original_rules_locked() const noexcept { return config_.original_rules_locked; }

    // Per-phase microsecond profiler hooks.
    void record_sim_us(std::uint64_t us) noexcept { profiler_.add_sim_us(us); }
    void record_ecs_us(std::uint64_t us) noexcept { profiler_.add_ecs_us(us); }
    void record_render_us(std::uint64_t us) noexcept { profiler_.add_render_us(us); }
    void record_audio_us(std::uint64_t us) noexcept { profiler_.add_audio_us(us); }
    void record_frame_phases_us(
        std::uint64_t sim_us,
        std::uint64_t ecs_us,
        std::uint64_t render_us,
        std::uint64_t audio_us,
        std::uint64_t frame_total_us_override = 0u) noexcept {
        profiler_.set_explicit_frame_phases_us(
            sim_us, ecs_us, render_us, audio_us, frame_total_us_override);
    }
    FrameProfilerSnapshot profiler_snapshot() const noexcept { return profiler_.snapshot(); }

    // Live mod-pack hot-reload watcher integration.
    bool attach_mod_pack(
        const std::filesystem::path& path_or_dir,
        std::string& out_error,
        std::uint64_t now_ms = 0u);
    HotReloadResult poll_hot_reload(std::uint64_t now_ms, bool force = false);
    HotReloadResult poll_hot_reload_steady(bool force = false);
    bool poll_hot_reload_if_due(
        std::uint64_t now_ms,
        bool force = false,
        HotReloadResult* out_result = nullptr);
    bool poll_hot_reload_steady_if_due(
        bool force = false,
        HotReloadResult* out_result = nullptr);
    void tick(std::uint64_t now_ms, bool force_hot_reload = false);
    HotReloadWatcher& hot_reload_watcher() noexcept { return hot_reload_watcher_; }
    const HotReloadWatcher& hot_reload_watcher() const noexcept { return hot_reload_watcher_; }
    std::shared_ptr<const ValidatedModPackSnapshot> active_mod_snapshot() const noexcept {
        return active_mod_snapshot_;
    }

    bool is_initialized() const noexcept { return initialized_; }
    bool is_supervisory_running() const noexcept;
    std::uint16_t supervisory_bound_port() const noexcept;

    RenderBackendKind active_backend_kind() const noexcept;
    RenderBackendCapabilities backend_capabilities() const;

    const MatchStageSliceCache* stage_cache() const noexcept;
    const FrameScratchArena& frame_scratch() const noexcept { return frame_scratch_; }
    FrameScratchArena& frame_scratch() noexcept { return frame_scratch_; }
    const MatchPersistentArena& persistent_arena() const noexcept { return persistent_arena_; }
    MatchPersistentArena& persistent_arena() noexcept { return persistent_arena_; }
    const PresentationEcsWorld& ecs() const noexcept { return ecs_; }
    PresentationEcsWorld& ecs() noexcept { return ecs_; }
    float camera_shake_x() const noexcept;
    float camera_shake_y() const noexcept;
    float camera_zoom_bias() const noexcept;
    float camera_pan_x() const noexcept;
    float camera_pan_y() const noexcept;
    bool has_camera_override() const noexcept;
    float tension_scalar() const noexcept { return config_.original_rules_locked ? 1.0f : ecs_.tension_scalar(); }
    const ClassicShaderPreset& active_shader() const noexcept { return active_shader_; }
    const SimPresentationEventBus& sim_event_bus() const noexcept { return sim_event_bus_; }
    const MatchReplayFxRecorder& replay_fx_recorder() const noexcept { return *replay_fx_recorder_; }
    const agy::BossEventRuleDispatcher& boss_event_dispatcher() const noexcept {
        return boss_event_dispatcher_;
    }
    agy::BossEventRuleDispatcher& boss_event_dispatcher() noexcept {
        return boss_event_dispatcher_;
    }
    const SupervisoryCustomShaderStatus& custom_shader_status() const noexcept { return custom_shader_status_; }
    SupervisoryBridge* supervisory_bridge() noexcept { return supervisory_.get(); }
    SupervisoryTelemetrySnapshot current_telemetry_snapshot() const;

private:
    ClassicFoundationHostConfig config_{};
    MatchPersistentArena persistent_arena_{kDefaultMatchPersistentBytes};
    FrameScratchArena frame_scratch_{kDefaultFrameScratchBytes};
    PresentationEcsWorld ecs_{};
    std::unique_ptr<IRenderBackend> backend_{};
    std::unique_ptr<SupervisoryBridge> supervisory_{};
    ClassicShaderPreset active_shader_{};
    std::optional<agy::BossMomentBannerText> active_boss_banner_{};
    FrameProfiler profiler_{};
    HotReloadWatcher hot_reload_watcher_{};
    SimPresentationEventBus sim_event_bus_{};
    std::unique_ptr<MatchReplayFxRecorder> replay_fx_recorder_{};
    agy::BossEventRuleDispatcher boss_event_dispatcher_{};
    SupervisoryCustomShaderStatus custom_shader_status_{};
    std::shared_ptr<const ValidatedModPackSnapshot> active_mod_snapshot_{};
    agy::ScriptHookRegistry hot_reloaded_boss_scripts_{};
    bool has_hot_reloaded_boss_scripts_ = false;

    void record_replay_fx_state(
        std::uint64_t step_sequence,
        float period_progress_pct,
        bool boss_moment_triggered,
        std::uint8_t boss_archetype_id,
        bool has_major_sim_event) noexcept;
    bool apply_mod_snapshot(
        const std::shared_ptr<const ValidatedModPackSnapshot>& snap,
        bool affects_rules);

    bool initialized_ = false;
    bool frame_active_ = false;
    bool last_rebirth_fx_allowed_ = false;
    double last_fps_ = 60.0;
    std::uint16_t last_phase_id_ = 0u;
    std::string last_phase_name_{"field"};
    std::uint16_t last_match_clock_ = 0u;
    std::uint8_t last_home_goals_ = 0u;
    std::uint8_t last_away_goals_ = 0u;
    std::uint64_t last_replay_step_sequence_ = 0u;
    float last_replay_progress_pct_ = 0.0f;
    std::uint32_t custom_glsl_revision_ = 0u;
    std::uint8_t current_period_bucket_ = 0u;
    HotReloadResult scratch_hot_reload_result_{};
};

} // namespace captain
