#include "captain/classic_pc_first_run_config.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

int g_assertions = 0;
int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

struct ScopedTempDir {
    std::filesystem::path dir{};
    explicit ScopedTempDir(std::string_view tag) {
        std::error_code ec;
        const auto base = std::filesystem::temp_directory_path(ec);
        const auto stamp = std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count());
        dir = base / (std::string("captain_pc_fr_test_") + std::string(tag) + "_" + stamp);
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
    }
    ~ScopedTempDir() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

void write_text_file(const std::filesystem::path& p, std::string_view content) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
}

std::string read_text_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void test_defaults_and_validation() {
    using namespace captain;
    const auto def = make_default_classic_user_config();
    CHECK(def.format_version == kClassicUserConfigFormatVersion);
    CHECK(def.language == ClassicLanguage::english);
    CHECK(!def.fullscreen);
    CHECK(def.window_scale == 3);
    CHECK(def.aspect_mode == ClassicAspectMode::aspect_4_3);
    CHECK(def.master_volume == 80u);
    CHECK(def.bgm_volume == 75u);
    CHECK(def.sfx_volume == 85u);
    CHECK(!def.muted);
    CHECK(def.shader_preset == "crisp_pixel");
    CHECK(!def.weather_physics_opt_in);
    CHECK(def.save_dir.empty());
    CHECK(def.last_mod_pack.empty());
    CHECK(!def.first_run_completed);
    CHECK(!def.chr_rom_path.has_value());
    CHECK(!def.texture_pack_path.has_value());
    CHECK(def.ct2_split_view_default);
    CHECK(validate_classic_user_config(def) == ClassicUserConfigError::ok);

    ClassicUserConfig bad = def;
    bad.window_scale = 0;
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::out_of_range);
    bad.window_scale = 5;
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::out_of_range);

    bad = def;
    bad.master_volume = 101u;
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::out_of_range);

    bad = def;
    bad.shader_preset = "../evil";
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::invalid_value);

    bad = def;
    bad.save_dir = "bad\npath";
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::invalid_value);

    bad = def;
    bad.last_mod_pack = "../escape";
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::invalid_value);

    bad = def;
    bad.chr_rom_path = "";
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::invalid_value);

    bad = def;
    bad.chr_rom_path = "bad\nrom.nes";
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::invalid_value);

    bad = def;
    bad.texture_pack_path = "";
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::invalid_value);

    bad = def;
    bad.texture_pack_path = std::string(1025u, 'a');
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::invalid_value);

    // Relative ../Captain-Majid-analysis paths are allowed in chr_rom_path & texture_pack_path.
    ClassicUserConfig rel_ok = def;
    rel_ok.chr_rom_path = "../Captain-Majid-analysis/Japanese-base-md5-77012436.nes";
    rel_ok.texture_pack_path = "../Captain-Majid-analysis/local_ct2_texture_pack";
    rel_ok.ct2_split_view_default = false;
    CHECK(validate_classic_user_config(rel_ok) == ClassicUserConfigError::ok);

    bad = def;
    bad.format_version = 99u;
    CHECK(validate_classic_user_config(bad) == ClassicUserConfigError::unsupported_version);

    ClassicUserConfig clamped = def;
    clamped.window_scale = 99;
    clamped.master_volume = 250u;
    clamped.bgm_volume = 180u;
    clamped.sfx_volume = 120u;
    clamped.shader_preset = "bad/shader";
    clamp_classic_user_config(clamped);
    CHECK(clamped.window_scale == 4);
    CHECK(clamped.master_volume == 100u);
    CHECK(clamped.bgm_volume == 100u);
    CHECK(clamped.sfx_volume == 100u);
    CHECK(clamped.shader_preset == "crisp_pixel");
    CHECK(validate_classic_user_config(clamped) == ClassicUserConfigError::ok);

    // Clamp must also sanitize invalid paths & shader dot edge cases so validate == ok always holds.
    ClassicUserConfig dirty = def;
    dirty.format_version = 42u;
    dirty.language = static_cast<ClassicLanguage>(99);
    dirty.aspect_mode = static_cast<ClassicAspectMode>(77);
    dirty.window_scale = -10;
    dirty.shader_preset = ".";
    dirty.save_dir = "bad\x01dir";
    dirty.last_mod_pack = "mods/../../secret";
    dirty.chr_rom_path = "";
    dirty.texture_pack_path = "bad\x02pack";
    clamp_classic_user_config(dirty);
    CHECK(dirty.format_version == kClassicUserConfigFormatVersion);
    CHECK(dirty.language == ClassicLanguage::english);
    CHECK(dirty.aspect_mode == ClassicAspectMode::aspect_4_3);
    CHECK(dirty.window_scale == 1);
    CHECK(dirty.shader_preset == "crisp_pixel");
    CHECK(dirty.save_dir.empty());
    CHECK(dirty.last_mod_pack.empty());
    CHECK(!dirty.chr_rom_path.has_value());
    CHECK(!dirty.texture_pack_path.has_value());
    CHECK(validate_classic_user_config(dirty) == ClassicUserConfigError::ok);

    CHECK(!is_valid_classic_shader_preset_id(""));
    CHECK(!is_valid_classic_shader_preset_id("."));
    CHECK(!is_valid_classic_shader_preset_id(".hidden"));
    CHECK(!is_valid_classic_shader_preset_id("../bad"));
    CHECK(is_valid_classic_shader_preset_id("crt_scanlines"));
    CHECK(clamp_classic_window_scale(-5) == 1);
    CHECK(clamp_classic_window_scale(99) == 4);
    CHECK(clamp_classic_audio_volume(-10) == 0u);
    CHECK(clamp_classic_audio_volume(255) == 100u);
}

