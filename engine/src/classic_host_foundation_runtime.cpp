#include "captain/classic_host_foundation_runtime.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace captain {
namespace {

std::uint8_t clamp_u8(float v) noexcept {
    if (v <= 0.0f) {
        return 0u;
    }
    if (v >= 255.0f) {
        return 255u;
    }
    return static_cast<std::uint8_t>(v + 0.5f);
}

bool parse_port_u16(std::string_view text, std::uint16_t& out_port) noexcept {
    if (text.empty()) {
        return false;
    }
    unsigned value = 0u;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto res = std::from_chars(begin, end, value);
    if (res.ec != std::errc{} || res.ptr != end || value > 65535u) {
        return false;
    }
    out_port = static_cast<std::uint16_t>(value);
    return true;
}

void assign_phase_display_name(FieldSessionPhase phase, std::string& out_name) {
    switch (phase) {
        case FieldSessionPhase::field: out_name.assign("field"); break;
        case FieldSessionPhase::player_control: out_name.assign("player_control"); break;
        case FieldSessionPhase::ball_recovery: out_name.assign("ball_recovery"); break;
        case FieldSessionPhase::added_time: out_name.assign("added_time"); break;
        case FieldSessionPhase::period_end: out_name.assign("period_end"); break;
        case FieldSessionPhase::boundary_restart: out_name.assign("boundary_restart"); break;
        case FieldSessionPhase::keeper_interaction: out_name.assign("keeper_interaction"); break;
        case FieldSessionPhase::goal_celebration_pending: out_name.assign("goal_celebration_pending"); break;
        case FieldSessionPhase::match_result_pending: out_name.assign("match_result_pending"); break;
        default: {
            char buf[32]{};
            const int n = std::snprintf(
                buf, sizeof(buf), "phase_%u", static_cast<unsigned>(phase));
            out_name.assign(buf, n > 0 ? static_cast<std::size_t>(n) : 0u);
            break;
        }
    }
}

bool schema_matches_boss_moment(const std::vector<agy::ScriptVariable>& vars) {
    const auto expected = agy::boss_moment_script_schema();
    if (vars.size() != expected.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < expected.size(); ++i) {
        if (vars[i].name != expected[i].name ||
            vars[i].type != expected[i].type ||
            vars[i].minimum != expected[i].minimum ||
            vars[i].maximum != expected[i].maximum ||
            vars[i].initial != expected[i].initial ||
            vars[i].writable != expected[i].writable) {
            return false;
        }
    }
    return true;
}

bool is_identity_environment_lighting(const EnvironmentLightingState& env) noexcept {
    return std::abs(env.ambient_r - 1.0f) <= 0.001f &&
           std::abs(env.ambient_g - 1.0f) <= 0.001f &&
           std::abs(env.ambient_b - 1.0f) <= 0.001f &&
           std::abs(env.ambient_intensity - 1.0f) <= 0.001f &&
           env.flash_alpha <= 0.001f &&
           env.vignette_boost <= 0.001f &&
           env.desaturate <= 0.001f &&
           env.chromatic_pulse <= 0.001f &&
           env.contrast_boost <= 0.001f;
}

bool preset_needs_postprocess(const ClassicShaderPreset& preset) noexcept {
    return preset.scanline_strength > 0.0f ||
           preset.mask_strength > 0.0f ||
           preset.curvature > 0.0f ||
           preset.bloom_strength > 0.0f ||
           std::abs(preset.gamma - 2.2f) > 0.001f ||
           std::abs(preset.saturation - 1.0f) > 0.001f ||
           std::abs(preset.warmth) > 0.001f ||
           preset.vignette_strength > 0.0f;
}

void composite_fx_onto_surface(
    ClassicRgbaSurface& surface,
    const ClassicPresentViewport& viewport,
    const RenderCommandList& cmds,
    const ClassicShaderPreset& preset) {
    EnvironmentLightingState env{};
    std::vector<RenderPointLightPayload> lights;
    std::vector<RenderSpotLightPayload> spot_lights;
    std::vector<RenderParticlePayload> particles;
    std::vector<RenderBossAuraPayload> auras;
    std::vector<RenderShockwaveRingPayload> rings;

    cmds.for_each([&](const RenderCommand& cmd) {
        switch (cmd.type) {
            case RenderCommandType::set_environment_lighting:
                env = cmd.lighting;
                break;
            case RenderCommandType::add_point_light:
                if (lights.size() < kMaxGpuPointLights) {
                    lights.push_back(cmd.point_light);
                }
                break;
            case RenderCommandType::add_spot_light:
                if (spot_lights.size() < kMaxGpuSpotLights) {
                    spot_lights.push_back(cmd.spot_light);
                }
                break;
            case RenderCommandType::draw_particle:
                particles.push_back(cmd.particle);
                break;
            case RenderCommandType::draw_boss_aura:
                auras.push_back(cmd.boss_aura);
                break;
            case RenderCommandType::draw_shockwave_ring:
                rings.push_back(cmd.shockwave_ring);
                break;
            default:
                break;
        }
    });

    const int vx = viewport.content_width > 0 ? std::max(0, viewport.content_x) : 0;
    const int vy = viewport.content_height > 0 ? std::max(0, viewport.content_y) : 0;
    const int vw = viewport.content_width > 0
        ? std::min(surface.width - vx, viewport.content_width)
        : surface.width;
    const int vh = viewport.content_height > 0
        ? std::min(surface.height - vy, viewport.content_height)
        : surface.height;
    if (vw <= 0 || vh <= 0) {
        return;
    }

    const float scale_x = viewport.logical_width > 0
        ? (static_cast<float>(vw) / static_cast<float>(viewport.logical_width))
        : 1.0f;
    const float scale_y = viewport.logical_height > 0
        ? (static_cast<float>(vh) / static_cast<float>(viewport.logical_height))
        : 1.0f;

    // 1. Boss moment aura concentric highlight rings.
    for (const RenderBossAuraPayload& aura : auras) {
        const int cx = vx + static_cast<int>(std::round(aura.x * scale_x));
        const int cy = vy + static_cast<int>(std::round(aura.y * scale_y));
        const float pulse = 0.85f + 0.15f * std::sin(aura.phase_sec * aura.pulse_hz * 6.2831853f);
        const int rad = std::max(4, static_cast<int>(std::round(aura.radius * pulse * scale_x)));
        ClassicRgbaColor ring = aura.primary;
        ring.a = clamp_u8(160.0f * std::min(1.0f, aura.intensity));
        surface.stroke_rect(cx - rad, cy - rad, rad * 2, rad * 2, ring, 1);
    }

    // 2. 2D ambient tint, radial point lights, directional spot lights, desaturate, vignette, and flash.
    if (!is_identity_environment_lighting(env) || !lights.empty() || !spot_lights.empty()) {
        const float inv_w = 1.0f / static_cast<float>(vw);
        const float inv_h = 1.0f / static_cast<float>(vh);
        const float amb_r = env.ambient_r * env.ambient_intensity;
        const float amb_g = env.ambient_g * env.ambient_intensity;
        const float amb_b = env.ambient_b * env.ambient_intensity;

        for (int y = vy; y < vy + vh; ++y) {
            const float ny = (static_cast<float>(y - vy) + 0.5f) * inv_h - 0.5f;
            for (int x = vx; x < vx + vw; ++x) {
                const ClassicRgbaColor px = surface.get_pixel(x, y);
                float lr = amb_r;
                float lg = amb_g;
                float lb = amb_b;

                for (const RenderPointLightPayload& pl : lights) {
                    const float lx = static_cast<float>(vx) + pl.x * scale_x;
                    const float ly = static_cast<float>(vy) + pl.y * scale_y;
                    const float lrad = pl.radius * scale_x;
                    if (lrad <= 0.5f || pl.intensity <= 0.0f) {
                        continue;
                    }
                    const float dx = static_cast<float>(x) - lx;
                    const float dy = static_cast<float>(y) - ly;
                    const float dist2 = dx * dx + dy * dy;
                    if (dist2 < lrad * lrad) {
                        const float falloff = 1.0f - std::sqrt(dist2) / lrad;
                        const float atten = falloff * falloff * pl.intensity;
                        lr += pl.r * atten;
                        lg += pl.g * atten;
                        lb += pl.b * atten;
                    }
                }

                for (const RenderSpotLightPayload& sl : spot_lights) {
                    const float sx = static_cast<float>(vx) + sl.x * scale_x;
                    const float sy = static_cast<float>(vy) + sl.y * scale_y;
                    const float srange = sl.range * scale_x;
                    if (srange <= 0.5f || sl.intensity <= 0.0f) {
                        continue;
                    }
                    const float dx = static_cast<float>(x) - sx;
                    const float dy = static_cast<float>(y) - sy;
                    const float dist2 = dx * dx + dy * dy;
                    if (dist2 < srange * srange) {
                        const float dist = std::sqrt(dist2);
                        const float radial = 1.0f - dist / srange;
                        const float radial_atten = radial * radial;
                        float cone_atten = 1.0f;
                        if (dist > 0.001f) {
                            const float cos_theta = (dx * sl.dir_x + dy * sl.dir_y) / dist;
                            const float denom = std::max(sl.cos_inner - sl.cos_outer, 0.0001f);
                            const float t = std::max(0.0f, std::min(1.0f, (cos_theta - sl.cos_outer) / denom));
                            cone_atten = t * t * (3.0f - 2.0f * t);
                        }
                        const float atten = radial_atten * cone_atten * sl.intensity;
                        lr += sl.r * atten;
                        lg += sl.g * atten;
                        lb += sl.b * atten;
                    }
                }

                float r = static_cast<float>(px.r) * lr;
                float g = static_cast<float>(px.g) * lg;
                float b = static_cast<float>(px.b) * lb;

                if (env.desaturate > 0.001f) {
                    const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                    const float d = std::min(1.0f, env.desaturate);
                    r = r + (luma - r) * d;
                    g = g + (luma - g) * d;
                    b = b + (luma - b) * d;
                }

                if (env.vignette_boost > 0.001f) {
                    const float nx = (static_cast<float>(x - vx) + 0.5f) * inv_w - 0.5f;
                    const float vig = std::max(0.0f, 1.0f - env.vignette_boost * 1.4f * (nx * nx + ny * ny));
                    r *= vig;
                    g *= vig;
                    b *= vig;
                }

                if (env.flash_alpha > 0.001f) {
                    const float fa = std::min(1.0f, env.flash_alpha);
                    r = r * (1.0f - fa) + env.flash_r * 255.0f * fa;
                    g = g * (1.0f - fa) + env.flash_g * 255.0f * fa;
                    b = b * (1.0f - fa) + env.flash_b * 255.0f * fa;
                }

                surface.set_pixel(x, y, ClassicRgbaColor{clamp_u8(r), clamp_u8(g), clamp_u8(b), px.a});
            }
        }
    }

    // 3. Additive / alpha particles.
    for (const RenderParticlePayload& pt : particles) {
        const int rad = std::max(1, static_cast<int>(std::round(pt.size_px * 0.5f * scale_x)));
        const int cx = vx + static_cast<int>(std::round(pt.x * scale_x));
        const int cy = vy + static_cast<int>(std::round(pt.y * scale_y));
        const float af = static_cast<float>(pt.color.a) / 255.0f;
        for (int dy = -rad; dy <= rad; ++dy) {
            const int py = cy + dy;
            if (py < vy || py >= vy + vh) {
                continue;
            }
            for (int dx = -rad; dx <= rad; ++dx) {
                const int px_coord = cx + dx;
                if (px_coord < vx || px_coord >= vx + vw) {
                    continue;
                }
                if (pt.additive) {
                    const ClassicRgbaColor dst = surface.get_pixel(px_coord, py);
                    surface.set_pixel(px_coord, py, ClassicRgbaColor{
                        clamp_u8(static_cast<float>(dst.r) + static_cast<float>(pt.color.r) * af),
                        clamp_u8(static_cast<float>(dst.g) + static_cast<float>(pt.color.g) * af),
                        clamp_u8(static_cast<float>(dst.b) + static_cast<float>(pt.color.b) * af),
                        dst.a
                    });
                } else {
                    surface.blend_pixel(px_coord, py, pt.color);
                }
            }
        }
    }

    // 3b. Expanding kick/shot/goal shockwave rings.
    for (const RenderShockwaveRingPayload& ring : rings) {
        if (ring.color.a == 0u || ring.radius <= 0.5f) {
            continue;
        }
        const float rcx = static_cast<float>(vx) + ring.x * scale_x;
        const float rcy = static_cast<float>(vy) + ring.y * scale_y;
        const float scaled_rad = ring.radius * scale_x;
        const float half_thick = std::max(0.75f, ring.thickness_px * 0.5f * scale_x);
        const float outer_r = scaled_rad + half_thick;
        const float inner_r = std::max(0.0f, scaled_rad - half_thick);
        const int min_x = std::max(vx, static_cast<int>(std::floor(rcx - outer_r - 1.0f)));
        const int max_x = std::min(vx + vw - 1, static_cast<int>(std::ceil(rcx + outer_r + 1.0f)));
        const int min_y = std::max(vy, static_cast<int>(std::floor(rcy - outer_r - 1.0f)));
        const int max_y = std::min(vy + vh - 1, static_cast<int>(std::ceil(rcy + outer_r + 1.0f)));
        for (int py = min_y; py <= max_y; ++py) {
            const float dy = static_cast<float>(py) - rcy;
            for (int px_coord = min_x; px_coord <= max_x; ++px_coord) {
                const float dx = static_cast<float>(px_coord) - rcx;
                const float dist = std::sqrt(dx * dx + dy * dy);
                if (dist < inner_r || dist > outer_r) {
                    continue;
                }
                const float edge_dist = std::abs(dist - scaled_rad);
                const float falloff = std::max(0.0f, 1.0f - edge_dist / (half_thick + 0.5f));
                const float af = (static_cast<float>(ring.color.a) / 255.0f) * falloff;
                if (ring.additive) {
                    const ClassicRgbaColor dst = surface.get_pixel(px_coord, py);
                    surface.set_pixel(px_coord, py, ClassicRgbaColor{
                        clamp_u8(static_cast<float>(dst.r) + static_cast<float>(ring.color.r) * af),
                        clamp_u8(static_cast<float>(dst.g) + static_cast<float>(ring.color.g) * af),
                        clamp_u8(static_cast<float>(dst.b) + static_cast<float>(ring.color.b) * af),
                        dst.a
                    });
                } else {
                    ClassicRgbaColor src = ring.color;
                    src.a = clamp_u8(af * 255.0f);
                    surface.blend_pixel(px_coord, py, src);
                }
            }
        }
    }

    // 4. Optional software shader post-process pass.
    if (preset_needs_postprocess(preset)) {
        const std::vector<std::uint8_t> src_rgba = surface.to_rgba_bytes(false);
        const std::vector<std::uint8_t> dst_rgba = apply_software_postprocess_rgba(
            src_rgba, surface.width, surface.height, surface.width, surface.height, preset);
        const std::size_t pixel_count =
            static_cast<std::size_t>(surface.width) * static_cast<std::size_t>(surface.height);
        if (surface.format == ClassicPixelFormat::rgba8888) {
            std::memcpy(surface.data(), dst_rgba.data(), pixel_count * 4u);
        } else {
            for (std::size_t i = 0u; i < pixel_count; ++i) {
                std::uint8_t* p = surface.data() + i * 4u;
                p[0] = dst_rgba[i * 4u + 2u];
                p[1] = dst_rgba[i * 4u + 1u];
                p[2] = dst_rgba[i * 4u + 0u];
                p[3] = dst_rgba[i * 4u + 3u];
            }
        }
    }
}

} // namespace

