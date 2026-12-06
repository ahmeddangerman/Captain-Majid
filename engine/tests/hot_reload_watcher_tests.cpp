#include "captain/hot_reload_watcher.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

void write_text_file(const std::filesystem::path& path, std::string_view content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Failed to open file for writing: " + path.u8string());
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out) {
        throw std::runtime_error("Failed to write file: " + path.u8string());
    }
}

std::vector<std::uint8_t> make_minimal_pcm16_wav(std::int16_t sample_value) {
    // 44-byte RIFF/WAVE PCM16 mono 44100Hz with 2 frames (4 bytes).
    std::vector<std::uint8_t> wav(48u, 0u);
    auto put_u32 = [&](std::size_t off, std::uint32_t v) {
        wav[off + 0u] = static_cast<std::uint8_t>(v & 0xFFu);
        wav[off + 1u] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
        wav[off + 2u] = static_cast<std::uint8_t>((v >> 16u) & 0xFFu);
        wav[off + 3u] = static_cast<std::uint8_t>((v >> 24u) & 0xFFu);
    };
    auto put_u16 = [&](std::size_t off, std::uint16_t v) {
        wav[off + 0u] = static_cast<std::uint8_t>(v & 0xFFu);
        wav[off + 1u] = static_cast<std::uint8_t>((v >> 8u) & 0xFFu);
    };
    wav[0] = 'R'; wav[1] = 'I'; wav[2] = 'F'; wav[3] = 'F';
    put_u32(4u, 40u);
    wav[8] = 'W'; wav[9] = 'A'; wav[10] = 'V'; wav[11] = 'E';
    wav[12] = 'f'; wav[13] = 'm'; wav[14] = 't'; wav[15] = ' ';
    put_u32(16u, 16u);
    put_u16(20u, 1u);
    put_u16(22u, 1u);
    put_u32(24u, 44100u);
    put_u32(28u, 88200u);
    put_u16(32u, 2u);
    put_u16(34u, 16u);
    wav[36] = 'd'; wav[37] = 'a'; wav[38] = 't'; wav[39] = 'a';
    put_u32(40u, 4u);
    put_u16(44u, static_cast<std::uint16_t>(sample_value));
    put_u16(46u, static_cast<std::uint16_t>(sample_value));
    return wav;
}

void write_binary_file(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Failed to open binary file: " + path.u8string());
    }
    if (!bytes.empty()) {
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    out.flush();
    if (!out) {
        throw std::runtime_error("Failed to write binary file: " + path.u8string());
    }
}

struct TempModDir {
    std::filesystem::path path;

    explicit TempModDir(std::string_view suffix) {
        const auto stamp = static_cast<unsigned long long>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        path = std::filesystem::temp_directory_path() /
               ("cmj_hot_reload_test_" + std::string(suffix) + "_" + std::to_string(stamp));
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path);
    }

    ~TempModDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

std::string make_valid_manifest_json(bool include_audio = true) {
    return std::string("{\n") +
        "  \"schema_version\": 1,\n"
        "  \"pack_id\": \"test.hot.reload\",\n"
        "  \"version\": \"1.0.0\",\n"
        "  \"title\": {\"en\": \"Hot Reload Test\", \"ar\": \"اختبار\", \"ja\": \"テスト\"},\n"
        "  \"author\": \"QA\",\n"
        "  \"license\": \"MIT\",\n"
        "  \"target_engine_api\": \"1.0.0\",\n"
        "  \"layers\": {\n"
        "    \"dialogue\": \"story_pack.json\",\n"
        "    \"events\": \"triggers.json\",\n"
        "    \"roster\": \"roster_override.json\",\n"
        "    \"shader\": \"shader_preset.json\",\n" +
        (include_audio ? "    \"audio\": \"audio_pack/audio_manifest.json\",\n" : "") +
        "    \"rules\": \"rules.json\"\n"
        "  }\n"
        "}\n";
}

std::string make_valid_shader_json(const char* scanline_str) {
    return std::string("{\n") +
        "  \"id\": \"crt_scanlines\",\n"
        "  \"name\": \"test_crt\",\n"
        "  \"scanline_strength\": " + scanline_str + ",\n"
        "  \"mask_strength\": 0.0,\n"
        "  \"warmth\": 0.05\n"
        "}\n";
}

std::string make_valid_story_json(const char* body_en) {
    return std::string("{\n") +
        "  \"format_version\": 1,\n"
        "  \"script_id\": \"test_story\",\n"
        "  \"entry_scene_id\": \"intro\",\n"
        "  \"scenes\": [{\n"
        "    \"scene_id\": \"intro\",\n"
        "    \"background_key\": \"pitch\",\n"
        "    \"provenance\": \"custom_script\",\n"
        "    \"skippable\": true,\n"
        "    \"lines\": [{\n"
        "      \"speaker\": {\"en\": \"Tsubasa\", \"ar\": \"ماجد\", \"ja\": \"翼\"},\n"
        "      \"body\": {\"en\": \"" + body_en + "\", \"ar\": \"مرحبا\", \"ja\": \"こんにちは\"}\n"
        "    }]\n"
        "  }]\n"
        "}\n";
}

const char* kValidTriggersJson =
    "{\n"
    "  \"schema_version\": 1,\n"
    "  \"graph_id\": \"test_triggers\",\n"
    "  \"rules\": [{\n"
    "    \"rule_id\": \"kickoff_msg\",\n"
    "    \"priority\": 100,\n"
    "    \"fire_policy\": \"once_per_match\",\n"
    "    \"when\": {\"kind\": \"match_event\", \"event\": \"kickoff\"},\n"
    "    \"then\": [{\"kind\": \"play_cutscene\", \"scene_id\": \"intro\", \"pause_clock\": true}]\n"
    "  }]\n"
    "}\n";

