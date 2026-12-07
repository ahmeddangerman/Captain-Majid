#include "captain/supervisory_bridge.hpp"

#include "captain/classic_agy_logic_rules.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace captain {
namespace {

#ifdef _WIN32
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidNativeSocket = INVALID_SOCKET;

struct WinsockSession {
    bool initialized = false;
    WinsockSession() noexcept {
        WSADATA data{};
        initialized = (WSAStartup(MAKEWORD(2, 2), &data) == 0);
    }
    ~WinsockSession() noexcept {
        if (initialized) {
            WSACleanup();
        }
    }
};

bool is_would_block() noexcept {
    const int err = WSAGetLastError();
    return err == WSAEWOULDBLOCK || err == WSAEINTR;
}

void close_native_socket(NativeSocket s) noexcept {
    if (s != kInvalidNativeSocket) {
        closesocket(s);
    }
}

bool set_nonblocking(NativeSocket s) noexcept {
    u_long mode = 1;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
}
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidNativeSocket = -1;

struct WinsockSession {
    bool initialized = true;
};

bool is_would_block() noexcept {
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

void close_native_socket(NativeSocket s) noexcept {
    if (s != kInvalidNativeSocket) {
        ::close(s);
    }
}

bool set_nonblocking(NativeSocket s) noexcept {
    const int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8u);
    out.push_back('"');
    for (const char ch : text) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (ch == '"') {
            out += "\\\"";
        } else if (ch == '\\') {
            out += "\\\\";
        } else if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\r') {
            out += "\\r";
        } else if (ch == '\t') {
            out += "\\t";
        } else if (u < 0x20u) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(u));
            out += buf;
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
    return out;
}

std::string format_double(double v) {
    if (!std::isfinite(v)) {
        return "0.0";
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.4f", v);
    return std::string(buf);
}

std::string serialize_id_json(const ClassicJsonValue* id_val) {
    if (id_val == nullptr || id_val->type == ClassicJsonType::null_value) {
        return "null";
    }
    if (id_val->type == ClassicJsonType::string) {
        return json_escape(id_val->string_value);
    }
    if (id_val->type == ClassicJsonType::number) {
        if (id_val->is_integer) {
            return std::to_string(id_val->int_value);
        }
        if (id_val->is_unsigned_integer) {
            return std::to_string(id_val->uint_value);
        }
        return format_double(id_val->number_value);
    }
    return "null";
}

std::string make_jsonrpc_error(const ClassicJsonValue* id_val, int code, std::string_view message) {
    std::string out = "{\"jsonrpc\":\"2.0\",\"id\":";
    out += serialize_id_json(id_val);
    out += ",\"error\":{\"code\":";
    out += std::to_string(code);
    out += ",\"message\":";
    out += json_escape(message);
    out += "}}";
    return out;
}

std::string make_jsonrpc_result(const ClassicJsonValue* id_val, std::string_view result_json) {
    std::string out = "{\"jsonrpc\":\"2.0\",\"id\":";
    out += serialize_id_json(id_val);
    out += ",\"result\":";
    out += result_json;
    out += "}";
    return out;
}

std::string serialize_arena_telemetry(const ArenaTelemetry& a) {
    std::string out = "{";
    out += "\"capacity_bytes\":" + std::to_string(a.capacity_bytes);
    out += ",\"used_bytes\":" + std::to_string(a.used_bytes);
    out += ",\"peak_bytes\":" + std::to_string(a.peak_bytes);
    out += ",\"allocation_count\":" + std::to_string(a.allocation_count);
    out += ",\"peak_allocation_count\":" + std::to_string(a.peak_allocation_count);
    out += ",\"reset_count\":" + std::to_string(a.reset_count);
    out += ",\"failed_allocations\":" + std::to_string(a.failed_allocations);
    out += "}";
    return out;
}

std::string serialize_profiler_telemetry(const FrameProfilerSnapshot& p) {
    std::string out = "{";
    out += "\"sim_us\":" + std::to_string(p.sim_us);
    out += ",\"ecs_us\":" + std::to_string(p.ecs_us);
    out += ",\"render_us\":" + std::to_string(p.render_us);
    out += ",\"audio_us\":" + std::to_string(p.audio_us);
    out += ",\"frame_total_us\":" + std::to_string(p.frame_total_us);
    out += ",\"avg_frame_us\":" + format_double(p.avg_frame_us);
    out += ",\"min_frame_us\":" + std::to_string(p.min_frame_us);
    out += ",\"max_frame_us\":" + std::to_string(p.max_frame_us);
    out += ",\"p95_frame_us\":" + std::to_string(p.p95_frame_us);
    out += ",\"p99_frame_us\":" + std::to_string(p.p99_frame_us);
    out += ",\"within_60hz_budget_pct\":" + format_double(p.within_60hz_budget_pct);
    out += ",\"frame_budget_overrun_count\":" + std::to_string(p.frame_budget_overrun_count);
    out += ",\"sample_count\":" + std::to_string(p.sample_count);
    out += ",\"frame_history_us\":[";
    const std::size_t n = std::min<std::size_t>(p.sample_count, kFrameProfilerHistoryCapacity);
    for (std::size_t i = 0u; i < n; ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        out += std::to_string(p.frame_history_us[i]);
    }
    out += "]}";
    return out;
}

std::uint64_t fnv1a_64_bytes(std::string_view s) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (const unsigned char ch : s) {
        h ^= static_cast<std::uint64_t>(ch);
        h *= 1099511628211ULL;
    }
    return h;
}

std::string serialize_arena_budget_snapshot(const ArenaBudgetSnapshot& b) {
    std::string out = "{";
    out += "\"scratch_peak_bytes\":" + std::to_string(b.scratch_peak_bytes);
    out += ",\"scratch_capacity_bytes\":" + std::to_string(b.scratch_capacity_bytes);
    out += ",\"scratch_high_water_pct\":" + format_double(static_cast<double>(b.scratch_high_water_pct));
    out += ",\"match_arena_used_bytes\":" + std::to_string(b.match_arena_used_bytes);
    out += ",\"match_arena_capacity_bytes\":" + std::to_string(b.match_arena_capacity_bytes);
    out += ",\"match_arena_peak_bytes\":" + std::to_string(b.match_arena_peak_bytes);
    out += ",\"overflow_count\":" + std::to_string(b.overflow_count);
    out += ",\"frame_budget_overrun_count\":" + std::to_string(b.frame_budget_overrun_count);
    out += ",\"peak_lights\":" + std::to_string(b.peak_lights);
    out += ",\"peak_particles\":" + std::to_string(b.peak_particles);
    out += ",\"peak_shockwaves\":" + std::to_string(b.peak_shockwaves);
    out += ",\"peak_auras\":" + std::to_string(b.peak_auras);
    out += ",\"replay_fx_capacity\":" + std::to_string(b.replay_fx_capacity);
    out += ",\"total_events_dispatched\":" + std::to_string(b.total_events_dispatched);
    out += ",\"pool_eviction_count\":" + std::to_string(b.pool_eviction_count);
    out += ",\"fx_scene_digest\":" + json_escape(std::string_view(b.fx_scene_digest.data()));
    out += "}";
    return out;
}

std::string serialize_hot_reload_status(
    const SupervisoryHotReloadStatus& hr,
    std::uint64_t passed_override = 0u,
    std::uint64_t rejected_override = 0u,
    bool use_dry_run_overrides = false) {
    const std::uint64_t passed =
        use_dry_run_overrides ? passed_override : hr.dry_run_passed_count;
    const std::uint64_t rejected =
        use_dry_run_overrides ? rejected_override : hr.dry_run_rejected_count;
    std::string out = "{";
    out += "\"attached\":" + std::string(hr.attached ? "true" : "false");
    out += ",\"pack_id\":" + json_escape(hr.pack_id);
    out += ",\"generation\":" + std::to_string(hr.generation);
    out += ",\"rollback_count\":" + std::to_string(hr.rollback_count);
    out += ",\"dry_run_passed_count\":" + std::to_string(passed);
    out += ",\"dry_run_rejected_count\":" + std::to_string(rejected);
    out += ",\"poll_count\":" + std::to_string(hr.poll_count);
    out += ",\"reload_count\":" + std::to_string(hr.reload_count);
    out += ",\"last_error\":" + json_escape(hr.last_error);
    out += "}";
    return out;
}

std::string serialize_stage_cache_telemetry(const MatchStageCacheTelemetry& sc) {
    std::string out = "{";
    out += "\"populated_stage_count\":" + std::to_string(sc.populated_stage_count);
    out += ",\"cache_hits\":" + std::to_string(sc.cache_hits);
    out += ",\"cache_misses\":" + std::to_string(sc.cache_misses);
    out += ",\"stage_switches\":" + std::to_string(sc.stage_switches);
    out += ",\"has_active_stage\":" + std::string(sc.has_active_stage ? "true" : "false");
    out += ",\"active_stage_id\":";
    if (sc.has_active_stage) {
        out += std::to_string(static_cast<unsigned>(sc.active_stage_id));
    } else {
        out += "null";
    }
    out += "}";
    return out;
}

std::string serialize_custom_shader_status(const SupervisoryCustomShaderStatus& cs) {
    std::string out = "{";
    out += "\"active\":" + std::string(cs.active ? "true" : "false");
    out += ",\"path\":" + json_escape(cs.path);
    out += ",\"rollback_count\":" + std::to_string(cs.rollback_count);
    out += ",\"validation_ok\":" + std::string(cs.validation_ok ? "true" : "false");
    out += ",\"last_error\":" + json_escape(cs.last_error);
    out += "}";
    return out;
}

std::string serialize_sim_events_summary(const SimPresentationEventSummary& ev) {
    std::string out = "{";
    out += "\"total_emitted\":" + std::to_string(ev.total_emitted);
    out += ",\"last_step_sequence\":" + std::to_string(ev.last_step_sequence);
    out += ",\"last_step_count\":" + std::to_string(ev.last_step_count);
    out += ",\"counts_by_kind\":{";
    for (std::size_t k = 0u; k < kSimEventKindCount; ++k) {
        if (k > 0u) {
            out.push_back(',');
        }
        const auto kind = static_cast<SimPresentationEventKind>(k);
        out += json_escape(sim_presentation_event_kind_name(kind)) + ":" + std::to_string(ev.counts_by_kind[k]);
    }
    out += "},\"recent\":[";
    const std::size_t n = std::min<std::size_t>(ev.recent_count, kSimRecentSummaryCapacity);
    for (std::size_t i = 0u; i < n; ++i) {
        if (i > 0u) {
            out.push_back(',');
        }
        const SimPresentationEvent& item = ev.recent[i];
        out += "{";
        out += "\"kind\":" + json_escape(sim_presentation_event_kind_name(item.kind));
        out += ",\"team_side\":" + json_escape(sim_team_side_name(item.team_side));
        out += ",\"actor_id\":" + std::to_string(item.actor_id);
        out += ",\"source_phase_id\":" + std::to_string(item.source_phase_id);
        out += ",\"step_sequence\":" + std::to_string(item.step_sequence);
        out += ",\"norm_x\":" + format_double(item.norm_x);
        out += ",\"norm_y\":" + format_double(item.norm_y);
        out += ",\"canvas_x\":" + format_double(item.canvas_x);
        out += ",\"canvas_y\":" + format_double(item.canvas_y);
        out += ",\"vel_x\":" + format_double(item.vel_x);
        out += ",\"vel_y\":" + format_double(item.vel_y);
        out += ",\"intensity\":" + format_double(item.intensity);
        out += "}";
    }
    out += "]}";
    return out;
}

std::string serialize_script_hooks_telemetry(const agy::BossScriptHooksTelemetry& sh) {
    const std::string_view arch_name =
        sh.has_last_trigger
            ? agy::boss_moment_archetype_name(sh.last_triggered_archetype)
            : std::string_view("none");
    const std::string_view ev_name =
        sh.has_last_trigger
            ? std::string_view(sim_presentation_event_kind_name(sh.last_event_kind))
            : std::string_view("none");
    const std::string_view zone_id =
        (sh.last_triggered_pitch_zone[0] != '\0')
            ? std::string_view(sh.last_triggered_pitch_zone.data())
            : std::string_view("none");
    std::string out = "{";
    out += "\"rules_loaded\":" + std::to_string(sh.rules_loaded);
    out += ",\"triggers_fired\":" + std::to_string(sh.triggers_fired);
    out += ",\"last_triggered_archetype\":" + json_escape(arch_name);
    out += ",\"last_event_kind\":" + json_escape(ev_name);
    out += ",\"last_triggered_pitch_zone\":" + json_escape(zone_id);
    out += "}";
    return out;
}

std::string serialize_rule_diagnostics_telemetry(
    const agy::BossScriptHooksTelemetry& sh,
    bool original_rules_locked,
    bool include_per_rule_fires = false) {
    const std::uint64_t rule_fires = original_rules_locked ? 0ull : sh.total_rule_fires;
    const std::uint64_t suppressed = original_rules_locked ? 0ull : sh.suppressed_cooldown_count;
    const std::uint64_t preempts = original_rules_locked ? 0ull : sh.priority_preempt_count;
    const std::uint64_t zone_skips = original_rules_locked ? 0ull : sh.zone_filtered_skips;
    const std::string_view rule_id =
        (!original_rules_locked && sh.last_fired_rule_id[0] != '\0')
            ? std::string_view(sh.last_fired_rule_id.data())
            : std::string_view("none");
    const int rule_prio =
        original_rules_locked ? 0 : static_cast<int>(sh.last_fired_rule_priority);
    const int zone_prio =
        original_rules_locked ? 0 : static_cast<int>(sh.last_triggered_zone_priority);
    const std::uint64_t rig_transitions =
        original_rules_locked ? 0ull : sh.ambient_rig_transitions;
    const std::uint64_t morph_triggers =
        original_rules_locked ? 0ull : sh.shader_morph_triggers;
    const std::uint64_t hd2d_triggers =
        original_rules_locked ? 0ull : sh.hd2d_camera_triggers;
    const std::uint64_t ct_triggers =
        original_rules_locked ? 0ull : sh.camera_track_triggers;
    const std::uint64_t ct_skips =
        original_rules_locked ? 0ull : sh.camera_track_priority_skips;
    const std::string_view ct_beat =
        (!original_rules_locked && sh.has_camera_track_trigger)
            ? hd2d_camera_track_beat_name(sh.last_camera_track_beat)
            : std::string_view("none");
    const std::string_view ct_rule =
        (!original_rules_locked && sh.has_camera_track_trigger &&
         sh.last_camera_track_rule_id[0] != '\0')
            ? std::string_view(sh.last_camera_track_rule_id.data())
            : std::string_view("none");
    const int ct_prio =
        (!original_rules_locked && sh.has_camera_track_trigger)
            ? static_cast<int>(sh.last_camera_track_priority)
            : 0;
    const std::uint16_t ct_blend =
        (!original_rules_locked && sh.has_camera_track_trigger)
            ? sh.last_camera_track_blend_frames
            : 0u;
    std::string out = "{";
    out += "\"rule_fire_count\":" + std::to_string(rule_fires);
    out += ",\"total_rule_fires\":" + std::to_string(rule_fires);
    out += ",\"suppressed_cooldown_count\":" + std::to_string(suppressed);
    out += ",\"priority_preempt_count\":" + std::to_string(preempts);
    out += ",\"zone_filtered_skips\":" + std::to_string(zone_skips);
    out += ",\"last_fired_rule_id\":" + json_escape(rule_id);
    out += ",\"last_fired_rule_priority\":" + std::to_string(rule_prio);
    out += ",\"last_triggered_zone_priority\":" + std::to_string(zone_prio);
    out += ",\"ambient_rig_transitions\":" + std::to_string(rig_transitions);
    out += ",\"shader_morph_triggers\":" + std::to_string(morph_triggers);
    out += ",\"hd2d_camera_triggers\":" + std::to_string(hd2d_triggers);
    out += ",\"camera_track_triggers\":" + std::to_string(ct_triggers);
    out += ",\"camera_track_priority_skips\":" + std::to_string(ct_skips);
    out += ",\"last_camera_track_beat\":" + json_escape(ct_beat);
    out += ",\"last_camera_track_rule_id\":" + json_escape(ct_rule);
    out += ",\"last_camera_track_priority\":" + std::to_string(ct_prio);
    out += ",\"last_camera_track_blend_frames\":" + std::to_string(static_cast<unsigned>(ct_blend));
    if (include_per_rule_fires) {
        out += ",\"per_rule_fires\":[";
        const std::size_t rcnt = std::min<std::size_t>(sh.rules_loaded, agy::kMaxBossEventRules);
        for (std::size_t r = 0u; r < rcnt; ++r) {
            if (r > 0u) {
                out.push_back(',');
            }
            out += std::to_string(original_rules_locked ? 0ull : sh.per_rule_fires[r]);
        }
        out += "]";
    }
    out += "}";
    return out;
}

std::string serialize_hot_reload_result_json(
    const HotReloadResult& hr,
    bool dry_run = false) {
    std::string out = "{";
    if (dry_run) {
        out += "\"ok\":" + std::string(hr.ok ? "true" : "false");
        out += ",\"dry_run\":true";
        out += ",\"reloaded\":";
    } else {
        out += "\"reloaded\":";
    }
    out += std::string(hr.reloaded ? "true" : "false");
    out += ",\"rolled_back\":" + std::string(hr.rolled_back ? "true" : "false");
    out += ",\"affects_rules\":" + std::string(hr.affects_rules ? "true" : "false");
    out += ",\"generation\":" + std::to_string(hr.generation);
    out += ",\"pack_id\":" + json_escape(hr.pack_id);
    out += ",\"path\":" + json_escape(hr.pack_root);
    out += ",\"error\":" + json_escape(hr.error);
    out += ",\"deltas\":[";
    for (std::size_t i = 0u; i < hr.deltas.size(); ++i) {
        const auto& d = hr.deltas[i];
        if (i > 0u) {
            out.push_back(',');
        }
        out += "{";
        out += "\"path\":" + json_escape(d.relative_path);
        out += ",\"kind\":" + json_escape(mod_asset_kind_name(d.kind));
        out += ",\"change\":" + json_escape(mod_file_delta_kind_name(d.change));
        out += ",\"old_size\":" + std::to_string(d.old_size);
        out += ",\"new_size\":" + std::to_string(d.new_size);
        out += ",\"old_hash\":" + json_escape(format_fnv1a_hex(d.old_hash));
        out += ",\"new_hash\":" + json_escape(format_fnv1a_hex(d.new_hash));
        out += ",\"affects_rules\":" + std::string(d.affects_rules ? "true" : "false");
        out += "}";
    }
    out += "]}";
    return out;
}

std::string_view backend_kind_name(RenderBackendKind kind) noexcept {
    return kind == RenderBackendKind::opengl_33_core ? "opengl_33_core" : "software_reference";
}

std::string serialize_morph_summary_fields(
    bool active,
    std::uint16_t remaining_frames,
    std::uint16_t total_frames,
    float progress_pct,
    bool original_rules_locked) {
    const bool a = original_rules_locked ? false : active;
    const std::uint16_t rem = original_rules_locked ? 0u : remaining_frames;
    const std::uint16_t tot = original_rules_locked ? 0u : total_frames;
    const double pct = original_rules_locked ? 0.0 : static_cast<double>(progress_pct);
    std::string out = "{\"active\":";
    out += (a ? "true" : "false");
    out += ",\"remaining_frames\":" + std::to_string(rem);
    out += ",\"total_frames\":" + std::to_string(tot);
    out += ",\"progress_pct\":" + format_double(pct);
    out += "}";
    return out;
}

std::string serialize_shader_morph_summary(
    const ShaderUniformMorphSummary& morph,
    bool original_rules_locked) {
    return serialize_morph_summary_fields(
        morph.active, morph.remaining_frames, morph.total_frames, morph.progress_pct, original_rules_locked);
}

std::string serialize_hd2d_camera_morph_summary(
    const Hd2dCameraMorphSummary& morph,
    bool original_rules_locked) {
    return serialize_morph_summary_fields(
        morph.active, morph.remaining_frames, morph.total_frames, morph.progress_pct, original_rules_locked);
}

std::string serialize_ambient_light_rig_preset(
    const AmbientLightRigPreset& rig,
    bool original_rules_locked) {
    const AmbientLightRigPreset r = original_rules_locked
        ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
        : rig;
    std::string out = "{\"id\":";
    out += json_escape(ambient_light_rig_preset_name(r.id));
    out += ",\"floodlight_count\":" + std::to_string(static_cast<unsigned>(r.floodlight_count));
    out += ",\"ambient_r\":" + format_double(r.ambient_r);
    out += ",\"ambient_g\":" + format_double(r.ambient_g);
    out += ",\"ambient_b\":" + format_double(r.ambient_b);
    out += ",\"ambient_intensity\":" + format_double(r.ambient_intensity);
    out += ",\"floodlight_scalar\":" + format_double(r.floodlight_scalar);
    out += ",\"desaturate\":" + format_double(r.desaturate);
    out += ",\"vignette_boost\":" + format_double(r.vignette_boost);
    out += "}";
    return out;
}

std::string serialize_hd2d_camera_spec(
    const RenderPerspectiveCameraSpec& cam,
    bool original_rules_locked) {
    const RenderPerspectiveCameraSpec c =
        original_rules_locked ? RenderPerspectiveCameraSpec{} : sanitize_render_perspective_camera(cam);
    std::string out = "{\"active\":";
    out += (is_hd2d_camera_active(c) ? "true" : "false");
    out += ",\"pitch_tilt_deg\":" + format_double(c.pitch_tilt_deg);
    out += ",\"fov_deg\":" + format_double(c.fov_deg);
    out += ",\"camera_height\":" + format_double(c.camera_height);
    out += ",\"dof_focal_distance\":" + format_double(c.dof_focal_distance);
    out += ",\"dof_strength\":" + format_double(c.dof_strength);
    out += ",\"horizon_fog_density\":" + format_double(c.horizon_fog_density);
    out += ",\"ground_shadow_strength\":" + format_double(c.ground_shadow_strength);
    out += ",\"shadow_softness\":" + format_double(c.shadow_softness);
    out += ",\"ambient_contrast\":" + format_double(c.ambient_contrast);
    out += "}";
    return out;
}

std::string serialize_sprite_rim_spec(
    const RenderSpriteRimSpec& rim,
    bool original_rules_locked) {
    const RenderSpriteRimSpec clean = original_rules_locked
        ? RenderSpriteRimSpec{}
        : sanitize_render_sprite_rim(rim);
    std::string out = "{\"intensity\":" + format_double(clean.intensity);
    out += ",\"thickness_px\":" + format_double(clean.thickness_px);
    out += ",\"r\":" + format_double(clean.r);
    out += ",\"g\":" + format_double(clean.g);
    out += ",\"b\":" + format_double(clean.b);
    out += ",\"angle_deg\":" + format_double(clean.angle_deg);
    out += "}";
    return out;
}

bool sprite_rims_differ(
    const RenderSpriteRimSpec& a,
    const RenderSpriteRimSpec& b) noexcept {
    const RenderSpriteRimSpec ca = sanitize_render_sprite_rim(a);
    const RenderSpriteRimSpec cb = sanitize_render_sprite_rim(b);
    return std::fabs(ca.intensity - cb.intensity) > 0.0001f ||
           std::fabs(ca.thickness_px - cb.thickness_px) > 0.0001f ||
           std::fabs(ca.r - cb.r) > 0.0001f ||
           std::fabs(ca.g - cb.g) > 0.0001f ||
           std::fabs(ca.b - cb.b) > 0.0001f ||
           std::fabs(ca.angle_deg - cb.angle_deg) > 0.0001f;
}

std::string serialize_dof_bloom_spec(
    const RenderDofBloomSpec& dof_bloom,
    bool original_rules_locked) {
    const RenderDofBloomSpec clean = original_rules_locked
        ? RenderDofBloomSpec{}
        : sanitize_render_dof_bloom(dof_bloom);
    std::string out = "{\"active\":";
    out += (is_dof_bloom_active(clean) ? "true" : "false");
    out += ",\"focal_y\":" + format_double(clean.focal_y);
    out += ",\"focal_band\":" + format_double(clean.focal_band);
    out += ",\"bloom_threshold\":" + format_double(clean.bloom_threshold);
    out += ",\"bloom_knee\":" + format_double(clean.bloom_knee);
    out += "}";
    return out;
}

bool dof_blooms_differ(
    const RenderDofBloomSpec& a,
    const RenderDofBloomSpec& b) noexcept {
    const RenderDofBloomSpec ca = sanitize_render_dof_bloom(a);
    const RenderDofBloomSpec cb = sanitize_render_dof_bloom(b);
    return std::fabs(ca.focal_y - cb.focal_y) > 0.0001f ||
           std::fabs(ca.focal_band - cb.focal_band) > 0.0001f ||
           std::fabs(ca.bloom_threshold - cb.bloom_threshold) > 0.0001f ||
           std::fabs(ca.bloom_knee - cb.bloom_knee) > 0.0001f;
}

std::string serialize_color_grade_spec(
    const RenderColorGradeSpec& color_grade,
    bool original_rules_locked) {
    const RenderColorGradeSpec clean = original_rules_locked
        ? RenderColorGradeSpec{}
        : sanitize_render_color_grade(color_grade);
    std::string out = "{\"active\":";
    out += (is_color_grade_active(clean) ? "true" : "false");
    out += ",\"vignette_strength\":" + format_double(clean.vignette_strength);
    out += ",\"shadow_tint_r\":" + format_double(clean.shadow_tint_r);
    out += ",\"shadow_tint_g\":" + format_double(clean.shadow_tint_g);
    out += ",\"shadow_tint_b\":" + format_double(clean.shadow_tint_b);
    out += ",\"saturation\":" + format_double(clean.saturation);
    out += ",\"contrast\":" + format_double(clean.contrast);
    out += "}";
    return out;
}

bool color_grades_differ(
    const RenderColorGradeSpec& a,
    const RenderColorGradeSpec& b) noexcept {
    const RenderColorGradeSpec ca = sanitize_render_color_grade(a);
    const RenderColorGradeSpec cb = sanitize_render_color_grade(b);
    return std::fabs(ca.vignette_strength - cb.vignette_strength) > 0.0001f ||
           std::fabs(ca.shadow_tint_r - cb.shadow_tint_r) > 0.0001f ||
           std::fabs(ca.shadow_tint_g - cb.shadow_tint_g) > 0.0001f ||
           std::fabs(ca.shadow_tint_b - cb.shadow_tint_b) > 0.0001f ||
           std::fabs(ca.saturation - cb.saturation) > 0.0001f ||
           std::fabs(ca.contrast - cb.contrast) > 0.0001f;
}

std::string serialize_atmosphere_spec(
    const RenderAtmosphereSpec& atmosphere,
    bool original_rules_locked) {
    const RenderAtmosphereSpec clean = original_rules_locked
        ? RenderAtmosphereSpec{}
        : sanitize_render_atmosphere(atmosphere);
    std::string out = "{\"active\":";
    out += (is_atmosphere_active(clean) ? "true" : "false");
    out += ",\"sky_horizon_mix\":" + format_double(clean.sky_horizon_mix);
    out += ",\"sun_shaft_intensity\":" + format_double(clean.sun_shaft_intensity);
    out += ",\"sun_azimuth_deg\":" + format_double(clean.sun_azimuth_deg);
    out += ",\"weather_sheen\":" + format_double(clean.weather_sheen);
    out += "}";
    return out;
}

bool atmospheres_differ(
    const RenderAtmosphereSpec& a,
    const RenderAtmosphereSpec& b) noexcept {
    const RenderAtmosphereSpec ca = sanitize_render_atmosphere(a);
    const RenderAtmosphereSpec cb = sanitize_render_atmosphere(b);
    return std::fabs(ca.sky_horizon_mix - cb.sky_horizon_mix) > 0.0001f ||
           std::fabs(ca.sun_shaft_intensity - cb.sun_shaft_intensity) > 0.0001f ||
           std::fabs(ca.sun_azimuth_deg - cb.sun_azimuth_deg) > 0.01f ||
           std::fabs(ca.weather_sheen - cb.weather_sheen) > 0.0001f;
}

std::string_view hd2d_preset_label_for(
    Hd2dCameraPresetId id,
    bool custom,
    bool original_rules_locked) noexcept {
    if (original_rules_locked) {
        return "classic_flat";
    }
    if (custom) {
        return "custom";
    }
    return hd2d_camera_preset_name(id);
}

std::string serialize_telemetry_snapshot_json(
    const SupervisoryTelemetrySnapshot& s,
    bool original_rules_locked,
    std::uint64_t passed_override = 0u,
    std::uint64_t rejected_override = 0u,
    bool use_dry_run_overrides = false,
    const PresentationEcsWorld* external_ecs = nullptr,
    const agy::BossEventRuleDispatcher* external_dispatcher = nullptr) {
    std::string snap = "{";
    snap += "\"frame_index\":" + std::to_string(s.frame_index);
    snap += ",\"fps\":" + format_double(s.fps);
    snap += ",\"match_phase\":" + json_escape(s.match_phase_name);
    snap += ",\"match_phase_id\":" + std::to_string(s.match_phase_id);
    snap += ",\"match_clock\":" + std::to_string(s.match_clock);
    snap += ",\"home_goals\":" + std::to_string(s.home_goals);
    snap += ",\"away_goals\":" + std::to_string(s.away_goals);
    snap += ",\"original_rules_locked\":" + std::string(original_rules_locked ? "true" : "false");
    snap += ",\"active_backend\":" + json_escape(backend_kind_name(s.active_backend));
    snap += ",\"active_shader\":" + json_escape(s.active_shader);
    snap += ",\"arenas\":{\"frame_scratch\":";
    snap += serialize_arena_telemetry(s.frame_scratch.arena);
    snap += ",\"match_persistent\":";
    snap += serialize_arena_telemetry(s.match_persistent);
    snap += ",\"cached_stage_slices\":" + std::to_string(s.cached_stage_slices);
    snap += "}";
    snap += ",\"ecs\":{\"transforms\":" + std::to_string(s.ecs_transforms);
    snap += ",\"point_lights\":" + std::to_string(s.ecs_point_lights);
    snap += ",\"spot_lights\":" + std::to_string(s.ecs_spot_lights);
    snap += ",\"emitters\":" + std::to_string(s.ecs_emitters);
    snap += ",\"particles\":" + std::to_string(s.ecs_particles);
    snap += ",\"boss_auras\":" + std::to_string(s.ecs_boss_auras);
    snap += ",\"shockwave_rings\":" + std::to_string(s.ecs_shockwave_rings);
    snap += "}";
    snap += ",\"profiler\":" + serialize_profiler_telemetry(s.profiler);
    snap += ",\"arena_telemetry\":" + serialize_arena_budget_snapshot(s.arena_telemetry);
    snap += ",\"hot_reload\":" + serialize_hot_reload_status(
        s.hot_reload, passed_override, rejected_override, use_dry_run_overrides);
    snap += ",\"custom_shader\":" + serialize_custom_shader_status(s.custom_shader);
    snap += ",\"recent_sim_events\":" + serialize_sim_events_summary(s.recent_sim_events);
    const agy::BossScriptHooksTelemetry eff_sh = original_rules_locked
        ? agy::BossScriptHooksTelemetry{}
        : ((external_dispatcher != nullptr) ? external_dispatcher->telemetry() : s.script_hooks);
    snap += ",\"script_hooks\":" + serialize_script_hooks_telemetry(eff_sh);
    snap += ",\"rule_diagnostics\":" +
        serialize_rule_diagnostics_telemetry(eff_sh, original_rules_locked);
    snap += ",\"stage_cache\":" + serialize_stage_cache_telemetry(s.stage_cache);
    snap += ",\"weather_blend_pct\":" + format_double(original_rules_locked ? 0.0 : s.weather_blend_pct);
    snap += ",\"tension_scalar\":" + format_double(original_rules_locked ? 1.0 : s.tension_scalar);
    const RenderLayerMask rl = original_rules_locked ? RenderLayerMask{} : s.render_layers;
    snap += ",\"render_layers\":{\"lights\":";
    snap += (rl.lights ? "true" : "false");
    snap += ",\"particles\":";
    snap += (rl.particles ? "true" : "false");
    snap += ",\"shockwaves\":";
    snap += (rl.shockwaves ? "true" : "false");
    snap += ",\"weather\":";
    snap += (rl.weather ? "true" : "false");
    snap += ",\"custom_shader\":";
    snap += (rl.custom_shader ? "true" : "false");
    snap += "}";
    const ShaderUniformTuning st = original_rules_locked
        ? ShaderUniformTuning{}
        : ((external_ecs != nullptr) ? external_ecs->shader_tuning() : s.shader_tuning);
    snap += ",\"shader_uniforms\":{\"bloom_boost\":" + format_double(st.bloom_boost);
    snap += ",\"vignette_strength\":" + format_double(st.vignette_strength);
    snap += ",\"grade_warmth\":" + format_double(st.grade_warmth);
    snap += "}";
    const ShaderUniformMorphSummary sm = original_rules_locked
        ? ShaderUniformMorphSummary{}
        : ((external_ecs != nullptr) ? external_ecs->shader_morph_summary() : s.shader_morph);
    snap += ",\"shader_morph\":" + serialize_shader_morph_summary(sm, original_rules_locked);
    const AmbientLightRigPreset ar = original_rules_locked
        ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
        : ((external_ecs != nullptr) ? external_ecs->ambient_light_rig() : s.ambient_rig);
    snap += ",\"ambient_rig\":" + serialize_ambient_light_rig_preset(ar, original_rules_locked);
    const RenderPerspectiveCameraSpec hd2d = original_rules_locked
        ? RenderPerspectiveCameraSpec{}
        : ((external_ecs != nullptr) ? external_ecs->hd2d_camera() : s.hd2d_camera);
    snap += ",\"hd2d_camera\":" + serialize_hd2d_camera_spec(hd2d, original_rules_locked);
    const std::string_view hd2d_preset_lbl = original_rules_locked
        ? std::string_view("classic_flat")
        : ((external_ecs != nullptr)
               ? external_ecs->hd2d_camera_preset_label()
               : hd2d_preset_label_for(
                     s.hd2d_camera_preset, s.hd2d_camera_preset_custom, false));
    snap += ",\"hd2d_camera_preset\":" + json_escape(hd2d_preset_lbl);
    const Hd2dCameraMorphSummary hd2dm = original_rules_locked
        ? Hd2dCameraMorphSummary{}
        : ((external_ecs != nullptr) ? external_ecs->hd2d_camera_morph_summary() : s.hd2d_camera_morph);
    snap += ",\"hd2d_camera_morph\":" + serialize_hd2d_camera_morph_summary(hd2dm, original_rules_locked);
    const std::uint32_t shadow_cnt =
        (original_rules_locked || hd2d.ground_shadow_strength <= 0.0001f)
            ? 0u
            : ((external_ecs != nullptr && s.hd2d_shadow_count == 0u)
                   ? static_cast<std::uint32_t>(external_ecs->active_hd2d_shadow_count())
                   : s.hd2d_shadow_count);
    snap += ",\"hd2d_shadow_count\":" + std::to_string(shadow_cnt);
    const RenderSpriteRimSpec rim = original_rules_locked
        ? RenderSpriteRimSpec{}
        : ((external_ecs != nullptr) ? external_ecs->sprite_rim() : s.sprite_rim);
    snap += ",\"sprite_rim\":" + serialize_sprite_rim_spec(rim, original_rules_locked);
    const RenderDofBloomSpec db = original_rules_locked
        ? RenderDofBloomSpec{}
        : ((external_ecs != nullptr) ? external_ecs->dof_bloom() : s.dof_bloom);
    snap += ",\"dof_bloom\":" + serialize_dof_bloom_spec(db, original_rules_locked);
    const RenderColorGradeSpec cg = original_rules_locked
        ? RenderColorGradeSpec{}
        : ((external_ecs != nullptr) ? external_ecs->color_grade() : s.color_grade);
    snap += ",\"color_grade\":" + serialize_color_grade_spec(cg, original_rules_locked);
    const RenderAtmosphereSpec at = original_rules_locked
        ? RenderAtmosphereSpec{}
        : ((external_ecs != nullptr) ? external_ecs->atmosphere() : s.atmosphere);
    snap += ",\"atmosphere\":" + serialize_atmosphere_spec(at, original_rules_locked);
    const RenderCameraTrackSpec ct = original_rules_locked
        ? RenderCameraTrackSpec{}
        : ((external_ecs != nullptr) ? external_ecs->camera_track() : s.camera_track);
    const Hd2dCameraTrackPlayer ctp = original_rules_locked
        ? Hd2dCameraTrackPlayer{}
        : ((external_ecs != nullptr) ? external_ecs->camera_track_player() : s.camera_track_player);
    agy::detail::append_camera_track_json(snap, ct, &ctp);
    snap += "}";
    return snap;
}