void test_json_crc_roundtrip_and_atomicity() {
    using namespace captain;
    ClassicUserConfig cfg = make_default_classic_user_config();
    cfg.language = ClassicLanguage::arabic;
    cfg.fullscreen = true;
    cfg.window_scale = 4;
    cfg.aspect_mode = ClassicAspectMode::aspect_16_9;
    cfg.master_volume = 70u;
    cfg.bgm_volume = 60u;
    cfg.sfx_volume = 95u;
    cfg.muted = true;
    cfg.shader_preset = "ntsc_warm";
    cfg.weather_physics_opt_in = true;
    cfg.save_dir = "C:\\Users\\Majid\\\xD8\xAD\xD9\x81\xD8\xB8\\saves";
    cfg.last_mod_pack = "asia-cup-story-pack";
    cfg.first_run_completed = true;
    cfg.chr_rom_path = "../Captain-Majid-analysis/Japanese-base-md5-77012436.nes";
    cfg.texture_pack_path = "C:\\Games\\CT2\\\xD8\xAD\xD8\xB2\xD9\x85\\local_ct2_texture_pack";
    cfg.ct2_split_view_default = false;

    const std::string json = serialize_classic_user_config_json(cfg);
    CHECK(!json.empty());
    CHECK(json.find("\"crc32\":\"") != std::string::npos);
    CHECK(json.find("\"chr_rom_path\":") != std::string::npos);
    CHECK(json.find("\"texture_pack_path\":") != std::string::npos);
    CHECK(json.find("\"ct2_split_view_default\":false") != std::string::npos);

    ClassicUserConfig parsed{};
    CHECK(parse_classic_user_config_json(json, parsed) == ClassicUserConfigError::ok);
    CHECK(parsed == cfg);

    // Null optional fields round-trip cleanly.
    ClassicUserConfig null_opt_cfg = make_default_classic_user_config();
    const std::string null_opt_json = serialize_classic_user_config_json(null_opt_cfg);
    CHECK(null_opt_json.find("\"chr_rom_path\":null") != std::string::npos);
    CHECK(null_opt_json.find("\"texture_pack_path\":null") != std::string::npos);
    CHECK(null_opt_json.find("\"ct2_split_view_default\":true") != std::string::npos);
    ClassicUserConfig null_opt_parsed{};
    null_opt_parsed.ct2_split_view_default = false;
    null_opt_parsed.chr_rom_path = "stale.nes";
    CHECK(parse_classic_user_config_json(null_opt_json, null_opt_parsed) == ClassicUserConfigError::ok);
    CHECK(null_opt_parsed == null_opt_cfg);

    // Sentinel must remain completely unchanged on all rejection cases.
    ClassicUserConfig sentinel = cfg;
    CHECK(parse_classic_user_config_json("", sentinel) == ClassicUserConfigError::empty_input);
    CHECK(sentinel == cfg);

    CHECK(parse_classic_user_config_json("   \n\t ", sentinel) == ClassicUserConfigError::empty_input);
    CHECK(sentinel == cfg);

    CHECK(parse_classic_user_config_json(json.substr(0u, json.size() / 2u), sentinel) ==
          ClassicUserConfigError::syntax_error);
    CHECK(sentinel == cfg);

    CHECK(parse_classic_user_config_json(json + " trailing", sentinel) ==
          ClassicUserConfigError::syntax_error);
    CHECK(sentinel == cfg);

    // Corrupt CRC hex digit.
    std::string bad_crc = json;
    const auto crc_idx = bad_crc.rfind("\"crc32\":\"");
    CHECK(crc_idx != std::string::npos);
    bad_crc[crc_idx + 9u] = (bad_crc[crc_idx + 9u] == 'a') ? 'b' : 'a';
    CHECK(parse_classic_user_config_json(bad_crc, sentinel) ==
          ClassicUserConfigError::crc_mismatch);
    CHECK(sentinel == cfg);

    // Modify a semantic field without updating CRC -> crc_mismatch.
    std::string tampered = json;
    const auto mut_idx = tampered.find("\"muted\":true");
    CHECK(mut_idx != std::string::npos);
    tampered.replace(mut_idx, 12u, "\"muted\":false");
    CHECK(parse_classic_user_config_json(tampered, sentinel) ==
          ClassicUserConfigError::crc_mismatch);
    CHECK(sentinel == cfg);

    // Missing CRC32 when required -> crc_missing; when optional -> ok.
    const std::string payload_only = serialize_classic_user_config_payload_json(cfg);
    CHECK(parse_classic_user_config_json(payload_only, sentinel, true) ==
          ClassicUserConfigError::crc_missing);
    CHECK(sentinel == cfg);

    ClassicUserConfig no_crc_out{};
    CHECK(parse_classic_user_config_json(payload_only, no_crc_out, false) ==
          ClassicUserConfigError::ok);
    CHECK(no_crc_out == cfg);

    // Duplicate & unknown keys.
    std::string dup = payload_only;
    dup.pop_back();
    dup += ",\"muted\":false}";
    CHECK(parse_classic_user_config_json(dup, sentinel, false) ==
          ClassicUserConfigError::duplicate_key);
    CHECK(sentinel == cfg);

    std::string unk = payload_only;
    unk.pop_back();
    unk += ",\"extra_field\":1}";
    CHECK(parse_classic_user_config_json(unk, sentinel, false) ==
          ClassicUserConfigError::unknown_key);
    CHECK(sentinel == cfg);

    // Invalid types / duplicate keys for new fields must fail atomically.
    std::string bad_split = payload_only;
    const auto split_idx = bad_split.find("\"ct2_split_view_default\":false");
    CHECK(split_idx != std::string::npos);
    bad_split.replace(split_idx, 30u, "\"ct2_split_view_default\":123");
    CHECK(parse_classic_user_config_json(bad_split, sentinel, false) ==
          ClassicUserConfigError::invalid_value);
    CHECK(sentinel == cfg);

    std::string dup_chr = payload_only;
    dup_chr.pop_back();
    dup_chr += ",\"chr_rom_path\":null}";
    CHECK(parse_classic_user_config_json(dup_chr, sentinel, false) ==
          ClassicUserConfigError::duplicate_key);
    CHECK(sentinel == cfg);
}

std::string format_crc_hex_for_test(std::uint32_t value) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(8u, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kHex[value & 0xFu];
        value >>= 4u;
    }
    return out;
}