const char* kValidRosterJson =
    "{\n"
    "  \"schema_version\": 1,\n"
    "  \"mod_id\": \"test_roster\",\n"
    "  \"version\": \"1.0.0\",\n"
    "  \"title\": {\"en\": \"Roster\", \"ar\": \"اللاعبون\", \"ja\": \"選手\"},\n"
    "  \"author\": \"QA\",\n"
    "  \"target_mode\": \"classic_override\",\n"
    "  \"players\": [{\n"
    "    \"actor_id\": 10,\n"
    "    \"display_name\": {\"en\": \"Tsubasa Ozora\", \"ar\": \"ماجد كامل\", \"ja\": \"大空翼\"},\n"
    "    \"base_guts\": 120\n"
    "  }]\n"
    "}\n";

const char* kValidBossScriptsJson =
    "{\n"
    "  \"version\": 1,\n"
    "  \"variables\": [\n"
    "    {\"name\": \"boss_ambient_intensity_bp\", \"type\": \"basis_points\", \"min\": 1000, \"max\": 20000, \"initial\": 10000, \"writable\": true},\n"
    "    {\"name\": \"boss_ambient_tint_b_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 20000, \"initial\": 10000, \"writable\": true},\n"
    "    {\"name\": \"boss_ambient_tint_g_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 20000, \"initial\": 10000, \"writable\": true},\n"
    "    {\"name\": \"boss_ambient_tint_r_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 20000, \"initial\": 10000, \"writable\": true},\n"
    "    {\"name\": \"boss_aura_active\", \"type\": \"boolean\", \"min\": 0, \"max\": 1, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_aura_intensity_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 30000, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_aura_radius_px\", \"type\": \"integer\", \"min\": 8, \"max\": 256, \"initial\": 32, \"writable\": true},\n"
    "    {\"name\": \"boss_aura_tier\", \"type\": \"integer\", \"min\": 0, \"max\": 5, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_burst_particles\", \"type\": \"integer\", \"min\": 0, \"max\": 256, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_camera_trauma_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 10000, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_camera_zoom_bias_bp\", \"type\": \"basis_points\", \"min\": -5000, \"max\": 5000, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_flash_alpha_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 10000, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_point_light_intensity_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 30000, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"boss_point_light_radius_px\", \"type\": \"integer\", \"min\": 8, \"max\": 256, \"initial\": 48, \"writable\": true},\n"
    "    {\"name\": \"boss_vignette_boost_bp\", \"type\": \"basis_points\", \"min\": 0, \"max\": 10000, \"initial\": 0, \"writable\": true},\n"
    "    {\"name\": \"sim_actor_id\", \"type\": \"integer\", \"min\": 0, \"max\": 255, \"initial\": 0, \"writable\": false},\n"
    "    {\"name\": \"sim_ball_x\", \"type\": \"integer\", \"min\": 0, \"max\": 255, \"initial\": 128, \"writable\": false},\n"
    "    {\"name\": \"sim_ball_y\", \"type\": \"integer\", \"min\": 0, \"max\": 255, \"initial\": 128, \"writable\": false},\n"
    "    {\"name\": \"sim_clock\", \"type\": \"integer\", \"min\": 0, \"max\": 9999, \"initial\": 0, \"writable\": false},\n"
    "    {\"name\": \"sim_is_boss_stage\", \"type\": \"boolean\", \"min\": 0, \"max\": 1, \"initial\": 0, \"writable\": false},\n"
    "    {\"name\": \"sim_is_duel\", \"type\": \"boolean\", \"min\": 0, \"max\": 1, \"initial\": 0, \"writable\": false},\n"
    "    {\"name\": \"sim_is_special_shot\", \"type\": \"boolean\", \"min\": 0, \"max\": 1, \"initial\": 0, \"writable\": false},\n"
    "    {\"name\": \"sim_score_diff\", \"type\": \"integer\", \"min\": -99, \"max\": 99, \"initial\": 0, \"writable\": false}\n"
    "  ],\n"
    "  \"scripts\": [{\n"
    "    \"id\": \"test_aura\",\n"
    "    \"hook\": \"on_shot_compare\",\n"
    "    \"enabled\": true,\n"
    "    \"source\": \"if (sim_is_special_shot) { boss_aura_active = true; boss_aura_tier = 2; }\"\n"
    "  }]\n"
    "}\n";

const char* kValidAudioManifestJson =
    "{\n"
    "  \"format_version\": 1,\n"
    "  \"pack_name\": \"Test Audio\",\n"
    "  \"track_overrides\": {\n"
    "    \"text_typewriter_blip\": {\"path\": \"blip.wav\"}\n"
    "  }\n"
    "}\n";

void populate_full_mod_pack(const std::filesystem::path& root) {
    write_text_file(root / "manifest.json", make_valid_manifest_json(true));
    write_text_file(root / "shader_preset.json", make_valid_shader_json("0.20"));
    write_text_file(root / "story_pack.json", make_valid_story_json("Kickoff line 1"));
    write_text_file(root / "triggers.json", kValidTriggersJson);
    write_text_file(root / "roster_override.json", kValidRosterJson);
    write_text_file(root / "rules.json", "{\"schema_version\": 1, \"preset\": \"original\"}\n");
    write_text_file(root / "scripts.json", kValidBossScriptsJson);
    write_text_file(root / "audio_pack" / "audio_manifest.json", kValidAudioManifestJson);
    write_binary_file(root / "audio_pack" / "blip.wav", make_minimal_pcm16_wav(1200));
}