bool contains_control_chars(std::string_view text) noexcept {
    for (const char ch : text) {
        if (static_cast<unsigned char>(ch) < 0x20u) {
            return true;
        }
    }
    return false;
}

bool read_float_opt(
    const ClassicJsonValue& obj,
    std::string_view key,
    float min_v,
    float max_v,
    float& inout_val) noexcept {
    const ClassicJsonValue* v = obj.find(key);
    if (v == nullptr) {
        return true;
    }
    if (v->type != ClassicJsonType::number || !std::isfinite(v->number_value)) {
        return false;
    }
    const double d = v->number_value;
    if (d < static_cast<double>(min_v) || d > static_cast<double>(max_v)) {
        return false;
    }
    inout_val = static_cast<float>(d);
    return true;
}

bool read_u32_opt(
    const ClassicJsonValue& obj,
    std::string_view key,
    std::uint32_t min_v,
    std::uint32_t max_v,
    std::uint32_t& inout_val) noexcept {
    const ClassicJsonValue* v = obj.find(key);
    if (v == nullptr) {
        return true;
    }
    if (v->type != ClassicJsonType::number || !v->is_integer || v->int_value < 0) {
        return false;
    }
    const std::uint64_t u = static_cast<std::uint64_t>(v->int_value);
    if (u < min_v || u > max_v) {
        return false;
    }
    inout_val = static_cast<std::uint32_t>(u);
    return true;
}

bool read_u64_opt(
    const ClassicJsonValue& obj,
    std::string_view key,
    std::uint64_t min_v,
    std::uint64_t max_v,
    std::uint64_t& inout_val) noexcept {
    const ClassicJsonValue* v = obj.find(key);
    if (v == nullptr) {
        return true;
    }
    if (v->type != ClassicJsonType::number) {
        return false;
    }
    std::uint64_t u = 0u;
    if (v->is_unsigned_integer) {
        u = v->uint_value;
    } else if (v->is_integer && v->int_value >= 0) {
        u = static_cast<std::uint64_t>(v->int_value);
    } else {
        return false;
    }
    if (u < min_v || u > max_v) {
        return false;
    }
    inout_val = u;
    return true;
}

bool read_bool_opt(const ClassicJsonValue& obj, std::string_view key, bool& inout_val) noexcept {
    const ClassicJsonValue* v = obj.find(key);
    if (v == nullptr) {
        return true;
    }
    if (v->type != ClassicJsonType::boolean) {
        return false;
    }
    inout_val = v->bool_value;
    return true;
}

std::string phase_label(FieldSessionPhase phase) {
    switch (phase) {
        case FieldSessionPhase::field: return "field";
        case FieldSessionPhase::player_control: return "player_control";
        case FieldSessionPhase::ball_recovery: return "ball_recovery";
        case FieldSessionPhase::added_time: return "added_time";
        case FieldSessionPhase::period_end: return "period_end";
        case FieldSessionPhase::boundary_restart: return "boundary_restart";
        case FieldSessionPhase::keeper_interaction: return "keeper_interaction";
        case FieldSessionPhase::goal_celebration_pending: return "goal_celebration_pending";
        case FieldSessionPhase::match_result_pending: return "match_result_pending";
        default: return "phase_" + std::to_string(static_cast<unsigned>(phase));
    }
}

struct SupervisoryClientConn {
    NativeSocket sock = kInvalidNativeSocket;
    std::string recv_buf{};
    std::string send_buf{};
    bool subscribed = false;
    std::uint32_t interval_frames = 1u;
    std::uint64_t last_sent_frame = 0u;
    bool has_sent_telemetry = false;
};

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string format_export_replay_fx_json_result(
    const MatchReplayFxRecorder* recorder,
    std::optional<std::uint64_t> since_sequence = std::nullopt,
    std::size_t limit = kReplayFxKeyframeCapacity,
    std::optional<std::uint64_t> min_frame = std::nullopt,
    std::optional<std::uint64_t> max_frame = std::nullopt,
    std::optional<std::uint8_t> kind_reason_mask = std::nullopt) {
    const std::size_t total_buffered =
        recorder != nullptr ? recorder->keyframe_count() : 0u;
    std::size_t returned_count = 0u;
    const std::string exported =
        recorder != nullptr
            ? serialize_replay_fx_keyframes_json_filtered(
                  *recorder,
                  since_sequence,
                  limit,
                  &returned_count,
                  min_frame,
                  max_frame,
                  kind_reason_mask)
            : std::string("{\"schema_version\":1,\"keyframe_count\":0,\"keyframes\":[]}");
    std::string res = "{\"schema_version\":1,\"recorder_attached\":";
    res += (recorder != nullptr ? "true" : "false");
    res += ",\"keyframe_count\":" + std::to_string(returned_count);
    res += ",\"total_buffered\":" + std::to_string(total_buffered);
    res += ",\"replay_fx_capacity\":" + std::to_string(kReplayFxKeyframeCapacity);
    res += ",\"json\":" + json_escape(exported);
    res += "}";
    return res;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string format_list_mod_shaders_result(const HotReloadWatcher* watcher) {
    const bool mod_pack_active =
        (watcher != nullptr && watcher->is_attached());
    std::vector<DiscoveredModShaderEntry> shaders;
    if (mod_pack_active) {
        shaders = discover_validated_mod_shaders(watcher->pack_root());
    }
    std::string res = "{\"mod_pack_active\":";
    res += (mod_pack_active ? "true" : "false");
    res += ",\"shaders\":[";
    for (std::size_t i = 0u; i < shaders.size(); ++i) {
        if (i > 0u) {
            res.push_back(',');
        }
        res += "{\"name\":" + json_escape(shaders[i].name);
        res += ",\"path\":" + json_escape(shaders[i].path);
        res += ",\"valid\":" + std::string(shaders[i].valid ? "true" : "false");
        res += ",\"error\":" + json_escape(shaders[i].error);
        res += "}";
    }
    res += "]}";
    return res;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
bool try_handle_parameterless_clear_rpc(
    const std::string& method,
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count,
    bool& out_dry_run_handled,
    std::string& out_reply) {
    out_dry_run_handled = false;
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        out_reply = make_jsonrpc_error(id_val, kJsonRpcInvalidParams, method + " dry_run must be a boolean");
        return false;
    }
    for (const auto& kv : params.object_value) {
        if (kv.first != "dry_run") {
            if (dry_run || params.find("dry_run") != nullptr) {
                ++dry_run_rejected_count;
            }
            out_reply = make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, method + " does not accept parameter: " + kv.first);
            return false;
        }
    }
    if (dry_run) {
        ++dry_run_passed_count;
        out_dry_run_handled = true;
        out_reply = id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"ok\":true,\"accepted\":false,\"dry_run\":true}")
            : std::string{};
        return true;
    }
    return true;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_set_render_layers_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    const PresentationEcsWorld* external_ecs,
    std::vector<SupervisoryCommand>& pending_commands,
    RenderLayerMask& in_out_mask,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "set_render_layers dry_run must be a boolean");
    }
    auto fail_layers = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    bool has_layer_or_preset = false;
    for (const auto& kv : params.object_value) {
        if (kv.first == "dry_run") {
            continue;
        }
        if (kv.first != "preset" &&
            kv.first != "lights" &&
            kv.first != "particles" &&
            kv.first != "shockwaves" &&
            kv.first != "weather" &&
            kv.first != "custom_shader") {
            return fail_layers("Unknown set_render_layers parameter: " + kv.first);
        }
        has_layer_or_preset = true;
    }
    if (!has_layer_or_preset) {
        return fail_layers("set_render_layers requires preset or at least one layer boolean");
    }
    RenderLayerMask next = in_out_mask;
    if (external_ecs != nullptr && pending_commands.empty()) {
        next = external_ecs->render_layers();
    }
    if (const ClassicJsonValue* preset_val = params.find("preset")) {
        if (preset_val->type != ClassicJsonType::string ||
            !parse_render_layer_preset(preset_val->string_value, next)) {
            return fail_layers(
                "Invalid set_render_layers preset (expected full, lights_only, clean_fx, particles_only)");
        }
    }
    const auto read_layer_opt = [&](std::string_view key, bool& target, std::string& err) -> bool {
        if (const ClassicJsonValue* v = params.find(key)) {
            if (v->type != ClassicJsonType::boolean) {
                err = std::string("set_render_layers ") + std::string(key) + " must be a boolean";
                return false;
            }
            target = v->bool_value;
        }
        return true;
    };
    std::string param_err;
    if (!read_layer_opt("lights", next.lights, param_err) ||
        !read_layer_opt("particles", next.particles, param_err) ||
        !read_layer_opt("shockwaves", next.shockwaves, param_err) ||
        !read_layer_opt("weather", next.weather, param_err) ||
        !read_layer_opt("custom_shader", next.custom_shader, param_err)) {
        return fail_layers(param_err);
    }
    auto format_layers_json = [&next]() {
        std::string ljson = "{\"lights\":";
        ljson += (next.lights ? "true" : "false");
        ljson += ",\"particles\":";
        ljson += (next.particles ? "true" : "false");
        ljson += ",\"shockwaves\":";
        ljson += (next.shockwaves ? "true" : "false");
        ljson += ",\"weather\":";
        ljson += (next.weather ? "true" : "false");
        ljson += ",\"custom_shader\":";
        ljson += (next.custom_shader ? "true" : "false");
        ljson += "}";
        return ljson;
    };
    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(
                  id_val,
                  "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"render_layers\":" +
                      format_layers_json() + "}")
            : std::string{};
    }
    in_out_mask = next;
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_render_layers;
    cmd.render_layers = next;
    pending_commands.push_back(std::move(cmd));
    if (id_val == nullptr) {
        return std::string{};
    }
    return make_jsonrpc_result(id_val, "{\"accepted\":true,\"render_layers\":" + format_layers_json() + "}");
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string format_get_ecs_entity_summary_result(
    const PresentationEcsWorld* external_ecs,
    bool original_rules_locked,
    const SupervisoryCustomShaderStatus& custom_shader,
    const agy::BossEventRuleDispatcher* external_dispatcher,
    const agy::BossScriptHooksTelemetry& latest_script_hooks,
    const HotReloadWatcher* external_watcher,
    const SupervisoryHotReloadStatus& latest_hot_reload,
    const MatchPersistentArena* external_persistent,
    const MatchStageCacheTelemetry& latest_stage_cache,
    const ShaderUniformMorphSummary& latest_shader_morph,
    const AmbientLightRigPreset& latest_ambient_rig,
    const RenderPerspectiveCameraSpec& latest_hd2d_camera,
    Hd2dCameraPresetId latest_hd2d_camera_preset,
    bool latest_hd2d_camera_preset_custom,
    const Hd2dCameraMorphSummary& latest_hd2d_camera_morph,
    std::uint32_t latest_hd2d_shadow_count,
    const RenderSpriteRimSpec& latest_sprite_rim,
    const RenderDofBloomSpec& latest_dof_bloom,
    const RenderColorGradeSpec& latest_color_grade,
    const RenderAtmosphereSpec& latest_atmosphere,
    const RenderCameraTrackSpec& latest_camera_track,
    const Hd2dCameraTrackPlayer& latest_camera_track_player) {
    PresentationEcsEntitySummary summary{};
    std::array<char, 17> digest_hex{};
    if (!original_rules_locked && external_ecs != nullptr) {
        summary = external_ecs->entity_summary(
            custom_shader.active ? std::string_view(custom_shader.path) : std::string_view{},
            custom_shader.active ? custom_shader.source_hash : 0u);
    } else {
        summary.fx_scene_digest = PresentationEcsWorld::baseline_fx_scene_digest();
        if (original_rules_locked && external_ecs != nullptr) {
            summary.transform_count = external_ecs->transforms().size();
        }
    }
    format_fx_scene_digest_hex(summary.fx_scene_digest, digest_hex);

    auto append_attached_id = [](std::string& dst, std::uint8_t pid) {
        if (pid <= 21u) {
            dst += std::to_string(static_cast<unsigned>(pid));
        } else {
            dst += "null";
        }
    };

    std::string res = "{\"ecs_attached\":";
    res += (external_ecs != nullptr ? "true" : "false");
    res += ",\"original_rules_locked\":";
    res += (original_rules_locked ? "true" : "false");

    res += ",\"light_slots\":{";
    res += "\"active_point_lights\":" + std::to_string(summary.active_point_lights);
    res += ",\"max_point_lights\":" + std::to_string(kMaxGpuPointLights);
    res += ",\"active_spot_lights\":" + std::to_string(summary.active_spot_lights);
    res += ",\"max_spot_lights\":" + std::to_string(kMaxGpuSpotLights);
    res += ",\"point_occupancy_pct\":" + format_double(summary.point_light_occupancy_pct);
    res += ",\"spot_occupancy_pct\":" + format_double(summary.spot_light_occupancy_pct);

    res += ",\"point_slots\":[";
    if (!original_rules_locked && external_ecs != nullptr) {
        const auto& pls = external_ecs->point_lights();
        std::size_t emitted = 0u;
        for (std::size_t i = 0u; i < pls.size() && emitted < kMaxGpuPointLights; ++i) {
            if (pls.active[i] == 0u) {
                continue;
            }
            if (emitted > 0u) {
                res.push_back(',');
            }
            res += "{\"entity_id\":" + std::to_string(pls.entities[i]);
            res += ",\"attached_player_id\":";
            append_attached_id(res, pls.attached_player_id[i]);
            res += ",\"intensity\":" + format_double(pls.intensity[i]) + "}";
            ++emitted;
        }
    }
    res += "],\"spot_slots\":[";
    if (!original_rules_locked && external_ecs != nullptr) {
        const auto& sls = external_ecs->spot_lights();
        std::size_t emitted = 0u;
        for (std::size_t i = 0u; i < sls.size() && emitted < kMaxGpuSpotLights; ++i) {
            if (sls.active[i] == 0u) {
                continue;
            }
            if (emitted > 0u) {
                res.push_back(',');
            }
            res += "{\"entity_id\":" + std::to_string(sls.entities[i]);
            res += ",\"attached_player_id\":";
            append_attached_id(res, sls.attached_player_id[i]);
            res += ",\"intensity\":" + format_double(sls.intensity[i]) + "}";
            ++emitted;
        }
    }
    res += "]}";

    res += ",\"emitters\":{";
    res += "\"total_emitters\":" + std::to_string(summary.total_emitters);
    res += ",\"active_emitters\":" + std::to_string(summary.active_emitters);
    res += ",\"player_attached_count\":" + std::to_string(summary.player_attached_emitters);
    res += ",\"unbound_count\":" + std::to_string(summary.unbound_emitters);
    res += ",\"attached_player_ids\":[";
    bool first_pid = true;
    for (std::uint32_t pid = 0u; pid < 22u; ++pid) {
        if ((summary.active_emitter_player_mask & (1u << pid)) != 0u) {
            if (!first_pid) {
                res.push_back(',');
            }
            res += std::to_string(pid);
            first_pid = false;
        }
    }
    res += "]}";

    res += ",\"occupancy_pct\":{";
    res += "\"particles\":" + format_double(summary.particle_occupancy_pct);
    res += ",\"shockwaves\":" + format_double(summary.shockwave_occupancy_pct);
    res += ",\"auras\":" + format_double(summary.aura_occupancy_pct);
    res += ",\"point_lights\":" + format_double(summary.point_light_occupancy_pct);
    res += ",\"spot_lights\":" + format_double(summary.spot_light_occupancy_pct);
    res += "}";

    res += ",\"counts\":{";
    res += "\"transforms\":" + std::to_string(summary.transform_count);
    res += ",\"particles\":" + std::to_string(summary.particle_count);
    res += ",\"shockwaves\":" + std::to_string(summary.shockwave_ring_count);
    res += ",\"auras\":" + std::to_string(summary.active_auras);
    res += ",\"emitters\":" + std::to_string(summary.active_emitters);
    res += "}";

    res += ",\"render_layers\":{";
    res += "\"lights\":" + std::string(summary.render_layers.lights ? "true" : "false");
    res += ",\"particles\":" + std::string(summary.render_layers.particles ? "true" : "false");
    res += ",\"shockwaves\":" + std::string(summary.render_layers.shockwaves ? "true" : "false");
    res += ",\"weather\":" + std::string(summary.render_layers.weather ? "true" : "false");
    res += ",\"custom_shader\":" + std::string(summary.render_layers.custom_shader ? "true" : "false");
    res += "}";

    res += ",\"replay_fx_capacity\":" + std::to_string(kReplayFxKeyframeCapacity);
    res += ",\"fx_scene_digest\":" + json_escape(std::string_view(digest_hex.data()));
    res += ",\"custom_glsl_active\":" + std::string(summary.custom_glsl_active ? "true" : "false");
    res += ",\"weather_preset_id\":" + std::to_string(static_cast<unsigned>(summary.weather_preset_id));
    res += ",\"camera_zoom\":" + format_double(summary.camera_zoom);
    res += ",\"shader_uniforms\":{\"bloom_boost\":" + format_double(summary.shader_tuning.bloom_boost);
    res += ",\"vignette_strength\":" + format_double(summary.shader_tuning.vignette_strength);
    res += ",\"grade_warmth\":" + format_double(summary.shader_tuning.grade_warmth);
    res += "}";
    const ShaderUniformMorphSummary morph_summary = original_rules_locked
        ? ShaderUniformMorphSummary{}
        : ((external_ecs != nullptr) ? external_ecs->shader_morph_summary() : latest_shader_morph);
    res += ",\"shader_morph\":" + serialize_shader_morph_summary(morph_summary, original_rules_locked);
    const AmbientLightRigPreset rig_summary = original_rules_locked
        ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
        : ((external_ecs != nullptr) ? external_ecs->ambient_light_rig() : latest_ambient_rig);
    res += ",\"ambient_rig\":" + serialize_ambient_light_rig_preset(rig_summary, original_rules_locked);
    const RenderPerspectiveCameraSpec hd2d_summary = original_rules_locked
        ? RenderPerspectiveCameraSpec{}
        : ((external_ecs != nullptr) ? external_ecs->hd2d_camera() : latest_hd2d_camera);
    res += ",\"hd2d_camera\":" + serialize_hd2d_camera_spec(hd2d_summary, original_rules_locked);
    const std::string_view hd2d_preset_lbl = original_rules_locked
        ? std::string_view("classic_flat")
        : ((external_ecs != nullptr)
               ? external_ecs->hd2d_camera_preset_label()
               : hd2d_preset_label_for(
                     latest_hd2d_camera_preset, latest_hd2d_camera_preset_custom, false));
    res += ",\"hd2d_camera_preset\":" + json_escape(hd2d_preset_lbl);
    const Hd2dCameraMorphSummary hd2d_morph_summary = original_rules_locked
        ? Hd2dCameraMorphSummary{}
        : ((external_ecs != nullptr) ? external_ecs->hd2d_camera_morph_summary() : latest_hd2d_camera_morph);
    res += ",\"hd2d_camera_morph\":" +
        serialize_hd2d_camera_morph_summary(hd2d_morph_summary, original_rules_locked);
    const std::uint32_t shadow_summary_cnt =
        (original_rules_locked || hd2d_summary.ground_shadow_strength <= 0.0001f)
            ? 0u
            : ((external_ecs != nullptr && latest_hd2d_shadow_count == 0u)
                   ? static_cast<std::uint32_t>(external_ecs->active_hd2d_shadow_count())
                   : latest_hd2d_shadow_count);
    res += ",\"hd2d_shadow_count\":" + std::to_string(shadow_summary_cnt);
    const RenderSpriteRimSpec rim_summary = original_rules_locked
        ? RenderSpriteRimSpec{}
        : ((external_ecs != nullptr) ? external_ecs->sprite_rim() : latest_sprite_rim);
    res += ",\"sprite_rim\":" + serialize_sprite_rim_spec(rim_summary, original_rules_locked);
    const RenderDofBloomSpec db_summary = original_rules_locked
        ? RenderDofBloomSpec{}
        : ((external_ecs != nullptr) ? external_ecs->dof_bloom() : latest_dof_bloom);
    res += ",\"dof_bloom\":" + serialize_dof_bloom_spec(db_summary, original_rules_locked);
    const RenderColorGradeSpec cg_summary = original_rules_locked
        ? RenderColorGradeSpec{}
        : ((external_ecs != nullptr) ? external_ecs->color_grade() : latest_color_grade);
    res += ",\"color_grade\":" + serialize_color_grade_spec(cg_summary, original_rules_locked);
    const RenderAtmosphereSpec at_summary = original_rules_locked
        ? RenderAtmosphereSpec{}
        : ((external_ecs != nullptr) ? external_ecs->atmosphere() : latest_atmosphere);
    res += ",\"atmosphere\":" + serialize_atmosphere_spec(at_summary, original_rules_locked);
    const RenderCameraTrackSpec ct_summary = original_rules_locked
        ? RenderCameraTrackSpec{}
        : ((external_ecs != nullptr) ? external_ecs->camera_track() : latest_camera_track);
    const Hd2dCameraTrackPlayer ctp_summary = original_rules_locked
        ? Hd2dCameraTrackPlayer{}
        : ((external_ecs != nullptr) ? external_ecs->camera_track_player() : latest_camera_track_player);
    agy::detail::append_camera_track_json(res, ct_summary, &ctp_summary);
    const agy::BossScriptHooksTelemetry sh_summary = original_rules_locked
        ? agy::BossScriptHooksTelemetry{}
        : ((external_dispatcher != nullptr) ? external_dispatcher->telemetry() : latest_script_hooks);
    res += ",\"script_hooks\":" + serialize_script_hooks_telemetry(sh_summary);
    res += ",\"rule_diagnostics\":" +
        serialize_rule_diagnostics_telemetry(sh_summary, original_rules_locked);
    const MatchStageCacheTelemetry sc_summary =
        (external_persistent != nullptr) ? external_persistent->stage_cache_telemetry() : latest_stage_cache;
    res += ",\"stage_cache\":" + serialize_stage_cache_telemetry(sc_summary);
    SupervisoryHotReloadStatus hr_summary = latest_hot_reload;
    if (external_watcher != nullptr) {
        const HotReloadStatus st = external_watcher->status();
        hr_summary.attached = st.attached;
        hr_summary.pack_id = st.pack_id;
        hr_summary.generation = st.generation;
        hr_summary.rollback_count = st.rollback_count;
        hr_summary.dry_run_passed_count = st.dry_run_passed_count;
        hr_summary.dry_run_rejected_count = st.dry_run_rejected_count;
        hr_summary.poll_count = st.poll_count;
        hr_summary.reload_count = st.reload_count;
        hr_summary.last_error = st.last_error;
    }
    res += ",\"hot_reload\":" + serialize_hot_reload_status(hr_summary);
    res += "}";
    return res;
}

inline bool float_differs(float a, float b) noexcept {
    if (!std::isfinite(a) || !std::isfinite(b)) {
        return true;
    }
    return std::fabs(a - b) > 1e-4f;
}

bool validate_scene_custom_shader(
    agy::BossEventPackSceneSummary& summary,
    const HotReloadWatcher* external_watcher,
    std::string& out_error) {
    out_error.clear();
    if (!summary.has_custom_shader || !summary.custom_shader_active) {
        return true;
    }
    if (summary.custom_shader_source.empty() && !summary.custom_shader_name.empty()) {
        if (external_watcher == nullptr || !external_watcher->is_attached()) {
            out_error = "No active mod pack attached for scene custom_shader shader_name lookup";
            return false;
        }
        std::string lookup_err;
        if (!load_validated_mod_shader_by_name(
                external_watcher->pack_root(),
                summary.custom_shader_name,
                summary.custom_shader_path,
                summary.custom_shader_source,
                lookup_err)) {
            out_error = lookup_err;
            return false;
        }
    }
    if (summary.custom_shader_source.empty()) {
        if (summary.custom_shader_path.empty()) {
            out_error = "scene custom_shader requires source, path, or shader_name";
            return false;
        }
        std::error_code fs_ec;
        const std::filesystem::path fs_path(summary.custom_shader_path);
        if (!std::filesystem::is_regular_file(fs_path, fs_ec)) {
            out_error = "Scene custom shader file does not exist: " + summary.custom_shader_path;
            return false;
        }
        const auto sz = std::filesystem::file_size(fs_path, fs_ec);
        if (fs_ec || sz == 0u || sz > 65536u) {
            out_error = "Scene custom shader file size must be 1..65536 bytes";
            return false;
        }
        std::ifstream in(fs_path, std::ios::binary);
        if (!in.is_open()) {
            out_error = "Failed to open scene custom shader file: " + summary.custom_shader_path;
            return false;
        }
        summary.custom_shader_source.assign(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());
    }
    std::string sandbox_err;
    if (!validate_sandboxed_glsl_330_fragment_shader(
            summary.custom_shader_source, sandbox_err)) {
        out_error = sandbox_err;
        return false;
    }
    if (summary.custom_shader_path.empty()) {
        summary.custom_shader_path = "<inline>";
    }
    summary.custom_shader_source_hash = fnv1a_64_bytes(summary.custom_shader_source);
    return true;
}

bool float_differs(float a, float b) noexcept;

inline bool hd2d_cameras_differ(
    const RenderPerspectiveCameraSpec& a,
    const RenderPerspectiveCameraSpec& b) noexcept {
    return (is_hd2d_camera_active(a) != is_hd2d_camera_active(b)) ||
           float_differs(a.pitch_tilt_deg, b.pitch_tilt_deg) ||
           float_differs(a.fov_deg, b.fov_deg) ||
           float_differs(a.camera_height, b.camera_height) ||
           float_differs(a.dof_focal_distance, b.dof_focal_distance) ||
           float_differs(a.dof_strength, b.dof_strength) ||
           float_differs(a.horizon_fog_density, b.horizon_fog_density) ||
           float_differs(a.ground_shadow_strength, b.ground_shadow_strength) ||
           float_differs(a.shadow_softness, b.shadow_softness) ||
           float_differs(a.ambient_contrast, b.ambient_contrast);
}

bool rules_differ(
    const agy::BossEventRuleDispatcher& live_disp,
    const std::array<agy::BossEventRule, agy::kMaxBossEventRules>& cand_rules,
    std::size_t cand_count) noexcept {
    if (live_disp.rule_count() != cand_count) {
        return true;
    }
    const auto& lr = live_disp.rules();
    for (std::size_t i = 0u; i < cand_count; ++i) {
        const agy::BossEventRule& a = lr[i];
        const agy::BossEventRule& b = cand_rules[i];
        if (a.event_kind != b.event_kind ||
            a.min_intensity_x100 != b.min_intensity_x100 ||
            a.cooldown_frames != b.cooldown_frames ||
            a.once_per_half != b.once_per_half ||
            a.archetype != b.archetype ||
            a.weather_override != b.weather_override ||
            float_differs(a.camera_trauma_boost, b.camera_trauma_boost) ||
            a.enabled != b.enabled ||
            std::string_view(a.emitter_id.data()) != std::string_view(b.emitter_id.data()) ||
            std::string_view(a.id.data()) != std::string_view(b.id.data()) ||
            a.min_clock != b.min_clock ||
            a.max_clock != b.max_clock ||
            a.min_score_diff != b.min_score_diff ||
            a.max_score_diff != b.max_score_diff ||
            std::string_view(a.required_zone.data()) != std::string_view(b.required_zone.data()) ||
            a.priority != b.priority ||
            a.morph_frames != b.morph_frames ||
            a.hd2d_morph_frames != b.hd2d_morph_frames ||
            a.has_ambient_rig != b.has_ambient_rig ||
            (a.has_ambient_rig && a.ambient_rig_override != b.ambient_rig_override) ||
            a.has_shader_uniforms != b.has_shader_uniforms ||
            (a.has_shader_uniforms &&
             (float_differs(a.shader_uniforms.bloom_boost, b.shader_uniforms.bloom_boost) ||
              float_differs(a.shader_uniforms.vignette_strength, b.shader_uniforms.vignette_strength) ||
              float_differs(a.shader_uniforms.grade_warmth, b.shader_uniforms.grade_warmth))) ||
            a.has_hd2d_preset != b.has_hd2d_preset ||
            (a.has_hd2d_preset && a.hd2d_camera_preset != b.hd2d_camera_preset) ||
            a.has_hd2d_camera != b.has_hd2d_camera ||
            (a.has_hd2d_camera && hd2d_cameras_differ(a.hd2d_camera, b.hd2d_camera)) ||
            a.has_sprite_rim != b.has_sprite_rim ||
            (a.has_sprite_rim &&
             sprite_rims_differ(unpack_sprite_rim(a.sprite_rim), unpack_sprite_rim(b.sprite_rim))) ||
            a.has_camera_track_beat != b.has_camera_track_beat ||
            (a.has_camera_track_beat &&
             (a.camera_track_beat != b.camera_track_beat ||
              a.camera_track_loop != b.camera_track_loop ||
              a.camera_track_blend_frames != b.camera_track_blend_frames ||
              a.has_camera_track_priority != b.has_camera_track_priority ||
              (a.has_camera_track_priority && a.camera_track_priority != b.camera_track_priority)))) {
            return true;
        }
    }
    return false;
}

bool emitters_differ(
    const ParticleEmitterProfileTable& a,
    const ParticleEmitterProfileTable& b) noexcept {
    if (a.count != b.count) {
        return true;
    }
    for (std::size_t i = 0u; i < a.count; ++i) {
        const ParticleEmitterProfile& pa = a.profiles[i];
        const ParticleEmitterProfile& pb = b.profiles[i];
        if (std::string_view(pa.id.data()) != std::string_view(pb.id.data()) ||
            float_differs(pa.emit_rate, pb.emit_rate) ||
            pa.burst_count != pb.burst_count ||
            float_differs(pa.speed_min, pb.speed_min) ||
            float_differs(pa.speed_max, pb.speed_max) ||
            float_differs(pa.spread_half_angle_rad, pb.spread_half_angle_rad) ||
            float_differs(pa.gravity, pb.gravity) ||
            pa.lifetime_frames != pb.lifetime_frames ||
            float_differs(pa.size_px, pb.size_px) ||
            pa.color_start_rgba != pb.color_start_rgba ||
            pa.color_end_rgba != pb.color_end_rgba ||
            pa.additive != pb.additive) {
            return true;
        }
    }
    return false;
}

bool zones_differ(
    const agy::PitchTriggerZoneTable& a,
    const agy::PitchTriggerZoneTable& b) noexcept {
    if (a.count != b.count) {
        return true;
    }
    for (std::size_t i = 0u; i < a.count; ++i) {
        const agy::PitchTriggerZone& za = a.zones[i];
        const agy::PitchTriggerZone& zb = b.zones[i];
        if (std::string_view(za.id.data()) != std::string_view(zb.id.data()) ||
            za.min_x != zb.min_x ||
            za.max_x != zb.max_x ||
            za.min_y != zb.min_y ||
            za.max_y != zb.max_y ||
            za.require_possession != zb.require_possession ||
            za.cooldown_frames != zb.cooldown_frames ||
            za.archetype != zb.archetype ||
            std::string_view(za.emitter_id.data()) != std::string_view(zb.emitter_id.data()) ||
            za.enabled != zb.enabled ||
            za.priority != zb.priority ||
            za.morph_frames != zb.morph_frames ||
            za.hd2d_morph_frames != zb.hd2d_morph_frames ||
            za.has_ambient_rig != zb.has_ambient_rig ||
            (za.has_ambient_rig && za.ambient_rig_override != zb.ambient_rig_override) ||
            za.has_shader_uniforms != zb.has_shader_uniforms ||
            (za.has_shader_uniforms &&
             (float_differs(za.shader_uniforms.bloom_boost, zb.shader_uniforms.bloom_boost) ||
              float_differs(za.shader_uniforms.vignette_strength, zb.shader_uniforms.vignette_strength) ||
              float_differs(za.shader_uniforms.grade_warmth, zb.shader_uniforms.grade_warmth))) ||
            za.has_hd2d_preset != zb.has_hd2d_preset ||
            (za.has_hd2d_preset && za.hd2d_camera_preset != zb.hd2d_camera_preset) ||
            za.has_hd2d_camera != zb.has_hd2d_camera ||
            (za.has_hd2d_camera && hd2d_cameras_differ(za.hd2d_camera, zb.hd2d_camera)) ||
            za.has_sprite_rim != zb.has_sprite_rim ||
            (za.has_sprite_rim &&
             sprite_rims_differ(unpack_sprite_rim(za.sprite_rim), unpack_sprite_rim(zb.sprite_rim)))) {
            return true;
        }
    }
    return false;
}

bool lighting_schedules_differ(
    const LightingSchedule& a,
    const LightingSchedule& b) noexcept {
    if (a.enabled != b.enabled || a.count != b.count) {
        return true;
    }
    for (std::size_t i = 0u; i < a.count; ++i) {
        const LightingKeyframe& ka = a.keyframes[i];
        const LightingKeyframe& kb = b.keyframes[i];
        if (float_differs(ka.progress_pct, kb.progress_pct) ||
            float_differs(ka.ambient_r, kb.ambient_r) ||
            float_differs(ka.ambient_g, kb.ambient_g) ||
            float_differs(ka.ambient_b, kb.ambient_b) ||
            float_differs(ka.ambient_intensity, kb.ambient_intensity) ||
            float_differs(ka.floodlight_scalar, kb.floodlight_scalar) ||
            float_differs(ka.weather_tint_weight, kb.weather_tint_weight)) {
            return true;
        }
    }
    return false;
}