bool parse_classic_foundation_renderer_mode(
    std::string_view text,
    ClassicFoundationRendererMode& out_mode) noexcept {
    if (text == "sw" || text == "software") {
        out_mode = ClassicFoundationRendererMode::sw;
        return true;
    }
    if (text == "gl" || text == "opengl" || text == "opengl33") {
        out_mode = ClassicFoundationRendererMode::gl;
        return true;
    }
    if (text == "auto") {
        out_mode = ClassicFoundationRendererMode::auto_select;
        return true;
    }
    return false;
}

std::string_view classic_foundation_renderer_mode_name(
    ClassicFoundationRendererMode mode) noexcept {
    switch (mode) {
        case ClassicFoundationRendererMode::sw: return "sw";
        case ClassicFoundationRendererMode::gl: return "gl";
        case ClassicFoundationRendererMode::auto_select: return "auto";
    }
    return "sw";
}

bool parse_classic_foundation_cli_tokens(
    const std::vector<std::string>& args,
    ClassicFoundationHostConfig& inout_config,
    std::string& out_error) {
    ClassicFoundationHostConfig candidate = inout_config;
    for (std::size_t i = 0u; i < args.size(); ++i) {
        const std::string_view tok = args[i];
        if (tok == "--supervisory-port") {
            if (i + 1u >= args.size()) {
                out_error = "Missing value after --supervisory-port";
                return false;
            }
            std::uint16_t port = 0u;
            if (!parse_port_u16(args[++i], port)) {
                out_error = "Invalid --supervisory-port value (expected 0..65535)";
                return false;
            }
            candidate.supervisory_port = port;
        } else if (tok.rfind("--supervisory-port=", 0u) == 0u) {
            std::uint16_t port = 0u;
            if (!parse_port_u16(tok.substr(19u), port)) {
                out_error = "Invalid --supervisory-port value (expected 0..65535)";
                return false;
            }
            candidate.supervisory_port = port;
        } else if (tok == "--renderer") {
            if (i + 1u >= args.size()) {
                out_error = "Missing value after --renderer";
                return false;
            }
            ClassicFoundationRendererMode mode = ClassicFoundationRendererMode::sw;
            if (!parse_classic_foundation_renderer_mode(args[++i], mode)) {
                out_error = "Invalid --renderer value (expected sw|gl|auto)";
                return false;
            }
            candidate.renderer_mode = mode;
        } else if (tok.rfind("--renderer=", 0u) == 0u) {
            ClassicFoundationRendererMode mode = ClassicFoundationRendererMode::sw;
            if (!parse_classic_foundation_renderer_mode(tok.substr(11u), mode)) {
                out_error = "Invalid --renderer value (expected sw|gl|auto)";
                return false;
            }
            candidate.renderer_mode = mode;
        }
    }
    inout_config = candidate;
    out_error.clear();
    return true;
}