void test_debounced_batch_reload_and_fnv1a_fingerprints() {
    TempModDir dir("debounce");
    populate_full_mod_pack(dir.path);

    HotReloadWatcherConfig cfg;
    cfg.debounce_ms = 100u;
    HotReloadWatcher watcher(cfg);

    std::string err;
    if (!watcher.attach(dir.path, err, 0u, false)) {
        throw std::runtime_error("initial mod pack attaches cleanly: " + err);
    }
    ++g_checks;
    check(watcher.is_attached() && watcher.generation() == 1u, "generation starts at 1");
    check(watcher.status().tracked_file_count == 9u,
        "all 9 mod files (manifest, scripts, triggers, story, shader, roster, rules, audio_manifest, blip.wav) tracked");

    const HotReloadResult clean = watcher.poll(100u, false, true);
    check(clean.ok && !clean.reloaded && !clean.debouncing && clean.deltas.empty(),
        "clean poll with no changes is a deterministic no-op");

    // Modify shader_preset.json -> enters debounce window.
    write_text_file(dir.path / "shader_preset.json", make_valid_shader_json("0.45"));
    const HotReloadResult p1 = watcher.poll(1000u, false, true);
    check(p1.ok && p1.debouncing && !p1.reloaded && p1.deltas.size() == 1u,
        "first modification enters debounce window with 1 delta");
    check(p1.deltas[0].relative_path == "shader_preset.json" &&
          p1.deltas[0].change == ModFileDeltaKind::modified &&
          p1.deltas[0].old_hash != p1.deltas[0].new_hash,
        "delta captures exact FNV-1a hash transition");

    // Still inside 100ms debounce window at t=1050.
    const HotReloadResult p2 = watcher.poll(1050u, false, true);
    check(p2.ok && p2.debouncing && !p2.reloaded, "debounce holds before quiet window elapses");

    // Edit story_pack.json at t=1060 -> resets debounce timer and batches both files.
    write_text_file(dir.path / "story_pack.json", make_valid_story_json("Updated kickoff line 2"));
    const HotReloadResult p3 = watcher.poll(1060u, false, true);
    check(p3.ok && p3.debouncing && !p3.reloaded && p3.deltas.size() == 2u,
        "second edit batches both deltas and resets quiet timer");

    // t=1120 is only 60ms after t=1060 -> still debouncing.
    const HotReloadResult p4 = watcher.poll(1120u, false, true);
    check(p4.ok && p4.debouncing && !p4.reloaded, "debounce waits full 100ms after last edit");

    // t=1160 (100ms elapsed) -> commits atomic batch reload even with original_rules_locked=true!
    const HotReloadResult p5 = watcher.poll(1160u, false, true);
    check(p5.ok && p5.reloaded && !p5.rolled_back && !p5.debouncing,
        "presentation-only batch reload commits cleanly after debounce");
    check(p5.generation == 2u && watcher.generation() == 2u, "generation increments to 2");
    check(p5.deltas.size() == 2u, "reload result reports all 2 changed files");
    check(watcher.active_snapshot()->shader_preset.has_value() &&
          std::abs(watcher.active_snapshot()->shader_preset->scanline_strength - 0.45f) < 0.001f,
        "new shader preset active in snapshot");
    check(watcher.active_snapshot()->story_script.has_value() &&
          watcher.active_snapshot()->story_script->scenes[0].lines[0].body.en == "Updated kickoff line 2",
        "new story pack active in snapshot");
}

void test_atomic_rollback_on_validation_failures() {
    TempModDir dir("rollback");
    populate_full_mod_pack(dir.path);

    HotReloadWatcherConfig cfg;
    cfg.debounce_ms = 0u;
    HotReloadWatcher watcher(cfg);

    std::string err;
    check(watcher.attach(dir.path, err, 0u, false), "mod pack attaches");
    const auto baseline_snap = watcher.active_snapshot();
    check(baseline_snap != nullptr && watcher.generation() == 1u, "baseline snapshot captured");

    // 1. Corrupt shader_preset.json with malformed JSON.
    write_text_file(dir.path / "shader_preset.json", "{ broken json");
    const HotReloadResult bad1 = watcher.poll(100u, false, false);
    check(!bad1.ok && bad1.rolled_back && !bad1.reloaded && !bad1.error.empty(),
        "malformed shader JSON triggers clean rollback");
    check(watcher.generation() == 1u && watcher.rollback_count() == 1u,
        "rollback count increments and generation stays at last-good");
    check(watcher.active_snapshot() == baseline_snap &&
          std::abs(watcher.active_snapshot()->shader_preset->scanline_strength - 0.20f) < 0.001f,
        "last-good shader preset remains intact after rollback");

    // Repeated poll on unchanged broken batch does not keep bumping rollback_count.
    const HotReloadResult bad1_repeat = watcher.poll(110u, false, false);
    check(!bad1_repeat.ok && bad1_repeat.rolled_back && watcher.rollback_count() == 1u,
        "identical broken batch does not thrash rollback counter");

    // 2. Out-of-bounds shader parameter also rolls back.
    write_text_file(dir.path / "shader_preset.json", make_valid_shader_json("99.0"));
    const HotReloadResult bad2 = watcher.poll(120u, false, false);
    check(!bad2.ok && bad2.rolled_back && watcher.rollback_count() == 2u &&
          watcher.active_snapshot() == baseline_snap,
        "out-of-range shader parameter rolls back atomically");

    // 3. Fix shader_preset.json, break scripts.json -> rolls back.
    write_text_file(dir.path / "shader_preset.json", make_valid_shader_json("0.33"));
    write_text_file(dir.path / "scripts.json", "{\"version\":1,\"variables\":[],\"scripts\":[{\"id\":\"bad\",\"hook\":\"on_goal\",\"enabled\":true,\"source\":\"unknown_var = 5;\"}]}");
    const HotReloadResult bad3 = watcher.poll(130u, false, false);
    check(!bad3.ok && bad3.rolled_back && watcher.rollback_count() == 3u &&
          watcher.active_snapshot() == baseline_snap,
        "invalid script bytecode rolls back entire batch atomically (including valid shader edit)");

    // 4. Restore valid scripts.json -> batch succeeds!
    write_text_file(dir.path / "scripts.json", kValidBossScriptsJson);
    const HotReloadResult recovered = watcher.poll(140u, false, false);
    check(recovered.ok && recovered.reloaded && !recovered.rolled_back &&
          recovered.error.empty() && watcher.generation() == 2u,
        "watcher recovers cleanly once broken file is fixed");
    check(std::abs(watcher.active_snapshot()->shader_preset->scanline_strength - 0.33f) < 0.001f,
        "recovered snapshot applies updated shader_preset");

    // 5. Reject path traversal / forbidden .nes extension in manifest.json.
    write_text_file(
        dir.path / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"test.hot.reload\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"X\",\"ar\":\"X\",\"ja\":\"X\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"../secret.nes\"}}");
    const HotReloadResult bad4 = watcher.poll(150u, false, false);
    check(!bad4.ok && bad4.rolled_back && watcher.generation() == 2u,
        "path traversal and forbidden .nes extension rejected and rolled back");
}