void test_legacy_v1_backward_compat_and_recovery() {
    using namespace captain;
    ScopedTempDir tmp("legacy_v1");
    const auto cfg_path = tmp.dir / "classic_user_config.json";

    // Authentic old 15-field v1 JSON payload (no chr_rom_path, texture_pack_path, or ct2_split_view_default).
    const std::string legacy_payload =
        "{\"schema\":\"captain.classic.user_config.v1\","
        "\"format_version\":1,"
        "\"language\":\"ja\","
        "\"fullscreen\":false,"
        "\"window_scale\":2,"
        "\"aspect_mode\":\"16:9\","
        "\"master_volume\":70,"
        "\"bgm_volume\":65,"
        "\"sfx_volume\":80,"
        "\"muted\":false,"
        "\"shader_preset\":\"crt_scanlines\","
        "\"weather_physics_opt_in\":true,"
        "\"save_dir\":\"legacy/saves\","
        "\"last_mod_pack\":\"legacy_pack\","
        "\"first_run_completed\":true}";
    const std::uint32_t legacy_crc = classic_user_config_crc32(legacy_payload);
    std::string legacy_with_crc = legacy_payload;
    legacy_with_crc.pop_back();
    legacy_with_crc += ",\"crc32\":\"" + format_crc_hex_for_test(legacy_crc) + "\"}\n";

    ClassicUserConfig parsed{};
    parsed.chr_rom_path = "should_be_cleared.nes";
    parsed.texture_pack_path = "should_be_cleared_dir";
    parsed.ct2_split_view_default = false;
    CHECK(parse_classic_user_config_json(legacy_with_crc, parsed, true) == ClassicUserConfigError::ok);
    CHECK(parsed.language == ClassicLanguage::japanese);
    CHECK(parsed.window_scale == 2);
    CHECK(parsed.aspect_mode == ClassicAspectMode::aspect_16_9);
    CHECK(parsed.master_volume == 70u);
    CHECK(parsed.shader_preset == "crt_scanlines");
    CHECK(parsed.weather_physics_opt_in);
    CHECK(parsed.save_dir == "legacy/saves");
    CHECK(parsed.last_mod_pack == "legacy_pack");
    CHECK(parsed.first_run_completed);
    CHECK(!parsed.chr_rom_path.has_value());
    CHECK(!parsed.texture_pack_path.has_value());
    CHECK(parsed.ct2_split_view_default);

    // Also accepts old v1 payload without crc32 when require_crc32=false.
    ClassicUserConfig parsed_no_crc{};
    CHECK(parse_classic_user_config_json(legacy_payload, parsed_no_crc, false) == ClassicUserConfigError::ok);
    CHECK(parsed_no_crc == parsed);

    // On-disk strict & fallback loads must succeed cleanly with zero `.bak` created.
    write_text_file(cfg_path, legacy_with_crc);
    ClassicUserConfig disk_strict{};
    std::uint32_t loaded_crc = 0u;
    CHECK(load_classic_user_config_strict(cfg_path, disk_strict, &loaded_crc) == ClassicUserConfigError::ok);
    CHECK(disk_strict == parsed);
    CHECK(loaded_crc == legacy_crc);

    const auto disk_fb = load_classic_user_config_with_fallback(cfg_path);
    CHECK(disk_fb.status == ClassicUserConfigError::ok);
    CHECK(disk_fb.loaded_from_disk);
    CHECK(!disk_fb.used_fallback_defaults);
    CHECK(!disk_fb.corrupt_backup_created);
    CHECK(disk_fb.verified_crc32 == legacy_crc);
    CHECK(disk_fb.config == parsed);
    CHECK(!std::filesystem::exists(classic_user_config_backup_path(cfg_path)));

    // Tampered legacy v1 JSON must still trigger crc_mismatch + `.bak` recovery.
    std::string tampered_legacy = legacy_with_crc;
    const auto mpos = tampered_legacy.find("\"muted\":false");
    CHECK(mpos != std::string::npos);
    tampered_legacy.replace(mpos, 13u, "\"muted\":true");
    write_text_file(cfg_path, tampered_legacy);
    const auto bad_fb = load_classic_user_config_with_fallback(cfg_path);
    CHECK(bad_fb.status == ClassicUserConfigError::crc_mismatch);
    CHECK(bad_fb.used_fallback_defaults);
    CHECK(bad_fb.corrupt_backup_created);
    CHECK(read_text_file(bad_fb.backup_path) == tampered_legacy);
    CHECK(bad_fb.config == make_default_classic_user_config());
}