bool parse_classic_foundation_cli_args(
    int argc,
    const char* const* argv,
    ClassicFoundationHostConfig& inout_config,
    std::string& out_error) {
    std::vector<std::string> tokens;
    if (argc > 1 && argv != nullptr) {
        tokens.reserve(static_cast<std::size_t>(argc - 1));
        for (int i = 1; i < argc; ++i) {
            tokens.emplace_back(argv[i] != nullptr ? argv[i] : "");
        }
    }
    return parse_classic_foundation_cli_tokens(tokens, inout_config, out_error);
}

ClassicHostFoundationRuntime::ClassicHostFoundationRuntime()
    : replay_fx_recorder_(std::make_unique<MatchReplayFxRecorder>()) {}

ClassicHostFoundationRuntime::~ClassicHostFoundationRuntime() {
    shutdown();
}

bool ClassicHostFoundationRuntime::initialize(const ClassicFoundationHostConfig& config) {
    shutdown();
    if (config.canvas_width <= 0 || config.canvas_height <= 0 ||
        config.frame_scratch_bytes == 0u || config.match_persistent_bytes == 0u) {
        return false;
    }

    config_ = config;
    persistent_arena_ = MatchPersistentArena(config.match_persistent_bytes);
    frame_scratch_ = FrameScratchArena(config.frame_scratch_bytes);
    ecs_.reset();
    active_shader_ = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);

    const RenderBackendKind preferred =
        (config.renderer_mode == ClassicFoundationRendererMode::gl ||
         config.renderer_mode == ClassicFoundationRendererMode::auto_select)
            ? RenderBackendKind::opengl_33_core
            : RenderBackendKind::software_reference;

    backend_ = create_render_backend(preferred);
    if (!backend_ || !backend_->initialize(config.canvas_width, config.canvas_height, config.pixel_format)) {
        shutdown();
        return false;
    }

    if (config.supervisory_port.has_value()) {
        supervisory_ = std::make_unique<SupervisoryBridge>(
            *config.supervisory_port, config.original_rules_locked);
        supervisory_->set_hot_reload_watcher(&hot_reload_watcher_);
        supervisory_->set_sim_event_bus(&sim_event_bus_);
        supervisory_->set_replay_fx_recorder(replay_fx_recorder_.get());
        supervisory_->set_presentation_ecs(&ecs_);
        supervisory_->set_boss_event_dispatcher(&boss_event_dispatcher_);
        supervisory_->set_match_persistent_arena(&persistent_arena_);
        if (!supervisory_->start()) {
            shutdown();
            return false;
        }
    }

    profiler_.reset();
    hot_reload_watcher_.detach();
    sim_event_bus_.reset();
    if (!replay_fx_recorder_) {
        replay_fx_recorder_ = std::make_unique<MatchReplayFxRecorder>();
    } else {
        replay_fx_recorder_->reset();
    }
    last_replay_step_sequence_ = 0u;
    last_replay_progress_pct_ = 0.0f;
    custom_glsl_revision_ = 0u;
    current_period_bucket_ = 0u;
    boss_event_dispatcher_.load_default_rebirth_rules();
    custom_shader_status_ = SupervisoryCustomShaderStatus{};
    active_mod_snapshot_.reset();
    hot_reloaded_boss_scripts_ = agy::ScriptHookRegistry{};
    has_hot_reloaded_boss_scripts_ = false;

    initialized_ = true;
    frame_active_ = false;
    last_rebirth_fx_allowed_ = !config.original_rules_locked;
    last_phase_name_.reserve(64u);
    last_phase_id_ = static_cast<std::uint16_t>(FieldSessionPhase::field);
    last_phase_name_.assign("field");
    active_boss_banner_.reset();
    return true;
}

void ClassicHostFoundationRuntime::shutdown() noexcept {
    if (supervisory_) {
        supervisory_->set_hot_reload_watcher(nullptr);
        supervisory_->set_sim_event_bus(nullptr);
        supervisory_->set_replay_fx_recorder(nullptr);
        supervisory_->set_presentation_ecs(nullptr);
        supervisory_->set_boss_event_dispatcher(nullptr);
        supervisory_->set_match_persistent_arena(nullptr);
        supervisory_->stop();
        supervisory_.reset();
    }
    hot_reload_watcher_.detach();
    sim_event_bus_.reset();
    if (replay_fx_recorder_) {
        replay_fx_recorder_->reset();
    }
    last_replay_step_sequence_ = 0u;
    last_replay_progress_pct_ = 0.0f;
    custom_glsl_revision_ = 0u;
    current_period_bucket_ = 0u;
    boss_event_dispatcher_.clear_rules();
    custom_shader_status_ = SupervisoryCustomShaderStatus{};
    active_mod_snapshot_.reset();
    hot_reloaded_boss_scripts_ = agy::ScriptHookRegistry{};
    has_hot_reloaded_boss_scripts_ = false;
    profiler_.reset();
    backend_.reset();
    ecs_.reset();
    persistent_arena_.reset_match();
    frame_scratch_.reset();
    active_boss_banner_.reset();
    initialized_ = false;
    frame_active_ = false;
}