bool lights_differ(
    const PresentationEcsWorld& a,
    const PresentationEcsWorld& b) noexcept {
    if (a.point_lights().size() != b.point_lights().size() ||
        a.spot_lights().size() != b.spot_lights().size()) {
        return true;
    }
    for (const EntityId eid : a.point_lights().entities) {
        const auto pa = a.point_lights().read(eid);
        const auto pb = b.point_lights().read(eid);
        const auto ta = a.transforms().read(eid);
        const auto tb = b.transforms().read(eid);
        if (!pa.has_value() || !pb.has_value() || !ta.has_value() || !tb.has_value()) {
            return true;
        }
        if (float_differs(ta->x, tb->x) || float_differs(ta->y, tb->y) ||
            float_differs(pa->offset_x, pb->offset_x) ||
            float_differs(pa->offset_y, pb->offset_y) ||
            float_differs(pa->radius, pb->radius) ||
            float_differs(pa->intensity, pb->intensity) ||
            float_differs(pa->r, pb->r) ||
            float_differs(pa->g, pb->g) ||
            float_differs(pa->b, pb->b) ||
            pa->active != pb->active ||
            pa->attached_player_id != pb->attached_player_id) {
            return true;
        }
    }
    for (const EntityId eid : a.spot_lights().entities) {
        const auto sa = a.spot_lights().read(eid);
        const auto sb = b.spot_lights().read(eid);
        const auto ta = a.transforms().read(eid);
        const auto tb = b.transforms().read(eid);
        if (!sa.has_value() || !sb.has_value() || !ta.has_value() || !tb.has_value()) {
            return true;
        }
        if (float_differs(ta->x, tb->x) || float_differs(ta->y, tb->y) ||
            float_differs(sa->offset_x, sb->offset_x) ||
            float_differs(sa->offset_y, sb->offset_y) ||
            float_differs(sa->direction_rad, sb->direction_rad) ||
            float_differs(sa->cone_half_angle_rad, sb->cone_half_angle_rad) ||
            float_differs(sa->softness, sb->softness) ||
            float_differs(sa->range, sb->range) ||
            float_differs(sa->intensity, sb->intensity) ||
            float_differs(sa->r, sb->r) ||
            float_differs(sa->g, sb->g) ||
            float_differs(sa->b, sb->b) ||
            sa->active != sb->active ||
            sa->attached_player_id != sb->attached_player_id) {
            return true;
        }
    }
    return false;
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_import_fx_scene_json_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    const HotReloadWatcher* external_watcher,
    SupervisoryCustomShaderStatus& custom_status,
    RenderLayerMask& latest_render_layers,
    ShaderUniformTuning& latest_shader_tuning,
    RenderPerspectiveCameraSpec& latest_hd2d_camera,
    Hd2dCameraPresetId& latest_hd2d_camera_preset,
    bool& latest_hd2d_camera_preset_custom,
    RenderSpriteRimSpec& latest_sprite_rim,
    RenderDofBloomSpec& latest_dof_bloom,
    RenderColorGradeSpec& latest_color_grade,
    RenderAtmosphereSpec& latest_atmosphere,
    RenderCameraTrackSpec& latest_camera_track,
    Hd2dCameraTrackPlayer& latest_camera_track_player,
    std::string& latest_look_bundle_name,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    for (const auto& kv : params.object_value) {
        if (kv.first != "json" && kv.first != "dry_run") {
            if (params.find("dry_run") != nullptr) {
                ++dry_run_rejected_count;
            }
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "Unknown import_fx_scene_json parameter: " + kv.first);
        }
    }
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "import_fx_scene_json dry_run must be a boolean");
    }
    const ClassicJsonValue* json_val = params.find("json");
    if (json_val == nullptr || json_val->type != ClassicJsonType::string ||
        json_val->string_value.empty() ||
        json_val->string_value.size() > 65536u) {
        if (dry_run) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(
            id_val,
            kJsonRpcInvalidParams,
            "import_fx_scene_json requires non-empty 'json' string <= 64 KiB");
    }
    auto payload = std::make_shared<SupervisorySceneImportPayload>();
    std::string parse_err;
    if (!agy::parse_boss_event_rules_json(
            json_val->string_value,
            payload->rules,
            payload->rule_count,
            &payload->lighting_schedule,
            &payload->particle_emitters,
            &payload->pitch_zones,
            &payload->summary,
            parse_err)) {
        if (dry_run) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(
            id_val,
            kJsonRpcInvalidParams,
            parse_err.empty() ? "Invalid boss_events JSON payload" : parse_err);
    }

    std::string shader_err;
    if (!validate_scene_custom_shader(payload->summary, external_watcher, shader_err)) {
        if (dry_run) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, shader_err);
    }

    if (dry_run) {
        ++dry_run_passed_count;
        if (id_val == nullptr) {
            return std::string{};
        }
        std::string res = "{\"ok\":true,\"accepted\":false,\"dry_run\":true";
        res += ",\"rules_count\":" + std::to_string(payload->rule_count);
        res += ",\"pitch_zones_count\":" + std::to_string(payload->pitch_zones.count);
        res += ",\"emitters_count\":" + std::to_string(payload->particle_emitters.count);
        res += ",\"keyframes_count\":" + std::to_string(payload->lighting_schedule.count);
        res += ",\"would_apply_lights\":" + std::to_string(payload->summary.lights.size());
        res += ",\"lights_count\":" + std::to_string(payload->summary.lights.size());
        res += ",\"shader_valid\":true";
        res += "}";
        return make_jsonrpc_result(id_val, res);
    }

    if (payload->summary.has_custom_shader) {
        if (payload->summary.custom_shader_active) {
            custom_status.active = true;
            custom_status.path = payload->summary.custom_shader_path;
            custom_status.source_hash = payload->summary.custom_shader_source_hash;
            custom_status.validation_ok = true;
            custom_status.last_error.clear();
        } else {
            custom_status.active = false;
            custom_status.path.clear();
            custom_status.source_hash = 0u;
            custom_status.validation_ok = true;
            custom_status.last_error.clear();
        }
    }
    if (payload->summary.has_render_layers) {
        latest_render_layers = payload->summary.render_layers;
    }
    if (payload->summary.has_shader_uniforms) {
        latest_shader_tuning = payload->summary.shader_uniforms;
    }
    if (payload->summary.has_hd2d_camera) {
        latest_hd2d_camera = payload->summary.hd2d_camera;
        latest_hd2d_camera_preset_custom =
            !infer_hd2d_camera_preset(latest_hd2d_camera, latest_hd2d_camera_preset);
    } else if (payload->summary.has_hd2d_camera_preset) {
        latest_hd2d_camera_preset = payload->summary.hd2d_camera_preset;
        latest_hd2d_camera_preset_custom = payload->summary.hd2d_camera_preset_custom;
    }
    if (payload->summary.has_sprite_rim) {
        latest_sprite_rim = payload->summary.sprite_rim;
    } else {
        latest_sprite_rim = RenderSpriteRimSpec{};
    }
    if (payload->summary.has_dof_bloom) {
        latest_dof_bloom = payload->summary.dof_bloom;
    } else if (payload->summary.has_hd2d_camera ||
               payload->summary.has_look_bundle ||
               payload->summary.has_sprite_rim) {
        latest_dof_bloom = RenderDofBloomSpec{};
    }
    if (payload->summary.has_color_grade) {
        latest_color_grade = payload->summary.color_grade;
    } else if (payload->summary.has_hd2d_camera ||
               payload->summary.has_look_bundle ||
               payload->summary.has_sprite_rim ||
               payload->summary.has_dof_bloom) {
        latest_color_grade = RenderColorGradeSpec{};
    }
    if (payload->summary.has_atmosphere) {
        latest_atmosphere = payload->summary.atmosphere;
    } else if (payload->summary.has_hd2d_camera ||
               payload->summary.has_look_bundle ||
               payload->summary.has_sprite_rim ||
               payload->summary.has_dof_bloom ||
               payload->summary.has_color_grade) {
        latest_atmosphere = RenderAtmosphereSpec{};
    }
    if (payload->summary.has_look_bundle &&
        !payload->summary.look_bundle_name.empty() &&
        payload->summary.look_bundle_name != "classic_flat") {
        latest_look_bundle_name = payload->summary.look_bundle_name;
    } else {
        latest_look_bundle_name.clear();
    }
    if (payload->summary.has_camera_track) {
        latest_camera_track = payload->summary.camera_track;
        latest_camera_track_player = Hd2dCameraTrackPlayer{};
        const std::uint32_t sf = payload->summary.has_camera_track_seek
            ? payload->summary.camera_track_seek_frame
            : 0u;
        const std::uint32_t max_f = latest_camera_track.total_frames;
        const std::uint32_t nf = (latest_camera_track.loop && max_f > 0u)
            ? (sf % max_f)
            : (sf >= max_f ? max_f : sf);
        latest_camera_track_player.beat_id = latest_camera_track.beat_id;
        latest_camera_track_player.custom = latest_camera_track.custom;
        latest_camera_track_player.loop = latest_camera_track.loop;
        latest_camera_track_player.keyframe_count = latest_camera_track.keyframe_count;
        latest_camera_track_player.total_frames = max_f;
        latest_camera_track_player.current_frame = nf;
        latest_camera_track_player.elapsed_frames = sf;
        latest_camera_track_player.triggered_by_boss = payload->summary.camera_track_triggered_by_boss;
        latest_camera_track_player.active_priority = payload->summary.camera_track_priority;
        latest_camera_track_player.blend_frames_total = payload->summary.camera_track_blend_frames;
        latest_camera_track_player.blend_frames_remaining =
            (sf < payload->summary.camera_track_blend_frames)
                ? static_cast<std::uint16_t>(payload->summary.camera_track_blend_frames - sf)
                : 0u;
        const std::size_t trn = (std::min)(
            payload->summary.camera_track_triggered_rule_id.size(),
            latest_camera_track_player.triggered_rule_id.size() - 1u);
        for (std::size_t ti = 0u; ti < trn; ++ti) {
            latest_camera_track_player.triggered_rule_id[ti] =
                payload->summary.camera_track_triggered_rule_id[ti];
        }
        latest_camera_track_player.triggered_rule_id[trn] = '\0';
        latest_camera_track_player.finished = (!latest_camera_track.loop && sf >= max_f && latest_camera_track.keyframe_count > 0u);
        latest_camera_track_player.active = (latest_camera_track.keyframe_count > 0u && !latest_camera_track_player.finished);
        if (latest_camera_track.keyframe_count > 0u) {
            latest_hd2d_camera = evaluate_camera_track_at_frame(latest_camera_track, nf);
            latest_hd2d_camera_preset_custom =
                !infer_hd2d_camera_preset(latest_hd2d_camera, latest_hd2d_camera_preset);
        }
    } else if (payload->summary.has_hd2d_camera ||
               payload->summary.has_hd2d_camera_preset ||
               payload->summary.has_look_bundle) {
        latest_camera_track = RenderCameraTrackSpec{};
        latest_camera_track_player = Hd2dCameraTrackPlayer{};
    }

    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::import_fx_scene;
    cmd.scene_import = payload;
    pending_commands.push_back(std::move(cmd));

    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"accepted\":true";
    res += ",\"rules_count\":" + std::to_string(payload->rule_count);
    res += ",\"pitch_zones_count\":" + std::to_string(payload->pitch_zones.count);
    res += ",\"emitters_count\":" + std::to_string(payload->particle_emitters.count);
    res += ",\"keyframes_count\":" + std::to_string(payload->lighting_schedule.count);
    res += ",\"lights_count\":" + std::to_string(payload->summary.lights.size());
    res += "}";
    return make_jsonrpc_result(id_val, res);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_set_custom_shader_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    const HotReloadWatcher* external_watcher,
    SupervisoryCustomShaderStatus& custom_status,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    for (const auto& kv : params.object_value) {
        if (kv.first != "source" && kv.first != "path" &&
            kv.first != "shader_name" && kv.first != "dry_run") {
            const std::string err_msg = "Unknown set_custom_shader parameter: " + kv.first;
            if (params.find("dry_run") == nullptr) {
                ++custom_status.rollback_count;
                custom_status.validation_ok = false;
                custom_status.last_error = err_msg;
            } else {
                ++dry_run_rejected_count;
            }
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, err_msg);
        }
    }
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "set_custom_shader dry_run must be a boolean");
    }

    auto fail_shader = [&](const std::string& msg) {
        if (!dry_run) {
            ++custom_status.rollback_count;
            custom_status.validation_ok = false;
            custom_status.last_error = msg;
        } else {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };

    std::string shader_path;
    std::string shader_source;
    std::string shader_name;
    if (const ClassicJsonValue* name_val = params.find("shader_name")) {
        if (name_val->type != ClassicJsonType::string ||
            name_val->string_value.empty() ||
            contains_control_chars(name_val->string_value)) {
            return fail_shader("Invalid custom shader_name");
        }
        shader_name = name_val->string_value;
    }
    if (const ClassicJsonValue* path_val = params.find("path")) {
        if (path_val->type != ClassicJsonType::string ||
            path_val->string_value.empty() ||
            contains_control_chars(path_val->string_value)) {
            return fail_shader("Invalid custom shader path");
        }
        shader_path = path_val->string_value;
    }
    if (const ClassicJsonValue* src_val = params.find("source")) {
        if (src_val->type != ClassicJsonType::string || src_val->string_value.empty()) {
            return fail_shader("Custom shader source must be a non-empty string");
        }
        shader_source = src_val->string_value;
    }

    if (shader_source.empty() && !shader_name.empty()) {
        if (external_watcher == nullptr || !external_watcher->is_attached()) {
            return fail_shader("No active mod pack attached for shader_name lookup");
        }
        std::string lookup_err;
        if (!load_validated_mod_shader_by_name(
                external_watcher->pack_root(),
                shader_name,
                shader_path,
                shader_source,
                lookup_err)) {
            return fail_shader(lookup_err);
        }
    }

    if (shader_source.empty()) {
        if (shader_path.empty()) {
            return fail_shader("set_custom_shader requires source, path, or shader_name");
        }
        std::error_code fs_ec;
        const std::filesystem::path fs_path(shader_path);
        if (!std::filesystem::is_regular_file(fs_path, fs_ec)) {
            return fail_shader("Custom shader file does not exist: " + shader_path);
        }
        const auto sz = std::filesystem::file_size(fs_path, fs_ec);
        if (fs_ec || sz == 0u || sz > 65536u) {
            return fail_shader("Custom shader file size must be 1..65536 bytes");
        }
        std::ifstream in(fs_path, std::ios::binary);
        if (!in.is_open()) {
            return fail_shader("Failed to open custom shader file: " + shader_path);
        }
        shader_source.assign(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());
    }
    std::string sandbox_err;
    if (!validate_sandboxed_glsl_330_fragment_shader(shader_source, sandbox_err)) {
        return fail_shader(sandbox_err);
    }
    const std::string display_path = shader_path.empty() ? std::string("<inline>") : shader_path;
    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(
                  id_val,
                  "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"validation_ok\":true,\"shader_valid\":true,\"path\":" +
                      json_escape(display_path) + "}")
            : std::string{};
    }
    const std::uint64_t src_hash = fnv1a_64_bytes(shader_source);
    custom_status.active = true;
    custom_status.path = display_path;
    custom_status.source_hash = src_hash;
    custom_status.validation_ok = true;
    custom_status.last_error.clear();

    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_custom_shader;
    cmd.custom_shader.source = std::move(shader_source);
    cmd.custom_shader.path = display_path;
    cmd.custom_shader.source_hash = src_hash;
    pending_commands.push_back(std::move(cmd));
    return id_val != nullptr
        ? make_jsonrpc_result(
              id_val,
              "{\"accepted\":true,\"validation_ok\":true,\"path\":" + json_escape(display_path) + "}")
        : std::string{};
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_spot_light_rpc(
    const std::string& method,
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, method + " dry_run must be a boolean");
    }
    auto fail_spot = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    for (const auto& kv : params.object_value) {
        if (kv.first != "entity_id" &&
            kv.first != "x" &&
            kv.first != "y" &&
            kv.first != "direction_rad" &&
            kv.first != "cone_half_angle_rad" &&
            kv.first != "softness" &&
            kv.first != "range" &&
            kv.first != "intensity" &&
            kv.first != "r" &&
            kv.first != "g" &&
            kv.first != "b" &&
            kv.first != "active" &&
            kv.first != "dry_run") {
            return fail_spot("Unknown " + method + " parameter: " + kv.first);
        }
    }
    SupervisorySpotLightCommand sl{};
    std::uint32_t entity_id = kDynamicFxEntityBase;
    if (!read_u32_opt(params, "entity_id", 1u, 0x7FFFFFFFu, entity_id) ||
        !read_float_opt(params, "x", -4096.0f, 4096.0f, sl.x) ||
        !read_float_opt(params, "y", -4096.0f, 4096.0f, sl.y) ||
        !read_float_opt(params, "direction_rad", -6.2831853f, 6.2831853f, sl.light.direction_rad) ||
        !read_float_opt(params, "cone_half_angle_rad", 0.02f, 1.55f, sl.light.cone_half_angle_rad) ||
        !read_float_opt(params, "softness", 0.0f, 1.0f, sl.light.softness) ||
        !read_float_opt(params, "range", 1.0f, 2048.0f, sl.light.range) ||
        !read_float_opt(params, "intensity", 0.0f, 8.0f, sl.light.intensity) ||
        !read_float_opt(params, "r", 0.0f, 4.0f, sl.light.r) ||
        !read_float_opt(params, "g", 0.0f, 4.0f, sl.light.g) ||
        !read_float_opt(params, "b", 0.0f, 4.0f, sl.light.b) ||
        !read_bool_opt(params, "active", sl.light.active)) {
        return fail_spot("Invalid SpotLight2D parameters");
    }
    sl.entity_id = entity_id;
    if (dry_run) {
        ++dry_run_passed_count;
        if (id_val == nullptr) {
            return std::string{};
        }
        std::string res = "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"entity_id\":";
        res += std::to_string(sl.entity_id);
        res += ",\"x\":" + format_double(sl.x);
        res += ",\"y\":" + format_double(sl.y);
        res += ",\"intensity\":" + format_double(sl.light.intensity);
        res += "}";
        return make_jsonrpc_result(id_val, res);
    }
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::spawn_spot_light;
    cmd.spot_light = sl;
    pending_commands.push_back(std::move(cmd));
    return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_weather_rpc(
    const std::string& method,
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, method + " dry_run must be a boolean");
    }
    auto fail_weather = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    for (const auto& kv : params.object_value) {
        if (kv.first != "weather" && kv.first != "intensity" && kv.first != "dry_run") {
            return fail_weather("Unknown " + method + " parameter: " + kv.first);
        }
    }
    const ClassicJsonValue* kind_val = params.find("weather");
    if (kind_val == nullptr || kind_val->type != ClassicJsonType::string) {
        return fail_weather("Missing weather string");
    }
    StadiumWeatherKind kind = StadiumWeatherKind::clear;
    if (!parse_stadium_weather_kind(kind_val->string_value, kind)) {
        return fail_weather(
            "Unsupported weather (expected clear|stadium_rain|dusk_floodlights|golden_overdrive|stadium_snow|dusk_sunset|night_championship|fog_derby)");
    }
    float intensity = 1.0f;
    if (!read_float_opt(params, "intensity", 0.0f, 1.0f, intensity)) {
        return fail_weather("Invalid weather intensity (0..1)");
    }
    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(
                  id_val,
                  "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"weather\":" +
                      json_escape(stadium_weather_kind_name(kind)) +
                      ",\"intensity\":" + format_double(intensity) + "}")
            : std::string{};
    }
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::trigger_weather;
    cmd.weather = SupervisoryWeatherCommand{kind, intensity};
    pending_commands.push_back(std::move(cmd));
    return id_val != nullptr
        ? make_jsonrpc_result(
              id_val,
              "{\"accepted\":true,\"weather\":" + json_escape(stadium_weather_kind_name(kind)) + "}")
        : std::string{};
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_trigger_emitter_rpc(
    const std::string& method,
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    const PresentationEcsWorld* external_ecs,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    const bool bounded_pitch = (method == "trigger_emitter");
    const float min_coord = bounded_pitch ? 0.0f : -4096.0f;
    const float max_coord = bounded_pitch ? 255.0f : 4096.0f;

    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, method + " dry_run must be a boolean");
    }
    auto fail_emitter = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };

    for (const auto& kv : params.object_value) {
        const bool is_allowed_id =
            kv.first == "id" || kv.first == "emitter_id";
        if (!is_allowed_id &&
            kv.first != "x" &&
            kv.first != "y" &&
            kv.first != "intensity" &&
            kv.first != "attached_player_id" &&
            kv.first != "dry_run") {
            return fail_emitter("Unknown " + method + " parameter: " + kv.first);
        }
    }

    const ClassicJsonValue* id_param = params.find("id");
    const ClassicJsonValue* eid_param = params.find("emitter_id");
    const ClassicJsonValue* chosen_id = bounded_pitch
        ? (id_param != nullptr ? id_param : eid_param)
        : (eid_param != nullptr ? eid_param : id_param);
    if (id_param != nullptr && eid_param != nullptr &&
        (id_param->type != ClassicJsonType::string ||
         eid_param->type != ClassicJsonType::string ||
         id_param->string_value != eid_param->string_value)) {
        return fail_emitter(method + " conflicting id and emitter_id parameters");
    }
    if (chosen_id == nullptr || chosen_id->type != ClassicJsonType::string ||
        chosen_id->string_value.empty() ||
        chosen_id->string_value.size() >= 48u ||
        contains_control_chars(chosen_id->string_value)) {
        return fail_emitter(method + " requires emitter id string (1..47 chars)");
    }
    if (external_ecs != nullptr &&
        external_ecs->particle_emitter_profiles().find_by_id(chosen_id->string_value) == nullptr) {
        return fail_emitter("Unknown emitter_id: " + chosen_id->string_value);
    }

    SupervisoryParticleEmitterCommand pe{};
    pe.emitter_id = chosen_id->string_value;
    if (const ClassicJsonValue* x_val = params.find("x")) {
        if (x_val->type != ClassicJsonType::number ||
            !read_float_opt(params, "x", min_coord, max_coord, pe.x)) {
            return fail_emitter(
                method + " x must be number in " +
                (bounded_pitch ? "0..255" : "-4096..4096"));
        }
        pe.has_x = true;
    }
    if (const ClassicJsonValue* y_val = params.find("y")) {
        if (y_val->type != ClassicJsonType::number ||
            !read_float_opt(params, "y", min_coord, max_coord, pe.y)) {
            return fail_emitter(
                method + " y must be number in " +
                (bounded_pitch ? "0..255" : "-4096..4096"));
        }
        pe.has_y = true;
    }
    if (const ClassicJsonValue* int_val = params.find("intensity")) {
        if (int_val->type != ClassicJsonType::number ||
            !read_float_opt(params, "intensity", 0.1f, 4.0f, pe.intensity)) {
            return fail_emitter(method + " intensity must be number in 0.1..4.0");
        }
        pe.has_intensity = true;
    }
    if (const ClassicJsonValue* pid_val = params.find("attached_player_id")) {
        std::uint32_t pid_u32 = 0u;
        if (pid_val->type != ClassicJsonType::number ||
            !read_u32_opt(params, "attached_player_id", 0u, 21u, pid_u32)) {
            return fail_emitter(method + " attached_player_id must be integer in 0..21");
        }
        pe.attached_player_id = static_cast<std::uint8_t>(pid_u32);
    }

    if (dry_run) {
        ++dry_run_passed_count;
        if (id_val == nullptr) {
            return std::string{};
        }
        std::string res = "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"id\":";
        res += json_escape(pe.emitter_id);
        res += ",\"emitter_id\":";
        res += json_escape(pe.emitter_id);
        if (pe.has_x) {
            res += ",\"x\":" + format_double(pe.x);
        }
        if (pe.has_y) {
            res += ",\"y\":" + format_double(pe.y);
        }
        res += ",\"intensity\":" + format_double(pe.intensity);
        res += "}";
        return make_jsonrpc_result(id_val, res);
    }

    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::trigger_particle_emitter;
    cmd.particle_emitter = pe;
    pending_commands.push_back(std::move(cmd));

    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"accepted\":true,\"id\":";
    res += json_escape(pe.emitter_id);
    res += ",\"emitter_id\":";
    res += json_escape(pe.emitter_id);
    if (pe.has_x) {
        res += ",\"x\":" + format_double(pe.x);
    }
    if (pe.has_y) {
        res += ",\"y\":" + format_double(pe.y);
    }
    res += ",\"intensity\":" + format_double(pe.intensity);
    res += "}";
    return make_jsonrpc_result(id_val, res);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_set_shader_uniforms_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    const PresentationEcsWorld* external_ecs,
    std::vector<SupervisoryCommand>& pending_commands,
    ShaderUniformTuning& latest_shader_tuning,
    ShaderUniformMorphSummary& latest_shader_morph,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "set_shader_uniforms dry_run must be a boolean");
    }
    auto fail_su = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };

    bool has_tuning_key = false;
    for (const auto& kv : params.object_value) {
        if (kv.first == "bloom_boost" ||
            kv.first == "vignette_strength" ||
            kv.first == "grade_warmth") {
            has_tuning_key = true;
        } else if (kv.first != "dry_run" && kv.first != "morph_frames") {
            return fail_su("Unknown set_shader_uniforms parameter: " + kv.first);
        }
    }
    if (!has_tuning_key) {
        return fail_su(
            "set_shader_uniforms requires at least one of bloom_boost, vignette_strength, grade_warmth");
    }

    ShaderUniformTuning next =
        (external_ecs != nullptr) ? external_ecs->shader_tuning() : latest_shader_tuning;
    if (!read_float_opt(params, "bloom_boost", 0.0f, 2.0f, next.bloom_boost) ||
        !read_float_opt(params, "vignette_strength", 0.0f, 1.0f, next.vignette_strength) ||
        !read_float_opt(params, "grade_warmth", -1.0f, 1.0f, next.grade_warmth)) {
        return fail_su(
            "Invalid set_shader_uniforms value (expected finite bloom_boost [0..2], vignette_strength [0..1], grade_warmth [-1..1])");
    }

    std::uint64_t morph_frames_u64 = 0u;
    if (!read_u64_opt(params, "morph_frames", 0u, kMaxShaderUniformMorphFrames, morph_frames_u64)) {
        return fail_su(
            "Invalid set_shader_uniforms morph_frames (expected integer in 0..300)");
    }
    const std::uint32_t morph_frames = static_cast<std::uint32_t>(morph_frames_u64);

    if (dry_run) {
        ++dry_run_passed_count;
        if (id_val == nullptr) {
            return std::string{};
        }
        std::string res = "{\"ok\":true,\"accepted\":false,\"dry_run\":true";
        res += ",\"bloom_boost\":" + format_double(next.bloom_boost);
        res += ",\"vignette_strength\":" + format_double(next.vignette_strength);
        res += ",\"grade_warmth\":" + format_double(next.grade_warmth);
        res += ",\"morph_frames\":" + std::to_string(morph_frames);
        res += "}";
        return make_jsonrpc_result(id_val, res);
    }

    if (morph_frames == 0u) {
        latest_shader_tuning = next;
        latest_shader_morph = ShaderUniformMorphSummary{};
    } else {
        latest_shader_morph.active = true;
        latest_shader_morph.remaining_frames = static_cast<std::uint16_t>(morph_frames);
        latest_shader_morph.total_frames = static_cast<std::uint16_t>(morph_frames);
        latest_shader_morph.progress_pct = 0.0f;
    }
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_shader_uniforms;
    cmd.shader_tuning = next;
    cmd.shader_morph_frames = morph_frames;
    pending_commands.push_back(std::move(cmd));

    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"accepted\":true";
    res += ",\"bloom_boost\":" + format_double(next.bloom_boost);
    res += ",\"vignette_strength\":" + format_double(next.vignette_strength);
    res += ",\"grade_warmth\":" + format_double(next.grade_warmth);
    res += ",\"morph_frames\":" + std::to_string(morph_frames);
    res += "}";
    return make_jsonrpc_result(id_val, res);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_export_replay_fx_rpc(
    const std::string& method,
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    const MatchReplayFxRecorder* external_replay_fx) {
    for (const auto& kv : params.object_value) {
        if (kv.first != "since_sequence" &&
            kv.first != "limit" &&
            kv.first != "min_frame" &&
            kv.first != "max_frame" &&
            kv.first != "kind") {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "Unknown " + method + " parameter: " + kv.first);
        }
    }
    std::optional<std::uint64_t> since_seq{};
    if (const ClassicJsonValue* since_val = params.find("since_sequence")) {
        if (since_val->type != ClassicJsonType::null_value) {
            std::uint64_t parsed_seq = 0u;
            if (!read_u64_opt(params, "since_sequence", 0ull, 0xFFFFFFFFFFFFFFFFull, parsed_seq)) {
                return make_jsonrpc_error(
                    id_val, kJsonRpcInvalidParams, "since_sequence must be an unsigned 64-bit integer");
            }
            since_seq = parsed_seq;
        }
    }
    std::size_t limit = kReplayFxKeyframeCapacity;
    if (const ClassicJsonValue* lim_val = params.find("limit")) {
        if (lim_val->type != ClassicJsonType::null_value) {
            std::uint64_t parsed_lim = 0u;
            if (!read_u64_opt(params, "limit", 1ull, static_cast<std::uint64_t>(kReplayFxKeyframeCapacity), parsed_lim)) {
                return make_jsonrpc_error(
                    id_val, kJsonRpcInvalidParams, "limit must be an integer in 1..128");
            }
            limit = static_cast<std::size_t>(parsed_lim);
        }
    }
    std::optional<std::uint64_t> min_frame{};
    if (const ClassicJsonValue* min_val = params.find("min_frame")) {
        if (min_val->type != ClassicJsonType::null_value) {
            std::uint64_t parsed_min = 0u;
            if (!read_u64_opt(params, "min_frame", 0ull, 0xFFFFFFFFFFFFFFFFull, parsed_min)) {
                return make_jsonrpc_error(
                    id_val, kJsonRpcInvalidParams, "min_frame must be an unsigned 64-bit integer");
            }
            min_frame = parsed_min;
        }
    }
    std::optional<std::uint64_t> max_frame{};
    if (const ClassicJsonValue* max_val = params.find("max_frame")) {
        if (max_val->type != ClassicJsonType::null_value) {
            std::uint64_t parsed_max = 0u;
            if (!read_u64_opt(params, "max_frame", 0ull, 0xFFFFFFFFFFFFFFFFull, parsed_max)) {
                return make_jsonrpc_error(
                    id_val, kJsonRpcInvalidParams, "max_frame must be an unsigned 64-bit integer");
            }
            max_frame = parsed_max;
        }
    }
    if (min_frame.has_value() && max_frame.has_value() && *min_frame > *max_frame) {
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "min_frame cannot exceed max_frame");
    }
    std::optional<std::uint8_t> kind_mask{};
    if (const ClassicJsonValue* kind_val = params.find("kind")) {
        if (kind_val->type != ClassicJsonType::null_value) {
            if (kind_val->type != ClassicJsonType::string) {
                return make_jsonrpc_error(
                    id_val, kJsonRpcInvalidParams, "kind must be a valid replay FX reason string");
            }
            if (kind_val->string_value == "weather_change") {
                kind_mask = kReplayFxReasonWeatherChange;
            } else if (kind_val->string_value == "boss_moment") {
                kind_mask = kReplayFxReasonBossMoment;
            } else if (kind_val->string_value == "custom_glsl_reload") {
                kind_mask = kReplayFxReasonCustomGlslReload;
            } else if (kind_val->string_value == "major_sim_event") {
                kind_mask = kReplayFxReasonMajorSimEvent;
            } else if (kind_val->string_value == "hd2d_camera_change") {
                kind_mask = kReplayFxReasonHd2dCameraChange;
            } else if (kind_val->string_value != "all") {
                return make_jsonrpc_error(
                    id_val,
                    kJsonRpcInvalidParams,
                    "Unsupported kind (expected all|weather_change|boss_moment|custom_glsl_reload|major_sim_event|hd2d_camera_change)");
            }
        }
    }
    const std::string res = format_export_replay_fx_json_result(
        external_replay_fx, since_seq, limit, min_frame, max_frame, kind_mask);
    return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_set_camera_override_rpc(
    const std::string& method,
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, method + " dry_run must be a boolean");
    }
    auto fail_cam = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    bool has_zoom = false;
    bool has_camera_zoom = false;
    for (const auto& kv : params.object_value) {
        if (kv.first == "zoom") {
            has_zoom = true;
        } else if (kv.first == "camera_zoom") {
            has_camera_zoom = true;
        } else if (kv.first != "pan_x" && kv.first != "pan_y" && kv.first != "dry_run") {
            return fail_cam("Unknown " + method + " parameter: " + kv.first);
        }
    }
    if (has_zoom && has_camera_zoom) {
        return fail_cam(method + " accepts zoom or camera_zoom, not both");
    }
    SupervisoryCameraOverrideCommand cam{};
    if (!read_float_opt(params, has_camera_zoom ? "camera_zoom" : "zoom", 0.85f, 1.50f, cam.zoom) ||
        !read_float_opt(params, "pan_x", -64.0f, 64.0f, cam.pan_x) ||
        !read_float_opt(params, "pan_y", -64.0f, 64.0f, cam.pan_y)) {
        return fail_cam(
            "Invalid " + method + " parameters (zoom in 0.85..1.50, pan_x/pan_y in -64..64)");
    }
    if (dry_run) {
        ++dry_run_passed_count;
        if (id_val == nullptr) {
            return std::string{};
        }
        std::string res = "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"zoom\":";
        res += format_double(cam.zoom);
        res += ",\"pan_x\":" + format_double(cam.pan_x);
        res += ",\"pan_y\":" + format_double(cam.pan_y);
        res += "}";
        return make_jsonrpc_result(id_val, res);
    }
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_camera_override;
    cmd.camera_override = cam;
    pending_commands.push_back(std::move(cmd));
    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"accepted\":true,\"zoom\":";
    res += format_double(cam.zoom);
    res += ",\"pan_x\":" + format_double(cam.pan_x);
    res += ",\"pan_y\":" + format_double(cam.pan_y);
    res += "}";
    return make_jsonrpc_result(id_val, res);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_set_hd2d_camera_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    const PresentationEcsWorld* external_ecs,
    std::vector<SupervisoryCommand>& pending_commands,
    RenderPerspectiveCameraSpec& latest_hd2d_camera,
    Hd2dCameraPresetId& latest_hd2d_camera_preset,
    bool& latest_hd2d_camera_preset_custom,
    Hd2dCameraMorphSummary& latest_hd2d_camera_morph,
    RenderSpriteRimSpec& latest_sprite_rim,
    RenderDofBloomSpec& latest_dof_bloom,
    RenderColorGradeSpec& latest_color_grade,
    RenderAtmosphereSpec& latest_atmosphere,
    RenderCameraTrackSpec& latest_camera_track,
    Hd2dCameraTrackPlayer& latest_camera_track_player,
    std::string& latest_look_bundle_name,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "set_hd2d_camera dry_run must be a boolean");
    }
    auto fail_hd2d = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };

    bool has_hd2d_field = false;
    bool has_sprite_rim_param = false;
    bool has_dof_bloom_obj = false;
    bool has_dof_bloom_flat = false;
    bool has_color_grade_obj = false;
    bool has_color_grade_flat = false;
    bool has_atmosphere_obj = false;
    bool has_atmosphere_flat = false;
    bool has_bundle_name_param = false;
    bool has_camera_track_param = false;
    bool has_camera_track_seek_param = false;
    for (const auto& kv : params.object_value) {
        if (kv.first == "preset" ||
            kv.first == "pitch_tilt_deg" ||
            kv.first == "fov_deg" ||
            kv.first == "camera_height" ||
            kv.first == "dof_focal_distance" ||
            kv.first == "dof_strength" ||
            kv.first == "horizon_fog_density" ||
            kv.first == "ground_shadow_strength" ||
            kv.first == "shadow_softness" ||
            kv.first == "ambient_contrast") {
            has_hd2d_field = true;
        } else if (kv.first == "focal_y" ||
                   kv.first == "focal_band" ||
                   kv.first == "bloom_threshold" ||
                   kv.first == "bloom_knee") {
            has_dof_bloom_flat = true;
        } else if (kv.first == "dof_bloom") {
            has_dof_bloom_obj = true;
        } else if (kv.first == "vignette_strength" ||
                   kv.first == "shadow_tint_r" ||
                   kv.first == "shadow_tint_g" ||
                   kv.first == "shadow_tint_b" ||
                   kv.first == "shadow_tint_rgb" ||
                   kv.first == "saturation" ||
                   kv.first == "contrast") {
            has_color_grade_flat = true;
        } else if (kv.first == "color_grade") {
            has_color_grade_obj = true;
        } else if (kv.first == "sky_horizon_mix" ||
                   kv.first == "sun_shaft_intensity" ||
                   kv.first == "sun_azimuth_deg" ||
                   kv.first == "weather_sheen") {
            has_atmosphere_flat = true;
        } else if (kv.first == "atmosphere") {
            has_atmosphere_obj = true;
        } else if (kv.first == "sprite_rim") {
            has_sprite_rim_param = true;
        } else if (kv.first == "look_bundle_name") {
            has_bundle_name_param = true;
        } else if (kv.first == "camera_track") {
            has_camera_track_param = true;
        } else if (kv.first == "camera_track_seek_frame") {
            has_camera_track_seek_param = true;
        } else if (kv.first != "dry_run" && kv.first != "morph_frames") {
            return fail_hd2d("Unknown set_hd2d_camera parameter: " + kv.first);
        }
    }
    bool has_dof_bloom_param = has_dof_bloom_obj || has_dof_bloom_flat;
    bool has_color_grade_param = has_color_grade_obj || has_color_grade_flat;
    bool has_atmosphere_param = has_atmosphere_obj || has_atmosphere_flat;
    if (!has_hd2d_field &&
        !has_sprite_rim_param &&
        !has_dof_bloom_param &&
        !has_color_grade_param &&
        !has_atmosphere_param &&
        !has_bundle_name_param &&
        !has_camera_track_param &&
        !has_camera_track_seek_param) {
        return fail_hd2d(
            "set_hd2d_camera requires preset, sprite_rim, dof_bloom, color_grade, atmosphere, look_bundle_name, camera_track, or camera parameter");
    }

    std::string next_bundle_name;
    if (const ClassicJsonValue* bn_val = params.find("look_bundle_name")) {
        if (bn_val->type != ClassicJsonType::string ||
            bn_val->string_value.empty() ||
            bn_val->string_value.size() >= 48u ||
            contains_control_chars(bn_val->string_value)) {
            return fail_hd2d("Invalid set_hd2d_camera look_bundle_name (expected printable string 1..47 chars)");
        }
        next_bundle_name = bn_val->string_value;
    }

    Hd2dLookBundlePresetId bn_bundle_id = Hd2dLookBundlePresetId::classic_flat;
    const bool bn_is_builtin_bundle =
        has_bundle_name_param && parse_hd2d_look_bundle_preset(next_bundle_name, bn_bundle_id);

    bool has_preset = false;
    bool has_preset_cam = false;
    bool has_preset_bundle = false;
    Hd2dCameraPresetId preset_id = Hd2dCameraPresetId::classic_flat;
    Hd2dLookBundlePresetId preset_bundle_id = Hd2dLookBundlePresetId::classic_flat;
    std::string_view req_preset_label{};
    if (const ClassicJsonValue* preset_val = params.find("preset")) {
        if (preset_val->type != ClassicJsonType::string) {
            return fail_hd2d("Invalid set_hd2d_camera preset (expected string)");
        }
        has_preset_bundle = parse_hd2d_look_bundle_preset(preset_val->string_value, preset_bundle_id);
        has_preset_cam = parse_hd2d_camera_preset(preset_val->string_value, preset_id);
        if (!has_preset_bundle && !has_preset_cam) {
            return fail_hd2d(
                "Unsupported set_hd2d_camera preset (expected classic_flat|hd2d_diorama|hd2d_broadcast|hd2d_duel_closeup|hd2d_night_rain|tsubasa_hd2d_noon|tsubasa_hd2d_night_floodlight|tsubasa_hd2d_rain_derby)");
        }
        if (has_preset_bundle && !has_preset_cam) {
            if (has_bundle_name_param && next_bundle_name != preset_val->string_value) {
                return fail_hd2d("Conflicting preset and look_bundle_name in set_hd2d_camera");
            }
        } else if (has_preset_cam && !has_preset_bundle && bn_is_builtin_bundle) {
            return fail_hd2d("Conflicting camera preset and built-in look_bundle_name in set_hd2d_camera");
        } else if (has_preset_cam && has_preset_bundle && bn_is_builtin_bundle &&
                   bn_bundle_id != preset_bundle_id) {
            return fail_hd2d("Conflicting preset and look_bundle_name in set_hd2d_camera");
        }
        has_preset = true;
        req_preset_label = preset_val->string_value;
    }

    const bool activate_builtin_bundle =
        (has_preset_bundle && !has_preset_cam) || bn_is_builtin_bundle;
    const Hd2dLookBundlePresetId active_bundle_id =
        (has_preset_bundle && !has_preset_cam) ? preset_bundle_id : bn_bundle_id;
    const Hd2dLookDevBundlePreset builtin_bundle = activate_builtin_bundle
        ? make_hd2d_look_bundle_preset(active_bundle_id)
        : Hd2dLookDevBundlePreset{};

    RenderPerspectiveCameraSpec next =
        (external_ecs != nullptr) ? external_ecs->hd2d_camera() : latest_hd2d_camera;
    if (activate_builtin_bundle) {
        next = builtin_bundle.camera;
        preset_id = builtin_bundle.camera_preset;
        has_preset = true;
        if (req_preset_label.empty()) {
            req_preset_label = builtin_bundle.name;
        }
        has_hd2d_field = true;
        has_sprite_rim_param = true;
        has_dof_bloom_param = true;
        has_color_grade_param = true;
        has_atmosphere_param = true;
        has_bundle_name_param = true;
        next_bundle_name = (active_bundle_id == Hd2dLookBundlePresetId::classic_flat)
            ? std::string{}
            : std::string(builtin_bundle.name);
    } else if (has_preset_cam) {
        next = make_hd2d_camera_preset(preset_id);
    }

    if (has_hd2d_field) {
        if (!read_float_opt(params, "pitch_tilt_deg", kHd2dMinPitchTiltDeg, kHd2dMaxPitchTiltDeg, next.pitch_tilt_deg) ||
            !read_float_opt(params, "fov_deg", kHd2dMinFovDeg, kHd2dMaxFovDeg, next.fov_deg) ||
            !read_float_opt(params, "camera_height", kHd2dMinCameraHeight, kHd2dMaxCameraHeight, next.camera_height) ||
            !read_float_opt(
                params,
                "dof_focal_distance",
                kHd2dMinDofFocalDistance,
                kHd2dMaxDofFocalDistance,
                next.dof_focal_distance) ||
            !read_float_opt(params, "dof_strength", kHd2dMinDofStrength, kHd2dMaxDofStrength, next.dof_strength) ||
            !read_float_opt(
                params,
                "horizon_fog_density",
                kHd2dMinHorizonFogDensity,
                kHd2dMaxHorizonFogDensity,
                next.horizon_fog_density) ||
            !read_float_opt(
                params,
                "ground_shadow_strength",
                kHd2dMinGroundShadowStrength,
                kHd2dMaxGroundShadowStrength,
                next.ground_shadow_strength) ||
            !read_float_opt(
                params,
                "shadow_softness",
                kHd2dMinShadowSoftness,
                kHd2dMaxShadowSoftness,
                next.shadow_softness) ||
            !read_float_opt(
                params,
                "ambient_contrast",
                kHd2dMinAmbientContrast,
                kHd2dMaxAmbientContrast,
                next.ambient_contrast)) {
            return fail_hd2d(
                "Invalid set_hd2d_camera parameters (pitch_tilt_deg in 0..45, fov_deg in 20..75, "
                "camera_height in 60..400, dof_focal_distance in 50..500, dof_strength/fog/shadow/shadow_softness in 0..1, "
                "ambient_contrast in 0.5..1.5)");
        }
    }

    RenderSpriteRimSpec next_rim = activate_builtin_bundle
        ? builtin_bundle.sprite_rim
        : sanitize_render_sprite_rim(
              (external_ecs != nullptr) ? external_ecs->sprite_rim() : latest_sprite_rim);
    if (const ClassicJsonValue* rim_val = params.find("sprite_rim")) {
        if (rim_val->type != ClassicJsonType::object || rim_val->object_value.empty()) {
            return fail_hd2d("Invalid set_hd2d_camera sprite_rim (expected non-empty object)");
        }
        for (const auto& kv : rim_val->object_value) {
            if (kv.first != "intensity" &&
                kv.first != "thickness_px" &&
                kv.first != "r" &&
                kv.first != "g" &&
                kv.first != "b" &&
                kv.first != "angle_deg") {
                return fail_hd2d("Unknown sprite_rim parameter: " + kv.first);
            }
        }
        if (!read_float_opt(*rim_val, "intensity", kSpriteRimMinIntensity, kSpriteRimMaxIntensity, next_rim.intensity) ||
            !read_float_opt(*rim_val, "thickness_px", kSpriteRimMinThicknessPx, kSpriteRimMaxThicknessPx, next_rim.thickness_px) ||
            !read_float_opt(*rim_val, "r", 0.0f, 1.0f, next_rim.r) ||
            !read_float_opt(*rim_val, "g", 0.0f, 1.0f, next_rim.g) ||
            !read_float_opt(*rim_val, "b", 0.0f, 1.0f, next_rim.b) ||
            !read_float_opt(*rim_val, "angle_deg", kSpriteRimMinAngleDeg, kSpriteRimMaxAngleDeg, next_rim.angle_deg)) {
            return fail_hd2d(
                "Invalid sprite_rim parameters (intensity in 0..1, thickness_px in 0.5..4, "
                "r/g/b in 0..1, angle_deg in 0..360)");
        }
    }

    RenderDofBloomSpec next_dof_bloom = activate_builtin_bundle
        ? builtin_bundle.dof_bloom
        : sanitize_render_dof_bloom(
              (external_ecs != nullptr) ? external_ecs->dof_bloom() : latest_dof_bloom);
    if (has_dof_bloom_obj) {
        const ClassicJsonValue* db_val = params.find("dof_bloom");
        if (db_val == nullptr || db_val->type != ClassicJsonType::object || db_val->object_value.empty()) {
            return fail_hd2d("Invalid set_hd2d_camera dof_bloom (expected non-empty object)");
        }
        for (const auto& kv : db_val->object_value) {
            if (kv.first != "focal_y" &&
                kv.first != "focal_band" &&
                kv.first != "bloom_threshold" &&
                kv.first != "bloom_knee") {
                return fail_hd2d("Unknown dof_bloom parameter: " + kv.first);
            }
        }
        if (!read_float_opt(*db_val, "focal_y", kHd2dMinFocalY, kHd2dMaxFocalY, next_dof_bloom.focal_y) ||
            !read_float_opt(*db_val, "focal_band", kHd2dMinFocalBand, kHd2dMaxFocalBand, next_dof_bloom.focal_band) ||
            !read_float_opt(
                *db_val, "bloom_threshold", kHd2dMinBloomThreshold, kHd2dMaxBloomThreshold, next_dof_bloom.bloom_threshold) ||
            !read_float_opt(
                *db_val, "bloom_knee", kHd2dMinBloomKnee, kHd2dMaxBloomKnee, next_dof_bloom.bloom_knee)) {
            return fail_hd2d(
                "Invalid dof_bloom parameters (focal_y in 0.15..0.85, focal_band in 0.10..1.00, "
                "bloom_threshold in 0.35..1.00, bloom_knee in 0.00..0.50)");
        }
    }
    if (has_dof_bloom_flat) {
        RenderDofBloomSpec flat_db = next_dof_bloom;
        if (!read_float_opt(params, "focal_y", kHd2dMinFocalY, kHd2dMaxFocalY, flat_db.focal_y) ||
            !read_float_opt(params, "focal_band", kHd2dMinFocalBand, kHd2dMaxFocalBand, flat_db.focal_band) ||
            !read_float_opt(
                params, "bloom_threshold", kHd2dMinBloomThreshold, kHd2dMaxBloomThreshold, flat_db.bloom_threshold) ||
            !read_float_opt(
                params, "bloom_knee", kHd2dMinBloomKnee, kHd2dMaxBloomKnee, flat_db.bloom_knee)) {
            return fail_hd2d(
                "Invalid set_hd2d_camera dof_bloom parameters (focal_y in 0.15..0.85, focal_band in 0.10..1.00, "
                "bloom_threshold in 0.35..1.00, bloom_knee in 0.00..0.50)");
        }
        if (has_dof_bloom_obj && dof_blooms_differ(next_dof_bloom, flat_db)) {
            return fail_hd2d("Conflicting top-level and nested dof_bloom values in set_hd2d_camera");
        }
        next_dof_bloom = flat_db;
    }

    auto read_color_grade_fields = [](
        const ClassicJsonValue& src_obj,
        RenderColorGradeSpec& inout_cg,
        bool check_unknown,
        std::string& out_err) -> bool {
        if (check_unknown) {
            for (const auto& kv : src_obj.object_value) {
                if (kv.first != "vignette_strength" &&
                    kv.first != "shadow_tint_r" &&
                    kv.first != "shadow_tint_g" &&
                    kv.first != "shadow_tint_b" &&
                    kv.first != "shadow_tint_rgb" &&
                    kv.first != "saturation" &&
                    kv.first != "contrast") {
                    out_err = "Unknown color_grade parameter: " + kv.first;
                    return false;
                }
            }
        }
        if (!read_float_opt(
                src_obj, "vignette_strength", kHd2dMinColorGradeVignette, kHd2dMaxColorGradeVignette,
                inout_cg.vignette_strength) ||
            !read_float_opt(
                src_obj, "shadow_tint_r", kHd2dMinShadowTint, kHd2dMaxShadowTint, inout_cg.shadow_tint_r) ||
            !read_float_opt(
                src_obj, "shadow_tint_g", kHd2dMinShadowTint, kHd2dMaxShadowTint, inout_cg.shadow_tint_g) ||
            !read_float_opt(
                src_obj, "shadow_tint_b", kHd2dMinShadowTint, kHd2dMaxShadowTint, inout_cg.shadow_tint_b) ||
            !read_float_opt(
                src_obj, "saturation", kHd2dMinColorGradeSaturation, kHd2dMaxColorGradeSaturation,
                inout_cg.saturation) ||
            !read_float_opt(
                src_obj, "contrast", kHd2dMinColorGradeContrast, kHd2dMaxColorGradeContrast,
                inout_cg.contrast)) {
            out_err =
                "Invalid color_grade parameters (vignette_strength in 0.00..0.75, "
                "shadow_tint_r/g/b in 0.00..1.00, saturation in 0.00..2.00, contrast in 0.50..1.50)";
            return false;
        }
        if (const ClassicJsonValue* rgb_val = src_obj.find("shadow_tint_rgb")) {
            if (rgb_val->type != ClassicJsonType::array || rgb_val->array_value.size() != 3u) {
                out_err = "Invalid color_grade shadow_tint_rgb (expected 3-number array in 0..1)";
                return false;
            }
            float rgb[3]{1.0f, 1.0f, 1.0f};
            for (std::size_t i = 0u; i < 3u; ++i) {
                const ClassicJsonValue& el = rgb_val->array_value[i];
                if (el.type != ClassicJsonType::number || !std::isfinite(el.number_value) ||
                    el.number_value < static_cast<double>(kHd2dMinShadowTint) ||
                    el.number_value > static_cast<double>(kHd2dMaxShadowTint)) {
                    out_err = "Invalid color_grade shadow_tint_rgb element (expected number in 0..1)";
                    return false;
                }
                rgb[i] = static_cast<float>(el.number_value);
            }
            if ((src_obj.find("shadow_tint_r") != nullptr && std::fabs(inout_cg.shadow_tint_r - rgb[0]) > 0.001f) ||
                (src_obj.find("shadow_tint_g") != nullptr && std::fabs(inout_cg.shadow_tint_g - rgb[1]) > 0.001f) ||
                (src_obj.find("shadow_tint_b") != nullptr && std::fabs(inout_cg.shadow_tint_b - rgb[2]) > 0.001f)) {
                out_err = "Conflicting shadow_tint_rgb and scalar shadow_tint_* in set_hd2d_camera";
                return false;
            }
            inout_cg.shadow_tint_r = rgb[0];
            inout_cg.shadow_tint_g = rgb[1];
            inout_cg.shadow_tint_b = rgb[2];
        }
        return true;
    };

    RenderColorGradeSpec next_color_grade = activate_builtin_bundle
        ? builtin_bundle.color_grade
        : sanitize_render_color_grade(
              (external_ecs != nullptr) ? external_ecs->color_grade() : latest_color_grade);
    if (has_color_grade_obj) {
        const ClassicJsonValue* cg_val = params.find("color_grade");
        if (cg_val == nullptr || cg_val->type != ClassicJsonType::object || cg_val->object_value.empty()) {
            return fail_hd2d("Invalid set_hd2d_camera color_grade (expected non-empty object)");
        }
        std::string cg_err;
        if (!read_color_grade_fields(*cg_val, next_color_grade, true, cg_err)) {
            return fail_hd2d(cg_err);
        }
    }
    if (has_color_grade_flat) {
        RenderColorGradeSpec flat_cg = next_color_grade;
        std::string cg_err;
        if (!read_color_grade_fields(params, flat_cg, false, cg_err)) {
            return fail_hd2d(cg_err);
        }
        if (has_color_grade_obj && color_grades_differ(next_color_grade, flat_cg)) {
            return fail_hd2d("Conflicting top-level and nested color_grade values in set_hd2d_camera");
        }
        next_color_grade = flat_cg;
    }

    auto read_atmosphere_fields = [](
        const ClassicJsonValue& src_obj,
        RenderAtmosphereSpec& inout_at,
        bool check_unknown,
        std::string& out_err) -> bool {
        if (check_unknown) {
            for (const auto& kv : src_obj.object_value) {
                if (kv.first != "sky_horizon_mix" &&
                    kv.first != "sun_shaft_intensity" &&
                    kv.first != "sun_azimuth_deg" &&
                    kv.first != "weather_sheen") {
                    out_err = "Unknown atmosphere parameter: " + kv.first;
                    return false;
                }
            }
        }
        if (!read_float_opt(
                src_obj, "sky_horizon_mix", kHd2dMinSkyHorizonMix, kHd2dMaxSkyHorizonMix,
                inout_at.sky_horizon_mix) ||
            !read_float_opt(
                src_obj, "sun_shaft_intensity", kHd2dMinSunShaftIntensity, kHd2dMaxSunShaftIntensity,
                inout_at.sun_shaft_intensity) ||
            !read_float_opt(
                src_obj, "sun_azimuth_deg", kHd2dMinSunAzimuthDeg, kHd2dMaxSunAzimuthDeg,
                inout_at.sun_azimuth_deg) ||
            !read_float_opt(
                src_obj, "weather_sheen", kHd2dMinWeatherSheen, kHd2dMaxWeatherSheen,
                inout_at.weather_sheen)) {
            out_err =
                "Invalid atmosphere parameters (sky_horizon_mix/sun_shaft_intensity/weather_sheen in 0.00..1.00, "
                "sun_azimuth_deg in 0.0..360.0)";
            return false;
        }
        return true;
    };

    RenderAtmosphereSpec next_atmosphere = activate_builtin_bundle
        ? builtin_bundle.atmosphere
        : sanitize_render_atmosphere(
              (external_ecs != nullptr) ? external_ecs->atmosphere() : latest_atmosphere);
    if (has_atmosphere_obj) {
        const ClassicJsonValue* at_val = params.find("atmosphere");
        if (at_val == nullptr || at_val->type != ClassicJsonType::object || at_val->object_value.empty()) {
            return fail_hd2d("Invalid set_hd2d_camera atmosphere (expected non-empty object)");
        }
        std::string at_err;
        if (!read_atmosphere_fields(*at_val, next_atmosphere, true, at_err)) {
            return fail_hd2d(at_err);
        }
    }
    if (has_atmosphere_flat) {
        RenderAtmosphereSpec flat_at = next_atmosphere;
        std::string at_err;
        if (!read_atmosphere_fields(params, flat_at, false, at_err)) {
            return fail_hd2d(at_err);
        }
        if (has_atmosphere_obj && atmospheres_differ(next_atmosphere, flat_at)) {
            return fail_hd2d("Conflicting top-level and nested atmosphere values in set_hd2d_camera");
        }
        next_atmosphere = flat_at;
    }

    std::uint64_t morph_frames_u64 = 0u;
    if (!read_u64_opt(params, "morph_frames", 0u, kMaxHd2dCameraMorphFrames, morph_frames_u64)) {
        return fail_hd2d("Invalid set_hd2d_camera morph_frames (expected integer in 0..300)");
    }
    const std::uint32_t morph_frames = static_cast<std::uint32_t>(morph_frames_u64);

    RenderCameraTrackSpec next_track =
        (external_ecs != nullptr) ? external_ecs->camera_track() : latest_camera_track;
    Hd2dCameraTrackPlayer next_track_player =
        (external_ecs != nullptr) ? external_ecs->camera_track_player() : latest_camera_track_player;
    bool next_track_has_seek = false;
    std::uint32_t next_track_seek_frame = 0u;
    if (has_camera_track_param) {
        const ClassicJsonValue* ct_val = params.find("camera_track");
        std::string ct_err;
        if (ct_val == nullptr ||
            !agy::parse_camera_track_json_value(
                *ct_val,
                next_track,
                next_track_has_seek,
                next_track_seek_frame,
                ct_err,
                "set_hd2d_camera camera_track",
                &next_track)) {
            return fail_hd2d(ct_err.empty() ? "Invalid set_hd2d_camera camera_track" : ct_err);
        }
    }
    if (has_camera_track_seek_param) {
        std::uint64_t seek_u64 = 0u;
        if (!read_u64_opt(params, "camera_track_seek_frame", 0u, kMaxCameraTrackFrame, seek_u64)) {
            return fail_hd2d("Invalid set_hd2d_camera camera_track_seek_frame (expected integer in 0..1800)");
        }
        const std::uint32_t flat_seek = static_cast<std::uint32_t>(seek_u64);
        if (next_track_has_seek && next_track_seek_frame != flat_seek) {
            return fail_hd2d("Conflicting camera_track.seek_frame and camera_track_seek_frame in set_hd2d_camera");
        }
        if (next_track.keyframe_count == 0u) {
            return fail_hd2d("camera_track_seek_frame requires an active or provided camera_track");
        }
        if (!next_track.loop && next_track.total_frames > 0u && flat_seek > next_track.total_frames) {
            return fail_hd2d("set_hd2d_camera camera_track_seek_frame exceeds track total_frames");
        }
        next_track_has_seek = true;
        next_track_seek_frame = flat_seek;
    }
    if ((has_camera_track_param || has_camera_track_seek_param) && next_track.keyframe_count > 0u) {
        const std::uint32_t sf = next_track_has_seek ? next_track_seek_frame : 0u;
        const std::uint32_t max_f = next_track.total_frames;
        const std::uint32_t nf = (next_track.loop && max_f > 0u)
            ? (sf % max_f)
            : (sf >= max_f ? max_f : sf);
        next_track_player = Hd2dCameraTrackPlayer{};
        next_track_player.beat_id = next_track.beat_id;
        next_track_player.custom = next_track.custom;
        next_track_player.loop = next_track.loop;
        next_track_player.keyframe_count = next_track.keyframe_count;
        next_track_player.total_frames = max_f;
        next_track_player.current_frame = nf;
        next_track_player.finished = (!next_track.loop && sf >= max_f);
        next_track_player.active = !next_track_player.finished;
        if (!has_hd2d_field) {
            next = evaluate_camera_track_at_frame(next_track, nf);
        }
    } else if (has_camera_track_param && next_track.keyframe_count == 0u) {
        next_track = RenderCameraTrackSpec{};
        next_track_player = Hd2dCameraTrackPlayer{};
    }

    const std::string cam_json = serialize_hd2d_camera_spec(next, false);
    const std::string rim_json = serialize_sprite_rim_spec(next_rim, false);
    const std::string db_json = serialize_dof_bloom_spec(next_dof_bloom, false);
    const std::string cg_json = serialize_color_grade_spec(next_color_grade, false);
    const std::string at_json = serialize_atmosphere_spec(next_atmosphere, false);
    std::string ct_field_json;
    agy::detail::append_camera_track_json(ct_field_json, next_track, &next_track_player);
    const std::string preset_suffix = has_preset
        ? (",\"preset\":" + json_escape(req_preset_label.empty() ? hd2d_camera_preset_name(preset_id) : req_preset_label))
        : std::string{};
    const std::string bundle_suffix = has_bundle_name_param
        ? (",\"look_bundle_name\":" + json_escape(next_bundle_name.empty() ? std::string_view("classic_flat") : std::string_view(next_bundle_name)))
        : std::string{};
    if (dry_run) {
        ++dry_run_passed_count;
        if (id_val == nullptr) {
            return std::string{};
        }
        return make_jsonrpc_result(
            id_val,
            "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"hd2d_camera\":" +
                cam_json + ",\"sprite_rim\":" + rim_json +
                ",\"dof_bloom\":" + db_json +
                ",\"color_grade\":" + cg_json +
                ",\"atmosphere\":" + at_json +
                ct_field_json +
                ",\"morph_frames\":" + std::to_string(morph_frames) + preset_suffix + bundle_suffix + "}");
    }

    Hd2dCameraPresetId resolved_preset = Hd2dCameraPresetId::classic_flat;
    const bool resolved_custom = !infer_hd2d_camera_preset(next, resolved_preset);
    if (morph_frames == 0u) {
        if (has_hd2d_field || has_camera_track_param || has_camera_track_seek_param) {
            latest_hd2d_camera = next;
            latest_hd2d_camera_preset = resolved_preset;
            latest_hd2d_camera_preset_custom = resolved_custom;
        }
        if (has_sprite_rim_param) {
            latest_sprite_rim = next_rim;
        }
        if (has_dof_bloom_param) {
            latest_dof_bloom = next_dof_bloom;
        }
        if (has_color_grade_param) {
            latest_color_grade = next_color_grade;
        }
        if (has_atmosphere_param) {
            latest_atmosphere = next_atmosphere;
        }
        latest_hd2d_camera_morph = Hd2dCameraMorphSummary{};
    } else {
        latest_hd2d_camera_morph.active = true;
        latest_hd2d_camera_morph.remaining_frames = static_cast<std::uint16_t>(morph_frames);
        latest_hd2d_camera_morph.total_frames = static_cast<std::uint16_t>(morph_frames);
        latest_hd2d_camera_morph.progress_pct = 0.0f;
    }
    if (has_camera_track_param || has_camera_track_seek_param) {
        latest_camera_track = next_track;
        latest_camera_track_player = next_track_player;
    } else if (has_hd2d_field) {
        latest_camera_track = RenderCameraTrackSpec{};
        latest_camera_track_player = Hd2dCameraTrackPlayer{};
    }
    if (has_bundle_name_param) {
        latest_look_bundle_name = next_bundle_name;
    } else if (has_preset) {
        latest_look_bundle_name.clear();
    }
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_hd2d_camera;
    cmd.has_hd2d_camera = has_hd2d_field;
    cmd.hd2d_camera = next;
    cmd.has_hd2d_preset = has_preset && !resolved_custom;
    cmd.hd2d_preset = resolved_preset;
    cmd.hd2d_morph_frames = morph_frames;
    cmd.has_sprite_rim = has_sprite_rim_param;
    cmd.sprite_rim = next_rim;
    cmd.has_dof_bloom = has_dof_bloom_param;
    cmd.dof_bloom = next_dof_bloom;
    cmd.has_color_grade = has_color_grade_param;
    cmd.color_grade = next_color_grade;
    cmd.has_atmosphere = has_atmosphere_param;
    cmd.atmosphere = next_atmosphere;
    cmd.has_camera_track = has_camera_track_param;
    cmd.camera_track = next_track;
    cmd.has_camera_track_seek = next_track_has_seek;
    cmd.camera_track_seek_frame = next_track_seek_frame;
    cmd.has_look_bundle_name = has_bundle_name_param || has_preset;
    if (has_bundle_name_param) {
        const std::size_t n = (next_bundle_name.size() < cmd.look_bundle_name.size())
            ? next_bundle_name.size()
            : (cmd.look_bundle_name.size() - 1u);
        std::memcpy(cmd.look_bundle_name.data(), next_bundle_name.data(), n);
        cmd.look_bundle_name[n] = '\0';
    }
    pending_commands.push_back(std::move(cmd));

    if (id_val == nullptr) {
        return std::string{};
    }
    return make_jsonrpc_result(
        id_val,
        "{\"accepted\":true,\"hd2d_camera\":" + cam_json +
            ",\"sprite_rim\":" + rim_json +
            ",\"dof_bloom\":" + db_json +
            ",\"color_grade\":" + cg_json +
            ",\"atmosphere\":" + at_json +
            ct_field_json +
            ",\"morph_frames\":" + std::to_string(morph_frames) + preset_suffix + bundle_suffix + "}");
}

} // namespace

