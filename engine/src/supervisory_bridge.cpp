#include "captain/supervisory_bridge.hpp"

#include "captain/classic_agy_logic_rules.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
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

std::string_view backend_kind_name(RenderBackendKind kind) noexcept {
    return kind == RenderBackendKind::opengl_33_core ? "opengl_33_core" : "software_reference";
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

} // namespace

SupervisoryTelemetrySnapshot make_supervisory_telemetry_snapshot(
    const MatchRuntimeState& state,
    const FrameScratchArena& frame_scratch,
    const MatchPersistentArena& match_persistent,
    const PresentationEcsWorld& ecs,
    const IRenderBackend* backend,
    const ClassicShaderPreset& active_shader,
    double fps,
    bool original_rules_locked) {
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
    snap.ecs_transforms = ecs.transforms().size();
    snap.ecs_point_lights = ecs.point_lights().size();
    snap.ecs_emitters = ecs.emitters().size();
    snap.ecs_particles = ecs.particles().size();
    snap.ecs_boss_auras = ecs.boss_auras().size();
    return snap;
}

bool apply_supervisory_command(
    const SupervisoryCommand& cmd,
    PresentationEcsWorld& ecs,
    IRenderBackend* backend,
    ClassicShaderPreset& active_shader,
    bool original_rules_locked) {
    if (original_rules_locked) {
        return false;
    }
    switch (cmd.kind) {
        case SupervisoryCommandKind::set_environment_lighting:
            ecs.environment_lights().upsert(kEnvironmentEntityId, cmd.lighting);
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
    }
    return false;
}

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
    std::array<char, 4096> recv_scratch{};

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
        SupervisoryBridge dummy_view(0u, original_rules_locked);
        // Serialize directly using helper below via capture; instead call local lambda or member.
        std::string snap = "{";
        const auto& s = latest_telemetry;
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
        snap += ",\"emitters\":" + std::to_string(s.ecs_emitters);
        snap += ",\"particles\":" + std::to_string(s.ecs_particles);
        snap += ",\"boss_auras\":" + std::to_string(s.ecs_boss_auras);
        snap += "}}";
        return id_val != nullptr ? make_jsonrpc_result(id_val, snap) : std::string{};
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
        method == "trigger_particle_burst" ||
        method == "set_shader_preset" ||
        method == "trigger_boss_moment";

    if (!is_mutation_method) {
        return make_jsonrpc_error(id_val, kJsonRpcMethodNotFound, "Method not found");
    }

    if (original_rules_locked) {
        return make_jsonrpc_error(
            id_val,
            kJsonRpcOriginalLockedOut,
            "Locked out in Classic Original gameplay rules mode");
    }

    if (method == "set_environment_lighting") {
        EnvironmentLightingState env{};
        if (!read_float_opt(*params, "ambient_r", 0.0f, 4.0f, env.ambient_r) ||
            !read_float_opt(*params, "ambient_g", 0.0f, 4.0f, env.ambient_g) ||
            !read_float_opt(*params, "ambient_b", 0.0f, 4.0f, env.ambient_b) ||
            !read_float_opt(*params, "ambient_intensity", 0.0f, 4.0f, env.ambient_intensity) ||
            !read_float_opt(*params, "flash_alpha", 0.0f, 1.0f, env.flash_alpha) ||
            !read_float_opt(*params, "flash_r", 0.0f, 1.0f, env.flash_r) ||
            !read_float_opt(*params, "flash_g", 0.0f, 1.0f, env.flash_g) ||
            !read_float_opt(*params, "flash_b", 0.0f, 1.0f, env.flash_b) ||
            !read_float_opt(*params, "vignette_boost", 0.0f, 1.0f, env.vignette_boost) ||
            !read_float_opt(*params, "desaturate", 0.0f, 1.0f, env.desaturate)) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Invalid EnvironmentLightingState parameters");
        }
        SupervisoryCommand cmd;
        cmd.kind = SupervisoryCommandKind::set_environment_lighting;
        cmd.lighting = env;
        pending_commands.push_back(std::move(cmd));
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
    }

    if (method == "spawn_point_light") {
        SupervisoryPointLightCommand pl{};
        std::uint32_t entity_id = kDynamicFxEntityBase;
        if (!read_u32_opt(*params, "entity_id", 1u, 0x7FFFFFFFu, entity_id) ||
            !read_float_opt(*params, "x", -4096.0f, 4096.0f, pl.x) ||
            !read_float_opt(*params, "y", -4096.0f, 4096.0f, pl.y) ||
            !read_float_opt(*params, "radius", 1.0f, 1024.0f, pl.light.radius) ||
            !read_float_opt(*params, "intensity", 0.0f, 8.0f, pl.light.intensity) ||
            !read_float_opt(*params, "r", 0.0f, 4.0f, pl.light.r) ||
            !read_float_opt(*params, "g", 0.0f, 4.0f, pl.light.g) ||
            !read_float_opt(*params, "b", 0.0f, 4.0f, pl.light.b) ||
            !read_bool_opt(*params, "active", pl.light.active)) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Invalid PointLight2D parameters");
        }
        pl.entity_id = entity_id;
        SupervisoryCommand cmd;
        cmd.kind = SupervisoryCommandKind::spawn_point_light;
        cmd.point_light = pl;
        pending_commands.push_back(std::move(cmd));
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
    }

    if (method == "clear_point_lights") {
        SupervisoryCommand cmd;
        cmd.kind = SupervisoryCommandKind::clear_point_lights;
        pending_commands.push_back(std::move(cmd));
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
    }

    if (method == "trigger_particle_burst") {
        SupervisoryParticleBurstCommand pb{};
        std::uint32_t color_start = pb.spec.color_start_rgba;
        std::uint32_t color_end = pb.spec.color_end_rgba;
        if (!read_float_opt(*params, "x", -4096.0f, 4096.0f, pb.origin_x) ||
            !read_float_opt(*params, "y", -4096.0f, 4096.0f, pb.origin_y) ||
            !read_u32_opt(*params, "count", 1u, 256u, pb.count) ||
            !read_float_opt(*params, "lifetime_sec", 0.05f, 10.0f, pb.spec.lifetime_sec) ||
            !read_float_opt(*params, "speed_min", 0.0f, 1000.0f, pb.spec.speed_min) ||
            !read_float_opt(*params, "speed_max", 0.0f, 1000.0f, pb.spec.speed_max) ||
            !read_float_opt(*params, "size_px", 1.0f, 32.0f, pb.spec.size_px) ||
            !read_u32_opt(*params, "color_start_rgba", 0u, 0xFFFFFFFFu, color_start) ||
            !read_u32_opt(*params, "color_end_rgba", 0u, 0xFFFFFFFFu, color_end) ||
            !read_bool_opt(*params, "additive", pb.spec.additive)) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Invalid particle burst parameters");
        }
        pb.spec.color_start_rgba = color_start;
        pb.spec.color_end_rgba = color_end;
        SupervisoryCommand cmd;
        cmd.kind = SupervisoryCommandKind::trigger_particle_burst;
        cmd.particle_burst = pb;
        pending_commands.push_back(std::move(cmd));
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
    }

    if (method == "set_shader_preset") {
        const ClassicJsonValue* preset_val = params->find("preset");
        if (preset_val == nullptr || preset_val->type != ClassicJsonType::string) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Missing preset string");
        }
        const auto preset_id = parse_classic_shader_preset_id(preset_val->string_value);
        if (!preset_id.has_value() || *preset_id == ClassicShaderPresetId::custom_external) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Unsupported shader preset id");
        }
        ClassicShaderPreset preset = builtin_classic_shader_preset(*preset_id);
        if (!read_float_opt(*params, "scanline_strength", 0.0f, 1.0f, preset.scanline_strength) ||
            !read_float_opt(*params, "mask_strength", 0.0f, 1.0f, preset.mask_strength) ||
            !read_float_opt(*params, "curvature", 0.0f, 0.5f, preset.curvature) ||
            !read_float_opt(*params, "bloom_strength", 0.0f, 1.0f, preset.bloom_strength) ||
            !read_float_opt(*params, "gamma", 1.0f, 3.2f, preset.gamma) ||
            !read_float_opt(*params, "saturation", 0.0f, 2.0f, preset.saturation) ||
            !read_float_opt(*params, "warmth", -1.0f, 1.0f, preset.warmth) ||
            !read_float_opt(*params, "vignette_strength", 0.0f, 1.0f, preset.vignette_strength)) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Shader preset parameter out of range");
        }
        SupervisoryCommand cmd;
        cmd.kind = SupervisoryCommandKind::set_shader_preset;
        cmd.shader_preset = std::move(preset);
        pending_commands.push_back(std::move(cmd));
        return id_val != nullptr ? make_jsonrpc_result(id_val, "{\"accepted\":true}") : std::string{};
    }

    if (method == "trigger_boss_moment") {
        const ClassicJsonValue* arch_val = params->find("archetype");
        if (arch_val == nullptr || arch_val->type != ClassicJsonType::string) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Missing archetype string");
        }
        agy::BossMomentArchetype archetype = agy::BossMomentArchetype::overdrive_aura;
        if (!agy::parse_boss_moment_archetype(arch_val->string_value, archetype)) {
            return make_jsonrpc_error(
                id_val,
                kJsonRpcInvalidParams,
                "Unsupported archetype (expected overdrive_aura|floodlight_surge|keeper_iron_wall|stadium_rain)");
        }
        std::uint32_t entity_id = kBallEntityId;
        if (!read_u32_opt(*params, "entity_id", 1u, 0x7FFFFFFFu, entity_id)) {
            return make_jsonrpc_error(id_val, kJsonRpcInvalidParams, "Invalid entity_id parameter");
        }

        SupervisoryCommand cmd;
        cmd.kind = SupervisoryCommandKind::trigger_boss_moment;
        cmd.boss_moment = SupervisoryBossMomentCommand{archetype, entity_id};
        pending_commands.push_back(std::move(cmd));

        if (id_val == nullptr) {
            return std::string{};
        }
        const agy::BossMomentArchetypePreset preset = agy::builtin_boss_moment_archetype(archetype);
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

    return make_jsonrpc_error(id_val, kJsonRpcMethodNotFound, "Method not found");
}