void ClassicHostFoundationRuntime::begin_frame() noexcept {
    if (!initialized_) {
        return;
    }
    profiler_.begin_frame();
    frame_scratch_.begin_frame();
    frame_active_ = true;
}

void ClassicHostFoundationRuntime::end_frame(double measured_fps) {
    if (!initialized_) {
        return;
    }
    if (hot_reload_watcher_.is_attached() &&
        config_.auto_poll_hot_reload_on_end_frame &&
        config_.hot_reload_poll_interval_ms > 0u) {
        (void)poll_hot_reload_steady_if_due(false, nullptr);
    }
    if (frame_active_) {
        frame_scratch_.end_frame();
        frame_active_ = false;
    }
    profiler_.end_frame();
    last_fps_ = measured_fps;
    if (supervisory_) {
        supervisory_->update_telemetry(current_telemetry_snapshot());
    }
}

bool ClassicHostFoundationRuntime::cache_match_content(const MatchContent& content) noexcept {
    if (!initialized_) {
        return false;
    }
    return persistent_arena_.build_stage_slice_cache(content) != nullptr;
}

bool ClassicHostFoundationRuntime::resolve_cached_stage_content(
    std::uint8_t stage,
    const MatchContent& template_content,
    MatchContent& out_content) const {
    if (!initialized_) {
        return false;
    }
    return persistent_arena_.populate_stage_match_content(stage, template_content, out_content);
}

void ClassicHostFoundationRuntime::consume_match_step(
    const MatchRuntimeState& state,
    const MatchStepResult& step_result,
    const agy::ScriptHookRegistry* script_registry,
    bool allow_rebirth_fx,
    float dt_sec,
    bool is_boss_stage) {
    if (!initialized_) {
        return;
    }
    const auto ecs_start = std::chrono::steady_clock::now();
    last_rebirth_fx_allowed_ = allow_rebirth_fx && !config_.original_rules_locked;
    const std::uint16_t phase_id = static_cast<std::uint16_t>(state.session.phase);
    if (phase_id != last_phase_id_ || last_phase_name_.empty()) {
        last_phase_id_ = phase_id;
        assign_phase_display_name(state.session.phase, last_phase_name_);
    }
    last_match_clock_ = state.session.current.clock.remaining;
    if (state.session.score.has_value()) {
        last_home_goals_ = state.session.score->left_goals;
        last_away_goals_ = state.session.score->right_goals;
    } else {
        last_home_goals_ = 0u;
        last_away_goals_ = 0u;
    }

    ecs_.sync_from_simulation(state, step_result.events, dt_sec, last_rebirth_fx_allowed_);
    const std::size_t emitted_sim_events =
        sim_event_bus_.observe_step(state, step_result, last_rebirth_fx_allowed_);
    if (last_rebirth_fx_allowed_ && emitted_sim_events > 0u) {
        ecs_.apply_sim_presentation_events(
            sim_event_bus_.last_step_events_data(),
            emitted_sim_events,
            true);
    }
    if (step_result.period_resolution.has_value()) {
        if (step_result.period_resolution->action == ClassicPeriodActionKind::start_penalty_shootout) {
            current_period_bucket_ = 4u;
        } else if (step_result.period_resolution->next_period.has_value()) {
            current_period_bucket_ =
                static_cast<std::uint8_t>(*step_result.period_resolution->next_period);
        }
    }
    const std::uint8_t period_bucket = current_period_bucket_;
    const EntityId default_target_entity =
        (state.session.current.field.ball_owner >= 1u &&
         state.session.current.field.ball_owner <= 21u)
            ? (kFieldPlayerEntityBase + static_cast<EntityId>(state.session.current.field.ball_owner))
            : kBallEntityId;
    const std::int32_t match_clock_remaining =
        static_cast<std::int32_t>(state.session.current.clock.remaining);
    const std::int32_t score_diff =
        static_cast<std::int32_t>(last_home_goals_) - static_cast<std::int32_t>(last_away_goals_);
    const std::uint8_t zone_ball_x =
        (state.pass_trajectory.has_value() && state.pass_stage >= MatchPassStage::flight_ready)
            ? static_cast<std::uint8_t>(std::clamp(state.pass_trajectory->x / 256, 0, 255))
            : state.session.current.field.ball_x;
    const std::uint8_t zone_ball_y =
        (state.pass_trajectory.has_value() && state.pass_stage >= MatchPassStage::flight_ready)
            ? static_cast<std::uint8_t>(std::clamp(state.pass_trajectory->y / 256, 0, 255))
            : state.session.current.field.ball_y;
    agy::BossMomentBannerText triggered_banner{};
    const std::size_t fired_rules = boss_event_dispatcher_.evaluate_events(
        sim_event_bus_.last_step_events_data(),
        emitted_sim_events,
        period_bucket,
        ecs_,
        default_target_entity,
        last_rebirth_fx_allowed_,
        &triggered_banner,
        match_clock_remaining,
        score_diff,
        {},
        true,
        zone_ball_x,
        zone_ball_y,
        state.session.current.field.ball_owner);
    if (fired_rules > 0u && last_rebirth_fx_allowed_) {
        active_boss_banner_ = triggered_banner;
        ecs_.add_dispatched_events(static_cast<std::uint64_t>(fired_rules));
    }

    agy::BossMomentBannerText zone_banner{};
    const std::size_t fired_zones = boss_event_dispatcher_.evaluate_pitch_zones(
        zone_ball_x,
        zone_ball_y,
        state.session.current.field.ball_owner,
        ecs_,
        default_target_entity,
        last_rebirth_fx_allowed_,
        &zone_banner);
    if (fired_zones > 0u && last_rebirth_fx_allowed_) {
        active_boss_banner_ = zone_banner;
        ecs_.add_dispatched_events(static_cast<std::uint64_t>(fired_zones));
    }

    const agy::ScriptHookRegistry* effective_registry = script_registry;
    if (effective_registry == nullptr && has_hot_reloaded_boss_scripts_) {
        effective_registry = &hot_reloaded_boss_scripts_;
    }

    if (last_rebirth_fx_allowed_ &&
        effective_registry != nullptr &&
        (emitted_sim_events > 0u ||
         !step_result.events.empty() ||
         state.session.phase != FieldSessionPhase::field) &&
        schema_matches_boss_moment(effective_registry->variables())) {
        agy::ScriptContext ctx;
        agy::ScriptError err;
        if (agy::make_boss_moment_script_context(ctx, err)) {
            agy::populate_boss_moment_inputs(ctx, state, step_result.events, is_boss_stage);
            const agy::ScriptRunResult res = effective_registry->run(agy::ScriptHook::on_shot_compare, ctx);
            if (res.ok) {
                const auto outputs = agy::read_boss_moment_outputs(ctx);
                const EntityId target_entity =
                    (state.session.current.field.ball_owner >= 1u &&
                     state.session.current.field.ball_owner <= 21u)
                        ? (kFieldPlayerEntityBase +
                           static_cast<EntityId>(state.session.current.field.ball_owner))
                        : kBallEntityId;
                agy::apply_boss_moment_outputs(outputs, ecs_, target_entity, true);
            }
        }
    }
    const auto ecs_elapsed = std::chrono::steady_clock::now() - ecs_start;
    const auto ecs_us = std::chrono::duration_cast<std::chrono::microseconds>(ecs_elapsed).count();
    if (ecs_us > 0) {
        profiler_.add_ecs_us(static_cast<std::uint64_t>(ecs_us));
    }

    const float rem = static_cast<float>(state.session.current.clock.remaining);
    const float denom = rem > 180.0f ? 210.0f : 180.0f;
    const float pct = std::clamp(((denom - rem) / denom) * 100.0f, 0.0f, 100.0f);
    last_replay_step_sequence_ = state.last_sequence;
    last_replay_progress_pct_ = pct;

    bool has_major = false;
    for (std::size_t ei = 0u; ei < emitted_sim_events; ++ei) {
        if (is_major_sim_presentation_event(sim_event_bus_.last_step_event_at(ei).kind)) {
            has_major = true;
            break;
        }
    }
    const bool boss_fired = (fired_rules > 0u || fired_zones > 0u) && last_rebirth_fx_allowed_;
    const std::uint8_t boss_arch =
        boss_fired
            ? static_cast<std::uint8_t>(boss_event_dispatcher_.telemetry().last_triggered_archetype)
            : kReplayFxBossArchetypeNone;
    record_replay_fx_state(
        state.last_sequence,
        pct,
        boss_fired,
        boss_arch,
        has_major);
}