void test_original_rules_lockout_and_audio_asset_deltas() {
    TempModDir dir("rules_lock");
    populate_full_mod_pack(dir.path);

    HotReloadWatcherConfig cfg;
    cfg.debounce_ms = 0u;
    HotReloadWatcher watcher(cfg);

    std::string err;
    check(watcher.attach(dir.path, err, 0u, true),
        "pack with preset=original attaches even when original_rules_locked=true");

    // Updating audio WAV asset is presentation-only and allowed in Original mode.
    write_binary_file(dir.path / "audio_pack" / "blip.wav", make_minimal_pcm16_wav(2400));
    const HotReloadResult wav_res = watcher.poll(100u, false, true);
    check(wav_res.ok && wav_res.reloaded && !wav_res.affects_rules &&
          wav_res.deltas.size() == 1u && wav_res.deltas[0].kind == ModAssetKind::audio_asset,
        "audio WAV override hot-reloads cleanly in Original mode");

    // Changing rules.json to story preset affects gameplay rules -> locked out when original_rules_locked=true.
    write_text_file(dir.path / "rules.json", "{\"schema_version\": 1, \"preset\": \"story\"}\n");
    const HotReloadResult locked = watcher.poll(200u, false, true);
    check(!locked.ok && locked.locked_out && locked.affects_rules && !locked.reloaded,
        "rules-affecting mod change is locked out when original_rules_locked=true");
    check(watcher.active_snapshot()->ruleset->is_original_exact(),
        "active ruleset stays Original exact after lockout");

    // Once unlocked (Rebirth/Mod mode), rules.json hot-reload succeeds.
    const HotReloadResult unlocked = watcher.poll(300u, false, false);
    check(unlocked.ok && unlocked.reloaded && unlocked.affects_rules &&
          unlocked.generation == 3u,
        "rules-affecting mod change succeeds when original_rules_locked=false");
    check(unlocked.ok &&
          watcher.active_snapshot()->ruleset->preset == ClassicDifficultyPreset::story,
        "active ruleset switches to story after unlocked reload");
}

void test_custom_glsl_shader_sandboxing_and_hot_reload() {
    TempModDir dir("glsl_sandbox");
    populate_full_mod_pack(dir.path);

    const std::string custom_preset_json =
        "{\n"
        "  \"id\": \"custom_external\",\n"
        "  \"name\": \"mod_custom_glsl\",\n"
        "  \"shader_language\": \"glsl_330\",\n"
        "  \"external_shader_path\": \"shaders/custom.glsl\"\n"
        "}\n";
    const std::string valid_glsl =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "void main() {\n"
        "    FragColor = texture(uTexture, vTexCoord);\n"
        "}\n";
    write_text_file(dir.path / "shader_preset.json", custom_preset_json);
    write_text_file(dir.path / "shaders" / "custom.glsl", valid_glsl);

    HotReloadWatcherConfig cfg;
    cfg.debounce_ms = 0u;
    HotReloadWatcher watcher(cfg);
    std::string err;
    check(watcher.attach(dir.path, err, 0u, true),
        "mod pack with sandboxed custom .glsl shader attaches cleanly");
    check(watcher.active_snapshot()->custom_glsl_source.has_value() &&
          watcher.active_snapshot()->custom_glsl_relative_path == "shaders/custom.glsl",
        "custom .glsl source cached in validated snapshot");

    // Edit shaders/custom.glsl with forbidden #include -> rolls back cleanly!
    write_text_file(
        dir.path / "shaders" / "custom.glsl",
        "#version 330 core\n#include \"secret.glsl\"\nvoid main() { FragColor = vec4(1.0); }\n");
    const HotReloadResult bad_glsl = watcher.poll(100u, false, true);
    check(!bad_glsl.ok && bad_glsl.rolled_back && watcher.generation() == 1u,
        "unsafe #include in custom .glsl triggers atomic rollback");
    check(watcher.active_snapshot()->custom_glsl_source == std::optional<std::string>(valid_glsl),
        "last-good custom GLSL source stays intact after sandbox rejection");

    // Edit shaders/custom.glsl with valid updated GLSL -> hot-reloads cleanly!
    const std::string valid_glsl2 =
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "void main() {\n"
        "    vec4 c = texture(uTexture, vTexCoord);\n"
        "    FragColor = vec4(c.rgb * 0.95, c.a);\n"
        "}\n";
    write_text_file(dir.path / "shaders" / "custom.glsl", valid_glsl2);
    const HotReloadResult ok_glsl = watcher.poll(200u, false, true);
    check(ok_glsl.ok && ok_glsl.reloaded && !ok_glsl.affects_rules &&
          ok_glsl.generation == 2u && ok_glsl.deltas.size() == 1u &&
          ok_glsl.deltas[0].kind == ModAssetKind::glsl_shader,
        "valid updated custom .glsl hot-reloads with glsl_shader delta");
}