void test_atomic_disk_persistence_and_fallback() {
    using namespace captain;
    ScopedTempDir tmp("disk");
    const auto cfg_path = tmp.dir / "nested" / "classic_user_config.json";

    ClassicUserConfig cfg1 = make_default_classic_user_config();
    cfg1.language = ClassicLanguage::japanese;
    cfg1.window_scale = 2;
    cfg1.save_dir = (tmp.dir / "saves").u8string();
    cfg1.first_run_completed = true;

    CHECK(save_classic_user_config_atomic(cfg_path, cfg1) == ClassicUserConfigError::ok);
    CHECK(std::filesystem::is_regular_file(cfg_path));

    // Verify no temporary files remain.
    std::size_t file_count = 0u;
    for (const auto& e : std::filesystem::directory_iterator(cfg_path.parent_path())) {
        (void)e;
        ++file_count;
    }
    CHECK(file_count == 1u);

    ClassicUserConfig loaded{};
    std::uint32_t crc = 0u;
    CHECK(load_classic_user_config_strict(cfg_path, loaded, &crc) == ClassicUserConfigError::ok);
    CHECK(loaded == cfg1);
    CHECK(crc != 0u);

    // Invalid config save must fail atomically and preserve prior disk file.
    const std::string before_disk = read_text_file(cfg_path);
    ClassicUserConfig invalid = cfg1;
    invalid.window_scale = 9;
    CHECK(save_classic_user_config_atomic(cfg_path, invalid) == ClassicUserConfigError::out_of_range);
    CHECK(read_text_file(cfg_path) == before_disk);

    // Missing file fallback.
    const auto missing_res = load_classic_user_config_with_fallback(tmp.dir / "nope.json");
    CHECK(missing_res.status == ClassicUserConfigError::file_not_found);
    CHECK(!missing_res.loaded_from_disk);
    CHECK(missing_res.used_fallback_defaults);
    CHECK(missing_res.config == make_default_classic_user_config());

    // Truncated file fallback + strict sentinel atomicity + `.bak` backup preservation.
    const std::string trunc_payload = before_disk.substr(0u, 24u);
    write_text_file(cfg_path, trunc_payload);
    ClassicUserConfig strict_sentinel = cfg1;
    CHECK(load_classic_user_config_strict(cfg_path, strict_sentinel) ==
          ClassicUserConfigError::syntax_error);
    CHECK(strict_sentinel == cfg1);
    const auto trunc_res = load_classic_user_config_with_fallback(cfg_path);
    CHECK(trunc_res.status == ClassicUserConfigError::syntax_error);
    CHECK(trunc_res.used_fallback_defaults);
    CHECK(trunc_res.corrupt_backup_created);
    CHECK(trunc_res.recovered_defaults_persisted);
    CHECK(trunc_res.backup_path == classic_user_config_backup_path(cfg_path));
    CHECK(read_text_file(trunc_res.backup_path) == trunc_payload);
    CHECK(trunc_res.config == make_default_classic_user_config());
    ClassicUserConfig healed{};
    CHECK(load_classic_user_config_strict(cfg_path, healed) == ClassicUserConfigError::ok);
    CHECK(healed == make_default_classic_user_config());

    // Empty file fallback.
    write_text_file(cfg_path, "");
    const auto empty_res = load_classic_user_config_with_fallback(cfg_path);
    CHECK(empty_res.status == ClassicUserConfigError::empty_input);
    CHECK(empty_res.used_fallback_defaults);
    CHECK(empty_res.corrupt_backup_created);
    CHECK(read_text_file(empty_res.backup_path).empty());
    CHECK(empty_res.config == make_default_classic_user_config());

    // Invalid UTF-8 binary payload fallback preserves exact binary bytes in `.bak`.
    const std::string binary_garbage("{\xFF\xFE\x00" "bad}", 8u);
    write_text_file(cfg_path, binary_garbage);
    const auto bin_res = load_and_recover_classic_user_config(cfg_path, false);
    CHECK(bin_res.status == ClassicUserConfigError::syntax_error);
    CHECK(bin_res.used_fallback_defaults);
    CHECK(bin_res.corrupt_backup_created);
    CHECK(!bin_res.recovered_defaults_persisted);
    CHECK(read_text_file(bin_res.backup_path) == binary_garbage);
    CHECK(read_text_file(cfg_path) == binary_garbage);

    // Corrupted CRC on disk fallback.
    std::string bad_disk = before_disk;
    const auto pos = bad_disk.rfind("\"crc32\":\"");
    bad_disk[pos + 9u] = (bad_disk[pos + 9u] == '0') ? '1' : '0';
    write_text_file(cfg_path, bad_disk);
    const auto crc_res = load_classic_user_config_with_fallback(cfg_path);
    CHECK(crc_res.status == ClassicUserConfigError::crc_mismatch);
    CHECK(crc_res.used_fallback_defaults);
    CHECK(crc_res.corrupt_backup_created);
    CHECK(crc_res.recovered_defaults_persisted);
    CHECK(read_text_file(crc_res.backup_path) == bad_disk);
    CHECK(crc_res.config == make_default_classic_user_config());

    // Missing file must NOT create a `.bak` file.
    const auto missing_path = tmp.dir / "does_not_exist" / "classic_user_config.json";
    const auto missing_no_bak = load_classic_user_config_with_fallback(missing_path);
    CHECK(missing_no_bak.status == ClassicUserConfigError::file_not_found);
    CHECK(!missing_no_bak.corrupt_backup_created);
    CHECK(!std::filesystem::exists(classic_user_config_backup_path(missing_path)));
}

void test_display_scale_and_audio_persistence_helpers() {
    using namespace captain;
    ScopedTempDir tmp("disp_audio");
    const auto cfg_path = tmp.dir / "user" / "classic_user_config.json";

    // Display dimensions calculation across 4:3 and 16:9 scales 1..4 (and clamped extremes).
    const auto d43_3 = compute_classic_display_dimensions(ClassicAspectMode::aspect_4_3, 3, false);
    CHECK(d43_3.width == 960 && d43_3.height == 720 && d43_3.scale == 3 && !d43_3.fullscreen);
    const auto d169_3 = compute_classic_display_dimensions(ClassicAspectMode::aspect_16_9, 3, true);
    CHECK(d169_3.width == 1280 && d169_3.height == 720 && d169_3.scale == 3 && d169_3.fullscreen);
    const auto d_low = compute_classic_display_dimensions(ClassicAspectMode::aspect_4_3, -3, false);
    CHECK(d_low.width == 320 && d_low.height == 240 && d_low.scale == 1);
    const auto d_high = compute_classic_display_dimensions(ClassicAspectMode::aspect_16_9, 99, false);
    CHECK(d_high.width == 1706 && d_high.height == 960 && d_high.scale == 4);

    // Seed config with non-default language & save_dir, then update display and audio independently.
    ClassicUserConfig base = make_default_classic_user_config();
    base.language = ClassicLanguage::arabic;
    base.save_dir = "saves/ar_slot";
    base.first_run_completed = true;
    base.chr_rom_path = "roms/ct2.nes";
    base.texture_pack_path = "packs/local_ct2_texture_pack";
    base.ct2_split_view_default = false;
    CHECK(save_classic_user_config_atomic(cfg_path, base) == ClassicUserConfigError::ok);

    // Invalid shader preset must fail atomically without altering disk file.
    const std::string before_json = read_text_file(cfg_path);
    CHECK(persist_classic_display_settings_atomic(
              cfg_path, ClassicAspectMode::aspect_16_9, 2, true, "../bad") ==
          ClassicUserConfigError::invalid_value);
    CHECK(read_text_file(cfg_path) == before_json);

    // Valid display persistence preserves language/save_dir/first_run_completed.
    CHECK(persist_classic_display_settings_atomic(
              cfg_path, ClassicAspectMode::aspect_16_9, 4, true, "ntsc_warm") ==
          ClassicUserConfigError::ok);
    ClassicUserConfig after_disp{};
    CHECK(load_classic_user_config_strict(cfg_path, after_disp) == ClassicUserConfigError::ok);
    CHECK(after_disp.language == ClassicLanguage::arabic);
    CHECK(after_disp.save_dir == "saves/ar_slot");
    CHECK(after_disp.first_run_completed);
    CHECK(after_disp.aspect_mode == ClassicAspectMode::aspect_16_9);
    CHECK(after_disp.window_scale == 4);
    CHECK(after_disp.fullscreen);
    CHECK(after_disp.shader_preset == "ntsc_warm");
    CHECK(after_disp.chr_rom_path == std::optional<std::string>("roms/ct2.nes"));
    CHECK(after_disp.texture_pack_path == std::optional<std::string>("packs/local_ct2_texture_pack"));
    CHECK(!after_disp.ct2_split_view_default);

    // Step helpers & overflow safety.
    step_classic_window_scale(after_disp, std::numeric_limits<int>::min());
    CHECK(after_disp.window_scale == 1);
    step_classic_window_scale(after_disp, std::numeric_limits<int>::max());
    CHECK(after_disp.window_scale == 4);
    CHECK(!apply_classic_shader_preset(after_disp, ".."));
    CHECK(after_disp.shader_preset == "ntsc_warm");

    // Audio persistence preserves display settings while updating volumes & mute.
    CHECK(persist_classic_audio_settings_atomic(cfg_path, 50u, 80u, 40u, false) ==
          ClassicUserConfigError::ok);
    ClassicUserConfig after_audio{};
    CHECK(load_classic_user_config_strict(cfg_path, after_audio) == ClassicUserConfigError::ok);
    CHECK(after_audio.aspect_mode == ClassicAspectMode::aspect_16_9);
    CHECK(after_audio.window_scale == 4);
    CHECK(after_audio.shader_preset == "ntsc_warm");
    CHECK(after_audio.master_volume == 50u);
    CHECK(after_audio.bgm_volume == 80u);
    CHECK(after_audio.sfx_volume == 40u);
    CHECK(!after_audio.muted);
    CHECK(after_audio.chr_rom_path == std::optional<std::string>("roms/ct2.nes"));
    CHECK(after_audio.texture_pack_path == std::optional<std::string>("packs/local_ct2_texture_pack"));
    CHECK(!after_audio.ct2_split_view_default);

    const auto eff_on = compute_classic_effective_audio_levels(after_audio);
    CHECK(eff_on.effective_bgm_volume == 40u);
    CHECK(eff_on.effective_sfx_volume == 20u);

    toggle_classic_audio_mute(after_audio);
    const auto eff_muted = compute_classic_effective_audio_levels(after_audio);
    CHECK(eff_muted.muted);
    CHECK(eff_muted.effective_bgm_volume == 0u);
    CHECK(eff_muted.effective_sfx_volume == 0u);

    step_classic_audio_volume(after_audio, 200, -500, 15);
    CHECK(after_audio.master_volume == 100u);
    CHECK(after_audio.bgm_volume == 0u);
    CHECK(after_audio.sfx_volume == 55u);
}

