#include "captain/classic_host_foundation_runtime.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

thread_local bool g_track_thread_heap_allocs = false;
std::atomic<std::size_t> g_tracked_heap_allocs{0u};

} // namespace

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new(std::size_t size) {
    if (g_track_thread_heap_allocs) {
        g_tracked_heap_allocs.fetch_add(1u, std::memory_order_relaxed);
    }
    if (void* ptr = std::malloc(size == 0u ? 1u : size)) {
        return ptr;
    }
    throw std::bad_alloc();
}

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

void test_cli_parsing_defaults_and_validation() {
    ClassicFoundationHostConfig cfg;
    check(cfg.renderer_mode == ClassicFoundationRendererMode::sw, "default renderer is sw");
    check(!cfg.supervisory_port.has_value(), "supervisory port disabled by default");

    std::string err;
    check(parse_classic_foundation_cli_tokens(
        {"--lang", "ar", "--renderer", "auto", "--supervisory-port", "47800", "--render-check"},
        cfg, err), "valid CLI flags parse cleanly alongside unrelated host flags");
    check(cfg.renderer_mode == ClassicFoundationRendererMode::auto_select, "renderer set to auto");
    check(cfg.supervisory_port == std::optional<std::uint16_t>(static_cast<std::uint16_t>(47800u)),
        "supervisory port parsed");

    const ClassicFoundationHostConfig before = cfg;
    check(!parse_classic_foundation_cli_tokens({"--renderer=vulkan"}, cfg, err),
        "unsupported renderer rejected");
    check(cfg.renderer_mode == before.renderer_mode, "failed CLI parse is atomic");
    check(!parse_classic_foundation_cli_tokens({"--supervisory-port", "70000"}, cfg, err),
        "out-of-range port rejected");
}

void test_crisp_sw_pixel_preservation_and_stage_cache() {
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = true;
    cfg.canvas_width = 128;
    cfg.canvas_height = 128;

    ClassicHostFoundationRuntime rt;
    check(rt.initialize(cfg), "runtime initializes in sw mode");

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    catalog->team_records[5] = std::vector<std::uint8_t>{0x11u, 0x22u, 0x33u};
    content->data->classic_fixtures = catalog;
    check(rt.cache_match_content(*content), "34-stage cache built via MatchPersistentArena");

    auto stage5 = std::make_unique<MatchContent>();
    check(rt.resolve_cached_stage_content(5u, *content, *stage5), "stage 5 resolved from cache");
    check(stage5->data.has_value() &&
          stage5->data->selected_classic_stage == std::optional<std::uint8_t>(static_cast<std::uint8_t>(5u)),
        "stage 5 selected_classic_stage populated");

    ClassicRgbaSurface surf = ClassicRgbaSurface::create(128, 128, ClassicPixelFormat::rgba8888);
    surf.clear(ClassicRgbaColor{25u, 90u, 35u, 255u});
    surf.fill_rect(20, 20, 16, 16, ClassicRgbaColor{240u, 240u, 240u, 255u}, false);
    const std::vector<std::uint8_t> baseline = surf.pixels;

    auto step = std::make_unique<MatchStepResult>();
    step->state.session.phase = FieldSessionPhase::player_control;
    step->state.session.current.field.ball_x = 64u;
    step->state.session.current.field.ball_y = 64u;
    step->events.push_back(MatchEvent{ControlPresentationRequest{ControlPresentationKind::script, 12u, 0u}});

    rt.begin_frame();
    rt.consume_match_step(step->state, *step, nullptr, true, 1.0f / 60.0f, true);
    const ClassicPresentViewport vp = compute_present_viewport(128, 128, ClassicAspectMode::aspect_4_3);
    const ClassicShaderPreset crisp = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    check(rt.render_fx_and_lighting(surf, vp, crisp), "render_fx_and_lighting succeeds in crisp sw mode");
    rt.end_frame(60.0);

    check(surf.pixels == baseline,
        "Original mode + crisp SW preserves surface pixels 100% byte-for-byte");
    check(rt.frame_scratch().telemetry().frame_index == 1u, "frame scratch index tracked");
}

void test_gl_fallback_boss_moments_and_supervisory_roundtrip() {
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::gl; // graceful fallback to SW without GL context
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);
    cfg.original_rules_locked = false;
    cfg.canvas_width = 160;
    cfg.canvas_height = 120;

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "runtime initializes in gl mode with graceful fallback");
    check(rt->backend_capabilities().fell_back_to_software, "graceful SW fallback active");
    check(rt->is_supervisory_running() && rt->supervisory_bound_port() != 0u,
        "supervisory TCP bridge running on 127.0.0.1");

    const agy::ScriptPack pack = agy::make_boss_moment_script_pack({
        agy::ScriptEntry{
            "boss_flare",
            agy::ScriptHook::on_shot_compare,
            true,
            "if (sim_is_boss_stage && sim_is_special_shot) { "
            "boss_aura_active = true; boss_aura_tier = 2; "
            "boss_aura_intensity_bp = 1.5000; boss_aura_radius_px = 40; "
            "boss_ambient_intensity_bp = 0.6000; boss_burst_particles = 12; "
            "boss_point_light_intensity_bp = 1.4000; boss_point_light_radius_px = 48; }"
        }
    });
    agy::ScriptHookRegistry registry;
    agy::ScriptError err;
    check(registry.load(pack, err), "boss moment script pack loaded");

    auto step = std::make_unique<MatchStepResult>();
    step->state.session.phase = FieldSessionPhase::shot_flight_pending;
    step->state.session.current.clock.remaining = 88u;
    step->state.session.current.field.ball_x = 80u;
    step->state.session.current.field.ball_y = 60u;
    step->state.session.current.field.ball_owner = 9u;
    step->events.push_back(MatchEvent{ControlPresentationRequest{ControlPresentationKind::script, 50u, 0u}});

    ClassicRgbaSurface surf = ClassicRgbaSurface::create(160, 120, ClassicPixelFormat::rgba8888);
    surf.clear(ClassicRgbaColor{40u, 100u, 50u, 255u});
    const std::vector<std::uint8_t> before = surf.pixels;

    rt->begin_frame();
    rt->consume_match_step(step->state, *step, &registry, true, 1.0f / 60.0f, true);
    check(rt->ecs().boss_auras().size() == 1u && rt->ecs().particles().size() > 0u,
        "boss moment script spawned aura and particles in ECS");

    ClassicPresentViewport vp{};
    vp.content_x = 0;
    vp.content_y = 0;
    vp.content_width = 160;
    vp.content_height = 120;
    vp.logical_width = 160;
    vp.logical_height = 120;
    const ClassicShaderPreset crisp = builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel);
    check(rt->render_fx_and_lighting(surf, vp, crisp), "FX and lighting composited onto surface");
    check(surf.pixels != before, "Rebirth FX/lighting modifies surface pixels");
    rt->end_frame(60.0);

    // Connect via localhost TCP socket and trigger a live point light via JSON-RPC.
#ifdef _WIN32
    WSADATA wsa{};
    const bool wsa_ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    check(wsa_ok, "WSAStartup ok");
    SOCKET sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock != INVALID_SOCKET, "client socket created");
#else
    int sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock >= 0, "client socket created");
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(rt->supervisory_bound_port());
    check(::connect(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0,
        "connected to supervisory port");
    const std::string cmd =
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"spawn_point_light\","
        "\"params\":{\"entity_id\":1050,\"x\":40.0,\"y\":40.0,\"radius\":32.0,\"intensity\":1.5}}\n";
    check(::send(sock, cmd.data(), static_cast<int>(cmd.size()), 0) == static_cast<int>(cmd.size()),
        "JSON-RPC command sent");

    std::size_t applied = 0u;
    for (int i = 0; i < 40 && applied == 0u; ++i) {
        applied += rt->poll_supervisory();
    }
    check(applied == 1u && rt->ecs().point_lights().contains(1050u),
        "supervisory command polled and applied to ECS");

    check(rt->trigger_boss_moment_archetype(agy::BossMomentArchetype::overdrive_aura),
        "trigger_boss_moment_archetype succeeds in Rebirth mode");
    check(rt->active_boss_banner().has_value() &&
          rt->active_boss_banner()->en == "OVERDRIVE STRIKE AURA",
        "active_boss_banner exposes trilingual banner metadata");
    check(rt->trigger_weather_effect(StadiumWeatherKind::stadium_rain, 0.9f),
        "trigger_weather_effect succeeds in Rebirth mode");

    rt->set_original_rules_locked(true);
    check(!rt->trigger_boss_moment_archetype(agy::BossMomentArchetype::floodlight_surge),
        "Original mode locks out trigger_boss_moment_archetype");
    check(!rt->trigger_weather_effect(StadiumWeatherKind::dusk_floodlights, 1.0f),
        "Original mode locks out trigger_weather_effect");

#ifdef _WIN32
    closesocket(sock);
    WSACleanup();
#else
    ::close(sock);
#endif
    rt->shutdown();
}

void write_runtime_test_file(const std::filesystem::path& path, std::string_view content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Cannot open runtime test file");
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
}