void FrameProfiler::reset() noexcept {
    frame_started_ = false;
    cur_sim_us_ = 0u;
    cur_ecs_us_ = 0u;
    cur_render_us_ = 0u;
    cur_audio_us_ = 0u;
    cur_explicit_total_us_ = 0u;
    has_explicit_total_ = false;
    last_sim_us_ = 0u;
    last_ecs_us_ = 0u;
    last_render_us_ = 0u;
    last_audio_us_ = 0u;
    last_frame_total_us_ = 0u;
    avg_frame_us_ = 0.0;
    min_frame_us_ = 0u;
    max_frame_us_ = 0u;
    p95_frame_us_ = 0u;
    p99_frame_us_ = 0u;
    within_60hz_budget_pct_ = 100.0;
    frame_budget_overrun_count_ = 0u;
    history_.fill(0u);
    head_ = 0u;
    count_ = 0u;
}

void FrameProfiler::begin_frame() noexcept {
    frame_start_ = std::chrono::steady_clock::now();
    frame_started_ = true;
    cur_sim_us_ = 0u;
    cur_ecs_us_ = 0u;
    cur_render_us_ = 0u;
    cur_audio_us_ = 0u;
    cur_explicit_total_us_ = 0u;
    has_explicit_total_ = false;
}

void FrameProfiler::set_explicit_frame_phases_us(
    std::uint64_t sim_us,
    std::uint64_t ecs_us,
    std::uint64_t render_us,
    std::uint64_t audio_us,
    std::uint64_t frame_total_us_override) noexcept {
    cur_sim_us_ = sim_us;
    cur_ecs_us_ = ecs_us;
    cur_render_us_ = render_us;
    cur_audio_us_ = audio_us;
    if (frame_total_us_override > 0u) {
        cur_explicit_total_us_ = frame_total_us_override;
        has_explicit_total_ = true;
    }
}

void FrameProfiler::end_frame() noexcept {
    std::uint64_t total_us = cur_sim_us_ + cur_ecs_us_ + cur_render_us_ + cur_audio_us_;
    if (has_explicit_total_) {
        total_us = cur_explicit_total_us_;
    } else if (frame_started_) {
        const auto elapsed = std::chrono::steady_clock::now() - frame_start_;
        const auto wall_us = std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
        if (wall_us > 0 && static_cast<std::uint64_t>(wall_us) > total_us) {
            total_us = static_cast<std::uint64_t>(wall_us);
        }
    }
    frame_started_ = false;
    push_completed_sample(cur_sim_us_, cur_ecs_us_, cur_render_us_, cur_audio_us_, total_us);
}

void FrameProfiler::push_completed_sample(
    std::uint64_t sim_us,
    std::uint64_t ecs_us,
    std::uint64_t render_us,
    std::uint64_t audio_us,
    std::uint64_t frame_total_us) noexcept {
    last_sim_us_ = sim_us;
    last_ecs_us_ = ecs_us;
    last_render_us_ = render_us;
    last_audio_us_ = audio_us;
    last_frame_total_us_ = frame_total_us;
    if (frame_total_us > kFrameBudget60HzUs) {
        ++frame_budget_overrun_count_;
    }

    history_[head_] = frame_total_us;
    head_ = (head_ + 1u) % kFrameProfilerHistoryCapacity;
    if (count_ < kFrameProfilerHistoryCapacity) {
        ++count_;
    }

    const std::size_t n = std::min<std::size_t>(count_, kFrameProfilerHistoryCapacity);
    if (n == 0u) {
        avg_frame_us_ = 0.0;
        min_frame_us_ = 0u;
        max_frame_us_ = 0u;
        p95_frame_us_ = 0u;
        p99_frame_us_ = 0u;
        within_60hz_budget_pct_ = 100.0;
        return;
    }

    std::uint64_t sum = 0u;
    std::size_t within_budget = 0u;
    std::array<std::uint64_t, kFrameProfilerHistoryCapacity> sorted{};
    const std::size_t oldest =
        (n == kFrameProfilerHistoryCapacity) ? head_ : 0u;
    for (std::size_t i = 0u; i < n; ++i) {
        const std::uint64_t sample = history_[(oldest + i) % kFrameProfilerHistoryCapacity];
        sum += sample;
        if (sample <= kFrameBudget60HzUs) {
            ++within_budget;
        }
        sorted[i] = sample;
    }
    avg_frame_us_ = static_cast<double>(sum) / static_cast<double>(n);
    within_60hz_budget_pct_ =
        (static_cast<double>(within_budget) * 100.0) / static_cast<double>(n);
    std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(n));
    min_frame_us_ = sorted[0u];
    max_frame_us_ = sorted[n - 1u];
    const std::size_t rank_1_based = (95u * n + 99u) / 100u;
    const std::size_t p95_idx = rank_1_based > 0u ? (rank_1_based - 1u) : 0u;
    p95_frame_us_ = sorted[std::min(p95_idx, n - 1u)];
    const std::size_t rank99_1_based = (99u * n + 99u) / 100u;
    const std::size_t p99_idx = rank99_1_based > 0u ? (rank99_1_based - 1u) : 0u;
    p99_frame_us_ = sorted[std::min(p99_idx, n - 1u)];
}

