#include "classic_host_ct2_cinematic.hpp"

#include "captain/classic_chr_catalog.hpp"
#include "captain/classic_pc_first_run_config.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace {

using namespace captain;
namespace fs = std::filesystem;

void require(bool cond, const std::string& msg) {
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

struct ScratchDir {
    fs::path path{};
    explicit ScratchDir(const char* name) {
        std::error_code ec;
        path = fs::temp_directory_path(ec) / name;
        fs::remove_all(path, ec);
        fs::create_directories(path, ec);
        require(fs::is_directory(path, ec), "Failed to create scratch directory");
    }
    ~ScratchDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

std::uint32_t crc32_bytes(const std::uint8_t* data, std::size_t len) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            const std::uint32_t mask = static_cast<std::uint32_t>(-static_cast<int>(crc & 1u));
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

std::uint32_t adler32_bytes(const std::uint8_t* data, std::size_t len) {
    std::uint32_t s1 = 1u;
    std::uint32_t s2 = 0u;
    for (std::size_t i = 0; i < len; ++i) {
        s1 = (s1 + data[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    return (s2 << 16u) | s1;
}

void push_be32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

void push_png_chunk(std::vector<std::uint8_t>& out, const char tag[4], const std::vector<std::uint8_t>& body) {
    push_be32(out, static_cast<std::uint32_t>(body.size()));
    const std::size_t tag_pos = out.size();
    out.insert(out.end(), tag, tag + 4);
    out.insert(out.end(), body.begin(), body.end());
    const std::uint32_t crc = crc32_bytes(out.data() + tag_pos, 4u + body.size());
    push_be32(out, crc);
}

void write_uncompressed_rgba_png(
    const fs::path& out_path,
    int width,
    int height,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    std::uint8_t a) {
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(height) * (1u + static_cast<std::size_t>(width) * 4u));
    for (int y = 0; y < height; ++y) {
        raw.push_back(0u);
        for (int x = 0; x < width; ++x) {
            raw.push_back(static_cast<std::uint8_t>((r + x * 3) & 0xFFu));
            raw.push_back(static_cast<std::uint8_t>((g + y * 5) & 0xFFu));
            raw.push_back(b);
            raw.push_back(a);
        }
    }

    std::vector<std::uint8_t> zlib;
    zlib.push_back(0x78u);
    zlib.push_back(0x01u);
    const std::uint16_t len = static_cast<std::uint16_t>(raw.size());
    zlib.push_back(0x01u); // final uncompressed stored DEFLATE block
    zlib.push_back(static_cast<std::uint8_t>(len & 0xFFu));
    zlib.push_back(static_cast<std::uint8_t>((len >> 8u) & 0xFFu));
    const std::uint16_t nlen = static_cast<std::uint16_t>(~len);
    zlib.push_back(static_cast<std::uint8_t>(nlen & 0xFFu));
    zlib.push_back(static_cast<std::uint8_t>((nlen >> 8u) & 0xFFu));
    zlib.insert(zlib.end(), raw.begin(), raw.end());
    push_be32(zlib, adler32_bytes(raw.data(), raw.size()));

    std::vector<std::uint8_t> png{0x89u, 'P', 'N', 'G', '\r', '\n', 0x1Au, '\n'};
    std::vector<std::uint8_t> ihdr(13u, 0u);
    ihdr[0] = static_cast<std::uint8_t>((width >> 24) & 0xFF);
    ihdr[1] = static_cast<std::uint8_t>((width >> 16) & 0xFF);
    ihdr[2] = static_cast<std::uint8_t>((width >> 8) & 0xFF);
    ihdr[3] = static_cast<std::uint8_t>(width & 0xFF);
    ihdr[4] = static_cast<std::uint8_t>((height >> 24) & 0xFF);
    ihdr[5] = static_cast<std::uint8_t>((height >> 16) & 0xFF);
    ihdr[6] = static_cast<std::uint8_t>((height >> 8) & 0xFF);
    ihdr[7] = static_cast<std::uint8_t>(height & 0xFF);
    ihdr[8] = 8u; // bit depth
    ihdr[9] = 6u; // RGBA
    push_png_chunk(png, "IHDR", ihdr);
    push_png_chunk(png, "IDAT", zlib);
    push_png_chunk(png, "IEND", {});

    std::ofstream f(out_path, std::ios::binary | std::ios::trunc);
    require(bool(f), "Failed to write synthetic PNG");
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    require(bool(f), "Failed to flush synthetic PNG");
}

void write_synthetic_nes_rom(const fs::path& rom_path) {
    std::vector<std::uint8_t> nes(16u + 16384u + 8192u, 0u);
    nes[0] = 'N';
    nes[1] = 'E';
    nes[2] = 'S';
    nes[3] = 0x1Au;
    nes[4] = 1u; // 1x 16KB PRG
    nes[5] = 1u; // 1x 8KB CHR
    const std::size_t chr_off = 16u + 16384u;
    for (std::size_t tile = 0; tile < 512u; ++tile) {
        for (std::size_t row = 0; row < 8u; ++row) {
            nes[chr_off + tile * 16u + row] = static_cast<std::uint8_t>((tile + row) & 0xFFu);
            nes[chr_off + tile * 16u + 8u + row] = static_cast<std::uint8_t>(((tile * 3u) + row) & 0xFFu);
        }
    }
    std::ofstream f(rom_path, std::ios::binary | std::ios::trunc);
    require(bool(f), "Failed to write synthetic .nes ROM");
    f.write(reinterpret_cast<const char*>(nes.data()), static_cast<std::streamsize>(nes.size()));
    require(bool(f), "Failed to flush synthetic .nes ROM");
}

std::uint64_t hash_surface_pixels(const ClassicRgbaSurface& s) {
    std::uint64_t h = 14695981039346656037ULL;
    for (std::uint8_t b : s.pixels) {
        h ^= b;
        h *= 1099511628211ULL;
    }
    return h;
}

void test_8scene_enum_and_clean_phase_mapping() {
    static constexpr std::array<ClassicCt2SceneKind, 8> kAllScenes{{
        ClassicCt2SceneKind::dribble,
        ClassicCt2SceneKind::duel,
        ClassicCt2SceneKind::shot_charge,
        ClassicCt2SceneKind::ball_flight,
        ClassicCt2SceneKind::keeper_save,
        ClassicCt2SceneKind::goal_celebration,
        ClassicCt2SceneKind::penalty_kick,
        ClassicCt2SceneKind::story_cutscene,
    }};

    for (ClassicCt2SceneKind s : kAllScenes) {
        const auto name = to_string(s);
        require(!name.empty() && name != "none", "Scene name missing");
        ClassicCt2SceneKind parsed = ClassicCt2SceneKind::none;
        require(parse_classic_ct2_scene_kind(name, parsed) && parsed == s,
                "Scene parse roundtrip failed for " + std::string(name));
        require(classic_ct2_beat_duration_frames(s) >= 14u, "Beat duration must be >= 14 frames");
    }

    static_assert(ClassicCt2SceneKind::shot_keeper == ClassicCt2SceneKind::keeper_save,
                  "shot_keeper backward alias must equal keeper_save");

    MatchRuntimeState st{};
    st.session.phase = FieldSessionPhase::field;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, false) == ClassicCt2SceneKind::none,
            "Disabled CT2 must resolve to none");
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::dribble,
            "Open play must map to dribble");

    st.session.phase = FieldSessionPhase::route1_defender_presentation_pending;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::duel,
            "Defender duel phase must map to duel");

    st.session.phase = FieldSessionPhase::route1_shot_presentation_pending;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::shot_charge,
            "Shot windup phase must map to shot_charge");

    st.session.phase = FieldSessionPhase::shot_flight_pending;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::ball_flight,
            "Ball flight phase must map to ball_flight");

    st.session.phase = FieldSessionPhase::keeper_presentation_pending;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::keeper_save,
            "Keeper presentation must map to keeper_save");

    st.session.phase = FieldSessionPhase::goal_celebration_pending;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::goal_celebration,
            "Goal celebration must map to goal_celebration");

    st.session.phase = FieldSessionPhase::penalty_shootout_pending;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::penalty_kick,
            "Penalty shootout must map to penalty_kick");

    // Semantic boundary restart foul inside box maps to penalty_kick regardless of demo_rng or clock.
    st.session.phase = FieldSessionPhase::restart_goal_foul_choice;
    BoundaryRestartContext brc{};
    brc.caller = BoundaryRestartCaller::goal_foul;
    st.session.boundary_restart = brc;
    st.demo_rng = 0xDEADBEEFu;
    st.session.current.clock.remaining = 113u;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::penalty_kick,
            "Goal-foul boundary restart must map to penalty_kick");
    st.demo_rng = 0x12345678u;
    st.session.current.clock.remaining = 42u;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true) == ClassicCt2SceneKind::penalty_kick,
            "Scene mapping must not depend on demo_rng or clock");

    st.session.boundary_restart.reset();
    st.session.phase = FieldSessionPhase::field;
    require(resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true, true) == ClassicCt2SceneKind::story_cutscene,
            "Active story must map to story_cutscene");
}