struct ScopedTempRuntimeModDir {
    std::filesystem::path path;
    explicit ScopedTempRuntimeModDir(const char* tag) {
        const auto stamp = static_cast<unsigned long long>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        path = std::filesystem::temp_directory_path() /
               ("cmj_rt_mod_" + std::string(tag) + "_" + std::to_string(stamp));
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path);
    }
    ~ScopedTempRuntimeModDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void test_runtime_profiler_and_live_mod_reload_tcp() {
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);
    cfg.original_rules_locked = false;
    cfg.canvas_width = 128;
    cfg.canvas_height = 128;

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "runtime initializes for profiler and hot-reload test");

    // Pump 130 frames to verify 120-frame rolling profiler history and p95/avg calculation.
    for (int f = 1; f <= 130; ++f) {
        rt->begin_frame();
        rt->record_frame_phases_us(
            100u + static_cast<std::uint64_t>(f),
            40u,
            180u,
            20u,
            static_cast<std::uint64_t>(f) * 100u);
        rt->end_frame(60.0);
    }
    const FrameProfilerSnapshot prof = rt->profiler_snapshot();
    check(prof.sample_count == kFrameProfilerHistoryCapacity, "runtime profiler keeps 120 samples");
    check(prof.frame_history_us[0] == 1100u && prof.frame_history_us[119] == 13000u,
        "runtime profiler window slides cleanly over frames 11..130");
    check(prof.p95_frame_us > 12000u && prof.avg_frame_us > 7000.0,
        "runtime profiler computes avg_frame_us and p95_frame_us");

    ScopedTempRuntimeModDir dir("live");
    write_runtime_test_file(
        dir.path / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"runtime.live.mod\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"Runtime Live\",\"ar\":\"تجربة\",\"ja\":\"テスト\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}");
    write_runtime_test_file(
        dir.path / "shader_preset.json",
        "{\"id\":\"crt_scanlines\",\"name\":\"rt_crt_1\",\"scanline_strength\":0.25}");
    write_runtime_test_file(
        dir.path / "rules.json",
        "{\"schema_version\":1,\"preset\":\"original\"}");

    std::string err;
    check(rt->attach_mod_pack(dir.path, err, 0u), "runtime attaches mod pack");
    check(rt->active_shader().name == "rt_crt_1", "attached mod shader preset applied");

    // Edit shader_preset.json and trigger reload_mod_pack via TCP loopback.
    write_runtime_test_file(
        dir.path / "shader_preset.json",
        "{\"id\":\"ntsc_warm\",\"name\":\"rt_ntsc_2\",\"warmth\":0.20}");

#ifdef _WIN32
    WSADATA wsa{};
    check(WSAStartup(MAKEWORD(2, 2), &wsa) == 0, "WSAStartup ok");
    SOCKET sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock != INVALID_SOCKET, "TCP socket created");
#else
    int sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(sock >= 0, "TCP socket created");
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(rt->supervisory_bound_port());
    check(::connect(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0,
        "connected to supervisory port");

    const std::string rpc_req =
        "{\"jsonrpc\":\"2.0\",\"id\":77,\"method\":\"reload_mod_pack\",\"params\":{}}\n"
        "{\"jsonrpc\":\"2.0\",\"id\":78,\"method\":\"get_telemetry\",\"params\":{}}\n";
    check(::send(sock, rpc_req.data(), static_cast<int>(rpc_req.size()), 0) ==
          static_cast<int>(rpc_req.size()),
        "sent reload_mod_pack and get_telemetry RPCs");

    std::string resp_acc;
    char buf[4096];
    auto has_two_lines = [&]() {
        const std::size_t first = resp_acc.find('\n');
        return first != std::string::npos && resp_acc.find('\n', first + 1u) != std::string::npos;
    };
    for (int i = 0; i < 60 && !has_two_lines(); ++i) {
        rt->poll_supervisory();
#ifdef _WIN32
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(sock, &rfds);
        timeval tv{0, 5000};
        if (::select(0, &rfds, nullptr, nullptr, &tv) > 0) {
            const int n = ::recv(sock, buf, sizeof(buf), 0);
            if (n > 0) {
                resp_acc.append(buf, static_cast<std::size_t>(n));
            }
        }
#else
        const ssize_t n = ::recv(sock, buf, sizeof(buf), MSG_DONTWAIT);
        if (n > 0) {
            resp_acc.append(buf, static_cast<std::size_t>(n));
        }
#endif
    }
    check(resp_acc.find("\"id\":77") != std::string::npos &&
          resp_acc.find("\"reloaded\":true") != std::string::npos,
        "reload_mod_pack RPC succeeded over TCP");
    check(resp_acc.find("\"id\":78") != std::string::npos &&
          resp_acc.find("\"profiler\":{") != std::string::npos &&
          resp_acc.find("\"hot_reload\":{\"attached\":true") != std::string::npos,
        "get_telemetry streams profiler and hot_reload status");
    check(rt->active_shader().name == "rt_ntsc_2" &&
          rt->hot_reload_watcher().generation() == 2u,
        "runtime updated active_shader from hot-reloaded mod pack");

#ifdef _WIN32
    closesocket(sock);
    WSACleanup();
#else
    ::close(sock);
#endif
    rt->shutdown();
}