FrameProfilerSnapshot FrameProfiler::snapshot() const noexcept {
    FrameProfilerSnapshot snap;
    snap.sim_us = last_sim_us_;
    snap.ecs_us = last_ecs_us_;
    snap.render_us = last_render_us_;
    snap.audio_us = last_audio_us_;
    snap.frame_total_us = last_frame_total_us_;
    snap.avg_frame_us = avg_frame_us_;
    snap.min_frame_us = min_frame_us_;
    snap.max_frame_us = max_frame_us_;
    snap.p95_frame_us = p95_frame_us_;
    snap.p99_frame_us = p99_frame_us_;
    snap.within_60hz_budget_pct = within_60hz_budget_pct_;
    snap.frame_budget_overrun_count = frame_budget_overrun_count_;
    snap.sample_count = count_;
    const std::size_t oldest =
        (count_ == kFrameProfilerHistoryCapacity) ? head_ : 0u;
    for (std::size_t i = 0u; i < count_; ++i) {
        snap.frame_history_us[i] = history_[(oldest + i) % kFrameProfilerHistoryCapacity];
    }
    return snap;
}

SupervisoryTelemetrySnapshot make_supervisory_telemetry_snapshot(
    const MatchRuntimeState& state,
    const FrameScratchArena& frame_scratch,
    const MatchPersistentArena& match_persistent,
    const PresentationEcsWorld& ecs,
    const IRenderBackend* backend,
    const ClassicShaderPreset& active_shader,
    double fps,
    bool original_rules_locked,
    const FrameProfilerSnapshot* profiler,
    const SupervisoryHotReloadStatus* hot_reload,
    const SupervisoryCustomShaderStatus* custom_shader,
    const SimPresentationEventSummary* sim_events,
    const agy::BossScriptHooksTelemetry* script_hooks) {
    SupervisoryTelemetrySnapshot snap;
    const FrameScratchTelemetry fs = frame_scratch.telemetry();
    snap.frame_index = fs.frame_index;
    snap.fps = fps;
    snap.match_phase_id = static_cast<std::uint16_t>(state.session.phase);
    snap.match_phase_name = phase_label(state.session.phase);
    snap.match_clock = state.session.current.clock.remaining;
    if (state.session.score.has_value()) {
        snap.home_goals = state.session.score->left_goals;
        snap.away_goals = state.session.score->right_goals;
    }
    snap.original_rules_locked = original_rules_locked;
    snap.active_backend = backend != nullptr ? backend->kind() : RenderBackendKind::software_reference;
    snap.active_shader = active_shader.name;
    snap.frame_scratch = fs;
    snap.match_persistent = match_persistent.telemetry();
    const MatchStageSliceCache* cache = match_persistent.stage_cache();
    snap.cached_stage_slices = cache != nullptr ? cache->populated_stage_count : 0u;
    snap.stage_cache = match_persistent.stage_cache_telemetry();
    snap.ecs_transforms = ecs.transforms().size();
    snap.ecs_point_lights = ecs.point_lights().size();
    snap.ecs_spot_lights = ecs.spot_lights().size();
    snap.ecs_emitters = ecs.emitters().size();
    snap.ecs_particles = ecs.particles().size();
    snap.ecs_boss_auras = ecs.boss_auras().size();
    snap.ecs_shockwave_rings = ecs.shockwave_rings().size();
    if (profiler != nullptr) {
        snap.profiler = *profiler;
    }
    snap.arena_telemetry = make_arena_budget_snapshot(
        frame_scratch, match_persistent, snap.profiler.frame_budget_overrun_count);
    const PresentationEcsBudgetMetrics ecs_metrics = ecs.budget_metrics();
    snap.arena_telemetry.peak_lights =
        original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_lights);
    snap.arena_telemetry.peak_particles =
        original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_particles);
    snap.arena_telemetry.peak_shockwaves =
        original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_shockwaves);
    snap.arena_telemetry.peak_auras =
        original_rules_locked ? 0u : static_cast<std::uint32_t>(ecs_metrics.peak_auras);
    snap.arena_telemetry.total_events_dispatched =
        original_rules_locked ? 0u : ecs_metrics.total_events_dispatched;
    snap.arena_telemetry.pool_eviction_count =
        original_rules_locked ? 0u : ecs_metrics.pool_eviction_count;
    const std::uint64_t scene_digest = original_rules_locked
        ? PresentationEcsWorld::baseline_fx_scene_digest()
        : ecs.compute_fx_scene_digest(
              (custom_shader != nullptr && custom_shader->active)
                  ? std::string_view(custom_shader->path)
                  : std::string_view{},
              (custom_shader != nullptr && custom_shader->active)
                  ? custom_shader->source_hash
                  : 0u);
    format_fx_scene_digest_hex(scene_digest, snap.arena_telemetry.fx_scene_digest);
    if (hot_reload != nullptr) {
        snap.hot_reload = *hot_reload;
    }
    if (custom_shader != nullptr) {
        snap.custom_shader = *custom_shader;
    }
    if (sim_events != nullptr) {
        snap.recent_sim_events = *sim_events;
    }
    if (script_hooks != nullptr) {
        snap.script_hooks = *script_hooks;
    }
    snap.weather_blend_pct = original_rules_locked ? 0.0 : static_cast<double>(ecs.weather_blend_pct());
    snap.tension_scalar = original_rules_locked ? 1.0 : static_cast<double>(ecs.tension_scalar());
    snap.render_layers = original_rules_locked ? RenderLayerMask{} : ecs.render_layers();
    snap.shader_tuning = original_rules_locked ? ShaderUniformTuning{} : ecs.shader_tuning();
    snap.shader_morph = original_rules_locked
        ? ShaderUniformMorphSummary{}
        : ecs.shader_morph_summary();
    snap.ambient_rig = original_rules_locked
        ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
        : ecs.ambient_light_rig();
    snap.hd2d_camera = original_rules_locked
        ? RenderPerspectiveCameraSpec{}
        : ecs.hd2d_camera();
    snap.hd2d_camera_preset = original_rules_locked
        ? Hd2dCameraPresetId::classic_flat
        : ecs.hd2d_camera_preset();
    snap.hd2d_camera_preset_custom = original_rules_locked
        ? false
        : ecs.hd2d_camera_preset_is_custom();
    snap.hd2d_camera_morph = original_rules_locked
        ? Hd2dCameraMorphSummary{}
        : ecs.hd2d_camera_morph_summary();
    if (original_rules_locked || snap.hd2d_camera.ground_shadow_strength <= 0.0001f) {
        snap.hd2d_shadow_count = 0u;
    } else if (backend != nullptr && backend->last_hd2d_shadow_count() > 0u) {
        snap.hd2d_shadow_count = static_cast<std::uint32_t>(
            (std::min)(backend->last_hd2d_shadow_count(), kMaxGpuBillboardShadows));
    } else {
        snap.hd2d_shadow_count = static_cast<std::uint32_t>(ecs.active_hd2d_shadow_count());
    }
    snap.sprite_rim = original_rules_locked
        ? RenderSpriteRimSpec{}
        : sanitize_render_sprite_rim(ecs.sprite_rim());
    snap.dof_bloom = original_rules_locked
        ? RenderDofBloomSpec{}
        : sanitize_render_dof_bloom(ecs.dof_bloom());
    snap.color_grade = original_rules_locked
        ? RenderColorGradeSpec{}
        : sanitize_render_color_grade(ecs.color_grade());
    snap.atmosphere = original_rules_locked
        ? RenderAtmosphereSpec{}
        : sanitize_render_atmosphere(ecs.atmosphere());
    snap.camera_track = original_rules_locked
        ? RenderCameraTrackSpec{}
        : ecs.camera_track();
    snap.camera_track_player = original_rules_locked
        ? Hd2dCameraTrackPlayer{}
        : ecs.camera_track_player();
    return snap;
}

void apply_boss_scene_summary_to_ecs(
    const agy::BossEventPackSceneSummary& summary,
    PresentationEcsWorld& ecs,
    bool allow_rebirth_fx) {
    if (!allow_rebirth_fx) {
        return;
    }
    if (summary.has_weather) {
        (void)ecs.apply_weather_effect(summary.weather_kind, summary.weather_intensity, true);
    }
    if (summary.has_ambient_rig &&
        (!summary.has_weather ||
         summary.ambient_rig_id != ambient_light_rig_for_weather(summary.weather_kind) ||
         summary.has_environment)) {
        ecs.set_ambient_light_rig(summary.ambient_rig_id, true, !summary.has_environment);
    }
    if (summary.has_environment) {
        if (!summary.has_weather && !summary.has_ambient_rig) {
            ecs.cancel_weather_cross_fade();
        }
        ecs.environment_lights().upsert(kEnvironmentEntityId, summary.environment);
    }
    if (summary.has_render_layers) {
        ecs.set_render_layers(summary.render_layers, true);
    }
    if (summary.has_shader_uniforms) {
        ecs.set_shader_tuning(summary.shader_uniforms, true, summary.shader_morph_frames);
    }
    if (summary.has_camera_director) {
        if (summary.camera_director_active) {
            ecs.set_camera_override(
                summary.camera_zoom,
                summary.camera_pan_x,
                summary.camera_pan_y,
                true);
        } else {
            ecs.clear_camera_override();
        }
    }
    bool camera_track_already_matching = false;
    if (summary.has_camera_track) {
        const std::uint32_t target_seek =
            summary.has_camera_track_seek ? summary.camera_track_seek_frame : 0u;
        const Hd2dCameraTrackPlayer& cur_p = ecs.camera_track_player();
        camera_track_already_matching =
            camera_tracks_equal(ecs.camera_track(), summary.camera_track) &&
            cur_p.current_frame == target_seek &&
            cur_p.triggered_by_boss == summary.camera_track_triggered_by_boss &&
            cur_p.blend_frames_total == summary.camera_track_blend_frames &&
            cur_p.active_priority == summary.camera_track_priority &&
            std::string_view(cur_p.triggered_rule_id.data()) ==
                summary.camera_track_triggered_rule_id;
    }
    if (summary.has_hd2d_camera ||
        (summary.has_hd2d_camera_preset && !summary.hd2d_camera_preset_custom) ||
        summary.has_sprite_rim ||
        summary.has_dof_bloom ||
        summary.has_color_grade ||
        summary.has_atmosphere) {
        const bool has_cam =
            !camera_track_already_matching &&
            (summary.has_hd2d_camera ||
             (summary.has_hd2d_camera_preset && !summary.hd2d_camera_preset_custom));
        const RenderPerspectiveCameraSpec cam_target = summary.has_hd2d_camera
            ? summary.hd2d_camera
            : make_hd2d_camera_preset(summary.hd2d_camera_preset);
        std::uint32_t eff_morph_frames = summary.hd2d_camera_morph_frames;
        if (eff_morph_frames == 0u &&
            summary.has_hd2d_camera_morph &&
            summary.hd2d_camera_morph.active &&
            summary.hd2d_camera_morph.remaining_frames > 0u) {
            eff_morph_frames = static_cast<std::uint32_t>(summary.hd2d_camera_morph.remaining_frames);
        }
        const RenderDofBloomSpec neutral_db{};
        const RenderDofBloomSpec* opt_db = summary.has_dof_bloom
            ? &summary.dof_bloom
            : ((summary.has_hd2d_camera || summary.has_look_bundle || summary.has_sprite_rim ||
                summary.has_color_grade || summary.has_atmosphere)
                   ? &neutral_db
                   : nullptr);
        const RenderColorGradeSpec neutral_cg{};
        const RenderColorGradeSpec* opt_cg = summary.has_color_grade
            ? &summary.color_grade
            : ((summary.has_hd2d_camera || summary.has_look_bundle || summary.has_sprite_rim ||
                summary.has_dof_bloom || summary.has_atmosphere)
                   ? &neutral_cg
                   : nullptr);
        const RenderAtmosphereSpec neutral_at{};
        const RenderAtmosphereSpec* opt_at = summary.has_atmosphere
            ? &summary.atmosphere
            : ((summary.has_hd2d_camera || summary.has_look_bundle || summary.has_sprite_rim ||
                summary.has_dof_bloom || summary.has_color_grade)
                   ? &neutral_at
                   : nullptr);
        ecs.set_hd2d_camera_and_sprite_rim(
            has_cam ? &cam_target : nullptr,
            summary.has_sprite_rim ? &summary.sprite_rim : nullptr,
            true,
            eff_morph_frames,
            opt_db,
            opt_cg,
            opt_at);
    }
    if (summary.has_look_bundle && summary.look_bundle_name != "classic_flat") {
        ecs.set_look_bundle_name(summary.look_bundle_name, true);
    } else {
        ecs.set_look_bundle_name({}, true);
    }
    if (summary.has_camera_track) {
        const std::uint32_t target_seek =
            summary.has_camera_track_seek ? summary.camera_track_seek_frame : 0u;
        const Hd2dCameraTrackPlayer& cur_p = ecs.camera_track_player();
        const bool already_matching =
            camera_tracks_equal(ecs.camera_track(), summary.camera_track) &&
            cur_p.current_frame == target_seek &&
            cur_p.triggered_by_boss == summary.camera_track_triggered_by_boss &&
            cur_p.blend_frames_total == summary.camera_track_blend_frames &&
            cur_p.active_priority == summary.camera_track_priority &&
            std::string_view(cur_p.triggered_rule_id.data()) ==
                summary.camera_track_triggered_rule_id;
        if (!already_matching) {
            if (summary.camera_track_triggered_by_boss &&
                !summary.camera_track.custom &&
                summary.camera_track.beat_id != Hd2dCameraTrackBeatId::none) {
                (void)ecs.trigger_boss_camera_track_beat(
                    summary.camera_track.beat_id,
                    true,
                    summary.camera_track_priority,
                    summary.camera_track_blend_frames,
                    summary.camera_track.loop,
                    summary.camera_track_triggered_rule_id);
                if (summary.has_camera_track_seek) {
                    ecs.seek_camera_track_frame(summary.camera_track_seek_frame, true);
                }
            } else {
                ecs.set_camera_track(
                    summary.camera_track,
                    true,
                    target_seek);
            }
        }
    }
    if (summary.has_lights) {
        ecs.point_lights().clear();
        ecs.spot_lights().clear();
        for (const auto& l : summary.lights) {
            ecs.transforms().upsert(l.entity_id, Transform2D{
                l.x, l.y, 1.0f, 1.0f, 0.0f, 5u
            });
            if (l.is_spot) {
                SpotLight2D sp{};
                sp.offset_x = l.offset_x;
                sp.offset_y = l.offset_y;
                sp.direction_rad = l.direction_rad;
                sp.cone_half_angle_rad = l.cone_half_angle_rad;
                sp.softness = l.softness;
                sp.range = l.range_or_radius;
                sp.intensity = l.intensity;
                sp.r = l.r;
                sp.g = l.g;
                sp.b = l.b;
                sp.active = l.active;
                sp.attached_player_id = l.attached_player_id;
                ecs.spot_lights().upsert(l.entity_id, sp);
            } else {
                PointLight2D pt{};
                pt.offset_x = l.offset_x;
                pt.offset_y = l.offset_y;
                pt.radius = l.range_or_radius;
                pt.intensity = l.intensity;
                pt.r = l.r;
                pt.g = l.g;
                pt.b = l.b;
                pt.active = l.active;
                pt.attached_player_id = l.attached_player_id;
                ecs.point_lights().upsert(l.entity_id, pt);
            }
        }
    }
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_diff_fx_scene_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    bool original_rules_locked,
    const PresentationEcsWorld* external_ecs,
    const agy::BossEventRuleDispatcher* external_dispatcher,
    const HotReloadWatcher* external_watcher,
    const SupervisoryCustomShaderStatus& latest_custom_shader) {
    for (const auto& kv : params.object_value) {
        if (kv.first != "scene_json" && kv.first != "json") {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "Unknown diff_fx_scene parameter: " + kv.first);
        }
    }
    const ClassicJsonValue* scene_val = params.find("scene_json");
    const ClassicJsonValue* alias_val = params.find("json");
    if (scene_val != nullptr && alias_val != nullptr) {
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "diff_fx_scene accepts scene_json or json, not both");
    }
    const ClassicJsonValue* json_val = scene_val != nullptr ? scene_val : alias_val;
    if (json_val == nullptr || json_val->type != ClassicJsonType::string ||
        json_val->string_value.empty() ||
        json_val->string_value.size() > 65536u) {
        return make_jsonrpc_error(
            id_val,
            kJsonRpcInvalidParams,
            "diff_fx_scene requires non-empty 'scene_json' string <= 64 KiB");
    }

    auto payload = std::make_unique<SupervisorySceneImportPayload>();
    std::string parse_err;
    if (!agy::parse_boss_event_rules_json(
            json_val->string_value,
            payload->rules,
            payload->rule_count,
            &payload->lighting_schedule,
            &payload->particle_emitters,
            &payload->pitch_zones,
            &payload->summary,
            parse_err)) {
        return make_jsonrpc_error(
            id_val,
            kJsonRpcInvalidParams,
            parse_err.empty() ? "Invalid diff_fx_scene JSON payload" : parse_err);
    }

    std::string shader_err;
    if (!validate_scene_custom_shader(payload->summary, external_watcher, shader_err)) {
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, shader_err);
    }

    auto baseline_ecs = std::make_unique<PresentationEcsWorld>();
    auto baseline_disp = std::make_unique<agy::BossEventRuleDispatcher>();
    const PresentationEcsWorld& live_ecs =
        (!original_rules_locked && external_ecs != nullptr) ? *external_ecs : *baseline_ecs;
    const agy::BossEventRuleDispatcher& live_disp =
        (!original_rules_locked && external_dispatcher != nullptr)
            ? *external_dispatcher
            : *baseline_disp;

    auto cand_ecs = std::make_unique<PresentationEcsWorld>();
    if (!original_rules_locked && external_ecs != nullptr) {
        const StadiumWeatherState& w = live_ecs.weather_state();
        if (w.kind != StadiumWeatherKind::clear || w.intensity > 0.0f) {
            (void)cand_ecs->apply_weather_effect(w.kind, w.intensity, true);
        }
        cand_ecs->set_lighting_schedule(live_ecs.lighting_schedule(), true);
        cand_ecs->set_particle_emitter_profiles(live_ecs.particle_emitter_profiles(), true);
        cand_ecs->set_render_layers(live_ecs.render_layers(), true);
        cand_ecs->set_shader_tuning(live_ecs.shader_tuning(), true);
        cand_ecs->set_ambient_light_rig(live_ecs.ambient_light_rig().id, true, false);
        const CameraDirectorOverride& cam = live_ecs.camera_override();
        if (cam.active) {
            cand_ecs->set_camera_override(cam.zoom, cam.pan_x, cam.pan_y, true);
        }
        cand_ecs->set_hd2d_camera_and_sprite_rim(
            &live_ecs.hd2d_camera(),
            &live_ecs.sprite_rim(),
            true,
            0u,
            &live_ecs.dof_bloom(),
            &live_ecs.color_grade(),
            &live_ecs.atmosphere());
        if (live_ecs.camera_track().keyframe_count > 0u) {
            cand_ecs->restore_camera_track_state(
                live_ecs.camera_track(),
                live_ecs.camera_track_player(),
                true);
        }
        if (const auto env_opt = live_ecs.environment_lights().read(kEnvironmentEntityId)) {
            cand_ecs->environment_lights().upsert(kEnvironmentEntityId, *env_opt);
        }
        for (const EntityId eid : live_ecs.point_lights().entities) {
            if (const auto tr = live_ecs.transforms().read(eid)) {
                cand_ecs->transforms().upsert(eid, *tr);
            }
            if (const auto pl = live_ecs.point_lights().read(eid)) {
                (void)cand_ecs->point_lights().upsert(eid, *pl);
            }
        }
        for (const EntityId eid : live_ecs.spot_lights().entities) {
            if (const auto tr = live_ecs.transforms().read(eid)) {
                cand_ecs->transforms().upsert(eid, *tr);
            }
            if (const auto sp = live_ecs.spot_lights().read(eid)) {
                (void)cand_ecs->spot_lights().upsert(eid, *sp);
            }
        }
    }
    cand_ecs->set_lighting_schedule(payload->lighting_schedule, true);
    cand_ecs->set_particle_emitter_profiles(payload->particle_emitters, true);
    agy::BossEventPackSceneSummary diff_summary = payload->summary;
    if (!original_rules_locked && external_ecs != nullptr && diff_summary.has_weather &&
        live_ecs.weather_state().kind == diff_summary.weather_kind &&
        !float_differs(live_ecs.weather_state().intensity, diff_summary.weather_intensity)) {
        diff_summary.has_weather = false;
    }
    apply_boss_scene_summary_to_ecs(diff_summary, *cand_ecs, true);

    const bool live_shader_active =
        (!original_rules_locked && latest_custom_shader.active);
    const std::string live_shader_path =
        live_shader_active ? latest_custom_shader.path : std::string{};
    const std::uint64_t live_shader_hash =
        live_shader_active ? latest_custom_shader.source_hash : 0u;

    bool cand_shader_active = live_shader_active;
    std::string cand_shader_path = live_shader_path;
    std::uint64_t cand_shader_hash = live_shader_hash;
    if (payload->summary.has_custom_shader) {
        if (payload->summary.custom_shader_active) {
            cand_shader_active = true;
            cand_shader_path = payload->summary.custom_shader_path;
            cand_shader_hash = payload->summary.custom_shader_source_hash;
        } else {
            cand_shader_active = false;
            cand_shader_path.clear();
            cand_shader_hash = 0u;
        }
    }

    const std::uint64_t live_digest_val =
        (!original_rules_locked && external_ecs != nullptr)
            ? live_ecs.compute_fx_scene_digest(
                  live_shader_active ? std::string_view(live_shader_path) : std::string_view{},
                  live_shader_hash)
            : PresentationEcsWorld::baseline_fx_scene_digest();
    const std::uint64_t cand_digest_val = cand_ecs->compute_fx_scene_digest(
        cand_shader_active ? std::string_view(cand_shader_path) : std::string_view{},
        cand_shader_hash);

    std::array<char, 17> live_digest_hex{};
    std::array<char, 17> cand_digest_hex{};
    format_fx_scene_digest_hex(live_digest_val, live_digest_hex);
    format_fx_scene_digest_hex(cand_digest_val, cand_digest_hex);

    const ParticleEmitterProfileTable& live_emitters =
        (!original_rules_locked && external_ecs != nullptr)
            ? live_ecs.particle_emitter_profiles()
            : live_disp.emitter_profiles();

    const StadiumWeatherState& lw = live_ecs.weather_state();
    const StadiumWeatherState& cw = cand_ecs->weather_state();
    const bool weather_changed =
        (lw.kind != cw.kind) || float_differs(lw.intensity, cw.intensity);
    const bool shader_changed =
        (live_shader_active != cand_shader_active) ||
        (live_shader_hash != cand_shader_hash) ||
        (live_shader_path != cand_shader_path);
    const ShaderUniformTuning& lu = live_ecs.shader_tuning();
    const ShaderUniformTuning& cu = cand_ecs->shader_tuning();
    const bool uniforms_changed =
        float_differs(lu.bloom_boost, cu.bloom_boost) ||
        float_differs(lu.vignette_strength, cu.vignette_strength) ||
        float_differs(lu.grade_warmth, cu.grade_warmth);
    const CameraDirectorOverride& lc = live_ecs.camera_override();
    const CameraDirectorOverride& cc = cand_ecs->camera_override();
    const bool camera_changed =
        (lc.active != cc.active) ||
        (cc.active && (float_differs(lc.zoom, cc.zoom) ||
                       float_differs(lc.pan_x, cc.pan_x) ||
                       float_differs(lc.pan_y, cc.pan_y)));
    const RenderLayerMask& ll = live_ecs.render_layers();
    const RenderLayerMask& cl = cand_ecs->render_layers();
    const bool render_layers_changed =
        (ll.lights != cl.lights) ||
        (ll.particles != cl.particles) ||
        (ll.shockwaves != cl.shockwaves) ||
        (ll.weather != cl.weather) ||
        (ll.custom_shader != cl.custom_shader);

    const EnvironmentLightingState le = live_ecs.active_environment_lighting();
    const EnvironmentLightingState ce = cand_ecs->active_environment_lighting();
    const bool environment_changed =
        float_differs(le.ambient_r, ce.ambient_r) ||
        float_differs(le.ambient_g, ce.ambient_g) ||
        float_differs(le.ambient_b, ce.ambient_b) ||
        float_differs(le.ambient_intensity, ce.ambient_intensity) ||
        float_differs(le.flash_alpha, ce.flash_alpha) ||
        float_differs(le.vignette_boost, ce.vignette_boost) ||
        float_differs(le.desaturate, ce.desaturate) ||
        float_differs(le.chromatic_pulse, ce.chromatic_pulse) ||
        float_differs(le.contrast_boost, ce.contrast_boost);

    const bool r_changed = rules_differ(live_disp, payload->rules, payload->rule_count);
    const bool e_changed = emitters_differ(live_emitters, payload->particle_emitters);
    const bool z_changed = zones_differ(live_disp.pitch_zones(), payload->pitch_zones);
    const bool l_changed = lights_differ(live_ecs, *cand_ecs);
    const bool sched_changed = lighting_schedules_differ(
        live_ecs.lighting_schedule(), cand_ecs->lighting_schedule());
    const AmbientLightRigPreset& lr = live_ecs.ambient_light_rig();
    const AmbientLightRigPreset& cr = cand_ecs->ambient_light_rig();
    const bool ambient_rig_changed =
        (lr.id != cr.id) ||
        (lr.floodlight_count != cr.floodlight_count) ||
        float_differs(lr.ambient_r, cr.ambient_r) ||
        float_differs(lr.ambient_g, cr.ambient_g) ||
        float_differs(lr.ambient_b, cr.ambient_b) ||
        float_differs(lr.ambient_intensity, cr.ambient_intensity) ||
        float_differs(lr.floodlight_scalar, cr.floodlight_scalar) ||
        float_differs(lr.desaturate, cr.desaturate) ||
        float_differs(lr.vignette_boost, cr.vignette_boost);
    auto morph_summaries_differ = [&](
        bool a_act, std::uint16_t a_rem, std::uint16_t a_tot, float a_pct,
        bool b_act, std::uint16_t b_rem, std::uint16_t b_tot, float b_pct) {
        return (a_act != b_act) ||
               (a_rem != b_rem) ||
               (a_tot != b_tot) ||
               float_differs(a_pct, b_pct);
    };
    const ShaderUniformMorphSummary lsm = live_ecs.shader_morph_summary();
    const ShaderUniformMorphSummary csm = payload->summary.has_shader_morph
        ? payload->summary.shader_morph
        : ((payload->summary.shader_morph_frames > 0u)
               ? ShaderUniformMorphSummary{
                     true,
                     static_cast<std::uint16_t>(payload->summary.shader_morph_frames),
                     static_cast<std::uint16_t>(payload->summary.shader_morph_frames),
                     0.0f}
               : ShaderUniformMorphSummary{});
    const bool shader_morph_changed = morph_summaries_differ(
        lsm.active, lsm.remaining_frames, lsm.total_frames, lsm.progress_pct,
        csm.active, csm.remaining_frames, csm.total_frames, csm.progress_pct);
    const RenderPerspectiveCameraSpec& lh = live_ecs.hd2d_camera();
    const RenderPerspectiveCameraSpec& ch = cand_ecs->hd2d_camera();
    const bool hd2d_camera_changed = hd2d_cameras_differ(lh, ch);
    const bool hd2d_camera_preset_changed =
        (live_ecs.hd2d_camera_preset_label() != cand_ecs->hd2d_camera_preset_label());
    const Hd2dCameraMorphSummary lhm = live_ecs.hd2d_camera_morph_summary();
    const Hd2dCameraMorphSummary chm = payload->summary.has_hd2d_camera_morph
        ? payload->summary.hd2d_camera_morph
        : ((payload->summary.hd2d_camera_morph_frames > 0u)
               ? Hd2dCameraMorphSummary{
                     true,
                     static_cast<std::uint16_t>(payload->summary.hd2d_camera_morph_frames),
                     static_cast<std::uint16_t>(payload->summary.hd2d_camera_morph_frames),
                     0.0f}
               : Hd2dCameraMorphSummary{});
    const bool hd2d_camera_morph_changed = morph_summaries_differ(
        lhm.active, lhm.remaining_frames, lhm.total_frames, lhm.progress_pct,
        chm.active, chm.remaining_frames, chm.total_frames, chm.progress_pct);
    const bool sprite_rim_changed = sprite_rims_differ(
        live_ecs.sprite_rim(), cand_ecs->sprite_rim());
    const bool dof_bloom_changed = dof_blooms_differ(
        live_ecs.dof_bloom(), cand_ecs->dof_bloom());
    const bool color_grade_changed = color_grades_differ(
        live_ecs.color_grade(), cand_ecs->color_grade());
    const bool atmosphere_changed = atmospheres_differ(
        live_ecs.atmosphere(), cand_ecs->atmosphere());
    const bool camera_track_changed =
        !camera_tracks_equal(live_ecs.camera_track(), cand_ecs->camera_track()) ||
        live_ecs.camera_track_player().active != cand_ecs->camera_track_player().active ||
        live_ecs.camera_track_player().current_frame != cand_ecs->camera_track_player().current_frame ||
        live_ecs.camera_track_player().triggered_by_boss != cand_ecs->camera_track_player().triggered_by_boss ||
        live_ecs.camera_track_player().active_priority != cand_ecs->camera_track_player().active_priority ||
        live_ecs.camera_track_player().blend_frames_total != cand_ecs->camera_track_player().blend_frames_total ||
        std::string_view(live_ecs.camera_track_player().triggered_rule_id.data()) !=
            std::string_view(cand_ecs->camera_track_player().triggered_rule_id.data());
    const bool look_bundle_name_changed =
        (live_ecs.effective_look_bundle_name() != cand_ecs->effective_look_bundle_name());
    const bool look_bundle_changed =
        look_bundle_name_changed ||
        hd2d_camera_changed ||
        hd2d_camera_preset_changed ||
        camera_track_changed ||
        sprite_rim_changed ||
        dof_bloom_changed ||
        color_grade_changed ||
        atmosphere_changed ||
        environment_changed ||
        ambient_rig_changed;
    const bool digest_match = (live_digest_val == cand_digest_val);

    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"schema_version\":1";
    res += ",\"original_rules_locked\":" + std::string(original_rules_locked ? "true" : "false");
    res += ",\"digest_match\":" + std::string(digest_match ? "true" : "false");
    res += ",\"live_digest\":" + json_escape(std::string_view(live_digest_hex.data()));
    res += ",\"candidate_digest\":" + json_escape(std::string_view(cand_digest_hex.data()));
    res += ",\"rules_changed\":" + std::string(r_changed ? "true" : "false");
    res += ",\"emitters_changed\":" + std::string(e_changed ? "true" : "false");
    res += ",\"zones_changed\":" + std::string(z_changed ? "true" : "false");
    res += ",\"weather_changed\":" + std::string(weather_changed ? "true" : "false");
    res += ",\"shader_changed\":" + std::string(shader_changed ? "true" : "false");
    res += ",\"uniforms_changed\":" + std::string(uniforms_changed ? "true" : "false");
    res += ",\"lights_changed\":" + std::string(l_changed ? "true" : "false");
    res += ",\"camera_changed\":" + std::string(camera_changed ? "true" : "false");
    res += ",\"render_layers_changed\":" + std::string(render_layers_changed ? "true" : "false");
    res += ",\"lighting_schedule_changed\":" + std::string(sched_changed ? "true" : "false");
    res += ",\"environment_changed\":" + std::string(environment_changed ? "true" : "false");
    res += ",\"ambient_rig_changed\":" + std::string(ambient_rig_changed ? "true" : "false");
    res += ",\"shader_morph_changed\":" + std::string(shader_morph_changed ? "true" : "false");
    res += ",\"hd2d_camera_changed\":" + std::string(hd2d_camera_changed ? "true" : "false");
    res += ",\"hd2d_camera_preset_changed\":" + std::string(hd2d_camera_preset_changed ? "true" : "false");
    res += ",\"hd2d_camera_morph_changed\":" + std::string(hd2d_camera_morph_changed ? "true" : "false");
    res += ",\"sprite_rim_changed\":" + std::string(sprite_rim_changed ? "true" : "false");
    res += ",\"dof_bloom_changed\":" + std::string(dof_bloom_changed ? "true" : "false");
    res += ",\"color_grade_changed\":" + std::string(color_grade_changed ? "true" : "false");
    res += ",\"atmosphere_changed\":" + std::string(atmosphere_changed ? "true" : "false");
    res += ",\"camera_track_changed\":" + std::string(camera_track_changed ? "true" : "false");
    res += ",\"look_bundle_changed\":" + std::string(look_bundle_changed ? "true" : "false");
    res += ",\"look_bundle_name_changed\":" + std::string(look_bundle_name_changed ? "true" : "false");
    res += ",\"candidate_rules_count\":" + std::to_string(payload->rule_count);
    res += ",\"candidate_emitters_count\":" + std::to_string(payload->particle_emitters.count);
    res += ",\"candidate_zones_count\":" + std::to_string(payload->pitch_zones.count);
    res += ",\"candidate_lights_count\":" +
        std::to_string(cand_ecs->point_lights().size() + cand_ecs->spot_lights().size());
    res += "}";
    return make_jsonrpc_result(id_val, res);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_export_fx_scene_json_rpc(
    const ClassicJsonValue* id_val,
    const std::string& method,
    const ClassicJsonValue& params,
    bool original_rules_locked,
    const PresentationEcsWorld* external_ecs,
    const agy::BossEventRuleDispatcher* external_dispatcher,
    const SupervisoryTelemetrySnapshot& latest_telemetry,
    const std::string& latest_look_bundle_name) {
    if (!params.object_value.empty()) {
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, method + " does not accept parameters");
    }
    auto build_export = [&]() -> std::string {
        auto empty_disp = std::make_unique<agy::BossEventRuleDispatcher>();
        const agy::BossEventRuleDispatcher& disp =
            external_dispatcher != nullptr ? *external_dispatcher : *empty_disp;
        if (external_ecs != nullptr) {
            return agy::serialize_boss_event_pack_json(disp, *external_ecs);
        }
        const StadiumWeatherState w{};
        const EnvironmentLightingState env{};
        const ShaderUniformTuning su{};
        const AmbientLightRigPreset ar = original_rules_locked
            ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
            : latest_telemetry.ambient_rig;
        const ShaderUniformMorphSummary sm = original_rules_locked
            ? ShaderUniformMorphSummary{}
            : latest_telemetry.shader_morph;
        const RenderPerspectiveCameraSpec hc = original_rules_locked
            ? RenderPerspectiveCameraSpec{}
            : latest_telemetry.hd2d_camera;
        const std::string_view hp = hd2d_preset_label_for(
            latest_telemetry.hd2d_camera_preset,
            latest_telemetry.hd2d_camera_preset_custom,
            original_rules_locked);
        const Hd2dCameraMorphSummary hm = original_rules_locked
            ? Hd2dCameraMorphSummary{}
            : latest_telemetry.hd2d_camera_morph;
        const RenderSpriteRimSpec sr = original_rules_locked
            ? RenderSpriteRimSpec{}
            : latest_telemetry.sprite_rim;
        const RenderDofBloomSpec db = original_rules_locked
            ? RenderDofBloomSpec{}
            : latest_telemetry.dof_bloom;
        const RenderColorGradeSpec cg = original_rules_locked
            ? RenderColorGradeSpec{}
            : latest_telemetry.color_grade;
        const RenderAtmosphereSpec at = original_rules_locked
            ? RenderAtmosphereSpec{}
            : latest_telemetry.atmosphere;
        const RenderCameraTrackSpec ct = original_rules_locked
            ? RenderCameraTrackSpec{}
            : latest_telemetry.camera_track;
        const Hd2dCameraTrackPlayer ctp = original_rules_locked
            ? Hd2dCameraTrackPlayer{}
            : latest_telemetry.camera_track_player;
        const std::string_view bn = original_rules_locked
            ? std::string_view("classic_flat")
            : (latest_look_bundle_name.empty() ? hp : std::string_view(latest_look_bundle_name));
        return agy::serialize_boss_event_pack_json(
            disp, nullptr, nullptr, &w, &env, &su, &ar, &sm, &hc, &hm, hp, &sr, bn, &db, &cg, &at, &ct, &ctp);
    };
    const std::string exported = build_export();
    std::array<char, 17> digest_hex{};
    const std::uint64_t digest_val =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->compute_fx_scene_digest(
                  latest_telemetry.custom_shader.active
                      ? std::string_view(latest_telemetry.custom_shader.path)
                      : std::string_view{},
                  latest_telemetry.custom_shader.active
                      ? latest_telemetry.custom_shader.source_hash
                      : 0u)
            : PresentationEcsWorld::baseline_fx_scene_digest();
    format_fx_scene_digest_hex(digest_val, digest_hex);
    const AmbientLightRigPreset exp_rig =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->ambient_light_rig()
            : (original_rules_locked
                   ? make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight)
                   : latest_telemetry.ambient_rig);
    const ShaderUniformMorphSummary exp_morph =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->shader_morph_summary()
            : (original_rules_locked
                   ? ShaderUniformMorphSummary{}
                   : latest_telemetry.shader_morph);
    const RenderPerspectiveCameraSpec exp_hd2d =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->hd2d_camera()
            : (original_rules_locked
                   ? RenderPerspectiveCameraSpec{}
                   : latest_telemetry.hd2d_camera);
    const std::string_view exp_hd2d_preset = original_rules_locked
        ? std::string_view("classic_flat")
        : ((external_ecs != nullptr)
               ? external_ecs->hd2d_camera_preset_label()
               : hd2d_preset_label_for(
                     latest_telemetry.hd2d_camera_preset,
                     latest_telemetry.hd2d_camera_preset_custom,
                     false));
    const Hd2dCameraMorphSummary exp_hd2d_morph =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->hd2d_camera_morph_summary()
            : (original_rules_locked
                   ? Hd2dCameraMorphSummary{}
                   : latest_telemetry.hd2d_camera_morph);
    const RenderSpriteRimSpec exp_rim =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->sprite_rim()
            : (original_rules_locked
                   ? RenderSpriteRimSpec{}
                   : latest_telemetry.sprite_rim);
    const RenderDofBloomSpec exp_db =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->dof_bloom()
            : (original_rules_locked
                   ? RenderDofBloomSpec{}
                   : latest_telemetry.dof_bloom);
    const RenderColorGradeSpec exp_cg =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->color_grade()
            : (original_rules_locked
                   ? RenderColorGradeSpec{}
                   : latest_telemetry.color_grade);
    const RenderAtmosphereSpec exp_at =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->atmosphere()
            : (original_rules_locked
                   ? RenderAtmosphereSpec{}
                   : latest_telemetry.atmosphere);
    const RenderCameraTrackSpec exp_ct =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->camera_track()
            : (original_rules_locked
                   ? RenderCameraTrackSpec{}
                   : latest_telemetry.camera_track);
    const Hd2dCameraTrackPlayer exp_ctp =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->camera_track_player()
            : (original_rules_locked
                   ? Hd2dCameraTrackPlayer{}
                   : latest_telemetry.camera_track_player);
    const std::string_view exp_bundle_name = original_rules_locked
        ? std::string_view("classic_flat")
        : ((external_ecs != nullptr)
               ? external_ecs->effective_look_bundle_name()
               : (latest_look_bundle_name.empty() ? exp_hd2d_preset : std::string_view(latest_look_bundle_name)));
    const EnvironmentLightingState exp_env =
        (!original_rules_locked && external_ecs != nullptr)
            ? external_ecs->active_environment_lighting()
            : EnvironmentLightingState{};
    std::string res = "{\"schema_version\":1,\"dispatcher_attached\":";
    res += (external_dispatcher != nullptr ? "true" : "false");
    res += ",\"ecs_attached\":";
    res += (external_ecs != nullptr ? "true" : "false");
    res += ",\"fx_scene_digest\":";
    res += json_escape(std::string_view(digest_hex.data()));
    res += ",\"ambient_rig\":" + serialize_ambient_light_rig_preset(exp_rig, original_rules_locked);
    res += ",\"shader_morph\":" + serialize_shader_morph_summary(exp_morph, original_rules_locked);
    res += ",\"hd2d_camera\":" + serialize_hd2d_camera_spec(exp_hd2d, original_rules_locked);
    res += ",\"hd2d_camera_preset\":" + json_escape(exp_hd2d_preset);
    res += ",\"hd2d_camera_morph\":" +
        serialize_hd2d_camera_morph_summary(exp_hd2d_morph, original_rules_locked);
    res += ",\"sprite_rim\":" + serialize_sprite_rim_spec(exp_rim, original_rules_locked);
    res += ",\"dof_bloom\":" + serialize_dof_bloom_spec(exp_db, original_rules_locked);
    res += ",\"color_grade\":" + serialize_color_grade_spec(exp_cg, original_rules_locked);
    res += ",\"atmosphere\":" + serialize_atmosphere_spec(exp_at, original_rules_locked);
    agy::detail::append_camera_track_json(res, exp_ct, &exp_ctp);
    res += ",\"hd2d_look_bundle\":{\"name\":" + json_escape(exp_bundle_name);
    res += ",\"hd2d_camera_preset\":" + json_escape(exp_hd2d_preset);
    res += ",\"hd2d_camera\":" + serialize_hd2d_camera_spec(exp_hd2d, original_rules_locked);
    res += ",\"dof_bloom\":" + serialize_dof_bloom_spec(exp_db, original_rules_locked);
    res += ",\"color_grade\":" + serialize_color_grade_spec(exp_cg, original_rules_locked);
    res += ",\"atmosphere\":" + serialize_atmosphere_spec(exp_at, original_rules_locked);
    res += ",\"sprite_rim\":" + serialize_sprite_rim_spec(exp_rim, original_rules_locked);
    res += ",\"env_lighting\":{\"ambient_rig\":" + json_escape(ambient_light_rig_preset_name(exp_rig.id));
    res += ",\"ambient_r\":" + format_double(exp_env.ambient_r);
    res += ",\"ambient_g\":" + format_double(exp_env.ambient_g);
    res += ",\"ambient_b\":" + format_double(exp_env.ambient_b);
    res += ",\"ambient_intensity\":" + format_double(exp_env.ambient_intensity);
    res += ",\"vignette_boost\":" + format_double(exp_env.vignette_boost);
    res += ",\"desaturate\":" + format_double(exp_env.desaturate);
    res += ",\"chromatic_pulse\":" + format_double(exp_env.chromatic_pulse);
    res += ",\"contrast_boost\":" + format_double(exp_env.contrast_boost);
    res += "}}";
    res += ",\"json\":";
    res += json_escape(exported);
    res += "}";
    return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