void test_rebirth_showcase_kit_night_stadium_bloom_attach() {
    std::filesystem::path showcase_dir;
    const std::filesystem::path candidates[] = {
        std::filesystem::path("examples") / "rebirth_showcase_kit",
        std::filesystem::path("..") / "examples" / "rebirth_showcase_kit",
        std::filesystem::path("..") / ".." / "examples" / "rebirth_showcase_kit",
        std::filesystem::path("..") / ".." / ".." / "examples" / "rebirth_showcase_kit"
    };
    std::error_code ec;
    for (const auto& cand : candidates) {
        if (std::filesystem::is_directory(cand, ec)) {
            showcase_dir = cand;
            break;
        }
    }
    check(!showcase_dir.empty(), "examples/rebirth_showcase_kit directory located");

    HotReloadWatcher watcher;
    std::string err;
    if (!watcher.attach(showcase_dir, err, 0u, false)) {
        throw std::runtime_error("rebirth_showcase_kit failed attach: " + err);
    }
    ++g_checks;
    const auto snap = watcher.active_snapshot();
    check(snap != nullptr && snap->manifest.pack_id == "example.rebirth.boss-showcase",
        "rebirth_showcase_kit manifest loaded");
    check(snap->custom_glsl_source.has_value() &&
          snap->custom_glsl_relative_path == "shaders/night_stadium_bloom.glsl",
        "rebirth_showcase_kit tracks shaders/night_stadium_bloom.glsl cleanly");

    std::string glsl_err;
    check(validate_sandboxed_glsl_330_fragment_shader(*snap->custom_glsl_source, glsl_err),
        "night_stadium_bloom.glsl passes sandboxed GLSL 330 validation");

    bool has_night = false;
    bool has_snow = false;
    bool has_sunset = false;
    for (const auto& sc : snap->script_pack.scripts) {
        if (sc.id == "showcase_night_championship") has_night = true;
        if (sc.id == "showcase_stadium_snow") has_snow = true;
        if (sc.id == "showcase_dusk_sunset") has_sunset = true;
    }
    check(has_night && has_snow && has_sunset,
        "rebirth_showcase_kit scripts.json exposes night_championship, stadium_snow, and dusk_sunset");
    check(snap->has_boss_events && snap->boss_event_rule_count == 8u &&
          std::string_view(snap->boss_event_rules[6].id.data()) == "late_clutch_overdrive" &&
          snap->boss_event_rules[6].min_clock == 0 &&
          snap->boss_event_rules[6].max_clock == 45 &&
          snap->boss_event_rules[6].min_score_diff == -10 &&
          snap->boss_event_rules[6].max_score_diff == -1 &&
          std::string_view(snap->boss_event_rules[7].id.data()) == "penalty_box_special_flare" &&
          std::string_view(snap->boss_event_rules[7].required_zone.data()) == "penalty_box_surge",
        "rebirth_showcase_kit loads all 8 showcase rules including late_clutch_overdrive and zone-scoped penalty_box_special_flare");
    check(snap->lighting_schedule.enabled && snap->lighting_schedule.count == 4u &&
          snap->lighting_schedule.keyframes[0].progress_pct == 0u &&
          snap->lighting_schedule.keyframes[3].progress_pct == 100u,
        "rebirth_showcase_kit loads 4 lighting_schedule keyframes from boss_events.json");
    check(snap->particle_emitters.count == 2u &&
          snap->particle_emitters.find_by_id("gold_spark_burst") != nullptr &&
          snap->particle_emitters.find_by_id("goal_fountain_gold") != nullptr,
        "rebirth_showcase_kit loads 2 particle_emitters profiles from boss_events.json");
    check(snap->pitch_zones.count == 2u &&
          snap->pitch_zones.find_by_id("penalty_box_surge") != nullptr &&
          snap->pitch_zones.find_by_id("center_circle_spark") != nullptr,
        "rebirth_showcase_kit loads 2 pitch_zones (penalty_box_surge, center_circle_spark)");
}

void test_boss_events_json_hot_reload_and_malformed_rollback() {
    TempModDir dir("boss_events");
    populate_full_mod_pack(dir.path);

    const std::string be1 =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"rules\": [\n"
        "    {\"event_kind\": \"special_shot_launch\", \"archetype\": \"overdrive_aura\", \"cooldown_frames\": 10}\n"
        "  ]\n"
        "}\n";
    write_text_file(dir.path / "boss_events.json", be1);

    HotReloadWatcherConfig cfg;
    cfg.debounce_ms = 0u;
    HotReloadWatcher watcher(cfg);
    std::string err;
    check(watcher.attach(dir.path, err, 0u, false), "mod pack with boss_events.json attaches cleanly");
    check(watcher.active_snapshot()->has_boss_events &&
          watcher.active_snapshot()->boss_event_rule_count == 1u,
        "initial boss_events.json loads 1 rule");

    // Edit boss_events.json cleanly -> hot-reloads with ModAssetKind::boss_events delta!
    const std::string be2 =
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"rules\": [\n"
        "    {\"event_kind\": \"special_shot_launch\", \"archetype\": \"night_championship\", \"cooldown_frames\": 12},\n"
        "    {\"event_kind\": \"goal_scored\", \"archetype\": \"floodlight_surge\", \"once_per_half\": true}\n"
        "  ]\n"
        "}\n";
    write_text_file(dir.path / "boss_events.json", be2);
    const HotReloadResult ok_be = watcher.poll(100u, false, true);
    check(ok_be.ok && ok_be.reloaded && !ok_be.affects_rules &&
          ok_be.generation == 2u && ok_be.deltas.size() == 1u &&
          ok_be.deltas[0].kind == ModAssetKind::boss_events &&
          watcher.active_snapshot()->boss_event_rule_count == 2u,
        "valid boss_events.json edit hot-reloads cleanly even when original_rules_locked=true");

    // Corrupt boss_events.json -> rolls back atomically keeping 2 last-good rules!
    write_text_file(dir.path / "boss_events.json", "{\"schema_version\":1,\"rules\":[{invalid");
    const HotReloadResult bad_be = watcher.poll(200u, false, true);
    check(!bad_be.ok && bad_be.rolled_back && watcher.generation() == 2u &&
          watcher.rollback_count() == 1u &&
          watcher.active_snapshot()->boss_event_rule_count == 2u,
        "malformed boss_events.json rolls back atomically without losing last-good rules");

    // Malformed particle_emitters bounds -> rolls back atomically as well!
    write_text_file(
        dir.path / "boss_events.json",
        "{\"schema_version\":1,\"particle_emitters\":[{\"id\":\"bad\",\"burst_count\":999}],\"rules\":[]}");
    const HotReloadResult bad_pe = watcher.poll(300u, false, true);
    check(!bad_pe.ok && bad_pe.rolled_back && watcher.generation() == 2u &&
          watcher.rollback_count() == 2u &&
          watcher.active_snapshot()->boss_event_rule_count == 2u,
        "out-of-bounds particle_emitters rolls back atomically without losing last-good pack");

    // Out-of-bounds pitch_zones -> rolls back atomically preserving generation 2!
    write_text_file(
        dir.path / "boss_events.json",
        "{\"schema_version\":1,\"rules\":[],\"pitch_zones\":[{\"id\":\"bad\",\"min_x\":220,\"max_x\":120,\"min_y\":10,\"max_y\":50,\"archetype\":\"overdrive_aura\"}]}");
    const HotReloadResult bad_pz = watcher.poll(400u, false, true);
    check(!bad_pz.ok && bad_pz.rolled_back && watcher.generation() == 2u &&
          watcher.rollback_count() == 3u &&
          watcher.active_snapshot()->boss_event_rule_count == 2u,
        "invalid pitch_zones bounds roll back atomically without losing last-good pack");
}