void test_runtime_custom_shader_rpc_rollback_and_sim_events_stream() {
    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::auto_select;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);
    check(rt->initialize(cfg), "runtime initializes for Wave C custom shader + sim events");

    auto state = std::make_unique<MatchRuntimeState>();
    state->last_sequence = 11u;
    state->session.phase = FieldSessionPhase::goal_celebration_pending;
    state->session.score = MatchScoreContext{1u, 0u, 0u};
    auto step = std::make_unique<MatchStepResult>();
    rt->consume_match_step(*state, *step, nullptr, true, 1.0f / 60.0f, false);
    check(rt->camera_zoom_bias() > 1.0f,
        "host camera_zoom_bias() reflects goal celebration zoom bias in Rebirth mode");

    // Trigger sandbox rejection via SupervisoryBridge line handler and sync through poll_supervisory.
    const std::string bad_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":91,\"method\":\"set_custom_shader\",\"params\":{\"source\":\"#version 330 core\\nimageStore(x);\"}}");
    check(bad_resp.find("-32602") != std::string::npos,
        "runtime supervisory rejects forbidden GLSL keyword");
    (void)rt->poll_supervisory();

    const std::string tel_json = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":92,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_json.find("\"rollback_count\":1") != std::string::npos &&
          tel_json.find("\"validation_ok\":false") != std::string::npos &&
          tel_json.find("\"recent_sim_events\":{\"total_emitted\":1") != std::string::npos &&
          tel_json.find("\"script_hooks\":{\"rules_loaded\":4,\"triggers_fired\":1,"
                         "\"last_triggered_archetype\":\"floodlight_surge\","
                         "\"last_event_kind\":\"goal_scored\","
                         "\"last_triggered_pitch_zone\":\"none\"}") != std::string::npos,
        "runtime telemetry retains custom_shader rollback_count, recent_sim_events, and script_hooks");

    // Classic Original mode bypasses BossEventRuleDispatcher completely (0 triggers fired).
    rt->set_original_rules_locked(true);
    state->last_sequence = 12u;
    state->session.phase = FieldSessionPhase::shot_flight_pending;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    state->session.special_move_context = sm;
    rt->consume_match_step(*state, *step, nullptr, true, 1.0f / 60.0f, true);
    check(rt->boss_event_dispatcher().triggers_fired() == 1u,
        "Original mode lock keeps boss_event_dispatcher triggers_fired unchanged");
    rt->set_original_rules_locked(false);

    // Clear custom shader back to built-in preset cleanly.
    const std::string clr_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":93,\"method\":\"clear_custom_shader\",\"params\":{}}");
    check(clr_resp.find("\"cleared\":true") != std::string::npos,
        "clear_custom_shader succeeds");
    (void)rt->poll_supervisory();
    check(!rt->custom_shader_status().active && rt->custom_shader_status().validation_ok,
        "runtime clear_custom_shader restores clean built-in shader status");

    const std::string trace_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":94,\"method\":\"get_event_trace\",\"params\":{}}");
    check(trace_resp.find("\"returned_count\":1") != std::string::npos &&
          trace_resp.find("\"sequence\":11") != std::string::npos &&
          trace_resp.find("\"kind\":\"goal_scored\"") != std::string::npos,
        "runtime wired get_event_trace serves full ring event timeline");

    // Verify host camera getters strictly neutral when Original locked, plus manifest RPC.
    rt->set_original_rules_locked(true);
    check(rt->camera_shake_x() == 0.0f &&
          rt->camera_shake_y() == 0.0f &&
          rt->camera_zoom_bias() == 1.0f,
        "host camera getters return strictly neutral 0.0f / 0.0f / 1.0f when Original locked");

    // Verify host replay_fx_recorder() captured the Rebirth goal/boss keyframe, skipped
    // the locked Original step, and serves get_replay_fx_keyframes cleanly.
    const std::size_t kf_before_lock = rt->replay_fx_recorder().keyframe_count();
    check(kf_before_lock >= 1u,
        "runtime replay_fx_recorder captures Rebirth goal/boss keyframe");

    const std::string manifest_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":95,\"method\":\"get_foundation_manifest\",\"params\":{}}");
    check(manifest_resp.find("\"max_lighting_keyframes\":8") != std::string::npos &&
          manifest_resp.find("\"max_boss_event_rules\":16") != std::string::npos,
        "runtime wired get_foundation_manifest returns foundation capabilities");

    const std::string replay_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":96,\"method\":\"get_replay_fx_keyframes\",\"params\":{}}");
    check(replay_resp.find("\"returned_count\":") != std::string::npos &&
          replay_resp.find("\"step_sequence\":11") != std::string::npos &&
          replay_resp.find("\"boss_archetype\":\"floodlight_surge\"") != std::string::npos,
        "runtime wired get_replay_fx_keyframes serves recorded FX timeline even when Original locked");

    // Supervisory camera director RPCs: -32001 when Original locked, active when unlocked!
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":97,\"method\":\"set_camera_override\",\"params\":{\"zoom\":1.15,\"pan_x\":12,\"pan_y\":-8}}")
              .find("-32001") != std::string::npos,
        "runtime locks out set_camera_override with -32001 in Original mode");
    rt->set_original_rules_locked(false);
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":98,\"method\":\"set_camera_override\",\"params\":{\"zoom\":1.25,\"pan_x\":16,\"pan_y\":-10}}")
              .find("\"accepted\":true") != std::string::npos,
        "runtime accepts set_camera_override in Rebirth mode");
    (void)rt->poll_supervisory();
    check(rt->has_camera_override() &&
          std::fabs(rt->camera_zoom_bias() - 1.25f) < 0.10f &&
          std::fabs(rt->camera_pan_x() - 16.0f) < 1e-4f &&
          std::fabs(rt->camera_pan_y() - (-10.0f)) < 1e-4f,
        "runtime camera director override reflects in host getters");
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":99,\"method\":\"clear_camera_override\",\"params\":{}}")
              .find("\"cleared\":true") != std::string::npos,
        "runtime accepts clear_camera_override");
    (void)rt->poll_supervisory();
    check(!rt->has_camera_override() && rt->camera_pan_x() == 0.0f && rt->camera_pan_y() == 0.0f,
        "runtime clear_camera_override restores neutral host camera getters");

    // Runtime inspect_ecs_entities + reset_fx_scene verify end-to-end scene cleanup!
    const std::string pre_reset_inspect = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":100,\"method\":\"inspect_ecs_entities\",\"params\":{}}");
    check(pre_reset_inspect.find("\"ecs_attached\":true") != std::string::npos &&
          pre_reset_inspect.find("\"boss_auras\":[") != std::string::npos,
        "runtime inspect_ecs_entities reflects live ECS state before reset");
    const std::string pre_uniforms = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":103,\"method\":\"get_active_shader_uniforms\",\"params\":{}}");
    check(pre_uniforms.find("\"ecs_attached\":true") != std::string::npos &&
          pre_uniforms.find("\"lighting_schedule_progress_pct\":") != std::string::npos &&
          pre_uniforms.find("\"active_emitter_count\":") != std::string::npos,
        "runtime wired get_active_shader_uniforms returns live ECS uniforms");
    const std::string list_emit_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":104,\"method\":\"list_emitter_profiles\",\"params\":{}}");
    check(list_emit_resp.find("\"ecs_attached\":true") != std::string::npos &&
          list_emit_resp.find("\"profiles\":[") != std::string::npos,
        "runtime wired list_emitter_profiles returns clean JSON array");
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "runtime accepts reset_fx_scene in Rebirth mode");
    (void)rt->poll_supervisory();
    const std::string post_reset_inspect = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":102,\"method\":\"inspect_ecs_entities\",\"params\":{}}");
    check(post_reset_inspect.find("\"point_lights\":[]") != std::string::npos &&
          post_reset_inspect.find("\"spot_lights\":[]") != std::string::npos &&
          post_reset_inspect.find("\"boss_auras\":[]") != std::string::npos &&
          post_reset_inspect.find("\"shockwave_count\":0") != std::string::npos &&
          post_reset_inspect.find("\"particle_count\":0") != std::string::npos &&
          post_reset_inspect.find("\"camera_override_active\":false") != std::string::npos,
        "runtime reset_fx_scene cleanly empties all ECS FX pools and camera override");

    // Verify set_pitch_zone + list_pitch_zones + consume_match_step spatial evaluation & Original lockout.
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":105,\"method\":\"set_pitch_zone\","
              "\"params\":{\"id\":\"runtime_box\",\"min_x\":196,\"max_x\":240,\"min_y\":70,\"max_y\":170,"
              "\"require_possession\":true,\"cooldown_frames\":20,\"archetype\":\"overdrive_aura\"}}")
              .find("\"accepted\":true") != std::string::npos,
        "runtime accepts set_pitch_zone in Rebirth mode");
    (void)rt->poll_supervisory();
    const std::string pz_listed = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":106,\"method\":\"list_pitch_zones\",\"params\":{}}");
    check(pz_listed.find("\"dispatcher_attached\":true") != std::string::npos &&
          pz_listed.find("\"count\":1") != std::string::npos &&
          pz_listed.find("\"id\":\"runtime_box\"") != std::string::npos,
        "runtime list_pitch_zones reports active PitchTriggerZone");

    auto zone_state = std::make_unique<MatchRuntimeState>();
    auto zone_step = std::make_unique<MatchStepResult>();
    zone_state->last_sequence = 50u;
    zone_state->session.phase = FieldSessionPhase::field;
    zone_state->session.current.field.ball_x = 212u;
    zone_state->session.current.field.ball_y = 115u;
    zone_state->session.current.field.ball_owner = 9u;
    const std::uint64_t triggers_before = rt->boss_event_dispatcher().telemetry().triggers_fired;
    rt->consume_match_step(*zone_state, *zone_step, nullptr, true, 1.0f / 60.0f, false);
    check(rt->boss_event_dispatcher().telemetry().triggers_fired == triggers_before + 1u &&
          rt->ecs().boss_auras().contains(kFieldPlayerEntityBase + 9u),
        "consume_match_step fires PitchTriggerZone on carrier entry in Rebirth mode");

    (void)rt->poll_supervisory();
    const std::string tel_zone = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":108,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_zone.find("\"weather_blend_pct\":") != std::string::npos &&
          tel_zone.find("\"last_triggered_pitch_zone\":\"runtime_box\"") != std::string::npos,
        "runtime get_telemetry exposes weather_blend_pct and last_triggered_pitch_zone");

    const std::string export_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":109,\"method\":\"export_fx_scene_json\",\"params\":{}}");
    check(export_resp.find("\"schema_version\":1") != std::string::npos &&
          export_resp.find("runtime_box") != std::string::npos,
        "runtime export_fx_scene_json returns serialized level/FX pack containing runtime_box");

    // Verify match-tension modulator rises on clutch state in Rebirth and locks to 1.0f in Original.
    zone_state->session.current.clock.remaining = 12u;
    zone_state->session.score = MatchScoreContext{2u, 2u, 0u};
    zone_state->session.current.field.roster[9].level = 10u;
    zone_state->session.current.field.roster[9].stamina = 75u;
    for (int f = 0; f < 20; ++f) {
        rt->consume_match_step(*zone_state, *zone_step, nullptr, true, 1.0f / 60.0f, false);
    }
    check(rt->tension_scalar() > 1.15f && rt->tension_scalar() <= 1.3501f,
        "runtime tension_scalar modulates smoothly on clutch clock/score/stamina");

    // Verify import_fx_scene_json updates live runtime atomically and rejects malformed payloads.
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":110,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"{bad\"}}")
              .find("-32602") != std::string::npos,
        "runtime import_fx_scene_json rejects malformed payload with -32602");
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":111,\"method\":\"import_fx_scene_json\","
              "\"params\":{\"json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"pitch_zones\\\":[{\\\"id\\\":\\\"imported_box\\\",\\\"min_x\\\":10,\\\"max_x\\\":50,\\\"min_y\\\":10,\\\"max_y\\\":50,\\\"archetype\\\":\\\"overdrive_aura\\\"}]}\"}}")
              .find("\"accepted\":true") != std::string::npos,
        "runtime import_fx_scene_json accepts valid scene payload");
    (void)rt->poll_supervisory();
    check(rt->boss_event_dispatcher().pitch_zones().find_by_id("imported_box") != nullptr &&
          rt->boss_event_dispatcher().pitch_zones().find_by_id("runtime_box") == nullptr,
        "runtime import_fx_scene_json swaps active pitch_zones atomically");

    rt->set_original_rules_locked(true);
    check(rt->tension_scalar() == 1.0f &&
          !rt->trigger_audio_cutin_pulse(0.9f, SimTeamSide::home, 140.0f, 110.0f),
        "runtime tension_scalar locks to 1.0f and trigger_audio_cutin_pulse is locked out in Classic Original mode");
    rt->set_original_rules_locked(false);

    check(rt->trigger_audio_cutin_pulse(0.9f, SimTeamSide::home, 140.0f, 110.0f) &&
          rt->ecs().active_environment_lighting().flash_alpha <= 0.0801f &&
          rt->ecs().point_lights().contains(kAudioCutinPointLightEntityId),
        "runtime trigger_audio_cutin_pulse pulses rim flash <= 0.08 and carrier PointLight2D in Rebirth mode");
    const std::string reb_uni = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":112,\"method\":\"get_active_shader_uniforms\",\"params\":{}}");
    check(reb_uni.find("\"tension_scalar\":1.") != std::string::npos &&
          reb_uni.find("\"tension_scalar\":1.0000") == std::string::npos,
        "runtime get_active_shader_uniforms exposes live tension_scalar");

    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":107,\"method\":\"clear_pitch_zones\",\"params\":{}}")
              .find("\"cleared\":true") != std::string::npos,
        "runtime clear_pitch_zones succeeds cleanly");
    (void)rt->poll_supervisory();
    check(rt->boss_event_dispatcher().pitch_zones().count == 0u,
        "runtime clear_pitch_zones removes all active zones");
    rt->shutdown();
}