std::string handle_set_pitch_zone_rpc(
    const ClassicJsonValue* id_val,
    const std::string& method,
    const ClassicJsonValue& params,
    const PresentationEcsWorld* external_ecs,
    const agy::BossEventRuleDispatcher* external_boss_dispatcher,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, method + " dry_run must be a boolean");
    }
    auto fail_zone = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    for (const auto& kv : params.object_value) {
        if (kv.first != "id" &&
            kv.first != "min_x" &&
            kv.first != "max_x" &&
            kv.first != "min_y" &&
            kv.first != "max_y" &&
            kv.first != "require_possession" &&
            kv.first != "cooldown_frames" &&
            kv.first != "archetype" &&
            kv.first != "emitter_id" &&
            kv.first != "enabled" &&
            kv.first != "priority" &&
            kv.first != "ambient_rig" &&
            kv.first != "morph_frames" &&
            kv.first != "hd2d_morph_frames" &&
            kv.first != "shader_uniforms" &&
            kv.first != "hd2d_camera" &&
            kv.first != "hd2d_camera_preset" &&
            kv.first != "sprite_rim" &&
            kv.first != "dry_run") {
            return fail_zone("Unknown " + method + " parameter: " + kv.first);
        }
    }

    agy::PitchTriggerZone z{};
    const ClassicJsonValue* id_param = params.find("id");
    if (id_param == nullptr || id_param->type != ClassicJsonType::string ||
        id_param->string_value.empty() ||
        id_param->string_value.size() >= z.id.size() ||
        contains_control_chars(id_param->string_value)) {
        return fail_zone("set_pitch_zone requires id string (1..47 chars)");
    }
    std::memcpy(z.id.data(), id_param->string_value.data(), id_param->string_value.size());
    z.id[id_param->string_value.size()] = '\0';

    auto read_required_coord = [&](const char* key, std::uint8_t& dst) -> bool {
        const ClassicJsonValue* cv = params.find(key);
        if (cv == nullptr || cv->type != ClassicJsonType::number || !cv->is_integer ||
            cv->int_value < 0 || cv->int_value > 255) {
            return false;
        }
        dst = static_cast<std::uint8_t>(cv->int_value);
        return true;
    };
    if (!read_required_coord("min_x", z.min_x) ||
        !read_required_coord("max_x", z.max_x) ||
        !read_required_coord("min_y", z.min_y) ||
        !read_required_coord("max_y", z.max_y) ||
        z.min_x > z.max_x ||
        z.min_y > z.max_y) {
        return fail_zone(
            "set_pitch_zone requires integer min_x<=max_x and min_y<=max_y in 0..255");
    }

    const ClassicJsonValue* arch_val = params.find("archetype");
    if (arch_val == nullptr || arch_val->type != ClassicJsonType::string ||
        !agy::parse_boss_moment_archetype(arch_val->string_value, z.archetype)) {
        return fail_zone("set_pitch_zone requires valid archetype string");
    }

    if (!read_bool_opt(params, "require_possession", z.require_possession) ||
        !read_bool_opt(params, "enabled", z.enabled)) {
        return fail_zone("set_pitch_zone require_possession/enabled must be booleans");
    }
    if (!read_u32_opt(params, "cooldown_frames", 0u, 6000u, z.cooldown_frames)) {
        return fail_zone("set_pitch_zone cooldown_frames must be integer in 0..6000");
    }
    if (const ClassicJsonValue* prio_val = params.find("priority")) {
        if (prio_val->type != ClassicJsonType::number || !prio_val->is_integer ||
            prio_val->int_value < -1000 || prio_val->int_value > 1000) {
            return fail_zone("set_pitch_zone priority must be integer in -1000..1000");
        }
        z.priority = static_cast<std::int16_t>(prio_val->int_value);
    }

    if (const ClassicJsonValue* rig_val = params.find("ambient_rig")) {
        if (rig_val->type != ClassicJsonType::null_value) {
            if (rig_val->type != ClassicJsonType::string ||
                !parse_ambient_light_rig_preset(rig_val->string_value, z.ambient_rig_override)) {
                return fail_zone(
                    "set_pitch_zone invalid ambient_rig (expected daylight|floodlight_night|sunset_amber|overcast_fog)");
            }
            z.has_ambient_rig = true;
        }
    }
    std::uint64_t zone_mf = 0u;
    if (!read_u64_opt(params, "morph_frames", 0u, kMaxShaderUniformMorphFrames, zone_mf)) {
        return fail_zone("set_pitch_zone morph_frames must be integer in 0..300");
    }
    z.morph_frames = static_cast<std::uint16_t>(zone_mf);
    std::uint64_t zone_hd2d_mf = 0u;
    if (!read_u64_opt(params, "hd2d_morph_frames", 0u, kMaxHd2dCameraMorphFrames, zone_hd2d_mf)) {
        return fail_zone("set_pitch_zone hd2d_morph_frames must be integer in 0..300");
    }
    z.hd2d_morph_frames = static_cast<std::uint16_t>(zone_hd2d_mf);
    const bool has_top_zone_hd2d_mf = (params.find("hd2d_morph_frames") != nullptr);
    if (const ClassicJsonValue* su_val = params.find("shader_uniforms")) {
        if (su_val->type != ClassicJsonType::null_value) {
            if (su_val->type != ClassicJsonType::object) {
                return fail_zone("set_pitch_zone shader_uniforms must be an object");
            }
            bool any_key = false;
            for (const auto& kv : su_val->object_value) {
                if (kv.first != "bloom_boost" &&
                    kv.first != "vignette_strength" &&
                    kv.first != "grade_warmth") {
                    return fail_zone("set_pitch_zone unknown shader_uniforms field: " + kv.first);
                }
                any_key = true;
            }
            if (!any_key ||
                !read_float_opt(*su_val, "bloom_boost", 0.0f, 2.0f, z.shader_uniforms.bloom_boost) ||
                !read_float_opt(*su_val, "vignette_strength", 0.0f, 1.0f, z.shader_uniforms.vignette_strength) ||
                !read_float_opt(*su_val, "grade_warmth", -1.0f, 1.0f, z.shader_uniforms.grade_warmth)) {
                return fail_zone(
                    "set_pitch_zone shader_uniforms invalid values (bloom_boost [0..2], vignette_strength [0..1], grade_warmth [-1..1])");
            }
            z.has_shader_uniforms = true;
        }
    }
    if (const ClassicJsonValue* hp_val = params.find("hd2d_camera_preset")) {
        if (hp_val->type != ClassicJsonType::null_value) {
            if (hp_val->type != ClassicJsonType::string ||
                !parse_hd2d_camera_preset(hp_val->string_value, z.hd2d_camera_preset)) {
                return fail_zone(
                    "set_pitch_zone invalid hd2d_camera_preset (expected classic_flat|hd2d_diorama|hd2d_broadcast|hd2d_duel_closeup|hd2d_night_rain)");
            }
            z.has_hd2d_preset = true;
            z.hd2d_camera = make_hd2d_camera_preset(z.hd2d_camera_preset);
            z.has_hd2d_camera = true;
        }
    }
    if (const ClassicJsonValue* hd2d_val = params.find("hd2d_camera")) {
        if (hd2d_val->type != ClassicJsonType::null_value) {
            std::string hd2d_err;
            std::uint16_t nested_mf = 0u;
            bool has_nested_mf = false;
            Hd2dCameraPresetId nested_preset = Hd2dCameraPresetId::classic_flat;
            bool has_nested_preset = false;
            if (!agy::scene_detail::parse_hd2d_camera_object(
                    *hd2d_val,
                    z.hd2d_camera,
                    hd2d_err,
                    "set_pitch_zone",
                    &nested_mf,
                    &has_nested_mf,
                    &nested_preset,
                    &has_nested_preset,
                    z.has_hd2d_preset ? &z.hd2d_camera : nullptr)) {
                return fail_zone(hd2d_err);
            }
            if (has_nested_preset) {
                if (z.has_hd2d_preset && z.hd2d_camera_preset != nested_preset) {
                    return fail_zone(
                        "set_pitch_zone conflicting hd2d_camera_preset and hd2d_camera.preset values");
                }
                z.has_hd2d_preset = true;
                z.hd2d_camera_preset = nested_preset;
            }
            if (has_nested_mf) {
                if (has_top_zone_hd2d_mf && z.hd2d_morph_frames != nested_mf) {
                    return fail_zone(
                        "set_pitch_zone conflicting hd2d_morph_frames and hd2d_camera.morph_frames values");
                }
                z.hd2d_morph_frames = nested_mf;
            }
            z.has_hd2d_camera = true;
        }
    }
    if (const ClassicJsonValue* rim_val = params.find("sprite_rim")) {
        if (rim_val->type != ClassicJsonType::null_value) {
            std::string rim_err;
            RenderSpriteRimSpec parsed_rim{};
            std::uint16_t rim_mf = 0u;
            bool has_rim_mf = false;
            if (!agy::scene_detail::parse_sprite_rim_object(
                    *rim_val, parsed_rim, rim_err, "set_pitch_zone", &rim_mf, &has_rim_mf)) {
                return fail_zone(rim_err);
            }
            if (has_rim_mf) {
                if ((has_top_zone_hd2d_mf || z.hd2d_morph_frames > 0u) &&
                    z.hd2d_morph_frames != rim_mf) {
                    return fail_zone(
                        "set_pitch_zone conflicting hd2d_morph_frames and sprite_rim.morph_frames values");
                }
                z.hd2d_morph_frames = rim_mf;
            }
            z.has_sprite_rim = true;
            z.sprite_rim = pack_sprite_rim(parsed_rim);
        }
    }

    if (const ClassicJsonValue* eid_val = params.find("emitter_id")) {
        if (eid_val->type != ClassicJsonType::null_value) {
            if (eid_val->type != ClassicJsonType::string ||
                eid_val->string_value.size() >= z.emitter_id.size() ||
                contains_control_chars(eid_val->string_value)) {
                return fail_zone("set_pitch_zone emitter_id must be string (<48 chars)");
            }
            if (!eid_val->string_value.empty()) {
                if (external_ecs != nullptr &&
                    external_ecs->particle_emitter_profiles().find_by_id(eid_val->string_value) == nullptr) {
                    return fail_zone("Unknown emitter_id: " + eid_val->string_value);
                }
                std::memcpy(
                    z.emitter_id.data(),
                    eid_val->string_value.data(),
                    eid_val->string_value.size());
                z.emitter_id[eid_val->string_value.size()] = '\0';
            }
        }
    }

    if (external_boss_dispatcher != nullptr) {
        const auto& table = external_boss_dispatcher->pitch_zones();
        if (table.find_by_id(id_param->string_value) == nullptr &&
            table.count >= agy::kMaxPitchTriggerZones) {
            return fail_zone("Maximum 8 pitch trigger zones reached");
        }
    }

    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(
                  id_val,
                  "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"id\":" +
                      json_escape(id_param->string_value) + "}")
            : std::string{};
    }

    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_pitch_zone;
    cmd.pitch_zone = z;
    pending_commands.push_back(std::move(cmd));

    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"accepted\":true,\"id\":";
    res += json_escape(id_param->string_value);
    res += "}";
    return make_jsonrpc_result(id_val, res);
}

bool apply_supervisory_command(
    const SupervisoryCommand& cmd,
    PresentationEcsWorld& ecs,
    IRenderBackend* backend,
    ClassicShaderPreset& active_shader,
    bool original_rules_locked,
    agy::BossEventRuleDispatcher* boss_dispatcher) {
    if (cmd.kind == SupervisoryCommandKind::reload_mod_pack) {
        if (original_rules_locked && cmd.mod_reload.affects_rules) {
            return false;
        }
        if (!cmd.mod_reload.snapshot) {
            return false;
        }
        const auto& snap = *cmd.mod_reload.snapshot;
        if (snap.has_boss_events && snap.boss_scene_summary.has_custom_shader &&
            snap.boss_scene_summary.custom_shader_active) {
            std::string sandbox_err;
            if (!validate_sandboxed_glsl_330_fragment_shader(
                    snap.boss_scene_summary.custom_shader_source, sandbox_err)) {
                return false;
            }
        }
        ClassicShaderPreset next_shader = active_shader;
        if (snap.shader_preset.has_value()) {
            const ClassicShaderPreset& candidate_shader = *snap.shader_preset;
            try {
                validate_classic_shader_preset(candidate_shader);
            } catch (...) {
                return false;
            }
            if (backend != nullptr) {
                if (snap.custom_glsl_source.has_value()) {
                    if (backend->kind() == RenderBackendKind::opengl_33_core) {
                        std::string glsl_err;
                        if (!backend->set_custom_fragment_shader(
                                *snap.custom_glsl_source, glsl_err)) {
                            return false;
                        }
                    }
                } else {
                    backend->clear_custom_fragment_shader();
                    if (!backend->set_shader_preset(candidate_shader)) {
                        return false;
                    }
                }
            }
            next_shader = candidate_shader;
        }
        if (snap.has_boss_events && snap.boss_scene_summary.has_custom_shader &&
            (!snap.shader_preset.has_value() || !snap.custom_glsl_source.has_value()) &&
            !original_rules_locked) {
            if (snap.boss_scene_summary.custom_shader_active) {
                if (backend != nullptr && backend->kind() == RenderBackendKind::opengl_33_core) {
                    std::string gl_err;
                    if (!backend->set_custom_fragment_shader(
                            snap.boss_scene_summary.custom_shader_source, gl_err)) {
                        return false;
                    }
                }
            } else if (backend != nullptr) {
                backend->clear_custom_fragment_shader();
                (void)backend->set_shader_preset(next_shader);
            }
        }
        active_shader = next_shader;
        if (!original_rules_locked) {
            if (snap.has_boss_events) {
                if (boss_dispatcher != nullptr) {
                    (void)boss_dispatcher->set_rules(
                        snap.boss_event_rules.data(), snap.boss_event_rule_count);
                    boss_dispatcher->set_emitter_profiles(snap.particle_emitters);
                    boss_dispatcher->set_pitch_zones(snap.pitch_zones);
                }
                ecs.set_lighting_schedule(snap.lighting_schedule, true);
                ecs.set_particle_emitter_profiles(snap.particle_emitters, true);
                apply_boss_scene_summary_to_ecs(snap.boss_scene_summary, ecs, true);
            } else if (boss_dispatcher != nullptr) {
                boss_dispatcher->load_default_rebirth_rules();
                boss_dispatcher->clear_pitch_zones();
                ecs.set_lighting_schedule(LightingSchedule{}, true);
                ecs.set_particle_emitter_profiles(ParticleEmitterProfileTable{}, true);
            }
        }
        return true;
    }
    if (original_rules_locked) {
        return false;
    }
    switch (cmd.kind) {
        case SupervisoryCommandKind::reload_mod_pack:
            return false;
        case SupervisoryCommandKind::set_environment_lighting:
            ecs.cancel_weather_cross_fade();
            ecs.apply_environment_lighting(
                cmd.lighting,
                cmd.has_ambient_rig,
                cmd.ambient_rig_id,
                cmd.lighting_morph_frames,
                true);
            return true;
        case SupervisoryCommandKind::spawn_point_light:
            ecs.transforms().upsert(cmd.point_light.entity_id, Transform2D{
                cmd.point_light.x, cmd.point_light.y, 1.0f, 1.0f, 0.0f, 5u
            });
            ecs.point_lights().upsert(cmd.point_light.entity_id, cmd.point_light.light);
            return true;
        case SupervisoryCommandKind::clear_point_lights:
            ecs.point_lights().clear();
            return true;
        case SupervisoryCommandKind::spawn_spot_light:
            ecs.transforms().upsert(cmd.spot_light.entity_id, Transform2D{
                cmd.spot_light.x, cmd.spot_light.y, 1.0f, 1.0f, 0.0f, 5u
            });
            ecs.spot_lights().upsert(cmd.spot_light.entity_id, cmd.spot_light.light);
            return true;
        case SupervisoryCommandKind::clear_spot_lights:
            ecs.spot_lights().clear();
            return true;
        case SupervisoryCommandKind::trigger_weather:
            return ecs.apply_weather_effect(cmd.weather.kind, cmd.weather.intensity, true);
        case SupervisoryCommandKind::trigger_particle_burst:
            ecs.spawn_particle_burst(
                cmd.particle_burst.origin_x,
                cmd.particle_burst.origin_y,
                cmd.particle_burst.count,
                cmd.particle_burst.spec);
            return true;
        case SupervisoryCommandKind::set_shader_preset:
            try {
                validate_classic_shader_preset(cmd.shader_preset);
            } catch (...) {
                return false;
            }
            if (backend != nullptr && !backend->set_shader_preset(cmd.shader_preset)) {
                return false;
            }
            active_shader = cmd.shader_preset;
            return true;
        case SupervisoryCommandKind::trigger_boss_moment:
            return agy::apply_boss_moment_archetype(
                cmd.boss_moment.archetype,
                ecs,
                cmd.boss_moment.target_entity,
                true,
                nullptr);
        case SupervisoryCommandKind::set_custom_shader: {
            std::string sandbox_err;
            if (!validate_sandboxed_glsl_330_fragment_shader(cmd.custom_shader.source, sandbox_err)) {
                return false;
            }
            if (backend != nullptr) {
                std::string gl_err;
                return backend->set_custom_fragment_shader(cmd.custom_shader.source, gl_err);
            }
            return true;
        }
        case SupervisoryCommandKind::clear_custom_shader:
            if (backend != nullptr) {
                backend->clear_custom_fragment_shader();
                (void)backend->set_shader_preset(active_shader);
            }
            return true;
        case SupervisoryCommandKind::set_camera_override:
            ecs.set_camera_override(
                cmd.camera_override.zoom,
                cmd.camera_override.pan_x,
                cmd.camera_override.pan_y,
                true);
            return true;
        case SupervisoryCommandKind::clear_camera_override:
            ecs.clear_camera_override();
            return true;
        case SupervisoryCommandKind::set_hd2d_camera: {
            const RenderPerspectiveCameraSpec resolved_cam =
                (cmd.has_hd2d_camera &&
                 cmd.has_hd2d_preset &&
                 !hd2d_cameras_differ(cmd.hd2d_camera, make_hd2d_camera_preset(cmd.hd2d_preset)))
                    ? make_hd2d_camera_preset(cmd.hd2d_preset)
                    : cmd.hd2d_camera;
            ecs.set_hd2d_camera_and_sprite_rim(
                cmd.has_hd2d_camera ? &resolved_cam : nullptr,
                cmd.has_sprite_rim ? &cmd.sprite_rim : nullptr,
                true,
                cmd.hd2d_morph_frames,
                cmd.has_dof_bloom ? &cmd.dof_bloom : nullptr,
                cmd.has_color_grade ? &cmd.color_grade : nullptr,
                cmd.has_atmosphere ? &cmd.atmosphere : nullptr);
            if (cmd.has_look_bundle_name) {
                ecs.set_look_bundle_name(std::string_view(cmd.look_bundle_name.data()), true);
            }
            if (cmd.has_camera_track) {
                ecs.set_camera_track(
                    cmd.camera_track,
                    true,
                    cmd.has_camera_track_seek ? cmd.camera_track_seek_frame : 0u);
            } else if (cmd.has_camera_track_seek) {
                ecs.seek_camera_track_frame(cmd.camera_track_seek_frame, true);
            }
            return true;
        }
        case SupervisoryCommandKind::reset_fx_scene: {
            ecs.point_lights().clear();
            ecs.spot_lights().clear();
            ecs.emitters().clear();
            ecs.boss_auras().clear();
            ecs.particles().clear();
            ecs.shockwave_rings().clear();
            (void)ecs.apply_weather_effect(StadiumWeatherKind::clear, 0.0f, true);
            ecs.cancel_weather_cross_fade();
            ecs.reset_ambient_light_rig();
            ecs.clear_camera_override();
            ecs.reset_hd2d_camera();
            ecs.reset_sprite_rim();
            ecs.reset_dof_bloom();
            ecs.reset_color_grade();
            ecs.reset_atmosphere();
            ecs.set_look_bundle_name({}, true);
            ecs.reset_render_layers();
            ecs.reset_shader_tuning();
            ecs.reset_goalpost_sweep();
            ecs.environment_lights().upsert(kEnvironmentEntityId, EnvironmentLightingState{});
            ecs.camera_impulses().upsert(kCameraEntityId, CameraImpulse{});
            // Reset preset fields in-place so Debug STL iterator proxies perform 0 heap allocations.
            active_shader.id = ClassicShaderPresetId::crisp_pixel;
            active_shader.name.assign("crisp_pixel");
            active_shader.scanline_strength = 0.0f;
            active_shader.mask_strength = 0.0f;
            active_shader.curvature = 0.0f;
            active_shader.bloom_strength = 0.0f;
            active_shader.gamma = 2.2f;
            active_shader.saturation = 1.0f;
            active_shader.warmth = 0.0f;
            active_shader.vignette_strength = 0.0f;
            active_shader.shader_language = ClassicShaderLanguage::glsl_330;
            active_shader.external_shader_path.clear();
            if (backend != nullptr) {
                backend->clear_custom_fragment_shader();
                (void)backend->set_shader_preset(active_shader);
            }
            return true;
        }
        case SupervisoryCommandKind::set_render_layers:
            ecs.set_render_layers(cmd.render_layers, true);
            return true;
        case SupervisoryCommandKind::set_shader_uniforms:
            ecs.set_shader_tuning(cmd.shader_tuning, true, cmd.shader_morph_frames);
            return true;
        case SupervisoryCommandKind::reset_profiler_metrics:
            ecs.reset_peak_counters();
            return true;
        case SupervisoryCommandKind::trigger_particle_emitter: {
            const ParticleEmitterProfile* prof =
                ecs.particle_emitter_profiles().find_by_id(cmd.particle_emitter.emitter_id);
            if (prof == nullptr) {
                return false;
            }
            EntityId target_entity = kDynamicFxEntityBase + 60u;
            float ox = 128.0f;
            float oy = 120.0f;
            if (cmd.particle_emitter.attached_player_id <= 21u) {
                target_entity =
                    (cmd.particle_emitter.attached_player_id == 0u)
                        ? kBallEntityId
                        : (kFieldPlayerEntityBase +
                           static_cast<EntityId>(cmd.particle_emitter.attached_player_id));
                if (const auto tx = ecs.transforms().read(target_entity)) {
                    ox = tx->x;
                    oy = tx->y;
                }
            }
            if (cmd.particle_emitter.has_x) {
                ox = cmd.particle_emitter.x;
            }
            if (cmd.particle_emitter.has_y) {
                oy = cmd.particle_emitter.y;
            }
            if (cmd.particle_emitter.has_x || cmd.particle_emitter.has_y ||
                !ecs.transforms().contains(target_entity)) {
                ecs.transforms().upsert(target_entity, Transform2D{ox, oy, 1.0f, 1.0f, 0.0f, 15u});
            }
            ecs.spawn_particle_profile_burst(ox, oy, *prof, true, cmd.particle_emitter.intensity);
            if (prof->emit_rate > 0.0f) {
                ecs.emitters().upsert(
                    target_entity,
                    make_particle_emitter_from_profile(*prof, cmd.particle_emitter.intensity));
            }
            return true;
        }
        case SupervisoryCommandKind::set_pitch_zone:
            if (boss_dispatcher == nullptr) {
                return false;
            }
            return boss_dispatcher->upsert_pitch_zone(cmd.pitch_zone);
        case SupervisoryCommandKind::clear_pitch_zones:
            if (boss_dispatcher == nullptr) {
                return false;
            }
            boss_dispatcher->clear_pitch_zones();
            return true;
        case SupervisoryCommandKind::import_fx_scene: {
            if (boss_dispatcher == nullptr || !cmd.scene_import) {
                return false;
            }
            const auto& imp = *cmd.scene_import;
            if (imp.summary.has_custom_shader) {
                if (imp.summary.custom_shader_active) {
                    std::string sandbox_err;
                    if (!validate_sandboxed_glsl_330_fragment_shader(
                            imp.summary.custom_shader_source, sandbox_err)) {
                        return false;
                    }
                    if (backend != nullptr && backend->kind() == RenderBackendKind::opengl_33_core) {
                        std::string gl_err;
                        if (!backend->set_custom_fragment_shader(
                                imp.summary.custom_shader_source, gl_err)) {
                            return false;
                        }
                    }
                } else if (backend != nullptr) {
                    backend->clear_custom_fragment_shader();
                    (void)backend->set_shader_preset(active_shader);
                }
            }
            (void)boss_dispatcher->set_rules(imp.rules.data(), imp.rule_count);
            boss_dispatcher->set_emitter_profiles(imp.particle_emitters);
            boss_dispatcher->set_pitch_zones(imp.pitch_zones);
            ecs.set_lighting_schedule(imp.lighting_schedule, true);
            ecs.set_particle_emitter_profiles(imp.particle_emitters, true);
            if (!imp.summary.has_sprite_rim) {
                ecs.reset_sprite_rim();
            }
            apply_boss_scene_summary_to_ecs(imp.summary, ecs, true);
            return true;
        }
    }
    return false;
}

#if defined(_MSC_VER)
#define CAPTAIN_MSVC_NOINLINE __declspec(noinline)
#else
#define CAPTAIN_MSVC_NOINLINE
#endif