void test_zero_rom_and_pack_rendering_and_bottom_panels() {
    static constexpr std::array<ClassicCt2SceneKind, 8> kAllScenes{{
        ClassicCt2SceneKind::dribble,
        ClassicCt2SceneKind::duel,
        ClassicCt2SceneKind::shot_charge,
        ClassicCt2SceneKind::ball_flight,
        ClassicCt2SceneKind::keeper_save,
        ClassicCt2SceneKind::goal_celebration,
        ClassicCt2SceneKind::penalty_kick,
        ClassicCt2SceneKind::story_cutscene,
    }};

    std::set<std::uint64_t> hashes;
    for (ClassicCt2SceneKind s : kAllScenes) {
        ClassicCt2StageInput in{};
        in.scene = s;
        in.anim_tick = 8u;
        in.stage0 = 2u;
        const auto surf = render_classic_ct2_cinematic_stage(in);
        require(surf.width == 320 && surf.height == 144 && !surf.empty(),
                "CT2 stage surface must be 320x144 non-empty");
        const auto h = hash_surface_pixels(surf);
        require(hashes.insert(h).second,
                "All 8 zero-ROM CT2 scenes must render distinct pixels (" + std::string(to_string(s)) + ")");

        in.right_to_left = true;
        const auto rtl_surf = render_classic_ct2_cinematic_stage(in);
        require(rtl_surf.width == 320 && rtl_surf.height == 144, "RTL surface dimensions mismatch");
    }

    // Check keeper_save / shot_keeper backward visual invariants (crossbar white & fiery comet).
    {
        ClassicCt2StageInput k_in{};
        k_in.scene = ClassicCt2SceneKind::shot_keeper;
        const auto ks = render_classic_ct2_cinematic_stage(k_in);
        bool found_crossbar = false;
        bool found_comet = false;
        for (int y = 0; y < ks.height; ++y) {
            for (int x = 0; x < ks.width; ++x) {
                const auto px = ks.get_pixel(x, y);
                if (px.r == 246u && px.g == 250u && px.b == 255u) found_crossbar = true;
                if (px.r == 255u && px.g == 214u && px.b == 72u) found_comet = true;
            }
        }
        require(found_crossbar && found_comet, "Keeper save scene lost goalpost crossbar or fiery shot comet");
    }

    // Bottom panel EN / AR(RTL) / JA coverage for all 8 scenes.
    MatchRuntimeState st{};
    st.session.score = MatchScoreContext{2u, 1u, 0u};
    for (ClassicCt2SceneKind s : kAllScenes) {
        const auto pv_en = build_classic_ct2_bottom_panel_view(st, s, ClassicLanguage::english, nullptr);
        const auto pv_ar = build_classic_ct2_bottom_panel_view(st, s, ClassicLanguage::arabic, nullptr);
        const auto pv_ja = build_classic_ct2_bottom_panel_view(st, s, ClassicLanguage::japanese, nullptr);
        require(pv_en.active && pv_ar.active && pv_ja.active, "Bottom panel must be active");
        require(!pv_en.right_to_left && pv_ar.right_to_left && !pv_ja.right_to_left, "RTL flag mismatch");
        require(pv_ar.mode_chip.find(L'\u202A') != std::wstring::npos, "Arabic F8 chip missing LTR isolate");
        require(!pv_en.commentary_line1.empty() && !pv_ar.commentary_line1.empty() && !pv_ja.commentary_line1.empty(),
                "Commentary line 1 must be non-empty in all languages");
        require(pv_en.command_labels[0] != pv_ar.command_labels[0] && pv_en.command_labels[0] != pv_ja.command_labels[0],
                "Command labels must localize across EN/AR/JA");
    }
}