void test_runtime_conditional_rule_and_render_layers_reset() {
    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);
    check(rt->initialize(cfg), "Rebirth runtime initializes for conditional rule & layer test");

    const std::string imp_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\""
        "{\\\"schema_version\\\":1,\\\"rules\\\":[{\\\"id\\\":\\\"runtime_comeback\\\",\\\"event_kind\\\":\\\"special_shot_launch\\\",\\\"min_intensity_x100\\\":0,\\\"cooldown_frames\\\":5,\\\"once_per_half\\\":false,\\\"archetype\\\":\\\"overdrive_aura\\\",\\\"weather_override\\\":\\\"golden_overdrive\\\",\\\"camera_trauma_boost\\\":0.2,\\\"min_clock\\\":0,\\\"max_clock\\\":45,\\\"min_score_diff\\\":-10,\\\"max_score_diff\\\":-1,\\\"enabled\\\":true}]}\"}}");
    check(imp_resp.find("\"accepted\":true") != std::string::npos,
        "runtime accepts conditional BossEventRule via import_fx_scene_json");
    (void)rt->poll_supervisory();
    check(rt->boss_event_dispatcher().rule_count() == 1u,
        "runtime installed 1 conditional BossEventRule");

    auto st = std::make_unique<MatchRuntimeState>();
    auto step = std::make_unique<MatchStepResult>();
    st->last_sequence = 1u;
    st->session.phase = FieldSessionPhase::shot_flight_pending;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    st->session.special_move_context = sm;
    st->session.current.clock.remaining = 25u;
    st->session.score = MatchScoreContext{0u, 1u, 0u};
    st->session.current.field.ball_x = 180u;
    st->session.current.field.ball_y = 110u;
    st->session.current.field.ball_owner = 10u;
    rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
    check(rt->boss_event_dispatcher().telemetry().triggers_fired >= 1u,
        "runtime live clock=25 and score_diff=-1 triggers conditional comeback BossEventRule");

    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_render_layers\",\"params\":{\"lights\":false,\"custom_shader\":false}}")
              .find("\"lights\":false") != std::string::npos,
        "runtime set_render_layers RPC toggles lights and custom_shader off");
    (void)rt->poll_supervisory();
    check(!rt->ecs().render_layers().lights &&
          !rt->ecs().render_layers().custom_shader &&
          rt->ecs().render_layers().particles,
        "runtime poll_supervisory applies RenderLayerMask onto ECS");

    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"reset_fx_scene\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "runtime reset_fx_scene succeeds after set_render_layers");
    (void)rt->poll_supervisory();
    check(rt->ecs().render_layers().all_enabled(),
        "runtime reset_fx_scene restores all RenderLayerMask flags to true");

    check(rt->profiler_snapshot().sample_count > 0u ||
          rt->ecs().budget_metrics().total_events_dispatched > 0u,
        "runtime records profiler sample or event dispatch before reset_profiler_metrics");
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
              .find("\"reset\":true") != std::string::npos,
        "runtime accepts reset_profiler_metrics RPC");
    (void)rt->poll_supervisory();
    const SupervisoryTelemetrySnapshot after_reset = rt->current_telemetry_snapshot();
    check(after_reset.profiler.sample_count == 0u &&
          after_reset.profiler.min_frame_us == 0u &&
          after_reset.profiler.max_frame_us == 0u &&
          after_reset.arena_telemetry.peak_lights == 0u &&
          after_reset.arena_telemetry.total_events_dispatched == 0u,
        "runtime reset_profiler_metrics clears rolling profiler window and ECS peak counters");

    const std::string base_dig = after_reset.arena_telemetry.fx_scene_digest.data();
    check(base_dig.size() == 16u, "runtime telemetry exposes 16-hex fx_scene_digest");
    const std::string scene_rpc =
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"weather\\\":{\\\"kind\\\":\\\"night_championship\\\",\\\"intensity\\\":0.9},"
        "\\\"render_layers\\\":\\\"lights_only\\\",\\\"camera_director\\\":{\\\"active\\\":true,\\\"zoom\\\":1.15,\\\"pan_x\\\":4.0,\\\"pan_y\\\":-2.0},"
        "\\\"custom_shader\\\":{\\\"active\\\":true,\\\"source\\\":\\\"#version 330 core\\\\nin vec2 vTexCoord; out vec4 FragColor;\\\\nuniform sampler2D uTexture;\\\\nvoid main() { FragColor = texture(uTexture, vTexCoord); }\\\"}}\"}}";
    check(rt->supervisory_bridge()->process_json_rpc_line(scene_rpc).find("\"accepted\":true") != std::string::npos,
        "runtime import_fx_scene_json accepts combined weather/layers/camera/shader payload");
    (void)rt->poll_supervisory();
    const SupervisoryTelemetrySnapshot after_scene = rt->current_telemetry_snapshot();
    check(after_scene.custom_shader.active &&
          !after_scene.render_layers.weather &&
          rt->ecs().has_camera_override() &&
          std::string_view(after_scene.arena_telemetry.fx_scene_digest.data()) != base_dig,
        "runtime poll_supervisory updates custom shader, render_layers, camera, and fx_scene_digest atomically");
    rt->shutdown();
}

void test_runtime_50_cycle_original_rebirth_determinism_and_lockout() {
    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = true;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);
    check(rt->initialize(cfg), "runtime initializes for 50-cycle Original<->Rebirth mode switch proof");

    const std::string baseline_digest =
        rt->current_telemetry_snapshot().arena_telemetry.fx_scene_digest.data();
    SupervisoryTelemetrySnapshot cycle1_rebirth{};
    SupervisoryTelemetrySnapshot cycle50_rebirth{};

    auto st = std::make_unique<MatchRuntimeState>();
    auto step = std::make_unique<MatchStepResult>();
    st->session.current.field.ball_x = 160u;
    st->session.current.field.ball_y = 112u;
    st->session.current.field.ball_owner = 9u;
    st->session.current.clock.remaining = 120u;
    st->session.score = MatchScoreContext{2u, 0u, 0u};
    st->session.phase = FieldSessionPhase::field;
    st->last_sequence = 0u;
    // Prime SimPresentationEventBus prev_ snapshot so every cycle #1..#50 runs identical transitions.
    rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, true);

    const std::string cycle_scene_rpc =
        "{\"jsonrpc\":\"2.0\",\"id\":401,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"rules\\\":[],\\\"weather\\\":{\\\"kind\\\":\\\"night_championship\\\",\\\"intensity\\\":0.85},"
        "\\\"render_layers\\\":\\\"lights_only\\\",\\\"camera_director\\\":{\\\"active\\\":true,\\\"zoom\\\":1.16,\\\"pan_x\\\":6.0,\\\"pan_y\\\":-3.0},"
        "\\\"lights\\\":[{\\\"kind\\\":\\\"spot\\\",\\\"entity_id\\\":1042,\\\"x\\\":160.0,\\\"y\\\":112.0,\\\"intensity\\\":1.4}],"
        "\\\"custom_shader\\\":{\\\"active\\\":true,\\\"source\\\":\\\"#version 330 core\\\\nin vec2 vTexCoord; out vec4 FragColor;\\\\nuniform sampler2D uTexture;\\\\nvoid main() { FragColor = texture(uTexture, vTexCoord); }\\\"}}\"}}";

    for (int cycle = 0; cycle < 50; ++cycle) {
        // Phase A: Rebirth active showcase FX + simulation step
        rt->set_original_rules_locked(false);
        st->last_sequence = static_cast<std::uint64_t>(cycle * 4 + 1);
        st->session.phase = FieldSessionPhase::field;
        rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
        check(rt->supervisory_bridge()->process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":400,\"method\":\"reset_profiler_metrics\",\"params\":{}}")
                  .find("\"reset\":true") != std::string::npos,
            "50-cycle Rebirth reset_profiler_metrics accepted");
        check(rt->supervisory_bridge()->process_json_rpc_line(cycle_scene_rpc).find("\"accepted\":true") != std::string::npos,
            "50-cycle Rebirth scene import accepted");
        (void)rt->poll_supervisory();
        (void)rt->trigger_audio_cutin_pulse(0.8f, SimTeamSide::home, 160.0f, 112.0f);
        st->last_sequence = static_cast<std::uint64_t>(cycle * 4 + 2);
        st->session.phase = FieldSessionPhase::goal_celebration_pending;
        rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
        const SupervisoryTelemetrySnapshot reb = rt->current_telemetry_snapshot();
        check(reb.arena_telemetry.overflow_count == 0u &&
              reb.arena_telemetry.scratch_peak_bytes <= reb.arena_telemetry.scratch_capacity_bytes &&
              std::string_view(reb.arena_telemetry.fx_scene_digest.data()) != baseline_digest,
            "Rebirth cycle maintains bounded arenas and non-baseline digest");
        if (cycle == 0) {
            cycle1_rebirth = reb;
        } else if (cycle == 49) {
            cycle50_rebirth = reb;
        }

        // Phase B: Reset FX scene + lock back to Classic Original
        check(rt->supervisory_bridge()->process_json_rpc_line(
                  "{\"jsonrpc\":\"2.0\",\"id\":402,\"method\":\"reset_fx_scene\",\"params\":{}}")
                  .find("\"reset\":true") != std::string::npos,
            "50-cycle reset_fx_scene succeeds");
        (void)rt->poll_supervisory();
        rt->set_original_rules_locked(true);
        check(rt->supervisory_bridge()->process_json_rpc_line(cycle_scene_rpc).find("-32001") != std::string::npos,
            "returning to Classic Original locks out mutations with -32001");
        st->last_sequence = static_cast<std::uint64_t>(cycle * 4 + 3);
        st->session.phase = FieldSessionPhase::field;
        rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, true);
        const SupervisoryTelemetrySnapshot orig = rt->current_telemetry_snapshot();
        check(std::string_view(orig.arena_telemetry.fx_scene_digest.data()) == baseline_digest &&
              orig.arena_telemetry.overflow_count == 0u &&
              rt->camera_zoom_bias() == 1.0f &&
              rt->tension_scalar() == 1.0f,
            "Classic Original cycle restores baseline digest, neutral camera, and zero overflow");
    }

    check(cycle1_rebirth.arena_telemetry.fx_scene_digest == cycle50_rebirth.arena_telemetry.fx_scene_digest &&
          cycle1_rebirth.ecs_point_lights == cycle50_rebirth.ecs_point_lights &&
          cycle1_rebirth.ecs_spot_lights == cycle50_rebirth.ecs_spot_lights &&
          cycle1_rebirth.arena_telemetry.match_arena_used_bytes == cycle50_rebirth.arena_telemetry.match_arena_used_bytes,
        "50-cycle Original<->Rebirth switching preserves identical fx_scene_digest and POD bounds between cycle #1 and #50");

    // Verify zone-scoped BossEventRule integration through consume_match_step + get_event_trace.
    rt->set_original_rules_locked(false);
    const std::string zone_rule_rpc =
        "{\"jsonrpc\":\"2.0\",\"id\":450,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":"
        "\"{\\\"schema_version\\\":1,\\\"pitch_zones\\\":[{\\\"id\\\":\\\"box_area\\\",\\\"min_x\\\":190,\\\"max_x\\\":250,\\\"min_y\\\":60,\\\"max_y\\\":180,\\\"archetype\\\":\\\"overdrive_aura\\\"}],"
        "\\\"rules\\\":[{\\\"id\\\":\\\"box_only_goal\\\",\\\"event_kind\\\":\\\"goal_scored\\\",\\\"archetype\\\":\\\"floodlight_surge\\\",\\\"required_zone\\\":\\\"box_area\\\"}]}\"}}";
    check(rt->supervisory_bridge()->process_json_rpc_line(zone_rule_rpc).find("\"accepted\":true") != std::string::npos,
        "runtime imports zone-scoped BossEventRule cleanly");
    (void)rt->poll_supervisory();
    st->last_sequence = 900u;
    st->session.phase = FieldSessionPhase::field;
    st->session.current.field.ball_x = 120u;
    rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
    st->last_sequence = 901u;
    st->session.phase = FieldSessionPhase::goal_celebration_pending;
    rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
    check(rt->boss_event_dispatcher().telemetry().zone_filtered_skips >= 1u &&
          rt->boss_event_dispatcher().telemetry().total_rule_fires == 0u,
        "runtime skips zone-scoped rule outside box_area");

    st->last_sequence = 902u;
    st->session.phase = FieldSessionPhase::field;
    st->session.current.field.ball_x = 220u;
    rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
    st->last_sequence = 903u;
    st->session.phase = FieldSessionPhase::goal_celebration_pending;
    rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
    const std::string trace_diag = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":451,\"method\":\"get_event_trace\",\"params\":{}}");
    check(trace_diag.find("\"total_rule_fires\":1") != std::string::npos &&
          trace_diag.find("\"last_fired_rule_id\":\"box_only_goal\"") != std::string::npos,
        "runtime triggers zone-scoped rule inside box_area and exposes rule_diagnostics in get_event_trace");
    rt->shutdown();
}