std::size_t ClassicHostFoundationRuntime::poll_supervisory() {
    if (!initialized_ || !supervisory_) {
        return 0u;
    }
    auto sync_bridge_custom_shader_failure = [&]() -> bool {
        const SupervisoryCustomShaderStatus bridge_shader = supervisory_->custom_shader_status();
        if (bridge_shader.rollback_count > custom_shader_status_.rollback_count) {
            custom_shader_status_.rollback_count = bridge_shader.rollback_count;
            custom_shader_status_.validation_ok = bridge_shader.validation_ok;
            custom_shader_status_.last_error = bridge_shader.last_error;
            return true;
        }
        return false;
    };

    (void)sync_bridge_custom_shader_failure();
    supervisory_->set_original_rules_locked(config_.original_rules_locked);
    supervisory_->update_telemetry(current_telemetry_snapshot());
    supervisory_->poll();
    const bool bridge_rollback_increased = sync_bridge_custom_shader_failure();
    const std::vector<SupervisoryCommand> cmds = supervisory_->drain_commands();
    bool telemetry_dirty = bridge_rollback_increased;
    for (const SupervisoryCommand& cmd : cmds) {
        telemetry_dirty = true;
        if (cmd.kind == SupervisoryCommandKind::reload_mod_pack) {
            (void)apply_mod_snapshot(cmd.mod_reload.snapshot, cmd.mod_reload.affects_rules);
        } else if (cmd.kind == SupervisoryCommandKind::set_custom_shader) {
            if (config_.original_rules_locked) {
                ++custom_shader_status_.rollback_count;
                custom_shader_status_.validation_ok = false;
                custom_shader_status_.last_error = "Custom shaders locked out in Classic Original mode";
            } else {
                std::string shader_err;
                if (!validate_sandboxed_glsl_330_fragment_shader(cmd.custom_shader.source, shader_err)) {
                    ++custom_shader_status_.rollback_count;
                    custom_shader_status_.validation_ok = false;
                    custom_shader_status_.last_error = shader_err;
                } else if (backend_) {
                    if (backend_->set_custom_fragment_shader(cmd.custom_shader.source, shader_err)) {
                        custom_shader_status_.active = true;
                        custom_shader_status_.path = cmd.custom_shader.path;
                        custom_shader_status_.source_hash = cmd.custom_shader.source_hash;
                        custom_shader_status_.validation_ok = true;
                        custom_shader_status_.last_error.clear();
                        ++custom_glsl_revision_;
                        record_replay_fx_state(
                            last_replay_step_sequence_,
                            last_replay_progress_pct_,
                            false,
                            kReplayFxBossArchetypeNone,
                            false);
                    } else {
                        ++custom_shader_status_.rollback_count;
                        custom_shader_status_.validation_ok = false;
                        custom_shader_status_.last_error = shader_err.empty()
                            ? "Custom fragment shader rejected by render backend"
                            : shader_err;
                    }
                }
            }
        } else if (cmd.kind == SupervisoryCommandKind::clear_custom_shader) {
            if (!config_.original_rules_locked) {
                if (backend_) {
                    backend_->clear_custom_fragment_shader();
                    (void)backend_->set_shader_preset(active_shader_);
                }
                custom_shader_status_.active = false;
                custom_shader_status_.path.clear();
                custom_shader_status_.source_hash = 0u;
                custom_shader_status_.validation_ok = true;
                custom_shader_status_.last_error.clear();
                ++custom_glsl_revision_;
                record_replay_fx_state(
                    last_replay_step_sequence_,
                    last_replay_progress_pct_,
                    false,
                    kReplayFxBossArchetypeNone,
                    false);
            }
        } else if (apply_supervisory_command(
                       cmd,
                       ecs_,
                       backend_.get(),
                       active_shader_,
                       config_.original_rules_locked,
                       &boss_event_dispatcher_)) {
            if (cmd.kind == SupervisoryCommandKind::trigger_boss_moment) {
                active_boss_banner_ = agy::builtin_boss_moment_archetype(cmd.boss_moment.archetype).banner;
                record_replay_fx_state(
                    last_replay_step_sequence_,
                    last_replay_progress_pct_,
                    true,
                    static_cast<std::uint8_t>(cmd.boss_moment.archetype),
                    false);
            } else if (cmd.kind == SupervisoryCommandKind::trigger_weather ||
                       cmd.kind == SupervisoryCommandKind::set_hd2d_camera) {
                record_replay_fx_state(
                    last_replay_step_sequence_,
                    last_replay_progress_pct_,
                    false,
                    kReplayFxBossArchetypeNone,
                    false);
            } else if (cmd.kind == SupervisoryCommandKind::reset_profiler_metrics) {
                profiler_.reset();
                if (!frame_active_) {
                    frame_scratch_.reset();
                }
                frame_scratch_.reset_peak_telemetry();
                persistent_arena_.reset_peak_telemetry();
            } else if (cmd.kind == SupervisoryCommandKind::import_fx_scene) {
                if (cmd.scene_import && cmd.scene_import->summary.has_custom_shader) {
                    if (cmd.scene_import->summary.custom_shader_active) {
                        custom_shader_status_.active = true;
                        custom_shader_status_.path = cmd.scene_import->summary.custom_shader_path;
                        custom_shader_status_.source_hash = cmd.scene_import->summary.custom_shader_source_hash;
                        custom_shader_status_.validation_ok = true;
                        custom_shader_status_.last_error.clear();
                    } else {
                        custom_shader_status_.active = false;
                        custom_shader_status_.path.clear();
                        custom_shader_status_.source_hash = 0u;
                        custom_shader_status_.validation_ok = true;
                        custom_shader_status_.last_error.clear();
                    }
                    ++custom_glsl_revision_;
                }
                record_replay_fx_state(
                    last_replay_step_sequence_,
                    last_replay_progress_pct_,
                    false,
                    kReplayFxBossArchetypeNone,
                    false);
            } else if (cmd.kind == SupervisoryCommandKind::reset_fx_scene) {
                const bool had_custom = custom_shader_status_.active;
                custom_shader_status_.active = false;
                custom_shader_status_.path.clear();
                custom_shader_status_.source_hash = 0u;
                custom_shader_status_.validation_ok = true;
                custom_shader_status_.last_error.clear();
                active_boss_banner_.reset();
                if (had_custom) {
                    ++custom_glsl_revision_;
                }
                record_replay_fx_state(
                    last_replay_step_sequence_,
                    last_replay_progress_pct_,
                    false,
                    kReplayFxBossArchetypeNone,
                    false);
            }
        }
    }
    if (telemetry_dirty || !cmds.empty()) {
        supervisory_->update_telemetry(current_telemetry_snapshot());
    }
    return cmds.size();
}

bool ClassicHostFoundationRuntime::trigger_boss_moment_archetype(
    agy::BossMomentArchetype archetype,
    EntityId target_entity) {
    if (!initialized_ || config_.original_rules_locked) {
        return false;
    }
    agy::BossMomentBannerText banner{};
    if (!agy::apply_boss_moment_archetype(archetype, ecs_, target_entity, true, &banner)) {
        return false;
    }
    active_boss_banner_ = banner;
    record_replay_fx_state(
        last_replay_step_sequence_,
        last_replay_progress_pct_,
        true,
        static_cast<std::uint8_t>(archetype),
        false);
    return true;
}