void test_storage_modes_and_discovery_order() {
    using namespace captain;
    ScopedTempDir tmp("disc");

    const auto content_env_dir = tmp.dir / "env_content";
    const auto exe_dir = tmp.dir / "app_bin";
    const auto sibling_dir = tmp.dir / "Captain-Majid-analysis";
    const auto examples_dir = exe_dir / "examples";
    const auto appdata_dir = tmp.dir / "appdata";

    std::filesystem::create_directories(content_env_dir);
    std::filesystem::create_directories(exe_dir);
    std::filesystem::create_directories(sibling_dir);
    std::filesystem::create_directories(examples_dir / "classic_mod_kit");
    std::filesystem::create_directories(appdata_dir);

    write_text_file(content_env_dir / "from_env.cmjpack", "ENV");
    write_text_file(content_env_dir / "pass.cmjpdist", "DIST");
    write_text_file(content_env_dir / "ball.cmjball", "VEL");
    write_text_file(exe_dir / "from_exe.cmjpack", "EXE");
    write_text_file(sibling_dir / "from_sibling.cmjpack", "SIB");
    write_text_file(examples_dir / "classic_mod_kit" / "manifest.json", "{}");
    write_text_file(examples_dir / "classic_mod_kit" / "story_pack.json", "{}");

    // 1. OS config dir by default when no portable marker is present.
    ClassicPcDiscoveryEnvironment env{};
    env.executable_dir = exe_dir;
    env.current_working_dir = exe_dir;
    env.captain_content_dir_env = content_env_dir.u8string();
    env.appdata_env = appdata_dir.u8string();

    const auto os_storage = resolve_classic_config_storage_path(env);
    CHECK(os_storage.mode == ClassicConfigStorageMode::os_config_dir);
    CHECK(os_storage.config_dir == appdata_dir / "CaptainMajid");
    CHECK(os_storage.config_file == appdata_dir / "CaptainMajid" / "classic_user_config.json");

    // Portable marker switches to executable dir.
    write_text_file(exe_dir / "portable.txt", "");
    const auto port_storage = resolve_classic_config_storage_path(env);
    CHECK(port_storage.mode == ClassicConfigStorageMode::portable_dir);
    CHECK(port_storage.portable_marker_detected);
    CHECK(port_storage.config_dir == exe_dir);

    // 2. Discovery order: CAPTAIN_CONTENT_DIR -> exe -> ../Captain-Majid-analysis -> examples/
    const auto d1 = discover_classic_content_and_save_roots(env, port_storage);
    CHECK(d1.probed_sources.size() >= 4u);
    CHECK(d1.probed_sources[0] == ClassicContentSourceKind::captain_content_dir);
    CHECK(d1.probed_sources[1] == ClassicContentSourceKind::executable_dir);
    CHECK(d1.probed_sources[2] == ClassicContentSourceKind::sibling_analysis_dir);
    CHECK(d1.probed_sources[3] == ClassicContentSourceKind::examples_dir);
    CHECK(d1.primary_content_source == ClassicContentSourceKind::captain_content_dir);
    CHECK(d1.cmjpack_path && d1.cmjpack_path->filename() == "from_env.cmjpack");
    CHECK(d1.distance_table_path && d1.distance_table_path->filename() == "pass.cmjpdist");
    CHECK(d1.velocity_table_path && d1.velocity_table_path->filename() == "ball.cmjball");
    CHECK(d1.has_playable_pack);
    CHECK(!d1.fallback_minimal_mode);
    CHECK(d1.mod_packs.size() == 1u);
    CHECK(d1.mod_packs[0].pack_id == "classic_mod_kit");
    CHECK(d1.mod_packs[0].has_story_pack);

    // Remove CAPTAIN_CONTENT_DIR -> exe dir wins.
    env.captain_content_dir_env.reset();
    const auto d2 = discover_classic_content_and_save_roots(env, port_storage);
    CHECK(d2.primary_content_source == ClassicContentSourceKind::executable_dir);
    CHECK(d2.cmjpack_path && d2.cmjpack_path->filename() == "from_exe.cmjpack");

    // Remove exe .cmjpack -> sibling ../Captain-Majid-analysis wins.
    std::error_code ec;
    std::filesystem::remove(exe_dir / "from_exe.cmjpack", ec);
    const auto d3 = discover_classic_content_and_save_roots(env, port_storage);
    CHECK(d3.primary_content_source == ClassicContentSourceKind::sibling_analysis_dir);
    CHECK(d3.cmjpack_path && d3.cmjpack_path->filename() == "from_sibling.cmjpack");

    // Remove sibling .cmjpack -> examples/ mod pack wins.
    std::filesystem::remove(sibling_dir / "from_sibling.cmjpack", ec);
    const auto d4 = discover_classic_content_and_save_roots(env, port_storage);
    CHECK(d4.primary_content_source == ClassicContentSourceKind::examples_dir);
    CHECK(!d4.cmjpack_path.has_value());
    CHECK(d4.has_playable_pack);

    // Save-root discovery priority.
    std::filesystem::create_directories(sibling_dir / "saves");
    const auto d5 = discover_classic_content_and_save_roots(env, port_storage);
    CHECK(d5.save_root_source == ClassicContentSourceKind::sibling_analysis_dir);

    ClassicUserConfig custom_save = make_default_classic_user_config();
    custom_save.save_dir = (tmp.dir / "custom_saves").u8string();
    const auto d6 = discover_classic_content_and_save_roots(env, port_storage, &custom_save);
    CHECK(d6.save_root_source == ClassicContentSourceKind::user_config_override);
    CHECK(d6.save_root == tmp.dir / "custom_saves");

    // All absent -> graceful fallback.
    ClassicPcDiscoveryEnvironment absent_env{};
    absent_env.executable_dir = tmp.dir / "isolated" / "nonexistent_exe";
    absent_env.current_working_dir = tmp.dir / "isolated" / "nonexistent_cwd";
    absent_env.appdata_env = appdata_dir.u8string();
    const auto absent_storage = resolve_classic_config_storage_path(absent_env);
    const auto d_absent = discover_classic_content_and_save_roots(absent_env, absent_storage);
    CHECK(!d_absent.has_playable_pack);
    CHECK(d_absent.fallback_minimal_mode);
    CHECK(d_absent.primary_content_source == ClassicContentSourceKind::none);
    CHECK(d_absent.save_root == absent_storage.config_dir / "saves");
}