void test_runtime_tick_poll_if_due_and_20k_steady_zero_alloc() {
    ScopedTempRuntimeModDir dir("rt_tick_due");
    write_runtime_test_file(
        dir.path / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"runtime.due.mod\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"Runtime Due\",\"ar\":\"تجربة\",\"ja\":\"テスト\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"shader\":\"shader_preset.json\",\"rules\":\"rules.json\"}}");
    write_runtime_test_file(
        dir.path / "shader_preset.json",
        "{\"id\":\"crt_scanlines\",\"name\":\"due_crt_1\",\"scanline_strength\":0.25}");
    write_runtime_test_file(
        dir.path / "rules.json",
        "{\"schema_version\":1,\"preset\":\"original\"}");

    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.hot_reload_poll_interval_ms = 250u;
    cfg.auto_poll_hot_reload_on_end_frame = false;

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "runtime initializes for tick poll_if_due + 20k zero-alloc test");

    std::string err;
    check(rt->attach_mod_pack(dir.path, err, 1000u) && err.empty(),
        "runtime attaches mod pack at t=1000ms");
    check(rt->active_shader().name == "due_crt_1" && rt->hot_reload_watcher().generation() == 1u,
        "initial attached shader is due_crt_1 at generation 1");

    // Modify shader_preset.json; intra-interval tick skips cleanly, due tick enters debounce & reloads cleanly!
    write_runtime_test_file(
        dir.path / "shader_preset.json",
        "{\"id\":\"ntsc_warm\",\"name\":\"due_ntsc_2\",\"warmth\":0.22}");
    rt->tick(1100u);
    check(rt->hot_reload_watcher().generation() == 1u && rt->active_shader().name == "due_crt_1",
        "runtime.tick skips filesystem poll before 250ms watch interval");

    rt->tick(1250u); // Starts 150ms debounce window
    check(rt->hot_reload_watcher().generation() == 1u,
        "runtime.tick starts debounce on 250ms boundary");

    rt->tick(1450u); // Pending debounce completes inside tick without waiting another 250ms
    check(rt->hot_reload_watcher().generation() == 2u && rt->active_shader().name == "due_ntsc_2",
        "runtime.tick completes debounced hot-reload cleanly at generation 2");

    auto st = std::make_unique<MatchRuntimeState>();
    auto step = std::make_unique<MatchStepResult>();
    st->session.current.clock.remaining = 80u;
    st->session.score = MatchScoreContext{1u, 0u, 0u};
    st->session.current.field.ball_owner = 9u;

    for (std::uint64_t w = 1u; w <= 60u; ++w) {
        st->last_sequence = w;
        st->session.phase =
            (w % 2u == 0u) ? FieldSessionPhase::field : FieldSessionPhase::shot_flight_pending;
        rt->begin_frame();
        rt->tick(1500u + (w % 100u));
        rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    }

    st->session.phase = FieldSessionPhase::field;
    g_tracked_heap_allocs.store(0u, std::memory_order_relaxed);
    g_track_thread_heap_allocs = true;
    for (std::uint64_t f = 1u; f <= 20000u; ++f) {
        st->last_sequence = 100u + f;
        st->session.current.field.ball_x = static_cast<std::uint8_t>((f % 180u) + 40u);
        rt->begin_frame();
        rt->tick(1500u + (f % 200u));
        rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    }
    g_track_thread_heap_allocs = false;

    const std::size_t steady_allocs = g_tracked_heap_allocs.load(std::memory_order_relaxed);
    check(steady_allocs == 0u &&
          rt->hot_reload_watcher().generation() == 2u &&
          rt->hot_reload_watcher().rollback_count() == 0u &&
          rt->current_telemetry_snapshot().arena_telemetry.overflow_count == 0u,
        "20k ClassicHostFoundationRuntime::tick + consume_match_step steady frames execute with 0 heap allocations and 0 unexpected reloads");
    rt->shutdown();
}

void test_runtime_multi_pack_swap_rollback_and_boss_scene_recovery() {
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("cmj_rt_multipack_" + std::to_string(static_cast<unsigned long long>(
                                   std::chrono::steady_clock::now().time_since_epoch().count())));
    struct Cleanup {
        std::filesystem::path p;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    } cleanup{root};
    const std::filesystem::path pack_a = root / "pack_a";
    const std::filesystem::path pack_b = root / "pack_b";
    std::filesystem::create_directories(pack_a / "shaders");
    std::filesystem::create_directories(pack_b / "shaders");

    auto write_text = [](const std::filesystem::path& p, const std::string& s) {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << s;
    };
    auto populate = [&](const std::filesystem::path& dir, const char* id, const char* be_json, const char* glsl) {
        write_text(dir / "manifest.json",
            std::string("{\"schema_version\":1,\"pack_id\":\"") + id + "\",\"version\":\"1.0.0\","
            "\"title\":{\"en\":\"RT\",\"ar\":\"تجربة\",\"ja\":\"テスト\"},"
            "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
            "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
        write_text(dir / "rules.json", "{\"schema_version\":1,\"preset\":\"original\"}");
        write_text(dir / "shader_preset.json",
            "{\"id\":\"custom_external\",\"name\":\"rt_fx\",\"shader_language\":\"glsl_330\","
            "\"external_shader_path\":\"shaders/fx.glsl\",\"bloom_strength\":0.3}");
        write_text(dir / "shaders" / "fx.glsl", glsl);
        write_text(dir / "boss_events.json", be_json);
    };

    const char* valid_glsl =
        "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor;\nuniform sampler2D uTexture;\n"
        "void main(){ FragColor = texture(uTexture, vTexCoord); }\n";
    populate(pack_a, "rt.pack.a",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":25,\"enabled\":true}],"
        "\"shader_uniforms\":{\"bloom_boost\":1.25,\"vignette_strength\":0.45,\"grade_warmth\":0.35}}",
        valid_glsl);
    populate(pack_b, "rt.pack.b",
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":9.0}}",
        valid_glsl);

    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = std::uint16_t{0u};
    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "runtime initializes for multi-pack rollback check");
    std::string err;
    check(rt->attach_mod_pack(pack_a, err, 0u) && err.empty(), "runtime attaches pack_a cleanly");
    const std::uint64_t digest_a = rt->ecs().compute_fx_scene_digest();
    check(rt->boss_event_dispatcher().rule_count() == 1u &&
          std::abs(rt->shader_tuning().bloom_boost - 1.25f) < 0.001f,
        "runtime applies pack_a boss_events rules and shader_uniforms");

    // Failed reload_mod_pack to malformed pack_b keeps all live runtime state & digest invariant.
    const std::string esc_b = pack_b.generic_string();
    const std::string fail_rpc = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":701,\"method\":\"reload_mod_pack\",\"params\":{\"path\":\"" + esc_b + "\"}}");
    check(fail_rpc.find("\"rolled_back\":true") != std::string::npos,
        "runtime supervisory reload_mod_pack rolls back invalid pack_b shader_uniforms");
    rt->poll_supervisory();
    check(rt->ecs().compute_fx_scene_digest() == digest_a &&
          rt->boss_event_dispatcher().rule_count() == 1u &&
          std::abs(rt->shader_tuning().bloom_boost - 1.25f) < 0.001f &&
          rt->hot_reload_watcher().generation() == 1u,
        "failed runtime reload_mod_pack keeps fx_scene_digest, rules, tuning, and generation unchanged");

    // Restoring valid pack_b -> hot-swaps cleanly across runtime poll_supervisory().
    populate(pack_b, "rt.pack.b",
        "{\"schema_version\":1,\"rules\":[{\"event_kind\":\"special_shot_launch\",\"archetype\":\"floodlight_surge\",\"cooldown_frames\":20,\"enabled\":true},"
        "{\"event_kind\":\"goal_scored\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":25,\"enabled\":true}],"
        "\"shader_uniforms\":{\"bloom_boost\":0.75,\"vignette_strength\":0.65,\"grade_warmth\":-0.20}}",
        valid_glsl);
    const std::string ok_rpc = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":702,\"method\":\"reload_mod_pack\",\"params\":{\"path\":\"" + esc_b + "\"}}");
    check(ok_rpc.find("\"reloaded\":true") != std::string::npos,
        "runtime supervisory reload_mod_pack succeeds after restoring valid pack_b");
    rt->poll_supervisory();
    check(rt->hot_reload_watcher().generation() == 2u &&
          rt->boss_event_dispatcher().rule_count() == 2u &&
          std::abs(rt->shader_tuning().bloom_boost - 0.75f) < 0.001f &&
          std::abs(rt->shader_tuning().grade_warmth + 0.20f) < 0.001f &&
          rt->ecs().compute_fx_scene_digest() != digest_a,
        "runtime poll_supervisory commits valid pack_b rules, shader_tuning, and digest");

    rt->shutdown();
}