void test_discover_validated_mod_shaders() {
    std::filesystem::path showcase;
    const std::filesystem::path candidates[] = {
        std::filesystem::path("examples/rebirth_showcase_kit"),
        std::filesystem::path("../examples/rebirth_showcase_kit"),
        std::filesystem::path("../../examples/rebirth_showcase_kit")
    };
    std::error_code ec;
    for (const auto& cand : candidates) {
        if (std::filesystem::is_directory(cand, ec)) {
            showcase = cand;
            break;
        }
    }
    check(!showcase.empty(), "examples/rebirth_showcase_kit found for shader discovery");
    const auto showcase_shaders = discover_validated_mod_shaders(showcase);
    check(showcase_shaders.size() == 3u &&
          showcase_shaders[0].name == "night_stadium_bloom" &&
          showcase_shaders[0].path == "shaders/night_stadium_bloom.glsl" &&
          showcase_shaders[0].valid &&
          showcase_shaders[0].error.empty() &&
          showcase_shaders[1].name == "retro_scanlines_vignette" &&
          showcase_shaders[1].path == "shaders/retro_scanlines_vignette.glsl" &&
          showcase_shaders[1].valid &&
          showcase_shaders[1].error.empty() &&
          showcase_shaders[2].name == "stadium_golden_hour" &&
          showcase_shaders[2].path == "shaders/stadium_golden_hour.glsl" &&
          showcase_shaders[2].valid &&
          showcase_shaders[2].error.empty(),
        "discover_validated_mod_shaders discovers all 3 valid showcase shaders sorted lexicographically");

    std::string rel_path, glsl_src, load_err;
    check(load_validated_mod_shader_by_name(
              showcase, "stadium_golden_hour", rel_path, glsl_src, load_err) &&
          rel_path == "shaders/stadium_golden_hour.glsl" &&
          glsl_src.find("u_boss_intensity") != std::string::npos &&
          load_err.empty(),
        "load_validated_mod_shader_by_name loads stadium_golden_hour cleanly");
    for (const char* name : {"night_stadium_bloom", "retro_scanlines_vignette", "stadium_golden_hour"}) {
        check(load_validated_mod_shader_by_name(showcase, name, rel_path, glsl_src, load_err) &&
              glsl_src.find("u_bloom_boost") != std::string::npos &&
              glsl_src.find("u_vignette_strength") != std::string::npos &&
              glsl_src.find("u_grade_warmth") != std::string::npos &&
              load_err.empty(),
            "all 3 showcase shaders declare optional live tuning uniforms and pass sandbox validation");
    }
    check(load_validated_mod_shader_by_name(
              showcase, "retro_scanlines_vignette", rel_path, glsl_src, load_err) &&
          rel_path == "shaders/retro_scanlines_vignette.glsl" &&
          glsl_src.find("u_boss_intensity") != std::string::npos &&
          load_err.empty(),
        "load_validated_mod_shader_by_name loads retro_scanlines_vignette cleanly");
    check(!load_validated_mod_shader_by_name(
              showcase, "../evil", rel_path, glsl_src, load_err) &&
          rel_path == "shaders/retro_scanlines_vignette.glsl",
        "load_validated_mod_shader_by_name rejects path traversal without mutating outputs");
    check(!load_validated_mod_shader_by_name(
              showcase, "nonexistent_shader", rel_path, glsl_src, load_err),
        "load_validated_mod_shader_by_name rejects missing shader cleanly");

    TempModDir dir("shader_catalog");
    populate_full_mod_pack(dir.path);
    std::filesystem::create_directories(dir.path / "shaders");
    write_text_file(
        dir.path / "shaders" / "good_crt.glsl",
        "#version 330 core\nin vec2 vTexCoord;\nout vec4 FragColor;\nuniform sampler2D uTexture;\n"
        "void main() { FragColor = texture(uTexture, vTexCoord); }\n");
    write_text_file(
        dir.path / "shaders" / "bad_include.glsl",
        "#version 330 core\n#include \"evil.glsl\"\nvoid main() {}\n");
    const auto catalog = discover_validated_mod_shaders(dir.path);
    check(catalog.size() == 2u &&
          catalog[0].path == "shaders/bad_include.glsl" && !catalog[0].valid && !catalog[0].error.empty() &&
          catalog[1].path == "shaders/good_crt.glsl" && catalog[1].valid && catalog[1].error.empty(),
        "discover_validated_mod_shaders sorts deterministically and distinguishes valid vs sandbox-rejected .glsl files");

    // Whitespace-padded #include and version mismatch in hot-reloaded GLSL must roll back cleanly!
    write_text_file(
        dir.path / "shaders" / "good_crt.glsl",
        "#version 330 core\n#   include \"sneaky.glsl\"\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\n");
    write_text_file(
        dir.path / "shader_preset.json",
        "{\"id\":\"custom_external\",\"name\":\"good\",\"shader_language\":\"glsl_330\",\"external_shader_path\":\"shaders/good_crt.glsl\"}");
    HotReloadWatcherConfig cfg;
    cfg.debounce_ms = 0u;
    HotReloadWatcher w(cfg);
    std::string werr;
    // Revert good_crt cleanly first so attach passes, then mutate to sneaky #include -> verifies rollback!
    const std::string clean_crt =
        "#version 330 core\nin vec2 vTexCoord;\nout vec4 FragColor;\nuniform sampler2D uTexture;\n"
        "void main() { FragColor = texture(uTexture, vTexCoord); }\n";
    write_text_file(dir.path / "shaders" / "good_crt.glsl", clean_crt);
    check(w.attach(dir.path, werr, 0u, false), "HotReloadWatcher attaches clean GLSL shader pack");
    write_text_file(
        dir.path / "shaders" / "good_crt.glsl",
        "#version 330 core\n#   include \"sneaky.glsl\"\nin vec2 vTexCoord; out vec4 FragColor; void main() { FragColor = vec4(1.0); }\n");
    const HotReloadResult rb_ws = w.poll(100u, false, true);
    check(!rb_ws.ok && rb_ws.rolled_back &&
          w.active_snapshot()->custom_glsl_source == std::optional<std::string>(clean_crt),
        "HotReloadWatcher rolls back whitespace-bypassed #include leaving last-good GLSL intact");

    // Unbounded while loop in hot-reloaded GLSL must also roll back cleanly!
    write_text_file(
        dir.path / "shaders" / "good_crt.glsl",
        "#version 330 core\nin vec2 vTexCoord; out vec4 FragColor;\n"
        "void main() { while (true) {} FragColor = vec4(1.0); }\n");
    const HotReloadResult rb_loop = w.poll(200u, false, true);
    check(!rb_loop.ok && rb_loop.rolled_back &&
          w.active_snapshot()->custom_glsl_source == std::optional<std::string>(clean_crt),
        "HotReloadWatcher rolls back forbidden while loop leaving last-good GLSL intact");
}