void test_zero_cli_startup_and_trilingual_first_run() {
    using namespace captain;
    ScopedTempDir tmp("startup");

    ClassicPcDiscoveryEnvironment env{};
    env.executable_dir = tmp.dir / "bin";
    env.current_working_dir = tmp.dir / "bin";
    env.appdata_env = (tmp.dir / "appdata").u8string();
    std::filesystem::create_directories(env.executable_dir);

    // 1. Zero-CLI double click -> First-Run welcome + frontend menu.
    const auto p0 = resolve_classic_first_run_startup({"captain-classic-sdl.exe"}, env);
    CHECK(p0.zero_cli_launch);
    CHECK(!p0.explicit_cli_args);
    CHECK(p0.launch_mode == ClassicStartupLaunchMode::zero_cli_double_click);
    CHECK(p0.enter_frontend_menu);
    CHECK(p0.show_first_run_welcome);
    CHECK(p0.first_run_prompt.visible);
    CHECK(!p0.effective_config.weather_physics_opt_in);

    // Complete first-run selection in Arabic RTL and persist atomically.
    ClassicUserConfig completed = p0.effective_config;
    apply_classic_first_run_selection(
        completed, ClassicLanguage::arabic, ClassicAspectMode::aspect_16_9, true, false);
    CHECK(completed.first_run_completed);
    CHECK(completed.language == ClassicLanguage::arabic);
    CHECK(completed.aspect_mode == ClassicAspectMode::aspect_16_9);
    CHECK(completed.fullscreen);
    CHECK(!completed.weather_physics_opt_in);
    CHECK(save_classic_user_config_atomic(p0.storage.config_file, completed) ==
          ClassicUserConfigError::ok);

    // 2. Subsequent zero-CLI launch loads persisted config and skips first-run prompt.
    const auto p1 = resolve_classic_first_run_startup({"captain-classic-sdl.exe"}, env);
    CHECK(p1.config_load.loaded_from_disk);
    CHECK(!p1.config_load.used_fallback_defaults);
    CHECK(p1.effective_config == completed);
    CHECK(p1.enter_frontend_menu);
    CHECK(!p1.show_first_run_welcome);
    CHECK(!p1.first_run_prompt.visible);

    // 3. Explicit CLI flags (--render-check, --self-check-all, legacy positional pack).
    const auto p_render = resolve_classic_first_run_startup(
        {"captain-classic-sdl.exe", "--render-check", "out.bmp"}, env);
    CHECK(p_render.has_headless_flag);
    CHECK(p_render.launch_mode == ClassicStartupLaunchMode::explicit_cli_headless_check);
    CHECK(!p_render.show_first_run_welcome);
    CHECK(!p_render.enter_frontend_menu);

    const auto p_self = resolve_classic_first_run_startup(
        {"captain-classic-sdl.exe", "--self-check-all"}, env);
    CHECK(p_self.has_headless_flag);
    CHECK(!p_self.show_first_run_welcome);

    const auto p_legacy = resolve_classic_first_run_startup(
        {"captain-classic-sdl.exe", "pack.cmjpack", "--first-match",
         "--distance", "p.cmjpdist", "--velocity", "v.cmjball", "--lang", "ja"},
        env);
    CHECK(p_legacy.has_legacy_positional_pack_cli);
    CHECK(!p_legacy.enter_frontend_menu);
    CHECK(!p_legacy.show_first_run_welcome);
    CHECK(p_legacy.effective_config.language == ClassicLanguage::japanese);

    // Win32 --language alias + display/audio CLI overrides.
    const auto p_win_cli = resolve_classic_first_run_startup(
        {"captain-match-window.exe", "pack.cmjpack", "--resume", "s.cmjmatch",
         "--language", "en", "--scale", "9", "--windowed", "--no-audio"},
        env);
    CHECK(p_win_cli.effective_config.language == ClassicLanguage::english);
    CHECK(p_win_cli.effective_config.window_scale == 4);
    CHECK(!p_win_cli.effective_config.fullscreen);
    CHECK(p_win_cli.effective_config.muted);

    // 4. Trilingual prompt check for AR RTL & JA.
    const auto ar_view = build_classic_first_run_prompt_view(completed, p1.discovery, true);
    CHECK(ar_view.visible);
    CHECK(ar_view.right_to_left);
    CHECK(ar_view.selected_language_index == 1u);
    CHECK(ar_view.save_dir_line.find("\xE2\x81\xA6") != std::string::npos);
    CHECK(ar_view.save_dir_line.find("\xE2\x81\xA9") != std::string::npos);

    ClassicUserConfig ja_cfg = make_default_classic_user_config();
    ja_cfg.language = ClassicLanguage::japanese;
    const auto ja_view = build_classic_first_run_prompt_view(ja_cfg, p1.discovery, true);
    CHECK(!ja_view.right_to_left);
    CHECK(ja_view.selected_language_index == 2u);
    CHECK(!ja_view.title.empty());
    CHECK(!ja_view.subtitle.empty());
}