void test_runtime_arena_high_water_telemetry_and_profiler_reset() {
    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "runtime initializes for arena high-water telemetry check");

    rt->begin_frame();
    void* scratch_bytes = rt->frame_scratch().allocate(4096u, 64u);
    check(scratch_bytes != nullptr, "runtime frame_scratch allocates 4096 bytes");
    rt->end_frame(60.0);

    const SupervisoryTelemetrySnapshot before = rt->current_telemetry_snapshot();
    check(before.arena_telemetry.scratch_peak_bytes >= 4096u &&
          before.arena_telemetry.scratch_high_water_pct > 0.0f &&
          before.arena_telemetry.scratch_high_water_pct <= 100.0f &&
          before.arena_telemetry.match_arena_peak_bytes >= before.arena_telemetry.match_arena_used_bytes,
        "runtime telemetry records scratch_high_water_pct and match_arena_peak_bytes");

    const std::string tel_json = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":801,\"method\":\"get_telemetry\",\"params\":{}}");
    check(tel_json.find("\"scratch_high_water_pct\":") != std::string::npos &&
          tel_json.find("\"match_arena_peak_bytes\":") != std::string::npos,
        "get_telemetry JSON exposes scratch_high_water_pct and match_arena_peak_bytes");

    const std::string reset_rep = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":802,\"method\":\"reset_profiler_metrics\",\"params\":{}}");
    check(reset_rep.find("\"reset\":true") != std::string::npos,
        "reset_profiler_metrics accepted on runtime");
    (void)rt->poll_supervisory();
    const SupervisoryTelemetrySnapshot after = rt->current_telemetry_snapshot();
    check(after.arena_telemetry.scratch_peak_bytes == 0u &&
          after.arena_telemetry.scratch_high_water_pct == 0.0f &&
          after.arena_telemetry.match_arena_peak_bytes == after.arena_telemetry.match_arena_used_bytes,
        "reset_profiler_metrics clears live runtime arena scratch peak and high_water_pct cleanly");

    rt->shutdown();
}

void test_runtime_period_bucket_sticky_rearm_1h_ht_2h_et1_et2_pk() {
    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "runtime initializes for sticky period_bucket re-arm test");

    const std::string rules_json =
        "{\"schema_version\":1,\"rules\":["
        "{\"id\":\"half_shot\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"once_per_half\":true,\"cooldown_frames\":2}"
        "]}";
    std::string err;
    check(agy::parse_boss_event_rules_json(rules_json, rt->boss_event_dispatcher(), err),
        "runtime loads once_per_half rule");

    auto st = std::make_unique<MatchRuntimeState>();
    auto step = std::make_unique<MatchStepResult>();
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    st->session.special_move_context = sm;
    st->session.current.clock.remaining = 120u;
    st->session.current.field.ball_owner = 10u;

    std::uint64_t seq = 1u;
    auto pulse_shot = [&](std::optional<ClassicPeriodResolution> res_opt) {
        step->period_resolution = res_opt;
        st->last_sequence = seq++;
        st->session.phase = FieldSessionPhase::field;
        rt->begin_frame();
        rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
        step->period_resolution.reset();

        st->last_sequence = seq++;
        st->session.phase = FieldSessionPhase::shot_flight_pending;
        rt->begin_frame();
        rt->consume_match_step(*st, *step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    };

    // 1H: first shot fires (+1); second shot in same 1H must NOT reset period_bucket back to 0 and must suppress!
    pulse_shot(std::nullopt);
    pulse_shot(std::nullopt);
    check(rt->boss_event_dispatcher().telemetry().total_rule_fires == 1u &&
          rt->boss_event_dispatcher().telemetry().suppressed_cooldown_count >= 1u,
        "1H fires once_per_half once and suppresses repeat shots cleanly");

    // 2H transition followed by normal frames (period_resolution=nullopt) stays in bucket 1 without spurious second fire!
    ClassicPeriodResolution res_2h{};
    res_2h.action = ClassicPeriodActionKind::start_next_period;
    res_2h.next_period = ClassicMatchPeriod::second_half;
    pulse_shot(res_2h);
    pulse_shot(std::nullopt);
    check(rt->boss_event_dispatcher().telemetry().total_rule_fires == 2u,
        "2H sticky period_bucket fires once_per_half once and does not falsely reset on subsequent nullopt frames");

    // ET1 -> ET2 -> PK transitions cleanly re-arm and fire once each!
    ClassicPeriodResolution res_et1{};
    res_et1.action = ClassicPeriodActionKind::start_next_period;
    res_et1.next_period = ClassicMatchPeriod::extra_first_half;
    pulse_shot(res_et1);

    ClassicPeriodResolution res_et2{};
    res_et2.action = ClassicPeriodActionKind::start_next_period;
    res_et2.next_period = ClassicMatchPeriod::extra_second_half;
    pulse_shot(res_et2);

    ClassicPeriodResolution res_pk{};
    res_pk.action = ClassicPeriodActionKind::start_penalty_shootout;
    pulse_shot(res_pk);
    pulse_shot(std::nullopt);

    check(rt->boss_event_dispatcher().telemetry().total_rule_fires == 5u,
        "sticky period_bucket re-arms once_per_half exactly once per period across 1H->2H->ET1->ET2->PK");

    rt->shutdown();
}

void test_sprint13_wave_d_runtime_full_stack_lifecycle() {
    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "Wave D runtime initializes cleanly");

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    auto catalog = std::make_shared<ClassicFixtureCatalog>();
    for (std::size_t s = 0u; s < kMatchStageSliceCount; ++s) {
        catalog->team_records[s] = std::vector<std::uint8_t>{static_cast<std::uint8_t>(s + 1u)};
    }
    content->data->classic_fixtures = catalog;
    check(rt->cache_match_content(*content), "Wave D runtime populates 34-stage cache");
    auto stage_out = std::make_unique<MatchContent>();
    check(rt->resolve_cached_stage_content(16u, *content, *stage_out),
        "Wave D runtime resolves cached stage 16 cleanly");

    rt->begin_frame();
    check(rt->frame_scratch().allocate(2048u, 64u) != nullptr, "Wave D runtime allocates frame scratch");
    rt->end_frame(60.0);

    const std::string tel_rep = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}");
    const std::string sum_rep = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_ecs_entity_summary\",\"params\":{}}");
    const ClassicJsonParseResult p_tel = parse_classic_json(tel_rep);
    const ClassicJsonParseResult p_sum = parse_classic_json(sum_rep);
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    const ClassicJsonValue* r_sum = p_sum.ok ? p_sum.root.find("result") : nullptr;
    const ClassicJsonValue* tel_sc = (r_tel != nullptr) ? r_tel->find("stage_cache") : nullptr;
    const ClassicJsonValue* sum_sc = (r_sum != nullptr) ? r_sum->find("stage_cache") : nullptr;
    const ClassicJsonValue* tel_at = (r_tel != nullptr) ? r_tel->find("arena_telemetry") : nullptr;
    const ClassicJsonValue* tel_sid = (tel_sc != nullptr) ? tel_sc->find("active_stage_id") : nullptr;
    const ClassicJsonValue* sum_sid = (sum_sc != nullptr) ? sum_sc->find("active_stage_id") : nullptr;
    const ClassicJsonValue* tel_pct = (tel_at != nullptr) ? tel_at->find("scratch_high_water_pct") : nullptr;
    check(tel_sid != nullptr && tel_sid->int_value == 16 &&
          sum_sid != nullptr && sum_sid->int_value == 16 &&
          tel_pct != nullptr && tel_pct->number_value > 0.0,
        "Wave D runtime exposes synchronized stage_cache and arena high-water telemetry across RPC endpoints");

    const ClassicJsonParseResult p_diff = parse_classic_json(rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"diff_fx_scene\",\"params\":{\"scene_json\":\"{\\\"schema_version\\\":1,\\\"rules\\\":[]}\"}}"));
    const ClassicJsonValue* r_diff = p_diff.ok ? p_diff.root.find("result") : nullptr;
    const ClassicJsonValue* dm_diff = (r_diff != nullptr) ? r_diff->find("digest_match") : nullptr;
    check(dm_diff != nullptr && dm_diff->bool_value == true,
        "Wave D runtime diff_fx_scene verifies baseline match read-only");

    rt->shutdown();
}