bool ClassicHostFoundationRuntime::trigger_weather_effect(
    StadiumWeatherKind kind,
    float intensity) {
    if (!initialized_ || config_.original_rules_locked) {
        return false;
    }
    if (!ecs_.apply_weather_effect(kind, intensity, true)) {
        return false;
    }
    record_replay_fx_state(
        last_replay_step_sequence_,
        last_replay_progress_pct_,
        false,
        kReplayFxBossArchetypeNone,
        false);
    return true;
}

bool ClassicHostFoundationRuntime::trigger_audio_cutin_pulse(
    float intensity,
    SimTeamSide team_side,
    float player_x,
    float player_y) noexcept {
    if (!initialized_ || config_.original_rules_locked) {
        return false;
    }
    return ecs_.trigger_audio_cutin_pulse(intensity, team_side, player_x, player_y, true);
}

bool ClassicHostFoundationRuntime::render_fx_and_lighting(
    ClassicRgbaSurface& target_surface,
    const ClassicPresentViewport& viewport,
    const ClassicShaderPreset& preset) {
    if (!initialized_ || target_surface.empty()) {
        return false;
    }

    const auto render_start = std::chrono::steady_clock::now();
    try {
        validate_classic_shader_preset(preset);
    } catch (...) {
        return false;
    }
    active_shader_ = preset;

    const EnvironmentLightingState env = ecs_.active_environment_lighting();
    const bool has_fx =
        !is_identity_environment_lighting(env) ||
        ecs_.point_lights().size() > 0u ||
        ecs_.spot_lights().size() > 0u ||
        ecs_.particles().size() > 0u ||
        ecs_.boss_auras().size() > 0u ||
        ecs_.shockwave_rings().size() > 0u;
    const bool has_shader = preset_needs_postprocess(preset);

    if (!has_fx && !has_shader && active_backend_kind() == RenderBackendKind::software_reference) {
        // Zero pixel modification in crisp Software baseline so --render-check matches 100%.
        const auto render_elapsed = std::chrono::steady_clock::now() - render_start;
        const auto render_us = std::chrono::duration_cast<std::chrono::microseconds>(render_elapsed).count();
        if (render_us > 0) {
            profiler_.add_render_us(static_cast<std::uint64_t>(render_us));
        }
        return true;
    }

    if (backend_) {
        const auto caps = backend_->capabilities();
        if (backend_->present_surface() == nullptr ||
            backend_->present_surface()->width != target_surface.width ||
            backend_->present_surface()->height != target_surface.height) {
            backend_->resize(target_surface.width, target_surface.height);
        }
        if (caps.active_kind == RenderBackendKind::opengl_33_core &&
            !backend_->has_custom_fragment_shader()) {
            backend_->set_shader_preset(preset);
        }
    }

    RenderCommandList cmds(frame_scratch_);
    populate_render_commands(ecs_, cmds, target_surface.width, target_surface.height);
    cmds.push_shader_params(preset);

    if (backend_ && backend_->kind() == RenderBackendKind::opengl_33_core) {
        backend_->execute(cmds);
    }

    composite_fx_onto_surface(target_surface, viewport, cmds, preset);
    const auto render_elapsed = std::chrono::steady_clock::now() - render_start;
    const auto render_us = std::chrono::duration_cast<std::chrono::microseconds>(render_elapsed).count();
    if (render_us > 0) {
        profiler_.add_render_us(static_cast<std::uint64_t>(render_us));
    }
    return true;
}

bool ClassicHostFoundationRuntime::apply_mod_snapshot(
    const std::shared_ptr<const ValidatedModPackSnapshot>& snap,
    bool affects_rules) {
    if (!snap || (config_.original_rules_locked && affects_rules)) {
        return false;
    }
    ClassicShaderPreset candidate_shader = active_shader_;
    bool has_candidate_shader = false;
    bool next_custom_active = custom_shader_status_.active;
    std::string next_custom_path = custom_shader_status_.path;
    bool bump_custom_revision = false;

    if (snap->shader_preset.has_value()) {
        try {
            validate_classic_shader_preset(*snap->shader_preset);
        } catch (...) {
            return false;
        }
        candidate_shader = *snap->shader_preset;
        has_candidate_shader = true;
        if (snap->custom_glsl_source.has_value()) {
            if (backend_ && backend_->kind() == RenderBackendKind::opengl_33_core) {
                std::string glsl_err;
                if (!backend_->set_custom_fragment_shader(*snap->custom_glsl_source, glsl_err)) {
                    ++custom_shader_status_.rollback_count;
                    custom_shader_status_.validation_ok = false;
                    custom_shader_status_.last_error = glsl_err;
                    return false;
                }
                next_custom_active = true;
                next_custom_path = snap->custom_glsl_relative_path;
                bump_custom_revision = true;
            }
        } else {
            if (backend_) {
                backend_->clear_custom_fragment_shader();
                if (!backend_->set_shader_preset(candidate_shader)) {
                    return false;
                }
            }
            next_custom_active = false;
            next_custom_path.clear();
        }
    }

    if (snap->has_boss_events && snap->boss_scene_summary.has_custom_shader &&
        (!snap->shader_preset.has_value() || !snap->custom_glsl_source.has_value()) &&
        !config_.original_rules_locked) {
        if (snap->boss_scene_summary.custom_shader_active) {
            if (backend_ && backend_->kind() == RenderBackendKind::opengl_33_core) {
                std::string glsl_err;
                if (!backend_->set_custom_fragment_shader(
                        snap->boss_scene_summary.custom_shader_source, glsl_err)) {
                    ++custom_shader_status_.rollback_count;
                    custom_shader_status_.validation_ok = false;
                    custom_shader_status_.last_error = glsl_err;
                    return false;
                }
                next_custom_active = true;
                next_custom_path = snap->boss_scene_summary.custom_shader_path;
                bump_custom_revision = true;
            }
        } else if (backend_) {
            backend_->clear_custom_fragment_shader();
            (void)backend_->set_shader_preset(has_candidate_shader ? candidate_shader : active_shader_);
            next_custom_active = false;
            next_custom_path.clear();
        }
    }

    if (has_candidate_shader) {
        active_shader_ = candidate_shader;
    }
    custom_shader_status_.active = next_custom_active;
    custom_shader_status_.path = std::move(next_custom_path);
    custom_shader_status_.validation_ok = true;
    custom_shader_status_.last_error.clear();
    if (bump_custom_revision) {
        ++custom_glsl_revision_;
    }

    if (snap->has_scripts && schema_matches_boss_moment(snap->script_registry.variables())) {
        hot_reloaded_boss_scripts_ = snap->script_registry;
        has_hot_reloaded_boss_scripts_ = true;
    } else {
        hot_reloaded_boss_scripts_ = agy::ScriptHookRegistry{};
        has_hot_reloaded_boss_scripts_ = false;
    }
    if (snap->has_boss_events) {
        (void)boss_event_dispatcher_.set_rules(
            snap->boss_event_rules.data(), snap->boss_event_rule_count);
        boss_event_dispatcher_.set_emitter_profiles(snap->particle_emitters);
        boss_event_dispatcher_.set_pitch_zones(snap->pitch_zones);
        ecs_.set_lighting_schedule(snap->lighting_schedule, !config_.original_rules_locked);
        ecs_.set_particle_emitter_profiles(snap->particle_emitters, !config_.original_rules_locked);
        if (!config_.original_rules_locked) {
            apply_boss_scene_summary_to_ecs(snap->boss_scene_summary, ecs_, true);
        }
    } else {
        boss_event_dispatcher_.load_default_rebirth_rules();
        boss_event_dispatcher_.clear_pitch_zones();
        ecs_.set_lighting_schedule(LightingSchedule{}, !config_.original_rules_locked);
        ecs_.set_particle_emitter_profiles(ParticleEmitterProfileTable{}, !config_.original_rules_locked);
    }
    active_mod_snapshot_ = snap;
    if (!config_.original_rules_locked &&
        (snap->custom_glsl_source.has_value() ||
         (snap->has_boss_events && snap->boss_scene_summary.has_custom_shader &&
          snap->boss_scene_summary.custom_shader_active))) {
        record_replay_fx_state(
            last_replay_step_sequence_,
            last_replay_progress_pct_,
            false,
            kReplayFxBossArchetypeNone,
            false);
    }
    return true;
}