void test_local_classic_graphics_source_autodiscovery() {
    using namespace captain;
    ScopedTempDir tmp("gfx_disc");

    const auto cli_dir = tmp.dir / "cli_sources";
    const auto cfg_dir = tmp.dir / "cfg_sources";
    const auto env_dir = tmp.dir / "env_content";
    const auto exe_dir = tmp.dir / "app_bin";
    const auto analysis_dir = tmp.dir / "Captain-Majid-analysis";

    const auto cli_rom = cli_dir / "cli_custom.nes";
    const auto cli_tex_dir = cli_dir / "cli_pack";
    const auto cli_tex_manifest = cli_tex_dir / "manifest.json";

    const auto cfg_rom = cfg_dir / "saved_custom.nes";
    const auto cfg_tex_dir = cfg_dir / "saved_pack";
    const auto cfg_tex_manifest = cfg_tex_dir / "sprite_pack.json";

    const auto env_rom = env_dir / "env_game.nes";
    const auto env_tex_dir = env_dir / "local_ct2_texture_pack";
    const auto env_tex_manifest = env_tex_dir / "manifest.json";

    const auto exe_rom_a = exe_dir / "alpha.nes";
    const auto exe_rom_b = exe_dir / "zeta.nes";
    const auto exe_tex_dir = exe_dir / "local_ct2_texture_pack";
    const auto exe_tex_manifest = exe_tex_dir / "sprite_pack.json";

    const auto sib_rom = analysis_dir / "Japanese-base-md5-77012436.nes";
    const auto sib_other_rom = analysis_dir / "other_variant.nes";
    const auto sib_tex_dir = analysis_dir / "local_ct2_texture_pack";
    const auto sib_tex_manifest = sib_tex_dir / "manifest.json";

    write_text_file(cli_rom, "NES\x1a");
    write_text_file(cli_tex_manifest, "{}");
    write_text_file(cfg_rom, "NES\x1a");
    write_text_file(cfg_tex_manifest, "{}");
    write_text_file(env_rom, "NES\x1a");
    write_text_file(env_tex_manifest, "{}");
    write_text_file(exe_rom_a, "NES\x1a");
    write_text_file(exe_rom_b, "NES\x1a");
    write_text_file(exe_tex_manifest, "{}");
    write_text_file(sib_rom, "NES\x1a");
    write_text_file(sib_other_rom, "NES\x1a");
    write_text_file(sib_tex_manifest, "{}");

    ClassicPcDiscoveryEnvironment env{};
    env.executable_dir = exe_dir;
    env.current_working_dir = exe_dir;
    env.captain_content_dir_env = env_dir.u8string();
    env.appdata_env = (tmp.dir / "appdata").u8string();

    ClassicUserConfig saved_cfg = make_default_classic_user_config();
    saved_cfg.chr_rom_path = cfg_rom.u8string();
    saved_cfg.texture_pack_path = cfg_tex_dir.u8string();

    ClassicGraphicsSourceOverrides cli_ov{};
    cli_ov.chr_rom_path = cli_rom;
    cli_ov.texture_pack_path = cli_tex_dir;

    // 1. CLI override wins over everything.
    const auto g1 = discover_local_classic_graphics_sources(env, &saved_cfg, cli_ov);
    CHECK(g1.has_chr_rom());
    CHECK(g1.has_texture_pack());
    CHECK(g1.chr_rom_source == ClassicContentSourceKind::cli_override);
    CHECK(g1.texture_pack_source == ClassicContentSourceKind::cli_override);
    CHECK(g1.chr_rom_path == std::filesystem::weakly_canonical(cli_rom));
    CHECK(g1.texture_pack_dir == std::filesystem::weakly_canonical(cli_tex_dir));
    CHECK(g1.texture_pack_manifest_path == std::filesystem::weakly_canonical(cli_tex_manifest));

    // Also supports explicit manifest JSON file path as CLI override.
    ClassicGraphicsSourceOverrides cli_manifest_ov{};
    cli_manifest_ov.texture_pack_path = cli_tex_manifest;
    const auto g1b = discover_local_classic_graphics_sources(env, &saved_cfg, cli_manifest_ov);
    CHECK(g1b.texture_pack_source == ClassicContentSourceKind::cli_override);
    CHECK(g1b.texture_pack_dir == std::filesystem::weakly_canonical(cli_tex_dir));
    CHECK(g1b.chr_rom_source == ClassicContentSourceKind::user_config_override);
    CHECK(g1b.chr_rom_path == std::filesystem::weakly_canonical(cfg_rom));

    // 2. Without CLI overrides, saved ClassicUserConfig wins.
    const auto g2 = discover_local_classic_graphics_sources(env, &saved_cfg);
    CHECK(g2.chr_rom_source == ClassicContentSourceKind::user_config_override);
    CHECK(g2.texture_pack_source == ClassicContentSourceKind::user_config_override);
    CHECK(g2.chr_rom_path == std::filesystem::weakly_canonical(cfg_rom));
    CHECK(g2.texture_pack_dir == std::filesystem::weakly_canonical(cfg_tex_dir));
    CHECK(g2.texture_pack_manifest_path == std::filesystem::weakly_canonical(cfg_tex_manifest));

    // 3. Stale/empty saved config falls through to CAPTAIN_CONTENT_DIR.
    ClassicUserConfig stale_cfg = make_default_classic_user_config();
    stale_cfg.chr_rom_path = (tmp.dir / "does_not_exist.nes").u8string();
    stale_cfg.texture_pack_path = (tmp.dir / "does_not_exist_pack").u8string();
    const auto g3 = discover_local_classic_graphics_sources(env, &stale_cfg);
    CHECK(g3.chr_rom_source == ClassicContentSourceKind::captain_content_dir);
    CHECK(g3.texture_pack_source == ClassicContentSourceKind::captain_content_dir);
    CHECK(g3.chr_rom_path == std::filesystem::weakly_canonical(env_rom));
    CHECK(g3.texture_pack_dir == std::filesystem::weakly_canonical(env_tex_dir));

    // 4. Without CAPTAIN_CONTENT_DIR, exe sibling wins (lexicographically first *.nes).
    env.captain_content_dir_env.reset();
    const auto g4 = discover_local_classic_graphics_sources(env);
    CHECK(g4.chr_rom_source == ClassicContentSourceKind::executable_dir);
    CHECK(g4.texture_pack_source == ClassicContentSourceKind::executable_dir);
    CHECK(g4.chr_rom_path == std::filesystem::weakly_canonical(exe_rom_a));
    CHECK(g4.texture_pack_dir == std::filesystem::weakly_canonical(exe_tex_dir));
    CHECK(g4.texture_pack_manifest_path == std::filesystem::weakly_canonical(exe_tex_manifest));

    // 5. Without exe sibling assets, ../Captain-Majid-analysis wins.
    std::error_code ec;
    std::filesystem::remove(exe_rom_a, ec);
    std::filesystem::remove(exe_rom_b, ec);
    std::filesystem::remove_all(exe_tex_dir, ec);
    const auto g5 = discover_local_classic_graphics_sources(env);
    CHECK(g5.chr_rom_source == ClassicContentSourceKind::sibling_analysis_dir);
    CHECK(g5.texture_pack_source == ClassicContentSourceKind::sibling_analysis_dir);
    CHECK(g5.chr_rom_path == std::filesystem::weakly_canonical(sib_rom));
    CHECK(g5.texture_pack_dir == std::filesystem::weakly_canonical(sib_tex_dir));

    // In ../Captain-Majid-analysis, only canonical Japanese-base-md5-77012436.nes is picked.
    std::filesystem::remove(sib_rom, ec);
    const auto g5_no_canon = discover_local_classic_graphics_sources(env);
    CHECK(!g5_no_canon.has_chr_rom());
    CHECK(g5_no_canon.chr_rom_source == ClassicContentSourceKind::none);
    CHECK(g5_no_canon.has_texture_pack());

    // 6. Clean zero-ROM fallback when nothing local exists (isolated + empty env).
    ClassicPcDiscoveryEnvironment absent_env{};
    absent_env.executable_dir = tmp.dir / "isolated" / "no_exe";
    absent_env.current_working_dir = tmp.dir / "isolated" / "no_cwd";
    const auto g_absent = discover_local_classic_graphics_sources(absent_env);
    CHECK(!g_absent.has_chr_rom());
    CHECK(!g_absent.has_texture_pack());
    CHECK(g_absent.chr_rom_path.empty());
    CHECK(g_absent.texture_pack_dir.empty());
    CHECK(g_absent.texture_pack_manifest_path.empty());
    CHECK(g_absent.chr_rom_source == ClassicContentSourceKind::none);
    CHECK(g_absent.texture_pack_source == ClassicContentSourceKind::none);

    const auto g_empty = discover_local_classic_graphics_sources(ClassicPcDiscoveryEnvironment{});
    CHECK(!g_empty.has_chr_rom());
    CHECK(!g_empty.has_texture_pack());

    // 7. Startup plan integration with --chr-rom, --texture-pack, --no-ct2-split-view.
    const auto startup_cli = resolve_classic_first_run_startup(
        {"captain-classic-sdl.exe",
         "--chr-rom", cli_rom.u8string(),
         "--texture-pack", cli_tex_dir.u8string(),
         "--no-ct2-split-view"},
        absent_env);
    CHECK(startup_cli.effective_config.chr_rom_path == std::optional<std::string>(cli_rom.u8string()));
    CHECK(startup_cli.effective_config.texture_pack_path == std::optional<std::string>(cli_tex_dir.u8string()));
    CHECK(!startup_cli.effective_config.ct2_split_view_default);
    CHECK(startup_cli.graphics_sources.chr_rom_source == ClassicContentSourceKind::cli_override);
    CHECK(startup_cli.graphics_sources.texture_pack_source == ClassicContentSourceKind::cli_override);
    CHECK(startup_cli.graphics_sources.chr_rom_path == std::filesystem::weakly_canonical(cli_rom));
    CHECK(startup_cli.graphics_sources.texture_pack_dir == std::filesystem::weakly_canonical(cli_tex_dir));

    // Startup plan with nothing present safely keeps zero-ROM fallback & ct2_split_view_default=true.
    const auto startup_zero = resolve_classic_first_run_startup({"captain-classic-sdl.exe"}, absent_env);
    CHECK(startup_zero.effective_config.ct2_split_view_default);
    CHECK(!startup_zero.graphics_sources.has_chr_rom());
    CHECK(!startup_zero.graphics_sources.has_texture_pack());
}