void test_poll_if_due_interval_gating_and_debounce() {
    TempModDir dir("poll_if_due");
    populate_full_mod_pack(dir.path);

    HotReloadWatcherConfig cfg;
    cfg.debounce_ms = 100u;
    HotReloadWatcher w(cfg);

    HotReloadResult unattached{};
    check(!w.poll_if_due(1000u, 250u, false, false, &unattached) && !unattached.ok,
        "poll_if_due returns false with diagnostic error when unattached");

    std::string err;
    check(w.attach(dir.path, err, 1000u, false) && err.empty(),
        "HotReloadWatcher attaches at t=1000ms for poll_if_due test");

    HotReloadResult res{};
    check(!w.poll_if_due(1100u, 250u, false, false, &res),
        "poll_if_due skips filesystem poll before interval elapses");
    check(w.poll_if_due(1250u, 250u, false, false, &res) && res.ok && !res.reloaded,
        "poll_if_due runs filesystem poll once interval elapses");
    check(!w.poll_if_due(1400u, 250u, false, false, &res),
        "poll_if_due updates last_poll_ms_ after running poll");
    check(w.poll_if_due(1410u, 250u, true, false, &res) && res.ok && res.reloaded && w.generation() == 2u,
        "poll_if_due respects force=true inside interval and increments generation to 2");

    // Trigger a change; pending debounce must allow poll_if_due to complete debounce cleanly!
    write_text_file(dir.path / "shader_preset.json", make_valid_shader_json("0.35"));
    check(w.poll_if_due(1700u, 250u, false, false, &res) && res.ok && res.debouncing,
        "poll_if_due starts debounce window when file changes on due tick");
    check(w.poll_if_due(1750u, 250u, false, false, &res) && res.ok && res.debouncing && !res.reloaded,
        "poll_if_due stays active during debounce window even inside poll_interval_ms");
    check(w.poll_if_due(1820u, 250u, false, false, &res) && res.ok && res.reloaded && !res.debouncing &&
          w.generation() == 3u,
        "poll_if_due finishes debounced reload cleanly and advances generation");
}

void test_validate_pack_dry_run_non_mutating() {
    TempModDir good_dir("dry_good");
    populate_full_mod_pack(good_dir.path);

    HotReloadWatcher w;
    std::string err;
    check(w.attach(good_dir.path, err, 0u, false) && w.generation() == 1u,
        "attach baseline pack for dry-run check");

    TempModDir cand_dir("dry_cand");
    populate_full_mod_pack(cand_dir.path);
    write_text_file(cand_dir.path / "shader_preset.json", make_valid_shader_json("0.60"));

    const HotReloadResult ok_dry = w.validate_pack_dry_run(cand_dir.path, true);
    check(ok_dry.ok && !ok_dry.reloaded && !ok_dry.rolled_back &&
          w.generation() == 1u && w.rollback_count() == 0u &&
          std::abs(w.active_snapshot()->shader_preset->scanline_strength - 0.20f) < 0.001f,
        "validate_pack_dry_run accepts valid candidate pack without mutating active generation or snapshot");

    write_text_file(cand_dir.path / "shader_preset.json", "{ broken");
    const HotReloadResult bad_dry = w.validate_pack_dry_run(cand_dir.path, true);
    check(!bad_dry.ok && !bad_dry.error.empty() &&
          w.generation() == 1u && w.rollback_count() == 0u && w.last_error().empty(),
        "validate_pack_dry_run reports malformed candidate error without bumping rollback_count or last_error");
}