void test_local_graphics_discovery_loading_and_config_roundtrip() {
    ScratchDir tmp("captain_ct2_8scenes_test");

    // 1. UserConfig defaults ct2_split_view_default == true and persists false/true + paths.
    const fs::path cfg_path = tmp.path / kClassicUserConfigFilename;
    ClassicUserConfig cfg{};
    require(cfg.ct2_split_view_default, "ct2_split_view_default must default to true");
    cfg.ct2_split_view_default = false;
    cfg.chr_rom_path = "/tmp/sample_ct2.nes";
    cfg.texture_pack_path = "/tmp/local_ct2_texture_pack";
    require(save_classic_user_config_atomic(cfg_path, cfg) == ClassicUserConfigError::ok,
            "Failed to save ClassicUserConfig");
    const auto loaded = load_classic_user_config_with_fallback(cfg_path);
    require(loaded.loaded_from_disk && !loaded.used_fallback_defaults, "Expected user config from disk");
    require(!loaded.config.ct2_split_view_default, "Expected ct2_split_view_default=false roundtrip");
    require(loaded.config.chr_rom_path == cfg.chr_rom_path, "chr_rom_path roundtrip mismatch");
    require(loaded.config.texture_pack_path == cfg.texture_pack_path, "texture_pack_path roundtrip mismatch");

    // 2. Empty directory -> clean zero-ROM discovery & empty status.
    {
        ClassicPcDiscoveryEnvironment empty_env{};
        empty_env.current_working_dir = tmp.path / "empty_cwd";
        fs::create_directories(empty_env.current_working_dir);
        ClassicUserConfig clean_cfg{};
        const auto empty_src = discover_local_classic_graphics_sources(empty_env, &clean_cfg);
        require(!empty_src.has_texture_pack() && !empty_src.has_chr_rom(),
                "Empty workspace must yield zero-ROM clean state");
        std::optional<ClassicSpritePackRenderer> spr;
        std::optional<fs::path> spath;
        ClassicLoadedGraphicsStatus gstat{};
        require(!apply_local_classic_graphics_sources(empty_src, spr, spath, 0u, 3u, &gstat),
                "Applying empty sources should return false cleanly");
        require(!spr.has_value() && !spath.has_value(), "Renderer must remain untouched on empty sources");
    }

    // 3. Synthetic local_ct2_texture_pack + synthetic .nes ROM -> auto-discovery + catalog + 8-scene render.
    const fs::path analysis_dir = tmp.path / "workspace" / ".." / "Captain-Majid-analysis";
    const fs::path pack_dir = tmp.path / "Captain-Majid-analysis" / "local_ct2_texture_pack";
    fs::create_directories(tmp.path / "workspace");
    fs::create_directories(pack_dir);
    const fs::path sheet_png = pack_dir / "hero_sheet.png";
    write_uncompressed_rgba_png(sheet_png, 24, 24, 28u, 96u, 224u, 255u);
    {
        std::ofstream mf(pack_dir / "sprite_pack.json", std::ios::binary | std::ios::trunc);
        require(bool(mf), "Failed to open synthetic sprite_pack.json");
        mf << "{\n"
           << "  \"format_version\": 1,\n"
           << "  \"pack_name\": \"synthetic_ct2_test\",\n"
           << "  \"sheets\": {\"hero\": {\"image\": \"hero_sheet.png\", \"format\": \"png\"}},\n"
           << "  \"sprites\": {\n"
           << "    \"hero_dribble_0\": {\"sheet\": \"hero\", \"x\": 0, \"y\": 0, \"w\": 24, \"h\": 24, \"anchor_x\": 12, \"anchor_y\": 22},\n"
           << "    \"hero_dribble_1\": {\"sheet\": \"hero\", \"x\": 0, \"y\": 0, \"w\": 24, \"h\": 24, \"anchor_x\": 12, \"anchor_y\": 22},\n"
           << "    \"hero_shot_0\": {\"sheet\": \"hero\", \"x\": 0, \"y\": 0, \"w\": 24, \"h\": 24, \"anchor_x\": 12, \"anchor_y\": 22},\n"
           << "    \"hero_celebrate_0\": {\"sheet\": \"hero\", \"x\": 0, \"y\": 0, \"w\": 24, \"h\": 24, \"anchor_x\": 12, \"anchor_y\": 22},\n"
           << "    \"portrait_actor_0\": {\"sheet\": \"hero\", \"x\": 0, \"y\": 0, \"w\": 24, \"h\": 24, \"anchor_x\": 12, \"anchor_y\": 12},\n"
           << "    \"ball_flight_0\": {\"sheet\": \"hero\", \"x\": 0, \"y\": 0, \"w\": 24, \"h\": 24, \"anchor_x\": 12, \"anchor_y\": 12}\n"
           << "  }\n"
           << "}\n";
    }
    const fs::path nes_rom = tmp.path / "Captain-Majid-analysis" / "Japanese-base-md5-77012436.nes";
    write_synthetic_nes_rom(nes_rom);

    ClassicPcDiscoveryEnvironment env{};
    env.current_working_dir = tmp.path / "workspace";
    ClassicUserConfig auto_cfg{};
    const auto found = discover_local_classic_graphics_sources(env, &auto_cfg);
    require(found.has_texture_pack(), "Failed to auto-discover local_ct2_texture_pack");
    require(found.has_chr_rom(), "Failed to auto-discover .nes ROM");

    std::optional<ClassicSpritePackRenderer> spr;
    std::optional<fs::path> spath;
    ClassicLoadedGraphicsStatus st_loaded{};
    require(apply_local_classic_graphics_sources(found, spr, spath, 0u, 3u, &st_loaded),
            "Failed to load discovered local graphics sources: " + st_loaded.last_diagnostic);
    require(spr.has_value() && st_loaded.texture_pack_loaded && st_loaded.chr_rom_loaded,
            "Both texture pack and CHR ROM should be marked loaded");
    require(spr->external_sprite_count() >= 6u, "Expected synthetic external sprites loaded");
    require(spr->chr_tile_count() >= 512u, "Expected synthetic iNES CHR tiles loaded");

    ClassicCt2StageInput with_pack{};
    with_pack.scene = ClassicCt2SceneKind::dribble;
    with_pack.sprite_pack = &*spr;
    with_pack.anim_tick = 4u;
    const auto pack_surf = render_classic_ct2_cinematic_stage(with_pack);
    ClassicCt2StageInput no_pack = with_pack;
    no_pack.sprite_pack = nullptr;
    const auto fallback_surf = render_classic_ct2_cinematic_stage(no_pack);
    require(hash_surface_pixels(pack_surf) != hash_surface_pixels(fallback_surf),
            "Loaded sprite pack must visually contribute to CT2 stage render");

    // Atomic error preservation on bad path override.
    ClassicLocalGraphicsSources broken{};
    broken.texture_pack_dir = tmp.path / "nonexistent_dir";
    broken.texture_pack_manifest_path = broken.texture_pack_dir / "sprite_pack.json";
    require(!apply_local_classic_graphics_sources(broken, spr, spath, 0u, 3u, &st_loaded),
            "Invalid graphics manifest must fail cleanly");
    require(spr.has_value() && spr->external_sprite_count() >= 6u,
            "Failed graphics reload must preserve prior sprite_renderer atomically");
}