SupervisoryBridge::SupervisoryBridge(std::uint16_t port, bool original_rules_locked)
    : impl_(std::make_unique<Impl>()) {
    impl_->requested_port = port;
    impl_->original_rules_locked = original_rules_locked;
    impl_->latest_telemetry.original_rules_locked = original_rules_locked;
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

void SupervisoryBridge::update_telemetry(const SupervisoryTelemetrySnapshot& snapshot) {
    impl_->latest_telemetry = snapshot;
    impl_->latest_telemetry.original_rules_locked = impl_->original_rules_locked;
}

std::string SupervisoryBridge::serialize_telemetry_json(
    const SupervisoryTelemetrySnapshot& s) const {
    std::string snap = "{";
    snap += "\"frame_index\":" + std::to_string(s.frame_index);
    snap += ",\"fps\":" + format_double(s.fps);
    snap += ",\"match_phase\":" + json_escape(s.match_phase_name);
    snap += ",\"match_phase_id\":" + std::to_string(s.match_phase_id);
    snap += ",\"match_clock\":" + std::to_string(s.match_clock);
    snap += ",\"home_goals\":" + std::to_string(s.home_goals);
    snap += ",\"away_goals\":" + std::to_string(s.away_goals);
    snap += ",\"original_rules_locked\":" + std::string(impl_->original_rules_locked ? "true" : "false");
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
    snap += ",\"emitters\":" + std::to_string(s.ecs_emitters);
    snap += ",\"particles\":" + std::to_string(s.ecs_particles);
    snap += ",\"boss_auras\":" + std::to_string(s.ecs_boss_auras);
    snap += "}}";
    return snap;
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