void test_multi_pack_hot_swap_and_atomic_boss_scene_rollback() {
    TempModDir pack_a("multi_a");
    TempModDir pack_b("multi_b");
    populate_full_mod_pack(pack_a.path);
    populate_full_mod_pack(pack_b.path);
    write_text_file(
        pack_a.path / "boss_events.json",
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":0.8,\"vignette_strength\":0.25,\"grade_warmth\":0.15}}");
    write_text_file(
        pack_b.path / "manifest.json",
        "{\"schema_version\":1,\"pack_id\":\"demo.pack.b\",\"version\":\"1.0.0\","
        "\"title\":{\"en\":\"Pack B\",\"ar\":\"حزمة ب\",\"ja\":\"パックB\"},"
        "\"author\":\"QA\",\"license\":\"MIT\",\"target_engine_api\":\"1.0.0\","
        "\"layers\":{\"rules\":\"rules.json\",\"shader\":\"shader_preset.json\"}}");
    write_text_file(
        pack_b.path / "boss_events.json",
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":1.5,\"vignette_strength\":0.6,\"grade_warmth\":-0.3}}");

    HotReloadWatcher watcher;
    std::string err;
    check(watcher.attach(pack_a.path, err, 0u, false) && watcher.generation() == 1u,
        "watcher attaches pack_a with bounded shader_uniforms");
    check(watcher.active_snapshot()->has_boss_events &&
          watcher.active_snapshot()->boss_scene_summary.has_shader_uniforms &&
          std::abs(watcher.active_snapshot()->boss_scene_summary.shader_uniforms.bloom_boost - 0.8f) < 0.001f,
        "watcher captures boss_scene_summary shader_uniforms from pack_a");

    // Bad candidate pack C (out-of-range shader_uniforms in boss_events.json) rolls back atomically to pack_a.
    TempModDir pack_c("multi_bad");
    populate_full_mod_pack(pack_c.path);
    write_text_file(
        pack_c.path / "boss_events.json",
        "{\"schema_version\":1,\"rules\":[],\"shader_uniforms\":{\"bloom_boost\":9.9}}");
    const HotReloadResult rb_uniform = watcher.reload_now(pack_c.path, false, false, 100u);
    check(!rb_uniform.ok && rb_uniform.rolled_back &&
          watcher.generation() == 1u && watcher.rollback_count() == 1u &&
          watcher.active_snapshot()->manifest.pack_id == "test.hot.reload" &&
          std::abs(watcher.active_snapshot()->boss_scene_summary.shader_uniforms.bloom_boost - 0.8f) < 0.001f,
        "out-of-range shader_uniforms in candidate pack_c rolls back preserving pack_a");

    // Bad custom_shader (while loop) inside boss_events.json also rolls back atomically.
    write_text_file(
        pack_c.path / "boss_events.json",
        "{\"schema_version\":1,\"rules\":[],\"custom_shader\":{\"active\":true,\"source\":\"#version 330 core\\nout vec4 FragColor; void main(){ while(true){} FragColor=vec4(1.0); }\"}}");
    const HotReloadResult rb_glsl = watcher.reload_now(pack_c.path, false, false, 200u);
    check(!rb_glsl.ok && rb_glsl.rolled_back &&
          watcher.generation() == 1u && watcher.rollback_count() == 2u &&
          watcher.active_snapshot()->manifest.pack_id == "test.hot.reload",
        "forbidden while loop in boss_events.json custom_shader rolls back cleanly");

    // Switching to valid pack_b succeeds and recovers clean status.
    const HotReloadResult sw_b = watcher.reload_now(pack_b.path, false, false, 300u);
    check(sw_b.ok && sw_b.reloaded && !sw_b.rolled_back &&
          watcher.generation() == 2u && watcher.last_error().empty() &&
          watcher.active_snapshot()->manifest.pack_id == "demo.pack.b" &&
          std::abs(watcher.active_snapshot()->boss_scene_summary.shader_uniforms.bloom_boost - 1.5f) < 0.001f,
        "valid reload_now switches root cleanly to pack_b and clears error");
}

void test_hot_reload_watcher_poll_and_reload_counters() {
    TempModDir pack_a("cnt_a");
    TempModDir pack_b("cnt_b");
    populate_full_mod_pack(pack_a.path);
    populate_full_mod_pack(pack_b.path);
    write_text_file(pack_b.path / "shader_preset.json", make_valid_shader_json("0.55"));

    HotReloadWatcher w;
    std::string err;
    check(w.attach(pack_a.path, err, 1000u, false) && err.empty(),
        "watcher attaches for poll_count and reload_count verification");
    check(w.poll_count() == 0u && w.reload_count() == 0u && w.generation() == 1u,
        "attach initializes poll_count=0, reload_count=0, generation=1");

    HotReloadResult res{};
    check(w.poll_if_due(1300u, 250u, false, false, &res) && !res.reloaded &&
          w.poll_count() == 1u && w.reload_count() == 0u,
        "due filesystem poll increments poll_count=1 without incrementing reload_count");
    check(!w.poll_if_due(1400u, 250u, false, false, &res) &&
          w.poll_count() == 1u,
        "skipped intra-interval poll keeps poll_count unchanged");

    write_text_file(pack_a.path / "shader_preset.json", make_valid_shader_json("0.42"));
    check(w.poll_if_due(1600u, 250u, false, false, &res) && res.debouncing &&
          w.poll_count() == 2u && w.reload_count() == 0u,
        "change detection increments poll_count=2 during debounce");
    check(w.poll_if_due(1800u, 250u, false, false, &res) && res.reloaded &&
          w.poll_count() == 3u && w.reload_count() == 1u && w.generation() == 2u,
        "debounced reload increments reload_count=1 and generation=2");

    const HotReloadResult sw = w.reload_now(pack_b.path, false, false, 1900u);
    check(sw.ok && sw.reloaded && w.reload_count() == 2u && w.poll_count() == 3u &&
          w.status().reload_count == 2u && w.status().poll_count == 3u,
        "reload_now pack switch increments reload_count=2 cleanly in HotReloadStatus");

    w.detach();
    check(w.poll_count() == 0u && w.reload_count() == 0u,
        "detach zeroes poll_count and reload_count");
}

} // namespace

int main() {
    try {
        test_debounced_batch_reload_and_fnv1a_fingerprints();
        test_atomic_rollback_on_validation_failures();
        test_original_rules_lockout_and_audio_asset_deltas();
        test_custom_glsl_shader_sandboxing_and_hot_reload();
        test_rebirth_showcase_kit_night_stadium_bloom_attach();
        test_boss_events_json_hot_reload_and_malformed_rollback();
        test_discover_validated_mod_shaders();
        test_poll_if_due_interval_gating_and_debounce();
        test_validate_pack_dry_run_non_mutating();
        test_multi_pack_hot_swap_and_atomic_boss_scene_rollback();
        test_hot_reload_watcher_poll_and_reload_counters();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