void test_live_scene_snapshot_json_export() {
    ScratchDir tmp("captain_ct2_snapshot_json_test");
    MatchRuntimeState st{};
    st.session.phase = FieldSessionPhase::route1_shot_presentation_pending;
    st.session.score = MatchScoreContext{3u, 1u, 0u};
    st.session.current.clock.remaining = 95u;
    st.session.current.field.ball_owner = 10u;
    st.last_sequence = 77u;

    ClassicLiveSceneSnapshotJsonOptions opts{};
    opts.scene = resolve_classic_ct2_scene(st, ClassicCt2SceneKind::none, true, false);
    opts.stage0 = 1u;
    opts.anim_tick = 12u;
    opts.language = ClassicLanguage::arabic;
    opts.chr_rom_path = "C:/ROM/sample.nes";
    opts.texture_pack_dir = "C:/Pack/local_ct2_texture_pack";

    const fs::path json_path = tmp.path / "out" / "live_scene.json";
    std::string err;
    require(write_classic_live_scene_snapshot_json_atomic(json_path, st, opts, nullptr, &err),
            "Failed writing live scene JSON: " + err);
    require(!fs::exists(json_path.parent_path() / "live_scene.json.tmp"),
            "Atomic write left .tmp file behind");

    std::ifstream in(json_path, std::ios::binary);
    require(bool(in), "Cannot reopen exported snapshot JSON");
    const std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    require(body.find("\"schema\": \"captain.classic.live_scene_snapshot.v1\"") != std::string::npos, "Missing schema");
    require(body.find("\"scene\": \"shot_charge\"") != std::string::npos, "Missing scene name");
    require(body.find("\"stage0\": 1") != std::string::npos && body.find("\"stage1\": 2") != std::string::npos, "Missing stage0/stage1");
    require(body.find("\"teams\"") != std::string::npos && body.find("\"score\"") != std::string::npos, "Missing teams/score");
    require(body.find("\"clock\"") != std::string::npos && body.find("\"actors\"") != std::string::npos, "Missing clock/actors");
    require(body.find("\"ball\"") != std::string::npos && body.find("\"camera\"") != std::string::npos, "Missing ball/camera");
    require(body.find("\"graphics_sources\"") != std::string::npos, "Missing graphics_sources");
    require(body.find("\"right_to_left\": true") != std::string::npos, "Missing RTL flag in camera");
}