void test_sprint14_wave_a_runtime_shader_morph_and_ambient_rig() {
    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "Wave A runtime initializes cleanly");

    const ShaderUniformTuning target{1.35f, 0.70f, 0.45f};
    check(rt->set_shader_tuning(target, 30u),
        "runtime set_shader_tuning accepts 30-frame morph in Rebirth mode");
    check(rt->trigger_weather_effect(StadiumWeatherKind::dusk_sunset, 1.0f),
        "runtime trigger_weather_effect dusk_sunset succeeds");

    auto state = std::make_unique<MatchRuntimeState>();
    state->session.phase = FieldSessionPhase::field;
    MatchStepResult step{};
    for (int f = 0; f < 15; ++f) {
        state->last_sequence = static_cast<std::uint64_t>(f + 1);
        rt->begin_frame();
        rt->consume_match_step(*state, step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    }
    const ShaderUniformMorphSummary mid = rt->shader_morph_summary();
    check(mid.active && mid.remaining_frames == 15u && mid.total_frames == 30u &&
          std::abs(mid.progress_pct - 50.0f) < 1e-3f,
        "runtime 60Hz loop tracks 50% shader morph at frame 15");

    for (int f = 0; f < 20; ++f) {
        state->last_sequence = static_cast<std::uint64_t>(f + 20);
        rt->begin_frame();
        rt->consume_match_step(*state, step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    }
    check(!rt->shader_morph_summary().active &&
          rt->shader_tuning().bloom_boost == target.bloom_boost &&
          rt->shader_tuning().vignette_strength == target.vignette_strength &&
          rt->shader_tuning().grade_warmth == target.grade_warmth &&
          rt->ambient_light_rig().id == AmbientLightRigPresetId::sunset_amber,
        "runtime settles shader uniforms bit-identically and reaches sunset_amber ambient_rig");

    const ClassicJsonParseResult p_tel = parse_classic_json(rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    const ClassicJsonValue* r_morph = (r_tel != nullptr) ? r_tel->find("shader_morph") : nullptr;
    const ClassicJsonValue* r_rig = (r_tel != nullptr) ? r_tel->find("ambient_rig") : nullptr;
    const ClassicJsonValue* r_rig_id = (r_rig != nullptr) ? r_rig->find("id") : nullptr;
    const ClassicJsonValue* r_prog = (r_morph != nullptr) ? r_morph->find("progress_pct") : nullptr;
    check(r_rig_id != nullptr && r_rig_id->string_value == "sunset_amber" &&
          r_prog != nullptr && std::abs(r_prog->number_value - 100.0) < 0.1,
        "runtime get_telemetry exposes settled shader_morph and ambient_rig");

    rt->set_original_rules_locked(true);
    check(!rt->set_shader_tuning(ShaderUniformTuning{1.0f, 0.5f, 0.0f}, 10u) &&
          !rt->shader_morph_summary().active &&
          rt->ambient_light_rig().id == AmbientLightRigPresetId::daylight,
        "runtime Original rules lock suppresses shader morph and ambient light rig");

    rt->shutdown();
}

void test_sprint14_wave_c_event_triggered_rig_and_morph_lifecycle() {
    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "Wave C runtime initializes cleanly");

    const std::string scene_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "  {\"id\":\"shot_rig\",\"event_kind\":\"special_shot_launch\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":20,\"ambient_rig\":\"floodlight_night\",\"morph_frames\":12,\"shader_uniforms\":{\"bloom_boost\":1.3,\"vignette_strength\":0.5,\"grade_warmth\":-0.2}}"
        "],"
        "\"pitch_zones\":["
        "  {\"id\":\"box_rig\",\"min_x\":190,\"max_x\":255,\"min_y\":40,\"max_y\":200,\"cooldown_frames\":0,\"archetype\":\"floodlight_surge\",\"ambient_rig\":\"sunset_amber\",\"morph_frames\":10}"
        "]"
        "}";
    std::string imp_err;
    const std::string imp_req =
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"" +
        [&]() {
            std::string s;
            for (const char c : scene_json) {
                if (c == '"') {
                    s += "\\\"";
                } else {
                    s.push_back(c);
                }
            }
            return s;
        }() + "\"}}";
    check(rt->supervisory_bridge()->process_json_rpc_line(imp_req).find("\"accepted\":true") != std::string::npos,
        "Wave C runtime import_fx_scene_json accepted");
    rt->poll_supervisory();

    auto st = std::make_unique<MatchRuntimeState>();
    st->session.phase = FieldSessionPhase::field;
    MatchStepResult step{};
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);

    // Special shot launch event triggers 12-frame floodlight_night + bloom_boost=1.3 morph!
    st->last_sequence = 10u;
    st->session.phase = FieldSessionPhase::shot_flight_pending;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    st->session.special_move_context = sm;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    st->session.special_move_context.reset();
    for (int f = 0; f < 12; ++f) {
        st->last_sequence = static_cast<std::uint64_t>(20 + f);
        st->session.phase = FieldSessionPhase::field;
        rt->begin_frame();
        rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    }
    check(rt->ambient_light_rig().id == AmbientLightRigPresetId::floodlight_night &&
          std::abs(rt->shader_tuning().bloom_boost - 1.3f) < 1e-4f &&
          rt->boss_event_dispatcher().telemetry().ambient_rig_transitions == 1u &&
          rt->boss_event_dispatcher().telemetry().shader_morph_triggers == 1u,
        "Wave C runtime shot transition settles floodlight_night rig and shader uniforms cleanly");

    // Enter box_rig zone -> triggers sunset_amber rig over 10 frames!
    st->last_sequence = 50u;
    st->session.current.field.ball_x = 210u;
    st->session.current.field.ball_y = 120u;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    for (int f = 0; f < 10; ++f) {
        st->last_sequence = static_cast<std::uint64_t>(60 + f);
        rt->begin_frame();
        rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    }
    check(rt->ambient_light_rig().id == AmbientLightRigPresetId::sunset_amber &&
          rt->boss_event_dispatcher().telemetry().ambient_rig_transitions == 2u,
        "Wave C runtime zone entry transitions onto sunset_amber rig cleanly");

    const ClassicJsonParseResult p_tel = parse_classic_json(rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    const ClassicJsonValue* rd = (r_tel != nullptr) ? r_tel->find("rule_diagnostics") : nullptr;
    const ClassicJsonValue* art = (rd != nullptr) ? rd->find("ambient_rig_transitions") : nullptr;
    const ClassicJsonValue* smt = (rd != nullptr) ? rd->find("shader_morph_triggers") : nullptr;
    check(art != nullptr && art->int_value == 2 &&
          smt != nullptr && smt->int_value == 1,
        "Wave C runtime get_telemetry exposes ambient_rig_transitions=2 and shader_morph_triggers=1");

    rt->shutdown();
}

void test_sprint14_wave_d_hd2d_camera_runtime_lifecycle() {
    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "Wave D runtime initializes cleanly");
    check(!is_hd2d_camera_active(rt->hd2d_camera()),
        "Wave D runtime starts at 2D identity");

    const std::string dry_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":18.5,\"fov_deg\":42.0,\"camera_height\":210.0,\"dof_focal_distance\":195.0,\"dof_strength\":0.35,\"dry_run\":true}}");
    check(dry_resp.find("\"dry_run\":true") != std::string::npos &&
          !is_hd2d_camera_active(rt->hd2d_camera()),
        "Wave D runtime dry_run does not mutate hd2d_camera");

    const std::string live_resp = rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"set_hd2d_camera\","
        "\"params\":{\"pitch_tilt_deg\":18.5,\"fov_deg\":42.0,\"camera_height\":210.0,\"dof_focal_distance\":195.0,\"dof_strength\":0.35}}");
    check(live_resp.find("\"accepted\":true") != std::string::npos,
        "Wave D runtime set_hd2d_camera RPC accepted");
    check(rt->poll_supervisory() == 1u &&
          is_hd2d_camera_active(rt->hd2d_camera()) &&
          rt->hd2d_camera().pitch_tilt_deg == 18.5f &&
          rt->hd2d_camera().dof_strength == 0.35f,
        "Wave D runtime poll_supervisory applies hd2d_camera to ECS");

    const ClassicJsonParseResult p_tel = parse_classic_json(rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* tel_cam =
        (p_tel.ok && p_tel.root.find("result") != nullptr)
            ? p_tel.root.find("result")->find("hd2d_camera")
            : nullptr;
    check(tel_cam != nullptr && tel_cam->find("active")->bool_value == true &&
          std::abs(tel_cam->find("pitch_tilt_deg")->number_value - 18.5) < 1e-4,
        "Wave D runtime get_telemetry surfaces hd2d_camera");

    rt->set_original_rules_locked(true);
    check(!rt->set_hd2d_camera(RenderPerspectiveCameraSpec{30.0f, 35.0f, 200.0f, 180.0f, 0.5f}) &&
          !is_hd2d_camera_active(rt->hd2d_camera()),
        "Wave D runtime Classic Original lockout blocks set_hd2d_camera and masks getter");
    const ClassicJsonParseResult p_locked = parse_classic_json(rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"set_hd2d_camera\",\"params\":{\"pitch_tilt_deg\":10.0}}"));
    check(p_locked.ok &&
          p_locked.root.find("error") != nullptr &&
          p_locked.root.find("error")->find("code")->int_value == kJsonRpcOriginalLockedOut,
        "Wave D runtime returns -32001 for set_hd2d_camera when Original locked");

    rt->set_original_rules_locked(false);
    (void)rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"reset_fx_scene\",\"params\":{}}");
    (void)rt->poll_supervisory();
    check(!is_hd2d_camera_active(rt->hd2d_camera()),
        "Wave D runtime reset_fx_scene restores 2D identity");

    rt->shutdown();
}