void ClassicHostFoundationRuntime::record_replay_fx_state(
    std::uint64_t step_sequence,
    float period_progress_pct,
    bool boss_moment_triggered,
    std::uint8_t boss_archetype_id,
    bool has_major_sim_event) noexcept {
    if (!replay_fx_recorder_ || config_.original_rules_locked) {
        return;
    }
    ReplayFxObserveInputs inputs{};
    inputs.step_sequence = step_sequence;
    inputs.period_progress_pct = period_progress_pct;
    inputs.weather_kind_id = static_cast<std::uint8_t>(ecs_.weather_state().kind);
    inputs.boss_moment_triggered = boss_moment_triggered;
    inputs.boss_archetype_id = boss_archetype_id;
    inputs.custom_glsl_active = custom_shader_status_.active;
    inputs.custom_glsl_revision = custom_glsl_revision_;
    inputs.has_major_sim_event = has_major_sim_event;
    inputs.wind_x = ecs_.weather_state().wind_x;
    inputs.camera_trauma = ecs_.active_camera_impulse().trauma;
    if (const auto ball_tx = ecs_.transforms().read(kBallEntityId)) {
        inputs.ball_x = ball_tx->x;
        inputs.ball_y = ball_tx->y;
    }
    const RenderPerspectiveCameraSpec& hd2d = ecs_.hd2d_camera();
    const RenderSpriteRimSpec& rim = ecs_.sprite_rim();
    inputs.hd2d_preset_id = static_cast<std::uint8_t>(ecs_.hd2d_camera_preset());
    inputs.hd2d_preset_custom = ecs_.hd2d_camera_preset_is_custom();
    inputs.hd2d_pitch_tilt_deg = hd2d.pitch_tilt_deg;
    inputs.hd2d_dof_strength = hd2d.dof_strength;
    inputs.hd2d_ground_shadow_strength = hd2d.ground_shadow_strength;
    inputs.hd2d_shadow_softness_q10k =
        encode_replay_fx_q10k(hd2d.shadow_softness, kHd2dMinShadowSoftness, kHd2dMaxShadowSoftness);
    inputs.hd2d_ambient_contrast_q10k =
        encode_replay_fx_q10k(hd2d.ambient_contrast, kHd2dMinAmbientContrast, kHd2dMaxAmbientContrast);
    inputs.sprite_rim_intensity_q10k =
        encode_replay_fx_q10k(rim.intensity, kSpriteRimMinIntensity, kSpriteRimMaxIntensity);
    inputs.sprite_rim_thickness_q100 =
        encode_replay_fx_q100(rim.thickness_px, kSpriteRimMinThicknessPx, kSpriteRimMaxThicknessPx);
    inputs.sprite_rim_angle_cdeg =
        encode_replay_fx_q100(rim.angle_deg, kSpriteRimMinAngleDeg, kSpriteRimMaxAngleDeg) % 36000u;
    const RenderDofBloomSpec& dof_bloom = ecs_.dof_bloom();
    const RenderColorGradeSpec& color_grade = ecs_.color_grade();
    const RenderAtmosphereSpec& atmosphere = ecs_.atmosphere();
    (void)replay_fx_recorder_->record_if_triggered(
        inputs, !config_.original_rules_locked, &dof_bloom, &color_grade, &atmosphere);
}

bool ClassicHostFoundationRuntime::attach_mod_pack(
    const std::filesystem::path& path_or_dir,
    std::string& out_error,
    std::uint64_t now_ms) {
    if (!initialized_) {
        out_error = "ClassicHostFoundationRuntime not initialized";
        return false;
    }
    if (!hot_reload_watcher_.attach(path_or_dir, out_error, now_ms, config_.original_rules_locked)) {
        return false;
    }
    const auto snap = hot_reload_watcher_.active_snapshot();
    if (!apply_mod_snapshot(snap, snap ? snap->affects_rules : false)) {
        out_error = "Failed to apply validated mod pack snapshot";
        return false;
    }
    if (supervisory_) {
        supervisory_->update_telemetry(current_telemetry_snapshot());
    }
    out_error.clear();
    return true;
}

HotReloadResult ClassicHostFoundationRuntime::poll_hot_reload(
    std::uint64_t now_ms,
    bool force) {
    if (!initialized_) {
        HotReloadResult res{};
        res.ok = false;
        res.error = "ClassicHostFoundationRuntime not initialized";
        return res;
    }
    const HotReloadResult res =
        hot_reload_watcher_.poll(now_ms, force, config_.original_rules_locked);
    if (res.ok && res.reloaded) {
        (void)apply_mod_snapshot(hot_reload_watcher_.active_snapshot(), res.affects_rules);
    }
    if (supervisory_) {
        supervisory_->update_telemetry(current_telemetry_snapshot());
    }
    return res;
}

HotReloadResult ClassicHostFoundationRuntime::poll_hot_reload_steady(bool force) {
    return poll_hot_reload(HotReloadWatcher::steady_clock_ms(), force);
}

bool ClassicHostFoundationRuntime::poll_hot_reload_if_due(
    std::uint64_t now_ms,
    bool force,
    HotReloadResult* out_result) {
    if (!initialized_) {
        if (out_result != nullptr) {
            *out_result = HotReloadResult{};
            out_result->ok = false;
            out_result->error = "ClassicHostFoundationRuntime not initialized";
        }
        return false;
    }
    if (!hot_reload_watcher_.is_attached()) {
        if (out_result != nullptr) {
            *out_result = HotReloadResult{};
            out_result->ok = false;
            out_result->error = "No mod pack attached to HotReloadWatcher";
        }
        return false;
    }
    if (!hot_reload_watcher_.poll_if_due(
            now_ms,
            config_.hot_reload_poll_interval_ms,
            force,
            config_.original_rules_locked,
            &scratch_hot_reload_result_)) {
        return false;
    }
    if (scratch_hot_reload_result_.ok && scratch_hot_reload_result_.reloaded) {
        (void)apply_mod_snapshot(
            hot_reload_watcher_.active_snapshot(), scratch_hot_reload_result_.affects_rules);
    }
    if (supervisory_ &&
        (scratch_hot_reload_result_.reloaded ||
         scratch_hot_reload_result_.rolled_back ||
         scratch_hot_reload_result_.locked_out)) {
        supervisory_->update_telemetry(current_telemetry_snapshot());
    }
    if (out_result != nullptr) {
        *out_result = scratch_hot_reload_result_;
    }
    return true;
}

bool ClassicHostFoundationRuntime::poll_hot_reload_steady_if_due(
    bool force,
    HotReloadResult* out_result) {
    return poll_hot_reload_if_due(HotReloadWatcher::steady_clock_ms(), force, out_result);
}

void ClassicHostFoundationRuntime::tick(std::uint64_t now_ms, bool force_hot_reload) {
    if (!initialized_) {
        return;
    }
    (void)poll_hot_reload_if_due(now_ms, force_hot_reload, nullptr);
    if (supervisory_) {
        (void)poll_supervisory();
    }
}

void ClassicHostFoundationRuntime::set_original_rules_locked(bool locked) noexcept {
    config_.original_rules_locked = locked;
    if (supervisory_) {
        supervisory_->set_original_rules_locked(locked);
    }
}

bool ClassicHostFoundationRuntime::is_supervisory_running() const noexcept {
    return supervisory_ && supervisory_->is_running();
}

std::uint16_t ClassicHostFoundationRuntime::supervisory_bound_port() const noexcept {
    return supervisory_ ? supervisory_->bound_port() : 0u;
}