void test_self_check_json_determinism() {
    using namespace captain;
    const std::string j1 = run_classic_pc_first_run_self_check_json();
    const std::string j2 = run_classic_pc_first_run_self_check_json();
    std::cout << "SELF_CHECK_JSON=" << j1 << '\n';
    CHECK(!j1.empty());
    CHECK(j1 == j2);
    CHECK(j1.find('\n') == std::string::npos);
    CHECK(j1.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(j1.find("\"digest\":\"0x") != std::string::npos);
}

} // namespace

int main() {
    test_defaults_and_validation();
    test_json_crc_roundtrip_and_atomicity();
    test_legacy_v1_backward_compat_and_recovery();
    test_atomic_disk_persistence_and_fallback();
    test_display_scale_and_audio_persistence_helpers();
    test_storage_modes_and_discovery_order();
    test_zero_cli_startup_and_trilingual_first_run();
    test_local_classic_graphics_source_autodiscovery();
    test_self_check_json_determinism();

    if (g_failures != 0) {
        std::cerr << "classic_pc_first_run_config_tests FAILED ("
                  << g_failures << " of " << g_assertions << " checks)\n";
        return 1;
    }
    std::cout << "classic_pc_first_run_config_tests PASSED ("
              << g_assertions << " checks)\n";
    return 0;
}