CAPTAIN_MSVC_NOINLINE std::string handle_reload_mod_pack_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    bool original_rules_locked,
    HotReloadWatcher* watcher,
    SupervisoryTelemetrySnapshot& latest_telemetry,
    std::vector<SupervisoryCommand>& pending_commands) {
    for (const auto& kv : params.object_value) {
        if (kv.first != "path" && kv.first != "force" && kv.first != "dry_run") {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "Unknown reload_mod_pack parameter: " + kv.first);
        }
    }
    std::optional<std::filesystem::path> path_override;
    const ClassicJsonValue* path_val = params.find("path");
    if (path_val != nullptr && path_val->type != ClassicJsonType::null_value) {
        if (path_val->type != ClassicJsonType::string ||
            path_val->string_value.empty() ||
            contains_control_chars(path_val->string_value)) {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "reload_mod_pack path must be a non-empty UTF-8 string");
        }
        path_override = std::filesystem::u8path(path_val->string_value);
    }
    bool force = false;
    if (!read_bool_opt(params, "force", force)) {
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "reload_mod_pack force must be a boolean");
    }
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        return make_jsonrpc_error(
            id_val, kJsonRpcInvalidParams, "reload_mod_pack dry_run must be a boolean");
    }

    if (dry_run) {
        const HotReloadResult hr =
            watcher->validate_pack_dry_run(path_override, original_rules_locked);
        if (hr.locked_out) {
            return make_jsonrpc_error(
                id_val,
                kJsonRpcOriginalLockedOut,
                hr.error.empty()
                    ? "Mod reload affects gameplay rules and is locked out in Classic Original mode"
                    : hr.error);
        }
        if (!hr.ok) {
            return make_jsonrpc_error(
                id_val,
                kJsonRpcInvalidParams,
                hr.error.empty() ? "Mod pack validation failed" : hr.error);
        }
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, serialize_hot_reload_result_json(hr, true))
            : std::string{};
    }
    const HotReloadResult hr = watcher->reload_now(
        path_override, force, original_rules_locked, HotReloadWatcher::steady_clock_ms());

    const HotReloadStatus st = watcher->status();
    latest_telemetry.hot_reload.attached = st.attached;
    latest_telemetry.hot_reload.pack_id = st.pack_id;
    latest_telemetry.hot_reload.generation = st.generation;
    latest_telemetry.hot_reload.rollback_count = st.rollback_count;
    latest_telemetry.hot_reload.last_error = st.last_error;

    if (hr.locked_out) {
        return make_jsonrpc_error(
            id_val,
            kJsonRpcOriginalLockedOut,
            hr.error.empty()
                ? "Mod reload affects gameplay rules and is locked out in Classic Original mode"
                : hr.error);
    }

    if (hr.ok && hr.reloaded && watcher->active_snapshot()) {
        SupervisoryCommand cmd;
        cmd.kind = SupervisoryCommandKind::reload_mod_pack;
        cmd.mod_reload.snapshot = watcher->active_snapshot();
        cmd.mod_reload.generation = hr.generation;
        cmd.mod_reload.affects_rules = hr.affects_rules;
        pending_commands.push_back(std::move(cmd));
    }

    return id_val != nullptr
        ? make_jsonrpc_result(id_val, serialize_hot_reload_result_json(hr))
        : std::string{};
}

CAPTAIN_MSVC_NOINLINE std::string handle_set_environment_lighting_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    SupervisoryTelemetrySnapshot& latest_telemetry,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "set_environment_lighting dry_run must be a boolean");
    }
    auto fail_env = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    for (const auto& kv : params.object_value) {
        if (kv.first != "dry_run" &&
            kv.first != "ambient_rig" &&
            kv.first != "morph_frames" &&
            kv.first != "ambient_r" &&
            kv.first != "ambient_g" &&
            kv.first != "ambient_b" &&
            kv.first != "ambient_intensity" &&
            kv.first != "flash_alpha" &&
            kv.first != "flash_r" &&
            kv.first != "flash_g" &&
            kv.first != "flash_b" &&
            kv.first != "vignette_boost" &&
            kv.first != "desaturate" &&
            kv.first != "chromatic_pulse" &&
            kv.first != "contrast_boost") {
            return fail_env("Unknown set_environment_lighting parameter: " + kv.first);
        }
    }
    bool has_ambient_rig = false;
    AmbientLightRigPresetId rig_id = AmbientLightRigPresetId::daylight;
    EnvironmentLightingState env{};
    if (const ClassicJsonValue* rig_val = params.find("ambient_rig")) {
        if (rig_val->type != ClassicJsonType::string ||
            !parse_ambient_light_rig_preset(rig_val->string_value, rig_id)) {
            return fail_env(
                "Invalid set_environment_lighting ambient_rig (expected daylight|floodlight_night|sunset_amber|overcast_fog)");
        }
        has_ambient_rig = true;
        const AmbientLightRigPreset preset = make_ambient_light_rig_preset(rig_id);
        env.ambient_r = preset.ambient_r;
        env.ambient_g = preset.ambient_g;
        env.ambient_b = preset.ambient_b;
        env.ambient_intensity = preset.ambient_intensity;
        env.desaturate = preset.desaturate;
        env.vignette_boost = preset.vignette_boost;
    }
    std::uint64_t morph_frames_u64 = 0u;
    if (!read_u64_opt(params, "morph_frames", 0u, kMaxShaderUniformMorphFrames, morph_frames_u64)) {
        return fail_env(
            "Invalid set_environment_lighting morph_frames (expected integer in 0..300)");
    }
    const std::uint32_t morph_frames = static_cast<std::uint32_t>(morph_frames_u64);
    if (!read_float_opt(params, "ambient_r", 0.0f, 4.0f, env.ambient_r) ||
        !read_float_opt(params, "ambient_g", 0.0f, 4.0f, env.ambient_g) ||
        !read_float_opt(params, "ambient_b", 0.0f, 4.0f, env.ambient_b) ||
        !read_float_opt(params, "ambient_intensity", 0.0f, 4.0f, env.ambient_intensity) ||
        !read_float_opt(params, "flash_alpha", 0.0f, 1.0f, env.flash_alpha) ||
        !read_float_opt(params, "flash_r", 0.0f, 1.0f, env.flash_r) ||
        !read_float_opt(params, "flash_g", 0.0f, 1.0f, env.flash_g) ||
        !read_float_opt(params, "flash_b", 0.0f, 1.0f, env.flash_b) ||
        !read_float_opt(params, "vignette_boost", 0.0f, 1.0f, env.vignette_boost) ||
        !read_float_opt(params, "desaturate", 0.0f, 1.0f, env.desaturate) ||
        !read_float_opt(params, "chromatic_pulse", 0.0f, 1.0f, env.chromatic_pulse) ||
        !read_float_opt(params, "contrast_boost", 0.0f, 1.0f, env.contrast_boost)) {
        return fail_env("Invalid EnvironmentLightingState parameters");
    }
    if (dry_run) {
        ++dry_run_passed_count;
        if (id_val == nullptr) {
            return std::string{};
        }
        std::string res = "{\"ok\":true,\"accepted\":false,\"dry_run\":true";
        if (has_ambient_rig) {
            res += ",\"ambient_rig\":" + json_escape(ambient_light_rig_preset_name(rig_id));
        }
        res += ",\"morph_frames\":" + std::to_string(morph_frames);
        res += "}";
        return make_jsonrpc_result(id_val, res);
    }
    if (has_ambient_rig && morph_frames == 0u) {
        latest_telemetry.ambient_rig = make_ambient_light_rig_preset(rig_id);
    }
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_environment_lighting;
    cmd.lighting = env;
    cmd.has_ambient_rig = has_ambient_rig;
    cmd.ambient_rig_id = rig_id;
    cmd.lighting_morph_frames = morph_frames;
    pending_commands.push_back(std::move(cmd));
    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"accepted\":true";
    if (has_ambient_rig) {
        res += ",\"ambient_rig\":" + json_escape(ambient_light_rig_preset_name(rig_id));
    }
    res += ",\"morph_frames\":" + std::to_string(morph_frames);
    res += "}";
    return make_jsonrpc_result(id_val, res);
}

CAPTAIN_MSVC_NOINLINE std::string handle_spawn_point_light_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "spawn_point_light dry_run must be a boolean");
    }
    SupervisoryPointLightCommand pl{};
    std::uint32_t entity_id = kDynamicFxEntityBase;
    if (!read_u32_opt(params, "entity_id", 1u, 0x7FFFFFFFu, entity_id) ||
        !read_float_opt(params, "x", -4096.0f, 4096.0f, pl.x) ||
        !read_float_opt(params, "y", -4096.0f, 4096.0f, pl.y) ||
        !read_float_opt(params, "radius", 1.0f, 1024.0f, pl.light.radius) ||
        !read_float_opt(params, "intensity", 0.0f, 8.0f, pl.light.intensity) ||
        !read_float_opt(params, "r", 0.0f, 4.0f, pl.light.r) ||
        !read_float_opt(params, "g", 0.0f, 4.0f, pl.light.g) ||
        !read_float_opt(params, "b", 0.0f, 4.0f, pl.light.b) ||
        !read_bool_opt(params, "active", pl.light.active)) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Invalid PointLight2D parameters");
    }
    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"ok\":true,\"accepted\":false,\"dry_run\":true}")
            : std::string{};
    }
    pl.entity_id = entity_id;
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::spawn_point_light;
    cmd.point_light = pl;
    pending_commands.push_back(std::move(cmd));
    return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
}

CAPTAIN_MSVC_NOINLINE std::string handle_trigger_particle_burst_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "trigger_particle_burst dry_run must be a boolean");
    }
    SupervisoryParticleBurstCommand pb{};
    std::uint32_t color_start = pb.spec.color_start_rgba;
    std::uint32_t color_end = pb.spec.color_end_rgba;
    if (!read_float_opt(params, "x", -4096.0f, 4096.0f, pb.origin_x) ||
        !read_float_opt(params, "y", -4096.0f, 4096.0f, pb.origin_y) ||
        !read_u32_opt(params, "count", 1u, 256u, pb.count) ||
        !read_float_opt(params, "lifetime_sec", 0.05f, 10.0f, pb.spec.lifetime_sec) ||
        !read_float_opt(params, "speed_min", 0.0f, 1000.0f, pb.spec.speed_min) ||
        !read_float_opt(params, "speed_max", 0.0f, 1000.0f, pb.spec.speed_max) ||
        !read_float_opt(params, "size_px", 1.0f, 32.0f, pb.spec.size_px) ||
        !read_u32_opt(params, "color_start_rgba", 0u, 0xFFFFFFFFu, color_start) ||
        !read_u32_opt(params, "color_end_rgba", 0u, 0xFFFFFFFFu, color_end) ||
        !read_bool_opt(params, "additive", pb.spec.additive)) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Invalid particle burst parameters");
    }
    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"ok\":true,\"accepted\":false,\"dry_run\":true}")
            : std::string{};
    }
    pb.spec.color_start_rgba = color_start;
    pb.spec.color_end_rgba = color_end;
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::trigger_particle_burst;
    cmd.particle_burst = pb;
    pending_commands.push_back(std::move(cmd));
    return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
}

CAPTAIN_MSVC_NOINLINE std::string handle_set_shader_preset_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "set_shader_preset dry_run must be a boolean");
    }
    auto fail_preset = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    const ClassicJsonValue* preset_val = params.find("preset");
    if (preset_val == nullptr || preset_val->type != ClassicJsonType::string) {
        return fail_preset("Missing preset string");
    }
    const auto preset_id = parse_classic_shader_preset_id(preset_val->string_value);
    if (!preset_id.has_value() || *preset_id == ClassicShaderPresetId::custom_external) {
        return fail_preset("Unsupported shader preset id");
    }
    ClassicShaderPreset preset = builtin_classic_shader_preset(*preset_id);
    if (!read_float_opt(params, "scanline_strength", 0.0f, 1.0f, preset.scanline_strength) ||
        !read_float_opt(params, "mask_strength", 0.0f, 1.0f, preset.mask_strength) ||
        !read_float_opt(params, "curvature", 0.0f, 0.5f, preset.curvature) ||
        !read_float_opt(params, "bloom_strength", 0.0f, 1.0f, preset.bloom_strength) ||
        !read_float_opt(params, "gamma", 1.0f, 3.2f, preset.gamma) ||
        !read_float_opt(params, "saturation", 0.0f, 2.0f, preset.saturation) ||
        !read_float_opt(params, "warmth", -1.0f, 1.0f, preset.warmth) ||
        !read_float_opt(params, "vignette_strength", 0.0f, 1.0f, preset.vignette_strength)) {
        return fail_preset("Shader preset parameter out of range");
    }
    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"ok\":true,\"accepted\":false,\"dry_run\":true}")
            : std::string{};
    }
    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::set_shader_preset;
    cmd.shader_preset = std::move(preset);
    pending_commands.push_back(std::move(cmd));
    return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
}

CAPTAIN_MSVC_NOINLINE std::string handle_trigger_boss_moment_rpc(
    const ClassicJsonValue* id_val,
    const ClassicJsonValue& params,
    std::vector<SupervisoryCommand>& pending_commands,
    std::uint64_t& dry_run_passed_count,
    std::uint64_t& dry_run_rejected_count) {
    bool dry_run = false;
    if (!read_bool_opt(params, "dry_run", dry_run)) {
        ++dry_run_rejected_count;
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "trigger_boss_moment dry_run must be a boolean");
    }
    auto fail_boss = [&](const std::string& msg) {
        if (dry_run || params.find("dry_run") != nullptr) {
            ++dry_run_rejected_count;
        }
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, msg);
    };
    const ClassicJsonValue* arch_val = params.find("archetype");
    if (arch_val == nullptr || arch_val->type != ClassicJsonType::string) {
        return fail_boss("Missing archetype string");
    }
    agy::BossMomentArchetype archetype = agy::BossMomentArchetype::overdrive_aura;
    if (!agy::parse_boss_moment_archetype(arch_val->string_value, archetype)) {
        return fail_boss(
            "Unsupported archetype (expected overdrive_aura|floodlight_surge|keeper_iron_wall|stadium_rain|stadium_snow|dusk_sunset|night_championship)");
    }
    std::uint32_t entity_id = kBallEntityId;
    if (!read_u32_opt(params, "entity_id", 1u, 0x7FFFFFFFu, entity_id)) {
        return fail_boss("Invalid entity_id parameter");
    }
    const agy::BossMomentArchetypePreset preset = agy::builtin_boss_moment_archetype(archetype);
    if (dry_run) {
        ++dry_run_passed_count;
        return id_val != nullptr
            ? make_jsonrpc_result(
                  id_val,
                  "{\"ok\":true,\"accepted\":false,\"dry_run\":true,\"archetype\":" +
                      json_escape(preset.id) + "}")
            : std::string{};
    }

    SupervisoryCommand cmd;
    cmd.kind = SupervisoryCommandKind::trigger_boss_moment;
    cmd.boss_moment = SupervisoryBossMomentCommand{archetype, entity_id};
    pending_commands.push_back(std::move(cmd));

    if (id_val == nullptr) {
        return std::string{};
    }
    std::string res = "{\"accepted\":true,\"archetype\":";
    res += json_escape(preset.id);
    res += ",\"banner\":{\"en\":";
    res += json_escape(preset.banner.en);
    res += ",\"ar\":";
    res += json_escape(preset.banner.ar);
    res += ",\"ja\":";
    res += json_escape(preset.banner.ja);
    res += ",\"ar_is_rtl\":";
    res += (preset.banner.ar_is_rtl ? "true" : "false");
    res += "}}";
    return make_jsonrpc_result(id_val, res);
}

#undef CAPTAIN_MSVC_NOINLINE

struct SupervisoryBridge::Impl {
    WinsockSession net_session{};
    std::uint16_t requested_port = 0u;
    std::uint16_t bound_port = 0u;
    bool original_rules_locked = true;
    bool running = false;
    NativeSocket listen_sock = kInvalidNativeSocket;
    std::vector<SupervisoryClientConn> clients{};
    SupervisoryTelemetrySnapshot latest_telemetry{};
    std::vector<SupervisoryCommand> pending_commands{};
    std::string latest_look_bundle_name_{};
    std::array<char, 4096> recv_scratch{};
    HotReloadWatcher owned_watcher_{};
    HotReloadWatcher* external_watcher_ = nullptr;
    const SimPresentationEventBus* external_event_bus_ = nullptr;
    const MatchReplayFxRecorder* external_replay_fx_ = nullptr;
    const PresentationEcsWorld* external_ecs_ = nullptr;
    const agy::BossEventRuleDispatcher* external_boss_dispatcher_ = nullptr;
    const MatchPersistentArena* external_persistent_arena_ = nullptr;
    std::array<SimPresentationEvent, kSimEventRingCapacity> trace_scratch_{};
    std::array<ReplayFxKeyframe, kReplayFxKeyframeCapacity> replay_scratch_{};
    std::uint64_t bridge_dry_run_passed_count_ = 0u;
    std::uint64_t bridge_dry_run_rejected_count_ = 0u;

    HotReloadWatcher* active_watcher() noexcept {
        return external_watcher_ != nullptr ? external_watcher_ : &owned_watcher_;
    }

    std::string handle_line_for_client(std::string_view line, SupervisoryClientConn* client);
    void flush_client_send(SupervisoryClientConn& c);
};

void SupervisoryBridge::Impl::flush_client_send(SupervisoryClientConn& c) {
    while (!c.send_buf.empty() && c.sock != kInvalidNativeSocket) {
#ifdef MSG_NOSIGNAL
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif
        const int chunk = static_cast<int>(std::min<std::size_t>(c.send_buf.size(), 65536u));
        const auto sent = ::send(c.sock, c.send_buf.data(), chunk, flags);
        if (sent > 0) {
            c.send_buf.erase(0u, static_cast<std::size_t>(sent));
            continue;
        }
        if (sent < 0 && is_would_block()) {
            break;
        }
        close_native_socket(c.sock);
        c.sock = kInvalidNativeSocket;
        break;
    }
}