void test_sprint19_wave_b_runtime_auto_camera_track_match_events() {
    ClassicFoundationHostConfig cfg{};
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.supervisory_port = static_cast<std::uint16_t>(0u);

    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    check(rt->initialize(cfg), "Sprint 19 B runtime initializes cleanly");

    const std::string scene_json =
        "{"
        "\"schema_version\":1,"
        "\"rules\":["
        "{\"id\":\"kickoff_cam\",\"event_kind\":\"kickoff\",\"archetype\":\"overdrive_aura\",\"cooldown_frames\":0,\"priority\":5,\"camera_track_beat\":\"kickoff_sweep\",\"camera_track_blend_frames\":4},"
        "{\"id\":\"shot_cam\",\"event_kind\":\"special_shot\",\"archetype\":\"floodlight_surge\",\"cooldown_frames\":0,\"priority\":20,\"camera_track_beat\":\"shot_dramatic_push\",\"camera_track_blend_frames\":6},"
        "{\"id\":\"goal_cam\",\"event_kind\":\"goal_scored\",\"archetype\":\"night_championship\",\"cooldown_frames\":0,\"priority\":40,\"camera_track_beat\":\"goal_orbit_celebration\",\"camera_track_blend_frames\":8},"
        "{\"id\":\"half_cam\",\"event_kind\":\"halftime\",\"archetype\":\"dusk_sunset\",\"cooldown_frames\":0,\"priority\":15,\"camera_track_beat\":\"halftime_crane\",\"camera_track_blend_frames\":6},"
        "{\"id\":\"pk_cam\",\"event_kind\":\"pk\",\"archetype\":\"keeper_iron_wall\",\"cooldown_frames\":0,\"priority\":60,\"camera_track_beat\":\"shot_dramatic_push\",\"camera_track_blend_frames\":4}"
        "]"
        "}";
    std::string esc;
    for (const char c : scene_json) {
        if (c == '"') {
            esc += "\\\"";
        } else {
            esc.push_back(c);
        }
    }
    check(rt->supervisory_bridge()->process_json_rpc_line(
              "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"import_fx_scene_json\",\"params\":{\"json\":\"" +
              esc + "\"}}").find("\"accepted\":true") != std::string::npos,
        "Sprint 19 B runtime import_fx_scene_json loads match-event camera track rules");
    (void)rt->poll_supervisory();

    auto st = std::make_unique<MatchRuntimeState>();
    st->session.phase = FieldSessionPhase::field;
    st->session.score.emplace();
    st->session.score->left_goals = 0u;
    st->session.score->right_goals = 0u;
    MatchStepResult step{};
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);

    // 1. Kickoff ball kick launches kickoff_sweep automatically.
    st->last_sequence = 1u;
    st->session.phase = FieldSessionPhase::ball_advance_ready;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    check(rt->ecs().camera_track_player().active &&
          rt->ecs().camera_track_player().beat_id == Hd2dCameraTrackBeatId::kickoff_sweep &&
          std::string_view(rt->ecs().camera_track_player().triggered_rule_id.data()) == "kickoff_cam",
        "Sprint 19 B runtime kickoff transition triggers kickoff_sweep automatically");

    // 2. Special shot preempts kickoff_sweep with shot_dramatic_push (prio 20 >= 5).
    st->last_sequence = 2u;
    st->session.phase = FieldSessionPhase::shot_flight_pending;
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    st->session.special_move_context = sm;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    st->session.special_move_context.reset();
    check(rt->ecs().camera_track_player().beat_id == Hd2dCameraTrackBeatId::shot_dramatic_push &&
          std::string_view(rt->ecs().camera_track_player().triggered_rule_id.data()) == "shot_cam",
        "Sprint 19 B runtime special_shot triggers shot_dramatic_push automatically");

    // 3. Goal scored preempts with goal_orbit_celebration (prio 40 >= 20).
    st->last_sequence = 3u;
    st->session.phase = FieldSessionPhase::goal_celebration_pending;
    st->session.score->left_goals = 1u;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    check(rt->ecs().camera_track_player().beat_id == Hd2dCameraTrackBeatId::goal_orbit_celebration &&
          std::string_view(rt->ecs().camera_track_player().triggered_rule_id.data()) == "goal_cam" &&
          rt->boss_event_dispatcher().telemetry().camera_track_triggers == 3u,
        "Sprint 19 B runtime goal_scored triggers goal_orbit_celebration automatically");

    // Advance past goal_orbit_celebration total_frames (120) so halftime_crane (prio 15) can trigger next.
    st->session.phase = FieldSessionPhase::field;
    for (int f = 0; f < 120; ++f) {
        st->last_sequence = static_cast<std::uint64_t>(4 + f);
        rt->begin_frame();
        rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
        rt->end_frame(60.0);
    }
    check(rt->ecs().camera_track_player().finished && !rt->ecs().camera_track_player().active,
        "Sprint 19 B runtime track finishes cleanly after advancing through total_frames");

    // 4. Halftime whistle triggers halftime_crane.
    st->last_sequence = 120u;
    st->session.phase = FieldSessionPhase::period_end;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    check(rt->ecs().camera_track_player().active &&
          rt->ecs().camera_track_player().beat_id == Hd2dCameraTrackBeatId::halftime_crane &&
          std::string_view(rt->ecs().camera_track_player().triggered_rule_id.data()) == "half_cam",
        "Sprint 19 B runtime halftime whistle triggers halftime_crane automatically");

    // 5. PK shot launch triggers pk_cam (prio 60) + get_telemetry exposes live camera_track metadata!
    st->last_sequence = 121u;
    st->session.phase = FieldSessionPhase::penalty_shootout_pending;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    check(rt->ecs().camera_track_player().beat_id == Hd2dCameraTrackBeatId::shot_dramatic_push &&
          std::string_view(rt->ecs().camera_track_player().triggered_rule_id.data()) == "pk_cam" &&
          rt->boss_event_dispatcher().telemetry().camera_track_triggers == 5u,
        "Sprint 19 B runtime pk triggers pk_cam cleanly across all 5 match-event beats");

    const ClassicJsonParseResult p_tel = parse_classic_json(rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* r_tel = p_tel.ok ? p_tel.root.find("result") : nullptr;
    const ClassicJsonValue* ct = r_tel != nullptr ? r_tel->find("camera_track") : nullptr;
    const ClassicJsonValue* rd = r_tel != nullptr ? r_tel->find("rule_diagnostics") : nullptr;
    check(ct != nullptr &&
          ct->find("triggered_by_boss")->bool_value == true &&
          ct->find("triggered_rule_id")->string_value == "pk_cam" &&
          ct->find("priority")->int_value == 60 &&
          ct->find("blend_frames_total")->int_value == 4 &&
          rd != nullptr &&
          rd->find("camera_track_triggers")->int_value == 5 &&
          rd->find("last_camera_track_rule_id")->string_value == "pk_cam" &&
          rd->find("last_camera_track_priority")->int_value == 60,
        "Sprint 19 B runtime get_telemetry exposes triggered boss camera track and rule_diagnostics");

    // 6. Classic Original lockout resets/masks boss camera track and refuses -32001 RPCs.
    rt->set_original_rules_locked(true);
    st->last_sequence = 122u;
    rt->begin_frame();
    rt->consume_match_step(*st, step, nullptr, true, 1.0f / 60.0f, false);
    rt->end_frame(60.0);
    const ClassicJsonParseResult p_lock_tel = parse_classic_json(rt->supervisory_bridge()->process_json_rpc_line(
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"get_telemetry\",\"params\":{}}"));
    const ClassicJsonValue* r_lt = p_lock_tel.ok ? p_lock_tel.root.find("result") : nullptr;
    check(!rt->ecs().camera_track_player().active &&
          !is_hd2d_camera_active(rt->hd2d_camera()) &&
          r_lt != nullptr &&
          r_lt->find("camera_track")->find("triggered_by_boss")->bool_value == false &&
          r_lt->find("rule_diagnostics")->find("camera_track_triggers")->int_value == 0 &&
          r_lt->find("rule_diagnostics")->find("last_camera_track_beat")->string_value == "none",
        "Sprint 19 B Classic Original lockout resets camera track to classic_flat and zeroes telemetry");

    rt->shutdown();
}

} // namespace

int main() {
    try {
        test_cli_parsing_defaults_and_validation();
        test_crisp_sw_pixel_preservation_and_stage_cache();
        test_gl_fallback_boss_moments_and_supervisory_roundtrip();
        test_runtime_profiler_and_live_mod_reload_tcp();
        test_runtime_custom_shader_rpc_rollback_and_sim_events_stream();
        test_runtime_conditional_rule_and_render_layers_reset();
        test_runtime_50_cycle_original_rebirth_determinism_and_lockout();
        test_runtime_tick_poll_if_due_and_20k_steady_zero_alloc();
        test_runtime_multi_pack_swap_rollback_and_boss_scene_recovery();
        test_runtime_arena_high_water_telemetry_and_profiler_reset();
        test_runtime_period_bucket_sticky_rearm_1h_ht_2h_et1_et2_pk();
        test_sprint13_wave_d_runtime_full_stack_lifecycle();
        test_sprint14_wave_a_runtime_shader_morph_and_ambient_rig();
        test_sprint14_wave_c_event_triggered_rig_and_morph_lifecycle();
        test_sprint14_wave_d_hd2d_camera_runtime_lifecycle();
        test_sprint19_wave_b_runtime_auto_camera_track_match_events();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