void test_visual_regression_guards() {
    ScratchDir tmp("captain_ct2_visual_guards_test");
    const fs::path pack2_dir = tmp.path / "visual_pack";
    fs::create_directories(pack2_dir);

    // 128x48 flat sky-blue portrait with an interior face block to verify border-BFS keying & clipping.
    {
        std::vector<std::uint8_t> raw;
        const int w = 128, h = 48;
        raw.reserve(static_cast<std::size_t>(h) * (1u + static_cast<std::size_t>(w) * 4u));
        for (int y = 0; y < h; ++y) {
            raw.push_back(0u);
            for (int x = 0; x < w; ++x) {
                const bool face = (x >= 44 && x < 84 && y >= 10 && y < 44);
                raw.push_back(face ? 240u : 100u);
                raw.push_back(face ? 196u : 176u);
                raw.push_back(face ? 160u : 255u);
                raw.push_back(255u);
            }
        }
        std::vector<std::uint8_t> zlib{0x78u, 0x01u, 0x01u};
        const std::uint16_t len = static_cast<std::uint16_t>(raw.size());
        const std::uint16_t nlen = static_cast<std::uint16_t>(~len);
        zlib.push_back(static_cast<std::uint8_t>(len & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>((len >> 8u) & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>(nlen & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>((nlen >> 8u) & 0xFFu));
        zlib.insert(zlib.end(), raw.begin(), raw.end());
        push_be32(zlib, adler32_bytes(raw.data(), raw.size()));
        std::vector<std::uint8_t> png{0x89u, 'P', 'N', 'G', '\r', '\n', 0x1Au, '\n'};
        std::vector<std::uint8_t> ihdr(13u, 0u);
        ihdr[3] = 128u; ihdr[7] = 48u; ihdr[8] = 8u; ihdr[9] = 6u;
        push_png_chunk(png, "IHDR", ihdr);
        push_png_chunk(png, "IDAT", zlib);
        push_png_chunk(png, "IEND", {});
        std::ofstream pf(pack2_dir / "portrait128.png", std::ios::binary | std::ios::trunc);
        require(bool(pf), "Failed writing synthetic 128x48 portrait PNG");
        pf.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    }
    write_uncompressed_rgba_png(pack2_dir / "green_rect.png", 64, 40, 12u, 147u, 0u, 255u);
    write_uncompressed_rgba_png(pack2_dir / "hero_big.png", 48, 76, 220u, 220u, 220u, 255u);
    {
        std::ofstream mf(pack2_dir / "sprite_pack.json", std::ios::binary | std::ios::trunc);
        mf << "{\n"
           << "  \"format_version\": 1,\n"
           << "  \"pack_name\": \"visual_guards\",\n"
           << "  \"sheets\": {\n"
           << "    \"p\": {\"image\": \"portrait128.png\", \"format\": \"png\"},\n"
           << "    \"g\": {\"image\": \"green_rect.png\", \"format\": \"png\"},\n"
           << "    \"h\": {\"image\": \"hero_big.png\", \"format\": \"png\"}\n"
           << "  },\n"
           << "  \"sprites\": {\n"
           << "    \"portrait_actor_0\": {\"sheet\": \"p\", \"x\": 0, \"y\": 0, \"w\": 128, \"h\": 48, \"anchor_x\": 0, \"anchor_y\": 0},\n"
           << "    \"scene_dribble_backdrop\": {\"sheet\": \"g\", \"x\": 0, \"y\": 0, \"w\": 64, \"h\": 40, \"anchor_x\": 0, \"anchor_y\": 0},\n"
           << "    \"scene_special_shot_backdrop\": {\"sheet\": \"g\", \"x\": 0, \"y\": 0, \"w\": 64, \"h\": 40, \"anchor_x\": 0, \"anchor_y\": 0},\n"
           << "    \"scene_pass_flight_backdrop\": {\"sheet\": \"g\", \"x\": 0, \"y\": 0, \"w\": 64, \"h\": 40, \"anchor_x\": 0, \"anchor_y\": 0},\n"
           << "    \"special_fx_super_shot_0\": {\"sheet\": \"g\", \"x\": 0, \"y\": 0, \"w\": 64, \"h\": 40, \"anchor_x\": 32, \"anchor_y\": 20},\n"
           << "    \"backdrop_surrounded_defenders\": {\"sheet\": \"g\", \"x\": 0, \"y\": 0, \"w\": 64, \"h\": 40, \"anchor_x\": 0, \"anchor_y\": 0},\n"
           << "    \"hero_dribble_0\": {\"sheet\": \"h\", \"x\": 0, \"y\": 0, \"w\": 48, \"h\": 76, \"anchor_x\": 24, \"anchor_y\": 63},\n"
           << "    \"hero_shot_0\": {\"sheet\": \"h\", \"x\": 0, \"y\": 0, \"w\": 48, \"h\": 76, \"anchor_x\": 24, \"anchor_y\": 63},\n"
           << "    \"player_run_0\": {\"sheet\": \"h\", \"x\": 0, \"y\": 0, \"w\": 20, \"h\": 28, \"anchor_x\": 10, \"anchor_y\": 23}\n"
           << "  }\n"
           << "}\n";
    }
    auto vpack = std::make_unique<ClassicSpritePackRenderer>();
    std::string perr;
    require(vpack->try_reload_manifest_file_atomic(pack2_dir / "sprite_pack.json", &perr),
            "Failed loading visual_guards sprite pack: " + perr);

    // Load synthetic iNES CHR tiles into vpack to verify upper-right sky corner has no stray player_run_0 sprite.
    std::vector<std::uint8_t> nes(16u + 16384u + 8192u, 0u);
    nes[0] = 'N'; nes[1] = 'E'; nes[2] = 'S'; nes[3] = 0x1Au; nes[4] = 1u; nes[5] = 1u;
    for (std::size_t i = 16u + 16384u; i < nes.size(); ++i) nes[i] = 0x55u;
    vpack->load_ines_chr_rom(nes.data(), nes.size());

    ClassicCt2StageInput drib_chr_in{};
    drib_chr_in.scene = ClassicCt2SceneKind::dribble;
    drib_chr_in.sprite_pack = vpack.get();
    drib_chr_in.chr_overlay_enabled = true;
    const auto drib_chr = render_classic_ct2_cinematic_stage(drib_chr_in);
    ClassicCt2StageInput drib_nochr_in = drib_chr_in;
    drib_nochr_in.chr_overlay_enabled = false;
    const auto drib_nochr = render_classic_ct2_cinematic_stage(drib_nochr_in);
    require(hash_surface_pixels(drib_chr) == hash_surface_pixels(drib_nochr),
            "Upper-right sky corner must not draw stray player_run_0 sprite");

    // Dribble, shot_charge, and ball_flight must ignore legacy opaque green/blue backdrop banners.
    for (const auto sc : {ClassicCt2SceneKind::dribble, ClassicCt2SceneKind::shot_charge, ClassicCt2SceneKind::ball_flight}) {
        ClassicCt2StageInput g_in{};
        g_in.scene = sc;
        g_in.sprite_pack = vpack.get();
        g_in.anim_tick = 4u;
        const auto gs = render_classic_ct2_cinematic_stage(g_in);
        for (int y = 0; y < 40; ++y) {
            for (int x = 32; x < 240; ++x) {
                const auto px = gs.get_pixel(x, y);
                require(!(px.r == 12u && px.g == 147u && px.b == 0u),
                        "Legacy opaque green backdrop leaked into sky of " + std::string(to_string(sc)));
            }
        }
    }

    // Story cutscene portrait (128x48) must strip sky-blue border & stay strictly inside gold frame [20, 156) in LTR.
    ClassicCt2StageInput st_in{};
    st_in.scene = ClassicCt2SceneKind::story_cutscene;
    st_in.sprite_pack = vpack.get();
    st_in.actor_id = 0u;
    const auto st_ltr = render_classic_ct2_cinematic_stage(st_in);
    bool saw_face = false;
    for (int y = 24; y < 120; ++y) {
        for (int x = 22; x < 154; ++x) {
            const auto px = st_ltr.get_pixel(x, y);
            require(!(px.r == 100u && px.g == 176u && px.b == 255u),
                    "Portrait sky-blue backdrop was not border-keyed out");
            if (px.r == 240u && px.g == 196u && px.b == 160u) saw_face = true;
        }
    }
    require(saw_face, "Story cutscene must render keyed interior portrait pixels");
    const auto outside = st_ltr.get_pixel(158, 80);
    require(!(outside.r == 240u && outside.g == 196u && outside.b == 160u) &&
            !(outside.r == 100u && outside.g == 176u && outside.b == 255u),
            "128px portrait overflowed past gold portrait frame");
}

} // namespace

int main() {
    try {
        test_8scene_enum_and_clean_phase_mapping();
        test_zero_rom_and_pack_rendering_and_bottom_panels();
        test_local_graphics_discovery_loading_and_config_roundtrip();
        test_visual_regression_guards();
        test_live_scene_snapshot_json_export();
        std::cout << "classic-ct2-8scenes-tests: PASS\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "classic-ct2-8scenes-tests FAIL: " << ex.what() << '\n';
        return 1;
    }
}