std::string SupervisoryBridge::Impl::handle_line_for_client(
    std::string_view line,
    SupervisoryClientConn* client) {
    const ClassicJsonParseResult parsed = parse_classic_json(line);
    if (!parsed.ok || parsed.root.type != ClassicJsonType::object) {
        return make_jsonrpc_error(nullptr, kJsonRpcParseError, "Parse error");
    }

    const ClassicJsonValue& root = parsed.root;
    const ClassicJsonValue* id_val = root.find("id");
    const ClassicJsonValue* jsonrpc_val = root.find("jsonrpc");
    const ClassicJsonValue* method_val = root.find("method");
    if (jsonrpc_val == nullptr || jsonrpc_val->type != ClassicJsonType::string ||
        jsonrpc_val->string_value != "2.0" ||
        method_val == nullptr || method_val->type != ClassicJsonType::string) {
        return make_jsonrpc_error(id_val, kJsonRpcInvalidRequest, "Invalid JSON-RPC 2.0 request");
    }
    if (id_val != nullptr &&
        id_val->type != ClassicJsonType::null_value &&
        id_val->type != ClassicJsonType::string &&
        id_val->type != ClassicJsonType::number) {
        return make_jsonrpc_error(nullptr, kJsonRpcInvalidRequest, "Invalid JSON-RPC id type");
    }

    const std::string& method = method_val->string_value;
    const ClassicJsonValue* params = root.find("params");
    ClassicJsonValue empty_params;
    empty_params.type = ClassicJsonType::object;
    if (params == nullptr) {
        params = &empty_params;
    } else if (params->type != ClassicJsonType::object) {
        return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "params must be a JSON object");
    }

    if (method == "ping") {
        std::string res = "{\"pong\":true,\"protocol_version\":";
        res += std::to_string(kSupervisoryProtocolVersion);
        res += ",\"original_rules_locked\":";
        res += (original_rules_locked ? "true" : "false");
        res += "}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "get_telemetry") {
        const HotReloadWatcher* w = active_watcher();
        const std::uint64_t passed =
            (w != nullptr ? w->dry_run_passed_count() : 0u) + bridge_dry_run_passed_count_;
        const std::uint64_t rejected =
            (w != nullptr ? w->dry_run_rejected_count() : 0u) + bridge_dry_run_rejected_count_;
        const std::string res = serialize_telemetry_snapshot_json(
            latest_telemetry,
            original_rules_locked,
            passed,
            rejected,
            true,
            external_ecs_,
            external_boss_dispatcher_);
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "get_event_trace") {
        for (const auto& kv : params->object_value) {
            if (kv.first != "since_sequence") {
                return make_jsonrpc_error(
                    id_val, kJsonRpcInvalidParams, "Unknown get_event_trace parameter: " + kv.first);
            }
        }
        std::uint32_t since_seq = 0u;
        bool has_since = false;
        if (const ClassicJsonValue* since_val = params->find("since_sequence")) {
            if (since_val->type != ClassicJsonType::null_value) {
                if (!read_u32_opt(*params, "since_sequence", 0u, 0xFFFFFFFFu, since_seq)) {
                    return make_jsonrpc_error(
                        id_val, kJsonRpcInvalidParams, "since_sequence must be an unsigned 32-bit integer");
                }
                has_since = true;
            }
        }

        std::size_t avail_count = 0u;
        std::uint64_t total_emitted = latest_telemetry.recent_sim_events.total_emitted;
        if (external_event_bus_ != nullptr) {
            avail_count = external_event_bus_->copy_recent_events(
                trace_scratch_.data(), kSimEventRingCapacity);
            total_emitted = external_event_bus_->summary().total_emitted;
        } else {
            avail_count = std::min<std::size_t>(
                latest_telemetry.recent_sim_events.recent_count, kSimRecentSummaryCapacity);
            for (std::size_t i = 0u; i < avail_count; ++i) {
                trace_scratch_[i] = latest_telemetry.recent_sim_events.recent[i];
            }
        }

        std::size_t returned_count = 0u;
        std::string events_json = "[";
        for (std::size_t i = 0u; i < avail_count; ++i) {
            const SimPresentationEvent& ev = trace_scratch_[i];
            if (has_since && ev.step_sequence <= static_cast<std::uint64_t>(since_seq)) {
                continue;
            }
            if (returned_count > 0u) {
                events_json.push_back(',');
            }
            events_json += "{";
            events_json += "\"sequence\":" + std::to_string(ev.step_sequence);
            events_json += ",\"kind\":" + json_escape(sim_presentation_event_kind_name(ev.kind));
            events_json += ",\"norm_x\":" + format_double(ev.norm_x);
            events_json += ",\"norm_y\":" + format_double(ev.norm_y);
            events_json += ",\"intensity\":" + format_double(ev.intensity);
            events_json += ",\"team_side\":" + json_escape(sim_team_side_name(ev.team_side));
            events_json += ",\"actor_id\":" + std::to_string(ev.actor_id);
            events_json += "}";
            ++returned_count;
        }
        events_json.push_back(']');

        const agy::BossScriptHooksTelemetry sh =
            (external_boss_dispatcher_ != nullptr && !original_rules_locked)
                ? external_boss_dispatcher_->telemetry()
                : latest_telemetry.script_hooks;

        std::string res = "{";
        res += "\"since_sequence\":" + std::to_string(since_seq);
        res += ",\"total_emitted\":" + std::to_string(total_emitted);
        res += ",\"returned_count\":" + std::to_string(returned_count);
        res += ",\"events\":" + events_json;
        res += ",\"script_hooks\":" + serialize_script_hooks_telemetry(sh);
        res += ",\"rule_diagnostics\":" +
            serialize_rule_diagnostics_telemetry(sh, original_rules_locked, true);
        res += "}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "get_foundation_manifest") {
        const std::size_t scratch_cap =
            latest_telemetry.arena_telemetry.scratch_capacity_bytes > 0u
                ? latest_telemetry.arena_telemetry.scratch_capacity_bytes
                : kDefaultFrameScratchBytes;
        const std::size_t match_cap =
            latest_telemetry.arena_telemetry.match_arena_capacity_bytes > 0u
                ? latest_telemetry.arena_telemetry.match_arena_capacity_bytes
                : kDefaultMatchPersistentBytes;
        std::string res = "{";
        res += "\"scratch_capacity_bytes\":" + std::to_string(scratch_cap);
        res += ",\"match_arena_capacity_bytes\":" + std::to_string(match_cap);
        res += ",\"max_point_lights\":" + std::to_string(kMaxGpuPointLights);
        res += ",\"max_spot_lights\":" + std::to_string(kMaxGpuSpotLights);
        res += ",\"max_particles\":" + std::to_string(kMaxActivePresentationParticles);
        res += ",\"max_boss_event_rules\":" + std::to_string(agy::kMaxBossEventRules);
        res += ",\"max_pitch_trigger_zones\":" + std::to_string(agy::kMaxPitchTriggerZones);
        res += ",\"max_lighting_keyframes\":" + std::to_string(kMaxLightingKeyframes);
        res += ",\"replay_fx_capacity\":" + std::to_string(kReplayFxKeyframeCapacity);
        const std::size_t active_rule_count =
            external_boss_dispatcher_ != nullptr ? external_boss_dispatcher_->rule_count() : 0u;
        std::size_t active_zone_rule_count = 0u;
        if (external_boss_dispatcher_ != nullptr) {
            const auto& loaded_rules = external_boss_dispatcher_->rules();
            const std::size_t bounded = (std::min)(active_rule_count, agy::kMaxBossEventRules);
            for (std::size_t r = 0u; r < bounded; ++r) {
                if (loaded_rules[r].required_zone[0] != '\0') {
                    ++active_zone_rule_count;
                }
            }
        }
        res += ",\"rule_count\":" + std::to_string(active_rule_count);
        res += ",\"required_zone_rule_count\":" + std::to_string(active_zone_rule_count);
        const HotReloadWatcher* w_manifest = active_watcher();
        res += ",\"dry_run_passed_count\":" +
            std::to_string((w_manifest != nullptr ? w_manifest->dry_run_passed_count() : 0u) +
                           bridge_dry_run_passed_count_);
        res += ",\"dry_run_rejected_count\":" +
            std::to_string((w_manifest != nullptr ? w_manifest->dry_run_rejected_count() : 0u) +
                           bridge_dry_run_rejected_count_);
        const PresentationPoolCaps caps = PresentationEcsWorld::pool_caps();
        res += ",\"pool_caps\":{\"point_lights\":" + std::to_string(kMaxGpuPointLights);
        res += ",\"spot_lights\":" + std::to_string(kMaxGpuSpotLights);
        res += ",\"particles\":" + std::to_string(caps.particles);
        res += ",\"shockwaves\":" + std::to_string(caps.shockwaves);
        res += ",\"auras\":" + std::to_string(caps.auras);
        res += ",\"emitters\":" + std::to_string(caps.emitters);
        res += ",\"trigger_zones\":" + std::to_string(agy::kMaxPitchTriggerZones);
        res += ",\"boss_rules\":" + std::to_string(agy::kMaxBossEventRules);
        res += "}";
        res += ",\"supported_weather\":[";
        for (std::size_t w = 0u; w < kStadiumWeatherKindCount; ++w) {
            if (w > 0u) res.push_back(',');
            res += json_escape(stadium_weather_kind_name(static_cast<StadiumWeatherKind>(w)));
        }
        res += "],\"available_weather_presets\":[";
        for (std::size_t w = 0u; w < kStadiumWeatherKindCount; ++w) {
            if (w > 0u) res.push_back(',');
            res += json_escape(stadium_weather_kind_name(static_cast<StadiumWeatherKind>(w)));
        }
        res += "],\"available_render_layer_presets\":[\"full\",\"lights_only\",\"clean_fx\",\"particles_only\"]";
        res += ",\"supported_archetypes\":[";
        for (std::size_t a = 0u; a < 7u; ++a) {
            if (a > 0u) res.push_back(',');
            res += json_escape(agy::boss_moment_archetype_name(static_cast<agy::BossMomentArchetype>(a)));
        }
        res += "],\"supported_shader_uniforms\":[\"u_time_sec\",\"u_ball_uv\",\"u_camera_shake\",\"u_boss_intensity\"]";
        res += ",\"sandbox_shader_uniforms\":[\"u_time_sec\",\"u_ball_uv\",\"u_camera_shake\",\"u_boss_intensity\"]";
        res += ",\"supported_event_kinds\":[";
        for (std::size_t k = 0u; k < kSimEventKindCount; ++k) {
            if (k > 0u) res.push_back(',');
            res += json_escape(sim_presentation_event_kind_name(static_cast<SimPresentationEventKind>(k)));
        }
        res += "]}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "get_replay_fx_keyframes") {
        for (const auto& kv : params->object_value) {
            if (kv.first != "since_sequence") {
                return make_jsonrpc_error(
                    id_val, kJsonRpcInvalidParams, "Unknown get_replay_fx_keyframes parameter: " + kv.first);
            }
        }
        std::uint32_t since_seq = 0u;
        bool has_since = false;
        if (const ClassicJsonValue* since_val = params->find("since_sequence")) {
            if (since_val->type != ClassicJsonType::null_value) {
                if (!read_u32_opt(*params, "since_sequence", 0u, 0xFFFFFFFFu, since_seq)) {
                    return make_jsonrpc_error(
                        id_val, kJsonRpcInvalidParams, "since_sequence must be an unsigned 32-bit integer");
                }
                has_since = true;
            }
        }

        std::size_t avail_count = 0u;
        std::uint64_t total_recorded = 0u;
        if (external_replay_fx_ != nullptr) {
            avail_count = external_replay_fx_->copy_keyframes(
                replay_scratch_.data(), kReplayFxKeyframeCapacity);
            total_recorded = external_replay_fx_->total_recorded();
        }

        std::size_t returned_count = 0u;
        std::string frames_json = "[";
        for (std::size_t i = 0u; i < avail_count; ++i) {
            const ReplayFxKeyframe& kf = replay_scratch_[i];
            if (has_since && kf.step_sequence <= static_cast<std::uint64_t>(since_seq)) {
                continue;
            }
            if (returned_count > 0u) {
                frames_json.push_back(',');
            }
            const std::string_view weather_name =
                kf.weather_kind_id < 7u
                    ? stadium_weather_kind_name(static_cast<StadiumWeatherKind>(kf.weather_kind_id))
                    : std::string_view("clear");
            const std::string_view boss_name =
                (kf.boss_archetype_id < 7u)
                    ? agy::boss_moment_archetype_name(static_cast<agy::BossMomentArchetype>(kf.boss_archetype_id))
                    : std::string_view("none");

            frames_json += "{";
            frames_json += "\"step_sequence\":" + std::to_string(kf.step_sequence);
            frames_json += ",\"period_progress_pct\":" + format_double(kf.period_progress_pct());
            frames_json += ",\"weather\":" + json_escape(weather_name);
            frames_json += ",\"boss_archetype\":" + json_escape(boss_name);
            frames_json += ",\"wind_x\":" + format_double(kf.wind_x());
            frames_json += ",\"camera_trauma\":" + format_double(kf.camera_trauma());
            frames_json += ",\"ball_x\":" + format_double(kf.ball_x());
            frames_json += ",\"ball_y\":" + format_double(kf.ball_y());
            frames_json += ",\"custom_glsl_active\":" + std::string(kf.custom_glsl_active ? "true" : "false");
            const std::string_view kf_hd2d_preset = kf.hd2d_preset_custom
                ? std::string_view("custom")
                : ((kf.hd2d_preset_id < kHd2dCameraPresetCount)
                       ? hd2d_camera_preset_name(static_cast<Hd2dCameraPresetId>(kf.hd2d_preset_id))
                       : std::string_view("classic_flat"));
            frames_json += ",\"hd2d_camera_preset\":" + json_escape(kf_hd2d_preset);
            frames_json += ",\"hd2d_pitch_tilt_deg\":" + format_double(kf.hd2d_pitch_tilt_deg);
            frames_json += ",\"hd2d_dof_strength\":" + format_double(kf.hd2d_dof_strength);
            frames_json += ",\"hd2d_ground_shadow_strength\":" + format_double(kf.hd2d_ground_shadow_strength);
            frames_json += ",\"hd2d_shadow_softness\":" + format_double(kf.shadow_softness());
            frames_json += ",\"hd2d_ambient_contrast\":" + format_double(kf.ambient_contrast());
            frames_json += ",\"sprite_rim_intensity\":" + format_double(kf.sprite_rim_intensity());
            frames_json += ",\"sprite_rim_thickness_px\":" + format_double(kf.sprite_rim_thickness_px());
            frames_json += ",\"sprite_rim_angle_deg\":" + format_double(kf.sprite_rim_angle_deg());
            frames_json += ",\"hd2d_focal_y\":" + format_double(kf.focal_y());
            frames_json += ",\"hd2d_focal_band\":" + format_double(kf.focal_band());
            frames_json += ",\"bloom_threshold\":" + format_double(kf.bloom_threshold());
            frames_json += ",\"bloom_knee\":" + format_double(kf.bloom_knee());
            frames_json += ",\"hd2d_vignette_strength\":" + format_double(kf.vignette_strength());
            frames_json += ",\"hd2d_shadow_tint_r\":" + format_double(kf.shadow_tint_r());
            frames_json += ",\"hd2d_shadow_tint_g\":" + format_double(kf.shadow_tint_g());
            frames_json += ",\"hd2d_shadow_tint_b\":" + format_double(kf.shadow_tint_b());
            frames_json += ",\"hd2d_color_saturation\":" + format_double(kf.saturation());
            frames_json += ",\"hd2d_color_contrast\":" + format_double(kf.contrast());
            frames_json += ",\"hd2d_sky_horizon_mix\":" + format_double(kf.sky_horizon_mix());
            frames_json += ",\"hd2d_sun_shaft_intensity\":" + format_double(kf.sun_shaft_intensity());
            frames_json += ",\"hd2d_sun_azimuth_deg\":" + format_double(kf.sun_azimuth_deg());
            frames_json += ",\"hd2d_weather_sheen\":" + format_double(kf.weather_sheen());
            frames_json += ",\"reasons\":[";
            bool first_reason = true;
            auto append_reason = [&](std::uint8_t flag, std::string_view label) {
                if ((kf.reason_mask & flag) != 0u) {
                    if (!first_reason) {
                        frames_json.push_back(',');
                    }
                    frames_json += json_escape(label);
                    first_reason = false;
                }
            };
            append_reason(kReplayFxReasonWeatherChange, "weather_change");
            append_reason(kReplayFxReasonBossMoment, "boss_moment");
            append_reason(kReplayFxReasonCustomGlslReload, "custom_glsl_reload");
            append_reason(kReplayFxReasonMajorSimEvent, "major_sim_event");
            append_reason(kReplayFxReasonHd2dCameraChange, "hd2d_camera_change");
            frames_json += "]}";
            ++returned_count;
        }
        frames_json.push_back(']');

        std::string res = "{";
        res += "\"since_sequence\":" + std::to_string(since_seq);
        res += ",\"total_recorded\":" + std::to_string(total_recorded);
        res += ",\"returned_count\":" + std::to_string(returned_count);
        res += ",\"keyframes\":" + frames_json;
        res += "}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "inspect_ecs_entities") {
        if (!params->object_value.empty()) {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "inspect_ecs_entities does not accept parameters");
        }
        auto append_attached_id = [](std::string& dst, std::uint8_t pid) {
            if (pid <= 21u) {
                dst += std::to_string(static_cast<unsigned>(pid));
            } else {
                dst += "null";
            }
        };
        std::string res = "{\"ecs_attached\":";
        res += (external_ecs_ != nullptr ? "true" : "false");
        res += ",\"original_rules_locked\":";
        res += (original_rules_locked ? "true" : "false");
        if (external_ecs_ == nullptr) {
            res += ",\"point_lights\":[],\"spot_lights\":[],\"boss_auras\":[],"
                   "\"shockwave_count\":0,\"particle_count\":0,\"camera_override_active\":false,"
                   "\"camera_override\":{\"zoom\":1.0000,\"pan_x\":0.0000,\"pan_y\":0.0000}}";
            return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
        }

        const auto& pls = external_ecs_->point_lights();
        res += ",\"point_lights\":[";
        for (std::size_t i = 0u; i < pls.size(); ++i) {
            if (i > 0u) res.push_back(',');
            const auto tx = external_ecs_->transforms().read(pls.entities[i]);
            const float px = (tx.has_value() ? tx->x : 0.0f) + pls.offset_x[i];
            const float py = (tx.has_value() ? tx->y : 0.0f) + pls.offset_y[i];
            res += "{\"entity_id\":" + std::to_string(pls.entities[i]);
            res += ",\"attached_player_id\":";
            append_attached_id(res, pls.attached_player_id[i]);
            res += ",\"x\":" + format_double(px);
            res += ",\"y\":" + format_double(py);
            res += ",\"intensity\":" + format_double(pls.intensity[i]);
            res += ",\"radius\":" + format_double(pls.radius[i]);
            res += ",\"active\":" + std::string(pls.active[i] != 0u ? "true" : "false");
            res += "}";
        }
        res += "]";

        const auto& sls = external_ecs_->spot_lights();
        res += ",\"spot_lights\":[";
        for (std::size_t i = 0u; i < sls.size(); ++i) {
            if (i > 0u) res.push_back(',');
            const auto tx = external_ecs_->transforms().read(sls.entities[i]);
            const float sx = (tx.has_value() ? tx->x : 0.0f) + sls.offset_x[i];
            const float sy = (tx.has_value() ? tx->y : 0.0f) + sls.offset_y[i];
            res += "{\"entity_id\":" + std::to_string(sls.entities[i]);
            res += ",\"attached_player_id\":";
            append_attached_id(res, sls.attached_player_id[i]);
            res += ",\"x\":" + format_double(sx);
            res += ",\"y\":" + format_double(sy);
            res += ",\"intensity\":" + format_double(sls.intensity[i]);
            res += ",\"range\":" + format_double(sls.range[i]);
            res += ",\"active\":" + std::string(sls.active[i] != 0u ? "true" : "false");
            res += "}";
        }
        res += "]";

        const auto& auras = external_ecs_->boss_auras();
        res += ",\"boss_auras\":[";
        for (std::size_t i = 0u; i < auras.size(); ++i) {
            if (i > 0u) res.push_back(',');
            const auto tx = external_ecs_->transforms().read(auras.entities[i]);
            const float ax = tx.has_value() ? tx->x : 0.0f;
            const float ay = tx.has_value() ? tx->y : 0.0f;
            res += "{\"entity_id\":" + std::to_string(auras.entities[i]);
            res += ",\"attached_player_id\":";
            append_attached_id(res, auras.attached_player_id[i]);
            res += ",\"x\":" + format_double(ax);
            res += ",\"y\":" + format_double(ay);
            res += ",\"intensity\":" + format_double(auras.intensity[i]);
            res += ",\"actor_id\":" + std::to_string(static_cast<unsigned>(auras.actor_id[i]));
            res += ",\"tier\":" + std::to_string(static_cast<unsigned>(auras.tier[i]));
            res += ",\"active\":" + std::string(auras.active[i] != 0u ? "true" : "false");
            res += "}";
        }
        res += "]";

        const CameraDirectorOverride& cam_ovr = external_ecs_->camera_override();
        res += ",\"shockwave_count\":" + std::to_string(external_ecs_->shockwave_rings().size());
        res += ",\"particle_count\":" + std::to_string(external_ecs_->particles().size());
        res += ",\"camera_override_active\":" + std::string(cam_ovr.active ? "true" : "false");
        res += ",\"camera_override\":{\"zoom\":" + format_double(cam_ovr.zoom);
        res += ",\"pan_x\":" + format_double(cam_ovr.pan_x);
        res += ",\"pan_y\":" + format_double(cam_ovr.pan_y);
        res += "}}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "get_ecs_entity_summary") {
        if (!params->object_value.empty()) {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "get_ecs_entity_summary does not accept parameters");
        }
        const std::string res = format_get_ecs_entity_summary_result(
            external_ecs_,
            original_rules_locked,
            latest_telemetry.custom_shader,
            external_boss_dispatcher_,
            latest_telemetry.script_hooks,
            external_watcher_,
            latest_telemetry.hot_reload,
            external_persistent_arena_,
            latest_telemetry.stage_cache,
            latest_telemetry.shader_morph,
            latest_telemetry.ambient_rig,
            latest_telemetry.hd2d_camera,
            latest_telemetry.hd2d_camera_preset,
            latest_telemetry.hd2d_camera_preset_custom,
            latest_telemetry.hd2d_camera_morph,
            latest_telemetry.hd2d_shadow_count,
            latest_telemetry.sprite_rim,
            latest_telemetry.dof_bloom,
            latest_telemetry.color_grade,
            latest_telemetry.atmosphere,
            latest_telemetry.camera_track,
            latest_telemetry.camera_track_player);
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "get_active_shader_uniforms") {
        if (!params->object_value.empty()) {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "get_active_shader_uniforms does not accept parameters");
        }
        float u_time_sec = 0.0f;
        float ball_u = 0.5f;
        float ball_v = 0.5f;
        float shake_x = 0.0f;
        float shake_y = 0.0f;
        float boss_intensity = 0.0f;
        float chromatic = 0.0f;
        float contrast = 0.0f;
        float sched_pct = 0.0f;
        ShaderUniformTuning tuning{};
        std::size_t active_emitters = 0u;
        double tension_val = 1.0;
        if (external_ecs_ != nullptr) {
            u_time_sec = static_cast<float>(external_ecs_->sync_count()) / 60.0f;
            if (const auto ball_tx = external_ecs_->transforms().read(kBallEntityId)) {
                ball_u = std::clamp(ball_tx->x / kClassicPitchWidthPx, 0.0f, 1.0f);
                ball_v = std::clamp(1.0f - (ball_tx->y / kClassicPitchHeightPx), 0.0f, 1.0f);
            }
            if (!original_rules_locked) {
                shake_x = external_ecs_->camera_shake_x();
                shake_y = external_ecs_->camera_shake_y();
                const EnvironmentLightingState env = external_ecs_->active_environment_lighting();
                float max_aura = 0.0f;
                const auto& auras = external_ecs_->boss_auras();
                for (std::size_t i = 0u; i < auras.size(); ++i) {
                    if (auras.active[i] != 0u) {
                        max_aura = std::max(max_aura, auras.intensity[i]);
                    }
                }
                boss_intensity = std::clamp(std::max(max_aura * 0.5f, env.flash_alpha), 0.0f, 1.0f);
                chromatic = env.chromatic_pulse;
                contrast = env.contrast_boost;
                sched_pct = external_ecs_->last_lighting_schedule_progress_pct();
                tuning = external_ecs_->shader_tuning();
                tension_val = static_cast<double>(external_ecs_->tension_scalar());
                const auto& ems = external_ecs_->emitters();
                for (std::size_t i = 0u; i < ems.size(); ++i) {
                    if (ems.active[i] != 0u) {
                        ++active_emitters;
                    }
                }
            }
        }
        std::string res = "{\"ecs_attached\":";
        res += (external_ecs_ != nullptr ? "true" : "false");
        res += ",\"u_time_sec\":" + format_double(u_time_sec);
        res += ",\"u_ball_uv\":[" + format_double(ball_u) + "," + format_double(ball_v) + "]";
        res += ",\"u_camera_shake\":[" + format_double(shake_x) + "," + format_double(shake_y) + "]";
        res += ",\"u_boss_intensity\":" + format_double(boss_intensity);
        res += ",\"u_bloom_boost\":" + format_double(tuning.bloom_boost);
        res += ",\"u_vignette_strength\":" + format_double(tuning.vignette_strength);
        res += ",\"u_grade_warmth\":" + format_double(tuning.grade_warmth);
        res += ",\"chromatic_pulse\":" + format_double(chromatic);
        res += ",\"contrast_boost\":" + format_double(contrast);
        res += ",\"lighting_schedule_progress_pct\":" + format_double(sched_pct);
        res += ",\"tension_scalar\":" + format_double(tension_val);
        res += ",\"active_emitter_count\":" + std::to_string(active_emitters);
        res += "}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "list_emitter_profiles") {
        if (!params->object_value.empty()) {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "list_emitter_profiles does not accept parameters");
        }
        std::string res = "{\"ecs_attached\":";
        res += (external_ecs_ != nullptr ? "true" : "false");
        if (external_ecs_ == nullptr) {
            res += ",\"count\":0,\"profiles\":[]}";
            return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
        }
        const ParticleEmitterProfileTable& table = external_ecs_->particle_emitter_profiles();
        const std::size_t n = std::min<std::size_t>(table.count, kMaxParticleEmitterProfiles);
        res += ",\"count\":" + std::to_string(n);
        res += ",\"profiles\":[";
        for (std::size_t i = 0u; i < n; ++i) {
            if (i > 0u) {
                res.push_back(',');
            }
            const ParticleEmitterProfile& pf = table.profiles[i];
            res += "{";
            res += "\"id\":" + json_escape(std::string_view(pf.id.data()));
            res += ",\"emit_rate\":" + format_double(pf.emit_rate);
            res += ",\"burst_count\":" + std::to_string(pf.burst_count);
            res += ",\"speed_min\":" + format_double(pf.speed_min);
            res += ",\"speed_max\":" + format_double(pf.speed_max);
            res += ",\"gravity\":" + format_double(pf.gravity);
            res += ",\"lifetime_frames\":" + std::to_string(pf.lifetime_frames);
            res += ",\"size_px\":" + format_double(pf.size_px);
            res += ",\"additive\":" + std::string(pf.additive ? "true" : "false");
            res += "}";
        }
        res += "]}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "list_pitch_zones") {
        if (!params->object_value.empty()) {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "list_pitch_zones does not accept parameters");
        }
        std::string res = "{\"dispatcher_attached\":";
        res += (external_boss_dispatcher_ != nullptr ? "true" : "false");
        if (external_boss_dispatcher_ == nullptr) {
            res += ",\"count\":0,\"zones\":[]}";
            return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
        }
        const agy::PitchTriggerZoneTable& table = external_boss_dispatcher_->pitch_zones();
        const std::size_t n = (std::min)(table.count, agy::kMaxPitchTriggerZones);
        res += ",\"count\":" + std::to_string(n);
        res += ",\"zones\":[";
        for (std::size_t i = 0u; i < n; ++i) {
            if (i > 0u) {
                res.push_back(',');
            }
            const agy::PitchTriggerZone& z = table.zones[i];
            res += "{";
            res += "\"id\":" + json_escape(std::string_view(z.id.data()));
            res += ",\"min_x\":" + std::to_string(z.min_x);
            res += ",\"max_x\":" + std::to_string(z.max_x);
            res += ",\"min_y\":" + std::to_string(z.min_y);
            res += ",\"max_y\":" + std::to_string(z.max_y);
            res += ",\"require_possession\":" + std::string(z.require_possession ? "true" : "false");
            res += ",\"cooldown_frames\":" + std::to_string(z.cooldown_frames);
            res += ",\"archetype\":" + json_escape(agy::boss_moment_archetype_name(z.archetype));
            res += ",\"emitter_id\":" + json_escape(std::string_view(z.emitter_id.data()));
            if (z.has_hd2d_preset) {
                res += ",\"hd2d_camera_preset\":" +
                    json_escape(hd2d_camera_preset_name(z.hd2d_camera_preset));
            }
            if (z.hd2d_morph_frames > 0u) {
                res += ",\"hd2d_morph_frames\":" + std::to_string(z.hd2d_morph_frames);
            }
            if (z.has_sprite_rim) {
                res += ",\"sprite_rim\":" + serialize_sprite_rim_spec(unpack_sprite_rim(z.sprite_rim), false);
            }
            res += ",\"enabled\":" + std::string(z.enabled ? "true" : "false");
            res += "}";
        }
        res += "]}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "export_fx_scene_json" || method == "export_fx_scene") {
        return handle_export_fx_scene_json_rpc(
            id_val,
            method,
            *params,
            original_rules_locked,
            external_ecs_,
            external_boss_dispatcher_,
            latest_telemetry,
            latest_look_bundle_name_);
    }

    if (method == "diff_fx_scene") {
        return handle_diff_fx_scene_rpc(
            id_val,
            *params,
            original_rules_locked,
            external_ecs_,
            external_boss_dispatcher_,
            external_watcher_,
            latest_telemetry.custom_shader);
    }

    if (method == "export_replay_fx_json" || method == "export_replay_fx") {
        return handle_export_replay_fx_rpc(
            method, id_val, *params, external_replay_fx_);
    }

    if (method == "list_mod_shaders") {
        if (!params->object_value.empty()) {
            return make_jsonrpc_error(
                id_val, kJsonRpcInvalidParams, "list_mod_shaders does not accept parameters");
        }
        const std::string res = format_list_mod_shaders_result(external_watcher_);
        return id_val != nullptr ? make_jsonrpc_result(id_val, res) : std::string{};
    }

    if (method == "reload_mod_pack") {
        return handle_reload_mod_pack_rpc(
            id_val,
            *params,
            original_rules_locked,
            active_watcher(),
            latest_telemetry,
            pending_commands);
    }

    if (method == "subscribe_telemetry") {
        std::uint32_t interval = 1u;
        if (!read_u32_opt(*params, "interval_frames", 1u, 600u, interval)) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "interval_frames must be integer in 1..600");
        }
        if (client != nullptr) {
            client->subscribed = true;
            client->interval_frames = interval;
            client->has_sent_telemetry = false;
        }
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"subscribed\":true,\"interval_frames\":" + std::to_string(interval) + "}")
            : std::string{};
    }

    if (method == "unsubscribe_telemetry") {
        if (client != nullptr) {
            client->subscribed = false;
        }
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"subscribed\":false}") : std::string{};
    }

    const bool is_mutation_method =
        method == "set_environment_lighting" ||
        method == "spawn_point_light" ||
        method == "clear_point_lights" ||
        method == "spawn_spot_light" ||
        method == "set_spot_light" ||
        method == "clear_spot_lights" ||
        method == "trigger_weather" ||
        method == "set_weather" ||
        method == "trigger_particle_burst" ||
        method == "set_shader_preset" ||
        method == "set_custom_shader" ||
        method == "clear_custom_shader" ||
        method == "trigger_boss_moment" ||
        method == "set_camera_override" ||
        method == "set_camera_director" ||
        method == "clear_camera_override" ||
        method == "reset_fx_scene" ||
        method == "trigger_emitter" ||
        method == "trigger_particle_emitter" ||
        method == "set_pitch_zone" ||
        method == "add_pitch_zone" ||
        method == "clear_pitch_zones" ||
        method == "import_fx_scene_json" ||
        method == "import_fx_scene" ||
        method == "set_render_layers" ||
        method == "set_shader_uniforms" ||
        method == "set_hd2d_camera" ||
        method == "reset_profiler_metrics";

    if (!is_mutation_method) {
        return make_jsonrpc_error(id_val, kJsonRpcMethodNotFound, "Method not found");
    }

    if (original_rules_locked) {
        if (params->find("dry_run") != nullptr) {
            ++bridge_dry_run_rejected_count_;
        }
        return make_jsonrpc_error(
            id_val,
            kJsonRpcOriginalLockedOut,
            "Locked out in Classic Original gameplay rules mode");
    }

    if (method == "set_environment_lighting") {
        return handle_set_environment_lighting_rpc(
            id_val,
            *params,
            latest_telemetry,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "spawn_point_light") {
        return handle_spawn_point_light_rpc(
            id_val,
            *params,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "clear_point_lights") {
        bool dry_handled = false;
        std::string dry_reply;
        if (!try_handle_parameterless_clear_rpc(
                method, id_val, *params,
                bridge_dry_run_passed_count_, bridge_dry_run_rejected_count_,
                dry_handled, dry_reply)) {
            return dry_reply;
        }
        if (dry_handled) {
            return dry_reply;
        }
        pending_commands.emplace_back().kind = SupervisoryCommandKind::clear_point_lights;
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
    }

    if (method == "spawn_spot_light" || method == "set_spot_light") {
        return handle_spot_light_rpc(
            method,
            id_val,
            *params,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "clear_spot_lights") {
        bool dry_handled = false;
        std::string dry_reply;
        if (!try_handle_parameterless_clear_rpc(
                method, id_val, *params,
                bridge_dry_run_passed_count_, bridge_dry_run_rejected_count_,
                dry_handled, dry_reply)) {
            return dry_reply;
        }
        if (dry_handled) {
            return dry_reply;
        }
        pending_commands.emplace_back().kind = SupervisoryCommandKind::clear_spot_lights;
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
    }

    if (method == "trigger_weather" || method == "set_weather") {
        return handle_weather_rpc(
            method,
            id_val,
            *params,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "trigger_particle_burst") {
        return handle_trigger_particle_burst_rpc(
            id_val,
            *params,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "set_shader_preset") {
        return handle_set_shader_preset_rpc(
            id_val,
            *params,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "set_custom_shader") {
        return handle_set_custom_shader_rpc(
            id_val,
            *params,
            external_watcher_,
            latest_telemetry.custom_shader,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "clear_custom_shader") {
        bool dry_handled = false;
        std::string dry_reply;
        if (!try_handle_parameterless_clear_rpc(
                method, id_val, *params,
                bridge_dry_run_passed_count_, bridge_dry_run_rejected_count_,
                dry_handled, dry_reply)) {
            return dry_reply;
        }
        if (dry_handled) {
            return dry_reply;
        }
        latest_telemetry.custom_shader.active = false;
        latest_telemetry.custom_shader.path.clear();
        latest_telemetry.custom_shader.source_hash = 0u;
        latest_telemetry.custom_shader.validation_ok = true;
        latest_telemetry.custom_shader.last_error.clear();

        pending_commands.emplace_back().kind = SupervisoryCommandKind::clear_custom_shader;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"accepted\":true,\"cleared\":true}")
            : std::string{};
    }

    if (method == "trigger_boss_moment") {
        return handle_trigger_boss_moment_rpc(
            id_val,
            *params,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "set_camera_override" || method == "set_camera_director") {
        return handle_set_camera_override_rpc(
            method,
            id_val,
            *params,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "set_hd2d_camera") {
        return handle_set_hd2d_camera_rpc(
            id_val,
            *params,
            external_ecs_,
            pending_commands,
            latest_telemetry.hd2d_camera,
            latest_telemetry.hd2d_camera_preset,
            latest_telemetry.hd2d_camera_preset_custom,
            latest_telemetry.hd2d_camera_morph,
            latest_telemetry.sprite_rim,
            latest_telemetry.dof_bloom,
            latest_telemetry.color_grade,
            latest_telemetry.atmosphere,
            latest_telemetry.camera_track,
            latest_telemetry.camera_track_player,
            latest_look_bundle_name_,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "clear_camera_override") {
        bool dry_handled = false;
        std::string dry_reply;
        if (!try_handle_parameterless_clear_rpc(
                method, id_val, *params,
                bridge_dry_run_passed_count_, bridge_dry_run_rejected_count_,
                dry_handled, dry_reply)) {
            return dry_reply;
        }
        if (dry_handled) {
            return dry_reply;
        }
        pending_commands.emplace_back().kind = SupervisoryCommandKind::clear_camera_override;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"accepted\":true,\"cleared\":true}")
            : std::string{};
    }

    if (method == "reset_fx_scene") {
        bool dry_handled = false;
        std::string dry_reply;
        if (!try_handle_parameterless_clear_rpc(
                method, id_val, *params,
                bridge_dry_run_passed_count_, bridge_dry_run_rejected_count_,
                dry_handled, dry_reply)) {
            return dry_reply;
        }
        if (dry_handled) {
            return dry_reply;
        }
        latest_telemetry.custom_shader.active = false;
        latest_telemetry.custom_shader.path.clear();
        latest_telemetry.custom_shader.source_hash = 0u;
        latest_telemetry.custom_shader.validation_ok = true;
        latest_telemetry.custom_shader.last_error.clear();
        latest_telemetry.render_layers = RenderLayerMask{};
        latest_telemetry.shader_tuning = ShaderUniformTuning{};
        latest_telemetry.shader_morph = ShaderUniformMorphSummary{};
        latest_telemetry.ambient_rig = make_ambient_light_rig_preset(AmbientLightRigPresetId::daylight);
        latest_telemetry.hd2d_camera = RenderPerspectiveCameraSpec{};
        latest_telemetry.hd2d_camera_preset = Hd2dCameraPresetId::classic_flat;
        latest_telemetry.hd2d_camera_preset_custom = false;
        latest_telemetry.hd2d_camera_morph = Hd2dCameraMorphSummary{};
        latest_telemetry.hd2d_shadow_count = 0u;
        latest_telemetry.sprite_rim = RenderSpriteRimSpec{};
        latest_telemetry.dof_bloom = RenderDofBloomSpec{};
        latest_telemetry.color_grade = RenderColorGradeSpec{};
        latest_telemetry.atmosphere = RenderAtmosphereSpec{};
        latest_telemetry.camera_track = RenderCameraTrackSpec{};
        latest_telemetry.camera_track_player = Hd2dCameraTrackPlayer{};
        latest_look_bundle_name_.clear();

        pending_commands.emplace_back().kind = SupervisoryCommandKind::reset_fx_scene;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"accepted\":true,\"reset\":true}")
            : std::string{};
    }

    if (method == "set_render_layers") {
        return handle_set_render_layers_rpc(
            id_val,
            *params,
            external_ecs_,
            pending_commands,
            latest_telemetry.render_layers,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "set_shader_uniforms") {
        return handle_set_shader_uniforms_rpc(
            id_val,
            *params,
            external_ecs_,
            pending_commands,
            latest_telemetry.shader_tuning,
            latest_telemetry.shader_morph,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "trigger_emitter" || method == "trigger_particle_emitter") {
        return handle_trigger_emitter_rpc(
            method,
            id_val,
            *params,
            external_ecs_,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "set_pitch_zone" || method == "add_pitch_zone") {
        return handle_set_pitch_zone_rpc(
            id_val,
            method,
            *params,
            external_ecs_,
            external_boss_dispatcher_,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "clear_pitch_zones") {
        bool dry_handled = false;
        std::string dry_reply;
        if (!try_handle_parameterless_clear_rpc(
                method, id_val, *params,
                bridge_dry_run_passed_count_, bridge_dry_run_rejected_count_,
                dry_handled, dry_reply)) {
            return dry_reply;
        }
        if (dry_handled) {
            return dry_reply;
        }
        pending_commands.emplace_back().kind = SupervisoryCommandKind::clear_pitch_zones;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"accepted\":true,\"cleared\":true}")
            : std::string{};
    }

    if (method == "import_fx_scene_json" || method == "import_fx_scene") {
        return handle_import_fx_scene_json_rpc(
            id_val,
            *params,
            external_watcher_,
            latest_telemetry.custom_shader,
            latest_telemetry.render_layers,
            latest_telemetry.shader_tuning,
            latest_telemetry.hd2d_camera,
            latest_telemetry.hd2d_camera_preset,
            latest_telemetry.hd2d_camera_preset_custom,
            latest_telemetry.sprite_rim,
            latest_telemetry.dof_bloom,
            latest_telemetry.color_grade,
            latest_telemetry.atmosphere,
            latest_telemetry.camera_track,
            latest_telemetry.camera_track_player,
            latest_look_bundle_name_,
            pending_commands,
            bridge_dry_run_passed_count_,
            bridge_dry_run_rejected_count_);
    }

    if (method == "reset_profiler_metrics") {
        bool dry_handled = false;
        std::string dry_reply;
        if (!try_handle_parameterless_clear_rpc(
                method, id_val, *params,
                bridge_dry_run_passed_count_, bridge_dry_run_rejected_count_,
                dry_handled, dry_reply)) {
            return dry_reply;
        }
        if (dry_handled) {
            return dry_reply;
        }
        latest_telemetry.profiler = FrameProfilerSnapshot{};
        latest_telemetry.arena_telemetry.scratch_peak_bytes = 0u;
        latest_telemetry.arena_telemetry.match_arena_peak_bytes =
            latest_telemetry.arena_telemetry.match_arena_used_bytes;
        latest_telemetry.arena_telemetry.scratch_high_water_pct = 0.0f;
        latest_telemetry.arena_telemetry.overflow_count = 0u;
        latest_telemetry.arena_telemetry.frame_budget_overrun_count = 0u;
        latest_telemetry.arena_telemetry.peak_lights = 0u;
        latest_telemetry.arena_telemetry.peak_particles = 0u;
        latest_telemetry.arena_telemetry.peak_shockwaves = 0u;
        latest_telemetry.arena_telemetry.peak_auras = 0u;
        latest_telemetry.arena_telemetry.total_events_dispatched = 0u;

        pending_commands.emplace_back().kind = SupervisoryCommandKind::reset_profiler_metrics;
        return id_val != nullptr
            ? make_jsonrpc_result(id_val, "{\"accepted\":true,\"reset\":true}")
            : std::string{};
    }

    return make_jsonrpc_error(id_val, kJsonRpcMethodNotFound, "Method not found");
}

SupervisoryBridge::SupervisoryBridge(std::uint16_t port, bool original_rules_locked)
    : impl_(std::make_unique<Impl>()) {
    impl_->requested_port = port;
    impl_->original_rules_locked = original_rules_locked;
    impl_->latest_telemetry.original_rules_locked = original_rules_locked;
    format_fx_scene_digest_hex(
        PresentationEcsWorld::baseline_fx_scene_digest(),
        impl_->latest_telemetry.arena_telemetry.fx_scene_digest);
}

SupervisoryBridge::~SupervisoryBridge() {
    stop();
}

bool SupervisoryBridge::start() {
    if (impl_->running) {
        return true;
    }
    if (!impl_->net_session.initialized) {
        return false;
    }
    NativeSocket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kInvalidNativeSocket) {
        return false;
    }

    const int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof(one));
    if (!set_nonblocking(s)) {
        close_native_socket(s);
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // Strictly 127.0.0.1 only
    addr.sin_port = htons(impl_->requested_port);
    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        close_native_socket(s);
        return false;
    }
    if (::listen(s, 8) != 0) {
        close_native_socket(s);
        return false;
    }

    sockaddr_in actual{};
#ifdef _WIN32
    int actual_len = sizeof(actual);
#else
    socklen_t actual_len = sizeof(actual);
#endif
    if (::getsockname(s, reinterpret_cast<sockaddr*>(&actual), &actual_len) == 0) {
        impl_->bound_port = ntohs(actual.sin_port);
    } else {
        impl_->bound_port = impl_->requested_port;
    }
    impl_->listen_sock = s;
    impl_->running = true;
    return true;
}

void SupervisoryBridge::stop() noexcept {
    if (!impl_) {
        return;
    }
    for (auto& c : impl_->clients) {
        close_native_socket(c.sock);
        c.sock = kInvalidNativeSocket;
    }
    impl_->clients.clear();
    close_native_socket(impl_->listen_sock);
    impl_->listen_sock = kInvalidNativeSocket;
    impl_->running = false;
    impl_->bound_port = 0u;
}

bool SupervisoryBridge::is_running() const noexcept {
    return impl_->running;
}

std::uint16_t SupervisoryBridge::bound_port() const noexcept {
    return impl_->bound_port;
}

void SupervisoryBridge::set_original_rules_locked(bool locked) noexcept {
    impl_->original_rules_locked = locked;
    impl_->latest_telemetry.original_rules_locked = locked;
}

bool SupervisoryBridge::original_rules_locked() const noexcept {
    return impl_->original_rules_locked;
}

void SupervisoryBridge::set_hot_reload_watcher(HotReloadWatcher* watcher) noexcept {
    impl_->external_watcher_ = watcher;
}

HotReloadWatcher* SupervisoryBridge::hot_reload_watcher() noexcept {
    return impl_->active_watcher();
}

const HotReloadWatcher* SupervisoryBridge::hot_reload_watcher() const noexcept {
    return impl_->external_watcher_ != nullptr ? impl_->external_watcher_ : &impl_->owned_watcher_;
}

void SupervisoryBridge::set_sim_event_bus(const SimPresentationEventBus* bus) noexcept {
    impl_->external_event_bus_ = bus;
}

const SimPresentationEventBus* SupervisoryBridge::sim_event_bus() const noexcept {
    return impl_->external_event_bus_;
}

void SupervisoryBridge::set_replay_fx_recorder(const MatchReplayFxRecorder* recorder) noexcept {
    impl_->external_replay_fx_ = recorder;
}

const MatchReplayFxRecorder* SupervisoryBridge::replay_fx_recorder() const noexcept {
    return impl_->external_replay_fx_;
}

void SupervisoryBridge::set_presentation_ecs(const PresentationEcsWorld* ecs) noexcept {
    impl_->external_ecs_ = ecs;
}

const PresentationEcsWorld* SupervisoryBridge::presentation_ecs() const noexcept {
    return impl_->external_ecs_;
}

void SupervisoryBridge::set_boss_event_dispatcher(
    const agy::BossEventRuleDispatcher* dispatcher) noexcept {
    impl_->external_boss_dispatcher_ = dispatcher;
}

const agy::BossEventRuleDispatcher* SupervisoryBridge::boss_event_dispatcher() const noexcept {
    return impl_->external_boss_dispatcher_;
}

void SupervisoryBridge::set_match_persistent_arena(
    const MatchPersistentArena* persistent) noexcept {
    impl_->external_persistent_arena_ = persistent;
}

const MatchPersistentArena* SupervisoryBridge::match_persistent_arena() const noexcept {
    return impl_->external_persistent_arena_;
}

void SupervisoryBridge::update_telemetry(const SupervisoryTelemetrySnapshot& snapshot) {
    impl_->latest_telemetry = snapshot;
    impl_->latest_telemetry.original_rules_locked = impl_->original_rules_locked;
}

SupervisoryCustomShaderStatus SupervisoryBridge::custom_shader_status() const {
    return impl_->latest_telemetry.custom_shader;
}

std::string SupervisoryBridge::serialize_telemetry_json(
    const SupervisoryTelemetrySnapshot& s) const {
    return serialize_telemetry_snapshot_json(
        s,
        impl_->original_rules_locked,
        0u,
        0u,
        false,
        impl_->external_ecs_,
        impl_->external_boss_dispatcher_);
}

std::string SupervisoryBridge::process_json_rpc_line(std::string_view line) {
    return impl_->handle_line_for_client(line, nullptr);
}

void SupervisoryBridge::poll() {
    if (!impl_->running || impl_->listen_sock == kInvalidNativeSocket) {
        return;
    }

    // 1. Accept incoming localhost connections (non-blocking).
    while (impl_->clients.size() < kMaxSupervisoryClients) {
        sockaddr_in peer{};
#ifdef _WIN32
        int peer_len = sizeof(peer);
#else
        socklen_t peer_len = sizeof(peer);
#endif
        const NativeSocket client_sock = ::accept(
            impl_->listen_sock, reinterpret_cast<sockaddr*>(&peer), &peer_len);
        if (client_sock == kInvalidNativeSocket) {
            break;
        }
        if (ntohl(peer.sin_addr.s_addr) != INADDR_LOOPBACK || !set_nonblocking(client_sock)) {
            close_native_socket(client_sock);
            continue;
        }
        const int one = 1;
        setsockopt(client_sock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL)
        setsockopt(client_sock, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
        SupervisoryClientConn conn;
        conn.sock = client_sock;
        impl_->clients.push_back(std::move(conn));
    }

    // 2. Read incoming JSON-RPC lines, process requests, stream telemetry, and flush writes.
    const std::uint64_t cur_frame = impl_->latest_telemetry.frame_index;
    std::string telemetry_notification;

    for (auto& c : impl_->clients) {
        if (c.sock == kInvalidNativeSocket) {
            continue;
        }

        for (;;) {
            const auto received = ::recv(
                c.sock,
                impl_->recv_scratch.data(),
                static_cast<int>(impl_->recv_scratch.size()),
                0);
            if (received > 0) {
                if (c.recv_buf.size() + static_cast<std::size_t>(received) > kMaxSupervisoryLineBytes) {
                    close_native_socket(c.sock);
                    c.sock = kInvalidNativeSocket;
                    break;
                }
                c.recv_buf.append(impl_->recv_scratch.data(), static_cast<std::size_t>(received));
                continue;
            }
            if (received == 0) {
                close_native_socket(c.sock);
                c.sock = kInvalidNativeSocket;
                break;
            }
            if (is_would_block()) {
                break;
            }
            close_native_socket(c.sock);
            c.sock = kInvalidNativeSocket;
            break;
        }

        if (c.sock == kInvalidNativeSocket) {
            continue;
        }

        for (;;) {
            const std::size_t nl = c.recv_buf.find('\n');
            if (nl == std::string::npos) {
                break;
            }
            std::string line = c.recv_buf.substr(0u, nl);
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            c.recv_buf.erase(0u, nl + 1u);
            if (!line.empty()) {
                std::string resp = impl_->handle_line_for_client(line, &c);
                if (!resp.empty() &&
                    c.send_buf.size() + resp.size() + 1u <= kMaxSupervisoryPendingSendBytes) {
                    c.send_buf += resp;
                    c.send_buf.push_back('\n');
                }
            }
        }

        if (c.subscribed) {
            const bool due = !c.has_sent_telemetry ||
                (cur_frame > c.last_sent_frame &&
                 (cur_frame - c.last_sent_frame) >= static_cast<std::uint64_t>(c.interval_frames));
            if (due) {
                if (telemetry_notification.empty()) {
                    telemetry_notification =
                        "{\"jsonrpc\":\"2.0\",\"method\":\"telemetry.frame\",\"params\":" +
                        serialize_telemetry_json(impl_->latest_telemetry) + "}\n";
                }
                if (c.send_buf.size() + telemetry_notification.size() <= kMaxSupervisoryPendingSendBytes) {
                    c.send_buf += telemetry_notification;
                    c.last_sent_frame = cur_frame;
                    c.has_sent_telemetry = true;
                }
            }
        }

        impl_->flush_client_send(c);
    }

    impl_->clients.erase(
        std::remove_if(
            impl_->clients.begin(),
            impl_->clients.end(),
            [](const SupervisoryClientConn& c) { return c.sock == kInvalidNativeSocket; }),
        impl_->clients.end());
}

std::vector<SupervisoryCommand> SupervisoryBridge::drain_commands() {
    std::vector<SupervisoryCommand> out;
    out.swap(impl_->pending_commands);
    return out;
}

std::size_t SupervisoryBridge::connected_client_count() const noexcept {
    return impl_->clients.size();
}

} // namespace captain