RenderBackendKind ClassicHostFoundationRuntime::active_backend_kind() const noexcept {
    return backend_ ? backend_->kind() : RenderBackendKind::software_reference;
}

RenderBackendCapabilities ClassicHostFoundationRuntime::backend_capabilities() const {
    if (!backend_) {
        return RenderBackendCapabilities{};
    }
    return backend_->capabilities();
}

const MatchStageSliceCache* ClassicHostFoundationRuntime::stage_cache() const noexcept {
    return persistent_arena_.stage_cache();
}

float ClassicHostFoundationRuntime::camera_shake_x() const noexcept {
    if (!initialized_ || config_.original_rules_locked) {
        return 0.0f;
    }
    return ecs_.camera_shake_x();
}

float ClassicHostFoundationRuntime::camera_shake_y() const noexcept {
    if (!initialized_ || config_.original_rules_locked) {
        return 0.0f;
    }
    return ecs_.camera_shake_y();
}

float ClassicHostFoundationRuntime::camera_zoom_bias() const noexcept {
    if (!initialized_ || config_.original_rules_locked) {
        return 1.0f;
    }
    return ecs_.camera_zoom_bias();
}

float ClassicHostFoundationRuntime::camera_pan_x() const noexcept {
    if (!initialized_ || config_.original_rules_locked) {
        return 0.0f;
    }
    return ecs_.camera_pan_x();
}

float ClassicHostFoundationRuntime::camera_pan_y() const noexcept {
    if (!initialized_ || config_.original_rules_locked) {
        return 0.0f;
    }
    return ecs_.camera_pan_y();
}

bool ClassicHostFoundationRuntime::has_camera_override() const noexcept {
    return initialized_ && !config_.original_rules_locked && ecs_.has_camera_override();
}

SupervisoryTelemetrySnapshot ClassicHostFoundationRuntime::current_telemetry_snapshot() const {
    SupervisoryTelemetrySnapshot snap;
    const FrameScratchTelemetry fs = frame_scratch_.telemetry();
    snap.frame_index = fs.frame_index;
    snap.fps = last_fps_;
    snap.match_phase_id = last_phase_id_;
    snap.match_phase_name = last_phase_name_;
    snap.match_clock = last_match_clock_;
    snap.home_goals = last_home_goals_;
    snap.away_goals = last_away_goals_;
    snap.original_rules_locked = config_.original_rules_locked;
    snap.active_backend = active_backend_kind();
    snap.active_shader = active_shader_.name;
    snap.frame_scratch = fs;
    snap.match_persistent = persistent_arena_.telemetry();
    const MatchStageSliceCache* cache = persistent_arena_.stage_cache();
    snap.cached_stage_slices = cache != nullptr ? cache->populated_stage_count : 0u;
    snap.stage_cache = persistent_arena_.stage_cache_telemetry();
    snap.ecs_transforms = ecs_.transforms().size();
    snap.ecs_point_lights = ecs_.point_lights().size();
    snap.ecs_spot_lights = ecs_.spot_lights().size();
    snap.ecs_emitters = ecs_.emitters().size();
    snap.ecs_particles = ecs_.particles().size();
    snap.ecs_boss_auras = ecs_.boss_auras().size();
    snap.ecs_shockwave_rings = ecs_.shockwave_rings().size();
    snap.profiler = profiler_.snapshot();
    snap.arena_telemetry = make_arena_budget_snapshot(
        frame_scratch_, persistent_arena_, snap.profiler.frame_budget_overrun_count);
    const PresentationEcsBudgetMetrics ecs_metrics = ecs_.budget_metrics();
    snap.arena_telemetry.peak_lights =
        config_.original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_lights);
    snap.arena_telemetry.peak_particles =
        config_.original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_particles);
    snap.arena_telemetry.peak_shockwaves =
        config_.original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_shockwaves);
    snap.arena_telemetry.peak_auras =
        config_.original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_auras);
    snap.arena_telemetry.total_events_dispatched =
        config_.original_rules_locked ? 0u : ecs_metrics.total_events_dispatched;
    snap.arena_telemetry.pool_eviction_count =
        config_.original_rules_locked ? 0u : ecs_metrics.pool_eviction_count;
    const std::uint64_t scene_digest = config_.original_rules_locked
        ? PresentationEcsWorld::baseline_fx_scene_digest()
        : ecs_.compute_fx_scene_digest(
              custom_shader_status_.active
                  ? std::string_view(custom_shader_status_.path)
                  : std::string_view{},
              custom_shader_status_.active
                  ? custom_shader_status_.source_hash
                  : 0u);
    format_fx_scene_digest_hex(scene_digest, snap.arena_telemetry.fx_scene_digest);
    const HotReloadStatus hr_status = hot_reload_watcher_.status();
    snap.hot_reload.attached = hr_status.attached;
    snap.hot_reload.pack_id = hr_status.pack_id;
    snap.hot_reload.generation = hr_status.generation;
    snap.hot_reload.rollback_count = hr_status.rollback_count;
    snap.hot_reload.dry_run_passed_count = hr_status.dry_run_passed_count;
    snap.hot_reload.dry_run_rejected_count = hr_status.dry_run_rejected_count;
    snap.hot_reload.poll_count = hr_status.poll_count;
    snap.hot_reload.reload_count = hr_status.reload_count;
    snap.hot_reload.last_error = hr_status.last_error;
    snap.custom_shader = custom_shader_status_;
    snap.recent_sim_events = sim_event_bus_.summary();
    snap.script_hooks = config_.original_rules_locked
        ? agy::BossScriptHooksTelemetry{}
        : boss_event_dispatcher_.telemetry();
    snap.weather_blend_pct = config_.original_rules_locked ? 0.0 : static_cast<double>(ecs_.weather_blend_pct());
    snap.tension_scalar = config_.original_rules_locked ? 1.0 : static_cast<double>(ecs_.tension_scalar());
    snap.render_layers = config_.original_rules_locked ? RenderLayerMask{} : ecs_.render_layers();
    snap.shader_tuning = config_.original_rules_locked ? ShaderUniformTuning{} : ecs_.shader_tuning();
    snap.shader_morph = config_.original_rules_locked
        ? ShaderUniformMorphSummary{}
        : ecs_.shader_morph_summary();
    snap.ambient_rig = config_.original_rules_locked
        ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
        : ecs_.ambient_light_rig();
    snap.hd2d_camera = config_.original_rules_locked
        ? RenderPerspectiveCameraSpec{}
        : ecs_.hd2d_camera();
    snap.hd2d_camera_preset = config_.original_rules_locked
        ? Hd2dCameraPresetId::classic_flat
        : ecs_.hd2d_camera_preset();
    snap.hd2d_camera_preset_custom = config_.original_rules_locked
        ? false
        : ecs_.hd2d_camera_preset_is_custom();
    snap.hd2d_camera_morph = config_.original_rules_locked
        ? Hd2dCameraMorphSummary{}
        : ecs_.hd2d_camera_morph_summary();
    snap.hd2d_shadow_count = config_.original_rules_locked
        ? 0u
        : static_cast<std::uint32_t>(ecs_.active_hd2d_shadow_count());
    snap.sprite_rim = config_.original_rules_locked
        ? RenderSpriteRimSpec{}
        : ecs_.sprite_rim();
    snap.dof_bloom = config_.original_rules_locked
        ? RenderDofBloomSpec{}
        : ecs_.dof_bloom();
    snap.color_grade = config_.original_rules_locked
        ? RenderColorGradeSpec{}
        : ecs_.color_grade();
    snap.atmosphere = config_.original_rules_locked
        ? RenderAtmosphereSpec{}
        : ecs_.atmosphere();
    snap.camera_track = config_.original_rules_locked
        ? RenderCameraTrackSpec{}
        : ecs_.camera_track();
    snap.camera_track_player = config_.original_rules_locked
        ? Hd2dCameraTrackPlayer{}
        : ecs_.camera_track_player();
    return snap;
}

} // namespace captain
